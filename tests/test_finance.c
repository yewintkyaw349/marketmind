/*
 * test_finance.c - runs the 13 Worksheet 4 test cases against finance.c
 *
 * This file has its own main(), so keep it in tests/ (not src/) and
 * build it by hand from the project root:
 *
 *   gcc -Wall -Wextra -std=c99 -Iinclude src/finance.c tests/test_finance.c -lm -o test_finance
 *   ./test_finance
 *
 * It uses the real common.h, so Business and Product are exactly the
 * structs the program uses. finance.c also needs a few functions from
 * other modules; small stand-ins for them are defined below so that
 * only finance.c has to be compiled. If the real prototypes in
 * common.h / inventory.h differ, change the stand-ins to match.
 */
#include <stdio.h>
#include <string.h>
#include <math.h>

#include "common.h"
#include "inventory.h"
#include "finance.h"

/* ---------------------------------------------------------------------
 * Stand-ins for functions that live in other modules
 * ------------------------------------------------------------------- */

/* Same behaviour as inventory.c: array index of the ID, or -1 */
int find_product(const Business *biz, int id)
{
    for (int i = 0; i < biz->product_count; i++)
        if (biz->products[i].id == id)
            return i;
    return -1;
}

/* The menus are not called by these tests, so input is never read */
int read_int(const char *prompt, int min, int max)
{
    (void)prompt;
    (void)max;
    return min;
}

double read_double(const char *prompt, double min)
{
    (void)prompt;
    return min;
}

void print_line(void)
{
}

/* ---------------------------------------------------------------------
 * Test helpers
 * ------------------------------------------------------------------- */

#define MONEY_TOL 0.005   /* money values match if within half a cent */

static int official_passed = 0, official_total = 0;
static int extra_passed = 0, extra_total = 0;

static void set_product(Product *p, int id, const char *name,
                        double cost, double price, int stock)
{
    memset(p, 0, sizeof *p);
    p->id = id;
    snprintf(p->name, sizeof p->name, "%s", name);
    p->cost_price = cost;
    p->selling_price = price;
    p->stock = stock;
}

/* The worksheet's starting data, rebuilt fresh for every test */
static void make_sample(Business *b)
{
    memset(b, 0, sizeof *b);
    b->capital = 5000.00;
    b->product_count = 2;
    set_product(&b->products[0], 1, "Coffee Beans", 4.50, 8.00, 120);
    set_product(&b->products[1], 2, "Milk Tea",     2.00, 4.50, 80);
}

static int money_eq(double a, double b)
{
    return fabs(a - b) < MONEY_TOL;
}

/* 1 if b still holds exactly the starting data */
static int unchanged(const Business *b)
{
    Business fresh;
    make_sample(&fresh);
    if (b->product_count != fresh.product_count || !money_eq(b->capital, fresh.capital))
        return 0;
    for (int i = 0; i < fresh.product_count; i++) {
        const Product *x = &b->products[i], *y = &fresh.products[i];
        if (x->id != y->id || x->stock != y->stock
            || !money_eq(x->cost_price, y->cost_price)
            || !money_eq(x->selling_price, y->selling_price))
            return 0;
    }
    return 1;
}

/* Text describing the current prices and stock, for the "actual" line */
static void describe(const Business *b, char *out, size_t size)
{
    snprintf(out, size, "costs %.2f %.2f, prices %.2f %.2f, stocks %d %d",
             b->products[0].cost_price, b->products[1].cost_price,
             b->products[0].selling_price, b->products[1].selling_price,
             b->products[0].stock, b->products[1].stock);
}

static void report(const char *no, int official, const char *call,
                   const char *expected, const char *actual, int ok)
{
    printf("%-4s %-40s %s\n", no, call, ok ? "PASS" : "FAIL");
    printf("     expected: %s\n", expected);
    printf("     actual:   %s\n\n", actual);

    if (official) {
        official_total++;
        official_passed += ok;
    } else {
        extra_total++;
        extra_passed += ok;
    }
}

/* ---------------------------------------------------------------------
 * The tests
 * ------------------------------------------------------------------- */

int main(void)
{
    Business b;
    char state[160], actual[220];
    int r, ok;

    printf("MarketMind - Worksheet 4 (finance) test run\n");
    printf("Start of every test: Coffee Beans (4.50, 8.00, 120), "
           "Milk Tea (2.00, 4.50, 80), capital 5000.00\n\n");
    printf("%-4s %-40s %s\n", "No.", "Call", "Result");
    printf("------------------------------------------------------------\n");

    /* 1 */
    make_sample(&b);
    r = apply_inflation(&b, 10, 0);
    ok = r == 2 && money_eq(b.products[0].cost_price, 4.95)
         && money_eq(b.products[1].cost_price, 2.20)
         && money_eq(b.products[0].selling_price, 8.00)
         && money_eq(b.products[1].selling_price, 4.50);
    describe(&b, state, sizeof state);
    snprintf(actual, sizeof actual, "return %d, %s", r, state);
    report("1", 1, "apply_inflation(biz, 10, 0)",
           "return 2, costs 4.95 2.20, prices unchanged (8.00 4.50)", actual, ok);

    /* 2 */
    make_sample(&b);
    r = apply_inflation(&b, 10, 1);
    ok = r == 2 && money_eq(b.products[0].cost_price, 4.95)
         && money_eq(b.products[1].cost_price, 2.20)
         && money_eq(b.products[0].selling_price, 8.80)
         && money_eq(b.products[1].selling_price, 4.95);
    describe(&b, state, sizeof state);
    snprintf(actual, sizeof actual, "return %d, %s", r, state);
    report("2", 1, "apply_inflation(biz, 10, 1)",
           "return 2, costs 4.95 2.20, prices 8.80 4.95", actual, ok);

    /* 3 */
    make_sample(&b);
    r = apply_inflation(&b, -5, 0);
    ok = r == -1 && unchanged(&b);
    snprintf(actual, sizeof actual, "return %d, %s", r,
             unchanged(&b) ? "nothing changed" : "DATA CHANGED");
    report("3", 1, "apply_inflation(biz, -5, 0)",
           "return -1, nothing changed", actual, ok);

    /* 4 */
    make_sample(&b);
    r = apply_supply_disruption(&b, 1, 25);
    ok = r == 30 && b.products[0].stock == 90 && b.products[1].stock == 80;
    snprintf(actual, sizeof actual, "return %d, Coffee stock %d",
             r, b.products[0].stock);
    report("4", 1, "apply_supply_disruption(biz, 1, 25)",
           "return 30, Coffee stock 90", actual, ok);

    /* 5 */
    make_sample(&b);
    r = apply_supply_disruption(&b, 2, 33);
    ok = r == 26 && b.products[1].stock == 54 && b.products[0].stock == 120;
    snprintf(actual, sizeof actual, "return %d, Milk Tea stock %d",
             r, b.products[1].stock);
    report("5", 1, "apply_supply_disruption(biz, 2, 33)",
           "return 26, Milk Tea stock 54", actual, ok);

    /* 6 */
    make_sample(&b);
    r = apply_supply_disruption(&b, 0, 50);
    ok = r == 100 && b.products[0].stock == 60 && b.products[1].stock == 40;
    snprintf(actual, sizeof actual, "return %d, stocks %d and %d",
             r, b.products[0].stock, b.products[1].stock);
    report("6", 1, "apply_supply_disruption(biz, 0, 50)",
           "return 100, stocks 60 and 40", actual, ok);

    /* 7 */
    make_sample(&b);
    r = apply_supply_disruption(&b, 99, 10);
    ok = r == -1 && unchanged(&b);
    snprintf(actual, sizeof actual, "return %d, %s", r,
             unchanged(&b) ? "nothing changed" : "DATA CHANGED");
    report("7", 1, "apply_supply_disruption(biz, 99, 10)",
           "return -1, nothing changed", actual, ok);

    /* 8 */
    make_sample(&b);
    r = apply_supply_disruption(&b, 1, 150);
    ok = r == -1 && unchanged(&b);
    snprintf(actual, sizeof actual, "return %d, %s", r,
             unchanged(&b) ? "nothing changed" : "DATA CHANGED");
    report("8", 1, "apply_supply_disruption(biz, 1, 150)",
           "return -1, nothing changed", actual, ok);

    /* 9 */
    make_sample(&b);
    r = break_even_units(&b.products[0], 700);
    snprintf(actual, sizeof actual, "return %d", r);
    report("9", 1, "break_even_units(coffee, 700)", "return 200", actual, r == 200);

    /* 10 */
    r = break_even_units(&b.products[0], 50);
    snprintf(actual, sizeof actual, "return %d", r);
    report("10", 1, "break_even_units(coffee, 50)",
           "return 15 (50 / 3.5 = 14.3, rounded up)", actual, r == 15);

    /* 11 */
    {
        Product flat;
        set_product(&flat, 3, "Zero Margin", 2.00, 2.00, 10);
        r = break_even_units(&flat, 50);
        snprintf(actual, sizeof actual, "return %d", r);
        report("11", 1, "break_even_units(price 2.00, cost 2.00)",
               "return -1", actual, r == -1);
    }

    /* 12 */
    {
        double v = inventory_value(&b);
        snprintf(actual, sizeof actual, "return %.2f", v);
        report("12", 1, "inventory_value(biz)",
               "return 700.00 (540.00 + 160.00)", actual, money_eq(v, 700.00));
    }

    /* 13 */
    {
        double m = calc_margin(960.00, 420.00);
        snprintf(actual, sizeof actual, "return %.2f", m);
        report("13", 1, "calc_margin(960.00, 420.00)",
               "return 43.75", actual, money_eq(m, 43.75));
    }

    /* Extra checks (not in the worksheet): the edge cases behind the
     * design decisions in finance.c */
    printf("Extra checks\n");
    printf("------------------------------------------------------------\n");

    /* E1: multiply before dividing */
    {
        Business one;
        memset(&one, 0, sizeof one);
        one.product_count = 1;
        set_product(&one.products[0], 1, "Test", 1.00, 2.00, 100);
        r = apply_supply_disruption(&one, 1, 29);
        snprintf(actual, sizeof actual, "return %d", r);
        report("E1", 0, "disruption: 100 units, 29% lost",
               "return 29 (not 28)", actual, r == 29);
    }

    /* E2: epsilon before ceil() */
    {
        Product p;
        set_product(&p, 1, "Test", 1.00, 1.13, 0);
        r = break_even_units(&p, 13.00);
        snprintf(actual, sizeof actual, "return %d", r);
        report("E2", 0, "break-even: 1.13 vs 1.00, fixed 13",
               "return 100 (not 101)", actual, r == 100);
    }

    /* E3: no fixed costs */
    make_sample(&b);
    r = break_even_units(&b.products[0], 0);
    snprintf(actual, sizeof actual, "return %d", r);
    report("E3", 0, "break_even_units(coffee, 0)", "return 0", actual, r == 0);

    /* E4: no revenue, no division by zero */
    {
        double m = calc_margin(0.0, 50.0);
        snprintf(actual, sizeof actual, "return %.2f", m);
        report("E4", 0, "calc_margin(0.00, 50.00)", "return 0.00", actual,
               money_eq(m, 0.0));
    }

    printf("Official worksheet tests: %d / %d passed\n", official_passed, official_total);
    printf("Extra checks:             %d / %d passed\n", extra_passed, extra_total);

    return (official_passed == official_total && extra_passed == extra_total) ? 0 : 1;
}
