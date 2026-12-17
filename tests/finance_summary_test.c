
#include <stdio.h>
#include <time.h>
#include <stdint.h>
#include <limits.h>

#include "database.h"
#include "auth.h"
#include "business.h"
#include "inventory.h"
#include "finance.h"

#define CHECK(condition, message) do { \
    if (!(condition)) { \
        printf("[FAIL] %s\n", message); \
        database_close(&db); \
        return 1; \
    } \
    printf("[PASS] %s\n", message); \
} while (0)

static int set_product_values(
    sqlite3 *db,
    int product_id,
    int64_t cost,
    int64_t selling,
    int stock
) {
    const char *sql =
        "UPDATE products "
        "SET cost_price_minor_units = ?1, "
        "    selling_price_minor_units = ?2, "
        "    stock_quantity = ?3 "
        "WHERE id = ?4;";

    sqlite3_stmt *stmt = NULL;

    int rc = sqlite3_prepare_v2(db, sql, -1, &stmt, NULL);

    if (rc != SQLITE_OK) {
        printf("[DEBUG] UPDATE prepare failed: %s\n",
               sqlite3_errmsg(db));
        return 0;
    }

    sqlite3_bind_int64(stmt, 1, cost);
    sqlite3_bind_int64(stmt, 2, selling);
    sqlite3_bind_int(stmt, 3, stock);
    sqlite3_bind_int(stmt, 4, product_id);

    rc = sqlite3_step(stmt);

    if (rc != SQLITE_DONE) {
        printf("[DEBUG] UPDATE failed for product ID %d: "
               "SQLite error %d: %s\n",
               product_id, rc, sqlite3_errmsg(db));

        sqlite3_finalize(stmt);
        return 0;
    }

    int changes = sqlite3_changes(db);

    sqlite3_finalize(stmt);

    if (changes != 1) {
        printf("[DEBUG] Expected 1 updated row, got %d "
               "for product ID %d.\n",
               changes, product_id);
        return 0;
    }

    return 1;
}
static int set_business_capital(
    sqlite3 *db,
    int business_id,
    int64_t capital
) {
    sqlite3_stmt *stmt = NULL;

    const char *sql =
        "UPDATE businesses "
        "SET current_capital_minor_units = ? "
        "WHERE id = ?;";

    if (sqlite3_prepare_v2(db, sql, -1, &stmt, NULL) != SQLITE_OK)
        return 0;

    sqlite3_bind_int64(stmt, 1, capital);
    sqlite3_bind_int(stmt, 2, business_id);

    int success =
        sqlite3_step(stmt) == SQLITE_DONE &&
        sqlite3_changes(db) == 1;

    sqlite3_finalize(stmt);
    return success;
}

int main(void)
{
    sqlite3 *db = NULL;
    User user;
    Business business;
    Product coffee;
    Product tea;
    FinancialSummary summary;

    char business_name[100];

    printf("\n===== MARKETMIND FINANCIAL SUMMARY TEST =====\n\n");

    CHECK(database_open(&db, DATABASE_PATH) == MM_SUCCESS,
          "Database connected");

    CHECK(database_initialize(db, SCHEMA_PATH) == MM_SUCCESS,
          "Database initialized");

    CHECK(auth_login(db, "testuser01",
                     "MarketMind-Test-Password-123!", &user) == MM_SUCCESS,
          "User authenticated");

    snprintf(business_name, sizeof(business_name),
             "Summary Test %ld", (long)time(NULL));

    CHECK(business_create(db, user.id, business_name,
                          1000000, &business) == MM_SUCCESS,
          "Test business created");

    CHECK(inventory_add_product(db, user.id, business.id,
                                "Coffee", 10000, 15000, 10,
                                &coffee) == MM_SUCCESS,
          "Coffee product created");

    CHECK(inventory_add_product(db, user.id, business.id,
                                "Tea", 5000, 8000, 20,
                                &tea) == MM_SUCCESS,
          "Tea product created");

    /* Normal financial summary. */

    CHECK(finance_get_summary(
              db, user.id, business.id, &summary) == MM_SUCCESS,
          "Financial summary generated");

    CHECK(summary.current_capital_minor_units == 1000000,
          "Current capital equals 10000.00");

    CHECK(summary.inventory_value_minor_units == 200000,
          "Inventory value equals 2000.00");

    CHECK(summary.potential_gross_profit_minor_units == 110000,
          "Potential gross profit equals 1100.00");

    CHECK(summary.total_assets_minor_units == 1200000,
          "Total assets equal 12000.00");

    CHECK(summary.total_products == 2,
          "Total product count equals 2");

    CHECK(summary.total_stock_units == 30,
          "Total stock quantity equals 30");

    /* Normal inventory valuation. */

    int64_t inventory_value = -1;

    CHECK(finance_inventory_value(
              db, user.id, business.id,
              &inventory_value) == MM_SUCCESS,
          "Inventory valuation succeeds");

    CHECK(inventory_value == 200000,
          "Inventory valuation returns the correct amount");

    /* Invalid and unauthorized business access. */

    CHECK(finance_get_summary(
              db, 999999, business.id, &summary) == MM_NOT_FOUND,
          "Unauthorized business summary rejected");

    CHECK(finance_get_summary(
              db, user.id, business.id, NULL) == MM_INVALID_INPUT,
          "Null summary pointer rejected");

    inventory_value = -1;

    CHECK(finance_inventory_value(
              db, 999999, business.id,
              &inventory_value) == MM_NOT_FOUND,
          "Unauthorized inventory valuation rejected");

    CHECK(inventory_value == 0,
          "Unauthorized inventory valuation leaves output zeroed");

    inventory_value = -1;

    CHECK(finance_inventory_value(
              db, user.id, 999999,
              &inventory_value) == MM_NOT_FOUND,
          "Nonexistent business inventory valuation rejected");

    CHECK(inventory_value == 0,
          "Nonexistent business valuation leaves output zeroed");

    /* Product multiplication and inventory accumulation overflow. */

    CHECK(set_product_values(
              db, coffee.id, INT64_MAX, INT64_MAX, 2),
          "Extreme product values configured for overflow test");

    inventory_value = -1;

    CHECK(finance_inventory_value(
              db, user.id, business.id,
              &inventory_value) == MM_DATABASE_ERROR,
          "Inventory multiplication overflow rejected");

    CHECK(inventory_value == 0,
          "Failed inventory valuation leaves output zeroed");

    memset(&summary, 0xFF, sizeof(summary));

    CHECK(finance_get_summary(
              db, user.id, business.id, &summary) == MM_DATABASE_ERROR,
          "Summary inventory overflow rejected");

    CHECK(
        summary.current_capital_minor_units == 0 &&
        summary.inventory_value_minor_units == 0 &&
        summary.potential_gross_profit_minor_units == 0 &&
        summary.total_assets_minor_units == 0 &&
        summary.total_products == 0 &&
        summary.total_stock_units == 0,
        "Failed summary calculation leaves every field zeroed");

    /* Current capital + inventory value overflow. */

    CHECK(set_product_values(
              db, coffee.id, 1, 1, 1),
          "Coffee reset for total-assets overflow test");

    CHECK(set_product_values(
              db, tea.id, 0, 1, 0),
          "Tea reset for total-assets overflow test");

    CHECK(set_business_capital(
              db, business.id, INT64_MAX),
          "Extreme business capital configured");

    inventory_value = -1;

    CHECK(finance_inventory_value(
              db, user.id, business.id,
              &inventory_value) == MM_SUCCESS,
          "Inventory valuation succeeds before total-assets overflow");

    CHECK(inventory_value == 1,
          "Inventory value remains exact at one minor unit");

    memset(&summary, 0xFF, sizeof(summary));

    CHECK(finance_get_summary(
              db, user.id, business.id, &summary) == MM_DATABASE_ERROR,
          "Total-assets addition overflow rejected");

    CHECK(
        summary.current_capital_minor_units == 0 &&
        summary.inventory_value_minor_units == 0 &&
        summary.potential_gross_profit_minor_units == 0 &&
        summary.total_assets_minor_units == 0 &&
        summary.total_products == 0 &&
        summary.total_stock_units == 0,
        "Total-assets overflow leaves summary zeroed");

    database_close(&db);

    printf("\n===== ALL FINANCIAL SUMMARY TESTS PASSED =====\n");

    return 0;
}
