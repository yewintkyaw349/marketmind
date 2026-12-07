/*
 * reports.c - Data Management & Reporting
 * Module owner: Ye Wint Kyaw (69070503458)
 *
 * Business summary, and saving/loading all business data to a CSV file
 * so the terminal program and the inventory website share the same data.
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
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
    printf("  Starting capital : %.2f\n", biz->starting_capital);
    printf("  Current capital  : %.2f\n", biz->capital);
    printf("  Products         : %d\n", biz->product_count);
    printf("  Units in stock   : %d\n", total_stock);
    printf("================================================\n");
}

int save_business(const Business *biz, const char *path)
{
    int i;
    FILE *fp = fopen(path, "w");

    if (fp == NULL)
        return -1;

    fprintf(fp, "MARKETMIND,1\n");
    fprintf(fp, "BUSINESS,%s,%s,%.2f,%.2f\n",
            biz->name, biz->owner, biz->starting_capital, biz->capital);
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

void reports_menu(Business *biz)
{
    int choice, n;

    printf("\n-- Reports --\n");
    printf(" 1. Business summary\n 2. Save business data\n");
    printf(" 3. Reload data from file\n 0. Back\n");
    choice = read_int("Choice: ", 0, 3);

    if (choice == 1) {
        business_summary(biz);
    }
    else if (choice == 2) {
        n = save_business(biz, SAVE_FILE);
        if (n < 0)
            printf("  Could not write %s. Run MarketMind from the project folder.\n", SAVE_FILE);
        else
            printf("  Saved %d product(s) to %s.\n", n, SAVE_FILE);
    }
    else if (choice == 3) {
        n = load_business(biz, SAVE_FILE);
        if (n < 0)
            printf("  No saved data found in %s.\n", SAVE_FILE);
        else
            printf("  Loaded \"%s\" with %d product(s).\n", biz->name, n);
    }
}
