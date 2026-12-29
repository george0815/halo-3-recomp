// How menus react to buttons, open and close, get their parts, and choose what is lit; the sound of a menu; and how a picture is divided for
// several players.
//
// They call other functions of the game or change its memory, in the same order as the original.
// H3Native/README.md explains how to read these functions; names are guesses.

#include "objects/call_helpers.h"
#include "replace.h"
#include "cseries/atomics.h"
#include "game/game_state_layout.h"
#include "types/variables_films.h"
#include "types/variables_menus.h"
#include "types/variables_network.h"
#include "types/variables_program.h"
#include "types/variables_sound.h"
#include "types/menu_names.h"

#include <cstdint>

namespace menu = h3::native::menu;  // the game's own names of menus, their parts and texts

H3_GAME_FUNCTION(82080618, game_in_progress);
H3_GAME_FUNCTION(820846A8, lock_take);
H3_GAME_FUNCTION(82085528, datum_delete);
H3_GAME_FUNCTION(82089550, user_interface_shared_globals_get);
H3_GAME_FUNCTION(8208A4C8, user_is_signed_in);
H3_GAME_FUNCTION(8208B418, output_user_count_clamped);
H3_GAME_FUNCTION(8208C860, event_manager_get_input);
H3_GAME_FUNCTION(820AC7C0, datum_try_and_get);
H3_GAME_FUNCTION(820FA280, sound_choose_permutation);
H3_GAME_FUNCTION(82189498, text_drawer_prepare);
H3_GAME_FUNCTION(82189790, screen_get_all_areas);
H3_GAME_FUNCTION(82189960, font_lock_holder_create);
H3_GAME_FUNCTION(82189A10, text_draw);
H3_GAME_FUNCTION(8218EA38, font_lock_release);
H3_GAME_FUNCTION(821B7030, user_is_present);
H3_GAME_FUNCTION(821BF5E8, language_from_console);
H3_GAME_FUNCTION(821FD070, sound_play_without_place);
H3_GAME_FUNCTION(821FD0C8, sound_play_everywhere);
H3_GAME_FUNCTION(823A2818, network_request_leaving);
H3_GAME_FUNCTION(823B37E0, user_note_join_failure);
H3_GAME_FUNCTION(8246B330, squad_start_error_get);
H3_GAME_FUNCTION(8246F9B8, user_describe);
H3_GAME_FUNCTION(8247BCF8, user_choose_player_number);
H3_GAME_FUNCTION(8247F008, menu_play_sound_for_event);
H3_GAME_FUNCTION(82482A48, triple_value_get);
H3_GAME_FUNCTION(82482B68, menu_message_post);
H3_GAME_FUNCTION(82483130, menu_event_construct_button);
H3_GAME_FUNCTION(82484E90, menu_memory_allocate);
H3_GAME_FUNCTION(82484F88, menu_memory_free);
H3_GAME_FUNCTION(82485D20, screen_remove_leaving_parts);
H3_GAME_FUNCTION(82485D90, menu_screen_light_first);
H3_GAME_FUNCTION(82486578, screen_get_window);
H3_GAME_FUNCTION(82486668, screen_set_lit_part);
H3_GAME_FUNCTION(82486700, list_go_to_data_line);
H3_GAME_FUNCTION(82487228, screen_item_construct);
H3_GAME_FUNCTION(82489570, widget_create);
H3_GAME_FUNCTION(82489A40, widget_get_controller);
H3_GAME_FUNCTION(8248BBC0, widget_add_child);
H3_GAME_FUNCTION(8248BC60, widget_remove_child);
H3_GAME_FUNCTION(8248BF08, widget_find_first_to_light);
H3_GAME_FUNCTION(8248BFA0, widget_find_child);
H3_GAME_FUNCTION(824E2A98, list_widget_get_data);
H3_GAME_FUNCTION(8258E5C0, memory_fill);  // memset
H3_GAME_FUNCTION(8259F080, XGetLanguage);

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
    namespace atomics = cseries::atomics;
    constexpr uint32_t kUserSize = 2512;
    constexpr uint32_t kSlotSize = 392;

    enum : uint32_t { kEnd = 4, kPrepareEnd = 16, kFirstLine = 24, kNextLine = 28, kGetValue = 52, kIsLit = 60 };  // some of these functions
    enum : uint32_t { kMakeGroup = 72, kMakeList = 76, kReadGroup = 128, kReadList = 132 };
}

// Gives a button to the menus. If none is open that wants it, it may open one, or lets a player at this console join.
//   In:  r3 the menus {.., +293 (byte) they take no buttons}, r4 {+0 which button, +4 which controller, +8 what happened, +12 (2 bytes) ..}
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(8247EC30, menus_take_button, {
    enum : uint32_t { kButtonA = 1, kButtonX = 3, kStart = 13 };
    constexpr uint32_t kIsMainMenu = 3, kNobody = 255, kMostSlots = 4;
    const uint32_t menus = ctx.r3.u32, event = ctx.r4.u32;
    GuestFrame frame(ctx, base, 80);
    const uint32_t groupAt = frame.Address(0);
    // The menus take no buttons at the moment
    if (Load32(kMenuState + 8772) != kNone || Load8(menus + 293) != 0)
        return ctx.r3.u32;
    const uint32_t menu = Call(ctx, base, event_manager_get_input, kMenus, Load32(event + 4), groupAt);
    const uint32_t name = menu != 0 ? Load32(menu + 64) : kNone, user = kConsoleUsers + Load32(event + 4) * kUserSize;
    // Somebody presses something: note when
    const uint32_t now = Load32(kMenuState + 8);
    atomics::Barrier();
    atomics::Exchange(base, kMenuState + 12, now);

    // The very first screen: only the start button counts
    if (True(Call(ctx, base, game_in_progress)) && Load32(TlsSlot(ctx, kGame) + 16) == kIsMainMenu && Load8(kPendingJoin + 16) != 0)
    {
        if (Load32(event) != kStart || Load32(event + 8) != 1)
            return ctx.r3.u32;
        const uint32_t controller = Load32(event + 4);
        Store8(kPendingJoin + 16, 0);
        Store32(kPendingJoin + 20, 0);
        Store32(kPendingJoin + 24, controller);
        return Call(ctx, base, network_request_leaving, 1u);
    }

    // Is there a menu that wants it?
    bool isWanted = false;
    if (True(Call(ctx, base, user_is_present, user)))
    {
        const int32_t slot = Short(user + 2);
        isWanted = !(slot >= 0 && slot < int32_t(kMostSlots) && Load32(kOwnUsers + uint32_t(slot) * kSlotSize) == 2);
    }
    if (menu != 0 && Call(ctx, base, widget_get_controller, menu) == Load32(event + 4))
        isWanted = true;
    if (menu != 0 && Call(ctx, base, widget_get_controller, menu) == kNobody)
    {
        // Menus that belong to nobody: these answer to everyone
        const uint32_t which = Load32(menu + 64);
        if (which == 0x0001007F || (int32_t(which) > 0x0001009C && int32_t(which) <= menu::kGuiDialogFourItems))
            isWanted = true;
    }
    if (Load32(kPendingJoin + 48) != kNone || Load32(kPendingJoin + 52) != kNone)
        isWanted = true;
    if (menu != 0 && Load32(menu + 64) == 0x00010080 && (Load32(event) == kButtonA || Load32(event) == kButtonX))
        isWanted = true;
    if (isWanted && !(Load8(kMovieRuns + 1) != 0 && (Load32(kMovieRuns + 32) & 8) != 0))
    {
        // Puts it into a message to the menu
        constexpr uint32_t kMessageSize = 40;
        const uint32_t message = Call(ctx, base, menu_memory_allocate, kMessageSize);
        if (message == 0)
            return message;
        const uint32_t made = Call(ctx, base, menu_event_construct_button, message, name, Load32(event + 4), Load32(groupAt), Load32(event),
            Load32(event + 8), uint32_t(int32_t(Short(event + 12))));
        return made != 0 ? Call(ctx, base, menu_message_post, made) : made;
    }

    // Nobody wants it. With the start button another player can join
    if (Load32(event) != kStart || (Load32(event + 8) != 0 && Load32(event + 8) != 12))
        return ctx.r3.u32;
    const uint32_t slot = uint32_t(int32_t(int16_t(Call(ctx, base, user_choose_player_number, user))));
    Call(ctx, base, menu_play_sound_for_event, kNone, Load32(event), Load32(event + 8));
    const uint32_t isOnline = Call(ctx, base, squad_start_error_get);
    bool isOneBusy = false;
    for (uint32_t i = 0; i < kMostSlots; ++i)
        if (int32_t(Load32(kOwnUsers + i * kSlotSize)) >= 3)
            isOneBusy = true;
    if (isOneBusy)
        return ctx.r3.u32;
    if (isOnline != 0)
        return Call(ctx, base, user_note_join_failure, slot, isOnline);
    // 12: this player wants to join
    if (Load32(kOwnUsers + slot * kSlotSize) != 1)
        Store32(kOwnUsers + slot * kSlotSize, 12);
    return ctx.r3.u32;
})

// Closes a menu for good: takes it out of the lists of all menus, and gives back its memory.
//   In:  r3 all menus {+0 the pool of their memory, +8 five lists with 10 places each, +208 how many are in each}, r4 the menu
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(82482250, menus_remove, {
    constexpr uint32_t kHeldLock = 244, kLock = 37, kLists = 8, kCounts = 208, kMostMenus = 10;
    const uint32_t menus = ctx.r3.u32, menu = ctx.r4.u32;
    GuestFrame frame(ctx, base, 64);
    const uint32_t hasTaken = frame.Address(0);  // (byte) the lock was taken here
    Store8(hasTaken, 0);
    if (TlsSlot(ctx, tls::kFontCache) == 0)
    {
        Call(ctx, base, lock_take, kLock);
        Store8(hasTaken, 1);
        Store32(Load32(ctx.r13.u32) + kHeldLock, kLettersInPicture);
    }
    // Without the pool there is nothing to give back
    if (Load32(menus) != 0)
    {
        const uint32_t handle = Load32(menu + 200), piece = Call(ctx, base, datum_try_and_get, Load32(menus), handle);
        if (piece != 0)
        {
            Store32(piece + 4, 0);
            Call(ctx, base, datum_delete, Load32(menus), handle);
        }
        // Finds it, and moves the ones after it forward by one place
        bool isFound = false;
        for (uint32_t list = 5; list-- > 0 && !isFound;)
        {
            const uint32_t countAt = menus + kCounts + list * 4, places = menus + kLists + list * kMostMenus * 4;
            for (int32_t i = 0; i < int32_t(Load32(countAt)); ++i)
            {
                atomics::Barrier();
                if (Load32(places + uint32_t(i) * 4) != menu)
                    continue;
                for (int32_t j = i; j < int32_t(Load32(countAt)) - 1; ++j)
                    Store32(places + uint32_t(j) * 4, Load32(places + uint32_t(j) * 4 + 4));
                atomics::Add(base, countAt, -1);
                isFound = true;
                break;
            }
        }
        // Take it out of the part that it lies in, then end it and its own parts
        if (Call(ctx, base, triple_value_get, menu + 16) != 0)
            Call(ctx, base, widget_remove_child, Call(ctx, base, triple_value_get, menu + 16), menu);
        Call(ctx, base, screen_remove_leaving_parts, menu);
        CallMethod(ctx, base, menu, kPrepareEnd);
        CallMethod(ctx, base, menu, kEnd, 0u);
        Call(ctx, base, menu_memory_free, menu);
    }
    return Call(ctx, base, font_lock_release, hasTaken);
})

// Plays one of the sounds of the menus: the menu's own one, or the usual one. A sound with speech is chosen by the console's language.
//   In:  r3 which sound, r4 the tag with the menu's sounds, or -1
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(82483698, menu_play_sound, {
    ppc::FlushModeOff flushModeOff(ctx);
    constexpr int32_t kSounds = 20;
    constexpr uint32_t kHasLanguages = 64;
    const uint32_t which = ctx.r3.u32, own = ctx.r4.u32;
    GuestFrame frame(ctx, base, 64);
    const uint32_t globals = Call(ctx, base, user_interface_shared_globals_get);
    if (globals == 0 || int32_t(which) >= kSounds)
        return ctx.r3.u32;
    const auto Get = [&](uint32_t list) { return list != kNone ? Load32(TagData(list) + which * 16 + 12) : kNone; };
    // {.., +12 the sound}, 16 bytes for each of the 20 kinds
    uint32_t sound = Get(own);
    if (sound == kNone)
        sound = Get(Load32(globals + 136));
    if (sound == kNone)
        return ctx.r3.u32;
    const uint32_t data = TagData(sound);
    // An ordinary sound
    if ((Load16(data) & kHasLanguages) == 0)
    {
        ctx.f1.f64 = LoadFloat(kOne);
        return Call(ctx, base, sound_play_without_place, sound);
    }

    // The names of the languages, in the order of the console's own numbers
    if (Load32(kConsoleLanguage) == kNone)
        Store32(kConsoleLanguage, Call(ctx, base, language_from_console, Call(ctx, base, XGetLanguage)));
    // "english" if nothing fits, and "japanese", "german", "french", "spanish", "mexican", "italian", "korean", "chinese" (twice), "portuguese",
    // "polish"
    constexpr uint32_t kUsualName = 784, kNames[] = { 785, 786, 787, 788, 789, 790, 791, 792, 792, 793, 794 };
    const uint32_t language = Load32(kConsoleLanguage) - 1, name = language <= 10 ? kNames[language] : kUsualName;
    const int32_t count = int8_t(Load8(data + 3));
    if (count <= 0)
        return ctx.r3.u32;
    // Each part of the sound has the name of a language: look for the right one
    const uint32_t all = Load32(kSoundTags), names = Load32(all + 40), first = Load32(all + 64) + uint32_t(int32_t(Short(data + 6))) * 12;
    for (int32_t i = 0; i < count; ++i)
    {
        if (Load32(names + uint32_t(int32_t(Short(first + uint32_t(i) * 12))) * 4) != name)
            continue;
        // Which part of the sound, and which piece of the part
        const uint32_t choice = frame.Address(0), request = frame.Address(16);
        Store8(choice, uint8_t(i));
        const uint32_t piece = Call(ctx, base, sound_choose_permutation, data, uint32_t(int32_t(int16_t(i))));
        Store32(request + 4, sound);
        StoreFloat(request + 8, LoadFloat(kOne));
        Store8(choice + 1, uint8_t(piece));
        Store32(request, kNone);
        Store32(request + 12, choice);
        return Call(ctx, base, sound_play_everywhere, request);
    }
    return ctx.r3.u32;
})

// Makes the four fonts' texts for a menu that shows how the game was played.
//   In:  r3 what is shown
//   Out: r3 = 1 if all four could be made
// (name unconfirmed)
H3_REPLACE_INT(824838C0, menu_texts_check, {
    constexpr uint32_t kWriter = 0x8204AE58, kWriterBase = 0x82040D9C, kHolder = 0x820010B0;  // the functions of the two kinds of things
    constexpr uint32_t kTexts[] = { 0x8204E578, 0x8204E4EC, 0x8204E53C, 0x8204E504 };
    const uint32_t shown = ctx.r3.u32;
    GuestFrame frame(ctx, base, 1120);
    const uint32_t writers[] = { frame.Address(32), frame.Address(544), frame.Address(288), frame.Address(800) };
    const uint32_t holders[] = { frame.Address(24), frame.Address(16), frame.Address(8), frame.Address(0) };
    uint32_t isGood = 1;
    for (uint32_t i = 0; i < 4; ++i)
    {
        // One after the other: a thing that writes, and a lock on the font meanwhile
        Call(ctx, base, text_drawer_prepare, writers[i]);
        Store32(writers[i], kWriter);
        Call(ctx, base, font_lock_holder_create, holders[i]);
        isGood &= Call(ctx, base, text_draw, writers[i], holders[i], kTexts[i], shown);
        Store32(holders[i], kHolder);
        Call(ctx, base, font_lock_release, holders[i] + 4);
        // (The last one isn't ended here, just as in the original)
        if (i < 3)
            Store32(writers[i], kWriterBase);
    }
    return isGood;
})

// Lists the players at this console who are signed in or guests, to tell another console about them.
//   In:  r3 where to put this console's number (6 bytes), r4 where to put how many, r5 where to put the players, 296 bytes each: {+0 (byte)
//        there is one, +2 place in the session, +4 which controller, +8 this console's number, +14 its number, +24 how it looks}
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(82483E80, local_users_describe, {
    constexpr uint32_t kNumberSize = 6, kEntrySize = 296, kAllSize = 4736, kIsGuest = 4;
    const uint32_t numberTo = ctx.r3.u32, countTo = ctx.r4.u32, list = ctx.r5.u32;
    GuestFrame frame(ctx, base, 80);
    const auto CopyNumber = [](uint32_t to, uint32_t from) {
        for (uint32_t i = 0; i < kNumberSize; ++i)
            Store8(to + i, Load8(from + i));
    };
    // This console's number, and an empty list
    CopyNumber(numberTo, kOwnAddress);
    Call(ctx, base, memory_fill, list, 0u, kAllSize);
    uint32_t count = 0;
    for (uint32_t controller = 0; controller < 4; ++controller)
    {
        const uint32_t user = kConsoleUsers + controller * kUserSize;
        // Only who is there
        if (!True(Call(ctx, base, user_is_signed_in, user)) && (Load16(user) & kIsGuest) == 0)
            continue;
        const uint32_t entry = list + count * kEntrySize;
        ++count;
        Store8(entry, 1);
        CopyNumber(entry + 8, numberTo);
        Store32(entry + 4, controller);
        Store16(entry + 2, Load16(user + 2));
        // Their own number, and name, colors and so on
        Call(ctx, base, user_describe, controller, entry + 14, entry + 24);
    }
    Store32(countTo, count);
    return ctx.r3.u32;  // whatever the last function left
})

// Finds a color for the menus: white if there is no such color.
//   In:  r3 which kind of colors, r4 which color, r5 where to put it (4 floats)
//   Out: r3 = where it was put
// (name unconfirmed)
H3_REPLACE_INT(82484B50, menu_get_color, {
    constexpr uint32_t kWhite = 0x8203AC90;
    const uint32_t kind = ctx.r3.u32, which = ctx.r4.u32, to = ctx.r5.u32;
    GuestFrame frame(ctx, base, 16);
    const uint32_t globals = Call(ctx, base, user_interface_shared_globals_get);
    Copy(to, kWhite, 16);
    if (globals == 0 || int32_t(Load32(globals + 112)) <= 0)
        return to;
    const uint32_t colors = Load32(globals + 116) + kind * 12;  // {+0 how many, +4 the colors}
    if (colors != 0 && int32_t(which) >= 0 && int32_t(which) < int32_t(Load32(colors)))
        Copy(to, Load32(colors + 4) + which * 16, 16);
    return to;
})

// Makes a new screen of a menu without anything on it.
//   In:  r3 its memory, r4 the tag that describes it
//   Out: r3 = as it came
// (name unconfirmed)
H3_REPLACE_INT(82485008, menu_screen_new, {
    constexpr uint32_t kFunctions = 0x8204E648, kKind = 8;
    const uint32_t screen = ctx.r3.u32, tag = ctx.r4.u32;
    GuestFrame frame(ctx, base, 48);
    Call(ctx, base, widget_create, screen, kKind);
    Store32(screen, kFunctions);
    // It has no place in the pool yet, and notes when it was opened
    Store32(screen + 200, kNone);
    const uint32_t opened = Load32(kMenuState + 8);
    atomics::Barrier();
    Store32(screen + 204, opened);

    // Nothing is chosen or lit
    for (const uint32_t none : { 252u, 256u, 260u, 264u, 208u, 212u })
        Store32(screen + none, kNone);
    Store32(screen + 216, 0);
    Store8(screen + 220, 0);
    Store8(screen + 221, 0);
    Store8(screen + 248, 0);
    Store8(screen + 249, 1);
    Call(ctx, base, screen_item_construct, screen + 268);
    for (const uint32_t number : { 532u, 616u, 620u, 624u, 628u, 6776u })
        Store32(screen + number, 0);
    Store8(screen + 6788, 0);
    Store32(screen + 272, tag);
    for (uint32_t i = 0; i < 32; ++i)
        Store32(screen + 404 + i * 4, 0);
    for (uint32_t i = 0; i < 20; ++i)
        Store32(screen + 536 + i * 4, 0);
    // Two lists of buttons
    for (uint32_t i = 0; i < 8; i += 4)
    {
        Store32(screen + 224 + i, 0);
        Store32(screen + 232 + i, 0);
        Store32(screen + 240 + i, kNone);
    }
    return screen;
})

// Takes a part out of a screen and ends it. If it was lit, another part gets the light.
//   In:  r3 the screen, r4 the part, or 0
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(824858D8, menu_screen_remove_part, {
    const uint32_t screen = ctx.r3.u32, part = ctx.r4.u32;
    if (part == 0)
        return ctx.r3.u32;
    GuestFrame frame(ctx, base, 48);
    const bool wasLit = True(CallMethod(ctx, base, part, kIsLit));
    for (uint32_t i = 0; i < 8; i += 4)
    {
        // The screen must not remember it any more
        if (Load32(screen + 232 + i) == part)
            Store32(screen + 232 + i, 0);
        if (Load32(screen + 224 + i) == part)
        {
            Store32(screen + 224 + i, 0);
            Store32(screen + 240 + i, kNone);
        }
    }
    // Out of the screen, and give its memory back
    Call(ctx, base, widget_remove_child, screen, part);
    CallMethod(ctx, base, part, kPrepareEnd);
    CallMethod(ctx, base, part, kEnd, 0u);
    Call(ctx, base, menu_memory_free, part);
    if (!wasLit)
        return ctx.r3.u32;
    // It had the light: choose anew
    Store32(screen + 216, 0);
    return Call(ctx, base, menu_screen_light_first, screen);
})

// Makes the parts of a screen as its description says: the groups, and the list of buttons that fits to its kind.
//   In:  r3 the screen, r4 its description {+56 which buttons, +72 how many groups, +76 the groups, 108 bytes each, +84 and +88 the lists
//        of buttons, 16 bytes each}
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(82485B10, menu_screen_make_parts, {
    constexpr uint32_t kIsHidden = 8, kFitsAll = 8, kGroupSize = 108, kListSize = 16;
    const uint32_t screen = ctx.r3.u32, description = ctx.r4.u32;
    GuestFrame frame(ctx, base, 64);
    for (int32_t i = 0; i < int32_t(Load32(description + 72)); ++i)
    {
        const uint32_t group = Load32(description + 76) + uint32_t(i) * kGroupSize, tag = Load32(group + 12);
        // Some are switched off by themselves or by the tag that they are based on
        if ((Load32(group + 16) & kIsHidden) != 0 || (tag != kNone && (Load32(TagData(tag)) & kIsHidden) != 0))
            continue;
        const uint32_t part = CallMethod(ctx, base, screen, kMakeGroup, group + 16);
        if (part == 0)
            continue;
        Call(ctx, base, widget_add_child, screen, part);
        CallMethod(ctx, base, part, kReadGroup, group, 1u);
    }

    // The first list with the wanted buttons, or one that fits if nothing special is wanted
    const auto Fits = [&](uint32_t tag) {
        if (tag == kNone)
            return false;
        const uint32_t data = TagData(tag), wanted = Load32(description + 56);
        return ((Load32(data) & kFitsAll) != 0 && wanted == 0) || Load32(data + 4) == wanted;
    };
    const int32_t count = int32_t(Load32(description + 84));
    const uint32_t lists = Load32(description + 88);
    int32_t found = 0;
    while (found < count && !Fits(Load32(lists + uint32_t(found) * kListSize + 12)))
        ++found;
    if (found >= count)
        return ctx.r3.u32;
    const uint32_t entry = lists + uint32_t(found) * kListSize, data = TagData(Load32(entry + 12));
    uint32_t part = 0;
    // Make that list, and remember which one it is
    if (data != 0)
    {
        part = CallMethod(ctx, base, screen, kMakeList, data);
        if (part != 0)
        {
            Call(ctx, base, widget_add_child, screen, part);
            CallMethod(ctx, base, part, kReadList, entry, 1u);
        }
    }
    Store32(screen + 228, part);
    Store32(screen + 244, uint32_t(found));
    if (part != 0)
        Store32(description + 56, Load32(part + 64));
    return ctx.r3.u32;  // whatever the last function left
})

// Lights the part of a screen that shall be lit at first: a button in a list by its place or by its value, or simply the first part.
//   In:  r3 the screen {+252 which list, or -1, +256 which place, +260 which of its values to compare, or -1, +264 the value}
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(82485D90, menu_screen_light_first, {
    constexpr uint32_t kIsList = 7;
    const uint32_t screen = ctx.r3.u32, name = Load32(screen + 252);
    GuestFrame frame(ctx, base, 64);
    const uint32_t valueAt = frame.Address(0);
    if (name == kNone)
    {
        const uint32_t first = Call(ctx, base, widget_find_first_to_light, screen);
        return Call(ctx, base, screen_set_lit_part, screen, first != 0 ? first : screen, 0u, 0u);
    }
    const uint32_t list = Call(ctx, base, widget_find_child, screen, kIsList, name);
    if (list == 0 || Load32(list + 8) != kIsList)
        return ctx.r3.u32;
    if (Load32(screen + 260) == kNone)
        return Call(ctx, base, list_go_to_data_line, screen, list, Load32(screen + 256), 0u, 0u);

    // Looks for the line with the value
    const uint32_t lines = Call(ctx, base, list_widget_get_data, list);
    if (lines == 0)
        return lines;
    for (uint32_t line = CallMethod(ctx, base, lines, kFirstLine); line != kNone; line = CallMethod(ctx, base, lines, kNextLine, line))
    {
        Store32(valueAt, kNone);
        if (True(CallMethod(ctx, base, lines, kGetValue, line, Load32(screen + 260), valueAt)) && Load32(valueAt) == Load32(screen + 264))
            return Call(ctx, base, list_go_to_data_line, screen, list, line, 0u, 0u);
    }
    return ctx.r3.u32;  // whatever the last function left
})

// Moves a window into the part of the picture that belongs to its player, when two to four play at one console.
//   In:  r3 the window {+16 what it is in, +284 left, right, top, bottom, +300 the same once more}
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(82486F80, window_move_to_players_part, {
    ppc::FlushModeOff flushModeOff(ctx);
    constexpr uint32_t kQuarter = 0x82033BC0;
    const uint32_t window = ctx.r3.u32;
    GuestFrame frame(ctx, base, 48);
    const uint32_t area = frame.Address(0), inner = frame.Address(8);  // {top, left, bottom, right}, 2 bytes each
    if (Call(ctx, base, triple_value_get, window + 16) != 0)
        return ctx.r3.u32;
    const uint32_t player = Call(ctx, base, screen_get_window, window);
    if (player > 3)
        return player;
    const int32_t players = int32_t(Call(ctx, base, output_user_count_clamped));
    if (players <= 1)
        return uint32_t(players);
    Call(ctx, base, screen_get_all_areas, 0u, 0u, inner, area);
    const int32_t tall = Short(area) - Short(area + 4) - Short(inner) + Short(inner + 4);
    const int32_t wide = Short(area + 2) - Short(area + 6) - Short(inner + 2) + Short(inner + 6);
    const double quarter = LoadFloat(kQuarter);
    double down = Single(Single(double(tall)) * quarter);
    const double aside = Single(Single(double(wide)) * quarter);
    if (int32_t(player) >= players >> 1)
        down = -down;
    double sidewards = LoadFloat(kZero);
    if (players == 3)
        sidewards = player == 1 ? aside : player == 2 ? -aside : sidewards;  // the first one has the whole width
    else if (players == 4)
        sidewards = player % 2 == 0 ? aside : -aside;
    for (const uint32_t edges : { window + 284, window + 300 })
        for (uint32_t i = 0; i < 16; i += 4)
            StoreFloat(edges + i, Single(LoadFloat(edges + i) + (i < 8 ? sidewards : down)));
    return ctx.r3.u32;  // whatever the last function left
})
