CC ?= cc
CFLAGS ?= -O2 -g
CFLAGS += -std=c11 -Wall -Wextra

GTK_CFLAGS := $(shell pkg-config --cflags gtk+-3.0)
GTK_LIBS := $(shell pkg-config --libs gtk+-3.0) -lm
GLIB_CFLAGS := $(shell pkg-config --cflags glib-2.0)
GLIB_LIBS := $(shell pkg-config --libs glib-2.0)

CORE := src/chess.c src/tree.c
HEADERS := src/chess.h src/tree.h

.PHONY: all run test test-gui check clean

all: build/chess-study

build/chess-study: src/app.c $(CORE) $(HEADERS)
	@mkdir -p build
	$(CC) $(CFLAGS) $(GTK_CFLAGS) -o $@ src/app.c $(CORE) $(GTK_LIBS)

build/test-core: tests/test_core.c $(CORE) $(HEADERS)
	@mkdir -p build
	$(CC) $(CFLAGS) $(GLIB_CFLAGS) -o $@ tests/test_core.c $(CORE) $(GLIB_LIBS)

run: build/chess-study
	./build/chess-study

test: build/test-core
	./build/test-core

test-gui: build/chess-study
	tests/first_run_test.sh
	tests/gui_test.sh
	tests/swap_test.sh
	tests/subline_test.sh bc5
	tests/subline_test.sh nf6
	tests/entry_order_test.sh

check: test test-gui

clean:
	rm -rf build
