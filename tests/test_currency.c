/*
 * test_currency.c - unit tests for currency.c (no internet needed)
 *
 * Built and run by "make test". By hand, from the project root:
 *
 *   gcc -std=c99 -Wall -Wextra -Iinclude tests/test_currency.c src/currency.c src/reports.c src/business.c -lm -o test_currency
 *   ./test_currency
 *
 * Set MARKETMIND_HOME to a scratch folder first (make test uses build/test)
 * so the save/load test does not write into your real data/ folder.
 */
#include <stdio.h>
#include <string.h>
#include <math.h>

#include "currency.h"

static int passed = 0, failed = 0;

static void check(int ok, const char *name)
{
    if (ok) {
        passed++;
        printf("  PASS  %s\n", name);
    } else {
        failed++;
        printf("  FAIL  %s\n", name);
    }
}

static int near(double a, double b)
{
    return fabs(a - b) < 1e-6;
}

/* Fills rates with base -> quote values (one per day from 2026-11-01) */
static void make_rates(HistoricalRate r[], const char *base, const char *quote,
                       const double values[], int n)
{
    for (int i = 0; i < n; i++) {
        char date[32];
        snprintf(date, sizeof date, "2026-11-%02d", i + 1);
        memcpy(r[i].date, date, sizeof r[i].date - 1);
        r[i].date[sizeof r[i].date - 1] = '\0';
        strcpy(r[i].base, base);
        strcpy(r[i].quote, quote);
        r[i].rate = values[i];
    }
}

int main(void)
{
    HistoricalRate r[10], loaded[10];
    ImportForecast f;
    char code[CODE_LEN];
    double now_cost, later_cost, rate;

    printf("Currency tests\n");

    /* Codes */
    check(is_currency_code("USD") && is_currency_code("jpy"), "3-letter codes accepted");
    check(!is_currency_code("US") && !is_currency_code("BAHT") &&
          !is_currency_code("U5D") && !is_currency_code(NULL), "bad codes rejected");
    check(normalize_code("eur", code) && strcmp(code, "EUR") == 0, "eur -> EUR");
    check(strcmp(currency_name("JPY"), "Japanese Yen") == 0, "currency name lookup");

    /* Averages, change, trend */
    const double up[] = {30.0, 31.0, 32.0, 33.0, 34.0, 35.0, 36.0, 37.0};
    make_rates(r, "USD", "THB", up, 8);
    check(near(calculate_average_rate(r, 8), 33.5), "average rate");
    check(near(calculate_percentage_change(30.0, 33.0), 10.0), "percentage change");
    check(strcmp(analyze_currency_trend(10.0), "Upward trend") == 0 &&
          strcmp(analyze_currency_trend(-2.0), "Downward trend") == 0 &&
          strcmp(analyze_currency_trend(0.2), "Relatively stable") == 0, "trend labels");

    /* Moving-average forecast: last 7 of 31..37 = 34 */
    check(near(forecast_next_rate(r, 8, 7), 34.0), "7-day moving average");
    check(forecast_next_rate(r, 3, 7) == 0.0, "period longer than data -> 0");

    /* Import cost */
    check(near(calculate_import_cost_impact(1000.0, 35.0, 36.0,
                                            &now_cost, &later_cost), 1000.0) &&
          near(now_cost, 35000.0) && near(later_cost, 36000.0), "import cost impact");

    /* Full analysis works for any pair, e.g. EUR -> JPY */
    const double eur_jpy[] = {160.0, 162.0, 161.0, 158.0, 157.0, 156.0, 155.0, 154.0};
    make_rates(r, "EUR", "JPY", eur_jpy, 8);
    check(analyze_import(r, 8, 500.0, &f) &&
          strcmp(f.foreign, "EUR") == 0 && strcmp(f.home, "JPY") == 0 &&
          near(f.latest_rate, 154.0) && near(f.low_rate, 154.0) &&
          near(f.high_rate, 162.0) && f.period == 7 &&
          near(f.current_cost, 77000.0) && f.impact > 0.0, "EUR -> JPY import analysis");
    check(!analyze_import(r, 1, 500.0, &f), "needs at least 2 rates");

    /* Save, then load the same pair back (data/rates_EUR_JPY.csv) */
    check(save_historical_rates(r, 8) &&
          load_historical_rates("EUR", "JPY", loaded, 10) == 8 &&
          near(loaded[7].rate, 154.0) && strcmp(loaded[0].date, "2026-11-01") == 0,
          "save and load rate file");

    /* Offline: get_exchange_rate falls back to the saved file, both ways
     * (only checked when there is no internet, as a live rate differs) */
    int source = get_exchange_rate("JPY", "EUR", &rate);
    check(source == 1 || (source == 2 && near(rate, 1.0 / 154.0)),
          "rate from saved file (inverted)");
    check(get_exchange_rate("GBP", "GBP", &rate) == 1 && near(rate, 1.0), "same currency = 1");

    printf("\n%d passed, %d failed\n", passed, failed);
    return failed == 0 ? 0 : 1;
}
