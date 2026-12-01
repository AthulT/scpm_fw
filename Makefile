
CC := clang

CPPFLAGS := -DHOST_SIM -Iinclude

CFLAGS := -std=c11 -Wall -Wextra -Wpedantic \
          -Wconversion -Wshadow -Werror -g -O0

TARGET := scpm

DRIVER_SOURCES := $(wildcard src/*.c)
HEADERS := $(wildcard include/*.h)

TEST_SOURCES := $(wildcard tests/test_*.c)
TEST_TARGETS := $(patsubst tests/%.c,build/%,$(TEST_SOURCES))
SAN_TARGETS := $(addsuffix _san,$(TEST_TARGETS))
COV_TARGETS := $(addsuffix _cov,$(TEST_TARGETS))

.PHONY: all run test sanitize coverage clean

all: $(TARGET)

$(TARGET): main.c $(DRIVER_SOURCES) $(HEADERS)
	$(CC) $(CPPFLAGS) $(CFLAGS) main.c $(DRIVER_SOURCES) -o $@

build:
	mkdir -p build

build/%: tests/%.c $(DRIVER_SOURCES) $(HEADERS) | build
	$(CC) $(CPPFLAGS) $(CFLAGS) $< $(DRIVER_SOURCES) -o $@

build/%_san: tests/%.c $(DRIVER_SOURCES) $(HEADERS) | build
	$(CC) $(CPPFLAGS) $(CFLAGS) \
		-fsanitize=address,undefined \
		-fno-sanitize-recover=all \
		-fno-omit-frame-pointer \
		$< $(DRIVER_SOURCES) -o $@

build/%_cov: tests/%.c $(DRIVER_SOURCES) $(HEADERS) | build
	$(CC) $(CPPFLAGS) $(CFLAGS) \
		-fprofile-instr-generate \
		-fcoverage-mapping \
		$< $(DRIVER_SOURCES) -o $@

run: $(TARGET)
	./$(TARGET)

test: $(TEST_TARGETS)
	@set -e; for test in $(TEST_TARGETS); do \
		./$$test; \
	done

sanitize: $(SAN_TARGETS)
	@set -e; for test in $(SAN_TARGETS); do \
		./$$test; \
	done

coverage: $(COV_TARGETS)
	rm -f build/*.profraw
	@set -e; for test in $(COV_TARGETS); do \
		LLVM_PROFILE_FILE="$$test.profraw" ./$$test; \
	done
	llvm-profdata merge -sparse build/*.profraw \
		-o build/coverage.profdata
	llvm-cov report $(firstword $(COV_TARGETS)) \
		$(foreach obj,$(wordlist 2,999,$(COV_TARGETS)),-object=$(obj)) \
		-instr-profile=build/coverage.profdata \
		$(DRIVER_SOURCES)

clean:
	rm -rf build
	rm -f $(TARGET) test_pll test_pll_san \
		test_pll_cov *.o *.profraw *.profdata
