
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
    Product first;
    Product second;
    Product retrieved;
    int units_lost = 0;
    char business_name[100];

    printf("\n===== MARKETMIND SUPPLY DISRUPTION TEST =====\n\n");

    CHECK(database_open(&db, DATABASE_PATH) == MM_SUCCESS,
          "Database connected");

    CHECK(database_initialize(db, SCHEMA_PATH) == MM_SUCCESS,
          "Database initialized");

    CHECK(auth_login(db, "testuser01",
                     "MarketMind-Test-Password-123!", &user) == MM_SUCCESS,
          "User authenticated");

    snprintf(business_name, sizeof(business_name),
             "Supply Test %ld", (long)time(NULL));

    CHECK(business_create(db, user.id, business_name,
                          100000, &business) == MM_SUCCESS,
          "Test business created");

    CHECK(inventory_add_product(db, user.id, business.id,
                                "Coffee", 10000, 15000, 13,
                                &first) == MM_SUCCESS,
          "First product created with 13 units");

    CHECK(inventory_add_product(db, user.id, business.id,
                                "Tea", 5000, 8000, 20,
                                &second) == MM_SUCCESS,
          "Second product created with 20 units");

    /* Test 1: 20% disruption to one product.
       13 * 20% = 2.6, rounded down to 2 lost units. */

    CHECK(finance_apply_supply_disruption(
              db, user.id, business.id, first.id,
              20.0, &units_lost) == MM_SUCCESS,
          "Single-product disruption applied");

    CHECK(units_lost == 2,
          "13 units at 20% disruption loses 2 units");

    CHECK(inventory_get_product(db, user.id, business.id,
                                first.id, &retrieved) == MM_SUCCESS,
          "First product retrieved");

    CHECK(retrieved.stock_quantity == 11,
          "First product has 11 units remaining");

    CHECK(inventory_get_product(db, user.id, business.id,
                                second.id, &retrieved) == MM_SUCCESS,
          "Second product retrieved");

    CHECK(retrieved.stock_quantity == 20,
          "Unaffected product retains 20 units");

    /* Test 2: 25% disruption to every product.
       First: 11 * 25% = 2.75 -> 2 lost.
       Second: 20 * 25% = 5 lost.
       Total lost = 7. */

    CHECK(finance_apply_supply_disruption(
              db, user.id, business.id, 0,
              25.0, &units_lost) == MM_SUCCESS,
          "Business-wide disruption applied");

    CHECK(units_lost == 7,
          "Business-wide disruption loses 7 units total");

    CHECK(inventory_get_product(db, user.id, business.id,
                                first.id, &retrieved) == MM_SUCCESS,
          "First product retrieved after disruption");

    CHECK(retrieved.stock_quantity == 9,
          "First product has 9 units remaining");

    CHECK(inventory_get_product(db, user.id, business.id,
                                second.id, &retrieved) == MM_SUCCESS,
          "Second product retrieved after disruption");

    CHECK(retrieved.stock_quantity == 15,
          "Second product has 15 units remaining");

    CHECK(finance_apply_supply_disruption(
              db, user.id, business.id, 0,
              -10.0, &units_lost) == MM_INVALID_INPUT,
          "Negative disruption rejected");

    CHECK(finance_apply_supply_disruption(
              db, user.id, business.id, 0,
              150.0, &units_lost) == MM_INVALID_INPUT,
          "Disruption above 100 percent rejected");

    database_close(&db);

    printf("\n===== ALL SUPPLY DISRUPTION TESTS PASSED =====\n");
    return 0;
}
