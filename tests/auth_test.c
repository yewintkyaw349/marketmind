#include <stdio.h>
#include <string.h>

#include "database.h"
#include "auth.h"

int main(void)
{
    sqlite3 *db = NULL;
    User user;

    if (database_open(&db, DATABASE_PATH) != MM_SUCCESS) {
        return 1;
    }

    MMStatus result = auth_register(
        db,
        "testuser01",
        "testuser01@marketmind.local",
        "MarketMind-Test-Password-123!",
        &user
    );

    if (result == MM_SUCCESS) {
        printf("[SUCCESS] User registered.\n");
        printf("User ID: %d\n", user.id);
        printf("Username: %s\n", user.username);
        printf("Email: %s\n", user.email);
    } else {
        printf("[ERROR] Registration failed: %d\n", result);
    }

    database_close(&db);

    return result == MM_SUCCESS ? 0 : 1;
}