// Questions about actors, weapons, the menus and the game, distances for scripts, and the alpha (how see-through a pixel
// is) of a packed texture. Nothing in the game changes here.
// H3Native/README.md explains how to read these functions; names are guesses.

#include "cseries/data_array.h"
#include "cseries/ppc_float.h"
#include "game/game_state_layout.h"
#include "guest_call.h"
#include "objects/object_reads.h"
#include "replace.h"
#include "types/behavior_names.h"

#include <cmath>
#include <cstdint>
#include <cstdlib>
#include <cstring>
#include <optional>

PPC_EXTERN_FUNC(sub_820807A0);  // game_is_playback
PPC_EXTERN_FUNC(sub_8209A080);  // object_get_origin
PPC_EXTERN_FUNC(sub_8209CB80);  // object_get_velocities
PPC_EXTERN_FUNC(sub_820A1CB8);  // vehicle_passenger_iterator_new: a unit's riders: the iterator
PPC_EXTERN_FUNC(sub_820A1D78);  // object_passenger_iterator_next: and its next
PPC_EXTERN_FUNC(sub_820A4288);  // game_is_single_player_mode
PPC_EXTERN_FUNC(sub_820A9548);  // vehicle_get_physics_type
PPC_EXTERN_FUNC(sub_820AC748);  // object_try_and_get_and_verify_type
PPC_EXTERN_FUNC(sub_820AFB40);  // actor_get_current_weapon_properties
PPC_EXTERN_FUNC(sub_820B7EB8);  // actor_get_destination_radius
PPC_EXTERN_FUNC(sub_820C0430);  // character_get_weapon_properties
PPC_EXTERN_FUNC(sub_820C5078);  // firing_position_get
PPC_EXTERN_FUNC(sub_820C51D0);
PPC_EXTERN_FUNC(sub_8211BB78);  // actor_target_memory_get
PPC_EXTERN_FUNC(sub_82120570);  // object_list_get_next: the next object of a list
PPC_EXTERN_FUNC(sub_8212B898);  // vector3d_is_unit
PPC_EXTERN_FUNC(sub_821E1E68);  // saved_film_handle_get
PPC_EXTERN_FUNC(sub_8225A988);
PPC_EXTERN_FUNC(sub_822A6000);  // bitmap_get_sequence_image
PPC_EXTERN_FUNC(sub_82347268);  // unit_get_weapon_in_use
PPC_EXTERN_FUNC(sub_82351268);  // weapon_get_age
PPC_EXTERN_FUNC(sub_8253DC98);  // vehicle_is_manned
PPC_EXTERN_FUNC(sub_825409A8);  // behavior_wander_wants

namespace
{
    namespace behaviors = h3::native::behaviors;  // the numbers of what AI characters do
    namespace objects = h3::native::objects;
    namespace ppc = h3::native::cseries::ppc;
    namespace tls = h3::native::game::tls;
    using h3::native::Call;
    using h3::native::GuestFrame;
    using objects::Load16;
    using objects::Load32;
    using objects::Load8;
    using objects::Single;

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

    constexpr uint32_t kScenario = 0x827CFF08;  // the level's definition (the "scenario")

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
    constexpr uint32_t kFifteen = 0x82022BBC;  // 15.0
    constexpr uint32_t kFarthest = 0x82021694;  // the largest number there is
    constexpr uint32_t kNothing = 0x82032938;  // -1.0
    constexpr uint32_t kGroups = 460;           // object lists, 12 bytes each
    constexpr uint32_t kGroupEntries = 620;     // {.., +4 object, +8 next}

    // The distance from a point to the nearest object of a list, kNothing's value without any.
    float NearestInGroup(PPCContext& ctx, uint8_t* base, uint32_t group, double x, double y, double z);
}

namespace
{
    float NearestInGroup(PPCContext& ctx, uint8_t* base, uint32_t group, double x, double y, double z)
    {
        GuestFrame buffer(ctx, base, 48);
        uint32_t point = buffer.Address(16), next = buffer.Address(0);
        double farthest = Real(kFarthest), nearest = farthest;
        h3::GuestRef<uint32_t>(next) = Load32(TlsElement(ctx, kGroups, group, 12) + 8);
        // Set up a cursor over the list
        uint32_t object = Call(ctx, base, sub_82120570, group, next), entry = Load32(next);
        uint32_t entries = objects::TlsSlot(ctx, kGroupEntries);
        for (uint32_t steps = 0; object != kNone && steps < 0x4000; steps++)
        {
            Call(ctx, base, sub_8209A080, object, point);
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
        return nearest == farthest ? objects::LoadFloat(kNothing) : float(nearest);
    }
}

// Has an actor drive about in its vehicle while it fights, as long as there are places for that.
//   In:  r3 actor
//   Out: r3 = 135 (wander), or NONE
// (name from the game's own list of behaviors: "vehicle_engage_wander_impulse")
H3_REPLACE_INT(8253DDE8, impulse_vehicle_engage_wander, {
    uint32_t actor = ctx.r3.u32;
    if ((Call(ctx, base, sub_8253DC98, actor) & 0xFF) == 0)
        return kNone;
    return int16_t(uint16_t(Call(ctx, base, sub_825409A8, actor, 0u, 0u))) > 0 ? uint32_t(behaviors::kWanderBehavior) : kNone;
})

// Gives the picture an element of the menu shows. A bitmap can have several, sorted into sequences.
//   In:  r3 element {+184 sequence, +186 which one, +264 bitmap}
//   Out: r3 = the picture's address, or 0
// (name unconfirmed)
H3_REPLACE_INT(824E6E08, bitmap_element_get, {
    uint32_t record = ctx.r3.u32, tag = Load32(record + 264);
    // It has none
    if (tag == kNone && Load32(record + 200) == kNone)
        return 0;
    uint32_t bitmap = objects::RawTagAddress(tag);
    int32_t sequence = Short(record + 184), index = Short(record + 186);
    if (bitmap == 0 || index < 0)
        return 0;
    // From a sequence (64 bytes each)
    if (sequence >= 0 && sequence < int32_t(Load32(bitmap + 84)))
    {
        if (index >= int32_t(Load32(Load32(bitmap + 88) + uint32_t(sequence) * 64 + 52)))
            return 0;
        return Call(ctx, base, sub_822A6000, tag, sequence, index);
    }
    // Or straight from the list of all pictures (48 bytes each)
    return index < int32_t(Load32(bitmap + 96)) ? Load32(bitmap + 100) + uint32_t(index) * 48 : 0u;
})

// Decides whether an actor changes to the behavior that a script or order wants of it.
//   In:  r4 state {+0 the present one, +40 the wanted one}
//   Out: r3 = the wanted one; -1 to stop the present one; -2 to go on
// (name unconfirmed)
H3_REPLACE_INT(8252C2A8, behavior_choose_next, {
    uint32_t state = ctx.r4.u32, none = Load32(0x8272DFB4);
    // The table of behaviors has 12 bytes for each
    auto definition = [](int32_t behavior) { return Load32(0x8272D358 + uint32_t(behavior) * 12); };
    // Can it run? It has to exist, have all the flags, and be allowed. >> 5 picks the word, & 31 the bit
    if (int32_t wanted = Short(state + 40); wanted >= 0 && wanted < 197)
    {
        uint32_t flags = Load32(0x82897E68);
        if (Load32(definition(wanted) + 8) != none && (Load32(definition(wanted) + 4) & flags) == flags
            && (Load32(0x8315FBB4 + uint32_t(wanted >> 5) * 4) >> (wanted & 31) & 1) != 0)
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
    while ((handle = h3::native::cseries::DataNextHandle(references, handle)) != kNone)
    {
        // Is there one that is still to be done?
        uint32_t element = Element(Load32(region), Load32(Element(references, handle, Load32(references + 36)) + 4), 20);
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
    uint32_t actor = ctx.r3.u32, data = TlsElement(ctx, tls::kActors, actor, kActorSize), area = Load32(data + 1488);
    // It has none
    if (area == Load32(0x8272D274))  // "none", as a place to shoot from
        return 0;
    uint32_t goal = Call(ctx, base, sub_820C5078, area);
    if (goal == 0)
        return 0;
    Call(ctx, base, sub_820B7EB8, actor);
    // How close is close enough?
    double radius = Single(ctx.f1.f64 + Real(0x82033BC0));  // 0.25
    if (Load8(data + 1508) != 0)
        goal = data + 1492;
    GuestFrame buffer(ctx, base, 48);
    uint32_t from = buffer.Address(0), to = buffer.Address(16);
    Call(ctx, base, sub_8209A080, Load32(data + 20), from);
    Call(ctx, base, sub_820C51D0, goal, to);
    // Only along the ground; and compare the squares, which saves a square root
    double x = Single(Real(to) - Real(from)), y = Single(Real(to + 4) - Real(from + 4));
    return Single(x * x + Single(y * y)) < Single(radius * radius) ? 1u : 0u;
})

// Gives of which kind a contact in the physics is, by what the object is.
//   In:  r3 {+8 object}; r4 its body; r5 size; r6 kind
//   Out: r3 = a more exact kind
// (name unconfirmed)
H3_REPLACE_INT(82257AD0, object_impact_kind_get, {
    uint32_t object = Load32(ctx.r3.u32 + 8), header = Header(ctx, object), data = Load32(header + 12);
    // Only kind 7 is worked out here
    if (ctx.r6.u32 != 7)
        return Call(ctx, base, sub_8225A988, object, ctx.r5.u32, ctx.r5.u32, ctx.r6.u32);
    switch (Load8(header + 3))
    {
    // A vehicle: 15, or 16 with flag 11 of its definition
    case 1:
        return 15 + (Load32(objects::RawTagAddress(Load32(data)) + 780) >> 11 & 1);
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
    uint32_t data = TlsElement(ctx, tls::kActors, ctx.r3.u32, kActorSize);
    int32_t test = int16_t(uint16_t(ctx.r4.u32));
    if (test < 1 || test > 3 || Load16(data + 2342) != (test == 2 ? 0 : 1))
        return 0;
    // How well does it know where its target is?
    int32_t level = int16_t(uint16_t(Call(ctx, base, sub_8211BB78, data)));
    if (test == 1)
        return level >= 7 ? 1u : 0u;
    if (test == 3)
        return level >= 7 && Load8(data + 901) != 0 ? 1u : 0u;
    if (level < 5)
        return 0;
    // How long already? Ticks times the length of a tick
    double seconds = Single(Real(objects::TlsSlot(ctx, 188) + 8) * double(float(int32_t(Load32(data + 1212)))));
    return !(seconds < Real(0x82022C0C)) ? 1u : 0u;  // 2.5
})

// Whether an actor may do something about its target now: when that is far away, or doesn't look at it.
//   In:  r3 actor; r4 definition {+140 distance}; r6 the target (a prop reference); r7 1 to be strict; f1 margin
//   Out: r3 = 1 or 0
// (name unconfirmed)
H3_REPLACE_INT(8252F9E0, actor_sees_target_facing, {
    ppc::FlushModeOff flushModeOff(ctx);
    // The actor, what it knows about the target, and the target itself
    uint32_t data = TlsElement(ctx, tls::kActors, ctx.r3.u32, kActorSize);
    uint32_t reference = TlsElement(ctx, 104, ctx.r6.u32, 60), target = Load32(reference + 20);
    if (target == kNone)
        return 0;
    uint32_t facing = TlsElement(ctx, 360, target, 256) + 116 + 40;
    // How far away it is, less the margin
    double beyond = Single(Real(reference + 52) - ctx.f1.f64);
    double scale = Real((ctx.r7.u32 & 0xFF) != 0 ? 0x82022510 : kOne);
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
    uint32_t actor = ctx.r3.u32, data = TlsElement(ctx, tls::kActors, actor, kActorSize);
    // Its own weapon
    uint32_t properties = Call(ctx, base, sub_820AFB40, actor);
    float range = objects::LoadFloat(properties != 0 ? properties + 24 : kZero);
    GuestFrame buffer(ctx, base, 48);
    // Set up a cursor over everybody in the vehicle, on the stack
    uint32_t iterator = buffer.Address(0);
    Call(ctx, base, sub_820A1CB8, iterator, Load32(data + 904));
    for (uint32_t steps = 0; (Call(ctx, base, sub_820A1D78, iterator) & 0xFF) != 0; steps++)
    {
        // Too many: let the original function handle it
        if (steps > 256)
            return std::nullopt;
        uint32_t rider = Load32(iterator + 16), riderData = Data(ctx, rider);
        if (Load8(riderData + 154) != 0)
            continue;
        uint32_t weapon = Call(ctx, base, sub_82347268, rider);
        if (weapon == kNone)
            continue;
        // A player has no actor: use this one's definition then
        uint32_t other = Load32(riderData + 364);
        uint32_t otherData = TlsElement(ctx, tls::kActors, other != kNone ? other : actor, kActorSize);
        uint32_t found = Call(ctx, base, sub_820C0430, Load32(otherData + 92), Load32(Data(ctx, weapon)));
        if (found != 0 && range > objects::LoadFloat(found + 24))
            range = objects::LoadFloat(found + 24);
    }
    return range;
})

// Whether a weapon with a battery is used up.
//   In:  r3 weapon
//   Out: r3 = 1 or 0
// (name unconfirmed)
H3_REPLACE_INT(823512D0, weapon_battery_is_empty, {
    ppc::FlushModeOff flushModeOff(ctx);
    uint32_t weapon = ctx.r3.u32, data = Data(ctx, weapon), definition = objects::RawTagAddress(Load32(data));
    Call(ctx, base, sub_82351268, weapon, definition, 0u);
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
    uint32_t game = objects::TlsSlot(ctx, 128);
    // No game is running
    if (game == 0 || Load8(game + 63520) == 0 || Load8(game) != 0 || Load8(game + 1) == 0)
        return kNone;
    if ((Call(ctx, base, sub_820807A0) & 0xFF) == 0)
        return kNone;
    uint32_t level = Load32(0x8295E5C8);
    if ((Call(ctx, base, sub_820A4288) & 0xFF) == 0 || Call(ctx, base, sub_821E1E68) == 0)
        return level;
    // The state of the film player: 1 to 6 and 15 know better
    int32_t state = int32_t(Load32(0x82793954));
    return (state > 0 && state <= 6) || state == 15 ? Load32(0x82793810) : level;
})

// Whether an actor is near an object that hardly moves.
//   In:  r3 actor; r4 object; r5 1 if it may move
//   Out: r3 = 1 or 0
// (name unconfirmed)
H3_REPLACE_INT(8255A230, actor_is_beside_slow_object, {
    ppc::FlushModeOff flushModeOff(ctx);
    uint32_t data = TlsElement(ctx, tls::kActors, ctx.r3.u32, kActorSize), object = ctx.r4.u32, top = object;
    bool anySpeed = (ctx.r5.u32 & 0xFF) != 0;
    for (uint32_t steps = 0; Load32(Data(ctx, top) + 16) != kNone; steps++)
    {
        // Too many parents: they must be going round in a circle
        if (steps > 64)
            return std::nullopt;
        top = Load32(Data(ctx, top) + 16);
    }
    if (!anySpeed)
    {
        GuestFrame buffer(ctx, base, 32);
        uint32_t velocity = buffer.Address(0);
        Call(ctx, base, sub_8209CB80, object, velocity, 0u);
        // The square of its speed
        double x = Real(velocity), y = Real(velocity + 4), z = Real(velocity + 8);
        if (!(Single(x * x + Single(y * y + Single(z * z))) < Real(0x82058714)))  // 0.01
            return 0;
    }
    // Closer than 15 units?
    uint32_t position = Data(ctx, top) + 32;
    double x = Single(Real(data + 856) - Real(position)), y = Single(Real(data + 860) - Real(position + 4));
    double z = Single(Real(data + 864) - Real(position + 8));
    return Single(std::sqrt(Single(y * y + Single(z * z + Single(x * x))))) < Real(kFifteen) ? 1u : 0u;
})

// Whether the campaign is played by more than one player (co-op).
//   In:  nothing
//   Out: r3 = 1 or 0
// (name unconfirmed)
H3_REPLACE_INT(821B8B08, game_has_several_players, {
    uint32_t game = objects::TlsSlot(ctx, 128) + 16, players = objects::TlsSlot(ctx, 96), handle = kNone;
    // Only in the campaign (1)
    if (Load32(game) != 1)
        return 0;
    uint32_t joined = 0;
    uint32_t present = 0;
    for (uint32_t i = 0; i < 16; i++)
        // Those who should be in (296 bytes each)...
        joined += Load8(game + 58768 + i * 296) != 0 ? 1 : 0;
    while ((handle = h3::native::cseries::DataNextHandle(players, handle)) != kNone)
        // ... and those who are
        present++;
    return joined > 1 || present > 1 ? 1u : 0u;
})

// Gives how see-through a pixel is in a texture packed as DXT5. Such a texture has blocks of 4 x 4 pixels: two
// values, and for each pixel 3 bits that say where it lies between them.
//   In:  r3 the block's first 8 bytes; r4 and r5 which pixel, 0 to 3 each
//   Out: r3 = 0 (can't be seen) to 255 (solid)
// (name unconfirmed)
H3_REPLACE_STORES(822FEAC8, dxt5_alpha_get, {
    uint32_t block = ctx.r3.u32, bytes[8];
    for (uint32_t i = 0; i < 8; i++)
        bytes[i] = Load8(block + i);
    // The original leaves the block on the stack too
    stores.Store64(ctx.r1.u32 - 16, uint64_t(Load32(block)) << 32 | Load32(block + 4));
    // Little-endian halfwords, as the GPU reads them.
    uint64_t bits = 0;
    for (uint32_t i = 0; i < 8; i++)
        // The GPU reads each pair of bytes the other way round
        bits |= uint64_t(bytes[i ^ 1]) << (i * 8);
    // 16 bits for the two values, then 3 bits for each pixel
    uint32_t shift = (ctx.r5.u32 * 4 + ctx.r4.u32) * 3 + 16;
    // Outside the block: let the original function handle it
    if (shift > 61)
        return std::nullopt;
    int32_t first = int32_t(bits & 0xFF), second = int32_t(bits >> 8 & 0xFF), step = second - first;
    uint32_t code = uint32_t(bits >> shift) & 7;
    // Code 0 and 1 are the two values themselves
    if (code == 0)
        return uint32_t(first);
    if (code == 1)
        return uint32_t(second);
    int32_t part = (int32_t(code) - 1) * step;
    // The first one is larger: there are six steps between them
    if (step < 0)
        return uint32_t((part + 3) / 7 + first);
    // Otherwise four steps, and codes for 0 and 255
    if (code == 6)
        return 0;
    return code == 7 ? 255u : uint32_t((part + 2) / 5 + first);
})

// Whether a weapon can lock on to a part of an object (a rocket launcher only to vehicles, for example).
//   In:  r3 weapon; r4 hit {+0 object, +4 which part}
//   Out: r3 = 1 or 0
// (name unconfirmed)
H3_REPLACE_INT(82351588, weapon_may_hit_region, {
    uint32_t hit = ctx.r4.u32;
    int32_t limit = Short(objects::RawTagAddress(Load32(Data(ctx, ctx.r3.u32))) + 1032);
    // It has no such limit
    if (limit == 0 || Load32(hit) == kNone)
        return 1;
    uint32_t data = Call(ctx, base, sub_820AC748, Load32(hit), kNone);
    int32_t region = Short(hit + 4);
    if (data == 0 || region < 0)
        return 1;
    // From the object to its model, and there to the part's entry (32 bytes each)
    uint32_t tag = Load32(objects::RawTagAddress(Load32(data)) + 64);
    if (tag == kNone)
        return 1;
    uint32_t model = objects::RawTagAddress(tag);
    if (region >= int32_t(Load32(model + 148)) || (limit != 1 && limit != 2))
        return 1;
    uint32_t flags = Load32(Load32(model + 152) + uint32_t(region) * 32 + 24);
    // The part's flags say what may lock on to it
    return limit == 1 ? flags & 1 : (flags & 0x12) != 0 ? 1u : 0u;
})

// For scripts: how far an object is from the nearest one of a list.
//   In:  r3 list, or NONE; r4 object, or NONE
//   Out: f1 = the distance, or -1
// (name unconfirmed)
H3_REPLACE_FLOAT(822BA710, object_list_distance_to_object, {
    ppc::FlushModeOff flushModeOff(ctx);
    uint32_t list = ctx.r3.u32, object = ctx.r4.u32;
    // Without a list or an object there is no distance: -1
    if (list == kNone || object == kNone)
        return objects::LoadFloat(kNothing);
    // Room for a point on the game's stack: sub_8209A080 puts the object's place there
    GuestFrame buffer(ctx, base, 16);
    uint32_t point = buffer.Address(0);
    Call(ctx, base, sub_8209A080, object, point);
    // Compare it with each object of the list
    return NearestInGroup(ctx, base, list, Real(point), Real(point + 4), Real(point + 8));
})

// For scripts: how far one of the level's "cutscene flags" (named points) is from the nearest object of a list.
//   In:  r3 list, or NONE; r4 which flag
//   Out: f1 = the distance, or -1
// (name unconfirmed)
H3_REPLACE_FLOAT(822BA858, object_list_distance_to_flag, {
    ppc::FlushModeOff flushModeOff(ctx);
    uint32_t list = ctx.r3.u32, scenario = Load32(kScenario);
    int32_t index = int16_t(uint16_t(ctx.r4.u32));
    if (list == kNone || index < 0 || index >= int32_t(Load32(scenario + 1072)))
        return objects::LoadFloat(kNothing);
    // The flags are in the scenario (28 bytes each)
    uint32_t flag = Load32(scenario + 1076) + uint32_t(index) * 28 + 8;
    return NearestInGroup(ctx, base, list, Real(flag), Real(flag + 4), Real(flag + 8));
})

// Whether three directions can be the axes of an object: each one long, and all at right angles.
//   In:  r3, r4 and r5 the directions
//   Out: r3 = 1 or 0
// (name unconfirmed)
H3_REPLACE_INT(821ED030, axes_are_valid, {
    ppc::FlushModeOff flushModeOff(ctx);
    uint32_t a = ctx.r3.u32, b = ctx.r4.u32, c = ctx.r5.u32;
    for (uint32_t axis : {a, b, c})
        if ((Call(ctx, base, sub_8212B898, axis) & 0xFF) == 0)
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
    uint32_t weapon = ctx.r3.u32, data = Data(ctx, weapon), definition = objects::RawTagAddress(Load32(data));
    uint32_t barrel = uint32_t(int32_t(int16_t(uint16_t(ctx.r4.u32))) * 228);
    bool second = (ctx.r5.u32 & 0xFF) != 0;
    bool third = (ctx.r6.u32 & 0xFF) != 0;
    bool fourth = (ctx.r7.u32 & 0xFF) != 0;
    // What kind of vehicle is it, and what is the seat for? (4 driver, 8 gunner)
    uint32_t state = Call(ctx, base, sub_820A9548, weapon, data), flags = Load32(Load32(definition + 676) + barrel);
    if (state == 5 && (flags & 8) != 0)
        return objects::LoadFloat(0x82024440);  // 9.0
    if ((flags & 4) != 0)
    {
        // The flags of the seat decide about the number, together with what the actor is like
        if (Load8(data + 154) == 1 && (Load32(definition + 780) >> 5 & 1) == 0)
            return objects::LoadFloat(kZero);
        return objects::LoadFloat((flags & 8) != 0 || third ? 0x82024264 : 0x820242D4);
    }
    if ((flags & 8) != 0)
    {
        if (second)
            return objects::LoadFloat(fourth ? 0x8202A1A4 : 0x82022850);
        return objects::LoadFloat(third ? 0x820242D4 : kZero);
    }
    // Neither for the driver nor for a gunner: only when the actor may take such a seat, too
    if ((flags & 0x800) != 0 || !second)
        return objects::LoadFloat(kZero);
    return objects::LoadFloat(fourth ? kFifteen : kOne);
})
