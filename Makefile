CC = gcc

CFLAGS = -std=c11 -Wall -Wextra -Wpedantic -Iinclude
CFLAGS += $(shell pkg-config --cflags sqlite3)

LDLIBS = $(shell pkg-config --libs sqlite3)

TARGET = marketmind.exe

SOURCES = src/main.c src/database.c

all: $(TARGET)

$(TARGET): $(SOURCES)
	$(CC) $(CFLAGS) $(SOURCES) -o $(TARGET) $(LDLIBS)

run: $(TARGET)
	./$(TARGET)

clean:
	rm -f $(TARGET) *.o src/*.o

.PHONY: all run clean