#pragma once

#include "scene.h"

#include "match.h"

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
void kit_mesh_draw(FighterModel model,V3 origin,float heading,const FighterPose *pose);
V3 recorded_mesh_draw(FighterModel model,PairId id,int role,float frame,V3 origin,float heading);
