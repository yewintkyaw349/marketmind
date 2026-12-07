#include "inventory.h"
#include "reports.h"   /* load_business(), save_business(), SAVE_FILE */
#include "currency.h"  /* exchange rates and import forecast */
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

#define PORT 8000   /* main.c opens this address: keep WEBSITE_URL in sync */
#define REQ_SIZE 32768

static Business biz;

/* The terminal program and this server share data/business.csv.
 * Read it before every request so terminal changes show up here,
 * and write it after every change so the terminal sees ours. */
static void load_shared(void)
{
    sync_load(&biz);                  /* keeps the current data if missing */
}

static void save_shared(void)
{
    if (sync_save(&biz) < 0)
        fprintf(stderr, "Could not write %s\n", data_file());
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

/* Copies text into out with " and \ escaped, so it is safe inside JSON */
static void json_escape(const char *text, char *out, size_t cap) {
    size_t n = 0;
    for (; *text != '\0' && n + 2 < cap; ++text) {
        if (*text == '"' || *text == '\\') out[n++] = '\\';
        if ((unsigned char)*text >= 32) out[n++] = *text;
    }
    out[n] = '\0';
}

static void send_state(socket_t s) {
    char body[40000], item[320];
    char name[2 * MAX_NAME], owner[2 * MAX_NAME], currency[2 * MAX_CURRENCY];
    int i;
    size_t used;
    json_escape(biz.name, name, sizeof(name));
    json_escape(biz.owner, owner, sizeof(owner));
    json_escape(biz.currency, currency, sizeof(currency));
    snprintf(body, sizeof(body),
        "{\"business\":{\"name\":\"%s\",\"owner\":\"%s\","
        "\"capital\":%.2f,\"startingCapital\":%.2f,\"currency\":\"%s\"},\"products\":[",
        name, owner, biz.capital, biz.starting_capital, currency);
    for (i = 0; i < biz.product_count; ++i) {
        Product *p = &biz.products[i];
        json_escape(p->name, name, sizeof(name));
        snprintf(item, sizeof(item),
            "%s{\"id\":%d,\"name\":\"%s\",\"cost\":%.2f,"
            "\"price\":%.2f,\"stock\":%d,\"status\":\"%s\"}",
            i ? "," : "", p->id, name, p->cost_price,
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

/* ------------------------------------------------------------------
 * Currency API (works for any pair; home = the business currency)
 * ---------------------------------------------------------------- */

/* Business currency as a 3-letter code, or "" if it is not one */
static void home_currency(char out[CODE_LEN])
{
    if (!normalize_code(biz.currency, out))
        out[0] = '\0';
}

/* GET /api/currencies -> {"home":"THB","currencies":[{"code","name"}]} */
static void send_currencies(socket_t s)
{
    char body[4096], item[96], home[CODE_LEN];
    int i;

    home_currency(home);
    snprintf(body, sizeof(body), "{\"home\":\"%s\",\"currencies\":[", home);
    for (i = 0; i < CURRENCY_COUNT; i++) {
        snprintf(item, sizeof(item), "%s{\"code\":\"%s\",\"name\":\"%s\"}",
                 i ? "," : "", CURRENCIES[i].code, CURRENCIES[i].name);
        if (strlen(body) + strlen(item) + 4 < sizeof(body))
            strcat(body, item);
    }
    strcat(body, "]}");
    reply(s, 200, "application/json; charset=utf-8", body);
}

/* POST /api/currency/convert {"from":"USD","to":"THB","amount":100} */
static void send_conversion(socket_t s, const char *body)
{
    char from_in[16], to_in[16], from[CODE_LEN], to[CODE_LEN], out[256];
    double amount, rate;
    int source;

    if (!json_string(body, "from", from_in, sizeof(from_in)) ||
        !json_string(body, "to", to_in, sizeof(to_in)) ||
        !normalize_code(from_in, from) || !normalize_code(to_in, to)) {
        reply(s, 400, "application/json",
              "{\"error\":\"Use 3-letter currency codes, e.g. USD\"}");
        return;
    }
    if (!json_number(body, "amount", &amount) || !(amount >= 0)) {
        reply(s, 400, "application/json", "{\"error\":\"Invalid amount\"}");
        return;
    }

    source = get_exchange_rate(from, to, &rate);
    if (source == 0) {
        reply(s, 404, "application/json",
              "{\"error\":\"No rate found. Check the codes or your internet connection.\"}");
        return;
    }

    snprintf(out, sizeof(out),
             "{\"from\":\"%s\",\"to\":\"%s\",\"amount\":%.2f,\"rate\":%.6f,"
             "\"result\":%.2f,\"offline\":%s}",
             from, to, amount, rate, convert_currency(amount, rate),
             source == 2 ? "true" : "false");
    reply(s, 200, "application/json; charset=utf-8", out);
}

/* POST /api/currency/forecast {"foreign":"USD","home":"THB","amount":20000,"days":60}
 * ("home" is optional: the business currency is used) */
static void send_forecast(socket_t s, const char *body)
{
    static HistoricalRate rates[MAX_RATES];
    static char out[40000];
    ImportForecast f;
    char foreign_in[16], home_in[16], foreign[CODE_LEN], home[CODE_LEN];
    char item[96];
    double amount, days_in;
    int days, count, i;

    if (!json_string(body, "home", home_in, sizeof(home_in)) ||
        !normalize_code(home_in, home))
        home_currency(home);

    if (!json_string(body, "foreign", foreign_in, sizeof(foreign_in)) ||
        !normalize_code(foreign_in, foreign) || home[0] == '\0') {
        reply(s, 400, "application/json",
              "{\"error\":\"Use 3-letter currency codes, e.g. USD\"}");
        return;
    }
    if (strcmp(foreign, home) == 0) {
        reply(s, 400, "application/json",
              "{\"error\":\"Pick a supplier currency different from your business currency\"}");
        return;
    }
    if (!json_number(body, "amount", &amount) || !(amount >= 0)) {
        reply(s, 400, "application/json", "{\"error\":\"Invalid import amount\"}");
        return;
    }
    days = json_number(body, "days", &days_in) ? (int)days_in : 60;
    if (days < 7)   days = 7;
    if (days > 365) days = 365;

    count = forecast_import_cost(foreign, home, days, amount,
                                 rates, MAX_RATES, &f);
    if (count == 0) {
        reply(s, 404, "application/json",
              "{\"error\":\"No rates found for this pair. Check your internet connection.\"}");
        return;
    }

    snprintf(out, sizeof(out),
             "{\"foreign\":\"%s\",\"home\":\"%s\",\"offline\":%s,\"count\":%d,"
             "\"firstDate\":\"%s\",\"lastDate\":\"%s\","
             "\"firstRate\":%.6f,\"currentRate\":%.6f,\"averageRate\":%.6f,"
             "\"lowRate\":%.6f,\"highRate\":%.6f,\"changePct\":%.4f,"
             "\"trend\":\"%s\",\"period\":%d,\"forecastRate\":%.6f,"
             "\"amount\":%.2f,\"currentCost\":%.2f,\"forecastCost\":%.2f,"
             "\"impact\":%.2f,\"history\":[",
             f.foreign, f.home, f.from_cache ? "true" : "false", f.count,
             f.first_date, f.last_date, f.first_rate, f.latest_rate,
             f.average_rate, f.low_rate, f.high_rate, f.change_pct,
             f.trend, f.period, f.forecast_rate, f.amount, f.current_cost,
             f.forecast_cost, f.impact);

    for (i = 0; i < count; i++) {
        snprintf(item, sizeof(item), "%s{\"date\":\"%s\",\"rate\":%.6f}",
                 i ? "," : "", rates[i].date, rates[i].rate);
        if (strlen(out) + strlen(item) + 4 < sizeof(out))
            strcat(out, item);
    }
    strcat(out, "]}");
    reply(s, 200, "application/json; charset=utf-8", out);
}

static void handle_api(socket_t s, const char *method, const char *path,
                       const char *body) {
    double idv, unitsv, cost, price;
    int id, result;
    char name[ MAX_NAME ];

    load_shared();

    if (strcmp(method, "GET") == 0 && strcmp(path, "/api/state") == 0) {
        send_state(s); return;
    }
    if (strcmp(method, "GET") == 0 && strcmp(path, "/api/currencies") == 0) {
        send_currencies(s); return;
    }
    if (strcmp(method, "POST") == 0 && strcmp(path, "/api/currency/convert") == 0) {
        send_conversion(s, body); return;
    }
    if (strcmp(method, "POST") == 0 && strcmp(path, "/api/currency/forecast") == 0) {
        send_forecast(s, body); return;
    }
    if (strcmp(method, "POST") == 0 && strcmp(path, "/api/restock") == 0) {
        if (!json_number(body, "id", &idv) ||
            !json_number(body, "units", &unitsv)) {
            reply(s, 400, "application/json", "{\"error\":\"Invalid request\"}"); return;
        }
        id = (int)idv;
        result = restock(&biz, id, (int)unitsv);
        if (result == 1) save_shared();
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
        if (result > 0) save_shared();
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
            if (result == 1) save_shared();
            reply(s, result == 1 ? 200 : 400, "application/json",
                  result == 1 ? "{\"success\":true}" : "{\"error\":\"Product not found or invalid values\"}");
            return;
        }
        if (strcmp(method, "DELETE") == 0) {
            result = delete_product(&biz, id);
            if (result == 1) save_shared();
            reply(s, result ? 200 : 404, "application/json",
                  result ? "{\"success\":true}" : "{\"error\":\"Product not found\"}");
            return;
        }
    }
    reply(s, 404, "application/json", "{\"error\":\"API route not found\"}");
}

static void serve_static(socket_t s, const char *path) {
    char filename[MAX_PATH_LEN + 64], body[65536];
    FILE *fp;
    size_t n;
    const char *relative = path;
    const char *type = "text/plain; charset=utf-8";

    if (strcmp(path, "/") == 0) relative = "/index.html";
    if (strstr(relative, "..")) {
        reply(s, 400, "text/plain", "Bad path"); return;
    }
    snprintf(filename, sizeof(filename), "%s/public%s", app_root(), relative);
    fp = fopen(filename, "rb");
    if (!fp) {   /* data folder moved (MARKETMIND_HOME): try next to the .exe */
        snprintf(filename, sizeof(filename), "%s/public%s", exe_dir(), relative);
        fp = fopen(filename, "rb");
    }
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
    inventory_init(&biz);   /* demo data, used only if there is no saved file */
    load_shared();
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
    addr.sin_addr.s_addr = htonl(INADDR_LOOPBACK);   /* this computer only */
    addr.sin_port = htons(PORT);
    if (bind(server, (struct sockaddr *)&addr, sizeof(addr)) < 0 ||
        listen(server, 10) < 0) {
        perror("bind/listen"); CLOSESOCK(server); return 1;
    }
    printf("MarketMind running at http://localhost:%d\n", PORT);
    printf("Data file: %s\n", data_file());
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
