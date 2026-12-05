/*
 * common.h - shared constants and data structures for MarketMind
 * Maintained by: all members (changes agreed by the group)
 *
 * Every module includes this file so that business, product and
 * financial data use the same layout across the whole program.
 */
#ifndef COMMON_H
#define COMMON_H

#define MAX_NAME      50
#define MAX_PRODUCTS  50

typedef struct {
    int    id;
    char   name[MAX_NAME];
    double cost_price;     /* cost to buy or make one unit */
    double selling_price;  /* price charged to customers   */
    int    stock;          /* units currently in inventory */
    int    units_sold;     /* units sold so far (used by finance.c) */
} Product;

typedef struct {
    char    name[MAX_NAME];
    char    owner[MAX_NAME];
    double  starting_capital;
    double  capital;        /* capital remaining after spending */
    Product products[MAX_PRODUCTS];
    int     product_count;
    int     is_setup;       /* 1 once business setup is complete */
} Business;

/* Input helpers (implemented in business.c, used by every module) */
int    read_int(const char *prompt, int min, int max);
double read_double(const char *prompt, double min);
void   read_line(const char *prompt, char *buffer, int size);
void   print_line(void);

#endif
