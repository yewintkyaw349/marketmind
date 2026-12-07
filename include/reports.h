/*
 * reports.h - Data Management & Reporting
 * Module owner: Ye Wint Kyaw (69070503458)
 */
#ifndef REPORTS_H
#define REPORTS_H

#include "common.h"

#define DATA_DIR    "data"
#define SAVE_FILE   "data/business.csv"   /* relative to the project folder */
#define REPORT_FILE "data/report.csv"
#define MAX_PATH_LEN 1024

void reports_menu(Business *biz);
void business_summary(const Business *biz);

/* Writes a per-product report (cost, price, stock, unit profit, margin,
 * stock value) plus totals to path as CSV, for Excel / Google Sheets.
 * Returns the number of products written, or -1 if the file can't be opened. */
int  export_report_csv(const Business *biz, const char *path);

/* Full path of the report file: <project folder>/data/report.csv */
const char *report_file(void);

/* Writes the business and all products to path as CSV:
 *   MARKETMIND,1
 *   BUSINESS,name,owner,starting_capital,capital,currency
 *   PRODUCT,id,name,cost,price,stock,units_sold
 * Returns the number of products saved, or -1 if the file can't be opened.
 * Prints nothing. */
int  save_business(const Business *biz, const char *path);

/* Reads a file written by save_business() into biz.
 * Returns the number of products loaded, or -1 if the file is missing or
 * is not a MarketMind file (biz is not changed then). Prints nothing. */
int  load_business(Business *biz, const char *path);

/* ---------------------------------------------------------------------
 * File locations
 * The project folder is found from where the program file (.exe) is,
 * not from the folder it was started in, so double-clicking the .exe or
 * running it from VS Code still finds data/business.csv.
 * ------------------------------------------------------------------- */

/* Folder that holds the program file itself (no trailing slash) */
const char *exe_dir(void);

/* Project folder: the folder (next to or above the .exe) that has
 * data/ or public/ in it. Its data/ folder is created if missing.
 * The environment variable MARKETMIND_HOME overrides it. */
const char *app_root(void);

/* Full path of the save file: <project folder>/data/business.csv */
const char *data_file(void);

/* ---------------------------------------------------------------------
 * Sync: keep memory and data/business.csv the same
 * ------------------------------------------------------------------- */

/* Loads data_file() into biz. Returns the number of products, or -1 if
 * there is no saved business (biz is not changed then). */
int  sync_load(Business *biz);

/* Saves biz to data_file() if it changed since the last sync_load() or
 * sync_save() (and the business is set up).
 * Returns 1 if saved, 0 if nothing changed, -1 if the file can't be written. */
int  sync_save(const Business *biz);

#endif
