/*
 * sales.h - Sales transactions, sales analytics and CSV export
 *
 * A sale is one checkout. It can hold several products.
 * Creating a sale:
 *   - checks that every product exists and has enough stock
 *   - copies the price and cost at the time of sale
 *   - lowers product stock and writes SALE stock movements
 *   - adds the sale total to the business capital
 * Refunding a sale puts the stock back and takes the money out again.
 * Everything happens inside one database transaction.
 */

#ifndef SALES_H
#define SALES_H

#include "common.h"
#include <sqlite3.h>
#include <stdint.h>
#include <stddef.h>

#define SALES_MAX_LINES 50
#define SALES_PAYMENT_LENGTH 16
#define SALES_STATUS_LENGTH 16
#define SALES_NOTE_LENGTH 200
#define SALES_DATE_LENGTH 32

/* One product line the cashier wants to sell. */
typedef struct {
    int product_id;
    int quantity;
} SaleLineInput;

/* One saved sale (checkout). */
typedef struct {
    int id;
    int business_id;
    int64_t subtotal_minor_units;
    int64_t discount_minor_units;
    int64_t total_minor_units;
    int64_t cost_total_minor_units;
    int64_t gross_profit_minor_units;
    int item_count;
    int unit_count;
    char payment_method[SALES_PAYMENT_LENGTH];
    char status[SALES_STATUS_LENGTH];
    char note[SALES_NOTE_LENGTH];
    char created_at[SALES_DATE_LENGTH];
} Sale;

/* One product inside a saved sale. */
typedef struct {
    int id;
    int sale_id;
    int product_id; /* 0 if the product was deleted later */
    char product_name[MAX_NAME_LENGTH];
    int quantity;
    int64_t unit_price_minor_units;
    int64_t unit_cost_minor_units;
    int64_t line_total_minor_units;
} SaleItem;

/* Totals for today and for all time (refunded sales are left out). */
typedef struct {
    int64_t today_revenue_minor_units;
    int64_t today_profit_minor_units;
    int today_transactions;
    int today_units;

    int64_t total_revenue_minor_units;
    int64_t total_cost_minor_units;
    int64_t total_profit_minor_units;
    int total_transactions;
    int total_units;
    int refunded_transactions;
} SalesSummary;

/* Sales for one calendar day (local time). */
typedef struct {
    char date[11]; /* YYYY-MM-DD */
    int64_t revenue_minor_units;
    int64_t profit_minor_units;
    int transactions;
    int units;
} DailySales;

/* Best-selling products. */
typedef struct {
    int product_id;
    char product_name[MAX_NAME_LENGTH];
    int units;
    int64_t revenue_minor_units;
    int64_t profit_minor_units;
} TopProduct;

/* Payment methods accepted by sales_create(). */
int sales_valid_payment_method(const char *method);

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
);

MMStatus sales_get(
    sqlite3 *db,
    int owner_user_id,
    int business_id,
    int sale_id,
    Sale *sale
);

/* Newest sales first. */
MMStatus sales_list(
    sqlite3 *db,
    int owner_user_id,
    int business_id,
    Sale *sales,
    size_t capacity,
    size_t *count
);

MMStatus sales_get_items(
    sqlite3 *db,
    int owner_user_id,
    int business_id,
    int sale_id,
    SaleItem *items,
    size_t capacity,
    size_t *count
);

/* Refund a completed sale: stock goes back, money comes out. */
MMStatus sales_refund(
    sqlite3 *db,
    int owner_user_id,
    int business_id,
    int sale_id
);

MMStatus sales_get_summary(
    sqlite3 *db,
    int owner_user_id,
    int business_id,
    SalesSummary *summary
);

/* The last `days` days, oldest first, including days with no sales. */
MMStatus sales_get_daily(
    sqlite3 *db,
    int owner_user_id,
    int business_id,
    int days,
    DailySales *daily,
    size_t capacity,
    size_t *count
);

MMStatus sales_get_top_products(
    sqlite3 *db,
    int owner_user_id,
    int business_id,
    TopProduct *products,
    size_t capacity,
    size_t *count
);

/* Units of one product sold in the last `days` days. */
MMStatus sales_units_sold_recently(
    sqlite3 *db,
    int owner_user_id,
    int business_id,
    int product_id,
    int days,
    int *units
);

/*
 * CSV export. The text is written into `output` (always
 * null-terminated). Money is written in major units, e.g. 12.50.
 * Returns MM_ERROR if the buffer is too small.
 */
MMStatus sales_export_csv(
    sqlite3 *db,
    int owner_user_id,
    int business_id,
    char *output,
    size_t capacity
);

MMStatus sales_export_products_csv(
    sqlite3 *db,
    int owner_user_id,
    int business_id,
    char *output,
    size_t capacity
);

#endif
