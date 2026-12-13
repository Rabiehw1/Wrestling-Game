#include "opponent.h"
#include <math.h>


typedef struct {
    int decision_ticks, reaction_ticks, counter_chance, escape_chance;
} CpuTuning;

static const CpuTuning tuning[CPU_LEVELS] = {
    [EASY_CPU] = {.decision_ticks = 35, .reaction_ticks = 13, .counter_chance = 18, .escape_chance = 35},
    [STANDARD_CPU] = {.decision_ticks = 22, .reaction_ticks = 8, .counter_chance = 33, .escape_chance = 49},
    [HARD_CPU] = {.decision_ticks = 12, .reaction_ticks = 4, .counter_chance = 57, .escape_chance = 63},
};

static int settings_counter(CpuLevel level);

void cpu_start(CpuOpponent *cpu, unsigned seed)
{
    *cpu = (CpuOpponent){.random = seed ? seed : 1};
}

static int settings_counter(CpuLevel level)
{
    return tuning[level].counter_chance;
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
    return cpu_input_for(cpu, match, level, 1);
}

// Where the match stands for this wrestler: early feeling-out, the middle, or the closing stretch.
typedef enum { OPENING, MIDDLE, CLOSING } MatchPhase;

static MatchPhase phase_of(const Match *match, const Wrestler *self, const Wrestler *other)
{
    const int worn = match_condition(self) > match_condition(other) ? match_condition(self) : match_condition(other);
    if (worn >= 45 || self->momentum >= HOT_MOMENTUM) return CLOSING;
    if (worn >= 18 || match->frames > 60u * 45) return MIDDLE;
    return OPENING;
}

Input cpu_input_for(CpuOpponent *cpu, const Match *match, CpuLevel level, int slot)
{
    const int CPU_SLOT = slot;
    const Wrestler *self = &match->wrestler[CPU_SLOT], *other = &match->wrestler[1-slot];
    const WrestlerStyle *style = &wrestler_styles[match->config.lineup[CPU_SLOT]];
    const MatchPhase phase = phase_of(match, self, other);
    // Momentum and the opponent's state shape how often the CPU reverses.
    const int counter_chance = settings_counter(level) + (self->momentum - other->momentum) / 4 +
                               (self->fired_up ? 20 : 0) - match_condition(self) / 4;
    const CpuTuning *settings = &tuning[level];
    if (match->pin.cover >= 0) {
        cpu->grapple_ticks = cpu->strike_ticks = cpu->run_ticks = 0;
        if (match->pin.cover == CPU_SLOT) return (Input){0};
        const int at = match->pin.ticks - match->config.rules->count_ticks;
        const KickoutWindow window = match_kickout_window(match);
        const int chance = settings->escape_chance + 25 + (match->pin.width-KICKOUT_MIN_TICKS)*2 -
                           (self->finisher_down ? 25 : 0) - match_condition(self) / 3;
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
    const int earliest = match_counter_start(match, CPU_SLOT) + settings->reaction_ticks / 2;
    // The simulation advances the move by a tick before resolving the input.
    if (match_counter_open(match, CPU_SLOT) && other->age == earliest &&
        other->age < incoming->timing.contact && roll(cpu, 100) < counter_chance)
        return (Input){.reverse = true};
    if (self->stagger || self->down || self->move != NO_MOVE || match->clinch.owner >= 0) cpu->strike_ticks = cpu->run_ticks = 0;
    if (self->stagger || self->down || self->move != NO_MOVE) return (Input){0};
    // Keep holding B until the strong strike comes out.
    if (cpu->strike_ticks) {
        --cpu->strike_ticks;
        if (!cpu->strike_ticks) return (Input){0};
        return (Input){.strike_held = true, .z = cpu->strike_ticks == 1 ? cpu->strike_z : 0};
    }
    if (self->state==CORNERED && self->state_ticks==175)
        return (Input){.counter=roll(cpu,100)<counter_chance};
    if (self->zone!=MAT) return (Input){.cross=true};
    if (match->clinch.owner >= 0) {
        if (match->clinch.owner == CPU_SLOT && match->clinch.left < 46 - settings->reaction_ticks) {
            if (!match->clinch.corner && roll(cpu,100)<17)
                return (Input){.whip=true,.x=other->x>0?1:-1,.z=roll(cpu,2)};
            // Some ties go around to the back, where the rear grapples are.
            if (!match->clinch.rear && roll(cpu,100)<15) return (Input){.change=true};
            const GrappleTarget part = roll(cpu, 100) < (phase == OPENING ? 45 : 75) ? style->preferred_grapple
                                                                                 : (GrappleTarget)roll(cpu, GRAPPLE_TARGETS);
            const bool grab=roll(cpu,100)<45;
            return (Input){.strike=!grab, .grapple=grab, .x=part==GRAPPLE_ARM,
                           .z=part==GRAPPLE_LEG?1:part==GRAPPLE_BODY && roll(cpu,2)?-1:0};
        }
        return (Input){0};
    }
    const float dx = other->x - self->x, dz = other->z - self->z;
    const float distance = sqrtf(dx*dx + dz*dz);
    if (cpu->run_ticks) {
        // A run ends in a strike, a running A+B, or a running grab, whichever fits the target.
        if (--cpu->run_ticks == 0 || self->zone != MAT || other->zone != MAT) cpu->run_ticks = 0;
        else if (distance < (other->down ? 1.05f : 1.25f)) {
            cpu->run_ticks = 0;
            const int pick = roll(cpu, 100);
            const bool aim = roll(cpu, 2);
            return (Input){.run = true, .strike = other->down || pick < 70, .grapple = !other->down && pick >= 45,
                           .x = aim ? dx/distance : 0, .z = aim ? dz/distance : 0};
        } else return (Input){.run = true, .x = dx/distance, .z = dz/distance};
    }
    // Cover after a big move or once the opponent is worn; an early cover is only a probe.
    if (match_can_pin(match, CPU_SLOT) &&
        (other->finisher_down || match_condition(other) >= 30 ||
         (other->down_duration >= 90 && roll(cpu, 100) < 30)))
        return (Input){.pin = true};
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
    // Fight the opponent's tie-up attempt as it lands.
    if ((other->move == QUICK_TIE_UP || other->move == STRONG_TIE_UP) &&
        other->age + 2 == moves[other->move].timing.contact && roll(cpu, 100) < 40 + (int)level * 15)
        return (Input){.grapple = true};
    if (other->down && other->down < 24) return (Input){0};
    if (match->frames >= cpu->think_at && distance > 2.2f && distance < 4.5f && self->zone == MAT &&
        other->zone == MAT && other->state == FREE && roll(cpu, 100) < 20) {
        cpu->think_at = match->frames + settings->decision_ticks;
        cpu->run_ticks = 75;
        return (Input){.run = true, .x = dx/distance, .z = dz/distance};
    }
    // Play to the crowd now and then while the opponent is out of reach,
    // Below a full meter, so a taunt never spends the Momentum saved for the finisher.
    if (match->frames >= cpu->think_at && !other->down && distance > 1.7f && phase != OPENING &&
        self->momentum < 70 && roll(cpu, 100) < 20) {
        cpu->think_at = match->frames + settings->decision_ticks * 2;
        return (Input){.gesture = 1 + roll(cpu, 3)};
    }
    // From just outside arm's reach, sometimes throw the long leg strike instead of stepping in.
    if (match->frames >= cpu->think_at && !other->down && distance > 1.12f && distance < 1.40f &&
        roll(cpu, 100) < 30) {
        cpu->think_at = match->frames + settings->decision_ticks + roll(cpu, 17);
        return (Input){.strike = true, .x = roll(cpu, 2) ? (roll(cpu, 2) ? .6f : -.6f) : 0};
    }
    if (distance > (other->down ? .98f : 1.00f))
        return (Input){.x = dx/distance, .z = dz/distance};
    if (match->frames < cpu->think_at) return (Input){0};
    if (other->down) {
        // Follow up on a downed opponent with a ground attack, or let them up and taunt when well ahead.
        cpu->think_at = match->frames + settings->decision_ticks * 2 + roll(cpu, 30);
        if (phase == CLOSING && self->momentum >= 70 && roll(cpu, 100) < 25)
            return (Input){.finish = true};
        return roll(cpu, 100) < 55 ? (Input){.strike = true} : (Input){.grapple = true};
    }
    cpu->think_at = match->frames + settings->decision_ticks + roll(cpu, 17) + (phase == OPENING ? 10 : 0);
    const Move *finisher = &moves[style->finisher];
    if (self->momentum >= finisher->cost && distance <= finisher->reach && phase == CLOSING &&
        (match_condition(other) >= 18 || roll(cpu, 100) < 15))
        return (Input){.finish = true};
    const int grapple_chance = phase == OPENING ? 40 : phase == MIDDLE ? 55 : 62;
    if (roll(cpu, 100) < grapple_chance) {
        const int strong_bias = phase == OPENING ? -25 : phase == CLOSING ? 20 : 0;
        const bool strong = roll(cpu, 100) < style->strong_grapple_chance + strong_bias;
        cpu->grapple_ticks = strong ? match_hold_ticks(self) + 2 : 2;
        return (Input){.grapple = true, .grapple_held = true};
    }
    // Anything bigger than a jab gets a moment of set-up before the next decision.
    const int pick = roll(cpu, 100);
    if (pick < 30) cpu->think_at += settings->decision_ticks / 2;
    if (pick < 6) {
        cpu->strike_ticks = STRONG_STRIKE_HOLD;
        cpu->strike_z = roll(cpu, 2) ? .6f : 0;
        return (Input){.strike = true, .strike_held = true};
    }
    if (pick < 12) return (Input){.strike = true, .grapple = true};
    return (Input){.strike = true, .x = pick < 30 ? (roll(cpu, 2) ? .6f : -.6f) : 0};
}
