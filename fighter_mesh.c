#include "fighter_mesh.h"
#include <stdio.h>
#include <assert.h>

#define COLOR(r,g,b) RGBA32(r,g,b,255)
#define COUNT(a) ((int)(sizeof(a) / sizeof((a)[0])))

enum { MAX_RINGS = 12, MAX_SIDES = 16 };
typedef enum { RINGSIDE, FIGHTING, OFFICIAL } Detail;

typedef struct { V3 origin, x, y, z; } Frame;
typedef struct {
    V3 center, vertex[MAX_SIDES];
    color_t tint;
    Material material;
    float v;
} Ring;
typedef struct {
    V3 center;
    float depth, width, v;
    Material material;
    color_t tint;
} Joint;
typedef struct { float y, center, chest, back, width, v; } Profile;
typedef struct {
    V3 scale;
    Material top, trunks, boots, face;
    color_t skin, tape, fist, leather, sole;

} Appearance;

static const Appearance appearances[] = {
    [VOLT_MODEL] = {
        {1.00f,1.00f,1.00f}, GEAR_VOLT, TRUNKS_VOLT, BOOTS_VOLT, FACE_VOLT,
        {205,141,103,255}, {229,219,201,255}, {205,141,103,255}, {33,48,54,255}, {20,26,31,255}
    },
    [ATLAS_MODEL] = {
        {1.10f,1.06f,1.16f}, GEAR_ATLAS, TRUNKS_ATLAS, BOOTS_ATLAS, FACE_ATLAS,
        {169,110,83,255}, {61,44,39,255}, {51,36,34,255}, {43,35,39,255}, {25,22,27,255}
    },
    [REFEREE_MODEL] = {
        {.87f,.96f,.83f}, REFEREE_SHIRT, SOLID, BOOTS, FACE_VOLT,
        {187,133,101,255}, {32,34,41,255}, {187,133,101,255}, {33,35,43,255}, {23,25,30,255}
    },
};

static const Profile chest[] = {
    {.763f,-.019f,.128f,.138f,.216f,1.00f},
    {.815f,-.019f,.168f,.175f,.281f,.93f},
    {.885f,-.014f,.185f,.192f,.294f,.85f},
    {.996f,-.013f,.174f,.185f,.264f,.72f},
    {1.097f,-.010f,.177f,.179f,.264f,.60f},
    {1.220f,-.005f,.196f,.190f,.313f,.45f},
    {1.319f,.002f,.221f,.207f,.357f,.34f},
    {1.399f,.000f,.215f,.203f,.376f,.25f},
    {1.456f,-.007f,.162f,.168f,.356f,.18f},
    {1.506f,-.006f,.128f,.139f,.244f,.11f},
    {1.551f,.012f,.101f,.107f,.123f,.035f},
    {1.592f,.023f,.091f,.093f,.088f,0},
};

static const Profile skull[] = {
    {1.563f,.035f,.069f,.068f,.068f,1.000f},
    {1.598f,.031f,.114f,.088f,.102f,.918f},
    {1.638f,.025f,.117f,.106f,.123f,.779f},
    {1.669f,.022f,.117f,.122f,.136f,.653f},
    {1.701f,.020f,.121f,.128f,.135f,.545f},
    {1.727f,.017f,.107f,.136f,.132f,.430f},
    {1.755f,.008f,.116f,.140f,.137f,.325f},
    {1.799f,.002f,.113f,.133f,.132f,.183f},
    {1.840f,-.008f,.104f,.121f,.112f,.062f},
    {1.869f,-.022f,.072f,.097f,.078f,.019f},
    {1.884f,-.033f,.021f,.044f,.029f,.005f},
    {1.886f,-.035f,.002f,.002f,.002f,0},
};

static const float directions[16][2] = {
    {-1,0}, {-.92388f,-.38268f}, {-.70711f,-.70711f}, {-.38268f,-.92388f},
    {0,-1}, {.38268f,-.92388f}, {.70711f,-.70711f}, {.92388f,-.38268f},
    {1,0}, {.92388f,.38268f}, {.70711f,.70711f}, {.38268f,.92388f},
    {0,1}, {-.38268f,.92388f}, {-.70711f,.70711f}, {-.92388f,.38268f}
};

static const float middle_directions[12][2] = {
    {-1,0}, {-.86603f,-.5f}, {-.5f,-.86603f}, {0,-1},
    {.5f,-.86603f}, {.86603f,-.5f}, {1,0}, {.86603f,.5f},
    {.5f,.86603f}, {0,1}, {-.5f,.86603f}, {-.86603f,.5f}
};

static const float *direction_at(int side, int sides)
{
    if (sides==12) return middle_directions[side];
    return directions[side*(MAX_SIDES/sides)];
}

static V3 vector(const Frame *frame, V3 local)
{
    return vadd(vadd(vmul(frame->x,local.x),vmul(frame->y,local.y)),vmul(frame->z,local.z));
}

static V3 point(const Frame *frame, V3 local)
{
    return vadd(frame->origin,vector(frame,local));
}

static Frame frame_at(V3 origin, V3 scale, float heading, float pitch)
{
    const float s = sinf(heading), c = cosf(heading);
    const float sp = sinf(pitch), cp = cosf(pitch);
    return (Frame){
        origin, vmul(v3(c*cp,-sp,s*cp),scale.x),
        vmul(v3(c*sp,cp,s*sp),scale.y),vmul(v3(-s,0,c),scale.z)
    };
}

static Frame articulate(const Frame *parent, V3 pivot, V3 offset, float turn, float bend)
{
    const Frame rotation = frame_at(v3(0,0,0),v3(1,1,1),turn,bend);
    Frame result = {point(parent,vadd(pivot,offset)),
                    vector(parent,rotation.x),vector(parent,rotation.y),vector(parent,rotation.z)};
    result.origin = vsub(result.origin,vector(&result,pivot));
    return result;
}

static float lighting(V3 normal)
{
    const float key = fmaxf(0,vdot(normal,v3(-.28f,.86f,.43f)));
    const float fill = fmaxf(0,vdot(normal,v3(.55f,.27f,-.79f)));
    return .63f + key*.39f + fill*.18f;
}

static V3 quad_normal(V3 nearby, V3 across, V3 up)
{
    const V3 normal = vcross(across,up);
    return vdot(normal,nearby) < 0 ? vmul(normal,-1) : normal;
}

/* Adjacent strips share their boundary rings. Use their geometric normals
 * for angular culling and interpolate vertex lighting across the mesh. */
static void draw_shell(const Ring *rings, int rows, int sides)
{
    float shade[MAX_RINGS][MAX_SIDES];
    for (int i=0; i<rows; ++i) {
        const Ring *ring = &rings[i];
        const Ring *before = &rings[i > 0 ? i-1 : i];
        const Ring *after = &rings[i+1 < rows ? i+1 : i];
        for (int j=0; j<sides; ++j) {
            const V3 across = vsub(ring->vertex[(j+1)%sides],ring->vertex[(j+sides-1)%sides]);
            const V3 along = vsub(after->vertex[j],before->vertex[j]);
            const V3 normal = quad_normal(vsub(ring->vertex[j],ring->center),across,along);
            shade[i][j] = lighting(vnorm(normal));
        }
    }
    for (int i=0; i<rows-1; ++i) {
        const Ring *from = &rings[i], *to = &rings[i+1];
        for (int j=0; j<sides; ++j) {
            const int next = (j+1)%sides;
            const V3 a=from->vertex[j], b=from->vertex[next], c=to->vertex[next], d=to->vertex[j];
            const V3 center=vmix(a,c,.5f);
            const V3 radial=vsub(center,vmix(from->center,to->center,.5f));
            const V3 normal=quad_normal(radial,vsub(b,a),vsub(d,a));
            if (!scene_visible(normal,center)) continue;
            const float light[] = {shade[i][j],shade[i][next],shade[i+1][next],shade[i+1][j]};
            scene_quad_lit(a,b,c,d,from->material,from->tint,j/(float)sides,to->v,
                           (j+1)/(float)sides,from->v,light);
        }
    }
}

static void body_rings(Ring *rings, const Frame *frame, const Profile *shape, int rows,
                       Material material, const float *relief, const uint8_t *indices, int sides)
{
    for (int i=0; i<rows; ++i) {
        const int band=indices ? indices[i] : i;
        const Profile p = shape[band];
        Ring *ring = &rings[i];
        ring->center = point(frame,v3(p.center,p.y,0));
        ring->material = material;
        ring->tint = COLOR(255,255,255);
        ring->v = p.v;
        for (int side=0; side<sides; ++side) {
            const float *direction=direction_at(side,sides);
            const float forward=direction[0], across=direction[1];
            float x = p.center + forward*(forward >= 0 ? p.chest : p.back);
            if (forward > 0) {
                const float ridge=shape==skull?forward*forward*forward:1-across*across;
                x += relief[band]*ridge;
            }
            ring->vertex[side] = point(frame,v3(x,p.y,across*p.width));
        }
    }
}

static void tube(const Frame *frame, const Joint *points, int count, int sides)
{
    Ring rings[MAX_RINGS];
    V3 lateral = v3(0,0,1);
    for (int i=0; i<count; ++i) {
        const Joint *joint = &points[i];
        const V3 from = points[i > 0 ? i-1 : i].center;
        const V3 to = points[i+1 < count ? i+1 : i].center;
        const V3 along = vnorm(vsub(to,from));
        V3 across = vsub(lateral,vmul(along,vdot(along,lateral)));
        if (vdot(across,across)<.006f) {
            const V3 guide = fabsf(along.x)<.80f ? v3(1,0,0) : v3(0,1,0);
            across = vsub(guide,vmul(along,vdot(along,guide)));
        }
        lateral = vnorm(across);
        const V3 front = vcross(lateral,along);
        rings[i].center = point(frame,joint->center);
        rings[i].material = joint->material;
        rings[i].tint = joint->tint;
        rings[i].v = joint->v;
        for (int d=0; d<sides; ++d) {
            const float *dir = directions[d*(16/sides)];
            const V3 offset = vadd(vmul(front,dir[0]*joint->depth),vmul(lateral,dir[1]*joint->width));
            rings[i].vertex[d] = point(frame,vadd(joint->center,offset));
        }
    }
    draw_shell(rings,count,sides);
}

static void head(const Frame *frame, const Appearance *a, Detail detail)
{
    static const float nose[] = {0,.003f,.006f,.016f,.033f,.018f,.008f,0,0,0,0,0};
    static const uint8_t medium[] = {0,1,2,4,5,6,8,9,11};
    static const uint8_t distant[] = {0,1,3,5,7,9,11};
    const uint8_t *indices = detail==RINGSIDE ? NULL : detail==FIGHTING ? medium : distant;
    const int rows=detail==RINGSIDE ? COUNT(skull) : detail==FIGHTING ? COUNT(medium) : COUNT(distant);
    const int sides=detail==RINGSIDE ? 16 : detail==FIGHTING ? 12 : 8;
    Ring rings[COUNT(skull)];
    body_rings(rings,frame,skull,rows,a->face,nose,indices,sides);
    draw_shell(rings,rows,sides);
    if (detail==OFFICIAL) return;
    const color_t warm = scene_shade(a->skin,.92f);
    const color_t shade = scene_shade(a->skin,.72f);
    for (int sign=-1; sign<=1; sign+=2) {
        const V3 top=point(frame,v3(-.006f,1.741f,sign*.134f));
        const V3 outer=point(frame,v3(-.012f,1.720f,sign*.153f));
        const V3 center=point(frame,v3(.000f,1.699f,sign*.142f));
        const V3 bottom=point(frame,v3(.016f,1.666f,sign*.128f));
        if (scene_visible(vmul(frame->z,sign),outer)) {
            scene_face(top,outer,center,warm);
            scene_face(outer,bottom,center,warm);
            scene_face(bottom,top,center,shade);
        }
    }
}

static void referee_torso(const Frame *frame, const Appearance *a)
{
    static const float muscle[] = {0,0,.008f,.004f,.009f,.021f,.034f,.023f,.008f,0,0,0};
    static const uint8_t shape[] = {0,2,4,6,8,10,11};
    Ring rings[COUNT(shape)];
    body_rings(rings,frame,chest,COUNT(shape),a->top,muscle,shape,8);
    draw_shell(rings,COUNT(shape),8);
}

static void referee_arm(const Frame *frame, const Appearance *a, const FighterSide *s)
{
    const color_t skin=a->skin;
    const V3 axis=vnorm(vsub(s->wrist,s->elbow));
    const V3 hand=vadd(s->wrist,vmul(axis,.135f));
    const Joint joints[]={
        {s->shoulder,.0966f,.0874f,0,SOLID,COLOR(213,213,206)},
        {vmix(s->shoulder,s->elbow,.47f),.1075f,.0974f,0,SOLID,skin},
        {s->elbow,.0680f,.0706f,0,SOLID,skin},
        {vmix(s->elbow,s->wrist,.71f),.0622f,.0554f,0,SOLID,skin},
        {vmix(s->wrist,hand,.82f),.0529f,.0613f,0,SOLID,skin},
        {hand,.018f,.031f,0,SOLID,skin},
    };
    tube(frame,joints,COUNT(joints),4);
}

static void referee_shoe(const Frame *leg, const Appearance *a, const FighterSide *s)
{
    static const struct { float x, width, bottom, top, v; } shape[]={
        {-.125f,.015f,-.071f,.006f,.91f},
        {-.036f,.094f,-.139f,.067f,.66f},
        {.160f,.099f,-.139f,-.005f,.26f},
        {.246f,.030f,-.104f,-.068f,.024f},
    };
    const Frame shoe=articulate(leg,s->ankle,v3(0,0,0),0,s->toe_angle);
    Ring rings[COUNT(shape)];
    for (int i=0; i<COUNT(shape); ++i) {
        const float x=shape[i].x, bottom=shape[i].bottom, top=shape[i].top;
        rings[i].center=point(&shoe,vadd(s->ankle,v3(x,(top+bottom)*.5f,0)));
        rings[i].material=a->boots;
        rings[i].tint=COLOR(255,255,255);
        rings[i].v=shape[i].v;
        for (int j=0; j<4; ++j) {
            const float *direction=direction_at(j,4);
            const float height=clampf((direction[0]+.58f)*.64f,0,1);
            const V3 offset=v3(x,bottom+(top-bottom)*height,direction[1]*shape[i].width);
            rings[i].vertex[j]=point(&shoe,vadd(s->ankle,offset));
        }
    }
    draw_shell(rings,COUNT(rings),4);
    const Ring *tip=&rings[COUNT(rings)-1];
    const V3 toe=point(&shoe,vadd(s->ankle,v3(.252f,-.092f,0)));
    for (int i=0; i<4; ++i) scene_face(toe,tip->vertex[i],tip->vertex[(i+1)%4],a->leather);
}

static void referee_leg(const Frame *frame, const Appearance *a, const FighterSide *s)
{
    const color_t white=COLOR(255,255,255), dark=COLOR(40,41,47);
    const Joint joints[]={
        {s->hip,.1168f,.1033f,0,SOLID,dark},
        {vmix(s->hip,s->knee,.55f),.1184f,.1092f,.95f,SOLID,dark},
        {s->knee,.1033f,.0874f,.40f,SOLID,dark},
        {vmix(s->knee,s->ankle,.26f),.0899f,.0773f,.05f,a->boots,white},
        {vadd(s->ankle,v3(0,-.064f,0)),.0630f,.0596f,.97f,SOLID,a->sole},
    };
    tube(frame,joints,COUNT(joints),4);
    referee_shoe(frame,a,s);
}

typedef enum {
    BONE_BODY,
    BONE_UPPER_ARM_L, BONE_ELBOW_L, BONE_FOREARM_L, BONE_HAND_L,
    BONE_THIGH_L, BONE_KNEE_L, BONE_SHIN_L, BONE_FOOT_L,
    BONE_UPPER_ARM_R, BONE_ELBOW_R, BONE_FOREARM_R, BONE_HAND_R,
    BONE_THIGH_R, BONE_KNEE_R, BONE_SHIN_R, BONE_FOOT_R,
    BONE_COUNT
} BodyBone;

typedef enum {
    PAINT_CHEST, PAINT_TRUNKS, PAINT_BOOTS, PAINT_SKIN, PAINT_SKIN_SHADOW,
    PAINT_PAD, PAINT_PANEL, PAINT_SOLE, PAINT_TRIM, PAINT_TAPE, PAINT_HAND
} BodyPaint;

typedef struct {
    int16_t x, y, z;
    int8_t nx, ny, nz;
    uint16_t s, t;
} ImportedVertex;

typedef SceneFace ImportedFace;
typedef struct {
    BodyBone bone;
    BodyPaint paint;
    const ImportedVertex *vertices;
    const ImportedFace *faces;
    uint16_t vertex_count, face_count;
} ImportedChunk;

#include "assets/relampago_body.inc"
#include "assets/match_body.inc"
_Static_assert((int)MAX_IMPORTED_VERTICES<=SCENE_MESH_VERTICES, "Imported parts must fit the scene batch");

typedef struct { Frame geometry; V3 key, fill; } BodyBinding;
typedef struct { Material surface; color_t tint; } BodyCoating;

static BodyBinding bind_part(Frame orientation, Frame geometry)
{
    const V3 x=vnorm(orientation.x), y=vnorm(orientation.y), z=vnorm(orientation.z);
    const V3 key=v3(-.28f,.86f,.43f), fill=v3(.55f,.27f,-.79f);
    return (BodyBinding){
        geometry,
        vmul(v3(vdot(key,x),vdot(key,y),vdot(key,z)),1/127.0f),
        vmul(v3(vdot(fill,x),vdot(fill,y),vdot(fill,z)),1/127.0f)
    };
}

static BodyBinding bind_joint(const Frame *parent, V3 root, V3 start, V3 end, bool stretch)
{
    const V3 along=vsub(end,start);
    const float length=sqrtf(vdot(along,along));
    const V3 axis=vnorm(along);
    const V3 guide=fabsf(axis.z)<.96f ? v3(0,0,1) : v3(0,1,0);
    const V3 lateral=vnorm(vsub(guide,vmul(axis,vdot(axis,guide))));
    const V3 front=vcross(lateral,axis);
    const Frame orientation={point(parent,root),vector(parent,axis),vector(parent,front),vector(parent,lateral)};
    Frame geometry=orientation;
    if (stretch) geometry.x=vmul(geometry.x,length);
    return bind_part(orientation,geometry);
}

static void bind_side(BodyBinding *bindings, const Frame *upper, const Frame *lower, const FighterSide *s)
{
    const V3 shoulder=s->shoulder, elbow=s->elbow, wrist=s->wrist;
    const V3 hip=s->hip, knee=s->knee, ankle=s->ankle;
    bindings[0]=bind_joint(upper,shoulder,shoulder,elbow,true);
    bindings[1]=bind_joint(upper,elbow,shoulder,wrist,false);
    bindings[2]=bind_joint(upper,elbow,elbow,wrist,true);
    bindings[3]=bind_joint(upper,wrist,elbow,wrist,false);
    bindings[4]=bind_joint(lower,hip,hip,knee,true);
    bindings[5]=bind_joint(lower,knee,hip,ankle,false);
    bindings[6]=bind_joint(lower,knee,knee,ankle,true);
    Frame boot=articulate(lower,ankle,v3(0,0,0),0,s->toe_angle);
    boot.origin=point(lower,ankle);
    bindings[7]=bind_part(boot,boot);
}

static BodyCoating coating(BodyPaint paint, FighterModel model, const Appearance *a)
{
    const color_t white=COLOR(255,255,255);
    const bool atlas=model==ATLAS_MODEL;
    switch (paint) {
    case PAINT_CHEST: return (BodyCoating){a->top,white};
    case PAINT_TRUNKS: return (BodyCoating){a->trunks,white};
    case PAINT_BOOTS: return (BodyCoating){a->boots,white};
    case PAINT_SKIN: return (BodyCoating){SOLID,a->skin};
    case PAINT_SKIN_SHADOW: return (BodyCoating){SOLID,scene_shade(a->skin,.88f)};
    case PAINT_PAD: return (BodyCoating){SOLID,a->leather};
    case PAINT_PANEL: return (BodyCoating){SOLID,atlas?COLOR(174,64,35):COLOR(25,106,126)};
    case PAINT_SOLE: return (BodyCoating){SOLID,a->sole};
    case PAINT_TRIM: return (BodyCoating){SOLID,atlas?COLOR(198,109,62):COLOR(118,196,201)};
    case PAINT_TAPE: return (BodyCoating){SOLID,a->tape};
    case PAINT_HAND: return (BodyCoating){SOLID,a->fist};
    }
    return (BodyCoating){SOLID,white};
}

static void draw_body_chunk(const ImportedChunk *mesh, const BodyBinding *pose, BodyCoating paint)
{
    SceneVertex vertices[MAX_IMPORTED_VERTICES];
    for (int i=0; i<mesh->vertex_count; ++i) {
        const ImportedVertex *baked=&mesh->vertices[i];
        const V3 normal=v3(baked->nx,baked->ny,baked->nz);
        const V3 local=vmul(v3(baked->x,baked->y,baked->z),1/4096.0f);
        const float lit=.63f+.39f*fmaxf(0,vdot(normal,pose->key))+.18f*fmaxf(0,vdot(normal,pose->fill));
        vertices[i]=(SceneVertex){point(&pose->geometry,local),baked->s/255.0f,baked->t/255.0f,lit};
    }
    scene_indexed(vertices,mesh->vertex_count,mesh->faces,mesh->face_count,paint.surface,paint.tint);
}

static void imported_body(FighterModel model, const Appearance *a, const Frame *upper,
                          const Frame *lower, const FighterPose *pose)
{
    BodyBinding frames[BONE_COUNT];
    frames[BONE_BODY]=bind_part(*upper,*upper);
    bind_side(&frames[BONE_UPPER_ARM_L],upper,lower,&pose->sides[0]);
    bind_side(&frames[BONE_UPPER_ARM_R],upper,lower,&pose->sides[1]);
    const ImportedChunk *chunks=pose->entrance?body_chunks:match_body_chunks;
    const int count=pose->entrance?COUNT(body_chunks):COUNT(match_body_chunks);
    for (int i=0; i<count; ++i) {
        const ImportedChunk *mesh=&chunks[i];
        draw_body_chunk(mesh,&frames[mesh->bone],coating(mesh->paint,model,a));
    }
}

void fighter_mesh_draw(FighterModel model, V3 origin, float heading, const FighterPose *pose)
{
    const Appearance *a = &appearances[model];
    const Frame lower = frame_at(origin,a->scale,heading,pose->fall);
    const Frame upper = articulate(&lower,v3(0,.904f,0),v3(0,-pose->pelvis_drop,0),
                                   pose->twist,pose->lean);
    const Frame skull_frame = articulate(&upper,v3(.031f,1.604f,0),v3(0,0,0),pose->head_turn,-pose->lean*.34f);
    const Detail detail=model==REFEREE_MODEL ? OFFICIAL : pose->entrance ? RINGSIDE : FIGHTING;
    if (model==REFEREE_MODEL) {
        referee_torso(&upper,a);
        for (int i=0; i<2; ++i) {
            referee_leg(&lower,a,&pose->sides[i]);
            referee_arm(&upper,a,&pose->sides[i]);
        }
    } else {
        imported_body(model,a,&upper,&lower,pose);
    }
    head(&skull_frame,a,detail);
}


typedef enum {
    RIG_ROOT, RIG_PELVIS, RIG_SPINE, RIG_HEAD,
    RIG_ARM_R, RIG_FOREARM_R, RIG_HAND_R, RIG_ARM_L, RIG_FOREARM_L, RIG_HAND_L,
    RIG_THIGH_R, RIG_SHIN_R, RIG_FOOT_R, RIG_THIGH_L, RIG_SHIN_L, RIG_FOOT_L,
    RIG_BONES
} RigBone;

typedef struct {
    int16_t x, y, z;
    int8_t nx, ny, nz;
    uint8_t bone;
} RigVertex;

typedef SceneFace RigTriangle;
typedef struct {
    const RigVertex *vertices;
    const RigTriangle *faces;
    uint16_t vertex_count, face_count;
    color_t color;
} RigPart;
typedef struct {
    const int16_t (*frames)[RIG_BONES][12];
    unsigned count;
} RigClip;

#include "assets/relampago_rig.inc"
#include "assets/match_relampago.inc"
_Static_assert((int)RIG_MAX_VERTICES<=SCENE_MESH_VERTICES, "Relampago parts must fit the scene batch");

static const float rig_unit=1/4096.0f;

static Frame compose_frame(const Frame *outer, const Frame *inner)
{
    return (Frame){point(outer,inner->origin),vector(outer,inner->x),vector(outer,inner->y),vector(outer,inner->z)};
}

static V3 rig_center(RigBone bone)
{
    const int16_t *p=relampago_bind_centers[bone];
    return vmul(v3(p[0],p[1],p[2]),rig_unit);
}

static Frame bone_frame(V3 root,V3 start,V3 end)
{
    const V3 axis=vnorm(vsub(end,start));
    const V3 guide=fabsf(axis.z)<.96f?v3(0,0,1):v3(0,1,0);
    const V3 side=vnorm(vsub(guide,vmul(axis,vdot(axis,guide))));
    return (Frame){root,axis,vcross(side,axis),side};
}

static Frame rig_bone(const Frame *parent, RigBone bone, RigBone first, RigBone last,
                      V3 target, V3 from, V3 to, bool stretch)
{
    const V3 start=rig_center(first), end=rig_center(last), rest=rig_center(bone);
    const Frame source=bone_frame(rest,start,end);
    Frame pose=bone_frame(target,from,to);
    if (stretch) {
        const V3 travel=vsub(to,from), held=vsub(end,start);
        pose.x=vmul(pose.x,sqrtf(vdot(travel,travel)/vdot(held,held)));
    }
    Frame map={
        target,
        vector(&pose,v3(source.x.x,source.y.x,source.z.x)),
        vector(&pose,v3(source.x.y,source.y.y,source.z.y)),
        vector(&pose,v3(source.x.z,source.y.z,source.z.z)),
    };
    map.origin=vsub(map.origin,vector(&map,rest));
    return compose_frame(parent,&map);
}

static void rig_pose(Frame bones[RIG_BONES],const Frame *world,const FighterPose *pose)
{
    const Frame lower=articulate(world,v3(0,0,0),v3(0,0,0),0,pose->fall);
    const Frame upper=articulate(&lower,rig_center(RIG_PELVIS),v3(0,-pose->pelvis_drop,0),pose->twist,pose->lean);
    bones[RIG_ROOT]=lower;
    bones[RIG_PELVIS]=upper;
    bones[RIG_SPINE]=upper;
    bones[RIG_HEAD]=articulate(&upper,rig_center(RIG_HEAD),v3(0,0,0),pose->head_turn,-pose->lean*.34f);
    for (int i=0; i<2; ++i) {
        const FighterSide *side=&pose->sides[i];
        const RigBone arm=i==0?RIG_ARM_L:RIG_ARM_R, thigh=i==0?RIG_THIGH_L:RIG_THIGH_R;
        const RigBone fore=arm+1, hand=arm+2, shin=thigh+1, foot=thigh+2;
        const V3 shoulder=side->shoulder, elbow=side->elbow, wrist=side->wrist;
        const V3 hip=side->hip, knee=side->knee, held=rig_center(foot);
        const V3 ankle=vadd(side->ankle,v3(0,held.y-.145f,0));
        bones[arm]=rig_bone(&upper,arm,arm,fore,shoulder,shoulder,elbow,true);
        bones[fore]=rig_bone(&upper,fore,fore,hand,elbow,elbow,wrist,true);
        bones[hand]=rig_bone(&upper,hand,fore,hand,wrist,elbow,wrist,false);
        bones[thigh]=rig_bone(&lower,thigh,thigh,shin,hip,hip,knee,true);
        bones[shin]=rig_bone(&lower,shin,shin,foot,knee,knee,ankle,true);
        bones[foot]=articulate(&lower,held,vsub(ankle,held),0,side->toe_angle);
    }
}

static void rig_clip(Frame bones[RIG_BONES],const Frame *world,RelampagoClip clip,float time)
{
    const RigClip *sample=&relampago_clips[clip];
    const float play=clampf(time,0,1)*(sample->count-1);
    const unsigned step=(unsigned)play;
    const unsigned next=step+1<sample->count?step+1:step;
    const float alpha=play-step;
    for (int bone=0; bone<RIG_BONES; ++bone) {
        float m[12];
        for (int k=0; k<12; ++k) {
            const int16_t a=sample->frames[step][bone][k], b=sample->frames[next][bone][k];
            m[k]=(a+alpha*(b-a))*rig_unit;
        }
        const Frame transform={v3(m[3],m[7],m[11]),v3(m[0],m[4],m[8]),
                               v3(m[1],m[5],m[9]),v3(m[2],m[6],m[10])};
        bones[bone]=compose_frame(world,&transform);
    }
}

static void draw_relampago(const Frame *bones,bool entrance);

void relampago_mesh_draw(V3 origin,float heading,const FighterPose *pose,RelampagoClip clip,float phase)
{
    const Frame world=frame_at(origin,v3(1,1,1),heading,0);
    Frame bones[RIG_BONES];
    if (clip==RELAMPAGO_PROCEDURAL) rig_pose(bones,&world,pose);
    else rig_clip(bones,&world,clip,phase);
    draw_relampago(bones,pose->entrance);
}

static void draw_relampago(const Frame *bones,bool entrance)
{

    BodyBinding light[RIG_BONES];
    for (int i=0; i<RIG_BONES; ++i) light[i]=bind_part(bones[i],bones[i]);
    static SceneVertex vertices[RIG_MAX_VERTICES];
    const RigPart *parts=entrance?relampago_parts:relampago_match_parts;
    const int count=entrance?COUNT(relampago_parts):COUNT(relampago_match_parts);
    for (int part=0; part<count; ++part) {
        const RigPart *group=&parts[part];
        for (int i=0; i<group->vertex_count; ++i) {
            const RigVertex *v=&group->vertices[i];
            const BodyBinding *joint=&light[v->bone];
            const V3 normal=v3(v->nx,v->ny,v->nz);
            const V3 model=vmul(v3(v->x,v->y,v->z),rig_unit);
            const float shade=.63f+.39f*fmaxf(0,vdot(normal,joint->key))+.18f*fmaxf(0,vdot(normal,joint->fill));
            vertices[i]=(SceneVertex){point(&joint->geometry,model),0,0,shade};
        }
        scene_indexed(vertices,group->vertex_count,group->faces,group->face_count,SOLID,group->color);
    }
}

typedef struct {
    int16_t x, y, z;
    int8_t nx, ny, nz;
    uint8_t bone, u, v;
} KitVertex;

typedef struct {
    const KitVertex *vertices;
    const SceneFace *faces;
    uint16_t vertex_count, face_count;
    Material material;
    color_t color;
} KitPart;

#include "assets/v17_mesh.inc"

static void draw_kit(FighterModel model,const Frame *bones);

void kit_mesh_draw(FighterModel model,V3 origin,float heading,const FighterPose *pose)
{
    const Frame world=frame_at(origin,v3(1,1,1),heading,0);
    Frame bones[RIG_BONES];
    rig_pose(bones,&world,pose);
    draw_kit(model,bones);
}

static void draw_kit(FighterModel model,const Frame *bones)
{
    BodyBinding light[RIG_BONES];
    for (int i=0; i<RIG_BONES; ++i) light[i]=bind_part(bones[i],bones[i]);

    static SceneVertex vertices[SCENE_MESH_VERTICES];
    const KitPart *parts=model==BLAZE_MODEL?blaze_parts:thunder_parts;
    const int count=model==BLAZE_MODEL?COUNT(blaze_parts):COUNT(thunder_parts);
    for (int part=0; part<count; ++part) {
        const KitPart *group=&parts[part];
        for (int i=0; i<group->vertex_count; ++i) {
            const KitVertex *v=&group->vertices[i];
            const BodyBinding *joint=&light[v->bone];
            const V3 normal=v3(v->nx,v->ny,v->nz);
            const V3 p=vmul(v3(v->x,v->y,v->z),rig_unit);
            const float shade=.66f+.39f*fmaxf(0,vdot(normal,joint->key))+.18f*fmaxf(0,vdot(normal,joint->fill));
            vertices[i]=(SceneVertex){point(&joint->geometry,p),v->u/255.0f,v->v/255.0f,shade};
        }
        scene_indexed(vertices,group->vertex_count,group->faces,group->face_count,group->material,group->color);
    }
}

// The older body meshes store limb vertices in segment-local coordinates.
static void draw_recorded_body(FighterModel model,const Frame *bones)
{
    const Appearance *a=&appearances[model];
    const Frame identity=frame_at(v3(0,0,0),v3(1,1,1),0,0);
    BodyBinding frames[BONE_COUNT];
    frames[BONE_BODY]=bind_part(bones[RIG_SPINE],bones[RIG_SPINE]);
    for (int i=0;i<2;++i) {
        const int arm=i?RIG_ARM_R:RIG_ARM_L, leg=i?RIG_THIGH_R:RIG_THIGH_L;
        const FighterSide side={.shoulder=rig_center(arm),.elbow=rig_center(arm+1),.wrist=rig_center(arm+2),
                               .hip=rig_center(leg),.knee=rig_center(leg+1),.ankle=rig_center(leg+2)};
        BodyBinding *limb=&frames[i?BONE_UPPER_ARM_R:BONE_UPPER_ARM_L];
        bind_side(limb,&identity,&identity,&side);
        const int links[]={arm,arm+1,arm+1,arm+2,leg,leg+1,leg+1,leg+2};
        for (int j=0;j<8;++j) {
            Frame geometry=compose_frame(&bones[links[j]],&limb[j].geometry);
            limb[j]=bind_part(geometry,geometry);
        }
    }
    for (int i=0;i<COUNT(match_body_chunks);++i) {
        const ImportedChunk *mesh=&match_body_chunks[i];
        draw_body_chunk(mesh,&frames[mesh->bone],coating(mesh->paint,model,a));
    }
    head(&bones[RIG_HEAD],a,FIGHTING);
}

typedef int16_t RecordedFrame[2][RIG_BONES][12];

V3 recorded_mesh_draw(FighterModel model,PairId id,int role,float frame,V3 origin,float heading)
{
    // Two adjacent samples for both wrestlers fit in 1536 bytes.
    static RecordedFrame samples[2] __attribute__((aligned(16)));
    static int file=-1, cached=-1;
    if (file<0) file=dfs_open("/pairs.bin");
    const PairDef *p=&pair_defs[id];
    frame=clampf(frame,0,p->frames-1);
    const int index=(int)fminf(frame,p->frames-2);
    const int offset=p->offset+index*sizeof(RecordedFrame);
    if (offset!=cached) {
        int status=dfs_seek(file,offset,SEEK_SET);
        int bytes=dfs_read(samples,1,sizeof(samples),file);
        assert(status==DFS_ESUCCESS && bytes==sizeof(samples));
        if (status!=DFS_ESUCCESS || bytes!=sizeof(samples)) return origin;
        cached=offset;
    }
    const Frame world=frame_at(origin,v3(1,1,1),heading,0);
    Frame bones[RIG_BONES];
    for (int j=0;j<RIG_BONES;++j) {
        float m[12];
        for (int k=0;k<12;++k) {
            int a=samples[0][role][j][k], b=samples[1][role][j][k];
            m[k]=(a+(frame-index)*(b-a))*rig_unit;
        }
        Frame local={v3(m[3],m[7],m[11]),v3(m[0],m[4],m[8]),v3(m[1],m[5],m[9]),v3(m[2],m[6],m[10])};
        bones[j]=compose_frame(&world,&local);
    }
    if (model==BLAZE_MODEL || model==THUNDER_MODEL) draw_kit(model,bones);
    else if (model==RELAMPAGO_MODEL) draw_relampago(bones,false);
    else draw_recorded_body(model,bones);
    return point(&bones[RIG_PELVIS],rig_center(RIG_PELVIS));
}
