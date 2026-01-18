CC = gcc
CFLAGS = `pkg-config --cflags gtk4` -Wall -Wextra
LIBS = `pkg-config --libs gtk4`
TARGET = minesweeper/main
SRC = minesweeper/main.c

all: $(TARGET)

$(TARGET): $(SRC) $(HEADERS)
	$(CC) -g $(CFLAGS) -o $(TARGET) $(SRC) $(LIBS)

run: $(TARGET)
	./$(TARGET)

clean:
	rm -f $(TARGET)

.PHONY: all run clean
