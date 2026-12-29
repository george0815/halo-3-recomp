// The settings of each user, as they stand in the user's profile: the controller, the voices, the camera of films, how far they have come in the
// campaign, and how their character looks.
//
// They call other functions of the game or change its memory, in the same order as the original.
// H3Native/README.md explains how to read these functions; names are guesses.

#include "game/game_state_layout.h"
#include "objects/call_helpers.h"
#include "replace.h"
#include "types/menu_names.h"
#include "types/variables_matches.h"
#include "types/variables_menus.h"
#include "types/variables_network.h"
#include "types/variables_program.h"

#include <bit>
#include <cmath>
#include <cstdint>

namespace menu = h3::native::menu;  // the game's own names of menus, their parts and texts

H3_GAME_FUNCTION(8208A4C8, user_is_signed_in);
H3_GAME_FUNCTION(82095DB8, time_get_seconds);
H3_GAME_FUNCTION(8219F3B0, shared_state_begin_reading);
H3_GAME_FUNCTION(8219F408, stored_settings_release);
H3_GAME_FUNCTION(821B7030, user_is_present);
H3_GAME_FUNCTION(821E5500, campaign_get_index_of_level);
H3_GAME_FUNCTION(82354D48, multiplayer_universal_get_customized_character);
H3_GAME_FUNCTION(8239DC80, text_request_initialize);
H3_GAME_FUNCTION(823A53C0, user_has_achievement);
H3_GAME_FUNCTION(8247C8A0, user_settings_set_look_inversion);
H3_GAME_FUNCTION(8247C9B0, user_settings_set_look_centering);
H3_GAME_FUNCTION(8247CDE0, user_settings_set_last_level);
H3_GAME_FUNCTION(8247CE60, user_settings_is_level_finished);
H3_GAME_FUNCTION(8247D360, user_settings_set_rank);
H3_GAME_FUNCTION(8247D698, user_settings_set_emblem);
H3_GAME_FUNCTION(8247D988, service_tag_make_random);
H3_GAME_FUNCTION(8247DFE8, user_settings_count_points);
H3_GAME_FUNCTION(8247E070, user_settings_has_earned_armor);
H3_GAME_FUNCTION(8247E4F8, user_settings_note_change);
H3_GAME_FUNCTION(8247E5A8, user_settings_set_defaults);
H3_GAME_FUNCTION(82483698, menu_play_sound);
H3_GAME_FUNCTION(8258E5C0, memory_fill);  // memset
H3_GAME_FUNCTION(82590920, game_srand);
H3_GAME_FUNCTION(82590950, game_rand);

namespace
{
    using namespace h3::native::objects::call_helpers;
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
    using objects::TlsSlot;

    // Where the addresses of some of the game's tables are in the thread's list

    // Places in the game's memory
    constexpr uint32_t kAchievementArmor = 0x82027298;  // which piece of armor each achievement gives
    constexpr uint32_t kNoticeStore = 0x82897618;
}

// Forgets all notices when the program starts.
// (name unconfirmed)
H3_REPLACE_INT(8247C790, notice_store_clear, {
    Call(ctx, base, memory_fill, kNoticeStore, 0u, 144u);
    return kNoticeStore;
})

// Sets up the settings of a user.
//   In:  r3 settings: filled in here
// (name unconfirmed)
H3_REPLACE_INT(8247C7A8, user_settings_construct, {
    const uint32_t settings = ctx.r3.u32;
    GuestFrame frame(ctx, base, 32);
    Store32(settings, 0);
    Store32(settings + 4, 0);
    Store32(settings + 8, 0);
    Store32(settings + 12, kNone);
    Store32(settings + 20, 0);
    Store32(settings + 24, 0);
    Store32(settings + 28, 0);
    // Everything empty
    Call(ctx, base, memory_fill, settings + 56, 0u, 120u);
    // Empty 24 bytes
    SetToZero(settings + 176, 24);
    Call(ctx, base, memory_fill, settings + 200, 0u, 52u);
    // Empty 24 bytes
    SetToZero(settings + 252, 24);
    Store32(settings + 280, 100);
    Store32(settings + 284, 1);
    // Empty 32 bytes
    SetToZero(settings + 288, 32);
    Call(ctx, base, text_request_initialize, settings + 320);
    // Then the usual values
    Call(ctx, base, user_settings_set_defaults, settings);
    return settings;
})

// Sets whether up and down are swapped when looking around. If it was changed by the player, the profile is written later.
//   In:  r3 settings: the settings of a user, 320 bytes
//        r4 newValue
//        r5 isNoted: 1 if a change must be written to the profile
H3_REPLACE_INT(8247C8A0, user_settings_set_look_inversion, {
    const uint32_t settings = ctx.r3.u32, newValue = ctx.r4.u32, isNoted = ctx.r5.u32;
    GuestFrame frame(ctx, base, 32);
    // Only what the player themselves changes has to be stored, and only if the value is really another one
    const uint32_t isChanged = !True(isNoted) || uint32_t(uint8_t(newValue)) == (Load32(settings) & 1) ? 0u : 1u;
    // Notes that something has changed, if that is so
    const uint32_t last = Call(ctx, base, user_settings_note_change, settings, isChanged);
    // Put the new value in. It is bit 0 of the first word, where each yes or no has one bit
    const uint32_t flags = Load32(settings);
    if (True(newValue))
    {
        Store32(settings, flags | 1);
        return last;
    }
    Store32(settings, flags & ~1u);
    return last;
})

// Sets whether the button for crouching keeps the character down until it is pressed again. If it was changed by the player, the profile
// is written later.
//   In:  r3 settings: the settings of a user, 320 bytes
//        r4 newValue
//        r5 isNoted: 1 if a change must be written to the profile
H3_REPLACE_INT(8247C928, user_settings_set_crouch_lock, {
    const uint32_t settings = ctx.r3.u32, newValue = ctx.r4.u32, isNoted = ctx.r5.u32;
    GuestFrame frame(ctx, base, 32);
    // Only what the player themselves changes has to be stored, and only if the value is really another one
    const uint32_t isChanged = !True(isNoted) || uint32_t(uint8_t(newValue)) == ((Load32(settings) >> 3) & 1) ? 0u : 1u;
    // Notes that something has changed, if that is so
    const uint32_t last = Call(ctx, base, user_settings_note_change, settings, isChanged);
    // Put the new value in. It is bit 3 of the first word, where each yes or no has one bit
    const uint32_t flags = Load32(settings);
    if (True(newValue))
    {
        Store32(settings, flags | 8);
        return last;
    }
    Store32(settings, flags & 0xFFFFFFF7);
    return last;
})

// Sets whether the view goes back to the middle by itself. If it was changed by the player, the profile is written later.
//   In:  r3 settings: the settings of a user, 320 bytes
//        r4 newValue
//        r5 isNoted: 1 if a change must be written to the profile
H3_REPLACE_INT(8247C9B0, user_settings_set_look_centering, {
    const uint32_t settings = ctx.r3.u32, newValue = ctx.r4.u32, isNoted = ctx.r5.u32;
    GuestFrame frame(ctx, base, 32);
    // Only what the player themselves changes has to be stored, and only if the value is really another one
    const uint32_t isChanged = !True(isNoted) || uint32_t(uint8_t(newValue)) == ((Load32(settings) >> 2) & 1) ? 0u : 1u;
    // Notes that something has changed, if that is so
    const uint32_t last = Call(ctx, base, user_settings_note_change, settings, isChanged);
    // Put the new value in. It is bit 2 of the first word, where each yes or no has one bit
    const uint32_t flags = Load32(settings);
    if (True(newValue))
    {
        Store32(settings, flags | 4);
        return last;
    }
    Store32(settings, flags & 0xFFFFFFFB);
    return last;
})

// Sets what the buttons do, one of six ways (standard, south paw, boxer, green thumb, professional, walkie-talkie).
// If it was changed by the player, the profile is written later.
//   In:  r3 settings: the settings of a user, 320 bytes
//        r4 newValue
//        r5 isNoted: 1 if a change must be written to the profile
H3_REPLACE_INT(8247CA38, user_settings_set_button_layout, {
    const uint32_t settings = ctx.r3.u32, newValue = ctx.r4.u32, isNoted = ctx.r5.u32;
    GuestFrame frame(ctx, base, 32);
    // There are six ways; any other number changes nothing
    if (int32_t(newValue) >= 6)
        return settings;
    // Only what the player themselves changes has to be stored, and only if the value is really another one
    const uint32_t isChanged = !True(isNoted) || newValue == Load32(settings + 20) ? 0u : 1u;
    // Notes that something has changed, if that is so
    const uint32_t last = Call(ctx, base, user_settings_note_change, settings, isChanged);
    // Put the new value in
    Store32(settings + 20, newValue);
    return last;
})

// Sets what the two sticks do, one of four ways (standard, south paw, legacy, legacy south paw).
// If it was changed by the player, the profile is written later.
//   In:  r3 settings: the settings of a user, 320 bytes
//        r4 newValue
//        r5 isNoted: 1 if a change must be written to the profile
H3_REPLACE_INT(8247CAA0, user_settings_set_stick_layout, {
    const uint32_t settings = ctx.r3.u32, newValue = ctx.r4.u32, isNoted = ctx.r5.u32;
    GuestFrame frame(ctx, base, 32);
    // There are four choices; any other number changes nothing
    if (int32_t(newValue) >= 4)
        return settings;
    // Only what the player themselves changes has to be stored, and only if the value is really another one
    const uint32_t isChanged = !True(isNoted) || newValue == Load32(settings + 24) ? 0u : 1u;
    // Notes that something has changed, if that is so
    const uint32_t last = Call(ctx, base, user_settings_note_change, settings, isChanged);
    // Put the new value in
    Store32(settings + 24, newValue);
    return last;
})

// Sets how fast the view turns, one of ten steps. If it was changed by the player, the profile is written later.
//   In:  r3 settings: the settings of a user, 320 bytes
//        r4 newValue
//        r5 isNoted: 1 if a change must be written to the profile
H3_REPLACE_INT(8247CB08, user_settings_set_look_sensitivity, {
    const uint32_t settings = ctx.r3.u32, newValue = ctx.r4.u32, isNoted = ctx.r5.u32;
    GuestFrame frame(ctx, base, 32);
    // There are ten steps; any other number changes nothing
    if (int32_t(newValue) >= 10)
        return settings;
    // Only what the player themselves changes has to be stored, and only if the value is really another one
    const uint32_t isChanged = !True(isNoted) || newValue == Load32(settings + 28) ? 0u : 1u;
    // Notes that something has changed, if that is so
    const uint32_t last = Call(ctx, base, user_settings_note_change, settings, isChanged);
    // Put the new value in
    Store32(settings + 28, newValue);
    return last;
})

// Sets whether left and right are swapped for the camera in a film. If it was changed by the player, the profile is written later.
//   In:  r3 settings: the settings of a user, 320 bytes
//        r4 newValue
//        r5 isNoted: 1 if a change must be written to the profile
H3_REPLACE_INT(8247CB70, user_settings_set_camera_horizontal_inversion, {
    const uint32_t settings = ctx.r3.u32, newValue = ctx.r4.u32, isNoted = ctx.r5.u32;
    GuestFrame frame(ctx, base, 32);
    // There are two choices; any other number changes nothing
    if (int32_t(newValue) >= 2)
        return settings;
    // Only what the player themselves changes has to be stored, and only if the value is really another one
    const uint32_t isChanged = !True(isNoted) || newValue == Load32(settings + 32) ? 0u : 1u;
    // Notes that something has changed, if that is so
    const uint32_t last = Call(ctx, base, user_settings_note_change, settings, isChanged);
    // Put the new value in
    Store32(settings + 32, newValue);
    return last;
})

// Sets which way the camera in a film moves. If it was changed by the player, the profile is written later.
//   In:  r3 settings: the settings of a user, 320 bytes
//        r4 newValue
//        r5 isNoted: 1 if a change must be written to the profile
H3_REPLACE_INT(8247CBD8, user_settings_set_camera_panning, {
    const uint32_t settings = ctx.r3.u32, newValue = ctx.r4.u32, isNoted = ctx.r5.u32;
    GuestFrame frame(ctx, base, 32);
    // There are two choices; any other number changes nothing
    if (int32_t(newValue) >= 2)
        return settings;
    // Only what the player themselves changes has to be stored, and only if the value is really another one
    const uint32_t isChanged = !True(isNoted) || newValue == Load32(settings + 36) ? 0u : 1u;
    // Notes that something has changed, if that is so
    const uint32_t last = Call(ctx, base, user_settings_note_change, settings, isChanged);
    // Put the new value in
    Store32(settings + 36, newValue);
    return last;
})

// Sets how fast the camera in a film turns. If it was changed by the player, the profile is written later.
//   In:  r3 settings: the settings of a user, 320 bytes
//        r4 newValue
//        r5 isNoted: 1 if a change must be written to the profile
H3_REPLACE_INT(8247CC40, user_settings_set_camera_look_sensitivity, {
    const uint32_t settings = ctx.r3.u32, newValue = ctx.r4.u32, isNoted = ctx.r5.u32;
    GuestFrame frame(ctx, base, 32);
    // There are four choices; any other number changes nothing
    if (int32_t(newValue) >= 4)
        return settings;
    // Only what the player themselves changes has to be stored, and only if the value is really another one
    const uint32_t isChanged = !True(isNoted) || newValue == Load32(settings + 40) ? 0u : 1u;
    // Notes that something has changed, if that is so
    const uint32_t last = Call(ctx, base, user_settings_note_change, settings, isChanged);
    // Put the new value in
    Store32(settings + 40, newValue);
    return last;
})

// Sets how fast the camera in a film flies. If it was changed by the player, the profile is written later.
//   In:  r3 settings: the settings of a user, 320 bytes
//        r4 newValue
//        r5 isNoted: 1 if a change must be written to the profile
H3_REPLACE_INT(8247CCA8, user_settings_set_camera_speed, {
    const uint32_t settings = ctx.r3.u32, newValue = ctx.r4.u32, isNoted = ctx.r5.u32;
    GuestFrame frame(ctx, base, 32);
    // There are four choices; any other number changes nothing
    if (int32_t(newValue) >= 4)
        return settings;
    // Only what the player themselves changes has to be stored, and only if the value is really another one
    const uint32_t isChanged = !True(isNoted) || newValue == Load32(settings + 44) ? 0u : 1u;
    // Notes that something has changed, if that is so
    const uint32_t last = Call(ctx, base, user_settings_note_change, settings, isChanged);
    // Put the new value in
    Store32(settings + 44, newValue);
    return last;
})

// Sets how the camera in a film gains speed. If it was changed by the player, the profile is written later.
//   In:  r3 settings: the settings of a user, 320 bytes
//        r4 newValue
//        r5 isNoted: 1 if a change must be written to the profile
H3_REPLACE_INT(8247CD10, user_settings_set_camera_thrust, {
    const uint32_t settings = ctx.r3.u32, newValue = ctx.r4.u32, isNoted = ctx.r5.u32;
    GuestFrame frame(ctx, base, 32);
    // There are three choices; any other number changes nothing
    if (int32_t(newValue) >= 3)
        return settings;
    // Only what the player themselves changes has to be stored, and only if the value is really another one
    const uint32_t isChanged = !True(isNoted) || newValue == Load32(settings + 48) ? 0u : 1u;
    // Notes that something has changed, if that is so
    const uint32_t last = Call(ctx, base, user_settings_note_change, settings, isChanged);
    // Put the new value in
    Store32(settings + 48, newValue);
    return last;
})

// Sets which of the four difficulties was chosen last. If it was changed by the player, the profile is written later.
//   In:  r3 settings: the settings of a user, 320 bytes
//        r4 newValue
//        r5 isNoted: 1 if a change must be written to the profile
H3_REPLACE_INT(8247CD78, user_settings_set_difficulty, {
    const uint32_t settings = ctx.r3.u32, newValue = ctx.r4.u32, isNoted = ctx.r5.u32;
    GuestFrame frame(ctx, base, 32);
    // There are four choices; any other number changes nothing
    if (int32_t(newValue) >= 4)
        return settings;
    // Only what the player themselves changes has to be stored, and only if the value is really another one
    const uint32_t isChanged = !True(isNoted) || newValue == Load32(settings + 56) ? 0u : 1u;
    // Notes that something has changed, if that is so
    const uint32_t last = Call(ctx, base, user_settings_note_change, settings, isChanged);
    // Put the new value in
    Store32(settings + 56, newValue);
    return last;
})

// Sets which level of the campaign was played last; -1 for none. If it was changed by the player, the profile is written later.
//   In:  r3 settings: the settings of a user, 320 bytes
//        r4 newValue
//        r5 isNoted: 1 if a change must be written to the profile
H3_REPLACE_INT(8247CDE0, user_settings_set_last_level, {
    const uint32_t settings = ctx.r3.u32, newValue = ctx.r4.u32, isNoted = ctx.r5.u32;
    GuestFrame frame(ctx, base, 32);
    // Only levels 0 to 31, or -1 for "none yet"
    if ((int16_t(newValue) < 0 || int16_t(newValue) >= 32) && int16_t(newValue) != -1)
        return settings;
    // Only what the player themselves changes has to be stored, and only if the value is really another one
    const uint32_t isChanged = !True(isNoted) || Signed16(newValue) == SignedShort(settings + 62) ? 0u : 1u;
    // Notes that something has changed, if that is so
    const uint32_t last = Call(ctx, base, user_settings_note_change, settings, isChanged);
    // Put the new value in
    Store16(settings + 62, newValue);
    return last;
})

// Tells whether a user has finished a level of the campaign with a certain difficulty.
//   In:  r3 settings: the settings of a user
//        r4 isTogether: 0 alone, 1 with others
//        r5 level: 0 to 31
//        r6 difficulty: 0 to 3
//   Out: r3 = 1 if so
H3_REPLACE_INT(8247CE60, user_settings_is_level_finished, {
    const uint32_t settings = ctx.r3.u32, isTogether = ctx.r4.u32, level = ctx.r5.u32, difficulty = ctx.r6.u32;
    // One byte for each level, one bit for each difficulty
    if (level != kNone)
    {
        if (int32_t(level) < 0)
            return 0;
        if (level >= 32)
            return 0;
    }
    if (difficulty > 3)
        return 0;
    if (level != kNone)
        return ((uint32_t(Load8(((isTogether + 2) << 5) + level + settings)) & ShiftBit(difficulty)) != 0 ? 1u : 0u);
    return 0;
})

// Notes that a user has finished a level of the campaign with a certain difficulty.
//   In:  r3 settings: the settings of a user
//        r4 isTogether: 0 alone, 1 with others
//        r5 level: 0 to 31
//        r6 difficulty: 0 to 3
//        r7 isFinished
//        r8 isNoted: 1 if a change must be written to the profile
H3_REPLACE_INT(8247CED0, user_settings_set_level_finished, {
    const uint32_t settings = ctx.r3.u32, isTogether = ctx.r4.u32, level = ctx.r5.u32, difficulty = ctx.r6.u32, isFinished = ctx.r7.u32;
    const uint32_t isNoted = ctx.r8.u32;
    GuestFrame frame(ctx, base, 64);
    if (int32_t(level) < 0 || level >= 32 || difficulty > 3)
        return settings;
    // Only something new has to be written to the profile
    const bool isNew = True(isNoted)
        && (isFinished & 0xFF) != (Call(ctx, base, user_settings_is_level_finished, settings, isTogether, level, difficulty) & 0xFF);
    const uint32_t answer = Call(ctx, base, user_settings_note_change, settings, isNew ? 1u : 0u);
    // Alone or together: two lists with one byte for each level, and in it one bit for each difficulty
    const uint32_t entry = settings + (isTogether + 2) * 32 + level, others = Load8(entry) & ~ShiftBit(difficulty);
    Store8(entry, True(isFinished) ? others | ShiftBit(difficulty) : others);
    return answer;
})

// Notes at which places of a level a user may begin.
//   In:  r3 settings: the settings of a user {.., +160 the open places, 16 bytes: four bits for each level}
//        r4 level: 0 to 31
//        r5 place: 0 to 3
//        r6 isOpen
//        r7 isNoted: 1 if a change must be written to the profile
H3_REPLACE_INT(8247CF80, user_settings_set_insertion_point, {
    const uint32_t settings = ctx.r3.u32, isOpen = ctx.r6.u32, isNoted = ctx.r7.u32;
    const int32_t level = int16_t(ctx.r4.u32), place = int16_t(ctx.r5.u32);
    constexpr uint32_t kPlacesSize = 16;
    GuestFrame frame(ctx, base, 48);
    const uint32_t places = settings + 160, before = frame.Address(0);
    Copy(before, places, kPlacesSize);
    if (level >= 0 && level < 32 && place >= 0 && place < 4)
    {
        const uint32_t number = uint32_t(level * 4 + place), word = places + number / 32 * 4, bit = ShiftBit(number % 32);
        Store32(word, True(isOpen) ? Load32(word) | bit : Load32(word) & ~bit);
    }
    // Only something new has to be written
    const bool isChanged = True(isNoted) && CompareBytes(before, places, kPlacesSize) != 0;
    return Call(ctx, base, user_settings_note_change, settings, isChanged ? 1u : 0u);
})

// Tells whether a user may begin at a certain place of a level.
//   In:  r3 settings: the settings of a user
//        r4 level: 0 to 31
//        r5 beginning: 0 to 3
//   Out: r3 = 1 if so
H3_REPLACE_INT(8247D080, user_settings_is_insertion_point_open, {
    const uint32_t settings = ctx.r3.u32, level = ctx.r4.u32, beginning = ctx.r5.u32;
    if (int16_t(level) < 0)
        return 0;
    if (int16_t(level) >= 32)
        return 0;
    if (int16_t(beginning) < 0)
        return 0;
    if (int16_t(beginning) >= 4)
        return 0;
    // Four beginnings for each level, one bit each
    const uint32_t firstBit = Signed16(level) << 2;
    const uint32_t bitNumber = firstBit + Signed16(beginning);
    return ((ShiftBit(bitNumber & 0x1F) & (Load32(((uint32_t(int32_t(bitNumber) >> 5) + 40) << 2) + settings))) != 0 ? 1u : 0u);
})

// Notes one yes or no for a level of the campaign.
//   In:  r3 settings: the settings of a user {.., +156 one bit for each level}
//        r4 level (2 bytes): 0 to 31
//        r5 isSet
//        r6 isNoted: 1 if a change must be written to the profile
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(8247D0E8, user_settings_set_level_flag, {
    const uint32_t settings = ctx.r3.u32, isSet = ctx.r5.u32, isNoted = ctx.r6.u32, flagsAt = settings + 156;
    const int32_t level = int16_t(ctx.r4.u32);
    constexpr int32_t kLevels = 32;
    GuestFrame frame(ctx, base, 16);
    const uint32_t before = Load32(flagsAt);
    Store32(frame.Address(0), before);
    if (level >= 0 && level < kLevels)
    {
        const uint32_t bit = ShiftBit(uint32_t(level));
        Store32(flagsAt, True(isSet) ? before | bit : before & ~bit);
    }
    const bool isChanged = True(isNoted) && Load32(flagsAt) != before;
    return Call(ctx, base, user_settings_note_change, settings, isChanged ? 1u : 0u);
})

// Sets which of the terminals the player has seen. If it was changed by the player, the profile is written later.
//   In:  r3 settings: the settings of a user, 320 bytes
//        r4 newValue
//        r5 isNoted: 1 if a change must be written to the profile
H3_REPLACE_INT(8247D1A0, user_settings_set_terminals_seen, {
    const uint32_t settings = ctx.r3.u32, newValue = ctx.r4.u32, isNoted = ctx.r5.u32;
    GuestFrame frame(ctx, base, 32);
    // Only what the player themselves changes has to be stored, and only if the value is really another one
    const uint32_t isChanged = !True(isNoted) || Signed16(newValue) == SignedShort(settings + 152) ? 0u : 1u;
    // Notes that something has changed, if that is so
    const uint32_t last = Call(ctx, base, user_settings_note_change, settings, isChanged);
    // Put the new value in
    Store16(settings + 152, newValue);
    return last;
})

// Sets which of the terminals the player has read. If it was changed by the player, the profile is written later.
//   In:  r3 settings: the settings of a user, 320 bytes
//        r4 newValue
//        r5 isNoted: 1 if a change must be written to the profile
H3_REPLACE_INT(8247D208, user_settings_set_terminals_read, {
    const uint32_t settings = ctx.r3.u32, newValue = ctx.r4.u32, isNoted = ctx.r5.u32;
    GuestFrame frame(ctx, base, 32);
    // Only what the player themselves changes has to be stored, and only if the value is really another one
    const uint32_t isChanged = !True(isNoted) || Signed16(newValue) == SignedShort(settings + 154) ? 0u : 1u;
    // Notes that something has changed, if that is so
    const uint32_t last = Call(ctx, base, user_settings_note_change, settings, isChanged);
    // Put the new value in
    Store16(settings + 154, newValue);
    return last;
})

// Sets whether the looks of the player's character were set. If it was changed by the player, the profile is written later.
//   In:  r3 settings: the settings of a user, 320 bytes
//        r4 newValue
//        r5 isNoted: 1 if a change must be written to the profile
// (name unconfirmed)
H3_REPLACE_INT(8247D270, user_settings_set_looks_flag, {
    const uint32_t settings = ctx.r3.u32, newValue = ctx.r4.u32, isNoted = ctx.r5.u32;
    GuestFrame frame(ctx, base, 32);
    // Only what the player themselves changes has to be stored, and only if the value is really another one
    const uint32_t isChanged = !True(isNoted) || uint32_t(uint8_t(newValue)) == ((Load32(settings) >> 4) & 1) ? 0u : 1u;
    // Notes that something has changed, if that is so
    const uint32_t last = Call(ctx, base, user_settings_note_change, settings, isChanged);
    // Put the new value in. It is bit 4 of the first word, where each yes or no has one bit
    const uint32_t flags = Load32(settings);
    if (True(newValue))
    {
        Store32(settings, flags | 16);
        return last;
    }
    Store32(settings, flags & 0xFFFFFFEF);
    return last;
})

// Sets the grade that the player has in the network. If it was changed by the player, the profile is written later.
//   In:  r3 settings: the settings of a user, 320 bytes
//        r4 newValue
//        r5 isNoted: 1 if a change must be written to the profile
H3_REPLACE_INT(8247D2F8, user_settings_set_grade, {
    const uint32_t settings = ctx.r3.u32, newValue = ctx.r4.u32, isNoted = ctx.r5.u32;
    GuestFrame frame(ctx, base, 32);
    // There are five grades; any other number changes nothing
    if (int32_t(newValue) >= 5)
        return settings;
    // Only what the player themselves changes has to be stored, and only if the value is really another one
    const uint32_t isChanged = !True(isNoted) || newValue == Load32(settings + 192) ? 0u : 1u;
    // Notes that something has changed, if that is so
    const uint32_t last = Call(ctx, base, user_settings_note_change, settings, isChanged);
    // Put the new value in
    Store32(settings + 192, newValue);
    return last;
})

// Sets the rank that the player has in the network. If it was changed by the player, the profile is written later.
//   In:  r3 settings: the settings of a user, 320 bytes
//        r4 newValue
//        r5 isNoted: 1 if a change must be written to the profile
H3_REPLACE_INT(8247D360, user_settings_set_rank, {
    const uint32_t settings = ctx.r3.u32, newValue = ctx.r4.u32, isNoted = ctx.r5.u32;
    GuestFrame frame(ctx, base, 32);
    // Only what the player themselves changes has to be stored, and only if the value is really another one
    const uint32_t isChanged = !True(isNoted) || newValue == Load32(settings + 196) ? 0u : 1u;
    // Notes that something has changed, if that is so
    const uint32_t last = Call(ctx, base, user_settings_note_change, settings, isChanged);
    // Put the new value in
    Store32(settings + 196, newValue);
    return last;
})

// Sets the first color of the armor, one of 32. If it was changed by the player, the profile is written later.
//   In:  r3 settings: the settings of a user, 320 bytes
//        r4 newValue
//        r5 isNoted: 1 if a change must be written to the profile
H3_REPLACE_INT(8247D4E0, user_settings_set_first_color, {
    const uint32_t settings = ctx.r3.u32, newValue = ctx.r4.u32, isNoted = ctx.r5.u32;
    GuestFrame frame(ctx, base, 32);
    // There are 32 colors; any other number changes nothing
    if (int32_t(newValue) >= 32)
        return settings;
    // Only what the player themselves changes has to be stored, and only if the value is really another one
    const uint32_t isChanged = !True(isNoted) || newValue == Load32(settings + 200) ? 0u : 1u;
    // Notes that something has changed, if that is so
    const uint32_t last = Call(ctx, base, user_settings_note_change, settings, isChanged);
    // Put the new value in
    Store32(settings + 200, newValue);
    return last;
})

// Sets the second color of the armor, one of 32. If it was changed by the player, the profile is written later.
//   In:  r3 settings: the settings of a user, 320 bytes
//        r4 newValue
//        r5 isNoted: 1 if a change must be written to the profile
H3_REPLACE_INT(8247D548, user_settings_set_second_color, {
    const uint32_t settings = ctx.r3.u32, newValue = ctx.r4.u32, isNoted = ctx.r5.u32;
    GuestFrame frame(ctx, base, 32);
    // There are 32 colors; any other number changes nothing
    if (int32_t(newValue) >= 32)
        return settings;
    // Only what the player themselves changes has to be stored, and only if the value is really another one
    const uint32_t isChanged = !True(isNoted) || newValue == Load32(settings + 204) ? 0u : 1u;
    // Notes that something has changed, if that is so
    const uint32_t last = Call(ctx, base, user_settings_note_change, settings, isChanged);
    // Put the new value in
    Store32(settings + 204, newValue);
    return last;
})

// Sets the third color of the armor, one of 32. If it was changed by the player, the profile is written later.
//   In:  r3 settings: the settings of a user, 320 bytes
//        r4 newValue
//        r5 isNoted: 1 if a change must be written to the profile
H3_REPLACE_INT(8247D5B0, user_settings_set_third_color, {
    const uint32_t settings = ctx.r3.u32, newValue = ctx.r4.u32, isNoted = ctx.r5.u32;
    GuestFrame frame(ctx, base, 32);
    // There are 32 colors; any other number changes nothing
    if (int32_t(newValue) >= 32)
        return settings;
    // Only what the player themselves changes has to be stored, and only if the value is really another one
    const uint32_t isChanged = !True(isNoted) || newValue == Load32(settings + 208) ? 0u : 1u;
    // Notes that something has changed, if that is so
    const uint32_t last = Call(ctx, base, user_settings_note_change, settings, isChanged);
    // Put the new value in
    Store32(settings + 208, newValue);
    return last;
})

// Sets whether the player's character is a human or an elite.
//   In:  r3 settings: the settings of a user {.., +212 the character}
//        r4 character: 0 human, 1 elite
//        r5 isNoted: (byte) 1 if a change must be written to the profile
//   Out: r3 is a leftover, which nobody uses
H3_REPLACE_INT(8247D618, user_settings_set_character, {
    const uint32_t settings = ctx.r3.u32, character = ctx.r4.u32, isNoted = ctx.r5.u32;
    constexpr uint32_t kHuman = 0, kElite = 1;
    GuestFrame frame(ctx, base, 32);
    if (character > kElite)
        return settings;
    // Is it another one? A stored number that can't be right counts as the human
    bool isChanged = false;
    if (True(isNoted))
    {
        const uint32_t before = Load32(settings + 212);
        isChanged = character != (before > kElite ? kHuman : before);
    }
    const uint32_t last = Call(ctx, base, user_settings_note_change, settings, isChanged ? 1u : 0u);
    Store32(settings + 212, character);
    return last;
})

// Sets the sign that others see next to the player's name.
//   In:  r3 settings: the settings of a user
//        r4 emblem: 8 bytes: the picture in front, the one behind it, flags, three colors, and two that aren't used
//        r5 isNoted: 1 if a change must be written to the profile
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(8247D698, user_settings_set_emblem, {
    const uint32_t settings = ctx.r3.u32, emblem = ctx.r4.u32, isNoted = ctx.r5.u32, kept = settings + 216;
    constexpr uint32_t kEmblemBytes = 8, kPictures = 80, kPicturesBehind = 48, kColors = 32;
    GuestFrame frame(ctx, base, 32);
    // Only if all of it makes sense
    const auto IsColor = [&](uint32_t at) { return Load8(emblem + at) < kColors; };
    if (Load8(emblem) >= kPictures || Load8(emblem + 1) >= kPicturesBehind || !IsColor(3) || !IsColor(4) || !IsColor(5))
        return settings;
    const bool isChanged = True(isNoted) && CompareBytes(emblem, kept, kEmblemBytes) != 0;
    const uint32_t last = Call(ctx, base, user_settings_note_change, settings, isChanged ? 1u : 0u);
    for (uint32_t at = 0; at < kEmblemBytes; at += 2)
        Store16(kept + at, Load16(emblem + at));
    return last;
})

// Gives which piece of armor the player's character wears at a place, if the player may have it.
//   In:  r3 settings: the settings of a user {.., +224 for each character four bytes: which piece at each part of the body}
//        r4 character: 0 human, 1 elite
//        r5 bodyPart
//   Out: r3 = the number of the piece, or 0 for the usual one
// (name unconfirmed)
H3_REPLACE_INT(8247D7A0, user_settings_get_armor, {
    const uint32_t settings = ctx.r3.u32, character = ctx.r4.u32, bodyPart = ctx.r5.u32;
    constexpr uint32_t kCharacters = 2, kBodyPartBytes = 16, kPieceBytes = 28;
    GuestFrame frame(ctx, base, 48);
    // What there is to choose from {.., +4 how many parts of the body, +8 those {.., +4 how many pieces, +8 the pieces}}
    const uint32_t looks = Call(ctx, base, multiplayer_universal_get_customized_character, character);
    if (looks == 0 || character >= kCharacters || int32_t(bodyPart) < 0 || int32_t(bodyPart) >= int32_t(Load32(looks + 4)))
        return 0;
    const uint32_t wornAt = settings + 224 + character * 4 + bodyPart, part = Load32(looks + 8) + bodyPart * kBodyPartBytes;
    const int32_t worn = int8_t(Load8(wornAt));
    if (worn < 0 || worn >= int32_t(Load32(part + 4)))
        return 0;
    // Some pieces must be earned first: {.., +8 (2 bytes) two bits say so, +12 the piece's name}
    const uint32_t piece = Load32(part + 8) + uint32_t(worn) * kPieceBytes;
    const auto MustBeEarned = [&](uint32_t bit) { return (Load16(piece + 8) & bit) != 0; };
    const auto IsEarned = [&] { return True(Call(ctx, base, user_settings_has_earned_armor, settings, Load32(piece + 12))); };
    const bool mayHave = !MustBeEarned(1) || IsEarned();
    if (MustBeEarned(2) && !IsEarned())
        return 0;
    return mayHave ? Load8(wornAt) : 0;
})

// Sets which piece of armor the player's character wears at a place.
//   In:  r3 settings: the settings of a user {.., +224 for each character four bytes: which piece at each part of the body}
//        r4 character: 0 human, 1 elite
//        r5 bodyPart
//        r6 piece
//        r7 isNoted: (byte) 1 if a change must be written to the profile
//   Out: r3 is a leftover, which nobody uses
H3_REPLACE_INT(8247D8A0, user_settings_set_armor, {
    const uint32_t settings = ctx.r3.u32, character = ctx.r4.u32, bodyPart = ctx.r5.u32, piece = ctx.r6.u32, isNoted = ctx.r7.u32;
    constexpr uint32_t kCharacters = 2, kBodyPartBytes = 16;
    GuestFrame frame(ctx, base, 48);
    // What there is to choose from {.., +4 how many parts of the body, +8 those {.., +4 how many pieces, ..}}
    const uint32_t looks = Call(ctx, base, multiplayer_universal_get_customized_character, character);
    if (looks == 0 || character >= kCharacters || int32_t(bodyPart) < 0 || int32_t(bodyPart) >= int32_t(Load32(looks + 4)))
        return looks;
    const uint32_t chosenAt = settings + 224 + character * 4 + bodyPart;
    const int32_t pieces = int32_t(Load32(Load32(looks + 8) + bodyPart * kBodyPartBytes + 4));
    // No such piece: wear the usual one
    if (int8_t(piece) < 0 || int8_t(piece) >= pieces)
    {
        Store8(chosenAt, 0);
        return looks;
    }
    const bool isChanged = True(isNoted) && Load8(chosenAt) != (piece & 0xFF);
    const uint32_t last = Call(ctx, base, user_settings_note_change, settings, isChanged ? 1u : 0u);
    Store8(chosenAt, piece);
    return last;
})

// Makes a service tag by chance: a letter from A to Z and two digits.
//   In:  r3 serviceTag: three letters and a 0 go here (2 bytes each)
//   Out: r3 is a leftover, which nobody uses
H3_REPLACE_INT(8247D988, service_tag_make_random, {
    const uint32_t serviceTag = ctx.r3.u32;
    GuestFrame frame(ctx, base, 32);
    // The rest of a division makes a big number of chance a small one
    Store16(serviceTag, 'A' + int32_t(Call(ctx, base, game_rand)) % 26);
    Store16(serviceTag + 2, '0' + int32_t(Call(ctx, base, game_rand)) % 10);
    const uint32_t lastChance = Call(ctx, base, game_rand);
    Store16(serviceTag + 6, 0);
    Store16(serviceTag + 4, '0' + int32_t(lastChance) % 10);
    return lastChance;
})

// Sets whether the texts of the player were asked for. If it was changed by the player, the profile is written later.
//   In:  r3 settings: the settings of a user, 320 bytes
//        r4 newValue
//        r5 isNoted: 1 if a change must be written to the profile
// (name unconfirmed)
H3_REPLACE_INT(8247DD08, user_settings_set_text_flag, {
    const uint32_t settings = ctx.r3.u32, newValue = ctx.r4.u32, isNoted = ctx.r5.u32;
    GuestFrame frame(ctx, base, 32);
    // Only what the player themselves changes has to be stored, and only if the value is really another one
    const uint32_t isChanged = !True(isNoted) || uint32_t(uint8_t(newValue)) == uint32_t(Load8(settings + 249)) ? 0u : 1u;
    // Notes that something has changed, if that is so
    const uint32_t last = Call(ctx, base, user_settings_note_change, settings, isChanged);
    // Put the new value in
    Store8(settings + 249, newValue);
    return last;
})

// Sets who isn't heard. If it was changed by the player, the profile is written later.
//   In:  r3 settings: the settings of a user, 320 bytes
//        r4 newValue
//        r5 isNoted: 1 if a change must be written to the profile
H3_REPLACE_INT(8247DD70, user_settings_set_voice_mute, {
    const uint32_t settings = ctx.r3.u32, newValue = ctx.r4.u32, isNoted = ctx.r5.u32;
    GuestFrame frame(ctx, base, 32);
    // There are two choices; any other number changes nothing
    if (int32_t(newValue) >= 2)
        return settings;
    // Only what the player themselves changes has to be stored, and only if the value is really another one
    const uint32_t isChanged = !True(isNoted) || newValue == Load32(settings + 252) ? 0u : 1u;
    // Notes that something has changed, if that is so
    const uint32_t last = Call(ctx, base, user_settings_note_change, settings, isChanged);
    // Put the new value in
    Store32(settings + 252, newValue);
    return last;
})

// Sets whether the voices of others are only heard close by. If it was changed by the player, the profile is written later.
//   In:  r3 settings: the settings of a user, 320 bytes
//        r4 newValue
//        r5 isNoted: 1 if a change must be written to the profile
H3_REPLACE_INT(8247DDD8, user_settings_set_voice_proximity, {
    const uint32_t settings = ctx.r3.u32, newValue = ctx.r4.u32, isNoted = ctx.r5.u32;
    GuestFrame frame(ctx, base, 32);
    // There are two choices; any other number changes nothing
    if (int32_t(newValue) >= 2)
        return settings;
    // Only what the player themselves changes has to be stored, and only if the value is really another one
    const uint32_t isChanged = !True(isNoted) || newValue == Load32(settings + 256) ? 0u : 1u;
    // Notes that something has changed, if that is so
    const uint32_t last = Call(ctx, base, user_settings_note_change, settings, isChanged);
    // Put the new value in
    Store32(settings + 256, newValue);
    return last;
})

// Sets whether others are heard in the network. If it was changed by the player, the profile is written later.
//   In:  r3 settings: the settings of a user, 320 bytes
//        r4 newValue
//        r5 isNoted: 1 if a change must be written to the profile
H3_REPLACE_INT(8247DE40, user_settings_set_voice_matchmaking, {
    const uint32_t settings = ctx.r3.u32, newValue = ctx.r4.u32, isNoted = ctx.r5.u32;
    GuestFrame frame(ctx, base, 32);
    // There are two choices; any other number changes nothing
    if (int32_t(newValue) >= 2)
        return settings;
    // Only what the player themselves changes has to be stored, and only if the value is really another one
    const uint32_t isChanged = !True(isNoted) || newValue == Load32(settings + 260) ? 0u : 1u;
    // Notes that something has changed, if that is so
    const uint32_t last = Call(ctx, base, user_settings_note_change, settings, isChanged);
    // Put the new value in
    Store32(settings + 260, newValue);
    return last;
})

// Sets how bright the whole picture is, for the settings of this console.
//   In:  r3 brightness: 0 to 4
H3_REPLACE_INT(8247DEA8, display_set_brightness, {
    const uint32_t brightness = ctx.r3.u32;
    GuestFrame frame(ctx, base, 32);
    if (int32_t(brightness) >= 5)
        return brightness;
    if (Load32(kThreadsRun) == 0 || TlsSlot(ctx, tls::kThreadIndex) == 3)
        return brightness;
    // The settings of the console may only be changed by one at a time
    Call(ctx, base, shared_state_begin_reading, frame.Address(0));
    Store32(TlsSlot(ctx, tls::kPreferences) + 180588, brightness);
    Store8(TlsSlot(ctx, tls::kPreferences) + 1, 1);
    return Call(ctx, base, stored_settings_release, frame.Address(0));
})

// Keeps which hints the player has seen already.
//   In:  r3 settings: the settings of a user {.., +288 the hints}
//        r4 tips: 32 bytes
//        r5 isNoted: 1 if a change must be written to the profile
//   Out: r3 is a leftover, which nobody uses
H3_REPLACE_INT(8247DF40, user_settings_set_tips_seen, {
    const uint32_t settings = ctx.r3.u32, tips = ctx.r4.u32, isNoted = ctx.r5.u32;
    constexpr uint32_t kTips = 288, kTipBytes = 32;
    GuestFrame frame(ctx, base, 32);
    // The profile has to be written only if something has changed
    const bool isChanged = True(isNoted) && CompareBytes(tips, settings + kTips, kTipBytes) != 0;
    const uint32_t result = Call(ctx, base, user_settings_note_change, settings, isChanged ? 1u : 0u);
    Copy(settings + kTips, tips, kTipBytes);
    return result;
})

// Counts how many points a user has for their achievements.
//   In:  r3 settings: the settings of a user {.., +12 the user}
//   Out: r3 = the points
H3_REPLACE_INT(8247DFE8, user_settings_count_points, {
    const uint32_t user = Load32(ctx.r3.u32 + 12);
    constexpr uint32_t kAchievements = 49;
    GuestFrame frame(ctx, base, 32);
    uint32_t points = 0;
    for (uint32_t i = 0; i < kAchievements; ++i)
        if (True(Call(ctx, base, user_has_achievement, user, i)))
            points += Load32(kAchievementPoints + i * 4);
    return points;
})

// Tells whether a user has done what a piece of armor asks for.
//   In:  r3 settings: the settings of a user: {.., +12 which user, .., +64 and +96 for each mission a byte with one bit for each difficulty on which
//           they have finished it, alone and together with others, .., +144 the skulls that they have found, ..}
//        r4 condition: a name (see below)
//   Out: r3 = 1 if so
// (name unconfirmed)
H3_REPLACE_INT(8247E070, user_settings_has_earned_armor, {
    // The names that the game has for the conditions
    constexpr uint32_t kAchievementCount = 49, kHeroic = 2, kLegendary = 3;
    const uint32_t condition = ctx.r4.u32, settings = ctx.r3.u32;
    GuestFrame frame(ctx, base, 16);
    const auto YesNo = [](bool isIt) { return isIt ? 1u : 0u; };
    // Four are given by the network: a bit for each
    const auto IsGiven = [&](uint32_t bit) { return (Load32(kUserSettings + Load32(settings + 12) * 28) >> bit) & 1; };
    // Points for achievements
    const auto HasPoints = [&](int32_t wanted) { return YesNo(int32_t(Call(ctx, base, user_settings_count_points, settings)) >= wanted); };
    // Skulls that were found: one bit for each in two words
    const auto HasSkulls = [&](int32_t wanted) {
        return YesNo(std::popcount(Load32(settings + 144)) + std::popcount(Load32(settings + 148)) >= wanted);
    };
    // Whether a mission was finished on at least this difficulty, alone (+64) or together with others (+96)
    const auto HasFinished = [&](uint32_t mission, uint32_t leastDifficulty) {
        const uint32_t index = Signed16(Call(ctx, base, campaign_get_index_of_level, 1u, mission));
        if (index >= 32)
            return 0u;
        for (const uint32_t list : {64u, 96u})
        {
            for (uint32_t difficulty = leastDifficulty; difficulty <= kLegendary; ++difficulty)
            {
                if ((Load8(settings + list + index) & ShiftBit(difficulty)) != 0)
                    return 1u;
            }
        }
        return 0u;
    };
    switch (condition)
    {
    case menu::kCommunity: return IsGiven(3);
    case menu::kCommunity2: return IsGiven(4);
    case menu::kCommunity3: return IsGiven(5);
    case menu::kBungie: return IsGiven(2);
    case menu::kAchievements250: return HasPoints(250);
    case menu::kAchievements500: return HasPoints(500);
    case menu::kAchievements750: return HasPoints(750);
    case menu::kAchievements1000: return HasPoints(1000);
    case menu::kSkullsFirstTier: return HasSkulls(5);
    case menu::kSkullsSecondTier: return HasSkulls(9);
    case menu::kSkullsThirdTier: return HasSkulls(13);
    case menu::kCompleted030HeroicOrLegendary: return HasFinished(3030, kHeroic);
    case menu::kCompleted030Legendary: return HasFinished(3030, kLegendary);
    case menu::kCompleted070HeroicOrLegendary: return HasFinished(3070, kHeroic);
    case menu::kCompleted070Legendary: return HasFinished(3070, kLegendary);
    default: break;
    }
    // All others belong to an achievement: a list says to which
    if (condition == kNone || condition == 0)
        return 0;
    const uint32_t user = Load32(settings + 12);
    for (uint32_t achievement = 0; achievement < kAchievementCount; ++achievement)
    {
        if (Load32(kAchievementArmor + achievement * 4) == condition)
            return YesNo(True(Call(ctx, base, user_has_achievement, user, achievement)));
    }
    return 0;
})

// Notes that the settings of a user were changed, so that they are written to their profile. Every function that sets one of them calls
// this.
//   In:  r3 settings: the settings of a user
//        r4 isChanged
H3_REPLACE_INT(8247E4F8, user_settings_note_change, {
    const uint32_t settings = ctx.r3.u32, isChanged = ctx.r4.u32;
    GuestFrame frame(ctx, base, 32);
    // Bit 5 = "there is something to store". Without it and without a change there is nothing to do
    if (!True(((Load32(settings) >> 5) & 1) | uint32_t(uint8_t(isChanged))))
        return settings;
    const uint32_t user = Load32(settings + 12);
    // Settings that belong to none of the four users aren't stored
    if (int32_t(user) < 0)
        return settings;
    if (int32_t(user) >= 4)
        return settings;
    // 2512 bytes about each user of the console
    const uint32_t userOffset = user * 2512;
    const uint32_t userEntry = userOffset + kConsoleUsers;
    const uint32_t isSignedIn = Call(ctx, base, user_is_signed_in, userEntry);
    // Only if somebody is signed in
    if (True(isSignedIn))
        Store32(settings, Load32(settings) | 32);
    const uint32_t isPresent = Call(ctx, base, user_is_present, userEntry);
    if (!True(isPresent))
        return isPresent;
    // Bit 7 is set, too, if somebody plays with this controller, with a profile or as a guest
    Store32(settings, Load32(settings) | 128);
    return isPresent;
})

// Gives all settings of a user their usual values.
//   In:  r3 settings: filled in here
H3_REPLACE_INT(8247E5A8, user_settings_set_defaults, {
    const uint32_t settings = ctx.r3.u32;
    GuestFrame frame(ctx, base, 80);
    // Everything empty first
    SetToZero(settings, 12);
    SetToZero(settings + 20, 32);
    Call(ctx, base, memory_fill, settings + 56, 0u, 120u);
    SetToZero(settings + 176, 100);
    Store16(settings + 276, 0);
    Store8(settings + 278, 0);
    Store32(settings + 280, 100);
    Store32(settings + 284, 1);
    SetToZero(settings + 288, 32);
    // Some values below come by chance
    Call(ctx, base, game_srand, Call(ctx, base, time_get_seconds, 0u));

    // The original notes after each value whether it must be written to the profile (never here)
    const auto Note = [&](bool isChanged = false) { Call(ctx, base, user_settings_note_change, settings, isChanged ? 1u : 0u); };
    const auto Set = [&](uint32_t at, uint32_t value) {
        Store32(settings + at, value);
        Note();
    };
    const auto SetSwitch = [&](uint32_t at, uint32_t isOn) {
        Store8(settings + at, isOn);
        Note();
    };
    // The controller
    Call(ctx, base, user_settings_set_look_inversion, settings, 0u, 0u);
    Note();
    Store32(settings, Load32(settings) & ~2u);
    Call(ctx, base, user_settings_set_look_centering, settings, 0u, 0u);
    Note();
    Set(20, 0);
    Set(24, 0);
    Set(28, 2);  // how fast the view turns: the third of ten steps
    // The camera of films: two switches, then how fast it turns and flies, and how it gains speed (the second step of each)
    Set(32, 0);
    Set(36, 0);
    for (uint32_t at : { 40u, 44u, 48u })
        Set(at, 1);
    // The campaign: normal difficulty, and nothing is finished
    Set(56, 1);
    Store16(settings + 60, kNone);
    Call(ctx, base, user_settings_set_last_level, settings, kNone, 0u);
    SetToZero(settings + 64, 64);
    Note();
    // The points and the time of the last achievement: none yet
    const bool hadAchievement = Load32(settings + 188) != kNone;
    Store16(settings + 176, kNone);
    Note(hadAchievement);
    Store32(settings + 184, 0);
    Store32(settings + 188, kNone);
    Note();
    Set(180, kNone);
    // The three colors of the armor, and the character: 0 is the human
    for (uint32_t at : { 200u, 204u, 208u })
        Set(at, 13);
    Store32(settings + 212, 0);
    // The emblem: one of 80 pictures, on one of 48 backgrounds {picture, +1 background, +2 bits, +3 to +5 its colors}
    const uint32_t emblem = frame.Address(0);
    SetToZero(emblem, 8);
    Store8(emblem, uint32_t(int32_t(Call(ctx, base, game_rand)) % 80));
    const uint32_t background = Call(ctx, base, game_rand);
    Store8(emblem + 1, uint32_t(int32_t(background) % 48));
    Store8(emblem + 3, 27);
    Store8(emblem + 4, 10);
    Store8(emblem + 5, 2);
    Call(ctx, base, user_settings_set_emblem, settings, emblem, 0u);
    // The armor: the usual piece for each part of the body of both characters (four times 2 bytes each)
    SetToZero(settings + 224, 8);
    for (uint32_t at : { 232u, 234u, 236u })
        Store16(settings + at, 48);
    Store16(settings + 238, 0);
    Call(ctx, base, service_tag_make_random, settings + 240);
    // Which texts are shown
    Store8(settings + 248, 1);
    SetSwitch(249, 0);
    // The voices: whom to mute, how far they carry, and with whom to speak
    for (uint32_t at : { 252u, 256u, 260u, 264u })
        Set(at, 0);
    for (uint32_t at : { 276u, 277u, 278u })
        SetSwitch(at, 1);
    // No rank yet
    Store32(settings + 192, 0);
    return Call(ctx, base, user_settings_set_rank, settings, kNone, 0u);
})

// Plays the sound that belongs to what happened in a menu.
//   In:  r3 controller
//        r4 event: 1 to 12 the lit line has moved, 13 a button was pressed
//        r5 button: which one
// (name unconfirmed)
H3_REPLACE_INT(8247F008, menu_play_sound_for_event, {
    constexpr uint32_t kIsButton = 13;
    // The sounds for the 14 buttons
    static constexpr uint8_t kSounds[14] = {3, 4, 5, 6, 10, 9, 11, 12, 1, 1, 2, 2, 7, 8};
    const uint32_t button = ctx.r5.u32, event = ctx.r4.u32, controller = ctx.r3.u32;
    // The line has moved, up and down (1) or left and right (2)
    if (event >= 1 && event < kIsButton)
        return Call(ctx, base, menu_play_sound, (event & 1) != 0 ? 1u : 2u, controller);
    if (event == kIsButton && button < 14)
        return Call(ctx, base, menu_play_sound, uint32_t(kSounds[button]), controller);
    return controller;
})

// Does nothing; what it was given comes back.
// (name unconfirmed)
H3_REPLACE_INT(8247F160, menu_step_nothing, {
    return ctx.r3.u32;
})
