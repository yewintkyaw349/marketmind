#include <stdio.h>
#include <time.h>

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

    CHECK(finance_get_summary(
              db, 999999, business.id, &summary) == MM_NOT_FOUND,
          "Unauthorized business summary rejected");

    CHECK(finance_get_summary(
              db, user.id, business.id, NULL) == MM_INVALID_INPUT,
          "Null summary pointer rejected");

    database_close(&db);

    printf("\n===== ALL FINANCIAL SUMMARY TESTS PASSED =====\n");

    return 0;
}