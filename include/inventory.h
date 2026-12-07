
/*
 * inventory.h - Product & Inventory Management
 * Module owner: Abraham Hang Subba (69070503491)
 */

#ifndef INVENTORY_H
#define INVENTORY_H

#include "common.h"

/* Inventory initialization and lookup */
void inventory_init(Business *biz);
int find_product(const Business *biz, int id);

/* Inventory calculations */
double restock_cost(const Product *p, int units);
int count_low_stock(const Business *biz, int threshold);

/* Inventory operations */
int restock(Business *biz, int id, int units);

int add_product(Business *biz, const char *name, double cost,
                double price, int stock);

int update_product(Business *biz, int id, const char *name,
                   double cost, double price);

int delete_product(Business *biz, int id);

/* Terminal menu: view, add, update, restock, delete, open website */
void inventory_menu(Business *biz);
void view_products(const Business *biz);

/* Starts the server and opens the inventory website in the browser */
void open_inventory_website(void);

/* Address of the website: must match PORT in server.c */
#define WEBSITE_URL "http://127.0.0.1:8000"

#endif
