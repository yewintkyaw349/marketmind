/*
 * inventory.c - Product & Inventory Management (Member 3)
 * Module owner: Abraham Hang Subba (69070503491)
 *
 * Status: add and view are working, stock tracking is in place.
 * Update and restock are still being implemented.
 */
#include <stdio.h>
#include "inventory.h"

int find_product(const Business *biz, int id)
{
    int i;
    for (i = 0; i < biz->product_count; i++)
        if (biz->products[i].id == id)
            return i;
    return -1;
}

int add_product(Business *biz)
{
    Product *p;

    if (biz->product_count >= MAX_PRODUCTS) {
        printf("  Product list is full.\n");
        return 0;
    }

    p = &biz->products[biz->product_count];
    p->id = biz->product_count + 1;

    read_line("Product name   : ", p->name, MAX_NAME);
    p->cost_price    = read_double("Cost price     : ", 0.01);
    p->selling_price = read_double("Selling price  : ", 0.01);
    if (p->selling_price < p->cost_price)
        printf("  Warning: selling price is below cost price.\n");
    p->stock = read_int("Initial stock  : ", 0, 100000);

    biz->product_count++;
    printf("  Product #%d \"%s\" added.\n", p->id, p->name);
    return 1;
}

void view_products(const Business *biz)
{
    int i;

    if (biz->product_count == 0) {
        printf("  No products yet.\n");
        return;
    }

    printf("\n%-4s %-18s %10s %10s %8s\n", "ID", "Name", "Cost", "Price", "Stock");
    print_line();
    for (i = 0; i < biz->product_count; i++) {
        const Product *p = &biz->products[i];
        printf("%-4d %-18s %10.2f %10.2f %8d\n",
               p->id, p->name, p->cost_price, p->selling_price, p->stock);
    }
}

void update_product(Business *biz)
{
    /* TODO (week 3): let the user change name, cost and selling price */
    (void)biz;
    printf("  [Update product is still in development]\n");
}

void restock_product(Business *biz)
{
    /* TODO (week 3): add units and deduct restock cost from capital */
    (void)biz;
    printf("  [Restock is still in development]\n");
}

void inventory_menu(Business *biz)
{
    int choice;

    do {
        printf("\n-- Product & Inventory --\n");
        printf(" 1. Add product\n 2. View products\n");
        printf(" 3. Update product\n 4. Restock product\n 0. Back\n");
        choice = read_int("Choice: ", 0, 4);

        switch (choice) {
        case 1: add_product(biz);     break;
        case 2: view_products(biz);   break;
        case 3: update_product(biz);  break;
        case 4: restock_product(biz); break;
        }
    } while (choice != 0);
}
