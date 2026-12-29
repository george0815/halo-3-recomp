// Functions for the parts of menus ("widgets"): updating and drawing them, finding one by its name, their lists of data and colors.
//
// A widget is {functions, .., +8 kind, +12 to +15 settings (one byte each), .., +28 what is inside it, .., +40 the next one, ..}.
// Its functions are called by their place in the list: 20 which line of a list it shows, 28 is it usable, 60 is it chosen...
//
// They call other functions of the game or change its memory, in the same order as the original.
// H3Native/README.md explains how to read these functions; names are guesses.

#include "game/game_state_layout.h"
#include "interface/widget_kinds.h"
#include "objects/call_helpers.h"
#include "replace.h"
#include "types/menu_names.h"
#include "types/string_names.h"
#include "types/variables_levels.h"
#include "types/variables_menus.h"

#include <cstdint>

namespace menu = h3::native::menu;  // the game's own names of menus, their parts and texts
namespace widgets = h3::native::interface::widgets;  // the kinds of the parts of a menu page

H3_GAME_FUNCTION(820807A0, game_is_playback);
H3_GAME_FUNCTION(82277EE8, engine_has_teams);
H3_GAME_FUNCTION(82482A48, triple_value_get);
H3_GAME_FUNCTION(824842C0, widget_color_apply);
H3_GAME_FUNCTION(82485FB0, screen_update_and_check_user);
H3_GAME_FUNCTION(82487B68, wavy_line_make_points);
H3_GAME_FUNCTION(82487E10, hud_build_ring_quads);
H3_GAME_FUNCTION(82488FA0, camera_list_color_lines);
H3_GAME_FUNCTION(82489200, player_list_build_same);
H3_GAME_FUNCTION(8248A580, widget_refresh_inside);
H3_GAME_FUNCTION(8248B648, widget_find_own_screen);
H3_GAME_FUNCTION(8248B738, widget_find_own_list);
H3_GAME_FUNCTION(8248B7A0, widget_find_list);
H3_GAME_FUNCTION(8248B8D8, widget_get_corners);
H3_GAME_FUNCTION(8248BFA0, widget_find_child);
H3_GAME_FUNCTION(8248C070, widget_find_child_by_type);
H3_GAME_FUNCTION(8248C1E8, widget_get_next_line);
H3_GAME_FUNCTION(82492C20, text_widget_draw);
H3_GAME_FUNCTION(8249FEC8, visor_ring_piece_draw);
H3_GAME_FUNCTION(824E2A98, list_widget_get_data);
H3_GAME_FUNCTION(824E43E8, hud_animation_position_get);
H3_GAME_FUNCTION(824E4AE8, user_interface_project_point);
H3_GAME_FUNCTION(824E70C0, menu_picture_draw);
H3_GAME_FUNCTION(8258DEF0, memory_move);  // memmove
H3_GAME_FUNCTION(8258E090, memory_copy);  // memcpy

namespace
{
    using namespace h3::native::objects::call_helpers;
    using namespace h3::native::vars;
    namespace names = h3::native::names;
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


    // What is inside a widget, one after the other, without texts; the next one is looked up only after `Do`
    template <class Function>
    uint32_t ForEachInside(PPCContext& ctx, uint8_t* base, uint32_t widget, Function Do)
    {
        uint32_t inside = 0;
        for (inside = Call(ctx, base, triple_value_get, widget + 28); inside != 0; inside = Call(ctx, base, triple_value_get, inside + 40))
            if (Load32(inside + 8) != widgets::kScreen)
                Do(inside);
        return inside;
    }

    // The data of a tag, by its number
    uint32_t TagOf(uint32_t tag) { return Load32(Load32(kTagAddresses) + (tag & 0xFFFF) * 8 + 4); }
}

// Finds the line "start game" in a lobby's list.
//   In:  r3 the lobby's screen
//   Out: r3 = its widget, or 0
// (name unconfirmed)
H3_REPLACE_INT(82487148, lobby_find_start_line, {
    constexpr uint32_t kGetLine = 20, kGetName = 52;  // names; functions
    const uint32_t list = Call(ctx, base, widget_find_child, ctx.r3.u32, widgets::kList, menu::kLobbyList);
    // The list and its data; without them there is no such line
    if (list == 0)
        return 0;
    const uint32_t data = Call(ctx, base, list_widget_get_data, list);
    if (data == 0)
        return 0;
    GuestFrame frame(ctx, base, 64);
    const uint32_t nameAt = frame.Address(0);
    for (uint32_t line = Call(ctx, base, widget_find_child_by_type, list, widgets::kLine); line != 0; line = Call(ctx, base,
        widget_get_next_line, line, 1u))
    {
        const uint32_t number = CallMethod(ctx, base, line, kGetLine);
        if (True(CallMethod(ctx, base, data, kGetName, number, names::kName, nameAt)) && Load32(nameAt) == menu::kStartGame)
            return line;
    }
    return 0;
})

// Calls a function that was kept together with what it needs.
//   In:  r3 {.., +12 what it needs, +16 the function}
//   Out: r3 is what it answers
// (name unconfirmed)
H3_REPLACE_INT(824874C0, callback_call, { return CallIndirect(ctx, base, Load32(ctx.r3.u32 + 16), Load32(ctx.r3.u32 + 12)); })

// Replaces a special letter at the beginning of a text by the text that it stands for, such as the picture of a button by the button's
// letter.
//   In:  r4 the letter (2 bytes); r5 the text, beginning with it; r6 how many letters fit
//   Out: r3 = 1, or 0 when the letter stands for nothing
// (name unconfirmed)
H3_REPLACE_INT(82487638, text_replace_special_letter, {
    constexpr uint32_t kMost = 1024;
    const uint32_t letter = ctx.r4.u32 & 0xFFFF, text = ctx.r5.u32, room = ctx.r6.u32;
    uint32_t source = 0;
    for (int32_t i = 0; source == 0 && i < int32_t(Load32(kFillInCount)); ++i)
        if (const uint32_t each = Load32(kFillInCount + 4 + uint32_t(i) * 8); Load16(each + 8) == letter)
            source = each;
    // Nothing stands for this letter
    if (source == 0)
        return 0;
    GuestFrame frame(ctx, base, 2096);
    const uint32_t meaning = frame.Address(0);
    Store16(meaning, 0);
    // Let the source write what it means at the moment
    if (!True(CallMethod(ctx, base, source, 8, meaning, kMost)))
        return 0;
    const auto Length = [&](uint32_t of, uint32_t most) {
        uint32_t length = 0;
        while (length < most && Load16(of + length * 2) != 0)
            ++length;
        return int32_t(length);
    };
    int32_t added = Length(meaning, kMost);
    const int32_t length = Length(text, room), most = int32_t(room);
    // Nothing: take the letter out. One letter: just exchange it
    if (added == 0)
        Call(ctx, base, memory_move, text, text + 2, uint32_t(length) * 2);
    else if (added == 1)
        Store16(text, Load16(meaning));
    else
    {
        // Make room for it, and leave away what doesn't fit
        if (length + added > most)
            added = most - length;
        const int32_t rest = length - 1 > most - added ? most - added : length - 1;
        if (rest > 0)
            Call(ctx, base, memory_move, text + uint32_t(added) * 2, text + 2, uint32_t(rest) * 2);
        Call(ctx, base, memory_copy, text, meaning, uint32_t(added) * 2);
        Store16(text + uint32_t(length + added - 1) * 2, 0);
    }
    return 1;
})

// Draws the glowing ring in the display inside of the helmet, while the display starts: 50 pieces.
//   In:  nothing
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(82487FD0, visor_ring_draw, {
    constexpr uint32_t kPieces = 50;  // slot: {the display's tag, .., +8 the time, ..}
    const uint32_t display = TlsSlot(ctx, tls::kCortanaEffect), tag = Load32(display);
    uint32_t result = ctx.r3.u32;
    // No display is starting now
    if (tag == kNone)
        return result;
    const uint32_t definition = TagOf(tag), animations = Load32(definition + 96);
    if (Load32(definition + 92) == 0 || animations == 0 || Load32(animations + 24) == 0)
        return result;
    GuestFrame frame(ctx, base, 6960);
    const uint32_t place = frame.Address(0), more = frame.Address(8), points = frame.Address(32), strip = frame.Address(688);
    // How large is the ring at this moment, and how much of it is gone already? (first number: gone, second: size)
    result = Call(ctx, base, hud_animation_position_get, Load32(animations + 28), Load32(display + 8), place, more, more);
    const double size = Real(place + 4);
    if (!(size > Real(kZero)))
        return result;
    const uint32_t settings = Load32(kDisplaySettings);
    // (without a picture or a way to draw it there is no ring)
    if (settings == 0 || Load32(settings + 236) == kNone || Load32(settings + 220) == kNone)
        return result;
    const double gone = Real(place);
    for (uint32_t i = 0; i < kPieces; ++i)
    {
        // Each piece is a small strip with four corners
        Store32(strip + 44, kNone);
        Call(ctx, base, wavy_line_make_points, i, points);
        Call(ctx, base, hud_build_ring_quads, points, strip);
        ctx.f1.f64 = gone;
        ctx.f2.f64 = size;
        result = Call(ctx, base, visor_ring_piece_draw, i, kPieces, 0u, 0u, strip);
    }
    return result;
})

// Gives the lines of the list of players that a camera can follow their colors: the player's own, or the team's.
//   In:  r3 the screen {.., +6792 the list's data}
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(82488FA0, camera_list_color_lines, {
    constexpr uint32_t kGetLine = 20, kGetNumber = 44;  // names; functions
    const uint32_t screen = ctx.r3.u32, list = Call(ctx, base, widget_find_child, screen, widgets::kList, menu::kCameraList);
    if (list == 0 || Load32(screen + 6792) == 0)
        return list;
    GuestFrame frame(ctx, base, 80);
    const uint32_t colorAt = frame.Address(0);
    // Go through the lines that are seen
    uint32_t line = Call(ctx, base, widget_find_child_by_type, list, widgets::kLine);
    while (line != 0)
    {
        if (const uint32_t picture = Call(ctx, base, widget_find_child, line, widgets::kPicture, menu::kBaseColor); picture != 0)
        {
            // Which color does the list's data give for this line?
            const uint32_t which = True(Call(ctx, base, engine_has_teams)) ? menu::kTeamColor : menu::kBaseColor;
            Store32(colorAt, kNone);
            const uint32_t number = CallMethod(ctx, base, line, kGetLine);
            if (True(CallMethod(ctx, base, Load32(screen + 6792), kGetNumber, number, which, colorAt)))
            {
                const uint32_t hasTeams = Call(ctx, base, engine_has_teams);
                Call(ctx, base, widget_color_apply, picture, Load32(colorAt), hasTeams);
            }
        }
        line = Call(ctx, base, widget_get_next_line, line, 1u);
    }
    return line;
})

// Updates the screen from which a dead player, or somebody who watches a film, chooses whom to follow. Closes it when nobody needs it any
// more.
//   In:  r3 the screen {.., +249 (byte), .., +6792 its list of players, +6796 which user}; r4 passed on
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(824890B0, camera_screen_update, {
    const uint32_t screen = ctx.r3.u32;
    const auto OfUser = [&](uint32_t place) {
        const uint32_t user = Load32(screen + 6796);
        return user != kNone ? Load32(TlsSlot(ctx, tls::kPlayerMappingGlobals) + (user + place) * 4) : kNone;
    };
    GuestFrame frame(ctx, base, 32);
    // Whom does this user follow now?
    const uint32_t player = OfUser(46);
    // Update the page as every page, then its list of players
    Store8(screen + 249, 0);
    Call(ctx, base, screen_update_and_check_user, screen, ctx.r4.u32);
    if (const uint32_t players = Load32(screen + 6792); players != 0)
        Call(ctx, base, player_list_build_same, players, player);
    const uint32_t isFilm = Call(ctx, base, game_is_playback);
    // It stays open in a film, and as long as the user has no character of their own
    if (player != kNone && (True(isFilm) || OfUser(50) == kNone))
        return isFilm;
    // Otherwise close it
    return CallMethod(ctx, base, screen, 192, 0u, 1u);
})

// Shows the present data in the screen from which one chooses whom to follow.
//   In:  r3 the screen; r4 passed on
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(82489198, camera_screen_refresh, {
    const uint32_t screen = ctx.r3.u32;
    GuestFrame frame(ctx, base, 16);
    Call(ctx, base, widget_refresh_inside, screen, ctx.r4.u32);
    return Call(ctx, base, camera_list_color_lines, screen);
})

// Reads an entry of a list of players.
//   In:  r3 list {.., +268 how many, +272 the players, 8 bytes each}; r4 which one; r5 where to put it
//   Out: r3 = 1, or 0 when there is no such entry
// (name unconfirmed)
H3_REPLACE_INT(824892E8, player_list_get, {
    const uint32_t list = ctx.r3.u32, which = ctx.r4.u32;
    if (int32_t(which) < 0 || int32_t(which) >= int32_t(Load32(list + 268)))
        return 0;
    for (uint32_t i = 0; i < 8; ++i)
        Store8(ctx.r5.u32 + i, Load8(list + 272 + which * 8 + i));
    return 1;
})

// Tells how many entries a list of players has.
//   In:  r3 the list
//   Out: r3 = how many
// (name unconfirmed)
H3_REPLACE_INT(82489568, player_list_get_count, { return Load32(ctx.r3.u32 + 268); })

// Tells whether a widget can be used at all.
//   In:  r3 the widget
//   Out: r3 = 1 or 0
// (name unconfirmed)
H3_REPLACE_INT(824898B8, widget_is_enabled, { return Load8(ctx.r3.u32 + 13); })

// Sets whether a widget, and everything inside it, can be used.
//   In:  r3 the widget; r4 (byte) 1 or 0
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(824898C0, widget_enable_with_inside, {
    const uint32_t widget = ctx.r3.u32, isEnabled = ctx.r4.u32;
    GuestFrame frame(ctx, base, 32);
    Store8(widget + 13, isEnabled);
    return ForEachInside(ctx, base, widget, [&](uint32_t inside) { CallMethod(ctx, base, inside, 32, isEnabled); });
})

// Gives which line of its list a widget belongs to.
//   In:  r3 the widget
//   Out: r3 = the line, or NONE when it isn't in a list
// (name unconfirmed)
H3_REPLACE_INT(82489B58, widget_get_line, {
    const uint32_t list = Call(ctx, base, widget_find_list, ctx.r3.u32);
    return list != 0 ? CallMethod(ctx, base, list, 20) : kNone;
})

// Lets everything inside a widget do its part of a step, such as going on with animations.
//   In:  r3 the widget
//        r4 time: the time of the menus
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(8248A510, widget_update_inside, {
    const uint32_t time = ctx.r4.u32;
    GuestFrame frame(ctx, base, 32);
    uint32_t inside = Call(ctx, base, triple_value_get, ctx.r3.u32 + 28), result = inside;
    while (inside != 0)
    {
        // It may go away while it does that
        const uint32_t next = result = Call(ctx, base, triple_value_get, inside + 40);
        if (Load32(inside + 8) != widgets::kScreen)
            result = CallMethod(ctx, base, inside, 92, time);
        inside = next;
    }
    return result;
})

// Lets everything inside a widget show the present data, if the widget is there at all.
//   In:  r3 the widget {.., +12 (byte) it is there}; r4 passed on
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(8248A580, widget_refresh_inside, {
    const uint32_t widget = ctx.r3.u32, given = ctx.r4.u32;
    if (Load8(widget + 12) == 0)
        return widget;
    GuestFrame frame(ctx, base, 32);
    return ForEachInside(ctx, base, widget, [&](uint32_t inside) { CallMethod(ctx, base, inside, 96, given); });
})

// Chooses the animation that a widget plays all the time: it depends on whether it is chosen and whether it can be used.
//   In:  r3 the widget
//   Out: r3 = 0 chosen, 1 not chosen; + 2 when it can't be used, or + 4 when it is also marked; 28 and 29 while the screen shows a message
// (name unconfirmed)
H3_REPLACE_INT(8248A6D8, widget_choose_steady_animation, {
    constexpr uint32_t kIsUsable = 28, kIsChosen = 60, kGetLine = 128;  // functions
    const uint32_t widget = ctx.r3.u32, screen = Call(ctx, base, widget_find_own_list, widget);
    if (screen != 0 && Load32(screen + 312) != 0)
        return True(CallMethod(ctx, base, widget, kIsChosen)) ? 28 : 29;
    bool isChosen = True(CallMethod(ctx, base, widget, kIsChosen));
    const uint32_t kind = Load32(widget + 8);
    if (!isChosen && kind != widgets::kList && screen != 0 && (Load32(screen + 200) & 64) != 0)
    {
        // In some screens a line counts as chosen because of its place
        const uint32_t list = kind == widgets::kLine ? widget : Call(ctx, base, widget_find_list, widget);
        if (list != 0)
        {
            const uint32_t line = Load32(screen + 296) - Load32(screen + 304);
            isChosen = CallMethod(ctx, base, list, kGetLine) == line;
        }
    }
    const uint32_t other = isChosen ? 0 : 1;
    if (!True(CallMethod(ctx, base, widget, kIsUsable)))
        return other + 2;
    return Load8(widget + 15) != 0 ? other + 4 : other;
})

// Gives one of a widget's sets of animations.
//   In:  r3 the widget; r4 which one
//   Out: r3 = the tag's data, or 0
// (name unconfirmed)
H3_REPLACE_INT(8248B390, widget_get_animation, {
    const uint32_t which = ctx.r4.u32, definition = CallMethod(ctx, base, ctx.r3.u32, 36), set = Load32(definition + 48);
    if (set == kNone)
        return 0;
    const uint32_t tag = Load32(TagOf(set) + which * 16 + 12);
    return tag != kNone ? TagOf(tag) : 0;
})

// Begins the description of what is to be drawn for a widget: its kind, its four corners on the screen, and its color.
//   In:  r3 the widget {.., +136 how far away}; r4 where to put it {kind, +4 bits: 32 something inside is chosen, +8 four corners {x, y},
//        +40 color}; r5 the screen's area; r6 the color; r7, r8 and r9 passed on
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(8248B420, widget_describe_drawing, {
    constexpr uint32_t kChosen = 32;
    const uint32_t widget = ctx.r3.u32, out = ctx.r4.u32, area = ctx.r5.u32, color = ctx.r6.u32, seventh = ctx.r7.u32, eighth = ctx.r8.u32;
    const uint32_t ninth = ctx.r9.u32;
    GuestFrame frame(ctx, base, 112);
    const uint32_t point = frame.Address(0), scratch = frame.Address(16);
    Store32(out, Load32(widget + 8));
    CallMethod(ctx, base, widget, 40, scratch);
    Call(ctx, base, widget_get_corners, widget, out + 8, seventh, eighth, ninth);
    const uint32_t depth = Load32(widget + 136);
    for (uint32_t corner = out + 8; corner != out + 40; corner += 8)
    {
        // Each corner is moved to its place on the bent display, as far away as the widget is
        Copy(point, corner, 8);
        Store32(point + 8, depth);
        Call(ctx, base, user_interface_project_point, point, area);
        Copy(corner, point, 8);
    }
    Store32(out + 40, color);
    Store32(out + 4, 0);

    // Go to the innermost text, which knows whether it is chosen
    uint32_t text = Call(ctx, base, widget_find_own_screen, widget), result = text;
    bool isChosen = false;
    while (text != 0)
    {
        result = Call(ctx, base, widget_find_own_screen, text);
        if (result == text)
        {
            isChosen = Load8(text + 221) != 0;
            break;
        }
        text = result;
    }
    Store32(out + 4, isChosen ? Load32(out + 4) | kChosen : Load32(out + 4) & ~kChosen);
    return result;
})

// Draws one of the things in a menu's list: a text, a picture, or a group.
//   In:  r4 the thing {kind, +4 bits: 32 it is chosen, ..}; r5 the screen's area; r6 (byte) 1: only what is chosen
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(8248B540, menu_thing_draw, {
    enum Kind : uint32_t { kText = 0, kPicture = 1, kGroup = 2 };
    const uint32_t thing = ctx.r4.u32, area = ctx.r5.u32;
    // (this time only what is chosen is drawn)
    if (True(ctx.r6.u32) && (Load32(thing + 4) & 32) == 0)
        return ctx.r3.u32;
    switch (Load32(thing))
    {
        case kText: return Call(ctx, base, text_widget_draw, thing, area);
        case kPicture: return Call(ctx, base, menu_picture_draw, thing, area);
        case kGroup:
        {
            // As a picture of its own {1, 2, corners, color, .., picture, .., 0, 0, 3, which part of it}
            GuestFrame frame(ctx, base, 96);
            const uint32_t picture = frame.Address(0);
            Store32(picture, kPicture);
            Copy(picture + 8, thing + 8, 32);
            Store32(picture + 40, Load32(thing + 40));
            Store32(picture + 56, Load32(thing + 120));
            Store32(picture + 4, 2);
            Copy(picture + 64, kZero, 4);
            Copy(picture + 60, kZero, 4);
            Store32(picture + 68, 3);
            Store32(picture + 72, kNone);
            return Call(ctx, base, menu_picture_draw, picture, area);
        }
        default: return ctx.r3.u32;
    }
})
