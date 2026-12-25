// Different functions that go through tables: all definitions of a kind, the parts of effects that wait to be used again,
// and places with a certain strength.
//
// These versions keep what they want to change in "stores", and it is written at the end.
// H3Native/README.md explains how to read these functions; names are guesses.

#include "cseries/ppc_float.h"
#include "cseries/store_overlay.h"
#include "game/game_state_layout.h"
#include "objects/object_reads.h"
#include "replace.h"

#include <cmath>
#include <cstdint>
#include <optional>

namespace
{
    namespace objects = h3::native::objects;
    namespace ppc = h3::native::cseries::ppc;
    namespace tls = h3::native::game::tls;
    using h3::native::GuestStores;
    using h3::native::cseries::StoreOverlay;
    using objects::Load16;
    using objects::Load32;
    using objects::Load8;
    using objects::LoadS16;
    using objects::Single;
    using objects::SingleBits;

    constexpr uint32_t kNone = 0xFFFFFFFF;
    constexpr uint32_t kDataOffset = 68;  // data array: the elements

    constexpr uint32_t kRealZero = 0x8202251C;  // 0.0
    constexpr uint32_t kRealOne = 0x820221FC;  // 1.0
    constexpr uint32_t kRealEpsilon = 0x8202490C;  // 0.0001
    constexpr uint32_t kRealMinusEpsilon = 0x8273A1C4;  // -0.0001
    constexpr uint32_t kRealThousand = 0x820336F0;  // 1000.0
    constexpr uint32_t kTagsHeaderPointer = 0x82948F60;  // where the beginning of the tag table is
    constexpr uint32_t kTagInstances = 0x827CFF0C;  // the tag table: 8 bytes for each definition, +4 where it is
    constexpr uint32_t kScenario = 0x827CFF08;  // the level's definition (the "scenario")
    constexpr uint32_t kActiveBsp = 0x8274B79C;  // which set of the level's parts is loaded

    constexpr uint32_t kSoundPlayback = 0x827E3640;  // the file with what is known about all sounds; +4 which way its numbers are stored

    // On to the next definition of a kind. The original calls a function for this (tag_iterator_next), which
    // leaves a register on the stack; so do we
    uint32_t TagIteratorNext(StoreOverlay& memory, uint32_t sp, uint64_t r31, uint32_t iterator)
    {
        // The original leaves its registers on the stack; so do we
        memory.Store32(sp - 8, uint32_t(r31 >> 32));
        memory.Store32(sp - 4, uint32_t(r31));
        uint32_t header = memory.Load32(kTagsHeaderPointer), instances = memory.Load32(kTagInstances);
        int32_t count = int32_t(memory.Load32(header + 8));
        uint32_t wanted = memory.Load32(iterator + 16), groups = memory.Load32(header + 4);
        for (int32_t index = int32_t(memory.Load32(iterator + 12)); index < count; index++)
        {
            // Next time go on after this one
            memory.Store32(iterator + 12, uint32_t(index) + 1);
            uint32_t instance = instances + uint32_t(index) * 8;
            // This place isn't used
            if (instance == 0 || memory.Load16(instance + 2) == 0xFFFF || int16_t(memory.Load16(instance)) == -1)
                continue;
            // Is it of the kind that is wanted? A kind can belong to a more general one ("weapon" is an "item", that
            // is an "object")
            uint32_t group = groups + uint32_t(int32_t(int16_t(memory.Load16(instance)))) * 16;
            if (wanted != kNone && wanted != memory.Load32(group) && wanted != memory.Load32(group + 4) &&
                wanted != memory.Load32(group + 8))
                continue;
            // The lower half is the number, the upper half the salt
            uint32_t handle = uint32_t(memory.Load16(instance + 2)) << 16 | uint32_t(index);
            memory.Store32(iterator + 8, handle);
            return handle;
        }
        return kNone;
    }

    void SaveGprLr27(GuestStores& stores, const PPCContext& ctx)
    {
        const PPCRegister* registers[] = { &ctx.r27, &ctx.r28, &ctx.r29, &ctx.r30, &ctx.r31 };
        for (uint32_t i = 0; i < 5; i++)
            stores.Store64(ctx.r1.u32 - 48 + i * 8, registers[i]->u64);
        stores.Store32(ctx.r1.u32 - 8, uint32_t(ctx.lr));
    }
}

// Goes on to the next definition ("tag") of a kind.
//   In:  r3 cursor {+8 this one, +12 next number, +16 kind, or NONE for all}
//   Out: r3 = its handle, NONE at the end
// (name unconfirmed)
H3_REPLACE_STORES(821A1B68, tag_iterator_next, {
    StoreOverlay memory(stores);
    return TagIteratorNext(memory, ctx.r1.u32, ctx.r31.u64, ctx.r3.u32);
})

// Lets all sounds that have several steps begin anew.
//   Out: r3 = NONE
// (name unconfirmed)
H3_REPLACE_STORES(820F9A98, sound_tags_playback_reset, {
    StoreOverlay memory(stores);
    uint32_t sp = ctx.r1.u32, frame = sp - 144, iterator = frame + 80;
    // What the original function leaves on the stack
    const PPCRegister* registers[] = { &ctx.r28, &ctx.r29, &ctx.r30, &ctx.r31 };
    for (uint32_t i = 0; i < 4; i++)
        stores.Store64(sp - 40 + i * 8, registers[i]->u64);
    memory.Store32(sp - 8, uint32_t(ctx.lr));
    memory.Store32(frame, sp);
    // Set up a cursor over all sounds on the stack. 0x736E6421 is "snd!"
    memory.Store32(iterator + 12, 0);
    memory.Store32(iterator + 16, 0x736E6421);
    uint64_t r31 = ctx.r31.u64;
    // Look at one sound after another
    for (;;)
    {
        uint32_t tag = TagIteratorNext(memory, frame, r31, iterator);
        if (tag == kNone)
            return kNone;
        // Which table of playback settings does this sound use?
        uint32_t playback = memory.Load32(kSoundPlayback);
        r31 = playback;
        int32_t index = int8_t(memory.Load8(objects::RawTagAddress(tag) + 16));
        // Not every sound has steps
        uint32_t entry = index == -1 ? 0 : uint32_t(index * 36) + memory.Load32(playback + 164);
        if (entry == 0)
            continue;
        memory.Store32(entry + 24, kNone);
        memory.Store32(entry + 28, 0);
        memory.Store32(entry + 32, 0);
    }
})

// Tells where a plane is as seen from an object: moves, turns and scales it back with the object's matrix.
//   In:  r3 matrix {size, forward, left, up, position}; r4 plane {vector, distance}; r5 where to put it
//   Out: r3 = where it was put
// (name unconfirmed)
H3_REPLACE_STORES(821ECD58, plane_transform, {
    if (ppc::FlushModeOn())
        return std::nullopt;
    StoreOverlay memory(stores);
    auto real = [&](uint32_t address) { return double(memory.LoadFloat(address)); };
    uint32_t matrix = ctx.r3.u32, plane = ctx.r4.u32, out = ctx.r5.u32;
    // Not a number: let the original function handle it
    for (uint32_t i = 0; i < 52; i += 4)
        if (std::isnan(real(matrix + i)) || (i < 16 && std::isnan(real(plane + i))))
            return std::nullopt;
    double y = real(plane + 4), z = real(plane + 8), x = real(plane + 0);
    // Move it back: how far is the object along the plane's vector?
    double dot = Single(real(matrix + 44) * y);
    dot = Single(real(matrix + 48) * z + dot);
    dot = Single(real(matrix + 40) * x + dot);
    double offset = Single(real(plane + 12) - dot);
    if (std::isnan(offset))
        return std::nullopt;
    memory.Store32(out + 12, SingleBits(offset));
    double scale = real(matrix + 0);
    // Scale it back. Keep the size away from 0
    if (scale != real(kRealOne))
    {
        if (scale < real(kRealZero))
            scale = scale > real(kRealMinusEpsilon) ? real(kRealMinusEpsilon) : scale;
        else
            scale = scale > real(kRealEpsilon) ? scale : real(kRealEpsilon);
        memory.Store32(out + 12, SingleBits(Single(offset / scale)));
    }
    y = real(plane + 4), z = real(plane + 8), x = real(plane + 0);
    for (uint32_t i = 0; i < 3; i++)
    {
        // Turn it back: how much of the vector goes forward, left, up?
        uint32_t row = matrix + 4 + i * 12;
        double value = Single(real(row + 4) * y);
        value = Single(real(row + 8) * z + value);
        value = Single(real(row + 0) * x + value);
        memory.Store32(out + i * 4, SingleBits(value));
    }
    return out;
})

// Puts lists of clusters or the like together: what is in one of them is in the result. One bit for each.
//   In:  r3 {how many bits, the first list, how many bits, the second list, +16 a flag}; r4 where to take from
//   Out: r3 as it came
// (name unconfirmed)
H3_REPLACE_STORES(82220088, bit_masks_merge, {
    StoreOverlay memory(stores);
    uint32_t masks = ctx.r3.u32, source = ctx.r4.u32;
    // 32 bits in each word; round up
    auto merge = [&](uint32_t to, uint32_t from, uint32_t bits) {
        int32_t words = int32_t(bits + 31) >> 5;
        for (int32_t i = 0; i < words; i++)
            memory.Store32(to + uint32_t(i) * 4, memory.Load32(from + uint32_t(i) * 4) | memory.Load32(to + uint32_t(i) * 4));
        return words < 0x10000;
    };
    // The first list, from one or two others
    if (memory.Load32(masks + 4) != 0)
    {
        if (int32_t(memory.Load32(masks)) > 0x200000)
            return std::nullopt;
        merge(memory.Load32(masks + 4), memory.Load32(source + 4), memory.Load32(masks));
        if (memory.Load8(masks + 16) != 0)
            merge(memory.Load32(masks + 4), memory.Load32(source + 40), memory.Load32(masks));
    }
    // The second
    if (memory.Load32(masks + 12) != 0)
    {
        if (int32_t(memory.Load32(masks + 8)) > 0x200000)
            return std::nullopt;
        merge(memory.Load32(masks + 12), memory.Load32(source + 88), memory.Load32(masks + 8));
    }
    return masks;
})

// Says that a part of a cache is used one time less. When nobody uses it any more, its place may be used for
// something else.
//   In:  r3 cache; r4 number
//   Out: r3 as it came
// (name unconfirmed)
H3_REPLACE_STORES(822ACD30, pooled_entry_release, {
    StoreOverlay memory(stores);
    uint32_t pool = memory.Load32(ctx.r3.u32), index = ctx.r4.u32 & 0xFFFF;
    uint32_t entry = memory.Load32(memory.Load32(pool) + kDataOffset) + index * 20;
    uint16_t uses = uint16_t(memory.Load16(entry + 4) - 1);
    memory.Store16(entry + 4, uses);
    // Others still use it
    if (int16_t(uses) > 0)
        return ctx.r3.u32;
    entry = memory.Load32(memory.Load32(pool) + kDataOffset) + index * 20;
    // 3 is "there, but nobody uses it"
    uint8_t state = memory.Load8(entry + 3);
    memory.Store8(entry + 3, 3);
    // One bit for each. >> 5 picks the word (32 bits in each), & 31 the bit
    uint32_t word = (index >> 5) * 4, bit = 1u << (index & 31);
    // Take it out of one list, or put it into another
    if (state > 3)
    {
        uint32_t mask = memory.Load32(pool + 36) + word;
        memory.Store32(mask, memory.Load32(mask) & ~bit);
    }
    else if (state < 3)
    {
        uint32_t mask = memory.Load32(pool + 28) + word;
        memory.Store32(mask, memory.Load32(mask) | bit);
    }
    return ctx.r3.u32;
})

// Lets go of a part of a cache at once, whoever may still use it.
//   In:  r3 cache; r4 number
//   Out: r3 as it came
// (name unconfirmed)
H3_REPLACE_STORES(822AEB40, pooled_reference_drop, {
    StoreOverlay memory(stores);
    uint32_t cache = ctx.r3.u32, index = ctx.r4.u32 & 0xFFFF;
    uint32_t element = memory.Load32(memory.Load32(cache + 8) + kDataOffset) + index * 8;
    // 0x40: it holds on to something in another table
    if ((memory.Load8(element + 2) & 0x40) != 0)
    {
        memory.Store8(element + 2, uint8_t(memory.Load8(element + 2) & 0xBF));
        uint32_t pool = memory.Load32(cache + 68), named = memory.Load32(element + 4) & 0xFFFF;
        uint32_t table = memory.Load32(pool);
        uint32_t entry = memory.Load32(memory.Load32(table) + kDataOffset) + named * 20;
        int16_t uses = int16_t(memory.Load16(entry + 6));
        memory.Store16(entry + 6, 0);
        // Tell the owner, too
        if ((memory.Load8(entry + 2) & 1) != 0 && uses >= 2)
        {
            uint32_t owners = memory.Load32(memory.Load32(memory.Load32(table + 12) + 112) + kDataOffset);
            uint32_t flags = owners + named * 24 + 2;
            memory.Store16(flags, uint16_t(memory.Load16(flags) & 0xFFFD));
        }
    }
    // And take it out of both lists. >> 5 picks the word (32 bits in each), & 31 the bit
    uint32_t word = (index >> 5) * 4, bit = 1u << (index & 31);
    for (uint32_t offset : { 28u, 44u })
    {
        uint32_t mask = memory.Load32(cache + offset) + word;
        memory.Store32(mask, memory.Load32(mask) & ~bit);
    }
    return ctx.r3.u32;
})

// Whether a machine (a door) is on the border of a cluster that is in a list: what stands in a doorway is in both rooms.
//   In:  r3 object {+562 first portal, +564 how many, +566 part of the level}; r4 list of clusters, one bit each,
//        32 bytes for each part of the level; r5 where to put a 1 when it is so
//   Out: r3 = 1, or 0 when the object isn't in any portal
// (named after its place in the game's table of what objects consist of; see types/object_parts.md)
H3_REPLACE_STORES(82348ED0, machine_is_in_clusters, {
    // What the original function leaves on the stack
    SaveGprLr27(stores, ctx);
    uint32_t data = Load32(Load32(objects::TlsSlot(ctx, tls::kObjects) + kDataOffset) + ((ctx.r3.u32 << 4) & 0x000FFFF0) + 12);
    int32_t count = LoadS16(data + 564), first = LoadS16(data + 562), zone = LoadS16(data + 566);
    if (count <= 0)
        return 0;
    uint32_t scenario = Load32(kScenario);
    uint32_t tag = objects::RawTagAddress(Load32(Load32(scenario + 24) + uint32_t(zone * 108) + 12));
    // All portals of that part of the level, 40 bytes each
    uint32_t records = Load32(tag + 112);
    // For each set of loaded parts the level knows which portals doors belong to
    uint32_t owner = Load32(Load32(scenario + 88) + Load32(kActiveBsp) * 36 + 4) * 44 + Load32(scenario + 64);
    uint32_t list = Load32(Load32(owner + 36) + uint32_t(zone * 24) + 16);
    int32_t high = int16_t(uint16_t(uint32_t(zone) << 10));
    for (int32_t i = first; i < first + count; i++)
    {
        // The number has 10 bits
        uint32_t packed = uint32_t(Load16(list + uint32_t(i) * 2) & 0x3FF) | uint32_t(high);
        int32_t index = int32_t(packed << 22) >> 22;
        uint32_t record = records + uint32_t(index * 40);
        // A portal has a cluster on both sides. >> 5 picks the word (32 bits in each), & 31 the bit
        for (uint32_t half = 0; half < 4; half += 2)
        {
            int32_t bit = LoadS16(record + half);
            uint32_t word = Load32(uint32_t((bit >> 5) + zone * 8) * 4 + ctx.r4.u32);
            if ((word & (1u << (bit & 31))) != 0)
            {
                stores.Store8(ctx.r5.u32, 1);
                return 1;
            }
        }
    }
    return 1;
})

// Sets all six places that an object remembers of where it was: when it is put somewhere else, for example.
//   In:  r3 object; r4 point
//   Out: r3 as it came
// (name unconfirmed)
H3_REPLACE_STORES(82329B30, object_history_points_set, {
    StoreOverlay memory(stores);
    uint32_t data = Load32(Load32(objects::TlsSlot(ctx, tls::kObjects) + kDataOffset) + ((ctx.r3.u32 << 4) & 0x000FFFF0) + 12);
    for (uint32_t slot = 0; slot < 6; slot++)
        for (uint32_t i = 0; i < 12; i += 4)
            memory.Store32(data + 716 + slot * 12 + i, memory.Load32(ctx.r4.u32 + i));
    return ctx.r3.u32;
})

// Gives how strongly certain places act on a point: 1 when near, fading to 0. Those of several places are added up.
//   In:  r3 table {+420 places, +2980 how many, +2984 which group counts, +2992 and +2996 where fading begins and
//        ends}; r4 point; r5 where to put the nearest place; r6 where to put how strong, 0 to 1
//   Out: r3 = 1 when it is more than 0, else 0
// (name unconfirmed)
H3_REPLACE_STORES(8233E310, positions_weight_at_point, {
    StoreOverlay memory(stores);
    auto real = [&](uint32_t address) { return double(memory.LoadFloat(address)); };
    uint32_t table = ctx.r3.u32, point = ctx.r4.u32, out = ctx.r5.u32;
    // Which group of positions counts now? There may be none
    int32_t group = int32_t(memory.Load32(table + 2984));
    if (group < 0 || group >= int32_t(memory.Load32(table + 416)))
        return 0;
    if (ppc::FlushModeOn())
        return std::nullopt;
    double zero = real(kRealZero), one = real(kRealOne), nearest = real(kRealThousand), sum = zero;
    auto clamp = [&](double value) { return value > zero ? (value < one ? value : one) : zero; };
    // Go over all positions (20 bytes each)
    for (int32_t i = 0; i < int32_t(memory.Load32(table + 2980)); i++)
    {
        uint32_t position = table + 420 + uint32_t(i) * 20;
        // It belongs to another group
        if (memory.Load32(position + 12) != memory.Load32(table + 2984))
            continue;
        // By Pythagoras
        double dx = Single(real(point + 0) - real(position + 0));
        double dz = Single(real(point + 8) - real(position + 8));
        double dy = Single(real(point + 4) - real(position + 4));
        double squared = Single(dz * dz);
        squared = Single(dx * dx + squared);
        squared = Single(dy * dy + squared);
        double distance = Single(std::sqrt(squared));
        if (std::isnan(distance) || std::isnan(real(table + 2992)) || std::isnan(real(table + 2996)))
            return std::nullopt;
        // Too far
        if (!(distance < real(table + 2996)))
            continue;
        // The nearest so far
        if (distance < nearest)
        {
            nearest = distance;
            for (uint32_t j = 0; j < 12; j += 4)
                memory.Store32(out + j, memory.Load32(position + j));
        }
        // 1 up to where fading begins, then less and less
        double from = real(table + 2992), band = Single(real(table + 2996) - from), weight = one;
        if (band > zero)
            weight = clamp(Single(one - Single(Single(distance - from) / band)));
        sum = Single(weight + sum);
    }
    sum = clamp(sum);
    memory.Store32(ctx.r6.u32, SingleBits(sum));
    return sum > zero ? 1 : 0;
})
