
#include "api.h"
#include "auth.h"
#include "common.h"
#include "inventory.h"
#include <stdlib.h>

#include <stdio.h>
#include <string.h>
#include <ctype.h>

#include "business.h"

#include <errno.h>
#include <limits.h>
#include <stdint.h>

/* ---------------------------------------------------------
   RESPONSE HELPERS
   --------------------------------------------------------- */

static void api_set_response(
    ApiResponse *response,
    int status,
    const char *body
) {
    response->status = status;

    snprintf(
        response->content_type,
        sizeof(response->content_type),
        "%s",
        "application/json; charset=utf-8"
    );

    snprintf(
        response->body,
        sizeof(response->body),
        "%s",
        body
    );
}

static void api_error(
    ApiResponse *response,
    int status,
    const char *message
) {
    char body[512];

    snprintf(
        body,
        sizeof(body),
        "{\"success\":false,\"error\":\"%s\"}",
        message
    );

    api_set_response(response, status, body);
}

/* ---------------------------------------------------------
   JSON STRING READER
   Reads a named string property from a flat JSON object.
   --------------------------------------------------------- */

static int json_get_string(
    const char *json,
    const char *key,
    char *output,
    size_t output_size
) {
    if (json == NULL || key == NULL ||
        output == NULL || output_size == 0) {
        return 0;
    }

    output[0] = '\0';

    char pattern[128];

    int pattern_length = snprintf(
        pattern,
        sizeof(pattern),
        "\"%s\"",
        key
    );

    if (pattern_length <= 0 ||
        (size_t)pattern_length >= sizeof(pattern)) {
        return 0;
    }

    const char *position = strstr(json, pattern);

    if (position == NULL) {
        return 0;
    }

    position += strlen(pattern);

    while (isspace((unsigned char)*position)) {
        position++;
    }

    if (*position++ != ':') {
        return 0;
    }

    while (isspace((unsigned char)*position)) {
        position++;
    }

    if (*position++ != '"') {
        return 0;
    }

    size_t used = 0;

    while (*position != '\0' && *position != '"') {
        unsigned char ch = (unsigned char)*position++;

        if (ch == '\\') {
            ch = (unsigned char)*position++;

            if (ch == '\0') {
                return 0;
            }

            switch (ch) {
                case '"':  ch = '"';  break;
                case '\\': ch = '\\'; break;
                case '/':  ch = '/';  break;
                case 'b':  ch = '\b'; break;
                case 'f':  ch = '\f'; break;
                case 'n':  ch = '\n'; break;
                case 'r':  ch = '\r'; break;
                case 't':  ch = '\t'; break;
                default:
                    return 0;
            }
        }

        if (ch < 0x20 || used + 1 >= output_size) {
            return 0;
        }

        output[used++] = (char)ch;
    }

    if (*position != '"') {
        return 0;
    }

    output[used] = '\0';
    return 1;
}

/* ---------------------------------------------------------
   JSON OUTPUT ESCAPING
   --------------------------------------------------------- */

static int json_append_escaped(
    char *output,
    size_t capacity,
    size_t *used,
    const char *input
) {
    for (size_t i = 0; input[i] != '\0'; i++) {
        const char *escaped = NULL;
        char temporary[2] = { input[i], '\0' };

        switch (input[i]) {
            case '"':  escaped = "\\\""; break;
            case '\\': escaped = "\\\\"; break;
            case '\n': escaped = "\\n";  break;
            case '\r': escaped = "\\r";  break;
            case '\t': escaped = "\\t";  break;
            default:
                if ((unsigned char)input[i] < 0x20) {
                    return 0;
                }
                escaped = temporary;
                break;
        }

        size_t length = strlen(escaped);

        if (*used + length >= capacity) {
            return 0;
        }

        memcpy(output + *used, escaped, length);
        *used += length;
    }

    return 1;
}

static void api_user_response(
    ApiResponse *response,
    int status,
    const User *user,
    const char *token
) {
    char body[1024];
    size_t used = 0;

    int written = snprintf(
        body,
        sizeof(body),
        "{\"success\":true,\"user\":{\"id\":%d,\"username\":\"",
        user->id
    );

    if (written <= 0 || (size_t)written >= sizeof(body)) {
        api_error(response, 500, "Response construction failed");
        return;
    }

    used = (size_t)written;

    if (!json_append_escaped(
            body, sizeof(body), &used, user->username)) {
        api_error(response, 500, "Response construction failed");
        return;
    }

    written = snprintf(
        body + used,
        sizeof(body) - used,
        "\",\"email\":\""
    );

    if (written <= 0 ||
        (size_t)written >= sizeof(body) - used) {
        api_error(response, 500, "Response construction failed");
        return;
    }

    used += (size_t)written;

    if (!json_append_escaped(
            body, sizeof(body), &used, user->email)) {
        api_error(response, 500, "Response construction failed");
        return;
    }

    written = snprintf(
        body + used,
        sizeof(body) - used,
        "\"}"
    );

    if (written <= 0 ||
        (size_t)written >= sizeof(body) - used) {
        api_error(response, 500, "Response construction failed");
        return;
    }

    used += (size_t)written;

    if (token != NULL) {
        written = snprintf(
            body + used,
            sizeof(body) - used,
            ",\"token\":\"%s\"",
            token
        );

        if (written <= 0 ||
            (size_t)written >= sizeof(body) - used) {
            api_error(response, 500, "Response construction failed");
            return;
        }

        used += (size_t)written;
    }

    if (used + 2 >= sizeof(body)) {
        api_error(response, 500, "Response construction failed");
        return;
    }

    body[used++] = '}';
    body[used] = '\0';

    api_set_response(response, status, body);
}

/* ---------------------------------------------------------
   AUTHORIZATION
   --------------------------------------------------------- */

static int get_authenticated_user(
    sqlite3 *db,
    const ApiRequest *request,
    User *user,
    char *token,
    size_t token_size
) {
    const char prefix[] = "Bearer ";

    if (strncmp(
            request->authorization,
            prefix,
            sizeof(prefix) - 1
        ) != 0) {
        return 0;
    }

    const char *provided_token =
        request->authorization + sizeof(prefix) - 1;

    size_t length = strlen(provided_token);

    if (length != SESSION_TOKEN_BYTES * 2 ||
        length + 1 > token_size) {
        return 0;
    }

    memcpy(token, provided_token, length + 1);

    return auth_validate_session(db, token, user) == MM_SUCCESS;
}

/* ---------------------------------------------------------
   REGISTRATION
   POST /api/auth/register
   --------------------------------------------------------- */

static void handle_register(
    sqlite3 *db,
    const ApiRequest *request,
    ApiResponse *response
) {
    char username[MAX_NAME_LENGTH];
    char email[MAX_EMAIL_LENGTH];
    char password[129];

    if (!json_get_string(
            request->body, "username",
            username, sizeof(username)) ||
        !json_get_string(
            request->body, "email",
            email, sizeof(email)) ||
        !json_get_string(
            request->body, "password",
            password, sizeof(password))) {
        api_error(response, 400, "Invalid registration data");
        return;
    }

    User user = {0};

    MMStatus result = auth_register(
        db,
        username,
        email,
        password,
        &user
    );

    if (result != MM_SUCCESS) {
        if (result == MM_INVALID_INPUT) {
            api_error(response, 400,
                "Invalid registration data or account already exists");
        } else {
            api_error(response, 500, "Registration failed");
        }

        return;
    }

    char token[SESSION_TOKEN_HEX_LENGTH];

    result = auth_create_session(
        db,
        user.id,
        token,
        sizeof(token)
    );

    if (result != MM_SUCCESS) {
        api_error(response, 500, "Account created but session creation failed");
        return;
    }

    api_user_response(response, 201, &user, token);
}

/* ---------------------------------------------------------
   LOGIN
   POST /api/auth/login
   --------------------------------------------------------- */

static void handle_login(
    sqlite3 *db,
    const ApiRequest *request,
    ApiResponse *response
) {
    char username[MAX_NAME_LENGTH];
    char password[129];

    if (!json_get_string(
            request->body, "username",
            username, sizeof(username)) ||
        !json_get_string(
            request->body, "password",
            password, sizeof(password))) {
        api_error(response, 400, "Invalid login data");
        return;
    }

    User user = {0};

    MMStatus result = auth_login(
        db,
        username,
        password,
        &user
    );

    if (result != MM_SUCCESS) {
        if (result == MM_INVALID_INPUT) {
            api_error(response, 401, "Invalid username or password");
        } else {
            api_error(response, 500, "Login failed");
        }

        return;
    }

    char token[SESSION_TOKEN_HEX_LENGTH];

    result = auth_create_session(
        db,
        user.id,
        token,
        sizeof(token)
    );

    if (result != MM_SUCCESS) {
        api_error(response, 500, "Session creation failed");
        return;
    }

    api_user_response(response, 200, &user, token);
}

/* ---------------------------------------------------------
   CURRENT USER
   GET /api/auth/me
   --------------------------------------------------------- */

static void handle_me(
    sqlite3 *db,
    const ApiRequest *request,
    ApiResponse *response
) {
    User user = {0};
    char token[SESSION_TOKEN_HEX_LENGTH];

    if (!get_authenticated_user(
            db, request, &user, token, sizeof(token))) {
        api_error(response, 401, "Authentication required");
        return;
    }

    api_user_response(response, 200, &user, NULL);
}

/* ---------------------------------------------------------
   LOGOUT
   POST /api/auth/logout
   --------------------------------------------------------- */

static void handle_logout(
    sqlite3 *db,
    const ApiRequest *request,
    ApiResponse *response
) {
    User user = {0};
    char token[SESSION_TOKEN_HEX_LENGTH];

    if (!get_authenticated_user(
            db, request, &user, token, sizeof(token))) {
        api_error(response, 401, "Authentication required");
        return;
    }

    MMStatus result = auth_logout(db, token);

    if (result != MM_SUCCESS) {
        api_error(response, 500, "Logout failed");
        return;
    }

    api_set_response(
        response,
        200,
        "{\"success\":true,\"message\":\"Logged out successfully\"}"
    );
}
/* Business route dispatcher declaration */
static void handle_business_routes(
    sqlite3 *db,
    const ApiRequest *request,
    ApiResponse *response
);

/* ---------------------------------------------------------
   MAIN ROUTER
   --------------------------------------------------------- */

void api_handle_request(
    sqlite3 *db,
    const ApiRequest *request,
    ApiResponse *response
) {
    if (request == NULL || response == NULL || db == NULL) {
        return;
    }

    if (strcmp(request->method, "GET") == 0 &&
        strcmp(request->path, "/api/health") == 0) {
        api_set_response(
            response,
            200,
            "{\"success\":true,\"application\":\"MarketMind\","
            "\"status\":\"running\"}"
        );
        return;
    }

    if (strcmp(request->method, "POST") == 0 &&
        strcmp(request->path, "/api/auth/register") == 0) {
        handle_register(db, request, response);
        return;
    }

    if (strcmp(request->method, "POST") == 0 &&
        strcmp(request->path, "/api/auth/login") == 0) {
        handle_login(db, request, response);
        return;
    }

    if (strcmp(request->method, "GET") == 0 &&
        strcmp(request->path, "/api/auth/me") == 0) {
        handle_me(db, request, response);
        return;
    }

    if (strcmp(request->method, "POST") == 0 &&
        strcmp(request->path, "/api/auth/logout") == 0) {
        handle_logout(db, request, response);
        return;
    }
    /*
     * BUSINESS ROUTES
     */
    if (strncmp(
            request->path,
            "/api/businesses",
            strlen("/api/businesses")) == 0 &&
        (request->path[strlen("/api/businesses")] == '\0' ||
         request->path[strlen("/api/businesses")] == '/')) {

        handle_business_routes(db, request, response);
        return;
    }

    api_error(response, 404, "API route not found");
}

/* ---------------------------------------------------------
   BUSINESS API
   --------------------------------------------------------- */

/*
 * Read a non-negative integer JSON property.
 *
 * Example:
 * {"starting_capital_minor_units": 1000000}
 */
static int json_get_int64(
    const char *json,
    const char *key,
    int64_t *output
) {
    if (json == NULL || key == NULL || output == NULL) {
        return 0;
    }

    char pattern[128];

    int length = snprintf(
        pattern,
        sizeof(pattern),
        "\"%s\"",
        key
    );

    if (length <= 0 || (size_t)length >= sizeof(pattern)) {
        return 0;
    }

    const char *position = strstr(json, pattern);

    if (position == NULL) {
        return 0;
    }

    position += strlen(pattern);

    while (isspace((unsigned char)*position)) {
        position++;
    }

    if (*position++ != ':') {
        return 0;
    }

    while (isspace((unsigned char)*position)) {
        position++;
    }

    if (*position < '0' || *position > '9') {
        return 0;
    }

    errno = 0;

    char *end = NULL;
    long long value = strtoll(position, &end, 10);

    if (errno == ERANGE || end == position || value < 0) {
        return 0;
    }

    while (isspace((unsigned char)*end)) {
        end++;
    }

    if (*end != ',' && *end != '}') {
        return 0;
    }

    *output = (int64_t)value;
    return 1;
}


/*
 * Append one serialized Business object to a JSON buffer.
 */
static int api_append_business(
    char *output,
    size_t capacity,
    size_t *used,
    const Business *business
) {
    int written = snprintf(
        output + *used,
        capacity - *used,
        "{\"id\":%d,\"name\":\"",
        business->id
    );

    if (written <= 0 ||
        (size_t)written >= capacity - *used) {
        return 0;
    }

    *used += (size_t)written;

    if (!json_append_escaped(
            output,
            capacity,
            used,
            business->name)) {
        return 0;
    }

    written = snprintf(
        output + *used,
        capacity - *used,
        "\",\"owner_user_id\":%d,"
        "\"starting_capital_minor_units\":%lld,"
        "\"current_capital_minor_units\":%lld,"
        "\"currency_code\":\"%s\","
        "\"minor_unit_digits\":%d}",
        business->owner_user_id,
        (long long)business->starting_capital_minor_units,
        (long long)business->current_capital_minor_units,
        business->currency_code,
        business->minor_unit_digits
    );

    if (written <= 0 ||
        (size_t)written >= capacity - *used) {
        return 0;
    }

    *used += (size_t)written;
    return 1;
}


/*
 * POST /api/businesses
 *
 * Required JSON:
 * {
 *   "name": "My Shop",
 *   "starting_capital_minor_units": 1000000
 * }
 *
 * Optional:
 * "currency_code": "USD"
 *
 * If currency_code is omitted, THB is used.
 */
static void handle_business_create(
    sqlite3 *db,
    const ApiRequest *request,
    ApiResponse *response,
    const User *user
) {
    char name[MAX_NAME_LENGTH];
    char currency_code[4];

    int64_t starting_capital = 0;

    if (!json_get_string(
            request->body,
            "name",
            name,
            sizeof(name)) ||
        !json_get_int64(
            request->body,
            "starting_capital_minor_units",
            &starting_capital)) {
        api_error(response, 400, "Invalid business data");
        return;
    }

    Business business = {0};

    MMStatus result;

    /*
     * Currency is optional.
     * The default business currency is THB.
     */
    if (strstr(request->body, "\"currency_code\"") != NULL) {
        if (!json_get_string(
                request->body,
                "currency_code",
                currency_code,
                sizeof(currency_code))) {
            api_error(response, 400, "Invalid currency code");
            return;
        }

        result = business_create_with_currency(
            db,
            user->id,
            name,
            starting_capital,
            currency_code,
            &business
        );
    } else {
        result = business_create(
            db,
            user->id,
            name,
            starting_capital,
            &business
        );
    }

    if (result != MM_SUCCESS) {
        if (result == MM_INVALID_INPUT) {
            api_error(response, 400, "Invalid business data or currency");
        } else if (result == MM_NOT_FOUND) {
            api_error(response, 404, "User not found");
        } else {
            api_error(response, 500, "Business creation failed");
        }

        return;
    }

    char body[2048];

    size_t used = 0;

    int written = snprintf(
        body,
        sizeof(body),
        "{\"success\":true,\"business\":"
    );

    if (written <= 0 || (size_t)written >= sizeof(body)) {
        api_error(response, 500, "Response construction failed");
        return;
    }

    used = (size_t)written;

    if (!api_append_business(
            body,
            sizeof(body),
            &used,
            &business)) {
        api_error(response, 500, "Response construction failed");
        return;
    }

    written = snprintf(
        body + used,
        sizeof(body) - used,
        "}"
    );

    if (written <= 0 ||
        (size_t)written >= sizeof(body) - used) {
        api_error(response, 500, "Response construction failed");
        return;
    }

    api_set_response(response, 201, body);
}


/*
 * GET /api/businesses
 *
 * List only businesses owned by the authenticated user.
 */
static void handle_business_list(
    sqlite3 *db,
    ApiResponse *response,
    const User *user
) {
    const char *sql =
        "SELECT id, owner_user_id, name, "
        "starting_capital_minor_units, "
        "current_capital_minor_units, "
        "currency_code, minor_unit_digits "
        "FROM businesses "
        "WHERE owner_user_id = ? "
        "ORDER BY id ASC;";

    sqlite3_stmt *stmt = NULL;

    if (sqlite3_prepare_v2(
            db,
            sql,
            -1,
            &stmt,
            NULL) != SQLITE_OK) {
        api_error(response, 500, "Could not retrieve businesses");
        return;
    }

    sqlite3_bind_int(stmt, 1, user->id);

    char body[API_BODY_SIZE];

    size_t used = 0;

    int written = snprintf(
        body,
        sizeof(body),
        "{\"success\":true,\"businesses\":["
    );

    if (written <= 0 || (size_t)written >= sizeof(body)) {
        sqlite3_finalize(stmt);
        api_error(response, 500, "Response construction failed");
        return;
    }

    used = (size_t)written;

    int first = 1;
    int result;

    while ((result = sqlite3_step(stmt)) == SQLITE_ROW) {
        Business business = {0};

        const unsigned char *name =
            sqlite3_column_text(stmt, 2);

        const unsigned char *currency =
            sqlite3_column_text(stmt, 5);

        if (name == NULL || currency == NULL) {
            sqlite3_finalize(stmt);
            api_error(response, 500, "Invalid business record");
            return;
        }

        business.id = sqlite3_column_int(stmt, 0);
        business.owner_user_id = sqlite3_column_int(stmt, 1);

        snprintf(
            business.name,
            sizeof(business.name),
            "%s",
            name
        );

        business.starting_capital_minor_units =
            sqlite3_column_int64(stmt, 3);

        business.current_capital_minor_units =
            sqlite3_column_int64(stmt, 4);

        snprintf(
            business.currency_code,
            sizeof(business.currency_code),
            "%s",
            currency
        );

        business.minor_unit_digits =
            sqlite3_column_int(stmt, 6);

        if (!first) {
            if (used + 1 >= sizeof(body)) {
                sqlite3_finalize(stmt);
                api_error(response, 500, "Response too large");
                return;
            }

            body[used++] = ',';
            body[used] = '\0';
        }

        if (!api_append_business(
                body,
                sizeof(body),
                &used,
                &business)) {
            sqlite3_finalize(stmt);
            api_error(response, 500, "Response too large");
            return;
        }

        first = 0;
    }

    sqlite3_finalize(stmt);

    if (result != SQLITE_DONE) {
        api_error(response, 500, "Could not retrieve businesses");
        return;
    }

    written = snprintf(
        body + used,
        sizeof(body) - used,
        "]}"
    );

    if (written <= 0 ||
        (size_t)written >= sizeof(body) - used) {
        api_error(response, 500, "Response construction failed");
        return;
    }

    api_set_response(response, 200, body);
}


/*
 * GET /api/businesses/{id}
 *
 * business_get() checks both business ID and owner ID.
 */
static void handle_business_get(
    sqlite3 *db,
    const char *path,
    ApiResponse *response,
    const User *user
) {
    const char *id_text = path + strlen("/api/businesses/");

    if (*id_text == '\0') {
        api_error(response, 400, "Invalid business ID");
        return;
    }

    errno = 0;

    char *end = NULL;
    long business_id = strtol(id_text, &end, 10);

    if (errno == ERANGE ||
        end == id_text ||
        *end != '\0' ||
        business_id <= 0 ||
        business_id > INT_MAX) {
        api_error(response, 400, "Invalid business ID");
        return;
    }

    Business business = {0};

    MMStatus result = business_get(
        db,
        user->id,
        (int)business_id,
        &business
    );

    if (result != MM_SUCCESS) {
        if (result == MM_NOT_FOUND) {
            api_error(response, 404, "Business not found");
        } else {
            api_error(response, 500, "Could not retrieve business");
        }

        return;
    }

    char body[2048];

    size_t used = 0;

    int written = snprintf(
        body,
        sizeof(body),
        "{\"success\":true,\"business\":"
    );

    if (written <= 0 || (size_t)written >= sizeof(body)) {
        api_error(response, 500, "Response construction failed");
        return;
    }

    used = (size_t)written;

    if (!api_append_business(
            body,
            sizeof(body),
            &used,
            &business)) {
        api_error(response, 500, "Response construction failed");
        return;
    }

    written = snprintf(
        body + used,
        sizeof(body) - used,
        "}"
    );

    if (written <= 0 ||
        (size_t)written >= sizeof(body) - used) {
        api_error(response, 500, "Response construction failed");
        return;
    }

    api_set_response(response, 200, body);
}


/*
 * Business route dispatcher.
 */
static void handle_business_routes(
    sqlite3 *db,
    const ApiRequest *request,
    ApiResponse *response
) {
    User user = {0};
    char token[SESSION_TOKEN_HEX_LENGTH];

    if (!get_authenticated_user(
            db,
            request,
            &user,
            token,
            sizeof(token))) {
        api_error(response, 401, "Authentication required");
        return;
    }

    if (strcmp(request->path, "/api/businesses") == 0) {
        if (strcmp(request->method, "POST") == 0) {
            handle_business_create(db, request, response, &user);
        } else if (strcmp(request->method, "GET") == 0) {
            handle_business_list(db, response, &user);
        } else {
            api_error(response, 405, "Method not allowed");
        }

        return;
    }

    if (strncmp(
            request->path,
            "/api/businesses/",
            strlen("/api/businesses/")) == 0) {
        if (strcmp(request->method, "GET") == 0) {
            handle_business_get(
                db,
                request->path,
                response,
                &user
            );
        } else {
            api_error(response, 405, "Method not allowed");
        }

        return;
    }

    api_error(response, 404, "Business route not found");
}
