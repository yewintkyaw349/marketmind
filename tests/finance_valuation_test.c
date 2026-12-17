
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

    int64_t inventory_value = 0;
    char business_name[100];

    printf("\n===== MARKETMIND INVENTORY VALUATION TEST =====\n\n");

    CHECK(database_open(&db, DATABASE_PATH) == MM_SUCCESS,
          "Database connected");

    CHECK(database_initialize(db, SCHEMA_PATH) == MM_SUCCESS,
          "Database initialized");

    CHECK(auth_login(db, "testuser01",
                     "MarketMind-Test-Password-123!", &user) == MM_SUCCESS,
          "User authenticated");

    snprintf(business_name, sizeof(business_name),
             "Valuation Test %ld", (long)time(NULL));

    CHECK(business_create(db, user.id, business_name,
                          100000, &business) == MM_SUCCESS,
          "Test business created");

    CHECK(inventory_add_product(db, user.id, business.id,
                                "Coffee", 10000, 15000, 10,
                                &coffee) == MM_SUCCESS,
          "Coffee product created");

    CHECK(inventory_add_product(db, user.id, business.id,
                                "Tea", 5000, 8000, 20,
                                &tea) == MM_SUCCESS,
          "Tea product created");

    CHECK(finance_inventory_value(
              db, user.id, business.id,
              &inventory_value) == MM_SUCCESS,
          "Inventory valuation calculated");

    CHECK(inventory_value == 200000,
          "Inventory value equals 2000.00");

    CHECK(inventory_restock_product(
              db, user.id, business.id,
              coffee.id, 5) == MM_SUCCESS,
          "Coffee restocked");

    CHECK(finance_inventory_value(
              db, user.id, business.id,
              &inventory_value) == MM_SUCCESS,
          "Inventory valuation recalculated");

    CHECK(inventory_value == 250000,
          "Inventory value increases to 2500.00");

    CHECK(finance_inventory_value(
              db, 999999, business.id,
              &inventory_value) == MM_SUCCESS &&
              inventory_value == 0,
          "Unauthorized user cannot access inventory valuation");

    CHECK(finance_inventory_value(
              db, user.id, business.id,
              NULL) == MM_INVALID_INPUT,
          "Null output pointer rejected");

    database_close(&db);

    printf("\n===== ALL INVENTORY VALUATION TESTS PASSED =====\n");

    return 0;
}
