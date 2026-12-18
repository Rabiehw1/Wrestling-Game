#pragma once
#include <stdbool.h>
#include "build/move_types.h"

enum {
    FIGHTERS = 2, MATCH_HZ = 60,
    STRONG_TICKS = 22, CLINCH_TICKS = 4 * MATCH_HZ,
    RECOIL_TICKS = 15, RISE_TICKS = 42
};

typedef enum {
    VOLT_MODEL, ATLAS_MODEL, RELAMPAGO_MODEL, BLAZE_MODEL, THUNDER_MODEL,
    ROSTER_COUNT, REFEREE_MODEL = ROSTER_COUNT
} FighterModel;

typedef enum {
    NO_MOVE, PUNCH, GRAB,
    SNAPDOWN, ARM_WRENCH, LEG_SWEEP, BODY_SLAM, SHOULDER_THROW, LEG_DROP,
    CIRCUIT_BREAKER, FURNACE_DROP, LIGHTNING_JAB,
#include "build/move_ids.inc"
    MOVE_COUNT
} MoveId;

typedef enum {
    PAIR_NONE,
#define PAIR(name, ...) PAIR_##name,
#include "assets/pairs.inc"
#undef PAIR
    PAIR_COUNT
} PairId;

typedef struct {
    unsigned frames;
    float ax, az, bx, bz, facing, min_x, min_z, max_x, max_z;
} PairDef;

typedef enum {
    ANIM_JAB, ANIM_REACH, ANIM_RECORDED
} MoveAnimation;

typedef enum { UPRIGHT, ON_BACK, FACE_DOWN, SEATED } Landing;
typedef struct { int contact, duration; } MoveTiming;
typedef struct {
    const char *name;
    MoveAnimation animation;
    PairId pair;
    MoveTiming timing;
    Landing landing;
    unsigned contact_frame; // inclusive, zero-based key in both paired tracks
} Move;

extern const PairDef pair_defs[PAIR_COUNT];
extern const Move moves[MOVE_COUNT];
MoveId wrestler_move(FighterModel model, MoveContext context, MoveCommand command);

typedef struct {
    float x, z;
    bool punch, grapple, grapple_held, stick_flick;
} Input;

typedef struct {
    float x, z, angle, step, walk;
    MoveId move;
    int age, recoil;
    bool held;
    // A throw's get-up is part of the animation. There are no ground inputs.
    Landing landing;
    unsigned contact_frame; // inclusive, zero-based key in both paired tracks
    PairId recovery;
    int rise;
} Wrestler;

typedef struct {
    int owner, elapsed;
    bool strong, held, rear, corner;
    float stage_x, stage_z, angle;
} Clinch;

typedef struct {
    FighterModel lineup[FIGHTERS];
    Wrestler wrestler[FIGHTERS];
    Clinch clinch;
    unsigned tick;
} Match;

typedef enum { MATCH_QUIET, MATCH_PUNCH, MATCH_IMPACT } MatchEvent;

bool rear_grip(const Wrestler *a, const Wrestler *b);
void match_start(Match *match, const FighterModel lineup[FIGHTERS]);
MatchEvent match_update(Match *match, const Input input[FIGHTERS]);
MoveId clinch_choice(const Match *match, const Input *direction, bool use_a);
MoveId clinch_signature(const Match *match);
