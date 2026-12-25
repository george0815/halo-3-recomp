// Functions that fill a record with its usual values, before somebody puts the real ones in.
//
// The most important one here is an actor's "destination" (96 bytes and more): where it wants to go. Its first number says
// what kind of goal it is: 1 a point in the map of ways, 2 a point in the world, 3 a firing position, 4 somebody the actor
// knows of.
//
// These versions keep what they want to change in "stores", and it is written at the end.
// H3Native/README.md explains how to read these functions; names are guesses.

#include "cseries/ppc_float.h"
#include "cseries/store_overlay.h"
#include "objects/object_reads.h"
#include "replace.h"
#include "types/motor_names.h"

#include <cmath>
#include <cstdint>
#include <optional>

namespace motor_tasks = h3::native::motor_tasks;

namespace actions = h3::native::actions;

namespace
{
    namespace objects = h3::native::objects;
    namespace ppc = h3::native::cseries::ppc;
    using h3::native::cseries::StoreOverlay;
    using objects::Single;
    using objects::SingleBits;

    constexpr uint32_t kZeroVector = 0x8203AA90;  // (0, 0, 0)
    constexpr uint32_t kForwardVector = 0x8203AACC;  // (1, 0, 0): forward
    constexpr uint32_t kUpVector = 0x8203AAE4;  // (0, 0, 1): up
    constexpr uint32_t kDownVector = 0x8203AB18;  // (0, 0, -1): down
    constexpr uint32_t kRealZero = 0x8202251C;  // 0.0
    constexpr uint32_t kRealEpsilon = 0x8202490C;  // 0.0001
    constexpr uint32_t kRecordReal = 0x8202AEE0;  // 0.2666667

    // Reads a float from the game's memory
    double Real(uint32_t address) { return double(objects::LoadFloat(address)); }

    // Copies a point or direction (x, y, z). One number at a time, as the original does: that matters when the two
    // places overlap
    void CopyVector(StoreOverlay& memory, uint32_t to, uint32_t from)
    {
        for (uint32_t o = 0; o < 12; o += 4)
            memory.Store32(to + o, memory.Load32(from + o));
    }

    // Fills in the usual values of a goal for an actor. (The code of destination_initialize)
    void Record96Initialize(StoreOverlay& memory, uint32_t record)
    {
        uint32_t zero = objects::FloatRegisterBits(objects::Load32(kRealZero));
        // No goal
        memory.Store16(record + 0, 0);
        memory.Store16(record + 2, 0);
        for (uint32_t o = 4; o <= 20; o += 4)
            memory.Store32(record + o, 0);
        memory.Store32(record + 4, 0);
        memory.Store32(record + 4, 0);
        // Nothing about how near is near enough
        memory.Store32(record + 28, zero);
        // "None", and 0 for all distances
        memory.Store32(record + 24, 0xFFFFFFFF);
        memory.Store32(record + 32, zero);
        memory.Store32(record + 36, zero);
        memory.Store32(record + 40, zero);
        memory.Store32(record + 56, 0);
        memory.Store8(record + 60, 0);
        memory.Store8(record + 61, 0);
        memory.Store16(record + 62, 0);
        memory.Store32(record + 64, 0);
        // No place, and no object. NONE is all bits set
        memory.Store32(record + 68, memory.Load32(kZeroVector + 0));
        memory.Store32(record + 72, memory.Load32(kZeroVector + 4));
        uint32_t z = memory.Load32(kZeroVector + 8);
        memory.Store16(record + 80, 0xFFFF);
        memory.Store16(record + 82, 0xFFFF);
        memory.Store32(record + 76, z);
        memory.Store32(record + 84, 0xFFFFFFFF);
        // Which way to look there: forward
        memory.Store32(record + 88, memory.Load32(kForwardVector + 0));
        memory.Store32(record + 92, memory.Load32(kForwardVector + 4));
        z = memory.Load32(kForwardVector + 8);
        memory.Store16(record + 100, 0xFFFF);
        memory.Store16(record + 102, 0xFFFF);
        memory.Store32(record + 96, z);
        CopyVector(memory, record + 44, kZeroVector);
    }
}

// Writes down the wish for a unit's motor to get ready for a long jump: the moment when it bends its knees. See
// types/motor_names.h.
//   In:  r3 where to put the wish; r5 how it holds itself (a name's number); r8 the direction, or 0
//   Out: r3 as it came
// (name unconfirmed)
H3_REPLACE_STORES(82102B18, motor_wish_leap_anticipation, {
    uint32_t record = ctx.r3.u32, vector = ctx.r8.u32;
    StoreOverlay memory(stores);
    uint32_t real = objects::FloatRegisterBits(objects::Load32(kRecordReal));
    memory.Store32(record + 12, ctx.r5.u32);
    memory.Store32(record + 20, real);
    memory.Store32(record + 8, actions::kLeapAnticipation);
    memory.Store32(record + 16, 871);  // the animation "anticipate"
    memory.Store32(record + 4, motor_tasks::kBipedLeapAnticipation);
    // Without a vector; else copy it
    if (vector == 0)
    {
        memory.Store8(record + 24, 0);
        memory.Store8(record + 0, 1);
        return record;
    }
    // Say that there is a vector, and copy its three numbers
    memory.Store8(record + 24, 1);
    memory.Store32(record + 28, memory.Load32(vector + 0));
    memory.Store32(record + 32, memory.Load32(vector + 4));
    uint32_t z = memory.Load32(vector + 8);
    memory.Store8(record + 0, 1);
    memory.Store32(record + 36, z);
    return record;
})

// Fills a record about an actor's look at the world around it with its usual values: nothing found.
//   In:  r3 record
//   Out: r3 as it came
// (name unconfirmed)
H3_REPLACE_STORES(82120098, actor_surroundings_initialize, {
    uint32_t record = ctx.r3.u32;
    StoreOverlay memory(stores);
    // A direction of 0, 0, 0. The order of the stores is that of the original
    memory.Store32(record + 40, memory.Load32(kZeroVector + 0));
    memory.Store32(record + 44, memory.Load32(kZeroVector + 4));
    uint32_t z = memory.Load32(kZeroVector + 8);
    memory.Store8(record + 107, 0);
    memory.Store8(record + 103, 0);
    memory.Store8(record + 100, 0);
    memory.Store8(record + 105, 0);
    memory.Store32(record + 48, z);
    memory.Store8(record + 102, 0);
    // NONE: no object, no actor
    memory.Store32(record + 0, 0xFFFFFFFF);
    memory.Store8(record + 101, 1);
    memory.Store8(record + 104, 0);
    memory.Store8(record + 109, 0);
    memory.Store8(record + 106, 0);
    memory.Store32(record + 68, 0xFFFFFFFF);
    memory.Store8(record + 108, 0);
    // And a second direction of 0, 0, 0
    memory.Store32(record + 76, memory.Load32(kZeroVector + 0));
    memory.Store32(record + 80, memory.Load32(kZeroVector + 4));
    z = memory.Load32(kZeroVector + 8);
    // NONE for numbers with 16 bits
    memory.Store16(record + 88, 0xFFFF);
    memory.Store16(record + 90, 0xFFFF);
    memory.Store32(record + 84, z);
    memory.Store16(record + 72, 0xFFFF);
    memory.Store16(record + 74, 0xFFFF);
    // The rest is off, NONE and 0
    memory.Store8(record + 110, 0);
    memory.Store32(record + 92, 0xFFFFFFFF);
    memory.Store32(record + 96, 0);
    return record;
})

// Empties a destination: no goal.
//   In:  r3 destination
//   Out: r3 as it came
// (name unconfirmed)
H3_REPLACE_STORES(8211EAC8, destination_initialize, {
    uint32_t record = ctx.r3.u32;
    StoreOverlay memory(stores);
    Record96Initialize(memory, record);
    return record;
})

// Fills in two places of an effect at the same point: one that looks down, one that looks up.
//   In:  r3 point; r4 where to put them (28 bytes each: point, direction, name)
//   Out: r3 as it came
// (name unconfirmed)
H3_REPLACE_STORES(82233C90, vector_pair_set_with_axes, {
    uint32_t point = ctx.r3.u32, out = ctx.r4.u32;
    stores.Store64(ctx.r1.u32 - 8, ctx.r31.u64);
    StoreOverlay memory(stores);
    CopyVector(memory, out + 12, kDownVector);
    memory.Store32(out + 0, memory.Load32(point + 0));
    memory.Store32(out + 4, memory.Load32(point + 4));
    uint32_t z = memory.Load32(point + 8);
    // 180 and 187 are the names under which the definition finds them
    memory.Store32(out + 24, 180);
    memory.Store32(out + 8, z);
    CopyVector(memory, out + 40, kUpVector);
    // The point's x and y, then the second name, then z
    memory.Store32(out + 28, memory.Load32(point + 0));
    memory.Store32(out + 32, memory.Load32(point + 4));
    z = memory.Load32(point + 8);
    memory.Store32(out + 52, 187);
    memory.Store32(out + 36, z);
    return point;
})

// Prepares reading a tag's data from disc into memory, in blocks of 64 KB, two at a time.
//   In:  r3 record; r4 passed on; r5 how much (64 bits); r6 and r7 passed on
//   Out: r3 as it came
// (name unconfirmed)
H3_REPLACE_STORES(8221AEC0, slot_table_initialize, {
    uint32_t table = ctx.r3.u32, r1 = ctx.r1.u32;
    uint32_t ranges = table + 88;
    StoreOverlay memory(stores);
    // The original leaves its registers on the stack; so do we
    stores.Store64(r1 - 16, ctx.r30.u64);
    stores.Store64(r1 - 8, ctx.r31.u64);
    memory.Store32(r1 + 32, uint32_t(ctx.r5.u64 >> 32));
    memory.Store32(r1 + 36, ctx.r5.u32);
    // How many blocks, rounded up; 2 at most
    uint32_t sum = memory.Load32(r1 + 36) + 0x10000 - 1;
    uint32_t mode = memory.Load32(ranges) & 3;
    uint32_t count = sum >> 16;
    memory.Store32(ranges, mode);
    // One bit for each block
    memory.Store8(ranges + 5, 0);
    memory.Store8(ranges + 6, 0);
    memory.Store32(ranges + 12, 0);
    memory.Store32(ranges + 16, 0);
    memory.Store32(ranges + 24, 0);
    memory.Store32(ranges + 28, 0);
    memory.Store8(ranges + 5, 0);
    memory.Store8(ranges + 6, 0);
    // There are two blocks at most
    if (count >= 2)
        count = 2;
    memory.Store8(ranges + 4, uint8_t(count));
    // As many bits are on as there are blocks: 1 gives 1, and 2 gives 3
    memory.Store8(ranges + 5, uint8_t((1u << count) + 255));
    if (count > 0)
    {
        // Each block gets where it begins and how long it is
        uint32_t high = memory.Load32(r1 + 32);
        uint32_t entry = ranges + 12;
        memory.Store32(r1 - 28, 0x10000);
        // There is only room for two; more can't be right
        for (uint32_t i = 0; i < memory.Load8(ranges + 4); i++)
        {
            if (i >= 2)
                return std::nullopt;
            memory.Store32(r1 - 32, high);
            memory.Store32(entry + 0, memory.Load32(r1 - 32));
            memory.Store32(entry + 4, memory.Load32(r1 - 28));
            high += 0x10000;
            entry += 12;
        }
    }
    // The rest: nothing is in use yet, and what the caller gave us
    memory.Store32(table + 120, 0);
    memory.Store32(table + 124, 0);
    memory.Store32(table + 128, 0);
    memory.Store32(table + 132, ctx.r4.u32);
    memory.Store32(table + 136, ctx.r6.u32);
    // These four are flags
    memory.Store8(table + 140, 0);
    memory.Store8(table + 141, 0);
    memory.Store8(table + 142, 0);
    memory.Store8(table + 143, 0);
    memory.Store8(table + 144, ctx.r7.u8);
    return table;
})

// Begins a list of arguments: the first is known, all others are 0.
//   In:  r3 list; r4 the first
//   Out: r3 as it came
// (name unconfirmed)
H3_REPLACE_STORES(822197A0, argument_list_initialize, {
    uint32_t header = ctx.r3.u32, r1 = ctx.r1.u32;
    // The original leaves its registers on the stack; so do we
    stores.Store64(r1 + 48, ctx.r7.u64);
    stores.Store64(r1 + 56, ctx.r8.u64);
    stores.Store64(r1 + 64, ctx.r9.u64);
    stores.Store64(r1 + 72, ctx.r10.u64);
    stores.Store32(header + 0, ctx.r4.u32);
    for (uint32_t o = 4; o <= 20; o += 4)
        stores.Store32(header + o, 0);
    return header;
})

// Gives a small number of a record.
//   In:  r3 record; r4 where to put it
//   Out: r3 = 0
// (name unconfirmed)
H3_REPLACE_STORES(8213F6B0, record_get_byte_12, {
    stores.Store8(ctx.r4.u32, objects::Load8(ctx.r3.u32 + 12));
    return 0;
})

// Fills in the surface on which an effect's particles appear: how it moves.
//   In:  r3 effect; r4 source {+8 which object, +104 physics body or 0}
//   Out: r3 as it came
// (name unconfirmed)
H3_REPLACE_STORES(8223B788, effect_geometry_sample_set_from_source, {
    constexpr uint32_t kTlsOwners = 136, kTlsEntries = 440, kDataOffset = 68;
    uint32_t handle = ctx.r3.u32, source = ctx.r4.u32;
    uint32_t tls = objects::Load32(ctx.r13.u32);
    uint32_t owner = objects::Load32(objects::Load32(tls + kTlsOwners) + kDataOffset) + (handle & 0xFFFF) * 156;
    // The effect knows its place in that list
    uint32_t index = objects::Load32(owner + 124) & 0xFFFF;
    uint32_t entry = index * 40 + objects::Load32(objects::Load32(tls + kTlsEntries) + kDataOffset);
    StoreOverlay memory(stores);
    memory.Store32(entry + 4, handle);
    memory.Store32(entry + 8, memory.Load32(source + 8));
    uint32_t zero = objects::FloatRegisterBits(objects::Load32(kRealZero));
    uint32_t from = memory.Load32(source + 104);
    // It doesn't move
    if (from == 0)
    {
        memory.Store32(entry + 24, memory.Load32(kZeroVector + 0));
        memory.Store32(entry + 28, memory.Load32(kZeroVector + 4));
        uint32_t z = memory.Load32(kZeroVector + 8);
        memory.Store32(entry + 36, zero);
        memory.Store32(entry + 32, z);
        return handle;
    }
    // It moves: copy both vectors of the source (12 bytes each) and set the fourth number of the second one to 0
    CopyVector(memory, entry + 12, from + 8);
    from = memory.Load32(source + 104) + 36;
    memory.Store32(entry + 24, memory.Load32(from + 0));
    memory.Store32(entry + 28, memory.Load32(from + 4));
    uint32_t z = memory.Load32(from + 8);
    memory.Store32(entry + 36, zero);
    memory.Store32(entry + 32, z);
    return handle;
})

// Works out how far something in the loading screen or a film has come: seconds divided by how long it takes.
//   In:  r3 record {+0 how long, +20 where to put it, +24 1 when it is set}
//   Out: r3 as it came
// (name unconfirmed)
H3_REPLACE_STORES(82130E28, record_rate_from_ticks, {
    constexpr uint32_t kState = 0x82793954;  // a state that counts for the whole game
    constexpr uint32_t kTicks = 0x82793810;  // a time in ticks
    constexpr uint32_t kTlsTime = 188;
    int32_t state = int32_t(objects::Load32(kState));
    // Only while a game is loaded
    if (state < 3 || state > 15)
        return ctx.r3.u32;
    if (ppc::FlushModeOn())
        return std::nullopt;
    uint32_t record = ctx.r3.u32;
    double value = Real(record + 0);
    int32_t ticks = int32_t(objects::Load32(kTicks));
    double scale = Real(objects::TlsSlot(ctx, kTlsTime) + 8);
    if (!std::isfinite(value) || !std::isfinite(scale))
        return std::nullopt;
    // The original leaves the number on the stack; so do we
    stores.Store64(ctx.r1.u32 - 16, uint64_t(int64_t(ticks)));
    stores.Store8(record + 24, 1);
    double rate = Single(scale * Single(double(int64_t(ticks))));
    // Never divide by 0
    if (value < Real(kRealEpsilon))
        stores.Store32(record + 20, objects::FloatRegisterBits(objects::Load32(kRealZero)));
    else
        stores.Store32(record + 20, SingleBits(Single(rate / value)));
    return record;
})

namespace
{
    namespace cseries = h3::native::cseries;

    constexpr uint32_t kDataOffset = 68;      // data array: the elements
    constexpr uint32_t kTlsActors = 92;       // TLS 92: actors (2700 bytes)
    constexpr uint32_t kTlsPropRefs = 104;    // TLS 104: prop references (60 bytes)
    constexpr uint32_t kTlsProps = 144;       // TLS 144: props (196 bytes)
    constexpr uint32_t kTlsPropTargets = 360; // TLS 360: 256-byte elements
    constexpr uint32_t kTlsDynamicFiringPositions = 408;
    constexpr uint32_t kTlsRandomSeed = 700;  // TLS 700: the random seed word

    constexpr uint32_t kFiringPositionNone = 0x8272D274;  // "none", as a place to shoot from
    constexpr uint32_t kFiringPositionShared = 0x8272D278;  // "right where I am", as a place to shoot from
    constexpr uint32_t kSharedFiringPositionEnabled = 0x828C4956;  // whether "right where I am" is used
    constexpr uint32_t kSharedFiringPosition = 0x828A1E84;  // the place that "right where I am" stands for
    constexpr uint32_t kGlobalScenario = 0x827CFF08;  // the level's definition (the "scenario")
    constexpr uint32_t kRealInverse65535 = 0x82000B34;  // 1 / 65535
    constexpr uint32_t kRealHalf = 0x82022DC0;  // 0.5

    // What the original function leaves on the stack: its registers from "first" on, and the return address
    void SaveGprLr(StoreOverlay& memory, const PPCContext& ctx, int first)
    {
        const PPCRegister* registers[] = { &ctx.r14, &ctx.r15, &ctx.r16, &ctx.r17, &ctx.r18, &ctx.r19, &ctx.r20, &ctx.r21,
            &ctx.r22, &ctx.r23, &ctx.r24, &ctx.r25, &ctx.r26, &ctx.r27, &ctx.r28, &ctx.r29, &ctx.r30, &ctx.r31 };
        for (int n = first; n <= 31; n++)
        {
            uint64_t value = registers[n - 14]->u64;
            uint32_t at = ctx.r1.u32 - 8 * uint32_t(33 - n);
            memory.Store32(at, uint32_t(value >> 32));
            memory.Store32(at + 4, uint32_t(value));
        }
        memory.Store32(ctx.r1.u32 - 8, uint32_t(ctx.lr));
    }

    // A place to shoot from: the level has a list of areas, and each has a list of such places. (The code of
    // firing_position_get)
    uint32_t FiringPositionGet(const StoreOverlay& memory, const PPCContext& ctx, uint32_t reference)
    {
        if (reference == memory.Load32(kFiringPositionNone))
            return 0;
        // A special one, for "right where I am"
        if (reference == memory.Load32(kFiringPositionShared))
            return memory.Load8(kSharedFiringPositionEnabled) != 0 ? kSharedFiringPosition : 0;
        uint32_t low = reference & 0xFFFF;
        int32_t index = int16_t(uint16_t(reference >> 16));
        // Look it up in the sets that were worked out during the game
        if (low & 0x8000)
        {
            int32_t set = int32_t(low & 0x7FFF);
            uint32_t array = objects::TlsSlot(ctx, kTlsDynamicFiringPositions);
            if (set >= int32_t(memory.Load32(array + 56)))
                return 0;
            uint32_t element = memory.Load32(array + 36) * uint32_t(set) + memory.Load32(array + kDataOffset);
            if (memory.Load16(element) == 0 || index < 0 || index >= int16_t(memory.Load16(element + 8)))
                return 0;
            // Is this one in use? >> 5 picks the word (32 bits in each), & 31 the bit
            uint32_t bits = memory.Load32(element + 64 + uint32_t(index >> 5) * 4);
            if ((bits & (1u << (uint32_t(index) & 31))) == 0)
                return 0;
            return element + uint32_t(index) * 40 + 68;
        }
        // One that the level's builder has set: upper half its number, lower half its zone
        uint32_t zone = memory.Load32(memory.Load32(kGlobalScenario) + 924) + (low << 6);
        if (index < 0 || index >= int32_t(memory.Load32(zone + 40)))
            return 0;
        return memory.Load32(zone + 44) + uint32_t(index) * 40;
    }

    // The actor resets' shared head: bytes / words around the actor's
    // +1724 record, then destination_initialize on it.
    void ActorPendingRecordReset(StoreOverlay& memory, uint32_t actor)
    {
        // No way to go...
        memory.Store8(actor + 1836, 0);
        memory.Store32(actor + 1892, 0xFFFFFFFF);
        memory.Store16(actor + 1896, 0);
        memory.Store16(actor + 2012, 0);
        memory.Store16(actor + 2014, 0);
        memory.Store16(actor + 1828, 0);
        // ... and no destination
        Record96Initialize(memory, actor + 1724);
    }
}

// Makes a firing position the destination.
//   In:  r3 destination; r4 firing position
//   Out: r3 = 1, or 0 when there is no such position
// (name unconfirmed)
H3_REPLACE_STORES(8211EA28, firing_position_record_initialize, {
    uint32_t record = ctx.r3.u32, reference = ctx.r4.u32, sp = ctx.r1.u32, frame = sp - 112;
    StoreOverlay memory(stores);
    SaveGprLr(memory, ctx, 29);
    memory.Store32(frame, sp);
    Record96Initialize(memory, record);
    memory.Store32(frame + 20, reference);
    // Is there such a position in the level?
    uint32_t position = FiringPositionGet(memory, ctx, reference);
    if (position == 0)
        return 0u;
    // There is: note which one, and what kind of place it is (3)
    memory.Store32(record + 4, reference);
    memory.Store16(record + 0, 3);
    // What the position is like says how exactly the actor has to get there
    uint32_t flags = memory.Load16(position + 16);
    // Flag 0x20 goes over as it is
    if (flags & 0x20)
    {
        memory.Store16(record + 2, uint16_t(memory.Load16(record + 2) | 0x20));
        return 1u;
    }
    // Without flag 0x40 the actor gets 0x40 and 4
    if ((flags & 0x40) == 0)
    {
        uint16_t value = uint16_t(memory.Load16(record + 2) | 0x40);
        memory.Store16(record + 2, value);
        memory.Store16(record + 2, uint16_t(value | 4));
    }
    return 1u;
})

// Makes somebody whom the actor knows of the destination.
//   In:  r3 destination; r4 prop reference
//   Out: r3 = 1
// (name unconfirmed)
H3_REPLACE_STORES(820BBF40, prop_reference_record_initialize, {
    uint32_t record = ctx.r3.u32, handle = ctx.r4.u32, sp = ctx.r1.u32;
    StoreOverlay memory(stores);
    SaveGprLr(memory, ctx, 28);
    memory.Store32(sp - 128, sp);
    uint32_t reference = memory.Load32(objects::TlsSlot(ctx, kTlsPropRefs) + kDataOffset) + (handle & 0xFFFF) * 60;
    // Does the actor follow them closely ("tracking")? Then it knows more
    uint32_t target = memory.Load32(reference + 20);
    uint32_t source;
    if (target != 0xFFFFFFFF)
        source = memory.Load32(objects::TlsSlot(ctx, kTlsPropTargets) + kDataOffset) + ((target << 8) & 0x00FFFF00) + 4;
    else
        source = memory.Load32(objects::TlsSlot(ctx, kTlsProps) + kDataOffset) + (memory.Load32(reference + 12) & 0xFFFF) * 196 + 84;
    Record96Initialize(memory, record);
    memory.Store32(record + 4, handle);
    memory.Store16(record + 0, 4);
    // In a vehicle that is the goal, else the one themself
    uint32_t value = memory.Load32(source + 68);
    if (value == 0xFFFFFFFF)
        value = memory.Load32(reference + 16);
    memory.Store32(record + 24, value);
    return 1u;
})

// Lets an actor stop: no way to go, and no destination.
//   In:  r3 actor
//   Out: r3 = 1
// (name unconfirmed)
H3_REPLACE_STORES(82535068, actor_pending_record_reset, {
    uint32_t sp = ctx.r1.u32;
    StoreOverlay memory(stores);
    // What the original leaves on the stack
    memory.Store32(sp - 8, uint32_t(ctx.lr));
    memory.Store32(sp - 96, sp);
    // Where its data is: 2700 bytes for each
    uint32_t actor = memory.Load32(objects::TlsSlot(ctx, kTlsActors) + kDataOffset) + (ctx.r3.u32 & 0xFFFF) * 2700;
    // The original calls a function for this; other functions of this file need the same
    ActorPendingRecordReset(memory, actor);
    return 1u;
})

// Begins to stand guard, and lets a flood combat form decide at random between two ways.
//   In:  r3 actor; r4 the behavior's state {+39 which way, +42, +44 the firing position before}
//   Out: r3 = 1
// (name from the game's own list of behaviors: "guard")
H3_REPLACE_STORES(82536800, behavior_guard_begin, {
    if (ppc::FlushModeOn())
        return std::nullopt;
    uint32_t out = ctx.r4.u32, index = ctx.r3.u32 & 0xFFFF, sp = ctx.r1.u32, frame = sp - 128;
    StoreOverlay memory(stores);
    SaveGprLr(memory, ctx, 28);
    memory.Store32(frame, sp);
    // Find the record of the actor (2,700 bytes each)
    uint32_t actors = objects::TlsSlot(ctx, kTlsActors);
    uint32_t actor = memory.Load32(actors + kDataOffset) + index * 2700;
    // Copy two short numbers of the actor into the record, and turn off one of its flags
    memory.Store16(out + 44, memory.Load16(actor + 1488));
    memory.Store16(out + 46, memory.Load16(actor + 1490));
    memory.Store8(actor + 1445, 0);
    ActorPendingRecordReset(memory, memory.Load32(actors + kDataOffset) + index * 2700);
    memory.Store16(out + 42, 0);
    uint8_t choice = 0;
    // Only this kind of actor
    if (memory.Load16(actor + 4) == 7)
    {
        // The game's random step. The upper half is the number, 0 to 65535; make it 0 to 1. Above a half is "yes"
        uint32_t seedAddress = objects::TlsSlot(ctx, kTlsRandomSeed);
        uint32_t seed = memory.Load32(seedAddress) * 0x0019660Du + 0x3C6EF35Fu;
        uint32_t high = seed >> 16;
        memory.Store32(seedAddress, seed);
        // The original turns the number into a float on the stack
        memory.Store32(frame + 80, 0);
        memory.Store32(frame + 84, high);
        double value = Single(double(int64_t(high)));
        value = Single(value * Real(kRealInverse65535));
        if (value > Real(kRealHalf))
            choice = 1;
    }
    memory.Store8(out + 39, choice);
    return 1u;
})

// Makes a point in the map of ways the destination.
//   In:  r3 destination; r4 point {place, reference frame}; r5 its sector {part of the level, number}
//   Out: r3 = 1, or 0 when there is no such sector now
// (name unconfirmed)
H3_REPLACE_STORES(82515190, path_point_record_initialize, {
    constexpr uint32_t kScenario = 0x827CFF08;  // the level's definition (the "scenario")
    constexpr uint32_t kTagTable = 0x827CFF0C;  // the tag table: 8 bytes for each definition, +4 where it is
    constexpr uint32_t kActiveBsps = 0x828A1ECC;  // which parts of the level are loaded: a bit for each
    uint32_t out = ctx.r3.u32, point = ctx.r4.u32, reference = ctx.r5.u32, sp = ctx.r1.u32, frame = sp - 128;
    StoreOverlay memory(stores);
    SaveGprLr(memory, ctx, 28);
    memory.Store32(frame, sp);
    Record96Initialize(memory, out);
    // Is that part of the level loaded, has it a map of ways, and is the sector in it?
    auto valid = [&]() {
        // The reference is {which part of the level, which sector}
        int32_t index = int16_t(memory.Load16(reference + 0));
        if (index < 0)
            return false;
        uint32_t scenario = memory.Load32(kScenario);
        // There are at most 16 parts. This one has to exist...
        if (index >= int32_t(memory.Load32(scenario + 20)) || uint32_t(index) > 15)
            return false;
        // ...and to be loaded now
        if (((1u << index) & memory.Load32(kActiveBsps)) == 0)
            return false;
        // Find that part's definition, and its map of ways for the AI
        uint32_t entry = memory.Load32(scenario + 24) + uint32_t(index) * 108;
        uint32_t tag = memory.Load32(memory.Load32(kTagTable) + ((memory.Load32(entry + 12) << 3) & 0x0007FFF8) + 4);
        if (int32_t(memory.Load32(tag + 240)) <= 0)
            return false;
        uint32_t block = memory.Load32(tag + 244);
        if (block == 0)
            return false;
        // Is the sector's number small enough?
        return int32_t(memory.Load16(reference + 2)) < int32_t(memory.Load32(block + 0));
    };
    // No: there is no goal
    if (!valid())
        return 0u;
    // Kind 1: a point in the level. Copy the point, and then where it is
    memory.Store16(out + 0, 1);
    for (uint32_t o = 0; o < 16; o += 4)
        memory.Store32(out + 4 + o, memory.Load32(point + o));
    uint16_t high = memory.Load16(reference + 0);
    memory.Store16(out + 20, high);
    uint16_t low = memory.Load16(reference + 2);
    memory.Store16(out + 22, low);
    // destination_initialize stored a word at +20: record the two halves as that word (GuestStores::Match pairs
    // same-size stores only). The same again as one word, so that both versions can be compared
    memory.Store32(out + 20, uint32_t(memory.Load16(out + 20)) << 16 | memory.Load16(out + 22));
    return 1u;
})

// Makes a point in the world the destination.
//   In:  r3 destination; r4 point {place, reference frame}
//   Out: r3 = 1
// (name unconfirmed)
H3_REPLACE_STORES(82515218, destination_record_set_point, {
    uint32_t record = ctx.r3.u32, sp = ctx.r1.u32;
    StoreOverlay memory(stores);
    // What the original leaves on the stack
    stores.Store64(sp - 24, ctx.r30.u64);
    stores.Store64(sp - 16, ctx.r31.u64);
    memory.Store32(sp - 8, uint32_t(ctx.lr));
    memory.Store32(sp - 112, sp);
    // First all the usual values, then what is special: kind 2 is a point in the world
    Record96Initialize(memory, record);
    memory.Store16(record, 2);
    // The point, and what it is on
    for (uint32_t i = 0; i < 16; i += 4)
        memory.Store32(record + 4 + i, memory.Load32(ctx.r4.u32 + i));
    // It belongs to nothing else
    memory.Store32(record + 20, 0xFFFFFFFF);
    return 1;
})

// Begins to go somewhere: forgets the old way first.
//   In:  r3 actor; r4 the behavior's state {+12 in which way it is told where to go}
//   Out: r3 = 1 when +12 is 1 (it has a place), else 0
// (name from the game's own list of behaviors: "go_to")
H3_REPLACE_STORES(8252AC18, behavior_go_to_begin, {
    uint32_t sp = ctx.r1.u32;
    StoreOverlay memory(stores);
    // What the original leaves on its stack
    stores.Store64(sp - 16, ctx.r31.u64);
    memory.Store32(sp - 8, uint32_t(ctx.lr));
    memory.Store32(sp - 96, sp);
    uint32_t actor = objects::Load32(objects::TlsSlot(ctx, 92) + 68) + (ctx.r3.u32 & 0xFFFF) * 2700;
    // No way to go, and no destination
    memory.Store8(actor + 1836, 0);
    memory.Store32(actor + 1892, 0xFFFFFFFF);
    for (uint32_t offset : { 1896u, 2012u, 2014u, 1828u })
        memory.Store16(actor + offset, 0);
    Record96Initialize(memory, actor + 1724);
    return int8_t(memory.Load8(ctx.r4.u32 + 12)) == 1 ? 1u : 0u;
})
