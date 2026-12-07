/*
 * simulation.c - Economic Simulation & Decision Analysis
 * Module owner: Arisara Vanit-anunchai (69070503453)
 *
 * 1. Supply & demand simulation: expected sales, shortage, surplus.
 * 2. Strategy comparison: current, discount and premium prices,
 *    using price elasticity to estimate demand at each price.
 */
#include <stdio.h>
#include "simulation.h"
#include "inventory.h"   /* find_product() */
#include "finance.h"     /* calc_revenue(), calc_cost(), calc_profit() */

#define DEFAULT_ELASTICITY 1.5
#define NUM_STRATEGIES     3

static const char *STRATEGY_NAMES[NUM_STRATEGIES] = {"Current", "Discount", "Premium"};

/* =====================================================================
 * 1. SUPPLY & DEMAND
 * =================================================================== */

SimResult simulate_product(const Product *p, int demand)
{
    SimResult r = {0, 0, 0, 0, 0, 0};

    if (p == NULL || demand < 0)
        return r;

    r.product_id = p->id;
    r.demand = demand;
    r.supply = p->stock;
    r.expected_sales = (demand < p->stock) ? demand : p->stock;
    r.shortage = (demand > p->stock) ? demand - p->stock : 0;
    r.surplus  = (p->stock > demand) ? p->stock - demand : 0;
    return r;
}

void run_simulation(const Business *biz)
{
    int i;

    if (biz->product_count == 0) {
        printf("  Add products before running a simulation.\n");
        return;
    }

    printf("\n-- Supply & Demand Simulation --\n");
    for (i = 0; i < biz->product_count; i++) {
        const Product *p = &biz->products[i];
        char prompt[96];
        int demand;
        SimResult r;

        snprintf(prompt, sizeof prompt, "Expected demand for %s: ", p->name);
        demand = read_int(prompt, 0, 100000);
        r = simulate_product(p, demand);

        printf("  Supply %d | Demand %d | Expected sales %d",
               r.supply, r.demand, r.expected_sales);
        if (r.shortage > 0)
            printf(" | SHORTAGE of %d\n", r.shortage);
        else if (r.surplus > 0)
            printf(" | SURPLUS of %d\n", r.surplus);
        else
            printf(" | Balanced\n");
    }
}

/* =====================================================================
 * 2. STRATEGY COMPARISON
 * =================================================================== */

int estimate_demand(int base_demand, double base_price,
                    double new_price, double elasticity)
{
    double v;

    if (base_demand < 0 || base_price <= 0 || new_price <= 0 || elasticity < 0)
        return -1;
    v = base_demand * (1.0 - elasticity * (new_price - base_price) / base_price);
    if (v < 0) v = 0;
    return (int)(v + 0.5);
}

StrategyResult evaluate_strategy(const Product *p, double price,
                                 int base_demand, double elasticity)
{
    StrategyResult r = {0, 0, 0, 0, 0, 0};   /* all fields start at 0 */
    Product copy;
    r.price = price;

    if (p == NULL)
        return r;

    /* 1. demand at the new price (base price = the product's current price) */
    r.demand = estimate_demand(base_demand, p->selling_price, price, elasticity);
    if (r.demand < 0) {                /* invalid input: return zeros */
        r.demand = 0;
        return r;
    }

    /* 2. work on a copy so the real product is never changed */
    copy = *p;
    copy.selling_price = price;

    /* 3. sell min(demand, stock) */
    r.units_sold = simulate_product(&copy, r.demand).expected_sales;
    copy.units_sold = r.units_sold;

    /* 4. money figures, using the finance module */
    r.revenue = calc_revenue(&copy);
    r.cost    = calc_cost(&copy);
    r.profit  = calc_profit(&copy);

    return r;
}

int best_strategy(const StrategyResult results[], int n)
{
    int i, best = 0;                   /* start with the first strategy */

    if (n <= 0)
        return -1;                     /* nothing to compare */

    for (i = 1; i < n; i++) {
        /* replace only if clearly better, so ties keep the lower index */
        if (results[i].profit > results[best].profit + 0.005)
            best = i;
    }
    return best;
}

/* prints the comparison table */
static void print_table(const StrategyResult r[], int n)
{
    int i;

    printf("\n%-9s %7s %7s %5s %9s %10s %9s\n",
           "Strategy", "Price", "Demand", "Sold", "Shortage", "Revenue", "Profit");
    for (i = 0; i < n; i++)
        printf("%-9s %7.2f %7d %5d %9d %10.2f %9.2f\n",
               STRATEGY_NAMES[i], r[i].price, r[i].demand, r[i].units_sold,
               r[i].demand - r[i].units_sold,        /* unmet demand */
               r[i].revenue, r[i].profit);
}

void compare_strategies(const Business *biz)
{
    int index, base_demand, b;
    double disc, prem, base;
    const Product *p;
    StrategyResult res[NUM_STRATEGIES];

    if (biz->product_count == 0) {
        printf("  Add products before comparing strategies.\n");
        return;
    }

    /* 1. read and validate the inputs */
    index = find_product(biz, read_int("Product ID: ", 1, 1000000));
    if (index < 0) {
        printf("  Product not found.\n");
        return;
    }
    p = &biz->products[index];

    base_demand = read_int("Expected demand at current price (units): ", 0, 1000000);
    disc = read_double("Discount percent (0-99): ", 0.0);
    if (disc >= 100) {
        printf("  Discount must be below 100.\n");
        return;
    }
    prem = read_double("Premium percent (>= 0): ", 0.0);

    /* 2. evaluate the three strategies */
    base = p->selling_price;
    res[0] = evaluate_strategy(p, base,                      base_demand, DEFAULT_ELASTICITY);
    res[1] = evaluate_strategy(p, base * (1.0 - disc / 100), base_demand, DEFAULT_ELASTICITY);
    res[2] = evaluate_strategy(p, base * (1.0 + prem / 100), base_demand, DEFAULT_ELASTICITY);

    /* 3. print the table and the recommendation */
    printf("\nProduct: %s  (cost %.2f, stock %d)\n", p->name, p->cost_price, p->stock);
    print_table(res, NUM_STRATEGIES);

    b = best_strategy(res, NUM_STRATEGIES);
    if (b >= 0)
        printf("\nRecommendation: %s price (profit %.2f)\n", STRATEGY_NAMES[b], res[b].profit);
}
