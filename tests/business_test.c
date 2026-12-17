#include <stdio.h>
#include <time.h>

#include "database.h"
#include "auth.h"
#include "business.h"

int main(void)
{
    sqlite3 *db = NULL;

    User user;
    Business business;
    Business retrieved;

    if (database_open(&db, DATABASE_PATH) != MM_SUCCESS) {
        return 1;
    }

    /* Authenticate the business owner. */
    if (auth_login(
            db,
            "testuser01",
            "MarketMind-Test-Password-123!",
            &user) != MM_SUCCESS) {
        printf("[FAIL] Login failed.\n");
        database_close(&db);
        return 1;
    }

    printf("[PASS] User authenticated: %s\n", user.username);

    /* Generate a unique test business name. */
    char business_name[MAX_NAME_LENGTH];

    snprintf(
        business_name,
        sizeof(business_name),
        "Test Shop %lld",
        (long long)time(NULL)
    );

    /* Create business with ฿10,000 starting capital. */
    if (business_create(
            db,
            user.id,
            business_name,
            1000000,
            &business) != MM_SUCCESS) {
        printf("[FAIL] Business creation failed.\n");
        database_close(&db);
        return 1;
    }

    printf("[PASS] Business created: %s\n", business.name);

    /* Retrieve the business using its owner ID. */
    if (business_get(
            db,
            user.id,
            business.id,
            &retrieved) != MM_SUCCESS) {
        printf("[FAIL] Business retrieval failed.\n");
        database_close(&db);
        return 1;
    }

    printf("[PASS] Business retrieved: %s\n", retrieved.name);

    printf("Business ID: %d\n", retrieved.id);
    printf("Owner ID: %d\n", retrieved.owner_user_id);

    printf(
        "Starting Capital: %.2f\n",
        retrieved.starting_capital_minor_units / 100.0
    );

    printf(
        "Current Capital: %.2f\n",
        retrieved.current_capital_minor_units / 100.0
    );

    /* Test that another user cannot access this business. */
    if (business_get(
            db,
            user.id + 9999,
            business.id,
            &retrieved) != MM_NOT_FOUND) {
        printf("[FAIL] Ownership protection failed.\n");
        database_close(&db);
        return 1;
    }

    printf("[PASS] Unauthorized business access rejected.\n");

    printf("\n===== ALL BUSINESS TESTS PASSED =====\n");

    database_close(&db);

    return 0;
}