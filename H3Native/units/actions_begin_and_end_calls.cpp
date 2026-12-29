// Functions for the actions of characters: how they begin, go on and end (boarding vehicles, climbing, hitting, putting up turrets and
// others).
//
// They call other functions of the game or change its memory, in the same order as the original.
// H3Native/README.md explains how to read these functions; names are guesses.

#include "game/game_state_layout.h"
#include "game/match_news.h"
#include "objects/call_helpers.h"
#include "replace.h"
#include "types/motor_names.h"
#include "types/simulation_kinds.h"
#include "types/string_names.h"
#include "types/variables_objects.h"

#include <algorithm>
#include <bit>
#include <cmath>
#include <cstdint>

namespace names = h3::native::names;  // the game's own names for parts, animations and values

namespace simulation = h3::native::simulation;  // how this console works together with others

H3_GAME_FUNCTION(8209A080, object_get_origin);
H3_GAME_FUNCTION(8209B308, vector3d_normalize);
H3_GAME_FUNCTION(8209C9F8, teams_are_enemies);
H3_GAME_FUNCTION(8209CA90, teams_are_allied);
H3_GAME_FUNCTION(8209D600, collision_test_vector);
H3_GAME_FUNCTION(820A0538, unit_does_action);
H3_GAME_FUNCTION(820A1B48, object_get_orientation);
H3_GAME_FUNCTION(820A9548, vehicle_get_physics_type);
H3_GAME_FUNCTION(820AC748, object_try_and_get_and_verify_type);
H3_GAME_FUNCTION(820B5D30, unit_rider_in_seat);
H3_GAME_FUNCTION(820D0A78, actor_morph_into);
H3_GAME_FUNCTION(820DD5B0, motor_action_may_begin);
H3_GAME_FUNCTION(820DD8D8, motor_slot_interrupt);
H3_GAME_FUNCTION(820E2C20, object_wake);
H3_GAME_FUNCTION(820E3258, object_place_with_children);
H3_GAME_FUNCTION(820EDFF8, object_submit_action);
H3_GAME_FUNCTION(820F4318, object_placement_data_initialize);
H3_GAME_FUNCTION(820F43C8, object_cause_damage);
H3_GAME_FUNCTION(820F64D0, material_hit_find_effects);
H3_GAME_FUNCTION(820FC560, object_delete);
H3_GAME_FUNCTION(820FCF30, object_markers_get);
H3_GAME_FUNCTION(82102240, object_get_definition_of_record);
H3_GAME_FUNCTION(821031D8, unit_child_iterator_next);
H3_GAME_FUNCTION(8210F7E8, unit_get_damage_owner);
H3_GAME_FUNCTION(82122888, effects_start_three_at_place);
H3_GAME_FUNCTION(82122958, sound_play_three_at_point);
H3_GAME_FUNCTION(821C0A08, physics_body_get_material_effects);
H3_GAME_FUNCTION(821D9370, player_set_facing);
H3_GAME_FUNCTION(82277C80, give_medal);
H3_GAME_FUNCTION(822FB898, animation_channel_get_primary_keyframe_time);
H3_GAME_FUNCTION(82318F30, object_description_begin);
H3_GAME_FUNCTION(823195B0, object_new);
H3_GAME_FUNCTION(82324878, unit_stop_zoom);
H3_GAME_FUNCTION(82327BB0, unit_find_driver_and_gunner);
H3_GAME_FUNCTION(82328108, unit_take_equipment);
H3_GAME_FUNCTION(82328220, unit_drop_second_weapon);
H3_GAME_FUNCTION(8232ABD8, unit_melee_damage);
H3_GAME_FUNCTION(8232DBB8, unit_fade_reduce);
H3_GAME_FUNCTION(8232DFE0, unit_ask_to_change_seat);
H3_GAME_FUNCTION(82335928, object_attachment_add);
H3_GAME_FUNCTION(8233E620, motor_submit_task);
H3_GAME_FUNCTION(8234AE28, weapon_has_sword_charge_trigger);
H3_GAME_FUNCTION(823549A8, unit_begin_plain_task);
H3_GAME_FUNCTION(82354EE0, unit_plays_animation_named);
H3_GAME_FUNCTION(82355EC8, motor_find_slot_of_action);
H3_GAME_FUNCTION(823619D0, animation_channel_get_keyframe_state);
H3_GAME_FUNCTION(82361F60, unit_change_seat_animation);
H3_GAME_FUNCTION(82378FC8, unit_may_board_seat);
H3_GAME_FUNCTION(82379780, action_vehicle_ejection_ended);
H3_GAME_FUNCTION(82379C18, action_open_begin);
H3_GAME_FUNCTION(8237A1A0, unit_begin_melee);
H3_GAME_FUNCTION(8237BF38, action_vault_or_hoist_ended);
H3_GAME_FUNCTION(8237C308, action_berserk_ended);
H3_GAME_FUNCTION(8237C368, unit_deploy_turret);
H3_GAME_FUNCTION(8237C958, emit_ai_animation_begin);
H3_GAME_FUNCTION(8237CFD0, action_infection_spew_ended);
H3_GAME_FUNCTION(8237E9A8, unit_holster_weapon);
H3_GAME_FUNCTION(823A9FD8, player_rules_changed);
H3_GAME_FUNCTION(823ABA70, unit_tell_boarding);
H3_GAME_FUNCTION(823ABC40, unit_tell_melee);
H3_GAME_FUNCTION(82473780, unit_find_first_person_animation);
H3_GAME_FUNCTION(8251A030, actor_set_vehicle_to_enter);
H3_GAME_FUNCTION(82527FE8, swarm_source_spawn);
H3_GAME_FUNCTION(825281E0, swarm_target_end);
H3_GAME_FUNCTION(82545C50, actor_turret_was_deployed);

namespace
{
    using namespace h3::native::objects::call_helpers;
    namespace match_news = h3::native::game::match_news;
    namespace motor_tasks = h3::native::motor_tasks;
    namespace actions = h3::native::actions;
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
    constexpr uint32_t kMinusZero = 0x82000AA8;  // 0 with a minus sign
    constexpr uint32_t kMinusThree = 0x82001FE0;  // -3
    constexpr uint32_t kThreeFifths = 0x82022514;  // 0.6
    constexpr uint32_t kThreeTenths = 0x82022518;  // 0.3
    constexpr uint32_t kThree = 0x820242D4;  // 3
    constexpr uint32_t kTwo = 0x820242D8;  // 2
    constexpr uint32_t kOneAndAHalf = 0x82026484;  // 1.5
    constexpr uint32_t kFistAnimations = 0x82029208;  // four animations for a hit (12 bytes for each)
    constexpr uint32_t kFistNames = 0x82029210;  // the names of these animations
    constexpr uint32_t kMinusOne = 0x82032938;  // -1
    constexpr uint32_t kFifth = 0x8203385C;  // 0.2
    constexpr uint32_t kLookX = 0x8203AACC;  // 1 (nine numbers: a turn that turns nothing)
    constexpr uint32_t kLookY = 0x8203AAD0;  // 0
    constexpr uint32_t kLookZ = 0x8203AAD4;  // 0
    constexpr uint32_t kUpX = 0x8203AAE4;  // 0
    constexpr uint32_t kUpY = 0x8203AAE8;  // 0
    constexpr uint32_t kUpZ = 0x8203AAEC;  // 1
    constexpr uint32_t kNoColor = 0x8203AB18;  // three numbers for effects, all nothing
    constexpr uint32_t kAnyMaterial = 0x827832DC;  // "any material"
}

// Says whether a character that is moved by the computer may board a seat of an enemy vehicle: not if a friend sits there, and not if
// somebody else is boarding it already.
//   In:  r3 unit: the character
//        r4 the vehicle
//        r5 seat: the seat that would be taken (2 bytes)
//   Out: r3 = 1 or 0; always 1 for players
H3_REPLACE_INT(82378FC8, unit_may_board_seat, {
    constexpr uint32_t kActor = 364, kSide = 376, kPlayer = 380;     // in the data of a character: the mind that moves it, its side, its player
    constexpr uint32_t kBipedsVehiclesCreatures = 0x1003;            // kinds of objects, one bit each: only these have a side
    constexpr uint32_t kSeats = 676, kSeatSize = 228;                // in the tag of a vehicle
    constexpr uint32_t kIsBoardingSeat = 1 << 11, kSeatToTake = 66;  // in a seat: others are boarded from it, and which seat they lose
    const uint32_t unit = ctx.r3.u32, vehicle = ctx.r4.u32;
    const int32_t seat = int16_t(ctx.r5.u32);
    GuestFrame frame(ctx, base, 80);
    // Players have no such mind: they may board whom they want
    if (Load32(Data(ctx, unit) + kActor) == kNone)
        return 1;
    const uint32_t data = Data(ctx, vehicle), definition = TagData(Load32(data));
    auto sideOf = [&](uint32_t object) {
        const uint32_t character = Call(ctx, base, object_try_and_get_and_verify_type, object, kBipedsVehiclesCreatures);
        return character != 0 ? Load32(character + kSide) : kNone;
    };
    const uint32_t side = sideOf(unit);

    // Go through the characters that sit in the vehicle or hang on it: {the vehicle, +4 the rider, +8 its seat (2 bytes), +12 who comes next}
    const uint32_t search = frame.Address(0), riderAt = search + 4, riderSeatAt = search + 8;
    Store32(search, vehicle);
    Store32(riderAt, kNone);
    Store16(riderSeatAt, kNone);
    Store32(search + 12, Load32(data + 12));
    while (const uint32_t rider = Call(ctx, base, unit_child_iterator_next, search))
    {
        const int32_t riderSeat = Short(riderSeatAt);
        if (riderSeat == seat)
        {
            // Somebody sits in this seat: friend or enemy?
            const uint32_t riderSide = sideOf(Load32(riderAt));
            if (!True(Call(ctx, base, teams_are_enemies, side, riderSide)) || True(Call(ctx, base, teams_are_allied, side, riderSide)))
                return 0;
        }
        else if (riderSeat != -1)
        {
            // Is this one boarding the same seat? A player on such a place always counts, another character only while it really boards
            const uint32_t itsSeat = Load32(definition + kSeats) + uint32_t(riderSeat) * kSeatSize;
            if ((Load32(itsSeat) & kIsBoardingSeat) != 0 && Short(itsSeat + kSeatToTake) == seat
                && (Load32(rider + kPlayer) != kNone || True(Call(ctx, base, unit_does_action, Load32(riderAt), actions::kVehicleBoard))))
                return 0;
        }
    }
    return 1;
})

// A character that hangs on an enemy vehicle begins to throw out the one who sits there. For this there are medals, and a message for
// all.
//   In:  r3 unit: the character
//   Out: r3 = 1 if it begins
H3_REPLACE_INT(82379160, action_vehicle_board_begin, {
    constexpr uint32_t kCharactersAndVehicles = 0x1003;            // kinds of objects, one bit for each
    constexpr uint32_t kAccepted = 2;                              // the answer to a wish
    constexpr uint32_t kSeatBytes = 228, kIsBoardingSeat = 1 << 11, kThrowsOut = 1 << 13, kIsDriversSeat = 1 << 2;
    // Kinds of vehicles, one bit for each: tank, jeep, plane and flying machine; boat, small one and mongoose
    constexpr uint32_t kForFirstMedal = 0x10B, kForSecondMedal = 0x94, kFirstMedal = 35, kSecondMedal = 36;
    constexpr uint32_t kFirstMessage = 52, kSecondMessage = 53;
    const uint32_t unit = ctx.r3.u32, data = Data(ctx, unit), vehicle = Load32(data + 16);
    const auto IsUnit = [&](uint32_t itsData) { return (ShiftBit(Signed8(Load8(itsData + 154))) & kCharactersAndVehicles) != 0; };
    if (vehicle == kNone)
        return 0;
    const uint32_t vehicleData = Data(ctx, vehicle);
    if (!IsUnit(vehicleData))
        return 0;
    GuestFrame frame(ctx, base, 256);

    // The place on the outside where it hangs, and the seat that belongs to it
    const uint32_t tag = TagData(Load32(vehicleData)), seat = Load32(tag + 676) + SignedShort(data + 582) * kSeatBytes;
    const auto Boards = [&] {
        if (True(Call(ctx, base, unit_does_action, unit, actions::kVehicleBoard)) || (Load32(seat) & kIsBoardingSeat) == 0)
            return false;
        const uint32_t boarded = Load16(seat + 66);
        if (boarded == 0xFFFF || !True(Call(ctx, base, unit_may_board_seat, unit, vehicle, boarded)))
            return false;
        // Ask the character to change its state: {+0 at once?, +1, +4 how important, +8 the state}
        const uint32_t wish = frame.Address(64);
        Store8(wish + 1, 0);
        Store8(wish, 1);
        Store32(wish + 8, actions::kVehicleBoard);
        Store32(wish + 4, motor_tasks::kBipedVehicleBoard);
        return Call(ctx, base, motor_submit_task, unit, wish) == kAccepted;
    };
    if (!Boards())
        return 0;
    Store8(data + 682, 0);
    Call(ctx, base, unit_tell_boarding, unit);

    const uint32_t rider = Call(ctx, base, unit_rider_in_seat, vehicle, uint32_t(Load16(seat + 66))), player = Load32(data + 380);
    if (rider != kNone && player != kNone)
    {
        // What kind of vehicle is it? If it stands on another one, the lowest counts
        uint32_t kind = 11;
        for (uint32_t current = vehicle; current != kNone;)
        {
            const uint32_t itsData = Data(ctx, current);
            if (IsUnit(itsData))
                kind = Call(ctx, base, vehicle_get_physics_type, current);
            current = Load32(itsData + 16);
        }
        // A medal for the player
        uint32_t message = kNone;
        const auto GiveMedal = [&](uint32_t medal, uint32_t itsMessage) {
            const uint32_t mark = frame.Address(0);
            Store32(mark, 0);
            Call(ctx, base, give_medal, medal, player & 0xFFFF, player, kNone, mark);
            message = itsMessage;
        };
        if ((ShiftBit(kind) & kForFirstMedal) != 0)
            GiveMedal(kFirstMedal, kFirstMessage);
        if ((ShiftBit(kind) & kForSecondMedal) != 0)
            GiveMedal(kSecondMedal, kSecondMessage);
        // And a message for all, if another player was thrown out: "... boarded the vehicle of ..."
        const auto TeamOf = [&](uint32_t who) { return Load32(TlsElement(ctx, kPlayers, who, 880) + 312); };
        if (message != kNone && Load8(TlsSlot(ctx, kGame) + 20) != simulation::kClient)
            if (const uint32_t riderData = Data(ctx, rider); IsUnit(riderData) && Load32(riderData + 380) != kNone)
            {
                const uint32_t event = frame.Address(16), playerNow = Load32(data + 380), other = Load32(riderData + 380);
                match_news::Send(ctx, base, event,
                    { .kind = match_news::kAnyGame, .which = message, .player = playerNow, .team = TeamOf(playerNow), .otherPlayer = other,
                        .otherTeam = TeamOf(other) });
            }
    }

    // It takes the driver's place: the vehicle changes over to it, and a player's camera looks where the vehicle does
    if ((Load32(seat) & kThrowsOut) != 0)
        if (const uint32_t boarded = SignedShort(seat + 66); (Load32(Load32(tag + 676) + boarded * kSeatBytes) & kIsDriversSeat) != 0)
        {
            Call(ctx, base, unit_ask_to_change_seat, vehicle, boarded, 0u, 0u, 0u);
            if (const uint32_t playerNow = Load32(data + 380); playerNow != kNone)
                Call(ctx, base, player_set_facing, playerNow, vehicleData + 400);
        }
    Call(ctx, base, unit_find_driver_and_gunner, vehicle);
    return 1;
})

// A character is thrown out of a vehicle.
//   In:  r3 unit: the character
//        r4 the action: +4 thrown hard, +5 at once
//   Out: r3 = 1 if it begins
H3_REPLACE_INT(823796A0, action_vehicle_ejection_begin, {
    const uint32_t unit = ctx.r3.u32, action = ctx.r4.u32;
    GuestFrame frame(ctx, base, 112);
    const uint32_t data = Data(ctx, unit);
    // It must sit in something: +16 the vehicle, +582 the seat
    if (Load32(data + 16) == kNone || Load16(data + 582) == 0xFFFF)
        return 0;
    const uint32_t vehicle = Load32(data + 16);
    // At once: an ejection that is going on already is stopped, so that this one can begin
    if (Load8(action + 5) != 0)
    {
        const uint32_t slotOfAction = Call(ctx, base, motor_find_slot_of_action, unit, actions::kVehicleEjection);
        if (slotOfAction != 0)
            Call(ctx, base, motor_slot_interrupt, unit, slotOfAction, 1u);
    }
    const uint32_t isHard = Load8(action + 4);
    // The request: {there is one, +1 at once, +4 the task, +8 the action, +12 thrown hard, +13 at once}
    Store8(frame.Address(1), 0);
    Store8(frame.Address(12), isHard);
    Store8(frame.Address(13), Load8(action + 5));
    Store32(frame.Address(8), actions::kVehicleEjection);
    Store32(frame.Address(4), motor_tasks::kBipedVehicleEjection);
    Store8(frame.Address(0), 1);
    const uint32_t accepted = Call(ctx, base, motor_submit_task, unit, frame.Address(0));
    if (accepted != 0)
    {
        // Now somebody else may be the driver, or nobody
        Call(ctx, base, unit_find_driver_and_gunner, vehicle);
        return 1;
    }
    return 0;
})

// A player was thrown out of a vehicle: for two seconds this player can't board again.
//   In:  r3 unit: the character
// (name unconfirmed)
H3_REPLACE_INT(82379780, action_vehicle_ejection_ended, {
    const uint32_t unit = ctx.r3.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 16);
    const uint32_t playerHandle = Load32(Data(ctx, unit) + 380);
    // A character of the computer has no such rule
    if (playerHandle == kNone)
        return unit;
    // The leading console decides this, and tells the others
    if (Load8(TlsSlot(ctx, kGame) + 20) == simulation::kClient)
        return unit;
    const double seconds = Real(kTwo);
    const uint32_t player = TlsElement(ctx, kPlayers, playerHandle, 880);
    // Bit 10: this player may not board; +668 for how many ticks
    Store32(player + 4, Load32(player + 4) | 1024);
    const uint32_t ticksPerSecond = SignedShort(TlsSlot(ctx, kGameTime) + 4);
    const double half = Real(kHalf);
    // Round it to the nearest whole number
    Store16(player + 668, ToWhole(Single(ToReal(ticksPerSecond) * seconds + half)));
    // So that it is sent to the other consoles
    return Call(ctx, base, player_rules_changed, Signed16(playerHandle), 4096u);
})

// Goes on with being thrown out, until the animation is over.
//   In:  r3 unit: the character
//   Out: r3 = 1 while it goes on
H3_REPLACE_INT(82379868, action_vehicle_ejection_update, {
    const uint32_t unit = ctx.r3.u32;
    GuestFrame frame(ctx, base, 32);
    const uint32_t isPlaying = Call(ctx, base, unit_plays_animation_named, unit, 185u);
    if (!True(isPlaying))
        Call(ctx, base, action_vehicle_ejection_ended, unit);
    return isPlaying;
})

// A character gets out of a vehicle and lets go of it completely.
//   In:  r3 unit: the character
//        r4 the action: +5 whether it also forgets that it wanted to get in
//   Out: r3 = 1 if it begins
H3_REPLACE_INT(823798B0, action_vehicle_exit_and_detach_begin, {
    const uint32_t unit = ctx.r3.u32, action = ctx.r4.u32;
    GuestFrame frame(ctx, base, 96);
    // The order to get in would let it climb in again at once
    const uint32_t forgetsVehicle = Load8(action + 5);
    Store8(frame.Address(0), 0);
    Store8(frame.Address(1), 0);
    if (forgetsVehicle != 0)
    {
        const uint32_t actor = Load32(Data(ctx, unit) + 364);
        if (actor != kNone)
            Call(ctx, base, actor_set_vehicle_to_enter, actor, kNone, 0u);
    }
    // The request: {there is one, +1 at once, +4 the task, +8 the action, +12 it lets go, +13 .., +14 .., +15 ..}
    Store8(frame.Address(13), 0);
    Store8(frame.Address(14), 0);
    Store32(frame.Address(8), actions::kVehicleExitAndDetach);
    Store32(frame.Address(4), motor_tasks::kBipedVehicleExit);
    Store8(frame.Address(12), 1);
    Store8(frame.Address(15), 1);
    Store8(frame.Address(0), 1);
    const uint32_t accepted = Call(ctx, base, motor_submit_task, unit, frame.Address(0));
    return (accepted != 0 ? 1u : 0u);
})

// A flying creature begins to fly.
//   In:  r3 unit: the creature
//        r4 the action: +4 how
//   Out: r3 = 1 if it begins
H3_REPLACE_INT(82379970, action_takeoff_begin, {
    const uint32_t unit = ctx.r3.u32, action = ctx.r4.u32;
    GuestFrame frame(ctx, base, 80);
    // The request: {there is one, +1 at once, +4 the task, +8 the action, +12 how}
    Store8(frame.Address(12), Load8(action + 4));
    Store8(frame.Address(1), 0);
    Store32(frame.Address(8), actions::kTakeoff);
    Store32(frame.Address(4), motor_tasks::kBipedGroundTakeoffSubmit);
    Store8(frame.Address(0), 1);
    // 0: it can't fly now. The other numbers are leftovers in registers that are handed on
    const uint32_t accepted = Call(ctx, base, motor_submit_task, unit, frame.Address(0));
    return (accepted != 0 ? 1u : 0u);
})

// A flying creature begins to land, at a place with a direction.
//   In:  r3 unit: the creature
//        r4 the action: +4 the place, +16 the direction
//   Out: r3 = 1 if it begins
H3_REPLACE_INT(82379A60, action_land_begin, {
    const uint32_t unit = ctx.r3.u32, action = ctx.r4.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 80);
    // The request: {there is one, +1 at once, +4 the task, +8 the action, +12 there is a place, +16 the place, +28 the direction, +40 0}
    Store32(frame.Address(8), actions::kLand);
    StoreFloat(frame.Address(40), Real(kZero));
    Store8(frame.Address(1), 0);
    Store32(frame.Address(4), motor_tasks::kBipedFlyingLand);
    const uint32_t position = action + 4;
    const uint32_t direction = action + 16;
    // These are addresses in the action, so this is always so
    if (position != 0 && direction != 0)
    {
        // Copy the place and the direction, three numbers each
        const uint32_t x = Load32(action + 4);
        Store8(frame.Address(12), 1);
        Store32(frame.Address(16), x);
        const uint32_t z = Load32(action + 12);
        Store32(frame.Address(20), Load32(action + 8));
        Store32(frame.Address(24), z);
        Store32(frame.Address(28), Load32(action + 16));
        Store32(frame.Address(32), Load32(action + 20));
        Store32(frame.Address(36), Load32(action + 24));
    }
    else
    {
        Store8(frame.Address(12), 0);
    }
    Store8(frame.Address(0), 1);
    const uint32_t accepted = Call(ctx, base, motor_submit_task, unit, frame.Address(0));
    return (accepted != 0 ? 1u : 0u);
})

// A creature that climbs lets go of the wall.
//   In:  r3 unit: the creature
//        r4 the action: +8 the place, +20 the direction
//   Out: r3 = 1 if it begins
H3_REPLACE_INT(82379B90, action_climb_detach_begin, {
    const uint32_t unit = ctx.r3.u32, action = ctx.r4.u32;
    GuestFrame frame(ctx, base, 80);
    // The request: {there is one, +1 at once, +4 the task, +8 the action, +16 the place, +28 the direction}
    Store8(frame.Address(1), 0);
    Store32(frame.Address(28), Load32(action + 20));
    Store32(frame.Address(8), actions::kClimbDetach);
    const uint32_t directionZ = Load32(action + 28);
    Store32(frame.Address(32), Load32(action + 24));
    Store32(frame.Address(36), directionZ);
    Store32(frame.Address(4), motor_tasks::kBipedPerchDetach);
    Store8(frame.Address(0), 1);
    Store32(frame.Address(16), Load32(action + 8));
    Store32(frame.Address(20), Load32(action + 12));
    Store32(frame.Address(24), Load32(action + 16));
    // Only a leftover in a register that is handed on
    const uint32_t accepted = Call(ctx, base, motor_submit_task, unit, frame.Address(0));
    return (accepted != 0 ? 1u : 0u);
})

// Something opens or closes, such as a turret that unfolds.
//   In:  r3 unit: the thing
//        r4 the action: +4 and +5 how
//   Out: r3 = 1 if it begins at once
H3_REPLACE_INT(82379C18, action_open_begin, {
    const uint32_t unit = ctx.r3.u32, action = ctx.r4.u32;
    GuestFrame frame(ctx, base, 80);
    // The request: {there is one, +1 at once, +4 the task, +8 the action, +12 and +13 as in the action}
    const uint32_t first = Load8(action + 4);
    const uint32_t second = Load8(action + 5);
    Store8(frame.Address(12), first);
    Store8(frame.Address(13), second);
    Store8(frame.Address(1), 0);
    Store32(frame.Address(8), actions::kOpen);
    Store32(frame.Address(4), motor_tasks::kVehicleOpen);
    Store8(frame.Address(0), 1);
    const uint32_t accepted = Call(ctx, base, motor_submit_task, unit, frame.Address(0));
    // 2: it goes on for a while, so it has begun
    return ((accepted - 2) == 0 ? 1u : 0u);
})

// A character begins to turn a vehicle over that lies on its back.
//   In:  r3 unit: the character
//        r4 the action: +4 the vehicle
//   Out: r3 = 1 if it begins
H3_REPLACE_INT(82379CE8, action_vehicle_flip_begin, {
    const uint32_t unit = ctx.r3.u32, action = ctx.r4.u32;
    GuestFrame frame(ctx, base, 80);
    // The request: {there is one, +1 at once, +4 the task, +8 the action, +12 the vehicle}
    Store32(frame.Address(12), Load32(action + 4));
    Store8(frame.Address(1), 0);
    Store32(frame.Address(8), actions::kVehicleFlip);
    Store32(frame.Address(4), motor_tasks::kVehicleFlip);
    Store8(frame.Address(0), 1);
    // 0: this isn't possible now. The other numbers are leftovers in registers that are handed on
    const uint32_t accepted = Call(ctx, base, motor_submit_task, unit, frame.Address(0));
    return (accepted != 0 ? 1u : 0u);
})

// A character begins to stand with its back to a wall, hidden behind it.
//   In:  r3 unit: the character
//        r4 the action: +4 the side, +8 to +24 the place and the direction, +28 a number
//   Out: r3 = 1 if it begins
H3_REPLACE_INT(82379D48, action_wall_lean_begin, {
    const uint32_t unit = ctx.r3.u32, action = ctx.r4.u32;
    GuestFrame frame(ctx, base, 80);
    // The request: {there is one, +1 at once, +4 the task, +8 the action, +12 the side, +16 the place, +24 the direction, +36 the number}
    const uint32_t number = Load16(action + 28);
    Store8(frame.Address(1), 0);
    const uint32_t side = Load32(action + 4);
    Store16(frame.Address(36), number);
    Store32(frame.Address(12), side);
    Store32(frame.Address(8), actions::kWallLean);
    // From here on the place (two numbers) and the direction (three numbers) are copied
    const uint32_t y = Load32(action + 12);
    Store32(frame.Address(16), Load32(action + 8));
    Store32(frame.Address(20), y);
    Store32(frame.Address(4), motor_tasks::kBipedBunkerClose);
    Store8(frame.Address(0), 1);
    Store32(frame.Address(24), Load32(action + 16));
    Store32(frame.Address(28), Load32(action + 20));
    Store32(frame.Address(32), Load32(action + 24));
    // Only a leftover in a register that is handed on
    const uint32_t accepted = Call(ctx, base, motor_submit_task, unit, frame.Address(0));
    return (accepted != 0 ? 1u : 0u);
})

// A character that stands behind a wall leans out to shoot.
//   In:  r3 unit: the character
//        r4 the action: +4 the side, +8 to +24 the place and the direction, +28 a number
//   Out: r3 = 1 if it begins
H3_REPLACE_INT(82379DD8, action_wall_lean_open_begin, {
    const uint32_t unit = ctx.r3.u32, action = ctx.r4.u32;
    GuestFrame frame(ctx, base, 80);
    // The same request as for standing behind the wall (above), with the task for leaning out
    const uint32_t number = Load16(action + 28);
    Store8(frame.Address(1), 0);
    const uint32_t side = Load32(action + 4);
    Store16(frame.Address(36), number);
    Store32(frame.Address(12), side);
    Store32(frame.Address(8), actions::kWallLeanOpen);
    // From here on the place (two numbers) and the direction (three numbers) are copied
    const uint32_t y = Load32(action + 12);
    Store32(frame.Address(16), Load32(action + 8));
    Store32(frame.Address(20), y);
    Store32(frame.Address(4), motor_tasks::kBipedBunkerOpen);
    Store8(frame.Address(0), 1);
    Store32(frame.Address(24), Load32(action + 16));
    Store32(frame.Address(28), Load32(action + 20));
    Store32(frame.Address(32), Load32(action + 24));
    // Only a leftover in a register that is handed on
    const uint32_t accepted = Call(ctx, base, motor_submit_task, unit, frame.Address(0));
    return (accepted != 0 ? 1u : 0u);
})

// Does nothing.
H3_REPLACE_INT(8237A044, unused_function_8237a044, {
    return ctx.r3.u32;
})

// Does nothing.
H3_REPLACE_INT(8237A0B8, unused_function_8237a0b8, {
    return ctx.r3.u32;
})

// Chooses one of four animations for a hit by chance, among those that the weapon has.
//   In:  r3 unit: the character
//   Out: r3 = the entry of the animation, or 0 if there is none
H3_REPLACE_INT(8237A0C0, unit_choose_melee_animation, {
    const uint32_t unit = ctx.r3.u32;
    GuestFrame frame(ctx, base, 96);
    constexpr uint32_t kBlows = 4, kEntryBytes = 12;
    // Note which of the four the weapon in the hand has (the arms as the player sees them must know the animation)
    const uint32_t possible = frame.Address(0);
    uint32_t count = 0;
    for (uint32_t i = 0; i < kBlows; ++i)
        if (Call(ctx, base, unit_find_first_person_animation, unit, Load32(kFistNames + i * kEntryBytes)) != 0)
            Store32(possible + count++ * 4, i);
    if (count == 0)
        return 0;
    // One of them by chance. The numbers come from the game's own row, which is the same each time a film is played
    const uint32_t chosen = NextRandomBelow(TlsSlot(ctx, tls::kRandomState), int32_t(count));
    return kFistAnimations + Load32(possible + chosen * 4) * kEntryBytes;
})

// A player begins to hit with the weapon in the hand. Some weapons can't do this, and not during another hit that has only begun.
//   In:  r3 the player's character; r4 the action {.., +4 and +6 (short) the kind of hit, +8 (byte) it is allowed in any case,
//        +9 (byte) handed on, +12 the target}
//   Out: r3 = 1 if it begins
H3_REPLACE_INT(8237AA50, action_melee_player_begin, {
    // Of a character: +362 (short) where its hits are noted, +372 (byte) bits, +380 its player, +602 (byte) which hand, +608 its weapons
    // What is noted about hits: +60 the running one or NONE, +66 (byte) how far it is, +68 (byte) from where on another one may follow
    constexpr uint32_t kCantHit = 1 << 9 | 1 << 13;
    const uint32_t unit = ctx.r3.u32, action = ctx.r4.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 64);
    const uint32_t data = Data(ctx, unit), hits = data + SignedShort(data + 362);

    // Can one hit with the weapon in the hand? With none: yes. Else not while it fires or loads (1 and 2), except for swords
    const auto WeaponAllowsIt = [&] {
        const uint32_t hand = Signed8(Load8(data + 602));
        const uint32_t weapon = hand != kNone ? Load32(data + 608 + hand * 4) : kNone;
        if (weapon == kNone)
            return true;
        const uint32_t weaponData = Data(ctx, weapon);
        if ((Load32(TagData(Load32(weaponData)) + 428) & kCantHit) != 0)
            return false;
        if (True(Call(ctx, base, weapon_has_sword_charge_trigger, weapon)))
            return true;
        const int32_t doesNow = int8_t(Load8(weaponData + 540));
        return doesNow != 1 && doesNow != 2;
    };
    bool canBegin = WeaponAllowsIt();
    // Nothing more important may be going on
    if ((Load8(data + 372) & 1) != 0 || !True(Call(ctx, base, motor_action_may_begin, unit, actions::kMeleePlayer, 4u)))
        canBegin = false;
    // During a hit: only when its first part is over
    if (True(Call(ctx, base, unit_does_action, unit, actions::kMeleePlayer)))
    {
        const int32_t mayFollowFrom = int8_t(Load8(hits + 68));
        if (Load32(hits + 60) == kNone || mayFollowFrom == -1 || int8_t(Load8(hits + 66)) < mayFollowFrom)
            canBegin = false;
    }
    // A player who has just done something else has to wait
    const uint32_t player = Load32(data + 380);
    if (player != kNone && int8_t(Load8(TlsElement(ctx, kPlayers, player, 880) + 61)) > 0 && Load8(action + 8) == 0)
        canBegin = false;
    if (!canBegin)
        return 0;

    // The weapon in the left hand must go first, if there is one
    Call(ctx, base, unit_begin_plain_task, unit, actions::kSecondaryWeaponDrop);
    Call(ctx, base, unit_stop_zoom, unit, 0u);
    if (!True(Call(ctx, base, unit_begin_melee, unit, SignedShort(action + 4), Load32(action + 12), uint32_t(Load8(action + 9)),
            SignedShort(action + 6))))
        return 0;
    Store32(hits + 104, kNone);
    Call(ctx, base, unit_tell_melee, unit, Load32(action + 12), SignedShort(action + 4), SignedShort(action + 6));
    // Whoever is hard to see can be seen better now
    ctx.f1.f64 = Real(kThreeFifths);
    ctx.f2.f64 = Real(kZero);
    Call(ctx, base, unit_fade_reduce, unit);
    return 1;
})

// A hit of a player is stopped: its target is forgotten.
//   In:  r3 unit: the player's character
H3_REPLACE_INT(8237AF10, action_melee_player_interrupted, {
    const uint32_t unit = ctx.r3.u32;
    const uint32_t data = Data(ctx, unit);
    Store32(SignedShort(data + 362) + data + 60, kNone);
    return ctx.r3.u32;
})

// A large creature smashes something in front of it. At one moment the thing is thrown away: straight, to the left or to the right.
// There is damage, and effects and sounds that fit the two materials.
//   In:  r3 unit: the creature
//   Out: r3 = always 1
H3_REPLACE_INT(8237B868, action_smash_update, {
    const uint32_t unit = ctx.r3.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 368);
    const uint32_t data = Data(ctx, unit);
    const uint32_t definition = TagData(Load32(data));

    // What is kept for this action: +20 to which side, +24 the thing, +28 how many ticks until the hit arrives
    const uint32_t record = data + SignedShort(data + 362);
    const uint32_t ticksLeft = Load16(record + 28) - 1;
    Store16(record + 28, ticksLeft);
    if (int16_t(ticksLeft) != 0)
        return 1;
    // Does the thing still exist?
    const uint32_t target = Load32(record + 24);
    if (target == kNone)
        return 1;
    const uint32_t targetData = Call(ctx, base, object_try_and_get_and_verify_type, target, kNone);
    if (targetData == 0)
        return 1;
    const uint32_t targetDefinition = TagData(Load32(targetData));
    // If it is fixed to another one, that is the one with a body
    uint32_t outermost = target;
    for (uint32_t parent = target; parent != kNone; parent = Load32(Data(ctx, parent) + 16))
        outermost = parent;
    const uint32_t outermostData = Data(ctx, outermost);

    // Where the creature looks, without up and down
    const double zero = Real(kZero);
    const uint32_t direction = frame.Address(16);
    Store32(direction, Load32(data + 96));
    Store32(direction + 4, Load32(data + 100));
    StoreFloat(direction + 8, zero);
    Call(ctx, base, vector3d_normalize, direction);
    if (ctx.f1.f64 == zero)
        return 1;
    const double lookX = Real(direction);
    const double lookY = Real(direction + 4);

    // The thing must be in front of the creature
    const uint32_t targetPlace = frame.Address(32);
    const uint32_t place = frame.Address(48);
    Call(ctx, base, object_get_origin, target, targetPlace);
    Call(ctx, base, object_get_origin, unit, place);
    const double toX = Single(Real(targetPlace) - Real(place));
    const double toY = Single(Real(targetPlace + 4) - Real(place + 4));
    const double toZ = Single(Real(targetPlace + 8) - Real(place + 8));
    if (!(Single(toX * lookX + Single(toZ * Real(direction + 8) + Single(toY * lookY))) > zero))
        return 1;

    // Which way it flies: straight on, or to the left or the right and only a bit straight on. Always up, too
    const uint32_t side = Signed8(Load8(record + 20));
    if (int32_t(side) < 1)
    {
        StoreFloat(direction, Single(lookX * Real(kThree)));
        StoreFloat(direction + 4, Single(lookY * Real(kThree)));
    }
    else if (int32_t(side) < 3)
    {
        const double sideways = side == 1 ? Real(kThree) : Real(kMinusThree);
        StoreFloat(direction, Single(lookX * Real(kThreeTenths) + Single(-lookY * sideways)));
        StoreFloat(direction + 4, Single(lookY * Real(kThreeTenths) + Single(lookX * sideways)));
    }
    StoreFloat(direction + 8, Real(kOneAndAHalf));
    auto copyVector = [](uint32_t to, uint32_t from) {
        for (uint32_t i = 0; i < 12; i += 4)
            Store32(to + i, Load32(from + i));
    };
    const uint32_t push = frame.Address(32);  // the same with length 1
    copyVector(push, direction);
    Call(ctx, base, vector3d_normalize, push);
    if (ctx.f1.f64 == zero)
        return 1;

    // The damage, if the creature's tag has one for this: who does it, where, and in which direction
    const double one = Real(kOne);
    if (Load32(definition + 596) != kNone)
    {
        const uint32_t damage = frame.Address(64);
        constexpr uint32_t kOwner = 8, kDoer = 20, kPlace = 36, kFrom = 48, kDirection = 60, kPush = 72, kStrength = 84, kKind = 136;
        constexpr uint32_t kSmash = 12;
        Store16(damage + 128, kNone);
        Call(ctx, base, object_placement_data_initialize, damage, unit);
        StoreFloat(damage + kStrength, one);
        Store8(damage + kKind, kSmash);
        Call(ctx, base, unit_get_damage_owner, unit, damage + kOwner);
        Store32(damage + kDoer, unit);
        Store32(damage, Load32(definition + 596));
        copyVector(damage + kPlace, place);
        copyVector(damage + kFrom, place);
        copyVector(damage + kDirection, direction);
        Call(ctx, base, vector3d_normalize, damage + kDirection);
        copyVector(damage + kPush, damage + kDirection);
        Call(ctx, base, object_cause_damage, damage, Load32(record + 24), kNone, kNone, kNone, 0u);
    }

    // Effects and sounds, if the tag wants them. They depend on the material of the thing, which its body for the physics knows
    if ((ShiftBit(SignedShort(definition)) & 1) == 0)
        return 1;
    const uint32_t bodyNumber = Load32(outermostData + 160);
    const uint32_t physicsTag = Load32(targetDefinition + 64);
    if (bodyNumber == kNone || physicsTag == kNone)
        return 1;
    const uint32_t materials = Load32(TagData(physicsTag) + 60);
    if (materials == kNone)
        return 1;
    // A body has parts, a part has shapes, and each shape has a material. Take the first shape
    const uint32_t body = Load32(Load32(kPhysicsBodies) + 68) + uint16_t(bodyNumber) * 144;
    const int32_t part = int8_t(Load8(body + 12));
    if (part < 0 || part >= int32_t(Load32(body + 36)))
        return 1;
    const uint32_t partAt = Load32(body + 32) + uint32_t(part) * 72;
    if (int32_t(Load32(partAt + 16)) <= 0)
        return 1;
    const uint32_t materialNumber = Signed8(Load8(Load32(partAt + 12)));
    if (materialNumber == kNone)
        return 1;
    // The effect goes back towards the creature
    for (uint32_t i = 0; i < 12; i += 4)
        StoreFloat(direction + i, Single(Real(push + i) * Real(kMinusOne)));
    const uint32_t materialAt = frame.Address(28);
    Store16(materialAt, Load16(kUsualMaterial));
    Call(ctx, base, physics_body_get_material_effects, materials, materialNumber, materialAt);

    // The tag has a list of effects for two materials that meet; the weaker of the two objects says how strong the effect is
    const uint32_t unitDefinition = TagData(Load32(data));
    const uint32_t strength = std::min(Load8(unitDefinition + 26), Load8(targetDefinition + 26));
    const uint32_t chosen = frame.Address(224);
    const uint32_t ground = data + 28;
    Store32(frame.Address(4), chosen);
    Call(ctx, base, material_hit_find_effects, 0u, place, Load32(unitDefinition + 140), Load16(kAnyMaterial), Load16(materialAt), 1u, 11u,
        strength);
    Call(ctx, base, effects_start_three_at_place, chosen, place, kNoColor, direction, ground, 0u);
    ctx.f1.f64 = one;
    Call(ctx, base, sound_play_three_at_point, chosen, place, 0u, direction, ground, unit);
    return 1;
})

// Climbing over or onto something is stopped: the same as at its normal end.
//   In:  r3 unit: the character
//   Out: r3 = what the called function leaves
H3_REPLACE_INT(8237BFD8, action_vault_or_hoist_interrupted, {
    const uint32_t unit = ctx.r3.u32;
    return Call(ctx, base, action_vault_or_hoist_ended, unit);
})

// At a marked moment of the animation in which a character gets furious, it puts its weapon away.
//   In:  r3 unit: the character
//        r5 keys: the marked moments: 1 for this one
//   Out: r3 = a leftover
H3_REPLACE_INT(8237C208, action_berserk_key, {
    const uint32_t unit = ctx.r3.u32, keys = ctx.r5.u32;
    const uint32_t data = Data(ctx, unit);
    // Noted at the beginning (+80): does it put its weapon away?
    if ((uint32_t(Load16(SignedShort(data + 362) + data + 80))) == 0)
        return unit;
    if ((keys & 1) == 0)
        return unit;
    return Call(ctx, base, unit_holster_weapon, unit, 0u);
})

// Does nothing.
H3_REPLACE_INT(8237C250, unused_function_8237c250, {
    return ctx.r3.u32;
})

// Getting furious is stopped: the weapon is put away now, if it wasn't yet.
//   In:  r3 unit: the character
//   Out: r3 = what the called function leaves
H3_REPLACE_INT(8237C258, action_berserk_interrupted, {
    const uint32_t unit = ctx.r3.u32;
    GuestFrame frame(ctx, base, 32);
    const uint32_t data = Data(ctx, unit);
    const uint32_t slotOfAction = Call(ctx, base, motor_find_slot_of_action, unit, actions::kBerserk);
    if (slotOfAction != 0 && (uint32_t(Load16(SignedShort(data + 362) + data + 80))) != 0)
    {
        const uint32_t definitionOfRecord = Call(ctx, base, object_get_definition_of_record, unit, slotOfAction);
        // The marked moment has not come yet
        if ((uint32_t(Load16(definitionOfRecord + 46)) & 1) != 0)
            Call(ctx, base, unit_holster_weapon, unit, 0u);
    }
    return Call(ctx, base, action_berserk_ended, unit);
})

// A character has become furious. Without a weapon, it gets other animations now.
//   In:  r3 unit: the character
//   Out: r3 = a leftover
H3_REPLACE_INT(8237C308, action_berserk_ended, {
    const uint32_t unit = ctx.r3.u32;
    const uint32_t data = Data(ctx, unit);
    uint32_t hasNoWeapon = 1;
    // 255: this hand is empty. +602 the first hand, +603 the second one
    if (Load8(data + 602) != 255)
        hasNoWeapon = 0;
    if (Load8(data + 603) != 255)
        hasNoWeapon = 0;
    if (!True(hasNoWeapon))
        return unit;
    return Call(ctx, base, unit_change_seat_animation, unit, names::kUnarmed, 0u, 1u);
})

// Does nothing.
H3_REPLACE_INT(8237C364, unused_function_8237c364, {
    return ctx.r3.u32;
})

// A character puts a turret on the ground: the thing in its hand disappears, and a real turret appears at this place, standing upright
// on the ground.
//   In:  r3 unit: the character
//   Out: r3 = a leftover
H3_REPLACE_INT(8237C368, unit_deploy_turret, {
    constexpr uint32_t kLetGo = 46, kUnfold = 18, kActionSize = 52;        // actions, and the size of an order to do one
    constexpr uint32_t kVehicles = 1 << 1;             // the marker "vehicle_root"; a kind of object
    const uint32_t unit = ctx.r3.u32, data = Data(ctx, unit), motor = data + SignedShort(data + 362);
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 928);
    const auto Finish = [&] {
        Store8(motor + 82, 1);
        return 0;
    };
    const auto BeginOrder = [&](uint32_t order, uint32_t action, uint32_t how) {
        for (uint32_t i = 0; i < kActionSize; i += 4)
            Store32(order + i, 0);
        Store32(order, action);
        Store8(order + 4, how);
    };
    // The thing in its hand, if a turret can be made of it
    const uint32_t hand = Signed8(Load8(data + 602)), weapon = hand != kNone ? Load32(data + 608 + hand * 4) : kNone;
    if (weapon == kNone)
        return Finish();
    const uint32_t turretTag = TagData(Load32(Data(ctx, weapon))) + 1164;
    if (Load32(turretTag) == kNone)
        return Finish();

    // Where will it stand, and where will it look?
    const uint32_t forward = frame.Address(0), place = frame.Address(16), up = frame.Address(32), foot = frame.Address(48);
    const uint32_t drop = frame.Address(272);
    BeginOrder(drop, 0, 0);
    // A marker {.., +60 forward, .., +84 up, +96 its place, ..}
    const uint32_t marker = frame.Address(96), count = Call(ctx, base, object_markers_get, weapon, names::kVehicleRoot, marker, 1u, 0u);
    if (int16_t(count) > 0)
    {
        // Look from the marker of the thing (a bit above it) straight down to the ground
        const uint32_t from = frame.Address(64), down = frame.Address(80), ground = frame.Address(336);
        StoreFloat(from, Real(marker + 96));
        StoreFloat(from + 4, Real(marker + 100));
        StoreFloat(from + 8, Single(Real(marker + 104) + Real(kFifth)));
        StoreFloat(down, Real(kMinusZero));
        StoreFloat(down + 4, Real(kMinusZero));
        StoreFloat(down + 8, Real(kMinusOne));
        Store16(ground + 32, kNone);
        Copy(forward, marker + 60, 12);
        Copy(up, marker + 84, 12);
        if (True(Call(ctx, base, collision_test_vector, h3::native::Whole{Load64(kLineTestSight)}, 0u, from, down, kNone, kNone, kNone,
            ground)))
        {
            // There, and upright
            Copy(place, ground + 8, 12);
            StoreFloat(forward + 8, Real(kZero));
            Store32(up, Load32(kUpX));
            Store32(up + 4, Load32(kUpY));
            Store32(up + 8, Load32(kUpZ));
            Call(ctx, base, vector3d_normalize, forward);
            if (ctx.f1.f64 == Real(kZero))
            {
                Store32(forward, Load32(kLookX));
                Store32(forward + 4, Load32(kLookY));
                Store32(forward + 8, Load32(kLookZ));
            }
        }
        else
        {
            // No ground there: at the height of the character's feet
            Call(ctx, base, object_get_origin, unit, foot);
            Call(ctx, base, object_get_orientation, unit, forward, up);
            Copy(place, marker + 96, 8);
            Store32(place + 8, Load32(foot + 8));
        }
    }
    else
    {
        // Without a marker: at the place of the thing, at the height of the character's feet
        Call(ctx, base, object_get_origin, weapon, place);
        Call(ctx, base, object_get_origin, unit, foot);
        Call(ctx, base, object_get_orientation, unit, forward, up);
        Store32(place + 8, Load32(foot + 8));
    }

    // The character lets go of the thing
    BeginOrder(drop, kLetGo, 1);
    if (!True(Call(ctx, base, object_submit_action, unit, drop)))
        return Finish();
    // The new turret
    const uint32_t description = frame.Address(432);
    Store16(description + 340, 0);
    Store8(description + 347, 0);
    Call(ctx, base, object_description_begin, description, Load32(turretTag), kNone, 0u);
    Copy(description + 28, place, 12);
    Copy(description + 40, forward, 12);
    Copy(description + 52, up, 12);
    const uint32_t turret = Call(ctx, base, object_new, description), actor = Load32(data + 364);
    if (turret == kNone || actor == kNone)
        return Finish();
    // For a computer-controlled character: it unfolds, and the character's squad gets to know about it
    if ((ShiftBit(Signed8(Load8(Data(ctx, turret) + 154))) & kVehicles) != 0)
    {
        const uint32_t unfold = frame.Address(208);
        BeginOrder(unfold, kUnfold, 0);
        Call(ctx, base, action_open_begin, turret, unfold);
    }
    Call(ctx, base, actor_turret_was_deployed, Load32(data + 364), turret);
    Call(ctx, base, object_delete, weapon);
    return Finish();
})

// A character begins to put a turret on the ground: its body gets the task to play the animation "deploy", at the place that the action says.
//   In:  r3 unit: the character
//        r4 action: {.., +4 (byte) 1 if there is a place, .., +8 the place}
//   Out: r3 = 1 if it begins at once
H3_REPLACE_INT(8237C718, action_deploy_turret_begin, {
    constexpr uint32_t kBeginsAtOnce = 2;  // kDeploy: the game's number for the name "deploy"
    const uint32_t unit = ctx.r3.u32, action = ctx.r4.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 96);
    // The request {(byte) 1, (byte) 0, +4 the task, +8 the action, +12 the way of standing, +16 the animation, +20 how many seconds it blends in,
    // +24 (byte) 1 if there is a place, (byte) 0, +28 the place}
    const uint32_t request = frame.Address(0);
    const bool hasPlace = Load8(action + 4) != 0;
    Store8(request, 1);
    Store8(request + 1, 0);
    Store32(request + 4, h3::native::motor_tasks::kBipedAnimation);
    Store32(request + 8, h3::native::actions::kDeployTurret);
    Store32(request + 12, h3::native::names::kCurrent);
    Store32(request + 16, names::kDeploy);
    StoreFloat(request + 20, Real(kFifth));
    Store8(request + 24, hasPlace ? 1 : 0);
    Store8(request + 25, 0);
    if (hasPlace)
        for (uint32_t at = 0; at < 12; at += 4)
            Store32(request + 28 + at, Load32(action + 8 + at));
    if (Call(ctx, base, motor_submit_task, unit, request) != kBeginsAtOnce)
        return 0;
    // No step of the action is done yet
    const uint32_t data = Data(ctx, unit);
    Store8(data + SignedShort(data + 362) + 82, 0);
    return 1;
})

// Goes on with putting up a turret: at the marked moment of the animation, or if this animation is gone, the turret appears.
//   In:  r3 unit: the character
//   Out: r3 = 1 while it goes on
H3_REPLACE_INT(8237C800, action_deploy_turret_update, {
    const uint32_t unit = ctx.r3.u32;
    GuestFrame frame(ctx, base, 32);
    const uint32_t slotOfAction = Call(ctx, base, motor_find_slot_of_action, unit, actions::kDeployTurret);
    if (slotOfAction != 0)
    {
        const uint32_t definitionOfRecord = Call(ctx, base, object_get_definition_of_record, unit, slotOfAction);
        const uint32_t keyframeState = Call(ctx, base, animation_channel_get_keyframe_state, unit, definitionOfRecord, 1u);
        // 1: the marked moment has been
        if (keyframeState != 1)
        {
            return 1u;
        }
    }
    Call(ctx, base, unit_deploy_turret, unit);
    return 0u;
})

// Putting up a turret ends. If the turret has not appeared yet, it does so now.
//   In:  r3 unit: the character
//   Out: r3 = a leftover
H3_REPLACE_INT(8237C888, action_deploy_turret_ended, {
    const uint32_t unit = ctx.r3.u32;
    const uint32_t data = Data(ctx, unit);
    if ((uint32_t(Load8(SignedShort(data + 362) + data + 82))) != 0)
        return unit;
    return Call(ctx, base, unit_deploy_turret, unit);
})

// Does nothing.
H3_REPLACE_INT(8237C8C0, unused_function_8237c8c0, {
    return ctx.r3.u32;
})

// A character begins a quick series of hits.
//   In:  r3 unit: the character
//   Out: r3 = 1 if it begins
H3_REPLACE_INT(8237C8C8, action_flurry_begin, {
    const uint32_t unit = ctx.r3.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 80);
    // The request: {there is one, +1 at once, +4 the task, +8 the action, +12 the way of standing, +16 the animation, +20 how many
    // seconds it blends in, +24 and +25 ..}
    Store32(frame.Address(8), actions::kFlurry);
    StoreFloat(frame.Address(20), Real(kFifth));
    Store32(frame.Address(4), motor_tasks::kBipedAnimation);
    Store8(frame.Address(1), 0);
    Store8(frame.Address(25), 0);
    Store8(frame.Address(24), 0);
    // "melee_flurry"
    Store32(frame.Address(16), 713);
    Store8(frame.Address(0), 1);
    // "combat"
    Store32(frame.Address(12), 138);
    const uint32_t accepted = Call(ctx, base, motor_submit_task, unit, frame.Address(0));
    return (accepted != 0 ? 1u : 0u);
})

// At a marked moment of a series of hits, one of them arrives.
//   In:  r3 unit: the character
//        r5 keys: the marked moments: 1 for this one
//   Out: r3 = a leftover
H3_REPLACE_INT(8237C940, action_flurry_key, {
    const uint32_t unit = ctx.r3.u32, keys = ctx.r5.u32;
    if ((keys & 1) == 0)
        return unit;
    return Call(ctx, base, unit_melee_damage, unit, 2u);
})

// Does nothing.
H3_REPLACE_INT(8237C954, unused_function_8237c954, {
    return ctx.r3.u32;
})

// A creature that lets out other creatures plays its animation for this. The time until they appear is taken from a marked moment in it.
//   In:  r3 unit: the creature
//        r4 record: what is known about the action: +72 the time
//   Out: r3 = 1 if it begins
H3_REPLACE_INT(8237C958, emit_ai_animation_begin, {
    constexpr uint32_t kTicksUntil = 72, kNotKnown = 0xFFFF;  // in the record, 2 bytes
    const uint32_t unit = ctx.r3.u32, record = ctx.r4.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 144);
    const double zero = Real(kZero);
    // Ask for the animation {1 and 0 (bytes), +4 the task, +8 the action, +12 the name of the way of moving, +16 the name of the animation, +20
    // where it begins, +24 and +25 (bytes) 0}
    const uint32_t question = frame.Address(16);
    Store8(question, 1);
    Store8(question + 1, 0);
    Store32(question + 4, motor_tasks::kBipedAnimation);
    Store32(question + 8, actions::kEmitAi);
    Store32(question + 12, names::kCurrent);
    Store32(question + 16, names::kEmitting);
    StoreFloat(question + 20, zero);
    Store8(question + 24, 0);
    Store8(question + 25, 0);
    if (Call(ctx, base, motor_submit_task, unit, question) == 0)
        return 0;
    // Does it play now? {the animations, .., +8 which one, .., +26 (byte) is on}
    const uint32_t slot = Call(ctx, base, motor_find_slot_of_action, unit, actions::kEmitAi);
    if (slot == 0 || Load32(slot) == kNone || Load32(slot + 8) == kNone || Load8(slot + 26) == 0)
        return 0;
    const uint32_t channel = Call(ctx, base, object_get_definition_of_record, unit, slot);
    if (Load16(record + kTicksUntil) == kNotKnown)
    {
        // From seconds to ticks, rounded. An animation without a marked moment: after one second
        Call(ctx, base, animation_channel_get_primary_keyframe_time, channel);
        const double seconds = ctx.f1.f64;
        const uint32_t ticksPerSecond = Load16(TlsSlot(ctx, kGameTime) + 4);
        const double ticks = Single(Single(double(int16_t(ticksPerSecond))) * seconds + Real(kHalf));
        Store16(record + kTicksUntil, seconds < zero ? ticksPerSecond : ToWhole(ticks));
    }
    return 1;
})

// A vehicle or a creature begins to let out a squad of the computer players. It opens first, if it can (the same task as in
// action_open_begin).
//   In:  r3 unit: the vehicle or creature
//        r4 the action: +4 which squad, +6 and +8 where in it, as squad_place_members wants it
//   Out: r3 = 1 if it begins
H3_REPLACE_INT(8237CA98, action_emit_ai_begin, {
    const uint32_t unit = ctx.r3.u32, action = ctx.r4.u32;
    GuestFrame frame(ctx, base, 96);
    const uint32_t group = Load16(action + 4);
    const uint32_t data = Data(ctx, unit);
    // +362: where the unit's motor keeps what it knows about the present action
    const uint32_t recordOffset = SignedShort(data + 362);
    const uint32_t record = recordOffset + data;
    Store16(record + 74, group);
    const uint32_t second = Load16(action + 6);
    Store16(record + 76, second);
    const uint32_t third = Load16(action + 8);
    // The time until they appear isn't known yet; emit_ai_animation_begin works it out
    Store16(record + 72, kNone);
    Store16(record + 78, third);
    Store8(frame.Address(1), 0);
    Store8(frame.Address(12), 0);
    Store8(frame.Address(13), 0);
    Store32(frame.Address(8), actions::kEmitAi);
    Store32(frame.Address(4), motor_tasks::kVehicleOpen);
    Store8(frame.Address(0), 1);
    const uint32_t accepted = Call(ctx, base, motor_submit_task, unit, frame.Address(0));
    if (accepted >= 1)
    {
        // 2: it opens now, and the animation follows when that is over; 1: nothing to open, so go on at once
        if (accepted != 1)
        {
            if (accepted >= 3)
                return 0;
            return 1;
        }
        return Call(ctx, base, emit_ai_animation_begin, unit, record);
    }
    return 0;
})

// It has opened, and now it can let out the creatures: the animation follows.
//   In:  r3 unit: the creature
//   Out: r3 = what the called function leaves
H3_REPLACE_INT(8237CC20, action_emit_ai_ended, {
    const uint32_t unit = ctx.r3.u32;
    const uint32_t data = Data(ctx, unit);
    const uint32_t recordOffset = SignedShort(data + 362);
    // +362: where the unit's motor keeps what it knows about the present action
    return Call(ctx, base, emit_ai_animation_begin, unit, recordOffset + data);
})

// A dead body stands up again, as one that the Flood has taken.
//   In:  r3 unit: the body
//        r4 the action: +4 and +6 how
//   Out: r3 = 1 if it begins
H3_REPLACE_INT(8237CC50, action_resurrect_begin, {
    const uint32_t unit = ctx.r3.u32, action = ctx.r4.u32;
    GuestFrame frame(ctx, base, 112);
    Store8(frame.Address(0), 0);
    Store8(frame.Address(1), 0);
    const uint32_t slotOfAction = Call(ctx, base, motor_find_slot_of_action, unit, actions::kDeathPing);
    // The jerk with which it died may still go on: stop it
    if (slotOfAction != 0)
        Call(ctx, base, motor_slot_interrupt, unit, slotOfAction, 1u);
    // The request: {there is one, +1 at once, +4 the task, +8 the action, +12 which way, +14 ..}
    Store16(frame.Address(12), Load16(action + 6));
    const uint32_t how = Load16(action + 4);
    Store8(frame.Address(0), 1);
    Store16(frame.Address(14), how);
    Store32(frame.Address(8), actions::kResurrect);
    Store32(frame.Address(4), motor_tasks::kBipedDeadResurrect);
    const uint32_t accepted = Call(ctx, base, motor_submit_task, unit, frame.Address(0));
    if (accepted == 0)
        return 0;
    // For a biped and the ways 3 and 4 the effect of its tag for changing its shape
    if ((ShiftBit(uint32_t(Load8(ObjectEntry(ctx, unit) + 3))) & 1) == 0 || (SignedShort(action + 6) - 3) > 1)
        return 1;
    const uint32_t effect = Load32(TagData(Load32(Data(ctx, unit))) + 1128);
    if (effect != kNone)
        Call(ctx, base, object_attachment_add, unit, 3u, effect);
    return 1;
})

// A creature has let out all of its small creatures: the source of the swarm is closed.
//   In:  r3 unit: the creature
//   Out: r3 = a leftover
H3_REPLACE_INT(8237CFD0, action_infection_spew_ended, {
    const uint32_t unit = ctx.r3.u32;
    GuestFrame frame(ctx, base, 16);
    const uint32_t data = Data(ctx, unit);
    const uint32_t recordOffset = SignedShort(data + 362);
    const uint32_t record = recordOffset + data;
    const uint32_t source = Load32(record + 100);
    // It has none, or it is closed already
    if (source == kNone)
        return unit;
    Call(ctx, base, swarm_target_end, Signed16(source));
    Store32(record + 100, kNone);
    return Signed16(source);
})

// At a marked moment of the animation, one more small creature comes out.
//   In:  r3 unit: the creature
//        r5 keys: the marked moments: 1 for this one
//   Out: r3 = a leftover
H3_REPLACE_INT(8237D030, action_infection_spew_key, {
    const uint32_t unit = ctx.r3.u32, keys = ctx.r5.u32;
    const uint32_t data = Data(ctx, unit);
    if ((keys & 1) == 0)
        return unit;
    return Call(ctx, base, swarm_source_spawn, Signed16(Load32(SignedShort(data + 362) + data + 100)));
})

// Does nothing.
H3_REPLACE_INT(8237D070, unused_function_8237d070, {
    return ctx.r3.u32;
})

// Letting out small creatures is stopped: the same as at its normal end.
//   In:  r3 unit: the creature
//   Out: r3 = what the called function leaves
H3_REPLACE_INT(8237D078, action_infection_spew_interrupted, {
    const uint32_t unit = ctx.r3.u32;
    return Call(ctx, base, action_infection_spew_ended, unit);
})

// A character has changed into another one: the new one takes its place.
//   In:  r3 unit: the character
//   Out: r3 = a leftover
// (name unconfirmed)
H3_REPLACE_INT(8237D240, action_infect_or_morph_ended, {
    const uint32_t unit = ctx.r3.u32;
    const uint32_t data = Data(ctx, unit);
    const uint32_t recordOffset = SignedShort(data + 362);
    const uint32_t record = recordOffset + data;
    // +84 the new character, +89 (byte) handed on, +90 (byte) its mind doesn't move over
    const uint32_t newUnit = Load32(record + 84);
    if (newUnit == kNone)
        return unit;
    const uint32_t actor = Load8(record + 90) == 0 ? Load32(data + 364) : kNone;
    return Call(ctx, base, actor_morph_into, actor, unit, newUnit, uint32_t(Load8(record + 89)));
})

// Does nothing.
H3_REPLACE_INT(8237D294, unused_function_8237d294, {
    return ctx.r3.u32;
})

// A Flood creature that has just changed its shape plays the animation for its arrival; which one depends on the shape it had.
//   In:  r3 unit: the creature
//        r4 the action: +4 the shape before
//   Out: r3 = 1 if it begins
H3_REPLACE_INT(8237D370, action_morph_arrival_begin, {
    const uint32_t unit = ctx.r3.u32, action = ctx.r4.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 96);
    // The names of the animations: "from_ranged", "from_tank" and "from_stalker"; from all other shapes "morph_arrival"
    constexpr uint32_t kAnimations[] = {850, 852, 848}, kArrival = 855;
    const uint32_t shape = Signed8(Load8(action + 4)), wish = frame.Address(0);
    Store8(wish + 1, 0);
    Store32(wish + 16, shape < 3 ? kAnimations[shape] : kArrival);
    Store8(wish + 25, 0);
    Store8(wish + 24, 0);
    // It blends in within 0.2 seconds
    StoreFloat(wish + 20, Real(kFifth));
    Store32(wish + 8, actions::kMorphArrival);
    Store32(wish + 4, motor_tasks::kBipedAnimation);
    Store32(wish + 12, 138);
    Store8(wish, 1);
    if (Call(ctx, base, motor_submit_task, unit, wish) == 0)
        return 0;
    // Begin the time of the action
    const double zero = Real(kZero);
    const uint32_t data = Data(ctx, unit), part = data + SignedShort(data + 336);
    StoreFloat(part + 104, zero);
    Store16(part + 114, 0);
    StoreFloat(part + 108, zero);
    Call(ctx, base, object_wake, unit);
    Call(ctx, base, object_place_with_children, unit);
    return 1;
})

// A character picks up a piece of equipment. A weapon in the left hand is dropped for this.
//   In:  r3 unit: the character
//        r4 the action: +4 the equipment
//   Out: r3 = always 1
H3_REPLACE_INT(8237DC10, action_equipment_pickup_begin, {
    const uint32_t unit = ctx.r3.u32, action = ctx.r4.u32;
    GuestFrame frame(ctx, base, 32);
    Call(ctx, base, unit_drop_second_weapon, unit);
    const uint32_t equipment = Load32(action + 4);
    // It may be gone already
    if (equipment != kNone)
        Call(ctx, base, unit_take_equipment, unit, equipment);
    return 1;
})
