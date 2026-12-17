
#ifndef DATABASE_H
#define DATABASE_H

#include <sqlite3.h>
#include "common.h"

/*
 * Opens a database connection.
 */
MMStatus database_open(sqlite3 **db, const char *path);

/*
 * Executes the SQL schema file.
 */
MMStatus database_initialize(sqlite3 *db, const char *schema_path);

/*
 * Safely closes the database connection.
 */
void database_close(sqlite3 **db);

#endif
