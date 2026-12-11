CC ?= cc
CFLAGS ?= -O2 -DNDEBUG
CFLAGS += -std=c23 -Wall -Wextra -Iinclude
FC := gfortran
FFLAGS ?= -O2 -Wall
FLIBS := -lgfortran
LDLIBS := -lglfw -lGL -ldl -lm

TARGET := depmoox
SRCS := src/main.c include/glad/glad.c
FSRCS := src/string.f90
OBJS := $(patsubst %.c,build/%.o,$(SRCS)) $(patsubst %.f90,build/%.o,$(FSRCS))
DEPS := $(OBJS:.o=.d)

NUTS:
	$(MAKE) -B all

all: $(TARGET)

$(TARGET): $(OBJS)
	$(CC) $(LDFLAGS) -o $@ $^ $(LDLIBS) $(FLIBS)

build/%.o: %.c
	@mkdir -p $(dir $@)
	$(CC) $(CFLAGS) -MMD -MP -c $< -o $@

build/%.o: %.f90
	@mkdir -p $(dir $@)
	$(FC) $(FFLAGS) -cpp -J$(dir $@) -MMD -MP -c $< -o $@

build:
	mkdir -p $@

run: $(TARGET)
	./$(TARGET)

compdb:
	intercept-build --cdb compile_commands.json $(MAKE) -B $(OBJS)

clean:
	rm -rf build $(TARGET)

-include $(DEPS)

.PHONY: all run compdb clean NUTS
