// What characters ("units") do with the weapons in their hands and with equipment, what happens to them when they die, shields that take
// damage, and what hangs on objects.
//
// They call other functions of the game or change its memory, in the same order as the original.
// H3Native/README.md explains how to read these functions; names are guesses.

#include "game/game_state_layout.h"
#include "game/match_engine.h"
#include "objects/call_helpers.h"
#include "replace.h"
#include "types/motor_names.h"
#include "types/variables_levels.h"
#include "types/variables_matches.h"
#include "types/variables_menus.h"
#include "types/variables_objects.h"
#include "types/weapon_names.h"

#include <cstdint>

H3_GAME_FUNCTION(820A0328, unit_can_zoom);
H3_GAME_FUNCTION(820A0538, unit_does_action);
H3_GAME_FUNCTION(820A1A18, unit_next_grenade_kind);
H3_GAME_FUNCTION(820A7860, game_is_network_client);
H3_GAME_FUNCTION(820A8988, object_changed);
H3_GAME_FUNCTION(820AC748, object_try_and_get_and_verify_type);
H3_GAME_FUNCTION(820AC7C0, datum_try_and_get);
H3_GAME_FUNCTION(820C0C60, unit_weapon_is_up);
H3_GAME_FUNCTION(820C0CC8, mixing_board_get_weight);
H3_GAME_FUNCTION(820D5C20, player_next_user_get);
H3_GAME_FUNCTION(820D8188, unit_channel_is_blocked);
H3_GAME_FUNCTION(820D8248, weapon_set_input);
H3_GAME_FUNCTION(820D84B0, unit_drop_weapon);
H3_GAME_FUNCTION(820DD8D8, motor_slot_interrupt);
H3_GAME_FUNCTION(820E5580, equipment_get_remaining_charges);
H3_GAME_FUNCTION(820E5898, equipment_definition_get_type);
H3_GAME_FUNCTION(820E9A90, character_get_vitality_properties);
H3_GAME_FUNCTION(820EBA28, object_get_timer_fraction_remaining);
H3_GAME_FUNCTION(820EDFF8, object_submit_action);
H3_GAME_FUNCTION(820F5268, game_engine_is_running);
H3_GAME_FUNCTION(820F52C8, object_get_timer_block_index);
H3_GAME_FUNCTION(820F56D8, object_get_full_shield);
H3_GAME_FUNCTION(820F5770, game_globals_get_damage_scale);
H3_GAME_FUNCTION(820FCAA0, object_recycling_candidate_set);
H3_GAME_FUNCTION(820FCF30, object_markers_get);
H3_GAME_FUNCTION(82110A98, objects_detach);
H3_GAME_FUNCTION(82119EA0, player_get_representation);
H3_GAME_FUNCTION(8212F300, output_user_find_state_entry);
H3_GAME_FUNCTION(82130378, weapon_ammo_total);
H3_GAME_FUNCTION(82130598, unit_get_first_other_weapon);
H3_GAME_FUNCTION(821634D0, see_through_list_add);
H3_GAME_FUNCTION(821D74D8, player_traits_get_shield_multiplier);
H3_GAME_FUNCTION(821D9C98, player_end_life);
H3_GAME_FUNCTION(821DC878, player_limit_weapon_offers);
H3_GAME_FUNCTION(821FC968, object_play_sound_at_marker);
H3_GAME_FUNCTION(821FD070, sound_play_without_place);
H3_GAME_FUNCTION(82208008, player_has_infinite_ammo);
H3_GAME_FUNCTION(82233E08, effect_start_at_object);
H3_GAME_FUNCTION(82265CF8, vitality_traits_damage_factor);
H3_GAME_FUNCTION(82265E08, player_traits_get_shield_regeneration);
H3_GAME_FUNCTION(82277EE8, engine_has_teams);
H3_GAME_FUNCTION(82278020, game_engine_teams_are_enemies);
H3_GAME_FUNCTION(82328220, unit_drop_second_weapon);
H3_GAME_FUNCTION(823291B0, unit_may_hold_weapon);
H3_GAME_FUNCTION(8232A7F8, unit_drop_grenades);
H3_GAME_FUNCTION(8232DB50, unit_fade_restart);
H3_GAME_FUNCTION(8232E278, unit_check_dual_weapons);
H3_GAME_FUNCTION(8232E350, unit_drop_unheld_weapons);
H3_GAME_FUNCTION(823367C0, object_break_shield);
H3_GAME_FUNCTION(82347080, biped_begin_limp_death);
H3_GAME_FUNCTION(8234AD70, weapon_has_magnification);
H3_GAME_FUNCTION(8234B8C0, weapon_definition_can_run_out);
H3_GAME_FUNCTION(823531B0, object_let_go);
H3_GAME_FUNCTION(823549A8, unit_begin_plain_task);
H3_GAME_FUNCTION(823558D0, vehicle_find_engaged_slot);
H3_GAME_FUNCTION(82355EC8, motor_find_slot_of_action);
H3_GAME_FUNCTION(82362988, unit_raise_weapon);
H3_GAME_FUNCTION(82362A08, unit_lower_weapon);
H3_GAME_FUNCTION(823AA5D0, unit_release_from_player);
H3_GAME_FUNCTION(823ABE70, object_tell_consoles_two_bytes);
H3_GAME_FUNCTION(82477C88, unit_is_playing_custom_first_person_animation);
H3_GAME_FUNCTION(82477CE8, unit_stop_first_person_custom_animation);
H3_GAME_FUNCTION(82477D50, player_display_begin_to_leave);
H3_GAME_FUNCTION(82477E90, view_weapon_pause_animations);
H3_GAME_FUNCTION(82502798, actor_prepare_death);

namespace
{
    using namespace h3::native;
    namespace actions = h3::native::actions;  // the names of what a character can be asked to do
    namespace weapon_kinds = h3::native::weapon_kinds;
    namespace tls = h3::native::game::tls;  // the list of each thread: where the parts of the game's state are
    using namespace h3::native::objects::call_helpers;
    using h3::native::game::EngineOfMatch;
    using namespace h3::native::vars;
    using objects::Load16;
    using objects::Load32;
    using objects::Load8;
    using objects::ShiftBit;
    using objects::Single;
    using objects::TlsSlot;
    namespace ppc = cseries::ppc;

    constexpr uint32_t kPlayerSize = 880;
    constexpr uint32_t kViewSize = 9264;
    constexpr int32_t kViewCount = 4;  // up to four players on one console
    constexpr uint32_t kNetworkMode = 2;
    constexpr uint32_t kMessageSize = 52;
    constexpr uint32_t kIsBiped = 1;

    bool Bit(uint32_t bits, uint32_t which) { return (bits >> which & 1) != 0; }
    uint32_t Definition(uint32_t object) { return TagData(Load32(object)); }

    // Which weapon is in the right (0) or left (1) hand: the character notes the number of a place, and has a list of weapons
    uint32_t WeaponInHand(uint32_t unit, uint32_t hand)
    {
        const int32_t place = Byte(unit + 602 + hand);
        return place == -1 ? kNone : Load32(unit + uint32_t(place + 152) * 4);
    }

    // Which of the players on this console sees through this character's eyes, or -1. The views show their hands
    int32_t ViewOf(const PPCContext& ctx, uint32_t handle)
    {
        const uint32_t views = TlsSlot(ctx, tls::kFirstPersonWeapons);
        for (int32_t i = 0; i < kViewCount; ++i)
            if (Load32(views + uint32_t(i) * kViewSize + 4) == handle)
                return i;
        return -1;
    }

    // An empty message for a character
    void ClearMessage(uint32_t message)
    {
        for (uint32_t i = 0; i < kMessageSize; i += 4)
            Store32(message + i, 0);
    }

    // The kinds of things that can hang on an object, such as effects and sounds: {.., +4 bits, .., +44 .., +48 .., +52 .., +56 ..}
    uint32_t KindOfHanging(uint32_t link)
    {
        return kAttachmentKinds + uint32_t(Short(link + 2)) * 64;
    }
    // Is it one that goes on by itself?
    bool GoesOn(PPCContext& ctx, uint8_t* base, uint32_t link)
    {
        const uint32_t kind = KindOfHanging(link);
        if ((Load32(kind + 4) & 2) != 0)
            return true;
        const uint32_t function = Load32(kind + 48);
        return function != 0 && True(CallIndirect(ctx, base, function, Load32(link + 4)));
    }
}

// Keeps a character's hands up to date, once for each step of the game: puts weapons down and takes them up again, notes which one was held
// when, how far it looks through the scope, and tells each weapon which buttons are pressed.
//   In:  r3 the character {+372 and +392 bits, +380 its player, +524 and +528 how far the triggers are pulled, +576 how many ticks a dead one
//        still holds its weapons, +602 the places of the weapons in its hands, +606 which it wants, +650 .., +656 how far the scope is zoomed}
//   Out: r3 = 1 if something is still going on
// (name unconfirmed)
H3_REPLACE_INT(82322500, unit_update_weapons_in_hands, {
    ppc::FlushModeOff flushModeOff(ctx);
    constexpr uint32_t kReloadsFirst = 1 << 29, kReloadsSecond = 1 << 30, kWantsNoWeapon = 1 << 14;  // bits of the character
    constexpr uint32_t kHidesWeapon = 512, kFirstWeapon = 2;                                       // a bit of the view; a part of the body
    constexpr uint32_t kNotPlaying = 8192;
    const uint32_t handle = ctx.r3.u32, unit = Data(ctx, handle), definition = Definition(unit);
    GuestFrame frame(ctx, base, 240);
    const auto Begin = [&](uint32_t action) { return Call(ctx, base, unit_begin_plain_task, handle, action); };
    const auto DropWeapons = [&] {
        Begin(actions::kSecondaryWeaponDrop);
        Begin(actions::kPrimaryWeaponDrop);
    };
    bool isBusy = false;

    if (!Bit(Load32(definition + 248), 11))
    {
        // It has died, and its hands open a while after that
        if (const int32_t left = Byte(unit + 576); left > 0)
        {
            Store8(unit + 576, uint32_t(left - 1));
            if (left == 1)
                DropWeapons();
            isBusy = true;
        }
        for (const uint32_t timer : { 580, 581 })
            // Two more waits
            if (const uint32_t left = Load8(unit + timer); left != 0)
            {
                Store8(unit + timer, left - 1);
                isBusy = true;
            }
        if (Bit(Load32(unit + 372), 1))
        {
            // It had put its weapon away
            const auto ChangeView = [&](auto change) {
                if (const int32_t view = ViewOf(ctx, handle); view >= 0)
                    change(uint32_t(view), TlsSlot(ctx, tls::kFirstPersonWeapons) + uint32_t(view) * kViewSize);
                isBusy = true;
            };
            // Not in a vehicle, and it wants no weapon: lower it, as soon as the animation of the arms allows
            if (Load32(unit + 16) == kNone && (Load32(unit + 392) & kWantsNoWeapon) != 0)
            {
                const uint32_t playing = frame.Address(0), animations = unit + uint32_t(Short(unit + 336));
                Call(ctx, base, mixing_board_get_weight, playing, animations, 3u, 1u);
                if (Load16(playing) != kNotPlaying)
                {
                    ctx.f1.f64 = Real(kHalf);
                    Call(ctx, base, unit_lower_weapon, handle);
                    ChangeView([&](uint32_t which, uint32_t view) {
                        Call(ctx, base, player_display_begin_to_leave, which, 0u);
                        Store32(view, Load32(view) | kHidesWeapon);
                    });
                }
            }
            // It wants one again
            else if (!True(Call(ctx, base, unit_weapon_is_up, handle)))
            {
                ctx.f1.f64 = Real(kHalf);
                Call(ctx, base, unit_raise_weapon, handle);
                ChangeView([&](uint32_t which, uint32_t view) {
                    Store32(view, Load32(view) & ~kHidesWeapon);
                    Call(ctx, base, view_weapon_pause_animations, which, 0u);
                });
            }
        }
    }

    // Tells the character's body and its screen what has changed
    const auto TellChanges = [&] {
        // (This bit of an object isn't known. Whoever has it lets go of its weapons)
        if ((Load8(unit + 21) & 8) != 0)
            DropWeapons();
        else
            for (uint32_t hand = 0; hand < 2; ++hand)
            {
                // Which weapon each hand holds, and which it should hold: begin to change them
                const int32_t place = Byte(unit + 602 + hand), wanted = Byte(unit + 606 + hand);
                if (place != -1)
                    Store32(unit + uint32_t(place + 156) * 4, Load32(TlsSlot(ctx, kGameTime) + 12));  // last held now
                if (wanted == place)
                    continue;
                const uint32_t message = frame.Address(32);
                ClearMessage(message);
                if (Load32(TlsSlot(ctx, kGame) + 16) == kNetworkMode && True(Call(ctx, base, game_is_network_client)))
                {
                    // Somebody else's change is only shown. Whose it is can be seen from the six bytes of a console's address
                    bool isOther = true;
                    const uint32_t player = Load32(unit + 380), network = TlsSlot(ctx, tls::kPlayersGlobals);
                    if (player != kNone && Load8(network + 108) != 0)
                    {
                        const uint32_t address = TlsElement(ctx, kPlayers, player, kPlayerSize) + 20;
                        isOther = false;
                        for (uint32_t i = 0; i < 6 && !isOther; ++i)
                            isOther = Load8(address + i) != Load8(network + 109 + i);
                    }
                    if (isOther)
                    {
                        Store8(message + 4, 1);
                        Store8(message + 5, 1);
                    }
                }
                Store32(message, hand == 0 ? actions::kPrimaryWeaponSwitch : actions::kSecondaryWeaponSwitch);
                Call(ctx, base, object_submit_action, handle, message);
            }

        // Reload. The other consoles hear of it when a player does that
        if ((Load32(unit + 392) & (kReloadsFirst | kReloadsSecond)) != 0)
        {
            const uint32_t first = (Load32(unit + 392) & kReloadsFirst) != 0 ? Begin(actions::kPrimaryWeaponPrimaryReload) : 0;
            const uint32_t second = (Load32(unit + 392) & kReloadsSecond) != 0 ? Begin(actions::kSecondaryWeaponPrimaryReload) : 0;
            if (Load32(unit + 380) != kNone && (True(first) || True(second)))
                Call(ctx, base, object_tell_consoles_two_bytes, handle, first, second);
        }

        // Another kind of grenade was chosen: the display of its player plays the sound for that
        if (const int32_t shown = Byte(unit + 650), wanted = Byte(unit + 651); wanted != shown)
        {
            const uint32_t next = Call(ctx, base, unit_next_grenade_kind, handle, uint32_t(wanted), 0u);
            if (const int32_t which = int16_t(next); which != -1 && which != shown)
            {
                const uint32_t player = Load32(Data(ctx, handle) + 380);
                uint32_t user = kNone;
                for (;;)
                {
                    // Goes through all controllers of that player
                    if (player != kNone)
                        user = Call(ctx, base, player_next_user_get, player, user);
                    if (user == kNone)
                        break;
                    const uint32_t effects = Load32(kDisplaySettings);
                    if (int32_t(user) < 0 || int32_t(user) >= kViewCount || uint32_t(which) > 3 || effects == 0)
                        continue;
                    const uint32_t state = Call(ctx, base, output_user_find_state_entry, user) * 520 + Load32(effects + 4);
                    const uint32_t effect = Load32(state + uint32_t(which) * 16 + 168);
                    if (effect == kNone)
                        continue;
                    ctx.f1.f64 = Real(kOne);
                    Call(ctx, base, sound_play_without_place, effect);
                }
                Store8(unit + 650, next);
            }
        }

        // The scope: a sound for each step
        int32_t zoom = -1;
        if (Load8(unit + 657) != 0xFF && True(Call(ctx, base, unit_can_zoom, handle)))
            zoom = Byte(unit + 657);
        if (Byte(unit + 656) == zoom)
            return;
        Store8(unit + 656, uint32_t(zoom));
        if (zoom == -1)
            StoreFloat(unit + 700, Real(kZero));
        uint32_t sound;
        int32_t steps;
        if (const uint32_t weapon = WeaponInHand(Data(ctx, handle), 0); weapon != kNone && True(Call(ctx, base, weapon_has_magnification, weapon)))
        {
            const uint32_t weaponDefinition = Definition(Data(ctx, weapon));
            sound = Load32(weaponDefinition + (zoom == -1 ? 1004 : 988));
            steps = Short(weaponDefinition + 830);
        }
        else
        {
            // Without a scope: what its kind of body can do
            const uint32_t player = Load32(unit + 380), body = player == kNone ? 0 : Call(ctx, base, player_get_representation, player);
            const uint32_t globals = Load32(kGameGlobalsTag);
            if (int32_t(body) < 0 || int32_t(body) >= int32_t(Load32(globals + 356)))
                return;
            const uint32_t bodyData = Load32(globals + 360) + body * 84;
            sound = Load32(bodyData + (zoom == -1 ? 80 : 64));
            steps = int32_t(Load32(Load32(globals + 348) + 132));
        }
        if (sound == kNone)
            return;
        double part = Real(kOne);
        if (zoom != -1 && steps > 1)
            part = Single(Single(double(zoom)) / Single(double(steps - 1)));
        const uint32_t event = frame.Address(16);
        Store32(event, kNone);
        Store32(event + 4, sound);
        StoreFloat(event + 8, part);
        Store32(event + 12, 0);
        Call(ctx, base, object_play_sound_at_marker, event, handle);
    };
    if (!Bit(Load32(definition + 248), 10) && !Bit(Load32(unit + 276), 2))
        TellChanges();

    if (Bit(Load32(definition + 248), 11))
        return isBusy ? 1 : 0;
    for (uint32_t hand = 0; hand < 2; ++hand)
    {
        // What the weapon has to know: a bit for each button and state
        if (Load8(unit + 602 + hand) == 0xFF)
            continue;
        const uint32_t weapon = WeaponInHand(Data(ctx, handle), hand), channel = kFirstWeapon + hand;
        bool mayNotFire = True(Call(ctx, base, unit_channel_is_blocked, handle, channel));
        if (int32_t(Load32(unit + 568)) > 0)
            mayNotFire = false;
        // A player has to wait for some ticks, for example after a blow (+61 and +62 of the player)
        bool mustWait = false;
        if (const uint32_t player = Load32(unit + 380); player != kNone)
        {
            const uint32_t data = TlsElement(ctx, kPlayers, player, kPlayerSize);
            mustWait = Byte(data + 61) > 0 || Byte(data + 62) > 0;
        }
        // Loading a shotgun can be stopped by firing; that of other weapons can't
        if (mayNotFire)
            if (const uint32_t busy = Call(ctx, base, vehicle_find_engaged_slot, handle, channel); busy != 0
                && Load32(busy + 4) == actions::kPrimaryWeaponPrimaryReload)
                mayNotFire = Load16(Definition(Data(ctx, weapon)) + 1030) != weapon_kinds::kShotgun;
        const uint32_t pressed = Load32(unit + 392), first = hand == 0 ? 18 : 23;  // five bits for each hand
        uint32_t input = 0;
        const auto Set = [&](bool on, uint32_t bit) { input |= on ? bit : 0; };
        Set(Bit(pressed, first), 2);
        Set(Bit(pressed, first + 1), 4);
        Set(Bit(pressed, first + 2), 8);
        Set(Bit(pressed, first + 3), 16);
        Set(Bit(pressed, first + 4), 1);
        Set(Bit(pressed, 31), 256);
        Set(mayNotFire, 32);
        Set(mustWait, 64);
        Set(Load8(unit + 656) != 0xFF, 128);
        ctx.f1.f64 = Real(unit + 524 + hand * 4);
        Call(ctx, base, weapon_set_input, weapon, input);
    }
    // Two weapons at once are only allowed for some kinds. What is in no hand and on no hook falls down
    Call(ctx, base, unit_check_dual_weapons, handle);
    Call(ctx, base, unit_drop_unheld_weapons, handle);
    return isBusy ? 1 : 0;
})

// Makes a character begin the movement that belongs to something that its weapon does: it recoils, loads the next shot, or is charged.
//   In:  r3 the character; r4 the weapon; r5 what the weapon does: 1 to 8, or 0 for nothing
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(823259F0, unit_play_weapon_action, {
    constexpr uint32_t kActionCount = 8;
    // What the character does for each of them. The left hand has the same ones, 6 further
    constexpr uint32_t kMovements[kActionCount] = { actions::kPrimaryWeaponPrimaryRecoil, actions::kPrimaryWeaponSecondaryRecoil,
        actions::kPrimaryWeaponPrimaryChamber, actions::kPrimaryWeaponSecondaryChamber, 0, 0, actions::kPrimaryWeaponPrimaryCharged,
        actions::kPrimaryWeaponSecondaryCharged };
    constexpr uint32_t kLeftHand = actions::kSecondaryWeaponPrimaryRecoil - actions::kPrimaryWeaponPrimaryRecoil;
    const uint32_t handle = ctx.r3.u32, weapon = ctx.r4.u32, action = ctx.r5.u32;
    if (action == 0)
        return handle;
    const uint32_t unit = Data(ctx, handle);
    const bool isFirst = WeaponInHand(unit, 0) == weapon, isSecond = WeaponInHand(unit, 1) == weapon;
    // It isn't in a hand, or there is no movement for this
    if ((!isFirst && !isSecond) || action > kActionCount || kMovements[action - 1] == 0)
        return handle;
    GuestFrame frame(ctx, base, 48);
    const uint32_t movement = kMovements[action - 1] + (isFirst ? 0 : kLeftHand);
    Call(ctx, base, unit_begin_plain_task, handle, movement);
    // Somebody else moves with it (+668), for example the second one at a large gun
    const uint32_t other = Load32(Data(ctx, handle) + 668);
    return other != kNone ? Call(ctx, base, unit_begin_plain_task, other, movement) : other;
})

// What happens to a character at the moment of its death: its player and its AI let go of it, and it drops all that it carries.
//   In:  r3 the character; r4 to r6 how it died, for biped_begin_boarding; r7 tellsAlways: tell the others about its hands in any case
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(82326DF8, unit_begin_death, {
    constexpr uint32_t kFadeTime = 0x8202A1A4;  // 4 seconds
    constexpr int32_t kKeepPlayerSeconds = 35, kKeepSeconds = 10;
    const uint32_t handle = ctx.r3.u32, killer = ctx.r4.u32, how = ctx.r5.u32, where = ctx.r6.u32, tellsAlways = ctx.r7.u32;
    const uint32_t unit = Data(ctx, handle);
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 224);
    if ((ShiftBit(uint32_t(Byte(unit + 154))) & kIsBiped) != 0)
        Call(ctx, base, biped_begin_limp_death, handle, killer, how, where);
    const double zero = Real(kZero);
    ctx.f1.f64 = zero;
    Call(ctx, base, unit_raise_weapon, handle);

    // The view of its player
    if (const int32_t which = ViewOf(ctx, handle); which >= 0)
    {
        if (True(Call(ctx, base, unit_is_playing_custom_first_person_animation, handle)))
            Call(ctx, base, unit_stop_first_person_custom_animation, handle);
        const uint32_t view = TlsSlot(ctx, tls::kFirstPersonWeapons) + uint32_t(which) * kViewSize;
        Store32(view, Load32(view) & ~0x3B0u);
        Call(ctx, base, view_weapon_pause_animations, uint32_t(which), kNone);
    }
    if (Load32(unit + 380) != kNone)
    {
        Store32(unit + 372, Load32(unit + 372) & ~(1u << 27));
        StoreFloat(unit + 692, zero);
    }
    // How long its body stays at least
    const int32_t seconds = Load32(unit + 380) != kNone ? kKeepPlayerSeconds : kKeepSeconds;
    Call(ctx, base, object_recycling_candidate_set, handle, 1u, uint32_t(Short(TlsSlot(ctx, kGameTime) + 4) * seconds));
    if (const uint32_t player = Load32(unit + 380); player != kNone)
        Call(ctx, base, player_end_life, player);
    if (Load32(unit + 368) != kNone)
        Call(ctx, base, unit_release_from_player, handle);
    if (const uint32_t actor = Load32(unit + 364); actor != kNone)
    {
        Store16(unit + 680, Load32(Actor(ctx, actor) + 48));
        Call(ctx, base, actor_prepare_death, actor);
        Store32(unit + 364, kNone);
    }
    Store32(unit + 908, Load32(TlsSlot(ctx, kGameTime) + 12));  // when it died
    Store32(unit + 372, Load32(unit + 372) & ~2u);
    ctx.f1.f64 = Real(kFadeTime);
    Call(ctx, base, unit_fade_restart, handle);
    Store32(unit + 392, 0);  // it presses no buttons any more
    const uint32_t seat = Data(ctx, handle) + uint32_t(Short(Data(ctx, handle) + 1022));
    if (const int32_t state = Byte(seat + 14); state > 0 && state < 15)
        Call(ctx, base, object_let_go, handle);

    // Its weapons stop firing
    for (uint32_t hand = 0; hand < 2; ++hand)
        if (Load8(unit + 602 + hand) != 0xFF)
        {
            ctx.f1.f64 = zero;
            Call(ctx, base, weapon_set_input, WeaponInHand(Data(ctx, handle), hand), 0u);
        }
    const uint32_t bitsAt = Data(ctx, handle) + 372;
    Store32(bitsAt, Load32(bitsAt) & ~(1u << 20));
    if (Load32(unit + 16) != kNone)
        Call(ctx, base, objects_detach, handle);  // it leaves its vehicle
    // It drops what isn't in its hands; then the second weapon and the grenades
    const uint32_t data = Data(ctx, handle);
    for (int32_t place = 0; place < 4; ++place)
        if (place != Byte(data + 602) && place != Byte(data + 603))
            Call(ctx, base, unit_drop_weapon, handle, uint32_t(place), 0u, 0u);
    Call(ctx, base, unit_drop_second_weapon, handle);
    Call(ctx, base, unit_drop_grenades, handle);

    // And what is in its hands, unless they stay closed for a while longer (+576: for how many ticks)
    if (Load8(unit + 576) == 0 || True(tellsAlways))
    {
        const uint32_t first = frame.Address(0), second = frame.Address(64);
        ClearMessage(first);
        Store32(first, actions::kSecondaryWeaponDrop);
        Call(ctx, base, object_submit_action, handle, first);
        ClearMessage(second);
        Store32(second, actions::kPrimaryWeaponDrop);
        Call(ctx, base, object_submit_action, handle, second);
    }
    // What it was just doing ends
    for (const uint32_t action : { actions::kMeleeAi, actions::kMeleePlayer, actions::kGrenade, actions::kEquipment })
        if (const uint32_t busy = Call(ctx, base, motor_find_slot_of_action, handle, action); busy != 0)
            Call(ctx, base, motor_slot_interrupt, handle, busy, 1u);
    return ctx.r3.u32;
})

// Can a character take up a piece of equipment, such as a bubble shield?
//   In:  r3 the character; r4 the equipment
//   Out: r3 = 1 if so
// (name unconfirmed)
H3_REPLACE_INT(82328378, unit_can_take_equipment, {
    ppc::FlushModeOff flushModeOff(ctx);
    constexpr uint32_t kPowerup = 1, kMostKinds = 8;
    const uint32_t handle = ctx.r3.u32, equipment = ctx.r4.u32;
    const uint32_t data = Data(ctx, equipment), tag = Load32(data), unit = Data(ctx, handle);
    GuestFrame frame(ctx, base, 64);
    const auto Charges = [&](uint32_t which) { return int32_t(Call(ctx, base, equipment_get_remaining_charges, which)); };
    const uint32_t kind = Call(ctx, base, equipment_definition_get_type, tag, 0u), carried = Load32(unit + 640);
    if (kind != kPowerup && (kind > kMostKinds || Charges(equipment) == 0))
        return 0;
    if (Load8(data + 353) != 0 || True(Call(ctx, base, unit_does_action, handle, actions::kEquipment)))
        return 0;
    // A powerup works at once, and only in multiplayer while the game runs
    if (kind == kPowerup)
        return Load32(TlsSlot(ctx, kGame) + 16) == kNetworkMode && True(Call(ctx, base, game_engine_is_running)) ? 1 : 0;

    // It gives away what it has only for something else, or for the same with more charges, and not while that is working
    if (carried != kNone)
    {
        if (tag == Load32(Data(ctx, carried)))
        {
            const int32_t old = Charges(carried);
            if (Charges(equipment) <= old)
                return 0;
        }
        Call(ctx, base, object_get_timer_fraction_remaining, carried);
        if (ctx.f1.f64 != Real(kZero))
            return 0;
    }
    const uint32_t player = Load32(unit + 380);
    if (player == kNone)
        return 1;
    return Load8(TlsElement(ctx, kPlayers, player, kPlayerSize) + 735) != 2 ? 1 : 0;  // the rules of this game may forbid it
})

// Which hands can a character use to take up a weapon, and how?
//   In:  r3 the character; r4 the weapon; r5 1: don't ask the rules of this multiplayer game; r6 where the answer goes: four bytes {may
//        take it in the right hand, the left hand, may exchange the one in the right hand, the left hand}
//   Out: r3 = 1 if there is any way
// (name unconfirmed)
H3_REPLACE_INT(82329390, unit_get_ways_to_take_weapon, {
    ppc::FlushModeOff flushModeOff(ctx);
    constexpr uint32_t kForBothHands = 3u << 22, kOnlyLeft = 1 << 23, kNeedsOther = 1 << 3;  // bits of a weapon
    const uint32_t handle = ctx.r3.u32, weapon = ctx.r4.u32, how = ctx.r5.u32, ways = ctx.r6.u32;
    Store32(ctx.r1.u32 + 36, how);  // the original keeps these in its caller's memory
    Store32(ctx.r1.u32 + 28, weapon);
    Store32(ctx.r1.u32 + 20, handle);
    GuestFrame frame(ctx, base, 192);
    if (!True(Call(ctx, base, unit_may_hold_weapon, handle, kNone, weapon)))
        return 0;
    const uint32_t data = Data(ctx, weapon), unit = Data(ctx, handle), tag = Load32(data), definition = TagData(tag);
    const uint32_t player = Load32(unit + 380), magazineCount = Load32(definition + 1092);
    bool hasNoLimit = false;
    if (player != kNone && Load32(TlsSlot(ctx, kGame) + 16) == kNetworkMode)
        hasNoLimit = True(Call(ctx, base, player_has_infinite_ammo, player));

    // Is it empty?
    bool hasEmpty = false;
    bool hasFull = false;
    for (int32_t i = 0; i < int32_t(magazineCount); ++i)
    {
        const uint32_t which = uint32_t(i), rounds = data + 570 + which * 24;
        if (Short(Load32(definition + 1096) + which * 128 + 8) <= 0)
            continue;  // this one doesn't need any rounds
        if (!hasNoLimit && Load16(rounds + 4) == 0 && Load16(rounds) == 0)
            hasEmpty = true;
        else
            hasFull = true;
    }
    const bool isEmpty = hasEmpty && !hasFull;
    const uint32_t bits = Load32(definition + 428), related = Load32(definition + 1212);
    const bool isForBothHands = (bits & kForBothHands) != 0;

    // Does it have one like that already, and how many rounds for it?
    const auto CountRounds = [&](uint32_t which, uint32_t magazine) { return Call(ctx, base, weapon_ammo_total, which, magazine, 1u); };
    bool hasSame = false;
    bool hasRounds = false;
    uint32_t allRounds = 0;
    for (uint32_t place = 0; place < 4; ++place)
    {
        const uint32_t own = Load32(unit + 608 + place * 4);
        if (own == kNone)
            continue;
        if (const uint32_t ownTag = Load32(Data(ctx, own)); ownTag != tag && ownTag != related)
            continue;
        hasSame = true;
        for (int32_t i = 0; i < int32_t(magazineCount); ++i)
            if (const uint32_t rounds = CountRounds(own, uint32_t(i)); int32_t(rounds) > 0)
            {
                hasRounds = true;
                allRounds += rounds;
            }
    }

    // At first everything is allowed. An empty hand has nothing to exchange
    const uint32_t mayTake = ways, mayExchange = ways + 2;
    const auto Forbid = [&](uint32_t hand) {
        Store8(mayTake + hand, 0);
        Store8(mayExchange + hand, 0);
    };
    uint32_t held[2];
    bool isOtherFull[2] = { false, false };  // whether the other hand has a weapon, for one that can be held in either hand
    for (uint32_t hand = 0; hand < 2; ++hand)
    {
        held[hand] = WeaponInHand(unit, hand);
        Store8(mayTake + hand, 1);
        Store8(mayExchange + hand, held[hand] == kNone ? 0 : 1);
    }
    if (isForBothHands)
    {
        if (held[0] == kNone || (Load32(Definition(Data(ctx, held[0])) + 428) & kForBothHands) == 0)
            Forbid(1);
        if ((bits & kOnlyLeft) != 0)
            Forbid(0);
        isOtherFull[0] = held[1] != kNone;
        isOtherFull[1] = held[0] != kNone;
    }
    else
        Forbid(1);

    // One like that is enough, unless it is in better shape
    if (hasSame)
        for (uint32_t hand = 0; hand < 2; ++hand)
        {
            if (!isOtherFull[hand])
                Store8(mayTake + hand, 0);
            if (Load8(mayExchange + hand) == 0)
                continue;
            const uint32_t own = Data(ctx, held[hand]), ownTag = Load32(own);
            const bool isSame = ownTag == tag || ownTag == related;
            if (isSame && Real(data + 400) < Real(own + 400))
                continue;
            if (isSame || !isOtherFull[hand])
                Forbid(hand);
        }
    // An empty one is only good for shooting with both hands, with the rounds of another
    if (isEmpty)
        for (uint32_t hand = 0; hand < 2; ++hand)
        {
            if (!hasRounds)
                isOtherFull[hand] = false;
            else if (isOtherFull[hand] && held[hand] != kNone && Load32(Data(ctx, held[hand])) == tag)
            {
                uint32_t rounds = 0;
                for (int32_t i = 0; i < int32_t(magazineCount); ++i)
                    rounds += CountRounds(held[hand], uint32_t(i));
                if (rounds == allRounds)
                    isOtherFull[hand] = false;
            }
            if (!isOtherFull[hand])
                Forbid(hand);
        }
    // Characters of the AI don't take what they can't use up
    if (Load32(unit + 364) != kNone)
        if ((True(Call(ctx, base, weapon_definition_can_run_out, Load32(data))) && Real(data + 400) == Real(kOne)) || isEmpty)
        {
            Forbid(0);
            Forbid(1);
        }
    // Some can't be the only weapon
    if ((bits & kNeedsOther) != 0 && !isForBothHands && Call(ctx, base, unit_get_first_other_weapon, handle) == kNone)
    {
        Store8(mayExchange, 0);
        Store8(mayExchange + 1, 0);
    }
    if (player != kNone)
        Call(ctx, base, player_limit_weapon_offers, player, weapon, ways);

    bool isAllowed = false;
    for (uint32_t i = 0; i < 4; ++i)
        isAllowed = isAllowed || Load8(ways + i) != 0;
    if (!isAllowed)
        return 0;
    if (player == kNone || how == 1)
        return 1;
    // The kind of multiplayer game has the last word
    const uint32_t rules = EngineOfMatch(ctx);
    if (rules == 0)
        return 1;
    return CallMethod(ctx, base, rules, 128, player, weapon);
})

// The box around an object: its middle (+48) and how far it reaches in each direction (+60).
//   In:  r3 object; r4 where to put the box: the lowest corner and the highest, each with a 0 behind it
//   Out: r3 as it came
// (name unconfirmed)
H3_REPLACE_INT(823331B0, object_get_box_for_drawing, {
    ppc::FlushModeOff flushModeOff(ctx);
    const uint32_t handle = ctx.r3.u32, box = ctx.r4.u32, object = Data(ctx, handle);
    // Both corners begin at a multiple of 16
    const uint32_t lowest = box & ~15u, highest = (box + 16) & ~15u;
    const double radius = Real(object + 60), zero = Real(kZero);
    const double middle[3] = { Real(object + 48), Real(object + 52), Real(object + 56) };
    for (uint32_t axis = 0; axis < 3; ++axis)
    {
        StoreFloat(lowest + axis * 4, Single(middle[axis] - radius));
        StoreFloat(highest + axis * 4, Single(middle[axis] + radius));
    }
    StoreFloat(lowest + 12, zero);
    StoreFloat(highest + 12, zero);
    return handle;
})

// Begins the effect of something that hangs on an object, if it goes on by itself and has one.
//   In:  r3 the number of its entry in the list of what hangs on objects
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(82335BC0, hanging_thing_begin_effect, {
    ppc::FlushModeOff flushModeOff(ctx);
    const uint32_t link = TlsElement(ctx, tls::kWidgets, ctx.r3.u32, 12), kind = KindOfHanging(link);
    GuestFrame frame(ctx, base, 48);
    if (!GoesOn(ctx, base, link))
        return ctx.r3.u32;
    const uint32_t effect = Load32(kind + 52), getPlace = Load32(kind + 56);
    if (effect == 0 || getPlace == 0)
        return ctx.r3.u32;
    const uint32_t place = frame.Address(8);
    // Where the effect is. It is drawn with everything that one can see through
    CallIndirect(ctx, base, getPlace, Load32(link + 4), place, frame.Address(4), frame.Address(0));
    ctx.f1.f64 = Real(kZero);
    ctx.f2.f64 = Real(kZero);
    return Call(ctx, base, see_through_list_add, place, 0u, 0u, 2u, Load32(kind + 52), 0u, Load32(link + 4));
})

// Tells everything that hangs on an object, and doesn't go on by itself, that something has changed.
//   In:  r3 object {+232 the first entry of its list}; r4 what to tell
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(82335CD0, object_tell_hanging_things, {
    const uint32_t what = ctx.r4.u32;
    // From one entry of the list to the next
    uint32_t which = Load32(Data(ctx, ctx.r3.u32) + 232);
    GuestFrame frame(ctx, base, 64);
    while (which != kNone)
    {
        const uint32_t link = TlsElement(ctx, tls::kWidgets, which, 12), kind = KindOfHanging(link);
        if (!GoesOn(ctx, base, link))
            if (const uint32_t function = Load32(kind + 44); function != 0)
                CallIndirect(ctx, base, function, Load32(link + 4), what);
        which = Load32(link + 8);
    }
    return ctx.r3.u32;
})

// How many places with some name ("markers") are missing on an object and on what is built onto it, because their part has come off?
//   In:  r3 object; r4 the name
//   Out: r3 = how many
// (name unconfirmed)
H3_REPLACE_INT(82337520, object_count_missing_markers, {
    const uint32_t handle = ctx.r3.u32, name = ctx.r4.u32;
    GuestFrame frame(ctx, base, 208);
    int16_t count = 0;
    for (uint32_t current = handle; current != kNone;)
    {
        const uint32_t object = Call(ctx, base, object_try_and_get_and_verify_type, current, kNone);
        // Only things that are built onto it count (bit 26), not those that are only carried
        if (object != 0 && (current == handle || Bit(Load32(object + 4), 26)))
            if (const uint32_t modelTag = Load32(Definition(object) + 64); modelTag != kNone)
            {
                const uint32_t model = TagData(modelTag), groups = Load32(model + 148);
                for (int32_t i = 0; i < int32_t(groups); ++i)
                {
                    if (Load32(Load32(model + 152) + uint32_t(i) * 32) != name)
                        continue;
                    // The model has the name, but the object has no such place now: the part is gone
                    if (int16_t(Call(ctx, base, object_markers_get, current, name, frame.Address(0), 1u, 0u)) == 0)
                        ++count;
                }
            }
        // First what hangs on it, then the others that hang on the same
        current = current == handle ? Load32(object + 12) : Load32(object + 8);
    }
    return uint32_t(int32_t(count));
})

// Lets an object's shield take damage. What the shield can't hold goes on to its body.
//   In:  r3 object {+252 its shield: 1 is full, +272 time until it charges again, +276 bits}; r4 the kind of damage {its number, +2 .., +4
//        bits, +64 how much}; r5 who did it {+8 player, +105 1: also hurts the body}; r6 what is worked out for this hit {+4 the shield's
//        settings, +28 how much damage is left, +32 how much of the shield is gone, +56 1: no effects}
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(823396B8, object_damage_shield, {
    constexpr uint32_t kTiny = 0x8202490C, kNoDamage = 0x820336F0;  // 0.0001 and 1000
    constexpr uint32_t kTenth = 0x82022DBC, kQuarter = 0x82033BC0;
    constexpr uint32_t kChanged = 128, kNoTimer = 32767, kHasShieldTimer = 4099, kIgnoresTraits = 1 << 20, kHeavyDamage = 3;
    const uint32_t handle = ctx.r3.u32, damage = ctx.r4.u32, cause = ctx.r5.u32, hit = ctx.r6.u32, object = Data(ctx, handle);
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 224);
    const uint32_t shield = object + 252, objectBits = object + 276;
    const double zero = Real(kZero), one = Real(kOne), tiny = Real(kTiny);
    const auto Result = [&] { return ctx.f1.f64; };
    const auto PlayerData = [&](uint32_t player) { return Call(ctx, base, datum_try_and_get, TlsSlot(ctx, kPlayers), player); };

    double left = Real(hit + 28);
    double toShield = left > zero ? left : zero;
    const double before = Real(shield) > zero ? Real(shield) : zero;
    StoreFloat(shield, before);
    // No shield left: all of it goes to the body
    if (before == zero)
        toShield = zero;
    const auto End = [&] {
        const uint32_t result = Call(ctx, base, object_changed, handle, kChanged);
        StoreFloat(hit + 28, left);
        return result;
    };
    if (Bit(Load32(objectBits), 5))
    {
        left = zero;  // nothing can hurt it
        return End();
    }
    // (what this bit means isn't known; the damage stays as it is)
    if (Bit(Load32(objectBits), 8))
        return End();

    // How strong the shield is, and what it is made of
    Call(ctx, base, object_get_full_shield, handle, Short(damage + 2) == 1 ? 1u : 0u);
    const double strength = Result();
    // Different kinds of damage hurt a material more or less
    const uint32_t materialAt = frame.Address(16);
    Call(ctx, base, object_get_timer_block_index, materialAt, handle, uint32_t(Load16(Load32(hit + 4) + 220)));
    uint32_t material = 0;
    const uint32_t globals = Load32(kGameGlobalsTag);
    if (const int32_t which = Short(materialAt); which >= 0 && which < int32_t(Load32(globals + 380)))
        material = Load32(globals + 384) + uint32_t(which) * 368;

    // A player may have been given a stronger or a weaker one
    double factor = one;
    const bool isNetworkGame = Load32(TlsSlot(ctx, kGame) + 16) == kNetworkMode;
    if (isNetworkGame && Load8(object + 154) == 0 && Load32(object + 380) != kNone)
    {
        double resistance = zero;
        if (const uint32_t player = PlayerData(Load32(object + 380)); player != 0)
        {
            Call(ctx, base, vitality_traits_damage_factor, player + 720);
            resistance = Result();
        }
        if ((Load32(damage + 4) & kIgnoresTraits) == 0 && resistance > tiny)
            factor = resistance < Real(kNoDamage) ? Single(one / resistance) : zero;
    }
    const double whole = before > strength ? before : strength, perPoint = whole > zero ? Single(one / whole) : zero;
    // What the shield takes doesn't reach the body, unless this kind of damage hurts both
    if (Load8(cause + 105) == 0)
        left = Single(left - toShield);
    if (toShield > zero && material != 0)
    {
        Call(ctx, base, game_globals_get_damage_scale, Load32(damage + 64), Load32(damage + 68), Load32(material + 12),
            Load32(material + 16));
        factor = Single(Result() * factor);
    }
    const double taken = Single(factor * toShield), gone = Single(perPoint * taken), last = Real(shield);
    StoreFloat(hit + 32, gone);
    StoreFloat(shield, Single(last - gone));

    // In multiplayer, the one who did it may get a part of that for their own shield ("vampirism")
    const auto GiveToAttacker = [&] {
        if (Load32(TlsSlot(ctx, kGame) + 16) != kNetworkMode || Load32(cause + 8) == kNone)
            return;
        const uint32_t attacker = PlayerData(Load32(cause + 8));
        if (attacker == 0 || Load32(attacker + 40) == kNone || Load32(attacker + 40) == handle)
            return;
        const uint32_t attackerShield = Data(ctx, Load32(attacker + 40)) + 252;
        uint32_t victim = 0;
        if (Load8(ObjectEntry(ctx, handle) + 3) == 0 && Load32(object + 380) != kNone)
            victim = PlayerData(Load32(object + 380));
        double part = zero;
        switch (Load8(attacker + 722))
        {
            case 2: part = Real(kTenth); break;
            case 3: part = Real(kQuarter); break;
            case 4: part = Real(kHalf); break;
            case 5: part = one; break;
            default: break;
        }
        Call(ctx, base, player_traits_get_shield_multiplier, attacker + 720);
        const double most = Result();
        if (victim == 0)
            return;
        // Not from friends
        if (True(Call(ctx, base, engine_has_teams)) &&
            !True(Call(ctx, base, game_engine_teams_are_enemies, Load32(attacker + 312), Load32(victim + 312))))
            return;
        const double now = Real(attackerShield);
        if (!(now < most) || !(part > tiny))
            return;
        const double loss = Real(shield) < zero ? last : gone, sum = Single(now + Single(loss * part));
        StoreFloat(attackerShield, sum > most ? most : sum);
        Call(ctx, base, object_changed, Load32(attacker + 40), kChanged);
    };
    GiveToAttacker();

    if (const double now = Real(shield); !(now > zero))
    {
        if (now < zero)
        {
            // It was too much for the shield: the rest is for the body
            const double rest = Single(-now * strength);
            if (rest > zero && factor > tiny)
                left = Single(Single(one / factor) * rest + left);
            StoreFloat(shield, zero);
        }
        if (!Bit(Load32(objectBits), 3))
            Call(ctx, base, object_break_shield, handle, cause + 8, hit);
    }
    // An effect when the shield gets weak
    if (!Bit(Load32(objectBits), 1))
        if (const uint32_t settings = Load32(hit + 4); Real(settings + 144) > Real(shield) && Load8(hit + 56) == 0)
        {
            const uint32_t effect = Load32(settings + 160);
            Store32(materialAt, effect);
            Store32(frame.Address(4), 1);
            ctx.f1.f64 = zero;
            ctx.f2.f64 = zero;
            Call(ctx, base, effect_start_at_object, effect, cause + 8, 0u, handle);
            Store32(objectBits, Load32(objectBits) | 2);
        }

    // Enough damage makes the shield wait before it charges again
    const uint32_t settings = Load32(hit + 4);
    const bool isEnough = Real(settings + 132) < taken || (Real(shield) == zero && left > tiny) ||
        (Load16(damage) == kHeavyDamage && Load8(cause + 105) != 0);
    if (!isEnough)
        return End();
    double seconds = Real(settings + 136);
    if ((ShiftBit(uint32_t(Byte(object + 154))) & kHasShieldTimer) != 0)
    {
        if (const uint32_t actor = Load32(object + 364); actor != kNone)
            if (const uint32_t character = Call(ctx, base, character_get_vitality_properties,
                Load32(Actor(ctx, actor) + 92)); character != 0) seconds = Real(character + 72);
        if (const uint32_t player = Load32(object + 380); player != kNone)
            if (const uint32_t data = PlayerData(player); data != 0)
            {
                Call(ctx, base, player_traits_get_shield_regeneration, data + 720);
                if (Result() > zero)
                    seconds = Single(seconds / Result());
            }
    }
    if (Load16(object + 272) != kNoTimer)
    {
        // In ticks, rounded
        const double ticks = Single(double(Short(TlsSlot(ctx, kGameTime) + 4)));
        Store16(object + 272, ToWhole(Single(ticks * seconds + Real(kHalf))));
    }
    return End();
})
