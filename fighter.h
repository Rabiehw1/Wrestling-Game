#pragma once

#include "match.h"
#include "fighter_mesh.h"

typedef enum {
    IN_RING, WALK_ON, STEP_IN, VOLT_SALUTE, ATLAS_STOMP, SHOWBOAT,
    CLINCH_ATTACK, CLINCH_RECEIVE
} FighterAction;
typedef struct {
    FighterAction action;
    float lift, phase, time;
    bool rear;
} FighterDirection;

void fighter_draw(const Wrestler *w, FighterModel model, FighterDirection direction);
bool recorded_draw(const Match *m, int player);
