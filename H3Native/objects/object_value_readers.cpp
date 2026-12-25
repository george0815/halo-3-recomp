// Values about objects: whether they are hidden, how ready a weapon is, whether an animation exists, and two about
// angles.
//
// Structures used:
//   - object header (16 bytes, TLS 16): +2 flags, +12 address of the object's data
//   - object data: +4 flags, +16 parent, +336 where its animations begin (s16)
// H3Native/README.md explains how to read these functions; names are guesses.

#include "cseries/ppc_float.h"
#include "game/game_state_layout.h"
#include "guest_call.h"
#include "objects/object_reads.h"
#include "replace.h"
#include "types/string_names.h"
#include "types/mixing_boards.h"

#include <cstdint>
#include <optional>

namespace mixing_boards = h3::native::mixing_boards;

namespace names = h3::native::names;  // the game's own names for parts, animations and values

PPC_EXTERN_FUNC(sub_8209B148);  // acos: arc cosine
PPC_EXTERN_FUNC(sub_820A00B0);  // vector3d_angle_between
PPC_EXTERN_FUNC(sub_820C0CC8);  // mixing_board_get_weight
PPC_EXTERN_FUNC(sub_820E84A8);  // object_animation_find

namespace
{
    namespace objects = h3::native::objects;
    namespace ppc = h3::native::cseries::ppc;
    namespace tls = h3::native::game::tls;
    using h3::native::Call;
    using h3::native::GuestFrame;
    using objects::Load16;
    using objects::Load32;
    using objects::Load8;
    using objects::Single;

    constexpr uint32_t kNone = 0xFFFFFFFF;

    // Reads a float from the game's memory
    double Real(uint32_t address) { return double(objects::LoadFloat(address)); }
    // Reads a 16-bit number that can be below 0
    int32_t Short(uint32_t address) { return int16_t(Load16(address)); }
    // Reads an 8-bit number that can be below 0
    int32_t Byte(uint32_t address) { return int8_t(Load8(address)); }
    // An object's entry in the table of all objects: 16 bytes, with its type at +3 and the address of its data at +12
    uint32_t Header(const PPCContext& ctx, uint32_t object)
    {
        return Load32(objects::TlsSlot(ctx, tls::kObjects) + 68) + ((object << 4) & 0x000FFFF0);
    }
    // An object's data: where it is, how fast it moves, what it belongs to, and so on
    uint32_t Data(const PPCContext& ctx, uint32_t object) { return Load32(Header(ctx, object) + 12); }
}

// Whether a unit has its weapon up, and doesn't begin to lower it.
//   In:  r3 unit
//   Out: r3 = 1 when the weight "weapon_down" of its mixing board is 0, else 0
// (name unconfirmed)
H3_REPLACE_INT(820C0C60, unit_weapon_is_up, {
    uint32_t data = Data(ctx, ctx.r3.u32);
    // The answer is written to the stack
    GuestFrame buffer(ctx, base, 16);
    Call(ctx, base, sub_820C0CC8, buffer.Address(0), data + uint32_t(Short(data + 336)), mixing_boards::kWeaponDown, 1u);
    return Load16(buffer.Address(0)) == 0 ? 1u : 0u;
})

// Whether a cluster (a small area of the level) is marked in the game's set of clusters.
//   In:  r3 address of the cluster: {BSP, cluster}, one byte each
//   Out: r3 = 1 or 0
// (name unconfirmed)
H3_REPLACE_INT(820C1510, cluster_is_visible, {
    int32_t bsp = Byte(ctx.r3.u32);
    uint32_t cluster = Load8(ctx.r3.u32 + 1);
    if (bsp == -1)
        return 0;
    // 32 bytes (8 words) for each BSP. >> 5 picks the word (32 bits in each), & 31 the bit. The set begins at word
    // 16142
    uint32_t word = uint32_t(bsp * 8) + (cluster >> 5) + 16142;
    return Load32(objects::TlsSlot(ctx, 128) + word * 4) >> (cluster & 31) & 1u;
})

// Whether an animation channel is running with the first graph (number 0).
//   In:  r3 channel {+0 graph, +8 animation, +26 whether it is running}
//   Out: r3 = 1 or 0
// (name unconfirmed)
H3_REPLACE_INT(820C1638, animation_channel_is_first, {
    uint32_t channel = ctx.r3.u32;
    return Load32(channel) == 0 && Load32(channel + 8) != kNone && Load8(channel + 26) != 0 ? 1u : 0u;
})

// Whether an object, or anything it is attached to, is hidden.
//   In:  r3 object
//   Out: r3 = 1 or 0
// (name unconfirmed)
H3_REPLACE_INT(820C7F60, object_or_parent_is_hidden, {
    uint32_t object = ctx.r3.u32;
    // Can't be right: let the original function handle it
    if (object == kNone)
        return std::nullopt;
    for (uint32_t steps = 0; object != kNone; steps++)
    {
        uint32_t data = Data(ctx, object);
        // Too many parents: they must be going round in a circle
        if (steps > 256)
            return std::nullopt;
        // There are two ways to be hidden: a flag in the header and one in the data
        if ((Load8(Header(ctx, object) + 2) & 0x10) != 0 || (Load32(data + 4) & 1) != 0)
            return 1;
        object = Load32(data + 16);
    }
    return 0;
})

// The arc cosine (from a cosine back to its angle) that doesn't mind numbers a little outside -1 to 1.
//   In:  f1 cosine
//   Out: f1 = the angle in radians
// (name unconfirmed)
H3_REPLACE_FLOAT(820D1468, arc_cosine_clamped, {
    double value = ctx.f1.f64;
    // Rounding can give a cosine like 1.0000001, which has no angle
    ctx.f1.f64 = !(value > -1.0) ? -1.0 : value < 1.0 ? value : 1.0;
    Call(ctx, base, sub_8209B148, ctx.r3.u32);
    return float(ctx.f1.f64);
})

// The angle from one direction to another, with a sign for which way it turns.
//   In:  r3 from; r4 to; r5 up
//   Out: f1 = the angle; negative when it turns the other way, as seen from "up"
// (name unconfirmed)
H3_REPLACE_FLOAT(820D8608, vector3d_signed_angle, {
    ppc::FlushModeOff flushModeOff(ctx);
    uint32_t a = ctx.r3.u32, b = ctx.r4.u32, up = ctx.r5.u32;
    Call(ctx, base, sub_820A00B0, a, b);
    // The angle without a sign
    double angle = ctx.f1.f64;
    // The cross product of the two stands at a right angle to both
    double x = Single(Real(b + 8) * Real(a + 4) - Single(Real(b + 4) * Real(a + 8)));
    double y = Single(Real(b) * Real(a + 8) - Single(Real(a) * Real(b + 8)));
    double z = Single(Real(a) * Real(b + 4) - Single(Real(b) * Real(a + 4)));
    // If it points the same way as "up" (their dot product isn't negative), the turn is positive
    double side = Single(Real(up) * x + Single(Real(up + 8) * z + Single(Real(up + 4) * y)));
    return float(side < 0.0 ? -angle : angle);
})

// How far a unit is with getting a weapon ready after changing to it.
//   In:  r3 unit; r4 weapon
//   Out: f1 = 0 (just begun) to 1 (ready)
// (name unconfirmed)
H3_REPLACE_STORES_FLOAT(820D83C0, unit_weapon_ready_part, {
    ppc::FlushModeOff flushModeOff(ctx);
    uint32_t unit = ctx.r3.u32, weapon = ctx.r4.u32;
    if (unit == kNone || weapon == kNone)
        return 1.0f;
    uint32_t data = Data(ctx, unit);
    // Which of the four weapons is in its hand? (-1 for none; they are at +608, which is 152 words)
    int32_t slot = Byte(data + 602);
    uint32_t current = slot == -1 ? kNone : Load32(data + uint32_t(slot + 152) * 4);
    // There is one timer for the weapon in the hand and one for the other
    uint32_t ticks = Load8(data + (current == weapon ? 581 : 580));
    if (ticks == 0)
        return 0.0f;
    // The original leaves this on the stack too
    stores.Store64(ctx.r1.u32 - 16, ticks);
    // Ticks to seconds, times how fast it goes, and not below 0 or above 1
    double part = Single(Real(objects::TlsSlot(ctx, tls::kGameTimeGlobals) + 8) * double(ticks));
    part = Single(part * Real(0x82000A0C));  // 3.333333
    return float(!(part > 0.0) ? 0.0 : part < 1.0 ? part : 1.0);
})

// Whether a unit has an animation to climb into a vehicle's seat.
//   In:  r3 unit; r4 vehicle; r5 seat
//   Out: r3 = 1 or 0
// (name unconfirmed)
H3_REPLACE_INT(820D9308, seat_has_boarding_animation, {
    constexpr uint32_t kNames = 0x8273D504;  // the names "enter" and "enter_a" to "enter_d"
    // The vehicle's definition has 228 bytes for each seat; +4 is the name of the way one sits there
    uint32_t seats = Load32(objects::RawTagAddress(Load32(Data(ctx, ctx.r4.u32))) + 676);
    uint32_t mode = Load32(seats + uint32_t(int32_t(int16_t(uint16_t(ctx.r5.u32))) * 228) + 4);
    uint32_t data = Data(ctx, ctx.r3.u32), animations = data + uint32_t(Short(data + 336));
    GuestFrame buffer(ctx, base, 144);
    uint32_t handle = buffer.Address(16);
    // There are five animations for getting in; one is enough
    for (uint32_t i = 0; i < 5; i++)
    {
        // Set up the answer's place and the rest of the arguments; there are more than registers. 226 is "any" in
        // names
        h3::GuestRef<uint32_t>(handle) = kNone;
        h3::GuestRef<uint32_t>(buffer.Address(4)) = handle;  // the stack argument
        Call(ctx, base, sub_820E84A8, animations, mode, names::kCurrent, names::kCurrent, Load32(kNames + i * 4), 0u, buffer.Address(48),
            buffer.Address(32));
        // A negative index means none
        if (Short(handle + 2) >= 0)
            return 1;
    }
    return 0;
})

// How strongly a vehicle boosts at the moment (the Ghost, the Banshee and the Chopper can go much faster for a while).
//   In:  r3 vehicle {+992 how much it has boosted, +996 how much of that is behind it since the driver let go, 0 until then}
//   Out: f1 = 0 (not at all) to 1 (as much as it can)
// (name unconfirmed)
H3_REPLACE_FLOAT(820DA2E8, unit_get_boost, {
    ppc::FlushModeOff flushModeOff(ctx);
    uint32_t data = Data(ctx, ctx.r3.u32), definition = objects::RawTagAddress(Load32(data));
    double boost = Real(data + 992), released = Real(data + 996);
    // It doesn't boost
    if (!(boost > 0.0))
        return 0.0f;
    // The driver still does it: it rises to the most (+724 in the definition: "boost rise power")
    if (released == 0.0)
        return boost < Real(definition + 724) ? float(Single(boost / Real(definition + 724))) : 1.0f;
    // The driver let go: it falls back to nothing (+732: "boost fall power")
    return boost > released ? float(Single(Single(boost - released) / Real(definition + 732))) : 0.0f;
})
