N64_INST ?= /opt/libdragon
BUILD_DIR := build
N64_ROM_ELFCOMPRESS ?= 0
include $(N64_INST)/include/n64.mk

all: wrestling-game.z64
$(BUILD_DIR)/wrestling-game.elf: $(BUILD_DIR)/main.o $(BUILD_DIR)/match.o
wrestling-game.z64: N64_ROM_TITLE = "Wrestling Game"

clean:
	rm -rf $(BUILD_DIR) wrestling-game.z64

.DEFAULT_GOAL := all
.PHONY: all clean
-include $(wildcard $(BUILD_DIR)/*.d)
