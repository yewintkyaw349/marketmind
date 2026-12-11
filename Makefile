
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

COMMON_SOURCES = \
    src/database.c \
    src/auth.c \
    src/business.c \
    src/inventory.c \
    src/finance.c

TERMINAL_SOURCES = \
    src/main.c \
    $(COMMON_SOURCES)

SERVER_SOURCES = \
    src/server.c \
    src/api.c \
    $(COMMON_SOURCES)

all: $(TARGET) $(SERVER_TARGET)

$(TARGET): $(TERMINAL_SOURCES)
	$(CC) $(CFLAGS) $(TERMINAL_SOURCES) -o $(TARGET) $(LDLIBS)

$(SERVER_TARGET): $(SERVER_SOURCES)
	$(CC) $(CFLAGS) $(SERVER_SOURCES) -o $(SERVER_TARGET) $(LDLIBS)

run: $(TARGET)
	./$(TARGET)

server: $(SERVER_TARGET)
	./$(SERVER_TARGET)

clean:
	rm -f $(TARGET) $(SERVER_TARGET) *.o src/*.o

.PHONY: all run server clean
