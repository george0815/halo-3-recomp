// Objects can be attached to each other: a gun to a soldier, the soldier to a vehicle. These functions go up from
// parent to parent. Nothing in the game changes here.
//
// Structures used:
//   - object header (16 bytes, TLS 16): +3 type, +12 address of the object's data
//   - object data: +4 flags, +16 parent, +154 type
// H3Native/README.md explains how to read these functions; names are guesses.

#include "game/game_state_layout.h"
#include "guest_call.h"
#include "objects/object_reads.h"
#include "replace.h"
#include "types/variables_levels.h"

#include <cstdint>

H3_GAME_FUNCTION(8209FB10, matrix4x3_inverse_transform_point);
H3_GAME_FUNCTION(820AC2E8, attachment_get_world_matrix);

namespace
{
    using namespace h3::native::vars;
    namespace objects = h3::native::objects;
    using objects::Load16;
    using objects::Load32;
    using objects::Load8;
    using objects::ObjectData;
    namespace tls = h3::native::game::tls;
    using objects::kNone;
    using h3::native::Call;

    constexpr uint32_t kParent = 16;

    // Goes up as long as an object has a certain flag: gives the first without it, or NONE when even the
    // outermost has it
    uint32_t FlaggedParentEnd(const PPCContext& ctx, uint32_t object)
    {
        // >> 26 moves the flag to the lowest bit, & 1 drops the others
        while (object != kNone && ((Load32(ObjectData(ctx, object) + 4) >> 26) & 1) != 0)
            object = Load32(ObjectData(ctx, object) + kParent);
        return object;
    }

    // The outermost object: go up until there is none above. NONE for NONE
    uint32_t RootObject(const PPCContext& ctx, uint32_t object)
    {
        uint32_t root = kNone;
        for (; object != kNone; object = Load32(ObjectData(ctx, object) + kParent))
            root = object;
        return root;
    }
}

// Gives the first object on the way up that isn't "part of" its parent (flag 26). See FlaggedParentEnd above.
//   In:  r3 object
//   Out: r3 = that object, or NONE
// (name unconfirmed: the flag's meaning is a guess)
H3_REPLACE_INT(820AE108, object_get_first_independent_parent, { return FlaggedParentEnd(ctx, ctx.r3.u32); })

// Gives the vehicle that carries an object, or the object itself.
//   In:  r3 object
//   Out: r3 = the vehicle (type 1), or the object
// (name unconfirmed)
H3_REPLACE_INT(820AE098, object_or_carrying_vehicle, {
    uint32_t end = FlaggedParentEnd(ctx, ctx.r3.u32);
    return Load8(objects::ObjectHeader(ctx, end) + 3) == 1 ? end : ctx.r3.u32;
})

// Whether the object at the top (attached to nothing) is in a state in which it can stay as it is.
//   In:  r3 object
//   Out: r3 = 1 or 0
// (name unconfirmed)
H3_REPLACE_INT(820B3180, object_root_is_settled, {
    uint32_t data = ObjectData(ctx, RootObject(ctx, ctx.r3.u32));
    uint32_t type = Load8(data + 154);
    // Two types can be: number 11, by a byte and a flag...
    if (type == 11)
        return Load8(data + 442) != 1 || ((Load16(data + 364) >> 7) & 1) == 0 ? 1u : 0u;
    // ... and a biped (type 0), unless the tick at +1100 is another than the present one
    if (type != 0)
        return 0;
    return Load32(data + 1104) != kNone || Load32(data + 1100) == Load32(objects::TlsSlot(ctx, tls::kGameTimeGlobals) + 12) ? 1u : 0u;
})

// Whether a point is inside one of the scenario's boxes. The box can be attached to an object and turn with it.
//   In:  r3 number of the box (68 bytes each); r4 point
//   Out: r3 = 1 or 0
// (name unconfirmed)
H3_REPLACE_INT(820AC230, marker_volume_contains_point, {
    constexpr uint32_t kRealZero = 0x8202251C;  // 0.0
    uint32_t offset = ctx.r3.u32 * 68, point = ctx.r4.u32, scenario = Load32(kScenario);
    h3::native::GuestFrame frame(ctx, base, 112);
    uint32_t local = frame.Address(0), matrix = frame.Address(16);
    // Where is the box now? Without its object it is nowhere
    if ((Call(ctx, base, attachment_get_world_matrix, offset + Load32(scenario + 612), matrix) & 0xFF) == 0)
        return 0;
    uint32_t record = offset + Load32(scenario + 612);
    // Look at the point from the box's corner: then x, y and z have to be between 0 and the box's size
    Call(ctx, base, matrix4x3_inverse_transform_point, matrix, point, local);
    double zero = objects::LoadFloat(kRealZero);
    for (uint32_t axis = 0; axis < 12; axis += 4)
    {
        double value = objects::LoadFloat(local + axis);
        if (!(value > zero) || !(value < double(objects::LoadFloat(record + 48 + axis))))
            return 0;
    }
    return 1;
})
