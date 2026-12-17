#ifndef AUTH_H
#define AUTH_H

#include "common.h"
#include <sqlite3.h>

#define SESSION_TOKEN_BYTES 32
#define SESSION_TOKEN_HEX_LENGTH 65

#define SESSION_DURATION_SECONDS (7 * 24 * 60 * 60)

typedef struct {
    int id;
    char username[MAX_NAME_LENGTH];
    char email[MAX_EMAIL_LENGTH];
} User;

MMStatus auth_register(
    sqlite3 *db,
    const char *username,
    const char *email,
    const char *password,
    User *new_user
);

MMStatus auth_login(
    sqlite3 *db,
    const char *username,
    const char *password,
    User *user
);

MMStatus auth_create_session(
    sqlite3 *db,
    int user_id,
    char *token,
    size_t token_size
);

MMStatus auth_validate_session(
    sqlite3 *db,
    const char *token,
    User *user
);

MMStatus auth_logout(
    sqlite3 *db,
    const char *token
);

#endif