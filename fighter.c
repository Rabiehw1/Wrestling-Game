#include "fighter.h"

typedef struct {
    float x,y,z,yaw_sin,yaw_cos,lean_sin,lean_cos,breadth,height;
} Rig;

typedef struct {
    V3 shoulder, elbow, wrist, hip, knee, ankle;
} SidePose;

static const float pi=3.14159265f;
#define CLOTH_WHITE RGBA32(255,255,255,255)

static Rig rig_make(float x,float y,float z,float angle,float lean,float breadth,float height)
{
    return (Rig){x,y,z,sinf(angle),cosf(angle),sinf(lean),cosf(lean),breadth,height};
}

static V3 transform(const Rig *r,V3 v)
{
    const float lx=v.x*r->lean_cos+v.y*r->height*r->lean_sin;
    const float ly=v.y*r->height*r->lean_cos-v.x*r->lean_sin;
    const float lz=v.z*r->breadth;
    return v3(r->x+lx*r->yaw_cos-lz*r->yaw_sin,r->y+ly,r->z+lx*r->yaw_sin+lz*r->yaw_cos);
}

static V3 transform_normal(const Rig *r,V3 n)
{
    const float x=n.x*r->lean_cos+n.y*r->lean_sin;
    const float y=n.y*r->lean_cos-n.x*r->lean_sin;
    return v3(x*r->yaw_cos-n.z*r->yaw_sin,y,x*r->yaw_sin+n.z*r->yaw_cos);
}

static float light_at(V3 outward)
{
    const float key=fmaxf(0,vdot(outward,v3(-.37f,.81f,.45f)));
    const float bounce=fmaxf(0,vdot(outward,v3(.64f,.37f,-.67f)));
    return .53f+.43f*key+.16f*bounce;
}

static void skin_face(const Rig *r,V3 a,V3 b,V3 c,V3 d,V3 normal,Material mat,color_t color)
{
    const V3 outward=transform_normal(r,normal);
    const V3 center=transform(r,vmix(a,c,.5f));
    if (!scene_visible(outward,center)) return;
    scene_quad(transform(r,a),transform(r,b),transform(r,c),transform(r,d),mat,
               scene_shade(color,light_at(outward)));
}

static void skin_face_uv(const Rig *r,V3 a,V3 b,V3 c,V3 d,V3 normal,Material mat,
                         color_t color,float s0,float t0,float s1,float t1)
{
    const V3 outward=transform_normal(r,normal);
    const V3 center=transform(r,vmix(a,c,.5f));
    if (!scene_visible(outward,center)) return;
    scene_quad_uv(transform(r,a),transform(r,b),transform(r,c),transform(r,d),mat,
                  scene_shade(color,light_at(outward)),s0,t0,s1,t1);
}

typedef struct {
    V3 center;
    float radius;
    Material material;
    color_t color;
} Joint;

/* Each ring is shared by the sections on both sides of the joint. The skin,
 * gear and wrist tape can bend without opening gaps at elbows or knees. */
static void limb(const Rig *rig,const Joint *joints,int count,float ratio)
{
    static const float circle[8][2]={
        {1,0},{.7071f,.7071f},{0,1},{-.7071f,.7071f},
        {-1,0},{-.7071f,-.7071f},{0,-1},{.7071f,-.7071f}
    };
    V3 rings[8][8], normals[8][8];
    float brightness[8][8];
    for(int j=0;j<count;++j) {
        const V3 root=joints[j].center;
        const V3 before=joints[j>0?j-1:j].center;
        const V3 after=joints[j+1<count?j+1:j].center;
        const V3 axis=vnorm(vsub(after,before));
        const V3 guide=fabsf(axis.z)<.85f?v3(0,0,1):v3(0,1,0);
        const V3 right=vnorm(vcross(axis,guide));
        const V3 forward=vcross(right,axis);
        for(int i=0;i<8;++i) {
            const V3 radial=vadd(vmul(right,circle[i][0]),vmul(forward,circle[i][1]*ratio));
            const V3 normal=vadd(vmul(right,circle[i][0]),vmul(forward,circle[i][1]/ratio));
            rings[j][i]=transform(rig,vadd(root,vmul(radial,joints[j].radius)));
            normals[j][i]=transform_normal(rig,normal);
            brightness[j][i]=light_at(normals[j][i]);
        }
    }
    for(int j=0;j<count-1;++j) {
        for(int i=0;i<8;++i) {
            const int n=(i+1)%8;
            const V3 a=rings[j][i], b=rings[j][n], c=rings[j+1][n], d=rings[j+1][i];
            const V3 normal=vadd(vadd(normals[j][i],normals[j][n]),
                                 vadd(normals[j+1][i],normals[j+1][n]));
            if(!scene_visible(normal,vmix(a,c,.5f)))continue;
            const float lights[]={brightness[j][i],brightness[j][n],brightness[j+1][n],brightness[j+1][i]};
            scene_quad_lit(a,b,c,d,joints[j].material,joints[j].color,i/8.0f,0,(i+1)/8.0f,1,lights);
        }
    }
    const int last=count-1;
    const V3 tip=transform(rig,joints[last].center);
    const V3 axis=transform_normal(rig,vnorm(vsub(joints[last].center,joints[last-1].center)));
    if(scene_visible(axis,tip)) {
        const color_t color=scene_shade(joints[last].color,light_at(axis));
        for(int i=0;i<8;++i)scene_face(tip,rings[last][i],rings[last][(i+1)%8],color);
    }
}

static void bone(const Rig *rig,V3 from,V3 to,float start,float end,
                 float ratio,Material material,color_t color,int sides)
{
    const V3 along=vnorm(vsub(to,from));
    const V3 guide=fabsf(along.z)<.76f?v3(0,0,1):v3(0,1,0);
    const V3 right=vnorm(vcross(along,guide));
    const V3 forward=vnorm(vcross(right,along));
    V3 a=vadd(vmul(right,start),from),c=vadd(vmul(right,end),to);
    for(int i=1;i<=sides;++i){
        const float angle=2*pi*i/sides;
        const V3 n=vadd(vmul(right,cosf(angle)),vmul(forward,ratio*sinf(angle)));
        const V3 b=vadd(vmul(n,start),from),d=vadd(vmul(n,end),to);
        const V3 normal=vnorm(vadd(vsub(a,from),vsub(b,from)));
        if(material==SOLID)skin_face(rig,a,b,d,c,normal,material,color);
        else skin_face_uv(rig,a,b,d,c,normal,material,color,(float)(i-1)/sides,0,(float)i/sides,1);
        a=b;c=d;
    }
    for(int end_cap=0;end_cap<2;++end_cap){
        const V3 normal=transform_normal(rig,vmul(along,end_cap?1:-1));
        const V3 center=end_cap?to:from;
        const V3 world=transform(rig,center);
        if(!scene_visible(normal,world))continue;
        const float radius=end_cap?end:start;
        V3 prev=vadd(center,vmul(right,radius));
        for(int i=1;i<=sides;++i) {
            const float a=2*pi*i/sides;
            const V3 next=vadd(center,vadd(vmul(right,radius*cosf(a)),vmul(forward,radius*ratio*sinf(a))));
            const color_t cap=material==BOOTS?RGBA32(29,34,44,255):
                material==GEAR_VOLT?RGBA32(37,90,103,255):material==GEAR_ATLAS?RGBA32(78,45,39,255):color;
            scene_face(world,transform(rig,prev),transform(rig,next),scene_shade(cap,light_at(normal)));
            prev=next;
        }
    }
}

typedef struct { float y, x, depth, width; } Band;

static V3 band_point(Band b, float angle)
{
    return v3(b.x+b.depth*cosf(angle),b.y,b.width*sinf(angle));
}

static void band(const Rig *rig,Band a,Band b,int sides,Material material,color_t color)
{
    for(int i=0;i<sides;++i) {
        const float u=2*pi*i/sides-pi, v=2*pi*(i+1)/sides-pi, middle=(u+v)*.5f;
        const float slope=(a.width-b.width)*1.5f;
        const V3 normal=vnorm(v3(cosf(middle),slope,sinf(middle)));
        const V3 first=band_point(a,u), third=band_point(b,v);
        if(!scene_visible(transform_normal(rig,normal),transform(rig,vmix(first,third,.5f))))continue;
        const float left=light_at(transform_normal(rig,vnorm(v3(cosf(u),slope,sinf(u)))));
        const float right=light_at(transform_normal(rig,vnorm(v3(cosf(v),slope,sinf(v)))));
        const float lights[]={left,right,right,left};
        scene_quad_lit(transform(rig,first),transform(rig,band_point(a,v)),
                       transform(rig,third),transform(rig,band_point(b,u)),
                       material,color,(float)i/sides,clampf((1.22f-b.y)/.47f,0,1),
                       (float)(i+1)/sides,clampf((1.22f-a.y)/.47f,0,1),lights);
    }
}

static void torso(const Rig *rig,Material gear,color_t skin,color_t trim,bool atlas)
{
    const Band belts[]={
        {.75f,-.014f,.14f,.212f},
        {.88f,.005f,.178f,.265f},
        {1.06f,-.012f,.175f,.253f},
        {1.22f,-.002f,.203f,.296f},
        {1.42f,-.017f,.199f,.350f},
        {1.49f,-.033f,.119f,.235f}
    };
    for(int i=0;i<3;++i)band(rig,belts[i],belts[i+1],12,gear,CLOTH_WHITE);
    band(rig,belts[3],belts[4],12,SOLID,skin);
    band(rig,belts[4],belts[5],12,SOLID,skin);
    for(int s=-1;s<=1;s+=2){
        const float thick=atlas?.085f:.058f;
        const float z=s*.187f;
        const V3 w0=v3(.172f,1.12f,z-s*thick), w1=v3(.145f,1.12f,z+s*thick),
                 w2=v3(.136f,1.48f,z+s*thick), w3=v3(.163f,1.48f,z-s*thick);
        skin_face(rig,w0,w1,w2,w3,v3(1,.1f,s*.25f),gear,CLOTH_WHITE);
        skin_face(rig,v3(-.153f,1.12f,z+s*thick),v3(-.177f,1.12f,z-s*thick),
                  v3(-.129f,1.48f,z-s*thick),v3(-.098f,1.48f,z+s*thick),
                  v3(-1,.1f,s*.25f),gear,CLOTH_WHITE);
        skin_face(rig,v3(.177f,1.12f,z-s*thick),v3(.172f,1.12f,z-s*thick*.68f),
                  v3(.151f,1.48f,z-s*thick*.68f),v3(.16f,1.48f,z-s*thick),
                  v3(1,.1f,0),SOLID,trim);
    }
    const Band neck_base={1.45f,-.019f,.125f,.207f}, neck_top={1.57f,.017f,.094f,.103f};
    band(rig,neck_base,neck_top,12,SOLID,skin);
    bone(rig,v3(.017f,1.54f,0),v3(.027f,1.61f,0),.103f,.089f,1,SOLID,skin,8);
}

static void head(const Rig *rig,color_t skin,bool atlas)
{
    const color_t hair=atlas?RGBA32(46,37,33,255):RGBA32(26,32,39,255);
    const color_t beard=RGBA32(64,44,37,255);
    const Band skull[]={
        {1.58f,.034f,.068f,.073f},
        {1.62f,.038f,.104f,.106f},
        {1.70f,.022f,.120f,.132f},
        {1.78f,.012f,.121f,.131f},
        {1.84f,-.003f,.112f,.113f},
        {1.875f,-.022f,.075f,.078f},
        {1.884f,-.028f,.008f,.011f}
    };
    const Material face=atlas?FACE_ATLAS:FACE_VOLT;
    for (int i=0;i<6;++i) {
        for(int s=0;s<12;++s) {
            const float a=2*pi*s/12-pi,b=2*pi*(s+1)/12-pi,mid=(a+b)*.5f;
            const V3 normal=vnorm(v3(cosf(mid),.16f,sinf(mid)));
            const V3 first=band_point(skull[i],a), second=band_point(skull[i],b);
            const V3 third=band_point(skull[i+1],b), fourth=band_point(skull[i+1],a);
            if(i<4 && s>=4 && s<8){
                skin_face_uv(rig,first,second,third,fourth,normal,face,CLOTH_WHITE,
                             (s-4)*.25f,(1.84f-skull[i+1].y)/.26f,
                             (s-3)*.25f,(1.84f-skull[i].y)/.26f);
            } else {
                const bool cap=i>=4 || (i==3 && cosf(mid)<.26f) || (!atlas && i==2 && cosf(mid)<-.45f);
                skin_face(rig,first,second,third,fourth,normal,SOLID,cap?hair:i==0&&atlas?beard:skin);
            }
        }
    }
}

static SidePose pose_side(const Wrestler *w,FighterDirection dir,int side)
{
    const float walk=dir.action==WALK_ON||dir.action==STEP_IN?1:w->walk;
    const float step=sinf(w->step)*side*walk;
    const float stride=step*.29f, raise=fmaxf(step,0)*.12f;
    SidePose p={
        .hip={-.016f,.88f,side*.132f},
        .knee={.089f+stride*.49f,.50f+raise*.30f,side*.214f},
        .ankle={-.025f+stride+side*.072f,.136f+raise,side*.235f},
        .shoulder={.006f,1.407f,side*.308f},
        .elbow={.075f-stride*.60f,1.143f,side*.430f},
        .wrist={.286f-stride*.66f,1.173f,side*.324f}
    };
    if(dir.action==IN_RING && w->swing>0) {
        const float total=w->move==GRAPPLE_MOVE?28:16;
        const float push=sinf(pi*(1.0f-w->swing/total));
        if(w->move==GRAPPLE_MOVE || side==1) {
            p.elbow=v3(.14f+push*.29f,1.26f+push*.05f,side*(.41f-push*.10f));
            p.wrist=v3(.25f+push*.47f,1.27f+push*.11f,side*(.31f-push*.14f));
        }
    } else if(dir.action==STEP_IN) {
        const float duck=sinf(pi*dir.phase);
        p.knee.y+=.20f*duck;
        p.ankle.y+=side==1?.24f*duck:.06f*duck;
        p.elbow=vmix(p.elbow,v3(.14f,1.22f,side*.49f),duck);
        p.wrist=vmix(p.wrist,v3(.47f,1.36f,side*.48f),duck);
    } else if(dir.action==VOLT_SALUTE) {
        const float lift=clampf(dir.phase,0,1);
        p.elbow=vmix(p.elbow,v3(.02f,1.60f,side*.58f),lift);
        p.wrist=vmix(p.wrist,v3(.15f,1.95f,side*.48f),lift);
    } else if(dir.action==ATLAS_STOMP) {
        const float hit=clampf(dir.phase,0,1);
        if(side==1) {
            p.elbow=vmix(p.elbow,v3(.08f,1.48f,.55f),hit);
            p.wrist=vmix(p.wrist,v3(.13f,2.02f,.35f),hit);
        } else {
            p.elbow=v3(.12f,1.18f,-.36f);
            p.wrist=v3(.30f,1.24f,-.14f);
        }
        p.knee.x+=hit*.13f;
        p.ankle.z+=side*.075f;
    } else if(dir.action==CLINCH_ATTACK||dir.action==CLINCH_RECEIVE) {
        const float pounce=clampf(dir.phase,0,1);
        const float hand=dir.action==CLINCH_ATTACK?.61f:.45f;
        p.elbow=vmix(p.elbow,v3(.26f,1.32f,side*.42f),pounce);
        p.wrist=vmix(p.wrist,v3(hand,1.39f,side*.24f),pounce);
        p.knee.x+=.08f*pounce;
    } else if(dir.action==PIN_COVER) {
        p.elbow=v3(.18f,1.04f,side*.37f);
        p.wrist=v3(.43f,.86f,side*.28f);
        p.knee=v3(.15f,.85f,side*.32f);
        p.ankle=v3(-.15f,.57f,side*.28f);
    }
    return p;
}

static void fighter_shadow(float x,float z,float angle,float width)
{
    const V3 center=v3(x,.013f,z), front=v3(cosf(angle),0,sinf(angle)), side=v3(-sinf(angle),0,cosf(angle));
    const color_t shadow=RGBA32(89,96,113,255);
    V3 prev=vadd(center,vmul(front,.43f*width));
    for(int i=1;i<=8;++i){
        const float a=2*pi*i/8;
        const V3 next=vadd(center,vadd(vmul(front,.43f*width*cosf(a)),vmul(side,.38f*width*sinf(a))));
        scene_face(center,prev,next,shadow);
        prev=next;
    }
}

void fighter_draw(const Wrestler *w,int player,FighterDirection direction)
{
    const bool atlas=player==1;
    const color_t skin=atlas?RGBA32(166,107,78,255):RGBA32(220,162,119,255);
    const color_t trim=atlas?RGBA32(221,96,39,255):RGBA32(87,191,211,255);
    const color_t tape=atlas?RGBA32(47,48,56,255):RGBA32(228,218,193,255);
    const Material gear=atlas?GEAR_ATLAS:GEAR_VOLT;
    const float fall=direction.action==PINNED?1.0f:
        direction.action==IN_RING && w->recovery>20?clampf((62-w->recovery)*.09f+.12f,0,1):0;
    const bool in_clinch=direction.action==CLINCH_ATTACK||direction.action==CLINCH_RECEIVE;
    const float duck=direction.action==STEP_IN?sinf(direction.phase*pi):0;
    const float crouch=direction.action==PIN_COVER?.47f:in_clinch?.08f*direction.phase:.08f*duck;
    const float lean=fall>0?-fall*1.48f:direction.action==PIN_COVER?.51f:
        in_clinch?.26f*direction.phase:
        direction.action==STEP_IN?.96f*duck:w->swing>0?.11f:.035f;
    const float elevation=direction.lift-crouch+fall*.24f;
    const Rig rig=rig_make(w->x,elevation,w->z,w->angle,lean,atlas?1.27f:1,atlas?1.040f:1);
    if(direction.lift>=0)fighter_shadow(w->x,w->z,w->angle,1+fall*.55f);
    torso(&rig,gear,skin,trim,atlas);
    head(&rig,skin,atlas);
    for(int side=-1;side<=1;side+=2) {
        const SidePose p=pose_side(w,direction,side);
        const color_t boot_sole=RGBA32(29,34,44,255);
        const Joint leg[]={
            {p.hip,.128f,gear,CLOTH_WHITE},
            {vmix(p.hip,p.knee,.37f),.144f,gear,CLOTH_WHITE},
            {vmix(p.hip,p.knee,.62f),.124f,SOLID,skin},
            {p.knee,.102f,BOOTS,CLOTH_WHITE},
            {vmix(p.knee,p.ankle,.46f),.095f,BOOTS,CLOTH_WHITE},
            {vadd(p.ankle,v3(0,-.026f,0)),.077f,SOLID,boot_sole}
        };
        limb(&rig,leg,sizeof(leg)/sizeof(leg[0]),.94f);
        bone(&rig,vadd(p.ankle,v3(-.075f,-.065f,0)),vadd(p.ankle,v3(.18f,-.075f,0)),
             .087f,.066f,.91f,BOOTS,CLOTH_WHITE,8);

        const V3 arm_axis=vnorm(vsub(p.wrist,p.elbow));
        const color_t hand=atlas?tape:skin;
        const Joint arm[]={
            {p.shoulder,.105f,SOLID,skin},
            {vmix(p.shoulder,p.elbow,.23f),atlas?.150f:.129f,SOLID,skin},
            {vmix(p.shoulder,p.elbow,.61f),.112f,SOLID,skin},
            {p.elbow,.082f,SOLID,skin},
            {vmix(p.elbow,p.wrist,.34f),.095f,SOLID,skin},
            {vmix(p.elbow,p.wrist,.77f),.068f,SOLID,tape},
            {p.wrist,.069f,SOLID,hand},
            {vadd(p.wrist,vmul(arm_axis,.085f)),.049f,SOLID,hand}
        };
        limb(&rig,arm,sizeof(arm)/sizeof(arm[0]),.92f);
    }
}

void referee_draw(float x,float z,float time,int count)
{
    const bool down=count>=0;
    const float y=down?-.65f:0;
    const Rig rig=rig_make(x,y,z,2.0f,down?.32f:.03f,.77f,.95f);
    const color_t skin=RGBA32(197,147,117,255), dark=RGBA32(31,34,44,255), light=RGBA32(208,210,202,255);
    const Band a={.82f,0,.142f,.213f}, b={1.41f,0,.176f,.28f};
    for(int i=0;i<12;++i){
        const float u=2*pi*i/12, v=2*pi*(i+1)/12, m=(u+v)*.5f;
        skin_face(&rig,band_point(a,u),band_point(a,v),band_point(b,v),band_point(b,u),
                  v3(cosf(m),0,sinf(m)),SOLID,i%2?light:dark);
    }
    bone(&rig,v3(.004f,1.38f,0),v3(.027f,1.63f,0),.075f,.085f,1,SOLID,skin,8);
    head(&rig,skin,false);
    for(int i=-1;i<=1;i+=2){
        const V3 knee=down?v3(.19f,.67f,i*.23f):v3(.02f,.50f,i*.16f);
        const V3 ankle=down?v3(-.14f,.74f,i*.21f):v3(.008f,.12f,i*.16f);
        bone(&rig,v3(0,.87f,i*.15f),knee,.11f,.078f,1,SOLID,dark,6);
        bone(&rig,knee,ankle,.078f,.067f,1,SOLID,dark,6);
        const float swing=down&&i==1? sinf(time*12.5f)*.30f:0;
        bone(&rig,v3(0,1.36f,i*.25f),v3(.096f,1.05f+swing*.25f,i*.35f),.075f,.055f,1,SOLID,light,6);
        bone(&rig,v3(.096f,1.05f+swing*.25f,i*.35f),v3(.23f,.79f+swing,i*.33f),.058f,.04f,1,SOLID,skin,6);
    }
}
