// Functions for loading weapons, for areas of multiplayer matches, and for devices (doors, lifts, switches) and their groups.
//
// They call other functions of the game or change its memory, in the same order as the original.
// H3Native/README.md explains how to read these functions; names are guesses.

#include "game/game_state_layout.h"
#include "objects/call_helpers.h"
#include "replace.h"
#include "types/variables_levels.h"
#include "types/variables_objects.h"
#include "types/string_names.h"

#include <bit>
#include <cmath>
#include <cstdint>

namespace names = h3::native::names;  // the game's own names for parts, animations and values

H3_GAME_FUNCTION(82085528, datum_delete);
H3_GAME_FUNCTION(8209A080, object_get_origin);
H3_GAME_FUNCTION(820A8988, object_changed);
H3_GAME_FUNCTION(820AAE70, datum_new);
H3_GAME_FUNCTION(820AC748, object_try_and_get_and_verify_type);
H3_GAME_FUNCTION(820ADF48, object_get_aim_target_position);
H3_GAME_FUNCTION(820C0500, weapon_set_ammunition_when_placed);
H3_GAME_FUNCTION(820C9180, object_get_world_matrix);
H3_GAME_FUNCTION(820DB4C8, animation_state_record_clear);
H3_GAME_FUNCTION(820E2C20, object_wake);
H3_GAME_FUNCTION(820E2F78, object_set_fixed_in_physics);
H3_GAME_FUNCTION(820ED598, matrix4x3_transform_vector);
H3_GAME_FUNCTION(820FC7C8, object_set_persistent);
H3_GAME_FUNCTION(820FCF30, object_markers_get);
H3_GAME_FUNCTION(82103118, object_iterator_next);
H3_GAME_FUNCTION(82122200, animation_manager_start_named);
H3_GAME_FUNCTION(821302F0, weapon_owner_play_animation);
H3_GAME_FUNCTION(82130378, weapon_ammo_total);
H3_GAME_FUNCTION(821EC160, data_make);
H3_GAME_FUNCTION(821EC288, data_dispose);
H3_GAME_FUNCTION(821EC580, piece_store_reset);
H3_GAME_FUNCTION(82250708, body_choose_how_it_moves);
H3_GAME_FUNCTION(82251170, physics_delete_all);
H3_GAME_FUNCTION(82251BE0, body_remove_from_world);
H3_GAME_FUNCTION(82251F00, physics_object_set_moving);
H3_GAME_FUNCTION(8228E6F8, device_start_animation);
H3_GAME_FUNCTION(822B1E90, point_in_sphere);
H3_GAME_FUNCTION(822B1EF8, cylinder_test_point);
H3_GAME_FUNCTION(822B2170, box_contains_point);
H3_GAME_FUNCTION(8231C7E0, object_try_and_get_2);
H3_GAME_FUNCTION(82324878, unit_stop_zoom);
H3_GAME_FUNCTION(823272C8, unit_update_held_flags);
H3_GAME_FUNCTION(8234AA38, weapon_take_rounds);
H3_GAME_FUNCTION(8234AC10, weapon_wait_for_host_numbers);
H3_GAME_FUNCTION(8234E188, weapon_play_effect_or_sound);
H3_GAME_FUNCTION(823503E8, weapon_set_state);
H3_GAME_FUNCTION(82350678, weapon_set_magazine_state);
H3_GAME_FUNCTION(82350F90, weapon_has_infinite_ammo);
H3_GAME_FUNCTION(82351D30, area_contains_point);
H3_GAME_FUNCTION(82352288, area_find_ball_around_box);
H3_GAME_FUNCTION(82353AC8, vehicle_get_turret_physics_state);
H3_GAME_FUNCTION(82354D48, multiplayer_universal_get_customized_character);
H3_GAME_FUNCTION(823585D0, device_delete_groups);
H3_GAME_FUNCTION(82358840, device_group_from_index);
H3_GAME_FUNCTION(82358938, device_group_set);
H3_GAME_FUNCTION(82358BA8, device_group_set_immediate);
H3_GAME_FUNCTION(82358CF8, object_tree_devices_wake);
H3_GAME_FUNCTION(823593D0, device_group_new);
H3_GAME_FUNCTION(82359FD8, device_start_position_animation);
H3_GAME_FUNCTION(8235A088, device_start_power_animation);
H3_GAME_FUNCTION(8235CB10, item_fall_if_replaced);
H3_GAME_FUNCTION(82365C60, terminal_can_be_read);
H3_GAME_FUNCTION(823671A0, turret_set_target);
H3_GAME_FUNCTION(8236F6B8, control_use);
H3_GAME_FUNCTION(823AA930, unit_mark_parent_weapon_slot);
H3_GAME_FUNCTION(82467080, shown_area_add);
H3_GAME_FUNCTION(8258E090, memory_copy);
H3_GAME_FUNCTION(8258E5C0, memory_fill);  // memset

namespace
{
    using namespace h3::native::objects::call_helpers;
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
    using objects::Single;
    using objects::TlsSlot;

    // Where the addresses of some of the game's tables are in the thread's list
    // the groups of devices: a group has one number, such as its power or its position ("device groups")
    constexpr uint32_t kDeviceGroups = 296;

    // Places in the game's memory
    constexpr uint32_t kStepUp = 0x82022838;  // 0.05
    constexpr uint32_t kLookX = 0x8203AACC;  // 1 (nine numbers: a turn that turns nothing)
    constexpr uint32_t kLookY = 0x8203AAD0;  // 0
    constexpr uint32_t kLookZ = 0x8203AAD4;  // 0
    constexpr uint32_t kLeftX = 0x8203AAD8;  // 0
    constexpr uint32_t kLeftY = 0x8203AADC;  // 1
    constexpr uint32_t kLeftZ = 0x8203AAE0;  // 0
    constexpr uint32_t kUpX = 0x8203AAE4;  // 0
    constexpr uint32_t kUpY = 0x8203AAE8;  // 0
    constexpr uint32_t kUpZ = 0x8203AAEC;  // 1
    constexpr uint32_t kGroupsName = 0x820436F0;  // the text "device groups"
    constexpr uint32_t kGroupsPart = 0x8279DBF8;  // the part of memory for the groups
    constexpr uint32_t kDevicesAreReady = 0x827F1955;  // 1 while there is memory for the groups
}

// Gives a weapon of the level what the level says about it: its shots, whether it hangs still in the air, and whether it stays for ever.
//   In:  r3 the weapon
//        r4 placement: its place in the level: +112 bits: 1 it doesn't fall at first, 4 explosions move it
H3_REPLACE_INT(82349958, weapon_place, {
    const uint32_t weapon = ctx.r3.u32, placement = ctx.r4.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 32);
    const uint32_t data = Data(ctx, weapon);
    Call(ctx, base, weapon_set_ammunition_when_placed, weapon, placement);
    Call(ctx, base, object_set_fixed_in_physics, weapon, Load32(placement + 112) & 1);
    Call(ctx, base, object_set_persistent, weapon, 1u);
    // Bit 4 of the weapon's own bits (+352): explosions don't move it
    if (((Load32(placement + 112) >> 2) & 1) == 0)
    {
        Store8(data + 352, uint32_t(Load8(data + 352)) | 4);
        // One that can fall begins a bit above the ground
        if ((Load32(placement + 112) & 1) == 0)
            StoreFloat(data + 92, Single(Real(data + 92) + Real(kStepUp)));
        Call(ctx, base, item_fall_if_replaced, weapon);
        return weapon;
    }
    Store8(data + 352, uint32_t(Load8(data + 352)) & 0xFB);
    if ((Load32(placement + 112) & 1) == 0)
        StoreFloat(data + 92, Single(Real(data + 92) + Real(kStepUp)));
    Call(ctx, base, item_fall_if_replaced, weapon);
    return weapon;
})

// Damage has destroyed a trigger of a weapon (the damage says "kills weapon primary trigger" or "secondary"): its barrel gets bit 4.
//   In:  r3 the weapon
//        r4 barrel: which barrel
//   Out: r3 = 1, or 0 if there is no such barrel
H3_REPLACE_INT(8234A978, weapon_kill_trigger, {
    const uint32_t weapon = ctx.r3.u32, barrel = ctx.r4.u32;
    const uint32_t data = Data(ctx, weapon);
    // The weapon doesn't have so many barrels
    if (int32_t(Load32(TagData(Load32(data)) + 1116)) <= int32_t(barrel))
        return 0;
    const uint32_t offset = barrel * 52;
    const uint32_t barrelData = offset + data;
    Store16(barrelData + 440, uint32_t(Load16(barrelData + 440)) | 4);
    return 1;
})

// Damage has hurt a trigger of a weapon (the damage says "damages weapon primary trigger" or "secondary"): its barrel gets bit 32.
//   In:  r3 the weapon
//        r4 barrel: which barrel
//   Out: r3 = 1, or 0 if there is no such barrel
// (name unconfirmed)
H3_REPLACE_INT(8234A9D8, weapon_damage_trigger, {
    const uint32_t weapon = ctx.r3.u32, barrel = ctx.r4.u32;
    const uint32_t data = Data(ctx, weapon);
    // The weapon doesn't have so many barrels
    if (int32_t(Load32(TagData(Load32(data)) + 1116)) <= int32_t(barrel))
        return 0;
    const uint32_t offset = barrel * 52;
    const uint32_t barrelData = offset + data;
    Store16(barrelData + 440, uint32_t(Load16(barrelData + 440)) | 32);
    return 1;
})

// Moves as many shots as possible from one weapon into another of the same kind. For weapons with energy, the fuller one is kept.
//   In:  r3 weapon: the weapon that gets the shots
//        r4 other: the weapon that gives them
//   Out: r3 = a leftover
H3_REPLACE_INT(8234B1B8, weapon_take_ammunition_from_weapon, {
    const uint32_t weapon = ctx.r3.u32, other = ctx.r4.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 32);
    const uint32_t data = Data(ctx, weapon), otherData = Data(ctx, other);
    Call(ctx, base, object_wake, weapon);
    const uint32_t leftover = Call(ctx, base, object_wake, other), weaponTag = Load32(data);
    // Only weapons of the same kind have the same shots
    if (weaponTag != Load32(otherData))
        return leftover;
    // Moves as many shots as there is room for
    const auto Move = [](uint32_t to, uint32_t most, uint32_t from) {
        const uint32_t shots = SignedShort(to), others = SignedShort(from);
        if (int32_t(shots) >= int32_t(most) || int32_t(others) <= 0)
            return;
        const uint32_t room = most - shots, moved = int32_t(others) <= int32_t(room) ? others : room;
        Store16(to, shots + moved);
        Store16(from, Load16(from) - moved);
    };
    // Each magazine: in a weapon it has 24 bytes (shots in reserve at +570, loaded ones at +574), in the weapon's file 128 (+12 the most in reserve)
    const uint32_t definition = TagData(weaponTag);
    for (uint32_t i = 0; int32_t(i) < int32_t(Load32(definition + 1092)); ++i)
    {
        const uint32_t reserve = data + 570 + i * 24, otherReserve = otherData + 570 + i * 24,
                       most = SignedShort(Load32(definition + 1096) + i * 128 + 12);
        // First the shots that are not loaded, then those in its magazine. They also go into the reserve: nothing gets loaded here
        Move(reserve, most, otherReserve);
        Move(reserve, most, otherReserve + 4);
    }
    // The energy: +400 says how much of it is gone. Exchange it if the other weapon has more left
    const double energy = Real(data + 400), otherEnergy = Real(otherData + 400);
    if (energy > otherEnergy)
    {
        StoreFloat(data + 400, otherEnergy);
        StoreFloat(otherData + 400, energy);
    }
    return leftover;
})

// Tells who holds a weapon in the hand.
//   In:  r3 the weapon
//   Out: r3 = the character, or kNone
H3_REPLACE_INT(8234BAC8, weapon_get_holder, {
    const uint32_t weapon = ctx.r3.u32;
    const uint32_t data = Data(ctx, weapon);
    if (Load8(data + 353) == 0)
        return kNone;
    return Load32(data + 364);
})

// Puts shots into a magazine at the end of reloading: as many as one step of reloading gives, and not more than there are.
//   In:  r3 the weapon
//        r4 magazine: which magazine
//   Out: r3 = what the called function leaves
H3_REPLACE_INT(8234CBD0, weapon_fill_magazine, {
    const uint32_t weapon = ctx.r3.u32, magazine = ctx.r4.u32;
    GuestFrame frame(ctx, base, 64);
    const uint32_t index = Signed16(magazine), data = Data(ctx, weapon);
    // The facts about the magazine in the definition, 128 bytes each {bits, .., +10 how much it holds, .., +20 how much one step of reloading gives},
    // and its state, 24 bytes each {the shots in it, .., +6 and +8 its two moments, +10 for how long the weapon can't fire}
    const uint32_t facts = Load32(TagData(Load32(data)) + 1096) + (index << 7), state = data + 574 + index * 24;
    // Bit 1 ("wastes rounds when reloaded"): the old magazine is thrown away with the shots in it
    if ((Load32(facts) & 1) != 0)
        Store16(state, 0);
    // One step more is loaded, as far as there are shots
    const bool isEndless = True(Call(ctx, base, weapon_has_infinite_ammo, weapon));
    uint32_t step = SignedShort(facts + 20);
    if (!isEndless)
    {
        const uint32_t shotsThere = Call(ctx, base, weapon_ammo_total, weapon, index, 0u);
        if (int32_t(shotsThere) < int32_t(step))
            step = shotsThere;
    }
    // Never more than the magazine holds
    const uint32_t before = SignedShort(state), wanted = Signed16(before + step);
    const uint32_t loaded = int32_t(wanted) > Short(facts + 10) ? SignedShort(facts + 10) : wanted;
    // Take the shots from the total
    if (!isEndless && (Load8(data + 352) & 2) != 0)
        Call(ctx, base, weapon_take_rounds, weapon, index, loaded - before);
    Store16(state, loaded);
    Call(ctx, base, weapon_wait_for_host_numbers, weapon);
    // The weapon can't fire for as long as the magazine still needs; its two moments are over
    Store16(data + 388, Short(data + 388) <= Short(state + 10) ? Load16(state + 10) : Load16(data + 388));
    Store16(state + 6, kNone);
    Store16(state + 8, kNone);
    return Call(ctx, base, unit_mark_parent_weapon_slot, weapon);
})

// Ends reloading: the character plays the end of the animation, or nothing if it was stopped in the middle.
//   In:  r3 the weapon
//        r4 magazine: which magazine
//        r5 isInterrupted: 1 if it was stopped
//   Out: r3 = what the called function leaves
H3_REPLACE_INT(8234CD38, weapon_stop_reloading, {
    const uint32_t weapon = ctx.r3.u32, magazine = ctx.r4.u32, isInterrupted = ctx.r5.u32;
    GuestFrame frame(ctx, base, 32);
    const uint32_t data = Data(ctx, weapon);
    if (True(isInterrupted))
        Call(ctx, base, weapon_owner_play_animation, weapon, 0u);
    else
    {
        const uint32_t offset = Signed16(magazine) * 24;
        const uint32_t magazineData = data + offset;
        // The magazine was in its last step (3): the holder plays movement 12
        if (Load16(magazineData + 564) == 3)
            Call(ctx, base, weapon_owner_play_animation, weapon, 12u);
        else if (True(isInterrupted) || Load16(magazineData + 564) != 4)
            Call(ctx, base, weapon_owner_play_animation, weapon, 0u);
    }
    // 5: wait until the weapon can be made ready
    return Call(ctx, base, weapon_set_magazine_state, weapon, magazine, 5u);
})

// After a shot: some weapons have to be made ready by hand for the next one. Begins this, if the weapon does nothing else.
//   In:  r3 the weapon
//        r4 magazine: which magazine
//   Out: r3 = a leftover
// (name unconfirmed)
H3_REPLACE_INT(8234CDF0, weapon_begin_chambering, {
    const uint32_t weapon = ctx.r3.u32, magazine = ctx.r4.u32;
    constexpr uint32_t kIdle = 0, kWaitsForChambering = 5, kIsChambering = 6;       // states of a magazine
    constexpr uint32_t kMagazines = 564, kMagazineSize = 24, kState = 384, kFirstTrigger = 540, kSecondTrigger = 552;  // in the weapon's data
    constexpr uint32_t kMagazineKinds = 1096, kMagazineKindSize = 128, kChamberingEffect = 96;                         // in its definition
    constexpr uint32_t kChamberFirst = 3;  // states of a weapon: 3 "chamber_1", 4 "chamber_2"
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 32);
    const uint32_t data = Data(ctx, weapon), which = Signed16(magazine), state = SignedShort(data + kMagazines + which * kMagazineSize);
    // Neither of the two triggers is pulled, and the weapon is not in the middle of something
    if ((state != kIdle && state != kWaitsForChambering) || Load8(data + kFirstTrigger) != 0 || Load8(data + kSecondTrigger) != 0
        || Short(data + kState) > 2)
        return weapon;
    const uint32_t kinds = Load32(TagData(Load32(data)) + kMagazineKinds);
    ctx.f1.f64 = Real(kZero);
    ctx.f2.f64 = Real(kZero);
    Call(ctx, base, weapon_play_effect_or_sound, weapon, kNone, Load32(kinds + which * kMagazineKindSize + kChamberingEffect));
    Call(ctx, base, weapon_set_state, weapon, kChamberFirst + which, 0u);
    return Call(ctx, base, weapon_set_magazine_state, weapon, magazine, kIsChambering);
})

// A trigger begins to follow a target ("track" in the file of the weapon): it goes into state 3, which has no time. The holder stops
// zooming if the weapon has no scope of its own.
//   In:  r3 the weapon
//        r4 trigger: which trigger
//   Out: r3 = a leftover
// (name unconfirmed)
H3_REPLACE_INT(8234E498, weapon_trigger_begin_tracking, {
    const uint32_t weapon = ctx.r3.u32, trigger = ctx.r4.u32;
    const uint32_t data = Data(ctx, weapon);
    const uint32_t holder = Load8(data + 353) != 0 ? Load32(data + 364) : kNone;
    Store16(Signed16(trigger) * 12 + data + 544, 0);
    Store8((Signed16(trigger) + 45) * 12 + data, 3);
    // Nobody holds the weapon
    if (holder == kNone)
        return holder;
    return Call(ctx, base, unit_stop_zoom, holder, 1u);
})

// Does nothing.
H3_REPLACE_INT(8234E50C, unused_function_8234e50c, {
    return ctx.r3.u32;
})

// A trigger holds its target now: it goes into state 6 for the "lock-on hold time" of the weapon.
// The holder stops zooming if the weapon has no scope of its own.
//   In:  r3 the weapon
//        r4 trigger: which trigger
//   Out: r3 = a leftover
// (name unconfirmed)
H3_REPLACE_INT(8234E510, weapon_trigger_hold_lock_on, {
    const uint32_t weapon = ctx.r3.u32, trigger = ctx.r4.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 16);
    const uint32_t data = Data(ctx, weapon);
    const uint32_t weaponTag = Load32(data);
    const uint32_t definition = TagData(weaponTag);
    const uint32_t triggers = Load32(definition + 1108);
    const uint32_t holder = Load8(data + 353) != 0 ? Load32(data + 364) : kNone;
    // Seconds into ticks of the game, rounded
    const double seconds = Real(triggers + Signed16(trigger) * 144 + 132);
    const uint32_t ticksPerSecond = SignedShort(TlsSlot(ctx, kGameTime) + 4);
    Store8((Signed16(trigger) + 45) * 12 + data, 6);
    const double half = Real(kHalf);
    Store16(Signed16(trigger) * 12 + data + 544, ToWhole(Single(ToReal(ticksPerSecond) * seconds + half)));
    // Nobody holds the weapon
    if (holder == kNone)
        return holder;
    return Call(ctx, base, unit_stop_zoom, holder, 1u);
})

// A trigger begins to catch a target: it goes into state 5 for the "lock-on acquire time" of the
// weapon. The holder stops zooming if the weapon has no scope of its own.
//   In:  r3 the weapon
//        r4 trigger: which trigger
//   Out: r3 = a leftover
// (name unconfirmed)
H3_REPLACE_INT(8234E608, weapon_trigger_begin_lock_on, {
    const uint32_t weapon = ctx.r3.u32, trigger = ctx.r4.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 16);
    const uint32_t data = Data(ctx, weapon);
    const uint32_t weaponTag = Load32(data);
    const uint32_t definition = TagData(weaponTag);
    const uint32_t triggers = Load32(definition + 1108);
    const uint32_t holder = Load8(data + 353) != 0 ? Load32(data + 364) : kNone;
    // Seconds into ticks of the game, rounded
    const double seconds = Real(triggers + Signed16(trigger) * 144 + 136);
    const uint32_t ticksPerSecond = SignedShort(TlsSlot(ctx, kGameTime) + 4);
    Store8((Signed16(trigger) + 45) * 12 + data, 5);
    const double half = Real(kHalf);
    Store16(Signed16(trigger) * 12 + data + 544, ToWhole(Single(ToReal(ticksPerSecond) * seconds + half)));
    // Nobody holds the weapon
    if (holder == kNone)
        return holder;
    return Call(ctx, base, unit_stop_zoom, holder, 1u);
})

// Does nothing.
H3_REPLACE_INT(8234E8B0, unused_function_8234e8b0, {
    return ctx.r3.u32;
})

// Gives the target that a weapon has had less than a second ago.
//   In:  r3 the weapon
//        r4 targetAt: gets the target
//        r5 partAt: gets which part of it
//   Out: r3 = 1, or 0 if there is none
// (name unconfirmed)
H3_REPLACE_INT(82351120, weapon_get_recent_target, {
    const uint32_t weapon = ctx.r3.u32, targetAt = ctx.r4.u32, partAt = ctx.r5.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 48);
    const uint32_t data = Data(ctx, weapon);
    const uint32_t ticksPerSecond = SignedShort(TlsSlot(ctx, kGameTime) + 4);
    const uint32_t now = Load32(TlsSlot(ctx, kGameTime) + 12);
    const uint32_t lastTime = Load32(data + 620);
    // A second in ticks: when was the target seen last (+620)?
    const double half = Real(kHalf);
    if (!(int32_t(now - lastTime) < int32_t(ToWhole(Single(ToReal(ticksPerSecond) + half)))))
        return 0;
    const uint32_t target = Load32(data + 420);
    if (target == kNone)
        return 0;
    // Does it still exist?
    const uint32_t targetData = Call(ctx, base, object_try_and_get_2, target, kNone);
    if (targetData == 0)
        return 0;
    const uint32_t part = Load8(data + 382);
    Store32(targetAt, target);
    Store8(partAt, part);
    return 1;
})

// Gives the place of an object that marks a place of a multiplayer match, and how it is turned. It can have a marker for this.
//   In:  r3 the object
//        r4 position: gets the place
//        r5 forward: gets the direction to the front
//        r6 up: gets the direction up
//   Out: r3 = what the called function leaves
H3_REPLACE_INT(82351C40, object_get_spawn_place, {
    const uint32_t object = ctx.r3.u32, position = ctx.r4.u32, forward = ctx.r5.u32, up = ctx.r6.u32;
    GuestFrame frame(ctx, base, 224);
    const uint32_t data = Data(ctx, object);
    // The settings for multiplayer matches of the object (they lie at the offset in +340) can name a marker (+56)
    const uint32_t marker = Load32(SignedShort(data + 340) + data + 56);
    uint32_t useObject = 1;
    if (marker != kNone && marker != 0)
    {
        // The marker's place and turn in the level, 52 bytes from byte 120 of what comes back
        const uint32_t count = Call(ctx, base, object_markers_get, object, marker, frame.Address(64), 1u, 1u);
        if (int16_t(count) > 0)
        {
            Call(ctx, base, memory_copy, frame.Address(0), frame.Address(120), 52u);
            useObject = 0;
        }
    }
    // Without a marker: the middle of the object itself
    if (True(useObject))
        Call(ctx, base, object_get_world_matrix, object, frame.Address(0));
    // Bytes 40 to 51 of a frame are its place; the first direction is the front, the third one is up
    const uint32_t z = Load32(frame.Address(48));
    const uint32_t x = Load32(frame.Address(40));
    Store32(position + 4, Load32(frame.Address(44)));
    Store32(position + 8, z);
    Store32(position, x);
    Call(ctx, base, matrix4x3_transform_vector, frame.Address(0), kLookX, forward);
    return Call(ctx, base, matrix4x3_transform_vector, frame.Address(0), kUpX, up);
})

// Says whether a point lies in an area. An area is a ball, a cylinder or a box. The ball around it is tested first, because this is
// quick.
//   In:  r3 the point
//        r4 the area: +0 the shape (1 ball, 2 cylinder, 3 box), +8 to +20 its size, +24 its place and turn, +64 and +76 the ball around it
//   Out: r3 = 1 or 0
H3_REPLACE_INT(82351D30, area_contains_point, {
    const uint32_t point = ctx.r3.u32, area = ctx.r4.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 16);
    const uint32_t shape = Load32(area);
    if (shape != 1)
    {
        if (shape != 2)
        {
            // None of the three shapes: nothing is inside
            if (shape != 3)
                return 0;
            ctx.f1.f64 = Real(area + 76);
            const uint32_t isNear = Call(ctx, base, point_in_sphere, point, area + 64);
            if (!True(isNear))
                return 0;
            // A box: width, length and height. The height goes from its place up (+16) and down (+20)
            ctx.f1.f64 = Real(area + 8);
            ctx.f2.f64 = Real(area + 12);
            ctx.f3.f64 = Single(Real(area + 16) + std::fabs(Real(area + 20)));
            return Call(ctx, base, box_contains_point, point, area + 24);
        }
        ctx.f1.f64 = Real(area + 76);
        const uint32_t isNear = Call(ctx, base, point_in_sphere, point, area + 64);
        if (!True(isNear))
            return 0;
        // A cylinder: how thick, and how high (up and down together)
        ctx.f1.f64 = Real(area + 8);
        ctx.f2.f64 = Single(Real(area + 16) + std::fabs(Real(area + 20)));
        return Call(ctx, base, cylinder_test_point, point, area + 24, 0u, 0u, 0u);
    }
    ctx.f1.f64 = Real(area + 76);
    return Call(ctx, base, point_in_sphere, point, area + 64);
})

// Says whether a player is in an area: the feet or the head must be in it.
//   In:  r3 the player
//        r4 the area
//   Out: r3 = 1 or 0
H3_REPLACE_INT(82351E38, player_is_in_area, {
    const uint32_t player = ctx.r3.u32, area = ctx.r4.u32;
    GuestFrame frame(ctx, base, 64);
    // Without a body the player is nowhere
    const uint32_t body = Load32(TlsElement(ctx, kPlayers, player, 880) + 40);
    if (body == kNone)
        return 0;
    Call(ctx, base, object_get_origin, body, frame.Address(0));
    Call(ctx, base, object_get_aim_target_position, body, frame.Address(12));
    // First the place where the body stands, then the one at which others aim
    const uint32_t isInside = Call(ctx, base, area_contains_point, frame.Address(0), area);
    return True(isInside) ? isInside : Call(ctx, base, area_contains_point, frame.Address(12), area);
})

// Asks for an area to be drawn: a ball, a cylinder or a box, in the look of the object that marks it.
//   In:  r3 the area: +0 the shape, +8 to +20 its size, +24 its place and turn
//        r4 color: its color
//        r5 object: the object that marks it, or kNone
//   Out: r3 = a leftover
H3_REPLACE_INT(82351ED0, area_show, {
    const uint32_t area = ctx.r3.u32, color = ctx.r4.u32, object = ctx.r5.u32;
    enum Shape : uint32_t
    {
        kBall = 1,
        kCylinder = 2,
        kBox = 3
    };
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 48);
    if (object == kNone)
        return area;
    // The object has its settings for multiplayer matches at this offset; +68 is the look of its area
    const uint32_t data = Data(ctx, object), settings = data + SignedShort(data + 340);
    if (settings == 0)
        return area;
    const uint32_t look = Load32(settings + 68), shape = Load32(area);
    if (look == kNone || shape < kBall || shape > kBox)
        return look;
    const double width = Real(area + 8), length = Real(area + 12), up = Real(area + 16), down = Real(area + 20);
    const uint32_t shown = Call(ctx, base, shown_area_add, look, color, area + 24);
    // 0: there are too many areas already
    if (shown == 0)
        return 0;
    // Each shape has another number for the drawing (+0), and its sizes from +76 on
    StoreFloat(shown + 76, width);
    if (shape == kBall)
        Store32(shown, 1);
    else if (shape == kCylinder)
    {
        StoreFloat(shown + 80, std::fabs(up));
        StoreFloat(shown + 84, std::fabs(down));
        Store32(shown, 0);
    }
    else
    {
        StoreFloat(shown + 80, length);
        StoreFloat(shown + 84, std::fabs(up));
        StoreFloat(shown + 88, std::fabs(down));
        Store32(shown, 2);
    }
    return shown;
})

// Describes the area that belongs to an object: its shape and size from the settings, its place and turn from the object, and a ball
// around all of it.
//   In:  r3 the object
//        r4 settings: its settings for multiplayer matches: +0 bits (4: is never turned), +3 the shape, +20 to +32 the size, +52 a marker, +68
//        its look
//        r5 area: gets the area (80 bytes): +0 shape, +4 look, +8 size, +24 place and turn, +64 middle and +76 radius of the ball around it
//   Out: r3 = a leftover
H3_REPLACE_INT(82352080, area_from_object, {
    const uint32_t object = ctx.r3.u32, settings = ctx.r4.u32, area = ctx.r5.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 176);
    // Begin with everything 0
    Call(ctx, base, memory_fill, area, 0u, 80u);
    Store32(area, Signed8(Load8(settings + 3)));
    Store32(area + 4, Load32(settings + 68));
    StoreFloat(area + 8, Real(settings + 20));
    StoreFloat(area + 12, Real(settings + 24));
    StoreFloat(area + 16, Real(settings + 28));
    StoreFloat(area + 20, Real(settings + 32));
    const uint32_t matrix = area + 24;
    const uint32_t worldMatrix = Call(ctx, base, object_get_world_matrix, object, matrix);
    const uint32_t marker = Load32(settings + 52);
    uint32_t left = worldMatrix;
    // A marker can say where its middle is
    if (marker != kNone && marker != 0)
    {
        const uint32_t count = Call(ctx, base, object_markers_get, object, marker, frame.Address(16), 1u, 1u);
        if (int16_t(count) > 0)
        {
            const uint32_t y = Load32(frame.Address(116));
            const uint32_t z = Load32(frame.Address(120));
            Store32(area + 64, Load32(frame.Address(112)));
            Store32(area + 68, y);
            Store32(area + 72, z);
        }
        left = count;
    }
    // Its size counts, not the one of the object: so the scale is 1
    StoreFloat(area + 24, Real(kOne));
    // Some areas are never turned
    if (((uint32_t(Load16(settings)) >> 2) & 1) != 0)
    {
        Store32(area + 28, Load32(kLookX));
        Store32(area + 32, Load32(kLookY));
        Store32(area + 36, Load32(kLookZ));
        Store32(area + 40, Load32(kLeftX));
        Store32(area + 44, Load32(kLeftY));
        Store32(area + 48, Load32(kLeftZ));
        Store32(area + 52, Load32(kUpX));
        Store32(area + 56, Load32(kUpY));
        Store32(area + 60, Load32(kUpZ));
        left = kUpX;
    }
    // Now the ball around it. For a box another function finds it
    const uint32_t shapeNow = Load8(settings + 3);
    if (Signed8(shapeNow) != 1)
    {
        if (Signed8(shapeNow) != 2)
        {
            if (Signed8(shapeNow) != 3)
                return left;
            return Call(ctx, base, area_find_ball_around_box, settings, area);
        }
        // A cylinder: the middle is halfway between top and bottom
        const double up = Real(settings + 28);
        const double down = Real(settings + 32);
        const double half = Real(kHalf);
        const double radius = Real(settings + 20);
        const uint32_t leftOfTurn = Call(ctx, base, matrix4x3_transform_vector, matrix, kUpX, frame.Address(0));
        const double downLength = std::fabs(down);
        const double upLength = std::fabs(up);
        const double height = Single(downLength + upLength);
        const double halfHeight = height * half;
        const double difference = Single(halfHeight - upLength);
        const double shift = -difference;
        StoreFloat(area + 64, Single(Real(frame.Address(0)) * shift + Real(area + 64)));
        StoreFloat(area + 68, Single(shift * Real(frame.Address(4)) + Real(area + 68)));
        StoreFloat(area + 72, Single(shift * Real(frame.Address(8)) + Real(area + 72)));
        double longer = upLength;
        if (!(upLength > downLength))
            longer = downLength;
        // Larger than needed, but a quick test may be so
        StoreFloat(area + 76, Single(Single(longer + radius) + height));
        return leftOfTurn;
    }
    StoreFloat(area + 76, Real(settings + 20));
    return left;
})

// Finds the ball around an area that is a box.
//   In:  r3 the settings: +20 to +32 the size
//        r4 the area: +64 the middle, +76 the radius
//   Out: r3 = what the called function leaves
H3_REPLACE_INT(82352288, area_find_ball_around_box, {
    const uint32_t settings = ctx.r3.u32, area = ctx.r4.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 32);
    const double up = Real(settings + 28);
    const double down = Real(settings + 32);
    const double width = Real(settings + 20);
    const double length = Real(settings + 24);
    const double half = Real(kHalf);
    // The direction up, as the area is turned
    const uint32_t result = Call(ctx, base, matrix4x3_transform_vector, area + 24, kUpX, frame.Address(0));
    const double upLength = std::fabs(up);
    const double downLength = std::fabs(down);
    const double height = Single(downLength + upLength);
    const double halfHeight = Single(height * half);
    // The place of the box needn't be in its middle: move by half the difference between up and down
    const double shift = Single(upLength - halfHeight);
    StoreFloat(area + 64, Single(Real(frame.Address(0)) * shift + Real(area + 64)));
    StoreFloat(area + 68, Single(Real(frame.Address(4)) * shift + Real(area + 68)));
    StoreFloat(area + 72, Single(Real(frame.Address(8)) * shift + Real(area + 72)));
    const double y = Real(area + 68);
    const double z = Real(area + 72);
    const double x = Real(area + 64);
    // The radius: how far a corner is away. (It counts from the middle of the level, not of the box: far too large, but this
    // only makes the quick test let more through)
    const double widthLength = std::fabs(width);
    const double halfWidth = widthLength * half;
    const double cornerX = Single(halfWidth + x);
    const double cornerZ = Single(z + halfHeight);
    const double lengthLength = std::fabs(length);
    const double halfLength = lengthLength * half;
    const double cornerY = Single(halfLength + y);
    StoreFloat(area + 76, Single(Single(std::sqrt(Single(cornerX * cornerX + Single(cornerZ * cornerZ + Single(cornerY * cornerY)))))
        + std::fabs(shift)));
    return result;
})

// A character is deleted: calls the function for the end of the state in which its movement is.
//   In:  r3 unit: the character
//   Out: r3 = a leftover
H3_REPLACE_INT(82353488, motor_delete, {
    const uint32_t unit = ctx.r3.u32;
    const uint32_t data = Data(ctx, unit);
    if (Short(data + 356) <= 0)
        return unit;
    // +356 is the size and +358 the place of what the character notes about its movement; first the state
    const uint32_t state = Load32(SignedShort(data + 358) + data);
    if (state == kNone)
        return unit;
    const uint32_t stateFunctions = Load32(kMotorStates + (state << 2));
    if (stateFunctions == 0)
        return unit;
    // The third function in the list of a state is the one for the end
    const uint32_t function = Load32(stateFunctions + 8);
    if (function == 0)
        return unit;
    return CallIndirect(ctx, base, function, unit);
})

// Does nothing.
H3_REPLACE_INT(823534F4, unused_function_823534f4, {
    return ctx.r3.u32;
})

// Does nothing.
H3_REPLACE_INT(82353554, unused_function_82353554, {
    return ctx.r3.u32;
})

// Does nothing.
H3_REPLACE_INT(823535B4, unused_function_823535b4, {
    return ctx.r3.u32;
})

// A script lets a turret shoot by itself at whoever is in a trigger volume.
//   In:  r3 vehicle: the turret
//        r4 volume: the trigger volume, or kNone
//        r8 owner: who is responsible for the shots, or kNone
//        f1 to f3: three numbers of the script. (The first one is a distance; the others aren't known yet)
//   Out: r3 = a leftover
H3_REPLACE_INT(823542A0, vehicle_auto_turret, {
    const double third = ctx.f3.f64;
    const double second = ctx.f2.f64;
    const double distance = ctx.f1.f64;
    const uint32_t vehicle = ctx.r3.u32, volume = ctx.r4.u32, owner = ctx.r8.u32;
    GuestFrame frame(ctx, base, 48);
    if (vehicle == kNone)
        return vehicle;
    const uint32_t data = Data(ctx, vehicle);
    // Only some vehicles have the state of a turret
    const uint32_t turretState = Call(ctx, base, vehicle_get_turret_physics_state, data + 1112, vehicle);
    uint32_t left = turretState;
    uint32_t isDone = 0;
    if (turretState != 0)
    {
        ctx.f1.f64 = distance;
        ctx.f2.f64 = second;
        ctx.f3.f64 = third;
        const uint32_t wasSet = Call(ctx, base, turret_set_target, turretState, vehicle, volume, 0u, 0u, 0u, owner);
        left = wasSet;
        isDone = wasSet;
    }
    // It isn't a turret
    if (!True(isDone))
        return left;
    // Bit 128: it shoots by itself. For this it counts as one that somebody controls
    Store16(data + 1096, uint32_t(Load16(data + 1096)) | 128);
    Call(ctx, base, unit_update_held_flags, vehicle, 1u);
    return Call(ctx, base, object_wake, vehicle);
})

// A script lets a vehicle stand still in the air, or fly normally again. Its physical body has to be made anew for this.
//   In:  r3 the vehicle
//        r4 isHovering: 1 or 0
//   Out: r3 = a leftover
H3_REPLACE_INT(82354338, vehicle_hover, {
    const uint32_t vehicle = ctx.r3.u32, isHovering = ctx.r4.u32;
    GuestFrame frame(ctx, base, 32);
    uint32_t left = vehicle;
    if (vehicle != kNone)
    {
        const uint32_t data = Data(ctx, vehicle);
        const uint32_t bits = Load16(data + 1096);
        // Bit 4 of the vehicle: it hovers
        const uint32_t bitsNow = True(isHovering) ? uint32_t(Load16(data + 1096)) | 4 : uint32_t(Load16(data + 1096)) & 0xFFFB;
        Store16(data + 1096, bitsNow);
        // Only if this is a change
        if (((bits >> 2) & 1) != uint32_t(uint8_t(isHovering)))
        {
            const uint32_t body = Load32(data + 160);
            if (body != kNone)
            {
                const uint32_t bodies = Load32(Load32(kPhysicsBodies) + 68);
                // A body has 144 bytes; bit 8 of its bits: it is in the world of the physics
                const uint32_t offset = uint32_t(uint16_t(body)) * 144;
                const uint32_t bodyAt = offset + bodies;
                const uint32_t bodyBits = Load32(bodyAt + 4);
                const uint32_t shiftedBits = bodyBits >> 3;
                if ((shiftedBits & 1) != 0)
                    Call(ctx, base, body_remove_from_world, bodyAt);
                // Take it out, make it anew for the other way to move, and put it back
                Call(ctx, base, physics_delete_all, bodyAt);
                left = Call(ctx, base, body_choose_how_it_moves, Load32(data + 160));
                if ((shiftedBits & 1) != 0)
                    return Call(ctx, base, physics_object_set_moving, bodyAt);
            }
        }
    }
    return left;
})

// Adds to the description of a player's body how the player has chosen it to look: helmet, shoulders and chest.
//   In:  r3 choices: what the player has chosen: +4 which kind of body, then one number for each piece
//        r4 the description: +168 how many pieces, +172 their names
//   Out: r3 = what the called function leaves
H3_REPLACE_INT(82354DE0, player_model_apply_customization, {
    constexpr uint32_t kBodyKinds = 2, kPieces = 4;  // Spartan and Elite; helmet, left and right shoulder, chest
    const uint32_t choices = ctx.r3.u32, description = ctx.r4.u32;
    GuestFrame frame(ctx, base, 16);
    const uint32_t bodyKind = Load8(choices + 4);
    // What can be chosen for this kind of body {.., +8 the pieces}
    const uint32_t character = Call(ctx, base, multiplayer_universal_get_customized_character, Signed8(bodyKind));
    if (character == 0 || bodyKind >= kBodyKinds)
        return character;
    for (uint32_t i = 0; i < kPieces; ++i)
    {
        // The piece {its name, how many looks it has, +8 the looks {28 bytes: .., +16 how many parts, +20 the parts}}
        const uint32_t choice = Load8(choices + 14 + bodyKind * 4 + i), piece = Load32(character + 8) + i * 16;
        if (int32_t(choice) >= int32_t(Load32(piece + 4)))
            continue;
        const uint32_t look = Load32(piece + 8) + choice * 28;
        // Add its parts to the description {which part of the model, which form of it}
        for (uint32_t k = 0; int32_t(k) < int32_t(Load32(look + 16)); ++k)
        {
            const uint32_t part = Load32(look + 20) + k * 8;
            Store32(description + 172 + Load32(description + 168) * 8, Load32(part));
            Store32(description + 176 + Load32(description + 168) * 8, Load32(part + 4));
            Store32(description + 168, Load32(description + 168) + 1);
        }
    }
    return character;
})

// Asks for memory for the groups of devices at the start of the game: at most 1,024.
//   Out: r3 = the list
H3_REPLACE_INT(823583B0, device_initialize, {
    GuestFrame frame(ctx, base, 16);
    const uint32_t list = Call(ctx, base, data_make, kGroupsName, 1024u, 12u, 0u, kGroupsPart);
    Store32(tls::kDeviceGroups + Load32(ctx.r13.u32), list);
    Store8(kDevicesAreReady, 0);
    return list;
})

// Gives the list of the groups of devices back at the end of the game.
//   Out: r3 = a leftover
H3_REPLACE_INT(82358408, device_dispose, {
    const uint32_t argument = ctx.r3.u32;
    GuestFrame frame(ctx, base, 32);
    // There never was a list
    if (Load8(kDevicesAreReady) == 0)
        return argument;
    uint32_t left = TlsSlot(ctx, tls::kDeviceGroups);
    if (TlsSlot(ctx, tls::kDeviceGroups) != 0)
    {
        const uint32_t wasGiven = Call(ctx, base, data_dispose, TlsSlot(ctx, tls::kDeviceGroups));
        Store32(tls::kDeviceGroups + Load32(ctx.r13.u32), 0);
        left = wasGiven;
    }
    Store8(kDevicesAreReady, 0);
    return left;
})

// Creates the groups of devices that a new level has, each with its first number.
//   Out: r3 = a leftover
H3_REPLACE_INT(82358458, device_initialize_for_new_map, {
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 64);
    // The list may be used from now on, and is empty
    Store8(TlsSlot(ctx, tls::kDeviceGroups) + 41, 1);
    const uint32_t wasReset = Call(ctx, base, piece_store_reset, TlsSlot(ctx, tls::kDeviceGroups));
    const uint32_t scenario = Load32(kScenario);
    // The groups of the level: 40 bytes each {name, +32 first number, +36 bits: 1 can change only once}
    if (int32_t(Load32(scenario + 308)) <= 0)
        return wasReset;
    for (uint32_t index = 0; int32_t(index) < int32_t(Load32(scenario + 308)); ++index)
    {
        const uint32_t offset = index * 40;
        const uint32_t groups = Load32(scenario + 312);
        uint32_t bits = 0;
        const uint32_t groupFacts = groups + offset;
        if ((Load32(groupFacts + 36) & 1) != 0)
            bits = 1;
        const double firstValue = Real(groupFacts + 32);
        const uint32_t group = Call(ctx, base, datum_new, TlsSlot(ctx, tls::kDeviceGroups));
        // A group has 12 bytes: {.., +2 bits, +4 the number now, +8 the first number}
        if (group == kNone)
            continue;
        const uint32_t entry = TlsElement(ctx, tls::kDeviceGroups, group, 12);
        StoreFloat(entry + 4, firstValue);
        Store16(entry + 2, bits);
        StoreFloat(entry + 8, firstValue);
    }
    return ctx.r3.u32;
})

// Marks the list of the groups as not in use when a level is left.
H3_REPLACE_INT(82358518, device_dispose_from_old_map, {
    Store8(TlsSlot(ctx, tls::kDeviceGroups) + 41, 0);
    return ctx.r3.u32;
})

// Prepares a new device: it belongs to no group yet, and stands still.
//   In:  r3 the device
//   Out: r3 = always 1
H3_REPLACE_INT(82358530, device_new, {
    const uint32_t device = ctx.r3.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 16);
    const uint32_t data = Data(ctx, device);
    // The groups for its position (+368) and its power (+356)
    Store32(data + 368, kNone);
    Store32(data + 356, kNone);
    // The animations for its position and its power
    Call(ctx, base, animation_state_record_clear, data + 448);
    Call(ctx, base, animation_state_record_clear, data + 500);
    // Two plans that say when it has to be where: for the position (+384 to +415) and for the power (+416 to +447)
    const double zero = Real(kZero);
    for (uint32_t at = 384; at < 448; at += 4)
        StoreFloat(data + at, zero);
    return 1;
})

// A device is deleted: its groups are deleted, too, if they exist only for it.
//   In:  r3 the device
//   Out: r3 = a leftover
H3_REPLACE_INT(823585D0, device_delete_groups, {
    constexpr uint32_t kGroupSize = 12, kOwn = 4;                  // a bit of a group: it belongs to one device only
    constexpr uint32_t kPowerGroup = 356, kPositionGroup = 368;  // in a device
    constexpr uint32_t kMovement = 384, kMovementNumbers = 16;
    const uint32_t device = ctx.r3.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 32);
    const uint32_t data = Data(ctx, device);
    for (const uint32_t which : {kPowerGroup, kPositionGroup})
    {
        const uint32_t group = Load32(data + which);
        if (group != kNone && (Load16(TlsElement(ctx, tls::kDeviceGroups, group, kGroupSize) + 2) & kOwn) != 0)
            Call(ctx, base, datum_delete, TlsSlot(ctx, tls::kDeviceGroups), group);
        Store32(data + which, kNone);
    }
    // It doesn't move any more
    for (uint32_t i = 0; i < kMovementNumbers; ++i)
        StoreFloat(data + kMovement + i * 4, Real(kZero));
    return 0;
})

// A device is deleted.
//   In:  r3 the device
//   Out: r3 = what the called function leaves
H3_REPLACE_INT(823586D8, device_delete, {
    const uint32_t device = ctx.r3.u32;
    return Call(ctx, base, device_delete_groups, device);
})

// Finds a group of the level by its number.
//   In:  r3 number: the number in the level
//   Out: r3 = the group, or kNone if there is none, or if it belongs to one device only
H3_REPLACE_INT(82358840, device_group_from_index, {
    const uint32_t number = ctx.r3.u32;
    // No such group
    if (int16_t(number) < 0)
        return kNone;
    if (int16_t(number) >= int32_t(Load32(Load32(kScenario) + 308)))
        return kNone;
    // The full number of a datum: the upper half says how often its place was used
    const uint32_t group = int16_t(number) != -1
        ? (std::rotl(uint32_t(Load16(Load32(TlsSlot(ctx, tls::kDeviceGroups) + 36) * Signed16(number) + Load32(TlsSlot(ctx,
        kDeviceGroups) + 68))), 16)) | Signed16(number) : kNone;
    // Bit 4: it was made for a single device, so nobody else may have it
    if ((uint32_t(Load16(TlsElement(ctx, tls::kDeviceGroups, group, 12) + 2)) & 4) == 0)
        return group;
    return kNone;
})

// Sets the power of a device, and of all in its group. Without power it doesn't work.
//   In:  r3 the device
//        f1 power: how much, 0 to 1
//   Out: r3 = a leftover
H3_REPLACE_INT(823588C0, device_set_power, {
    const double power = ctx.f1.f64;
    const uint32_t device = ctx.r3.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 16);
    if (device == kNone)
        return device;
    const uint32_t data = Data(ctx, device);
    // Devices that hang on it have to move, too
    Call(ctx, base, object_tree_devices_wake, device);
    StoreFloat(data + 360, power);
    Call(ctx, base, object_wake, device);
    ctx.f1.f64 = power;
    // All devices of the group get the same power, and the other consoles hear about it
    Call(ctx, base, device_group_set, device, Load32(data + 356));
    return Call(ctx, base, object_changed, device, 0x10000u);
})

// Puts a device at a position at once, without moving there: 0 for one end, 1 for the other.
//   In:  r3 the device
//        f1 position: 0 to 1
//   Out: r3 = a leftover
H3_REPLACE_INT(82358AE8, device_set_position_immediate, {
    const uint32_t device = ctx.r3.u32;
    GuestFrame frame(ctx, base, 32);
    if (device == kNone)
        return device;
    const uint32_t data = Data(ctx, device);
    const uint32_t positionGroup = Load32(data + 368);
    // The number is still in f1, where the called function looks for it
    if (positionGroup != kNone)
    {
        Call(ctx, base, device_group_set_immediate, positionGroup);
    }
    // Bit 128: its bones must be set again, also if the number is the same
    Store32(data + 352, Load32(data + 352) | 128);
    return Call(ctx, base, object_wake, device);
})

// Sets the number of a group at once, and gives it to all devices in it.
//   In:  r3 the group
//   Out: r3 = a leftover
H3_REPLACE_INT(82358BA8, device_group_set_immediate, {
    constexpr uint32_t kDevices = 400;                                       // machines, controls and the like: one bit for each type
    constexpr uint32_t kPowerChanged = 1 << 16, kPositionChanged = 1 << 14;  // what the other consoles are told
    const uint32_t group = ctx.r3.u32;
    const double wanted = ctx.f1.f64;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 80);
    if (group == kNone)
        return 0;
    // The number stays between 0 and 1
    const double zero = Real(kZero), one = Real(kOne);
    const double value = !(wanted > zero) ? zero : wanted < one ? wanted : one;
    StoreFloat(TlsElement(ctx, tls::kDeviceGroups, group, 12) + 4, value);

    // Goes through all devices {the device's data, which types, .., +20 the device, ..}
    const uint32_t cursor = frame.Address(0);
    for (uint32_t at = 0; at < 20; at += 4)
        Store32(cursor + at, 0);
    Store32(cursor + 4, kDevices);
    Store32(cursor + 20, kNone);
    Store32(cursor + 24, 0x86868686);  // marks memory that is in use
    while (True(Call(ctx, base, object_iterator_next, cursor)))
    {
        const uint32_t data = Load32(cursor), device = Load32(cursor + 20);
        // A device has two such numbers, its power and its position {the group, the number, how fast it changes}. If one of them
        // comes from this group: wake the device, set the number, and tell the other consoles
        const auto Set = [&](uint32_t number, uint32_t what) {
            if (Load32(number) != group)
                return;
            Call(ctx, base, object_tree_devices_wake, device);
            StoreFloat(number + 4, value);
            StoreFloat(number + 8, zero);
            Call(ctx, base, object_wake, device);
            Call(ctx, base, object_changed, device, what);
        };
        Set(data + 356, kPowerChanged);
        Set(data + 368, kPositionChanged);
    }
    return 0;
})

// A script says that a group may change only once more, or as often as wanted.
//   In:  r3 the group
//        r4 isSo: 1 for only once more
//   Out: r3 = a leftover
H3_REPLACE_INT(82358D88, device_group_change_only_once_more_set, {
    constexpr uint32_t kDevices = 400;                            // machines, controls and the like: one bit for each type
    constexpr uint32_t kOnlyOnce = 1 << 0, kHasChanged = 1 << 1;  // bits of a group
    const uint32_t group = ctx.r3.u32;
    const bool isSo = True(ctx.r4.u32);
    GuestFrame frame(ctx, base, 48);
    if (group == kNone)
        return 0;
    const uint32_t bitsAt = TlsElement(ctx, tls::kDeviceGroups, group, 12) + 2;
    Store16(bitsAt, isSo ? Load16(bitsAt) | kOnlyOnce : Load16(bitsAt) & ~kOnlyOnce);
    Store16(bitsAt, Load16(bitsAt) & ~kHasChanged);

    // Wakes all devices that use the group for their power or for their position
    const uint32_t cursor = frame.Address(0);  // {the device's data, which types, .., +20 the device, ..}
    for (uint32_t at = 0; at < 20; at += 4)
        Store32(cursor + at, 0);
    Store32(cursor + 4, kDevices);
    Store32(cursor + 20, kNone);
    Store32(cursor + 24, 0x86868686);  // marks memory that is in use
    // Go through all objects of the kinds that are wanted
    while (True(Call(ctx, base, object_iterator_next, cursor)))
    {
        const uint32_t data = Load32(cursor), device = Load32(cursor + 20);
        for (const uint32_t itsGroup : {data + 356, data + 368})
            if (Load32(itsGroup) == group)
                Call(ctx, base, object_wake, device);
    }
    return 0;
})

// Gives a device of the level what the level says about it: its two groups (power and position) and its bits. Without a group in the
// level it gets one of its own.
//   In:  r3 the device
//        r4 placement: its place in the level: +84 and +86 the groups, +88 the bits
//   Out: r3 = a leftover
H3_REPLACE_INT(82358E98, device_place, {
    enum GroupBits : uint32_t { kOwn = 4 };              // a group that belongs to one device only
    // In the placement: the numbers of the two groups (0xFFFF: none), and bits
    constexpr uint32_t kPowerNumber = 84, kPositionNumber = 86, kPlacementBits = 88;
    constexpr uint32_t kBeginsOpen = 1 << 0, kBeginsWithoutPower = 1 << 1, kGroupBit = 1 << 2, kBit0 = 1 << 3, kBit1 = 1 << 4;
    // In the device: bits, and for each of the two groups which one it is and its number now
    constexpr uint32_t kBits = 352, kPowerGroup = 356, kPowerNow = 360, kPositionGroup = 368, kPositionNow = 372;
    const uint32_t device = ctx.r3.u32, placement = ctx.r4.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 64);
    const uint32_t data = Data(ctx, device);
    const double zero = Real(kZero), one = Real(kOne);

    // The group that the level names, or else a new one that begins with `number`
    const auto GetGroup = [&](uint32_t which, double number, uint32_t bits) {
        if (which != 0xFFFF)
            return Call(ctx, base, device_group_from_index, which);
        ctx.f1.f64 = number;
        return Call(ctx, base, device_group_new, which, bits);
    };
    const uint32_t bits = Load32(placement + kPlacementBits);
    Store32(data + kPowerGroup, GetGroup(Load16(placement + kPowerNumber), (bits & kBeginsWithoutPower) != 0 ? zero : one, kOwn));
    Store32(data + kPositionGroup,
        GetGroup(Load16(placement + kPositionNumber), (bits & kBeginsOpen) != 0 ? one : zero, kOwn | ((bits & kGroupBit) != 0 ? 1 : 0)));
    // Take the numbers of the groups
    StoreFloat(data + kPowerNow, Real(TlsElement(ctx, tls::kDeviceGroups, Load32(data + kPowerGroup), 12) + 4));
    StoreFloat(data + kPositionNow, Real(TlsElement(ctx, tls::kDeviceGroups, Load32(data + kPositionGroup), 12) + 4));
    if ((bits & kBit0) != 0)
        Store32(data + kBits, Load32(data + kBits) | 1);
    if ((bits & kBit1) != 0)
        Store32(data + kBits, Load32(data + kBits) | 2);
    // Begin its animations
    Call(ctx, base, device_start_position_animation, device, names::kPosition);
    Call(ctx, base, device_start_power_animation, device, names::kPower);
    Store32(data + kBits, Load32(data + kBits) | 128);
    return 0;
})

// Somebody uses a thing of the level: a terminal notes who wants to read it, a switch does its work.
//   In:  r3 object: the terminal or the switch
//        r4 user: who uses it
//   Out: r3 = a leftover
// (name unconfirmed)
H3_REPLACE_INT(82359030, terminal_or_control_use, {
    const uint32_t object = ctx.r3.u32, user = ctx.r4.u32;
    GuestFrame frame(ctx, base, 16);
    const uint32_t data = Data(ctx, object);
    const uint32_t type = Load8(data + 154);
    // Type 4 is a terminal, type 8 a control
    if (Signed8(type) != 4)
    {
        if (Signed8(type) != 8)
            return object;
        // Only controls that are used by touching them (0). The others work when they are destroyed (1)
        if (Load16(TagData(Load32(data)) + 402) != 0)
            return object;
        return Call(ctx, base, control_use, object);
    }
    const uint32_t wasWoken = Call(ctx, base, object_wake, object);
    const uint32_t dataNow = Data(ctx, object);
    // Somebody reads it already, or wants to
    if (!(Load16(dataNow + 554) == 0 && (uint32_t(Load16(dataNow + 552)) & 1) == 0))
        return wasWoken;
    Store16(dataNow + 552, uint32_t(Load16(dataNow + 552)) | 1);
    Store32(dataNow + 564, user);
    return wasWoken;
})

// Says whether a player can use a device now, such as a switch.
//   In:  r3 the device
//        r4 the player
//        r5 direction: the direction in which the player looks
//   Out: r3 = 1 or 0
H3_REPLACE_INT(82359118, device_can_be_used, {
    const uint32_t device = ctx.r3.u32, player = ctx.r4.u32, direction = ctx.r5.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 176);
    const uint32_t control = Call(ctx, base, object_try_and_get_and_verify_type, device, 256u);
    // Some switches only work from the front
    if (control != 0 && (Load32(control + 552) & 1) == 0)
    {
        const uint32_t count = Call(ctx, base, object_markers_get, device, 151u, frame.Address(0), 1u, 0u);
        if (int16_t(count) == 1 && (Single(Real(direction) * Real(frame.Address(60))
            + (Single(Real(direction + 4) * Real(frame.Address(64))
            + Single(Real(direction + 8) * Real(frame.Address(68))))))) > Real(kZero))
            return 0;
    }
    const uint32_t data = Data(ctx, device);
    const uint32_t positionGroup = Load32(data + 368);
    uint32_t isReady = 0;
    // A control without a group does nothing
    if (positionGroup != kNone)
    {
        const uint32_t groupBits = Load16(TlsElement(ctx, tls::kDeviceGroups, positionGroup, 12) + 2);
        isReady = 1;
        // It can change only once, and has done so
        if ((groupBits & 1) != 0 && (groupBits & 2) != 0)
            isReady = 0;
        // The level says that it can't be used from any side; or it has no full power
        if ((Load32(data + 352) & 2) != 0)
            isReady = 0;
        if (Real(TlsElement(ctx, tls::kDeviceGroups, Load32(data + 356), 12) + 4) != Real(kOne))
            return 0;
    }
    if (!True(isReady))
        return 0;
    // A terminal has rules of its own
    if (Load8(ObjectEntry(ctx, device) + 3) != 4)
        return 1;
    return Call(ctx, base, terminal_can_be_read, device, player);
})

// Creates a group of devices.
//   In:  r4 bits: its bits: 1 can change only once, 2 has changed, 4 belongs to one device only
//        f1 value: its first number
//   Out: r3 = the group, or kNone
H3_REPLACE_INT(823593D0, device_group_new, {
    const double value = ctx.f1.f64;
    const uint32_t bits = ctx.r4.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 48);
    const uint32_t group = Call(ctx, base, datum_new, TlsSlot(ctx, tls::kDeviceGroups));
    // No room for more
    if (group == kNone)
        return group;
    const uint32_t entry = TlsElement(ctx, tls::kDeviceGroups, group, 12);
    // +4 is the number now, +8 the first one
    StoreFloat(entry + 4, value);
    Store16(entry + 2, bits);
    StoreFloat(entry + 8, value);
    return group;
})

// A script chooses a second animation for a device, which is played together with the first one.
//   In:  r3 the device
//        r4 animation: the name of the animation
//   Out: r3 = 1 if it was started
H3_REPLACE_INT(82359EE8, device_set_overlay_track, {
    const uint32_t device = ctx.r3.u32, animation = ctx.r4.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 48);
    if (device == kNone)
        return 0;
    // Only a device (400: machines, controls and terminals), and only if it has animations
    const uint32_t deviceData = Call(ctx, base, object_try_and_get_and_verify_type, device, 400u);
    if (deviceData == 0 || Load16(Data(ctx, device) + 336) == 0xFFFF)
        return 0;
    // Forget the plan for the power (+416 to +447): it says when the device has to be where
    const double zero = Real(kZero);
    StoreFloat(deviceData + 416, zero);
    StoreFloat(deviceData + 420, zero);
    StoreFloat(deviceData + 424, zero);
    StoreFloat(deviceData + 428, zero);
    StoreFloat(deviceData + 432, zero);
    StoreFloat(deviceData + 436, zero);
    StoreFloat(deviceData + 440, zero);
    StoreFloat(deviceData + 444, zero);
    const uint32_t wasStarted = Call(ctx, base, device_start_power_animation, device, animation);
    // If there is none with this name, take the usual one
    if (!True(wasStarted))
        Call(ctx, base, device_start_power_animation, device, 133u);
    Call(ctx, base, object_wake, device);
    // Bit 16: the plan for the power is in use
    const uint32_t bits = Load32(deviceData + 352);
    if (True(wasStarted))
    {
        Store32(deviceData + 352, bits | 16);
        return wasStarted;
    }
    Store32(deviceData + 352, bits & 0xFFFFFFEF);
    return wasStarted;
})

// Begins the animation that belongs to the position of a device.
//   In:  r3 the device
//        r4 animation: the name of the animation
//   Out: r3 = 1 if it was started
H3_REPLACE_INT(82359FD8, device_start_position_animation, {
    const uint32_t device = ctx.r3.u32, animation = ctx.r4.u32;
    GuestFrame frame(ctx, base, 48);
    if (device == kNone)
        return 0;
    const uint32_t data = Data(ctx, device);
    const uint32_t partOffset = Load16(data + 336);
    // Its model has no animations
    if (partOffset == 0xFFFF)
        return 0;
    const uint32_t part = Signed16(partOffset) + data;
    const uint32_t channel = data + 448;
    const uint32_t wasStarted = Call(ctx, base, device_start_animation, part, channel, animation);
    uint32_t isDone = wasStarted;
    // Not by this name alone: then by the name together with the kind of thing in use (226: whatever it is now)
    if (!True(wasStarted))
        isDone = Call(ctx, base, animation_manager_start_named, part, channel, 226u, 226u, animation, 64u);
    Call(ctx, base, object_wake, device);
    return isDone;
})
