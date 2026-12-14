#include "fighter_mesh.h"

typedef struct {
    const SceneSkinPart *parts;
    int count;
} ModelSkin;

#define SKIN(parts) {parts, sizeof(parts)/sizeof(*(parts))}
#include "assets/roster_mesh.inc"
#undef SKIN

void fighter_mesh_draw(FighterModel model, const Pose *pose)
{
    // Only the immutable geometry is cached. Both controller slots have
    // independent animation state even when they use the same model.
    static rspq_block_t *blocks[ROSTER_COUNT];
    const Rig *rig = &rigs[model];
    const int count = JOINTS + rig->mix_count;
    if (!blocks[model])
        blocks[model] = scene_build_skin(skins[model].parts,skins[model].count,count);
    SceneTransform palette[PALETTE];
    motion_skin(rig,pose,palette);
    scene_draw_skin(blocks[model],palette,count);
}
