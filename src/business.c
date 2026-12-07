/*
 * business.c - Business Setup & Main System
 * Module owner: Khubi Pradhan (69070503493)
 *
 * Handles business registration, starting capital, the main menu
 * display and shared input helpers used by the other modules.
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <ctype.h>
#include "business.h"
#include "reports.h"   /* sync_save() */

/* Business to save automatically (see enable_autosave) */
static const Business *autosave_biz = NULL;

void enable_autosave(const Business *biz)
{
    autosave_biz = biz;
}

void print_line(void)
{
    printf("------------------------------------------------\n");
}

void read_line(const char *prompt, char *buffer, int size)
{
    int i;

    /* Every change happens between two inputs, so saving here (only if
     * something changed) keeps data/business.csv always up to date,
     * even if the window is closed with the X button. */
    if (autosave_biz != NULL && sync_save(autosave_biz) < 0)
        printf("Warning: could not save to %s\n", data_file());

    printf("%s", prompt);

    if (fgets(buffer, size, stdin) == NULL) {
        /* End of input (Ctrl+D / Ctrl+Z, or the end of a test file).
         * Without this, read_int() would ask again forever. */
        printf("\nEnd of input. Goodbye!\n");
        exit(0);
    }

   
    if (strchr(buffer, '\n') != NULL) {
        buffer[strcspn(buffer, "\n")] = '\0';
    }
    else {
        while ((i = getchar()) != '\n' && i != EOF) {
           
        }
    }
}


/* 1 if text has a comma (commas would break the CSV save file) */
static int has_comma(const char *text)
{
    return strchr(text, ',') != NULL;
}

static int has_text(const char *text)
{
    int i;

    for (i = 0; text[i] != '\0'; i++) {
        if (!isspace((unsigned char)text[i]))
            return 1;
    }

    return 0;
}


int read_int(const char *prompt, int min, int max)
{
    char line[64];
    int value;
    char extra;

    while (1) {
        read_line(prompt, line, sizeof(line));

        if (sscanf(line, "%d %c", &value, &extra) == 1 &&
            value >= min && value <= max) {
            return value;
        }

        printf("Invalid input. Enter a number from %d to %d.\n",
               min, max);
    }
}


double read_double(const char *prompt, double min)
{
    char line[64];
    double value;
    char extra;

    while (1) {
        read_line(prompt, line, sizeof(line));

        if (sscanf(line, "%lf %c", &value, &extra) == 1 &&
            value >= min) {
            return value;
        }

        printf("Invalid input. Enter a number of at least %.2f.\n",
               min);
    }
}


void init_business(Business *biz)
{
    memset(biz, 0, sizeof(*biz));
}


void ask_currency(Business *biz)
{
    char line[64];

    while (1) {
        read_line("Currency (e.g. THB, USD, EUR): ", line, sizeof(line));

        if (!has_text(line) || line[0] == ' ')
            printf("Currency cannot be empty.\n");
        else if (has_comma(line) || strchr(line, ' ') != NULL)
            printf("Currency cannot contain commas or spaces.\n");
        else if (strlen(line) >= MAX_CURRENCY)
            printf("Use a short code of up to %d characters.\n", MAX_CURRENCY - 1);
        else
            break;
    }

    /* store codes in capitals: thb -> THB */
    for (int i = 0; line[i] != '\0'; i++)
        line[i] = (char)toupper((unsigned char)line[i]);
    strcpy(biz->currency, line);
}


void setup_business(Business *biz)
{
    if (biz->is_setup) {
        printf("\nA business is already registered.\n");
        printf("Existing business information will be kept.\n");
        return;
    }

    print_line();
    printf("              BUSINESS SETUP\n");
    print_line();

    
    do {
        read_line("Business name     : ", biz->name, MAX_NAME);

        if (!has_text(biz->name))
            printf("Business name cannot be empty.\n");
        else if (has_comma(biz->name))
            printf("Business name cannot contain commas.\n");

    } while (!has_text(biz->name) || has_comma(biz->name));

    do {
        read_line("Owner name        : ", biz->owner, MAX_NAME);

        if (!has_text(biz->owner))
            printf("Owner name cannot be empty.\n");
        else if (has_comma(biz->owner))
            printf("Owner name cannot contain commas.\n");

    } while (!has_text(biz->owner) || has_comma(biz->owner));

    ask_currency(biz);

    biz->starting_capital = read_double("Starting capital  : ", 0.0);

    
    biz->capital = biz->starting_capital;

    biz->is_setup = 1;

    printf("\nBusiness \"%s\" registered successfully!\n", biz->name);
    printf("Owner: %s\n", biz->owner);
    printf("Currency: %s\n", biz->currency);
    printf("Starting capital: %.2f %s\n", biz->capital, biz->currency);
}


void show_main_menu(const Business *biz)
{
    printf("\n");
    printf("================================================\n");
    printf("     MARKETMIND - Smart Business Simulator\n");

    if (biz->is_setup)
        printf("     %s | Capital: %.2f %s\n", biz->name, biz->capital, biz->currency);
    else
        printf("     No business registered yet.\n");

    printf("================================================\n");

    printf("  BUSINESS\n");
    printf("   1. Business setup\n");
    printf("   2. Product & inventory\n");
    printf("  ANALYSIS\n");
    printf("   3. Economic simulation\n");
    printf("   4. Financial summary\n");
    printf("   5. Market events\n");
    printf("   6. Compare strategies\n");
    printf("  DATA & TOOLS\n");
    printf("   7. Reports\n");
    printf("   8. Currency exchange & import forecast\n");
    printf("\n   0. Exit\n");

    print_line();
}
