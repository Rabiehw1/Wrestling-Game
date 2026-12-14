#pragma once
#include "fighter_mesh.h"

typedef struct {
    MotionPlayer player;
    unsigned page;
    MotionFrame samples[2] __attribute__((aligned(16)));
} FighterPlayback;

void fighter_draw(FighterPlayback *actor, FighterModel model, Motion motion, unsigned tick);
