
/*
 * main.c - MarketMind entry point
 * Module owner: Khubi Pradhan (69070503493)
 */

#include <stdio.h>

#include "common.h"
#include "business.h"
#include "inventory.h"
#include "simulation.h"
#include "finance.h"
#include "reports.h"
#include "currency.h"

/* MarketMind logo, shown on the start screen */
static const char *LOGO[] = {
    "                                     =%*   =%*",
    "                                    %#-  :##.",
    "                                  #%*   *%+",
    "            %:       %%         =%#.  -%#.",
    "          -%%%+    -%*  =      #%*   #%=",
    "         =%# *%*  #%=  :##:  +%%   +%*",
    "        +%+   .%%%*   .  =%*#%:  :##-",
    "      .*%.  #-  #+  +%=    **   *%*",
    "     :##   *%%+    ##- :#=    -#%.",
    "    =%+   *%=:%#-=%*    -##..#%=",
    "   +#-   +%-   *%#-       +%%#",
    "  =+.   -*-     :          .:",
};

static void print_logo(void)
{
    int i;

    printf("\n");
    for (i = 0; i < (int)(sizeof LOGO / sizeof LOGO[0]); i++)
        printf("%s\n", LOGO[i]);
}

/* Saves biz if it changed, so the website (and the next run) see it */
static void save_now(const Business *biz)
{
    if (sync_save(biz) < 0)
        printf("\nWarning: could not save to %s\n", data_file());
}

int main(void)
{
    Business biz;
    int choice, loaded;

    init_business(&biz);

    print_logo();
    printf("\nWelcome to MarketMind!\n");
    printf("Your Smart Business & Economic Simulator\n");

    /* Load the saved business, if there is one */
    loaded = sync_load(&biz);
    if (loaded >= 0)
        printf("\nLoaded \"%s\" with %d product(s) from %s\n",
               biz.name, loaded, data_file());
    else
        printf("\nNo saved business yet. It will be saved to %s\n", data_file());

    enable_autosave(&biz);       /* save whenever the data changes */

    /* First start on this device: set up the business right away */
    if (!biz.is_setup) {
        printf("\nLet's set up your business first.\n");
        setup_business(&biz);
    }
    /* Saved by an older version without a currency: ask once */
    else if (biz.currency[0] == '\0') {
        printf("\nWhich currency does \"%s\" use?\n", biz.name);
        ask_currency(&biz);
    }
    save_now(&biz);              /* before the menu reloads the file */

    do {
        /* Pick up any changes made on the inventory website */
        sync_load(&biz);

        show_main_menu(&biz);

        choice = read_int("Select an option: ", 0, 8);

        if (choice >= 2 && choice <= 8 && !biz.is_setup) {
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

            case 8:
                currency_menu(&biz);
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
