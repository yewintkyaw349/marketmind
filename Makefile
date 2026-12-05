CC      = gcc
CFLAGS  = -Wall -Wextra -std=c99 -Iinclude
SRC     = $(wildcard src/*.c)
OBJ     = $(SRC:src/%.c=build/%.o)
TARGET  = marketmind
LDLIBS  = -lm

all: $(TARGET)

$(TARGET): $(OBJ)
	$(CC) $(CFLAGS) -o $@ $^ $(LDLIBS)

build/%.o: src/%.c | build
	$(CC) $(CFLAGS) -c $< -o $@

build:
	mkdir -p build

run: $(TARGET)
	./$(TARGET)

test: $(TARGET)
	./$(TARGET) < tests/sample_input.txt

clean:
	rm -rf build $(TARGET)

.PHONY: all run test clean
