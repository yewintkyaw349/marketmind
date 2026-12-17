
#include "business.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <ctype.h>

/*
 * Return the number of minor-unit decimal places
 * for currencies supported by MarketMind.
 *
 * THB = 2 (satang)
 * USD = 2 (cents)
 * EUR = 2 (cents)
 * GBP = 2 (pence)
 * NPR = 2 (paisa)
 * JPY = 0 (no fractional minor unit)
 * KWD = 3 (fils)
 */
static int currency_minor_digits(const char *currency_code)
{
    if (currency_code == NULL) {
        return -1;
    }

    if (strcmp(currency_code, "THB") == 0 ||
        strcmp(currency_code, "USD") == 0 ||
        strcmp(currency_code, "EUR") == 0 ||
        strcmp(currency_code, "GBP") == 0 ||
        strcmp(currency_code, "NPR") == 0) {
        return 2;
    }

    if (strcmp(currency_code, "JPY") == 0) {
        return 0;
    }

    if (strcmp(currency_code, "KWD") == 0) {
        return 3;
    }

    return -1;
}

static int valid_business_name(const char *name)
{
    if (name == NULL) {
        return 0;
    }

    size_t length = strlen(name);

    if (length == 0 || length >= MAX_NAME_LENGTH) {
        return 0;
    }

    for (size_t i = 0; i < length; i++) {
        if (!isspace((unsigned char)name[i])) {
            return 1;
        }
    }

    return 0;
}

/*
 * Create a business with a selected currency.
 */
MMStatus business_create_with_currency(
    sqlite3 *db,
    int owner_user_id,
    const char *name,
    int64_t starting_capital_minor_units,
    const char *currency_code,
    Business *new_business
) {
    if (db == NULL ||
        owner_user_id <= 0 ||
        new_business == NULL ||
        !valid_business_name(name) ||
        starting_capital_minor_units < 0 ||
        currency_code == NULL ||
        strlen(currency_code) != 3) {
        return MM_INVALID_INPUT;
    }

    int digits = currency_minor_digits(currency_code);

    if (digits < 0) {
        return MM_INVALID_INPUT;
    }

    const char *sql =
        "INSERT INTO businesses "
        "(owner_user_id, name, "
        "starting_capital_minor_units, "
        "current_capital_minor_units, "
        "currency_code, minor_unit_digits) "
        "VALUES (?, ?, ?, ?, ?, ?);";

    sqlite3_stmt *stmt = NULL;

    if (sqlite3_prepare_v2(
            db, sql, -1, &stmt, NULL) != SQLITE_OK) {
        return MM_DATABASE_ERROR;
    }

    sqlite3_bind_int(stmt, 1, owner_user_id);

    sqlite3_bind_text(
        stmt, 2, name, -1, SQLITE_TRANSIENT
    );

    sqlite3_bind_int64(
        stmt, 3, starting_capital_minor_units
    );

    sqlite3_bind_int64(
        stmt, 4, starting_capital_minor_units
    );

    sqlite3_bind_text(
        stmt, 5, currency_code, -1, SQLITE_TRANSIENT
    );

    sqlite3_bind_int(stmt, 6, digits);

    int result = sqlite3_step(stmt);
    int extended_result = sqlite3_extended_errcode(db);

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

        new_business->starting_capital_minor_units =
            starting_capital_minor_units;

        new_business->current_capital_minor_units =
            starting_capital_minor_units;

        snprintf(
            new_business->currency_code,
            sizeof(new_business->currency_code),
            "%s",
            currency_code
        );

        new_business->minor_unit_digits = digits;
    }

    sqlite3_finalize(stmt);

    if (result == SQLITE_DONE) {
        return MM_SUCCESS;
    }

    if (extended_result == SQLITE_CONSTRAINT_UNIQUE ||
        extended_result == SQLITE_CONSTRAINT_PRIMARYKEY) {
        return MM_INVALID_INPUT;
    }

    if (extended_result == SQLITE_CONSTRAINT_FOREIGNKEY) {
        return MM_NOT_FOUND;
    }

    return MM_DATABASE_ERROR;
}

/*
 * Create a business using THB by default.
 */
MMStatus business_create(
    sqlite3 *db,
    int owner_user_id,
    const char *name,
    int64_t starting_capital_minor_units,
    Business *new_business
) {
    return business_create_with_currency(
        db,
        owner_user_id,
        name,
        starting_capital_minor_units,
        DEFAULT_CURRENCY,
        new_business
    );
}

/*
 * Retrieve a business belonging to a specific user.
 */
MMStatus business_get(
    sqlite3 *db,
    int owner_user_id,
    int business_id,
    Business *business
) {
    if (db == NULL ||
        owner_user_id <= 0 ||
        business_id <= 0 ||
        business == NULL) {
        return MM_INVALID_INPUT;
    }

    const char *sql =
        "SELECT id, owner_user_id, name, "
        "starting_capital_minor_units, "
        "current_capital_minor_units, "
        "currency_code, minor_unit_digits "
        "FROM businesses "
        "WHERE id = ? AND owner_user_id = ?;";

    sqlite3_stmt *stmt = NULL;

    if (sqlite3_prepare_v2(
            db, sql, -1, &stmt, NULL) != SQLITE_OK) {
        return MM_DATABASE_ERROR;
    }

    sqlite3_bind_int(stmt, 1, business_id);
    sqlite3_bind_int(stmt, 2, owner_user_id);

    int result = sqlite3_step(stmt);

    if (result == SQLITE_ROW) {
        const unsigned char *name =
            sqlite3_column_text(stmt, 2);

        const unsigned char *currency =
            sqlite3_column_text(stmt, 5);

        if (name == NULL || currency == NULL) {
            sqlite3_finalize(stmt);
            return MM_DATABASE_ERROR;
        }

        business->id = sqlite3_column_int(stmt, 0);
        business->owner_user_id = sqlite3_column_int(stmt, 1);

        snprintf(
            business->name,
            sizeof(business->name),
            "%s",
            name
        );

        business->starting_capital_minor_units =
            sqlite3_column_int64(stmt, 3);

        business->current_capital_minor_units =
            sqlite3_column_int64(stmt, 4);

        snprintf(
            business->currency_code,
            sizeof(business->currency_code),
            "%s",
            currency
        );

        business->minor_unit_digits =
            sqlite3_column_int(stmt, 6);
    }

    sqlite3_finalize(stmt);

    if (result == SQLITE_ROW) {
        return MM_SUCCESS;
    }

    return result == SQLITE_DONE
        ? MM_NOT_FOUND
        : MM_DATABASE_ERROR;
}
/*
 * Retrieve all businesses belonging to a specific user.
 */
MMStatus business_list(
    sqlite3 *db,
    int owner_user_id,
    Business *businesses,
    size_t capacity,
    size_t *count
) {
    if (db == NULL ||
        owner_user_id <= 0 ||
        businesses == NULL ||
        capacity == 0 ||
        count == NULL) {
        return MM_INVALID_INPUT;
    }

    *count = 0;

    const char *sql =
        "SELECT id, owner_user_id, name, "
        "starting_capital_minor_units, "
        "current_capital_minor_units, "
        "currency_code, minor_unit_digits "
        "FROM businesses "
        "WHERE owner_user_id = ? "
        "ORDER BY id ASC;";

    sqlite3_stmt *stmt = NULL;

    if (sqlite3_prepare_v2(
            db, sql, -1, &stmt, NULL) != SQLITE_OK) {
        return MM_DATABASE_ERROR;
    }

    sqlite3_bind_int(stmt, 1, owner_user_id);

    int result;

    while ((result = sqlite3_step(stmt)) == SQLITE_ROW) {
        if (*count >= capacity) {
            sqlite3_finalize(stmt);
            return MM_ERROR;
        }

        Business *business = &businesses[*count];

        const unsigned char *name =
            sqlite3_column_text(stmt, 2);

        const unsigned char *currency =
            sqlite3_column_text(stmt, 5);

        if (name == NULL || currency == NULL) {
            sqlite3_finalize(stmt);
            return MM_DATABASE_ERROR;
        }

        business->id = sqlite3_column_int(stmt, 0);
        business->owner_user_id = sqlite3_column_int(stmt, 1);

        snprintf(
            business->name,
            sizeof(business->name),
            "%s",
            name
        );

        business->starting_capital_minor_units =
            sqlite3_column_int64(stmt, 3);

        business->current_capital_minor_units =
            sqlite3_column_int64(stmt, 4);

        snprintf(
            business->currency_code,
            sizeof(business->currency_code),
            "%s",
            currency
        );

        business->minor_unit_digits =
            sqlite3_column_int(stmt, 6);

        (*count)++;
    }

    sqlite3_finalize(stmt);

    return result == SQLITE_DONE
        ? MM_SUCCESS
        : MM_DATABASE_ERROR;
}
