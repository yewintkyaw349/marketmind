
CC = gcc

CFLAGS = -std=c11 -Wall -Wextra -Wpedantic -Iinclude
CFLAGS += $(shell pkg-config --cflags sqlite3 libsodium)

LDLIBS = $(shell pkg-config --libs sqlite3 libsodium)
LDLIBS += -lm

ifeq ($(OS),Windows_NT)
    LDLIBS += -lws2_32
endif

TARGET = marketmind.exe
SERVER_TARGET = marketmind_server.exe
TUI_TARGET = marketmind_tui.exe

COMMON_SOURCES = \
    src/database.c \
    src/auth.c \
    src/business.c \
    src/inventory.c \
    src/finance.c \
    src/sales.c \
    src/simulation.c

TERMINAL_SOURCES = \
    src/main.c \
    $(COMMON_SOURCES)

SERVER_SOURCES = \
    src/server.c \
    src/api.c \
    $(COMMON_SOURCES)

TUI_SOURCES = \
    terminal/tui_main.c \
    $(COMMON_SOURCES)

all: $(TARGET) $(SERVER_TARGET)  $(TUI_TARGET)

$(TARGET): $(TERMINAL_SOURCES)
	$(CC) $(CFLAGS) $(TERMINAL_SOURCES) -o $(TARGET) $(LDLIBS)

$(SERVER_TARGET): $(SERVER_SOURCES)
	$(CC) $(CFLAGS) $(SERVER_SOURCES) -o $(SERVER_TARGET) $(LDLIBS)

$(TUI_TARGET): $(TUI_SOURCES)
	$(CC) $(CFLAGS) $(TUI_SOURCES) -o $(TUI_TARGET) $(LDLIBS)

run-tui: $(TUI_TARGET)
	./$(TUI_TARGET)

finance: tests/finance_event_history_test.c \
	src/database.c src/auth.c src/business.c \
	src/inventory.c src/finance.c
	$(CC) $(CFLAGS) $(INCLUDES) $^ -o $@ $(LDFLAGS) -lsqlite3 -lsodium -lm

# Automatic checks for sales, refunds, CSV export and pricing simulation.
# Uses an in-memory database, so your real data is never touched.
test: tests/sales_test.c $(COMMON_SOURCES)
	$(CC) $(CFLAGS) tests/sales_test.c $(COMMON_SOURCES) -o sales_test.exe $(LDLIBS)
	./sales_test.exe

run: $(TARGET)
	./$(TARGET)

server: $(SERVER_TARGET)
	./$(SERVER_TARGET)

clean:
	rm -f $(TARGET) $(SERVER_TARGET) $(TUI_TARGET) sales_test.exe *.o src/*.o

.PHONY: all run server run-tui clean
