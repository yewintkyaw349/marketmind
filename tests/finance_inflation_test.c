
#include <stdio.h>
#include <time.h>

#include "database.h"
#include "auth.h"
#include "business.h"
#include "inventory.h"
#include "finance.h"

#define CHECK(condition, message)                 \
    do {                                          \
        if (!(condition)) {                       \
            printf("[FAIL] %s\n", message);       \
            database_close(&db);                  \
            return 1;                             \
        }                                         \
        printf("[PASS] %s\n", message);           \
    } while (0)

int main(void)
{
    sqlite3 *db = NULL;
    User user;
    Business business;
    Product product;
    Product retrieved;
    int changed_count = 0;

    printf("\n===== MARKETMIND INFLATION TEST =====\n\n");

    CHECK(
        database_open(&db, DATABASE_PATH) == MM_SUCCESS,
        "Database connected"
    );

    CHECK(
        database_initialize(db, SCHEMA_PATH) == MM_SUCCESS,
        "Database initialized"
    );

    CHECK(
        auth_login(
            db,
            "testuser01",
            "MarketMind-Test-Password-123!",
            &user
        ) == MM_SUCCESS,
        "User authenticated"
    );

    char business_name[MAX_NAME_LENGTH];

    snprintf(
        business_name,
        sizeof(business_name),
        "Inflation Test %lld",
        (long long)time(NULL)
    );

    CHECK(
        business_create(
            db, user.id, business_name,
            1000000, &business
        ) == MM_SUCCESS,
        "Test business created"
    );

    CHECK(
        inventory_add_product(
            db, user.id, business.id,
            "Coffee", 10000, 15000, 20, &product
        ) == MM_SUCCESS,
        "Test product created"
    );

    CHECK(
        finance_apply_inflation(
            db, user.id, business.id,
            10.0, 0, &changed_count
        ) == MM_SUCCESS,
        "Inflation applied without passing to customers"
    );

    CHECK(
        changed_count == 1,
        "One product affected"
    );

    CHECK(
        inventory_get_product(
            db, user.id, business.id,
            product.id, &retrieved
        ) == MM_SUCCESS,
        "Product retrieved after inflation"
    );

    CHECK(
        retrieved.cost_price_minor_units == 11000,
        "Cost price increased by 10 percent"
    );

    CHECK(
        retrieved.selling_price_minor_units == 15000,
        "Selling price remained unchanged"
    );

    CHECK(
        finance_apply_inflation(
            db, user.id, business.id,
            10.0, 1, &changed_count
        ) == MM_SUCCESS,
        "Inflation passed to customers"
    );

    CHECK(
        inventory_get_product(
            db, user.id, business.id,
            product.id, &retrieved
        ) == MM_SUCCESS,
        "Product retrieved after second inflation"
    );

    CHECK(
        retrieved.cost_price_minor_units == 12100,
        "Cost price increased again"
    );

    CHECK(
        retrieved.selling_price_minor_units == 16500,
        "Selling price increased by 10 percent"
    );

    CHECK(
        finance_apply_inflation(
            db, user.id, business.id,
            150.0, 1, &changed_count
        ) == MM_INVALID_INPUT,
        "Invalid inflation rate rejected"
    );

    CHECK(
        finance_apply_inflation(
            db, user.id, business.id,
            -5.0, 1, &changed_count
        ) == MM_INVALID_INPUT,
        "Negative inflation rate rejected"
    );

    CHECK(
        finance_apply_inflation(
            db, user.id + 9999, business.id,
            10.0, 1, &changed_count
        ) == MM_SUCCESS && changed_count == 0,
        "Unauthorized business remains unchanged"
    );

    sqlite3_close(db);

    printf("\n===== ALL INFLATION TESTS PASSED =====\n");

    return 0;
}
