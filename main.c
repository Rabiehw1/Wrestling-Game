#include <libdragon.h>
#include <stdbool.h>
#include <stdlib.h>
#include "arena.h"
#include "controls.h"
#include "fighter.h"
#include "match.h"
#include "roster.h"
#include "scene.h"
#include "sound.h"

enum { DISPLAY_FONT = 1, OPENING_MS = 3900, ENTRANCE_MS = 10300 };
enum { MATCH_STEP_US = (1000000 + MATCH_HZ/2)/MATCH_HZ, MAX_CATCH_UP_STEPS = 16, CONTROLLER_SAMPLES = 32 };

typedef struct {
    uint64_t time;
    joypad_inputs_t held[FIGHTERS];
    joypad_buttons_t pressed[FIGHTERS];
} ControllerSample;

static volatile ControllerSample controller_samples[CONTROLLER_SAMPLES];
static volatile unsigned sample_read, sample_write;

// Once the RDP finishes a match frame, the VI handler schedules it for scanout.
// Four display buffers let rendering absorb a longer frame without changing the cadence.
enum { DISPLAY_BUFFERS=4 };
static surface_t *volatile complete_frames[DISPLAY_BUFFERS];
static volatile unsigned complete_read, complete_write, video_ticks;

static void match_frame_ready(void *surface)
{
    complete_frames[complete_write%DISPLAY_BUFFERS]=surface;
    ++complete_write;
}

static void capture_controllers(void)
{
    // The SDK starts one asynchronous Joybus read per VI. Poll its latest
    // completed read here so drawing the next frame cannot swallow a tap.
    if ((++video_ticks&1)==0 && complete_read!=complete_write) {
        display_show(complete_frames[complete_read%DISPLAY_BUFFERS]);
        ++complete_read;
    }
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
    uint64_t started, paused, next_tick, camera_at;
    Camera camera;
    Input input[FIGHTERS];
    bool stick_active[FIGHTERS];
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
    return model==VOLT_MODEL?-1.0f:model==ATLAS_MODEL?1.0f:model==BLAZE_MODEL?-.72f:model==THUNDER_MODEL?.83f:.52f;
}

static Wrestler entrance_actor(FighterModel model,float t,FighterDirection *direction)
{
    const float side=entrance_side(model);
    const bool power=model==ATLAS_MODEL || model==THUNDER_MODEL;
    if(t<5.2f){
        const float step=t*(power?7.6f:model==RELAMPAGO_MODEL?10.7f:9.9f);
        *direction=(FighterDirection){WALK_ON,-.68f+sinf(step*2)*.019f,0,t,false};
        return (Wrestler){.x=side*.39f,.z=-11.3f+6.7f*t/5.2f,
                         .angle=1.57f+sinf(t*2)*.12f,.step=step,.walk=1};
    }
    if(t<6.7f){
        const float travel=smooth((t-5.2f)/1.5f);
        *direction=(FighterDirection){STEP_IN,-.68f*(1-travel),travel,t,false};
        return (Wrestler){.x=side*.39f,.z=-4.6f+travel*1.92f,
                         .angle=1.57f,.step=t*10,.walk=1};
    }
    const float walk=smooth((t-6.7f)/1.3f), pose=smooth((t-8.0f)/.7f);
    if(t<8)
        *direction=(FighterDirection){WALK_ON,0,0,t,false};
    else if(model==RELAMPAGO_MODEL)
        *direction=(FighterDirection){SHOWBOAT,0,clampf((t-8)/2.20f,0,1),t,false};
    else
        *direction=(FighterDirection){power?ATLAS_STOMP:VOLT_SALUTE,0,
                   power?pose*(.79f+.21f*sinf((t-8)*7)):pose,t,false};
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
    Wrestler actor=entrance_actor(model,t,&direction);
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
    caption(12,36,show->selecting==0?"SELECT PLAYER 1":"SELECT PLAYER 2");
    for (int i=0; i<ROSTER_COUNT; ++i) {
        const WrestlerProfile *p=&profiles[i];
        const int x=10+i*61;
        const bool active=i==selected;
        panel(x,48,56,89,active?p->accent:border);
        panel(x+2,50,52,85,panel_body);
        panel(x+4,54,48,48,block);
        picture_draw(p->portrait,x+4,54,1.5f);
        const char *label=i==VOLT_MODEL?"VOLT":i==ATLAS_MODEL?"ATLAS":p->name;
        rdpq_text_print(&(rdpq_textparms_t){.align=ALIGN_CENTER,.width=56},
                        DISPLAY_FONT,x,116,label);
        if (show->lineup[0]==i) caption(x+20,129,"P1");
        if (show->lineup[1]==i) caption(x+18,129,"P2");
    }
    panel(10,144,300,32,panel_body);
    panel(10,144,3,32,profiles[selected].accent);
    caption(19,157,profiles[selected].name);
    caption(19,169,profiles[selected].signature);
    caption(141,157,profiles[selected].billing);
    caption(12,188,"P1 and P2 use controller ports 1 and 2");
    caption(12,207,"D-pad / Stick Pick    A Confirm    B Back");
    caption(12,226,"START Enter ring");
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

static void track_match(Camera *camera,const Match *match,float elapsed)
{
    const Wrestler *a=&match->wrestler[0], *b=&match->wrestler[1];
    const float dx=b->x-a->x,dz=b->z-a->z;
    const float mx=(a->x+b->x)*.5f,mz=(a->z+b->z)*.5f;
    const float distance=sqrtf(dx*dx+dz*dz);
    float extra=clampf((distance-1.12f)*.36f,0,1.6f);
    V3 aim=v3(mx,1.01f,mz);
    if (match->clinch.owner>=0) {
        const Wrestler *lead=&match->wrestler[match->clinch.owner];
        const Move *move=&moves[lead->move];
        if (move->pair) {
            const bool high=move->pair==PAIR_HighArc || move->pair==PAIR_ThunderFall ||
                            move->pair==PAIR_VerticalSuplex;
            extra+=high?1.0f:.53f;
            if (high) aim.y+=.48f*smooth((move->timing.contact-lead->age+10)/25.0f);
        }
    }
    const V3 from=vadd(aim,v3(1.39f+extra*.18f,1.30f+extra*.25f,3.97f+extra*1.40f));
    camera->eye=vmix(camera->eye,from,1-expf(-3.8f*elapsed));
    camera->target=vmix(camera->target,aim,1-expf(-5.0f*elapsed));
}

static void match_hud(const Match *match, const Input input[FIGHTERS])
{
    const Clinch *g=&match->clinch;
    const color_t dark=RGBA32(13,19,29,255);
    for (int i=0;i<FIGHTERS;++i) {
        const int x=i?168:12;
        const WrestlerProfile *profile=&profiles[match->lineup[i]];
        const Wrestler *w=&match->wrestler[i];
        panel(x,205,140,24,dark);
        panel(x,205,140,1,profile->accent);
        picture_draw(profile->portrait,x+3,208,.58f);
        rdpq_text_printf(NULL,DISPLAY_FONT,x+26,216,"P%d  %s",i+1,profile->name);
        const char *action=w->move!=NO_MOVE ? moves[w->move].name :
                           w->rise ? "Getting up" : w->recoil ? "Hit" :
                           g->owner>=0 ? "Grapple" : w->walk>.1f ? "Walk" : "Ready";
        caption(x+26,226,action);
    }
    if (g->owner<0) {
        panel(12,189,296,14,dark);
        caption(20,199,"D-pad / Stick  Walk     B  Punch     A  Grapple");
        return;
    }
    if (match->wrestler[g->owner].move!=NO_MOVE) return;

    const Input *in=&input[g->owner];
    const MoveId a=clinch_choice(match,in,true), b=clinch_choice(match,in,false);
    const MoveId signature=clinch_signature(match);
    const int height=signature!=NO_MOVE ? 40 : 29;
    panel(12,10,296,height,dark);
    rdpq_text_printf(NULL,DISPLAY_FONT,20,21,"P%d  %s %s%s     %s",g->owner+1,
                     g->strong?"STRONG":"QUICK",g->corner?"CORNER ":"",g->rear?"REAR":"FRONT",
                     g->corner?"":"D-pad changes moves");
    rdpq_text_printf(NULL,DISPLAY_FONT,20,33,"A  %s",moves[a].name);
    rdpq_text_printf(NULL,DISPLAY_FONT,169,33,"B  %s",moves[b].name);
    if (signature!=NO_MOVE)
        rdpq_text_printf(NULL,DISPLAY_FONT,20,44,"Stick  %s",moves[signature].name);
    panel(12,9+height,296*(CLINCH_TICKS-g->elapsed)/CLINCH_TICKS,1,
          profiles[match->lineup[g->owner]].accent);
}

static void render_match(surface_t *surface,const Match *match,Show *show,uint64_t now)
{
    Camera *camera=&show->camera;
    const float elapsed=show->camera_at?clampf((now-show->camera_at)/1000.0f,0,.25f):1.0f/60;
    show->camera_at=now;
    track_match(camera,match,elapsed);
    const float t=(now%60000)/1000.0f;
    scene_begin(surface,camera->eye,camera->target,camera->focal,camera->center_y,RGBA32(10,16,30,255));
    arena_draw(-1,t);
    const int owner=match->clinch.owner;
    for (int i=0;i<FIGHTERS;++i) {
        if (recorded_draw(match,i)) continue;
        FighterDirection direction={.action=IN_RING,.time=t};
        if (owner>=0) {
            direction.action=owner==i?CLINCH_ATTACK:CLINCH_RECEIVE;
            direction.phase=1;
            direction.rear=match->clinch.rear;
        }
        fighter_draw(&match->wrestler[i],match->lineup[i],direction);
    }
    scene_flush();
    match_hud(match,show->input);
    scene_finish(match_frame_ready,surface);
}

static void begin_match(Show *show,Match *match,uint64_t time)
{
    match_start(match,show->lineup);
    for (int i=0;i<FIGHTERS;++i) {
        show->input[i]=(Input){0};
        show->stick_active[i]=false;
    }
    show->segment=MATCH;
    show->bio=false;
    show->camera_at=0;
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
    // Catch up the simulation before applying a new VI sample. An edge belongs to one tick.
    const uint64_t budget=(MAX_CATCH_UP_STEPS-1)*MATCH_STEP_US;
    if (now>show->next_tick+budget) show->next_tick=now-budget;
    while (now>=show->next_tick) {
        const MatchEvent event=match_update(match,show->input);
        if (event!=MATCH_QUIET) sound_hit(event==MATCH_IMPACT);
        for (int i=0;i<FIGHTERS;++i) consume_buttons(&show->input[i]);
        show->next_tick+=MATCH_STEP_US;
    }
}

static void controller_input(Show *show,const Match *match,int player,
                             joypad_inputs_t state,joypad_buttons_t pressed)
{
    const PadSample pad={
        .dpad_x=(int)state.btn.d_right-(int)state.btn.d_left,
        .dpad_z=(int)state.btn.d_down-(int)state.btn.d_up,
        .stick_x=state.stick_x, .stick_y=state.stick_y,
        .a_pressed=pressed.a, .b_pressed=pressed.b, .a_down=state.btn.a
    };
    capture_input(&show->input[player],&show->stick_active[player],pad,&match->clinch,player);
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
        if (start) {
            begin_roster(show);
            break;
        }
        if (sample->time>=show->next_tick+MATCH_STEP_US)
            update_match(match,show,sample->time-MATCH_STEP_US);
        for (int i=0; i<FIGHTERS; ++i)
            controller_input(show,match,i,sample->held[i],sample->pressed[i]);
        update_match(match,show,sample->time);
        break;
    }
}

int main(void)
{
    static Match match;
    display_init(RESOLUTION_320x240,DEPTH_16_BPP,DISPLAY_BUFFERS,GAMMA_NONE,FILTERS_RESAMPLE_ANTIALIAS);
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
