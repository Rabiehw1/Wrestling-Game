#pragma once
#include <stdbool.h>

enum { FIGHTERS = 2 };
typedef enum { NO_MOVE, STRIKE_MOVE, GRAPPLE_MOVE } WrestlerMove;
typedef struct { float x, z; bool strike, grapple, pin, reset; } Input;
typedef struct {
    float x, z, angle, step, walk;
    int energy, recovery, swing;
    WrestlerMove move;
} Wrestler;
typedef struct {
    Wrestler wrestler[FIGHTERS];
    int pinning, pin_frames, winner, frames;
} Match;

void match_reset(Match *match);
void match_update(Match *match, const Input input[FIGHTERS]);
