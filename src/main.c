
/*
 * main.c - MarketMind entry point
 * Module owner: Khubi Pradhan (69070503493)
 *
 * Connects all project modules through the main menu.
 */

#include <stdio.h>

#include "business.h"
#include "inventory.h"
#include "simulation.h"
#include "finance.h"
#include "reports.h"

int main(void)
{
    Business biz;
    int choice;

    
    init_business(&biz);

    printf("\nWelcome to MarketMind!\n");
    printf("Your Smart Business & Economic Simulator\n");

    
    do {
        show_main_menu(&biz);

        
        choice = read_int("Select an option: ", 0, 7);

        if (choice >= 2 && choice <= 7 && !biz.is_setup) {
            printf("\nPlease complete business setup first (option 1).\n");
            continue;
        }


        switch (choice) {

            case 1:
                setup_business(&biz);
                break;

            case 2:
                inventory_menu(&biz);
                break;

            case 3:
                run_simulation(&biz);
                break;

            case 4:
                financial_summary(&biz);
                break;

            case 5:
                market_events_menu(&biz);
                break;

            case 6:
                compare_strategies(&biz);
                break;

            case 7:
                reports_menu(&biz);
                break;

            case 0:
                printf("\nThank you for using MarketMind!\n");
                printf("Goodbye!\n");
                break;
        }

    } while (choice != 0);

    return 0;
}
