N64_INST ?= /opt/libdragon
BUILD_DIR := build
N64_ROM_ELFCOMPRESS ?= 0
N64_MKDFS_ROOT = $(BUILD_DIR)/arena-assets
ifeq ($(filter test clean generate-moves,$(MAKECMDGOALS)),)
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

# Generate the follow-up table once, including during a parallel build.
.PHONY: generate-moves
generate-moves:
	$(PYTHON) tools/movesets.py $(BUILD_DIR)

$(MOVE_TABLES): generate-moves

SOURCES := main.c controls.c match.c moves.c scene.c arena.c fighter.c motion.c fighter_mesh.c sound.c
ARTWORK := $(filter-out assets/face-volt.png assets/face-atlas.png,$(wildcard assets/*.png))
SPRITES := $(patsubst assets/%.png,$(N64_MKDFS_ROOT)/%.sprite,$(ARTWORK))
SAMPLES := $(patsubst assets/%.pcm,$(N64_MKDFS_ROOT)/%.pcm,$(wildcard assets/*.pcm))

$(SOURCES:%.c=$(BUILD_DIR)/%.o): $(MOVE_TABLES)
all: wrestling-game.z64
$(BUILD_DIR)/wrestling-game.elf: $(SOURCES:%.c=$(BUILD_DIR)/%.o) $(TINY3D_OBJECTS)
ifeq ($(filter test clean generate-moves,$(MAKECMDGOALS)),)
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

# 2026-12-18: ship the Tiny3D MIT notice inside the ROM filesystem.
$(N64_MKDFS_ROOT)/tiny3d-license.txt: third_party/tiny3d/LICENSE
	@mkdir -p $(dir $@)
	cp "$<" "$@"

$(BUILD_DIR)/wrestling-game.dfs: $(N64_MKDFS_ROOT)/tiny3d-license.txt $(SPRITES) $(SAMPLES) $(N64_MKDFS_ROOT)/roster.bin

$(N64_MKDFS_ROOT)/roster.bin: assets/roster.bin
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
UNIT_TEST := $(BUILD_DIR)/match-test$(if $(filter Windows_NT,$(OS)),.exe)
MOTION_TEST := $(BUILD_DIR)/motion-test$(if $(filter Windows_NT,$(OS)),.exe)
test: $(UNIT_TEST) $(MOTION_TEST)
	$(PYTHON) tests/check_moves.py
	./$(UNIT_TEST)
	./$(MOTION_TEST)

$(MOTION_TEST): $(MOVE_TABLES) tests/motion_test.c motion.c motion.h geometry.h match.c match.h moves.c assets/pairs.inc assets/roster_clips.inc assets/roster.bin
	$(HOST_CC) -std=c17 -O2 -Wall -Wextra -Werror -I. tests/motion_test.c motion.c match.c moves.c -lm -o "$@"

$(UNIT_TEST): $(MOVE_TABLES) tests/match_test.c controls.c controls.h match.c match.h moves.c motion.c motion.h geometry.h assets/pairs.inc assets/roster_clips.inc
	$(HOST_CC) -std=c17 -O2 -Wall -Wextra -Werror -I. tests/match_test.c controls.c match.c moves.c motion.c -lm -o "$@"

clean:
	rm -rf $(BUILD_DIR) wrestling-game.z64

.DEFAULT_GOAL := all
.PHONY: all clean test
-include $(wildcard $(BUILD_DIR)/*.d $(TINY3D_OBJ)/*.d $(TINY3D_OBJ)/rsp/*.d)
