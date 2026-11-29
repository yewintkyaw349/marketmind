/*
 * main.c - MarketMind entry point (Member 1, integration)
 */
#include <stdio.h>
#include "business.h"

int main(void)
{
    Business biz;
    int choice;

    init_business(&biz);

    do {
        show_main_menu(&biz);
        choice = read_int("Select an option: ", 0, 7);

        if (choice == 1)
            setup_business(&biz);
        else if (choice >= 2)
            printf("  This module will be connected after integration.\n");
    } while (choice != 0);

    printf("Thank you for using MarketMind.\n");
    return 0;
}
