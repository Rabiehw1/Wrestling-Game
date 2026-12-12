#pragma once

#include "scene.h"

typedef enum { VOLT_MODEL, ATLAS_MODEL, RELAMPAGO_MODEL, ROSTER_COUNT, REFEREE_MODEL=ROSTER_COUNT } FighterModel;

typedef enum {
    RELAMPAGO_GUARD, RELAMPAGO_JAB, RELAMPAGO_CLINCH, RELAMPAGO_RECOIL,
    RELAMPAGO_VICTORY, RELAMPAGO_PROCEDURAL
} RelampagoClip;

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
void relampago_mesh_draw(V3 origin, float heading, const FighterPose *pose, RelampagoClip clip, float phase);
