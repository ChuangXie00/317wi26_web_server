CC := gcc
CFLAGS := -Wall -Wextra -Werror -std=c11 -pthread
LDFLAGS := -pthread

TARGET := server
SRC_DIR := src

SRCS := \
	$(SRC_DIR)/main.c \
	$(SRC_DIR)/config.c \
	$(SRC_DIR)/server.c \
	$(SRC_DIR)/conn_worker.c \
	$(SRC_DIR)/http_parse.c \
	$(SRC_DIR)/http_response.c \
	$(SRC_DIR)/mime.c \
	$(SRC_DIR)/fs.c \
	$(SRC_DIR)/log.c \
	$(SRC_DIR)/util.c

OBJS := $(SRCS:.c=.o)

.PHONY: all clean

all: $(TARGET)

$(TARGET): $(OBJS)
	$(CC) $(OBJS) $(LDFLAGS) -o $@

$(SRC_DIR)/%.o: $(SRC_DIR)/%.c
	$(CC) $(CFLAGS) -c $< -o $@

clean:
	rm -f $(OBJS) $(TARGET)
