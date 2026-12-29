// Parts of the menus: how they move, how large a text is, texts and pictures in a screen, messages for the player, and a list of maps from the
// network. And a color from a color wheel.
//
// They call other functions of the game or change its memory, in the same order as the original.
// H3Native/README.md explains how to read these functions; names are guesses.

#include "objects/call_helpers.h"
#include "replace.h"
#include "types/variables_drawing.h"
#include "types/variables_levels.h"
#include "types/variables_menus.h"
#include "types/variables_network.h"

#include <cstdint>

H3_GAME_FUNCTION(82082070, csstrncpy);
H3_GAME_FUNCTION(82082308, text_print_256);
H3_GAME_FUNCTION(820895B0, user_interface_globals_get);
H3_GAME_FUNCTION(8208B288, menu_page_find_for_controller);
H3_GAME_FUNCTION(8208B370, controller_get_output_user);
H3_GAME_FUNCTION(82095EA0, player_message_matches);
H3_GAME_FUNCTION(820EDED8, game_floor);  // floor
H3_GAME_FUNCTION(82189420, text_writer_create);
H3_GAME_FUNCTION(82189688, font_get);
H3_GAME_FUNCTION(821898A0, scissor_set_rectangle);
H3_GAME_FUNCTION(82189960, font_lock_holder_create);
H3_GAME_FUNCTION(82189A10, text_draw);
H3_GAME_FUNCTION(8218A350, text_get_size);
H3_GAME_FUNCTION(8218EA38, font_lock_release);
H3_GAME_FUNCTION(8218EBA8, menu_hides_display);
H3_GAME_FUNCTION(821AAF98, string_length_256);
H3_GAME_FUNCTION(821AB440, utf8_string_to_wide);
H3_GAME_FUNCTION(821E7238, level_table_find);
H3_GAME_FUNCTION(8246F3A8, user_get_screen_parts);
H3_GAME_FUNCTION(82482A48, triple_value_get);
H3_GAME_FUNCTION(82482B68, menu_message_post);
H3_GAME_FUNCTION(82483240, screen_request_construct);
H3_GAME_FUNCTION(82484E90, menu_memory_allocate);
H3_GAME_FUNCTION(82485008, menu_screen_new);
H3_GAME_FUNCTION(82488C80, screen_update_safe_scale);
H3_GAME_FUNCTION(8248B390, widget_get_animation);
H3_GAME_FUNCTION(8248B648, widget_find_own_screen);
H3_GAME_FUNCTION(8248B808, menu_part_get_color);
H3_GAME_FUNCTION(8248BBC0, widget_add_child);
H3_GAME_FUNCTION(8248C2C8, widget_animation_evaluate);
H3_GAME_FUNCTION(8248C890, widget_get_event_handler);
H3_GAME_FUNCTION(8248D538, long_text_set);
H3_GAME_FUNCTION(8248D7B8, widget_set_text_256);
H3_GAME_FUNCTION(82494598, player_message_fill);
H3_GAME_FUNCTION(824E5DB8, text_widget_read_layout);
H3_GAME_FUNCTION(824E6D20, text_look_apply_skin);
H3_GAME_FUNCTION(8258E090, memory_copy);  // memcpy

namespace
{
    using namespace h3::native;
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
    constexpr uint32_t kEmpty = 0x82000A74;                                   // a text without letters
    constexpr uint32_t kPairOf1 = 0x000100BB, kPairOf2 = 0x000100BC;          // names of a dark layer over a menu, and of the usual one
    constexpr uint32_t kSessionState = 0x679F8;
    constexpr uint32_t kSharedLists = 20232;                                  // where a session has what all its consoles share

    // The session that this console is a member of, or 0
    uint32_t MemberSession()
    {
        const uint32_t session = Load8(kLifeCycle) != 0 ? Load32(kLifeCycle + 88) : 0;
        if (Load8(kLifeCycle) == 0)
            return 0;
        const uint32_t state = Load32(session + kSessionState);
        return state >= 4 && state < 10 ? session : 0;
    }

    // Half a second in game steps, rounded
    uint8_t HalfSecond(PPCContext& ctx)
    {
        const double rate = Single(double(Short(TlsSlot(ctx, kGameTime) + 4))), half = LoadFloat(kHalf);
        return uint8_t(uint32_t(ppc::Fctiwz(Single(rate * half + half))));
    }

    // Makes a new part of a screen from its description: reads what its template says first, and then its own settings over it
    uint32_t MakePart(PPCContext& ctx, uint8_t* base, PPCFunc* read, uint32_t layout, uint32_t scales, uint32_t make, uint32_t apply)
    {
        const uint32_t screen = ctx.r3.u32, description = ctx.r4.u32;
        Call(ctx, base, menu_part_get_color, Call(ctx, base, triple_value_get, screen + 16), scales);
        uint32_t hasTemplate = 0;
        if (const uint32_t tag = Load32(description + 12); tag != kNone)
        {
            Call(ctx, base, *read, TagData(tag), layout, scales, 0u);
            hasTemplate = 1;
        }
        Call(ctx, base, *read, description + 16, layout, scales, hasTemplate);
        const uint32_t part = CallMethod(ctx, base, screen, make, layout);
        if (part == 0)
            return 0;
        Call(ctx, base, widget_add_child, screen, part);
        CallMethod(ctx, base, part, apply, description);
        return part;
    }

    // A text in a menu before it has letters or a place
    void MakeText(uint32_t text, uint32_t functions, uint32_t lengthAt)
    {
        const float zero = LoadFloat(kZero);
        Store32(text + 4, 4);
        Store32(text + 8, kNone);
        Store32(text + 12, 0);
        Store32(text + 16, kNone);
        Store32(text + 20, 2);
        Store32(text + 24, kNone);
        for (uint32_t i = 28; i < 76; i += 4)
            Store32(text + i, 0);
        StoreFloat(text + 76, zero);
        Store32(text + 80, 0);
        Store32(text + 84, 0);
        StoreFloat(text + 88, LoadFloat(kOne));
        Store32(text, functions);
        Store16(text + 92, 0);
        Store16(text + lengthAt, 0);
    }
}

// Makes a color from its place on a color wheel.
//   In:  f1 the angle (0 to 360), f2 how strong the color is (0 is white), r5 where to put red, green and blue
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(824879E8, color_from_wheel, {
    ppc::FlushModeOff flushModeOff(ctx);
    constexpr uint32_t kPerSixth = 0x820586BC;  // 1 / 60
    const double strength = ctx.f2.f64, place = Single(ctx.f1.f64 * LoadFloat(kPerSixth));
    const uint32_t to = ctx.r5.u32;
    GuestFrame frame(ctx, base, 48);
    ctx.f1.f64 = place;
    Call(ctx, base, game_floor);
    // Which sixth of the wheel, and how far into it
    const int32_t sixth = ppc::Fctiwz(Single(ctx.f1.f64)) % 6;
    const double part = Single(place - Single(double(sixth)));
    // The weakest color, and the one that gets weaker or stronger within this sixth
    const double least = Single(1.0 - strength), falling = Single(1.0 - Single(part * strength));
    const double rising = Single(-((1.0 - part) * strength - 1.0)), one = LoadFloat(kOne);
    const auto Put = [&](double red, double green, double blue) {
        StoreFloat(to, red);
        StoreFloat(to + 4, green);
        StoreFloat(to + 8, blue);
    };
    // In each sixth one color is full, one is at its least, and the third is on its way
    switch (sixth)
    {
    case 0: Put(one, rising, least); break;
    case 1: Put(falling, one, least); break;
    case 2: Put(least, one, rising); break;
    case 3: Put(least, falling, one); break;
    case 4: Put(rising, least, one); break;
    case 5: Put(one, least, falling); break;
    default: break;
    }
    return ctx.r3.u32;
})

// Makes a text for a screen from its description.
//   In:  r3 the screen, r4 the description {+12 a template, or -1, +16 its own settings}
//   Out: r3 = the new part, or 0
// (name unconfirmed)
H3_REPLACE_INT(8248A150, menu_screen_make_text, {
    ppc::FlushModeOff flushModeOff(ctx);
    constexpr uint32_t kMake = 64, kApply = 136;
    GuestFrame frame(ctx, base, 144);
    const uint32_t scales = frame.Address(0), layout = frame.Address(16);
    // A layout without anything in it; what the template and the description say comes over it
    for (uint32_t i = 0; i < 32; i += 4)
        Store32(layout + i, 0);
    Store32(layout + 48, kNone);
    for (uint32_t i = 52; i < 80; i += 4)
        Store32(layout + i, 0);
    return MakePart(ctx, base, &text_widget_read_layout, layout, scales, kMake, kApply);
})

// The same for a picture.
//   In:  r3 the screen, r4 the description {+12 a template, or -1, +16 its own settings}
//   Out: r3 = the new part, or 0
// (name unconfirmed)
H3_REPLACE_INT(8248A288, menu_screen_make_picture, {
    ppc::FlushModeOff flushModeOff(ctx);
    constexpr uint32_t kMake = 68, kApply = 128;
    GuestFrame frame(ctx, base, 144);
    const uint32_t scales = frame.Address(0), layout = frame.Address(16);
    // A layout without anything in it; what the template and the description say comes over it
    for (uint32_t i = 0; i < 32; i += 4)
        Store32(layout + i, 0);
    for (uint32_t i = 48; i < 60; i += 4)
        Store32(layout + i, kNone);
    for (uint32_t i = 60; i < 76; i += 4)
        Store32(layout + i, 0);
    return MakePart(ctx, base, &text_look_apply_skin, layout, scales, kMake, kApply);
})

// Moves a part of the menus on by one picture: how it opens or closes, the reactions to buttons, and what it does while nothing happens.
//   In:  r3 the part {+14 (byte) it is gone, +80 how it moves, 112 bytes: {+0 since when, .., +24 the kinds that run now: one bit each},
//        +192 the time}, r4 the time
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(8248A820, widget_update_movements, {
    constexpr uint32_t kMovement = 80, kMovementSize = 112, kRuns = 104, kKinds = 36;
    constexpr uint64_t kKept = 0xFFFFFFFFCFF3FFC0, kOpenOrClose = 0x0000000F00003FC0, kReactions = 0x00000000CFF3C000;
    const uint32_t part = ctx.r3.u32, time = ctx.r4.u32, movement = part + kMovement;
    GuestFrame frame(ctx, base, 256);
    const uint32_t isOver = frame.Address(16), scale = frame.Address(24), before = frame.Address(32);
    bool hasReaction = false;
    uint32_t isOpening = 0;
    // Old televisions don't show the edges of the picture, so everything is moved a bit to the middle
    Call(ctx, base, screen_update_safe_scale);
    Store32(part + 192, time);
    Store64(part + kRuns, Load64(part + kRuns) & kKept);
    Store64(scale, Load64(kSafeAreaScale));
    CallMethod(ctx, base, part, 100, movement);

    // One movement: from its beginning to where it is now. Says whether it is over
    const auto Move = [&](uint32_t kind, uint32_t since, uint32_t isMore) {
        const uint32_t animation = Call(ctx, base, widget_get_animation, part, kind);
        Store8(frame.Address(7), uint8_t(isMore));
        Store8(isOver, 0);
        Store32(frame.Address(12), isOver);
        Call(ctx, base, widget_animation_evaluate, part, kind, since, time, animation, movement, scale);
        return Load8(isOver);
    };
    const auto SetRuns = [&](uint64_t bit, bool runs) {
        const uint64_t bits = Load64(part + kRuns);
        Store64(part + kRuns, runs ? bits | bit : bits & ~bit);
    };

    // Opening and closing go first, and only one of them at a time
    if (const uint64_t bits = Load64(part + kRuns); (bits & kOpenOrClose) != 0)
    {
        uint32_t kind = 0;
        while (kind < kKinds && ((1ull << kind) & kOpenOrClose & bits) == 0)
            ++kind;
        if (kind < kKinds)
        {
            const uint32_t since = Call(ctx, base, widget_get_event_handler, part, kind), over = Move(kind, since, 0);
            isOpening = 1;
            if (over != 0)
            {
                // The ways to close: afterwards the part is gone, and stays as it is at the end
                const bool closes = kind == 6 || kind == 8 || kind == 12 || kind == 13 || kind == 33 || kind == 35;
                if (closes)
                    Store8(part + 14, 1);
                SetRuns(1ull << kind, closes);
            }
        }
    }
    else if (const uint32_t other = Call(ctx, base, widget_find_own_screen, part); other != 0 && other != part)
    {
        if (const uint32_t name = Load32(other + 64); name == kPairOf1 || name == kPairOf2)
            Store8(part + 14, Load8(other + 14));
    }

    // Reactions, several at once. What they leave is the beginning for the usual movement
    Call(ctx, base, memory_copy, before, movement, kMovementSize);
    if ((Load64(part + kRuns) & kReactions) != 0)
    {
        uint64_t left = Load64(before + 24);
        for (uint32_t kind = 0; kind < kKinds; ++kind)
        {
            const uint64_t bit = 1ull << kind;
            if ((bit & kReactions) == 0 || (bit & Load64(part + kRuns)) == 0)
                continue;
            const uint32_t since = Call(ctx, base, widget_get_event_handler, part, kind), over = Move(kind, since, isOpening);
            hasReaction = true;
            if (over != 0)
            {
                const bool closes = kind == 15 || kind == 27;
                if (closes)
                    Store8(part + 14, 1);
                SetRuns(bit, closes);
                left = closes ? left | bit : left & ~bit;
            }
            Store32(before, 0);
            Store32(movement, 0);
        }
        Store64(before + 24, left);
    }

    // Nothing of that: the usual movement
    if ((Load64(part + kRuns) & kReactions) == 0)
    {
        const uint32_t since = Load32(movement), kind = CallMethod(ctx, base, part, 0);
        const uint32_t animation = Call(ctx, base, widget_get_animation, part, kind);
        Store8(isOver, 0);
        // Go on from where the reaction has left it
        if (hasReaction)
            Call(ctx, base, memory_copy, movement, before, kMovementSize);
        if (Load32(movement) == 0)
            Store32(movement, time);
        Store8(frame.Address(7), uint8_t(isOpening));
        Store32(frame.Address(12), isOver);
        Call(ctx, base, widget_animation_evaluate, part, kind, since, time, animation, movement, scale);
        Store64(part + kRuns, Load64(part + kRuns) | ppc::Sld(1, kind));
    }
    return ctx.r3.u32;  // whatever the last function left
})

// The point of a part of the menus that stays where it is when the part turns or grows.
//   In:  r3 the part, r4 which point: 1 the middle, 2 to 9 the middles of the sides and the corners, 0 and others the corner where it
//        begins; r5 where to put it
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(8248CB08, widget_get_fixed_point, {
    ppc::FlushModeOff flushModeOff(ctx);
    const uint32_t part = ctx.r3.u32, which = ctx.r4.u32, to = ctx.r5.u32;
    GuestFrame frame(ctx, base, 48);
    const uint32_t area = frame.Address(0);  // {left, right, top, bottom}
    CallMethod(ctx, base, part, 40, area);
    const double width = Single(LoadFloat(area + 4) - LoadFloat(area)), height = Single(LoadFloat(area + 12) - LoadFloat(area + 8));
    const double half = LoadFloat(kHalf), none = LoadFloat(kZero), middle = Single(width * half), center = Single(height * half);
    const auto Put = [&](double x, double y) {
        StoreFloat(to, x);
        StoreFloat(to + 4, y);
    };
    switch (which)
    {
    case 1: Put(middle, center); break;
    case 2: Put(middle, none); break;
    case 3: Put(middle, height); break;
    case 4: Put(none, center); break;
    case 5: Put(width, center); break;
    case 7: Put(width, none); break;
    case 8: Put(width, height); break;
    case 9: Put(none, height); break;
    default: Put(none, none); break;
    }
    return ctx.r3.u32;  // whatever the last function left
})

// Makes a long text of the menus ready: it has no letters yet.
//   In:  r3 its memory
//   Out: r3 = as it came
// (name unconfirmed)
H3_REPLACE_INT(8248DD88, long_text_new, {
    ppc::FlushModeOff flushModeOff(ctx);
    constexpr uint32_t kFunctions = 0x8204EA58, kLengthAt = 2140;
    const uint32_t text = ctx.r3.u32;
    GuestFrame frame(ctx, base, 16);
    MakeText(text, kFunctions, kLengthAt);
    Call(ctx, base, long_text_set, text, kEmpty, 0u, kNone);
    return text;
})

// The same for a short text.
//   In:  r3 its memory
//   Out: r3 = as it came
// (name unconfirmed)
H3_REPLACE_INT(8248DE58, short_text_new, {
    ppc::FlushModeOff flushModeOff(ctx);
    constexpr uint32_t kFunctions = 0x8204EB00, kLengthAt = 604;
    const uint32_t text = ctx.r3.u32;
    GuestFrame frame(ctx, base, 16);
    MakeText(text, kFunctions, kLengthAt);
    Call(ctx, base, widget_set_text_256, text, kEmpty, 0u, kNone);
    return text;
})

// Opens the menu that lies over the game for a player, or tells the open one what the player wants.
//   In:  r3 which controller, or 255 for all, r4 (byte) which page
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(82491048, pause_menu_open, {
    constexpr uint32_t kAll = 255, kUserSize = 2512, kFunctions = 0x8204EC80, kMessageSize = 64, kGroup = 0x0001000C;
    const uint32_t controller = ctx.r3.u32, page = ctx.r4.u32;
    GuestFrame frame(ctx, base, 48);
    if (True(Call(ctx, base, menu_hides_display, controller)))
    {
        // It is open already
        const uint32_t menu = Call(ctx, base, menu_page_find_for_controller, controller);
        if (menu != 0)
            Store8(menu + 6796, uint8_t(page));
        return menu;
    }
    // Which of two screens? One for the whole picture, the other one when the picture is divided between players
    bool isFirst = controller == kAll;
    if (!isFirst)
        if (const uint32_t place = uint32_t(int32_t(Short(kConsoleUsers + controller * kUserSize + 2))); place != kNone)
        {
            const uint32_t kindAt = frame.Address(0), otherAt = frame.Address(4);
            Store32(otherAt, 0);
            Store32(kindAt, 0);
            Call(ctx, base, user_get_screen_parts, place, otherAt, kindAt);
            isFirst = Load32(kindAt) == 1;
        }
    // Not open yet: put a message for the menus into their list
    const uint32_t message = Call(ctx, base, menu_memory_allocate, kMessageSize);
    if (message == 0)
        return message;
    const uint32_t place = Call(ctx, base, controller_get_output_user, controller);
    Call(ctx, base, screen_request_construct, message, isFirst ? kPairOf1 : kPairOf2, controller, place, kGroup);
    Store8(message + 60, uint8_t(page));
    Store32(message, kFunctions);
    return Call(ctx, base, menu_message_post, message);
})

// How high a text gets when it is written with the font of the menus.
//   In:  r4 the text, or 0
//   Out: f1 = its height in pixels
// (name unconfirmed)
H3_REPLACE_FLOAT(82491AF8, menu_text_get_height, {
    ppc::FlushModeOff flushModeOff(ctx);
    constexpr uint32_t kFont = 6, kLarge = 1000, kHolder = 0x820010B0;
    const uint32_t text = ctx.r4.u32;
    GuestFrame frame(ctx, base, 336);
    const uint32_t area = frame.Address(0), holder = frame.Address(8), last = frame.Address(16), style = frame.Address(32);
    Call(ctx, base, text_writer_create, style);
    Call(ctx, base, font_lock_holder_create, holder);
    float height = LoadFloat(kZero);
    // As if there was room enough: {top, left, bottom, right}
    Store16(area + 2, 0);
    Store16(area, 0);
    Store16(area + 6, kLarge);
    Store16(area + 4, kLarge);
    Store32(style + 8, kFont);
    const uint32_t scale = Call(ctx, base, font_get, kFont);
    Store32(style + 12, scale);
    Store32(style + 20, 0);
    Store32(style + 16, kNone);
    Call(ctx, base, scissor_set_rectangle, style, area);
    // Don't draw it, only measure it: "last" gets where its last letter is
    if (text != 0 && Load16(text) != 0 && True(Call(ctx, base, text_draw, style, holder, text, kFont)))
    {
        Call(ctx, base, text_get_size, style, holder, text, area, last);
        height = float(Short(area + 6) - Short(area + 2));
    }
    // Let the font go
    Store32(holder, kHolder);
    Call(ctx, base, font_lock_release, holder + 4);
    return height;
})

// Chooses which message a player sees next, so that each one stays for at least half a second.
//   In:  r3 {+20 (byte) the one that is shown, +21 how long still, +22 the next one}, r4 (byte) the new one, or 0 for none
//   Out: r3 = as it came
// (name unconfirmed)
H3_REPLACE_INT(82491C10, message_choose, {
    ppc::FlushModeOff flushModeOff(ctx);
    constexpr int32_t kUrgent = 3;
    const uint32_t messages = ctx.r3.u32, shownAt = messages + 20, timeAt = messages + 21, nextAt = messages + 22;
    const int32_t wanted = ctx.r4.s8, shown = int8_t(Load8(shownAt)), next = int8_t(Load8(nextAt));
    // Nothing more to show
    if (wanted == 0)
    {
        Store8(shownAt, 0);
        Store8(nextAt, 0);
        Store8(timeAt, 0);
    }
    // Nothing is shown at the moment, so it can come at once
    else if (shown == 0)
    {
        Store8(shownAt, uint8_t(wanted));
        Store8(timeAt, HalfSecond(ctx));
    }
    // Another one than the shown one has to wait. Only the last one that came is kept
    else if (wanted != shown)
    {
        if (wanted == next)
            return messages;
        Store8(nextAt, uint8_t(wanted));
        if (next == 0 || shown == kUrgent)
            return messages;
        // Two others wait already: the first of them comes now
        Store8(shownAt, uint8_t(next));
        Store8(timeAt, HalfSecond(ctx));
    }
    // The same again: it stays longer, but not if an urgent one waits
    else if (wanted == kUrgent || next != kUrgent)
        Store8(timeAt, HalfSecond(ctx));
    return messages;
})

// Finds the name of the file with a map's picture, or that of a film or of rules.
//   In:  r3 which kind: 0 a picture, 1 a small one, 2 of rules, 3 of a film, 4 of a piece of a film; r4 which map, or -1; r5 where to put
//        it
//   Out: r3 = 1 if there is one
// (name unconfirmed)
H3_REPLACE_INT(824926A8, picture_file_get_name, {
    constexpr uint32_t kNameSize = 256;
    // "%s.blf", "%s_sm.blf", "%s_variant.blf", "%s_film.blf", "%s_clip.blf"
    constexpr uint32_t kForms[] = { 0x8203E2B4, 0x8204EDA4, 0x8204EDB0, 0x8204EDC0, 0x8204EDCC };
    const uint32_t kind = ctx.r3.u32, map = ctx.r4.u32, to = ctx.r5.u32;
    if (map == kNone)
        return 0;
    GuestFrame frame(ctx, base, 1168);
    const uint32_t name = frame.Address(0), found = frame.Address(256);
    Store8(name, 0);
    // The file has the name of the map's own file {.., +584 its name}; there are two lists of maps
    if (True(Call(ctx, base, level_table_find, Load32(kCampaigns + 4), map, found))
        || True(Call(ctx, base, level_table_find, Load32(kCampaigns + 12), map, found)))
    {
        Call(ctx, base, csstrncpy, name, found + 584, kNameSize);
        Store8(name + kNameSize - 1, 0);
    }
    // No such map
    if (int32_t(Call(ctx, base, string_length_256, name)) <= 0)
        return 0;
    if (kind <= 4)
        Call(ctx, base, text_print_256, to, kForms[kind], name);
    return int32_t(Call(ctx, base, string_length_256, to)) > 0 ? 1 : 0;
})

// Shows a message to a player, unless the player sees the same one already.
//   In:  r3 the 32 messages, 1060 bytes each {+0 (byte) used, +1 (byte) confirmed, +4 which text, +16 when, +28 for whom}, r4 which text,
//        r6 a name for it, or 0, r7 for whom, r8 (byte) and r9 handed on
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(82494790, player_message_show, {
    constexpr uint32_t kMessages = 32, kMessageSize = 1060;
    const uint32_t messages = ctx.r3.u32, text = ctx.r4.u32, name = ctx.r6.u32, user = ctx.r7.u32, isConfirmed = ctx.r8.u32, last = ctx.r9.u32;
    GuestFrame frame(ctx, base, 80);
    for (uint32_t i = 0; i < kMessages; ++i)
    {
        const uint32_t message = messages + i * kMessageSize;
        // The same message for the same player? Then it only stays longer
        if (!True(Call(ctx, base, player_message_matches, message, user, text, name)) || Load32(message + 28) != user
            || Load32(message + 4) != text) continue;
        if (True(isConfirmed) && Load8(message + 1) == 0)
        {
            Store8(message + 1, 1);
            Store32(message + 16, Load32(kMenuState + 8));
        }
        return ctx.r3.u32;  // whatever the last function left
    }
    // A place that nobody uses. If there is none, the message gets lost
    uint32_t free = messages;
    while (free < messages + kMessages * kMessageSize && Load8(free) != 0)
        free += kMessageSize;
    if (free == messages + kMessages * kMessageSize)
        return ctx.r3.u32;

    // What the message looks like is written in a list of the game {+140 how many, +144 the list, 16 bytes each}
    const uint32_t globals = Call(ctx, base, user_interface_globals_get);
    if (globals == 0 || Load32(globals + 12) == kNone)
        return globals;
    const uint32_t list = TagData(Load32(globals + 12));
    if (list == 0)
        return globals;
    const int32_t count = int32_t(Load32(list + 140));
    for (int32_t i = 0; i < count; ++i)
        if (const uint32_t entry = Load32(list + 144) + uint32_t(i) * 16; Load32(entry) == text)
            return Call(ctx, base, player_message_fill, free, entry, 0u, name, user, Load32(kMenuState + 8), isConfirmed, last);
    return globals;
})

// Finds a list of games that the session has got from the network, by its number.
//   In:  r3 (2 bytes) its number, or 0xFFFF, r4 where to put it: {+0 its name in 2-byte letters, +64 number, +68 .., +72 .., +80 ..}
//   Out: r3 = 1 if there is one
// (name unconfirmed)
H3_REPLACE_INT(82495220, session_find_game_list, {
    constexpr uint32_t kLists = kSharedLists + 0x60B50, kNameLength = 32, kListSize = 48;
    const uint32_t number = ctx.r3.u32 & 0xFFFF, to = ctx.r4.u32;
    GuestFrame frame(ctx, base, 32);
    if (number == 0xFFFF)
        return 0;
    // Only during a match with others, and only when the lists have come
    const uint32_t session = MemberSession();
    if (session == 0 || (Load32(session + kLists + 40) & 1) == 0)
        return 0;
    const uint32_t lists = session + kLists + 44;  // {.., +160 how many, +164 the lists}
    const int32_t count = int32_t(Load32(lists + 160));
    for (int32_t i = 0; i < count; ++i)
    {
        const uint32_t list = lists + 164 + uint32_t(i) * kListSize;
        if (Load16(list) != number)
            continue;
        Call(ctx, base, utf8_string_to_wide, list + 16, to, kNameLength);
        Store16(to + 64, Load16(list));
        // Copy it in the form that the menus want
        Store32(to + 68, uint32_t(int32_t(Short(list + 2))));
        Store8(to + 72, Load8(list + 4));
        Store32(to + 76, Load32(list + 8));
        for (uint32_t j = 0; j < 4; ++j)
            Store8(to + 80 + j, Load8(list + 12 + j));
        return 1;
    }
    return 0;
})

// The number of the list of games that the session uses now.
//   In:  nothing
//   Out: r3 = the number (2 bytes), or -1
// (name unconfirmed)
H3_REPLACE_INT(82495440, session_get_game_list_number, {
    constexpr uint32_t kChosen = kSharedLists + 0x61C80;  // {+40 bit 0: there is one, +44 its number}
    const uint32_t session = MemberSession();
    if (session == 0 || (Load32(session + kChosen + 40) & 1) == 0)
        return kNone;
    return Load16(session + kChosen + 44);
})

// Makes the screen where a match is prepared, with nothing chosen yet.
//   In:  r3 its memory, r4 the tag that describes it
//   Out: r3 = as it came
// (name unconfirmed)
H3_REPLACE_INT(824977D0, lobby_screen_new, {
    constexpr uint32_t kFunctions = 0x8204FEA8, kChoices = 6912;
    const uint32_t screen = ctx.r3.u32, choices = screen + kChoices;
    Store32(ctx.r1.u32 + 20, screen);  // as the original does
    GuestFrame frame(ctx, base, 32);
    Call(ctx, base, menu_screen_new, screen, ctx.r4.u32);
    Store32(screen, kFunctions);
    // No choice yet: -1 stands for that
    Store32(choices, 0);
    for (uint32_t i = 4; i < 72; i += 4)
        Store32(choices + i, kNone);
    // What the screen is waiting for: nothing
    Store8(screen + 6984, 0);
    Store32(screen + 6988, kNone);
    Store32(screen + 6992, kNone);
    Store8(screen + 6996, 0);
    Store8(screen + 6997, 0);
    for (uint32_t i = 0; i < 24; i += 8)
        Store64(screen + 6792 + i, 0);
    return screen;
})
