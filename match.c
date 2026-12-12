#include "match.h"
#include <math.h>

enum { ACTION_BUFFER_TICKS = 8 };
enum { PRESS_STRIKE = 1, PRESS_GRAPPLE = 2, PRESS_PIN = 4 };

static float clamp(float value, float low, float high)
{
    return fmaxf(low, fminf(value, high));
}

void match_reset(Match *match)
{
    *match = (Match){
        .wrestler = {{.x=-1.35f,.energy=100}, {.x=1.35f,.energy=100,.angle=3.14159f}},
        .pinning = -1, .winner = -1
    };
}

static void restart_match(Match *match)
{
    const bool authored[] = {match->wrestler[0].authored_motion, match->wrestler[1].authored_motion};
    match_reset(match);
    for (int i=0; i<FIGHTERS; ++i) match->wrestler[i].authored_motion = authored[i];
}

static void hit(Wrestler *target, bool grapple)
{
    target->energy = (int)clamp(target->energy - (grapple ? 20 : 9), 0, 100);
    const bool down = grapple || !target->energy;
    target->recovery = down ? 62 : 13;
    target->recoil = !down && target->authored_motion ? RELAMPAGO_RECOIL_TICKS : 0;
    if (target->authored_motion && target->move == STRIKE_MOVE) {
        target->swing = 0;
        target->move = NO_MOVE;
    }
}

static void remember_actions(Wrestler *w, const Input *input)
{
    if (w->action_ticks && --w->action_ticks==0) w->queued_actions=0;
    const unsigned pressed=(input->strike?PRESS_STRIKE:0) |
                           (input->grapple?PRESS_GRAPPLE:0) |
                           (input->pin?PRESS_PIN:0);
    if (pressed) {
        w->queued_actions=pressed;
        w->action_ticks=ACTION_BUFFER_TICKS;
    }
}

void match_update(Match *match, const Input input[FIGHTERS])
{
    if (input[0].reset || input[1].reset) { restart_match(match); return; }
    if (match->winner >= 0) return;
    ++match->frames;
    if (match->pinning >= 0) {
        const int defender = 1 - match->pinning;
        if (match->wrestler[defender].energy > 0 && input[defender].grapple) {
            match->wrestler[defender].recovery = 25;
            match->pinning = -1;
        } else if (++match->pin_frames == 150) {
            match->winner = match->pinning;
        }
        return;
    }
    for (int i = 0; i < FIGHTERS; ++i) {
        Wrestler *w = &match->wrestler[i];
        remember_actions(w,&input[i]);
        if (w->swing && --w->swing == 0) w->move = NO_MOVE;
        if (w->recoil) --w->recoil;
        w->walk *= .78f;
        if (w->recovery) { --w->recovery; continue; }
        const float speed = hypotf(input[i].x,input[i].z);
        if (speed > 0.12f) {
            w->recoil = 0;
            w->x = clamp(w->x + input[i].x * 0.047f / fmaxf(1,speed), -2.8f, 2.8f);
            w->z = clamp(w->z + input[i].z * 0.047f / fmaxf(1,speed), -2.8f, 2.8f);
            w->step += speed * 0.2f;
            w->walk = fminf(1.0f,speed);
            w->angle = atan2f(input[i].z,input[i].x);
        }
    }
    Wrestler *a = &match->wrestler[0], *b = &match->wrestler[1];
    const float dx = b->x-a->x, dz = b->z-a->z;
    const float distance = hypotf(dx,dz);
    const bool in_range = distance <= 1.22f;
    if (distance > 0.001f && distance < 0.67f) {
        const float separation = (0.67f-distance) * 0.5f / distance;
        a->x = clamp(a->x-dx*separation,-2.8f,2.8f); a->z = clamp(a->z-dz*separation,-2.8f,2.8f);
        b->x = clamp(b->x+dx*separation,-2.8f,2.8f); b->z = clamp(b->z+dz*separation,-2.8f,2.8f);
    }
    for (int i = 0; i < FIGHTERS; ++i) {
        Wrestler *w = &match->wrestler[i], *opponent = &match->wrestler[1-i];
        if (w->recovery) continue;
        if (w->swing) {
            // The imported jab reaches full extension about halfway through its clip.
            if (w->authored_motion && w->move == STRIKE_MOVE &&
                w->swing == RELAMPAGO_JAB_TICKS-RELAMPAGO_JAB_CONTACT_TICK && in_range) {
                const float toward = (i == 0 ? 1 : -1) * (dx*cosf(w->angle) + dz*sinf(w->angle));
                if (toward >= .6f*distance) hit(opponent,false);
            }
            continue;
        }
        const unsigned actions=w->queued_actions;
        w->queued_actions=0;
        w->action_ticks=0;
        if (in_range && (actions & PRESS_PIN) && opponent->recovery > 20) {
            match->pinning = i; match->pin_frames = 0;
            opponent->queued_actions=0;
            opponent->action_ticks=0;
            return;
        }
        const bool grapple = (actions & PRESS_GRAPPLE) && distance < 0.95f;
        if (!grapple && (!(actions & PRESS_STRIKE) || (!in_range && !w->authored_motion))) continue;
        if (in_range) w->angle = atan2f(opponent->z-w->z, opponent->x-w->x);
        w->move = grapple ? GRAPPLE_MOVE : STRIKE_MOVE;
        w->swing = grapple ? 28 : w->authored_motion ? RELAMPAGO_JAB_TICKS : 16;
        w->recoil = 0;
        if (grapple || !w->authored_motion) hit(opponent,grapple);
    }
}
