// Functions for the pages where a player chooses the armor, its colors, and the settings of the picture, of the voices and of the camera in films.
//
// They call other functions of the game or change its memory, in the same order as the original.
// H3Native/README.md explains how to read these functions; names are guesses.

#include "game/game_state_layout.h"
#include "interface/menu_events.h"
#include "interface/page_parts.h"
#include "interface/widget_kinds.h"
#include "objects/call_helpers.h"
#include "replace.h"
#include "types/variables_menus.h"
#include "types/variables_program.h"
#include "types/string_names.h"
#include "types/menu_names.h"

#include <bit>
#include <cmath>
#include <cstdint>

namespace menu_events = h3::native::interface::menu_events;  // what happened in a menu: which button, which direction
namespace alerts = h3::native::alerts;  // the game's own names of messages that are shown for a while
namespace widgets = h3::native::interface::widgets;  // the kinds of the parts of a menu page
namespace menu = h3::native::menu;  // the game's own names of menus, their parts and texts
namespace names = h3::native::names;  // the game's own names for parts, animations and values

H3_GAME_FUNCTION(8208A3C0, ustrncpy);
H3_GAME_FUNCTION(82191288, stored_settings_get_subtitles);
H3_GAME_FUNCTION(82195908, stored_settings_get_brightness);
H3_GAME_FUNCTION(8219F3B0, shared_state_begin_reading);
H3_GAME_FUNCTION(8219F408, stored_settings_release);
H3_GAME_FUNCTION(821B7030, user_is_present);
H3_GAME_FUNCTION(82354D48, multiplayer_universal_get_customized_character);
H3_GAME_FUNCTION(8247CB70, user_settings_set_camera_horizontal_inversion);
H3_GAME_FUNCTION(8247CBD8, user_settings_set_camera_panning);
H3_GAME_FUNCTION(8247CC40, user_settings_set_camera_look_sensitivity);
H3_GAME_FUNCTION(8247CCA8, user_settings_set_camera_speed);
H3_GAME_FUNCTION(8247CD10, user_settings_set_camera_thrust);
H3_GAME_FUNCTION(8247D618, user_settings_set_character);
H3_GAME_FUNCTION(8247D7A0, user_settings_get_armor);
H3_GAME_FUNCTION(8247D8A0, user_settings_set_armor);
H3_GAME_FUNCTION(8247DD70, user_settings_set_voice_mute);
H3_GAME_FUNCTION(8247DDD8, user_settings_set_voice_proximity);
H3_GAME_FUNCTION(8247DE40, user_settings_set_voice_matchmaking);
H3_GAME_FUNCTION(8247DEA8, display_set_brightness);
H3_GAME_FUNCTION(8247E070, user_settings_has_earned_armor);
H3_GAME_FUNCTION(82483698, menu_play_sound);
H3_GAME_FUNCTION(824842C0, widget_color_apply);
H3_GAME_FUNCTION(82484E90, menu_memory_allocate);
H3_GAME_FUNCTION(82484F88, menu_memory_free);
H3_GAME_FUNCTION(82485190, screen_open);
H3_GAME_FUNCTION(82485230, screen_make_lists);
H3_GAME_FUNCTION(82485350, screen_close_and_free);
H3_GAME_FUNCTION(82485560, screen_open_with_script);
H3_GAME_FUNCTION(82485758, screen_change_shown_part);
H3_GAME_FUNCTION(824865F8, ui_find_child_by_key);
H3_GAME_FUNCTION(82486668, screen_set_lit_part);
H3_GAME_FUNCTION(82486F08, screen_add_fill_in);
H3_GAME_FUNCTION(82489840, widget_set_visible);
H3_GAME_FUNCTION(82489948, widget_get_first_controller);
H3_GAME_FUNCTION(8248A580, widget_refresh_inside);
H3_GAME_FUNCTION(8248B738, widget_find_own_list);
H3_GAME_FUNCTION(8248B7A0, widget_find_list);
H3_GAME_FUNCTION(8248BFA0, widget_find_child);
H3_GAME_FUNCTION(8248C070, widget_find_child_by_type);
H3_GAME_FUNCTION(8248C0C8, widget_find_before_of_kind);
H3_GAME_FUNCTION(8248C120, widget_find_child_by_type_second_list);
H3_GAME_FUNCTION(8248C1E8, widget_get_next_line);
H3_GAME_FUNCTION(82494790, player_message_show);
H3_GAME_FUNCTION(824BB300, armor_page_show_figure);
H3_GAME_FUNCTION(824BB598, armor_page_make_choice_list);
H3_GAME_FUNCTION(824BBC70, user_get_armor_piece);
H3_GAME_FUNCTION(824BBEE8, armor_page_get_lit);
H3_GAME_FUNCTION(824BC5B0, user_turn_emblem_switch);
H3_GAME_FUNCTION(824BC920, color_page_show_choice);
H3_GAME_FUNCTION(824BCF28, color_page_update_lists);
H3_GAME_FUNCTION(824BD1D8, color_page_lists_to_user);
H3_GAME_FUNCTION(824BD450, color_page_fill_name);
H3_GAME_FUNCTION(824BED18, display_page_undo_try);
H3_GAME_FUNCTION(824E2A98, list_widget_get_data);
H3_GAME_FUNCTION(824E2C78, menu_list_get_data_line);
H3_GAME_FUNCTION(824E2DE8, list_widget_choose_by_number);
H3_GAME_FUNCTION(824E32E0, list_widget_find_line);
H3_GAME_FUNCTION(824E7798, button_widget_initialize);
H3_GAME_FUNCTION(824E7F98, player_figure_show_user);
H3_GAME_FUNCTION(824E80B8, player_figure_set_look);
H3_GAME_FUNCTION(824E8828, main_page_update);
H3_GAME_FUNCTION(824E89B8, main_page_go_back);
H3_GAME_FUNCTION(824E8E40, main_page_handle_event);
H3_GAME_FUNCTION(8258E090, memory_copy);

namespace
{
    using namespace h3::native::menu_pages;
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
    using objects::TlsSlot;

    // Places in the game's memory
    constexpr uint32_t kLockedDescription = 756;  // locked_description: the text for armor that must be earned first

    constexpr uint32_t kUserCount = 4, kUserSize = 2512;
    constexpr uint32_t kGetNumber = 44, kGetName = 52;                      // functions of a list and of its data: they give what stands in a column
    constexpr uint32_t kSetLit = 32, kGetNumberOfLine = 20, kRefresh = 108;  // functions of a line and of a list

    // The part of a page that is lit just now, or 0
    uint32_t LitPart(uint32_t page)
    {
        constexpr uint32_t kLitPart = 216, kNothingCanBeLit = 220;
        return Load8(page + kNothingCanBeLit) == 0 ? Load32(page + kLitPart) : 0;
    }

    // The same, but only if it is the line of a list
    uint32_t LitLine(uint32_t page)
    {
        constexpr uint32_t kKind = 8;
        const uint32_t part = LitPart(page);
        return part != 0 && Load32(part + kKind) == widgets::kLine ? part : 0;
    }

    bool IsPressed(uint32_t event, uint32_t button)
    {
        return Load32(event + menu_events::kInput) == menu_events::kButtonPressed && Load32(event + menu_events::kButton) == button;
    }

    // ---- The pieces of armor. The designers' list says what a human and an Elite can wear: {.., +4 how many places of the body, +8 the places, 16
    // bytes each: {its name, +4 how many pieces, +8 the pieces, 28 bytes each: {its name, +4 its description, +8 PieceBit, .., +12 what it must
    // be earned with}}}
    constexpr uint32_t kPlaceSize = 16, kPieceSize = 28;

    enum PieceBit : uint32_t
    {
        kMustBeEarned = 1,  // it is in the list before, but with other texts
        kIsHidden = 2       // it isn't in the list until it is earned
    };

    // A list of pieces: {.., +268 the user's settings: {.., +212 0 human, 1 Elite}, +272 the place of the body}
    constexpr uint32_t kSettingsOfList = 268, kPlaceOfList = 272;

    // What the user's figure can wear
    uint32_t CharacterOf(PPCContext& ctx, uint8_t* base, uint32_t list)
    {
        const uint32_t species = Load32(Load32(list + kSettingsOfList) + 212);
        return Call(ctx, base, multiplayer_universal_get_customized_character, species >= 2 ? 0 : species);
    }

    // Which piece for a place of the body stands in a line of the list? Hidden pieces have none. Out: its number among all of them, or kNone
    uint32_t PieceInLine(PPCContext& ctx, uint8_t* base, uint32_t list, uint32_t place, uint32_t line)
    {
        uint32_t lineOfPiece = 0;
        for (uint32_t i = 0; int32_t(i) < int32_t(Load32(place + 4)); ++i)
        {
            const uint32_t piece = Load32(place + 8) + i * kPieceSize;
            if ((Load16(piece + 8) & kIsHidden) != 0
                && !True(Call(ctx, base, user_settings_has_earned_armor, Load32(list + kSettingsOfList), Load32(piece + 12))))
                continue;
            if (lineOfPiece == line)
                return i;
            ++lineOfPiece;
        }
        return kNone;
    }
}

// Tells which piece of the armor stands in a line of the list. Pieces that stay hidden until they are earned are left out.
//   In:  r3 the list, see kSettingsOfList
//        r4 the line
//        r5 the column; only names::kValue
//        r6 where to put the number of the piece
//   Out: r3 = 1 if there is one
// (name unconfirmed)
H3_REPLACE_INT(824BAD30, armor_choice_list_get_number, {
    const uint32_t list = ctx.r3.u32, line = ctx.r4.u32, column = ctx.r5.u32, numberAt = ctx.r6.u32;
    GuestFrame frame(ctx, base, 96);
    // The list has only one kind of number: which piece a line stands for
    if (column != names::kValue)
        return 0;
    const uint32_t character = CharacterOf(ctx, base, list);
    // Nothing is lit, or there is no such character
    if (line == kNone || character == 0)
        return 0;
    uint32_t isThere = 0;
    // Look for the place of the body that the list is for
    for (uint32_t i = 0; int32_t(i) < int32_t(Load32(character + 4)); ++i)
    {
        const uint32_t place = Load32(character + 8) + i * kPlaceSize;
        if (Load32(place) != Load32(list + kPlaceOfList) || int32_t(line) < 0 || int32_t(line) >= int32_t(Load32(place + 4)))
            continue;
        // The list can leave pieces out, so the line isn't always the piece's number
        if (const uint32_t piece = PieceInLine(ctx, base, list, place, line); piece != kNone)
        {
            Store32(numberAt, piece);
            isThere = 1;
        }
    }
    return isThere;
})

// Gives the names of the texts for a piece of the armor: its name and its description. A piece that isn't earned yet has other ones.
//   In:  r3 the list, see kSettingsOfList
//        r4 the line
//        r5 the column: names::kName or names::kDescription
//        r6 where to put the name of the text
//   Out: r3 = 1 if there is one
// (name unconfirmed)
H3_REPLACE_INT(824BAE50, armor_choice_list_get_text_name, {
    const uint32_t list = ctx.r3.u32, line = ctx.r4.u32, column = ctx.r5.u32, nameAt = ctx.r6.u32;
    GuestFrame frame(ctx, base, 128);
    const uint32_t character = CharacterOf(ctx, base, list);
    // Nothing is lit, or there is no such character
    if (line == kNone || character == 0)
        return 0;
    uint32_t isThere = 0;
    // Look for the place of the body that the list is for
    for (uint32_t i = 0; int32_t(i) < int32_t(Load32(character + 4)); ++i)
    {
        const uint32_t place = Load32(character + 8) + i * kPlaceSize;
        if (Load32(place) != Load32(list + kPlaceOfList))
            continue;
        // The list can leave pieces out, so the line isn't always the piece's number
        const uint32_t number = PieceInLine(ctx, base, list, place, line);
        if (number == kNone)
            continue;
        // Not earned yet: the texts only say so
        const uint32_t piece = Load32(place + 8) + number * kPieceSize;
        const bool isLocked = (Load16(piece + 8) & kMustBeEarned) != 0
            && !True(Call(ctx, base, user_settings_has_earned_armor, Load32(list + kSettingsOfList), Load32(piece + 12)));
        if (column == names::kName)
            Store32(nameAt, isLocked ? names::kLocked : Load32(piece));
        else if (column == names::kDescription)
            Store32(nameAt, isLocked ? kLockedDescription : Load32(piece + 4));
        else
            continue;
        isThere = 1;
    }
    return isThere;
})

// Makes the three pieces of text that the page with the armor fills in.
//   In:  r3 screen: the page
// (name unconfirmed)
H3_REPLACE_INT(824BAFC8, armor_page_make_fill_ins, {
    constexpr uint32_t kPartDescriptionWord = 0x8205260C, kPartCountCurrentWord = 0x82052630, kPartCountTotalWord = 0x82052658,
        kArmorPageFillDescription = 0x824BB9D8, kArmorPageGetLineText = 0x824BBB00, kArmorPageGetCountText = 0x824BBB88;
    const uint32_t screen = ctx.r3.u32;
    GuestFrame frame(ctx, base, 32);
    Call(ctx, base, screen_open, screen);
    AddFillIn(ctx, base, screen, kPartDescriptionWord, kArmorPageFillDescription);
    // The same for "which line of how many", and for the count of the pieces
    AddFillIn(ctx, base, screen, kPartCountCurrentWord, kArmorPageGetLineText);
    return AddFillIn(ctx, base, screen, kPartCountTotalWord, kArmorPageGetCountText);
})

// Makes the lists for the page with the armor: the places on the body, and what can be worn at each.
//   In:  r3 screen: the page {.., +404 its lists, .., +532 how many}
// (name unconfirmed)
H3_REPLACE_INT(824BB0F0, armor_page_make_lists, {
    constexpr uint32_t kArmorListFunctions = 0x82052750, kArmorListBegin = 0x820527BC;
    const uint32_t screen = ctx.r3.u32;
    GuestFrame frame(ctx, base, 64);
    Call(ctx, base, screen_make_lists, screen);
    const uint32_t firstController = Call(ctx, base, widget_get_first_controller, screen);
    uint32_t answer = firstController;
    if (firstController <= 3)
    {
        const uint32_t userOffset = firstController * 2512;
        const uint32_t isPresent = Call(ctx, base, user_is_present, userOffset + kConsoleUsers);
        answer = isPresent;
        // For each place on the body, a list with its pieces.
        if (True(isPresent))
        {
            Store32(frame.Address(0), kNone);
            // The designers' list with the places
            const uint32_t childByKey = Call(ctx, base, ui_find_child_by_key, screen, menu::kSidebarItems, frame.Address(0));
            // The list goes into the page.
            if (childByKey != 0)
            {
                // Take memory for it; without memory it is left out
                const uint32_t list = Call(ctx, base, menu_memory_allocate, 20u);
                if (list != 0)
                {
                    Store32(list + 8, childByKey);
                    Store32(list + 16, screen);
                    Store32(list, kArmorListFunctions);
                    Store32(list + 4, 0);
                    Store32(list + 12, userOffset + kUserSettingsKept);
                    const uint32_t isMade = CallIndirect(ctx, base, Load32(kArmorListBegin), list);
                    KeepList(ctx, base, screen, list, isMade);
                }
            }
            Call(ctx, base, armor_page_make_choice_list, screen, menu::kHelmet, firstController);
            Call(ctx, base, armor_page_make_choice_list, screen, menu::kLeftshoulder, firstController);
            Call(ctx, base, armor_page_make_choice_list, screen, menu::kRightshoulder, firstController);
            return Call(ctx, base, armor_page_make_choice_list, screen, names::kBody, firstController);
        }
    }
    return answer;
})

// Keeps the page with the armor up to date: the figure, and a text that isn't there for the species.
//   In:  r3 screen: the page
//        r4 time
// (name unconfirmed)
H3_REPLACE_INT(824BB258, armor_page_update, {
    const uint32_t screen = ctx.r3.u32, time = ctx.r4.u32;
    GuestFrame frame(ctx, base, 32);
    Call(ctx, base, main_page_update, screen, time);
    // The text with the count of the pieces
    const uint32_t text = Call(ctx, base, widget_find_child, screen, widgets::kText, menu::kPartCount);
    const uint32_t lastAnswer = Call(ctx, base, armor_page_show_figure, screen);
    if (text == 0)
        return lastAnswer;
    const uint32_t lit = Call(ctx, base, armor_page_get_lit, screen, frame.Address(0), frame.Address(4));
    uint32_t isShown = 1;
    // Human or Elite (menu::kModel) are no pieces: then the text isn't there
    if (True(lit))
        isShown = ((0x10133 - Load32(frame.Address(0))) != 0 ? 1u : 0u);
    return Call(ctx, base, widget_set_visible, text, isShown);
})

// Dresses the figure on the page with the piece of armor that is lit in the list just now, also if it isn't chosen yet.
//   In:  r3 the page {.., +404 its lists, .., +532 how many}
//   Out: r3 = a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(824BB300, armor_page_show_figure, {
    constexpr uint32_t kLook = 372, kLookSize = 30, kSpecies = 4, kPieces = 14, kPiecesOfSpecies = 4, kLastPiece = 31;
    enum Place : uint32_t { kHead = 0, kLeft = 1, kRight = 2, kChest = 3 };
    const uint32_t page = ctx.r3.u32;
    GuestFrame frame(ctx, base, 96);
    const uint32_t pieceAt = frame.Address(0), litPlaceAt = frame.Address(4), litLineAt = frame.Address(8), nameAt = frame.Address(12);
    const uint32_t firstPieceAt = frame.Address(16), look = frame.Address(32);
    if (const uint32_t isLit = Call(ctx, base, armor_page_get_lit, page, litPlaceAt, litLineAt); !True(isLit))
        return isLit;
    // The figure is a part of a group on the page
    const uint32_t group = Call(ctx, base, widget_find_child_by_type, page, widgets::kGroup);
    const uint32_t figure = group != 0 ? Call(ctx, base, widget_find_child_by_type, group, widgets::kModel) : 0;
    // Each place of the body has its own list
    const uint32_t list = FindList(page, Load32(litPlaceAt));
    if (figure == 0 || list == 0)
        return figure;
    // Begin with what the user wears
    Call(ctx, base, player_figure_show_user, figure);
    Call(ctx, base, memory_copy, look, figure + kLook, kLookSize);
    // Try on the lit piece, or the first one of the list if that isn't earned yet
    const uint32_t line = Load32(litLineAt);
    if (True(CallMethod(ctx, base, list, kGetNumber, line, names::kValue, pieceAt)) && True(CallMethod(ctx, base, list, kGetName, line, names::kName,
        nameAt))
        && True(CallMethod(ctx, base, list, kGetNumber, 0u, names::kValue, firstPieceAt)))
    {
        if (Load32(nameAt) == names::kLocked)
            Store32(pieceAt, Load32(firstPieceAt));
        const int32_t piece = int32_t(Load32(pieceAt));
        const auto Limited = [&](int32_t most) { return uint32_t(piece <= 0 ? 0 : piece >= most ? most : piece); };
        // The look: {.., +4 (byte) 0 human, 1 Elite, .., +14 the pieces of both, four bytes each}
        const auto PutOn = [&](Place place) {
            Store8(look + kPieces + uint32_t(Signed8(Load8(look + kSpecies))) * kPiecesOfSpecies + place, Limited(kLastPiece));
        };
        switch (Load32(litPlaceAt))
        {
        case menu::kModel:
            Store8(look + kSpecies, Limited(1));
            break;
        case menu::kHelmet:
            PutOn(kHead);
            break;
        case menu::kLeftshoulder:
            PutOn(kLeft);
            break;
        case menu::kRightshoulder:
            PutOn(kRight);
            break;
        case names::kBody:
            PutOn(kChest);
            break;
        }
    }
    return Call(ctx, base, player_figure_set_look, figure, look, kNone);
})

// Makes the list with what can be worn at one place of the body.
//   In:  r3 screen: the page {.., +404 its lists, .., +532 how many}
//        r4 place: which place on the body
//        r5 controller: the user
// (name unconfirmed)
H3_REPLACE_INT(824BB598, armor_page_make_choice_list, {
    constexpr uint32_t kPieceListFunctions = 0x820527C0, kPieceListBegin = 0x820527C4;
    const uint32_t screen = ctx.r3.u32, place = ctx.r4.u32, controller = ctx.r5.u32;
    GuestFrame frame(ctx, base, 48);
    // Take memory for it; without memory it is left out
    const uint32_t list = Call(ctx, base, menu_memory_allocate, 276u);
    if (list == 0)
        return 0;
    // {functions, +4 name, .., +264 .., +268 the player's settings, +272 which place on the body}
    Store32(list + 272, place);
    Store32(list + 4, 0);
    Store32(list + 264, 0);
    Store32(list, kPieceListFunctions);
    Store32(list + 268, controller * 2512 + kUserSettingsKept);
    const uint32_t isMade = CallIndirect(ctx, base, Load32(kPieceListBegin), list, place);
    return KeepList(ctx, base, screen, list, isMade);
})

// Something happened on the page with the armor. With A on a piece the player wears it from now on, if it is earned.
//   In:  r3 the page
//        r4 the event, see interface/menu_events.h
//   Out: r3 = 1 if it was used
// (name unconfirmed)
H3_REPLACE_INT(824BB670, armor_page_handle_event, {
    constexpr uint32_t kSoundWhenRefused = 364;
    enum Place : uint32_t { kHead = 0, kLeft = 1, kRight = 2, kChest = 3 };
    const uint32_t page = ctx.r3.u32, event = ctx.r4.u32;
    GuestFrame frame(ctx, base, 96);
    const uint32_t pieceAt = frame.Address(0), nameAt = frame.Address(4);
    const uint32_t user = Load32(event + menu_events::kController);
    // Which line was it, in which list?
    const uint32_t line = IsPressed(event, menu_events::kA) ? LitLine(page) : 0;
    const uint32_t list = line != 0 ? Call(ctx, base, widget_find_own_list, line) : 0;
    const uint32_t data = list != 0 ? Call(ctx, base, list_widget_get_data, list) : 0;
    if (data == 0)
        return Call(ctx, base, main_page_handle_event, page, event);
    // A piece that isn't earned yet only makes a sound
    Store32(nameAt, kNone);
    if (user >= kUserCount || !True(CallMethod(ctx, base, data, kGetName, Call(ctx, base, menu_list_get_data_line, list), names::kName, nameAt))
        || Load32(nameAt) == names::kLocked)
    {
        Call(ctx, base, menu_play_sound, 0u, Load32(page + kSoundWhenRefused));
        return Call(ctx, base, main_page_handle_event, page, event);
    }
    Store32(pieceAt, kNone);
    // Which piece is it?
    if (!True(CallMethod(ctx, base, data, kGetNumber, Call(ctx, base, menu_list_get_data_line, list), names::kValue, pieceAt)))
        return Call(ctx, base, main_page_handle_event, page, event);
    // Put it on
    const uint32_t settings = kUserSettingsKept + user * kUserSize;
    const auto PutOn = [&](Place place) {
        const uint32_t species = Load32(kUserSpecies + user * kUserSize);
        Call(ctx, base, user_settings_set_armor, settings, species >= 2 ? 0 : species, uint32_t(place), Signed8(Load32(pieceAt)), 1u);
    };
    switch (Load32(list + 64))
    {
    case menu::kModel:
        Call(ctx, base, user_settings_set_character, settings, Load32(pieceAt), 1u);
        break;
    case menu::kHelmet:
        PutOn(kHead);
        break;
    case menu::kLeftshoulder:
        PutOn(kLeft);
        break;
    case menu::kRightshoulder:
        PutOn(kRight);
        break;
    case names::kBody:
        PutOn(kChest);
        break;
    }
    // Show it on the figure and in the line
    Call(ctx, base, armor_page_show_figure, page);
    CallMethod(ctx, base, line, kRefresh);
    return 1;
})

// Lights in a list what the player wears at that place of the body.
//   In:  r3 screen: the page
//        r4 list: the list on the screen
// (name unconfirmed)
H3_REPLACE_INT(824BB8B8, armor_page_light_choice, {
    const uint32_t screen = ctx.r3.u32, list = ctx.r4.u32;
    GuestFrame frame(ctx, base, 32);
    const uint32_t firstController = Call(ctx, base, widget_get_first_controller, screen);
    uint32_t answer = 0;
    // Only for a user who is there
    if (firstController > 3)
        return firstController;
    const uint32_t userOffset = firstController * 2512;
    const uint32_t isPresent = Call(ctx, base, user_is_present, userOffset + kConsoleUsers);
    if (!True(isPresent))
        return isPresent;
    const uint32_t placeName = Load32(list + 64);
    // Each place has its number
    if (int32_t(placeName) > int32_t(menu::kHelmet))
    {
        // The shoulders: 1 is the left one, 2 the right one
        if (placeName == menu::kLeftshoulder)
        {
            const uint32_t leftSpecies = Load32(kUserSpecies + userOffset);
            const uint32_t leftFigure = leftSpecies >= 2 ? 0 : leftSpecies;
            const uint32_t leftSettings = userOffset + kUserSettingsKept;
            const uint32_t leftPiece = Call(ctx, base, user_settings_get_armor, leftSettings, leftFigure, 1u);
            answer = leftPiece;
            if (Signed8(leftPiece) != kNone)
                return Call(ctx, base, list_widget_choose_by_number, list, names::kValue, Signed8(leftPiece), 0u);
        }
        else
        {
            const uint32_t rightSettings = userOffset + kUserSettingsKept;
            answer = rightSettings;
            if (placeName == menu::kRightshoulder)
            {
                const uint32_t rightSpecies = Load32(kUserSpecies + userOffset);
                const uint32_t rightFigure = rightSpecies >= 2 ? 0 : rightSpecies;
                const uint32_t rightPiece = Call(ctx, base, user_settings_get_armor, rightSettings, rightFigure, 2u);
                answer = rightPiece;
                // Look for the line with this piece in the list, and light it
                if (Signed8(rightPiece) != kNone)
                    return Call(ctx, base, list_widget_choose_by_number, list, names::kValue, Signed8(rightPiece), 0u);
            }
        }
    }
    else if (placeName == menu::kHelmet)
    {
        // The helmet is 0
        const uint32_t helmetSpecies = Load32(kUserSpecies + userOffset);
        const uint32_t helmetFigure = helmetSpecies >= 2 ? 0 : helmetSpecies;
        const uint32_t helmetSettings = userOffset + kUserSettingsKept;
        const uint32_t helmetPiece = Call(ctx, base, user_settings_get_armor, helmetSettings, helmetFigure, 0u);
        answer = helmetPiece;
        if (Signed8(helmetPiece) != kNone)
            return Call(ctx, base, list_widget_choose_by_number, list, names::kValue, Signed8(helmetPiece), 0u);
    }
    else if (placeName == names::kBody)
    {
        // The body is 3
        const uint32_t bodySpecies = Load32(kUserSpecies + userOffset);
        const uint32_t bodyFigure = bodySpecies >= 2 ? 0 : bodySpecies;
        const uint32_t bodySettings = userOffset + kUserSettingsKept;
        const uint32_t bodyPiece = Call(ctx, base, user_settings_get_armor, bodySettings, bodyFigure, 3u);
        answer = bodyPiece;
        if (Signed8(bodyPiece) != kNone)
            return Call(ctx, base, list_widget_choose_by_number, list, names::kValue, Signed8(bodyPiece), 0u);
    }
    else
    {
        // Human or Elite
        answer = userOffset + kUserSettingsKept;
        if (placeName == menu::kModel)
        {
            const uint32_t species = Load32(kUserSpecies + userOffset);
            const uint32_t figure = species >= 2 ? 0 : species;
            if (figure != kNone)
            {
                // 0 human, 1 Elite: light its line
                return Call(ctx, base, list_widget_choose_by_number, list, names::kValue, figure, 0u);
            }
        }
    }
    return answer;
})

// Writes the description of the piece of the armor that is lit.
//   In:  r3 screen: the page {.., +404 its lists, .., +532 how many}
//        r4 text: where to write
//        r5 size: how many letters fit
//   Out: r3 = 1 if there is something to write
// (name unconfirmed)
H3_REPLACE_INT(824BB9D8, armor_page_fill_description, {
    const uint32_t screen = ctx.r3.u32, text = ctx.r4.u32, size = ctx.r5.u32;
    GuestFrame frame(ctx, base, 2112);
    if (screen == 0)
        return 0;
    // Which place and which line are lit?
    const uint32_t lit = Call(ctx, base, armor_page_get_lit, screen, frame.Address(4), frame.Address(0));
    if (!True(lit))
        return 0;
    const uint32_t listCount = Load32(screen + 532);
    if (int32_t(listCount) <= 0)
        return 0;
    uint32_t at = screen + 404;
    uint32_t index = 0;
    uint32_t answer = 0;
    uint32_t litPlace = Load32(frame.Address(4));
    uint32_t countOfLists = listCount;
    // Look for the list for the lit place
    while (true)
    {
        const uint32_t placeOfList = Load32(Load32(at) + 4);
        if (placeOfList != litPlace)
        {
            const uint32_t nextIndex = index + 1;
            if (int32_t(nextIndex) >= int32_t(countOfLists))
                break;
            at = at + 4;
            index = nextIndex;
            continue;
        }
        const uint32_t list = Load32(((index + 101) << 2) + screen);
        // The lit piece tells its description.
        if (list != 0)
        {
            const uint32_t hasName = CallMethod(ctx, base, list, 52, Load32(frame.Address(0)), names::kDescription,
                frame.Address(0), placeOfList, litPlace, countOfLists, at);
            if (True(hasName))
            {
                const uint32_t textName = Load32(frame.Address(0));
                if (textName != kNone && textName != 0)
                {
                    const uint32_t functions = Load32(screen);
                    Store16(frame.Address(16), answer);
                    // +124 of a page's functions gives the text with a name
                    const uint32_t hasText = CallIndirect(ctx, base, Load32(functions + 124), screen, textName, frame.Address(16));
                    if (True(hasText))
                    {
                        const uint32_t mostLetters = size > 1024 ? 1024 : size;
                        Call(ctx, base, ustrncpy, text, frame.Address(16), mostLetters);
                        answer = 1;
                    }
                }
            }
        }
        return answer;
    }
    return answer;
})

// Tells what a player wears at one place of the body.
//   In:  r3 settings: the player's settings {.., +212 the species}
//        r4 placeHandle: which place on the body: menu::kModel the species, kHelmet, kLeftshoulder, kRightshoulder or names::kBody
//   Out: r3 = the piece's number, or -1
// (name unconfirmed)
H3_REPLACE_INT(824BBC70, user_get_armor_piece, {
    const uint32_t settings = ctx.r3.u32, placeHandle = ctx.r4.u32;
    GuestFrame frame(ctx, base, 16);
    if (int32_t(placeHandle) <= 65844)
    {
        // These two names have numbers of their own.
        if (placeHandle != menu::kHelmet)
        {
            if (placeHandle != names::kBody)
            {
                if (placeHandle != menu::kModel)
                    return kNone;
                const uint32_t speciesNow = Load32(settings + 212);
                if (speciesNow < 2)
                    return speciesNow;
                return 0;
            }
            const uint32_t bodySpecies = Load32(settings + 212);
            const uint32_t bodyFigure = bodySpecies >= 2 ? 0 : bodySpecies;
            const uint32_t bodyPiece = Call(ctx, base, user_settings_get_armor, settings, bodyFigure, 3u);
            return Signed8(bodyPiece);
        }
        const uint32_t helmetSpecies = Load32(settings + 212);
        const uint32_t helmetFigure = helmetSpecies >= 2 ? 0 : helmetSpecies;
        // Which place it is comes from the name.
        const uint32_t helmetPiece = Call(ctx, base, user_settings_get_armor, settings, helmetFigure, 0u);
        return Signed8(helmetPiece);
    }
    if (placeHandle != menu::kLeftshoulder)
    {
        if (placeHandle != menu::kRightshoulder)
            return kNone;
        const uint32_t rightSpecies = Load32(settings + 212);
        const uint32_t rightFigure = rightSpecies >= 2 ? 0 : rightSpecies;
        const uint32_t rightPiece = Call(ctx, base, user_settings_get_armor, settings, rightFigure, 2u);
        return Signed8(rightPiece);
    }
    const uint32_t leftSpecies = Load32(settings + 212);
    const uint32_t leftFigure = leftSpecies >= 2 ? 0 : leftSpecies;
    // The same for the other names.
    const uint32_t leftPiece = Call(ctx, base, user_settings_get_armor, settings, leftFigure, 1u);
    return Signed8(leftPiece);
})

// Gives the name of a text for a piece of the armor.
//   In:  r3 screen: the page {.., +404 its lists, .., +532 how many}
//        r4 placeHandle: which place on the body
//        r5 piece: the piece's number
//        r6 column: which text: names::kName or names::kDescription
//        r7 nameAt: where to put it
//   Out: r3 = 1 if there is one
// (name unconfirmed)
H3_REPLACE_INT(824BBDA8, armor_page_get_piece_text, {
    const uint32_t screen = ctx.r3.u32, placeHandle = ctx.r4.u32, piece = ctx.r5.u32, column = ctx.r6.u32, nameAt = ctx.r7.u32;
    GuestFrame frame(ctx, base, 80);
    const uint32_t listCount = Load32(screen + 532);
    if (int32_t(listCount) <= 0)
        return 0;
    uint32_t at = screen + 404;
    uint32_t index = 0;
    uint32_t page = screen;
    uint32_t wantedPlace = placeHandle;
    uint32_t countOfLists = listCount;
    // The list for the place
    while (true)
    {
        if (Load32(Load32(at) + 4) != wantedPlace)
        {
            const uint32_t nextIndex = index + 1;
            if (int32_t(nextIndex) >= int32_t(countOfLists))
                break;
            at = at + 4;
            index = nextIndex;
            continue;
        }
        const uint32_t list = Load32(((index + 101) << 2) + page);
        if (list == 0)
            return 0;
        // +24 of a list's functions: its first line, +28 the next one, +44 a number, +52 the name of a text
        const uint32_t firstLine = CallMethod(ctx, base, list, 24, wantedPlace);
        if (firstLine == kNone)
            return 0;
        // The piece's line in it
        for (uint32_t line = firstLine; line != kNone; line = CallMethod(ctx, base, list, 28, line))
        {
            const uint32_t functions = Load32(list);
            Store32(frame.Address(0), kNone);
            const uint32_t hasNumber = CallIndirect(ctx, base, Load32(functions + 44), list, line, names::kValue, frame.Address(0));
            if (!True(hasNumber) || Load32(frame.Address(0)) != piece)
                continue;
            // Found: ask for the text
            const uint32_t hasText = CallMethod(ctx, base, list, 52, line, column, nameAt);
            return !True(hasText) ? 0 : 1;
        }
        return 0;
    }
    return 0;
})

// Tells which place of the body and which piece of the armor are lit on the page.
//   In:  r3 screen: the page {.., +216 the lit line, .., +220 nothing can be lit, .., +404 its lists, .., +532 how many}
//        r4 placeAt: where to write the place
//        r5 lineAt: where to write the line in its list
//   Out: r3 = 1 if something is lit
// (name unconfirmed)
H3_REPLACE_INT(824BBEE8, armor_page_get_lit, {
    const uint32_t screen = ctx.r3.u32, placeAt = ctx.r4.u32, lineAt = ctx.r5.u32;
    GuestFrame frame(ctx, base, 80);
    const uint32_t placeList = Call(ctx, base, widget_find_child, screen, widgets::kList, menu::kSidebar);
    // +220: nothing can be lit
    const uint32_t litLine = Load8(screen + 220) == 0 ? Load32(screen + 216) : 0;
    if (placeList == 0 || litLine == 0)
        return 0;
    // The list with the pieces is open: what is lit there
    const uint32_t list = Call(ctx, base, widget_find_own_list, litLine);
    if (Load32(placeList + 312) != 0 && list != 0 && Load8(list + 316) != 0)
    {
        Store32(placeAt, Load32(list + 64));
        Store32(lineAt, Load32(list + 296));
        return 1;
    }
    // Otherwise the lit place, and what the player wears there
    const uint32_t data = Call(ctx, base, list_widget_get_data, placeList);
    if (data == 0)
        return 0;
    const uint32_t functions = Load32(data);
    const uint32_t dataLine = Call(ctx, base, menu_list_get_data_line, placeList);
    const uint32_t hasPlace = CallIndirect(ctx, base, Load32(functions + 52), data, dataLine, names::kName, placeAt);
    if (!True(hasPlace))
        return 0;
    const uint32_t firstController = Call(ctx, base, widget_get_first_controller, screen);
    if (firstController > 3)
        return 0;
    const uint32_t userOffset = firstController * 2512;
    const uint32_t isPresent = Call(ctx, base, user_is_present, userOffset + kConsoleUsers);
    if (!True(isPresent))
        return 0;
    const uint32_t armorPiece = Call(ctx, base, user_get_armor_piece, userOffset + kUserSettingsKept, Load32(placeAt));
    const uint32_t listCount = Load32(screen + 532);
    if (int32_t(listCount) <= 0)
        return 0;
    uint32_t countOfLists = listCount;
    uint32_t index = 0;
    uint32_t answer = 0;
    uint32_t wantedPlace = Load32(placeAt);
    uint32_t at = screen + 404;
    // The list for the place
    while (true)
    {
        // +4 of a list: the name of the place that it belongs to
        if (Load32(Load32(at) + 4) != wantedPlace)
        {
            const uint32_t nextIndex = index + 1;
            if (int32_t(nextIndex) >= int32_t(countOfLists))
                break;
            index = nextIndex;
            at = at + 4;
            continue;
        }
        const uint32_t choices = Load32(((index + 101) << 2) + screen);
        if (choices == 0)
            return 0;
        const uint32_t firstLine = CallMethod(ctx, base, choices, 24);
        if (firstLine == kNone)
            return 0;
        uint32_t answerHere = answer;
        // The piece's line in it
        for (uint32_t line = firstLine; line != kNone; line = CallMethod(ctx, base, choices, 28, line))
        {
            const uint32_t functions2 = Load32(choices);
            Store32(frame.Address(0), kNone);
            const uint32_t hasNumber = CallIndirect(ctx, base, Load32(functions2 + 44), choices, line, names::kValue,
                frame.Address(0));
            if (True(hasNumber) && Load32(frame.Address(0)) == armorPiece)
            {
                Store32(lineAt, line);
                return 1;
            }
        }
        return answerHere;
    }
    return 0;
})

// Keeps a page up to date that shows another part for each line of its list.
//   In:  r3 screen: the page {.., +216 the lit line, .., +220 nothing can be lit}
//        r4 time
// (name unconfirmed)
H3_REPLACE_INT(824BC1D0, part_page_update, {
    const uint32_t screen = ctx.r3.u32, time = ctx.r4.u32;
    GuestFrame frame(ctx, base, 32);
    if (Load8(screen + 220) == 0)
    {
        // The list that is in use
        const uint32_t line = Load32(screen + 216);
        if (line != 0)
        {
            const uint32_t list = Call(ctx, base, widget_find_own_list, line);
            if (list != 0)
            {
                const uint32_t data = Call(ctx, base, list_widget_get_data, list);
                if (data != 0)
                {
                    const uint32_t functions = Load32(data);
                    const uint32_t getNumber = Load32(functions + 52);
                    Store32(frame.Address(0), kNone);
                    const uint32_t hasNumber = CallIndirect(ctx, base, getNumber, data, 0u, menu::kDisplayGroup, frame.Address(0), 0u, 0u, 0u, kNone);
                    // Its data say which part of the page belongs to it
                    if (True(hasNumber))
                        Call(ctx, base, screen_change_shown_part, screen, 0u, Load32(frame.Address(0)));
                }
            }
        }
    }
    return Call(ctx, base, main_page_update, screen, time);
})

// Gives a part of a menu the color of the user's armor, in all its pictures with the name for that.
//   In:  r3 widget: the part
//        r4 second: only handed on
// (name unconfirmed)
H3_REPLACE_INT(824BC288, widget_color_with_armor, {
    const uint32_t widget = ctx.r3.u32, second = ctx.r4.u32;
    GuestFrame frame(ctx, base, 32);
    // Whose menu is it? Then the first color of their armor
    const uint32_t firstController = Call(ctx, base, widget_get_first_controller, widget);
    const uint32_t color = Load32(kUserColor + firstController * 2512);
    Call(ctx, base, widget_refresh_inside, widget, second);
    const uint32_t baseColorPicture = Call(ctx, base, widget_find_child, widget, widgets::kPicture, menu::kBaseColor);
    // No picture wants the color
    if (baseColorPicture == 0)
        return 0;
    for (uint32_t picture = baseColorPicture; picture != 0; picture = Call(ctx, base, widget_find_child_by_type_second_list, picture,
        widgets::kPicture))
    {
        if (Load32(picture + 64) == menu::kBaseColor)
            Call(ctx, base, widget_color_apply, picture, color, 0u);
        // The next picture beside it
    }
    return ctx.r3.u32;
})

// Gives the number at +256 of a record.
//   In:  r3 the record
//   Out: r3 = the number
// (name unconfirmed)
H3_REPLACE_INT(824BD5F8, record_get_256_bd5f8, {
    const uint32_t record = ctx.r3.u32;
    return Load32(record + 256);
})

// Something happened on the page with the colors. Left and right go to the list beside the lit one, B leaves the page, and X changes how the
// emblem is made.
//   In:  r3 the page
//        r4 the event, see interface/menu_events.h
//   Out: r3 = 1 if it was used
// (name unconfirmed)
H3_REPLACE_INT(824BC440, color_page_handle_event, {
    const uint32_t page = ctx.r3.u32, event = ctx.r4.u32;
    GuestFrame frame(ctx, base, 48);
    const uint32_t input = Load32(event + menu_events::kInput);
    if (input == menu_events::kLeft || input == menu_events::kRight)
    {
        const uint32_t part = LitPart(page), list = part != 0 ? Call(ctx, base, widget_find_own_list, part) : 0;
        if (list != 0)
        {
            // The list beside it, and in that one the line that was chosen there last
            const uint32_t other = input == menu_events::kLeft ? Call(ctx, base, widget_find_before_of_kind, list, widgets::kList)
                : Call(ctx, base, widget_find_child_by_type_second_list, list, widgets::kList);
            const uint32_t number = other != 0 ? Call(ctx, base, menu_list_get_data_line, other) : kNone;
            const uint32_t line = number != kNone ? Call(ctx, base, list_widget_find_line, other, number) : 0;
            if (line != 0)
            {
                Call(ctx, base, screen_set_lit_part, page, line, 1u, 1u);
                return 1;
            }
        }
    }
    else if (input == menu_events::kButtonPressed)
        switch (Load32(event + menu_events::kButton))
        {
        case menu_events::kB:
            Call(ctx, base, main_page_go_back, page);
            return 1;
        case menu_events::kX:
            Call(ctx, base, user_turn_emblem_switch, Load32(event + menu_events::kController));
            return 1;
        // They do nothing on this page (pressing the sticks, probably)
        case 14:
        case 15:
            return 1;
        }
    // Everything else: as on each page of the main menu
    return Call(ctx, base, main_page_handle_event, page, event);
})

// Tells whether a line is the lit one of its list.
//   In:  r3 line: the line's part
//        r4 to r9: only handed on
//   Out: r3 = 1 if it is
// (name unconfirmed)
H3_REPLACE_INT(824BC628, line_is_lit, {
    const uint32_t line = ctx.r3.u32, second = ctx.r4.u32, third = ctx.r5.u32, fourth = ctx.r6.u32, fifth = ctx.r7.u32, sixth = ctx.r8.u32;
    const uint32_t seventh = ctx.r9.u32;
    GuestFrame frame(ctx, base, 16);
    const uint32_t list = Call(ctx, base, widget_find_own_list, line);
    // +128 of a line's functions: which line of the data it shows
    const uint32_t getNumber = Load32(Load32(line) + 128);
    // +296 of a list: which line of the data is lit
    const uint32_t litNumber = Load32(list + 296);
    const uint32_t lineNumber = CallIndirect(ctx, base, getNumber, line, second, third, fourth, fifth, sixth, seventh, getNumber);
    return ((lineNumber - litNumber) == 0 ? 1u : 0u);
})

// Makes the six pieces of text that the page with the colors fills in: the name of each chosen color.
//   In:  r3 screen: the page
// (name unconfirmed)
H3_REPLACE_INT(824BC680, color_page_make_fill_ins, {
    constexpr uint32_t kColorArmor1Word = 0x820528FC, kColorArmor2Word = 0x82052918, kColorArmor3Word = 0x82052934, kColorEmblem1Word = 0x82052950,
        kColorEmblem2Word = 0x82052970,
        kColorEmblem3Word = 0x82052990, kColorPageFillName1 = 0x824BD3F0, kColorPageFillName2 = 0x824BD400, kColorPageFillName3 = 0x824BD410,
        kColorPageFillName4 = 0x824BD420, kColorPageFillName5 = 0x824BD430, kColorPageFillName6 = 0x824BD440;
    const uint32_t screen = ctx.r3.u32;
    GuestFrame frame(ctx, base, 32);
    Call(ctx, base, screen_open, screen);
    AddFillIn(ctx, base, screen, kColorArmor1Word, kColorPageFillName1);
    // The second color, and so on
    AddFillIn(ctx, base, screen, kColorArmor2Word, kColorPageFillName2);
    // Each of the six has a function of its own (kColorPageFillName1 and so on)
    AddFillIn(ctx, base, screen, kColorArmor3Word, kColorPageFillName3);
    // The colors of the emblem
    AddFillIn(ctx, base, screen, kColorEmblem1Word, kColorPageFillName4);
    AddFillIn(ctx, base, screen, kColorEmblem2Word, kColorPageFillName5);
    return AddFillIn(ctx, base, screen, kColorEmblem3Word, kColorPageFillName6);
})

// Opens the page with the colors.
//   In:  r3 screen: the page
// (name unconfirmed)
H3_REPLACE_INT(824BC898, color_page_open, {
    const uint32_t screen = ctx.r3.u32;
    GuestFrame frame(ctx, base, 16);
    // Each list first lights the color that the player has now
    Call(ctx, base, color_page_lists_to_user, screen);
    return Call(ctx, base, screen_open_with_script, screen);
})

// Keeps the page with the colors up to date.
//   In:  r3 screen: the page
//        r4 time
// (name unconfirmed)
H3_REPLACE_INT(824BC8D0, color_page_update, {
    const uint32_t screen = ctx.r3.u32, time = ctx.r4.u32;
    GuestFrame frame(ctx, base, 32);
    Call(ctx, base, color_page_update_lists, screen);
    Call(ctx, base, color_page_show_choice, screen);
    return Call(ctx, base, main_page_update, screen, time);
})

// Shows the list of colors that belongs to the lit line of the page: the first list has the places of the armor and the emblem that have a
// color, and each of them has a list of colors and a sign with help beside it, all with the same name.
//   In:  r3 the page
//   Out: r3 = a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(824BCF28, color_page_update_lists, {
    constexpr uint32_t kIsMoving = 60, kName = 64, kHelpText = 1;
    const uint32_t page = ctx.r3.u32;
    GuestFrame frame(ctx, base, 96);
    const uint32_t placeList = Call(ctx, base, widget_find_child, page, widgets::kList, menu::kGroupSelector);
    // The list that is in use, and the lit line in it
    const uint32_t litPart = LitPart(page), litList = litPart != 0 ? Call(ctx, base, widget_find_own_list, litPart) : 0;
    const uint32_t litPart2 = LitPart(page), litLine = litPart2 != 0 ? Call(ctx, base, widget_find_list, litPart2) : 0;
    const uint32_t frameOfColors = Call(ctx, base, widget_find_child, page, widgets::kGroup, menu::kColorSwatchFocus);
    if (placeList == 0 || litList == 0 || litLine == 0 || frameOfColors == 0)
        return frameOfColors;
    CallMethod(ctx, base, placeList, kSetLit, 1u);
    Call(ctx, base, widget_set_visible, frameOfColors, True(CallMethod(ctx, base, placeList, kIsMoving)) ? 0u : 1u);
    // Is a place chosen now, or the color for one?
    const bool choosesPlace = litList == placeList;
    for (uint32_t line = Call(ctx, base, widget_find_child_by_type, placeList, widgets::kLine); line != 0;
        line = Call(ctx, base, widget_get_next_line, line, 1u))
    {
        const uint32_t sign = Call(ctx, base, widget_find_child, page, widgets::kGroup, Load32(line + kName));
        const uint32_t colorList = Call(ctx, base, widget_find_child, page, widgets::kList, Load32(line + kName));
        const bool choosesItsColor = !choosesPlace && Load32(litList + kName) == Load32(line + kName);
        if (choosesPlace ? litLine != line : !choosesItsColor)
            CallMethod(ctx, base, line, kSetLit, 0u);
        Call(ctx, base, screen_change_shown_part, page, kHelpText, choosesPlace ? menu::kASelectBDone : menu::kAConfirmBCancel);
        if (colorList == 0 || sign == 0)
            continue;
        // Only the sign of the lit place is seen, with the help for what is chosen now
        const uint32_t number = CallMethod(ctx, base, line, kGetNumberOfLine);
        const bool isLit = Call(ctx, base, menu_list_get_data_line, placeList) == number;
        Call(ctx, base, widget_set_visible, sign, isLit ? 1u : 0u);
        if (const uint32_t text = Call(ctx, base, widget_find_child, sign, widgets::kText, menu::kInstructionsChooseColor); text != 0)
            Call(ctx, base, widget_set_visible, text, isLit && choosesPlace ? 1u : 0u);
        if (const uint32_t text = Call(ctx, base, widget_find_child, sign, widgets::kText, menu::kInstructionsSetColor); text != 0)
            Call(ctx, base, widget_set_visible, text, isLit && !choosesPlace ? 1u : 0u);
        CallMethod(ctx, base, colorList, kSetLit, choosesItsColor ? 1u : 0u);
    }
    return 0;
})

// Makes a button for the page with the colors.
//   In:  r4 definition: how the designers describe the part: {.., +4 its name}
//   Out: r3 = the part, or 0 when there is no memory
// (name unconfirmed)
H3_REPLACE_INT(824BD348, color_page_make_part, {
    constexpr uint32_t kColorButtonFunctions = 0x82052A80;
    const uint32_t definition = ctx.r4.u32;
    GuestFrame frame(ctx, base, 16);
    if (Load32(definition + 4) == menu::kColorSwatchFocus)
    {
        // Take memory for it; without memory it is left out
        const uint32_t memory = Call(ctx, base, menu_memory_allocate, 264u);
        if (memory == 0)
            return 0;
        Call(ctx, base, button_widget_initialize, memory);
        // The picture of the lit color has functions of its own
        Store32(memory, kColorButtonFunctions);
        return memory;
    }
    const uint32_t memory2 = Call(ctx, base, menu_memory_allocate, 264u);
    if (memory2 != 0)
        return Call(ctx, base, button_widget_initialize, memory2);
    return 0;
})

// Writes the name of the first color.
//   In:  r3 screen: the page
//        r4 text: where to write
//        r5 size: how many letters fit
//   Out: r3 = 1 if there is something to write
// (name unconfirmed)
H3_REPLACE_INT(824BD3F0, color_page_fill_name_1, {
    const uint32_t screen = ctx.r3.u32, text = ctx.r4.u32, size = ctx.r5.u32;
    return Call(ctx, base, color_page_fill_name, screen, text, size, menu::kColorArmor1);
})

// Writes the name of the second color.
//   In:  r3 screen: the page
//        r4 text: where to write
//        r5 size: how many letters fit
//   Out: r3 = 1 if there is something to write
// (name unconfirmed)
H3_REPLACE_INT(824BD400, color_page_fill_name_2, {
    const uint32_t screen = ctx.r3.u32, text = ctx.r4.u32, size = ctx.r5.u32;
    return Call(ctx, base, color_page_fill_name, screen, text, size, menu::kColorArmor2);
})

// Writes the name of the third color.
//   In:  r3 screen: the page
//        r4 text: where to write
//        r5 size: how many letters fit
//   Out: r3 = 1 if there is something to write
// (name unconfirmed)
H3_REPLACE_INT(824BD410, color_page_fill_name_3, {
    const uint32_t screen = ctx.r3.u32, text = ctx.r4.u32, size = ctx.r5.u32;
    return Call(ctx, base, color_page_fill_name, screen, text, size, menu::kColorArmor3);
})

// Writes the name of the fourth color.
//   In:  r3 screen: the page
//        r4 text: where to write
//        r5 size: how many letters fit
//   Out: r3 = 1 if there is something to write
// (name unconfirmed)
H3_REPLACE_INT(824BD420, color_page_fill_name_4, {
    const uint32_t screen = ctx.r3.u32, text = ctx.r4.u32, size = ctx.r5.u32;
    return Call(ctx, base, color_page_fill_name, screen, text, size, menu::kColorEmblem1);
})

// Writes the name of the fifth color.
//   In:  r3 screen: the page
//        r4 text: where to write
//        r5 size: how many letters fit
//   Out: r3 = 1 if there is something to write
// (name unconfirmed)
H3_REPLACE_INT(824BD430, color_page_fill_name_5, {
    const uint32_t screen = ctx.r3.u32, text = ctx.r4.u32, size = ctx.r5.u32;
    return Call(ctx, base, color_page_fill_name, screen, text, size, menu::kColorEmblem2);
})

// Writes the name of the sixth color.
//   In:  r3 screen: the page
//        r4 text: where to write
//        r5 size: how many letters fit
//   Out: r3 = 1 if there is something to write
// (name unconfirmed)
H3_REPLACE_INT(824BD440, color_page_fill_name_6, {
    const uint32_t screen = ctx.r3.u32, text = ctx.r4.u32, size = ctx.r5.u32;
    return Call(ctx, base, color_page_fill_name, screen, text, size, menu::kColorEmblem3);
})

// Writes the name of the color that is lit in one of the lists.
//   In:  r3 screen: the page {.., +404 its lists, .., +532 how many}
//        r4 text: where to write
//        r5 size: how many letters fit
//        r6 listName: the list's name
//   Out: r3 = 1 if there is something to write
// (name unconfirmed)
H3_REPLACE_INT(824BD450, color_page_fill_name, {
    const uint32_t screen = ctx.r3.u32, text = ctx.r4.u32, size = ctx.r5.u32, listName = ctx.r6.u32;
    GuestFrame frame(ctx, base, 2144);
    const uint32_t list = Call(ctx, base, widget_find_child, screen, widgets::kList, listName);
    if (list == 0)
        return 0;
    const uint32_t listCount = Load32(screen + 532);
    // +296: the lit line; here it is the number of the color
    const uint32_t color = Load32(list + 296);
    // The list with all colors
    const uint32_t colors = FindList(screen, menu::kColors);
    if (color == kNone || colors == 0)
        return 0;
    // +24 of a list's functions: its first line, +28 the next one, +44 a number, +52 the name of a text
    const uint32_t firstLine = CallMethod(ctx, base, colors, 24, 0u, 0u, listName, 0u, 0u, listCount);
    if (firstLine == kNone)
        return 0;
    // The color's line in it
    for (uint32_t line = firstLine; line != kNone; line = CallMethod(ctx, base, colors, 28, line))
    {
        const uint32_t functions = Load32(colors);
        Store32(frame.Address(0), kNone);
        const uint32_t hasNumber = CallIndirect(ctx, base, Load32(functions + 44), colors, line, menu::kColorIndex, frame.Address(0));
        if (!True(hasNumber) || Load32(frame.Address(0)) != color)
            continue;
        const uint32_t hasName = CallMethod(ctx, base, colors, 52, line, names::kName, frame.Address(4));
        // The name of its text, and then the text
        if (!True(hasName))
            continue;
        const uint32_t functions2 = Load32(screen);
        const uint32_t textName = Load32(frame.Address(4));
        Store16(frame.Address(16), 0);
        const uint32_t hasText = CallIndirect(ctx, base, Load32(functions2 + 124), screen, textName, frame.Address(16));
        if (!True(hasText))
            continue;
        const uint32_t mostLetters = size > 1024 ? 1024 : size;
        Call(ctx, base, ustrncpy, text, frame.Address(16), mostLetters);
        return 1;
    }
    return 0;
})

// Gives the names of the texts that say how four of the player's settings are now.
//   In:  r3 list: the list {.., +8 the designers' list, +12 the player's settings, +16 the screen}
//        r4 line: which line
//        r5 column: which column; names::kValue and names::kDescription are what this list adds
//        r6 numberAt: where to put it
//   Out: r3 = 1 if there is one
// (name unconfirmed)
H3_REPLACE_INT(824BD600, voice_list_get_text_name, {
    const uint32_t list = ctx.r3.u32, line = ctx.r4.u32, column = ctx.r5.u32, numberAt = ctx.r6.u32;
    GuestFrame frame(ctx, base, 80);
    if (line == kNone)
    {
        const uint32_t sourceC = Load32(list + 8);
        // Other columns: ask the ordinary data.
        return CallMethod(ctx, base, sourceC, 52, line, column, numberAt);
    }
    if (column != names::kValue && column != names::kDescription)
    {
        const uint32_t source = Load32(list + 8);
        return CallMethod(ctx, base, source, 52, line, column, numberAt);
    }
    // Which setting stands in this line?
    const uint32_t sourceB = Load32(list + 8);
    Store32(frame.Address(0), kNone);
    const uint32_t hasSetting = CallMethod(ctx, base, sourceB, 52, line, names::kName, frame.Address(0));
    if (!True(hasSetting))
        return 0;
    const uint32_t screen = Load32(list + 16);
    const uint32_t listCount = Load32(screen + 532);
    if (int32_t(listCount) <= 0)
        return 0;
    uint32_t at = screen + 404;
    uint32_t index = 0;
    uint32_t noAnswer = 0;
    uint32_t self = list;
    uint32_t setting = Load32(frame.Address(0));
    uint32_t page = screen;
    uint32_t countOfLists = listCount;
    // Each setting has a list with its choices: look for it
    while (true)
    {
        if (Load32(Load32(at) + 4) != setting)
        {
            const uint32_t nextIndex = index + 1;
            if (int32_t(nextIndex) >= int32_t(countOfLists))
                break;
            at = at + 4;
            index = nextIndex;
            continue;
        }
        const uint32_t choices = Load32(((index + 101) << 2) + page);
        if (choices == 0)
            return 0;
        uint32_t now = 0;
        // How it is now: near voices, voices while searching for a match, who is not heard, and the setting of the console's guide
        switch (setting)
        {
        case menu::kVoiceProximity:
            now = Load32(Load32(self + 12) + 256);
            break;
        case menu::kVoiceMatchmaking:
            now = Load32(Load32(self + 12) + 260);
            break;
        case menu::kVoiceMute:
            now = Load32(Load32(self + 12) + 252);
            break;
        case 0x101EF:
        {
            // (The last one: 0 means that it isn't set)
            const uint32_t settings = Load32(self + 12);
            if (Load8(settings + 272) == 0)
                now = Load32(settings + 268) + 1;
            break;
        }
        default:
            now = kNone;
            break;
        }
        const uint32_t firstChoice = CallMethod(ctx, base, choices, 24);
        if (firstChoice == kNone)
            return 0;
        uint32_t answerHere = noAnswer;
        // (+24 is the first line, +28 the next one, +44 the number in it, +52 the name of its text)
        // Look for that choice
        for (uint32_t choice = firstChoice; choice != kNone; choice = CallMethod(ctx, base, choices, 28, choice))
        {
            const uint32_t functions = Load32(choices);
            Store32(frame.Address(4), kNone);
            const uint32_t hasNumber = CallIndirect(ctx, base, Load32(functions + 44), choices, choice, names::kValue,
                frame.Address(4));
            if (!True(hasNumber) || Load32(frame.Address(4)) != now)
                continue;
            Store32(frame.Address(8), kNone);
            // The value is written with the name of the choice, the description with its description
            const uint32_t columnB = column != names::kValue ? names::kDescription : names::kName;
            const uint32_t hasName = CallMethod(ctx, base, choices, 52, choice, columnB, frame.Address(8));
            if (!True(hasName))
                return answerHere;
            Store32(numberAt, Load32(frame.Address(8)));
            return 1;
        }
        return answerHere;
    }
    return 0;
})

// Makes the piece of text that the page of the voices fills in (the page where the player chooses who is heard).
//   In:  r3 screen: the page
// (name unconfirmed)
H3_REPLACE_INT(824BD850, voice_page_make_fill_in, {
    constexpr uint32_t kVoiceSettingDescriptionWord = 0x82052B08, kVoicePageGetHelpText = 0x824BDD80;
    const uint32_t screen = ctx.r3.u32;
    GuestFrame frame(ctx, base, 16);
    Call(ctx, base, screen_open, screen);
    return AddFillIn(ctx, base, screen, kVoiceSettingDescriptionWord, kVoicePageGetHelpText);
})

// Makes the list with the four settings of the voices for the user.
//   In:  r3 screen: the page {.., +404 its lists, .., +532 how many}
// (name unconfirmed)
H3_REPLACE_INT(824BD8D8, voice_page_make_list, {
    constexpr uint32_t kVoiceListFunctions = 0x82052C10, kVoiceListBegin = 0x82052C7C;
    const uint32_t screen = ctx.r3.u32;
    GuestFrame frame(ctx, base, 64);
    Call(ctx, base, screen_make_lists, screen);
    const uint32_t firstController = Call(ctx, base, widget_get_first_controller, screen);
    if (firstController > 3)
        return firstController;
    const uint32_t userOffset = firstController * 2512;
    const uint32_t isPresent = Call(ctx, base, user_is_present, userOffset + kConsoleUsers);
    if (!True(isPresent))
        return isPresent;
    Store32(frame.Address(0), kNone);
    // The designers' list with the settings
    const uint32_t childByKey = Call(ctx, base, ui_find_child_by_key, screen, menu::kSidebarItems, frame.Address(0));
    if (childByKey == 0)
        return 0;
    // Take memory for it; without memory it is left out
    const uint32_t list = Call(ctx, base, menu_memory_allocate, 20u);
    if (list == 0)
        return 0;
    // {functions, +4 name, +8 the designers' list, +12 the player's settings, +16 the page}
    Store32(list + 8, childByKey);
    Store32(list + 16, screen);
    Store32(list, kVoiceListFunctions);
    Store32(list + 4, 0);
    Store32(list + 12, userOffset + kUserSettingsKept);
    const uint32_t isMade = CallIndirect(ctx, base, Load32(kVoiceListBegin), list);
    return KeepList(ctx, base, screen, list, isMade);
})

// Keeps the page of the voices up to date: two texts that depend on its settings.
//   In:  r3 screen: the page
//        r4 time
// (name unconfirmed)
H3_REPLACE_INT(824BD9F0, voice_page_update, {
    constexpr uint32_t kUserVoiceMute = 0x831402EC, kUserVoiceProximity = 0x831402F0, kUserGuideVoice = 0x831402FC,
        kUserGuideVoiceIsUnset = 0x83140300;
    const uint32_t screen = ctx.r3.u32, time = ctx.r4.u32;
    GuestFrame frame(ctx, base, 32);
    Call(ctx, base, main_page_update, screen, time);
    // The console's guide has a setting for voices, too. Two texts warn when it and the settings here don't fit
    const uint32_t firstController = Call(ctx, base, widget_get_first_controller, screen);
    uint32_t showsFirst = 1;
    const uint32_t userOffset = firstController * 2512;
    if (Load8(kUserGuideVoiceIsUnset + userOffset) == 0 || Load32(kUserVoiceMute + userOffset) != 0)
        showsFirst = 0;
    const uint32_t guideVoice = Load32(kUserGuideVoice + userOffset);
    uint32_t canShowSecond = 0;
    if (guideVoice == 2)
        canShowSecond = 1;
    else if (guideVoice == 1 && Load32(kUserVoiceProximity + userOffset) == 1)
        canShowSecond = 1;
    // Show or hide the two texts; the first one is more important
    ShowPart(ctx, base, screen, widgets::kText, menu::kVoiceGuideMismatchMuted, uint32_t(uint8_t(showsFirst)));
    // At most one of them is shown
    const uint32_t showsSecond = True(showsFirst) || !True(canShowSecond) ? 0u : 1u;
    const uint32_t proximityText = Call(ctx, base, widget_find_child, screen, widgets::kText, menu::kVoiceGuideMismatchProximity);
    uint32_t answer = proximityText;
    if (proximityText != 0)
        return Call(ctx, base, widget_set_visible, proximityText, showsSecond);
    return answer;
})

// Something happened on the page with the settings of the voices. With A on a choice it counts from now on.
//   In:  r3 the page
//        r4 the event, see interface/menu_events.h
//   Out: r3 = 1 if it was used
// (name unconfirmed)
H3_REPLACE_INT(824BDAE8, voice_page_handle_event, {
    constexpr uint32_t kVoiceGuide = 0x101EF;  // voice_guide
    const uint32_t page = ctx.r3.u32, event = ctx.r4.u32;
    GuestFrame frame(ctx, base, 96);
    const uint32_t choiceAt = frame.Address(0);
    // The lit line, its list, and what the list shows
    const uint32_t line = LitLine(page), list = line != 0 ? Call(ctx, base, widget_find_own_list, line) : 0;
    const uint32_t data = list != 0 ? Call(ctx, base, list_widget_get_data, list) : 0;
    const uint32_t user = Load32(event + menu_events::kController);
    if (user >= kUserCount || !True(Call(ctx, base, user_is_present, kConsoleUsers + user * kUserSize)) || data == 0
        || !IsPressed(event, menu_events::kA))
        return Call(ctx, base, main_page_handle_event, page, event);
    Store32(choiceAt, kNone);
    if (!True(CallMethod(ctx, base, data, kGetNumber, Call(ctx, base, menu_list_get_data_line, list), names::kValue, choiceAt)))
        return Call(ctx, base, main_page_handle_event, page, event);
    // Set it
    const uint32_t settings = kUserSettingsKept + user * kUserSize, choice = Load32(choiceAt), setting = Load32(list + 64);
    if (setting == kVoiceGuide)
        // This one can only be set in the console's own menu: say so
        Call(ctx, base, player_message_show, kPlayerMessages, alerts::kSettingsCommunicationGoToXboxGuide, 0u, 0u,
            Load32(event + menu_events::kController), 0u, 1u);
    else if (int32_t(choice) >= 0)
        switch (setting)
        {
        case menu::kVoiceProximity:
            // Are the voices of others only heard close by?
            Call(ctx, base, user_settings_set_voice_proximity, settings, choice, 1u);
            break;
        case menu::kVoiceMatchmaking:
            // Are others heard in matchmaking?
            Call(ctx, base, user_settings_set_voice_matchmaking, settings, choice, 1u);
            break;
        case menu::kVoiceMute:
            // Who isn't heard
            Call(ctx, base, user_settings_set_voice_mute, settings, choice, 1u);
            break;
        }
    // The line shows it
    CallMethod(ctx, base, line, kRefresh);
    return 1;
})

// Lights the choice in a list that fits the setting as it is now.
//   In:  r3 screen: the page
//        r4 list: the list on the screen
// (name unconfirmed)
H3_REPLACE_INT(824BDCE8, voice_page_light_choice, {
    constexpr uint32_t kUserVoiceMute = 0x831402EC, kUserVoiceProximity = 0x831402F0, kUserVoiceMatchmaking = 0x831402F4;
    const uint32_t screen = ctx.r3.u32, list = ctx.r4.u32;
    GuestFrame frame(ctx, base, 32);
    const uint32_t firstController = Call(ctx, base, widget_get_first_controller, screen);
    uint32_t answer = 0;
    // Only for a user who is there
    if (firstController > 3)
        return firstController;
    const uint32_t userOffset = firstController * 2512;
    const uint32_t isPresent = Call(ctx, base, user_is_present, userOffset + kConsoleUsers);
    if (!True(isPresent))
        return isPresent;
    // The list has the name of the setting that it belongs to
    const uint32_t setting = Load32(list + 64);
    // The list for the first setting: light the choice that counts now.
    if (setting == menu::kVoiceProximity)
    {
        const uint32_t choice2 = Load32(kUserVoiceProximity + userOffset);
        answer = isPresent;
        if (choice2 != kNone)
            return Call(ctx, base, list_widget_choose_by_number, list, names::kValue, choice2, 0u);
    }
    else if (setting == menu::kVoiceMatchmaking)
    {
        // Voices while searching for a match
        const uint32_t choice3 = Load32(kUserVoiceMatchmaking + userOffset);
        answer = isPresent;
        if (choice3 != kNone)
            return Call(ctx, base, list_widget_choose_by_number, list, names::kValue, choice3, 0u);
    }
    else
    {
        // Who isn't heard
        answer = isPresent;
        if (setting == menu::kVoiceMute)
        {
            const uint32_t choice1 = Load32(kUserVoiceMute + userOffset);
            if (choice1 != kNone)
                return Call(ctx, base, list_widget_choose_by_number, list, names::kValue, choice1, 0u);
        }
    }
    return answer;
})

// Gives the names of the texts that say how the player's five settings for the camera of films are now.
//   In:  r3 list: {.., +8 the designers' list, +12 the player's settings, +16 the screen}
//        r4 line: which line
//        r5 column: which column; names::kValue and names::kDescription are what this list adds
//        r6 numberAt: where to put it
//   Out: r3 = 1 if there is one
// (name unconfirmed)
H3_REPLACE_INT(824BDFC0, film_camera_list_get_text_name, {
    // Functions of a list of data; the lists of a screen; the first of the five settings, 4 bytes each
    constexpr uint32_t kGetNumber = 44, kGetName = 52, kFirst = 24, kNext = 28;
    constexpr uint32_t kLists = 404, kListCount = 532, kFirstSetting = 32, kSettings = 5;
    const uint32_t list = ctx.r3.u32, line = ctx.r4.u32, column = ctx.r5.u32, numberAt = ctx.r6.u32, source = Load32(list + 8);
    GuestFrame frame(ctx, base, 80);
    const uint32_t found = frame.Address(0), number = frame.Address(4), name = frame.Address(8);
    // Other columns: ask the designers' list
    if (line == kNone || (column != names::kValue && column != names::kDescription))
        return CallMethod(ctx, base, source, kGetName, line, column, numberAt);
    // Which setting stands in this line? Each setting has a list with its choices, which has the same name
    Store32(found, kNone);
    if (!True(CallMethod(ctx, base, source, kGetName, line, names::kName, found)))
        return 1;
    const uint32_t setting = Load32(found), screen = Load32(list + 16);
    uint32_t choices = 0;
    for (int32_t i = 0; i < int32_t(Load32(screen + kListCount)); ++i)
        if (const uint32_t each = Load32(screen + kLists + uint32_t(i) * 4); Load32(each + 4) == setting)
        {
            choices = each;
            break;
        }
    if (choices == 0)
        return 1;
    // How is it now? The names follow each other as the settings do: which side is left, panning, how fast it looks around, how fast it flies,
    // its thrust
    const uint32_t which = setting - menu::kCameraHorizontalInversion;
    const uint32_t now = which < kSettings ? Load32(Load32(list + 12) + kFirstSetting + which * 4) : kNone;
    // Look for the choice that counts now
    for (uint32_t choice = CallMethod(ctx, base, choices, kFirst); choice != kNone; choice = CallMethod(ctx, base, choices, kNext, choice))
    {
        Store32(number, kNone);
        if (!True(CallMethod(ctx, base, choices, kGetNumber, choice, names::kValue, number)) || Load32(number) != now)
            continue;
        // The value is written with the name of the choice, the description with its description
        Store32(name, kNone);
        if (True(CallMethod(ctx, base, choices, kGetName, choice, column == names::kValue ? names::kName : names::kDescription, name)))
            Store32(numberAt, Load32(name));
        return 1;
    }
    return 1;
})

// Makes the piece of text that the page of the film camera fills in (the page where the player sets how the camera in a film moves).
//   In:  r3 screen: the page
// (name unconfirmed)
H3_REPLACE_INT(824BE1F8, film_camera_page_make_fill_in, {
    constexpr uint32_t kCameraSettingDescriptionWord = 0x82052C80, kFilmCameraPageGetHelpText = 0x824BE670;
    const uint32_t screen = ctx.r3.u32;
    GuestFrame frame(ctx, base, 16);
    Call(ctx, base, screen_open, screen);
    return AddFillIn(ctx, base, screen, kCameraSettingDescriptionWord, kFilmCameraPageGetHelpText);
})

// Makes the list with the five settings of the film camera for the user.
//   In:  r3 screen: the page {.., +404 its lists, .., +532 how many}
// (name unconfirmed)
H3_REPLACE_INT(824BE280, film_camera_page_make_list, {
    constexpr uint32_t kFilmCameraListFunctions = 0x82052D88, kFilmCameraListBegin = 0x82052DF4;
    const uint32_t screen = ctx.r3.u32;
    GuestFrame frame(ctx, base, 64);
    Call(ctx, base, screen_make_lists, screen);
    const uint32_t firstController = Call(ctx, base, widget_get_first_controller, screen);
    if (firstController > 3)
        return firstController;
    const uint32_t userOffset = firstController * 2512;
    const uint32_t isPresent = Call(ctx, base, user_is_present, userOffset + kConsoleUsers);
    if (!True(isPresent))
        return isPresent;
    Store32(frame.Address(0), kNone);
    // The designers' list with the settings
    const uint32_t childByKey = Call(ctx, base, ui_find_child_by_key, screen, menu::kSidebarItems, frame.Address(0));
    if (childByKey == 0)
        return 0;
    // Take memory for it; without memory it is left out
    const uint32_t list = Call(ctx, base, menu_memory_allocate, 20u);
    if (list == 0)
        return 0;
    // {functions, +4 name, +8 the designers' list, +12 the player's settings, +16 the page}
    Store32(list + 8, childByKey);
    Store32(list + 16, screen);
    Store32(list, kFilmCameraListFunctions);
    Store32(list + 4, 0);
    Store32(list + 12, userOffset + kUserSettingsKept);
    const uint32_t isMade = CallIndirect(ctx, base, Load32(kFilmCameraListBegin), list);
    return KeepList(ctx, base, screen, list, isMade);
})

// Something happened on the page with the settings of the camera in films. With A on a choice it counts from now on.
//   In:  r3 the page
//        r4 the event, see interface/menu_events.h
//   Out: r3 = 1 if it was used
// (name unconfirmed)
H3_REPLACE_INT(824BE398, film_camera_page_handle_event, {
    constexpr uint32_t kCameraThrust = 0x101F9;  // camera_thrust
    const uint32_t page = ctx.r3.u32, event = ctx.r4.u32;
    GuestFrame frame(ctx, base, 96);
    const uint32_t choiceAt = frame.Address(0);
    // The lit line, its list, and what the list shows
    const uint32_t line = LitLine(page), list = line != 0 ? Call(ctx, base, widget_find_own_list, line) : 0;
    const uint32_t data = list != 0 ? Call(ctx, base, list_widget_get_data, list) : 0;
    const uint32_t user = Load32(event + menu_events::kController);
    if (user >= kUserCount || !True(Call(ctx, base, user_is_present, kConsoleUsers + user * kUserSize)) || data == 0
        || !IsPressed(event, menu_events::kA))
        return Call(ctx, base, main_page_handle_event, page, event);
    Store32(choiceAt, kNone);
    if (!True(CallMethod(ctx, base, data, kGetNumber, Call(ctx, base, menu_list_get_data_line, list), names::kValue, choiceAt)))
        return Call(ctx, base, main_page_handle_event, page, event);
    // Set it
    const uint32_t settings = kUserSettingsKept + user * kUserSize, choice = Load32(choiceAt);
    if (int32_t(choice) >= 0)
        switch (Load32(list + 64))
        {
        case menu::kCameraHorizontalInversion:
            // Left and right swapped?
            Call(ctx, base, user_settings_set_camera_horizontal_inversion, settings, choice, 1u);
            break;
        case menu::kCameraPanning:
            // Which way the camera moves
            Call(ctx, base, user_settings_set_camera_panning, settings, choice, 1u);
            break;
        case menu::kCameraLookSensitivity:
            // How fast it turns
            Call(ctx, base, user_settings_set_camera_look_sensitivity, settings, choice, 1u);
            break;
        case menu::kCameraSpeed:
            // How fast it flies
            Call(ctx, base, user_settings_set_camera_speed, settings, choice, 1u);
            break;
        case kCameraThrust:
            // How it gains speed
            Call(ctx, base, user_settings_set_camera_thrust, settings, choice, 1u);
            break;
        }
    // The line shows it
    CallMethod(ctx, base, line, kRefresh);
    return 1;
})

// Lights the choice in a list that fits one of the five settings for the camera of films as it is now.
//   In:  r3 screen: the page
//        r4 list: the list on the screen, with the name of the setting that it belongs to: {.., +64 the name, ..}
//   Out: r3 = a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(824BE5A8, film_camera_page_light_choice, {
    // A user at this console: {.., +40 the first of the five settings, 4 bytes each, ..}
    constexpr uint32_t kUserSize = 2512, kFirstSetting = 40, kSettings = 5;
    const uint32_t screen = ctx.r3.u32, list = ctx.r4.u32;
    GuestFrame frame(ctx, base, 32);
    const uint32_t controller = Call(ctx, base, widget_get_first_controller, screen);
    if (controller > 3)
        return controller;
    // Only for a user who is there
    const uint32_t user = kConsoleUsers + controller * kUserSize, isPresent = Call(ctx, base, user_is_present, user);
    if (!True(isPresent))
        return isPresent;
    // The names of the settings follow each other as the settings do
    const uint32_t which = Load32(list + 64) - menu::kCameraHorizontalInversion;
    const uint32_t now = which < kSettings ? Load32(user + kFirstSetting + which * 4) : kNone;
    // Look for the line with this choice, and light it
    return now != kNone ? Call(ctx, base, list_widget_choose_by_number, list, names::kValue, now, 0u) : isPresent;
})

// Gives the names of the texts that say how the two settings of the picture are now.
//   In:  r3 list: the list {.., +8 the designers' list, .., +16 the screen}
//        r4 line: which line
//        r5 column: which column; names::kValue and names::kDescription are what this list adds
//        r6 numberAt: where to put it
//   Out: r3 = 1 if there is one
// (name unconfirmed)
H3_REPLACE_INT(824BE958, display_list_get_text_name, {
    const uint32_t list = ctx.r3.u32, line = ctx.r4.u32, column = ctx.r5.u32, numberAt = ctx.r6.u32;
    GuestFrame frame(ctx, base, 80);
    if (line != kNone && (column == names::kValue || column == names::kDescription))
    {
        // Which setting stands in this line?
        const uint32_t source = Load32(list + 8);
        Store32(frame.Address(0), kNone);
        const uint32_t hasSetting = CallMethod(ctx, base, source, 52, line, names::kName, frame.Address(0));
        if (!True(hasSetting))
            return 1;
        const uint32_t screen = Load32(list + 16);
        const uint32_t listCount = Load32(screen + 532);
        if (int32_t(listCount) <= 0)
            return 1;
        uint32_t at = screen + 404;
        uint32_t index = 0;
        uint32_t setting = Load32(frame.Address(0));
        uint32_t page = screen;
        uint32_t countOfLists = listCount;
        // Each setting has a list with its choices: look for it
        while (true)
        {
            if (Load32(Load32(at) + 4) != setting)
            {
                const uint32_t nextIndex = index + 1;
                if (int32_t(nextIndex) >= int32_t(countOfLists))
                    break;
                at = at + 4;
                index = nextIndex;
                continue;
            }
            const uint32_t choices = Load32(((index + 101) << 2) + page);
            if (choices == 0)
                return 1;
            uint32_t now = 0;
            const uint32_t whichSetting = setting - menu::kDisplaySubtitles;
            // How it is now: subtitles or brightness
            if (whichSetting == 0)
                now = Call(ctx, base, stored_settings_get_subtitles);
            else
            {
                now = kNone;
                if (whichSetting == 1)
                    now = Call(ctx, base, stored_settings_get_brightness);
            }
            const uint32_t firstChoice = CallMethod(ctx, base, choices, 24);
            if (firstChoice == kNone)
                return 1;
            // (+24 is the first line, +28 the next one, +44 the number in it, +52 the name of its text)
            // Look for the choice that counts now
            for (uint32_t choice = firstChoice; choice != kNone; choice = CallMethod(ctx, base, choices, 28, choice))
            {
                const uint32_t functions = Load32(choices);
                Store32(frame.Address(4), kNone);
                const uint32_t hasNumber = CallIndirect(ctx, base, Load32(functions + 44), choices, choice, names::kValue,
                    frame.Address(4));
                if (!True(hasNumber) || Load32(frame.Address(4)) != now)
                    continue;
                Store32(frame.Address(8), kNone);
                // The value is written with the name of the choice, the description with its description
                const uint32_t columnB = column != names::kValue ? names::kDescription : names::kName;
                const uint32_t hasName = CallMethod(ctx, base, choices, 52, choice, columnB, frame.Address(8));
                if (True(hasName))
                    Store32(numberAt, Load32(frame.Address(8)));
                return 1;
            }
            return 1;
        }
        return 1;
    }
    // Other columns: ask the designers' list
    const uint32_t sourceB = Load32(list + 8);
    return CallMethod(ctx, base, sourceB, 52, line, column, numberAt);
})

// Makes the piece of text that the page with the settings of the picture fills in.
//   In:  r3 screen: the page
// (name unconfirmed)
H3_REPLACE_INT(824BEB40, display_page_make_fill_in, {
    constexpr uint32_t kDisplaySettingDescriptionWord = 0x82052DF8, kDisplayPageFillDescription = 0x824BF0E8;
    const uint32_t screen = ctx.r3.u32;
    GuestFrame frame(ctx, base, 16);
    Call(ctx, base, screen_open, screen);
    return AddFillIn(ctx, base, screen, kDisplaySettingDescriptionWord, kDisplayPageFillDescription);
})

// Makes the list with the settings of the picture.
//   In:  r3 screen: the page {.., +404 its lists, .., +532 how many}
// (name unconfirmed)
H3_REPLACE_INT(824BEBC8, display_page_make_list, {
    constexpr uint32_t kDisplayListFunctions = 0x82052F08, kDisplayListBegin = 0x82052F74;
    const uint32_t screen = ctx.r3.u32;
    GuestFrame frame(ctx, base, 64);
    Call(ctx, base, screen_make_lists, screen);
    const uint32_t firstController = Call(ctx, base, widget_get_first_controller, screen);
    if (firstController > 3)
        return firstController;
    const uint32_t userOffset = firstController * 2512;
    const uint32_t isPresent = Call(ctx, base, user_is_present, userOffset + kConsoleUsers);
    if (!True(isPresent))
        return isPresent;
    Store32(frame.Address(0), kNone);
    // The designers' list with the settings
    const uint32_t childByKey = Call(ctx, base, ui_find_child_by_key, screen, menu::kSidebarItems, frame.Address(0));
    if (childByKey == 0)
        return 0;
    // Take memory for it; without memory it is left out
    const uint32_t list = Call(ctx, base, menu_memory_allocate, 20u);
    if (list == 0)
        return 0;
    // {functions, +4 name, +8 the designers' list, +12 the player's settings, +16 the page}
    Store32(list + 8, childByKey);
    Store32(list + 16, screen);
    Store32(list, kDisplayListFunctions);
    Store32(list + 4, 0);
    Store32(list + 12, userOffset + kUserSettingsKept);
    const uint32_t isMade = CallIndirect(ctx, base, Load32(kDisplayListBegin), list);
    return KeepList(ctx, base, screen, list, isMade);
})

// Closes the page with the settings of the picture; what was only tried is undone.
//   In:  r3 screen: the page
// (name unconfirmed)
H3_REPLACE_INT(824BECE0, display_page_close, {
    const uint32_t screen = ctx.r3.u32;
    GuestFrame frame(ctx, base, 16);
    Call(ctx, base, screen_close_and_free, screen);
    return Call(ctx, base, display_page_undo_try, screen);
})

// Sets the brightness back to what it was before the player tried others.
//   In:  r3 screen: the page {.., +6920 the brightness from before, or -1}
// (name unconfirmed)
H3_REPLACE_INT(824BED18, display_page_undo_try, {
    const uint32_t screen = ctx.r3.u32;
    GuestFrame frame(ctx, base, 16);
    // Nothing was tried
    if (Load32(screen + 6920) == kNone)
        return screen;
    Call(ctx, base, widget_get_first_controller, screen);
    const uint32_t brightnessNow = Call(ctx, base, stored_settings_get_brightness);
    const uint32_t before = Load32(screen + 6920);
    uint32_t answer = brightnessNow;
    // Only if it really changed
    if (brightnessNow != before && int32_t(before) >= 0)
        answer = Call(ctx, base, display_set_brightness, before);
    Store32(screen + 6920, kNone);
    return answer;
})

// Keeps the page with the settings of the picture up to date: the lit brightness is shown at once, also if it isn't chosen yet.
//   In:  r3 screen: the page {.., +216 the lit line, .., +220 nothing can be lit}
//        r4 time
// (name unconfirmed)
H3_REPLACE_INT(824BED78, display_page_update, {
    const uint32_t screen = ctx.r3.u32, time = ctx.r4.u32;
    GuestFrame frame(ctx, base, 48);
    Call(ctx, base, main_page_update, screen, time);
    // The lit line (kind 5) and its list
    if (Load8(screen + 220) == 0)
    {
        const uint32_t line = Load32(screen + 216);
        if (line != 0 && Load32(line + 8) == 5)
        {
            const uint32_t list = Call(ctx, base, widget_find_own_list, line);
            if (list != 0)
            {
                const uint32_t data = Call(ctx, base, list_widget_get_data, list);
                // Is it the list of the brightness? Then show the lit one
                if (Load32(list + 64) == menu::kDisplayBrightness)
                {
                    const uint32_t functions = Load32(data);
                    const uint32_t dataLine = Call(ctx, base, menu_list_get_data_line, list);
                    const uint32_t hasNumber = CallIndirect(ctx, base, Load32(functions + 44), data, dataLine, names::kValue, frame.Address(0));
                    if (!True(hasNumber))
                        return hasNumber;
                    Call(ctx, base, widget_get_first_controller, screen);
                    const uint32_t brightnessNow = Call(ctx, base, stored_settings_get_brightness);
                    const uint32_t brightness = Load32(frame.Address(0));
                    if (brightnessNow == brightness)
                        return brightness;
                    if (int32_t(brightness) < 0)
                        return brightness;
                    return Call(ctx, base, display_set_brightness, brightness);
                }
            }
        }
    }
    // Anything else is lit: back to the brightness that was chosen
    return Call(ctx, base, display_page_undo_try, screen);
})

// The A button was pressed on a choice for one of the settings of the picture: it counts from now on.
//   In:  r3 screenHandle: the page {.., +216 the lit line, .., +220 nothing can be lit, .., +6920 the brightness from before, or -1}
//        r4 event: what happened: {.., +16 controller, .., +24 13 = pressed, +28 0 = the A button}
//   Out: r3 = 1 if it was used
// (name unconfirmed)
H3_REPLACE_INT(824BEE58, display_page_handle_event, {
    const uint32_t screenHandle = ctx.r3.u32, event = ctx.r4.u32;
    GuestFrame frame(ctx, base, 96);
    uint32_t line = 0;
    uint32_t list = 0;
    uint32_t data = 0;
    // The lit line and its list
    if (Load8(screenHandle + 220) == 0)
    {
        const uint32_t litPart = Load32(screenHandle + 216);
        if (litPart != 0 && Load32(litPart + 8) == 5)
        {
            const uint32_t listOfLine = Call(ctx, base, widget_find_own_list, litPart);
            if (listOfLine != 0)
                data = Call(ctx, base, list_widget_get_data, listOfLine);
            line = litPart;
            list = listOfLine;
        }
    }
    const uint32_t controller = Load32(event + menu_events::kController);
    const uint32_t eventKind = Load32(event + menu_events::kInput);
    const uint32_t button = Load32(event + menu_events::kButton);
    if (controller <= 3)
    {
        // Is the user still there?
        const uint32_t isPresent = Call(ctx, base, user_is_present, controller * 2512 + kConsoleUsers);
        if (True(isPresent) && list != 0 && data != 0 && eventKind == menu_events::kButtonPressed && button == menu_events::kA)
        {
            const uint32_t functions = Load32(data);
            Store32(frame.Address(4), kNone);
            // Which choice it is
            const uint32_t dataLine = Call(ctx, base, menu_list_get_data_line, list);
            const uint32_t hasNumber = CallIndirect(ctx, base, Load32(functions + 44), data, dataLine, names::kValue, frame.Address(4));
            if (True(hasNumber))
            {
                const uint32_t setting = Load32(list + 64);
                // One of three choices, stored for the whole console
                if (setting == menu::kDisplaySubtitles)
                {
                    const uint32_t choice = Load32(frame.Address(4));
                    if (int32_t(choice) >= 0 && int32_t(choice) < 3 && !(Load32(kThreadsRun) == 0 || TlsSlot(ctx, tls::kThreadIndex) == 3))
                    {
                        Call(ctx, base, shared_state_begin_reading, frame.Address(0));
                        // +1: something has changed and must be stored
                        Store32(TlsSlot(ctx, tls::kPreferences) + 180592, choice);
                        Store8(TlsSlot(ctx, tls::kPreferences) + 1, 1);
                        Call(ctx, base, stored_settings_release, frame.Address(0));
                    }
                }
                else if (setting == menu::kDisplayBrightness)
                {
                    const uint32_t brightness = Load32(frame.Address(4));
                    if (int32_t(brightness) >= 0)
                    {
                        // The brightness; now there is nothing to undo
                        Call(ctx, base, display_set_brightness, brightness);
                    }
                    Store32(screenHandle + 6920, kNone);
                }
                CallMethod(ctx, base, line, 108);
                return 1;
            }
        }
    }
    return Call(ctx, base, main_page_handle_event, screenHandle, event);
})

// Lights the choice in a list that fits the setting as it is now, and remembers the brightness.
//   In:  r3 screen: the page {.., +6920 the brightness from before, or -1}
//        r4 list: the list on the screen
// (name unconfirmed)
H3_REPLACE_INT(824BF048, display_page_light_choice, {
    const uint32_t screen = ctx.r3.u32, list = ctx.r4.u32;
    GuestFrame frame(ctx, base, 48);
    const uint32_t firstController = Call(ctx, base, widget_get_first_controller, screen);
    // Only for a user who is there
    if (firstController > 3)
        return firstController;
    const uint32_t isPresent = Call(ctx, base, user_is_present, firstController * 2512 + kConsoleUsers);
    if (!True(isPresent))
        return isPresent;
    // The list has the name of the setting that it belongs to
    const uint32_t setting = Load32(list + 64);
    if (setting != menu::kDisplaySubtitles)
    {
        if (setting != menu::kDisplayBrightness)
            return isPresent;
        // Remember it, so that it can be set back when another one was only tried
        const uint32_t brightness = Call(ctx, base, stored_settings_get_brightness);
        const uint32_t brightnessBefore = Call(ctx, base, stored_settings_get_brightness);
        Store32(screen + 6920, brightnessBefore);
        if (brightness == kNone)
            return brightnessBefore;
        return Call(ctx, base, list_widget_choose_by_number, list, names::kValue, brightness, 0u);
    }
    const uint32_t subtitles = Call(ctx, base, stored_settings_get_subtitles);
    if (subtitles == kNone)
        return subtitles;
    return Call(ctx, base, list_widget_choose_by_number, list, names::kValue, subtitles, 0u);
})
