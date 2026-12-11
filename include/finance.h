
#ifndef FINANCE_H
#define FINANCE_H

#include "common.h"
#include <sqlite3.h>
#include <stdint.h>
#include <stddef.h>

/*
 * Financial overview for one business.
 * Monetary values use the business currency's minor units.
 */
typedef struct {
    int64_t current_capital_minor_units;
    int64_t inventory_value_minor_units;
    int64_t potential_gross_profit_minor_units;
    int64_t total_assets_minor_units;
    int total_products;
    int64_t total_stock_units;
} FinancialSummary;

/*
 * Product-level financial calculations.
 */
typedef struct {
    int64_t revenue_minor_units;
    int64_t cost_minor_units;
    int64_t gross_profit_minor_units;
    double profit_margin_percent;
} ProductFinancials;


typedef struct {
    int id;
    int business_id;
    char event_type[32];
    char description[200];
    double rate_percent;
    int products_affected;
    int units_lost;
    char created_at[32];
} MarketEvent;

typedef struct {
    int id;
    int event_id;
    int product_id; /* 0 if the original product was deleted */
    char product_name[MAX_NAME_LENGTH];

    int64_t old_cost_minor_units;
    int64_t new_cost_minor_units;

    int64_t old_selling_minor_units;
    int64_t new_selling_minor_units;

    int old_stock;
    int new_stock;
} MarketEventItem;


MMStatus finance_calculate_product(
    int64_t cost_price_minor_units,
    int64_t selling_price_minor_units,
    int units,
    ProductFinancials *result
);

double finance_calc_margin(
    int64_t revenue_minor_units,
    int64_t profit_minor_units
);

MMStatus finance_apply_inflation(
    sqlite3 *db,
    int owner_user_id,
    int business_id,
    double rate_percent,
    int pass_to_price,
    int *changed_count
);

MMStatus finance_apply_supply_disruption(
    sqlite3 *db,
    int owner_user_id,
    int business_id,
    int product_id,
    double percent_lost,
    int *units_lost
);

MMStatus finance_break_even_units(
    int64_t selling_price_minor_units,
    int64_t cost_price_minor_units,
    int64_t fixed_costs_minor_units,
    int *units_required
);

MMStatus finance_inventory_value(
    sqlite3 *db,
    int owner_user_id,
    int business_id,
    int64_t *value_minor_units
);

MMStatus finance_get_summary(
    sqlite3 *db,
    int owner_user_id,
    int business_id,
    FinancialSummary *summary
);


MMStatus finance_get_event_history(
    sqlite3 *db,
    int owner_user_id,
    int business_id,
    MarketEvent *events,
    size_t capacity,
    size_t *count
);
MMStatus finance_get_event_items(
    sqlite3 *db,
    int owner_user_id,
    int business_id,
    int event_id,
    MarketEventItem *items,
    size_t capacity,
    size_t *count
);

#endif
