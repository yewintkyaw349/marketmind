#ifndef BUSINESS_H
#define BUSINESS_H

#include "common.h"
#include <sqlite3.h>
#include <stdint.h>

typedef struct {
    int id;
    int owner_user_id;
    char name[MAX_NAME_LENGTH];
    int64_t starting_capital_cents;
    int64_t current_capital_cents;
} Business;

MMStatus business_create(
    sqlite3 *db,
    int owner_user_id,
    const char *name,
    int64_t starting_capital_cents,
    Business *new_business
);

MMStatus business_get(
    sqlite3 *db,
    int owner_user_id,
    int business_id,
    Business *business
);

#endif