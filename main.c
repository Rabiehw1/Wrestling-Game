#include <libdragon.h>
#include <stdbool.h>
#include <stdlib.h>
#include "arena.h"
#include "fighter.h"
#include "match.h"
#include "roster.h"
#include "scene.h"
#include "sound.h"

enum { DISPLAY_FONT = 1, OPENING_MS = 3900, ENTRANCE_MS = 10300 };
enum { MATCH_STEP_US = 16667, MAX_CATCH_UP_STEPS = 16, CONTROLLER_SAMPLES = 32 };

typedef struct {
    uint64_t time;
    joypad_inputs_t held[FIGHTERS];
    joypad_buttons_t pressed[FIGHTERS];
} ControllerSample;

static volatile ControllerSample controller_samples[CONTROLLER_SAMPLES];
static volatile unsigned sample_read, sample_write;

static void capture_controllers(void)
{
    // The SDK starts one asynchronous Joybus read per VI. Poll its latest
    // completed read here so drawing the next frame cannot swallow a tap.
    joypad_poll();
    ControllerSample sample={.time=get_ticks_us()};
    for (int i=0; i<FIGHTERS; ++i) {
        sample.held[i]=joypad_get_inputs((joypad_port_t)i);
        sample.pressed[i]=joypad_get_buttons_pressed((joypad_port_t)i);
    }
    const unsigned next=(sample_write+1)%CONTROLLER_SAMPLES;
    if (next==sample_read) sample_read=(sample_read+1)%CONTROLLER_SAMPLES;
    controller_samples[sample_write]=sample;
    sample_write=next;
}

static bool read_controllers(ControllerSample *sample)
{
    disable_interrupts();
    const bool available=sample_read!=sample_write;
    if (available) {
        *sample=controller_samples[sample_read];
        sample_read=(sample_read+1)%CONTROLLER_SAMPLES;
    }
    enable_interrupts();
    return available;
}

typedef struct { V3 eye,target; float focal,center_y; } Camera;
typedef enum { OPENING, SELECT_WRESTLER, ENTRANCE, MATCH } Segment;
typedef struct {
    Segment segment;
    FighterModel lineup[FIGHTERS];
    int selecting, entrance_slot, axis;
    bool bio, showcase;
    uint64_t started, paused, next_tick, won_at;
    Camera camera;
    Input input[FIGHTERS];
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

static void opening(surface_t *surface,uint64_t time)
{
    rdpq_attach(surface,NULL);
    rdpq_clear(RGBA32(7,11,20,255));
    picture_draw(TITLE_ART,0,0,1);
    const int progress=(int)(time*270/OPENING_MS);
    panel(25,220,270,1,RGBA32(62,82,99,255));
    panel(25,220,progress,1,RGBA32(108,199,222,255));
    caption(64,214,"A SHOWCASE        START ROSTER");
    scene_end();
}

static float entrance_side(FighterModel model)
{
    return model==VOLT_MODEL?-1.0f:model==ATLAS_MODEL?1.0f:.52f;
}

static Wrestler entrance_actor(FighterModel model,float t,FighterDirection *direction)
{
    const float side=entrance_side(model);
    if(t<5.2f){
        const float step=t*(model==ATLAS_MODEL?7.6f:model==RELAMPAGO_MODEL?10.7f:9.9f);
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
    else if(model==RELAMPAGO_MODEL)
        *direction=(FighterDirection){SHOWBOAT,0,clampf((t-8)/2.20f,0,1),t};
    else
        *direction=(FighterDirection){model==ATLAS_MODEL?ATLAS_STOMP:VOLT_SALUTE,0,
                   model==ATLAS_MODEL?pose*(.79f+.21f*sinf((t-8)*7)):pose,t};
    return (Wrestler){.x=side*(.39f+walk*1.30f),.z=-2.68f+walk*.9f,
                      .angle=1.57f+side*walk*.52f,.step=t*9.1f,.walk=t<8?1:0};
}

static Camera entrance_camera(const Wrestler *w,FighterModel model,float t)
{
    const float side=entrance_side(model);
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

static void nameplate(const WrestlerProfile *profile,bool bio,bool showcase)
{
    panel(8,9,180,36,RGBA32(12,16,26,255));
    panel(8,9,2,36,profile->accent);
    picture_draw(profile->portrait,14,11,1);
    caption(52,20,profile->entrance);
    caption(52,30,profile->name);
    caption(52,40,profile->billing);
    if(bio){
        panel(12,143,296,86,RGBA32(12,16,26,255));
        panel(12,143,296,2,profile->accent);
        caption(23,157,profile->signature);
        for(int i=0;i<4;++i)caption(23,170+i*11,profile->story[i]);
        caption(23,223,showcase?"B Resume       A Next       START Roster":
                                 "B Resume       A Next       START Match");
    }else{
        panel(12,209,296,20,RGBA32(12,16,26,255));
        panel(12,209,296,1,profile->accent);
        caption(23,222,showcase?"B Bio         A Next        START Roster":
                                 "B Bio         A Next        START Match");
    }
}

static FighterModel entrance_model(const Show *show)
{
    return show->showcase?(FighterModel)show->entrance_slot:show->lineup[show->entrance_slot];
}

static void entrance(surface_t *surface,const Show *show,uint64_t time)
{
    const FighterModel model=entrance_model(show);
    const WrestlerProfile *profile=&profiles[model];
    const float t=time/1000.0f;
    FighterDirection direction;
    const Wrestler actor=entrance_actor(model,t,&direction);
    const Camera camera=entrance_camera(&actor,model,t);
    scene_begin(surface,camera.eye,camera.target,camera.focal,camera.center_y,profile->backdrop);
    arena_draw(model,t);
    if(t<5.2f)arena_effects(model,t);
    fighter_draw(&actor,model,direction);
    scene_flush();
    nameplate(profile,show->bio,show->showcase);
    scene_end();
}

static void roster_select(surface_t *surface,const Show *show)
{
    const color_t background=RGBA32(9,14,24,255), border=RGBA32(45,60,74,255);
    const color_t panel_body=RGBA32(16,24,37,255), block=RGBA32(20,31,46,255);
    const FighterModel selected=show->lineup[show->selecting];
    rdpq_attach(surface,NULL);
    rdpq_clear(background);
    panel(9,12,302,2,profiles[selected].accent);
    rdpq_text_printf(NULL,DISPLAY_FONT,12,36,"SELECT PLAYER %d",show->selecting+1);
    for (int i=0; i<ROSTER_COUNT; ++i) {
        const WrestlerProfile *p=&profiles[i];
        const int x=9+i*103;
        const bool active=i==selected;
        panel(x,48,96,123,active?p->accent:border);
        panel(x+2,50,92,119,panel_body);
        panel(x+12,58,72,72,block);
        picture_draw(p->portrait,x+16,62,2);
        caption(x+7,145,p->name);
        if (show->lineup[0]==i) caption(x+8,162,"P1");
        if (show->lineup[1]==i) caption(x+72,162,"P2");
    }
    rdpq_text_printf(NULL,DISPLAY_FONT,12,191,"Controller port %d plays this wrestler",show->selecting+1);
    caption(12,212,"D-pad / Stick Move     A Confirm");
    caption(12,227,"B Back                 START Fight");
    scene_end();
}

static FighterModel next_model(FighterModel model,int side)
{
    return (model+side+ROSTER_COUNT)%ROSTER_COUNT;
}

static void change_pick(Show *show,int side)
{
    if (!side) return;
    const int player=show->selecting;
    FighterModel picked=next_model(show->lineup[player],side);
    if (picked==show->lineup[1-player]) {
        if (player==0) show->lineup[1]=next_model(picked,side);
        else picked=next_model(picked,side);
    }
    show->lineup[player]=picked;
}

static int roster_direction(Show *show,const ControllerSample *sample)
{
    const int x1=sample->held[0].stick_x;
    const int x2=sample->held[1].stick_x;
    const int x=abs(x1)>=abs(x2)?x1:x2;
    const int axis=x>43?1:x<-43?-1:0;
    const int moved=axis!=show->axis?axis:0;
    show->axis=axis;
    const bool left=sample->pressed[0].d_left||sample->pressed[1].d_left;
    const bool right=sample->pressed[0].d_right||sample->pressed[1].d_right;
    return left||right?(int)right-(int)left:moved;
}

static Camera resting_camera(void)
{
    return (Camera){{1.36f,2.45f,4.54f},{0,1.00f,0},264,114};
}

static void place_pin(Wrestler actors[FIGHTERS], int pinning,FighterModel defender)
{
    Wrestler *cover=&actors[pinning], *down=&actors[1-pinning];
    down->angle=atan2f(cover->z-down->z,cover->x-down->x);
    const float front_x=cosf(down->angle), front_z=sinf(down->angle);
    const float span=profiles[defender].height;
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

static void meter(const Wrestler *w,int player,const WrestlerProfile *profile)
{
    const int x=player?204:12;
    const color_t accent=profile->accent;
    panel(x,200,104,28,RGBA32(13,19,29,255));
    panel(x,200,104,2,accent);
    picture_draw(profile->portrait,x+3,204,.67f);
    caption(x+29,213,profile->name);
    panel(x+29,219,69,4,RGBA32(52,62,78,255));
    panel(x+29,219,w->energy*69/100,4,accent);
}

static void match_hud(const Match *match,const FighterModel lineup[FIGHTERS])
{
    meter(&match->wrestler[0],0,&profiles[lineup[0]]);
    meter(&match->wrestler[1],1,&profiles[lineup[1]]);
    const unsigned secs=(unsigned)(match->frames/60);
    panel(126,200,68,27,RGBA32(13,19,29,255));
    rdpq_text_printf(NULL,DISPLAY_FONT,144,217,"%02u:%02u",secs/60,secs%60);
    if(match->pinning>=0 && match->winner<0){
        panel(135,178,50,17,RGBA32(13,19,29,255));
        rdpq_text_printf(NULL,DISPLAY_FONT,147,190,"PIN %d",1+match->pin_frames/50);
    }
    if(match->winner>=0){
        panel(76,15,168,34,RGBA32(13,19,29,255));
        rdpq_text_printf(NULL,DISPLAY_FONT,94,30,"%s WINS",profiles[lineup[match->winner]].name);
        caption(94,44,"START Rematch    B Roster");
    }
}

static void render_match(surface_t *surface,const Match *match,Show *show,uint64_t now)
{
    Camera *camera=&show->camera;
    Wrestler actors[FIGHTERS]={match->wrestler[0],match->wrestler[1]};
    if (match->pinning>=0) place_pin(actors,match->pinning,show->lineup[1-match->pinning]);
    track_match(camera,actors,match->pinning);
    const float t=(now%60000)/1000.0f;
    scene_begin(surface,camera->eye,camera->target,camera->focal,camera->center_y,RGBA32(10,16,30,255));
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
        const FighterModel model=show->lineup[i];
        if (i==match->winner && model==RELAMPAGO_MODEL) {
            action=CELEBRATE;
            phase=clampf((now-show->won_at)/3375.0f,0,1);
            actor.angle=1.35f;
        }
        fighter_draw(&actor,model,(FighterDirection){action,0,phase,t});
    }
    scene_flush();
    match_hud(match,show->lineup);
    scene_end();
}

static void begin_match(Show *show,Match *match,uint64_t time)
{
    match_reset(match);
    for (int i=0; i<FIGHTERS; ++i) {
        match->wrestler[i].authored_motion=show->lineup[i]==RELAMPAGO_MODEL;
        show->input[i]=(Input){0};
    }
    show->segment=MATCH;
    show->bio=false;
    show->next_tick=time;
    show->camera=resting_camera();
    sound_score(CROWD_LOOP);
    sound_bell();
}

static void begin_roster(Show *show)
{
    show->segment=SELECT_WRESTLER;
    show->selecting=0;
    show->axis=0;
    sound_score(OPENING_SCORE);
}

static void begin_entrance(Show *show,int slot,bool showcase,uint64_t now)
{
    show->segment=ENTRANCE;
    show->entrance_slot=slot;
    show->showcase=showcase;
    show->started=now;
    show->bio=false;
    sound_score(profiles[entrance_model(show)].theme);
}

static void update_match(Match *match,Show *show,uint64_t now)
{
    Input *input=show->input;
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
        if (previous_winner<0 && match->winner>=0) {
            show->won_at=now/1000;
            sound_bell();
        }
        show->next_tick+=MATCH_STEP_US;
    }
}

static void controller_input(Input *input,joypad_inputs_t state,joypad_buttons_t pressed)
{
    const int dpad_x=(int)state.btn.d_right-(int)state.btn.d_left;
    const int dpad_z=(int)state.btn.d_down-(int)state.btn.d_up;
    if (dpad_x || dpad_z) {
        const float scale=dpad_x && dpad_z?.70710678f:1.0f;
        input->x=dpad_x*scale;
        input->z=dpad_z*scale;
    } else {
        input->x=state.stick_x/85.0f;
        input->z=-state.stick_y/85.0f;
    }
    input->strike|=pressed.a; input->grapple|=pressed.b;
    input->pin|=pressed.z; input->reset|=pressed.start;
}

static void process_controllers(Show *show,Match *match,const ControllerSample *sample)
{
    const uint64_t now=sample->time/1000;
    const joypad_buttons_t first=sample->pressed[0], second=sample->pressed[1];
    const bool start=first.start||second.start, next=first.a||second.a, back=first.b||second.b;
    switch (show->segment) {
    case OPENING:
        if (start) begin_roster(show);
        else if (now-show->started>=OPENING_MS || next) begin_entrance(show,0,true,now);
        break;
    case SELECT_WRESTLER:
        change_pick(show,roster_direction(show,sample));
        if (back) {
            if (show->selecting==1) show->selecting=0;
            else {
                show->segment=OPENING;
                show->started=now;
            }
        } else if (start) begin_match(show,match,sample->time);
        else if (next) {
            if (show->selecting==0) show->selecting=1;
            else begin_entrance(show,0,false,now);
        }
        break;
    case ENTRANCE: {
        if (start) {
            if (show->showcase) begin_roster(show);
            else begin_match(show,match,sample->time);
            break;
        }
        if (back) {
            if (show->bio) show->started+=now-show->paused;
            else show->paused=now;
            show->bio=!show->bio;
        }
        const uint64_t elapsed=(show->bio?show->paused:now)-show->started;
        if (next || (!show->bio && elapsed>=ENTRANCE_MS)) {
            const int limit=show->showcase?ROSTER_COUNT:FIGHTERS;
            const int following=show->entrance_slot+1;
            if (following<limit) begin_entrance(show,following,show->showcase,now);
            else if (show->showcase) begin_roster(show);
            else begin_match(show,match,sample->time);
        }
        break;
    }
    case MATCH:
        if (match->winner>=0 && back) {
            begin_roster(show);
            break;
        }
        for (int i=0; i<FIGHTERS; ++i)
            controller_input(&show->input[i],sample->held[i],sample->pressed[i]);
        update_match(match,show,sample->time);
        break;
    }
}

int main(void)
{
    Match match;
    display_init(RESOLUTION_320x240,DEPTH_16_BPP,3,GAMMA_NONE,FILTERS_RESAMPLE_ANTIALIAS);
    rdpq_init();
    scene_init();
    rdpq_text_register_font(DISPLAY_FONT,rdpq_font_load_builtin(FONT_BUILTIN_DEBUG_VAR));
    joypad_init();
    sound_init();
    Show show={.segment=OPENING,.lineup={VOLT_MODEL,ATLAS_MODEL},
               .started=get_ticks_ms(),.camera=resting_camera()};
    sound_score(OPENING_SCORE);
    register_VI_handler(capture_controllers);
    while (true) {
        surface_t *surface=display_get();
        ControllerSample sample;
        while (read_controllers(&sample)) process_controllers(&show,&match,&sample);
        sound_tick();
        const uint64_t now=get_ticks_ms();
        switch (show.segment) {
        case OPENING:
            opening(surface,now-show.started<OPENING_MS?now-show.started:OPENING_MS);
            break;
        case SELECT_WRESTLER:
            roster_select(surface,&show);
            break;
        case ENTRANCE:
            entrance(surface,&show,(show.bio?show.paused:now)-show.started);
            break;
        case MATCH:
            render_match(surface,&match,&show,now);
            break;
        }
    }
}
