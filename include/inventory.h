/*
 * inventory.h - Product & Inventory Management (Member 3)
 * Module owner: Abraham Hang Subba (69070503491)
 */
#ifndef INVENTORY_H
#define INVENTORY_H

#include "common.h"

void inventory_menu(Business *biz);
int  add_product(Business *biz);
void view_products(const Business *biz);
void update_product(Business *biz);
void restock_product(Business *biz);
int  find_product(const Business *biz, int id);

#endif
