// Random choices and references (docs/ROADMAP.md 6.4; addresses 820F, 8220-
// 8226, 8236, 8254), decompiled as H3_REPLACE_STORES (replace.h): a firing
// point of the highest priority, a list entry's variants by weight, a
// script reference's definition and value, the objects of a cluster, shader
// colors of a packet. Random numbers come from TLS 700's seed. Frames are
// recorded (cseries/call_frame.h). Float natives turn flush mode off.
// Reads that follow a store go through a StoreOverlay. Names are guesses
// ("name unconfirmed").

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

PPC_EXTERN_FUNC(sub_8209C4F0);  // a cluster's first reference
PPC_EXTERN_FUNC(sub_8209F668);
PPC_EXTERN_FUNC(sub_82131C80);  // a color by its index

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
    constexpr uint32_t kRealZero = 0x8202251C;
    constexpr uint32_t kRealOne = 0x820221FC;
    constexpr uint32_t kRandomScale = 0x82000B34;   // 1 / 65535
    constexpr uint32_t kScenario = 0x827CFF08;      // lis -32131 - 248
    constexpr uint32_t kGroups = 0x827CF608;        // lis -32131 - 2552: 256 bytes a group
    constexpr uint32_t kPacketKey = 0x828C4440;     // lis -32116 + 17472
    constexpr uint32_t kDevice = 0x828C4694;        // lis -32116 + 18068

    // The next 16 random bits.
    uint32_t Random(StoreOverlay& memory, const PPCContext& ctx)
    {
        uint32_t seedAt = objects::TlsSlot(ctx, kRandomSeed), seed = memory.Load32(seedAt) * 0x19660D + 0x3C6EF35F;
        memory.Store32(seedAt, seed);
        return seed >> 16;
    }
    bool BitAt(const StoreOverlay& memory, uint32_t bits, uint32_t index)
    {
        return (memory.Load32(bits + (index >> 5) * 4) >> (index & 31) & 1) != 0;
    }

    // 8220E208: a handle, its definition and its bit into the collection,
    // then its children's (+12) and their siblings' (+8). false: decline.
    bool CollectionAdd(StoreOverlay& memory, const PPCContext& ctx, uint32_t out, uint32_t object, uint32_t depth)
    {
        uint32_t headers = memory.Load32(objects::TlsSlot(ctx, tls::kObjects) + 68);
        for (uint32_t steps = 0; object != kNone; steps++)
        {
            if (depth > 64 || steps > 0x1000)
                return false;
            uint32_t index = object & 0xFFFF, data = memory.Load32(headers + index * 16 + 12);
            uint32_t count = memory.Load32(out + 260 + 8192);
            memory.Store32(out + 260 + 8192, count + 1);
            memory.Store32(out + 260 + count * 4, object);
            count = memory.Load32(out + 8456 + 8192);
            memory.Store32(out + 8456 + 8192, count + 1);
            memory.Store32(out + 8456 + count * 4, memory.Load32(data));
            uint32_t word = out + 4 + (index >> 5) * 4;
            memory.Store32(word, memory.Load32(word) | 1u << (index & 31));
            uint32_t next = memory.Load32(data + 8);
            if (next != kNone && !CollectionAdd(memory, ctx, out, next, depth + 1))
                return false;
            object = memory.Load32(data + 12);
        }
        return true;
    }
}

// squad_firing_point_pick(r3 squad, r4 s16 group, r5 bits left, r6 bits
// taken) -> the index, or NONE: one of the group's (96 bytes) 136-byte
// points that are left and not taken, of the highest s16 +50 (+ 100 with
// flag 4, +36), at random; it is no longer left. Declines when none is
// left but some are not taken (all are left again: sub_82302FC0). Saves
// r24-r31, a 160-byte frame (name unconfirmed).
H3_REPLACE_STORES(8254D410, squad_firing_point_pick, {
    StoreOverlay memory(stores);
    uint32_t left = ctx.r5.u32, taken = ctx.r6.u32;
    uint32_t squad = memory.Load32(memory.Load32(kScenario) + 912) + ((ctx.r3.u32 << 6) & 0x003FFFC0);
    uint32_t group = memory.Load32(squad + 52) + uint32_t(int32_t(int16_t(uint16_t(ctx.r4.u32))) * 96);
    PushFrame(memory, ctx, 24, 160);
    int32_t count = int32_t(memory.Load32(group + 84)), takenCount = 0, available = 0, ties = 0, best = -1;
    if (count > 0x7FFF)
        return std::nullopt;
    auto priority = [&](int32_t i) {
        uint32_t point = memory.Load32(group + 88) + uint32_t(i) * 136, value = memory.Load16(point + 50);
        return int32_t(int16_t(uint16_t((memory.Load32(point + 36) & 4) != 0 ? value + 100 : value)));
    };
    for (int32_t i = 0; i < count; i++)
    {
        if (BitAt(memory, taken, uint32_t(i)))
        {
            takenCount++;
            continue;
        }
        if (!BitAt(memory, left, uint32_t(i)))
            continue;
        int32_t value = priority(i);
        available++;
        if (value > best)
            ties = 1;
        else if (value == best)
            ties++;
        best = value > best ? value : best;
    }
    if (takenCount == count)
        return kNone;
    if (available == 0 && count > 0)
        return std::nullopt;
    if (ties == 0)
        return kNone;
    uint32_t pick = ties > 1 ? Random(memory, ctx) * uint32_t(ties) >> 16 : 0, seen = 0;
    for (int32_t i = 0; i < count; i++)
    {
        if (!BitAt(memory, left, uint32_t(i)) || BitAt(memory, taken, uint32_t(i)) || priority(i) != best || seen++ != pick)
            continue;
        uint32_t word = left + (uint32_t(i) >> 5) * 4;
        memory.Store32(word, memory.Load32(word) & ~(1u << (i & 31)));
        return uint32_t(i);
    }
    return kNone;
})

// weighted_entries_add(r3 list, r4 index or NONE, r5 kind, r6 subkind, r7
// bool random, r8 count, r10 out): for each 36-byte entry (or the one) a
// 28-byte record {s8 value, index, kind, subkind, +20, +24, the entry's
// +8}: of a 32-byte variant picked by weight (+28), or of the kind and
// subkind, else the entry's own value (+4); at most 32. With none found the
// subkind is dropped once. r17-r31 recorded, no frame. Result: r3 as it
// came (name unconfirmed).
H3_REPLACE_STORES(822638D0, weighted_entries_add, {
    ppc::FlushModeOff flushModeOff(ctx);
    StoreOverlay memory(stores);
    auto real = [&](uint32_t address) { return double(memory.LoadFloat(address)); };
    uint32_t list = ctx.r3.u32, only = ctx.r4.u32, kind = ctx.r5.u32, subkind = ctx.r6.u32, countAt = ctx.r8.u32, out = ctx.r10.u32;
    bool random = (ctx.r7.u32 & 0xFF) != 0;
    uint32_t sp = ctx.r1.u32;
    int32_t count = int32_t(memory.Load32(countAt));
    cseries::SaveRegisters(memory, ctx, 17);
    for (bool again = true; again;)
    {
        for (uint32_t i = 0; int32_t(i) < int32_t(memory.Load32(list + 8)); i++)
        {
            if (only != kNone && only != i)
                continue;
            uint32_t entry = memory.Load32(list + 12) + i * 36, variants = memory.Load32(entry + 16);
            int32_t variantCount = int32_t(memory.Load32(entry + 12));
            uint32_t record[6] = { uint32_t(int32_t(int8_t(memory.Load8(entry + 4)))), i, kind, subkind & 0xFF, kNone, 0 };
            uint32_t variant = 0;
            bool use = true;
            if (random && variantCount > 0)
            {
                uint32_t bits = Random(memory, ctx);
                Store64(memory, sp - 144, bits);
                double pick = Single(Single(double(bits)) * real(kRandomScale)), sum = real(kRealZero);
                for (int32_t j = 0; j < variantCount && variant == 0; j++)
                {
                    sum = Single(real(variants + uint32_t(j) * 32 + 28) + sum);
                    if (sum > pick)
                        variant = variants + uint32_t(j) * 32;
                }
                if (variant != 0)
                {
                    record[2] = memory.Load16(variant + 6);
                    record[3] = memory.Load8(variant + 5);
                }
            }
            else if (random || kind != 0 || subkind != 0)
            {
                if (!(random && kind == 0 && subkind == 0))
                {
                    for (int32_t j = 0; j < variantCount && variant == 0; j++)
                        if (memory.Load16(variants + uint32_t(j) * 32 + 6) == kind
                            && memory.Load8(variants + uint32_t(j) * 32 + 5) == subkind)
                            variant = variants + uint32_t(j) * 32;
                    use = variant != 0;
                }
            }
            if (variant != 0)
            {
                record[0] = uint32_t(int32_t(int8_t(memory.Load8(variant + 4))));
                record[4] = memory.Load32(variant + 20);
                record[5] = memory.Load32(variant + 24);
            }
            if (!use || count >= 32)
                continue;
            uint32_t to = out + uint32_t(count++) * 28;
            for (uint32_t word = 0; word < 6; word++)
                memory.Store32(to + word * 4, record[word]);
            memory.Store32(to + 24, FloatRegisterBits(memory.Load32(entry + 8)));
        }
        again = count == 0 && subkind != 0;
        if (again)
            subkind = 0;
    }
    memory.Store32(countAt, uint32_t(count));
    return list;
})

// script_reference_resolve(r3 reference, r4 out value, r5 out definition)
// -> bool there is a value: kind 1: an entry of the current group (TLS
// 116); kind 3: a scenario placement's palette entry and its state; kind 4:
// a placement by name (sub_8209F668); else nothing. Saves r29-r31, a
// 144-byte frame (name unconfirmed).
H3_REPLACE_STORES(820F3DB0, script_reference_resolve, {
    StoreOverlay memory(stores);
    uint32_t reference = ctx.r3.u32, valueAt = ctx.r4.u32, definitionAt = ctx.r5.u32, frame = PushFrame(memory, ctx, 29, 144);
    uint32_t kind = memory.Load32(reference), index = memory.Load32(reference + 72), value = 0, definition = 0;
    uint32_t groups = kGroups + objects::TlsSlot(ctx, 116) * 256;
    if (kind == 1)
        value = memory.Load32(groups + index * 4);
    else if (kind == 3)
    {
        uint32_t squad = memory.Load32(memory.Load32(kScenario) + 24) + index * 108;
        definition = memory.Load32(RawTagAddress(memory.Load32(squad + 12)) + 436) + memory.Load32(reference + 56) * 120;
        value = memory.Load32(groups + 68 + index * 12) + uint32_t(int32_t(int16_t(memory.Load16(definition + 52))) * 184) + 20;
    }
    else if (kind == 4)
    {
        GuestFrame buffer(ctx, base, 32);
        uint32_t found = Call(ctx, base, sub_8209F668, buffer.Address(0), memory.Load32(reference + 60));
        for (uint32_t i = 0; i < 20; i += 4)
            memory.Store32(frame + 80 + i, objects::Load32(buffer.Address(i)));
        if ((found & 0xFF) != 0)
        {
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

// cluster_objects_collect(r3 collection, r4 cluster): the objects of the
// cluster's two lists (TLS offsets 24 and 12) with flag 8 (byte +1 of the
// reference), each once with its children: +0 their count, bits at +4,
// handles at +260, definitions at +8456. Saves r27-r31, a 144-byte frame.
// Result: the r3 the last call leaves (name unconfirmed).
H3_REPLACE_STORES(8220E030, cluster_objects_collect, {
    StoreOverlay memory(stores);
    uint32_t out = ctx.r3.u32, cluster = memory.Load16(ctx.r4.u32), tlsBlock = objects::Load32(ctx.r13.u32), result = out;
    PushFrame(memory, ctx, 27, 144);
    for (uint32_t slot : { 24u, 12u })
    {
        GuestFrame buffer(ctx, base, 16);
        uint32_t object = Call(ctx, base, sub_8209C4F0, tlsBlock + slot, buffer.Address(4), cluster, 20u, buffer.Address(0));
        uint32_t element = objects::Load32(buffer.Address(0)), next = objects::Load32(buffer.Address(4));
        uint32_t array = memory.Load32(tlsBlock + slot);
        result = object;
        for (uint32_t steps = 0; object != kNone; steps++)
        {
            if (steps > 0x4000)
                return std::nullopt;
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
            uint32_t reference = memory.Load32(array + 68) + (next & 0xFFFF) * memory.Load32(array + 36);
            element = reference + 12;
            next = memory.Load32(reference + 8);
            object = memory.Load32(reference + 4);
        }
    }
    return result;
})

// packet_colors_set(r3 packet) -> 1: the packet's 64-bit key and its three
// colors (bytes +5, +3, +4 by index; alpha 1.0 without bit 0 of +2, with
// bit 1 and with bit 2, else 0.0) into the device's constants (+6896, 16 bytes each), marked changed
// (u64 +8 bits 50 and 49). LR and the 176-byte frame recorded (name
// unconfirmed).
H3_REPLACE_STORES(823672A0, packet_colors_set, {
    ppc::FlushModeOff flushModeOff(ctx);
    StoreOverlay memory(stores);
    uint32_t packet = ctx.r3.u32, flags = memory.Load8(packet + 2), frame = PushFrame(memory, ctx, 32, 176);
    const uint32_t indices[3] = { 5, 3, 4 }, locals[3] = { 144, 112, 128 };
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
        colors[c][3] = FloatRegisterBits(memory.Load32(((flags >> c & 1) != 0) != (c == 0) ? kRealOne : kRealZero));
        for (uint32_t i = 0; i < 4; i++)
            memory.Store32(frame + locals[c] + i * 4, colors[c][i]);
    }
    for (uint32_t c = 0; c < 3; c++)
    {
        uint32_t device = memory.Load32(kDevice);
        for (uint32_t i = 0; i < 4; i++)
            memory.Store32(device + 6896 + c * 16 + i * 4, colors[c][i]);
        memory.Store32(device + 8, memory.Load32(device + 8) | (c == 0 ? 1u << 18 : 1u << 17));
        memory.Store32(device + 12, memory.Load32(device + 12));
    }
    return 1;
})
