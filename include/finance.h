/*
  finance.h - Finance calculations and market events (Worksheet 4)
  Module owner: Aung Thura Htun (69070503459)

  Two kinds of functions:
  1. Calculation functions: take values and return a result.
     They never read input or print anything.
  2. Menu functions: market_events_menu() and financial_summary().
     They read the user's input and print the results.
 */
#ifndef FINANCE_H
#define FINANCE_H

#include "common.h"

// Existing calculations (other modules use these, so the prototypes stay the same)

// units_sold x selling_price (0 if p is NULL)
double calc_revenue(const Product *p);

// units_sold x cost_price (0 if p is NULL)
double calc_cost(const Product *p);

// revenue - cost
double calc_profit(const Product *p);

// profit / revenue x 100, or 0 when revenue is 0
double calc_margin(double revenue, double profit);

// New calculations (Worksheet 4)

// Rounds money to 2 decimal places: 4.954 -> 4.95, 4.956 -> 4.96
double round2(double value);

/*
  Raises every cost price by rate %.
  If pass_to_price is 1, raises every selling price too.
  Returns the number of products changed, or -1 if biz is NULL or
  rate is below 0 or above 100 (nothing is changed then).
*/
int apply_inflation(Business *biz, double rate, int pass_to_price);

/*
  Removes (int)(stock x percent_lost / 100) units of stock.
  product_id 0 means every product.
  Returns the total units lost, or -1 if biz is NULL, percent_lost is
  below 0 or above 100, or the product ID is not found
  (nothing is changed then).
*/
int apply_supply_disruption(Business *biz, int product_id, double percent_lost);

/*
  Units that must be sold to cover fixed_costs:
  fixed_costs / (selling_price - cost_price), rounded UP.
  Returns -1 if p is NULL, selling_price <= cost_price, fixed_costs < 0
  or the answer is too big for an int.
*/
int break_even_units(const Product *p, double fixed_costs);

// Total of cost_price x stock for all products (0 if there are none or biz is NULL)
double inventory_value(const Business *biz);

// Menus (the only functions that print)

// 1. inflation  2. supply disruption  3. break-even calculator
void market_events_menu(Business *biz);

// Table of every product, then capital, inventory value and total assets
void financial_summary(const Business *biz);

#endif
