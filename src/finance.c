/*
testinggggggg
 * finance.c - Finance calculations and market events for MarketMind
 * Worksheet 4: Finance and Market Events
 *
 * The file has two halves:
 *   1. Calculation functions: take parameters, return a result, and
 *      never call printf() or read input.
 *   2. Menu functions: market_events_menu() and financial_summary(),
 *      plus their static helpers. Only these print or read input.
 */
#include <stdio.h>
#include <math.h>      /* ceil()  - link with -lm */
#include <limits.h>    /* INT_MAX */

#include "common.h"
#include "inventory.h" /* find_product() */
#include "finance.h"

/* Subtracted before ceil() so a division that should be exactly 100
 * but comes out as 100.00000000000009 still counts as 100 units. */
#define BREAK_EVEN_EPSILON 1e-9

/* 1 if the product count is usable, 0 if it is negative or too large */
static int count_ok(const Business *biz)
{
    return biz->product_count >= 0 && biz->product_count <= MAX_PRODUCTS;
}

/* =====================================================================
 * 1. CALCULATIONS (no printf, no input)
 * =================================================================== */

/* Money received: units sold x selling price */
double calc_revenue(const Product *p)
{
    if (p == NULL)
        return 0.0;
    return p->units_sold * p->selling_price;
}

/* Money spent on the units sold: units sold x cost price */
double calc_cost(const Product *p)
{
    if (p == NULL)
        return 0.0;
    return p->units_sold * p->cost_price;
}

/* Profit = revenue - cost */
double calc_profit(const Product *p)
{
    return calc_revenue(p) - calc_cost(p);
}

/* Margin % = profit / revenue x 100. No revenue means no margin. */
double calc_margin(double revenue, double profit)
{
    if (revenue <= 0.0)              /* avoid dividing by zero */
        return 0.0;
    return (profit / revenue) * 100.0;
}

/* Rounds money to 2 decimal places.
 * Adding 0.5 before the (int) cast turns "cut off the decimals" into
 * "round to the nearest cent":
 *   2.346 -> 234.6 + 0.5 = 235.1 -> 235 -> 2.35
 *   2.344 -> 234.4 + 0.5 = 234.9 -> 234 -> 2.34
 * Negative values are rounded the same way, away from zero.
 * Valid for |value| up to about 21 million (the range of an int / 100). */
double round2(double value)
{
    if (value < 0.0)
        return -(int)(-value * 100.0 + 0.5) / 100.0;
    return (int)(value * 100.0 + 0.5) / 100.0;
}

/* Raises every cost price by rate %, and every selling price too when
 * pass_to_price is 1. Returns the number of products changed. */
int apply_inflation(Business *biz, double rate, int pass_to_price)
{
    /* Check everything before changing anything.
     * Written as !(in range) so a NaN rate is rejected too. */
    if (biz == NULL || !(rate >= 0.0 && rate <= 100.0) || !count_ok(biz))
        return -1;

    double factor = 1.0 + rate / 100.0;          /* 10 % -> 1.10 */

    for (int i = 0; i < biz->product_count; i++) {
        Product *p = &biz->products[i];
        p->cost_price = round2(p->cost_price * factor);
        if (pass_to_price == 1)
            p->selling_price = round2(p->selling_price * factor);
    }
    return biz->product_count;                   /* 0 if there are none */
}

/* Removes a percentage of stock from one product, or from all products
 * when product_id is 0. Returns the total units lost. */
int apply_supply_disruption(Business *biz, int product_id, double percent_lost)
{
    /* Check everything before changing anything (tests 7 and 8) */
    if (biz == NULL || !(percent_lost >= 0.0 && percent_lost <= 100.0)
        || !count_ok(biz))
        return -1;

    int first = 0;                               /* default: all products */
    int last = biz->product_count - 1;

    if (product_id != 0) {
        int index = find_product(biz, product_id);
        if (index < 0)
            return -1;                           /* unknown ID */
        first = last = index;                    /* just that product */
    }

    int total_lost = 0;
    for (int i = first; i <= last; i++) {
        Product *p = &biz->products[i];
        if (p->stock <= 0)
            continue;                            /* nothing to lose */

        /* Multiply BEFORE dividing.
         * 100 * 29 / 100.0   = 29.0           -> 29
         * 100 * (29 / 100.0) = 28.999999...   -> 28 (wrong)
         * The (int) cast then rounds down to whole units. */
        int lost = (int)(p->stock * percent_lost / 100.0);

        p->stock -= lost;
        total_lost += lost;
    }
    return total_lost;
}

/* Units that must be sold so the profit per unit covers fixed_costs */
int break_even_units(const Product *p, double fixed_costs)
{
    if (p == NULL || !(fixed_costs >= 0.0))      /* also rejects NaN */
        return -1;

    /* Each unit sold earns this much toward the fixed costs */
    double unit_contribution = p->selling_price - p->cost_price;
    if (unit_contribution <= 0.0)
        return -1;                               /* loses money per sale */

    if (fixed_costs == 0.0)
        return 0;                                /* nothing to cover */

    /* ceil(): 14.3 units is not enough, so 15 are needed.
     * The epsilon stops 13.00 / 0.13 = 100.00000000000009 becoming 101. */
    double units = ceil(fixed_costs / unit_contribution - BREAK_EVEN_EPSILON);

    if (units > (double)INT_MAX)
        return -1;                               /* does not fit in an int */
    return (int)units;
}

/* What the stock cost the business: sum of cost price x stock */
double inventory_value(const Business *biz)
{
    if (biz == NULL || !count_ok(biz))
        return 0.0;

    double total = 0.0;
    for (int i = 0; i < biz->product_count; i++)
        total += biz->products[i].cost_price * biz->products[i].stock;
    return total;
}

/* =====================================================================
 * 2. MENUS (all input and output happens below this line)
 * =================================================================== */

/* Input wrappers around read_int() / read_double() from common.h.
 * The limits are wide on purpose: the menu code below checks the
 * ranges itself so it can print its own messages. */
static int ask_int(const char *prompt)
{
    return read_int(prompt, INT_MIN, INT_MAX);
}

static double ask_double(const char *prompt)
{
    return read_double(prompt, -1e12);
}

/* Prints a section title between two separator lines */
static void print_title(const char *title)
{
    printf("\n");
    print_line();
    printf("%s\n", title);
    print_line();
}

/* Cost, price and stock of every product, shown after an event */
static void print_product_table(const Business *biz)
{
    printf("%-4s %-20s %10s %10s %8s\n", "ID", "Product", "Cost", "Price", "Stock");
    for (int i = 0; i < biz->product_count; i++) {
        const Product *p = &biz->products[i];
        printf("%-4d %-20.20s %10.2f %10.2f %8d\n",
               p->id, p->name, p->cost_price, p->selling_price, p->stock);
    }
}

/* Option 1: inflation */
static void inflation_event(Business *biz)
{
    double rate = ask_double("Inflation rate (%): ");
    if (!(rate >= 0.0 && rate <= 100.0)) {        /* say so before asking more */
        printf("Inflation rate must be between 0 and 100.\n");
        return;
    }

    int pass = ask_int("Raise selling prices too? (1 = yes, 0 = no): ");
    while (pass != 0 && pass != 1) {
        printf("Please enter 1 or 0.\n");
        pass = ask_int("Raise selling prices too? (1 = yes, 0 = no): ");
    }

    int changed = apply_inflation(biz, rate, pass);
    if (changed < 0) {
        printf("Inflation rate must be between 0 and 100.\n");
        return;
    }
    if (changed == 0) {
        printf("There are no products to update yet.\n");
        return;
    }

    printf("\nInflation of %.2f%% applied to %d product(s). %s\n\n",
           rate, changed,
           pass == 1 ? "Cost and selling prices were raised."
                     : "Only cost prices were raised.");
    print_product_table(biz);
}

/* Option 2: supply disruption */
static void disruption_event(Business *biz)
{
    int id = ask_int("Product ID (0 = all): ");
    double percent = ask_double("Percentage of stock lost (%): ");

    int lost = apply_supply_disruption(biz, id, percent);
    if (lost < 0) {
        if (!(percent >= 0.0 && percent <= 100.0))
            printf("Percentage must be between 0 and 100.\n");
        else
            printf("Product not found.\n");
        return;
    }

    printf("\nSupply disruption: %d unit(s) lost.\n\n", lost);
    print_product_table(biz);
}

/* Option 3: break-even calculator */
static void break_even_tool(const Business *biz)
{
    int id = ask_int("Product ID: ");
    int index = find_product(biz, id);
    if (index < 0) {
        printf("Product not found.\n");
        return;
    }

    const Product *p = &biz->products[index];
    double fixed = ask_double("Fixed costs to cover (rent, salaries, ...): ");
    int units = break_even_units(p, fixed);

    if (units >= 0) {
        printf("\n%s earns %.2f per unit, so it must sell %d unit(s) "
               "to cover %.2f of fixed costs.\n",
               p->name, p->selling_price - p->cost_price, units, fixed);
        if (units <= p->stock)
            printf("Selling the current stock (%d) would be enough.\n", p->stock);
        else
            printf("That is %d more than the current stock (%d).\n",
                   units - p->stock, p->stock);
    } else if (p->selling_price <= p->cost_price) {
        printf("\nWarning: %s cannot break even. Its selling price (%.2f) "
               "is not above its cost price (%.2f).\n",
               p->name, p->selling_price, p->cost_price);
    } else {
        printf("Fixed costs must be 0 or more.\n");
    }
}

void market_events_menu(Business *biz)
{
    if (biz == NULL)
        return;

    int choice;
    do {
        print_title("MARKET EVENTS");
        printf("1. Apply inflation\n");
        printf("2. Supply disruption\n");
        printf("3. Break-even calculator\n");
        printf("0. Back to main menu\n");

        choice = ask_int("Choice: ");
        switch (choice) {
        case 1: inflation_event(biz);  break;
        case 2: disruption_event(biz); break;
        case 3: break_even_tool(biz);  break;
        case 0:                        break;
        default:
            printf("Invalid choice. Please enter 0 to 3.\n");
        }
    } while (choice != 0);
}

void financial_summary(const Business *biz)
{
    if (biz == NULL)
        return;

    print_title("FINANCIAL SUMMARY");

    double potential_profit = 0.0;               /* if all stock is sold */

    if (biz->product_count <= 0 || !count_ok(biz)) {
        printf("No products yet.\n");
    } else {
        printf("%-4s %-20s %12s %10s %12s\n",
               "ID", "Product", "Unit profit", "Margin %", "Stock value");

        for (int i = 0; i < biz->product_count; i++) {
            const Product *p = &biz->products[i];

            double unit_profit = p->selling_price - p->cost_price;
            /* Unit values give the same % as totals, and still work
             * when stock is 0 (no division by zero). */
            double margin = calc_margin(p->selling_price, unit_profit);
            double stock_value = p->cost_price * p->stock;

            potential_profit += unit_profit * p->stock;

            printf("%-4d %-20.20s %12.2f %10.2f %12.2f\n",
                   p->id, p->name, unit_profit, margin, stock_value);
        }
    }

    double inventory = inventory_value(biz);

    print_line();
    printf("%-26s %12.2f\n", "Capital:", biz->capital);
    printf("%-26s %12.2f\n", "Inventory value:", inventory);
    printf("%-26s %12.2f\n", "Total assets:", biz->capital + inventory);
    printf("%-26s %12.2f\n", "Profit if all stock sold:", potential_profit);
}
