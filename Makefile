
CC = gcc
CFLAGS = -std=c99 -Wall -Wextra -pedantic -Iinclude

# Detect Windows
ifeq ($(OS),Windows_NT)
    EXE = .exe
    LIBS = -lws2_32 -lm
    RM = rm -rf
    MKDIR = mkdir -p
else
    EXE =
    LIBS = -lm
    RM = rm -rf
    MKDIR = mkdir -p
endif

BUILD = build

# Source files
# The terminal program uses every module in src/ except the web server.
# The web server needs inventory (products), reports (CSV load/save)
# and business (shared input helpers).
TERMINAL_SRC = $(filter-out src/server.c,$(wildcard src/*.c))
SERVER_SRC   = src/server.c src/inventory.c src/reports.c src/business.c \
               src/currency.c
TEST_SRC     = tests/test_finance.c src/finance.c
CURRENCY_TEST_SRC = tests/test_currency.c src/currency.c src/reports.c \
                    src/business.c
HEADERS      = $(wildcard include/*.h)

# Executables
SERVER = server$(EXE)
TERMINAL = marketmind$(EXE)
TEST = test_finance$(EXE)
CURRENCY_TEST = test_currency$(EXE)

.PHONY: all run test clean

# Default: build both applications
all: $(SERVER) $(TERMINAL)

# Short names: "make server", "make terminal" (on Linux/macOS the
# file names already are "server" and "marketmind")
terminal: $(TERMINAL)
.PHONY: terminal
ifneq ($(EXE),)
server: $(SERVER)
.PHONY: server
endif

# Web server (inventory website)
$(SERVER): $(SERVER_SRC) $(HEADERS)
	$(CC) $(CFLAGS) $(SERVER_SRC) -o $@ $(LIBS)

# Terminal application (needs the server too, for menu option 2)
$(TERMINAL): $(TERMINAL_SRC) $(HEADERS)
	$(CC) $(CFLAGS) $(TERMINAL_SRC) -o $@ -lm

# Run the terminal program from the project folder (it starts the server)
run: all
	./$(TERMINAL)

# Build and run automated tests:
#  1. finance unit tests
#  2. currency unit tests (offline: no internet needed)
#  3. a full run of the terminal program with tests/sample_input.txt,
#     using a fresh data folder (build/test) so your real data is not touched
test: $(TEST) $(CURRENCY_TEST) $(TERMINAL)
	./$(TEST)
	$(RM) $(BUILD)/test
	$(MKDIR) $(BUILD)/test/data
	MARKETMIND_HOME=$(BUILD)/test ./$(CURRENCY_TEST)
	MARKETMIND_HOME=$(BUILD)/test ./$(TERMINAL) < tests/sample_input.txt > $(BUILD)/test/output.txt
	@echo "Sample run OK. Output: $(BUILD)/test/output.txt, saved data: $(BUILD)/test/data/business.csv"

$(TEST): $(TEST_SRC) $(HEADERS)
	$(CC) $(CFLAGS) $(TEST_SRC) -o $@ -lm

$(CURRENCY_TEST): $(CURRENCY_TEST_SRC) $(HEADERS)
	$(CC) $(CFLAGS) $(CURRENCY_TEST_SRC) -o $@ -lm

# Create build directory if needed
$(BUILD):
	$(MKDIR) $(BUILD)

# Remove generated files
# marketmind.exe and server.exe are kept in git so the program runs
# without compiling, so "make clean" does not delete them.
clean:
	$(RM) $(BUILD) server marketmind test_finance test_finance.exe \
		test_currency test_currency.exe
