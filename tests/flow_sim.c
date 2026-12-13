// Plays CPU-vs-CPU singles matches headlessly and reports how the match flows:
// length, exchanges, how often control changes hands, reversals and near falls.
// `make flow` fails when the averages leave the target ranges.
#include "match.h"
#include "opponent.h"
#include <stdio.h>
#include <stdlib.h>

enum { GAMES = 250, LIMIT_TICKS = 60 * 60 * 15 };

typedef struct {
    double seconds, hits, swings, reversals, kickouts, knockdowns, pins;
    int unfinished;
} Totals;

static void play(int game, Totals *t)
{
    Match m;
    match_start(&m, (MatchConfig){{game % ROSTER_COUNT, (game / ROSTER_COUNT) % ROSTER_COUNT}, &singles_rules});
    CpuOpponent cpu[FIGHTERS];
    cpu_start(&cpu[0], game * 7 + 1);
    cpu_start(&cpu[1], game * 13 + 5);
    int leader = -1, ticks = 0, hits = 0;
    for (; ticks < LIMIT_TICKS && m.result.winner < 0; ++ticks) {
        Input in[FIGHTERS];
        for (int i = 0; i < FIGHTERS; ++i) in[i] = cpu_input_for(&cpu[i], &m, STANDARD_CPU, i);
        int before[FIGHTERS], down[FIGHTERS], cover = m.pin.cover;
        for (int i = 0; i < FIGHTERS; ++i) { before[i] = match_damage(&m.wrestler[i]); down[i] = m.wrestler[i].down; }
        const unsigned events = match_update(&m, in);
        for (int i = 0; i < FIGHTERS; ++i) {
            if (match_damage(&m.wrestler[i]) > before[i]) ++hits;
            if (m.wrestler[i].down && !down[i]) ++t->knockdowns;
        }
        if (events & MATCH_COUNTER) ++t->reversals;
        if (events & MATCH_KICKOUT) ++t->kickouts;
        if (cover < 0 && m.pin.cover >= 0) ++t->pins;
        // Control is whoever holds more momentum; count each time it changes hands decisively.
        const int gap = m.wrestler[0].momentum - m.wrestler[1].momentum;
        const int ahead = gap > 15 ? 0 : gap < -15 ? 1 : leader;
        if (ahead != leader) { if (leader >= 0) ++t->swings; leader = ahead; }
    }
    if (m.result.winner < 0) ++t->unfinished;
    t->seconds += ticks / 60.0;
    t->hits += hits;
}

static bool check(const char *name, double value, double low, double high)
{
    const bool ok = value >= low && value <= high;
    printf("  %-24s %7.1f   target %g-%g %s\n", name, value, low, high, ok ? "" : "  <-- out of range");
    return ok;
}

int main(void)
{
    Totals t = {0};
    for (int g = 0; g < GAMES; ++g) play(g, &t);
    printf("Match flow over %d CPU matches (Standard):\n", GAMES);
    bool ok = true;
    ok &= check("match length (s)", t.seconds / GAMES, 120, 420);
    ok &= check("damaging moves", t.hits / GAMES, 35, 140);
    ok &= check("control changes", t.swings / GAMES, 4, 40);
    ok &= check("reversals", t.reversals / GAMES, 4, 40);
    ok &= check("knockdowns", t.knockdowns / GAMES, 5, 40);
    ok &= check("pin attempts", t.pins / GAMES, 2, 15);
    ok &= check("kickouts (near falls)", t.kickouts / GAMES, 1, 12);
    ok &= check("unfinished matches (%)", 100.0 * t.unfinished / GAMES, 0, 5);
    return ok ? 0 : 1;
}
