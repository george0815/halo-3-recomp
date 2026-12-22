// Times and states of an actor: how long it waits, where the data of its behaviors is, and which notes are out of date.
//
// These versions keep what they want to change in "stores", and it is written at the end.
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
    using h3::native::GuestStores;
    using h3::native::Run;
    using h3::native::cseries::StoreOverlay;
    using objects::Single;

    constexpr uint32_t kRealOne = 0x820221FC;  // 1.0
    constexpr uint32_t kRealZero = 0x8202251C;  // 0.0
    constexpr uint32_t kRealHalf = 0x82022DC0;  // 0.5
    constexpr uint32_t kRealMinusOne = 0x82032938;  // -1.0
    constexpr uint32_t kHalfwordScale = 0x82000B34;  // 1 / 65535

    constexpr uint32_t kBehaviorTable = 0x8272D358;  // the table of the AI's behaviors, 12 bytes for each: +0 where its description is

    constexpr uint32_t kTlsRandomSeed = 700;    // the global seed's address (random_math.cpp)
    constexpr uint32_t kTlsTimedOwners = 160;   // data array, 264-byte elements
    constexpr uint32_t kTlsTimedTargets = 180;  // data array, 204-byte elements
    constexpr uint32_t kDataOffset = 68;        // data array: the elements

    // A longer list of characters can't be right (it may go round in a circle)
    constexpr uint32_t kMaxCharacters = 64;

    uint32_t RealBits(uint32_t address) { return objects::FloatRegisterBits(objects::Load32(address)); }
}

// Gives the direction that one of six flags means: up, down, left, right, forward or back.
//   In:  r3 flags (0x10 to 0x200); r4 where to put it (x, y, z)
//   Out: r3 as it came
// (name unconfirmed)
H3_REPLACE_STORES(8250B200, ai_direction_from_flags, {
    uint32_t flags = ctx.r3.u32, out = ctx.r4.u32;
    uint32_t zero = RealBits(kRealZero), one = RealBits(kRealOne), minus = RealBits(kRealMinusOne);
    // Up
    if (flags & 0x10)
    {
        stores.Store32(out + 0, zero);
        stores.Store32(out + 8, one);
        stores.Store32(out + 4, zero);
    }
    // Down
    else if (flags & 0x20)
    {
        stores.Store32(out + 0, zero);
        stores.Store32(out + 4, zero);
        stores.Store32(out + 8, minus);
    }
    // Left
    else if (flags & 0x40)
    {
        stores.Store32(out + 0, zero);
        stores.Store32(out + 4, one);
        stores.Store32(out + 8, zero);
    }
    // Right
    else if (flags & 0x80)
    {
        stores.Store32(out + 0, zero);
        stores.Store32(out + 8, zero);
        stores.Store32(out + 4, minus);
    }
    // Forward
    else if (flags & 0x100)
    {
        stores.Store32(out + 8, zero);
        stores.Store32(out + 0, one);
        stores.Store32(out + 4, zero);
    }
    // Back
    else if (flags & 0x200)
    {
        stores.Store32(out + 0, minus);
        stores.Store32(out + 8, zero);
        stores.Store32(out + 4, zero);
    }
    return ctx.r3.u32;
})

// Gives at random how long an actor waits, by its character and how alert it is.
//   In:  r3 actor {+92 character, +770 how alert}; r5 1 the other times
//   Out: r3 = how many ticks
// (name unconfirmed)
H3_REPLACE_STORES(82568ED0, actor_random_delay_ticks, {
    if (ppc::FlushModeOn())
        return std::nullopt;
    uint32_t sp = ctx.r1.u32;
    uint32_t actor = objects::Load32(objects::TlsSlot(ctx, tls::kActors) + kDataOffset) + (ctx.r3.u32 & 0xFFFF) * 2700;
    uint32_t time = objects::TlsSlot(ctx, tls::kGameTimeGlobals);
    // 3 seconds, if nothing else is said
    uint32_t r3 = uint32_t(int32_t(objects::LoadS16(time + 4))) * 3;
    stores.Store32(sp - 32, r3);
    uint32_t character = objects::Load32(actor + 92);
    if (character == objects::kNone)
        return r3;
    uint32_t tag = 0;
    // A character can build on another one: go on until one has these numbers
    for (uint32_t walked = 0;; walked++)
    {
        if (walked >= kMaxCharacters)
            return std::nullopt;
        tag = objects::RawTagAddress(character);
        if (int32_t(objects::Load32(tag + 156)) > 0)
            break;
        // Not here: look at the character that this one is built on
        character = objects::Load32(tag + 16);
        if (character == objects::kNone)
            return r3;
    }
    uint32_t block = objects::Load32(tag + 160);
    if (block == 0)
        return r3;
    bool alternate = (ctx.r5.u32 & 0xFF) != 0;
    // Which of the four {least, most} is it?
    uint32_t pair = objects::LoadS16(actor + 770) >= 2 ? (alternate ? 72 : 64) : (alternate ? 56 : 48);
    double low = double(objects::LoadFloat(block + pair));
    double high = double(objects::LoadFloat(block + pair + 4));
    double range = Single(high - low);
    // The game's random step. The upper half is the number, 0 to 65535
    uint32_t seedAddress = objects::TlsSlot(ctx, kTlsRandomSeed);
    if (run == Run::Check && seedAddress >= 0x10000)
        stores.Watch(seedAddress, 4);
    uint32_t seed = objects::Load32(seedAddress) * 0x19660Du + 0x3C6EF35Fu;
    stores.Store32(seedAddress, seed);
    uint64_t random = seed >> 16;
    int32_t ticksPerSecond = objects::LoadS16(time + 4);
    // The original leaves its numbers on the stack; so do we
    stores.Store64(sp - 24, random);
    stores.Store64(sp - 16, uint64_t(int64_t(ticksPerSecond)));
    // Make it 0 to 1, and with that a time between the least and the most
    double f10 = Single(double(int64_t(random)));
    double f11 = Single(double(int64_t(ticksPerSecond)));
    double f13 = Single(f10 * double(objects::LoadFloat(kHalfwordScale)));
    f13 = Single(f13 * range + low);
    // Seconds times ticks per second, plus a half to round to the nearest
    double f0 = Single(f13 * f11 + double(objects::LoadFloat(kRealHalf)));
    uint32_t ticks = uint32_t(objects::TruncateToInt32(f0));
    stores.Store32(sp - 32, ticks);
    return ticks;
})

// Gives where the data of one of an actor's behaviors is. Behaviors are in each other (fight - take cover - throw a
// grenade), up to 8 deep, and their data follow each other: so a deeper one begins where the one above it ends.
//   In:  r3 actor {+116 data, +628 where each begins}; r4 how deep
//   Out: r3 = address, or 0
// (name unconfirmed)
H3_REPLACE_STORES(8252AB28, actor_behavior_state_at_depth, {
    uint32_t actor = ctx.r3.u32;
    int32_t depth = int16_t(uint16_t(ctx.r4.u32));
    StoreOverlay memory(stores);
    auto slot = [&](int32_t d) { return actor + uint32_t(d + 314) * 2; };
    if (depth == 0)
    {
        // The first one is at the beginning
        memory.Store16(actor + 628, 0);
    }
    else if (depth < 8)
    {
        // Which behavior is the one above, and how much data does it have?
        int32_t parent = int16_t(uint16_t(depth - 1));
        bool inRange = parent >= 0 && parent < 8;
        int32_t behavior = -1;
        // Is there one above at all? Without one it begins at 0
        if (inRange)
            behavior = int16_t(memory.Load16(actor + uint32_t(int32_t(int16_t(memory.Load16(slot(parent))))) + 116));
        // The table says how much data each behavior has; the new one begins right behind it
        int32_t size = int16_t(memory.Load16(kBehaviorTable + 4 + uint32_t(behavior) * 12));
        uint32_t base = inRange ? memory.Load16(slot(parent)) : 0;
        memory.Store16(slot(depth), uint16_t(base + uint32_t(size)));
    }
    if (depth < 0 || depth >= 8)
        return 0u;
    return actor + uint32_t(int32_t(int16_t(memory.Load16(slot(depth))))) + 116;
})

// Clears the notes of a group of actors that are out of date.
//   In:  r3 group (clump, 264 bytes) {+104 ten notes: +0 which behavior, +8 its shared order, +12 until when}
//   Out: r3 as it came
// (name unconfirmed)
H3_REPLACE_STORES(820AC818, timed_entries_expire, {
    uint32_t owner = objects::Load32(objects::TlsSlot(ctx, kTlsTimedOwners) + kDataOffset) + (ctx.r3.u32 & 0xFFFF) * 264;
    StoreOverlay memory(stores);
    for (int32_t i = 0; i < 10; i++)
    {
        uint32_t entry = owner + 104 + uint32_t(i) * 16;
        // Not in use
        if (memory.Load16(entry + 0) == 0xFFFF || memory.Load32(entry + 8) == objects::kNone)
            continue;
        int32_t expiry = int32_t(memory.Load32(entry + 12));
        // It has no end
        if (expiry == -1)
            continue;
        if (!(expiry < int32_t(memory.Load32(objects::TlsSlot(ctx, tls::kGameTimeGlobals) + 12))))
            continue;
        // Over: the shared order forgets it as well
        uint32_t target = memory.Load32(objects::TlsSlot(ctx, kTlsTimedTargets) + kDataOffset)
            + (memory.Load32(entry + 8) & 0xFFFF) * 204;
        // And this place is empty again
        memory.Store32(target + 136, objects::kNone);
        memory.Store16(entry + 0, 0xFFFF);
        memory.Store32(entry + 12, 0);
        memory.Store32(entry + 8, objects::kNone);
        memory.Store16(entry + 2, 0xFFFF);
        memory.Store32(entry + 4, 0);
    }
    return ctx.r3.u32;
})
