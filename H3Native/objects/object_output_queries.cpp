// Questions about objects whose answer is more than one number: the caller gives an address where to put it.
//
// Many of them belong to "functions": a model's light, a shield's glow or the pitch of a sound can depend on a number of the
// object, which the definition names ("how open is the door", "how fast is it"). They give that number from 0 to 1, and
// whether it is above 0.
// H3Native/README.md explains how to read these functions; names are guesses.

#ifdef H3_HAVE_TAG_LAYOUTS

#include "cseries/store_overlay.h"
#include "game/game_state_layout.h"
#include "guest_call.h"
#include "objects/object_reads.h"
#include "replace.h"
#include "types/string_names.h"

#include <cmath>
#include <cstdint>
#include <cstring>
#include <optional>

namespace names = h3::native::names;  // the game's own names for parts, animations and values

PPC_EXTERN_FUNC(sub_8210DF38);  // object_group_index_get
PPC_EXTERN_FUNC(sub_820DA2E8);  // unit_get_boost: object real getter
PPC_EXTERN_FUNC(sub_8209A080);  // object_get_origin
PPC_EXTERN_FUNC(sub_820EBA28);  // object_get_timer_fraction_remaining

namespace
{
    namespace objects = h3::native::objects;
    namespace tls = h3::native::game::tls;
    using h3::native::GuestStores;
    using h3::native::Run;
    using objects::Single;

    // H3_CHECK_NATIVE watches output bytes only at plausible addresses.
    constexpr uint32_t kLowestGuestAddress = 0x10000;

    constexpr uint32_t kRealZero = 0x8202251C;  // 0.0
    constexpr uint32_t kRealOne = 0x820221FC;  // 1.0
    constexpr uint32_t kRealTenThousandth = 0x8202490C;  // 0.0001
    constexpr uint32_t kRealNineTenths = 0x820265BC;  // 0.9
    constexpr uint32_t kRealThousandth = 0x8203AA78;  // 0.001
    constexpr uint32_t kRealTwentieth = 0x82022838;  // 0.05
    constexpr uint32_t kDoubleFifteenHundredths = 0x82058850;  // 0.15000001 (64 bits)
    constexpr uint32_t kRealFifteenHundredths = 0x8202B10C;  // 0.15
    constexpr uint32_t kRealTwentyThirds = 0x82058718;  // 6.666667

    constexpr uint32_t kGlobalGameGlobals = 0x827CF604;  // the game's globals: values that count for the whole game
    constexpr uint32_t kGlobalScenario = 0x827CFF08;  // the level's definition (the "scenario")

    // Object types 0, 1 and 12 are the units: bipeds, vehicles and probably giants. One bit for each type:
    // 1 + 2 + 4096 = 4099
    constexpr uint32_t kUnitTypeMask = 4099;

    uint32_t DefinitionTag(const PPCContext& ctx, uint32_t object)
    {
        return objects::RawTagAddress(objects::Load32(objects::ObjectData(ctx, object)));
    }

    // Reads a float from the game's memory
    double Real(uint32_t address) { return double(objects::LoadFloat(address)); }

    double Double(uint32_t address)
    {
        uint64_t bits = (uint64_t(objects::Load32(address)) << 32) | objects::Load32(address + 4);
        double value;
        std::memcpy(&value, &bits, sizeof(value));
        return value;
    }

    void WatchOut(GuestStores& stores, Run run, uint32_t address, uint32_t size)
    {
        if (run == Run::Check && address >= kLowestGuestAddress)
            stores.Watch(address, size);
    }

    // Whether an object is hidden, or one that it is on. No value for a list that is too long
    std::optional<bool> HiddenWithParents(const PPCContext& ctx, uint32_t object)
    {
        for (int i = 0; i < 65536; i++)
        {
            uint32_t header = objects::ObjectHeader(ctx, object);
            uint32_t data = objects::Load32(header + 12);
            // This one is hidden
            if ((objects::Load8(header + 2) & 0x10) || (objects::Load32(data + 4) & 1))
                return true;
            // Go on with what it is attached to
            object = objects::Load32(data + 16);
            if (object == objects::kNone)
                return false;
        }
        return std::nullopt;
    }

    // How an object is to be drawn, a bit for each thing: 1 hidden, 2 to 8 and up: about its shadow, its light
    // and the like. Some only count for some types (32 bipeds, 64 crates, 128 scenery)
    uint32_t RenderFlags(const PPCContext& ctx, uint32_t object)
    {
        uint32_t header = objects::ObjectHeader(ctx, object);
        uint32_t data = objects::Load32(header + 12);
        int32_t type = objects::LoadS8(data + 154);
        uint32_t word4 = objects::Load32(data + 4), word172 = objects::Load32(data + 172);
        // 1: it is hidden (>> 20 & 1 asks for bit 20, and so on: each of the object's flags is one bit)
        uint32_t flags = ((objects::Load8(header + 2) & 0x10) || (word4 & 1)) ? 1 : 0;
        // The other bits, one after another. Two of them say "not": the bit is on when the object's flag is off
        if ((word4 >> 20) & 1)
            flags |= 2;
        if (((word4 >> 22) & 1) == 0)
            flags |= 4;
        if (objects::Load8(data + 187) & 4)
            flags |= 8;
        if ((word172 >> 21) & 1)
            flags |= 256;
        if ((word172 >> 22) & 1)
            flags |= 1024;
        if (((word4 >> 31) & 1) == 0)
            flags |= 16;
        // Some only exist for one type: a dead biped...
        if (type == 0 && ((objects::Load32(data + 276) >> 2) & 1))
            flags |= 32;
        // ... a machine...
        else if (type == 10 && ((objects::Load32(data + 352) >> 1) & 1))
            flags |= 64;
        // ... scenery
        else if (type == 6 && (objects::Load32(data + 352) & 8))
            flags |= 128;
        // A bit for each type: is it one of those in the list?
        uint32_t shift = uint32_t(type) & 63;  // slw: 32-63 give 0
        if (shift < 32 && ((1u << shift) & 7307))
            flags |= 512;
        return flags;
    }
}

// Gives how a point moves that is on something like a lift or a ship, by how that moves and turns.
//   In:  r3 object that is on it; r4 point; r5 where to put how it moves; r6 where to put how it turns; r7 1 only for
//        those with a physics world of their own; r8 1 for now, 0 for the tick before
//   Out: r3 = 1, or 0 when it isn't on anything that moves
// (name unconfirmed)
H3_REPLACE_STORES(8209FF18, object_early_mover_transform_point, {
    constexpr uint32_t kEarlyMoverBytes = 304;
    constexpr uint32_t kEarlyMoverObjects = 9728;
    uint32_t object = ctx.r3.u32, point = ctx.r4.u32, outPoint = ctx.r5.u32, outVector = ctx.r6.u32;
    bool checkDefinition = (ctx.r7.u32 & 0xFF) != 0, firstFrame = (ctx.r8.u32 & 0xFF) != 0;
    // It isn't on anything like that
    if (((objects::Load32(objects::ObjectData(ctx, object) + 172) >> 3) & 1) == 0)
        return 0u;
    // On which one is it?
    uint32_t index = h3::native::Call(ctx, base, sub_8210DF38, object);
    if (index == objects::kNone)
        return 0u;
    uint32_t movers = objects::TlsSlot(ctx, 264);
    // Find its entry
    uint32_t entry = movers + index * kEarlyMoverBytes;
    if (checkDefinition)
    {
        uint32_t mover = objects::Load32(movers + (index + kEarlyMoverObjects / 4) * 4);
        if (((objects::Load16(DefinitionTag(ctx, mover) + 2) >> 7) & 1) == 0)
            return 0u;
    }
    if (objects::Load8(entry + 265) == 0)
        return 0u;
    // What is known about now, or about the tick before: how it turns, how it moves, and its middle
    uint32_t axis = firstFrame ? entry + 12 : entry + 96;
    uint32_t origin = firstFrame ? entry : entry + 72;
    uint32_t reference = firstFrame ? entry + 24 : entry + 48;
    // From the middle to the point
    double d0 = Single(Real(point) - Real(reference));
    double d1 = Single(Real(point + 4) - Real(reference + 4));
    double d2 = Single(Real(point + 8) - Real(reference + 8));
    double a0 = Real(axis), a1 = Real(axis + 4), a2 = Real(axis + 8);
    // The farther from the middle, the faster it goes around: that is the cross product of both
    double f8 = Single(a1 * d0), f6 = Single(a2 * d1), f7 = Single(a0 * d2);
    double z = Single(a0 * d1 - f8);
    double x = Single(a1 * d2 - f6);
    double y = Single(a2 * d0 - f7);
    WatchOut(stores, run, outPoint, 12);
    WatchOut(stores, run, outVector, 12);
    stores.Store32(outPoint + 8, objects::SingleBits(z));
    stores.Store32(outPoint, objects::SingleBits(x));
    stores.Store32(outPoint + 4, objects::SingleBits(y));
    // Add how the whole thing moves
    stores.Store32(outPoint, objects::SingleBits(Single(Real(origin) + x)));
    stores.Store32(outPoint + 4, objects::SingleBits(Single(Real(origin + 4) + y)));
    stores.Store32(outPoint + 8, objects::SingleBits(Single(Real(origin + 8) + z)));
    for (uint32_t i = 0; i < 12; i += 4)
        stores.Store32(outVector + i, objects::Load32(axis + i));
    return 1u;
})

// Gives a number of a device with a certain name (a door, a lift, a switch).
//   In:  r3 object; r4 name (a string id); r6 where to put the number (0 to 1); r7 where to put whether it is above 0
//   Out: r3 = 1, or 0 when it isn't one of these
// (named after its place in the game's table of what objects consist of; see types/object_parts.md)
H3_REPLACE_STORES(82117260, device_get_function_value, {
    uint32_t object = ctx.r3.u32, outValue = ctx.r6.u32, outPositive = ctx.r7.u32;
    int32_t function = int32_t(ctx.r4.u32);
    uint32_t data = objects::ObjectData(ctx, object);
    uint32_t tag = objects::RawTagAddress(objects::Load32(data));
    const double zero = Real(kRealZero), one = Real(kRealOne);
    double value = zero;
    bool none = false;  // 821174D4: the result is 0 without the clamp
    switch (function)
    {
    // How far it is open or has moved
    case names::kPosition:
        value = Real(data + 372);
        break;
    // How much power it has
    case names::kPower:
        value = Real(data + 360);
        break;
    // How fast its power changes
    case names::kChangeInPower:
    {
        double amount = Real(data + 364);
        double scale = Real(tag + 252);
        if (amount == zero || scale == zero)
            none = true;
        else
            value = Single(std::fabs(amount) / scale);
        break;
    }
    // How fast it moves, by its definition or by a speed that was set
    case names::kChangeInPosition:
    {
        // This number is 0: there is nothing to give
        double amount = Real(data + 376);
        if (amount == zero)
        {
            none = true;
            break;
        }
        // Flag 8: a speed was set for this object
        uint32_t flags = objects::Load32(data + 352);
        double epsilon = Real(kRealTenThousandth);
        // Divide by that; a number near 0 can't be divided by
        if (flags & 8)
        {
            double scale = Real(data + 404);
            if ((flags & 0x20) || std::fabs(scale) < epsilon)
                none = true;
            else
                value = Single(std::fabs(amount) / std::fabs(scale));
        }
        else
        {
            // Else divide by the speed in its definition
            double scale = Real(tag + 260);
            if (std::fabs(scale) < epsilon)
                none = true;
            else
                value = Single(std::fabs(amount) / scale);
        }
        break;
    }
    // Whether it is locked, or has no power
    case names::kLocked:
    {
        if (Real(data + 360) == zero)
            value = one;
        if (objects::Load8(data + 154) != 7)
            break;
        // Machines that belong together share an entry (a "device group")
        uint32_t index = objects::Load32(data + 368);
        // It has none
        if (index == objects::kNone)
            break;
        uint32_t entry = objects::Load32(objects::TlsSlot(ctx, 296) + 68) + (index & 0xFFFF) * 12;
        uint32_t flags = objects::Load32(data + 552);
        if (flags & (1 | 4 | 8 | 0x80))
            value = one;
        uint16_t entryFlags = objects::Load16(entry + 2);
        if ((entryFlags & 1) && (entryFlags & 2))
            value = one;
        // All the way at 1 already, or flag 0x10 is on: there is nothing to tell
        if (Real(data + 372) == one || (flags & 0x10))
            none = true;
        break;
    }
    // How far a pause has gone, before it closes again
    case names::kDelay:
    {
        double seconds = Real(tag + 376);
        if (!(seconds > zero))
        {
            none = true;
            break;
        }
        double ticks = Single(double(objects::LoadS16(data + 380)));
        double secondsPerTick = Real(objects::TlsSlot(ctx, tls::kGameTimeGlobals) + 8);
        value = Single(Single(secondsPerTick * ticks) / seconds);
        break;
    }
    // Whether it is not open yet
    case names::kLoop:
        value = Real(data + 372) > Real(kRealNineTenths) ? 0.0 : 1.0;
        break;
    default:
        return 0u;
    }
    // Between 0 and 1
    if (none)
        value = zero;
    else if (value > zero)
        value = value < one ? value : one;
    else
        value = zero;
    // Hand out the number, and whether it is more than 0
    WatchOut(stores, run, outValue, 4);
    WatchOut(stores, run, outPositive, 1);
    stores.Store32(outValue, objects::SingleBits(value));
    stores.Store8(outPositive, value > zero ? 1 : 0);
    return 1u;
})

// Gives the ten numbers that say how much damage an object does when it runs into something (its "collision damage"). A vehicle
// that boosts can have other ones.
//   In:  r3 object; r4 where to put them
//   Out: r3 = 1, or 0 when there are none
// (name unconfirmed)
H3_REPLACE_STORES(82262000, object_get_collision_damage_numbers, {
    uint32_t object = ctx.r3.u32, out = ctx.r4.u32;
    uint32_t header = objects::ObjectHeader(ctx, object);
    uint32_t data = objects::Load32(header + 12);
    uint32_t tag = objects::RawTagAddress(objects::Load32(data));
    const double zero = Real(kRealZero);
    uint32_t datum = objects::Load32(tag + 96);
    // A unit can have a second set, for while it boosts (+716: "boost collision damage")
    if (objects::ShiftBit(objects::Load8(header + 3)) & kUnitTypeMask)
    {
        uint32_t whileBoosting = objects::Load32(tag + 716);
        if (whileBoosting != objects::kNone)
        {
            h3::native::Call(ctx, base, sub_820DA2E8, object);
            if (!(ctx.f1.f64 == zero))
                datum = whileBoosting;
        }
    }
    // What isn't given is taken from the game's globals
    uint32_t fallback = objects::Load32(objects::Load32(kGlobalGameGlobals) + 1336);
    uint32_t words[10];
    WatchOut(stores, run, out, 40);
    // It names a definition: take its ten numbers
    if (datum != objects::kNone)
    {
        uint32_t source = objects::RawTagAddress(datum);
        for (uint32_t i = 0; i < 10; i++)
        {
            words[i] = objects::Load32(source + i * 4);
            stores.Store32(out + i * 4, words[i]);
        }
        // Those that are 0 or less count as "not given"
        if (fallback != objects::kNone)
        {
            uint32_t defaults = objects::RawTagAddress(fallback);
            for (uint32_t i = 0; i < 10; i++)
            {
                float value;
                std::memcpy(&value, &words[i], sizeof(value));
                if (double(value) > zero)
                    continue;
                // Take the usual one instead
                words[i] = objects::FloatRegisterBits(objects::Load32(defaults + i * 4));
                stores.Store32(out + i * 4, words[i]);
            }
        }
    }
    else
    {
        // It names none: take all ten from the game's globals
        if (fallback == objects::kNone)
            return 0u;
        uint32_t source = objects::RawTagAddress(fallback);
        // Copy them, and keep them here too for the calculation below
        for (uint32_t i = 0; i < 10; i++)
        {
            words[i] = objects::Load32(source + i * 4);
            stores.Store32(out + i * 4, words[i]);
        }
    }
    auto real = [&](uint32_t i) {
        float value;
        std::memcpy(&value, &words[i], sizeof(value));
        return double(value);
    };
    // Two of them are the beginning of a range and have to be less than its end
    double margin = Real(kRealThousandth);
    double f10 = real(3), f12 = real(7);
    double f11 = Single(f10 - margin);
    // Take the beginning as it is, or a thousandth less than the end if it is too large
    uint32_t bits2 = objects::SingleBits(f11);
    if (real(2) < f11)
        f11 = real(2), bits2 = objects::FloatRegisterBits(words[2]);
    // The same for the second range
    double f13 = Single(f12 - margin);
    uint32_t bits6 = objects::SingleBits(f13);
    if (real(6) < f13)
        f13 = real(6), bits6 = objects::FloatRegisterBits(words[6]);
    stores.Store32(out + 8, bits2);
    stores.Store32(out + 24, bits6);
    // A script can change how strong it is: 20 is normal
    uint8_t scale = objects::Load8(data + 183);
    if (scale == 0)
        return 1u;
    // A twentieth of the number, so that 20 comes out as 1. Then multiply all four strengths by it
    double factor = Single(Single(double(scale)) * Real(kRealTwentieth));
    stores.Store32(out + 8, objects::SingleBits(Single(f11 * factor)));
    stores.Store32(out + 12, objects::SingleBits(Single(f10 * factor)));
    stores.Store32(out + 24, objects::SingleBits(Single(f13 * factor)));
    stores.Store32(out + 28, objects::SingleBits(Single(f12 * factor)));
    return 1u;
})

// Gives a number about how a vehicle drives or flies, with a certain name.
//   In:  r3 the vehicle's state {+4, +8 speed, +16 speed to the side}; r4 vehicle; r5 name (a string id); r6 where
//        to put it
//   Out: r3 = 1, or 0 when it isn't one of these
// (name unconfirmed)
H3_REPLACE_STORES(82373B80, object_get_physics_function_value, {
    uint32_t state = ctx.r3.u32, object = ctx.r4.u32, out = ctx.r6.u32;
    int32_t function = int32_t(ctx.r5.u32);
    uint32_t data = objects::ObjectData(ctx, object);
    uint32_t entry = objects::Load32(objects::RawTagAddress(objects::Load32(data)) + 836);
    uint32_t bits;
    // How strongly it pushes
    if (function == 555)
        bits = objects::FloatRegisterBits(objects::Load32(state + 4));
    // How fast, forward or to the side: the larger one counts, each compared with its most
    else if (function == 558)
    {
        double zero = Real(kRealZero), epsilon = Real(kRealThousandth);
        double f11 = zero, f0 = zero;
        // Forward: how fast, divided by the most it can. If the most is 0, the answer stays 0
        double divisor = std::fabs(Real(entry + 20));
        if (std::fabs(divisor) > epsilon)
            f11 = Single(std::fabs(Real(state + 8)) / divisor);
        // To the side: the same
        divisor = std::fabs(Real(entry + 36));
        if (std::fabs(divisor) > epsilon)
            f0 = Single(std::fabs(Real(state + 16)) / divisor);
        // The larger one of the two
        bits = objects::SingleBits(f11 > f0 ? f11 : f0);
    }
    // How fast it really moves, times how strongly it pushes. By Pythagoras
    else if (function == 559)
    {
        double zero = Real(kRealZero), epsilon = Real(kRealThousandth);
        double divisor = Real(entry + 20);
        double f13 = zero;
        // Never divide by 0
        if (std::fabs(divisor) > epsilon)
        {
            // The length of the speed, divided by the greatest speed
            double y = Real(data + 124);
            double sum = Single(y * y);
            double x = Real(data + 120), z = Real(data + 128);
            sum = Single(x * x + sum);
            sum = Single(z * z + sum);
            f13 = Single(Single(std::sqrt(sum)) / divisor);
        }
        if (!(std::fabs(Double(kDoubleFifteenHundredths)) > epsilon))
            bits = objects::SingleBits(zero);
        else
        {
            // Up to 0.15 it counts as 0; from there on to 0.3 it goes up to 1
            f13 = Single(Real(state + 4) * f13 - Real(kRealFifteenHundredths));
            bits = objects::SingleBits(Single(f13 * Real(kRealTwentyThirds)));
        }
    }
    else
        return 0u;
    WatchOut(stores, run, out, 4);
    stores.Store32(out, bits);
    return 1u;
})

// Gives of what a part of an object consists (metal, flesh...).
//   In:  r3 where to put it; r4 object, or NONE; r5 which of its materials
//   Out: r3 as it came
// (name unconfirmed)
H3_REPLACE_STORES(820C1DC8, object_get_material_type, {
    constexpr uint32_t kDefault = 0x827832DC;  // what is taken when there is none
    uint32_t out = ctx.r3.u32, object = ctx.r4.u32, index = ctx.r5.u32;
    WatchOut(stores, run, out, 2);
    // Begin with "nothing special"
    stores.Store16(out, objects::Load16(kDefault));
    if (object == objects::kNone)
        return out;
    uint32_t model = objects::Load32(DefinitionTag(ctx, object) + 64);
    if (model == objects::kNone)
        return out;
    stores.Store16(out, objects::Load16(objects::Load32(objects::RawTagAddress(model) + 128) + index * 20 + 16));
    return out;
})

// Gives of what a place consists that was hit: on a model, or on the level.
//   In:  r3 where to put it; r4 the hit {+24 BSP, +28 which material, +32 model, or NONE}
//   Out: r3 as it came
// (name unconfirmed)
H3_REPLACE_STORES(82106610, hit_get_material_type, {
    constexpr uint32_t kDefault = 0x82A430D4;  // what is taken when nobody says
    uint32_t out = ctx.r3.u32, reference = ctx.r4.u32;
    WatchOut(stores, run, out, 2);
    // Begin with "nothing special"
    stores.Store16(out, objects::Load16(kDefault));
    uint32_t datum = objects::Load32(reference + 32);
    int32_t index = objects::LoadS16(reference + 28);
    // On a model
    if (datum != objects::kNone)
    {
        uint32_t element = objects::Load32(objects::RawTagAddress(datum) + 128) + uint32_t(index) * 20;
        stores.Store16(out, objects::Load16(element + 16));
        return out;
    }
    if (index == -1)
        return out;
    // On the level
    int32_t bsp = objects::LoadS16(reference + 24);
    uint32_t structures = objects::Load32(objects::Load32(kGlobalScenario) + 24);
    uint32_t sbsp = objects::RawTagAddress(objects::Load32(structures + uint32_t(bsp) * 108 + 12));
    stores.Store16(out, objects::Load16(objects::Load32(sbsp + 40) + uint32_t(index) * 24 + 16));
    return out;
})

namespace
{
    // sub_82327B38: whether seat (s16) of the unit's definition (+672 count,
    // +676 seats of 228 bytes) has flag bit.
    uint32_t UnitSeatHasFlag(const PPCContext& ctx, uint32_t unit, uint32_t seat, uint32_t bit)
    {
        int32_t index = int16_t(uint16_t(seat));
        uint32_t tag = DefinitionTag(ctx, unit);
        // There is no such seat
        if (index < 0 || index >= int32_t(objects::Load32(tag + 672)))
            return 0;
        uint32_t flags = objects::Load32(objects::Load32(tag + 676) + uint32_t(index) * 228);
        return (flags & objects::ShiftBit(bit)) != 0 ? 1 : 0;
    }

    // Adds a unit to a list, and then all units that are on it: riders, for example. Not those who sit in a seat
    // where one can't be hit alone. The list can hold 512
    uint32_t CollectUnits(const PPCContext& ctx, uint32_t object, uint32_t list, int32_t& count, GuestStores& stores)
    {
        constexpr int32_t kMaximum = 512;
        constexpr uint32_t kSeatFlag = 11;
        uint32_t header = objects::ObjectHeader(ctx, object);
        uint32_t data = objects::Load32(header + 12);
        uint32_t r3 = objects::Load32(data + 16);  // parent
        uint32_t child = objects::Load32(data + 12);
        bool add = true;
        // It is attached to something: only add it when it sits in a seat, and not if it has only jumped on
        // (boarding)
        if (r3 != objects::kNone)
        {
            uint16_t seat = objects::Load16(data + 582);
            if ((objects::ShiftBit(objects::Load8(header + 3)) & kUnitTypeMask) == 0 || seat == 0xFFFF)
                add = false;
            else
            {
                r3 = UnitSeatHasFlag(ctx, r3, seat, kSeatFlag);
                add = r3 == 0;
            }
        }
        // The list begins with how many are in it
        if (add && count != kMaximum)
        {
            count++;
            stores.Store32(list, uint32_t(count));
            stores.Store32(list + uint32_t(count) * 4, object);
        }
        // The same for all units attached to it: the function calls itself
        while (child != objects::kNone)
        {
            uint32_t childHeader = objects::ObjectHeader(ctx, child);
            uint32_t childData = objects::Load32(childHeader + 12);
            if (objects::ShiftBit(objects::Load8(childHeader + 3)) & kUnitTypeMask)
                r3 = CollectUnits(ctx, child, list, count, stores);
            child = objects::Load32(childData + 8);
        }
        return r3;
    }
}

// Adds a unit and everybody who sits in it to a list.
//   In:  r3 unit; r4 list {how many, then the objects}, 512 at most
//   Out: r3 is what the original leaves there
// (name unconfirmed)
H3_REPLACE_STORES(82261D50, object_collect_unit_tree, {
    uint32_t list = ctx.r4.u32;
    // The list may have some already; new ones come after them
    int32_t count = int32_t(objects::Load32(list));
    int32_t start = count;
    // Add the unit, and go through all that sit in it, and in those
    uint32_t r3 = CollectUnits(ctx, ctx.r3.u32, list, count, stores);
    // When we are being checked: compare the whole list, too
    if (run == Run::Check && list >= kLowestGuestAddress && start >= 0 && count >= start && count <= 512)
        stores.Watch(list, 4 + uint32_t(count) * 4);
    return r3;
})

// Gives the pill (a cylinder with round ends) that stands for a biped when it collides: its lower end, how long and
// how wide.
//   In:  r3 biped; r4 where to put the lower end; r5 where to put the length; r6 where to put the radius
//   Out: r3 = r4
// (name unconfirmed)
H3_REPLACE_STORES(8210AB90, biped_get_collision_pill, {
    constexpr uint32_t kRealTwo = 0x820242D8;  // 0x82020000 + 17112 (2)
    uint32_t object = ctx.r3.u32, outPoint = ctx.r4.u32, outReal = ctx.r5.u32, outHeight = ctx.r6.u32;
    uint32_t data = objects::ObjectData(ctx, object);
    uint32_t tag = objects::RawTagAddress(objects::Load32(data));
    uint32_t point[3];
    {
        // Where does it stand?
        h3::native::GuestFrame frame(ctx, base, 16);
        h3::native::Call(ctx, base, sub_8209A080, object, frame.Address(0));
        for (uint32_t i = 0; i < 3; i++)
            point[i] = objects::Load32(frame.Address(i * 4));
    }
    WatchOut(stores, run, outPoint, 12);
    WatchOut(stores, run, outReal, 4);
    WatchOut(stores, run, outHeight, 4);
    // Give back the place
    for (uint32_t i = 0; i < 3; i++)
        stores.Store32(outPoint + i * 4, point[i]);
    uint32_t flags = objects::Load32(tag + 908);
    // The pill's end is in the middle of its round part: one radius above the ground
    if ((flags & 1) == 0)
    {
        float z;
        std::memcpy(&z, &point[2], sizeof(z));
        stores.Store32(outPoint + 8, objects::SingleBits(Single(Real(tag + 920) + double(z))));
    }
    double zero = Real(kRealZero);
    uint32_t height = objects::FloatRegisterBits(objects::Load32(tag + 920));
    // This one is a ball: it has no length
    if (flags & 2)
    {
        stores.Store32(outReal, objects::SingleBits(zero));
        stores.Store32(outHeight, height);
        return outPoint;
    }
    // Crouching, or standing?
    double blend = ((objects::Load32(data + 372) >> 22) & 1) ? Real(kRealOne) : zero;
    double low = Real(tag + 912);
    double range = Single(Real(tag + 916) - low);
    double value = Single(range * blend + low);
    // The height, less a radius at both ends
    value = Single(-(Real(tag + 920) * Real(kRealTwo) - value));
    stores.Store32(outReal, objects::SingleBits(value));
    stores.Store32(outReal, objects::SingleBits(value > zero ? value : zero));
    stores.Store32(outHeight, height);
    return outPoint;
})

// Works out for which mode and weapon to look for an animation.
//   In:  r3 animation state {+124 graph, +132 its present ones}; r4 to r7 mode, class of weapon, weapon, and one
//        more; 226 for the present one, 1 for "any"; r8 where to put the four
//   Out: r3 = the graph's entry for the weapon, or 0
// (name unconfirmed)
H3_REPLACE_STORES(820E8710, object_animation_modes_resolve, {
    constexpr int32_t kFromSource = 226;
    uint32_t source = ctx.r3.u32, out = ctx.r8.u32;
    if (out + 16 > source + 124 && out < source + 148)
        return std::nullopt;  // the stores would change what it reads
    int32_t modes[4] = { int32_t(ctx.r4.u32), int32_t(ctx.r5.u32), int32_t(ctx.r6.u32), int32_t(ctx.r7.u32) };
    WatchOut(stores, run, out, 16);
    for (uint32_t i = 0; i < 4; i++)
        stores.Store32(out + i * 4, uint32_t(modes[i]));
    int32_t mode = modes[0];
    bool fromSourceNone = false;
    // 226: take the present one
    if (mode == kFromSource)
    {
        mode = int32_t(objects::Load32(source + 132));
        stores.Store32(out, uint32_t(mode));
        fromSourceNone = mode == -1;
    }
    if (fromSourceNone || mode == 1)
        // 138 is "combat", the usual mode
        stores.Store32(out, 138u);
    // 135 is the usual class of weapon
    int32_t mode1 = modes[1];
    if (modes[1] == kFromSource)
    {
        mode1 = int32_t(objects::Load32(source + 136));
        stores.Store32(out + 4, uint32_t(mode1));
    }
    if (mode1 == 1 || mode1 == -1)
    {
        mode1 = 135;
        stores.Store32(out + 4, 135u);
    }
    // 200 is the usual weapon ("unarmed", probably)
    int32_t mode2 = modes[2];
    if (modes[2] == kFromSource)
    {
        mode2 = int32_t(objects::Load32(source + 140));
        stores.Store32(out + 8, uint32_t(mode2));
    }
    if (mode2 == 1 || mode2 == -1)
    {
        mode2 = 200;
        stores.Store32(out + 8, 200u);
    }
    // Find the entry for mode 2. The table is sorted: look in the middle, then go on in the half where it has to be
    uint32_t block = objects::RawTagAddress(objects::Load32(source + 124)) + 140;
    uint32_t found = 0;
    {
        // The graph can say to which class a weapon belongs. The list is sorted, so search by halves
        // "low" and "high" are the ends of the part that is still to be searched
        int32_t low = 0, high = int32_t(objects::Load32(block)) - 1;
        uint32_t elements = objects::Load32(block + 4);
        bool last = false;
        do
        {
            if (last || high < low)
                break;
            // Look in the middle, and go on in the half where it has to be
            int32_t middle = (high + low) >> 1;
            last = high - low == 0;
            uint32_t element = elements + uint32_t(middle) * 8;
            // Is it this one? Else leave out the half where it can't be
            int32_t key = int32_t(objects::Load32(element));
            if (key == mode2)
                found = element;
            else if (key > mode2)
                high = middle - 1;
            else
                low = middle + 1;
        } while (found == 0);
    }
    if (found != 0)
    {
        int32_t value = int32_t(objects::Load32(found + 4));
        // 486 is "a weapon in each hand": that stays
        if (value != -1 && value != names::kAny && mode1 != names::kDual)
            mode1 = value;
    }
    stores.Store32(out + 4, uint32_t(mode1));
    // 12 is the usual one
    int32_t mode3 = modes[3];
    if (modes[3] == kFromSource)
    {
        mode3 = int32_t(objects::Load32(source + 144));
        stores.Store32(out + 12, uint32_t(mode3));
        if (mode3 == -1)
        {
            mode3 = 12;
            stores.Store32(out + 12, 12u);
        }
    }
    // 1 is turned into the usual one, too
    if (mode3 == 1)
        stores.Store32(out + 12, 12u);
    return found;
})

PPC_EXTERN_FUNC(sub_8209CB80);  // object_get_velocities (r3 object, r4 out linear, r5 out angular)

// Whether an object moves so fast that it is seen on the radar. Whoever crouches or walks slowly isn't.
//   In:  r3 object
//   Out: r3 = 1 or 0
// (name unconfirmed)
H3_REPLACE_INT(821342C8, object_is_moving, {
    constexpr uint32_t kRealHalf = 0x82022DC0;  // 0.5
    constexpr uint32_t kRealThird = 0x820340AC;  // 0.33
    constexpr uint32_t kRealLimitScale = 0x82000A78;  // 1.05
    constexpr uint32_t kRealSlow = 0x82042914;  // 0.03
    uint32_t object = ctx.r3.u32;
    uint32_t data = objects::ObjectData(ctx, object);
    double speed = Real(kRealZero);
    // A player's body (4099 is the bits of all unit types)
    auto unitWithRider = [&] {
        return (objects::ShiftBit(uint32_t(int32_t(objects::LoadS8(data + 154)))) & kUnitTypeMask) != 0 &&
            objects::Load32(data + 380) != objects::kNone;
    };
    if (((objects::Load32(data + 172) >> 9) & 1) == 0)
    {
        double vx, vy, vz;
        {
            h3::native::GuestFrame frame(ctx, base, 16);
            h3::native::Call(ctx, base, sub_8209CB80, object, frame.Address(0), 0u);
            vx = Real(frame.Address(0)), vy = Real(frame.Address(4)), vz = Real(frame.Address(8));
        }
        // Up and down only counts for a third
        double f12 = Single(vz * Real(kRealThird));
        double f13 = vx, f0 = vy;
        // Whoever crouches may be twice as fast
        if (unitWithRider() && ((objects::Load32(data + 372) >> 22) & 1))
        {
            double half = Real(kRealHalf);
            f13 = Single(vx * half);
            f0 = Single(vy * half);
        }
        f13 = Single(f13 * f13);
        f0 = Single(f0 * f0 + f13);
        f0 = Single(f12 * f12 + f0);
        // By Pythagoras
        speed = Single(std::sqrt(f0));
    }
    if (unitWithRider())
    {
        // A little more than the speed for walking slowly
        double limit = Real(objects::Load32(objects::Load32(kGlobalGameGlobals) + 348) + 20);
        return speed < Single(limit * Real(kRealLimitScale)) ? 0u : 1u;
    }
    return !(speed < Real(kRealSlow)) ? 1u : 0u;
})

namespace
{
    // The weapon in the hands of a unit, or else of one that is on it, for vehicles whose driver shoots with
    // their own weapon. It calls itself for each of them. No value when that goes too deep
    std::optional<uint32_t> FindSeatedObjectWord(const PPCContext& ctx, GuestStores& stores, uint32_t object, uint32_t out,
        int depth)
    {
        constexpr int kMaxDepth = 64;
        if (depth > kMaxDepth)
            return std::nullopt;
        uint32_t data = objects::ObjectData(ctx, object);
        // Which weapon is in the right hand? +608 is where the four weapons are, that is 152 words
        int32_t slot = objects::LoadS8(data + 602);
        uint32_t value = objects::kNone;
        if (slot != -1)
            value = objects::Load32(data + uint32_t(slot + 152) * 4);
        if (value != objects::kNone)
        {
            if (out != 0)
                stores.Store32(out, object);
            return value;
        }
        // None: look at the turrets that belong to it. 4099 is the bits of all unit types
        for (uint32_t child = objects::Load32(data + 12); child != objects::kNone;)
        {
            uint32_t childData = objects::ObjectData(ctx, child);
            uint32_t type = uint32_t(int32_t(objects::LoadS8(childData + 154)));
            if ((objects::ShiftBit(type) & kUnitTypeMask) != 0 &&
                ((objects::Load32(objects::RawTagAddress(objects::Load32(childData)) + 248) >> 27) & 1) != 0)
            {
                std::optional<uint32_t> found = FindSeatedObjectWord(ctx, stores, child, out, depth + 1);
                if (!found || *found != objects::kNone)
                    return found;
            }
            // Not in this one: go on with the next object that hangs on the same parent
            child = objects::Load32(childData + 8);
        }
        return objects::kNone;
    }
}

// Gives the weapon a unit fires: its own, or that of a turret that belongs to it.
//   In:  r3 unit; r4 where to put who holds it, or 0
//   Out: r3 = weapon, or NONE
// (name unconfirmed)
H3_REPLACE_STORES(8209A2C8, object_find_seat_value, {
    uint32_t out = ctx.r4.u32;
    if (out != 0)
        WatchOut(stores, run, out, 4);
    return FindSeatedObjectWord(ctx, stores, ctx.r3.u32, out, 0);
})

// Whether a unit is seen from outside (third person), and why.
//   In:  r3 unit; r4 where to put why: 0 nothing, 1 it boards a vehicle, 2 it sits in one, 3 it gets in or out, 4 it
//        holds a torn-off turret
//   Out: r3 = 1 or 0
// (name unconfirmed)
H3_REPLACE_STORES(8209A3C8, unit_is_seen_in_third_person, {
    constexpr uint32_t kSeatLabels = 0x8273D504;  // names of five ways to hold a weapon
    uint32_t object = ctx.r3.u32, out = ctx.r4.u32;
    WatchOut(stores, run, out, 4);
    stores.Store32(out, 0);
    uint32_t mode = 0, result = 0;
    if (object == objects::kNone)
        return 0u;
    uint32_t data = objects::ObjectData(ctx, object);
    uint32_t parent = objects::Load32(data + 16);
    // It sits in something
    if (parent != objects::kNone)
    {
        uint32_t parentData = objects::ObjectData(ctx, parent);
        uint32_t entry = data + uint32_t(int32_t(objects::LoadS16(data + 336)));
        uint32_t label = objects::kNone;
        if ((objects::Load16(entry + 128) >> 6) & 1)
            label = objects::Load32(entry + 144);
        uint32_t seatFlag6 = 0;
        // What does the seat say?
        if (objects::ShiftBit(uint32_t(int32_t(objects::LoadS8(parentData + 154)))) & kUnitTypeMask)
        {
            int32_t seat = objects::LoadS16(data + 582);
            // Its place in the vehicle, -1 for none. Each seat has 228 bytes in the vehicle's
            // definition
            if (seat != -1)
            {
                uint32_t tag = objects::RawTagAddress(objects::Load32(parentData));
                uint32_t flags = objects::Load32(objects::Load32(tag + 676) + uint32_t(seat) * 228);
                seatFlag6 = (flags >> 6) & 1;
                if ((flags >> 4) & 1)
                    result = 1;
            }
        }
        if (seatFlag6 == 0)
            mode = 2;
        else
        {
            // sub_820ED230(object)
            // Is it one of the animations for boarding?
            uint32_t header = objects::ObjectHeader(ctx, object);
            uint32_t own = objects::Load32(header + 12);
            uint32_t ownLabel = objects::Load32(own + uint32_t(int32_t(objects::LoadS16(own + 336))) + 144);
            bool listed = false;
            // A biped, vehicle or other unit has a list of five; anything else has only the one
            if (objects::ShiftBit(objects::Load8(header + 3)) & kUnitTypeMask)
            {
                for (uint32_t i = 0; i < 5 && !listed; i++)
                    listed = objects::Load32(kSeatLabels + i * 4) == ownLabel;
            }
            else
                listed = ownLabel == 84;
            if (listed)
                mode = 1;
            // 85 and 1190 are special cases; everything else is a usual one
            else
                mode = (label == 85 || label == 1190) ? 3 : 2;
        }
        stores.Store32(out, mode);
    }
    // Which weapon is in the right hand? +608 is where the four weapons are, that is 152 words
    int32_t slot = objects::LoadS8(data + 602);
    if (slot != -1)
    {
        uint32_t held = objects::Load32(data + uint32_t(slot + 152) * 4);
        // Does the weapon's definition have the bit for this? Then the answer is 4
        if (held != objects::kNone && ((objects::Load32(DefinitionTag(ctx, held) + 428) >> 21) & 1))
        {
            stores.Store32(out, 4);
            return 1u;
        }
    }
    if (mode == 1 || mode == 3 || mode == 4)
        return 1u;
    return result;
})

// Gives the form of a light: a ball, or a cone like a torch's.
//   In:  r3 light; r4 where to put it (124 bytes: kind, then five numbers)
//   Out: r3 as r4 came
// (name unconfirmed)
H3_REPLACE_STORES(821105C0, light_get_shape, {
    uint32_t out = ctx.r4.u32;
    uint32_t light = objects::DataArrayElement(ctx, tls::kLights, ctx.r3.u32, 228);
    uint32_t volumeIndex = objects::Load32(light + 8);
    uint32_t tag = objects::RawTagAddress(objects::Load32(light + 4));
    uint32_t volume = 0;
    // The level can have placed it, and give it another form
    if (volumeIndex != objects::kNone)
    {
        uint32_t element = objects::Load32(objects::Load32(kGlobalScenario) + 468) + volumeIndex * 140;
        if (objects::Load16(element + 94) & 1)
            volume = element;
    }
    // The sources of out +4..+20 (the sphere's two radius stores in the original's order: tag +8 to out +8 then +4,
    // volume +136 to +4 then
    // +8).
    uint32_t type = uint32_t(int32_t(objects::LoadS16(volume ? volume + 92 : tag + 4)));
    uint32_t sources[5];
    if (volume)
        sources[0] = volume + 120, sources[1] = volume + 124, sources[2] = volume + 128, sources[3] = volume + 132,
        sources[4] = volume + 136;
    else
        sources[0] = tag + 12, sources[1] = tag + 16, sources[2] = tag + 20, sources[3] = tag + 8, sources[4] = tag + 8;
    WatchOut(stores, run, out, 124);
    // memset (sub_8258E5C0): bytes up to a word boundary, then words.
    // Empty the whole record: single bytes up to the next multiple of 4, then words
    uint32_t head = (4 - (out & 3)) & 3;
    for (uint32_t i = 0; i < head; i++)
        stores.Store8(out + i, 0);
    for (uint32_t i = head; i + 4 <= 124; i += 4)
        stores.Store32(out + i, 0);
    for (uint32_t i = head + ((124 - head) & ~3u); i < 124; i++)
        stores.Store8(out + i, 0);
    stores.Store32(out, type);
    auto bits = [](uint32_t address) { return objects::FloatRegisterBits(objects::Load32(address)); };
    // A ball: only its radius
    if (type == 0)
    {
        uint32_t radius = bits(sources[4]);
        stores.Store32(out + (volume ? 4 : 8), radius);
        stores.Store32(out + (volume ? 8 : 4), radius);
        return out;
    }
    // A cone: how wide it is at its beginning (not 0), its proportions, its angle, how far it goes
    uint32_t nearWidth = bits(sources[0]);
    if (!(Real(sources[0]) > Real(kRealTenThousandth)))
        nearWidth = bits(kRealTenThousandth);
    stores.Store32(out + 4, nearWidth);
    for (uint32_t i = 1; i < 5; i++)
        stores.Store32(out + 4 + i * 4, bits(sources[i]));
    return out;
})

// Notes whether a unit holds one weapon or two, and whether it can use them where it sits.
//   In:  r3 unit; r4 where to put it (12 bytes: +8 one weapon, +9 two, +10 its seat doesn't allow it, or so)
//   Out: r3 as it came
// (name unconfirmed)
H3_REPLACE_STORES(8212F438, object_get_weapon_slot_flags, {
    uint32_t object = ctx.r3.u32, out = ctx.r4.u32;
    WatchOut(stores, run, out, 12);
    // Three single bytes, stored as one word: the check compares stores of the same size
    stores.Store32(out, 0);
    stores.Store32(out + 4, 0);
    uint8_t bytes[4] = { 0, 0, 0, 0 };
    auto finish = [&] {
        stores.Store32(out + 8, (uint32_t(bytes[0]) << 24) | (uint32_t(bytes[1]) << 16) | (uint32_t(bytes[2]) << 8));
        return object;
    };
    uint32_t data = objects::ObjectData(ctx, object);
    // Which weapon is in this hand? +608 is where the four weapons are, that is 152 words
    auto slotHolds = [&](uint32_t offset) {
        int32_t slot = objects::LoadS8(data + offset);
        return slot != -1 && objects::Load32(data + uint32_t(slot + 152) * 4) != objects::kNone;
    };
    if (slotHolds(602))
        bytes[slotHolds(603) ? 1 : 0] = 1;
    // What does its seat say? 228 bytes for each seat
    uint32_t parent = objects::Load32(data + 16);
    if (parent == objects::kNone)
        return finish();
    int32_t seat = objects::LoadS16(data + 582);
    if (seat == -1)
        return finish();
    uint32_t flags = objects::Load32(objects::Load32(DefinitionTag(ctx, parent) + 676) + uint32_t(seat) * 228);
    // Bit 5 of the seat says "not", so turn it around
    bytes[2] = uint8_t((~flags >> 5) & 1);
    return finish();
})

// Gives how strongly the controller vibrates, or the screen flashes, for damage: by who gets it and of what kind it
// is.
//   In:  r3 object; r4 where to put the kind; r5 where to put how strong; r6 and r7 what sort of damage; f1 how
//        much
//   Out: r3 = type of object
// (name unconfirmed)
H3_REPLACE_STORES(82258740, object_get_damage_reaction, {
    constexpr uint32_t kScale = 0x82022DB8;  // 0.4
    constexpr uint32_t kMinimum = 0x82022DBC;  // 0.1
    constexpr uint32_t kBipedScale = 0x8203385C;  // 0.2
    constexpr uint32_t kVehicleReal = 0x8203AA48;  // 0.025
    uint32_t outType = ctx.r4.u32, outReal = ctx.r5.u32;
    int32_t mode = int32_t(ctx.r6.u32), damage = int32_t(ctx.r7.u32);
    double scale = ctx.f1.f64;
    WatchOut(stores, run, outType, 4);
    WatchOut(stores, run, outReal, 4);
    uint32_t header = objects::ObjectHeader(ctx, ctx.r3.u32);
    uint32_t data = objects::Load32(header + 12);
    uint32_t type = objects::Load8(header + 3);
    // Two sorts always give the same
    if (mode == 7 || mode == 6)
    {
        stores.Store32(outType, 0);
        stores.Store32(outReal, objects::SingleBits(Single(scale * Real(kScale))));
        return type;
    }
    stores.Store32(outType, 5);
    double value = Single(scale * Real(kScale));
    stores.Store32(outReal, objects::SingleBits(value));
    // In the campaign at least a little
    if (objects::Load32(objects::TlsSlot(ctx, 128) + 16) == 1)
    {
        double minimum = Real(kMinimum);
        if (!(value > minimum))
            value = minimum;
        stores.Store32(outReal, objects::SingleBits(value));
    }
    uint32_t mask = objects::ShiftBit(type);
    // A biped that isn't dead
    if (mask & 1)
    {
        if ((objects::Load32(data + 276) >> 2) & 1)
            return type;
        stores.Store32(outType, 7);
        stores.Store32(outReal, objects::SingleBits(Single(scale * Real(kBipedScale))));
        return type;
    }
    // A weapon or equipment
    if (mask & 0xC)
    {
        stores.Store32(outType, 5);
        return type;
    }
    // A vehicle; some kinds always give the same
    if (mask & 2)
    {
        stores.Store32(outType, 5);
        if (((objects::Load32(objects::RawTagAddress(objects::Load32(data)) + 780) >> 11) & 1) == 0)
            return type;
        stores.Store32(outReal, objects::FloatRegisterBits(objects::Load32(kVehicleReal)));
        return type;
    }
    // These two kinds of damage count as kind 3
    if (damage == 17 || damage == 18)
        stores.Store32(outType, 3);
    return type;
})

// Gives a number of a piece of equipment that has to do with time, with a certain name.
//   In:  r3 object; r4 name (a string id); r6 where to put the number (0 to 1); r7 where to put whether it is above 0
//   Out: r3 = 1, or 0 when it isn't one of these
// (named after its place in the game's table of what objects consist of; see types/object_parts.md)
H3_REPLACE_STORES(820EC0F8, equipment_get_function_value, {
    constexpr uint32_t kScale = 0x8203385C;  // 0.2
    uint32_t object = ctx.r3.u32, outValue = ctx.r6.u32, outFlag = ctx.r7.u32;
    int32_t function = int32_t(ctx.r4.u32);
    double zero = Real(kRealZero), one = Real(kRealOne);
    uint32_t data = objects::ObjectData(ctx, object);
    uint32_t time = objects::TlsSlot(ctx, tls::kGameTimeGlobals);
    // Ticks times seconds per tick
    auto seconds = [&](uint32_t since) {
        int32_t ticks = int32_t(objects::Load32(time + 12) - objects::Load32(data + since));
        return Single(double(float(double(int64_t(ticks)))) * Real(time + 8));
    };
    double value;
    // It appears: from 0 to 1
    if (function == names::kAge)
        value = Single(seconds(372) * Real(kScale));
    // It disappears: from 0 to 1 at the end of its time
    else if (function == names::kDeath)
    {
        // Its definition says how long it takes
        uint32_t tag = DefinitionTag(ctx, object);
        if (objects::Load32(tag + 488) == 0)
            return 0u;
        // How much of that time is left, not below 0
        double left = Single(Real(objects::Load32(tag + 492) + 36) - seconds(376));
        if (!(left > zero))
            left = zero;
        value = Single(-(left * Real(kScale) - one));
    }
    else
        return 0u;
    // Keep the result within 0 to 1
    if (value > zero)
    {
        if (!(value < one))
            value = one;
    }
    else
        value = zero;
    // Give the number, and whether it is more than 0
    WatchOut(stores, run, outValue, 4);
    WatchOut(stores, run, outFlag, 1);
    stores.Store32(outValue, objects::SingleBits(value));
    stores.Store8(outFlag, value > zero ? 1 : 0);
    return 1u;
})

// Gives the one number that a creature has besides the usual ones: 1 or 0.
//   In:  r3 object; r4 name (a string id); r6 where to put the number; r7 where to put whether it is above 0
//   Out: r3 = 1, or 0 when it is another name
// (named after its place in the game's table of what objects consist of; see types/object_parts.md)
H3_REPLACE_STORES(820E4F78, creature_get_function_value, {
    uint32_t object = ctx.r3.u32, outValue = ctx.r6.u32, outFlag = ctx.r7.u32;
    // Only this one name is known here
    if (int32_t(ctx.r4.u32) != names::kShooting)
        return 0u;
    double zero = Real(kRealZero), one = Real(kRealOne);
    uint32_t data = objects::ObjectData(ctx, object);
    // A mark of the object says whether it is 1 or 0
    double value = (objects::Load16(data + 384) & 0x20) != 0 ? one : zero;
    // The original keeps every such number between 0 and 1. This one is that anyway
    if (value > zero)
    {
        if (!(value < one))
            value = one;
    }
    else
        value = zero;
    // When we are being checked: compare these places, too
    WatchOut(stores, run, outValue, 4);
    WatchOut(stores, run, outFlag, 1);
    stores.Store32(outValue, objects::SingleBits(value));
    stores.Store8(outFlag, value > zero ? 1 : 0);
    return 1u;
})

// Gives where an object's front and top point.
//   In:  r3 object; r4 where to put forward, or 0; r5 where to put up, or 0
//   Out: r3 as it came
// (name unconfirmed)
H3_REPLACE_STORES(820A1B48, object_get_orientation, {
    uint32_t object = ctx.r3.u32, outForward = ctx.r4.u32, outUp = ctx.r5.u32;
    uint32_t data = objects::ObjectData(ctx, object);
    uint32_t parent = objects::Load32(data + 16);
    WatchOut(stores, run, outForward, 12);
    WatchOut(stores, run, outUp, 12);
    // It isn't attached to anything
    if (parent == objects::kNone)
    {
        for (uint32_t i = 0; i < 12 && outForward != 0; i += 4)
            stores.Store32(outForward + i, objects::Load32(data + 96 + i));
        for (uint32_t i = 0; i < 12 && outUp != 0; i += 4)
            stores.Store32(outUp + i, objects::Load32(data + 108 + i));
        return ctx.r3.u32;
    }
    uint32_t parentData = objects::ObjectData(ctx, parent);
    // Otherwise turn both with the bone it is attached to
    uint32_t matrix = parentData + uint32_t(int32_t(objects::LoadS16(parentData + 316)) + int32_t(objects::LoadS8(data + 20)) * 52);
    auto rotate = [&](uint32_t vector, uint32_t out) {
        // The three directions of the bone, each times one of the numbers. That is how a matrix turns a vector
        double x = Real(vector), y = Real(vector + 4), z = Real(vector + 8);
        for (uint32_t i = 0; i < 12; i += 4)
        {
            // Each part of the result is made of all three parts: y, z and x, in the original's order
            double value = Single(Real(matrix + 16 + i) * y);
            value = Single(Real(matrix + 28 + i) * z + value);
            value = Single(Real(matrix + 4 + i) * x + value);
            stores.Store32(out + i, objects::SingleBits(value));
        }
    };
    // The object has two directions, ahead and up; turn those that the caller wants
    if (outForward != 0)
        rotate(data + 96, outForward);
    if (outUp != 0)
        rotate(data + 108, outUp);
    return ctx.r3.u32;
})

// Prepares a record about a biped as an obstacle: where it stands, how high and how wide it is.
//   In:  r3 biped; r4 passed on; r5 the record {+0 whether it is a ball, +4 where, +24 height, +28 passed on, +32
//        biped, +36 radius}
//   Out: r3 = the record's address + 4
// (name unconfirmed)
H3_REPLACE_STORES(824F85F0, biped_obstacle_initialize, {
    uint32_t object = ctx.r3.u32, other = ctx.r4.u32, out = ctx.r5.u32;
    uint32_t data = objects::ObjectData(ctx, object);
    // Its first bone says where it is drawn: that counts, except for the height
    uint32_t matrix = data + uint32_t(int32_t(objects::LoadS16(data + 316)));
    uint32_t point[3], real, height;
    {
        h3::native::GuestFrame frame(ctx, base, 32);
        // The pill that stands for it
        h3::native::Call(ctx, base, sub_8210AB90, object, frame.Address(0), frame.Address(12), frame.Address(16));
        // Copy it from the stack
        for (uint32_t i = 0; i < 3; i++)
            point[i] = objects::Load32(frame.Address(i * 4));
        real = objects::Load32(frame.Address(12));
        height = objects::Load32(frame.Address(16));
    }
    WatchOut(stores, run, out, 40);
    // Where it is. x and y are then replaced by those of its first bone
    for (uint32_t i = 0; i < 3; i++)
        stores.Store32(out + 4 + i * 4, point[i]);
    stores.Store32(out + 4, objects::Load32(matrix + 40));
    stores.Store32(out + 8, objects::Load32(matrix + 44));
    // With a height of 0 it is a ball
    double zero = Real(kRealZero);
    float realValue;
    std::memcpy(&realValue, &real, sizeof(realValue));
    stores.Store8(out, double(realValue) == zero ? 1 : 0);
    // It stands upright: only z has a size
    stores.Store32(out + 16, objects::SingleBits(zero));
    stores.Store32(out + 20, objects::SingleBits(zero));
    stores.Store32(out + 24, real);
    stores.Store32(out + 28, other);
    // A little wider, so that nobody touches it
    float heightValue;
    std::memcpy(&heightValue, &height, sizeof(heightValue));
    stores.Store32(out + 36, objects::SingleBits(Single(double(heightValue) + Real(kRealFifteenHundredths))));
    stores.Store32(out + 32, object);
    return out + 4;
})

// Copies what drawing needs to know about an object's state: how much camouflage, how large its shield is, how it
// glows.
// Each is one byte.
//   In:  r3 object; r4 {+68 areas that show it, +72 the record}
//   Out: r3 = 0, or as it came
// (name unconfirmed)
H3_REPLACE_STORES(8215A908, object_render_state_quantize, {
    constexpr uint32_t kQuantizeScale = 0x82000A2C;  // 255.0
    constexpr uint32_t kOffsetScale = 0x8203385C;  // 0.2
    uint32_t object = ctx.r3.u32, info = ctx.r4.u32;
    uint32_t record = objects::Load32(info + 72);
    if (record == 0)
        return object;
    uint32_t header = objects::ObjectHeader(ctx, object);
    uint32_t data = objects::Load32(header + 12);
    uint32_t definition = objects::RawTagAddress(objects::Load32(data));
    // In check mode: remember what is there now, to compare later
    WatchOut(stores, run, record + 569, 4);
    WatchOut(stores, run, info + 68, 4);
    double zero = Real(kRealZero), one = Real(kRealOne);
    // From 0 to 1 to a whole number, 0 to 255
    auto quantize = [&](double value) {
        double scaled = Single(value * Real(kQuantizeScale));
        return uint8_t(int64_t(std::trunc(scaled)) & 0xFF);
    };
    uint32_t type = objects::Load8(header + 3) & 63u;
    uint8_t b0 = 0, b1 = 0, b2 = 0;
    if (type < 32 && ((1u << type) & kUnitTypeMask) != 0)
    {
        // Camouflage
        double v = Real(data + 856);
        v = v > zero ? (v >= one ? one : v) : zero;
        b0 = quantize(v);
        stores.Store8(record + 570, b0);
        // A shield above 100%: an overshield
        auto clampNanToZero = [&](double w) { return w > zero ? (w < one ? w : one) : zero; };
        double w = Single(Single(Real(data + 252) - one) * Real(kOffsetScale));
        b1 = quantize(clampNanToZero(w));
        stores.Store8(record + 571, b1);
        b2 = quantize(clampNanToZero(Real(data + 256)));
        stores.Store8(record + 572, b2);
        // A piece of equipment that protects it (an invincibility, for example) makes it glow at least half
        uint32_t other = objects::Load32(data + 640);
        if (other != objects::kNone)
        {
            double fraction = zero;
            if (objects::Load32(objects::RawTagAddress(objects::ObjectDefinition(ctx, other)) + 536) != 0)
            {
                h3::native::Call(ctx, base, sub_820EBA28, other);
                fraction = ctx.f1.f64;
            }
            if (fraction > Real(kRealTenThousandth))  // "Not a number" (NaN) has to go the same way here as on the console
                stores.Store8(record + 571, b1 > 127 ? b1 : uint8_t(127));
        }
    }
    else
    {
        stores.Store8(record + 570, 0);
        stores.Store8(record + 571, 0);
        stores.Store8(record + 572, 0);
    }
    stores.Store8(record + 569, 0);
    // The ball around it
    for (uint32_t i = 0; i < 16; i += 4)
        stores.Store32(record + 576 + i, objects::Load32(data + 32 + i));
    uint32_t mask = 0;
    stores.Store32(info + 68, mask);
    // Is it part of any of the cutscene's lights, or the like? One bit for each
    if ((objects::Load32(data + 4) >> 15) & 1)
    {
        uint32_t table = objects::TlsSlot(ctx, 156);
        int32_t count = int32_t(objects::Load32(table + 4020));
        // Go through all of them; each has 132 bytes, with a list of its objects from +36 on
        for (int32_t i = 0; i < count; i++)
        {
            uint32_t entry = table + 4024 + uint32_t(i) * 132;
            int32_t listed = int32_t(objects::Load32(entry + 32));
            for (int32_t j = 0; j < listed; j++)
                // This object is in its list: turn on the bit for it. There are only 32 bits
                if (objects::Load32(entry + 36 + uint32_t(j) * 4) == object)
                {
                    mask |= i < 32 ? 1u << i : 0u;
                    stores.Store32(info + 68, mask);
                    break;
                }
        }
    }
    uint32_t effect = objects::Load32(definition + 64);
    // This kind is always drawn like that
    if (effect != objects::kNone && (objects::Load32(objects::RawTagAddress(effect) + 232) & 1))
        stores.Store8(record + 570, 255);
    return 0u;
})

// Gives what drawing has to know about an object: its type, some flags and the ball around it.
//   In:  r3 object; r4 where to put it (20 bytes)
//   Out: r3 = 1 when it is hidden, else 0
// (name unconfirmed)
H3_REPLACE_STORES(820E3730, object_get_render_description, {
    uint32_t object = ctx.r3.u32, out = ctx.r4.u32;
    uint32_t header = objects::ObjectHeader(ctx, object);
    uint32_t data = objects::Load32(header + 12);
    uint32_t renderFlags = ((objects::Load32(data + 4) >> 9) & 1) ? RenderFlags(ctx, object) : 0;
    uint32_t definition = objects::RawTagAddress(objects::Load32(data));
    // Has it a model that can be drawn?
    bool tagged = false;
    uint32_t reference = objects::Load32(definition + 64);
    if (reference != objects::kNone)
        tagged = objects::Load32(objects::RawTagAddress(reference) + 12) != objects::kNone;
    // Does it cast a shadow? The definition says it, or its type
    bool qualifies = false;
    if ((objects::Load16(data + 4) & 1) == 0 && (objects::Load16(definition + 2) & 1) == 0)
    {
        int32_t kind = objects::LoadS16(definition + 24), type = objects::LoadS16(definition);
        if (kind == 0)
            qualifies = type == 0 || type == 1 || type == 2;
        else if (kind != 1)
            qualifies = !(type == 5 || type == 3 || type == 9);
    }
    // 2: no shadow; 1: not to be drawn; 4: dead; 8: visible
    uint32_t flags = qualifies ? 0 : 2;
    uint8_t objectType = objects::Load8(data + 154);
    // It or something it is attached to may be hidden
    if (tagged)
    {
        auto hidden = HiddenWithParents(ctx, object);
        if (!hidden)
            return std::nullopt;
        flags = (!*hidden && objectType != 9) ? (flags & 0xFE) : (flags | 1);
    }
    else
        flags |= 1;
    // A biped with flag 4 is dead
    if (int8_t(objectType) == 0 && ((objects::Load32(data + 276) >> 2) & 1))
        flags |= 4;
    else
        flags &= 251;
    // The same question again, for flag 8
    auto hidden = HiddenWithParents(ctx, object);
    if (!hidden)
        return std::nullopt;
    flags = (!*hidden && int8_t(objectType) != 9) ? (flags | 8) : (flags & 247);
    // Now give all of it: definition, type, flags, and the ball around it
    WatchOut(stores, run, out, 20);
    stores.Store32(out + 16, objects::Load32(data + 60));
    stores.Store8(out, objectType);
    stores.Store16(out + 2, uint16_t(renderFlags));
    stores.Store8(out + 1, uint8_t(flags));
    for (uint32_t i = 0; i < 12; i += 4)
        stores.Store32(out + 4 + i, objects::Load32(data + 48 + i));
    return *hidden ? 1u : 0u;
})

// Gives where an object is in the world.
//   In:  r3 object; r4 where to put it
//   Out: r3 = r4
// (name unconfirmed)
H3_REPLACE_STORES(8209A080, object_get_origin, {
    uint32_t object = ctx.r3.u32, out = ctx.r4.u32;
    uint32_t data = objects::ObjectData(ctx, object);
    uint32_t parent = objects::Load32(data + 16);
    WatchOut(stores, run, out, 12);
    h3::native::cseries::StoreOverlay memory(stores);
    uint32_t point = data + 84;
    // It isn't attached to anything: its position is that in the world
    if (parent == objects::kNone)
    {
        for (uint32_t i = 0; i < 12; i += 4)
            memory.Store32(out + i, memory.Load32(point + i));
        return out;
    }
    uint32_t parentData = objects::ObjectData(ctx, parent);
    // Otherwise it is as seen from a bone of what it is attached to
    uint32_t m = parentData + uint32_t(int32_t(objects::LoadS16(parentData + 316)) + int32_t(objects::LoadS8(data + 20)) * 52);
    auto real = [&](uint32_t address) { return double(memory.LoadFloat(address)); };
    double y = real(point + 4), z = real(point + 8), x = real(point + 0);
    // Size, then turn, then move
    double scale = real(m + 0);
    y = Single(y * scale);
    z = Single(z * scale);
    x = Single(x * scale);
    for (uint32_t o = 0; o < 12; o += 4)
    {
        // Turn it: each part of the result is made of all three parts
        double v = Single(real(m + 16 + o) * y);
        v = Single(real(m + 28 + o) * z + v);
        v = Single(real(m + 4 + o) * x + v);
        // And move it
        v = Single(v + real(m + 40 + o));
        memory.Store32(out + o, objects::SingleBits(v));
    }
    return out;
})

PPC_EXTERN_FUNC(sub_820A1CB8);  // vehicle_passenger_iterator_new
PPC_EXTERN_FUNC(sub_820A1D78);  // object_passenger_iterator_next

namespace
{
    // Makes a level direction 1 long: divide it by its length, unless that is nearly 0
    void Normalize2(double& x, double& y)
    {
        // By Pythagoras
        double length = Single(std::sqrt(Single(y * y + Single(x * x))));
        if (std::fabs(length) < Real(kRealTenThousandth))
            return;
        // Dividing once and multiplying twice is faster than dividing twice
        double inverse = Single(Real(kRealOne) / length);
        x = Single(inverse * x);
        y = Single(y * inverse);
    }
}

namespace
{
    // Turns the way the driver steers (+496, as seen from where the driver looks) into how that is seen from the vehicle. Two
    // functions below do this
    uint32_t SteeringFromBody(const PPCContext& ctx, GuestStores& stores, Run run, uint32_t object, uint32_t out)
    {
        uint32_t data = objects::ObjectData(ctx, object);
        // Two flat directions, both one long: where the driver looks, and where the vehicle points
        double ax = Real(data + 400), ay = Real(data + 404);
        Normalize2(ax, ay);
        double fx = Real(data + 96), fy = Real(data + 100);
        Normalize2(fx, fy);
        // Cosine and sine of the angle between them
        double cxAx = Single(fx * ax);
        double fyAx = Single(fy * ax);
        double c = Single(fy * ay + cxAx);
        double s = Single(ay * fx - fyAx);
        // Turn the way of the stick by that angle
        double p0 = Real(data + 496), p1 = Real(data + 500);
        WatchOut(stores, run, out, 12);
        stores.Store32(out + 8, objects::FloatRegisterBits(objects::Load32(data + 504)));
        stores.Store32(out + 4, objects::SingleBits(p0 * s + Single(p1 * c)));
        stores.Store32(out + 0, objects::SingleBits(p0 * c - Single(p1 * s)));
        return object;
    }
}

// Gives how the driver of a vehicle that hovers steers, as seen from where the vehicle points: the driver may look elsewhere, and
// "forward" is where the driver looks.
//   In:  r3 vehicle {+96 where it points, +400 where the driver looks, +496 how the driver steers}; r4 where to put it (three
//        numbers)
//   Out: r3 as it came
// (name after what it does; the steps of alien scouts and guardians ask it)
H3_REPLACE_STORES(82367060, vehicle_get_steering_from_body, {
    return SteeringFromBody(ctx, stores, run, ctx.r3.u32, ctx.r4.u32);
})

// Gives how the driver of an alien scout (such as a Ghost) steers. One kind of them can only go forward and back.
//   In:  r3 vehicle {+496 how the driver steers: forward, to the side, up}; r4 where to put it (three numbers)
//   Out: r3 as it came
// (name after what it does; the kind of vehicle is known from vehicle_step, 0x820F1B88, and from its tag)
H3_REPLACE_STORES(82372970, scout_get_steering, {
    uint32_t object = ctx.r3.u32, out = ctx.r4.u32;
    uint32_t data = objects::ObjectData(ctx, object);
    uint32_t definition = objects::RawTagAddress(objects::Load32(data + 0));
    // Its tag says which kind of scout it is (4 is the last one). All others can go to the side
    if (objects::Load8(objects::Load32(definition + 824) + 40) != 4)
        return SteeringFromBody(ctx, stores, run, object, out);
    WatchOut(stores, run, out, 12);
    h3::native::cseries::StoreOverlay memory(stores);
    uint32_t zero = objects::FloatRegisterBits(objects::Load32(kRealZero));
    memory.Store32(out + 0, memory.Load32(data + 496));
    memory.Store32(out + 4, memory.Load32(data + 500));
    uint32_t z = memory.Load32(data + 504);
    // This kind can't go to the side
    memory.Store32(out + 4, zero);
    memory.Store32(out + 8, z);
    return object;
})

// Notes for the AI where an object is.
//   In:  r3 object; r4 record {+0 flags: 1 it is attached to something, +20 where, +32 on what}
//   Out: r3 = the record's address + 20
// (name unconfirmed)
H3_REPLACE_STORES(82526B00, ai_object_record_from_object, {
    uint32_t object = ctx.r3.u32, record = ctx.r4.u32;
    uint32_t data = objects::ObjectData(ctx, object);
    uint32_t point[3];
    {
        h3::native::GuestFrame frame(ctx, base, 16);
        // Where is it in the world?
        h3::native::Call(ctx, base, sub_8209A080, object, frame.Address(0));
        for (uint32_t i = 0; i < 3; i++)
            point[i] = objects::Load32(frame.Address(i * 4));
    }
    WatchOut(stores, run, record, 36);
    // Write the place down; it isn't in a known part of the level yet
    for (uint32_t i = 0; i < 3; i++)
        stores.Store32(record + 20 + i * 4, point[i]);
    stores.Store32(record + 32, objects::kNone);
    // The lowest bit says whether it hangs on another object
    uint16_t flags = objects::Load16(record);
    stores.Store16(record, objects::Load32(data + 16) != objects::kNone ? uint16_t(flags | 1) : uint16_t(flags & 0xFFFE));
    return record + 20;
})

// Works out to which team a unit belongs: that of its player or actor; a vehicle has the team of who sits in it.
//   In:  r3 unit {+364 actor, +376 the team, +380 player}
//   Out: r3 is what the last function left, or as it came
// (name unconfirmed)
H3_REPLACE_STORES(82323D58, unit_update_team, {
    constexpr uint32_t kTlsPlayers = 96, kPlayerBytes = 880;
    constexpr uint32_t kTlsActors = 92, kActorBytes = 2700;
    uint32_t object = ctx.r3.u32;
    uint32_t data = objects::ObjectData(ctx, object);
    // Dead: it keeps its team
    if ((objects::Load32(data + 276) >> 2) & 1)
        return object;
    // Does a player steer it? Then their team
    uint32_t player = objects::Load32(data + 380);
    if (player != objects::kNone)
    {
        stores.Store32(data + 376, objects::Load32(objects::DataArrayElement(ctx, kTlsPlayers, player, kPlayerBytes) + 312));
        return object;
    }
    // Or an actor? Then the actor's team
    uint32_t actor = objects::Load32(data + 364);
    if (actor != objects::kNone)
    {
        uint32_t element = objects::DataArrayElement(ctx, kTlsActors, actor, kActorBytes);
        stores.Store32(data + 376, uint32_t(int32_t(objects::LoadS16(element + 32))));
        return object;
    }
    // Nobody. Only for a vehicle is there more to look at: who sits in it?
    if (objects::Load8(data + 154) != 1)
        return object;
    // Somebody who has only jumped on (boarding) counts apart
    uint32_t unflagged = objects::kNone, flagged = objects::kNone;
    uint32_t r3;
    {
        h3::native::GuestFrame frame(ctx, base, 24);
        uint32_t iterator = frame.Address(0);
        // Set up a cursor over everybody in it
        h3::native::Call(ctx, base, sub_820A1CB8, iterator, object);
        r3 = h3::native::Call(ctx, base, sub_820A1D78, iterator);
        while ((r3 & 0xFF) != 0)
        {
            // Both have been found: that is enough
            if (unflagged != objects::kNone && flagged != objects::kNone)
                break;
            uint32_t unitData = objects::ObjectData(ctx, objects::Load32(iterator + 16));
            int32_t seat = objects::LoadS16(iterator + 20);
            uint32_t parent = objects::Load32(iterator + 12);
            if (seat != -1 && parent != objects::kNone)
            {
                // What does the definition say about this seat (228 bytes each)?
                uint32_t seats = objects::Load32(DefinitionTag(ctx, parent) + 676);
                if ((objects::Load32(seats + uint32_t(seat * 228)) >> 11) & 1)
                    flagged = objects::Load32(unitData + 376);
                else
                    unflagged = objects::Load32(unitData + 376);
            }
            // On to the next one
            r3 = h3::native::Call(ctx, base, sub_820A1D78, iterator);
        }
    }
    uint32_t value = unflagged;
    // Empty, or both teams are on it: none
    if (unflagged == objects::kNone || (unflagged != flagged && flagged != objects::kNone))
        value = objects::kNone;
    stores.Store32(data + 376, value);
    return r3;
})

#endif
