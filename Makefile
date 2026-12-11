CC     = gcc
CFLAGS = -Wall -Wextra -O2 -pthread
TARGET = snake

all: $(TARGET)

$(TARGET): main.c
	$(CC) $(CFLAGS) main.c -o $(TARGET)

run: all
	./$(TARGET)

clean:
	rm -f $(TARGET) highscore.txt

.PHONY: all run clean
