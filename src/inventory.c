#include "inventory.h"
#include <string.h>

void inventory_init(Business *biz) {
    memset(biz, 0, sizeof(*biz));
    strcpy(biz->name, "FreshBrew Cafe");
    strcpy(biz->owner, "Abraham");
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
