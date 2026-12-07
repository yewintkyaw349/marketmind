/*
 * simulation.h - Economic Simulation & Decision Analysis
 * Module owner: Arisara Vanit-anunchai (69070503453)
 */
#ifndef SIMULATION_H
#define SIMULATION_H

#include "common.h"

typedef struct {
    int product_id;
    int demand;
    int supply;
    int expected_sales;
    int shortage;   /* demand not met       */
    int surplus;    /* stock left unsold    */
} SimResult;

/* One pricing strategy and what it would earn */
typedef struct {
    double price;
    int    demand;      /* estimated demand at this price */
    int    units_sold;  /* min(demand, stock)             */
    double revenue;
    double cost;
    double profit;
} StrategyResult;

SimResult simulate_product(const Product *p, int demand);
void      run_simulation(const Business *biz);

/* Demand at new_price, using price elasticity (rounded, never below 0).
 * Returns -1 for invalid input. */
int estimate_demand(int base_demand, double base_price,
                    double new_price, double elasticity);

/* Revenue, cost and profit if p were sold at price (p is not changed) */
StrategyResult evaluate_strategy(const Product *p, double price,
                                 int base_demand, double elasticity);

/* Index of the most profitable strategy (ties keep the lower index),
 * or -1 if n <= 0 */
int  best_strategy(const StrategyResult results[], int n);

void compare_strategies(const Business *biz);

#endif
