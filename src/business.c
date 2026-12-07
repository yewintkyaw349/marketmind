#include "business.h"

#include <string.h>
#include <ctype.h>

static int valid_business_name(const char *name)
{
    if (name == NULL) {
        return 0;
    }

    size_t length = strlen(name);

    if (length == 0 || length >= MAX_NAME_LENGTH) {
        return 0;
    }

    /* Reject names containing only whitespace. */
    for (size_t i = 0; i < length; i++) {
        if (!isspace((unsigned char)name[i])) {
            return 1;
        }
    }

    return 0;
}

MMStatus business_create(
    sqlite3 *db,
    int owner_user_id,
    const char *name,
    int64_t starting_capital_cents,
    Business *new_business)
{
    if (db == NULL || owner_user_id <= 0 ||
        new_business == NULL ||
        !valid_business_name(name) ||
        starting_capital_cents < 0) {
        return MM_INVALID_INPUT;
    }

    const char *sql =
        "INSERT INTO businesses "
        "(owner_user_id, name, starting_capital_cents, current_capital_cents) "
        "VALUES (?, ?, ?, ?);";

    sqlite3_stmt *stmt = NULL;

    if (sqlite3_prepare_v2(db, sql, -1, &stmt, NULL) != SQLITE_OK) {
        return MM_DATABASE_ERROR;
    }

    sqlite3_bind_int(stmt, 1, owner_user_id);

    sqlite3_bind_text(
        stmt, 2, name, -1, SQLITE_TRANSIENT);

    sqlite3_bind_int64(
        stmt, 3, starting_capital_cents);

    sqlite3_bind_int64(
        stmt, 4, starting_capital_cents);

    int result = sqlite3_step(stmt);

    if (result == SQLITE_DONE) {
        new_business->id =
            (int)sqlite3_last_insert_rowid(db);

        new_business->owner_user_id = owner_user_id;

        snprintf(
            new_business->name,
            sizeof(new_business->name),
            "%s",
            name
        );

        new_business->starting_capital_cents =
            starting_capital_cents;

        new_business->current_capital_cents =
            starting_capital_cents;
    }

    sqlite3_finalize(stmt);

    if (result == SQLITE_DONE) {
        return MM_SUCCESS;
    }

    if (result == SQLITE_CONSTRAINT ||
        result == SQLITE_CONSTRAINT_UNIQUE) {
        return MM_INVALID_INPUT;
    }

    return MM_DATABASE_ERROR;
}

MMStatus business_get(
    sqlite3 *db,
    int owner_user_id,
    int business_id,
    Business *business)
{
    if (db == NULL || owner_user_id <= 0 ||
        business_id <= 0 || business == NULL) {
        return MM_INVALID_INPUT;
    }

    const char *sql =
        "SELECT id, owner_user_id, name, "
        "starting_capital_cents, current_capital_cents "
        "FROM businesses "
        "WHERE id = ? AND owner_user_id = ?;";

    sqlite3_stmt *stmt = NULL;

    if (sqlite3_prepare_v2(db, sql, -1, &stmt, NULL) != SQLITE_OK) {
        return MM_DATABASE_ERROR;
    }

    sqlite3_bind_int(stmt, 1, business_id);
    sqlite3_bind_int(stmt, 2, owner_user_id);

    int result = sqlite3_step(stmt);

    if (result == SQLITE_ROW) {
        business->id = sqlite3_column_int(stmt, 0);
        business->owner_user_id = sqlite3_column_int(stmt, 1);

        const unsigned char *name = sqlite3_column_text(stmt, 2);

        if (name == NULL) {
            sqlite3_finalize(stmt);
            return MM_DATABASE_ERROR;
        }

        snprintf(
            business->name,
            sizeof(business->name),
            "%s",
            name
        );

        business->starting_capital_cents =
            sqlite3_column_int64(stmt, 3);

        business->current_capital_cents =
            sqlite3_column_int64(stmt, 4);
    }

    sqlite3_finalize(stmt);

    if (result == SQLITE_ROW) {
        return MM_SUCCESS;
    }

    return result == SQLITE_DONE ? MM_NOT_FOUND : MM_DATABASE_ERROR;
}