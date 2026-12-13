N64_INST ?= /opt/libdragon
BUILD_DIR := build
N64_ROM_ELFCOMPRESS ?= 0
N64_MKDFS_ROOT = $(BUILD_DIR)/arena-assets
ifeq ($(filter test flow validate-moves,$(MAKECMDGOALS)),)
include $(N64_INST)/include/n64.mk
endif

PYTHON ?= python3
MOVE_TABLES := $(BUILD_DIR)/move_types.h $(BUILD_DIR)/move_ids.inc $(BUILD_DIR)/move_sets.inc $(BUILD_DIR)/move_defs.inc

# Validate even on incremental builds (including deleted profiles).
.PHONY: validate-moves
validate-moves:
	$(PYTHON) tools/movesets.py $(BUILD_DIR)

$(MOVE_TABLES): validate-moves
	@test -f "$@"

SOURCES := main.c match.c moves.c opponent.c scene.c arena.c fighter.c fighter_mesh.c sound.c
ARTWORK := $(filter-out assets/face-volt.png assets/face-atlas.png,$(wildcard assets/*.png))
SPRITES := $(patsubst assets/%.png,$(N64_MKDFS_ROOT)/%.sprite,$(ARTWORK))
SAMPLES := $(patsubst assets/%.pcm,$(N64_MKDFS_ROOT)/%.pcm,$(wildcard assets/*.pcm))

$(SOURCES:%.c=$(BUILD_DIR)/%.o): $(MOVE_TABLES)
all: wrestling-game.z64
$(BUILD_DIR)/wrestling-game.elf: $(SOURCES:%.c=$(BUILD_DIR)/%.o)
$(BUILD_DIR)/wrestling-game.dfs: $(SPRITES) $(SAMPLES) $(N64_MKDFS_ROOT)/pairs.bin

$(N64_MKDFS_ROOT)/pairs.bin: assets/pairs.bin
	@mkdir -p $(dir $@)
	cp "$<" "$@"
wrestling-game.z64: N64_ROM_TITLE = "Wrestling Game"
wrestling-game.z64: $(BUILD_DIR)/wrestling-game.dfs

$(N64_MKDFS_ROOT)/%.sprite: assets/%.png
	@mkdir -p $(dir $@)
	@echo "    [SPRITE] $@"
	$(N64_MKSPRITE) --format RGBA16 --dither ORDERED --compress 0 -o $(dir $@) "$<"

$(N64_MKDFS_ROOT)/%.pcm: assets/%.pcm
	@mkdir -p $(dir $@)
	cp "$<" "$@"

HOST_CC ?= cc
HOST_TEST := $(BUILD_DIR)/match-test$(if $(filter Windows_NT,$(OS)),.exe)

RING_TEST := $(BUILD_DIR)/ring-test$(if $(filter Windows_NT,$(OS)),.exe)
FLOW_SIM := $(BUILD_DIR)/flow-sim$(if $(filter Windows_NT,$(OS)),.exe)

test: $(HOST_TEST) $(RING_TEST)
	$(PYTHON) -B tests/movesets_test.py
	./$(HOST_TEST)
	./$(RING_TEST)

$(RING_TEST): $(MOVE_TABLES) tests/ring_test.c match.c ring_states.inc moves.c assets/pairs.inc match.h
	$(HOST_CC) -std=c17 -O2 -Wall -Wextra -Werror -I. tests/ring_test.c match.c moves.c -lm -o "$@"

$(HOST_TEST): $(MOVE_TABLES) tests/match_test.c match.c ring_states.inc moves.c assets/pairs.inc opponent.c match.h opponent.h
	@mkdir -p $(dir $@)
	$(HOST_CC) -std=c17 -O2 -Wall -Wextra -Werror -I. tests/match_test.c match.c moves.c opponent.c -lm -o "$@"

# Plays CPU-vs-CPU matches and fails if the match flow leaves its target ranges.
flow: $(FLOW_SIM)
	./$(FLOW_SIM)

$(FLOW_SIM): $(MOVE_TABLES) tests/flow_sim.c match.c ring_states.inc moves.c assets/pairs.inc opponent.c match.h opponent.h
	@mkdir -p $(dir $@)
	$(HOST_CC) -std=c17 -O2 -Wall -Wextra -Werror -I. tests/flow_sim.c match.c moves.c opponent.c -lm -o "$@"

clean:
	rm -rf $(BUILD_DIR) wrestling-game.z64

.DEFAULT_GOAL := all
.PHONY: all clean test flow
-include $(wildcard $(BUILD_DIR)/*.d)
