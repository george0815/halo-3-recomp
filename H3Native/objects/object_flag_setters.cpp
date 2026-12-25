// Small functions that change one or two fields of an object.
//
// An object's data begins with fields that every object has. The parts that only some have (such as a biped's
// movement) come later; a 16-bit number in the first part says where each begins. Block() below adds that number.
// H3Native/README.md explains how to read these functions; names are guesses.

#include "cseries/ppc_float.h"
#include "cseries/store_overlay.h"
#include "game/game_state_layout.h"
#include "objects/object_reads.h"
#include "replace.h"

#include <cstdint>
#include <optional>

namespace
{
    namespace objects = h3::native::objects;
    namespace ppc = h3::native::cseries::ppc;
    namespace tls = h3::native::game::tls;
    using h3::native::cseries::StoreOverlay;
    using objects::Load16;
    using objects::Load32;
    using objects::Load8;
    using objects::LoadFloat;
    using objects::LoadS16;
    using objects::Single;

    constexpr uint32_t kNone = 0xFFFFFFFF;
    constexpr uint32_t kDataOffset = 68;      // data array: the elements
    constexpr uint32_t kTypeBlock = 358;      // object: s16 offset of its type's block
    constexpr uint32_t kAnimationBlock = 336; // object: s16 offset of another block

    constexpr uint32_t kTickScale = 0x82809568;  // ticks per second, as a real number
    constexpr uint32_t kRealHalf = 0x82022DC0;  // 0.5
    constexpr uint32_t kRecords300 = 0x8279D458;  // the three mixing boards, 300 bytes each; see types/mixing_boards.h

    // The object's data as the originals read it: header by index, no checks.
    uint32_t ObjectData(const PPCContext& ctx, uint32_t object)
    {
        // Each object has a header of 16 bytes: << 4 multiplies the index by 16. At +12 it has the address of the
        // data
        uint32_t headers = Load32(objects::TlsSlot(ctx, tls::kObjects) + kDataOffset);
        return Load32(headers + ((object << 4) & 0x000FFFF0) + 12);
    }

    // An s16 offset in the object's data, added to the data.
    uint32_t Block(uint32_t data, uint32_t field) { return data + uint32_t(int32_t(LoadS16(data + field))); }
}

// An object is about to be deleted. A projectile forgets it, if that is what it flies to.
//   In:  r3 projectile {+380 target, +384 the bone it aims at, +388 second target}; r4 the object
//   Out: r3 as it came
// (named after its place in the game's table of what objects consist of; see types/object_parts.md)
H3_REPLACE_STORES(82340DF0, projectile_forget_object, {
    uint32_t data = ObjectData(ctx, ctx.r3.u32), handle = ctx.r4.u32;
    // Only if it is this one
    if (Load32(data + 380) == handle)
    {
        stores.Store32(data + 380, kNone);
        stores.Store16(data + 384, 0xFFFF);
    }
    if (Load32(data + 388) == handle)
        stores.Store32(data + 388, kNone);
    return ctx.r3.u32;
})

// Starts a weapon's timer of a fixed length, but only when the byte at +20 of the game globals is 4.
//   In:  r3 weapon
//   Out: r3 as it came; the weapon's +383 = the ticks, 255 at most
// (name unconfirmed: what the timer is for isn't known)
H3_REPLACE_STORES(8234AC10, weapon_tick_byte_set, {
    if (Load8(objects::TlsSlot(ctx, tls::kGameGlobals) + 20) != 4)
        return ctx.r3.u32;
    // This version only knows the maths with very small numbers kept: let the original function handle the other
    // case
    if (ppc::FlushModeOn())
        return std::nullopt;
    int64_t rate = LoadS16(objects::TlsSlot(ctx, tls::kGameTimeGlobals) + 4);
    uint32_t data = ObjectData(ctx, ctx.r3.u32);
    // The original goes from a whole number to a float by way of the stack
    stores.Store64(ctx.r1.u32 - 16, uint64_t(rate));
    // Seconds times ticks per second, plus a half to round to the nearest
    double value = Single(Single(double(rate)) * double(LoadFloat(kTickScale)) + double(LoadFloat(kRealHalf)));
    int32_t ticks = objects::TruncateToInt32(value);
    stores.Store32(ctx.r1.u32 - 16, uint32_t(ticks));
    stores.Store8(data + 383, uint8_t(ticks < 255 ? ticks : 255));
    return ctx.r3.u32;
})

// Whether a device is in a set of areas: one that is always active (flag 0x80 at +352) is in every set.
//   In:  r3 object, or NONE; r5 address of a byte
//   Out: r3 = 1 and the byte = 1 when it is; else r3 = 0 and the byte stays as it is
// (named after its place in the game's table of what objects consist of; see types/object_parts.md)
H3_REPLACE_STORES(82358B60, device_is_in_clusters, {
    if (ctx.r3.u32 == kNone || (Load32(ObjectData(ctx, ctx.r3.u32) + 352) & 0x80) == 0)
        return 0;
    stores.Store8(ctx.r5.u32, 1);
    return 1;
})

// A character isn't in the air any more.
//   In:  r3 object
//   Out: r3 as it came; the byte at +1714 is 0. What it means isn't known
// (name unconfirmed)
H3_REPLACE_STORES(82385780, motor_airborne_leave, {
    stores.Store8(ObjectData(ctx, ctx.r3.u32) + 1714, 0);
    return ctx.r3.u32;
})

// A character gets into a seat: sets two counters of its motor to 0.
//   In:  r3 object
//   Out: r3 = 1
// (name unconfirmed)
H3_REPLACE_STORES(8238A2C8, motor_seated_enter, {
    uint32_t block = Block(ObjectData(ctx, ctx.r3.u32), kTypeBlock);
    stores.Store16(block + 8, 0);
    stores.Store16(block + 4, 0);
    return 1;
})

// A drone sits down on a wall: sets the motor's part of its data back to the start, two counters and three flags.
//   In:  r3 object
//   Out: r3 = 1
// (name unconfirmed)
H3_REPLACE_STORES(8238B498, motor_perch_enter, {
    uint32_t block = Block(ObjectData(ctx, ctx.r3.u32), kTypeBlock);
    stores.Store16(block + 8, 0);
    stores.Store16(block + 4, 0);
    // The first of the flags starts as on
    stores.Store8(block + 10, 1);
    stores.Store8(block + 11, 0);
    stores.Store8(block + 12, 0);
    return 1;
})

// Something else takes over from an animation that a unit was told to play (a scene of the story, for example): that animation is
// done.
//   In:  r3 object
//   Out: r3 = 1; if it is still in that state (11), the byte at +8 of the motor's part is 1
// (the game's own name for it, except for the last word; see types/motor_names.h)
H3_REPLACE_STORES(823911F8, motor_task_custom_animation_interrupted, {
    uint32_t block = Block(ObjectData(ctx, ctx.r3.u32), kTypeBlock);
    if (Load32(block) == 11)
        stores.Store8(block + 8, 1);
    return 1;
})

// Sets whether a unit moves only its mouth while it speaks, or its whole face. Only units whose kind of animation has
// such a part have the flag.
//   In:  r3 object, or NONE; r4 1 or 0
//   Out: r3 as it came
// (name from the script function unit_limit_lipsync_to_mouth_only, which calls it)
H3_REPLACE_STORES(8235AF70, unit_limit_lipsync_to_mouth_only, {
    if (ctx.r3.u32 == kNone)
        return ctx.r3.u32;
    uint32_t block = Block(ObjectData(ctx, ctx.r3.u32), kAnimationBlock);
    // There are three kinds; a table (300 bytes each) says where each has what
    uint32_t kind = Load32(block + 116);
    if (kind > 2)
        return ctx.r3.u32;
    uint32_t record = kRecords300 + kind * 300;
    // This kind doesn't have the part
    if (int32_t(Load32(record + 56)) <= 0)
        return ctx.r3.u32;
    uint32_t target = Load32(record + 52) + block + 176;
    if (target == 0)
        return ctx.r3.u32;
    // `| 8` turns the flag on, `& 0xF7` turns it off
    uint8_t flags = Load8(target + 91);
    stores.Store8(target + 91, (ctx.r4.u32 & 0xFF) != 0 ? uint8_t(flags | 8) : uint8_t(flags & 0xF7));
    return ctx.r3.u32;
})
