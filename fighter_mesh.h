#pragma once

#include "scene.h"

typedef enum { VOLT_MODEL, ATLAS_MODEL, REFEREE_MODEL } FighterModel;

typedef struct {
    V3 shoulder, elbow, wrist;
    V3 hip, knee, ankle;
    float toe_angle;
} FighterSide;

typedef struct {
    FighterSide sides[2];
    float pelvis_drop, lean, twist, head_turn, fall;
    bool entrance;
} FighterPose;

void fighter_mesh_draw(FighterModel model, V3 origin, float heading, const FighterPose *pose);
