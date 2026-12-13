#include <libdragon.h>
#include <assert.h>
#include <stdbool.h>
#include <stdlib.h>
#include "sound.h"

typedef struct { int16_t *data; int count; } Sample;
typedef struct { int clip, position; } Voice;
enum { BELL_EFFECT=SCORE_COUNT, STRIKE_EFFECT, SLAM_EFFECT, SAMPLE_COUNT };
static Sample samples[SAMPLE_COUNT];
static Voice music = {-1,0}, tail = {-1,0}, effects[3];
static int newest, fade;
enum { CROSSFADE = 3800 };

static void load_sample(int i)
{
    static const char *const paths[SAMPLE_COUNT]={
        [OPENING_SCORE]="rom:/opening.pcm", [VOLT_SCORE]="rom:/volt.pcm",
        [ATLAS_SCORE]="rom:/atlas.pcm", [RELAMPAGO_SCORE]="rom:/relampago.pcm",
        [BLAZE_SCORE]="rom:/blaze.pcm", [THUNDER_SCORE]="rom:/thunder.pcm",
        [CROWD_LOOP]="rom:/crowd.pcm", [BELL_EFFECT]="rom:/bell.pcm",
        [STRIKE_EFFECT]="rom:/strike.pcm", [SLAM_EFFECT]="rom:/slam.pcm"
    };
    if (!samples[i].data) {
        int bytes=0;
        samples[i].data=asset_load(paths[i],&bytes);
        assertf(samples[i].data && bytes>0 && bytes%2==0,"Missing audio clip %s",paths[i]);
        samples[i].count=bytes/2;
    }
}

void sound_init(void)
{
    for (int i=BELL_EFFECT;i<SAMPLE_COUNT;++i) load_sample(i);
    for (int i=0;i<3;++i) effects[i].clip=-1;
    audio_init(22050,4);
}

void sound_score(Score score)
{
    if (music.clip == (int)score) return;
    // Keep only the two tracks used by the mixer, including rapid entrance skips.
    for (int i=0;i<SCORE_COUNT;++i) {
        if (i==music.clip || i==(int)score || !samples[i].data) continue;
        free(samples[i].data);
        samples[i]=(Sample){0};
    }
    load_sample(score);
    tail=music;
    music=(Voice){score,0};
    fade=CROSSFADE;
}

static void play(int clip)
{
    effects[newest]=(Voice){clip,0};
    newest=(newest+1)%3;
}

void sound_bell(void) { play(BELL_EFFECT); }
void sound_hit(bool heavy) { play(heavy?SLAM_EFFECT:STRIKE_EFFECT); }

static int mix_one(Voice *voice, bool loops)
{
    if(voice->clip<0)return 0;
    const Sample sample=samples[voice->clip];
    const int out=sample.data[voice->position++];
    if(voice->position==sample.count){
        if(loops)voice->position=0;
        else voice->clip=-1;
    }
    return out;
}

void sound_tick(void)
{
    const int count=audio_get_buffer_length();
    while(audio_can_write()){
        int16_t *out=audio_write_begin();
        for(int i=0;i<count;++i) {
            const int current=mix_one(&music,true);
            int score=current;
            if(fade>0) {
                score=(current*(CROSSFADE-fade)+mix_one(&tail,true)*fade)/CROSSFADE;
                if(--fade==0)tail.clip=-1;
            }
            int fx=0;
            for(int j=0;j<3;++j)fx+=mix_one(&effects[j],false)/3;
            const int mix=score/2+fx;
            const int value=mix>32767?32767:mix<-32768?-32768:mix;
            out[2*i]=(int16_t)value;
            out[2*i+1]=(int16_t)value;
        }
        audio_write_end();
    }
}
