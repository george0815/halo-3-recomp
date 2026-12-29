// Pictures and texts of the display in the helmet, screens of the menus, files of the player, and light and sounds that change with the
// place where the player looks.
//
// They call other functions of the game or change its memory, in the same order as the original.
// H3Native/README.md explains how to read these functions; names are guesses.

#include "objects/call_helpers.h"
#include "replace.h"
#include "cseries/atomics.h"
#include "game/game_state_layout.h"
#include "types/variables_menus.h"
#include "types/variables_network.h"
#include "types/variables_program.h"
#include "types/menu_names.h"

#include <algorithm>
#include <cmath>
#include <cstdint>

namespace menu = h3::native::menu;  // the game's own names of menus, their parts and texts

PPC_EXTERN_FUNC(__imp__RtlLeaveCriticalSection);
H3_GAME_FUNCTION(82080608, system_milliseconds);
H3_GAME_FUNCTION(82080668, game_time_paused);
H3_GAME_FUNCTION(82082308, text_print_256);
H3_GAME_FUNCTION(820846A8, lock_take);
H3_GAME_FUNCTION(8208DBD0, slot_list_find_last);
H3_GAME_FUNCTION(820933D8, wanted_file_set);
H3_GAME_FUNCTION(8209B308, vector3d_normalize);
H3_GAME_FUNCTION(82128328, sound_source_get_loudness);
H3_GAME_FUNCTION(82143A28, game_fmod);  // fmod
H3_GAME_FUNCTION(82186B80, hud_get_color);
H3_GAME_FUNCTION(8219F340, game_options_clear);
H3_GAME_FUNCTION(821CE8D0, map_variant_construct);
H3_GAME_FUNCTION(821FE310, looping_sound_start);
H3_GAME_FUNCTION(8220E6A0, shared_places_add);
H3_GAME_FUNCTION(82228BA0, stored_map_file_make);
H3_GAME_FUNCTION(82228E68, stored_rules_file_make);
H3_GAME_FUNCTION(822859E8, shared_heap_allocate);
H3_GAME_FUNCTION(82285AA0, shared_heap_free);
H3_GAME_FUNCTION(8239DC80, text_request_initialize);
H3_GAME_FUNCTION(8239EBC8, keyboard_task_begin);
H3_GAME_FUNCTION(823C3100, wanted_file_end);
H3_GAME_FUNCTION(82482A48, triple_value_get);
H3_GAME_FUNCTION(82482B68, menu_message_post);
H3_GAME_FUNCTION(82483428, wait_window_request_construct);
H3_GAME_FUNCTION(82484E90, menu_memory_allocate);
H3_GAME_FUNCTION(82485008, menu_screen_new);
H3_GAME_FUNCTION(8248A150, menu_screen_make_text);
H3_GAME_FUNCTION(8248A288, menu_screen_make_picture);
H3_GAME_FUNCTION(8248B420, widget_describe_drawing);
H3_GAME_FUNCTION(8248B648, widget_find_own_screen);
H3_GAME_FUNCTION(8248B738, widget_find_own_list);
H3_GAME_FUNCTION(8248BBC0, widget_add_child);
H3_GAME_FUNCTION(8249C9D8, chud_animation_apply);
H3_GAME_FUNCTION(8249CEC8, visor_part_prepare);
H3_GAME_FUNCTION(8249D718, rectangle_from_center_extents);
H3_GAME_FUNCTION(8249D7A8, screen_make_grid);
H3_GAME_FUNCTION(8249DE08, interface_text_measure);
H3_GAME_FUNCTION(8249E138, chud_text_write);
H3_GAME_FUNCTION(8249ED78, visor_piece_draw);
H3_GAME_FUNCTION(8249F130, pixel32_to_real_rgba_color);
H3_GAME_FUNCTION(8249F1B8, chud_draw_state_initialize);
H3_GAME_FUNCTION(824A0190, shaking_values_choose);
H3_GAME_FUNCTION(824A42B8, offer_page_begin_loading);
H3_GAME_FUNCTION(824E2A98, list_widget_get_data);
H3_GAME_FUNCTION(824E49E0, bounds_clamp_eight);
H3_GAME_FUNCTION(824E62A0, text_part_draw);
H3_GAME_FUNCTION(8258E5C0, memory_fill);  // memset
H3_GAME_FUNCTION(826BE288, XUserReadProfileSettings);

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

    // A piece that belongs to the display, animated with a time
    double FloatModulo(PPCContext& ctx, uint8_t* base, double value, double by)
    {
        ctx.f1.f64 = value;
        ctx.f2.f64 = by;
        Call(ctx, base, game_fmod);
        return Single(ctx.f1.f64);
    }

    // Puts a new part into a menu and tells it what it looks like
    void AddPart(PPCContext& ctx, uint8_t* base, uint32_t screen, uint32_t make, uint32_t description)
    {
        const uint32_t part = CallMethod(ctx, base, screen, make, description);
        if (part == 0)
            return;
        Call(ctx, base, widget_add_child, screen, part);
        CallMethod(ctx, base, part, 128, description);
    }
}

// Works out how far an animation of the display in the helmet is, and what it does to a piece.
//   In:  r3 the piece {+4 what the display shows {+6 (2 bytes) the state, 1 to 6, +8 time since then, +16 and +20 two values}, +16 its
//        description {+32 how many lists, +36 the animations, 20 bytes for each state, +44, +48 the places for values}}, r4 and r5 handed
//        on, r6 where to put values, or 0
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(8249C6E8, chud_piece_animate, {
    ppc::FlushModeOff flushModeOff(ctx);
    constexpr uint32_t kThousand = 0x820336F0, kTwo = 0x820242D8;
    constexpr uint32_t kBackwards = 1, kRepeats = 2, kToAndFro = 4, kFromAnimation = 6, kPlaces = 6;
    const uint32_t piece = ctx.r3.u32, part = ctx.r5.u32, values = ctx.r6.u32;
    GuestFrame frame(ctx, base, 128);
    const uint32_t description = Load32(piece + 16);
    if (Load32(description + 32) == 0 || Load32(description + 36) == 0)
        return ctx.r3.u32;
    const uint32_t shown = Load32(piece + 4), entry = Load32(description + 36) + uint32_t(Short(shown + 6) - 1) * 20;
    // This state has no animation
    if (Load32(entry + 16) == kNone)
        return ctx.r3.u32;

    // The time in the animation: since the state began, or one of the two values
    const uint32_t animation = TagData(Load32(entry + 16)), value = frame.Address(16);  // {value, factor, a color of 4 numbers}
    const double zero = LoadFloat(kZero), one = LoadFloat(kOne), length = Single(double(Load32(animation + 88)));
    StoreFloat(value + 4, one);
    StoreFloat(value, zero);
    double time = zero;
    switch (Load16(entry + 2))
    {
    case 0: time = Single(double(Short(shown + 8))); break;
    case 1: time = Single(LoadFloat(shown + 16) * LoadFloat(kThousand)); break;
    case 2: time = Single(LoadFloat(shown + 20) * LoadFloat(kThousand)); break;
    default: break;
    }
    // Where in the animation is that? It plays once, over and over, or there and back again
    if (length > zero)
    {
        if ((Load16(animation) & kRepeats) == 0)
        {
            if ((Load16(animation) & kToAndFro) != 0)
            {
                const double both = Single(length * LoadFloat(kTwo));
                time = FloatModulo(ctx, base, time, both);
                if (!(time < length))
                    time = Single(both - time);
            }
        }
        else
            time = FloatModulo(ctx, base, time, length);
    }
    else
        time = zero;
    // Some play from the end to the start
    if ((Load16(entry) & kBackwards) != 0)
        time = Single(length - (time > length ? length : time));
    if (time < zero)
        time = zero;
    ctx.f1.f64 = time;
    Call(ctx, base, chud_animation_apply, 0u, animation, 0u, part, value);
    if (values == 0)
        return ctx.r3.u32;

    // The value goes to every place that asks for it
    if (const double result = LoadFloat(value); result != zero)
    {
        if (Load32(description + 44) != 0 && Load32(description + 48) != 0)
        {
            const uint32_t places = Load32(description + 48) + 52;
            for (uint32_t i = 0; i < kPlaces; ++i)
            {
                if (Load16(places + i * 2) == kFromAnimation)
                    StoreFloat(values + 104 + i * 4, result);
            }
        }
    }
    const double factor = LoadFloat(value + 4);
    Copy(values + 136, value + 8, 16);
    if (factor != one)
        StoreFloat(values + 132, LoadFloat(values + 132) * factor);
    return ctx.r3.u32;
})

// Finds a color for a piece of the display in the helmet.
//   In:  r3 which player at this console, r4 (2 bytes) which color: 0 to 3 of the piece itself, 5 to 12 of the player, 14 to 41 from the
//        list; r5 the piece {+4 its kind, +8 its own four colors}, r6 where to put it {red, green, blue, alpha}
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(8249D168, chud_get_color, {
    ppc::FlushModeOff flushModeOff(ctx);
    constexpr uint32_t kDisplaySize = 10368, kFirstOfList = 14, kEndOfList = 42, kWarningColor = 96, kTableSize = 520;
    const uint32_t piece = ctx.r5.u32, to = ctx.r6.u32, tables = Load32(kDisplaySettings);
    const int32_t which = ctx.r4.s16;
    const uint32_t display = TlsSlot(ctx, tls::kChudUserData) + ctx.r3.u32 * kDisplaySize + 3848;
    GuestFrame frame(ctx, base, 48);
    const auto Unpack = [&](uint32_t color) { Call(ctx, base, pixel32_to_real_rgba_color, color, to); };
    const auto Take = [&](uint32_t from) {  // {alpha, red, green, blue}
        const float alpha = LoadFloat(from), blue = LoadFloat(from + 12), green = LoadFloat(from + 8), red = LoadFloat(from + 4);
        StoreFloat(to + 4, green);
        StoreFloat(to + 8, blue);
        StoreFloat(to + 12, alpha);
        StoreFloat(to, red);
    };
    // Where does the color come from?
    if (which >= int32_t(kFirstOfList) && which < int32_t(kEndOfList))
        Unpack(Call(ctx, base, hud_get_color, tables, Load32(kDisplayLook), uint32_t(which) - kFirstOfList));
    else
        switch (which)
        {
        case 0:
        case 1:
        case 2:
        case 3: Unpack(Load32(piece + 8 + uint32_t(which) * 4)); break;
        case 4:
        case 5: Unpack(0); break;  // none
        case 6:
        case 7:
        case 8: Unpack(Load32(display + 1276 + uint32_t(which - 6) * 4)); break;
        case 9:
        case 10:
        case 11:
        case 12: Take(display + 1668 + uint32_t(which - 9) * 16); break;
        default: break;
        }

    // While there is a warning, some kinds of pieces get its color: the more of it, the brighter they were
    const double amount = LoadFloat(display + 1764), zero = LoadFloat(kZero), one = LoadFloat(kOne);
    if (!(amount > zero))
        return ctx.r3.u32;
    const double red = LoadFloat(to), green = LoadFloat(to + 4), blue = LoadFloat(to + 8), larger = green > blue ? green : blue;
    // Black stays black
    if (!((red > larger ? red : larger) > zero))
        return ctx.r3.u32;
    if (const int32_t kind = Short(piece + 4); kind != 4 && kind != 20 && kind != 22 && kind != 24)
        return ctx.r3.u32;
    // The warning's color stands in the table of the look that is used now (the last one if there are fewer)
    const int32_t chosen = int32_t(Load32(kDisplayLook)), count = int32_t(Load32(tables)), wanted = chosen > 0 ? chosen : 0;
    const int32_t index = wanted >= count - 1 ? count - 1 : wanted;
    const uint32_t warning = count > 0 ? Load32(Load32(tables + 4) + uint32_t(index) * kTableSize + kWarningColor) : 0;
    const uint32_t color = frame.Address(0);
    Call(ctx, base, pixel32_to_real_rgba_color, warning, color);
    const double old[] = { red, green, blue };
    for (uint32_t i = 0; i < 3; ++i)
    {
        const double part = LoadFloat(display + 1764);
        StoreFloat(to + i * 4, Single(Single(one - part) * old[i] + Single(part * LoadFloat(color + i * 4))));
    }
    return ctx.r3.u32;
})

// Works out how large a piece with a text is, in the display in the helmet.
//   In:  r3 the piece {+16 its description {+20, +24 where it lies, +62 (2 bytes) the font}}, r4 where to put its rectangle, r5 handed on
//   Out: r3 = 1 if it has a text
// (name unconfirmed)
H3_REPLACE_INT(8249E000, chud_text_get_rectangle, {
    ppc::FlushModeOff flushModeOff(ctx);
    constexpr uint32_t kFonts[] = { 6, 5, 0, 1, 2, 3, 4, 7, 8, 9, 10 };
    const uint32_t piece = ctx.r3.u32, to = ctx.r4.u32, last = ctx.r5.u32, description = Load32(piece + 16);
    GuestFrame frame(ctx, base, 560);
    // Without a place, or without a text, there is nothing to measure
    const uint32_t place = Load32(description + 20) != 0 ? Load32(description + 24) : 0, text = frame.Address(0);
    if (place == 0)
        return 0;
    Store16(text, 0);
    if (!True(Call(ctx, base, chud_text_write, piece, last, text)))
        return 0;
    // How large is the text in its font? Then move that to where the piece lies
    const uint32_t font = kFonts[Short(description + 62)];
    ctx.f1.f64 = LoadFloat(kOne);
    if (!True(Call(ctx, base, interface_text_measure, to, text, font, 0u, 0u, 0u)))
        return 0;
    Call(ctx, base, rectangle_from_center_extents, place, to);
    return 1;
})

// Changes the light on the weapon in the hands with the place in the picture and how far away it is, and the sounds that belong to
// it: between two entries of a list, and between looking at it and away from it.
//   In:  r3 {+88 the place, +144 how loud, +160 to +172 four sounds, +176 and +180 which entries they belong to (one bit), +184 the 24
//        numbers of the light}, r4 which player at this console
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(8249F2B0, chud_place_update_light_and_sounds, {
    ppc::FlushModeOff flushModeOff(ctx);
    constexpr uint32_t kCameraSize = 968, kSoundSize = 28, kEntrySize = 228, kStops = 2, kNumbers = 24;
    constexpr uint32_t kNear = 160, kFar = 168, kNearEntry = 176, kFarEntry = 180, kLoudness = 144;
    const uint32_t thing = ctx.r3.u32, camera = TlsSlot(ctx, tls::kObservers) + ctx.r4.u32 * kCameraSize + 272;
    GuestFrame frame(ctx, base, 144);
    const uint32_t direction = frame.Address(0), copy = frame.Address(16);
    const double x = LoadFloat(camera), y = LoadFloat(camera + 4), z = LoadFloat(camera + 8);
    StoreFloat(direction, Single(LoadFloat(thing + 88) - x));
    StoreFloat(direction + 4, Single(LoadFloat(thing + 92) - y));
    StoreFloat(direction + 8, Single(LoadFloat(thing + 96) - z));
    Copy(copy, camera + 40, 12);  // where the player looks to
    // Give the direction a length of 1
    Call(ctx, base, vector3d_normalize, direction);
    const double zero = LoadFloat(kZero), one = LoadFloat(kOne);
    // How much does the player look at it? 1 is exactly at it, 0 is to the side or away from it
    const double away = Single(LoadFloat(copy + 8) * LoadFloat(direction + 8));
    // Each product keeps all its digits until the sum: that's how the console adds a product
    double looks = Single(double(LoadFloat(copy)) * LoadFloat(direction) + away);
    looks = Single(double(LoadFloat(copy + 4)) * LoadFloat(direction + 4) + looks);
    if (looks < zero)
        looks = zero;
    const double dz = Single(LoadFloat(thing + 96) - z), dy = Single(LoadFloat(thing + 92) - y), dx = Single(LoadFloat(thing + 88) - x);
    const double distance = Single(std::sqrt(Single(dy * dy + Single(dx * dx + Single(dz * dz)))));

    // The entries of the list before and after this distance
    const uint32_t list = Load32(Load32(kDisplaySettings) + 40);  // {+4 how many, +8 the entries {+0 distance, +4 and +116 28 numbers each}}
    const int32_t last = int32_t(Load32(list + 4)) - 1;
    int32_t index = 0;
    while (index < last && !(LoadFloat(Load32(list + 8) + uint32_t(index) * kEntrySize) < distance))
        ++index;
    const int32_t other = index - 1 < 0 ? 0 : index - 1;
    const uint32_t entry = Load32(list + 8) + uint32_t(index) * kEntrySize, before = Load32(list + 8) + uint32_t(other) * kEntrySize;
    // How far between the two entries: 0 at the one, 1 at the one before
    double between = LoadFloat(kHalf);
    if (index != 0)
    {
        const double at = LoadFloat(entry);
        between = Single(Single(distance - at) / Single(LoadFloat(before) - at));
        if (between > zero)
        {
            if (!(between < one))
                between = one;
        }
        else
            between = zero;
    }
    // Mix the numbers of the light: first by how much the player looks at it, then by the distance
    for (uint32_t i = 0; i < kNumbers * 4; i += 4)
    {
        const double off = LoadFloat(entry + 116 + i), offBefore = LoadFloat(before + 116 + i);
        const double here = Single(Single(LoadFloat(entry + 4 + i) - off) * looks + off);
        const double there = Single(Single(LoadFloat(before + 4 + i) - offBefore) * looks + offBefore);
        StoreFloat(thing + 184 + i, Single(Single(there - here) * between + here));
    }

    // Sounds of entries that are no longer the two stop. Two sounds each: when the player looks at it and when not
    const uint32_t entryBit = ShiftBit(uint32_t(index)), beforeBit = ShiftBit(uint32_t(other));
    const auto Sound = [&](uint32_t handle) { return TlsElement(ctx, tls::kLoopingSounds, handle, kSoundSize); };
    const auto Stop = [&](uint32_t at) {
        if (const uint32_t handle = Load32(thing + at); handle != kNone)
            Store16(Sound(handle) + 4, Load16(Sound(handle) + 4) | kStops);
    };
    const auto StopAll = [&] {
        Stop(kFar);
        Stop(kFar + 4);
        Stop(kNear);
        Stop(kNear + 4);
        Store32(thing + kFarEntry, 0);
        Store32(thing + kNearEntry, 0);
    };
    if (const int32_t near = int32_t(Load32(thing + kNearEntry)); near != 0 && near < int32_t(entryBit))
    {
        if (uint32_t(near) == beforeBit)
        {
            Stop(kFar);
            Stop(kFar + 4);
            Store32(thing + kFarEntry, beforeBit);
            Store32(thing + kFar, Load32(thing + kNear));
            Store32(thing + kFar + 4, Load32(thing + kNear + 4));
            Store32(thing + kNearEntry, 0);
        }
        else
            StopAll();
    }
    else if (const int32_t far = int32_t(Load32(thing + kFarEntry)); far != 0 && far > int32_t(beforeBit))
    {
        if (uint32_t(far) == entryBit)
        {
            Stop(kNear);
            Stop(kNear + 4);
            Store32(thing + kNearEntry, entryBit);
            Store32(thing + kFarEntry, 0);
            Store32(thing + kNear, Load32(thing + kFar));
            Store32(thing + kNear + 4, Load32(thing + kFar + 4));
        }
        else
            StopAll();
    }

    // New sounds for new entries
    const auto Start = [&](uint32_t from, uint32_t at, uint32_t entryAt, uint32_t bit) {
        if (Load32(thing + entryAt) != 0)
            return;
        for (uint32_t i = 0; i < 2; ++i)
        {
            ctx.f1.f64 = one;
            Store32(thing + at + i * 4, Call(ctx, base, looping_sound_start, Load32(from + 112 + i * 112), kNone));
        }
        Store32(thing + entryAt, bit);
    };
    Start(entry, kNear, kNearEntry, entryBit);
    Start(before, kFar, kFarEntry, beforeBit);

    // How loud each one is
    const double rest = Single(one - between), offRest = Single(one - looks);
    const double volumes[] = { Single(rest * looks), Single(offRest * rest), Single(between * looks), Single(offRest * between) };
    for (uint32_t i = 0; i < 4; ++i)
    {
        if (const uint32_t handle = Load32(thing + kNear + i * 4); handle != kNone)
            StoreFloat(Sound(handle) + 8, volumes[i]);
    }
    StoreFloat(thing + kLoudness, zero);
    for (uint32_t i = 0; i < 4; ++i)
    {
        if (const uint32_t handle = Load32(thing + kNear + i * 4); handle != kNone)
        {
            Call(ctx, base, sound_source_get_loudness, handle);
            StoreFloat(thing + kLoudness, Single(ctx.f1.f64 * volumes[i] + LoadFloat(thing + kLoudness)));
        }
    }
    return ctx.r3.u32;
})

// Moves two shaking values on: each goes from one random place to the next.
//   In:  r3 {+16 and +32 the last and the next place of the first, +48 and +64 of the second, +80 and +84 how far each is, +184 and +188,
//        +208 and +212 how fast at least and at most}, f1 how strong (0 to 1)
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(8249FBE0, shaking_values_update, {
    ppc::FlushModeOff flushModeOff(ctx);
    const uint32_t values = ctx.r3.u32;
    const double strength = ctx.f1.f64;
    GuestFrame frame(ctx, base, 48);
    if (!True(Call(ctx, base, game_time_paused)))
    {
        // The speed is meant for one second, so a tick only gets its part of it
        const double rate = Single(double(Short(TlsSlot(ctx, kGameTime) + 4)));
        const auto Speed = [&](uint32_t at) {
            const double least = LoadFloat(values + at);
            return Single(Single(LoadFloat(values + at + 4) - least) * strength + least);
        };
        const double first = Speed(184), second = Speed(208);
        StoreFloat(values + 80, Single(Single(first / rate) + LoadFloat(values + 80)));
        StoreFloat(values + 84, Single(Single(second / rate) + LoadFloat(values + 84)));
    }
    // Arrived: the next place becomes the last one, and there is a new next one
    for (uint32_t i = 0; i < 2; ++i)
    {
        const uint32_t at = values + 80 + i * 4, next = values + 32 + i * 32;
        if (!(LoadFloat(at) > LoadFloat(kOne)))
            continue;
        Copy(next - 16, next, 16);
        Call(ctx, base, shaking_values_choose, next);
        StoreFloat(at, FloatModulo(ctx, base, LoadFloat(at), 1.0));
    }
    return ctx.r3.u32;
})

// Draws a flat piece of the display somewhere in the world.
//   In:  r3 its size and picture, r4 the place, r7 handed on, r8 a function that prepares the drawing, r9 for whom
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(8249FD48, chud_piece_draw_in_world, {
    ppc::FlushModeOff flushModeOff(ctx);
    constexpr uint32_t kDirections = 0x8203AACC, kFirst = 0x82022518, kSecond = 0x82022514, kThird = 0x820265BC, kKind = 3;  // .3, .6, .9
    const uint32_t picture = ctx.r3.u32, place = ctx.r4.u32, last = ctx.r7.u32, prepare = ctx.r8.u32, user = ctx.r9.u32;
    GuestFrame frame(ctx, base, 6528);
    const uint32_t matrix = frame.Address(0), state = frame.Address(64), corners = frame.Address(224);
    const float zero = LoadFloat(kZero), one = LoadFloat(kOne);
    // Not turned, only moved: {size, three directions, place}
    Copy(matrix + 40, place, 12);
    Store32(corners + 44, kNone);
    StoreFloat(matrix, one);
    Copy(matrix + 4, kDirections, 36);
    Call(ctx, base, chud_draw_state_initialize, state, user);
    StoreFloat(state + 12, LoadFloat(kFirst));
    StoreFloat(state + 16, LoadFloat(kSecond));
    StoreFloat(state + 8, zero);
    StoreFloat(state + 20, LoadFloat(kThird));
    // One flat piece of the picture's size
    ctx.f1.f64 = one;
    ctx.f2.f64 = one;
    Call(ctx, base, screen_make_grid, picture, picture, last, corners, 0u, 0u, 0u);
    for (uint32_t i = 0; i < 44; i += 4)
        StoreFloat(corners + i, i == 12 || i == 16 ? one : zero);
    Store32(corners + 44, kNone);
    Store32(corners + 48, kKind);
    // Prepare the drawing, let the caller's function add its part, and draw
    if (!True(Call(ctx, base, visor_part_prepare, state, 0u)))
        return ctx.r3.u32;
    CallIndirect(ctx, base, prepare, ctx.r3.u32);
    return Call(ctx, base, visor_piece_draw, corners, matrix, 0u, 0u);
})

// Goes to the next step of buying something for a player: asks the web for it, and waits for the answer.
//   In:  r3 {+0 for whom, +8 the step now, +4148 it is running, +4156 the thing to buy, +4164 the open window}, r4 the player at this
//        console, r6 the wanted step, 0 to 5
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(824A3FC0, marketplace_go_to_step, {
    constexpr uint32_t kWindowName = 0x000100B3;
    constexpr uint32_t kBuy = 0x827C33DC, kIdSize = 392;
    constexpr uint32_t kBegin = 0x82045478, kComplete = 0x820454C0;  // the two web addresses
    const uint32_t shop = ctx.r3.u32, user = ctx.r4.u32, step = ctx.r6.u32, index = uint32_t(int32_t(user - kConsoleUsers) / int32_t(kUserSize));
    GuestFrame frame(ctx, base, 592);
    uint32_t went = 0;

    // Asks the web. The address has the number of the player and that of the thing
    const auto Ask = [&](uint32_t address, uint32_t form) {
        const int32_t controller = Short(user + 2);
        Store8(address, 0);
        Store32(address + 256, 0);
        Store32(address + 260, 0);
        Store32(address + 264, 600);
        Store32(address + 268, 0);
        const uint64_t id = controller >= 0 && controller < 4 ? Load64(kOwnUserAccounts + uint32_t(controller) * kIdSize) : 0;
        Call(ctx, base, text_print_256, address, form, Whole{ id }, Load32(shop + 4156));
        Store32(address + 260, 0);
        Store32(address + 256, 2);
        Store32(address + 268, 1);
        Call(ctx, base, wanted_file_end, kOfferRequest);
        Call(ctx, base, wanted_file_set, kOfferRequest, address);
        went = 1;
    };
    // Do what the wanted step needs
    switch (step)
    {
    case 0:
        // Close the window
        went = 1;
        if (Load32(shop + 4164) != kNone)
        {
            if (const uint32_t window = Call(ctx, base, slot_list_find_last, kMenus, 4u, kWindowName); window != 0)
                CallMethod(ctx, base, window, 192, 0u, 1u);
            Store32(shop + 4164, kNone);
        }
        break;
    case 1:
        // See what the player has already
        Store8(shop + 4152, 0);
        Store32(shop + 4148, 1);
        Store32(kContentRequest + 12, kNone);
        Store32(kContentRequest + 276, 0);
        Store32(kContentRequest + 8, index);
        went = Call(ctx, base, shared_places_add, kContentRequest);
        break;
    case 2:
        Ask(frame.Address(0), kBegin);
        // Take memory for it; without memory it is left out
        if (const uint32_t memory = Call(ctx, base, menu_memory_allocate, 72u); memory != 0)
            if (const uint32_t window = Call(ctx, base, wait_window_request_construct, memory, Load32(shop), 4u,
                menu::kBnetProUpdatingSubscriptionTitle, menu::kBnetProUpdatingSubscriptionMessage); window != 0)
            {
                Call(ctx, base, menu_message_post, window);
                Store32(shop + 4164, Call(ctx, base, system_milliseconds));
            }
        break;
    case 3:
        Store32(kBuy + 8, index);
        Store64(kBuy + 12, Load64(shop + 4156));
        went = Call(ctx, base, shared_places_add, kBuy);
        break;
    case 4: Ask(frame.Address(272), kComplete); break;
    case 5: went = Call(ctx, base, offer_page_begin_loading, shop); break;
    default: break;
    }
    // If that didn't work, everything begins again at step 0
    Store32(shop + 8, True(went) ? step : 0);
    return ctx.r3.u32;
})

// Begins to read the files with a player's settings.
//   In:  r3 which player at this console, 0 to 3; r4 flags {bit 8: it is being read, bit 10: no memory for it}
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(824A5158, player_profile_begin_reading, {
    constexpr uint32_t kReaderSize = 360, kSettings = 0x82024684, kHowMany = 14;
    constexpr uint32_t kNeedsMemory = 122, kReading = 1 << 8, kNoMemory = 1 << 10, kLock = 24;
    const uint32_t user = ctx.r3.u32, flags = ctx.r4.u32, reader = kProfileReads + user * kReaderSize;  // {the memory, the work}
    GuestFrame frame(ctx, base, 64);
    if (user > 3 || Load32(reader) != 0)
        return ctx.r3.u32;
    // First only how much memory it needs
    const uint32_t sizeAt = frame.Address(0);
    Store32(sizeAt, 0);
    if (Call(ctx, base, XUserReadProfileSettings, 0u, user, kHowMany, kSettings, sizeAt, 0u, 0u) != kNeedsMemory)
        return ctx.r3.u32;
    const uint32_t size = Load32(sizeAt);
    if (size == 0)
        return ctx.r3.u32;
    // From here on, no other thread may change it
    Call(ctx, base, lock_take, kLock);
    Store32(flags, Load32(flags) | kReading);
    const uint32_t memory = Call(ctx, base, shared_heap_allocate, size);
    Store32(reader, memory);
    if (memory == 0)
        Store32(flags, (Load32(flags) & ~kReading) | kNoMemory);
    else
    {
        Call(ctx, base, memory_fill, memory, 0u, size);
        const uint32_t work = reader + 4;
        Store32(Load32(work) + 8, 0);
        Store32(Load32(work) + 12, user);
        Store32(Load32(work) + 16, Load32(reader));
        Store32(Load32(work) + 20, size);
        if (!True(Call(ctx, base, shared_places_add, Load32(work))))
        {
            Call(ctx, base, shared_heap_free, Load32(reader));
            Store32(reader, 0);
            Store32(flags, Load32(flags) & ~kReading);
        }
    }
    // Give the lock back
    cseries::atomics::Add(base, kTasksLockDepth, -1);
    return Call(ctx, base, __imp__RtlLeaveCriticalSection, kTasksLock);
})

// Makes the screen that shows the things in a map while it is edited, with nothing chosen.
//   In:  r3 screen: its memory
//        r4: the tag that describes it
//   Out: r3 = screen
// (name unconfirmed)
H3_REPLACE_INT(824AB780, map_editor_screen_new, {
    ppc::FlushModeOff flushModeOff(ctx);
    constexpr uint32_t kFunctions = 0x82050F70, kSourceFile = 0x82050F18, kName = 0x00010047;
    const uint32_t screen = ctx.r3.u32;
    GuestFrame frame(ctx, base, 32);
    Call(ctx, base, menu_screen_new, screen, ctx.r4.u32);
    // Nothing is chosen, and nothing is held
    const float zero = LoadFloat(kZero);
    StoreFloat(screen + 6908, zero);
    Store32(screen, kFunctions);
    StoreFloat(screen + 6912, zero);
    Store32(screen + 6916, kNone);
    Store32(screen + 6920, 0);
    Store32(screen + 6924, kNone);
    Store32(screen + 6928, 0);
    Call(ctx, base, stored_map_file_make, screen + 6936);
    // Room for a name that the player types in, and for the map itself
    Store32(screen + 0xFD08, kNone);
    Store32(screen + 0xFD0C, Call(ctx, base, keyboard_task_begin, kSourceFile, 52u, kNone, 0u, 0u, 0u, 256u));
    Call(ctx, base, memory_fill, screen + 0xFD10, 0u, 512u);
    Call(ctx, base, map_variant_construct, screen + 0xFF18);
    // No thing is held, moved or shown yet
    for (uint32_t at : { 0x1E0B8, 0x1E0BC, 0x1E0C0, 0x1E0CC })
        Store32(screen + at, kNone);
    for (uint32_t at : { 0x1E0C4, 0x1E0C8, 0x1E0D0 })
        Store32(screen + at, 0);
    Store32(screen + 6916, kName);
    return screen;
})

// Makes the screen before a match where a map or a kind of game is chosen, with nothing chosen.
//   In:  r3 its memory, r4 the tag that describes it
//   Out: r3 = as it came
// (name unconfirmed)
H3_REPLACE_INT(824C7778, selection_screen_new, {
    constexpr uint32_t kFunctions = 0x82054368, kSourceFile = 0x820542F0;
    const uint32_t screen = ctx.r3.u32;
    GuestFrame frame(ctx, base, 32);
    Call(ctx, base, menu_screen_new, screen, ctx.r4.u32);
    Store32(screen, kFunctions);
    for (uint32_t at : { 6792, 6796, 6804, 6808, 6812, 6816, 6820, 6836, 6840 })
        Store32(screen + at, kNone);
    for (uint32_t at : { 6800, 6824, 6828, 6832, 6844, 6848 })
        Store32(screen + at, 0);
    // Begin with everything 0
    Call(ctx, base, memory_fill, screen + 6860, 0u, 272u);
    // Room for a name that the player types in
    Store32(screen + 7132, Call(ctx, base, keyboard_task_begin, kSourceFile, 60u, kNone, 0u, 0u, 0u, 256u));
    Call(ctx, base, memory_fill, screen + 7136, 0u, 512u);
    Store8(screen + 7648, 0);
    Store8(screen + 7649, 0);
    Store32(screen + 7652, kNone);
    Store8(screen + 7656, 0);
    return screen;
})

// Makes the screen with the rules of a game, with nothing chosen.
//   In:  r3 its memory, r4 the tag that describes it
//   Out: r3 = as it came
// (name unconfirmed)
H3_REPLACE_INT(824D3878, game_options_screen_new, {
    constexpr uint32_t kFunctions = 0x82054DB8, kRulesSize = 608;
    const uint32_t screen = ctx.r3.u32;
    GuestFrame frame(ctx, base, 32);
    const auto Clear = [&](uint32_t at, uint32_t size) { Call(ctx, base, memory_fill, screen + at, 0u, size); };
    Call(ctx, base, menu_screen_new, screen, ctx.r4.u32);
    Store32(screen, kFunctions);
    // Two sets of rules: {which kind, the rules}. The original clears each one two times
    for (uint32_t at : { 6792, 7404 })
    {
        Store32(screen + at, 0);
        Clear(at + 4, kRulesSize);
        Clear(at + 4, kRulesSize);
    }
    // No file is chosen, and no work is going on
    Store32(screen + 8016, kNone);
    Clear(8020, 192);
    Store32(screen + 8212, 0);
    Store32(screen + 8216, kNone);
    Store32(screen + 8220, 0);
    Store32(screen + 8224, kNone);
    Store32(screen + 8228, 0);
    // Room for a file with rules, for the names that the player types in, and for the message about them
    Call(ctx, base, stored_rules_file_make, screen + 8232);
    Store32(screen + 9188, kNone);
    Store32(screen + 9192, 0);
    Clear(9196, 512);
    Call(ctx, base, text_request_initialize, screen + 9708);
    Clear(11824, 256);
    Clear(12080, 256);
    Call(ctx, base, game_options_clear, screen + 12336);
    for (uint32_t at : { 0x11548, 0x1154C, 0x11550, 0x11554, 0x11560 })
        Store32(screen + at, kNone);
    for (uint32_t at : { 0x11558, 0x1155C, 0x11564 })
        Store32(screen + at, 0);
    return screen;
})

// Makes the parts of a menu from its tag: groups, texts, pictures and lists.
//   In:  r3 the menu {+252, +256 groups, 128 bytes each, +264, +268 texts, 76 bytes, +276, +280 pictures, 108 bytes, +288, +292 lists, 72
//        bytes}
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(824E1460, menu_make_parts, {
    constexpr uint32_t kUsesOwn = 2, kNotMade = 8, kMakeGroup = 80, kMakeList = 88;
    const uint32_t menu = ctx.r3.u32;
    GuestFrame frame(ctx, base, 64);
    const auto ForEach = [&](uint32_t list, uint32_t size, const auto& make) {
        for (int32_t i = 0; i < int32_t(Load32(menu + list)); ++i)
            make(Load32(menu + list + 4) + uint32_t(i) * size);
    };
    ForEach(252, 128, [&](uint32_t description) {
        // "Not made" may be written here, or in the template that it uses
        const uint32_t flags = Load32(description + 16), tag = Load32(description + 12);
        bool isLeftOut = (flags & kNotMade) != 0;
        if ((flags & kUsesOwn) == 0 && tag != kNone)
            isLeftOut |= (Load32(TagData(tag)) & kNotMade) != 0;
        if (!isLeftOut)
            AddPart(ctx, base, menu, kMakeGroup, description);
    });
    // Then the texts, the pictures and the lists
    ForEach(264, 76, [&](uint32_t description) { Call(ctx, base, menu_screen_make_text, menu, description); });
    ForEach(276, 108, [&](uint32_t description) { Call(ctx, base, menu_screen_make_picture, menu, description); });
    ForEach(288, 72, [&](uint32_t description) { AddPart(ctx, base, menu, kMakeList, description); });
    return ctx.r3.u32;
})

// Finds the smallest rectangle around all texts in the lists of a menu.
//   In:  r3 the menu
//        r4 how: handed on
//        r5 area: where to put it: {top, left, bottom, right}, 2 bytes each
//        r6 allKnown: where to put 1 if each text could be measured, or 0 (1 byte)
//   Out: r3 = a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(824E3350, menu_get_text_rectangle, {
    constexpr uint32_t kText = 0, kList = 5, kFirstPart = 28, kNextPart = 40;
    const uint32_t menu = ctx.r3.u32, how = ctx.r4.u32, area = ctx.r5.u32, allKnown = ctx.r6.u32;
    GuestFrame frame(ctx, base, 64);
    const uint32_t part = frame.Address(0);
    // Begin with a rectangle that is inside out, so that the first text sets all four sides
    Store16(area + 2, 0x7FFF);
    Store16(area, 0x7FFF);
    Store16(area + 6, 0x8000);
    Store16(area + 4, 0x8000);
    Store8(allKnown, 1);
    const auto Least = [&](uint32_t at) { Store16(area + at, uint32_t(std::min(Short(area + at), Short(part + at)))); };
    const auto Most = [&](uint32_t at) { Store16(area + at, uint32_t(std::max(Short(area + at), Short(part + at)))); };
    for (uint32_t list = Call(ctx, base, triple_value_get, menu + kFirstPart); list != 0; list = Call(ctx, base, triple_value_get,
        list + kNextPart))
    {
        // Only lists, and in them only texts
        if (Load32(list + 8) != kList)
            continue;
        for (uint32_t text = Call(ctx, base, triple_value_get, list + kFirstPart); text != 0;
             text = Call(ctx, base, triple_value_get, text + kNextPart))
        {
            if (Load32(text + 8) != kText)
                continue;
            // Only measure the text, and make the rectangle larger where it goes beyond it
            if (True(Call(ctx, base, text_part_draw, text, how, part)))
            {
                Least(2);
                Most(6);
                Least(0);
                Most(4);
            }
            else
                Store8(allKnown, 0);
        }
    }
    return ctx.r3.u32;
})

// Describes how a text of a menu is drawn: what it says, its color, its font and where.
//   In:  r3 text: {.., +176 its shadow, +184 its place, .., +200 or +264 its string, .., +212 flags, .., +268, +272 the font}
//        r4 to: where to put it
//        r5 area: the rectangle of the screen
//   Out: r3 = a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(824E6988, text_widget_describe_drawing, {
    ppc::FlushModeOff flushModeOff(ctx);
    constexpr uint32_t kFull = 0x82000A2C, kFonts = 12;  // 255
    constexpr uint32_t kIsFixed = 1 << 4, kFromPlayer = 1 << 5, kFixedOut = 4, kFromPlayerOut = 8, kKnownOut = 16;
    const uint32_t text = ctx.r3.u32, to = ctx.r4.u32, area = ctx.r5.u32;
    GuestFrame frame(ctx, base, 144);
    Call(ctx, base, widget_describe_drawing, text, to, area);
    const auto SetFlag = [&](uint32_t flag, bool is) { Store32(to + 4, is ? Load32(to + 4) | flag : Load32(to + 4) & ~flag); };
    const uint32_t flags = Load32(text + 212);
    const bool isFixed = (flags & kIsFixed) != 0, fromPlayer = (flags & kFromPlayer) != 0;
    SetFlag(kFixedOut, isFixed);
    SetFlag(kFromPlayerOut, fromPlayer);
    Store32(to + 44, Load32(text + 200) != kNone ? Load32(text + 200) : Load32(text + 264));

    if (!isFixed && fromPlayer)
    {
        // The name of a player: from the menu, from the chosen entry of a list, or of the one who uses the menu
        const uint32_t name = to + 48, menu = Call(ctx, base, widget_find_own_screen, text), values = frame.Address(48);
        bool isKnown = True(CallMethod(ctx, base, menu, 196, text, name));
        if (!isKnown)
            if (const uint32_t place = CallMethod(ctx, base, text, 20); place != kNone)
                if (const uint32_t screen = Call(ctx, base, widget_find_own_list, text); screen != 0)
                    if (const uint32_t list = Call(ctx, base, list_widget_get_data, screen); list != 0)
                        if (True(CallMethod(ctx, base, list, 64, place, values)))
                        {
                            Store64(name, Load64(values + 6));
                            isKnown = true;
                        }
        if (const int32_t controller = int32_t(Load32(to + 40)); !isKnown && controller >= 0 && controller < 4)
        {
            Copy(name, kConsoleUsers + uint32_t(controller) * kUserSize + 224, 8);
            isKnown = true;
        }
        SetFlag(kKnownOut, isKnown);
    }
    else if (!isFixed)
    {
        Store16(to + 48, Load16(text + 184));
        Store16(to + 50, Load16(text + 186));
    }

    // Alpha, red, green, blue: 8 bits each
    const uint32_t color = CallMethod(ctx, base, text, 52, frame.Address(32));
    const double full = LoadFloat(kFull);
    const auto Byte = [&](uint32_t i) { return ToWhole(Single(LoadFloat(color + i * 4) * full)); };
    Store32(to + 56, (((Byte(0) << 8 | Byte(1)) << 8) | Byte(2)) << 8 | Byte(3));
    Store32(to + 60, Load32(text + 176));
    Store32(to + 64, Load32(text + 180));
    const int32_t font = int32_t(Load32(text + 272));
    Store32(to + 68, uint32_t(std::clamp(font, 0, int32_t(kFonts))));
    Store32(to + 72, Load32(text + 268));
    // It may not go beyond the edge of the screen
    if ((Load32(to + 4) & kFixedOut) != 0)
    {
        const uint32_t bounds = frame.Address(32);  // {left, right, top, bottom}
        StoreFloat(bounds, double(Short(area + 2)));
        StoreFloat(bounds + 4, double(Short(area + 6)));
        StoreFloat(bounds + 8, double(Short(area)));
        StoreFloat(bounds + 12, double(Short(area + 4)));
        Call(ctx, base, bounds_clamp_eight, to + 8, bounds);
    }
    return ctx.r3.u32;
})
