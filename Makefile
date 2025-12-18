CC = gcc
CFLAGS = -Wall -Wextra -g -std=c99
TARGET = shell
SOURCE = shell.c

# Default target
all: $(TARGET)

# Build the shell
$(TARGET): $(SOURCE)
	$(CC) $(CFLAGS) -o $(TARGET) $(SOURCE)

# Clean build artifacts
clean:
	rm -f $(TARGET)

# Run with Valgrind for memory leak detection
valgrind: $(TARGET)
	valgrind --leak-check=full --show-leak-kinds=all --track-origins=yes ./$(TARGET)

# Debug with GDB
debug: $(TARGET)
	gdb ./$(TARGET)

.PHONY: all clean valgrind debug

