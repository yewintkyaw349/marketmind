/*
 * finance.h - Finance calculations and market events for MarketMind
 * Module owner: Aung Thura Htun (69070503459)
 * Worksheet 4: Finance and Market Events
 *
 * Calculation functions take parameters and return a result. They never
 * print or read input. Only market_events_menu() and financial_summary()
 * do any input or output.
 */
#ifndef FINANCE_H
#define FINANCE_H

#include "common.h"

/* ---------------------------------------------------------------------
 * Existing calculations. simulation.c and reports.c call these, so the
 * prototypes must not change.
 * ------------------------------------------------------------------- */

/* units_sold x selling_price (0.0 if p is NULL) */
double calc_revenue(const Product *p);

/* units_sold x cost_price (0.0 if p is NULL) */
double calc_cost(const Product *p);

/* calc_revenue(p) - calc_cost(p) */
double calc_profit(const Product *p);

/* profit / revenue x 100, or 0.0 when revenue <= 0 */
double calc_margin(double revenue, double profit);

/* ---------------------------------------------------------------------
 * New calculations (Worksheet 4)
 * ------------------------------------------------------------------- */

/* value rounded to 2 decimal places */
double round2(double value);

/* Raises every cost_price by rate % (and selling_price too when
 * pass_to_price is 1), rounded with round2().
 * Returns the number of products changed, or -1 if biz is NULL or
 * rate is outside 0..100 (nothing is changed then). */
int apply_inflation(Business *biz, double rate, int pass_to_price);

/* Removes (int)(stock x percent_lost / 100) units from one product,
 * or from every product when product_id is 0.
 * Returns the total units lost, or -1 if percent_lost is outside 0..100
 * or the ID is not found (nothing is changed then). */
int apply_supply_disruption(Business *biz, int product_id, double percent_lost);

/* Units that must be sold to cover fixed_costs:
 * ceil(fixed_costs / (selling_price - cost_price)).
 * Returns -1 if selling_price <= cost_price, fixed_costs < 0 or p is NULL. */
int break_even_units(const Product *p, double fixed_costs);

/* Sum of cost_price x stock over all products (0.0 if there are none) */
double inventory_value(const Business *biz);

/* ---------------------------------------------------------------------
 * Menus: the only functions in this module that print or read input
 * ------------------------------------------------------------------- */

/* Inflation, supply disruption and break-even calculator */
void market_events_menu(Business *biz);

/* Per-product profit table plus capital, inventory value and total assets */
void financial_summary(const Business *biz);

#endif /* FINANCE_H */
