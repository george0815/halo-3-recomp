// Walks up an object's parents and what the object at the end allows
// (docs/ROADMAP.md 6.3 / 6.4). Nothing stored; H3_REPLACE_INT (replace.h).
// Names are guesses ("name unconfirmed").

#include "game/game_state_layout.h"
#include "guest_call.h"
#include "objects/object_reads.h"
#include "replace.h"

#include <cstdint>
#include <optional>

PPC_EXTERN_FUNC(sub_820AC2E8);  // attachment_get_world_matrix
PPC_EXTERN_FUNC(sub_8209FB10);  // matrix4x3_inverse_transform_point

namespace
{
    namespace objects = h3::native::objects;
    namespace tls = h3::native::game::tls;
    using h3::native::Call;
    using objects::kNone;
    using objects::Load16;
    using objects::Load32;
    using objects::Load8;
    using objects::ObjectData;

    constexpr uint32_t kParent = 16;
    constexpr uint32_t kMaxChain = 4096;

    // Up the parents while the object's flag bit 26 (+4) is set: the first
    // without it, NONE when the last one has it. nullopt: the walk runs away.
    std::optional<uint32_t> FlaggedParentEnd(const PPCContext& ctx, uint32_t object)
    {
        for (uint32_t steps = 0; object != kNone; steps++)
        {
            if (steps > kMaxChain)
                return std::nullopt;
            uint32_t data = ObjectData(ctx, object);
            if (((Load32(data + 4) >> 26) & 1) == 0)
                break;
            object = Load32(data + kParent);
        }
        return object;
    }

    // The last object up the parents (NONE for NONE).
    std::optional<uint32_t> RootObject(const PPCContext& ctx, uint32_t object)
    {
        uint32_t root = kNone;
        for (uint32_t steps = 0; object != kNone; steps++)
        {
            if (steps > kMaxChain)
                return std::nullopt;
            root = object;
            object = Load32(ObjectData(ctx, object) + kParent);
        }
        return root;
    }
}

// object_parent_without_flag_26(r3 object) -> FlaggedParentEnd.
H3_REPLACE_INT(820AE108, object_parent_without_flag_26, { return FlaggedParentEnd(ctx, ctx.r3.u32); })

// object_or_carrying_vehicle(r3 object) -> the same parent when its type
// (header +3) is 1 (vehicle), else the object itself.
H3_REPLACE_INT(820AE098, object_or_carrying_vehicle, {
    std::optional<uint32_t> end = FlaggedParentEnd(ctx, ctx.r3.u32);
    if (!end)
        return std::nullopt;
    return Load8(objects::ObjectHeader(ctx, *end) + 3) == 1 ? *end : ctx.r3.u32;
})

// object_root_is_settled(r3 object) -> bool for the root's type (s8 +154):
// a biped unless its +1100 (with +1104 NONE) is another tick than the game
// time's +12; type 11 unless +442 is 1 with bit 7 of the u16 +364; no other.
H3_REPLACE_INT(820B3180, object_root_is_settled, {
    std::optional<uint32_t> root = RootObject(ctx, ctx.r3.u32);
    if (!root)
        return std::nullopt;
    uint32_t data = ObjectData(ctx, *root);
    uint32_t type = Load8(data + 154);
    if (type == 11)
        return Load8(data + 442) != 1 || ((Load16(data + 364) >> 7) & 1) == 0 ? 1u : 0u;
    if (type != 0)
        return 0;
    return Load32(data + 1104) != kNone || Load32(data + 1100) == Load32(objects::TlsSlot(ctx, tls::kGameTimeGlobals) + 12) ? 1u : 0u;
})

// marker_volume_contains_point(r3 index, r4 point) -> bool: the point in
// the space of the 68-byte record's attachment (the scenario's +612) is
// above 0 and below the record's sizes (+48 to +56) on every axis.
H3_REPLACE_INT(820AC230, marker_volume_contains_point, {
    constexpr uint32_t kScenario = 0x827CFF08;  // lis -32131 - 248
    constexpr uint32_t kRealZero = 0x8202251C;  // lis -32254 + 9500: 0.0
    uint32_t offset = ctx.r3.u32 * 68, point = ctx.r4.u32, scenario = Load32(kScenario);
    h3::native::GuestFrame frame(ctx, base, 112);
    uint32_t local = frame.Address(0), matrix = frame.Address(16);
    if ((Call(ctx, base, sub_820AC2E8, offset + Load32(scenario + 612), matrix) & 0xFF) == 0)
        return 0;
    uint32_t record = offset + Load32(scenario + 612);
    Call(ctx, base, sub_8209FB10, matrix, point, local);
    double zero = objects::LoadFloat(kRealZero);
    for (uint32_t axis = 0; axis < 12; axis += 4)
    {
        double value = objects::LoadFloat(local + axis);
        if (!(value > zero) || !(value < double(objects::LoadFloat(record + 48 + axis))))
            return 0;
    }
    return 1;
})
