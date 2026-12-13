#include "match.h"
#include <stddef.h>

#include "build/move_sets.inc"

const MoveBinding *move_binding(int slot)
{
    return slot > 0 && slot <= REQUIRED_SLOTS ? &bindings[slot] : NULL;
}

const MoveAssignment *move_assignment(MoveSetId set, int slot)
{
    return (unsigned)set < SET_COUNT && move_binding(slot) ? &sets[set][slot] : NULL;
}

int move_slot(MoveContext context, MoveCommand command)
{
    for (int i = 1; i <= REQUIRED_SLOTS; ++i)
        if (bindings[i].context == context && bindings[i].command == command) return i;
    return 0;
}

MoveId wrestler_move(FighterModel model, MoveContext context, MoveCommand command)
{
    if ((unsigned)model >= ROSTER_COUNT) return NO_MOVE;
    const MoveAssignment *entry = move_assignment(wrestler_styles[model].set, move_slot(context, command));
    return entry ? entry->move : NO_MOVE;
}

const PairDef pair_defs[PAIR_COUNT] = {
#define PAIR(name, ...) [PAIR_##name] = {__VA_ARGS__},
#include "assets/pairs.inc"
#undef PAIR
};

const Move moves[MOVE_COUNT] = {
#include "build/move_defs.inc"
    [VOLT_JAB] = {
        .name = "Dockside jab", .animation = ANIM_JAB, .reach = 1.28f,
        .timing = { .contact = 12, .duration = 23, .reverse_from = 3 },
        .effect = { .target = HEAD, .wear = 9, .momentum = 10, .stagger = 13 },
    },
    [ATLAS_ELBOW] = {
        .name = "Kiln elbow", .animation = ANIM_ELBOW, .reach = 1.14f,
        .timing = { .contact = 15, .duration = 29, .reverse_from = 4 },
        .effect = { .target = TORSO, .wear = 12, .momentum = 12, .stagger = 17 },
    },
    [FLASH_JAB] = {
        .name = "Flash jab", .animation = ANIM_AUTHORED_JAB, .reach = 1.30f,
        .timing = { .contact = 12, .duration = 29, .reverse_from = 3 },
        .effect = { .target = HEAD, .wear = 8, .momentum = 10, .stagger = 12 },
    },
    [QUICK_TIE_UP] = {
        .name = "Quick grapple", .animation = ANIM_REACH, .position = GRAPPLE_ENTRY,
        .tier = QUICK_GRAPPLE, .reach = 1.11f,
        .timing = { .contact = 16, .duration = 25, .reverse_from = 5 },
    },
    [STRONG_TIE_UP] = {
        .name = "Strong grapple", .animation = ANIM_REACH, .position = GRAPPLE_ENTRY,
        .tier = STRONG_GRAPPLE, .reach = 1.18f,
        .timing = { .contact = 22, .duration = 35, .reverse_from = 5 },
    },
    [SNAPDOWN] = {
        .pair = PAIR_ScoopDrop, .name = "Snapdown", .animation = ANIM_SNAP, .position = CLINCH_MOVE,
        .timing = { .contact = 65, .duration = 102, .reverse_from = 5 },
        .effect = { .target = TORSO, .wear = 15, .momentum = 16, .knockdown = 72 },
    },
    [ARM_WRENCH] = {
        .name = "Arm wrench", .animation = ANIM_ARM, .position = CLINCH_MOVE,
        .timing = { .contact = 16, .duration = 32, .reverse_from = 5 },
        .effect = { .target = ARMS, .wear = 19, .momentum = 15, .stagger = 20 },
    },
    [LEG_SWEEP] = {
        .pair = PAIR_Trip, .name = "Leg sweep", .animation = ANIM_SWEEP, .position = CLINCH_MOVE,
        .timing = { .contact = 58, .duration = 78, .reverse_from = 5 },
        .effect = { .target = LEGS, .wear = 18, .momentum = 16, .knockdown = 69 },
    },
    [BODY_SLAM] = {
        .pair = PAIR_DrivingSlam, .name = "Body slam", .animation = ANIM_SLAM, .position = CLINCH_MOVE,
        .tier = STRONG_GRAPPLE,
        .timing = { .contact = 70, .duration = 108, .reverse_from = 6 },
        .effect = { .target = TORSO, .wear = 26, .momentum = 24, .knockdown = 98 },
    },
    [SHOULDER_THROW] = {
        .pair = PAIR_HipToss, .name = "Shoulder throw", .animation = ANIM_ARM, .position = CLINCH_MOVE,
        .tier = STRONG_GRAPPLE,
        .timing = { .contact = 63, .duration = 121, .reverse_from = 6 },
        .effect = { .target = ARMS, .wear = 28, .momentum = 21, .knockdown = 88 },
    },
    [LEG_DROP] = {
        .pair = PAIR_Sweep, .name = "Leg trip", .animation = ANIM_SWEEP, .position = CLINCH_MOVE,
        .tier = STRONG_GRAPPLE,
        .timing = { .contact = 58, .duration = 78, .reverse_from = 6 },
        .effect = { .target = LEGS, .wear = 27, .momentum = 22, .knockdown = 92 },
    },
    [CIRCUIT_BREAKER] = {
        .name = "Circuit Breaker", .animation = ANIM_BREAKER, .reach = 1.33f, .cost = 70,
        .timing = { .contact = 26, .duration = 48, .reverse_from = 6 },
        .effect = { .target = HEAD, .wear = 38, .knockdown = 126 },
    },
    [FURNACE_DROP] = {
        .name = "Furnace Drop", .animation = ANIM_FURNACE, .reach = 1.13f, .cost = 70,
        .timing = { .contact = 29, .duration = 55, .reverse_from = 7 },
        .effect = { .target = TORSO, .wear = 44, .knockdown = 142 },
    },
    [LIGHTNING_JAB] = {
        .name = "Lightning Jab", .animation = ANIM_LIGHTNING, .reach = 1.38f, .cost = 70,
        .timing = { .contact = 22, .duration = 44, .reverse_from = 5 },
        .effect = { .target = HEAD, .wear = 34, .knockdown = 119 },
    },
    [COUNTER_MOVE] = {
        .name = "Reversal", .animation = ANIM_COUNTER, .timing = { .duration = 13 },
    },
};
