
#include <stdio.h>
#include <math.h>
#include <stdint.h>

#include "finance.h"

#define CHECK(condition, message)                 \
    do {                                          \
        if (!(condition)) {                       \
            printf("[FAIL] %s\n", message);       \
            return 1;                             \
        }                                         \
        printf("[PASS] %s\n", message);           \
    } while (0)

int main(void)
{
    ProductFinancials result;
    int units = -1;

    printf("\n===== MARKETMIND FINANCE CALCULATION TEST =====\n\n");

    /* Test 1: Revenue, cost, profit, and margin */
    CHECK(
        finance_calculate_product(450, 800, 120, &result) == MM_SUCCESS,
        "Product financial calculation succeeds"
    );

    CHECK(
        result.revenue_minor_units == 96000,
        "Revenue = 960.00"
    );

    CHECK(
        result.cost_minor_units == 54000,
        "Cost = 540.00"
    );

    CHECK(
        result.gross_profit_minor_units == 42000,
        "Gross profit = 420.00"
    );

    CHECK(
        fabs(result.profit_margin_percent - 43.75) < 0.001,
        "Profit margin = 43.75%"
    );

    /* Test 2: Zero units */
    CHECK(
        finance_calculate_product(450, 800, 0, &result) == MM_SUCCESS,
        "Zero-unit calculation succeeds"
    );

    CHECK(
        result.revenue_minor_units == 0 &&
        result.cost_minor_units == 0 &&
        result.gross_profit_minor_units == 0 &&
        result.profit_margin_percent == 0.0,
        "Zero units produce zero financial values"
    );

    /* Test 3: Zero revenue margin */
    CHECK(
        finance_calc_margin(0, 0) == 0.0,
        "Zero revenue produces zero margin"
    );

    /* Test 4: Break-even, Coffee Beans */
    CHECK(
        finance_break_even_units(800, 450, 70000, &units) == MM_SUCCESS,
        "Break-even calculation succeeds"
    );

    CHECK(
        units == 200,
        "Break-even = 200 units"
    );

    /* Test 5: Smaller fixed costs */
    CHECK(
        finance_break_even_units(800, 450, 5000, &units) == MM_SUCCESS,
        "Smaller fixed-cost calculation succeeds"
    );

    CHECK(
        units == 15,
        "Break-even = 15 units"
    );

    /* Test 6: Selling price must exceed cost */
    CHECK(
        finance_break_even_units(450, 450, 70000, &units)
            == MM_INVALID_INPUT,
        "Zero contribution margin is rejected"
    );

    /* Test 7: Zero fixed costs */
    CHECK(
        finance_break_even_units(113, 100, 0, &units) == MM_SUCCESS,
        "Zero fixed-cost calculation succeeds"
    );

    CHECK(
        units == 0,
        "Zero fixed costs require zero units"
    );

    /* Test 8: Floating-point rounding edge case */
    CHECK(
        finance_break_even_units(113, 100, 1300, &units) == MM_SUCCESS,
        "Small contribution margin calculation succeeds"
    );

    CHECK(
        units == 100,
        "Break-even rounding produces exactly 100 units"
    );

    /* Test 9: Invalid input */
    CHECK(
        finance_calculate_product(-1, 800, 10, &result)
            == MM_INVALID_INPUT,
        "Negative cost price is rejected"
    );

    CHECK(
        finance_calculate_product(450, 800, -1, &result)
            == MM_INVALID_INPUT,
        "Negative units are rejected"
    );

    CHECK(
        finance_calculate_product(450, 800, 10, NULL)
            == MM_INVALID_INPUT,
        "Null calculation result is rejected"
    );

    /* Test 10: Overflow protection */
    CHECK(
        finance_calculate_product(
            1,
            INT64_MAX,
            2,
            &result
        ) == MM_INVALID_INPUT,
        "Integer overflow is rejected"
    );

    printf("\n===== ALL FINANCE CALCULATION TESTS PASSED =====\n");

    return 0;
}
