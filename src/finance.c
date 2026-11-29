/*
 * finance.c - Financial Management & Market Events (Member 4)
 * Module owner: Aung Thura Htun (69070503459)
 *
 * Status: revenue, expense, profit and margin calculations work.
 * Inflation is in initial development; supply disruption is planned.
 */
#include <stdio.h>
#include "finance.h"

double calc_revenue(const Product *p, int units_sold)
{
    return p->selling_price * units_sold;
}

double calc_cost(const Product *p, int units_sold)
{
    return p->cost_price * units_sold;
}

double calc_profit(double revenue, double expenses)
{
    return revenue - expenses;
}

double calc_margin(double revenue, double profit)
{
    if (revenue <= 0.0)
        return 0.0;
    return profit / revenue * 100.0;
}

void financial_summary(const Business *biz)
{
    double revenue = 0.0, expenses = 0.0, profit;
    int i;

    if (biz->product_count == 0) {
        printf("  No products to calculate.\n");
        return;
    }

    /* Week 2 assumption: every unit in stock is sold */
    for (i = 0; i < biz->product_count; i++) {
        const Product *p = &biz->products[i];
        revenue  += calc_revenue(p, p->stock);
        expenses += calc_cost(p, p->stock);
    }
    profit = calc_profit(revenue, expenses);

    printf("\n-- Financial Summary (if all stock is sold) --\n");
    printf("  Total revenue  : %10.2f\n", revenue);
    printf("  Total expenses : %10.2f\n", expenses);
    printf("  Profit         : %10.2f\n", profit);
    printf("  Profit margin  : %9.1f%%\n", calc_margin(revenue, profit));
}

void apply_inflation(Business *biz, double rate)
{
    int i;
    for (i = 0; i < biz->product_count; i++)
        biz->products[i].cost_price *= (1.0 + rate / 100.0);
    printf("  Inflation of %.1f%% applied to %d product cost(s).\n",
           rate, biz->product_count);
}

void market_events_menu(Business *biz)
{
    int choice;

    printf("\n-- Market Events --\n");
    printf(" 1. Inflation\n 2. Supply disruption\n 0. Back\n");
    choice = read_int("Choice: ", 0, 2);

    if (choice == 1)
        apply_inflation(biz, read_double("Inflation rate (%): ", 0.0));
    else if (choice == 2)
        printf("  [Supply disruption is planned for next week]\n");
}
