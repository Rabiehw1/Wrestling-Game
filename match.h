#pragma once
#include <stdbool.h>

enum { FIGHTERS = 2 };
enum { RELAMPAGO_JAB_TICKS = 38, RELAMPAGO_JAB_CONTACT_TICK = 9, RELAMPAGO_RECOIL_TICKS = 88 };
typedef enum { NO_MOVE, STRIKE_MOVE, GRAPPLE_MOVE } WrestlerMove;
typedef struct { float x, z; bool strike, grapple, pin, reset; } Input;
typedef struct {
    float x, z, angle, step, walk;
    int energy, recovery, swing, recoil;
    unsigned queued_actions, action_ticks;
    WrestlerMove move;
    bool authored_motion;
} Wrestler;
typedef struct {
    Wrestler wrestler[FIGHTERS];
    int pinning, pin_frames, winner, frames;
} Match;

void match_reset(Match *match);
void match_update(Match *match, const Input input[FIGHTERS]);
