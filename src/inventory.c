/*
 * inventory.c - Product & Inventory Management
 * Module owner: Abraham Hang Subba (69070503491)
 *
 * 1. Inventory operations (no input/output): used by the terminal menu
 *    below and by the web server (server.c).
 * 2. Terminal inventory menu and the "open website" helper.
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#ifdef _WIN32
#include <windows.h>        /* Sleep() */
#else
#include <unistd.h>         /* sleep() */
#endif

#include "inventory.h"
#include "reports.h"        /* app_root(), exe_dir() */

/* =====================================================================
 * 1. INVENTORY OPERATIONS (no input or output)
 * =================================================================== */

/* Demo data for the website when there is no saved file yet */
void inventory_init(Business *biz) {
    memset(biz, 0, sizeof(*biz));
    strcpy(biz->name, "FreshBrew Cafe");
    strcpy(biz->owner, "Abraham");
    strcpy(biz->currency, "THB");
    biz->starting_capital = 5000.0;
    biz->capital = 5000.0;

    biz->product_count = 2;
    biz->products[0] = (Product){1, "Coffee Beans", 4.50, 8.00, 120, 0};
    biz->products[1] = (Product){2, "Milk Tea", 2.00, 4.50, 8, 0};
}

int find_product(const Business *biz, int id) {
    int i;
    for (i = 0; i < biz->product_count; ++i) {
        if (biz->products[i].id == id) return i;
    }
    return -1;
}

double restock_cost(const Product *p, int units) {
    return p->cost_price * units;
}

int restock(Business *biz, int id, int units) {
    int index;
    double cost;

    if (units <= 0) return -1;
    index = find_product(biz, id);
    if (index < 0) return 0;

    cost = restock_cost(&biz->products[index], units);
    if (cost > biz->capital) return -2;

    biz->products[index].stock += units;
    biz->capital -= cost;
    return 1;
}

int count_low_stock(const Business *biz, int threshold) {
    int i, count = 0;
    for (i = 0; i < biz->product_count; ++i) {
        if (biz->products[i].stock < threshold) ++count;
    }
    return count;
}

int add_product(Business *biz, const char *name, double cost,
                double price, int stock) {
    int i, max_id = 0;
    Product *p;
    if (!name || !name[0] || strlen(name) >= MAX_NAME ||
        strchr(name, ',') || cost < 0.01 || price < 0.01 ||
        stock < 0 || biz->product_count >= MAX_PRODUCTS) return 0;

    for (i = 0; i < biz->product_count; ++i)
        if (biz->products[i].id > max_id) max_id = biz->products[i].id;

    p = &biz->products[biz->product_count++];
    p->id = max_id + 1;
    strcpy(p->name, name);
    p->cost_price = cost;
    p->selling_price = price;
    p->stock = stock;
    return p->id;
}

int update_product(Business *biz, int id, const char *name,
                   double cost, double price) {
    int index = find_product(biz, id);
    Product *p;
    if (index < 0) return 0;
    if (!name || !name[0] || strlen(name) >= MAX_NAME ||
        strchr(name, ',') || cost < 0.01 || price < 0.01) return -1;
    p = &biz->products[index];
    strcpy(p->name, name);
    p->cost_price = cost;
    p->selling_price = price;
    return 1;
}

int delete_product(Business *biz, int id) {
    int i, index = find_product(biz, id);
    if (index < 0) return 0;
    for (i = index; i < biz->product_count - 1; ++i)
        biz->products[i] = biz->products[i + 1];
    --biz->product_count;
    return 1;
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
