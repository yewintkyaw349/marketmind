/*
 * simulation.h - Pricing simulation (demand and strategy comparison)
 * Module owner: Arisara Vanit-anunchai (69070503453)
 *
 * Answers "what happens if I change the price of this product?".
 * Demand reacts to the price through price elasticity:
 *
 *   new demand = base demand x (1 - elasticity x price change %)
 *
 * The simulation is a preview only. It never changes stock,
 * capital or sales. (Inflation and supply disruption events,
 * which do change data, live in finance.c.)
 */
#ifndef SIMULATION_H
#define SIMULATION_H

#include "common.h"
#include "inventory.h"
#include <sqlite3.h>
#include <stdint.h>
#include <stddef.h>

#define SIM_MAX_STRATEGIES 8
#define SIM_DEFAULT_ELASTICITY 1.5
#define SIM_HISTORY_DAYS 30

typedef struct {
    char label[32];
    int64_t price_minor_units;
    int demand;        /* customers who want to buy at this price */
    int units_sold;    /* min(demand, stock)                       */
    int shortage;      /* demand we could not serve                */
    int surplus;       /* stock left unsold                        */
    int64_t revenue_minor_units;
    int64_t cost_minor_units;
    int64_t profit_minor_units;
    double margin_percent;
} StrategyResult;

typedef struct {
    Product product;
    int base_demand;
    char demand_source[48];
    double elasticity;
    StrategyResult results[SIM_MAX_STRATEGIES];
    size_t count;
    size_t best_index;
} PricingSimulation;

/* Demand at new_price, given base_demand at base_price. -1 if invalid. */
int estimate_demand(
    int base_demand,
    int64_t base_price,
    int64_t new_price,
    double elasticity
);

/* Result of selling product p at one price. */
StrategyResult evaluate_strategy(
    const Product *p,
    const char *label,
    int64_t price,
    int base_demand,
    double elasticity
);

/*
 * Fill results with: current price, 10% and 20% discount,
 * 10% and 20% premium, and the custom price if it is > 0.
 * Returns how many results were written.
 */
size_t compare_strategies(
    const Product *p,
    int base_demand,
    double elasticity,
    int64_t custom_price,
    StrategyResult *results,
    size_t capacity
);

/* Index of the strategy with the highest profit. */
size_t best_strategy(const StrategyResult *results, size_t count);

/*
 * Load the product from the database and compare strategies.
 * If base_demand <= 0 it is estimated from the last 30 days of
 * sales, or from current stock when there are no sales yet.
 */
MMStatus simulation_pricing(
    sqlite3 *db,
    int owner_user_id,
    int business_id,
    int product_id,
    int base_demand,
    double elasticity,
    int64_t custom_price,
    PricingSimulation *simulation
);

#endif
