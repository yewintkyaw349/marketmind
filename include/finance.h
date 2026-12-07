/*
Finance calculations and market events (Worksheet 4)
 Two functions:
  1. Calculation functions: take values, return a result.
 We r not gonna read or print anything.
  2. Menu functions: market_events_menu() and financial_summary().
 We need user's input and print the summary.
 */
#ifndef FINANCE_H
#define FINANCE_H

#include "common.h"

// Old calculations (other members are using these data so we can't change anything)

// units_sold x selling_price
double calc_revenue(const Product *p);

// units_sold x cost_price
double calc_cost(const Product *p);

// revenue - cost
double calc_profit(const Product *p);

// profit / revenue x 100, this is gonna be 0 when revenue is 0
double calc_margin(double revenue, double profit);

//  New calculations (the start of worksheet 4)

// Rounds money to 2 decimal places : ( 4.954 -> 4.95 ) 
double round2(double value);

/* 
  we'll have to raise every cost price by rate %.
  If pass_to_price is 1, raises every selling price too.
  ( pass_to_price 1 --> we'r gonna also raise every selling price )
  ( rate is bellow 0 or above 100 --> pass_to_price -1 , nothing's gonna change)
  return the number of products changed. 
 */
int apply_inflation(Business *biz, double rate, int pass_to_price);

/*
  Removes (int)(stock x percent_lost / 100) units of stock.
  product_id 0 means every product.
  Returns the total units lost,
  or -1 if percent_lost is below 0 or above 100,
  or if the product ID is not found (nothing is changed). 
*/
int apply_supply_disruption(Business *biz, int product_id, double percent_lost);

/* 
  Units that must be sold to cover fixed_costs:
  fixed_costs / (selling_price - cost_price), rounded UP.
  Returns -1 if selling_price <= cost_price or fixed_costs < 0. 
*/
int break_even_units(const Product *p, double fixed_costs);

// Total of cost_price x stock for all products (there are none --> 0) 
double inventory_value(const Business *biz);

// Menus (the only functions that print)

// 1. inflation  2. supply disruption  3. break-even calculator
void market_events_menu(Business *biz);

// Table of every product, then capital, inventory value and total assets
void financial_summary(const Business *biz);

#endif