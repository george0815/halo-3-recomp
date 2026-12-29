// Questions about objects that touch, hit or hurt each other: may these two touch? What kind of hit was it? Which weapon is
// best against this target?
//
// These functions only read. What the functions they call write goes into a buffer on the stack (a GuestFrame).
//
// A physics body here is one of the records of 144 bytes that connect an object with the physics engine (Havok).
// H3Native/README.md explains how to read these functions; names are guesses.

#include "cseries/ppc_float.h"
#include "game/game_state_layout.h"
#include "guest_call.h"
#include "objects/object_reads.h"
#include "replace.h"
#include "types/variables_drawing.h"
#include "types/variables_objects.h"

#include <cmath>
#include <cstdint>
#include <cstdlib>
#include <initializer_list>

H3_GAME_FUNCTION(82088CD0, player_mapping_get_appearance);
H3_GAME_FUNCTION(820AE098, object_or_carrying_vehicle);
H3_GAME_FUNCTION(820CB738, actor_get_squad_leader_relation);
H3_GAME_FUNCTION(82261FA0, biped_is_crouched);
H3_GAME_FUNCTION(82325780, object_get_range_class);
H3_GAME_FUNCTION(82327B38, unit_seat_test_flag);
H3_GAME_FUNCTION(82564120, unit_current_weapon_is_scary);

namespace
{
    using namespace h3::native::vars;
    namespace objects = h3::native::objects;
    using objects::Load16;
    using objects::Load32;
    using objects::Load8;
    using objects::Single;
    namespace ppc = h3::native::cseries::ppc;
    namespace tls = h3::native::game::tls;
    using h3::native::Call;
    using h3::native::GuestFrame;

    constexpr uint32_t kNone = 0xFFFFFFFF;

    // Reads a float from the game's memory
    double Real(uint32_t address) { return double(objects::LoadFloat(address)); }
    // Reads a 16-bit number that can be below 0
    int32_t Short(uint32_t address) { return int16_t(Load16(address)); }
    // An object's entry in the table of all objects: 16 bytes, with its type at +3 and the address of its data at +12
    uint32_t Header(const PPCContext& ctx, uint32_t object)
    {
        return Load32(objects::TlsSlot(ctx, tls::kObjects) + 68) + ((object << 4) & 0x000FFFF0);
    }
    // An object's data: where it is, how fast it moves, what it belongs to, and so on
    uint32_t Data(const PPCContext& ctx, uint32_t object) { return Load32(Header(ctx, object) + 12); }

    constexpr uint32_t kZero = 0x8202251C;  // 0.0

    // An element of the data array at Load32(global), `size` bytes each.
    uint32_t Element(uint32_t array, uint32_t handle, uint32_t size)
    {
        return Load32(array + 68) + (handle & 0xFFFF) * size;
    }

    // An element of one of the game's tables: which slot has the table, which element, and how large each one is
    uint32_t TlsElement(const PPCContext& ctx, uint32_t slot, uint32_t handle, uint32_t size)
    {
        return Element(objects::TlsSlot(ctx, slot), handle, size);
    }

    constexpr uint32_t kActorSize = 2700;
    constexpr uint32_t kOne = 0x820221FC;  // 1.0
    constexpr uint32_t kUnitKinds = 4099;

    // The squared distance of two points, summed the original's way.
    double DistanceSquared(uint32_t a, uint32_t b)
    {
        // By Pythagoras, but without the root. The order of the additions is the original's; another order would
        // round differently
        double x = Single(Real(a) - Real(b)), y = Single(Real(a + 4) - Real(b + 4)), z = Single(Real(a + 8) - Real(b + 8));
        return Single(y * y + Single(x * x + Single(z * z)));
    }

    // The physics model (+60) of an object's model (+64).
    uint32_t PhysicsModel(const PPCContext& ctx, uint32_t object)
    {
        // From the object to its definition, from there to its model, and to the model's physics
        uint32_t model = objects::RawTagAddress(Load32(objects::RawTagAddress(Load32(Data(ctx, object))) + 64));
        return objects::RawTagAddress(Load32(model + 60));
    }

    uint32_t TypeBit(const PPCContext& ctx, uint32_t object)
    {
        // One bit for each type, so that one can ask for several types at once
        return objects::ShiftBit(Load8(Header(ctx, object) + 3));
    }

    uint32_t HierarchyElement(uint32_t hierarchy)
    {
        return Element(Load32(kPhysicsBodies), hierarchy, 144);
    }
}

// Whether a zone of force (such as that of a gravity lift) acts on a physics body.
//   In:  r3 body with the zone; r4 the other body; r5 which zone
//   Out: r3 = 1 or 0
// (name unconfirmed)
H3_REPLACE_INT(822523E8, phantom_affects_body, {
    // Which objects do they belong to?
    uint32_t owner = Load32(HierarchyElement(ctx.r3.u32) + 8), other = Load32(HierarchyElement(ctx.r4.u32) + 8);
    uint32_t physics = PhysicsModel(ctx, owner), data = Data(ctx, other), bit = TypeBit(ctx, other);
    uint32_t phantom = Load32(physics + 104) + ctx.r5.u32 * 12;
    // The zone's kind says whom it leaves alone
    uint32_t flags = Load32(Load32(physics + 56) + uint32_t(Short(phantom + 8) * 104));
    // A unit with a player; and a dead biped
    bool manned = (bit & kUnitKinds) != 0 && Load32(data + 380) != kNone;
    bool hidden = (bit & 1) != 0 && (Load32(data + 276) & 4) != 0;
    if (((flags & 8) != 0 && manned) || ((flags & 0x10) != 0 && !manned) || ((flags & 0x8000000) != 0 && hidden))
        return 0;
    return 1;
})

// Whether two objects can push each other, or go through each other.
//   In:  r3 and r4 objects
//   Out: r3 = 1 or 0
// (name unconfirmed)
H3_REPLACE_INT(82261E38, objects_may_touch, {
    uint32_t first = ctx.r3.u32, second = ctx.r4.u32;
    auto biped = [&](uint32_t object) { return (TypeBit(ctx, object) & 1) != 0; };
    // In two kinds of game players go through each other
    uint32_t engine = Load8(objects::TlsSlot(ctx, tls::kGameGlobals) + 20);
    if ((engine == 4 || engine == 5) && biped(first) && biped(second))
        return 0;
    // A biped in state 6 is held by the physics engine as a whole (it is dead, for example)
    for (uint32_t object : {first, second})
        if (biped(object) && Load8(Data(ctx, object) + 1218) == 6)
            return 0;
    return (Call(ctx, base, biped_is_crouched, second) & 0xFF) != 0 ? 0u : 1u;
})

// Gives how far the nearest point of a list is.
//   In:  r3 point; r4 list; r5 how many
//   Out: f1 = distance times itself; a very large number for an empty list
// (name unconfirmed)
H3_REPLACE_FLOAT(82363660, point_list_nearest_squared, {
    ppc::FlushModeOff flushModeOff(ctx);
    double nearest = Real(0x820330B0);  // 32767.0
    for (int32_t i = 0; i < ctx.r5.s32; i++)
        if (double distance = DistanceSquared(ctx.r3.u32, ctx.r4.u32 + uint32_t(i) * 12); nearest > distance)
            nearest = distance;
    return float(nearest);
})

// Whether an effect has to be worked out: is it near one of the players, or at least in a room they can see?
//   In:  r3 effect {+4 definition, +104 place}
//   Out: r3 = 1 or 0
// (name unconfirmed)
H3_REPLACE_INT(82233B10, effect_is_in_view, {
    ppc::FlushModeOff flushModeOff(ctx);
    uint32_t tag = Load32(ctx.r3.u32 + 4), place = Load32(ctx.r3.u32 + 104);
    // It isn't in any room: yes
    if (tag == kNone || place == 0 || Load8(place + 24) == 255)
        return 1;
    // In a scene that is played (a cinematic): always
    if (uint32_t globals = objects::TlsSlot(ctx, tls::kCinematics); globals != 0 && Load8(globals + 5) != 0)
        return 1;
    uint32_t definition = objects::RawTagAddress(tag);
    // The definition gives two distances: nearer than the first always, farther than the second never
    double always = Real(definition + 76), never = Real(definition + 80), nearest = Real(0x82021694);
    if (always == 0.0 || never == 0.0)
        return 1;
    // How far away is the nearest camera? There are four players at most
    for (uint32_t user = 0; user < 4; user++)
    {
        uint32_t camera = Call(ctx, base, player_mapping_get_appearance, user);
        if (camera == 0)
            continue;
        double x = Single(Real(place + 8) - Real(camera)), y = Single(Real(place + 12) - Real(camera + 4));
        double z = Single(Real(place + 16) - Real(camera + 8));
        double distance = Single(y * y + Single(z * z + Single(x * x)));
        if (distance < nearest)
            nearest = distance;
    }
    // Compare the squares: that saves a square root
    if (nearest < Single(always * always))
        return 1;
    if (nearest > Single(never * never))
        return 0;
    // In between: is its room seen by somebody? One bit for each room; >> 5 picks the word (32 bits in each), & 31
    // the bit
    int32_t bsp = int8_t(Load8(place + 24));
    uint32_t cluster = Load8(place + 25);
    return Load32(kVisibleClusters + (uint32_t(bsp * 8) + (cluster >> 5)) * 4) >> (cluster & 31) & 1;
})

// Whether a point is inside a surface of the level (a polygon with any number of corners).
//   In:  r3 shape; r4 how many breakable parts; r5 which are whole, one bit each, or 0; r6 surface; r7 from which
//        side to look: along x, y or z; r8 from the front or the back; r9 point {two numbers}
//   Out: r3 = 1 or 0
// (name unconfirmed)
H3_REPLACE_INT(822B35A0, collision_surface_contains, {
    ppc::FlushModeOff flushModeOff(ctx);
    constexpr uint32_t kPlaneAxes = 0x8203AB30;  // which two axes are left when one is dropped, for each axis and side (6 bytes each)
    uint32_t bsp = ctx.r3.u32, broken = ctx.r5.u32, index = ctx.r6.u32, surface = Load32(bsp + 64) + index * 12;
    int32_t set = Short(surface + 8);
    // Glass that is broken isn't there any more
    if (broken != 0 && (Load8(surface + 10) & 8) != 0 && set >= 0 && set < int16_t(uint16_t(ctx.r4.u32)))
    {
        int32_t bit = Short(surface + 6);
        if ((Load32(broken + uint32_t(set * 14 + (bit >> 5) + 2) * 4) >> (bit & 31) & 1) == 0)
            return 0;
    }
    // Looking along one axis, only the other two count
    uint32_t plane = uint32_t(int16_t(uint16_t(ctx.r7.u32)) * 2) + (ctx.r8.u32 & 0xFF);
    uint32_t u = uint32_t(Short(kPlaneAxes + plane * 6)) * 4, v = uint32_t(Short(kPlaneAxes + plane * 6 + 2)) * 4;
    // Go round along the edges. Each edge has a surface on both sides, so it can go either way
    double x = Real(ctx.r9.u32), y = Real(ctx.r9.u32 + 4);
    uint32_t first = Load16(surface + 2), current = first;
    do
    {
        uint32_t edge = Load32(bsp + 76) + current * 12, side = uint32_t(Short(edge + 10)) == index ? 1 : 0;
        uint32_t from = Load32(bsp + 88) + Load16(edge + side * 2) * 16;
        uint32_t to = Load32(bsp + 88) + Load16(edge + (side ^ 1) * 2) * 16;
        // On which side of the edge is the point? The cross product tells
        double dx = Single(x - Real(from + u)), dy = Single(y - Real(from + v));
        double across = Single(Single(Real(to + u) - Real(from + u)) * dy);
        // Outside of one edge is outside of all
        if (Single(Single(Real(to + v) - Real(from + v)) * dx - across) > Real(kZero))
            return 0;
        current = Load16(edge + (side + 2) * 2);
    } while (current != first);
    return 1;
})

// Tells what kind of hit it was, for the sound and the effect.
//   In:  r3 who did it, or NONE; r4 and r5 what hit each other
//   Out: r3 = 0 a creature, 1 a vehicle, 2 two loose things, 3 something else
// (name unconfirmed)
H3_REPLACE_INT(822490D8, impact_kind_get, {
    uint32_t second = ctx.r4.u32, third = ctx.r5.u32;
    if (ctx.r3.u32 == kNone)
    {
        // 2049 is the bits of bipeds and creatures, 2 that of vehicles
        uint32_t bit = TypeBit(ctx, second);
        if ((bit & 2049) != 0)
            return 0;
        if ((bit & 2) != 0)
            return 1;
    }
    if (second == kNone || third == kNone)
        return 3;
    // Do both have a physics body?
    uint32_t hierarchies[] = {Load32(Data(ctx, second) + 160), Load32(Data(ctx, third) + 160)};
    if (hierarchies[0] == kNone || hierarchies[1] == kNone)
        return 3;
    for (uint32_t hierarchy : hierarchies)
    {
        uint32_t element = HierarchyElement(hierarchy);
        int32_t body = int8_t(Load8(element + 12));
        if (body < 0 || body >= int32_t(Load32(element + 36)))
            return 3;
        // Kinds 6 and 7 of movement don't move freely
        uint32_t motion = Load8(Load32(Load32(element + 32) + uint32_t(body) * 72 + 64) + 168);
        if (motion == 7 || motion == 6)
            return 3;
    }
    return 2;
})

// Gives how good a seat (of a vehicle, or at a gun) would be for an actor now; it takes the best one.
//   In:  r3 the actor; r4 the vehicle; r5 which of its seats; r7 1 when the actor is there already; f1 how far away it is
//   Out: f1 = the number
// (name unconfirmed)
H3_REPLACE_FLOAT(8251A838, actor_seat_score_get, {
    ppc::FlushModeOff flushModeOff(ctx);
    uint32_t actor = ctx.r3.u32, vehicle = ctx.r4.u32, seat = ctx.r5.u32;
    int32_t index = int16_t(uint16_t(seat));
    bool atHand = (ctx.r7.u32 & 0xFF) != 0;
    double distance = ctx.f1.f64, score = Real(kZero), bonus = Real(0x82022BA4);
    uint32_t data = TlsElement(ctx, tls::kActors, actor, kActorSize);
    uint32_t definition = objects::RawTagAddress(Load32(Data(ctx, vehicle)));
    // Too far to go there
    if (!atHand && distance > Real(0x8202AF7C))  // 30.0
        return float(score);
    // The one it uses now is better, or it would change all the time
    if (Load32(data + 1364) == vehicle && Short(data + 1374) == index)
        score = bonus;
    else if (Load32(data + 1360) == Call(ctx, base, object_or_carrying_vehicle, vehicle) && Short(data + 1376) >= 3)
        return float(score);
    // Some are for those who follow a leader
    if ((Call(ctx, base, actor_get_squad_leader_relation, actor) & 0xFFFF) == 3
        && (Call(ctx, base, unit_seat_test_flag, vehicle, seat, 21u) & 0xFF) != 0)
        score = Single(score + bonus);
    // The nearer the better
    if (atHand)
        score = Single(score + Real(kOne));
    else
        score = Single(Single(Real(0x82022850) / Single(distance + Real(kOne))) + score);
    // For somebody with a powerful weapon in their hands, the seats of the driver and the gunner count otherwise than the others.
    uint32_t unit = Load32(data + 20);
    if (unit == kNone || (Call(ctx, base, unit_current_weapon_is_scary, unit) & 0xFF) == 0)
        return float(score);
    uint32_t flags = Load32(Load32(definition + 676) + uint32_t(index * 228));
    return float(Single(score * Real((flags & 0xC) != 0 ? 0x82022DBC : 0x82024264)));
})

// Packs an object's most important flags into a short number, to save it or send it over the network.
//   In:  r3 object
//   Out: r3 = flags
// (name unconfirmed)
H3_REPLACE_INT(820E3938, object_saved_flags_get, {
    uint32_t header = Header(ctx, ctx.r3.u32), data = Load32(header + 12), flags = Load32(data + 4), result = 0;
    uint32_t more = Load32(data + 172), type = uint32_t(int32_t(int8_t(Load8(data + 154))));
    // Set a bit when the condition is true
    auto set = [&](uint32_t bit, bool on) { result |= on ? bit : 0; };
    // 1 hidden or gone, 2 and 4 from its flags, 8 can't be hurt...
    set(1, (Load8(header + 2) & 0x10) != 0 || (flags & 1) != 0);
    set(2, (flags & 0x100000) != 0);
    set(4, (flags & 0x400000) == 0);
    set(8, (Load8(data + 187) & 4) != 0);
    set(0x10, (flags & 0x80000000) == 0);
    // 0x20 a dead biped, 0x40 and 0x80 for two other types
    set(0x20, type == 0 && (Load32(data + 276) & 4) != 0);
    set(0x40, type == 10 && (Load32(data + 352) & 2) != 0);
    set(0x80, type == 6 && (Load32(data + 352) & 8) != 0);
    set(0x100, (more & 0x200000) != 0);
    // 7307 is the bits of all types that can move
    set(0x200, (objects::ShiftBit(type) & 7307) != 0);
    set(0x400, (more & 0x400000) != 0);
    return result;
})

// Works out how fast to speed up or slow down so that something arrives at its place just when it stops: a turret
// that turns, for example.
//   In:  f1 speed now; f2 the greatest slowing; f3 least and f4 greatest result; f5 how far still
//   Out: f1 = change of speed per second
// (name unconfirmed)
H3_REPLACE_FLOAT(82377118, arrival_acceleration_get, {
    ppc::FlushModeOff flushModeOff(ctx);
    constexpr uint32_t kSelect = 0x820585D0;  // {-1, 1}: the sign, by whether a number is below 0
    double current = ctx.f1.f64, f2 = ctx.f2.f64, least = ctx.f3.f64, most = ctx.f4.f64, rate = ctx.f5.f64;
    double tick = Real(objects::TlsSlot(ctx, tls::kGameTimeGlobals) + 8), zero = Real(kZero), half = Real(0x82022DC0);
    // The speed with which it would be there in the next tick
    double wanted = Single(-(tick * f2 - Single(rate / tick)));
    // How long does it take to stop, and how far does it get?
    double limit = std::fabs(current > zero ? f2 : Single(f2 + most));
    double time = limit < Real(0x8202490C) ? Real(0x820336F0)  // 0.0001; 1000.0
                                           : Single(std::fabs(Single(current / limit)) / tick);
    double reach = std::fabs(Single(Single(Single(tick * time) * current) * half));
    // It can't stop in time at this speed any more, or only just: the speed from which one can still stop is the
    // root of 2 * acceleration * distance
    if (!(Single(reach - Real(0x82022DBC)) < std::fabs(rate)))
    {
        double sign = rate == zero ? 0.0 : rate < zero ? -1.0 : 1.0;
        double root = Single(std::sqrt(std::fabs(Single(Single(limit * rate) / Single(tick * half)))));
        wanted = Single(root * sign - Single(tick * f2));
    }
    // Never faster than that
    double bound = Single(std::sqrt(Single(Single(limit * std::fabs(rate)) * Real(0x820242D8))));
    double select = Real(kSelect + (bound < zero ? 0 : 4));
    double upper = select >= 0.0 ? bound : Real(0x82021694);
    double lower = select >= 0.0 ? Real(0x82022024) : bound;
    double least2 = wanted > lower ? wanted : lower;
    wanted = least2 < upper ? least2 : upper;
    // From the speed to the change of speed, within the limits
    double result = Single(Single(wanted - current) / tick);
    double atLeast = result > least ? result : least;
    return float(atLeast < most ? atLeast : most);
})

// Decides how a character reacts to being hurt: flinch a bit, stagger, or in which way to die.
//   In:  r3 character; r4 1 dead; r5 to r9 how: 1 or 0 each; f2 how much damage
//   Out: r3 = 0 nothing, 1 and 2 weak and strong, 3 to 7 ways to die
// (name unconfirmed)
H3_REPLACE_INT(82325898, damage_reaction_kind_get, {
    ppc::FlushModeOff flushModeOff(ctx);
    auto set = [](uint32_t value) { return (value & 0xFF) != 0; };
    uint32_t object = ctx.r3.u32, data = Data(ctx, object), definition = objects::RawTagAddress(Load32(data));
    bool held = set(ctx.r7.u32);
    bool fixed = set(ctx.r8.u32);
    // Dead. In what way?
    if (set(ctx.r4.u32))
    {
        if (set(ctx.r5.u32))
            return 6;
        if (set(ctx.r6.u32))
            return 5;
        // So much that nothing is left of it?
        double most = Real(definition + 388);
        if (!set(ctx.r9.u32) && most > Real(kZero) && Single(Real(data + 260) + ctx.f2.f64) > most)
            return 7;
        return 3;
    }
    // It has been dead already: no reaction
    if ((Load32(data + 276) & 4) != 0)
        return 0;
    GuestFrame buffer(ctx, base, 32);
    uint32_t kind = buffer.Address(0);
    h3::GuestRef<uint32_t>(kind) = 0;
    // How strong was it, for this character?
    Call(ctx, base, object_get_range_class, object, 0u, ctx.r5.u32, kind);
    int32_t result = fixed ? 2 : int32_t(Load32(kind));
    // Players, and those who hold on to something, only flinch
    bool small = (!fixed && held) || (Load32(data + 372) & 0x20) != 0 || Load32(data + 380) != kNone;
    return uint32_t(small && result > 1 ? 1 : result);
})
