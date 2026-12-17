// Larger leaf writers (docs/ROADMAP.md 6.4 simulation; addresses
// 821A-8234): a tag iterator, a plane through an inverse-scaled matrix, a
// bit mask merge, two pooled entry releases, a weapon cluster bit test, a
// point copied over an object's six history slots and a weighted nearest
// position, decompiled as H3_REPLACE_STORES (replace.h). 82348ED0 saves
// r27-r31 and LR (__savegprlr_27, no frame) and 821A1B68 r31 (-8),
// recorded. Float natives decline when the host is in flush mode and on
// NaN inputs. Reads that follow a store go through a StoreOverlay. Names
// are guesses ("name unconfirmed").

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

    // lis -32254 (0x82020000) + 9500: 0.0, - 800 1.0, + 9200 0.0001. lis
    // -32140 (0x82740000) - 24124: -0.0001. lis -32253 (0x82030000) +
    // 14064: 1000.0.
    constexpr uint32_t kRealZero = 0x8202251C;
    constexpr uint32_t kRealOne = 0x820221FC;
    constexpr uint32_t kRealEpsilon = 0x8202490C;
    constexpr uint32_t kRealMinusEpsilon = 0x8273A1C4;
    constexpr uint32_t kRealThousand = 0x820336F0;
    // lis -32108 (0x82940000) + 24400 + 12304; lis -32131 (0x827D0000) -
    // 244 / - 248; lis -32139 (0x82750000) - 18532.
    constexpr uint32_t kTagsHeaderPointer = 0x82948F60;
    constexpr uint32_t kTagInstances = 0x827CFF0C;
    constexpr uint32_t kScenario = 0x827CFF08;
    constexpr uint32_t kActiveBsp = 0x8274B79C;

    constexpr uint32_t kSoundPlayback = 0x827E3640;  // lis -32130 (0x827E0000) + 13888

    // tag_iterator_next (821A1B68) called with the stack pointer sp and the
    // caller's r31 (std -8).
    uint32_t TagIteratorNext(StoreOverlay& memory, uint32_t sp, uint64_t r31, uint32_t iterator)
    {
        memory.Store32(sp - 8, uint32_t(r31 >> 32));
        memory.Store32(sp - 4, uint32_t(r31));
        uint32_t header = memory.Load32(kTagsHeaderPointer), instances = memory.Load32(kTagInstances);
        int32_t count = int32_t(memory.Load32(header + 8));
        uint32_t wanted = memory.Load32(iterator + 16), groups = memory.Load32(header + 4);
        for (int32_t index = int32_t(memory.Load32(iterator + 12)); index < count; index++)
        {
            memory.Store32(iterator + 12, uint32_t(index) + 1);
            uint32_t instance = instances + uint32_t(index) * 8;
            if (instance == 0 || memory.Load16(instance + 2) == 0xFFFF || int16_t(memory.Load16(instance)) == -1)
                continue;
            uint32_t group = groups + uint32_t(int32_t(int16_t(memory.Load16(instance)))) * 16;
            if (wanted != kNone && wanted != memory.Load32(group) && wanted != memory.Load32(group + 4) &&
                wanted != memory.Load32(group + 8))
                continue;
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

// tag_iterator_next(r3 iterator) -> tag handle or NONE: from index +12 the
// next used tag instance, of group +16 (its own, parent or grandparent
// group; NONE: any); +12 moves past it, +8 = the handle. std r31 -8 (name
// unconfirmed).
H3_REPLACE_STORES(821A1B68, tag_iterator_next, {
    StoreOverlay memory(stores);
    return TagIteratorNext(memory, ctx.r1.u32, ctx.r31.u64, ctx.r3.u32);
})

// sound_tags_playback_reset() -> NONE: for every 'snd!' tag with an s8 +16
// that isn't -1, that 36-byte entry of the table at +164 of 0x827E3640's
// record: +24 = NONE, +28 / +32 = 0. Saves r28-r31, a 144-byte frame (name
// unconfirmed).
H3_REPLACE_STORES(820F9A98, sound_tags_playback_reset, {
    StoreOverlay memory(stores);
    uint32_t sp = ctx.r1.u32, frame = sp - 144, iterator = frame + 80;
    const PPCRegister* registers[] = { &ctx.r28, &ctx.r29, &ctx.r30, &ctx.r31 };
    for (uint32_t i = 0; i < 4; i++)
        stores.Store64(sp - 40 + i * 8, registers[i]->u64);
    memory.Store32(sp - 8, uint32_t(ctx.lr));
    memory.Store32(frame, sp);
    memory.Store32(iterator + 12, 0);
    memory.Store32(iterator + 16, 0x736E6421);
    uint64_t r31 = ctx.r31.u64;
    for (;;)
    {
        uint32_t tag = TagIteratorNext(memory, frame, r31, iterator);
        if (tag == kNone)
            return kNone;
        uint32_t playback = memory.Load32(kSoundPlayback);
        r31 = playback;
        int32_t index = int8_t(memory.Load8(objects::RawTagAddress(tag) + 16));
        uint32_t entry = index == -1 ? 0 : uint32_t(index * 36) + memory.Load32(playback + 164);
        if (entry == 0)
            continue;
        memory.Store32(entry + 24, kNone);
        memory.Store32(entry + 28, 0);
        memory.Store32(entry + 32, 0);
    }
})

// plane_transform(r3 matrix {scale, forward, left, up, position}, r4
// plane, r5 out) -> out: the inverse transform's offset (d - n . position,
// over the scale when it isn't 1.0, kept at least 0.0001 from 0), then the
// normal dotted with the matrix's rows (name unconfirmed).
H3_REPLACE_STORES(821ECD58, plane_transform, {
    if (ppc::FlushModeOn())
        return std::nullopt;
    StoreOverlay memory(stores);
    auto real = [&](uint32_t address) { return double(memory.LoadFloat(address)); };
    uint32_t matrix = ctx.r3.u32, plane = ctx.r4.u32, out = ctx.r5.u32;
    for (uint32_t i = 0; i < 52; i += 4)
        if (std::isnan(real(matrix + i)) || (i < 16 && std::isnan(real(plane + i))))
            return std::nullopt;
    double y = real(plane + 4), z = real(plane + 8), x = real(plane + 0);
    double dot = Single(real(matrix + 44) * y);
    dot = Single(real(matrix + 48) * z + dot);
    dot = Single(real(matrix + 40) * x + dot);
    double offset = Single(real(plane + 12) - dot);
    if (std::isnan(offset))
        return std::nullopt;
    memory.Store32(out + 12, SingleBits(offset));
    double scale = real(matrix + 0);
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
        uint32_t row = matrix + 4 + i * 12;
        double value = Single(real(row + 4) * y);
        value = Single(real(row + 8) * z + value);
        value = Single(real(row + 0) * x + value);
        memory.Store32(out + i * 4, SingleBits(value));
    }
    return out;
})

// bit_masks_merge(r3 masks, r4 source) -> r3 as it came: the +4 mask (+0
// bits) gets source +4's, and with byte +16 set source +40's; the +12 mask
// (+8 bits) gets source +88's (name unconfirmed).
H3_REPLACE_STORES(82220088, bit_masks_merge, {
    StoreOverlay memory(stores);
    uint32_t masks = ctx.r3.u32, source = ctx.r4.u32;
    auto merge = [&](uint32_t to, uint32_t from, uint32_t bits) {
        int32_t words = int32_t(bits + 31) >> 5;
        for (int32_t i = 0; i < words; i++)
            memory.Store32(to + uint32_t(i) * 4, memory.Load32(from + uint32_t(i) * 4) | memory.Load32(to + uint32_t(i) * 4));
        return words < 0x10000;
    };
    if (memory.Load32(masks + 4) != 0)
    {
        if (int32_t(memory.Load32(masks)) > 0x200000)
            return std::nullopt;
        merge(memory.Load32(masks + 4), memory.Load32(source + 4), memory.Load32(masks));
        if (memory.Load8(masks + 16) != 0)
            merge(memory.Load32(masks + 4), memory.Load32(source + 40), memory.Load32(masks));
    }
    if (memory.Load32(masks + 12) != 0)
    {
        if (int32_t(memory.Load32(masks + 8)) > 0x200000)
            return std::nullopt;
        merge(memory.Load32(masks + 12), memory.Load32(source + 88), memory.Load32(masks + 8));
    }
    return masks;
})

// pooled_entry_release(r3 pool, r4 index) -> r3 as it came: the 20-byte
// entry's u16 +4 goes down; at 0 or below its state byte +3 becomes 3,
// and a state above 3 leaves the +36 bit mask, one below 3 joins the +28
// one (name unconfirmed).
H3_REPLACE_STORES(822ACD30, pooled_entry_release, {
    StoreOverlay memory(stores);
    uint32_t pool = memory.Load32(ctx.r3.u32), index = ctx.r4.u32 & 0xFFFF;
    uint32_t entry = memory.Load32(memory.Load32(pool) + kDataOffset) + index * 20;
    uint16_t uses = uint16_t(memory.Load16(entry + 4) - 1);
    memory.Store16(entry + 4, uses);
    if (int16_t(uses) > 0)
        return ctx.r3.u32;
    entry = memory.Load32(memory.Load32(pool) + kDataOffset) + index * 20;
    uint8_t state = memory.Load8(entry + 3);
    memory.Store8(entry + 3, 3);
    uint32_t word = (index >> 5) * 4, bit = 1u << (index & 31);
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

// pooled_reference_drop(r3 cache, r4 index) -> r3 as it came: the 8-byte
// element's flag 0x40 (byte +2) cleared; if it was set, the 20-byte entry
// it names (+4) has its u16 +6 zeroed, and an entry with byte +2 bit 0 and
// a +6 of 2 or more loses bit 1 of its 24-byte owner record. The index
// leaves the cache's bit masks +28 and +44 (name unconfirmed).
H3_REPLACE_STORES(822AEB40, pooled_reference_drop, {
    StoreOverlay memory(stores);
    uint32_t cache = ctx.r3.u32, index = ctx.r4.u32 & 0xFFFF;
    uint32_t element = memory.Load32(memory.Load32(cache + 8) + kDataOffset) + index * 8;
    if ((memory.Load8(element + 2) & 0x40) != 0)
    {
        memory.Store8(element + 2, uint8_t(memory.Load8(element + 2) & 0xBF));
        uint32_t pool = memory.Load32(cache + 68), named = memory.Load32(element + 4) & 0xFFFF;
        uint32_t table = memory.Load32(pool);
        uint32_t entry = memory.Load32(memory.Load32(table) + kDataOffset) + named * 20;
        int16_t uses = int16_t(memory.Load16(entry + 6));
        memory.Store16(entry + 6, 0);
        if ((memory.Load8(entry + 2) & 1) != 0 && uses >= 2)
        {
            uint32_t owners = memory.Load32(memory.Load32(memory.Load32(table + 12) + 112) + kDataOffset);
            uint32_t flags = owners + named * 24 + 2;
            memory.Store16(flags, uint16_t(memory.Load16(flags) & 0xFFFD));
        }
    }
    uint32_t word = (index >> 5) * 4, bit = 1u << (index & 31);
    for (uint32_t offset : { 28u, 44u })
    {
        uint32_t mask = memory.Load32(cache + offset) + word;
        memory.Store32(mask, memory.Load32(mask) & ~bit);
    }
    return ctx.r3.u32;
})

// object_bsp_triggers_test(r3 object, r4 bit masks (32 bytes per zone
// set), r5 out byte) -> 0 without triggers (s16 +564), else 1; out = 1
// when one of the object's zone entries (s16 +562 first, +566 zone) names
// a set bit (two s16 bits per 40-byte tag record). Saves r27-r31 (name
// unconfirmed).
H3_REPLACE_STORES(82348ED0, object_bsp_triggers_test, {
    SaveGprLr27(stores, ctx);
    uint32_t data = Load32(Load32(objects::TlsSlot(ctx, tls::kObjects) + kDataOffset) + ((ctx.r3.u32 << 4) & 0x000FFFF0) + 12);
    int32_t count = LoadS16(data + 564), first = LoadS16(data + 562), zone = LoadS16(data + 566);
    if (count <= 0)
        return 0;
    uint32_t scenario = Load32(kScenario);
    uint32_t tag = objects::RawTagAddress(Load32(Load32(scenario + 24) + uint32_t(zone * 108) + 12));
    uint32_t records = Load32(tag + 112);
    uint32_t owner = Load32(Load32(scenario + 88) + Load32(kActiveBsp) * 36 + 4) * 44 + Load32(scenario + 64);
    uint32_t list = Load32(Load32(owner + 36) + uint32_t(zone * 24) + 16);
    int32_t high = int16_t(uint16_t(uint32_t(zone) << 10));
    for (int32_t i = first; i < first + count; i++)
    {
        uint32_t packed = uint32_t(Load16(list + uint32_t(i) * 2) & 0x3FF) | uint32_t(high);
        int32_t index = int32_t(packed << 22) >> 22;
        uint32_t record = records + uint32_t(index * 40);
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

// object_history_points_set(r3 object, r4 point) -> r3 as it came: the
// point into the object's six slots +716, +728 .. +776 (name
// unconfirmed).
H3_REPLACE_STORES(82329B30, object_history_points_set, {
    StoreOverlay memory(stores);
    uint32_t data = Load32(Load32(objects::TlsSlot(ctx, tls::kObjects) + kDataOffset) + ((ctx.r3.u32 << 4) & 0x000FFFF0) + 12);
    for (uint32_t slot = 0; slot < 6; slot++)
        for (uint32_t i = 0; i < 12; i += 4)
            memory.Store32(data + 716 + slot * 12 + i, memory.Load32(ctx.r4.u32 + i));
    return ctx.r3.u32;
})

// positions_weight_at_point(r3 table, r4 point, r5 out nearest, r6 out
// weight) -> bool weight above 0.0: for the group +2984 (below +416), the
// 20-byte positions (+420, group at +12, count +2980) nearer than +2996:
// each adds 1.0 - (distance - +2992) / (+2996 - +2992), clamped (1.0 for
// an empty band); the nearest within 1000 goes out; the sum is clamped to
// [0, 1]. Without a group nothing is stored (name unconfirmed).
H3_REPLACE_STORES(8233E310, positions_weight_at_point, {
    StoreOverlay memory(stores);
    auto real = [&](uint32_t address) { return double(memory.LoadFloat(address)); };
    uint32_t table = ctx.r3.u32, point = ctx.r4.u32, out = ctx.r5.u32;
    int32_t group = int32_t(memory.Load32(table + 2984));
    if (group < 0 || group >= int32_t(memory.Load32(table + 416)))
        return 0;
    if (ppc::FlushModeOn())
        return std::nullopt;
    double zero = real(kRealZero), one = real(kRealOne), nearest = real(kRealThousand), sum = zero;
    auto clamp = [&](double value) { return value > zero ? (value < one ? value : one) : zero; };
    for (int32_t i = 0; i < int32_t(memory.Load32(table + 2980)); i++)
    {
        uint32_t position = table + 420 + uint32_t(i) * 20;
        if (memory.Load32(position + 12) != memory.Load32(table + 2984))
            continue;
        double dx = Single(real(point + 0) - real(position + 0));
        double dz = Single(real(point + 8) - real(position + 8));
        double dy = Single(real(point + 4) - real(position + 4));
        double squared = Single(dz * dz);
        squared = Single(dx * dx + squared);
        squared = Single(dy * dy + squared);
        double distance = Single(std::sqrt(squared));
        if (std::isnan(distance) || std::isnan(real(table + 2992)) || std::isnan(real(table + 2996)))
            return std::nullopt;
        if (!(distance < real(table + 2996)))
            continue;
        if (distance < nearest)
        {
            nearest = distance;
            for (uint32_t j = 0; j < 12; j += 4)
                memory.Store32(out + j, memory.Load32(position + j));
        }
        double from = real(table + 2992), band = Single(real(table + 2996) - from), weight = one;
        if (band > zero)
            weight = clamp(Single(one - Single(Single(distance - from) / band)));
        sum = Single(weight + sum);
    }
    sum = clamp(sum);
    memory.Store32(ctx.r6.u32, SingleBits(sum));
    return sum > zero ? 1 : 0;
})
