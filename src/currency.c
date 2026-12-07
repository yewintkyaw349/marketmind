/*
 * currency.c - Currency Exchange & Import Cost Forecast
 * Module owner: Khubi Pradhan (69070503493)
 *
 * Any currency pair works: the business currency (set at setup) is the
 * "home" currency and the user picks the foreign currency they import in.
 *
 * Live data: the Frankfurter API (https://api.frankfurter.dev, free, no
 * key). It is downloaded with the `curl` command, which Windows 10/11,
 * macOS and Linux already have, so the program needs no extra library.
 * Each download is saved to data/rates_<FOREIGN>_<HOME>.csv, and that file
 * is used when there is no internet (e.g. during the demo).
 */

#if !defined(_WIN32) && !defined(_POSIX_C_SOURCE)
#define _POSIX_C_SOURCE 200809L    /* popen() / pclose() */
#endif

#include <ctype.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

#include "currency.h"
#include "reports.h"    /* app_root(): the project folder */

#ifdef _WIN32
#define OPEN_PIPE  _popen
#define CLOSE_PIPE _pclose
#define NO_ERRORS  "2>NUL"
#else
#define OPEN_PIPE  popen
#define CLOSE_PIPE pclose
#define NO_ERRORS  "2>/dev/null"
#endif

#define API_URL       "https://api.frankfurter.dev/v2"
#define RESPONSE_SIZE 65536

/* ===================================================================
 * Currency list (the ones the Frankfurter API covers; shown in menus)
 * =================================================================== */

const CurrencyInfo CURRENCIES[] = {
    {"AUD", "Australian Dollar"},   {"BGN", "Bulgarian Lev"},
    {"BRL", "Brazilian Real"},      {"CAD", "Canadian Dollar"},
    {"CHF", "Swiss Franc"},         {"CNY", "Chinese Yuan"},
    {"CZK", "Czech Koruna"},        {"DKK", "Danish Krone"},
    {"EUR", "Euro"},                {"GBP", "British Pound"},
    {"HKD", "Hong Kong Dollar"},    {"HUF", "Hungarian Forint"},
    {"IDR", "Indonesian Rupiah"},   {"ILS", "Israeli Shekel"},
    {"INR", "Indian Rupee"},        {"ISK", "Icelandic Krona"},
    {"JPY", "Japanese Yen"},        {"KRW", "South Korean Won"},
    {"MXN", "Mexican Peso"},        {"MYR", "Malaysian Ringgit"},
    {"NOK", "Norwegian Krone"},     {"NZD", "New Zealand Dollar"},
    {"PHP", "Philippine Peso"},     {"PLN", "Polish Zloty"},
    {"RON", "Romanian Leu"},        {"SEK", "Swedish Krona"},
    {"SGD", "Singapore Dollar"},    {"THB", "Thai Baht"},
    {"TRY", "Turkish Lira"},        {"USD", "US Dollar"},
    {"ZAR", "South African Rand"},
};

const int CURRENCY_COUNT = (int)(sizeof CURRENCIES / sizeof CURRENCIES[0]);

int is_currency_code(const char *code)
{
    int i;

    if (code == NULL || strlen(code) != 3)
        return 0;

    for (i = 0; i < 3; i++) {
        if (!isalpha((unsigned char)code[i]))
            return 0;
    }

    return 1;
}

int normalize_code(const char *code, char out[CODE_LEN])
{
    int i;

    out[0] = '\0';
    if (!is_currency_code(code))
        return 0;

    for (i = 0; i < 3; i++)
        out[i] = (char)toupper((unsigned char)code[i]);
    out[3] = '\0';

    return 1;
}

const char *currency_name(const char *code)
{
    int i;

    for (i = 0; i < CURRENCY_COUNT; i++) {
        if (code != NULL && strcmp(CURRENCIES[i].code, code) == 0)
            return CURRENCIES[i].name;
    }

    return "";
}

/* ===================================================================
 * Internet: run curl and read its output
 * =================================================================== */

static char response[RESPONSE_SIZE];

/* Downloads url into response[]. Returns the number of bytes, 0 on error
 * (no internet, unknown currency, or curl missing). */
static size_t http_get(const char *url)
{
    char command[600];
    FILE *pipe;
    size_t n;

    /* -s quiet, -f fail on HTTP errors (e.g. unknown currency), -m timeout */
    snprintf(command, sizeof(command),
             "curl -s -f -m 10 \"%s\" " NO_ERRORS, url);

    pipe = OPEN_PIPE(command, "r");
    if (pipe == NULL)
        return 0;

    n = fread(response, 1, sizeof(response) - 1, pipe);
    response[n] = '\0';

    if (CLOSE_PIPE(pipe) != 0)
        return 0;

    return n;
}

/* Finds "key": in json (from p onwards) and reads the number after it.
 * Returns a pointer just past the number, or NULL if not found. */
static const char *json_number_after(const char *p, const char *key,
                                     double *out)
{
    char pattern[32];
    char *end;

    snprintf(pattern, sizeof(pattern), "\"%s\"", key);
    p = strstr(p, pattern);
    if (p == NULL)
        return NULL;

    p = strchr(p + strlen(pattern), ':');
    if (p == NULL)
        return NULL;

    *out = strtod(p + 1, &end);
    return end == p + 1 ? NULL : end;
}

/* Same, for a "key":"text" value (copied into out, at most size-1 chars) */
static const char *json_string_after(const char *p, const char *key,
                                     char *out, size_t size)
{
    char pattern[32];
    const char *start, *end;
    size_t n;

    snprintf(pattern, sizeof(pattern), "\"%s\"", key);
    p = strstr(p, pattern);
    if (p == NULL)
        return NULL;

    start = strchr(p + strlen(pattern), '"');
    if (start == NULL)
        return NULL;
    start++;

    end = strchr(start, '"');
    if (end == NULL)
        return NULL;

    n = (size_t)(end - start);
    if (n >= size)
        n = size - 1;
    memcpy(out, start, n);
    out[n] = '\0';

    return end + 1;
}

/* ===================================================================
 * Saved rate files: data/rates_<BASE>_<QUOTE>.csv
 * =================================================================== */

static void rate_file(const char *base, const char *quote,
                      char *path, size_t size)
{
    snprintf(path, size, "%s/data/rates_%s_%s.csv", app_root(), base, quote);
}

int save_historical_rates(const HistoricalRate rates[], int count)
{
    char path[MAX_PATH_LEN + 64];
    FILE *file;
    int i;

    if (rates == NULL || count <= 0)
        return 0;

    rate_file(rates[0].base, rates[0].quote, path, sizeof(path));
    file = fopen(path, "w");
    if (file == NULL)
        return 0;

    fprintf(file, "Date,Base,Quote,Rate\n");
    for (i = 0; i < count; i++) {
        fprintf(file, "%s,%s,%s,%.6f\n",
                rates[i].date, rates[i].base, rates[i].quote, rates[i].rate);
    }

    fclose(file);
    return 1;
}

int load_historical_rates(const char *base, const char *quote,
                          HistoricalRate rates[], int max_rates)
{
    char path[MAX_PATH_LEN + 64];
    char line[128];
    FILE *file;
    int count = 0;

    if (!is_currency_code(base) || !is_currency_code(quote) ||
        rates == NULL || max_rates <= 0)
        return 0;

    rate_file(base, quote, path, sizeof(path));
    file = fopen(path, "r");
    if (file == NULL)
        return 0;

    while (count < max_rates && fgets(line, sizeof(line), file) != NULL) {
        HistoricalRate *r = &rates[count];

        /* the header line does not match and is skipped */
        if (sscanf(line, "%10[^,],%3[^,],%3[^,],%lf",
                   r->date, r->base, r->quote, &r->rate) == 4 &&
            r->rate > 0.0)
            count++;
    }

    fclose(file);
    return count;
}

/* ===================================================================
 * Rates
 * =================================================================== */

int get_exchange_rate(const char *from, const char *to, double *rate)
{
    char url[200];
    HistoricalRate saved[MAX_RATES];
    int n;

    if (!is_currency_code(from) || !is_currency_code(to) || rate == NULL)
        return 0;

    if (strcmp(from, to) == 0) {
        *rate = 1.0;
        return 1;
    }

    /* 1. Online: {"date":"...","base":"USD","quote":"THB","rate":32.4} */
    snprintf(url, sizeof(url), "%s/rate/%s/%s", API_URL, from, to);
    if (http_get(url) > 0 &&
        json_number_after(response, "rate", rate) != NULL && *rate > 0.0)
        return 1;

    /* 2. Offline: newest saved rate, in either direction */
    n = load_historical_rates(from, to, saved, MAX_RATES);
    if (n > 0) {
        *rate = saved[n - 1].rate;
        return 2;
    }

    n = load_historical_rates(to, from, saved, MAX_RATES);
    if (n > 0) {
        *rate = 1.0 / saved[n - 1].rate;
        return 2;
    }

    return 0;
}

int get_historical_rates(const char *base, const char *quote,
                         const char *start_date, const char *end_date,
                         HistoricalRate rates[], int max_rates)
{
    char url[300];
    const char *p;
    int count = 0;

    if (!is_currency_code(base) || !is_currency_code(quote) ||
        start_date == NULL || end_date == NULL ||
        strlen(start_date) != 10 || strlen(end_date) != 10 ||
        rates == NULL || max_rates <= 0)
        return 0;

    /* [{"date":"2026-11-02","base":"USD","quote":"THB","rate":33.6}, ...] */
    snprintf(url, sizeof(url), "%s/rates?from=%s&to=%s&base=%s&quotes=%s",
             API_URL, start_date, end_date, base, quote);
    if (http_get(url) == 0)
        return 0;

    p = response;
    while (count < max_rates) {
        HistoricalRate *r = &rates[count];

        p = json_string_after(p, "date", r->date, sizeof(r->date));
        if (p == NULL)
            break;

        p = json_number_after(p, "rate", &r->rate);
        if (p == NULL)
            break;

        strcpy(r->base, base);
        strcpy(r->quote, quote);

        if (r->rate > 0.0)
            count++;
    }

    return count;
}

/* Date `days_ago` days before today, as YYYY-MM-DD */
static void date_days_ago(int days_ago, char out[11])
{
    time_t t = time(NULL) - (time_t)days_ago * 24 * 60 * 60;
    strftime(out, 11, "%Y-%m-%d", localtime(&t));
}

int get_rate_history(const char *base, const char *quote, int days,
                     HistoricalRate rates[], int max_rates, int *from_cache)
{
    char start[11], end[11];
    int count;

    if (from_cache != NULL)
        *from_cache = 0;

    date_days_ago(days, start);
    date_days_ago(0, end);

    count = get_historical_rates(base, quote, start, end, rates, max_rates);
    if (count > 0) {
        save_historical_rates(rates, count);    /* for offline use */
        return count;
    }

    if (from_cache != NULL)
        *from_cache = 1;
    return load_historical_rates(base, quote, rates, max_rates);
}

/* ===================================================================
 * Calculations
 * =================================================================== */

double calculate_average_rate(const HistoricalRate rates[], int count)
{
    double total = 0.0;
    int i;

    if (rates == NULL || count <= 0)
        return 0.0;

    for (i = 0; i < count; i++)
        total += rates[i].rate;

    return total / count;
}

double calculate_percentage_change(double first_rate, double last_rate)
{
    if (first_rate <= 0.0)
        return 0.0;

    return (last_rate - first_rate) / first_rate * 100.0;
}

const char *analyze_currency_trend(double percentage_change)
{
    if (percentage_change > 0.5)
        return "Upward trend";
    if (percentage_change < -0.5)
        return "Downward trend";
    return "Relatively stable";
}

double forecast_next_rate(const HistoricalRate rates[], int count, int period)
{
    double total = 0.0;
    int i;

    if (rates == NULL || count <= 0 || period <= 0 || period > count)
        return 0.0;

    for (i = count - period; i < count; i++)
        total += rates[i].rate;

    return total / period;
}

double convert_currency(double amount, double rate)
{
    return amount * rate;
}

double calculate_import_cost_impact(double amount,
                                    double current_rate,
                                    double forecast_rate,
                                    double *current_cost,
                                    double *forecast_cost)
{
    if (amount < 0.0 || current_rate <= 0.0 || forecast_rate <= 0.0 ||
        current_cost == NULL || forecast_cost == NULL)
        return 0.0;

    *current_cost = convert_currency(amount, current_rate);
    *forecast_cost = convert_currency(amount, forecast_rate);

    return *forecast_cost - *current_cost;
}

int analyze_import(const HistoricalRate rates[], int count, double amount,
                   ImportForecast *out)
{
    int i;

    if (rates == NULL || out == NULL || count < 2 || amount < 0.0)
        return 0;

    strcpy(out->foreign, rates[0].base);
    strcpy(out->home, rates[0].quote);
    out->count = count;
    strcpy(out->first_date, rates[0].date);
    strcpy(out->last_date, rates[count - 1].date);

    out->first_rate = rates[0].rate;
    out->latest_rate = rates[count - 1].rate;
    out->average_rate = calculate_average_rate(rates, count);
    out->low_rate = out->high_rate = rates[0].rate;
    for (i = 1; i < count; i++) {
        if (rates[i].rate < out->low_rate)  out->low_rate = rates[i].rate;
        if (rates[i].rate > out->high_rate) out->high_rate = rates[i].rate;
    }

    out->change_pct = calculate_percentage_change(out->first_rate,
                                                  out->latest_rate);
    out->trend = analyze_currency_trend(out->change_pct);

    out->period = count < FORECAST_PERIOD ? count : FORECAST_PERIOD;
    out->forecast_rate = forecast_next_rate(rates, count, out->period);

    out->amount = amount;
    out->impact = calculate_import_cost_impact(amount, out->latest_rate,
                                               out->forecast_rate,
                                               &out->current_cost,
                                               &out->forecast_cost);
    return 1;
}

int forecast_import_cost(const char *foreign, const char *home, int days,
                         double amount, HistoricalRate rates[], int max_rates,
                         ImportForecast *out)
{
    int count, from_cache;

    if (!is_currency_code(foreign) || !is_currency_code(home) ||
        strcmp(foreign, home) == 0 || days < 2)
        return 0;

    count = get_rate_history(foreign, home, days, rates, max_rates,
                             &from_cache);
    if (!analyze_import(rates, count, amount, out))
        return 0;

    out->from_cache = from_cache;
    return count;
}

/* ===================================================================
 * Terminal menu
 * =================================================================== */

/* Asks for a currency code. Enter keeps def (if def is not empty). */
static void ask_code(const char *prompt, const char *def, char out[CODE_LEN])
{
    char line[32], full[96];

    if (def != NULL && def[0] != '\0')
        snprintf(full, sizeof(full), "%s [Enter = %s]: ", prompt, def);
    else
        snprintf(full, sizeof(full), "%s: ", prompt);

    while (1) {
        read_line(full, line, sizeof(line));

        if (line[0] == '\0' && def != NULL && def[0] != '\0') {
            strcpy(out, def);
            return;
        }
        if (normalize_code(line, out))
            return;

        printf("Use a 3-letter currency code, e.g. USD, EUR, JPY, CNY.\n");
    }
}

static void show_currency_list(void)
{
    int i;

    printf("\n  Supported currencies\n  ");
    for (i = 0; i < CURRENCY_COUNT; i++) {
        printf("%s %-20s", CURRENCIES[i].code, CURRENCIES[i].name);
        printf((i % 3 == 2) ? "\n  " : "  ");
    }
    printf("\n");
}

static void convert_menu(const char *home)
{
    char from[CODE_LEN], to[CODE_LEN];
    double amount, rate;
    int source;

    printf("\n----- CONVERT CURRENCY -----\n");
    ask_code("From currency", "USD", from);
    ask_code("To currency  ", home, to);
    amount = read_double("Amount       : ", 0.01);

    source = get_exchange_rate(from, to, &rate);
    if (source == 0) {
        printf("\nCould not get a %s -> %s rate.\n", from, to);
        printf("Check the codes and your internet connection.\n");
        return;
    }

    printf("\n  1 %s = %.4f %s%s\n", from, rate, to,
           source == 2 ? "  (saved rate, offline)" : "");
    printf("  1 %s = %.4f %s\n", to, 1.0 / rate, from);
    printf("  %.2f %s = %.2f %s\n", amount, from,
           convert_currency(amount, rate), to);
}

/* Small text chart of the rates (one row per rate, newest last) */
static void print_rate_chart(const HistoricalRate rates[], int count,
                             double low, double high)
{
    const int width = 30;
    int step = count > 15 ? (count + 14) / 15 : 1;   /* at most ~15 rows */
    int i, j, bar;

    printf("\n  Rate history (every %d day%s)\n", step, step > 1 ? "s" : "");
    for (i = (count - 1) % step; i < count; i += step) {
        bar = high > low
            ? 1 + (int)((rates[i].rate - low) / (high - low) * (width - 1))
            : width / 2;
        printf("  %s %10.4f |", rates[i].date, rates[i].rate);
        for (j = 0; j < bar; j++)
            putchar('#');
        putchar('\n');
    }
}

static void forecast_menu(const char *home)
{
    static HistoricalRate rates[MAX_RATES];
    ImportForecast f;
    char foreign[CODE_LEN], prompt[64];
    int days;
    double amount;

    printf("\n----- IMPORT COST FORECAST -----\n");
    printf("Your business pays in %s. Which currency does your supplier use?\n",
           home);
    ask_code("Supplier currency", strcmp(home, "USD") == 0 ? "EUR" : "USD",
             foreign);
    if (strcmp(foreign, home) == 0) {
        printf("That is your own currency: there is no exchange cost.\n");
        return;
    }

    days = read_int("Days of history to use (7-365): ", 7, 365);
    snprintf(prompt, sizeof(prompt), "Import amount in %s: ", foreign);
    amount = read_double(prompt, 0.01);

    printf("\nGetting %s -> %s rates...\n", foreign, home);
    if (forecast_import_cost(foreign, home, days, amount,
                             rates, MAX_RATES, &f) == 0) {
        printf("Could not get rates for %s -> %s.\n", foreign, home);
        printf("Check the code and your internet connection.\n");
        return;
    }

    printf("\n================================================\n");
    printf("  %s -> %s  (%s%s)\n", f.foreign, f.home,
           currency_name(f.foreign), f.from_cache ? ", saved data" : "");
    printf("================================================\n");
    printf("  Period          : %s to %s (%d rates)\n",
           f.first_date, f.last_date, f.count);
    printf("  First rate      : %.4f %s\n", f.first_rate, f.home);
    printf("  Latest rate     : %.4f %s\n", f.latest_rate, f.home);
    printf("  Low / High      : %.4f / %.4f\n", f.low_rate, f.high_rate);
    printf("  Average rate    : %.4f\n", f.average_rate);
    printf("  Change          : %+.2f%%  (%s)\n", f.change_pct, f.trend);
    printf("  Forecast rate   : %.4f  (%d-day moving average)\n",
           f.forecast_rate, f.period);

    print_rate_chart(rates, f.count, f.low_rate, f.high_rate);

    printf("\n  IMPORT OF %.2f %s\n", f.amount, f.foreign);
    printf("  Cost today      : %12.2f %s\n", f.current_cost, f.home);
    printf("  Forecast cost   : %12.2f %s\n", f.forecast_cost, f.home);
    printf("  Difference      : %+12.2f %s\n", f.impact, f.home);

    if (f.impact > 0.005)
        printf("  -> Importing may get MORE expensive: consider buying now.\n");
    else if (f.impact < -0.005)
        printf("  -> Importing may get CHEAPER: waiting could save money.\n");
    else
        printf("  -> No real change expected.\n");

    if (f.from_cache)
        printf("\n  (Offline: used the rates saved on %s.)\n", f.last_date);
}

void currency_menu(const Business *biz)
{
    char home[CODE_LEN];
    int choice;

    /* Home currency = the business currency, if it is a real code */
    if (biz == NULL || !normalize_code(biz->currency, home)) {
        printf("\nYour business currency \"%s\" is not a 3-letter code.\n",
               biz != NULL ? biz->currency : "");
        ask_code("Which currency should be used as home currency", "THB",
                 home);
    }

    do {
        printf("\n");
        print_line();
        printf("     CURRENCY EXCHANGE & FORECAST\n");
        printf("     Business currency: %s %s\n", home, currency_name(home));
        print_line();
        printf(" 1. Convert between any two currencies\n");
        printf(" 2. Forecast import cost (supplier currency -> %s)\n", home);
        printf(" 3. List supported currencies\n");
        printf(" 0. Back to main menu\n");
        print_line();

        choice = read_int("Select an option: ", 0, 3);

        if (choice == 1)
            convert_menu(home);
        else if (choice == 2)
            forecast_menu(home);
        else if (choice == 3)
            show_currency_list();

    } while (choice != 0);
}
