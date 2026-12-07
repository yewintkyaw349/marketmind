#include <stdio.h>

typedef struct {
    int    id;
    char   name[50];
    double cost_price;      /* what you pay per unit   */
    double selling_price;   /* what the customer pays  */
    int    stock;           /* units on hand           */
    int    units_sold;      /* sold in the last run    */
} Product;

typedef struct {
    double price;
    int    demand;      /* estimated demand at this price */
    int    units_sold;  /* min(demand, stock)             */
    double revenue;
    double cost;
    double profit;
} StrategyResult;


int estimate_demand(int base_demand, double base_price,double new_price, double elasticity);
int simulate_product(Product *p, int demand);
double calc_revenue(const Product *p);
double calc_cost(const Product *p);
double calc_profit(const Product *p);
StrategyResult evaluate_strategy(const Product *p, double price, int base_demand, double elasticity);

void compare_strategies(void);
static void print_table(const StrategyResult r[], int n);
int best_strategy(const StrategyResult results[], int n);

int stock = 120;
int units_sold= 0;
double base_price = 8.00, cost = 4.00, elasticity = 1.5;
int base_demand	= 150,new_demand;


int main(void){
    
    //Product coffee = {1, "Coffee Beans", 4.50, base_price, stock, units_sold};
    //StrategyResult r = evaluate_strategy(&coffee, new_price, base_demand, elasticity);

    compare_strategies();
    return 0;
}

/*int main(){
    double base_price = 8.00, new_price = 10.00, elasticity = 1.5;
    int base_demand	= 150,new_demand;
    Product coffee = {1, "Coffee Beans", 4.50, base_price, stock, units_sold};
    StrategyResult r = evaluate_strategy(&coffee, new_price, base_demand, elasticity);

    printf("price=%.2f demand=%d sold=%d revenue=%.2f cost=%.2f profit=%.2f\n",
       r.price, r.demand, r.units_sold, r.revenue, r.cost, r.profit); 
    new_demand = estimate_demand(base_demand, base_price, new_price, elasticity);
    Product coffee = {1, "Coffee Beans", 4.50, base_price, stock, units_sold};
    int sold = simulate_product(&coffee, new_demand);
    printf("%d %d\n",new_demand,sold);
    //printf("sold=%d stock=%d\n", sold, coffee.stock);
    printf("sold=%d stock=%d profit=%.2f\n", sold, coffee.stock, calc_profit(&coffee));
    return 0;
}*/

int estimate_demand(int base_demand, double base_price,
                    double new_price, double elasticity)
{
    if (base_demand < 0 || base_price <= 0 || new_price <= 0 || elasticity < 0)
        return -1;
    double v = base_demand * (1.0 - elasticity * (new_price - base_price) / base_price);
    if (v < 0) v = 0;
    return (int)(v + 0.5);
}

int simulate_product(Product *p, int demand)
{
    if (p == NULL || demand < 0)
        return -1;                       /* invalid input */

    int sold = (demand < p->stock) ? demand : p->stock;   /* min(demand, stock) */

    p->stock     -= sold;                /* use up the stock  */
    p->units_sold = sold;                /* remember the sale */
    return sold;
}

/* Money received: units sold x selling price */
double calc_revenue(const Product *p)
{
    return p->units_sold * p->selling_price;
}

/* Money spent on the units sold: units sold x cost per unit */
double calc_cost(const Product *p)
{
    return p->units_sold * p->cost_price;
}

/* Profit = revenue - cost */
double calc_profit(const Product *p)
{
    return calc_revenue(p) - calc_cost(p);
}

StrategyResult evaluate_strategy(const Product *p, double price,
                                 int base_demand, double elasticity)
{
    StrategyResult r = {0};            /* all fields start at 0 */
    r.price = price;

    if (p == NULL)
        return r;

    /* 1. demand at the new price (base price = the product's current price) */
    r.demand = estimate_demand(base_demand, p->selling_price, price, elasticity);
    if (r.demand < 0) {                /* invalid input: return zeros */
        r.demand = 0;
        return r;
    }

    /* 2. work on a copy so the real stock is never changed */
    Product copy = *p;
    copy.selling_price = price;

    /* 3. sell min(demand, stock) */
    r.units_sold = simulate_product(&copy, r.demand);
    if (r.units_sold < 0) {            /* invalid input: return zeros */
        r.units_sold = 0;
        return r;
    }

    /* 4. money figures, read from the copy */
    r.revenue = calc_revenue(&copy);
    r.cost    = calc_cost(&copy);
    r.profit  = calc_profit(&copy);

    return r;
}

#define DEFAULT_ELASTICITY 1.5
#define NUM_STRATEGIES     3

static const char *STRATEGY_NAMES[NUM_STRATEGIES] = {"Current", "Discount", "Premium"};

/* clears leftover characters after a bad scanf */
static void flush_line(void)
{
    int c;
    while ((c = getchar()) != '\n' && c != EOF) { }
}

/* prints the comparison table */
static void print_table(const StrategyResult r[], int n)
{
    printf("\n%-9s %7s %7s %5s %9s %10s %9s\n",
           "Strategy", "Price", "Demand", "Sold", "Shortage", "Revenue", "Profit");
    for (int i = 0; i < n; i++)
        printf("%-9s %7.2f %7d %5d %9d %10.2f %9.2f\n",
               STRATEGY_NAMES[i], r[i].price, r[i].demand, r[i].units_sold,
               r[i].demand - r[i].units_sold,        /* unmet demand */
               r[i].revenue, r[i].profit);
}

void compare_strategies(void)
{
    int    id, base_demand;
    double disc, prem;

    /* 1. read and validate the inputs */
    //printf("Product ID: ");
    //if (scanf("%d", &id) != 1) { flush_line(); printf("Invalid product ID.\n"); return; }

    Product coffee = {1, "Coffee Beans", cost, base_price, stock, units_sold};
    Product *p = &coffee;
    printf("Expected demand at current price (units): ");
    if (scanf("%d", &base_demand) != 1 || base_demand < 0) {
        flush_line(); printf("Invalid demand.\n"); return;
    }

    printf("Discount percent (0-99): ");
    if (scanf("%lf", &disc) != 1 || disc < 0 || disc >= 100) {
        flush_line(); printf("Discount must be between 0 and 99.\n"); return;
    }

    printf("Premium percent (>= 0): ");
    if (scanf("%lf", &prem) != 1 || prem < 0) {
        flush_line(); printf("Invalid premium.\n"); return;
    }

    /* 2. evaluate the three strategies */
    double base = p->selling_price;
    StrategyResult res[NUM_STRATEGIES];
    res[0] = evaluate_strategy(p, base,                      base_demand, DEFAULT_ELASTICITY);
    res[1] = evaluate_strategy(p, base * (1.0 - disc / 100), base_demand, DEFAULT_ELASTICITY);
    res[2] = evaluate_strategy(p, base * (1.0 + prem / 100), base_demand, DEFAULT_ELASTICITY);

    /* 3. print the table and the recommendation */
    printf("\nProduct: %s  (cost %.2f, stock %d)\n", p->name, p->cost_price, p->stock);
    print_table(res, NUM_STRATEGIES);

    int b = best_strategy(res, NUM_STRATEGIES);
    if (b >= 0)
        printf("\nRecommendation: %s price (profit %.2f)\n", STRATEGY_NAMES[b], res[b].profit);
}

int best_strategy(const StrategyResult results[], int n)
{
    if (n <= 0)
        return -1;                     /* nothing to compare */

    int best = 0;                      /* start with the first strategy */
    for (int i = 1; i < n; i++) {
        /* replace only if clearly better, so ties keep the lower index */
        if (results[i].profit > results[best].profit + 0.005)
            best = i;
    }
    return best;
}