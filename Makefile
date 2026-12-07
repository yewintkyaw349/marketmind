CC = gcc

CFLAGS = -std=c11 -Wall -Wextra -Wpedantic -Iinclude


LDLIBS = $(shell pkg-config --libs sqlite3 libsodium)
CFLAGS += $(shell pkg-config --cflags sqlite3 libsodium)

TARGET = marketmind.exe

SOURCES = src/main.c src/database.c src/auth.c

all: $(TARGET)

$(TARGET): $(SOURCES)
	$(CC) $(CFLAGS) $(SOURCES) -o $(TARGET) $(LDLIBS)

run: $(TARGET)
	./$(TARGET)

clean:
	rm -f $(TARGET) sodium_test.exe *.o src/*.o

.PHONY: all run clean