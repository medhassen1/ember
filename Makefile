.DEFAULT_GOAL := all

CC      ?= gcc
WARN    := -Wall -Wextra -Wpedantic -Wshadow -Wformat=2
CFLAGS  ?= -O2
override CFLAGS += -std=c11 -D_POSIX_C_SOURCE=200809L -D_DEFAULT_SOURCE $(WARN) -Isrc
SRC     := $(filter-out src/main.c,$(wildcard src/*.c))
OBJ     := $(SRC:src/%.c=build/%.o)
UNIT    := $(wildcard tests/unit_*.c)

.PHONY: all debug test unit e2e conformance fuzz clean FORCE

# Rebuild everything when the compiler or flags change (e.g. after `make debug`).
FLAGS_FILE := build/.cflags
$(FLAGS_FILE): FORCE
	@mkdir -p build
	@echo '$(CC) $(CFLAGS)' | cmp -s - $@ || echo '$(CC) $(CFLAGS)' > $@

FORCE:

all: ember

build/%.o: src/%.c $(wildcard src/*.h) $(FLAGS_FILE)
	@mkdir -p build
	$(CC) $(CFLAGS) -c $< -o $@

ember: $(OBJ) build/main.o
	$(CC) $(CFLAGS) $^ -o $@

build/main.o: src/main.c $(wildcard src/*.h) $(FLAGS_FILE)
	@mkdir -p build
	$(CC) $(CFLAGS) -c $< -o $@

debug: SAN := -O0 -g -fsanitize=address,undefined -fno-omit-frame-pointer
debug:
	$(MAKE) clean
	$(MAKE) CFLAGS="$(SAN)" ember

tests/unit_runner: $(OBJ) $(wildcard tests/*.c tests/*.h) $(FLAGS_FILE)
	$(CC) $(CFLAGS) -Itests $(OBJ) tests/test_main.c $(UNIT) -o $@

unit: tests/unit_runner
	./tests/unit_runner

e2e: ember
	./tests/e2e.sh ./ember
	python3 tests/pty_e2e.py ./ember
	cd tests && python3 pty_jobs.py ../ember
	cd tests && python3 pty_complete.py ../ember

fuzz: ember
	python3 tests/fuzz_shell.py ./ember 600

conformance: ember
	./tests/conformance.sh ./ember

test: unit e2e conformance

clean:
	rm -rf build ember tests/unit_runner
