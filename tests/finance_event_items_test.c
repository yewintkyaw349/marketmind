
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdint.h>

#include "common.h"
#include "database.h"
#include "auth.h"
#include "business.h"
#include "inventory.h"
#include "finance.h"

#define TEST_DB_PATH "database/finance_event_items_test.db"

static int tests_passed = 0;
static int tests_failed = 0;

#define CHECK(condition, message) do { \
    if (condition) { \
        printf("[PASS] %s\n", message); \
        tests_passed++; \
    } else { \
        printf("[FAIL] %s\n", message); \
        tests_failed++; \
    } \
} while (0)

static void cleanup_database(void) {
    remove(TEST_DB_PATH);
}

static sqlite3 *setup_database(void) {
    sqlite3 *db = NULL;

    cleanup_database();

    if (database_open(&db, TEST_DB_PATH) != MM_SUCCESS) {
        printf("[FAIL] Could not open test database.\n");
        return NULL;
    }

    if (database_initialize(db, SCHEMA_PATH) != MM_SUCCESS) {
        printf("[FAIL] Could not initialize test database.\n");
        database_close(&db);
        return NULL;
    }

    printf("[PASS] Test database initialized.\n");
    return db;
}

int main(void) {
    sqlite3 *db = setup_database();

    if (db == NULL) {
        return EXIT_FAILURE;
    }

    User user = {0};
    Business business = {0};
    Product product1 = {0};
    Product product2 = {0};

    /* 1. Create a test user. */
    MMStatus status = auth_register(
        db,
        "eventtester",
        "eventtester@marketmind.local",
        "MarketMind-Test-Password-123!",
        &user
    );

    CHECK(status == MM_SUCCESS, "Test user registered");

    if (status != MM_SUCCESS) {
        goto cleanup;
    }

    /* 2. Create a business. */
    status = business_create(
        db,
        user.id,
        "Event History Test Shop",
        1000000,
        &business
    );

    CHECK(status == MM_SUCCESS, "Test business created");

    if (status != MM_SUCCESS) {
        goto cleanup;
    }

    /* 3. Add two products. */
    status = inventory_add_product(
        db,
        user.id,
        business.id,
        "Coffee",
        10000,
        15000,
        20,
        &product1
    );

    CHECK(status == MM_SUCCESS, "Coffee product created");

    if (status != MM_SUCCESS) {
        goto cleanup;
    }

    status = inventory_add_product(
        db,
        user.id,
        business.id,
        "Tea",
        20000,
        30000,
        10,
        &product2
    );

    CHECK(status == MM_SUCCESS, "Tea product created");

    if (status != MM_SUCCESS) {
        goto cleanup;
    }

    /* 4. Apply inflation to generate event history. */
    int products_affected = 0;

    status = finance_apply_inflation(
        db,
        user.id,
        business.id,
        10.0,
        0,
        &products_affected
    );

    CHECK(status == MM_SUCCESS, "Inflation event created");
    CHECK(products_affected == 2, "Both products affected");

    if (status != MM_SUCCESS) {
        goto cleanup;
    }

    /* 5. Retrieve the event ID. */
    MarketEvent events[10] = {0};
    size_t event_count = 0;

    status = finance_get_event_history(
        db,
        user.id,
        business.id,
        events,
        10,
        &event_count
    );

    CHECK(status == MM_SUCCESS, "Event history retrieved");
    CHECK(event_count == 1, "One event exists");

    if (status != MM_SUCCESS || event_count == 0) {
        goto cleanup;
    }

    int event_id = events[0].id;

    CHECK(
        strcmp(events[0].event_type, "INFLATION") == 0,
        "Retrieved event has correct type"
    );

    /* 6. Retrieve the event's product snapshots. */
    MarketEventItem items[10] = {0};
    size_t item_count = 0;

    status = finance_get_event_items(
        db,
        user.id,
        business.id,
        event_id,
        items,
        10,
        &item_count
    );

    CHECK(status == MM_SUCCESS, "Event items retrieved");
    CHECK(item_count == 2, "Two product snapshots retrieved");

    int coffee_found = 0;
    int tea_found = 0;

    for (size_t i = 0; i < item_count; i++) {
        if (strcmp(items[i].product_name, "Coffee") == 0) {
            coffee_found = 1;

            CHECK(items[i].old_cost_minor_units == 10000,
                  "Coffee old cost is correct");
            CHECK(items[i].new_cost_minor_units == 11000,
                  "Coffee new cost is correct");
            CHECK(items[i].old_selling_minor_units == 15000,
                  "Coffee old selling price is correct");
            CHECK(items[i].new_selling_minor_units == 15000,
                  "Coffee selling price unchanged");
            CHECK(items[i].old_stock == 20 &&
                  items[i].new_stock == 20,
                  "Coffee stock snapshot is correct");
        }

        if (strcmp(items[i].product_name, "Tea") == 0) {
            tea_found = 1;

            CHECK(items[i].old_cost_minor_units == 20000,
                  "Tea old cost is correct");
            CHECK(items[i].new_cost_minor_units == 22000,
                  "Tea new cost is correct");
        }
    }

    CHECK(coffee_found, "Coffee snapshot found");
    CHECK(tea_found, "Tea snapshot found");

    /* 7. Test limited retrieval capacity. */
    MarketEventItem limited_items[1] = {0};
    size_t limited_count = 0;

    status = finance_get_event_items(
        db,
        user.id,
        business.id,
        event_id,
        limited_items,
        1,
        &limited_count
    );

    CHECK(status == MM_SUCCESS, "Limited retrieval succeeds");
    CHECK(limited_count == 1, "Capacity limits returned items");

    /* 8. Test deleted product snapshot preservation. */
    status = inventory_remove_product(
        db,
        user.id,
        business.id,
        product1.id
    );

    CHECK(status == MM_SUCCESS, "Coffee product deleted");

    memset(items, 0, sizeof(items));
    item_count = 0;

    status = finance_get_event_items(
        db,
        user.id,
        business.id,
        event_id,
        items,
        10,
        &item_count
    );

    CHECK(status == MM_SUCCESS, "Snapshots survive product deletion");

    int deleted_coffee_found = 0;

    for (size_t i = 0; i < item_count; i++) {
        if (strcmp(items[i].product_name, "Coffee") == 0) {
            deleted_coffee_found = 1;

            CHECK(items[i].product_id == 0,
                  "Deleted product ID is represented as zero");

            CHECK(strcmp(items[i].product_name, "Coffee") == 0,
                  "Deleted product name is preserved");
        }
    }

    CHECK(deleted_coffee_found, "Deleted Coffee snapshot still exists");

    /* 9. Test unauthorized access. */
    item_count = 99;

    status = finance_get_event_items(
        db,
        user.id + 999,
        business.id,
        event_id,
        items,
        10,
        &item_count
    );

    CHECK(status == MM_NOT_FOUND, "Unauthorized event access rejected");
    CHECK(item_count == 0, "Unauthorized retrieval returns zero items");

    /* 10. Test invalid capacity. */
    status = finance_get_event_items(
        db,
        user.id,
        business.id,
        event_id,
        items,
        0,
        &item_count
    );

    CHECK(status == MM_INVALID_INPUT, "Zero capacity rejected");

cleanup:
    printf("\n===== EVENT ITEMS TEST RESULTS =====\n");
    printf("Passed: %d\n", tests_passed);
    printf("Failed: %d\n", tests_failed);

    database_close(&db);
    cleanup_database();

    if (tests_failed == 0) {
        printf("\n[SUCCESS] ALL EVENT ITEMS TESTS PASSED\n");
        return EXIT_SUCCESS;
    }

    printf("\n[FAILURE] SOME EVENT ITEMS TESTS FAILED\n");
    return EXIT_FAILURE;
}
