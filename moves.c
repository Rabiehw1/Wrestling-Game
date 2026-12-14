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
    [PUNCH] = {"Punch", ANIM_JAB, PAIR_NONE, {8, 22}, UPRIGHT},
    [GRAB] = {"Grapple", ANIM_REACH, PAIR_NONE, {9, 20}, UPRIGHT},

    // The remaining moves can only be chosen by the player holding a tie.
    [SNAPDOWN] = {"Snapdown", ANIM_RECORDED, PAIR_ScoopDrop, {65, 102}, ON_BACK},
    [ARM_WRENCH] = {"Arm wrench", ANIM_RECORDED, PAIR_ArmWrench, {16, 32}, UPRIGHT},
    [LEG_SWEEP] = {"Leg sweep", ANIM_RECORDED, PAIR_Trip, {58, 78}, ON_BACK},
    [BODY_SLAM] = {"Body slam", ANIM_RECORDED, PAIR_DrivingSlam, {70, 108}, ON_BACK},
    [SHOULDER_THROW] = {"Shoulder throw", ANIM_RECORDED, PAIR_HipToss, {63, 121}, ON_BACK},
    [LEG_DROP] = {"Leg trip", ANIM_RECORDED, PAIR_Sweep, {58, 78}, ON_BACK},
    [CIRCUIT_BREAKER] = {"Circuit Breaker", ANIM_RECORDED, PAIR_CircuitBreaker, {26, 48}, UPRIGHT},
    [FURNACE_DROP] = {"Furnace Drop", ANIM_RECORDED, PAIR_ScoopDrop, {65, 102}, ON_BACK},
    [LIGHTNING_JAB] = {"Lightning Jab", ANIM_RECORDED, PAIR_LightningJab, {22, 44}, UPRIGHT},
#include "build/move_defs.inc"
};
