#pragma once

#include "match.h"
#include "fighter_mesh.h"

typedef enum {
    IN_RING, WALK_ON, STEP_IN, VOLT_SALUTE, ATLAS_STOMP, CLINCH_ATTACK, CLINCH_RECEIVE, PIN_COVER, PINNED, SHOWBOAT, CELEBRATE
} FighterAction;
typedef struct { FighterAction action; float lift, phase, time; } FighterDirection;

void fighter_draw(const Wrestler *w, FighterModel model, FighterDirection direction);
void referee_draw(float x, float z, float time, int count);
bool recorded_draw(const Match *m,int i);
