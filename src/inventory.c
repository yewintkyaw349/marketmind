
#include "inventory.h"

#include <stdio.h>
#include <string.h>
#include <ctype.h>

#include <limits.h>


/* Check that the product name is valid. */
static int valid_product_name(const char *name)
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

/* Add a product to a business owned by the user. */
MMStatus inventory_add_product(
    sqlite3 *db,
    int owner_user_id,
    int business_id,
    const char *name,
    int64_t cost_price_minor_units,
    int64_t selling_price_minor_units,
    int stock_quantity,
    Product *new_product)
{
    if (db == NULL ||
        owner_user_id <= 0 ||
        business_id <= 0 ||
        new_product == NULL ||
        !valid_product_name(name) ||
        cost_price_minor_units < 0 ||
        selling_price_minor_units <= 0 ||
        stock_quantity < 0) {
        return MM_INVALID_INPUT;
    }

    /*
     * INSERT ... SELECT ensures that the business
     * belongs to the requesting user.
     */
    const char *sql =
        "INSERT INTO products "
        "(business_id, name, cost_price_minor_units, "
        "selling_price_minor_units, stock_quantity) "
        "SELECT id, ?, ?, ?, ? "
        "FROM businesses "
        "WHERE id = ? AND owner_user_id = ?;";

    sqlite3_stmt *stmt = NULL;

    if (sqlite3_prepare_v2(db, sql, -1, &stmt, NULL) != SQLITE_OK) {
        return MM_DATABASE_ERROR;
    }

    sqlite3_bind_text(stmt, 1, name, -1, SQLITE_TRANSIENT);
    sqlite3_bind_int64(stmt, 2, cost_price_minor_units);
    sqlite3_bind_int64(stmt, 3, selling_price_minor_units);
    sqlite3_bind_int(stmt, 4, stock_quantity);
    sqlite3_bind_int(stmt, 5, business_id);
    sqlite3_bind_int(stmt, 6, owner_user_id);

    int result = sqlite3_step(stmt);

    int changes = sqlite3_changes(db);

    if (result == SQLITE_DONE && changes == 1) {
        new_product->id = (int)sqlite3_last_insert_rowid(db);
        new_product->business_id = business_id;

        snprintf(new_product->name, sizeof(new_product->name), "%s", name);

        new_product->cost_price_minor_units = cost_price_minor_units;
        new_product->selling_price_minor_units = selling_price_minor_units;
        new_product->stock_quantity = stock_quantity;
    }

    sqlite3_finalize(stmt);

    if (result != SQLITE_DONE) {
        if (result == SQLITE_CONSTRAINT) {
            return MM_INVALID_INPUT;
        }

        return MM_DATABASE_ERROR;
    }

    if (changes == 0) {
        return MM_NOT_FOUND;
    }

    return MM_SUCCESS;
}

/* Retrieve a product belonging to a business owned by the user. */
MMStatus inventory_get_product(
    sqlite3 *db,
    int owner_user_id,
    int business_id,
    int product_id,
    Product *product)
{
    if (db == NULL ||
        owner_user_id <= 0 ||
        business_id <= 0 ||
        product_id <= 0 ||
        product == NULL) {
        return MM_INVALID_INPUT;
    }

    const char *sql =
        "SELECT p.id, p.business_id, p.name, "
        "p.cost_price_minor_units, p.selling_price_minor_units, "
        "p.stock_quantity "
        "FROM products p "
        "JOIN businesses b ON p.business_id = b.id "
        "WHERE p.id = ? "
        "AND p.business_id = ? "
        "AND b.owner_user_id = ?;";

    sqlite3_stmt *stmt = NULL;

    if (sqlite3_prepare_v2(db, sql, -1, &stmt, NULL) != SQLITE_OK) {
        return MM_DATABASE_ERROR;
    }

    sqlite3_bind_int(stmt, 1, product_id);
    sqlite3_bind_int(stmt, 2, business_id);
    sqlite3_bind_int(stmt, 3, owner_user_id);

    int result = sqlite3_step(stmt);

    if (result == SQLITE_ROW) {
        product->id = sqlite3_column_int(stmt, 0);
        product->business_id = sqlite3_column_int(stmt, 1);

        const unsigned char *name = sqlite3_column_text(stmt, 2);

        if (name == NULL) {
            sqlite3_finalize(stmt);
            return MM_DATABASE_ERROR;
        }

        snprintf(
            product->name,
            sizeof(product->name),
            "%s",
            (const char *)name
        );

        product->cost_price_minor_units = sqlite3_column_int64(stmt, 3);
        product->selling_price_minor_units = sqlite3_column_int64(stmt, 4);
        product->stock_quantity = sqlite3_column_int(stmt, 5);
    }

    sqlite3_finalize(stmt);

    if (result == SQLITE_ROW) {
        return MM_SUCCESS;
    }

    if (result == SQLITE_DONE) {
        return MM_NOT_FOUND;
    }

    return MM_DATABASE_ERROR;
}

MMStatus inventory_list_products(
    sqlite3 *db,
    int owner_user_id,
    int business_id,
    Product *products,
    size_t capacity,
    size_t *count)
{
    if (db == NULL || owner_user_id <= 0 ||
        business_id <= 0 || products == NULL ||
        capacity == 0 || count == NULL) {
        return MM_INVALID_INPUT;
    }

    *count = 0;

    const char *sql =
        "SELECT p.id, p.business_id, p.name, "
        "p.cost_price_minor_units, p.selling_price_minor_units, "
        "p.stock_quantity "
        "FROM products p "
        "JOIN businesses b ON p.business_id = b.id "
        "WHERE p.business_id = ? "
        "AND b.owner_user_id = ? "
        "ORDER BY p.id;";

    sqlite3_stmt *stmt = NULL;

    if (sqlite3_prepare_v2(db, sql, -1, &stmt, NULL) != SQLITE_OK) {
        return MM_DATABASE_ERROR;
    }

    sqlite3_bind_int(stmt, 1, business_id);
    sqlite3_bind_int(stmt, 2, owner_user_id);

    int result;

    while ((result = sqlite3_step(stmt)) == SQLITE_ROW) {
        if (*count >= capacity) {
            sqlite3_finalize(stmt);
            return MM_INVALID_INPUT;
        }

        Product *p = &products[*count];

        p->id = sqlite3_column_int(stmt, 0);
        p->business_id = sqlite3_column_int(stmt, 1);

        const unsigned char *name = sqlite3_column_text(stmt, 2);

        if (name == NULL) {
            sqlite3_finalize(stmt);
            return MM_DATABASE_ERROR;
        }

        snprintf(p->name, sizeof(p->name), "%s", (const char *)name);

        p->cost_price_minor_units = sqlite3_column_int64(stmt, 3);
        p->selling_price_minor_units = sqlite3_column_int64(stmt, 4);
        p->stock_quantity = sqlite3_column_int(stmt, 5);

        (*count)++;
    }

    sqlite3_finalize(stmt);

    if (result != SQLITE_DONE) {
        return MM_DATABASE_ERROR;
    }

    return MM_SUCCESS;
}

MMStatus inventory_update_product(
    sqlite3 *db,
    int owner_user_id,
    int business_id,
    int product_id,
    int64_t cost_price_minor_units,
    int64_t selling_price_minor_units)
{
    if (db == NULL || owner_user_id <= 0 ||
        business_id <= 0 || product_id <= 0 ||
        cost_price_minor_units < 0 || selling_price_minor_units <= 0) {
        return MM_INVALID_INPUT;
    }

    const char *sql =
        "UPDATE products "
        "SET cost_price_minor_units = ?, selling_price_minor_units = ? "
        "WHERE id = ? AND business_id = ? "
        "AND EXISTS ("
        "SELECT 1 FROM businesses "
        "WHERE id = ? AND owner_user_id = ?"
        ");";

    sqlite3_stmt *stmt = NULL;

    if (sqlite3_prepare_v2(db, sql, -1, &stmt, NULL) != SQLITE_OK) {
        return MM_DATABASE_ERROR;
    }

    sqlite3_bind_int64(stmt, 1, cost_price_minor_units);
    sqlite3_bind_int64(stmt, 2, selling_price_minor_units);
    sqlite3_bind_int(stmt, 3, product_id);
    sqlite3_bind_int(stmt, 4, business_id);
    sqlite3_bind_int(stmt, 5, business_id);
    sqlite3_bind_int(stmt, 6, owner_user_id);

    int result = sqlite3_step(stmt);
    int changes = sqlite3_changes(db);

    sqlite3_finalize(stmt);

    if (result != SQLITE_DONE) {
        return MM_DATABASE_ERROR;
    }

    return changes == 1 ? MM_SUCCESS : MM_NOT_FOUND;
}

MMStatus inventory_restock_product(
    sqlite3 *db,
    int owner_user_id,
    int business_id,
    int product_id,
    int quantity)
{
    if (db == NULL || owner_user_id <= 0 ||
        business_id <= 0 || product_id <= 0 ||
        quantity <= 0) {
        return MM_INVALID_INPUT;
    }

    const char *sql =
        "UPDATE products "
        "SET stock_quantity = stock_quantity + ? "
        "WHERE id = ? AND business_id = ? "
        "AND stock_quantity <= ? "
        "AND EXISTS ("
        "SELECT 1 FROM businesses "
        "WHERE id = ? AND owner_user_id = ?"
        ");";

    sqlite3_stmt *stmt = NULL;

    if (sqlite3_prepare_v2(db, sql, -1, &stmt, NULL) != SQLITE_OK) {
        return MM_DATABASE_ERROR;
    }

    sqlite3_bind_int(stmt, 1, quantity);
    sqlite3_bind_int(stmt, 2, product_id);
    sqlite3_bind_int(stmt, 3, business_id);
    sqlite3_bind_int(stmt, 4, INT_MAX - quantity);
    sqlite3_bind_int(stmt, 5, business_id);
    sqlite3_bind_int(stmt, 6, owner_user_id);

    int result = sqlite3_step(stmt);
    int changes = sqlite3_changes(db);

    sqlite3_finalize(stmt);

    if (result != SQLITE_DONE) {
        return MM_DATABASE_ERROR;
    }

    return changes == 1 ? MM_SUCCESS : MM_NOT_FOUND;
}

MMStatus inventory_remove_product(
    sqlite3 *db,
    int owner_user_id,
    int business_id,
    int product_id)
{
    if (db == NULL || owner_user_id <= 0 ||
        business_id <= 0 || product_id <= 0) {
        return MM_INVALID_INPUT;
    }

    const char *sql =
        "DELETE FROM products "
        "WHERE id = ? AND business_id = ? "
        "AND EXISTS ("
        "SELECT 1 FROM businesses "
        "WHERE id = ? AND owner_user_id = ?"
        ");";

    sqlite3_stmt *stmt = NULL;

    if (sqlite3_prepare_v2(db, sql, -1, &stmt, NULL) != SQLITE_OK) {
        return MM_DATABASE_ERROR;
    }

    sqlite3_bind_int(stmt, 1, product_id);
    sqlite3_bind_int(stmt, 2, business_id);
    sqlite3_bind_int(stmt, 3, business_id);
    sqlite3_bind_int(stmt, 4, owner_user_id);

    int result = sqlite3_step(stmt);
    int changes = sqlite3_changes(db);

    sqlite3_finalize(stmt);

    if (result != SQLITE_DONE) {
        return MM_DATABASE_ERROR;
    }

    return changes == 1 ? MM_SUCCESS : MM_NOT_FOUND;
}
