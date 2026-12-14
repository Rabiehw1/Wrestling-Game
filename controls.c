#include "controls.h"

void capture_input(Input *in, bool *stick_active, PadSample pad, const Clinch *grip, int player)
{
    in->x = pad.dpad_x;
    in->z = pad.dpad_z;
    const int radius2 = pad.stick_x * pad.stick_x + pad.stick_y * pad.stick_y;
    if (grip->owner < 0 && !in->x && !in->z && radius2 > 16 * 16) {
        in->x = pad.stick_x / 72.0f;
        in->z = -pad.stick_y / 72.0f;
    }

    // A tap may be shorter than a render frame. Keep its edge until one tick consumes it.
    in->grapple |= pad.a_pressed;
    in->punch |= pad.b_pressed;
    in->grapple_held = pad.a_down;

    // Walking into a hold with the stick already tilted never selects a move.
    if (radius2 < 28 * 28) *stick_active = false;
    if (radius2 > 55 * 55 && !*stick_active) {
        *stick_active = true;
        if (grip->owner == player && grip->strong) in->stick_flick = true;
    }
}

void consume_buttons(Input *in)
{
    in->grapple = in->punch = in->stick_flick = false;
}
