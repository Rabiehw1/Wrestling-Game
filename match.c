#include "match.h"
#include <math.h>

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

void match_update(Match *match, const Input input[FIGHTERS])
{
    if (input[0].reset || input[1].reset) { match_reset(match); return; }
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
        if (w->swing && --w->swing == 0) w->move = NO_MOVE;
        w->walk *= .78f;
        if (w->recovery) { --w->recovery; continue; }
        const float speed = hypotf(input[i].x,input[i].z);
        if (speed > 0.12f) {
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
    if (distance > 1.22f) return;
    if (distance > 0.001f && distance < 0.67f) {
        const float separation = (0.67f-distance) * 0.5f / distance;
        a->x = clamp(a->x-dx*separation,-2.8f,2.8f); a->z = clamp(a->z-dz*separation,-2.8f,2.8f);
        b->x = clamp(b->x+dx*separation,-2.8f,2.8f); b->z = clamp(b->z+dz*separation,-2.8f,2.8f);
    }
    for (int i = 0; i < FIGHTERS; ++i) {
        Wrestler *w = &match->wrestler[i], *opponent = &match->wrestler[1-i];
        if (w->recovery || w->swing) continue;
        if (input[i].pin && opponent->recovery > 20) {
            match->pinning = i; match->pin_frames = 0;
            return;
        }
        if (!input[i].strike && !input[i].grapple) continue;
        const bool grapple = input[i].grapple && distance < 0.95f;
        if (input[i].grapple && !input[i].strike && !grapple) continue;
        w->angle = atan2f(opponent->z-w->z, opponent->x-w->x);
        w->swing = grapple ? 28 : 16;
        w->move = grapple ? GRAPPLE_MOVE : STRIKE_MOVE;
        opponent->energy = (int)clamp(opponent->energy - (grapple ? 20 : 9), 0, 100);
        opponent->recovery = grapple || !opponent->energy ? 62 : 13;
    }
}
