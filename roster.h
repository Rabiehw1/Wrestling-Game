#pragma once
#include "fighter_mesh.h"
#include "sound.h"

typedef struct {
    const char *name, *billing, *entrance, *signature;
    const char *story[4];
    Picture portrait;
    Score theme;
    color_t accent, backdrop;
    float height;
} WrestlerProfile;

static const WrestlerProfile profiles[ROSTER_COUNT] = {
    [VOLT_MODEL] = {
        .name = "VOLT MERCER",
        .portrait = VOLT_PORTRAIT, .theme = VOLT_SCORE, .height = 1.85f,
        .accent = {73,198,229,255}, .backdrop = {11,19,39,255},
        .billing = "BREAKWATER DOCKS / 236 LB",
        .entrance = "BLACKOUT AT THE BREAKWATER",
        .signature = "SIGNATURE: CIRCUIT BREAKER",
        .story = {
            "A shipyard rigger who wrestled on night shifts.",
            "When his first arena lost power, Volt finished",
            "the match under the dock cranes' work lights.",
            "Now he cuts the house lights on purpose."
        }
    },
    [ATLAS_MODEL] = {
        .name = "ATLAS CINDER",
        .portrait = ATLAS_PORTRAIT, .theme = ATLAS_SCORE, .height = 1.96f,
        .accent = {236,109,49,255}, .backdrop = {27,13,24,255},
        .billing = "REDGLASS RIDGE / 288 LB",
        .entrance = "THE FURNACE WALKS",
        .signature = "SIGNATURE: FURNACE DROP",
        .story = {
            "A former kiln foreman from a mountain town.",
            "He learned to wrestle at the furnace union hall",
            "and paid for its rebuild with his first purse.",
            "He enters like a disaster and works like a clock."
        }
    },
    [RELAMPAGO_MODEL] = {
        .name = "RELAMPAGO",
        .portrait = RELAMPAGO_PORTRAIT, .theme = RELAMPAGO_SCORE, .height = 1.85f,
        .accent = {245,190,59,255}, .backdrop = {36,14,29,255},
        .billing = "PUERTO RAYO / 214 LB",
        .entrance = "FLASH OF LIGHTNING",
        .signature = "SIGNATURE: LIGHTNING JAB",
        .story = {
            "He grew up setting lights for the local ring.",
            "An empty card gave him his first night in it.",
            "Now he wears the colors of that old marquee.",
            "Look for the lightning before the first jab."
        }
    },
    [BLAZE_MODEL] = {
        .name = "BLAZE", .portrait = BLAZE_PORTRAIT, .theme = BLAZE_SCORE, .height = 1.84f,
        .accent = {255,128,46,255}, .backdrop = {42,17,24,255},
        .billing = "SUNSET STRIP / 249 LB",
        .entrance = "BRUSH FIRE",
        .signature = "SIGNATURE: HIGH ARC",
        .story = {
            "Blaze painted the signs at his first arena.",
            "One night the headliner missed the call.",
            "He put the last of the paint on his face",
            "and walked through the curtain himself."
        }
    },
    [THUNDER_MODEL] = {
        .name = "THUNDER", .portrait = THUNDER_PORTRAIT, .theme = THUNDER_SCORE, .height = 1.85f,
        .accent = {133,186,255,255}, .backdrop = {11,22,42,255},
        .billing = "STORM POINT / 271 LB",
        .entrance = "ROLLING THUNDER",
        .signature = "SIGNATURE: THUNDER FALL",
        .story = {
            "Thunder used to haul the ring from town to town.",
            "He learned the ropes from the visiting crews.",
            "Now he waits for the crowd to stamp its feet",
            "before he brings the Thunder Fall down."
        }
    }
};
