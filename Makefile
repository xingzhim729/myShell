UNAME := $(shell uname)
ifeq ($(UNAME),Darwin)
    RL = $(shell brew --prefix readline)
    CFLAGS  += -Wall -Wextra -I$(RL)/include
    LDFLAGS += -L$(RL)/lib
endif
LDFLAGS += -lreadline

myshell: main.c
	clang $(CFLAGS) main.c -o msh $(LDFLAGS)
