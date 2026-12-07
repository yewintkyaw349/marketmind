/*
 * currency.h - Currency Exchange & Import Cost Forecast
 * Module owner: Khubi Pradhan (69070503493)
 *
 * Works with any pair of currencies: the business's own currency (the
 * "home" currency chosen at setup, e.g. THB) and a foreign currency it
 * buys from (e.g. USD, EUR, JPY, CNY).
 *
 * Live rates come from the free Frankfurter API (api.frankfurter.dev),
 * fetched with the curl command that ships with Windows 10/11, macOS and
 * Linux, so no extra library is needed. Every history download is saved
 * to data/rates_<FOREIGN>_<HOME>.csv and used when there is no internet.
 */

#ifndef CURRENCY_H
#define CURRENCY_H

#include "common.h"

#define CODE_LEN        4     /* "USD" + '\0' */
#define MAX_RATES       400   /* enough for one year of daily rates */
#define FORECAST_PERIOD 7     /* moving average over the last 7 rates */

typedef struct {
    char date[11];            /* YYYY-MM-DD */
    char base[CODE_LEN];      /* 1 unit of this currency ...  */
    char quote[CODE_LEN];     /* ... costs `rate` of this one */
    double rate;
} HistoricalRate;

/* Everything the terminal and the website show for one forecast */
typedef struct {
    char foreign[CODE_LEN];   /* currency the supplier is paid in */
    char home[CODE_LEN];      /* business currency                */
    int count;                /* number of daily rates used       */
    int from_cache;           /* 1 = offline, used the saved file */
    char first_date[11];
    char last_date[11];
    double first_rate;        /* home per 1 foreign */
    double latest_rate;
    double average_rate;
    double low_rate;
    double high_rate;
    double change_pct;        /* first -> latest, in % */
    const char *trend;
    int period;               /* moving-average length */
    double forecast_rate;
    double amount;            /* import amount, in foreign currency */
    double current_cost;      /* in home currency */
    double forecast_cost;
    double impact;            /* forecast_cost - current_cost */
} ImportForecast;

/* A currency the website and menu offer (any 3-letter code still works) */
typedef struct {
    const char *code;
    const char *name;
} CurrencyInfo;

extern const CurrencyInfo CURRENCIES[];
extern const int CURRENCY_COUNT;

/* 1 if code is three letters (e.g. "usd" or "USD"), else 0 */
int  is_currency_code(const char *code);

/* Copies code into out in capitals ("usd" -> "USD").
 * Returns 1 if it is a valid code, else 0 (out is then empty). */
int  normalize_code(const char *code, char out[CODE_LEN]);

/* Name of a currency code ("Thai Baht"), or "" if not in the list */
const char *currency_name(const char *code);

/* ----- Online / offline data ---------------------------------------- */

/* Latest rate: how many `to` for 1 `from`. Uses the internet first, then
 * the newest saved rate (either direction). Returns 1 online, 2 offline
 * (saved file), 0 if no rate could be found. */
int  get_exchange_rate(const char *from, const char *to, double *rate);

/* Daily rates of base -> quote between two dates (YYYY-MM-DD) from the
 * internet. Returns the number of rates stored (oldest first), 0 on error. */
int  get_historical_rates(const char *base, const char *quote,
                          const char *start_date, const char *end_date,
                          HistoricalRate rates[], int max_rates);

/* Saves / loads data/rates_<base>_<quote>.csv.
 * save returns 1 on success; load returns the number of rates read. */
int  save_historical_rates(const HistoricalRate rates[], int count);
int  load_historical_rates(const char *base, const char *quote,
                           HistoricalRate rates[], int max_rates);

/* The last `days` days of base -> quote: online if possible (and saved),
 * otherwise the saved file. *from_cache is set to 1 when offline. */
int  get_rate_history(const char *base, const char *quote, int days,
                      HistoricalRate rates[], int max_rates, int *from_cache);

/* ----- Calculations (no internet needed) ---------------------------- */

double calculate_average_rate(const HistoricalRate rates[], int count);
double calculate_percentage_change(double first_rate, double last_rate);
const char *analyze_currency_trend(double percentage_change);

/* Average of the last `period` rates, used as the next-rate forecast.
 * Returns 0.0 for invalid input. */
double forecast_next_rate(const HistoricalRate rates[], int count, int period);

double convert_currency(double amount, double rate);

/* Import cost now and at the forecast rate (both in home currency).
 * Returns forecast_cost - current_cost. */
double calculate_import_cost_impact(double amount,
                                    double current_rate,
                                    double forecast_rate,
                                    double *current_cost,
                                    double *forecast_cost);

/* Fills out from rates[0..count-1] (oldest first) for an import of
 * `amount` foreign currency. Returns 1 on success, 0 if count < 2. */
int  analyze_import(const HistoricalRate rates[], int count, double amount,
                    ImportForecast *out);

/* Downloads (or loads) `days` of foreign -> home rates into rates[] and
 * analyzes an import of `amount`. Returns the number of rates, 0 on error. */
int  forecast_import_cost(const char *foreign, const char *home, int days,
                          double amount, HistoricalRate rates[], int max_rates,
                          ImportForecast *out);

/* ----- Terminal menu ------------------------------------------------ */

/* Currency exchange & import forecast, using biz->currency as the home
 * currency (asks for one if it is not a 3-letter code). */
void currency_menu(const Business *biz);

#endif
