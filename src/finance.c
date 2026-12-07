/*
  finance.c - Finance calculations and market events (Worksheet 4)
  Module owner: Aung Thura Htun (69070503459)

  PART 1: calculation functions  (no printf, no input)
  PART 2: menu functions         (all printing and input happen here)
 */
#include <stdio.h>
#include <math.h>       /* ceil() - link with -lm */
#include <limits.h>     /* INT_MAX */

#include "common.h"
#include "inventory.h"  // find_product() 
#include "finance.h"

 // PART 1: CALCULATIONS


// Money received = units sold x selling price 
double calc_revenue(const Product *p)
{
    if (p == NULL)
    {
        return 0.0;
    }
    return p->units_sold * p->selling_price;
}

// Money spent = units sold x cost price 
double calc_cost(const Product *p)
{
    if (p == NULL)
    {
        return 0.0;
    }
    return p->units_sold * p->cost_price;
}

// Profit = revenue - cost 
double calc_profit(const Product *p)
{
    return calc_revenue(p) - calc_cost(p);
}

// Margin % = profit / revenue x 100 
double calc_margin(double revenue, double profit)
{
    if (revenue <= 0)                       /* no revenue: avoid dividing by 0 */
    {
        return 0.0;
    }
    return profit / revenue * 100.0;
}

/* 
  Rounds a money value to 2 decimal places.
  4.954 -> 495.4 + 0.5 = 495.9 -> (int) 495 -> 4.95
  4.956 -> 495.6 + 0.5 = 496.1 -> (int) 496 -> 4.96
  (int) cuts off the decimals; 
  Why add 0.5 first? To round to the nearest cent instead of always rounding down.
  Negative values are rounded the same way, away from zero.
  floor() is used instead of an (int) cast so large amounts don't overflow.
*/
double round2(double value)
{
    if (value < 0)
    {
        return -floor(-value * 100 + 0.5) / 100.0;
    }
    return floor(value * 100 + 0.5) / 100.0;
}

// Inflation: every cost price goes up by rate %.
// If pass_to_price is 1, every selling price goes up too. 
int apply_inflation(Business *biz, double rate, int pass_to_price)
{
    // check the input before changing anything
    if (biz == NULL || rate < 0 || rate > 100)
    {
        return -1;
    }

    double factor = 1 + rate / 100.0;       // 10% -> x 1.10 

    for (int i = 0; i < biz->product_count; i++)
    {
        biz->products[i].cost_price = round2(biz->products[i].cost_price * factor);

        if (pass_to_price == 1)
        {
            biz->products[i].selling_price = round2(biz->products[i].selling_price * factor);
        }
    }

    return biz->product_count;              // number of products changed
}

/*
  Supply disruption: a percentage of stock is lost.
  product_id 0 = every product, else only one specific product. 
*/
int apply_supply_disruption(Business *biz, int product_id, double percent_lost)
{
    // check the input before changing anything
    if (biz == NULL || percent_lost < 0 || percent_lost > 100)
    {
        return -1;
    }

    int total_lost = 0;

    if (product_id == 0)                    // for every product 
    {
        for (int i = 0; i < biz->product_count; i++)
        {
            /*
              multiply BEFORE dividing:
              100 * 29 / 100.0 = 29.0 -> 29  (correct)
              100 * (29 / 100.0) = 28.99999... -> 28  (wrong)
            */
            int lost = (int)(biz->products[i].stock * percent_lost / 100.0);

            biz->products[i].stock = biz->products[i].stock - lost;
            total_lost = total_lost + lost;
        }
    }
    else                                    // only one product
    {
        int index = find_product(biz, product_id);  
        if (index == -1)
        {
            return -1;                      // ID not found --> nothing changes 
        }

        int lost = (int)(biz->products[index].stock * percent_lost / 100.0);

        biz->products[index].stock = biz->products[index].stock - lost;
        total_lost = lost;
    }

    return total_lost;
}

/*
  Break-even: how many units must be sold so that the profit from each
  unit covers the fixed costs (rent, salaries, ...).
*/
int break_even_units(const Product *p, double fixed_costs)
{
    if (p == NULL || fixed_costs < 0)
    {
        return -1;
    }

    double profit_per_unit = p->selling_price - p->cost_price;

    if (profit_per_unit <= 0)               // loses money on every sale 
    {
        return -1;
    }

    if (fixed_costs == 0)                   // nothing to cover 
    {
        return 0;
    }

    /* ceil() rounds UP: 
     example :  14.3 units is not enough, so 15 are needed.
     why add the tiny 0.000000001? to fix a floating-point error:
     13.00 / 0.13 should be 100, but the computer gets
     100.00000000000009, and ceil() would give 101. 
     */
    double units = ceil(fixed_costs / profit_per_unit - 0.000000001);

    if (units > INT_MAX)                    // too big to fit in an int
    {
        return -1;
    }
    return (int)units;
}

// Inventory value: what the stock cost the business 
double inventory_value(const Business *biz)
{
    double total = 0.0;

    if (biz == NULL)
    {
        return 0.0;
    }

    for (int i = 0; i < biz->product_count; i++)
    {
        total = total + biz->products[i].cost_price * biz->products[i].stock;
    }

    return total;                           // 0.0 if there are no products 
}

// PART 2: MENUS (printing and input)

/*
  Prints ID, name, cost, price and stock of every product.
  "static" = can only be used inside finance.c.
*/
static void print_product_table(const Business *biz)
{
    printf("%-4s %-20s %10s %10s %8s\n", "ID", "Product", "Cost", "Price", "Stock");

    for (int i = 0; i < biz->product_count; i++)
    {
        printf("%-4d %-20s %10.2f %10.2f %8d\n",
               biz->products[i].id,
               biz->products[i].name,
               biz->products[i].cost_price,
               biz->products[i].selling_price,
               biz->products[i].stock);
    }
}

// Menu 1: inflation 
static void inflation_event(Business *biz)
{
    double rate = read_double("Inflation rate (%): ", 0.0);
    if (rate > 100)                         /* tell the user before asking more */
    {
        printf("Inflation rate must be between 0 and 100.\n");
        return;
    }

    /* read_int() only accepts 0 or 1 here, so no extra check is needed */
    int pass = read_int("Raise selling prices too? (1 = yes, 0 = no): ", 0, 1);

    int changed = apply_inflation(biz, rate, pass);

    if (changed == 0)
    {
        printf("There are no products to update yet.\n");
    }
    else
    {
        printf("\nInflation of %.2f%% applied to %d product(s).\n", rate, changed);
        if (pass == 1)
        {
            printf("Cost and selling prices were raised.\n\n");
        }
        else
        {
            printf("Only cost prices were raised.\n\n");
        }
        print_product_table(biz);
    }
}

// Menu option 2: supply disruption 
static void disruption_event(Business *biz)
{
    int id = read_int("Product ID (0 = all): ", 0, 1000000);
    double percent = read_double("Percentage of stock lost (%): ", 0.0);

    int lost = apply_supply_disruption(biz, id, percent);

    if (lost == -1)
    {
        if (percent > 100)
        {
            printf("Percentage must be between 0 and 100.\n");
        }
        else
        {
            printf("Product not found.\n");
        }
    }
    else
    {
        printf("\nSupply disruption: %d unit(s) lost.\n\n", lost);
        print_product_table(biz);
    }
}

/* Menu option 3: break-even calculator */
static void break_even_tool(const Business *biz)
{
    int id = read_int("Product ID: ", 1, 1000000);
    int index = find_product(biz, id);

    if (index == -1)
    {
        printf("Product not found.\n");
        return;
    }

    double fixed = read_double("Fixed costs to cover (rent, salaries, ...): ", 0.0);
    int units = break_even_units(&biz->products[index], fixed);

    double price = biz->products[index].selling_price;
    double cost = biz->products[index].cost_price;
    int stock = biz->products[index].stock;

    if (units == -1)
    {
        if (price > cost)
        {
            printf("Fixed costs are too large to calculate.\n");
        }
        else
        {
            printf("\nWarning: %s cannot break even. Its selling price (%.2f) "
                   "is not above its cost price (%.2f).\n",
                   biz->products[index].name, price, cost);
        }
        return;
    }

    printf("\n%s earns %.2f per unit, so it must sell %d unit(s) to cover %.2f.\n",
           biz->products[index].name, price - cost, units, fixed);

    if (units <= stock)
    {
        printf("Selling the current stock (%d) would be enough.\n", stock);
    }
    else
    {
        printf("That is %d more than the current stock (%d).\n", units - stock, stock);
    }
}

void market_events_menu(Business *biz)
{
    int choice;

    do
    {
        printf("\n");
        print_line();
        printf("MARKET EVENTS\n");
        print_line();
        printf("1. Apply inflation\n");
        printf("2. Supply disruption\n");
        printf("3. Break-even calculator\n");
        printf("0. Back to main menu\n");

        choice = read_int("Choice: ", 0, 3);

        switch (choice)
        {
            case 1:
            {
                inflation_event(biz);
                break;
            }
            case 2:
            {
                disruption_event(biz);
                break;
            }
            case 3:
            {
                break_even_tool(biz);
                break;
            }
            case 0:
            {
                break;                      /* leave the menu */
            }
            default:
            {
                printf("Invalid choice. Please enter 0 to 3.\n");
                break;
            }
        }
    } while (choice != 0);
}

void financial_summary(const Business *biz)
{
    printf("\n");
    print_line();
    printf("FINANCIAL SUMMARY\n");
    print_line();

    double potential_profit = 0.0;          // profit if all stock is sold 

    if (biz->product_count == 0)
    {
        printf("No products yet.\n");
    }
    else
    {
        printf("%-4s %-20s %12s %10s %12s\n", "ID", "Product", "Unit profit", "Margin %", "Stock value");

        for (int i = 0; i < biz->product_count; i++)
        {
            double price = biz->products[i].selling_price;
            double cost = biz->products[i].cost_price;
            int stock = biz->products[i].stock;

            double unit_profit = price - cost;
            double margin = calc_margin(price, unit_profit);   // same % as totals 
            double stock_value = cost * stock;

            potential_profit = potential_profit + unit_profit * stock;

            printf("%-4d %-20s %12.2f %10.2f %12.2f\n",
                   biz->products[i].id, biz->products[i].name,
                   unit_profit, margin, stock_value);
        }
    }

    double inventory = inventory_value(biz);

    print_line();
    printf("All amounts in %s\n", biz->currency);
    printf("%-26s %12.2f\n", "Capital:", biz->capital);
    printf("%-26s %12.2f\n", "Inventory value:", inventory);
    printf("%-26s %12.2f\n", "Total assets:", biz->capital + inventory);
    printf("%-26s %12.2f\n", "Profit if all stock sold:", potential_profit);
}
