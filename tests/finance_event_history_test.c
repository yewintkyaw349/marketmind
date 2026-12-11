
#include <stdio.h>
#include <time.h>

#include "database.h"
#include "auth.h"
#include "business.h"
#include "finance.h"

#define CHECK(condition, message) do { \
    if (!(condition)) { \
        printf("[FAIL] %s\n", message); \
        return 1; \
    } \
    printf("[PASS] %s\n", message); \
} while (0)

static int insert_test_event(
    sqlite3 *db,
    int business_id,
    const char *event_type,
    const char *description,
    double rate
) {
    const char *sql =
        "INSERT INTO market_events "
        "(business_id, event_type, description, rate_percent, "
        "products_affected, units_lost) "
        "VALUES (?, ?, ?, ?, 2, 0);";

    sqlite3_stmt *stmt = NULL;

    if (sqlite3_prepare_v2(db, sql, -1, &stmt, NULL) != SQLITE_OK) {
        return 0;
    }

    sqlite3_bind_int(stmt, 1, business_id);
    sqlite3_bind_text(stmt, 2, event_type, -1, SQLITE_STATIC);
    sqlite3_bind_text(stmt, 3, description, -1, SQLITE_STATIC);
    sqlite3_bind_double(stmt, 4, rate);

    int result = sqlite3_step(stmt);
    sqlite3_finalize(stmt);

    return result == SQLITE_DONE;
}

int main(void)
{
    sqlite3 *db = NULL;
    User user;
    Business business;

    printf("\n===== MARKETMIND EVENT HISTORY TEST =====\n\n");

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

    char business_name[100];

    snprintf(
        business_name,
        sizeof(business_name),
        "Event History Test %ld",
        (long)time(NULL)
    );

    CHECK(
        business_create(
            db,
            user.id,
            business_name,
            1000000,
            &business
        ) == MM_SUCCESS,
        "Test business created"
    );

    CHECK(
        insert_test_event(
            db, business.id,
            "INFLATION",
            "Test inflation event",
            10.0
        ),
        "First event inserted"
    );

    CHECK(
        insert_test_event(
            db, business.id,
            "SUPPLY_DISRUPTION",
            "Test supply disruption",
            20.0
        ),
        "Second event inserted"
    );

    CHECK(
        insert_test_event(
            db, business.id,
            "INFLATION",
            "Second test inflation",
            5.0
        ),
        "Third event inserted"
    );

    MarketEvent events[2];
    size_t count = 0;

    CHECK(
        finance_get_event_history(
            db, user.id, business.id,
            events, 2, &count
        ) == MM_SUCCESS,
        "Event history retrieved"
    );

    CHECK(
        count == 2,
        "Capacity limit respected"
    );

    CHECK(
        events[0].id > events[1].id,
        "Newest events returned first"
    );

    CHECK(
        events[0].rate_percent == 5.0,
        "Latest event has correct rate"
    );

    CHECK(
        events[0].products_affected == 2,
        "Event metadata retrieved"
    );

    size_t unauthorized_count = 99;

    CHECK(
        finance_get_event_history(
            db, user.id + 999, business.id,
            events, 2, &unauthorized_count
        ) == MM_SUCCESS,
        "Unauthorized owner receives no database error"
    );

    CHECK(
        unauthorized_count == 0,
        "Unauthorized owner cannot retrieve events"
    );

    CHECK(
        finance_get_event_history(
            db, user.id, business.id,
            events, 0, &count
        ) == MM_INVALID_INPUT,
        "Zero capacity rejected"
    );

    database_close(&db);

    printf("\n===== EVENT HISTORY TEST COMPLETE =====\n");

    return 0;
}

