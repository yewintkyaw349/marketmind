
#ifndef CURRENCY_H
#define CURRENCY_H

#include "common.h"

#define MAX_CURRENCIES 20

typedef struct {
    char code[4];
    double rate;
} ExchangeRate;
typedef struct {
    char date[11];
    char base[4];
    char quote[4];
    double rate;
} HistoricalRate;
/* Retrieve the latest exchange rate */
int get_exchange_rate(const char *from, const char *to, double *rate);
/* Retrieve historical exchange rates */
int get_historical_rates(const char *currency,
                         const char *to,
                         const char *start_date,
                         const char *end_date,
                         HistoricalRate rates[],
                         int max_rates);

/* Save historical exchange rates to a CSV file */
int save_historical_rates(const HistoricalRate rates[], int count);
/* Calculate the average historical exchange rate */
double calculate_average_rate(const HistoricalRate rates[], int count);

/* Calculate the percentage change in exchange rates */
double calculate_percentage_change(double first_rate, double last_rate);
const char *analyze_currency_trend(double percentage_change);
/* Estimate the next exchange rate using a moving average */
double forecast_next_rate(const HistoricalRate rates[], int count, int period);
/* Convert an amount using an exchange rate */
double convert_currency(double amount, double rate);
/* Calculate the impact of exchange rate changes on import costs */
double calculate_import_cost_impact(double amount,
                                     double current_rate,
                                     double forecast_rate,
                                     double *current_cost,
                                     double *forecast_cost);
/* Display currency exchange information */
void currency_menu(void);

#endif
