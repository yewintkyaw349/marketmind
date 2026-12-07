
#include "database.h"

#include <stdio.h>
#include <stdlib.h>

MMStatus database_open(sqlite3 **db, const char *path)
{
    if (db == NULL || path == NULL) {
        return MM_INVALID_INPUT;
    }

    *db = NULL;

    int result = sqlite3_open(path, db);

    if (result != SQLITE_OK) {
        fprintf(stderr, "Database connection failed: %s\n",
                *db ? sqlite3_errmsg(*db) : "Unknown error");

        if (*db != NULL) {
            sqlite3_close(*db);
            *db = NULL;
        }

        return MM_DATABASE_ERROR;
    }

    sqlite3_busy_timeout(*db, 5000);

    char *error_message = NULL;

    result = sqlite3_exec(
        *db,
        "PRAGMA foreign_keys = ON;",
        NULL,
        NULL,
        &error_message
    );

    if (result != SQLITE_OK) {
        fprintf(stderr, "Foreign key setup failed: %s\n",
                error_message ? error_message : "Unknown error");

        sqlite3_free(error_message);
        database_close(db);

        return MM_DATABASE_ERROR;
    }

    printf("[OK] Database connected.\n");

    return MM_SUCCESS;
}

MMStatus database_initialize(sqlite3 *db, const char *schema_path)
{
    if (db == NULL || schema_path == NULL) {
        return MM_INVALID_INPUT;
    }

    FILE *file = fopen(schema_path, "rb");

    if (file == NULL) {
        fprintf(stderr, "Cannot open schema file: %s\n", schema_path);
        return MM_ERROR;
    }

    if (fseek(file, 0, SEEK_END) != 0) {
        fclose(file);
        return MM_ERROR;
    }

    long file_size = ftell(file);

    if (file_size < 0 || fseek(file, 0, SEEK_SET) != 0) {
        fclose(file);
        return MM_ERROR;
    }

    char *sql = malloc((size_t)file_size + 1);

    if (sql == NULL) {
        fclose(file);
        return MM_ERROR;
    }

    size_t bytes_read = fread(sql, 1, (size_t)file_size, file);

    fclose(file);

    if (bytes_read != (size_t)file_size) {
        free(sql);
        return MM_ERROR;
    }

    sql[bytes_read] = '\0';

    char *error_message = NULL;

    int result = sqlite3_exec(
        db,
        sql,
        NULL,
        NULL,
        &error_message
    );

    if (result != SQLITE_OK) {
        fprintf(stderr, "Schema initialization failed: %s\n",
                error_message ? error_message : "Unknown error");

        sqlite3_free(error_message);
        free(sql);

        return MM_DATABASE_ERROR;
    }

    free(sql);

    printf("[OK] Database schema initialized.\n");

    return MM_SUCCESS;
}

void database_close(sqlite3 **db)
{
    if (db != NULL && *db != NULL) {
        sqlite3_close(*db);
        *db = NULL;

        printf("[OK] Database connection closed.\n");
    }
}
