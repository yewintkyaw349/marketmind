/*
 * business.c - Business Setup & Main System (Member 1)
 * Module owner: Khubi Pradhan (69070503493)
 *
 * Handles business registration, starting capital, the main menu
 * display and the shared input helpers used by the other modules.
 */
#include <stdio.h>
#include <string.h>
#include "business.h"

void print_line(void)
{
    printf("------------------------------------------------\n");
}

void read_line(const char *prompt, char *buffer, int size)
{
    printf("%s", prompt);
    if (fgets(buffer, size, stdin) == NULL) {
        buffer[0] = '\0';
        return;
    }
    buffer[strcspn(buffer, "\n")] = '\0';
}

int read_int(const char *prompt, int min, int max)
{
    char line[64];
    int value;

    while (1) {
        read_line(prompt, line, sizeof line);
        if (sscanf(line, "%d", &value) == 1 && value >= min && value <= max)
            return value;
        printf("  Invalid input. Please enter a number from %d to %d.\n", min, max);
    }
}

double read_double(const char *prompt, double min)
{
    char line[64];
    double value;

    while (1) {
        read_line(prompt, line, sizeof line);
        if (sscanf(line, "%lf", &value) == 1 && value >= min)
            return value;
        printf("  Invalid input. Please enter a value of at least %.2f.\n", min);
    }
}

void init_business(Business *biz)
{
    memset(biz, 0, sizeof *biz);
}

void setup_business(Business *biz)
{
    print_line();
    printf("              BUSINESS SETUP\n");
    print_line();

    read_line("Business name     : ", biz->name, MAX_NAME);
    read_line("Owner name        : ", biz->owner, MAX_NAME);
    biz->starting_capital = read_double("Starting capital  : ", 0.0);
    biz->capital = biz->starting_capital;
    biz->is_setup = 1;

    printf("\nBusiness \"%s\" registered with capital %.2f\n",
           biz->name, biz->capital);
}

void show_main_menu(const Business *biz)
{
    printf("\n");
    print_line();
    printf("     MARKETMIND - Smart Business Simulator\n");
    if (biz->is_setup)
        printf("     %s | Capital: %.2f\n", biz->name, biz->capital);
    print_line();
    printf(" 1. Business setup\n");
    printf(" 2. Product & inventory\n");
    printf(" 3. Economic simulation\n");
    printf(" 4. Financial summary\n");
    printf(" 5. Market events\n");
    printf(" 6. Compare strategies\n");
    printf(" 7. Reports\n");
    printf(" 0. Exit\n");
    print_line();
}
