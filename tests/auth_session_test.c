#include <stdio.h>
#include <string.h>
#include <sodium.h>

#include "database.h"
#include "auth.h"

int main(void)
{
    sqlite3 *db = NULL;
    User user;
    User session_user;

    char token[SESSION_TOKEN_HEX_LENGTH];

    if (sodium_init() < 0) {
        printf("[ERROR] Libsodium initialization failed.\n");
        return 1;
    }

    if (database_open(&db, DATABASE_PATH) != MM_SUCCESS) {
        return 1;
    }

    printf("\n===== MARKETMIND AUTH TEST =====\n");

    /* 1. Login */
    if (auth_login(
            db,
            "testuser01",
            "MarketMind-Test-Password-123!",
            &user) != MM_SUCCESS) {
        printf("[FAIL] Login failed.\n");
        database_close(&db);
        return 1;
    }

    printf("[PASS] Login successful: %s\n", user.username);

    /* 2. Create session */
    if (auth_create_session(
            db,
            user.id,
            token,
            sizeof(token)) != MM_SUCCESS) {
        printf("[FAIL] Session creation failed.\n");
        database_close(&db);
        return 1;
    }

    printf("[PASS] Session created.\n");

    /* 3. Validate session */
    if (auth_validate_session(
            db,
            token,
            &session_user) != MM_SUCCESS) {
        printf("[FAIL] Session validation failed.\n");
        auth_logout(db, token);
        database_close(&db);
        return 1;
    }

    printf("[PASS] Session validated for: %s\n",
           session_user.username);

    /* 4. Logout */
    if (auth_logout(db, token) != MM_SUCCESS) {
        printf("[FAIL] Logout failed.\n");
        database_close(&db);
        return 1;
    }

    printf("[PASS] Logout successful.\n");

    /* 5. Verify revoked session is rejected */
    if (auth_validate_session(
            db,
            token,
            &session_user) == MM_SUCCESS) {
        printf("[FAIL] Revoked session was accepted!\n");
        database_close(&db);
        return 1;
    }

    printf("[PASS] Revoked session rejected.\n");

    sodium_memzero(token, sizeof(token));

    printf("\n===== ALL AUTH TESTS PASSED =====\n");

    database_close(&db);

    return 0;
}