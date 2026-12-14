#pragma once
#include <stdint.h>
#include "geometry.h"
#include "match.h"

// The two finger joints are children of the corresponding palms.
// Additional palette entries are blends of these joints, never extra bones.
enum { JOINTS = 18, PALETTE = 40, LEAD = 0, RECEIVE = 1, GET_UP = 2, FOLLOW_THROUGH = 3 };
typedef enum {
    CLIP_GUARD, CLIP_WALK, CLIP_JAB, CLIP_GRAB, CLIP_REAR_GRAB, CLIP_RECOIL,
    CLIP_ENTER, CLIP_VICTORY, CLIP_EXCHANGE, SOLO_COUNT
} SoloId;
typedef enum { HOLD_CollarTie, HOLD_BodyLock, HOLD_RearControl, HOLD_WaistLock, HOLD_COUNT } HoldId;
typedef struct { unsigned offset, count; } Clip;
typedef struct { unsigned char a, b; float weight; } SkinMix;
typedef struct {
    float stride;
    V3 bind[JOINTS];
    int mix_count;
    SkinMix mix[PALETTE-JOINTS];
    Clip solo[SOLO_COUNT];
    Clip clinch[ROSTER_COUNT][HOLD_COUNT][2];
    Clip pair[PAIR_COUNT][4];
    Clip strong_suplex[ROSTER_COUNT][2];
} Rig;
extern const Rig rigs[ROSTER_COUNT];

typedef struct {
    int16_t q[JOINTS][4];
    int16_t root[4], pelvis[4];
} MotionFrame;
typedef struct { float x, y, z, w; } Quaternion;
typedef struct {
    Quaternion joint[JOINTS];
    V3 root, pelvis;
} Pose;
typedef struct {
    Clip track;
    float frame;
    V3 origin;
    float heading;
    unsigned fade;
} Motion;
typedef struct {
    bool valid;
    unsigned stamp, offset;
    float heading;
    Pose from, current;
} MotionPlayer;

MoveTiming motion_timing(const Clinch *grip, const Move *move);
Motion motion_match(const Match *match, int actor);
unsigned motion_offset(Motion motion, float *fraction);
void motion_sample(MotionPlayer *player, unsigned tick, Motion motion, float fraction,
                   const MotionFrame samples[2]);
void motion_skin(const Rig *rig, const Pose *pose, SceneTransform palette[PALETTE]);
