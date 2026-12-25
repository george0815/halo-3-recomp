// Several functions around objects that work with tables: values of an animation, what is in the way, a vertex buffer for
// each part of a level, and the state of what a human wears or carries.
//
// These versions keep what they want to change in "stores", and it is written at the end.
// H3Native/README.md explains how to read these functions; names are guesses.

#include "cseries/ppc_float.h"
#include "cseries/store_overlay.h"
#include "game/game_state_layout.h"
#include "objects/object_reads.h"
#include "replace.h"

#include <bit>
#include <cmath>
#include <cstdint>
#include <initializer_list>
#include <optional>

namespace
{
    namespace objects = h3::native::objects;
    namespace ppc = h3::native::cseries::ppc;
    namespace tls = h3::native::game::tls;
    using h3::native::GuestStores;
    using h3::native::cseries::StoreOverlay;
    using objects::Single;
    using objects::SingleBits;

    constexpr uint32_t kDataOffset = 68;  // data array: the elements
    constexpr uint32_t kObjectHeaderBytes = 16;
    constexpr uint32_t kTls380Bytes = 2380;  // TLS 380's elements (8236B100)
    constexpr uint32_t kTimedFlagEntries = 64;  // 8236B100: 36-byte entries from +18

    constexpr uint32_t kRealZero = 0x8202251C;  // 0.0
    constexpr uint32_t kRealMax = 0x82021694;  // the largest number there is
    constexpr uint32_t kZeroVector = 0x8203AA90;  // (0, 0, 0)
    constexpr uint32_t kRealFour = 0x8202A1A4;  // 4.0
    constexpr uint32_t kRealQuarter = 0x82033BC0;  // 0.25
    constexpr uint32_t kTagTable = 0x827CFF0C;  // the tag table: 8 bytes for each definition, +4 where it is
    constexpr uint32_t kKindTable = 0x8279D458;  // the three mixing boards, 300 bytes each; see types/mixing_boards.h
    constexpr uint32_t kKindEntryBytes = 300;
    constexpr uint32_t kResetValue = 0x8279D7DC;  // the goals of weights; +2 is for "nothing"
    constexpr uint32_t kSlotIndexes = 0x8273DDF4;  // how big an entry of each kind on a mixing board is

    double Real(const StoreOverlay& memory, uint32_t address) { return double(memory.LoadFloat(address)); }
    uint32_t Tls(const StoreOverlay& memory, const PPCContext& ctx, uint32_t slot) { return memory.Load32(memory.Load32(ctx.r13.u32) + slot); }
    // An object's data from its handle
    uint32_t Object(const StoreOverlay& memory, const PPCContext& ctx, uint32_t handle)
    {
        return memory.Load32(memory.Load32(Tls(memory, ctx, tls::kObjects) + kDataOffset) + (handle & 0xFFFF) * kObjectHeaderBytes + 12);
    }
    uint32_t Definition(const StoreOverlay& memory, uint32_t table, uint32_t index)
    {
        return memory.Load32(table + (index & 0xFFFF) * 8 + 4);
    }

    // What the original function leaves on the stack: its registers from "first" on, and the return address
    void SaveGprLr(GuestStores& stores, const PPCContext& ctx, int first)
    {
        const PPCRegister* registers[] = { &ctx.r14, &ctx.r15, &ctx.r16, &ctx.r17, &ctx.r18, &ctx.r19, &ctx.r20, &ctx.r21,
            &ctx.r22, &ctx.r23, &ctx.r24, &ctx.r25, &ctx.r26, &ctx.r27, &ctx.r28, &ctx.r29, &ctx.r30, &ctx.r31 };
        for (int n = first; n <= 31; n++)
            stores.Store64(ctx.r1.u32 - 8 * uint32_t(33 - n), registers[n - 14]->u64);
        stores.Store32(ctx.r1.u32 - 8, uint32_t(ctx.lr));
    }

    // One of the three kinds of animation states; a kind that doesn't exist gives 0, as in the original
    uint32_t KindEntry(const StoreOverlay& memory, uint32_t owner)
    {
        // There are three kinds with 300 bytes each
        uint32_t kind = memory.Load32(owner + 116);
        return kind > 2 ? 0 : kKindTable + kind * kKindEntryBytes;
    }

    // Stores 16 bits as two bytes. The places can overlap when the numbers aren't right, and the check compares
    // stores by address and size
    void StoreHalfBytes(StoreOverlay& memory, uint32_t address, uint16_t value)
    {
        memory.Store8(address + 0, uint8_t(value >> 8));
        memory.Store8(address + 1, uint8_t(value));
    }

    // Sets a weight to nothing. The order is the original's, because the places can overlap
    void SlotReset(StoreOverlay& memory, uint32_t slot)
    {
        // Remember what it was, begin at 0, and take the usual value
        StoreHalfBytes(memory, slot + 2, memory.Load16(slot + 0));
        StoreHalfBytes(memory, slot + 4, 0);
        StoreHalfBytes(memory, slot + 6, 0);
        memory.Store8(slot + 9, 0);
        memory.Store8(slot + 9, 1);
        StoreHalfBytes(memory, slot + 0, memory.Load16(kResetValue + 2));
    }
}

// Gives how far an animation moves a character in one picture: ahead, to the side, up, and how much it turns.
//   In:  r3 animation's data {+0 address, +4 header, +9 how many of these it has}; r4 picture; r5 where to put the
//        way; r6 where to put the turning
//   Out: r3 is what the original leaves there
// (name unconfirmed)
H3_REPLACE_STORES(820E22A8, keyframe_value_get, {
    uint32_t track = ctx.r3.u32, value = ctx.r5.u32, extra = ctx.r6.u32;
    uint32_t index = uint32_t(int32_t(int16_t(ctx.r4.u32)));
    stores.Store64(ctx.r1.u32 - 8, ctx.r31.u64);
    StoreOverlay memory(stores);
    // Unless it is there: 0
    memory.Store32(extra, objects::FloatRegisterBits(memory.Load32(kRealZero)));
    for (uint32_t o = 0; o < 12; o += 4)
        memory.Store32(value + o, memory.Load32(kZeroVector + o));
    // 1: ahead and to the side; 2: turning too; 3: up as well
    uint8_t kind = memory.Load8(track + 9);
    if (kind < 1 || kind > 3)
        return track;
    uint32_t header = memory.Load32(track + 4);
    uint32_t stride = kind == 3 ? 16 : kind == 2 ? 12 : 8;
    // The parts of the data come one after the other, and the header says how long each one is. Which key it is, and
    // then past all the parts that come before
    uint32_t key = index * stride + uint32_t(int32_t(int16_t(memory.Load16(header + 6))));
    key += uint32_t(int32_t(int8_t(memory.Load8(header + 1))));
    key += memory.Load32(header + 12);
    key += uint32_t(int32_t(int8_t(memory.Load8(header + 0))));
    key += memory.Load32(track + 0);
    uint32_t result = kind == 3 ? memory.Load8(header + 0) : kind == 2 ? memory.Load8(header + 1) : track;
    // Kind 3 has three numbers for the way (up as well), the others two
    uint32_t toValue = kind == 3 ? 3 : 2;
    for (uint32_t i = 0; i < toValue; i++)
        memory.Store32(value + 4 * i, objects::FloatRegisterBits(memory.Load32(key + 4 * i)));
    // Kinds 2 and 3 have one more behind them: how much it turns
    if (kind != 1)
        memory.Store32(extra, objects::FloatRegisterBits(memory.Load32(key + 4 * toValue)));
    return result;
})

// Finds what is in the way of an actor who goes in one direction. Seen from above, all obstacles are circles.
//   In:  r3 obstacles {+2 how many, from +12: 20 bytes each}; r4 one that doesn't count, or -1; r5 point; r6
//        direction; r9
//        1 skips certain ones; r10 where to put it {how far, which}; f1 how wide the actor is; f2 how far to look
//   Out: r3 = 1 or 0
// (name unconfirmed)
H3_REPLACE_STORES(820C99D8, circle_nearest_hit, {
    if (ppc::FlushModeOn())
        return std::nullopt;
    // Take the inputs apart
    uint32_t circles = ctx.r3.u32, point = ctx.r5.u32, direction = ctx.r6.u32, out = ctx.r10.u32, sp = ctx.r1.u32;
    int32_t skip = int32_t(int16_t(ctx.r4.u32));
    bool flag = uint8_t(ctx.r9.u32) != 0;
    double extra = ctx.f1.f64;
    // What the original leaves on the stack
    stores.Store64(sp - 16, ctx.r30.u64);
    stores.Store64(sp - 8, ctx.r31.u64);
    StoreOverlay memory(stores);
    int32_t count = int32_t(int16_t(memory.Load16(circles + 2)));
    // Nothing found yet: as far as we look, and NONE for which
    memory.Store32(out + 0, SingleBits(ctx.f2.f64));
    memory.Store16(out + 4, 0xFFFF);
    memory.Store16(out + 6, 0xFFFF);
    double picked = Real(memory, kRealMax);
    double zero = Real(memory, kRealZero);
    // Go through the obstacles
    for (int32_t i = 0; i < count; i++)
    {
        // Leave out the one that doesn't count, and those with flag 1 if the caller wants that
        if (i == skip)
            continue;
        uint32_t entry = circles + 20 * uint32_t(i) + 12;
        if (flag && (memory.Load16(entry + 0) & 1) != 0)
            continue;
        // From the actor to the middle of the circle
        double dx = Single(Real(memory, entry + 8) - Real(memory, point + 0));
        double dy = Single(Real(memory, entry + 12) - Real(memory, point + 4));
        // Instead of a wide actor and a circle: a point and a wider circle
        double radius = Single(Real(memory, entry + 16) + extra);
        double dot = Single(Real(memory, direction + 0) * dx);
        dot = Single(Real(memory, direction + 4) * dy + dot);
        // It is behind the actor
        if (!(dot > zero))
            continue;
        // Where does the line meet the circle? That is a quadratic equation
        double squared = Single(dx * dx + Single(dy * dy));
        double c = Single(-(radius * radius - squared));
        double t = zero;
        if (c > zero)
        {
            double disc = Single(dot * dot - c);
            // It goes past
            if (disc < zero)
                continue;
            t = Single(dot - Single(std::sqrt(disc)));
        }
        // Nearer than what was found so far? When it is the same: the one whose middle is nearer
        double best = Real(memory, out + 0);
        if (best > t || (best == t && squared < picked))
        {
            uint16_t id = memory.Load16(entry + 2);
            memory.Store32(out + 0, SingleBits(t));
            picked = squared;
            memory.Store16(out + 4, uint16_t(i));
            memory.Store16(out + 6, id);
        }
    }
    return int32_t(int16_t(memory.Load16(out + 4))) + 1 != 0 ? 1u : 0u;
})

// Collects for each part of a level that is loaded where its data for drawing is.
//   In:  r3 tag; r4 where to put it (two times 16 addresses); r5 which element; r6 {which part, row}; r7 1 the
//        second set
//   Out: r3 is what the original leaves there
// (name unconfirmed)
H3_REPLACE_STORES(820B0858, definition_bit_pairs_fill, {
    uint32_t out = ctx.r4.u32, element = ctx.r5.u32, packed = ctx.r6.u32;
    bool flag = uint8_t(ctx.r7.u32) != 0;
    // What the original function leaves on the stack
    SaveGprLr(stores, ctx, 28);
    stores.Store16(ctx.r1.u32 + 46, uint16_t(packed));
    StoreOverlay memory(stores);
    uint32_t table = memory.Load32(kTagTable);
    uint32_t definition = Definition(memory, table, ctx.r3.u32);
    uint32_t blocks = memory.Load32(definition + 64);
    // All bits up to this one
    uint32_t shift = uint32_t(int32_t(int8_t(uint8_t(packed >> 8))) + 1);
    uint32_t mask = ((shift & 0x20) ? 0u : (1u << (shift & 0x3F))) - 1;
    uint32_t record = memory.Load32(definition + 88) + element * 36;
    uint32_t block = memory.Load32(record + 4) * 44 + blocks;
    // The element only has data for those parts it is in, one bit each. So count the bits before it to find its
    // place
    uint32_t bits = mask & memory.Load32(record + 12);
    uint32_t base = uint32_t(std::popcount(bits)) * 84 + memory.Load32(block + 24) - 84;
    if (flag)
        base += 12;
    uint32_t row = memory.Load32(base + 4) + (packed & 0xFF) * 12;
    uint32_t column = 0;  // advances on set bits only
    // A level has 16 parts at most
    for (uint32_t i = 0; i < 16; i++)
    {
        // This part of the level isn't in use: 0 for both
        if ((memory.Load32(record + 12) & (1u << i)) == 0)
        {
            memory.Store32(out + 4 * i, 0);
            memory.Store32(out + 4 * i + 64, 0);
            continue;
        }
        // The definition of this part, and the two numbers about it
        uint32_t tag = memory.Load32(memory.Load32(definition + 24) + 108 * i + 12);
        uint32_t first = memory.Load32(memory.Load32(row + 4) + 12 * column++ + 4);
        uint32_t second = memory.Load32(Definition(memory, table, tag) + 180);
        memory.Store32(out + 4 * i, first);
        memory.Store32(out + 4 * i + 64, second);
    }
    return row;
})

namespace
{
    // Sets all four places back. (The code of vehicle_mixing_board_reset)
    uint32_t SlotsReset(StoreOverlay& memory, const PPCContext& ctx, uint32_t handle)
    {
        uint32_t object = Object(memory, ctx, handle);
        // Where the object keeps its animations
        uint32_t block = uint32_t(int32_t(int16_t(memory.Load16(object + 336)))) + object;
        if (block == 0)
            return handle;
        // Where the places are is in tables; the original looks it up anew each time, because writing could change
        // it
        uint32_t g = memory.Load32(kSlotIndexes);
        SlotReset(memory, g * 3 + memory.Load32(KindEntry(memory, block) + 20) + block + 176);
        SlotReset(memory, memory.Load32(KindEntry(memory, block) + 20) + block + 176);
        uint32_t offset = memory.Load32(KindEntry(memory, block) + 20);
        SlotReset(memory, offset + memory.Load32(kSlotIndexes) + block + 176);
        uint32_t entry = KindEntry(memory, block);
        g = memory.Load32(kSlotIndexes);
        SlotReset(memory, (g + 88) * 2 + memory.Load32(entry + 20) + block);
        return kKindTable;
    }
}

// Sets the weights that all mixing boards have to nothing: aiming, looking, the overlay, and the weapon that is lowered.
//   In:  r3 object
//   Out: r3 is what the original leaves there
// (named after its place in the game's own mixing boards; see types/mixing_boards.h)
H3_REPLACE_STORES(82362810, vehicle_mixing_board_reset, {
    StoreOverlay memory(stores);
    return SlotsReset(memory, ctx, ctx.r3.u32);
})

namespace
{
    // Sets the bytes of a state. (The code of vehicle_mixing_board_set_up.) The original leaves a register on the
    // stack; so do we
    uint32_t StateBytesSet(StoreOverlay& memory, uint32_t sp, uint64_t r31, uint32_t block)
    {
        // What the original function leaves on the stack
        memory.Store32(sp - 8, uint32_t(r31 >> 32));
        memory.Store32(sp - 4, uint32_t(r31));
        auto word = [&](uint32_t o) { return memory.Load32(kSlotIndexes + o); };
        // Where the places are is in tables; the original looks it up anew each time, because writing could change
        // it
        auto pair = [&](uint32_t at, uint32_t first, uint8_t a, uint32_t second, uint8_t b) {
            memory.Store8(at + first, a);
            memory.Store8(at + second, b);
        };
        // The overlay counts as much as the weight overlay_on (2).
        // "1" is as much as the weight, "2" as much as the rest of it
        uint32_t entry = KindEntry(memory, block);
        uint32_t at = (word(4) + 88) * 2 + memory.Load32(entry + 28) + block;
        // "pair(where, +16, how, +15, which weight)" writes them; the entry says where this kind of things begins
        pair(at, 16, 1, 15, 2);
        // The pose for aiming with a raised weapon: the rest of the weight weapon_down (3), and with a lowered one: as much as it
        entry = KindEntry(memory, block);
        pair(memory.Load32(entry + 44) + block, 192, 2, 191, 3);
        entry = KindEntry(memory, block);
        at = memory.Load32(entry + 44);
        pair(at + word(12) + block, 192, 1, 191, 3);
        // The weight weapon_down itself depends on aim_on (0)
        entry = KindEntry(memory, block);
        at = word(0) * 3;
        pair(memory.Load32(entry + 20) + at + block, 186, 1, 187, 0);
        // The same two for looking, with the weight use_look_down (4)
        entry = KindEntry(memory, block);
        at = (word(12) + 88) * 2;
        pair(at + memory.Load32(entry + 44) + block, 16, 2, 15, 4);
        entry = KindEntry(memory, block);
        at = word(12) * 3;
        pair(memory.Load32(entry + 44) + at + block, 192, 1, 191, 4);
        // And that one depends on look_on (1)
        entry = KindEntry(memory, block);
        at = (word(0) + 44) * 4;
        pair(at + memory.Load32(entry + 20) + block, 10, 1, 11, 1);
        return block;
    }
}

// Sets which entry of a vehicle's mixing board depends on which weight. For example the pose for a raised weapon counts as much
// as the one for a lowered weapon doesn't.
//   In:  r3 the animation state
//   Out: r3 as it came
// (named after its place in the game's own mixing boards; see types/mixing_boards.h)
H3_REPLACE_STORES(82362B50, vehicle_mixing_board_set_up, {
    StoreOverlay memory(stores);
    return StateBytesSet(memory, ctx.r1.u32, ctx.r31.u64, ctx.r3.u32);
})

// Sets which entry of a biped's mixing board depends on which weight: the same as for vehicles, and three more.
//   In:  r3 the animation state
//   Out: r3 as it came
// (named after its place in the game's own mixing boards; see types/mixing_boards.h)
H3_REPLACE_STORES(82348518, biped_mixing_board_set_up, {
    uint32_t block = ctx.r3.u32, sp = ctx.r1.u32, frame = sp - 96;
    StoreOverlay memory(stores);
    // The original leaves its registers on the stack; so do we
    memory.Store32(sp - 8, uint32_t(ctx.lr));
    memory.Store32(frame, sp);
    StateBytesSet(memory, frame, ctx.r31.u64, block);
    auto word = [&](uint32_t o) { return memory.Load32(kSlotIndexes + o); };
    auto pair = [&](uint32_t at, uint32_t first, uint8_t a, uint32_t second, uint8_t b) {
        memory.Store8(at + first, a);
        memory.Store8(at + second, b);
    };
    // Offset_2 and grip_2, the left hand on the weapon, count as much as the weight weapon_ik (5)
    uint32_t entry = KindEntry(memory, block);
    uint32_t base = memory.Load32(entry + 36);
    pair((word(8) + 44) * 4 + base + block, 16, 1, 15, 5);
    entry = KindEntry(memory, block);
    base = memory.Load32(entry + 36);
    pair(word(8) * 6 + base + block, 192, 1, 191, 5);
    entry = KindEntry(memory, block);
    // The pendulum counts as much as the weight pendulum_on (7)
    uint32_t index = memory.Load32(kSlotIndexes + 12);
    base = memory.Load32(entry + 44);
    pair((index + 44) * 4 + base + block, 16, 1, 15, 7);
    return block;
})

// Lets the regions of something with up to 64 places run out: each has a time, and is turned off when it is over.
//   In:  r3 record; f1 how fast
//   Out: r3 as it came
// (name unconfirmed)
H3_REPLACE_STORES(8236B100, timed_flags_expire, {
    if (ppc::FlushModeOn())
        return std::nullopt;
    uint32_t sp = ctx.r1.u32;
    double rate = ctx.f1.f64;
    StoreOverlay memory(stores);
    uint32_t tlsBase = memory.Load32(ctx.r13.u32);
    // Find the entry, and its definition
    uint32_t element = memory.Load32(memory.Load32(tlsBase + 380) + kDataOffset) + (ctx.r3.u32 & 0xFFFF) * kTls380Bytes;
    uint32_t definition = Definition(memory, memory.Load32(kTagTable), memory.Load32(element + 8));
    double four = Real(memory, kRealFour), quarter = Real(memory, kRealQuarter);
    uint32_t entry = element + 18;
    // Go over its entries (36 bytes each)
    for (uint32_t n = 0; n < kTimedFlagEntries; n++, entry += 36)
    {
        uint8_t flags = memory.Load8(entry + 0);
        // This one is off
        if ((flags & 1) == 0)
            continue;
        uint32_t time = memory.Load32(tlsBase + tls::kGameTimeGlobals);
        int64_t start = int64_t(memory.Load16(entry + 26));
        stores.Store64(sp - 48, uint64_t(start));
        int64_t tps = int64_t(int16_t(memory.Load16(time + 4)));
        stores.Store64(sp - 40, uint64_t(tps));
        // The time is kept in quarters of a tick, so that it can also go on slowly
        double scaled = Single(Single(double(tps)) * rate);
        double sum = Single(scaled * four + Single(double(start)));
        int64_t ticks = ppc::Fctidz(sum);
        // The original leaves its numbers on the stack; so do we
        stores.Store64(sp - 32, uint64_t(ticks));
        uint16_t low = uint16_t(uint64_t(ticks));
        memory.Store16(entry + 26, low);
        double limit = Real(memory, definition + 32);
        int64_t tps2 = int64_t(int16_t(memory.Load16(time + 4)));
        stores.Store64(sp - 24, uint64_t(low));
        stores.Store64(sp - 16, uint64_t(tps2));
        // In seconds: is it longer than the definition says?
        double ratio = Single(Single(Single(double(int64_t(low))) * quarter) / Single(double(tps2)));
        if (!(ratio < limit))
            memory.Store8(entry + 0, uint8_t(flags & 0xFE));
    }
    return ctx.r3.u32;
})

// Puts an object into the same group (for turning objects on and off by script) as the one it is attached to.
//   In:  r3 the one it is attached to; r4 object
//   Out: r3 is what the original leaves there
// (name unconfirmed)
H3_REPLACE_STORES(8232F468, object_inherit_root_slot_flags, {
    constexpr uint32_t kTlsRootSlots = 264;  // TLS 264: +9728 s32 words, +9856 their count
    constexpr uint32_t kMaxChain = 0x10000;
    uint32_t parent = ctx.r3.u32, sp = ctx.r1.u32;
    StoreOverlay memory(stores);
    memory.Store32(sp - 8, uint32_t(ctx.lr));
    memory.Store32(sp - 24, uint32_t(ctx.r30.u64 >> 32));
    memory.Store32(sp - 20, uint32_t(ctx.r30.u64));
    memory.Store32(sp - 16, uint32_t(ctx.r31.u64 >> 32));
    memory.Store32(sp - 12, uint32_t(ctx.r31.u64));
    memory.Store32(sp - 112, sp);
    uint32_t tlsBase = memory.Load32(ctx.r13.u32);
    // The data of an object: its handle's lower half says where it is in the list
    auto data = [&](uint32_t handle) {
        return memory.Load32(memory.Load32(memory.Load32(tlsBase + tls::kObjects) + kDataOffset) + ((handle << 4) & 0x000FFFF0) + 12);
    };
    uint32_t object = data(ctx.r4.u32);
    // Go up to the outermost one
    uint32_t root = 0xFFFFFFFF;
    for (uint32_t handle = parent, steps = 0; handle != 0xFFFFFFFF; steps++)
    {
        if (steps >= kMaxChain)
            return std::nullopt;
        root = handle;
        handle = memory.Load32(data(handle) + 16);
    }
    uint32_t rootData = data(root);
    uint32_t slots = memory.Load32(tlsBase + kTlsRootSlots);
    uint32_t slot = 0xFFFFFFFF;
    // Is it in a group? Look which one
    uint32_t rootFlags = memory.Load32(rootData + 172);
    if ((rootFlags & 6) != 0)
    {
        uint32_t key = memory.Load32(rootData + 164);
        int32_t count = int32_t(memory.Load32(slots + 9856));
        if (count > int32_t(kMaxChain))
            return std::nullopt;
        for (int32_t i = 0; i < count; i++)
        {
            if (memory.Load32(slots + 9728 + uint32_t(i) * 4) == key)
            {
                slot = uint32_t(i);
                break;
            }
        }
    }
    // First take it out of its old one
    memory.Store32(object + 164, 0xFFFFFFFF);
    uint32_t flags = memory.Load32(object + 172) & 0xFFFFFFFD;
    memory.Store32(object + 172, flags);
    flags &= 0xFFFFFFFB;
    memory.Store32(object + 172, flags);
    flags &= 0xFFFFFFF7;
    memory.Store32(object + 172, flags);
    if (slot == 0xFFFFFFFF)
        return slot;
    if (memory.Load32(memory.Load32(tlsBase + kTlsRootSlots) + (slot + 2432) * 4) == 0xFFFFFFFF)
        return slot;
    // Then take over what the parent has
    uint32_t parentData = data(parent);
    memory.Store32(object + 164, memory.Load32(parentData + 164));
    for (uint32_t bit : { 2u, 4u, 8u })
    {
        uint32_t now = memory.Load32(object + 172);
        memory.Store32(object + 172, (memory.Load32(parentData + 172) & bit) != 0 ? (now | bit) : (now & ~bit));
    }
    return slot;
})

// Sets seven weights of a biped's mixing board to nothing: those of vehicle_mixing_board_reset, and three that only bipeds have.
//   In:  r3 biped
//   Out: r3 is what the original leaves there
// (named after its place in the game's own mixing boards; see types/mixing_boards.h)
H3_REPLACE_STORES(823483B0, biped_mixing_board_reset, {
    // The original saves these registers on its stack. Others may read them there later, so they have to be the same
    uint32_t sp = ctx.r1.u32;
    StoreOverlay memory(stores);
    memory.Store32(sp - 8, uint32_t(ctx.lr));
    memory.Store32(sp - 24, uint32_t(ctx.r30.u64 >> 32));
    memory.Store32(sp - 20, uint32_t(ctx.r30.u64));
    memory.Store32(sp - 16, uint32_t(ctx.r31.u64 >> 32));
    memory.Store32(sp - 12, uint32_t(ctx.r31.u64));
    memory.Store32(sp - 112, sp);
    // Where the object keeps its animations: +336 says how far behind its start
    uint32_t object = Object(memory, ctx, ctx.r3.u32);
    uint32_t block = uint32_t(int32_t(int16_t(memory.Load16(object + 336)))) + object;
    // Can't be right: let the original function handle it
    if (block == 0)
        return std::nullopt;
    // Weights 5 to 7 (weapon_ik, mode_ik, pendulum_on) here, the other four in SlotsReset
    for (uint32_t k = 5; k <= 7; k++)
    {
        uint32_t entry = KindEntry(memory, block);
        uint32_t offset = memory.Load32(entry + 20);
        SlotReset(memory, memory.Load32(kSlotIndexes) * k + offset + block + 176);
    }
    return SlotsReset(memory, ctx, ctx.r3.u32);
})

// Gives the point a player looks at, and whether they have begun to look there only just now.
//   In:  r3 unit; r4 where to put the point
//   Out: r3 = 1 or 0
// (name unconfirmed)
H3_REPLACE_STORES(824FB688, object_recent_entry_position, {
    if (ppc::FlushModeOn())
        return std::nullopt;
    constexpr uint32_t kRealTenth = 0x82022DBC;  // 0.1
    constexpr uint32_t kRealHalf = 0x82022DC0;  // 0.5
    constexpr uint32_t kTlsRecentEntries = 388;  // TLS 388: four 44-byte entries (+0 key, u16 +14 a tick count)
    uint32_t sp = ctx.r1.u32, frame = sp - 112, out = ctx.r4.u32;
    StoreOverlay memory(stores);
    memory.Store32(sp - 8, uint32_t(ctx.lr));
    memory.Store32(sp - 24, uint32_t(ctx.r30.u64 >> 32));
    memory.Store32(sp - 20, uint32_t(ctx.r30.u64));
    memory.Store32(sp - 16, uint32_t(ctx.r31.u64 >> 32));
    memory.Store32(sp - 12, uint32_t(ctx.r31.u64));
    memory.Store32(frame, sp);
    uint32_t object = Object(memory, ctx, ctx.r3.u32);
    // Only players
    uint32_t key = memory.Load32(object + 380);
    if (key == 0xFFFFFFFF)
        return 0u;
    uint32_t entries = Tls(memory, ctx, kTlsRecentEntries);
    uint32_t entry = 0;
    // Four players at most have such a record
    for (uint32_t i = 0; i < 4; i++)
    {
        if (memory.Load32(entries + i * 44) == key)
        {
            entry = entries + i * 44;
            break;
        }
    }
    if (entry == 0)
        return 0u;
    int64_t tps = int16_t(memory.Load16(Tls(memory, ctx, tls::kGameTimeGlobals) + 4));
    memory.Store32(frame + 80, uint32_t(uint64_t(tps) >> 32));
    memory.Store32(frame + 84, uint32_t(uint64_t(tps)));
    // A tenth of a second in ticks: seconds times ticks per second, plus a half to round to the nearest
    double scaled = Single(Single(double(tps)) * Real(memory, kRealTenth) + Real(memory, kRealHalf));
    int32_t limit = ppc::Fctiwz(scaled);
    memory.Store32(frame + 80, uint32_t(limit));
    int32_t count = int32_t(memory.Load16(entry + 14));
    uint32_t result = count < int32_t(memory.Load32(frame + 80)) ? 1u : 0u;
    for (uint32_t i = 0; i < 3; i++)
        memory.Store32(out + 4 * i, memory.Load32(object + 424 + 4 * i));
    return result;
})
