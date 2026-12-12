#include <libdragon.h>
#include <math.h>
#include <stdlib.h>
#include "match.h"

typedef struct { float x, y, z; } Vec;
typedef struct { float point[3][2], depth; color_t color; } Triangle;
static Triangle triangles[2048];
static size_t count;

static void triangle(Vec a, Vec b, Vec c, color_t color)
{
    if (count == sizeof triangles / sizeof *triangles) return;
    Triangle *t = &triangles[count++];
    const Vec vertex[] = {a,b,c};
    t->depth = 0;
    t->color = color;
    for (int i=0; i<3; ++i) {
        const Vec v = vertex[i];
        const float depth = 13.0f + 0.84f*v.z - 0.54f*v.y;
        t->point[i][0] = 160 + 252*v.x/depth;
        t->point[i][1] = 132 + 252*(1.12f - 0.54f*v.z - 0.84f*v.y)/depth;
        t->depth += depth;
    }
}

static void quad(Vec a, Vec b, Vec c, Vec d, color_t color)
{
    triangle(a,b,c,color); triangle(a,c,d,color);
}

static color_t shade(color_t color, float factor)
{
    return RGBA32(color.r*factor, color.g*factor, color.b*factor, 255);
}

static void box(float x, float y, float z, float w, float h, float d, color_t color)
{
    const Vec a={x,y,z}, b={x+w,y,z}, c={x+w,y+h,z}, e={x,y+h,z};
    const Vec f={x,y,z+d}, g={x+w,y,z+d}, j={x+w,y+h,z+d}, k={x,y+h,z+d};
    quad(e,c,j,k,shade(color,1.0f));
    quad(f,g,j,k,shade(color,0.8f));
    quad(a,b,c,e,shade(color,0.56f));
    quad(a,f,k,e,shade(color,0.74f));
    quad(g,b,c,j,shade(color,0.62f));
}

static void arena(void)
{
    box(-6.3f,-0.94f,-5.0f,12.6f,0.14f,11.0f,RGBA32(48,43,51,255));
    box(-3.4f,-0.78f,-3.4f,6.8f,0.72f,6.8f,RGBA32(43,56,82,255));
    box(-3.45f,-0.09f,-3.45f,6.9f,0.09f,6.9f,RGBA32(151,175,197,255));
}

static void posts_and_ropes(void)
{
    for (int iz=-1; iz<=1; iz+=2)
        for (int ix=-1; ix<=1; ix+=2) {
            const float x=ix*3.33f-0.08f, z=iz*3.33f-0.08f;
            box(x,0,z,0.17f,1.52f,0.17f,RGBA32(56,63,78,255));
            for (int row=1; row<=3; ++row)
                box(x-0.07f,row*0.43f,z-0.07f,0.31f,0.16f,0.31f,RGBA32(150,54,48,255));
        }
    for (int row=1; row<=3; ++row) {
        const float y=row*0.43f+0.06f;
        for (int side=-1; side<=1; side+=2) {
            box(-3.3f,y,side*3.33f,6.6f,0.035f,0.035f,RGBA32(223,213,176,255));
            box(side*3.33f,y,-3.3f,0.035f,0.035f,6.6f,RGBA32(223,213,176,255));
        }
    }
}

static Vec model_point(const Wrestler *w, Vec p)
{
    if (w->recovery > 20) {
        const float height = p.y;
        p.y = 0.25f-p.x;
        p.x = height-0.8f;
    }
    const float s=sinf(w->angle), c=cosf(w->angle);
    return (Vec){w->x+p.x*c-p.z*s, p.y, w->z+p.x*s+p.z*c};
}

static Vec body_point(const Wrestler *w, Vec center, Vec scale, float latitude, float longitude)
{
    const float r=cosf(latitude);
    return model_point(w,(Vec){center.x+scale.x*r*cosf(longitude),
        center.y+scale.y*sinf(latitude),center.z+scale.z*r*sinf(longitude)});
}

static void body(const Wrestler *w, Vec center, Vec scale, color_t color)
{
    const float pi=3.14159265f;
    for (int band=0; band<4; ++band)
        for(int side=0; side<8; ++side) {
            const float lat=(band-2)*pi/4, next_lat=lat+pi/4;
            const float lon=side*pi/4, next_lon=lon+pi/4;
            const float light=0.75f + 0.16f*sinf(lat+0.39f) + 0.09f*cosf(lon+0.39f);
            quad(body_point(w,center,scale,lat,lon),body_point(w,center,scale,lat,next_lon),
                 body_point(w,center,scale,next_lat,next_lon),body_point(w,center,scale,next_lat,lon),
                 shade(color,light));
        }
}

static void wrestler(const Wrestler *w, int player)
{
    const color_t skin = player ? RGBA32(162,103,72,255) : RGBA32(212,151,111,255);
    const color_t gear = player ? RGBA32(219,81,42,255) : RGBA32(36,147,182,255);
    const color_t boot = RGBA32(35,37,50,255);
    body(w,(Vec){0,1.15f,0},(Vec){0.21f,0.39f,0.34f},skin);
    body(w,(Vec){0,0.88f,0},(Vec){0.24f,0.22f,0.31f},gear);
    body(w,(Vec){0.045f,1.68f,0},(Vec){0.18f,0.23f,0.18f},skin);
    body(w,(Vec){0.015f,1.8f,0},(Vec){0.17f,0.12f,0.18f},boot);
    for(int side=-1;side<=1;side+=2) {
        const float stride=sinf(w->step)*0.17f*side;
        const float strike=w->swing && side==1 ? 0.33f : 0;
        body(w,(Vec){stride,0.54f,side*0.18f},(Vec){0.15f,0.35f,0.14f},skin);
        body(w,(Vec){stride+0.06f,0.20f,side*0.18f},(Vec){0.20f,0.22f,0.13f},boot);
        body(w,(Vec){0,1.23f,side*0.35f},(Vec){0.15f,0.28f,0.13f},skin);
        body(w,(Vec){0.13f+strike,0.98f+strike,side*0.40f},(Vec){0.18f,0.13f,0.11f},gear);
    }
}

static int farther(const void *a, const void *b)
{
    const float first=((const Triangle *)a)->depth, second=((const Triangle *)b)->depth;
    return (first < second) - (first > second);
}

static void draw_triangles(void)
{
    qsort(triangles,count,sizeof *triangles,farther);
    for(size_t i=0;i<count;++i) {
        const Triangle *t=&triangles[i];
        rdpq_set_prim_color(t->color);
        rdpq_triangle(&TRIFMT_FILL,t->point[0],t->point[1],t->point[2]);
    }
    count=0;
}

static void render(const Match *match)
{
    rdpq_attach(display_get(),NULL);
    rdpq_clear(RGBA32(20,22,35,255));
    rdpq_set_mode_standard();
    rdpq_mode_combiner(RDPQ_COMBINER_FLAT);
    arena();
    draw_triangles();
    posts_and_ropes();
    wrestler(&match->wrestler[0],0);
    wrestler(&match->wrestler[1],1);
    draw_triangles();
    rdpq_set_mode_fill(RGBA32(51,55,68,255));
    rdpq_fill_rectangle(12,13,114,21);
    rdpq_fill_rectangle(206,13,308,21);
    rdpq_set_fill_color(RGBA32(36,147,182,255));
    rdpq_fill_rectangle(13,14,14+match->wrestler[0].energy,20);
    rdpq_set_fill_color(RGBA32(219,81,42,255));
    rdpq_fill_rectangle(306-match->wrestler[1].energy,14,307,20);
    if(match->pinning>=0) {
        rdpq_set_fill_color(RGBA32(235,210,132,255));
        rdpq_fill_rectangle(110,220,111+match->pin_frames*100/150,225);
    }
    rdpq_detach_show();
}

int main(void)
{
    Match match;
    match_reset(&match);
    display_init(RESOLUTION_320x240,DEPTH_16_BPP,3,GAMMA_NONE,FILTERS_RESAMPLE);
    rdpq_init();
    joypad_init();
    while (true) {
        Input input[FIGHTERS];
        joypad_poll();
        for (int i=0;i<FIGHTERS;++i) {
            const joypad_port_t port=(joypad_port_t)i;
            const joypad_inputs_t state=joypad_get_inputs(port);
            const joypad_buttons_t hit=joypad_get_buttons_pressed(port);
            input[i]=(Input){.x=state.stick_x/85.0f,.z=-state.stick_y/85.0f,
                .strike=hit.a,.grapple=hit.b,.pin=hit.z,.reset=hit.start};
        }
        match_update(&match,input);
        render(&match);
    }
}
