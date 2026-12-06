/*
 * reports.c - Data Management & Reporting
 * Module owner: Ye Wint Kyaw (69070503458)
 *
 * Status: business summary layout is in initial development.
 * Save/load are at the design stage (function interfaces agreed).
 */
#include <stdio.h>
#include "reports.h"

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
    FILE *fp = fopen(path, "w");
    if (fp == NULL) { printf("Cannot open file\n"); return -1; }
    printf("File is created.\n");
    fprintf(fp, "MARKETMIND,1\n");
    fprintf(fp, "%s, %s,%.2f,%.2f\n", biz->name, biz->owner, biz->starting_capital, biz->capital);
    for (int i = 0; i < biz->product_count; i++){
        fprintf(fp, "PRODUCT,%d,%s,%.2f,%.2f,%d\n", biz->products[i].id, biz->products[i].name, biz->products[i].cost_price, biz->products[i].selling_price, biz->products[i].stock);
    }
    fclose(fp);
    printf("Data is added.\n");
    return biz->product_count;
}

int load_business(Business *biz, const char *path)
{
    /* TODO (week 3): read business data back from file */
    (void)biz; (void)path;
    printf("  [Load is at the design stage]\n");
    return 0;
}

void reports_menu(const Business *biz)
{
    int choice;

    printf("\n-- Reports --\n");
    printf(" 1. Business summary\n 2. Save business data\n 0. Back\n");
    choice = read_int("Choice: ", 0, 2);

    if (choice == 1)
        business_summary(biz);
    else if (choice == 2)
        save_business(biz, SAVE_FILE);
}
