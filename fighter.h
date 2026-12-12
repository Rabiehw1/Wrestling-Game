#pragma once

#include "match.h"
#include "scene.h"

typedef enum {
    IN_RING, WALK_ON, STEP_IN, VOLT_SALUTE, ATLAS_STOMP, CLINCH_ATTACK, CLINCH_RECEIVE, PIN_COVER, PINNED
} FighterAction;
typedef struct { FighterAction action; float lift, phase, time; } FighterDirection;

void fighter_draw(const Wrestler *w, int fighter, FighterDirection direction);
void referee_draw(float x, float z, float time, int count);
