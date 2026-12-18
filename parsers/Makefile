CC ?= cc
CFLAGS ?= -O2 -DNDEBUG
CFLAGS += -std=c23 -Wall -Wextra -Iinclude
LDLIBS := -lz -lm

BUILD_DIR := build
TARGET := $(BUILD_DIR)/sonconv
SRCS := $(wildcard src/*.c)
OBJS := $(patsubst src/%.c,$(BUILD_DIR)/%.o,$(SRCS))

all: $(TARGET)

$(TARGET): $(OBJS)
	@mkdir -p $(BUILD_DIR)
	$(CC) $(LDFLAGS) -o $@ $^ $(LDLIBS)

$(BUILD_DIR)/%.o: src/%.c
	@mkdir -p $(BUILD_DIR)
	$(CC) $(CFLAGS) -MMD -MP -c $< -o $@

test: $(TARGET)
	./tests/run_tests.sh

asan: CFLAGS := -O1 -g -std=c23 -Wall -Wextra -Iinclude -fsanitize=address,undefined -fno-omit-frame-pointer
asan: LDFLAGS := -fsanitize=address,undefined
asan: clean $(TARGET)

clean:
	rm -rf $(BUILD_DIR)

-include $(OBJS:.o=.d)

.PHONY: all test asan clean
