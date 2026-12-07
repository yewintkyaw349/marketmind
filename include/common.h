
/*
 * common.h - Shared constants and data structures for MarketMind
 */


#ifndef COMMON_H
#define COMMON_H

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdint.h>

#define APP_NAME "MarketMind"
#define APP_VERSION "1.0.0"

#define DATABASE_PATH "database/marketmind.db"
#define SCHEMA_PATH "database/schema.sql"

#define MAX_NAME_LENGTH 100
#define MAX_EMAIL_LENGTH 150

typedef enum {
    MM_SUCCESS = 0,
    MM_ERROR = -1,
    MM_DATABASE_ERROR = -2,
    MM_INVALID_INPUT = -3,
    MM_NOT_FOUND = -4
} MMStatus;

#endif
