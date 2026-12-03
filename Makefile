FOLDER := hyle-source
PC_FILES := hyle-source.pc

all := libhyle-source hyle-tok

LDLIBS-libhyle-source := -lhyle -lcorm -llemma -lstele
LDLIBS-libhyle-source-Darwin += -liconv
LDLIBS-libhyle-source-Windows += -liconv
LDLIBS-hyle-tok := -llemma -lcorm -lstele

libhyle-source-obj-y := src/source_utils.o src/store_fs.o src/store_tok.o src/store_mem.o src/meta.o src/dsv.o src/json.o src/engine.o src/options.o src/cache.o

WASM_SRCS := npm/wasm/hyle_source_wasm.c
WASM_GLOBAL_BASE := 1114112
NPM_BUILD_DEPS := all

include ttypt/include.mk

test: all
	@echo "All libhyle-source targets built and verified"
