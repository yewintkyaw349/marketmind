/*
 * tui_main.c - MarketMind terminal application
 *
 * Does everything the website does, in the terminal:
 *   Overview    today's sales, 14-day chart, best sellers, low stock
 *   Sales       new sale (cart), sale details, refunds, CSV export
 *   Inventory   add, update, restock, remove stock, delete, movements
 *   Finance     summary, profit / margin / break-even calculators
 *   Simulation  pricing simulator, inflation, supply disruption
 *   History     market event history with product snapshots
 *
 * Controls (shown at the bottom of every screen):
 *   Left/Right or Tab   switch tab        Up/Down or W/S   move
 *   Enter               select            Esc              back
 *   Q                   log out
 *
 * All data is shared with the website through the same SQLite
 * database, so a sale made here shows up on the website.
 */

#ifndef _WIN32
#define _POSIX_C_SOURCE 200809L
#endif

#include "common.h"
#include "database.h"
#include "auth.h"
#include "business.h"
#include "inventory.h"
#include "finance.h"
#include "sales.h"
#include "simulation.h"

#include <ctype.h>
#include <errno.h>
#include <inttypes.h>
#include <limits.h>
#include <math.h>
#include <stdarg.h>
#include <time.h>

#ifdef _WIN32
#include <conio.h>
#include <direct.h>
#include <windows.h>
#define make_folder(path) _mkdir(path)
#else
#include <sys/stat.h>
#include <termios.h>
#include <unistd.h>
#define make_folder(path) mkdir(path, 0755)
#endif

/* =========================================================
   LOOK AND FEEL
   ========================================================= */

#define WIDTH 76            /* inner width of every box */
#define MAX_BUSINESSES 100
#define MAX_PRODUCTS 200
#define MAX_EVENTS 100
#define MAX_SALES 200
#define INPUT_LENGTH 256
#define LOW_STOCK 10

#define RESET   "\033[0m"
#define BOLD    "\033[1m"
#define DIM     "\033[2m"
#define ITALIC  "\033[3m"
#define FRAME   "\033[38;5;67m"    /* steel blue box lines */
#define TEAL    "\033[38;5;80m"    /* teal accent (logo gradient) */
#define CREAM   "\033[38;5;230m"   /* paper cream */
#define GREEN   "\033[38;5;114m"
#define AMBER   "\033[38;5;221m"
#define RED     "\033[38;5;204m"
#define MUTED   "\033[38;5;245m"
#define WHITE   "\033[38;5;255m"
#define SELECT_BG "\033[48;5;24m"

#define KEY_UP     1001
#define KEY_DOWN   1002
#define KEY_LEFT   1003
#define KEY_RIGHT  1004
#define KEY_ENTER  13
#define KEY_ESCAPE 27
#define KEY_TAB    9

typedef struct {
    sqlite3 *db;
    User user;
    Business business;
} App;

static const char *TAB_NAMES[] = {
    "Overview", "Sales", "Inventory", "Finance", "Simulation", "History"
};
#define TAB_COUNT 6

/* Text shown in the title bar (business name). */
static char g_title_right[320] = "";

/* =========================================================
   TERMINAL
   ========================================================= */

static void terminal_init(void)
{
#ifdef _WIN32
    /* Colours and UTF-8 box characters in the Windows console. */
    HANDLE output = GetStdHandle(STD_OUTPUT_HANDLE);
    DWORD mode = 0;

    if (output != INVALID_HANDLE_VALUE && GetConsoleMode(output, &mode)) {
        SetConsoleMode(output, mode | ENABLE_VIRTUAL_TERMINAL_PROCESSING);
    }

    SetConsoleOutputCP(CP_UTF8);
    SetConsoleCP(CP_UTF8);
#endif
}

static void clear_screen(void)
{
    printf("\033[H\033[2J\033[3J");
    fflush(stdout);
}

#ifndef _WIN32
/* Read one byte without waiting for Enter. timeout: tenths of a second. */
static int raw_getc(int timeout)
{
    struct termios old_settings;
    struct termios raw;

    if (tcgetattr(STDIN_FILENO, &old_settings) != 0) {
        return getchar(); /* not a terminal (e.g. piped input) */
    }

    raw = old_settings;
    raw.c_lflag &= ~(tcflag_t)(ICANON | ECHO);
    raw.c_cc[VMIN] = timeout > 0 ? 0 : 1;
    raw.c_cc[VTIME] = (cc_t)timeout;
    tcsetattr(STDIN_FILENO, TCSANOW, &raw);

    unsigned char c = 0;
    ssize_t n = read(STDIN_FILENO, &c, 1);

    tcsetattr(STDIN_FILENO, TCSANOW, &old_settings);
    return n == 1 ? (int)c : -1;
}
#endif

/* One key press: arrows, Enter, Esc, Tab or a normal character. */
static int read_key(void)
{
#ifdef _WIN32
    int key = _getch();

    if (key == 0 || key == 224) {
        int arrow = _getch();

        if (arrow == 72) return KEY_UP;
        if (arrow == 80) return KEY_DOWN;
        if (arrow == 75) return KEY_LEFT;
        if (arrow == 77) return KEY_RIGHT;
        return -1;
    }

    if (key == '\r' || key == '\n') return KEY_ENTER;
    return key;
#else
    int key = raw_getc(0);

    if (key == EOF || key == -1) return 'q';
    if (key == '\n' || key == '\r') return KEY_ENTER;

    if (key == 27) {
        int next = raw_getc(1);

        if (next == '[' || next == 'O') {
            int code = raw_getc(1);

            if (code == 'A') return KEY_UP;
            if (code == 'B') return KEY_DOWN;
            if (code == 'C') return KEY_RIGHT;
            if (code == 'D') return KEY_LEFT;
            return -1;
        }

        return KEY_ESCAPE;
    }

    return key;
#endif
}

/* Same keys, with W/A/S/D as arrows. */
static int read_nav_key(void)
{
    int key = read_key();

    switch (key) {
        case 'w': case 'W': return KEY_UP;
        case 's': case 'S': return KEY_DOWN;
        case 'a': case 'A': return KEY_LEFT;
        case 'd': case 'D': return KEY_RIGHT;
        default: return key;
    }
}

/* =========================================================
   BOX DRAWING
   Every content line goes through ui_line(), which pads the
   text so the right border always lines up.
   ========================================================= */

/* Decode one UTF-8 character; returns its byte length. */
static int utf8_decode(const unsigned char *p, unsigned *codepoint)
{
    if (p[0] < 0x80) { *codepoint = p[0]; return 1; }
    if (p[0] >= 0xF0 && p[1] && p[2] && p[3]) {
        *codepoint = ((p[0] & 7u) << 18) | ((p[1] & 63u) << 12) |
                     ((p[2] & 63u) << 6) | (p[3] & 63u);
        return 4;
    }
    if (p[0] >= 0xE0 && p[1] && p[2]) {
        *codepoint = ((p[0] & 15u) << 12) | ((p[1] & 63u) << 6) | (p[2] & 63u);
        return 3;
    }
    if (p[0] >= 0xC0 && p[1]) {
        *codepoint = ((p[0] & 31u) << 6) | (p[1] & 63u);
        return 2;
    }
    *codepoint = '?';
    return 1;
}

/* Marks that sit on top of the previous letter (Thai vowels, accents). */
static int zero_width(unsigned cp)
{
    return (cp >= 0x0300 && cp <= 0x036F) || cp == 0x0E31 ||
           (cp >= 0x0E34 && cp <= 0x0E3A) || (cp >= 0x0E47 && cp <= 0x0E4E);
}

/* Visible width: skips colour codes, counts characters on screen. */
static int visible_width(const char *text)
{
    int width = 0;
    const unsigned char *p = (const unsigned char *)text;

    while (*p) {
        if (*p == 27) {
            while (*p && *p != 'm') p++;
            if (*p) p++;
            continue;
        }

        unsigned cp = 0;
        p += utf8_decode(p, &cp);
        if (!zero_width(cp)) width++;
    }

    return width;
}

static void repeat(const char *piece, int count)
{
    for (int i = 0; i < count; i++) {
        fputs(piece, stdout);
    }
}

/* ╭─┤ title ├──────────────── right ─╮ */
static void ui_box_top(const char *title, const char *right)
{
    int used = 0;

    printf(FRAME "╭─" RESET);
    used += 1;

    if (title != NULL && title[0] != '\0') {
        printf(FRAME "┤ " RESET BOLD WHITE "%s" RESET FRAME " ├" RESET,
               title);
        used += visible_width(title) + 4;
    }

    int right_width = right != NULL && right[0] ? visible_width(right) + 2 : 0;
    int fill = WIDTH + 2 - used - right_width - 1;

    printf(FRAME);
    repeat("─", fill > 0 ? fill : 0);
    printf(RESET);

    if (right_width) {
        printf(MUTED " %s " RESET, right);
    }

    printf(FRAME "─╮" RESET "\n");
}

/* ╰─[hint]─[hint]──────────────────╯ */
static void ui_box_bottom(const char *hints)
{
    int used = 1;

    printf(FRAME "╰─" RESET);

    if (hints != NULL && hints[0] != '\0') {
        /* hints look like "Enter|Select;Esc|Back" */
        char copy[256];
        snprintf(copy, sizeof(copy), "%s", hints);

        char *saveptr = copy;
        char *item;

        while ((item = saveptr) != NULL && *item) {
            char *end = strchr(item, ';');
            if (end) { *end = '\0'; saveptr = end + 1; } else { saveptr = NULL; }

            char *bar = strchr(item, '|');
            const char *label = "";
            if (bar) { *bar = '\0'; label = bar + 1; }

            printf(FRAME "[" RESET AMBER "%s" RESET MUTED " %s" RESET
                   FRAME "]─" RESET, item, label);
            used += visible_width(item) + visible_width(label) + 4;
        }
    }

    int fill = WIDTH + 2 - used;
    printf(FRAME);
    repeat("─", fill > 0 ? fill : 0);
    printf("╯" RESET "\n");
}

/* │ text ...padding... │ */
static void ui_line(const char *format, ...)
{
    char text[1024];
    va_list args;

    va_start(args, format);
    vsnprintf(text, sizeof(text), format, args);
    va_end(args);

    int pad = WIDTH - visible_width(text);

    printf(FRAME "│" RESET " %s" RESET, text);
    repeat(" ", pad > 0 ? pad : 0);
    printf(FRAME " │" RESET "\n");
}

static void ui_blank(void)
{
    ui_line("");
}

/* A thin divider inside a box. */
static void ui_rule(void)
{
    char line[WIDTH * 3 + 16];
    size_t used = 0;

    used += (size_t)snprintf(line, sizeof(line), MUTED);
    for (int i = 0; i < WIDTH && used + 4 < sizeof(line); i++) {
        memcpy(line + used, "─", 3);
        used += 3;
    }
    line[used] = '\0';
    ui_line("%s", line);
}

/* Title bar with tab strip, like a desktop app. */
static void ui_tabs(int active)
{
    ui_box_top("MarketMind " APP_VERSION, g_title_right);

    char row[512] = "";
    size_t used = 0;

    for (int i = 0; i < TAB_COUNT; i++) {
        used += (size_t)snprintf(row + used, sizeof(row) - used, "%s%s%s%s",
            i == 0 ? "" : MUTED " │ " RESET,
            i == active ? BOLD TEAL : MUTED,
            TAB_NAMES[i], RESET);
    }

    ui_line("%s", row);
    ui_box_bottom(NULL);
}

/* Money: 123456 with 2 digits -> "THB 1,234.56" */
static void format_money(char *out, size_t size, const Business *b,
                         int64_t minor)
{
    int digits = b->minor_unit_digits;
    if (digits < 0) digits = 0;
    if (digits > 3) digits = 3;
    uint64_t value = minor < 0 ? (uint64_t)(-(minor + 1)) + 1 : (uint64_t)minor;
    uint64_t divisor = 1;

    for (int i = 0; i < digits; i++) divisor *= 10;

    uint64_t whole = value / divisor;
    uint64_t fraction = value % divisor;

    char digits_text[32];
    snprintf(digits_text, sizeof(digits_text), "%" PRIu64, whole);

    /* Add thousands separators. */
    char grouped[48];
    size_t len = strlen(digits_text);
    size_t g = 0;

    for (size_t i = 0; i < len; i++) {
        grouped[g++] = digits_text[i];
        size_t left = len - i - 1;
        if (left > 0 && left % 3 == 0) grouped[g++] = ',';
    }
    grouped[g] = '\0';

    if (digits > 0) {
        char fraction_text[8];
        snprintf(fraction_text, sizeof(fraction_text), "%0*u", digits,
                 (unsigned)fraction);
        snprintf(out, size, "%s%s %s.%s", minor < 0 ? "-" : "",
                 b->currency_code, grouped, fraction_text);
    } else {
        snprintf(out, size, "%s%s %s", minor < 0 ? "-" : "",
                 b->currency_code, grouped);
    }
}

/* Short helper returning a static money string (two can be used per line). */
static const char *money(const Business *b, int64_t minor)
{
    static char buffers[6][48];
    static int next = 0;

    char *out = buffers[next];
    next = (next + 1) % 6;
    format_money(out, 48, b, minor);
    return out;
}

/* Copy and cut text to a fixed width (keeps tables straight).
   Counts UTF-8 characters, so names like "กาแฟ" line up too. */
static const char *fit(const char *text, int width)
{
    static char buffers[6][256];
    static int next = 0;

    char *out = buffers[next];
    next = (next + 1) % 6;

    if (width > 120) width = 120;

    int total = visible_width(text);
    size_t used = 0;
    int columns = 0;
    int limit = total > width ? width - 1 : width;

    for (const unsigned char *p = (const unsigned char *)text;
         *p && used < 200; ) {
        unsigned cp = 0;
        int bytes = utf8_decode(p, &cp);
        int cells = zero_width(cp) ? 0 : 1;

        if (columns + cells > limit) break;

        for (int i = 0; i < bytes; i++) out[used++] = (char)p[i];
        p += bytes;
        columns += cells;
    }

    if (total > width) {
        memcpy(out + used, "…", 3);
        used += 3;
        columns++;
    }

    while (columns < width && used < 250) {
        out[used++] = ' ';
        columns++;
    }

    out[used] = '\0';
    return out;
}

/* Left text and right-aligned amount on one boxed line. */
static void ui_pair(const char *colour, const char *left, const char *right)
{
    int gap = WIDTH - visible_width(right) - 1;
    ui_line("%s%s %s" RESET, colour, fit(left, gap), right);
}

/* =========================================================
   INPUT BELOW A SCREEN
   ========================================================= */

static void read_line(const char *prompt, char *buffer, size_t size)
{
    printf("  " TEAL "›" RESET " %s", prompt);
    fflush(stdout);

    if (fgets(buffer, (int)size, stdin) == NULL) {
        buffer[0] = '\0';
        return;
    }

    size_t length = strlen(buffer);

    if (length > 0 && buffer[length - 1] == '\n') {
        buffer[--length] = '\0';
    } else {
        int ch;
        while ((ch = getchar()) != '\n' && ch != EOF) { }
    }

    if (length > 0 && buffer[length - 1] == '\r') {
        buffer[length - 1] = '\0';
    }
}

static void read_password(const char *prompt, char *password, size_t capacity)
{
    size_t length = 0;

    printf("  " TEAL "›" RESET " %s", prompt);
    fflush(stdout);

#ifdef _WIN32
    while (1) {
        int ch = _getch();

        if (ch == '\r' || ch == '\n') break;
        if (ch == 3) { length = 0; break; }

        if (ch == 8) {
            if (length > 0) {
                length--;
                printf("\b \b");
            }
            continue;
        }

        if (ch >= 32 && ch <= 126 && length < capacity - 1) {
            password[length++] = (char)ch;
            printf("•");
        }
        fflush(stdout);
    }
#else
    struct termios old_settings;
    int hidden = tcgetattr(STDIN_FILENO, &old_settings) == 0;

    if (hidden) {
        struct termios quiet = old_settings;
        quiet.c_lflag &= ~(tcflag_t)ECHO;
        tcsetattr(STDIN_FILENO, TCSANOW, &quiet);
    }

    if (fgets(password, (int)capacity, stdin) != NULL) {
        length = strlen(password);
        while (length > 0 &&
               (password[length - 1] == '\n' || password[length - 1] == '\r')) {
            length--;
        }
    }

    if (hidden) {
        tcsetattr(STDIN_FILENO, TCSANOW, &old_settings);
    }
#endif

    password[length] = '\0';
    printf("\n");
}

/* Whole number between min and max. Returns 0 if cancelled/invalid. */
static int ask_int(const char *prompt, int min, int max, int *value)
{
    char input[64];
    read_line(prompt, input, sizeof(input));

    if (input[0] == '\0') return 0;

    errno = 0;
    char *end = NULL;
    long parsed = strtol(input, &end, 10);

    while (end && isspace((unsigned char)*end)) end++;

    if (end == input || *end != '\0' || errno == ERANGE ||
        parsed < min || parsed > max) {
        printf("  " RED "✖ Enter a whole number from %d to %d." RESET "\n",
               min, max);
        return 0;
    }

    *value = (int)parsed;
    return 1;
}

static int ask_double(const char *prompt, double min, double max,
                      double *value)
{
    char input[64];
    read_line(prompt, input, sizeof(input));

    if (input[0] == '\0') return 0;

    char *end = NULL;
    double parsed = strtod(input, &end);

    while (end && isspace((unsigned char)*end)) end++;

    if (end == input || *end != '\0' || !isfinite(parsed) ||
        parsed < min || parsed > max) {
        printf("  " RED "✖ Enter a number from %.2f to %.2f." RESET "\n",
               min, max);
        return 0;
    }

    *value = parsed;
    return 1;
}

/* Money typed in major units ("12.50"), stored in minor units. */
static int ask_money(const char *prompt, const Business *b, int64_t *amount)
{
    char input[64];
    read_line(prompt, input, sizeof(input));

    if (input[0] == '\0') return 0;

    char *end = NULL;
    double parsed = strtod(input, &end);

    while (end && isspace((unsigned char)*end)) end++;

    double scale = pow(10.0, b->minor_unit_digits);

    if (end == input || *end != '\0' || !isfinite(parsed) || parsed < 0 ||
        parsed * scale > 9.0e15) {
        printf("  " RED "✖ Enter an amount like 12.50" RESET "\n");
        return 0;
    }

    *amount = (int64_t)llround(parsed * scale);
    return 1;
}

static int ask_yes_no(const char *prompt)
{
    char input[16];
    read_line(prompt, input, sizeof(input));
    return input[0] == 'y' || input[0] == 'Y';
}

/* Result line + wait for a key. */
static void notice(int ok, const char *format, ...)
{
    char text[512];
    va_list args;

    va_start(args, format);
    vsnprintf(text, sizeof(text), format, args);
    va_end(args);

    printf("\n  %s%s %s" RESET "\n", ok ? GREEN : RED, ok ? "✔" : "✖", text);
    printf("  " MUTED "Press any key to continue…" RESET);
    fflush(stdout);
    read_key();
}

static const char *status_text(MMStatus status)
{
    switch (status) {
        case MM_SUCCESS: return "Done.";
        case MM_INVALID_INPUT: return "That input is not valid.";
        case MM_NOT_FOUND: return "Not found.";
        case MM_DATABASE_ERROR: return "Database error.";
        default: return "Something went wrong.";
    }
}

/* =========================================================
   GENERIC MENU
   Draws a boxed list. Returns the chosen index, or -1 for Esc.
   ========================================================= */

static int menu(const char *title, const char *intro,
                const char **options, const char **descriptions,
                int count, int *cursor)
{
    int position = cursor != NULL ? *cursor : 0;

    while (1) {
        clear_screen();
        ui_box_top(title, g_title_right);
        ui_blank();

        if (intro != NULL) {
            ui_line("%s", intro);
            ui_blank();
        }

        for (int i = 0; i < count; i++) {
            if (i == position) {
                ui_line(SELECT_BG CREAM BOLD " ▶ %-26s" RESET SELECT_BG
                        MUTED " %-45.45s" RESET,
                        options[i], descriptions ? descriptions[i] : "");
            } else {
                ui_line("   %-26s " MUTED "%-45.45s" RESET,
                        options[i], descriptions ? descriptions[i] : "");
            }
        }

        ui_blank();
        ui_box_bottom("↑↓|Move;Enter|Select;Esc|Back");

        int key = read_nav_key();

        if (key == KEY_UP) position = (position + count - 1) % count;
        else if (key == KEY_DOWN) position = (position + 1) % count;
        else if (key == KEY_ENTER || key == KEY_RIGHT) {
            if (cursor) *cursor = position;
            return position;
        }
        else if (key == KEY_ESCAPE || key == KEY_LEFT || key == 'q' ||
                 key == 'Q') {
            return -1;
        }
        else if (key >= '1' && key <= '9' && key - '1' < count) {
            if (cursor) *cursor = key - '1';
            return key - '1';
        }
    }
}

/* =========================================================
   LOGIN AND ACCOUNT
   ========================================================= */

/*
 * The MarketMind logo: two parallel zig-zag lines (a rising chart),
 * drawn with half-block characters, next to the "MARKET / MIND" wordmark.
 * Colours run from blue to teal, like the gradient on our slides.
 */
static void draw_logo(void)
{
    static const char *mark[] = {
        "                                 ▄███▀ ▄██▀ ",
        "                                ▄██▀ ▄██▀   ",
        "          ▄        ▄          ▄██▀  ███▀    ",
        "         ▄██▄     ▄██▄      ▄██▀  ▄██▀      ",
        "        ███▀██▄ ▄██▀▀██▄  ▄███  ▄██▀        ",
        "      ▄██▀  ▀█████    ▀██▄██▀ ▄██▀          ",
        "     ▄██▀ ██▄ ▀█▀ ▄██▄ ▀██▀ ▄███▀           ",
        "    ███ ▄██▀██▄  ███▀██▄   ▄██▀             ",
        "  ▄██▀ ███   █████▀   ▀██▄██▀               ",
        " ▄██ ▄██▀     ▀█▀      ▀███                 ",
    };
    static const char *word[] = {
        "",
        "",
        "",
        "M  A  R  K  E  T",
        "█▄ ▄█ █ █▄  █ █▀▀▄",
        "█ ▀ █ █ █ ▀▄█ █  █",
        "▀   ▀ ▀ ▀   ▀ ▀▀▀",
        "",
        "CPE101 · Business simulator",
        "",
    };
    static const int shade[] = { 75, 75, 74, 74, 73, 73, 80, 80, 116, 116 };

    for (size_t i = 0; i < sizeof(mark) / sizeof(mark[0]); i++) {
        const char *style = RESET;

        if (i == 3) {
            style = CREAM;                 /* MARKET: light weight */
        } else if (i >= 4 && i <= 6) {
            style = BOLD WHITE;            /* MIND: bold */
        } else if (i == 8) {
            style = MUTED;
        }

        ui_line(" \033[38;5;%dm%s" RESET "  %s%s" RESET,
                shade[i], mark[i], style, word[i]);
    }
}

static void centered(const char *text)
{
    int pad = (WIDTH - visible_width(text)) / 2;
    ui_line("%*s%s", pad > 0 ? pad : 0, "", text);
}

static void register_screen(App *app)
{
    char username[INPUT_LENGTH], email[INPUT_LENGTH];
    char password[INPUT_LENGTH], again[INPUT_LENGTH];
    User created;

    clear_screen();
    ui_box_top("Create account", "");
    ui_blank();
    ui_line("Username: 3+ letters, numbers or _");
    ui_line("Password: at least 12 characters");
    ui_blank();
    ui_box_bottom("Enter|Confirm each field");

    read_line("Username: ", username, sizeof(username));
    read_line("Email: ", email, sizeof(email));
    read_password("Password: ", password, sizeof(password));
    read_password("Repeat password: ", again, sizeof(again));

    if (strcmp(password, again) != 0) {
        notice(0, "Passwords do not match.");
    } else {
        MMStatus status = auth_register(app->db, username, email, password,
                                        &created);
        if (status == MM_SUCCESS) {
            notice(1, "Account created. You can sign in now.");
        } else {
            notice(0, "Could not create the account. The username or email may "
                      "be taken, or the password is under 12 characters.");
        }
    }

    memset(password, 0, sizeof(password));
    memset(again, 0, sizeof(again));
}

/* Returns 1 when signed in, 0 to exit. */
static int login_screen(App *app)
{
    const char *options[] = { "Sign in", "Create account", "Exit" };
    int cursor = 0;

    while (1) {
        clear_screen();
        ui_box_top("MarketMind " APP_VERSION, "terminal edition");
        ui_blank();
        draw_logo();
        ui_blank();
        centered(WHITE "Run your shop " TEAL ITALIC "like a pro." RESET);
        centered(MUTED "Sales · Inventory · Finance · Simulation" RESET);
        ui_blank();
        ui_rule();
        ui_blank();

        for (int i = 0; i < 3; i++) {
            char item[64];
            if (i == cursor) {
                snprintf(item, sizeof(item), SELECT_BG CREAM BOLD "  ▶ %-16s" RESET,
                         options[i]);
            } else {
                snprintf(item, sizeof(item), "    %-16s", options[i]);
            }
            centered(item);
        }

        ui_blank();
        ui_box_bottom("↑↓|Move;Enter|Select;Esc|Exit");

        int key = read_nav_key();

        if (key == KEY_UP) cursor = (cursor + 2) % 3;
        else if (key == KEY_DOWN) cursor = (cursor + 1) % 3;
        else if (key == KEY_ESCAPE || key == 'q' || key == 'Q') return 0;
        else if (key == KEY_ENTER) {
            if (cursor == 2) return 0;

            if (cursor == 1) {
                register_screen(app);
                continue;
            }

            char username[INPUT_LENGTH], password[INPUT_LENGTH];
            printf("\n");
            read_line("Username: ", username, sizeof(username));
            read_password("Password: ", password, sizeof(password));

            MMStatus status = auth_login(app->db, username, password,
                                         &app->user);
            memset(password, 0, sizeof(password));

            if (status == MM_SUCCESS) {
                return 1;
            }

            notice(0, "Wrong username or password.");
        }
    }
}

/* =========================================================
   BUSINESS
   ========================================================= */

static void set_title(const App *app)
{
    snprintf(g_title_right, sizeof(g_title_right), "%s · %s · %s",
             app->user.username, app->business.name,
             app->business.currency_code);
}

static int create_business(App *app)
{
    char name[INPUT_LENGTH], currency[16];
    int64_t capital = 0;
    Business sample = { .minor_unit_digits = 2 };

    clear_screen();
    ui_box_top("New business", "");
    ui_blank();
    ui_line("Currencies: THB, USD, EUR, GBP, NPR, JPY, KWD");
    ui_line("Starting capital is the cash you begin with.");
    ui_blank();
    ui_box_bottom("Enter|Confirm each field");

    read_line("Business name: ", name, sizeof(name));
    read_line("Currency [THB]: ", currency, sizeof(currency));

    if (currency[0] == '\0') snprintf(currency, sizeof(currency), "THB");
    for (char *c = currency; *c; c++) *c = (char)toupper((unsigned char)*c);

    snprintf(sample.currency_code, sizeof(sample.currency_code), "%.3s",
             currency);
    if (strcmp(currency, "JPY") == 0) sample.minor_unit_digits = 0;
    if (strcmp(currency, "KWD") == 0) sample.minor_unit_digits = 3;

    if (!ask_money("Starting capital: ", &sample, &capital)) {
        notice(0, "Cancelled.");
        return 0;
    }

    MMStatus status = business_create_with_currency(
        app->db, app->user.id, name, capital, currency, &app->business);

    if (status != MM_SUCCESS) {
        notice(0, "Could not create the business (name taken or currency "
                  "not supported).");
        return 0;
    }

    set_title(app);
    notice(1, "Business \"%s\" created.", app->business.name);
    return 1;
}

/* Choose (or create) the business to work with. 0 = log out. */
static int choose_business(App *app)
{
    static Business list[MAX_BUSINESSES];
    size_t count = 0;

    while (1) {
        if (business_list(app->db, app->user.id, list, MAX_BUSINESSES,
                          &count) != MM_SUCCESS) {
            notice(0, "Could not load your businesses.");
            return 0;
        }

        const char *options[MAX_BUSINESSES + 1];
        const char *details[MAX_BUSINESSES + 1];
        static char detail_text[MAX_BUSINESSES][64];

        for (size_t i = 0; i < count; i++) {
            options[i] = list[i].name;
            snprintf(detail_text[i], sizeof(detail_text[i]), "%s · cash %s",
                     list[i].currency_code,
                     money(&list[i], list[i].current_capital_minor_units));
            details[i] = detail_text[i];
        }

        options[count] = "+ Create new business";
        details[count] = "Start a new shop";

        snprintf(g_title_right, sizeof(g_title_right), "%s",
                 app->user.username);

        int choice = menu("Choose a business",
                          "Pick the business you want to manage.",
                          options, details, (int)count + 1, NULL);

        if (choice < 0) return 0;

        if ((size_t)choice == count) {
            if (create_business(app)) return 1;
            continue;
        }

        app->business = list[choice];
        set_title(app);
        return 1;
    }
}

/* Reload business (capital changes after sales). */
static void refresh_business(App *app)
{
    Business fresh;
    if (business_get(app->db, app->user.id, app->business.id, &fresh)
        == MM_SUCCESS) {
        app->business = fresh;
    }
}

/* =========================================================
   CSV EXPORT (writes files next to the program)
   ========================================================= */


#define EXPORT_BUFFER_SIZE (2 * 1024 * 1024)

static void export_csv(App *app, int products)
{
    static char buffer[EXPORT_BUFFER_SIZE];

    MMStatus status = products
        ? sales_export_products_csv(app->db, app->user.id, app->business.id,
                                    buffer, sizeof(buffer))
        : sales_export_csv(app->db, app->user.id, app->business.id,
                           buffer, sizeof(buffer));

    if (status != MM_SUCCESS) {
        notice(0, "Export failed: %s", status_text(status));
        return;
    }

    make_folder("exports");

    char date[16];
    time_t now = time(NULL);
    struct tm *local = localtime(&now);
    strftime(date, sizeof(date), "%Y%m%d", local);

    char path[256];
    snprintf(path, sizeof(path), "exports/marketmind_%s_%d_%s.csv",
             products ? "products" : "sales", app->business.id, date);

    FILE *file = fopen(path, "wb");

    if (file == NULL) {
        notice(0, "Could not write %s", path);
        return;
    }

    size_t length = strlen(buffer);
    size_t written = fwrite(buffer, 1, length, file);
    fclose(file);

    notice(written == length, "Saved %s (opens in Excel or Google Sheets).",
           path);
}

/* =========================================================
   SHARED LISTS
   ========================================================= */

static Product g_products[MAX_PRODUCTS];
static size_t g_product_count = 0;

static void load_products(App *app)
{
    if (inventory_list_products(app->db, app->user.id, app->business.id,
                                g_products, MAX_PRODUCTS, &g_product_count)
        != MM_SUCCESS) {
        g_product_count = 0;
    }
}

static Product *find_product(int id)
{
    for (size_t i = 0; i < g_product_count; i++) {
        if (g_products[i].id == id) return &g_products[i];
    }
    return NULL;
}

static const char *stock_colour(int stock)
{
    if (stock == 0) return RED;
    if (stock < LOW_STOCK) return AMBER;
    return GREEN;
}

/* Product table inside a box. limit 0 = all. */
static void product_table(const App *app, size_t limit)
{
    if (g_product_count == 0) {
        ui_line(MUTED "No products yet. Use “Add product” in Inventory." RESET);
        return;
    }

    ui_line(MUTED "%-5s %-26s %15s %15s %8s" RESET, "ID", "PRODUCT", "COST",
            "PRICE", "STOCK");

    size_t shown = limit && g_product_count > limit ? limit : g_product_count;

    for (size_t i = 0; i < shown; i++) {
        const Product *p = &g_products[i];
        ui_line("%-5d %s %15s %15s %s%8d" RESET, p->id, fit(p->name, 26),
                money(&app->business, p->cost_price_minor_units),
                money(&app->business, p->selling_price_minor_units),
                stock_colour(p->stock_quantity), p->stock_quantity);
    }

    if (shown < g_product_count) {
        ui_line(MUTED "… and %zu more (Inventory → View all products)" RESET,
                g_product_count - shown);
    }
}

/* Draw a full-screen form: tabs + a box with the product list. */
static void form_screen(App *app, int tab, const char *title,
                        const char *help, int with_products)
{
    clear_screen();
    ui_tabs(tab);
    ui_box_top(title, "");

    if (help != NULL) {
        ui_line("%s", help);
    }

    if (with_products) {
        ui_blank();
        product_table(app, 14);
    }

    ui_box_bottom("Enter|Confirm;empty|Cancel");
}

/* Ask for a product ID from the list. NULL if cancelled. */
static Product *ask_product(const char *prompt)
{
    int id = 0;

    if (!ask_int(prompt, 1, INT_MAX, &id)) return NULL;

    Product *p = find_product(id);

    if (p == NULL) {
        printf("  " RED "✖ No product with ID %d." RESET "\n", id);
    }

    return p;
}

/* =========================================================
   TAB 0: OVERVIEW
   ========================================================= */

static void draw_overview(App *app)
{
    SalesSummary s;
    DailySales daily[14];
    TopProduct top[5];
    FinancialSummary f;
    size_t days = 0, top_count = 0;
    const Business *b = &app->business;

    memset(&s, 0, sizeof(s));
    memset(&f, 0, sizeof(f));
    sales_get_summary(app->db, app->user.id, b->id, &s);
    sales_get_daily(app->db, app->user.id, b->id, 14, daily, 14, &days);
    sales_get_top_products(app->db, app->user.id, b->id, top, 5, &top_count);
    finance_get_summary(app->db, app->user.id, b->id, &f);
    load_products(app);

    ui_line(MUTED "%-19s %-19s %-19s %-16s" RESET, "TODAY'S REVENUE",
            "TRANSACTIONS", "GROSS PROFIT", "CASH BALANCE");
    char units[32];
    snprintf(units, sizeof(units), "%d (%d units)", s.today_transactions,
             s.today_units);
    ui_line(TEAL BOLD "%-19s" RESET " %-19s " GREEN "%-19s" RESET " %-16s",
            money(b, s.today_revenue_minor_units), units,
            money(b, s.today_profit_minor_units),
            money(b, f.current_capital_minor_units));
    ui_rule();

    /* 5-row bar chart on the left, best sellers on the right. */
    int64_t max = 1;
    int64_t total = 0;
    for (size_t i = 0; i < days; i++) {
        if (daily[i].revenue_minor_units > max) max = daily[i].revenue_minor_units;
        total += daily[i].revenue_minor_units;
    }

    char header[64];
    snprintf(header, sizeof(header), "Revenue, 14 days: %s", money(b, total));
    ui_line(WHITE BOLD "%-44s" RESET WHITE BOLD "Best sellers" RESET, header);

    for (int row = 5; row >= 1; row--) {
        char bars[256] = "";
        size_t used = 0;

        for (size_t i = 0; i < days; i++) {
            double height = (double)daily[i].revenue_minor_units / (double)max * 5.0;
            const char *cell = height >= row ? "██ "
                             : height >= row - 0.5 && height > 0 ? "▄▄ " : "   ";
            used += (size_t)snprintf(bars + used, sizeof(bars) - used, "%s%s",
                                     i == days - 1 ? TEAL : FRAME, cell);
        }

        char right[96] = "";
        size_t index = (size_t)(5 - row);
        if (index < top_count) {
            snprintf(right, sizeof(right), "%zu. %s " MUTED "%d sold" RESET,
                     index + 1, fit(top[index].product_name, 14),
                     top[index].units);
        } else if (index == 0) {
            snprintf(right, sizeof(right), MUTED "No sales yet" RESET);
        }

        ui_line("%s" RESET "  %s", bars, right);
    }

    if (days >= 14) {
        ui_line(MUTED "%-6.6s%36s" RESET, daily[0].date + 5, "today");
    }

    ui_rule();

    /* Low stock line. */
    char low[512] = "";
    size_t used = 0;
    int low_count = 0;

    for (size_t i = 0; i < g_product_count && used < 300; i++) {
        if (g_products[i].stock_quantity < LOW_STOCK) {
            used += (size_t)snprintf(low + used, sizeof(low) - used,
                "%s%.14s %s%d" RESET, low_count ? MUTED " · " RESET : "",
                g_products[i].name,
                stock_colour(g_products[i].stock_quantity),
                g_products[i].stock_quantity);
            low_count++;
            if (low_count == 4) break;
        }
    }

    ui_line("%sLow stock:%s %s", AMBER, RESET,
            low_count ? low : GREEN "all products have 10+ units" RESET);
}

/* =========================================================
   TAB 1: SALES
   ========================================================= */

static Sale g_sales[MAX_SALES];

static void sale_row(const Business *b, const Sale *s)
{
    int refunded = strcmp(s->status, "REFUNDED") == 0;
    ui_line("#%-5d %-17.16s %5d  %-9s %16s  %s%-9s" RESET, s->id,
            s->created_at, s->unit_count, s->payment_method,
            money(b, s->total_minor_units), refunded ? RED : GREEN,
            refunded ? "Refunded" : "Completed");
}

static void draw_sales(App *app)
{
    SalesSummary s;
    size_t count = 0;
    const Business *b = &app->business;

    memset(&s, 0, sizeof(s));
    sales_get_summary(app->db, app->user.id, b->id, &s);
    sales_list(app->db, app->user.id, b->id, g_sales, 6, &count);

    ui_line("Today " TEAL BOLD "%s" RESET " from %d sales · all time %s · "
            "%d refunds", money(b, s.today_revenue_minor_units),
            s.today_transactions, money(b, s.total_revenue_minor_units),
            s.refunded_transactions);
    ui_rule();
    ui_line(MUTED "%-6s %-17s %5s  %-9s %16s  %-9s" RESET, "SALE", "DATE",
            "UNITS", "PAYMENT", "TOTAL", "STATUS");

    if (count == 0) {
        ui_line(MUTED "No sales yet. Choose “New sale” below." RESET);
    }

    for (size_t i = 0; i < count; i++) {
        sale_row(b, &g_sales[i]);
    }
}

typedef struct {
    int product_id;
    int quantity;
} CartLine;

static void show_receipt(App *app, int sale_id)
{
    Sale sale;
    SaleItem items[SALES_MAX_LINES];
    size_t count = 0;
    const Business *b = &app->business;

    if (sales_get(app->db, app->user.id, b->id, sale_id, &sale) != MM_SUCCESS ||
        sales_get_items(app->db, app->user.id, b->id, sale_id, items,
                        SALES_MAX_LINES, &count) != MM_SUCCESS) {
        notice(0, "Sale #%d not found.", sale_id);
        return;
    }

    clear_screen();
    ui_tabs(1);

    char title[32];
    snprintf(title, sizeof(title), "Sale #%d", sale.id);
    ui_box_top(title, sale.status);
    ui_line(MUTED "%s · %s%s%s" RESET, sale.created_at, sale.payment_method,
            sale.note[0] ? " · " : "", sale.note);
    ui_rule();

    for (size_t i = 0; i < count; i++) {
        char left[192];
        snprintf(left, sizeof(left), "%d × %s @ %s", items[i].quantity,
                 items[i].product_name,
                 money(b, items[i].unit_price_minor_units));
        ui_pair("", left, money(b, items[i].line_total_minor_units));
    }

    ui_rule();
    ui_pair("", "Subtotal", money(b, sale.subtotal_minor_units));
    ui_pair("", "Discount", money(b, -sale.discount_minor_units));
    ui_pair("", "Cost of goods", money(b, sale.cost_total_minor_units));
    ui_pair(GREEN, "Gross profit", money(b, sale.gross_profit_minor_units));
    ui_pair(TEAL BOLD, "TOTAL", money(b, sale.total_minor_units));

    int completed = strcmp(sale.status, "COMPLETED") == 0;
    ui_box_bottom(completed ? "R|Refund;any key|Back" : "any key|Back");

    int key = read_key();

    if (completed && (key == 'r' || key == 'R')) {
        printf("\n");
        if (ask_yes_no("Refund this sale and put the stock back? (y/N): ")) {
            MMStatus status = sales_refund(app->db, app->user.id, b->id,
                                           sale_id);
            if (status == MM_SUCCESS) {
                notice(1, "Sale #%d refunded.", sale_id);
            } else {
                notice(0, "Refund failed (capital may be too low).");
            }
        }
    }
}

static void new_sale(App *app)
{
    CartLine cart[SALES_MAX_LINES];
    size_t lines = 0;
    const Business *b = &app->business;

    load_products(app);

    if (g_product_count == 0) {
        notice(0, "Add products in Inventory first.");
        return;
    }

    while (1) {
        int64_t subtotal = 0;

        clear_screen();
        ui_tabs(1);
        ui_box_top("New sale", "Step 1: add products");
        ui_line(MUTED "%-5s %-30s %16s %10s" RESET, "ID", "PRODUCT", "PRICE",
                "AVAILABLE");

        for (size_t i = 0; i < g_product_count && i < 12; i++) {
            const Product *p = &g_products[i];
            int in_cart = 0;
            for (size_t c = 0; c < lines; c++) {
                if (cart[c].product_id == p->id) in_cart = cart[c].quantity;
            }
            int left = p->stock_quantity - in_cart;
            ui_line("%-5d %s %16s %s%10d" RESET, p->id, fit(p->name, 30),
                    money(b, p->selling_price_minor_units), stock_colour(left),
                    left);
        }

        if (g_product_count > 12) {
            ui_line(MUTED "… %zu more products: type their ID" RESET,
                    g_product_count - 12);
        }

        ui_rule();
        ui_line(WHITE BOLD "Cart" RESET);

        if (lines == 0) {
            ui_line(MUTED "empty" RESET);
        }

        for (size_t c = 0; c < lines; c++) {
            const Product *p = find_product(cart[c].product_id);
            int64_t line_total = p->selling_price_minor_units * cart[c].quantity;
            subtotal += line_total;
            char left[192];
            snprintf(left, sizeof(left), "%d × %s", cart[c].quantity, p->name);
            ui_pair("", left, money(b, line_total));
        }

        ui_pair(TEAL BOLD, "Subtotal", money(b, subtotal));
        ui_box_bottom("ID|Add product;0|Checkout;empty|Cancel");

        int id = 0;
        char input[32];
        read_line("Product ID (0 = checkout): ", input, sizeof(input));

        if (input[0] == '\0') {
            if (lines == 0 || ask_yes_no("Cancel this sale? (y/N): ")) return;
            continue;
        }

        id = atoi(input);

        if (id == 0) {
            if (lines > 0) break;
            continue;
        }

        Product *p = find_product(id);

        if (p == NULL) {
            notice(0, "No product with ID %d.", id);
            continue;
        }

        size_t slot = lines;
        for (size_t c = 0; c < lines; c++) {
            if (cart[c].product_id == id) slot = c;
        }

        int already = slot < lines ? cart[slot].quantity : 0;
        int available = p->stock_quantity - already;

        if (available <= 0) {
            notice(0, "No more %s in stock.", p->name);
            continue;
        }

        char prompt[192];
        snprintf(prompt, sizeof(prompt), "Quantity of %s (1-%d): ",
                 p->name, available);

        int quantity = 0;
        if (!ask_int(prompt, 1, available, &quantity)) {
            notice(0, "Not added.");
            continue;
        }

        if (slot == lines) {
            if (lines == SALES_MAX_LINES) {
                notice(0, "The cart is full.");
                continue;
            }
            cart[lines].product_id = id;
            cart[lines].quantity = 0;
            lines++;
        }

        cart[slot].quantity += quantity;
    }

    /* Step 2: checkout. */
    int64_t discount = 0;
    char input[64];
    printf("\n");
    read_line("Discount (empty = none): ", input, sizeof(input));

    if (input[0] != '\0') {
        double value = strtod(input, NULL);
        if (!(value >= 0)) value = 0;
        discount = (int64_t)llround(value * pow(10.0, b->minor_unit_digits));
    }

    static const char *methods[] = { "CASH", "CARD", "TRANSFER", "QR" };
    int method = 1;
    printf("  " MUTED "Payment: 1 Cash · 2 Card · 3 Transfer · 4 QR" RESET "\n");
    if (!ask_int("Payment method [1]: ", 1, 4, &method)) method = 1;

    char note[SALES_NOTE_LENGTH];
    read_line("Note (optional): ", note, sizeof(note));

    SaleLineInput input_lines[SALES_MAX_LINES];
    for (size_t c = 0; c < lines; c++) {
        input_lines[c].product_id = cart[c].product_id;
        input_lines[c].quantity = cart[c].quantity;
    }

    Sale sale;
    MMStatus status = sales_create(app->db, app->user.id, b->id, input_lines,
                                   lines, discount, methods[method - 1], note,
                                   &sale);

    if (status != MM_SUCCESS) {
        notice(0, "Sale not saved: %s (is the discount bigger than the total?)",
               status_text(status));
        return;
    }

    refresh_business(app);
    show_receipt(app, sale.id);
}

static void all_sales(App *app)
{
    size_t count = 0;
    sales_list(app->db, app->user.id, app->business.id, g_sales, 18, &count);

    clear_screen();
    ui_tabs(1);
    ui_box_top("Latest sales", "newest first");
    ui_line(MUTED "%-6s %-17s %5s  %-9s %16s  %-9s" RESET, "SALE", "DATE",
            "UNITS", "PAYMENT", "TOTAL", "STATUS");

    if (count == 0) ui_line(MUTED "No sales yet." RESET);

    for (size_t i = 0; i < count; i++) sale_row(&app->business, &g_sales[i]);

    ui_box_bottom("ID|Open sale;empty|Back");

    int id = 0;
    if (count > 0 && ask_int("Open sale # (empty = back): ", 1, INT_MAX, &id)) {
        show_receipt(app, id);
    }
}

static void open_sale(App *app)
{
    int id = 0;
    printf("\n");
    if (ask_int("Sale number: ", 1, INT_MAX, &id)) {
        show_receipt(app, id);
    }
}

/* =========================================================
   TAB 2: INVENTORY
   ========================================================= */

static void draw_inventory(App *app)
{
    load_products(app);

    int64_t units = 0;
    int low = 0;
    int64_t value = 0;

    for (size_t i = 0; i < g_product_count; i++) {
        units += g_products[i].stock_quantity;
        value += g_products[i].cost_price_minor_units * g_products[i].stock_quantity;
        if (g_products[i].stock_quantity < LOW_STOCK) low++;
    }

    ui_line("%zu products · %" PRId64 " units · stock value " TEAL "%s" RESET
            " · %s%d low" RESET, g_product_count, units,
            money(&app->business, value), low ? AMBER : GREEN, low);
    ui_rule();
    product_table(app, 8);
}

static void view_products(App *app)
{
    load_products(app);
    clear_screen();
    ui_tabs(2);
    ui_box_top("All products", "");
    product_table(app, 0);
    ui_box_bottom("any key|Back");
    read_key();
}

static void add_product(App *app)
{
    char name[MAX_NAME_LENGTH];
    int64_t cost = 0, price = 0;
    int stock = 0;

    form_screen(app, 2, "Add product", "Prices are per unit, e.g. 12.50", 0);
    read_line("Product name: ", name, sizeof(name));
    if (name[0] == '\0') return;
    if (!ask_money("Cost price: ", &app->business, &cost)) return;
    if (!ask_money("Selling price: ", &app->business, &price) || price == 0) {
        notice(0, "Selling price must be more than zero.");
        return;
    }
    if (!ask_int("Starting stock: ", 0, 1000000, &stock)) return;

    Product product;
    MMStatus status = inventory_add_product(app->db, app->user.id,
        app->business.id, name, cost, price, stock, &product);

    if (status == MM_SUCCESS) {
        notice(1, "Added %s (ID %d).", product.name, product.id);
    } else {
        notice(0, "Could not add: %s (is the name already used?)",
               status_text(status));
    }
}

static void update_prices(App *app)
{
    load_products(app);
    form_screen(app, 2, "Update prices", "Leave a price empty to keep it.", 1);

    Product *p = ask_product("Product ID: ");
    if (p == NULL) return;

    int64_t cost = p->cost_price_minor_units;
    int64_t price = p->selling_price_minor_units;
    char prompt[192];

    snprintf(prompt, sizeof(prompt), "New cost [%s]: ",
             money(&app->business, cost));
    ask_money(prompt, &app->business, &cost);
    snprintf(prompt, sizeof(prompt), "New selling price [%s]: ",
             money(&app->business, price));
    ask_money(prompt, &app->business, &price);

    MMStatus status = inventory_update_product(app->db, app->user.id,
        app->business.id, p->id, cost, price);
    notice(status == MM_SUCCESS, "%s", status == MM_SUCCESS
           ? "Prices updated." : status_text(status));
}

static void restock(App *app)
{
    load_products(app);
    form_screen(app, 2, "Restock", "Add units that arrived from your supplier.", 1);

    Product *p = ask_product("Product ID: ");
    if (p == NULL) return;

    int quantity = 0;
    if (!ask_int("Units to add: ", 1, 1000000, &quantity)) return;

    MMStatus status = inventory_restock_product(app->db, app->user.id,
        app->business.id, p->id, quantity);
    notice(status == MM_SUCCESS, "%s", status == MM_SUCCESS
           ? "Stock added." : status_text(status));
}

static void remove_stock(App *app)
{
    load_products(app);
    form_screen(app, 2, "Remove stock",
                "For damaged, expired or lost items (not sales).", 1);

    Product *p = ask_product("Product ID: ");
    if (p == NULL) return;

    int quantity = 0;
    if (!ask_int("Units to remove: ", 1, p->stock_quantity > 0
                 ? p->stock_quantity : 1, &quantity)) return;

    static const char *reasons[] = { "DAMAGED", "EXPIRED", "LOST", "OTHER" };
    int reason = 4;
    printf("  " MUTED "Reason: 1 Damaged · 2 Expired · 3 Lost · 4 Other" RESET "\n");
    if (!ask_int("Reason [4]: ", 1, 4, &reason)) reason = 4;

    char note[128];
    read_line("Note (optional): ", note, sizeof(note));

    MMStatus status = inventory_remove_stock(app->db, app->user.id,
        app->business.id, p->id, quantity, reasons[reason - 1], note);
    notice(status == MM_SUCCESS, "%s", status == MM_SUCCESS
           ? "Stock removed and recorded." : status_text(status));
}

static void delete_product(App *app)
{
    load_products(app);
    form_screen(app, 2, "Delete product",
                "Past sales keep the product name.", 1);

    Product *p = ask_product("Product ID: ");
    if (p == NULL) return;

    char prompt[192];
    snprintf(prompt, sizeof(prompt), "Delete %s for good? (y/N): ", p->name);
    if (!ask_yes_no(prompt)) return;

    MMStatus status = inventory_remove_product(app->db, app->user.id,
        app->business.id, p->id);
    notice(status == MM_SUCCESS, "%s", status == MM_SUCCESS
           ? "Product deleted." : status_text(status));
}

static void stock_movements(App *app, int tab)
{
    static StockMovement moves[18];
    size_t count = 0;

    inventory_list_movements(app->db, app->user.id, app->business.id, moves,
                             18, &count);

    clear_screen();
    ui_tabs(tab);
    ui_box_top("Stock movements", "latest 18");
    ui_line(MUTED "%-16s %-16s %-10s %7s %-11s %s" RESET, "DATE", "PRODUCT",
            "TYPE", "QTY", "STOCK", "NOTE");

    if (count == 0) ui_line(MUTED "No movements yet." RESET);

    for (size_t i = 0; i < count; i++) {
        const StockMovement *m = &moves[i];
        int in = strcmp(m->direction, "IN") == 0;
        char change[24];
        snprintf(change, sizeof(change), "%d→%d", m->old_stock, m->new_stock);
        ui_line("%-16.16s %s %-10s %s%+7d" RESET " %-11s " MUTED "%s" RESET,
                m->created_at, fit(m->product_name, 16), m->movement_type,
                in ? GREEN : RED, in ? m->quantity : -m->quantity, change,
                fit(m->note, 10));
    }

    ui_box_bottom("any key|Back");
    read_key();
}

/* =========================================================
   TAB 3: FINANCE
   ========================================================= */

static void draw_finance(App *app)
{
    FinancialSummary f;
    SalesSummary s;
    const Business *b = &app->business;

    memset(&f, 0, sizeof(f));
    memset(&s, 0, sizeof(s));
    finance_get_summary(app->db, app->user.id, b->id, &f);
    sales_get_summary(app->db, app->user.id, b->id, &s);

    double margin = finance_calc_margin(s.total_revenue_minor_units,
                                        s.total_profit_minor_units);

    ui_line(WHITE BOLD "%-37s" RESET " " WHITE BOLD "%s" RESET,
            "Position", "Sales (all time)");
    ui_line("Cash balance      %19s  Revenue          %19s",
            money(b, f.current_capital_minor_units),
            money(b, s.total_revenue_minor_units));
    ui_line("Stock value       %19s  Cost of goods    %19s",
            money(b, f.inventory_value_minor_units),
            money(b, s.total_cost_minor_units));
    ui_line("Total assets      " TEAL "%19s" RESET "  Gross profit     " GREEN
            "%19s" RESET, money(b, f.total_assets_minor_units),
            money(b, s.total_profit_minor_units));
    ui_line("Potential profit  %19s  Margin           %18.1f%%",
            money(b, f.potential_gross_profit_minor_units), margin);
    ui_line("Products          %19d  Units sold       %19d",
            f.total_products, s.total_units);
}

static void profit_calculator(App *app)
{
    load_products(app);
    form_screen(app, 3, "Product profit", "Revenue, cost and profit for N units.", 1);

    Product *p = ask_product("Product ID: ");
    if (p == NULL) return;

    int units = 0;
    if (!ask_int("Units to sell: ", 1, 10000000, &units)) return;

    ProductFinancials r;
    if (finance_calculate_product(p->cost_price_minor_units,
            p->selling_price_minor_units, units, &r) != MM_SUCCESS) {
        notice(0, "Could not calculate.");
        return;
    }

    notice(1, "Revenue %s · cost %s · profit %s · margin %.1f%%",
           money(&app->business, r.revenue_minor_units),
           money(&app->business, r.cost_minor_units),
           money(&app->business, r.gross_profit_minor_units),
           r.profit_margin_percent);
}

static void margin_calculator(App *app)
{
    form_screen(app, 3, "Profit margin", "Margin = profit ÷ revenue × 100", 0);

    int64_t revenue = 0;
    double profit = 0;

    if (!ask_money("Revenue: ", &app->business, &revenue) || revenue == 0) return;
    if (!ask_double("Profit (can be negative): ", -1e12, 1e12, &profit)) return;

    int64_t profit_minor = (int64_t)llround(profit *
        pow(10.0, app->business.minor_unit_digits));

    notice(1, "Profit margin: %.2f%%",
           finance_calc_margin(revenue, profit_minor));
}

static void break_even_calculator(App *app)
{
    form_screen(app, 3, "Break-even",
                "How many units must you sell to cover fixed costs?", 0);

    int64_t price = 0, cost = 0, fixed = 0;
    int units = 0;

    if (!ask_money("Selling price per unit: ", &app->business, &price)) return;
    if (!ask_money("Cost per unit: ", &app->business, &cost)) return;
    if (!ask_money("Fixed costs (rent, wages…): ", &app->business, &fixed)) return;

    if (finance_break_even_units(price, cost, fixed, &units) != MM_SUCCESS) {
        notice(0, "Price must be higher than cost.");
        return;
    }

    notice(1, "You need to sell %d units to break even.", units);
}

/* =========================================================
   TAB 4: SIMULATION
   ========================================================= */

static void draw_simulation(App *app)
{
    (void)app;
    ui_line(TEAL BOLD "Pricing simulator" RESET MUTED "  · preview only, changes nothing" RESET);
    ui_line("  Tries the current price, ±10%% and ±20%% (and your own price),");
    ui_line("  estimates demand with price elasticity and finds the best profit.");
    ui_blank();
    ui_line(AMBER BOLD "Inflation" RESET MUTED "  · changes real data, recorded in History" RESET);
    ui_line("  Raises every cost price by a percentage (and optionally prices).");
    ui_blank();
    ui_line(RED BOLD "Supply disruption" RESET MUTED "  · changes real data, recorded in History" RESET);
    ui_line("  Destroys a percentage of stock for one product or all products.");
}

static void pricing_simulator(App *app)
{
    load_products(app);
    form_screen(app, 4, "Pricing simulator",
                "Elasticity 1.5: a 10% price rise loses about 15% of buyers.", 1);

    Product *p = ask_product("Product ID: ");
    if (p == NULL) return;

    double elasticity = SIM_DEFAULT_ELASTICITY;
    int base_demand = 0;
    int64_t custom = 0;

    if (!ask_double("Elasticity [1.5]: ", 0, 10, &elasticity)) {
        elasticity = SIM_DEFAULT_ELASTICITY;
    }
    if (!ask_int("Base demand in units [auto]: ", 1, 1000000, &base_demand)) {
        base_demand = 0;
    }
    if (!ask_money("Your own price to test [none]: ", &app->business, &custom)) {
        custom = 0;
    }

    PricingSimulation sim;
    MMStatus status = simulation_pricing(app->db, app->user.id,
        app->business.id, p->id, base_demand, elasticity, custom, &sim);

    if (status != MM_SUCCESS) {
        notice(0, "Simulation failed: %s", status_text(status));
        return;
    }

    const Business *b = &app->business;
    clear_screen();
    ui_tabs(4);
    ui_box_top("Pricing simulation", sim.product.name);
    ui_line("Base demand " WHITE BOLD "%d" RESET " units (%s) · elasticity %.2f · stock %d",
            sim.base_demand, sim.demand_source, sim.elasticity,
            sim.product.stock_quantity);
    ui_rule();
    ui_line(MUTED "  %-13s %12s %6s %5s %5s %13s %14s" RESET, "STRATEGY",
            "PRICE", "DEMAND", "SOLD", "LEFT", "REVENUE", "PROFIT");

    for (size_t i = 0; i < sim.count; i++) {
        const StrategyResult *r = &sim.results[i];
        int best = i == sim.best_index;
        ui_line("%s%s %-13s %12s %6d %5d %5d %13s %14s" RESET,
                best ? TEAL BOLD : "", best ? "★" : " ", r->label,
                money(b, r->price_minor_units), r->demand, r->units_sold,
                r->surplus, money(b, r->revenue_minor_units),
                money(b, r->profit_minor_units));
    }

    const StrategyResult *best = &sim.results[sim.best_index];
    ui_rule();
    ui_line("Best: " TEAL BOLD "%s at %s" RESET " → profit %s, margin %.1f%%",
            best->label, money(b, best->price_minor_units),
            money(b, best->profit_minor_units), best->margin_percent);
    ui_line(MUTED "Nothing was changed. Update the price in Inventory if you like it." RESET);
    ui_box_bottom("any key|Back");
    read_key();
}

static void inflation_event(App *app)
{
    form_screen(app, 4, "Inflation",
                "Every product's cost price rises by this percentage.", 0);

    double rate = 0;
    if (!ask_double("Inflation rate %: ", 0.01, 100, &rate)) return;

    int pass = ask_yes_no("Raise selling prices too? (y/N): ");
    int changed = 0;

    MMStatus status = finance_apply_inflation(app->db, app->user.id,
        app->business.id, rate, pass, &changed);

    if (status == MM_SUCCESS) {
        notice(1, "Inflation of %.2f%% applied to %d products.", rate, changed);
    } else {
        notice(0, "Could not apply: %s", status_text(status));
    }
}

static void supply_event(App *app)
{
    load_products(app);
    form_screen(app, 4, "Supply disruption",
                "Type 0 as the product ID to hit all products.", 1);

    int id = -1;
    if (!ask_int("Product ID (0 = all): ", 0, INT_MAX, &id)) return;
    if (id != 0 && find_product(id) == NULL) {
        notice(0, "No product with ID %d.", id);
        return;
    }

    double percent = 0;
    if (!ask_double("Stock lost %: ", 0.01, 100, &percent)) return;

    int lost = 0;
    MMStatus status = finance_apply_supply_disruption(app->db, app->user.id,
        app->business.id, id, percent, &lost);

    if (status == MM_SUCCESS) {
        notice(1, "Supply disruption: %d units lost.", lost);
    } else {
        notice(0, "Could not apply: %s", status_text(status));
    }
}

/* =========================================================
   TAB 5: HISTORY
   ========================================================= */

static MarketEvent g_events[MAX_EVENTS];

static void draw_history(App *app)
{
    size_t count = 0;
    finance_get_event_history(app->db, app->user.id, app->business.id,
                              g_events, MAX_EVENTS, &count);

    ui_line(MUTED "%-5s %-19s %-20s %8s %9s %10s" RESET, "ID", "DATE", "EVENT",
            "RATE", "PRODUCTS", "UNITS LOST");

    if (count == 0) {
        ui_line(MUTED "No market events yet. Try the Simulation tab." RESET);
    }

    for (size_t i = 0; i < count && i < 8; i++) {
        const MarketEvent *e = &g_events[i];
        int inflation = strcmp(e->event_type, "INFLATION") == 0;
        ui_line("%-5d %-19.19s %s%-20s" RESET " %7.2f%% %9d %10d", e->id,
                e->created_at, inflation ? AMBER : RED,
                inflation ? "Inflation" : "Supply disruption", e->rate_percent,
                e->products_affected, e->units_lost);
    }

    if (count > 8) ui_line(MUTED "… %zu older events" RESET, count - 8);
}

static void event_details(App *app)
{
    int id = 0;
    printf("\n");
    if (!ask_int("Event ID: ", 1, INT_MAX, &id)) return;

    static MarketEventItem items[MAX_PRODUCTS];
    size_t count = 0;

    if (finance_get_event_items(app->db, app->user.id, app->business.id, id,
                                items, MAX_PRODUCTS, &count) != MM_SUCCESS ||
        count == 0) {
        notice(0, "Event %d not found.", id);
        return;
    }

    const Business *b = &app->business;
    clear_screen();
    ui_tabs(5);
    char title[32];
    snprintf(title, sizeof(title), "Event #%d", id);
    ui_box_top(title, "before → after");
    ui_line(MUTED "%-22s %-23s %-23s %s" RESET, "PRODUCT", "COST", "PRICE",
            "STOCK");

    for (size_t i = 0; i < count && i < 20; i++) {
        const MarketEventItem *it = &items[i];
        char cost[64], price[64], stock[24];
        snprintf(cost, sizeof(cost), "%s→%s", money(b, it->old_cost_minor_units),
                 money(b, it->new_cost_minor_units));
        snprintf(price, sizeof(price), "%s→%s",
                 money(b, it->old_selling_minor_units),
                 money(b, it->new_selling_minor_units));
        snprintf(stock, sizeof(stock), "%d→%d", it->old_stock, it->new_stock);
        ui_line("%s %s %s %s", fit(it->product_name, 22), fit(cost, 23),
                fit(price, 23), stock);
    }

    ui_box_bottom("any key|Back");
    read_key();
}

/* =========================================================
   MAIN SCREEN: TABS + ACTIONS
   ========================================================= */

typedef struct {
    const char *label;
    const char *hint;
} Action;

static const Action OVERVIEW_ACTIONS[] = {
    { "Refresh", "Reload the numbers" },
    { "Switch business", "Work on another shop" },
    { "Export sales CSV", "Save every sale to the exports folder" },
    { "Log out", "Back to the sign-in screen" }
};
static const Action SALES_ACTIONS[] = {
    { "New sale", "Cart, discount, payment, receipt" },
    { "Open / refund a sale", "See items, refund and restock" },
    { "Latest sales", "Bigger list of recent sales" },
    { "Export sales CSV", "One row per product sold" },
    { "Export products CSV", "Stock, units sold, revenue, profit" }
};
static const Action INVENTORY_ACTIONS[] = {
    { "View all products", "Full product list" },
    { "Add product", "Name, cost, price, starting stock" },
    { "Update prices", "Change cost or selling price" },
    { "Restock", "Add units from a supplier" },
    { "Remove stock", "Damaged, expired or lost" },
    { "Delete product", "Remove it from the catalogue" },
    { "Stock movements", "Every change in stock" }
};
static const Action FINANCE_ACTIONS[] = {
    { "Product profit", "Profit for N units of a product" },
    { "Profit margin", "Margin from revenue and profit" },
    { "Break-even", "Units needed to cover fixed costs" }
};
static const Action SIMULATION_ACTIONS[] = {
    { "Pricing simulator", "Best price by elasticity (preview)" },
    { "Inflation", "Raise costs by a percentage" },
    { "Supply disruption", "Lose part of the stock" }
};
static const Action HISTORY_ACTIONS[] = {
    { "Event details", "Before and after for each product" },
    { "Stock movements", "Every change in stock" }
};

static const Action *tab_actions(int tab, int *count)
{
    switch (tab) {
        case 0: *count = 4; return OVERVIEW_ACTIONS;
        case 1: *count = 5; return SALES_ACTIONS;
        case 2: *count = 7; return INVENTORY_ACTIONS;
        case 3: *count = 3; return FINANCE_ACTIONS;
        case 4: *count = 3; return SIMULATION_ACTIONS;
        default: *count = 2; return HISTORY_ACTIONS;
    }
}

static const char *TAB_TITLES[] = {
    "Overview", "Sales", "Inventory", "Finance", "Simulation", "History"
};

/* Returns 0 normally, 1 to switch business, 2 to log out. */
static int run_action(App *app, int tab, int action)
{
    switch (tab) {
        case 0:
            if (action == 1) return 1;
            if (action == 2) export_csv(app, 0);
            if (action == 3) return 2;
            break;
        case 1:
            if (action == 0) new_sale(app);
            if (action == 1) open_sale(app);
            if (action == 2) all_sales(app);
            if (action == 3) export_csv(app, 0);
            if (action == 4) export_csv(app, 1);
            break;
        case 2:
            if (action == 0) view_products(app);
            if (action == 1) add_product(app);
            if (action == 2) update_prices(app);
            if (action == 3) restock(app);
            if (action == 4) remove_stock(app);
            if (action == 5) delete_product(app);
            if (action == 6) stock_movements(app, 2);
            break;
        case 3:
            if (action == 0) profit_calculator(app);
            if (action == 1) margin_calculator(app);
            if (action == 2) break_even_calculator(app);
            break;
        case 4:
            if (action == 0) pricing_simulator(app);
            if (action == 1) inflation_event(app);
            if (action == 2) supply_event(app);
            break;
        default:
            if (action == 0) event_details(app);
            if (action == 1) stock_movements(app, 5);
            break;
    }

    return 0;
}

/* Returns 1 to switch business, 2 to log out. */
static int workspace(App *app)
{
    int tab = 0;
    int cursor[TAB_COUNT] = { 0 };

    while (1) {
        refresh_business(app);
        set_title(app);

        clear_screen();
        ui_tabs(tab);
        ui_box_top(TAB_TITLES[tab], NULL);

        switch (tab) {
            case 0: draw_overview(app); break;
            case 1: draw_sales(app); break;
            case 2: draw_inventory(app); break;
            case 3: draw_finance(app); break;
            case 4: draw_simulation(app); break;
            default: draw_history(app); break;
        }

        int count = 0;
        const Action *actions = tab_actions(tab, &count);

        ui_rule();
        for (int i = 0; i < count; i++) {
            if (i == cursor[tab]) {
                ui_line(SELECT_BG CREAM BOLD " ▶ %d %-24s" RESET SELECT_BG MUTED
                        " %-44.44s" RESET, i + 1, actions[i].label,
                        actions[i].hint);
            } else {
                ui_line("   " MUTED "%d" RESET " %-24s " MUTED "%-44.44s" RESET,
                        i + 1, actions[i].label, actions[i].hint);
            }
        }
        ui_box_bottom("←→|Tab;↑↓|Move;Enter|Open;Q|Log out");

        int key = read_nav_key();

        if (key == KEY_LEFT) tab = (tab + TAB_COUNT - 1) % TAB_COUNT;
        else if (key == KEY_RIGHT || key == KEY_TAB) tab = (tab + 1) % TAB_COUNT;
        else if (key == KEY_UP) cursor[tab] = (cursor[tab] + count - 1) % count;
        else if (key == KEY_DOWN) cursor[tab] = (cursor[tab] + 1) % count;
        else if (key == 'q' || key == 'Q' || key == KEY_ESCAPE) return 2;
        else if (key == KEY_ENTER || (key >= '1' && key < '1' + count)) {
            if (key != KEY_ENTER) cursor[tab] = key - '1';
            int result = run_action(app, tab, cursor[tab]);
            if (result != 0) return result;
        }
    }
}

/* =========================================================
   ENTRY POINT
   ========================================================= */

int main(void)
{
    App app;
    memset(&app, 0, sizeof(app));

    terminal_init();

    if (database_open(&app.db, DATABASE_PATH) != MM_SUCCESS ||
        database_initialize(app.db, SCHEMA_PATH) != MM_SUCCESS) {
        fprintf(stderr, "Could not open the MarketMind database.\n"
                        "Run this program from the project folder.\n");
        database_close(&app.db);
        return EXIT_FAILURE;
    }

    while (login_screen(&app)) {
        while (choose_business(&app)) {
            int result = workspace(&app);
            if (result == 2) break; /* log out */
        }
        memset(&app.user, 0, sizeof(app.user));
    }

    clear_screen();
    printf(TEAL "MarketMind" RESET " session ended. See you next time.\n");
    database_close(&app.db);
    return EXIT_SUCCESS;
}
