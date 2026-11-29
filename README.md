# MarketMind – Smart Business & Economic Simulator

CPE 101 C Programming Project, Group 2.

MarketMind is a menu-driven console application written in C. It lets a user
set up a small business, manage products and inventory, simulate supply and
demand, calculate revenue and profit, and observe how market events such as
inflation affect the business.

## Project status (week 2, 29 November 2026)

| Module | File | Owner | Status |
|---|---|---|---|
| Business setup & main menu | `business.c`, `main.c` | Member 1: Khubi Pradhan | Menu and setup working, integration in progress |
| Economic simulation & decision analysis | `simulation.c` | Member 2: Arisara Vanit-anunchai | Supply/demand working, strategy comparison designed |
| Product & inventory management | `inventory.c` | Member 3: Abraham Hang Subba | Add/view working, update/restock in development |
| Financial management & market events | `finance.c` | Member 4: Aung Thura Htun | Profit calculations working, inflation initial, disruption planned |
| Data management & reporting | `reports.c` | Member 5: Ye Wint Kyaw | Summary report initial, save/load at design stage |

## Folder structure

```
marketmind/
├── include/      header files (one per module + common.h)
├── src/          source files
├── data/         saved business data (generated at runtime)
├── docs/         design notes and progress log
├── tests/        sample input used for test runs
├── Makefile
└── README.md
```

## Build and run

Requires `gcc` and `make`.

```
make          # compile
make run      # compile and start the program
make test     # run with tests/sample_input.txt
make clean    # remove build files
```

## Workflow

Each member works on a feature branch (`feature/<module>`) and opens a pull
request into `main`. Pull requests are reviewed by at least one other member
before merging. Shared structures live in `include/common.h`; changes to that
file are discussed with the group first.
