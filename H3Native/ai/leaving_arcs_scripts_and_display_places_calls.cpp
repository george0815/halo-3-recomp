// Functions for menus (lists, texts with button pictures), the places of the display's parts on the screen, and for AI characters:
// throwing in an arc, command scripts, squads, and leaving the game.
//
// They call other functions of the game or change its memory, in the same order as the original.
// H3Native/README.md explains how to read these functions; names are guesses.

#include "cseries/atomics.h"
#include "game/game_state_layout.h"
#include "objects/call_helpers.h"
#include "replace.h"
#include "types/motor_names.h"
#include "types/variables_ai.h"
#include "types/variables_drawing.h"
#include "types/variables_levels.h"
#include "types/variables_menus.h"
#include "types/variables_network.h"
#include "types/variables_objects.h"
#include "types/variables_program.h"

#include <algorithm>
#include <bit>
#include <cstdint>

H3_GAME_FUNCTION(820846A8, lock_take);
H3_GAME_FUNCTION(82084740, data_iterator_next);
H3_GAME_FUNCTION(82085528, datum_delete);
H3_GAME_FUNCTION(8208A410, ustrlen);
H3_GAME_FUNCTION(8209D1A0, matrix4x3_multiply);
H3_GAME_FUNCTION(8209D600, collision_test_vector);
H3_GAME_FUNCTION(820A0538, unit_does_action);
H3_GAME_FUNCTION(820A8BF0, ai_iterator_next_marked);
H3_GAME_FUNCTION(820C8898, actor_get_morph_form);
H3_GAME_FUNCTION(820C8AD8, segments_come_near);
H3_GAME_FUNCTION(8211EAC8, destination_initialize);
H3_GAME_FUNCTION(8212F300, output_user_find_state_entry);
H3_GAME_FUNCTION(82167268, view_set_shape);
H3_GAME_FUNCTION(8218B848, camera_project_point);
H3_GAME_FUNCTION(8218B9C8, camera_get_angles_to_screen_place);
H3_GAME_FUNCTION(8220E6A0, shared_places_add);
H3_GAME_FUNCTION(823272C8, unit_update_held_flags);
H3_GAME_FUNCTION(823A2908, session_describe_state);
H3_GAME_FUNCTION(823B08F8, life_cycle_is_matchmaking);
H3_GAME_FUNCTION(82486668, screen_set_lit_part);
H3_GAME_FUNCTION(82487638, text_replace_special_letter);
H3_GAME_FUNCTION(82489840, widget_set_visible);
H3_GAME_FUNCTION(82489F08, widget_make_children);
H3_GAME_FUNCTION(8248A288, menu_screen_make_picture);
H3_GAME_FUNCTION(8248B648, widget_find_own_screen);
H3_GAME_FUNCTION(8248BBC0, widget_add_child);
H3_GAME_FUNCTION(8248C070, widget_find_child_by_type);
H3_GAME_FUNCTION(8248C120, widget_find_child_by_type_second_list);
H3_GAME_FUNCTION(8248DA38, widget_set_text_48);
H3_GAME_FUNCTION(8248E0A8, record_60_initialize);
H3_GAME_FUNCTION(8249B830, gui_model_node_matrix);
H3_GAME_FUNCTION(8249B908, axes_from_planar_offset);
H3_GAME_FUNCTION(824A5CE0, profile_pack);
H3_GAME_FUNCTION(824E2A98, list_widget_get_data);
H3_GAME_FUNCTION(824E2AF8, list_widget_choose);
H3_GAME_FUNCTION(824E2C78, menu_list_get_data_line);
H3_GAME_FUNCTION(824F86A8, actor_list_obstacles);
H3_GAME_FUNCTION(824FB860, command_script_new);
H3_GAME_FUNCTION(824FBE40, actor_end_command_script);
H3_GAME_FUNCTION(825006F0, actor_set_active);
H3_GAME_FUNCTION(82500C58, actor_behaviors_forget);
H3_GAME_FUNCTION(825018A0, actor_forget_prop);
H3_GAME_FUNCTION(82501C08, actor_forget_points);
H3_GAME_FUNCTION(82505120, actor_begin_first_actions);
H3_GAME_FUNCTION(8250B640, actor_task_has_setting);
H3_GAME_FUNCTION(8250D160, ai_task_chain_add_actor);
H3_GAME_FUNCTION(8251AE28, actor_forget_target_slot);
H3_GAME_FUNCTION(82524D80, actor_release_swarm);
H3_GAME_FUNCTION(8254D910, squad_add_actor);
H3_GAME_FUNCTION(8254DA78, actor_leave_squad);
H3_GAME_FUNCTION(8254DC60, actor_switch_on);
H3_GAME_FUNCTION(8254DCC0, actor_leave_list_without_squad);
H3_GAME_FUNCTION(82555490, actor_remove_from_group);
H3_GAME_FUNCTION(82559190, reservation_leave);
H3_GAME_FUNCTION(82559FA0, actor_leave_moving_cover);
H3_GAME_FUNCTION(82562508, actor_take_firing_position);
H3_GAME_FUNCTION(8258DEF0, memory_move);  // memmove
H3_GAME_FUNCTION(8258E090, memory_copy);  // memcpy
H3_GAME_FUNCTION(8258E5C0, memory_fill);  // memset

namespace
{
    using namespace h3::native::objects::call_helpers;
    using namespace h3::native::vars;
    using h3::native::Whole;
    namespace objects = h3::native::objects;
    namespace tls = h3::native::game::tls;  // the list of each thread: where the parts of the game's state are
    namespace atomics = h3::native::cseries::atomics;
    namespace ppc = h3::native::cseries::ppc;
    using h3::native::Call;
    using h3::native::CallIndirect;
    using h3::native::GuestFrame;
    using objects::Load16;
    using objects::Load32;
    using objects::Load8;
    using objects::Single;
    using objects::TlsSlot;

    constexpr uint32_t kActorSize = 2700, kSquadSize = 176;

    // Half a number, signed
    uint32_t SignedHalf(uint32_t value) { return uint32_t(int32_t(int16_t(value))); }

    // The data of a tag, by its number
    uint32_t TagOf(uint32_t tag) { return Load32(Load32(kTagAddresses) + (tag & 0xFFFF) * 8 + 4); }
}

// Lets a menu's list go to the line that shows a certain entry of its data, and tells the screen when the list shows it.
//   In:  r3 the screen; r4 the list; r5 the entry; r6 and r7 passed on
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(82486700, list_go_to_data_line, {
    constexpr uint32_t kFirst = 24, kNext = 28, kGetLine = 20, kLineType = 5;  // functions of what the list shows, and of a line; a kind of widget
    const uint32_t screen = ctx.r3.u32, list = ctx.r4.u32, playOn = ctx.r6.u32, playOff = ctx.r7.u32;
    uint32_t wanted = ctx.r5.u32;
    GuestFrame frame(ctx, base, 64);
    const uint32_t data = Call(ctx, base, list_widget_get_data, list);
    if (data == 0)
        return 0;
    uint32_t each = CallMethod(ctx, base, data, kFirst);
    while (each != kNone && each != wanted)
        each = CallMethod(ctx, base, data, kNext, each);
    if (each == kNone)
    {
        // It isn't there: take the first one
        wanted = CallMethod(ctx, base, data, kFirst);
        if (wanted == kNone)
            return wanted;
    }
    uint32_t line = 0;
    for (each = CallMethod(ctx, base, data, kFirst); each != kNone && each != wanted; each = CallMethod(ctx, base, data, kNext, each))
        ++line;
    Call(ctx, base, list_widget_choose, list, line, 0u);
    const uint32_t shown = Call(ctx, base, menu_list_get_data_line, list);

    // Find the widget of that line
    uint32_t widget = Call(ctx, base, widget_find_child_by_type, list, kLineType);
    while (widget != 0)
    {
        if (CallMethod(ctx, base, widget, kGetLine) == shown)
            return Call(ctx, base, screen_set_lit_part, screen, widget, playOn, playOff);
        widget = Call(ctx, base, widget_find_child_by_type_second_list, widget, kLineType);
        if (widget == 0)
            return 0;
        if (const uint32_t itsLine = CallMethod(ctx, base, widget, kGetLine); itsLine == kNone)
            return itsLine;
    }
    return 0;
})

// Makes the parts of a menu that a tag describes, one after the other, with their texts and pictures.
//   In:  r3 the menu
//        r4 the parts: {how many, +4 their descriptions, 48 bytes each}
//        r5 tag: the tag with their texts and pictures, or -1
//   Out: r3 = a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(8248A410, widget_make_parts, {
    constexpr uint32_t kMakePart = 84, kSetUp = 132, kGetDescription = 36, kDescriptionSize = 48;  // functions of a widget
    const uint32_t menu = ctx.r3.u32, parts = ctx.r4.u32, tag = ctx.r5.u32;
    if (tag == kNone)
        return menu;
    GuestFrame frame(ctx, base, 64);
    const uint32_t texts = TagOf(tag);
    uint32_t result = menu;
    for (int32_t i = 0; i < int32_t(Load32(parts)); ++i)
    {
        const uint32_t description = Load32(parts + 4) + uint32_t(i) * kDescriptionSize;
        // The page to which the menu belongs knows how to make each kind of part; without a page the menu does it itself
        const uint32_t text = Call(ctx, base, widget_find_own_screen, menu);
        const uint32_t part = CallMethod(ctx, base, text != 0 ? text : menu, kMakePart, description);
        if (part == 0)
            return 0;
        // Hang it into the menu, tell it its number, and let it set itself up
        Call(ctx, base, widget_add_child, menu, part);
        Store32(part + 256, uint32_t(i));
        CallMethod(ctx, base, part, kSetUp, description);
        // Then come the parts that this part has itself
        const uint32_t itsOwn = CallMethod(ctx, base, part, kGetDescription);
        result = Call(ctx, base, widget_make_children, part, texts, Load32(part + 248), SignedHalf(Load32(itsOwn + 12)));
    }
    return result;
})

// Prepares a new, empty text of a menu for up to 48 characters.
//   In:  r3 the text
//   Out: r3 = the same as r3
// (name unconfirmed)
H3_REPLACE_INT(8248DF28, text_widget_construct, {
    constexpr uint32_t kFunctions = 0x8204EBA8, kEmpty = 0x82000A74;  // of this kind of text; a text without a character
    const uint32_t text = ctx.r3.u32;
    GuestFrame frame(ctx, base, 16);
    // What every part of a menu has: no name, no parent, no parts of its own, and so on
    Store32(text + 4, 4);
    Store32(text + 8, kNone);
    Store32(text + 12, 0);
    Store32(text + 16, kNone);
    Store32(text + 20, 2);
    Store32(text + 24, kNone);
    for (uint32_t at = 28; at < 76; at += 4)
        Store32(text + at, 0);
    Copy(text + 76, kZero, 4);
    Store32(text + 80, 0);
    Store32(text + 84, 0);
    Copy(text + 88, kOne, 4);
    // And what makes it a text
    Store32(text, kFunctions);
    Store16(text + 92, 0);
    Store16(text + 188, 0);
    Call(ctx, base, widget_set_text_48, text, kEmpty, 0u, kNone);
    return text;
})

// Replaces the special characters of a text, which stand for things like the present button to jump or a player's name, by what they mean
// now.
//   In:  r3 for which controller or player; r4 the text; r5 the size of its space, in characters
//   Out: r3 = 1, or 0 when it doesn't work
// (name unconfirmed)
H3_REPLACE_INT(824932C8, text_replace_special_characters, {
    constexpr uint32_t kFirstSpecial = 0xE000, kSpecialCount = 6400;  // characters that are free for a program's own use
    constexpr uint32_t kFirstPicture = 0xF7FF, kLastPicture = 0xF8FE;
    constexpr uint32_t kMeanings = 0x8272FE38, kMeaningSize = 12, kMeaningCount = 127;  // {name, +4 character, +8 function that writes it, or 0}
    const uint32_t whose = ctx.r3.u32, text = ctx.r4.u32;
    const int32_t room = int32_t(ctx.r5.u32);
    GuestFrame frame(ctx, base, 2176);
    const uint32_t meaning = frame.Address(0);
    int32_t length = int32_t(Call(ctx, base, ustrlen, text));
    for (int32_t i = 0; Load16(text + uint32_t(i) * 2) != 0; ++i)
    {
        const uint32_t here = text + uint32_t(i) * 2, character = Load16(here);
        if (character >= kFirstPicture && character <= kLastPicture)
        {
            if (!True(Call(ctx, base, text_replace_special_letter, kFillInCount, character, here, uint32_t(room - i))))
                return 0;
            continue;
        }
        Store16(meaning, 0);
        int32_t replaced = 0;
        if (character - kFirstSpecial < kSpecialCount)
            for (uint32_t k = 0; k < kMeaningCount; ++k)
                if (const uint32_t entry = kMeanings + k * kMeaningSize; Load32(entry + 4) == character)
                {
                    if (const uint32_t write = Load32(entry + 8); write != 0)
                    {
                        CallIndirect(ctx, base, write, whose, character, meaning);
                        replaced = 1;
                    }
                    break;
                }
        const int32_t size = int32_t(Call(ctx, base, ustrlen, meaning)), newLength = size - replaced + length;
        if (size <= 0 || newLength >= room)
            continue;
        // Move the rest away and put it in
        if (const int32_t rest = length - i; rest > 0)
            Call(ctx, base, memory_move, here + uint32_t(size) * 2, here + uint32_t(replaced) * 2, uint32_t(rest) * 2);
        Call(ctx, base, memory_copy, here, meaning, uint32_t(size) * 2);
        length = newLength;
        Store16(text + uint32_t(length) * 2, 0);
    }
    return 1;
})

// Works out where a part of the display (HUD) hangs: at an edge or corner of the screen, at the crosshair, at a player's line of the
// scoreboard ...
//   In:  r3 passed on; r4 the part {which player at this console, ..}; r5 where it hangs, 0 to 36; r6 where to put the matrix
//   Out: r3 = 1, or 0 when it isn't shown there
// (name unconfirmed)
H3_REPLACE_INT(8249BA60, display_get_anchor_matrix, {
    // where the interface's settings are {.., +4 displays, 520 bytes each, .., +124, +128 for lists}
    // {.., +136 width, +140 height, +144 settings of the place, .., +168 user, .., +180, +184}
    constexpr uint32_t kForward = 0x8203AACC, kLeft = 0x8203AAD8, kUp = 0x8203AAE4;
    constexpr uint32_t kUserSize = 10368;            // for each player at this console
    constexpr uint32_t kAimSize = 968;                // the same: {.., +372 how far from the middle the crosshair is, ..}
    constexpr uint32_t kHalfDouble = 0x82000CE0, kMinusOne = 0x82032938;
    enum Place : uint32_t
    {
        kTopLeft = 0, kTopRight = 1, kBottomRight = 2, kBottomLeft = 3, kCrosshair = 4, kTopMiddle = 5, kGrenade0 = 6, kGrenade3 = 9,
        kMovingLeft = 10, kMovingLeftOther = 11, kInSpace = 12, kMiddle = 13, kMotion = 14, kMotionY = 15, kCrosshairToo = 16, kState = 22,
        kBottomMiddle = 23, kTarget = 24, kState25 = 25, kState26 = 26, kState27 = 27, kState28 = 28, kMovingRight = 29, kMovingRightOther = 30,
        kLine0 = 31, kLine4 = 35, kFixed = 36
    };
    const uint32_t passed = ctx.r3.u32, part = ctx.r4.u32, where = ctx.r5.u32, matrix = ctx.r6.u32;
    GuestFrame frame(ctx, base, 400);
    const uint32_t position = frame.Address(0), place = frame.Address(16), turnedUp = frame.Address(32),
        inSpace = frame.Address(48), view = frame.Address(112);
    const uint32_t viewNow = Load32(kViewNow), camera = viewNow + 4, projection = viewNow + 140;
    const uint32_t display = Load32(Load32(kDisplaySettings) + 4) + Call(ctx, base, output_user_find_state_entry, passed) * 520;
    const uint32_t user = TlsSlot(ctx, tls::kChudUserData) + Load32(part) * kUserSize;
    const double width = Real(kDisplayNow + 136), height = Real(kDisplayNow + 140), half = Real(kHalf), one = Real(kOne);
    double x = Real(kZero), y = Real(kZero);
    bool isShown = true, isTurned = false, isDone = false;

    // At the crosshair, which can be away from the middle of the screen
    const auto FindCrosshair = [&] {
        Copy(place, kZero, 4);
        Copy(place + 8, kMinusOne, 4);
        StoreFloat(place + 4, -Real(TlsSlot(ctx, tls::kObservers) + Load32(part) * kAimSize + 372));
        const uint32_t rectangle = camera + 48;  // {top, left, bottom, right}, 2 bytes each
        Call(ctx, base, camera_project_point, camera, projection, rectangle, place, position);
        double sideways = Real(position), down = Real(position + 4);
        if (Load8(camera + 116) != 0)
        {
            // The view is a cut-out of a larger picture
            const double wide = Single(double(int32_t(Short(camera + 54)) - int32_t(Short(camera + 50))));
            const double high = Single(double(int32_t(Short(camera + 52)) - int32_t(Short(rectangle))));
            const double scaleX = Real(camera + 128), scaleY = Real(camera + 132);
            const double shiftY = Single(Single(Single(Real(camera + 124) / scaleY) + one) * half);
            const double shiftX = -Single(Single(Real(camera + 120) / scaleX) * half - half);
            const double fromLeft = -Single(shiftX * wide - sideways), fromTop = -Single(shiftY * high - down);
            sideways = Single(fromLeft * scaleX + Single(wide * half));
            down = Single(fromTop * scaleY + Single(high * half));
        }
        StoreFloat(place + 4, Single(down - ToReal(Short(rectangle))));
        StoreFloat(place, Single(sideways - ToReal(Short(camera + 50))));
        Call(ctx, base, view_set_shape, view);
        Call(ctx, base, camera_get_angles_to_screen_place, view, place, position, turnedUp);
        x = Single(Real(position) * width);
        y = Single(Single(one - Real(turnedUp)) * height);
    };
    // One of the settings of the present place, as a part of the screen's height
    const auto PartOfHeight = [&](uint32_t at) { return Single(Real(Load32(kDisplayNow + 144) + at) * height); };
    const auto HalfWidth = [&] { return Single(width * std::bit_cast<double>(Load64(kHalfDouble))); };

    switch (where)
    {
        case kTopLeft: break;
        case kTopRight: x = width; break;
        case kBottomRight: x = width; y = height; break;
        case kBottomLeft: y = height; break;
        case kTopMiddle: x = Single(width * half); break;
        case kMiddle: x = Single(width * half); y = Single(height * half); break;
        case kBottomMiddle: x = Single(width * half); y = height; break;
        case kFixed: x = Real(kDisplayNow + 180); y = Real(kDisplayNow + 184); break;
        case kGrenade0:
        case kGrenade0 + 1:
        case kGrenade0 + 2:
        case kGrenade3:
        {
            // One of the kinds of grenades. The last one moves up when a kind isn't there
            const int32_t line = int32_t(where - kGrenade0) - (Load8(user + 5148) != 0 && where == kGrenade3 ? 1 : 0);
            x = Single(Real(display + 488) * Single(double(line)));
            break;
        }
        case kTarget:
            if (Load8(user + 3848 + 1301) != 0 && True(Call(ctx, base, axes_from_planar_offset, user + 3848 + 1316, matrix)))
            {
                Copy(position, matrix + 40, 12);
                isDone = true;
                break;
            }
            FindCrosshair();
            break;
        case kCrosshair:
        case kCrosshairToo: FindCrosshair(); break;
        case kInSpace:
            isTurned = true;
            break;
        case kMotion: x = Real(user + 4884); y = Real(user + 4880); break;
        case kMotionY: y = Real(user + 4880); break;
        case kMovingLeft:
        case kMovingRight:
        case kMovingLeftOther:
        case kMovingRightOther:
        {
            // Lines that come in from below, and at the right side
            const double moved = Real(user + 5136);
            const bool isOther = where == kMovingLeftOther || where == kMovingRightOther;
            y = -Single((isOther ? Single(one - moved) : moved) * Real(display + 508) - height);
            x = width;
            if (where == kMovingRight || where == kMovingRightOther)
                x = Single(width - ToReal(Load32(user + 5120)));
            break;
        }
        case kState: y = PartOfHeight(56); break;
        case kState25: x = width; y = PartOfHeight(60); break;
        case kState26: y = PartOfHeight(60); break;
        case kState27: x = HalfWidth(); y = PartOfHeight(64); break;
        case kState28: x = HalfWidth(); y = PartOfHeight(68); break;
        case kLine0:
        case kLine0 + 1:
        case kLine0 + 2:
        case kLine0 + 3:
        case kLine4:
        {
            // A line of a list that grows upwards from the bottom right corner
            constexpr uint32_t kTwo = 0x82001258, kThree = 0x82000C68;  // (double)
            const uint32_t settings = Load32(kDisplaySettings);
            const int32_t count = int32_t(Load32(TlsSlot(ctx, tls::kChudUserData) + Load32(kDisplayNow + 168) * kUserSize + 5512));
            const double step = Real(settings + 128), all = Single(Single(double(count < 0 ? 0 : count)) * step);
            double up = 0;
            switch (where - kLine0)
            {
                case 0: up = Single(all + Real(settings + 124)); break;
                case 1: up = all; break;
                case 2: up = Single(all - step); break;
                case 3: up = Single(-(step * std::bit_cast<double>(Load64(kTwo)) - all)); break;
                default: up = Single(-(step * std::bit_cast<double>(Load64(kThree)) - all)); break;
            }
            x = width;
            y = Single(height - up);
            break;
        }
        default: isShown = false; break;
    }
    if (!isShown)
        return 0;
    if (!isDone)
    {
        StoreFloat(position, x);
        StoreFloat(position + 4, y);
        Copy(position + 8, kZero, 4);
    }
    if (isTurned)
        isTurned = True(Call(ctx, base, gui_model_node_matrix, passed, part, inSpace));

    // Not turned, at that place
    Copy(matrix, kOne, 4);
    Copy(matrix + 4, kForward, 12);
    Copy(matrix + 16, kLeft, 12);
    Copy(matrix + 28, kUp, 12);
    Copy(matrix + 40, position, 12);
    if (isTurned)
        Call(ctx, base, matrix4x3_multiply, inSpace, matrix, matrix);
    return 1;
})

// Gives the shaders the numbers for a part of the display: its colors and what moves between two values.
//   In:  r3 the part: {.., +16 numbers that stay, .., +156 how bright, .., +192 to +276 pairs of values}
//        f1 far: how far between the two values of a pair (0 to 1)
//        f2 second: a number that is passed on
//        f3 third: another one
//   Out: r3 = the same as r3
// (name unconfirmed)
H3_REPLACE_INT(8249F880, display_set_shader_numbers, {
    // In the device: a table of the shaders' numbers, 16 bytes each, and which of them are new, one bit for every four of them
    constexpr uint32_t kFirstTable = 2480, kSecondTable = 6624;
    const uint32_t part = ctx.r3.u32, device = Load32(kDevice);
    const double far = ctx.f1.f64, second = ctx.f2.f64, third = ctx.f3.f64, bright = Real(part + 156);
    // A value between the two of a pair, as bright as the part is
    const auto Between = [&](uint32_t at) {
        const double from = Real(part + at), to = Real(part + at + 4);
        return Single(Single(Single(to - from) * far + from) * bright);
    };
    // The first group: two rows that stay, four values that move, and two more rows
    Copy(device + kFirstTable, part + 16, 32);
    double pairs[4];
    for (uint32_t k = 0; k < 4; ++k)
        pairs[k] = Between(k < 2 ? 192 + k * 8 : 200 + k * 8);
    for (uint32_t k = 0; k < 4; ++k)
        StoreFloat(device + kFirstTable + 32 + k * 4, pairs[k]);
    Copy(device + kFirstTable + 48, part + 48, 32);
    Store64(device, Load64(device) | 1ull << 55 | 1ull << 54);

    // The second group, in the other table
    double more[6];
    for (uint32_t k = 0; k < 6; ++k)
        more[k] = Between(232 + k * 8);
    StoreFloat(device + kSecondTable, second);
    StoreFloat(device + kSecondTable + 4, Single(Real(kOne) - third));
    Copy(device + kSecondTable + 8, part + 80, 8);
    for (uint32_t k = 0; k < 6; ++k)
        StoreFloat(device + kSecondTable + 16 + k * 4, more[k]);
    Copy(device + kSecondTable + 40, part + 148, 4);
    Copy(device + kSecondTable + 44, kZero, 4);
    // Tell the graphics chip that these rows are new
    Store64(device + 8, Load64(device + 8) | 1ull << 54 | 1ull << 53);
    return part;
})

// Asks for a player's settings to be stored on the disk by another thread.
//   In:  r3 which of the players at this console; r4 the settings {bits, .., 304 bytes}
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(824A52A8, profile_storage_begin_writing, {
    // For each player {.., +8 task, .., +16 the order {what to do, .., +8 which player, +16, +24 (byte), +32 size, +36 bytes}, .., +56 the
    // bytes}
    constexpr uint32_t kStorageSize = 360;
    constexpr uint32_t kIsBeingWritten = 256, kWrite = 2, kBytes = 304;
    constexpr uint32_t kLock = 24, kLockEntry = kLocks + kLock * 36;  // {.., +8 depth, +12 critical section}
    const uint32_t which = ctx.r3.u32, settings = ctx.r4.u32, storage = kProfileReads + which * kStorageSize;
    const uint32_t order = storage + 16, bytes = storage + 56;
    GuestFrame frame(ctx, base, 64);
    Call(ctx, base, lock_take, kLock);
    Call(ctx, base, profile_pack, settings, bytes);
    Store32(settings, Load32(settings) | kIsBeingWritten);
    Store32(order, kWrite);
    Store32(order + 8, which);
    Store32(order + 16, 0x63E83FFF);
    Store8(order + 24, 6);
    Store32(order + 32, kBytes);
    Store32(order + 36, bytes);
    const uint32_t task = Load32(storage + 8);
    Store32(task + 8, which);
    Store32(task + 12, order);
    if (!True(Call(ctx, base, shared_places_add, Load32(storage + 8))))
        Store32(settings, Load32(settings) & ~kIsBeingWritten);  // the other thread has too much to do
    atomics::Add(base, kLockEntry + 8, -1);
    return Call(ctx, base, __imp__RtlLeaveCriticalSection, kLockEntry + 12);
})

// Makes the two pictures that show a list can be moved: one for each direction. They don't react to buttons.
//   In:  r3 the list {.., +276 and +280 the tags of the pictures, .., +288 and +292 the pictures}
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(824E2680, list_make_arrows, {
    constexpr uint32_t kPictureTag = 0x626D7033, kSize = 108, kTagSize = 92;  // "bmp3"
    const uint32_t list = ctx.r3.u32;
    GuestFrame frame(ctx, base, 144);
    const uint32_t record = frame.Address(0);  // {what it is, .., +12, +16 the tag's numbers}
    Call(ctx, base, record_60_initialize, record);
    for (uint32_t at = 0; at < kSize; at += 4)
        Store32(record + at, 0);
    Store32(record, kPictureTag);
    Store32(record + 12, kNone);
    for (uint32_t k = 0; k < 2; ++k)
        if (const uint32_t tag = Load32(list + 276 + k * 4); tag != kNone)
        {
            Call(ctx, base, memory_copy, record + 16, TagOf(tag), kTagSize);
            Store32(list + 288 + k * 4, Call(ctx, base, menu_screen_make_picture, list, record));
        }
    uint32_t result = 0;
    for (uint32_t k = 0; k < 2; ++k)
        if (result = Load32(list + 288 + k * 4); result != 0)
            result = Call(ctx, base, widget_set_visible, result, 0u);
    return result;
})

// Adds the lines "looking for players" and the like to the lobby's list while the game searches for opponents.
//   In:  r3 the list: {.., +268 and +272 how many of the two kinds, .., +280 the lines, 360 bytes each, .., +6040 how many lines}
//   Out: r3 = a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(824E9A48, lobby_list_add_search_lines, {
    constexpr uint32_t kInfoSize = 248, kLineSize = 360, kMostLines = 16;
    enum State : uint32_t { kAsBefore = 0, kSearches = 1, kPrepares = 2, kIsFull = 3 };
    enum Kind : uint32_t { kMissing = 1, kEmpty = 2 };
    const uint32_t list = ctx.r3.u32;
    GuestFrame frame(ctx, base, 320);
    const uint32_t info = frame.Address(0);  // {state, .., +68 players here, +72 players wanted, .., +116 places in all}
    uint32_t isMatchmaking = Call(ctx, base, life_cycle_is_matchmaking);
    // Only for a search
    if (!True(isMatchmaking))
        return isMatchmaking;
    Call(ctx, base, session_describe_state, info);
    isMatchmaking = Call(ctx, base, memory_copy, kSearchDescription, info, kInfoSize);
    // How many players are still missing, and how many places stay empty after that?
    const int32_t here = int32_t(Load32(info + 68)), most = std::max(int32_t(Load32(info + 72)), here);
    int32_t missing = 0, empty = 0;
    switch (Load32(info))
    {
        case kAsBefore: empty = int32_t(Load32(list + 268)); missing = int32_t(Load32(list + 272)); break;
        case kSearches:
        case kPrepares: empty = int32_t(Load32(info + 116)) - most; missing = most - here; break;
        case kIsFull: missing = most - here; break;
        default: break;
    }
    // Remember it: the next time it may still be the same
    Store32(list + 268, uint32_t(empty));
    Store32(list + 272, uint32_t(missing));
    // Adds that many lines of one kind, as long as there is room
    const auto AddLines = [&](int32_t count, uint32_t kind) {
        for (; count > 0; --count)
        {
            const uint32_t which = Load32(list + 6040);
            if (int32_t(which) >= int32_t(kMostLines))
                continue;
            const uint32_t line = list + 280 + which * kLineSize;
            isMatchmaking = Call(ctx, base, memory_fill, line, 0u, kLineSize);
            Store32(line, kind);
            Store32(line + 4, kNone);
            Store32(line + 332, kNone);
            Store32(list + 6040, Load32(list + 6040) + 1);
        }
    };
    AddLines(missing, kMissing);
    AddLines(empty, kEmpty);
    return isMatchmaking;
})

// Would something that an AI character throws fly freely, past walls and past its friends? The arc is tried in short straight steps.
//   In:  r3 actor: the character
//        r4 start: where it begins
//        f1 time: how long it flies
//        r6 speedAt: its speed
//        f2 falls: how fast it falls
//        r8 ignored: an object that doesn't count
//        r9 leavesOut: 1: some things don't count (1 byte)
//   Out: r3 = 1 when it is free, else 0
// (name unconfirmed)
H3_REPLACE_INT(824F8BD8, actor_arc_is_free, {
    constexpr uint64_t kSomeThings = 4;
    constexpr uint32_t kPartOfTime = 0x820265BC, kStep = 0x8203385C, kMostFriends = 32, kFriendSize = 40;
    const uint32_t actor = ctx.r3.u32, start = ctx.r4.u32, speedAt = ctx.r6.u32, ignored = ctx.r8.u32, leavesOut = ctx.r9.u32;
    const double time = ctx.f1.f64, falls = ctx.f2.f64;
    GuestFrame frame(ctx, base, 1616);
    const uint32_t next = frame.Address(0), position = frame.Address(16), way = frame.Address(32), wayToo = frame.Address(48),
        hit = frame.Address(64);
    // Its friends stand around it, and shall not be hit
    const uint32_t friends = frame.Address(160);  // {which, +4 place, +16 .., .., +36 how large}
    const int32_t friendCount = int16_t(Call(ctx, base, actor_list_obstacles, actor, kMostFriends, friends));
    uint64_t counts = Load64(kLineTestWaySimple);
    if (True(leavesOut))
        counts &= ~kSomeThings;
    Copy(position, start, 12);
    const double x = Real(speedAt), y = Real(speedAt + 4), half = Real(kHalf), step = Real(kStep);
    double up = Real(speedAt + 8);
    const double end = Single(time * Real(kPartOfTime));  // near its end it may hit something
    double from = Real(kZero), to = end < step ? end : step;
    for (;;)
    {
        // Where is it after this step?
        const double passed = Single(to - from), oldX = Real(position), oldY = Real(position + 4), oldZ = Real(position + 8);
        const double newX = Single(x * passed + oldX), newY = Single(y * passed + oldY);
        const double newZ = Single(Single(Single(passed * passed) * falls) * half + Single(passed * up + oldZ));
        StoreFloat(next, newX);
        StoreFloat(next + 4, newY);
        StoreFloat(next + 8, newZ);
        StoreFloat(way, Single(newX - oldX));
        StoreFloat(way + 4, Single(newY - oldY));
        StoreFloat(way + 8, Single(newZ - oldZ));
        Store16(hit + 32, 0xFFFF);
        // Is there a wall or a thing in the way?
        if (True(Call(ctx, base, collision_test_vector, Whole{counts}, 0u, position, way, ignored, kNone, kNone, hit)))
            return 0;
        StoreFloat(wayToo, Single(newX - Real(position)));
        StoreFloat(wayToo + 4, Single(newY - Real(position + 4)));
        StoreFloat(wayToo + 8, Single(newZ - Real(position + 8)));
        // Does it come too near to a friend?
        for (int32_t i = 0; i < friendCount; ++i)
        {
            const uint32_t each = friends + uint32_t(i) * kFriendSize;
            ctx.f1.f64 = Real(each + 36);
            if (True(Call(ctx, base, segments_come_near, position, wayToo, each + 4, each + 16)))
                return 0;
        }
        // The next step. It becomes faster downward
        Copy(position, next, 12);
        from = to;
        to = Single(to + step);
        up = Single(passed * falls + up);
        if (to > end)
            to = end;
        if (!(from < end))
            return 1;
    }
})

// Lets an AI character follow one more command script after those that it follows already.
//   In:  r3 the character; r4 (2 bytes) which script; r5 passed on
//   Out: r3 = the new one, or NONE
// (name unconfirmed)
H3_REPLACE_INT(824FBD30, actor_add_command_script, {
    constexpr uint32_t kScriptSize = 392;  // {.., +16 the next one, ..}
    const uint32_t actor = ctx.r3.u32, thread = ctx.r5.u32, script = SignedHalf(ctx.r4.u32);
    GuestFrame frame(ctx, base, 48);
    const uint32_t made = Call(ctx, base, command_script_new, actor, script, thread);
    if (made == kNone)
        return made;
    const uint32_t record = TlsElement(ctx, kActors, actor, kActorSize);
    uint32_t end = record + 2688;
    while (Load32(end) != kNone)
        end = TlsElement(ctx, tls::kCommandScripts, Load32(end), kScriptSize) + 16;
    Store32(end, made);

    // Forget where it was going
    Store8(record + 1836, 0);
    Store32(record + 1892, kNone);
    for (const uint32_t at : {1896u, 2012u, 2014u, 1828u})
        Store16(record + at, 0);
    Call(ctx, base, destination_initialize, record + 1724);
    return made;
})

// Takes an AI character out of the game: ends what it does, and takes it out of everything that knows it.
//   In:  r3 the character; r4 (byte) 1: its squad and its task forget it too
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(82501138, actor_delete, {
    constexpr uint32_t kBehaviorSize = 12, kBehaviorCount = 197, kNoPlace = 0x8272D274;
    constexpr uint32_t kPropSize = 60, kScriptSize = 392;  // slots; sizes
    const uint32_t actor = ctx.r3.u32, isForGood = ctx.r4.u32, record = TlsElement(ctx, kActors, actor, kActorSize);
    const uint32_t squad = Load32(record + 48);
    GuestFrame frame(ctx, base, 128);
    const uint32_t found = frame.Address(0), cursor = frame.Address(4);

    // End its behaviors, the one on top first. Each has its own memory
    for (int32_t level = Short(record + 644); level >= 0; level = int16_t(level - 1))
    {
        const uint32_t memory = level < 8 ? record + uint32_t(Short(record + (uint32_t(level) + 314) * 2)) + 116 : 0;
        const int32_t which = memory != 0 ? Short(memory) : -1;
        if (which < 0 || which >= int32_t(kBehaviorCount))
            continue;
        const uint32_t behavior = Load32(kBehaviorTable + uint32_t(which) * kBehaviorSize);
        if (const uint32_t end = behavior != 0 ? Load32(behavior + 28) : 0; end != 0)
            CallIndirect(ctx, base, end, actor, memory);
    }
    Store16(record + 644, 0xFFFF);
    for (uint32_t script = Load32(record + 2688); script != kNone;)
    {
        const uint32_t next = Load32(TlsElement(ctx, tls::kCommandScripts, script, kScriptSize) + 16);
        Call(ctx, base, actor_end_command_script, actor, script);
        script = next;
    }

    // Leave the places it had reserved, its target, its squad and its clump
    for (uint32_t i = 0; i < 4; ++i)
    {
        if (const uint32_t place = record + 648 + i * 16; Load16(place) != 0xFFFF && Load32(place + 8) != kNone && Load32(place + 4) == 1)
            Call(ctx, base, reservation_leave, place);
    }
    if (Load32(record + 1360) != kNone)
        Call(ctx, base, actor_forget_target_slot, actor);
    if (Load8(record + 10) == 0)
        Call(ctx, base, actor_leave_squad, actor, isForGood);
    else
        Call(ctx, base, actor_leave_list_without_squad, actor);
    if (const uint32_t clump = Load32(record + 108); clump != kNone)
        Call(ctx, base, actor_remove_from_group, clump, actor);

    // What it knows about others
    for (uint32_t prop = Load32(record + 100); prop != kNone;)
    {
        const uint32_t next = Load32(TlsElement(ctx, kProps, prop, kPropSize) + 36);
        Call(ctx, base, actor_forget_prop, actor, prop);
        if (const uint32_t known = Load32(TlsElement(ctx, kProps, prop, kPropSize) + 20); known != kNone)
            Call(ctx, base, datum_delete, TlsSlot(ctx, tls::kTrackings), known);
        Call(ctx, base, datum_delete, TlsSlot(ctx, kProps), prop);
        prop = next;
    }
    Store32(record + 100, kNone);

    // Those who follow or fight it
    Store32(cursor + 8, kNone);
    Store32(cursor + 4, kNone);
    Store32(cursor, TlsSlot(ctx, kTargets));
    for (;;)
    {
        const uint32_t target = Call(ctx, base, data_iterator_next, cursor);
        Store32(found, target);
        if (target == 0)
            break;
        if (Load32(target + 36) == actor)
            Store32(target + 36, kNone);
    }
    if (Load8(TlsSlot(ctx, tls::kAiGlobals) + 1) != 0)
    {
        Store32(cursor + 8, kNone);
        Store32(cursor + 4, kNone);
        Store32(cursor, TlsSlot(ctx, kActors));
        Store8(found + 16, 0);
    }
    // Without actors of its own the search goes on with the one above, which is at its end
    while (const uint32_t other = Call(ctx, base, ai_iterator_next_marked, found))
    {
        if (other != record)
            Call(ctx, base, actor_behaviors_forget, Load32(found + 20), actor);
    }
    Call(ctx, base, actor_take_firing_position, actor, Load32(kNoPlace));
    if (Load32(record + 1452) != kNone)
        Call(ctx, base, actor_leave_moving_cover, actor);

    // Its body stays, without it
    if (Load8(record + 7) == 0)
    {
        if (const uint32_t unit = Load32(record + 20); unit != kNone)
        {
            if (const uint32_t data = Data(ctx, unit); Load8(data + 154) == 0)
                Store32(data + 1708, Load32(record + 92));
        }
        if (const uint32_t unit = Load32(record + 20); unit != kNone)
        {
            Store32(Data(ctx, unit) + 364, kNone);
            Store32(record + 20, kNone);
            Call(ctx, base, unit_update_held_flags, unit, 0u);
        }
    }
    else if (Load32(record + 24) != kNone)
        Call(ctx, base, actor_release_swarm, actor);  // one of a swarm

    // One less for the squad's task
    if (True(isForGood) && squad != kNone)
    {
        const uint32_t squadRecord = TlsElement(ctx, tls::kSquads, squad, kSquadSize), level = Load32(kScenario);
        const int32_t objective = Short(squadRecord + 96), task = Short(squadRecord + 98);
        if (objective >= 0 && objective < int32_t(Load32(level + 1820)) && task >= 0
            && task < int32_t(Load32(Load32(level + 1824) + uint32_t(objective) * 20 + 8)))
            Call(ctx, base, ai_task_chain_add_actor, uint32_t(objective), uint32_t(task), actor);
    }
    Call(ctx, base, actor_set_active, actor, 0u);
    return Call(ctx, base, datum_delete, TlsSlot(ctx, kActors), actor);
})

// Puts an AI character into another squad, or into none. When that has another task, the character reacts to it.
//   In:  r3 actor: the character
//        r4 the squad, or -1
//   Out: r3 = a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(82503138, actor_change_squad, {
    constexpr uint32_t kTaskSize = 204;
    const uint32_t actor = ctx.r3.u32, squad = ctx.r4.u32, record = TlsElement(ctx, kActors, actor, kActorSize);
    const bool hasSquad = int16_t(squad) != -1;
    GuestFrame frame(ctx, base, 80);
    const auto SquadRecord = [&](uint32_t which) { return TlsElement(ctx, tls::kSquads, which, kSquadSize); };  // {.., +96 objective, +98 task, ..}
    int32_t objective = -1, task = -1, oldObjective = -1, oldTask = -1;
    if (hasSquad)
    {
        objective = Short(SquadRecord(squad) + 96);
        task = Short(SquadRecord(squad) + 98);
    }
    // Leave the old squad, and remember what its task was
    Call(ctx, base, actor_forget_points, actor, 0u);
    if (Load8(record + 10) == 0)
    {
        if (const uint32_t old = Load32(record + 48); old != kNone)
        {
            oldObjective = Short(SquadRecord(old) + 96);
            oldTask = Short(SquadRecord(old) + 98);
            Call(ctx, base, actor_leave_squad, actor, 0u);
        }
    }
    else
        Call(ctx, base, actor_leave_list_without_squad, actor);
    // Go into the new one. Without a squad it only begins to think by itself
    const uint32_t result = hasSquad ? Call(ctx, base, squad_add_actor, actor, squad, 1u) : Call(ctx, base, actor_switch_on, actor);
    // The same task as before: nothing to do
    if (objective == -1 || task == -1 || objective == oldObjective || task == oldTask)
        return result;
    const uint32_t tasks = Load32(Load32(Load32(kScenario) + 1824) + uint32_t(objective) * 20 + 12);
    return Call(ctx, base, actor_begin_first_actions, actor, tasks + uint32_t(task) * kTaskSize);
})

// May an AI character begin to do something that has its own animation, such as changing the form of a flood creature?
//   In:  r3 the character; r5 which form, for a setting of its task too
//   Out: r3 = 1 or 0
// (name unconfirmed)
H3_REPLACE_INT(8250B6E8, actor_may_change_form, {
    constexpr uint32_t kIsForbidden = 0x828C494B, kSpecialState = 7;  // (byte); a state of a unit
    enum Form : uint32_t { kShoots = 0, kTank = 1, kSneaks = 2 };
    const uint32_t actor = ctx.r3.u32, form = ctx.r5.u32, record = TlsElement(ctx, kActors, actor, kActorSize);
    GuestFrame frame(ctx, base, 32);
    if (Load8(kIsForbidden) != 0 || Short(record + 1156) > 0)
        return 0;
    const uint32_t unit = Load32(record + 20);
    if (unit == kNone || True(Call(ctx, base, unit_does_action, unit, uint32_t(h3::native::actions::kMorph))) || Load16(record + 1168) != 0xFFFF)
        return 0;
    if (True(Call(ctx, base, actor_task_has_setting, actor, form)))
        return 0;
    const uint32_t data = Data(ctx, unit), state = Load32(data + uint32_t(Short(data + 358)));
    if (state != kSpecialState)
        return state == 0 ? 1 : 0;
    // From one of the two light forms only into the other one
    const auto FormNow = [&] { return Call(ctx, base, actor_get_morph_form, actor); };
    return (FormNow() == kSneaks && form == kShoots) || (FormNow() == kShoots && form == kSneaks) ? 1 : 0;
})
