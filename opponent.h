#pragma once
#include "match.h"

typedef enum { EASY_CPU, STANDARD_CPU, HARD_CPU, CPU_LEVELS } CpuLevel;
typedef struct {
    uint32_t random;
    unsigned think_at;
    int grapple_ticks;
} CpuOpponent;

void cpu_start(CpuOpponent *cpu, unsigned seed);
Input cpu_input(CpuOpponent *cpu, const Match *match, CpuLevel level);
