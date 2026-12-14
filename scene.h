#pragma once

#include <libdragon.h>
#include <math.h>

#include "geometry.h"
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
