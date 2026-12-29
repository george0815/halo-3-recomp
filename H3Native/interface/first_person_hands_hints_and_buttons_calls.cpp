// The weapon and the hands that a player sees in first person, hints on the screen, letters that stand for buttons, and what the menus do
// when players come or go.
//
// They call other functions of the game or change its memory, in the same order as the original.
// H3Native/README.md explains how to read these functions; names are guesses.

#include "game/game_state_layout.h"
#include "objects/call_helpers.h"
#include "replace.h"
#include "types/variables_levels.h"
#include "types/variables_matches.h"
#include "types/variables_menus.h"
#include "types/variables_players.h"

#include <cstdint>

H3_GAME_FUNCTION(82089778, menu_messages_find);
H3_GAME_FUNCTION(8208A4C8, user_is_signed_in);
H3_GAME_FUNCTION(8209CFF8, render_model_find_marker_group);
H3_GAME_FUNCTION(8209D068, matrix4x3_from_point_and_quaternion);
H3_GAME_FUNCTION(8209D1A0, matrix4x3_multiply);
H3_GAME_FUNCTION(820DC770, animation_state_keyframes_enabled);
H3_GAME_FUNCTION(820E6368, short_to_real_scaled);
H3_GAME_FUNCTION(820FC278, user_next_with_player);
H3_GAME_FUNCTION(8210AC98, model_bend_limb_to_target);
H3_GAME_FUNCTION(8210F950, animation_search_next);
H3_GAME_FUNCTION(82119EA0, player_get_representation);
H3_GAME_FUNCTION(8211A000, definition_get_entry_for_kind);
H3_GAME_FUNCTION(82134408, output_user_get_prompt);
H3_GAME_FUNCTION(8220E3E8, buttons_set_usual);
H3_GAME_FUNCTION(822838B8, saved_file_list_close);
H3_GAME_FUNCTION(82350958, weapon_start_user_animation);
H3_GAME_FUNCTION(823B2AD0, user_clear_state);
H3_GAME_FUNCTION(8246FC30, user_send_looks);
H3_GAME_FUNCTION(82470E68, user_forget_state);
H3_GAME_FUNCTION(82473BA0, first_person_action_get_animation);
H3_GAME_FUNCTION(82474178, first_person_try_to_start_movement);
H3_GAME_FUNCTION(82476988, first_person_set_body);
H3_GAME_FUNCTION(82476F50, first_person_set_weapon);
H3_GAME_FUNCTION(8247AB80, ui_message_store);
H3_GAME_FUNCTION(8247AEC8, list_clear_lines);
H3_GAME_FUNCTION(8247E5A8, user_settings_set_defaults);
H3_GAME_FUNCTION(82482C40, menu_messages_move_to_end);
H3_GAME_FUNCTION(82484F88, menu_memory_free);
H3_GAME_FUNCTION(8258E090, memory_copy);  // memcpy
H3_GAME_FUNCTION(8258E5C0, memory_fill);  // memset

namespace
{
    using namespace h3::native;
    namespace tls = h3::native::game::tls;  // the list of each thread: where the parts of the game's state are
    using namespace h3::native::objects::call_helpers;
    using namespace h3::native::vars;
    using objects::Load16;
    using objects::Load32;
    using objects::Load8;
    using objects::ShiftBit;
    using objects::Single;
    using objects::TlsSlot;
    namespace ppc = cseries::ppc;

    using objects::LoadFloat;
    constexpr uint32_t kUserSize = 2512;
    constexpr uint32_t kPlayerSize = 9264, kHandSize = 4540;  // what each of them sees of the own body, with two hands
    constexpr uint32_t kFields = 40;                              // what a hand shows is described by 40 bytes

    // The entry of an object in the list of all objects {.., +3 (byte) its kind, .., +12 its data}
    uint32_t ObjectHead(PPCContext& ctx, uint32_t object) { return Load32(TlsSlot(ctx, tls::kObjects) + 68) + (object & 0xFFFF) * 16; }
    uint32_t User(uint32_t controller) { return kConsoleUsers + controller * kUserSize; }

    // Shows a line of text to each player at this console, in place of the older lines
    uint32_t ShowToAll(PPCContext& ctx, uint8_t* base, uint32_t text)
    {
        constexpr uint32_t kIsLevel = 1, kDisplaySize = 10368, kLines = 8112, kKind = 3;
        GuestFrame frame(ctx, base, 576);
        const uint32_t line = frame.Address(0);
        if (Load32(TlsSlot(ctx, kGame) + 16) != kIsLevel)
            return ctx.r3.u32;
        uint32_t user = 0;
        while (user < 4 && Load32(TlsSlot(ctx, tls::kPlayerMappingGlobals) + 184 + user * 4) == kNone)
            ++user;
        if (user == 4)
            return ctx.r3.u32;
        for (; user != kNone; user = Call(ctx, base, user_next_with_player, user))
        {
            if (user >= 4)
                continue;
            const auto Lines = [&] { return TlsSlot(ctx, tls::kChudUserData) + user * kDisplaySize + kLines; };
            Call(ctx, base, list_clear_lines, Lines());
            Store16(line, 0);
            Call(ctx, base, output_user_get_prompt, user, text, line);
            Call(ctx, base, ui_message_store, Lines(), line, kKind);
        }
        return kNone;
    }
}

// Starts a movement of a weapon in first person for each player at this console who holds it, and of the body that holds it.
//   In:  r3 who holds it, r4 the weapon, or -1, r5 which movement, r6 which hand
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(824739B8, first_person_start_movement, {
    ppc::FlushModeOff flushModeOff(ctx);
    enum : int32_t { kFire1 = 1, kFire2 = 2, kFirstMelee = 10, kLastMelee = 12, kPutAway1 = 20, kPutAway2 = 21, kPickUp1 = 24, kPickUp2 = 25 };
    constexpr uint32_t kMoreHeat = 0x82022838;  // 0.05
    const uint32_t holder = ctx.r3.u32, weapon = ctx.r4.u32, hand = ctx.r6.u32;
    const int32_t movement = ctx.r5.s32;
    GuestFrame frame(ctx, base, 112);
    const uint32_t name = Call(ctx, base, first_person_action_get_animation, uint32_t(int32_t(int16_t(movement))));
    for (uint32_t player = 0; player < 4; ++player)
    {
        const uint32_t view = TlsSlot(ctx, tls::kFirstPersonWeapons) + player * kPlayerSize, own = view + hand * kHandSize;
        if (Load32(view + 4) != holder)
            continue;
        switch (movement)
        {
        case kFire1: case kFire2:
            StoreFloat(own + 388, Single(LoadFloat(own + 388) + LoadFloat(kMoreHeat)));
            break;
        case kPutAway1: case kPutAway2: case kPickUp1: case kPickUp2:
            // Another weapon is in the hand now
            Call(ctx, base, first_person_set_body, player, Load32(view + 8), 0u);
            break;
        default: break;
        }
        // Goes over into it slowly, unless it shows the same already, or strikes
        bool isSmooth = Load32(own + 4572) != kNone && Load32(own + 4576) != name;
        if (movement >= kFirstMelee && movement <= kLastMelee)
            isSmooth = false;
        if (name != kNone)
            Call(ctx, base, first_person_try_to_start_movement, player, hand, name, isSmooth ? 1u : 0u);
    }
    if (weapon != kNone)
        Call(ctx, base, weapon_start_user_animation, weapon, name);
    return ctx.r3.u32;  // whatever the last function left
})

// Finds out which body and which weapons a player at this console sees in first person now, and sets up the hands anew if that changed.
//   In:  r3 which controller, r4 the body, or -1, r5 (byte) set them up in any case
//   Out: r3 = 1 if there is a body
// (name unconfirmed)
H3_REPLACE_INT(82476988, first_person_set_body, {
    enum : uint32_t { kIsReady = 1, kIsBusy = 4, kMustLookAgain = 8, kHasOtherModel = 64, kUsesIt = 128 };
    constexpr uint32_t kOneWeapon = 200, kTwoWeapons = 486, kNoKind = 5, kHandFields = 52;
    const uint32_t controller = ctx.r3.u32, body = ctx.r4.u32, view = TlsSlot(ctx, tls::kFirstPersonWeapons) + controller * kPlayerSize;
    uint32_t isForced = ctx.r5.u32;
    GuestFrame frame(ctx, base, 144);
    // {+0 body, +4 kind of player, +8 weapon, +12 how the weapons are held, +16 and +20 the weapon's model and which look of it, +24 and
    // +28 the same for the arms, +32 and +36 the skeletons of both}
    const uint32_t shown = frame.Address(0);
    if (Load32(view + 4) != body)
    {
        const uint32_t bits = Load32(view);
        isForced = 1;
        Store32(view + 4, body);
        Store32(view, bits & ~kIsReady);
    }
    const auto Finish = [&] { return Load32(view + 4) != kNone ? 1u : 0u; };
    if (!True(isForced) && Load32(view + 4) == kNone)
        return Finish();
    if (const uint32_t bits = Load32(view); (bits & kIsBusy) != 0)
    {
        Store32(view, bits | kMustLookAgain);
        return Finish();
    }

    // The body, and its arms
    for (uint32_t i = 0; i < kFields; i += 4)
        Store32(shown + i, kNone);
    Store32(shown, Load32(view + 4));
    if (const uint32_t now = Load32(shown); now != kNone)
    {
        const uint32_t data = Load32(ObjectHead(ctx, now) + 12), player = Load32(data + 380);
        const bool hasTwo = Load8(data + 602) != 0xFF && Load8(data + 603) != 0xFF;
        Store32(shown + 12, hasTwo ? kTwoWeapons : kOneWeapon);
        if (player != kNone)
        {
            const uint32_t globals = Load32(kGameGlobalsTag), kind = Call(ctx, base, player_get_representation, player);
            Store32(shown + 4, kind);
            if (int32_t(kind) >= 0 && int32_t(kind) < int32_t(Load32(globals + 356)))
                if (const uint32_t entry = Load32(globals + 360) + kind * 84, arms = Load32(entry + 12); arms != kNone)
                {
                    Store32(shown + 28, Load32(entry + 28));
                    Store32(shown + 24, arms);
                    Store32(shown + 36, Load32(TagData(arms) + 48));
                }
        }
    }
    // Keep it, without the weapons
    Copy(view + 8, shown, kFields);
    if (Load32(shown + 4) == kNoKind)
        return Finish();

    for (uint32_t hand = 0; hand < 2; ++hand)
    {
        for (const uint32_t field : { 8u, 16u, 20u, 32u })
            Store32(shown + field, kNone);
        if (const uint32_t now = Load32(shown); now != kNone)
        {
            // The weapon in this hand, if there is one
            const uint32_t data = Load32(ObjectHead(ctx, now) + 12), place = uint32_t(int32_t(int8_t(Load8(data + 602 + hand))));
            const uint32_t weapon = place != kNone ? Load32(data + (place + 152) * 4) : kNone;
            Store32(shown + 8, weapon);
            if (weapon != kNone)
            {
                const uint32_t look = Call(ctx, base, definition_get_entry_for_kind, TagData(Load32(Load32(ObjectHead(ctx, weapon) + 12))),
                                           Load32(shown + 4));
                if (look != 0 && Load32(look + 12) != kNone)
                {
                    const uint32_t model = Load32(look + 12);
                    Store32(shown + 20, Load32(look + 28));
                    Store32(shown + 16, model);
                    Store32(shown + 32, Load32(TagData(model) + 48));
                }
            }
        }
        if (const uint32_t bits = Load32(view); (bits & kHasOtherModel) != 0 && (bits & kUsesIt) != 0)
        {
            const uint32_t other = Load32(view + 9252);
            Store32(shown + 16, kNone);
            Store32(shown + 20, other);
        }
        // Is it the same as before?
        bool isSame = !True(isForced);
        for (uint32_t i = 0; isSame && i < kFields; i += 4)
            isSame = Load32(shown + i) == Load32(view + kHandFields + hand * kHandSize + i);
        if (!isSame)
            Call(ctx, base, first_person_set_weapon, controller, hand, shown, isForced);
    }
    return Finish();
})

// Moves the hands of a player in first person as the magazine or another part of the weapon wants it. The animation says from when to when
// a place on the arms has to stay at a place on the weapon.
//   In:  r3: which controller
//        r4 bones: {.., +12 how the bones are turned}
//        r5 matrices: where the bones are, 52 bytes each
//   Out: r3 = a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(82477600, first_person_join_hands, {
    ppc::FlushModeOff flushModeOff(ctx);
    constexpr uint32_t kIsShown = 2, kOtherHand = 4588, kTwoWeapons = 486, kIsBody = 1, kMatrixSize = 52;
    const uint32_t view = TlsSlot(ctx, tls::kFirstPersonWeapons) + ctx.r3.u32 * kPlayerSize, bones = ctx.r4.u32, matrices = ctx.r5.u32;
    const uint32_t hand = view + 48, movement = hand + 44;
    GuestFrame frame(ctx, base, 256);
    const uint32_t shortAt = frame.Address(0), search = frame.Address(16), weaponPlace = frame.Address(48), armPlace = frame.Address(112);
    // Only with one weapon, and only if the player looks out of a character
    if ((Load32(hand) & kIsShown) == 0 || (Load32(view + kOtherHand) & kIsShown) != 0 || Load32(hand + 12) == kNone
        || Load32(hand + 16) == kTwoWeapons)
        return ctx.r3.u32;
    if ((ShiftBit(Load8(ObjectHead(ctx, Load32(view + 4)) + 3)) & kIsBody) == 0)
        return ctx.r3.u32;
    // Does this animation have such places? And how strongly do they count now?
    if (!True(Call(ctx, base, animation_state_keyframes_enabled, movement)))
        return ctx.r3.u32;
    const uint16_t strength = Load16(view + 9140);
    Store16(shortAt, strength);
    if (int16_t(strength) <= 0)
        return ctx.r3.u32;
    Call(ctx, base, short_to_real_scaled, shortAt);
    const double much = ctx.f1.f64;

    // Goes through the pairs of places: one of the arms, and one of the weapon
    const auto Next = [&] {
        Store32(search + 12, Load32(movement + 132));
        Store32(search + 16, Load32(movement + 136));
        return True(Call(ctx, base, animation_search_next, TagData(Load32(movement + 124)), search));
    };
    Store32(search, kNone);
    Store32(search + 4, kNone);
    Store16(search + 8, 0xFFFF);
    Store16(search + 10, 0);
    while (Next())
    {
        const uint32_t armName = Load32(search), weaponName = Load32(search + 4), arms = Load32(hand + 28), weapon = Load32(hand + 20);
        // Both places must exist in the models
        if (weaponName == kNone || weaponName == 0 || arms == kNone || weapon == kNone)
            continue;
        const uint32_t armModel = TagData(arms), armGroup = Call(ctx, base, render_model_find_marker_group, arms, armName);
        const uint32_t weaponGroup = Call(ctx, base, render_model_find_marker_group, weapon, weaponName);
        if (armGroup == kNone || weaponGroup == kNone)
            continue;
        const uint32_t armList = Load32(armModel + 64) + armGroup * 16, weaponList = Load32(TagData(weapon) + 64) + weaponGroup * 16;
        if (int32_t(Load32(armList + 4)) <= 0 || int32_t(Load32(weaponList + 4)) <= 0)
            continue;
        // {+2 (byte) bone, +4 place, +16 turn}
        const uint32_t onArm = Load32(armList + 8), onWeapon = Load32(weaponList + 8);
        // Where is the place on the weapon now? Bend the arm until its hand is there
        Call(ctx, base, matrix4x3_from_point_and_quaternion, armPlace, onArm + 4, onArm + 16);
        Call(ctx, base, matrix4x3_from_point_and_quaternion, weaponPlace, onWeapon + 4, onWeapon + 16);
        Call(ctx, base, matrix4x3_multiply, matrices + Load8(onWeapon + 2) * kMatrixSize + 12, weaponPlace, weaponPlace);
        ctx.f1.f64 = much;
        Call(ctx, base, model_bend_limb_to_target, arms, Load8(onArm + 2), armPlace, weaponPlace, 0u, Load32(armModel + 48), bones + 12);
    }
    return ctx.r3.u32;  // whatever the last function left
})

// Is a movement a strike with the weapon, or reloading? The body of the player then moves with it.
//   In:  r3 the movement's name
//   Out: r3 = 1 or 0
// (name unconfirmed)
H3_REPLACE_INT(82477980, movement_is_of_weapon, {
    // 10, 119, 121, 123 and 588 to 591 are strikes (melee, melee_lunge ..), 637 to 640 melee_strike_1 .., 104, 105 and 584 are reload_..
    switch (ctx.r3.u32)
    {
    case 10: case 104: case 105: case 119: case 121: case 123: case 584: case 588:
    case 589: case 590: case 591: case 637: case 638: case 639: case 640:
        return 1;
    default: return 0;
    }
})

// Shows one of two hints to all players at this console, in place of the older ones. (The texts are numbers 701 and 702.)
//   In:  r3 (byte) which of the two texts
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(8247A948, hint_show_to_all, {
    constexpr uint32_t kText = 701;  // and the next one for 0
    return ShowToAll(ctx, base, kText + (True(ctx.r3.u32) ? 0u : 1u));
})

// The same for the two hints about checkpoints.
//   In:  r3 (byte) which of the two texts
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(8247AA30, hint_show_checkpoint, {
    constexpr uint32_t kText = 697;  // and the next one for 0
    return ShowToAll(ctx, base, kText + (True(ctx.r3.u32) ? 0u : 1u));
})

// Are two texts the same? Letters that stand for buttons count as the same if they show the same button.
//   In:  r3 first: a text (2 bytes for each letter), or 0
//        r4 second: another one, or 0
//   Out: r3 = 1 or 0
// (name unconfirmed)
H3_REPLACE_INT(8247ADA8, string16_equal_with_buttons, {
    enum : uint32_t { kButtonA = 0xE133, kButtonA2 = 0xE134, kButtonA3 = 0xE135, kButtonB = 0xE136, kButtonB2 = 0xE137, kButtonB3 = 0xE138 };
    uint32_t first = ctx.r3.u32, second = ctx.r4.u32;
    if (first == 0 || second == 0)
        return 0;
    // Three letters mean the button A, and three the button B
    const auto Simple = [](uint32_t letter) -> uint32_t {
        switch (letter)
        {
        case kButtonA2: case kButtonA3: return kButtonA;
        case kButtonB2: case kButtonB3: return kButtonB;
        default: return letter;
        }
    };
    for (;; first += 2, second += 2)
    {
        const uint32_t a = Load16(first), b = Load16(second);
        if (Simple(a) != Simple(b))
            return 0;
        // Both have ended at the same place
        if (a == 0 || b == 0)
            return 1;
    }
})

// Looks through the menus' messages for those about players who come or go: takes note of it, and closes the menus that showed them.
//   In:  nothing
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(8247BB78, menus_take_player_messages, {
    enum : uint32_t { kPlayers2 = 2, kCame = 4, kLeft = 5, kAll = 6 };  // the kind of a message, and what has happened
    constexpr uint32_t kAnyone = 255, kMustRead = 64;
    GuestFrame frame(ctx, base, 80);
    const uint32_t foundAt = frame.Address(0);
    const auto Find = [&] { return True(Call(ctx, base, menu_messages_find, kNone, kAnyone, kAnyone, foundAt)); };
    Store32(foundAt, 0);
    while (Find())
    {
        const uint32_t message = Load32(foundAt);  // a menu {+0 its functions, +8 its kind, +24 what has happened, +28 to whom: one bit each}
        if (Load32(message + 8) != kPlayers2)
            continue;
        switch (Load32(message + 24))
        {
        case kAll: Store8(kUsersAreReady, 1); break;
        case kLeft:
        {
            const uint32_t who = Load32(message + 28);
            for (uint32_t i = 0; i < 4; ++i)
                if ((who & (1u << i)) != 0)
                {
                    const uint32_t bits = User(i) + 8;
                    Store8(kAchievementsAreNew + i, 1);
                    Store32(bits, Load32(bits) | kMustRead);
                }
            break;
        }
        case kCame:
        {
            const uint32_t who = Load32(message + 28);
            for (uint32_t i = 0; i < 4; ++i)
                if ((who & (1u << i)) != 0)
                    Call(ctx, base, user_is_signed_in, User(i));
            break;
        }
        default: continue;
        }
        // It is done: the menu goes away
        Call(ctx, base, menu_messages_move_to_end, message);
        CallMethod(ctx, base, message, 0, 0u);
        Call(ctx, base, menu_memory_free, message);
        Store32(foundAt, 0);
    }
    return ctx.r3.u32;  // whatever the last function left
})

// Forgets all that is known about a player at this console, when the player has left.
//   In:  r3 user: the player: {(2 bytes) bits, +2 (2 bytes) the place in the session, .., +8 the settings, .., +2480 the account, ..}
//   Out: r3 = a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(8247C1C8, user_forget, {
    constexpr uint32_t kMedalsSize = 1888, kProfileSize = 672, kIsReady = 8;
    const uint32_t user = ctx.r3.u32, controller = uint32_t(int32_t(user - kConsoleUsers) / int32_t(kUserSize));
    GuestFrame frame(ctx, base, 32);
    Call(ctx, base, memory_fill, kUserMedals + controller * kMedalsSize, 0u, kMedalsSize);
    if (const uint32_t place = uint32_t(int32_t(Short(user + 2))); place != kNone)
        Call(ctx, base, user_clear_state, place);
    for (uint32_t i = 8; i < 20; i += 4)
        Store32(user + i, 0);
    // Usual settings again, and no stored files
    Call(ctx, base, user_settings_set_defaults, user + 8);
    Call(ctx, base, saved_file_list_close, kStoredFiles + controller * kProfileSize);
    Store16(user, uint16_t(Load16(user) & ~kIsReady));
    Call(ctx, base, user_forget_state, controller);
    // No account any more
    Store64(user + 2480, 0);
    Store32(user + 2496, 0);
    Store32(user + 2500, 0);
    Store16(user, uint16_t(Load16(user) & ~kIsReady));
    return ctx.r3.u32;  // whatever the last function left
})

// Makes the way of playing (how fast the view turns, which button does what) from what a player has chosen in the menus.
//   In:  r3 chosen: the choices: {bits: 1 and 2 two switches, 128 something has changed, .., +12 which controller, .., +20 which buttons,
//          +24 which sticks, +28 how fast the view turns, .., +36 which way to press the sticks, .., +44 and +48 two more speeds}
//   Out: r3 = a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(8247E968, user_apply_controls, {
    ppc::FlushModeOff flushModeOff(ctx);
    constexpr uint32_t kControlsSize = 52, kPressed = kButtonSettings + 217, kPressedSize = 256, kChanged = 128;
    // 0.5, 1, 1.5; 0.3, 0.8, 1.5, 2; 40 to 130 in steps of 10; 80 to 260 in steps of 20
    constexpr uint32_t kPull[] = { 0x82022DC0, 0x820221FC, 0x82026484 }, kSpeed[] = { 0x82022518, 0x82022510, 0x82026484, 0x820242D8 };
    constexpr uint32_t kUpwards[] = { 0x8202A318, 0x82033B90, 0x82035AD0, 0x820009A4, 0x82058AA8,
                                      0x82029FC8, 0x82022BA4, 0x82058AE4, 0x82035ACC, 0x82029BC4 };
    constexpr uint32_t kSideways[] = { 0x82058AA8, 0x82022BA4, 0x82035ACC, 0x82058AE0, 0x82058A28,
                                       0x82000B28, 0x82000B88, 0x82058ADC, 0x82058AD8, 0x82058AD4 };
    const uint32_t chosen = ctx.r3.u32;
    GuestFrame frame(ctx, base, 224);
    const uint32_t controls = frame.Address(0), pull = frame.Address(56), speed = frame.Address(80), upwards = frame.Address(96);
    const uint32_t sideways = frame.Address(144);
    // The choices are only numbers. These tables say what they mean
    const auto PutTable = [](uint32_t to, const auto& numbers) {
        for (const uint32_t number : numbers)
        {
            StoreFloat(to, LoadFloat(number));
            to += 4;
        }
    };
    PutTable(pull, kPull);
    PutTable(speed, kSpeed);
    PutTable(upwards, kUpwards);
    PutTable(sideways, kSideways);
    const uint32_t controller = Load32(chosen + 12);
    // Begin with the usual way of playing, and change what the player has chosen
    Call(ctx, base, buttons_set_usual, controls);
    StoreFloat(controls + 44, LoadFloat(speed + Load32(chosen + 44) * 4));
    Store16(controls + 40, uint16_t(Load32(chosen + 36)));
    Store16(controls + 36, uint16_t(Load32(chosen + 24)));
    StoreFloat(controls + 48, LoadFloat(pull + Load32(chosen + 48) * 4));
    StoreFloat(controls + 4, LoadFloat(upwards + Load32(chosen + 28) * 4));
    StoreFloat(controls, LoadFloat(sideways + Load32(chosen + 28) * 4));

    // Which button does what. Only what differs from the usual way is set
    const auto Button = [&](uint32_t action, uint8_t button) { Store8(controls + action, button); };
    switch (Load32(chosen + 20))
    {
    case 1: Button(15, 1); Button(16, 0); Button(17, 1); break;
    case 2: Button(13, 0); Button(15, 11); break;
    case 3: Button(13, 9); Button(22, 11); break;
    case 4:
        for (const auto& [action, button] : { std::pair<uint32_t, uint8_t>{ 11, 11 }, { 13, 15 }, { 18, 15 }, { 8, 14 }, { 9, 10 }, { 12, 10 } })
            Button(action, button);
        break;
    case 5:
        for (const auto& [action, button] :
             { std::pair<uint32_t, uint8_t>{ 9, 12 }, { 12, 12 }, { 11, 11 }, { 13, 15 }, { 18, 15 }, { 34, 14 }, { 25, 14 }, { 14, 2 } })
            Button(action, button);
        break;
    default: break;
    }
    const uint32_t bits = Load32(chosen);
    // The two switches
    Store8(controls + 38, uint8_t(bits & 1));
    Store8(controls + 39, uint8_t(bits >> 1 & 1));
    // No button counts as held any more
    for (uint32_t i = 0; i < 16; ++i)
        Store8(kPressed + controller * kPressedSize + i * 12, 0xFF);
    // From now on it counts. The other consoles hear of it, too
    Call(ctx, base, memory_copy, kButtonSettings + controller * kControlsSize, controls, kControlsSize);
    Call(ctx, base, user_send_looks, controller);
    Store32(chosen, Load32(chosen) & ~kChanged);
    return ctx.r3.u32;  // whatever the last function left
})
