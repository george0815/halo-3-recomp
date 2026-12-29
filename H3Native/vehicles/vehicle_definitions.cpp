// Vehicles: what kind each is, and the tricks of flying ones (a roll or a loop in the Banshee).
//
// The kind of a vehicle decides how it drives or flies: 0 human tank, 1 human jeep, 2 human plane, 3 alien scout, 4 alien
// fighter, 5 turret, 6 mantis, 7 VTOL (takes off straight up), 8 chopper, 9 guardian.
//
// These functions read the definitions (“tags”) from the copy that this project has unpacked into C++ structures, not from
// the game's own memory. When our copy can't answer, they let the original function handle it.
// H3Native/README.md explains how to read these functions; names are guesses.

#ifdef H3_HAVE_TAG_LAYOUTS

#include "game/game_state_layout.h"
#include "game_function.h"
#include "guest_call.h"
#include "objects/object_reads.h"
#include "replace.h"
#include "tags/tag_cache.h"

#include <cstring>

H3_GAME_FUNCTION(820A9548, vehicle_get_physics_type);
H3_GAME_FUNCTION(82373E80, vehicle_trick_in_progress);

namespace
{
    namespace host = h3::native::tags::host;
    namespace tls = h3::native::game::tls;  // the list of each thread: where the parts of the game's state are
    constexpr uint32_t kVehicleGroup = 0x76656869;  // 'vehi'
    // What the original returns when none of the physics type blocks has an element (one past "no type": it starts
    // its result at 11).
    constexpr uint32_t kNoPhysicsType = 11;
}

// Gives what kind of vehicle it is.
//   In:  r3 vehicle
//   Out: r3 = 0 to 9 (see the list at the top of this file), or 11 when it is none
// (name unconfirmed)
H3_REPLACE_INT(820A9548, vehicle_get_physics_type, {
    uint32_t definition = h3::native::objects::ObjectDefinition(ctx, ctx.r3.u32);
    // Our own copy of its tag. Without it the original decides
    const host::vehicle* vehicle = h3::native::tags::TagPartBySlot<host::vehicle>(definition & 0xFFFF, kVehicleGroup);
    if (!vehicle)
        return std::nullopt;
    const host::vehicle_physics_types_struct& types = vehicle->physics_types;
    // A definition has one list for each kind, and only the list of its own kind isn't empty
    const int32_t counts[] = {
        types.type_human_tank.storedCount,
        types.type_human_jeep.storedCount,
        types.type_human_plane.storedCount,
        types.type_alien_scout.storedCount,
        types.type_alien_fighter.storedCount,
        types.type_turret.storedCount,
        types.type_mantis.storedCount,
        types.type_vtol.storedCount,
        types.type_chopper.storedCount,
        types.type_guardian.storedCount,
    };
    // So the first list that isn't empty tells the kind
    for (uint32_t type = 0; type < std::size(counts); type++)
        if (counts[type] != 0)
            return type;
    return kNoPhysicsType;
})

// Whether an object is a huge vehicle (an Elephant, for example): others can stand and drive on it.
//   In:  r3 object, or NONE
//   Out: r3 = 1 or 0
// (name unconfirmed)
H3_REPLACE_INT(820DA370, vehicle_is_huge_physics_group, {
    uint32_t object = ctx.r3.u32;
    if (object == h3::native::objects::kNone)
        return 0u;
    uint32_t header = h3::native::objects::DataArrayElement(ctx, h3::native::objects::kTlsObjects, object,
                                                            h3::native::objects::kObjectHeaderBytes);
    // Type 1 is a vehicle. The type is in the object's header, so there is no need to look at the object itself
    uint32_t type = uint8_t(h3::GuestRef<uint8_t>(header + 3)) & 63;  // slw: shifts of 32-63 give 0
    if (type != 1)
        return 0u;
    uint32_t definition = h3::native::objects::Load32(h3::native::objects::Load32(header + h3::native::objects::kObjectHeaderData));
    const host::vehicle* vehicle = h3::native::tags::TagPartBySlot<host::vehicle>(definition & 0xFFFF, kVehicleGroup);
    if (!vehicle)
        return std::nullopt;
    return (vehicle->flags >> 11) & 1;  // Huge Vehicle Physics Group (Assembly's vehi plugin)
})

// Gives how long a vehicle's trick takes.
//   In:  r3 trick {+24 which: 1 and 2 roll, 3 loop}; r4 vehicle
//   Out: f1 = seconds; 0 when it does none
// (name unconfirmed)
H3_REPLACE_FLOAT(82373CD8, vehicle_get_trick_duration, {
    constexpr uint32_t kRealZero = 0x8202251C;  // 0.0
    int32_t trick = int8_t(uint8_t(h3::GuestRef<uint8_t>(ctx.r3.u32 + 24)));
    uint32_t definition = h3::native::objects::ObjectDefinition(ctx, ctx.r4.u32);
    const host::vehicle* vehicle = h3::native::tags::TagPartBySlot<host::vehicle>(definition & 0xFFFF, kVehicleGroup);
    if (!vehicle)
        return std::nullopt;
    // No trick
    if (trick <= 0 || trick > 3)
    {
        uint32_t bits = h3::native::objects::Load32(kRealZero);
        float value;
        std::memcpy(&value, &bits, sizeof(value));
        return value;
    }
    // Element 0, read without checking the count.
    // Only the alien fighter has any. The original doesn't check that; without the list we can't answer
    const auto& fighter = vehicle->physics_types.type_alien_fighter;
    if (fighter.count <= 0)
        return std::nullopt;
    return trick == 3 ? fighter[0].loop_trick_duration : fighter[0].roll_trick_duration;
})

// Whether a player at this console flies something: then "up" and "down" on the stick can mean something else.
//   In:  r3 which player
//   Out: r3 = 1 or 0
// (name unconfirmed)
H3_REPLACE_INT(82216868, player_control_is_driving_flying_vehicle, {
    namespace objects = h3::native::objects;
    constexpr uint32_t kTlsPlayerControlGlobals = 120;
    constexpr uint32_t kPlayerControlBytes = 236;
    constexpr uint32_t kPlayerControlUnit = 16;
    constexpr uint32_t kObjectParent = 16;
    constexpr uint32_t kObjectType = 154;      // s8
    constexpr uint32_t kUnitParentSeat = 582;  // s16
    constexpr uint32_t kUnitGroup = 0x756E6974;  // 'unit'
    constexpr uint32_t kFlyingTypes = (1u << 2) | (1u << 4) | (1u << 7);  // human plane, alien fighter, vtol
    constexpr uint32_t kSeatDriver = 1u << 2;
    // What does this player control?
    uint32_t globals = objects::Load32(objects::Load32(ctx.r13.u32) + kTlsPlayerControlGlobals);
    uint32_t unit = objects::Load32(globals + ctx.r3.u32 * kPlayerControlBytes + kPlayerControlUnit);
    if (unit == objects::kNone)
        return 0u;
    uint32_t unitData = objects::ObjectData(ctx, unit);
    // Is it attached to anything, and in a seat?
    uint32_t vehicle = objects::Load32(unitData + kObjectParent);
    if (vehicle == objects::kNone)
        return 0u;
    int32_t seat = int16_t(objects::Load16(unitData + kUnitParentSeat));
    if (seat == -1)
        return 0u;
    uint32_t vehicleData = objects::ObjectData(ctx, vehicle);
    // Is that a vehicle (type 1, so bit 1, which is 2)?
    if (!(objects::ShiftBit(uint32_t(int32_t(objects::LoadS8(vehicleData + kObjectType)))) & 2))
        return 0u;
    uint32_t type = h3::native::Call(ctx, base, vehicle_get_physics_type, vehicle);
    // Does it fly?
    if (!(objects::ShiftBit(type) & kFlyingTypes))
        return 0u;
    const host::unit_struct_definition* part =
        h3::native::tags::TagPartBySlot<host::unit_struct_definition>(objects::Load32(vehicleData) & 0xFFFF, kUnitGroup);
    if (!part)
        return std::nullopt;
    const auto& seats = part->seats;
    if (seat < 0 || seat >= seats.count)
        return std::nullopt;  // no range check in the original
    // And is it the driver's seat?
    return (seats[seat].flags & kSeatDriver) ? 1u : 0u;
})

H3_GAME_FUNCTION(82373CD8, vehicle_get_trick_duration);

namespace
{
    constexpr uint32_t kPhysicsHumanJeep = 1;
    constexpr uint32_t kPhysicsAlienFighter = 4;
    constexpr uint32_t kPhysicsTurret = 5;
    constexpr uint32_t kPhysicsGuardian = 9;
}

// Gives where a turret's own values are, within the values of a vehicle. The guardian has some, too, further on.
//   In:  r3 the vehicle's values; r4 vehicle
//   Out: r3 = their address, or 0 for other kinds
// (name unconfirmed)
H3_REPLACE_INT(82353AC8, vehicle_get_turret_physics_state, {
    uint32_t state = ctx.r3.u32;
    // What kind of vehicle is it? (sub_820A9548)
    uint32_t type = h3::native::Call(ctx, base, vehicle_get_physics_type, ctx.r4.u32);
    if (type == kPhysicsTurret)
        return state;
    if (type == kPhysicsGuardian)
        // Its own values come first (8 bytes)
        return state + 8;
    return 0u;
})

// Whether a trick is still going on.
//   In:  r3 trick {+24 which, +25 ticks since it began}; r4 vehicle
//   Out: r3 = 1 or 0
// (name unconfirmed)
H3_REPLACE_INT(82373E80, vehicle_trick_in_progress, {
    namespace objects = h3::native::objects;
    constexpr uint32_t kSecondsPerTick = 8;
    uint32_t state = ctx.r3.u32;
    if (objects::Load8(state + 24) == 0)
        return 0u;
    // Ticks times seconds per tick is seconds
    float ticks = float(double(objects::Load8(state + 25)));
    float elapsed = float(double(ticks) * double(objects::LoadFloat(objects::TlsSlot(ctx, tls::kGameTimeGlobals) + kSecondsPerTick)));
    h3::native::Call(ctx, base, vehicle_get_trick_duration, state, ctx.r4.u32);
    // The function that was called leaves its answer in f1
    float duration = float(ctx.f1.f64);
    return elapsed < duration ? 1u : 0u;
})

// Whether a vehicle does a trick right now. Only alien fighters can.
//   In:  r3 vehicle
//   Out: r3 = 1 or 0
// (name unconfirmed)
H3_REPLACE_INT(820D80B8, vehicle_is_doing_trick, {
    uint32_t vehicle = ctx.r3.u32;
    if (h3::native::Call(ctx, base, vehicle_get_physics_type, vehicle) != kPhysicsAlienFighter)
        return 0u;
    return h3::native::Call(ctx, base, vehicle_trick_in_progress, h3::native::objects::ObjectData(ctx, vehicle) + 1112, vehicle);
})

// Whether a jeep has a certain flag.
//   In:  r4 vehicle
//   Out: r3 = 1 or 0; always 0 for other kinds
// (name unconfirmed; we don't know yet what the flag means)
H3_REPLACE_INT(820F12A0, vehicle_jeep_flag_11, {
    uint32_t vehicle = ctx.r4.u32;
    if (h3::native::Call(ctx, base, vehicle_get_physics_type, vehicle) != kPhysicsHumanJeep)
        return 0u;
    // +392 are the vehicle's flags
    return (h3::native::objects::Load32(h3::native::objects::ObjectData(ctx, vehicle) + 392) >> 11) & 1;
})

H3_GAME_FUNCTION(821E0818, player_belongs_to_this_console);  // player is local
H3_GAME_FUNCTION(820F1820, object_involves_player);

// Gives how often the physics has to work out a vehicle's wheels anew. A vehicle driven from this console needs it
// more often than one that somebody else drives.
//   In:  r3 vehicle
//   Out: f1 = seconds
// (name unconfirmed)
H3_REPLACE_FLOAT(82577FE8, vehicle_get_friction_point_update_period, {
    namespace objects = h3::native::objects;
    constexpr uint32_t kObjectPlayer = 380;
    constexpr uint32_t kObjectParentLink = 664;
    uint32_t object = ctx.r3.u32;
    uint32_t data = objects::ObjectData(ctx, object);
    const host::vehicle* vehicle = h3::native::tags::TagPartBySlot<host::vehicle>(objects::Load32(data) & 0xFFFF, kVehicleGroup);
    if (!vehicle)
        return std::nullopt;
    // In a saved film (modes 4 and 5) "here" is whoever the film is seen from
    int32_t mode = objects::LoadS8(objects::TlsSlot(ctx, tls::kGameGlobals) + 20);
    uint32_t local = 0;
    if (uint32_t(mode - 4) <= 1)
    {
        // A biped, vehicle or giant has a player, or the vehicle it belongs to has one
        if (objects::ShiftBit(uint32_t(int32_t(objects::LoadS8(data + 154)))) & 0x1003)
        {
            uint32_t player = objects::Load32(data + kObjectPlayer);
            if (player == objects::kNone)
            {
                uint32_t parent = objects::Load32(data + kObjectParentLink);
                if (parent != objects::kNone)
                    player = objects::Load32(objects::ObjectData(ctx, parent) + kObjectPlayer);
            }
            if (player != objects::kNone)
                local = h3::native::Call(ctx, base, player_belongs_to_this_console, player);
        }
    }
    else
        local = h3::native::Call(ctx, base, object_involves_player, object);
    // Nobody here drives it
    bool remote = (local & 0xFF) == 0;
    // Or it has no driver at all, or that one isn't a player
    uint32_t parent = objects::Load32(data + kObjectParentLink);
    if (parent == objects::kNone || objects::Load32(objects::ObjectData(ctx, parent) + 364) != objects::kNone)
        remote = true;
    const auto& physics = vehicle->havok_vehicle_physics;
    return remote ? physics.maximum_remote_update_period : physics.maximum_update_period;
})

// Gives how far a trick is, not evenly but along a curve, so that it looks smooth.
//   In:  r3 trick {+24 which, +25 ticks since it began}; r4 vehicle
//   Out: f1 = 0 to 1; 0 again when it is over
// (name unconfirmed)
H3_REPLACE_FLOAT(82373D50, vehicle_trick_get_progress_curve, {
    namespace objects = h3::native::objects;
    constexpr uint32_t kSecondsPerTick = 8;
    constexpr uint32_t kRealOne = 0x820221FC;  // 1.0
    constexpr uint32_t kRealZero = 0x8202251C;  // 0.0
    uint32_t state = ctx.r3.u32;
    // Ticks times seconds per tick is seconds
    float ticks = float(double(objects::Load8(state + 25)));
    float elapsed = float(double(ticks) * double(objects::LoadFloat(objects::TlsSlot(ctx, tls::kGameTimeGlobals) + kSecondsPerTick)));
    h3::native::Call(ctx, base, vehicle_get_trick_duration, state, ctx.r4.u32);
    double duration = ctx.f1.f64;
    // It is over. (Written this way because of "not a number", which is never smaller)
    if (!(double(elapsed) < duration))  // "Not a number" (NaN) has to go the same way here as on the console
        return objects::LoadFloat(kRealZero);
    int32_t type = objects::LoadS8(state + 24);
    float t = float(double(elapsed) / duration);
    // A roll begins fast and ends slowly: 1 - (1 - t) squared
    if (type == 1 || type == 2)
    {
        double one = double(objects::LoadFloat(kRealOne));
        float rest = float(one - double(t));
        return float(-(double(rest) * double(rest) - one));
    }
    // A loop begins slowly: t squared
    return float(double(t) * double(t));
})

#endif
