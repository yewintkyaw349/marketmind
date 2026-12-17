
/*
 * main.c - MarketMind entry point
 * Module owner: Khubi Pradhan (69070503493)
 */


#include "common.h"
#include "database.h"

int main(void)
{
    sqlite3 *db = NULL;

    printf("\n");
    printf("====================================\n");
    printf("       MARKETMIND FOUNDATION\n");
    printf("====================================\n\n");

    /* 1. Connect to database */
    if (database_open(&db, DATABASE_PATH) != MM_SUCCESS) {
        return EXIT_FAILURE;
    }

    /* 2. Initialize database tables */
    if (database_initialize(db, SCHEMA_PATH) != MM_SUCCESS) {
        database_close(&db);
        return EXIT_FAILURE;
    }

    sqlite3_stmt *stmt = NULL;

    /* 3. Insert a foundation test user */
    const char *insert_user =
        "INSERT OR IGNORE INTO users "
        "(username, email, password_hash) "
        "VALUES (?, ?, ?);";

    if (sqlite3_prepare_v2(db, insert_user, -1, &stmt, NULL)
        != SQLITE_OK) {
        fprintf(stderr, "User preparation failed: %s\n",
                sqlite3_errmsg(db));
        database_close(&db);
        return EXIT_FAILURE;
    }

    sqlite3_bind_text(stmt, 1, "foundation_demo", -1, SQLITE_STATIC);
    sqlite3_bind_text(stmt, 2, "foundation@marketmind.local",
                      -1, SQLITE_STATIC);
    sqlite3_bind_text(stmt, 3, "TEST_ONLY_NOT_A_REAL_PASSWORD_HASH",
                      -1, SQLITE_STATIC);

    if (sqlite3_step(stmt) != SQLITE_DONE) {
        fprintf(stderr, "User insertion failed: %s\n",
                sqlite3_errmsg(db));
        sqlite3_finalize(stmt);
        database_close(&db);
        return EXIT_FAILURE;
    }

    sqlite3_finalize(stmt);

    printf("[OK] Test user stored.\n");

    /* 4. Insert a test business */
    const char *insert_business =
        "INSERT OR IGNORE INTO businesses "
        "(owner_user_id, name, starting_capital_minor_units, "
        "current_capital_minor_units) "
        "SELECT id, ?, ?, ? FROM users WHERE email = ?;";

    if (sqlite3_prepare_v2(db, insert_business, -1, &stmt, NULL)
        != SQLITE_OK) {
        fprintf(stderr, "Business preparation failed: %s\n",
                sqlite3_errmsg(db));
        database_close(&db);
        return EXIT_FAILURE;
    }

    sqlite3_bind_text(stmt, 1, "Foundation Demo Store",
                      -1, SQLITE_STATIC);
    sqlite3_bind_int64(stmt, 2, 1000000);
    sqlite3_bind_int64(stmt, 3, 1000000);
    sqlite3_bind_text(stmt, 4, "foundation@marketmind.local",
                      -1, SQLITE_STATIC);

    if (sqlite3_step(stmt) != SQLITE_DONE) {
        fprintf(stderr, "Business insertion failed: %s\n",
                sqlite3_errmsg(db));
        sqlite3_finalize(stmt);
        database_close(&db);
        return EXIT_FAILURE;
    }

    sqlite3_finalize(stmt);

    printf("[OK] Test business stored.\n");

    /* 5. Retrieve the stored business and its owner */
    const char *select_business =
        "SELECT u.username, b.name, "
        "b.starting_capital_minor_units, b.current_capital_minor_units "
        "FROM businesses b "
        "JOIN users u ON b.owner_user_id = u.id "
        "WHERE u.email = ? AND b.name = ?;";

    if (sqlite3_prepare_v2(db, select_business, -1, &stmt, NULL)
        != SQLITE_OK) {
        fprintf(stderr, "Retrieval preparation failed: %s\n",
                sqlite3_errmsg(db));
        database_close(&db);
        return EXIT_FAILURE;
    }

    sqlite3_bind_text(stmt, 1, "foundation@marketmind.local",
                      -1, SQLITE_STATIC);
    sqlite3_bind_text(stmt, 2, "Foundation Demo Store",
                      -1, SQLITE_STATIC);

    if (sqlite3_step(stmt) == SQLITE_ROW) {

        printf("\n");
        printf("========== DATABASE TEST ==========\n");

        printf("Owner: %s\n",
               sqlite3_column_text(stmt, 0));

        printf("Business: %s\n",
               sqlite3_column_text(stmt, 1));

        printf("Starting Capital: %.2f\n",
               sqlite3_column_int64(stmt, 2) / 100.0);

        printf("Current Capital: %.2f\n",
               sqlite3_column_int64(stmt, 3) / 100.0);

        printf("===================================\n");

        printf("\n[SUCCESS] Data retrieved from SQLite!\n");
    }
    else {
        fprintf(stderr, "Could not retrieve test business.\n");
        sqlite3_finalize(stmt);
        database_close(&db);
        return EXIT_FAILURE;
    }

    sqlite3_finalize(stmt);

    /* 6. Close database */
    database_close(&db);

    return EXIT_SUCCESS;
}
