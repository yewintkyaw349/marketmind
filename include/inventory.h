
#ifndef INVENTORY_H
#define INVENTORY_H

#include "common.h"
#include <sqlite3.h>
#include <stdint.h>

typedef struct {
    int id;
    int business_id;
    char name[MAX_NAME_LENGTH];
    int64_t cost_price_minor_units;
    int64_t selling_price_minor_units;
    int stock_quantity;
} Product;

MMStatus inventory_add_product(
    sqlite3 *db,
    int owner_user_id,
    int business_id,
    const char *name,
    int64_t cost_price_minor_units,
    int64_t selling_price_minor_units,
    int stock_quantity,
    Product *new_product
);

MMStatus inventory_get_product(
    sqlite3 *db,
    int owner_user_id,
    int business_id,
    int product_id,
    Product *product
);

MMStatus inventory_list_products(
    sqlite3 *db,
    int owner_user_id,
    int business_id,
    Product *products,
    size_t capacity,
    size_t *count
);

MMStatus inventory_update_product(
    sqlite3 *db,
    int owner_user_id,
    int business_id,
    int product_id,
    int64_t cost_price_minor_units,
    int64_t selling_price_minor_units
);

MMStatus inventory_restock_product(
    sqlite3 *db,
    int owner_user_id,
    int business_id,
    int product_id,
    int quantity
);
MMStatus inventory_remove_stock(
    sqlite3 *db,
    int owner_user_id,
    int business_id,
    int product_id,
    int quantity,
    const char *reason,
    const char *note
);

MMStatus inventory_remove_product(
    sqlite3 *db,
    int owner_user_id,
    int business_id,
    int product_id
);



/* One row of the stock movement ledger (newest first). */
typedef struct {
    int id;
    int product_id;
    char product_name[MAX_NAME_LENGTH];
    char movement_type[16];
    char direction[4];
    int quantity;
    int64_t value_minor_units;
    int old_stock;
    int new_stock;
    char note[128];
    char created_at[32];
} StockMovement;

MMStatus inventory_list_movements(
    sqlite3 *db,
    int owner_user_id,
    int business_id,
    StockMovement *movements,
    size_t capacity,
    size_t *count
);

/* Terminal menu: view, add, update, restock, delete, open website */
void inventory_menu(Business *biz);
void view_products(const Business *biz);

/* Starts the server and opens the inventory website in the browser */
void open_inventory_website(void);

/* Address of the website: must match PORT in server.c */
#define WEBSITE_URL "http://127.0.0.1:8000"

#endif
