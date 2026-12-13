#pragma once
#include "match.h"

typedef enum { EASY_CPU, STANDARD_CPU, HARD_CPU, CPU_LEVELS } CpuLevel;
typedef struct {
    uint32_t random;
    unsigned think_at;
    int grapple_ticks;
    int strike_ticks, run_ticks;
    float strike_z;
    int plan, plan_ticks, plan_cool, grab_hold;
    bool showboat, saw_down;
    int taunted;
} CpuOpponent;

void cpu_start(CpuOpponent *cpu, unsigned seed);
Input cpu_input(CpuOpponent *cpu, const Match *match, CpuLevel level);
// Plays the wrestler in the given slot; cpu_input plays slot 1.
Input cpu_input_for(CpuOpponent *cpu, const Match *match, CpuLevel level, int slot);
