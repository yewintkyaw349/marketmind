
/*
 * main.c - MarketMind entry point
 * Module owner: Khubi Pradhan (69070503493)
 */

#include <stdio.h>
#include <stdlib.h>

#ifdef _WIN32
    #include <windows.h>
#else
    #include <unistd.h>
#endif

#include "common.h"
#include "business.h"
#include "inventory.h"
#include "simulation.h"
#include "finance.h"
#include "reports.h"

#define WEBSITE_URL "http://127.0.0.1:8000"   /* must match PORT in server.c */

void open_inventory_website(void)
{
    int result;

#ifdef _WIN32

    printf("\nStarting MarketMind inventory server...\n");

    result = system("start \"MarketMind Server\" server.exe");

    if (result != 0) {
        printf("Could not start server.exe. Build it using make server.\n");
        return;
    }

    Sleep(1500);

    result = system("start \"\" \"" WEBSITE_URL "\"");

#else

    printf("\nStarting MarketMind inventory server...\n");

    result = system("./server > /dev/null 2>&1 &");

    if (result != 0) {
        printf("Could not start the inventory server.\n");
        return;
    }

    sleep(1);

    result = system("xdg-open \"" WEBSITE_URL "\"");

#endif

    if (result != 0) {
        printf("Could not automatically open the browser.\n");
        printf("Visit: %s\n", WEBSITE_URL);
    } else {
        printf("Inventory website: %s\n", WEBSITE_URL);
    }
}

/* Saves biz to the CSV file so the website (and the next run) see it */
static void save_now(const Business *biz)
{
    if (biz->is_setup && save_business(biz, SAVE_FILE) < 0)
        printf("\nWarning: could not save to %s. "
               "Run MarketMind from the project folder.\n", SAVE_FILE);
}

int main(void)
{
    Business biz;
    int choice, loaded;

    init_business(&biz);

    printf("\nWelcome to MarketMind!\n");
    printf("Your Smart Business & Economic Simulator\n");

    /* Load the saved business, if there is one */
    loaded = load_business(&biz, SAVE_FILE);
    if (loaded >= 0)
        printf("\nLoaded \"%s\" with %d product(s) from %s.\n",
               biz.name, loaded, SAVE_FILE);

    do {
        /* Pick up any changes made on the inventory website */
        load_business(&biz, SAVE_FILE);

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
                save_now(&biz);         /* website reads the CSV file */
                open_inventory_website();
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

        save_now(&biz);                 /* save after every action and on exit */

    } while (choice != 0);

    return 0;
}
