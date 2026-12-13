CC ?= gcc
CFLAGS ?= -std=c99 -Wall -Wextra -Werror -O2 -Iinclude
BUILD := build

LIB_SRC := src/can_bus.c src/can_node.c src/generated/dbc_codecs.c \
           src/engine_node.c src/body_node.c src/dashboard_node.c
TEST_SRC := tests/main_test.c tests/test_codecs.c tests/test_bus.c \
            tests/test_dashboard.c

LIB_OBJ := $(LIB_SRC:%.c=$(BUILD)/%.o)
TEST_OBJ := $(TEST_SRC:%.c=$(BUILD)/%.o)

.PHONY: all test syntax sim codegen codegen-check clean

all: test

$(BUILD)/%.o: %.c
	@mkdir -p $(dir $@)
	$(CC) $(CFLAGS) -c $< -o $@

$(BUILD)/test_runner: $(LIB_OBJ) $(TEST_OBJ)
	$(CC) $(CFLAGS) $^ -o $@ -lm

$(BUILD)/sim: $(LIB_OBJ) $(BUILD)/src/sim_main.o
	$(CC) $(CFLAGS) $^ -o $@ -lm

# The committed codecs must still match the DBC, or the DBC is not the source
# of truth any more.
codegen-check:
	@mkdir -p $(BUILD)
	@python3 tools/dbcgen.py dbc/vehicle.dbc --h $(BUILD)/dbc_check.h --c $(BUILD)/dbc_check.c > /dev/null
	@diff -q $(BUILD)/dbc_check.h include/dbc_codecs.h > /dev/null && \
	 diff -q $(BUILD)/dbc_check.c src/generated/dbc_codecs.c > /dev/null && \
	 echo "codegen-check: generated codecs match dbc/vehicle.dbc"

test: codegen-check $(BUILD)/test_runner
	./$(BUILD)/test_runner

syntax:
	$(CC) $(CFLAGS) -fsyntax-only $(LIB_SRC) $(TEST_SRC) src/sim_main.c
	@echo "syntax: clean under -Wall -Wextra -Werror"

sim: $(BUILD)/sim
	./$(BUILD)/sim

codegen:
	python3 tools/dbcgen.py dbc/vehicle.dbc --h include/dbc_codecs.h --c src/generated/dbc_codecs.c

clean:
	rm -rf $(BUILD)
