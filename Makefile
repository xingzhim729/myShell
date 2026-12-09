CC        := clang
CFLAGS    += -Wall -Wextra
LDFLAGS   += -lreadline

UNAME := $(shell uname)
ifeq ($(UNAME),Darwin)
    RL      := $(shell brew --prefix readline)
    CFLAGS  += -I$(RL)/include
    LDFLAGS += -L$(RL)/lib
endif

BUILD_DIR := build
TARGET    := $(BUILD_DIR)/msh
SRCS      := main.c prompt.c parser.c builtin.c exec.c
OBJS      := $(patsubst %.c,$(BUILD_DIR)/%.o,$(SRCS))

.PHONY: all clean

all: $(TARGET)

$(TARGET): $(OBJS) | $(BUILD_DIR)
	$(CC) $(OBJS) -o $(TARGET) $(LDFLAGS)

$(BUILD_DIR)/%.o: %.c shell.h | $(BUILD_DIR)
	$(CC) $(CFLAGS) -c $< -o $@

$(BUILD_DIR):
	mkdir -p $(BUILD_DIR)

clean:
	rm -rf $(BUILD_DIR)
