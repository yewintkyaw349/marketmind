/*
 * sales_test.c - checks sales, refunds, analytics, CSV export and
 * the pricing simulation against a fresh database in memory.
 *
 * Build and run from the project folder:  make test
 */

#include <stdio.h>
#include <string.h>

#include "database.h"
#include "auth.h"
#include "business.h"
#include "inventory.h"
#include "sales.h"
#include "simulation.h"

static int failures = 0;

static void check(int condition, const char *name)
{
    printf("%s %s\n", condition ? "[PASS]" : "[FAIL]", name);
    if (!condition) failures++;
}

int main(void)
{
    sqlite3 *db = NULL;
    User user;
    Business shop;
    Product hoodie, shoes;

    /* ":memory:" = a brand new database that disappears afterwards. */
    if (database_open(&db, ":memory:") != MM_SUCCESS ||
        database_initialize(db, SCHEMA_PATH) != MM_SUCCESS) {
        printf("[FAIL] Could not create the test database.\n");
        return 1;
    }

    check(auth_register(db, "tester", "tester@example.com",
                        "a-long-test-password", &user) == MM_SUCCESS,
          "register a user");
    check(business_create(db, user.id, "Test Shop", 100000, &shop)
          == MM_SUCCESS, "create a business with 1,000.00 capital");
    check(inventory_add_product(db, user.id, shop.id, "Hoodie", 25000, 45000,
                                20, &hoodie) == MM_SUCCESS, "add Hoodie x20");
    check(inventory_add_product(db, user.id, shop.id, "Shoes", 50000, 85000,
                                10, &shoes) == MM_SUCCESS, "add Shoes x10");

    /* A sale with two products and a discount. */
    SaleLineInput lines[] = { { hoodie.id, 3 }, { shoes.id, 2 } };
    Sale sale;

    check(sales_create(db, user.id, shop.id, lines, 2, 5000, "QR", "test",
                       &sale) == MM_SUCCESS, "create a sale");
    check(sale.subtotal_minor_units == 305000, "subtotal = 3x450 + 2x850");
    check(sale.total_minor_units == 300000, "total after 50.00 discount");
    check(sale.gross_profit_minor_units == 125000, "gross profit = total - cost");

    Product after;
    inventory_get_product(db, user.id, shop.id, hoodie.id, &after);
    check(after.stock_quantity == 17, "stock goes down 20 -> 17");

    Business money_after;
    business_get(db, user.id, shop.id, &money_after);
    check(money_after.current_capital_minor_units == 400000,
          "capital goes up by the sale total");

    /* Invalid sales are refused and change nothing. */
    SaleLineInput too_many[] = { { hoodie.id, 999 } };
    check(sales_create(db, user.id, shop.id, too_many, 1, 0, "CASH", "",
                       NULL) == MM_INVALID_INPUT, "refuse more than in stock");

    SaleLineInput twice[] = { { hoodie.id, 1 }, { hoodie.id, 1 } };
    check(sales_create(db, user.id, shop.id, twice, 2, 0, "CASH", "", NULL)
          == MM_INVALID_INPUT, "refuse the same product twice");

    check(sales_create(db, user.id, shop.id, lines, 2, 999999999, "CASH", "",
                       NULL) == MM_INVALID_INPUT,
          "refuse a discount bigger than the subtotal");

    check(sales_create(db, user.id, shop.id, lines, 2, 0, "BITCOIN", "", NULL)
          == MM_INVALID_INPUT, "refuse an unknown payment method");

    check(sales_create(db, user.id + 1, shop.id, lines, 2, 0, "CASH", "",
                       NULL) == MM_NOT_FOUND,
          "another user cannot sell from this shop");

    inventory_get_product(db, user.id, shop.id, hoodie.id, &after);
    check(after.stock_quantity == 17, "failed sales leave stock alone");

    /* Summary and top products. */
    SalesSummary summary;
    check(sales_get_summary(db, user.id, shop.id, &summary) == MM_SUCCESS &&
          summary.total_transactions == 1 && summary.total_units == 5 &&
          summary.today_revenue_minor_units == 300000,
          "summary counts today's sale");

    TopProduct top[5];
    size_t top_count = 0;
    sales_get_top_products(db, user.id, shop.id, top, 5, &top_count);
    check(top_count == 2 && strcmp(top[0].product_name, "Hoodie") == 0,
          "Hoodie is the best seller");

    DailySales daily[14];
    size_t days = 0;
    sales_get_daily(db, user.id, shop.id, 14, daily, 14, &days);
    check(days == 14 && daily[13].revenue_minor_units == 300000,
          "14-day chart ends with today's revenue");

    /* CSV export. */
    static char csv[65536];
    check(sales_export_csv(db, user.id, shop.id, csv, sizeof(csv))
          == MM_SUCCESS && strstr(csv, "\"Hoodie\",3,450.00") != NULL,
          "sales CSV has the Hoodie line");

    /* Pricing simulation (uses sales history as demand). */
    PricingSimulation sim;
    check(simulation_pricing(db, user.id, shop.id, hoodie.id, 0, 1.5, 0, &sim)
          == MM_SUCCESS && sim.base_demand == 3 && sim.count == 5,
          "pricing simulation uses 30-day sales as demand");
    check(estimate_demand(100, 1000, 1100, 1.5) == 85,
          "10% price rise with elasticity 1.5 -> 15% less demand");

    /* Refund puts everything back. */
    check(sales_refund(db, user.id, shop.id, sale.id) == MM_SUCCESS,
          "refund the sale");
    inventory_get_product(db, user.id, shop.id, hoodie.id, &after);
    business_get(db, user.id, shop.id, &money_after);
    check(after.stock_quantity == 20 &&
          money_after.current_capital_minor_units == 100000,
          "refund restores stock and capital");
    check(sales_refund(db, user.id, shop.id, sale.id) == MM_INVALID_INPUT,
          "cannot refund twice");

    database_close(&db);

    printf("\n%s: %d failure(s)\n", failures ? "FAILED" : "ALL SALES TESTS PASSED",
           failures);
    return failures ? 1 : 0;
}
