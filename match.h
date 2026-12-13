#pragma once
#include <stdbool.h>
#include <stdint.h>
#include "build/move_types.h"

enum { FIGHTERS = 2, MATCH_HZ = 60, MOMENTUM_LIMIT = 100, WEAR_LIMIT = 100 };
// Match flow: moves deal a share of their listed wear so a match has room to swing back and forth.
enum { WEAR_PERCENT = 30, RECENT_MOVES = 3, HOT_MOMENTUM = 70, COLD_MOMENTUM = 25 };
enum { STRONG_STRIKE_HOLD = 14, STRONG_GRAPPLE_HOLD = 22, ACTION_BUFFER_TICKS = 10, KICKOUT_MIN_TICKS = 14 };

typedef enum { VOLT_MODEL, ATLAS_MODEL, RELAMPAGO_MODEL, BLAZE_MODEL, THUNDER_MODEL, ROSTER_COUNT, REFEREE_MODEL = ROSTER_COUNT } FighterModel;
typedef enum { HEAD, ARMS, TORSO, LEGS, BODY_PARTS } BodyPart;
typedef enum { QUICK_GRAPPLE, STRONG_GRAPPLE, GRAPPLE_TIERS } GrappleTier;
typedef enum { GRAPPLE_BODY, GRAPPLE_ARM, GRAPPLE_LEG, GRAPPLE_TARGETS } GrappleTarget;
typedef enum { STANDING_MOVE, GRAPPLE_ENTRY, CLINCH_MOVE, GROUND_MOVE, RING_MOVE, POSE_MOVE, DIVE_MOVE, ASSIST_MOVE, RETURN_MOVE } MovePosition;
typedef enum {
    ANIM_JAB, ANIM_ELBOW, ANIM_AUTHORED_JAB, ANIM_REACH, ANIM_SNAP, ANIM_ARM,
    ANIM_SWEEP, ANIM_SLAM, ANIM_BREAKER, ANIM_FURNACE, ANIM_LIGHTNING, ANIM_COUNTER
} MoveAnimation;
typedef enum {
    NO_MOVE, VOLT_JAB, ATLAS_ELBOW, FLASH_JAB, QUICK_TIE_UP, STRONG_TIE_UP,
    SNAPDOWN, ARM_WRENCH, LEG_SWEEP, BODY_SLAM, SHOULDER_THROW, LEG_DROP,
    CIRCUIT_BREAKER, FURNACE_DROP, LIGHTNING_JAB, COUNTER_MOVE,
#include "build/move_ids.inc"
    MOVE_COUNT
} MoveId;

typedef struct {
    int contact, duration, reverse_from;
} MoveTiming;

typedef struct {
    BodyPart target;
    int wear, momentum, stagger, knockdown;
} MoveEffect;

typedef enum { SUPINE, PRONE, SEATED } GroundPose;
typedef enum { MAT, APRON_EDGE, FLOOR_ZONE, PERCHED } RingZone;
typedef enum { FREE, WHIPPED, RETURNING, CORNERED, HANGING, SELF_RETURN, CAUGHT } RingState;
typedef enum {
    PAIR_NONE,
#define PAIR(name, ...) PAIR_##name,
#include "assets/pairs.inc"
#undef PAIR
    PAIR_COUNT
} PairId;
typedef struct {
    unsigned offset, frames;
    float ax,az,bx,bz,facing,min_x,min_z,max_x,max_z;
} PairDef;
extern const PairDef pair_defs[PAIR_COUNT];

typedef struct {
    const char *name;
    PairId pair;
    MoveAnimation animation;
    MovePosition position;
    GrappleTier tier;
    float reach;
    int cost;
    MoveTiming timing;
    MoveEffect effect;
    MoveContext context;
    GroundPose landing;
    bool submission, invert, kick;
} Move;

typedef struct {
    MoveContext context;
    MoveCommand command;
    bool proposed;
} MoveBinding;

typedef struct {
    const char *action;
    MoveId move;
} MoveAssignment;

const MoveBinding *move_binding(int slot);
const MoveAssignment *move_assignment(MoveSetId set, int slot);
int move_slot(MoveContext context, MoveCommand command);
MoveId wrestler_move(FighterModel model, MoveContext context, MoveCommand command);

typedef struct {
    MoveSetId set;
    MoveId finisher;
    GrappleTarget preferred_grapple;
    int strong_grapple_chance;
} WrestlerStyle;

extern const Move moves[MOVE_COUNT];
extern const WrestlerStyle wrestler_styles[ROSTER_COUNT];

typedef struct {
    float x, z;
    bool cross, change, whip, duck, assist, counter, release;
    int gesture; // 1 up, 2 sideways, 3 down
    bool strike, strike_held, strike_released, run, grapple, grapple_released, grapple_held, reverse, pin, finish, reset;
} Input;

typedef enum { ACTION_NONE, ACTION_STRIKE, ACTION_HEAVY, ACTION_COMBO, ACTION_GRAPPLE, ACTION_PIN, ACTION_FINISH } QueuedAction;
typedef enum { NO_CUE, REVERSED, MISSED_COUNTER, KICKED_OUT, LOST_GRIP, FIRED_UP, WON_STRUGGLE } MatchCue;
typedef struct {
    float x, z, angle, step, walk;
    int momentum, wear[BODY_PARTS];
    int stagger, down, down_duration, recoil, charge;
    bool finisher_down;
    bool landed;
    PairId playing;
    float stage_x,stage_z,stage_angle;
    MoveId move;
    int age;
    QueuedAction queued;
    bool side, up, low, running;
    int strike_ticks;
    GroundPose ground;
    RingZone zone;
    RingState state;
    int state_ticks, grab_ticks, evasion, assist_wait;
    GrappleTier whip_tier;
    float vx, vz, lift, launch_x, launch_z, land_x, land_z;
    RingZone land_zone;
    bool ducking, assisting;
    MoveId motion;
    int motion_ticks;
    int buffer;
    MatchCue cue;
    int cue_left;
    MoveId recent[RECENT_MOVES];
    int fired_up;
} Wrestler;

typedef enum { NO_FINISH, PINFALL, SUBMISSION } MatchFinish;
typedef enum { USED_FINISHER = 1, LANDED_REVERSAL = 2, WORE_DOWN_LIMB = 4 } MatchObjective;
typedef struct {
    int winner;
    MatchFinish finish;
    unsigned objectives[FIGHTERS];
} MatchResult;

typedef struct {
    float boundary;
    int pin_counts, count_ticks;
} MatchRules;

extern const MatchRules singles_rules;

typedef struct {
    FighterModel lineup[FIGHTERS];
    const MatchRules *rules;
} MatchConfig;

typedef struct {
    int owner, left;
    GrappleTier tier;
    bool rear, corner;
} Clinch;

typedef struct {
    int cover, ticks, width;
    bool attempted;
} Pin;

typedef struct {
    MatchConfig config;
    Wrestler wrestler[FIGHTERS];
    Clinch clinch;
    Pin pin;
    struct { int owner, ticks, escapes; BodyPart target; } hold;
    MatchResult result;
    unsigned frames;
} Match;

typedef struct { int first, last; } KickoutWindow;
typedef enum {
    MATCH_NO_EVENT = 0, MATCH_STRIKE = 1, MATCH_SLAM = 2, MATCH_COUNTER = 4,
    MATCH_KICKOUT = 8, MATCH_COUNT = 16, MATCH_BELL = 32
} MatchEvent;

void match_start(Match *match, MatchConfig config);
unsigned match_update(Match *match, const Input input[FIGHTERS]);
int match_damage(const Wrestler *w);
int match_condition(const Wrestler *w);
int match_scaled_wear(const Wrestler *attacker, const Move *move);
int match_scaled_gain(const Wrestler *attacker, const Move *move);
int match_knockdown_ticks(const Wrestler *victim, const Move *move);
int match_counter_start(const Match *match, int defender);
bool match_can_pin(const Match *match, int player);
bool match_counter_open(const Match *match, int defender);
bool match_attack_reaches(const Match *match, int attacker);
int match_hold_ticks(const Wrestler *wrestler);
KickoutWindow match_kickout_window(const Match *match);

MoveId match_presentation(FighterModel model, bool winner);
const char *match_state_hint(const Match *match, int player);
