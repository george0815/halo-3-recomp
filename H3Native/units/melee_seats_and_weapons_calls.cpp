// Functions for characters: hitting with the weapon or the fist, getting into vehicles, weapons in the hand, and memory for lists of
// objects.
//
// They call other functions of the game or change its memory, in the same order as the original.
// H3Native/README.md explains how to read these functions; names are guesses.

#include "game/game_state_layout.h"
#include "game/state_pieces.h"
#include "objects/call_helpers.h"
#include "replace.h"
#include "types/motor_names.h"
#include "types/simulation_kinds.h"
#include "types/variables_levels.h"
#include "types/variables_program.h"
#include "types/string_names.h"

#include <bit>
#include <cmath>
#include <cstdint>

namespace names = h3::native::names;  // the game's own names for parts, animations and values

namespace simulation = h3::native::simulation;  // how this console works together with others

H3_GAME_FUNCTION(82081428, math_cosine);  // cos
H3_GAME_FUNCTION(82082070, csstrncpy);
H3_GAME_FUNCTION(8209A080, object_get_origin);
H3_GAME_FUNCTION(8209A590, unit_get_view);
H3_GAME_FUNCTION(8209A6A8, unit_get_eye_place);
H3_GAME_FUNCTION(8209B308, vector3d_normalize);
H3_GAME_FUNCTION(8209CB80, object_get_velocities);
H3_GAME_FUNCTION(8209FCB8, object_get_center_of_mass);
H3_GAME_FUNCTION(820A00B0, vector3d_angle_between);
H3_GAME_FUNCTION(820A0538, unit_does_action);
H3_GAME_FUNCTION(820A8988, object_changed);
H3_GAME_FUNCTION(820AC748, object_try_and_get_and_verify_type);
H3_GAME_FUNCTION(820AC7C0, datum_try_and_get);
H3_GAME_FUNCTION(820ADEF0, object_get_head_position);
H3_GAME_FUNCTION(820ADF48, object_get_aim_target_position);
H3_GAME_FUNCTION(820B5D30, unit_rider_in_seat);
H3_GAME_FUNCTION(820BAB88, cluster_reference_from_point);  // pvs_set_camera
H3_GAME_FUNCTION(820D84B0, unit_drop_weapon);
H3_GAME_FUNCTION(820D9170, unit_choose_seat_side);
H3_GAME_FUNCTION(820E2B70, object_set_velocities_and_wake);
H3_GAME_FUNCTION(820E2C20, object_wake);
H3_GAME_FUNCTION(820E8BF0, object_animation_graph_has_mode);
H3_GAME_FUNCTION(820EDFF8, object_submit_action);
H3_GAME_FUNCTION(820F4318, object_placement_data_initialize);
H3_GAME_FUNCTION(820F43C8, object_cause_damage);
H3_GAME_FUNCTION(820FC560, object_delete);
H3_GAME_FUNCTION(820FCF30, object_markers_get);
H3_GAME_FUNCTION(8210F7E8, unit_get_damage_owner);
H3_GAME_FUNCTION(82110A98, objects_detach);
H3_GAME_FUNCTION(821D6BB0, shared_buffer_clear_part);
H3_GAME_FUNCTION(8220D080, text_narrow_32);
H3_GAME_FUNCTION(8221A0C0, globals_get_grenade_type_from_equipment);
H3_GAME_FUNCTION(8222BF40, breakable_surface_give_damage);
H3_GAME_FUNCTION(82233D30, effect_start_at_hit);
H3_GAME_FUNCTION(82233E08, effect_start_at_object);
H3_GAME_FUNCTION(8223E4B8, damage_response_start_for_users);
H3_GAME_FUNCTION(822757A8, player_note_lost_vehicle);
H3_GAME_FUNCTION(82277930, game_mode_add_thing);
H3_GAME_FUNCTION(82317548, objects_pool_connect);
H3_GAME_FUNCTION(82318A80, object_move_and_tell);
H3_GAME_FUNCTION(82318F30, object_description_begin);
H3_GAME_FUNCTION(823195B0, object_new);
H3_GAME_FUNCTION(8231B998, object_detach);
H3_GAME_FUNCTION(8231BB18, object_set_hidden);
H3_GAME_FUNCTION(8231C7E0, object_try_and_get_2);
H3_GAME_FUNCTION(82323F00, unit_reaches_seat);
H3_GAME_FUNCTION(82325000, unit_is_at_seat_place);
H3_GAME_FUNCTION(82325260, unit_may_enter_seat);
H3_GAME_FUNCTION(82327BB0, unit_find_driver_and_gunner);
H3_GAME_FUNCTION(82328908, unit_give_weapon);
H3_GAME_FUNCTION(8232A180, unit_drop_carried_weapon);
H3_GAME_FUNCTION(8232A6B0, unit_action_counter_advance);
H3_GAME_FUNCTION(8232A728, unit_set_weapon);
H3_GAME_FUNCTION(8232A940, unit_show_melee_hit);
H3_GAME_FUNCTION(8232B010, unit_get_melee_damage);
H3_GAME_FUNCTION(8232B890, player_set_least_wait);
H3_GAME_FUNCTION(8232B900, unit_melee);
H3_GAME_FUNCTION(8232C7B0, unit_give_melee_damage);
H3_GAME_FUNCTION(8232D620, weapon_apply_ammunition_from_network);
H3_GAME_FUNCTION(8232E920, vehicle_list_seats);
H3_GAME_FUNCTION(8232FD70, early_movers_add_to_buffer);
H3_GAME_FUNCTION(8233E620, motor_submit_task);
H3_GAME_FUNCTION(82351508, unit_take_into_hand);
H3_GAME_FUNCTION(82355A60, motor_stop_slots);
H3_GAME_FUNCTION(82357610, unit_start_and_keep_movement);
H3_GAME_FUNCTION(82358AE8, device_set_position_immediate);
H3_GAME_FUNCTION(8235A378, player_begin_aim_effect);
H3_GAME_FUNCTION(8235CE28, item_take_in_hand);
H3_GAME_FUNCTION(8236D508, unit_state_change);
H3_GAME_FUNCTION(823AB838, player_tell_picked_up_grenade);
H3_GAME_FUNCTION(823ABD38, melee_tell_clash);
H3_GAME_FUNCTION(824F8E28, actor_gives_seat_to_player);
H3_GAME_FUNCTION(8258E090, memory_copy);
H3_GAME_FUNCTION(8258E5C0, memory_fill);  // memset

namespace
{
    using namespace h3::native::objects::call_helpers;
    using namespace h3::native::game::state_pieces;
    namespace actions = h3::native::actions;
    namespace motor_tasks = h3::native::motor_tasks;
    using namespace h3::native::vars;
    namespace objects = h3::native::objects;
    namespace tls = h3::native::game::tls;  // the list of each thread: where the parts of the game's state are
    namespace ppc = h3::native::cseries::ppc;
    using h3::native::Call;
    using h3::native::GuestFrame;
    using objects::Load16;
    using objects::Load32;
    using objects::Load8;
    using objects::ShiftBit;
    using objects::Single;
    using objects::TlsSlot;

    // Where the addresses of some of the game's tables are in the thread's list

    // Places in the game's memory
    constexpr uint32_t kNoText = 0x820009C0;  // an empty text
    constexpr uint32_t kPushSpeed = 0x82022514;  // 0.6 (how fast a character is pushed out)
    constexpr uint32_t kInFront = 0x820226CC;  // 0.7: the cosine of about 45 degrees
    constexpr uint32_t kStepUp = 0x82022838;  // 0.05 (how far to go up at each try)
    constexpr uint32_t kSixteen = 0x82022BA0;  // 16 (a speed of 4, multiplied with itself)
    constexpr uint32_t kAlmostNothing2 = 0x8202490C;  // 0.0001
    constexpr uint32_t kHalfTurn = 0x82024F00;  // 3.14159: half a turn
    constexpr uint32_t kOneAndHalf = 0x82026484;  // 1.5
    constexpr uint32_t kNobody = 0x82029720;  // a description of who has done something: nobody
    constexpr uint32_t kFour = 0x8202A1A4;  // 4 (a speed)
    constexpr uint32_t kMeleePush = 0x8202A254;  // 1.6 (how much speed a hit adds)
    constexpr uint32_t kUp = 0x8203AAE4;  // a direction: up
    constexpr uint32_t kNoneText = 0x8203BD3C;  // the text "none"
    constexpr uint32_t kUnknownText = 0x8203C3D0;  // the text "unknown"
    constexpr uint32_t kSuicideText = 0x82042B88;  // the text "suicide"
    constexpr uint32_t kEarlyMoversName = 0x82042BC0;  // the text "object early movers"
    constexpr uint32_t kEarlyMoversPart = 0x8279DAD4;  // the part of memory for the early movers
}

// Takes a piece of the game state for the memory in which the objects lie.
//   In:  r3 owner: gets which piece, and which thread took it
//        r4 bytes: how many bytes
//        r5 name: the name of the piece
//   Out: r3 = where this thread sees it
H3_REPLACE_INT(82320E10, objects_pool_allocate, {
    constexpr uint32_t kObjectsPoolConnect = 0x82317548;
    const uint32_t owner = ctx.r3.u32, bytes = ctx.r4.u32, name = ctx.r5.u32;
    GuestFrame frame(ctx, base, 64);
    const uint32_t piece = Call(ctx, base, shared_buffer_add_part, kGameBlock.pieces, name, kNoSecondName, bytes, 0u, kObjectsPoolConnect, 0u, 0u);
    Call(ctx, base, objects_pool_connect, PlaceOfPiece(ctx, kGameBlock, piece));
    NotePiece(ctx, owner, piece);
    return PlaceOfPiece(ctx, kGameBlock, piece);
})

// Gives the memory in which the objects lie back.
//   In:  r3 the part: +4 its number
//   Out: r3 = what the called function leaves
H3_REPLACE_INT(82320EA8, objects_pool_free, {
    const uint32_t part = ctx.r3.u32;
    GuestFrame frame(ctx, base, 16);
    Call(ctx, base, objects_pool_connect, 0u);
    return Call(ctx, base, shared_buffer_clear_part, 3u, Load32(part + 4));
})

// Asks for memory for the third table of solid objects, in the block with the game's state.
//   In:  r3 owner: gets which piece, and which thread took it
//        r4 bytes: how many bytes
//        r5 name: the name of the piece
//   Out: r3 = where this thread sees it
H3_REPLACE_INT(82320EE8, solid_marks_allocate, {
    constexpr uint32_t kGameStateSetTls20 = 0x82317648;
    const uint32_t owner = ctx.r3.u32, bytes = ctx.r4.u32, name = ctx.r5.u32;
    GuestFrame frame(ctx, base, 32);
    return TakeStatePiece(ctx, base, kGameBlock, owner, name, kNoSecondName, bytes, tls::kCollideableClusterFirst, kGameStateSetTls20);
})

// Gives the memory for the third table of solid objects back.
//   In:  r3 the part: +4 its number
//   Out: r3 = what the called function leaves
H3_REPLACE_INT(82320FA0, solid_marks_free, {
    const uint32_t part = ctx.r3.u32;
    Store32(tls::kCollideableClusterFirst + Load32(ctx.r13.u32), 0);
    return Call(ctx, base, shared_buffer_clear_part, 3u, Load32(part + 4));
})

// Asks for memory for the table that tells which solid objects are in a part of the level.
//   In:  r3 owner: gets which piece, and which thread took it
//        r4 bytes: how many bytes
//        r5 name: the name of the piece
//   Out: r3 = where this thread sees it
H3_REPLACE_INT(82320FC8, cluster_solids_allocate, {
    constexpr uint32_t kGameStateConnectClusterCollideableObjectReference = 0x82317660;
    const uint32_t owner = ctx.r3.u32, bytes = ctx.r4.u32, name = ctx.r5.u32;
    GuestFrame frame(ctx, base, 32);
    return TakeStateTable(ctx, base, kGameBlock, owner, name, bytes, tls::kClusterCollideables, kGameStateConnectClusterCollideableObjectReference);
})

// Gives the memory back for the table of which solid objects are in a part of the level.
//   In:  r3 the part: +4 its number
//   Out: r3 = what the called function leaves
H3_REPLACE_INT(82321068, cluster_solids_free, {
    const uint32_t part = ctx.r3.u32;
    Store32(tls::kClusterCollideables + Load32(ctx.r13.u32), 0);
    return Call(ctx, base, shared_buffer_clear_part, 3u, Load32(part + 4));
})

// Asks for memory for the table that tells in which parts of the level a solid object is.
//   In:  r3 owner: gets which piece, and which thread took it
//        r4 bytes: how many bytes
//        r5 name: the name of the piece
//   Out: r3 = where this thread sees it
H3_REPLACE_INT(82321088, solid_clusters_allocate, {
    constexpr uint32_t kGameStateConnectCollideableObjectClusterReference = 0x82317678;
    const uint32_t owner = ctx.r3.u32, bytes = ctx.r4.u32, name = ctx.r5.u32;
    GuestFrame frame(ctx, base, 32);
    return TakeStateTable(ctx, base, kGameBlock, owner, name, bytes, tls::kCollideableClusters, kGameStateConnectCollideableObjectClusterReference);
})

// Gives the memory back for the table of in which parts of the level a solid object is.
//   In:  r3 the part: +4 its number
//   Out: r3 = what the called function leaves
H3_REPLACE_INT(82321130, solid_clusters_free, {
    const uint32_t part = ctx.r3.u32;
    Store32(tls::kCollideableClusters + Load32(ctx.r13.u32), 0);
    return Call(ctx, base, shared_buffer_clear_part, 3u, Load32(part + 4));
})

// Asks for memory for the third table of objects that are not solid, in the block with the game's state.
//   In:  r3 owner: gets which piece, and which thread took it
//        r4 bytes: how many bytes
//        r5 name: the name of the piece
//   Out: r3 = where this thread sees it
H3_REPLACE_INT(82321158, loose_marks_allocate, {
    constexpr uint32_t kGameStateSetTls32 = 0x82317690;
    const uint32_t owner = ctx.r3.u32, bytes = ctx.r4.u32, name = ctx.r5.u32;
    GuestFrame frame(ctx, base, 32);
    return TakeStatePiece(ctx, base, kGameBlock, owner, name, kNoSecondName, bytes, tls::kNoncollideableClusterFirst, kGameStateSetTls32);
})

// Gives the memory for the third table of objects that are not solid back.
//   In:  r3 the part: +4 its number
//   Out: r3 = what the called function leaves
H3_REPLACE_INT(82321210, loose_marks_free, {
    const uint32_t part = ctx.r3.u32;
    Store32(tls::kNoncollideableClusterFirst + Load32(ctx.r13.u32), 0);
    return Call(ctx, base, shared_buffer_clear_part, 3u, Load32(part + 4));
})

// Asks for memory for the table that tells which not solid objects are in a part of the level.
//   In:  r3 owner: gets which piece, and which thread took it
//        r4 bytes: how many bytes
//        r5 name: the name of the piece
//   Out: r3 = where this thread sees it
H3_REPLACE_INT(82321238, cluster_loose_allocate, {
    constexpr uint32_t kGameStateConnectClusterNoncollideableObjectReference = 0x823176A8;
    const uint32_t owner = ctx.r3.u32, bytes = ctx.r4.u32, name = ctx.r5.u32;
    GuestFrame frame(ctx, base, 32);
    return TakeStateTable(ctx, base, kGameBlock, owner, name, bytes, tls::kClusterNoncollideables,
        kGameStateConnectClusterNoncollideableObjectReference);
})

// Gives the memory back for the table of which not solid objects are in a part of the level.
//   In:  r3 the part: +4 its number
//   Out: r3 = what the called function leaves
H3_REPLACE_INT(823212D8, cluster_loose_free, {
    const uint32_t part = ctx.r3.u32;
    Store32(tls::kClusterNoncollideables + Load32(ctx.r13.u32), 0);
    return Call(ctx, base, shared_buffer_clear_part, 3u, Load32(part + 4));
})

// Asks for memory for the table that tells in which parts of the level a not solid object is.
//   In:  r3 owner: gets which piece, and which thread took it
//        r4 bytes: how many bytes
//        r5 name: the name of the piece
//   Out: r3 = where this thread sees it
H3_REPLACE_INT(823212F8, loose_clusters_allocate, {
    constexpr uint32_t kGameStateConnectNoncollideableObjectClusterReference = 0x823176C0;
    const uint32_t owner = ctx.r3.u32, bytes = ctx.r4.u32, name = ctx.r5.u32;
    GuestFrame frame(ctx, base, 32);
    return TakeStateTable(ctx, base, kGameBlock, owner, name, bytes, tls::kNoncollideableClusters,
        kGameStateConnectNoncollideableObjectClusterReference);
})

// Gives the memory back for the table of in which parts of the level a not solid object is.
//   In:  r3 the part: +4 its number
//   Out: r3 = what the called function leaves
H3_REPLACE_INT(823213A0, loose_clusters_free, {
    const uint32_t part = ctx.r3.u32;
    Store32(tls::kNoncollideableClusters + Load32(ctx.r13.u32), 0);
    return Call(ctx, base, shared_buffer_clear_part, 3u, Load32(part + 4));
})

// After damage: for some time, the character's shield and health don't come back.
//   In:  r3 unit: the character {+154 its kind, +244 how much shield it has at most, +252 its shield, +684 how far each part of the body has
//        recovered, +874 (2 bytes) how long the health waits, +876 (2 bytes) the shield}
//        r4 hasLostShield: 1 if the shield has just broken
//   Out: r3 = a leftover
H3_REPLACE_INT(823216E8, unit_begin_recovery_wait, {
    const uint32_t unit = ctx.r3.u32, hasLostShield = ctx.r4.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 96);
    constexpr uint32_t kVehicle = 1, kWaitHasChanged = 0x10000;
    const uint32_t data = Data(ctx, unit), definition = TagData(Load32(data));
    // The game's globals tag has facts about players
    const uint32_t globals = Load32(kGameGlobalsTag), playerFacts = globals != 0 && Load32(globals + 432) == 1 ? Load32(globals + 436) : 0;
    // Seconds of the tag times steps per second, plus a half to round to the nearest
    const double half = Real(kHalf), zero = Real(kZero);
    const uint32_t stepsPerSecond = SignedShort(TlsSlot(ctx, kGameTime) + 4);
    const auto StepsOf = [&](uint32_t secondsAt) { return ToWhole(Single(Real(secondsAt) * ToReal(stepsPerSecond) + half)); };
    Store64(frame.Address(24), uint64_t(int64_t(int32_t(stepsPerSecond))));
    const uint32_t waitSteps = StepsOf(definition + 684);
    // A broken shield has a time of its own
    if (playerFacts != 0 && Real(data + 244) != zero && Real(data + 252) == zero && True(hasLostShield))
    {
        const uint32_t shieldSteps = StepsOf(playerFacts + 68);
        Store32(frame.Address(16), shieldSteps);
        Store16(data + 876, shieldSteps);
    }
    Store32(frame.Address(24), waitSteps);
    if (int32_t(waitSteps) <= 0)
        return unit;
    // The time until the health comes back. Vehicles tell the other consoles
    const uint32_t waitBefore = SignedShort(data + 874);
    Store16(data + 874, waitSteps);
    if (Load8(data + 154) == kVehicle)
        Call(ctx, base, object_changed, unit, kWaitHasChanged);
    // No part of the body has begun to recover
    for (uint32_t part = 0; int32_t(part) < int32_t(Load32(definition + 648)); ++part)
        StoreFloat(data + 684 + part * 4, zero);
    // It wasn't waiting already: show the effect for it once
    const uint32_t effect = Load32(definition + 700);
    if (waitBefore == 0 && effect != kNone)
    {
        Store32(frame.Address(24), effect);
        Store32(frame.Address(4), 1);
        ctx.f1.f64 = zero;
        ctx.f2.f64 = zero;
        Call(ctx, base, effect_start_at_object, effect, kNobody, 0u, unit);
    }
    return Call(ctx, base, object_wake, unit);
})

// Says whether a character is close enough to one of the places from where a seat can be entered.
//   In:  r3 unit: the character
//        r4 the vehicle
//        r5 the seat
//   Out: r3 = 1 or 0
H3_REPLACE_INT(82323F00, unit_reaches_seat, {
    const uint32_t unit = ctx.r3.u32, vehicle = ctx.r4.u32, seat = ctx.r5.u32;
    GuestFrame frame(ctx, base, 512);
    constexpr uint32_t kSeatBytes = 228, kMostPlaces = 4, kPlaceBytes = 112;
    // +12 of a seat in the tag is the name of the places from where one gets in
    const uint32_t places = frame.Address(0), seats = Load32(TagData(Load32(Data(ctx, vehicle))) + 676);
    const uint32_t count = Call(ctx, base, object_markers_get, vehicle, Load32(seats + Signed16(seat) * kSeatBytes + 12), places,
        uint32_t(kMostPlaces), 0u);
    for (uint32_t i = 0; int32_t(i) < int16_t(count); ++i)
    {
        // {.., +60 its direction, .., +96 where it is}
        const uint32_t place = places + i * kPlaceBytes;
        if (True(Call(ctx, base, unit_is_at_seat_place, unit, vehicle, seat, place + 96, place + 60)))
            return 1;
    }
    return 0;
})

// Looks for the best seat that a character can get into: of a vehicle and everything that is attached to it. What can be done with a seat
// counts most, then how near it is. The best one so far comes in and goes out through the five addresses, so that several vehicles can be
// asked one after the other.
//   In:  r3 unit: the character
//        r4 the vehicle
//        r5 bestVehicleAt: gets the vehicle with the best seat
//        r6 bestSeatAt: gets the seat (2 bytes; NONE before the first one)
//        r7 bestKindAt: gets what can be done with it, see Kind (2 bytes)
//        r8 bestDistanceAt: gets how far it is
//        r9 isMainAt: gets 1 if it is the driver's seat (1 byte)
//   Out: r3 = a leftover
H3_REPLACE_INT(82324C20, unit_find_best_seat, {
    // What can be done with a seat, the best last: a friend who sits there can be asked to leave, the rules of the match forbid it,
    // it is free, or somebody can be thrown out from there
    enum Kind : int32_t { kNothing = 0, kAskFriend = 1, kForbidden = 2, kEnter = 3, kThrowOut = 4 };
    enum SeatBits : uint32_t { kIsDriversSeat = 1 << 2, kOnlyWithDriver = 1 << 9 };
    constexpr uint32_t kPlayer = 380, kDriver = 664;                    // in the data of a character or vehicle
    constexpr uint32_t kVehicleBits = 372, kNotForPlayers = 1 << 12;
    constexpr uint32_t kMostSeats = 64, kSeatSize = 12, kNoSeat = 0xFFFF;
    const uint32_t unit = ctx.r3.u32, vehicle = ctx.r4.u32;
    const uint32_t bestVehicleAt = ctx.r5.u32, bestSeatAt = ctx.r6.u32, bestKindAt = ctx.r7.u32, bestDistanceAt = ctx.r8.u32;
    const uint32_t isMainAt = ctx.r9.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 1008);
    // The first two places are used twice: for the number of seats, and then for two answers about each seat
    const uint32_t countAt = frame.Address(0), isForbiddenAt = frame.Address(0), throwsOutAt = frame.Address(2);
    const uint32_t riderAt = frame.Address(4), countKeptAt = frame.Address(8);
    const uint32_t seatPlace = frame.Address(16), wayPlace = frame.Address(32);
    const uint32_t seats = frame.Address(48);  // 12 bytes for each: {the vehicle, +4 (2 bytes) which seat, +8 what its tag says about it}
    const uint32_t data = Data(ctx, unit), vehicleData = Data(ctx, vehicle);
    Store16(countAt, 0);
    Call(ctx, base, vehicle_list_seats, vehicle, seats, countAt, kMostSeats, 0u);
    if (Load32(data + kPlayer) != kNone && (Load32(vehicleData + kVehicleBits) & kNotForPlayers) != 0)
        return ctx.r3.u32;

    // How long a way is. (The order in which the three parts are added decides about its last digit)
    auto length = [](double a, double b, double c) { return Single(std::sqrt(Single(c * c + Single(b * b + Single(a * a))))); };

    Store32(countKeptAt, SignedShort(countAt));
    for (int32_t i = 0; i < int32_t(Load32(countKeptAt)); ++i)
    {
        const uint32_t entry = seats + uint32_t(i) * kSeatSize;
        const uint32_t seatVehicle = Load32(entry), seat = Load16(entry + 4), definition = Load32(entry + 8);
        const uint32_t seatVehicleData = Data(ctx, seatVehicle);
        // +4 is the posture in the seat. Without one nobody can sit there
        if (Load32(definition + 4) == kNone || !True(Call(ctx, base, unit_reaches_seat, unit, seatVehicle, seat)))
            continue;

        // What can be done with this seat?
        Store8(throwsOutAt, 0);
        Store8(isForbiddenAt, 0);
        Store32(riderAt, kNone);
        int32_t kind = kNothing;
        if (True(Call(ctx, base, unit_may_enter_seat, unit, seatVehicle, seat, riderAt, throwsOutAt, isForbiddenAt)))
            kind = Load8(throwsOutAt) != 0 ? kThrowOut : kEnter;
        else if (Load8(isForbiddenAt) == 0)
        {
            if (const uint32_t rider = Load32(riderAt); rider != kNone)
            {
                // Somebody sits there. If the computer moves them and they are a friend, they make room for a player
                const uint32_t actor = Load32(Data(ctx, rider) + 364);
                if (actor != kNone && True(Call(ctx, base, actor_gives_seat_to_player, actor, unit, 0u)))
                    kind = kAskFriend;
            }
        }
        else
            kind = kForbidden;
        // To get in, the character needs animations for this posture. Some seats can only be used while somebody drives
        if (kind > kAskFriend
            && (((Load32(definition) & kOnlyWithDriver) != 0 && Load32(seatVehicleData + kDriver) == kNone)
                || !True(Call(ctx, base, object_animation_graph_has_mode, unit, Load32(definition + 4)))))
            kind = kNothing;
        if (kind <= kNothing)
            continue;

        // How far is it? The nearer one of two counts: the place from which one gets in on this side (if there is one), and the seat itself
        const uint32_t seatBits = Load32(definition);
        double distance = Real(kLargest);
        if (Call(ctx, base, unit_choose_seat_side, unit, seatVehicle, seat, seatPlace, wayPlace) != kNone)
        {
            distance = length(Single(Real(data + 32) - Real(wayPlace)), Single(Real(data + 40) - Real(wayPlace + 8)),
                Single(Real(data + 36) - Real(wayPlace + 4)));
        }
        const double toSeat = length(Single(Real(data + 36) - Real(seatPlace + 4)), Single(Real(data + 40) - Real(seatPlace + 8)),
            Single(Real(data + 32) - Real(seatPlace)));
        if (distance > toSeat)
            distance = toSeat;

        // Is it better than the best one so far? When that is the driver's seat, all others count as half as far again
        const bool isDriversSeat = (seatBits & kIsDriversSeat) != 0;
        const double factor = Load8(isMainAt) != 0 && !isDriversSeat ? Real(kOneAndHalf) : Real(kOne);
        if (Load16(bestSeatAt) != kNoSeat && kind <= Short(bestKindAt) && !(Single(distance * factor) < Real(bestDistanceAt)))
            continue;
        StoreFloat(bestDistanceAt, distance);
        Store32(bestVehicleAt, seatVehicle);
        Store16(bestSeatAt, seat);
        Store16(bestKindAt, uint32_t(kind));
        Store8(isMainAt, isDriversSeat);
    }
    return ctx.r3.u32;
})

// Says whether a character can get into a seat from a place: it must be near, look to it, come from the right side, and not be too fast.
//   In:  r3 unit: the character
//        r4 the vehicle
//        r5 seat: the seat {.., +204 the distance, +208 and +212 the angles, +216 the speed}
//        r6 place: the place (three numbers)
//        r7 direction: the direction of the place
//   Out: r3 = 1 or 0
H3_REPLACE_INT(82325000, unit_is_at_seat_place, {
    const uint32_t unit = ctx.r3.u32, vehicle = ctx.r4.u32, seat = ctx.r5.u32, place = ctx.r6.u32, direction = ctx.r7.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 128);
    const uint32_t data = Data(ctx, vehicle);
    const uint32_t unitData = Data(ctx, unit);
    const uint32_t vehicleTag = Load32(data);
    const uint32_t definition = TagData(vehicleTag);
    const uint32_t seats = Load32(definition + 676);
    Call(ctx, base, unit_get_eye_place, unit, frame.Address(16));
    const double eyeY = Real(frame.Address(20));
    const double placeY = Real(place + 4);
    // From the eyes to the place
    StoreFloat(frame.Address(0), Single(Real(place) - Real(frame.Address(16))));
    StoreFloat(frame.Address(4), Single(placeY - eyeY));
    StoreFloat(frame.Address(8), Single(Real(place + 8) - Real(frame.Address(24))));
    Call(ctx, base, vector3d_normalize, frame.Address(0));
    const double distance = ctx.f1.f64;
    const uint32_t seatOffset = Signed16(seat) * 228;
    const uint32_t seatDefinition = seats + seatOffset;
    // Near enough?
    if (distance < Real(seatDefinition + 204))
    {
        // By how much would the character have to turn?
        Call(ctx, base, vector3d_angle_between, unitData + 424, frame.Address(0));
        const double lookAngle = ctx.f1.f64;
        Call(ctx, base, vector3d_angle_between, direction, frame.Address(0));
        const double sideAngle = ctx.f1.f64;
        // Both angles must be small enough: how far it looks away from the place, and from which side it comes
        if (!(lookAngle > Real(seatDefinition + 212)) && !(Single(Real(kHalfTurn) - sideAngle) > Real(seatDefinition + 208)))
        {
            // How fast do both move against each other? It mustn't be too fast
            Call(ctx, base, object_get_velocities, unit, frame.Address(0), 0u);
            Call(ctx, base, object_get_velocities, vehicle, frame.Address(32), 0u);
            const double vehicleZ = Real(frame.Address(40));
            const double unitZ = Real(frame.Address(8));
            const double vehicleY = Real(frame.Address(36));
            const double unitY = Real(frame.Address(4));
            const double vehicleX = Real(frame.Address(32));
            const double unitX = Real(frame.Address(0));
            const double dx = Single(unitX - vehicleX);
            const double dz = Single(unitZ - vehicleZ);
            const double dy = Single(unitY - vehicleY);
            if (!(Single(std::sqrt(Single(dx * dx + Single(dz * dz + Single(dy * dy))))) > Real(seatDefinition + 216)))
                return 1;
        }
    }
    return 0;
})

// Gives the other character that this one has noticed, if it has done so completely (the number at 544 has reached 1).
//   In:  r3 unit: the character
//   Out: r3 = the other one, or kNone
// (name unconfirmed)
H3_REPLACE_INT(82327258, unit_get_fully_noticed_unit, {
    const uint32_t unit = ctx.r3.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 16);
    const uint32_t data = Data(ctx, unit);
    if (Real(data + 544) < Real(kOne))
        return kNone;
    const uint32_t other = Load32(data + 536);
    // 4099 has one bit for each kind of object that is meant: characters (1), vehicles (2), and the Scarab (4096)
    const uint32_t otherData = Call(ctx, base, object_try_and_get_2, other, 4099u);
    if (otherData != 0)
        return other;
    return kNone;
})

// Says whether a point lies within an angle around the direction in which a character looks.
//   In:  r3 unit: the character
//        r4 point: the point (three numbers)
//        f1 the angle
//   Out: r3 = 1 or 0
H3_REPLACE_INT(82327738, unit_looks_at_point, {
    const double angle = ctx.f1.f64;
    const uint32_t unit = ctx.r3.u32, point = ctx.r4.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 96);
    if (unit != kNone)
    {
        const uint32_t data = Data(ctx, unit);
        // +380 is the player. A player looks where the camera looks
        if (Load32(data + 380) == kNone)
        {
            const uint32_t headPlace = frame.Address(32);
            Call(ctx, base, object_get_head_position, unit, headPlace);
            // Others look from their head in the direction at +460
            Store32(frame.Address(16), Load32(data + 460));
            const uint32_t lookZ = Load32(data + 468);
            Store32(frame.Address(20), Load32(data + 464));
            Store32(frame.Address(24), lookZ);
        }
        else
        {
            const uint32_t eyePlace = frame.Address(32);
            Call(ctx, base, unit_get_view, unit, eyePlace, frame.Address(16));
        }
        const double eyeY = Real(frame.Address(36));
        const double pointY = Real(point + 4);
        // From the eyes to the point, made 1 long
        StoreFloat(frame.Address(0), Single(Real(point) - Real(frame.Address(32))));
        StoreFloat(frame.Address(4), Single(pointY - eyeY));
        StoreFloat(frame.Address(8), Single(Real(point + 8) - Real(frame.Address(40))));
        Call(ctx, base, vector3d_normalize, frame.Address(0));
        // The product of two directions is the cosine of the angle between them. Larger means that the angle is smaller
        const double dy = Real(frame.Address(4));
        const double lookY = Real(frame.Address(20));
        const double dz = Real(frame.Address(8));
        const double lookZNumber = Real(frame.Address(24));
        const double dx = Real(frame.Address(0));
        const double lookX = Real(frame.Address(16));
        ctx.f1.f64 = angle;
        Call(ctx, base, math_cosine);
        const double cosine = ctx.f1.f64;
        return !(Single(dx * lookX + Single(lookZNumber * dz + Single(lookY * dy))) > Single(cosine)) ? 0u : 1u;
    }
    return 0;
})

// Says whether a character plays the animation of a dead body in the air ("airborne_dead") or of its landing ("landing_dead").
//   In:  r3 unit: the character
//   Out: r3 = 1 or 0
// (name unconfirmed)
H3_REPLACE_INT(82327838, unit_plays_animation_79_or_80, {
    const uint32_t unit = ctx.r3.u32;
    const uint32_t data = Data(ctx, unit);
    const uint32_t animationOffset = SignedShort(data + 336);
    const uint32_t part = animationOffset + data;
    // Bit 6: the whole body plays one animation, whose name is at +144
    if (((uint32_t(Load16(part + 128)) >> 6) & 1) == 0)
        return 0;
    const uint32_t animation = Load32(part + 144);
    if (animation == 79)
        return 1;
    if (animation == 80)
        return 1;
    return 0;
})

// Makes a character leave the vehicle, or the thing to which it is attached. Without a seat it is taken off and pushed away.
//   In:  r3 unit: the character
//   Out: r3 = a leftover
H3_REPLACE_INT(823278A0, unit_leave_parent_by_force, {
    const uint32_t unit = ctx.r3.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 192);
    const uint32_t data = Data(ctx, unit);
    const uint32_t parent = Load32(data + 16);
    uint32_t left = parent;
    if (parent != kNone)
    {
        // It sits in a seat: just ask it to get out
        if (Load16(data + 582) != 0xFFFF)
        {
            // The task "biped vehicle exit" (32): {(byte) 1, (byte) smoothly, +4 which one, +8 how important, +12 four marks}
            Store32(frame.Address(72), kNone);
            Store8(frame.Address(76), 0);
            Store8(frame.Address(78), 0);
            Store8(frame.Address(79), 0);
            Store32(frame.Address(68), motor_tasks::kPostureExit);
            Store8(frame.Address(77), 1);
            Store8(frame.Address(64), 1);
            Store8(frame.Address(65), 1);
            return Call(ctx, base, motor_submit_task, unit, frame.Address(64));
        }
        // The direction away from the parent
        Call(ctx, base, object_get_origin, parent, frame.Address(24));
        Call(ctx, base, object_get_origin, unit, frame.Address(40));
        StoreFloat(frame.Address(8), Single(Real(frame.Address(40)) - Real(frame.Address(24))));
        StoreFloat(frame.Address(12), Single(Real(frame.Address(44)) - Real(frame.Address(28))));
        StoreFloat(frame.Address(16), Single(Real(frame.Address(48)) - Real(frame.Address(32))));
        Call(ctx, base, vector3d_normalize, frame.Address(8));
        const double distance = ctx.f1.f64;
        // Both at the same place: use the forward direction
        // Both are at the same place, so there is no way between them: use the character's front
        if (distance == Real(kZero))
        {
            Store32(frame.Address(8), Load32(data + 96));
            const uint32_t z = Load32(data + 104);
            Store32(frame.Address(12), Load32(data + 100));
            Store32(frame.Address(16), z);
        }
        const double pushSpeed = Real(kPushSpeed);
        const double directionX = Real(frame.Address(8));
        const double directionY = Real(frame.Address(12));
        const double directionZ = Real(frame.Address(16));
        // It keeps the place in the level that it has now
        Call(ctx, base, object_detach, unit);
        const double stepUp = Real(kStepUp);
        Store32(frame.Address(8), Load32(data + 84));
        const uint32_t placeZ = Load32(data + 92);
        Store32(frame.Address(12), Load32(data + 88));
        Store32(frame.Address(16), placeZ);
        double height = Real(frame.Address(16));
        // Go up in steps of 0.05 until the point is inside of the level (255 means outside), at most 150 times
        for (uint32_t tries = 0; tries < 150; ++tries)
        {
            Call(ctx, base, cluster_reference_from_point, frame.Address(0), frame.Address(8));
            if (Load8(frame.Address(0)) != 255)
                break;
            const double higher = Single(height + stepUp);
            StoreFloat(frame.Address(16), higher);
            height = higher;
        }
        // +120 is its speed. Add a push away from the parent
        StoreFloat(frame.Address(40), Single(Real(data + 120) + Single(directionX * pushSpeed)));
        const double speedZ = Real(data + 128);
        StoreFloat(frame.Address(44), Single(Real(data + 124) + Single(directionY * pushSpeed)));
        StoreFloat(frame.Address(48), Single(speedZ + Single(directionZ * pushSpeed)));
        Call(ctx, base, object_move_and_tell, unit, frame.Address(8), 0u, 0u, 0u, 0u);
        Call(ctx, base, object_set_velocities_and_wake, unit, frame.Address(40), kZeroVector);
        return Call(ctx, base, object_set_hidden, unit, 0u);
    }
    return left;
})

// A character takes a grenade from the ground, if it can carry one more of this kind.
//   In:  r3 unit: the character
//        r4 thing: the grenade on the ground
//   Out: r3 = 1 if it was taken
H3_REPLACE_INT(82327FA0, unit_take_grenade, {
    const uint32_t unit = ctx.r3.u32, thing = ctx.r4.u32;
    constexpr uint32_t kGrenadesOfUnit = 652, kPlayer = 380, kUsersOfPlayers = 116;
    // in the settings of the game: kinds of grenades {how many can be carried, ..}
    constexpr uint32_t kKindsAreThere = 284, kKinds = 288, kKindSize = 68;
    constexpr uint32_t kUserSize = 532, kShowHintFor = 484;                   // in the hints for players
    GuestFrame frame(ctx, base, 64);
    const uint32_t thingData = Data(ctx, thing), kind = Call(ctx, base, globals_get_grenade_type_from_equipment, Load32(thingData)),
        data = Data(ctx, unit);
    if (kind == kNone)
        return 0;
    // Is there room for one more?
    const uint32_t settings = Load32(kGameGlobalsTag), carried = data + kGrenadesOfUnit + kind;
    const uint32_t description = Load32(settings + kKindsAreThere) != 0 ? Load32(settings + kKinds) + kind * kKindSize : 0;
    if (int8_t(Load8(carried)) >= Short(description))
        return 0;
    // Show a hint for a second to a player at this console
    if (const uint32_t player = Load32(data + kPlayer); player != kNone)
        if (const uint32_t user = Load32(TlsSlot(ctx, tls::kPlayerMappingGlobals) + kUsersOfPlayers + (player & 0xFFFF) * 4); user != kNone)
            Store8(TlsSlot(ctx, tls::kPlayerTraining) + user * kUserSize + kShowHintFor, Load16(TlsSlot(ctx, kGameTime) + 4));
    // The rest is told by the host
    if (Load8(TlsSlot(ctx, kGame) + 20) == simulation::kClient)
        return 0;
    Store8(carried, Load8(carried) + 1);
    Call(ctx, base, object_changed, unit, 0x4000000u);
    Call(ctx, base, player_tell_picked_up_grenade, unit, Load32(thingData));
    if (const uint32_t player = Load32(data + kPlayer); player != kNone)
        Call(ctx, base, player_begin_aim_effect, player, Load32(Data(ctx, thing)));
    Call(ctx, base, object_delete, thing);
    return 1;
})

// Asks a character to take its weapon into the hand, for the first or for the second hand.
//   In:  r3 unit: the character
//        r4 hand: 0 for the first hand, 1 for the second
//        r5 isAtOnce: 1 for without waiting
//   Out: r3 = 1 if it does so
H3_REPLACE_INT(82329008, unit_draw_weapon, {
    const uint32_t unit = ctx.r3.u32, hand = ctx.r4.u32, isAtOnce = ctx.r5.u32;
    GuestFrame frame(ctx, base, 112);
    const uint32_t data = Data(ctx, unit);
    const uint32_t handData = Signed16(hand) + data;
    // +602 which weapon is in this hand, +606 which one shall be next. Both must be there
    if (Load8(handData + 602) == 255 || Load8(handData + 606) == 255)
        return 0;
    // An action has 52 bytes, all 0 at first
    SetToZero(frame.Address(0), 52);
    // The wish is given to the action now
    Store8(handData + 606, kNone);
    // Describe the wish to change the weapon
    SetToZero(frame.Address(0), 52);
    Store8(frame.Address(4), isAtOnce);
    // 54 is the action "primary weapon switch", 55 is "secondary weapon switch"
    Store32(frame.Address(0), ((Signed16(hand) != 0 ? 1u : 0u)) + 54);
    const uint32_t wasAccepted = Call(ctx, base, object_submit_action, unit, frame.Address(0));
    if (!True(wasAccepted))
        return 0;
    // The second hand counts as one more action of the character
    if (int16_t(hand) != 0)
        Call(ctx, base, unit_action_counter_advance, unit);
    const uint32_t player = Load32(data + 380);
    if (player == kNone)
        return 1;
    const uint32_t controller = Load32(((uint32_t(uint16_t(player)) + 29) << 2) + TlsSlot(ctx, tls::kPlayerMappingGlobals));
    if (controller == kNone)
        return 1;
    const uint32_t offset = controller * 236;
    // 236 bytes for each controller. Whoever looks through a scope stops that
    const uint32_t control = TlsSlot(ctx, tls::kPlayerControlGlobals) + offset;
    if (Load8(control + 218) != 0)
        Store8(control + 219, 1);
    Store16(control + 52, kNone);
    return 1;
})

// Says whether a character has a weapon of a kind.
//   In:  r3 unit: the character
//        r4 weaponTag: the kind of weapon
//   Out: r3 = 1 or 0
H3_REPLACE_INT(82329148, unit_has_weapon, {
    const uint32_t unit = ctx.r3.u32, weaponTag = ctx.r4.u32;
    // A character has four places for weapons, from +608 on
    uint32_t weaponAt = Data(ctx, unit) + 608;
    // Is one of them of this kind? The first number of an object is its tag
    for (uint32_t index = 0; index < 4; ++index)
    {
        const uint32_t weapon = Load32(weaponAt);
        if (weapon != kNone && Load32(Data(ctx, weapon)) == weaponTag)
            return 1;
        weaponAt = weaponAt + 4;
    }
    return 0;
})

// Looks up one of the answers to what can be done with a weapon on the ground.
//   In:  r3 unit: the character
//        r4 choices: four answers, one byte each
//        r5 question: which one: 0 and 1 take it, 3 to 6 the others
//        r6 kindAt: gets a number that belongs to it: 4 or 8
//   Out: r3 = 1 or 0
// (name unconfirmed)
H3_REPLACE_INT(82329A20, weapon_choice_get_answer, {
    // Two groups of answers; what the numbers mean to the caller isn't known
    constexpr uint32_t kTakeKind = 4, kOtherKind = 8;
    const uint32_t unit = ctx.r3.u32, choices = ctx.r4.u32, question = ctx.r5.u32, kindAt = ctx.r6.u32;
    uint32_t kind = 0, answer = 0;
    switch (question)
    {
    case 0:
    case 1:
        // Take it: only if the character has nothing in the hand {.., +602 (byte) which of its weapons is in the hand, or kNone,
        // +608 the weapons}
        kind = kTakeKind;
        if (Load8(choices) != 0)
        {
            const uint32_t data = Data(ctx, unit), inHand = Signed8(Load8(data + 602));
            answer = inHand == kNone || Load32(data + 608 + inHand * 4) == kNone;
        }
        break;
    case 3:
        // The four answers that were worked out before
        kind = kTakeKind;
        answer = Load8(choices);
        break;
    case 4:
        kind = kTakeKind;
        answer = Load8(choices + 2);
        break;
    case 5:
        kind = kOtherKind;
        answer = Load8(choices + 1);
        break;
    case 6:
        kind = kOtherKind;
        answer = Load8(choices + 3);
        break;
    default: break;
    }
    Store16(kindAt, kind);
    return answer;
})

// Lets a character drop a weapon. For a weapon in one of the hands this is an action with an animation, others simply fall.
//   In:  r3 unit: the character
//        r4 weapon
//        r5 takesNext: 1 it takes another one instead (only counts for the weapon in the right hand, and for one on the back)
//        r6 asksNobody: 1 the host is not asked
//   Out: r3 = what the called function leaves
H3_REPLACE_INT(8232A180, unit_drop_carried_weapon, {
    const uint32_t unit = ctx.r3.u32, weapon = ctx.r4.u32, takesNext = ctx.r5.u32, asksNobody = ctx.r6.u32;
    constexpr uint32_t kWeapons = 4, kActionBytes = 52;
    GuestFrame frame(ctx, base, 128);
    // {.., +602 (byte) which weapon is in the right hand, +603 (byte) which one in the left hand, .., +608 the four weapons, ..}
    const uint32_t data = Data(ctx, unit);
    uint32_t place = 0;
    while (place < kWeapons && Load32(data + 608 + place * 4) != weapon)
        ++place;
    if (place == kWeapons)
        place = kNone;
    // The action {which one, +4 (byte) 1 if it takes no other weapon, +5 (byte) 1 if the host is not asked, .., all else is 0}
    const auto Drop = [&](uint32_t action, uint32_t what) {
        SetToZero(action, kActionBytes);
        Store32(action, what);
        Store8(action + 4, (takesNext & 0xFF) == 0);
        Store8(action + 5, asksNobody);
        return Call(ctx, base, object_submit_action, unit, action);
    };
    if (place == Signed8(Load8(data + 602)))
        return Drop(frame.Address(0), actions::kPrimaryWeaponDrop);
    if (place == Signed8(Load8(data + 603)))
        return Drop(frame.Address(64), actions::kSecondaryWeaponDrop);
    // It hangs on the back, or this character doesn't have it
    return Call(ctx, base, unit_drop_weapon, unit, Signed16(place), 0u, takesNext);
})

// Does nothing.
H3_REPLACE_INT(8232A720, unused_function_8232a720, {
    return ctx.r3.u32;
})

// If a character has noted an object (at 804), forgets it.
//   In:  r3 unit: the character
//        r4 the object
//   Out: r3 = a leftover
// (name unconfirmed)
H3_REPLACE_INT(8232A908, unit_forget_noted_object, {
    const uint32_t unit = ctx.r3.u32, object = ctx.r4.u32;
    const uint32_t data = Data(ctx, unit);
    if (Load32(data + 804) != object)
        return ctx.r3.u32;
    Store32(data + 804, kNone);
    return ctx.r3.u32;
})

// Finds the kinds of damage for hitting with the weapon in the hand, depending on the animation: for the first and the second hit, and
// what is shown for each.
//   In:  r3 unit: the character
//        r4 animation: the name of the animation
//        r5 damageAt: gets the damage
//        r6 responseAt: gets what is shown
//        r7 secondDamageAt: gets the damage of the second hit
//        r8 secondResponseAt: gets what is shown for it
//   Out: r3 = a leftover
H3_REPLACE_INT(8232B010, unit_get_melee_damage, {
    // Names of animations, with the numbers that the game has for them
    enum Animation : uint32_t
    {
        kMelee = names::kMelee, kMeleeFirstHit = 119, kMeleeSecondHit = 121, kMeleeThirdHit = 123, kMeleeLunge = names::kMeleeLunge,
            kMeleeLungeAirborne = names::kMeleeLungeAirborne,
        kMeleeLungeUnaimed = names::kMeleeLungeUnaimed, kMeleeStrike1 = names::kMeleeStrike1, kMeleeStrike2 = names::kMeleeStrike2,
            kMeleeStrike3 = names::kMeleeStrike3, kMeleeStrike4 = names::kMeleeStrike4
    };
    constexpr uint32_t kHitsHarderWhenLoaded = 1 << 20;  // a bit of a weapon's tag (such as for the sword)
    // The kinds of hits in a weapon's tag {.., +12 the damage, .., +28 what is shown}, 32 bytes each
    constexpr uint32_t kHit = 620, kSecondHit = 652, kThirdHit = 684, kLunge = 716, kLoaded = 748, kAfterwards = 780;
    const uint32_t unit = ctx.r3.u32, animation = ctx.r4.u32, damageAt = ctx.r5.u32, responseAt = ctx.r6.u32;
    const uint32_t secondDamageAt = ctx.r7.u32, secondResponseAt = ctx.r8.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    const uint32_t data = Data(ctx, unit), definition = TagData(Load32(data)), hand = Signed8(Load8(data + 602));
    const uint32_t weapon = hand != kNone ? Load32(data + 608 + hand * 4) : kNone;
    for (const uint32_t at : {damageAt, responseAt, secondDamageAt, secondResponseAt})
        Store32(at, kNone);
    if (weapon == kNone)
        return 0;

    const uint32_t weaponData = Data(ctx, weapon), tag = TagData(Load32(weaponData));
    const bool isLoaded = (Load32(tag + 428) & kHitsHarderWhenLoaded) != 0 && !(Real(weaponData + 400) < Real(kOne));
    // Which hit belongs to the animation?
    uint32_t hit = 0;
    if (isLoaded)
        hit = kLoaded;
    else
        switch (animation)
        {
        case kMelee:
        case kMeleeFirstHit:
        case kMeleeStrike1:
        case kMeleeStrike2:
        case kMeleeStrike3:
        case kMeleeStrike4: hit = kHit; break;
        case kMeleeSecondHit: hit = kSecondHit; break;
        case kMeleeThirdHit: hit = kThirdHit; break;
        case kMeleeLunge:
        case kMeleeLungeAirborne:
        case kMeleeLungeUnaimed: hit = kLunge; break;
        default: break;
        }
    const auto Take = [&](uint32_t from, uint32_t damageTo, uint32_t responseTo) {
        const uint32_t response = Load32(tag + from + 28);
        Store32(damageTo, Load32(tag + from + 12));
        Store32(responseTo, response);
    };
    if (hit != 0)
        Take(hit, damageAt, responseAt);
    if (!isLoaded)
        Take(kAfterwards, secondDamageAt, secondResponseAt);
    // If the weapon has none, take the usual ones: those of the weapon, and then the damage of the character's kind
    if (Load32(damageAt) == kNone)
        Store32(damageAt, Load32(tag + 588));
    if (Load32(responseAt) == kNone)
        Store32(responseAt, Load32(tag + 604));
    if (Load32(damageAt) == kNone)
        Store32(damageAt, Load32(definition + 484));
    return 0;
})

// Looks whether two characters hit each other at the same time. Then none of them may win by chance.
//   In:  r3 unit: the character that hits
//        r4 damage: its damage
//        r5 secondDamage: the damage of its second hit, or NONE
//        r7 hit: what was hit: +28 the object
//        r8 isClashAt: gets 1 if the other one hits back
//        r9 isSameAt: gets 1 if both hit in the same way
//   Out: r3 = a leftover
H3_REPLACE_INT(8232B298, melee_check_clash, {
    constexpr uint32_t kCharacters = 1 << 0;           // a kind of object, as a bit
    constexpr uint32_t kPlayer = 380, kLooksTo = 424;  // in the data of a character
    constexpr uint32_t kMovesHow = 1218, kIsLunging = 6, kLungesAt = 1232;
    constexpr uint32_t kTaskOffset = 362, kTaskHasHit = 71, kTaskAnimation = 60;  // what its arms do now, and two numbers of that
    const uint32_t unit = ctx.r3.u32, damage = ctx.r4.u32, secondDamage = ctx.r5.u32;
    const uint32_t victim = Load32(ctx.r7.u32 + 28), isClashAt = ctx.r8.u32, isSameAt = ctx.r9.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 160);
    bool isClash = false, isSame = false;
    const uint32_t entry = victim != kNone ? ObjectEntry(ctx, victim) : 0;
    // Only a character can hit back. Is it in the middle of a blow as well?
    if (victim != kNone && (ShiftBit(Load8(entry + 3)) & kCharacters) != 0
        && True(Call(ctx, base, unit_does_action, victim, actions::kMeleePlayer)))
    {
        const uint32_t data = Load32(entry + 12), task = data + SignedShort(data + kTaskOffset);
        // Only players count, and only as long as their blow has not done its work
        if (Load8(task + kTaskHasHit) != 0 || Load32(data + kPlayer) == kNone)
            isClash = false;
        // It jumps at somebody: at this one?
        else if (Load8(data + kMovesHow) == kIsLunging)
            isClash = Load32(data + kLungesAt) == unit;
        else
        {
            // Does it look at this one? The product of the two directions is the cosine of the angle between them
            const uint32_t direction = frame.Address(16), middle = frame.Address(32), head = frame.Address(48);
            Call(ctx, base, object_get_center_of_mass, unit, middle);
            Call(ctx, base, object_get_head_position, victim, head);
            for (uint32_t i = 0; i < 12; i += 4)
                StoreFloat(direction + i, Single(Real(middle + i) - Real(head + i)));
            Call(ctx, base, vector3d_normalize, direction);
            const uint32_t look = data + kLooksTo;
            const double cosine = Single(Real(look) * Real(direction)
                + Single(Real(look + 8) * Real(direction + 8) + Single(Real(look + 4) * Real(direction + 4))));
            isClash = cosine > Real(kInFront);
        }
        // Do both hit with the same damage? Then the blows are equally good
        if (isClash && secondDamage != kNone)
        {
            const uint32_t itsDamage = frame.Address(0), itsSecondDamage = frame.Address(4);
            Call(ctx, base, unit_get_melee_damage, victim, Load32(task + kTaskAnimation), itsDamage, frame.Address(12), itsSecondDamage,
                frame.Address(8));
            isSame = Load32(itsDamage) == damage && Load32(itsSecondDamage) == secondDamage;
        }
    }
    Store8(isClashAt, isClash);
    Store8(isSameAt, isSame);
    return ctx.r3.u32;
})

// Gives the damage of a hit. If two characters hit each other at the same time, both get their damage, and one of them can survive with
// almost no health.
//   In:  r3 unit: the character that hits
//        r4 the damage
//        r5 secondDamage: the damage of the second hit
//        r6 owner: who is responsible
//        r7 hit: what was hit: +28 the object (60 bytes)
//        r8 isClash: 1 if both hit each other
//        r9 isSame: 1 if both hit in the same way
//   Out: r3 = a leftover
H3_REPLACE_INT(8232B440, melee_apply_damage, {
    // A hit {the place, .., +28 the object, .., +52 how strong, +57 (byte) 1 if nobody may die from it}
    constexpr uint32_t kHitSize = 60, kObject = 28, kNobodyDies = 57;
    constexpr uint32_t kHealth = 248;
    const uint32_t unit = ctx.r3.u32, damage = ctx.r4.u32, secondDamage = ctx.r5.u32, owner = ctx.r6.u32, hit = ctx.r7.u32;
    const bool isClash = True(ctx.r8.u32), isSame = True(ctx.r9.u32);
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 288);
    // The usual case: only one hits. A clash is only worked out by the console that leads the game
    if (!isClash || Load8(TlsSlot(ctx, kGame) + 20) == simulation::kClient)
        return Call(ctx, base, unit_give_melee_damage, unit, damage, owner, hit);

    const uint32_t bothHits = frame.Address(80);
    Call(ctx, base, memory_copy, bothHits, hit, kHitSize);
    const uint32_t victim = Load32(bothHits + kObject), data = Data(ctx, unit), victimData = Data(ctx, victim);
    // The hit of the other one is over, too {.., +60 its animation, +66 (byte) at which picture it hits, +69 (byte) where it is now,
    // +71 (byte) 1 when it has hit, .., +104 when}. The other one has to wait at least as long as it is past its own hit
    const uint32_t victimHit = victimData + SignedShort(victimData + 362);
    Store8(victimHit + 71, 1);
    const int32_t steps = int8_t(Load8(victimHit + 69)) - int8_t(Load8(victimHit + 66));
    const uint32_t animation = Load32(victimHit + 60);
    Store32(victimHit + 104, Load32(TlsSlot(ctx, kGameTime) + 12));
    Call(ctx, base, player_set_least_wait, victim, uint32_t(steps < 0 ? 0 : steps));

    // What does each of the two do to the other? Two hits of the same kind count like a second hit
    const uint32_t victimDamageAt = frame.Address(4), victimSecondAt = frame.Address(0), victimOwner = frame.Address(64);
    Call(ctx, base, unit_get_melee_damage, victim, animation, victimDamageAt, frame.Address(12), victimSecondAt, frame.Address(8));
    Call(ctx, base, unit_get_damage_owner, victim, victimOwner);
    const uint32_t unitDamage = isSame ? secondDamage : damage;
    const uint32_t victimDamage = Load32(isSame ? victimSecondAt : victimDamageAt);
    const auto UnitHits = [&](bool nobodyDies) {
        if (unitDamage == kNone)
            return false;
        Store8(bothHits + kNobodyDies, nobodyDies ? 1 : 0);
        Call(ctx, base, unit_give_melee_damage, unit, unitDamage, owner, bothHits);
        return true;
    };
    const auto VictimHits = [&](bool nobodyDies) {
        if (victimDamage == kNone)
            return false;
        Store8(bothHits + kNobodyDies, nobodyDies ? 1 : 0);
        Store32(bothHits + kObject, unit);
        Call(ctx, base, unit_give_melee_damage, victim, victimDamage, victimOwner, bothHits);
        return true;
    };

    // Both get their damage, but nobody dies from it yet
    UnitHits(true);
    VictimHits(true);

    // Has one of them no health left? If both are down, the one with more left survives with a tiny bit of health; after two hits of
    // the same kind, both survive
    const double zero = Real(kZero), unitHealth = Real(data + kHealth), victimHealth = Real(victimData + kHealth);
    const bool unitIsDown = !(unitHealth > zero), victimIsDown = !(victimHealth > zero), bothAreDown = unitIsDown && victimIsDown;
    const bool unitHasMore = !(unitHealth < victimHealth);
    if (bothAreDown && (isSame || unitHasMore))
        StoreFloat(data + kHealth, Real(kAlmostNothing2));
    if (bothAreDown && (isSame || !unitHasMore))
        StoreFloat(victimData + kHealth, Real(kAlmostNothing2));
    // The other one is hit again, and dies from it
    bool isDead = false;
    if (bothAreDown ? !isSame && !unitHasMore : unitIsDown)
        isDead = VictimHits(false);
    if (bothAreDown ? !isSame && unitHasMore : victimIsDown)
    {
        Store32(bothHits + kObject, victim);
        isDead = UnitHits(false) || isDead;
    }
    if (isDead || !isSame)
        return ctx.r3.u32;

    // Both live, and have hit in the same way: show the clash of their weapons, if the weapon has an effect for that
    // The damage may have moved the unit's data to another place, so look up where it is now
    const uint32_t dataNow = Data(ctx, unit), hand = Signed8(Load8(dataNow + 602));
    const uint32_t weapon = hand != kNone ? Load32(dataNow + (hand + 152) * 4) : kNone;
    if (weapon == kNone)
        return ctx.r3.u32;
    const uint32_t clashEffect = TagData(Load32(Data(ctx, weapon))) + 824;
    if (Load32(clashEffect) == kNone)
        return ctx.r3.u32;
    // It is halfway between their eyes
    const uint32_t eyes = frame.Address(32), victimEyes = frame.Address(48), middle = frame.Address(16), facing = data + 424;
    Call(ctx, base, unit_get_eye_place, unit, eyes);
    Call(ctx, base, unit_get_eye_place, victim, victimEyes);
    for (uint32_t axis = 0; axis < 12; axis += 4)
        StoreFloat(middle + axis, Single(Single(Real(victimEyes + axis) + Real(eyes + axis)) * Real(kHalf)));
    Call(ctx, base, effect_start_at_hit, Load32(clashEffect), middle, facing, kUp, 1u, 1u, 0u, 0u);
    return Call(ctx, base, melee_tell_clash, Load32(clashEffect), middle, facing);  // tells the other consoles
})

// Notes that a character's hit has done its work, and when.
//   In:  r3 unit: the character
//   Out: r3 = 1 if the character was hitting
H3_REPLACE_INT(8232B820, unit_note_hit_time, {
    const uint32_t unit = ctx.r3.u32;
    GuestFrame frame(ctx, base, 16);
    // {.., +362 where the task's own data is, ..}, and in that: {.., +71 (byte) the blow has done its work, .., +104 when that was, ..}
    const uint32_t data = Data(ctx, unit), task = data + SignedShort(data + 362);
    const uint32_t isHitting = Call(ctx, base, unit_does_action, unit, actions::kMeleePlayer);
    if (True(isHitting))
        Store8(task + 71, 1);
    Store32(task + 104, Load32(TlsSlot(ctx, kGameTime) + 12));
    return isHitting;
})

// Makes sure that a player has to wait at least some steps of the game before the next blow.
//   In:  r3 unit: the player's body
//        r4 steps: how many steps, at most 127
//   Out: r3 = a leftover
// (name unconfirmed)
H3_REPLACE_INT(8232B890, player_set_least_wait, {
    const uint32_t unit = ctx.r3.u32;
    const int32_t steps = ctx.r4.s32;
    constexpr int32_t kMost = 127;  // what fits into a byte
    const uint32_t playerNumber = Load32(Data(ctx, unit) + 380);
    // Computer characters don't wait
    if (playerNumber == kNone)
        return unit;
    // {.., +61 (byte) how long the player has to wait, ..}. A longer wait that runs already stays
    const uint32_t waitAt = TlsElement(ctx, kPlayers, playerNumber, 880) + 61;
    const int32_t least = int8_t(steps > kMost ? kMost : steps), wait = int8_t(Load8(waitAt));
    Store8(waitAt, wait > least ? wait : least);
    return unit;
})

// Shows and lets the player feel that a hit has hit something: a sound, sparks, and a shake of the controller.
//   In:  r3 unit: the character that hits
//        r4 soundTag: a tag that can have a sound of its own, or kNone
//        r5 response: what is shown: a kind of damage, or an effect
//        r6 victim: what was hit, or kNone
//        r7 material: of what was hit
//        r8 place: where, or 0 for the middle of the character
//        r9 normal: the direction of the surface, or 0 for back to the character
//   Out: r3 = a leftover
H3_REPLACE_INT(8232C598, unit_show_melee_result, {
    const uint32_t unit = ctx.r3.u32, soundTag = ctx.r4.u32, response = ctx.r5.u32, victim = ctx.r6.u32, material = ctx.r7.u32, place = ctx.r8.u32;
    const uint32_t normal = ctx.r9.u32;
    constexpr uint32_t kLevel = 1;                 // what something is made of: the level itself
    constexpr uint32_t kDamageKind = 0x6A707421;  // "jpt!", a kind of tag
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 272);
    const uint32_t data = Data(ctx, unit), look = data + 424;
    const uint32_t towards = frame.Address(16), hitPlace = frame.Address(32), damage = frame.Address(48);
    // Where was it, and where does the surface look? If nobody has said that: at the character's middle, and straight back to it
    Copy(hitPlace, place != 0 ? place : data + 32, 12);
    for (uint32_t i = 0; i < 12; i += 4)
        Store32(towards + i, normal != 0 ? Load32(normal + i) : Load32(look + i) ^ 0x80000000);
    // Sound and sparks, which depend on the two materials
    const uint32_t madeOf = victim != kNone ? uint32_t(Load8(TagData(Load32(Data(ctx, victim))) + 26)) : kLevel;
    const uint32_t wasShown = Call(ctx, base, unit_show_melee_hit, unit, soundTag, victim, madeOf, material, look, hitPlace, towards);
    if (response == kNone)
        return wasShown;

    // A kind of damage: the character that hits gets it itself, and so feels the blow. Only the console that decides may do that
    Store16(damage + 128, kNone);
    const uint32_t tag = SignedShort(Load32(kTagAddresses) + (Signed16(response) << 3)), kind = Load32(Load32(Load32(kTagTable) + 4) + (tag << 4));
    if (kind == kDamageKind && Load8(TlsSlot(ctx, kGame) + 20) != simulation::kClient)
    {
        // {.., +4 bits (what this one means isn't known), .., +36 and +48 where, +60 the direction, ..}
        constexpr uint32_t kBit3 = 1 << 3;
        Call(ctx, base, object_placement_data_initialize, damage, response);
        Store32(damage + 4, Load32(damage + 4) | kBit3);
        Copy(damage + 36, hitPlace, 12);
        Copy(damage + 48, hitPlace, 12);
        Copy(damage + 60, towards, 12);
        return Call(ctx, base, object_cause_damage, damage, unit, kNone, kNone, kNone, 0u);
    }
    // Otherwise it is only shown and felt, with its full strength
    Store8(frame.Address(7), 0);
    ctx.f1.f64 = Real(kOne);
    ctx.f2.f64 = Real(kOne);
    return Call(ctx, base, damage_response_start_for_users, unit, kNone, response, kNobody, towards, 0u, 0u, 0u);
})

// Gives the damage of a hit to an object or to a piece of the level. Somebody who dies from it flies away in the direction of the hit.
//   In:  r3 unit: the character that hits
//        r4 damage: the kind of damage
//        r5 owner: who is responsible (three numbers)
//        r6 hit: what was hit: +0 the place, +24 the piece of the level, +28 the object, +52 how strong, +57 1 if nobody may die from it
//   Out: r3 = a leftover
H3_REPLACE_INT(8232C7B0, unit_give_melee_damage, {
    constexpr uint32_t kIsCharacter = 0, kIsMachine = 7;                // kinds of objects
    constexpr uint32_t kIsLimp = 3, kIsLunging = 6;                     // ways of moving
    constexpr uint32_t kIsDead = 1 << 2, kOpensWhenHit = 1 << 5, kNoTest = 1 << 0;
    constexpr uint32_t kAlways = 1 << 0 | 3 << 16, kNotDeadly = 1 << 15;  // bits of the damage (I am not sure about the first ones)
    const uint32_t unit = ctx.r3.u32, damageKind = ctx.r4.u32, owner = ctx.r5.u32, hit = ctx.r6.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 272);
    const uint32_t data = Data(ctx, unit), look = data + 424, victim = Load32(hit + 28);

    // Describe the damage: who, where, in which direction, and how strong
    const uint32_t damage = frame.Address(32);
    Store16(damage + 128, kNone);
    Call(ctx, base, object_placement_data_initialize, damage, damageKind);
    const uint32_t bits = Load32(damage + 4) & ~kNotDeadly;
    Store32(damage + 4, bits | (Load8(hit + 57) != 0 ? kNotDeadly : 0) | kAlways);
    Copy(damage + 8, owner, 12);
    Store32(damage + 24, unit);
    Store32(damage + 32, Load32(data + 28));
    Copy(damage + 36, hit, 12);
    Copy(damage + 48, data + 32, 12);
    Copy(damage + 60, look, 12);
    Copy(damage + 72, look, 12);
    StoreFloat(damage + 84, Real(hit + 52));
    Store16(damage + 128, Load16(hit + 48));
    Store8(damage + 136, Load8(hit + 56));
    Store32(damage + 144, Load32(hit + 44));

    // A piece of the level was hit, like glass
    if (victim == kNone)
    {
        if (const uint32_t surface = SignedShort(hit + 32); surface != kNone)
            return Call(ctx, base, breakable_surface_give_damage, Load32(hit + 24), Load32(hit + 36), surface, SignedShort(hit + 34),
                damage, Load32(hit + 40));
        return victim;
    }

    const uint32_t victimData = Data(ctx, victim);
    const bool wasDead = (Load32(victimData + 276) & kIsDead) != 0;
    // A machine that opens when it is hit
    if (Load8(victimData + 154) == kIsMachine && (Load32(victimData + 552) & kOpensWhenHit) != 0)
    {
        ctx.f1.f64 = Real(kOne);
        Call(ctx, base, device_set_position_immediate, victim);
    }
    Call(ctx, base, object_cause_damage, damage, Load32(hit + 28), kNone, kNone, kNone, 0u);

    // Has a character died from this hit? Then its body flies away
    if (wasDead || Load8(hit + 57) != 0 || (Load32(victimData + 276) & kIsDead) == 0)
        return ctx.r3.u32;
    const auto IsCharacter = [&](uint32_t object) { return (ShiftBit(Load8(ObjectEntry(ctx, object) + 3)) & 1 << kIsCharacter) != 0; };
    const uint32_t dead = Load32(hit + 28);
    if (!IsCharacter(dead))
        return ctx.r3.u32;
    // The damage may have moved the data of the one who has hit, so look up where it is now
    const uint32_t deadData = Data(ctx, dead), dataNow = Data(ctx, unit);
    const bool hasLunged = IsCharacter(unit) && Load8(dataNow + 1218) == kIsLunging && (Load32(dataNow + 1224) & kNoTest) != 0;
    if (Load8(deadData + 1218) != kIsLimp)
        return ctx.r3.u32;

    // The speed of the one who has hit if they run forward, and some more in that direction. Else only that in the direction of their look
    struct Vector { double x, y, z; };
    const uint32_t speed = frame.Address(0), direction = frame.Address(16);
    Call(ctx, base, object_get_velocities, unit, speed, 0u);
    const Vector old = {Real(speed), Real(speed + 4), Real(speed + 8)};
    Copy(direction, speed, 12);
    const double forward = Single(old.x * Real(look) + Single(Real(look + 4) * old.y + Single(Real(look + 8) * old.z)));
    bool isRunning = forward > Real(kAlmostNothing2);
    if (isRunning)
    {
        Call(ctx, base, vector3d_normalize, direction);
        isRunning = ctx.f1.f64 != Real(kZero);
    }
    // Who is hit flies in that direction, with the speed of the one who runs on top
    const double push = Real(kMeleePush);
    const uint32_t way = isRunning ? direction : look;
    Vector fly = {Single(Real(way) * push), Single(Real(way + 4) * push), Single(Real(way + 8) * push)};
    if (isRunning)
        fly = {Single(Real(way) * push + old.x), Single(Real(way + 4) * push + old.y), Single(Real(way + 8) * push + old.z)};
    StoreFloat(speed, fly.x);
    StoreFloat(speed + 4, fly.y);
    StoreFloat(speed + 8, fly.z);
    // Somebody who has jumped at the victim gives at least a speed of 4
    if (hasLunged && Single(fly.x * fly.x + Single(fly.z * fly.z + Single(fly.y * fly.y))) < Real(kSixteen))
    {
        Call(ctx, base, vector3d_normalize, speed);
        for (uint32_t i = 0; i < 12; i += 4)
            StoreFloat(speed + i, Single(Real(speed + i) * Real(kFour)));
    }
    // The body gets that speed from now on {.., +1272 since when, +1276, +1280 the speed}
    Store8(deadData + 522, 2);
    Store32(deadData + 1276, 0);
    Store32(deadData + 1272, Load32(TlsSlot(ctx, kGameTime) + 12));
    Copy(deadData + 1280, speed, 12);
    return ctx.r3.u32;
})

// Forgets what a character has noted for the game over the network: its vehicle and seat, and more.
//   In:  r3 unit: the character
H3_REPLACE_INT(8232D330, unit_network_detach, {
    const uint32_t unit = ctx.r3.u32;
    const uint32_t data = Data(ctx, unit);
    // +800 is the vehicle that the others know about, +796 the seat in it
    Store32(data + 800, kNone);
    Store16(data + 796, kNone);
    Store32(data + 804, kNone);
    Store32(data + 808, kNone);
    Store32(data + 812, kNone);
    Store32(data + 816, kNone);
    Store32(data + 820, kNone);
    return ctx.r3.u32;
})

// Gives a character the weapon that it has on another console, if it has another one here.
//   In:  r3 unit: the character
//        r4 place: which of its four places for weapons
//        r5 weaponTag: the kind of weapon, or kNone for none
//        r6 thing: the number of the thing in the match, if it is one (such as a flag)
//        r7 owner: a number that belongs to the thing (+392), it seems its team
//        r8 hands: which weapons are in the hands, now and later (2 bytes each)
//   Out: r3 = a leftover
H3_REPLACE_INT(8232D370, unit_apply_weapon_from_network, {
    const uint32_t unit = ctx.r3.u32, place = ctx.r4.u32, weaponTag = ctx.r5.u32, thing = ctx.r6.u32, owner = ctx.r7.u32, hands = ctx.r8.u32;
    GuestFrame frame(ctx, base, 576);
    constexpr uint32_t kPlaces = 4, kActionBytes = 52, kPrimaryWeaponSwitch = 54;
    if (unit == kNone)
        return unit;
    const uint32_t data = Data(ctx, unit), weapons = data + 608;
    bool hadWeapon = false;
    for (uint32_t i = 0; i < kPlaces; ++i)
        hadWeapon |= Load32(weapons + i * 4) != kNone;
    // The kind of weapon, and for a thing of the match which one it is, and its owner
    uint32_t weapon = Load32(weapons + place * 4), tag = kNone, itsThing = kNone, itsOwner = kNone;
    if (weapon != kNone)
    {
        const uint32_t weaponData = Data(ctx, weapon);
        tag = Load32(weaponData);
        itsThing = Load16(weaponData + 390);
        itsOwner = Load16(weaponData + 392);
    }
    // It has the right one already
    if (tag == weaponTag && Signed16(itsThing) == Signed16(thing) && Signed16(itsOwner) == Signed16(owner))
        return unit;
    uint32_t last = unit;
    if (weapon != kNone)
    {
        last = Call(ctx, base, unit_drop_carried_weapon, unit, weapon, 0u, 1u);
        weapon = kNone;
    }
    // Make the right one, and put it into its place
    if (weaponTag != kNone)
    {
        const uint32_t description = frame.Address(64);
        Store16(description + 340, 0);
        Store8(description + 347, 0);
        Call(ctx, base, object_description_begin, description, weaponTag, unit, 0u);
        weapon = last = Call(ctx, base, object_new, description);
    }
    if (weapon != kNone)
    {
        // Tell the match that this is its flag, ball or bomb
        Store16(Data(ctx, weapon) + 392, owner);
        if (int16_t(thing) != -1)
            Call(ctx, base, game_mode_add_thing, weapon, thing);
        Call(ctx, base, unit_set_weapon, unit, Signed16(place), weapon, kNone);
        Call(ctx, base, item_take_in_hand, weapon);
        Call(ctx, base, unit_take_into_hand, weapon, unit);
        last = Call(ctx, base, weapon_apply_ammunition_from_network, unit, place);
        // A player of this console: the hint and the scope don't belong to the new weapon
        const uint32_t player = Load32(data + 380);
        const uint32_t controller = player != kNone ? Load32(TlsSlot(ctx, tls::kPlayerMappingGlobals) + 116 + (player & 0xFFFF) * 4) : kNone;
        if (controller != kNone)
        {
            const uint32_t control = TlsSlot(ctx, tls::kPlayerControlGlobals) + controller * 236;
            if (Load8(control + 218) != 0)
                Store8(control + 219, 1);
            Store16(control + 52, kNone);
        }
    }
    // Each has one byte for the first and one for the second hand; +606 is what shall be next
    const uint32_t dataNow = Data(ctx, unit);
    Store16(dataNow + 604, Load16(hands));
    Store16(dataNow + 600, Load16(dataNow + 604));
    Store16(dataNow + 606, Load16(hands + 2));
    // Was it the first weapon of all? Then take it into the hand at once (+4)
    if (hadWeapon || weapon == kNone || Signed8(Load8(data + 606)) != place)
        return last;
    const uint32_t action = frame.Address(0);
    SetToZero(action, kActionBytes);
    Store32(action, kPrimaryWeaponSwitch);
    Store8(action + 4, 1);
    Store8(action + 6, 1);
    return Call(ctx, base, object_submit_action, unit, action);
})

// Gives a weapon the ammunition, or the energy, that it has on another console.
//   In:  r3 unit: the character that has it
//        r4 place: which of its four places for weapons
//   Out: r3 = a leftover
H3_REPLACE_INT(8232D620, weapon_apply_ammunition_from_network, {
    const uint32_t unit = ctx.r3.u32, place = ctx.r4.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    const uint32_t data = Data(ctx, unit), weapon = Load32(data + 608 + place * 4);
    if (weapon == kNone)
        return unit;
    // For each of the four places: {what is loaded, +2 what is carried, +4 the energy}
    const uint32_t shots = data + 824 + place * 8, weaponData = Data(ctx, weapon), definition = TagData(Load32(weaponData));
    // A weapon that this console calculates in advance keeps its own numbers in one of the two sets
    const uint32_t isPredicted = Load8(weaponData + 383);
    const double energy = Real(shots + 4);
    StoreFloat(weaponData + 404, energy);
    if (isPredicted == 0)
        StoreFloat(weaponData + 400, energy);
    // Only for a weapon with magazines
    if (int32_t(Load32(definition + 1092)) <= 0)
        return isPredicted;
    // Never below 0, and not more than the magazine {.., +10 what can be loaded, +12 what can be carried, ..} can take
    const uint32_t magazine = Load32(definition + 1096);
    const auto Limited = [&](uint32_t at, uint32_t mostAt) { return uint32_t(std::min(std::max(Short(at), 0), Short(mostAt))); };
    const uint32_t loaded = Limited(shots, magazine + 10), carried = Limited(shots + 2, magazine + 12);
    Store16(weaponData + 576, loaded);
    Store16(weaponData + 572, carried);
    if (isPredicted == 0)
    {
        Store16(weaponData + 574, loaded);
        Store16(weaponData + 570, carried);
    }
    return isPredicted;
})

// A character that has climbed onto a vehicle throws the one out who sits in the seat next to it.
//   In:  r3 unit: the character
//        r5 isHard: handed on
//   Out: r3 = always 0
H3_REPLACE_INT(8232DC58, unit_throw_out_rider, {
    const uint32_t unit = ctx.r3.u32, isHard = ctx.r5.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 112);
    constexpr uint32_t kUnits = 0x1003, kSeatSize = 228, kActionSize = 52;
    const uint32_t data = Data(ctx, unit), vehicle = Load32(data + 16);
    if (vehicle == kNone)
        return 0;
    // It must hang on a unit: a character, a vehicle or a giant
    const uint32_t vehicleData = Data(ctx, vehicle);
    if ((ShiftBit(Signed8(Load8(vehicleData + 154))) & kUnits) == 0)
        return 0;
    // +66 of a seat is the other seat that can be emptied from here
    const uint32_t seat = SignedShort(data + 582);
    if (seat == kNone)
        return 0;
    const uint32_t otherSeat = uint32_t(Load16(Load32(TagData(Load32(vehicleData)) + 676) + seat * kSeatSize + 66));
    if (otherSeat == 0xFFFF)
        return 0;
    const uint32_t rider = Call(ctx, base, unit_rider_in_seat, vehicle, otherSeat);
    if (rider == kNone || rider == unit)
        return 0;
    const uint32_t action = frame.Address(0);
    SetToZero(action, kActionSize);
    Store32(action, actions::kVehicleEjection);
    Store8(action + 4, 0);
    Store8(action + 5, isHard);
    if (!True(Call(ctx, base, object_submit_action, rider, action)))
        return 0;
    // The one who does it plays the animation for it
    ctx.f1.f64 = Real(kOne);
    Call(ctx, base, unit_melee, unit, names::kEjection, 0u);
    Call(ctx, base, player_note_lost_vehicle, rider, Load32(data + 16));
    Call(ctx, base, unit_find_driver_and_gunner, vehicle);
    return 0;
})

// Makes texts about who has killed a character: a name, a vehicle and a weapon. Nothing uses them in this version of the game.
//   In:  r4 victim: the character that has died
//        r5 the damage: +8 the kind, +12 the player, +16 the one who has done it
//   Out: r3 = a leftover
H3_REPLACE_INT(8232E440, unit_describe_killer, {
    constexpr uint32_t kTextSize = 32, kCharactersAndVehicles = 4099, kMultiplayer = 2;
    const uint32_t victim = ctx.r4.u32, damage = ctx.r5.u32, killer = Load32(damage + 16);
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 176);
    const uint32_t middle = frame.Address(0), name = frame.Address(16), vehicle = frame.Address(48), weapon = frame.Address(80);
    const auto SetText = [&](uint32_t text, uint32_t from) {
        Call(ctx, base, csstrncpy, text, from, kTextSize);
        Store8(text + kTextSize - 1, 0);
    };
    // Without anybody, all three stay "unknown"
    SetText(name, kUnknownText);
    SetText(weapon, kUnknownText);
    SetText(vehicle, kUnknownText);
    StoreFloat(middle, Real(kZero));
    Store32(middle + 4, 0);
    Store32(middle + 8, 0);
    if (killer == kNone)
        return 0;

    const uint32_t killerData = Call(ctx, base, object_try_and_get_and_verify_type, killer, kCharactersAndVehicles);
    if (killerData != 0)
        Call(ctx, base, object_get_aim_target_position, killer, middle);
    if (killer == victim)
        SetText(name, kSuicideText);
    else if (Load32(TlsSlot(ctx, kGame) + 16) == kMultiplayer)
    {
        // The name of the player
        if (const uint32_t player = Load32(damage + 12); player != kNone)
            if (const uint32_t playerData = Call(ctx, base, datum_try_and_get, TlsSlot(ctx, kPlayers), player); playerData != 0)
                Call(ctx, base, text_narrow_32, name, playerData + 280);
    }
    else if (killerData != 0 && Load32(killerData + 364) != kNone)
    {
        // The name of the character's kind, if it has one. The names themselves aren't in this version of the game
        const uint32_t definition = TagData(Load32(killerData));
        if (definition != 0 && Load32(definition + 64) != kNone)
            SetText(name, kUnknownText);
    }
    // Does the killer sit in a vehicle {.., +16 in which one, .., +582 (2 bytes) on which seat}?
    if (killerData != 0)
    {
        SetText(vehicle, kNoneText);
        if (Load16(killerData + 582) != 0xFFFF && Load32(killerData + 16) != kNone)
            SetText(vehicle, kUnknownText);
    }
    // At last, the weapon
    if (Load32(damage + 8) != kNone)
        SetText(weapon, kUnknownText);
    return 0;
})

// Puts a character into the seat with a name, of a vehicle or of something that is attached to it.
//   In:  r3 unit: the character
//        r4 the vehicle
//        r5 seatName: the name of the seat
//   Out: r3 = 1 if it sits there
H3_REPLACE_INT(8232E728, unit_enter_seat_by_name, {
    const uint32_t unit = ctx.r3.u32, vehicle = ctx.r4.u32, seatName = ctx.r5.u32;
    GuestFrame frame(ctx, base, 896);
    Store16(frame.Address(0), 0);
    // 12 bytes for each seat: {the vehicle, +4 which seat, +8 what its tag says about it}, at most 64
    Call(ctx, base, vehicle_list_seats, vehicle, frame.Address(80), frame.Address(0), 64u, 0u);
    const uint32_t seatCount = SignedShort(frame.Address(0));
    uint32_t index = 0;
    uint32_t seatVehicle = kNone;
    uint32_t seat = kNone;
    // Go through them until one has this name, which is at +8 of the tag's part
    do
    {
        if (int16_t(index) >= int32_t(seatCount))
        {
            if (seat != kNone)
                break;
            return 0;
        }
        const uint32_t offset = Signed16(index) * 12;
        const uint32_t list = frame.Address(80);
        const uint32_t entry = offset + list;
        if (Load32(Load32(entry + 8) + 8) == seatName)
        {
            seat = SignedShort(entry + 4);
            seatVehicle = Load32(entry);
        }
        index = Signed16(Signed16(index) + 1);
    } while (seat == kNone);
    if (seatVehicle == kNone)
        return 0;
    // An action has 52 bytes, all 0 at first
    SetToZero(frame.Address(16), 52);
    // 17 is the action "vehicle enter": {the action, +4 the vehicle, +8 the seat, +10 at once, ..}
    Store32(frame.Address(20), seatVehicle);
    Store16(frame.Address(24), seat);
    Store8(frame.Address(27), 0);
    Store32(frame.Address(16), 17);
    Store8(frame.Address(26), 1);
    const uint32_t wasAccepted = Call(ctx, base, object_submit_action, unit, frame.Address(16));
    return !True(wasAccepted) ? 0u : 1u;
})

// A character has got out of a vehicle. Some vehicles then give a weapon, and some get damage from it.
//   In:  r3 unit: the character
//        r4 the vehicle
//   Out: r3 = a leftover
H3_REPLACE_INT(8232E838, unit_finish_vehicle_exit, {
    const uint32_t unit = ctx.r3.u32, vehicle = ctx.r4.u32;
    GuestFrame frame(ctx, base, 592);
    const uint32_t definition = TagData(Load32(Data(ctx, vehicle)));
    uint32_t left = unit;
    // This vehicle leaves a weapon in the hands of whoever used it
    if (Load32(definition + 776) != kNone)
    {
        Store16(frame.Address(500), 0);
        Store8(frame.Address(507), 0);
        Call(ctx, base, object_description_begin, frame.Address(160), Load32(definition + 776), unit, 0u);
        const uint32_t weapon = Call(ctx, base, object_new, frame.Address(160));
        left = weapon;
        if (weapon != kNone)
            left = Call(ctx, base, unit_give_weapon, unit, weapon, 1u);
    }
    // Damage for the vehicle, which counts as done by the character
    if (Load32(definition + 760) == kNone)
        return left;
    Store16(frame.Address(128), kNone);
    Call(ctx, base, object_placement_data_initialize, frame.Address(0), Load32(definition + 760));
    Call(ctx, base, unit_get_damage_owner, unit, frame.Address(8));
    return Call(ctx, base, object_cause_damage, frame.Address(0), vehicle, kNone, kNone, kNone, 0u);
})

// Takes a character out of its vehicle at once, without an animation.
//   In:  r3 unit: the character
//   Out: r3 = a leftover
H3_REPLACE_INT(8232EAD0, unit_release_from_vehicle, {
    const uint32_t unit = ctx.r3.u32;
    GuestFrame frame(ctx, base, 48);
    if (unit == kNone)
        return unit;
    const uint32_t data = Data(ctx, unit);
    if (Load32(data + 16) == kNone)
        return unit;
    // 15: all four channels of the body are free again
    const uint32_t wasStopped = Call(ctx, base, motor_stop_slots, unit, 15u, 0u);
    uint32_t left = wasStopped;
    // It moves by itself again
    if (Load16(data + 582) != 0xFFFF)
        left = Call(ctx, base, unit_start_and_keep_movement, unit, 0u, 0u, 0u, 0u, 0u);
    // Still on something: take it off
    if (Load32(data + 16) != kNone)
        left = Call(ctx, base, objects_detach, unit);
    // Only a character (kind 0) has more to do: in the air (state 1) from now on
    if ((ShiftBit(uint32_t(Load8(ObjectEntry(ctx, unit) + 3))) & 1) == 0)
        return left;
    const uint32_t dataNow = Data(ctx, unit);
    const uint32_t movementOffset = SignedShort(dataNow + 358);
    const uint32_t part = movementOffset + dataNow;
    if (Load32(part) == 1)
        return part;
    return Call(ctx, base, unit_state_change, part, unit, 1u);
})

// Prepares the list of objects that move before all others (such as platforms on which others stand), when the game starts.
//   Out: r3 = the memory
H3_REPLACE_INT(8232EBC0, object_early_movers_initialize, {
    GuestFrame frame(ctx, base, 16);
    const uint32_t memory = Call(ctx, base, early_movers_add_to_buffer, kEarlyMoversPart, kEarlyMoversName, 0u, 9864u);
    Store32(tls::kEarlyMovers + Load32(ctx.r13.u32), memory);
    Call(ctx, base, memory_fill, memory, 0u, 9864u);
    return memory;
})

// Forgets the memory of that list, when the game ends.
H3_REPLACE_INT(8232EC18, object_early_movers_dispose, {
    Store32(tls::kEarlyMovers + Load32(ctx.r13.u32), 0);
    return ctx.r3.u32;
})

// Empties that list when a new level begins.
//   Out: r3 = the list
H3_REPLACE_INT(8232EC30, object_early_movers_initialize_for_new_map, {
    GuestFrame frame(ctx, base, 16);
    Call(ctx, base, memory_fill, TlsSlot(ctx, tls::kEarlyMovers), 0u, 9864u);
    Store8(TlsSlot(ctx, tls::kEarlyMovers) + 9860, 1);
    return TlsSlot(ctx, tls::kEarlyMovers);
})

// Marks that list as not in use when a level is left.
H3_REPLACE_INT(8232EC78, object_early_movers_dispose_from_old_map, {
    Store8(TlsSlot(ctx, tls::kEarlyMovers) + 9860, 0);
    return ctx.r3.u32;
})

// Asks for memory for the objects that move before all others, in the block with the game's state.
//   In:  r3 owner: gets which piece, and which thread took it
//        r4 name: the name of the piece
//        r5 a second name
//        r6 bytes: how many bytes
//   Out: r3 = where this thread sees it
H3_REPLACE_INT(8232FD70, early_movers_add_to_buffer, {
    constexpr uint32_t kGameStateSetObjectEarlyMovers = 0x8232EBB0;
    const uint32_t owner = ctx.r3.u32, name = ctx.r4.u32, secondName = ctx.r5.u32, bytes = ctx.r6.u32;
    GuestFrame frame(ctx, base, 32);
    return TakeStatePiece(ctx, base, kGameBlock, owner, name, secondName, bytes, tls::kEarlyMovers, kGameStateSetObjectEarlyMovers);
})

// Asks for memory for the objects that move before all others. (The same without a name for the group.)
//   In:  r3 part: gets the number of the part and its owner
//        r4 size: how many bytes
//        r5 name: the name of the part
//   Out: r3 = the memory
H3_REPLACE_INT(8232FE10, early_movers_allocate, {
    const uint32_t part = ctx.r3.u32, size = ctx.r4.u32, name = ctx.r5.u32;
    return Call(ctx, base, early_movers_add_to_buffer, part, name, kNoText, size);
})
