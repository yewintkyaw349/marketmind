
#include <stdio.h>
#include <string.h>

#include "database.h"
#include "auth.h"
#include "business.h"

#define CHECK(condition, message)                 \
    do {                                          \
        if (!(condition)) {                       \
            printf("[FAIL] %s\n", message);       \
            return 1;                             \
        }                                         \
        printf("[PASS] %s\n", message);           \
    } while (0)

int main(void)
{
    sqlite3 *db = NULL;
    User user;
    Business thb_business;
    Business jpy_business;
    Business retrieved;

    printf("\n===== MARKETMIND CURRENCY TEST =====\n\n");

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
        "Test user authenticated"
    );

    char thb_name[64];
    char jpy_name[64];

    snprintf(thb_name, sizeof(thb_name), "THB Test %d", user.id);
    snprintf(jpy_name, sizeof(jpy_name), "JPY Test %d", user.id);

    CHECK(
        business_create(
            db,
            user.id,
            thb_name,
            1000000,
            &thb_business
        ) == MM_SUCCESS,
        "Default THB business created"
    );

    CHECK(
        strcmp(thb_business.currency_code, "THB") == 0,
        "Default currency is THB"
    );

    CHECK(
        thb_business.minor_unit_digits == 2,
        "THB uses two decimal places"
    );

    CHECK(
        business_create_with_currency(
            db,
            user.id,
            jpy_name,
            100000,
            "JPY",
            &jpy_business
        ) == MM_SUCCESS,
        "JPY business created"
    );

    CHECK(
        strcmp(jpy_business.currency_code, "JPY") == 0,
        "JPY currency code stored correctly"
    );

    CHECK(
        jpy_business.minor_unit_digits == 0,
        "JPY uses zero decimal places"
    );

    CHECK(
        business_get(
            db,
            user.id,
            jpy_business.id,
            &retrieved
        ) == MM_SUCCESS,
        "JPY business retrieved"
    );

    CHECK(
        strcmp(retrieved.currency_code, "JPY") == 0 &&
        retrieved.minor_unit_digits == 0 &&
        retrieved.starting_capital_minor_units == 100000,
        "Retrieved currency information is correct"
    );

    CHECK(
        business_create_with_currency(
            db,
            user.id,
            "Invalid Currency Test",
            1000,
            "XYZ",
            &retrieved
        ) == MM_INVALID_INPUT,
        "Unsupported currency rejected"
    );

    sqlite3_close(db);

    printf("\n===== ALL CURRENCY TESTS PASSED =====\n");

    return 0;
}
