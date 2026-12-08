# Convenience Makefile (no CMake required).
CC      ?= cc
CFLAGS  ?= -std=c99 -O2 -Wall -Wextra -Wpedantic -Wshadow -Wconversion
CPPFLAGS += -Iinclude -Isrc
LDFLAGS ?=

SRC := src/eds_util.c src/eds_parse.c src/eds_free.c src/eds_query.c src/eds_dump.c
OBJ := $(SRC:.c=.o)

.PHONY: all clean test

all: libeds.a eds_dump

libeds.a: $(OBJ)
	$(AR) rcs $@ $^

%.o: %.c
	$(CC) $(CFLAGS) $(CPPFLAGS) -c $< -o $@

eds_dump: examples/eds_dump.c libeds.a
	$(CC) $(CFLAGS) $(CPPFLAGS) $< libeds.a -o $@ $(LDFLAGS)

test_eds: tests/test_eds.c libeds.a
	$(CC) $(CFLAGS) $(CPPFLAGS) $< libeds.a -o $@ $(LDFLAGS)

test: test_eds
	./test_eds

clean:
	rm -f $(OBJ) libeds.a eds_dump test_eds
