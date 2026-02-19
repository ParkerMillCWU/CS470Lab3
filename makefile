#define the C compiler
CC=gcc

#Define any compile time flags
CFLAGS=-Wall

#define the target executable name
TARGET=myshell


#'all' is the default target
all: $(TARGET)

$(TARGET): $(TARGET).c
	$(CC) $(CFLAGS) -o $(TARGET) $(TARGET).c