
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

#include "common.h"
#include "database.h"
#include "auth.h"
#include "business.h"
#include "inventory.h"
#include "finance.h"

static int check(int condition, const char *message)
{
    if (!condition) {
        printf("[FAIL] %s\n", message);
        return 0;
    }

    printf("[PASS] %s\n", message);
    return 1;
}

static int get_event_count(sqlite3 *db, int business_id)
{
    sqlite3_stmt *stmt = NULL;
    int count = -1;

    const char *sql =
        "SELECT COUNT(*) FROM market_events WHERE business_id = ?;";

    if (sqlite3_prepare_v2(db, sql, -1, &stmt, NULL) != SQLITE_OK)
        return -1;

    sqlite3_bind_int(stmt, 1, business_id);

    if (sqlite3_step(stmt) == SQLITE_ROW)
        count = sqlite3_column_int(stmt, 0);

    sqlite3_finalize(stmt);
    return count;
}

static int get_item_count(sqlite3 *db, int event_id)
{
    sqlite3_stmt *stmt = NULL;
    int count = -1;

    const char *sql =
        "SELECT COUNT(*) FROM market_event_items WHERE event_id = ?;";

    if (sqlite3_prepare_v2(db, sql, -1, &stmt, NULL) != SQLITE_OK)
        return -1;

    sqlite3_bind_int(stmt, 1, event_id);

    if (sqlite3_step(stmt) == SQLITE_ROW)
        count = sqlite3_column_int(stmt, 0);

    sqlite3_finalize(stmt);
    return count;
}

static int verify_snapshot(
    sqlite3 *db,
    int event_id,
    int product_id,
    int64_t old_cost,
    int64_t new_cost,
    int64_t old_selling,
    int64_t new_selling,
    int old_stock,
    int new_stock
)
{
    sqlite3_stmt *stmt = NULL;

    const char *sql =
        "SELECT old_cost_minor_units, new_cost_minor_units, "
        "old_selling_minor_units, new_selling_minor_units, "
        "old_stock, new_stock "
        "FROM market_event_items "
        "WHERE event_id = ? AND product_id = ?;";

    if (sqlite3_prepare_v2(db, sql, -1, &stmt, NULL) != SQLITE_OK)
        return 0;

    sqlite3_bind_int(stmt, 1, event_id);
    sqlite3_bind_int(stmt, 2, product_id);

    int valid = 0;

    if (sqlite3_step(stmt) == SQLITE_ROW) {
        valid =
            sqlite3_column_int64(stmt, 0) == old_cost &&
            sqlite3_column_int64(stmt, 1) == new_cost &&
            sqlite3_column_int64(stmt, 2) == old_selling &&
            sqlite3_column_int64(stmt, 3) == new_selling &&
            sqlite3_column_int(stmt, 4) == old_stock &&
            sqlite3_column_int(stmt, 5) == new_stock;
    }

    sqlite3_finalize(stmt);
    return valid;
}

int main(void)
{
    sqlite3 *db = NULL;
    User user;
    Business business;
    Product product_a;
    Product product_b;

    char username[64];
    char email[100];
    char business_name[100];
    char password[] = "Inflation-Test-Password-123!";

    snprintf(username, sizeof(username), "inflation_%ld", (long)time(NULL));
    snprintf(email, sizeof(email), "%s@test.local", username);
    snprintf(business_name, sizeof(business_name), "Inflation Test %ld",
             (long)time(NULL));

    printf("\n===== MARKETMIND INFLATION HISTORY TEST =====\n\n");

    if (!check(database_open(&db, DATABASE_PATH) == MM_SUCCESS,
               "Database connected"))
        return 1;

    if (!check(database_initialize(db, SCHEMA_PATH) == MM_SUCCESS,
               "Database initialized"))
        goto failure;

    if (!check(auth_register(
            db, username, email, password, &user) == MM_SUCCESS,
            "Test user registered"))
        goto failure;

    if (!check(business_create(
            db, user.id, business_name, 1000000, &business) == MM_SUCCESS,
            "Test business created"))
        goto failure;

    if (!check(inventory_add_product(
            db, user.id, business.id,
            "Coffee", 10000, 15000, 20, &product_a) == MM_SUCCESS,
            "First product created"))
        goto failure;

    if (!check(inventory_add_product(
            db, user.id, business.id,
            "Tea", 20000, 30000, 0, &product_b) == MM_SUCCESS,
            "Zero-stock product created"))
        goto failure;

    /* First inflation: increase costs, preserve selling prices. */
    int changed = 0;

    if (!check(finance_apply_inflation(
            db, user.id, business.id, 10.0, 0, &changed) == MM_SUCCESS,
            "Inflation without price pass-through succeeds"))
        goto failure;

    if (!check(changed == 2, "Both products were affected"))
        goto failure;

    Product updated_a;
    Product updated_b;

    if (!check(inventory_get_product(
            db, user.id, business.id, product_a.id, &updated_a) == MM_SUCCESS,
            "First product retrieved"))
        goto failure;

    if (!check(inventory_get_product(
            db, user.id, business.id, product_b.id, &updated_b) == MM_SUCCESS,
            "Second product retrieved"))
        goto failure;

    if (!check(
            updated_a.cost_price_minor_units == 11000 &&
            updated_b.cost_price_minor_units == 22000,
            "Both cost prices increased by 10%"))
        goto failure;

    if (!check(
            updated_a.selling_price_minor_units == 15000 &&
            updated_b.selling_price_minor_units == 30000,
            "Selling prices remained unchanged"))
        goto failure;

    if (!check(
            updated_a.stock_quantity == 20 &&
            updated_b.stock_quantity == 0,
            "Stock quantities remained unchanged"))
        goto failure;

    if (!check(get_event_count(db, business.id) == 1,
               "First inflation event recorded"))
        goto failure;

    sqlite3_stmt *stmt = NULL;

    if (sqlite3_prepare_v2(
            db,
            "SELECT id FROM market_events WHERE business_id = ?;",
            -1, &stmt, NULL) != SQLITE_OK)
        goto failure;

    sqlite3_bind_int(stmt, 1, business.id);

    int first_event_id = 0;

    if (sqlite3_step(stmt) == SQLITE_ROW)
        first_event_id = sqlite3_column_int(stmt, 0);

    sqlite3_finalize(stmt);

    if (!check(first_event_id > 0, "First event ID retrieved"))
        goto failure;

    if (!check(get_item_count(db, first_event_id) == 2,
               "Both product snapshots recorded"))
        goto failure;

    if (!check(
            verify_snapshot(
                db, first_event_id, product_a.id,
                10000, 11000, 15000, 15000, 20, 20),
            "Coffee snapshot is exact"))
        goto failure;

    if (!check(
            verify_snapshot(
                db, first_event_id, product_b.id,
                20000, 22000, 30000, 30000, 0, 0),
            "Tea snapshot is exact, including zero stock"))
        goto failure;

    /* Second inflation: increase costs and selling prices. */
    changed = 0;

    if (!check(finance_apply_inflation(
            db, user.id, business.id, 10.0, 1, &changed) == MM_SUCCESS,
            "Inflation with price pass-through succeeds"))
        goto failure;

    if (!check(changed == 2, "Both products affected again"))
        goto failure;

    if (!check(inventory_get_product(
            db, user.id, business.id, product_a.id, &updated_a) == MM_SUCCESS,
            "Coffee retrieved after second inflation"))
        goto failure;

    if (!check(inventory_get_product(
            db, user.id, business.id, product_b.id, &updated_b) == MM_SUCCESS,
            "Tea retrieved after second inflation"))
        goto failure;

    if (!check(
            updated_a.cost_price_minor_units == 12100 &&
            updated_b.cost_price_minor_units == 24200,
            "Second cost increase calculated correctly"))
        goto failure;

    if (!check(
            updated_a.selling_price_minor_units == 16500 &&
            updated_b.selling_price_minor_units == 33000,
            "Selling prices increased by 10%"))
        goto failure;

    if (!check(get_event_count(db, business.id) == 2,
               "Second inflation event recorded"))
        goto failure;

    if (sqlite3_prepare_v2(
            db,
            "SELECT id FROM market_events "
            "WHERE business_id = ? ORDER BY id DESC LIMIT 1;",
            -1, &stmt, NULL) != SQLITE_OK)
        goto failure;

    sqlite3_bind_int(stmt, 1, business.id);

    int second_event_id = 0;

    if (sqlite3_step(stmt) == SQLITE_ROW)
        second_event_id = sqlite3_column_int(stmt, 0);

    sqlite3_finalize(stmt);

    if (!check(second_event_id > 0, "Second event ID retrieved"))
        goto failure;

    if (!check(get_item_count(db, second_event_id) == 2,
               "Second event contains both snapshots"))
        goto failure;

    if (!check(
            verify_snapshot(
                db, second_event_id, product_a.id,
                11000, 12100, 15000, 16500, 20, 20),
            "Second coffee snapshot is exact"))
        goto failure;

    if (!check(
            verify_snapshot(
                db, second_event_id, product_b.id,
                22000, 24200, 30000, 33000, 0, 0),
            "Second tea snapshot is exact"))
        goto failure;

    /* Force history insertion to fail and verify transaction rollback. */
    const char *trigger_sql =
        "CREATE TRIGGER test_abort_inflation_history "
        "BEFORE INSERT ON market_event_items "
        "BEGIN SELECT RAISE(ABORT, 'test failure'); END;";

    if (!check(
            sqlite3_exec(db, trigger_sql, NULL, NULL, NULL) == SQLITE_OK,
            "Rollback test trigger created"))
        goto failure;

    changed = 0;

    MMStatus rollback_status = finance_apply_inflation(
        db, user.id, business.id, 10.0, 1, &changed);

    sqlite3_exec(
        db,
        "DROP TRIGGER IF EXISTS test_abort_inflation_history;",
        NULL, NULL, NULL);

    if (!check(rollback_status != MM_SUCCESS,
               "Inflation fails when history insertion fails"))
        goto failure;

    if (!check(inventory_get_product(
            db, user.id, business.id, product_a.id, &updated_a) == MM_SUCCESS,
            "Coffee retrieved after failed inflation"))
        goto failure;

    if (!check(
            updated_a.cost_price_minor_units == 12100 &&
            updated_a.selling_price_minor_units == 16500,
            "Failed inflation rolled back product changes"))
        goto failure;

    if (!check(get_event_count(db, business.id) == 2,
               "Failed inflation event was rolled back"))
        goto failure;

    printf("\n[SUCCESS] ALL INFLATION HISTORY TESTS PASSED\n");

    database_close(&db);
    return 0;

failure:
    if (db != NULL)
        sqlite3_exec(
            db,
            "DROP TRIGGER IF EXISTS test_abort_inflation_history;",
            NULL, NULL, NULL);

    database_close(&db);
    printf("\n[FAILURE] INFLATION HISTORY TEST FAILED\n");
    return 1;
}
