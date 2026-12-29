// Questions about actors, weapons, the menus and the game, distances for scripts, and the alpha (how see-through a pixel
// is) of a packed texture. Nothing in the game changes here.
// H3Native/README.md explains how to read these functions; names are guesses.

#include "cseries/data_array.h"
#include "cseries/ppc_float.h"
#include "game/game_state_layout.h"
#include "objects/call_helpers.h"
#include "replace.h"
#include "types/behavior_names.h"
#include "types/variables_ai.h"
#include "types/variables_films.h"
#include "types/variables_levels.h"

#include <cmath>
#include <cstdint>
#include <cstdlib>
#include <initializer_list>

H3_GAME_FUNCTION(820807A0, game_is_playback);
H3_GAME_FUNCTION(8209A080, object_get_origin);
H3_GAME_FUNCTION(8209CB80, object_get_velocities);
H3_GAME_FUNCTION(820A1CB8, vehicle_passenger_iterator_new);
H3_GAME_FUNCTION(820A1D78, object_passenger_iterator_next);
H3_GAME_FUNCTION(820A4288, film_is_watched);
H3_GAME_FUNCTION(820A9548, vehicle_get_physics_type);
H3_GAME_FUNCTION(820AC748, object_try_and_get_and_verify_type);
H3_GAME_FUNCTION(820AFB40, actor_get_current_weapon_properties);
H3_GAME_FUNCTION(820B7EB8, actor_get_destination_radius);
H3_GAME_FUNCTION(820C0430, character_get_weapon_properties);
H3_GAME_FUNCTION(820C5078, firing_position_get);
H3_GAME_FUNCTION(820C51D0, ai_point_get_world_position);
H3_GAME_FUNCTION(8211BB78, actor_target_memory_get);
H3_GAME_FUNCTION(82120570, object_list_get_next);
H3_GAME_FUNCTION(8212B898, vector3d_is_unit);
H3_GAME_FUNCTION(821E1E68, film_clip_get_state);
H3_GAME_FUNCTION(8225A988, object_get_physics_layer);
H3_GAME_FUNCTION(822A6000, bitmap_get_sequence_image);
H3_GAME_FUNCTION(82347268, unit_get_weapon_in_use);
H3_GAME_FUNCTION(82351268, weapon_get_age);
H3_GAME_FUNCTION(8253DC98, vehicle_is_manned);
H3_GAME_FUNCTION(825409A8, behavior_wander_wants);

namespace
{
    using namespace h3::native;
    using namespace h3::native::objects::call_helpers;
    using h3::native::objects::Load16;
    using h3::native::objects::Load32;
    using h3::native::objects::Load8;
    using h3::native::objects::LoadFloat;
    using h3::native::objects::RawTagAddress;
    using h3::native::objects::Single;
    using h3::native::objects::TlsSlot;
    namespace ppc = cseries::ppc;
    using namespace h3::native::vars;
    namespace behaviors = h3::native::behaviors;  // the numbers of what AI characters do
    namespace tls = h3::native::game::tls;
    using h3::native::Call;
    using h3::native::GuestFrame;

    // An object's entry in the table of all objects: 16 bytes, with its type at +3 and the address of its data at +12
    uint32_t Header(const PPCContext& ctx, uint32_t object)
    {
        return Load32(TlsSlot(ctx, tls::kObjects) + 68) + ((object << 4) & 0x000FFFF0);
    }

    constexpr uint32_t kActorSize = 2700;
    constexpr uint32_t kFifteen = 0x82022BBC;  // 15.0
    constexpr uint32_t kNothing = 0x82032938;  // -1.0

    // The distance from a point to the nearest object of a list, kNothing's value without any.
    float NearestInGroup(PPCContext& ctx, uint8_t* base, uint32_t group, double x, double y, double z);

    float NearestInGroup(PPCContext& ctx, uint8_t* base, uint32_t group, double x, double y, double z)
    {
        GuestFrame buffer(ctx, base, 48);
        uint32_t point = buffer.Address(16), next = buffer.Address(0);
        double farthest = Real(kLargest), nearest = farthest;
        h3::GuestRef<uint32_t>(next) = Load32(TlsElement(ctx, tls::kObjectLists, group, 12) + 8);
        // Set up a cursor over the list
        uint32_t object = Call(ctx, base, object_list_get_next, group, next), entry = Load32(next);
        uint32_t entries = TlsSlot(ctx, tls::kObjectListEntries);
        while (object != kNone)
        {
            Call(ctx, base, object_get_origin, object, point);
            // How far away is it? By Pythagoras
            double dx = Single(Real(point) - x), dy = Single(Real(point + 4) - y), dz = Single(Real(point + 8) - z);
            double distance = Single(std::sqrt(Single(dy * dy + Single(dx * dx + Single(dz * dz)))));
            if (nearest > distance)
                nearest = distance;
            object = kNone;
            // Go on to the next (each entry knows the one after it)
            if (entry != kNone)
            {
                uint32_t element = Element(entries, entry, Load32(entries + 36));
                object = Load32(element + 4);
                entry = Load32(element + 8);
            }
        }
        // Without any object the answer is -1
        return nearest == farthest ? LoadFloat(kNothing) : float(nearest);
    }
}

// Has an actor drive about in its vehicle while it fights, as long as there are places for that.
//   In:  r3 actor
//   Out: r3 = 135 (wander), or NONE
// (name from the game's own list of behaviors: "vehicle_engage_wander_impulse")
H3_REPLACE_INT(8253DDE8, impulse_vehicle_engage_wander, {
    const uint32_t actor = ctx.r3.u32;
    if ((Call(ctx, base, vehicle_is_manned, actor) & 0xFF) == 0)
        return kNone;
    return int16_t(uint16_t(Call(ctx, base, behavior_wander_wants, actor))) > 0 ? uint32_t(behaviors::kWanderBehavior) : kNone;
})

// Gives the picture an element of the menu shows. A bitmap can have several, sorted into sequences.
//   In:  r3 element {+184 sequence, +186 which one, +264 bitmap}
//   Out: r3 = the picture's address, or 0
// (name unconfirmed)
H3_REPLACE_INT(824E6E08, bitmap_element_get, {
    const uint32_t record = ctx.r3.u32, tag = Load32(record + 264);
    // It has none
    if (tag == kNone && Load32(record + 200) == kNone)
        return 0;
    const uint32_t bitmap = RawTagAddress(tag);
    const int32_t sequence = Short(record + 184), index = Short(record + 186);
    if (bitmap == 0 || index < 0)
        return 0;
    // From a sequence (64 bytes each)
    if (sequence >= 0 && sequence < int32_t(Load32(bitmap + 84)))
    {
        if (index >= int32_t(Load32(Load32(bitmap + 88) + uint32_t(sequence) * 64 + 52)))
            return 0;
        return Call(ctx, base, bitmap_get_sequence_image, tag, sequence, index);
    }
    // Or straight from the list of all pictures (48 bytes each)
    return index < int32_t(Load32(bitmap + 96)) ? Load32(bitmap + 100) + uint32_t(index) * 48 : 0u;
})

// Decides whether an actor changes to the behavior that a script or order wants of it.
//   In:  r4 state {+0 the present one, +40 the wanted one}
//   Out: r3 = the wanted one; -1 to stop the present one; -2 to go on
// (name unconfirmed)
H3_REPLACE_INT(8252C2A8, behavior_choose_next, {
    const uint32_t state = ctx.r4.u32, none = Load32(kBehaviorRound);
    // The table of behaviors has 12 bytes for each
    auto definition = [](int32_t behavior) { return Load32(kBehaviorTable + uint32_t(behavior) * 12); };
    // Can it run? It has to exist, have all the flags, and be allowed. >> 5 picks the word, & 31 the bit
    if (int32_t wanted = Short(state + 40); wanted >= 0 && wanted < 197)
    {
        const uint32_t flags = Load32(kBehaviorMask);
        if (Load32(definition(wanted) + 8) != none && (Load32(definition(wanted) + 4) & flags) == flags
            && (Load32(kBehaviorsAllowed + uint32_t(wanted >> 5) * 4) >> (wanted & 31) & 1) != 0)
            return uint32_t(wanted);
    }
    // The present one doesn't run by itself
    if (Load32(definition(Short(state)) + 8) == none)
        return kNone;
    if (Load8(state + 42) == 0 || (Load8(state + 12) == 4 && Load16(state + 16) == 36))
        return uint32_t(-2);
    return kNone;
})

// Whether work on a list is finished.
//   In:  r3 {+0 all elements, +24 those in the list, +84 begun, +88 limit, +92 how far}
//   Out: r3 = 1 or 0
// (name unconfirmed)
H3_REPLACE_INT(822ABE48, visibility_region_is_done, {
    uint32_t region = ctx.r3.u32, references = Load32(region + 24), handle = kNone, pending = 0;
    if (Load8(region + 84) == 0)
        return 0;
    // The limit is reached
    if (Load32(region + 92) >= Load32(region + 88))
        return 1;
    while ((handle = cseries::DataNextHandle(references, handle)) != kNone)
    {
        // Is there one that is still to be done?
        const uint32_t element = Element(Load32(region), Load32(Element(references, handle, Load32(references + 36)) + 4), 20);
        if (Load16(element + 6) == 0 && (Load8(element + 2) & 8) != 0)
            pending = 1;
    }
    // ^ 1 turns 1 into 0 and 0 into 1
    return pending ^ 1;
})

// Whether an actor has almost come to the place it wants to shoot from.
//   In:  r3 actor {+1488 the place, +1492 the exact point, +1508 whether there is one}
//   Out: r3 = 1 or 0
// (name unconfirmed)
H3_REPLACE_INT(82562410, actor_is_near_goal, {
    ppc::FlushModeOff flushModeOff(ctx);
    const uint32_t actor = ctx.r3.u32, data = TlsElement(ctx, tls::kActors, actor, kActorSize), area = Load32(data + 1488);
    // It has none
    if (area == Load32(0x8272D274))  // "none", as a place to shoot from
        return 0;
    uint32_t goal = Call(ctx, base, firing_position_get, area);
    if (goal == 0)
        return 0;
    Call(ctx, base, actor_get_destination_radius, actor);
    // How close is close enough?
    const double radius = Single(ctx.f1.f64 + Real(0x82033BC0));  // 0.25
    if (Load8(data + 1508) != 0)
        goal = data + 1492;
    GuestFrame buffer(ctx, base, 48);
    const uint32_t from = buffer.Address(0), to = buffer.Address(16);
    Call(ctx, base, object_get_origin, Load32(data + 20), from);
    Call(ctx, base, ai_point_get_world_position, goal, to);
    // Only along the ground; and compare the squares, which saves a square root
    const double x = Single(Real(to) - Real(from)), y = Single(Real(to + 4) - Real(from + 4));
    return Single(x * x + Single(y * y)) < Single(radius * radius) ? 1u : 0u;
})

// Gives of which kind a contact in the physics is, by what the object is.
//   In:  r3 {+8 object}; r4 its body; r5 size; r6 kind
//   Out: r3 = a more exact kind
// (name unconfirmed)
H3_REPLACE_INT(82257AD0, object_impact_kind_get, {
    const uint32_t object = Load32(ctx.r3.u32 + 8), header = Header(ctx, object), data = Load32(header + 12);
    // Only kind 7 is worked out here
    if (ctx.r6.u32 != 7)
        return Call(ctx, base, object_get_physics_layer, object, ctx.r5.u32, ctx.r5.u32, ctx.r6.u32);
    switch (Load8(header + 3))
    {
    // A vehicle: 15, or 16 with flag 11 of its definition
    case 1:
        return 15 + (Load32(RawTagAddress(Load32(data)) + 780) >> 11 & 1);
    // A piece of scenery (type 6), by a flag of its own
    case 6:
        return (Load32(data + 172) >> 20 & 1) != 0 ? 24u : 1u;
    // A machine
    case 10:
        if ((Load32(Load32(ctx.r4.u32 + 72)) & 2) == 0)
            return 1;
        return ctx.r5.s32 <= 1 ? 18u : 17u;
    default:
        return 1;
    }
})

// Whether an actor is in the right state for one of three things in a fight.
//   In:  r3 actor {+2342 kind}; r4 which, 1 to 3
//   Out: r3 = 1 or 0
// (name unconfirmed)
H3_REPLACE_INT(8251C120, actor_passes_combat_test, {
    ppc::FlushModeOff flushModeOff(ctx);
    const uint32_t data = TlsElement(ctx, tls::kActors, ctx.r3.u32, kActorSize);
    const int32_t test = int16_t(uint16_t(ctx.r4.u32));
    if (test < 1 || test > 3 || Load16(data + 2342) != (test == 2 ? 0 : 1))
        return 0;
    // How well does it know where its target is?
    const int32_t level = int16_t(uint16_t(Call(ctx, base, actor_target_memory_get, data)));
    if (test == 1)
        return level >= 7 ? 1u : 0u;
    if (test == 3)
        return level >= 7 && Load8(data + 901) != 0 ? 1u : 0u;
    if (level < 5)
        return 0;
    // How long already? Ticks times the length of a tick
    const double seconds = Single(Real(TlsSlot(ctx, tls::kGameTimeGlobals) + 8) * double(float(int32_t(Load32(data + 1212)))));
    return !(seconds < Real(0x82022C0C)) ? 1u : 0u;  // 2.5
})

// Whether an actor may do something about its target now: when that is far away, or doesn't look at it.
//   In:  r3 actor; r4 definition {+140 distance}; r6 the target (a prop reference); r7 1 to be strict; f1 margin
//   Out: r3 = 1 or 0
// (name unconfirmed)
H3_REPLACE_INT(8252F9E0, actor_sees_target_facing, {
    ppc::FlushModeOff flushModeOff(ctx);
    // The actor, what it knows about the target, and the target itself
    const uint32_t data = TlsElement(ctx, tls::kActors, ctx.r3.u32, kActorSize);
    const uint32_t reference = TlsElement(ctx, tls::kPropReferences, ctx.r6.u32, 60), target = Load32(reference + 20);
    if (target == kNone)
        return 0;
    const uint32_t facing = TlsElement(ctx, tls::kTrackings, target, 256) + 116 + 40;
    // How far away it is, less the margin
    const double beyond = Single(Real(reference + 52) - ctx.f1.f64);
    const double scale = Real((ctx.r7.u32 & 0xFF) != 0 ? 0x82022510 : kOne);
    double limit = Real(ctx.r4.u32 + 140);
    // The definition doesn't say: 15 units
    if (!(limit > Real(kZero)))
        limit = Real(kFifteen);
    if (!(beyond < Single(limit * scale)))
        return 1;
    // The dot product of the two directions: it is large when both look the same way
    double dot = Single(Real(data + 948) * Real(facing + 8) + Single(Real(data + 944) * Real(facing + 4)));
    dot = Single(Real(facing) * Real(data + 940) + dot);
    return dot < Single(scale * Real(0x82022DC0)) ? 0u : 1u;  // 0.5
})

// Gives how far an actor in a vehicle can shoot: the shortest range of all the weapons in there.
//   In:  r3 actor {+904 vehicle}
//   Out: f1 = the range
// (name unconfirmed)
H3_REPLACE_FLOAT(8252FD48, actor_vehicle_range_get, {
    ppc::FlushModeOff flushModeOff(ctx);
    const uint32_t actor = ctx.r3.u32, data = TlsElement(ctx, tls::kActors, actor, kActorSize);
    // Its own weapon
    const uint32_t properties = Call(ctx, base, actor_get_current_weapon_properties, actor);
    float range = LoadFloat(properties != 0 ? properties + 24 : kZero);
    GuestFrame buffer(ctx, base, 48);
    // Set up a cursor over everybody in the vehicle, on the stack
    const uint32_t iterator = buffer.Address(0);
    Call(ctx, base, vehicle_passenger_iterator_new, iterator, Load32(data + 904));
    while ((Call(ctx, base, object_passenger_iterator_next, iterator) & 0xFF) != 0)
    {
        const uint32_t rider = Load32(iterator + 16), riderData = Data(ctx, rider);
        if (Load8(riderData + 154) != 0)
            continue;
        const uint32_t weapon = Call(ctx, base, unit_get_weapon_in_use, rider);
        if (weapon == kNone)
            continue;
        // A player has no actor: use this one's definition then
        const uint32_t other = Load32(riderData + 364);
        const uint32_t otherData = TlsElement(ctx, tls::kActors, other != kNone ? other : actor, kActorSize);
        const uint32_t found = Call(ctx, base, character_get_weapon_properties, Load32(otherData + 92), Load32(Data(ctx, weapon)));
        if (found != 0 && range > LoadFloat(found + 24))
            range = LoadFloat(found + 24);
    }
    return range;
})

// Whether a weapon with a battery is used up.
//   In:  r3 weapon
//   Out: r3 = 1 or 0
// (name unconfirmed)
H3_REPLACE_INT(823512D0, weapon_battery_is_empty, {
    ppc::FlushModeOff flushModeOff(ctx);
    const uint32_t weapon = ctx.r3.u32, data = Data(ctx, weapon), definition = RawTagAddress(Load32(data));
    Call(ctx, base, weapon_get_age, weapon);
    // 1 is empty
    if (ctx.f1.f64 < Real(kOne))
        return 0;
    // Only weapons of type 7 have more to it
    if (Load16(definition + 1030) != 7)
        return 1;
    bool busy = false;
    bool timed = false;
    // It doesn't count as empty yet while one of its barrels still gives off its last shot
    for (int32_t i = 0; i < int32_t(Load32(definition + 1116)); i++)
    {
        if (Load16(data + uint32_t(i) * 52 + 442) == 0)
            continue;
        busy = true;
        if (Real(Load32(definition + 1120) + uint32_t(i) * 308 + 228) > Real(kZero))
            timed = true;
    }
    return busy && timed ? 0u : 1u;
})

// Gives the place in the film that is being watched, or in the game.
//   In:  nothing
//   Out: r3 = that, or NONE
// (name unconfirmed)
H3_REPLACE_INT(821E1EC0, game_or_film_position_get, {
    const uint32_t game = TlsSlot(ctx, tls::kGameGlobals);
    // No game is running
    if (game == 0 || Load8(game + 63520) == 0 || Load8(game) != 0 || Load8(game + 1) == 0)
        return kNone;
    if ((Call(ctx, base, game_is_playback) & 0xFF) == 0)
        return kNone;
    const uint32_t level = Load32(kFilmShownTick);
    if ((Call(ctx, base, film_is_watched) & 0xFF) == 0 || Call(ctx, base, film_clip_get_state) == 0)
        return level;
    // The state of the film player: 1 to 6 and 15 know better
    const int32_t state = int32_t(Load32(kClipState));
    return (state > 0 && state <= 6) || state == 15 ? Load32(kClipBegin) : level;
})

// Whether an actor is near an object that hardly moves.
//   In:  r3 actor; r4 object; r5 1 if it may move
//   Out: r3 = 1 or 0
// (name unconfirmed)
H3_REPLACE_INT(8255A230, actor_is_beside_slow_object, {
    ppc::FlushModeOff flushModeOff(ctx);
    uint32_t data = TlsElement(ctx, tls::kActors, ctx.r3.u32, kActorSize), object = ctx.r4.u32, top = object;
    const bool anySpeed = (ctx.r5.u32 & 0xFF) != 0;
    while (Load32(Data(ctx, top) + 16) != kNone)
    {
        top = Load32(Data(ctx, top) + 16);
    }
    // The square of its speed; the original asks for the speed even when it doesn't matter
    GuestFrame buffer(ctx, base, 64);
    const uint32_t velocity = buffer.Address(0);
    Call(ctx, base, object_get_velocities, object, velocity, 0u);
    if (!anySpeed)
    {
        const double x = Real(velocity), y = Real(velocity + 4), z = Real(velocity + 8);
        if (!(Single(x * x + Single(y * y + Single(z * z))) < Real(0x82058714)))  // 0.01
            return 0;
    }
    // Closer than 15 units?
    const uint32_t position = Data(ctx, top) + 32;
    double x = Single(Real(data + 856) - Real(position)), y = Single(Real(data + 860) - Real(position + 4));
    double z = Single(Real(data + 864) - Real(position + 8));
    return Single(std::sqrt(Single(y * y + Single(z * z + Single(x * x))))) < Real(kFifteen) ? 1u : 0u;
})

// Whether the campaign is played by more than one player (co-op).
//   In:  nothing
//   Out: r3 = 1 or 0
// (name unconfirmed)
H3_REPLACE_INT(821B8B08, game_has_several_players, {
    uint32_t game = TlsSlot(ctx, tls::kGameGlobals) + 16, players = TlsSlot(ctx, tls::kPlayers), handle = kNone;
    // Only in the campaign (1)
    if (Load32(game) != 1)
        return 0;
    uint32_t joined = 0;
    uint32_t present = 0;
    for (uint32_t i = 0; i < 16; i++)
        // Those who should be in (296 bytes each)...
        joined += Load8(game + 58768 + i * 296) != 0 ? 1 : 0;
    while ((handle = cseries::DataNextHandle(players, handle)) != kNone)
        // ... and those who are
        present++;
    return joined > 1 || present > 1 ? 1u : 0u;
})

// Gives how see-through a pixel is in a texture packed as DXT5. Such a texture has blocks of 4 x 4 pixels: two values, and for each pixel 3
// bits that say where it lies between them.
//   In:  r3 the block's first 8 bytes; r4 and r5 which pixel, 0 to 3 each
//   Out: r3 = 0 (can't be seen) to 255 (solid)
// (name unconfirmed)
H3_REPLACE_INT(822FEAC8, dxt5_alpha_get, {
    const uint32_t block = ctx.r3.u32, column = ctx.r4.u32, row = ctx.r5.u32;
    // The original leaves the block on the stack; so do we
    Store64(ctx.r1.u32 - 16, Load64(block));
    // In the file it is as the console's graphics chip reads it: each pair of bytes the other way round
    uint64_t bits = 0;
    for (uint32_t i = 0; i < 8; i++)
        bits |= uint64_t(Load8(block + (i ^ 1))) << (i * 8);
    // 16 bits for the two values, then 3 bits for each pixel
    const uint32_t shift = ((row * 4 + column) * 3 + 16) & 127, code = shift < 64 ? uint32_t(bits >> shift) & 7 : 0;
    const int32_t first = int32_t(bits & 0xFF), second = int32_t(bits >> 8 & 0xFF), whole = second - first;
    // Code 0 and 1 are the two values themselves
    if (code < 2)
        return uint32_t(code == 0 ? first : second);
    // The larger one is the first: the other codes are six steps between them
    const int32_t part = (int32_t(code) - 1) * whole;
    if (whole < 0)
        return uint32_t((part + 3) / 7 + first);
    // Otherwise four steps, and codes for 0 and 255
    if (code >= 6)
        return code == 6 ? 0u : 255u;
    return uint32_t((part + 2) / 5 + first);
})

// Whether a weapon can lock on to a part of an object (a rocket launcher only to vehicles, for example).
//   In:  r3 weapon; r4 hit {+0 object, +4 which part}
//   Out: r3 = 1 or 0
// (name unconfirmed)
H3_REPLACE_INT(82351588, weapon_may_hit_region, {
    const uint32_t hit = ctx.r4.u32;
    const int32_t limit = Short(RawTagAddress(Load32(Data(ctx, ctx.r3.u32))) + 1032);
    // It has no such limit
    if (limit == 0 || Load32(hit) == kNone)
        return 1;
    const uint32_t data = Call(ctx, base, object_try_and_get_and_verify_type, Load32(hit), kNone);
    const int32_t region = Short(hit + 4);
    if (data == 0 || region < 0)
        return 1;
    // From the object to its model, and there to the part's entry (32 bytes each)
    const uint32_t tag = Load32(RawTagAddress(Load32(data)) + 64);
    if (tag == kNone)
        return 1;
    const uint32_t model = RawTagAddress(tag);
    if (region >= int32_t(Load32(model + 148)) || (limit != 1 && limit != 2))
        return 1;
    const uint32_t flags = Load32(Load32(model + 152) + uint32_t(region) * 32 + 24);
    // The part's flags say what may lock on to it
    return limit == 1 ? flags & 1 : (flags & 0x12) != 0 ? 1u : 0u;
})

// For scripts: how far an object is from the nearest one of a list.
//   In:  r3 list, or NONE; r4 object, or NONE
//   Out: f1 = the distance, or -1
// (name unconfirmed)
H3_REPLACE_FLOAT(822BA710, object_list_distance_to_object, {
    ppc::FlushModeOff flushModeOff(ctx);
    const uint32_t list = ctx.r3.u32, object = ctx.r4.u32;
    // Without a list or an object there is no distance: -1
    if (list == kNone || object == kNone)
        return LoadFloat(kNothing);
    // Room for a point on the game's stack: sub_8209A080 puts the object's place there
    GuestFrame buffer(ctx, base, 16);
    const uint32_t point = buffer.Address(0);
    Call(ctx, base, object_get_origin, object, point);
    // Compare it with each object of the list
    return NearestInGroup(ctx, base, list, Real(point), Real(point + 4), Real(point + 8));
})

// For scripts: how far one of the level's "cutscene flags" (named points) is from the nearest object of a list.
//   In:  r3 list, or NONE; r4 which flag
//   Out: f1 = the distance, or -1
// (name unconfirmed)
H3_REPLACE_FLOAT(822BA858, object_list_distance_to_flag, {
    ppc::FlushModeOff flushModeOff(ctx);
    const uint32_t list = ctx.r3.u32, scenario = Load32(kScenario);
    const int32_t index = int16_t(uint16_t(ctx.r4.u32));
    if (list == kNone || index < 0 || index >= int32_t(Load32(scenario + 1072)))
        return LoadFloat(kNothing);
    // The flags are in the scenario (28 bytes each)
    const uint32_t flag = Load32(scenario + 1076) + uint32_t(index) * 28 + 8;
    return NearestInGroup(ctx, base, list, Real(flag), Real(flag + 4), Real(flag + 8));
})

// Whether three directions can be the axes of an object: each one long, and all at right angles.
//   In:  r3, r4 and r5 the directions
//   Out: r3 = 1 or 0
// (name unconfirmed)
H3_REPLACE_INT(821ED030, axes_are_valid, {
    ppc::FlushModeOff flushModeOff(ctx);
    const uint32_t a = ctx.r3.u32, b = ctx.r4.u32, c = ctx.r5.u32;
    for (uint32_t axis : {a, b, c})
        if ((Call(ctx, base, vector3d_is_unit, axis) & 0xFF) == 0)
            return 0;
    // At a right angle the dot product is 0. Allow for a little rounding
    auto apart = [](uint32_t u, uint32_t v) {
        double dot = Single(Real(u + 4) * Real(v + 4));
        dot = Single(Real(u) * Real(v) + dot);
        dot = Single(Real(u + 8) * Real(v + 8) + dot);
        return std::isfinite(dot) && std::fabs(dot) < Real(0x8203AA78);  // 0.001
    };
    return apart(b, a) && apart(c, b) && apart(c, a) ? 1u : 0u;
})

// Gives how well an actor does in a vehicle's seat: it chooses the best one by this number.
//   In:  r3 vehicle; r4 seat; r5, r6 and r7 what the actor is like
//   Out: f1 = the number, 0 for "never"
// (name unconfirmed)
H3_REPLACE_FLOAT(8251A6D8, vehicle_seat_score_for_actor, {
    const uint32_t weapon = ctx.r3.u32, data = Data(ctx, weapon), definition = RawTagAddress(Load32(data));
    const uint32_t barrel = uint32_t(int32_t(int16_t(uint16_t(ctx.r4.u32))) * 228);
    const bool second = (ctx.r5.u32 & 0xFF) != 0;
    const bool third = (ctx.r6.u32 & 0xFF) != 0;
    const bool fourth = (ctx.r7.u32 & 0xFF) != 0;
    // What kind of vehicle is it, and what is the seat for? (4 driver, 8 gunner)
    const uint32_t state = Call(ctx, base, vehicle_get_physics_type, weapon), flags = Load32(Load32(definition + 676) + barrel);
    if (state == 5 && (flags & 8) != 0)
        return LoadFloat(0x82024440);  // 9.0
    if ((flags & 4) != 0)
    {
        // The flags of the seat decide about the number, together with what the actor is like
        if (Load8(data + 154) == 1 && (Load32(definition + 780) >> 5 & 1) == 0)
            return LoadFloat(kZero);
        return LoadFloat((flags & 8) != 0 || third ? 0x82024264 : 0x820242D4);
    }
    if ((flags & 8) != 0)
    {
        if (second)
            return LoadFloat(fourth ? 0x8202A1A4 : 0x82022850);
        return LoadFloat(third ? 0x820242D4 : kZero);
    }
    // Neither for the driver nor for a gunner: only when the actor may take such a seat, too
    if ((flags & 0x800) != 0 || !second)
        return LoadFloat(kZero);
    return LoadFloat(fourth ? kFifteen : kOne);
})
