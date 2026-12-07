
/*
 * inventory.h - Inventory management declarations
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

#endif
