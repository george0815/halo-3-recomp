// Functions that set up squads, let them wake up and take seats, bring dead bodies back as another kind, and share the tables of the
// computer players between threads.
//
// They call other functions of the game or change its memory, in the same order as the original.
// H3Native/README.md explains how to read these functions; names are guesses.

#include "ai/what_actors_know.h"
#include "game/game_state_layout.h"
#include "game/state_pieces.h"
#include "objects/call_helpers.h"
#include "replace.h"
#include "types/motor_names.h"
#include "types/variables_ai.h"
#include "types/variables_levels.h"
#include "types/variables_program.h"

#include <bit>
#include <cmath>
#include <cstdint>

H3_GAME_FUNCTION(82084740, data_iterator_next);
H3_GAME_FUNCTION(8209A080, object_get_origin);
H3_GAME_FUNCTION(8209B308, vector3d_normalize);
H3_GAME_FUNCTION(8209C9F8, teams_are_enemies);
H3_GAME_FUNCTION(820A0D80, objects_find_near);
H3_GAME_FUNCTION(820A1B48, object_get_orientation);
H3_GAME_FUNCTION(820AAE70, datum_new);
H3_GAME_FUNCTION(820ADCF0, character_get_general_properties);
H3_GAME_FUNCTION(820B7FD8, ai_point_distance_squared_to_position);
H3_GAME_FUNCTION(820C9B58, ai_sector_path_test);
H3_GAME_FUNCTION(820CBA08, firing_places_begin);
H3_GAME_FUNCTION(820CBDB0, ai_group_iterator_next);
H3_GAME_FUNCTION(820CE180, path_node_find);
H3_GAME_FUNCTION(820E2C20, object_wake);
H3_GAME_FUNCTION(820E3258, object_place_with_children);
H3_GAME_FUNCTION(820E9A90, character_get_vitality_properties);
H3_GAME_FUNCTION(820EDFF8, object_submit_action);
H3_GAME_FUNCTION(820FC560, object_delete);
H3_GAME_FUNCTION(8211AB20, squad_actor_iterator_new);
H3_GAME_FUNCTION(8211AB80, squad_actor_iterator_next);
H3_GAME_FUNCTION(821D6BB0, shared_buffer_clear_part);
H3_GAME_FUNCTION(82318F30, object_description_begin);
H3_GAME_FUNCTION(823195B0, object_new);
H3_GAME_FUNCTION(82328908, unit_give_weapon);
H3_GAME_FUNCTION(823549A8, unit_begin_plain_task);
H3_GAME_FUNCTION(8236BED0, object_give_muffins_to);
H3_GAME_FUNCTION(8236BFB8, object_has_muffin);
H3_GAME_FUNCTION(824FAD58, user_record_find);
H3_GAME_FUNCTION(824FE5D8, actor_give_equipment);
H3_GAME_FUNCTION(824FEBD0, unit_choose_voice);
H3_GAME_FUNCTION(825001C8, actor_take_body);
H3_GAME_FUNCTION(82516AC0, actor_make_gesture);
H3_GAME_FUNCTION(8254A780, vehicle_find_free_seat);
H3_GAME_FUNCTION(8254AC70, scenario_vehicle_get_object);
H3_GAME_FUNCTION(8254AD28, vehicle_is_ready_for_ai);
H3_GAME_FUNCTION(8254D740, squad_wake_up);
H3_GAME_FUNCTION(825504F0, unit_keep_node_places);
H3_GAME_FUNCTION(82558C80, actor_get_free_reservation);

namespace
{
    using namespace h3::native::ai::knowledge;
    using namespace h3::native::objects::call_helpers;
    using namespace h3::native::game::state_pieces;
    namespace actions = h3::native::actions;
    using namespace h3::native::vars;
    namespace objects = h3::native::objects;
    namespace tls = h3::native::game::tls;  // the list of each thread: where the parts of the game's state are
    namespace ppc = h3::native::cseries::ppc;
    using h3::native::Call;
    using h3::native::CallIndirect;
    using h3::native::GuestFrame;
    using objects::Load16;
    using objects::Load32;
    using objects::Load8;
    using objects::ShiftBit;
    using objects::Single;
    using objects::TlsSlot;

    // Where the addresses of some of the game's tables are in the thread's list

    // Places in the game's memory
    constexpr uint32_t kMovesClearly = 0x820226CC;  // 0.7: how fast a player must be for a direction
    constexpr uint32_t kAwakeSeconds = 0x82024264;  // 5.0: how many seconds a squad stays awake at least
    constexpr uint32_t kUsualTeams = 0x82024268;  // the usual team of each kind of character, 2 bytes each
    constexpr uint32_t kAlmostNo = 0x8202490C;  // 0.0001: a very small number
    constexpr uint32_t kLongestSearchWay = 0x82033B90;  // 50.0: the longest way that is searched
    constexpr uint32_t kForwardX = 0x8203AACC;  // the usual direction forward: its first number
    constexpr uint32_t kForwardY = 0x8203AAD0;  // its second number
    constexpr uint32_t kForwardZ = 0x8203AAD4;  // its third number
    constexpr uint32_t kPresearch = 0x8315FBD0;  // the description of the behavior before a search
    constexpr uint32_t kPresearchWay = 0x8315FC3C;  // the longest way in it

    constexpr uint32_t kSquadSize = 176;
    // In a squad: its marks (2 bytes), its first vehicle, and its team (1 byte)
    constexpr uint32_t kSquadMarks = 2, kSquadFirstVehicle = 116, kSquadTeam = 122;
    constexpr uint32_t kIsBlind = 1, kIsDeaf = 2, kSleeps = 0x80;  // marks of a squad

    // What the map says about squads: {.., +48 how many fire teams, +52 those, 96 bytes each {.., +84 how many places to begin, +88 those, 136
    // bytes each {.., +68 (2 bytes) in which vehicle}}}
    constexpr uint32_t kMapSquads = 912, kMapSquadSize = 64, kFireTeamSize = 96, kPlaceSize = 136;

    uint32_t Squad(const PPCContext& ctx, uint32_t handle) { return TlsElement(ctx, tls::kSquads, handle, kSquadSize); }
}

// Does nothing.
// (name unconfirmed)
H3_REPLACE_INT(8254BF88, do_nothing_bf88, {
    return ctx.r3.u32;
})

// Does nothing.
// (name unconfirmed)
H3_REPLACE_INT(8254D1C4, do_nothing_d1c4, {
    return ctx.r3.u32;
})

// Does nothing.
// (name unconfirmed)
H3_REPLACE_INT(8254DCBC, do_nothing_dcbc, {
    return ctx.r3.u32;
})

// Gives back the piece of the game's state in the thread's slot 132.
//   In:  r3 handle: which piece: {.., +4 number}
// (name unconfirmed)
H3_REPLACE_INT(8254EAA8, slot_132_state_free, {
    const uint32_t handle = ctx.r3.u32;
    Store32(tls::kSquads + Load32(ctx.r13.u32), 0);
    return Call(ctx, base, shared_buffer_clear_part, 1u, Load32(handle + 4));
})

// Gives back the piece of the game's state in the thread's slot 324.
//   In:  r3 handle: which piece: {.., +4 number}
// (name unconfirmed)
H3_REPLACE_INT(8254EB68, slot_324_state_free, {
    const uint32_t handle = ctx.r3.u32;
    Store32(tls::kSquadGroups + Load32(ctx.r13.u32), 0);
    return Call(ctx, base, shared_buffer_clear_part, 1u, Load32(handle + 4));
})

// Gives back the piece of the game's state in the thread's slot 144.
//   In:  r3 handle: which piece: {.., +4 number}
// (name unconfirmed)
H3_REPLACE_INT(82554048, slot_144_state_free, {
    const uint32_t handle = ctx.r3.u32;
    Store32(tls::kProps + Load32(ctx.r13.u32), 0);
    return Call(ctx, base, shared_buffer_clear_part, 1u, Load32(handle + 4));
})

// Gives back the piece of the game's state in the thread's slot 104.
//   In:  r3 handle: which piece: {.., +4 number}
// (name unconfirmed)
H3_REPLACE_INT(82554108, slot_104_state_free, {
    const uint32_t handle = ctx.r3.u32;
    Store32(tls::kPropReferences + Load32(ctx.r13.u32), 0);
    return Call(ctx, base, shared_buffer_clear_part, 1u, Load32(handle + 4));
})

// Gives back the piece of the game's state in the thread's slot 360.
//   In:  r3 handle: which piece: {.., +4 number}
// (name unconfirmed)
H3_REPLACE_INT(825541C8, slot_360_state_free, {
    const uint32_t handle = ctx.r3.u32;
    Store32(tls::kTrackings + Load32(ctx.r13.u32), 0);
    return Call(ctx, base, shared_buffer_clear_part, 1u, Load32(handle + 4));
})

// Gives back the piece of the game's state in the thread's slot 160.
//   In:  r3 handle: which piece: {.., +4 number}
// (name unconfirmed)
H3_REPLACE_INT(825581D8, slot_160_state_free, {
    const uint32_t handle = ctx.r3.u32;
    Store32(tls::kClumps + Load32(ctx.r13.u32), 0);
    return Call(ctx, base, shared_buffer_clear_part, 1u, Load32(handle + 4));
})

// Does nothing.
// (name unconfirmed)
H3_REPLACE_INT(825589A4, do_nothing_89a4, {
    return ctx.r3.u32;
})

// Does nothing.
// (name unconfirmed)
H3_REPLACE_INT(82558C7C, do_nothing_8c7c, {
    return ctx.r3.u32;
})

// Gives back the piece of the game's state in the thread's slot 180.
//   In:  r3 handle: which piece: {.., +4 number}
// (name unconfirmed)
H3_REPLACE_INT(82559740, slot_180_state_free, {
    const uint32_t handle = ctx.r3.u32;
    Store32(tls::kJointStates + Load32(ctx.r13.u32), 0);
    return Call(ctx, base, shared_buffer_clear_part, 1u, Load32(handle + 4));
})

// Gives back the piece of the game's state in the thread's slot 408.
//   In:  r3 handle: which piece: {.., +4 number}
// (name unconfirmed)
H3_REPLACE_INT(8255AC60, slot_408_state_free, {
    const uint32_t handle = ctx.r3.u32;
    Store32(tls::kDynamicFiringPoints + Load32(ctx.r13.u32), 0);
    return Call(ctx, base, shared_buffer_clear_part, 1u, Load32(handle + 4));
})

// Makes the entry for a squad of the map. If the map doesn't name a team, it takes that of the first character in it.
//   In:  r3 description: what the map says about the squad: {.., +32 bits, +36 team, +38 group, .., +48 how many places, +52 the places,
//          96 bytes each}
//   Out: r3 = nothing of use
// (name unconfirmed)
H3_REPLACE_INT(8254A408, squad_new, {
    const uint32_t description = ctx.r3.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 32);
    constexpr uint32_t kMapBits = 32, kMapTeam = 36, kMapGroup = 38, kCharacters = 944, kUnit = 32, kCreature = 48, kItsTeam = 252, kKindCount = 25;
    const uint32_t squad = Squad(ctx, Call(ctx, base, datum_new, TlsSlot(ctx, tls::kSquads))), bits = Load32(description + kMapBits);
    Store16(squad + kSquadMarks, ((bits & 2) != 0 ? kIsBlind : 0) | ((bits & 4) != 0 ? kIsDeaf : 0));
    // Nobody is in it yet, it has no orders, and nothing has happened
    const double nothing = Real(kZero);
    for (const uint32_t number : {44u, 128u, 172u})
        Store16(squad + number, 0);
    Store8(squad + 46, 0);
    Store8(squad + 170, 0);
    StoreFloat(squad + 8, nothing);
    StoreFloat(squad + 12, nothing);
    for (const uint32_t handle : {92u, 104u, 108u, kSquadFirstVehicle, 124u, 132u, 164u})
        Store32(squad + handle, kNone);
    for (const uint32_t number : {96u, 98u, 100u, 102u, 120u, 168u})
        Store16(squad + number, kNone);
    Store32(squad + 112, SignedShort(description + kMapGroup));
    FillWords(squad + 136, kNone, 7);
    const uint32_t team = Load16(description + kMapTeam);
    Store8(squad + kSquadTeam, team);
    if ((team & 0xFF) != 0)
        return ctx.r3.u32;
    // No team given: the first character counts that has one
    const uint32_t scenario = Load32(kScenario);
    for (uint32_t i = 0; int32_t(i) < int32_t(Load32(description + 48)) && Load8(squad + kSquadTeam) == 0; ++i)
    {
        const int32_t number = Short(Load32(description + 52) + i * kFireTeamSize + 8);
        if (number < 0 || number >= int32_t(Load32(scenario + kCharacters)))
            continue;
        const uint32_t character = Load32(Load32(scenario + kCharacters + 4) + uint32_t(number) * 16 + 12);
        if (character == kNone)
            continue;
        // Its body knows to whom it usually belongs
        const uint32_t definition = TagData(character), unitTag = Load32(definition + kUnit), creatureTag = Load32(definition + kCreature);
        if (const uint32_t body = unitTag != kNone ? unitTag : creatureTag; body != kNone)
            Store8(squad + kSquadTeam, Load16(TagData(body) + kItsTeam));
        if (Load8(squad + kSquadTeam) != 0)
            break;
        // Or else its kind does: grunts are Covenant, marines are human ..
        const uint32_t general = Call(ctx, base, character_get_general_properties, character);
        if (general == 0)
            continue;
        if (const int32_t kind = Short(general + 4); kind >= 0 && kind < int32_t(kKindCount))
            Store8(squad + kSquadTeam, Load16(kUsualTeams + uint32_t(kind) * 2));
    }
    return ctx.r3.u32;
})

// Empties the description of where and how an actor is made.
//   In:  r3 place: the description, 112 bytes
// (name unconfirmed)
H3_REPLACE_INT(8254A6E8, actor_place_initialize, {
    const uint32_t place = ctx.r3.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    const double nothing = Real(kZero);
    for (const uint32_t number : {0u, 4u, 36u, 56u, 60u})
        Store32(place + number, 0);
    // Where, and in which direction
    Copy(place + 8, kZeroVector, 12);
    for (const uint32_t number : {24u, 28u, 64u})
        StoreFloat(place + number, nothing);
    // Which character, which weapons, which vehicle and which seat: none of them is chosen
    for (const uint32_t choice : {20u, 22u, 40u, 42u, 44u, 48u, 50u, 52u, 68u, 70u, 72u, 108u})
        Store16(place + choice, kNone);
    Store16(place + 54, 0);
    Store16(place + 74, 0);
    Store8(place + 76, 0);
    return place;
})

// Tells whether the vehicle is there and ready in which an actor of a squad shall begin.
//   In:  r3 the squad
//        r4 group: which group of places
//        r5 startingPlace: which place in it
//   Out: r3 = 1 if it is ready, or if none is needed
// (name unconfirmed)
H3_REPLACE_INT(8254ADA8, squad_vehicle_is_ready, {
    const uint32_t squad = ctx.r3.u32, group = ctx.r4.u32, startingPlace = ctx.r5.u32;
    GuestFrame frame(ctx, base, 16);
    const int32_t groupNumber = int16_t(group), placeNumber = int16_t(startingPlace);
    // Is there such a place in the map?
    const uint32_t mapSquad = Load32(Load32(kScenario) + kMapSquads) + (squad & 0xFFFF) * kMapSquadSize;
    if (groupNumber < 0 || groupNumber >= int32_t(Load32(mapSquad + 48)))
        return 0;
    const uint32_t fireTeam = Load32(mapSquad + 52) + uint32_t(groupNumber) * kFireTeamSize;
    if (placeNumber < 0 || placeNumber >= int32_t(Load32(fireTeam + 84)))
        return 0;
    const uint32_t vehicleNumber = Load16(Load32(fireTeam + 88) + uint32_t(placeNumber) * kPlaceSize + 68);
    // It begins on foot
    if (vehicleNumber == 0xFFFF)
        return 1;
    const uint32_t vehicle = Call(ctx, base, scenario_vehicle_get_object, vehicleNumber);
    return vehicle != kNone ? Call(ctx, base, vehicle_is_ready_for_ai, vehicle) : 0;
})

// Wakes up a squad and keeps it awake for some seconds.
//   In:  r3 squadHandle: the squad
//   Out: r3 = nothing of use
// (name unconfirmed)
H3_REPLACE_INT(8254D6A8, squad_wake_up_for_a_while, {
    const uint32_t squadHandle = ctx.r3.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 16);
    const uint32_t squad = Squad(ctx, squadHandle), ticks = Ticks(ctx, Real(kAwakeSeconds));
    Store16(squad + kSquadMarks, Load16(squad + kSquadMarks) & ~kSleeps);
    Store16(squad + 48, ticks);
    return Call(ctx, base, squad_wake_up, squadHandle);
})

// Takes an actor out of the list of those that belong to no squad.
//   In:  r3 actorHandle: the actor
// (name unconfirmed)
H3_REPLACE_INT(8254DCC0, actor_leave_list_without_squad, {
    const uint32_t actorHandle = ctx.r3.u32;
    constexpr uint32_t kFirst = 20, kNext = 28;
    if (Load8(TlsSlot(ctx, tls::kAiGlobals) + 1) == 0)
        return actorHandle;
    // Which place in the list names this actor?
    uint32_t link = TlsSlot(ctx, tls::kAiGlobals) + kFirst;
    while (Load32(link) != actorHandle)
        link = Actor(ctx, Load32(link)) + kNext;
    // The one behind it takes its place
    const uint32_t actor = Actor(ctx, actorHandle);
    Store32(link, Load32(actor + kNext));
    Store8(actor + 10, 0);
    Store32(actor + kNext, kNone);
    Store8(actor + 11, 0);
    return actorHandle;
})

// Puts a squad with its vehicles into the vehicles of another squad.
//   In:  r3 squadHandle: the squad
//        r4 carrier: the squad with the vehicles
//   Out: r3 = nothing of use
H3_REPLACE_INT(8254DD40, ai_place_in_vehicle, {
    const uint32_t squadHandle = ctx.r3.u32, carrier = ctx.r4.u32;
    GuestFrame frame(ctx, base, 272);
    constexpr uint32_t kNextVehicle = 1284, kItsSquad = 1280, kParent = 16, kKind = 154, kVehicle = 1, kSize = 1001;
    constexpr uint32_t kAnySeat = 0, kSmallCargo = 4, kLargeCargo = 5, kGetIn = 17;
    if (squadHandle == kNone || carrier == kNone)
        return squadHandle;
    const uint32_t seatVehicle = frame.Address(0), search = frame.Address(16);
    // Lets somebody or something take a seat in the first vehicle of the carrying squad that has a free one
    const auto TakeSeat = [&](uint32_t who, uint32_t kindOfSeat, uint32_t order) {
        for (uint32_t vehicle = Load32(Squad(ctx, carrier) + kSquadFirstVehicle); vehicle != kNone;)
        {
            const uint32_t data = Data(ctx, vehicle);
            Store32(seatVehicle, kNone);
            const uint32_t seat = Call(ctx, base, vehicle_find_free_seat, vehicle, kindOfSeat, seatVehicle, 0u);
            if (int16_t(seat) != -1)
            {
                // The order: {what to do, +4 with which vehicle, +8 (2 bytes) which seat, +10 (byte) at once, ..}
                SetToZero(order, 52);
                Store32(order, kGetIn);
                Store16(order + 8, seat);
                Store8(order + 10, 1);
                Store8(order + 11, 0);
                Store32(order + 4, Load32(seatVehicle));
                if (True(Call(ctx, base, object_submit_action, who, order)))
                    return;
            }
            vehicle = Load32(data + kNextVehicle);
        }
    };
    // The vehicles of the squad are loaded into the carrying ones
    for (uint32_t vehicle = Load32(Squad(ctx, squadHandle) + kSquadFirstVehicle); vehicle != kNone;)
    {
        const uint32_t data = Data(ctx, vehicle), size = Load8(TagData(Load32(data)) + kSize);
        TakeSeat(vehicle, size != 0 ? kLargeCargo : kSmallCargo, frame.Address(32));
        vehicle = Load32(data + kNextVehicle);
    }
    // Then the actors
    Call(ctx, base, squad_actor_iterator_new, search, squadHandle, 1u);
    while (const uint32_t member = Call(ctx, base, squad_actor_iterator_next, search))
    {
        const uint32_t unit = Load32(member + 20), data = Data(ctx, unit);
        // In what does it sit? Go up to the outermost one
        uint32_t outermost = Load32(data + kParent);
        if (outermost != kNone)
        {
            while (outermost != kNone && ((Load32(Data(ctx, outermost) + 4) >> 26) & 1) != 0)
                outermost = Load32(Data(ctx, outermost) + kParent);
            // A vehicle of another squad: it has to get out
            const uint32_t outer = Data(ctx, outermost);
            if (Load8(outer + kKind) == kVehicle && (Load32(outer + kItsSquad) & 0xFFFF) != (squadHandle & 0xFFFF))
                Call(ctx, base, unit_begin_plain_task, unit, actions::kVehicleExitImmediate);
        }
        if (Load32(data + kParent) == kNone)
            TakeSeat(Load32(member + 20), kAnySeat, frame.Address(96));
    }
    return 0;
})

// Gives how far an actor is from the places of a squad that is on its side.
//   In:  r3 squadHandle: the squad
//        r4 actorHandle: the actor
//        r5 who: and r6: only handed on
//   Out: f1 = how far, or a very large number
// (name unconfirmed)
H3_REPLACE_DOUBLE(8254E4F8, squad_get_distance_to_actor, {
    const uint32_t squadHandle = ctx.r3.u32, actorHandle = ctx.r4.u32, who = ctx.r5.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 80);
    constexpr uint32_t kZones = 924, kZoneSize = 64, kAreas = 56, kAreaSize = 108, kAllKinds = 7;
    double nearest = Real(kLargest);
    const uint32_t squad = Squad(ctx, squadHandle), actor = Actor(ctx, actorHandle);
    // Only squads that sleep, and only friends
    if ((Load16(squad + kSquadMarks) & kSleeps) == 0)
        return nearest;
    const uint32_t areEnemies = Call(ctx, base, teams_are_enemies, SignedShort(actor + 32), Signed8(Load8(squad + kSquadTeam)), who, 0u,
        TlsSlot(ctx, tls::kSquads));
    if (True(areEnemies))
        return nearest;
    // Go through the areas of the squad: {.., +4 (2 bytes) which area, .., +10 (2 bytes) in which zone of the map}
    const uint32_t search = frame.Address(0);
    Call(ctx, base, firing_places_begin, search, Signed16(squadHandle), kAllKinds, who, 0u, kNone);
    while (int16_t(Call(ctx, base, ai_group_iterator_next, search)) != -1)
    {
        const uint32_t zone = Load32(Load32(kScenario) + kZones) + Load16(search + 10) * kZoneSize;
        // {.., +36 its middle, .., +52 how far it reaches}
        const uint32_t area = Load32(zone + kAreas) + SignedShort(search + 4) * kAreaSize;
        Call(ctx, base, ai_point_distance_squared_to_position, area + 36, actor + 856);
        double distance = Single(Single(std::sqrt(ctx.f1.f64)) - Real(area + 52));
        // It is inside
        if (!(distance > Real(kZero)))
            distance = Real(kZero);
        if (distance < nearest)
            nearest = distance;
    }
    return nearest;
})

// Gives the next squad.
//   In:  r3 iterator: where the search stands: {+0 the squad, +4 .., +8 its handle, .., +16 its number}
//   Out: r3 = the squad, or 0
// (name unconfirmed)
H3_REPLACE_INT(8254E810, squad_iterator_next_2, {
    const uint32_t iterator = ctx.r3.u32;
    GuestFrame frame(ctx, base, 32);
    constexpr uint32_t kTable = 4, kHandle = 8, kNumber = 16;
    if (Load8(TlsSlot(ctx, tls::kAiGlobals) + 1) == 0)
        return 0;
    const uint32_t squad = Call(ctx, base, data_iterator_next, iterator + kTable);
    Store32(iterator, squad);
    // The number without the part of the handle that says how old it is
    Store32(iterator + kNumber, Load32(iterator + kHandle) & 0xFFFF);
    return squad;
})

// Makes room in the shared memory for the table with the squads.
//   In:  r3 owner: gets which piece, and which thread took it
//        r4 bytes: how many bytes
//        r5 name: the name of the piece
//   Out: r3 = where this thread sees it
// (name unconfirmed)
H3_REPLACE_INT(8254EA08, squads_share, {
    constexpr uint32_t kSquadsConnect = 0x8254A078;
    const uint32_t owner = ctx.r3.u32, bytes = ctx.r4.u32, name = ctx.r5.u32;
    GuestFrame frame(ctx, base, 32);
    return TakeStateTable(ctx, base, kSharedBlock, owner, name, bytes, tls::kSquads, kSquadsConnect);
})

// Makes room in the shared memory for the table with the groups of squads.
//   In:  r3 owner: gets which piece, and which thread took it
//        r4 bytes: how many bytes
//        r5 name: the name of the piece
//   Out: r3 = where this thread sees it
// (name unconfirmed)
H3_REPLACE_INT(8254EAC8, squad_groups_share, {
    constexpr uint32_t kTable324Connect = 0x8254A090;
    const uint32_t owner = ctx.r3.u32, bytes = ctx.r4.u32, name = ctx.r5.u32;
    GuestFrame frame(ctx, base, 32);
    return TakeStateTable(ctx, base, kSharedBlock, owner, name, bytes, tls::kSquadGroups, kTable324Connect);
})

// If an actor looks at an object that goes away, it looks in the usual direction instead.
//   In:  r3 lookTarget: where it looks: {what kind, object or direction, .., +16, +18}
//        r4 object: what goes away
// (name unconfirmed)
H3_REPLACE_INT(8254EB88, look_target_forget_object, {
    const uint32_t lookTarget = ctx.r3.u32, object = ctx.r4.u32;
    constexpr uint32_t kObject = 7;
    if (Load32(lookTarget) != kObject || Load32(lookTarget + 4) != object)
        return lookTarget;
    // Straight ahead, as when there is nothing to look at
    Store32(lookTarget, kNone);
    Store32(lookTarget + 4, Load32(kForwardX));
    Store32(lookTarget + 8, Load32(kForwardY));
    Store32(lookTarget + 12, Load32(kForwardZ));
    // It belongs to no part of the level
    Store16(lookTarget + 16, kNone);
    Store16(lookTarget + 18, kNone);
    return lookTarget;
})

// A dead body stands up again: if its character has another form, that one takes its place; otherwise it gets a weapon.
//   In:  r3 unit: the body
//   Out: r3 = 1 if another body took its place
// (name unconfirmed)
H3_REPLACE_INT(825505C0, unit_change_into_risen_form, {
    const uint32_t unit = ctx.r3.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 928);
    constexpr uint32_t kItsActor = 364, kWeaponInHand = 602, kWeapons = 608, kRises = 576, kRiseGesture = 72, kWeaponsOnly = 4;
    constexpr uint32_t kMostNear = 8, kRisesWith = 124;
    const uint32_t data = Data(ctx, unit), actorHandle = Load32(data + kItsActor);
    if (actorHandle == kNone)
        return 0;
    const uint32_t actor = Actor(ctx, actorHandle);
    uint32_t isOther = 0;
    if (const uint32_t character = Load32(actor + 92); character != kNone)
    {
        // Another body for the same actor?
        const uint32_t definition = TagData(character), formTag = Load32(definition + 32), wish = frame.Address(32);
        if (formTag != kNone && formTag != Load32(data))
        {
            // It is made where the old one lies, in the same posture: {.., +12 who made it, .., +28 the place, +40 forward, +52 up, ..}
            Store16(wish + 340, 0);
            Store8(wish + 347, 0);
            Call(ctx, base, object_description_begin, wish, Load32(definition + 32), kNone, 0u);
            Call(ctx, base, object_get_origin, unit, wish + 28);
            Call(ctx, base, object_get_orientation, unit, wish + 40, wish + 52);
            Store32(wish + 12, 0);
            Call(ctx, base, unit_keep_node_places, unit, wish);
            const uint32_t newUnit = Call(ctx, base, object_new, wish);
            if (newUnit != kNone)
            {
                // The actor goes over into the new body
                Call(ctx, base, unit_choose_voice, Load32(actor + 92), newUnit);
                Call(ctx, base, actor_give_equipment, Load32(actor + 92), newUnit, kNone, kNone, kNone, kNone);
                Call(ctx, base, actor_take_body, actorHandle, newUnit);
                Call(ctx, base, actor_make_gesture, actorHandle, kRiseGesture, 0u, 0u);
                // Nothing of the new body is hurt
                const uint32_t newData = Data(ctx, newUnit), health = newData + SignedShort(newData + 336);
                StoreFloat(health + 104, Real(kZero));
                Store16(health + 114, 0);
                StoreFloat(health + 108, Real(kZero));
                Call(ctx, base, object_wake, newUnit);
                Call(ctx, base, object_place_with_children, newUnit);
                if (True(Call(ctx, base, object_has_muffin, unit)))
                    Call(ctx, base, object_give_muffins_to, unit, newUnit);
                Call(ctx, base, object_delete, unit);
                isOther = 1;
            }
        }
    }
    // Has it a weapon in its hand?
    const uint32_t dataNow = Data(ctx, unit), hand = Signed8(Load8(dataNow + kWeaponInHand));
    if (hand == kNone || Load32(dataNow + kWeapons + hand * 4) == kNone)
    {
        // No: take the nearest one that lies around it, not farther away than 1
        const uint32_t near = frame.Address(0);
        ctx.f1.f64 = Real(kOne);
        const int32_t count = int16_t(Call(ctx, base, objects_find_near, 0u, kWeaponsOnly, actor + 880, actor + 844, 0u, near, kMostNear));
        double nearest = Real(kLargest);
        uint32_t weapon = kNone;
        for (int32_t i = 0; i < count; ++i)
        {
            const uint32_t found = Load32(near + uint32_t(i) * 4), place = Data(ctx, found) + 84;
            const double x = Single(Real(place) - Real(actor + 856)), y = Single(Real(place + 4) - Real(actor + 860));
            const double z = Single(Real(place + 8) - Real(actor + 864));
            const double distance = Single(std::sqrt(Single(y * y + Single(z * z + Single(x * x)))));
            if (distance < nearest)
            {
                nearest = distance;
                weapon = found;
            }
        }
        // None there: its character may have one that comes with it
        if (const uint32_t character = Load32(actor + 92); weapon == kNone && character != kNone)
            if (const uint32_t vitality = Call(ctx, base, character_get_vitality_properties, character); vitality != 0
                && Load32(vitality + kRisesWith) != kNone)
            {
                const uint32_t wish = frame.Address(432);
                Store16(wish + 340, 0);
                Store8(wish + 347, 0);
                Call(ctx, base, object_description_begin, wish, Load32(vitality + kRisesWith), unit, 0u);
                weapon = Call(ctx, base, object_new, wish);
            }
        if (weapon != kNone)
            Call(ctx, base, unit_give_weapon, unit, weapon, 1u);
    }
    Store8(data + kRises, 0);
    return isOther;
})

// Follows a way backward as long as an actor can go there straight, and gives the last such place.
//   In:  r3 path: the search for ways: {.., +12 where it began, .., +180 its nodes, 68 bytes each}
//        r4 from: from where
//        r5 sector: in which part of the map
//        r6 isStartAt: where to put whether it is the beginning of the way
//        r7 placeAt: where to put the place, 16 bytes
//   Out: r3 = 1 if there is a way
// (name unconfirmed)
H3_REPLACE_INT(825508C8, path_get_farthest_straight_place, {
    const uint32_t path = ctx.r3.u32, from = ctx.r4.u32, sector = ctx.r5.u32, isStartAt = ctx.r6.u32, placeAt = ctx.r7.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 144);
    // A step of the way: {.., +2 (2 bytes) the step before it, .., +8 in which part of the map, .., +24 the place, 16 bytes {.., +12 on which
    // ground}, ..}
    constexpr uint32_t kSteps = 180, kStepSize = 68, kBefore = 2, kSector = 8, kPlace = 24, kGround = 12, kBegin = 12;
    const uint32_t number = Call(ctx, base, path_node_find, path, sector);
    if (int16_t(number) == -1)
        return 0;
    const auto Step = [&](uint32_t which) { return path + kSteps + which * kStepSize; };
    const uint32_t direction = frame.Address(0), test = frame.Address(16);
    uint32_t step = Step(Signed16(number));
    for (uint32_t before = SignedShort(step + kBefore); before != kNone; before = SignedShort(step + kBefore))
    {
        const uint32_t place = Step(before) + kPlace;
        if (Load16(from + kGround) != Load16(place + kGround))
            break;
        // In which direction is it, and how far?
        const double x = Single(Real(place) - Real(from)), y = Single(Real(place + 4) - Real(from + 4)), z = Single(Real(place + 8) - Real(from + 8));
        StoreFloat(direction, x);
        StoreFloat(direction + 8, z);
        StoreFloat(direction + 4, y);
        double length = Single(std::sqrt(Single(y * y + Single(x * x + Single(z * z)))));
        if (std::fabs(length) < Real(kAlmostNo))
            length = Real(kZero);
        else
        {
            // Give the direction a length of 1
            const double factor = Single(Real(kOne) / length);
            StoreFloat(direction, Single(factor * x));
            StoreFloat(direction + 4, Single(factor * y));
            StoreFloat(direction + 8, Single(factor * z));
        }
        // Go on as long as nothing stands between
        ctx.f1.f64 = length;
        if (True(Call(ctx, base, ai_sector_path_test, from, sector, Load32(Step(before) + kSector), direction, 0u, 0u, test)))
            break;
        step = Step(SignedShort(step + kBefore));
    }
    const bool isStart = Load16(step + kBefore) == 0xFFFF;
    Store8(isStartAt, isStart ? 1 : 0);
    Copy(placeAt, isStart ? path + kBegin : step + kPlace, 16);
    return 1;
})

// Gives the direction in which a player moves whom an actor knows.
//   In:  r3 knownHandle: what the actor knows
//        r4 directionAt: 0, or where to put the direction
//   Out: r3 = 1 if the player moves clearly in one direction
// (name unconfirmed)
H3_REPLACE_INT(82552FE0, prop_get_player_direction, {
    const uint32_t knownHandle = ctx.r3.u32, directionAt = ctx.r4.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 32);
    constexpr uint32_t kPeople = 0x1003, kKind = 154, kPlayer = 380, kMoves = 32;  // people: living beings, vehicles and creatures
    // Is it a player?
    const uint32_t data = Data(ctx, Load32(Known(ctx, knownHandle) + kObject));
    if ((ShiftBit(Load8(data + kKind)) & kPeople) == 0 || Load32(data + kPlayer) == kNone)
        return 0;
    const uint32_t user = Call(ctx, base, user_record_find, Load32(data + kPlayer));
    if (user == 0)
        return 0;
    // In which direction do they move, and how clearly?
    const uint32_t direction = frame.Address(0);
    Copy(direction, user + kMoves, 12);
    Call(ctx, base, vector3d_normalize, direction);
    const uint32_t moves = ctx.f1.f64 > Real(kMovesClearly) ? 1u : 0u;
    if (directionAt != 0)
        Copy(directionAt, direction, 12);
    return moves;
})

// Makes room in the shared memory for the table with the targets.
//   In:  r3 owner: gets which piece, and which thread took it
//        r4 bytes: how many bytes
//        r5 name: the name of the piece
//   Out: r3 = where this thread sees it
// (name unconfirmed)
H3_REPLACE_INT(82553FA8, targets_share, {
    constexpr uint32_t kTargetsConnect = 0x82552D30;
    const uint32_t owner = ctx.r3.u32, bytes = ctx.r4.u32, name = ctx.r5.u32;
    GuestFrame frame(ctx, base, 32);
    return TakeStateTable(ctx, base, kSharedBlock, owner, name, bytes, tls::kProps, kTargetsConnect);
})

// Makes room in the shared memory for the table with what the actors know.
//   In:  r3 owner: gets which piece, and which thread took it
//        r4 bytes: how many bytes
//        r5 name: the name of the piece
//   Out: r3 = where this thread sees it
// (name unconfirmed)
H3_REPLACE_INT(82554068, known_things_share, {
    constexpr uint32_t kKnownThingsConnect = 0x82552D48;
    const uint32_t owner = ctx.r3.u32, bytes = ctx.r4.u32, name = ctx.r5.u32;
    GuestFrame frame(ctx, base, 32);
    return TakeStateTable(ctx, base, kSharedBlock, owner, name, bytes, tls::kPropReferences, kKnownThingsConnect);
})

// Makes room in the shared memory for the table with what the actors remember about their enemies.
//   In:  r3 owner: gets which piece, and which thread took it
//        r4 bytes: how many bytes
//        r5 name: the name of the piece
//   Out: r3 = where this thread sees it
// (name unconfirmed)
H3_REPLACE_INT(82554128, trackings_share, {
    constexpr uint32_t kTrackingsConnect = 0x82552D60;
    const uint32_t owner = ctx.r3.u32, bytes = ctx.r4.u32, name = ctx.r5.u32;
    GuestFrame frame(ctx, base, 32);
    return TakeStateTable(ctx, base, kSharedBlock, owner, name, bytes, tls::kTrackings, kTrackingsConnect);
})

// Makes room in the shared memory for the table with the groups in which actors fight.
//   In:  r3 owner: gets which piece, and which thread took it
//        r4 bytes: how many bytes
//        r5 name: the name of the piece
//   Out: r3 = where this thread sees it
// (name unconfirmed)
H3_REPLACE_INT(82558138, clumps_share, {
    constexpr uint32_t kClumpsConnect = 0x825541E8;
    const uint32_t owner = ctx.r3.u32, bytes = ctx.r4.u32, name = ctx.r5.u32;
    GuestFrame frame(ctx, base, 32);
    return TakeStateTable(ctx, base, kSharedBlock, owner, name, bytes, tls::kClumps, kClumpsConnect);
})

// Fills in the description of the behavior before a search, when the program starts.
//   Out: r3 = the description
// (name unconfirmed)
H3_REPLACE_INT(82558210, behavior_presearch_describe, {
    ppc::FlushModeOff flushModeOff(ctx);
    constexpr uint32_t kNumber = 46, kGroup = 1, kWho = 0x3FF01FFC, kWhoElse = 0xFFFFFFFE;  // for which kinds of characters, one bit each
    constexpr uint32_t kChildren = 0x8272EC48, kChildCount = 6;                              // the behaviors of which it chooses one
    constexpr uint32_t kFewest = 1, kMost = 10;                                              // so many can take part
    // Its functions, and at which place of the description each one belongs
    struct Part
    {
        uint32_t place, function;
    };
    constexpr Part kParts[] = {
        {16, 0x820CB250},  // how much does an actor want it? actor_cover_prop_search_state
        {20, 0x82539E68},  // does it go on? actor_pursuit_update
        {24, 0x825589A8},  // it begins: joint_behavior_start
        {28, 0x82558A98},  // it is over: joint_behavior_leave
        {40, 0x8253A378},  // somebody that it knows about is gone: state_target_release
        {56, 0x82558C28},  // ask others to join: joint_behavior_ask_others
        {68, 0x82558B38},  // what next? joint_decide
        // The same for what they do together
        {80, 0x82539B20},  // it begins: behavior_presearch_begin
        {84, 0x8253A2B8},  // somebody has left: actor_target_release
        {88, 0x8253A0C0},  // what next? actor_begin_plan_for_target
    };
    StoreFloat(kPresearchWay, Real(kLongestSearchWay));
    Store16(kPresearch, kNumber);
    Store16(kPresearch + 2, kGroup);
    Store32(kPresearch + 4, kWho);
    Store32(kPresearch + 8, kWhoElse);
    for (const auto& [place, function] : kParts)
        Store32(kPresearch + place, function);
    // Places for functions that it doesn't have
    for (const uint32_t place : {36u, 44u, 48u, 52u, 60u, 92u, 96u})
        Store32(kPresearch + place, 0);
    Store16(kPresearch + 32, kNone);
    Store8(kPresearch + 64, 1);
    Store16(kPresearch + 72, kChildCount);
    Store32(kPresearch + 76, kChildren);
    Store32(kPresearch + 100, 2);
    Store16(kPresearch + 104, kFewest);
    Store16(kPresearch + 106, kMost);
    return kPresearch;
})

// Calls the function with which a behavior asks other actors to join.
//   In:  r3 actorHandle: the actor
//        r4 state: the behavior's state: {which behavior, .., +36 what they do together}
//   Out: r3 = how many said yes
// (name unconfirmed)
H3_REPLACE_INT(82558C28, joint_behavior_ask_others, {
    const uint32_t actorHandle = ctx.r3.u32, state = ctx.r4.u32;
    const uint32_t value = Load32((Load32(kBehaviorTable + SignedShort(state) * 12)) + 84);
    if (value == 0)
        return actorHandle;
    return CallIndirect(ctx, base, value, actorHandle, state, TlsElement(ctx, tls::kJointStates, Load32(state + 36), 204));
})

// Notes an actor as invited to what others do together. There is room for ten.
//   In:  r4 actorHandle: whom
//        r5 jointHandle: what they do together
//        f1 weight: how good it fits
//   Out: r3 = 1 if it is possible
// (name unconfirmed)
H3_REPLACE_INT(82558DB0, joint_invite_actor, {
    const double weight = ctx.f1.f64;
    const uint32_t actorHandle = ctx.r4.u32, jointHandle = ctx.r5.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 32);
    // {.., +4 the members, 12 bytes each {who, .., +6 (2 bytes) 3 = invited, +8 how good they fit}, .., +132 1 = others can still join}
    constexpr uint32_t kMembers = 4, kMemberSize = 12, kMostMembers = 10, kInvited = 3;
    const uint32_t freePlace = Call(ctx, base, actor_get_free_reservation, actorHandle, kInvited), joint = TlsElement(ctx, tls::kJointStates,
        jointHandle, 204);
    // The actor can remember only a few invitations
    if (int16_t(freePlace) == -1 || Load32(joint + 132) != 1)
        return 0;
    for (uint32_t i = 0; i < kMostMembers; ++i)
        if (const uint32_t member = joint + kMembers + i * kMemberSize; Load32(member) == kNone)
        {
            StoreFloat(member + 8, weight);
            Store32(member, actorHandle);
            Store16(member + 6, kInvited);
            return 1;
        }
    return 0;
})

// Makes room in the shared memory for the table with what actors do together.
//   In:  r3 owner: gets which piece, and which thread took it
//        r4 bytes: how many bytes
//        r5 name: the name of the piece
//   Out: r3 = where this thread sees it
// (name unconfirmed)
H3_REPLACE_INT(825596A0, joints_share, {
    constexpr uint32_t kJointsConnect = 0x825581F8;
    const uint32_t owner = ctx.r3.u32, bytes = ctx.r4.u32, name = ctx.r5.u32;
    GuestFrame frame(ctx, base, 32);
    return TakeStateTable(ctx, base, kSharedBlock, owner, name, bytes, tls::kJointStates, kJointsConnect);
})

// Tells this thread where the table with the places to shoot from is that are made during the game.
//   In:  r3 the table
//   Out: r3 = the thread's place for it
// (name unconfirmed)
H3_REPLACE_INT(82559760, dynamic_firing_points_connect, {
    const uint32_t table = ctx.r3.u32;
    const uint32_t place = tls::kDynamicFiringPoints + Load32(ctx.r13.u32);
    Call(ctx, base, data_array_connect, place, table);
    return place;
})

// Makes room in the shared memory for the table with the places to shoot from that are made during the game.
//   In:  r3 owner: gets which piece, and which thread took it
//        r4 bytes: how many bytes
//        r5 name: the name of the piece
//   Out: r3 = where this thread sees it
// (name unconfirmed)
H3_REPLACE_INT(8255ABC0, dynamic_firing_points_share, {
    constexpr uint32_t kDynamicFiringPointsConnect = 0x82559760;
    const uint32_t owner = ctx.r3.u32, bytes = ctx.r4.u32, name = ctx.r5.u32;
    GuestFrame frame(ctx, base, 32);
    return TakeStateTable(ctx, base, kSharedBlock, owner, name, bytes, tls::kDynamicFiringPoints, kDynamicFiringPointsConnect);
})
