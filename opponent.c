#include "opponent.h"
#include <math.h>

enum { CPU_SLOT = 1 };

typedef struct {
    int decision_ticks, reaction_ticks, counter_chance, escape_chance;
} CpuTuning;

static const CpuTuning tuning[CPU_LEVELS] = {
    [EASY_CPU] = {.decision_ticks = 35, .reaction_ticks = 13, .counter_chance = 18, .escape_chance = 35},
    [STANDARD_CPU] = {.decision_ticks = 22, .reaction_ticks = 8, .counter_chance = 33, .escape_chance = 49},
    [HARD_CPU] = {.decision_ticks = 12, .reaction_ticks = 4, .counter_chance = 57, .escape_chance = 63},
};

void cpu_start(CpuOpponent *cpu, unsigned seed)
{
    *cpu = (CpuOpponent){.random = seed ? seed : 1};
}

static int roll(CpuOpponent *cpu, int limit)
{
    uint32_t value = cpu->random;
    value ^= value << 13;
    value ^= value >> 17;
    value ^= value << 5;
    cpu->random = value;
    return (int)(value % (uint32_t)limit);
}

Input cpu_input(CpuOpponent *cpu, const Match *match, CpuLevel level)
{
    const Wrestler *self = &match->wrestler[CPU_SLOT], *other = &match->wrestler[0];
    const WrestlerStyle *style = &wrestler_styles[match->config.lineup[CPU_SLOT]];
    const CpuTuning *settings = &tuning[level];
    if (match->pin.cover >= 0) {
        cpu->grapple_ticks = 0;
        if (match->pin.cover == CPU_SLOT) return (Input){0};
        const int at = match->pin.ticks - match->config.rules->count_ticks;
        const KickoutWindow window = match_kickout_window(match);
        const int chance = settings->escape_chance + (match->pin.width-KICKOUT_MIN_TICKS)*2 -
                           (self->finisher_down ? 18 : 0);
        if (at == (window.first + window.last)/2 && roll(cpu, 100) < chance)
            return (Input){.strike = true};
        return (Input){0};
    }
    if (match->hold.owner>=0) {
        if (match->hold.owner==CPU_SLOT) return (Input){0};
        return (Input){.strike=match->hold.ticks%(24-level*6)==0,
                       .x=self->x>0?.65f:-.65f};
    }
    // Leave room for the player to move off the bell.
    if (match->frames<settings->decision_ticks+24u && !other->move) return (Input){0};
    if (cpu->grapple_ticks) {
        --cpu->grapple_ticks;
        if (cpu->grapple_ticks && self->charge) return (Input){.grapple_held = true};
        cpu->grapple_ticks = 0;
        return (Input){.grapple_released = true};
    }
    const Move *incoming = &moves[other->move];
    const int earliest = incoming->timing.reverse_from + settings->reaction_ticks;
    // The simulation advances the move by a tick before resolving the input.
    if (match_counter_open(match, CPU_SLOT) && other->age == earliest &&
        other->age < incoming->timing.contact && roll(cpu, 100) < settings->counter_chance)
        return (Input){.reverse = true};
    if (self->stagger || self->down || self->move != NO_MOVE) return (Input){0};
    if (self->state==CORNERED && self->state_ticks==175)
        return (Input){.counter=roll(cpu,100)<settings->counter_chance};
    if (self->zone!=MAT) return (Input){.cross=true};
    if (match->clinch.owner >= 0) {
        if (match->clinch.owner == CPU_SLOT && match->clinch.left < 46 - settings->reaction_ticks) {
            if (!match->clinch.corner && roll(cpu,100)<17)
                return (Input){.whip=true,.x=other->x>0?1:-1,.z=roll(cpu,2)};
            const GrappleTarget part = roll(cpu, 100) < 65 ? style->preferred_grapple : (GrappleTarget)roll(cpu, GRAPPLE_TARGETS);
            const bool grab=roll(cpu,100)<45;
            return (Input){.strike=!grab, .grapple=grab, .x=part==GRAPPLE_ARM,
                           .z=part==GRAPPLE_LEG?1:part==GRAPPLE_BODY && roll(cpu,2)?-1:0};
        }
        return (Input){0};
    }
    if ((other->finisher_down || match_damage(other)>=85) && match_can_pin(match, CPU_SLOT)) return (Input){.pin = true};
    const float dx = other->x - self->x, dz = other->z - self->z;
    const float distance = sqrtf(dx*dx + dz*dz);
    if (other->state==RETURNING && distance<1.6f)
        return (Input){.grapple=true};
    if (other->zone==FLOOR_ZONE && fmaxf(fabsf(self->x),fabsf(self->z))>2.60f)
        return (Input){.strike=true};
    if (other->zone==APRON_EDGE && distance<1.65f)
        return (Input){.grapple=true};
    if (other->zone==PERCHED && distance<1.50f)
        return (Input){.x=-dx/fmaxf(.01f,distance),.z=-dz/fmaxf(.01f,distance)};
    if (other->down && other->ground!=SUPINE && distance<1.15f)
        return (Input){.change=true};
    if (distance > (other->down ? .98f : 1.00f))
        return (Input){.x = dx/distance, .z = dz/distance};
    if (other->down || match->frames < cpu->think_at) return (Input){0};
    cpu->think_at = match->frames + settings->decision_ticks + roll(cpu, 17);
    const Move *finisher = &moves[style->finisher];
    if (self->momentum >= finisher->cost && distance <= finisher->reach)
        return (Input){.finish = true};
    if (roll(cpu, 100) < 52) {
        const bool strong = roll(cpu, 100) < style->strong_grapple_chance;
        cpu->grapple_ticks = strong ? match_hold_ticks(self) + 2 : 2;
        return (Input){.grapple = true, .grapple_held = true};
    }
    return (Input){.strike = true};
}
