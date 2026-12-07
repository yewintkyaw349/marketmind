# MarketMind – Smart Business & Economic Simulator

CPE 101 C Programming Project, Group 2.

MarketMind is a menu-driven console application written in C. It lets a user
set up a small business, manage products and inventory, simulate supply and
demand, calculate revenue and profit, and observe how market events such as
inflation affect the business.

## Project status (week 2, 29 November 2026)

| Module | File | Owner | Status |
|---|---|---|---|
| Business setup & main menu | `business.c`, `main.c` | Khubi Pradhan | Menu and setup working, integration in progress |
| Economic simulation & decision analysis | `simulation.c` | Arisara Vanit-anunchai | Supply/demand working, strategy comparison designed |
| Product & inventory management | `inventory.c` | Abraham Hang Subba | Add/view working, update/restock in development |
| Financial management & market events | `finance.c` | Aung Thura Htun | Profit calculations working, inflation initial, disruption planned |
| Data management & reporting | `reports.c` | Ye Wint Kyaw | Summary report initial, save/load at design stage |

## Folder structure

```
marketmind/
├── include/      header files (one per module + common.h)
├── src/          source files (server.c is the inventory website backend)
├── public/       inventory website (HTML, CSS, JS)
├── data/         business.csv: saved business data, shared by both programs
├── docs/         design notes and progress log
├── tests/        finance + currency unit tests and sample input for "make test"
├── Makefile
└── README.md
```

## Build and run

Requires `gcc` and `make`.

```
make          # build both programs: marketmind (terminal) and server (website)
make run      # build and start the terminal program
make test     # finance + currency unit tests + a full sample run (uses build/test, not your data)
make clean    # remove build files
```

The programs find the project folder from where the `.exe` file is, so you
can double-click `marketmind.exe`, run it from VS Code, or start it from any
folder. The data file is always `data/business.csv` in the project folder
(the folder is created if it is missing). The program prints the full path
of the file when it starts.

`marketmind.exe` and `server.exe` in the repo are Windows builds of the
current code. To rebuild them on Windows: `make` (needs MinGW gcc).

### First start

On a new device there is no `data/business.csv` (it is not stored in git),
so the program starts with business setup: name, owner, currency
(for example THB or USD) and starting capital. Amounts in the terminal,
the website and the report use that currency.

### Main menu

1. Business setup
2. Product & inventory: view, add, update, restock, delete, open the website
3. Economic simulation (supply and demand)
4. Financial summary
5. Market events: inflation, supply disruption, break-even
6. Compare strategies: current, discount and premium price
7. Reports: summary, save, reload, export `data/report.csv`
8. Currency exchange & import forecast
0. Exit

### Currency exchange & import forecast

Works for any currency pair. The business currency (chosen at setup) is the
"home" currency; you pick the currency your supplier is paid in.

- Convert between any two 3-letter codes (USD, EUR, JPY, CNY, THB, ...).
- Forecast: downloads the daily rates for the last 7-365 days, shows the
  first/latest/average/low/high rate, the % change and trend, and a 7-day
  moving-average forecast of the next rate. It then shows what an import
  amount (in the supplier currency) costs today and at the forecast rate.
- The website has the same tools on its Currency page, with charts.

Rates come from the free Frankfurter API (https://frankfurter.dev). They are
downloaded with the `curl` command that Windows 10/11, macOS and Linux
already have, so no extra library is needed to build. Each download is
saved as `data/rates_<SUPPLIER>_<HOME>.csv` and used when there is no
internet; `data/rates_USD_THB.csv` is included as a sample.

### Website

`server` serves http://127.0.0.1:8000 with three pages: Overview (capital,
stock value, stock chart, low-stock alerts, quick restock), Inventory
(search, filter, sort, add/edit/delete, restock) and Currency (converter
and import forecast charts). The moon/sun button in the sidebar switches
dark mode; the choice is remembered in the browser.

### Saved data and sync

- On start, the terminal program loads `data/business.csv` if it exists,
  so the business and all products come back after a restart.
- It saves the file automatically whenever the data changes (before every
  input prompt), so closing the window with X loses nothing.
- Main menu option 2 starts `server` and opens http://127.0.0.1:8000
  (the inventory website).
- The website reads the file before every request and writes it after
  every add, edit, restock or delete. The terminal reloads the file each
  time it shows the main menu, so both always show the same data.

## Workflow

Each member works on a feature branch (`feature/<module>`) and opens a pull
request into `main`. Pull requests are reviewed by at least one other member
before merging. Shared structures live in `include/common.h`; changes to that
file are discussed with the group first.
