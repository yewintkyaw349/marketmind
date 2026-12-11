
#ifndef BUSINESS_H
#define BUSINESS_H

#include "common.h"
#include <sqlite3.h>
#include <stdint.h>

#define CURRENCY_CODE_LENGTH 4
#define DEFAULT_CURRENCY "THB"

typedef struct {
    int id;
    int owner_user_id;
    char name[MAX_NAME_LENGTH];

    int64_t starting_capital_minor_units;
    int64_t current_capital_minor_units;

    char currency_code[CURRENCY_CODE_LENGTH];
    int minor_unit_digits;
} Business;

/*
 * Create a business using the default currency (THB).
 */
MMStatus business_create(
    sqlite3 *db,
    int owner_user_id,
    const char *name,
    int64_t starting_capital_minor_units,
    Business *new_business
);

/*
 * Create a business using an explicitly selected currency.
 */
MMStatus business_create_with_currency(
    sqlite3 *db,
    int owner_user_id,
    const char *name,
    int64_t starting_capital_minor_units,
    const char *currency_code,
    Business *new_business
);

/*
 * Retrieve a business belonging to a specific user.
 */
MMStatus business_get(
    sqlite3 *db,
    int owner_user_id,
    int business_id,
    Business *business
);

/*
 * List businesses belonging to a specific user.
 */
MMStatus business_list(
    sqlite3 *db,
    int owner_user_id,
    Business *businesses,
    size_t capacity,
    size_t *count
);

#endif
