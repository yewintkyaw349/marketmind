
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
        "SELECT COUNT(*) FROM market_events "
        "WHERE business_id = ? AND event_type = 'SUPPLY_DISRUPTION';";

    if (sqlite3_prepare_v2(db, sql, -1, &stmt, NULL) != SQLITE_OK)
        return -1;

    sqlite3_bind_int(stmt, 1, business_id);

    if (sqlite3_step(stmt) == SQLITE_ROW)
        count = sqlite3_column_int(stmt, 0);

    sqlite3_finalize(stmt);
    return count;
}

static int get_latest_event(
    sqlite3 *db,
    int business_id,
    int *event_id,
    int *products_affected,
    int *units_lost
)
{
    sqlite3_stmt *stmt = NULL;

    const char *sql =
        "SELECT id, products_affected, units_lost "
        "FROM market_events "
        "WHERE business_id = ? "
        "AND event_type = 'SUPPLY_DISRUPTION' "
        "ORDER BY id DESC LIMIT 1;";

    if (sqlite3_prepare_v2(db, sql, -1, &stmt, NULL) != SQLITE_OK)
        return 0;

    sqlite3_bind_int(stmt, 1, business_id);

    int success = 0;

    if (sqlite3_step(stmt) == SQLITE_ROW) {
        *event_id = sqlite3_column_int(stmt, 0);
        *products_affected = sqlite3_column_int(stmt, 1);
        *units_lost = sqlite3_column_int(stmt, 2);
        success = 1;
    }

    sqlite3_finalize(stmt);
    return success;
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
            sqlite3_column_int64(stmt, 0) ==
                sqlite3_column_int64(stmt, 1) &&
            sqlite3_column_int64(stmt, 2) ==
                sqlite3_column_int64(stmt, 3) &&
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
    User other_user;
    Business business;
    Product coffee;
    Product tea;
    Product empty_product;

    char username[64];
    char email[100];
    char other_username[64];
    char other_email[100];
    char business_name[100];
    char other_business_name[100];

    char password[] = "Supply-Test-Password-123!";

    long timestamp = (long)time(NULL);

    snprintf(username, sizeof(username), "supply_%ld", timestamp);
    snprintf(email, sizeof(email), "%s@test.local", username);

    snprintf(other_username, sizeof(other_username),
             "supply_other_%ld", timestamp);
    snprintf(other_email, sizeof(other_email),
             "%s@test.local", other_username);

    snprintf(business_name, sizeof(business_name),
             "Supply Test %ld", timestamp);
    snprintf(other_business_name, sizeof(other_business_name),
             "Other Supply Test %ld", timestamp);

    printf("\n===== MARKETMIND SUPPLY DISRUPTION HISTORY TEST =====\n\n");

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

    if (!check(auth_register(
            db, other_username, other_email, password,
            &other_user) == MM_SUCCESS,
            "Second test user registered"))
        goto failure;

    if (!check(business_create(
            db, user.id, business_name, 1000000, &business) == MM_SUCCESS,
            "Test business created"))
        goto failure;

    Business other_business;

    if (!check(business_create(
            db, other_user.id, other_business_name, 1000000,
            &other_business) == MM_SUCCESS,
            "Second user's business created"))
        goto failure;

    if (!check(inventory_add_product(
            db, user.id, business.id,
            "Coffee", 10000, 15000, 13, &coffee) == MM_SUCCESS,
            "Coffee created with 13 units"))
        goto failure;

    if (!check(inventory_add_product(
            db, user.id, business.id,
            "Tea", 20000, 30000, 20, &tea) == MM_SUCCESS,
            "Tea created with 20 units"))
        goto failure;

    if (!check(inventory_add_product(
            db, user.id, business.id,
            "Empty Product", 5000, 8000, 0,
            &empty_product) == MM_SUCCESS,
            "Zero-stock product created"))
        goto failure;

    /* Test 1: Business-wide 20% disruption. */
    int lost = 0;

    if (!check(finance_apply_supply_disruption(
            db, user.id, business.id, 0, 20.0, &lost) == MM_SUCCESS,
            "Business-wide supply disruption succeeds"))
        goto failure;

    if (!check(lost == 6,
               "Total lost stock is 6 units"))
        goto failure;

    Product updated_coffee;
    Product updated_tea;
    Product updated_empty;

    if (!check(inventory_get_product(
            db, user.id, business.id, coffee.id,
            &updated_coffee) == MM_SUCCESS,
            "Coffee retrieved after disruption"))
        goto failure;

    if (!check(inventory_get_product(
            db, user.id, business.id, tea.id,
            &updated_tea) == MM_SUCCESS,
            "Tea retrieved after disruption"))
        goto failure;

    if (!check(inventory_get_product(
            db, user.id, business.id, empty_product.id,
            &updated_empty) == MM_SUCCESS,
            "Empty product retrieved after disruption"))
        goto failure;

    if (!check(
            updated_coffee.stock_quantity == 11 &&
            updated_tea.stock_quantity == 16 &&
            updated_empty.stock_quantity == 0,
            "Stock reductions are calculated correctly"))
        goto failure;

    int event_id = 0;
    int affected = 0;
    int recorded_lost = 0;

    if (!check(get_latest_event(
            db, business.id, &event_id,
            &affected, &recorded_lost),
            "Supply event retrieved"))
        goto failure;

    if (!check(
            affected == 3 && recorded_lost == 6,
            "Event records correct product and unit totals"))
        goto failure;

    if (!check(get_item_count(db, event_id) == 3,
               "All three product snapshots recorded"))
        goto failure;

    if (!check(
            verify_snapshot(db, event_id, coffee.id, 13, 11),
            "Coffee stock snapshot is exact"))
        goto failure;

    if (!check(
            verify_snapshot(db, event_id, tea.id, 20, 16),
            "Tea stock snapshot is exact"))
        goto failure;

    if (!check(
            verify_snapshot(db, event_id, empty_product.id, 0, 0),
            "Zero-stock snapshot is recorded"))
        goto failure;

    /* Test 2: Product-specific disruption. */
    lost = 0;

    if (!check(finance_apply_supply_disruption(
            db, user.id, business.id, coffee.id, 50.0, &lost)
            == MM_SUCCESS,
            "Product-specific disruption succeeds"))
        goto failure;

    if (!check(lost == 5,
               "Product-specific disruption loses 5 units"))
        goto failure;

    if (!check(inventory_get_product(
            db, user.id, business.id, coffee.id,
            &updated_coffee) == MM_SUCCESS,
            "Coffee retrieved after targeted disruption"))
        goto failure;

    if (!check(inventory_get_product(
            db, user.id, business.id, tea.id,
            &updated_tea) == MM_SUCCESS,
            "Tea retrieved after targeted disruption"))
        goto failure;

    if (!check(
            updated_coffee.stock_quantity == 6 &&
            updated_tea.stock_quantity == 16,
            "Only the selected product was affected"))
        goto failure;

    if (!check(get_latest_event(
            db, business.id, &event_id,
            &affected, &recorded_lost),
            "Targeted event retrieved"))
        goto failure;

    if (!check(
            affected == 1 && recorded_lost == 5,
            "Targeted event metadata is correct"))
        goto failure;

    if (!check(get_item_count(db, event_id) == 1,
               "Targeted event records one snapshot"))
        goto failure;

    if (!check(
            verify_snapshot(db, event_id, coffee.id, 11, 6),
            "Targeted stock snapshot is exact"))
        goto failure;

    /* Test 3: Unauthorized owner must not modify another business. */
    lost = 0;

    if (!check(finance_apply_supply_disruption(
            db, user.id, other_business.id, 0, 20.0, &lost)
            == MM_NOT_FOUND,
            "Unauthorized business access rejected"))
        goto failure;

    if (!check(lost == 0,
               "Unauthorized request reports zero units lost"))
        goto failure;

    if (!check(get_event_count(db, other_business.id) == 0,
               "Unauthorized request creates no event"))
        goto failure;

    /* Test 4: Force history insertion to fail and verify rollback. */
    const char *trigger_sql =
        "CREATE TRIGGER test_abort_supply_history "
        "BEFORE INSERT ON market_event_items "
        "BEGIN SELECT RAISE(ABORT, 'test failure'); END;";

    if (!check(
            sqlite3_exec(db, trigger_sql, NULL, NULL, NULL) == SQLITE_OK,
            "Rollback test trigger created"))
        goto failure;

    int previous_event_count = get_event_count(db, business.id);

    lost = 0;

    MMStatus rollback_status = finance_apply_supply_disruption(
        db, user.id, business.id, 0, 10.0, &lost);

    sqlite3_exec(
        db,
        "DROP TRIGGER IF EXISTS test_abort_supply_history;",
        NULL, NULL, NULL);

    if (!check(rollback_status != MM_SUCCESS,
               "Disruption fails when history insertion fails"))
        goto failure;

    if (!check(inventory_get_product(
            db, user.id, business.id, coffee.id,
            &updated_coffee) == MM_SUCCESS,
            "Coffee retrieved after failed disruption"))
        goto failure;

    if (!check(inventory_get_product(
            db, user.id, business.id, tea.id,
            &updated_tea) == MM_SUCCESS,
            "Tea retrieved after failed disruption"))
        goto failure;

    if (!check(
            updated_coffee.stock_quantity == 6 &&
            updated_tea.stock_quantity == 16,
            "Failed disruption rolled back stock changes"))
        goto failure;

    if (!check(
            get_event_count(db, business.id) == previous_event_count,
            "Failed disruption event was rolled back"))
        goto failure;

    printf("\n[SUCCESS] ALL SUPPLY DISRUPTION HISTORY TESTS PASSED\n");

    database_close(&db);
    return 0;

failure:
    if (db != NULL) {
        sqlite3_exec(
            db,
            "DROP TRIGGER IF EXISTS test_abort_supply_history;",
            NULL, NULL, NULL);
    }

    database_close(&db);
    printf("\n[FAILURE] SUPPLY DISRUPTION HISTORY TEST FAILED\n");
    return 1;
}
