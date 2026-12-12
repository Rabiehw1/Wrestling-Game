#pragma once

typedef struct {
    const char *name, *billing, *entrance, *signature;
    const char *story[4];
} WrestlerProfile;

static const WrestlerProfile profiles[] = {
    {
        .name = "VOLT MERCER",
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
    {
        .name = "ATLAS CINDER",
        .billing = "REDGLASS RIDGE / 288 LB",
        .entrance = "THE FURNACE WALKS",
        .signature = "SIGNATURE: FURNACE DROP",
        .story = {
            "A former kiln foreman from a mountain town.",
            "He learned to wrestle at the furnace union hall",
            "and paid for its rebuild with his first purse.",
            "He enters like a disaster and works like a clock."
        }
    }
};
