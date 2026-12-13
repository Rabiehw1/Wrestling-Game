#include "scene.h"
#include <assert.h>
#include <stdint.h>
#include <string.h>

typedef struct { float x,y,z,s,t,light; } ViewVertex;
typedef struct {
    float v[3][7];
    color_t color;
    uint16_t next;
} Triangle;

enum { WIDTH = 320, HEIGHT = 240, TRIANGLE_LIMIT = 4096, END = UINT16_MAX };
static const float near_clip = 0.60f;
static const float far_clip = 48.0f;
static Triangle queue[TRIANGLE_LIMIT];
static uint16_t heads[MATERIAL_COUNT];
static size_t used;
static V3 cam_eye, cam_forward, cam_right, cam_up;
static float cam_focal, cam_center_y;
static surface_t zbuffer;
static sprite_t *materials[MATERIAL_COUNT];
static sprite_t *pictures[PICTURE_COUNT];

static sprite_t *load_sprite(const char *path)
{
    sprite_t *result = sprite_load(path);
    assertf(result != NULL, "Missing required artwork %s", path);
    return result;
}

void scene_init(void)
{
    const int mounted = dfs_init(DFS_DEFAULT_LOCATION);
    assertf(mounted == DFS_ESUCCESS, "Cannot mount arena assets");
    (void)mounted;
    zbuffer = surface_alloc(FMT_RGBA16, WIDTH, HEIGHT);
    assertf(zbuffer.buffer != NULL, "Cannot allocate arena depth buffer");
    static const char *const assets[MATERIAL_COUNT] = {
        [CANVAS_0]="rom:/canvas-0.sprite",[CANVAS_1]="rom:/canvas-1.sprite",
        [CANVAS_2]="rom:/canvas-2.sprite",[CANVAS_3]="rom:/canvas-3.sprite",
        [APRON]="rom:/apron.sprite",
        [RAMP]="rom:/ramp.sprite", [STAGE]="rom:/stage.sprite",
        [CROWD_0]="rom:/crowd-0.sprite", [CROWD_1]="rom:/crowd-1.sprite",
        [CROWD_2]="rom:/crowd-2.sprite", [GEAR_VOLT]="rom:/gear-volt.sprite",
        [GEAR_ATLAS]="rom:/gear-atlas.sprite",
        [TRUNKS_VOLT]="rom:/trunks-volt.sprite",[TRUNKS_ATLAS]="rom:/trunks-atlas.sprite",
        [BOOTS_VOLT]="rom:/boots-volt.sprite",[BOOTS_ATLAS]="rom:/boots-atlas.sprite",
        [BOOTS]="rom:/boots.sprite",
        [FACE_VOLT]="rom:/head-volt.sprite",[FACE_ATLAS]="rom:/head-atlas.sprite",
        [REFEREE_SHIRT]="rom:/referee-shirt.sprite",
#define KIT(id, path) [id]=path,
#include "assets/v17_materials.inc"
#undef KIT
    };
    for (int i=1;i<MATERIAL_COUNT;++i) materials[i] = load_sprite(assets[i]);
    pictures[BLAZE_PORTRAIT] = load_sprite("rom:/portrait-blaze.sprite");
    pictures[THUNDER_PORTRAIT] = load_sprite("rom:/portrait-thunder.sprite");
    pictures[TITLE_ART] = load_sprite("rom:/title.sprite");
    pictures[VOLT_PORTRAIT] = load_sprite("rom:/portrait-volt.sprite");
    pictures[ATLAS_PORTRAIT] = load_sprite("rom:/portrait-atlas.sprite");
    pictures[RELAMPAGO_PORTRAIT] = load_sprite("rom:/portrait-relampago.sprite");
}

void scene_begin(surface_t *surface, V3 eye, V3 target, float focal, float center_y, color_t background)
{
    cam_eye=eye;
    cam_forward=vnorm(vsub(target,eye));
    cam_right=vnorm(vcross(cam_forward,v3(0,1,0)));
    cam_up=vcross(cam_right,cam_forward);
    cam_focal=focal;
    cam_center_y=center_y;
    used=0;
    memset(heads,0xff,sizeof(heads));
    rdpq_attach(surface, &zbuffer);
    rdpq_clear(background);
    rdpq_clear_z(ZBUF_MAX);
}

bool scene_visible(V3 outward, V3 point)
{
    return vdot(outward,vsub(cam_eye,point)) > 0;
}

color_t scene_shade(color_t color, float factor)
{
    return RGBA32(clampf(color.r*factor,0,255),clampf(color.g*factor,0,255),
                  clampf(color.b*factor,0,255),color.a);
}

static ViewVertex view(V3 world,float s,float t,float light)
{
    const V3 delta=vsub(world,cam_eye);
    return (ViewVertex){vdot(delta,cam_right),vdot(delta,cam_up),vdot(delta,cam_forward),s,t,light};
}

static ViewVertex clip_edge(ViewVertex a,ViewVertex b)
{
    const float t=(near_clip-a.z)/(b.z-a.z);
    return (ViewVertex){a.x+(b.x-a.x)*t,a.y+(b.y-a.y)*t,near_clip,
                        a.s+(b.s-a.s)*t,a.t+(b.t-a.t)*t,a.light+(b.light-a.light)*t};
}

typedef struct { float attributes[7]; unsigned outside; } ProjectedVertex;

static ProjectedVertex project(ViewVertex p, float max_s, float max_t)
{
    enum { LEFT=1, RIGHT=2, TOP=4, BOTTOM=8, FAR=16 };
    const float inv_w=1.0f/p.z;
    const float x=160+cam_focal*p.x*inv_w;
    const float y=cam_center_y-cam_focal*p.y*inv_w;
    const float depth=clampf((1.0f-near_clip*inv_w)/(1.0f-near_clip/far_clip),0,1);
    const unsigned outside=(x<0?LEFT:0) | (x>=WIDTH?RIGHT:0) |
                           (y<0?TOP:0) | (y>=HEIGHT?BOTTOM:0) | (p.z>=far_clip?FAR:0);
    return (ProjectedVertex){{x,y,depth,p.s*max_s,p.t*max_t,inv_w,p.light},outside};
}

static void submit(const ProjectedVertex *a, const ProjectedVertex *b, const ProjectedVertex *c,
                   Material material, color_t color)
{
    if (a->outside & b->outside & c->outside) return;
    if (used==TRIANGLE_LIMIT) scene_flush();
    const float *x=a->attributes, *y=b->attributes, *z=c->attributes;
    const float area=(y[0]-x[0])*(z[1]-x[1])-(y[1]-x[1])*(z[0]-x[0]);
    if (fabsf(area)<0.16f) return;
    Triangle *triangle=&queue[used];
    memcpy(triangle->v[0],x,sizeof(triangle->v[0]));
    memcpy(triangle->v[1],y,sizeof(triangle->v[1]));
    memcpy(triangle->v[2],z,sizeof(triangle->v[2]));
    triangle->color=color;
    triangle->next=heads[material];
    heads[material]=(uint16_t)used++;
}

static void emit(const ViewVertex *poly, int size, Material material, color_t color)
{
    ViewVertex clipped[6];
    const ViewVertex *visible=poly;
    int count=size;
    for (int i=0; i<size; ++i) {
        if (poly[i].z>=near_clip) continue;
        count=0;
        for (int j=0; j<size; ++j) {
            const ViewVertex a=poly[(j+size-1)%size], b=poly[j];
            if ((a.z>=near_clip)!=(b.z>=near_clip)) clipped[count++]=clip_edge(a,b);
            if (b.z>=near_clip) clipped[count++]=b;
        }
        visible=clipped;
        break;
    }
    if (count<3) return;
    const float max_s=material==SOLID?0:materials[material]->width-1;
    const float max_t=material==SOLID?0:materials[material]->height-1;
    const ProjectedVertex first=project(visible[0],max_s,max_t);
    ProjectedVertex previous=project(visible[1],max_s,max_t);
    for (int i=2; i<count; ++i) {
        const ProjectedVertex current=project(visible[i],max_s,max_t);
        submit(&first,&previous,&current,material,color);
        previous=current;
    }
}

void scene_face(V3 a,V3 b,V3 c,color_t color)
{
    const ViewVertex points[]={view(a,0,0,1),view(b,0,0,1),view(c,0,0,1)};
    emit(points,3,SOLID,color);
}

void scene_indexed(const SceneVertex *vertices, int vertex_count, const SceneFace *faces,
                   int face_count, Material material, color_t tint)
{
    typedef struct { ViewVertex view; ProjectedVertex projection; } IndexedVertex;
    // Mesh parts share vertices. Keep the view transform for near-plane clipping
    // and project each vertex once for all of its visible faces.
    static IndexedVertex cached[SCENE_MESH_VERTICES];
    assert(vertex_count<=SCENE_MESH_VERTICES);
    const float max_s=material==SOLID?0:materials[material]->width-1;
    const float max_t=material==SOLID?0:materials[material]->height-1;
    for (int i=0;i<vertex_count;++i) {
        const SceneVertex *v=&vertices[i];
        cached[i].view=view(v->position,v->u,v->v,v->light);
        if (cached[i].view.z>=near_clip)
            cached[i].projection=project(cached[i].view,max_s,max_t);
    }
    for (int i=0;i<face_count;++i) {
        const SceneFace f=faces[i];
        const V3 a=vertices[f.a].position, b=vertices[f.b].position, c=vertices[f.c].position;
        if (vdot(vcross(vsub(b,a),vsub(c,a)),vsub(cam_eye,a))<=0) continue;
        const IndexedVertex *av=&cached[f.a], *bv=&cached[f.b], *cv=&cached[f.c];
        if (av->view.z>=near_clip && bv->view.z>=near_clip && cv->view.z>=near_clip) {
            submit(&av->projection,&bv->projection,&cv->projection,material,tint);
        } else {
            const ViewVertex clipped[]={av->view,bv->view,cv->view};
            emit(clipped,3,material,tint);
        }
    }
}

void scene_quad_lit(V3 a,V3 b,V3 c,V3 d,Material material,color_t tint,
                    float s0,float t0,float s1,float t1,const float light[4])
{
    const ViewVertex points[]={
        view(a,s0,t1,light[0]),view(b,s1,t1,light[1]),
        view(c,s1,t0,light[2]),view(d,s0,t0,light[3])
    };
    emit(points,4,material,tint);
}

void scene_quad_uv(V3 a,V3 b,V3 c,V3 d,Material material,color_t tint,
                   float s0,float t0,float s1,float t1)
{
    const float light[]={1,1,1,1};
    scene_quad_lit(a,b,c,d,material,tint,s0,t0,s1,t1,light);
}

void scene_quad(V3 a,V3 b,V3 c,V3 d,Material material,color_t tint)
{
    scene_quad_uv(a,b,c,d,material,tint,0,0,1,1);
}

void scene_box(V3 p,V3 size,Material material,color_t color)
{
    const V3 a=p,b=vadd(p,v3(size.x,0,0)),c=vadd(p,v3(size.x,size.y,0)),d=vadd(p,v3(0,size.y,0));
    const V3 e=vadd(p,v3(0,0,size.z)),f=vadd(p,v3(size.x,0,size.z)),g=vadd(p,size),h=vadd(p,v3(0,size.y,size.z));
    if(cam_eye.y>=d.y)scene_quad(d,c,g,h,material,color);
    if(cam_eye.z>=e.z)scene_quad(e,f,g,h,material,scene_shade(color,.83f));
    if(cam_eye.z<=a.z)scene_quad(b,a,d,c,material,scene_shade(color,.58f));
    if(cam_eye.x<=a.x)scene_quad(a,e,h,d,material,scene_shade(color,.72f));
    if(cam_eye.x>=b.x)scene_quad(f,b,c,g,material,scene_shade(color,.69f));
    if(cam_eye.y<=a.y)scene_quad(a,b,f,e,material,scene_shade(color,.48f));
}

void scene_bar(V3 start,V3 end,float radius,color_t color)
{
    const V3 along=vnorm(vsub(end,start));
    const V3 guide=fabsf(along.y)<.85f?v3(0,1,0):v3(1,0,0);
    const V3 cross=vmul(vnorm(vcross(along,guide)),radius);
    const V3 up=vmul(vnorm(vcross(cross,along)),radius);
    const V3 offset[]={cross,up,vmul(cross,-1),vmul(up,-1)};
    for(int i=0;i<4;++i){
        const V3 a=offset[i], b=offset[(i+1)%4];
        if(!scene_visible(vadd(a,b),start))continue;
        scene_quad(vadd(start,a),vadd(end,a),vadd(end,b),vadd(start,b),
                   SOLID,scene_shade(color,.61f+.11f*i));
    }
}

void scene_flush(void)
{
    rdpq_set_mode_standard();
    rdpq_mode_zbuf(true,true);
    rdpq_mode_filter(FILTER_BILINEAR);
    rdpq_mode_persp(true);
    for(int i=0;i<MATERIAL_COUNT;++i) {
        if(heads[i]==END)continue;
        const bool textured=i!=SOLID;
        if(textured){
            rdpq_mode_combiner(RDPQ_COMBINER_TEX_SHADE);
            const surface_t surface=sprite_get_pixels(materials[i]);
            rdpq_tex_upload(TILE0,&surface,NULL);
        }else{
            rdpq_mode_combiner(RDPQ_COMBINER_SHADE);
        }
        for(uint16_t n=heads[i];n!=END;n=queue[n].next) {
            const Triangle *t=&queue[n];
            float p[3][10];
            const float red=t->color.r/255.0f, green=t->color.g/255.0f, blue=t->color.b/255.0f;
            for(int k=0;k<3;++k) {
                const float *v=t->v[k];
                p[k][0]=v[0];p[k][1]=v[1];p[k][2]=v[2];
                p[k][3]=fminf(1,red*v[6]);
                p[k][4]=fminf(1,green*v[6]);
                p[k][5]=fminf(1,blue*v[6]);
                p[k][6]=1;
                p[k][7]=v[3];p[k][8]=v[4];p[k][9]=v[5];
            }
            rdpq_triangle(textured?&TRIFMT_ZBUF_SHADE_TEX:&TRIFMT_ZBUF_SHADE,p[0],p[1],p[2]);
        }
    }
    used=0;
    memset(heads,0xff,sizeof(heads));
    rdpq_set_mode_standard();
}

void scene_end(void)
{
    rdpq_detach_show();
}

void picture_draw(Picture picture,float x,float y,float scale)
{
    rdpq_set_mode_standard();
    rdpq_mode_filter(FILTER_BILINEAR);
    rdpq_sprite_blit(pictures[picture],x,y,&(rdpq_blitparms_t){.scale_x=scale,.scale_y=scale});
}

void panel(int x,int y,int width,int height,color_t color)
{
    if (width <= 0 || height <= 0) return;
    rdpq_set_mode_fill(color);
    rdpq_fill_rectangle(x,y,x+width,y+height);
}
