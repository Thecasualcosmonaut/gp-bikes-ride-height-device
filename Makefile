CC ?= gcc
MINGW ?= x86_64-w64-mingw32-gcc
CFLAGS := -std=c11 -Wall -Wextra -Werror -O2
TEST_LDFLAGS := -lm

PLUGIN_SRC := src/plugin.c src/rhd_logic.c src/rhd_config.c src/rhd_hud.c \
              src/rhd_mem_core.c src/win_mem.c

TEST_BINS := $(patsubst tests/%.c,build/%,$(wildcard tests/test_*.c))

.PHONY: all test dist clean
all: dist

# Allow header-only tests and tests written before their module exists.
.SECONDEXPANSION:
build/test_%: tests/test_%.c tests/tiny_test.h $(wildcard src/*.h) $$(wildcard src/$$*.c)
	@mkdir -p build
	$(CC) $(CFLAGS) -Isrc -o $@ $(filter %.c,$^) $(TEST_LDFLAGS)

test: $(TEST_BINS)
	@for t in $(TEST_BINS); do echo "== $$t"; ./$$t || exit 1; done

build/rhd.dll: $(PLUGIN_SRC) $(wildcard src/*.h)
	@mkdir -p build
	$(MINGW) $(CFLAGS) -D__USE_MINGW_ANSI_STDIO=1 -Isrc -shared -static-libgcc \
		-o $@ $(PLUGIN_SRC) -lm

dist: build/rhd.dll packaging/rhd.ini
	@mkdir -p dist
	cp build/rhd.dll dist/rhd.dlo
	cp packaging/rhd.ini dist/rhd.ini

clean:
	rm -rf build dist
