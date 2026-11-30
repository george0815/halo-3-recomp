// Object queries that answer through caller-provided outputs (a tag block
// entry chosen by the object's state, a definition range class, a
// definition flag match with a scale), decompiled as H3_REPLACE_STORES
// (docs/ROADMAP.md 6.3 milestone A; replace.h for the mechanism). Game
// state and tags are read in guest memory the way the originals read them
// (RawTagAddress, no checks). Names are guesses ("name unconfirmed").

#ifdef H3_HAVE_TAG_LAYOUTS

#include "guest_call.h"
#include "objects/object_reads.h"
#include "replace.h"

#include <cstdint>
#include <optional>

PPC_EXTERN_FUNC(sub_820EBA28);  // object_get_timer_fraction_remaining (native FLOAT; reads r3 only, keeps r4-r6)
PPC_EXTERN_FUNC(sub_820E9A90);  // character_get_vitality_properties (native; writes r3, r9-r11 only)

namespace
{
    namespace objects = h3::native::objects;
    using h3::native::GuestStores;
    using h3::native::Run;
    using objects::Single;

    // lis -32254 = 0x82020000 + 9500 (0.0); + 17112 (2.0).
    constexpr uint32_t kRealZero = 0x8202251C;
    constexpr uint32_t kRealTwo = 0x820242D8;
    constexpr uint32_t kTlsActors = 92;  // actor data array, 2700-byte elements
    constexpr uint32_t kActorBytes = 2700;

    uint32_t DefinitionTag(const PPCContext& ctx, uint32_t object)
    {
        return objects::RawTagAddress(objects::ObjectDefinition(ctx, object));
    }

    double Real(uint32_t address) { return double(objects::LoadFloat(address)); }
}

// object_get_state_block_datum(r3 object, r4 s16 index, r5 out) -> 1 when
// the tag named by the word at data + s16 data +1022 has a +20 block (24
// bytes) element index whose +20 datum isn't NONE; out (only when it
// already holds nonzero) = that datum, NONE when there's none (name
// unconfirmed).
H3_REPLACE_STORES(82352358, object_get_state_block_datum, {
    uint32_t out = ctx.r5.u32;
    uint32_t data = objects::ObjectData(ctx, ctx.r3.u32);
    uint32_t datum = objects::Load32(data + uint32_t(int32_t(objects::LoadS16(data + 1022))));
    uint32_t value = objects::kNone, result = 0;
    if (datum != objects::kNone)
    {
        uint32_t tag = objects::RawTagAddress(datum);
        int32_t index = int16_t(uint16_t(ctx.r4.u32));
        if (index >= 0 && index < int32_t(objects::Load32(tag + 20)))
        {
            value = objects::Load32(objects::Load32(tag + 24) + uint32_t(index) * 24 + 20);
            if (value != objects::kNone)
                result = 1;
        }
    }
    if (objects::Load32(out) != 0)
    {
        if (run == Run::Check && out >= 0x10000)
            stores.Watch(out, 4);
        stores.Store32(out, value);
    }
    return result;
})

// object_get_timer_block_index(r3 out u16, r4 object, r5 default) -> r3;
// out = r5 unless the object is a biped / vehicle / type 12 (header type
// mask 0x1003) whose data +640 object's definition has a +536 block and
// object_get_timer_fraction_remaining of that object isn't 0: then the
// u16 +4 of the definition's +540 element (name unconfirmed).
H3_REPLACE_STORES(820F52C8, object_get_timer_block_index, {
    uint32_t out = ctx.r3.u32, object = ctx.r4.u32;
    uint16_t value = uint16_t(ctx.r5.u32);
    if (object != objects::kNone)
    {
        uint32_t header = objects::ObjectHeader(ctx, object);
        if (objects::ShiftBit(objects::Load8(header + 3)) & 4099)
        {
            uint32_t other = objects::Load32(objects::Load32(header + 12) + 640);
            if (other != objects::kNone)
            {
                uint32_t tag = DefinitionTag(ctx, other);
                if (objects::Load32(tag + 536) != 0)
                {
                    h3::native::Call(ctx, base, sub_820EBA28, other, 0);
                    if (!(ctx.f1.f64 == Real(kRealZero)))
                        value = objects::Load16(objects::Load32(tag + 540) + 4);
                }
            }
        }
    }
    if (run == Run::Check && out >= 0x10000)
        stores.Watch(out, 2);
    stores.Store16(out, value);
    return out;
})

// object_get_range_class(r3 object, f1, f2, r6 out) -> the actor's
// vitality properties (character_get_vitality_properties of the data
// +364 actor's +92) or entry r3 without an actor; out = 2 when f1 is
// above their +36 or f2 above +40, else 1 when f1 is above +24 or f2
// above +28, else 0; without properties by the definition: 2 when f2 is
// above +380, else 1 when f2 or f1 is above +372 (name unconfirmed).
H3_REPLACE_STORES(82325780, object_get_range_class, {
    uint32_t object = ctx.r3.u32, out = ctx.r6.u32;
    double a = ctx.f1.f64, b = ctx.f2.f64;
    if (run == Run::Check && out >= 0x10000)
        stores.Watch(out, 4);
    stores.Store32(out, 0);
    uint32_t data = objects::ObjectData(ctx, object);
    uint32_t actor = objects::Load32(data + 364);
    uint32_t result = object;
    bool found = false;
    if (actor != objects::kNone)
    {
        uint32_t address = objects::Load32(objects::TlsSlot(ctx, kTlsActors) + objects::kDataArrayElements) +
            (actor & 0xFFFF) * kActorBytes;
        result = h3::native::Call(ctx, base, sub_820E9A90, objects::Load32(address + 92));
        if (result != 0)
        {
            found = true;
            if (a > Real(result + 36) || b > Real(result + 40))
                stores.Store32(out, 2);
            else if (a > Real(result + 24) || b > Real(result + 28))
                stores.Store32(out, 1);
        }
    }
    if (!found)
    {
        uint32_t tag = DefinitionTag(ctx, object);
        if (b > Real(tag + 380))
            stores.Store32(out, 2);
        else if (b > Real(tag + 372) || a > Real(tag + 372))
            stores.Store32(out, 1);
    }
    return result;
})

namespace
{
    // Whether the object's definition has a +160 block whose first
    // element's +4 word is value.
    bool DefinitionFirstEntryIs(const PPCContext& ctx, uint32_t object, uint32_t value)
    {
        uint32_t tag = DefinitionTag(ctx, object);
        return int32_t(objects::Load32(tag + 160)) > 0 && objects::Load32(objects::Load32(tag + 164) + 4) == value;
    }

    // sub_820AE098 inlined: the object's last parent through data +4 bit
    // 26 links (+16), when that one is a vehicle (header type 1), else
    // object itself (nullopt past kMaxParents).
    std::optional<uint32_t> ObjectVehicleRoot(const PPCContext& ctx, uint32_t object)
    {
        constexpr int kMaxParents = 65536;
        uint32_t current = object;
        if (current != objects::kNone)
        {
            int steps = 0;
            for (;;)
            {
                uint32_t data = objects::ObjectData(ctx, current);
                if (((objects::Load32(data + 4) >> 26) & 1) == 0)
                    break;
                current = objects::Load32(data + 16);
                if (current == objects::kNone)
                    break;
                if (++steps > kMaxParents)
                    return std::nullopt;
            }
        }
        return objects::Load8(objects::ObjectHeader(ctx, current) + 3) == 1 ? current : object;
    }
}

// object_scale_if_definition_matches(r3 object, r4 value, r5 real in /
// out or null) -> whether the object's definition (+160 block, first
// element +4) is r4, or, for a biped / vehicle / type 12 (data s8 +154
// type mask 0x1003), the definition of its vehicle parent (data u16 +582
// set, parent +16 a vehicle, through sub_820AE098) or of its held weapon
// (s8 +602 slot, +608 weapons); *r5 is then doubled (0x820242D8) (name
// unconfirmed).
H3_REPLACE_STORES(8251F3A0, object_scale_if_definition_matches, {
    uint32_t object = ctx.r3.u32, value = ctx.r4.u32, scale = ctx.r5.u32;
    if (object == objects::kNone)
        return 0u;
    uint32_t data = objects::ObjectData(ctx, object);
    bool match = DefinitionFirstEntryIs(ctx, object, value);
    if (!match && (objects::ShiftBit(uint32_t(int32_t(objects::LoadS8(data + 154)))) & 4099))
    {
        if (objects::Load16(data + 582) != 0xFFFF)
        {
            uint32_t parent = objects::Load32(data + 16);
            if (objects::Load8(objects::ObjectHeader(ctx, parent) + 3) == 1)
            {
                std::optional<uint32_t> root = ObjectVehicleRoot(ctx, parent);
                if (!root)
                    return std::nullopt;
                if (*root != objects::kNone)
                    match = DefinitionFirstEntryIs(ctx, *root, value);
            }
        }
        if (!match)
        {
            int32_t slot = objects::LoadS8(data + 602);
            if (slot != -1)
            {
                uint32_t weapon = objects::Load32(data + uint32_t(slot + 152) * 4);
                if (weapon != objects::kNone)
                    match = DefinitionFirstEntryIs(ctx, weapon, value);
            }
        }
    }
    if (match && scale != 0)
    {
        if (run == Run::Check && scale >= 0x10000)
            stores.Watch(scale, 4);
        stores.StoreFloat(scale, float(Single(Real(scale) * Real(kRealTwo))));
    }
    return match ? 1u : 0u;
})

// object_find_seat_marker_pair(r3 object, r4 tag datum, r5 s8 key, r6 s8
// key2, r7 out index, r8 out index) -> guest address of the object's byte
// table (data + s16 +320, after the n / 10 eight-byte entries, n = s16
// +318, less 16 with data +4 bit 11). out r7 = the first of the tag's
// +160 block (20 bytes) whose s8 +5 is key; when below n / 10 and its
// table byte b isn't -1, out r8 = b if that element's +12 entries (8
// bytes) [b] s8 +6 is key2; both NONE otherwise (name unconfirmed).
H3_REPLACE_STORES(8225A2C8, object_find_seat_marker_pair, {
    uint32_t outIndex = ctx.r7.u32, outByte = ctx.r8.u32;
    int32_t key = int32_t(ctx.r5.u32), key2 = int32_t(ctx.r6.u32);
    uint32_t tag = objects::RawTagAddress(ctx.r4.u32);
    uint32_t data = objects::ObjectData(ctx, ctx.r3.u32);
    int32_t n = objects::LoadS16(data + 318);
    if ((objects::Load32(data + 4) >> 11) & 1)
        n -= 16;
    int32_t entries = n / 10;
    uint32_t table = data + uint32_t(int32_t(objects::LoadS16(data + 320))) + uint32_t(entries * 8);
    if (run == Run::Check)
    {
        if (outIndex >= 0x10000)
            stores.Watch(outIndex, 4);
        if (outByte >= 0x10000)
            stores.Watch(outByte, 4);
    }
    stores.Store32(outIndex, objects::kNone);
    stores.Store32(outByte, objects::kNone);
    int32_t count = int32_t(objects::Load32(tag + 160));
    uint32_t element = objects::Load32(tag + 164);
    for (int32_t i = 0; i < count; i++, element += 20)
    {
        if (objects::LoadS8(element + 5) != key)
            continue;
        stores.Store32(outIndex, uint32_t(i));
        if (i >= entries)
            return table;
        int32_t b = objects::LoadS8(table + uint32_t(i));
        if (b == -1)
            return table;
        if (objects::LoadS8(objects::Load32(element + 12) + uint32_t(b) * 8 + 6) == key2)
            stores.Store32(outByte, uint32_t(b));
        return table;
    }
    return table;
})

#endif
