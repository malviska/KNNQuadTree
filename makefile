CC      ?= gcc
CFLAGS  ?= -std=c11 -O2 -Wall -Wextra -Wpedantic
CPPFLAGS = -I ./include -D_POSIX_C_SOURCE=200809L
LDLIBS   = -lm

# Tests run under AddressSanitizer + UndefinedBehaviorSanitizer.
SAN_FLAGS = -std=c11 -O1 -g -Wall -Wextra -Wpedantic \
            -fsanitize=address,undefined -fno-omit-frame-pointer -fno-sanitize-recover=all

SRC_DIR = src
OBJ_DIR = obj
BIN_DIR = bin

SRCS     := $(wildcard $(SRC_DIR)/*.c)
LIB_SRCS := $(filter-out $(SRC_DIR)/main.c,$(SRCS))
OBJS     := $(patsubst $(SRC_DIR)/%.c,$(OBJ_DIR)/%.o,$(SRCS))
LIB_OBJS := $(patsubst $(SRC_DIR)/%.c,$(OBJ_DIR)/%.o,$(LIB_SRCS))
SAN_OBJS := $(patsubst $(SRC_DIR)/%.c,$(OBJ_DIR)/san/%.o,$(SRCS))
SAN_LIB  := $(filter-out $(OBJ_DIR)/san/main.o,$(SAN_OBJS))

TARGET := $(BIN_DIR)/knn

.PHONY: all test bench gen clean

all: $(TARGET)

$(TARGET): $(OBJS) | $(BIN_DIR)
	$(CC) $(CFLAGS) -o $@ $^ $(LDLIBS)

$(OBJ_DIR)/%.o: $(SRC_DIR)/%.c | $(OBJ_DIR)
	$(CC) $(CPPFLAGS) $(CFLAGS) -MMD -MP -c $< -o $@

# ---- benchmark and data generator (optimized, not sanitized) ----

$(OBJ_DIR)/bench.o: bench/bench.c | $(OBJ_DIR)
	$(CC) $(CPPFLAGS) $(CFLAGS) -MMD -MP -c $< -o $@

$(OBJ_DIR)/gen.o: tools/gen.c | $(OBJ_DIR)
	$(CC) $(CPPFLAGS) $(CFLAGS) -MMD -MP -c $< -o $@

$(BIN_DIR)/bench: $(LIB_OBJS) $(OBJ_DIR)/bench.o | $(BIN_DIR)
	$(CC) $(CFLAGS) -o $@ $^ $(LDLIBS)

$(BIN_DIR)/gen: $(OBJ_DIR)/gen.o | $(BIN_DIR)
	$(CC) $(CFLAGS) -o $@ $^ $(LDLIBS)

bench: $(BIN_DIR)/bench
	./$(BIN_DIR)/bench

gen: $(BIN_DIR)/gen

# ---- tests ----

$(OBJ_DIR)/san/%.o: $(SRC_DIR)/%.c | $(OBJ_DIR)/san
	$(CC) $(CPPFLAGS) $(SAN_FLAGS) -MMD -MP -c $< -o $@

$(OBJ_DIR)/san/test_knn.o: tests/test_knn.c | $(OBJ_DIR)/san
	$(CC) $(CPPFLAGS) $(SAN_FLAGS) -MMD -MP -c $< -o $@

$(BIN_DIR)/test_knn: $(SAN_LIB) $(OBJ_DIR)/san/test_knn.o | $(BIN_DIR)
	$(CC) $(SAN_FLAGS) -o $@ $^ $(LDLIBS)

$(BIN_DIR)/knn_san: $(SAN_OBJS) | $(BIN_DIR)
	$(CC) $(SAN_FLAGS) -o $@ $^ $(LDLIBS)

test: $(TARGET) $(BIN_DIR)/test_knn $(BIN_DIR)/knn_san
	./$(BIN_DIR)/test_knn
	./$(BIN_DIR)/knn_san -b tests/data/sample.base -e tests/data/sample.ev 2>/dev/null \
		| diff -u tests/data/expected.out -
	@echo "OK: end-to-end output matches tests/data/expected.out"

$(OBJ_DIR) $(OBJ_DIR)/san $(BIN_DIR):
	mkdir -p $@

clean:
	rm -rf $(OBJ_DIR) $(BIN_DIR)

-include $(OBJS:.o=.d) $(SAN_OBJS:.o=.d) $(OBJ_DIR)/san/test_knn.d \
         $(OBJ_DIR)/bench.d $(OBJ_DIR)/gen.d
