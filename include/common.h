
/*
 * common.h - Shared constants and data structures for MarketMind
 */

#ifndef COMMON_H
#define COMMON_H

#define MAX_NAME      50
#define MAX_PRODUCTS  100
#define LOW_STOCK     10
#define MAX_CURRENCY  8    /* e.g. "THB", "USD" (up to 7 characters) */

typedef struct {
    int id;
    char name[MAX_NAME];
    double cost_price;
    double selling_price;
    int stock;
    int units_sold;
} Product;

typedef struct {
    char name[MAX_NAME];
    char owner[MAX_NAME];
    char currency[MAX_CURRENCY];   /* chosen at setup */
    double starting_capital;
    double capital;
    Product products[MAX_PRODUCTS];
    int product_count;
    int is_setup;
} Business;

/* Shared input helpers */
int read_int(const char *prompt, int min, int max);
double read_double(const char *prompt, double min);
void read_line(const char *prompt, char *buffer, int size);
void print_line(void);

#endif
