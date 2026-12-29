// Menus: what the players' controllers do there, how the parts of a menu read what their tags say, scroll, move and end.
// And the numbers for the full-screen effects that come and go in some scenes.
//
// They call other functions of the game or change its memory, in the same order as the original.
// H3Native/README.md explains how to read these functions; names are guesses.

#include "comes_from.h"
#include "game/game_state_layout.h"
#include "objects/call_helpers.h"
#include "replace.h"
#include "types/variables_drawing.h"
#include "types/variables_levels.h"
#include "types/variables_menus.h"
#include "types/variables_players.h"

#include <algorithm>
#include <cmath>
#include <cstdint>

H3_GAME_FUNCTION(82082070, csstrncpy);
H3_GAME_FUNCTION(82089438, latched_value_get_byte);
H3_GAME_FUNCTION(82089490, latched_value_get_word);
H3_GAME_FUNCTION(820894E8, user_interface_navigation_delay_elapsed);
H3_GAME_FUNCTION(820ABB28, script_datum_delete_clearing_references);
H3_GAME_FUNCTION(820EA558, tag_function_evaluate);
H3_GAME_FUNCTION(820EAA18, function_interpolate_linear);
H3_GAME_FUNCTION(821169F0, periodic_function_evaluate);
H3_GAME_FUNCTION(82134490, list_line_set_text);
H3_GAME_FUNCTION(8214C8A8, render_target_choose);
H3_GAME_FUNCTION(82167948, device_choose_texture);
H3_GAME_FUNCTION(82167BE0, device_set_texture_clamp);
H3_GAME_FUNCTION(82167F00, device_set_bool_constants);
H3_GAME_FUNCTION(82168B98, device_set_blend_enable);
H3_GAME_FUNCTION(82168C18, device_set_blend_operation);
H3_GAME_FUNCTION(82168C98, device_set_source_blend);
H3_GAME_FUNCTION(82168D18, device_set_destination_blend);
H3_GAME_FUNCTION(8216EC10, picture_clear);
H3_GAME_FUNCTION(8217A188, device_set_pixel_constants);
H3_GAME_FUNCTION(821849E8, shader_set_color_matrix);
H3_GAME_FUNCTION(82195E88, texture_set_filter_mode);
H3_GAME_FUNCTION(8224D250, level_script_start);
H3_GAME_FUNCTION(8228EF98, animation_channel_set_speed);
H3_GAME_FUNCTION(822FBA78, animation_channel_get_frames_remaining);
H3_GAME_FUNCTION(82467F40, screen_target_get_texture);
H3_GAME_FUNCTION(82470A18, menu_stick_update);
H3_GAME_FUNCTION(82470D70, menus_press_button);
H3_GAME_FUNCTION(82474178, first_person_try_to_start_movement);
H3_GAME_FUNCTION(8247EC30, menus_take_button);
H3_GAME_FUNCTION(8247F640, user_interface_find_screen);
H3_GAME_FUNCTION(82482A48, triple_value_get);
H3_GAME_FUNCTION(82484E90, menu_memory_allocate);
H3_GAME_FUNCTION(824859B8, screen_apply_definition);
H3_GAME_FUNCTION(82485B10, menu_screen_make_parts);
H3_GAME_FUNCTION(82485D90, menu_screen_light_first);
H3_GAME_FUNCTION(82486700, list_go_to_data_line);
H3_GAME_FUNCTION(82486F80, window_move_to_players_part);
H3_GAME_FUNCTION(82487228, screen_item_construct);
H3_GAME_FUNCTION(824879E8, color_from_wheel);
H3_GAME_FUNCTION(82489570, widget_create);
H3_GAME_FUNCTION(82489610, menu_part_place);
H3_GAME_FUNCTION(824896B0, menu_forget_places);
H3_GAME_FUNCTION(82489BF8, widget_read_layout);
H3_GAME_FUNCTION(8248A150, menu_screen_make_text);
H3_GAME_FUNCTION(8248A288, menu_screen_make_picture);
H3_GAME_FUNCTION(8248A410, widget_make_parts);
H3_GAME_FUNCTION(8248B648, widget_find_own_screen);
H3_GAME_FUNCTION(8248B808, menu_part_get_color);
H3_GAME_FUNCTION(8248BCE8, menu_delete_parts);
H3_GAME_FUNCTION(8248CB08, widget_get_fixed_point);
H3_GAME_FUNCTION(8248E0A8, record_60_initialize);
H3_GAME_FUNCTION(8249FD48, chud_piece_draw_in_world);
H3_GAME_FUNCTION(824E1340, group_widget_apply_definition);
H3_GAME_FUNCTION(824E1460, menu_make_parts);
H3_GAME_FUNCTION(824E18B8, record_104_clear);
H3_GAME_FUNCTION(824E2588, list_widget_apply_definition);
H3_GAME_FUNCTION(824E2680, list_make_arrows);
H3_GAME_FUNCTION(824E2788, menu_list_count);
H3_GAME_FUNCTION(824E2830, menu_list_get_line);
H3_GAME_FUNCTION(824E2A98, list_widget_get_data);
H3_GAME_FUNCTION(824E2C78, menu_list_get_data_line);
H3_GAME_FUNCTION(824E43E8, hud_animation_position_get);
H3_GAME_FUNCTION(824E4618, hud_animation_vector_get);
H3_GAME_FUNCTION(8258CB80, RtlFreeHeap);
H3_GAME_FUNCTION(8258D720, library_global_get);
H3_GAME_FUNCTION(8258E090, memory_copy);  // memcpy
H3_GAME_FUNCTION(8258E5C0, memory_fill);  // memset

namespace
{
    using namespace h3::native;
    namespace tls = h3::native::game::tls;  // the list of each thread: where the parts of the game's state are
    using namespace h3::native::objects::call_helpers;
    using namespace h3::native::vars;
    namespace vars = h3::native::vars;
    using objects::Load16;
    using objects::Load32;
    using objects::Load8;
    using objects::ShiftBit;
    using objects::Single;
    using objects::TlsSlot;
    namespace ppc = cseries::ppc;

    constexpr uint32_t kDeadZone = 15000;               // a stick that is pushed less doesn't count (it goes up to 32767)

    // Bit 0 of `how` says that a part of a menu that has ended also gives its memory back
    uint32_t FreePart(PPCContext& ctx, uint8_t* base, uint32_t part, uint32_t how)
    {
        if ((how & 1) != 0)
            Call(ctx, base, RtlFreeHeap, Call(ctx, base, library_global_get), 0u, part);
        return part;
    }

    // Takes over a list from a tag {how many, where, a third word}, but not an empty one
    void CopyFilledList(uint32_t to, uint32_t from)
    {
        if (int32_t(Load32(from)) > 0 && Load32(from + 4) != 0)
            Copy(to, from, 12);
    }
    // Takes over the handle of another tag, if it is given. Neither -1 nor 0 is one
    bool IsGiven(uint32_t handle) { return handle != kNone && handle != 0; }

    // Reads the general part of a layout for a part of a menu: moved by where the part itself is now
    uint32_t ReadLayout(PPCContext& ctx, uint8_t* base, uint32_t part, uint32_t layout, uint32_t moved, uint32_t emptyIsNotGiven)
    {
        Call(ctx, base, menu_part_get_color, Call(ctx, base, triple_value_get, part + 16), moved);
        return Call(ctx, base, widget_read_layout, Load32(part + 8), layout, part + 200, moved, emptyIsNotGiven);
    }

    // How far a value of a menu's animation has gone from one moment to the next: 0 to 1
    double CurveValue(PPCContext& ctx, uint8_t* base, uint32_t curve)
    {
        if (Load32(curve + 12) == 0 || int32_t(Load32(curve)) <= 0)
            return Real(kZero);
        ctx.f2.f64 = Real(kOne);
        Call(ctx, base, tag_function_evaluate, curve);  // takes the time in f1, where the caller left it
        Call(ctx, base, function_interpolate_linear, curve);
        return ctx.f1.f64;
    }
}

// Looks what the players do with their controllers, and tells the menus: a pressed button, a stick, or the directional pad, which
// counts as a stick there. A pressed button ends the search, so that two players can't do something in the same moment.
//   In:  r3 the time in milliseconds, handed on
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(82470398, controllers_tell_menus, {
    constexpr uint32_t kControllerSize = 256, kWasMoved = 0x8319A508;
    constexpr uint32_t kPadUp = 24, kPadDown = 36, kPadLeft = 48, kPadRight = 60, kLeftStick = 220, kRightStick = 224;
    // The menu's numbers for what can happen
    constexpr uint32_t kUp = 5, kLeft = 6, kDown = 7, kRight = 8;
    constexpr uint32_t kByPadUp = 8, kByPadDown = 9, kByPadLeft = 10, kByPadRight = 11, kByStick = 16;
    struct Button
    {
        uint32_t place, number;
    };
    // Where each button is in a controller's data, and its number in the menus, in the order in which they count
    constexpr Button kButtons[] = {{120, 10}, {132, 11}, {144, 12}, {156, 13}, {168, 14}, {180, 15},
                                   {72, 6},   {84, 7},   {0, 0},    {12, 1},   {96, 8},   {108, 9}};
    const uint32_t time = ctx.r3.u32;
    GuestFrame frame(ctx, base, 192);
    const uint32_t stick = frame.Address(4), event = frame.Address(16);  // {x, +2 y}
    const auto InZone = [](int32_t value) { return std::abs(value) < int32_t(kDeadZone) ? 0 : value; };
    const auto SetStick = [&](int32_t x, int32_t y) {
        Store16(stick, uint32_t(x));
        Store16(stick + 2, uint32_t(y));
    };
    // What a button {.., +2 its number, +3 (bit 0) it is taken, .., +8 and +9 for whom} has to say. Nothing if it is taken or for others
    const auto LatchedByte = [](uint32_t button) -> uint32_t {
        const int32_t only = Byte(button + 9);
        if ((Load8(button + 3) & 1) != 0 || (only != -1 && only != Byte(button + 8)))
            return 0;
        return Load8(button + 2);
    };
    for (uint32_t user = 0; user < 4; ++user)
    {
        const uint32_t controller = vars::kButtons + user * kControllerSize;
        SetStick(0, 0);
        for (const Button& button : kButtons)
        {
            // (For the first two the original has a copy of sub_82089438 here)
            const bool isCopied = &button < kButtons + 2;
            const uint32_t at = controller + button.place;
            if ((isCopied ? LatchedByte(at) : Call(ctx, base, latched_value_get_byte, at) & 0xFF) == 1)
                return Call(ctx, base, menus_press_button, user, button.number);
        }

        // The left stick moves through the menu
        uint32_t from = kByStick;
        int32_t x = 0, y = 0;
        if (Load32(controller + kLeftStick) != 0)
        {
            x = InZone(Short(controller + kLeftStick));
            y = InZone(Short(controller + kLeftStick + 2));
            SetStick(x, y);
        }
        if (x == 0 && y == 0)
        {
            // Or the pad. It repeats while it is held, but not at once
            uint32_t held = 0;
            const auto IsPushed = [&](uint32_t which, uint32_t isUpOrDown) {
                const uint32_t button = controller + which, since = Call(ctx, base, latched_value_get_word, button) & 0xFFFF;
                return True(Call(ctx, base, user_interface_navigation_delay_elapsed, isUpOrDown,
                    Call(ctx, base, latched_value_get_byte, button), since));
            };
            const auto Look = [&](uint32_t which, uint32_t isUpOrDown, uint32_t number, int32_t right, int32_t up) {
                if (!IsPushed(which, isUpOrDown))
                    return;
                x = right;
                y = up;
                from = number;
                ++held;
            };
            Look(kPadUp, 1, kByPadUp, 0, 1);
            Look(kPadDown, 1, kByPadDown, 0, -1);
            Look(kPadRight, 0, kByPadRight, 1, 0);
            Look(kPadLeft, 0, kByPadLeft, -1, 0);
            if (held > 1)
                x = y = 0;  // two at the same time mean nothing
            x *= 32767;     // as if the stick were pushed all the way
            y *= 32767;
            SetStick(x, y);
        }
        // Tell the menu; once more when the stick is let go
        const uint32_t wasMoved = kWasMoved + user;
        const auto TellStick = [&](uint32_t which) { Call(ctx, base, menu_stick_update, which, user, stick, time, from); };
        if (x != 0 || y != 0)
        {
            TellStick(0);
            Store8(wasMoved, 1);
        }
        else if (Load8(wasMoved) != 0)
        {
            TellStick(0);
            Store8(wasMoved, 0);
        }

        // The right stick, which also becomes an event of its own
        if (Load32(controller + kRightStick) == 0)
            continue;
        const int32_t rightY = InZone(Short(controller + kRightStick + 2));
        SetStick(InZone(Short(controller + kRightStick)), rightY);
        if (Load32(stick) == 0)
            continue;
        TellStick(1);
        const int32_t movedX = Short(stick), movedY = Short(stick + 2);
        uint32_t direction;
        if (std::abs(movedX) >= int32_t(kDeadZone))
            direction = movedX > 0 ? kRight : kLeft;
        else if (std::abs(movedY) >= int32_t(kDeadZone))
            direction = movedY > 0 ? kUp : kDown;
        else
            continue;
        Store32(event + 4, user);
        Store32(event + 8, from);
        Store16(event + 12, kNone);
        Store32(event, direction);
        Call(ctx, base, menus_take_button, kMenus, event);
    }
    return ctx.r3.u32;
})

// Lets something that a player's screen shows go away: its two animations run to their end within the given time.
//   In:  r3 which player at this console (0 to 3); r4 how many ticks it may take
//   Out: r3 = 1, or 0 if there is no such player, or it is going away or gone already
// (name unconfirmed)
H3_REPLACE_INT(82477D50, player_display_begin_to_leave, {
    constexpr uint32_t kDisplaySize = 9264, kPartSize = 4540, kLeaving = 39;
    constexpr uint32_t kIsLeaving = 0x10, kIsEmpty = 0x20, kIsGone = 0x40;  // bits
    const uint32_t user = ctx.r3.u32;
    const int32_t ticks = int32_t(ctx.r4.u32);
    if (user > 3)
        return 0;
    const uint32_t display = TlsSlot(ctx, tls::kFirstPersonWeapons) + user * kDisplaySize;
    if ((Load32(display) & (kIsLeaving | kIsEmpty | kIsGone)) != 0)
        return 0;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 80);
    bool isAnyPlaying = false;
    for (uint32_t i = 0; i < 2; ++i)
    {
        const uint32_t animation = display + 92 + i * kPartSize;
        if (!True(Call(ctx, base, first_person_try_to_start_movement, user, i, kLeaving, 0u)))
            continue;
        isAnyPlaying = true;
        if (ticks <= 0)
            continue;
        // It plays as much faster as is needed to be done in time
        const auto Left = [&] {
            Call(ctx, base, animation_channel_get_frames_remaining, animation);
            return ctx.f1.f64;
        };
        const double pictures = Left() > Real(kOne) ? Left() : Real(kOne);
        ctx.f1.f64 = Single(pictures / Single(double(ticks)));
        // At 60 ticks per second, H3Recomp/hooks/first_person_weapons.cpp corrects the speed here
        const h3::native::ComesFrom place(ctx, 0x82477E34);
        Call(ctx, base, animation_channel_set_speed, animation);
    }
    const uint32_t others = Load32(display) & ~(kIsLeaving | kIsGone);
    Store32(display, others | (isAnyPlaying ? kIsLeaving : kIsGone));
    return 1;
})

// Empties the lines of a list in a menu.
//   In:  r3 the list {.., +337 in each line of 232 bytes: it is shown}
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(8247AEC8, list_clear_lines, {
    constexpr uint32_t kLines = 5, kLineSize = 232, kIsShown = 337, kNoText = 0x82000A74;
    const uint32_t list = ctx.r3.u32;
    GuestFrame frame(ctx, base, 32);
    for (uint32_t i = 0; i < kLines; ++i)
        Store8(list + kIsShown + i * kLineSize, 0);
    for (const uint32_t line : {1u, 0u, 2u, 3u})
        Call(ctx, base, list_line_set_text, list, kNoText, kNone, kNone, line);
    return ctx.r3.u32;
})

// Reads everything about a screen of the menus from its tag again. The tag can be based on another one: then that is read first, and
// this one changes what is different.
//   In:  r3 the screen {.., +64 its name, .., +224 to +244 lists, .., +268 what the tag says, +272 the name in there}
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(82485478, screen_read_definition, {
    constexpr uint32_t kDefinition = 268, kDefinitionSize = 136, kName = 272;
    const uint32_t screen = ctx.r3.u32, name = Load32(screen + kName);
    GuestFrame frame(ctx, base, 176);
    const uint32_t usual = frame.Address(0);
    const uint32_t tag = Call(ctx, base, user_interface_find_screen, name);
    // What was there goes away
    Call(ctx, base, menu_delete_parts, screen);
    // Begin with the usual values, but keep the name
    Call(ctx, base, screen_item_construct, usual);
    Call(ctx, base, memory_copy, screen + kDefinition, usual, kDefinitionSize);
    Store32(screen + kName, name);
    for (uint32_t i = 0; i < 8; i += 4)
    {
        Store32(screen + 224 + i, 0);
        Store32(screen + 232 + i, 0);
        Store32(screen + 240 + i, kNone);
    }
    // First the tag that it is based on, and then its own
    if (tag != kNone)
    {
        const uint32_t own = TagData(tag), basedOn = Load32(own + 72);
        if (basedOn != kNone)
            Call(ctx, base, screen_apply_definition, screen, TagData(basedOn), 0u);
        Call(ctx, base, screen_apply_definition, screen, own, basedOn != kNone ? 1u : 0u);
    }
    // The parts of the menu find it by this name
    Store32(screen + 64, Load32(screen + kName));
    Call(ctx, base, window_move_to_players_part, screen);
    return Call(ctx, base, menu_screen_make_parts, screen, screen + kDefinition);
})

// A screen of the menus opens. Some have a script of the level that plays behind them, such as a moving camera: starts it, and ends the one
// before.
//   In:  r3 the screen {.., +400 which script of the level, or -1}
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(82485560, screen_open_with_script, {
    constexpr uint32_t kScriptSize = 52;
    const uint32_t screen = ctx.r3.u32;
    GuestFrame frame(ctx, base, 32);
    Call(ctx, base, menu_screen_light_first, screen);
    const int32_t script = Short(screen + 400);
    if (script != -1)
    {
        if (const uint32_t running = Load32(kMenuScript); running != kNone)
        {
            // Is it still the same one? The upper half of a handle is a number that each new entry of the table changes
            const uint32_t threads = TlsSlot(ctx, tls::kTrackedScriptThreads), index = running & 0xFFFF;
            if (int32_t(index) < int32_t(Load32(threads + 56)))
                if (const uint32_t mark = Load16(Load32(threads + 68) + Load32(threads + 36) * index);
                    mark != 0 && mark == Load16(kMenuScript))
                    Call(ctx, base, script_datum_delete_clearing_references, running);
            Store32(kMenuScript, kNone);
        }
        // Start it {.., +32 (2 bytes) where the script begins}
        const uint32_t record = Load32(Load32(kScenario) + 1016) + uint32_t(script) * kScriptSize;
        Store32(kMenuScript, Call(ctx, base, level_script_start, uint32_t(script), uint32_t(Short(record + 32)), 0u));
    }
    return Call(ctx, base, menu_forget_places, screen);
})

// Takes over what a tag says about a screen of the menus. What the tag leaves open stays as it was.
//   In:  r3 the screen; r4 the tag's data; r5 1: an empty rectangle means that it isn't given
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(824859B8, screen_apply_definition, {
    constexpr uint32_t kNameLength = 32;
    const uint32_t screen = ctx.r3.u32, definition = ctx.r4.u32, emptyIsNotGiven = ctx.r5.u32;
    GuestFrame frame(ctx, base, 32);
    Call(ctx, base, widget_read_layout, Load32(screen + 8), definition, screen + 268, 0u, emptyIsNotGiven);
    if (Load32(definition + 76) != 0)
        Store32(screen + 324, Load32(definition + 76));
    if (IsGiven(Load32(definition + 56)))
        Store32(screen + 320, Load32(definition + 56));
    // Its data sources, groups and buttons
    CopyFilledList(screen + 328, definition + 80);
    CopyFilledList(screen + 340, definition + 92);
    CopyFilledList(screen + 352, definition + 104);
    if (IsGiven(Load32(definition + 128)))
        Store32(screen + 364, Load32(definition + 128));
    // A short text, and which script of the level plays behind it
    if (Load8(definition + 132) != 0)
    {
        Call(ctx, base, csstrncpy, screen + 368, definition + 132, kNameLength);
        Store8(screen + 368 + kNameLength - 1, 0);
    }
    else
        Store8(screen + 368, 0);
    Store16(screen + 400, Load16(definition + 164));
    return ctx.r3.u32;
})

// Tells the graphics chip the numbers for a full-screen effect: how light, dark and colored the picture gets, and how it is torn.
// They come from the effect's tag, as curves over the time.
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(82488100, screen_effect_set_numbers, {
    constexpr uint32_t kNumbers = 57, kNumberCount = 16;  // the first one, and how many times four of them
    constexpr uint32_t kHasPlaceSwitch = 8;               // which switch of the chip's program
    const uint32_t definition = TagData(Load32(TlsSlot(ctx, tls::kCortanaEffect)));
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 352);
    const uint32_t hasPlace = frame.Address(0), place = frame.Address(16), numbers = frame.Address(32);
    Call(ctx, base, memory_fill, numbers, 0u, 256u);
    for (uint32_t i = 0; i < 16; i += 4)
        StoreFloat(place + i, Real(kOne));
    Store32(hasPlace, 0);
    // Each number is four floats. These three begin with 1, all others with 0
    for (const uint32_t which : {0u, 2u, 15u})
        Copy(numbers + which * 16, place, 16);

    // The value of a curve at this time. Some also have values for the time before and after
    const auto Get = [&](PPCFunc* evaluate, uint32_t curve, uint32_t to, uint32_t second, uint32_t third) {
        if (Load32(curve) != 0)
            Call(ctx, base, evaluate, Load32(curve + 4), Load32(TlsSlot(ctx, tls::kCortanaEffect) + 8), to, second, third);
    };
    const auto Number = [&](uint32_t which) { return numbers + which * 16; };
    // The first element of a list in the tag, or 0
    const auto First = [&](uint32_t list) { return Load32(definition + list) != 0 ? Load32(definition + list + 4) : 0; };
    if (const uint32_t colors = First(80); colors != 0)
    {
        Get(hud_animation_vector_get, colors + 12, Number(1), 0, 0);
        Get(hud_animation_vector_get, colors + 24, Number(0), 0, 0);
    }
    if (const uint32_t noise = First(92); noise != 0)
    {
        Get(hud_animation_vector_get, noise, Number(2), 0, 0);
        Get(hud_animation_vector_get, noise + 12, Number(14), Number(12), Number(13));
        Get(hud_animation_vector_get, noise + 36, Number(15), 0, 0);
    }
    if (const uint32_t places = First(116); places != 0)
    {
        Get(hud_animation_position_get, places, Number(5), Number(3), Number(4));
        Get(hud_animation_vector_get, places + 12, Number(8), Number(6), Number(7));
        if (Load32(places + 24) != 0)
        {
            Get(hud_animation_position_get, places + 24, place, Number(9), Number(10));
            ctx.f1.f64 = Real(place);
            ctx.f2.f64 = Real(place + 4);
            Call(ctx, base, color_from_wheel, ctx.r3.u32, ctx.r4.u32, Number(11));  // r3 and r4 stay empty: f1 and f2 are the first two
            Store32(hasPlace, 1);
        }
    }
    Call(ctx, base, device_set_bool_constants, Load32(kDevice), kHasPlaceSwitch, hasPlace, 1u);
    // The last value has one bit for each group of numbers that has changed
    return Call(ctx, base, device_set_pixel_constants, Load32(kDevice), kNumbers, numbers, kNumberCount, Whole{uint64_t(31) << 45});
})

// Chooses the picture of the light that goes over the screen, for the function that draws it.
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(824883B0, screen_glow_choose_picture, {
    constexpr uint32_t kSurfaceSize = 40;
    const uint32_t handle = Load32(kScreenTexture);
    if (handle == kNone)
        return ctx.r3.u32;
    // Such a handle was made while the game runs {.., +12 the texture}
    const uint32_t surface = Load32(Load32(kViewTextureList) + 68) + (handle & 0xFFFF) * kSurfaceSize;
    if (surface == 0)
        return ctx.r3.u32;
    GuestFrame frame(ctx, base, 48);
    const uint32_t texture = frame.Address(0);
    Store32(texture, Load32(surface + 12));
    // It isn't repeated at its edges
    Call(ctx, base, device_choose_texture, 0u, texture);
    Call(ctx, base, device_set_texture_clamp, 0u, 1u, 1u, 1u);
    // How to choose points between the picture's own ones. Only told when it was something else
    if (Load32(kSamplerSettings) != 1)
    {
        Store32(kSamplerSettings, 1);
        Call(ctx, base, texture_set_filter_mode, Load32(kDevice), 0u, 1u, 1u);
    }
    return ctx.r3.u32;
})

// Draws a soft light over the middle of the screen: a square that is a little larger than the screen's shorter side, added to what
// is there.
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(82488460, screen_glow_draw, {
    constexpr uint32_t kTarget = 17, kShader = 13, kAdd = 1, kChoosePicture = 0x824883B0;  // the function above
    constexpr uint32_t kLarger = 0x8205898C, kFrom = 0x82058988, kTo = 0x82028EF4;         // 1.17, -0.4 and 1.4
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 80);
    const uint32_t middle = frame.Address(0), part = frame.Address(16), square = frame.Address(32);
    Call(ctx, base, render_target_choose, 0u, kTarget);
    if (Load32(kBlendWay) != kAdd)
    {
        // New points are added to the old ones: each counts fully
        const uint32_t device = Load32(kDevice);
        Store32(kBlendWay, kAdd);
        Call(ctx, base, device_set_blend_enable, device, 1u);
        Call(ctx, base, device_set_blend_operation, device, 0u);
        Call(ctx, base, device_set_source_blend, device, 1u);
        Call(ctx, base, device_set_destination_blend, device, 1u);
    }
    const uint32_t canDraw = Call(ctx, base, screen_target_get_texture, 1u);
    ctx.f1.f64 = Real(kOne);
    Call(ctx, base, picture_clear, 15u, 0u);
    if (canDraw == 0)
        return ctx.r3.u32;
    const double wide = Real(kDisplayWidth), high = Real(kDisplayHeight);
    const double size = Single((wide > high ? high : wide) * Real(kLarger));
    StoreFloat(middle, Single(wide * Real(kHalf)));
    StoreFloat(middle + 4, Single(high * Real(kHalf)));
    StoreFloat(middle + 8, Real(kZero));
    // {left, right, top, bottom}: of the picture (more than all of it, so that it ends softly), and on the screen
    for (uint32_t i = 0; i < 16; i += 8)
    {
        StoreFloat(part + i, Real(kFrom));
        StoreFloat(part + i + 4, Real(kTo));
        StoreFloat(square + i, -size);
        StoreFloat(square + i + 4, size);
    }
    return Call(ctx, base, chud_piece_draw_in_world, square, middle, part, part, part, kChoosePicture, kShader);
})

// Draws the full-screen effect's own picture over the screen. It trembles a little.
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(824886F0, screen_effect_draw, {
    constexpr uint32_t kTarget = 67, kUsualTarget = 1, kShader = 22, kChoosePicture = 0x82488618, kNoise = 10;
    constexpr uint32_t kPart = 0x82022510, kTremble = 0x8203385C, kSpeed = 0x82730450;              // 0.8, 0.2, how fast it trembles
    constexpr uint32_t kFirstShift = 0x82058B0C, kSecondShift = 0x82058B08, kWhole = 0x82058B10;    // 97.4, 84.8, 1.0
    const uint32_t definition = TagData(Load32(TlsSlot(ctx, tls::kCortanaEffect)));
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 128);
    const uint32_t scale = frame.Address(0), moved = frame.Address(16), middle = frame.Address(32), square = frame.Address(48);
    Call(ctx, base, render_target_choose, 0u, kTarget);
    if (Load32(kBlendWay) != 0)
    {
        Store32(kBlendWay, 0);
        Call(ctx, base, device_set_blend_enable, Load32(kDevice), 0u);
    }
    const double half = Real(kHalf), zero = Real(kZero);
    for (uint32_t i = 0; i < 12; i += 4)
    {
        StoreFloat(scale + i, Real(kOne));
        StoreFloat(square + i, zero);
    }
    Copy(moved, kZeroVector, 12);
    // Where it is and how large, as curves over the time
    const auto Time = [&] { return Load32(TlsSlot(ctx, tls::kCortanaEffect) + 8); };
    if (Load32(definition + 80) != 0)
        if (const uint32_t curves = Load32(definition + 84); curves != 0)
        {
            if (Load32(curves + 12) != 0)
                Call(ctx, base, hud_animation_vector_get, Load32(curves + 16), Time(), moved, 0u, 0u);
            if (Load32(curves + 24) != 0)
                Call(ctx, base, hud_animation_vector_get, Load32(curves + 28), Time(), scale, 0u, 0u);
        }
    ctx.f1.f64 = Real(moved);
    ctx.f2.f64 = Real(moved + 4);
    ctx.f3.f64 = Real(moved + 8);
    // Three places stay empty for f1 to f3
    Call(ctx, base, shader_set_color_matrix, TlsSlot(ctx, tls::kHueSaturation), ctx.r4.u32, ctx.r5.u32, ctx.r6.u32, scale, square);

    // A square in the middle, a little smaller than the screen
    const double wide = Real(kDisplayWidth), high = Real(kDisplayHeight);
    StoreFloat(middle, Single(wide * half));
    StoreFloat(middle + 4, Single(high * half));
    StoreFloat(middle + 8, zero);
    const double right = Single(wide * Real(kPart)), bottom = Single(high * Real(kPart));
    StoreFloat(square, -right);
    StoreFloat(square + 4, right);
    StoreFloat(square + 8, -bottom);
    StoreFloat(square + 12, bottom);
    // Two different places of the same noise, so that up and down moves otherwise than to the side
    const double ticksPerSecond = Single(double(Short(TlsSlot(ctx, kGameTime) + 4)));
    const double time = Single(Single(ToReal(Time()) * Real(kSpeed)) / ticksPerSecond);
    const auto Tremble = [&](uint32_t shift) {
        ctx.f1.f64 = Single(time + Real(shift));
        Call(ctx, base, periodic_function_evaluate, kNoise);
        return Single(Single(ctx.f1.f64 - half) * Real(kTremble));
    };
    const double x = Tremble(kFirstShift), y = Tremble(kSecondShift);
    StoreFloat(moved, -x);
    StoreFloat(moved + 4, Single(x + Single(wide * ppc::LoadDouble(kWhole))));
    StoreFloat(moved + 8, -y);
    StoreFloat(moved + 12, Single(y + Single(high * ppc::LoadDouble(kWhole))));
    Call(ctx, base, chud_piece_draw_in_world, square, middle, square, square, moved, kChoosePicture, kShader);
    return Call(ctx, base, render_target_choose, 0u, kUsualTarget);
})

// Makes the texts and pictures that a tag lists for a part of a menu.
//   In:  r3 the part; r4 the two lists {.., +4 how many texts, +8 texts (76 bytes each), .., +16 how many pictures, +20 pictures (108
//        bytes)}; r5 a name that is written into those that want it, or -1; r6 a number for them, or 0
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(82489F08, widget_make_children, {
    constexpr uint32_t kTextSize = 76, kPictureSize = 108;
    constexpr uint32_t kTextTakesName = 0x20000, kPictureTakesName = 0x200;  // bits of +16
    const uint32_t part = ctx.r3.u32, lists = ctx.r4.u32, name = ctx.r5.u32, number = ctx.r6.u32;
    GuestFrame frame(ctx, base, 320);
    const uint32_t text = frame.Address(48), picture = frame.Address(128);
    const bool hasNew = name != kNone || int16_t(number) != 0;
    // The tag itself must stay as it is. So change a copy {.., +26 the number, .., +56 the name}
    const auto WithNew = [&](uint32_t copy, uint32_t record, uint32_t size) {
        Call(ctx, base, memory_copy, copy, record, size);
        if (name != kNone)
            Store32(copy + 56, name);
        if (int16_t(number) != 0)
            Store16(copy + 26, number);
        return copy;
    };
    // The texts
    for (int32_t i = 0; i < int32_t(Load32(lists + 4)); ++i)
    {
        uint32_t record = Load32(lists + 8) + uint32_t(i) * kTextSize;
        if ((Load32(record + 16) & kTextTakesName) != 0 && hasNew)
            record = WithNew(text, record, kTextSize);
        Call(ctx, base, menu_screen_make_text, part, record);
    }
    // And the pictures
    for (int32_t i = 0; i < int32_t(Load32(lists + 16)); ++i)
    {
        uint32_t record = Load32(lists + 20) + uint32_t(i) * kPictureSize;
        Call(ctx, base, record_60_initialize, picture);
        if ((Load32(record + 16) & kPictureTakesName) != 0 && hasNew)
            record = WithNew(picture, record, kPictureSize);
        Call(ctx, base, menu_screen_make_picture, part, record);
    }
    return ctx.r3.u32;
})

// Makes a new picture for a menu.
//   Out: r3 = the part of the menu {its functions, .., +200 what it shows, .., +304 a mark}, or 0 when there is no memory left
// (name unconfirmed)
H3_REPLACE_INT(8248AE38, picture_widget_new, {
    constexpr uint32_t kSize = 312, kKind = 3, kFunctions = 0x82055EB8;
    GuestFrame frame(ctx, base, 16);
    const uint32_t part = Call(ctx, base, menu_memory_allocate, kSize);
    if (part == 0)
        return 0;
    Call(ctx, base, widget_create, part, kKind);
    // Its own functions, and nothing to show yet
    Store32(part, kFunctions);
    Call(ctx, base, record_104_clear, part + 200);
    Store8(part + 304, 0);
    return part;
})

// Works out how large a part of a menu is, and around which point it grows, between two moments of its animation.
//   In:  r3 for which kind of screen; r4 what the animation gives {.., +60 and +64 how large, +68 and +72 around which point}; r6 1: on top
//        of what is there already; r7 and r8 the moments before and after {.., +4 a named point (1 to 9) or 0, +8 another point, +16 and
//        +20 how large, +24 1: has a curve of its own, +28 that}; r9 the usual curve; f1 how much of the time between them is over
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(8248CF68, menu_animation_get_scale, {
    const uint32_t screen = ctx.r3.u32, out = ctx.r4.u32, before = ctx.r7.u32, after = ctx.r8.u32;
    const bool isAdded = True(ctx.r6.u32);
    const uint32_t curve = Load32(before + 24) == 1 ? Load32(before + 28) : ctx.r9.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 96);
    const uint32_t pointBefore = frame.Address(0), pointAfter = frame.Address(8);
    const double part = CurveValue(ctx, base, curve);
    // Sizes are multiplied with what is there
    for (uint32_t i = 0; i < 8; i += 4)
    {
        const double old = isAdded ? Real(out + 60 + i) : Real(kOne), from = Real(before + 16 + i);
        StoreFloat(out + 60 + i, Single(Single(Single(Real(after + 16 + i) - from) * part + from) * old));
    }
    // One of nine named points of the part (its corners, the middle, ...), or any other
    const auto GetPoint = [&](uint32_t moment, uint32_t to) {
        const int32_t named = Short(moment + 4);
        if (named > 0 && named < 10)
            Call(ctx, base, widget_get_fixed_point, screen, uint32_t(named), to);
        else
            Copy(to, moment + 8, 8);
    };
    GetPoint(before, pointBefore);
    GetPoint(after, pointAfter);
    // Points are added to it
    for (uint32_t i = 0; i < 8; i += 4)
    {
        const double old = isAdded ? Real(out + 68 + i) : Real(kZero), from = Real(pointBefore + i);
        StoreFloat(out + 68 + i, Single(Single(Single(Real(pointAfter + i) - from) * part + old) + from));
    }
    return ctx.r3.u32;
})

// Works out which part of its picture a part of a menu shows, or a similar pair of whole numbers, between two moments of its animation.
//   In:  r3 what the animation gives {.., +104 and +106 the two numbers}; r6 and r7 the moments before and after {.., +4 and +6 the
//        numbers, +8 1: has a curve of its own, +12 that}; r8 the usual curve; f1 how much of the time between them is over
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(8248D3C0, menu_animation_get_number_pair, {
    const uint32_t out = ctx.r3.u32, before = ctx.r6.u32, after = ctx.r7.u32;
    const uint32_t curve = Load32(before + 8) == 1 ? Load32(before + 12) : ctx.r8.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 64);
    const double part = CurveValue(ctx, base, curve);
    for (uint32_t i = 0; i < 4; i += 2)
    {
        const int32_t from = Short(before + 4 + i), way = Short(after + 4 + i) - from;
        // + 0.5 before the fraction is cut off: that rounds
        Store16(out + 104 + i, uint32_t(ppc::Fctiwz(Single(Single(double(way)) * part + Real(kHalf))) + from));
    }
    return ctx.r3.u32;
})

// The end of a list of a menu, which can have a source for its entries.
//   In:  r3 the list; r4 bit 0: also free its memory
//   Out: r3 the list
// (name unconfirmed)
H3_REPLACE_INT(8248DD18, list_widget_end, {
    constexpr uint32_t kFunctions = 0x8204E940, kSourceFunctions = 0x8204FD54;
    const uint32_t list = ctx.r3.u32, how = ctx.r4.u32;
    GuestFrame frame(ctx, base, 32);
    Store32(list + 296, kSourceFunctions);
    Store32(list, kFunctions);
    Call(ctx, base, menu_delete_parts, list);
    return FreePart(ctx, base, list, how);
})

// The end of a small thing that belongs to a menu.
//   In:  r3 the thing; r4 bit 0: also free its memory
//   Out: r3 the thing
// (name unconfirmed)
H3_REPLACE_INT(824C0EE0, menu_thing_end, {
    const uint32_t thing = ctx.r3.u32, how = ctx.r4.u32;
    GuestFrame frame(ctx, base, 32);
    Store32(thing, 0x82050428);  // from now on it only has the functions of the general kind
    return FreePart(ctx, base, thing, how);
})

// The end of another small thing that belongs to a menu.
//   In:  r3 the thing; r4 bit 0: also free its memory
//   Out: r3 the thing
// (name unconfirmed)
H3_REPLACE_INT(824C4BB8, menu_thing_end_2, {
    const uint32_t thing = ctx.r3.u32, how = ctx.r4.u32;
    GuestFrame frame(ctx, base, 32);
    Store32(thing, 0x8204E480);  // from now on it only has the functions of the general kind
    return FreePart(ctx, base, thing, how);
})

// Reads what the tags say about a group of a menu: first the tag that this one is based on, if there is one, then its own values.
//   In:  r3 the group {.., +64 its name, .., +204 the name that was read}; r4 its definition {.., +12 the tag that it is based on, +16 its
//        own values}, or 0; r5 1: also make what is in it
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(824E12B8, group_widget_read, {
    const uint32_t group = ctx.r3.u32, definition = ctx.r4.u32, withChildren = ctx.r5.u32;
    GuestFrame frame(ctx, base, 32);
    if (definition != 0)
    {
        const uint32_t basedOn = Load32(definition + 12);
        if (basedOn != kNone)
            Call(ctx, base, group_widget_apply_definition, group, TagData(basedOn), 0u);
        // Its own values come second. What they leave open stays as the other tag says
        Call(ctx, base, group_widget_apply_definition, group, definition + 16, basedOn != kNone ? 1u : 0u);
    }
    if (True(withChildren))
        Call(ctx, base, menu_make_parts, group);
    // The menu finds it by this name
    Store32(group + 64, Load32(group + 204));
    return Call(ctx, base, menu_part_place, group);
})

// Takes over what a tag says about a group of a menu. What the tag leaves open stays as it was.
//   In:  r3 the group; r4 the values {.., +44, +56, +68 and +80 four lists: what is in it}; r5 1: an empty rectangle means that it isn't
//        given
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(824E1340, group_widget_apply_definition, {
    const uint32_t group = ctx.r3.u32, values = ctx.r4.u32, emptyIsNotGiven = ctx.r5.u32;
    GuestFrame frame(ctx, base, 64);
    const uint32_t result = ReadLayout(ctx, base, group, values, frame.Address(0), emptyIsNotGiven);
    for (uint32_t i = 0; i < 48; i += 12)
        CopyFilledList(group + 252 + i, values + 44 + i);
    return result;
})

// Prepares a new list of a menu: nothing is in it yet, and nothing is chosen.
//   In:  r3 the list's memory
//   Out: r3 the list
// (name unconfirmed)
H3_REPLACE_INT(824E1958, list_widget_initialize, {
    ppc::FlushModeOff flushModeOff(ctx);
    constexpr uint32_t kKind = 7, kFunctions = 0x82055FC8;
    const uint32_t list = ctx.r3.u32;
    Store32(ctx.r1.u32 + 20, list);  // the original keeps it there, in the caller's part of the stack
    GuestFrame frame(ctx, base, 32);
    Call(ctx, base, widget_create, list, kKind);
    Store32(list, kFunctions);
    const auto Fill = [&](uint32_t from, uint32_t to, uint32_t value) {
        for (uint32_t i = from; i <= to; i += 4)
            Store32(list + i, value);
    };
    // How it is shown: a rectangle of zeros, and no names
    Fill(200, 228, 0);
    Store32(list + 248, kNone);
    Store32(list + 252, 0);
    // How it is moved through, its lists in the tag, and its pictures for "there is more"
    Store32(list + 256, kNone);
    Fill(260, 272, 0);
    Fill(276, 284, kNone);
    // Where it stands
    Fill(288, 304, 0);
    Store32(list + 308, kNone);
    Store32(list + 312, 0);
    Store8(list + 316, 0);
    Store8(list + 317, 0);
    return list;
})

// Reads what the tags say about a list of a menu, and makes its lines.
//   In:  r3 the list {.., +64 its name, .., +204 the name that was read, .., +256 the look of its lines, +264 what is in it}; r4 its
//        definition {.., +12 the tag that it is based on, +16 its own values}, or 0
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(824E1A58, list_widget_read, {
    const uint32_t list = ctx.r3.u32, definition = ctx.r4.u32;
    GuestFrame frame(ctx, base, 32);
    if (definition != 0)
    {
        const uint32_t basedOn = Load32(definition + 12);
        if (basedOn != kNone)
            Call(ctx, base, list_widget_apply_definition, list, TagData(basedOn), 0u);
        // Its own values come second. What they leave open stays as the other tag says
        Call(ctx, base, list_widget_apply_definition, list, definition + 16, basedOn != kNone ? 1u : 0u);
    }
    Store32(list + 64, Load32(list + 204));
    // Make as many lines as the list shows, and both arrows
    Call(ctx, base, widget_make_parts, list, list + 264, Load32(list + 256));
    Call(ctx, base, list_make_arrows, list);
    return Call(ctx, base, menu_part_place, list);
})

// Takes over what a tag says about a list of a menu. What the tag leaves open stays as it was.
//   In:  r3 the list; r4 the values {.., +44 source of its entries, +60 look of its lines, +64 how many in a row, +68 a list, .., +92 and
//        +108 its pictures for "there is more" before and after}; r5 1: an empty rectangle means that it isn't given
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(824E2588, list_widget_apply_definition, {
    const uint32_t list = ctx.r3.u32, values = ctx.r4.u32, emptyIsNotGiven = ctx.r5.u32;
    GuestFrame frame(ctx, base, 64);
    const uint32_t result = ReadLayout(ctx, base, list, values, frame.Address(0), emptyIsNotGiven);
    // Where the entries come from. It is kept twice, probably to see later whether it was changed
    if (const uint32_t source = Load32(values + 44); IsGiven(source))
    {
        Store32(list + 252, source);
        Store32(list + 284, source);
    }
    if (IsGiven(Load32(values + 60)))
        Store32(list + 256, Load32(values + 60));
    if (Load32(values + 64) != 0)
        Store32(list + 260, Load32(values + 64));
    // Lists and pictures
    CopyFilledList(list + 264, values + 68);
    if (IsGiven(Load32(values + 92)))
        Store32(list + 276, Load32(values + 92));
    if (IsGiven(Load32(values + 108)))
        Store32(list + 280, Load32(values + 108));
    return result;
})

// Chooses an entry of a list in a menu, and moves the list so far that this entry can be seen. It moves by whole pages of its lines.
//   In:  r3 the list {.., +260 how many rows, .., +296 the chosen entry, .., +304 the first one that is shown}; r4 which entry; r5 1:
//        also tell the screen when it has changed
//   Out: r3 = 1 if that entry could be chosen, 0 if it was too far (then the closest one is chosen) or the list is empty
// (name unconfirmed)
H3_REPLACE_INT(824E2AF8, list_widget_choose, {
    const uint32_t list = ctx.r3.u32, tell = ctx.r5.u32;
    const int32_t wanted = int32_t(ctx.r4.u32);
    Store32(ctx.r1.u32 + 28, uint32_t(wanted));  // the original keeps it there, in the caller's part of the stack
    GuestFrame frame(ctx, base, 80);
    if (Call(ctx, base, list_widget_get_data, list) == 0)
        return 0;
    const int32_t last = int32_t(Call(ctx, base, menu_list_get_line, list)) - 1;
    const int32_t chosen = std::min(std::max(wanted, 0), std::max(last, 0));
    const int32_t places = int32_t(Call(ctx, base, menu_list_count, list, 1u));
    const int32_t shown = int32_t(Call(ctx, base, menu_list_count, list, 0u));
    // Dividing by 0 gives 0 on the console
    const auto Divide = [](int32_t value, int32_t by) { return by == 0 || (value == INT32_MIN && by == -1) ? 0 : value / by; };
    const int32_t rows = int32_t(Load32(list + 260)), row = rows > 0 ? Divide(places, rows) : 1;
    const bool hasChanged = chosen != int32_t(Load32(list + 296));
    Store32(list + 296, uint32_t(chosen));
    if (shown == 0)
        Store32(list + 304, 0);
    else
    {
        // `row`: how many entries it moves at once
        const int32_t first = int32_t(Load32(list + 304));
        if (chosen < first)
            Store32(list + 304, uint32_t(Divide(chosen, row) * row));
        else if (chosen >= first + shown)
            Store32(list + 304, uint32_t(Divide(row - shown + chosen, row) * row));
    }
    if (hasChanged && True(tell))
        if (const uint32_t text = Call(ctx, base, widget_find_own_screen, list); text != 0)
            Call(ctx, base, list_go_to_data_line, text, list, Call(ctx, base, menu_list_get_data_line, list), 1u, 1u);
    return chosen == wanted ? 1 : 0;
})

// Prepares a new button or text of a menu.
//   In:  r3 its memory
//   Out: r3 the same
// (name unconfirmed)
H3_REPLACE_INT(824E7798, button_widget_initialize, {
    ppc::FlushModeOff flushModeOff(ctx);
    constexpr uint32_t kKind = 5, kFunctions = 0x820562E0;
    const uint32_t button = ctx.r3.u32;
    GuestFrame frame(ctx, base, 32);
    Call(ctx, base, widget_create, button, kKind);
    Store32(button, kFunctions);
    for (uint32_t i = 200; i <= 228; i += 4)
        Store32(button + i, 0);  // the rectangle where it is
    Store32(button + 248, kNone);
    Store32(button + 252, 0);
    Store32(button + 256, kNone);
    return button;
})

// Reads what the tag says about a small part of a menu.
//   In:  r3 the part {.., +64 its name, .., +204 the name that was read, .., +252 one more value}; r4 the values {.., +44 that value}, or 0
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(824E7828, small_widget_read, {
    const uint32_t part = ctx.r3.u32, values = ctx.r4.u32;
    GuestFrame frame(ctx, base, 48);
    if (values != 0)
    {
        ReadLayout(ctx, base, part, values, frame.Address(0), 0);
        Store32(part + 64, Load32(part + 204));
        Store32(part + 252, Load32(values + 44));
    }
    return Call(ctx, base, menu_part_place, part);
})
