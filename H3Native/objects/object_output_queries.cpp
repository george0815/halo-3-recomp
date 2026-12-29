// Questions about objects whose answer is more than one number: the caller gives an address where to put it.
//
// Many of them belong to "functions": a model's light, a shield's glow or the pitch of a sound can depend on a number of the
// object, which the definition names ("how open is the door", "how fast is it"). They give that number from 0 to 1, and
// whether it is above 0.
// H3Native/README.md explains how to read these functions; names are guesses.

#ifdef H3_HAVE_TAG_LAYOUTS

#include "cseries/ppc_float.h"
#include "cseries/vectors.h"
#include "game/game_state_layout.h"
#include "objects/call_helpers.h"
#include "replace.h"
#include "types/string_names.h"
#include "types/variables_levels.h"
#include "types/variables_objects.h"

#include <cmath>
#include <cstdint>
#include <cstring>
#include <initializer_list>

namespace names = h3::native::names;  // the game's own names for parts, animations and values

H3_GAME_FUNCTION(8209A080, object_get_origin);
H3_GAME_FUNCTION(8209A2C8, object_find_seat_value);
H3_GAME_FUNCTION(820ADE58, matrix4x3_transform_point);
H3_GAME_FUNCTION(820C7F60, object_or_parent_is_hidden);
H3_GAME_FUNCTION(820DA2E8, unit_get_boost);
H3_GAME_FUNCTION(820E3938, object_saved_flags_get);
H3_GAME_FUNCTION(820E8850, animation_table_find);
H3_GAME_FUNCTION(820EBA28, object_get_timer_fraction_remaining);
H3_GAME_FUNCTION(820ED230, object_is_in_boarding_mode);
H3_GAME_FUNCTION(8210AB90, biped_get_collision_pill);
H3_GAME_FUNCTION(8210DF38, object_group_index_get);
H3_GAME_FUNCTION(82261D50, object_collect_unit_tree);
H3_GAME_FUNCTION(82327B38, unit_seat_test_flag);
H3_GAME_FUNCTION(82367060, vehicle_get_steering_from_body);
H3_GAME_FUNCTION(8258E5C0, memory_fill);

namespace
{
    using namespace h3::native;
    using namespace h3::native::objects::call_helpers;
    using objects::Load16;
    using objects::Load32;
    using objects::Load8;
    using objects::LoadS16;
    using objects::ObjectHeader;
    using objects::RawTagAddress;
    using objects::Single;
    using objects::TlsSlot;
    using objects::LoadS8;
    using objects::ShiftBit;
    namespace ppc = cseries::ppc;
    using namespace h3::native::vars;
    using namespace cseries::vectors;
    namespace tls = h3::native::game::tls;

    // H3_CHECK_NATIVE watches output bytes only at plausible addresses.

    constexpr uint32_t kRealNineTenths = 0x820265BC;  // 0.9
    constexpr uint32_t kRealThousandth = 0x8203AA78;  // 0.001
    constexpr uint32_t kRealTwentieth = 0x82022838;  // 0.05
    constexpr uint32_t kDoubleFifteenHundredths = 0x82058850;  // 0.15000001 (64 bits)
    constexpr uint32_t kRealFifteenHundredths = 0x8202B10C;  // 0.15
    constexpr uint32_t kRealTwentyThirds = 0x82058718;  // 6.666667

    // Object types 0, 1 and 12 are the units: bipeds, vehicles and probably giants. One bit for each type:
    // 1 + 2 + 4096 = 4099
    constexpr uint32_t kUnitTypeMask = 4099;

    uint32_t DefinitionTag(const PPCContext& ctx, uint32_t object)
    {
        return RawTagAddress(Load32(objects::ObjectData(ctx, object)));
    }

    double Double(uint32_t address)
    {
        uint64_t bits = (uint64_t(Load32(address)) << 32) | Load32(address + 4);
        double value;
        std::memcpy(&value, &bits, sizeof(value));
        return value;
    }

    // How an object is to be drawn, a bit for each thing: 1 hidden, 2 to 8 and up: about its shadow, its light
    // and the like. Some only count for some types (32 bipeds, 64 crates, 128 scenery)
    uint32_t RenderFlags(const PPCContext& ctx, uint32_t object)
    {
        uint32_t header = ObjectHeader(ctx, object);
        uint32_t data = Load32(header + 12);
        int32_t type = LoadS8(data + 154);
        uint32_t word4 = Load32(data + 4), word172 = Load32(data + 172);
        // 1: it is hidden (>> 20 & 1 asks for bit 20, and so on: each of the object's flags is one bit)
        uint32_t flags = ((Load8(header + 2) & 0x10) || (word4 & 1)) ? 1 : 0;
        // The other bits, one after another. Two of them say "not": the bit is on when the object's flag is off
        if ((word4 >> 20) & 1)
            flags |= 2;
        if (((word4 >> 22) & 1) == 0)
            flags |= 4;
        if (Load8(data + 187) & 4)
            flags |= 8;
        if ((word172 >> 21) & 1)
            flags |= 256;
        if ((word172 >> 22) & 1)
            flags |= 1024;
        if (((word4 >> 31) & 1) == 0)
            flags |= 16;
        // Some only exist for one type: a dead biped...
        if (type == 0 && ((Load32(data + 276) >> 2) & 1))
            flags |= 32;
        // ... a machine...
        else if (type == 10 && ((Load32(data + 352) >> 1) & 1))
            flags |= 64;
        // ... scenery
        else if (type == 6 && (Load32(data + 352) & 8))
            flags |= 128;
        // A bit for each type: is it one of those in the list?
        uint32_t shift = uint32_t(type) & 63;  // slw: 32-63 give 0
        if (shift < 32 && ((1u << shift) & 7307))
            flags |= 512;
        return flags;
    }
}

// Gives how a point moves that is on something like a lift or a ship, by how that moves and turns.
//   In:  r3 object that is on it; r4 point; r5 where to put how it moves; r6 where to put how it turns; r7 1 only for those with a physics
//          world of their own; r8 1 for now, 0 for the tick before
//   Out: r3 = 1, or 0 when it isn't on anything that moves
// (name unconfirmed)
H3_REPLACE_INT(8209FF18, object_early_mover_transform_point, {
    ppc::FlushModeOff flushModeOff(ctx);
    const uint32_t object = ctx.r3.u32, point = ctx.r4.u32, movement = ctx.r5.u32, turning = ctx.r6.u32, onlyOwnWorld = ctx.r7.u32,
                   isNow = ctx.r8.u32;
    constexpr uint32_t kMoverBytes = 304, kMoverObjects = 9728;
    GuestFrame frame(ctx, base, 48);
    // Is it on anything like that, and on which one?
    if ((Load32(Data(ctx, object) + 172) >> 3 & 1) == 0)
        return 0;
    const uint32_t index = Call(ctx, base, object_group_index_get, object);
    if (index == kNone)
        return 0;
    const uint32_t movers = TlsSlot(ctx, tls::kEarlyMovers), mover = movers + index * kMoverBytes;
    if (True(onlyOwnWorld) && (Load16(DefinitionTag(ctx, Load32(movers + kMoverObjects + index * 4)) + 2) >> 7 & 1) == 0)
        return 0;
    if (Load8(mover + 265) == 0)
        return 0;
    // What is known about now, or about the tick before: how it turns, how it moves, and its middle
    const bool now = True(isNow);
    const uint32_t turns = mover + (now ? 12 : 96), moves = mover + (now ? 0 : 72), middle = mover + (now ? 24 : 48);
    // The farther from the middle, the faster the point goes around: that is the cross product of both
    const Vector way = {Single(Real(point) - Real(middle)), Single(Real(point + 4) - Real(middle + 4)), Single(Real(point + 8) - Real(middle + 8))};
    WriteVector(movement, Cross(ReadVector(turns), way));
    // Add how the whole thing moves
    for (uint32_t i = 0; i < 12; i += 4)
        StoreFloat(movement + i, Single(Real(moves + i) + Real(movement + i)));
    Copy(turning, turns, 12);
    return 1;
})

// Gives a number of a device with a certain name (a door, a lift, a switch).
//   In:  r3 object; r4 name (a string id); r6 where to put the number (0 to 1); r7 where to put whether it is above 0
//   Out: r3 = 1, or 0 when it isn't one of these
// (named after its place in the game's table of what objects consist of; see types/object_parts.md)
H3_REPLACE_INT(82117260, device_get_function_value, {
    ppc::FlushModeOff flushModeOff(ctx);
    const uint32_t object = ctx.r3.u32, outValue = ctx.r6.u32, outPositive = ctx.r7.u32;
    const int32_t function = int32_t(ctx.r4.u32);
    const uint32_t data = objects::ObjectData(ctx, object);
    const uint32_t tag = RawTagAddress(Load32(data));
    const double zero = Real(kZero), one = Real(kOne);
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
        uint32_t flags = Load32(data + 352);
        const double epsilon = Real(kAlmostNothing);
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
        if (Load8(data + 154) != 7)
            break;
        // Machines that belong together share an entry (a "device group")
        const uint32_t index = Load32(data + 368);
        // It has none
        if (index == kNone)
            break;
        const uint32_t entry = TlsElement(ctx, tls::kDeviceGroups, index, 12);
        uint32_t flags = Load32(data + 552);
        if (flags & (1 | 4 | 8 | 0x80))
            value = one;
        const uint16_t entryFlags = Load16(entry + 2);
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
        const double seconds = Real(tag + 376);
        if (!(seconds > zero))
        {
            none = true;
            break;
        }
        const double ticks = Single(double(LoadS16(data + 380)));
        const double secondsPerTick = Real(TlsSlot(ctx, tls::kGameTimeGlobals) + 8);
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
    StoreFloat(outValue, value);
    Store8(outPositive, value > zero ? 1 : 0);
    return 1u;
})

// Gives the ten numbers that say how much damage an object does when it runs into something (its "collision damage"). A vehicle that boosts can have
// other ones.
//   In:  r3 object {+183 how strong it is, 20 is normal}; r4 where to put them {.., +8 and +12 a range of strengths, +24 and +28 another one,
//          ..}
//   Out: r3 = 1, or 0 when there are none
// (name unconfirmed)
H3_REPLACE_INT(82262000, object_get_collision_damage_numbers, {
    ppc::FlushModeOff flushModeOff(ctx);
    const uint32_t object = ctx.r3.u32, out = ctx.r4.u32;
    GuestFrame frame(ctx, base, 48);
    const uint32_t entry = ObjectEntry(ctx, object), data = Load32(entry + 12), definition = TagData(Load32(data));
    const double zero = Real(kZero);
    uint32_t own = Load32(definition + 96);
    if ((ShiftBit(Load8(entry + 3)) & kUnitTypeMask) != 0)
    {
        // A unit can have a second set for while it boosts
        const uint32_t whileBoosting = Load32(definition + 716);
        if (whileBoosting != kNone)
        {
            Call(ctx, base, unit_get_boost, object);
            if (ctx.f1.f64 != zero)
                own = whileBoosting;
        }
    }
    // Without its own numbers it has those of the game's globals
    const uint32_t usual = Load32(Load32(kGameGlobalsTag) + 1336), source = own != kNone ? own : usual;
    if (source == kNone)
        return 0;
    Copy(out, TagData(source), 40);
    if (own != kNone && usual != kNone)
    {
        // Those that are 0 or less count as "not given": take the usual one instead
        for (uint32_t i = 0; i < 40; i += 4)
            if (!(Real(out + i) > zero))
                StoreFloat(out + i, Real(TagData(usual) + i));
    }
    // Two of them are the beginning of a range and have to be less than its end
    const auto KeepLess = [&](uint32_t begin, uint32_t end) {
        const double most = Single(Real(end) - Real(kRealThousandth));
        StoreFloat(begin, Real(begin) < most ? Real(begin) : most);
    };
    KeepLess(out + 8, out + 12);
    KeepLess(out + 24, out + 28);
    // A script can change how strong it is. A twentieth of the number, so that 20 comes out as 1; then multiply all four strengths by it
    const uint32_t strength = Load8(data + 183);
    if (strength == 0)
        return 1;
    Store64(frame.Address(0), strength);
    const double factor = Single(ToReal(strength) * Real(kRealTwentieth));
    for (uint32_t at : {8, 12, 24, 28})
        StoreFloat(out + at, Single(Real(out + at) * factor));
    return 1;
})

// Gives a number about how a vehicle drives or flies, with a certain name.
//   In:  r3 the vehicle's state {+4 how strongly it is driven, +8 speed, +16 speed to the side}; r4 vehicle {+120 how it moves}; r5 name; r6
//          where to put it
//   Out: r3 = 1, or 0 when it isn't one of these
// (name unconfirmed)
H3_REPLACE_INT(82373B80, object_get_physics_function_value, {
    ppc::FlushModeOff flushModeOff(ctx);
    const uint32_t state = ctx.r3.u32, vehicle = ctx.r4.u32, name = ctx.r5.u32, out = ctx.r6.u32;
    constexpr uint32_t kSpeedOfAll = 559;  // another name whose text isn't known here
    const uint32_t data = Data(ctx, vehicle), physics = Load32(TagData(Load32(data)) + 836);
    const double zero = Real(kZero), nearlyNothing = Real(kRealThousandth);
    double answer = zero;
    if (name == names::kThrust)
        answer = Real(state + 4);
    else if (name == names::kEngineRpm)
    {
        // How fast it is, forward or to the side, each compared with its most: the larger one counts. Never divide by 0
        const double mostForward = std::fabs(Real(physics + 20)), mostToSide = std::fabs(Real(physics + 36));
        const double forward = mostForward > nearlyNothing ? Single(std::fabs(Real(state + 8)) / mostForward) : zero;
        const double toSide = mostToSide > nearlyNothing ? Single(std::fabs(Real(state + 16)) / mostToSide) : zero;
        answer = forward > toSide ? forward : toSide;
    }
    else if (name == kSpeedOfAll)
    {
        // How fast it really moves, by Pythagoras, compared with its most
        const double most = Real(physics + 20), x = Real(data + 120), y = Real(data + 124), z = Real(data + 128);
        double fast = zero;
        if (std::fabs(most) > nearlyNothing)
            fast = Single(Single(std::sqrt(Single(z * z + Single(x * x + Single(y * y))))) / most);
        // Times how strongly it is driven. Up to 0.15 that counts as 0; from there on to 0.3 it goes up to 1
        if (std::fabs(Double(kDoubleFifteenHundredths)) > nearlyNothing)
            answer = Single(Single(Real(state + 4) * fast - Real(kRealFifteenHundredths)) * Real(kRealTwentyThirds));
    }
    else
        return 0;
    StoreFloat(out, answer);
    return 1;
})

// Gives of what a part of an object consists (metal, flesh...).
//   In:  r3 where to put it; r4 object, or NONE; r5 which of its materials
//   Out: r3 as it came
// (name unconfirmed)
H3_REPLACE_INT(820C1DC8, object_get_material_type, {
    constexpr uint32_t kDefault = 0x827832DC;  // what is taken when there is none
    const uint32_t out = ctx.r3.u32, object = ctx.r4.u32, index = ctx.r5.u32;
    // Begin with "nothing special"
    Store16(out, Load16(kDefault));
    if (object == kNone)
        return out;
    const uint32_t model = Load32(DefinitionTag(ctx, object) + 64);
    if (model == kNone)
        return out;
    Store16(out, Load16(Load32(RawTagAddress(model) + 128) + index * 20 + 16));
    return out;
})

// Gives of what a place consists that was hit: on a model, or on the level.
//   In:  r3 where to put it; r4 the hit {+24 BSP, +28 which material, +32 model, or NONE}
//   Out: r3 as it came
// (name unconfirmed)
H3_REPLACE_INT(82106610, hit_get_material_type, {
    const uint32_t out = ctx.r3.u32, reference = ctx.r4.u32;
    // Begin with "nothing special"
    Store16(out, Load16(kUsualMaterial));
    const uint32_t datum = Load32(reference + 32);
    const int32_t index = LoadS16(reference + 28);
    // On a model
    if (datum != kNone)
    {
        const uint32_t element = Load32(RawTagAddress(datum) + 128) + uint32_t(index) * 20;
        Store16(out, Load16(element + 16));
        return out;
    }
    if (index == -1)
        return out;
    // On the level
    const int32_t bsp = LoadS16(reference + 24);
    const uint32_t structures = Load32(Load32(kScenario) + 24);
    const uint32_t sbsp = RawTagAddress(Load32(structures + uint32_t(bsp) * 108 + 12));
    Store16(out, Load16(Load32(sbsp + 40) + uint32_t(index) * 24 + 16));
    return out;
})

// Adds a unit to a list, and then all units that are on it: riders, for example. Not those who sit in a seat where one can't be hit alone.
//   In:  r3 unit {+8 next on the same parent, +12 the first on it, +16 parent, +582 its seat}; r4 list {how many, then the objects}, 512 at
//          most
//   Out: r3 is what the last function left, or the unit's parent
// (name unconfirmed)
H3_REPLACE_INT(82261D50, object_collect_unit_tree, {
    const uint32_t unit = ctx.r3.u32, list = ctx.r4.u32;
    constexpr uint32_t kMaximum = 512, kCannotBeHitAlone = 11;
    GuestFrame frame(ctx, base, 48);
    const uint32_t entry = ObjectEntry(ctx, unit), data = Load32(entry + 12), parent = Load32(data + 16);
    uint32_t leftover = parent, child = Load32(data + 12);
    bool isWanted = true;
    if (parent != kNone)
    {
        // It is attached to something: only add it when it sits in a seat, and not if it has only jumped on (boarding)
        const uint32_t seat = Load16(data + 582);
        isWanted = false;
        if ((ShiftBit(Load8(entry + 3)) & kUnitTypeMask) != 0 && seat != 0xFFFF)
        {
            leftover = Call(ctx, base, unit_seat_test_flag, parent, seat, kCannotBeHitAlone);
            isWanted = !True(leftover);
        }
    }
    // The list begins with how many are in it
    const uint32_t count = Load32(list);
    if (isWanted && count != kMaximum)
    {
        Store32(list, count + 1);
        Store32(list + (count + 1) * 4, unit);
    }
    // The same for all units attached to it: the function calls itself
    while (child != kNone)
    {
        const uint32_t childEntry = ObjectEntry(ctx, child), childData = Load32(childEntry + 12);
        if ((ShiftBit(Load8(childEntry + 3)) & kUnitTypeMask) != 0)
            leftover = Call(ctx, base, object_collect_unit_tree, child, list);
        child = Load32(childData + 8);
    }
    return leftover;
})

// Gives the pill (a cylinder with round ends) that stands for a biped when it collides: its lower end, how long and how wide.
//   In:  r3 biped {+372 flags: it crouches}; r4 where to put the lower end; r5 where to put the length; r6 where to put the radius
//   Out: r3 is a leftover
// (name unconfirmed)
H3_REPLACE_INT(8210AB90, biped_get_collision_pill, {
    ppc::FlushModeOff flushModeOff(ctx);
    const uint32_t biped = ctx.r3.u32, placeAt = ctx.r4.u32, lengthAt = ctx.r5.u32, radiusAt = ctx.r6.u32;
    constexpr uint32_t kRealTwo = 0x820242D8;  // 2.0
    constexpr uint32_t kBeginsAtGround = 1, kIsBall = 2, kCrouches = 1 << 22;
    GuestFrame frame(ctx, base, 32);
    // The definition {+908 flags, +912 height when standing, +916 when crouching, +920 radius}
    const uint32_t data = Data(ctx, biped), definition = TagData(Load32(data)), flags = Load32(definition + 908);
    // Where does it stand? The pill's end is in the middle of its round part: one radius above the ground
    Call(ctx, base, object_get_origin, biped, placeAt);
    const double radius = Real(definition + 920), zero = Real(kZero);
    if ((flags & kBeginsAtGround) == 0)
        StoreFloat(placeAt + 8, Single(radius + Real(placeAt + 8)));
    // How high it is now, less a radius at both ends. A ball has no length
    double length = zero;
    if ((flags & kIsBall) == 0)
    {
        const double crouches = (Load32(data + 372) & kCrouches) != 0 ? Real(kOne) : zero, standing = Real(definition + 912);
        const double height = Single(Single(Real(definition + 916) - standing) * crouches + standing);
        length = Single(ppc::Fnmsub(radius, Real(kRealTwo), height));
        length = length > zero ? length : zero;
    }
    StoreFloat(lengthAt, length);
    StoreFloat(radiusAt, radius);
    return ctx.r3.u32;
})

// Works out for which mode and weapon to look for an animation.
//   In:  r3 animation state {+124 graph, +132 its present mode, class, weapon and one more}; r4 to r7 mode, class of weapon, weapon, and one
//          more: names, "current" for the present one, 1 for the usual one; r8 where to put the four
//   Out: r3 = the graph's entry for the weapon, or 0
// (name unconfirmed)
H3_REPLACE_INT(820E8710, object_animation_modes_resolve, {
    const uint32_t state = ctx.r3.u32, mode = ctx.r4.u32, weaponClass = ctx.r5.u32, weapon = ctx.r6.u32, last = ctx.r7.u32, out = ctx.r8.u32;
    constexpr uint32_t kUsual = 1, kUsualLast = 12;
    GuestFrame frame(ctx, base, 48);
    Store32(out, mode);
    Store32(out + 4, weaponClass);
    Store32(out + 8, weapon);
    Store32(out + 12, last);
    // Take the present ones where they are wanted, and the usual one for those that aren't given: first the mode ..
    if (mode == names::kCurrent)
        Store32(out, Load32(state + 132));
    if (Load32(out) == kUsual || mode == names::kCurrent && Load32(out) == kNone)
        Store32(out, names::kCombat);
    // .. then the class of weapon and the weapon
    if (weaponClass == names::kCurrent)
        Store32(out + 4, Load32(state + 136));
    if (Load32(out + 4) == kUsual || Load32(out + 4) == kNone)
        Store32(out + 4, names::kUnarmed);
    if (weapon == names::kCurrent)
        Store32(out + 8, Load32(state + 140));
    if (Load32(out + 8) == kUsual || Load32(out + 8) == kNone)
        Store32(out + 8, names::kAny);
    // The graph can say to which class a weapon belongs. A weapon in each hand stays that
    uint32_t classNow = Load32(out + 4);
    const uint32_t found = Call(ctx, base, animation_table_find, TagData(Load32(state + 124)) + 140, Load32(out + 8), 8);
    if (found != 0)
    {
        const uint32_t classOfWeapon = Load32(found + 4);
        if (classOfWeapon != kNone && classOfWeapon != names::kAny && classNow != names::kDual)
            classNow = classOfWeapon;
    }
    Store32(out + 4, classNow);
    // And the last one
    if (last == names::kCurrent)
        Store32(out + 12, Load32(state + 144));
    if (Load32(out + 12) == kUsual || last == names::kCurrent && Load32(out + 12) == kNone)
        Store32(out + 12, kUsualLast);
    return found;
})

H3_GAME_FUNCTION(8209CB80, object_get_velocities);

// Whether an object moves so fast that it is seen on the radar. Whoever crouches or walks slowly isn't.
//   In:  r3 object
//   Out: r3 = 1 or 0
// (name unconfirmed)
H3_REPLACE_INT(821342C8, object_is_moving, {
    ppc::FlushModeOff flushModeOff(ctx);
    constexpr uint32_t kRealThird = 0x820340AC;  // 0.33
    constexpr uint32_t kRealLimitScale = 0x82000A78;  // 1.05
    constexpr uint32_t kRealSlow = 0x82042914;  // 0.03
    const uint32_t object = ctx.r3.u32;
    const uint32_t data = objects::ObjectData(ctx, object);
    double speed = Real(kZero);
    // A player's body (4099 is the bits of all unit types)
    auto unitWithRider = [&] {
        return (ShiftBit(uint32_t(int32_t(LoadS8(data + 154)))) & kUnitTypeMask) != 0 &&
            Load32(data + 380) != kNone;
    };
    if (((Load32(data + 172) >> 9) & 1) == 0)
    {
        double vx, vy, vz;
        {
            GuestFrame frame(ctx, base, 16);
            Call(ctx, base, object_get_velocities, object, frame.Address(0), 0u);
            vx = Real(frame.Address(0)), vy = Real(frame.Address(4)), vz = Real(frame.Address(8));
        }
        // Up and down only counts for a third
        const double f12 = Single(vz * Real(kRealThird));
        double f13 = vx, f0 = vy;
        // Whoever crouches may be twice as fast
        if (unitWithRider() && ((Load32(data + 372) >> 22) & 1))
        {
            const double half = Real(kHalf);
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
        const double limit = Real(Load32(Load32(kGameGlobalsTag) + 348) + 20);
        return speed < Single(limit * Real(kRealLimitScale)) ? 0u : 1u;
    }
    return !(speed < Real(kRealSlow)) ? 1u : 0u;
})

// Gives the weapon a unit fires: its own, or that of a turret that belongs to it, for vehicles whose driver shoots with the turret's weapon.
//   In:  r3 unit {+12 the first thing on it, +602 which weapon is in its right hand, +608 its weapons}; r4 where to put who holds it, or 0
//   Out: r3 = weapon, or NONE
// (name unconfirmed)
H3_REPLACE_INT(8209A2C8, object_find_seat_value, {
    const uint32_t unit = ctx.r3.u32, holderAt = ctx.r4.u32;
    GuestFrame frame(ctx, base, 64);
    const uint32_t data = Data(ctx, unit), slot = Signed8(Load8(data + 602)), weapon = slot != kNone ? Load32(data + 608 + slot * 4) : kNone;
    if (weapon != kNone)
    {
        if (holderAt != 0)
            Store32(holderAt, unit);
        return weapon;
    }
    // None: ask the turrets that belong to it. The function calls itself for each of them
    for (uint32_t child = Load32(data + 12); child != kNone;)
    {
        const uint32_t childData = Data(ctx, child);
        if ((ShiftBit(Signed8(Load8(childData + 154))) & kUnitTypeMask) != 0 && (Load32(TagData(Load32(childData)) + 248) >> 27 & 1) != 0)
        {
            const uint32_t found = Call(ctx, base, object_find_seat_value, child, holderAt);
            if (found != kNone)
                return found;
        }
        // Not this one: go on with the next one on the same parent
        child = Load32(childData + 8);
    }
    return kNone;
})

// Whether a unit is seen from outside (third person), and why.
//   In:  r3 unit; r4 where to put why: 0 nothing, 1 it boards a vehicle, 2 it sits in something, 3 it gets in or out, 4 its weapon wants it
//   Out: r3 = 1 or 0
// (name unconfirmed)
H3_REPLACE_INT(8209A3C8, unit_is_seen_in_third_person, {
    const uint32_t unit = ctx.r3.u32, why = ctx.r4.u32;
    constexpr uint32_t kBoards = 1, kSits = 2, kGetsInOrOut = 3, kForWeapon = 4;
    GuestFrame frame(ctx, base, 48);
    Store32(why, 0);
    if (unit == kNone)
        return 0;
    const uint32_t data = Data(ctx, unit), parent = Load32(data + 16);
    bool seatWantsIt = false;
    if (parent != kNone)
    {
        // It sits in something. Which animation does it play?
        const uint32_t state = data + SignedShort(data + 336), parentData = Data(ctx, parent);
        const uint32_t animation = (Load16(state + 128) >> 6 & 1) != 0 ? Load32(state + 144) : kNone;
        // What does the definition of the vehicle say about the seat (228 bytes each)?
        bool isForBoarding = false;
        const uint32_t seat = SignedShort(data + 582);
        if ((ShiftBit(Signed8(Load8(parentData + 154))) & kUnitTypeMask) != 0 && seat != kNone)
        {
            const uint32_t flags = Load32(Load32(TagData(Load32(parentData)) + 676) + seat * 228);
            isForBoarding = (flags >> 6 & 1) != 0;
            seatWantsIt = (flags >> 4 & 1) != 0;
        }
        uint32_t reason = kSits;
        if (isForBoarding && True(Call(ctx, base, object_is_in_boarding_mode, unit)))
            reason = kBoards;
        else if (isForBoarding && (animation == names::kExit || animation == names::kExitAndDetach))
            reason = kGetsInOrOut;
        Store32(why, reason);
    }
    // Does the definition of the weapon in its right hand have the bit for this?
    const uint32_t slot = Signed8(Load8(data + 602));
    if (slot != kNone)
    {
        const uint32_t weapon = Load32(data + 608 + slot * 4);
        if (weapon != kNone && (Load32(DefinitionTag(ctx, weapon) + 428) >> 21 & 1) != 0)
        {
            Store32(why, kForWeapon);
            return 1;
        }
    }
    const uint32_t reason = Load32(why);
    return reason == kBoards || reason == kGetsInOrOut || reason == kForWeapon || seatWantsIt ? 1 : 0;
})

// Gives the form of a light: a ball, or a cone like a torch's.
//   In:  r3 light {+4 definition, +8 which one of the level's lights, or NONE}; r4 where to put it {+0 kind, +4 to +20 five numbers} (124
//          bytes)
//   Out: r3 = r4
// (name unconfirmed)
H3_REPLACE_INT(821105C0, light_get_shape, {
    const uint32_t light = ctx.r3.u32, out = ctx.r4.u32;
    GuestFrame frame(ctx, base, 32);
    const uint32_t lightData = TlsElement(ctx, tls::kLights, light, 228), ofLevel = Load32(lightData + 8),
                   definition = TagData(Load32(lightData + 4));
    // The level can have placed it, and give it another form
    const uint32_t volume = ofLevel != kNone ? Load32(Load32(kScenario) + 468) + ofLevel * 140 : 0;
    const bool isOfLevel = volume != 0 && (Load16(volume + 94) & 1) != 0;
    const uint32_t kind = SignedShort(isOfLevel ? volume + 92 : definition + 4);
    // Where the numbers are: width, two proportions, angle, and how far it goes
    const uint32_t width = isOfLevel ? volume + 120 : definition + 12, angle = isOfLevel ? volume + 132 : definition + 8,
                   reach = isOfLevel ? volume + 136 : definition + 8;
    Call(ctx, base, memory_fill, out, 0, 124);
    Store32(out, kind);
    if (kind == 0)
    {
        // A ball: only its radius
        StoreFloat(out + 4, Real(reach));
        StoreFloat(out + 8, Real(reach));
        return out;
    }
    // A cone. Its width at the beginning can't be 0
    StoreFloat(out + 4, Real(width) > Real(kAlmostNothing) ? Real(width) : Real(kAlmostNothing));
    StoreFloat(out + 8, Real(width + 4));
    StoreFloat(out + 12, Real(width + 8));
    StoreFloat(out + 16, Real(angle));
    StoreFloat(out + 20, Real(reach));
    return out;
})

// Notes whether a unit holds one weapon or two, and whether it can use them where it sits.
//   In:  r3 unit; r4 where to put it (12 bytes: +8 one weapon, +9 two, +10 its seat doesn't allow it, or so)
//   Out: r3 as it came
// (name unconfirmed)
H3_REPLACE_INT(8212F438, object_get_weapon_slot_flags, {
    const uint32_t object = ctx.r3.u32, out = ctx.r4.u32;
    // Three single bytes, stored as one word: the check compares stores of the same size
    Store32(out, 0);
    Store32(out + 4, 0);
    uint8_t bytes[4] = { 0, 0, 0, 0 };
    auto finish = [&] {
        Store32(out + 8, (uint32_t(bytes[0]) << 24) | (uint32_t(bytes[1]) << 16) | (uint32_t(bytes[2]) << 8));
        return object;
    };
    const uint32_t data = objects::ObjectData(ctx, object);
    // Which weapon is in this hand? +608 is where the four weapons are, that is 152 words
    auto slotHolds = [&](uint32_t offset) {
        const int32_t slot = LoadS8(data + offset);
        return slot != -1 && Load32(data + uint32_t(slot + 152) * 4) != kNone;
    };
    if (slotHolds(602))
        bytes[slotHolds(603) ? 1 : 0] = 1;
    // What does its seat say? 228 bytes for each seat
    const uint32_t parent = Load32(data + 16);
    if (parent == kNone)
        return finish();
    const int32_t seat = LoadS16(data + 582);
    if (seat == -1)
        return finish();
    const uint32_t flags = Load32(Load32(DefinitionTag(ctx, parent) + 676) + uint32_t(seat) * 228);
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
H3_REPLACE_INT(82258740, object_get_damage_reaction, {
    ppc::FlushModeOff flushModeOff(ctx);
    constexpr uint32_t kScale = 0x82022DB8;  // 0.4
    constexpr uint32_t kMinimum = 0x82022DBC;  // 0.1
    constexpr uint32_t kBipedScale = 0x8203385C;  // 0.2
    constexpr uint32_t kVehicleReal = 0x8203AA48;  // 0.025
    const uint32_t outType = ctx.r4.u32, outReal = ctx.r5.u32;
    const int32_t mode = int32_t(ctx.r6.u32), damage = int32_t(ctx.r7.u32);
    const double scale = ctx.f1.f64;
    const uint32_t header = ObjectHeader(ctx, ctx.r3.u32);
    const uint32_t data = Load32(header + 12);
    const uint32_t type = Load8(header + 3);
    // Two sorts always give the same
    if (mode == 7 || mode == 6)
    {
        Store32(outType, 0);
        StoreFloat(outReal, Single(scale * Real(kScale)));
        return type;
    }
    Store32(outType, 5);
    double value = Single(scale * Real(kScale));
    StoreFloat(outReal, value);
    // In the campaign at least a little
    if (Load32(TlsSlot(ctx, tls::kGameGlobals) + 16) == 1)
    {
        const double minimum = Real(kMinimum);
        if (!(value > minimum))
            value = minimum;
        StoreFloat(outReal, value);
    }
    const uint32_t mask = ShiftBit(type);
    // A biped that isn't dead
    if (mask & 1)
    {
        if ((Load32(data + 276) >> 2) & 1)
            return type;
        Store32(outType, 7);
        StoreFloat(outReal, Single(scale * Real(kBipedScale)));
        return type;
    }
    // A weapon or equipment
    if (mask & 0xC)
    {
        Store32(outType, 5);
        return type;
    }
    // A vehicle; some kinds always give the same
    if (mask & 2)
    {
        Store32(outType, 5);
        if (((Load32(RawTagAddress(Load32(data)) + 780) >> 11) & 1) == 0)
            return type;
        StoreFloat(outReal, Real(kVehicleReal));
        return type;
    }
    // These two kinds of damage count as kind 3
    if (damage == 17 || damage == 18)
        Store32(outType, 3);
    return type;
})

// Gives a number of a piece of equipment that has to do with time, with a certain name.
//   In:  r3 object; r4 name (a string id); r6 where to put the number (0 to 1); r7 where to put whether it is above 0
//   Out: r3 = 1, or 0 when it isn't one of these
// (named after its place in the game's table of what objects consist of; see types/object_parts.md)
H3_REPLACE_INT(820EC0F8, equipment_get_function_value, {
    ppc::FlushModeOff flushModeOff(ctx);
    constexpr uint32_t kScale = 0x8203385C;  // 0.2
    const uint32_t object = ctx.r3.u32, outValue = ctx.r6.u32, outFlag = ctx.r7.u32;
    const int32_t function = int32_t(ctx.r4.u32);
    const double zero = Real(kZero), one = Real(kOne);
    const uint32_t data = objects::ObjectData(ctx, object);
    const uint32_t time = TlsSlot(ctx, tls::kGameTimeGlobals);
    // Ticks times seconds per tick
    auto seconds = [&](uint32_t since) {
        const int32_t ticks = int32_t(Load32(time + 12) - Load32(data + since));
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
        const uint32_t tag = DefinitionTag(ctx, object);
        if (Load32(tag + 488) == 0)
            return 0u;
        // How much of that time is left, not below 0
        double left = Single(Real(Load32(tag + 492) + 36) - seconds(376));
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
    StoreFloat(outValue, value);
    Store8(outFlag, value > zero ? 1 : 0);
    return 1u;
})

// Gives the one number that a creature has besides the usual ones: 1 or 0.
//   In:  r3 object; r4 name (a string id); r6 where to put the number; r7 where to put whether it is above 0
//   Out: r3 = 1, or 0 when it is another name
// (named after its place in the game's table of what objects consist of; see types/object_parts.md)
H3_REPLACE_INT(820E4F78, creature_get_function_value, {
    ppc::FlushModeOff flushModeOff(ctx);
    const uint32_t object = ctx.r3.u32, outValue = ctx.r6.u32, outFlag = ctx.r7.u32;
    // Only this one name is known here
    if (int32_t(ctx.r4.u32) != names::kShooting)
        return 0u;
    const double zero = Real(kZero), one = Real(kOne);
    const uint32_t data = objects::ObjectData(ctx, object);
    // A mark of the object says whether it is 1 or 0
    double value = (Load16(data + 384) & 0x20) != 0 ? one : zero;
    // The original keeps every such number between 0 and 1. This one is that anyway
    if (value > zero)
    {
        if (!(value < one))
            value = one;
    }
    else
        value = zero;
    // When we are being checked: compare these places, too
    StoreFloat(outValue, value);
    Store8(outFlag, value > zero ? 1 : 0);
    return 1u;
})

// Gives where an object's front and top point.
//   In:  r3 object; r4 where to put forward, or 0; r5 where to put up, or 0
//   Out: r3 as it came
// (name unconfirmed)
H3_REPLACE_INT(820A1B48, object_get_orientation, {
    ppc::FlushModeOff flushModeOff(ctx);
    const uint32_t object = ctx.r3.u32, outForward = ctx.r4.u32, outUp = ctx.r5.u32;
    const uint32_t data = objects::ObjectData(ctx, object);
    const uint32_t parent = Load32(data + 16);
    // It isn't attached to anything
    if (parent == kNone)
    {
        for (uint32_t i = 0; i < 12 && outForward != 0; i += 4)
            Store32(outForward + i, Load32(data + 96 + i));
        for (uint32_t i = 0; i < 12 && outUp != 0; i += 4)
            Store32(outUp + i, Load32(data + 108 + i));
        return ctx.r3.u32;
    }
    const uint32_t parentData = objects::ObjectData(ctx, parent);
    // Otherwise turn both with the bone it is attached to
    const uint32_t matrix = parentData + uint32_t(int32_t(LoadS16(parentData + 316)) + int32_t(LoadS8(data + 20)) * 52);
    auto rotate = [&](uint32_t vector, uint32_t out) {
        // The three directions of the bone, each times one of the numbers. That is how a matrix turns a vector
        const double x = Real(vector), y = Real(vector + 4), z = Real(vector + 8);
        for (uint32_t i = 0; i < 12; i += 4)
        {
            // Each part of the result is made of all three parts: y, z and x, in the original's order
            double value = Single(Real(matrix + 16 + i) * y);
            value = Single(Real(matrix + 28 + i) * z + value);
            value = Single(Real(matrix + 4 + i) * x + value);
            StoreFloat(out + i, value);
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
//   In:  r3 biped {+316 where its bones are}; r4 passed on; r5 the record {+0 whether it is a ball, +4 where, +16 how high, +28 passed on, +32
//          biped, +36 how wide}
//   Out: r3 is a leftover
// (name unconfirmed)
H3_REPLACE_INT(824F85F0, biped_obstacle_initialize, {
    ppc::FlushModeOff flushModeOff(ctx);
    const uint32_t biped = ctx.r3.u32, passedOn = ctx.r4.u32, obstacle = ctx.r5.u32;
    GuestFrame frame(ctx, base, 48);
    const uint32_t data = Data(ctx, biped), firstBone = data + SignedShort(data + 316);
    // The pill that stands for it: where, how high, how wide
    const uint32_t heightAt = frame.Address(0), radiusAt = frame.Address(4);
    Call(ctx, base, biped_get_collision_pill, biped, obstacle + 4, heightAt, radiusAt);
    // Its first bone says where it is drawn: that counts for x and y
    StoreFloat(obstacle + 4, Real(firstBone + 40));
    StoreFloat(obstacle + 8, Real(firstBone + 44));
    // It stands upright, so only z has a height. Without a height it is a ball
    const double height = Real(heightAt), zero = Real(kZero);
    Store8(obstacle, height == zero ? 1 : 0);
    StoreFloat(obstacle + 16, zero);
    StoreFloat(obstacle + 20, zero);
    StoreFloat(obstacle + 24, height);
    Store32(obstacle + 28, passedOn);
    // A little wider, so that nobody touches it
    StoreFloat(obstacle + 36, Single(Real(radiusAt) + Real(kRealFifteenHundredths)));
    Store32(obstacle + 32, biped);
    return ctx.r3.u32;
})

// Copies what drawing needs to know about an object's state: how much camouflage, how large its shield is, how it
// glows.
// Each is one byte.
//   In:  r3 object; r4 {+68 areas that show it, +72 the record}
//   Out: r3 = 0, or as it came
// (name unconfirmed)
H3_REPLACE_INT(8215A908, object_render_state_quantize, {
    ppc::FlushModeOff flushModeOff(ctx);
    constexpr uint32_t kQuantizeScale = 0x82000A2C;  // 255.0
    constexpr uint32_t kOffsetScale = 0x8203385C;  // 0.2
    const uint32_t object = ctx.r3.u32, info = ctx.r4.u32;
    const uint32_t record = Load32(info + 72);
    if (record == 0)
        return object;
    const uint32_t header = ObjectHeader(ctx, object);
    const uint32_t data = Load32(header + 12);
    const uint32_t definition = RawTagAddress(Load32(data));
    // In check mode: remember what is there now, to compare later
    const double zero = Real(kZero), one = Real(kOne);
    // From 0 to 1 to a whole number, 0 to 255
    auto quantize = [&](double value) {
        const double scaled = Single(value * Real(kQuantizeScale));
        return uint8_t(int64_t(std::trunc(scaled)) & 0xFF);
    };
    const uint32_t type = Load8(header + 3) & 63u;
    uint8_t b0 = 0, b1 = 0, b2 = 0;
    if (type < 32 && ((1u << type) & kUnitTypeMask) != 0)
    {
        // Camouflage
        double v = Real(data + 856);
        v = v > zero ? (v >= one ? one : v) : zero;
        b0 = quantize(v);
        Store8(record + 570, b0);
        // A shield above 100%: an overshield
        auto clampNanToZero = [&](double w) { return w > zero ? (w < one ? w : one) : zero; };
        const double w = Single(Single(Real(data + 252) - one) * Real(kOffsetScale));
        b1 = quantize(clampNanToZero(w));
        Store8(record + 571, b1);
        b2 = quantize(clampNanToZero(Real(data + 256)));
        Store8(record + 572, b2);
        // A piece of equipment that protects it (an invincibility, for example) makes it glow at least half
        const uint32_t other = Load32(data + 640);
        if (other != kNone)
        {
            double fraction = zero;
            if (Load32(RawTagAddress(objects::ObjectDefinition(ctx, other)) + 536) != 0)
            {
                Call(ctx, base, object_get_timer_fraction_remaining, other);
                fraction = ctx.f1.f64;
            }
            if (fraction > Real(kAlmostNothing))  // "Not a number" (NaN) has to go the same way here as on the console
                Store8(record + 571, b1 > 127 ? b1 : uint8_t(127));
        }
    }
    else
    {
        Store8(record + 570, 0);
        Store8(record + 571, 0);
        Store8(record + 572, 0);
    }
    Store8(record + 569, 0);
    // The ball around it
    Copy(record + 576, data + 32, 16);
    uint32_t mask = 0;
    Store32(info + 68, mask);
    // Is it part of any of the cutscene's lights, or the like? One bit for each
    if ((Load32(data + 4) >> 15) & 1)
    {
        const uint32_t table = TlsSlot(ctx, tls::kCinematicNow);
        const int32_t count = int32_t(Load32(table + 4020));
        // Go through all of them; each has 132 bytes, with a list of its objects from +36 on
        for (int32_t i = 0; i < count; i++)
        {
            const uint32_t entry = table + 4024 + uint32_t(i) * 132;
            const int32_t listed = int32_t(Load32(entry + 32));
            for (int32_t j = 0; j < listed; j++)
                // This object is in its list: turn on the bit for it. There are only 32 bits
                if (Load32(entry + 36 + uint32_t(j) * 4) == object)
                {
                    mask |= i < 32 ? 1u << i : 0u;
                    Store32(info + 68, mask);
                    break;
                }
        }
    }
    const uint32_t effect = Load32(definition + 64);
    // This kind is always drawn like that
    if (effect != kNone && (Load32(RawTagAddress(effect) + 232) & 1))
        Store8(record + 570, 255);
    return 0u;
})

// Gives what drawing has to know about an object: its type, some flags and the ball around it.
//   In:  r3 object {+48 the ball}; r4 where to put it {+0 type, +1 flags: 1 isn't to be drawn, 2 has no shadow, 4 dead, 8 visible, +2 what
//          object_saved_flags_get says, +4 middle, +16 radius}
//   Out: r3 = 1 when it is hidden, else 0
// (name unconfirmed)
H3_REPLACE_INT(820E3730, object_get_render_description, {
    const uint32_t object = ctx.r3.u32, out = ctx.r4.u32;
    constexpr uint32_t kDead = 4, kVisible = 8, kMachinePart = 9;
    GuestFrame frame(ctx, base, 32);
    const uint32_t data = Data(ctx, object);
    const uint32_t savedFlags = (Load32(data + 4) >> 9 & 1) != 0 ? Call(ctx, base, object_saved_flags_get, object) : 0;
    // Has it a model that can be drawn?
    const uint32_t definition = TagData(Load32(data)), model = Load32(definition + 64);
    const bool canBeDrawn = model != kNone && Load32(TagData(model) + 12) != kNone;
    // Does it cast a shadow? The definition says it, or its type
    bool hasShadow = false;
    if ((Load16(data + 4) & 1) == 0 && (Load16(definition + 2) & 1) == 0)
    {
        const uint32_t shadow = SignedShort(definition + 24), type = SignedShort(definition);
        if (shadow == 0)
            hasShadow = type <= 2;
        else if (shadow != 1)
            hasShadow = type != 5 && type != 3 && type != 9;
    }
    uint32_t flags = hasShadow ? 0 : 2;
    // It, or something it is attached to, may be hidden
    if (!canBeDrawn || True(Call(ctx, base, object_or_parent_is_hidden, object)) || Load8(data + 154) == kMachinePart)
        flags |= 1;
    // Only a biped can be dead
    const uint32_t type = Load8(data + 154);
    if (type == 0 && (Load32(data + 276) >> 2 & 1) != 0)
        flags |= kDead;
    const uint32_t isHidden = Call(ctx, base, object_or_parent_is_hidden, object);
    if (!True(isHidden) && type != kMachinePart)
        flags |= kVisible;
    StoreFloat(out + 16, Real(data + 60));
    Store8(out, type);
    Store16(out + 2, savedFlags);
    Store8(out + 1, flags);
    Copy(out + 4, data + 48, 12);
    return isHidden;
})

// Gives where an object is in the world.
//   In:  r3 object {+16 what it is attached to, +20 to which bone, +84 position}; r4 where to put it
//   Out: r3 = r4
// (name unconfirmed)
H3_REPLACE_INT(8209A080, object_get_origin, {
    const uint32_t object = ctx.r3.u32, out = ctx.r4.u32;
    GuestFrame frame(ctx, base, 16);
    const uint32_t data = Data(ctx, object), parent = Load32(data + 16), position = data + 84;
    if (parent == kNone)
    {
        // It isn't attached to anything: its position is that in the world
        Copy(out, position, 12);
        return out;
    }
    // Otherwise it is as seen from a bone of what it is attached to
    const uint32_t parentData = Data(ctx, parent), bone = parentData + SignedShort(parentData + 316) + Signed8(Load8(data + 20)) * 52;
    Call(ctx, base, matrix4x3_transform_point, bone, position, out);
    return out;
})

H3_GAME_FUNCTION(820A1CB8, vehicle_passenger_iterator_new);
H3_GAME_FUNCTION(820A1D78, object_passenger_iterator_next);

namespace
{
    // Makes a level direction 1 long: divide it by its length, unless that is nearly 0
    void Normalize2(double& x, double& y)
    {
        // By Pythagoras
        double length = Single(std::sqrt(Single(y * y + Single(x * x))));
        if (std::fabs(length) < Real(kAlmostNothing))
            return;
        // Dividing once and multiplying twice is faster than dividing twice
        double inverse = Single(Real(kOne) / length);
        x = Single(inverse * x);
        y = Single(y * inverse);
    }

    // Turns the way the driver steers (+496, as seen from where the driver looks) into how that is seen from the vehicle. Two
    // functions below do this
    uint32_t SteeringFromBody(const PPCContext& ctx, uint32_t object, uint32_t out)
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
        StoreFloat(out + 8, Real(data + 504));
        StoreFloat(out + 4, p0 * s + Single(p1 * c));
        StoreFloat(out + 0, p0 * c - Single(p1 * s));
        return object;
    }
}

// Gives how the driver of a vehicle that hovers steers, as seen from where the vehicle points: the driver may look elsewhere, and
// "forward" is where the driver looks.
//   In:  r3 vehicle {+96 where it points, +400 where the driver looks, +496 how the driver steers}; r4 where to put it (three
//        numbers)
//   Out: r3 as it came
// (name after what it does; the steps of alien scouts and guardians ask it)
H3_REPLACE_INT(82367060, vehicle_get_steering_from_body, {
    ppc::FlushModeOff flushModeOff(ctx);
    return SteeringFromBody(ctx, ctx.r3.u32, ctx.r4.u32);
})

// Gives how the driver of an alien scout (such as a Ghost) steers. One kind of them can only go forward and back.
//   In:  r3 vehicle {+496 how the driver pushes the stick}; r4 where to put it
//   Out: r3 as it came
// (name unconfirmed)
H3_REPLACE_INT(82372970, scout_get_steering, {
    const uint32_t vehicle = ctx.r3.u32, out = ctx.r4.u32;
    constexpr uint32_t kOnlyForward = 4;
    const uint32_t data = Data(ctx, vehicle);
    // The definition says which kind of scout it is
    if (Load8(Load32(TagData(Load32(data)) + 824) + 40) != kOnlyForward)
        return Call(ctx, base, vehicle_get_steering_from_body, vehicle, out);
    Copy(out, data + 496, 12);
    StoreFloat(out + 4, Real(kZero));
    return vehicle;
})

// Notes for the AI where an object is.
//   In:  r3 object {+16 on what it is}; r4 record {+0 flags: 1 it is attached to something, +20 where, +32 part of the level}
//   Out: r3 is a leftover
// (name unconfirmed)
H3_REPLACE_INT(82526B00, ai_object_record_from_object, {
    const uint32_t object = ctx.r3.u32, record = ctx.r4.u32;
    constexpr uint32_t kIsAttached = 1;
    GuestFrame frame(ctx, base, 16);
    const uint32_t data = Data(ctx, object);
    Call(ctx, base, object_get_origin, object, record + 20);
    // It isn't in a known part of the level yet
    Store32(record + 32, kNone);
    Store16(record, Load32(data + 16) != kNone ? Load16(record) | kIsAttached : Load16(record) & ~kIsAttached);
    return ctx.r3.u32;
})

// Works out to which team a unit belongs: that of its player or actor; a vehicle has the team of who sits in it.
//   In:  r3 unit {+364 actor, +376 the team, +380 player}
//   Out: r3 is what the last function left, or as it came
// (name unconfirmed)
H3_REPLACE_INT(82323D58, unit_update_team, {
    const uint32_t unit = ctx.r3.u32;
    constexpr uint32_t kVehicle = 1;
    GuestFrame frame(ctx, base, 80);
    const uint32_t data = Data(ctx, unit), teamAt = data + 376;
    // Dead: it keeps its team
    if ((Load32(data + 276) >> 2 & 1) != 0)
        return ctx.r3.u32;
    // Does a player or an actor steer it? Then their team
    const uint32_t player = Load32(data + 380), actor = Load32(data + 364);
    if (player != kNone)
    {
        Store32(teamAt, Load32(TlsElement(ctx, tls::kPlayers, player, 880) + 312));
        return ctx.r3.u32;
    }
    if (actor != kNone)
    {
        Store32(teamAt, SignedShort(Actor(ctx, actor) + 32));
        return ctx.r3.u32;
    }
    // Nobody. Only for a vehicle is there more to look at: who sits in it?
    if (Load8(data + 154) != kVehicle)
        return ctx.r3.u32;
    // Somebody who has only jumped on (boarding) counts apart
    uint32_t team = kNone, teamOfBoarding = kNone;
    const uint32_t search = frame.Address(0);
    Call(ctx, base, vehicle_passenger_iterator_new, search, unit);
    while (True(Call(ctx, base, object_passenger_iterator_next, search)))
    {
        // Both have been found: that is enough
        if (team != kNone && teamOfBoarding != kNone)
            break;
        // What does the definition say about this seat (228 bytes each)?
        const uint32_t passenger = Data(ctx, Load32(search + 16)), seat = SignedShort(search + 20), seatOwner = Load32(search + 12);
        if (seat != kNone && seatOwner != kNone)
        {
            const uint32_t flags = Load32(Load32(DefinitionTag(ctx, seatOwner) + 676) + seat * 228);
            ((flags >> 11 & 1) != 0 ? teamOfBoarding : team) = Load32(passenger + 376);
        }
    }
    // Empty, or both teams are on it: none
    Store32(teamAt, team == teamOfBoarding || teamOfBoarding == kNone ? team : kNone);
    return ctx.r3.u32;
})

#endif
