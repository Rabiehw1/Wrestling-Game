#include <libdragon.h>
#include <stdbool.h>
#include <stdlib.h>
#include "arena.h"
#include "fighter.h"
#include "match.h"
#include "opponent.h"
#include "roster.h"
#include "scene.h"
#include "sound.h"

enum { DISPLAY_FONT = 1, OPENING_MS = 3900, ENTRANCE_MS = 10300 };
enum { MATCH_STEP_US = (1000000 + MATCH_HZ/2)/MATCH_HZ, MAX_CATCH_UP_STEPS = 16, CONTROLLER_SAMPLES = 32 };

typedef struct {
    uint64_t time;
    joypad_inputs_t held[FIGHTERS];
    joypad_buttons_t pressed[FIGHTERS], released[FIGHTERS];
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
        sample.released[i]=joypad_get_buttons_released((joypad_port_t)i);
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
    bool bio, showcase, local_players;
    CpuLevel cpu_level;
    CpuOpponent opponent;
    uint64_t started, paused, next_tick, won_at, camera_at, slam_at;
    Camera camera;
    Input input[FIGHTERS];
    bool stick_active[FIGHTERS];
    uint64_t pose_until;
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
        *direction=(FighterDirection){power?ATLAS_STOMP:VOLT_SALUTE,0,
                   power?pose*(.79f+.21f*sinf((t-8)*7)):pose,t};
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
    if (time+show->started<show->pose_until) {
        actor.move=match_presentation(model,false);
        direction.action=VOLT_SALUTE;
        direction.phase=1;
    }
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
    caption(12,36,show->selecting==0?"SELECT PLAYER 1":show->local_players?"SELECT PLAYER 2":"SELECT CPU WRESTLER");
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
        if (show->lineup[1]==i) caption(x+18,129,show->local_players?"P2":"CPU");
    }
    panel(10,144,300,32,panel_body);
    panel(10,144,3,32,profiles[selected].accent);
    caption(19,157,profiles[selected].name);
    caption(19,169,profiles[selected].signature);
    caption(141,157,profiles[selected].billing);
    static const char *const levels[CPU_LEVELS]={"Easy","Standard","Hard"};
    if (show->local_players) caption(12,188,"LOCAL 2 PLAYER     L Change mode");
    else rdpq_text_printf(NULL,DISPLAY_FONT,12,188,"VS CPU  %s     L Mode   R Level",levels[show->cpu_level]);
    caption(12,207,"D-pad / Stick Pick    A Confirm    B Back");
    caption(12,226,"START Fight");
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

static void track_match(Camera *camera,const Wrestler actors[FIGHTERS],int pinning,float elapsed)
{
    const Wrestler *a=&actors[0], *b=&actors[1];
    const float dx=b->x-a->x,dz=b->z-a->z;
    const float mx=(a->x+b->x)*.5f,mz=(a->z+b->z)*.5f;
    const float distance=sqrtf(dx*dx+dz*dz);
    float extra=clampf((distance-1.12f)*.36f,0,1.6f);
    V3 aim=v3(mx,1.01f,mz);
    if (pinning>=0) {
        const Wrestler *down=&actors[1-pinning];
        aim=v3(down->x,.57f,down->z);
        extra+=.53f;
    }
    for (int i=0;i<2;++i) {
        const Wrestler *lead=&actors[i];
        if (!lead->playing) continue;
        const bool high=lead->playing==PAIR_HighArc || lead->playing==PAIR_ThunderFall ||
                        lead->playing==PAIR_VerticalSuplex;
        const float remaining=moves[lead->move].timing.contact-lead->age;
        extra+=high?1.0f:.53f;
        if (high) aim.y+=.48f*smooth((remaining+10)/25.0f);
    }
    const V3 from=vadd(aim,v3(1.39f+extra*.18f,1.30f+extra*.25f,3.97f+extra*1.40f));
    camera->eye=vmix(camera->eye,from,1-expf(-3.8f*elapsed));
    camera->target=vmix(camera->target,aim,1-expf(-5.0f*elapsed));
}

static void meter(const Wrestler *w,int player,const WrestlerProfile *profile, const Move *finisher)
{
    const int x=player?184:12;
    const color_t accent=profile->accent;
    const color_t dim=RGBA32(61,71,89,255), damage=RGBA32(235,148,77,255);
    panel(x,203,124,31,RGBA32(13,19,29,255));
    panel(x,203,124,1,accent);
    picture_draw(profile->portrait,x+4,208,.58f);
    caption(x+26,213,profile->name);
    caption(x+26,223,"Momentum");
    panel(x+78,218,42,4,dim);
    panel(x+78,218,w->momentum*42/MOMENTUM_LIMIT,4,
          w->momentum>=finisher->cost?RGBA32(255,221,123,255):accent);
    static const char *const labels[BODY_PARTS]={"H","A","B","L"};
    for (int i=0;i<BODY_PARTS;++i) {
        const int part=x+26+i*24;
        caption(part,232,labels[i]);
        panel(part+7,227,13,2,dim);
        panel(part+7,227,(w->wear[i]*13+WEAR_LIMIT-1)/WEAR_LIMIT,2,damage);
    }
}

static const char *action_caption(const Match *match,int player)
{
    const Wrestler *w=&match->wrestler[player];
    const Move *finisher=&moves[wrestler_styles[match->config.lineup[player]].finisher];
    const char *hint=match_state_hint(match,player);
    if (hint && match->hold.owner>=0) return hint;
    if (match_counter_open(match,player)) return "L   Reverse";
    if (w->charge) return "Release quick / Hold strong";
    if (w->cue_left) {
        switch(w->cue) {
        case REVERSED: return "Reversal";
        case MISSED_COUNTER: return "Counter missed";
        case KICKED_OUT: return "Kickout";
        case LOST_GRIP: return "Grip broken";
        case FIRED_UP: return "Fired up";
        case WON_STRUGGLE: return "Won the tie-up";
        case NO_CUE: break;
        }
    }
    if (w->move!=NO_MOVE) return moves[w->move].name;
    if (hint) return hint;
    if (match_can_pin(match,player)) return "L / Z   Cover";
    if (!w->stagger && !w->down && w->momentum>=finisher->cost) return "R   Finisher ready";
    return NULL;
}

static void pin_meter(const Match *match)
{
    const Pin *pin=&match->pin;
    const int duration=match->config.rules->count_ticks;
    const int phase=pin->ticks%duration;
    const KickoutWindow window=match_kickout_window(match);
    const bool open=phase>=window.first && phase<=window.last;
    rdpq_text_printf(NULL,DISPLAY_FONT,111,25,"COUNT %d OF %d",
                     1+pin->ticks/duration,match->config.rules->pin_counts);
    caption(111,36,pin->attempted && phase>0 ? "Kickout missed" :
                   open ? "B   Kick out" : "Press B in gold");
    const int x=109, width=102;
    const int first=x+window.first*width/duration;
    const int last=x+(window.last+1)*width/duration;
    panel(x,41,width,5,RGBA32(63,74,95,255));
    panel(first,41,last-first,5,RGBA32(244,181,68,255));
    panel(x+phase*width/duration,39,2,9,RGBA32(235,247,254,255));
}

static void match_hud(const Match *match,const FighterModel lineup[FIGHTERS])
{
    const color_t dark=RGBA32(13,19,29,255);
    for (int i=0;i<FIGHTERS;++i) {
        const Move *finisher=&moves[wrestler_styles[lineup[i]].finisher];
        meter(&match->wrestler[i],i,&profiles[lineup[i]],finisher);
    }
    const unsigned secs=match->frames/MATCH_HZ;
    panel(140,203,40,18,dark);
    rdpq_text_printf(NULL,DISPLAY_FONT,146,215,"%02u:%02u",secs/60,secs%60);
    if (match->result.winner>=0) {
        panel(76,15,168,42,dark);
        rdpq_text_printf(NULL,DISPLAY_FONT,96,31,"%s WINS",profiles[lineup[match->result.winner]].name);
        caption(96,42,match->result.finish==SUBMISSION?"By submission":"By pinfall");
        caption(87,53,"START Rematch    B Roster");
    } else if (match->pin.cover>=0) {
        panel(100,13,120,38,dark);
        pin_meter(match);
    } else {
        for (int i=0;i<FIGHTERS;++i) {
            const Wrestler *w=&match->wrestler[i];
            const char *cue=action_caption(match,i);
            if (!cue) continue;
            const int x=i?168:12;
            panel(x,188,140,13,dark);
            caption(x+5,197,cue);
            if (w->charge)
                panel(x,199,140*w->charge/match_hold_ticks(w),1,profiles[lineup[i]].accent);
        }
        if (match->clinch.owner>=0 && match->wrestler[match->clinch.owner].move==NO_MOVE) {
            panel(40,11,240,31,dark);
            rdpq_text_printf(NULL,DISPLAY_FONT,49,24,"P%d  %s CLINCH",match->clinch.owner+1,
                             match->clinch.tier==STRONG_GRAPPLE?"STRONG":"QUICK");
            caption(49,36,"Dir + A / B     Strong + stick: special");
            panel(40,40,240*match->clinch.left/76,2,profiles[lineup[match->clinch.owner]].accent);
        }
    }
}

static void render_match(surface_t *surface,const Match *match,Show *show,uint64_t now)
{
    Camera *camera=&show->camera;
    Wrestler actors[FIGHTERS]={match->wrestler[0],match->wrestler[1]};
    const int winner=match->result.winner;
    const int cover=winner<0?match->pin.cover:-1;
    const int clinch=match->clinch.owner;
    if (cover>=0) {
        const Wrestler *down=&actors[1-cover];
        actors[cover].x=down->x-sinf(down->angle)*.42f;
        actors[cover].z=down->z+cosf(down->angle)*.42f;
    }
    if (match->hold.owner>=0) {
        Wrestler *holder=&actors[match->hold.owner], *target=&actors[1-match->hold.owner];
        float along=target->ground==SEATED?.1f:match->hold.target==LEGS?.25f:1.22f;
        float dx=cosf(target->angle), dz=sinf(target->angle);
        float x=target->x-dx*along, z0=target->z-dz*along;
        float side=z0*dx-x*dz>0?-1:1;
        float reach=.56f+.045f*sinf(match->hold.ticks*.21f);
        holder->x=x-dz*reach*side;
        holder->z=z0+dx*reach*side;
        holder->angle=atan2f(z0-holder->z,x-holder->x);
    }
    const float elapsed=show->camera_at?clampf((now-show->camera_at)/1000.0f,0,.25f):1.0f/60;
    show->camera_at=now;
    track_match(camera,actors,cover,elapsed);
    const float t=(now%60000)/1000.0f;
    // Keep the impact visible even when one rendered frame spans several match ticks.
    const float slam_age=show->slam_at?(now-show->slam_at)/280.0f:1;
    const float slam_offset=slam_age<1?2.6f*(1-slam_age)*cosf(slam_age*9):0;
    scene_begin(surface,camera->eye,camera->target,camera->focal,camera->center_y+slam_offset,RGBA32(10,16,30,255));
    arena_draw(-1,t);
    const float mid=(actors[0].x+actors[1].x)*.5f, z=(actors[0].z+actors[1].z)*.5f;
    if (!actors[0].assisting && !actors[1].assisting) referee_draw(clampf(mid-1.72f,-2.72f,2.72f),clampf(z-1.31f,-2.66f,2.6f),t,
                 cover>=0?match->pin.ticks:-1);

    for (int i=0;i<FIGHTERS;++i) {
        if (recorded_draw(match,i)) continue;
        Wrestler actor=actors[i];
        const FighterModel model=show->lineup[i];
        FighterDirection direction={.action=IN_RING,.time=t};
        if (cover>=0) {
            direction.action=cover==i?PIN_COVER:PINNED;
        } else if (winner>=0) {
            direction.action=winner!=i?PINNED:model==RELAMPAGO_MODEL?CELEBRATE:
                             (model==ATLAS_MODEL || model==THUNDER_MODEL)?ATLAS_STOMP:VOLT_SALUTE;
            direction.phase=clampf((now-show->won_at)/2400.0f,0,1);
            if (winner==i) actor.angle=1.35f;
        } else if (clinch>=0) {
            direction.action=clinch==i?CLINCH_ATTACK:CLINCH_RECEIVE;
            direction.phase=clampf((76-match->clinch.left)/13.0f,.65f,1);
            const Wrestler *attacker=&match->wrestler[clinch];
            const Move *move=&moves[attacker->move];
            if (clinch!=i && move->position==CLINCH_MOVE) {
                const float startup=clampf(attacker->age/(float)move->timing.contact,0,1);
                direction.phase=1;
                if (move->tier==STRONG_GRAPPLE)
                    direction.lift=sinf(startup*3.14159f)*(move->animation==ANIM_SWEEP?.17f:.52f);
            }
            actor.x+=(actors[1-i].x-actor.x)*.10f;
            actor.z+=(actors[1-i].z-actor.z)*.10f;
        } else {
            const Wrestler *attacker=&match->wrestler[1-i];
            if (attacker->move==FURNACE_DROP && attacker->age>=19 &&
                attacker->age<moves[FURNACE_DROP].timing.contact && match_attack_reaches(match,1-i)) {
                direction.action=CLINCH_RECEIVE;
                direction.phase=.85f;
                direction.lift=sinf((attacker->age-18)*3.14159f/11)*.52f;
            }
        }
        if (winner<0 && match->hold.owner>=0) {
            direction.action=match->hold.owner==i?PIN_COVER:IN_RING;
            direction.phase=.9f;
        }
        if (winner==i && actor.move==match_presentation(model,true)) {
            direction.action=VOLT_SALUTE;
            direction.phase=.85f+.15f*sinf(t*8);
        }
        if (actor.zone==FLOOR_ZONE) direction.lift-=.80f;
        if (actor.zone==PERCHED) direction.lift+=1.24f;
        if (moves[actor.move].position==DIVE_MOVE && actor.age<=moves[actor.move].timing.contact)
            direction.lift=actor.lift;
        if (actor.assisting && winner<0) {
            Wrestler helper=actor;
            const Wrestler *target=&actors[1-i];
            const bool opposite=moves[actor.move].context==CTX_TEAM_SANDWICH;
            float x=opposite?target->x*2-actor.x:actor.x-sinf(actor.angle)*.86f;
            float z=opposite?target->z*2-actor.z:actor.z+cosf(actor.angle)*.86f;
            helper.x=clampf(x,-2.96f,2.96f);
            helper.z=clampf(z,-2.96f,2.96f);
            helper.angle=atan2f(target->z-helper.z,target->x-helper.x);
            FighterModel partner=VOLT_MODEL;
            while (partner==model || partner==show->lineup[1-i]) ++partner;
            fighter_draw(&helper,partner,(FighterDirection){.action=CLINCH_ATTACK,.phase=1,.time=t});
        }
        if (actor.ground==PRONE && actor.down && direction.action==IN_RING)
            actor.angle+=3.14159265f;
        fighter_draw(&actor,model,direction);
    }
    scene_flush();
    match_hud(match,show->lineup);
    scene_finish(match_frame_ready,surface);
}

static void begin_match(Show *show,Match *match,uint64_t time)
{
    match_start(match,(MatchConfig){.lineup={show->lineup[0],show->lineup[1]},.rules=&singles_rules});
    cpu_start(&show->opponent, 1+show->lineup[0]*31+show->lineup[1]*7+show->cpu_level);
    for (int i=0;i<FIGHTERS;++i) {
        show->input[i]=(Input){0};
        show->stick_active[i]=false;
    }
    show->segment=MATCH;
    show->bio=false;
    show->won_at=show->camera_at=show->slam_at=0;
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
    show->pose_until=0;
    sound_score(profiles[entrance_model(show)].theme);
}

static void update_match(Match *match,Show *show,uint64_t now)
{
    // Catch up the simulation before applying a new VI sample. An edge belongs to one tick.
    const uint64_t budget=(MAX_CATCH_UP_STEPS-1)*MATCH_STEP_US;
    if (now>show->next_tick+budget) show->next_tick=now-budget;
    while (now>=show->next_tick) {
        Input step[FIGHTERS]={show->input[0],show->input[1]};
        if (!show->local_players) step[1]=cpu_input(&show->opponent,match,show->cpu_level);
        const unsigned events=match_update(match,step);
        if (events&MATCH_SLAM) show->slam_at=show->next_tick/1000;
        for(int i=0;i<FIGHTERS;++i) {
            Input *input=&show->input[i];
            *input=(Input){.x=input->x,.z=input->z,.grapple_held=input->grapple_held,
                           .strike_held=input->strike_held,.run=input->run,
                           .duck=input->duck,.assist=input->assist};
        }
        if (events&(MATCH_SLAM|MATCH_COUNTER|MATCH_KICKOUT)) sound_hit(true);
        else if (events&(MATCH_STRIKE|MATCH_COUNT)) sound_hit(false);
        if (events&MATCH_BELL) {
            sound_bell();
            if (match->result.winner>=0) {
                show->won_at=now/1000;
            } else {
                show->camera=resting_camera();
                show->camera_at=show->slam_at=0;
                cpu_start(&show->opponent,show->opponent.random);
            }
        }
        show->next_tick+=MATCH_STEP_US;
    }
}

static void controller_input(Show *show,const Match *match,int player,joypad_inputs_t state,
                             joypad_buttons_t pressed,joypad_buttons_t released)
{
    Input *input=&show->input[player];
    const int dpad_x=(int)state.btn.d_right-(int)state.btn.d_left;
    const int dpad_z=(int)state.btn.d_down-(int)state.btn.d_up;
    if (dpad_x || dpad_z) {
        const float scale=dpad_x && dpad_z?.70710678f:1.0f;
        input->x=dpad_x*scale;
        input->z=dpad_z*scale;
    } else {
        input->x=input->z=0;
    }
    input->grapple|=pressed.a;
    input->grapple_released|=released.a;
    input->grapple_held=state.btn.a;
    input->strike|=pressed.b;
    input->strike_released|=released.b;
    input->strike_held=state.btn.b;
    input->run=state.btn.c_down || pressed.c_down;
    input->cross|=pressed.c_up;
    input->change|=pressed.c_left;
    input->whip|=pressed.c_down;
    input->assist=state.btn.c_right || pressed.c_right;
    input->duck=state.btn.z && !match_can_pin(match,player);
    const bool cover=match_can_pin(match,player);
    const bool incoming=match->wrestler[1-player].move!=NO_MOVE;
    const bool release=match->hold.owner==player || match->clinch.owner==player;
    const bool counter=incoming || match->wrestler[player].state==CORNERED;
    input->pin|=(pressed.z || pressed.l) && cover;
    input->reverse|=pressed.l && !cover;
    input->counter|=pressed.r && counter;
    input->release|=pressed.r && release;
    const bool tilt=abs(state.stick_x)>55 || abs(state.stick_y)>55;
    if (tilt && !show->stick_active[player]) {
        input->gesture=abs(state.stick_x)>abs(state.stick_y)?2:state.stick_y>0?1:3;
        if (match->wrestler[1-player].down && match->wrestler[player].zone==MAT)
            input->finish=true;
    }
    input->finish|=pressed.r && !counter && !release;
    show->stick_active[player]=tilt;
    input->reset|=pressed.start;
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
        if (first.l || second.l) show->local_players=!show->local_players;
        if (!show->local_players && (first.r || second.r)) show->cpu_level=(show->cpu_level+1)%CPU_LEVELS;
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
        if (abs(sample->held[0].stick_y)>55 || abs(sample->held[0].stick_x)>55) {
            MoveId id=match_presentation(entrance_model(show),false);
            show->pose_until=now+moves[id].timing.duration*1000/MATCH_HZ;
        }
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
        if (match->result.winner>=0 && back) {
            begin_roster(show);
            break;
        }
        if (sample->time>=show->next_tick+MATCH_STEP_US)
            update_match(match,show,sample->time-MATCH_STEP_US);
        for (int i=0; i<FIGHTERS; ++i)
            controller_input(show,match,i,sample->held[i],sample->pressed[i],sample->released[i]);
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
               .started=get_ticks_ms(),.camera=resting_camera(),.cpu_level=STANDARD_CPU};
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
