# MarketMind – Design Notes

## Program flow

User Input → Main Menu → Business Setup → System Modules → Simulation Results → Reports and Data Storage

## Shared data structures (`include/common.h`)

- `Product`: id, name, cost price, selling price, stock
- `Business`: name, owner, starting capital, current capital, product array, product count

All modules receive a pointer to one `Business` variable created in `main.c`.

## Module interfaces

| Module | Main functions |
|---|---|
| business | `setup_business`, `show_main_menu`, input helpers `read_int`, `read_double`, `read_line` |
| inventory | `add_product`, `view_products`, `update_product`, `restock_product`, `find_product` |
| simulation | `simulate_product`, `run_simulation`, `compare_strategies` |
| finance | `calc_revenue`, `calc_cost`, `calc_profit`, `calc_margin`, `apply_inflation` |
| reports | `business_summary`, `save_business`, `load_business` |

## Input validation rules

- Menu choices must be within the listed range.
- Prices must be greater than zero; costs and capital cannot be negative.
- Stock quantities must be whole numbers from 0 upward.
- A warning is shown when the selling price is below the cost price.
