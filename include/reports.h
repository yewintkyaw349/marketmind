/*
 * reports.h - Data Management & Reporting
 * Module owner: Ye Wint Kyaw (69070503458)
 */
#ifndef REPORTS_H
#define REPORTS_H

#include "common.h"

#define SAVE_FILE   "data/business.csv"
#define REPORT_FILE "data/report.csv"

void reports_menu(Business *biz);
void business_summary(const Business *biz);

/* Writes the business and all products to path as CSV:
 *   MARKETMIND,1
 *   BUSINESS,name,owner,starting_capital,capital
 *   PRODUCT,id,name,cost,price,stock,units_sold
 * Returns the number of products saved, or -1 if the file can't be opened.
 * Prints nothing. */
int  save_business(const Business *biz, const char *path);

/* Reads a file written by save_business() into biz.
 * Returns the number of products loaded, or -1 if the file is missing or
 * is not a MarketMind file (biz is not changed then). Prints nothing. */
int  load_business(Business *biz, const char *path);

#endif
