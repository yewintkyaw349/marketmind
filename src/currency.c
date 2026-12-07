
#include <ctype.h>
#include <stdio.h>
#include <string.h>
#include <curl/curl.h>
#include <cjson/cJSON.h>

#include "currency.h"

typedef struct {
    char data[32768];
    size_t length;
} ResponseBuffer;

static int curl_initialized = 0;

/* Initialize libcurl */
static int initialize_curl(void)
{
    if (!curl_initialized) {
        if (curl_global_init(CURL_GLOBAL_DEFAULT) != CURLE_OK) {
            return 0;
        }

        curl_initialized = 1;
    }

    return 1;
}

/* Receives the API response */
static size_t write_callback(void *contents, size_t size,
                             size_t nmemb, void *userp)
{
    ResponseBuffer *buffer = (ResponseBuffer *)userp;
    size_t total = size * nmemb;

    if (total > sizeof(buffer->data) - buffer->length - 1) {
        return 0;
    }

    memcpy(buffer->data + buffer->length, contents, total);
    buffer->length += total;
    buffer->data[buffer->length] = '\0';

    return total;
}

/* Retrieve the latest exchange rate */
int get_exchange_rate(const char *from, const char *to, double *rate)
{
    CURL *curl;
    CURLcode result;
    long status_code;
    char url[256];

    ResponseBuffer response = {{0}, 0};

    if (from == NULL || to == NULL || rate == NULL ||
        strlen(from) != 3 || strlen(to) != 3) {
        return 0;
    }

    if (!initialize_curl()) {
        return 0;
    }

    snprintf(url, sizeof(url),
             "https://api.frankfurter.dev/v2/rate/%s/%s",
             from, to);

    curl = curl_easy_init();

    if (curl == NULL) {
        return 0;
    }

    curl_easy_setopt(curl, CURLOPT_URL, url);
    curl_easy_setopt(curl, CURLOPT_WRITEFUNCTION, write_callback);
    curl_easy_setopt(curl, CURLOPT_WRITEDATA, &response);
    curl_easy_setopt(curl, CURLOPT_TIMEOUT, 15L);

    result = curl_easy_perform(curl);

    curl_easy_getinfo(curl, CURLINFO_RESPONSE_CODE, &status_code);

    curl_easy_cleanup(curl);

    if (result != CURLE_OK || status_code != 200) {
        return 0;
    }

    cJSON *json = cJSON_Parse(response.data);

    if (json == NULL) {
        return 0;
    }

    cJSON *rate_item = cJSON_GetObjectItemCaseSensitive(json, "rate");

    if (!cJSON_IsNumber(rate_item)) {
        cJSON_Delete(json);
        return 0;
    }

    *rate = rate_item->valuedouble;

    cJSON_Delete(json);

    return 1;
}

/* Retrieve historical exchange rates */
int get_historical_rates(const char *currency,
                         const char *to,
                         const char *start_date,
                         const char *end_date,
                         HistoricalRate rates[],
                         int max_rates)
{
    CURL *curl;
    CURLcode result;
    long status_code;
    char url[512];

    ResponseBuffer response = {{0}, 0};

    if (currency == NULL || to == NULL ||
        start_date == NULL || end_date == NULL ||
        rates == NULL || max_rates <= 0 ||
        strlen(currency) != 3 || strlen(to) != 3 ||
        strlen(start_date) != 10 || strlen(end_date) != 10) {
        return 0;
    }

    if (!initialize_curl()) {
        return 0;
    }

    snprintf(url, sizeof(url),
             "https://api.frankfurter.dev/v2/rates"
             "?from=%s&to=%s&base=%s&quotes=%s",
             start_date, end_date, currency, to);

    curl = curl_easy_init();

    if (curl == NULL) {
        return 0;
    }

    curl_easy_setopt(curl, CURLOPT_URL, url);
    curl_easy_setopt(curl, CURLOPT_WRITEFUNCTION, write_callback);
    curl_easy_setopt(curl, CURLOPT_WRITEDATA, &response);
    curl_easy_setopt(curl, CURLOPT_TIMEOUT, 15L);

    result = curl_easy_perform(curl);

    curl_easy_getinfo(curl, CURLINFO_RESPONSE_CODE, &status_code);

    curl_easy_cleanup(curl);

    if (result != CURLE_OK || status_code != 200) {
        return 0;
    }

    cJSON *json = cJSON_Parse(response.data);

    if (!cJSON_IsArray(json)) {
        cJSON_Delete(json);
        return 0;
    }

    int count = 0;
    int total = cJSON_GetArraySize(json);

    for (int i = 0; i < total && count < max_rates; i++) {
        cJSON *item = cJSON_GetArrayItem(json, i);

        cJSON *date = cJSON_GetObjectItemCaseSensitive(item, "date");
        cJSON *base = cJSON_GetObjectItemCaseSensitive(item, "base");
        cJSON *quote = cJSON_GetObjectItemCaseSensitive(item, "quote");
        cJSON *rate = cJSON_GetObjectItemCaseSensitive(item, "rate");

        if (cJSON_IsString(date) &&
            cJSON_IsString(base) &&
            cJSON_IsString(quote) &&
            cJSON_IsNumber(rate)) {

            snprintf(rates[count].date, sizeof(rates[count].date),
                     "%s", date->valuestring);

            snprintf(rates[count].base, sizeof(rates[count].base),
                     "%s", base->valuestring);

            snprintf(rates[count].quote, sizeof(rates[count].quote),
                     "%s", quote->valuestring);

            rates[count].rate = rate->valuedouble;

            count++;
        }
    }

    cJSON_Delete(json);

    return count;
}

/* Save historical exchange rates to a CSV file */
int save_historical_rates(const HistoricalRate rates[], int count)
{
    FILE *file;

    if (rates == NULL || count <= 0) {
        return 0;
    }

    file = fopen("data/exchange_history.csv", "w");

    if (file == NULL) {
        return 0;
    }

    fprintf(file, "Date,Base,Quote,Rate\n");

    for (int i = 0; i < count; i++) {
        fprintf(file, "%s,%s,%s,%.6f\n",
                rates[i].date,
                rates[i].base,
                rates[i].quote,
                rates[i].rate);
    }

    fclose(file);

    return 1;
}

/* Calculate the average historical exchange rate */
double calculate_average_rate(const HistoricalRate rates[], int count)
{
    double total = 0.0;

    if (rates == NULL || count <= 0) {
        return 0.0;
    }

    for (int i = 0; i < count; i++) {
        total += rates[i].rate;
    }

    return total / count;
}

/* Calculate the percentage change in exchange rates */
double calculate_percentage_change(double first_rate, double last_rate)
{
    if (first_rate <= 0.0) {
        return 0.0;
    }

    return ((last_rate - first_rate) / first_rate) * 100.0;
}
/* Identify the direction of exchange rate movement */
const char *analyze_currency_trend(double percentage_change)
{
    if (percentage_change > 0.5) {
        return "Upward trend";
    }
    else if (percentage_change < -0.5) {
        return "Downward trend";
    }
    else {
        return "Relatively stable";
    }
}
/* Estimate the next exchange rate using a moving average */
double forecast_next_rate(const HistoricalRate rates[], int count, int period)
{
    double total = 0.0;

    if (rates == NULL || count <= 0 || period <= 0 || period > count) {
        return 0.0;
    }

    for (int i = count - period; i < count; i++) {
        total += rates[i].rate;
    }

    return total / period;
}

/* Convert an amount using an exchange rate */
double convert_currency(double amount, double rate)
{
    return amount * rate;
}
/* Calculate the impact of exchange rate changes on import costs */
double calculate_import_cost_impact(double amount,
                                     double current_rate,
                                     double forecast_rate,
                                     double *current_cost,
                                     double *forecast_cost)
{
    if (amount < 0.0 || current_rate <= 0.0 ||
        forecast_rate <= 0.0 ||
        current_cost == NULL || forecast_cost == NULL) {
        return 0.0;
    }

    *current_cost = convert_currency(amount, current_rate);
    *forecast_cost = convert_currency(amount, forecast_rate);

    return *forecast_cost - *current_cost;
}
/* Check whether a currency code contains exactly three letters */
static int valid_currency_code(const char *code)
{
    if (code == NULL || strlen(code) != 3) {
        return 0;
    }

    for (int i = 0; i < 3; i++) {
        if (!isalpha((unsigned char)code[i])) {
            return 0;
        }
    }

    return 1;
}


/* Display historical exchange rate analysis */
static void historical_analysis(void)
{
    char from[20];
    char to[20];
    char start_date[20];
    char end_date[20];

    HistoricalRate rates[100];

    printf("\n===== HISTORICAL RATE ANALYSIS =====\n");

    read_line("Enter source currency (e.g. USD): ",
              from, sizeof(from));

    read_line("Enter target currency (e.g. THB): ",
              to, sizeof(to));

    read_line("Enter start date (YYYY-MM-DD): ",
              start_date, sizeof(start_date));

    read_line("Enter end date (YYYY-MM-DD): ",
              end_date, sizeof(end_date));

    for (int i = 0; from[i] != '\0'; i++)
        from[i] = (char)toupper((unsigned char)from[i]);

    for (int i = 0; to[i] != '\0'; i++)
        to[i] = (char)toupper((unsigned char)to[i]);

    if (!valid_currency_code(from) ||
        !valid_currency_code(to)) {
        printf("\nInvalid currency code. Use three letters.\n");
        return;
    }

    int count = get_historical_rates(
        from, to, start_date, end_date, rates, 100
    );

    if (count <= 0) {
        printf("\nCould not retrieve historical rates.\n");
        printf("Check your dates, currency codes or internet connection.\n");
        return;
    }

    double average = calculate_average_rate(rates, count);

    double change = calculate_percentage_change(
        rates[0].rate, rates[count - 1].rate
    );
    const char *trend = analyze_currency_trend(change);

    int forecast_period = count < 7 ? count : 7;
    double forecast = forecast_next_rate(rates, count, forecast_period);

    printf("\n===== EXCHANGE RATE ANALYSIS =====\n");

    printf("Currency pair: %s/%s\n", from, to);
    printf("Historical records: %d\n", count);
    printf("First rate: %.4f\n", rates[0].rate);
    printf("Latest rate: %.4f\n", rates[count - 1].rate);
    printf("Average rate: %.4f\n", average);
    printf("Percentage change: %.2f%%\n", change);
    printf("Currency trend: %s\n", trend);
    printf("Forecast (%d-period average): %.4f\n",
        forecast_period, forecast);
    double import_amount;
double current_cost;
double forecast_cost;
double impact;

import_amount = read_double(
    "\nEnter import amount in source currency: ", 0.01
);

impact = calculate_import_cost_impact(
    import_amount,
    rates[count - 1].rate,
    forecast,
    &current_cost,
    &forecast_cost
);

printf("\n===== IMPORT COST IMPACT =====\n");
printf("Import amount: %.2f %s\n", import_amount, from);
printf("Current import cost: %.2f %s\n", current_cost, to);
printf("Forecast import cost: %.2f %s\n", forecast_cost, to);
printf("Expected cost change: %.2f %s\n", impact, to);

if (impact > 0.0) {
    printf("Importing may become more expensive.\n");
}
else if (impact < 0.0) {
    printf("Importing may become cheaper.\n");
}
else {
    printf("No expected change in import cost.\n");
}

    if (save_historical_rates(rates, count)) {
        printf("\nHistorical data saved successfully.\n");
    }
}

/* Display currency exchange menu */
void currency_menu(void)
{
    int choice;
    char from[20];
    char to[20];
    double amount;
    double rate;

    do {
        printf("\n===== CURRENCY EXCHANGE =====\n");
        printf("1. Convert currency\n");
        printf("2. Historical analysis and forecast\n");
        printf("0. Back to main menu\n");

        choice = read_int("Select an option: ", 0, 2);

        if (choice == 1) {
            amount = read_double("Enter amount: ", 0.01);

            read_line("Enter source currency (e.g. USD): ",
                      from, sizeof(from));

            read_line("Enter target currency (e.g. THB): ",
                      to, sizeof(to));

            for (int i = 0; from[i] != '\0'; i++)
                from[i] = (char)toupper((unsigned char)from[i]);

            for (int i = 0; to[i] != '\0'; i++)
                to[i] = (char)toupper((unsigned char)to[i]);

            if (!valid_currency_code(from) ||
                !valid_currency_code(to)) {
                printf("\nInvalid currency code. Use three letters.\n");
                continue;
            }

            if (strcmp(from, to) == 0) {
                rate = 1.0;
            }
            else if (!get_exchange_rate(from, to, &rate)) {
                printf("\nCould not retrieve exchange rate.\n");
                printf("Check your currency codes or internet connection.\n");
                continue;
            }

            printf("\nExchange rate: %.4f %s per %s\n",
                   rate, to, from);

            printf("%.2f %s = %.2f %s\n",
                   amount, from,
                   convert_currency(amount, rate), to);
        }
        else if (choice == 2) {
            historical_analysis();
        }

    } while (choice != 0);
}
