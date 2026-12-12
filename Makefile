# c5screen. `make test` (host unit tests), `make host` (SDL UI), `make linux` (printer).
CC      ?= cc
BUILD   ?= build
VERSION ?= $(shell git describe --always --dirty 2>/dev/null || echo dev)
WARN    := -Wall -Wextra -Werror -std=c11 -D_DEFAULT_SOURCE -D_GNU_SOURCE
INC     := -I. -Isrc -Ithird_party -Ithird_party/lvgl
DEFS    := -DLV_CONF_INCLUDE_SIMPLE -DC5SCREEN_VERSION=\"$(VERSION)\"

PURE_SRC := src/util/buf.c src/util/log.c src/util/config.c src/util/urlenc.c \
            src/net/klipper_proto.c src/net/klipper.c src/net/ws_proto.c \
            src/net/moonraker.c src/net/http_get.c \
            src/state/printer.c src/state/prompt.c
APP_SRC  := src/main.c src/app/link.c src/hal/sleep.c $(wildcard src/ui/*.c)
LVGL_SRC := $(shell find third_party/lvgl/src -name '*.c')
CJSON    := third_party/cjson/cJSON.c

# Only list sources that exist yet, so early tasks build.
exist = $(foreach f,$(1),$(wildcard $(f)))

TESTS := $(patsubst tests/%.c,$(BUILD)/tests/%,$(wildcard tests/test_*.c))

.PHONY: test host linux clean
test: $(TESTS)
	@for t in $(TESTS); do echo "== $$t"; $$t || exit 1; done

$(BUILD)/tests/%: tests/%.c $(call exist,$(PURE_SRC)) $(BUILD)/tests/cJSON.o
	@mkdir -p $(dir $@)
	$(CC) $(WARN) -g -fsanitize=address,undefined $(INC) $(DEFS) -o $@ $< $(call exist,$(PURE_SRC)) $(BUILD)/tests/cJSON.o -lm

# third-party code is built without $(WARN) (no -Werror)
$(BUILD)/tests/cJSON.o: $(CJSON)
	@mkdir -p $(dir $@)
	$(CC) -std=c11 -O1 -g -fsanitize=address,undefined $(INC) $(DEFS) -c -o $@ $<

# ---- host (SDL) ----
SDL_CFLAGS := $(shell sdl2-config --cflags 2>/dev/null)
SDL_LIBS   := $(shell sdl2-config --libs 2>/dev/null)
HOST_OBJ := $(patsubst %.c,$(BUILD)/host/%.o,$(call exist,$(PURE_SRC) $(APP_SRC)) src/hal/hal_sdl.c src/hal/host_debug.c $(LVGL_SRC) $(CJSON))
host: $(BUILD)/host/c5screen
$(BUILD)/host/c5screen: $(HOST_OBJ)
	$(CC) -o $@ $^ $(SDL_LIBS) -lm
$(BUILD)/host/src/%.o: src/%.c
	@mkdir -p $(dir $@)
	$(CC) $(WARN) -g -DC5SCREEN_HOST=1 $(SDL_CFLAGS) $(INC) $(DEFS) -c -o $@ $<
$(BUILD)/host/third_party/%.o: third_party/%.c
	@mkdir -p $(dir $@)
	$(CC) -std=c11 -O1 -g -DC5SCREEN_HOST=1 $(SDL_CFLAGS) $(INC) $(DEFS) -c -o $@ $<

# ---- linux (printer); CC and LINUX_CFLAGS come from tools/build-mipsel.sh ----
LINUX_CFLAGS ?= -O2
LINUX_OBJ := $(patsubst %.c,$(BUILD)/linux/%.o,$(call exist,$(PURE_SRC) $(APP_SRC)) src/hal/hal_linux.c $(LVGL_SRC) $(CJSON))
linux: $(BUILD)/linux/c5screen
$(BUILD)/linux/c5screen: $(LINUX_OBJ)
	$(CC) -static -o $@ $^ -lm
$(BUILD)/linux/src/%.o: src/%.c
	@mkdir -p $(dir $@)
	$(CC) $(WARN) $(LINUX_CFLAGS) $(INC) $(DEFS) -c -o $@ $<
$(BUILD)/linux/third_party/%.o: third_party/%.c
	@mkdir -p $(dir $@)
	$(CC) -std=c11 -D_DEFAULT_SOURCE -D_GNU_SOURCE $(LINUX_CFLAGS) $(INC) $(DEFS) -c -o $@ $<

clean:
	rm -rf $(BUILD)
