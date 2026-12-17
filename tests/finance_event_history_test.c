#include <stdio.h>
#include <string.h>
#include <stdint.h>
#include <time.h>

#include "database.h"
#include "auth.h"
#include "business.h"
#include "inventory.h"
#include "finance.h"

static int check_failed(const char *message)
{
    printf("[FAIL] %s\n", message);
    return 1;
}

#define CHECK(condition, message) do { \
    if (!(condition)) { \
        database_close(&db); \
        return check_failed(message); \
    } \
    printf("[PASS] %s\n", message); \
} while (0)

#define EVENT_CAPACITY 10
#define ITEM_CAPACITY 10

int main(void)
{
    sqlite3 *db = NULL;

    char username[64];
    char email[100];
    char second_username[64];
    char second_email[100];

    long long test_id = (long long)time(NULL);

    snprintf(username, sizeof(username),
             "eventtest_%lld", test_id);

    snprintf(email, sizeof(email),
             "eventtest_%lld@example.com", test_id);

    snprintf(second_username, sizeof(second_username),
             "eventtest2_%lld", test_id);

    snprintf(second_email, sizeof(second_email),
             "eventtest2_%lld@example.com", test_id);

    User user;
    User second_user;

    Business business;
    Business second_business;

    Product coffee;
    Product tea;

    MarketEvent events[EVENT_CAPACITY];
    MarketEventItem items[ITEM_CAPACITY];

    size_t event_count = 0;
    size_t item_count = 0;

    int units_lost = 0;
    int newest_event_id = 0;

    char business_name[100];
    char second_business_name[100];

    printf("\n===== MARKETMIND EVENT HISTORY TEST =====\n\n");

    CHECK(
        database_open(&db, ":memory:") == MM_SUCCESS,
        "Database connected"
    );
    CHECK(
    database_initialize(db, "database/schema.sql") == MM_SUCCESS,
    "Database initialized"
);

   MMStatus status = auth_register(
    db,
    username,
    email,
    "Event-Test-Password-123!",
    &user
);

printf("[DEBUG] username: %s\n", username);
printf("[DEBUG] email: %s\n", email);
printf("[DEBUG] auth_register status: %d\n", status);
printf("[DEBUG] MM_SUCCESS: %d\n", MM_SUCCESS);
printf("[DEBUG] MM_INVALID_INPUT: %d\n", MM_INVALID_INPUT);
printf("[DEBUG] MM_DATABASE_ERROR: %d\n", MM_DATABASE_ERROR);

if (status != MM_SUCCESS) {
    printf("[DEBUG] Registration failed before event tests.\n");
    database_close(&db);
    return 1;
}

printf("[PASS] First test user registered\n");

    CHECK(
        auth_register(
            db, second_username, second_email,
            "Event-Test-Password-123!",
            &second_user
        ) == MM_SUCCESS,
        "Second test user registered"
    );

    CHECK(
        auth_login(
            db, username,
            "Event-Test-Password-123!",
            &user
        ) == MM_SUCCESS,
        "First test user authenticated"
    );

    CHECK(
        auth_login(
            db, second_username,
            "Event-Test-Password-123!",
            &second_user
        ) == MM_SUCCESS,
        "Second test user authenticated"
    );
    snprintf(
        business_name,
        sizeof(business_name),
        "Event History Test %ld",
        (long)time(NULL)
    );

    snprintf(
        second_business_name,
        sizeof(second_business_name),
        "Other Event Test %ld",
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
        "First business created"
    );

    CHECK(
        business_create(
            db,
            second_user.id,
            second_business_name,
            1000000,
            &second_business
        ) == MM_SUCCESS,
        "Second user's business created"
    );

    CHECK(
        inventory_add_product(
            db, user.id, business.id,
            "Coffee", 10000, 15000, 20,
            &coffee
        ) == MM_SUCCESS,
        "Coffee created"
    );

    CHECK(
        inventory_add_product(
            db, user.id, business.id,
            "Tea", 5000, 8000, 10,
            &tea
        ) == MM_SUCCESS,
        "Tea created"
    );

    /* Generate the first event. */
    CHECK(
        finance_apply_supply_disruption(
            db, user.id, business.id,
            coffee.id, 10.0, &units_lost
        ) == MM_SUCCESS,
        "First supply disruption created"
    );

    CHECK(units_lost == 2,
          "First disruption loses 2 units");

    /* Generate the second event. */
    CHECK(
        finance_apply_supply_disruption(
            db, user.id, business.id,
            tea.id, 20.0, &units_lost
        ) == MM_SUCCESS,
        "Second supply disruption created"
    );

    CHECK(units_lost == 2,
          "Second disruption loses 2 units");

    /* -------------------------------------------------
       EVENT HISTORY TESTS
       ------------------------------------------------- */

    memset(events, 0, sizeof(events));

    CHECK(
        finance_get_event_history(
            db, user.id, business.id,
            events, EVENT_CAPACITY, &event_count
        ) == MM_SUCCESS,
        "Event history retrieved"
    );

    CHECK(event_count == 2,
          "Exactly two events retrieved");

    CHECK(
        events[0].id > events[1].id,
        "Events returned newest first"
    );

    CHECK(
        strcmp(events[0].event_type, "SUPPLY_DISRUPTION") == 0,
        "Newest event has correct type"
    );

    CHECK(
        events[0].units_lost == 2 &&
        events[0].products_affected == 1,
        "Newest event metadata is correct"
    );

    /* Capacity test. */
    event_count = 0;

    CHECK(
        finance_get_event_history(
            db, user.id, business.id,
            events, 1, &event_count
        ) == MM_SUCCESS,
        "Event history respects capacity"
    );

    CHECK(event_count == 1,
          "Only one event returned for capacity one");

    /* Unauthorized business test. */
    event_count = 99;

    CHECK(
        finance_get_event_history(
            db, second_user.id, business.id,
            events, EVENT_CAPACITY, &event_count
        ) == MM_NOT_FOUND,
        "Unauthorized business history rejected"
    );

    CHECK(event_count == 0,
          "Unauthorized history leaves count zero");

    /* Nonexistent business test. */
    event_count = 99;

    CHECK(
        finance_get_event_history(
            db, user.id, 999999,
            events, EVENT_CAPACITY, &event_count
        ) == MM_NOT_FOUND,
        "Nonexistent business history rejected"
    );

    CHECK(event_count == 0,
          "Nonexistent business leaves count zero");

    /* Invalid input test. */
    event_count = 99;

    CHECK(
        finance_get_event_history(
            db, user.id, business.id,
            events, 0, &event_count
        ) == MM_INVALID_INPUT,
        "Zero event capacity rejected"
    );

    /* -------------------------------------------------
       EVENT ITEM TESTS
       ------------------------------------------------- */

    /*
     * Re-fetch full history because the previous capacity
     * test only retrieved one event.
     */
    CHECK(
        finance_get_event_history(
            db, user.id, business.id,
            events, EVENT_CAPACITY, &event_count
        ) == MM_SUCCESS,
        "Full event history retrieved again"
    );

    newest_event_id = events[0].id;

    memset(items, 0, sizeof(items));

    CHECK(
        finance_get_event_items(
            db, user.id, business.id,
            newest_event_id,
            items, ITEM_CAPACITY, &item_count
        ) == MM_SUCCESS,
        "Event items retrieved"
    );

    CHECK(item_count == 1,
          "Targeted disruption has one product snapshot");

    CHECK(
        strcmp(items[0].product_name, "Tea") == 0,
        "Snapshot contains correct product"
    );

    CHECK(
        items[0].old_stock == 10 &&
        items[0].new_stock == 8,
        "Snapshot stock values are correct"
    );

    CHECK(
        items[0].product_id == tea.id,
        "Snapshot preserves product ID"
    );

    /* Item capacity test. */
    item_count = 99;

    CHECK(
        finance_get_event_items(
            db, user.id, business.id,
            newest_event_id,
            items, 1, &item_count
        ) == MM_SUCCESS,
        "Item capacity respected"
    );

    CHECK(item_count == 1,
          "One item returned for capacity one");

    /* Unauthorized event access. */
    item_count = 99;

    CHECK(
        finance_get_event_items(
            db, second_user.id, business.id,
            newest_event_id,
            items, ITEM_CAPACITY, &item_count
        ) == MM_NOT_FOUND,
        "Unauthorized event access rejected"
    );

    CHECK(item_count == 0,
          "Unauthorized event leaves count zero");

    /* Nonexistent event. */
    item_count = 99;

    CHECK(
        finance_get_event_items(
            db, user.id, business.id,
            999999,
            items, ITEM_CAPACITY, &item_count
        ) == MM_NOT_FOUND,
        "Nonexistent event rejected"
    );

    CHECK(item_count == 0,
          "Nonexistent event leaves count zero");

    /* Event belonging to a different business. */
    item_count = 99;

    CHECK(
        finance_get_event_items(
            db, user.id, second_business.id,
            newest_event_id,
            items, ITEM_CAPACITY, &item_count
        ) == MM_NOT_FOUND,
        "Cross-business event access rejected"
    );

    CHECK(item_count == 0,
          "Cross-business access leaves count zero");

    /* Invalid item capacity. */
    item_count = 99;

    CHECK(
        finance_get_event_items(
            db, user.id, business.id,
            newest_event_id,
            items, 0, &item_count
        ) == MM_INVALID_INPUT,
        "Zero item capacity rejected"
    );

    /* -------------------------------------------------
       EMPTY HISTORY TEST
       ------------------------------------------------- */

    {
        size_t empty_count = 99;

        CHECK(
            finance_get_event_history(
                db, second_user.id, second_business.id,
                events, EVENT_CAPACITY, &empty_count
            ) == MM_SUCCESS,
            "Empty event history retrieved successfully"
        );

        CHECK(empty_count == 0,
              "Empty event history returns zero count");
    }

    printf("\n[SUCCESS] ALL EVENT HISTORY TESTS PASSED\n");

    database_close(&db);

    return 0;
}