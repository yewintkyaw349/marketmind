
#include "common.h"
#include "database.h"
#include "api.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <ctype.h>
#include <stdint.h>

#ifdef _WIN32
#include <winsock2.h>
#include <ws2tcpip.h>
typedef SOCKET socket_t;
#define CLOSESOCK closesocket
#define SOCKET_INVALID INVALID_SOCKET
#define SOCKET_ERROR_VALUE SOCKET_ERROR
#else
#include <unistd.h>
#include <sys/types.h>
#include <sys/socket.h>
#include <netinet/in.h>
#include <arpa/inet.h>
typedef int socket_t;
#define CLOSESOCK close
#define SOCKET_INVALID (-1)
#define SOCKET_ERROR_VALUE (-1)
#endif

#define SERVER_PORT 8000
#define REQUEST_BUFFER_SIZE 65536
#define MAX_FILE_SIZE (4 * 1024 * 1024)

static int send_all(socket_t client, const char *data, size_t length) {
    size_t sent = 0;

    while (sent < length) {
#ifdef _WIN32
        int n = send(
            client,
            data + sent,
            (int)(length - sent),
            0
        );
#else
        ssize_t n = send(
            client,
            data + sent,
            length - sent,
            0
        );
#endif

        if (n <= 0) {
            return 0;
        }

        sent += (size_t)n;
    }

    return 1;
}

static const char *status_text(int status) {
    switch (status) {
        case 200: return "OK";
        case 201: return "Created";
        case 204: return "No Content";
        case 400: return "Bad Request";
        case 401: return "Unauthorized";
        case 403: return "Forbidden";
        case 404: return "Not Found";
        case 405: return "Method Not Allowed";
        case 409: return "Conflict";
        case 413: return "Payload Too Large";
        case 500: return "Internal Server Error";
        default: return "Error";
    }
}

static void send_response_with_filename(
    socket_t client,
    int status,
    const char *content_type,
    const char *body,
    const char *filename
);

static void send_response(
    socket_t client,
    int status,
    const char *content_type,
    const char *body
) {
    send_response_with_filename(client, status, content_type, body, NULL);
}

/* filename != NULL makes the browser download the body as a file. */
static void send_response_with_filename(
    socket_t client,
    int status,
    const char *content_type,
    const char *body,
    const char *filename
) {
    char header[1024];
    char disposition[160] = "";

    if (filename != NULL && filename[0] != '\0') {
        snprintf(
            disposition,
            sizeof(disposition),
            "Content-Disposition: attachment; filename=\"%s\"\r\n",
            filename
        );
    }

    size_t body_length = strlen(body);

    int header_length = snprintf(
        header,
        sizeof(header),
        "HTTP/1.1 %d %s\r\n"
        "Content-Type: %s\r\n"
        "Content-Length: %zu\r\n"
        "Connection: close\r\n"
        "X-Content-Type-Options: nosniff\r\n"
        "Cache-Control: no-store\r\n"
        "%s"
        "Access-Control-Allow-Methods: GET, POST, PUT, DELETE, OPTIONS\r\n"
        "Access-Control-Allow-Headers: Content-Type, Authorization\r\n"
        "Access-Control-Allow-Origin: http://localhost:8000\r\n"
        "\r\n",
        status,
        status_text(status),
        content_type,
        body_length,
        disposition
    );

    if (header_length <= 0 ||
        (size_t)header_length >= sizeof(header)) {
        return;
    }

    send_all(client, header, (size_t)header_length);
    send_all(client, body, body_length);
}


static int ascii_ncasecmp(
    const char *a,
    const char *b,
    size_t length
) {
    for (size_t i = 0; i < length; i++) {
        unsigned char ca = (unsigned char)a[i];
        unsigned char cb = (unsigned char)b[i];

        if (tolower(ca) != tolower(cb)) {
            return tolower(ca) - tolower(cb);
        }

        if (ca == '\0' || cb == '\0') {
            return 0;
        }
    }

    return 0;
}


static int header_content_length(
    const char *headers,
    size_t *content_length
) {
    const char *line = strstr(headers, "\r\n");

    if (line == NULL) {
        return 0;
    }

    line += 2;

    while (*line != '\0' && strncmp(line, "\r\n", 2) != 0) {
        const char *end = strstr(line, "\r\n");

        if (end == NULL) {
            return 0;
        }

        if ((size_t)(end - line) >= 15 &&
            ascii_ncasecmp(line, "Content-Length:", 15) == 0) {
            char number[32];
            size_t length = (size_t)(end - line - 15);

            if (length == 0 || length >= sizeof(number)) {
                return 0;
            }

            memcpy(number, line + 15, length);
            number[length] = '\0';

            char *start = number;

            while (isspace((unsigned char)*start)) {
                start++;
            }

            char *tail;
            unsigned long value = strtoul(start, &tail, 10);

            while (isspace((unsigned char)*tail)) {
                tail++;
            }

            if (*start == '\0' || *tail != '\0') {
                return 0;
            }

            *content_length = (size_t)value;
            return 1;
        }

        line = end + 2;
    }

    *content_length = 0;
    return 1;
}

/* Copies text into out with " and \ escaped, so it is safe inside JSON */
static void json_escape(const char *text, char *out, size_t cap) {
    size_t n = 0;
    for (; *text != '\0' && n + 2 < cap; ++text) {
        if (*text == '"' || *text == '\\') out[n++] = '\\';
        if ((unsigned char)*text >= 32) out[n++] = *text;
    }
    out[n] = '\0';
}

static int receive_request(
    socket_t client,
    char *buffer,
    size_t capacity
) {
    size_t received = 0;
    size_t expected_body = 0;
    size_t header_length = 0;
    int headers_found = 0;

    memset(buffer, 0, capacity);

    while (received < capacity - 1) {
#ifdef _WIN32
        int n = recv(
            client,
            buffer + received,
            (int)(capacity - 1 - received),
            0
        );
#else
        ssize_t n = recv(
            client,
            buffer + received,
            capacity - 1 - received,
            0
        );
#endif

        if (n <= 0) {
            return 0;
        }

        received += (size_t)n;
        buffer[received] = '\0';

        char *separator = strstr(buffer, "\r\n\r\n");

        if (separator != NULL && !headers_found) {
            header_length = (size_t)(separator - buffer) + 4;
            headers_found = 1;

            if (!header_content_length(buffer, &expected_body)) {
                return 0;
            }

            if (expected_body > capacity - header_length - 1) {
                return -1;
            }
        }

        if (headers_found &&
            received >= header_length + expected_body) {
            return 1;
        }
    }

    return -1;
}

static int get_mime_type(
    const char *filename,
    char *output,
    size_t capacity
) {
    const char *extension = strrchr(filename, '.');

    const char *type = "application/octet-stream";

    if (extension != NULL) {
        if (strcmp(extension, ".html") == 0) {
            type = "text/html; charset=utf-8";
        } else if (strcmp(extension, ".css") == 0) {
            type = "text/css; charset=utf-8";
        } else if (strcmp(extension, ".js") == 0) {
            type = "application/javascript; charset=utf-8";
        } else if (strcmp(extension, ".json") == 0) {
            type = "application/json; charset=utf-8";
        } else if (strcmp(extension, ".png") == 0) {
            type = "image/png";
        } else if (strcmp(extension, ".jpg") == 0 ||
                   strcmp(extension, ".jpeg") == 0) {
            type = "image/jpeg";
        } else if (strcmp(extension, ".svg") == 0) {
            type = "image/svg+xml";
        } else if (strcmp(extension, ".ico") == 0) {
            type = "image/x-icon";
        }
    }

    return snprintf(output, capacity, "%s", type) > 0;
}

static void serve_static_file(
    socket_t client,
    const char *path
) {
    char filename[1024];
    char content_type[128];

    const char *relative = path;

    if (strcmp(path, "/") == 0) {
        relative = "/index.html";
    }

    /* Prevent path traversal and invalid file paths. */
    if (strstr(relative, "..") != NULL ||
        strchr(relative, '\\') != NULL ||
        strchr(relative, ':') != NULL) {
        send_response(
            client,
            400,
            "text/plain",
            "Invalid path"
        );
        return;
    }

    int length = snprintf(
        filename,
        sizeof(filename),
        "web%s",
        relative
    );

    if (length <= 0 || (size_t)length >= sizeof(filename)) {
        send_response(
            client,
            400,
            "text/plain",
            "Invalid path"
        );
        return;
    }

    FILE *file = fopen(filename, "rb");

    if (file == NULL) {
        send_response(
            client,
            404,
            "text/plain",
            "File not found"
        );
        return;
    }

    if (fseek(file, 0, SEEK_END) != 0) {
        fclose(file);
        send_response(client, 500, "text/plain", "File error");
        return;
    }

    long file_size = ftell(file);

    if (file_size < 0 || file_size > MAX_FILE_SIZE) {
        fclose(file);
        send_response(client, 413, "text/plain", "File too large");
        return;
    }

    rewind(file);

    char *content = malloc((size_t)file_size + 1);

    if (content == NULL) {
        fclose(file);
        send_response(client, 500, "text/plain", "Memory error");
        return;
    }

    size_t bytes_read = fread(
        content,
        1,
        (size_t)file_size,
        file
    );

    fclose(file);

    if (bytes_read != (size_t)file_size) {
        free(content);
        send_response(client, 500, "text/plain", "File read error");
        return;
    }

    get_mime_type(filename, content_type, sizeof(content_type));

    char header[1024];

    int header_length = snprintf(
        header,
        sizeof(header),
        "HTTP/1.1 200 OK\r\n"
        "Content-Type: %s\r\n"
        "Content-Length: %zu\r\n"
        "Connection: close\r\n"
        "X-Content-Type-Options: nosniff\r\n"
        "\r\n",
        content_type,
        bytes_read
    );

    if (header_length > 0 &&
        (size_t)header_length < sizeof(header)) {
        send_all(client, header, (size_t)header_length);
        send_all(client, content, bytes_read);
    }

    free(content);
}


static void get_authorization_header(
    const char *headers,
    char *output,
    size_t output_size
) {
    if (headers == NULL || output == NULL || output_size == 0) {
        return;
    }

    output[0] = '\0';

    const char *line = strstr(headers, "\r\n");

    if (line == NULL) {
        return;
    }

    line += 2;

    while (*line != '\0' && strncmp(line, "\r\n", 2) != 0) {
        const char *end = strstr(line, "\r\n");

        if (end == NULL) {
            return;
        }

        const char *colon = memchr(line, ':', (size_t)(end - line));

        if (colon != NULL &&
            ascii_ncasecmp(line, "Authorization", 13) == 0 &&
            colon == line + 13) {

            const char *value = colon + 1;

            while (value < end && isspace((unsigned char)*value)) {
                value++;
            }

            size_t length = (size_t)(end - value);

            while (length > 0 &&
                   isspace((unsigned char)value[length - 1])) {
                length--;
            }

            if (length == 0 || length >= output_size) {
                return;
            }

            memcpy(output, value, length);
            output[length] = '\0';
            return;
        }

        line = end + 2;
    }
}


static void handle_client(
    socket_t client,
    sqlite3 *db
) {
    char buffer[REQUEST_BUFFER_SIZE];

    int result = receive_request(
        client,
        buffer,
        sizeof(buffer)
    );

    if (result == -1) {
        send_response(
            client,
            413,
            "text/plain",
            "Request too large"
        );
        return;
    }

    if (result == 0) {
        send_response(
            client,
            400,
            "text/plain",
            "Invalid request"
        );
        return;
    }

    char method[8] = {0};
    char path[512] = {0};

    if (sscanf(buffer, "%7s %511s", method, path) != 2) {
        send_response(
            client,
            400,
            "text/plain",
            "Invalid HTTP request line"
        );
        return;
    }

    /* Remove query string from the URL path. */
    char *query = strchr(path, '?');

    if (query != NULL) {
        *query = '\0';
    }

    if (strcmp(method, "OPTIONS") == 0) {
        send_response(client, 204, "text/plain", "");
        return;
    }

    if (strncmp(path, "/api/", 5) == 0) {
        /*
         * static: these are large (the response can hold a CSV export),
         * so they live outside the stack. The server handles one
         * request at a time, so sharing them is safe.
         */
        static ApiRequest request;
        static ApiResponse response;

        memset(&request, 0, sizeof(request));
        memset(&response, 0, sizeof(response));

        snprintf(
            request.method,
            sizeof(request.method),
            "%s",
            method
        );

        snprintf(
            request.path,
            sizeof(request.path),
            "%s",
            path
        );

        
        char *separator = strstr(buffer, "\r\n\r\n");

        if (separator != NULL) {
            get_authorization_header(
                buffer,
                request.authorization,
                sizeof(request.authorization)
            );

            snprintf(
                request.body,
                sizeof(request.body),
                "%s",
                separator + 4
            );
        }

        api_handle_request(db, &request, &response);


        send_response_with_filename(
            client,
            response.status,
            response.content_type,
            response.body,
            response.filename
        );

        return;
    }

    if (strcmp(method, "GET") == 0) {
        serve_static_file(client, path);
        return;
    }

    send_response(
        client,
        405,
        "text/plain",
        "Method not allowed"
    );
}

/*
 * Print this computer's address on the local network, so a phone
 * on the same Wi-Fi can open the site. Connecting a UDP socket
 * sends no data; it only makes the system pick the network card.
 */
static void print_lan_address(void) {
    socket_t probe = socket(AF_INET, SOCK_DGRAM, 0);

    if (probe == SOCKET_INVALID) {
        return;
    }

    struct sockaddr_in remote;
    memset(&remote, 0, sizeof(remote));
    remote.sin_family = AF_INET;
    remote.sin_port = htons(53);
    remote.sin_addr.s_addr = htonl(0x08080808); /* 8.8.8.8 */

    struct sockaddr_in local;
    socklen_t length = sizeof(local);
    memset(&local, 0, sizeof(local));

    if (connect(probe, (struct sockaddr *)&remote, sizeof(remote)) == 0 &&
        getsockname(probe, (struct sockaddr *)&local, &length) == 0 &&
        local.sin_addr.s_addr != htonl(INADDR_ANY)) {
        unsigned long ip = ntohl(local.sin_addr.s_addr);

        printf("Phone:   http://%lu.%lu.%lu.%lu:%d  (same Wi-Fi)\n",
               (ip >> 24) & 255, (ip >> 16) & 255,
               (ip >> 8) & 255, ip & 255, SERVER_PORT);
    } else {
        printf("Phone:   connect to Wi-Fi, then use this computer's IP"
               " address with port %d\n", SERVER_PORT);
    }

    CLOSESOCK(probe);
}

int main(void) {
    sqlite3 *db = NULL;
    socket_t server;
    struct sockaddr_in address;

#ifdef _WIN32
    WSADATA wsa;

    if (WSAStartup(MAKEWORD(2, 2), &wsa) != 0) {
        fprintf(stderr, "Winsock initialization failed.\n");
        return EXIT_FAILURE;
    }
#endif

    printf("\n====================================\n");
    printf("       MARKETMIND HTTP SERVER\n");
    printf("====================================\n\n");

    if (database_open(&db, DATABASE_PATH) != MM_SUCCESS) {
        fprintf(stderr, "Database connection failed.\n");
#ifdef _WIN32
        WSACleanup();
#endif
        return EXIT_FAILURE;
    }

    if (database_initialize(db, SCHEMA_PATH) != MM_SUCCESS) {
        fprintf(stderr, "Database initialization failed.\n");
        database_close(&db);
#ifdef _WIN32
        WSACleanup();
#endif
        return EXIT_FAILURE;
    }

    server = socket(AF_INET, SOCK_STREAM, 0);

    if (server == SOCKET_INVALID) {
        fprintf(stderr, "Socket creation failed.\n");
        database_close(&db);
#ifdef _WIN32
        WSACleanup();
#endif
        return EXIT_FAILURE;
    }

    int reuse = 1;

    setsockopt(
        server,
        SOL_SOCKET,
        SO_REUSEADDR,
        (const char *)&reuse,
        sizeof(reuse)
    );

    memset(&address, 0, sizeof(address));

    address.sin_family = AF_INET;
    /*
     * INADDR_ANY: accept connections from other devices too, so
     * phones on the same Wi-Fi can open the website.
     */
    address.sin_addr.s_addr = htonl(INADDR_ANY);
    address.sin_port = htons(SERVER_PORT);

    if (bind(
            server,
            (struct sockaddr *)&address,
            sizeof(address)
        ) == SOCKET_ERROR_VALUE) {
        fprintf(stderr, "Could not bind port %d.\n", SERVER_PORT);
        CLOSESOCK(server);
        database_close(&db);
#ifdef _WIN32
        WSACleanup();
#endif
        return EXIT_FAILURE;
    }

    if (listen(server, 10) == SOCKET_ERROR_VALUE) {
        fprintf(stderr, "Could not start listening.\n");
        CLOSESOCK(server);
        database_close(&db);
#ifdef _WIN32
        WSACleanup();
#endif
        return EXIT_FAILURE;
    }

    printf("[OK] Database connected.\n");
    printf("[OK] Database migrations checked.\n");
    printf("[OK] HTTP server listening.\n\n");

    printf("Website: http://localhost:%d\n", SERVER_PORT);
    print_lan_address();
    printf("Health:  http://localhost:%d/api/health\n\n", SERVER_PORT);
    printf("Press Ctrl+C to stop the server.\n");

    for (;;) {
        socket_t client = accept(server, NULL, NULL);

        if (client == SOCKET_INVALID) {
            continue;
        }

        handle_client(client, db);
        CLOSESOCK(client);
    }

    CLOSESOCK(server);
    database_close(&db);

#ifdef _WIN32
    WSACleanup();
#endif

    return EXIT_SUCCESS;
}
