
#include "api.h"
#include "auth.h"
#include "common.h"
#include "business.h"
#include "inventory.h"
#include "finance.h"
#include "sales.h"
#include "simulation.h"
#include <stdarg.h>

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <ctype.h>
#include <errno.h>
#include <limits.h>
#include <stdint.h>

/* =========================================================
   RESPONSE HELPERS
   ========================================================= */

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

/* =========================================================
   JSON HELPERS
   ========================================================= */

/* Read a string property from a flat JSON object. */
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
 * Read a signed 64-bit integer JSON property.
 *
 * Unlike json_get_int64(), this also accepts negative values.
 * Used for values such as profit, which can represent a loss.
 */
static int json_get_signed_int64(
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

    errno = 0;

    char *end = NULL;
    long long value = strtoll(position, &end, 10);

    if (errno == ERANGE || end == position) {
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
 * Read a finite JSON number, including decimal values.
 *
 * Example:
 * {"rate_percent": 5.5}
 */
static int json_get_double(
    const char *json,
    const char *key,
    double *output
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

    errno = 0;

    char *end = NULL;
    double value = strtod(position, &end);

    if (end == position || errno == ERANGE || !isfinite(value)) {
        return 0;
    }

    while (isspace((unsigned char)*end)) {
        end++;
    }

    if (*end != ',' && *end != '}') {
        return 0;
    }

    *output = value;
    return 1;
}

/* Append a JSON-escaped string to an output buffer. */
static int json_append_escaped(
    char *output,
    size_t capacity,
    size_t *used,
    const char *input
) {
    if (output == NULL || used == NULL || input == NULL ||
        *used >= capacity) {
        return 0;
    }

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
/* Safely append formatted text to a JSON response buffer. */
static int api_append_format(
    char *output,
    size_t capacity,
    size_t *used,
    const char *format,
    ...
) {
    if (output == NULL || used == NULL ||
        format == NULL || *used >= capacity) {
        return 0;
    }

    va_list args;
    va_start(args, format);

    int written = vsnprintf(
        output + *used,
        capacity - *used,
        format,
        args
    );

    va_end(args);

    if (written < 0 || (size_t)written >= capacity - *used) {
        return 0;
    }

    *used += (size_t)written;
    return 1;
}

/* =========================================================
   AUTHENTICATION
   ========================================================= */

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

/* =========================================================
   USER RESPONSE
   ========================================================= */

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

/* =========================================================
   REGISTRATION
   POST /api/auth/register
   ========================================================= */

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
            api_error(
                response,
                400,
                "Invalid registration data or account already exists"
            );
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
        api_error(
            response,
            500,
            "Account created but session creation failed"
        );
        return;
    }

    api_user_response(response, 201, &user, token);
}

/* =========================================================
   LOGIN
   POST /api/auth/login
   ========================================================= */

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

/* =========================================================
   CURRENT USER
   GET /api/auth/me
   ========================================================= */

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

/* =========================================================
   LOGOUT
   POST /api/auth/logout
   ========================================================= */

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

/* =========================================================
   BUSINESS SERIALIZATION
   ========================================================= */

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
            output, capacity, used, business->name)) {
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

/* =========================================================
   BUSINESS CREATE
   POST /api/businesses
   ========================================================= */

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
            request->body, "name",
            name, sizeof(name)) ||
        !json_get_int64(
            request->body,
            "starting_capital_minor_units",
            &starting_capital)) {
        api_error(response, 400, "Invalid business data");
        return;
    }

    Business business = {0};
    MMStatus result;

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
            body, sizeof(body), &used, &business)) {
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

/* =========================================================
   BUSINESS LIST
   GET /api/businesses
   ========================================================= */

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
            db, sql, -1, &stmt, NULL) != SQLITE_OK) {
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
            (const char *)name
        );

        business.starting_capital_minor_units =
            sqlite3_column_int64(stmt, 3);

        business.current_capital_minor_units =
            sqlite3_column_int64(stmt, 4);

        snprintf(
            business.currency_code,
            sizeof(business.currency_code),
            "%s",
            (const char *)currency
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
                body, sizeof(body), &used, &business)) {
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

/* =========================================================
   BUSINESS GET
   GET /api/businesses/{business_id}
   ========================================================= */

static void handle_business_get(
    sqlite3 *db,
    int business_id,
    ApiResponse *response,
    const User *user
) {
    Business business = {0};

    MMStatus result = business_get(
        db,
        user->id,
        business_id,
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
            body, sizeof(body), &used, &business)) {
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


/* =========================================================
   INVENTORY API
   ========================================================= */

#define API_MAX_PRODUCTS 256

/* Serialize one Product. */
static int api_append_product(
    char *output,
    size_t capacity,
    size_t *used,
    const Product *product
) {
    if (*used >= capacity) {
        return 0;
    }

    int written = snprintf(
        output + *used,
        capacity - *used,
        "{\"id\":%d,\"business_id\":%d,\"name\":\"",
        product->id,
        product->business_id
    );

    if (written <= 0 ||
        (size_t)written >= capacity - *used) {
        return 0;
    }

    *used += (size_t)written;

    if (!json_append_escaped(
            output, capacity, used, product->name)) {
        return 0;
    }

    written = snprintf(
        output + *used,
        capacity - *used,
        "\",\"cost_price_minor_units\":%lld,"
        "\"selling_price_minor_units\":%lld,"
        "\"stock_quantity\":%d}",
        (long long)product->cost_price_minor_units,
        (long long)product->selling_price_minor_units,
        product->stock_quantity
    );

    if (written <= 0 ||
        (size_t)written >= capacity - *used) {
        return 0;
    }

    *used += (size_t)written;
    return 1;
}

/* Parse a positive integer ID from a URL path. */
static int api_parse_path_id(
    const char *text,
    const char **end_position,
    int *id
) {
    if (text == NULL || end_position == NULL || id == NULL) {
        return 0;
    }

    errno = 0;

    char *end = NULL;
    long value = strtol(text, &end, 10);

    if (errno == ERANGE ||
        end == text ||
        value <= 0 ||
        value > INT_MAX) {
        return 0;
    }

    *id = (int)value;
    *end_position = end;

    return 1;
}

/* GET /api/businesses/{business_id}/removals */
static void handle_inventory_removals(
    sqlite3 *db,
    ApiResponse *response,
    const User *user,
    int business_id
) {
    sqlite3_stmt *stmt = NULL;

    /* Verify that this business belongs to the authenticated user. */
    const char *ownership_sql =
        "SELECT 1 FROM businesses "
        "WHERE id = ?1 AND owner_user_id = ?2";

    if (sqlite3_prepare_v2(
            db, ownership_sql, -1, &stmt, NULL) != SQLITE_OK) {
        api_error(response, 500, "Could not verify business ownership");
        return;
    }

    sqlite3_bind_int(stmt, 1, business_id);
    sqlite3_bind_int(stmt, 2, user->id);

    int step_result = sqlite3_step(stmt);
    sqlite3_finalize(stmt);
    stmt = NULL;

    if (step_result == SQLITE_DONE) {
        api_error(response, 404, "Business not found");
        return;
    }

    if (step_result != SQLITE_ROW) {
        api_error(response, 500, "Could not verify business ownership");
        return;
    }

  
    /* Retrieve the latest 100 removal records from the unified ledger. */
    const char *history_sql =
        "SELECT id, product_id, product_name, quantity, "
        "unit_cost_minor_units, value_minor_units, "
        "old_stock, new_stock, reason, note, created_at "
        "FROM stock_movements "
        "WHERE business_id = ?1 "
        "AND movement_type = 'REMOVAL' "
        "ORDER BY id DESC LIMIT 100";


    if (sqlite3_prepare_v2(
            db, history_sql, -1, &stmt, NULL) != SQLITE_OK) {
        api_error(response, 500, "Could not retrieve stock history");
        return;
    }

    sqlite3_bind_int(stmt, 1, business_id);

    char body[API_BODY_SIZE];
    size_t used = 0;

    int written = snprintf(
        body, sizeof(body),
        "{\"success\":true,\"removals\":["
    );

    if (written <= 0 || (size_t)written >= sizeof(body)) {
        sqlite3_finalize(stmt);
        api_error(response, 500, "Response construction failed");
        return;
    }

    used = (size_t)written;

    size_t count = 0;

    while ((step_result = sqlite3_step(stmt)) == SQLITE_ROW) {
        if (count > 0) {
            if (used + 1 >= sizeof(body)) {
                sqlite3_finalize(stmt);
                api_error(response, 500, "Response too large");
                return;
            }

            body[used++] = ',';
            body[used] = '\0';
        }

        /* Record ID and nullable product ID. */
        written = snprintf(
            body + used, sizeof(body) - used,
            "{\"id\":%d,\"product_id\":",
            sqlite3_column_int(stmt, 0)
        );

        if (written <= 0 ||
            (size_t)written >= sizeof(body) - used) {
            sqlite3_finalize(stmt);
            api_error(response, 500, "Response too large");
            return;
        }
        used += (size_t)written;

        if (sqlite3_column_type(stmt, 1) == SQLITE_NULL) {
            written = snprintf(
                body + used, sizeof(body) - used, "null"
            );
        } else {
            written = snprintf(
                body + used, sizeof(body) - used,
                "%d", sqlite3_column_int(stmt, 1)
            );
        }

        if (written <= 0 ||
            (size_t)written >= sizeof(body) - used) {
            sqlite3_finalize(stmt);
            api_error(response, 500, "Response too large");
            return;
        }
        used += (size_t)written;

        /* Product name. */
        written = snprintf(
            body + used, sizeof(body) - used,
            ",\"product_name\":\""
        );

        if (written <= 0 ||
            (size_t)written >= sizeof(body) - used) {
            sqlite3_finalize(stmt);
            api_error(response, 500, "Response too large");
            return;
        }
        used += (size_t)written;

        const char *product_name =
            (const char *)sqlite3_column_text(stmt, 2);

        if (!json_append_escaped(
                body, sizeof(body), &used, product_name)) {
            sqlite3_finalize(stmt);
            api_error(response, 500, "Response too large");
            return;
        }
        body[used] = '\0';

        /* Numeric fields. */
        written = snprintf(
            body + used, sizeof(body) - used,
            "\",\"quantity\":%d,"
            "\"unit_cost_minor_units\":%lld,"
            "\"value_minor_units\":%lld,"
            "\"old_stock\":%d,"
            "\"new_stock\":%d,"
            "\"reason\":\"",
            sqlite3_column_int(stmt, 3),
            (long long)sqlite3_column_int64(stmt, 4),
            (long long)sqlite3_column_int64(stmt, 5),
            sqlite3_column_int(stmt, 6),
            sqlite3_column_int(stmt, 7)
        );

        if (written <= 0 ||
            (size_t)written >= sizeof(body) - used) {
            sqlite3_finalize(stmt);
            api_error(response, 500, "Response too large");
            return;
        }
        used += (size_t)written;

        /* Reason. */
        const char *reason =
            (const char *)sqlite3_column_text(stmt, 8);

        if (!json_append_escaped(
                body, sizeof(body), &used, reason)) {
            sqlite3_finalize(stmt);
            api_error(response, 500, "Response too large");
            return;
        }
        body[used] = '\0';

        /* Note. */
        written = snprintf(
            body + used, sizeof(body) - used,
            "\",\"note\":\""
        );

        if (written <= 0 ||
            (size_t)written >= sizeof(body) - used) {
            sqlite3_finalize(stmt);
            api_error(response, 500, "Response too large");
            return;
        }
        used += (size_t)written;

        const char *note =
            (const char *)sqlite3_column_text(stmt, 9);

        if (!json_append_escaped(
                body, sizeof(body), &used, note)) {
            sqlite3_finalize(stmt);
            api_error(response, 500, "Response too large");
            return;
        }
        body[used] = '\0';

        /* Timestamp and end of record. */
        written = snprintf(
            body + used, sizeof(body) - used,
            "\",\"created_at\":\""
        );

        if (written <= 0 ||
            (size_t)written >= sizeof(body) - used) {
            sqlite3_finalize(stmt);
            api_error(response, 500, "Response too large");
            return;
        }
        used += (size_t)written;

        const char *created_at =
            (const char *)sqlite3_column_text(stmt, 10);

        if (!json_append_escaped(
                body, sizeof(body), &used, created_at)) {
            sqlite3_finalize(stmt);
            api_error(response, 500, "Response too large");
            return;
        }

        written = snprintf(
            body + used, sizeof(body) - used, "\"}"
        );

        if (written <= 0 ||
            (size_t)written >= sizeof(body) - used) {
            sqlite3_finalize(stmt);
            api_error(response, 500, "Response too large");
            return;
        }

        used += (size_t)written;
        count++;
    }

    sqlite3_finalize(stmt);

    if (step_result != SQLITE_DONE) {
        api_error(response, 500, "Could not retrieve stock history");
        return;
    }

    written = snprintf(
        body + used, sizeof(body) - used, "]}"
    );

    if (written <= 0 ||
        (size_t)written >= sizeof(body) - used) {
        api_error(response, 500, "Response construction failed");
        return;
    }

    api_set_response(response, 200, body);
}


/* GET /api/businesses/{business_id}/stock-movements */
static void handle_stock_movements(
    sqlite3 *db,
    ApiResponse *response,
    const User *user,
    int business_id
) {
    sqlite3_stmt *stmt = NULL;

    /* Verify that this business belongs to the authenticated user. */
    const char *ownership_sql =
        "SELECT 1 FROM businesses "
        "WHERE id = ?1 AND owner_user_id = ?2";

    if (sqlite3_prepare_v2(
            db, ownership_sql, -1, &stmt, NULL) != SQLITE_OK) {
        api_error(response, 500, "Could not verify business ownership");
        return;
    }

    sqlite3_bind_int(stmt, 1, business_id);
    sqlite3_bind_int(stmt, 2, user->id);

    int step_result = sqlite3_step(stmt);
    sqlite3_finalize(stmt);
    stmt = NULL;

    if (step_result == SQLITE_DONE) {
        api_error(response, 404, "Business not found");
        return;
    }

    if (step_result != SQLITE_ROW) {
        api_error(response, 500, "Could not verify business ownership");
        return;
    }

    /* Retrieve the latest 100 movements from the unified ledger. */
    const char *history_sql =
        "SELECT id, product_id, product_name, movement_type, direction, "
        "quantity, unit_cost_minor_units, value_minor_units, "
        "old_stock, new_stock, reason, note, created_at "
        "FROM stock_movements "
        "WHERE business_id = ?1 "
        "ORDER BY id DESC LIMIT 100";

    if (sqlite3_prepare_v2(
            db, history_sql, -1, &stmt, NULL) != SQLITE_OK) {
        api_error(response, 500, "Could not retrieve stock movements");
        return;
    }

    sqlite3_bind_int(stmt, 1, business_id);

    char body[API_BODY_SIZE];
    size_t used = 0;

    int written = snprintf(
        body, sizeof(body),
        "{\"success\":true,\"movements\":["
    );

    if (written <= 0 || (size_t)written >= sizeof(body)) {
        sqlite3_finalize(stmt);
        api_error(response, 500, "Response construction failed");
        return;
    }

    used = (size_t)written;
    size_t count = 0;

    while ((step_result = sqlite3_step(stmt)) == SQLITE_ROW) {
        if (count > 0) {
            if (used + 1 >= sizeof(body)) {
                sqlite3_finalize(stmt);
                api_error(response, 500, "Response too large");
                return;
            }

            body[used++] = ',';
            body[used] = '\0';
        }

        /* Record ID and nullable product ID. */
        written = snprintf(
            body + used, sizeof(body) - used,
            "{\"id\":%d,\"product_id\":",
            sqlite3_column_int(stmt, 0)
        );

        if (written <= 0 ||
            (size_t)written >= sizeof(body) - used) {
            sqlite3_finalize(stmt);
            api_error(response, 500, "Response too large");
            return;
        }
        used += (size_t)written;

        if (sqlite3_column_type(stmt, 1) == SQLITE_NULL) {
            written = snprintf(
                body + used, sizeof(body) - used, "null"
            );
        } else {
            written = snprintf(
                body + used, sizeof(body) - used,
                "%d", sqlite3_column_int(stmt, 1)
            );
        }

        if (written <= 0 ||
            (size_t)written >= sizeof(body) - used) {
            sqlite3_finalize(stmt);
            api_error(response, 500, "Response too large");
            return;
        }
        used += (size_t)written;

        /* Product name. */
        written = snprintf(
            body + used, sizeof(body) - used,
            ",\"product_name\":\""
        );

        if (written <= 0 ||
            (size_t)written >= sizeof(body) - used) {
            sqlite3_finalize(stmt);
            api_error(response, 500, "Response too large");
            return;
        }
        used += (size_t)written;

        const char *product_name =
            (const char *)sqlite3_column_text(stmt, 2);

        if (!json_append_escaped(
                body, sizeof(body), &used, product_name)) {
            sqlite3_finalize(stmt);
            api_error(response, 500, "Response too large");
            return;
        }
        body[used] = '\0';

        /* Movement type. */
        written = snprintf(
            body + used, sizeof(body) - used,
            "\",\"movement_type\":\""
        );

        if (written <= 0 ||
            (size_t)written >= sizeof(body) - used) {
            sqlite3_finalize(stmt);
            api_error(response, 500, "Response too large");
            return;
        }
        used += (size_t)written;

        const char *movement_type =
            (const char *)sqlite3_column_text(stmt, 3);

        if (!json_append_escaped(
                body, sizeof(body), &used, movement_type)) {
            sqlite3_finalize(stmt);
            api_error(response, 500, "Response too large");
            return;
        }
        body[used] = '\0';

        /* Movement direction. */
        written = snprintf(
            body + used, sizeof(body) - used,
            "\",\"direction\":\""
        );

        if (written <= 0 ||
            (size_t)written >= sizeof(body) - used) {
            sqlite3_finalize(stmt);
            api_error(response, 500, "Response too large");
            return;
        }
        used += (size_t)written;

        const char *direction =
            (const char *)sqlite3_column_text(stmt, 4);

        if (!json_append_escaped(
                body, sizeof(body), &used, direction)) {
            sqlite3_finalize(stmt);
            api_error(response, 500, "Response too large");
            return;
        }
        body[used] = '\0';

        /* Numeric fields. */
        written = snprintf(
            body + used, sizeof(body) - used,
            "\",\"quantity\":%d,"
            "\"unit_cost_minor_units\":%lld,"
            "\"value_minor_units\":%lld,"
            "\"old_stock\":%d,"
            "\"new_stock\":%d,"
            "\"reason\":\"",
            sqlite3_column_int(stmt, 5),
            (long long)sqlite3_column_int64(stmt, 6),
            (long long)sqlite3_column_int64(stmt, 7),
            sqlite3_column_int(stmt, 8),
            sqlite3_column_int(stmt, 9)
        );

        if (written <= 0 ||
            (size_t)written >= sizeof(body) - used) {
            sqlite3_finalize(stmt);
            api_error(response, 500, "Response too large");
            return;
        }
        used += (size_t)written;

        /* Reason. */
        const char *reason =
            (const char *)sqlite3_column_text(stmt, 10);

        if (!json_append_escaped(
                body, sizeof(body), &used, reason)) {
            sqlite3_finalize(stmt);
            api_error(response, 500, "Response too large");
            return;
        }
        body[used] = '\0';

        /* Note. */
        written = snprintf(
            body + used, sizeof(body) - used,
            "\",\"note\":\""
        );

        if (written <= 0 ||
            (size_t)written >= sizeof(body) - used) {
            sqlite3_finalize(stmt);
            api_error(response, 500, "Response too large");
            return;
        }
        used += (size_t)written;

        const char *note =
            (const char *)sqlite3_column_text(stmt, 11);

        if (!json_append_escaped(
                body, sizeof(body), &used, note)) {
            sqlite3_finalize(stmt);
            api_error(response, 500, "Response too large");
            return;
        }
        body[used] = '\0';

        /* Timestamp and end of record. */
        written = snprintf(
            body + used, sizeof(body) - used,
            "\",\"created_at\":\""
        );

        if (written <= 0 ||
            (size_t)written >= sizeof(body) - used) {
            sqlite3_finalize(stmt);
            api_error(response, 500, "Response too large");
            return;
        }
        used += (size_t)written;

        const char *created_at =
            (const char *)sqlite3_column_text(stmt, 12);

        if (!json_append_escaped(
                body, sizeof(body), &used, created_at)) {
            sqlite3_finalize(stmt);
            api_error(response, 500, "Response too large");
            return;
        }

        written = snprintf(
            body + used, sizeof(body) - used, "\"}"
        );

        if (written <= 0 ||
            (size_t)written >= sizeof(body) - used) {
            sqlite3_finalize(stmt);
            api_error(response, 500, "Response too large");
            return;
        }

        used += (size_t)written;
        count++;
    }

    sqlite3_finalize(stmt);

    if (step_result != SQLITE_DONE) {
        api_error(response, 500, "Could not retrieve stock movements");
        return;
    }

    written = snprintf(
        body + used, sizeof(body) - used, "]}"
    );

    if (written <= 0 ||
        (size_t)written >= sizeof(body) - used) {
        api_error(response, 500, "Response construction failed");
        return;
    }

    api_set_response(response, 200, body);
}
/* GET /api/businesses/{business_id}/events */
static void handle_event_history(
    sqlite3 *db,
    ApiResponse *response,
    const User *user,
    int business_id
) {
    MarketEvent events[100];
    size_t count = 0;

    MMStatus status = finance_get_event_history(
        db,
        user->id,
        business_id,
        events,
        100,
        &count
    );

    if (status == MM_NOT_FOUND) {
        api_error(response, 404, "Business not found");
        return;
    }

    if (status == MM_INVALID_INPUT) {
        api_error(response, 400, "Invalid event history request");
        return;
    }

    if (status != MM_SUCCESS) {
        api_error(response, 500, "Could not retrieve event history");
        return;
    }

    char body[API_BODY_SIZE];
    size_t used = 0;

    if (!api_append_format(
            body, sizeof(body), &used,
            "{\"success\":true,\"events\":["
        )) {
        api_error(response, 500, "Response construction failed");
        return;
    }

    for (size_t i = 0; i < count; i++) {
        if (i > 0 &&
            !api_append_format(body, sizeof(body), &used, ",")) {
            api_error(response, 500, "Response too large");
            return;
        }

        if (!api_append_format(
                body, sizeof(body), &used,
                "{\"id\":%d,\"business_id\":%d,\"event_type\":\"",
                events[i].id,
                events[i].business_id
            ) ||
            !json_append_escaped(
                body, sizeof(body), &used, events[i].event_type
            ) ||
            !api_append_format(
                body, sizeof(body), &used,
                "\",\"description\":\""
            ) ||
            !json_append_escaped(
                body, sizeof(body), &used, events[i].description
            ) ||
            !api_append_format(
                body, sizeof(body), &used,
                "\",\"rate_percent\":%.2f,"
                "\"products_affected\":%d,"
                "\"units_lost\":%d,"
                "\"created_at\":\"",
                events[i].rate_percent,
                events[i].products_affected,
                events[i].units_lost
            ) ||
            !json_append_escaped(
                body, sizeof(body), &used, events[i].created_at
            ) ||
            !api_append_format(
                body, sizeof(body), &used, "\"}"
            )) {
            api_error(response, 500, "Response too large");
            return;
        }
    }

    if (!api_append_format(
            body, sizeof(body), &used, "]}"
        )) {
        api_error(response, 500, "Response too large");
        return;
    }

    api_set_response(response, 200, body);
}


/* GET /api/businesses/{business_id}/events/{event_id}/items */
static void handle_event_items(
    sqlite3 *db,
    ApiResponse *response,
    const User *user,
    int business_id,
    int event_id
) {
    MarketEventItem items[100];
    size_t count = 0;

    MMStatus status = finance_get_event_items(
        db,
        user->id,
        business_id,
        event_id,
        items,
        100,
        &count
    );

    if (status == MM_NOT_FOUND) {
        api_error(response, 404, "Event not found");
        return;
    }

    if (status == MM_INVALID_INPUT) {
        api_error(response, 400, "Invalid event items request");
        return;
    }

    if (status != MM_SUCCESS) {
        api_error(response, 500, "Could not retrieve event items");
        return;
    }

    char body[API_BODY_SIZE];
    size_t used = 0;

    if (!api_append_format(
            body, sizeof(body), &used,
            "{\"success\":true,\"items\":["
        )) {
        api_error(response, 500, "Response construction failed");
        return;
    }

    for (size_t i = 0; i < count; i++) {
        if (i > 0 &&
            !api_append_format(body, sizeof(body), &used, ",")) {
            api_error(response, 500, "Response too large");
            return;
        }

        if (!api_append_format(
                body, sizeof(body), &used,
                "{\"id\":%d,\"event_id\":%d,\"product_id\":%d,"
                "\"product_name\":\"",
                items[i].id,
                items[i].event_id,
                items[i].product_id
            ) ||
            !json_append_escaped(
                body, sizeof(body), &used, items[i].product_name
            ) ||
            !api_append_format(
                body, sizeof(body), &used,
                "\",\"old_cost_minor_units\":%lld,"
                "\"new_cost_minor_units\":%lld,"
                "\"old_selling_minor_units\":%lld,"
                "\"new_selling_minor_units\":%lld,"
                "\"old_stock\":%d,"
                "\"new_stock\":%d}",
                (long long)items[i].old_cost_minor_units,
                (long long)items[i].new_cost_minor_units,
                (long long)items[i].old_selling_minor_units,
                (long long)items[i].new_selling_minor_units,
                items[i].old_stock,
                items[i].new_stock
            )) {
            api_error(response, 500, "Response too large");
            return;
        }
    }

    if (!api_append_format(
            body, sizeof(body), &used, "]}"
        )) {
        api_error(response, 500, "Response too large");
        return;
    }

    api_set_response(response, 200, body);
}


/* GET /api/businesses/{business_id}/products */
static void handle_inventory_list(
    sqlite3 *db,
    ApiResponse *response,
    const User *user,
    int business_id
) {
    Product products[API_MAX_PRODUCTS];
    size_t count = 0;

    MMStatus result = inventory_list_products(
        db,
        user->id,
        business_id,
        products,
        API_MAX_PRODUCTS,
        &count
    );

    if (result != MM_SUCCESS) {
        if (result == MM_NOT_FOUND) {
            api_error(response, 404, "Business not found");
        } else if (result == MM_INVALID_INPUT) {
            api_error(response, 500, "Product list exceeds the current API limit");
        } else {
            api_error(response, 500, "Could not retrieve products");
        }

        return;
    }

    char body[API_BODY_SIZE];
    size_t used = 0;

    int written = snprintf(
        body,
        sizeof(body),
        "{\"success\":true,\"products\":["
    );

    if (written <= 0 || (size_t)written >= sizeof(body)) {
        api_error(response, 500, "Response construction failed");
        return;
    }

    used = (size_t)written;

    for (size_t i = 0; i < count; i++) {
        if (i > 0) {
            if (used + 1 >= sizeof(body)) {
                api_error(response, 500, "Response too large");
                return;
            }

            body[used++] = ',';
            body[used] = '\0';
        }

        if (!api_append_product(
                body, sizeof(body), &used, &products[i])) {
            api_error(response, 500, "Response too large");
            return;
        }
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

/* POST /api/businesses/{business_id}/products */
static void handle_inventory_add(
    sqlite3 *db,
    const ApiRequest *request,
    ApiResponse *response,
    const User *user,
    int business_id
) {
    char name[MAX_NAME_LENGTH];

    int64_t cost_price = 0;
    int64_t selling_price = 0;
    int64_t stock_quantity = 0;

    if (!json_get_string(
            request->body, "name",
            name, sizeof(name)) ||
        !json_get_int64(
            request->body, "cost_price_minor_units",
            &cost_price) ||
        !json_get_int64(
            request->body, "selling_price_minor_units",
            &selling_price) ||
        !json_get_int64(
            request->body, "stock_quantity",
            &stock_quantity) ||
        stock_quantity > INT_MAX) {
        api_error(response, 400, "Invalid product data");
        return;
    }

    Product product = {0};

    MMStatus result = inventory_add_product(
        db,
        user->id,
        business_id,
        name,
        cost_price,
        selling_price,
        (int)stock_quantity,
        &product
    );

    if (result != MM_SUCCESS) {
        if (result == MM_INVALID_INPUT) {
            api_error(response, 400, "Invalid product data or product name already exists");
        } else if (result == MM_NOT_FOUND) {
            api_error(response, 404, "Business not found");
        } else {
            api_error(response, 500, "Could not create product");
        }

        return;
    }

    char body[2048];
    size_t used = 0;

    int written = snprintf(
        body,
        sizeof(body),
        "{\"success\":true,\"product\":"
    );

    if (written <= 0 || (size_t)written >= sizeof(body)) {
        api_error(response, 500, "Response construction failed");
        return;
    }

    used = (size_t)written;

    if (!api_append_product(
            body, sizeof(body), &used, &product)) {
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

/* PUT /api/businesses/{business_id}/products/{product_id} */
static void handle_inventory_update(
    sqlite3 *db,
    const ApiRequest *request,
    ApiResponse *response,
    const User *user,
    int business_id,
    int product_id
) {
    int64_t cost_price = 0;
    int64_t selling_price = 0;

    if (!json_get_int64(
            request->body, "cost_price_minor_units",
            &cost_price) ||
        !json_get_int64(
            request->body, "selling_price_minor_units",
            &selling_price)) {
        api_error(response, 400, "Invalid product price data");
        return;
    }

    MMStatus result = inventory_update_product(
        db,
        user->id,
        business_id,
        product_id,
        cost_price,
        selling_price
    );

    if (result != MM_SUCCESS) {
        if (result == MM_INVALID_INPUT) {
            api_error(response, 400, "Invalid product prices");
        } else if (result == MM_NOT_FOUND) {
            api_error(response, 404, "Product not found");
        } else {
            api_error(response, 500, "Could not update product");
        }

        return;
    }

    api_set_response(
        response,
        200,
        "{\"success\":true,\"message\":\"Product updated successfully\"}"
    );
}

/* POST /api/businesses/{business_id}/products/{product_id}/restock */
static void handle_inventory_restock(
    sqlite3 *db,
    const ApiRequest *request,
    ApiResponse *response,
    const User *user,
    int business_id,
    int product_id
) {
    int64_t quantity = 0;

    if (!json_get_int64(
            request->body, "quantity", &quantity) ||
        quantity <= 0 ||
        quantity > INT_MAX) {
        api_error(response, 400, "Invalid restock quantity");
        return;
    }

    MMStatus result = inventory_restock_product(
        db,
        user->id,
        business_id,
        product_id,
        (int)quantity
    );

    if (result != MM_SUCCESS) {
        if (result == MM_INVALID_INPUT) {
            api_error(response, 400, "Invalid restock quantity");
        } else if (result == MM_NOT_FOUND) {
            api_error(response, 404, "Product not found or stock limit exceeded");
        } else {
            api_error(response, 500, "Could not restock product");
        }

        return;
    }

    api_set_response(
        response,
        200,
        "{\"success\":true,\"message\":\"Product restocked successfully\"}"
    );
}


/* POST /api/businesses/{business_id}/products/{product_id}/remove-stock */
static void handle_inventory_remove_stock(
    sqlite3 *db,
    const ApiRequest *request,
    ApiResponse *response,
    const User *user,
    int business_id,
    int product_id
) {
    int64_t quantity = 0;
    char reason[32];
    char note[256];

    if (!json_get_int64(request->body, "quantity", &quantity) ||
        quantity <= 0 || quantity > INT_MAX) {
        api_error(response, 400, "Invalid removal quantity");
        return;
    }

    if (!json_get_string(
            request->body, "reason", reason, sizeof(reason))) {
        api_error(response, 400, "Invalid removal reason");
        return;
    }

    if (!json_get_string(
            request->body, "note", note, sizeof(note))) {
        note[0] = '\0';
    }

    MMStatus result = inventory_remove_stock(
        db,
        user->id,
        business_id,
        product_id,
        (int)quantity,
        reason,
        note
    );

    if (result != MM_SUCCESS) {
        if (result == MM_INVALID_INPUT) {
            api_error(response, 400,
                "Invalid quantity, reason, or insufficient stock");
        } else if (result == MM_NOT_FOUND) {
            api_error(response, 404, "Product not found");
        } else {
            api_error(response, 500, "Could not remove stock");
        }

        return;
    }

    api_set_response(
        response,
        200,
        "{\"success\":true,\"message\":\"Stock removed successfully\"}"
    );
}

/* DELETE /api/businesses/{business_id}/products/{product_id} */
static void handle_inventory_delete(
    sqlite3 *db,
    ApiResponse *response,
    const User *user,
    int business_id,
    int product_id
) {
    MMStatus result = inventory_remove_product(
        db,
        user->id,
        business_id,
        product_id
    );

    if (result != MM_SUCCESS) {
        if (result == MM_NOT_FOUND) {
            api_error(response, 404, "Product not found");
        } else {
            api_error(response, 500, "Could not delete product");
        }

        return;
    }

    api_set_response(
        response,
        200,
        "{\"success\":true,\"message\":\"Product deleted successfully\"}"
    );
}

static void handle_event_inflation(
    sqlite3 *db,
    const ApiRequest *request,
    ApiResponse *response,
    const User *user,
    int business_id
) {
    double rate_percent = 0.0;
    int64_t pass_to_price_value = 0;

    if (!json_get_double(
            request->body,
            "rate_percent",
            &rate_percent
        ) ||
        !json_get_int64(
            request->body,
            "pass_to_price",
            &pass_to_price_value
        ) ||
        pass_to_price_value > 1) {
        api_error(response, 400, "Invalid inflation parameters");
        return;
    }

    int changed_count = 0;

    MMStatus status = finance_apply_inflation(
        db,
        user->id,
        business_id,
        rate_percent,
        (int)pass_to_price_value,
        &changed_count
    );

    if (status == MM_INVALID_INPUT) {
        api_error(response, 400, "Invalid inflation parameters");
        return;
    }

    if (status == MM_NOT_FOUND) {
        api_error(response, 404, "Business not found");
        return;
    }

    if (status != MM_SUCCESS) {
        api_error(response, 500, "Failed to apply inflation");
        return;
    }

    char body[128];

    snprintf(
        body,
        sizeof(body),
        "{\"success\":true,\"changed_count\":%d}",
        changed_count
    );

    api_set_response(response, 200, body);
}


static void handle_event_supply_disruption(
    sqlite3 *db,
    const ApiRequest *request,
    ApiResponse *response,
    const User *user,
    int business_id
) {
    int64_t product_id_value = 0;
    double percent_lost = 0.0;

    if (!json_get_int64(
            request->body,
            "product_id",
            &product_id_value
        ) ||
        product_id_value > INT_MAX ||
        !json_get_double(
            request->body,
            "percent_lost",
            &percent_lost
        )) {
        api_error(response, 400, "Invalid supply disruption parameters");
        return;
    }

    int units_lost = 0;

    MMStatus status = finance_apply_supply_disruption(
        db,
        user->id,
        business_id,
        (int)product_id_value,
        percent_lost,
        &units_lost
    );

    if (status == MM_INVALID_INPUT) {
        api_error(response, 400, "Invalid supply disruption parameters");
        return;
    }

    if (status == MM_NOT_FOUND) {
        api_error(response, 404, "Business or product not found");
        return;
    }

    if (status != MM_SUCCESS) {
        api_error(response, 500, "Failed to apply supply disruption");
        return;
    }

    char body[128];

    snprintf(
        body,
        sizeof(body),
        "{\"success\":true,\"units_lost\":%d}",
        units_lost
    );

    api_set_response(response, 200, body);
}

/* =========================================================
   FINANCE API HANDLERS
   ========================================================= */

/* GET /api/businesses/{id}/finance/summary */
static void handle_finance_summary(
    sqlite3 *db,
    ApiResponse *response,
    const User *user,
    int business_id
) {
    FinancialSummary summary = {0};

    MMStatus status = finance_get_summary(
        db,
        user->id,
        business_id,
        &summary
    );

    if (status == MM_NOT_FOUND) {
        api_error(response, 404, "Business not found");
        return;
    }

    if (status != MM_SUCCESS) {
        api_error(response, 500, "Could not retrieve financial summary");
        return;
    }

    char body[1024];

    snprintf(
        body,
        sizeof(body),
        "{"
            "\"success\":true,"
            "\"summary\":{"
                "\"current_capital_minor_units\":%lld,"
                "\"inventory_value_minor_units\":%lld,"
                "\"potential_gross_profit_minor_units\":%lld,"
                "\"total_assets_minor_units\":%lld,"
                "\"total_products\":%d,"
                "\"total_stock_units\":%lld"
            "}"
        "}",
        (long long)summary.current_capital_minor_units,
        (long long)summary.inventory_value_minor_units,
        (long long)summary.potential_gross_profit_minor_units,
        (long long)summary.total_assets_minor_units,
        summary.total_products,
        (long long)summary.total_stock_units
    );

    api_set_response(response, 200, body);
}


/* GET /api/businesses/{id}/finance/inventory-value */
static void handle_finance_inventory_value(
    sqlite3 *db,
    ApiResponse *response,
    const User *user,
    int business_id
) {
    int64_t value_minor_units = 0;

    MMStatus status = finance_inventory_value(
        db,
        user->id,
        business_id,
        &value_minor_units
    );

    if (status == MM_NOT_FOUND) {
        api_error(response, 404, "Business not found");
        return;
    }

    if (status != MM_SUCCESS) {
        api_error(response, 500, "Could not calculate inventory value");
        return;
    }

    char body[256];

    snprintf(
        body,
        sizeof(body),
        "{\"success\":true,\"value_minor_units\":%lld}",
        (long long)value_minor_units
    );

    api_set_response(response, 200, body);
}


/*
 * POST /api/businesses/{id}/finance/product-calculation
 *
 * Body:
 * {
 *   "cost_price_minor_units": 10000,
 *   "selling_price_minor_units": 15000,
 *   "units": 5
 * }
 */
static void handle_finance_product_calculation(
    const ApiRequest *request,
    ApiResponse *response
) {
    int64_t cost_price = 0;
    int64_t selling_price = 0;
    int64_t units_value = 0;

    if (!json_get_int64(
            request->body,
            "cost_price_minor_units",
            &cost_price
        ) ||
        !json_get_int64(
            request->body,
            "selling_price_minor_units",
            &selling_price
        ) ||
        !json_get_int64(
            request->body,
            "units",
            &units_value
        ) ||
        units_value > INT_MAX) {
        api_error(response, 400, "Invalid product calculation parameters");
        return;
    }

    ProductFinancials result = {0};

    MMStatus status = finance_calculate_product(
        cost_price,
        selling_price,
        (int)units_value,
        &result
    );

    if (status == MM_INVALID_INPUT) {
        api_error(response, 400, "Invalid product calculation parameters");
        return;
    }

    if (status != MM_SUCCESS) {
        api_error(response, 500, "Could not calculate product financials");
        return;
    }

    char body[512];

    snprintf(
        body,
        sizeof(body),
        "{"
            "\"success\":true,"
            "\"revenue_minor_units\":%lld,"
            "\"cost_minor_units\":%lld,"
            "\"gross_profit_minor_units\":%lld,"
            "\"profit_margin_percent\":%.2f"
        "}",
        (long long)result.revenue_minor_units,
        (long long)result.cost_minor_units,
        (long long)result.gross_profit_minor_units,
        result.profit_margin_percent
    );

    api_set_response(response, 200, body);
}


/*
 * POST /api/businesses/{id}/finance/margin-calculation
 *
 * Body:
 * {
 *   "revenue_minor_units": 100000,
 *   "profit_minor_units": -15000
 * }
 */
static void handle_finance_margin_calculation(
    const ApiRequest *request,
    ApiResponse *response
) {
    int64_t revenue = 0;
    int64_t profit = 0;

    if (!json_get_int64(
            request->body,
            "revenue_minor_units",
            &revenue
        ) ||
        !json_get_signed_int64(
            request->body,
            "profit_minor_units",
            &profit
        )) {
        api_error(response, 400, "Invalid margin calculation parameters");
        return;
    }

    double margin = finance_calc_margin(revenue, profit);

    char body[256];

    snprintf(
        body,
        sizeof(body),
        "{\"success\":true,\"profit_margin_percent\":%.2f}",
        margin
    );

    api_set_response(response, 200, body);
}


/*
 * POST /api/businesses/{id}/finance/break-even
 *
 * Body:
 * {
 *   "selling_price_minor_units": 15000,
 *   "cost_price_minor_units": 10000,
 *   "fixed_costs_minor_units": 500000
 * }
 */
static void handle_finance_break_even(
    const ApiRequest *request,
    ApiResponse *response
) {
    int64_t selling_price = 0;
    int64_t cost_price = 0;
    int64_t fixed_costs = 0;

    if (!json_get_int64(
            request->body,
            "selling_price_minor_units",
            &selling_price
        ) ||
        !json_get_int64(
            request->body,
            "cost_price_minor_units",
            &cost_price
        ) ||
        !json_get_int64(
            request->body,
            "fixed_costs_minor_units",
            &fixed_costs
        )) {
        api_error(response, 400, "Invalid break-even parameters");
        return;
    }

    int units_required = 0;

    MMStatus status = finance_break_even_units(
        selling_price,
        cost_price,
        fixed_costs,
        &units_required
    );

    if (status == MM_INVALID_INPUT) {
        api_error(response, 400, "Invalid break-even parameters");
        return;
    }

    if (status != MM_SUCCESS) {
        api_error(response, 500, "Could not calculate break-even point");
        return;
    }

    char body[256];

    snprintf(
        body,
        sizeof(body),
        "{\"success\":true,\"units_required\":%d}",
        units_required
    );

    api_set_response(response, 200, body);
}


/* =========================================================
   BUSINESS ROUTE DISPATCHER
   ========================================================= */

/* =========================================================
   SALES, PRICING SIMULATION AND CSV EXPORT
   These responses are built straight into response->body,
   which is larger than the usual local buffers.
   ========================================================= */

#define API_MAX_SALES 300
#define API_SALES_DAYS 14
#define API_TOP_PRODUCTS 5

static void api_begin_json(ApiResponse *response, size_t *used)
{
    response->status = 200;
    snprintf(response->content_type, sizeof(response->content_type),
             "%s", "application/json; charset=utf-8");
    response->body[0] = '\0';
    *used = 0;
}

static int api_append_sale(char *body, size_t capacity, size_t *used,
                           const Sale *sale)
{
    return api_append_format(body, capacity, used,
            "{\"id\":%d,\"business_id\":%d,"
            "\"subtotal_minor_units\":%lld,"
            "\"discount_minor_units\":%lld,"
            "\"total_minor_units\":%lld,"
            "\"cost_total_minor_units\":%lld,"
            "\"gross_profit_minor_units\":%lld,"
            "\"item_count\":%d,\"unit_count\":%d,"
            "\"payment_method\":\"%s\",\"status\":\"%s\","
            "\"created_at\":\"%s\",\"note\":\"",
            sale->id, sale->business_id,
            (long long)sale->subtotal_minor_units,
            (long long)sale->discount_minor_units,
            (long long)sale->total_minor_units,
            (long long)sale->cost_total_minor_units,
            (long long)sale->gross_profit_minor_units,
            sale->item_count, sale->unit_count,
            sale->payment_method, sale->status, sale->created_at) &&
        json_append_escaped(body, capacity, used, sale->note) &&
        api_append_format(body, capacity, used, "\"}");
}

static void api_sales_status_error(ApiResponse *response, MMStatus status,
                                   const char *invalid_message)
{
    if (status == MM_NOT_FOUND) {
        api_error(response, 404, "Business, sale or product not found");
    } else if (status == MM_INVALID_INPUT) {
        api_error(response, 400, invalid_message);
    } else {
        api_error(response, 500, "Database error");
    }
}

/*
 * POST /api/businesses/{id}/sales
 * {"items":[{"product_id":1,"quantity":2}],
 *  "discount_minor_units":0,"payment_method":"CASH","note":""}
 */
static void handle_sale_create(sqlite3 *db, const ApiRequest *request,
                               ApiResponse *response, const User *user,
                               int business_id)
{
    SaleLineInput lines[SALES_MAX_LINES];
    size_t line_count = 0;

    const char *items = strstr(request->body, "\"items\"");
    const char *position = items != NULL ? strchr(items, '[') : NULL;

    if (position == NULL) {
        api_error(response, 400, "The sale needs at least one product");
        return;
    }

    /* Read each {...} object inside the items array. */
    while (position != NULL && *position != '\0' && *position != ']') {
        const char *open = strpbrk(position, "{]");

        if (open == NULL || *open == ']') {
            break;
        }

        const char *close = strchr(open, '}');

        if (close == NULL || (size_t)(close - open) >= 256 ||
            line_count >= SALES_MAX_LINES) {
            api_error(response, 400, "Invalid sale items");
            return;
        }

        char object[256];
        memcpy(object, open, (size_t)(close - open + 1));
        object[close - open + 1] = '\0';

        int64_t product_id = 0;
        int64_t quantity = 0;

        if (!json_get_int64(object, "product_id", &product_id) ||
            !json_get_int64(object, "quantity", &quantity) ||
            product_id <= 0 || product_id > INT_MAX ||
            quantity <= 0 || quantity > INT_MAX) {
            api_error(response, 400, "Invalid product or quantity");
            return;
        }

        lines[line_count].product_id = (int)product_id;
        lines[line_count].quantity = (int)quantity;
        line_count++;

        position = close + 1;
    }

    if (line_count == 0) {
        api_error(response, 400, "The sale needs at least one product");
        return;
    }

    int64_t discount = 0;

    if (strstr(request->body, "\"discount_minor_units\"") != NULL &&
        !json_get_int64(request->body, "discount_minor_units", &discount)) {
        api_error(response, 400, "Invalid discount");
        return;
    }

    char payment[SALES_PAYMENT_LENGTH] = "CASH";

    if (strstr(request->body, "\"payment_method\"") != NULL &&
        !json_get_string(request->body, "payment_method",
                         payment, sizeof(payment))) {
        api_error(response, 400, "Invalid payment method");
        return;
    }

    char note[SALES_NOTE_LENGTH] = "";

    if (strstr(request->body, "\"note\"") != NULL &&
        !json_get_string(request->body, "note", note, sizeof(note))) {
        api_error(response, 400, "Note is too long");
        return;
    }

    Sale sale;
    MMStatus status = sales_create(db, user->id, business_id, lines,
                                   line_count, discount, payment, note,
                                   &sale);

    if (status != MM_SUCCESS) {
        api_sales_status_error(response, status,
            "Not enough stock, duplicate product, or invalid discount");
        return;
    }

    size_t used = 0;
    api_begin_json(response, &used);

    if (!api_append_format(response->body, sizeof(response->body), &used,
                           "{\"success\":true,\"sale\":") ||
        !api_append_sale(response->body, sizeof(response->body), &used,
                         &sale) ||
        !api_append_format(response->body, sizeof(response->body), &used,
                           "}")) {
        api_error(response, 500, "Response construction failed");
        return;
    }

    response->status = 201;
}

/* GET /api/businesses/{id}/sales */
static void handle_sale_list(sqlite3 *db, ApiResponse *response,
                             const User *user, int business_id)
{
    static Sale sales[API_MAX_SALES];
    size_t count = 0;

    MMStatus status = sales_list(db, user->id, business_id, sales,
                                 API_MAX_SALES, &count);

    if (status != MM_SUCCESS) {
        api_sales_status_error(response, status, "Invalid request");
        return;
    }

    size_t used = 0;
    api_begin_json(response, &used);
    char *body = response->body;
    size_t capacity = sizeof(response->body);

    int ok = api_append_format(body, capacity, &used,
                               "{\"success\":true,\"sales\":[");

    for (size_t i = 0; ok && i < count; i++) {
        ok = (i == 0 || api_append_format(body, capacity, &used, ",")) &&
             api_append_sale(body, capacity, &used, &sales[i]);
    }

    if (!ok || !api_append_format(body, capacity, &used, "]}")) {
        api_error(response, 500, "Response too large");
    }
}

/* GET /api/businesses/{id}/sales/{sale_id} */
static void handle_sale_get(sqlite3 *db, ApiResponse *response,
                            const User *user, int business_id, int sale_id)
{
    Sale sale;
    SaleItem items[SALES_MAX_LINES];
    size_t count = 0;

    MMStatus status = sales_get(db, user->id, business_id, sale_id, &sale);

    if (status == MM_SUCCESS) {
        status = sales_get_items(db, user->id, business_id, sale_id,
                                 items, SALES_MAX_LINES, &count);
    }

    if (status != MM_SUCCESS) {
        api_sales_status_error(response, status, "Invalid sale");
        return;
    }

    size_t used = 0;
    api_begin_json(response, &used);
    char *body = response->body;
    size_t capacity = sizeof(response->body);

    int ok = api_append_format(body, capacity, &used,
                               "{\"success\":true,\"sale\":") &&
             api_append_sale(body, capacity, &used, &sale) &&
             api_append_format(body, capacity, &used, ",\"items\":[");

    for (size_t i = 0; ok && i < count; i++) {
        ok = (i == 0 || api_append_format(body, capacity, &used, ",")) &&
             api_append_format(body, capacity, &used,
                 "{\"product_id\":%d,\"quantity\":%d,"
                 "\"unit_price_minor_units\":%lld,"
                 "\"unit_cost_minor_units\":%lld,"
                 "\"line_total_minor_units\":%lld,\"product_name\":\"",
                 items[i].product_id, items[i].quantity,
                 (long long)items[i].unit_price_minor_units,
                 (long long)items[i].unit_cost_minor_units,
                 (long long)items[i].line_total_minor_units) &&
             json_append_escaped(body, capacity, &used,
                                 items[i].product_name) &&
             api_append_format(body, capacity, &used, "\"}");
    }

    if (!ok || !api_append_format(body, capacity, &used, "]}")) {
        api_error(response, 500, "Response too large");
    }
}

/* POST /api/businesses/{id}/sales/{sale_id}/refund */
static void handle_sale_refund(sqlite3 *db, ApiResponse *response,
                               const User *user, int business_id,
                               int sale_id)
{
    MMStatus status = sales_refund(db, user->id, business_id, sale_id);

    if (status != MM_SUCCESS) {
        api_sales_status_error(response, status,
            "Sale already refunded, or capital is too low to refund it");
        return;
    }

    api_set_response(response, 200,
        "{\"success\":true,\"message\":\"Sale refunded\"}");
}

/* GET /api/businesses/{id}/sales/summary */
static void handle_sales_summary(sqlite3 *db, ApiResponse *response,
                                 const User *user, int business_id)
{
    SalesSummary summary;
    DailySales daily[API_SALES_DAYS];
    TopProduct top[API_TOP_PRODUCTS];
    size_t daily_count = 0;
    size_t top_count = 0;

    MMStatus status = sales_get_summary(db, user->id, business_id,
                                        &summary);

    if (status == MM_SUCCESS) {
        status = sales_get_daily(db, user->id, business_id,
                                 API_SALES_DAYS, daily, API_SALES_DAYS,
                                 &daily_count);
    }

    if (status == MM_SUCCESS) {
        status = sales_get_top_products(db, user->id, business_id, top,
                                        API_TOP_PRODUCTS, &top_count);
    }

    if (status != MM_SUCCESS) {
        api_sales_status_error(response, status, "Invalid request");
        return;
    }

    size_t used = 0;
    api_begin_json(response, &used);
    char *body = response->body;
    size_t capacity = sizeof(response->body);

    int ok = api_append_format(body, capacity, &used,
        "{\"success\":true,\"summary\":{"
        "\"today_revenue_minor_units\":%lld,"
        "\"today_profit_minor_units\":%lld,"
        "\"today_transactions\":%d,\"today_units\":%d,"
        "\"total_revenue_minor_units\":%lld,"
        "\"total_cost_minor_units\":%lld,"
        "\"total_profit_minor_units\":%lld,"
        "\"total_transactions\":%d,\"total_units\":%d,"
        "\"refunded_transactions\":%d},\"daily\":[",
        (long long)summary.today_revenue_minor_units,
        (long long)summary.today_profit_minor_units,
        summary.today_transactions, summary.today_units,
        (long long)summary.total_revenue_minor_units,
        (long long)summary.total_cost_minor_units,
        (long long)summary.total_profit_minor_units,
        summary.total_transactions, summary.total_units,
        summary.refunded_transactions);

    for (size_t i = 0; ok && i < daily_count; i++) {
        ok = api_append_format(body, capacity, &used,
            "%s{\"date\":\"%s\",\"revenue_minor_units\":%lld,"
            "\"profit_minor_units\":%lld,\"transactions\":%d,"
            "\"units\":%d}",
            i == 0 ? "" : ",", daily[i].date,
            (long long)daily[i].revenue_minor_units,
            (long long)daily[i].profit_minor_units,
            daily[i].transactions, daily[i].units);
    }

    ok = ok && api_append_format(body, capacity, &used,
                                 "],\"top_products\":[");

    for (size_t i = 0; ok && i < top_count; i++) {
        ok = api_append_format(body, capacity, &used,
                 "%s{\"product_id\":%d,\"units\":%d,"
                 "\"revenue_minor_units\":%lld,"
                 "\"profit_minor_units\":%lld,\"product_name\":\"",
                 i == 0 ? "" : ",", top[i].product_id, top[i].units,
                 (long long)top[i].revenue_minor_units,
                 (long long)top[i].profit_minor_units) &&
             json_append_escaped(body, capacity, &used,
                                 top[i].product_name) &&
             api_append_format(body, capacity, &used, "\"}");
    }

    if (!ok || !api_append_format(body, capacity, &used, "]}")) {
        api_error(response, 500, "Response too large");
    }
}

/*
 * POST /api/businesses/{id}/simulation/pricing
 * {"product_id":1,"base_demand":0,"elasticity":1.5,
 *  "custom_price_minor_units":0}
 */
static void handle_pricing_simulation(sqlite3 *db,
                                      const ApiRequest *request,
                                      ApiResponse *response,
                                      const User *user, int business_id)
{
    int64_t product_id = 0;
    int64_t base_demand = 0;
    int64_t custom_price = 0;
    double elasticity = SIM_DEFAULT_ELASTICITY;

    if (!json_get_int64(request->body, "product_id", &product_id) ||
        product_id <= 0 || product_id > INT_MAX) {
        api_error(response, 400, "Choose a product");
        return;
    }

    if (strstr(request->body, "\"base_demand\"") != NULL &&
        (!json_get_int64(request->body, "base_demand", &base_demand) ||
         base_demand > 1000000)) {
        api_error(response, 400, "Invalid base demand");
        return;
    }

    if (strstr(request->body, "\"elasticity\"") != NULL &&
        !json_get_double(request->body, "elasticity", &elasticity)) {
        api_error(response, 400, "Invalid elasticity");
        return;
    }

    if (strstr(request->body, "\"custom_price_minor_units\"") != NULL &&
        !json_get_int64(request->body, "custom_price_minor_units",
                        &custom_price)) {
        api_error(response, 400, "Invalid custom price");
        return;
    }

    PricingSimulation sim;
    MMStatus status = simulation_pricing(db, user->id, business_id,
                                         (int)product_id, (int)base_demand,
                                         elasticity, custom_price, &sim);

    if (status != MM_SUCCESS) {
        api_sales_status_error(response, status,
                               "Elasticity must be between 0 and 10");
        return;
    }

    size_t used = 0;
    api_begin_json(response, &used);
    char *body = response->body;
    size_t capacity = sizeof(response->body);

    int ok = api_append_format(body, capacity, &used,
                 "{\"success\":true,\"product\":") &&
             api_append_product(body, capacity, &used, &sim.product) &&
             api_append_format(body, capacity, &used,
                 ",\"base_demand\":%d,\"elasticity\":%.2f,"
                 "\"best_index\":%zu,\"demand_source\":\"%s\","
                 "\"strategies\":[",
                 sim.base_demand, sim.elasticity, sim.best_index,
                 sim.demand_source);

    for (size_t i = 0; ok && i < sim.count; i++) {
        const StrategyResult *r = &sim.results[i];
        ok = api_append_format(body, capacity, &used,
            "%s{\"label\":\"%s\",\"price_minor_units\":%lld,"
            "\"demand\":%d,\"units_sold\":%d,\"shortage\":%d,"
            "\"surplus\":%d,\"revenue_minor_units\":%lld,"
            "\"cost_minor_units\":%lld,\"profit_minor_units\":%lld,"
            "\"margin_percent\":%.2f}",
            i == 0 ? "" : ",", r->label,
            (long long)r->price_minor_units, r->demand, r->units_sold,
            r->shortage, r->surplus, (long long)r->revenue_minor_units,
            (long long)r->cost_minor_units,
            (long long)r->profit_minor_units, r->margin_percent);
    }

    if (!ok || !api_append_format(body, capacity, &used, "]}")) {
        api_error(response, 500, "Response too large");
    }
}

/* GET /api/businesses/{id}/export/sales.csv and /export/products.csv */
static void handle_csv_export(sqlite3 *db, ApiResponse *response,
                              const User *user, int business_id,
                              int products)
{
    MMStatus status = products
        ? sales_export_products_csv(db, user->id, business_id,
                                    response->body, sizeof(response->body))
        : sales_export_csv(db, user->id, business_id,
                           response->body, sizeof(response->body));

    if (status != MM_SUCCESS) {
        if (status == MM_ERROR) {
            api_error(response, 413, "Export is too large");
        } else {
            api_sales_status_error(response, status, "Invalid request");
        }
        return;
    }

    response->status = 200;
    snprintf(response->content_type, sizeof(response->content_type),
             "%s", "text/csv; charset=utf-8");
    snprintf(response->filename, sizeof(response->filename),
             "marketmind_%s_business%d.csv",
             products ? "products" : "sales", business_id);
}

/*
 * Routes under /api/businesses/{id} added for sales, pricing
 * simulation and export. Returns 1 if the route was handled.
 */
static int handle_sales_routes(sqlite3 *db, const ApiRequest *request,
                               ApiResponse *response, const User *user,
                               int business_id, const char *position)
{
    int is_get = strcmp(request->method, "GET") == 0;
    int is_post = strcmp(request->method, "POST") == 0;

    if (strcmp(position, "/sales") == 0) {
        if (is_post) {
            handle_sale_create(db, request, response, user, business_id);
        } else if (is_get) {
            handle_sale_list(db, response, user, business_id);
        } else {
            api_error(response, 405, "Method not allowed");
        }
        return 1;
    }

    if (strcmp(position, "/sales/summary") == 0) {
        if (is_get) {
            handle_sales_summary(db, response, user, business_id);
        } else {
            api_error(response, 405, "Method not allowed");
        }
        return 1;
    }

    if (strncmp(position, "/sales/", 7) == 0) {
        const char *after = NULL;
        int sale_id = 0;

        if (!api_parse_path_id(position + 7, &after, &sale_id)) {
            api_error(response, 400, "Invalid sale ID");
            return 1;
        }

        if (*after == '\0' && is_get) {
            handle_sale_get(db, response, user, business_id, sale_id);
        } else if (strcmp(after, "/refund") == 0 && is_post) {
            handle_sale_refund(db, response, user, business_id, sale_id);
        } else {
            api_error(response, 404, "Sales route not found");
        }
        return 1;
    }

    if (strcmp(position, "/simulation/pricing") == 0) {
        if (is_post) {
            handle_pricing_simulation(db, request, response, user,
                                      business_id);
        } else {
            api_error(response, 405, "Method not allowed");
        }
        return 1;
    }

    if (strcmp(position, "/export/sales.csv") == 0 ||
        strcmp(position, "/export/products.csv") == 0) {
        if (is_get) {
            handle_csv_export(db, response, user, business_id,
                              strcmp(position, "/export/products.csv") == 0);
        } else {
            api_error(response, 405, "Method not allowed");
        }
        return 1;
    }

    return 0;
}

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

    /* GET/POST /api/businesses */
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

    const char *business_prefix = "/api/businesses/";
    size_t business_prefix_length = strlen(business_prefix);

    if (strncmp(
            request->path,
            business_prefix,
            business_prefix_length) != 0) {
        api_error(response, 404, "Business route not found");
        return;
    }

    /* Parse business ID. */
    const char *position = NULL;
    int business_id = 0;

    if (!api_parse_path_id(
            request->path + business_prefix_length,
            &position,
            &business_id)) {
        api_error(response, 400, "Invalid business ID");
        return;
    }

    /* Sales, pricing simulation and CSV export. */
    if (handle_sales_routes(
            db,
            request,
            response,
            &user,
            business_id,
            position)) {
        return;
    }

    /* GET /api/businesses/{business_id} */
    if (*position == '\0') {
        if (strcmp(request->method, "GET") != 0) {
            api_error(response, 405, "Method not allowed");
            return;
        }

        handle_business_get(
            db,
            business_id,
            response,
            &user
        );

        return;
    }

    /* GET /api/businesses/{business_id}/removals */
    if (strcmp(position, "/removals") == 0) {
        if (strcmp(request->method, "GET") != 0) {
            api_error(response, 405, "Method not allowed");
            return;
        }

        handle_inventory_removals(
            db,
            response,
            &user,
            business_id
        )
        ;
        

        return;
    }
    
/* GET /api/businesses/{business_id}/stock-movements */
if (strcmp(position, "/stock-movements") == 0) {
    if (strcmp(request->method, "GET") != 0) {
        api_error(response, 405, "Method not allowed");
        return;
    }

    handle_stock_movements(
        db,
        response,
        &user,
        business_id
    );

    return;
}

/* =========================================================
   FINANCE ROUTES
   ========================================================= */

if (strcmp(position, "/finance/summary") == 0) {
    if (strcmp(request->method, "GET") == 0) {
        handle_finance_summary(
            db,
            response,
            &user,
            business_id
        );
    } else {
        api_error(response, 405, "Method not allowed");
    }
    return;
}

if (strcmp(position, "/finance/inventory-value") == 0) {
    if (strcmp(request->method, "GET") == 0) {
        handle_finance_inventory_value(
            db,
            response,
            &user,
            business_id
        );
    } else {
        api_error(response, 405, "Method not allowed");
    }
    return;
}

if (strcmp(position, "/finance/product-calculation") == 0) {
    if (strcmp(request->method, "POST") == 0) {
        handle_finance_product_calculation(
            request,
            response
        );
    } else {
        api_error(response, 405, "Method not allowed");
    }
    return;
}

if (strcmp(position, "/finance/margin-calculation") == 0) {
    if (strcmp(request->method, "POST") == 0) {
        handle_finance_margin_calculation(
            request,
            response
        );
    } else {
        api_error(response, 405, "Method not allowed");
    }
    return;
}

if (strcmp(position, "/finance/break-even") == 0) {
    if (strcmp(request->method, "POST") == 0) {
        handle_finance_break_even(
            request,
            response
        );
    } else {
        api_error(response, 405, "Method not allowed");
    }
    return;
}


/* POST /api/businesses/{business_id}/events/inflation */
if (strcmp(position, "/events/inflation") == 0) {
    if (strcmp(request->method, "POST") != 0) {
        api_error(response, 405, "Method not allowed");
        return;
    }

    handle_event_inflation(
        db,
        request,
        response,
        &user,
        business_id
    );

    return;
}

/* POST /api/businesses/{business_id}/events/supply-disruption */
if (strcmp(position, "/events/supply-disruption") == 0) {
    if (strcmp(request->method, "POST") != 0) {
        api_error(response, 405, "Method not allowed");
        return;
    }

    handle_event_supply_disruption(
        db,
        request,
        response,
        &user,
        business_id
    );

    return;
}

    /* GET /api/businesses/{business_id}/events */
    if (strcmp(position, "/events") == 0) {
        if (strcmp(request->method, "GET") != 0) {
            api_error(response, 405, "Method not allowed");
            return;
        }

        handle_event_history(
            db,
            response,
            &user,
            business_id
        );

        return;
    }

    /* GET /api/businesses/{business_id}/events/{event_id}/items */
    const char *event_prefix = "/events/";
    size_t event_prefix_length = strlen(event_prefix);

    if (strncmp(position, event_prefix, event_prefix_length) == 0) {
        if (strcmp(request->method, "GET") != 0) {
            api_error(response, 405, "Method not allowed");
            return;
        }

        const char *after_event_id = NULL;
        int event_id = 0;

        if (!api_parse_path_id(
                position + event_prefix_length,
                &after_event_id,
                &event_id
            )) {
            api_error(response, 400, "Invalid event ID");
            return;
        }

        if (strcmp(after_event_id, "/items") != 0) {
            api_error(response, 404, "Event route not found");
            return;
        }

        handle_event_items(
            db,
            response,
            &user,
            business_id,
            event_id
        );

        return;
    }


    /* The next route segment must be /products. */
    const char *products_segment = "/products";
    size_t products_length = strlen(products_segment);

    if (strncmp(position, products_segment, products_length) != 0 ||
        (position[products_length] != '\0' &&
         position[products_length] != '/')) {
        api_error(response, 404, "Business route not found");
        return;
    }

    position += products_length;

    /* GET/POST /api/businesses/{business_id}/products */
    if (*position == '\0') {
        if (strcmp(request->method, "GET") == 0) {
            handle_inventory_list(
                db, response, &user, business_id
            );
        } else if (strcmp(request->method, "POST") == 0) {
            handle_inventory_add(
                db, request, response, &user, business_id
            );
        } else {
            api_error(response, 405, "Method not allowed");
        }

        return;
    }

    /* Product-specific routes must begin with a slash. */
    if (*position != '/') {
        api_error(response, 404, "Inventory route not found");
        return;
    }

    position++;

    int product_id = 0;
    const char *after_product_id = NULL;

    if (!api_parse_path_id(
            position,
            &after_product_id,
            &product_id)) {
        api_error(response, 400, "Invalid product ID");
        return;
    }

    /* PUT/DELETE /products/{product_id} */
    if (*after_product_id == '\0') {
        if (strcmp(request->method, "PUT") == 0) {
            handle_inventory_update(
                db,
                request,
                response,
                &user,
                business_id,
                product_id
            );
        } else if (strcmp(request->method, "DELETE") == 0) {
            handle_inventory_delete(
                db,
                response,
                &user,
                business_id,
                product_id
            );
        } else {
            api_error(response, 405, "Method not allowed");
        }

        return;
    }

    /* POST /products/{product_id}/remove-stock */
if (strcmp(after_product_id, "/remove-stock") == 0) {
    if (strcmp(request->method, "POST") != 0) {
        api_error(response, 405, "Method not allowed");
        return;
    }

    handle_inventory_remove_stock(
        db,
        request,
        response,
        &user,
        business_id,
        product_id
    );

    return;
}

    /* POST /products/{product_id}/restock */
    if (strcmp(after_product_id, "/restock") == 0) {
        if (strcmp(request->method, "POST") != 0) {
            api_error(response, 405, "Method not allowed");
            return;
        }

        handle_inventory_restock(
            db,
            request,
            response,
            &user,
            business_id,
            product_id
        );

        return;
    }

    api_error(response, 404, "Inventory route not found");
}

/* =========================================================
   MAIN API ROUTER
   ========================================================= */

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

    /* Business and inventory routes. */
    const char *business_route = "/api/businesses";
    size_t business_route_length = strlen(business_route);

    if (strncmp(
            request->path,
            business_route,
            business_route_length) == 0 &&
        (request->path[business_route_length] == '\0' ||
         request->path[business_route_length] == '/')) {
        handle_business_routes(db, request, response);
        return;
    }

    api_error(response, 404, "API route not found");
}
