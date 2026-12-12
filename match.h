#pragma once
#include <stdbool.h>
#include <stdint.h>

enum { FIGHTERS = 2, MATCH_HZ = 60, MOMENTUM_LIMIT = 100, WEAR_LIMIT = 100 };
enum { STRONG_GRAPPLE_HOLD = 22, ACTION_BUFFER_TICKS = 10, KICKOUT_MIN_TICKS = 14 };

typedef enum { VOLT_MODEL, ATLAS_MODEL, RELAMPAGO_MODEL, ROSTER_COUNT, REFEREE_MODEL = ROSTER_COUNT } FighterModel;
typedef enum { HEAD, ARMS, TORSO, LEGS, BODY_PARTS } BodyPart;
typedef enum { QUICK_GRAPPLE, STRONG_GRAPPLE, GRAPPLE_TIERS } GrappleTier;
typedef enum { GRAPPLE_BODY, GRAPPLE_ARM, GRAPPLE_LEG, GRAPPLE_TARGETS } GrappleTarget;
typedef enum { STANDING_MOVE, GRAPPLE_ENTRY, CLINCH_MOVE } MovePosition;
typedef enum {
    ANIM_JAB, ANIM_ELBOW, ANIM_AUTHORED_JAB, ANIM_REACH, ANIM_SNAP, ANIM_ARM,
    ANIM_SWEEP, ANIM_SLAM, ANIM_BREAKER, ANIM_FURNACE, ANIM_LIGHTNING, ANIM_COUNTER
} MoveAnimation;
typedef enum {
    NO_MOVE, VOLT_JAB, ATLAS_ELBOW, FLASH_JAB, QUICK_TIE_UP, STRONG_TIE_UP,
    SNAPDOWN, ARM_WRENCH, LEG_SWEEP, BODY_SLAM, SHOULDER_THROW, LEG_DROP,
    CIRCUIT_BREAKER, FURNACE_DROP, LIGHTNING_JAB, COUNTER_MOVE, MOVE_COUNT
} MoveId;

typedef struct {
    int contact, duration, reverse_from;
} MoveTiming;

typedef struct {
    BodyPart target;
    int wear, momentum, stagger, knockdown;
} MoveEffect;

typedef struct {
    const char *name;
    MoveAnimation animation;
    MovePosition position;
    GrappleTier tier;
    float reach;
    int cost;
    MoveTiming timing;
    MoveEffect effect;
} Move;

typedef struct {
    MoveId by_tier[GRAPPLE_TIERS][GRAPPLE_TARGETS];
} GrappleMoves;

typedef struct {
    MoveId strike, finisher;
    const GrappleMoves *grapples;
    GrappleTarget preferred_grapple;
    int strong_grapple_chance;
} WrestlerStyle;

extern const Move moves[MOVE_COUNT];
extern const WrestlerStyle wrestler_styles[ROSTER_COUNT];

typedef struct {
    float x, z;
    bool strike, grapple, grapple_released, grapple_held, reverse, pin, finish, reset;
} Input;

typedef enum { ACTION_NONE, ACTION_STRIKE, ACTION_GRAPPLE, ACTION_PIN, ACTION_FINISH } QueuedAction;
typedef enum { NO_CUE, REVERSED, MISSED_COUNTER, KICKED_OUT, LOST_GRIP } MatchCue;
typedef struct {
    float x, z, angle, step, walk;
    int momentum, wear[BODY_PARTS];
    int stagger, down, down_duration, recoil, charge;
    bool finisher_down;
    MoveId move;
    int age;
    QueuedAction queued;
    GrappleTarget target;
    int buffer;
    MatchCue cue;
    int cue_left;
} Wrestler;

typedef enum { NO_FINISH, PINFALL } MatchFinish;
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
bool match_can_pin(const Match *match, int player);
bool match_counter_open(const Match *match, int defender);
bool match_attack_reaches(const Match *match, int attacker);
int match_hold_ticks(const Wrestler *wrestler);
KickoutWindow match_kickout_window(const Match *match);
