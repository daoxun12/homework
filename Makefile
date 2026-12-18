CC = gcc
CFLAGS = -O2 -std=c99 -Wall -Wextra
TARGET = racing.exe

all: $(TARGET)

$(TARGET): main.c
	$(CC) $(CFLAGS) -o $@ $<

run: $(TARGET)
	./$(TARGET)

clean:
	rm -f $(TARGET)

.PHONY: all run clean
