// How letters are loaded from the disk when they are first needed, and how lists and texts of the menus are kept up to date. A hook of
// ours is around each of these functions (see replace_behind_hook.h).
//
// They call other functions of the game or change its memory, in the same order as the original.
// H3Native/README.md explains how to read these functions; names are guesses.

#include "cseries/atomics.h"
#include "cseries/four_numbers.h"
#include "game/game_state_layout.h"
#include "objects/call_helpers.h"
#include "replace.h"
#include "replace_behind_hook.h"

#include <algorithm>
#include <bit>
#include <cmath>
#include <cstdint>

H3_GAME_FUNCTION(820846A8, lock_take);
H3_GAME_FUNCTION(82089550, user_interface_shared_globals_get);
H3_GAME_FUNCTION(8208A3C0, ustrncpy);
H3_GAME_FUNCTION(8218EA38, font_lock_release);
H3_GAME_FUNCTION(8219EEE0, async_task_change_priority);
H3_GAME_FUNCTION(8219EFC0, wait_until_done);
H3_GAME_FUNCTION(821AB068, wide_string_to_upper);
H3_GAME_FUNCTION(821ED558, file_work_begin);
H3_GAME_FUNCTION(821F2208, font_block_update);
H3_GAME_FUNCTION(821F2428, font_package_is_valid);
H3_GAME_FUNCTION(82482A48, triple_value_get);
H3_GAME_FUNCTION(82484F88, menu_memory_free);
H3_GAME_FUNCTION(82486668, screen_set_lit_part);
H3_GAME_FUNCTION(82486700, list_go_to_data_line);
H3_GAME_FUNCTION(8248A510, widget_update_inside);
H3_GAME_FUNCTION(8248AC58, widget_update_movements_of_all);
H3_GAME_FUNCTION(8248B098, widget_start_animation);
H3_GAME_FUNCTION(8248B420, widget_describe_drawing);
H3_GAME_FUNCTION(8248B648, widget_find_own_screen);
H3_GAME_FUNCTION(8248B738, widget_find_own_list);
H3_GAME_FUNCTION(8248BC60, widget_remove_child);
H3_GAME_FUNCTION(824E2830, menu_list_get_line);
H3_GAME_FUNCTION(824E28B8, menu_list_has_more_before);
H3_GAME_FUNCTION(824E2958, menu_list_has_more_after);
H3_GAME_FUNCTION(824E2EB8, menu_list_get_entry);
H3_GAME_FUNCTION(824E56C0, text_widget_get_screen_boxes);
H3_GAME_FUNCTION(8258E090, memory_copy);

namespace
{
    using namespace h3::native::objects::call_helpers;
    namespace objects = h3::native::objects;
    namespace tls = h3::native::game::tls;  // the list of each thread: where the parts of the game's state are
    namespace ppc = h3::native::cseries::ppc;
    using namespace h3::native::cseries::atomics;
    using h3::native::Call;
    using h3::native::CallIndirect;
    using h3::native::GuestFrame;
    using objects::Load32;
    using objects::Load8;
    using objects::Single;
    using objects::TlsSlot;
    using h3::native::Four;

    // Where the addresses of some of the game's tables are in the thread's list
    constexpr uint32_t kFontCache = 244;  // the letters that are in memory, or 0 if this thread doesn't use them now

    // Places in the game's memory
    constexpr uint32_t kWhite = 0x8203AC90;  // a color {how much it covers, red, green, blue}
    constexpr uint32_t kUsualColor = 0x8203ACA0;  // the color of a kind that has none of its own
    constexpr uint32_t kFontFileIsOpen = 0x8293DE24;  // (byte) 1: the file is open
    constexpr uint32_t kFontFile = 0x8293DF2D;  // the open file (this number isn't at an address that can be divided by 4)
    constexpr uint32_t kFontHeader = 0x8293DF48;  // where the beginning of the file with letters is in memory, or 0
    // the letters that are in memory {.., +28 the time, counted in steps, +32 eight blocks of the file with letters}
    constexpr uint32_t kLetters = 0x8296E7A0;

    constexpr uint32_t kFontTime = kLetters + 28, kFontBlocks = kLetters + 32;

    // A block of the file with letters. There is room for eight of them
    enum FontBlock : uint32_t
    {
        kWhich = 0,      // which block of the file, or -1
        kSince = 4,      // since when it is this one
        kReadyAt = 8,    // when it was there, or -1
        kLastUse = 12,
        kTask = 16,      // the work of the thread that reads it, or -1
        kBytesRead = 20,
        kIsDone = 24,    // not 0: that work is over
        kState = 28,
        kBlockData = 32,
        kBlockSize = 0x8000, kRoom = kBlockData + kBlockSize
    };
    enum : uint32_t { kNothing = 0, kNoRoom = 1, kIsRead = 2, kIsReady = 3 };  // kState

    // Other threads look at these two numbers, so each is written in one step and after everything before it
    void Announce(uint8_t* base, uint32_t place, uint32_t value)
    {
        Barrier();
        Exchange(base, place, value);
    }
}

// Gives a block of the file with letters. If it isn't in memory, the block that wasn't used for the longest time has to make room, and
// another thread begins to read. Our hook (font_load.cpp) makes this wait for the disk in film tests, so that a message always appears
// in the same step of the game.
//   In:  r3 which: which block of the file
//        r4 bits: 1 wait until it is there, 2 load it if it isn't there
//        r6 placeOut: gets where the block is, or 0
//   Out: r3 = 0 there is none, 1 no room, 2 it is being read, 3 here it is
H3_REPLACE_BEHIND_HOOK_INT(821F1FA8, font_block_get, {
    const uint32_t which = ctx.r3.u32, bits = ctx.r4.u32, placeOut = ctx.r6.u32;
    GuestFrame frame(ctx, base, 80);
    constexpr uint32_t kLock = 37, kWaits = 1, kMayLoad = 2, kBlocks = 8;
    constexpr int32_t kShortTime = 2;
    // Only one thread at a time
    const uint32_t taken = frame.Address(0);
    Store8(taken, 0);
    if (TlsSlot(ctx, tls::kFontCache) == 0)
    {
        Call(ctx, base, lock_take, kLock);
        Store8(taken, 1);
        Store32(kFontCache + Load32(ctx.r13.u32), kLetters);
    }
    const auto Leave = [&](uint32_t state) {
        Call(ctx, base, font_lock_release, taken);
        return state;
    };
    Store32(placeOut, 0);
    const uint32_t header = Load32(kFontHeader);
    if (header == 0 || int32_t(which) < 0 || int32_t(which) >= int32_t(Load32(header + 276)))
        return Leave(kNothing);

    // Is it there? If not, which one could go?
    const uint32_t time = Load32(kFontTime);
    uint32_t block = 0;
    for (uint32_t i = 0; i < kBlocks; ++i)
    {
        const uint32_t entry = kFontBlocks + i * kRoom, has = Load32(entry + kWhich);
        if (has == which)
        {
            block = entry;
            break;
        }
        if ((bits & kMayLoad) == 0)
            continue;
        // Not one that is being read, nor one that has just come: somebody waits for it
        const bool isBusy = Load32(entry + kTask) != kNone;
        bool mayGo = (bits & kWaits) != 0 || has == kNone;
        if (!mayGo && !isBusy)
        {
            const uint32_t readyAt = Load32(entry + kReadyAt);
            mayGo = readyAt == kNone || int32_t(time - readyAt) >= kShortTime;
        }
        if (!mayGo)
            continue;
        if (block == 0 || (!isBusy && Load32(block + kTask) != kNone)
            || int32_t(Load32(entry + kLastUse)) < int32_t(Load32(block + kLastUse)))
            block = entry;
    }
    // All eight are busy, or it must not be loaded
    if (block == 0)
        return Leave(kNoRoom);

    if (Load32(block + kWhich) != which)
    {
        if (Load32(block + kTask) != kNone)
            Call(ctx, base, font_block_update, bits & kWaits, block);
        // Other letters come into this place: forget all of the old ones, also the work that reads them
        Store32(block + kLastUse, 0);
        Store32(block + kWhich, kNone);
        Store32(block + kTask, kNone);
        Announce(base, block + kBytesRead, 0);
        Announce(base, block + kIsDone, 0);
        Store32(block + kState, kNothing);
        Store32(block + kWhich, which);
        const uint32_t now = Load32(kFontTime);
        Store32(block + kReadyAt, kNone);
        Store32(block + kSince, now);
    }
    // Goes on with reading, and notes that it was used just now
    Call(ctx, base, font_block_update, bits & kWaits, block);
    const uint32_t state = Load32(block + kState);
    Store32(block + kLastUse, Load32(kFontTime));
    if (state == kIsReady)
        Store32(placeOut, block + kBlockData);
    return Leave(state);
})

// Goes on with a block of the file with letters: lets another thread read it, and checks it when that is done. Our hook (font_load.cpp)
// can make the disk slower, to test that.
//   In:  r3 waits: (byte) 1: wait until it is there
//        r4 block: see FontBlock
//   Out: r3 is a leftover, which nobody uses
H3_REPLACE_BEHIND_HOOK_INT(821F2208, font_block_update, {
    const uint32_t waits = ctx.r3.u32, block = ctx.r4.u32;
    GuestFrame frame(ctx, base, 64);
    constexpr uint32_t kReadsFile = 7, kInHurry = 9, kUsual = 5, kNumberIsSet = 0x82084F90;  // a function: is this number not 0?
    bool isDone = Load32(block + kIsDone) != 0;
    Barrier();
    const uint32_t which = Load32(block + kWhich);
    uint32_t result = waits;
    if (which == kNone)
        return result;
    // Nobody reads it yet: give the work to the thread for files
    if (Load32(block + kTask) == kNone && !isDone)
    {
        const uint32_t file = Load8(kFontFileIsOpen) != 0 ? Load32(kFontFile) : 0;
        if (file != 0)
        {
            // The first block of the file is its header, so they begin after that
            result = Call(ctx, base, file_work_begin, file, block + kBlockData, kBlockSize, (which + 1) * kBlockSize, kReadsFile,
                True(waits) ? kInHurry : kUsual, block + kBytesRead, block + kIsDone);
            Store32(block + kTask, result);
        }
        if (file != 0 && result != kNone)
            Store32(block + kState, kIsRead);
        else
        {
            Announce(base, block + kIsDone, 1);
            isDone = true;
        }
    }
    if (True(waits))
    {
        result = Load32(block + kTask);
        if (result != kNone)
        {
            Call(ctx, base, async_task_change_priority, result, kInHurry);
            result = Call(ctx, base, wait_until_done, block + kIsDone, kNumberIsSet, 0u, 0u, 0u, 4u);
            isDone = true;
        }
    }
    if (Load32(block + kTask) == kNone || !isDone)
        return result;

    // Was all of it read, and does it look right?
    const uint32_t bytes = Load32(block + kBytesRead);
    Barrier();
    Store32(block + kTask, kNone);
    if (bytes == kBlockSize)
    {
        result = Call(ctx, base, font_package_is_valid, block + kBlockData);
        if (True(result))
        {
            Store32(block + kState, kIsReady);
            Store32(block + kReadyAt, Load32(kFontTime));
            return result;
        }
    }
    Store32(block + kState, kNothing);
    Announce(base, block + kIsDone, 1);
    return result;
})

// Does a list's part of a step of the menus: keeps the chosen line inside the list if that has become shorter, moves the two arrows, and
// takes the list away when it has been closed. Our hook (menu_cursor.cpp) looks afterwards which line the mouse points at.
//   In:  r3 list: {.., +16 what it stands in, .., +288 the arrow back, +292 the arrow on, +296 the chosen line, +300 how it has just
//          moved: 1 and 3 on, 2 and 4 back, .., +317 (byte) 1: it was closed}
//        r4 the time
//   Out: r3 is a leftover, which nobody uses
H3_REPLACE_BEHIND_HOOK_INT(824E1B00, menu_list_update, {
    const uint32_t list = ctx.r3.u32, time = ctx.r4.u32;
    GuestFrame frame(ctx, base, 48);
    constexpr uint32_t kArrowMoves = 20, kArrowIsAtEnd = 21;  // animations
    Call(ctx, base, widget_update_inside, list, time);
    if (const uint32_t lines = Call(ctx, base, menu_list_get_line, list); int32_t(Load32(list + 296)) >= int32_t(lines))
    {
        if (const uint32_t screen = Call(ctx, base, widget_find_own_screen, list); screen != 0)
        {
            const uint32_t last = Call(ctx, base, menu_list_get_entry, list, Call(ctx, base, menu_list_get_line, list) - 1);
            Call(ctx, base, list_go_to_data_line, screen, list, last, 0u, 0u);
        }
    }

    // The arrows move only if there are lines in that direction
    const bool hasMoreBefore = True(Call(ctx, base, menu_list_has_more_before, list)),
        hasMoreAfter = True(Call(ctx, base, menu_list_has_more_after, list));
    const uint32_t back = Load32(list + 288), on = Load32(list + 292);
    if (const uint32_t moved = Load32(list + 300); back != 0 && (moved == 2 || moved == 4))
        Call(ctx, base, widget_start_animation, back, hasMoreBefore ? kArrowMoves : kArrowIsAtEnd, kNone, 0u);
    uint32_t result = on;
    if (const uint32_t moved = Load32(list + 300); on != 0 && (moved == 1 || moved == 3))
        result = Call(ctx, base, widget_start_animation, on, hasMoreAfter ? kArrowMoves : kArrowIsAtEnd, kNone, 0u);

    const uint32_t isClosed = Load8(list + 317);
    Store32(list + 300, 0);
    if (isClosed == 0)
        return result;
    // This one was opened in a line of another list. That goes on now
    constexpr uint32_t kOpenedList = 312, kDelete = 4;
    // Light up the line that had opened this list, then take the list away and free its memory
    const uint32_t outer = Call(ctx, base, widget_find_own_list, list), screen = Call(ctx, base, widget_find_own_screen, outer);
    Call(ctx, base, screen_set_lit_part, screen, Load32(outer + kOpenedList), 0u, 1u);
    Store32(outer + kOpenedList, 0);
    const uint32_t parent = Call(ctx, base, triple_value_get, list + 16);
    Call(ctx, base, widget_remove_child, parent, list);
    CallMethod(ctx, base, list, kDelete, 0u);
    Call(ctx, base, menu_memory_free, list);
    return Call(ctx, base, widget_update_movements_of_all, outer, Load32(outer + 192));
})

// Describes how a text of the menus is to be drawn: where, with which letters, in which color, with which shadow. Our hook
// (menu_cursor.cpp) notes how far the text stands from its place, so that the mouse finds it.
//   In:  r3 widget: the text's widget
//        r4 out: gets the description, see below
//        r5 area: the screen's area
//        r6 color: passed on
//        r7 fourth: passed on
//        r8 fifth: passed on
//        r9 sixth: passed on
//   Out: r3 is a leftover, which nobody uses
H3_REPLACE_BEHIND_HOOK_INT(824E5910, widget_text_describe_drawing, {
    const uint32_t widget = ctx.r3.u32, out = ctx.r4.u32, area = ctx.r5.u32, color = ctx.r6.u32, fourth = ctx.r7.u32, fifth = ctx.r8.u32;
    const uint32_t sixth = ctx.r9.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 128);
    // Functions of the widget's own list
    constexpr uint32_t kGetColor = 52, kGetText = 128, kGetRoom = 132, kGetLetters = 148;
    const auto Own = [&](uint32_t function) { return CallMethod(ctx, base, widget, function); };
    // The description {.., +44 which letters, +48 and +52 how the text stands, +56 which shadow, +60 and +64 colors, +68 and +69 (bytes)
    // bits, +70 (2 bytes) how many tabs, +72 where they are (2 bytes each), +104 to +136 where the text goes, .., +152 the text}
    constexpr uint32_t kTabs = 70, kShownText = 152, kMostTabs = 16, kMostLetters = 1024;
    Call(ctx, base, widget_describe_drawing, widget, out, area, color, fourth, fifth, sixth);

    // The color: the one of its kind, or its own
    constexpr uint32_t kHasColorOfKind = 0x20;
    const uint32_t own = frame.Address(64), shadow = frame.Address(48);
    if ((Load32(widget + 76) & kHasColorOfKind) != 0)
    {
        // Where the colors of the kinds are, or where it is written where they are
        uint32_t from = kUsualColor;
        switch (Load32(widget + 8))
        {
            case 0: from = kWhite; break;
            case 1: from = Load32(0x8274B750); break;
            case 2: from = Load32(0x8274B754); break;
            case 3:
            case 4: from = Load32(0x8274B758); break;
            case 5: from = 0x8203ACF0; break;
            case 6: from = Load32(0x8274B760); break;
            case 7: from = Load32(0x8274B764); break;
            case 8: from = Load32(0x8274B770); break;
            default: break;
        }
        Copy(own, from, 16);
    }
    else
        CallMethod(ctx, base, widget, kGetColor, own);
    // The shadow is black, unless the menus have another color for it
    StoreFloat(shadow, 1);
    for (uint32_t at = 4; at < 16; at += 4)
        StoreFloat(shadow + at, 0);
    if (const uint32_t shared = Call(ctx, base, user_interface_shared_globals_get); shared != 0 && Real(shared + 84) > 0)
        Copy(shadow, shared + 84, 16);
    // {.., +4 bits: 1 capitals only, .., +12 which letters, .., +20 which shadow or 0, .., +32 the tabs, +64 how many}
    constexpr uint32_t kText4 = 4, kFont = 12, kShadow = 20;
    const double shadowCovers = Load32(Own(kGetText) + kShadow) != 0 ? Single(Real(own) * Real(shadow)) : 0;
    Store32(out + 44, Load32(Own(kGetText) + kFont));
    Store32(out + 48, Load32(Own(kGetText) + 24));
    Store32(out + 52, Load32(Own(kGetText) + 28));
    Store32(out + 56, Load32(Own(kGetText) + kShadow));

    // Four fractions become four bytes
    const auto Pack = [&](double covers, uint32_t from) {
        constexpr uint32_t kFull = 0x82000A2C;  // 255
        uint32_t packed = ToWhole(Single(covers * Real(kFull)));
        for (uint32_t at = 4; at < 16; at += 4)
            packed = packed << 8 | ToWhole(Single(Real(from + at) * Real(kFull)));
        return packed;
    };
    Store32(out + 60, Pack(Real(own), own));
    Store32(out + 64, Pack(shadowCovers, shadow));
    Store8(out + 68, Load32(Own(kGetText) + kText4) >> 2 & 1);
    Store8(out + 69, Load32(Own(kGetText) + kText4) >> 1 & 1);
    Store16(out + kTabs, kMostTabs);
    StoreFloat(out + 112, Real(widget + 156));
    const uint32_t text = Own(kGetText), tabs = uint32_t(std::min(int32_t(Load32(text + 64)), int32_t(SignedShort(out + kTabs))));
    Store16(out + kTabs, tabs);
    if (int16_t(tabs) > 0)
        Call(ctx, base, memory_copy, out + kTabs + 2, text + 32, Signed16(tabs) * 2);

    // Where it goes. The last four values don't fit into registers
    Store32(frame.Address(28), out + 116);
    Store32(frame.Address(20), out + 136);
    Store32(frame.Address(12), out + 120);
    Store32(frame.Address(4), out + 104);
    ctx.f1.f64 = Real(widget + 128);
    ctx.f2.f64 = Real(widget + 132);
    ctx.f3.f64 = Real(widget + 136);
    ctx.f4.f64 = Real(widget + 140);
    ctx.f5.f64 = Real(widget + 144);
    Call(ctx, base, text_widget_get_screen_boxes, widget, area, h3::native::Whole{Load64(widget + 168)});

    const uint32_t room = Own(kGetRoom), letters = Own(kGetLetters), shown = out + kShownText;
    Call(ctx, base, ustrncpy, shown, letters, room);
    const uint32_t last = Own(kGetText);
    if ((Load32(last + kText4) & 1) == 0)
        return last;
    Call(ctx, base, wide_string_to_upper, shown, kMostLetters);
    return shown;
})
