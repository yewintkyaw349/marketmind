#include "inventory.h"
#include "currency.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <ctype.h>

#ifdef _WIN32
#include <winsock2.h>
#include <ws2tcpip.h>

typedef SOCKET socket_t;

#define CLOSESOCK closesocket
#define SOCKET_IS_INVALID(s) ((s) == INVALID_SOCKET)

#else
#include <unistd.h>
#include <sys/types.h>
#include <sys/socket.h>
#include <netinet/in.h>
#include <arpa/inet.h>

typedef int socket_t;

#define CLOSESOCK close
#define SOCKET_IS_INVALID(s) ((s) < 0)

#endif

#define PORT 8000
#define REQ_SIZE 32768

static Business biz;

static void reply(socket_t s, int status, const char *type, const char *body);

#define MAX_CURRENCY_RECORDS 100


static int load_currency_history(HistoricalRate rates[], int max_records)
{
    FILE *file;
    char line[128];
    int count = 0;

    file = fopen("data/exchange_history.csv", "r");

    if (file == NULL) {
        return 0;
    }

    /* Skip the CSV header */
    fgets(line, sizeof(line), file);

    while (count < max_records &&
           fgets(line, sizeof(line), file) != NULL) {

        if (sscanf(line, "%10[^,],%3[^,],%3[^,],%lf",
                   rates[count].date,
                   rates[count].base,
                   rates[count].quote,
                   &rates[count].rate) == 4) {
            count++;
        }
    }

    fclose(file);

    return count;
}
static void send_currency_data(socket_t s, double amount)
{
    HistoricalRate rates[MAX_CURRENCY_RECORDS];
    char body[16000];
    int count, i;
    double current_rate, forecast_rate;
    double current_cost, forecast_cost;

    count = load_currency_history(rates, MAX_CURRENCY_RECORDS);

    if (count < 2) {
        reply(s, 404, "application/json",
              "{\"error\":\"No currency history available\"}");
        return;
    }

    current_rate = rates[count - 1].rate;
    forecast_rate = forecast_next_rate(rates, count, 7);

    if (forecast_rate <= 0.0) {
        reply(s, 500, "application/json",
              "{\"error\":\"Could not calculate forecast\"}");
        return;
    }

    calculate_import_cost_impact(amount, current_rate,
                                 forecast_rate,
                                 &current_cost, &forecast_cost);

    snprintf(body, sizeof(body),
             "{\"base\":\"%s\",\"quote\":\"%s\","
             "\"currentRate\":%.6f,\"forecastRate\":%.6f,"
             "\"amount\":%.2f,\"currentCost\":%.2f,"
             "\"forecastCost\":%.2f,\"history\":[",
             rates[count - 1].base, rates[count - 1].quote,
             current_rate, forecast_rate, amount,
             current_cost, forecast_cost);

    for (i = 0; i < count; i++) {
        char item[160];

        snprintf(item, sizeof(item),
                 "%s{\"date\":\"%s\",\"rate\":%.6f}",
                 i ? "," : "", rates[i].date, rates[i].rate);

        if (strlen(body) + strlen(item) + 2 < sizeof(body)) {
            strcat(body, item);
        }
    }

    strcat(body, "]}");

    reply(s, 200, "application/json; charset=utf-8", body);
}
static void send_all(socket_t s, const char *data) {
    size_t left = strlen(data);
    while (left) {
#ifdef _WIN32
        int n = send(s, data, (int)left, 0);
#else
        ssize_t n = send(s, data, left, 0);
#endif
        if (n <= 0) return;
        data += n;
        left -= (size_t)n;
    }
}

static void reply(socket_t s, int status, const char *type, const char *body) {
    char header[512];
    const char *label = status == 200 ? "OK" :
                        status == 201 ? "Created" :
                        status == 400 ? "Bad Request" :
                        status == 404 ? "Not Found" : "Internal Server Error";
    snprintf(header, sizeof(header),
        "HTTP/1.1 %d %s\r\nContent-Type: %s\r\n"
        "Content-Length: %lu\r\nConnection: close\r\n"
        "Access-Control-Allow-Origin: *\r\n"
        "Access-Control-Allow-Headers: Content-Type\r\n"
        "Access-Control-Allow-Methods: GET, POST, PUT, DELETE, OPTIONS\r\n\r\n",
        status, label, type, (unsigned long)strlen(body));
    send_all(s, header);
    send_all(s, body);
}

static int json_number(const char *body, const char *key, double *out) {
    char pattern[80], *p, *end;
    snprintf(pattern, sizeof(pattern), "\"%s\"", key);
    p = strstr((char *)body, pattern);
    if (!p) return 0;
    p = strchr(p, ':');
    if (!p) return 0;
    ++p;
    while (isspace((unsigned char)*p)) ++p;
    *out = strtod(p, &end);
    return end != p;
}

static int json_string(const char *body, const char *key, char *out, size_t cap) {
    char pattern[80], *p, *q;
    size_t n;
    snprintf(pattern, sizeof(pattern), "\"%s\"", key);
    p = strstr((char *)body, pattern);
    if (!p || !(p = strchr(p, ':'))) return 0;
    ++p;
    while (isspace((unsigned char)*p)) ++p;
    if (*p != '"') return 0;
    ++p;
    q = strchr(p, '"');
    if (!q) return 0;
    n = (size_t)(q - p);
    if (n == 0 || n >= cap) return 0;
    memcpy(out, p, n);
    out[n] = '\0';
    return 1;
}

static void send_state(socket_t s) {
    char body[24000], item[256];
    int i;
    size_t used;
    snprintf(body, sizeof(body),
        "{\"business\":{\"name\":\"%s\",\"owner\":\"%s\","
        "\"capital\":%.2f,\"startingCapital\":%.2f},\"products\":[",
        biz.name, biz.owner, biz.capital, biz.starting_capital);
    for (i = 0; i < biz.product_count; ++i) {
        Product *p = &biz.products[i];
        snprintf(item, sizeof(item),
            "%s{\"id\":%d,\"name\":\"%s\",\"cost\":%.2f,"
            "\"price\":%.2f,\"stock\":%d,\"status\":\"%s\"}",
            i ? "," : "", p->id, p->name, p->cost_price,
            p->selling_price, p->stock, p->stock < LOW_STOCK ? "LOW" : "OK");
        used = strlen(body);
        if (used + strlen(item) + 4 < sizeof(body)) strcat(body, item);
    }
    strcat(body, "],");
    {
        char tail[128];
        snprintf(tail, sizeof(tail),
            "\"lowStockCount\":%d,\"totalStock\":",
            count_low_stock(&biz, LOW_STOCK));
        strcat(body, tail);
    }
    {
        int total = 0;
        char tail[80];
        for (i = 0; i < biz.product_count; ++i) total += biz.products[i].stock;
        snprintf(tail, sizeof(tail), "%d}", total);
        strcat(body, tail);
    }
    reply(s, 200, "application/json; charset=utf-8", body);
}

static void handle_api(socket_t s, const char *method, const char *path,
                       const char *body) {
    double idv, unitsv, cost, price, amount;
    int id, result;
    char name[ MAX_NAME ];

    if (strcmp(method, "GET") == 0 && strcmp(path, "/api/state") == 0) {
        send_state(s); return;
    }
    if (strcmp(method, "POST") == 0 && strcmp(path, "/api/currency") == 0) {
    if (!json_number(body, "amount", &amount) ||
        amount < 0 || amount != amount) {
        reply(s, 400, "application/json",
              "{\"error\":\"Invalid import amount\"}");
        return;
    }

    send_currency_data(s, amount);
    return;
}
    if (strcmp(method, "POST") == 0 && strcmp(path, "/api/restock") == 0) {
        if (!json_number(body, "id", &idv) ||
            !json_number(body, "units", &unitsv)) {
            reply(s, 400, "application/json", "{\"error\":\"Invalid request\"}"); return;
        }
        id = (int)idv;
        result = restock(&biz, id, (int)unitsv);
        if (result == 1) reply(s, 200, "application/json",
            "{\"success\":true,\"message\":\"Restock completed\"}");
        else if (result == 0) reply(s, 400, "application/json",
            "{\"success\":false,\"error\":\"Product not found\"}");
        else if (result == -1) reply(s, 400, "application/json",
            "{\"success\":false,\"error\":\"Units must be greater than zero\"}");
        else reply(s, 400, "application/json",
            "{\"success\":false,\"error\":\"Not enough business capital\"}");
        return;
    }
    if (strcmp(method, "POST") == 0 && strcmp(path, "/api/products") == 0) {
        if (!json_string(body, "name", name, sizeof(name)) ||
            !json_number(body, "cost", &cost) ||
            !json_number(body, "price", &price) ||
            !json_number(body, "stock", &unitsv)) {
            reply(s, 400, "application/json", "{\"error\":\"Invalid product data\"}"); return;
        }
        result = add_product(&biz, name, cost, price, (int)unitsv);
        if (result > 0) reply(s, 201, "application/json", "{\"success\":true}");
        else reply(s, 400, "application/json", "{\"error\":\"Validation failed or inventory full\"}");
        return;
    }
    if (strncmp(path, "/api/products/", 14) == 0) {
        id = atoi(path + 14);
        if (strcmp(method, "PUT") == 0) {
            if (!json_string(body, "name", name, sizeof(name)) ||
                !json_number(body, "cost", &cost) ||
                !json_number(body, "price", &price)) {
                reply(s, 400, "application/json", "{\"error\":\"Invalid product data\"}"); return;
            }
            result = update_product(&biz, id, name, cost, price);
            reply(s, result == 1 ? 200 : 400, "application/json",
                  result == 1 ? "{\"success\":true}" : "{\"error\":\"Product not found or invalid values\"}");
            return;
        }
        if (strcmp(method, "DELETE") == 0) {
            result = delete_product(&biz, id);
            reply(s, result ? 200 : 404, "application/json",
                  result ? "{\"success\":true}" : "{\"error\":\"Product not found\"}");
            return;
        }
    }
    reply(s, 404, "application/json", "{\"error\":\"API route not found\"}");
}

static void serve_static(socket_t s, const char *path) {
    char filename[512], body[65536];
    FILE *fp;
    size_t n;
    const char *relative = path;
    const char *type = "text/plain; charset=utf-8";

    if (strcmp(path, "/") == 0) relative = "/index.html";
    if (strstr(relative, "..")) {
        reply(s, 400, "text/plain", "Bad path"); return;
    }
    snprintf(filename, sizeof(filename), "public%s", relative);
    fp = fopen(filename, "rb");
    if (!fp) { reply(s, 404, "text/plain", "File not found"); return; }
    n = fread(body, 1, sizeof(body) - 1, fp);
    fclose(fp);
    body[n] = '\0';

    if (strstr(filename, ".html")) type = "text/html; charset=utf-8";
    else if (strstr(filename, ".css")) type = "text/css; charset=utf-8";
    else if (strstr(filename, ".js")) type = "application/javascript; charset=utf-8";
    reply(s, 200, type, body);
}

static void handle_client(socket_t client) {
    char req[REQ_SIZE], method[16], path[256], *headers_end, *body;
    int got = 0;
    size_t content_length = 0, have_body;
    memset(req, 0, sizeof(req));

    while (got < (int)sizeof(req) - 1) {
#ifdef _WIN32
        int n = recv(client, req + got, (int)sizeof(req) - 1 - got, 0);
#else
        ssize_t n = recv(client, req + got, sizeof(req) - 1 - (size_t)got, 0);
#endif
        if (n <= 0) break;
        got += (int)n;
        req[got] = '\0';
        headers_end = strstr(req, "\r\n\r\n");
        if (headers_end) {
            char *cl = strstr(req, "Content-Length:");
            if (cl && cl < headers_end) content_length = (size_t)strtoul(cl + 15, NULL, 10);
            have_body = (size_t)(req + got - (headers_end + 4));
            if (have_body >= content_length) break;
        }
    }

    if (sscanf(req, "%15s %255s", method, path) != 2) {
        reply(client, 400, "text/plain", "Bad request"); return;
    }
    if (strcmp(method, "OPTIONS") == 0) {
        reply(client, 200, "text/plain", ""); return;
    }
    headers_end = strstr(req, "\r\n\r\n");
    body = headers_end ? headers_end + 4 : "";
    if (strncmp(path, "/api/", 5) == 0)
        handle_api(client, method, path, body);
    else if (strcmp(method, "GET") == 0)
        serve_static(client, path);
    else
        reply(client, 404, "text/plain", "Not found");
}

int main(void) {
    socket_t server, client;
    struct sockaddr_in addr;
#ifdef _WIN32
    WSADATA wsa;
    WSAStartup(MAKEWORD(2, 2), &wsa);
#endif
    inventory_init(&biz);
    server = socket(AF_INET, SOCK_STREAM, 0);
    if (SOCKET_IS_INVALID(server)) {
    perror("socket");
    return 1;
    }
    {
        int yes = 1;
        setsockopt(server, SOL_SOCKET, SO_REUSEADDR, (const char *)&yes, sizeof(yes));
    }
    memset(&addr, 0, sizeof(addr));
    addr.sin_family = AF_INET;
    addr.sin_addr.s_addr = htonl(INADDR_ANY);
    addr.sin_port = htons(PORT);
    if (bind(server, (struct sockaddr *)&addr, sizeof(addr)) < 0 ||
        listen(server, 10) < 0) {
        perror("bind/listen"); CLOSESOCK(server); return 1;
    }
    printf("MarketMind running at http://localhost:%d\n", PORT);
    printf("Press Ctrl+C to stop the server.\n");
    for (;;) {
        client = accept(server, NULL, NULL);
        if (!SOCKET_IS_INVALID(client)) {
    handle_client(client);
    CLOSESOCK(client);
    }
    }
    CLOSESOCK(server);
#ifdef _WIN32
    WSACleanup();
#endif
    return 0;
}
