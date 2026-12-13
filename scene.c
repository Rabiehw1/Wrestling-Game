#include "scene.h"
#include <assert.h>
#include <stdint.h>
#include <string.h>
#include <t3d/t3d.h>

enum {
    WIDTH = 320, HEIGHT = 240, WORLD_SCALE = 128,
    BATCH_VERTICES = 60, BATCH_FACES = 112,
    FRAME_VERTICES = 8192, FRAME_FACES = 8192, FRAME_BATCHES = 580,
    SKIN_ACTORS = 4, SKIN_BONES = 16,
    BUFFER_COUNT = 2, END = UINT16_MAX
};

typedef struct { uint8_t a, b, c; } Triangle;
typedef struct {
    T3DVertPacked vertices[BATCH_VERTICES/2];
    Triangle faces[BATCH_FACES];
    uint16_t vertex_count, face_count;
} Batch;
typedef struct {
    uint16_t vertex, face, vertices, faces, next;
    bool cull;
} Draw;
typedef struct {
    T3DVertPacked vertices[FRAME_VERTICES/2];
    Triangle faces[FRAME_FACES];
    Draw draw[FRAME_BATCHES];
    T3DMat4FP skin[SKIN_ACTORS][SKIN_BONES];
    T3DViewport viewport;
    rspq_syncpoint_t busy;
} Frame;

static Frame frame_buffers[BUFFER_COUNT] __attribute__((aligned(16)));
static Frame *frame;
static unsigned frame_index, skin_count;
static Batch primitives[MATERIAL_COUNT];
static uint16_t heads[MATERIAL_COUNT], tails[MATERIAL_COUNT];
static unsigned used_vertices, used_faces, used_draws;
static V3 cam_eye;
static surface_t zbuffer;
static sprite_t *materials[MATERIAL_COUNT];
static sprite_t *pictures[PICTURE_COUNT];
static float tex_s[MATERIAL_COUNT], tex_t[MATERIAL_COUNT];

static void reset_materials(void)
{
    memset(heads,0xff,sizeof(heads));
}

static void select_material(Material material)
{
    const bool textured=material!=SOLID;
    rdpq_mode_combiner(textured?RDPQ_COMBINER_TEX_SHADE:RDPQ_COMBINER_SHADE);
    if (textured) {
        const surface_t pixels=sprite_get_pixels(materials[material]);
        rdpq_tex_upload(TILE0,&pixels,NULL);
    }
}

static void reset_lighting(void)
{
    t3d_light_set_ambient((uint8_t[]){255,255,255,255});
    t3d_light_set_count(0);
}

static void draw_geometry(void)
{
    data_cache_hit_writeback(frame->vertices,used_vertices*16);
    for (int i=0;i<MATERIAL_COUNT;++i) {
        if (heads[i]==END) continue;
        const bool textured=i!=SOLID;
        select_material(i);
        const unsigned flags=T3D_FLAG_SHADED|T3D_FLAG_DEPTH|(textured?T3D_FLAG_TEXTURED:0);
        unsigned last_flags=0;
        for (uint16_t item=heads[i];item!=END;item=frame->draw[item].next) {
            const Draw *draw=&frame->draw[item];
            // The authored meshes and Tiny3D use opposite screen winding conventions.
            const unsigned draw_flags=flags|(draw->cull?T3D_FLAG_CULL_FRONT:0);
            if (last_flags!=draw_flags) {
                t3d_state_set_drawflags(draw_flags);
                last_flags=draw_flags;
            }
            t3d_vert_load(frame->vertices+draw->vertex/2,0,draw->vertices);
            for (unsigned j=0;j<draw->faces;++j) {
                const Triangle f=frame->faces[draw->face+j];
                t3d_tri_draw(f.a,f.b,f.c);
            }
            t3d_tri_sync();
        }
    }
    reset_materials();
}

static void queue_batch(Batch *batch,Material material,bool cull)
{
    if (!batch->face_count) return;
    const unsigned verts=(batch->vertex_count+1)&~1u;
    if (used_vertices+verts>FRAME_VERTICES || used_faces+batch->face_count>FRAME_FACES ||
        used_draws==FRAME_BATCHES) {
        draw_geometry();
        rspq_wait();
        used_vertices=used_faces=used_draws=0;
    }
    memcpy(frame->vertices+used_vertices/2,batch->vertices,verts*16);
    memcpy(frame->faces+used_faces,batch->faces,batch->face_count*sizeof(Triangle));
    frame->draw[used_draws]=(Draw){used_vertices,used_faces,verts,batch->face_count,END,cull};
    if (heads[material]==END) heads[material]=used_draws;
    else frame->draw[tails[material]].next=used_draws;
    tails[material]=used_draws++;
    used_vertices+=verts;
    used_faces+=batch->face_count;
    batch->vertex_count=batch->face_count=0;
}

static inline uint32_t channel(float value)
{
    return (uint32_t)(value<255?value:255);
}

static unsigned pack_vertex(Batch *batch,SceneVertex vertex,Material material,color_t tint)
{
    const unsigned index=batch->vertex_count++;
    const float light=vertex.light;
    const uint32_t color=(channel(tint.r*light)<<24)|(channel(tint.g*light)<<16)|
                         (channel(tint.b*light)<<8)|tint.a;
    int16_t *pos=t3d_vertbuffer_get_pos(batch->vertices,index);
    pos[0]=vertex.position.x*WORLD_SCALE;
    pos[1]=vertex.position.y*WORLD_SCALE;
    pos[2]=vertex.position.z*WORLD_SCALE;
    *t3d_vertbuffer_get_norm(batch->vertices,index)=0;
    *t3d_vertbuffer_get_color(batch->vertices,index)=color;
    int16_t *uv=t3d_vertbuffer_get_uv(batch->vertices,index);
    uv[0]=vertex.u*tex_s[material];
    uv[1]=vertex.v*tex_t[material];
    return index;
}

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
    t3d_init((T3DInitParams){});
    for (int i=0;i<BUFFER_COUNT;++i) frame_buffers[i].viewport=t3d_viewport_create();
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
    for (int i=1;i<MATERIAL_COUNT;++i) {
        materials[i]=load_sprite(assets[i]);
        tex_s[i]=(materials[i]->width-1)*32;
        tex_t[i]=(materials[i]->height-1)*32;
    }
    pictures[BLAZE_PORTRAIT] = load_sprite("rom:/portrait-blaze.sprite");
    pictures[THUNDER_PORTRAIT] = load_sprite("rom:/portrait-thunder.sprite");
    pictures[TITLE_ART] = load_sprite("rom:/title.sprite");
    pictures[VOLT_PORTRAIT] = load_sprite("rom:/portrait-volt.sprite");
    pictures[ATLAS_PORTRAIT] = load_sprite("rom:/portrait-atlas.sprite");
    pictures[RELAMPAGO_PORTRAIT] = load_sprite("rom:/portrait-relampago.sprite");
}

void scene_begin(surface_t *surface,V3 eye,V3 target,float focal,float center_y,color_t background)
{
    cam_eye=eye;
    frame=&frame_buffers[frame_index];
    frame_index=(frame_index+1)%BUFFER_COUNT;
    if (frame->busy) rspq_syncpoint_wait(frame->busy);
    reset_materials();
    used_vertices=used_faces=used_draws=0;
    skin_count=0;

    T3DViewport *viewport=&frame->viewport;
    t3d_viewport_set_projection(viewport,2*atanf((HEIGHT*.5f)/focal),.60f*WORLD_SCALE,48*WORLD_SCALE);
    viewport->matProj.m[2][1]=(center_y-HEIGHT*.5f)/(HEIGHT*.5f);
    const T3DVec3 position={{eye.x*WORLD_SCALE,eye.y*WORLD_SCALE,eye.z*WORLD_SCALE}};
    const T3DVec3 focus={{target.x*WORLD_SCALE,target.y*WORLD_SCALE,target.z*WORLD_SCALE}};
    const T3DVec3 up={{0,1,0}};
    t3d_viewport_look_at(viewport,&position,&focus,&up);

    rdpq_attach(surface,&zbuffer);
    t3d_frame_start();
    t3d_viewport_attach(viewport);
    rdpq_clear(background);
    rdpq_clear_z(ZBUF_MAX);
    reset_lighting();
}

bool scene_visible(V3 outward,V3 point)
{
    return vdot(outward,vsub(cam_eye,point))>0;
}

color_t scene_shade(color_t color,float factor)
{
    return RGBA32(channel(color.r*factor),channel(color.g*factor),channel(color.b*factor),color.a);
}

static void polygon(const SceneVertex *points,int size,Material material,color_t color)
{
    Batch *batch=&primitives[material];
    if (batch->vertex_count+size>BATCH_VERTICES) queue_batch(batch,material,false);
    const unsigned first=batch->vertex_count;
    for (int i=0;i<size;++i) pack_vertex(batch,points[i],material,color);
    batch->faces[batch->face_count++]=(Triangle){first,first+1,first+2};
    if (size==4) batch->faces[batch->face_count++]=(Triangle){first,first+2,first+3};
}

void scene_face(V3 a,V3 b,V3 c,color_t color)
{
    const SceneVertex points[]={{a,0,0,1},{b,0,0,1},{c,0,0,1}};
    polygon(points,3,SOLID,color);
}

void scene_indexed(const SceneVertex *vertices,int vertex_count,const SceneFace *faces,
                   int face_count,Material material,color_t tint)
{
    assert(vertex_count<=SCENE_MESH_VERTICES);
    Batch batch={.vertex_count=0,.face_count=0};
    uint8_t slots[SCENE_MESH_VERTICES];
    memset(slots,0xff,vertex_count);
    for (int i=0;i<face_count;++i) {
        const SceneFace f=faces[i];
        if (batch.vertex_count>BATCH_VERTICES-3 || batch.face_count==BATCH_FACES) {
            queue_batch(&batch,material,true);
            memset(slots,0xff,vertex_count);
        }
        if (slots[f.a]==UINT8_MAX) slots[f.a]=pack_vertex(&batch,vertices[f.a],material,tint);
        if (slots[f.b]==UINT8_MAX) slots[f.b]=pack_vertex(&batch,vertices[f.b],material,tint);
        if (slots[f.c]==UINT8_MAX) slots[f.c]=pack_vertex(&batch,vertices[f.c],material,tint);
        batch.faces[batch.face_count++]=(Triangle){slots[f.a],slots[f.b],slots[f.c]};
    }
    queue_batch(&batch,material,true);
}

void scene_quad_lit(V3 a,V3 b,V3 c,V3 d,Material material,color_t tint,
                    float s0,float t0,float s1,float t1,const float light[4])
{
    const SceneVertex points[]={{a,s0,t1,light[0]},{b,s1,t1,light[1]},
                                {c,s1,t0,light[2]},{d,s0,t0,light[3]}};
    polygon(points,4,material,tint);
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

static void submit_primitives(void)
{
    for (int i=0;i<MATERIAL_COUNT;++i) queue_batch(&primitives[i],i,false);
    draw_geometry();
}

void scene_flush(void)
{
    submit_primitives();
    rdpq_set_mode_standard();
}


static void skin_batch(const SceneSkinPart *part, const uint16_t *vertices, int count,
                       const Triangle *faces,int face_count, int bones)
{
    unsigned offset=0;
    uint8_t slots[BATCH_VERTICES];
    // Each cached block references its packed vertices for the life of the ROM.
    T3DVertPacked *packed=malloc_uncached(sizeof(*packed)*BATCH_VERTICES/2);
    assert(packed);
    memset(packed,0,sizeof(*packed)*BATCH_VERTICES/2);
    bool pushed=false;
    for (int bone=0;bone<bones;++bone) {
        const unsigned first=offset;
        for (int i=0;i<count;++i) {
            const SceneSkinVertex v=part->vertices[vertices[i]];
            if (v.bone!=bone) continue;
            assert(offset<BATCH_VERTICES);
            slots[i]=offset;
            int16_t *pos=t3d_vertbuffer_get_pos(packed,offset);
            pos[0]=(v.x*WORLD_SCALE+2048)>>12;
            pos[1]=(v.y*WORLD_SCALE+2048)>>12;
            pos[2]=(v.z*WORLD_SCALE+2048)>>12;
            const T3DVec3 normal={.v={v.nx/127.0f,v.ny/127.0f,v.nz/127.0f}};
            *t3d_vertbuffer_get_norm(packed,offset)=t3d_vert_pack_normal(&normal);
            *t3d_vertbuffer_get_color(packed,offset)=((uint32_t)part->color.r<<24)|((uint32_t)part->color.g<<16)|((uint32_t)part->color.b<<8)|part->color.a;
            int16_t *uv=t3d_vertbuffer_get_uv(packed,offset);
            uv[0]=v.u*tex_s[part->material]/255;
            uv[1]=v.v*tex_t[part->material]/255;
            ++offset;
        }
        if (first==offset) continue;
        offset=(offset+1)&~1u;
        const T3DMat4FP *matrix=t3d_segment_address(1,(void *)(uintptr_t)(bone*sizeof(T3DMat4FP)));
        if (pushed) t3d_matrix_set(matrix,true);
        else t3d_matrix_push(matrix);
        t3d_vert_load(packed+first/2,first,offset-first);
        pushed=true;
    }
    assert(offset<=BATCH_VERTICES);
    t3d_matrix_pop(1);
    for (int i=0;i<face_count;++i) {
        t3d_tri_draw(slots[faces[i].a],slots[faces[i].b],slots[faces[i].c]);
    }
    t3d_tri_sync();
}

rspq_block_t *scene_build_skin(const SceneSkinPart *parts,int count,int bones)
{
    assert(bones<=SKIN_BONES);
    rspq_block_begin();
    for (int material=SOLID;material<MATERIAL_COUNT;++material) {
        bool active=false;
        for (int i=0;i<count;++i) {
            const SceneSkinPart *part=&parts[i];
            if (part->material!=material) continue;
            if (!active) {
                select_material(material);
                t3d_state_set_drawflags(T3D_FLAG_SHADED|T3D_FLAG_DEPTH|T3D_FLAG_CULL_FRONT|
                                        (material==SOLID?0:T3D_FLAG_TEXTURED));
                active=true;
            }
            assert(part->vertex_count<=SCENE_MESH_VERTICES);
            uint8_t lookup[SCENE_MESH_VERTICES];
            uint16_t vertices[BATCH_VERTICES];
            Triangle triangles[BATCH_FACES];
            memset(lookup,0xff,part->vertex_count);
            int vertex_count=0,face_count=0,padded_count=0;
            int per_bone[SKIN_BONES]={0};
            for (int j=0;j<part->face_count;++j) {
                const SceneFace f=part->faces[j];
                if (padded_count>BATCH_VERTICES-6 || face_count==BATCH_FACES) {
                    skin_batch(part,vertices,vertex_count,triangles,face_count,bones);
                    memset(lookup,0xff,part->vertex_count);
                    memset(per_bone,0,sizeof(per_bone));
                    vertex_count=face_count=padded_count=0;
                }
                const uint16_t corners[]={f.a,f.b,f.c};
                for (int k=0;k<3;++k) {
                    const unsigned v=corners[k];
                    if (lookup[v]!=UINT8_MAX) continue;
                    const unsigned bone=part->vertices[v].bone;
                    assert(bone<bones);
                    padded_count+=2*(per_bone[bone]++%2==0);
                    lookup[v]=vertex_count;
                    vertices[vertex_count++]=v;
                }
                triangles[face_count++]=(Triangle){lookup[f.a],lookup[f.b],lookup[f.c]};
            }
            if (face_count) skin_batch(part,vertices,vertex_count,triangles,face_count,bones);
        }
    }
    return rspq_block_end();
}

void scene_draw_skin(rspq_block_t *skin,const SceneTransform *bones,int count)
{
    submit_primitives();
    assert(skin_count<SKIN_ACTORS && count<=SKIN_BONES);
    T3DMat4FP *matrices=frame->skin[skin_count++];
    for (int i=0;i<count;++i) {
        const SceneTransform b=bones[i];
        const T3DMat4 matrix={.m={
            {b.x.x,b.x.y,b.x.z,0},{b.y.x,b.y.y,b.y.z,0},{b.z.x,b.z.y,b.z.z,0},
            {b.origin.x*WORLD_SCALE,b.origin.y*WORLD_SCALE,b.origin.z*WORLD_SCALE,1}
        }};
        t3d_mat4_to_fixed(matrices+i,&matrix);
    }
    data_cache_hit_writeback(matrices,count*sizeof(*matrices));
    // Reuse the same geometry block at any pose by changing its matrix segment.
    t3d_segment_set(1,matrices);
    t3d_light_set_ambient((uint8_t[]){168,168,168,255});
    t3d_light_set_directional(0,(uint8_t[]){99,99,99,255},&(T3DVec3){.v={-.28f,.86f,.43f}});
    t3d_light_set_directional(1,(uint8_t[]){46,46,46,255},&(T3DVec3){.v={.55f,.27f,-.79f}});
    t3d_light_set_count(2);
    rspq_block_run(skin);
    reset_lighting();
}


void scene_end(void)
{
    rdpq_detach_show();
    if (frame) {
        frame->busy=rspq_syncpoint_new();
        frame=NULL;
    }
}

void scene_finish(void (*ready)(void *),void *context)
{
    rdpq_detach_cb(ready,context);
    frame->busy=rspq_syncpoint_new();
    frame=NULL;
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
