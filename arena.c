#include "arena.h"
#include "scene.h"
#include "fighter_mesh.h"

static const color_t white={255,255,255,255};
static const color_t steel={111,126,145,255};
static const color_t rail={45,55,69,255};

static void crowd_panel(float x1,float z1,float x2,float z2,float base,
                        float height,int material,int flip,color_t shade)
{
    if(flip)scene_quad(v3(x2,base,z2),v3(x1,base,z1),v3(x1,base+height,z1),v3(x2,base+height,z2),material,shade);
    else scene_quad(v3(x1,base,z1),v3(x2,base,z2),v3(x2,base+height,z2),v3(x1,base+height,z1),material,shade);
}

static void stands(float x1,float z1,float x2,float z2,int side,int entrance,float time)
{
    const float shift=side%2?.49f:.18f;
    const float dx=x2-x1,dz=z2-z1;
    const int columns=9;
    const V3 across=vnorm(v3(dx,0,dz));
    const V3 back=v3(across.z,0,-across.x);
    for(int row=0;row<3;++row){
        const float offset=row*1.20f;
        const float floor=-.63f+row*1.10f;
        const float lift=row==0?1.27f:1.18f;
        const color_t dim=scene_shade(white,(entrance<0?1.16f:1.00f)-row*.17f);
        for(int i=0;i<columns;++i){
            if(side==0 && i>=3 && i<=5)continue;
            const float u=(float)i/columns, v=(float)(i+1)/columns;
            const float ax=x1+dx*u+back.x*offset,bx=x1+dx*v+back.x*offset;
            const float az=z1+dz*u+back.z*offset,bz=z1+dz*v+back.z*offset;
            const float bob=row==0?.023f*sinf(time*2.2f+i*1.8f+shift):0;
            crowd_panel(ax,az,bx,bz,floor+bob,lift,CROWD_0+(i+row+side)%3,
                        (i+side)&1,dim);
        }
        const V3 start=v3(x1+back.x*offset,floor-.055f,z1+back.z*offset);
        const V3 end=v3(x2+back.x*offset,floor-.055f,z2+back.z*offset);
        if(side==0) {
            scene_bar(start,vmix(start,end,1.0f/3),.065f,rail);
            scene_bar(vmix(start,end,2.0f/3),end,.065f,rail);
        } else scene_bar(start,end,.065f,rail);
    }
}

static void ring(void)
{
    const color_t soft_black=RGBA32(35,38,50,255);
    const color_t rope=RGBA32(173,48,45,255);
    const color_t canvas_trim=RGBA32(74,91,113,255);
    scene_box(v3(-3.58f,-.77f,-3.58f),v3(7.16f,.66f,7.16f),APRON,white);
    scene_box(v3(-3.54f,-.11f,-3.54f),v3(7.08f,.07f,7.08f),SOLID,canvas_trim);
    for(int z=0;z<2;++z)for(int x=0;x<2;++x){
        const float l=-3.53f+x*3.53f,n=-3.53f+z*3.53f;
        scene_quad(v3(l,0,n+3.53f),v3(l+3.53f,0,n+3.53f),
                   v3(l+3.53f,0,n),v3(l,0,n),CANVAS_0+2*z+x,white);
    }
    for(int dir=-1;dir<=1;dir+=2){
        const float p=dir*3.37f;
        for(int k=1;k<=3;++k){
            float y=.39f*k+.08f;
            scene_bar(v3(-3.37f,y,p),v3(3.37f,y,p),.043f,rope);
            scene_bar(v3(p,y,-3.37f),v3(p,y,3.37f),.043f,rope);
        }
        for(int j=-1;j<=1;j+=2){
            const float q=j*3.37f;
            scene_box(v3(p-.11f,-.29f,q-.11f),v3(.22f,1.78f,.22f),SOLID,soft_black);
            scene_box(v3(p-.12f,1.48f,q-.12f),v3(.24f,.075f,.24f),SOLID,steel);
            for(int k=1;k<=3;++k){
                const float y=.39f*k;
                const float px=p-.20f-(dir>0?.11f:0),pz=q-.20f-(j>0?.11f:0);
                scene_box(v3(px,y,pz),v3(.47f,.16f,.47f),SOLID,RGBA32(67,42,50,255));
                scene_box(v3(px+.05f,y+.035f,pz+.05f),v3(.38f,.095f,.38f),SOLID,RGBA32(101,44,49,255));
            }
        }
    }
    for (int i=0;i<3;++i) {
        const float z=-4.52f+i*.30f;
        scene_box(v3(-.62f,-.80f,z),v3(1.24f,.17f+.20f*i,.32f),RAMP,white);
    }
}

static void stage(void)
{
    const color_t wall=RGBA32(26,35,52,255);
    const color_t beam=RGBA32(84,101,119,255);
    const color_t light=RGBA32(166,199,213,255);
    scene_box(v3(-3.1f,-.86f,-12.6f),v3(6.2f,3.48f,.48f),SOLID,wall);
    scene_box(v3(-1.28f,-.68f,-12.08f),v3(2.56f,2.28f,.14f),SOLID,RGBA32(6,11,21,255));
    scene_quad(v3(-1.68f,1.68f,-11.90f),v3(1.68f,1.68f,-11.90f),
               v3(1.68f,2.55f,-11.90f),v3(-1.68f,2.55f,-11.90f),STAGE,white);
    scene_box(v3(-4.25f,3.03f,-11.65f),v3(8.5f,.16f,.31f),SOLID,beam);
    scene_box(v3(-4.25f,3.38f,-11.65f),v3(8.5f,.10f,.31f),SOLID,beam);
    for(int i=0;i<12;++i) {
        const float x=-4.15f+i*.7f;
        const float top=i%2?3.41f:3.08f, bottom=i%2?3.08f:3.41f;
        scene_bar(v3(x,top,-11.47f),v3(x+.68f,bottom,-11.47f),.035f,steel);
    }
    for(int i=-1;i<=1;++i) {
        scene_box(v3(i*2.75f-.21f,2.88f,-11.30f),v3(.42f,.16f,.34f),SOLID,wall);
        scene_quad(v3(i*2.75f-.15f,2.895f,-10.93f),v3(i*2.75f+.15f,2.895f,-10.93f),
                   v3(i*2.75f+.15f,2.975f,-10.93f),v3(i*2.75f-.15f,2.975f,-10.93f),
                   SOLID,RGBA32(187,224,229,255));
    }
    for(int i=-1;i<=1;i+=2){
        const float x=i*1.55f;
        scene_box(v3(x-.12f,-.68f,-12.04f),v3(.24f,3.15f,.32f),SOLID,beam);
        scene_bar(v3(x,-.65f,-11.95f),v3(i*2.7f,2.30f,-11.95f),.065f,steel);
        scene_bar(v3(i*2.68f,-.64f,-11.95f),v3(x,2.30f,-11.95f),.065f,steel);
        for(int j=0;j<3;++j)
            scene_box(v3(x-.08f,.23f+j*.58f,-11.69f),v3(.16f,.25f,.085f),SOLID,light);
    }
    for(int i=0;i<6;++i){
        float z=-11.7f+i*1.20f;
        scene_quad(v3(-1.26f,-.68f,z+1.20f),v3(1.26f,-.68f,z+1.20f),
                   v3(1.26f,-.68f,z),v3(-1.26f,-.68f,z),RAMP,white);
        for(int j=-1;j<=1;j+=2)
            scene_box(v3(j*1.35f-.055f,-.69f,z),v3(.11f,.035f,1.12f),SOLID,RGBA32(85,146,167,255));
    }
}

void arena_draw(int entrance,float time)
{
    scene_box(v3(-13,-.91f,-14),v3(26,.10f,26),SOLID,RGBA32(36,42,56,255));
    stands(-8.5f,-6.83f,8.5f,-6.83f,0,entrance,time);
    stands(-8.9f,7.4f,-8.9f,-7.4f,1,entrance,time);
    stands(8.9f,-7.4f,8.9f,7.4f,2,entrance,time);
    stands(9,8.7f,-9,8.7f,3,entrance,time);
    for (int side=-1;side<=1;side+=2){
        for(int j=0;j<4;++j){
            const float z=-3.4f+j*2.2f;
            scene_box(v3(side*5.46f-.12f,-.80f,z),v3(.27f,.70f,2.05f),SOLID,RGBA32(39,50,64,255));
            scene_box(v3(side*5.46f-.15f,-.12f,z),v3(.33f,.14f,2.05f),SOLID,rail);
        }
        scene_box(v3(side>0?1.47f:-5.5f,-.80f,-5.3f),v3(4.03f,.65f,.27f),SOLID,rail);
    }
    stage();
    ring();
}

void arena_effects(int wrestler,float time)
{
    const bool atlas=wrestler==ATLAS_MODEL, flash=wrestler==RELAMPAGO_MODEL;
    const bool blaze=wrestler==BLAZE_MODEL, thunder=wrestler==THUNDER_MODEL;
    const color_t bright=blaze?RGBA32(255,152,42,255):thunder?RGBA32(223,241,255,255):
                         flash?RGBA32(255,219,100,255):atlas?RGBA32(255,196,91,255):RGBA32(138,232,255,255);
    const color_t faint=blaze?RGBA32(235,46,79,255):thunder?RGBA32(74,111,239,255):
                        flash?RGBA32(202,64,70,255):atlas?RGBA32(158,55,27,255):RGBA32(42,119,189,255);
    const float lift=blaze?2.31f:thunder?1.95f:flash?2.48f:atlas?2.10f:1.42f;
    for(int i=0;i<32;++i) {
        const float age=fmodf(time*(atlas?1.52f:1.82f)+i*.173f,1);
        const float side=i&1?1:-1;
        const float spread=(i%6-2.5f)*.092f*age;
        const float x=side*(1.39f+age*.62f)+spread;
        const float z=-9.85f+(i%4)*1.14f+age*.31f;
        const float y=-.68f+lift*4*age*(1-age)+(i%5)*.085f;
        const float width=.026f+(i%3)*.013f;
        scene_face(v3(x,y,z),v3(x+width,y-.11f,z+.03f),
                   v3(x-side*.092f,y-.23f,z+.065f),i%3?bright:faint);
    }
    if ((flash || thunder) && fmodf(time,thunder?1.12f:.72f)<.13f) {
        for (int side=-1; side<=1; side+=2) {
            const V3 high=v3(side*1.44f,2.50f,-10.97f), bend=v3(side*1.04f,1.46f,-10.89f);
            const V3 fork=v3(side*1.51f,1.60f,-10.84f), low=v3(side*.96f,.66f,-10.78f);
            scene_bar(high,bend,.036f,bright);
            scene_bar(bend,fork,.030f,bright);
            scene_bar(fork,low,.026f,bright);
        }
    }
    if(!atlas && !flash && !thunder) {
        const float lead=-6.8f-sinf(time*2.1f)*3;
        for(int i=0;i<7;++i){
            const float x=-1.04f+i*.30f;
            scene_quad(v3(x,-.671f,lead),v3(x+.24f,-.671f,lead),
                      v3(x+.24f,-.671f,lead-.22f),v3(x,-.671f,lead-.22f),
                      SOLID,scene_shade(bright,.57f+i*.06f));
        }
    }
}
