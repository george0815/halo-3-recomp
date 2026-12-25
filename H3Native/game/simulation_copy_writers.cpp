// Functions that copy whole records with the game's own function for copying memory: into tables, or into what is given back.
//
// These versions keep what they want to change in "stores", and it is written at the end.
// H3Native/README.md explains how to read these functions; names are guesses.

#include "cseries/guest_memcpy.h"
#include "cseries/ppc_float.h"
#include "cseries/store_overlay.h"
#include "objects/object_reads.h"
#include "replace.h"
#include "types/behavior_names.h"

#include <cmath>
#include <cstdint>
#include <optional>

namespace
{
    namespace behaviors = h3::native::behaviors;  // the numbers of what AI characters do
    namespace objects = h3::native::objects;
    using h3::native::GuestStores;
    using h3::native::cseries::Memcpy;
    using h3::native::cseries::StoreOverlay;
    namespace ppc = h3::native::cseries::ppc;
    using objects::FloatRegisterBits;
    using objects::Single;
    using objects::SingleBits;

    constexpr uint32_t kGameTime = 188;   // TLS 188: +12 game time
    constexpr uint32_t kDataOffset = 68;  // data array: the elements
    constexpr uint32_t kSources = 136;    // TLS 136: a data array (+36 element size, +56 limit, +68 elements)
    constexpr uint32_t kPoints = 236;     // TLS 236: 64-byte elements (+8 next, +12 the 52-byte copy)

    constexpr uint32_t kTagTable = 0x827CFF0C;  // the tag table: 8 bytes for each definition, +4 where it is
    constexpr uint32_t kRealZero = 0x8202251C;  // 0.0
    constexpr uint32_t kRealOne = 0x820221FC;  // 1.0
    constexpr uint32_t kRealPlaneEpsilon = 0x8200215C;  // 0.000244 (1 / 4096)
    // More than this can't be right: then the original function handles it
    constexpr int32_t kMaxPointLists = 4096;
    constexpr uint32_t kMaxPointSteps = 0x10000;

    // Where in the owner these tables are
    constexpr uint32_t kLookupTable = 0x2ACB4;
    constexpr uint32_t kReferenceIndex = 0xAC2F;  // ori 44079
    constexpr uint32_t kReferenceArray = 0x2B0D0;  // counted from the owner

    uint32_t Tls(const PPCContext& ctx, uint32_t slot) { return objects::TlsSlot(ctx, slot); }

    // What the original function leaves on the stack: its registers from "first" on, and the return address
    void SaveGprLr(GuestStores& stores, const PPCContext& ctx, int first)
    {
        const PPCRegister* registers[] = { &ctx.r14, &ctx.r15, &ctx.r16, &ctx.r17, &ctx.r18, &ctx.r19, &ctx.r20, &ctx.r21,
            &ctx.r22, &ctx.r23, &ctx.r24, &ctx.r25, &ctx.r26, &ctx.r27, &ctx.r28, &ctx.r29, &ctx.r30, &ctx.r31 };
        for (int n = first; n <= 31; n++)
            stores.Store64(ctx.r1.u32 - 8 * uint32_t(33 - n), registers[n - 14]->u64);
        stores.Store32(ctx.r1.u32 - 8, uint32_t(ctx.lr));
    }

    // Takes room on the stack: at the new top it notes where the old one was
    uint32_t PushFrame(GuestStores& stores, const PPCContext& ctx, uint32_t size)
    {
        stores.Store32(ctx.r1.u32 - size, ctx.r1.u32);
        return ctx.r1.u32 - size;
    }
}

// Works out how each part of an object looks: the model has its own numbers for "damaged", "without a helmet" and
// so on.
//   In:  r3 where to put it {+0 model, +4 one byte for each part, +20 NONE}; r4 model's table, or 0; r5 model; r6 how
//        it should look, one byte for each part, or 0
//   Out: r3 is what the original leaves there
// (name unconfirmed)
H3_REPLACE_STORES(8209F8F0, mapped_bytes_set, {
    uint32_t out = ctx.r3.u32, map = ctx.r4.u32, key = ctx.r5.u32, source = ctx.r6.u32;
    StoreOverlay memory(stores);
    bool bytes = source != 0 && map != 0;
    // Later single bytes are written over it. So that both versions can be compared, write bytes from the beginning
    auto storeWord = [&](uint32_t address, uint32_t value) {
        if (!bytes)
            memory.Store32(address, value);
        else
            for (uint32_t i = 0; i < 4; i++)
                memory.Store8(address + i, uint8_t(value >> (24 - 8 * i)));
    };
    storeWord(out + 0, key);
    storeWord(out + 20, 0xFFFFFFFF);
    // As it usually looks
    if (source == 0)
    {
        for (uint32_t offset = 4; offset <= 16; offset += 4)
            memory.Store32(out + offset, 0);
        return out;
    }
    // No table: the numbers are the same
    if (map == 0)
    {
        if (!Memcpy(memory, ctx.r1.u32, ctx.r3.u64 + 4, source, 16))
            return std::nullopt;
        return out + 4;
    }
    // 16 parts at most
    int32_t count = int32_t(memory.Load32(map + 160));
    if (count > 16)
        count = 16;
    // -1 in every place: nothing chosen
    for (uint32_t offset = 4; offset <= 16; offset += 4)
        storeWord(out + offset, 0xFFFFFFFF);
    if (count <= 0)
        return out;
    uint32_t entry = memory.Load32(map + 164) + 4;
    // Each part says where its choice goes; one that isn't valid is left out
    for (int32_t i = 0; i < count; i++, entry += 20)
    {
        int32_t slot = int8_t(memory.Load8(entry));
        int32_t value = int8_t(memory.Load8(source + uint32_t(i)));
        if (slot == -1 || value < 0 || value >= int32_t(memory.Load32(entry + 4)))
            continue;
        // The table says which look it is for the model
        uint8_t mapped = memory.Load8((uint32_t(value) << 3) + memory.Load32(entry + 8) + 5);
        if (mapped == 255)
            continue;
        memory.Store8(uint32_t(slot) + out + 4, mapped);
    }
    return out;
})

// Notes something about a player or object in a table with 20 places: over the old one, or in place of the oldest.
//   In:  r3 table (112 bytes each: +0 for whom, +44 in use, +48 when); r4 record (44 bytes)
//   Out: r3 is what the original leaves there
// (name unconfirmed)
H3_REPLACE_STORES(82133240, keyed_record_store, {
    uint32_t table = ctx.r3.u32, source = ctx.r4.u32;
    SaveGprLr(stores, ctx, 29);
    uint32_t sp = PushFrame(stores, ctx, 112);
    StoreOverlay memory(stores);
    uint32_t time = Tls(ctx, kGameTime);
    auto slotRegister = [&](int32_t index) { return ctx.r3.u64 + uint64_t(int64_t(index) * 112); };
    for (int32_t i = 0; i < 20; i++)
    {
        uint32_t slot = table + uint32_t(i) * 112;
        // There is one for the same: write over it
        if (memory.Load8(slot + 44) != 0 && memory.Load32(slot) == memory.Load32(source))
        {
            if (!Memcpy(memory, sp, slotRegister(i), source, 44))
                return std::nullopt;
            memory.Store32(slot + 48, memory.Load32(time + 12));
            return slot;
        }
    }
    // Else take the first free place, or the oldest
    int32_t oldest = -1, chosen = -1;
    int32_t best = int32_t(memory.Load32(time + 12));
    for (int32_t i = 0; i < 20; i++)
    {
        uint32_t slot = table + uint32_t(i) * 112;
        // Free: take it
        if (memory.Load8(slot + 44) == 0)
        {
            chosen = i;
            break;
        }
        // Used: is it the oldest so far?
        int32_t stamp = int32_t(memory.Load32(slot + 48));
        if (stamp < best)
        {
            best = stamp;
            oldest = i;
        }
    }
    if (chosen < 0)
    {
        chosen = oldest;
        // That one was picked out as something special: not any more
        if (chosen == int32_t(memory.Load32(table + 2288)))
        {
            memory.Store32(table + 2240, 0xFFFFFFFF);
            memory.Store32(table + 2288, 0xFFFFFFFF);
        }
    }
    // Copy the caller's 44 bytes into the place that was chosen, and mark it as used, with the time
    uint64_t slotValue = slotRegister(chosen);
    uint32_t slot = uint32_t(slotValue);
    if (!Memcpy(memory, sp, slotValue, source, 44))
        return std::nullopt;
    memory.Store32(slot + 100, 0xFFFFFFFF);
    memory.Store8(slot + 44, 1);
    memory.Store32(slot + 104, 0);
    memory.Store32(slot + 48, memory.Load32(time + 12));
    return slot;
})

namespace
{
    // An entry of a table that is in three parts, or 0: the number says how far, over all three
    uint32_t TableElement(const StoreOverlay& memory, uint32_t table, uint32_t key)
    {
        // The table has three parts, one after the other: the level's own, and two more from other files
        int32_t index = int32_t(key & 0xFFFF);
        uint32_t first = memory.Load32(table);
        int32_t firstCount = int32_t(memory.Load32(first + 8));
        if (index < firstCount)
            return uint32_t(index) * 88 + memory.Load32(first + 12);
        // Is it in the second part?
        uint32_t second = memory.Load32(memory.Load32(table + 4));
        int32_t past = index - firstCount;
        if (past >= 0 && past < int32_t(memory.Load32(second + 60)))
            return ((key - uint32_t(firstCount)) & 0xFFFF) * 88 + memory.Load32(second + 68);
        // Or in the third?
        uint32_t skipped = memory.Load32(second + 32);
        int32_t third = index - int32_t(skipped + uint32_t(firstCount));
        if (third < 0)
            return 0;
        uint32_t last = memory.Load32(memory.Load32(table + 8));
        if (third >= int32_t(memory.Load32(last + 60)))
            return 0;
        return ((key - skipped - uint32_t(firstCount)) & 0xFFFF) * 88 + memory.Load32(last + 68);
    }
}

// Gives where a part of a tag's data (a "resource") is in the level's file, and how to check it.
//   In:  r3 the file; r4 which part; r5 where to put it
//   Out: r3 = 1
// (name unconfirmed)
H3_REPLACE_STORES(82141B80, definition_summary_get, {
    uint32_t owner = ctx.r3.u32, key = ctx.r4.u32, out = ctx.r5.u32;
    SaveGprLr(stores, ctx, 29);
    uint32_t sp = PushFrame(stores, ctx, 112);
    StoreOverlay memory(stores);
    uint32_t element = TableElement(memory, memory.Load32(owner + 4), key);
    memory.Store32(out + 0, 0);
    memory.Store32(out + 4, memory.Load32(element + 12));
    // With a checksum of 20 bytes?
    uint8_t flags = memory.Load8(element + 2);
    if ((flags & 0x20) != 0 || (flags & 1) != 0)
    {
        if (!Memcpy(memory, sp, ctx.r5.u64 + 17, element + 24, 20))
            return std::nullopt;
        memory.Store8(out + 16, 1);
    }
    else
        memory.Store8(out + 16, 0);
    // How is it packed? By a number, or by an own definition (the highest bit says which)
    if (memory.Load16(element + 86) == 0xFFFF)
    {
        // By a number: -1 stays -1
        memory.Store32(out + 8, memory.Load32(element + 16));
        int32_t value = int8_t(memory.Load8(element + 3));
        memory.Store32(out + 12, value == -1 ? 0xFFFFFFFF : uint32_t(value) & 0x7FFFFFFF);
        return 1;
    }
    // By an own definition: a list with 16 bytes for each
    uint32_t list = memory.Load32(memory.Load32(memory.Load32(owner + 4)) + 4);
    int32_t index = int16_t(memory.Load16(element + 86));
    memory.Store32(out + 8, memory.Load32((uint32_t(index) << 4) + list));
    memory.Store32(out + 12, uint32_t(int16_t(memory.Load16(element + 86))) | 0x80000000);
    return 1;
})

// Gives in which file and where in it a part of a tag's data is.
//   In:  r3 the files that are open; r4 which part; r5 where to put it {file, place, size}
//   Out: r3 = 1
// (name unconfirmed)
H3_REPLACE_STORES(821019E0, definition_reference_get, {
    uint32_t owner = ctx.r3.u32, out = ctx.r5.u32;
    stores.Store32(ctx.r1.u32 - 8, uint32_t(ctx.lr));
    PushFrame(stores, ctx, 96);
    StoreOverlay memory(stores);
    // Look the part up in the table: {.., +4 in which file, +8 where in it, +12 how large}
    uint32_t element = TableElement(memory, memory.Load32(owner + kLookupTable), ctx.r4.u32);
    uint32_t base = owner - 20;
    auto item = [&]() {
        // -1 is the level's own file, -2 a special one, the others are shared between levels
        int32_t v = int16_t(memory.Load16(element + 4));
        uint32_t word;
        if (v == -2 || v == 3)
            word = memory.Load32(base + 80);
        else
            word = memory.Load32(base + ((uint32_t(v == -1 ? 0 : v + 1) + kReferenceIndex) << 2));
        return memory.Load32(memory.Load32(base + kReferenceArray) + 68) + (word & 0xFFFF) * 28;
    };
    // Now give out the three numbers: where the file is, the place in it, and the size
    memory.Store32(out + 0, memory.Load32(item() + 12));
    uint32_t second = item();
    uint32_t offset = memory.Load32(element + 8);
    memory.Store32(out + 4, memory.Load32(second + 20) + offset);
    memory.Store32(out + 8, memory.Load32(element + 12));
    return 1;
})

// Notes for the physics that two things touch each other, unless it is known already. 128 at most.
//   In:  r3 table {+8 how many, from +12: 124 bytes each}; r4 with what; r5 record (48 bytes)
//   Out: r3 = 1 when it is new, else 0
// (name unconfirmed)
H3_REPLACE_STORES(8222E550, keyed_table_append, {
    uint32_t table = ctx.r3.u32, key = ctx.r4.u32, value = ctx.r5.u32;
    stores.Store32(ctx.r1.u32 - 8, uint32_t(ctx.lr));
    uint32_t sp = PushFrame(stores, ctx, 96);
    StoreOverlay memory(stores);
    uint32_t count = memory.Load32(table + 8);
    // The table is full
    if (count >= 128)
        return 0;
    // Is this one in there already? The first and the third word together say which contact it is
    for (uint32_t i = 0; i < count; i++)
    {
        uint32_t entry = table + 16 + i * 124;
        if (memory.Load32(entry + 8) == memory.Load32(value + 8) && memory.Load32(entry) == memory.Load32(value))
            return 0;
    }
    // A new one at the end: what it touches, and then the record
    uint64_t entry = uint64_t(count) * 124 + ctx.r3.u64 + 12;
    memory.Store32(table + 8, count + 1);
    memory.Store32(uint32_t(entry), key);
    if (!Memcpy(memory, sp, entry + 4, value, 48))
        return std::nullopt;
    return 1;
})

// Moves an effect that is already there: new place, speed and strength.
//   In:  r3 effect; r6 matrix, or 0; r7 speed, or 0; r8 two more numbers, or 0; r9 plane it must stay in front of, or
//        0; f1 and f2 how strong
//   Out: r3 = 1, or 0 when the effect is gone
// (name unconfirmed)
H3_REPLACE_STORES(8223B1E0, source_points_update, {
    if (ppc::FlushModeOn())
        return std::nullopt;
    uint32_t handle = ctx.r3.u32, point = ctx.r7.u32, pair = ctx.r8.u32, plane = ctx.r9.u32;
    uint32_t sp = ctx.r1.u32;
    SaveGprLr(stores, ctx, 24);
    // What the original function leaves on the stack
    stores.Store64(sp - 96, ctx.f29.u64);
    stores.Store64(sp - 88, ctx.f30.u64);
    stores.Store64(sp - 80, ctx.f31.u64);
    sp = PushFrame(stores, ctx, 176);
    StoreOverlay memory(stores);
    uint32_t source = 0;
    // Find the element; the handle's upper half has to be the same as in it, or it is gone
    if (handle != 0xFFFFFFFF)
    {
        uint32_t header = Tls(ctx, kSources);
        int32_t index = int32_t(handle & 0xFFFF);
        if (index < int32_t(memory.Load32(header + 56)))
        {
            uint32_t element = memory.Load32(header + 36) * uint32_t(index) + memory.Load32(header + 68);
            // The upper half of the handle has to be the element's number (salt), or it is an old handle
            int32_t salt = int16_t(memory.Load16(element));
            if (salt != 0 && salt == (int32_t(handle) >> 16))
                source = element;
        }
    }
    // It doesn't exist any more
    if (source == 0)
        return 0;
    // The definition of what it plays
    uint32_t tag = memory.Load32(((memory.Load32(source + 8) << 3) & 0x0007FFF8) + memory.Load32(kTagTable) + 4);
    // Note that it was changed, unless flag 32 is on
    if (((memory.Load32(source + 4) >> 5) & 1) == 0)
        memory.Store32(source + 4, memory.Load32(source + 4) | 512);
    // The new place, if the caller gives one
    if (point != 0)
        for (uint32_t o = 0; o < 12; o += 4)
            memory.Store32(source + 36 + o, memory.Load32(point + o));
    // Two more numbers that belong together, if there are any
    if (pair != 0)
    {
        uint32_t a = memory.Load32(pair), b = memory.Load32(pair + 4);
        memory.Store32(source + 84, a);
        memory.Store32(source + 88, b);
    }
    // And two that are always set
    memory.Store32(source + 76, SingleBits(ctx.f1.f64));
    memory.Store32(source + 80, SingleBits(ctx.f2.f64));
    // Without a shape to follow, that is all
    uint32_t templ = ctx.r6.u32;
    if (templ == 0)
        return 1;
    auto real = [&](uint32_t address) { return double(memory.LoadFloat(address)); };
    uint32_t oneBits = FloatRegisterBits(memory.Load32(kRealOne));
    double epsilon = real(kRealPlaneEpsilon), zero = real(kRealZero);
    uint32_t steps = 0;
    // Go through the lists of points
    for (int32_t list = 0; list < int32_t(memory.Load32(tag + 32)); list++)
    {
        if (list >= kMaxPointLists)
            return std::nullopt;
        // Each place of the definition has a chain of places in the world
        uint32_t next = memory.Load32(source + 92 + 4 * uint32_t(list));
        while (next != 0xFFFFFFFF)
        {
            if (++steps > kMaxPointSteps)
                return std::nullopt;
            uint32_t elements = memory.Load32(Tls(ctx, kPoints) + kDataOffset);
            uint32_t offset = (next << 6) & 0x003FFFC0;
            uint32_t at = elements + offset;
            if ((at & 3) != 0)
                return std::nullopt;
            // Take over the matrix, but always with the size 1
            if (!Memcpy(memory, sp, uint64_t(elements) + offset + 12, templ, 52))
                return std::nullopt;
            next = memory.Load32(at + 8);
            memory.Store32(at + 12, oneBits);
            if (plane == 0)
                continue;
            double nx = real(plane + 0), ny = real(plane + 4), nz = real(plane + 8), d = real(plane + 12);
            double px = real(at + 52), py = real(at + 56), pz = real(at + 60);
            if (std::isnan(nx) || std::isnan(ny) || std::isnan(nz) || std::isnan(d) || std::isnan(px) || std::isnan(py) || std::isnan(pz))
                return std::nullopt;
            // How far before the plane is it?
            double distance = Single(pz * nz);
            distance = Single(py * ny + distance);
            distance = Single(px * nx + distance);
            distance = Single(distance - d);
            if (std::isnan(distance))
                return std::nullopt;
            if (!(distance < epsilon))
                continue;
            // Behind it: move it straight to the plane...
            // How far to the plane? The length of its direction, squared, comes first: x*x + y*y + z*z
            double length = Single(nz * nz);
            length = Single(ny * ny + length);
            length = Single(nx * nx + length);
            if (std::isnan(length))
                return std::nullopt;
            double t = zero;
            if (!(length == zero))
            {
                // Then the point times the direction, less the plane's own distance, divided by that length
                double again = Single(pz * nz);
                again = Single(py * ny + again);
                again = Single(nx * px + again);
                again = Single(again - d);
                t = ppc::Neg(Single(again / length));
            }
            if (std::isnan(t))
                return std::nullopt;
            for (uint32_t axis = 0; axis < 3; axis++)
            {
                double normal = axis == 0 ? nx : real(plane + 4 * axis);  // y / z re-read after the stores
                double moved = Single(normal * t + real(at + 52 + 4 * axis));
                if (std::isnan(moved))
                    return std::nullopt;
                memory.Store32(at + 52 + 4 * axis, SingleBits(moved));
            }
            for (uint32_t axis = 0; axis < 3; axis++)
            {
                // ... and a tiny bit before it
                double pushed = Single(real(plane + 4 * axis) * epsilon + real(at + 52 + 4 * axis));
                if (std::isnan(pushed))
                    return std::nullopt;
                memory.Store32(at + 52 + 4 * axis, SingleBits(pushed));
            }
        }
    }
    return 1;
})

namespace
{
    constexpr uint32_t kActors = 92;  // TLS 92: actors (2700 bytes)
    constexpr uint32_t kTimerKey = 0x8272DFB4;  // "no behavior"
    constexpr uint32_t kTimerGlobals = 0x8272D358;  // the table of the AI's behaviors, 12 bytes for each: +0 where its description is
    constexpr uint32_t kTimerMask = 0x82897E68;  // which behaviors are allowed: a bit for each
    constexpr uint32_t kTimerFlags = 0x8315FBB4;  // which behaviors are switched on: 32 in each word
}

// Whether an actor stays in cover, or looks out of it for a moment.
//   In:  r3 actor; r4 the behavior's state {+36 flags: 8 it is time, 4 it may look out}; r5 where the next one's state goes
//        (60 bytes)
//   Out: r3 = 68 (cover_peek), -2 (go on) or -1 (over)
// (name from the game's own list of behaviors: "cover")
H3_REPLACE_STORES(820CAD60, behavior_cover_check, {
    uint32_t handle = ctx.r3.u32, source = ctx.r4.u32;
    SaveGprLr(stores, ctx, 29);
    uint32_t sp = PushFrame(stores, ctx, 112);
    StoreOverlay memory(stores);
    if ((memory.Load16(source + 36) & 0x8) == 0)
        return 0xFFFFFFFEu;
    uint32_t key = memory.Load32(kTimerKey);
    memory.Store32(memory.Load32(kTimerGlobals + 804) + 8, key);
    // Is it about to come out together with others (79, group_emerge)? An actor remembers up to four such orders, each
    // with an end
    bool timed = false;
    uint32_t actor = memory.Load32(Tls(ctx, kActors) + kDataOffset) + (handle & 0xFFFF) * 2700;
    for (uint32_t i = 0; i < 4 && !timed; i++)
    {
        uint32_t timer = actor + i * 16;
        if (int16_t(memory.Load16(timer + 648)) == int32_t(behaviors::kGroupEmerge) &&
            int32_t(memory.Load32(timer + 660)) > int32_t(memory.Load32(Tls(ctx, kGameTime) + 12)))
            timed = true;
    }
    // If not: may it look out, and is cover_peek (entry 68) allowed and switched on?
    bool copy = false;
    if (!timed && (memory.Load16(source + 36) & 0x4) != 0)
    {
        uint32_t other = memory.Load32(kTimerGlobals + 816);
        uint32_t mask = memory.Load32(kTimerMask);
        if (memory.Load32(other + 8) != key && (memory.Load32(other + 4) & mask) == mask &&
            ((memory.Load32(kTimerFlags + 8) >> 4) & 1) != 0)
            copy = true;
    }
    // The next one begins with the same state. Flag 64 says that it looks out
    if (copy)
    {
        if (!Memcpy(memory, sp, ctx.r5.u64, source, 60))
            return std::nullopt;
        memory.Store16(source + 36, uint16_t(memory.Load16(source + 36) | 64));
        return behaviors::kCoverPeek;
    }
    memory.Store16(source + 36, uint16_t(memory.Load16(source + 36) & 0xFFBF));
    return 0xFFFFFFFFu;
})
