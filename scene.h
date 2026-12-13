#pragma once

#include <libdragon.h>
#include <math.h>

typedef struct { float x, y, z; } V3;
typedef struct { V3 origin, x, y, z; } SceneTransform;
typedef struct { V3 position; float u, v, light; } SceneVertex;
typedef struct { uint16_t a, b, c; } SceneFace;
enum { SCENE_MESH_VERTICES = 512 };
typedef enum {
    SOLID, CANVAS_0, CANVAS_1, CANVAS_2, CANVAS_3, APRON, RAMP, STAGE, CROWD_0, CROWD_1, CROWD_2,
    GEAR_VOLT, GEAR_ATLAS, TRUNKS_VOLT, TRUNKS_ATLAS, BOOTS_VOLT, BOOTS_ATLAS, BOOTS, FACE_VOLT, FACE_ATLAS, REFEREE_SHIRT,
#define KIT(id, path) id,
#include "assets/v17_materials.inc"
#undef KIT
    MATERIAL_COUNT
} Material;
typedef struct {
    int16_t x, y, z;
    int8_t nx, ny, nz;
    uint8_t bone, u, v;
} SceneSkinVertex;

typedef struct {
    const SceneSkinVertex *vertices;
    const SceneFace *faces;
    uint16_t vertex_count, face_count;
    Material material;
    color_t color;
} SceneSkinPart;

rspq_block_t *scene_build_skin(const SceneSkinPart *parts,int count,int bones);
void scene_draw_skin(rspq_block_t *skin,const SceneTransform *bones,int count);

typedef enum { TITLE_ART, VOLT_PORTRAIT, ATLAS_PORTRAIT, RELAMPAGO_PORTRAIT, BLAZE_PORTRAIT, THUNDER_PORTRAIT, PICTURE_COUNT } Picture;

static inline V3 v3(float x, float y, float z) { return (V3){x,y,z}; }
static inline V3 vadd(V3 a, V3 b) { return v3(a.x+b.x,a.y+b.y,a.z+b.z); }
static inline V3 vsub(V3 a, V3 b) { return v3(a.x-b.x,a.y-b.y,a.z-b.z); }
static inline V3 vmul(V3 a, float s) { return v3(a.x*s,a.y*s,a.z*s); }
static inline float vdot(V3 a, V3 b) { return a.x*b.x+a.y*b.y+a.z*b.z; }
static inline V3 vcross(V3 a, V3 b)
{
    return v3(a.y*b.z-a.z*b.y,a.z*b.x-a.x*b.z,a.x*b.y-a.y*b.x);
}
static inline V3 vnorm(V3 a) { return vmul(a,1.0f/sqrtf(fmaxf(vdot(a,a),0.00001f))); }
static inline V3 vmix(V3 a, V3 b, float t) { return vadd(a,vmul(vsub(b,a),t)); }
static inline float clampf(float x,float lo,float hi) { return fmaxf(lo,fminf(x,hi)); }

void scene_init(void);
void scene_begin(surface_t *surface, V3 eye, V3 target, float focal, float center_y, color_t background);
void scene_flush(void);
void scene_end(void);
void scene_finish(void (*ready)(void *),void *context);
void scene_face(V3 a, V3 b, V3 c, color_t color);
void scene_indexed(const SceneVertex *vertices, int vertex_count, const SceneFace *faces,
                   int face_count, Material material, color_t tint);
void scene_quad(V3 a, V3 b, V3 c, V3 d, Material material, color_t tint);
void scene_quad_uv(V3 a, V3 b, V3 c, V3 d, Material material, color_t tint,
                   float s0, float t0, float s1, float t1);
void scene_quad_lit(V3 a, V3 b, V3 c, V3 d, Material material, color_t tint,
                    float s0, float t0, float s1, float t1, const float light[4]);
void scene_box(V3 min, V3 size, Material material, color_t color);
void scene_bar(V3 start, V3 end, float radius, color_t color);
bool scene_visible(V3 outward, V3 point);
color_t scene_shade(color_t color, float factor);
void picture_draw(Picture picture, float x, float y, float scale);
void panel(int x, int y, int width, int height, color_t color);
