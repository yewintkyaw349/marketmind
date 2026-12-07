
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
INVENTORY_SRC = src/inventory.c
SERVER_SRC = src/server.c
MAIN_SRC = src/main.c
TEST_SRC = tests/test_inventory.c

# Executables
SERVER = server$(EXE)
TERMINAL = marketmind$(EXE)
TEST = test_inventory$(EXE)

.PHONY: all server terminal run test clean

# Default: build both applications
all: server terminal

# Build the web server
server: $(SERVER)

$(SERVER): $(SERVER_SRC) $(INVENTORY_SRC) include/inventory.h
	$(CC) $(CFLAGS) $(SERVER_SRC) $(INVENTORY_SRC) -o $@ $(LIBS)

# Build the terminal application
terminal: $(TERMINAL)

$(TERMINAL): $(MAIN_SRC) $(INVENTORY_SRC) include/inventory.h
	$(CC) $(CFLAGS) $(MAIN_SRC) $(INVENTORY_SRC) -o $@ -lm

# Run the web server
run: server
	./$(SERVER)

# Build and run automated tests
test: $(TEST)
	./$(TEST)

$(TEST): $(TEST_SRC) $(INVENTORY_SRC) include/inventory.h
	$(CC) $(CFLAGS) $(TEST_SRC) $(INVENTORY_SRC) -o $@ -lm

# Create build directory if needed
$(BUILD):
	$(MKDIR) $(BUILD)

# Remove generated files
clean:
	$(RM) $(BUILD) $(SERVER) $(TERMINAL) $(TEST) \
		server.exe marketmind.exe test_inventory.exe inventory.html
