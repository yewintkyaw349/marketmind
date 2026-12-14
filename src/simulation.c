/*
 * simulation.c - Pricing simulation (demand and strategy comparison)
 * Module owner: Arisara Vanit-anunchai (69070503453)
 *
 * Rebuilt from the original prototype so it uses the real
 * Product structure and database. Money is kept in minor units
 * (for example satang), so there are no rounding errors.
 */

#include "simulation.h"
#include "sales.h"

#include <stdio.h>
#include <string.h>
#include <math.h>
#include <limits.h>

int estimate_demand(
    int base_demand,
    int64_t base_price,
    int64_t new_price,
    double elasticity
)
{
    if (base_demand < 0 || base_price <= 0 || new_price <= 0 ||
        elasticity < 0) {
        return -1;
    }

    double change = (double)(new_price - base_price) / (double)base_price;
    double value = base_demand * (1.0 - elasticity * change);

    if (value < 0) {
        value = 0;
    }

    if (value > INT_MAX) {
        value = INT_MAX;
    }

    return (int)(value + 0.5);
}

StrategyResult evaluate_strategy(
    const Product *p,
    const char *label,
    int64_t price,
    int base_demand,
    double elasticity
)
{
    StrategyResult r;
    memset(&r, 0, sizeof(r));

    snprintf(r.label, sizeof(r.label), "%s", label != NULL ? label : "");
    r.price_minor_units = price;

    if (p == NULL || price <= 0) {
        return r;
    }

    int demand = estimate_demand(base_demand, p->selling_price_minor_units,
                                 price, elasticity);

    if (demand < 0) {
        demand = 0;
    }

    r.demand = demand;
    r.units_sold = demand < p->stock_quantity ? demand : p->stock_quantity;
    r.shortage = demand - r.units_sold;
    r.surplus = p->stock_quantity - r.units_sold;

    r.revenue_minor_units = price * r.units_sold;
    r.cost_minor_units = p->cost_price_minor_units * r.units_sold;
    r.profit_minor_units = r.revenue_minor_units - r.cost_minor_units;

    r.margin_percent = r.revenue_minor_units > 0
        ? 100.0 * (double)r.profit_minor_units /
          (double)r.revenue_minor_units
        : 0.0;

    return r;
}

/* Price changed by a percentage, rounded to the nearest minor unit. */
static int64_t adjust_price(int64_t price, int percent)
{
    double value = (double)price * (100.0 + percent) / 100.0;
    int64_t rounded = (int64_t)llround(value);
    return rounded > 0 ? rounded : 1;
}

size_t compare_strategies(
    const Product *p,
    int base_demand,
    double elasticity,
    int64_t custom_price,
    StrategyResult *results,
    size_t capacity
)
{
    if (p == NULL || results == NULL) {
        return 0;
    }

    static const struct {
        const char *label;
        int percent;
    } plans[] = {
        { "Current price", 0 },
        { "Discount 10%", -10 },
        { "Discount 20%", -20 },
        { "Premium 10%", 10 },
        { "Premium 20%", 20 }
    };

    size_t count = 0;
    int64_t base = p->selling_price_minor_units;

    for (size_t i = 0; i < sizeof(plans) / sizeof(plans[0]) &&
                       count < capacity; i++) {
        results[count++] = evaluate_strategy(
            p, plans[i].label, adjust_price(base, plans[i].percent),
            base_demand, elasticity);
    }

    if (custom_price > 0 && count < capacity) {
        results[count++] = evaluate_strategy(
            p, "Your price", custom_price, base_demand, elasticity);
    }

    return count;
}

size_t best_strategy(const StrategyResult *results, size_t count)
{
    size_t best = 0;

    for (size_t i = 1; i < count; i++) {
        if (results[i].profit_minor_units >
            results[best].profit_minor_units) {
            best = i;
        }
    }

    return best;
}

MMStatus simulation_pricing(
    sqlite3 *db,
    int owner_user_id,
    int business_id,
    int product_id,
    int base_demand,
    double elasticity,
    int64_t custom_price,
    PricingSimulation *simulation
)
{
    if (db == NULL || simulation == NULL || custom_price < 0 ||
        elasticity < 0 || elasticity > 10 || !isfinite(elasticity)) {
        return MM_INVALID_INPUT;
    }

    memset(simulation, 0, sizeof(*simulation));

    MMStatus status = inventory_get_product(
        db, owner_user_id, business_id, product_id, &simulation->product);

    if (status != MM_SUCCESS) {
        return status;
    }

    if (base_demand > 0) {
        snprintf(simulation->demand_source,
                 sizeof(simulation->demand_source), "entered by you");
    } else {
        int sold = 0;

        status = sales_units_sold_recently(
            db, owner_user_id, business_id, product_id,
            SIM_HISTORY_DAYS, &sold);

        if (status != MM_SUCCESS) {
            return status;
        }

        if (sold > 0) {
            base_demand = sold;
            snprintf(simulation->demand_source,
                     sizeof(simulation->demand_source),
                     "sales in the last %d days", SIM_HISTORY_DAYS);
        } else {
            base_demand = simulation->product.stock_quantity;
            snprintf(simulation->demand_source,
                     sizeof(simulation->demand_source),
                     "current stock (no sales yet)");
        }
    }

    simulation->base_demand = base_demand;
    simulation->elasticity = elasticity;
    simulation->count = compare_strategies(
        &simulation->product, base_demand, elasticity, custom_price,
        simulation->results, SIM_MAX_STRATEGIES);
    simulation->best_index = best_strategy(
        simulation->results, simulation->count);

    return MM_SUCCESS;
}
