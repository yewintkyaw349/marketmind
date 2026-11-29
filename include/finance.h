/*
 * finance.h - Financial Management & Market Events (Member 4)
 * Module owner: Aung Thura Htun (69070503459)
 */
#ifndef FINANCE_H
#define FINANCE_H

#include "common.h"

double calc_revenue(const Product *p, int units_sold);
double calc_cost(const Product *p, int units_sold);
double calc_profit(double revenue, double expenses);
double calc_margin(double revenue, double profit);
void   financial_summary(const Business *biz);
void   market_events_menu(Business *biz);
void   apply_inflation(Business *biz, double rate);

#endif
