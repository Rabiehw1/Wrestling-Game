#include "match.h"
#include "motion.h"
#include <math.h>

static const float boundary = 2.80f;
static const float spacing = .76f;
static const float punch_reach = 1.08f;
static const float grab_reach = 1.04f;

static float limit(float value, float bound)
{
    return fmaxf(-bound, fminf(value, bound));
}

static void place(Wrestler *w, float x, float z)
{
    w->x = limit(x, boundary);
    w->z = limit(z, boundary);
}

static void face(Wrestler *w, const Wrestler *other)
{
    w->angle = atan2f(other->z - w->z, other->x - w->x);
}

static void start_motion(Wrestler *w, MoveId move)
{
    w->move = move;
    w->age = w->recoil = 0;
    w->held = false;
    w->walk = 0;
}

void match_start(Match *m, const FighterModel lineup[FIGHTERS])
{
    *m = (Match){
        .lineup = {lineup[0], lineup[1]},
        .wrestler = {{.x = -1.35f}, {.x = 1.35f, .angle = 3.14159265f}},
        .clinch = {.owner = -1},
    };
}

static void walk(Wrestler *w, const Input *in, FighterModel model)
{
    const float length = sqrtf(in->x * in->x + in->z * in->z);
    if (length < .01f) {
        w->walk *= .72f;
        return;
    }
    // Full input covers one authored stride per 24 Hz walking cycle.
    const Rig *rig = &rigs[model];
    const float full_step = rig->stride * 24.f / (MATCH_HZ * (rig->solo[CLIP_WALK].count - 1));
    const float step = full_step / fmaxf(1, length);
    const float x = w->x, z = w->z;
    place(w, x + in->x * step, z + in->z * step);
    w->angle = atan2f(in->z, in->x);
    const float traveled = hypotf(w->x - x, w->z - z);
    w->walk = fminf(1, traveled / full_step);
    w->step += traveled;
    if (w->step >= rig->stride) w->step -= rig->stride;
}

// Keep the two bodies apart, even when one is against the ropes.
static void separate(Match *m, float minimum)
{
    Wrestler *a = &m->wrestler[0], *b = &m->wrestler[1];
    const float dx = b->x - a->x, dz = b->z - a->z;
    const float distance = sqrtf(dx * dx + dz * dz);
    if (distance >= minimum) return;
    const float x = distance > .001f ? dx / distance : 1;
    const float z = distance > .001f ? dz / distance : 0;
    const float half = minimum * .5f;
    const float mx = limit((a->x + b->x) * .5f, boundary - fabsf(x) * half);
    const float mz = limit((a->z + b->z) * .5f, boundary - fabsf(z) * half);
    place(a, mx - x * half, mz - z * half);
    place(b, mx + x * half, mz + z * half);
}

static MoveContext grip_context(const Clinch *g)
{
    if (g->corner) {
        if (g->rear) return g->strong ? CTX_CORNER_REAR_STRONG : CTX_CORNER_REAR_QUICK;
        return g->strong ? CTX_CORNER_FRONT_STRONG : CTX_CORNER_FRONT_QUICK;
    }
    if (g->rear) return g->strong ? CTX_REAR_STRONG : CTX_REAR_QUICK;
    return g->strong ? CTX_FRONT_STRONG : CTX_FRONT_QUICK;
}

// The display and the input handler use the same wrestler-specific lookup.
MoveId clinch_choice(const Match *m, const Input *in, bool use_a)
{
    const Clinch *g = &m->clinch;
    if (g->owner < 0) return NO_MOVE;
    MoveCommand command = use_a ? CMD_A : CMD_B;
    if (!g->corner && (in->x != 0 || in->z != 0)) {
        if (g->rear) command = use_a ? CMD_DIR_A : CMD_DIR_B;
        else if (in->z < 0) command = use_a ? CMD_UP_A : CMD_UP_B;
        else if (in->z > 0) command = use_a ? CMD_DOWN_A : CMD_DOWN_B;
        else command = use_a ? CMD_SIDE_A : CMD_SIDE_B;
    }
    return wrestler_move(m->lineup[g->owner], grip_context(g), command);
}

MoveId clinch_signature(const Match *m)
{
    const Clinch *g = &m->clinch;
    if (g->owner < 0 || !g->strong) return NO_MOVE;
    return wrestler_move(m->lineup[g->owner], grip_context(g), CMD_SPECIAL);
}

bool rear_grip(const Wrestler *a, const Wrestler *b)
{
    return (a->x-b->x)*cosf(b->angle) + (a->z-b->z)*sinf(b->angle) < -.35f;
}

static void grab(Match *m, int player)
{
    Wrestler *a = &m->wrestler[player], *b = &m->wrestler[1-player];
    const bool rear = rear_grip(a,b);
    const bool corner = fminf(fabsf(b->x), fabsf(b->z)) >= boundary - .38f;
    m->clinch = (Clinch){.owner = player, .rear = rear, .corner = corner, .held = a->held};
    start_motion(a, NO_MOVE);
    start_motion(b, NO_MOVE);
    face(a, b);
    if (rear) b->angle = a->angle;
    else face(b, a);
    // Close the small gap symmetrically, without dragging either player across the mat.
    const float mx = (a->x + b->x) * .5f, mz = (a->z + b->z) * .5f;
    const float half = rear ? .27f : .345f;
    const float x = half * cosf(a->angle), z = half * sinf(a->angle);
    place(a, mx - x, mz - z);
    place(b, mx + x, mz + z);
}

static void follow_up(Match *m, MoveId id)
{
    Clinch *g = &m->clinch;
    Wrestler *a = &m->wrestler[g->owner], *b = &m->wrestler[1-g->owner];
    start_motion(a, id);
    if (!moves[id].pair) return;

    // Fit both recorded tracks inside the ring using a single shared origin.
    const PairDef *p = &pair_defs[moves[id].pair];
    g->angle = a->angle;
    const float c = cosf(g->angle), s = sinf(g->angle);
    const float x = (p->min_x + p->max_x) * .5f, z = (p->min_z + p->max_z) * .5f;
    const float dx = (p->max_x - p->min_x) * .5f, dz = (p->max_z - p->min_z) * .5f;
    const float u = c*x - s*z, v = s*x + c*z;
    const float lx = fmaxf(0, boundary - fabsf(c)*dx - fabsf(s)*dz);
    const float lz = fmaxf(0, boundary - fabsf(s)*dx - fabsf(c)*dz);
    g->stage_x = limit((a->x + b->x) * .5f + u, lx) - u;
    g->stage_z = limit((a->z + b->z) * .5f + v, lz) - v;
}

static void release_grip(Match *m)
{
    const Clinch *g = &m->clinch;
    Wrestler *a = &m->wrestler[g->owner], *b = &m->wrestler[1-g->owner];
    const Move *move = &moves[a->move];
    if (move->pair) {
        const PairDef *p = &pair_defs[move->pair];
        const float c = cosf(g->angle), s = sinf(g->angle);
        place(a, g->stage_x + c*p->ax - s*p->az, g->stage_z + s*p->ax + c*p->az);
        place(b, g->stage_x + c*p->bx - s*p->bz, g->stage_z + s*p->bx + c*p->bz);
        if (move->landing != UPRIGHT) {
            b->angle = g->angle + p->facing;
            b->landing = move->landing;
            a->recovery = b->recovery = move->pair;
            b->rise = RISE_TICKS;
        }
    }
    start_motion(a, NO_MOVE);
    m->clinch = (Clinch){.owner = -1};
    if (!b->rise) separate(m, spacing);
    face(a, b);
    if (!b->rise) face(b, a);
}

static MatchEvent update_clinch(Match *m, const Input inputs[FIGHTERS])
{
    Clinch *g = &m->clinch;
    Wrestler *a = &m->wrestler[g->owner];
    Wrestler *b = &m->wrestler[1-g->owner];
    if (a->move != NO_MOVE) {
        const Move *move = &moves[a->move];
        const MoveTiming timing = motion_timing(g,move);
        ++a->age;
        if (b->recoil) --b->recoil;
        if (a->age == timing.contact) {
            if (!move->pair) b->recoil = RECOIL_TICKS;
            return move->landing == UPRIGHT ? MATCH_PUNCH : MATCH_IMPACT;
        }
        if (a->age >= timing.duration) release_grip(m);
        return MATCH_QUIET;
    }

    const Input *in = &inputs[g->owner];
    ++g->elapsed;
    // The initial A press has already grabbed. Holding it only changes the list.
    g->held = g->held && in->grapple_held && !in->grapple;
    if (g->held && g->elapsed + moves[GRAB].timing.contact >= STRONG_TICKS)
        g->strong = true;
    MoveId choice = NO_MOVE;
    if (in->grapple || in->punch) choice = clinch_choice(m, in, in->grapple);
    else if (g->strong && in->stick_flick) choice = clinch_signature(m);
    if (choice != NO_MOVE) follow_up(m, choice);
    else if (g->elapsed >= CLINCH_TICKS) release_grip(m);
    return MATCH_QUIET;
}

static void standing(Wrestler *w, const Wrestler *other, const Input *in, FighterModel model)
{
    if (w->recoil && --w->recoil) return;
    if (w->move != NO_MOVE) {
        w->held = w->held && in->grapple_held && !in->grapple;
        if (++w->age < moves[w->move].timing.duration) return;
        start_motion(w, NO_MOVE);
    }
    if (in->punch || in->grapple) {
        face(w, other);
        start_motion(w, in->punch ? PUNCH : GRAB);
        w->held = in->grapple_held;
    } else {
        walk(w, in, model);
    }
}

MatchEvent match_update(Match *m, const Input input[FIGHTERS])
{
    ++m->tick;
    if (m->clinch.owner >= 0) return update_clinch(m, input);

    for (int i = 0; i < FIGHTERS; ++i) {
        Wrestler *w = &m->wrestler[i];
        if (!w->rise) continue;
        // A throw never opens a ground move list. The standing player can walk.
        Wrestler *lead = &m->wrestler[1-i];
        walk(lead, &input[1-i], m->lineup[1-i]);
        if (lead->walk > .07f) lead->recovery = PAIR_NONE;
        // A close finish can legitimately put a hip inside standing spacing.
        // Restore the gap progressively instead of teleporting both actors.
        const float progress = (float)(RISE_TICKS-w->rise+1)/RISE_TICKS;
        separate(m, spacing * progress);
        // Turn toward the opponent as the boots plant, never while seated.
        if (w->rise <= 13) {
            const Wrestler *other = &m->wrestler[1-i];
            const float delta = atan2f(other->z-w->z, other->x-w->x) - w->angle;
            w->angle += atan2f(sinf(delta), cosf(delta)) / w->rise;
        }
        if (!--w->rise) {
            w->landing = UPRIGHT;
            lead->recovery = w->recovery = PAIR_NONE;
        }
        return MATCH_QUIET;
    }

    for (int i = 0; i < FIGHTERS; ++i)
        standing(&m->wrestler[i], &m->wrestler[1-i], &input[i], m->lineup[i]);
    separate(m, spacing);

    // Sample both contacts before applying either reaction so punches can trade.
    Wrestler *a = &m->wrestler[0], *b = &m->wrestler[1];
    const float dx = b->x - a->x, dz = b->z - a->z;
    const float distance2 = dx*dx + dz*dz;
    bool punch[FIGHTERS] = {false}, reach[FIGHTERS] = {false};
    for (int i = 0; i < FIGHTERS; ++i) {
        const Wrestler *w = &m->wrestler[i];
        if (w->move == NO_MOVE || w->age != moves[w->move].timing.contact) continue;
        punch[i] = w->move == PUNCH && distance2 <= punch_reach * punch_reach;
        reach[i] = w->move == GRAB && distance2 <= grab_reach * grab_reach;
    }
    if (punch[0] || punch[1]) {
        for (int i = 0; i < FIGHTERS; ++i) {
            if (!punch[i]) continue;
            Wrestler *target = &m->wrestler[1-i];
            start_motion(target, NO_MOVE);
            face(target, &m->wrestler[i]);
            target->recoil = RECOIL_TICKS;
        }
        return MATCH_PUNCH;
    }
    if (reach[0] != reach[1]) grab(m, reach[0] ? 0 : 1);
    return MATCH_QUIET;
}
