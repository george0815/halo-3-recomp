// Functions for the texts and pictures of menus: finding out what a text says or which picture is shown, and drawing a picture.
//
// A widget is {functions, .., +8 kind, +12 (byte) is it there, .., +28 what is inside it, .., +40 the next one, ..}. Its functions are
// called by their place in the list: 20 which line of a list it shows, 28 can it be used, 36 its definition, 60 is it chosen, 128 its
// writer (what draws its text), 132 its picture. A menu's data has functions as well: 24 the first line, 28 the next one after a line,
// 32 the one before, 44 to 52 a number, a text or a text's name out of a line, by name.
//
// They call other functions of the game or change its memory, in the same order as the original.
// H3Native/README.md explains how to read these functions; names are guesses.

#include "game/game_state_layout.h"
#include "game_function.h"
#include "interface/widget_kinds.h"
#include "objects/call_helpers.h"
#include "replace.h"
#include "types/menu_names.h"
#include "types/graphics_names.h"
#include "types/variables_drawing.h"
#include "types/variables_levels.h"
#include "types/variables_menus.h"

#include <cmath>
#include <cstdint>

H3_GAME_FUNCTION(8248BFA0, widget_find_child);

namespace menu = h3::native::menu;  // the game's own names of menus, their parts and texts
namespace widgets = h3::native::interface::widgets;  // the kinds of the parts of a menu page

H3_GAME_FUNCTION(82089550, user_interface_shared_globals_get);
H3_GAME_FUNCTION(8214C8A8, render_target_choose);
H3_GAME_FUNCTION(8214C918, drawing_table_find_entry);
H3_GAME_FUNCTION(82151DF0, render_set_view_part);
H3_GAME_FUNCTION(82152178, device_set_rectangle);
H3_GAME_FUNCTION(8217F118, textures_clear_all);
H3_GAME_FUNCTION(82184910, device_forget_choices);
H3_GAME_FUNCTION(821896F8, video_size_is_expected);
H3_GAME_FUNCTION(82190190, vertices_scale);
H3_GAME_FUNCTION(821902A0, screen_picture_draw);
H3_GAME_FUNCTION(821AB008, wide_text_append);
H3_GAME_FUNCTION(821BF810, texts_have_name);
H3_GAME_FUNCTION(821BFA40, text_list_read);
H3_GAME_FUNCTION(822A5EB8, bitmap_get_sequence_sprite_bounds);
H3_GAME_FUNCTION(823672A0, packet_colors_set);
H3_GAME_FUNCTION(824470D0, video_mode_get);
H3_GAME_FUNCTION(82456670, screen_make_blurred_copy);
H3_GAME_FUNCTION(82482A48, triple_value_get);
H3_GAME_FUNCTION(82484D20, wide_text_print_1024);
H3_GAME_FUNCTION(82488AB0, interface_get_scale);
H3_GAME_FUNCTION(82488B10, screen_update_aspect_scale);
H3_GAME_FUNCTION(82488C80, screen_update_safe_scale);
H3_GAME_FUNCTION(8248A510, widget_update_inside);
H3_GAME_FUNCTION(8248A580, widget_refresh_inside);
H3_GAME_FUNCTION(8248A6D8, widget_choose_steady_animation);
H3_GAME_FUNCTION(8248B648, widget_find_own_screen);
H3_GAME_FUNCTION(8248B738, widget_find_own_list);
H3_GAME_FUNCTION(8248B7A0, widget_find_list);
H3_GAME_FUNCTION(8248B870, widget_get_defined_rectangle);
H3_GAME_FUNCTION(8248B8D8, widget_get_corners);
H3_GAME_FUNCTION(8248BDF8, widget_has_focus);
H3_GAME_FUNCTION(8248C070, widget_find_child_by_type);
H3_GAME_FUNCTION(8248C120, widget_find_child_by_type_second_list);
H3_GAME_FUNCTION(824A6678, dynamic_picture_get);
H3_GAME_FUNCTION(824E28B8, menu_list_has_more_before);
H3_GAME_FUNCTION(824E2958, menu_list_has_more_after);
H3_GAME_FUNCTION(824E2A98, list_widget_get_data);
H3_GAME_FUNCTION(824E2C78, menu_list_get_data_line);
H3_GAME_FUNCTION(824E4AE8, user_interface_project_point);
H3_GAME_FUNCTION(824E5518, text_widget_set_by_name);
H3_GAME_FUNCTION(824E5FB0, text_widget_set);
H3_GAME_FUNCTION(824E6F98, bitmap_element_load);
H3_GAME_FUNCTION(8258F528, game_wcscmp);  // wcscmp
H3_GAME_FUNCTION(8258F570, game_wcschr);  // wcschr

namespace
{
    using namespace h3::native::objects::call_helpers;
    using namespace h3::native::vars;
    namespace objects = h3::native::objects;
    namespace tls = h3::native::game::tls;  // the list of each thread: where the parts of the game's state are
    namespace shaders = h3::native::shaders;
    namespace ppc = h3::native::cseries::ppc;
    using h3::native::Call;
    using h3::native::GuestFrame;
    using objects::Load16;
    using objects::Load32;
    using objects::Load8;
    using objects::Single;
    using objects::TlsSlot;

    constexpr uint32_t kFocusedList = menu::kFocusedList;          // a name that means: the list that the player has gone to
    constexpr uint32_t kLine = 20, kIsUsable = 28, kDefinition = 36, kIsChosen = 60, kGetText = 124, kWriter = 128;  // functions of widgets
    constexpr uint32_t kFirst = 24, kNext = 28, kPrevious = 32, kGetNumber = 44, kGetOwnText = 48, kGetName = 52;    // functions of data

    // Where a text came from: {how, +4 its name, +8 which line of the data}
    enum Source : uint32_t { kNowhere = 0, kFromTexts = 1, kFromData = 2 };

    // The data of a tag, by its number
    uint32_t TagOf(uint32_t tag) { return Load32(Load32(kTagAddresses) + (tag & 0xFFFF) * 8 + 4); }

    // The list that a widget takes its data from, by its name. 0 when there is none
    uint32_t FindOther(PPCContext& ctx, uint8_t* base, uint32_t group, uint32_t name)
    {
        if (name != kFocusedList)
            return Call(ctx, base, widget_find_child, group, widgets::kList, name);
        const uint32_t focused = Load8(group + 220) == 0 ? Load32(group + 216) : 0;
        return focused != 0 ? Call(ctx, base, widget_find_own_list, focused) : 0;
    }
}

// Tells whether a list has entries before the first one that is shown now, so that its arrow for "back" lights up.
//   In:  r3 the list
//   Out: r3 = 1 or 0
// (name unconfirmed)
H3_REPLACE_INT(824E28B8, menu_list_has_more_before, {
    const uint32_t list = ctx.r3.u32;
    GuestFrame frame(ctx, base, 32);
    const uint32_t line = Call(ctx, base, widget_find_child_by_type, list, widgets::kLine),
        data = Call(ctx, base, list_widget_get_data, list);
    const uint32_t first = line != 0 ? CallMethod(ctx, base, line, kLine) : kNone;
    return data != 0 && CallMethod(ctx, base, data, kPrevious, first) != kNone ? 1 : 0;
})

// Tells whether a list has entries after the last one that is shown now, so that its arrow for "on" lights up.
//   In:  r3 the list
//   Out: r3 = 1 or 0
// (name unconfirmed)
H3_REPLACE_INT(824E2958, menu_list_has_more_after, {
    const uint32_t list = ctx.r3.u32;
    GuestFrame frame(ctx, base, 48);
    const uint32_t data = Call(ctx, base, list_widget_get_data, list);
    uint32_t last = Call(ctx, base, widget_find_child_by_type, list, widgets::kLine);
    if (last == 0)
        return 0;
    // The last line that shows something
    for (;;)
    {
        const uint32_t next = Call(ctx, base, widget_find_child_by_type_second_list, last, widgets::kLine);
        if (next == 0 || CallMethod(ctx, base, next, kLine) == kNone)
            break;
        last = next;
    }
    if (data == 0)
        return 0;
    // Does the data have an entry behind the one that this line shows?
    const uint32_t functions = Load32(data), entry = CallMethod(ctx, base, last, kLine);
    return h3::native::CallIndirect(ctx, base, Load32(functions + kNext), data, entry) != kNone ? 1 : 0;
})

// Gives the entry of the data that a line of a list shows.
//   In:  r3 the list {.., +304 how many lines were scrolled away}; r4 which line, from 0
//   Out: r3 = the entry's number, or NONE
// (name unconfirmed)
H3_REPLACE_INT(824E2EB8, menu_list_get_entry, {
    const uint32_t list = ctx.r3.u32, line = ctx.r4.u32;
    GuestFrame frame(ctx, base, 48);
    const uint32_t data = Call(ctx, base, list_widget_get_data, list);
    int32_t left = int32_t(Load32(list + 304) + line);
    if (data == 0 || left >= int32_t(CallMethod(ctx, base, data, 20)))
        return kNone;
    // Some entries may be left out, so go from one to the next
    uint32_t entry = CallMethod(ctx, base, data, kFirst);
    for (; left > 0; --left)
        entry = CallMethod(ctx, base, data, kNext, entry);
    return entry;
})

// Updates a widget that shows a text: finds out what it says now, from the menu's data or the list of texts, and gives that to what draws
// it.
//   In:  r3 the widget {.., +188 the text's angle or color, +264 which list has the data, +268 the text's name}; r4 passed on
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(824E4E08, text_widget_update_text, {
    constexpr uint32_t kNumberText = 0x82000C80;  // "%d"
    constexpr uint32_t kMost = 1024;
    enum Flag : uint32_t { kLeft = 1u << 3, kRight = 1u << 4, kUpperCase = 1u << 6, kDataText = 1u << 7, kDataName = 1u << 8,
                kDataTextsName = 1u << 9,
                           kDataNumber = 1u << 10, kListsText = 1u << 11, kBracketsWhenChosen = 1u << 12, kTop = 1u << 15, kBottom = 1u << 16,
                           kNoWrapping = 1u << 18, kHasBrackets = 1u << 20 };
    const uint32_t widget = ctx.r3.u32;
    GuestFrame frame(ctx, base, 6336);
    // {how, name, line}; the text, 2 bytes per letter; the text with brackets; one of the brackets
    const uint32_t source = frame.Address(8), text = frame.Address(32), whole = frame.Address(2080), bracket = frame.Address(4128);
    const uint32_t valueAt = frame.Address(4);
    Call(ctx, base, widget_update_inside, widget, ctx.r4.u32);
    // It isn't seen: nothing to do
    if (Load8(widget + 12) == 0)
        return ctx.r3.u32;
    const uint32_t list = Call(ctx, base, widget_find_list, widget), screen = Call(ctx, base, widget_find_own_list, widget);
    const uint32_t definition = CallMethod(ctx, base, widget, kDefinition), flags = Load32(definition);

    // Some lines get brackets while they are chosen
    const bool wantsBrackets = (flags & kBracketsWhenChosen) != 0 && list != 0 && True(CallMethod(ctx, base, list, kIsChosen)) && screen != 0 &&
                               True(CallMethod(ctx, base, screen, kIsUsable));
    const uint32_t present = Load32(definition);
    const bool hadBrackets = (present & kHasBrackets) != 0;

    // Tell the writer how it should look {.., +4 bits, .., +12, .., +20 up or down, .., +28 left or right}
    const auto SetBit = [&](uint32_t bit, bool isSet) {
        const uint32_t writer = CallMethod(ctx, base, widget, kWriter);
        Store32(writer + 4, isSet ? Load32(writer + 4) | bit : Load32(writer + 4) & ~bit);
    };
    SetBit(1, (flags & kUpperCase) != 0);
    Store32(CallMethod(ctx, base, widget, kWriter) + 20, (present & kTop) != 0 ? 1 : (present & kBottom) != 0 ? 0 : 2);
    Store32(CallMethod(ctx, base, widget, kWriter) + 28, (flags & kLeft) != 0 ? 0 : (flags & kRight) != 0 ? 1 : 2);
    const uint32_t look = Load32(widget + 188);
    Store32(CallMethod(ctx, base, widget, kWriter) + 12, look);
    SetBit(4, (present & kNoWrapping) == 0);

    // Who has the texts for it?
    uint32_t owner = Call(ctx, base, triple_value_get, widget + 16);
    if (owner == 0)
        return ctx.r3.u32;
    if (Load32(Call(ctx, base, triple_value_get, widget + 16) + 8) == 4)
        owner = Call(ctx, base, triple_value_get, widget + 16);
    else
        owner = Call(ctx, base, widget_find_own_screen, widget);
    if (owner == 0)
        return ctx.r3.u32;

    Store16(text, 0);
    Store32(source, kNone);
    Store32(source + 4, kNone);
    Store32(source + 8, kNone);
    // Brackets change the text, so it is set again when they come or go
    const uint32_t isForced = wantsBrackets || hadBrackets ? 1 : 0;
    const auto SetFromTexts = [&](uint32_t name) { return True(Call(ctx, base, text_widget_set_by_name, widget, text, owner, name,
        isForced)); };
    const auto Set = [&](uint32_t how, uint32_t name) {
        Store32(source, how);
        Store32(source + 4, name);
        Call(ctx, base, text_widget_set, widget, text, source, isForced);
    };
    bool isDone = false;
    // The name can come from the list that it lies in
    if ((flags & kListsText) != 0 && list != 0)
        isDone = SetFromTexts(Load32(list + 252));
    if (!isDone)
    {
        // Which data, and which line of it? Another list can have it
        const uint32_t group = Call(ctx, base, widget_find_own_screen, widget), other = Load32(widget + 264), name = Load32(widget + 268);
        uint32_t data = 0, line = kNone;
        if (screen != 0)
        {
            data = Call(ctx, base, list_widget_get_data, screen);
            line = CallMethod(ctx, base, widget, kLine);
        }
        if (group != 0 && other != 0 && other != kNone)
            if (const uint32_t from = FindOther(ctx, base, group, other); from != 0)
            {
                data = Call(ctx, base, list_widget_get_data, from);
                line = Call(ctx, base, menu_list_get_data_line, from);
            }
        if (data != 0)
        {
            // The data can give a number, a text, or only the name of a text
            const auto NameFromData = [&] {
                Store32(valueAt, kNone);
                return True(CallMethod(ctx, base, data, kGetName, line, name, valueAt));
            };
            if ((flags & kDataNumber) != 0)
            {
                Store32(valueAt, 0);
                if (True(CallMethod(ctx, base, data, kGetNumber, line, name, valueAt)))
                {
                    Store32(source + 8, line);
                    Call(ctx, base, wide_text_print_1024, text, kNumberText, Load32(valueAt));
                    Set(kFromData, name);
                    isDone = true;
                }
            }
            if (!isDone && (flags & kDataText) != 0 && True(CallMethod(ctx, base, data, kGetOwnText, line, name, text)))
            {
                Store32(source + 8, line);
                Set(kFromData, name);
                isDone = true;
            }
            if (!isDone && (flags & kDataName) != 0 && NameFromData())
                isDone = SetFromTexts(Load32(valueAt));
            if (!isDone && (flags & kDataTextsName) != 0)
                if (const uint32_t globals = Call(ctx, base, user_interface_shared_globals_get); globals != 0
                    && Load32(globals + 28) != kNone) if (NameFromData()
                    && True(Call(ctx, base, texts_have_name, Load32(globals + 28), Load32(valueAt)))
                    && True(Call(ctx, base, text_list_read, Load32(globals + 28), Load32(valueAt), text))) {
                        Set(kFromTexts, Load32(valueAt));
                        isDone = true;
                    }
            // The data should have it but doesn't: show nothing
            if (!isDone && (flags & (kDataText | kDataName | kDataTextsName | kDataNumber)) != 0)
            {
                Set(kNowhere, name);
                isDone = true;
            }
        }
    }
    if (!isDone)
        isDone = SetFromTexts(Load32(widget + 268));

    if (!wantsBrackets)
    {
        Store32(definition, Load32(definition) & ~kHasBrackets);
        return ctx.r3.u32;
    }
    if (isDone)
    {
        // "[" text "]"
        const auto ReadBracket = [&](uint32_t name) {
            if (const uint32_t globals = Call(ctx, base, user_interface_shared_globals_get); globals != 0 && Load32(globals + 28) != kNone)
                Call(ctx, base, text_list_read, Load32(globals + 28), name, bracket);
        };
        const auto Append = [&](uint32_t what) {
            Call(ctx, base, wide_text_append, whole, what, kMost);
            Store16(whole + kMost * 2 - 2, 0);
        };
        Store16(whole, 0);
        Store16(bracket, 0);
        ReadBracket(menu::kListSelectionLeftBracket);
        Append(bracket);
        Append(text);
        Store16(bracket, 0);
        ReadBracket(menu::kListSelectionRightBracket);
        Append(bracket);
        Call(ctx, base, text_widget_set, widget, whole, source, isForced);
    }
    Store32(definition, Load32(definition) | kHasBrackets);
    return ctx.r3.u32;
})

// Lets a widget show one of the texts that its owner has.
//   In:  r3 the widget; r4 where to put the text; r5 who has the texts; r6 the text's name; r7 (byte) 1: also when it is the one that is
//        shown already
//   Out: r3 = 1, or 0 when there is no such text
// (name unconfirmed)
H3_REPLACE_INT(824E5518, text_widget_set_by_name, {
    const uint32_t widget = ctx.r3.u32, text = ctx.r4.u32, name = ctx.r6.u32, isForced = ctx.r7.u32;
    GuestFrame frame(ctx, base, 64);
    const uint32_t source = frame.Address(0);
    // Nothing is known yet about where the text comes from
    Store32(source, kNone);
    Store32(source + 4, kNone);
    Store32(source + 8, kNone);
    // Ask the owner for it
    if (name == kNone || name == 0 || !True(CallMethod(ctx, base, ctx.r5.u32, kGetText, name, text)))
        return 0;
    // It is remembered with the text, so that the same one isn't set again
    Store32(source + 4, name);
    Store32(source, kFromTexts);
    Call(ctx, base, text_widget_set, widget, text, source, isForced);
    return 1;
})

// Shows the present data in a text widget: only its color can change here.
//   In:  r3 the widget; r4 passed on
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(824E55B8, text_widget_refresh, {
    constexpr uint32_t kKeepsColor = 188, kSetColor = 12;  // functions of the owner and of the writer
    const uint32_t widget = ctx.r3.u32;
    GuestFrame frame(ctx, base, 16);
    Call(ctx, base, widget_refresh_inside, widget, ctx.r4.u32);
    if (const uint32_t owner = Call(ctx, base, widget_find_own_screen, widget); owner != 0 && !True(CallMethod(ctx, base, owner, kKeepsColor)))
    {
        const uint32_t writer = CallMethod(ctx, base, widget, kWriter);
        CallMethod(ctx, base, writer, kSetColor, kNone);
    }
    return ctx.r3.u32;
})

// Works out where a widget's text goes on the screen, and how large its letters are there.
//   In:  r3 the widget; r4 the screen's area; r5 (64-bit) how far it is moved, two floats; f1 and f2 where the widget is now, x and y; f3
//        how far away; f4 and f5 two sizes, half of whose sum is the letters' size; ninth argument to twelfth: where to put {how far
//        it is moved}, {the text's box}, {the widget's box}, {the letters' size}; each may be 0. A box is {left, right, top, bottom}
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(824E56C0, text_widget_get_screen_boxes, {
    ppc::FlushModeOff flushModeOff(ctx);
    const uint32_t widget = ctx.r3.u32, area = ctx.r4.u32, stack = ctx.r1.u32;
    const uint32_t moveOut = Load32(stack + 84), textOut = Load32(stack + 92), widgetOut = Load32(stack + 100), sizeOut = Load32(stack + 108);
    const uint32_t move = stack + 32;  // where the caller has room for the third argument
    Store64(move, ctx.r5.u64);
    const double x = ctx.f1.f64, y = ctx.f2.f64, depth = ctx.f3.f64, first = ctx.f4.f64, second = ctx.f5.f64;
    GuestFrame frame(ctx, base, 144);
    const uint32_t from = frame.Address(0), to = frame.Address(16), textBox = frame.Address(32), corners = frame.Address(48);

    const uint32_t definition = CallMethod(ctx, base, widget, kDefinition);
    // How far is it moved in all? As was given, and from the place that its definition says to where it is now
    const double moreX = Single(x - Real(definition + 16)), moreY = Single(y - Real(definition + 24));
    Call(ctx, base, widget_get_corners, widget, corners, 1u, 1u, 0u);
    StoreFloat(move, Single(Real(move) + moreX));
    StoreFloat(move + 4, Single(Real(move + 4) + moreY));
    const double size = Single(Single(first + second) * Real(kHalf));

    // The text's place in the widget {.., +80 x, +84 y}
    const uint32_t writer = CallMethod(ctx, base, widget, kWriter);
    const double left = Real(corners), top = Real(corners + 4), right = Real(corners + 24), bottom = Real(corners + 28);
    const double textX = Real(writer + 80), textY = Real(writer + 84);
    const auto Project = [&](double x0, double y0, double x1, double y1, uint32_t box) {
        StoreFloat(from, x0);
        StoreFloat(from + 4, y0);
        StoreFloat(from + 8, depth);
        StoreFloat(to, x1);
        StoreFloat(to + 4, y1);
        StoreFloat(to + 8, depth);
        Call(ctx, base, user_interface_project_point, from, area);
        Call(ctx, base, user_interface_project_point, to, area);
        Copy(box, from, 4);
        Copy(box + 4, to, 4);
        Copy(box + 8, from + 4, 4);
        Copy(box + 12, to + 4, 4);
    };
    Project(Single(textX + left), Single(textY + top), Single(textX + right), Single(textY + bottom), textBox);

    // How much larger or smaller things are at that distance
    const double width = Single(right - left);
    const double scale = width > Real(kZero) ? Single(Single(Real(textBox + 4) - Real(textBox)) / width) : Real(kOne);
    const double letters = Single(scale * size);
    // The widget itself, without the text's own place
    Project(left, top, right, bottom, corners);

    // Give what was asked for
    if (moveOut != 0)
        Store64(moveOut, Load64(move));
    if (textOut != 0)
        Copy(textOut, textBox, 16);
    if (widgetOut != 0)
        Copy(widgetOut, corners, 16);
    if (sizeOut != 0)
        StoreFloat(sizeOut, letters);
    return ctx.r3.u32;
})

// Gives a text to what draws a widget, unless it is shown already.
//   In:  r3 the widget {.., +200 where its present text came from, .., +212 bits}; r4 the text; r5 where it comes from {how, name, line};
//        r6 (byte) 1: in any case
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(824E5FB0, text_widget_set, {
    constexpr uint32_t kSetText = 4, kGetPresentText = 8;                 // functions of the writer
    constexpr uint32_t kHasTags = 1u << 3, kNeedsMore = 1u << 21;         // of the writer; of the widget
    const uint32_t widget = ctx.r3.u32, text = ctx.r4.u32, source = ctx.r5.u32;
    const bool isForced = True(ctx.r6.u32);
    GuestFrame frame(ctx, base, 64);
    const uint32_t how = Load32(source);
    bool isOther = how != Load32(widget + 200);
    if (!isOther && how == kNowhere)
        isOther = true;
    else if (!isOther && how == kFromTexts)
        isOther = Load32(source + 4) != Load32(widget + 204);
    else if (!isOther && how == kFromData)
    {
        // The data can change, so the texts themselves are compared
        isOther = Load32(source + 4) != Load32(widget + 204) || Load32(source + 8) != Load32(widget + 208);
        if (!isOther)
        {
            const uint32_t writer = CallMethod(ctx, base, widget, kWriter), present = CallMethod(ctx, base, writer, kGetPresentText);
            isOther = Call(ctx, base, game_wcscmp, text, present) != 0;
        }
    }
    if (!isOther && !isForced)
        return ctx.r3.u32;
    const uint32_t owner = Call(ctx, base, widget_find_own_screen, widget);
    if (owner == 0)
        return owner;

    // Something like <this> in it stands for something else
    uint32_t hasTags = 0;
    if (text != 0)
        if (const uint32_t begin = Call(ctx, base, game_wcschr, text, uint32_t('<')); begin != 0)
            hasTags = Call(ctx, base, game_wcschr, begin, uint32_t('>')) != 0 ? 1 : 0;
    CallMethod(ctx, base, CallMethod(ctx, base, widget, kWriter), kSetText, text, hasTags, Load32(owner + 200));
    const bool needsMore = (Load32(CallMethod(ctx, base, widget, kWriter) + 4) & kHasTags) != 0;
    Store32(widget + 212, needsMore ? Load32(widget + 212) | kNeedsMore : Load32(widget + 212) & ~kNeedsMore);
    Copy(widget + 200, source, 12);
    return ctx.r3.u32;
})

// Gives the text that a widget shows now.
//   In:  r3 the widget
//   Out: r3 = the text's address
// (name unconfirmed)
H3_REPLACE_INT(824E61A0, text_widget_get, {
    GuestFrame frame(ctx, base, 16);
    return CallMethod(ctx, base, CallMethod(ctx, base, ctx.r3.u32, kWriter), 8);
})

// Lets a widget show a text that isn't from a list of texts.
//   In:  r3 the widget; r4 the text, or 0: nothing changes
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(824E61E0, text_widget_set_own, {
    const uint32_t widget = ctx.r3.u32, text = ctx.r4.u32;
    if (text == 0)
        return widget;
    GuestFrame frame(ctx, base, 32);
    const uint32_t source = frame.Address(0);
    // It comes from nowhere: no name, no line. It is set even if it is the same
    Store32(source + 4, kNone);
    Store32(source + 8, kNone);
    Store32(source, kNowhere);
    return Call(ctx, base, text_widget_set, widget, text, source, 1u);
})

// Lets a widget show one of the texts that something else has.
//   In:  r3 the widget; r4 who has the texts, or 0; r5 the text's name
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(824E6228, text_widget_set_from, {
    constexpr uint32_t kSetOwnText = 140;
    const uint32_t widget = ctx.r3.u32, owner = ctx.r4.u32, name = ctx.r5.u32;
    GuestFrame frame(ctx, base, 2064);
    const uint32_t text = frame.Address(0);
    // Empty, in case nobody writes it
    Store16(text, 0);
    if (owner == 0)
        return 0;
    // Read the text, and give it to the widget as its own
    const uint32_t isFound = CallMethod(ctx, base, owner, kGetText, name, text);
    return True(isFound) ? CallMethod(ctx, base, widget, kSetOwnText, text) : isFound;
})

// Gives the rectangle of a widget that shows a picture: as large as the picture, or the part of it that is shown, and around its middle.
//   In:  r3 the widget {.., +184 and +186 (2 bytes each) which sequence and frame of the bitmap, .., +264 the bitmap}; r4 where to put it
//        {left, right, top, bottom}
//   Out: r3 = r4
// (name unconfirmed)
H3_REPLACE_INT(824E6580, picture_widget_get_rectangle, {
    constexpr uint32_t kGetPicture = 132, kHasOwnSize = 8;
    ppc::FlushModeOff flushModeOff(ctx);
    const uint32_t widget = ctx.r3.u32, out = ctx.r4.u32;
    GuestFrame frame(ctx, base, 80);
    const uint32_t safeScale = frame.Address(0), sizeScale = frame.Address(8);
    // Where it lies, and how large it is, as its definition says
    Call(ctx, base, widget_get_defined_rectangle, widget, out);
    if ((Load32(CallMethod(ctx, base, widget, kDefinition)) & kHasOwnSize) != 0)
        return out;
    const uint32_t picture = CallMethod(ctx, base, widget, kGetPicture);
    if (picture == 0)
        return out;
    // From points of the picture to points of the screen
    Call(ctx, base, screen_update_safe_scale);
    Copy(safeScale, kSafeAreaScale, 8);
    Call(ctx, base, interface_get_scale, Call(ctx, base, video_size_is_expected));
    Store64(sizeScale, ctx.r3.u64);
    const auto Scaled = [&](uint32_t size, uint32_t axis) {
        return Single(Single(Single(double(Short(size))) * Real(sizeScale + axis)) * Real(safeScale + axis));
    };

    // How much of the picture is shown? It is moved by half of its size
    double partX = Real(kOne), partY = Real(kOne);
    const uint32_t bitmaps = Load32(widget + 264), sequence = Load16(widget + 184), number = Load16(widget + 186);
    if (bitmaps != kNone && sequence != 0xFFFF && number != 0xFFFF)
        if (const uint32_t bitmap = TagOf(bitmaps); bitmap != 0 && int32_t(Load32(bitmap + 84)) > 0)
            if (const uint32_t part = Call(ctx, base, bitmap_get_sequence_sprite_bounds, bitmaps, sequence, number); part != 0)
            {
                partX = Single(Real(part + 4) - Real(part));
                partY = Single(Real(part + 12) - Real(part + 8));
                StoreFloat(out, -Single(Scaled(bitmap + 6, 0) * Real(kHalf) - Real(out)));
                StoreFloat(out + 8, -Single(Scaled(bitmap + 6, 4) * Real(kHalf) - Real(out + 8)));
            }
    // The other two edges are as far away as the picture is large
    const double left = Real(out), top = Real(out + 8);
    StoreFloat(out + 4, Single(Scaled(picture + 4, 0) * partX + left));
    StoreFloat(out + 12, Single(Scaled(picture + 6, 4) * partY + top));
    return out;
})

// Finds out which picture of a bitmap a widget shows now: a fixed one, or one that the menu's data tells.
//   In:  r3 the widget {.., +184 and +186 (2 bytes each) which sequence and frame, .., +204 and +208 fixed ones, or NONE, .., +280 which
//        list has the data, +284 the number's name}; r4 passed on
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(824E6760, picture_widget_refresh, {
    enum Flag : uint32_t { kFrameFromData = 1u << 6, kSequenceFromData = 1u << 7 };
    const uint32_t widget = ctx.r3.u32;
    GuestFrame frame(ctx, base, 64);
    const uint32_t valueAt = frame.Address(0);
    Call(ctx, base, widget_refresh_inside, widget, ctx.r4.u32);
    const uint32_t flags = Load32(CallMethod(ctx, base, widget, kDefinition));
    // Fixed ones come first
    if (Load32(widget + 208) != kNone)
        Store16(widget + 184, Load32(widget + 208));
    if (Load32(widget + 204) != kNone)
    {
        Store16(widget + 186, Load32(widget + 204));
        return ctx.r3.u32;
    }
    if ((flags & (kFrameFromData | kSequenceFromData)) == 0)
        return ctx.r3.u32;

    // Which data, and which line of it?
    const uint32_t group = Call(ctx, base, widget_find_own_screen, widget), name = Load32(widget + 284), other = Load32(widget + 280);
    uint32_t data = 0, line = kNone;
    if (group != 0 && other != 0 && other != kNone)
    {
        if (const uint32_t from = FindOther(ctx, base, group, other); from != 0)
        {
            data = Call(ctx, base, list_widget_get_data, from);
            line = Call(ctx, base, menu_list_get_data_line, from);
        }
    }
    else
    {
        if (const uint32_t screen = Call(ctx, base, widget_find_own_list, widget); screen != 0)
            data = Call(ctx, base, list_widget_get_data, Call(ctx, base, widget_find_own_list, widget));
        line = CallMethod(ctx, base, widget, kLine);
    }
    // Ask the data; without an answer there is no picture
    if (data != 0 && line != kNone && True(CallMethod(ctx, base, data, kGetNumber, line, name, valueAt)))
        Store16((flags & kFrameFromData) != 0 ? widget + 186 : widget + 184, Load32(valueAt));
    else
    {
        Store16(widget + 184, 0xFFFF);
        Store16(widget + 186, 0xFFFF);
    }
    return ctx.r3.u32;
})

// Tells whether a widget belongs to what the player has chosen: the line of its list, or else the widget itself.
//   In:  r3 the widget
//   Out: r3 = 1 or 0
// (name unconfirmed)
H3_REPLACE_INT(824E6CC0, picture_widget_is_chosen, {
    const uint32_t widget = ctx.r3.u32;
    GuestFrame frame(ctx, base, 16);
    const uint32_t list = Call(ctx, base, widget_find_list, widget);
    return list != 0 ? CallMethod(ctx, base, list, kIsChosen) : Call(ctx, base, widget_has_focus, widget);
})

// Chooses the animation that a picture plays all the time. The two arrows of a list have their own: they show whether there is more.
//   In:  r3 the widget
//   Out: r3 = the animation: 18 an arrow with more behind it, 19 one without; others as in widget_choose_steady_animation
// (name unconfirmed)
H3_REPLACE_INT(824E6ED0, picture_widget_choose_steady_animation, {
    constexpr uint32_t kMore = 18, kNoMore = 19;
    const uint32_t widget = ctx.r3.u32;
    GuestFrame frame(ctx, base, 32);
    if (const uint32_t screen = Call(ctx, base, widget_find_own_list, widget); screen != 0)
    {
        // {.., +288 the arrow for "back", +292 the one for "on"}
        if (widget == Load32(screen + 288) && True(CallMethod(ctx, base, screen, kIsUsable)))
            return True(Call(ctx, base, menu_list_has_more_before, screen)) ? kMore : kNoMore;
        if (widget == Load32(screen + 292) && True(CallMethod(ctx, base, screen, kIsUsable)))
            return True(Call(ctx, base, menu_list_has_more_after, screen)) ? kMore : kNoMore;
    }
    return Call(ctx, base, widget_choose_steady_animation, widget);
})

// Draws a picture of the menus: one out of a bitmap, one that was made while the game runs, the game behind the menu, or a player's emblem.
//   In:  r3 the picture {kind, +4 bits, +8 its four corners {x, y}, +40 its color and more (see below), +56 color, +60 which part of it, x
//        and y, +68 how colors are mixed}; r4 the screen's area {top, left, bottom, right}, 2 bytes each
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(824E70C0, menu_picture_draw, {
    enum Flag : uint32_t { kDynamic = 1, kLastPicture = 2, kSmallerPicture = 4, kEmblem = 8, kHasPlayerColors = 16 };
    constexpr uint32_t kUsualSmaller = 0x82026484;  // 1.5: (kView is a slot)
    constexpr uint32_t kEmblemShader = shaders::kPlayerEmblemScreen, kDynamicShader = shaders::kCustomGammaCorrect;
    ppc::FlushModeOff flushModeOff(ctx);
    const uint32_t picture = ctx.r3.u32, area = ctx.r4.u32, corners = picture + 8;
    const double top = Single(double(Short(area))), left = Single(double(Short(area + 2)));

    // The first corner is at the upper left, the second one below it, the third one to the right
    const auto Corner = [&](uint32_t i, uint32_t axis) { return Real(corners + i * 8 + axis * 4); };
    const auto Distance = [&](uint32_t i) {
        const double x = Single(Corner(i, 0) - Corner(0, 0)), y = Single(Corner(i, 1) - Corner(0, 1));
        return Single(std::sqrt(Single(y * y + Single(x * x))));
    };
    const double width = Distance(2), height = Distance(1);
    // Too small to be seen
    if (!(width > Real(kAlmostNothing)) || !(height > Real(kAlmostNothing)))
        return picture;
    GuestFrame frame(ctx, base, 464);
    const uint32_t textureAt = frame.Address(0), scaleAt = frame.Address(16), secondAt = frame.Address(24), points = frame.Address(32);
    const uint32_t vertices = frame.Address(64), drawing = frame.Address(144);
    const int32_t screenWidth = Short(kScreenWidth + 2), screenHeight = Short(kScreenWidth + 6);
    Call(ctx, base, video_mode_get);

    // Which texture, and which part of it (0 to 1)?
    const uint32_t flags = Load32(picture + 4);
    const double zero = Real(kZero), one = Real(kOne), little = Real(kAlmostNothing);
    double fromX = zero, fromY = zero, toX = one, toY = one;
    uint32_t texture = kNone, second = kNone, shader = kNone;
    bool isTurned = false;
    Store32(textureAt, kNone);
    Store32(secondAt, kNone);
    if ((flags & kLastPicture) == 0)
    {
        if ((flags & kSmallerPicture) == 0)
        {
            // A player's emblem: two pictures, one on the other, in the player's colors
            if ((flags & kEmblem) == 0)
            {
                // Made while the game runs, like the picture of a stored file
                if ((flags & kDynamic) == 0)
                {
                    // One of a bitmap's pictures. It can be one part of a larger picture, and stored on its side
                    if (const uint32_t bitmap = Load32(picture + 44); bitmap != kNone)
                    {
                        const uint32_t sequence = Load16(picture + 48), number = Load16(picture + 50);
                        const uint32_t found = Call(ctx, base, bitmap_element_load, bitmap, uint32_t(int16_t(sequence)), uint32_t(int16_t(number)),
                            textureAt);
                        if (sequence != 0xFFFF && number != 0xFFFF)
                        {
                            if (const uint32_t part = Call(ctx, base, bitmap_get_sequence_sprite_bounds, bitmap, sequence, number); part != 0)
                            {
                                fromX = Real(part);
                                fromY = Real(part + 8);
                                toX = Real(part + 4);
                                toY = Real(part + 12);
                            }
                        }
                        isTurned = found != 0 && (Load16(found + 14) & 4) != 0;
                        texture = Load32(textureAt);
                    }
                }
                else if (const uint32_t handle = Load32(picture + 48); handle != kNone)
                {
                    if (const uint32_t entry = Call(ctx, base, dynamic_picture_get, kDynamicPictures, handle); entry != 0 && Load8(entry + 68) != 0)
                    {
                        texture = Load32(entry + 12 + 40);
                        shader = kDynamicShader;
                    }
                }
            }
            else
            {
                // {.., +44 the bitmap, +48 the front's number, +49 the back's, or: +48 a player's colors}
                if ((flags & kHasPlayerColors) != 0 && True(Call(ctx, base, packet_colors_set, picture + 48)))
                {
                    Call(ctx, base, bitmap_element_load, Load32(picture + 44), 0u, Load8(picture + 49), textureAt);
                    Call(ctx, base, bitmap_element_load, Load32(picture + 44), 0u, Load8(picture + 48), secondAt);
                    texture = Load32(textureAt);
                    second = Load32(secondAt);
                    shader = kEmblemShader;
                }
            }
        }
        else
        {
            // What is behind it on the screen, made smaller and so not sharp
            if (Single(double(screenWidth)) > little && Single(double(screenHeight)) > little)
            {
                const double perWidth = Single(one / Single(double(Short(area + 6) - Short(area + 2))));
                const double perHeight = Single(one / Single(double(Short(area + 4) - Short(area))));
                const auto At = [&](uint32_t i, uint32_t axis, double per) { return Single(Single(Corner(i, axis) + Real(kHalf)) * per); };
                fromX = At(0, 0, perWidth);
                fromY = At(2, 1, perHeight);
                toX = At(3, 0, perWidth);
                toY = At(3, 1, perHeight);
                const uint32_t globals = Call(ctx, base, user_interface_shared_globals_get);
                const double amountX = globals != 0 ? Real(globals + 192) : Real(kUsualSmaller), amountY = globals != 0
                    ? Real(globals + 196) : amountX;
                Call(ctx, base, device_forget_choices, 0u);
                ctx.f1.f64 = amountX;
                ctx.f2.f64 = amountY;
                const uint32_t surface = Call(ctx, base, screen_make_blurred_copy);
                Call(ctx, base, render_target_choose, 0u, 1u);
                ctx.f1.f64 = zero;
                ctx.f2.f64 = one;
                Call(ctx, base, render_set_view_part, kDrawnArea + 8);
                Call(ctx, base, device_set_rectangle, kDrawnArea);
                texture = Load32(Call(ctx, base, drawing_table_find_entry, kDrawTargets + surface * 80, surface) + 4);
            }
        }
    }
    else
    {
        // What the game has drawn, cut so that it isn't stretched
        const uint32_t handle = Load32(kScreenTexture);
        const uint32_t entry = handle != kNone ? Load32(Load32(kViewTextureList) + 68) + (handle & 0xFFFF) * 40 : 0;
        const double wanted = Single(width / height), present = entry != 0 ? Real(TlsSlot(ctx, tls::kTextureCamera) + 92) : zero;
        if (entry != 0 && present > little && wanted > little)
        {
            texture = Load32(entry + 12);
            if (present > wanted)
            {
                fromX = Single(Single(one - Single(wanted / present)) * Real(kHalf));
                toX = Single(one - fromX);
            }
            else if (present < wanted)
            {
                fromY = Single(Single(one - Single(present / wanted)) * Real(kHalf));
                toY = Single(one - fromY);
            }
        }
    }

    // The place on the screen: counted from the area's corner
    for (uint32_t i = 0; i < 152; i += 8)
        Store64(drawing + i, 0);
    Copy(points, corners, 32);
    for (uint32_t i = 0; i < 4; ++i)
    {
        StoreFloat(points + i * 8, Single(Real(points + i * 8) + left));
        StoreFloat(points + i * 8 + 4, Single(Real(points + i * 8 + 4) + top));
    }

    // The four corners, once around: {place x and y, place in the texture x and y, color}
    const double moveX = Real(picture + 60), moveY = Real(picture + 64);
    const auto SetPlace = [&](uint32_t vertex, uint32_t point) { Copy(vertices + vertex * 20, points + point * 8, 8); };
    const auto SetTexture = [&](uint32_t vertex, double x, double y) {
        StoreFloat(vertices + vertex * 20 + 8, Single(moveX + x));
        StoreFloat(vertices + vertex * 20 + 12, Single(moveY + y));
        Store32(vertices + vertex * 20 + 16, Load32(picture + 56));
    };
    SetPlace(0, 0);
    SetPlace(1, 2);
    SetPlace(2, 3);
    SetPlace(3, 1);
    SetTexture(0, fromX, fromY);
    SetTexture(isTurned ? 3 : 1, toX, fromY);
    SetTexture(2, toX, toY);
    SetTexture(isTurned ? 1 : 3, fromX, toY);
    Call(ctx, base, screen_update_aspect_scale);
    Copy(scaleAt, kPictureScale, 8);
    Call(ctx, base, vertices_scale, vertices, 4u, scaleAt);

    // A part that was moved can go over the texture's edge: then it repeats
    const uint32_t repeats = moveX != zero || moveY != zero ? 1 : 0;
    for (const uint32_t at : { 64u, 60u, 40u, 36u })
        Copy(drawing + at, kOne, 4);
    Store8(drawing + 20, repeats);
    if (texture != 0 && texture != kNone)
        Store32(drawing + 8, texture);
    if (second != 0 && second != kNone)
    {
        Store32(drawing + 12, second);
        Store8(drawing + 21, repeats);
        Copy(drawing + 68, drawing + 60, 8);
    }
    const int32_t mixing = int32_t(Load32(picture + 68));
    Store16(drawing + 144, uint32_t(mixing <= 0 ? 0 : mixing >= 12 ? 12 : mixing));
    Store32(drawing + 148, shader);
    Call(ctx, base, screen_picture_draw, drawing, vertices);
    return Call(ctx, base, textures_clear_all);
})
