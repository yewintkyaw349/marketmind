/*
 * simulation.c - Economic Simulation & Decision Analysis (Member 2)
 * Module owner: Arisara Vanit-anunchai (69070503453)
 *
 * Status: supply/demand, expected sales, shortage and surplus work.
 * Strategy comparison logic is designed but not yet implemented.
 */
#include <stdio.h>
#include "simulation.h"

SimResult simulate_product(const Product *p, int demand)
{
    SimResult r;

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

void compare_strategies(const Business *biz)
{
    /* TODO (week 3): compare two pricing strategies using
       estimated profit from finance.c and recommend the better one */
    (void)biz;
    printf("  [Strategy comparison: logic designed, coding next week]\n");
}
