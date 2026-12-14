#pragma once
#include "match.h"

// One hardware snapshot. The game reads only the directions and the two
// face buttons. Menu navigation is handled separately.
typedef struct {
    int dpad_x, dpad_z, stick_x, stick_y;
    bool a_pressed, b_pressed, a_down;
} PadSample;

void capture_input(Input *input, bool *stick_active, PadSample pad, const Clinch *grip, int player);
void consume_buttons(Input *input);
