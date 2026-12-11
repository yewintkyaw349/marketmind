
/*
 * tui_main.c - MarketMind Terminal Interface
 *
 * Features:
 * - User registration and login
 * - Business selection
 * - Financial dashboard
 * - Inventory management
 * - Financial analysis
 * - Market simulation placeholder
 * - Market event history
 *
 * Controls:
 * W / Up Arrow    = Move up
 * S / Down Arrow  = Move down
 * D / Enter       = Select
 * A / Escape      = Back
 */

#include "common.h"
#include "database.h"
#include "auth.h"
#include "business.h"
#include "inventory.h"
#include "finance.h"

#include <errno.h>
#include <limits.h>
#include <math.h>
#include <inttypes.h>
#include <stdint.h>

#ifdef _WIN32
#include <conio.h>
#include <windows.h>
#endif

#define MAX_BUSINESSES 100
#define MAX_PRODUCTS 100
#define MAX_EVENTS 100
#define INPUT_LENGTH 256

#define KEY_UP       1001
#define KEY_DOWN     1002
#define KEY_ENTER    13
#define KEY_ESCAPE   27

#define RESET        "\033[0m"
#define CYAN         "\033[96m"
#define GREEN        "\033[92m"
#define YELLOW       "\033[93m"
#define RED          "\033[91m"
#define MUTED        "\033[90m"
#define WHITE        "\033[97m"
#define BOLD         "\033[1m"

/* =========================================================
   TERMINAL UTILITIES
   ========================================================= */

static void initialize_terminal(void)
{
#ifdef _WIN32
    HANDLE output = GetStdHandle(STD_OUTPUT_HANDLE);
    DWORD mode = 0;

    if (output != INVALID_HANDLE_VALUE &&
        GetConsoleMode(output, &mode)) {
        SetConsoleMode(
            output,
            mode | ENABLE_VIRTUAL_TERMINAL_PROCESSING
        );
    }
#endif
}

static void clear_screen(void)
{
#ifdef _WIN32
    system("cls");
#else
    system("clear");
#endif
    fflush(stdout);
}

static void pause_screen(void)
{
    printf("\n%sPress Enter to continue...%s", MUTED, RESET);
    fflush(stdout);

    int ch;

    while ((ch = getchar()) != '\n' && ch != EOF) {
        /* Consume remaining input. */
    }
}

static int read_key(void)
{
#ifdef _WIN32
    int key = _getch();

    if (key == 0 || key == 224) {
        int arrow = _getch();

        if (arrow == 72) return KEY_UP;
        if (arrow == 80) return KEY_DOWN;
        if (arrow == 75) return 1003;
        if (arrow == 77) return 1004;
    }

    if (key == 13) return KEY_ENTER;
    if (key == 27) return KEY_ESCAPE;

    return key;

#else
    int key = getchar();

    if (key == '\n') return KEY_ENTER;
    if (key == 27) return KEY_ESCAPE;

    return key;
#endif
}

/*
 * All menus use this function.
 */
static int read_menu_key(void)
{
    int key = read_key();

    switch (key) {
        case 'w':
        case 'W':
            return KEY_UP;

        case 's':
        case 'S':
            return KEY_DOWN;

        case 'd':
        case 'D':
            return KEY_ENTER;

        case 'a':
        case 'A':
            return KEY_ESCAPE;

        default:
            return key;
    }
}

static void read_line(
    const char *prompt,
    char *buffer,
    size_t size
)
{
    printf("%s", prompt);
    fflush(stdout);

    if (fgets(buffer, (int)size, stdin) == NULL) {
        buffer[0] = '\0';
        return;
    }

    size_t length = strlen(buffer);

    if (length > 0 && buffer[length - 1] == '\n') {
        buffer[length - 1] = '\0';
    } else {
        int ch;

        while ((ch = getchar()) != '\n' && ch != EOF) {
            /* Discard excess input. */
        }
    }
}

static void read_password(
    char *password,
    size_t capacity
)
{
    size_t length = 0;

    printf("%sPassword: %s", WHITE, RESET);
    fflush(stdout);

#ifdef _WIN32

    while (1) {
        int ch = _getch();

        if (ch == 13) {
            break;
        }

        if (ch == 3) {
            password[0] = '\0';
            return;
        }

        if (ch == 8) {
            if (length > 0) {
                length--;
                printf("\b \b");
                fflush(stdout);
            }

            continue;
        }

        if (ch >= 32 && ch <= 126 &&
            length < capacity - 1) {
            password[length++] = (char)ch;
            printf("*");
            fflush(stdout);
        }
    }

#else

    if (fgets(password, (int)capacity, stdin) == NULL) {
        password[0] = '\0';
        return;
    }

    length = strlen(password);

    if (length > 0 && password[length - 1] == '\n') {
        length--;
    }

#endif

    password[length] = '\0';
    printf("\n");
}

static void print_header(const char *subtitle)
{
    printf("%s", CYAN);

    printf("  +----------------------------------------------------------+\n");
    printf("  |%s", BOLD);
    printf("                     MARKETMIND                         ");
    printf("%s|\n", CYAN);
    printf("  |                 SMART BUSINESS SIMULATOR                 |\n");
    printf("  +----------------------------------------------------------+\n");

    printf("%s", RESET);

    printf("  %s%s%s\n\n", MUTED, subtitle, RESET);
}

static void print_money(
    const char *currency,
    int digits,
    int64_t amount
)
{
    uint64_t magnitude;

    if (amount < 0) {
        magnitude = (uint64_t)(-(amount + 1)) + 1;
        printf("-");
    } else {
        magnitude = (uint64_t)amount;
    }

    uint64_t divisor = 1;

    for (int i = 0; i < digits; i++) {
        divisor *= 10;
    }

    printf("%s ", currency);

    if (digits == 0) {
        printf("%" PRIu64, magnitude);
    } else {
        printf(
            "%" PRIu64 ".%0*" PRIu64,
            magnitude / divisor,
            digits,
            magnitude % divisor
        );
    }
}

/* =========================================================
   INPUT VALIDATION
   ========================================================= */

static int read_integer(
    const char *prompt,
    int *value
)
{
    char input[64];
    char *end;
    long parsed;

    read_line(prompt, input, sizeof(input));

    errno = 0;
    parsed = strtol(input, &end, 10);

    while (*end == ' ' || *end == '\t') {
        end++;
    }

    if (input[0] == '\0' ||
        *end != '\0' ||
        errno == ERANGE ||
        parsed < 1 ||
        parsed > INT_MAX) {

        printf("\nInvalid input. Enter a positive whole number.\n");
        return 0;
    }

    *value = (int)parsed;

    return 1;
}

static int read_money(
    const char *prompt,
    int digits,
    int64_t *amount
)
{
    char input[64];
    char *end;

    long double parsed;
    long double multiplier = 1.0L;

    if (digits < 0 || digits > 3) {
        return 0;
    }

    for (int i = 0; i < digits; i++) {
        multiplier *= 10.0L;
    }

    read_line(prompt, input, sizeof(input));

    errno = 0;
    parsed = strtold(input, &end);

    while (*end == ' ' || *end == '\t') {
        end++;
    }

    if (input[0] == '\0' ||
        *end != '\0' ||
        errno == ERANGE ||
        !isfinite(parsed) ||
        parsed < 0.0L ||
        parsed * multiplier > (long double)INT64_MAX) {

        printf("\nInvalid monetary amount.\n");
        return 0;
    }

    *amount = (int64_t)roundl(parsed * multiplier);

    return 1;
}

/* =========================================================
   AUTHENTICATION
   ========================================================= */

static int register_user(sqlite3 *db)
{
    char username[INPUT_LENGTH];
    char email[INPUT_LENGTH];
    char password[INPUT_LENGTH];
    char confirmation[INPUT_LENGTH];

    User new_user;

    clear_screen();
    print_header("CREATE ACCOUNT");

    printf("  Create your MarketMind account.\n\n");

    read_line("  Username: ", username, sizeof(username));
    read_line("  Email: ", email, sizeof(email));

    if (username[0] == '\0' || email[0] == '\0') {
        printf("\nUsername and email are required.\n");
        pause_screen();
        return 0;
    }

    read_password(password, sizeof(password));

    if (password[0] == '\0') {
        printf("\nPassword cannot be empty.\n");
        pause_screen();
        return 0;
    }

    read_password(confirmation, sizeof(confirmation));

    if (strcmp(password, confirmation) != 0) {
        printf("\nPasswords do not match.\n");

        memset(password, 0, sizeof(password));
        memset(confirmation, 0, sizeof(confirmation));

        pause_screen();
        return 0;
    }

    MMStatus status = auth_register(
        db,
        username,
        email,
        password,
        &new_user
    );

    memset(password, 0, sizeof(password));
    memset(confirmation, 0, sizeof(confirmation));

    if (status == MM_SUCCESS) {
        printf("\n%sAccount created successfully!%s\n",
               GREEN, RESET);

        printf("  Welcome, %s.\n", new_user.username);
        printf("\nYou can now sign in.\n");

        pause_screen();
        return 1;
    }

    printf("\n%sAccount registration failed. Error: %d%s\n",
           RED, status, RESET);

    pause_screen();

    return 0;
}

static int authenticate_user(
    sqlite3 *db,
    User *user
)
{
    const char *options[] = {
        "Sign in",
        "Create account",
        "Exit"
    };

    size_t option_count =
        sizeof(options) / sizeof(options[0]);

    size_t cursor = 0;

    while (1) {
        clear_screen();
        print_header("WELCOME");

        printf("  Welcome to MarketMind.\n");
        printf("  Sign in or create an account to continue.\n\n");

        for (size_t i = 0; i < option_count; i++) {
            if (i == cursor) {
                printf("  %s> %s%s%s\n",
                       CYAN, BOLD, options[i], RESET);
            } else {
                printf("    %s\n", options[i]);
            }
        }

        printf("\n  W/S or UP/DOWN to navigate.\n");
        printf("  D/ENTER to select. A/ESC to exit.\n");

        int key = read_menu_key();

        if (key == KEY_UP) {
            cursor = cursor == 0
                ? option_count - 1
                : cursor - 1;
        }
        else if (key == KEY_DOWN) {
            cursor = (cursor + 1) % option_count;
        }
        else if (key == KEY_ESCAPE) {
            return 0;
        }
        else if (key == KEY_ENTER) {

            if (cursor == 0) {
                char username[INPUT_LENGTH];
                char password[INPUT_LENGTH];

                clear_screen();
                print_header("SIGN IN");

                read_line(
                    "  Username: ",
                    username,
                    sizeof(username)
                );

                read_password(password, sizeof(password));

                if (username[0] == '\0' ||
                    password[0] == '\0') {

                    printf("\nBoth fields are required.\n");

                    memset(password, 0, sizeof(password));

                    pause_screen();
                    continue;
                }

                MMStatus status = auth_login(
                    db,
                    username,
                    password,
                    user
                );

                memset(password, 0, sizeof(password));

                if (status == MM_SUCCESS) {
                    printf("\n%sLogin successful.%s\n",
                           GREEN, RESET);

                    pause_screen();
                    return 1;
                }

                printf("\n%sInvalid username or password.%s\n",
                       RED, RESET);

                pause_screen();
            }
            else if (cursor == 1) {
                register_user(db);
            }
            else {
                return 0;
            }
        }
    }
}

/* =========================================================
   BUSINESS SELECTION
   ========================================================= */

static int select_business(
    sqlite3 *db,
    const User *user,
    Business *selected
)
{
    Business businesses[MAX_BUSINESSES];
    size_t count = 0;

    MMStatus status = business_list(
        db,
        user->id,
        businesses,
        MAX_BUSINESSES,
        &count
    );

    if (status != MM_SUCCESS) {
        printf("%sCould not retrieve businesses.%s\n",
               RED, RESET);

        pause_screen();
        return 0;
    }

    if (count == 0) {
        clear_screen();
        print_header("BUSINESS SELECTOR");

        printf("  No businesses are registered to this account.\n\n");

        printf("  Create a business using the MarketMind web application,\n");
        printf("  then return here to select it.\n");

        pause_screen();

        return 0;
    }

    size_t cursor = 0;

    while (1) {
        clear_screen();
        print_header("SELECT YOUR BUSINESS");

        printf("  Logged in as: %s%s%s\n\n",
               GREEN, user->username, RESET);

        for (size_t i = 0; i < count; i++) {
            Business *business = &businesses[i];

            if (i == cursor) {
                printf("  %s> ", CYAN);
            } else {
                printf("    ");
            }

            printf("%s", i == cursor ? BOLD : RESET);
            printf("%-30s", business->name);
            printf("%s", RESET);

            printf("  %s", business->currency_code);
            printf("  ID: %d\n", business->id);
        }

        printf("\n  W/S or UP/DOWN Navigate\n");
        printf("  D/ENTER Select | A/ESC Exit\n");

        int key = read_menu_key();

        if (key == KEY_UP) {
            cursor = cursor == 0
                ? count - 1
                : cursor - 1;
        }
        else if (key == KEY_DOWN) {
            cursor = (cursor + 1) % count;
        }
        else if (key == KEY_ENTER) {
            *selected = businesses[cursor];
            return 1;
        }
        else if (key == KEY_ESCAPE) {
            return 0;
        }
    }
}

/* =========================================================
   DASHBOARD
   ========================================================= */

static void show_dashboard(
    sqlite3 *db,
    const User *user,
    const Business *business
)
{
    FinancialSummary summary;

    Product products[MAX_PRODUCTS];
    size_t product_count = 0;

    MMStatus finance_status = finance_get_summary(
        db,
        user->id,
        business->id,
        &summary
    );

    MMStatus inventory_status = inventory_list_products(
        db,
        user->id,
        business->id,
        products,
        MAX_PRODUCTS,
        &product_count
    );

    clear_screen();
    print_header("BUSINESS OVERVIEW");

    printf("  Account    : %s%s%s\n",
           GREEN, user->username, RESET);

    printf("  Business   : %s%s%s\n",
           BOLD, business->name, RESET);

    printf("  Currency   : %s\n",
           business->currency_code);

    printf("  Business ID: %d\n\n",
           business->id);

    printf("  %sFINANCIAL POSITION%s\n",
           CYAN, RESET);

    printf("  ----------------------------------------------------------\n");

    if (finance_status == MM_SUCCESS) {
        printf("  Current Capital       : ");

        print_money(
            business->currency_code,
            business->minor_unit_digits,
            summary.current_capital_minor_units
        );

        printf("\n");

        printf("  Inventory Value       : ");

        print_money(
            business->currency_code,
            business->minor_unit_digits,
            summary.inventory_value_minor_units
        );

        printf("\n");

        printf("  Potential Gross Profit: ");

        print_money(
            business->currency_code,
            business->minor_unit_digits,
            summary.potential_gross_profit_minor_units
        );

        printf("\n");

        printf("  Total Assets          : ");

        print_money(
            business->currency_code,
            business->minor_unit_digits,
            summary.total_assets_minor_units
        );

        printf("\n");

        printf("  Products              : %d\n",
               summary.total_products);

        printf("  Units in Stock        : %" PRId64 "\n",
               summary.total_stock_units);
    }
    else {
        printf("  %sCould not retrieve financial summary.%s\n",
               RED, RESET);
    }

    printf("\n  %sINVENTORY SNAPSHOT%s\n",
           CYAN, RESET);

    printf("  ----------------------------------------------------------\n");

    if (inventory_status == MM_SUCCESS) {
        if (product_count == 0) {
            printf("  No products registered.\n");
        }
        else {
            printf("  %-5s %-25s %10s\n",
                   "ID", "PRODUCT", "STOCK");

            size_t display_count =
                product_count < 5 ? product_count : 5;

            for (size_t i = 0; i < display_count; i++) {
                printf(
                    "  %-5d %-25.25s %10d\n",
                    products[i].id,
                    products[i].name,
                    products[i].stock_quantity
                );
            }

            if (product_count > display_count) {
                printf(
                    "  %s... and %zu more products%s\n",
                    MUTED,
                    product_count - display_count,
                    RESET
                );
            }
        }
    }
    else {
        printf("  %sCould not retrieve inventory.%s\n",
               RED, RESET);
    }

    printf("\n  %sMARKETMIND%s\n", GREEN, RESET);
    printf("  Your business overview is ready.\n");
}

/* =========================================================
   INVENTORY: VIEW PRODUCTS
   ========================================================= */

static void display_inventory(
    sqlite3 *db,
    const User *user,
    const Business *business
)
{
    Product products[MAX_PRODUCTS];
    size_t count = 0;

    MMStatus status = inventory_list_products(
        db,
        user->id,
        business->id,
        products,
        MAX_PRODUCTS,
        &count
    );

    clear_screen();
    print_header("INVENTORY");

    printf("  Business: %s (%s)\n\n",
           business->name,
           business->currency_code);

    if (status != MM_SUCCESS) {
        printf("%s  Could not retrieve inventory.%s\n",
               RED, RESET);

        pause_screen();
        return;
    }

    printf("  Products registered: %zu\n\n", count);

    printf("  %-5s %-24s %14s %14s %8s\n",
           "ID", "PRODUCT", "COST", "SELLING", "STOCK");

    printf("  --------------------------------------------------------------------------\n");

    for (size_t i = 0; i < count; i++) {
        Product *p = &products[i];

        printf(
            "  %-5d %-24.24s ",
            p->id,
            p->name
        );

        print_money(
            business->currency_code,
            business->minor_unit_digits,
            p->cost_price_minor_units
        );

        printf(" ");

        print_money(
            business->currency_code,
            business->minor_unit_digits,
            p->selling_price_minor_units
        );

        printf(" %8d\n", p->stock_quantity);
    }

    if (count == 0) {
        printf("  No products registered yet.\n");
    }

    pause_screen();
}

/* =========================================================
   INVENTORY: ADD PRODUCT
   ========================================================= */

static void add_inventory_product(
    sqlite3 *db,
    const User *user,
    const Business *business
)
{
    char name[MAX_NAME_LENGTH];

    int64_t cost;
    int64_t selling;

    int quantity;

    Product product;

    clear_screen();
    print_header("ADD PRODUCT");

    read_line(
        "Product name: ",
        name,
        sizeof(name)
    );

    if (name[0] == '\0') {
        printf("\nProduct name cannot be empty.\n");
        pause_screen();
        return;
    }

    if (!read_money(
        "Cost price: ",
        business->minor_unit_digits,
        &cost
    )) {
        pause_screen();
        return;
    }

    if (!read_money(
        "Selling price: ",
        business->minor_unit_digits,
        &selling
    )) {
        pause_screen();
        return;
    }

    if (selling == 0) {
        printf("\nSelling price must be greater than zero.\n");
        pause_screen();
        return;
    }

    if (!read_integer(
        "Initial stock quantity: ",
        &quantity
    )) {
        pause_screen();
        return;
    }

    MMStatus status = inventory_add_product(
        db,
        user->id,
        business->id,
        name,
        cost,
        selling,
        quantity,
        &product
    );

    if (status == MM_SUCCESS) {
        printf("\n%sProduct added successfully.%s\n",
               GREEN, RESET);

        printf("Product ID: %d\n", product.id);
    }
    else {
        printf("\n%sCould not add product. Error: %d%s\n",
               RED, status, RESET);
    }

    pause_screen();
}

/* =========================================================
   INVENTORY: UPDATE PRICES
   ========================================================= */

static void update_inventory_product(
    sqlite3 *db,
    const User *user,
    const Business *business
)
{
    int product_id;

    int64_t cost;
    int64_t selling;

    Product product;

    clear_screen();
    print_header("UPDATE PRODUCT PRICES");

    if (!read_integer("Product ID: ", &product_id)) {
        pause_screen();
        return;
    }

    MMStatus status = inventory_get_product(
        db,
        user->id,
        business->id,
        product_id,
        &product
    );

    if (status != MM_SUCCESS) {
        printf("\nProduct not found.\n");
        pause_screen();
        return;
    }

    printf("\nProduct: %s\n", product.name);

    printf("Current cost: ");

    print_money(
        business->currency_code,
        business->minor_unit_digits,
        product.cost_price_minor_units
    );

    printf("\nCurrent selling price: ");

    print_money(
        business->currency_code,
        business->minor_unit_digits,
        product.selling_price_minor_units
    );

    printf("\n\n");

    if (!read_money(
        "New cost price: ",
        business->minor_unit_digits,
        &cost
    )) {
        pause_screen();
        return;
    }

    if (!read_money(
        "New selling price: ",
        business->minor_unit_digits,
        &selling
    )) {
        pause_screen();
        return;
    }

    if (selling == 0) {
        printf("\nSelling price must be greater than zero.\n");
        pause_screen();
        return;
    }

    status = inventory_update_product(
        db,
        user->id,
        business->id,
        product_id,
        cost,
        selling
    );

    if (status == MM_SUCCESS) {
        printf("\n%sProduct prices updated successfully.%s\n",
               GREEN, RESET);
    }
    else {
        printf("\n%sUpdate failed. Error: %d%s\n",
               RED, status, RESET);
    }

    pause_screen();
}

/* =========================================================
   INVENTORY: RESTOCK
   ========================================================= */

static void restock_inventory_product(
    sqlite3 *db,
    const User *user,
    const Business *business
)
{
    int product_id;
    int quantity;

    Product product;

    clear_screen();
    print_header("RESTOCK PRODUCT");

    if (!read_integer("Product ID: ", &product_id)) {
        pause_screen();
        return;
    }

    MMStatus status = inventory_get_product(
        db,
        user->id,
        business->id,
        product_id,
        &product
    );

    if (status != MM_SUCCESS) {
        printf("\nProduct not found.\n");
        pause_screen();
        return;
    }

    printf("\nProduct: %s\n", product.name);
    printf("Current stock: %d\n\n", product.stock_quantity);

    if (!read_integer("Quantity to add: ", &quantity)) {
        pause_screen();
        return;
    }

    status = inventory_restock_product(
        db,
        user->id,
        business->id,
        product_id,
        quantity
    );

    if (status == MM_SUCCESS) {
        printf("\n%sRestocking successful.%s\n",
               GREEN, RESET);
    }
    else {
        printf("\n%sRestocking failed. Error: %d%s\n",
               RED, status, RESET);
    }

    pause_screen();
}

/* =========================================================
   INVENTORY: REMOVE STOCK
   ========================================================= */

static void remove_inventory_stock(
    sqlite3 *db,
    const User *user,
    const Business *business
)
{
    int product_id;
    int quantity;

    Product product;

    char note[200];
    char confirmation[8];

    clear_screen();
    print_header("REMOVE STOCK");

    if (!read_integer("Product ID: ", &product_id)) {
        pause_screen();
        return;
    }

    MMStatus status = inventory_get_product(
        db,
        user->id,
        business->id,
        product_id,
        &product
    );

    if (status != MM_SUCCESS) {
        printf("\nProduct not found.\n");
        pause_screen();
        return;
    }

    printf("\nProduct: %s\n", product.name);
    printf("Available stock: %d\n\n", product.stock_quantity);

    if (!read_integer("Quantity to remove: ", &quantity)) {
        pause_screen();
        return;
    }

    if (quantity > product.stock_quantity) {
        printf("\nCannot remove more stock than available.\n");
        pause_screen();
        return;
    }

    printf("\nReason:\n");
    printf("1. DAMAGED\n");
    printf("2. EXPIRED\n");
    printf("3. LOST\n");
    printf("4. OTHER\n");

    int reason_choice;

    if (!read_integer("Select reason: ", &reason_choice) ||
        reason_choice > 4) {

        printf("\nInvalid reason.\n");
        pause_screen();
        return;
    }

    const char *reasons[] = {
        "DAMAGED",
        "EXPIRED",
        "LOST",
        "OTHER"
    };

    read_line(
        "Note (optional): ",
        note,
        sizeof(note)
    );

    printf(
        "\nConfirm removal of %d units of %s? (Y/N): ",
        quantity,
        product.name
    );

    read_line("", confirmation, sizeof(confirmation));

    if (confirmation[0] != 'Y' &&
        confirmation[0] != 'y') {

        printf("\nRemoval cancelled.\n");
        pause_screen();
        return;
    }

    status = inventory_remove_stock(
        db,
        user->id,
        business->id,
        product_id,
        quantity,
        reasons[reason_choice - 1],
        note
    );

    if (status == MM_SUCCESS) {
        printf("\n%sStock removal recorded successfully.%s\n",
               GREEN, RESET);
    }
    else {
        printf("\n%sStock removal failed. Error: %d%s\n",
               RED, status, RESET);
    }

    pause_screen();
}

/* =========================================================
   INVENTORY: DELETE PRODUCT
   ========================================================= */

static void delete_inventory_product(
    sqlite3 *db,
    const User *user,
    const Business *business
)
{
    int product_id;

    Product product;

    char confirmation[16];

    clear_screen();
    print_header("DELETE PRODUCT");

    if (!read_integer("Product ID: ", &product_id)) {
        pause_screen();
        return;
    }

    MMStatus status = inventory_get_product(
        db,
        user->id,
        business->id,
        product_id,
        &product
    );

    if (status != MM_SUCCESS) {
        printf("\nProduct not found.\n");
        pause_screen();
        return;
    }

    printf("\nYou are about to delete:\n");
    printf("Product: %s\n", product.name);
    printf("Stock: %d\n\n", product.stock_quantity);

    printf("Type DELETE to confirm: ");

    read_line(
        "",
        confirmation,
        sizeof(confirmation)
    );

    if (strcmp(confirmation, "DELETE") != 0) {
        printf("\nDeletion cancelled.\n");
        pause_screen();
        return;
    }

    status = inventory_remove_product(
        db,
        user->id,
        business->id,
        product_id
    );

    if (status == MM_SUCCESS) {
        printf("\n%sProduct deleted successfully.%s\n",
               GREEN, RESET);
    }
    else {
        printf("\n%sDeletion failed. Error: %d%s\n",
               RED, status, RESET);
    }

    pause_screen();
}

/* =========================================================
   INVENTORY MENU
   ========================================================= */

static int inventory_menu(void)
{
    const char *options[] = {
        "View inventory",
        "Add product",
        "Update product prices",
        "Restock product",
        "Remove stock",
        "Delete product",
        "Return to main menu"
    };

    const size_t option_count =
        sizeof(options) / sizeof(options[0]);

    size_t cursor = 0;

    while (1) {
        clear_screen();
        print_header("INVENTORY MANAGEMENT");

        for (size_t i = 0; i < option_count; i++) {
            if (i == cursor) {
                printf("  %s> %s%s%s\n",
                       CYAN, BOLD, options[i], RESET);
            }
            else {
                printf("    %s\n", options[i]);
            }
        }

        printf("\n  W/S or UP/DOWN Navigate\n");
        printf("  D/ENTER Select | A/ESC Back\n");

        int key = read_menu_key();

        if (key == KEY_UP) {
            cursor = cursor == 0
                ? option_count - 1
                : cursor - 1;
        }
        else if (key == KEY_DOWN) {
            cursor = (cursor + 1) % option_count;
        }
        else if (key == KEY_ENTER) {
            return (int)cursor;
        }
        else if (key == KEY_ESCAPE) {
            return 6;
        }
    }
}

static void run_inventory_module(
    sqlite3 *db,
    const User *user,
    const Business *business
)
{
    while (1) {
        int choice = inventory_menu();

        switch (choice) {
            case 0:
                display_inventory(db, user, business);
                break;

            case 1:
                add_inventory_product(db, user, business);
                break;

            case 2:
                update_inventory_product(db, user, business);
                break;

            case 3:
                restock_inventory_product(db, user, business);
                break;

            case 4:
                remove_inventory_stock(db, user, business);
                break;

            case 5:
                delete_inventory_product(db, user, business);
                break;

            case 6:
                return;
        }
    }
}

/* =========================================================
   FINANCIAL ANALYSIS
   ========================================================= */

static void show_finance_screen(
    sqlite3 *db,
    const User *user,
    const Business *business
)
{
    FinancialSummary summary;

    MMStatus status = finance_get_summary(
        db,
        user->id,
        business->id,
        &summary
    );

    clear_screen();
    print_header("FINANCIAL ANALYSIS");

    printf("  Business: %s\n", business->name);
    printf("  Currency: %s\n\n", business->currency_code);

    if (status != MM_SUCCESS) {
        printf("%s  Could not retrieve financial data.%s\n",
               RED, RESET);

        pause_screen();
        return;
    }

    printf("  %sFINANCIAL POSITION%s\n\n", CYAN, RESET);

    printf("  Current Capital:          ");

    print_money(
        business->currency_code,
        business->minor_unit_digits,
        summary.current_capital_minor_units
    );

    printf("\n");

    printf("  Inventory Value:          ");

    print_money(
        business->currency_code,
        business->minor_unit_digits,
        summary.inventory_value_minor_units
    );

    printf("\n");

    printf("  Potential Gross Profit:   ");

    print_money(
        business->currency_code,
        business->minor_unit_digits,
        summary.potential_gross_profit_minor_units
    );

    printf("\n");

    printf("  Total Assets:             ");

    print_money(
        business->currency_code,
        business->minor_unit_digits,
        summary.total_assets_minor_units
    );

    printf("\n\n");

    printf("  %sBUSINESS STATISTICS%s\n\n", CYAN, RESET);

    printf("  Total Products:       %d\n",
           summary.total_products);

    printf("  Total Stock Units:    %" PRId64 "\n",
           summary.total_stock_units);

    printf("\n  %sCALCULATION TOOLS%s\n", CYAN, RESET);

    printf("  Product profitability, profit margin, and break-even\n");
    printf("  calculations will be added in a later milestone.\n");

    pause_screen();
}

/* =========================================================
   MARKET EVENT HISTORY
   ========================================================= */

static void show_event_history_screen(
    sqlite3 *db,
    const User *user,
    const Business *business
)
{
    MarketEvent events[MAX_EVENTS];
    size_t count = 0;

    MMStatus status = finance_get_event_history(
        db,
        user->id,
        business->id,
        events,
        MAX_EVENTS,
        &count
    );

    clear_screen();
    print_header("MARKET EVENT HISTORY");

    printf("  Business: %s\n\n", business->name);

    if (status != MM_SUCCESS) {
        printf("%s  Could not retrieve event history.%s\n",
               RED, RESET);

        pause_screen();
        return;
    }

    if (count == 0) {
        printf("  No market events recorded.\n");
        pause_screen();
        return;
    }

    printf(
        "  %-5s %-22s %-12s %-8s %-12s\n",
        "ID",
        "EVENT",
        "RATE",
        "AFFECTED",
        "UNITS LOST"
    );

    printf("  ----------------------------------------------------------------\n");

    for (size_t i = 0; i < count; i++) {
        MarketEvent *event = &events[i];

        printf(
            "  %-5d %-22.22s %-12.2f %-8d %-12d\n",
            event->id,
            event->event_type,
            event->rate_percent,
            event->products_affected,
            event->units_lost
        );

        printf("        %s\n", event->created_at);
    }

    pause_screen();
}

/* =========================================================
   MARKET SIMULATION
   ========================================================= */

static void show_simulation_screen(void)
{
    clear_screen();
    print_header("MARKET SIMULATION");

    printf("  %sAVAILABLE SIMULATIONS%s\n\n", CYAN, RESET);

    printf("  [1] Inflation\n");
    printf("      Increase product costs and optionally selling prices.\n\n");

    printf("  [2] Supply Disruption\n");
    printf("      Simulate stock losses across selected products.\n\n");

    printf("  Simulation controls will be connected in a later milestone.\n");

    pause_screen();
}

/* =========================================================
   MAIN MENU
   ========================================================= */

static int dashboard_menu(void)
{
    const char *options[] = {
        "Dashboard",
        "Inventory Management",
        "Financial Analysis",
        "Market Simulation",
        "Event History",
        "Switch Business",
        "Logout and Exit"
    };

    const size_t option_count =
        sizeof(options) / sizeof(options[0]);

    size_t cursor = 0;

    while (1) {
        clear_screen();
        print_header("MAIN MENU");

        printf("  Select a module:\n\n");

        for (size_t i = 0; i < option_count; i++) {
            if (i == cursor) {
                printf(
                    "  %s> %s%s%s\n",
                    CYAN, BOLD, options[i], RESET
                );
            }
            else {
                printf("    %s\n", options[i]);
            }
        }

        printf("\n  W/S or UP/DOWN Navigate\n");
        printf("  D/ENTER Select | A/ESC Exit\n");

        int key = read_menu_key();

        if (key == KEY_UP) {
            cursor = cursor == 0
                ? option_count - 1
                : cursor - 1;
        }
        else if (key == KEY_DOWN) {
            cursor = (cursor + 1) % option_count;
        }
        else if (key == KEY_ENTER) {
            return (int)cursor;
        }
        else if (key == KEY_ESCAPE) {
            return 6;
        }
    }
}

/* =========================================================
   APPLICATION ENTRY POINT
   ========================================================= */

int main(void)
{
    sqlite3 *db = NULL;

    User user;
    Business business;

    initialize_terminal();

    if (database_open(&db, DATABASE_PATH) != MM_SUCCESS) {
        fprintf(stderr, "Could not open MarketMind database.\n");
        return EXIT_FAILURE;
    }

    if (database_initialize(db, SCHEMA_PATH) != MM_SUCCESS) {
        fprintf(stderr, "Could not initialize database.\n");

        database_close(&db);
        return EXIT_FAILURE;
    }

    while (1) {
        int login_result = authenticate_user(db, &user);

        if (login_result == 0) {
            break;
        }

        int business_selected =
            select_business(db, &user, &business);

        if (!business_selected) {
            break;
        }

        int logout_requested = 0;

        while (!logout_requested) {
            show_dashboard(db, &user, &business);

            int choice = dashboard_menu();

            switch (choice) {
                case 0:
                    /* Refresh dashboard. */
                    break;

                case 1:
                    run_inventory_module(
                        db,
                        &user,
                        &business
                    );
                    break;

                case 2:
                    show_finance_screen(
                        db,
                        &user,
                        &business
                    );
                    break;

                case 3:
                    show_simulation_screen();
                    break;

                case 4:
                    show_event_history_screen(
                        db,
                        &user,
                        &business
                    );
                    break;

                case 5:
                    if (!select_business(
                        db,
                        &user,
                        &business
                    )) {
                        logout_requested = 1;
                    }
                    break;

                case 6:
                    logout_requested = 1;
                    break;

                default:
                    break;
            }
        }

        break;
    }

    database_close(&db);

    clear_screen();

    printf(
        "\n%sMarketMind session ended.%s\n\n",
        CYAN,
        RESET
    );

    return EXIT_SUCCESS;
}
