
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
/* Insert one inventory movement into the unified ledger. */
static MMStatus insert_stock_movement(
    sqlite3 *db,
    int business_id,
    int product_id,
    const char *product_name,
    const char *movement_type,
    const char *direction,
    int quantity,
    int64_t unit_cost_minor_units,
    int64_t value_minor_units,
    int old_stock,
    int new_stock,
    const char *reason,
    const char *note
)
{
    const char *sql =
        "INSERT INTO stock_movements ("
        "business_id, product_id, product_name, "
        "movement_type, direction, quantity, "
        "unit_cost_minor_units, value_minor_units, "
        "old_stock, new_stock, reason, note"
        ") VALUES (?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?);";

    sqlite3_stmt *stmt = NULL;

    if (sqlite3_prepare_v2(db, sql, -1, &stmt, NULL) != SQLITE_OK) {
        return MM_DATABASE_ERROR;
    }

    sqlite3_bind_int(stmt, 1, business_id);
    sqlite3_bind_int(stmt, 2, product_id);
    sqlite3_bind_text(stmt, 3, product_name, -1, SQLITE_TRANSIENT);
    sqlite3_bind_text(stmt, 4, movement_type, -1, SQLITE_TRANSIENT);
    sqlite3_bind_text(stmt, 5, direction, -1, SQLITE_TRANSIENT);
    sqlite3_bind_int(stmt, 6, quantity);
    sqlite3_bind_int64(stmt, 7, unit_cost_minor_units);
    sqlite3_bind_int64(stmt, 8, value_minor_units);
    sqlite3_bind_int(stmt, 9, old_stock);
    sqlite3_bind_int(stmt, 10, new_stock);
    sqlite3_bind_text(stmt, 11, reason != NULL ? reason : "", -1,
                      SQLITE_TRANSIENT);
    sqlite3_bind_text(stmt, 12, note != NULL ? note : "", -1,
                      SQLITE_TRANSIENT);

    int result = sqlite3_step(stmt);

    sqlite3_finalize(stmt);

    return result == SQLITE_DONE ? MM_SUCCESS : MM_DATABASE_ERROR;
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

    /* Protect the inventory value calculation from overflow. */
    if (stock_quantity > 0 &&
        cost_price_minor_units > INT64_MAX / stock_quantity) {
        return MM_INVALID_INPUT;
    }

    if (sqlite3_exec(db, "BEGIN IMMEDIATE;", NULL, NULL, NULL)
        != SQLITE_OK) {
        return MM_DATABASE_ERROR;
    }

    MMStatus status = MM_DATABASE_ERROR;
    sqlite3_stmt *stmt = NULL;

    const char *sql =
        "INSERT INTO products "
        "(business_id, name, cost_price_minor_units, "
        "selling_price_minor_units, stock_quantity) "
        "SELECT id, ?, ?, ?, ? "
        "FROM businesses "
        "WHERE id = ? AND owner_user_id = ?;";

    if (sqlite3_prepare_v2(db, sql, -1, &stmt, NULL) != SQLITE_OK) {
        goto rollback;
    }

    sqlite3_bind_text(stmt, 1, name, -1, SQLITE_TRANSIENT);
    sqlite3_bind_int64(stmt, 2, cost_price_minor_units);
    sqlite3_bind_int64(stmt, 3, selling_price_minor_units);
    sqlite3_bind_int(stmt, 4, stock_quantity);
    sqlite3_bind_int(stmt, 5, business_id);
    sqlite3_bind_int(stmt, 6, owner_user_id);

    int result = sqlite3_step(stmt);
    int changes = sqlite3_changes(db);
    int product_id = (int)sqlite3_last_insert_rowid(db);

    sqlite3_finalize(stmt);
    stmt = NULL;

    if (result != SQLITE_DONE) {
        status = MM_DATABASE_ERROR;
        goto rollback;
    }

    if (changes != 1) {
        status = MM_NOT_FOUND;
        goto rollback;
    }

    /*
     * Record the starting inventory.
     * Zero starting stock does not create a movement.
     */
    if (stock_quantity > 0) {
        int64_t value =
            cost_price_minor_units * (int64_t)stock_quantity;

        status = insert_stock_movement(
            db,
            business_id,
            product_id,
            name,
            "INITIAL",
            "IN",
            stock_quantity,
            cost_price_minor_units,
            value,
            0,
            stock_quantity,
            "",
            "Initial product stock"
        );

        if (status != MM_SUCCESS) {
            goto rollback;
        }
    }

    if (sqlite3_exec(db, "COMMIT;", NULL, NULL, NULL) != SQLITE_OK) {
        status = MM_DATABASE_ERROR;
        goto rollback;
    }

    new_product->id = product_id;
    new_product->business_id = business_id;
    snprintf(new_product->name, sizeof(new_product->name), "%s", name);
    new_product->cost_price_minor_units = cost_price_minor_units;
    new_product->selling_price_minor_units = selling_price_minor_units;
    new_product->stock_quantity = stock_quantity;

    return MM_SUCCESS;

rollback:
    if (stmt != NULL) {
        sqlite3_finalize(stmt);
    }

    sqlite3_exec(db, "ROLLBACK;", NULL, NULL, NULL);
    return status;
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
    if (db == NULL ||
        owner_user_id <= 0 ||
        business_id <= 0 ||
        product_id <= 0 ||
        quantity <= 0) {
        return MM_INVALID_INPUT;
    }

    if (sqlite3_exec(db, "BEGIN IMMEDIATE;", NULL, NULL, NULL)
        != SQLITE_OK) {
        return MM_DATABASE_ERROR;
    }

    MMStatus status = MM_DATABASE_ERROR;
    sqlite3_stmt *stmt = NULL;

    char product_name[MAX_NAME_LENGTH];
    int64_t unit_cost = 0;
    int old_stock = 0;

    /* Retrieve the product and verify business ownership. */
    const char *select_sql =
        "SELECT p.name, p.cost_price_minor_units, p.stock_quantity "
        "FROM products p "
        "JOIN businesses b ON b.id = p.business_id "
        "WHERE p.id = ? AND p.business_id = ? "
        "AND b.owner_user_id = ?;";

    if (sqlite3_prepare_v2(db, select_sql, -1, &stmt, NULL) != SQLITE_OK) {
        goto rollback;
    }

    sqlite3_bind_int(stmt, 1, product_id);
    sqlite3_bind_int(stmt, 2, business_id);
    sqlite3_bind_int(stmt, 3, owner_user_id);

    int result = sqlite3_step(stmt);

    if (result == SQLITE_DONE) {
        sqlite3_finalize(stmt);
        stmt = NULL;
        status = MM_NOT_FOUND;
        goto rollback;
    }

    if (result != SQLITE_ROW) {
        goto rollback;
    }

    snprintf(
        product_name,
        sizeof(product_name),
        "%s",
        (const char *)sqlite3_column_text(stmt, 0)
    );

    unit_cost = sqlite3_column_int64(stmt, 1);
    old_stock = sqlite3_column_int(stmt, 2);

    sqlite3_finalize(stmt);
    stmt = NULL;

    /* Prevent stock quantity overflow. */
    if (old_stock > INT_MAX - quantity) {
        status = MM_INVALID_INPUT;
        goto rollback;
    }

    /* Prevent inventory value overflow. */
    if (unit_cost > INT64_MAX / quantity) {
        status = MM_INVALID_INPUT;
        goto rollback;
    }

    int new_stock = old_stock + quantity;
    int64_t movement_value = unit_cost * (int64_t)quantity;

    /* Update the product's stock. */
    const char *update_sql =
        "UPDATE products "
        "SET stock_quantity = ? "
        "WHERE id = ? AND business_id = ?;";

    if (sqlite3_prepare_v2(db, update_sql, -1, &stmt, NULL) != SQLITE_OK) {
        goto rollback;
    }

    sqlite3_bind_int(stmt, 1, new_stock);
    sqlite3_bind_int(stmt, 2, product_id);
    sqlite3_bind_int(stmt, 3, business_id);

    result = sqlite3_step(stmt);
    int changes = sqlite3_changes(db);

    sqlite3_finalize(stmt);
    stmt = NULL;

    if (result != SQLITE_DONE || changes != 1) {
        goto rollback;
    }

    /* Record the incoming inventory movement. */
    status = insert_stock_movement(
        db,
        business_id,
        product_id,
        product_name,
        "RESTOCK",
        "IN",
        quantity,
        unit_cost,
        movement_value,
        old_stock,
        new_stock,
        "",
        "Product restocked"
    );

    if (status != MM_SUCCESS) {
        goto rollback;
    }

    if (sqlite3_exec(db, "COMMIT;", NULL, NULL, NULL) != SQLITE_OK) {
        status = MM_DATABASE_ERROR;
        goto rollback;
    }

    return MM_SUCCESS;

rollback:
    if (stmt != NULL) {
        sqlite3_finalize(stmt);
    }

    sqlite3_exec(db, "ROLLBACK;", NULL, NULL, NULL);
    return status;
}


MMStatus inventory_remove_stock(
    sqlite3 *db,
    int owner_user_id,
    int business_id,
    int product_id,
    int quantity,
    const char *reason,
    const char *note
) {
    if (db == NULL || owner_user_id <= 0 ||
        business_id <= 0 || product_id <= 0 ||
        quantity <= 0 || reason == NULL) {
        return MM_INVALID_INPUT;
    }

    if (strcmp(reason, "DAMAGED") != 0 &&
        strcmp(reason, "EXPIRED") != 0 &&
        strcmp(reason, "LOST") != 0 &&
        strcmp(reason, "OTHER") != 0) {
        return MM_INVALID_INPUT;
    }

    if (note == NULL) {
        note = "";
    }

    if (sqlite3_exec(db, "BEGIN IMMEDIATE;", NULL, NULL, NULL)
        != SQLITE_OK) {
        return MM_DATABASE_ERROR;
    }

    MMStatus status = MM_DATABASE_ERROR;
    sqlite3_stmt *stmt = NULL;

    const char *select_sql =
        "SELECT p.name, p.cost_price_minor_units, p.stock_quantity "
        "FROM products p "
        "JOIN businesses b ON b.id = p.business_id "
        "WHERE p.id = ? AND p.business_id = ? "
        "AND b.owner_user_id = ?;";

    if (sqlite3_prepare_v2(
            db, select_sql, -1, &stmt, NULL) != SQLITE_OK) {
        goto rollback;
    }

    sqlite3_bind_int(stmt, 1, product_id);
    sqlite3_bind_int(stmt, 2, business_id);
    sqlite3_bind_int(stmt, 3, owner_user_id);

    int result = sqlite3_step(stmt);

    if (result == SQLITE_DONE) {
        sqlite3_finalize(stmt);
        stmt = NULL;
        status = MM_NOT_FOUND;
        goto rollback;
    }

    if (result != SQLITE_ROW) {
        goto rollback;
    }

    const unsigned char *name = sqlite3_column_text(stmt, 0);
    int64_t unit_cost = sqlite3_column_int64(stmt, 1);
    int old_stock = sqlite3_column_int(stmt, 2);

    char product_name[MAX_NAME_LENGTH];

    snprintf(
        product_name,
        sizeof(product_name),
        "%s",
        name ? (const char *)name : ""
    );

    sqlite3_finalize(stmt);
    stmt = NULL;

    if (old_stock < quantity) {
        status = MM_INVALID_INPUT;
        goto rollback;
    }

    if (unit_cost > 0 &&
        (int64_t)quantity > INT64_MAX / unit_cost) {
        status = MM_INVALID_INPUT;
        goto rollback;
    }

    int new_stock = old_stock - quantity;
    int64_t value = unit_cost * (int64_t)quantity;

    const char *update_sql =
        "UPDATE products SET stock_quantity = ? "
        "WHERE id = ? AND business_id = ?;";

    if (sqlite3_prepare_v2(
            db, update_sql, -1, &stmt, NULL) != SQLITE_OK) {
        goto rollback;
    }

    sqlite3_bind_int(stmt, 1, new_stock);
    sqlite3_bind_int(stmt, 2, product_id);
    sqlite3_bind_int(stmt, 3, business_id);

    result = sqlite3_step(stmt);
    int changes = sqlite3_changes(db);

    sqlite3_finalize(stmt);
    stmt = NULL;

    if (result != SQLITE_DONE || changes != 1) {
        goto rollback;
    }

    status = insert_stock_movement(
        db,
        business_id,
        product_id,
        product_name,
        "REMOVAL",
        "OUT",
        quantity,
        unit_cost,
        value,
        old_stock,
        new_stock,
        reason,
        note
    );

    if (status != MM_SUCCESS) {
        goto rollback;
    }

    if (sqlite3_exec(db, "COMMIT;", NULL, NULL, NULL) != SQLITE_OK) {
        status = MM_DATABASE_ERROR;
        goto rollback;
    }

    return MM_SUCCESS;

rollback:
    if (stmt != NULL) {
        sqlite3_finalize(stmt);
    }

    sqlite3_exec(db, "ROLLBACK;", NULL, NULL, NULL);
    return status;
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

/* List the latest stock movements of a business (newest first). */
MMStatus inventory_list_movements(
    sqlite3 *db,
    int owner_user_id,
    int business_id,
    StockMovement *movements,
    size_t capacity,
    size_t *count
)
{
    if (db == NULL || movements == NULL || count == NULL ||
        owner_user_id <= 0 || business_id <= 0) {
        return MM_INVALID_INPUT;
    }

    *count = 0;

    const char *sql =
        "SELECT m.id, COALESCE(m.product_id, 0), m.product_name, "
        "m.movement_type, m.direction, m.quantity, m.value_minor_units, "
        "m.old_stock, m.new_stock, m.note, "
        "datetime(m.created_at, 'localtime') "
        "FROM stock_movements m "
        "JOIN businesses b ON b.id = m.business_id "
        "WHERE m.business_id = ? AND b.owner_user_id = ? "
        "ORDER BY m.id DESC LIMIT ?;";

    sqlite3_stmt *stmt = NULL;

    if (sqlite3_prepare_v2(db, sql, -1, &stmt, NULL) != SQLITE_OK) {
        return MM_DATABASE_ERROR;
    }

    sqlite3_bind_int(stmt, 1, business_id);
    sqlite3_bind_int(stmt, 2, owner_user_id);
    sqlite3_bind_int64(stmt, 3, (sqlite3_int64)capacity);

    int result;

    while ((result = sqlite3_step(stmt)) == SQLITE_ROW &&
           *count < capacity) {
        StockMovement *m = &movements[*count];
        const unsigned char *text;

        m->id = sqlite3_column_int(stmt, 0);
        m->product_id = sqlite3_column_int(stmt, 1);
        text = sqlite3_column_text(stmt, 2);
        snprintf(m->product_name, sizeof(m->product_name), "%s",
                 text ? (const char *)text : "");
        text = sqlite3_column_text(stmt, 3);
        snprintf(m->movement_type, sizeof(m->movement_type), "%s",
                 text ? (const char *)text : "");
        text = sqlite3_column_text(stmt, 4);
        snprintf(m->direction, sizeof(m->direction), "%s",
                 text ? (const char *)text : "");
        m->quantity = sqlite3_column_int(stmt, 5);
        m->value_minor_units = sqlite3_column_int64(stmt, 6);
        m->old_stock = sqlite3_column_int(stmt, 7);
        m->new_stock = sqlite3_column_int(stmt, 8);
        text = sqlite3_column_text(stmt, 9);
        snprintf(m->note, sizeof(m->note), "%s",
                 text ? (const char *)text : "");
        text = sqlite3_column_text(stmt, 10);
        snprintf(m->created_at, sizeof(m->created_at), "%s",
                 text ? (const char *)text : "");
        (*count)++;
    }

    sqlite3_finalize(stmt);

    return (result == SQLITE_DONE || result == SQLITE_ROW)
        ? MM_SUCCESS : MM_DATABASE_ERROR;
}

/* =====================================================================
 * 2. TERMINAL MENU
 * =================================================================== */

void view_products(const Business *biz)
{
    int i;

    if (biz->product_count == 0) {
        printf("  No products yet.\n");
        return;
    }

    printf("\n%-4s %-20s %10s %10s %8s  %s\n",
           "ID", "Name", "Cost", "Price", "Stock", "Status");
    print_line();
    for (i = 0; i < biz->product_count; i++) {
        const Product *p = &biz->products[i];
        printf("%-4d %-20.20s %10.2f %10.2f %8d  %s\n",
               p->id, p->name, p->cost_price, p->selling_price, p->stock,
               p->stock < LOW_STOCK ? "LOW STOCK" : "OK");
    }
    printf("Prices in %s | Capital: %.2f | Low-stock products (below %d): %d\n",
           biz->currency, biz->capital, LOW_STOCK, count_low_stock(biz, LOW_STOCK));
}

/* Asks for a product name until it is valid (not empty, no commas) */
static void ask_name(char name[])
{
    while (1) {
        read_line("Product name   : ", name, MAX_NAME);
        if (name[0] == '\0' || name[0] == ' ')
            printf("  Name cannot be empty.\n");
        else if (strchr(name, ',') != NULL)
            printf("  Name cannot contain commas.\n");
        else
            return;
    }
}

static void add_product_menu(Business *biz)
{
    char name[MAX_NAME];
    double cost, price;
    int stock, id;

    ask_name(name);
    cost  = read_double("Cost price     : ", 0.01);
    price = read_double("Selling price  : ", 0.01);
    if (price < cost)
        printf("  Warning: selling price is below cost price.\n");
    stock = read_int("Initial stock  : ", 0, 100000);

    id = add_product(biz, name, cost, price, stock);
    if (id > 0)
        printf("  Product #%d \"%s\" added.\n", id, name);
    else
        printf("  Could not add the product (list full?).\n");
}

static void update_product_menu(Business *biz)
{
    char name[MAX_NAME];
    double cost, price;
    int id = read_int("Product ID     : ", 1, 1000000);

    if (find_product(biz, id) < 0) {
        printf("  Product not found.\n");
        return;
    }
    ask_name(name);
    cost  = read_double("New cost price : ", 0.01);
    price = read_double("New sell price : ", 0.01);

    if (update_product(biz, id, name, cost, price) == 1)
        printf("  Product #%d updated.\n", id);
    else
        printf("  Invalid values, nothing changed.\n");
}

static void restock_menu(Business *biz)
{
    int id = read_int("Product ID     : ", 1, 1000000);
    int index = find_product(biz, id);
    int units, result;

    if (index < 0) {
        printf("  Product not found.\n");
        return;
    }
    units = read_int("Units to add   : ", 1, 100000);
    printf("  Cost: %.2f %s (capital %.2f %s)\n",
           restock_cost(&biz->products[index], units), biz->currency,
           biz->capital, biz->currency);

    result = restock(biz, id, units);
    if (result == 1)
        printf("  Restocked. New stock %d, capital %.2f %s.\n",
               biz->products[index].stock, biz->capital, biz->currency);
    else if (result == -2)
        printf("  Not enough capital for this restock.\n");
    else
        printf("  Restock failed.\n");
}

static void delete_menu(Business *biz)
{
    int id = read_int("Product ID     : ", 1, 1000000);

    if (find_product(biz, id) < 0) {
        printf("  Product not found.\n");
        return;
    }
    if (read_int("Delete it? (1 = yes, 0 = no): ", 0, 1) == 1 &&
        delete_product(biz, id) == 1)
        printf("  Product #%d deleted.\n", id);
}

void inventory_menu(Business *biz)
{
    int choice;

    do {
        printf("\n-- Product & Inventory --\n");
        printf(" 1. View products\n 2. Add product\n 3. Update product\n");
        printf(" 4. Restock product\n 5. Delete product\n");
        printf(" 6. Open inventory website\n 0. Back\n");
        choice = read_int("Choice: ", 0, 6);

        switch (choice) {
        case 1: view_products(biz);       break;
        case 2: add_product_menu(biz);    break;
        case 3: update_product_menu(biz); break;
        case 4: restock_menu(biz);        break;
        case 5: delete_menu(biz);         break;
        case 6:
            sync_save(biz);               /* website reads the CSV file */
            open_inventory_website();
            break;
        }
    } while (choice != 0);
}

void open_inventory_website(void)
{
    char command[3 * MAX_PATH_LEN];
    int result;

    printf("\nStarting MarketMind inventory server...\n");

    /* server(.exe) is built next to marketmind(.exe); it finds the
     * project folder (data/ and public/) by itself */
#ifdef _WIN32
    snprintf(command, sizeof command,
             "start \"MarketMind Server\" /D \"%s\" \"%s\\server.exe\"",
             app_root(), exe_dir());
    result = system(command);
    if (result != 0) {
        printf("Could not start server.exe. Build it with: make\n");
        return;
    }
    Sleep(1500);
    result = system("start \"\" \"" WEBSITE_URL "\"");
#else
    snprintf(command, sizeof command,
             "cd \"%s\" && \"%s/server\" > /dev/null 2>&1 &",
             app_root(), exe_dir());
    result = system(command);
    if (result != 0) {
        printf("Could not start the inventory server. Build it with: make\n");
        return;
    }
    sleep(1);
    result = system("xdg-open \"" WEBSITE_URL "\" > /dev/null 2>&1");
#endif

    if (result != 0) {
        printf("Could not automatically open the browser.\n");
        printf("Visit: %s\n", WEBSITE_URL);
    } else {
        printf("Inventory website: %s\n", WEBSITE_URL);
    }
}
