// Where actors go and look: places near what they know, what a script orders, which squad and which rules they belong to, and bodies that stand up
// again.
//
// They call other functions of the game or change its memory, in the same order as the original.
// H3Native/README.md explains how to read these functions; names are guesses.

#include "game/game_state_layout.h"
#include "objects/call_helpers.h"
#include "replace.h"
#include "types/motor_names.h"
#include "types/speech_names.h"
#include "types/variables_ai.h"
#include "types/variables_levels.h"
#include "types/string_names.h"

#include <cmath>
#include <cstdint>

namespace names = h3::native::names;  // the game's own names for parts, animations and values

H3_GAME_FUNCTION(82084740, data_iterator_next);
H3_GAME_FUNCTION(8209A080, object_get_origin);
H3_GAME_FUNCTION(8209CA90, teams_are_allied);
H3_GAME_FUNCTION(820AE150, character_get_movement_properties);
H3_GAME_FUNCTION(820AE5E0, actor_find_behavior_depth);
H3_GAME_FUNCTION(820AF9F0, prop_reference_position);
H3_GAME_FUNCTION(820AFAF0, prop_reference_get_visibility_record);
H3_GAME_FUNCTION(820B01F0, line_of_sight_get);
H3_GAME_FUNCTION(820B33D8, actor_update_own_location);
H3_GAME_FUNCTION(820B4838, record_object_is_creature);
H3_GAME_FUNCTION(820B57F0, objective_task_get);
H3_GAME_FUNCTION(820B5D30, unit_rider_in_seat);
H3_GAME_FUNCTION(820B7EB8, actor_get_destination_radius);
H3_GAME_FUNCTION(820B7FD8, ai_point_distance_squared_to_position);
H3_GAME_FUNCTION(820C5078, firing_position_get);
H3_GAME_FUNCTION(820C51D0, ai_point_get_world_position);
H3_GAME_FUNCTION(820CC3B8, shared_buffer_take);
H3_GAME_FUNCTION(820CEBD8, reference_frame_vector_to_world);
H3_GAME_FUNCTION(820EDFF8, object_submit_action);
H3_GAME_FUNCTION(820FCF30, object_markers_get);
H3_GAME_FUNCTION(8211AB20, squad_actor_iterator_new);
H3_GAME_FUNCTION(8211AB80, squad_actor_iterator_next);
H3_GAME_FUNCTION(8211AD78, actor_choose_position);
H3_GAME_FUNCTION(8211E510, object_get_point);
H3_GAME_FUNCTION(8211E740, actor_set_firing_position);
H3_GAME_FUNCTION(821963B0, actor_get_direction_to_goal);
H3_GAME_FUNCTION(8232E920, vehicle_list_seats);
H3_GAME_FUNCTION(82352F98, unit_speak);
H3_GAME_FUNCTION(824FADB8, ai_player_state_needs_vehicle);
H3_GAME_FUNCTION(824FDF70, actor_create_for_unit);
H3_GAME_FUNCTION(824FE5D8, actor_give_equipment);
H3_GAME_FUNCTION(824FEBD0, unit_choose_voice);
H3_GAME_FUNCTION(82500580, actor_set_team);
H3_GAME_FUNCTION(825006F0, actor_set_active);
H3_GAME_FUNCTION(82501138, actor_delete);
H3_GAME_FUNCTION(8250C960, shared_buffer_release);
H3_GAME_FUNCTION(82512108, objective_task_has_exclusive_vehicle_filter);
H3_GAME_FUNCTION(82516AC0, actor_make_gesture);
H3_GAME_FUNCTION(82518B28, posture_find);
H3_GAME_FUNCTION(8251E3B0, speech_event_begin);
H3_GAME_FUNCTION(8251E898, ai_dialogue_say_fitting);
H3_GAME_FUNCTION(82529B80, actor_find_mount_marker);
H3_GAME_FUNCTION(8253B518, target_place_was_searched);
H3_GAME_FUNCTION(8254E4F8, squad_get_distance_to_actor);
H3_GAME_FUNCTION(82553698, actor_prop_acknowledge);
H3_GAME_FUNCTION(82562508, actor_take_firing_position);
H3_GAME_FUNCTION(825627D0, point_get_cluster_ahead);
H3_GAME_FUNCTION(8258E5C0, memory_fill);  // memset

namespace
{
    using namespace h3::native;
    namespace tls = h3::native::game::tls;  // the list of each thread: where the parts of the game's state are
    using namespace h3::native::objects::call_helpers;
    namespace speech = h3::native::speech;
    using namespace h3::native::vars;
    using objects::Load16;
    using objects::Load32;
    using objects::Load8;
    using objects::ShiftBit;
    using objects::Single;
    using objects::TlsSlot;
    namespace ppc = cseries::ppc;

    using objects::LoadFloat;
    constexpr uint32_t kNoPoint = 0x8272D274, kSpecialPoint = 0x8272D278;
    constexpr uint32_t kUpwards = 0x8203AAE4;  // (0, 0, 1)
    constexpr uint32_t kFollowedSize = 256, kSquadSize = 176;
    constexpr uint32_t kWishSize = 5924;  // a search for a place: what is wished, and memory for it

    uint32_t Extended(uint32_t value) { return uint32_t(int32_t(int16_t(value))); }
    bool ActorsAreOn(const PPCContext& ctx) { return Load8(TlsSlot(ctx, tls::kAiGlobals) + 1) != 0; }

    // The memory of one of the behaviors that an actor is in, or 0
    uint32_t BehaviorState(uint32_t actor, int32_t level)
    {
        return level < 0 || level >= 8 ? 0 : actor + uint32_t(Short(actor + 628 + uint32_t(level) * 2)) + 116;
    }

    // The outermost of the things that an object is attached to and that are part of the map's moving pieces.
    //   first: the object; none: what it is if there is no object
    uint32_t OutermostSolid(const PPCContext& ctx, uint32_t first)
    {
        constexpr uint32_t kIsAttachedToSolid = 1 << 26;
        uint32_t object = first;
        while (object != kNone)
        {
            const uint32_t data = Data(ctx, object);
            if ((Load32(data + 4) & kIsAttachedToSolid) == 0)
                break;
            object = Load32(data + 16);
        }
        return object;
    }

    uint32_t BeginAction(uint32_t action, uint32_t what)
    {
        for (uint32_t i = 0; i < 52; i += 4)
            Store32(action + i, 0);
        Store32(action, what);
        return action;
    }
}

// Should a driver ram its enemy? Yes, if that one is on foot, or in a vehicle that isn't stronger than its own.
//   In:  r3 the driver {.., +825, .., +904 its vehicle, .., +1196 its enemy}
//   Out: r3 = 3 if so, 0 if not (2 bytes)
// (name from the game's own list of behaviors: "vehicle_ram_behavior")
H3_REPLACE_INT(8252F338, behavior_vehicle_ram_wants, {
    constexpr uint32_t kWants = 3, kStrength = 1001;
    const uint32_t data = Actor(ctx, ctx.r3.u32);
    GuestFrame frame(ctx, base, 16);
    // It has no enemy
    if (Load8(data + 825) != 0 || Load32(data + 1196) == kNone)
        return 0;
    const uint32_t enemy = TlsElement(ctx, kProps, Load32(data + 1196), 60);
    // It must know well where the enemy is
    if (Byte(enemy + 28) < 1 || Byte(enemy + 28) > 2)
        return 0;
    // In what does the enemy sit? On foot, they are easy to run over
    const uint32_t theirs = Load32(Call(ctx, base, prop_reference_position, enemy) + 68);
    if (theirs == kNone)
        return kWants;
    // The tag of each vehicle says how strong it is
    const auto Strength = [&](uint32_t vehicle) { return Byte(TagData(Load32(Data(ctx, vehicle))) + kStrength); };
    return Strength(Load32(data + 904)) < Strength(theirs) ? 0 : kWants;
})

// Has an actor come to its firing point, the place from which it wants to fight, and does it see its enemy from there?
//   In:  r3 actor: who
//   Out: r3 = 1 or 0
// (name unconfirmed)
H3_REPLACE_INT(825347B8, actor_is_at_firing_position, {
    ppc::FlushModeOff flushModeOff(ctx);
    constexpr uint32_t kPointDestination = 3, kHasArrived = 2;
    const uint32_t actor = ctx.r3.u32, data = Actor(ctx, actor), point = Load32(data + 1488);
    GuestFrame frame(ctx, base, 48);
    if (point == Load32(kNoPoint))
        return 0;
    // It has a point, and the level has it, too
    const uint32_t position = Call(ctx, base, firing_position_get, point), place = frame.Address(0);
    if (position == 0)
        return 0;
    // Its way there is over
    if (Load16(data + 1828) == kHasArrived && Load16(data + 1724) == kPointDestination && Load32(data + 1728) == point)
        return 1;
    // Or it stands near enough
    Call(ctx, base, actor_get_destination_radius, actor);
    const double radius = ctx.f1.f64;
    Call(ctx, base, ai_point_get_world_position, position, place);
    const double x = Single(LoadFloat(place) - LoadFloat(data + 856)), y = Single(LoadFloat(place + 4) - LoadFloat(data + 860));
    const double z = Single(LoadFloat(place + 8) - LoadFloat(data + 864));
    if (!(Single(y * y + Single(x * x + Single(z * z))) < Single(radius * radius)))
        return 0;
    // It is there. If it has someone to shoot at, it must not be hidden from here
    if (Load32(data + 1204) == kNone)
        return 1;
    const uint32_t record = Call(ctx, base, prop_reference_get_visibility_record, Load32(data + 1204));
    const bool isHidden = record != 0 && (Short(record + 8) == 0 || Short(record + 8) == 1);
    return isHidden ? 0 : 1;
})

// Could an actor see what it wants to shoot at from a firing point?
//   In:  r3 the actor, r4 {+36 the point}
//   Out: r3 = 1 or 0
// (name unconfirmed)
H3_REPLACE_INT(825348F0, actor_could_see_from_point, {
    constexpr uint32_t kBiped = 0;
    const uint32_t data = Actor(ctx, ctx.r3.u32), point = Load32(ctx.r4.u32 + 36), known = Load32(data + 1204);
    GuestFrame frame(ctx, base, 128);
    if (known == kNone || point == Load32(kNoPoint))
        return 0;
    const uint32_t position = Call(ctx, base, firing_position_get, point);
    if (position == 0)
        return 0;
    const uint32_t entry = TlsElement(ctx, kProps, known, 60), seen = Call(ctx, base, prop_reference_position, entry);
    const uint32_t place = frame.Address(40), eyes = frame.Address(56);
    Call(ctx, base, ai_point_get_world_position, position, place);
    // In which part of the map the point is: {part (byte), cluster (byte)}
    uint32_t cluster = kNone;
    if (Load16(position + 12) == 0xFFFF)
    {
        if (Load16(position + 22) != 0xFFFF)
            cluster = Load8(position + 25) << 8 | Load8(position + 23);
    }
    else
        cluster = Call(ctx, base, point_get_cluster_ahead, place, kUpwards);
    Call(ctx, base, object_get_point, Load32(data + 20), 2u, place, 0u, 0u, 0u, eyes);

    // What must not count as in the way: what the other one is attached to, and what the actor is attached to
    uint32_t target = Load32(entry + 16);
    const uint32_t targetData = Data(ctx, target);
    if (Load8(targetData + 154) == kBiped && Load32(targetData + 16) != kNone)
        target = Load32(targetData + 16);
    target = OutermostSolid(ctx, target);
    const uint32_t own = OutermostSolid(ctx, Load32(data + 20));
    const uint32_t targetCluster = Load8(seen + 52) != 0xFF ? Load16(seen + 52) : kNone;
    // The last four arguments are on the stack
    Store32(frame.Address(28), 0);
    Store32(frame.Address(20), 0);
    Store8(frame.Address(15), 0);
    Store8(frame.Address(7), Load32(data + 904) != kNone ? 1 : 0);
    const uint32_t blocked = Call(ctx, base, line_of_sight_get, eyes, cluster, seen + 56, targetCluster, 2u, 1u, target, own);
    return Byte(entry + 28) >= 1 && int16_t(blocked) == 0 ? 1 : 0;
})

// Finds a firing point for an actor that searches for somebody or that follows another actor, and lets it go there.
//   In:  r3 actor: who
//        r5 state: the memory of its behavior: {.., +36 the point, +40 whom it follows, or -1, .., +48 (2 bytes) time, +50 (byte), +51 and
//                  +52 (bytes) the results}
//   Out: r3 = a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(82534B48, actor_choose_point_to_search, {
    ppc::FlushModeOff flushModeOff(ctx);
    constexpr uint32_t kTen = 0x82022850, kThree = 0x820242D4, kFour = 0x8202A1A4, kSeven = 0x820397E8;
    const uint32_t actor = ctx.r3.u32, state = ctx.r5.u32, data = Actor(ctx, actor);
    GuestFrame frame(ctx, base, 6144);
    const uint32_t wish = frame.Address(160), foundAt = frame.Address(0), memoryAt = frame.Address(4), scoreAt = frame.Address(8);
    const uint32_t record = frame.Address(16);
    // Begin with everything 0
    Call(ctx, base, memory_fill, wish, 0u, kWishSize);
    // What kind of place it wants: how far it looks, and how much each distance counts
    Store16(wish, 1);
    Store8(wish + 70, 1);
    StoreFloat(wish + 72, LoadFloat(kTen));
    Store8(wish + 5920, 1);
    StoreFloat(wish + 76, LoadFloat(kThree));
    StoreFloat(wish + 8, LoadFloat(kFour));
    StoreFloat(wish + 12, LoadFloat(kFour));
    StoreFloat(wish + 16, LoadFloat(kSeven));
    if (Load32(data + 1204) == kNone)
    {
        if (const uint32_t leader = Load32(state + 40); leader != kNone)
        {
            // Near the one it follows
            Call(ctx, base, actor_update_own_location, leader);
            const uint32_t other = Actor(ctx, Load32(state + 40)), place = Data(ctx, Load32(other + 20)) + 28;
            Store8(wish + 32, 1);
            Copy(wish + 36, other + 856, 12);
            Store32(wish + 64, Load32(other + 936));
            Copy(wish + 48, other + 920, 16);
            Store16(wish + 68, Load8(place) != 0xFF ? Load16(place) : kNone);
        }
    }
    else
        // It flees from somebody
        Store8(wish + 83, Load8(state + 50));
    if (const uint32_t point = Load32(state + 36); point != Load32(kNoPoint))
    {
        // Not the same one again
        Store8(wish + 1932, 1);
        Store32(wish + 1934, point);
    }
    // There is still time, so the search may be more careful
    if (Short(state + 48) > 0)
    {
        Store8(wish + 20, 1);
        Store8(wish + 21, 1);
    }

    // The search needs much memory, which all actors share
    const uint32_t memory = Call(ctx, base, shared_buffer_take);
    Store32(memoryAt, memory);
    const uint32_t chosen = Call(ctx, base, actor_choose_position, actor, wish, record, scoreAt, memory, foundAt);
    const bool isSame = Load8(foundAt) != 0;
    Store32(state + 36, chosen);
    // Go there
    const uint32_t point = Call(ctx, base, actor_set_firing_position, actor, chosen, record, Load32(scoreAt), isSame ? memory : 0u, 0u);
    Store32(state + 36, point);
    Store8(state + 52, point != Load32(kNoPoint) && !isSame ? 1 : 0);
    Store8(state + 51, 0);
    return Call(ctx, base, shared_buffer_release, memoryAt);
})

// Guesses where an enemy has gone whom an actor no longer sees, and remembers that place, so that it can look there.
//   In:  r3 actor: who
//        r4 prop: what it knows of the enemy
//   Out: r3 = 1 if it found a place, 0 if it gives up
// (name unconfirmed)
H3_REPLACE_INT(8253BE58, actor_guess_where_enemy_is, {
    ppc::FlushModeOff flushModeOff(ctx);
    constexpr uint32_t kFarOfCreature = 0x82033B90, kFar = 0x82032900;  // 50 and 20
    constexpr uint32_t kIsMade = 0x8000, kIsLost = 1 << 5;
    const uint32_t actor = ctx.r3.u32, prop = ctx.r4.u32, entry = TlsElement(ctx, kProps, prop, 60), data = Actor(ctx, actor);
    GuestFrame frame(ctx, base, 6160);
    // Has it watched the enemy itself?
    if (Load32(entry + 20) == kNone)
        return 0;
    const uint32_t followed = TlsElement(ctx, tls::kTrackings, Load32(entry + 20), kFollowedSize);
    if (followed == 0)
        return 0;
    // {flags (2 bytes), .., +76 (2 bytes) it has a place, +78 its cluster, +80, +84 the place, +108 how it moved}
    const uint32_t memory = followed + 116;
    const uint32_t wish = frame.Address(160), foundAt = frame.Address(0), pointAt = frame.Address(4), workAt = frame.Address(8);
    const uint32_t recordAt = frame.Address(16);
    Call(ctx, base, memory_fill, wish, 0u, kWishSize);
    // What kind of place: one where the enemy could be hidden, seen from where it was seen last
    Store16(wish, 5);
    Store8(wish + 4, 1);
    Store32(wish + 8, Load32(data + 1196));
    Store32(wish + 12, Load32(memory + 12));
    Store8(wish + 16, 0);
    const double y = LoadFloat(memory + 112), x = LoadFloat(memory + 108), z = LoadFloat(memory + 116);
    if (Single(z * z + Single(x * x + Single(y * y))) > LoadFloat(kZero))
    {
        // It moved: points in that direction are better
        Store8(wish + 1900, 1);
        Store8(wish + 85, 1);
        Store8(wish + 86, 1);
        Copy(wish + 1904, memory + 108, 12);
        // Begin the search at the last guess, on the ground below it
        if (Load16(memory + 76) == 1)
        {
            Call(ctx, base, ai_point_get_world_position, memory + 84, wish + 36);
            const uint32_t cluster
                = Load16(memory + 96) != 0xFFFF ? Call(ctx, base, point_get_cluster_ahead, wish + 36, kUpwards) : Load16(memory + 78);
            Store8(wish + 32, 1);
            Copy(wish + 48, memory + 84, 16);
            Store16(wish + 68, cluster);
            Store32(wish + 64, Load32(memory + 80));
        }
    }
    StoreFloat(wish + 28, LoadFloat(True(Call(ctx, base, record_object_is_creature, data)) ? kFarOfCreature : kFar));
    // The search needs much memory, which all actors share
    const uint32_t work = Call(ctx, base, shared_buffer_take);
    Store32(workAt, work);
    const uint32_t point = Call(ctx, base, actor_choose_position, actor, wish, recordAt, pointAt, work, foundAt);
    Store32(pointAt, point);
    if (point == Load32(kNoPoint) || (point & kIsMade) != 0 || point == Load32(kSpecialPoint))
    {
        // Nothing: the enemy is lost
        Call(ctx, base, actor_prop_acknowledge, actor, prop, 2u);
        Store16(memory, Load16(memory) | kIsLost);
        Call(ctx, base, shared_buffer_release, workAt);
        return 0;
    }
    // Remember the place
    const uint32_t record = Load32(recordAt);
    Store16(memory + 76, 1);
    Copy(memory + 84, record, 16);
    Store16(memory + 80, Load16(record + 24));
    Store16(memory + 82, Load16(record + 26));
    const uint32_t second = Load16(record + 22);
    Store8(memory + 78, Load16(record + 24));
    Store8(memory + 79, second);
    // Its friends learn that somebody looks there now, unless that place was searched already
    const uint32_t position = Call(ctx, base, firing_position_get, point), area = position != 0 ? Load16(position + 20) : kNone;
    const uint32_t target = Load32(entry + 12), index = point & 0xFFFF;
    if (!True(Call(ctx, base, target_place_was_searched, target, index, area)))
    {
        const uint32_t targetData = TlsElement(ctx, kTargets, target, 196);
        Store16(targetData + 80, index);
        Store16(targetData + 82, area);
    }
    Call(ctx, base, shared_buffer_release, workAt);
    return 1;
})

// How long an actor will go on searching, as far as the behaviors for it say.
//   In:  r3 actor: who
//   Out: r3 = the time in ticks, or 0x7FFF if there is no end (2 bytes)
// (name unconfirmed)
H3_REPLACE_INT(8253C398, actor_get_search_time_left, {
    constexpr uint32_t kSearch = 66, kSearchFirst = 67, kSearchSecond = 68, kNoEnd = 0x7FFF;  // numbers of behaviors
    const uint32_t actor = ctx.r3.u32;
    GuestFrame frame(ctx, base, 32);
    const int32_t level = int16_t(Call(ctx, base, actor_find_behavior_depth, actor, kSearch));
    if (level == -1)
        return kNoEnd;
    const uint32_t data = Actor(ctx, actor);
    // It has given up
    if (Load8(BehaviorState(data, level) + 37) != 0)
        return 0;
    // A search has two parts; only the one that is active has a time
    int32_t part = int16_t(Call(ctx, base, actor_find_behavior_depth, actor, kSearchFirst));
    if (part == -1)
        part = int16_t(Call(ctx, base, actor_find_behavior_depth, actor, kSearchSecond));
    if (part == -1)
        return kNoEnd;
    const uint32_t state = BehaviorState(data, part);
    return (Load16(state + 36) & 1) != 0 ? Load16(state + 38) : kNoEnd;
})

// Finds a place next to an object where an actor can stand, or else one above it.
//   In:  r3 the actor, r4 the object, r5 where to put it
//   Out: r3 = 1
// (name unconfirmed)
H3_REPLACE_INT(825424E8, actor_get_place_at_object, {
    ppc::FlushModeOff flushModeOff(ctx);
    constexpr uint32_t kUsualSize = 0x8203385C;  // .2
    const uint32_t actor = ctx.r3.u32, object = ctx.r4.u32, to = ctx.r5.u32, data = Data(ctx, object);
    GuestFrame frame(ctx, base, 144);
    const uint32_t properties = Call(ctx, base, character_get_movement_properties, Load32(Actor(ctx, actor) + 92));
    ctx.f1.f64 = LoadFloat(properties != 0 ? properties + 4 : kUsualSize);
    if (!True(Call(ctx, base, actor_find_mount_marker, actor, object, 0u, frame.Address(0), to)))
    {
        Copy(to, data + 32, 12);
        StoreFloat(to + 8, Single(LoadFloat(data + 44) + LoadFloat(to + 8)));
    }
    return 1;
})

// Finds a free seat of some kind in a vehicle, or in what is attached to it, such as its gun.
//   In:  r3 the vehicle
//        r4 kind: 0 any seat that isn't for cargo, 1 passenger, 2 gunner, 3 driver, 4 small cargo, 5 large cargo (2 bytes)
//        r5 ownerAt: where to put to which part of the vehicle the seat belongs, or 0
//        r6 takenAt: where to count the taken ones, or 0 (2 bytes)
//   Out: r3 = the seat, or -1 (2 bytes)
// (name unconfirmed)
H3_REPLACE_INT(8254A780, vehicle_find_free_seat, {
    constexpr uint32_t kMost = 64;
    enum : int32_t { kNothing = 0, kPassenger = 1, kGunner = 2, kSmallCargo = 3, kLargeCargo = 4, kDriver = 5 };  // the tag's kinds
    const uint32_t vehicle = ctx.r3.u32, ownerAt = ctx.r5.u32, takenAt = ctx.r6.u32;
    const int32_t kind = ctx.r4.s16;
    GuestFrame frame(ctx, base, 848);
    const uint32_t countAt = frame.Address(0), seats = frame.Address(16);
    Store16(countAt, 0);
    // Make a list of all seats: {the owner, seat, its description}, 12 bytes each
    Call(ctx, base, vehicle_list_seats, vehicle, seats, countAt, kMost, 0u);
    const int32_t count = Short(countAt);
    uint32_t found = kNone;
    for (int32_t i = 0; i < count; i = int16_t(i + 1))
    {
        const uint32_t entry = seats + uint32_t(i) * 12, owner = Load32(entry), seat = Load16(entry + 4);
        // Taken seats are only counted
        if (Call(ctx, base, unit_rider_in_seat, owner, seat) != kNone)
        {
            if (takenAt != 0)
                Store16(takenAt, Load16(takenAt) + 1);
            continue;
        }
        if (int16_t(found) != -1)
            continue;
        // For what is the seat good? The tag says so, but it counts in another order than the caller
        const int32_t type = Short(Load32(entry + 8) + 64);
        bool fits = false;
        switch (kind)
        {
        case 0: fits = type != kNothing && type != kSmallCargo && type != kLargeCargo; break;
        case 1: fits = type == kPassenger; break;
        case 2: fits = type == kGunner; break;
        case 3: fits = type == kDriver; break;
        case 4: fits = type == kSmallCargo; break;
        case 5: fits = type == kLargeCargo; break;
        default: break;
        }
        if (!fits)
            continue;
        // Take the first one. Go on only if the taken ones must be counted
        found = seat;
        if (ownerAt != 0)
            Store32(ownerAt, owner);
        if (takenAt == 0)
            break;
    }
    return found;
})

// Sets which behaviors the actors of a squad may use: those of a style from the game's list ("aggressive", for example), but not those that
// the squad's task forbids.
//   In:  r3: the squad {.., +136 one bit for each behavior, 7 words, .., +164 the style's tag, ..}
//        r4 style: the number of the style (2 bytes)
//   Out: r3 = 1, or 0 when the game has no styles
// (name unconfirmed)
H3_REPLACE_INT(8254C840, squad_set_style, {
    constexpr uint32_t kWords = 7, kHowManyBehaviors = 197;
    const uint32_t squad = TlsElement(ctx, tls::kSquads, ctx.r3.u32, kSquadSize), allowed = squad + 136;
    const int32_t style = ctx.r4.s16;
    GuestFrame frame(ctx, base, 64);
    uint32_t tag = kNone;
    const uint32_t globals = Load32(kGameGlobalsTag);
    const bool hasStyles = int32_t(Load32(globals + 200)) > 0;
    // Find the style's tag in the list
    if (hasStyles)
        if (const uint32_t list = Load32(globals + 204); style >= 0 && style < int32_t(Load32(list + 420)))
            tag = Load32(Load32(list + 424) + uint32_t(style) * 16 + 12);
    if (tag != kNone && TagData(tag) != 0)
    {
        // All that the style allows
        Copy(allowed, TagData(tag) + 40, kWords * 4);
        Store32(squad + 164, tag);
    }
    else
    {
        // Without a style everything is allowed
        for (uint32_t i = 0; i < kWords; ++i)
            Store32(allowed + i * 4, 0xFFFFFFFF);
        Store32(squad + 164, kNone);
    }
    // A task can forbid groups of behaviors: grenades, vehicles and so on. The table says to which groups each one belongs
    if (const uint32_t task = Call(ctx, base, objective_task_get, squad); task != 0)
    {
        const uint32_t forbidden = Load16(task + 2);
        for (uint32_t i = 0; i < kWords; ++i)
        {
            uint32_t bits = 0xFFFFFFFF;
            for (uint32_t bit = 0; bit < 32 && i * 32 + bit < kHowManyBehaviors; ++bit)
                if ((Load16(kBehaviorTable + (i * 32 + bit) * 12 + 6) & forbidden) != 0)
                    bits &= ~(1u << bit);
            Store32(allowed + i * 4, bits & Load32(allowed + i * 4));
        }
    }
    return hasStyles ? 1 : 0;
})

// Lets a squad follow a player: it takes the firing points near the player, and the actors at other points must choose again.
//   In:  r3 the squad: {.., +50 (byte) how many points, +52 the points {area, point, 2 bytes each}, 10 at most, .., +132 the player's
//                  body}
//        r4 points: {how many points there are to choose from, or 0 for all of the squad's area, +4 the points}
//        f1 extra: how much farther than usual a point may be
//   Out: r3 = a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(8254E000, squad_follow_player, {
    ppc::FlushModeOff flushModeOff(ctx);
    constexpr uint32_t kMarkSize = 44, kNeedsVehicle = 1 << 11, kUnknownPoint = 0x8272CFBC, kAreaSize = 64, kPointSize = 108;
    constexpr int32_t kMost = 10;
    const uint32_t squad = ctx.r3.u32, points = ctx.r4.u32, data = TlsElement(ctx, tls::kSquads, squad, kSquadSize);
    const uint32_t marks = TlsSlot(ctx, tls::kAiPlayerStates);
    const double extra = ctx.f1.f64, largest = LoadFloat(kLargest);
    GuestFrame frame(ctx, base, 160);
    const uint32_t bestAt = frame.Address(0), place = frame.Address(16);

    // Which player: the last one, as the original forgets to remember the smallest distance. One in a vehicle first, if the squad
    // asks for it
    uint32_t player = kNone, bestNeeds = 0;
    for (uint32_t i = 0; i < 4; ++i)
    {
        const uint32_t handle = Load32(marks + i * kMarkSize);
        if (handle == kNone)
            continue;
        const uint32_t body = Load32(TlsElement(ctx, kPlayers, handle, 880) + 40);
        if (body == kNone)
            continue;
        // How far is it from the squad to this player?
        Call(ctx, base, object_get_origin, body, place);
        const double y = Single(LoadFloat(data + 36) - LoadFloat(place + 4)), z = Single(LoadFloat(data + 40) - LoadFloat(place + 8));
        const double x = Single(LoadFloat(data + 32) - LoadFloat(place));
        const double distance = Single(std::sqrt(Single(x * x + Single(z * z + Single(y * y)))));
        if ((Load16(data + 2) & kNeedsVehicle) == 0)
        {
            if (!(distance < largest))
                continue;
        }
        else
        {
            const uint32_t needs = Call(ctx, base, ai_player_state_needs_vehicle, i);
            const bool isBetterKind = True(needs) && !True(bestNeeds);
            if (!isBetterKind && (!(distance < largest) || (needs & 0xFF) != (bestNeeds & 0xFF)))
                continue;
            bestNeeds = needs;
        }
        player = body;
    }
    Store32(data + 132, player);
    if (player != kNone)
    {
        // Forget the old points
        Store8(data + 50, 0);
        Store32(bestAt, Load32(kUnknownPoint));
        Call(ctx, base, object_get_origin, player, place);
        const uint32_t scenario = Load32(kScenario);
        double least = largest;
        // Takes a point if it is near enough; else remembers the nearest one
        const auto Try = [&](auto&& areaNow, uint32_t areaData, uint32_t index, auto&& indexNow) {
            const uint32_t point = Load32(areaData + 56) + uint32_t(int32_t(int16_t(index))) * kPointSize;
            if (point == 0)
                return;
            const uint32_t free = uint32_t(Byte(data + 50));
            Call(ctx, base, ai_point_distance_squared_to_position, point + 36, place);
            const double limit = Single(LoadFloat(point + 52) + extra), distance = Single(std::sqrt(ctx.f1.f64));
            if (distance < limit)
            {
                Store16(data + 52 + free * 4, areaNow());
                Store16(data + 54 + uint32_t(Byte(data + 50)) * 4, indexNow());
                Store8(data + 50, Load8(data + 50) + 1u);
            }
            else if (distance < least)
            {
                least = distance;
                Store16(bestAt + 2, index);
                Store16(bestAt, areaNow());
            }
        };
        // The data of an area of the level, or 0
        const auto Area = [&](uint32_t area) {
            return int16_t(area) >= 0 && int16_t(area) < int32_t(Load32(scenario + 920)) ? Load32(scenario + 924) + area * kAreaSize : 0;
        };
        // Try the points of the list, or all of the squad's own area
        if (int32_t(Load32(points)) > 0)
        {
            for (int32_t i = 0; i < int32_t(Load32(points)) && Byte(data + 50) < kMost; i = int16_t(i + 1))
            {
                const uint32_t entry = Load32(points + 4) + uint32_t(i) * 10, area = Load16(entry + 6), index = Load16(entry + 8);
                const uint32_t areaData = Area(area);
                if (areaData != 0 && int16_t(index) >= 0 && int16_t(index) < int32_t(Load32(areaData + 52)))
                    Try([&] { return area; }, areaData, index, [&] { return Load16(entry + 8); });
            }
        }
        else
        {
            const uint32_t areaAt = Load32(scenario + 912) + (squad & 0xFFFF) * 64 + 40, areaData = Area(Load16(areaAt));
            if (areaData != 0)
            {
                for (int32_t i = 0; i < int32_t(Load32(areaData + 52)) && Byte(data + 50) < kMost; i = int16_t(i + 1))
                    Try([&] { return Load16(areaAt); }, areaData, uint32_t(i), [&] { return uint32_t(i); });
            }
        }
        // None was near enough: then the nearest one must do
        if (Load8(data + 50) == 0 && Load32(bestAt) != Load32(kUnknownPoint))
        {
            Store32(data + 52, Load32(bestAt));
            Store8(data + 50, 1);
        }

        // The actors at points that are no longer in the list
        const uint32_t search = frame.Address(16);
        if (ActorsAreOn(ctx))
        {
            Store32(search, squad);
            Store8(search + 12, 0);
            Store32(search + 4, kNone);
            Store32(search + 8, squad == kNone ? Load32(TlsSlot(ctx, tls::kAiGlobals) + 20) : Load32(data + 108));
        }
        for (uint32_t actor = Call(ctx, base, squad_actor_iterator_next, search); actor != 0; actor = Call(ctx, base,
            squad_actor_iterator_next, search))
        {
            const uint32_t point = Load32(actor + 1488), none = Load32(kNoPoint);
            bool isInList = false;
            Store32(bestAt, point);
            if (point != none && (point & 0x8000) == 0 && point != Load32(kSpecialPoint))
            {
                if (const uint32_t position = Call(ctx, base, firing_position_get, point); position != 0)
                {
                    for (int32_t i = 0; i < Byte(data + 50) && !isInList; ++i)
                    {
                        isInList = Load16(data + 52 + uint32_t(i) * 4) == (point & 0xFFFF)
                            && Load16(data + 54 + uint32_t(i) * 4) == Load16(position + 20);
                    }
                }
            }
            if (isInList)
                continue;
            Call(ctx, base, actor_take_firing_position, Load32(search + 4), none);
            Store8(actor + 822, 0);
        }
    }
    // Remember when that was
    Store32(data + 92, Load32(TlsSlot(ctx, kGameTime) + 12));
    return ctx.r3.u32;
})

// Finds the nearest squad that an actor could join. Its own one and those with actors of the same kind are preferred.
//   In:  r3 actor: who
//        r4 how: in which way the distance is measured
//   Out: r3 = the squad, or -1
// (name unconfirmed)
H3_REPLACE_INT(8254E638, actor_find_squad_to_join, {
    ppc::FlushModeOff flushModeOff(ctx);
    constexpr uint32_t kMayBeJoined = 1 << 7, kFarthest = 0x82022BBC, kTwo = 0x820242D8;  // 15
    const uint32_t actor = ctx.r3.u32, how = ctx.r4.u32, data = Actor(ctx, actor);
    GuestFrame frame(ctx, base, 144);
    const uint32_t actors = frame.Address(0), squadAt = frame.Address(16), search = frame.Address(20);
    double least = LoadFloat(kFarthest);
    uint32_t nearest = kNone;
    if (ActorsAreOn(ctx))
        BeginTableSearch(search, TlsSlot(ctx, tls::kSquads));
    while (ActorsAreOn(ctx))
    {
        // Go through all entries of the table that are in use
        const uint32_t squad = Call(ctx, base, data_iterator_next, search), handle = Load32(search + 4) & 0xFFFF;
        Store32(squadAt, squad);
        Store32(squadAt + 16, handle);
        if (squad == 0)
            break;
        // Not every squad takes others in, and some only take those with a vehicle
        if ((Load16(squad + 2) & kMayBeJoined) == 0)
            continue;
        const uint32_t objective = uint32_t(Short(squad + 96)), task = uint32_t(Short(squad + 98));
        if (True(Call(ctx, base, objective_task_has_exclusive_vehicle_filter, objective, task)) && Load32(data + 1360) == kNone)
            continue;
        // Of the same team only
        if (Byte(squad + 122) != Short(data + 32))
            continue;
        // How far away? Its own squad counts half
        Call(ctx, base, squad_get_distance_to_actor, handle, actor, how);
        double distance = ctx.f1.f64;
        if (!(distance < LoadFloat(kLargest)))
            continue;
        if (handle == Load32(data + 36))
            distance = Single(distance * LoadFloat(kHalf));
        if (!(distance < least))
            continue;
        // Is there one of its kind? If not, the distance counts double
        Call(ctx, base, squad_actor_iterator_new, actors, handle, 0u);
        bool hasSameKind = false;
        for (uint32_t other = Call(ctx, base, squad_actor_iterator_next, actors); other != 0 && !hasSameKind;)
        {
            // (The original compares the squad with the actor here, not the actor with the other one)
            hasSameKind = handle != actor && Load16(other + 4) == Load16(data + 4);
            if (!hasSameKind)
                other = Call(ctx, base, squad_actor_iterator_next, actors);
        }
        if (!hasSameKind)
            distance = Single(distance * LoadFloat(kTwo));
        if (!(distance < least))
            continue;
        nearest = handle;
        least = distance;
    }
    return nearest;
})

// Does what a script orders an actor to do at a place: a posture, a gesture, to lean against a wall, to sit down or land, or to look somewhere.
//   In:  r3 order: {what to do, +4 (byte) with a direction, +6 (2 bytes) time left, +8 which one, +10 (byte) in the open, +12 the
//                  place, +24 (2 bytes) on what the place is, +28 the direction {kind, or -1, ..}}
//        r4 actor: who
//   Out: r3 = 0 not done yet, 1 done, 2 it can't
// (name unconfirmed)
H3_REPLACE_INT(8254EFA0, actor_obey_order, {
    ppc::FlushModeOff flushModeOff(ctx);
    constexpr uint32_t kNotYet = 0, kDone = 1, kFailed = 2;
    constexpr uint32_t kTwo = 0x820242D8, kSameDirection = 0x82028FCC, kLooks = 1 << 9, kTurns = 1 << 1, kOrderImportance = 4;
    const uint32_t order = ctx.r3.u32, actor = ctx.r4.u32, data = Actor(ctx, actor), unit = Load32(data + 20), goal = order + 28;
    GuestFrame frame(ctx, base, 320);
    // Where to, from the thing that the order names
    const auto GetDirection = [&](uint32_t to) {
        return True(Call(ctx, base, actor_get_direction_to_goal, goal, actor, 1u, 0u, to, 0u, 0u));
    };
    const auto HasGoal = [&] { return Load8(order + 4) != 0 && Load32(goal) != kNone; };
    const auto SetPlace = [&](uint32_t place, uint32_t direction) {
        Call(ctx, base, ai_point_get_world_position, order + 12, place);
        GetDirection(direction);
        Call(ctx, base, reference_frame_vector_to_world, Load16(order + 24), direction, direction);
    };
    const auto Submit = [&](uint32_t action) { return True(Call(ctx, base, object_submit_action, Load32(data + 20), action)) ? kDone
        : kFailed; };
    // For two seconds, nothing else moves its eyes
    const auto KeepEyes = [&] {
        const double rate = Single(double(Short(TlsSlot(ctx, kGameTime) + 4)));
        Store32(data + 1720, (Load32(data + 1720) & ~1u) | kLooks);
        Store16(data + 2104, ToWhole(Single(rate * LoadFloat(kTwo) + LoadFloat(kHalf))));
    };
    const auto TurnToGoal = [&] {
        Store32(data + 1720, Load32(data + 1720) | kTurns);
        Store16(data + 1512, kOrderImportance);
        Copy(data + 1516, goal, 20);
        Store8(data + 1567, 1);
        return kNotYet;
    };
    switch (Load32(order))
    {
    case 1:
    {
        // An animation of its own
        if (unit == kNone)
            return kFailed;
        // Which posture is it?
        const uint32_t name = Load32(order + 8), entry = Call(ctx, base, posture_find, name);
        if (entry == 0)
            return kFailed;
        const uint32_t action = BeginAction(frame.Address(80), actions::kPosture);
        Store32(action + 32, name);
        Store8(action + 36, 0);
        Store8(action + 37, Load8(entry + 14));
        const bool hasGoal = HasGoal();
        if (hasGoal)
            SetPlace(action + 4, action + 16);
        Store8(action + 28, hasGoal ? 1 : 0);
        return Submit(action);
    }
    case 2:
    {
        // Leans against a wall: here, or at the place
        if (unit == kNone)
            return kFailed;
        const uint32_t action = BeginAction(frame.Address(16), Load8(order + 10) != 0 ? actions::kWallLeanOpen : actions::kWallLean);
        Store16(action + 28, Load16(order + 8));
        if (HasGoal())
            SetPlace(action + 4, action + 16);
        else
        {
            Copy(action + 4, data + 856, 12);
            Copy(action + 16, data + 940, 12);
        }
        return Submit(action);
    }
    case 3:
    {
        // Sits down on something, in the direction of the goal
        if (!HasGoal())
            return kFailed;
        const uint32_t action = BeginAction(frame.Address(208), actions::kPerch);
        Store16(action + 4, 0);
        if (!GetDirection(action + 20))
            return kFailed;
        Call(ctx, base, ai_point_get_world_position, order + 12, action + 8);
        return Submit(action);
    }
    case 4:
    {
        // Comes down there
        const uint32_t action = BeginAction(frame.Address(144), actions::kLand);
        Call(ctx, base, ai_point_get_world_position, order + 12, action + 4);
        Copy(action + 16, data + 940, 12);
        return Submit(action);
    }
    case 5:
    {
        // A gesture, but first it turns to the goal
        KeepEyes();
        bool looksThere = true;
        if (Load32(goal) != kNone)
        {
            const uint32_t direction = frame.Address(0);
            if (!GetDirection(direction))
                return kFailed;
            const double z = Single(LoadFloat(data + 948) * LoadFloat(direction + 8));
            const double yz = Single(Real(data + 944) * Real(direction + 4) + z);
            looksThere = Single(Real(data + 940) * Real(direction) + yz) > Real(kSameDirection);
        }
        if (looksThere)
            return True(Call(ctx, base, actor_make_gesture, actor, Load32(order + 8), 0u, 0u)) ? kDone : kFailed;
        return TurnToGoal();
    }
    case 9:
    {
        // It looks at the goal for some time
        if (Load32(goal) == kNone)
            return kFailed;
        const int32_t left = int16_t(Load16(order + 6) - 1);
        Store16(order + 6, uint32_t(left));
        if (left <= 0)
            return kDone;
        KeepEyes();
        return TurnToGoal();
    }
    default: return kFailed;  // 0. The numbers 6 to 8 never come here
    }
})

// Finds the place on a body where a small creature of the Flood can sit: in front or in the back, depending on which side is up.
//   In:  r3 the body
//        r4: where to put the place, or 0
//        r5 isFrontAt: where to put whether it is in front, or 0 (byte)
//   Out: r3 = 1 if the body has such a place
// (name unconfirmed)
H3_REPLACE_INT(825501D8, body_find_infection_place, {
    ppc::FlushModeOff flushModeOff(ctx);
    constexpr uint32_t kFront = 592, kBack = 593;  // the names "infection_front" and "infection_back"
    const uint32_t body = ctx.r3.u32, isFrontAt = ctx.r5.u32;
    GuestFrame frame(ctx, base, 176);
    // The caller may not need the place
    const uint32_t marker = ctx.r4.u32 != 0 ? ctx.r4.u32 : frame.Address(0);
    const double zero = LoadFloat(kZero);
    bool isFound = false, isFront = false;
    // Does the marker with this name exist, and does it point upwards?
    const auto PointsUp = [&](uint32_t name) {
        if (int16_t(Call(ctx, base, object_markers_get, body, name, marker, 1u, 0u)) <= 0)
            return false;
        isFound = true;
        const double sideways = Single(LoadFloat(marker + 64) + LoadFloat(marker + 60));
        return Single(sideways * zero + LoadFloat(marker + 68)) > zero;
    };
    // The front comes first
    if (PointsUp(kFront))
        isFront = true;
    else
        PointsUp(kBack);
    if (isFrontAt != 0)
        Store8(isFrontAt, isFront ? 1 : 0);
    return isFound ? 1 : 0;
})

// Lets a dead body stand up again as one of the Flood.
//   In:  r3 the body
//        r4 team: its new team (2 bytes)
//        r5 how: handed on to the action (2 bytes)
//        r6 squad: the squad that it joins, or -1 (2 bytes)
//   Out: r3 = its new actor, or -1
// (name unconfirmed)
H3_REPLACE_INT(825502D8, body_stand_up_again, {
    constexpr uint32_t kStandUp = 5;
    const uint32_t body = ctx.r3.u32, team = ctx.r4.u32, how = ctx.r5.u32, squad = Extended(ctx.r6.u32), data = Data(ctx, body);
    GuestFrame frame(ctx, base, 240);
    // The form of the body for this team, or that of its tag
    const uint32_t own = Load32(data + 1708), bodyTeam = Load32(data + 376);
    const bool isOwn = own != kNone && (bodyTeam == Extended(team) || True(Call(ctx, base, teams_are_allied, bodyTeam, Extended(team))));
    const uint32_t character = isOwn ? Load32(data + 1708) : Load32(TagData(Load32(data)) + 1112);
    if (character == kNone)
        return kNone;
    const uint32_t actor = Call(ctx, base, actor_create_for_unit, body, character, squad, 0u);
    if (actor == kNone)
        return kNone;
    // Without a squad it needs its team, and must be woken up
    if (squad == kNone)
    {
        Call(ctx, base, actor_set_active, actor, 1u);
        Call(ctx, base, actor_set_team, actor, team);
    }
    const uint32_t action = BeginAction(frame.Address(0), kStandUp), words = frame.Address(64);
    Store16(action + 6, how);
    Store16(action + 4, Load16(TlsSlot(ctx, kGameTime) + 4) * 3);  // for three seconds
    // If the body can't stand up, the actor isn't needed
    if (!True(Call(ctx, base, object_submit_action, body, action)))
    {
        Call(ctx, base, actor_delete, actor, 0u);
        return kNone;
    }
    // It speaks with another voice from now on
    const uint32_t now = Data(ctx, body);
    if (Load32(now + uint32_t(Short(now + 1022))) == kNone)
        Call(ctx, base, unit_choose_voice, character, body);
    // A weapon, and a scream. Somebody near may say "He's getting up!"
    Call(ctx, base, actor_give_equipment, character, body, kNone, kNone, kNone, kNone);
    if (const uint32_t unit = Load32(Actor(ctx, actor) + 20); unit != kNone)
        Call(ctx, base, unit_speak, unit, h3::native::cries::kReanimate, kNone, 13u, 0u, 0u);
    Call(ctx, base, speech_event_begin, words, speech::kFloodGetsUp, body, kNone, kNone, kNone, 0u);
    Call(ctx, base, ai_dialogue_say_fitting, words);
    return actor;
})
