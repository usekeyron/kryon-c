CC     ?= cc
CFLAGS ?= -std=c11 -Wall -Wextra -Wpedantic -g
SAN    ?= -fsanitize=address,undefined -fno-omit-frame-pointer

LIB_SRC := src/lexer.c src/ast.c src/parser.c src/eval.c src/str.c  src/repl.c src/new.c
HEADERS := $(wildcard src/*.h)
TESTS   := lexer parser eval

.PHONY: all test test-san test-kry test-check test-repl test-new compare clean

all: build/kryon

build/kryon: $(LIB_SRC) src/main.c $(HEADERS)
	@mkdir -p build
	$(CC) $(CFLAGS) -Isrc $(LIB_SRC) src/main.c -o $@

build/test_%: tests/test_%.c $(LIB_SRC) $(HEADERS)
	@mkdir -p build
	$(CC) $(CFLAGS) -Isrc $(LIB_SRC) $< -o $@

build/san_test_%: tests/test_%.c $(LIB_SRC) $(HEADERS)
	@mkdir -p build
	$(CC) $(CFLAGS) $(SAN) -Isrc $(LIB_SRC) $< -o $@

# Plain build: works on every machine.
test: $(TESTS:%=build/test_%)
	@for t in $(TESTS); do ./build/test_$$t || exit 1; done

# With AddressSanitizer + UndefinedBehaviorSanitizer (used in CI).
test-san: $(TESTS:%=build/san_test_%)
	@for t in $(TESTS); do ./build/san_test_$$t || exit 1; done

# Runs the .kry programs in tests/kry and compares their output.
test-kry: build/kryon
	sh tests/run_kry.sh

# Tests the exit codes and messages of `kryon check`.
test-check: build/kryon
	sh tests/run_check.sh

# Pipes input into `kryon repl` and compares what it prints.
test-repl: build/kryon
	sh tests/run_repl.sh

# Creates projects with `kryon new` in a temporary folder.
test-new: build/kryon
	sh tests/run_new.sh

# Compares the Python prototype with the C version: make compare PY="..."
compare: build/kryon
	sh tests/compare.sh

clean:
	rm -rf build
