N64_INST ?= /opt/libdragon
BUILD_DIR := build
N64_ROM_ELFCOMPRESS ?= 0
N64_MKDFS_ROOT = $(BUILD_DIR)/arena-assets
ifeq ($(filter test flow validate-moves,$(MAKECMDGOALS)),)
include $(N64_INST)/include/n64.mk
TINY3D := third_party/tiny3d
TINY3D_SRC := $(TINY3D)/t3d
TINY3D_OBJ := $(BUILD_DIR)/$(TINY3D_SRC)
TINY3D_GEN := $(BUILD_DIR)/tiny3d-generated
TINY3D_OVERLAYS := $(TINY3D_OBJ)/rsp/rsp_tiny3d.o $(TINY3D_OBJ)/rsp/rsp_tiny3d_clipping.o
TINY3D_OBJECTS := $(TINY3D_OBJ)/t3d.o $(TINY3D_OBJ)/t3dmath.o $(TINY3D_OVERLAYS)
N64_C_AND_CXX_FLAGS += -I$(TINY3D) -I$(TINY3D_GEN)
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
$(BUILD_DIR)/wrestling-game.elf: $(SOURCES:%.c=$(BUILD_DIR)/%.o) $(TINY3D_OBJECTS)
ifeq ($(filter test flow validate-moves,$(MAKECMDGOALS)),)
$(TINY3D_OVERLAYS): $(TINY3D_SRC)/rsp/rspq_triangle.inc
$(TINY3D_OBJ)/t3d.o: $(TINY3D_GEN)/rsp/rsp_tiny3d.h
$(TINY3D_GEN)/rsp/rsp_tiny3d.h: $(TINY3D_OVERLAYS)
	@mkdir -p $(dir $@)
	$(N64_GCCPREFIX_TRIPLET)objdump -t $(TINY3D_OBJ)/rsp/rsp_tiny3d.elf \
	  | awk 'NF >= 5 && $$(NF-2) == ".data" && $$NF !~ /^(emux|\.)/ {print "#define", "RSP_T3D_" $$NF, "0x" $$1} \
	         NF >= 5 && $$(NF-2) == ".text" && $$NF !~ /^(emux|\.)/ {print "#define", "RSP_T3D_CODE_" $$NF, "0x" $$1}' > "$@.tmp"
	$(N64_GCCPREFIX_TRIPLET)objdump -t $(TINY3D_OBJ)/rsp/rsp_tiny3d_clipping.elf \
	  | awk 'NF >= 5 && $$(NF-2) == ".data" && $$NF !~ /^(emux|\.)/ {print "#define", "RSP_T3D_CLIP_" $$NF, "0x" $$1} \
	         NF >= 5 && $$(NF-2) == ".text" && $$NF !~ /^(emux|\.)/ {print "#define", "RSP_T3D_CODE_CLIP_" $$NF, "0x" $$1}' >> "$@.tmp"
	mv "$@.tmp" "$@"
endif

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
-include $(wildcard $(BUILD_DIR)/*.d $(TINY3D_OBJ)/*.d $(TINY3D_OBJ)/rsp/*.d)
