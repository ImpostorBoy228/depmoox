CC ?= cc
CFLAGS ?= -O2 -DNDEBUG -march=native -ftree-vectorize -fopt-info-vec-optimized=vec_report_gcc.txt
CFLAGS += -std=c23 -Wall -Wextra -Iinclude
FC := gfortran
FFLAGS ?= -O2 -Wall -march=native -ftree-vectorize -fopt-info-vec-optimized=vec_report_gfortran.txt
FLIBS := -lgfortran
LDLIBS := -lglfw -lGL -ldl -lm

TARGET := depmoox
SRCS := src/c/main.c include/glad/glad.c
FSRCS := src/synth/string.f90
OBJS := $(patsubst %.c,build/%.o,$(SRCS)) $(patsubst %.f90,build/%.o,$(FSRCS))
DEPS := $(OBJS:.o=.d)

TEST_BINS := build/tests/test_common build/tests/test_string

SON_DIR := submodules/son
SONC := $(SON_DIR)/SonCompiler

RUST_DIR := src/neural
RUST_LIB := $(RUST_DIR)/target/release/libneural.a
RUST_SRCS := $(RUST_DIR)/Cargo.toml $(RUST_DIR)/Cargo.lock $(wildcard $(RUST_DIR)/src/*.rs)
RUST_LIBS := -lstdc++ -lgcc_s -lutil -lrt -lpthread -lm -ldl

NUTS:
	$(MAKE) -B all

sonc:
	$(MAKE) -C $(SON_DIR)

soneval: sonc
	$(SONC) instruments.son SONEVAL.md

rust: $(RUST_LIB)

$(RUST_LIB): $(RUST_SRCS)
	cargo build --manifest-path $(RUST_DIR)/Cargo.toml --release

all: $(TARGET)

$(TARGET): $(OBJS) $(RUST_LIB)
	$(CC) $(LDFLAGS) -o $@ $(OBJS) $(RUST_LIB) $(LDLIBS) $(FLIBS) $(RUST_LIBS)

build/%.o: %.c
	@mkdir -p $(dir $@)
	$(CC) $(CFLAGS) -MMD -MP -c $< -o $@

build/%.o: %.f90
	@mkdir -p $(dir $@)
	$(FC) $(FFLAGS) -cpp -J$(dir $@) -MMD -MP -c $< -o $@

build:
	mkdir -p $@

tests: $(TEST_BINS)
	@for t in $(TEST_BINS); do echo "== $$t"; $$t; done

build/tests/test_common: tests/test_common.c
	@mkdir -p $(dir $@)
	$(CC) $(CFLAGS) -Isrc/c -o $@ $< -lm

build/tests/test_string: tests/test_string.c build/src/synth/string.o
	@mkdir -p $(dir $@)
	$(CC) $(CFLAGS) -Isrc/c -Isrc/synth -o $@ $^ $(FLIBS) -lm

run: $(TARGET)
	./$(TARGET)

compdb:
	intercept-build --cdb compile_commands.json $(MAKE) -B $(OBJS) $(TEST_BINS)

clean:
	rm -rf build $(TARGET)

-include $(DEPS)

.PHONY: all run compdb clean NUTS tests sonc soneval rust
