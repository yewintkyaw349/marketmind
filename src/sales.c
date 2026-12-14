/*
 * sales.c - Sales transactions, sales analytics and CSV export
 *
 * Uses the same SQLite database as inventory.c and finance.c.
 * Every sale is saved together with its items, its stock movements
 * and the capital change, inside one transaction. If any step fails
 * the whole sale is rolled back.
 */

#include "sales.h"

#include <stdarg.h>
#include <stdio.h>
#include <string.h>
#include <limits.h>

/* =========================================================
   SMALL HELPERS
   ========================================================= */

static void copy_text(char *dest, size_t size, const unsigned char *src)
{
    snprintf(dest, size, "%s", src != NULL ? (const char *)src : "");
}

int sales_valid_payment_method(const char *method)
{
    if (method == NULL) {
        return 0;
    }

    return strcmp(method, "CASH") == 0 ||
           strcmp(method, "CARD") == 0 ||
           strcmp(method, "TRANSFER") == 0 ||
           strcmp(method, "QR") == 0;
}

/* Checked addition and multiplication (no silent overflow). */
static int add_i64(int64_t a, int64_t b, int64_t *out)
{
    if ((b > 0 && a > INT64_MAX - b) || (b < 0 && a < INT64_MIN - b)) {
        return 0;
    }

    *out = a + b;
    return 1;
}

static int mul_i64(int64_t a, int64_t b, int64_t *out)
{
    if (a < 0 || b < 0) {
        return 0;
    }

    if (a != 0 && b > INT64_MAX / a) {
        return 0;
    }

    *out = a * b;
    return 1;
}

/* Returns 1 if the business exists and belongs to the user. */
static int business_owned(sqlite3 *db, int owner_user_id, int business_id,
                          int *minor_digits)
{
    sqlite3_stmt *stmt = NULL;
    const char *sql =
        "SELECT minor_unit_digits FROM businesses "
        "WHERE id = ? AND owner_user_id = ?;";

    if (sqlite3_prepare_v2(db, sql, -1, &stmt, NULL) != SQLITE_OK) {
        return 0;
    }

    sqlite3_bind_int(stmt, 1, business_id);
    sqlite3_bind_int(stmt, 2, owner_user_id);

    int found = sqlite3_step(stmt) == SQLITE_ROW;

    if (found && minor_digits != NULL) {
        *minor_digits = sqlite3_column_int(stmt, 0);
    }

    sqlite3_finalize(stmt);
    return found;
}

static int exec_sql(sqlite3 *db, const char *sql)
{
    return sqlite3_exec(db, sql, NULL, NULL, NULL) == SQLITE_OK;
}

static MMStatus insert_movement(
    sqlite3 *db,
    int business_id,
    int product_id,
    const char *product_name,
    const char *movement_type,
    const char *direction,
    int quantity,
    int64_t unit_cost,
    int old_stock,
    int new_stock,
    const char *note
)
{
    const char *sql =
        "INSERT INTO stock_movements ("
        "business_id, product_id, product_name, movement_type, "
        "direction, quantity, unit_cost_minor_units, value_minor_units, "
        "old_stock, new_stock, reason, note"
        ") VALUES (?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?);";

    sqlite3_stmt *stmt = NULL;
    int64_t value = 0;

    if (!mul_i64(unit_cost, quantity, &value)) {
        return MM_INVALID_INPUT;
    }

    if (sqlite3_prepare_v2(db, sql, -1, &stmt, NULL) != SQLITE_OK) {
        return MM_DATABASE_ERROR;
    }

    sqlite3_bind_int(stmt, 1, business_id);
    sqlite3_bind_int(stmt, 2, product_id);
    sqlite3_bind_text(stmt, 3, product_name, -1, SQLITE_TRANSIENT);
    sqlite3_bind_text(stmt, 4, movement_type, -1, SQLITE_STATIC);
    sqlite3_bind_text(stmt, 5, direction, -1, SQLITE_STATIC);
    sqlite3_bind_int(stmt, 6, quantity);
    sqlite3_bind_int64(stmt, 7, unit_cost);
    sqlite3_bind_int64(stmt, 8, value);
    sqlite3_bind_int(stmt, 9, old_stock);
    sqlite3_bind_int(stmt, 10, new_stock);
    sqlite3_bind_text(stmt, 11, movement_type, -1, SQLITE_STATIC);
    sqlite3_bind_text(stmt, 12, note != NULL ? note : "", -1,
                      SQLITE_TRANSIENT);

    int result = sqlite3_step(stmt);
    sqlite3_finalize(stmt);

    return result == SQLITE_DONE ? MM_SUCCESS : MM_DATABASE_ERROR;
}

static void read_sale_row(sqlite3_stmt *stmt, Sale *sale)
{
    memset(sale, 0, sizeof(*sale));

    sale->id = sqlite3_column_int(stmt, 0);
    sale->business_id = sqlite3_column_int(stmt, 1);
    sale->subtotal_minor_units = sqlite3_column_int64(stmt, 2);
    sale->discount_minor_units = sqlite3_column_int64(stmt, 3);
    sale->total_minor_units = sqlite3_column_int64(stmt, 4);
    sale->cost_total_minor_units = sqlite3_column_int64(stmt, 5);
    sale->gross_profit_minor_units = sqlite3_column_int64(stmt, 6);
    sale->item_count = sqlite3_column_int(stmt, 7);
    sale->unit_count = sqlite3_column_int(stmt, 8);
    copy_text(sale->payment_method, sizeof(sale->payment_method),
              sqlite3_column_text(stmt, 9));
    copy_text(sale->status, sizeof(sale->status),
              sqlite3_column_text(stmt, 10));
    copy_text(sale->note, sizeof(sale->note),
              sqlite3_column_text(stmt, 11));
    copy_text(sale->created_at, sizeof(sale->created_at),
              sqlite3_column_text(stmt, 12));
}

#define SALE_COLUMNS \
    "id, business_id, subtotal_minor_units, discount_minor_units, " \
    "total_minor_units, cost_total_minor_units, " \
    "gross_profit_minor_units, item_count, unit_count, " \
    "payment_method, status, note, " \
    "datetime(created_at, 'localtime') "

/* =========================================================
   CREATE A SALE
   ========================================================= */

MMStatus sales_create(
    sqlite3 *db,
    int owner_user_id,
    int business_id,
    const SaleLineInput *lines,
    size_t line_count,
    int64_t discount_minor_units,
    const char *payment_method,
    const char *note,
    Sale *created_sale
)
{
    if (db == NULL || owner_user_id <= 0 || business_id <= 0 ||
        lines == NULL || line_count == 0 ||
        line_count > SALES_MAX_LINES ||
        discount_minor_units < 0 ||
        !sales_valid_payment_method(payment_method)) {
        return MM_INVALID_INPUT;
    }

    if (note == NULL) {
        note = "";
    }

    if (strlen(note) >= SALES_NOTE_LENGTH) {
        return MM_INVALID_INPUT;
    }

    /* The same product may not appear twice in one sale. */
    for (size_t i = 0; i < line_count; i++) {
        if (lines[i].product_id <= 0 || lines[i].quantity <= 0) {
            return MM_INVALID_INPUT;
        }

        for (size_t j = i + 1; j < line_count; j++) {
            if (lines[i].product_id == lines[j].product_id) {
                return MM_INVALID_INPUT;
            }
        }
    }

    if (!exec_sql(db, "BEGIN IMMEDIATE;")) {
        return MM_DATABASE_ERROR;
    }

    MMStatus status = MM_DATABASE_ERROR;
    sqlite3_stmt *stmt = NULL;

    if (!business_owned(db, owner_user_id, business_id, NULL)) {
        status = MM_NOT_FOUND;
        goto rollback;
    }

    /* Step 1: read every product and work out the totals. */
    struct {
        char name[MAX_NAME_LENGTH];
        int64_t price;
        int64_t cost;
        int stock;
        int64_t line_total;
    } info[SALES_MAX_LINES];

    int64_t subtotal = 0;
    int64_t cost_total = 0;
    int unit_count = 0;

    const char *product_sql =
        "SELECT name, selling_price_minor_units, cost_price_minor_units, "
        "stock_quantity FROM products WHERE id = ? AND business_id = ?;";

    for (size_t i = 0; i < line_count; i++) {
        if (sqlite3_prepare_v2(db, product_sql, -1, &stmt, NULL)
            != SQLITE_OK) {
            goto rollback;
        }

        sqlite3_bind_int(stmt, 1, lines[i].product_id);
        sqlite3_bind_int(stmt, 2, business_id);

        int result = sqlite3_step(stmt);

        if (result != SQLITE_ROW) {
            status = result == SQLITE_DONE ? MM_NOT_FOUND
                                           : MM_DATABASE_ERROR;
            goto rollback;
        }

        copy_text(info[i].name, sizeof(info[i].name),
                  sqlite3_column_text(stmt, 0));
        info[i].price = sqlite3_column_int64(stmt, 1);
        info[i].cost = sqlite3_column_int64(stmt, 2);
        info[i].stock = sqlite3_column_int(stmt, 3);

        sqlite3_finalize(stmt);
        stmt = NULL;

        /* Not enough stock: refuse the whole sale. */
        if (lines[i].quantity > info[i].stock) {
            status = MM_INVALID_INPUT;
            goto rollback;
        }

        int64_t line_cost = 0;

        if (!mul_i64(info[i].price, lines[i].quantity,
                     &info[i].line_total) ||
            !mul_i64(info[i].cost, lines[i].quantity, &line_cost) ||
            !add_i64(subtotal, info[i].line_total, &subtotal) ||
            !add_i64(cost_total, line_cost, &cost_total) ||
            unit_count > INT_MAX - lines[i].quantity) {
            status = MM_INVALID_INPUT;
            goto rollback;
        }

        unit_count += lines[i].quantity;
    }

    if (discount_minor_units > subtotal) {
        status = MM_INVALID_INPUT;
        goto rollback;
    }

    int64_t total = subtotal - discount_minor_units;
    int64_t profit = total - cost_total;

    /* Step 2: save the sale. */
    const char *sale_sql =
        "INSERT INTO sales (business_id, subtotal_minor_units, "
        "discount_minor_units, total_minor_units, cost_total_minor_units, "
        "gross_profit_minor_units, item_count, unit_count, "
        "payment_method, note) VALUES (?, ?, ?, ?, ?, ?, ?, ?, ?, ?);";

    if (sqlite3_prepare_v2(db, sale_sql, -1, &stmt, NULL) != SQLITE_OK) {
        goto rollback;
    }

    sqlite3_bind_int(stmt, 1, business_id);
    sqlite3_bind_int64(stmt, 2, subtotal);
    sqlite3_bind_int64(stmt, 3, discount_minor_units);
    sqlite3_bind_int64(stmt, 4, total);
    sqlite3_bind_int64(stmt, 5, cost_total);
    sqlite3_bind_int64(stmt, 6, profit);
    sqlite3_bind_int(stmt, 7, (int)line_count);
    sqlite3_bind_int(stmt, 8, unit_count);
    sqlite3_bind_text(stmt, 9, payment_method, -1, SQLITE_TRANSIENT);
    sqlite3_bind_text(stmt, 10, note, -1, SQLITE_TRANSIENT);

    if (sqlite3_step(stmt) != SQLITE_DONE) {
        goto rollback;
    }

    sqlite3_finalize(stmt);
    stmt = NULL;

    int sale_id = (int)sqlite3_last_insert_rowid(db);

    /* Step 3: save each item, lower stock, record the movement. */
    char movement_note[64];
    snprintf(movement_note, sizeof(movement_note), "Sale #%d", sale_id);

    for (size_t i = 0; i < line_count; i++) {
        const char *item_sql =
            "INSERT INTO sale_items (sale_id, product_id, product_name, "
            "quantity, unit_price_minor_units, unit_cost_minor_units, "
            "line_total_minor_units) VALUES (?, ?, ?, ?, ?, ?, ?);";

        if (sqlite3_prepare_v2(db, item_sql, -1, &stmt, NULL)
            != SQLITE_OK) {
            goto rollback;
        }

        sqlite3_bind_int(stmt, 1, sale_id);
        sqlite3_bind_int(stmt, 2, lines[i].product_id);
        sqlite3_bind_text(stmt, 3, info[i].name, -1, SQLITE_TRANSIENT);
        sqlite3_bind_int(stmt, 4, lines[i].quantity);
        sqlite3_bind_int64(stmt, 5, info[i].price);
        sqlite3_bind_int64(stmt, 6, info[i].cost);
        sqlite3_bind_int64(stmt, 7, info[i].line_total);

        if (sqlite3_step(stmt) != SQLITE_DONE) {
            goto rollback;
        }

        sqlite3_finalize(stmt);
        stmt = NULL;

        const char *stock_sql =
            "UPDATE products SET stock_quantity = stock_quantity - ? "
            "WHERE id = ? AND business_id = ?;";

        if (sqlite3_prepare_v2(db, stock_sql, -1, &stmt, NULL)
            != SQLITE_OK) {
            goto rollback;
        }

        sqlite3_bind_int(stmt, 1, lines[i].quantity);
        sqlite3_bind_int(stmt, 2, lines[i].product_id);
        sqlite3_bind_int(stmt, 3, business_id);

        if (sqlite3_step(stmt) != SQLITE_DONE) {
            goto rollback;
        }

        sqlite3_finalize(stmt);
        stmt = NULL;

        MMStatus moved = insert_movement(
            db, business_id, lines[i].product_id, info[i].name,
            "SALE", "OUT", lines[i].quantity, info[i].cost,
            info[i].stock, info[i].stock - lines[i].quantity,
            movement_note);

        if (moved != MM_SUCCESS) {
            status = moved;
            goto rollback;
        }
    }

    /* Step 4: the money from the sale goes into capital. */
    const char *capital_sql =
        "UPDATE businesses SET current_capital_minor_units = "
        "current_capital_minor_units + ? WHERE id = ?;";

    if (sqlite3_prepare_v2(db, capital_sql, -1, &stmt, NULL) != SQLITE_OK) {
        goto rollback;
    }

    sqlite3_bind_int64(stmt, 1, total);
    sqlite3_bind_int(stmt, 2, business_id);

    if (sqlite3_step(stmt) != SQLITE_DONE) {
        goto rollback;
    }

    sqlite3_finalize(stmt);
    stmt = NULL;

    if (!exec_sql(db, "COMMIT;")) {
        goto rollback;
    }

    if (created_sale != NULL) {
        sales_get(db, owner_user_id, business_id, sale_id, created_sale);
    }

    return MM_SUCCESS;

rollback:
    if (stmt != NULL) {
        sqlite3_finalize(stmt);
    }

    exec_sql(db, "ROLLBACK;");
    return status;
}

/* =========================================================
   READ SALES
   ========================================================= */

MMStatus sales_get(
    sqlite3 *db,
    int owner_user_id,
    int business_id,
    int sale_id,
    Sale *sale
)
{
    if (db == NULL || sale == NULL || sale_id <= 0) {
        return MM_INVALID_INPUT;
    }

    if (!business_owned(db, owner_user_id, business_id, NULL)) {
        return MM_NOT_FOUND;
    }

    sqlite3_stmt *stmt = NULL;
    const char *sql =
        "SELECT " SALE_COLUMNS
        "FROM sales WHERE id = ? AND business_id = ?;";

    if (sqlite3_prepare_v2(db, sql, -1, &stmt, NULL) != SQLITE_OK) {
        return MM_DATABASE_ERROR;
    }

    sqlite3_bind_int(stmt, 1, sale_id);
    sqlite3_bind_int(stmt, 2, business_id);

    int result = sqlite3_step(stmt);

    if (result == SQLITE_ROW) {
        read_sale_row(stmt, sale);
    }

    sqlite3_finalize(stmt);

    if (result == SQLITE_DONE) {
        return MM_NOT_FOUND;
    }

    return result == SQLITE_ROW ? MM_SUCCESS : MM_DATABASE_ERROR;
}

MMStatus sales_list(
    sqlite3 *db,
    int owner_user_id,
    int business_id,
    Sale *sales,
    size_t capacity,
    size_t *count
)
{
    if (db == NULL || sales == NULL || count == NULL) {
        return MM_INVALID_INPUT;
    }

    *count = 0;

    if (!business_owned(db, owner_user_id, business_id, NULL)) {
        return MM_NOT_FOUND;
    }

    sqlite3_stmt *stmt = NULL;
    const char *sql =
        "SELECT " SALE_COLUMNS
        "FROM sales WHERE business_id = ? ORDER BY id DESC LIMIT ?;";

    if (sqlite3_prepare_v2(db, sql, -1, &stmt, NULL) != SQLITE_OK) {
        return MM_DATABASE_ERROR;
    }

    sqlite3_bind_int(stmt, 1, business_id);
    sqlite3_bind_int64(stmt, 2, (sqlite3_int64)capacity);

    int result;

    while ((result = sqlite3_step(stmt)) == SQLITE_ROW &&
           *count < capacity) {
        read_sale_row(stmt, &sales[*count]);
        (*count)++;
    }

    sqlite3_finalize(stmt);

    return (result == SQLITE_DONE || result == SQLITE_ROW)
        ? MM_SUCCESS : MM_DATABASE_ERROR;
}

MMStatus sales_get_items(
    sqlite3 *db,
    int owner_user_id,
    int business_id,
    int sale_id,
    SaleItem *items,
    size_t capacity,
    size_t *count
)
{
    if (db == NULL || items == NULL || count == NULL) {
        return MM_INVALID_INPUT;
    }

    *count = 0;

    if (!business_owned(db, owner_user_id, business_id, NULL)) {
        return MM_NOT_FOUND;
    }

    sqlite3_stmt *stmt = NULL;
    const char *sql =
        "SELECT i.id, i.sale_id, COALESCE(i.product_id, 0), "
        "i.product_name, i.quantity, i.unit_price_minor_units, "
        "i.unit_cost_minor_units, i.line_total_minor_units "
        "FROM sale_items i JOIN sales s ON s.id = i.sale_id "
        "WHERE i.sale_id = ? AND s.business_id = ? ORDER BY i.id;";

    if (sqlite3_prepare_v2(db, sql, -1, &stmt, NULL) != SQLITE_OK) {
        return MM_DATABASE_ERROR;
    }

    sqlite3_bind_int(stmt, 1, sale_id);
    sqlite3_bind_int(stmt, 2, business_id);

    int result;

    while ((result = sqlite3_step(stmt)) == SQLITE_ROW &&
           *count < capacity) {
        SaleItem *item = &items[*count];
        item->id = sqlite3_column_int(stmt, 0);
        item->sale_id = sqlite3_column_int(stmt, 1);
        item->product_id = sqlite3_column_int(stmt, 2);
        copy_text(item->product_name, sizeof(item->product_name),
                  sqlite3_column_text(stmt, 3));
        item->quantity = sqlite3_column_int(stmt, 4);
        item->unit_price_minor_units = sqlite3_column_int64(stmt, 5);
        item->unit_cost_minor_units = sqlite3_column_int64(stmt, 6);
        item->line_total_minor_units = sqlite3_column_int64(stmt, 7);
        (*count)++;
    }

    sqlite3_finalize(stmt);

    return (result == SQLITE_DONE || result == SQLITE_ROW)
        ? MM_SUCCESS : MM_DATABASE_ERROR;
}

/* =========================================================
   REFUND
   ========================================================= */

MMStatus sales_refund(
    sqlite3 *db,
    int owner_user_id,
    int business_id,
    int sale_id
)
{
    if (db == NULL || sale_id <= 0) {
        return MM_INVALID_INPUT;
    }

    Sale sale;
    SaleItem items[SALES_MAX_LINES];
    size_t item_count = 0;

    MMStatus status = sales_get(db, owner_user_id, business_id,
                                sale_id, &sale);

    if (status != MM_SUCCESS) {
        return status;
    }

    if (strcmp(sale.status, "COMPLETED") != 0) {
        return MM_INVALID_INPUT;
    }

    status = sales_get_items(db, owner_user_id, business_id, sale_id,
                             items, SALES_MAX_LINES, &item_count);

    if (status != MM_SUCCESS) {
        return status;
    }

    if (!exec_sql(db, "BEGIN IMMEDIATE;")) {
        return MM_DATABASE_ERROR;
    }

    status = MM_DATABASE_ERROR;
    sqlite3_stmt *stmt = NULL;

    char movement_note[64];
    snprintf(movement_note, sizeof(movement_note),
             "Refund of sale #%d", sale_id);

    for (size_t i = 0; i < item_count; i++) {
        /* Product was deleted: nothing to put back. */
        if (items[i].product_id == 0) {
            continue;
        }

        const char *stock_sql =
            "SELECT stock_quantity FROM products "
            "WHERE id = ? AND business_id = ?;";

        if (sqlite3_prepare_v2(db, stock_sql, -1, &stmt, NULL)
            != SQLITE_OK) {
            goto rollback;
        }

        sqlite3_bind_int(stmt, 1, items[i].product_id);
        sqlite3_bind_int(stmt, 2, business_id);

        if (sqlite3_step(stmt) != SQLITE_ROW) {
            sqlite3_finalize(stmt);
            stmt = NULL;
            continue;
        }

        int old_stock = sqlite3_column_int(stmt, 0);
        sqlite3_finalize(stmt);
        stmt = NULL;

        if (old_stock > INT_MAX - items[i].quantity) {
            status = MM_INVALID_INPUT;
            goto rollback;
        }

        const char *update_sql =
            "UPDATE products SET stock_quantity = stock_quantity + ? "
            "WHERE id = ? AND business_id = ?;";

        if (sqlite3_prepare_v2(db, update_sql, -1, &stmt, NULL)
            != SQLITE_OK) {
            goto rollback;
        }

        sqlite3_bind_int(stmt, 1, items[i].quantity);
        sqlite3_bind_int(stmt, 2, items[i].product_id);
        sqlite3_bind_int(stmt, 3, business_id);

        if (sqlite3_step(stmt) != SQLITE_DONE) {
            goto rollback;
        }

        sqlite3_finalize(stmt);
        stmt = NULL;

        MMStatus moved = insert_movement(
            db, business_id, items[i].product_id, items[i].product_name,
            "RETURN", "IN", items[i].quantity,
            items[i].unit_cost_minor_units,
            old_stock, old_stock + items[i].quantity, movement_note);

        if (moved != MM_SUCCESS) {
            status = moved;
            goto rollback;
        }
    }

    /* Take the money back out. Capital may not go below zero. */
    const char *capital_sql =
        "UPDATE businesses SET current_capital_minor_units = "
        "current_capital_minor_units - ? "
        "WHERE id = ? AND current_capital_minor_units >= ?;";

    if (sqlite3_prepare_v2(db, capital_sql, -1, &stmt, NULL) != SQLITE_OK) {
        goto rollback;
    }

    sqlite3_bind_int64(stmt, 1, sale.total_minor_units);
    sqlite3_bind_int(stmt, 2, business_id);
    sqlite3_bind_int64(stmt, 3, sale.total_minor_units);

    if (sqlite3_step(stmt) != SQLITE_DONE) {
        goto rollback;
    }

    sqlite3_finalize(stmt);
    stmt = NULL;

    if (sqlite3_changes(db) != 1) {
        status = MM_INVALID_INPUT;
        goto rollback;
    }

    const char *sale_sql =
        "UPDATE sales SET status = 'REFUNDED', "
        "refunded_at = CURRENT_TIMESTAMP "
        "WHERE id = ? AND business_id = ? AND status = 'COMPLETED';";

    if (sqlite3_prepare_v2(db, sale_sql, -1, &stmt, NULL) != SQLITE_OK) {
        goto rollback;
    }

    sqlite3_bind_int(stmt, 1, sale_id);
    sqlite3_bind_int(stmt, 2, business_id);

    if (sqlite3_step(stmt) != SQLITE_DONE || sqlite3_changes(db) != 1) {
        goto rollback;
    }

    sqlite3_finalize(stmt);
    stmt = NULL;

    if (!exec_sql(db, "COMMIT;")) {
        goto rollback;
    }

    return MM_SUCCESS;

rollback:
    if (stmt != NULL) {
        sqlite3_finalize(stmt);
    }

    exec_sql(db, "ROLLBACK;");
    return status;
}

/* =========================================================
   ANALYTICS
   ========================================================= */

MMStatus sales_get_summary(
    sqlite3 *db,
    int owner_user_id,
    int business_id,
    SalesSummary *summary
)
{
    if (db == NULL || summary == NULL) {
        return MM_INVALID_INPUT;
    }

    memset(summary, 0, sizeof(*summary));

    if (!business_owned(db, owner_user_id, business_id, NULL)) {
        return MM_NOT_FOUND;
    }

    const char *sql =
        "SELECT "
        "COALESCE(SUM(CASE WHEN status = 'COMPLETED' AND "
        "date(created_at, 'localtime') = date('now', 'localtime') "
        "THEN total_minor_units END), 0),"
        "COALESCE(SUM(CASE WHEN status = 'COMPLETED' AND "
        "date(created_at, 'localtime') = date('now', 'localtime') "
        "THEN gross_profit_minor_units END), 0),"
        "COALESCE(SUM(CASE WHEN status = 'COMPLETED' AND "
        "date(created_at, 'localtime') = date('now', 'localtime') "
        "THEN 1 END), 0),"
        "COALESCE(SUM(CASE WHEN status = 'COMPLETED' AND "
        "date(created_at, 'localtime') = date('now', 'localtime') "
        "THEN unit_count END), 0),"
        "COALESCE(SUM(CASE WHEN status = 'COMPLETED' "
        "THEN total_minor_units END), 0),"
        "COALESCE(SUM(CASE WHEN status = 'COMPLETED' "
        "THEN cost_total_minor_units END), 0),"
        "COALESCE(SUM(CASE WHEN status = 'COMPLETED' "
        "THEN gross_profit_minor_units END), 0),"
        "COALESCE(SUM(CASE WHEN status = 'COMPLETED' THEN 1 END), 0),"
        "COALESCE(SUM(CASE WHEN status = 'COMPLETED' "
        "THEN unit_count END), 0),"
        "COALESCE(SUM(CASE WHEN status = 'REFUNDED' THEN 1 END), 0) "
        "FROM sales WHERE business_id = ?;";

    sqlite3_stmt *stmt = NULL;

    if (sqlite3_prepare_v2(db, sql, -1, &stmt, NULL) != SQLITE_OK) {
        return MM_DATABASE_ERROR;
    }

    sqlite3_bind_int(stmt, 1, business_id);

    int result = sqlite3_step(stmt);

    if (result == SQLITE_ROW) {
        summary->today_revenue_minor_units = sqlite3_column_int64(stmt, 0);
        summary->today_profit_minor_units = sqlite3_column_int64(stmt, 1);
        summary->today_transactions = sqlite3_column_int(stmt, 2);
        summary->today_units = sqlite3_column_int(stmt, 3);
        summary->total_revenue_minor_units = sqlite3_column_int64(stmt, 4);
        summary->total_cost_minor_units = sqlite3_column_int64(stmt, 5);
        summary->total_profit_minor_units = sqlite3_column_int64(stmt, 6);
        summary->total_transactions = sqlite3_column_int(stmt, 7);
        summary->total_units = sqlite3_column_int(stmt, 8);
        summary->refunded_transactions = sqlite3_column_int(stmt, 9);
    }

    sqlite3_finalize(stmt);
    return result == SQLITE_ROW ? MM_SUCCESS : MM_DATABASE_ERROR;
}

MMStatus sales_get_daily(
    sqlite3 *db,
    int owner_user_id,
    int business_id,
    int days,
    DailySales *daily,
    size_t capacity,
    size_t *count
)
{
    if (db == NULL || daily == NULL || count == NULL ||
        days <= 0 || (size_t)days > capacity) {
        return MM_INVALID_INPUT;
    }

    *count = 0;

    if (!business_owned(db, owner_user_id, business_id, NULL)) {
        return MM_NOT_FOUND;
    }

    /* A recursive query makes one row per day, then joins the sales. */
    const char *sql =
        "WITH RECURSIVE days(n, d) AS ("
        "  SELECT ?1 - 1, date('now', 'localtime', printf('-%d days', ?1 - 1))"
        "  UNION ALL SELECT n - 1, date(d, '+1 day') FROM days WHERE n > 0"
        ") "
        "SELECT days.d, "
        "COALESCE(SUM(s.total_minor_units), 0), "
        "COALESCE(SUM(s.gross_profit_minor_units), 0), "
        "COUNT(s.id), COALESCE(SUM(s.unit_count), 0) "
        "FROM days LEFT JOIN sales s "
        "ON date(s.created_at, 'localtime') = days.d "
        "AND s.business_id = ?2 AND s.status = 'COMPLETED' "
        "GROUP BY days.d ORDER BY days.d;";

    sqlite3_stmt *stmt = NULL;

    if (sqlite3_prepare_v2(db, sql, -1, &stmt, NULL) != SQLITE_OK) {
        return MM_DATABASE_ERROR;
    }

    sqlite3_bind_int(stmt, 1, days);
    sqlite3_bind_int(stmt, 2, business_id);

    int result;

    while ((result = sqlite3_step(stmt)) == SQLITE_ROW &&
           *count < capacity) {
        DailySales *day = &daily[*count];
        copy_text(day->date, sizeof(day->date),
                  sqlite3_column_text(stmt, 0));
        day->revenue_minor_units = sqlite3_column_int64(stmt, 1);
        day->profit_minor_units = sqlite3_column_int64(stmt, 2);
        day->transactions = sqlite3_column_int(stmt, 3);
        day->units = sqlite3_column_int(stmt, 4);
        (*count)++;
    }

    sqlite3_finalize(stmt);

    return (result == SQLITE_DONE || result == SQLITE_ROW)
        ? MM_SUCCESS : MM_DATABASE_ERROR;
}

MMStatus sales_get_top_products(
    sqlite3 *db,
    int owner_user_id,
    int business_id,
    TopProduct *products,
    size_t capacity,
    size_t *count
)
{
    if (db == NULL || products == NULL || count == NULL) {
        return MM_INVALID_INPUT;
    }

    *count = 0;

    if (!business_owned(db, owner_user_id, business_id, NULL)) {
        return MM_NOT_FOUND;
    }

    const char *sql =
        "SELECT COALESCE(i.product_id, 0), i.product_name, "
        "SUM(i.quantity), SUM(i.line_total_minor_units), "
        "SUM(i.line_total_minor_units - "
        "    i.unit_cost_minor_units * i.quantity) "
        "FROM sale_items i JOIN sales s ON s.id = i.sale_id "
        "WHERE s.business_id = ? AND s.status = 'COMPLETED' "
        "GROUP BY COALESCE(i.product_id, 0), i.product_name "
        "ORDER BY SUM(i.quantity) DESC, SUM(i.line_total_minor_units) DESC "
        "LIMIT ?;";

    sqlite3_stmt *stmt = NULL;

    if (sqlite3_prepare_v2(db, sql, -1, &stmt, NULL) != SQLITE_OK) {
        return MM_DATABASE_ERROR;
    }

    sqlite3_bind_int(stmt, 1, business_id);
    sqlite3_bind_int64(stmt, 2, (sqlite3_int64)capacity);

    int result;

    while ((result = sqlite3_step(stmt)) == SQLITE_ROW &&
           *count < capacity) {
        TopProduct *top = &products[*count];
        top->product_id = sqlite3_column_int(stmt, 0);
        copy_text(top->product_name, sizeof(top->product_name),
                  sqlite3_column_text(stmt, 1));
        top->units = sqlite3_column_int(stmt, 2);
        top->revenue_minor_units = sqlite3_column_int64(stmt, 3);
        top->profit_minor_units = sqlite3_column_int64(stmt, 4);
        (*count)++;
    }

    sqlite3_finalize(stmt);

    return (result == SQLITE_DONE || result == SQLITE_ROW)
        ? MM_SUCCESS : MM_DATABASE_ERROR;
}

MMStatus sales_units_sold_recently(
    sqlite3 *db,
    int owner_user_id,
    int business_id,
    int product_id,
    int days,
    int *units
)
{
    if (db == NULL || units == NULL || days <= 0) {
        return MM_INVALID_INPUT;
    }

    *units = 0;

    if (!business_owned(db, owner_user_id, business_id, NULL)) {
        return MM_NOT_FOUND;
    }

    const char *sql =
        "SELECT COALESCE(SUM(i.quantity), 0) "
        "FROM sale_items i JOIN sales s ON s.id = i.sale_id "
        "WHERE s.business_id = ? AND i.product_id = ? "
        "AND s.status = 'COMPLETED' "
        "AND s.created_at >= datetime('now', printf('-%d days', ?));";

    sqlite3_stmt *stmt = NULL;

    if (sqlite3_prepare_v2(db, sql, -1, &stmt, NULL) != SQLITE_OK) {
        return MM_DATABASE_ERROR;
    }

    sqlite3_bind_int(stmt, 1, business_id);
    sqlite3_bind_int(stmt, 2, product_id);
    sqlite3_bind_int(stmt, 3, days);

    int result = sqlite3_step(stmt);

    if (result == SQLITE_ROW) {
        *units = sqlite3_column_int(stmt, 0);
    }

    sqlite3_finalize(stmt);
    return result == SQLITE_ROW ? MM_SUCCESS : MM_DATABASE_ERROR;
}

/* =========================================================
   CSV EXPORT
   ========================================================= */

typedef struct {
    char *data;
    size_t capacity;
    size_t used;
    int ok;
} TextBuffer;

static void buffer_printf(TextBuffer *buffer, const char *format, ...)
{
    if (!buffer->ok) {
        return;
    }

    va_list args;
    va_start(args, format);

    int written = vsnprintf(buffer->data + buffer->used,
                            buffer->capacity - buffer->used, format, args);

    va_end(args);

    if (written < 0 ||
        (size_t)written >= buffer->capacity - buffer->used) {
        buffer->ok = 0;
        buffer->data[buffer->used] = '\0';
        return;
    }

    buffer->used += (size_t)written;
}

/* Write a text field in quotes, doubling any quote inside. */
static void buffer_csv_text(TextBuffer *buffer, const char *text)
{
    buffer_printf(buffer, "\"");

    for (size_t i = 0; text != NULL && text[i] != '\0'; i++) {
        if (text[i] == '"') {
            buffer_printf(buffer, "\"\"");
        } else if (text[i] == '\n' || text[i] == '\r') {
            buffer_printf(buffer, " ");
        } else {
            buffer_printf(buffer, "%c", text[i]);
        }
    }

    buffer_printf(buffer, "\"");
}

/* 1250 with 2 digits -> "12.50" */
static void buffer_money(TextBuffer *buffer, int64_t minor, int digits)
{
    if (digits <= 0) {
        buffer_printf(buffer, "%lld", (long long)minor);
        return;
    }

    int64_t divisor = 1;

    for (int i = 0; i < digits; i++) {
        divisor *= 10;
    }

    const char *sign = minor < 0 ? "-" : "";
    int64_t value = minor < 0 ? -minor : minor;

    buffer_printf(buffer, "%s%lld.%0*lld", sign,
                  (long long)(value / divisor), digits,
                  (long long)(value % divisor));
}

MMStatus sales_export_csv(
    sqlite3 *db,
    int owner_user_id,
    int business_id,
    char *output,
    size_t capacity
)
{
    if (db == NULL || output == NULL || capacity == 0) {
        return MM_INVALID_INPUT;
    }

    output[0] = '\0';
    int digits = 2;

    if (!business_owned(db, owner_user_id, business_id, &digits)) {
        return MM_NOT_FOUND;
    }

    TextBuffer buffer = { output, capacity, 0, 1 };

    buffer_printf(&buffer,
        "sale_id,date,status,payment_method,product,quantity,"
        "unit_price,unit_cost,line_total,sale_subtotal,sale_discount,"
        "sale_total,sale_gross_profit\r\n");

    const char *sql =
        "SELECT s.id, datetime(s.created_at, 'localtime'), s.status, "
        "s.payment_method, i.product_name, i.quantity, "
        "i.unit_price_minor_units, i.unit_cost_minor_units, "
        "i.line_total_minor_units, s.subtotal_minor_units, "
        "s.discount_minor_units, s.total_minor_units, "
        "s.gross_profit_minor_units "
        "FROM sales s JOIN sale_items i ON i.sale_id = s.id "
        "WHERE s.business_id = ? ORDER BY s.id, i.id;";

    sqlite3_stmt *stmt = NULL;

    if (sqlite3_prepare_v2(db, sql, -1, &stmt, NULL) != SQLITE_OK) {
        return MM_DATABASE_ERROR;
    }

    sqlite3_bind_int(stmt, 1, business_id);

    int result;

    while ((result = sqlite3_step(stmt)) == SQLITE_ROW && buffer.ok) {
        buffer_printf(&buffer, "%d,", sqlite3_column_int(stmt, 0));
        buffer_csv_text(&buffer, (const char *)sqlite3_column_text(stmt, 1));
        buffer_printf(&buffer, ",%s,%s,",
                      (const char *)sqlite3_column_text(stmt, 2),
                      (const char *)sqlite3_column_text(stmt, 3));
        buffer_csv_text(&buffer, (const char *)sqlite3_column_text(stmt, 4));
        buffer_printf(&buffer, ",%d", sqlite3_column_int(stmt, 5));

        for (int column = 6; column <= 12; column++) {
            buffer_printf(&buffer, ",");
            buffer_money(&buffer, sqlite3_column_int64(stmt, column), digits);
        }

        buffer_printf(&buffer, "\r\n");
    }

    sqlite3_finalize(stmt);

    if (!buffer.ok) {
        return MM_ERROR;
    }

    return result == SQLITE_DONE ? MM_SUCCESS : MM_DATABASE_ERROR;
}

MMStatus sales_export_products_csv(
    sqlite3 *db,
    int owner_user_id,
    int business_id,
    char *output,
    size_t capacity
)
{
    if (db == NULL || output == NULL || capacity == 0) {
        return MM_INVALID_INPUT;
    }

    output[0] = '\0';
    int digits = 2;

    if (!business_owned(db, owner_user_id, business_id, &digits)) {
        return MM_NOT_FOUND;
    }

    TextBuffer buffer = { output, capacity, 0, 1 };

    buffer_printf(&buffer,
        "product_id,product,cost_price,selling_price,stock,"
        "stock_value,units_sold,revenue,gross_profit\r\n");

    const char *sql =
        "SELECT p.id, p.name, p.cost_price_minor_units, "
        "p.selling_price_minor_units, p.stock_quantity, "
        "p.cost_price_minor_units * p.stock_quantity, "
        "COALESCE(SUM(CASE WHEN s.status = 'COMPLETED' "
        "THEN i.quantity END), 0), "
        "COALESCE(SUM(CASE WHEN s.status = 'COMPLETED' "
        "THEN i.line_total_minor_units END), 0), "
        "COALESCE(SUM(CASE WHEN s.status = 'COMPLETED' "
        "THEN i.line_total_minor_units - i.unit_cost_minor_units * i.quantity "
        "END), 0) "
        "FROM products p "
        "LEFT JOIN sale_items i ON i.product_id = p.id "
        "LEFT JOIN sales s ON s.id = i.sale_id "
        "WHERE p.business_id = ? GROUP BY p.id ORDER BY p.name;";

    sqlite3_stmt *stmt = NULL;

    if (sqlite3_prepare_v2(db, sql, -1, &stmt, NULL) != SQLITE_OK) {
        return MM_DATABASE_ERROR;
    }

    sqlite3_bind_int(stmt, 1, business_id);

    int result;

    while ((result = sqlite3_step(stmt)) == SQLITE_ROW && buffer.ok) {
        buffer_printf(&buffer, "%d,", sqlite3_column_int(stmt, 0));
        buffer_csv_text(&buffer, (const char *)sqlite3_column_text(stmt, 1));
        buffer_printf(&buffer, ",");
        buffer_money(&buffer, sqlite3_column_int64(stmt, 2), digits);
        buffer_printf(&buffer, ",");
        buffer_money(&buffer, sqlite3_column_int64(stmt, 3), digits);
        buffer_printf(&buffer, ",%d,", sqlite3_column_int(stmt, 4));
        buffer_money(&buffer, sqlite3_column_int64(stmt, 5), digits);
        buffer_printf(&buffer, ",%d,", sqlite3_column_int(stmt, 6));
        buffer_money(&buffer, sqlite3_column_int64(stmt, 7), digits);
        buffer_printf(&buffer, ",");
        buffer_money(&buffer, sqlite3_column_int64(stmt, 8), digits);
        buffer_printf(&buffer, "\r\n");
    }

    sqlite3_finalize(stmt);

    if (!buffer.ok) {
        return MM_ERROR;
    }

    return result == SQLITE_DONE ? MM_SUCCESS : MM_DATABASE_ERROR;
}
