// Several functions, some of which choose something at random: a place to stand, or how an object looks.
//
// Random numbers are made from the last one by a multiplication and an addition; the upper half is used. So the same
// beginning gives the same game, which is how films work.
//
// These versions keep what they want to change in "stores", and it is written at the end. The functions they call can only
// write to a buffer on the stack (a GuestFrame); it is copied from there.
// H3Native/README.md explains how to read these functions; names are guesses.

#include "cseries/call_frame.h"
#include "cseries/data_array.h"
#include "cseries/ppc_float.h"
#include "cseries/store_overlay.h"
#include "game/game_state_layout.h"
#include "guest_call.h"
#include "objects/object_reads.h"
#include "replace.h"

#include <cmath>
#include <cstdint>
#include <optional>

PPC_EXTERN_FUNC(sub_8209C4F0);  // hashed_lookup_first: a cluster's first reference
PPC_EXTERN_FUNC(sub_8209F668);  // object_get_collision_model_info
PPC_EXTERN_FUNC(sub_82131C80);  // game_globals_get_color: a color by its index

namespace
{
    namespace objects = h3::native::objects;
    namespace cseries = h3::native::cseries;
    namespace ppc = h3::native::cseries::ppc;
    namespace tls = h3::native::game::tls;
    using h3::native::Call;
    using h3::native::GuestFrame;
    using cseries::PushFrame;
    using cseries::Store64;
    using cseries::StoreOverlay;
    using objects::FloatRegisterBits;
    using objects::RawTagAddress;
    using objects::Single;
    using objects::SingleBits;

    constexpr uint32_t kNone = 0xFFFFFFFF;
    constexpr uint32_t kRandomSeed = 700;  // TLS
    constexpr uint32_t kRealZero = 0x8202251C;  // 0.0
    constexpr uint32_t kRealOne = 0x820221FC;  // 1.0
    constexpr uint32_t kRandomScale = 0x82000B34;   // 1 / 65535
    constexpr uint32_t kScenario = 0x827CFF08;  // the level's definition (the "scenario")
    constexpr uint32_t kGroups = 0x827CF608;  // where the shape of each part of the level is, for bumping into (256 bytes for each thread)
    constexpr uint32_t kPacketKey = 0x828C4440;  // colors, as the graphics chip gets them
    constexpr uint32_t kDevice = 0x828C4694;  // the graphics chip's data

    // The next 16 random bits.
    uint32_t Random(StoreOverlay& memory, const PPCContext& ctx)
    {
        uint32_t seedAt = objects::TlsSlot(ctx, kRandomSeed), seed = memory.Load32(seedAt) * 0x19660D + 0x3C6EF35F;
        memory.Store32(seedAt, seed);
        return seed >> 16;
    }
    bool BitAt(const StoreOverlay& memory, uint32_t bits, uint32_t index)
    {
        // ">> 5" picks the word (32 bits in each), & 31 the bit
        return (memory.Load32(bits + (index >> 5) * 4) >> (index & 31) & 1) != 0;
    }

    // Adds an object to a collection, and everything that is on it: those directly on it (+12) and, for each, the
    // next one beside it (+8). False: let the original function handle it
    bool CollectionAdd(StoreOverlay& memory, const PPCContext& ctx, uint32_t out, uint32_t object, uint32_t depth)
    {
        uint32_t headers = memory.Load32(objects::TlsSlot(ctx, tls::kObjects) + 68);
        for (uint32_t steps = 0; object != kNone; steps++)
        {
            // Can't be right: let the original function handle it
            if (depth > 64 || steps > 0x1000)
                return false;
            uint32_t index = object & 0xFFFF, data = memory.Load32(headers + index * 16 + 12);
            // Add it to the list of objects, and its definition to the other list
            uint32_t count = memory.Load32(out + 260 + 8192);
            memory.Store32(out + 260 + 8192, count + 1);
            memory.Store32(out + 260 + count * 4, object);
            count = memory.Load32(out + 8456 + 8192);
            memory.Store32(out + 8456 + 8192, count + 1);
            memory.Store32(out + 8456 + count * 4, memory.Load32(data));
            // And note that it is in: one bit for each object
            uint32_t word = out + 4 + (index >> 5) * 4;
            memory.Store32(word, memory.Load32(word) | 1u << (index & 31));
            // Then what is on it, and what is beside it
            uint32_t next = memory.Load32(data + 8);
            if (next != kNone && !CollectionAdd(memory, ctx, out, next, depth + 1))
                return false;
            object = memory.Load32(data + 12);
        }
        return true;
    }
}

// Picks a place for an actor to stand from a group of them: one of the most important ones, at random.
//   In:  r3 zone; r4 group (96 bytes); r5 places that are left, one bit each; r6 places that are taken
//   Out: r3 = number, or NONE
// (name unconfirmed)
H3_REPLACE_STORES(8254D410, squad_firing_point_pick, {
    StoreOverlay memory(stores);
    uint32_t left = ctx.r5.u32, taken = ctx.r6.u32;
    uint32_t squad = memory.Load32(memory.Load32(kScenario) + 912) + ((ctx.r3.u32 << 6) & 0x003FFFC0);
    uint32_t group = memory.Load32(squad + 52) + uint32_t(int32_t(int16_t(uint16_t(ctx.r4.u32))) * 96);
    PushFrame(memory, ctx, 24, 160);
    int32_t count = int32_t(memory.Load32(group + 84)), takenCount = 0, available = 0, ties = 0, best = -1;
    if (count > 0x7FFF)
        return std::nullopt;
    // How important is a place (136 bytes)? A flag makes it 100 more
    auto priority = [&](int32_t i) {
        uint32_t point = memory.Load32(group + 88) + uint32_t(i) * 136, value = memory.Load16(point + 50);
        return int32_t(int16_t(uint16_t((memory.Load32(point + 36) & 4) != 0 ? value + 100 : value)));
    };
    // Which is the highest that is left, and how many have it?
    for (int32_t i = 0; i < count; i++)
    {
        if (BitAt(memory, taken, uint32_t(i)))
        {
            takenCount++;
            continue;
        }
        if (!BitAt(memory, left, uint32_t(i)))
            continue;
        // Keep the highest priority seen so far, and count how many share it: one of those is chosen by chance
        int32_t value = priority(i);
        available++;
        if (value > best)
            ties = 1;
        else if (value == best)
            ties++;
        best = value > best ? value : best;
    }
    // Everything has been used already: nothing left to choose from
    if (takenCount == count)
        return kNone;
    // All had their turn: the original begins anew. Let it do that
    if (available == 0 && count > 0)
        return std::nullopt;
    if (ties == 0)
        return kNone;
    // One of them at random: a number of 0 to 65535 times "how many", divided by 65536
    uint32_t pick = ties > 1 ? Random(memory, ctx) * uint32_t(ties) >> 16 : 0, seen = 0;
    // Go to that one
    for (int32_t i = 0; i < count; i++)
    {
        if (!BitAt(memory, left, uint32_t(i)) || BitAt(memory, taken, uint32_t(i)) || priority(i) != best || seen++ != pick)
            continue;
        // It had its turn now
        uint32_t word = left + (uint32_t(i) >> 5) * 4;
        memory.Store32(word, memory.Load32(word) & ~(1u << (i & 31)));
        return uint32_t(i);
    }
    return kNone;
})

// Chooses for each part of an object how it looks: a Grunt's armor or face, for example.
//   In:  r3 definition {+8 how many parts, +12 parts of 36 bytes}; r4 which part, or NONE for all; r5 and r6 what is
//        asked for; r7 1 at random; r8 where it is written how many; r10 list of results (28 bytes each)
//   Out: r3 as it came
// (name unconfirmed)
H3_REPLACE_STORES(822638D0, weighted_entries_add, {
    ppc::FlushModeOff flushModeOff(ctx);
    StoreOverlay memory(stores);
    auto real = [&](uint32_t address) { return double(memory.LoadFloat(address)); };
    uint32_t list = ctx.r3.u32, only = ctx.r4.u32, kind = ctx.r5.u32, subkind = ctx.r6.u32, countAt = ctx.r8.u32, out = ctx.r10.u32;
    bool random = (ctx.r7.u32 & 0xFF) != 0;
    uint32_t sp = ctx.r1.u32;
    int32_t count = int32_t(memory.Load32(countAt));
    // What the original function leaves on the stack
    cseries::SaveRegisters(memory, ctx, 17);
    for (bool again = true; again;)
    {
        for (uint32_t i = 0; int32_t(i) < int32_t(memory.Load32(list + 8)); i++)
        {
            if (only != kNone && only != i)
                continue;
            uint32_t entry = memory.Load32(list + 12) + i * 36, variants = memory.Load32(entry + 16);
            int32_t variantCount = int32_t(memory.Load32(entry + 12));
            // Unless there is something better: the part's own look
            uint32_t record[6] = { uint32_t(int32_t(int8_t(memory.Load8(entry + 4)))), i, kind, subkind & 0xFF, kNone, 0 };
            uint32_t variant = 0;
            bool use = true;
            // At random: each look has a weight, and all together are 1. Add up until the random number is reached
            if (random && variantCount > 0)
            {
                // A number from 0 to 65535, made into 0 to 1
                uint32_t bits = Random(memory, ctx);
                Store64(memory, sp - 144, bits);
                double pick = Single(Single(double(bits)) * real(kRandomScale)), sum = real(kRealZero);
                for (int32_t j = 0; j < variantCount && variant == 0; j++)
                {
                    sum = Single(real(variants + uint32_t(j) * 32 + 28) + sum);
                    if (sum > pick)
                        variant = variants + uint32_t(j) * 32;
                }
                // Note which one it is
                if (variant != 0)
                {
                    record[2] = memory.Load16(variant + 6);
                    record[3] = memory.Load8(variant + 5);
                }
            }
            // What is asked for: look for it
            else if (random || kind != 0 || subkind != 0)
            {
                // With a random choice and no wish there is nothing to look for
                if (!(random && kind == 0 && subkind == 0))
                {
                    for (int32_t j = 0; j < variantCount && variant == 0; j++)
                        if (memory.Load16(variants + uint32_t(j) * 32 + 6) == kind
                            && memory.Load8(variants + uint32_t(j) * 32 + 5) == subkind)
                            variant = variants + uint32_t(j) * 32;
                    use = variant != 0;
                }
            }
            // Note what it looks like
            if (variant != 0)
            {
                record[0] = uint32_t(int32_t(int8_t(memory.Load8(variant + 4))));
                record[4] = memory.Load32(variant + 20);
                record[5] = memory.Load32(variant + 24);
            }
            // Not there, or the list is full
            if (!use || count >= 32)
                continue;
            uint32_t to = out + uint32_t(count++) * 28;
            for (uint32_t word = 0; word < 6; word++)
                memory.Store32(to + word * 4, record[word]);
            memory.Store32(to + 24, FloatRegisterBits(memory.Load32(entry + 8)));
        }
        // Nothing found: try once more without the second word
        again = count == 0 && subkind != 0;
        if (again)
            subkind = 0;
    }
    memory.Store32(countAt, uint32_t(count));
    return list;
})

// Finds the physics shape that a hit names: the level's own, a piece that stands there several times, or one of an
// object.
//   In:  r3 hit {+0 kind, +56 to +72 which}; r4 where to put the shape's address, or 0; r5 where to put its
//        definition, or 0
//   Out: r3 = 1 when there is a shape, else 0
// (name unconfirmed)
H3_REPLACE_STORES(820F3DB0, hit_get_physics_shape, {
    StoreOverlay memory(stores);
    uint32_t reference = ctx.r3.u32, valueAt = ctx.r4.u32, definitionAt = ctx.r5.u32, frame = PushFrame(memory, ctx, 29, 144);
    uint32_t kind = memory.Load32(reference), index = memory.Load32(reference + 72), value = 0, definition = 0;
    uint32_t groups = kGroups + objects::TlsSlot(ctx, 116) * 256;
    // The level itself
    if (kind == 1)
        value = memory.Load32(groups + index * 4);
    // A piece of the level that stands there several times (an instance)
    else if (kind == 3)
    {
        uint32_t squad = memory.Load32(memory.Load32(kScenario) + 24) + index * 108;
        definition = memory.Load32(RawTagAddress(memory.Load32(squad + 12)) + 436) + memory.Load32(reference + 56) * 120;
        value = memory.Load32(groups + 68 + index * 12) + uint32_t(int32_t(int16_t(memory.Load16(definition + 52))) * 184) + 20;
    }
    // An object: from its model
    else if (kind == 4)
    {
        GuestFrame buffer(ctx, base, 32);
        uint32_t found = Call(ctx, base, sub_8209F668, buffer.Address(0), memory.Load32(reference + 60));
        for (uint32_t i = 0; i < 20; i += 4)
            memory.Store32(frame + 80 + i, objects::Load32(buffer.Address(i)));
        if ((found & 0xFF) != 0)
        {
            // Which region, which permutation and which shape: one byte each
            uint32_t part = memory.Load32(reference + 68);
            definition = objects::Load32(buffer.Address(16)) + uint32_t(int32_t(int16_t(memory.Load16(reference + 66))) * 52);
            uint32_t at = memory.Load32(objects::Load32(buffer.Address(8)) + 36) + ((part >> 20) & 0xFF0);
            value = memory.Load32(memory.Load32(at + 8) + (part >> 16 & 0xFF) * 40 + 8) + (part >> 8 & 0xFF) * 100 + 4;
        }
    }
    memory.Store32(definitionAt, definition);
    memory.Store32(valueAt, value);
    return value != 0 ? 1 : 0;
})

// Collects all objects that are in a cluster (a room of the level), with what is on them. Each only once.
//   In:  r3 collection {+0 how many, +4 one bit for each object, +260 objects, +8456 definitions}; r4 cluster
//   Out: r3 is what the original leaves there
// (name unconfirmed)
H3_REPLACE_STORES(8220E030, cluster_objects_collect, {
    StoreOverlay memory(stores);
    uint32_t out = ctx.r3.u32, cluster = memory.Load16(ctx.r4.u32), tlsBlock = objects::Load32(ctx.r13.u32), result = out;
    PushFrame(memory, ctx, 27, 144);
    // There are two lists for each cluster: what stands still and what moves
    for (uint32_t slot : { 24u, 12u })
    {
        GuestFrame buffer(ctx, base, 16);
        // The first one in this cluster
        uint32_t object = Call(ctx, base, sub_8209C4F0, tlsBlock + slot, buffer.Address(4), cluster, 20u, buffer.Address(0));
        uint32_t element = objects::Load32(buffer.Address(0)), next = objects::Load32(buffer.Address(4));
        uint32_t array = memory.Load32(tlsBlock + slot);
        result = object;
        for (uint32_t steps = 0; object != kNone; steps++)
        {
            if (steps > 0x4000)
                return std::nullopt;
            // Only those with a certain flag, and not when they are in already
            if ((memory.Load8(element + 1) & 8) != 0)
            {
                if (!BitAt(memory, out + 4, object & 0xFFFF))
                {
                    if (!CollectionAdd(memory, ctx, out, object, 0))
                        return std::nullopt;
                    result = out;
                }
                memory.Store32(out, memory.Load32(out) + 1);
            }
            if (next == kNone)
                break;
            // On to the next one
            uint32_t reference = memory.Load32(array + 68) + (next & 0xFFFF) * memory.Load32(array + 36);
            element = reference + 12;
            next = memory.Load32(reference + 8);
            object = memory.Load32(reference + 4);
        }
    }
    return result;
})

// Hands a player's three armor colors to the graphics chip.
//   In:  r3 record {+2 flags, +3 to +5 which colors}
//   Out: r3 = 1
// (name unconfirmed)
H3_REPLACE_STORES(823672A0, packet_colors_set, {
    ppc::FlushModeOff flushModeOff(ctx);
    StoreOverlay memory(stores);
    uint32_t packet = ctx.r3.u32, flags = memory.Load8(packet + 2), frame = PushFrame(memory, ctx, 32, 176);
    const uint32_t indices[3] = { 5, 3, 4 }, locals[3] = { 144, 112, 128 };
    // The table of colors is in the global definitions
    uint32_t colors[3][4];
    for (uint32_t i = 0; i < 2; i++)
        memory.Store32(kPacketKey + i * 4, memory.Load32(packet + i * 4));
    for (uint32_t c = 0; c < 3; c++)
    {
        GuestFrame buffer(ctx, base, 16);
        uint32_t color =
            Call(ctx, base, sub_82131C80, buffer.Address(0), uint32_t(int32_t(int8_t(memory.Load8(packet + indices[c])))));
        for (uint32_t i = 0; i < 3; i++)
            colors[c][i] = FloatRegisterBits(objects::Load32(color + i * 4));
        // The fourth number, usually how solid, says here whether the color is used at all
        colors[c][3] = FloatRegisterBits(memory.Load32(((flags >> c & 1) != 0) != (c == 0) ? kRealOne : kRealZero));
        for (uint32_t i = 0; i < 4; i++)
            memory.Store32(frame + locals[c] + i * 4, colors[c][i]);
    }
    for (uint32_t c = 0; c < 3; c++)
    {
        // Write them to where the chip's settings are kept, and mark these as changed
        uint32_t device = memory.Load32(kDevice);
        for (uint32_t i = 0; i < 4; i++)
            memory.Store32(device + 6896 + c * 16 + i * 4, colors[c][i]);
        memory.Store32(device + 8, memory.Load32(device + 8) | (c == 0 ? 1u << 18 : 1u << 17));
        memory.Store32(device + 12, memory.Load32(device + 12));
    }
    return 1;
})
