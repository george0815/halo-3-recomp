// Functions for scripts that command characters, for giants (the Scarab), for terminals, and for clearing away old objects.
//
// They call other functions of the game or change its memory, in the same order as the original.
// H3Native/README.md explains how to read these functions; names are guesses.

#include <algorithm>
#include "game/game_state_layout.h"
#include "game/state_pieces.h"
#include "objects/call_helpers.h"
#include "replace.h"
#include "types/menu_names.h"
#include "types/string_names.h"
#include "types/variables_levels.h"
#include "types/variables_menus.h"
#include "types/variables_objects.h"
#include "types/variables_program.h"

#include <bit>
#include <cmath>
#include <cstdint>

namespace names = h3::native::names;  // the game's own names for parts, animations and values

namespace menu = h3::native::menu;  // the game's own names of menus, their parts and texts

H3_GAME_FUNCTION(82084740, data_iterator_next);
H3_GAME_FUNCTION(8208A4C8, user_is_signed_in);
H3_GAME_FUNCTION(8208DBD0, slot_list_find_last);
H3_GAME_FUNCTION(82098870, players_count_active);
H3_GAME_FUNCTION(8209A080, object_get_origin);
H3_GAME_FUNCTION(8209A6A8, unit_get_eye_place);
H3_GAME_FUNCTION(8209B308, vector3d_normalize);
H3_GAME_FUNCTION(8209CB80, object_get_velocities);
H3_GAME_FUNCTION(8209FCB8, object_get_center_of_mass);
H3_GAME_FUNCTION(820A0538, unit_does_action);
H3_GAME_FUNCTION(820A1B48, object_get_orientation);
H3_GAME_FUNCTION(820B5D30, unit_rider_in_seat);
H3_GAME_FUNCTION(820C1A90, vector3d_to_angles);
H3_GAME_FUNCTION(820D93F8, vector3d_normalize_with_fallback);
H3_GAME_FUNCTION(820DBED0, smooth_number_set_goal);
H3_GAME_FUNCTION(820DC770, animation_state_keyframes_enabled);
H3_GAME_FUNCTION(820DF848, animation_state_holds);
H3_GAME_FUNCTION(820E2C20, object_wake);
H3_GAME_FUNCTION(820E2C88, object_set_body_velocities);
H3_GAME_FUNCTION(820E2F78, object_set_fixed_in_physics);
H3_GAME_FUNCTION(820E3070, object_family_wake);
H3_GAME_FUNCTION(820E6368, short_to_real_scaled);
H3_GAME_FUNCTION(820EDAF8, animation_state_seek);
H3_GAME_FUNCTION(820EDFF8, object_submit_action);
H3_GAME_FUNCTION(820FC7C8, object_set_persistent);
H3_GAME_FUNCTION(820FC838, object_refresh_clusters);
H3_GAME_FUNCTION(82102AC0, animation_state_seconds_get);
H3_GAME_FUNCTION(8210F7E8, unit_get_damage_owner);
H3_GAME_FUNCTION(82121790, object_play_aiming);
H3_GAME_FUNCTION(82121AF8, vehicle_mixing_board_choose_animations);
H3_GAME_FUNCTION(82122200, animation_manager_start_named);
H3_GAME_FUNCTION(821858B8, text_print_limited);
H3_GAME_FUNCTION(821D6BB0, shared_buffer_clear_part);
H3_GAME_FUNCTION(821EC160, data_make);
H3_GAME_FUNCTION(821EC580, piece_store_reset);
H3_GAME_FUNCTION(821FD468, scripted_sound_play);
H3_GAME_FUNCTION(82201398, cameras_set_free);
H3_GAME_FUNCTION(8225D0D8, physics_find_free_place);
H3_GAME_FUNCTION(8228E6F8, device_start_animation);
H3_GAME_FUNCTION(822913F8, scripted_camera_move_to);
H3_GAME_FUNCTION(822A6618, user_unlock_achievement);
H3_GAME_FUNCTION(822FC408, animation_graph_get_animation);
H3_GAME_FUNCTION(82318C60, object_set_velocities);
H3_GAME_FUNCTION(8231BB18, object_set_hidden);
H3_GAME_FUNCTION(82321558, unit_apply_placement);
H3_GAME_FUNCTION(823244B8, unit_may_use_seat_animations);
H3_GAME_FUNCTION(823273C0, unit_or_owner_is_player);
H3_GAME_FUNCTION(8232E920, vehicle_list_seats);
H3_GAME_FUNCTION(8232F940, object_leave_carrier);
H3_GAME_FUNCTION(82332238, placement_get_kind_entry);
H3_GAME_FUNCTION(823322B0, definition_block_element_get);
H3_GAME_FUNCTION(82336398, object_destroy_or_kill);
H3_GAME_FUNCTION(82336708, object_set_shield_broken);
H3_GAME_FUNCTION(823549A8, unit_begin_plain_task);
H3_GAME_FUNCTION(8235E568, giant_clear_feet);
H3_GAME_FUNCTION(8235E850, giant_begin_feet);
H3_GAME_FUNCTION(8235FB98, giant_is_buckling);
H3_GAME_FUNCTION(82362B50, vehicle_mixing_board_set_up);
H3_GAME_FUNCTION(82364070, linked_entry_move);
H3_GAME_FUNCTION(82364740, recycling_add_to_buffer);
H3_GAME_FUNCTION(8236D508, unit_state_change);
H3_GAME_FUNCTION(8244D6D0, scripted_exposure_start);
H3_GAME_FUNCTION(8247D1A0, user_settings_set_terminals_seen);
H3_GAME_FUNCTION(8247D208, user_settings_set_terminals_read);
H3_GAME_FUNCTION(8250CA68, reference_frame_attach_object);
H3_GAME_FUNCTION(8258E090, memory_copy);

namespace
{
    using namespace h3::native::objects::call_helpers;
    using namespace h3::native::game::state_pieces;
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
    constexpr uint32_t kNearlyZero = 0x82000A6C;  // 0.00000001: a tiny number
    constexpr uint32_t kOneOf65536 = 0x82000B34;  // 0.000015259022: 1/65,535
    constexpr uint32_t kThreeFifths = 0x82022514;  // 0.6
    constexpr uint32_t kTenth = 0x82022DBC;  // 0.1
    constexpr uint32_t kThree = 0x820242D4;  // 3
    constexpr uint32_t kAlmostNothing2 = 0x8202490C;  // 0.0001
    constexpr uint32_t kNobody = 0x82029720;  // a description of who has done something: nobody
    constexpr uint32_t kCosine45 = 0x8202974C;  // 0.7071: the cosine of 45 degrees
    constexpr uint32_t kFour = 0x8202A1A4;  // 4
    constexpr uint32_t kOneFrame = 0x8202AED4;  // 1/30: the seconds of one frame
    constexpr uint32_t kThirty = 0x8202AF7C;  // 30: the frames per second
    constexpr uint32_t kMinusOne = 0x82032938;  // -1
    constexpr uint32_t kDirectionsX = 0x820361A8;  // a table with 1,026 directions, equally spread in all directions
    constexpr uint32_t kZeroY = 0x8203AA94;  // 0
    constexpr uint32_t kZeroZ = 0x8203AA98;  // 0
    constexpr uint32_t kIdentity = 0x8203AAC8;  // 52 bytes: a matrix that changes nothing
    constexpr uint32_t kLookX = 0x8203AACC;  // 1 (nine numbers: a turn that turns nothing)
    constexpr uint32_t kReferenceText = 0x82043708;  // the text "%s reference"
    constexpr uint32_t kAntennaName = 0x8204380C;  // the text "antenna"
    constexpr uint32_t kWeightSize = 0x8273DDF4;  // how many bytes a channel of the second kind has
    constexpr uint32_t kOverlaySize = 0x8273DDF8;  // how many bytes an animation channel has
    constexpr uint32_t kAimSize = 0x8273DE00;  // how many bytes a channel of the third kind has
    constexpr uint32_t kAntennaPart = 0x8279DC98;  // the part of memory for the antennas
    constexpr uint32_t kCameraDistance = 0x827C6050;  // 0.29: how far the camera is in front of a terminal
}

// Begins the animation that belongs to the power of a device, or the one that a script has chosen.
//   In:  r3 the device
//        r4 animation: the name of the animation
//   Out: r3 = 1 if it was started
H3_REPLACE_INT(8235A088, device_start_power_animation, {
    const uint32_t device = ctx.r3.u32, animation = ctx.r4.u32;
    GuestFrame frame(ctx, base, 48);
    if (device == kNone)
        return 0;
    const uint32_t data = Data(ctx, device);
    const uint32_t partOffset = Load16(data + 336);
    // It has no animations
    if (partOffset == 0xFFFF)
        return 0;
    const uint32_t part = Signed16(partOffset) + data;
    const uint32_t channel = data + 500;
    // First as a movement of the model, and if it has none as an animation with that name (226 is "current": for every way of
    // standing and every weapon)
    const uint32_t wasStarted = Call(ctx, base, device_start_animation, part, channel, animation);
    uint32_t isPlaying = wasStarted;
    if (!True(wasStarted))
        isPlaying = Call(ctx, base, animation_manager_start_named, part, channel, 226u, 226u, animation, 64u);
    Call(ctx, base, object_wake, device);
    return isPlaying;
})

// Asks for memory for the list of groups of devices, in the block with the game's state.
//   In:  r3 owner: gets which piece, and which thread took it
//        r4 bytes: how many bytes
//        r5 name: the name of the piece
//   Out: r3 = where this thread sees it
H3_REPLACE_INT(8235A138, device_groups_allocate, {
    constexpr uint32_t kGameStateConnectDeviceGroups = 0x82358398;
    const uint32_t owner = ctx.r3.u32, bytes = ctx.r4.u32, name = ctx.r5.u32;
    GuestFrame frame(ctx, base, 32);
    return TakeStateTable(ctx, base, kGameBlock, owner, name, bytes, tls::kDeviceGroups, kGameStateConnectDeviceGroups);
})

// Gives the memory for the list of groups of devices back.
//   In:  r3 the part: +4 its number
//   Out: r3 = what the called function leaves
H3_REPLACE_INT(8235A1D8, device_groups_free, {
    const uint32_t part = ctx.r3.u32;
    Store32(tls::kDeviceGroups + Load32(ctx.r13.u32), 0);
    return Call(ctx, base, shared_buffer_clear_part, 3u, Load32(part + 4));
})

// Gives a piece of equipment of the level what the level says about it.
//   In:  r3 the equipment
//        r4 placement: its place in the level: +84 the bits
//   Out: r3 = nothing of use
H3_REPLACE_INT(8235A300, equipment_place, {
    const uint32_t equipment = ctx.r3.u32, placement = ctx.r4.u32;
    GuestFrame frame(ctx, base, 16);
    const uint32_t data = Data(ctx, equipment);
    // It shall not be cleared away
    const uint32_t wasSet = Call(ctx, base, object_set_persistent, equipment, 1u);
    // Bit 2 is noted the other way round (what it means isn't known)
    if (((~Load32(placement + 84) >> 2) & 1) != 0)
    {
        Store8(data + 352, uint32_t(Load8(data + 352)) | 4);
        return wasSet;
    }
    Store8(data + 352, uint32_t(Load8(data + 352)) & 0xFB);
    return wasSet;
})

// Finds a free place in front of a character, for something that it throws or drops.
//   In:  r3 unit: the character
//        r7 height: where to begin: 0 and 1 at the eyes, otherwise at the feet; 1 and 2 straight ahead and not up or down
//        r8 position: gets the place, or 0 if that is not wanted
//        f1 ahead: how far in front of it
//        f2 higher: how much higher
//        f3 radius: how much room is needed, or 0 for the usual (0.1)
//   Out: r3 = 1 if there is room; otherwise the place is the middle of the character
H3_REPLACE_INT(8235A450, unit_find_drop_place, {
    const double radius = ctx.f3.f64;
    const double higher = ctx.f2.f64;
    const double ahead = ctx.f1.f64;
    const uint32_t unit = ctx.r3.u32, height = ctx.r7.u32, position = ctx.r8.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 160);
    const double zero = Real(kZero);
    double radiusNow = radius;
    if (!(radius > zero))
        radiusNow = Real(kTenth);
    if (int16_t(height) != 0 && int16_t(height) != 1)
        Call(ctx, base, object_get_origin, unit, frame.Address(32));
    else
        Call(ctx, base, unit_get_eye_place, unit, frame.Address(32));
    const uint32_t data = Data(ctx, unit);
    // +424 is where it looks to
    Store32(frame.Address(16), Load32(data + 424));
    const uint32_t lookZ = Load32(data + 432);
    Store32(frame.Address(20), Load32(data + 428));
    Store32(frame.Address(24), lookZ);
    // Straight ahead: without the part up or down
    if (int16_t(height) == 1 || int16_t(height) == 2)
        StoreFloat(frame.Address(24), zero);
    Call(ctx, base, vector3d_normalize_with_fallback, frame.Address(16), kLookX);
    const double startZ = Real(frame.Address(40));
    const double directionZ = Real(frame.Address(24));
    // The wanted place
    StoreFloat(frame.Address(48), Single(Real(frame.Address(16)) * ahead + Real(frame.Address(32))));
    StoreFloat(frame.Address(52), Single(Real(frame.Address(20)) * ahead + Real(frame.Address(36))));
    StoreFloat(frame.Address(56), Single(Single(directionZ * ahead + startZ) + higher));
    // If there is no room, the place is the middle of its body. Is there room for a ball? The way there must be free, too
    const uint32_t centerOfMass = Call(ctx, base, object_get_center_of_mass, unit, frame.Address(16));
    const double three = Real(kThree);
    Store32(frame.Address(4), frame.Address(64));
    Store8(frame.Address(15), 1);
    // Look as far away as three times the size
    ctx.f1.f64 = radiusNow;
    ctx.f2.f64 = Single(radiusNow * three);
    const uint32_t isFree = Call(ctx, base, physics_find_free_place, centerOfMass, 0u, 6u, 10u, 0u, frame.Address(48), frame.Address(16),
        unit);
    uint32_t y = 0;
    uint32_t x = 0;
    uint32_t z = 0;
    if (True(isFree))
    {
        y = Load32(frame.Address(68));
        x = Load32(frame.Address(64));
        z = Load32(frame.Address(72));
    }
    else
    {
        y = Load32(frame.Address(20));
        x = Load32(frame.Address(16));
        z = Load32(frame.Address(24));
    }
    // Without a place to write to, only the question is answered
    if (position == 0)
        return isFree;
    Store32(position, x);
    Store32(position + 4, y);
    Store32(position + 8, z);
    return isFree;
})

// A script sets a character's health and shield. Without health, it dies.
//   In:  r3 unit: the character
//        f1 health: the wanted health
//        f2 shield: the wanted shield
//   Out: r3 = nothing of use
H3_REPLACE_INT(8235AAE8, unit_set_current_vitality, {
    const double shield = ctx.f2.f64;
    const double health = ctx.f1.f64;
    const uint32_t unit = ctx.r3.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 128);
    uint32_t leftover = unit;
    if (unit != kNone)
    {
        const uint32_t data = Data(ctx, unit);
        // Not if it is dead already
        if (((Load32(data + 276) >> 2) & 1) == 0)
        {
            const double mostShield = Real(data + 244);
            const double zero = Real(kZero);
            const double one = Real(kOne);
            double shieldPart = 0;
            // Both are kept as parts of the most that is possible, 0 to 1
            if (mostShield > zero)
            {
                if (shield < mostShield)
                    shieldPart = Single(shield / mostShield);
                else
                    shieldPart = one;
            }
            else
                shieldPart = zero;
            const double mostHealth = Real(data + 240);
            double healthPart = 0;
            if (mostHealth > zero)
            {
                healthPart = one;
                if (health < mostHealth)
                    healthPart = Single(health / mostHealth);
            }
            else
                healthPart = zero;
            // A shield of 0 is a broken one: then other effects are seen
            const uint32_t isBroken = shieldPart > zero ? 0u : 1u;
            const uint32_t wasSet = Call(ctx, base, object_set_shield_broken, unit, isBroken);
            const double healthBefore = Real(data + 248);
            StoreFloat(data + 252, shieldPart);
            leftover = wasSet;
            // It was alive, and has no health now
            if (healthBefore > zero && !(healthPart > zero))
            {
                SetToZero(frame.Address(0), 60);
                leftover = Call(ctx, base, object_destroy_or_kill, unit, 0u, kNobody, frame.Address(0), 1u, 0u);
            }
            StoreFloat(data + 248, healthPart);
        }
    }
    return leftover;
})

// Lets a character get into a seat with a certain name, if the seat is free. Scripts use it.
//   In:  r3 unit: the character
//        r4 the vehicle
//        r5 seatName: the name of the seat
//   Out: r3 = a leftover, which nobody uses
H3_REPLACE_INT(8235B478, unit_enter_vehicle, {
    constexpr uint32_t kIsDead = 4, kParent = 16, kSeat = 582;  // of the character
    constexpr uint32_t kGetOut = 20, kGetIn = 17, kMostSeats = 64, kSeatSize = 12, kTaskSize = 52;
    const uint32_t unit = ctx.r3.u32, vehicle = ctx.r4.u32, seatName = ctx.r5.u32;
    GuestFrame frame(ctx, base, 928);
    if (unit == kNone || vehicle == kNone || seatName == 0)
        return unit;
    const uint32_t data = Data(ctx, unit);
    if ((Load32(data + 276) & kIsDead) != 0)
        return unit;
    // If it sits already, it must get out first. If that takes some time, nothing more happens now
    uint32_t answer = unit;
    if (Load32(data + kParent) != kNone && Load16(data + kSeat) != 0xFFFF)
        answer = Call(ctx, base, unit_begin_plain_task, unit, kGetOut);
    if (Load32(data + kParent) != kNone)
        return answer;

    // All seats of the vehicle, and of what is fixed to it (a gun) {which object, +4 (16 bits) which seat, +8 its definition}
    const uint32_t countAt = frame.Address(0), task = frame.Address(16), seats = frame.Address(80);
    Store16(countAt, 0);
    answer = Call(ctx, base, vehicle_list_seats, vehicle, seats, countAt, kMostSeats, 0u);
    const int32_t count = int32_t(SignedShort(countAt));
    for (int32_t i = 0; i < count; ++i)
    {
        const uint32_t entry = seats + uint32_t(i) * kSeatSize, seatVehicle = Load32(entry), seat = Load16(entry + 4);
        if (Load32(Load32(entry + 8) + 4) != seatName)
            continue;
        answer = Call(ctx, base, unit_rider_in_seat, seatVehicle, seat);  // who sits there?
        if (answer != kNone)
            continue;
        answer = Call(ctx, base, unit_may_use_seat_animations, unit, seatVehicle, seat);  // has the character the animations for it?
        if (!True(answer))
            continue;
        // What it shall do now {what, +4 the vehicle, +8 (16 bits) the seat, +10 0, +11 1, ..}
        for (uint32_t at = 0; at < kTaskSize; at += 4)
            Store32(task + at, 0);
        Store32(task, kGetIn);
        Store32(task + 4, seatVehicle);
        Store16(task + 8, seat);
        Store8(task + 10, 0);
        Store8(task + 11, 1);
        return Call(ctx, base, object_submit_action, unit, task);
    }
    return answer;
})

// A script lets a character get out of a vehicle.
//   In:  r3 unit: the character
//        r4 how: 0 climbs out, 1 thrown out, 2 thrown out hard, 3 climbs out, in one more way
//   Out: r3 = nothing of use
H3_REPLACE_INT(8235B5E8, unit_exit_vehicle, {
    const uint32_t unit = ctx.r3.u32, how = ctx.r4.u32;
    GuestFrame frame(ctx, base, 256);
    if (unit == kNone)
        return unit;
    const uint32_t data = Data(ctx, unit);
    // Does it sit in something? (+582 the seat)
    if (Load32(data + 16) == kNone)
        return unit;
    if (Load16(data + 582) == 0xFFFF)
        return unit;
    // Action 13: climb out
    if (int16_t(how) == 0)
    {
        SetToZero(frame.Address(64), 52);
        Store32(frame.Address(64), 13);
        Store8(frame.Address(69), 1);
        return Call(ctx, base, object_submit_action, unit, frame.Address(64));
    }
    // Action 15: be thrown out
    if (int16_t(how) == 1)
    {
        SetToZero(frame.Address(128), 52);
        Store8(frame.Address(132), 0);
        Store32(frame.Address(128), 15);
        return Call(ctx, base, object_submit_action, unit, frame.Address(128));
    }
    if (int16_t(how) == 2)
    {
        SetToZero(frame.Address(192), 52);
        Store32(frame.Address(192), 15);
        Store8(frame.Address(196), 1);
        return Call(ctx, base, object_submit_action, unit, frame.Address(192));
    }
    // Action 13 again, with one more bit
    if (int16_t(how) != 3)
        return unit;
    SetToZero(frame.Address(0), 52);
    Store32(frame.Address(0), 13);
    Store8(frame.Address(5), 1);
    Store8(frame.Address(4), 1);
    return Call(ctx, base, object_submit_action, unit, frame.Address(0));
})

// A script lets the first player at this console hit with the weapon.
//   In:  r3 leftover: given back if nothing is done
//   Out: r3 = nothing of use
H3_REPLACE_INT(8235BAE0, magic_melee_attack, {
    const uint32_t leftover = ctx.r3.u32;
    GuestFrame frame(ctx, base, 64);
    uint32_t controllerAt = TlsSlot(ctx, tls::kPlayerMappingGlobals) + 4;
    uint32_t firstController = kNone;
    // Which is the first controller with a player? (+4 the players of the controllers, +20 their bodies)
    for (uint32_t controller = 0; controller < 4; ++controller)
    {
        if (Load32(controllerAt) != kNone)
        {
            firstController = controller;
            break;
        }
        controllerAt = controllerAt + 4;
    }
    uint32_t result = leftover;
    if (firstController != kNone)
    {
        const uint32_t unit = Load32(((firstController + 5) << 2) + TlsSlot(ctx, tls::kPlayerMappingGlobals));
        result = unit;
        // (A player who is dead has no body)
        if (unit != kNone)
        {
            // An action has 52 bytes, which begin with its number. Number 43 is a hit
            SetToZero(frame.Address(0), 52);
            SetToZero(frame.Address(0), 52);
            Store32(frame.Address(0), 43);
            Store16(frame.Address(4), 0);
            return Call(ctx, base, object_submit_action, unit, frame.Address(0));
        }
    }
    return result;
})

// A script lets a character play an animation (action 1).
//   In:  r3 unit: the character
//        r4 graph: the tag with the animations
//        r5 animation: the name of the animation
//        r6 isSmooth: 1 to go over to it softly
//   Out: r3 = 1 if it does so, otherwise 0
H3_REPLACE_INT(8235BBB0, custom_animation, {
    const uint32_t unit = ctx.r3.u32, graph = ctx.r4.u32, animation = ctx.r5.u32, isSmooth = ctx.r6.u32;
    GuestFrame frame(ctx, base, 64);
    if (unit == kNone)
        return 0;
    // An action has 52 bytes {its number, +4 the tag, +8 the name, +12 smoothly, +16 the object that it is relative to}
    SetToZero(frame.Address(0), 52);
    Store32(frame.Address(4), graph);
    Store32(frame.Address(8), animation);
    Store8(frame.Address(12), isSmooth);
    Store8(frame.Address(20), 0);
    Store32(frame.Address(0), 1);
    Store8(frame.Address(21), 0);
    Store8(frame.Address(13), 0);
    Store8(frame.Address(48), 0);
    // Where it stands now, not relative to anything
    Store32(frame.Address(16), kNone);
    return Call(ctx, base, object_submit_action, unit, frame.Address(0));
})

// A script lets a character play an animation relative to an object (action 1).
//   In:  r3 unit: the character
//        r4 graph: the tag with the animations
//        r5 animation: the name of the animation
//        r6 isSmooth: 1 to go over to it softly
//        r7 anchor: the object
//   Out: r3 = 1 if it does so, otherwise 0
H3_REPLACE_INT(8235BC40, custom_animation_relative, {
    const uint32_t unit = ctx.r3.u32, graph = ctx.r4.u32, animation = ctx.r5.u32, isSmooth = ctx.r6.u32, anchor = ctx.r7.u32;
    GuestFrame frame(ctx, base, 64);
    if (unit == kNone)
        return 0;
    // An action has 52 bytes {its number, +4 the tag, +8 the name, +12 smoothly, +16 the object that it is relative to}
    SetToZero(frame.Address(0), 52);
    Store32(frame.Address(4), graph);
    Store32(frame.Address(8), animation);
    Store8(frame.Address(12), isSmooth);
    Store32(frame.Address(16), anchor);
    Store32(frame.Address(0), 1);
    // Nothing special besides
    Store8(frame.Address(20), 0);
    Store8(frame.Address(21), 0);
    Store8(frame.Address(13), 0);
    Store8(frame.Address(48), 0);
    return Call(ctx, base, object_submit_action, unit, frame.Address(0));
})

// A script lets a character move as if it was hit lightly, in a direction by chance.
//   In:  r3 unit: the character
//   Out: r3 = nothing of use
H3_REPLACE_INT(8235BE58, unit_play_random_ping, {
    constexpr uint32_t kBeHit = 7;                  // an action
    constexpr uint32_t kDirections = 1026;          // directions to all sides, evenly
    constexpr uint32_t kOnlyForwardAndBack = 1 << 9;  // a bit of the definition, the other way round
    const uint32_t unit = ctx.r3.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 160);
    // Not if it does that already, or if a player is this character or sits on it
    if (unit == kNone || True(Call(ctx, base, unit_does_action, unit, 1u)) || True(Call(ctx, base, unit_or_owner_is_player, unit)))
        return 0;
    // Nor if it is dead or hangs on something
    const uint32_t data = Data(ctx, unit);
    if ((Load32(data + 276) & (1 << 2)) != 0 || Load32(data + 16) != kNone)
        return 0;

    // What to do {which action, +4 (byte) 2, +5 (byte) which animation, from 0 to 9, .., +8 the direction, .., +20 (byte) 1, ..}
    const uint32_t action = frame.Address(16), seed = TlsSlot(ctx, tls::kRandomState);
    for (uint32_t i = 0; i < 52; i += 4)
        Store32(action + i, 0);
    Store32(action, kBeHit);
    Store8(action + 4, 2);
    Store8(action + 5, NextRandomBelow(seed, 10));
    Store8(action + 20, 1);
    const uint32_t direction = action + 8, lookAt = data + 96;
    const double one = Real(kOne);
    if ((Load32(TagData(Load32(data)) + 248) & kOnlyForwardAndBack) == 0)
    {
        // Some can only move forward or back ..
        const double sign = NextRandomBelow(seed, 2) != 0 ? one : Real(kMinusOne);
        for (uint32_t i = 0; i < 12; i += 4)
            StoreFloat(direction + i, Single(Real(lookAt + i) * sign));
    }
    else
        // .. others in any direction
        Copy(direction, kDirectionsX + NextRandomBelow(seed, kDirections) * 12, 12);
    if (!True(Call(ctx, base, object_submit_action, unit, action)))
        return 0;

    // Let the animation begin at a speed by chance, between a half and one. It plays in the third of the channels {the animations or kNone, ..,
    // +10 (2 bytes) which one, .., +17 (byte) is on, .., +20 the speed}
    const uint32_t state = data + SignedShort(data + 336), kind = Load32(state + 116);
    const uint32_t channels = Load32((kind <= 2 ? kMixingBoards + kind * 300 : 0) + 28);
    const uint32_t channel = state + channels + (Load32(kOverlaySize) + 88) * 2;
    if (Load8(channel + 17) == 0 || Load32(channel) == kNone || Load16(channel + 10) >= 0x8000
        || !True(Call(ctx, base, animation_state_holds, channel))) return 0;
    // (Only if what it does now has bit 9)
    if ((Load16(data + SignedShort(data + 1018)) & (1 << 9)) != 0)
    {
        const double chance = Single(double(NextRandom(seed) >> 16)), least = Real(kAlmostNothing2);
        const double speed = Single(Single(chance * Real(kOneOf65536) + one) * Real(kHalf));
        StoreFloat(channel + 20, speed > least ? speed : least);
    }
    return 0;
})

// In multiplayer: if somebody has put a weapon of another kind at a place of the level, the weapon falls to the ground and does not hang
// in the air.
//   In:  r3 the weapon
//   Out: r3 = nothing of use
H3_REPLACE_INT(8235CB10, item_fall_if_replaced, {
    constexpr uint32_t kMultiplayer = 2, kForgeThings = 640;
    constexpr uint32_t kPlaceNumber = 22, kForgeNumber = 24, kBits = 352;  // in the weapon
    const uint32_t weapon = ctx.r3.u32;
    GuestFrame frame(ctx, base, 16);
    if (Load32(TlsSlot(ctx, kGame) + 16) != kMultiplayer)
        return 0;
    const uint32_t data = Data(ctx, weapon), tag = Load32(data);
    bool falls = false;
    if (const uint32_t place = SignedShort(data + kPlaceNumber); place != kNone)
    {
        // The level itself has put something at this place: is it another kind of weapon?
        const uint32_t scenario = Load32(kScenario), kind = Load8(ObjectEntry(ctx, weapon) + 3);
        const uint32_t placement = Call(ctx, base, definition_block_element_get, scenario, kind, place);
        falls = tag != Load32(Call(ctx, base, placement_get_kind_entry, scenario, placement) + 12);
    }
    else if (const uint32_t number = SignedShort(data + kForgeNumber); number < kForgeThings)
    {
        // A place of the changed map (Forge). A thing {bits (2 bytes), .., +12 the number of its kind}; bit 3: it was there from the beginning
        const uint32_t map = TlsSlot(ctx, tls::kGameEngineGlobals) + 120, thing = map + 304 + number * 84;
        const uint32_t bits = Load16(thing), kind = Load32(thing + 12);
        falls = kind != kNone && (bits & 0x3FF) != 0 && (bits & (1 << 3)) == 0 && tag == Load32(map + 54092 + kind * 12);
    }
    if (falls)
    {
        Call(ctx, base, object_set_fixed_in_physics, weapon, 0u);  // it isn't fixed any more
        Store8(data + kBits, Load8(data + kBits) | 4 | 8);
    }
    return 0;
})

// Gives an object some more speed, and wakes it up.
//   In:  r3 the object
//        r4 change: what is added to its speed (three numbers)
//   Out: r3 = nothing of use
H3_REPLACE_INT(8235DD08, object_add_velocity, {
    const uint32_t object = ctx.r3.u32, change = ctx.r4.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 80);
    // Bit 4: something carries it. It lets go first
    if (((Load32(Data(ctx, object) + 172) >> 4) & 1) != 0)
        Call(ctx, base, object_leave_carrier, object);
    Call(ctx, base, object_set_fixed_in_physics, object, 0u);
    // The speed as it is, plus the change
    Call(ctx, base, object_get_velocities, object, frame.Address(16), 0u);
    const double changeX = Real(change);
    const double x = Real(frame.Address(16));
    const double changeY = Real(change + 4);
    const double y = Real(frame.Address(20));
    const double changeZ = Real(change + 8);
    const double z = Real(frame.Address(24));
    const double newX = Single(changeX + x);
    StoreFloat(frame.Address(0), newX);
    const double newY = Single(changeY + y);
    StoreFloat(frame.Address(4), newY);
    const double newZ = Single(changeZ + z);
    StoreFloat(frame.Address(8), newZ);
    Call(ctx, base, object_set_velocities, object, frame.Address(0), 0u, 0u);
    const uint32_t wasSet = Call(ctx, base, object_set_body_velocities, object, frame.Address(0), 0u, 1u);
    // Is it so slow that it stands still anyway?
    if (!(Single(newX * newX + Single(newZ * newZ + Single(newY * newY))) > Real(kNearlyZero)))
        return wasSet;
    Call(ctx, base, object_set_fixed_in_physics, object, 0u);
    Call(ctx, base, object_wake, object);
    return Call(ctx, base, object_family_wake, object);
})

// Creates a list that says what is where, with "reference" added to its name.
//   In:  r3 the name
//        r4 size: how many bytes an entry has besides its first 12
//        r5 count: how many entries
//        r6 part: where the memory comes from
//   Out: r3 = the list
H3_REPLACE_INT(8235DF98, cluster_reference_list_new, {
    const uint32_t name = ctx.r3.u32, size = ctx.r4.u32, count = ctx.r5.u32, part = ctx.r6.u32;
    GuestFrame frame(ctx, base, 320);
    Call(ctx, base, text_print_limited, frame.Address(32), 256u, kReferenceText, name);
    // Each entry begins with 12 bytes: which place, which thing, and the next entry
    const uint32_t entrySize = size + 12;
    // Entries of 32 bytes shall lie at multiples of 32 (1 << 5), so that one of them never needs two pieces of the fast memory
    if (entrySize == 32)
    {
        const uint32_t fullName = frame.Address(32);
        return Call(ctx, base, data_make, fullName, count, 32u, 5u, part);
    }
    const uint32_t fullNameToo = frame.Address(32);
    return Call(ctx, base, data_make, fullNameToo, count, entrySize, 0u, part);
})

// Gives a giant of the level what the level says about it.
//   In:  r3 the giant
//        r4 placement: its place in the level {.., +108 its health, .., +116 (2 bytes) what it means for the ways of others: 3 they can walk on
//        it}
//   Out: r3 = what the called function leaves
H3_REPLACE_INT(8235E008, giant_place, {
    const uint32_t giant = ctx.r3.u32, placement = ctx.r4.u32;
    GuestFrame frame(ctx, base, 32);
    Call(ctx, base, unit_apply_placement, giant, placement + 108);
    Call(ctx, base, giant_begin_feet, giant);
    const uint32_t placeKind = SignedShort(placement + 116);
    const uint32_t data = Data(ctx, giant);
    uint32_t canBeWalkedOn = 0;
    // (Such a number doesn't exist. The original uses what lies on the stack then)
    if (placeKind > 4)
    {
        canBeWalkedOn = uint32_t(Load16(frame.Address(0)));
    }
    else if (placeKind != 0 && placeKind != 1 && placeKind != 2 && placeKind != 4)
        canBeWalkedOn = 1;
    else
        canBeWalkedOn = 3;
    // Computer players can have places on it, which move with it
    if (int16_t(canBeWalkedOn) == 1)
    {
        Store32(data + 4, Load32(data + 4) | 0x400000);
        Call(ctx, base, reference_frame_attach_object, giant);
    }
    return Call(ctx, base, object_refresh_clusters, giant);
})

// Prepares a new giant, such as the Scarab.
//   In:  r3 the giant
//   Out: r3 = always 1
H3_REPLACE_INT(8235E0E0, giant_new, {
    const uint32_t giant = ctx.r3.u32;
    GuestFrame frame(ctx, base, 32);
    const uint32_t data = Data(ctx, giant);
    // Way of moving 15: giant
    Call(ctx, base, unit_state_change, SignedShort(data + 358) + data, giant, 15u);
    Store32(data + 13796, 0);
    // Not turned, and at the middle of its body
    Call(ctx, base, memory_copy, data + 0x35F4, kIdentity, 52u);
    Call(ctx, base, giant_begin_feet, giant);
    Call(ctx, base, object_get_center_of_mass, giant, data + 0x3644);
    // It hasn't looked yet on what it stands: +13864 when it did so last, from +13868 on what it found (unit_get_ground)
    Store32(data + 13864, kNone);
    Store16(data + 13868, kNone);
    Store32(data + 13872, kNone);
    Store32(data + 13884, kNone);
    Store16(data + 13876, kNone);
    Store16(data + 13878, kNone);
    Store32(data + 13888, kNone);
    return 1;
})

// Sets everything about the four feet of a giant to its beginning: no place, no goal, and not on the ground. A foot has 60 bytes.
//   In:  r3 the giant
//   Out: r3 = nothing of use
H3_REPLACE_INT(8235E568, giant_clear_feet, {
    const uint32_t giant = ctx.r3.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    // A foot: {the name of its marker, +4, +16, +28 and +40 four places, +52 (a number) time, +58 and +59 (bytes) states}
    const double zero = Real(kZero);
    const uint32_t data = Data(ctx, giant);
    // The first foot
    Store32(data + 1096, kNone);
    // Four times the zero point: three words each
    Store32(data + 1100, Load32(kZeroVector));
    Store32(data + 1104, Load32(kZeroY));
    Store32(data + 1108, Load32(kZeroZ));
    Store32(data + 1112, Load32(kZeroVector));
    Store32(data + 1116, Load32(kZeroY));
    Store32(data + 1120, Load32(kZeroZ));
    Store32(data + 1124, Load32(kZeroVector));
    Store32(data + 1128, Load32(kZeroY));
    Store32(data + 1132, Load32(kZeroZ));
    Store32(data + 1136, Load32(kZeroVector));
    Store32(data + 1140, Load32(kZeroY));
    Store32(data + 1144, Load32(kZeroZ));
    // (The first place is set to zero twice)
    Store32(data + 1100, Load32(kZeroVector));
    Store32(data + 1104, Load32(kZeroY));
    const uint32_t z = Load32(kZeroZ);
    StoreFloat(data + 1148, zero);
    Store32(data + 1108, z);
    Store8(data + 1155, 0);
    Store8(data + 1154, 0);
    // The second foot
    Store32(data + 1156, kNone);
    Store32(data + 1160, Load32(kZeroVector));
    Store32(data + 1164, Load32(kZeroY));
    Store32(data + 1168, Load32(kZeroZ));
    // Its other places
    Store32(data + 1172, Load32(kZeroVector));
    Store32(data + 1176, Load32(kZeroY));
    Store32(data + 1180, Load32(kZeroZ));
    Store32(data + 1184, Load32(kZeroVector));
    Store32(data + 1188, Load32(kZeroY));
    Store32(data + 1192, Load32(kZeroZ));
    Store32(data + 1196, Load32(kZeroVector));
    Store32(data + 1200, Load32(kZeroY));
    Store32(data + 1204, Load32(kZeroZ));
    Store32(data + 1160, Load32(kZeroVector));
    Store32(data + 1164, Load32(kZeroY));
    Store32(data + 1168, Load32(kZeroZ));
    StoreFloat(data + 1208, zero);
    Store8(data + 1215, 0);
    Store8(data + 1214, 0);
    // The third foot
    Store32(data + 1216, kNone);
    Store32(data + 1220, Load32(kZeroVector));
    Store32(data + 1224, Load32(kZeroY));
    Store32(data + 1228, Load32(kZeroZ));
    // Its other places
    Store32(data + 1232, Load32(kZeroVector));
    Store32(data + 1236, Load32(kZeroY));
    Store32(data + 1240, Load32(kZeroZ));
    Store32(data + 1244, Load32(kZeroVector));
    Store32(data + 1248, Load32(kZeroY));
    Store32(data + 1252, Load32(kZeroZ));
    Store32(data + 1256, Load32(kZeroVector));
    Store32(data + 1260, Load32(kZeroY));
    Store32(data + 1264, Load32(kZeroZ));
    Store32(data + 1220, Load32(kZeroVector));
    Store32(data + 1224, Load32(kZeroY));
    Store32(data + 1228, Load32(kZeroZ));
    StoreFloat(data + 1268, zero);
    Store8(data + 1275, 0);
    Store8(data + 1274, 0);
    // The fourth foot
    Store32(data + 1276, kNone);
    Store32(data + 1280, Load32(kZeroVector));
    const uint32_t y = Load32(kZeroY);
    Store32(data + 1284, y);
    Store32(data + 1288, Load32(kZeroZ));
    // Its other places
    Store32(data + 1292, Load32(kZeroVector));
    Store32(data + 1296, Load32(kZeroY));
    Store32(data + 1300, Load32(kZeroZ));
    Store32(data + 1304, Load32(kZeroVector));
    Store32(data + 1308, Load32(kZeroY));
    Store32(data + 1312, Load32(kZeroZ));
    Store32(data + 1316, Load32(kZeroVector));
    Store32(data + 1320, Load32(kZeroY));
    Store32(data + 1324, Load32(kZeroZ));
    Store32(data + 1280, Load32(kZeroVector));
    Store32(data + 1284, Load32(kZeroY));
    Store32(data + 1288, Load32(kZeroZ));
    StoreFloat(data + 1328, zero);
    Store8(data + 1335, 0);
    Store8(data + 1334, 0);
    return y;
})

// Looks up the feet of a giant in its animations, and begins with all feet standing.
//   In:  r3 the giant
//   Out: r3 = nothing of use
H3_REPLACE_INT(8235E850, giant_begin_feet, {
    const uint32_t giant = ctx.r3.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 32);
    const uint32_t data = Data(ctx, giant);
    const uint32_t value = SignedShort(data + 336);
    // The animations of the giant know its feet {.., +68 how many, +72 the feet, 28 bytes each, first the name of the marker}
    const uint32_t graph = Load32(value + data + 124);
    const uint32_t definition = TagData(graph);
    const uint32_t left = Call(ctx, base, giant_clear_feet, giant);
    const uint32_t count = Load32(definition + 68);
    Store32(data + 13788, count);
    const double zero = Real(kZero);
    // 60 bytes for each foot, see the function before
    for (uint32_t i = 0; int32_t(i) < int32_t(Load32(data + 13788)); ++i)
    {
        const uint32_t foot = data + 1148 + i * 60;
        // It has a name, but hasn't found its place yet
        Store32(foot - 52, Load32(Load32(definition + 72) + i * 28));
        Store8(foot + 7, 0);
        StoreFloat(foot, zero);
    }
    return left;
})

// A leg of a giant was damaged. If the giant is sinking to the ground, the time until it stands up again is set; it depends on the
// number of players or on the difficulty.
//   In:  r3 the giant
//   Out: r3 = nothing of use
// (name unconfirmed)
H3_REPLACE_INT(8235F948, giant_leg_was_damaged, {
    constexpr uint32_t kBits = 13756, kWeightNow = 13764, kFaster = 13772, kStays = 13780, kWhich = 13808, kPhase = 13810;  // in its data
    constexpr uint32_t kFirstLeg = 0, kWasHurt = 1, kIsNew = 4, kBuckles = 808;
    enum { kGoesDown = 1, kIsDown = 2, kStandsUp = 3 };  // phases
    const uint32_t giant = ctx.r3.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 48);
    const uint32_t data = Data(ctx, giant);
    const uint32_t isSinking = Call(ctx, base, giant_is_buckling, giant);
    if (!True(isSinking) || Load16(data + kWhich) != kFirstLeg)
    {
        // giant_update_buckling begins with it
        Store32(data + kBits, (Load32(data + kBits) | kWasHurt) & ~kIsNew);
        return isSinking;
    }
    // How it goes down on this leg {how fast (seconds), +4 on what curve, .., +16 how long it stays there (4 numbers), +32 0: the
    // weight moves it, ..}
    const uint32_t leg = Load32(TagData(Load32(data)) + kBuckles);
    if (leg == 0)
        return isSinking;
    const int32_t phase = Short(data + kPhase);
    if (phase == kIsDown)
    {
        // It stays down as long as it would from now on. Which of the four times, the number of players or the difficulty says
        const uint32_t game = TlsSlot(ctx, kGame);
        const int32_t which = std::clamp(Load32(game + 16) == 1 ? Short(game + 332) : 1, 0, 3);
        StoreFloat(data + kStays, Real(leg + 16 + uint32_t(which) * 4));
        return isSinking;
    }
    if (phase != kStandsUp)
        return isSinking;

    // It was standing up: from where it is now it goes down again
    constexpr uint32_t kBoardSize = 300, kBuckleChannel = 6;
    const uint32_t part = data + SignedShort(data + 336), boardKind = Load32(part + 116);
    const uint32_t board = boardKind <= 2 ? boardKind * kBoardSize + kMixingBoards : 0;
    const uint32_t weight = part + Load32(board + 20) + Load32(kWeightSize) * kBuckleChannel + 176, packed = frame.Address(0);
    Store16(packed, Load16(weight));
    Call(ctx, base, short_to_real_scaled, packed);
    StoreFloat(data + kWeightNow, ctx.f1.f64);
    Store16(data + kPhase, kGoesDown);
    StoreFloat(data + kFaster, Real(kZero));
    if (!(std::fabs(Real(leg + 32)) < Real(kAlmostNothing2)))
        return packed;
    ctx.f1.f64 = Single(Real(data + kWeightNow) * Real(leg));
    Call(ctx, base, smooth_number_set_goal, weight, 3u, Load32(leg + 4));
    return weight;
})

// Sets which entry of a giant's mixing board depends on which weight: like those of a vehicle, and two more for the legs that give way.
// (types/mixing_boards.h explains the boards)
//   In:  r3 part: the animations of the giant
//   Out: r3 = as it came
H3_REPLACE_INT(8235FC00, giant_mixing_board_set_up, {
    const uint32_t part = ctx.r3.u32;
    GuestFrame frame(ctx, base, 16);
    Call(ctx, base, vehicle_mixing_board_set_up, part);
    // 300 bytes for each of the three boards {.., +20 where the weights begin in the animations, .., +28 where the overlays do}; +116 says which one
    // it is
    const auto Board = [&] {
        const uint32_t kind = Load32(part + 116);
        return kind <= 2 ? kMixingBoards + kind * 300 : 0;
    };
    // Overlay 3, the animation of the legs that give way: it counts (1) as much as weight 7 says
    const uint32_t overlay = part + Load32(Board() + 28) + Load32(kOverlaySize) * 3;
    Store8(overlay + 192, 1);
    Store8(overlay + 191, 7);
    // And weight 7 itself counts as much as weight 8
    const uint32_t weight = part + Load32(Board() + 20) + Load32(kWeightSize) * 7;
    Store8(weight + 186, 1);
    Store8(weight + 187, 8);
    return part;
})

// Chooses the animations of a giant: like those of a vehicle, and while it sinks to the ground two more, for aiming while it doesn't walk.
//   In:  r3 the giant
//   Out: r3 = nothing of use
H3_REPLACE_INT(82360C70, giant_mixing_board_choose_animations, {
    const uint32_t giant = ctx.r3.u32;
    GuestFrame frame(ctx, base, 48);
    const uint32_t wasChosen = Call(ctx, base, vehicle_mixing_board_choose_animations, giant);
    const uint32_t data = Data(ctx, giant);
    const uint32_t partOffset = SignedShort(data + 336);
    const uint32_t part = partOffset + data;
    if (part == 0)
        return wasChosen;
    const uint32_t isSinking = Call(ctx, base, giant_is_buckling, giant);
    // Its legs carry it: nothing more to do
    if (!True(isSinking))
        return isSinking;
    const uint32_t boardKind = Load32(part + 116);
    const uint32_t weaponKind = Load32(part + 136);
    const uint32_t weapon = Load32(part + 140);
    const uint32_t board = boardKind <= 2 ? boardKind * 300 + kMixingBoards : 0;
    Call(ctx, base, object_play_aiming, part, Load32(board + 44) + part + 176, weaponKind, weapon, 41u);
    const uint32_t boardKindToo = Load32(part + 116);
    const uint32_t boardToo = boardKindToo <= 2 ? boardKindToo * 300 + kMixingBoards : 0;
    // 41 is "aim_still_up" and 43 "aim_still_down": the first two of its aims
    return Call(ctx, base, object_play_aiming, part, Load32(boardToo + 44) + Load32(kAimSize) + part + 176, weaponKind, weapon, 43u);
})

// Forgets a number of an object (at 360).
//   In:  r3 the object
// (name unconfirmed)
H3_REPLACE_INT(82360F88, object_forget_number_360, {
    const uint32_t object = ctx.r3.u32;
    Store32(Data(ctx, object) + 360, kNone);
    return ctx.r3.u32;
})

// Tells a script how many frames the animation of a piece of scenery still needs. Two frames are taken off, so that the script is not
// late.
//   In:  r3 object: the scenery
//   Out: r3 = how many frames
H3_REPLACE_INT(82361150, scenery_get_animation_time, {
    constexpr uint32_t kScenery = 6;
    constexpr int32_t kTakenOff = 2;
    const uint32_t object = ctx.r3.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 32);
    if (object == kNone || Load8(ObjectEntry(ctx, object) + 3) != kScenery)
        return 0;
    const uint32_t data = Data(ctx, object), offset = Load16(data + 336);
    if (offset == 0xFFFF)
        return 0;
    // What plays {the tag with the animations, .., +8 which one, +10 (2 bytes) .. in this tag}
    const uint32_t playing = data + Signed16(offset);
    if (!True(Call(ctx, base, animation_state_keyframes_enabled, playing)))
        return 0;
    const bool isThere = Load16(playing + 10) < 0x8000;
    const uint32_t animation = isThere ? Call(ctx, base, animation_graph_get_animation, TagData(Load32(playing)), Load32(playing + 8)) : 0;
    const double frames = Single(double(Short(animation + 16))), oneFrame = Real(kOneFrame);
    Call(ctx, base, animation_state_seconds_get, playing);
    const double played = ctx.f1.f64, left = Single(frames * oneFrame - played);  // in seconds
    const int32_t framesLeft = int16_t(ppc::Fctiwz(Single(left * Real(kThirty) + Real(kHalf))));
    return Signed16(uint32_t(std::max(framesLeft - kTakenOff, 0)));
})

// Finds the animation that ends a boarding, from the one that is played: only some have one of their own.
//   In:  r3 unit: the character
//   Out: r3 = the name of the animation; 226 ("current") for the usual one
// (name unconfirmed)
H3_REPLACE_INT(823615A0, boarding_get_exit_animation, {
    // Names of ways to move that a character keeps when it leaves; from all others it goes to the usual one
    // +396 is the name of the way it moves now
    const uint32_t name = Load32(Data(ctx, ctx.r3.u32) + 396);
    switch (name)
    {
    case names::kBerserk:
    case names::kFlaming:
    case names::kAsleep:
    case names::kPatrol:
    case names::kCombat:
    case names::kFlee:
    case names::kStunned:
    case names::kClimb: return name;
    default: return names::kCurrent;
    }
})

// Lets the animation of a character jump to a time.
//   In:  r3 unit: the character
//        f1 seconds: the time, in seconds
//   Out: r3 = 1 if it plays one, otherwise 0
// (name unconfirmed)
H3_REPLACE_INT(82361C88, unit_seek_animation, {
    const double seconds = ctx.f1.f64;
    const uint32_t unit = ctx.r3.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 32);
    const uint32_t data = Data(ctx, unit);
    const uint32_t partOffset = SignedShort(data + 336);
    const uint32_t part = partOffset + data;
    // +336 is where its animations are
    const uint32_t isPlaying = Call(ctx, base, animation_state_keyframes_enabled, part);
    if (!True(isPlaying))
        return 0;
    // Only if an animation is there {.., +10 (2 bytes) which, .., +17 its state}. Animations have 30 frames a second
    if (!(Load8(part + 17) == 0 || Load32(part) == kNone || Load16(part + 10) >= 0x8000))
    {
        ctx.f1.f64 = Single(seconds * Real(kThirty));
        Call(ctx, base, animation_state_seek, part);
    }
    return 1;
})

// Does nothing.
H3_REPLACE_INT(82362A04, unused_function_82362a04, {
    return ctx.r3.u32;
})

// Does nothing.
H3_REPLACE_INT(82362A84, unused_function_82362a84, {
    return ctx.r3.u32;
})

// Forgets all places where old objects are cleared away. The sixteen entries are linked: one list for used ones, one for free ones.
//   In:  nothing
H3_REPLACE_INT(82364010, recycling_clear, {
    Store32(TlsSlot(ctx, tls::kRecyclingVolumes) + 4, 0);
    Store32(TlsSlot(ctx, tls::kRecyclingVolumes), kNone);
    // 20 bytes for each entry {+0 the one before, +4 the next one, +8 the area, +12 how many may be left, +16 until when}
    for (uint32_t i = 0, entryAt = TlsSlot(ctx, tls::kRecyclingVolumes) + 12; i < 16; ++i, entryAt += 20)
    {
        const uint32_t next = 1 + i;
        Store32(entryAt - 4, next - 2);
        Store32(entryAt, next);
        Store32(entryAt + 4, kNone);
    }
    // Nothing stands before the first one and behind the last one
    Store32(TlsSlot(ctx, tls::kRecyclingVolumes) + 8, kNone);
    Store32(TlsSlot(ctx, tls::kRecyclingVolumes) + 312, kNone);
    return ctx.r3.u32;
})

// A script names an area of the level where old objects are cleared away, until only some are left.
//   In:  r3 the area
//        r4 mostObjects: how many may be left
//        r5 seconds: for how long this is done
//   Out: r3 = nothing of use
H3_REPLACE_INT(82364118, add_recycling_volume, {
    const uint32_t area = ctx.r3.u32, mostObjects = ctx.r4.u32, seconds = ctx.r5.u32;
    GuestFrame frame(ctx, base, 64);
    if (area == kNone)
        return area;
    // The list: {the first used entry, +4 the first free one, +8 the entries}, 20 bytes each {the one before, +4 the next one, +8 the area,
    // +12 how many may be left, +16 until when}
    const auto List = [&] { return TlsSlot(ctx, tls::kRecyclingVolumes); };
    const auto Entry = [&](uint32_t number) { return List() + 8 + number * 20; };
    if (Load32(List() + 4) == kNone)
    {
        // No free entry: give back the one that ends first
        const uint32_t first = Load32(List());
        uint32_t oldest = first, earliest = Load32(Entry(first) + 16);
        for (uint32_t current = Load32(Entry(first) + 4); current != kNone; current = Load32(Entry(current) + 4))
            if (const uint32_t end = Load32(Entry(current) + 16); int32_t(end) < int32_t(earliest))
            {
                oldest = current;
                earliest = end;
            }
        Call(ctx, base, linked_entry_move, oldest, List(), List() + 4);
    }
    // Take a free entry and fill it
    const uint32_t number = Load32(List() + 4);
    Call(ctx, base, linked_entry_move, number, List() + 4, List());
    const uint32_t entry = Entry(number), time = TlsSlot(ctx, kGameTime);
    Store32(entry + 8, area);
    Store32(entry + 16, SignedShort(time + 4) * seconds + Load32(time + 12));  // the ticks per second, and the time now in ticks
    Store32(entry + 12, mostObjects);
    return number;
})

// Asks for memory for the list of groups of objects that can be cleared away, in the block for one level.
//   In:  r3 owner: gets which piece, and which thread took it
//        r4 bytes: how many bytes
//        r5 name: the name of the piece
//   Out: r3 = where this thread sees it
H3_REPLACE_INT(82364680, recycling_groups_allocate, {
    constexpr uint32_t kThreadList240Connect = 0x82362CF0;
    const uint32_t owner = ctx.r3.u32, bytes = ctx.r4.u32, name = ctx.r5.u32;
    GuestFrame frame(ctx, base, 32);
    return TakeStateTable(ctx, base, kSharedBlock, owner, name, bytes, tls::kRecyclingGroups, kThreadList240Connect);
})

// Gives the memory for that list back.
//   In:  r3 the part: +4 its number
//   Out: r3 = what the called function leaves
H3_REPLACE_INT(82364720, recycling_groups_free, {
    const uint32_t part = ctx.r3.u32;
    Store32(tls::kRecyclingGroups + Load32(ctx.r13.u32), 0);
    return Call(ctx, base, shared_buffer_clear_part, 1u, Load32(part + 4));
})

// Takes a piece of the shared state for the places where old objects are cleared away.
//   In:  r3 owner: gets which piece, and which thread took it
//        r4 name: the name of the piece
//        r5 a second name
//        r6 bytes: how many bytes
//   Out: r3 = where this thread sees it
H3_REPLACE_INT(82364740, recycling_add_to_buffer, {
    constexpr uint32_t kGameStateSetRecyclingVolumes = 0x82112D48;
    const uint32_t owner = ctx.r3.u32, name = ctx.r4.u32, secondName = ctx.r5.u32, bytes = ctx.r6.u32;
    GuestFrame frame(ctx, base, 32);
    return TakeStatePiece(ctx, base, kSharedBlock, owner, name, secondName, bytes, tls::kRecyclingVolumes, kGameStateSetRecyclingVolumes);
})

// Asks for memory for the places where old objects are cleared away. (The same without a name for the group.)
//   In:  r3 part: gets the number of the part and its owner
//        r4 size: how many bytes
//        r5 name: the name of the part
//   Out: r3 = the memory
H3_REPLACE_INT(823647E0, recycling_allocate, {
    const uint32_t part = ctx.r3.u32, size = ctx.r4.u32, name = ctx.r5.u32;
    return Call(ctx, base, recycling_add_to_buffer, part, name, kNoText, size);
})

// Copies a number from one object to another, and sets two switches there.
//   In:  r3 source: from where: +60 the number
//        r4 target: where to
// (name unconfirmed)
H3_REPLACE_INT(823647F8, terminal_menu_note_choice, {
    const uint32_t source = ctx.r3.u32, target = ctx.r4.u32;
    Store32(target + 6792, Load32(source + 60));
    Store8(target + 6817, 0);
    Store8(target + 6808, 1);
    return ctx.r3.u32;
})

// Prepares a new terminal: nobody reads it, and it begins with its first page.
//   In:  r3 the terminal
//   Out: r3 = always 1
H3_REPLACE_INT(82364818, terminal_new, {
    const uint32_t terminal = ctx.r3.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    const uint32_t data = Data(ctx, terminal);
    const double zero = Real(kZero);
    const auto SetToZeroPair = [&](uint32_t offset) { Store64(data + offset, Load64(kZeroVector)); };
    // {+552 (2 bytes) bits, +554 whether somebody reads, +556 for how many ticks so, +558 1 while somebody reads, +560 the page,
    // +564 who, +568 how bright, ..}
    for (uint32_t offset = 552; offset <= 560; offset += 2)
        Store16(data + offset, 0);
    Store32(data + 564, kNone);
    for (const uint32_t offset : {568, 572, 576})
        StoreFloat(data + offset, zero);
    // The pattern on it doesn't move: +580 where it is, +588 where it goes to
    SetToZeroPair(580);
    SetToZeroPair(588);
    StoreFloat(data + 596, zero);
    // The cover is closed: +600 (byte) 1 when it opens, +602 and +604 for how many ticks and how many it takes, +608 how far it is open
    Store8(data + 600, 0);
    Store16(data + 602, 0);
    Store16(data + 604, 0);
    StoreFloat(data + 608, zero);
    StoreFloat(data + 612, Real(kOne));
    // What its screen shows hasn't begun yet
    Store8(data + 616, 0);
    Store8(data + 617, 0);
    Store16(data + 618, 0);
    Store16(data + 620, 0);
    Store16(data + 622, 0);
    SetToZeroPair(624);
    SetToZeroPair(632);
    Store8(data + 640, 0);
    SetToZeroPair(652);
    SetToZeroPair(660);
    Store8(data + 668, 0);
    return 1;
})

// A player begins to read a terminal: the camera goes to it, the picture gets darker, a sound is played, and the player's body is
// hidden.
//   In:  r3 terminal: the terminal {.., +552 (2 bytes) bits, +558 (2 bytes) 1 while somebody reads, +560 (2 bytes) the page, +564 who, ..}
//   Out: r3 = what the called function leaves
H3_REPLACE_INT(823648E0, terminal_begin_reading, {
    constexpr uint32_t kLocksKeys = 0x04000000;  // a bit in the state of the player's keys and sticks
    const uint32_t terminal = ctx.r3.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 192);
    // The terminal's tag: {.., +408 (2 bytes) its number, +412 how bright the picture is while one reads, .., +428 the sound}
    const uint32_t data = Data(ctx, terminal), definition = TagData(Load32(data));
    Call(ctx, base, cameras_set_free, 1u);
    Store8(data + 668, 0);
    Store8(TlsSlot(ctx, tls::kPlayersGlobals) + 216, 1);
    const uint32_t control = TlsSlot(ctx, tls::kPlayerControlGlobals);
    Store32(control, Load32(control) & ~kLocksKeys);

    // The brightness changes within 4 seconds, from where it is now
    const double one = Real(kOne), zero = Real(kZero), fourSeconds = Real(kFour);
    const uint32_t exposure = TlsSlot(ctx, tls::kScriptedExposure);
    const double part = Real(exposure + 12), brightness = Real(definition + 412);
    ctx.f1.f64 = part == zero ? brightness : Real(exposure + 16);
    ctx.f2.f64 = brightness;
    ctx.f3.f64 = part;
    ctx.f4.f64 = one;
    ctx.f5.f64 = fourSeconds;
    Call(ctx, base, scripted_exposure_start);
    if (const uint32_t sound = Load32(definition + 428); sound != kNone)
    {
        ctx.f1.f64 = one;
        Call(ctx, base, scripted_sound_play, sound, terminal, 0u, 0u, 0u, kNone, 0u);
    }

    const uint32_t direction = frame.Address(0), place = frame.Address(16), look = frame.Address(32), angles = frame.Address(48);
    // Moves the camera there within some seconds
    const auto MoveCamera = [&](uint32_t to, uint32_t toAngles, double seconds) {
        ctx.f1.f64 = seconds;
        Call(ctx, base, scripted_camera_move_to, 0u, to, toAngles, 0u, kNone, kNone);
    };
    // In a campaign with several players it doesn't come from the scene, but begins at the eyes of the reader
    if (Load32(TlsSlot(ctx, kGame) + 16) == 1 && int32_t(Call(ctx, base, players_count_active)) > 1)
        if (const uint32_t reader = Load32(data + 564); reader != kNone)
        {
            Call(ctx, base, unit_get_eye_place, reader, place);
            Copy(look, Data(ctx, Load32(data + 564)) + 424, 12);
            Call(ctx, base, vector3d_to_angles, angles, look);
            StoreFloat(angles + 8, zero);  // it doesn't lean
            MoveCamera(place, angles, zero);
        }

    // Then it goes in front of the terminal, a little above its middle, and looks at it
    const uint32_t up = frame.Address(48);
    Copy(look, kZeroVector, 12);
    Call(ctx, base, object_get_origin, terminal, place);
    Call(ctx, base, object_get_orientation, terminal, direction, up);
    double way[3];
    for (uint32_t axis = 0; axis < 3; ++axis)
    {
        const double ahead = Real(direction + axis * 4);
        way[axis] = Single(Real(up + axis * 4) * Real(kThreeFifths) + Single(ahead * Real(kCameraDistance)));
        StoreFloat(direction + axis * 4, Single(ahead * Real(kMinusOne)));
    }
    Call(ctx, base, vector3d_to_angles, look, direction);
    for (uint32_t axis = 0; axis < 3; ++axis)
        StoreFloat(place + axis * 4, Single(Real(place + axis * 4) + way[axis]));
    MoveCamera(place, look, fourSeconds);

    // The terminal is in use, and shows its first page
    Store16(data + 552, Load16(data + 552) & ~1u);
    const uint32_t dataNow = Data(ctx, terminal);
    Store16(dataNow + 558, 1);
    Store16(dataNow + 560, 0);
    Store8(TlsSlot(ctx, tls::kChudGlobalData) + 324, 0);
    // Note which terminals were found: one bit for each
    if (const int32_t number = Short(definition + 408); number > 0)
    {
        const uint32_t foundAt = TlsSlot(ctx, tls::kPlayersGlobals) + 214;
        Store16(foundAt, Load16(foundAt) | ShiftBit(uint32_t(number - 1)));
    }
    return Call(ctx, base, object_set_hidden, Load32(data + 564), 1u);
})

// A player stops reading a terminal: its page is closed, and picture, camera and body are as before.
//   In:  r3 the terminal
//   Out: r3 = nothing of use
H3_REPLACE_INT(82364BC8, terminal_end_reading, {
    constexpr uint32_t kMenuPlace = 4, kClose = 192, kIsReading = 0x04000000;
    const uint32_t terminal = ctx.r3.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 80);
    const uint32_t data = Data(ctx, terminal), definition = TagData(Load32(data));
    if (const uint32_t menu = Call(ctx, base, slot_list_find_last, kMenus, kMenuPlace, menu::kTerminalScreen); menu != 0)
        CallMethod(ctx, base, menu, kClose, 0u, 1u);
    // The player can move again
    Store8(TlsSlot(ctx, tls::kPlayersGlobals) + 216, 0);
    Store32(TlsSlot(ctx, tls::kPlayerControlGlobals), Load32(TlsSlot(ctx, tls::kPlayerControlGlobals)) & ~kIsReading);
    // In half a second the picture gets as bright as it was
    const uint32_t exposure = TlsSlot(ctx, tls::kScriptedExposure);
    ctx.f1.f64 = Real(exposure + 16);
    ctx.f2.f64 = Real(exposure + 16);
    ctx.f3.f64 = Real(exposure + 12);
    ctx.f4.f64 = Real(kZero);
    ctx.f5.f64 = Real(kHalf);
    Call(ctx, base, scripted_exposure_start);
    if (const uint32_t sound = Load32(definition + 444); sound != kNone)
    {
        ctx.f1.f64 = Real(kOne);
        Call(ctx, base, scripted_sound_play, sound, terminal, 0u, 0u, 0u, kNone, 0u);
    }
    // The usual camera, the display, and the reader's body can be seen again
    Call(ctx, base, cameras_set_free, 0u);
    Store8(TlsSlot(ctx, tls::kChudGlobalData) + 324, 1);
    const uint32_t reader = Load32(data + 564);
    const uint32_t left = reader != kNone ? Call(ctx, base, object_set_hidden, reader, 0u) : reader;
    const uint32_t dataNow = Data(ctx, terminal);
    Store16(dataNow + 558, 0);
    Store16(dataNow + 560, 0);
    return left;
})

// Says whether a player can read a terminal now: nobody else does, the player stands in front of it, and with several players all are
// near.
//   In:  r3 the terminal
//        r4 place: where the player stands, or 0 to look only whether it is free
//   Out: r3 = 1 or 0
H3_REPLACE_INT(82365C60, terminal_can_be_read, {
    constexpr uint32_t kCampaign = 1, kSomebodyComes = 1;
    const uint32_t terminal = ctx.r3.u32, place = ctx.r4.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 96);
    const uint32_t up = frame.Address(0), forward = frame.Address(16), at = frame.Address(32);
    // Somebody reads it, or wants to
    const uint32_t data = Data(ctx, terminal);
    if (Load16(data + 554) != 0 || (Load16(data + 552) & kSomebodyComes) != 0)
        return 0;
    if (place == 0)
        return 1;

    // Does the player stand in front of it? The angle to its "forward" must be less than 45 degrees; heights don't count
    Call(ctx, base, object_get_origin, terminal, at);
    Call(ctx, base, object_get_orientation, terminal, forward, up);
    const double x = Real(at), y = Real(at + 4), z = Real(at + 8);
    const uint32_t direction = up;  // "up" isn't needed any more
    StoreFloat(direction, Single(Real(place) - x));
    StoreFloat(direction + 4, Single(Real(place + 4) - y));
    StoreFloat(direction + 8, Real(kZero));
    // Give the direction a length of 1
    Call(ctx, base, vector3d_normalize, direction);
    const double alongX = Single(Real(direction) * Real(forward));
    const double alongXY = Single(Real(forward + 4) * Real(direction + 4) + alongX);
    if (!(Single(Real(forward + 8) * Real(direction + 8) + alongXY) > Real(kCosine45)))
        return 0;

    // Several players in the campaign: all who live must be nearer than 2 units (4 is the square of that)
    if (Load32(TlsSlot(ctx, kGame) + 16) != kCampaign || int32_t(Call(ctx, base, players_count_active)) <= 1)
        return 1;
    // An iterator over the players {the player, +4 the list, +8 and +12 where it is}
    const uint32_t iterator = forward;
    Store32(iterator + 12, kNone);
    Store32(iterator + 8, kNone);
    Store32(iterator + 4, TlsSlot(ctx, kPlayers));
    const auto Next = [&] {
        // Go through all entries of the table that are in use
        Store32(iterator, Call(ctx, base, data_iterator_next, iterator + 4));
        return Load32(iterator);
    };
    for (uint32_t player; (player = Next()) != 0;)
    {
        const uint32_t body = Load32(player + 40);
        if (body == kNone)
            continue;
        Call(ctx, base, object_get_origin, body, at);
        const double dx = Single(x - Real(at)), dy = Single(y - Real(at + 4)), dz = Single(z - Real(at + 8));
        if (Single(dx * dx + Single(dz * dz + Single(dy * dy))) > Real(kFour))
            return 0;
    }
    return 1;
})

// Tells whether a changing part of a terminal is on: its number at 600, turned around while the two numbers at 602 and 604 are
// different.
//   In:  r3 the terminal
//   Out: r3 = 1 or 0
// (name unconfirmed)
H3_REPLACE_INT(82366250, terminal_get_switch, {
    const uint32_t terminal = ctx.r3.u32;
    const uint32_t data = Data(ctx, terminal);
    if (Load16(data + 604) == uint32_t(Load16(data + 602)))
        return uint32_t(Load8(data + 600));
    return (uint32_t(Load8(data + 600)) == 0 ? 1u : 0u);
})

// Notes for every user that this terminal was read. Who has read all seven gets an achievement.
//   In:  r3 the terminal
//   Out: r3 = a leftover
H3_REPLACE_INT(82366298, terminal_note_read, {
    constexpr uint32_t kCampaign = 1, kLegendary = 3;                    // a kind of game, a difficulty
    constexpr uint32_t kUserSize = 2512, kIsPlaying = 1 << 2;            // a user {bits (2 bytes), .., +8 the settings}
    constexpr uint32_t kSettings = 8, kSeen = 152, kSeenLegendary = 154;  // in the settings: a bit for each terminal that was read
    constexpr uint32_t kNumber = 408;                                    // in the terminal's tag: which one it is, from 1 on
    constexpr uint32_t kAllSeven = 0x7F, kReadAllTerminals = 12;         // the achievement
    const uint32_t terminal = ctx.r3.u32;
    GuestFrame frame(ctx, base, 80);
    const uint32_t definition = TagData(Load32(Data(ctx, terminal))), game = TlsSlot(ctx, kGame);
    // At the highest difficulty the terminals show other texts, which are counted for themselves
    const bool isLegendary = Load32(game + 16) == kCampaign && Short(game + 332) >= int32_t(kLegendary);
    for (uint32_t user = 0; user != kNone; user = NextUser(user))
    {
        // For each user of this console
        const uint32_t record = kConsoleUsers + user * kUserSize, settings = record + kSettings;
        if (True(Call(ctx, base, user_is_signed_in, record)) || (Load16(record) & kIsPlaying) != 0)
        {
            const uint32_t seen = uint32_t(Short(settings + (isLegendary ? kSeenLegendary : kSeen)));
            const uint32_t bit = ShiftBit(uint32_t(Short(definition + kNumber)) - 1);
            // This terminal is new for this user
            if ((seen & bit) == 0)
            {
                const uint32_t seenNow = seen | bit;
                if ((seenNow & kAllSeven) == kAllSeven)
                    Call(ctx, base, user_unlock_achievement, user, kReadAllTerminals, 0u);
                if (isLegendary)
                    Call(ctx, base, user_settings_set_terminals_read, settings, Signed16(seenNow), 1u);
                else
                    Call(ctx, base, user_settings_set_terminals_seen, settings, Signed16(seenNow), 1u);
            }
        }
    }

    // Remember it for this game, too
    const int32_t number = Short(definition + kNumber);
    if (number > 0)
    {
        const uint32_t players = TlsSlot(ctx, tls::kPlayersGlobals);
        Store16(players + 212, ShiftBit(uint32_t(number) - 1) | Load16(players + 212));
    }
    return ctx.r3.u32;
})

// Lets a turret shoot by itself at whoever is in a trigger volume of the level.
//   In:  r3 turret: the state of the turret {four handles: at whom and how it shoots, +16 who is responsible for its shots (12 bytes),
//        +28 (byte) whether somebody is, +32 the volume, +36 how far away it shoots, +40 and +44 two more numbers}
//        r4 vehicle: the turret as an object
//        r5 volume: the trigger volume, or kNone to end it
//        r9 owner: who is responsible for its shots, or kNone
//        f1 distance: how far away it shoots, or 0
//        f2 and f3: two more numbers of the script (not known)
//   Out: r3 = always 1
H3_REPLACE_INT(823671A0, turret_set_target, {
    constexpr uint32_t kHandles = 4, kOwner = 16, kHasOwner = 28, kVolume = 32, kDistance = 36, kSecond = 40, kThird = 44;
    constexpr uint32_t kForward = 96, kLooksTo = 1896;  // in the vehicle's data: where it points, where the turret looks to
    const uint32_t turret = ctx.r3.u32, vehicle = ctx.r4.u32, volume = ctx.r5.u32, owner = ctx.r9.u32;
    const double distance = ctx.f1.f64, second = ctx.f2.f64, third = ctx.f3.f64;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 32);
    const uint32_t data = Data(ctx, vehicle);
    // Forget everything: nobody is responsible, no goal, no ways of shooting
    const double zero = Real(kZero);
    Store8(turret + kHasOwner, 0);
    Copy(turret + kOwner, kNobody, 12);
    for (const uint32_t number : { kDistance, kSecond, kThird })
        StoreFloat(turret + number, zero);
    for (uint32_t i = 0; i < kHandles; ++i)
        Store32(turret + i * 4, kNone);

    Store32(turret + kVolume, volume);
    if (volume != kNone)
    {
        StoreFloat(turret + kDistance, distance > zero ? distance : zero);
        StoreFloat(turret + kSecond, second);
        StoreFloat(turret + kThird, third);
    }
    if (owner != kNone)
    {
        Call(ctx, base, unit_get_damage_owner, owner, turret + kOwner);
        Store8(turret + kHasOwner, 1);
    }
    // It begins by looking to where the vehicle points
    Copy(data + kLooksTo, data + kForward, 12);
    return 1;
})

// Asks for memory for the antennas at the start of the game: at most twelve.
//   Out: r3 = the list
H3_REPLACE_INT(823674C0, antennas_initialize, {
    GuestFrame frame(ctx, base, 16);
    const uint32_t list = Call(ctx, base, data_make, kAntennaName, 12u, 100u, 0u, kAntennaPart);
    Store32(tls::kAntennas + Load32(ctx.r13.u32), list);
    return list;
})

// Empties the list of antennas when a new level begins.
//   Out: r3 = what the called function leaves
H3_REPLACE_INT(82367508, antennas_initialize_for_new_map, {
    Store8(TlsSlot(ctx, tls::kAntennas) + 41, 1);
    return Call(ctx, base, piece_store_reset, TlsSlot(ctx, tls::kAntennas));
})

// Marks the list of antennas as not in use when a level is left.
H3_REPLACE_INT(82367520, antennas_dispose_from_old_map, {
    Store8(TlsSlot(ctx, tls::kAntennas) + 41, 0);
    return ctx.r3.u32;
})
