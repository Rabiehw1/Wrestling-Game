#include "fighter.h"
#include <assert.h>
#include <stdio.h>

static void shadow(V3 center, FighterModel model)
{
    const float width = model==ATLAS_MODEL ? .48f : .42f;
    center.y = .014f;
    V3 last = vadd(center,v3(.48f,0,0));
    for (int i=1; i<=10; ++i) {
        const float angle = .62831853f*i;
        V3 next = vadd(center,v3(.48f*cosf(angle),0,width*sinf(angle)));
        scene_face(center,last,next,RGBA32(91,99,118,255));
        last = next;
    }
}

void fighter_draw(FighterPlayback *actor, FighterModel model, Motion motion, unsigned tick)
{
    // Only two adjacent keys (320 bytes) per actor need to reside in RAM.
    static int file = -1;
    if (file<0) file = dfs_open("/roster.bin");
    float fraction;
    unsigned offset = motion_offset(motion,&fraction);
    if (!actor->player.valid || actor->page!=offset) {
        int status = dfs_seek(file,offset,SEEK_SET);
        int bytes = dfs_read(actor->samples,1,sizeof(actor->samples),file);
        assert(status==DFS_ESUCCESS && bytes==sizeof(actor->samples));
        if (status!=DFS_ESUCCESS || bytes!=sizeof(actor->samples)) return;
        actor->page = offset;
    }
    motion_sample(&actor->player,tick,motion,fraction,actor->samples);
    const Pose *pose = &actor->player.current;
    if (motion.origin.y>=0) shadow(pose->pelvis,model);
    fighter_mesh_draw(model,pose);
}
