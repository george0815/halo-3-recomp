// Functions of the AI that look for what is near, sort, and remember.
//
// Actors are the AI's soldiers (2700 bytes each), prop references what an actor knows about somebody (60 bytes), clumps
// groups of actors who fight together (264 bytes).
//
// These versions keep what they want to change in "stores", and it is written at the end.
// H3Native/README.md explains how to read these functions; names are guesses.

#include "cseries/ppc_float.h"
#include "cseries/store_overlay.h"
#include "objects/object_reads.h"
#include "replace.h"

#include <cmath>
#include <cstdint>
#include <cstring>
#include <optional>

namespace
{
    namespace objects = h3::native::objects;
    namespace ppc = h3::native::cseries::ppc;
    using h3::native::GuestStores;
    using h3::native::cseries::StoreOverlay;
    using objects::FloatRegisterBits;
    using objects::Single;
    using objects::SingleBits;

    constexpr uint32_t kDataOffset = 68;  // data array: the elements
    constexpr uint32_t kActors = 92, kActorBytes = 2700;
    constexpr uint32_t kPropReferences = 104, kPropReferenceBytes = 60;
    constexpr uint32_t kClumps = 160, kClumpBytes = 264;
    constexpr uint32_t kObjects = 168;
    constexpr uint32_t kMaximumSteps = 1u << 16;

    constexpr uint32_t kRealZero = 0x8202251C;  // 0.0
    constexpr uint32_t kRealEpsilon = 0x8202490C;  // 0.0001
    constexpr uint32_t kRealMinusOne = 0x82032938;  // -1.0
    constexpr uint32_t kRealThousandth = 0x8203AA78;  // 0.001
    constexpr uint32_t kVectorUp = 0x8203AAE4;  // (0, 0, 1): up
    constexpr uint32_t kVectorZero = 0x8203AA90;  // (0, 0, 0)
    constexpr uint32_t kFiringDefaultHalf = 0x82A430D4;  // what is taken when nobody says
    constexpr uint32_t kGroupKeys = 0x820231A8;  // 35 numbers, one for each group
    constexpr uint32_t kGroupRows = 0x82023238;  // for each group a line of ten numbers of entries
    constexpr uint32_t kGroupEntries = 0x820239E0;  // a table with 20 bytes for each entry
    constexpr uint32_t kGroupCounts = 0x82897E20;  // how many entries each line of the table has
    constexpr int32_t kGroupCount = 35, kGroupRowCapacity = 10;

    uint32_t Tls(const PPCContext& ctx, uint32_t slot) { return objects::TlsSlot(ctx, slot); }
    // An element of one of the game's tables: which slot has the table, which element, and how large each one is
    uint32_t Element(const PPCContext& ctx, uint32_t slot, uint32_t index, uint32_t bytes)
    {
        return objects::Load32(Tls(ctx, slot) + kDataOffset) + (index & 0xFFFF) * bytes;
    }
    double Real(const StoreOverlay& memory, uint32_t address) { return double(memory.LoadFloat(address)); }
    // Reads a float from the game's memory
    double Real(uint32_t address) { return double(objects::LoadFloat(address)); }
    float FloatFromBits(uint32_t bits)
    {
        float value;
        std::memcpy(&value, &bits, sizeof(value));
        return value;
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
}

// Finds all objects an actor knows of that are near a point; 16 at most.
//   In:  r3 actor; r4 point; r6 where to put them; f1 how near
//   Out: r3 = how many
// (name unconfirmed)
H3_REPLACE_STORES(82505670, prop_references_in_range, {
    if (ppc::FlushModeOn())
        return std::nullopt;
    uint32_t sp = ctx.r1.u32, point = ctx.r4.u32, out = ctx.r6.u32;
    StoreOverlay memory(stores);
    uint32_t actor = Element(ctx, kActors, ctx.r3.u32, kActorBytes);
    uint32_t link = memory.Load32(actor + 100);
    int32_t count = 0;
    for (uint32_t steps = 0;; steps++)
    {
        // What an actor knows forms a list. That was the last one
        if (link == 0xFFFFFFFF)
            return uint32_t(count);
        if (steps > kMaximumSteps)
            return std::nullopt;
        uint32_t reference = memory.Load32(Tls(ctx, kPropReferences) + kDataOffset) + (link & 0xFFFF) * kPropReferenceBytes;
        uint8_t kind = memory.Load8(reference + 2);
        link = memory.Load32(reference + 36);
        // Only those of a certain kind
        if (kind == 1)
        {
            uint32_t handle = memory.Load32(reference + 16);
            double px = Real(memory, point + 0), pz = Real(memory, point + 8), py = Real(memory, point + 4);
            uint32_t header = memory.Load32(Tls(ctx, kObjects) + kDataOffset) + ((handle << 4) & 0x000FFFF0);
            uint32_t object = memory.Load32(header + 12);
            // An object has a size, too: its radius counts
            double limit = Single(Real(memory, object + 44) + ctx.f1.f64);
            uint32_t x = memory.Load32(object + 32);
            // The original leaves the point on the stack; so do we
            stores.Store32(sp - 16, x);
            // By Pythagoras. Compare the squares: that saves a square root
            double dx = Single(double(FloatFromBits(x)) - px);
            limit = Single(limit * limit);
            uint32_t z = memory.Load32(object + 40);
            stores.Store32(sp - 8, z);
            double dz = Single(double(FloatFromBits(z)) - pz);
            uint32_t y = memory.Load32(object + 36);
            stores.Store32(sp - 12, y);
            double dy = Single(double(FloatFromBits(y)) - py);
            // The squares of the three parts, added up
            dz = Single(dz * dz);
            double d = Single(dx * dx + dz);
            d = Single(dy * dy + d);
            // Near enough: write it into the caller's list
            if (!(d > limit))
            {
                memory.Store32(out + uint32_t(count) * 4, handle);
                count = int16_t(count + 1);
            }
        }
        // The list is full: 16 is the most
        if (!(int16_t(count) < 16))
            return uint32_t(count);
    }
})

// Lets an actor remember a wish or an order with how important it is and until when; five at most.
//   In:  r3 actor {+776 five places, +816 one bit for each kind}; r4 which one; r5 how important; r6 until when
//   Out: r3 = 1 when it was noted, else 0
// (name unconfirmed)
H3_REPLACE_STORES(820B4F70, actor_key_slot_set, {
    // What the original function leaves on the stack
    SaveGprLr(stores, ctx, 29);
    uint32_t key = ctx.r4.u32, value = ctx.r5.u32, limit = ctx.r6.u32;
    StoreOverlay memory(stores);
    uint32_t actor = Element(ctx, kActors, ctx.r3.u32, kActorBytes);
    auto slotAt = [&](int32_t i) { return actor + uint32_t(97 + i) * 8; };
    int32_t pick = -1;
    uint32_t lowest = limit;  // r31 (low half compared)
    for (int32_t i = 0; i < 5; i++)
    {
        uint32_t slot = slotAt(i);
        uint32_t word = memory.Load32(slot);
        // A free place
        if (word == 0xFFFFFFFF)
        {
            pick = i;
            break;
        }
        // It is known already: write over it only if it is more important now
        if (key == word)
        {
            if (int16_t(value) <= int16_t(memory.Load16(slot + 4)))
            {
                pick = -1;
                break;
            }
            pick = i;
            uint16_t slotLimit = memory.Load16(slot + 6);
            if (!(int16_t(limit) > int16_t(slotLimit)))
                limit = slotLimit;
            break;
        }
        uint16_t slotLimit = memory.Load16(slot + 6);
        // All are used: the one that ends first has to go
        if (int16_t(slotLimit) < int16_t(lowest))
        {
            lowest = slotLimit;
            pick = i;
        }
    }
    if (pick == -1)
        return 0u;
    uint32_t slot = slotAt(pick);
    uint32_t old = memory.Load32(slot);
    if (old != 0xFFFFFFFF)
    {
        // How the processor shifts: 32 places or more give 0
        uint32_t bit = (old & 0x20) ? 0 : (1u << (old & 0x3F));
        memory.Store32(actor + 816, memory.Load32(actor + 816) & ~bit);
        memory.Store32(slot, 0xFFFFFFFF);
    }
    // The new one takes the place: what, until when, and how much
    memory.Store32(slot, key);
    uint32_t bit = (key & 0x20) ? 0 : (1u << (key & 0x3F));
    memory.Store16(slot + 6, uint16_t(limit));
    memory.Store16(slot + 4, uint16_t(value));
    // And its bit is on, so that one look at the bits tells that it is there
    memory.Store32(actor + 816, bit | memory.Load32(actor + 816));
    return 1u;
})

// Works out the middle of a clump of actors.
//   In:  r3 clump {+4 middle, +16 how many, +32 first actor}
//   Out: r3 as it came
// (name unconfirmed)
H3_REPLACE_STORES(825545D8, clump_member_position_average, {
    if (ppc::FlushModeOn())
        return std::nullopt;
    uint32_t sp = ctx.r1.u32;
    StoreOverlay memory(stores);
    uint32_t clump = Element(ctx, kClumps, ctx.r3.u32, kClumpBytes);
    // Begin at 0
    memory.Store32(clump + 4, objects::Load32(kVectorZero + 0));
    memory.Store32(clump + 8, objects::Load32(kVectorZero + 4));
    memory.Store16(clump + 16, 0);
    memory.Store32(clump + 12, objects::Load32(kVectorZero + 8));
    uint32_t link = memory.Load32(memory.Load32(Tls(ctx, kClumps) + kDataOffset) + (ctx.r3.u32 & 0xFFFF) * kClumpBytes + 32);
    // Very large numbers would become infinite: let the original function handle them
    auto usable = [](uint32_t bits) {
        float value = FloatFromBits(bits);
        return std::isfinite(value) && std::fabs(value) <= 1e30f;
    };
    for (uint32_t steps = 0; link != 0xFFFFFFFF; steps++)
    {
        if (steps > 4096)
            return std::nullopt;
        // Go through the actors; they form a list. Add up where they are
        uint32_t actor = memory.Load32(Tls(ctx, kActors) + kDataOffset) + (link & 0xFFFF) * kActorBytes;
        double sumX = Real(memory, clump + 4);
        // The next one in the list
        link = memory.Load32(actor + 112);
        uint32_t x = memory.Load32(actor + 856), y = memory.Load32(actor + 860), z = memory.Load32(actor + 864);
        // A number isn't valid: let the original function handle it
        if (!usable(x) || !usable(y) || !usable(z) || !usable(memory.Load32(clump + 4)) || !usable(memory.Load32(clump + 8)) ||
            !usable(memory.Load32(clump + 12)))
            return std::nullopt;
        stores.Store32(sp - 16, x);
        stores.Store32(sp - 12, y);
        // Add this one's place, and count it. The numbers also go on the stack, as in the original
        memory.Store32(clump + 4, SingleBits(sumX + double(FloatFromBits(x))));
        memory.Store32(clump + 8, SingleBits(Real(memory, clump + 8) + double(FloatFromBits(y))));
        stores.Store32(sp - 8, z);
        memory.Store32(clump + 12, SingleBits(Real(memory, clump + 12) + double(FloatFromBits(z))));
        memory.Store16(clump + 16, uint16_t(memory.Load16(clump + 16) + 1));
    }
    // Divide by how many there are, and that is the middle. Without any actors there is none
    int16_t count = int16_t(memory.Load16(clump + 16));
    if (count <= 0)
        return ctx.r3.u32;
    stores.Store64(sp - 16, uint64_t(int64_t(count)));
    // And divide by how many
    double scale = Single(ppc::LoadDouble(0x82000C88) / double(int64_t(count)));
    memory.Store32(clump + 4, SingleBits(scale * Real(memory, clump + 4)));
    memory.Store32(clump + 8, SingleBits(Real(memory, clump + 8) * scale));
    memory.Store32(clump + 12, SingleBits(Real(memory, clump + 12) * scale));
    return ctx.r3.u32;
})

// Puts the first element of a "heap" where it belongs. That is a list in which the smallest is always first, and
// which can be kept that way with little work: the search for ways uses it to always go on at the most promising
// place.
//   In:  r3 heap {+88 how far, 56 bytes each, +3632 how many, +3634 order}
//   Out: r3 as it came
// (name unconfirmed)
H3_REPLACE_STORES(82575D28, heap_sift_down, {
    if (ppc::FlushModeOn())
        return std::nullopt;
    uint32_t heap = ctx.r3.u32;
    StoreOverlay memory(stores);
    // The original leaves its registers on the stack; so do we
    stores.Store16(ctx.r1.u32 + 30, uint16_t(ctx.r4.u32));
    if (int16_t(memory.Load16(heap + 3632)) <= 0)
        return heap;
    // Where the number of an entry is in the heap, and how large that entry's key is
    auto slot = [&](int32_t i) { return heap + uint32_t(i + 1817) * 2; };
    auto key = [&](int32_t i) { return Real(memory, heap + uint32_t(int32_t(int16_t(memory.Load16(slot(i)))) * 56) + 88); };
    int32_t current = 0;
    for (uint32_t steps = 0;; steps++)
    {
        if (steps > kMaximumSteps)
            return std::nullopt;
        int32_t count = int16_t(memory.Load16(heap + 3632));
        // Each element has two below it, at twice its place plus 1 and 2
        int32_t left = int16_t(current * 2 + 1), right = int16_t(current * 2 + 2);
        int32_t best = current;
        if (left < count && key(current) > key(left))
            best = left;
        if (right < count && key(best) > key(right))
            best = right;
        // It is smaller than both: done
        if (best == current)
            return heap;
        // Else change places with the smaller one, and go on there
        uint16_t a = memory.Load16(slot(best)), b = memory.Load16(slot(current));
        memory.Store16(slot(best), b);
        memory.Store16(slot(current), a);
        current = best;
    }
})

// Prepares a step of a search for a way: which way to go, and how far at most.
//   In:  r3 search; r4 hit {+0 is there one, +4 how far to keep away, +24 vector}; r5 which step
//   Out: r3 as it came
// (name unconfirmed)
H3_REPLACE_STORES(825799C0, firing_record_reset, {
    if (ppc::FlushModeOn())
        return std::nullopt;
    uint32_t source = ctx.r4.u32;
    uint32_t record = ctx.r3.u32 + ctx.r5.u32 * 236 + 2896;
    StoreOverlay memory(stores);
    uint32_t zeroBits = FloatRegisterBits(objects::Load32(kRealZero));
    // Unless there was a hit: up, and nowhere
    memory.Store32(record + 168, objects::Load32(kVectorUp + 0));
    memory.Store32(record + 172, objects::Load32(kVectorUp + 4));
    memory.Store32(record + 176, objects::Load32(kVectorUp + 8));
    memory.Store32(record + 180, objects::Load32(kVectorZero + 0));
    memory.Store32(record + 184, objects::Load32(kVectorZero + 4));
    memory.Store32(record + 188, objects::Load32(kVectorZero + 8));
    memory.Store16(record + 196, objects::Load16(kFiringDefaultHalf));
    memory.Store32(record + 136, zeroBits);
    // Nothing in the way
    if (memory.Load8(source + 0) == 0)
        return ctx.r3.u32;
    memory.Store16(record + 196, memory.Load16(source + 8));
    double floor = Real(kRealThousandth);
    uint32_t ceilingBits = memory.Load32(record + 140);
    double ceiling = double(FloatFromBits(ceilingBits));
    memory.Store32(record + 168, memory.Load32(source + 24));
    memory.Store32(record + 172, memory.Load32(source + 28));
    memory.Store32(record + 176, memory.Load32(source + 32));
    // Stop before what is in the way, but go a millimeter at least
    double d = Single(ceiling - Real(memory, source + 4));
    double f = d > floor ? d : floor;
    uint32_t result;
    if (!(f < ceiling))
        result = FloatRegisterBits(ceilingBits);
    else
        result = d > floor ? SingleBits(d) : FloatRegisterBits(objects::Load32(kRealThousandth));
    // Now copy what the source says: which object, where, and in which direction
    memory.Store32(record + 136, result);
    memory.Store32(record + 192, 0xFFFFFFFF);
    memory.Store8(record + 112, memory.Load8(source + 48));
    for (uint32_t i = 0; i < 12; i += 4)
        memory.Store32(record + 116 + i, memory.Load32(source + 52 + i));
    // Which object it is
    memory.Store32(record + 128, memory.Load32(source + 40));
    for (uint32_t i = 0; i < 12; i += 4)
        // And how it moves
        memory.Store32(record + 180 + i, memory.Load32(source + 12 + i));
    return ctx.r3.u32;
})

// Finds in which group of behaviors a behavior is, and where in it.
//   In:  r3 behavior; r4 where to put the group, or 0; r5 where to put the place, or 0
//   Out: r3 = 1 or 0
// (name unconfirmed)
H3_REPLACE_STORES(82518B90, group_key_find, {
    // What the original function leaves on the stack
    SaveGprLr(stores, ctx, 23);
    int32_t key = ctx.r3.s32;
    uint32_t outGroup = ctx.r4.u32, outEntry = ctx.r5.u32;
    StoreOverlay memory(stores);
    for (int32_t group = 0; group < kGroupCount; group++)
    {
        // Is it the group itself?
        if (int32_t(memory.Load32(kGroupKeys + uint32_t(group) * 4)) == key)
        {
            // Yes. Tell the caller which, if they want to know
            if (outGroup != 0)
                memory.Store16(outGroup, uint16_t(group));
            if (outEntry != 0)
                memory.Store16(outEntry, 0xFFFF);
            return 1u;
        }
        // No: how many are in it?
        int32_t count = int16_t(memory.Load16(kGroupCounts + uint32_t(group) * 2));
        if (count > kGroupRowCapacity)
            return std::nullopt;
        uint32_t row = kGroupRows + uint32_t(group) * 40;
        for (int32_t i = 0; i < count; i++)
        {
            // Or one in it?
            uint32_t entry = memory.Load32(row + uint32_t(i) * 4);
            if (int32_t(memory.Load32(kGroupEntries + 4 + entry * 20)) != key)
                continue;
            // Found. Say where, if the caller wants to know: which group, and which place in it
            if (outGroup != 0)
                memory.Store16(outGroup, uint16_t(group));
            if (outEntry != 0)
                memory.Store16(outEntry, uint16_t(i));
            return 1u;
        }
    }
    // It is in none of them
    return 0u;
})

// Two walk straight on, seen from above: how near will the first come to the line of the second?
//   In:  r3 and r4 the first: point and direction; r5 and r6 the second; r7 where to put whether they meet ahead; r8
//        and r9 how far each has to go to there
//   Out: f1 = how far they are from each other there
// (name unconfirmed)
H3_REPLACE_STORES_FLOAT(825189B8, segment_closest_approach, {
    if (ppc::FlushModeOn())
        return std::nullopt;
    uint32_t a = ctx.r3.u32, dir = ctx.r4.u32, b = ctx.r5.u32, e = ctx.r6.u32;
    uint32_t outFlag = ctx.r7.u32, outT = ctx.r8.u32, outS = ctx.r9.u32;
    bool nan = false;
    // Make each result a single, and note if one isn't valid
    auto S = [&](double x) {
        double r = Single(x);
        nan |= std::isnan(r);
        return r;
    };
    // The two lines: where each begins, and where it goes. Only x and y count
    double dy = S(Real(dir + 4)), dx = S(Real(dir + 0)), ey = S(Real(e + 4)), ex = S(Real(e + 0));
    double bx = S(Real(b + 0)), ax = S(Real(a + 0)), by = S(Real(b + 4)), ay = S(Real(a + 4));
    // The original leaves its registers on the stack; so do we
    stores.Store64(ctx.r1.u32 - 8, ctx.f31.u64);
    double ndy = ppc::Neg(dy);
    // The cross product of the two directions: 0 when they go the same way
    double f12 = S(ey * dx);
    double f4 = S(bx - ax);
    double eps = Real(kRealEpsilon);
    double f3 = S(by - ay);
    double zero = Real(kRealZero);
    // Unless something better is found: they meet right at the beginning
    stores.Store8(outFlag, 1);
    stores.Store32(outT, SingleBits(zero));
    stores.Store32(outS, SingleBits(zero));
    // How much do the directions differ? 0: both go the same way
    double cross = S(ex * ndy + f12);
    float result;
    // The lines meet somewhere. Where, on the second? Not behind its beginning
    if (ppc::Abs(cross) > eps)
    {
        // (The formula for where two lines cross, in the original's order)
        double f2 = S(f4 * ndy);
        double inverse = S(Real(kRealMinusOne) / cross);
        double f4b = S(f3 * dx + f2);
        double s = S(f4b * inverse);
        if (!(s > zero))
            s = zero;
        double qx = S(ex * s + bx);
        stores.Store32(outS, SingleBits(s));
        double qy = S(ey * s + by);
        // And on the first
        double t = S(qx - ax);
        double f6 = S(qy - ay);
        t = S(dx * t);
        t = S(dy * f6 + t);
        uint8_t flag = t < zero ? 0 : 1;
        stores.Store8(outFlag, flag);
        if (!(t > zero))
            t = zero;
        // From there to there: by Pythagoras
        double px = S(dx * t + ax);
        stores.Store32(outT, SingleBits(t));
        double py = S(dy * t + ay);
        px = S(qx - px);
        py = S(qy - py);
        double sum = S(px * px);
        sum = S(py * py + sum);
        result = float(S(std::sqrt(sum)));
    }
    else
    {
        // Side by side. Do they go towards each other, and is the other one ahead?
        double dot = S(ey * dy);
        dot = S(ex * dx + dot);
        uint8_t first = dot > zero ? 1 : 0;
        double along = S(dy * f3);
        along = S(dx * f4 + along);
        uint8_t second = along > zero ? 1 : 0;
        // Neither: they are as near as they'll ever be
        if (first == 0 && second == 0)
        {
            double sum = S(f3 * f3);
            stores.Store8(outFlag, 0);
            sum = S(f4 * f4 + sum);
            result = float(S(std::sqrt(sum)));
        }
        else
        {
            // How far are the two lines apart?
            double side = S(f4 * ndy);
            stores.Store8(outFlag, second);
            side = S(f3 * dx + side);
            result = float(ppc::Abs(side));
        }
    }
    if (nan)
        return std::nullopt;
    return result;
})
