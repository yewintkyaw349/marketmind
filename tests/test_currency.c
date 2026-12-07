
#include <stdio.h>
#include "currency.h"

int main(void)
{
    HistoricalRate rates[100];

    int count = get_historical_rates(
        "USD",
        "THB",
        "2026-11-01",
        "2026-12-07",
        rates,
        100
    );

    if (count <= 0) {
        printf("Could not retrieve historical rates.\n");
        return 1;
    }

    double average = calculate_average_rate(rates, count);

    double change = calculate_percentage_change(
        rates[0].rate,
        rates[count - 1].rate
    );
    double forecast = forecast_next_rate(rates, count, 7);
    printf("\n===== EXCHANGE RATE ANALYSIS =====\n");

    printf("Currency pair: %s/%s\n",
           rates[0].base, rates[0].quote);

    printf("Historical records: %d\n", count);

    printf("First rate: %.4f\n", rates[0].rate);

    printf("Latest rate: %.4f\n", rates[count - 1].rate);

    printf("Average rate: %.4f\n", average);

    printf("Percentage change: %.2f%%\n", change);
    printf("Forecast for next rate (7-period average): %.4f\n", forecast);

    if (save_historical_rates(rates, count)) {
        printf("Historical data saved successfully.\n");
    }

    return 0;
}
