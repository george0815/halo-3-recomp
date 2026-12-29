// Questions about the walls and floors that one can bump into, and about glass that can break.
//
// The shape for bumping into (the "collision geometry") isn't in the level's file itself but is loaded separately. The
// game keeps a table of where it is, for each part of the level (BSP). Things that a level uses many times (a pillar, a
// crate) are stored once, as a "definition"; each place where one stands is an "instance".
// H3Native/README.md explains how to read these functions; names are guesses.

#ifdef H3_HAVE_TAG_LAYOUTS

#include "game_function.h"
#include "guest_call.h"
#include "memory.h"
#include "replace.h"
#include "structures/structure_bsps.h"
#include "tags/tag_cache.h"
#include "types/variables_levels.h"

H3_GAME_FUNCTION(8209E520, structure_bsp_get_breakable_surface_set_count);

namespace
{
    using namespace h3::native::vars;
    namespace host = h3::native::tags::host;
    using h3::GuestRef;
    using h3::native::structures::ScenarioBsp;

    constexpr uint32_t kTlsGameStateCopy = 116;          // u32 index
    constexpr uint32_t kInstanceDefinitionBytes = 184;
    constexpr uint32_t kInstanceCollisionInfo = 20;
    constexpr uint32_t kInstanceRenderBspCount = 116;
    constexpr uint32_t kInstanceBreakableSurfaceSetCount = 140;
    constexpr uint32_t kCollisionSurfaceCount = 60;
    constexpr uint32_t kCollisionSurfaces = 64;
    constexpr uint32_t kSurfaceBytes = 12;
    constexpr uint8_t kSurfaceBreakable = 1u << 3;

    uint32_t Load32(uint32_t address) { return GuestRef<uint32_t>(address); }

    uint32_t GameStateCopy(const PPCContext& ctx) { return Load32(Load32(ctx.r13.u32) + kTlsGameStateCopy); }

    // The BSP's own collision BSP (guest address, 0 if not loaded).
    uint32_t BspCollision(const PPCContext& ctx, uint32_t bsp)
    {
        // There are two copies of the game's state, one for each thread that needs it
        uint32_t copy = GameStateCopy(ctx);
        return Load32(kStructureTable + (((copy << 6) + bsp) << 2));
    }

    // The guest address of the BSP's instanced geometry definition at index (the copy's table, unchecked like the
    // originals).
    uint32_t InstanceDefinition(const PPCContext& ctx, uint32_t bsp, int32_t definition)
    {
        uint32_t copy = GameStateCopy(ctx);
        uint32_t definitions = Load32(kStructurePieces + (copy << 8) + bsp * 12);
        return definitions + uint32_t(definition) * kInstanceDefinitionBytes;
    }
}

// Gives how many sets of breakable surfaces (panes of glass) a part of the level or an instance has.
//   In:  r3 part of the level; r4 instance, or NONE
//   Out: r3 = how many
// (name unconfirmed)
H3_REPLACE_INT(8209E520, structure_bsp_get_breakable_surface_set_count, {
    const host::scenario_structure_bsp_tag* bsp = ScenarioBsp(int32_t(ctx.r3.u32));
    if (!bsp)
        return std::nullopt;
    int32_t instance = int32_t(ctx.r4.u32);
    const auto& structure = bsp->scenario_structure_bsp;
    // The part of the level itself
    if (instance == -1)
        return uint32_t(structure.breakable_surface_sets.storedCount);
    const auto& instances = structure.instanced_geometry_instances;
    if (instance < 0 || instance >= instances.storedCount)
        return 0u;
    if (instance >= instances.count)
        return std::nullopt;
    // The instance's definition knows it
    uint32_t definition = InstanceDefinition(ctx, ctx.r3.u32, instances[instance].instance_definition);
    return Load32(definition + kInstanceBreakableSurfaceSetCount);
})

// Whether a surface is a certain breakable one.
//   In:  r3 part of the level; r4 instance, or NONE; r5 number of the breakable one, r6 its set; r7 surface
//   Out: r3 = 1 or 0
// (name unconfirmed)
H3_REPLACE_INT(8222B628, structure_collision_surface_is_breakable_surface, {
    int32_t instance = int32_t(ctx.r4.u32);
    uint32_t collision;
    // Where is the shape? In the part of the level, or in the instance's definition
    if (instance == -1)
        collision = BspCollision(ctx, ctx.r3.u32);
    else
    {
        const host::scenario_structure_bsp_tag* bsp = ScenarioBsp(int32_t(ctx.r3.u32));
        if (!bsp)
            return std::nullopt;
        // Many instances can share one definition; the instance says which it is
        const auto& instances = bsp->scenario_structure_bsp.instanced_geometry_instances;
        if (instance < 0 || instance >= instances.storedCount)
            return 0u;
        if (instance >= instances.count)
            return std::nullopt;
        collision = InstanceDefinition(ctx, ctx.r3.u32, instances[instance].instance_definition) + kInstanceCollisionInfo;
    }
    // It isn't loaded
    if (collision == 0)
        return 0u;
    int32_t surface = int32_t(ctx.r7.u32);
    if (surface < 0 || surface >= int32_t(Load32(collision + kCollisionSurfaceCount)))
        return 0u;
    // Is the surface breakable, and is it this one?
    uint32_t entry = Load32(collision + kCollisionSurfaces) + uint32_t(surface) * kSurfaceBytes;
    if (!(uint8_t(GuestRef<uint8_t>(entry + 10)) & kSurfaceBreakable))
        return 0u;
    if (int32_t(int16_t(uint16_t(GuestRef<uint16_t>(entry + 8)))) != int32_t(ctx.r5.u32))
        return 0u;
    return int32_t(int16_t(uint16_t(GuestRef<uint16_t>(entry + 6)))) == int32_t(ctx.r6.u32) ? 1u : 0u;
})

// Whether something that was hit is an ordinary wall or floor.
//   In:  r3 what was hit {+0 kind, +56 instance, +72 part of the level, +80 surface}
//   Out: r3 = 1 or 0
// (name unconfirmed)
H3_REPLACE_INT(8222D498, collision_result_surface_is_plain, {
    constexpr uint32_t kType = 0, kInstance = 56, kBsp = 72, kSurface = 80;
    constexpr uint8_t kExcludedFlags = 0x3B;  // two sided, invisible, breakable, invalid, conveyor
    uint32_t result = ctx.r3.u32;
    // 4: an object
    if (int32_t(Load32(result + kType)) == 4)
        return 0u;
    int32_t instance = int32_t(Load32(result + kInstance));
    uint32_t bspIndex = Load32(result + kBsp);
    // Where is the shape?
    uint32_t collision;
    if (instance == -1)
        collision = BspCollision(ctx, bspIndex);
    else
    {
        const host::scenario_structure_bsp_tag* bsp = ScenarioBsp(int32_t(bspIndex));
        if (!bsp)
            return std::nullopt;
        const auto& instances = bsp->scenario_structure_bsp.instanced_geometry_instances;
        if (instance < 0 || instance >= instances.count)
            return std::nullopt;  // the original doesn't range-check it
        uint32_t definition = InstanceDefinition(ctx, bspIndex, instances[instance].instance_definition);
        if (int32_t(Load32(definition + kInstanceRenderBspCount)) != 0)
            return 0u;
        collision = definition + kInstanceCollisionInfo;
    }
    if (collision == 0)
        return 0u;
    uint32_t surface = Load32(result + kSurface);
    uint32_t entry = Load32(collision + kCollisionSurfaces) + surface * kSurfaceBytes;
    // Glass, a moving belt and the like don't count, and it has to have a material
    if (uint8_t(GuestRef<uint8_t>(entry + 10)) & kExcludedFlags)
        return 0u;
    return uint16_t(GuestRef<uint16_t>(entry + 4)) != 0xFFFF ? 1u : 0u;
})

// Gives where the state of a set of breakable surfaces is: which of them are broken.
//   In:  r3 part of the level; r4 instance, or NONE
//   Out: r3 = address (56 bytes), or 0
// (name unconfirmed)
H3_REPLACE_INT(8209E468, breakable_surface_set_get, {
    constexpr uint32_t kTlsBreakableSurfaceGlobals = 172;
    constexpr uint32_t kBspMask = 8;
    constexpr uint32_t kSetStates = 3576;
    constexpr uint32_t kSetStateBytes = 56;
    uint32_t bsp = ctx.r3.u32;
    uint32_t instance = ctx.r4.u32;
    uint32_t globals = Load32(Load32(ctx.r13.u32) + kTlsBreakableSurfaceGlobals);
    uint32_t shift = bsp & 63;  // slw
    // Is this part of the level loaded?
    uint32_t bit = shift < 32 ? 1u << shift : 0u;
    if ((Load32(globals + kBspMask) & bit) == 0)
        return 0u;
    // Does it have any?
    if (int32_t(h3::native::Call(ctx, base, structure_bsp_get_breakable_surface_set_count, bsp, instance)) <= 0)
        return 0u;
    // A table says which one it is: first the parts of the level, then their instances
    uint32_t slot = instance == 0xFFFFFFFFu ? bsp + 0x10000 - 6404 : (bsp << 12) + instance + 0x10000 - 6388;
    int32_t index = int16_t(uint16_t(GuestRef<uint16_t>(globals + (slot << 1))));
    if (index == -1)
        return 0u;
    return globals + uint32_t(index) * kSetStateBytes + kSetStates;
})

#endif
