
#include "auth.h"

#include <sodium.h>
#include <string.h>
#include <ctype.h>
#include <stdio.h>
#include <time.h>
#include <stdint.h>

/* =========================================================
   INPUT VALIDATION
   ========================================================= */

static int valid_username(const char *username)
{
    size_t length = strlen(username);

    if (length < 3 || length >= MAX_NAME_LENGTH) {
        return 0;
    }

    for (size_t i = 0; i < length; i++) {
        if (!isalnum((unsigned char)username[i]) &&
            username[i] != '_') {
            return 0;
        }
    }

    return 1;
}

static int valid_email(const char *email)
{
    size_t length = strlen(email);

    if (length < 5 || length >= MAX_EMAIL_LENGTH) {
        return 0;
    }

    const char *at = strchr(email, '@');

    if (at == NULL || at == email ||
        strchr(at + 1, '@') != NULL) {
        return 0;
    }

    const char *dot = strchr(at + 1, '.');

    return dot != NULL && dot > at + 1 && dot[1] != '\0';
}

/* =========================================================
   USER REGISTRATION
   ========================================================= */

MMStatus auth_register(
    sqlite3 *db,
    const char *username,
    const char *email,
    const char *password,
    User *new_user)
{
    if (db == NULL || username == NULL ||
        email == NULL || password == NULL ||
        new_user == NULL) {
        return MM_INVALID_INPUT;
    }

    if (!valid_username(username) || !valid_email(email)) {
        return MM_INVALID_INPUT;
    }

    size_t password_length = strlen(password);

    if (password_length < 12 || password_length > 128) {
        return MM_INVALID_INPUT;
    }

    if (sodium_init() < 0) {
        return MM_ERROR;
    }

    char password_hash[crypto_pwhash_STRBYTES];

    if (crypto_pwhash_str(
            password_hash,
            password,
            password_length,
            crypto_pwhash_OPSLIMIT_INTERACTIVE,
            crypto_pwhash_MEMLIMIT_INTERACTIVE
        ) != 0) {
        return MM_ERROR;
    }

    const char *sql =
        "INSERT INTO users (username, email, password_hash) "
        "VALUES (?, ?, ?);";

    sqlite3_stmt *statement = NULL;

    if (sqlite3_prepare_v2(
            db, sql, -1, &statement, NULL) != SQLITE_OK) {
        sodium_memzero(password_hash, sizeof(password_hash));
        return MM_DATABASE_ERROR;
    }

    sqlite3_bind_text(
        statement, 1, username, -1, SQLITE_TRANSIENT);

    sqlite3_bind_text(
        statement, 2, email, -1, SQLITE_TRANSIENT);

    sqlite3_bind_text(
        statement, 3, password_hash, -1, SQLITE_TRANSIENT);

    int result = sqlite3_step(statement);

    if (result == SQLITE_DONE) {
        new_user->id = (int)sqlite3_last_insert_rowid(db);

        snprintf(
            new_user->username,
            sizeof(new_user->username),
            "%s",
            username
        );

        snprintf(
            new_user->email,
            sizeof(new_user->email),
            "%s",
            email
        );
    }

    sqlite3_finalize(statement);

    sodium_memzero(password_hash, sizeof(password_hash));

    if (result == SQLITE_DONE) {
        return MM_SUCCESS;
    }

    if (result == SQLITE_CONSTRAINT ||
        result == SQLITE_CONSTRAINT_UNIQUE) {
        return MM_INVALID_INPUT;
    }

    return MM_DATABASE_ERROR;
}

/* =========================================================
   USER LOGIN
   ========================================================= */

MMStatus auth_login(
    sqlite3 *db,
    const char *username,
    const char *password,
    User *user)
{
    if (db == NULL || username == NULL ||
        password == NULL || user == NULL) {
        return MM_INVALID_INPUT;
    }

    size_t password_length = strlen(password);

    if (password_length == 0 || password_length > 128) {
        return MM_INVALID_INPUT;
    }

    if (sodium_init() < 0) {
        return MM_ERROR;
    }

    const char *sql =
        "SELECT id, username, email, password_hash "
        "FROM users WHERE username = ?;";

    sqlite3_stmt *stmt = NULL;

    if (sqlite3_prepare_v2(
            db, sql, -1, &stmt, NULL) != SQLITE_OK) {
        return MM_DATABASE_ERROR;
    }

    sqlite3_bind_text(
        stmt, 1, username, -1, SQLITE_TRANSIENT);

    int result = sqlite3_step(stmt);

    if (result != SQLITE_ROW) {
        sqlite3_finalize(stmt);

        return result == SQLITE_DONE
            ? MM_INVALID_INPUT
            : MM_DATABASE_ERROR;
    }

    int id = sqlite3_column_int(stmt, 0);

    const unsigned char *stored_username =
        sqlite3_column_text(stmt, 1);

    const unsigned char *stored_email =
        sqlite3_column_text(stmt, 2);

    const unsigned char *stored_hash =
        sqlite3_column_text(stmt, 3);

    if (stored_username == NULL ||
        stored_email == NULL ||
        stored_hash == NULL) {
        sqlite3_finalize(stmt);
        return MM_DATABASE_ERROR;
    }

    char username_copy[MAX_NAME_LENGTH];
    char email_copy[MAX_EMAIL_LENGTH];
    char hash_copy[crypto_pwhash_STRBYTES];

    snprintf(
        username_copy,
        sizeof(username_copy),
        "%s",
        stored_username
    );

    snprintf(
        email_copy,
        sizeof(email_copy),
        "%s",
        stored_email
    );

    snprintf(
        hash_copy,
        sizeof(hash_copy),
        "%s",
        stored_hash
    );

    sqlite3_finalize(stmt);

    if (crypto_pwhash_str_verify(
            hash_copy,
            password,
            password_length) != 0) {

        sodium_memzero(hash_copy, sizeof(hash_copy));

        return MM_INVALID_INPUT;
    }

    sodium_memzero(hash_copy, sizeof(hash_copy));

    user->id = id;

    snprintf(
        user->username,
        sizeof(user->username),
        "%s",
        username_copy
    );

    snprintf(
        user->email,
        sizeof(user->email),
        "%s",
        email_copy
    );

    return MM_SUCCESS;
}

/* =========================================================
   CREATE SECURE SESSION
   ========================================================= */

MMStatus auth_create_session(
    sqlite3 *db,
    int user_id,
    char *token,
    size_t token_size)
{
    if (db == NULL || user_id <= 0 ||
        token == NULL ||
        token_size < SESSION_TOKEN_HEX_LENGTH) {
        return MM_INVALID_INPUT;
    }

    if (sodium_init() < 0) {
        return MM_ERROR;
    }

    unsigned char random_token[SESSION_TOKEN_BYTES];

    unsigned char token_hash[crypto_hash_sha256_BYTES];

    randombytes_buf(
        random_token,
        sizeof(random_token)
    );

    sodium_bin2hex(
        token,
        token_size,
        random_token,
        sizeof(random_token)
    );

    crypto_hash_sha256(
        token_hash,
        random_token,
        sizeof(random_token)
    );

    const char *sql =
        "INSERT INTO sessions (user_id, token_hash, expires_at) "
        "VALUES (?, ?, ?);";

    sqlite3_stmt *stmt = NULL;

    if (sqlite3_prepare_v2(
            db, sql, -1, &stmt, NULL) != SQLITE_OK) {

        sodium_memzero(token, token_size);
        sodium_memzero(random_token, sizeof(random_token));
        sodium_memzero(token_hash, sizeof(token_hash));

        return MM_DATABASE_ERROR;
    }

    sqlite3_bind_int(stmt, 1, user_id);

    sqlite3_bind_blob(
        stmt,
        2,
        token_hash,
        sizeof(token_hash),
        SQLITE_TRANSIENT
    );

    sqlite3_bind_int64(
        stmt,
        3,
        (sqlite3_int64)time(NULL) + SESSION_DURATION_SECONDS
    );

    int result = sqlite3_step(stmt);

    sqlite3_finalize(stmt);

    sodium_memzero(random_token, sizeof(random_token));
    sodium_memzero(token_hash, sizeof(token_hash));

    if (result != SQLITE_DONE) {
        sodium_memzero(token, token_size);
        return MM_DATABASE_ERROR;
    }

    return MM_SUCCESS;
}

/* =========================================================
   VALIDATE SESSION
   ========================================================= */

MMStatus auth_validate_session(
    sqlite3 *db,
    const char *token,
    User *user)
{
    if (db == NULL || token == NULL || user == NULL ||
        strlen(token) != SESSION_TOKEN_BYTES * 2) {
        return MM_INVALID_INPUT;
    }

    if (sodium_init() < 0) {
        return MM_ERROR;
    }

    unsigned char raw_token[SESSION_TOKEN_BYTES];

    size_t decoded_length = 0;

    if (sodium_hex2bin(
            raw_token,
            sizeof(raw_token),
            token,
            strlen(token),
            NULL,
            &decoded_length,
            NULL) != 0 ||
        decoded_length != SESSION_TOKEN_BYTES) {

        return MM_INVALID_INPUT;
    }

    unsigned char token_hash[crypto_hash_sha256_BYTES];

    crypto_hash_sha256(
        token_hash,
        raw_token,
        sizeof(raw_token)
    );

    sodium_memzero(raw_token, sizeof(raw_token));

    const char *sql =
        "SELECT u.id, u.username, u.email "
        "FROM sessions s "
        "JOIN users u ON u.id = s.user_id "
        "WHERE s.token_hash = ? "
        "AND s.revoked_at IS NULL "
        "AND s.expires_at > ?;";

    sqlite3_stmt *stmt = NULL;

    if (sqlite3_prepare_v2(
            db, sql, -1, &stmt, NULL) != SQLITE_OK) {

        sodium_memzero(token_hash, sizeof(token_hash));

        return MM_DATABASE_ERROR;
    }

    sqlite3_bind_blob(
        stmt,
        1,
        token_hash,
        sizeof(token_hash),
        SQLITE_TRANSIENT
    );

    sqlite3_bind_int64(
        stmt,
        2,
        (sqlite3_int64)time(NULL)
    );

    sodium_memzero(token_hash, sizeof(token_hash));

    int result = sqlite3_step(stmt);

    if (result == SQLITE_ROW) {
        const unsigned char *username =
            sqlite3_column_text(stmt, 1);

        const unsigned char *email =
            sqlite3_column_text(stmt, 2);

        if (username == NULL || email == NULL) {
            sqlite3_finalize(stmt);
            return MM_DATABASE_ERROR;
        }

        user->id = sqlite3_column_int(stmt, 0);

        snprintf(
            user->username,
            sizeof(user->username),
            "%s",
            username
        );

        snprintf(
            user->email,
            sizeof(user->email),
            "%s",
            email
        );
    }

    sqlite3_finalize(stmt);

    if (result == SQLITE_ROW) {
        return MM_SUCCESS;
    }

    return result == SQLITE_DONE
        ? MM_INVALID_INPUT
        : MM_DATABASE_ERROR;
}

/* =========================================================
   LOGOUT / REVOKE SESSION
   ========================================================= */

MMStatus auth_logout(
    sqlite3 *db,
    const char *token)
{
    if (db == NULL || token == NULL ||
        strlen(token) != SESSION_TOKEN_BYTES * 2) {
        return MM_INVALID_INPUT;
    }

    if (sodium_init() < 0) {
        return MM_ERROR;
    }

    unsigned char raw_token[SESSION_TOKEN_BYTES];

    size_t decoded_length = 0;

    if (sodium_hex2bin(
            raw_token,
            sizeof(raw_token),
            token,
            strlen(token),
            NULL,
            &decoded_length,
            NULL) != 0 ||
        decoded_length != SESSION_TOKEN_BYTES) {

        return MM_INVALID_INPUT;
    }

    unsigned char token_hash[crypto_hash_sha256_BYTES];

    crypto_hash_sha256(
        token_hash,
        raw_token,
        sizeof(raw_token)
    );

    sodium_memzero(raw_token, sizeof(raw_token));

    const char *sql =
        "UPDATE sessions SET revoked_at = ? "
        "WHERE token_hash = ? AND revoked_at IS NULL;";

    sqlite3_stmt *stmt = NULL;

    if (sqlite3_prepare_v2(
            db, sql, -1, &stmt, NULL) != SQLITE_OK) {

        sodium_memzero(token_hash, sizeof(token_hash));

        return MM_DATABASE_ERROR;
    }

    sqlite3_bind_int64(
        stmt,
        1,
        (sqlite3_int64)time(NULL)
    );

    sqlite3_bind_blob(
        stmt,
        2,
        token_hash,
        sizeof(token_hash),
        SQLITE_TRANSIENT
    );

    sodium_memzero(token_hash, sizeof(token_hash));

    int result = sqlite3_step(stmt);

    int changed = sqlite3_changes(db);

    sqlite3_finalize(stmt);

    if (result != SQLITE_DONE) {
        return MM_DATABASE_ERROR;
    }

    return changed == 1
        ? MM_SUCCESS
        : MM_NOT_FOUND;
}
