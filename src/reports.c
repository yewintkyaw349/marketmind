/*
 * reports.c - Data Management & Reporting
 * Module owner: Ye Wint Kyaw (69070503458)
 *
 * Business summary, CSV report export, and saving/loading all business
 * data to data/business.csv so the terminal program and the inventory
 * website share the same data.
 */
#ifndef _WIN32
#define _XOPEN_SOURCE 700   /* readlink() and mkdir() with -std=c99 */
#endif

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#ifdef _WIN32
#include <windows.h>        /* GetModuleFileNameA() */
#include <direct.h>         /* _mkdir() */
#else
#include <unistd.h>         /* readlink() */
#include <sys/stat.h>       /* mkdir() */
#endif

#include "reports.h"

#define LINE_SIZE  256
#define MAX_FIELDS 8

void business_summary(const Business *biz)
{
    int i, total_stock = 0;

    for (i = 0; i < biz->product_count; i++)
        total_stock += biz->products[i].stock;

    printf("\n================================================\n");
    printf("               BUSINESS SUMMARY\n");
    printf("================================================\n");
    printf("  Business         : %s\n", biz->name);
    printf("  Owner            : %s\n", biz->owner);
    printf("  Currency         : %s\n", biz->currency);
    printf("  Starting capital : %.2f %s\n", biz->starting_capital, biz->currency);
    printf("  Current capital  : %.2f %s\n", biz->capital, biz->currency);
    printf("  Products         : %d\n", biz->product_count);
    printf("  Units in stock   : %d\n", total_stock);
    printf("================================================\n");
}

int export_report_csv(const Business *biz, const char *path)
{
    int i, total_stock = 0;
    double total_value = 0.0, total_profit = 0.0;
    FILE *fp = fopen(path, "w");

    if (fp == NULL)
        return -1;

    fprintf(fp, "Business,%s\n", biz->name);
    fprintf(fp, "Owner,%s\n", biz->owner);
    fprintf(fp, "Currency,%s\n", biz->currency);
    fprintf(fp, "Capital,%.2f\n\n", biz->capital);
    fprintf(fp, "ID,Product,Cost,Price,Stock,Unit profit,Margin %%,Stock value\n");

    for (i = 0; i < biz->product_count; i++) {
        const Product *p = &biz->products[i];
        double unit_profit = p->selling_price - p->cost_price;
        double margin = (p->selling_price > 0) ? unit_profit / p->selling_price * 100.0 : 0.0;
        double value = p->cost_price * p->stock;

        fprintf(fp, "%d,%s,%.2f,%.2f,%d,%.2f,%.2f,%.2f\n",
                p->id, p->name, p->cost_price, p->selling_price, p->stock,
                unit_profit, margin, value);
        total_stock  += p->stock;
        total_value  += value;
        total_profit += unit_profit * p->stock;
    }

    fprintf(fp, "\nTotal stock,%d\n", total_stock);
    fprintf(fp, "Inventory value,%.2f\n", total_value);
    fprintf(fp, "Profit if all stock sold,%.2f\n", total_profit);
    fclose(fp);
    return biz->product_count;
}

int save_business(const Business *biz, const char *path)
{
    int i;
    FILE *fp = fopen(path, "w");

    if (fp == NULL)
        return -1;

    fprintf(fp, "MARKETMIND,1\n");
    fprintf(fp, "BUSINESS,%s,%s,%.2f,%.2f,%s\n",
            biz->name, biz->owner, biz->starting_capital, biz->capital,
            biz->currency);
    for (i = 0; i < biz->product_count; i++) {
        const Product *p = &biz->products[i];
        fprintf(fp, "PRODUCT,%d,%s,%.2f,%.2f,%d,%d\n",
                p->id, p->name, p->cost_price, p->selling_price,
                p->stock, p->units_sold);
    }
    fclose(fp);
    return biz->product_count;
}

/* Removes spaces and the newline from both ends of s (changes s) */
static char *trim(char *s)
{
    char *end;

    while (*s == ' ' || *s == '\t')
        s++;
    end = s + strlen(s);
    while (end > s && (end[-1] == '\n' || end[-1] == '\r' ||
                       end[-1] == ' '  || end[-1] == '\t'))
        *--end = '\0';
    return s;
}

/* Splits line at commas into fields[] (changes line).
 * Returns the number of fields found. */
static int split_csv(char *line, char *fields[], int max)
{
    int n = 0;
    char *start = line, *comma;

    while (n < max) {
        comma = strchr(start, ',');
        if (comma != NULL)
            *comma = '\0';
        fields[n++] = trim(start);
        if (comma == NULL)
            break;
        start = comma + 1;
    }
    return n;
}

/* Copies src into dest (size MAX_NAME), cutting it if it is too long */
static void copy_name(char dest[], const char *src)
{
    strncpy(dest, src, MAX_NAME - 1);
    dest[MAX_NAME - 1] = '\0';
}

int load_business(Business *biz, const char *path)
{
    char line[LINE_SIZE];
    char *f[MAX_FIELDS];
    int n;
    Business tmp;          /* fill a copy, so biz is untouched on error */
    FILE *fp = fopen(path, "r");

    if (fp == NULL)
        return -1;                          /* no saved data yet */

    /* 1. header line */
    if (fgets(line, sizeof line, fp) == NULL ||
        strncmp(line, "MARKETMIND", 10) != 0) {
        fclose(fp);
        return -1;                          /* not our file */
    }

    memset(&tmp, 0, sizeof tmp);

    /* 2. business and product lines */
    while (fgets(line, sizeof line, fp) != NULL) {
        n = split_csv(line, f, MAX_FIELDS);

        if (strcmp(f[0], "BUSINESS") == 0 && n >= 5) {
            copy_name(tmp.name, f[1]);
            copy_name(tmp.owner, f[2]);
            tmp.starting_capital = atof(f[3]);
            tmp.capital          = atof(f[4]);
            if (n >= 6 && strlen(f[5]) < MAX_CURRENCY)
                strcpy(tmp.currency, f[5]);  /* older files have none */
            tmp.is_setup = 1;
        }
        else if (strcmp(f[0], "PRODUCT") == 0 && n >= 6) {
            Product *p;
            if (tmp.product_count >= MAX_PRODUCTS)
                continue;                   /* list full: skip the rest */
            p = &tmp.products[tmp.product_count++];
            p->id            = atoi(f[1]);
            copy_name(p->name, f[2]);
            p->cost_price    = atof(f[3]);
            p->selling_price = atof(f[4]);
            p->stock         = atoi(f[5]);
            p->units_sold    = (n >= 7) ? atoi(f[6]) : 0;
        }
        else if (n == 4 && !tmp.is_setup) {
            /* older files had "name, owner,start,capital" with no tag */
            copy_name(tmp.name, f[0]);
            copy_name(tmp.owner, f[1]);
            tmp.starting_capital = atof(f[2]);
            tmp.capital          = atof(f[3]);
            tmp.is_setup = 1;
        }
    }
    fclose(fp);

    if (!tmp.is_setup)
        return -1;                          /* no business line found */

    *biz = tmp;
    return biz->product_count;
}

/* =====================================================================
 * FILE LOCATIONS
 * =================================================================== */

/* 1 if the file can be opened for reading */
static int file_exists(const char *path)
{
    FILE *fp = fopen(path, "r");
    if (fp == NULL)
        return 0;
    fclose(fp);
    return 1;
}

/* 1 if dir looks like the project folder (has data/ or public/ in it) */
static int is_project_dir(const char *dir)
{
    char path[MAX_PATH_LEN + 32];

    snprintf(path, sizeof path, "%s/%s", dir, SAVE_FILE);
    if (file_exists(path)) return 1;
    snprintf(path, sizeof path, "%s/data/.gitkeep", dir);
    if (file_exists(path)) return 1;
    snprintf(path, sizeof path, "%s/public/index.html", dir);
    return file_exists(path);
}

/* Cuts path at its last slash: "C:/a/b/x.exe" -> "C:/a/b".
 * Returns 0 if there is no slash left. */
static int strip_last(char *path)
{
    char *slash = strrchr(path, '/');
    char *back  = strrchr(path, '\\');

    if (back > slash) slash = back;
    if (slash == NULL) return 0;
    *slash = '\0';
    return 1;
}

const char *exe_dir(void)
{
    static char dir[MAX_PATH_LEN] = "";
    long n;

    if (dir[0] != '\0')
        return dir;                       /* already worked out */

#ifdef _WIN32
    n = (long)GetModuleFileNameA(NULL, dir, sizeof dir);
#else
    n = (long)readlink("/proc/self/exe", dir, sizeof dir - 1);
#endif
    if (n <= 0 || n >= (long)sizeof dir - 1) {
        strcpy(dir, ".");                 /* unknown: use current folder */
        return dir;
    }
    dir[n] = '\0';
    if (!strip_last(dir))                 /* remove the program name */
        strcpy(dir, ".");
    return dir;
}

const char *app_root(void)
{
    static char root[MAX_PATH_LEN] = "";
    char try_dir[MAX_PATH_LEN], path[MAX_PATH_LEN + 32];
    int up;

    if (root[0] != '\0')
        return root;

    /* 0. MARKETMIND_HOME, if set, wins (used by "make test" so the
     *    sample run never touches your real data) */
    if (getenv("MARKETMIND_HOME") != NULL &&
        strlen(getenv("MARKETMIND_HOME")) < sizeof root)
        strcpy(root, getenv("MARKETMIND_HOME"));

    /* 1. the .exe folder, then up to 2 folders above it
     *    (VS Code and IDEs often put the .exe in output/ or build/) */
    strcpy(try_dir, exe_dir());
    for (up = 0; up <= 2 && root[0] == '\0'; up++) {
        if (is_project_dir(try_dir)) {
            strcpy(root, try_dir);
            break;
        }
        if (!strip_last(try_dir))
            break;
    }

    /* 2. the folder the program was started in */
    if (root[0] == '\0' && is_project_dir("."))
        strcpy(root, ".");

    /* 3. nothing found: keep the data next to the .exe */
    if (root[0] == '\0')
        strcpy(root, exe_dir());

    /* make sure <root>/data exists (an error just means it already does) */
    snprintf(path, sizeof path, "%s/%s", root, DATA_DIR);
#ifdef _WIN32
    _mkdir(path);
#else
    mkdir(path, 0755);
#endif
    return root;
}

const char *data_file(void)
{
    static char path[MAX_PATH_LEN + 32] = "";

    if (path[0] == '\0')
        snprintf(path, sizeof path, "%s/%s", app_root(), SAVE_FILE);
    return path;
}

const char *report_file(void)
{
    static char path[MAX_PATH_LEN + 32] = "";

    if (path[0] == '\0')
        snprintf(path, sizeof path, "%s/%s", app_root(), REPORT_FILE);
    return path;
}

/* =====================================================================
 * SYNC
 * =================================================================== */

static Business last_synced;     /* what the file holds right now */
static int      have_synced = 0;

int sync_load(Business *biz)
{
    int n = load_business(biz, data_file());

    if (n >= 0) {
        last_synced = *biz;
        have_synced = 1;
    }
    return n;
}

int sync_save(const Business *biz)
{
    if (biz == NULL || !biz->is_setup)
        return 0;                          /* nothing to save yet */

    if (have_synced && memcmp(biz, &last_synced, sizeof *biz) == 0)
        return 0;                          /* no change since last save */

    if (save_business(biz, data_file()) < 0)
        return -1;

    last_synced = *biz;
    have_synced = 1;
    return 1;
}

void reports_menu(Business *biz)
{
    int choice, n;

    printf("\n-- Reports --\n");
    printf(" 1. Business summary\n 2. Save business data\n");
    printf(" 3. Reload data from file\n 4. Export report (CSV)\n 0. Back\n");
    choice = read_int("Choice: ", 0, 4);

    if (choice == 1) {
        business_summary(biz);
    }
    else if (choice == 2) {
        n = save_business(biz, data_file());
        if (n < 0)
            printf("  Could not write %s.\n", data_file());
        else
            printf("  Saved %d product(s) to %s.\n", n, data_file());
    }
    else if (choice == 3) {
        n = sync_load(biz);
        if (n < 0)
            printf("  No saved data found in %s.\n", data_file());
        else
            printf("  Loaded \"%s\" with %d product(s).\n", biz->name, n);
    }
    else if (choice == 4) {
        n = export_report_csv(biz, report_file());
        if (n < 0)
            printf("  Could not write %s.\n", report_file());
        else
            printf("  Report with %d product(s) written to %s\n", n, report_file());
    }
}
