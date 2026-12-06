/*
 * reports.h - Data Management & Reporting
 * Module owner: Ye Wint Kyaw (69070503458)
 */
#ifndef REPORTS_H
#define REPORTS_H

#include "common.h"

#define SAVE_FILE "data/business.csv"
#define REPORT_FILE "data/report.csv"

void reports_menu(const Business *biz);
void business_summary(const Business *biz);
int  save_business(const Business *biz, const char *path);
int  load_business(Business *biz, const char *path);

#endif
