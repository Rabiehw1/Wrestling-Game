#pragma once
#include <math.h>

typedef struct { float x, y, z; } V3;
typedef struct { V3 origin, x, y, z; } SceneTransform;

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
