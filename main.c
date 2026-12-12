#include <libdragon.h>
#include <stdbool.h>
#include "arena.h"
#include "fighter.h"
#include "match.h"
#include "roster.h"
#include "scene.h"
#include "sound.h"

enum { DISPLAY_FONT = 1, OPENING_MS = 3900, ENTRANCE_MS = 10300 };
enum { MATCH_STEP_US = 16667, MAX_CATCH_UP_STEPS = 16 };

typedef struct { V3 eye,target; float focal,center_y; } Camera;
typedef enum { OPENING, ENTRANCE, MATCH } Segment;
typedef struct {
    Segment segment;
    int wrestler;
    bool bio;
    uint64_t started,paused,next_tick;
    Camera camera;
} Show;

static void caption(int x,int y,const char *text)
{
    rdpq_text_print(NULL,DISPLAY_FONT,x,y,text);
}

static float smooth(float t)
{
    t=clampf(t,0,1);
    return t*t*(3-2*t);
}

static void opening(uint64_t time)
{
    rdpq_attach(display_get(),NULL);
    rdpq_clear(RGBA32(7,11,20,255));
    picture_draw(TITLE_ART,0,0,1);
    const int progress=(int)(time*270/OPENING_MS);
    panel(25,220,270,1,RGBA32(62,82,99,255));
    panel(25,220,progress,1,RGBA32(108,199,222,255));
    caption(66,214,"A ENTRANCES       START MATCH");
    scene_end();
}

static Wrestler entrance_actor(int player,float t,FighterDirection *direction)
{
    const float side=player?1:-1;
    if(t<5.2f){
        const float step=t*(player?7.6f:9.9f);
        *direction=(FighterDirection){WALK_ON,-.68f+sinf(step*2)*.019f,0,t};
        return (Wrestler){.x=side*.39f,.z=-11.3f+6.7f*t/5.2f,
                         .angle=1.57f+sinf(t*2)*.12f,.step=step,.walk=1};
    }
    if(t<6.7f){
        const float travel=smooth((t-5.2f)/1.5f);
        *direction=(FighterDirection){STEP_IN,-.68f*(1-travel),travel,t};
        return (Wrestler){.x=side*.39f,.z=-4.6f+travel*1.92f,
                         .angle=1.57f,.step=t*10,.walk=1};
    }
    const float walk=smooth((t-6.7f)/1.3f), pose=smooth((t-8.0f)/.7f);
    if(t<8)
        *direction=(FighterDirection){WALK_ON,0,0,t};
    else
        *direction=(FighterDirection){player?ATLAS_STOMP:VOLT_SALUTE,0,
                   player?pose*(.79f+.21f*sinf((t-8)*7)):pose,t};
    return (Wrestler){.x=side*(.39f+walk*1.30f),.z=-2.68f+walk*.9f,
                      .angle=1.57f+side*walk*.52f,.step=t*9.1f,.walk=t<8?1:0};
}

static Camera entrance_camera(const Wrestler *w,int player,float t)
{
    const float side=player?1:-1;
    const float z=w->z,y=t<5.2f?-.68f:0;
    if(t<1.9f)
        return (Camera){{side*(1.8f-t*.50f),1.08f,-6.9f},
                        {0,1.12f,-10.2f+t*.49f},233,107};
    if(t<5.2f)
        return (Camera){{side*(2.07f+.24f*sinf(t*1.4f)),y+1.24f,z+3.4f},
                        {w->x,y+.96f,z},247,112};
    if(t<7.1f)
        return (Camera){{-side*3.14f,1.47f,1.45f},
                        {w->x,.74f,z},249,110};
    return (Camera){{w->x+side*(1.32f-(t-7.1f)*.31f),1.75f,z+3.28f},
                    {w->x,1.15f,z},260,112};
}

static void nameplate(int count,const WrestlerProfile *profile,bool bio,color_t accent)
{
    panel(8,9,180,36,RGBA32(12,16,26,255));
    panel(8,9,2,36,accent);
    picture_draw(count?ATLAS_PORTRAIT:VOLT_PORTRAIT,14,11,1);
    caption(52,20,profile->entrance);
    caption(52,30,profile->name);
    caption(52,40,profile->billing);
    if(bio){
        panel(12,143,296,86,RGBA32(12,16,26,255));
        panel(12,143,296,2,accent);
        caption(23,157,profile->signature);
        for(int i=0;i<4;++i)caption(23,170+i*11,profile->story[i]);
        caption(23,223,"B Resume       A Next       START Match");
    }else{
        panel(12,209,296,20,RGBA32(12,16,26,255));
        panel(12,209,296,1,accent);
        caption(23,222,"B Bio         A Next        START Match");
    }
}

static void entrance(const Show *show,uint64_t time)
{
    const int player=show->wrestler;
    const float t=time/1000.0f;
    FighterDirection direction;
    const Wrestler actor=entrance_actor(player,t,&direction);
    const Camera camera=entrance_camera(&actor,player,t);
    const color_t background=player?RGBA32(27,13,24,255):RGBA32(11,19,39,255);
    const color_t accent=player?RGBA32(236,109,49,255):RGBA32(73,198,229,255);
    scene_begin(camera.eye,camera.target,camera.focal,camera.center_y,background);
    arena_draw(player,t);
    if(t<5.2f)arena_effects(player,t);
    fighter_draw(&actor,player,direction);
    scene_flush();
    nameplate(player,&profiles[player],show->bio,accent);
    scene_end();
}

static Camera resting_camera(void)
{
    return (Camera){{1.36f,2.45f,4.54f},{0,1.00f,0},264,114};
}

static void place_pin(Wrestler actors[FIGHTERS], int pinning)
{
    Wrestler *cover=&actors[pinning], *down=&actors[1-pinning];
    down->angle=atan2f(cover->z-down->z,cover->x-down->x);
    const float front_x=cosf(down->angle), front_z=sinf(down->angle);
    const float span=pinning==0?1.96f:1.85f;
    const float limit=2.96f;

    // Keep the defender's head and feet inside the ropes during the fall.
    const float dx=front_x*span, dz=front_z*span;
    down->x=clampf(down->x,-limit+fmaxf(0,dx),limit+fminf(0,dx));
    down->z=clampf(down->z,-limit+fmaxf(0,dz),limit+fminf(0,dz));
    const float shoulder_x=down->x-front_x*1.22f;
    const float shoulder_z=down->z-front_z*1.22f;
    const float side=shoulder_z*front_x-shoulder_x*front_z>0?-1:1;
    cover->x=shoulder_x-front_z*.54f*side;
    cover->z=shoulder_z+front_x*.54f*side;
    cover->angle=atan2f(shoulder_z-cover->z,shoulder_x-cover->x);
}

static void track_match(Camera *camera, const Wrestler actors[FIGHTERS], int pinning)
{
    const Wrestler *a=&actors[0], *b=&actors[1];
    const float dx=b->x-a->x,dz=b->z-a->z;
    const float mx=(a->x+b->x)*.5f,mz=(a->z+b->z)*.5f;
    const float distance=sqrtf(dx*dx+dz*dz);
    float extra=clampf((distance-1.12f)*.36f,0,1.6f);
    V3 aim=v3(mx,1.01f,mz);
    if (pinning>=0) {
        const Wrestler *down=&actors[1-pinning];
        aim=v3(down->x-cosf(down->angle)*.87f,.57f,down->z-sinf(down->angle)*.87f);
        extra+=.53f;
    }
    const V3 from=vadd(aim,v3(1.39f+extra*.18f,1.30f+extra*.25f,3.97f+extra*1.40f));
    camera->eye=vmix(camera->eye,from,.071f);
    camera->target=vmix(camera->target,aim,.085f);
}

static void meter(const Wrestler *w,int player)
{
    const int x=player?204:12;
    const color_t accent=player?RGBA32(230,104,51,255):RGBA32(71,185,219,255);
    panel(x,200,104,28,RGBA32(13,19,29,255));
    panel(x,200,104,2,accent);
    picture_draw(player?ATLAS_PORTRAIT:VOLT_PORTRAIT,x+3,204,.67f);
    caption(x+29,213,profiles[player].name);
    panel(x+29,219,69,4,RGBA32(52,62,78,255));
    panel(x+29,219,w->energy*69/100,4,accent);
}

static void match_hud(const Match *match)
{
    meter(&match->wrestler[0],0);
    meter(&match->wrestler[1],1);
    const unsigned secs=(unsigned)(match->frames/60);
    panel(126,200,68,27,RGBA32(13,19,29,255));
    rdpq_text_printf(NULL,DISPLAY_FONT,144,217,"%02u:%02u",secs/60,secs%60);
    if(match->pinning>=0 && match->winner<0){
        panel(135,178,50,17,RGBA32(13,19,29,255));
        rdpq_text_printf(NULL,DISPLAY_FONT,147,190,"PIN %d",1+match->pin_frames/50);
    }
    if(match->winner>=0){
        panel(76,24,168,27,RGBA32(13,19,29,255));
        rdpq_text_printf(NULL,DISPLAY_FONT,94,41,"%s WINS",profiles[match->winner].name);
    }
}

static void render_match(const Match *match,Camera *camera,uint64_t now)
{
    Wrestler actors[FIGHTERS]={match->wrestler[0],match->wrestler[1]};
    if (match->pinning>=0) place_pin(actors,match->pinning);
    track_match(camera,actors,match->pinning);
    const float t=(now%60000)/1000.0f;
    scene_begin(camera->eye,camera->target,camera->focal,camera->center_y,RGBA32(10,16,30,255));
    arena_draw(-1,t);
    const Wrestler *a=&actors[0],*b=&actors[1];
    const float mid=(a->x+b->x)*.5f,z=(a->z+b->z)*.5f;
    referee_draw(clampf(mid-1.72f,-2.72f,2.72f),clampf(z-1.31f,-2.66f,2.6f),t,
                 match->pinning>=0?match->pin_frames:-1);
    int clinch=-1;
    for(int i=0;i<FIGHTERS;++i){
        const Wrestler *w=&match->wrestler[i];
        if(w->move==GRAPPLE_MOVE&&w->swing>15&&match->pinning<0)clinch=i;
    }
    for(int i=0;i<FIGHTERS;++i){
        FighterAction action=match->pinning<0?IN_RING:match->pinning==i?PIN_COVER:PINNED;
        Wrestler actor=actors[i];
        float phase=0;
        if(clinch>=0){
            const Wrestler *other=&match->wrestler[1-i];
            action=clinch==i?CLINCH_ATTACK:CLINCH_RECEIVE;
            phase=smooth((29-match->wrestler[clinch].swing)/8.0f);
            float x=other->x-actor.x,z=other->z-actor.z;
            actor.angle=atan2f(z,x);
            actor.x+=x*.14f*phase;
            actor.z+=z*.14f*phase;
        }
        fighter_draw(&actor,i,(FighterDirection){action,0,phase,t});
    }
    scene_flush();
    match_hud(match);
    scene_end();
}

static void begin_match(Show *show)
{
    show->segment=MATCH;
    show->bio=false;
    show->next_tick=get_ticks_us();
    show->camera=resting_camera();
    sound_score(CROWD_LOOP);
    sound_bell();
}

static void begin_entrance(Show *show,int player,uint64_t now)
{
    show->segment=ENTRANCE;
    show->wrestler=player;
    show->started=now;
    show->bio=false;
    sound_score(player?ATLAS_SCORE:VOLT_SCORE);
}

static void update_match(Match *match,Show *show,Input *input)
{
    const uint64_t now=get_ticks_us();
    // Preserve the match clock through slower render frames, with bounded catch-up.
    const uint64_t budget=(MAX_CATCH_UP_STEPS-1)*MATCH_STEP_US;
    if (now>show->next_tick+budget) show->next_tick=now-budget;
    while (now>=show->next_tick) {
        const int energy[]={match->wrestler[0].energy,match->wrestler[1].energy};
        const int previous_winner=match->winner;
        match_update(match,input);
        for(int i=0;i<FIGHTERS;++i){
            const int damage=energy[i]-match->wrestler[i].energy;
            if(damage>0)sound_hit(damage>9);
            input[i].strike=input[i].grapple=input[i].pin=input[i].reset=false;
        }
        if(previous_winner<0&&match->winner>=0)sound_bell();
        show->next_tick+=MATCH_STEP_US;
    }
}

int main(void)
{
    Match match;
    match_reset(&match);
    display_init(RESOLUTION_320x240,DEPTH_16_BPP,3,GAMMA_NONE,FILTERS_RESAMPLE_ANTIALIAS);
    rdpq_init();
    scene_init();
    rdpq_text_register_font(DISPLAY_FONT,rdpq_font_load_builtin(FONT_BUILTIN_DEBUG_VAR));
    joypad_init();
    sound_init();
    Show show={.segment=OPENING,.started=get_ticks_ms(),.camera=resting_camera()};
    sound_score(OPENING_SCORE);
    Input input[FIGHTERS]={0};
    while(true){
        const uint64_t now=get_ticks_ms();
        joypad_poll();
        const joypad_buttons_t first=joypad_get_buttons_pressed(JOYPAD_PORT_1);
        const joypad_buttons_t second=joypad_get_buttons_pressed(JOYPAD_PORT_2);
        const bool start=first.start||second.start, next=first.a||second.a, bio=first.b||second.b;
        sound_tick();
        if(show.segment==OPENING){
            if(start){begin_match(&show);render_match(&match,&show.camera,now);continue;}
            const uint64_t elapsed=now-show.started;
            if(elapsed>=OPENING_MS||next)begin_entrance(&show,0,now);
            else {opening(elapsed);continue;}
        } else if(show.segment==ENTRANCE){
            if(start){begin_match(&show);render_match(&match,&show.camera,now);continue;}
            if(bio){
                if(show.bio)show.started+=now-show.paused;
                else show.paused=now;
                show.bio=!show.bio;
            }
            const uint64_t elapsed=(show.bio?show.paused:now)-show.started;
            if(next||(!show.bio&&elapsed>=ENTRANCE_MS)){
                if(show.wrestler==FIGHTERS-1){
                    begin_match(&show);
                    render_match(&match,&show.camera,now);
                    continue;
                }
                begin_entrance(&show,show.wrestler+1,now);
            }
        }
        if(show.segment==ENTRANCE){
            entrance(&show,(show.bio?show.paused:now)-show.started);
            continue;
        }
        for(int i=0;i<FIGHTERS;++i){
            const joypad_inputs_t state=joypad_get_inputs((joypad_port_t)i);
            const joypad_buttons_t hit=i?second:first;
            input[i].x=state.stick_x/85.0f;
            input[i].z=-state.stick_y/85.0f;
            input[i].strike|=hit.a;input[i].grapple|=hit.b;
            input[i].pin|=hit.z;input[i].reset|=hit.start;
        }
        update_match(&match,&show,input);
        render_match(&match,&show.camera,now);
    }
}
