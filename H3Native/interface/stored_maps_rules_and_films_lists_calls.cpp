// Functions for menus: storing a picture, drawing texts, figures and lines of the main pages, and the lists with the maps, rules and
// films that are stored or come with the game.
//
// They call other functions of the game or change its memory, in the same order as the original.
// H3Native/README.md explains how to read these functions; names are guesses.

#include "cseries/atomics.h"
#include "cseries/whole_numbers.h"
#include "objects/call_helpers.h"
#include "replace.h"
#include "types/variables_drawing.h"
#include "types/variables_films.h"
#include "types/variables_menus.h"
#include "types/string_names.h"
#include "types/menu_names.h"

#include <bit>
#include <cmath>
#include <cstdint>

namespace alerts = h3::native::alerts;  // the game's own names of messages that are shown for a while
namespace menu = h3::native::menu;  // the game's own names of menus, their parts and texts
namespace names = h3::native::names;  // the game's own names for parts, animations and values

H3_GAME_FUNCTION(82084C68, game_playback_is_active);
H3_GAME_FUNCTION(82086D80, texture_describe_flat);
H3_GAME_FUNCTION(8208A410, ustrlen);
H3_GAME_FUNCTION(8208D430, crt_sort);
H3_GAME_FUNCTION(8219EFC0, wait_until_done);
H3_GAME_FUNCTION(821AD5B0, file_create);
H3_GAME_FUNCTION(821ADBF8, file_open);
H3_GAME_FUNCTION(821AE008, file_close);
H3_GAME_FUNCTION(821AE2D8, file_write);
H3_GAME_FUNCTION(821AEA50, path_make_full);
H3_GAME_FUNCTION(821C2ED0, game_variant_find_in_file);
H3_GAME_FUNCTION(821C3000, map_variant_find_in_file);
H3_GAME_FUNCTION(821E5090, allocation_is_live);
H3_GAME_FUNCTION(821E7BE8, stored_file_open_for_reading);
H3_GAME_FUNCTION(821E7FC0, content_file_begin_writing);
H3_GAME_FUNCTION(821E8578, rules_kind_to_stored_kind);
H3_GAME_FUNCTION(821E9AE0, stored_head_make_long);
H3_GAME_FUNCTION(821E9CA8, stored_file_kind_get_name);
H3_GAME_FUNCTION(821EB020, stored_file_make_name_free);
H3_GAME_FUNCTION(821EB290, stored_file_number_is_known);
H3_GAME_FUNCTION(821ED7A8, file_read_whole_begin);
H3_GAME_FUNCTION(822286F8, shared_list_take_next);
H3_GAME_FUNCTION(82228BA0, stored_map_file_make);
H3_GAME_FUNCTION(82228E68, stored_rules_file_make);
H3_GAME_FUNCTION(82243C38, built_in_rules_get);
H3_GAME_FUNCTION(8227E3B0, film_header_construct);
H3_GAME_FUNCTION(8227F2B0, film_head_get_options);
H3_GAME_FUNCTION(8227F5A0, film_buffers_take);
H3_GAME_FUNCTION(82283F08, content_catalogue_find_by_path);
H3_GAME_FUNCTION(82284458, content_catalogue_remove);
H3_GAME_FUNCTION(82284598, content_file_flush);
H3_GAME_FUNCTION(82284630, content_file_open);
H3_GAME_FUNCTION(822847D0, content_file_let_go);
H3_GAME_FUNCTION(822A5D70, screenshot_to_memory_begin);
H3_GAME_FUNCTION(824470D0, video_mode_get);
H3_GAME_FUNCTION(8247D7A0, user_settings_get_armor);
H3_GAME_FUNCTION(82489948, widget_get_first_controller);
H3_GAME_FUNCTION(8248B098, widget_start_animation);
H3_GAME_FUNCTION(8248B648, widget_find_own_screen);
H3_GAME_FUNCTION(8248B738, widget_find_own_list);
H3_GAME_FUNCTION(82492FA0, text_widget_get_size);
H3_GAME_FUNCTION(82494790, player_message_show);
H3_GAME_FUNCTION(82498698, pause_menu_go_to_page);
H3_GAME_FUNCTION(824E2F58, list_widget_open_inner_list);
H3_GAME_FUNCTION(824E56C0, text_widget_get_screen_boxes);
H3_GAME_FUNCTION(824E80B8, player_figure_set_look);
H3_GAME_FUNCTION(824EB9E0, map_file_entry_make);
H3_GAME_FUNCTION(824EC3B0, map_file_copy);
H3_GAME_FUNCTION(824ECE70, rules_file_entry_make);
H3_GAME_FUNCTION(824ED960, game_file_copy);
H3_GAME_FUNCTION(8258CB80, RtlFreeHeap);
H3_GAME_FUNCTION(8258D720, library_global_get);
H3_GAME_FUNCTION(8258E090, memory_copy);
H3_GAME_FUNCTION(8258E5C0, memory_fill);  // memset
H3_GAME_FUNCTION(8258F528, game_wcscmp);  // wcscmp

namespace
{
    using namespace h3::native::objects::call_helpers;
    using namespace h3::native::cseries::whole_numbers;
    using namespace h3::native::vars;
    namespace objects = h3::native::objects;
    namespace ppc = h3::native::cseries::ppc;
    using namespace h3::native::cseries::atomics;
    using h3::native::Call;
    using h3::native::CallIndirect;
    using h3::native::GuestFrame;
    using objects::Load16;
    using objects::Load32;
    using objects::Load8;
    using objects::Single;

    // Places in the game's memory
    constexpr uint32_t kDataFunctions = 0x82050428;  // the functions of the simplest data for a list
    constexpr uint32_t kMapFileFunctions = 0x820565D8;  // the functions of an entry for a map
    constexpr uint32_t kRulesFileFunctions = 0x820566E4;  // the functions of an entry for rules
    constexpr uint32_t kFileEntryFunctions = 0x82056C64;  // the functions of an entry of any kind
    constexpr uint32_t kWaitFunction = 0x82084F90;  // what is done while something is waited for
    constexpr uint32_t kCompareMaps = 0x824ECCB8;  // the function that compares two maps
    constexpr uint32_t kCompareRules = 0x824EE178;  // the function that compares two entries of rules
    constexpr uint32_t kColor2 = 0x831402BC;  // its second color
    constexpr uint32_t kColor3 = 0x831402C0;  // its third color
    constexpr uint32_t kEmblems = 0x831402C8;  // the emblem of each user
    constexpr uint32_t kServiceTags = 0x831402E0;  // the service tag of each user
    constexpr uint32_t kPictureRoom = 0x8315FB8C;  // its size with room up to the next 4096
    constexpr uint32_t kPictureX = 0x8315FBA6;  // how far the picture is, across
    constexpr uint32_t kPictureY = 0x8315FBA8;  // the same, downwards
    constexpr uint32_t kPictureRow = 0x8315FBAE;  // the bytes of a row
    constexpr uint32_t kPictureFence = 0x8315FBB0;  // shows when the graphics chip is done with it

    // An entry of these lists can stand for a file: {.., +6 (2 bytes) in which folder of the game, +8 its path} on the disc, or one that a user has
    // stored. All of them are read in the background.
    constexpr uint32_t kStoreOfUser = 672, kEntryUser = 400;

    // Waits until a file is read.
    //   workedAt, doneAt: the numbers that the reader sets at the end: 1 if it went well, and that it is done
    bool WaitForFile(PPCContext& ctx, uint8_t* base, uint32_t workedAt, uint32_t doneAt)
    {
        Call(ctx, base, wait_until_done, doneAt, kWaitFunction, 0u);
        const uint32_t worked = Load32(workedAt);
        Barrier();
        return worked == 1;
    }

    // Reads a file from the disc. It goes to +288 of the function's own room on the stack
    bool ReadFromDisc(PPCContext& ctx, uint8_t* base, GuestFrame& frame, uint32_t file, uint32_t size, uint32_t workedAt, uint32_t doneAt)
    {
        const uint32_t path = frame.Address(32);
        Store32(workedAt, 0);
        Store32(doneAt, 0);
        Call(ctx, base, path_make_full, uint32_t(Load16(file + 6)), file + 8, path, 256u);
        if (Call(ctx, base, file_read_whole_begin, path, frame.Address(288), size, 0u, 8u, 0u, workedAt, doneAt) == kNone)
            return false;
        return WaitForFile(ctx, base, workedAt, doneAt);
    }

    // Opens a file that a user has stored. Gives its number there, or kNone
    uint32_t OpenStored(PPCContext& ctx, uint8_t* base, uint32_t store, uint32_t file)
    {
        const uint32_t number = Call(ctx, base, content_catalogue_find_by_path, store, file);
        return number != kNone && True(Call(ctx, base, content_file_open, store, number, 1u)) ? number : kNone;
    }

    // Reads such a file after it was opened
    bool ReadStored(PPCContext& ctx, uint8_t* base, GuestFrame& frame, uint32_t entry, uint32_t number, uint32_t to, uint32_t size)
    {
        const uint32_t doneAt = frame.Address(4), workedAt = frame.Address(8);
        Store32(workedAt, 0);
        Store32(doneAt, 0);
        if (Call(ctx, base, stored_file_open_for_reading, Load32(entry + kEntryUser), number, to, size, workedAt, doneAt) == kNone)
            return false;
        return WaitForFile(ctx, base, workedAt, doneAt);
    }

    // Which of two entries comes first in a list: by their kinds, where they are stored, a number, their dates (the newest first), and at last their
    // names.
    //   numberAt: where the number is in an entry; isReversed: the kind with the higher number comes first
    //   Returns -1 for the first one, 1 for the second one, 0 if both are the same
    uint32_t CompareEntries(PPCContext& ctx, uint8_t* base, GuestFrame& frame, uint32_t first, uint32_t second, uint32_t numberAt, bool isReversed)
    {
        constexpr uint32_t kFirst = kNone, kSecond = 1;
        // What is known about both {.., +336 the date}
        const uint32_t about1 = frame.Address(0), about2 = frame.Address(384);
        CallMethod(ctx, base, first, 24, about1);
        CallMethod(ctx, base, second, 24, about2);
        if (const int32_t kind1 = int32_t(Load32(first + 12)), kind2 = int32_t(Load32(second + 12)); kind1 != kind2)
            return (kind1 < kind2) != isReversed ? kFirst : kSecond;
        // The places, which the original asks for once more for the other direction
        int32_t place1 = int32_t(CallMethod(ctx, base, first, 4)), place2 = int32_t(CallMethod(ctx, base, second, 4));
        if (place1 < place2)
            return kFirst;
        place1 = int32_t(CallMethod(ctx, base, first, 4));
        place2 = int32_t(CallMethod(ctx, base, second, 4));
        if (place1 > place2)
            return kSecond;
        if (const int32_t number1 = int32_t(Load32(first + numberAt)), number2 = int32_t(Load32(second + numberAt)); number1 != number2)
            return number1 < number2 ? kFirst : kSecond;
        if (const uint64_t date1 = Load64(about1 + 336), date2 = Load64(about2 + 336); date1 != date2)
            return date1 > date2 ? kFirst : kSecond;
        const uint32_t name2 = CallMethod(ctx, base, second, 12), name1 = CallMethod(ctx, base, first, 12);
        return Call(ctx, base, game_wcscmp, name1, name2);
    }

    // Takes over the files that were found on the discs meanwhile, and sorts the list. The one of maps and the one of rules are built alike.
    //   list: {.., +272 the entries, entryBytes each}
    //   end: the part behind the entries {how many, +4 the user, +8 (byte) 1 = complete, .., +16 the search {.., +4 how far it is, .., +13944 how
    //     many files were found, +13948 how many of them were taken}}
    //   file, head: room for a file {.., +272 its state, .., +280 its short description} and for its long description
    //   keep(index): makes an entry of the file, and puts it into the list at this place
    //   compare: the function that says which of two entries comes first
    template <typename Keep>
    uint32_t TakeFoundFiles(PPCContext& ctx, uint8_t* base, uint32_t list, uint32_t end, uint32_t entryBytes, uint32_t compare, uint32_t file,
        uint32_t head, const Keep& keep)
    {
        constexpr uint32_t kMostEntries = 151, kIsFine = 1, kIsOver = 3;
        const uint32_t search = end + 16;
        if (Load8(end + 8) != 0)
            return list;
        // The search runs in the background, in a thread of its own
        const auto HasMore = [&] {
            const uint32_t found = Load32(search + 13944);
            Barrier();
            const uint32_t taken = Load32(search + 13948);
            Barrier();
            return int32_t(found) > int32_t(taken);
        };
        while (HasMore() && True(Call(ctx, base, shared_list_take_next, search, file)))
        {
            // Damaged ones are left out, and only as many are taken as there is room for
            const uint32_t index = Load32(end);
            if (Load32(file + 272) != kIsFine || int32_t(index) >= int32_t(kMostEntries))
                continue;
            Call(ctx, base, stored_head_make_long, head, file + 280);
            Store32(end, index + 1);
            keep(index);
        }
        const uint32_t last = Call(ctx, base, crt_sort, list + 272, Load32(end), entryBytes, compare);
        // The list is complete when the search is over (or was never begun), and all that it found is in here
        const auto SearchState = [&] {
            const uint32_t state = Load32(search + 4);
            Barrier();
            return state;
        };
        const bool isSearching = SearchState() != 0 && SearchState() != kIsOver;
        if (!isSearching && !HasMore())
            Store8(end + 8, 1);
        return last;
    }
}

// Prepares taking a picture of the whole screen: takes memory from the films and tells the graphics chip where the picture belongs.
//   In:  r4 width: how wide
//        r5 height: how high
//   Out: r3 = 1 if it was begun
// (name unconfirmed)
H3_REPLACE_INT(824E0A70, screen_picture_prepare, {
    const uint32_t width = ctx.r4.u32, height = ctx.r5.u32;
    GuestFrame frame(ctx, base, 80);
    // Not while another picture is being taken
    if (Load32(kStoredPicture) != 0)
        return 0;
    Store16(kPictureX, 0);
    Store16(kPictureY, 0);
    Store16(kSmallPictureWidth, width);
    Store16(kSmallPictureHeight, height);
    // While a film is seen, its memory is free.
    const uint32_t isActive = Call(ctx, base, game_playback_is_active);
    if (True(isActive))
        return 0;
    const uint32_t buffer = Call(ctx, base, film_buffers_take, kFilmBuffers, 1u);
    Store32(kStoredPicture, buffer);
    if (buffer == 0)
        return 0;
    // How much room does a picture of this size need? Its row, too
    Store32(frame.Address(28), 0);
    Store32(frame.Address(20), 0);
    Store32(frame.Address(12), 0);
    Store32(frame.Address(4), 0);
    const uint32_t widthUp = Signed16(width) + 63;
    const uint32_t heightUp = Signed16(height) + 63;
    // Width and height are made multiples of 64.
    const uint32_t size = Call(ctx, base, texture_describe_flat, widthUp & 0xFFFFFFC0, heightUp & 0xFFFFFFC0, 1u, 4u,
        0x18280086u, 0u, 0u, kNone);
    Store32(kStoredPictureSize, size);
    Store16(kPictureRow, Divide(size, heightUp & 0xFFFFFFC0));
    const uint32_t sizeUp = size + 4095;
    Store32(kPictureRoom, sizeUp & 0xFFFFF000);
    // In the films' memory: first the big picture at a whole 4 KB page, then the small one (600 KB), then the packed one (10 MB)
    const uint32_t storeEntry = Load32(kStoredPicture);
    const uint32_t start = Load32(storeEntry + 8);
    Store32(kStoredPictureStart, start);
    Store32(kSmallPictureRoom, 0x96000);
    Store32(kStoredPictureData, (start + 4095) & 0xFFFFF000);
    const uint32_t startAgain = Load32(storeEntry + 8);
    const uint32_t smallPlace = startAgain + (sizeUp & 0xFFFFF000);
    Store32(kSmallPicture, smallPlace);
    Store32(kPackedPictureRoom, 0xA00000);
    Store32(kPackedPicture, smallPlace + 0x96000);
    Barrier();
    // Not finished yet: the graphics chip sets this mark when it is
    Exchange(base, kPictureFence, 0u);
    // It is drawn twice as large, which makes it smoother
    Call(ctx, base, screenshot_to_memory_begin, (widthUp & 0xFFFFFFC0) << 1, (heightUp & 0xFFFFFFC0) << 1, widthUp & 0xFFFFFFC0,
        heightUp & 0xFFFFFFC0, Load32(kStoredPictureData), Load32(kStoredPictureSize), kPictureFence);
    return 1;
})

// Stores a picture as a file, in the background: makes the file first and writes it the next time.
//   In:  r3 the work: {step, +4 user, +8 name, +12 size, +16 data, +20 the file, +24 its handle, +28 whether it worked}
//   Out: r3 = 1 when it is over
// (name unconfirmed)
H3_REPLACE_INT(824E0D30, picture_store_work, {
    const uint32_t work = ctx.r3.u32;
    GuestFrame frame(ctx, base, 80);
    constexpr uint32_t kStoreSize = 672, kPicture = 13, kPictureContent = 14, kNameSize = 16, kForWriting = 2;
    enum : uint32_t { kMakeFile = 0, kWriteFile = 1 };  // the two steps
    const uint32_t step = Load32(work), store = kStoredFiles + Load32(work + 4) * kStoreSize;
    const auto Handle = [&] { return Load32(Load32(work + 24)); };
    // Finds a name that is free and a place, and makes an empty file there
    const auto MakeFile = [&] {
        if (!True(Call(ctx, base, allocation_is_live, store)))
            return false;
        Call(ctx, base, stored_file_make_name_free, Load32(work + 4), kPicture, Load32(work + 8), kNameSize);
        const uint32_t handleAt = Load32(work + 24), file = Load32(work + 20), kindName = Call(ctx, base, stored_file_kind_get_name, kPicture);
        if (!True(Call(ctx, base, content_file_begin_writing, Load32(work + 4), kPictureContent, Load32(work + 8), kindName, file, handleAt)))
            return false;
        if (Handle() == kNone || !True(Call(ctx, base, content_file_open, store, Handle(), 1u))
            || !True(Call(ctx, base, file_create, Load32(work + 20))))
            return false;
        Call(ctx, base, content_file_flush, store, Handle());
        return True(Call(ctx, base, file_open, Load32(work + 20), kForWriting, frame.Address(0)));
    };
    bool isGood = false, isOver = false;
    if (step == kMakeFile)
    {
        isGood = MakeFile();
        if (isGood)
            Store32(work, kWriteFile);
    }
    else if (step == kWriteFile)
    {
        isGood = isOver = True(Call(ctx, base, file_write, Load32(work + 20), Load32(work + 16), Load32(work + 12)));
        Call(ctx, base, file_close, Load32(work + 20));
    }
    // Something went wrong, or it is over: close it in the console's store. A file that couldn't be written is deleted again
    if (isOver || !isGood)
        if (const uint32_t handle = Handle(); handle != kNone)
        {
            const uint32_t itsStore = kStoredFiles + Load32(work + 4) * kStoreSize;
            if (True(Call(ctx, base, allocation_is_live, itsStore)))
            {
                Call(ctx, base, content_file_let_go, itsStore, handle, 1u);
                if (!isGood)
                    Call(ctx, base, content_catalogue_remove, itsStore, Handle());
            }
        }
    // Tell the one who waits for it how it went
    const uint32_t workedAt = Load32(work + 28);
    Barrier();
    Exchange(base, workedAt, isGood && isOver ? 1u : 0u);
    return isOver || !isGood ? 1 : 0;
})

// Draws a text part of a menu into its place on the screen, or measures it.
//   In:  r3 part: the text part: {.., +128 the place, five numbers, .., +168 its color, .., +224}
//        r4 and r5: only handed on
//   Out: r3 = nothing of use
// (name unconfirmed)
H3_REPLACE_INT(824E62A0, text_part_draw, {
    const uint32_t part = ctx.r3.u32, second = ctx.r4.u32, third = ctx.r5.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 128);
    // Which screen does the text go to? The place on it is counted in the points of a menu
    const uint32_t mode = Call(ctx, base, video_mode_get);
    const uint32_t isWide = Load32(mode + 12);
    Store16(frame.Address(32), 0);
    Store16(frame.Address(34), 0);
    uint32_t screenHeight = 0;
    // A wide screen.
    if (isWide == 0)
    {
        Store16(frame.Address(38), 640);
        screenHeight = 480;
    }
    else
    {
        const uint32_t wideHeight = Load32(kScreenHeight);
        Store16(frame.Address(38), Load32(kScreenWidth));
        screenHeight = wideHeight;
    }
    Store16(frame.Address(36), screenHeight);
    // (These five say where it stands: the four sides, and how large)
    const double scale = Real(part + 144);
    const double bottomBorder = Real(part + 140);
    const double rightBorder = Real(part + 136);
    const uint64_t color = Load64(part + 168);
    const double topBorder = Real(part + 132);
    Store32(frame.Address(28), 0);
    const double leftBorder = Real(part + 128);
    Store32(frame.Address(20), 0);
    Store32(frame.Address(12), frame.Address(64));
    Store32(frame.Address(4), 0);
    ctx.f1.f64 = leftBorder;
    ctx.f2.f64 = topBorder;
    ctx.f3.f64 = rightBorder;
    ctx.f4.f64 = bottomBorder;
    ctx.f5.f64 = scale;
    // Where the part stands on the screen. Nothing is drawn if it has no size.
    Call(ctx, base, text_widget_get_screen_boxes, part, frame.Address(32), h3::native::Whole{color});
    const double bottom = Real(frame.Address(76));
    const double top = Real(frame.Address(72));
    const double nothing = Real(kZero);
    // Only if it has a height and a width.
    if (!(Single(bottom - top) > nothing))
        return 0;
    const double right = Real(frame.Address(68));
    const double left = Real(frame.Address(64));
    if (!(Single(right - left) > nothing))
        return 0;
    // Whole points: the part's box on the screen
    Store64(frame.Address(32), uint64_t(int64_t(int32_t(ToWhole(top)))));
    Store64(frame.Address(40), uint64_t(int64_t(int32_t(ToWhole(left)))));
    Store64(frame.Address(48), uint64_t(int64_t(int32_t(ToWhole(bottom)))));
    Store64(frame.Address(56), uint64_t(int64_t(int32_t(ToWhole(right)))));
    const uint32_t functions = Load32(part);
    Store64(frame.Address(64), uint64_t(int64_t(int32_t(Load32(part + 224)))));
    const uint32_t getText = Load32(functions + 128);
    Store16(frame.Address(32), uint32_t(uint16_t(ToWhole(top))));
    Store16(frame.Address(34), uint32_t(uint16_t(ToWhole(left))));
    Store16(frame.Address(36), uint32_t(uint16_t(ToWhole(bottom))));
    Store16(frame.Address(38), uint32_t(uint16_t(ToWhole(right))));
    // What does the part say? How long is it?
    const uint32_t text = CallIndirect(ctx, base, getText, part);
    const uint32_t letters = CallMethod(ctx, base, text, 8);
    const uint32_t length = Call(ctx, base, ustrlen, letters);
    Store32(frame.Address(4), third);
    return Call(ctx, base, text_widget_get_size, text, second, 0u, frame.Address(32), 0u, 0u, Signed16(length), frame.Address(64));
})

// Tells whether a line of a list can be lit.
//   In:  r3 the line
//   Out: r3 = 1 if it can
// (name unconfirmed)
H3_REPLACE_INT(824E7A90, list_line_can_be_lit, {
    const uint32_t line = ctx.r3.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 16);
    const uint32_t screen = Call(ctx, base, widget_find_own_list, line);
    // Not while the whole page can't be used
    if (screen != 0 && ((Load32(screen + 200) >> 7) & 1) != 0)
        return 0;
    // Bit 16: always
    if (uint64_t(uint32_t(Load64(line + 72)) & 0x10) != 0)
        return 1;
    // Otherwise only if there is something in this line
    const uint32_t dataLine = CallMethod(ctx, base, line, 20);
    return (dataLine != kNone ? 1u : 0u);
})

// Shows a player figure with the armor, the colors, the emblem and the tag of the user of the page.
//   In:  r3 the figure
//   Out: r3 = nothing of use
// (name unconfirmed)
H3_REPLACE_INT(824E7F98, player_figure_show_user, {
    const uint32_t figure = ctx.r3.u32;
    constexpr uint32_t kUserSize = 2512, kSpecies = 2, kArmorParts = 4, kLetters = 4;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 80);
    // The user whose figure it is
    const uint32_t page = Call(ctx, base, widget_find_own_screen, figure);
    if (page == 0)
        return 0;
    const uint32_t controller = Call(ctx, base, widget_get_first_controller, page);
    if (controller > 3)
        return controller;
    // How the user looks {.., +1 three colors, +4 a Spartan or an Elite, .., +6 the emblem, +14 the armor of both, 4 parts each, +22 the tag}
    const uint32_t user = controller * kUserSize, looks = frame.Address(0);
    SetToZero(looks, 30);
    Store8(looks + 1, Load32(kUserColor + user));
    Store8(looks + 2, Load32(kColor2 + user));
    Store8(looks + 3, Load32(kColor3 + user));
    const uint32_t species = Load32(kUserSpecies + user);
    Store8(looks + 4, species < kSpecies ? species : 0);
    Store64(looks + 6, Load64(kEmblems + user));
    for (uint32_t i = 0; i < kSpecies * kArmorParts; ++i)
        Store8(looks + 14 + i, Call(ctx, base, user_settings_get_armor, user + kUserSettingsKept, i / kArmorParts, i % kArmorParts));
    // The letters on the armor. (There is room for four with the 0 behind them, so the fourth is cut off)
    for (uint32_t i = 0; i < kLetters; ++i)
    {
        const uint32_t letter = Load16(kServiceTags + user + i * 2);
        Store16(looks + 22 + i * 2, letter);
        if (letter == 0)
            break;
    }
    Store16(looks + 28, 0);
    return Call(ctx, base, player_figure_set_look, figure, looks, kNone);
})

// Does what the chosen line of a main page says: goes to another page, opens a list inside, or tells why it isn't possible.
//   In:  r3 screenHandle: the page
//        r4 the event: {.., +16 the user}
//        r5 listName: the name of the list
//        r6 listPart: the list
//        r7 data: its data
//   Out: r3 = 1 if something was done
// (name unconfirmed)
H3_REPLACE_INT(824E8C08, main_page_press_line, {
    const uint32_t screenHandle = ctx.r3.u32, event = ctx.r4.u32, listName = ctx.r5.u32, listPart = ctx.r6.u32, data = ctx.r7.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 80);
    constexpr uint32_t kGetLine = 20, kIsActive = 28, kGetNumber = 52;  // functions of a list and of its data
    if (listName != menu::kSidebar)
        return 0;
    // What does the line stand for?
    const uint32_t numberAt = frame.Address(0), nameAt = frame.Address(4);
    Store32(nameAt, kNone);
    const uint32_t line = CallMethod(ctx, base, listPart, kGetLine);
    if (!True(CallMethod(ctx, base, data, kGetNumber, line, names::kName, nameAt)))
        return 0;
    // Every line can have three things in the designers' list: a page to go to ("target"), a list to open ("spinner"), a message ("alert")
    Store32(numberAt, kNone);
    const auto Has = [&](uint32_t what) {
        return True(CallMethod(ctx, base, data, kGetNumber, line, what, numberAt)) && Load32(numberAt) != kNone && Load32(numberAt) != 0;
    };
    const auto CanBeUsed = [&] { return True(CallMethod(ctx, base, listPart, kIsActive)); };
    if (Has(menu::kTarget))
    {
        if (const uint32_t own = Call(ctx, base, widget_find_own_screen, screenHandle); own != 0)
        {
            ctx.f1.f64 = Real(screenHandle + 6908);
            ctx.f2.f64 = Real(screenHandle + 6912);
            Call(ctx, base, pause_menu_go_to_page, own, Load32(numberAt), 0u, 5u, kNone);
            Call(ctx, base, widget_start_animation, listPart, 30u, kNone, 1u);
        }
        return 1;
    }
    if (Has(menu::kSpinner) && CanBeUsed())
    {
        // Open the list beside the line
        const uint32_t innerList = Load32(numberAt), own = Call(ctx, base, widget_find_own_list, listPart);
        Call(ctx, base, list_widget_open_inner_list, own, innerList, kNone, 0u);
        return 1;
    }
    if (Has(menu::kAlert) && CanBeUsed())
    {
        // The message tells why it isn't possible
        Call(ctx, base, player_message_show, kPlayerMessages, Load32(numberAt), 0u, 0u, Load32(event + 16), 0u, 1u);
        return 1;
    }
    return 0;
})

// Makes an entry for a map: what is known about it, and where its file is.
//   In:  r3 entry: where to make it, 680 bytes
//        r4 head: what is known about the map, 376 bytes
//        r5 place: 0 with the game, 1 stored, 2 on a disc
//        r6 user: whose
//        r7 file: its file; may be 0
//        r8 number: its number among those of the game
//        r10 isDamaged: 1 = something is wrong with it
//   Out: r3 = the entry
// (name unconfirmed)
H3_REPLACE_INT(824EB9E0, map_file_entry_make, {
    const uint32_t entry = ctx.r3.u32, head = ctx.r4.u32, place = ctx.r5.u32, user = ctx.r6.u32, file = ctx.r7.u32, number = ctx.r8.u32;
    const uint32_t isDamaged = ctx.r10.u32;
    const uint32_t home = ctx.r1.u32;  // the caller's part of the stack, where a function can keep its arguments
    GuestFrame frame(ctx, base, 64);
    Store8(entry + 21, isDamaged);
    // Kind 2: a map. First everything that all kinds of entries have
    Store32(entry + 8, 2);
    const uint32_t isNew = Load8(home + 87);
    Store32(entry + 16, place);
    Store32(entry, kFileEntryFunctions);
    Store32(entry + 12, kNone);
    Store8(entry + 20, 1);
    Store8(entry + 22, isNew);
    const uint32_t headAt = entry + 24;
    Call(ctx, base, memory_fill, headAt, 0u, 376u);
    Call(ctx, base, memory_copy, headAt, head, 376u);
    Store32(entry + 400, user);
    // From here on what only a map has: which functions belong to it, and its file
    Store32(entry, kMapFileFunctions);
    const uint32_t fileAt = entry + 404;
    Call(ctx, base, memory_fill, fileAt, 0u, 272u);
    Store32(entry + 676, number);
    if (file != 0)
    {
        Call(ctx, base, memory_copy, fileAt, file, 264u);
        return entry;
    }
    Call(ctx, base, memory_fill, fileAt, 0u, 272u);
    return entry;
})

// Loads the map of an entry.
//   In:  r3 the entry: {.., +400 the user, +404 the file, .., +410, +412 the path}
//        r4 mapAt: where to put the map
//   Out: r3 = 1 if it worked
// (name unconfirmed)
H3_REPLACE_INT(824EBAC0, map_file_entry_load, {
    const uint32_t entry = ctx.r3.u32, mapAt = ctx.r4.u32;
    enum { kStored = 1, kOnDisc = 2 };
    constexpr uint32_t kFileSize = 57840;
    GuestFrame frame(ctx, base, 116016);
    const uint32_t file = entry + 404, isFound = frame.Address(0), place = CallMethod(ctx, base, entry, 4);
    // The file has several parts; the map is one of them
    const auto TakeMap = [&](uint32_t whole) {
        Store8(isFound, 0);
        return True(Call(ctx, base, map_variant_find_in_file, whole, mapAt, isFound)) ? 1u : 0u;
    };
    if (place == kOnDisc)
    {
        const uint32_t whole = frame.Address(288);
        Call(ctx, base, stored_map_file_make, whole);
        return ReadFromDisc(ctx, base, frame, file, kFileSize, frame.Address(16), frame.Address(12)) ? TakeMap(whole) : 0;
    }
    if (place != kStored)
        return 0;
    // A stored one: the file is only open for as long as it is read
    const uint32_t store = kStoredFiles + Load32(entry + kEntryUser) * kStoreOfUser, number = OpenStored(ctx, base, store, file),
        whole = frame.Address(58128);
    if (number == kNone)
        return 0;
    Call(ctx, base, stored_map_file_make, whole);
    const uint32_t isLoaded = ReadStored(ctx, base, frame, entry, number, whole, kFileSize) ? TakeMap(whole) : 0;
    Call(ctx, base, content_file_let_go, store, number, 1u);
    return isLoaded;
})

// Stops reading the list of maps, and takes it apart.
//   In:  r3 the list: {.., +0x1CC44 the work, +0x1CC48 1 = stop}
//        r4 options: bit 0 = give the memory back
//   Out: r3 = the list
// (name unconfirmed)
H3_REPLACE_INT(824EC1A8, map_file_list_delete, {
    const uint32_t list = ctx.r3.u32, options = ctx.r4.u32;
    GuestFrame frame(ctx, base, 32);
    Barrier();
    // Tell the work in the background to stop, and wait for it
    Exchange(base, list + 0x1CC48, 1u);
    Call(ctx, base, wait_until_done, list + 0x1CC44, kWaitFunction, 1u);
    Store32(list, kDataFunctions);
    if ((options & 1) != 0)
    {
        const uint32_t heap = Call(ctx, base, library_global_get);
        Call(ctx, base, RtlFreeHeap, heap, 0u, list);
    }
    return list;
})

// Stops reading the list of maps, and waits until that is done.
//   In:  r3 the list: {.., +0x1CC44 the work, +0x1CC48 1 = stop}
//   Out: r3 = nothing of use
// (name unconfirmed)
H3_REPLACE_INT(824EC448, map_file_list_stop, {
    const uint32_t list = ctx.r3.u32;
    Barrier();
    Exchange(base, list + 0x1CC48, 1u);
    return Call(ctx, base, wait_until_done, list + 0x1CC44, kWaitFunction, 1u);
})

// Gives a number about a line of the list of maps: whether it can be deleted, is new, or is damaged.
//   In:  r3 the list: {.., +272 the entries, 680 bytes each, .., +102952 how many, +102956 the user}
//        r4 line: which line
//        r5 name: which number
//        r6 numberAt: where to put it
//   Out: r3 = 1 if there is one
// (name unconfirmed)
H3_REPLACE_INT(824EC5E8, map_file_list_get_number, {
    const uint32_t list = ctx.r3.u32, line = ctx.r4.u32, name = ctx.r5.u32, numberAt = ctx.r6.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 416);
    constexpr uint32_t kEntries = 272, kEntrySize = 680, kCount = 102952, kUser = 102956;  // in the list
    constexpr uint32_t kWhere = 4, kGetHead = 24, kIsDamaged = 32, kIsNew = 36;            // functions of an entry
    constexpr uint32_t kMapNumber = 376, kStoredHere = 2;
    Store32(numberAt, kNone);
    if (int32_t(line) < 0 || int32_t(line) >= int32_t(Load32(list + kCount)))
        return 0;
    const uint32_t entry = list + kEntries + line * kEntrySize;
    const auto Ask = [&](uint32_t function) { return CallMethod(ctx, base, entry, function); };
    // A line of the page is seen when its number is 0 or more: 0 is "yes" for some of them, -1 "no"
    switch (name)
    {
    case menu::kMapId:
        Store32(numberAt, Load32(entry + kMapNumber));
        return 1;
    case names::kLocked:
        // Those that come with the game can't be changed
        Store32(numberAt, Ask(kWhere) != 0 ? kNone : 0);
        return 1;
    case menu::kCorruptFile:
        Store32(numberAt, True(Ask(kIsDamaged)) ? 0 : kNone);
        return 1;
    case menu::kNew:
        Store32(numberAt, True(Ask(kIsNew)) ? 0 : kNone);
        return 1;
    case menu::kItemSaved:
        // A map of the file share: is it stored here, too?
        if (Ask(kWhere) == kStoredHere)
        {
            const uint32_t head = CallMethod(ctx, base, entry, kGetHead, frame.Address(0));
            const uint32_t isKnown = Call(ctx, base, stored_file_number_is_known, Load32(list + kUser), h3::native::Whole{Load64(head)});
            Store32(numberAt, uint32_t(uint8_t(isKnown)));
        }
        else
            Store32(numberAt, 1);
        return 1;
    default:
        return 0;
    }
})

// Takes over the maps that were found on the discs meanwhile, at most 151, and sorts the list.
//   In:  r3 the list: {.., +272 the entries, .., +102952 how many, +102956 the user, +102960 1 = complete, .., +102972 how far the
//          search is, .., +116912, +116916}
//   Out: r3 = nothing of use
// (name unconfirmed)
H3_REPLACE_INT(824EC978, map_file_list_take_found, {
    const uint32_t list = ctx.r3.u32, end = list + 102952;
    constexpr uint32_t kEntryBytes = 680, kOnDisc = 2;
    GuestFrame frame(ctx, base, 1696);
    const uint32_t file = frame.Address(16), head = frame.Address(560), entry = frame.Address(944);
    return TakeFoundFiles(ctx, base, list, end, kEntryBytes, kCompareMaps, file, head, [&](uint32_t index) {
        Store8(frame.Address(7), 0);  // (the ninth argument: 0)
        Call(ctx, base, map_file_copy, list + 272 + index * kEntryBytes,
            Call(ctx, base, map_file_entry_make, entry, head, kOnDisc, Load32(end + 4), file, 0u, 0u, 0u));
    });
})

// Compares two maps for sorting: by kind, by place, by number, the newest first, and then by name.
//   In:  r3 first: the first entry
//        r4 second: the second entry
//   Out: r3 = 1, 0 or -1
// (name unconfirmed)
H3_REPLACE_INT(824ECCB8, map_file_entries_compare, {
    const uint32_t first = ctx.r3.u32, second = ctx.r4.u32;
    GuestFrame frame(ctx, base, 800);
    return CompareEntries(ctx, base, frame, first, second, 676, false);
})

// Makes an entry for rules: what is known about them, and where their file is.
//   In:  r3 entry: where to make it, 688 bytes
//        r4 head: what is known about the rules, 376 bytes
//        r5 place: 0 with the game, 1 stored, 2 on a disc
//        r6 user: whose
//        r7 file: its file; may be 0
//        r8 ownNumber: its number among those that are built in
//        r9 number: its number in the list
//        r10 isDamaged: 1 = something is wrong with it
//   Out: r3 = the entry
// (name unconfirmed)
H3_REPLACE_INT(824ECE70, rules_file_entry_make, {
    const uint32_t entry = ctx.r3.u32, head = ctx.r4.u32, place = ctx.r5.u32, user = ctx.r6.u32, file = ctx.r7.u32, ownNumber = ctx.r8.u32;
    const uint32_t number = ctx.r9.u32, isDamaged = ctx.r10.u32;
    const uint32_t home = ctx.r1.u32;  // the caller's part of the stack, where a function can keep its arguments
    GuestFrame frame(ctx, base, 64);
    Store8(entry + 21, isDamaged);
    // Kind 3: rules. First everything that all kinds of entries have
    Store32(entry + 8, 3);
    const uint32_t isNew = Load8(home + 87);
    Store32(entry + 16, place);
    Store32(entry, kFileEntryFunctions);
    Store32(entry + 12, kNone);
    Store8(entry + 20, 1);
    Store8(entry + 22, isNew);
    const uint32_t headAt = entry + 24;
    Call(ctx, base, memory_fill, headAt, 0u, 376u);
    Call(ctx, base, memory_copy, headAt, head, 376u);
    Store32(entry + 400, user);
    Store32(entry + 404, ownNumber);
    // From here on what only rules have: which functions belong to them, and their file
    Store32(entry, kRulesFileFunctions);
    const uint32_t fileAt = entry + 408;
    Call(ctx, base, memory_fill, fileAt, 0u, 272u);
    Store32(entry + 680, number);
    if (file != 0)
        Call(ctx, base, memory_copy, fileAt, file, 264u);
    return entry;
})

// Loads the rules of an entry.
//   In:  r3 the entry: {.., +380 the kind, .., +400 the user, +404 the number, +408 the file, .., +414, +416 the path}
//        r4 rulesAt: where to put the rules
//   Out: r3 = 1 if it worked
// (name unconfirmed)
H3_REPLACE_INT(824ECF40, rules_file_entry_load, {
    const uint32_t entry = ctx.r3.u32, rulesAt = ctx.r4.u32;
    enum { kBuiltIn = 0, kStored = 1 };  // any other: on the disc
    constexpr uint32_t kFileSize = 956;
    GuestFrame frame(ctx, base, 2256);
    const uint32_t file = entry + 408, isFound = frame.Address(0), place = CallMethod(ctx, base, entry, 4);
    if (place == kBuiltIn)
        return Call(ctx, base, built_in_rules_get, Load32(entry + 380), Load32(entry + 404), rulesAt);
    // The file has several parts; the rules are one of them
    const auto TakeRules = [&](uint32_t whole) {
        Store8(isFound, 0);
        return True(Call(ctx, base, game_variant_find_in_file, whole, rulesAt, isFound)) ? 1u : 0u;
    };
    if (place != kStored)
    {
        const uint32_t whole = frame.Address(288);
        Call(ctx, base, stored_rules_file_make, whole);
        return ReadFromDisc(ctx, base, frame, file, kFileSize, frame.Address(16), frame.Address(12)) ? TakeRules(whole) : 0;
    }
    // A stored one: the console's store has its own numbers for the kinds of matches
    if (Call(ctx, base, rules_kind_to_stored_kind, Load32(entry + 380)) == kNone)
        return 0;
    // The file is only open for as long as it is read
    const uint32_t store = kStoredFiles + Load32(entry + kEntryUser) * kStoreOfUser, number = OpenStored(ctx, base, store, file),
        whole = frame.Address(1248);
    if (number == kNone)
        return 0;
    Call(ctx, base, stored_rules_file_make, whole);
    uint32_t isLoaded = 0;
    if (ReadStored(ctx, base, frame, entry, number, whole, kFileSize))
    {
        isLoaded = TakeRules(whole);
        // The rules can't be used: say so
        if (isLoaded == 0 || Load8(isFound) == 0)
            Call(ctx, base, player_message_show, kPlayerMessages, alerts::kPregameSelectedGameVariantInvalid, 0u, 0u, Load32(entry + kEntryUser), 0u,
                1u);
    }
    Call(ctx, base, content_file_let_go, store, number, 1u);
    return isLoaded;
})

// Stops reading the list of rules, and takes it apart.
//   In:  r3 the list: {.., +0x1D0FC the work, +0x1D100 1 = stop}
//        r4 options: bit 0 = give the memory back
//   Out: r3 = the list
// (name unconfirmed)
H3_REPLACE_INT(824ED720, rules_file_list_delete, {
    const uint32_t list = ctx.r3.u32, options = ctx.r4.u32;
    GuestFrame frame(ctx, base, 32);
    Barrier();
    // Tell the work in the background to stop, and wait for it
    Exchange(base, list + 0x1D100, 1u);
    Call(ctx, base, wait_until_done, list + 0x1D0FC, kWaitFunction, 1u);
    Store32(list, kDataFunctions);
    if ((options & 1) != 0)
    {
        const uint32_t heap = Call(ctx, base, library_global_get);
        Call(ctx, base, RtlFreeHeap, heap, 0u, list);
    }
    return list;
})

// Stops reading the list of rules, and waits until that is done.
//   In:  r3 the list: {.., +0x1D0FC the work, +0x1D100 1 = stop}
//   Out: r3 = nothing of use
// (name unconfirmed)
H3_REPLACE_INT(824EDA00, rules_file_list_stop, {
    const uint32_t list = ctx.r3.u32;
    Barrier();
    Exchange(base, list + 0x1D100, 1u);
    return Call(ctx, base, wait_until_done, list + 0x1D0FC, kWaitFunction, 1u);
})

// Gives a number about a line of the list of rules: its kind, whether it can be deleted, is new, or is damaged.
//   In:  r3 the list: {.., +272 the entries, 688 bytes each, .., +104160 how many, +104164 the user}
//        r4 line: which line
//        r5 name: which number
//        r6 numberAt: where to put it
//   Out: r3 = 1 if there is one
// (name unconfirmed)
H3_REPLACE_INT(824EDA68, rules_file_list_get_number, {
    const uint32_t list = ctx.r3.u32, line = ctx.r4.u32, name = ctx.r5.u32, numberAt = ctx.r6.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 416);
    constexpr uint32_t kEntries = 272, kEntrySize = 688, kKindOfMatch = 380;
    // Functions of an entry: where it comes from {0 the game itself, .., 2 a file of a user}, its head, and two questions
    constexpr uint32_t kGetPlace = 4, kGetHead = 24, kIsDamaged = 32, kIsNew = 36, kFromFile = 2;
    Store32(numberAt, kNone);
    if (int32_t(line) < 0 || int32_t(line) >= int32_t(Load32(list + 104160)))
        return 0;
    const uint32_t entry = list + kEntries + line * kEntrySize;
    // Yes is 0 here and no is -1, as the lists of the menu want it
    const auto TellYesOrNo = [&](bool isYes) { Store32(numberAt, isYes ? 0 : kNone); };
    switch (name)
    {
    case names::kCategory:
    case menu::kImageIndex:  // there is one picture for each kind of match
        Store32(numberAt, Load32(entry + kKindOfMatch));
        return 1;
    case names::kLocked:  // the ones that come with the game can't be changed
        TellYesOrNo(CallMethod(ctx, base, entry, kGetPlace) == 0);
        return 1;
    case menu::kCorruptFile:
        TellYesOrNo(True(CallMethod(ctx, base, entry, kIsDamaged)));
        return 1;
    case menu::kNew:
        TellYesOrNo(True(CallMethod(ctx, base, entry, kIsNew)));
        return 1;
    case menu::kItemSaved:
        // Is it one that the game knows? Only a file has to be asked
        if (CallMethod(ctx, base, entry, kGetPlace) == kFromFile)
        {
            const uint32_t head = CallMethod(ctx, base, entry, kGetHead, frame.Address(0));
            Store32(numberAt, Call(ctx, base, stored_file_number_is_known, Load32(list + 104164), h3::native::Whole{ Load64(head) }) & 0xFF);
        }
        else
            Store32(numberAt, 1);
        return 1;
    default:
        return 0;
    }
})

// Takes over the rules that were found on the discs meanwhile, at most 151, and sorts the list.
//   In:  r3 the list: {.., +272 the entries, .., +104160 how many, +104164 the user, +104168 1 = complete, .., +104180 how far the
//          search is, .., +118120, +118124}
//   Out: r3 = nothing of use
// (name unconfirmed)
H3_REPLACE_INT(824EDE00, rules_file_list_take_found, {
    const uint32_t list = ctx.r3.u32, end = list + 104160;
    constexpr uint32_t kEntryBytes = 688, kOnDisc = 2;
    GuestFrame frame(ctx, base, 1712);
    const uint32_t file = frame.Address(16), head = frame.Address(560), entry = frame.Address(944);
    return TakeFoundFiles(ctx, base, list, end, kEntryBytes, kCompareRules, file, head, [&](uint32_t index) {
        Store8(frame.Address(7), 0);  // (the ninth argument: 0)
        Call(ctx, base, game_file_copy, list + 272 + index * kEntryBytes,
            Call(ctx, base, rules_file_entry_make, entry, head, kOnDisc, Load32(end + 4), file, index + 1, 0u, 0u));
    });
})

// Compares two entries of rules for sorting: by kind, by place, by number, the newest first, and then by name.
//   In:  r3 first: the first entry
//        r4 second: the second entry
//   Out: r3 = 1, 0 or -1
// (name unconfirmed)
H3_REPLACE_INT(824EE178, rules_file_entries_compare, {
    const uint32_t first = ctx.r3.u32, second = ctx.r4.u32;
    GuestFrame frame(ctx, base, 800);
    return CompareEntries(ctx, base, frame, first, second, 680, true);
})

// Loads the head of the film of an entry, with all that a session needs for showing it.
//   In:  r3 the entry: {.., +400 the user, +404 the file, .., +410, +412 the path}
//        r4 kindAt: where to put its kind
//        r5 gameAt: where to put the description of the game
//        r6 fourthAt: where to put something more
//   Out: r3 = 1 if it worked
// (name unconfirmed)
H3_REPLACE_INT(824EE3F0, film_file_entry_load, {
    const uint32_t entry = ctx.r3.u32, kindAt = ctx.r4.u32, gameAt = ctx.r5.u32, fourthAt = ctx.r6.u32;
    constexpr uint32_t kStored = 1, kHeadSize = 0x10000;  // any other place: on the disc. Only the first 64 KB of a film are read
    GuestFrame frame(ctx, base, 65888);
    const uint32_t file = entry + 404, head = frame.Address(288), isKnown = frame.Address(0);
    Call(ctx, base, film_header_construct, head);
    // What must a session know to show this film?
    const auto TakeOptions = [&] {
        Store8(isKnown, 0);
        return True(Call(ctx, base, film_head_get_options, head, kindAt, gameAt, fourthAt, isKnown)) ? 1u : 0u;
    };
    if (const uint32_t place = CallMethod(ctx, base, entry, 4); place != kStored)
        return ReadFromDisc(ctx, base, frame, file, kHeadSize, frame.Address(12), frame.Address(16)) ? TakeOptions() : 0;
    // A stored one: the file is only open for as long as it is read
    const uint32_t store = kStoredFiles + Load32(entry + kEntryUser) * kStoreOfUser, number = OpenStored(ctx, base, store, file);
    if (number == kNone)
        return 0;
    const uint32_t isLoaded = ReadStored(ctx, base, frame, entry, number, head, kHeadSize) ? TakeOptions() : 0;
    Call(ctx, base, content_file_let_go, store, number, 1u);
    return isLoaded;
})

// Stops reading the list of films, and takes it apart.
//   In:  r3 the list: {.., +0x1D5B4 the work, +0x1D5B8 1 = stop}
//        r4 options: bit 0 = give the memory back
//   Out: r3 = the list
// (name unconfirmed)
H3_REPLACE_INT(824EEAB8, film_file_list_delete, {
    const uint32_t list = ctx.r3.u32, options = ctx.r4.u32;
    GuestFrame frame(ctx, base, 32);
    Barrier();
    // Tell the work in the background to stop, and wait for it
    Exchange(base, list + 0x1D5B8, 1u);
    Call(ctx, base, wait_until_done, list + 0x1D5B4, kWaitFunction, 1u);
    Store32(list, kDataFunctions);
    if ((options & 1) != 0)
    {
        const uint32_t heap = Call(ctx, base, library_global_get);
        Call(ctx, base, RtlFreeHeap, heap, 0u, list);
    }
    return list;
})

// Stops reading the list of films, and waits until that is done.
//   In:  r3 the list: {.., +0x1D5B4 the work, +0x1D5B8 1 = stop}
//   Out: r3 = nothing of use
// (name unconfirmed)
H3_REPLACE_INT(824EEBB0, film_file_list_stop, {
    const uint32_t list = ctx.r3.u32;
    Barrier();
    Exchange(base, list + 0x1D5B8, 1u);
    return Call(ctx, base, wait_until_done, list + 0x1D5B4, kWaitFunction, 1u);
})

// Gives a number about a line of the list of films: its kind, whether it can be deleted, is new, or is damaged.
//   In:  r3 the list: {.., +272 the entries, 696 bytes each, .., +105368 how many, .., +105376 the user}
//        r4 line: which line
//        r5 name: which number
//        r6 numberAt: where to put it
//   Out: r3 = 1 if there is one
// (name unconfirmed)
H3_REPLACE_INT(824EED78, film_file_list_get_number, {
    const uint32_t list = ctx.r3.u32, line = ctx.r4.u32, name = ctx.r5.u32, numberAt = ctx.r6.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 416);
    constexpr uint32_t kEntries = 272, kEntrySize = 696, kCount = 105368, kUser = 105376;  // in the list
    constexpr uint32_t kWhere = 4, kGetHead = 24, kIsDamaged = 32, kIsNew = 36;            // functions of an entry
    constexpr uint32_t kMission = 372, kMapNumber = 376, kKindOfGame = 380, kStoredHere = 2;
    constexpr uint32_t kKindOfFile = 312, kFilm = 11, kClip = 12;  // in the head of a file
    Store32(numberAt, kNone);
    if (int32_t(line) < 0 || int32_t(line) >= int32_t(Load32(list + kCount)))
        return 0;
    const uint32_t entry = list + kEntries + line * kEntrySize;
    const auto Ask = [&](uint32_t function) { return CallMethod(ctx, base, entry, function); };
    const auto KindOfFile = [&] { return Load32(CallMethod(ctx, base, entry, kGetHead, frame.Address(0)) + kKindOfFile); };
    // A line of the page is seen when its number is 0 or more: 0 is "yes" for some of them, -1 "no"
    switch (name)
    {
    case menu::kGameEngineIndex:
        // A mission of the campaign has no kind of game
        Store32(numberAt, Load32(entry + kMission) == kNone ? Load32(entry + kKindOfGame) : kNone);
        return 1;
    case menu::kMapId:
        Store32(numberAt, Load32(entry + kMapNumber));
        return 1;
    case names::kLocked:
        // Those that come with the game can't be changed
        Store32(numberAt, Ask(kWhere) != 0 ? kNone : 0);
        return 1;
    case menu::kCorruptFile:
        Store32(numberAt, True(Ask(kIsDamaged)) ? 0 : kNone);
        return 1;
    case menu::kNew:
        Store32(numberAt, True(Ask(kIsNew)) ? 0 : kNone);
        return 1;
    case menu::kItemSaved:
        // A film of the file share: is it stored here, too?
        if (Ask(kWhere) == kStoredHere)
        {
            const uint32_t head = CallMethod(ctx, base, entry, kGetHead, frame.Address(0));
            const uint32_t isKnown = Call(ctx, base, stored_file_number_is_known, Load32(list + kUser), h3::native::Whole{Load64(head)});
            Store32(numberAt, uint32_t(uint8_t(isKnown)));
        }
        else
            Store32(numberAt, 1);
        return 1;
    case menu::kImageIndex:
    case menu::kMapImageType:
    {
        // The number of the picture beside it, or which kind of picture that is. Both are only known for films and clips (parts of a film)
        const uint32_t kind = KindOfFile();
        if (kind != kFilm && kind != kClip)
            return 0;
        const bool isFilm = kind == kFilm;
        Store32(numberAt, name == menu::kImageIndex ? (isFilm ? 0 : 1) : isFilm ? 3 : 4);
        return 1;
    }
    default:
        return 0;
    }
})
