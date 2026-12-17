
#include <stdio.h>
#include <time.h>

#include "database.h"
#include "auth.h"
#include "business.h"
#include "inventory.h"

#define TEST_USERNAME "testuser01"
#define TEST_PASSWORD "MarketMind-Test-Password-123!"

#define ASSERT(condition, message) \
    do { \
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
    Product product;
    Product retrieved;
    Product products[100];
    size_t count = 0;

    printf("\n===== MARKETMIND INVENTORY TEST =====\n");

    ASSERT(
        database_open(&db, DATABASE_PATH) == MM_SUCCESS,
        "Database connected."
    );

    ASSERT(
        auth_login(db, TEST_USERNAME, TEST_PASSWORD, &user) == MM_SUCCESS,
        "User authenticated."
    );

    char business_name[MAX_NAME_LENGTH];

    snprintf(
        business_name,
        sizeof(business_name),
        "Inventory Test %lld",
        (long long)time(NULL)
    );

    ASSERT(
        business_create(
            db,
            user.id,
            business_name,
            1000000,
            &business
        ) == MM_SUCCESS,
        "Test business created."
    );

    ASSERT(
        inventory_add_product(
            db, user.id, business.id,
            "Laptop", 50000, 75000, 10, &product
        ) == MM_SUCCESS,
        "Product added."
    );

    ASSERT(
        inventory_get_product(
            db, user.id, business.id,
            product.id, &retrieved
        ) == MM_SUCCESS,
        "Product retrieved."
    );

    ASSERT(
        retrieved.stock_quantity == 10 &&
        retrieved.cost_price_minor_units == 50000 &&
        retrieved.selling_price_minor_units == 75000,
        "Retrieved product values are correct."
    );

    ASSERT(
        inventory_list_products(
            db, user.id, business.id,
            products, 100, &count
        ) == MM_SUCCESS && count == 1,
        "Product listing works."
    );

    ASSERT(
        inventory_update_product(
            db, user.id, business.id,
            product.id, 55000, 80000
        ) == MM_SUCCESS,
        "Product prices updated."
    );

    ASSERT(
        inventory_restock_product(
            db, user.id, business.id,
            product.id, 5
        ) == MM_SUCCESS,
        "Product restocked."
    );

    ASSERT(
        inventory_get_product(
            db, user.id, business.id,
            product.id, &retrieved
        ) == MM_SUCCESS &&
        retrieved.stock_quantity == 15 &&
        retrieved.cost_price_minor_units == 55000 &&
        retrieved.selling_price_minor_units == 80000,
        "Updated inventory values verified."
    );

    ASSERT(
        inventory_add_product(
            db, user.id, business.id,
            "Laptop", 50000, 75000, 10, &retrieved
        ) == MM_INVALID_INPUT,
        "Duplicate product rejected."
    );

    ASSERT(
        inventory_add_product(
            db, user.id, business.id,
            "Invalid Product", 50000, -100, 10, &retrieved
        ) == MM_INVALID_INPUT,
        "Invalid selling price rejected."
    );

    ASSERT(
        inventory_get_product(
            db, user.id + 9999, business.id,
            product.id, &retrieved
        ) == MM_NOT_FOUND,
        "Unauthorized product access rejected."
    );

    ASSERT(
        inventory_restock_product(
            db, user.id, business.id,
            product.id, 0
        ) == MM_INVALID_INPUT,
        "Invalid restock quantity rejected."
    );

    ASSERT(
        inventory_remove_product(
            db, user.id, business.id, product.id
        ) == MM_SUCCESS,
        "Product removed."
    );

    ASSERT(
        inventory_get_product(
            db, user.id, business.id,
            product.id, &retrieved
        ) == MM_NOT_FOUND,
        "Deleted product cannot be retrieved."
    );

    printf("\n===== ALL INVENTORY TESTS PASSED =====\n");

    database_close(&db);

    printf("[OK] Database connection closed.\n");

    return 0;
}
