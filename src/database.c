
#include "database.h"

#include <stdio.h>
#include <stdlib.h>

static MMStatus execute_sql(sqlite3 *db, const char *sql)
{
    char *error_message = NULL;

    int result = sqlite3_exec(db, sql, NULL, NULL, &error_message);

    if (result != SQLITE_OK) {
        fprintf(stderr, "SQL error: %s\n",
                error_message ? error_message : "Unknown error");

        sqlite3_free(error_message);
        return MM_DATABASE_ERROR;
    }

    return MM_SUCCESS;
}

static char *read_file(const char *path)
{
    FILE *file = fopen(path, "rb");

    if (file == NULL) {
        fprintf(stderr, "Cannot open file: %s\n", path);
        return NULL;
    }

    if (fseek(file, 0, SEEK_END) != 0) {
        fclose(file);
        return NULL;
    }

    long size = ftell(file);

    if (size < 0 || fseek(file, 0, SEEK_SET) != 0) {
        fclose(file);
        return NULL;
    }

    char *buffer = malloc((size_t)size + 1);

    if (buffer == NULL) {
        fclose(file);
        return NULL;
    }

    size_t bytes_read = fread(buffer, 1, (size_t)size, file);
    fclose(file);

    if (bytes_read != (size_t)size) {
        free(buffer);
        return NULL;
    }

    buffer[bytes_read] = '\0';
    return buffer;
}

static int get_database_version(sqlite3 *db)
{
    sqlite3_stmt *statement = NULL;

    int result = sqlite3_prepare_v2(
        db,
        "PRAGMA user_version;",
        -1,
        &statement,
        NULL
    );

    if (result != SQLITE_OK) {
        return -1;
    }

    int version = -1;

    if (sqlite3_step(statement) == SQLITE_ROW) {
        version = sqlite3_column_int(statement, 0);
    }

    sqlite3_finalize(statement);
    return version;
}

static MMStatus apply_migration(
    sqlite3 *db,
    int version,
    const char *sql
)
{
    if (execute_sql(db, "BEGIN IMMEDIATE;") != MM_SUCCESS) {
        return MM_DATABASE_ERROR;
    }

    if (execute_sql(db, sql) != MM_SUCCESS) {
        execute_sql(db, "ROLLBACK;");
        return MM_DATABASE_ERROR;
    }

    char version_sql[64];

    snprintf(
        version_sql,
        sizeof(version_sql),
        "PRAGMA user_version = %d;",
        version
    );

    if (execute_sql(db, version_sql) != MM_SUCCESS) {
        execute_sql(db, "ROLLBACK;");
        return MM_DATABASE_ERROR;
    }

    if (execute_sql(db, "COMMIT;") != MM_SUCCESS) {
        execute_sql(db, "ROLLBACK;");
        return MM_DATABASE_ERROR;
    }

    printf("[OK] Database migrated to version %d.\n", version);
    return MM_SUCCESS;
}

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

    if (execute_sql(*db, "PRAGMA foreign_keys = ON;") != MM_SUCCESS) {
        sqlite3_close(*db);
        *db = NULL;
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

    int version = get_database_version(db);

    if (version < 0) {
        return MM_DATABASE_ERROR;
    }

    /* Version 1: Initial database schema */
    if (version == 0) {
        char *schema = read_file(schema_path);

        if (schema == NULL) {
            return MM_ERROR;
        }

        MMStatus status = apply_migration(db, 1, schema);
        free(schema);

        if (status != MM_SUCCESS) {
            return status;
        }

        version = 1;
    }

    /* Version 2: User authentication sessions */
    static const char migration_2[] =
        "CREATE TABLE sessions ("
        "id INTEGER PRIMARY KEY AUTOINCREMENT,"
        "user_id INTEGER NOT NULL,"
        "token_hash BLOB NOT NULL UNIQUE "
        "CHECK(length(token_hash) = 32),"
        "created_at TEXT NOT NULL DEFAULT CURRENT_TIMESTAMP,"
        "expires_at INTEGER NOT NULL,"
        "revoked_at INTEGER,"
        "FOREIGN KEY(user_id) REFERENCES users(id) "
        "ON DELETE CASCADE"
        ");"

        "CREATE INDEX idx_sessions_user_id "
        "ON sessions(user_id);";

    if (version < 2) {
        if (apply_migration(db, 2, migration_2) != MM_SUCCESS) {
            return MM_DATABASE_ERROR;
        }

        version = 2;
    }

    /*
     * Version 3: Multi-currency support.
     *
     * Existing businesses are assigned THB.
     * Existing monetary values are preserved.
     * Rename cents columns to generic minor-unit columns.
     */
    static const char migration_3[] =
        "ALTER TABLE businesses "
        "RENAME COLUMN starting_capital_cents "
        "TO starting_capital_minor_units;"

        "ALTER TABLE businesses "
        "RENAME COLUMN current_capital_cents "
        "TO current_capital_minor_units;"

        "ALTER TABLE products "
        "RENAME COLUMN cost_price_cents "
        "TO cost_price_minor_units;"

        "ALTER TABLE products "
        "RENAME COLUMN selling_price_cents "
        "TO selling_price_minor_units;"

        "ALTER TABLE businesses "
        "ADD COLUMN currency_code TEXT NOT NULL DEFAULT 'THB' "
        "CHECK(length(currency_code) = 3 "
        "AND currency_code GLOB '[A-Z][A-Z][A-Z]');"

        "ALTER TABLE businesses "
        "ADD COLUMN minor_unit_digits INTEGER NOT NULL DEFAULT 2 "
        "CHECK(minor_unit_digits BETWEEN 0 AND 3);";

    if (version < 3) {
        if (apply_migration(db, 3, migration_3) != MM_SUCCESS) {
            return MM_DATABASE_ERROR;
        }

        version = 3;
    }

    /*
     * Version 4: Market event history.
     *
     * Each market event has one parent record and one or more
     * product snapshots. Product deletion preserves the snapshots.
     */
    static const char migration_4[] =
        "CREATE TABLE market_events ("
        "id INTEGER PRIMARY KEY AUTOINCREMENT,"
        "business_id INTEGER NOT NULL,"
        "event_type TEXT NOT NULL "
        "CHECK(event_type IN ('INFLATION', 'SUPPLY_DISRUPTION')),"
        "description TEXT NOT NULL,"
        "rate_percent REAL NOT NULL "
        "CHECK(rate_percent > 0 AND rate_percent <= 100),"
        "products_affected INTEGER NOT NULL DEFAULT 0 "
        "CHECK(products_affected >= 0),"
        "units_lost INTEGER NOT NULL DEFAULT 0 "
        "CHECK(units_lost >= 0),"
        "created_at TEXT NOT NULL DEFAULT CURRENT_TIMESTAMP,"
        "FOREIGN KEY(business_id) REFERENCES businesses(id) "
        "ON DELETE CASCADE"
        ");"

        "CREATE INDEX idx_market_events_business_date "
        "ON market_events(business_id, created_at DESC);"

        "CREATE TABLE market_event_items ("
        "id INTEGER PRIMARY KEY AUTOINCREMENT,"
        "event_id INTEGER NOT NULL,"
        "product_id INTEGER,"
        "product_name TEXT NOT NULL,"
        "old_cost_minor_units INTEGER NOT NULL,"
        "new_cost_minor_units INTEGER NOT NULL,"
        "old_selling_minor_units INTEGER NOT NULL,"
        "new_selling_minor_units INTEGER NOT NULL,"
        "old_stock INTEGER NOT NULL,"
        "new_stock INTEGER NOT NULL,"
        "FOREIGN KEY(event_id) REFERENCES market_events(id) "
        "ON DELETE CASCADE,"
        "FOREIGN KEY(product_id) REFERENCES products(id) "
        "ON DELETE SET NULL"
        ");"

        "CREATE INDEX idx_market_event_items_event "
        "ON market_event_items(event_id);";

        if (version < 4) {
        if (apply_migration(db, 4, migration_4) != MM_SUCCESS) {
            return MM_DATABASE_ERROR;
        }

        version = 4;
    }

    /*
     * Version 5: Stock removal history.
     *
     * Records removed stock, its value, the reason,
     * and the stock quantity before and after removal.
     */
    static const char migration_5[] =
        "CREATE TABLE IF NOT EXISTS stock_removals ("
        "id INTEGER PRIMARY KEY AUTOINCREMENT,"
        "business_id INTEGER NOT NULL,"
        "product_id INTEGER,"
        "product_name TEXT NOT NULL,"
        "quantity INTEGER NOT NULL CHECK(quantity > 0),"
        "unit_cost_minor_units INTEGER NOT NULL "
        "CHECK(unit_cost_minor_units >= 0),"
        "value_minor_units INTEGER NOT NULL "
        "CHECK(value_minor_units >= 0),"
        "old_stock INTEGER NOT NULL CHECK(old_stock >= quantity),"
        "new_stock INTEGER NOT NULL CHECK(new_stock >= 0),"
        "reason TEXT NOT NULL "
        "CHECK(reason IN ('DAMAGED', 'EXPIRED', 'LOST', 'OTHER')),"
        "note TEXT NOT NULL DEFAULT '',"
        "created_at TEXT NOT NULL DEFAULT CURRENT_TIMESTAMP,"
        "CHECK(new_stock = old_stock - quantity),"
        "FOREIGN KEY(business_id) REFERENCES businesses(id) "
        "ON DELETE CASCADE,"
        "FOREIGN KEY(product_id) REFERENCES products(id) "
        "ON DELETE SET NULL"
        ");"

        "CREATE INDEX IF NOT EXISTS idx_stock_removals_business "
        "ON stock_removals(business_id, id DESC);";

    if (version < 5) {
        if (apply_migration(db, 5, migration_5) != MM_SUCCESS) {
            return MM_DATABASE_ERROR;
        }

        version = 5;
    }


    /*
     * Version 6: Unified stock movement ledger.
     *
     * Supports incoming and outgoing inventory movements.
     * Existing stock removal records are migrated without
     * changing their IDs, quantities, values, or timestamps.
     */
    static const char migration_6[] =
        "CREATE TABLE stock_movements ("
        "id INTEGER PRIMARY KEY AUTOINCREMENT,"
        "business_id INTEGER NOT NULL,"
        "product_id INTEGER,"
        "product_name TEXT NOT NULL,"
        "movement_type TEXT NOT NULL "
        "CHECK(movement_type IN ("
        "'INITIAL', 'RESTOCK', 'REMOVAL', "
        "'SALE', 'RETURN', 'ADJUSTMENT'"
        ")),"
        "direction TEXT NOT NULL "
        "CHECK(direction IN ('IN', 'OUT')),"
        "quantity INTEGER NOT NULL CHECK(quantity > 0),"
        "unit_cost_minor_units INTEGER NOT NULL "
        "CHECK(unit_cost_minor_units >= 0),"
        "value_minor_units INTEGER NOT NULL "
        "CHECK(value_minor_units >= 0),"
        "old_stock INTEGER NOT NULL CHECK(old_stock >= 0),"
        "new_stock INTEGER NOT NULL CHECK(new_stock >= 0),"
        "reason TEXT NOT NULL DEFAULT '',"
        "note TEXT NOT NULL DEFAULT '',"
        "created_at TEXT NOT NULL DEFAULT CURRENT_TIMESTAMP,"
        "CHECK("
        "(direction = 'IN' AND new_stock = old_stock + quantity)"
        " OR "
        "(direction = 'OUT' AND new_stock = old_stock - quantity)"
        "),"
        "FOREIGN KEY(business_id) REFERENCES businesses(id) "
        "ON DELETE CASCADE,"
        "FOREIGN KEY(product_id) REFERENCES products(id) "
        "ON DELETE SET NULL"
        ");"

        "CREATE INDEX idx_stock_movements_business "
        "ON stock_movements(business_id, id DESC);"

        "CREATE INDEX idx_stock_movements_product "
        "ON stock_movements(product_id, id DESC);"

        /*
         * Migrate the existing removal history.
         * INSERT OR IGNORE prevents duplicate IDs if a record
         * has already been copied.
         */
        "INSERT OR IGNORE INTO stock_movements ("
        "id, business_id, product_id, product_name, "
        "movement_type, direction, quantity, "
        "unit_cost_minor_units, value_minor_units, "
        "old_stock, new_stock, reason, note, created_at"
        ") "
        "SELECT "
        "id, business_id, product_id, product_name, "
        "'REMOVAL', 'OUT', quantity, "
        "unit_cost_minor_units, value_minor_units, "
        "old_stock, new_stock, reason, note, created_at "
        "FROM stock_removals;";

    if (version < 6) {
        if (apply_migration(db, 6, migration_6) != MM_SUCCESS) {
            return MM_DATABASE_ERROR;
        }

        version = 6;
    }


    /*
     * Version 7: Sales transactions.
     *
     * One row in sales per checkout, one row in sale_items per
     * product sold. Prices and costs are copied at the time of the
     * sale so old sales keep their original numbers.
     */
    static const char migration_7[] =
        "CREATE TABLE sales ("
        "id INTEGER PRIMARY KEY AUTOINCREMENT,"
        "business_id INTEGER NOT NULL,"
        "subtotal_minor_units INTEGER NOT NULL "
        "CHECK(subtotal_minor_units >= 0),"
        "discount_minor_units INTEGER NOT NULL DEFAULT 0 "
        "CHECK(discount_minor_units >= 0),"
        "total_minor_units INTEGER NOT NULL "
        "CHECK(total_minor_units >= 0),"
        "cost_total_minor_units INTEGER NOT NULL "
        "CHECK(cost_total_minor_units >= 0),"
        "gross_profit_minor_units INTEGER NOT NULL,"
        "item_count INTEGER NOT NULL CHECK(item_count > 0),"
        "unit_count INTEGER NOT NULL CHECK(unit_count > 0),"
        "payment_method TEXT NOT NULL "
        "CHECK(payment_method IN ('CASH', 'CARD', 'TRANSFER', 'QR')),"
        "status TEXT NOT NULL DEFAULT 'COMPLETED' "
        "CHECK(status IN ('COMPLETED', 'REFUNDED')),"
        "note TEXT NOT NULL DEFAULT '',"
        "created_at TEXT NOT NULL DEFAULT CURRENT_TIMESTAMP,"
        "refunded_at TEXT,"
        "FOREIGN KEY(business_id) REFERENCES businesses(id) "
        "ON DELETE CASCADE"
        ");"

        "CREATE TABLE sale_items ("
        "id INTEGER PRIMARY KEY AUTOINCREMENT,"
        "sale_id INTEGER NOT NULL,"
        "product_id INTEGER,"
        "product_name TEXT NOT NULL,"
        "quantity INTEGER NOT NULL CHECK(quantity > 0),"
        "unit_price_minor_units INTEGER NOT NULL "
        "CHECK(unit_price_minor_units >= 0),"
        "unit_cost_minor_units INTEGER NOT NULL "
        "CHECK(unit_cost_minor_units >= 0),"
        "line_total_minor_units INTEGER NOT NULL "
        "CHECK(line_total_minor_units >= 0),"
        "FOREIGN KEY(sale_id) REFERENCES sales(id) "
        "ON DELETE CASCADE,"
        "FOREIGN KEY(product_id) REFERENCES products(id) "
        "ON DELETE SET NULL"
        ");"

        "CREATE INDEX idx_sales_business "
        "ON sales(business_id, id DESC);"

        "CREATE INDEX idx_sale_items_sale "
        "ON sale_items(sale_id);"

        "CREATE INDEX idx_sale_items_product "
        "ON sale_items(product_id);";

    if (version < 7) {
        if (apply_migration(db, 7, migration_7) != MM_SUCCESS) {
            return MM_DATABASE_ERROR;
        }

        version = 7;
    }

    if (version > 7) {
        fprintf(stderr,
                "Database version %d is newer than this application supports.\n",
                version);

        return MM_ERROR;
    }

    printf("[OK] Database schema is up to date (version %d).\n", version);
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
