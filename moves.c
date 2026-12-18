#include "match.h"

#include "build/move_sets.inc"

MoveId wrestler_move(FighterModel model, MoveContext context, MoveCommand command)
{
    if ((unsigned)model >= ROSTER_COUNT || (unsigned)context >= CTX_COUNT ||
        (unsigned)command >= CMD_COUNT) return NO_MOVE;
    return sets[model][context][command];
}

const PairDef pair_defs[PAIR_COUNT] = {
#define PAIR(name, ...) [PAIR_##name] = {__VA_ARGS__},
#include "assets/pairs.inc"
#undef PAIR
};

const Move moves[MOVE_COUNT] = {
    [PUNCH] = {"Punch", ANIM_JAB, PAIR_NONE, {8, 22}, UPRIGHT, 0},
    [GRAB] = {"Grapple", ANIM_REACH, PAIR_NONE, {9, 20}, UPRIGHT, 0},

    // The remaining moves can only be chosen by the player holding a tie.
#include "build/move_defs.inc"
};
