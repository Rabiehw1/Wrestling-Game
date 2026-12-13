#pragma once
#include <stdbool.h>

typedef enum { OPENING_SCORE, VOLT_SCORE, ATLAS_SCORE, RELAMPAGO_SCORE, BLAZE_SCORE, THUNDER_SCORE, CROWD_LOOP, SCORE_COUNT } Score;
void sound_init(void);
void sound_score(Score score);
void sound_bell(void);
void sound_hit(bool heavy);
void sound_tick(void);
