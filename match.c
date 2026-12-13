#include "match.h"
#include <math.h>
#include <stddef.h>

enum { PIN_CONDITION = 38, FINISH_CONDITION = 26 };
enum { CLINCH_TICKS = 66, MISS_COUNTER_TICKS = 16, PIN_SETTLE_TICKS = 10 };
// Every move's reversal window is the same length and closes at contact.
enum { REVERSAL_WINDOW = 10 };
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
    w->playing=PAIR_NONE;
    w->move = id;
    w->grab_ticks=0;
    w->assisting=false;
    w->age = 0;
    w->strike_ticks = 0;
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
        .hold = {.owner = -1},
        .result = {.winner = -1},
    };
}

int match_hold_ticks(const Wrestler *w)
{
    return STRONG_GRAPPLE_HOLD + w->wear[ARMS] / 13;
}

int match_damage(const Wrestler *w)
{
    int total=0;
    for (int i=0;i<BODY_PARTS;++i) total+=w->wear[i];
    return total;
}

// 0 for a fresh wrestler, 100 when every body part is spent.
int match_condition(const Wrestler *w)
{
    return match_damage(w) * 100 / (BODY_PARTS * WEAR_LIMIT);
}

static int repeats(const Wrestler *w, MoveId id)
{
    int count = 0;
    for (int i = 0; i < RECENT_MOVES; ++i) count += w->recent[i] == id;
    return count;
}

// A move repeated in quick succession does less; variety keeps the match moving.
int match_scaled_wear(const Wrestler *attacker, const Move *move)
{
    const int wear = move->effect.wear * WEAR_PERCENT / 100;
    const int id = (int)(move - moves);
    return move->effect.wear ? clamp_int(wear >> repeats(attacker, (MoveId)id), 1, WEAR_LIMIT) : 0;
}

int match_scaled_gain(const Wrestler *attacker, const Move *move)
{
    return move->effect.momentum >> repeats(attacker, (MoveId)(move - moves));
}

// Fresh wrestlers bounce up; a beaten one stays down much longer. Either way the attacker
// gets a short window after their own recovery to follow up.
int match_knockdown_ticks(const Wrestler *victim, const Move *move)
{
    const int base = move->effect.knockdown;
    if (!base) return 0;
    const int scaled = base * (55 + match_condition(victim) * 3 / 2) / 100 + (move->cost ? base / 3 : 0);
    const int follow_up = move->timing.duration - move->timing.contact + 25;
    return scaled > follow_up ? scaled : follow_up;
}

static void remember(Wrestler *w, MoveId id)
{
    for (int i = RECENT_MOVES - 1; i > 0; --i) w->recent[i] = w->recent[i-1];
    w->recent[0] = id;
}

bool match_can_pin(const Match *match, int player)
{
    const Wrestler *w = &match->wrestler[player], *other = &match->wrestler[1-player];
    return match->hold.owner<0 && w->zone==MAT && other->zone==MAT &&
           other->ground==SUPINE && w->state==FREE && match->clinch.owner < 0 && standing(w) && w->move == NO_MOVE && !w->charge &&
           other->down > 19 && other->down_duration - other->down >= PIN_SETTLE_TICKS &&
           within(w, other, other->landed ? 1.53f : pin_reach);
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
    Wrestler *w = &match->wrestler[defender];
    const KickoutWindow window = match_kickout_window(match);
    const bool in_window = phase >= window.first && phase <= window.last;
    // Nobody stays down for three early in a match; a finisher only wins once the body has been worn down.
    const bool fresh = match_condition(w) < (w->finisher_down ? FINISH_CONDITION : PIN_CONDITION);
    // One try per count: a press outside the gold window uses up that count's kickout,
    // so tapping B cannot find the window by chance.
    if ((fresh && pin->ticks==rules->count_ticks+8) ||
        (input[defender].strike && in_window && !pin->attempted)) {
        w->down = 19;
        w->down_duration = 38;
        // A late kickout fires the wrestler up: the comeback that keeps a match alive.
        const bool late = w->finisher_down || match_condition(w) >= 45;
        w->momentum = clamp_int(w->momentum + (late ? 30 : 12), 0, MOMENTUM_LIMIT);
        if (late) w->fired_up = 240;
        set_cue(w, late ? FIRED_UP : KICKED_OUT);
        match->wrestler[pin->cover].stagger = 19;
        *pin = (Pin){.cover = -1};
        return MATCH_KICKOUT;
    }
    if (input[defender].strike && !in_window) pin->attempted=true;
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
    const int pressure = head_and_body / 7 + limbs / 14 + (other->finisher_down ? 12 : 0);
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

static void queue_action(Wrestler *w, const Input *input, bool tied)
{
    if (w->buffer && --w->buffer == 0) w->queued = ACTION_NONE;
    QueuedAction action = ACTION_NONE;
    if (input->pin) action = ACTION_PIN;
    else if (input->finish) action = ACTION_FINISH;
    else if (!tied && ((input->grapple && (input->strike || w->strike_ticks)) ||
                       (input->strike && w->charge && input->grapple_held))) {
        w->charge = 0;
        action = ACTION_COMBO;
    } else if (input->grapple) action = ACTION_GRAPPLE;
    else if (input->strike && (tied || input->run || !input->strike_held || input->strike_released))
        action = ACTION_STRIKE;
    else if (input->strike || w->strike_ticks) {
        if (input->strike_released || !input->strike_held) action = ACTION_STRIKE;
        else if (++w->strike_ticks >= STRONG_STRIKE_HOLD) action = ACTION_HEAVY;
    }
    if (action != ACTION_NONE) {
        w->strike_ticks = 0;
        w->queued = action;
        w->buffer = ACTION_BUFFER_TICKS;
        w->low = input->z > .40f;
        w->up = input->z < -.40f;
        w->side = fabsf(input->x) > .40f;
        w->running = input->run;
    }
}

static void advance_wrestler(Wrestler *w, const Input *input, bool tied)
{
    queue_action(w, input, tied);
    if (w->move != NO_MOVE && ++w->age >= moves[w->move].timing.duration) set_move(w, NO_MOVE);
    if (w->stagger) --w->stagger;
    if (w->down && !--w->down) { w->ground=SUPINE; w->landed=false; }
    if (w->recoil) --w->recoil;
    if (w->cue_left) --w->cue_left;
    if (w->fired_up) --w->fired_up;
    w->walk *= .78f;
}

static float edge(const Wrestler *w);
static bool grounded_context(const Wrestler *a,const Wrestler *b,MoveContext ctx);

static void walk(Wrestler *w, const Input *input, const MatchRules *rules)
{
    if (w->zone==PERCHED || w->state!=FREE || w->ducking || w->grab_ticks) return;
    const float magnitude_sq = input->x*input->x + input->z*input->z;
    if (magnitude_sq <= .12f*.12f) return;
    const float magnitude = sqrtf(magnitude_sq);
    const float pace = 1 - .0045f*w->wear[LEGS];
    const float speed = (input->run ? .079f : .048f)*pace / fmaxf(1, magnitude);
    if (w->zone==MAT) {
        move_to(w, w->x + input->x*speed, w->z + input->z*speed, rules);
        if (input->run && edge(w)>=rules->boundary && w->move==NO_MOVE) {
            w->state=SELF_RETURN;
            w->state_ticks=30;
            w->vx=-input->x*1.65f;
            w->vz=-input->z*1.65f;
        }
    } else {
        float *along=fabsf(w->x)>fabsf(w->z)?&w->z:&w->x;
        *along=clampf(*along+(along==&w->x?input->x:input->z)*speed,-2.8f,2.8f);
    }
    w->walk = fminf(1.0f, magnitude);
    const int cycle=moves[w->motion].timing.duration;
    w->step += w->walk * (cycle ? 6.2831853f/cycle : .10f) * pace * (input->run?1.65f:1);
    w->angle = atan2f(input->z, input->x);
    w->recoil = 0;
}

static void separate(Match *match)
{
    Wrestler *a = &match->wrestler[0], *b = &match->wrestler[1];
    if (match->clinch.owner >= 0 || a->down || b->down || a->playing || b->playing ||
        a->zone!=MAT || b->zone!=MAT || a->state!=FREE || b->state!=FREE ||
        moves[a->move].position==DIVE_MOVE || moves[b->move].position==DIVE_MOVE) return;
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
    if (move->position == POSE_MOVE || other->evasion) return false;
    if (move->position==DIVE_MOVE)
        return w->age<=move->timing.contact && w->land_zone==other->zone &&
               hypotf(w->land_x-other->x,w->land_z-other->z)<=move->reach;
    if (move->position==ASSIST_MOVE || move->position==RETURN_MOVE || move->position==RING_MOVE)
        return !other->down && within(w,other,move->reach) && match->clinch.owner<0;
    if (w->zone!=other->zone) return false;
    if (move->position == GROUND_MOVE)
        return grounded_context(w,other,move->context) && match->clinch.owner < 0 && within(w, other, move->reach);
    if (other->down) return false;
    if (move->position == CLINCH_MOVE || (move->cost && match->clinch.owner >= 0))
        return match->clinch.owner == player;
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
    return standing(w) && w->state!=HANGING && w->state!=CAUGHT && w->move == NO_MOVE && !w->charge;
}

// The reversal window opens later for a beaten or out-of-rhythm defender, and earlier for one who is fired up.
int match_counter_start(const Match *match, int defender)
{
    const Wrestler *w = &match->wrestler[defender], *other = &match->wrestler[1-defender];
    const MoveTiming *timing = &moves[other->move].timing;
    int shift = (other->momentum - w->momentum) / 25 + match_condition(w) / 18;
    if (w->fired_up) shift -= 3;
    // Every move gives the same reaction time: the window opens a fixed span before contact,
    // so slow, heavy moves are no easier to read than quick ones.
    const int opens = timing->contact > REVERSAL_WINDOW ? timing->contact - REVERSAL_WINDOW : 1;
    const int latest = timing->contact - 2 - opens;
    return opens + clamp_int(shift, -opens + 1, latest > 0 ? latest : 0);
}

bool match_counter_open(const Match *match, int defender)
{
    const int attacker = 1 - defender;
    const Wrestler *other = &match->wrestler[attacker];
    const Move *move = &moves[other->move];
    return can_attempt_counter(&match->wrestler[defender]) && move->timing.contact > 0 &&
           other->age >= match_counter_start(match, defender) && other->age <= move->timing.contact &&
           match_attack_reaches(match, attacker);
}

static void zone(Match *m,Wrestler *w,RingZone next);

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
    if (moves[other->move].position==DIVE_MOVE) zone(match,other,other->land_zone);
    // A reversal swings the match: the attacker loses the rhythm they had built.
    other->momentum = clamp_int(other->momentum - 12, 0, MOMENTUM_LIMIT);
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

static bool behind(const Wrestler *w, const Wrestler *other)
{
    return (w->x-other->x)*cosf(other->angle) + (w->z-other->z)*sinf(other->angle) < -.35f;
}

#include "ring_states.inc"

static MoveCommand tie_button(const Wrestler *w, bool a, bool rear)
{
    if (rear && (w->low || w->up || w->side)) return a ? CMD_DIR_A : CMD_DIR_B;
    if (w->low) return a ? CMD_DOWN_A : CMD_DOWN_B;
    if (w->up) return a ? CMD_UP_A : CMD_UP_B;
    if (w->side) return a ? CMD_SIDE_A : CMD_SIDE_B;
    return a ? CMD_A : CMD_B;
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
    if (situational_action(match,player,input,action)) return;
    const FighterModel model = match->config.lineup[player];
    const bool directed = w->low || w->up || w->side;
    const bool a = action == ACTION_GRAPPLE;
    if (match->clinch.owner >= 0) {
        if (match->clinch.owner != player) return;
        const bool rear = match->clinch.rear;
        const bool strong = match->clinch.tier == STRONG_GRAPPLE;
        MoveContext ctx = rear ? (strong ? CTX_REAR_STRONG : CTX_REAR_QUICK)
                               : (strong ? CTX_FRONT_STRONG : CTX_FRONT_QUICK);
        if (match->clinch.corner)
            ctx = rear ? (strong ? CTX_CORNER_REAR_STRONG : CTX_CORNER_REAR_QUICK)
                       : (strong ? CTX_CORNER_FRONT_STRONG : CTX_CORNER_FRONT_QUICK);
        if ((action == ACTION_FINISH || input->gesture) && strong) {
            MoveId special = wrestler_move(model, ctx, CMD_SPECIAL);
            if (special && w->momentum >= moves[special].cost) {
                start_aimed_move(w, other, special);
            }
        } else if (a || action == ACTION_STRIKE) {
            MoveId id = wrestler_move(model, ctx, match->clinch.corner ? (a ? CMD_A : CMD_B) : tie_button(w, a, rear));
            if (id && moves[id].position == CLINCH_MOVE) start_aimed_move(w, other, id);
        }
        return;
    }
    if (action == ACTION_STRIKE || action == ACTION_COMBO || action == ACTION_HEAVY || a) {
        MoveContext ctx;
        MoveCommand cmd;
        if (other->down) {
            if (action != ACTION_COMBO) ground_action(match,player,a,false);
            return;
        } else if (w->running) {
            ctx = a ? (behind(w, other) ? CTX_RUN_REAR : CTX_RUN_FRONT) : CTX_RUN;
            cmd = a ? CMD_A : action == ACTION_COMBO ? (directed ? CMD_DIR_AB : CMD_AB)
                                                       : (directed ? CMD_DIR_B : CMD_B);
        } else if (action == ACTION_STRIKE) {
            ctx = !within(w, other, 1.1f) && within(w, other, 1.43f) ? CTX_STANDING_FAR : CTX_STANDING_CLOSE;
            cmd = directed ? CMD_DIR_B : CMD_B;
        } else if (!a) {
            ctx = CTX_STANDING;
            cmd = action == ACTION_COMBO ? CMD_AB : directed ? CMD_DIR_HOLD_B : CMD_HOLD_B;
        } else {
            if (!within(w, other, moves[STRONG_TIE_UP].reach)) return;
            if (input->grapple_held && !input->grapple_released) {
                face(w, other);
                w->walk = 0;
                w->charge = 1;
            } else start_aimed_move(w, other, QUICK_TIE_UP);
            return;
        }
        MoveId id = wrestler_move(model, ctx, cmd);
        if (id && moves[id].position == STANDING_MOVE && !moves[id].cost)
            start_aimed_move(w, other, id);
        return;
    }
    const WrestlerStyle *style = &wrestler_styles[model];
    switch (action) {
    case ACTION_PIN:
        if (match_can_pin(match, player)) begin_pin(match, player);
        break;
    case ACTION_FINISH: {
        if (other->down) {
            ground_action(match,player,true,true);
            return;
        }
        const MoveId id = style->finisher;
        if (id && moves[id].cost > 0 && w->momentum >= moves[id].cost &&
            within(w, other, moves[id].reach))
            start_aimed_move(w, other, id);
        break;
    }
    default: break;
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
    const bool corner=other->state==CORNERED || at_pad(match,other);
    other->state=FREE;
    const bool rear = behind(w, other);
    if (rear) other->angle = w->angle;
    else face(other, w);
    match->clinch = (Clinch){
        .owner = player,
        .left = CLINCH_TICKS + (tier == STRONG_GRAPPLE ? 10 : 0) - w->wear[ARMS]/3,
        .tier = tier, .rear = rear, .corner=corner,
    };
}

// Reserve both actors until contact. Use one origin for their authored root motion.
static void start_pair(Match *m,int i)
{
    Wrestler *a=&m->wrestler[i], *b=&m->wrestler[1-i];
    const Move *move=&moves[a->move];
    if (!move->pair || a->playing || a->age || a->zone!=MAT || b->zone!=MAT) return;
    if (m->clinch.owner!=i) {
        if (!move->cost || m->clinch.owner>=0 || b->move || b->down || !match_attack_reaches(m,i)) return;
        m->clinch=(Clinch){.owner=i,.left=CLINCH_TICKS,.tier=STRONG_GRAPPLE};
    }
    a->playing=move->pair;
    a->stage_angle=atan2f(b->z-a->z,b->x-a->x);
    const PairDef *p=&pair_defs[a->playing];
    float c=cosf(a->stage_angle),s=sinf(a->stage_angle);
    float x=(p->min_x+p->max_x)*.5f, z=(p->min_z+p->max_z)*.5f;
    float dx=(p->max_x-p->min_x)*.5f, dz=(p->max_z-p->min_z)*.5f;
    float u=c*x-s*z,v=s*x+c*z;
    float limit=m->config.rules->boundary;
    float lx=fmaxf(0,limit-fabsf(c)*dx-fabsf(s)*dz);
    float lz=fmaxf(0,limit-fabsf(s)*dx-fabsf(c)*dz);
    a->stage_x=clampf((a->x+b->x)*.5f+u,-lx,lx)-u;
    a->stage_z=clampf((a->z+b->z)*.5f+v,-lz,lz)-v;
    b->charge=b->strike_ticks=b->grab_ticks=0;
    b->queued=ACTION_NONE;
}

static void land_pair(Match *m,Wrestler *a,Wrestler *b)
{
    const PairDef *p=&pair_defs[a->playing];
    float c=cosf(a->stage_angle),s=sinf(a->stage_angle);
    move_to(a,a->stage_x+c*p->ax-s*p->az,a->stage_z+s*p->ax+c*p->az,m->config.rules);
    move_to(b,a->stage_x+c*p->bx-s*p->bz,a->stage_z+s*p->bx+c*p->bz,m->config.rules);
    face(a,b);
    if (b->down && b->ground!=SEATED) {
        b->angle=a->stage_angle+p->facing;
        b->landed=true;
    } else face(b,a);
}

static unsigned apply_hit(Match *match, int player, const Move *move)
{
    Wrestler *w = &match->wrestler[player], *other = &match->wrestler[1-player];
    if (moves[other->move].position==DIVE_MOVE && other->age<moves[other->move].timing.contact)
        zone(match,other,other->land_zone);
    const bool grounded=other->down>0;
    const GroundPose previous=other->ground;
    const MoveEffect effect = move->effect;
    const bool finisher = move->cost > 0;
    const int wear = match_scaled_wear(w, move), gain = match_scaled_gain(w, move);
    remember(w, (MoveId)(move - moves));
    other->wear[effect.target] = clamp_int(other->wear[effect.target] + wear, 0, WEAR_LIMIT);
    w->momentum = clamp_int(w->momentum + gain + (w->fired_up ? 4 : 0), 0, MOMENTUM_LIMIT);
    // Taking a move costs the receiver some of their momentum, so control can change hands.
    other->momentum = clamp_int(other->momentum - (wear + gain) / 3 - (finisher ? 15 : 0), 0, MOMENTUM_LIMIT);
    if (finisher) match->result.objectives[player] |= USED_FINISHER;
    if ((effect.target == ARMS || effect.target == LEGS) && other->wear[effect.target] >= 35)
        match->result.objectives[player] |= WORE_DOWN_LIMB;
    const bool down = effect.knockdown > 0 || other->wear[effect.target] == WEAR_LIMIT;
    set_move(other, NO_MOVE);
    other->queued = ACTION_NONE;
    if (!grounded) face(other, w);
    other->stagger = down ? 0 : effect.stagger + other->wear[HEAD]/25;
    if (other->fired_up) other->stagger /= 2;
    other->recoil = down ? 0 : other->stagger + 12;
    other->down = other->down_duration = down ? (effect.knockdown ? match_knockdown_ticks(other, move) : 58) : 0;
    if (grounded && down) other->down_duration+=18;
    other->finisher_down = down && finisher;
    match->clinch.owner = -1;
    after_hit(match,player,move,previous);
    if (w->playing) land_pair(match,w,other);
    return down || finisher ? MATCH_SLAM : MATCH_STRIKE;
}

// A defender who fights the tie-up (pressing A as it lands) contests it on momentum and condition.
static int struggle(Match *match, int attacker, GrappleTier tier)
{
    const Wrestler *a = &match->wrestler[attacker], *b = &match->wrestler[1-attacker];
    const bool fighting = b->queued == ACTION_GRAPPLE || b->charge;
    if (!fighting || !standing(b) || b->move != NO_MOVE) return attacker;
    const int power_a = a->momentum - match_condition(a) + (tier == STRONG_GRAPPLE ? 15 : 0) + (a->fired_up ? 25 : 0);
    const int power_b = b->momentum - match_condition(b) + (b->fired_up ? 25 : 0);
    return power_b > power_a ? 1 - attacker : attacker;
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
        if (contact[i]->position == GRAPPLE_ENTRY) {
            const int winner = struggle(match, i, contact[i]->tier);
            establish_clinch(match, winner, contact[i]->tier);
            if (winner != i) set_cue(&match->wrestler[winner], WON_STRUGGLE);
        }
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
    if (match->result.winner >= 0) {
        int winner=match->result.winner;
        Wrestler *champ=&match->wrestler[winner];
        if (input[winner].gesture)
            set_move(champ,match_presentation(match->config.lineup[winner],true));
        else if (champ->move && ++champ->age>=moves[champ->move].timing.duration)
            set_move(champ,NO_MOVE);
        return MATCH_NO_EVENT;
    }
    ++match->frames;
    if (match->hold.owner>=0) return submission_tick(match,input);
    if (match->pin.cover >= 0) return update_pin(match, input);
    unsigned events = MATCH_NO_EVENT;
    for (int i=0; i<FIGHTERS; ++i) {
        advance_wrestler(&match->wrestler[i],&input[i],match->clinch.owner>=0);
        update_ring(match,i,&input[i]);
    }
    for (int i=0; i<FIGHTERS; ++i) {
        Wrestler *w=&match->wrestler[i];
        if (!input[i].reverse && !input[i].counter) continue;
        if (input[i].counter && w->state==CORNERED && match->clinch.owner<0) continue;
        if (defense(match,i,&input[i])) events|=MATCH_COUNTER;
        else if (input[i].reverse && input[i].run && standing(w) && !w->move &&
                 match->clinch.owner<0 && w->state==FREE) {
            w->queued=ACTION_NONE;
            perform(match,i,CTX_RUN,CMD_L);
        } else if (input[i].reverse || match_counter_open(match,i)) events|=try_counter(match,i);
    }
    for (int i=0; i<FIGHTERS; ++i) {
        choose_action(match,i,&input[i]);
        if (match->pin.cover>=0) return events;
        Wrestler *w=&match->wrestler[i];
        if (match->clinch.owner<0 && standing(w) && !w->charge && (!w->move || w->evasion)) {
            walk(w,&input[i],match->config.rules);
            if (w->walk>.1f && !w->move) {
                w->motion=wrestler_move(match->config.lineup[i],CTX_STANDING,CMD_MOVE);
                w->motion_ticks=2;
            }
        }
    }
    for (int i=0;i<FIGHTERS;++i) start_pair(match,i);
    separate(match);
    events |= resolve_contact(match);
    const int owner = match->clinch.owner;
    if (owner >= 0 && match->wrestler[owner].move == NO_MOVE && --match->clinch.left <= 0) {
        match->clinch.owner = -1;
        set_cue(&match->wrestler[owner], LOST_GRIP);
    }
    return events;
}
