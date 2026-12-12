#include "fighter_mesh.h"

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
    float muscle;
} Appearance;

static const Appearance appearances[] = {
    [VOLT_MODEL] = {
        {1.00f,1.00f,1.00f}, GEAR_VOLT, TRUNKS_VOLT, BOOTS_VOLT, FACE_VOLT,
        {205,141,103,255}, {229,219,201,255}, {205,141,103,255}, {33,48,54,255}, {20,26,31,255}, 1.00f
    },
    [ATLAS_MODEL] = {
        {1.10f,1.06f,1.16f}, GEAR_ATLAS, TRUNKS_ATLAS, BOOTS_ATLAS, FACE_ATLAS,
        {169,110,83,255}, {61,44,39,255}, {51,36,34,255}, {43,35,39,255}, {25,22,27,255}, 1.15f
    },
    [REFEREE_MODEL] = {
        {.87f,.96f,.83f}, REFEREE_SHIRT, SOLID, BOOTS, FACE_VOLT,
        {187,133,101,255}, {32,34,41,255}, {187,133,101,255}, {33,35,43,255}, {23,25,30,255}, .84f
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

static void shoulders(const Frame *frame, const Appearance *a, Detail detail)
{
    static const float muscle[] = {0,0,.008f,.004f,.009f,.021f,.034f,.023f,.008f,0,0,0};
    static const uint8_t medium[] = {0,1,2,4,5,6,7,9,10,11};
    static const uint8_t distant[] = {0,2,4,6,8,10,11};
    const uint8_t *indices = detail==RINGSIDE ? NULL : detail==FIGHTING ? medium : distant;
    const int rows=detail==RINGSIDE ? COUNT(chest) : detail==FIGHTING ? COUNT(medium) : COUNT(distant);
    const int sides=detail==RINGSIDE ? 16 : detail==FIGHTING ? 12 : 8;
    Ring rings[COUNT(chest)];
    body_rings(rings,frame,chest,rows,a->top,muscle,indices,sides);
    draw_shell(rings,rows,sides);
}

static void arm(const Frame *frame, const Appearance *a, const FighterSide *s, int sign, Detail detail)
{
    const color_t skin = a->skin;
    const color_t fist = a->fist;
    const bool referee=detail==OFFICIAL;
    const color_t shoulder = referee ? COLOR(213,213,206) : skin;
    const float m = a->muscle;
    const V3 axis = vnorm(vsub(s->wrist,s->elbow));
    const V3 hand = vadd(s->wrist,vmul(axis,.135f));
    const Joint joints[] = {
        {s->shoulder,.115f*m,.104f*m,0,SOLID,shoulder},
        {vmix(s->shoulder,s->elbow,.22f),.142f*m,.126f*m,0,SOLID,shoulder},
        {vmix(s->shoulder,s->elbow,.47f),.128f*m,.116f*m,0,SOLID,skin},
        {vmix(s->shoulder,s->elbow,.79f),.104f*m,.100f*m,0,SOLID,skin},
        {s->elbow,.081f*m,.084f*m,0,SOLID,skin},
        {vmix(s->elbow,s->wrist,.29f),.099f*m,.090f*m,0,SOLID,skin},
        {vmix(s->elbow,s->wrist,.71f),.074f*m,.066f*m,0,SOLID,referee?skin:a->tape},
        {s->wrist,.067f*m,.064f*m,0,SOLID,fist},
        {vmix(s->wrist,hand,.41f),.079f*m,.077f*m,0,SOLID,fist},
        {vmix(s->wrist,hand,.82f),.063f*m,.073f*m,0,SOLID,fist},
        {hand,.018f,.031f,0,SOLID,fist},
    };
    if (detail==RINGSIDE) {
        tube(frame,joints,COUNT(joints),8);
    } else if (detail==FIGHTING) {
        const Joint medium[]={joints[0],joints[1],joints[3],joints[4],joints[5],
                              joints[6],joints[7],joints[9],joints[10]};
        tube(frame,medium,COUNT(medium),8);
        return;
    } else {
        const Joint distant[]={joints[0],joints[2],joints[4],joints[6],joints[9],joints[10]};
        tube(frame,distant,COUNT(distant),4);
        return;
    }
    const V3 thumb = vadd(vmix(s->wrist,hand,.38f),v3(.013f,.017f,-sign*.058f));
    const Joint grip[] = {
        {vmix(s->wrist,hand,.16f),.036f,.044f,0,SOLID,fist},
        {thumb,.035f,.032f,0,SOLID,fist},
        {vadd(thumb,vmul(axis,.047f)),.012f,.014f,0,SOLID,fist},
    };
    tube(frame,grip,COUNT(grip),8);
}

static void boot(const Frame *leg, const Appearance *a, const FighterSide *s, Detail detail)
{
    static const struct { float x, width, bottom, top, v; } shape[] = {
        {-.125f,.015f,-.071f,.006f,.91f},
        {-.102f,.078f,-.127f,.055f,.83f},
        {-.036f,.094f,-.139f,.067f,.66f},
        {.068f,.096f,-.139f,.042f,.49f},
        {.160f,.099f,-.139f,-.005f,.26f},
        {.228f,.078f,-.130f,-.035f,.09f},
        {.246f,.030f,-.104f,-.068f,.024f},
    };
    const Frame shoe = articulate(leg,s->ankle,v3(0,0,0),0,s->toe_angle);
    Ring rings[COUNT(shape)];
    static const uint8_t medium[]={0,1,2,4,5,6};
    static const uint8_t distant[]={0,2,4,6};
    const uint8_t *indices=detail==RINGSIDE ? NULL : detail==FIGHTING ? medium : distant;
    const int rows=detail==RINGSIDE ? COUNT(shape) : detail==FIGHTING ? COUNT(medium) : COUNT(distant);
    const int sides=detail==OFFICIAL ? 4 : 8;
    for (int i=0; i<rows; ++i) {
        const int section=indices ? indices[i] : i;
        const float x=shape[section].x, bottom=shape[section].bottom, top=shape[section].top;
        rings[i].center = point(&shoe,vadd(s->ankle,v3(x,(top+bottom)*.5f,0)));
        rings[i].material = a->boots;
        rings[i].tint = COLOR(255,255,255);
        rings[i].v = shape[section].v;
        for (int j=0; j<sides; ++j) {
            const float *direction = direction_at(j,sides);
            const float height = clampf((direction[0]+.58f)*.64f,0,1);
            const V3 offset = v3(x,bottom+(top-bottom)*height,direction[1]*shape[section].width);
            rings[i].vertex[j] = point(&shoe,vadd(s->ankle,offset));
        }
    }
    draw_shell(rings,rows,sides);
    const V3 toe = point(&shoe,vadd(s->ankle,v3(.252f,-.092f,0)));
    for (int i=0; i<sides; ++i)
        scene_face(toe,rings[rows-1].vertex[i],rings[rows-1].vertex[(i+1)%sides],a->leather);
}

static void leg(const Frame *frame, const Appearance *a, const FighterSide *s, Detail detail)
{
    const color_t white=COLOR(255,255,255), dark=COLOR(40,41,47);
    const bool referee=detail==OFFICIAL;
    const color_t skin = referee ? dark : a->skin;
    const color_t trunks = referee ? dark : white;
    const color_t pad = referee ? dark : a->leather;
    const float m = a->muscle;
    const Joint joints[] = {
        {s->hip,.139f*m,.123f*m,0,a->trunks,trunks},
        {vmix(s->hip,s->knee,.29f),.165f*m,.148f*m,.38f,a->trunks,trunks},
        {vmix(s->hip,s->knee,.55f),.141f*m,.130f*m,.95f,SOLID,skin},
        {vmix(s->hip,s->knee,.81f),.113f*m,.102f*m,0,SOLID,pad},
        {s->knee,.123f*m,.104f*m,.40f,SOLID,pad},
        {vmix(s->knee,s->ankle,.26f),.107f*m,.092f*m,.05f,a->boots,white},
        {vmix(s->knee,s->ankle,.43f),.098f*m,.089f*m,.24f,a->boots,white},
        {vmix(s->knee,s->ankle,.64f),.105f*m,.086f*m,.38f,a->boots,white},
        {vmix(s->knee,s->ankle,.85f),.081f*m,.073f*m,.73f,a->boots,white},
        {vadd(s->ankle,v3(0,-.064f,0)),.075f*m,.071f*m,.97f,SOLID,a->sole},
    };
    if (detail==RINGSIDE) {
        tube(frame,joints,COUNT(joints),8);
    } else if (detail==FIGHTING) {
        const Joint medium[]={joints[0],joints[1],joints[2],joints[3],joints[4],
                              joints[5],joints[7],joints[9]};
        tube(frame,medium,COUNT(medium),8);
    } else {
        const Joint distant[]={joints[0],joints[2],joints[4],joints[5],joints[9]};
        tube(frame,distant,COUNT(distant),4);
    }
    boot(frame,a,s,detail);
}

void fighter_mesh_draw(FighterModel model, V3 origin, float heading, const FighterPose *pose)
{
    const Appearance *a = &appearances[model];
    const Frame lower = frame_at(origin,a->scale,heading,pose->fall);
    const Frame upper = articulate(&lower,v3(0,.904f,0),v3(0,-pose->pelvis_drop,0),
                                   pose->twist,pose->lean);
    const Frame skull_frame = articulate(&upper,v3(.031f,1.604f,0),v3(0,0,0),pose->head_turn,-pose->lean*.34f);
    const Detail detail=model==REFEREE_MODEL ? OFFICIAL : pose->entrance ? RINGSIDE : FIGHTING;
    shoulders(&upper,a,detail);
    head(&skull_frame,a,detail);
    for (int i=0; i<2; ++i) {
        leg(&lower,a,&pose->sides[i],detail);
        arm(&upper,a,&pose->sides[i],2*i-1,detail);
    }
}
