// Different questions about objects: how hard was it hit? What does its weapon do more of? Which effect belongs to its
// state?
//
// These versions keep what they want to change in "stores", and it is written at the end. "stores.Watch" is for the check
// against the original function: it compares these bytes as well.
// H3Native/README.md explains how to read these functions; names are guesses.

#ifdef H3_HAVE_TAG_LAYOUTS

#include "guest_call.h"
#include "objects/object_reads.h"
#include "replace.h"

#include <cstdint>
#include <optional>

PPC_EXTERN_FUNC(sub_820EBA28);  // object_get_timer_fraction_remaining
PPC_EXTERN_FUNC(sub_820E9A90);  // character_get_vitality_properties

namespace
{
    namespace objects = h3::native::objects;
    using h3::native::GuestStores;
    using h3::native::Run;
    using objects::Single;

    constexpr uint32_t kRealZero = 0x8202251C;  // 0.0
    constexpr uint32_t kRealTwo = 0x820242D8;  // 2.0
    constexpr uint32_t kTlsActors = 92;  // actor data array, 2700-byte elements
    constexpr uint32_t kActorBytes = 2700;

    uint32_t DefinitionTag(const PPCContext& ctx, uint32_t object)
    {
        return objects::RawTagAddress(objects::ObjectDefinition(ctx, object));
    }

    // Reads a float from the game's memory
    double Real(uint32_t address) { return double(objects::LoadFloat(address)); }
}

// Gives a thing (a part of the definition) for the state in which an object is.
//   In:  r3 object {+1022 where its number is}; r4 which; r5 where to put it (only if there is something but 0)
//   Out: r3 = 1, or 0 when there is none
// (name unconfirmed)
H3_REPLACE_STORES(82352358, object_get_state_block_datum, {
    uint32_t out = ctx.r5.u32;
    uint32_t data = objects::ObjectData(ctx, ctx.r3.u32);
    uint32_t datum = objects::Load32(data + uint32_t(int32_t(objects::LoadS16(data + 1022))));
    uint32_t value = objects::kNone, result = 0;
    if (datum != objects::kNone)
    {
        uint32_t tag = objects::RawTagAddress(datum);
        int32_t index = int16_t(uint16_t(ctx.r4.u32));
        // Is there one with this number?
        if (index >= 0 && index < int32_t(objects::Load32(tag + 20)))
        {
            value = objects::Load32(objects::Load32(tag + 24) + uint32_t(index) * 24 + 20);
            if (value != objects::kNone)
                result = 1;
        }
    }
    // The caller says by a number that isn't 0 that they want it
    if (objects::Load32(out) != 0)
    {
        if (run == Run::Check && out >= 0x10000)
            stores.Watch(out, 4);
        stores.Store32(out, value);
    }
    return result;
})

// Gives a number for what somebody carries, while that is in use (its time isn't over yet).
//   In:  r3 where to put it; r4 object; r5 what to give else
//   Out: r3 as it came
// (name unconfirmed)
H3_REPLACE_STORES(820F52C8, object_get_timer_block_index, {
    uint32_t out = ctx.r3.u32, object = ctx.r4.u32;
    uint16_t value = uint16_t(ctx.r5.u32);
    if (object != objects::kNone)
    {
        uint32_t header = objects::ObjectHeader(ctx, object);
        // 4099 = the bits of all kinds of units: bipeds, vehicles and giants
        if (objects::ShiftBit(objects::Load8(header + 3)) & 4099)
        {
            uint32_t other = objects::Load32(objects::Load32(header + 12) + 640);
            if (other != objects::kNone)
            {
                uint32_t tag = DefinitionTag(ctx, other);
                // Does its definition have such a number, and is there still time left?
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

// How hard something was hit: lightly, badly, or so that it dies or falls.
//   In:  r3 object; f1 and f2 how much its shield and body lost; r6 where to put 0 lightly, 1 badly, 2 the worst
//   Out: r3 is what the original leaves there
// (name unconfirmed)
H3_REPLACE_STORES(82325780, object_get_range_class, {
    uint32_t object = ctx.r3.u32, out = ctx.r6.u32;
    double a = ctx.f1.f64, b = ctx.f2.f64;
    if (run == Run::Check && out >= 0x10000)
        stores.Watch(out, 4);
    // Until we know better: 0, not much
    stores.Store32(out, 0);
    uint32_t data = objects::ObjectData(ctx, object);
    uint32_t actor = objects::Load32(data + 364);
    uint32_t result = object;
    bool found = false;
    // One controlled by the AI: their character says how much is much
    if (actor != objects::kNone)
    {
        uint32_t address = objects::Load32(objects::TlsSlot(ctx, kTlsActors) + objects::kDataArrayElements) +
            (actor & 0xFFFF) * kActorBytes;
        result = h3::native::Call(ctx, base, sub_820E9A90, objects::Load32(address + 92));
        if (result != 0)
        {
            found = true;
            // Over the larger limit, or over the smaller one? One of the two numbers is enough
            if (a > Real(result + 36) || b > Real(result + 40))
                stores.Store32(out, 2);
            else if (a > Real(result + 24) || b > Real(result + 28))
                stores.Store32(out, 1);
        }
    }
    // Else the object's definition does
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
    // Whether the object's definition has a +160 block whose first element's +4 word is value.
    bool DefinitionFirstEntryIs(const PPCContext& ctx, uint32_t object, uint32_t value)
    {
        uint32_t tag = DefinitionTag(ctx, object);
        // The first one in the list is what counts
        return int32_t(objects::Load32(tag + 160)) > 0 && objects::Load32(objects::Load32(tag + 164) + 4) == value;
    }

    // The vehicle that an object is on, if it rides in it; or else the object itself. No value for a list that is too
    // long
    std::optional<uint32_t> ObjectVehicleRoot(const PPCContext& ctx, uint32_t object)
    {
        constexpr int kMaxParents = 65536;
        uint32_t current = object;
        if (current != objects::kNone)
        {
            int steps = 0;
            for (;;)
            {
                // Go up from parent to parent, as long as the flag says that this one belongs to the next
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

// Whether an object, the vehicle it is in or the weapon it holds is of a kind. If so, doubles a number.
//   In:  r3 object; r4 kind; r5 where the number is, or 0
//   Out: r3 = 1 or 0
// (name unconfirmed)
H3_REPLACE_STORES(8251F3A0, object_scale_if_definition_matches, {
    uint32_t object = ctx.r3.u32, value = ctx.r4.u32, scale = ctx.r5.u32;
    if (object == objects::kNone)
        return 0u;
    uint32_t data = objects::ObjectData(ctx, object);
    // The object itself?
    bool match = DefinitionFirstEntryIs(ctx, object, value);
    if (!match && (objects::ShiftBit(uint32_t(int32_t(objects::LoadS8(data + 154)))) & 4099))
    {
        // 4099 = all kinds of units. Does it sit in a vehicle? That could itself be on another one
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
            // Or is it the weapon in its hands?
            int32_t slot = objects::LoadS8(data + 602);
            if (slot != -1)
            {
                uint32_t weapon = objects::Load32(data + uint32_t(slot + 152) * 4);
                if (weapon != objects::kNone)
                    match = DefinitionFirstEntryIs(ctx, weapon, value);
            }
        }
    }
    // It is: the number counts twice
    if (match && scale != 0)
    {
        if (run == Run::Check && scale >= 0x10000)
            stores.Watch(scale, 4);
        stores.StoreFloat(scale, float(Single(Real(scale) * Real(kRealTwo))));
    }
    return match ? 1u : 0u;
})

// Finds a part (region) of an object by the marker or seat it belongs to, and which look (permutation) it has now.
//   In:  r3 object; r4 model; r5 which part; r6 which look; r7 where to put the part's number; r8 where to put the
//        look's, if it is the one wanted
//   Out: r3 = address of the object's list of looks
// (name unconfirmed)
H3_REPLACE_STORES(8225A2C8, object_find_seat_marker_pair, {
    uint32_t outIndex = ctx.r7.u32, outByte = ctx.r8.u32;
    int32_t key = int32_t(ctx.r5.u32), key2 = int32_t(ctx.r6.u32);
    uint32_t tag = objects::RawTagAddress(ctx.r4.u32);
    uint32_t data = objects::ObjectData(ctx, ctx.r3.u32);
    // How large is the object's list? 8 bytes for each part, then 1 byte for its look and another one
    int32_t n = objects::LoadS16(data + 318);
    if ((objects::Load32(data + 4) >> 11) & 1)
        n -= 16;
    // So each part takes 10 bytes; this is how many there are, and where the single bytes begin
    int32_t entries = n / 10;
    uint32_t table = data + uint32_t(int32_t(objects::LoadS16(data + 320))) + uint32_t(entries * 8);
    if (run == Run::Check)
    {
        if (outIndex >= 0x10000)
            stores.Watch(outIndex, 4);
        if (outByte >= 0x10000)
            stores.Watch(outByte, 4);
    }
    // "None", as long as nothing has been found
    stores.Store32(outIndex, objects::kNone);
    stores.Store32(outByte, objects::kNone);
    // Look for the part in the model
    int32_t count = int32_t(objects::Load32(tag + 160));
    uint32_t element = objects::Load32(tag + 164);
    for (int32_t i = 0; i < count; i++, element += 20)
    {
        if (objects::LoadS8(element + 5) != key)
            continue;
        stores.Store32(outIndex, uint32_t(i));
        // The object doesn't have it
        if (i >= entries)
            return table;
        // Which look does it have now?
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
