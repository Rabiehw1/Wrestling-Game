#include "match.h"
#include <math.h>
#include <stddef.h>

enum { CLINCH_TICKS = 66, MISS_COUNTER_TICKS = 16, PIN_SETTLE_TICKS = 10 };
static const float body_spacing = .72f;
static const float pin_reach = 1.24f;

const MatchRules singles_rules = { .boundary = 2.80f, .pin_counts = 3, .count_ticks = 54 };

static float clampf(float value, float low, float high)
{
    return fmaxf(low, fminf(value, high));
}

static int clamp_int(int value, int low, int high)
{
    if (value < low) return low;
    return value > high ? high : value;
}

static bool within(const Wrestler *a, const Wrestler *b, float reach)
{
    const float x = b->x - a->x, z = b->z - a->z;
    return x*x + z*z <= reach*reach;
}

static bool standing(const Wrestler *w)
{
    return !w->down && !w->stagger;
}

static void face(Wrestler *w, const Wrestler *other)
{
    w->angle = atan2f(other->z - w->z, other->x - w->x);
}

static void move_to(Wrestler *w, float x, float z, const MatchRules *rules)
{
    w->x = clampf(x, -rules->boundary, rules->boundary);
    w->z = clampf(z, -rules->boundary, rules->boundary);
}

static void set_move(Wrestler *w, MoveId id)
{
    w->move = id;
    w->age = 0;
    w->charge = 0;
    w->recoil = 0;
    w->walk = 0;
}

static void set_cue(Wrestler *w, MatchCue cue)
{
    w->cue = cue;
    w->cue_left = 57;
}

void match_start(Match *match, MatchConfig config)
{
    *match = (Match){
        .config = config,
        .wrestler = {{.x = -1.35f}, {.x = 1.35f, .angle = 3.14159f}},
        .clinch = {.owner = -1},
        .pin = {.cover = -1},
        .result = {.winner = -1},
    };
}

int match_hold_ticks(const Wrestler *w)
{
    return STRONG_GRAPPLE_HOLD + w->wear[ARMS] / 13;
}

bool match_can_pin(const Match *match, int player)
{
    const Wrestler *w = &match->wrestler[player], *other = &match->wrestler[1-player];
    return match->clinch.owner < 0 && standing(w) && w->move == NO_MOVE && !w->charge &&
           other->down > 19 && other->down_duration - other->down >= PIN_SETTLE_TICKS &&
           within(w, other, pin_reach);
}

KickoutWindow match_kickout_window(const Match *match)
{
    const int first = match->config.rules->count_ticks * 2 / 3 - match->pin.width / 2;
    return (KickoutWindow){first, first + match->pin.width - 1};
}

static unsigned update_pin(Match *match, const Input input[FIGHTERS])
{
    Pin *pin = &match->pin;
    const MatchRules *rules = match->config.rules;
    const int defender = 1 - pin->cover;
    const int phase = pin->ticks % rules->count_ticks;
    if (phase == 0) pin->attempted = false;
    if (input[defender].grapple && !pin->attempted) {
        pin->attempted = true;
        const KickoutWindow window = match_kickout_window(match);
        if (phase >= window.first && phase <= window.last) {
            Wrestler *w = &match->wrestler[defender];
            w->down = 19;
            w->down_duration = 38;
            w->momentum = clamp_int(w->momentum + 12, 0, MOMENTUM_LIMIT);
            set_cue(w, KICKED_OUT);
            match->wrestler[pin->cover].stagger = 19;
            *pin = (Pin){.cover = -1};
            return MATCH_KICKOUT;
        }
    }
    ++pin->ticks;
    if (pin->ticks == rules->pin_counts * rules->count_ticks) {
        match->result.winner = pin->cover;
        match->result.finish = PINFALL;
        return MATCH_COUNT | MATCH_BELL;
    }
    return pin->ticks % rules->count_ticks == 0 ? MATCH_COUNT : MATCH_NO_EVENT;
}

static void begin_pin(Match *match, int player)
{
    const Wrestler *other = &match->wrestler[1-player];
    const int head_and_body = other->wear[HEAD] + other->wear[TORSO];
    const int limbs = other->wear[ARMS] + other->wear[LEGS];
    const int pressure = head_and_body / 10 + limbs / 20 + (other->finisher_down ? 12 : 0);
    match->pin = (Pin){
        .cover = player,
        .width = clamp_int(29 - pressure + other->momentum / 25, KICKOUT_MIN_TICKS, 32),
    };
    for (int i = 0; i < FIGHTERS; ++i) {
        Wrestler *w = &match->wrestler[i];
        set_move(w, NO_MOVE);
        w->queued = ACTION_NONE;
        w->buffer = 0;
        w->cue_left = 0;
    }
}

static GrappleTarget grapple_target(const Input *input)
{
    if (input->z > .40f) return GRAPPLE_LEG;
    if (fabsf(input->x) > .40f) return GRAPPLE_ARM;
    return GRAPPLE_BODY;
}

static void queue_action(Wrestler *w, const Input *input)
{
    if (w->buffer && --w->buffer == 0) w->queued = ACTION_NONE;
    QueuedAction action = ACTION_NONE;
    if (input->pin) action = ACTION_PIN;
    else if (input->finish) action = ACTION_FINISH;
    else if (input->grapple) action = ACTION_GRAPPLE;
    else if (input->strike) action = ACTION_STRIKE;
    if (action != ACTION_NONE) {
        w->queued = action;
        w->buffer = ACTION_BUFFER_TICKS;
        w->target = grapple_target(input);
    }
}

static void advance_wrestler(Wrestler *w, const Input *input)
{
    queue_action(w, input);
    if (w->move != NO_MOVE && ++w->age >= moves[w->move].timing.duration) set_move(w, NO_MOVE);
    if (w->stagger) --w->stagger;
    if (w->down) --w->down;
    if (w->recoil) --w->recoil;
    if (w->cue_left) --w->cue_left;
    w->walk *= .78f;
}

static void walk(Wrestler *w, const Input *input, const MatchRules *rules)
{
    const float magnitude_sq = input->x*input->x + input->z*input->z;
    if (magnitude_sq <= .12f*.12f) return;
    const float magnitude = sqrtf(magnitude_sq);
    const float pace = 1 - .0045f*w->wear[LEGS];
    const float speed = .048f*pace / fmaxf(1, magnitude);
    move_to(w, w->x + input->x*speed, w->z + input->z*speed, rules);
    w->walk = fminf(1.0f, magnitude);
    w->step += w->walk * .22f * pace;
    w->angle = atan2f(input->z, input->x);
    w->recoil = 0;
}

static void separate(Match *match)
{
    Wrestler *a = &match->wrestler[0], *b = &match->wrestler[1];
    if (match->clinch.owner >= 0 || a->down || b->down) return;
    float dx = b->x - a->x, dz = b->z - a->z;
    const float distance_sq = dx*dx + dz*dz;
    if (distance_sq >= body_spacing*body_spacing) return;
    const float distance = sqrtf(distance_sq);
    if (distance < .001f) {
        dx = 1;
        dz = 0;
    } else {
        dx /= distance;
        dz /= distance;
    }
    const float push = (body_spacing - distance) * .5f;
    move_to(a, a->x - dx*push, a->z - dz*push, match->config.rules);
    move_to(b, b->x + dx*push, b->z + dz*push, match->config.rules);
}

static float reach_for(const Wrestler *w, const Move *move)
{
    return move->reach - (move->position == GRAPPLE_ENTRY ? .0012f*w->wear[ARMS] : 0);
}

static bool can_connect(const Match *match, int player, const Move *move)
{
    const Wrestler *w = &match->wrestler[player], *other = &match->wrestler[1-player];
    if (other->down) return false;
    if (move->position == CLINCH_MOVE) return match->clinch.owner == player;
    if (match->clinch.owner >= 0 || !within(w, other, reach_for(w, move))) return false;
    const float x = other->x - w->x, z = other->z - w->z;
    return x*cosf(w->angle) + z*sinf(w->angle) >= .38f*sqrtf(x*x + z*z);
}

bool match_attack_reaches(const Match *match, int attacker)
{
    const MoveId move = match->wrestler[attacker].move;
    return moves[move].timing.contact > 0 && can_connect(match, attacker, &moves[move]);
}

static bool can_attempt_counter(const Wrestler *w)
{
    return standing(w) && w->move == NO_MOVE && !w->charge;
}

bool match_counter_open(const Match *match, int defender)
{
    const int attacker = 1 - defender;
    const Wrestler *other = &match->wrestler[attacker];
    const Move *move = &moves[other->move];
    return can_attempt_counter(&match->wrestler[defender]) && move->timing.contact > 0 &&
           other->age >= move->timing.reverse_from && other->age <= move->timing.contact &&
           match_attack_reaches(match, attacker);
}

static unsigned try_counter(Match *match, int defender)
{
    Wrestler *w = &match->wrestler[defender], *other = &match->wrestler[1-defender];
    if (!can_attempt_counter(w)) return MATCH_NO_EVENT;
    w->queued = ACTION_NONE;
    if (!match_counter_open(match, defender)) {
        w->stagger = MISS_COUNTER_TICKS;
        set_cue(w, MISSED_COUNTER);
        return MATCH_NO_EVENT;
    }
    match->clinch.owner = -1;
    set_move(other, NO_MOVE);
    other->stagger = 29;
    other->recoil = 29;
    other->queued = ACTION_NONE;
    face(w, other);
    set_move(w, COUNTER_MOVE);
    w->momentum = clamp_int(w->momentum + 20, 0, MOMENTUM_LIMIT);
    match->result.objectives[defender] |= LANDED_REVERSAL;
    set_cue(w, REVERSED);
    return MATCH_COUNTER;
}

static void start_aimed_move(Wrestler *w, const Wrestler *other, MoveId id)
{
    if (within(w, other, 1.85f)) face(w, other);
    set_move(w, id);
    w->momentum -= moves[id].cost;
}

static void choose_action(Match *match, int player, const Input *input)
{
    Wrestler *w = &match->wrestler[player], *other = &match->wrestler[1-player];
    if (!standing(w) || w->move != NO_MOVE) return;
    if (w->charge) {
        if (!input->grapple_held || input->grapple_released)
            start_aimed_move(w, other, QUICK_TIE_UP);
        else if (++w->charge >= match_hold_ticks(w))
            start_aimed_move(w, other, STRONG_TIE_UP);
        return;
    }
    const QueuedAction action = w->queued;
    w->queued = ACTION_NONE;
    w->buffer = 0;
    const WrestlerStyle *style = &wrestler_styles[match->config.lineup[player]];
    if (match->clinch.owner >= 0) {
        if (match->clinch.owner == player && action == ACTION_STRIKE) {
            const MoveId move = style->grapples->by_tier[match->clinch.tier][w->target];
            start_aimed_move(w, other, move);
        }
        return;
    }
    switch (action) {
    case ACTION_PIN:
        if (match_can_pin(match, player)) begin_pin(match, player);
        break;
    case ACTION_FINISH:
        if (!other->down && w->momentum >= moves[style->finisher].cost &&
            within(w, other, moves[style->finisher].reach))
            start_aimed_move(w, other, style->finisher);
        break;
    case ACTION_GRAPPLE:
        if (other->down || !within(w, other, moves[STRONG_TIE_UP].reach)) break;
        if (input->grapple_held && !input->grapple_released) {
            face(w, other);
            w->walk = 0;
            w->charge = 1;
        } else {
            start_aimed_move(w, other, QUICK_TIE_UP);
        }
        break;
    case ACTION_STRIKE:
        start_aimed_move(w, other, style->strike);
        break;
    case ACTION_NONE:
        break;
    }
}

static void establish_clinch(Match *match, int player, GrappleTier tier)
{
    Wrestler *w = &match->wrestler[player], *other = &match->wrestler[1-player];
    set_move(w, NO_MOVE);
    set_move(other, NO_MOVE);
    other->queued = ACTION_NONE;
    other->stagger = 0;
    face(w, other);
    face(other, w);
    match->clinch = (Clinch){
        .owner = player,
        .left = CLINCH_TICKS + (tier == STRONG_GRAPPLE ? 10 : 0) - w->wear[ARMS]/3,
        .tier = tier,
    };
}

static unsigned apply_hit(Match *match, int player, const Move *move)
{
    Wrestler *w = &match->wrestler[player], *other = &match->wrestler[1-player];
    const MoveEffect effect = move->effect;
    const bool finisher = move->cost > 0;
    other->wear[effect.target] = clamp_int(other->wear[effect.target] + effect.wear, 0, WEAR_LIMIT);
    w->momentum = clamp_int(w->momentum + effect.momentum, 0, MOMENTUM_LIMIT);
    if (finisher) match->result.objectives[player] |= USED_FINISHER;
    if ((effect.target == ARMS || effect.target == LEGS) && other->wear[effect.target] >= 35)
        match->result.objectives[player] |= WORE_DOWN_LIMB;
    const bool down = effect.knockdown > 0 || other->wear[effect.target] == WEAR_LIMIT;
    set_move(other, NO_MOVE);
    other->queued = ACTION_NONE;
    face(other, w);
    other->stagger = down ? 0 : effect.stagger + other->wear[HEAD]/25;
    other->recoil = down ? 0 : other->stagger + 12;
    other->down = other->down_duration = down ? (effect.knockdown ? effect.knockdown : 58) : 0;
    other->finisher_down = down && finisher;
    match->clinch.owner = -1;
    return down || finisher ? MATCH_SLAM : MATCH_STRIKE;
}

static unsigned resolve_contact(Match *match)
{
    const Move *contact[FIGHTERS] = {NULL, NULL};
    for (int i = 0; i < FIGHTERS; ++i) {
        const Wrestler *w = &match->wrestler[i];
        const Move *move = &moves[w->move];
        if (move->timing.contact > 0 && w->age == move->timing.contact && can_connect(match, i, move))
            contact[i] = move;
    }
    // Simultaneous strikes trade. A strike beats a grab that reaches on the same tick.
    if (contact[0] && contact[1]) {
        if (contact[0]->position == GRAPPLE_ENTRY && contact[1]->position == GRAPPLE_ENTRY) {
            for (int i = 0; i < FIGHTERS; ++i) {
                set_move(&match->wrestler[i], NO_MOVE);
                match->wrestler[i].stagger = 12;
                set_cue(&match->wrestler[i], LOST_GRIP);
            }
            return MATCH_NO_EVENT;
        }
        for (int i = 0; i < FIGHTERS; ++i)
            if (contact[i]->position == GRAPPLE_ENTRY) contact[i] = NULL;
    }
    unsigned events = MATCH_NO_EVENT;
    for (int i = 0; i < FIGHTERS; ++i) {
        if (!contact[i]) continue;
        if (contact[i]->position == GRAPPLE_ENTRY)
            establish_clinch(match, i, contact[i]->tier);
        else
            events |= apply_hit(match, i, contact[i]);
    }
    return events;
}

unsigned match_update(Match *match, const Input input[FIGHTERS])
{
    if (input[0].reset || input[1].reset) {
        match_start(match, match->config);
        return MATCH_BELL;
    }
    if (match->result.winner >= 0) return MATCH_NO_EVENT;
    ++match->frames;
    if (match->pin.cover >= 0) return update_pin(match, input);
    unsigned events = MATCH_NO_EVENT;
    for (int i = 0; i < FIGHTERS; ++i) advance_wrestler(&match->wrestler[i], &input[i]);
    for (int i = 0; i < FIGHTERS; ++i)
        if (input[i].reverse) events |= try_counter(match, i);
    for (int i = 0; i < FIGHTERS; ++i) {
        choose_action(match, i, &input[i]);
        if (match->pin.cover >= 0) return events;
        Wrestler *w = &match->wrestler[i];
        if (match->clinch.owner < 0 && standing(w) && w->move == NO_MOVE && !w->charge)
            walk(w, &input[i], match->config.rules);
    }
    separate(match);
    events |= resolve_contact(match);
    const int owner = match->clinch.owner;
    if (owner >= 0 && match->wrestler[owner].move == NO_MOVE && --match->clinch.left <= 0) {
        match->clinch.owner = -1;
        set_cue(&match->wrestler[owner], LOST_GRIP);
    }
    return events;
}
