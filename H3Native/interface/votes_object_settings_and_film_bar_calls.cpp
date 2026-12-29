// Functions for the vote on the map of a found match, for the page with the settings of an object in the level editor, and for the bar
// with the buttons that is seen while a film plays.
//
// They call other functions of the game or change its memory, in the same order as the original.
// H3Native/README.md explains how to read these functions; names are guesses.

#include "game/game_state_layout.h"
#include "interface/menu_events.h"
#include "interface/widget_kinds.h"
#include "interface/page_parts.h"
#include "objects/call_helpers.h"
#include "replace.h"
#include "types/match_things.h"
#include "types/variables_films.h"
#include "types/variables_levels.h"
#include "types/variables_menus.h"
#include "types/variables_network.h"
#include "types/string_names.h"
#include "types/menu_names.h"

#include <bit>
#include <cmath>
#include <cstdint>
#include <initializer_list>

namespace menu_events = h3::native::interface::menu_events;  // what happened in a menu: which button, which direction
namespace widgets = h3::native::interface::widgets;  // the kinds of the parts of a menu page
namespace menu = h3::native::menu;  // the game's own names of menus, their parts and texts
namespace names = h3::native::names;  // the game's own names for parts, animations and values
namespace match_things = h3::native::match_things;

H3_GAME_FUNCTION(82080618, game_in_progress);
H3_GAME_FUNCTION(821BFA40, text_list_read);
H3_GAME_FUNCTION(821CE398, map_placement_construct);
H3_GAME_FUNCTION(821D20B8, map_variant_get_object);
H3_GAME_FUNCTION(821E14B8, film_get_ticks_left);
H3_GAME_FUNCTION(821E15F0, session_seconds_get);
H3_GAME_FUNCTION(821E1E68, film_clip_get_state);
H3_GAME_FUNCTION(821E1EC0, game_or_film_position_get);
H3_GAME_FUNCTION(821E2728, film_has_chapter);
H3_GAME_FUNCTION(8226DA98, forge_send_object_settings);
H3_GAME_FUNCTION(8234B8C0, weapon_definition_can_run_out);
H3_GAME_FUNCTION(8246C0C0, next_lobby_player_is_here);
H3_GAME_FUNCTION(8246C3B8, other_session_has_player);
H3_GAME_FUNCTION(8246F3A8, user_get_screen_parts);
H3_GAME_FUNCTION(8246FC30, user_send_looks);
H3_GAME_FUNCTION(8247BAB8, user_find_who_may_keep_films);
H3_GAME_FUNCTION(82482B68, menu_message_post);
H3_GAME_FUNCTION(82483240, screen_request_construct);
H3_GAME_FUNCTION(82483698, menu_play_sound);
H3_GAME_FUNCTION(82484D20, wide_text_print_1024);
H3_GAME_FUNCTION(82484E90, menu_memory_allocate);
H3_GAME_FUNCTION(82484F88, menu_memory_free);
H3_GAME_FUNCTION(82485230, screen_make_lists);
H3_GAME_FUNCTION(82485560, screen_open_with_script);
H3_GAME_FUNCTION(82485FB0, screen_update_and_check_user);
H3_GAME_FUNCTION(824860A0, screen_handle_event);
H3_GAME_FUNCTION(82486130, screen_press_button);
H3_GAME_FUNCTION(82486578, screen_get_window);
H3_GAME_FUNCTION(824865F8, ui_find_child_by_key);
H3_GAME_FUNCTION(82486700, list_go_to_data_line);
H3_GAME_FUNCTION(82486BA0, screen_show_text_from_list);
H3_GAME_FUNCTION(82486CA0, screen_get_constant);
H3_GAME_FUNCTION(82489840, widget_set_visible);
H3_GAME_FUNCTION(8248B738, widget_find_own_list);
H3_GAME_FUNCTION(8248BFA0, widget_find_child);
H3_GAME_FUNCTION(8248C070, widget_find_child_by_type);
H3_GAME_FUNCTION(8248C120, widget_find_child_by_type_second_list);
H3_GAME_FUNCTION(8248C1E8, widget_get_next_line);
H3_GAME_FUNCTION(8248C258, widget_set_alternative_look);
H3_GAME_FUNCTION(824927D8, picture_widget_choose_file);
H3_GAME_FUNCTION(824DD0B0, object_page_hide_lines);
H3_GAME_FUNCTION(824DDA90, editor_block_find_name);
H3_GAME_FUNCTION(824DEC48, film_bar_choose_buttons);
H3_GAME_FUNCTION(824E2A98, list_widget_get_data);
H3_GAME_FUNCTION(824E2C78, menu_list_get_data_line);
H3_GAME_FUNCTION(824E2D20, list_widget_choose_data_line);
H3_GAME_FUNCTION(824E2F58, list_widget_open_inner_list);
H3_GAME_FUNCTION(824F41F8, multiplayer_globals_get_sandbox_object_properties);
H3_GAME_FUNCTION(82580128, choice_find_value);
H3_GAME_FUNCTION(82580270, choice_find_size);
H3_GAME_FUNCTION(82580338, choice_get_size);
H3_GAME_FUNCTION(825803F8, choice_get_value);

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
    using objects::ShiftBit;
    using objects::Single;
    using objects::TlsSlot;

    // Where the addresses of some of the game's tables are in the thread's list

    // Places in the game's memory
    constexpr uint32_t kStepsPerUnit = 0x820242D8;  // 2.0: how many choices there are for each whole number
}

// Hands a call on to the thing at +8 of a record: its function at 52.
//   In:  r3 the record
//   Out: r3 = what that function gives
// (name unconfirmed)
H3_REPLACE_INT(824DD010, part_8_call_52_dd010, {
    const uint32_t record = ctx.r3.u32;
    const uint32_t value = Load32(record + 8);
    return CallMethod(ctx, base, value, 52);
})

// Writes what goes on while a match is found: the vote, the map, the rules; and says if something went wrong.
//   In:  r3 screen: the page {.., +6792 the state, .., +6872 the step, .., +6900 the votes, +6904 the map, .., +6972 the picture of the
//          rules}
// (name unconfirmed)
H3_REPLACE_INT(824DC590, match_page_show_state, {
    const uint32_t screen = ctx.r3.u32;
    GuestFrame frame(ctx, base, 112);
    constexpr uint32_t kMatchFound = 4, kSetText = 144, kMostPlayers = 16;  // the page's state, a function of a text, and
    enum : uint32_t { kLoads = 0, kVotes = 1, kVotedOut = 2, kBegins = 3, kVoteFailed = 4, kLastStep = 5 };  // the step
    const auto Find = [&](uint32_t widgetKind, uint32_t name) { return Call(ctx, base, widget_find_child, screen, widgetKind, name); };
    const auto Show = [&](uint32_t widget) { Call(ctx, base, widget_set_visible, widget, 1u); };
    const auto SetText = [&](uint32_t text, uint32_t name) { CallMethod(ctx, base, text, kSetText, screen, name); };
    // All parts of the page: two lines of text, two labels, the description, the button for the vote, the names and pictures of rules and map
    const uint32_t stepText = Find(widgets::kText, menu::kStatusLine1), text = Find(widgets::kText, menu::kStatusLine2);
    const uint32_t countdownLabel = Find(widgets::kText, menu::kFieldLine1), votesLabel = Find(widgets::kText, menu::kFieldLine2);
    const uint32_t description = Find(widgets::kText, names::kDescription);
    const uint32_t voteText = Find(widgets::kText, menu::kVeto), voteFrame = Find(widgets::kPicture, menu::kVetoBg);
    const uint32_t rulesName = Find(widgets::kText, menu::kGameName), rulesPicture = Find(widgets::kPicture, menu::kGametypeImage);
    const uint32_t mapPicture = Find(widgets::kPicture, menu::kMapImage);
    // Hide everything first
    const auto Hide = [&](uint32_t widgetKind, uint32_t name) {
        if (const uint32_t widget = Find(widgetKind, name); widget != 0)
            Call(ctx, base, widget_set_visible, widget, 0u);
    };
    Hide(widgets::kText, menu::kStatusLine2);
    Hide(widgets::kText, menu::kFieldLine1);
    Hide(widgets::kText, menu::kFieldLine2);
    Hide(widgets::kText, names::kDescription);
    Hide(widgets::kText, menu::kVeto);
    Hide(widgets::kPicture, menu::kVetoBg);
    if (stepText == 0 || text == 0 || description == 0 || voteText == 0 || countdownLabel == 0 || votesLabel == 0 || voteFrame == 0
        || rulesName == 0 || rulesPicture == 0 || mapPicture == 0 || Load32(screen + 6792) != kMatchFound)
        return ctx.r3.u32;

    // A match is found: show the pictures of its rules and of its map
    Store32(rulesPicture + 204, Load32(screen + 6972));
    Call(ctx, base, picture_widget_choose_file, mapPicture, 0u, Load32(screen + 6904), 0u);
    const uint32_t step = Load32(screen + 6872);
    switch (step)
    {
    case kLoads:
        SetText(stepText, menu::kStatusConfiguringLoading);
        break;
    case kVotes:
    {
        // How long the vote still goes on, and how many have voted. Have all players of this console voted?
        bool allHaveVoted = true;
        for (uint32_t player = 0; player < kMostPlayers; ++player)
            if (True(Call(ctx, base, other_session_has_player, player)) && True(Call(ctx, base, next_lobby_player_is_here, player)))
                allHaveVoted = allHaveVoted && (Load32(screen + 6900) & ShiftBit(player)) != 0;
        SetText(stepText, menu::kStatusConfiguringVetoCountdown);
        SetText(text, menu::kStatusConfiguringCurrentVeto);
        Show(text);
        SetText(countdownLabel, menu::kFieldConfiguringVetoCountdown);
        Show(countdownLabel);
        SetText(votesLabel, menu::kFieldConfiguringCurrentVeto);
        Show(votesLabel);
        // The button is only for those who haven't voted yet
        SetText(voteText, allHaveVoted ? menu::kVetoActivated : menu::kVeto);
        Call(ctx, base, widget_set_alternative_look, voteText, allHaveVoted ? 0u : 1u);
        Show(voteText);
        Show(voteFrame);
        SetText(description, menu::kDescriptionConfiguringVeto);
        Show(description);
        break;
    }
    case kVotedOut:
        SetText(stepText, menu::kStatusConfiguringVetoSucceeded);
        SetText(text, menu::kStatusConfiguringLoading);
        Show(text);
        break;
    case kBegins:
        SetText(stepText, menu::kStatusConfiguringGameStart);
        SetText(text, menu::kStatusConfiguringVetoDisabled);
        Show(text);
        break;
    case kVoteFailed:
        SetText(stepText, menu::kStatusConfiguringVetoFailed);
        break;
    case kLastStep:
        SetText(stepText, menu::kStatusConfiguringGameStart);
        break;
    default:
        break;
    }
    return ctx.r3.u32;
})

// Makes the sounds of the last seconds before the match, and lets the picture fade out at the end.
//   In:  r3 screen: the page {.., +6872 the step, .., +6880 seconds left, .., +7040 seconds that were left before, +7044 the picture
//          fades out}
// (name unconfirmed)
H3_REPLACE_INT(824DCA88, match_page_count_down, {
    const uint32_t screen = ctx.r3.u32, step = Load32(screen + 6872), seconds = Load32(screen + 6880);
    constexpr uint32_t kSecondsBefore = 7040, kFades = 7044;                   // in the page
    constexpr uint32_t kVotes = 1, kBegins = 3, kLastStep = 5;                // steps: see match_page_show_state
    constexpr uint32_t kSoundOfMatch = 13, kSoundOfVote = 15;                 // the one behind each is for the very last second
    GuestFrame frame(ctx, base, 48);
    const auto Fade = [&](uint32_t isOn) {
        Store8(kMenuFadeIsOn, isOn);
        Store8(screen + kFades, isOn);
    };
    const bool matchBegins = step >= kBegins && step <= kLastStep;
    if (!matchBegins && step != kVotes)
    {
        // Nothing is counted now: the picture comes back
        if (Load8(screen + kFades) != 0)
        {
            Fade(0);
            Store32(screen + kSecondsBefore, 0);
        }
        return screen;
    }
    if (seconds == Load32(screen + kSecondsBefore))
        return screen;
    // A second has gone by. The last ones have a sound
    const uint32_t fadeAt = Call(ctx, base, screen_get_constant, screen, menu::kFade), soundsFrom = Call(ctx, base, screen_get_constant, screen,
        names::kWarn);
    uint32_t last = soundsFrom;
    if (int32_t(seconds) <= int32_t(soundsFrom + 1) && seconds != kNone && seconds != 0)
        last = Call(ctx, base, menu_play_sound, (matchBegins ? kSoundOfMatch : kSoundOfVote) + (seconds == 1 ? 1 : 0), Load32(screen + 364));
    // The picture fades out just before the match. If there is more time again, or it is only the vote, it comes back
    if (!matchBegins || (Load8(screen + kFades) != 0 && int32_t(seconds) > int32_t(fadeAt)))
        Fade(0);
    else if (seconds == fadeAt)
        Fade(1);
    Store32(screen + kSecondsBefore, seconds);
    return last;
})

// Refreshes the page for a found match.
//   In:  r3 screen: the page
//        r4 event: +8 which kind of event
// (name unconfirmed)
H3_REPLACE_INT(824DCBE8, match_page_refresh, {
    const uint32_t screen = ctx.r3.u32, event = ctx.r4.u32;
    return Call(ctx, base, screen_handle_event, screen, event);
})

// X was pressed on the page for a found match: the player votes against the map.
//   In:  r3 screen: the page {.., +6792 the state, .., +6872 the step, 1 = the vote}
//        r4 event: what happened: {.., +16 controller, .., +24 13 = pressed, +28 which button}
//   Out: r3 = 1 if it was used
// (name unconfirmed)
H3_REPLACE_INT(824DCBF0, match_page_handle_event, {
    const uint32_t screen = ctx.r3.u32, event = ctx.r4.u32;
    GuestFrame frame(ctx, base, 32);
    // Pressed, button X, a match is found (4), and the vote goes on (1)
    if (Load32(event + menu_events::kInput) == menu_events::kButtonPressed && Load32(event + menu_events::kButton) == menu_events::kX
        && Load32(screen + 6792) == 4 && Load32(screen + 6872) == 1)
    {
        const uint32_t controller = Load32(event + menu_events::kController);
        const uint32_t userOffset = controller * 28;
        const uint32_t votedBefore = Load8(kUserVote + userOffset);
        Store8(kUserVote + userOffset, 1);
        // Tell the others, but only once
        if ((votedBefore - 1) != 0)
            Call(ctx, base, user_send_looks, controller);
    }
    return Call(ctx, base, screen_press_button, screen, event);
})

// How many choices there are for a setting of an object.
//   In:  r3 list: the list {.., +528 how many, +532 it is a range, +536 the least, +540 the most}
//   Out: r3 = how many
// (name unconfirmed)
H3_REPLACE_INT(824DCCA0, setting_list_get_count, {
    const uint32_t list = ctx.r3.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    // A range of numbers: two choices for each whole number, and one for the end
    if (Load8(list + 532) != 0)
    {
        const double most = Real(list + 540);
        const double least = Real(list + 536);
        const double stepsPerUnit = Real(kStepsPerUnit);
        const double one = Real(kOne);
        return ToWhole(Single(Single(most - least) * stepsPerUnit + one));
    }
    return Load32(list + 528);
})

// Lights the first line on the page with the settings of an object.
//   In:  r3 screen: the page
// (name unconfirmed)
H3_REPLACE_INT(824DD028, object_page_light_first, {
    const uint32_t screen = ctx.r3.u32;
    GuestFrame frame(ctx, base, 32);
    const uint32_t list = Call(ctx, base, widget_find_child, screen, widgets::kList, menu::kObjectPropertiesList);
    if (list == 0)
        return 0;
    // Which line belongs to the item that is lit?
    const uint32_t item = Call(ctx, base, list_widget_get_data, list);
    if (item != 0)
    {
        const uint32_t line = CallMethod(ctx, base, item, 24);
        return Call(ctx, base, list_go_to_data_line, screen, list, line, 1u, 0u);
    }
    return Call(ctx, base, list_go_to_data_line, screen, list, kNone, 1u, 0u);
})

// Takes from the page the settings that the kind of object doesn't have: a weapon has shots, a place to appear has a team, a zone has a
// shape and a size.
//   In:  r3 screen: the page {.., +6792 the list with the settings}
//        r4 object: the object {.., +12 its kind on the map, .., +66 what it is used for, +67 its shape}
// (name unconfirmed)
H3_REPLACE_INT(824DD0B0, object_page_hide_lines, {
    const uint32_t screen = ctx.r3.u32, object = ctx.r4.u32;
    GuestFrame frame(ctx, base, 32);
    constexpr uint32_t kSettings = 6792;            // of the page: the list
    constexpr uint32_t kShowAll = 92, kHide = 96;   // functions of the list
    enum : uint32_t { kNoShape = 0, kBall = 1, kCylinder = 2, kBox = 3 };
    const uint32_t settings = Load32(screen + kSettings);
    if (settings == 0)
        return 0;
    // Begin with all lines, then take out those that don't fit
    CallMethod(ctx, base, settings, kShowAll);
    const auto Hide = [&](std::initializer_list<uint32_t> lines) {
        for (const uint32_t line : lines)
            CallMethod(ctx, base, settings, kHide, names::kName, line);
    };
    // A zone: a ball has only a radius, a cylinder has a height, too, a box has a width and a depth instead of the radius
    const auto HideOtherShapes = [&] {
        switch (Load8(object + 67))
        {
        case kBall:
            Hide({ menu::kShapeDepth, menu::kShapeWidth, menu::kShapeTop, menu::kShapeBottom });
            break;
        case kCylinder:
            Hide({ menu::kShapeWidth, menu::kShapeDepth });
            break;
        case kBox:
            Hide({ menu::kShapeRadius });
            break;
        default:
            break;
        }
    };
    // What is this object used for in a match?
    switch (Load8(object + 66))
    {
    case match_things::kOrdinary:
    case match_things::kGrenade:
    case match_things::kPowerup:
    case match_things::kEquipment:
    case match_things::kLightLandVehicle:
    case match_things::kHeavyLandVehicle:
    case match_things::kFlyingVehicle:
        Hide({ menu::kSpareClips, menu::kTeleporterChannel, menu::kTeamAffiliation, menu::kShapeType, menu::kShapeRadius, menu::kShapeWidth,
            menu::kShapeTop, menu::kShapeBottom, menu::kShapeDepth, menu::kSpawnOrder });
        break;
    case match_things::kWeapon:
    {
        Hide({ menu::kTeleporterChannel, menu::kTeamAffiliation, menu::kShapeType, menu::kShapeRadius, menu::kShapeWidth, menu::kShapeTop,
            menu::kShapeBottom, menu::kShapeDepth, menu::kSpawnOrder });
        // A weapon with a battery has no spare magazines
        constexpr uint32_t kKindsOfObjects = 54212;  // in the match's data: the changed map's list, 12 bytes each, with the tag first
        const uint32_t kind = Load32(object + 12);
        if (kind != kNone && True(Call(ctx, base, weapon_definition_can_run_out, Load32(TlsSlot(ctx, tls::kGameEngineGlobals) + kKindsOfObjects
            + kind * 12))))
            Hide({ menu::kSpareClips });
        break;
    }
    // Teleporters: only their channel and in which matches they are there
    case match_things::kTeleporterBothWays:
    case match_things::kTeleporterEntrance:
    case match_things::kTeleporterExit:
        Hide({ menu::kOnMapAtStart, menu::kSpareClips, menu::kSpawnOrder, menu::kRespawnRate, menu::kShapeType, menu::kShapeRadius,
            menu::kShapeWidth, menu::kShapeTop, menu::kShapeBottom, menu::kShapeDepth, menu::kTeamAffiliation });
        break;
    // Places where something appears: only the team and in which matches
    case match_things::kPlayerSpawnPoint:
    case match_things::kFlagSpawnPoint:
    case match_things::kTargetSpawnPoint:
    case match_things::kFlagReturnArea:
    case match_things::kVipInfluenceArea:
        Hide({ menu::kRespawnRate, menu::kOnMapAtStart, menu::kTeleporterChannel, menu::kSpareClips, menu::kShapeType, menu::kShapeRadius,
            menu::kShapeWidth, menu::kShapeTop, menu::kShapeBottom, menu::kShapeDepth, menu::kSpawnOrder });
        break;
    // Zones: the team, and the shape with its sizes
    case match_things::kPlayerRespawnZone:
        Hide({ menu::kRespawnRate, menu::kOnMapAtStart, menu::kTeleporterChannel, menu::kSpareClips });
        HideOtherShapes();
        break;
    case match_things::kOddballSpawnPoint:
        Hide({ menu::kSymmetry, menu::kTeamAffiliation, menu::kRespawnRate, menu::kOnMapAtStart, menu::kTeleporterChannel, menu::kSpareClips,
            menu::kShapeType, menu::kShapeRadius, menu::kShapeWidth, menu::kShapeTop, menu::kShapeBottom, menu::kShapeDepth, menu::kSpawnOrder });
        break;
    // Zones that belong to no team: hills and goals also have no choice of the matches
    case match_things::kHill:
    case match_things::kJuggernautGoal:
        Hide({ menu::kSymmetry });
        [[fallthrough]];
    case match_things::kInfectionSafeArea:
    case match_things::kTerritory:
    case match_things::kVipGoal:
        Hide({ menu::kTeamAffiliation, menu::kRespawnRate, menu::kOnMapAtStart, menu::kTeleporterChannel, menu::kSpareClips });
        HideOtherShapes();
        break;
    default:
        break;
    }
    return 0;
})

// Makes the lists for the page with the settings of an object: the settings, and the choices for each of them.
//   In:  r3 screen: the page {.., +404 its lists, .., +532 how many, .., +6792 the list with the settings, +6796 the object}
// (name unconfirmed)
H3_REPLACE_INT(824DD898, object_page_make_lists, {
    const uint32_t screen = ctx.r3.u32;
    constexpr uint32_t kChoiceListFunctions = 0x82055B18, kProxyFunctions = 0x82055B88, kProxyBegin = 0x82055BF4;
    constexpr uint32_t kInit = 4, kGetFirst = 24, kGetNext = 28, kGetValue = 52;  // functions of a list
    constexpr uint32_t kProxyBytes = 16, kChoiceListBytes = 544;
    GuestFrame frame(ctx, base, 160);
    Call(ctx, base, screen_make_lists, screen);
    const uint32_t nameAt = frame.Address(0), object = frame.Address(16);
    Store32(nameAt, kNone);
    const uint32_t settings = Call(ctx, base, ui_find_child_by_key, screen, menu::kObjectPropertiesDatasource, nameAt);
    if (settings == 0)
        return 0;
    // The list with the settings {its functions, +4 its name, +8 the one behind it, +12 the page}
    if (const uint32_t list = Call(ctx, base, menu_memory_allocate, kProxyBytes); list != 0)
    {
        Store32(list, kProxyFunctions);
        Store32(list + 4, 0);
        Store32(list + 8, settings);
        Store32(list + 12, screen);
        h3::native::menu_pages::KeepList(ctx, base, screen, list, h3::native::CallIndirect(ctx, base, Load32(kProxyBegin), list));
    }
    Store32(screen + 6792, settings);
    // A list with the choices for each setting {its functions, +4 its name, .., +264 how many, .., +524 the setting's name, +528 0}
    uint32_t line = CallMethod(ctx, base, settings, kGetFirst);
    while (line != kNone)
    {
        CallMethod(ctx, base, settings, kGetValue, line, names::kName, nameAt);
        const uint32_t list = Call(ctx, base, menu_memory_allocate, kChoiceListBytes);
        if (list != 0)
        {
            Store32(list, kChoiceListFunctions);
            Store32(list + 4, 0);
            Store32(list + 264, 0);
            Store32(list + 524, Load32(nameAt));
            Store32(list + 528, 0);
        }
        // (The original doesn't think of the case that there was no memory)
        CallMethod(ctx, base, list, kInit, Load32(nameAt));
        h3::native::menu_pages::KeepList(ctx, base, screen, list, 1);
        line = CallMethod(ctx, base, settings, kGetNext, line);
    }
    // Take those away that the object doesn't have
    if (Load32(screen + 6796) == kNone)
        return line;
    Call(ctx, base, map_placement_construct, object);
    Call(ctx, base, map_variant_get_object, TlsSlot(ctx, tls::kGameEngineGlobals) + 120, Load32(screen + 6796), object);
    return Call(ctx, base, object_page_hide_lines, screen, object);
})

// Looks for a kind of object in one of the lists of the level editor, and gives the name of its text.
//   In:  r3 block: the list {count, address of 48 bytes for each}
//        r4 tag: the kind of object
//   Out: r3 = the name, or 0
// (name unconfirmed)
H3_REPLACE_INT(824DDA90, editor_block_find_name, {
    const uint32_t block = ctx.r3.u32, tag = ctx.r4.u32;
    constexpr uint32_t kEntrySize = 48, kKind = 12, kTextName = 16;
    const uint32_t count = Load32(block), entries = Load32(block + 4);
    // Each entry: {.., +12 the tag, +16 the name of its text, ..}
    for (uint32_t i = 0; int32_t(i) < int32_t(count); ++i)
        if (Load32(entries + i * kEntrySize + kKind) == tag)
            return Load32(entries + i * kEntrySize + kTextName);
    return 0;
})

// X was pressed on the page with the settings of an object: opens a page about its kind.
//   In:  r3 screen: the page {.., +6796 the object}
//        r4 event: what happened: {.., +16 controller, .., +20, +24 13 = pressed, +28 which button}
//   Out: r3 = 1 if it was used
// (name unconfirmed)
H3_REPLACE_INT(824DDAE0, object_page_handle_event, {
    const uint32_t screen = ctx.r3.u32, event = ctx.r4.u32;
    GuestFrame frame(ctx, base, 176);
    constexpr uint32_t kBudgetPageFunctions = 0x82050A9C, kPageSize = 72, kUserSize = 2512;
    constexpr uint32_t kObject = 6796;  // of the page: the number of the object in the changed map
    if (Load32(event + menu_events::kInput) != menu_events::kButtonPressed || Load32(event + menu_events::kButton) != menu_events::kX)
        return Call(ctx, base, screen_press_button, screen, event);
    if (Load32(screen + kObject) == kNone)
        return 1;
    // Is the screen divided between several players?
    const uint32_t controller = Load32(event + menu_events::kController);
    const uint32_t across = frame.Address(0), below = frame.Address(4), object = frame.Address(16);
    Store32(across, 0);
    Store32(below, 0);
    bool isDivided = false;
    if (controller != kNone)
    {
        Call(ctx, base, user_get_screen_parts, SignedShort(kUserPlayer + controller * kUserSize), across, below);
        isDivided = int32_t(Load32(across)) > 1 || int32_t(Load32(below)) > 1;
    }
    Call(ctx, base, map_placement_construct, object);
    const uint32_t map = TlsSlot(ctx, tls::kGameEngineGlobals) + 120;
    Call(ctx, base, map_variant_get_object, map, Load32(screen + kObject), object);
    const uint32_t place = Load32(event + 20);
    const uint32_t page = Call(ctx, base, menu_memory_allocate, kPageSize);
    if (page == 0)
        return 1;
    // The level has seven lists of things to place: vehicles, weapons, equipment, scenery, teleporters, goals, places to appear.
    // The name of the object's kind stands in one of them
    const uint32_t kind = Load32(object + 12), kindTag = Load32(map + 54092 + kind * 12);
    uint32_t kindName = 0;
    if (const uint32_t level = Load32(kScenario); level != 0)
        for (const uint32_t list : { 488u, 500u, 512u, 524u, 536u, 560u, 548u })
            if (kindName = Call(ctx, base, editor_block_find_name, level + list, kindTag); kindName != 0)
                break;
    const uint32_t above = Load32(screen + 64);
    Call(ctx, base, screen_request_construct, page, isDivided ? menu::kSandboxBudgetScreenSplitscreen : menu::kSandboxBudgetScreen,
        Load32(event + menu_events::kController), place, menu::kTopMost);
    // What only this page needs: the kind, the page below it, the name
    Store32(page + 60, kind);
    Store32(page + 64, above);
    Store32(page + 68, kindName);
    Store32(page, kBudgetPageFunctions);
    Store32(page + 48, Load32(screen + 200));
    Call(ctx, base, menu_message_post, page);
    return 1;
})

// Keeps the page with the settings of an object up to date; it closes when somebody has taken the object away.
//   In:  r3 screen: the page {.., +6796 the object}
//        r4 time: the time of the menus
// (name unconfirmed)
H3_REPLACE_INT(824DDD08, object_page_update, {
    const uint32_t screen = ctx.r3.u32, time = ctx.r4.u32;
    GuestFrame frame(ctx, base, 112);
    // Is the object still there? Bits 0 to 9 say what is known about it; bit 5: it was taken away
    if (Load32(screen + 6796) != kNone)
    {
        Call(ctx, base, map_placement_construct, frame.Address(0));
        Call(ctx, base, map_variant_get_object, TlsSlot(ctx, tls::kGameEngineGlobals) + 120, Load32(screen + 6796), frame.Address(0));
        Call(ctx, base, object_page_hide_lines, screen, frame.Address(0));
        const uint32_t objectFlags = Load16(frame.Address(0));
        if ((objectFlags & 0x3FF) == 0 || ((objectFlags >> 5) & 1) != 0)
            // Close the page
            CallMethod(ctx, base, screen, 192, 0u, 1u);
    }
    return Call(ctx, base, screen_update_and_check_user, screen, time);
})

// A line of the page with the settings of an object was pressed: opens the list with its choices, or takes the choice over into the
// object.
//   In:  r3 screenHandle: the page {.., +6796 the object's number in the changed map}
//        r4 event: what happened: {.., +16 which controller}
//        r5 listName: the list's name: the settings, or the choices
//        r6 listPart: the list on the screen
//        r7 data: the list with the lines {.., +4 of the choices: the name of the setting}
//   Out: r3 = 1 if it was used
H3_REPLACE_INT(824DDDC0, object_page_press_line, {
    const uint32_t screenHandle = ctx.r3.u32, event = ctx.r4.u32, listName = ctx.r5.u32, listPart = ctx.r6.u32, data = ctx.r7.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 176);
    constexpr uint32_t kGetLine = 20, kCanBeUsed = 28, kClose = 108, kGetName = 52;  // functions of the list on the screen, and of the data
    constexpr uint32_t kObject = 6796, kUserSize = 2512;
    // An object of a changed map. The last part, from kSettings on, is what the page can change
    constexpr uint32_t kSettings = 60, kBits = 62, kTeam = 63, kCount = 64, kRespawnSeconds = 65, kShape = 67, kRadius = 68, kDepth = 72, kTop = 76,
        kBottom = 80;
    constexpr uint32_t kNotThereAtStart = 2, kInSymmetric = 4, kInAsymmetric = 8;  // bits
    enum : uint32_t { kBall = 1, kCylinder = 2, kBox = 3 };
    const uint32_t nameAt = frame.Address(0), object = frame.Address(16);
    const uint32_t objectPlace = screenHandle + kObject;
    if (listName == menu::kObjectPropertiesList)
    {
        // Which setting stands in this line? Open the list with the choices for it
        const uint32_t line = CallMethod(ctx, base, listPart, kGetLine);
        if (!True(CallMethod(ctx, base, data, kGetName, line, names::kName, nameAt)))
            return 0;
        const uint32_t setting = Load32(nameAt);
        // Nothing to choose there
        if (setting == kNone || setting == 0 || !True(CallMethod(ctx, base, listPart, kCanBeUsed)))
            return 0;
        Call(ctx, base, list_widget_open_inner_list, Call(ctx, base, widget_find_own_list, listPart), menu::kCommonSpinner, setting, 0u);
        const uint32_t choices = Call(ctx, base, widget_find_child, screenHandle, widgets::kList, menu::kCommonSpinner);
        if (choices == 0)
            return 1;
        // Light the choice that counts now
        Call(ctx, base, map_placement_construct, object);
        Call(ctx, base, map_variant_get_object, TlsSlot(ctx, tls::kGameEngineGlobals) + 120, Load32(objectPlace), object);
        // Which line of the choices has this value?
        const auto Find = [&](uint32_t value) { return Call(ctx, base, choice_find_value, setting, value); };
        const auto FindSize = [&](uint32_t size) {
            ctx.f1.f64 = Real(object + size);
            return Call(ctx, base, choice_find_size, setting);
        };
        // What does the object have now? That line gets the light
        const uint32_t bits = Load8(object + kBits);
        uint32_t choice = setting;  // the original gives this for the settings without a list of choices; no line has that number
        switch (setting)
        {
        case menu::kRespawnRate:
            choice = Find(Load8(object + kRespawnSeconds));
            break;
        case menu::kSpareClips:
        case menu::kTeleporterChannel:
        case menu::kSpawnOrder:
            choice = Find(Load8(object + kCount));
            break;
        case menu::kOnMapAtStart:
            choice = Find((bits & kNotThereAtStart) == 0 ? 1 : 0);
            break;
        case menu::kSymmetry:
            // 0 in both kinds of matches, 1 only in symmetric ones, 2 only in the others
            choice = Find((bits & kInSymmetric) == 0 ? 2 : (bits & kInAsymmetric) == 0 ? 1 : 0);
            break;
        case menu::kTeamAffiliation:
            choice = Find(Load8(object + kTeam));
            break;
        case menu::kShapeType:
            choice = Find(Signed8(Load8(object + kShape)));
            break;
        case menu::kShapeRadius:
        case menu::kShapeWidth:
            choice = FindSize(kRadius);
            break;
        case menu::kShapeTop:
            choice = FindSize(kTop);
            break;
        case menu::kShapeBottom:
            choice = FindSize(kBottom);
            break;
        case menu::kShapeDepth:
            choice = FindSize(kDepth);
            break;
        default:
            break;
        }
        Call(ctx, base, list_widget_choose_data_line, choices, choice, 0u);
        return 1;
    }
    // Any other list isn't meant here
    if (listName != menu::kCommonSpinner)
        return 0;
    // A choice: put it into the object
    const uint32_t setting = Load32(data + 4);
    const uint32_t line = CallMethod(ctx, base, listPart, kGetLine);
    Call(ctx, base, map_placement_construct, object);
    Call(ctx, base, map_variant_get_object, TlsSlot(ctx, tls::kGameEngineGlobals) + 120, Load32(objectPlace), object);
    // The value that belongs to the pressed line, as a whole number or as a size
    const auto Chosen = [&] { return Call(ctx, base, choice_get_value, setting, line); };
    const auto ChosenSize = [&] {
        Call(ctx, base, choice_get_size, setting, line);
        return ctx.f1.f64;
    };
    const auto SetBits = [&](uint32_t without, uint32_t with) { Store8(object + kBits, (Load8(object + kBits) & ~without) | with); };
    switch (setting)
    {
    case menu::kRespawnRate:
        // An object that isn't there at the start has to come at some time: 0 (never) isn't taken
        if ((Load8(object + kBits) & kNotThereAtStart) == 0 || Chosen() != 0)
            Store8(object + kRespawnSeconds, Chosen());
        break;
    // These three share one place: an object has only one of them
    case menu::kSpareClips:
    case menu::kTeleporterChannel:
    case menu::kSpawnOrder:
        Store8(object + kCount, Chosen());
        break;
    case menu::kOnMapAtStart:
    {
        const bool comesLater = Chosen() == 0 && Load8(object + kRespawnSeconds) != 0;
        // (only an object that comes back by itself may be missing at the start)
        SetBits(kNotThereAtStart, comesLater ? kNotThereAtStart : 0);
        break;
    }
    case menu::kSymmetry:
        switch (Chosen())
        {
        case 0:
            SetBits(0, kInSymmetric | kInAsymmetric);
            break;
        case 1:
            SetBits(kInAsymmetric, kInSymmetric);
            break;
        case 2:
            SetBits(kInSymmetric, kInAsymmetric);
            break;
        default:
            break;
        }
        break;
    case menu::kTeamAffiliation:
        Store8(object + kTeam, Chosen());
        break;
    case menu::kShapeType:
    {
        // A new shape begins with 1 for each size that it has, and other lines of the page are seen
        const uint32_t shape = Chosen();
        Store8(object + kShape, shape);
        for (const uint32_t size : { kRadius, kDepth, kTop, kBottom })
            Store32(object + size, 0);
        const auto BeginWithOne = [&](std::initializer_list<uint32_t> sizes) {
            for (const uint32_t size : sizes)
                StoreFloat(object + size, 1.0);
        };
        if (Load8(object + kShape) == kBall)
            BeginWithOne({ kRadius });
        else if (Load8(object + kShape) == kCylinder)
            BeginWithOne({ kTop, kRadius });
        else if (Load8(object + kShape) == kBox)
            BeginWithOne({ kTop, kDepth, kRadius });
        Call(ctx, base, object_page_hide_lines, screenHandle, object);
        break;
    }
    case menu::kShapeRadius:
    case menu::kShapeWidth:
        StoreFloat(object + kRadius, ChosenSize());
        break;
    case menu::kShapeTop:
        StoreFloat(object + kTop, ChosenSize());
        break;
    case menu::kShapeBottom:
        StoreFloat(object + kBottom, ChosenSize());
        break;
    case menu::kShapeDepth:
        StoreFloat(object + kDepth, ChosenSize());
        break;
    default:
        break;
    }
    // Tell the one who holds the map, and through them everybody; then close the list
    const uint32_t player = SignedShort(kUserPlayer + Load32(event + menu_events::kController) * kUserSize);
    const uint32_t unit = player != kNone ? Load32(TlsSlot(ctx, tls::kPlayerMappingGlobals) + (player + 1) * 4) : kNone;
    Call(ctx, base, forge_send_object_settings, unit, Load32(objectPlace), object + kSettings);
    CallMethod(ctx, base, listPart, kClose);
    return 1;
})

// The list with the choices for a setting of an object begins: takes them from the level editor's definition. Some are a range of
// numbers.
//   In:  r3 list: the list {.., +268 the choices {number, name}, .., +524 the setting, +528 how many, +532 it is a range, +536 the
//          least, +540 the most}
//        r4 name: its name
//   Out: r3 = 1
// (name unconfirmed)
H3_REPLACE_INT(824DE330, setting_list_begin, {
    const uint32_t list = ctx.r3.u32, name = ctx.r4.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 32);
    constexpr uint32_t kChoices = 268, kSetting = 524, kCount = 528, kIsRange = 532, kLeast = 536, kMost = 540;  // in the list
    constexpr uint32_t kRangeEnd = 2;  // the kind of a choice that is the least or the most of a range
    Store32(list + 4, name);
    Store8(list + kIsRange, 0);
    const uint32_t definition = Call(ctx, base, multiplayer_globals_get_sandbox_object_properties);
    if (definition == 0)
        return 1;
    for (uint32_t i = 0; int32_t(i) < int32_t(Load32(definition)); ++i)
    {
        // A setting: {its name, how many choices, their address}
        const uint32_t setting = Load32(definition + 4) + i * 16;
        if (Load32(setting) != Load32(list + kSetting))
            continue;
        // A choice: {.., +1 (byte) kind, .., +4 its number, .., +12 the name of its text}, 20 bytes
        const uint32_t choices = Load32(setting + 8);
        if (Load32(setting + 4) == 2 && Load8(choices + 1) == kRangeEnd)
        {
            Store8(list + kIsRange, 1);
            StoreFloat(list + kLeast, ToReal(Load32(choices + 4)));
            StoreFloat(list + kMost, ToReal(Load32(choices + 20 + 4)));
        }
        if (Load8(list + kIsRange) != 0)
            continue;
        for (uint32_t j = 0; int32_t(j) < int32_t(Load32(setting + 4)); ++j)
        {
            const uint32_t choice = Load32(setting + 8) + j * 20;
            if (choice == 0)
                continue;
            const uint32_t number = Load32(list + kCount);
            Store32(list + kCount, number + 1);
            Store32(list + kChoices + number * 8, Load32(choice + 4));
            Store32(list + kChoices + number * 8 + 4, Load32(choice + 12));
        }
    }
    return 1;
})

// Gives the number that a choice stands for.
//   In:  r3 list: the list {.., +268 the choices {number, name}}
//        r4 line: which line
//        r5 to: where to put it
//   Out: r3 = 1
// (name unconfirmed)
H3_REPLACE_INT(824DE480, setting_list_get_data, {
    const uint32_t list = ctx.r3.u32, line = ctx.r4.u32, to = ctx.r5.u32;
    // The four bytes of its number
    const uint32_t offset = line << 3;
    const uint32_t choice = offset + list;
    Store8(to, Load8(choice + 268));
    Store8(to + 1, Load8(choice + 269));
    Store8(to + 2, Load8(choice + 270));
    Store8(to + 3, Load8(choice + 271));
    return 1;
})

// Gives 0 for any number that is asked for.
//   In:  r6 numberAt: where to put it
//   Out: r3 = 1
// (name unconfirmed)
H3_REPLACE_INT(824DE4B8, setting_list_get_nothing, {
    const uint32_t numberAt = ctx.r6.u32;
    Store32(numberAt, 0);
    return 1;
})

// Gives the text for a choice: a number, or its name.
//   In:  r3 list: the list {.., +268 the choices {number, name}, .., +528 how many, +532 it is a range, +536 the least}
//        r4 line: which line
//        r5 column: which column; only names::kName
//        r6 textAt: where to put it
//   Out: r3 = 1 if there is one
H3_REPLACE_INT(824DE4C8, setting_list_get_text, {
    const uint32_t list = ctx.r3.u32, line = ctx.r4.u32, column = ctx.r5.u32, textAt = ctx.r6.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 32);
    constexpr uint32_t kNumberForm = 0x82000C80, kSizeForm = 0x820503CC;  // "%d", "%.1f"
    constexpr uint32_t kChoices = 268, kCount = 528, kIsRange = 532, kLeast = 536;  // in the list
    constexpr uint32_t kTextsOfTheGame = 416;  // in the tag with the game's globals
    Store16(textAt, 0);
    // A range of numbers, in steps of a half
    if (Load8(list + kIsRange) != 0)
    {
        const double size = Single(ToReal(line) * Real(kHalf) + Real(list + kLeast));
        ctx.f1.f64 = size;
        Call(ctx, base, wide_text_print_1024, textAt, kSizeForm, h3::native::Whole{std::bit_cast<uint64_t>(size)});
        return 0;
    }
    if (column != names::kName || int32_t(line) < 0 || int32_t(line) >= int32_t(Load32(list + kCount)))
        return 0;
    const uint32_t number = Load32(list + kChoices + line * 8), textName = Load32(list + kChoices + line * 8 + 4);
    if (textName == 0)
    {
        Call(ctx, base, wide_text_print_1024, textAt, kNumberForm, number);
        return 1;
    }
    // It has a name: read the text from the game's own list
    Store16(textAt, 0);
    const uint32_t gameGlobals = Load32(kGameGlobalsTag);
    if (textName == kNone || gameGlobals == 0)
        return 1;
    const uint32_t textsTag = Load32(gameGlobals + kTextsOfTheGame);
    if (textsTag == kNone)
        return 1;
    const uint32_t texts = TagData(textsTag);
    if (int32_t(Load32(texts)) > 0)
        Call(ctx, base, text_list_read, Load32(Load32(texts + 4) + 84), textName, textAt);
    return 1;
})

// Gives the name of the text for a choice.
//   In:  r3 list: the list {.., +268 the choices {number, name}, .., +528 how many}
//        r4 line: which line
//        r5 column: which column; only 668
//        r6 nameAt: where to put it
//   Out: r3 = 1 if there is one
// (name unconfirmed)
H3_REPLACE_INT(824DE620, setting_list_get_name, {
    const uint32_t list = ctx.r3.u32, line = ctx.r4.u32, column = ctx.r5.u32, nameAt = ctx.r6.u32;
    // It knows only this column, and only lines that are there
    if (column != names::kName)
        return 0;
    if (int32_t(line) < 0)
        return 0;
    if (int32_t(line) >= int32_t(Load32(list + 528)))
        return 0;
    // Each choice takes 8 bytes, and the name is the second half
    Store32(nameAt, Load32(((line + 34) << 3) + list));
    return 1;
})

// Opens the bar with the buttons for a film.
//   In:  r3 screen: the bar
// (name unconfirmed)
H3_REPLACE_INT(824DE660, film_bar_open, {
    const uint32_t screen = ctx.r3.u32;
    GuestFrame frame(ctx, base, 16);
    Call(ctx, base, film_bar_choose_buttons, screen);
    return Call(ctx, base, screen_open_with_script, screen);
})

// Keeps the bar with the buttons for a film up to date: which signs are seen and which buttons can be used now. It closes when there is
// nothing to steer any more.
//   In:  r3 screen: the bar {.., +404 its lists, .., +532 how many, .., +6792 what the film did before}
//        r4 time: the time of the menus
//   Out: r3 = nothing of use
H3_REPLACE_INT(824DE698, film_bar_update, {
    const uint32_t screen = ctx.r3.u32, time = ctx.r4.u32;
    GuestFrame frame(ctx, base, 144);
    // the last four: functions
    constexpr uint32_t kStateBefore = 6792, kMostUsers = 255, kCanBeUsed = 32, kGetLine = 20, kGetText = 52, kClose = 192;
    constexpr uint32_t kCampaign = 1, kMultiplayer = 2, kSavedFilm = 1;
    // What the part of the game does that makes clips
    enum : uint32_t { kNothing = 0, kRecords = 3, kIsRecorded = 4, kPreview = 6 };
    const uint32_t state = Call(ctx, base, film_clip_get_state);
    const uint32_t data = h3::native::menu_pages::FindList(screen, menu::kSavedFilmControlButtons);
    const uint32_t buttons = Call(ctx, base, widget_find_child, screen, widgets::kList, menu::kButtonList);
    Call(ctx, base, screen_update_and_check_user, screen, time);
    Call(ctx, base, film_bar_choose_buttons, screen);
    if (data != 0 && buttons != 0)
    {
        CallMethod(ctx, base, buttons, kCanBeUsed, state == kNothing ? 1u : 0u);
        // Is a film watched, with only one user at this console?
        const auto IsAloneInFilm = [&] {
            return Load16(TlsSlot(ctx, kGame) + 320) == kSavedFilm && Load16(TlsSlot(ctx, tls::kPlayerMappingGlobals) + 180) == 1;
        };
        // Can a clip be recorded? Only of a multiplayer game, from here on there must be something left of the film, and some user must have
        // room for it
        const auto CanRecord = [&] {
            if (!True(Call(ctx, base, game_in_progress)) || Load32(TlsSlot(ctx, kGame) + 16) != kMultiplayer || !IsAloneInFilm()
                || Call(ctx, base, game_or_film_position_get) != kNone)
                return false;
            const uint32_t ticksLeft = Call(ctx, base, film_get_ticks_left);
            return ticksLeft != 0 && Call(ctx, base, user_find_who_may_keep_films) != kNone;
        };
        // One button after the other
        for (uint32_t button = Call(ctx, base, widget_find_child_by_type, buttons, widgets::kLine); button != 0; button = Call(ctx, base,
            widget_get_next_line, button, 1u))
        {
            const uint32_t line = CallMethod(ctx, base, button, kGetLine), nameAt = frame.Address(0);
            if (line == kNone || !True(CallMethod(ctx, base, data, kGetText, line, menu::kItem, nameAt)))
                continue;
            // Hide all its signs, then show the right one. A sign has the name of what the button does
            for (uint32_t sign = Call(ctx, base, widget_find_child_by_type, button, widgets::kPicture); sign != 0;
                 sign = Call(ctx, base, widget_find_child_by_type_second_list, sign, widgets::kPicture))
                if (Load32(sign + 64) != menu::kHilite)
                    Call(ctx, base, widget_set_visible, sign, 0u);
            if (const uint32_t sign = Call(ctx, base, widget_find_child, button, widgets::kPicture, Load32(nameAt)); sign != 0)
                Call(ctx, base, widget_set_visible, sign, 1u);

            // While a clip is made, only one button can be used: the one that ends that
            const auto Is = [&](uint32_t name) { return Load32(nameAt) == name; };
            const auto Allow = [&](bool canBeUsed) { CallMethod(ctx, base, button, kCanBeUsed, canBeUsed ? 1u : 0u); };
            switch (state)
            {
            case kNothing:
                // (No second screenshot while one is being stored)
                if (Is(menu::kTakeScreenshot))
                {
                    const uint32_t helper = Load32(kNetworkHelper);
                    Allow(helper == 0 || Load32(helper + 3020) == 0);
                }
                break;
            case 1:
            case 2:
            case kIsRecorded:
            case 5:
            case 15:
                Allow(false);
                break;
            case kRecords:
                Allow(Is(menu::kStopRecording));
                break;
            case kPreview:
                Allow(Is(menu::kEndPreview) && int32_t(Load32(kFilmTick)) > int32_t(Call(ctx, base, game_or_film_position_get)));
                break;
            }
            // Some buttons have conditions of their own. To the part of the film before or after: only if there is one
            if (Is(menu::kSkipBack) && !True(Call(ctx, base, film_has_chapter, 1u)))
                Allow(false);
            if (Is(menu::kSkipForward) && !True(Call(ctx, base, film_has_chapter, 2u)))
                Allow(false);
            if (Is(menu::kRecordClip) && !CanRecord())
                Allow(false);
            if (Is(menu::kTakeScreenshot) && (!True(Call(ctx, base, game_in_progress)) || !IsAloneInFilm()))
                Allow(false);
            if (Is(menu::kReplayFilm) && Load32(TlsSlot(ctx, kGame) + 16) == kCampaign)
                Allow(false);
        }
    }
    // Show the explanation of the button that has the light
    if (const uint32_t list = Call(ctx, base, widget_find_child, screen, widgets::kList, menu::kButtonList); list != 0)
    {
        const uint32_t firstLine = Load32(list + 284), dataLine = Call(ctx, base, menu_list_get_data_line, list);
        Call(ctx, base, screen_show_text_from_list, screen, menu::kStatus, firstLine, dataLine, menu::kItem);
    }
    // A clip has just been recorded: open the page for it, and close this one
    if (Load32(screen + kStateBefore) != kIsRecorded && state == kIsRecorded)
        if (const uint32_t memory = Call(ctx, base, menu_memory_allocate, 60u); memory != 0)
        {
            const uint32_t window = Call(ctx, base, screen_get_window, screen);
            Call(ctx, base, screen_request_construct, memory, menu::kSavedFilmSnippet, kMostUsers, window, menu::kTopMost);
            Call(ctx, base, menu_message_post, memory);
            CallMethod(ctx, base, screen, kClose, 0u, 1u);
        }
    uint32_t answer = Call(ctx, base, session_seconds_get, 0u);
    if (True(answer))
        answer = CallMethod(ctx, base, screen, kClose, 0u, 1u);
    Store32(screen + kStateBefore, state);
    return answer;
})

// Takes the buttons from the bar that don't fit: play or stand still, record or end the recording.
//   In:  r3 screen: the bar {.., +404 its lists, .., +532 how many}
//   Out: r3 = nothing of use
H3_REPLACE_INT(824DEC48, film_bar_choose_buttons, {
    const uint32_t screen = ctx.r3.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 32);
    constexpr uint32_t kLists = 404, kListCount = 532;  // of the screen
    constexpr uint32_t kShowAll = 92, kHide = 96;       // functions of a list
    enum : uint32_t { kRecords = 3, kIsRecorded = 4, kPlaysPreview = 6, kLastState = 15 };
    uint32_t buttons = 0;
    for (uint32_t i = 0; int32_t(i) < int32_t(Load32(screen + kListCount)); ++i)
    {
        buttons = Load32(screen + kLists + i * 4);
        if (Load32(buttons + 4) == menu::kSavedFilmControlButtons)
            break;
        buttons = 0;
    }
    if (buttons == 0)
        return 0;
    const uint32_t clip = Call(ctx, base, film_clip_get_state);
    CallMethod(ctx, base, buttons, kShowAll);
    const auto Hide = [&](uint32_t button) { CallMethod(ctx, base, buttons, kHide, menu::kItem, button); };
    Hide(menu::kTakeScreenshotUpload);
    Hide(menu::kTakeScreenshotDisabled);
    // Of "play", "stand still" and "from the beginning" only one is right
    const bool isAtEnd = Load32(kFilmFile) != 0 || Load32(kFilmLastTick) == Load32(kFilmFileTick);
    if (isAtEnd)
    {
        Hide(menu::kPauseFilm);
        Hide(menu::kPlayFilm);
    }
    else
    {
        Hide(Real(kFilmSpeed) > 0.0 ? menu::kPlayFilm : menu::kPauseFilm);
        Hide(menu::kReplayFilm);
    }
    // Of "record", "end the recording" and "end the preview", too
    if (clip > kLastState)
        return 0;
    const bool isRecorded = clip == kRecords || clip == kIsRecorded;
    if (isRecorded || clip == kPlaysPreview)
        Hide(menu::kRecordClip);
    if (!isRecorded)
        Hide(menu::kStopRecording);
    if (clip != kPlaysPreview)
        Hide(menu::kEndPreview);
    return 0;
})

// A button was pressed while the bar for a film is seen: some close it, one goes on to the film.
//   In:  r3 screen: the bar
//        r4 event: what happened: {.., +28 which button}
//   Out: r3 = 1 if it was used
// (name unconfirmed)
H3_REPLACE_INT(824DEEB8, film_bar_handle_event, {
    const uint32_t screen = ctx.r3.u32, event = ctx.r4.u32;
    GuestFrame frame(ctx, base, 48);
    constexpr uint32_t kClose = 192;  // a function of the page
    switch (Load32(event + menu_events::kButton))
    {
    case menu_events::kB:
    case menu_events::kX:
        // Close the bar. Not while a clip is made: then it stays
        if (Call(ctx, base, film_clip_get_state) == 0)
            CallMethod(ctx, base, screen, kClose, 0u, 1u);
        return 1;
    case menu_events::kStart:
        CallMethod(ctx, base, screen, kClose, 0u, 1u);
        break;
    case 16:
    case 17:
        // The last two belong to the film
        return 0;
    default:
        break;
    }
    return Call(ctx, base, screen_press_button, screen, event);
})
