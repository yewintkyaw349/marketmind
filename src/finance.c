
#include "finance.h"
#include <math.h>
#include <stdio.h>

#include <limits.h>
#include <stdint.h>

/*
 * Calculate revenue, cost, gross profit, and margin.
 * Amounts are expressed in the business currency's minor units.
 */
MMStatus finance_calculate_product(
    int64_t cost_price_minor_units,
    int64_t selling_price_minor_units,
    int units,
    ProductFinancials *result
) {
    if (result == NULL ||
        cost_price_minor_units < 0 ||
        selling_price_minor_units <= 0 ||
        units < 0) {
        return MM_INVALID_INPUT;
    }

    if (units > 0 &&
        (selling_price_minor_units > INT64_MAX / units ||
         cost_price_minor_units > INT64_MAX / units)) {
        return MM_INVALID_INPUT;
    }

    result->revenue_minor_units =
        selling_price_minor_units * units;

    result->cost_minor_units =
        cost_price_minor_units * units;

    result->gross_profit_minor_units =
        result->revenue_minor_units - result->cost_minor_units;

    result->profit_margin_percent = finance_calc_margin(
        result->revenue_minor_units,
        result->gross_profit_minor_units
    );

    return MM_SUCCESS;
}

double finance_calc_margin(
    int64_t revenue_minor_units,
    int64_t profit_minor_units
) {
    if (revenue_minor_units <= 0) {
        return 0.0;
    }

    return ((double)profit_minor_units /
            (double)revenue_minor_units) * 100.0;
}

MMStatus finance_break_even_units(
    int64_t selling_price_minor_units,
    int64_t cost_price_minor_units,
    int64_t fixed_costs_minor_units,
    int *units_required
) {
    if (units_required == NULL ||
        selling_price_minor_units <= 0 ||
        cost_price_minor_units < 0 ||
        fixed_costs_minor_units < 0 ||
        selling_price_minor_units <= cost_price_minor_units) {
        return MM_INVALID_INPUT;
    }

    if (fixed_costs_minor_units == 0) {
        *units_required = 0;
        return MM_SUCCESS;
    }

    int64_t contribution_minor_units =
        selling_price_minor_units - cost_price_minor_units;

    int64_t units =
        fixed_costs_minor_units / contribution_minor_units;

    if (fixed_costs_minor_units % contribution_minor_units != 0) {
        units++;
    }

    if (units > INT_MAX) {
        return MM_INVALID_INPUT;
    }

    *units_required = (int)units;

    return MM_SUCCESS;
}


MMStatus finance_apply_inflation(
    sqlite3 *db,
    int owner_user_id,
    int business_id,
    double rate_percent,
    int pass_to_price,
    int *changed_count
) {
    typedef struct {
        int id;
        char name[MAX_NAME_LENGTH];
        int64_t old_cost;
        int64_t new_cost;
        int64_t old_selling;
        int64_t new_selling;
        int stock;
    } InflationSnapshot;

    if (db == NULL ||
        owner_user_id <= 0 ||
        business_id <= 0 ||
        changed_count == NULL ||
        !isfinite(rate_percent) ||
        rate_percent <= 0.0 ||
        rate_percent > 100.0) {
        return MM_INVALID_INPUT;
    }

    *changed_count = 0;

    if (sqlite3_exec(db, "BEGIN IMMEDIATE;", NULL, NULL, NULL)
        != SQLITE_OK) {
        return MM_DATABASE_ERROR;
    }

    InflationSnapshot *snapshots = NULL;
    size_t count = 0;
    size_t capacity = 0;

    sqlite3_stmt *stmt = NULL;
    sqlite3_stmt *update_stmt = NULL;
    sqlite3_stmt *event_stmt = NULL;
    sqlite3_stmt *item_stmt = NULL;

    /* Verify business ownership. */
    const char *owner_sql =
        "SELECT 1 FROM businesses WHERE id = ? AND owner_user_id = ?;";

    if (sqlite3_prepare_v2(db, owner_sql, -1, &stmt, NULL) != SQLITE_OK) {
        goto rollback;
    }

    sqlite3_bind_int(stmt, 1, business_id);
    sqlite3_bind_int(stmt, 2, owner_user_id);

    int result = sqlite3_step(stmt);

    sqlite3_finalize(stmt);
    stmt = NULL;

    if (result == SQLITE_DONE) {
        sqlite3_exec(db, "ROLLBACK;", NULL, NULL, NULL);
        return MM_NOT_FOUND;
    }

    if (result != SQLITE_ROW) {
        goto rollback;
    }

    /* Read every product and preserve its exact original values. */
    const char *select_sql =
        "SELECT id, name, cost_price_minor_units, "
        "selling_price_minor_units, stock_quantity "
        "FROM products WHERE business_id = ? ORDER BY id;";

    if (sqlite3_prepare_v2(
            db, select_sql, -1, &stmt, NULL
        ) != SQLITE_OK) {
        goto rollback;
    }

    sqlite3_bind_int(stmt, 1, business_id);

    while ((result = sqlite3_step(stmt)) == SQLITE_ROW) {
        if (count >= (size_t)INT_MAX) {
            goto rollback;
        }

        if (count == capacity) {
            size_t new_capacity = capacity == 0 ? 8 : capacity * 2;

            if (new_capacity > SIZE_MAX / sizeof(*snapshots)) {
                goto rollback;
            }

            InflationSnapshot *temporary = realloc(
                snapshots,
                new_capacity * sizeof(*snapshots)
            );

            if (temporary == NULL) {
                goto rollback;
            }

            snapshots = temporary;
            capacity = new_capacity;
        }

        InflationSnapshot *item = &snapshots[count];

        item->id = sqlite3_column_int(stmt, 0);

        const unsigned char *name = sqlite3_column_text(stmt, 1);

        if (name == NULL) {
            goto rollback;
        }

        snprintf(
            item->name,
            sizeof(item->name),
            "%s",
            (const char *)name
        );

        item->old_cost = sqlite3_column_int64(stmt, 2);
        item->old_selling = sqlite3_column_int64(stmt, 3);
        item->stock = sqlite3_column_int(stmt, 4);

        if (item->old_cost < 0 || item->old_selling < 0) {
            goto rollback;
        }

        long double multiplier =
            1.0L + (long double)rate_percent / 100.0L;

        long double calculated_cost =
            (long double)item->old_cost * multiplier;

        long double calculated_selling =
            (long double)item->old_selling * multiplier;

        if (calculated_cost > (long double)INT64_MAX ||
            (pass_to_price &&
             calculated_selling > (long double)INT64_MAX)) {
            goto rollback;
        }

        item->new_cost = (int64_t)llroundl(calculated_cost);

        item->new_selling = pass_to_price
            ? (int64_t)llroundl(calculated_selling)
            : item->old_selling;

        count++;
    }

    if (result != SQLITE_DONE) {
        goto rollback;
    }

    sqlite3_finalize(stmt);
    stmt = NULL;

    /* Update product prices using the preserved snapshots. */
    const char *update_sql =
        "UPDATE products "
        "SET cost_price_minor_units = ?, "
        "selling_price_minor_units = ? "
        "WHERE id = ? AND business_id = ?;";

    if (sqlite3_prepare_v2(
            db, update_sql, -1, &update_stmt, NULL
        ) != SQLITE_OK) {
        goto rollback;
    }

    for (size_t i = 0; i < count; i++) {
        sqlite3_reset(update_stmt);
        sqlite3_clear_bindings(update_stmt);

        sqlite3_bind_int64(update_stmt, 1, snapshots[i].new_cost);
        sqlite3_bind_int64(update_stmt, 2, snapshots[i].new_selling);
        sqlite3_bind_int(update_stmt, 3, snapshots[i].id);
        sqlite3_bind_int(update_stmt, 4, business_id);

        if (sqlite3_step(update_stmt) != SQLITE_DONE ||
            sqlite3_changes(db) != 1) {
            goto rollback;
        }
    }

    sqlite3_finalize(update_stmt);
    update_stmt = NULL;

    /* Create the parent event. */
    const char *event_sql =
        "INSERT INTO market_events "
        "(business_id, event_type, description, rate_percent, "
        "products_affected, units_lost) "
        "VALUES (?, 'INFLATION', ?, ?, ?, 0);";

    if (sqlite3_prepare_v2(
            db, event_sql, -1, &event_stmt, NULL
        ) != SQLITE_OK) {
        goto rollback;
    }

    char description[200];

    snprintf(
        description,
        sizeof(description),
        "%.2f%% inflation applied to %zu products%s",
        rate_percent,
        count,
        pass_to_price ? " (passed to selling prices)" : ""
    );

    sqlite3_bind_int(event_stmt, 1, business_id);
    sqlite3_bind_text(
        event_stmt, 2, description, -1, SQLITE_TRANSIENT
    );
    sqlite3_bind_double(event_stmt, 3, rate_percent);
    sqlite3_bind_int(event_stmt, 4, (int)count);

    if (sqlite3_step(event_stmt) != SQLITE_DONE) {
        goto rollback;
    }

    int event_id = (int)sqlite3_last_insert_rowid(db);

    sqlite3_finalize(event_stmt);
    event_stmt = NULL;

    /* Save exact before-and-after snapshots. */
    const char *item_sql =
        "INSERT INTO market_event_items "
        "(event_id, product_id, product_name, "
        "old_cost_minor_units, new_cost_minor_units, "
        "old_selling_minor_units, new_selling_minor_units, "
        "old_stock, new_stock) "
        "VALUES (?, ?, ?, ?, ?, ?, ?, ?, ?);";

    if (sqlite3_prepare_v2(
            db, item_sql, -1, &item_stmt, NULL
        ) != SQLITE_OK) {
        goto rollback;
    }

    for (size_t i = 0; i < count; i++) {
        sqlite3_reset(item_stmt);
        sqlite3_clear_bindings(item_stmt);

        sqlite3_bind_int(item_stmt, 1, event_id);
        sqlite3_bind_int(item_stmt, 2, snapshots[i].id);
        sqlite3_bind_text(
            item_stmt, 3, snapshots[i].name, -1, SQLITE_TRANSIENT
        );
        sqlite3_bind_int64(item_stmt, 4, snapshots[i].old_cost);
        sqlite3_bind_int64(item_stmt, 5, snapshots[i].new_cost);
        sqlite3_bind_int64(item_stmt, 6, snapshots[i].old_selling);
        sqlite3_bind_int64(item_stmt, 7, snapshots[i].new_selling);
        sqlite3_bind_int(item_stmt, 8, snapshots[i].stock);
        sqlite3_bind_int(item_stmt, 9, snapshots[i].stock);

        if (sqlite3_step(item_stmt) != SQLITE_DONE) {
            goto rollback;
        }
    }

    sqlite3_finalize(item_stmt);
    item_stmt = NULL;

    if (sqlite3_exec(db, "COMMIT;", NULL, NULL, NULL) != SQLITE_OK) {
        goto rollback;
    }

    *changed_count = (int)count;

    free(snapshots);
    return MM_SUCCESS;

rollback:
    if (stmt != NULL) sqlite3_finalize(stmt);
    if (update_stmt != NULL) sqlite3_finalize(update_stmt);
    if (event_stmt != NULL) sqlite3_finalize(event_stmt);
    if (item_stmt != NULL) sqlite3_finalize(item_stmt);

    sqlite3_exec(db, "ROLLBACK;", NULL, NULL, NULL);

    free(snapshots);
    return MM_DATABASE_ERROR;
}


MMStatus finance_apply_supply_disruption(
    sqlite3 *db,
    int owner_user_id,
    int business_id,
    int product_id,
    double percent_lost,
    int *units_lost
) {
    typedef struct {
        int id;
        char name[MAX_NAME_LENGTH];
        int64_t cost;
        int64_t selling;
        int old_stock;
        int new_stock;
        int lost;
    } DisruptionSnapshot;

    sqlite3_stmt *owner_stmt = NULL;
    sqlite3_stmt *select_stmt = NULL;
    sqlite3_stmt *update_stmt = NULL;
    sqlite3_stmt *event_stmt = NULL;
    sqlite3_stmt *item_stmt = NULL;

    DisruptionSnapshot *snapshots = NULL;
    size_t count = 0;
    size_t capacity = 0;

    int64_t total_lost = 0;
    int status = MM_DATABASE_ERROR;
    int transaction_started = 0;

    if (db == NULL ||
        owner_user_id <= 0 ||
        business_id <= 0 ||
        product_id < 0 ||
        units_lost == NULL ||
        !isfinite(percent_lost) ||
        percent_lost <= 0.0 ||
        percent_lost > 100.0) {
        return MM_INVALID_INPUT;
    }

    *units_lost = 0;

    if (sqlite3_exec(db, "BEGIN IMMEDIATE;", NULL, NULL, NULL)
        != SQLITE_OK) {
        return MM_DATABASE_ERROR;
    }

    transaction_started = 1;

    /* Verify that the business belongs to this user. */
    const char *owner_sql =
        "SELECT 1 FROM businesses "
        "WHERE id = ? AND owner_user_id = ?;";

    if (sqlite3_prepare_v2(
            db, owner_sql, -1, &owner_stmt, NULL) != SQLITE_OK) {
        goto rollback;
    }

    sqlite3_bind_int(owner_stmt, 1, business_id);
    sqlite3_bind_int(owner_stmt, 2, owner_user_id);

    int result = sqlite3_step(owner_stmt);

    sqlite3_finalize(owner_stmt);
    owner_stmt = NULL;

    if (result == SQLITE_DONE) {
        status = MM_NOT_FOUND;
        goto rollback;
    }

    if (result != SQLITE_ROW) {
        goto rollback;
    }

    /*
     * product_id == 0 means all products.
     *
     * Calculate lost stock using the same SQLite CAST operation
     * used by the original implementation.
     */
    const char *select_sql =
        "SELECT id, name, cost_price_minor_units, "
        "selling_price_minor_units, stock_quantity, "
        "CAST(stock_quantity * ? AS INTEGER) "
        "FROM products "
        "WHERE business_id = ? "
        "AND (? = 0 OR id = ?) "
        "ORDER BY id;";

    if (sqlite3_prepare_v2(
            db, select_sql, -1, &select_stmt, NULL) != SQLITE_OK) {
        goto rollback;
    }

    double rate = percent_lost / 100.0;

    sqlite3_bind_double(select_stmt, 1, rate);
    sqlite3_bind_int(select_stmt, 2, business_id);
    sqlite3_bind_int(select_stmt, 3, product_id);
    sqlite3_bind_int(select_stmt, 4, product_id);

    while ((result = sqlite3_step(select_stmt)) == SQLITE_ROW) {
        if (count == capacity) {
            size_t new_capacity = capacity == 0 ? 8 : capacity * 2;

            if (new_capacity < capacity ||
                new_capacity > SIZE_MAX / sizeof(*snapshots)) {
                goto rollback;
            }

            DisruptionSnapshot *temp = realloc(
                snapshots,
                new_capacity * sizeof(*snapshots)
            );

            if (temp == NULL) {
                goto rollback;
            }

            snapshots = temp;
            capacity = new_capacity;
        }

        DisruptionSnapshot *snapshot = &snapshots[count];

        snapshot->id = sqlite3_column_int(select_stmt, 0);

        const unsigned char *name = sqlite3_column_text(select_stmt, 1);

        snprintf(
            snapshot->name,
            sizeof(snapshot->name),
            "%s",
            name != NULL ? (const char *)name : ""
        );

        snapshot->cost = sqlite3_column_int64(select_stmt, 2);
        snapshot->selling = sqlite3_column_int64(select_stmt, 3);
        snapshot->old_stock = sqlite3_column_int(select_stmt, 4);
        snapshot->lost = sqlite3_column_int(select_stmt, 5);

        if (snapshot->old_stock < 0 ||
            snapshot->lost < 0 ||
            snapshot->lost > snapshot->old_stock) {
            goto rollback;
        }

        snapshot->new_stock =
            snapshot->old_stock - snapshot->lost;

        total_lost += snapshot->lost;

        if (total_lost > INT_MAX) {
            status = MM_INVALID_INPUT;
            goto rollback;
        }

        count++;
    }

    sqlite3_finalize(select_stmt);
    select_stmt = NULL;

    if (result != SQLITE_DONE) {
        goto rollback;
    }

    /* A specifically requested product must exist. */
    if (product_id != 0 && count == 0) {
        status = MM_NOT_FOUND;
        goto rollback;
    }

    if (count > INT_MAX) {
        status = MM_INVALID_INPUT;
        goto rollback;
    }

    /* Update each product using its captured new stock quantity. */
    const char *update_sql =
        "UPDATE products "
        "SET stock_quantity = ? "
        "WHERE id = ? AND business_id = ?;";

    if (sqlite3_prepare_v2(
            db, update_sql, -1, &update_stmt, NULL) != SQLITE_OK) {
        goto rollback;
    }

    for (size_t i = 0; i < count; i++) {
        sqlite3_reset(update_stmt);
        sqlite3_clear_bindings(update_stmt);

        sqlite3_bind_int(update_stmt, 1, snapshots[i].new_stock);
        sqlite3_bind_int(update_stmt, 2, snapshots[i].id);
        sqlite3_bind_int(update_stmt, 3, business_id);

        if (sqlite3_step(update_stmt) != SQLITE_DONE ||
            sqlite3_changes(db) != 1) {
            goto rollback;
        }
    }

    sqlite3_finalize(update_stmt);
    update_stmt = NULL;

    /* Create the parent market event. */
    const char *event_sql =
        "INSERT INTO market_events ("
        "business_id, event_type, description, rate_percent, "
        "products_affected, units_lost"
        ") VALUES (?, 'SUPPLY_DISRUPTION', ?, ?, ?, ?);";

    if (sqlite3_prepare_v2(
            db, event_sql, -1, &event_stmt, NULL) != SQLITE_OK) {
        goto rollback;
    }

    char description[200];

    snprintf(
        description,
        sizeof(description),
        "Supply disruption: %.2f%% stock loss",
        percent_lost
    );

    sqlite3_bind_int(event_stmt, 1, business_id);
    sqlite3_bind_text(
        event_stmt, 2, description, -1, SQLITE_TRANSIENT
    );
    sqlite3_bind_double(event_stmt, 3, percent_lost);
    sqlite3_bind_int(event_stmt, 4, (int)count);
    sqlite3_bind_int(event_stmt, 5, (int)total_lost);

    if (sqlite3_step(event_stmt) != SQLITE_DONE) {
        goto rollback;
    }

    sqlite3_finalize(event_stmt);
    event_stmt = NULL;

    sqlite3_int64 event_id = sqlite3_last_insert_rowid(db);

    /* Insert exact before-and-after snapshots for every product. */
    const char *item_sql =
        "INSERT INTO market_event_items ("
        "event_id, product_id, product_name, "
        "old_cost_minor_units, new_cost_minor_units, "
        "old_selling_minor_units, new_selling_minor_units, "
        "old_stock, new_stock"
        ") VALUES (?, ?, ?, ?, ?, ?, ?, ?, ?);";

    if (sqlite3_prepare_v2(
            db, item_sql, -1, &item_stmt, NULL) != SQLITE_OK) {
        goto rollback;
    }

    for (size_t i = 0; i < count; i++) {
        sqlite3_reset(item_stmt);
        sqlite3_clear_bindings(item_stmt);

        sqlite3_bind_int64(item_stmt, 1, event_id);
        sqlite3_bind_int(item_stmt, 2, snapshots[i].id);
        sqlite3_bind_text(
            item_stmt, 3, snapshots[i].name, -1, SQLITE_TRANSIENT
        );
        sqlite3_bind_int64(item_stmt, 4, snapshots[i].cost);
        sqlite3_bind_int64(item_stmt, 5, snapshots[i].cost);
        sqlite3_bind_int64(item_stmt, 6, snapshots[i].selling);
        sqlite3_bind_int64(item_stmt, 7, snapshots[i].selling);
        sqlite3_bind_int(item_stmt, 8, snapshots[i].old_stock);
        sqlite3_bind_int(item_stmt, 9, snapshots[i].new_stock);

        if (sqlite3_step(item_stmt) != SQLITE_DONE) {
            goto rollback;
        }
    }

    sqlite3_finalize(item_stmt);
    item_stmt = NULL;

    /* Commit product changes and event history together. */
    if (sqlite3_exec(db, "COMMIT;", NULL, NULL, NULL) != SQLITE_OK) {
        goto rollback;
    }

    transaction_started = 0;
    *units_lost = (int)total_lost;
    status = MM_SUCCESS;

    free(snapshots);
    return status;

rollback:
    if (owner_stmt != NULL)
        sqlite3_finalize(owner_stmt);

    if (select_stmt != NULL)
        sqlite3_finalize(select_stmt);

    if (update_stmt != NULL)
        sqlite3_finalize(update_stmt);

    if (event_stmt != NULL)
        sqlite3_finalize(event_stmt);

    if (item_stmt != NULL)
        sqlite3_finalize(item_stmt);

    if (transaction_started)
        sqlite3_exec(db, "ROLLBACK;", NULL, NULL, NULL);

    free(snapshots);
    return status;
}

MMStatus finance_inventory_value(
    sqlite3 *db,
    int owner_user_id,
    int business_id,
    int64_t *value_minor_units
) {
    if (db == NULL ||
        owner_user_id <= 0 ||
        business_id <= 0 ||
        value_minor_units == NULL) {
        return MM_INVALID_INPUT;
    }

    *value_minor_units = 0;

    const char *sql =
        "SELECT COALESCE(SUM("
        "cost_price_minor_units * stock_quantity"
        "), 0) "
        "FROM products "
        "WHERE business_id = ? "
        "AND EXISTS ("
        "SELECT 1 FROM businesses "
        "WHERE businesses.id = products.business_id "
        "AND businesses.owner_user_id = ?"
        ");";

    sqlite3_stmt *stmt = NULL;

    if (sqlite3_prepare_v2(db, sql, -1, &stmt, NULL) != SQLITE_OK) {
        return MM_DATABASE_ERROR;
    }

    sqlite3_bind_int(stmt, 1, business_id);
    sqlite3_bind_int(stmt, 2, owner_user_id);

    int result = sqlite3_step(stmt);

    if (result == SQLITE_ROW) {
        *value_minor_units = sqlite3_column_int64(stmt, 0);
    }

    sqlite3_finalize(stmt);

    if (result != SQLITE_ROW) {
        return MM_DATABASE_ERROR;
    }

    return MM_SUCCESS;
}

MMStatus finance_get_summary(
    sqlite3 *db,
    int owner_user_id,
    int business_id,
    FinancialSummary *summary
) {
    if (db == NULL ||
        owner_user_id <= 0 ||
        business_id <= 0 ||
        summary == NULL) {
        return MM_INVALID_INPUT;
    }

    memset(summary, 0, sizeof(*summary));

    const char *sql =
        "SELECT "
        "b.current_capital_minor_units, "
        "COALESCE(SUM(p.cost_price_minor_units * p.stock_quantity), 0), "
        "COALESCE(SUM((p.selling_price_minor_units - "
        "p.cost_price_minor_units) * p.stock_quantity), 0), "
        "COUNT(p.id), "
        "COALESCE(SUM(p.stock_quantity), 0) "
        "FROM businesses b "
        "LEFT JOIN products p ON p.business_id = b.id "
        "WHERE b.id = ? AND b.owner_user_id = ? "
        "GROUP BY b.id;";

    sqlite3_stmt *stmt = NULL;

    if (sqlite3_prepare_v2(db, sql, -1, &stmt, NULL) != SQLITE_OK) {
        return MM_DATABASE_ERROR;
    }

    sqlite3_bind_int(stmt, 1, business_id);
    sqlite3_bind_int(stmt, 2, owner_user_id);

    int result = sqlite3_step(stmt);

    if (result == SQLITE_ROW) {
        summary->current_capital_minor_units =
            sqlite3_column_int64(stmt, 0);

        summary->inventory_value_minor_units =
            sqlite3_column_int64(stmt, 1);

        summary->potential_gross_profit_minor_units =
            sqlite3_column_int64(stmt, 2);

        summary->total_assets_minor_units =
            summary->current_capital_minor_units +
            summary->inventory_value_minor_units;

        summary->total_products =
            sqlite3_column_int(stmt, 3);

        summary->total_stock_units =
            sqlite3_column_int64(stmt, 4);
    }

    sqlite3_finalize(stmt);

    if (result == SQLITE_DONE) {
        return MM_NOT_FOUND;
    }

    if (result != SQLITE_ROW) {
        return MM_DATABASE_ERROR;
    }

    return MM_SUCCESS;
}

MMStatus finance_get_event_history(
    sqlite3 *db,
    int owner_user_id,
    int business_id,
    MarketEvent *events,
    size_t capacity,
    size_t *count
) {
    if (db == NULL ||
        owner_user_id <= 0 ||
        business_id <= 0 ||
        events == NULL ||
        capacity == 0 ||
        count == NULL) {
        return MM_INVALID_INPUT;
    }

    *count = 0;

    const char *sql =
        "SELECT "
        "e.id, "
        "e.business_id, "
        "e.event_type, "
        "e.description, "
        "e.rate_percent, "
        "e.products_affected, "
        "e.units_lost, "
        "e.created_at "
        "FROM market_events e "
        "JOIN businesses b ON b.id = e.business_id "
        "WHERE e.business_id = ? "
        "AND b.owner_user_id = ? "
        "ORDER BY e.created_at DESC, e.id DESC "
        "LIMIT ?;";

    sqlite3_stmt *stmt = NULL;

    if (sqlite3_prepare_v2(db, sql, -1, &stmt, NULL) != SQLITE_OK) {
        return MM_DATABASE_ERROR;
    }

    sqlite3_bind_int(stmt, 1, business_id);
    sqlite3_bind_int(stmt, 2, owner_user_id);
    sqlite3_bind_int64(stmt, 3, (sqlite3_int64)capacity);

    int result;

    while ((result = sqlite3_step(stmt)) == SQLITE_ROW) {
        MarketEvent *event = &events[*count];

        memset(event, 0, sizeof(*event));

        event->id = sqlite3_column_int(stmt, 0);
        event->business_id = sqlite3_column_int(stmt, 1);

        snprintf(
            event->event_type,
            sizeof(event->event_type),
            "%s",
            (const char *)sqlite3_column_text(stmt, 2)
        );

        snprintf(
            event->description,
            sizeof(event->description),
            "%s",
            (const char *)sqlite3_column_text(stmt, 3)
        );

        event->rate_percent = sqlite3_column_double(stmt, 4);
        event->products_affected = sqlite3_column_int(stmt, 5);
        event->units_lost = sqlite3_column_int(stmt, 6);

        snprintf(
            event->created_at,
            sizeof(event->created_at),
            "%s",
            (const char *)sqlite3_column_text(stmt, 7)
        );

        (*count)++;
    }

    sqlite3_finalize(stmt);

    if (result != SQLITE_DONE) {
        return MM_DATABASE_ERROR;
    }

    return MM_SUCCESS;
}

MMStatus finance_get_event_items(
    sqlite3 *db,
    int owner_user_id,
    int business_id,
    int event_id,
    MarketEventItem *items,
    size_t capacity,
    size_t *count
) {
    if (db == NULL ||
        owner_user_id <= 0 ||
        business_id <= 0 ||
        event_id <= 0 ||
        items == NULL ||
        capacity == 0 ||
        count == NULL) {
        return MM_INVALID_INPUT;
    }

    *count = 0;

    /*
     * First verify that the event belongs to a business
     * owned by the requesting user.
     */
    const char *verify_sql =
        "SELECT 1 "
        "FROM market_events e "
        "JOIN businesses b ON b.id = e.business_id "
        "WHERE e.id = ? "
        "AND e.business_id = ? "
        "AND b.owner_user_id = ?;";

    sqlite3_stmt *verify_stmt = NULL;

    if (sqlite3_prepare_v2(
            db, verify_sql, -1, &verify_stmt, NULL) != SQLITE_OK) {
        return MM_DATABASE_ERROR;
    }

    sqlite3_bind_int(verify_stmt, 1, event_id);
    sqlite3_bind_int(verify_stmt, 2, business_id);
    sqlite3_bind_int(verify_stmt, 3, owner_user_id);

    int result = sqlite3_step(verify_stmt);

    sqlite3_finalize(verify_stmt);

    if (result == SQLITE_DONE) {
        return MM_NOT_FOUND;
    }

    if (result != SQLITE_ROW) {
        return MM_DATABASE_ERROR;
    }

    /*
     * Retrieve product snapshots belonging to this event.
     * Product ID may be NULL if the original product was deleted.
     */
    const char *sql =
        "SELECT "
        "id, "
        "event_id, "
        "product_id, "
        "product_name, "
        "old_cost_minor_units, "
        "new_cost_minor_units, "
        "old_selling_minor_units, "
        "new_selling_minor_units, "
        "old_stock, "
        "new_stock "
        "FROM market_event_items "
        "WHERE event_id = ? "
        "ORDER BY id ASC "
        "LIMIT ?;";

    sqlite3_stmt *stmt = NULL;

    if (sqlite3_prepare_v2(
            db, sql, -1, &stmt, NULL) != SQLITE_OK) {
        return MM_DATABASE_ERROR;
    }

    sqlite3_bind_int(stmt, 1, event_id);
    sqlite3_bind_int64(stmt, 2, (sqlite3_int64)capacity);

    while ((result = sqlite3_step(stmt)) == SQLITE_ROW) {
        MarketEventItem *item = &items[*count];

        memset(item, 0, sizeof(*item));

        item->id = sqlite3_column_int(stmt, 0);
        item->event_id = sqlite3_column_int(stmt, 1);

        item->product_id = sqlite3_column_type(stmt, 2) == SQLITE_NULL
            ? 0
            : sqlite3_column_int(stmt, 2);

        const unsigned char *name = sqlite3_column_text(stmt, 3);

        snprintf(
            item->product_name,
            sizeof(item->product_name),
            "%s",
            name != NULL ? (const char *)name : ""
        );

        item->old_cost_minor_units = sqlite3_column_int64(stmt, 4);
        item->new_cost_minor_units = sqlite3_column_int64(stmt, 5);

        item->old_selling_minor_units = sqlite3_column_int64(stmt, 6);
        item->new_selling_minor_units = sqlite3_column_int64(stmt, 7);

        item->old_stock = sqlite3_column_int(stmt, 8);
        item->new_stock = sqlite3_column_int(stmt, 9);

        (*count)++;
    }

    sqlite3_finalize(stmt);

    if (result != SQLITE_DONE) {
        *count = 0;
        return MM_DATABASE_ERROR;
    }

    return MM_SUCCESS;
}
