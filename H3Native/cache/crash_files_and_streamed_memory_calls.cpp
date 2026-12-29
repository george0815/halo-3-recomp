// Functions for the file that is written when the game crashes (a "minidump", which a debugger can open), for screenshots, and for the
// cache that keeps the parts of a level that are read from the disc while one plays.
//
// They call other functions of the game or change its memory, in the same order as the original.
// H3Native/README.md explains how to read these functions; names are guesses.

#include "cseries/atomics.h"
#include "cseries/whole_numbers.h"
#include "game/game_state_layout.h"
#include "objects/call_helpers.h"
#include "replace.h"

#include <bit>
#include <cmath>
#include <cstdint>

H3_GAME_FUNCTION(82081228, game_atan2);  // atan2
H3_GAME_FUNCTION(82081428, math_cosine);  // cos
H3_GAME_FUNCTION(82081FF0, csstrstr);
H3_GAME_FUNCTION(82082070, csstrncpy);
H3_GAME_FUNCTION(82084740, data_iterator_next);
H3_GAME_FUNCTION(820852B0, stream_store_finish_reading);
H3_GAME_FUNCTION(82085708, job_give_back);
H3_GAME_FUNCTION(82086D80, texture_describe_flat);
H3_GAME_FUNCTION(82087828, texture_addresses_move);
H3_GAME_FUNCTION(820AC748, object_try_and_get_and_verify_type);
H3_GAME_FUNCTION(820D55C8, cluster_get_visible_through_doors);
H3_GAME_FUNCTION(820FC560, object_delete);
H3_GAME_FUNCTION(82115A00, sort_values);
H3_GAME_FUNCTION(82120570, object_list_get_next);
H3_GAME_FUNCTION(821414E0, stream_store_begin_reading);  // cache_block_request_helper
H3_GAME_FUNCTION(82141690, store_entry_get_room);
H3_GAME_FUNCTION(82148950, screen_scale_and_offset);
H3_GAME_FUNCTION(82148C88, camera_get_projection);
H3_GAME_FUNCTION(82154188, visible_shape_make);
H3_GAME_FUNCTION(821AD340, path_append);
H3_GAME_FUNCTION(821AD408, sprintf_path);
H3_GAME_FUNCTION(821EC580, piece_store_reset);
H3_GAME_FUNCTION(822865E0, resource_cache_new);
H3_GAME_FUNCTION(82286C78, resource_cache_add_at);
H3_GAME_FUNCTION(822A5560, screenshot_begin);
H3_GAME_FUNCTION(822A6200, layout_place_parts);
H3_GAME_FUNCTION(822A9B70, minidump_write_memory);
H3_GAME_FUNCTION(822A9E58, minidump_wants_memory);
H3_GAME_FUNCTION(822AAAB8, free_list_take_back_all);
H3_GAME_FUNCTION(822AB0C8, resource_reads_run_now);
H3_GAME_FUNCTION(822AB290, stream_entry_tell_state);
H3_GAME_FUNCTION(822AC118, store_entry_change_state);
H3_GAME_FUNCTION(822AC868, cache_block_unload);
H3_GAME_FUNCTION(822AD068, cache_block_is_needed);
H3_GAME_FUNCTION(822ADF60, cache_control_tidy);
H3_GAME_FUNCTION(822AE5B0, cache_entry_unlink);
H3_GAME_FUNCTION(822AE850, resource_half_release);
H3_GAME_FUNCTION(822AEB40, pooled_reference_drop);
H3_GAME_FUNCTION(822FF4E8, minidump_swap_thread);
H3_GAME_FUNCTION(822FF870, minidump_swap_memory_place);
H3_GAME_FUNCTION(822FF8D8, minidump_swap_memory_place_64);
H3_GAME_FUNCTION(82327738, unit_looks_at_point);
H3_GAME_FUNCTION(8258CB80, RtlFreeHeap);
H3_GAME_FUNCTION(8258D720, library_global_get);
H3_GAME_FUNCTION(8258E090, memory_copy);
H3_GAME_FUNCTION(8258E5C0, memory_fill);  // memset
H3_GAME_FUNCTION(8259F9E0, InterlockedPushEntrySList);
H3_GAME_FUNCTION(826F3108, system_module_get_information);
PPC_EXTERN_FUNC(__imp__InterlockedFlushSList);  // the console's own

namespace
{
    using namespace h3::native::objects::call_helpers;
    using namespace h3::native::cseries::whole_numbers;
    namespace objects = h3::native::objects;
    namespace tls = h3::native::game::tls;  // the list of each thread: where the parts of the game's state are
    namespace ppc = h3::native::cseries::ppc;
    using namespace h3::native::cseries::atomics;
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
    constexpr uint32_t kNowFunctions = 0x82000914;  // the functions of the list that is read at once
    constexpr uint32_t kTextHalo3 = 0x820212F0;  // the text "halo3"
    constexpr uint32_t kTextCache = 0x820212F8;  // the text "cache"
    constexpr uint32_t kTextRelease = 0x82021300;  // the text "release"
    constexpr uint32_t kTwo = 0x820242D8;  // 2
    constexpr uint32_t kTenThousandth = 0x8202490C;  // 0.0001
    constexpr uint32_t kDegree = 0x82024FD4;  // 0.0174533
    constexpr uint32_t kFifty = 0x82033B90;  // 50
    constexpr uint32_t kTextUnderscore = 0x8203AF1C;  // the text "_"
    constexpr uint32_t kTablePart = 0x820412F4;  // a table of things as a part of an order for memory: how much it needs, and how it takes its part
    constexpr uint32_t kTextExe = 0x820414E8;  // the text ".exe"
    constexpr uint32_t kTextXex = 0x820414F0;  // the text ".xex"
    constexpr uint32_t kTextXboxkrnl = 0x820414F8;  // the text "xboxkrnl"
    constexpr uint32_t kTextDExe = 0x82041504;  // the text "d.exe"
    constexpr uint32_t kTextDll = 0x8204150C;  // the text ".dll"
    constexpr uint32_t kTextTagResourceCachePage = 0x82041514;  // the text "tag resource cache page state"
    constexpr uint32_t kTextTagResourceAsyncRequests = 0x82041534;  // the text "tag resource async requests"
    constexpr uint32_t kTextResourceCache = 0x82041590;  // the text "tag resource cache"
    constexpr uint32_t kReadsFunctions = 0x820415A4;  // the functions of the list of things to read from the disc
    constexpr uint32_t kReadListFunctions = 0x820415A8;  // the functions of a list of resources to read: begin again, give the next one ..
    constexpr uint32_t kBitsPart = 0x820415B8;  // the same for a list of bits
    constexpr uint32_t kTextCacheControlState = 0x820415C0;  // the text "tag resource cache control state"
    constexpr uint32_t kNumbersPart = 0x8204163C;  // the same for a list of numbers
    constexpr uint32_t kEntriesPart = 0x82041668;  // the same for a list of entries of 8 bytes
    constexpr uint32_t kScreenshotStep = 0x822A5658;  // the function that makes the picture, part by part
    constexpr uint32_t kPictureScaleX = 0x82737504;  // how much bigger the whole picture is than the part, from left to right
    constexpr uint32_t kPictureScaleY = 0x82737508;  // how much bigger the whole picture is than the part, from top to bottom
    constexpr uint32_t kTileWidth = 0x8273A248;  // how wide a part of the picture is, 1152
    constexpr uint32_t kTileHeight = 0x8273A24C;  // how high a part of the picture is, 640
    constexpr uint32_t kScenarioTag = 0x827CFF08;  // the scenario (the level) that is loaded
    constexpr uint32_t kLoadedParts = 0x828A1ECC;  // the parts of the level that are loaded, one bit each
    constexpr uint32_t kScreenshotIsMade = 0x828C4344;  // (byte) 1 while a screenshot is made
    constexpr uint32_t kScreenshotToMemory = 0x828C4347;  // (byte) 1: the finished picture goes into memory
    constexpr uint32_t kScreenshotIsReady = 0x828C434A;  // (byte) 1 when the picture is there
    constexpr uint32_t kScreenshotIsSmall = 0x828C4354;  // (byte) 1: it is made in one part
    constexpr uint32_t kScreenshotFunction = 0x828C4358;  // the function that makes the picture, part by part
    constexpr uint32_t kScreenshotWaits = 0x828C435C;  // (byte) 1: the function still has to be called
    constexpr uint32_t kScreenshotTexture = 0x828C4360;  // the picture in memory, as the graphics chip describes one
    constexpr uint32_t kScreenshotOutput = 0x828C4394;  // where a shader writes the picture, as the graphics chip wants it (4 numbers)
    constexpr uint32_t kScreenshotWhenDone = 0x828C43A4;  // the function that gets the finished picture
    constexpr uint32_t kPictureMoveX = 0x828C4830;  // how far the part is moved, from left to right
    constexpr uint32_t kPictureMoveY = 0x828C4834;  // how far the part is moved, from top to bottom

    // The writer of a crash file: {what writes the file, .., +12 what knows the process, .., +20 (bool) the bytes keep their order, .., +124 the
    // pieces of memory {address, size}, .., +644 how many}
    constexpr uint32_t kDumpProcess = 12, kDumpKeepsOrder = 20, kDumpPieces = 124, kDumpPieceCount = 644;
    constexpr uint32_t kGoTo = 8, kWriteBytes = 12;  // two functions of what writes the file: go to a place in it, write bytes

    // Writes an entry of a list into a crash file. The file is meant for a PC, which has the bytes of its numbers in the other order.
    //   turnAround: the function that turns the numbers of such an entry around
    uint32_t WriteDumpEntry(PPCContext& ctx, uint8_t* base, uint32_t dump, uint32_t entry, h3::native::GuestFunction turnAround)
    {
        constexpr uint32_t kEntrySize = 16;
        if (Load32(dump + kDumpKeepsOrder) == 0)
            Call(ctx, base, turnAround, entry);
        return CallMethod(ctx, base, Load32(dump), kWriteBytes, entry, kEntrySize);
    }

    // Goes through all entries of a table that are in use, and calls `each` with the handle of each one.
    //   search: 16 bytes on the stack {what was found, the table, the handle, how far it is}
    template <typename Each>
    void ForEachEntry(PPCContext& ctx, uint8_t* base, uint32_t search, uint32_t table, Each each)
    {
        Store32(search + 4, table);
        Store32(search + 12, kNone);
        Store32(search + 8, kNone);
        while (true)
        {
            const uint32_t found = Call(ctx, base, data_iterator_next, search + 4);
            Store32(search, found);
            if (found == 0)
                return;
            each(Load32(search + 8));
        }
    }

    // The data of a level is loaded in blocks. An entry for a block: {.., +2 (byte) marks, +3 (byte) how far it is, .., +6 (2 bytes) how much
    // it is needed, .., +12 where it is in memory, +16 how large}
    constexpr uint32_t kBlockSize = 20;
    constexpr uint32_t kHasMemory = 1, kReadFailed = 2, kIsDamaged = 4, kWasAskedFor = 8;  // the marks
    constexpr uint32_t kIsBeingRead = 2, kIsLoaded = 3, kIsInUse = 4;                      // how far it is; less: it isn't there
    constexpr int32_t kUseful = 1, kNeedsPlace = 2, kMustBeThere = 3;                      // how much it is needed

    // Takes a number out of a list of bits. listAt: where the address of the list is
    void ClearBit(uint32_t listAt, uint32_t number)
    {
        const uint32_t word = Load32(listAt) + (number >> 5) * 4;
        Store32(word, Load32(word) & ~ShiftBit(number & 31));
    }
}

// For a big screenshot that is drawn in parts: turns the camera so that it sees only one of them.
//   In:  r3 picture: what is known about the picture: +4 the view, +68 .. its size and that of a part
//        r4 column: which part from left to right
//        r5 row: which part from top to bottom
//   Out: r3 = 1
H3_REPLACE_INT(822A3C60, screenshot_set_part, {
    // In a view: the camera (136 bytes) and the numbers that turn places in the world into places in the picture (192 bytes), twice each
    constexpr uint32_t kCamera = 4, kNumbers = 140, kCameraOfPart = 332, kNumbersOfPart = 468, kCameraSize = 136, kNumbersSize = 192;
    const uint32_t picture = ctx.r3.u32, column = ctx.r4.u32, row = ctx.r5.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 160);
    const auto Whole = [](uint32_t number) { return ToReal(number); };
    const double half = Real(kHalf), two = Real(kTwo), one = Real(kOne);
    const uint32_t view = Load32(picture + 4), camera = view + kCamera;
    Call(ctx, base, memory_copy, view + kCameraOfPart, camera, kCameraSize);
    // The whole picture and one part of it. What is drawn at once (a tile) is a bit larger than a part, so that the borders fit
    const uint32_t width = Load32(picture + 68), height = Load32(picture + 72);
    const uint32_t partWidth = Load32(picture + 76), partHeight = Load32(picture + 80);
    // The part of the camera's picture to draw {is there one (byte), +4 its middle (-1 to 1), +12 its size (0 to 1)}
    const uint32_t zoom = camera + 116;
    Store8(zoom, 1);
    StoreFloat(zoom + 12, Single(Whole(Load32(kTileWidth)) / Whole(width)));
    StoreFloat(zoom + 16, Single(Whole(Load32(kTileHeight)) / Whole(height)));
    const double x = Single(Single(Single(Whole(column) + half) * Whole(partWidth)) / Whole(width));
    const double y = Single(Single(Single(Whole(row) + half) * Whole(partHeight)) / Whole(height));
    StoreFloat(zoom + 4, Single(x * two - one));
    StoreFloat(zoom + 8, -Single(y * two - one));
    // Work out the numbers for this camera
    const uint32_t edges = frame.Address(64);
    Call(ctx, base, memory_copy, camera, camera, kCameraSize);
    Call(ctx, base, screen_scale_and_offset, camera, edges);
    ctx.f1.f64 = Real(kZero);
    Call(ctx, base, camera_get_projection, camera, edges, view + kNumbers);
    const uint32_t viewNow = Load32(picture + 4);
    Call(ctx, base, memory_copy, viewNow + kNumbersOfPart, viewNow + kNumbers, kNumbersSize);
    // What is drawn on the picture itself (such as spots of light) needs to know where the part is
    const uint32_t tileWidth = Load32(kTileWidth), tileHeight = Load32(kTileHeight);
    const uint32_t widthNow = Load32(picture + 68), heightNow = Load32(picture + 72);
    const uint32_t partWidthNow = Load32(picture + 76), partHeightNow = Load32(picture + 80);
    StoreFloat(kPictureScaleX, Single(Whole(widthNow) / Whole(tileWidth)));
    StoreFloat(kPictureScaleY, Single(Whole(heightNow) / Whole(tileHeight)));
    StoreFloat(kPictureMoveX, Single(Whole(tileWidth - partWidthNow) * half - Whole(partWidthNow * column)));
    StoreFloat(kPictureMoveY, Single(Whole(tileHeight - partHeightNow) * half - Whole(partHeightNow * row)));
    return 1;
})

// Begins a screenshot that is stored in memory.
//   In:  r3 width: how wide
//        r4 height: how high
//        r5 textureWidth: how wide the picture in memory is
//        r6 textureHeight: how high it is
//        r7 memory: where it is stored
//        r8 size: how many bytes that is
//        r9 whenDone: what is done with it at the end
//   Out: r3 = 1 if it worked, else 0
// (name unconfirmed)
H3_REPLACE_INT(822A5D70, screenshot_to_memory_begin, {
    constexpr uint32_t kPictureFormat = 0x18280086;  // 32 bits for a point, for the graphics chip
    const uint32_t width = ctx.r3.u32, height = ctx.r4.u32, textureWidth = ctx.r5.u32, textureHeight = ctx.r6.u32;
    const uint32_t memory = ctx.r7.u32, size = ctx.r8.u32, whenDone = ctx.r9.u32;
    GuestFrame frame(ctx, base, 96);
    // Only one at a time
    if (Load8(kScreenshotIsMade) != 0 || !True(Call(ctx, base, screenshot_begin, Signed16(width), Signed16(height))))
        return 0;
    Store8(kScreenshotIsReady, 0);
    Store32(kScreenshotFunction, kScreenshotStep);
    Store8(kScreenshotWaits, 1);
    Store32(kScreenshotWhenDone, whenDone);
    Store8(kScreenshotIsSmall, 1);
    Call(ctx, base, memory_fill, memory, 0u, size);

    // Describe the memory as a texture; the arguments from the ninth on are on the stack
    Store32(frame.Address(28), 0);
    Store32(frame.Address(20), 0);
    Store32(frame.Address(4), 0);
    Store32(frame.Address(12), kScreenshotTexture);
    Call(ctx, base, texture_describe_flat, textureWidth, textureHeight, 1u, 4u, kPictureFormat, 0u, 0u, 0u);
    Call(ctx, base, texture_addresses_move, kScreenshotTexture, memory, memory);

    // And as a place where a shader may write ("memory export"): four numbers, which the chip reads as fractions, and whose upper bits
    // are therefore those of a fraction: {address / 4, 0, format, how many points}
    constexpr uint32_t kAddressMark = 0x40000000, kNumberMark = 0x4B000000, kKeptFormat = 0xC0F8, kColorFormat = 0x602;
    const uint32_t chipAddress = (((memory >> 20) + 512) & 0x1000) + (memory & 0x1FFFFFFC);  // as the chip sees this memory
    const uint32_t format = Load32(kScreenshotOutput + 8), points = uint32_t(int32_t(size) / 4);
    Store32(kScreenshotOutput, chipAddress >> 2 | kAddressMark);
    Store32(kScreenshotOutput + 4, kNumberMark);
    Store32(kScreenshotOutput + 8, (format & kKeptFormat) | kNumberMark | kColorFormat);
    Store32(kScreenshotOutput + 12, (points & 0x7FFFFF) | kNumberMark);
    // Another thread looks at this byte: it may see it only when all the rest is there
    Barrier();
    Store8(kScreenshotToMemory, 1);
    return 1;
})

// Takes one piece of memory for several lists, and gives each one its part of it.
//   In:  r3 allocator: what gives the memory
//        r6 memory: gets where the memory is
//        r7 size: gets how big it is, if this isn't 0
//        r8 leftover6: handed on
//   Out: r3 = 1 if it worked, else 0
H3_REPLACE_INT(822A6108, layout_take_memory, {
    // Handed on with all 8 bytes, because two numbers may be packed in one (an address and a size)
    const h3::native::Whole wholeMemory{ctx.r6.u64}, wholeSize{ctx.r7.u64}, wholeEighth{ctx.r8.u64};
    const uint32_t allocator = ctx.r3.u32, memory = ctx.r6.u32, size = ctx.r7.u32;
    const uint32_t home = ctx.r1.u32;  // the caller's part of the stack, where a function can keep its arguments
    const uint64_t countAndDescriptions = ctx.r4.u64;
    GuestFrame frame(ctx, base, 64);
    Store64(home + 24, countAndDescriptions);
    // The description of a list: {where to write its address, +4 the size of an entry, +8 how many, +12 all of it together, +16 its address
    // must be a multiple of 2 to the power of this}
    constexpr uint32_t kDescriptionSize = 20;
    const uint32_t count = Load32(home + 24), descriptions = Load32(home + 28), end = descriptions + count * kDescriptionSize;

    // One piece for all
    uint32_t sum = 0;
    for (uint32_t at = descriptions; at != end; at += kDescriptionSize)
        sum += Load32(at + 12);
    const uint32_t itsMemory = CallMethod(ctx, base, allocator, 0, sum, 0u, wholeMemory, wholeSize, wholeEighth, 0u, end);
    if (itsMemory == 0)
        return 0;

    // Each list gets its part, behind the one before
    uint32_t next = itsMemory;
    for (uint32_t i = 0; int32_t(i) < int32_t(count); ++i)
    {
        const uint32_t description = descriptions + i * kDescriptionSize, step = ShiftBit(Load32(description + 16));
        const uint32_t begin = (next + step - 1) & ~(step - 1), bytes = Load32(description + 4) * Load32(description + 8);
        Store32(Load32(description), begin);
        next = begin + bytes;
    }
    Store32(memory, itsMemory);
    if (size != 0)
        Store32(size, sum);
    return 1;
})

// Asks several things how much memory they need, takes one piece for all, and lets each of them take its part.
//   In:  r3 allocator: what gives the memory
//        r4 parts: how many things there are and where the list of them is, as one number of 64 bits
//        r6 memory: gets where the memory is
//   Out: r3 = 1 if it worked, else 0
H3_REPLACE_INT(822A6200, layout_place_parts, {
    // Two numbers came in one register: how many things there are, and the list of them
    const uint32_t allocator = ctx.r3.u32, memory = ctx.r6.u32, home = ctx.r1.u32;
    const uint64_t parts = ctx.r4.u64;
    GuestFrame frame(ctx, base, 96);
    Store64(home + 24, parts);
    const uint32_t count = Load32(home + 24), list = Load32(home + 28), end = list + count * 4;
    // The first of a thing's own functions says how much it needs
    uint32_t size = 0;
    for (uint32_t at = list; at != end; at += 4)
    {
        const uint32_t part = Load32(at);
        size += CallMethod(ctx, base, part, 0);
    }
    const uint32_t itsMemory = CallMethod(ctx, base, allocator, 0, size, 0u);
    if (itsMemory == 0)
        return 0;
    // The second takes its part from what is left {where the rest begins, its end, the beginning of all}
    const uint32_t rest = frame.Address(0);
    Store32(rest, itsMemory);
    Store32(rest + 8, itsMemory);
    Store32(rest + 4, itsMemory + size);
    for (int32_t i = 0; i < int32_t(count); ++i)
    {
        const uint32_t part = Load32(list + uint32_t(i) * 4);
        CallMethod(ctx, base, part, 4, rest);
    }
    Store32(memory, itsMemory);
    return 1;
})

// Turns a number of 16 bits into one of 32 bits.
//   In:  r3 half: the small number: 1 bit for the sign, 5 for the power of two, 10 for the digits
//   Out: f1 = the number
H3_REPLACE_DOUBLE(822A6CB0, half_to_float, {
    constexpr uint32_t kFirstDigit = 1 << 10, kLargestPower = 31;
    constexpr uint32_t kMorePower = 127 - 15, kMoreDigits = 23 - 10;  // the large number has other places for both
    const uint32_t half = ctx.r3.u32 & 0xFFFF, sign = half >> 15;
    uint32_t power = half >> 10 & kLargestPower, digits = half & (kFirstDigit - 1);
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 16);
    if (power == 0 && digits != 0)
    {
        // Very small: move the digits up until the first one is a 1 (which isn't written down)
        do
        {
            digits <<= 1;
            --power;
        } while ((digits & kFirstDigit) == 0);
        power += kMorePower + 1;
        digits &= ~kFirstDigit;
    }
    else if (power == kLargestPower)
    {
        // "Endless" becomes the largest number that has room in 16 bits, "not a number" becomes 0
        power = digits == 0 ? kLargestPower - 1 + kMorePower : 0;
        digits = digits == 0 ? kFirstDigit - 1 : 0;
    }
    else if (power != 0)
        power += kMorePower;
    Store32(frame.Address(0), (sign << 8 | power) << 23 | digits << kMoreDigits);
    return Real(frame.Address(0));
})

// Gives back a piece of memory, and what belongs to it. A function of a library.
//   In:  r3 the piece, or 0
//   Out: r3 = a leftover
// (name unconfirmed)
H3_REPLACE_INT(822A6F68, heap_piece_free, {
    const uint32_t piece = ctx.r3.u32;
    GuestFrame frame(ctx, base, 32);
    // {.., +14 (2 bytes) marks: 8 it came from the heap, 0x80 the handle isn't its own, .., +40 a handle, +44 more memory}
    constexpr uint32_t kIsFromHeap = 8, kIsBorrowed = 0x80;
    // Nothing to do
    if (piece == 0)
        return 0;
    if ((Load16(piece + 14) & kIsBorrowed) == 0)
        if (const uint32_t handle = Load32(piece + 40); handle != 0 && handle != kNone)
            Store32(piece + 40, kNone);
    if ((Load16(piece + 14) & kIsFromHeap) == 0)
        return piece;
    // First what hangs on it, then the piece itself
    if (const uint32_t more = Load32(piece + 44); more != 0)
        Call(ctx, base, RtlFreeHeap, Call(ctx, base, library_global_get), 0u, more);
    return Call(ctx, base, RtlFreeHeap, Call(ctx, base, library_global_get), 0u, piece);
})

// Writes the beginning of the crash file. If the reader has the other order of bytes, they are turned around.
//   In:  r3 dump: the file that is written
//   Out: r3 = 1 if it worked, else 0
H3_REPLACE_INT(822A74F0, minidump_write_head, {
    constexpr uint32_t kIsOpen = 8, kWrite = 12, kFillHead = 32;  // places in the lists of functions
    constexpr uint32_t kHeadSize = 32, kFullDump = 3, kWithFullMemory = 2, kDirectoryEntries = 8;
    // The file that is written {output, .., +12 what is described, +16 which kind of file, +20 0: the reader has the other order of
    // bytes, ..}
    const uint32_t dump = ctx.r3.u32;
    GuestFrame frame(ctx, base, 112);
    const uint32_t output = Load32(dump);
    if (!True(CallMethod(ctx, base, output, kIsOpen)) || Load32(dump + 12) == 0)
        return 0;
    // The head (Windows' MINIDUMP_HEADER) {signature, version, entries, where they are, checksum, time, +24 flags (8 bytes)}
    const uint32_t head = frame.Address(0), described = Load32(dump + 12);
    for (uint32_t at = 0; at < kHeadSize; at += 4)
        Store32(head + at, 0);
    CallMethod(ctx, base, described, kFillHead, head, kDirectoryEntries);
    if (Load32(dump + 16) == kFullDump)
        Store64(head + 24, kWithFullMemory);
    if (Load32(dump + 20) == 0)
    {
        for (uint32_t at = 0; at < 24; at += 4)
            Store32(head + at, __builtin_bswap32(Load32(head + at)));
        Store64(head + 24, __builtin_bswap64(Load64(head + 24)));
    }
    const uint32_t outputNow = Load32(dump);
    return CallMethod(ctx, base, outputNow, kWrite, head, kHeadSize);
})

// Writes the list of what is in the crash file: 8 entries with kind, size and place.
//   In:  r3 dump: the file that is written
//   Out: r3 = 1 if it worked, else 0
H3_REPLACE_INT(822A7678, minidump_write_directory, {
    constexpr uint32_t kIsOpen = 8, kWrite = 12;                  // places in the output's list of functions
    constexpr uint32_t kDirectory = 28, kEntries = 8, kEntrySize = 12;  // an entry {kind, size, where in the file}
    // The file that is written {output, .., +12 what is described, .., +20 0: the reader has the other order of bytes, ..}
    const uint32_t dump = ctx.r3.u32;
    GuestFrame frame(ctx, base, 48);
    const uint32_t output = Load32(dump);
    if (!True(CallMethod(ctx, base, output, kIsOpen)) || Load32(dump + 12) == 0)
        return 0;
    const auto TurnAround = [&](uint32_t entry) {
        if (Load32(dump + 20) != 0)
            return;
        for (uint32_t at = entry; at < entry + kEntrySize; at += 4)
            Store32(at, __builtin_bswap32(Load32(at)));
    };
    uint32_t isGood = 1;
    for (uint32_t i = 0; i < kEntries && True(isGood); ++i)
    {
        // Only for writing: afterwards the entry is as before
        const uint32_t entry = dump + kDirectory + i * kEntrySize;
        TurnAround(entry);
        const uint32_t outputNow = Load32(dump);
        isGood = CallMethod(ctx, base, outputNow, kWrite, entry, kEntrySize);
        TurnAround(entry);
    }
    return isGood;
})

// Writes the list of the threads into the crash file: 48 bytes for each, and where its registers and its stack are.
//   In:  r3 dump: the file that is written
//        r4 threads: the threads (2,680 bytes each)
//        r5 count: how many there are
//   Out: r3 = 1 if it worked, else 0
H3_REPLACE_INT(822A7B80, minidump_write_threads, {
    constexpr uint32_t kThreadSize = 2680, kWrittenSize = 48, kRegistersSize = 2624, kMostPieces = 64;
    const uint32_t dump = ctx.r3.u32, threads = ctx.r4.u32, count = ctx.r5.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 80);
    if (!True(CallMethod(ctx, base, Load32(dump), 8, threads, count)))
        return 0;
    // Behind the list the registers of all threads will follow
    const uint32_t registers = CallMethod(ctx, base, Load32(dump), 20) + count * kWrittenSize;
    bool isGood = true;
    for (uint32_t i = 0; int32_t(i) < int32_t(count) && isGood; ++i)
    {
        // {what is written: .., +32 the size of the stack, +36 0, +40 the size of the registers, +44 where they are; .., +2672 the stack,
        // +2676 its size}
        const uint32_t thread = threads + i * kThreadSize, stackSize = Load32(thread + 2676);
        Store32(thread + 40, kRegistersSize);
        Store32(thread + 44, registers + i * kRegistersSize);
        Store32(thread + 36, 0);
        Store32(thread + 32, stackSize);
        if (Load32(dump + 16) == 0)
        {
            // Note that the stack must be written, too: +124 the pieces of memory {address, size}, +644 how many
            const uint32_t stack = Load32(thread + 2672), pieces = Load32(dump + 644);
            Store32(frame.Address(4), stackSize);
            Store32(frame.Address(0), stack);
            isGood = pieces < kMostPieces;
            if (isGood)
            {
                Store64(dump + 124 + pieces * 8, uint64_t(stack) << 32 | stackSize);
                Store32(dump + 644, Load32(dump + 644) + 1);
            }
        }
        // Write it in the order of bytes that the reader wants, and turn them back again afterwards
        const auto TurnBytes = [&] {
            if (Load32(dump + 20) == 0)
                Call(ctx, base, minidump_swap_thread, thread);
        };
        TurnBytes();
        isGood = isGood && True(CallMethod(ctx, base, Load32(dump), 12, thread, kWrittenSize));
        TurnBytes();
    }
    return isGood ? 1 : 0;
})

// Writes where the noted pieces of memory are found in the crash file: 16 bytes for each.
//   In:  r3 dump: the file that is written
//        r4 filePlace: where the first piece is in the file
//   Out: r3 = 1 if it worked, else 0
H3_REPLACE_INT(822A8CC0, minidump_write_memory_places, {
    const uint32_t dump = ctx.r3.u32, filePlace = ctx.r4.u32;
    GuestFrame frame(ctx, base, 64);
    if (!True(CallMethod(ctx, base, Load32(dump), kGoTo, filePlace)) || Load32(dump + kDumpProcess) == 0)
        return 0;
    // {the address (8 bytes), how large, where it is in the file}
    const uint32_t entry = frame.Address(0);
    SetToZero(entry, 16);
    uint32_t isGood = 1, placeNow = filePlace;
    for (uint32_t i = 0; True(isGood) && i < Load32(dump + kDumpPieceCount); ++i)
    {
        const uint32_t piece = dump + kDumpPieces + i * 8;
        Store32(entry + 12, placeNow);
        Store32(entry + 8, Load32(piece + 4));
        Store64(entry, uint64_t(int64_t(int32_t(Load32(piece)))));
        isGood = WriteDumpEntry(ctx, base, dump, entry, minidump_swap_memory_place);
        // The pieces lie one behind the other in the file
        placeNow += Load32(piece + 4);
    }
    return isGood;
})

// Writes which pieces of memory are in the crash file, with numbers of 64 bits.
//   In:  r3 dump: the file that is written
//   Out: r3 = 1 if it worked, else 0
H3_REPLACE_INT(822A8DA0, minidump_write_memory_places_64, {
    const uint32_t dump = ctx.r3.u32;
    GuestFrame frame(ctx, base, 48);
    if (!True(CallMethod(ctx, base, Load32(dump), kGoTo)) || Load32(dump + kDumpProcess) == 0)
        return 0;
    // {the address, how large}, 8 bytes each. Where they are in the file isn't said: they lie one behind the other
    const uint32_t entry = frame.Address(0);
    SetToZero(entry, 16);
    uint32_t isGood = 1;
    for (uint32_t i = 0; True(isGood) && i < Load32(dump + kDumpPieceCount); ++i)
    {
        const uint32_t piece = dump + kDumpPieces + i * 8;
        // The address keeps its sign when it gets longer: a PC wants it so
        Store64(entry + 8, uint64_t(Load32(piece + 4)));
        Store64(entry, uint64_t(int64_t(int32_t(Load32(piece)))));
        isGood = WriteDumpEntry(ctx, base, dump, entry, minidump_swap_memory_place_64);
    }
    return isGood;
})

// Writes where the pieces of memory are found that the process itself names, without those that were noted already.
//   In:  r3 dump: the file that is written
//        r4 filePlace: where the first piece is in the file
//   Out: r3 = 1 if it worked, else 0
H3_REPLACE_INT(822A8F10, minidump_write_other_memory_places, {
    const uint32_t dump = ctx.r3.u32, filePlace = ctx.r4.u32;
    GuestFrame frame(ctx, base, 80);
    constexpr uint32_t kBeginPieces = 64, kEndPieces = 68, kNextPiece = 76;  // functions of what knows the process
    const uint32_t sizeAt = frame.Address(0), addressAt = frame.Address(4), entry = frame.Address(16);
    Store32(addressAt, 0);
    Store32(sizeAt, 0);
    if (!True(CallMethod(ctx, base, Load32(dump), kGoTo, filePlace)) || Load32(dump + kDumpProcess) == 0)
        return 0;
    SetToZero(entry, 16);
    if (!True(CallMethod(ctx, base, Load32(dump + kDumpProcess), kBeginPieces)))
        return 0;
    uint32_t isGood = 1, placeNow = filePlace;
    while (True(isGood) && True(CallMethod(ctx, base, Load32(dump + kDumpProcess), kNextPiece, addressAt, sizeAt)))
    {
        // Is it written already?
        const uint32_t size = Load32(sizeAt), address = Load32(addressAt);
        if (True(Call(ctx, base, minidump_wants_memory, dump, address, size)))
            continue;
        // No: note where it will be
        Store32(entry + 8, size);
        Store32(entry + 12, placeNow);
        Store64(entry, uint64_t(address));
        isGood = WriteDumpEntry(ctx, base, dump, entry, minidump_swap_memory_place);
        placeNow += Load32(sizeAt);
    }
    CallMethod(ctx, base, Load32(dump + kDumpProcess), kEndPieces);
    return isGood;
})

// Writes which pieces of memory the process itself names, without those that were noted already, with numbers of 64 bits.
//   In:  r3 dump: the file that is written
//   Out: r3 = 1 if it worked, else 0
H3_REPLACE_INT(822A9058, minidump_write_other_memory_places_64, {
    // In the crash file's writer: the file, the process, and whether the bytes stay as they are
    constexpr uint32_t kOutput = 0, kProcess = 12, kKeepsBytes = 20;
    const uint32_t dump = ctx.r3.u32;
    GuestFrame frame(ctx, base, 64);
    // A function of the file or of the process; both begin with the address of a table of functions
    const auto Function = [](uint32_t object, uint32_t offset) { return Load32(Load32(object) + offset); };
    const uint32_t sizeAt = frame.Address(0), addressAt = frame.Address(4), entry = frame.Address(16);
    Store32(addressAt, 0);
    Store32(sizeAt, 0);
    const uint32_t output = Load32(dump + kOutput);
    if (!True(CallIndirect(ctx, base, Function(output, 8), output)) || Load32(dump + kProcess) == 0)
        return 0;
    // An entry of the crash file {the address, the size}, 8 bytes each
    Store64(entry, 0);
    Store64(entry + 8, 0);
    const uint32_t process = Load32(dump + kProcess);
    if (!True(CallIndirect(ctx, base, Function(process, 64), process)))
        return 0;
    // Go through the pieces that the process names, until there is no more or writing fails
    uint32_t isGood = 1;
    while (True(isGood))
    {
        const uint32_t processNow = Load32(dump + kProcess);
        if (!True(CallIndirect(ctx, base, Function(processNow, 76), processNow, addressAt, sizeAt)))
            break;
        const uint32_t size = Load32(sizeAt), address = Load32(addressAt);
        if (True(Call(ctx, base, minidump_wants_memory, dump, address, size)))
            continue;  // it was noted already
        Store64(entry, address);
        Store64(entry + 8, size);
        if (Load32(dump + kKeepsBytes) == 0)
            Call(ctx, base, minidump_swap_memory_place_64, entry);
        const uint32_t file = Load32(dump + kOutput);
        isGood = CallIndirect(ctx, base, Function(file, 12), file, entry, 16u);
    }
    const uint32_t processAtEnd = Load32(dump + kProcess);
    CallIndirect(ctx, base, Function(processAtEnd, 68), processAtEnd);
    return isGood;
})

// Writes the pieces of memory that the process itself names into the crash file, and tells how far it is (50 to 100 %).
//   In:  r3 dump: the file that is written
//        r4 count: how many pieces there are
//   Out: r3 = 1 if it worked, else 0
H3_REPLACE_INT(822A9198, minidump_write_other_memory, {
    const uint32_t dump = ctx.r3.u32, count = ctx.r4.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 80);
    const uint32_t sizeAt = frame.Address(0), addressAt = frame.Address(4), numbers = frame.Address(8);
    const uint32_t output = Load32(dump);
    Store32(addressAt, 0);
    Store32(sizeAt, 0);
    if (!True(CallMethod(ctx, base, output, 8, count)))
        return 0;
    // What knows the memory of the process: function 64 begins with the pieces that it names itself, 76 gives the next one, 68 ends it
    const auto Process = [&] { return Load32(dump + 12); };
    if (Process() == 0 || count == 0 || !True(CallMethod(ctx, base, Process(), 64)))
        return 0;
    uint32_t isGood = 1;
    for (uint32_t piece = 1; True(isGood) && True(CallMethod(ctx, base, Process(), 76, addressAt, sizeAt)); ++piece)
    {
        const uint32_t size = Load32(sizeAt), address = Load32(addressAt);
        // Is it written already?
        if (!True(Call(ctx, base, minidump_wants_memory, dump, address, size)))
            isGood = Call(ctx, base, minidump_write_memory, dump, address, size);
        // Tell how far it is
        if (const uint32_t tellProgress = Load32(dump + 24); tellProgress != 0)
        {
            const double fifty = Real(kFifty);
            Store64(numbers, uint64_t(piece));
            Store64(numbers + 8, uint64_t(count));
            ctx.f1.f64 = Single(Single(Single(Single(double(piece)) * fifty) / Single(double(count))) + fifty);
            CallIndirect(ctx, base, tellProgress);
        }
    }
    CallMethod(ctx, base, Process(), 68);
    return isGood;
})

// Writes where the pieces of memory of each program part (module) are found in the crash file.
//   In:  r3 dump: the file that is written
//        r4 filePlace: where the first piece is in the file
//        r5 count: how many modules there are
//   Out: r3 = 1 if it worked, else 0
H3_REPLACE_INT(822A9308, minidump_write_module_memory_places, {
    const uint32_t dump = ctx.r3.u32, filePlace = ctx.r4.u32, count = ctx.r5.u32;
    GuestFrame frame(ctx, base, 80);
    constexpr uint32_t kBeginModule = 88, kEndModule = 92, kNextPiece = 100;  // functions of what knows the process
    const uint32_t sizeAt = frame.Address(0), addressAt = frame.Address(4), entry = frame.Address(16);
    SetToZero(entry, 16);
    Store32(addressAt, 0);
    Store32(sizeAt, 0);
    if (!True(CallMethod(ctx, base, Load32(dump), kGoTo, filePlace, count)) || Load32(dump + kDumpProcess) == 0)
        return 0;
    uint32_t isGood = 1, placeNow = filePlace;
    for (uint32_t module = 0; True(isGood) && module < count; ++module)
    {
        // A module that nobody knows has no pieces
        if (!True(CallMethod(ctx, base, Load32(dump + kDumpProcess), kBeginModule, module)))
            continue;
        while (True(isGood) && True(CallMethod(ctx, base, Load32(dump + kDumpProcess), kNextPiece, addressAt, sizeAt)))
        {
            // {the address (8 bytes), how large, where it is in the file}
            Store32(entry + 12, placeNow);
            Store64(entry, uint64_t(Load32(addressAt)));
            Store32(entry + 8, Load32(sizeAt));
            isGood = WriteDumpEntry(ctx, base, dump, entry, minidump_swap_memory_place);
            placeNow += Load32(sizeAt);
        }
        CallMethod(ctx, base, Load32(dump + kDumpProcess), kEndModule);
    }
    return isGood;
})

// Writes which pieces of memory each program part (module) has, with numbers of 64 bits.
//   In:  r3 dump: the file that is written
//        r4 count: how many modules there are
//   Out: r3 = 1 if it worked, else 0
H3_REPLACE_INT(822A9458, minidump_write_module_memory_places_64, {
    const uint32_t dump = ctx.r3.u32, count = ctx.r4.u32;
    GuestFrame frame(ctx, base, 80);
    constexpr uint32_t kBeginModule = 88, kEndModule = 92, kNextPiece = 100;  // functions of what knows the process
    const uint32_t addressAt = frame.Address(0), sizeAt = frame.Address(4), entry = frame.Address(16);
    SetToZero(entry, 16);
    Store32(addressAt, 0);
    Store32(sizeAt, 0);
    if (!True(CallMethod(ctx, base, Load32(dump), kGoTo, count)) || Load32(dump + kDumpProcess) == 0)
        return 0;
    uint32_t isGood = 1;
    for (uint32_t module = 0; True(isGood) && module < count; ++module)
    {
        // A module that nobody knows has no pieces
        if (!True(CallMethod(ctx, base, Load32(dump + kDumpProcess), kBeginModule, module)))
            continue;
        while (True(isGood) && True(CallMethod(ctx, base, Load32(dump + kDumpProcess), kNextPiece, addressAt, sizeAt)))
        {
            // {the address, how large}, 8 bytes each
            Store64(entry, uint64_t(Load32(addressAt)));
            Store64(entry + 8, uint64_t(Load32(sizeAt)));
            isGood = WriteDumpEntry(ctx, base, dump, entry, minidump_swap_memory_place_64);
        }
        CallMethod(ctx, base, Load32(dump + kDumpProcess), kEndModule);
    }
    return isGood;
})

// Writes the memory of each program part (module) into the crash file, and tells how far it is (0 to 50 %).
//   In:  r3 dump: the file that is written
//        r4 count: how many modules there are
//   Out: r3 = 1 if it worked, else 0
H3_REPLACE_INT(822A95A0, minidump_write_module_memory, {
    const uint32_t dump = ctx.r3.u32, count = ctx.r4.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 80);
    const uint32_t size = frame.Address(0), address = frame.Address(4), numbers = frame.Address(8);
    const uint32_t output = Load32(dump);
    Store32(address, 0);
    Store32(size, 0);
    if (!True(CallMethod(ctx, base, output, 8, count)) || Load32(dump + 12) == 0)
        return 0;
    // What knows the memory of the process: function 88 begins with one program part, 100 gives its next piece of memory, 92 ends it
    const auto Process = [&] { return Load32(dump + 12); };
    uint32_t isGood = 1;
    for (uint32_t module = 0; module < count && True(isGood); ++module)
    {
        if (True(CallMethod(ctx, base, Process(), 88, module)))
        {
            while (True(isGood) && True(CallMethod(ctx, base, Process(), 100, address, size)))
                isGood = Call(ctx, base, minidump_write_memory, dump, Load32(address), Load32(size));
            CallMethod(ctx, base, Process(), 92);
        }
        // Tell how far it is
        if (const uint32_t tellProgress = Load32(dump + 24); tellProgress != 0)
        {
            Store64(numbers, uint64_t(count));
            Store64(numbers + 8, uint64_t(module + 1));
            ctx.f1.f64 = Single(Single(Single(double(module + 1)) * Real(kFifty)) / Single(double(count)));
            CallIndirect(ctx, base, tellProgress);
        }
    }
    return isGood;
})

// Writes one word into the crash file.
//   In:  r3 dump: the file that is written
//        r4 the word
//   Out: r3 = 1 if it worked, else 0
H3_REPLACE_INT(822A9898, minidump_write_word, {
    const uint32_t word = ctx.r4.u32, dump = ctx.r3.u32;
    const uint32_t wordAt = ctx.r1.u32 + 28;  // the caller's part of the stack, where a function can keep its arguments
    GuestFrame frame(ctx, base, 32);
    Store32(wordAt, word);
    if (!True(CallMethod(ctx, base, Load32(dump), kGoTo)))
        return 0;
    // The file is meant for a PC, which has the bytes of its numbers in the other order
    if (Load32(dump + kDumpKeepsOrder) == 0)
        Store32(wordAt, __builtin_bswap32(Load32(wordAt)));
    return CallMethod(ctx, base, Load32(dump), kWriteBytes, wordAt, 4u);
})

// Writes a number of 64 bits into the crash file.
//   In:  r3 dump: the file that is written
//   Out: r3 = 1 if it worked, else 0
H3_REPLACE_INT(822A9938, minidump_write_long, {
    const uint32_t dump = ctx.r3.u32;
    const uint64_t number = ctx.r4.u64;
    const uint32_t numberAt = ctx.r1.u32 + 24;  // the caller's part of the stack, where a function can keep its arguments
    GuestFrame frame(ctx, base, 32);
    Store64(numberAt, number);
    if (!True(CallMethod(ctx, base, Load32(dump), kGoTo)))
        return 0;
    // The file is meant for a PC, which has the bytes of its numbers in the other order
    if (Load32(dump + kDumpKeepsOrder) == 0)
        Store64(numberAt, __builtin_bswap64(Load64(numberAt)));
    return CallMethod(ctx, base, Load32(dump), kWriteBytes, numberAt, 8u);
})

// Fills in what has gone wrong: the thread, the kind of error, the address and up to 15 more facts.
//   In:  r3 dump: the file that is written
//        r4 description: gets it (168 bytes), or 0
H3_REPLACE_INT(822A9D18, minidump_describe_exception, {
    const uint32_t dump = ctx.r3.u32, description = ctx.r4.u32;
    constexpr uint32_t kThread = 8, kFactCount = 15, kFacts = 40, kRegistersSize = 2624;
    if (description == 0)
        return dump;
    // What the console says about it: {the code, +4 marks, .., +12 the address of the command, +16 how many facts, +20 the facts}
    const auto Record = [&] { return Load32(Load32(dump + 4)); };
    Store32(description, Load32(dump + kThread));
    Store64(description + 24, uint64_t(int64_t(int32_t(Load32(Record() + 12)))));
    Store32(description + 8, Load32(Record()));
    Store32(description + 12, Load32(Record() + 4));
    for (uint32_t i = 0; i < kFactCount; ++i)
        Store64(description + kFacts + i * 8, uint64_t(Load32(Record() + 20 + i * 4)));
    Store32(description + 32, Load32(Record() + 16));
    // And where the registers of the processor are in the file
    const uint32_t registersPlace = Load32(dump + 640);
    Store32(description + 160, kRegistersSize);
    Store32(description + 164, registersPlace);
    return dump;
})

// Asks where a program part (module) is in memory.
//   In:  r4 module: the handle of the module
//        r5 answerTo: gets the address, the size, the checksum and the time, or 0
//   Out: r3 = a leftover
// (name unconfirmed)
H3_REPLACE_INT(822AA320, process_get_module_place, {
    const uint32_t module = ctx.r4.u32, answerTo = ctx.r5.u32;
    GuestFrame frame(ctx, base, 320);
    // What the console tells about a module: {the address, how large, the checksum, the time, ..}
    const uint32_t told = frame.Address(0);
    Store32(told, 0);
    Call(ctx, base, memory_fill, told + 4, 0u, 276u);
    if (answerTo == 0)
        return told + 4;
    const uint32_t isKnown = Call(ctx, base, system_module_get_information, module, told);
    if (isKnown == 0)
        return 0;
    const uint32_t address = Load32(told), size = Load32(told + 4), checksum = Load32(told + 8), time = Load32(told + 12);
    // The same facts in the order that the crash file uses
    Store32(answerTo + 20, 0);
    Store32(answerTo + 8, size);
    Store64(answerTo, uint64_t(int64_t(int32_t(address))));
    Store32(answerTo + 12, time);
    Store32(answerTo + 16, checksum);
    return isKnown;
})

// Gives the name of the file with the debugger's facts for a program part (module).
//   In:  r4 the handle of the module; r5 gets the name, or 0; r6 how many letters fit
//   Out: r3 is a leftover, which nobody uses
H3_REPLACE_INT(822AA398, process_get_module_name, {
    // What the system says about a module: +16 bits, +20 its name
    constexpr uint32_t kIsLibrary = 1;
    const uint32_t module = ctx.r4.u32, name = ctx.r5.u32, size = ctx.r6.u32;
    GuestFrame frame(ctx, base, 592);
    const uint32_t path = frame.Address(0), facts = frame.Address(272);
    if (name == 0)
        return module;
    Call(ctx, base, system_module_get_information, module, facts);
    Call(ctx, base, csstrncpy, name, facts + 20, size);

    // The debugger's files have other endings than the programs themselves
    const auto ChangeEnding = [&](uint32_t from, uint32_t to) {
        const uint32_t ending = Call(ctx, base, csstrstr, name, from);
        if (ending == 0)
            return ending;
        uint32_t letters = 0;
        while (Load8(to + letters) != 0)
            ++letters;
        Call(ctx, base, csstrncpy, ending, to, letters + 1);
        return ending;
    };
    if ((Load32(facts + 16) & kIsLibrary) != 0)
        return ChangeEnding(kTextXex, kTextDll);
    // The console's own part
    if (Call(ctx, base, csstrstr, name, kTextXboxkrnl) != 0)
        return ChangeEnding(kTextExe, kTextDExe);

    // The game itself: halo3_cache_release.exe
    Store8(path, 0);
    Call(ctx, base, sprintf_path, path, kTextHalo3);
    for (const uint32_t text : {kTextUnderscore, kTextCache, kTextUnderscore, kTextRelease, kTextExe})
        Call(ctx, base, path_append, path, text);
    Call(ctx, base, csstrncpy, name, path, size);
    Store8(name + size - 1, 0);
    return name;
})

// Only stores its argument in the stack of the caller; nobody reads it.
//   In:  r3 value: the argument
// (name unconfirmed)
H3_REPLACE_INT(822AA7A8, process_note_argument, {
    const uint32_t value = ctx.r3.u32;
    const uint32_t home = ctx.r1.u32;  // the caller's part of the stack, where a function can keep its arguments
    Store32(home + 20, value);
    return ctx.r3.u32;
})

// Makes three pages for jobs, takes the memory for their lists, and gives them to the free ones.
//   In:  r3 jobs: the store of the jobs {.., +32 and +128 two lists of free ones, .., +224 the pages, 56 bytes each, +392 how many pages}
//        r4 count: how many jobs a page has
//        r5 allocator: what gives the memory
//   Out: r3 = a leftover
// (name unconfirmed)
H3_REPLACE_INT(822AA838, jobs_make_pages, {
    constexpr uint32_t kPagesName = 0x820428F8;  // "tag resource access cache"
    constexpr uint32_t kPages = 224, kPageSize = 56, kPageCount = 3, kPagesMade = 392;
    // A page {its four lists (8 bytes each), +32 what gave the memory, +36 the memory, ..}. Three of the lists have one number for each
    // job, the first one two
    constexpr uint32_t kLists = 4, kAllocator = 32, kMemory = 36;
    struct Part { uint32_t place, functions, list; };
    const uint32_t jobs = ctx.r3.u32, count = ctx.r4.u32, allocator = ctx.r5.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 208);
    // How the memory for a page is made up: four parts {the functions that say how much it needs, +4 the list, +8 how many jobs}, and
    // {how many parts, where the list of them is}
    const Part parts[kLists] = { { frame.Address(8), kNumbersPart, 8 }, { frame.Address(24), kNumbersPart, 16 },
        { frame.Address(56), kEntriesPart, 0 }, { frame.Address(40), kNumbersPart, 24 } };
    const uint32_t order = frame.Address(0), partList = frame.Address(80);

    // All old pages are given back
    Call(ctx, base, free_list_take_back_all, jobs + 32);
    Call(ctx, base, free_list_take_back_all, jobs + 128);
    Store32(order + 4, partList);
    Store32(order, kLists);
    for (uint32_t i = 0; i < kPageCount; ++i)
    {
        const uint32_t page = jobs + kPages + i * kPageSize;
        const uint64_t itsOrder = Load64(order);
        Store32(page + kAllocator, allocator);
        for (uint32_t part = 0; part < kLists; ++part)
        {
            Store32(parts[part].place, parts[part].functions);
            Store32(parts[part].place + 4, page + parts[part].list);
            Store32(parts[part].place + 8, count);
            Store32(partList + part * 4, parts[part].place);
        }
        Call(ctx, base, layout_place_parts, allocator, h3::native::Whole{itsOrder}, kPagesName, page + kMemory);
        Store32(jobs + kPagesMade, Load32(jobs + kPagesMade) + 1);
        // The page is free
        Call(ctx, base, job_give_back, jobs, page);
    }
    return ctx.r3.u32;
})

// Makes a list of three free entries that several threads can use without a lock.
//   In:  r3 list: gets it {the entries, 16 bytes each, +48 a chain of those that were given back, +56 one of those that are free, +64
//          (byte) 1, +68 how many}
// (name unconfirmed)
H3_REPLACE_INT(822AAA40, free_list_initialize, {
    const uint32_t list = ctx.r3.u32;
    GuestFrame frame(ctx, base, 32);
    constexpr uint32_t kEntryCount = 3, kEntrySize = 16, kReturned = 48, kFree = 56;
    // Both chains are empty
    Store64(list + kReturned, 0);
    Store64(list + kFree, 0);
    for (uint32_t i = 0; i < kEntryCount; ++i)
        Store32(list + i * kEntrySize, 0);
    Store8(list + 64, 1);
    Store32(list + 68, kEntryCount);
    // Put them on the chain from the last one, so that the first one is taken first
    for (uint32_t i = kEntryCount; i-- > 0;)
    {
        Barrier();
        Call(ctx, base, InterlockedPushEntrySList, list + kFree, list + i * kEntrySize);
    }
    return ctx.r3.u32;
})

// Takes all entries that were given back and puts them on the list of the free ones.
//   In:  r3 the list
//   Out: r3 = a leftover
// (name unconfirmed)
H3_REPLACE_INT(822AAAB8, free_list_take_back_all, {
    const uint32_t list = ctx.r3.u32;
    GuestFrame frame(ctx, base, 32);
    constexpr uint32_t kReturned = 48, kFree = 56;
    // Takes the whole chain in one go, so that no other thread can come between
    uint32_t entry = Call(ctx, base, __imp__InterlockedFlushSList, list + kReturned);
    Barrier();
    while (entry != 0)
    {
        const uint32_t next = Load32(entry);
        Barrier();
        Call(ctx, base, InterlockedPushEntrySList, list + kFree, entry);
        entry = next;
    }
    return ctx.r3.u32;
})

// Makes the cache for the parts of a level that are read from the disc while one plays: takes its memory and tells it which functions it
// shall call.
//   In:  r3 cache: gets everything: {+0 the table with the state of each page, +4 how large a page is (as a power of 2), +8 memory, +12 the
//          store that hands out pieces of it, +24 the table of requests, +28 and +36 one bit for each page, twice, +44 loader, +48 and +52
//          two more stores, +56 allocator, +60 the memory of all these lists, +64 itself, .., +84 (byte) 1 when it is ready}
//        r4 count: how many pages it can keep
//        r5 loader: what reads them
//        r7 firstStore, r8 secondStore: two stores that it needs
//        r9 allocator: what gives the memory
//        r10 memory: where the pages are kept
//   Out: r3 = a leftover
// (name unconfirmed)
H3_REPLACE_INT(822AAB20, stream_cache_initialize, {
    constexpr uint32_t kPageTableName = 0x82041550;  // "tag resource cache page table"
    constexpr uint32_t kTrackedEntryResetNow = 0x822ACAA8, kTableEntryShow = 0x822ACB90, kCacheBlockMoveNow = 0x822ACC70;
    constexpr uint32_t kPageBits = 12;  // 4096 bytes
    const uint32_t cache = ctx.r3.u32, count = ctx.r4.u32, loader = ctx.r5.u32, firstStore = ctx.r7.u32, secondStore = ctx.r8.u32,
        allocator = ctx.r9.u32, memory = ctx.r10.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 256);
    Store32(cache + 56, allocator);
    Store32(cache + 8, memory);
    Store32(cache + 4, kPageBits);

    // The store that hands out pieces of the memory (the last two arguments are on the stack)
    Store32(frame.Address(4), allocator);
    Store32(frame.Address(12), kNone);
    const uint32_t pieces = Call(ctx, base, resource_cache_new, kTextResourceCache, 0u, kPageBits, count, cache, kTrackedEntryResetNow,
        kTableEntryShow, 0u);
    Store32(cache + 12, pieces);
    Store32(pieces + 36, kTrackedEntryResetNow);
    Store32(pieces + 40, kTableEntryShow);
    Store32(pieces + 48, kCacheBlockMoveNow);
    Store32(cache + 44, loader);
    Store32(cache + 48, firstStore);
    Store32(cache + 52, secondStore);

    // An order for the memory of all lists at once. Each list is a part of it {its functions, where its address goes, ..}
    const auto DescribeTable = [](uint32_t part, uint32_t at, uint32_t name, uint32_t entries, uint32_t bytes) {
        Store32(part, kTablePart);
        Store32(part + 4, at);
        Store32(part + 8, name);
        Store32(part + 12, entries);
        Store32(part + 16, bytes);
        Store32(part + 20, 2);
    };
    const auto DescribeBits = [&](uint32_t part, uint32_t at) {
        Store32(part, kBitsPart);
        Store32(part + 4, at);
        Store32(part + 8, count);
    };
    const uint32_t pageStates = frame.Address(80), requests = frame.Address(112), bits = frame.Address(24), moreBits = frame.Address(40);
    DescribeTable(pageStates, cache, kTextTagResourceCachePage, count, 20);
    DescribeTable(requests, cache + 24, kTextTagResourceAsyncRequests, 1, 40);
    DescribeBits(bits, cache + 28);
    DescribeBits(moreBits, cache + 36);
    // The list of these four orders: how many there are, and where they are
    const uint32_t parts = frame.Address(64), countAndParts = frame.Address(16);
    Store32(parts, pageStates);
    Store32(parts + 4, requests);
    Store32(parts + 8, bits);
    Store32(parts + 12, moreBits);
    Store32(countAndParts, 4);
    Store32(countAndParts + 4, parts);
    Call(ctx, base, layout_place_parts, allocator, h3::native::Whole{Load64(countAndParts)}, kPageTableName, cache + 60);

    // Nothing is marked in the two lists of bits {the bits, how many}. The bits are in whole words of 4 bytes
    for (const uint32_t list : {cache + 28, cache + 36})
        Call(ctx, base, memory_fill, Load32(list), 0u, (Load32(list + 4) + 31) / 32 * 4);
    // And both tables are empty
    for (const uint32_t tableAt : {cache, cache + 24})
    {
        const uint32_t table = Load32(tableAt);
        Store8(table + 41, 1);
        Call(ctx, base, piece_store_reset, table);
    }
    Store8(cache + 84, 1);
    Store32(cache + 64, cache);
    return ctx.r3.u32;
})

// Notes that a block of the level's data has got a place in memory. It is being read from now on.
//   In:  r3 cache {the table of its blocks, +4 the size of a page (as a number of bits), .., +12 which pages are used, +16 its memory, ..}
//        r4 entry: the handle of the block
//        r5 the place: its address and its size, packed in one number of 64 bits
//        r6 letGo: and r7: only handed on
//   Out: r3 = a leftover
// (name unconfirmed)
H3_REPLACE_INT(822AAE18, stream_cache_add_block, {
    constexpr uint32_t kPageEntrySize = 24, kMustNotMove = 2;
    const uint32_t cache = ctx.r3.u32, entry = ctx.r4.u32;
    const uint32_t pieces = ctx.r7.u32, letGo = ctx.r6.u32;
    const uint64_t place = ctx.r5.u64;
    const uint32_t home = ctx.r1.u32;  // the caller's part of the stack, where a function can keep its arguments
    GuestFrame frame(ctx, base, 96);
    Store64(home + 32, place);
    const uint32_t address = Load32(home + 32), size = Load32(home + 36), number = entry & 0xFFFF;
    const uint32_t block = Element(Load32(cache), entry, kBlockSize);
    // A question about it is asked with {its handle, its address, and the two stores where its data comes from}
    const uint32_t about = frame.Address(0);
    Store32(about, entry);
    Store32(about + 8, Load32(cache + 48));
    Store32(about + 12, Load32(cache + 52));
    Store32(about + 4, block);
    // Are the pages there free?
    const uint32_t added = Call(ctx, base, resource_cache_add_at, Load32(cache + 12), entry, ShiftRight(address - Load32(cache + 16),
        Load32(cache + 4)), size);
    if (added != entry)
        return added;
    const auto Pages = [&] { return Element(Load32(Load32(cache + 12) + 112), entry, kPageEntrySize); };
    const uint32_t pageCount = Load32(Pages() + 4), pageBits = Load32(Load32(cache + 12) + 60);
    Store32(block + 12, address);
    Store32(block + 16, ShiftLeft(pageCount, pageBits));
    Store8(block + 2, Load8(block + 2) | kHasMemory);
    // One that is needed must keep its place
    if (True(Call(ctx, base, cache_block_is_needed, about)))
        Store16(Pages() + 2, Load16(Pages() + 2) | kMustNotMove);
    const uint32_t blockNow = Element(Load32(cache), entry, kBlockSize), before = Load8(blockNow + 3);
    Store8(blockNow + 3, kIsBeingRead);
    // It isn't one of the loaded ones any more
    if (before >= kIsInUse)
        ClearBit(cache + 36, number);
    if (before >= kIsLoaded)
        ClearBit(cache + 28, number);
    return Call(ctx, base, store_entry_change_state, cache, entry, letGo, pieces);
})

// Adds something to the list of what must be read from the disc. At most 1,500 can wait.
//   In:  r3 reads: the list (see below)
//        r4 entry: the handle of what is wanted
//        r5 request: where it is on the disc and where it shall go, 56 bytes {.., +20 how many bytes, ..}
//   Out: r3 = 1 if there was room, else 0
// (name unconfirmed)
H3_REPLACE_INT(822AAF90, stream_reads_add, {
    constexpr uint32_t kMost = 1500, kRequestSize = 56, kWaits = 5;
    // Four lists for the same things, each one with its own number of entries behind it
    constexpr uint32_t kOrders = 8, kOrderCount = 12008;        // {which comes first, +4 its number}
    constexpr uint32_t kRequests = 12016, kRequestCount = 96016;
    constexpr uint32_t kHandles = 96024, kHandleCount = 102024;
    constexpr uint32_t kStates = 102028, kStateCount = 108028;
    constexpr uint32_t kBytes = 108032, kTooMany = 108044, kSorter = 108056;
    const uint32_t reads = ctx.r3.u32, entry = ctx.r4.u32, request = ctx.r5.u32;
    // Both are handed on with all 8 bytes of the register
    const h3::native::Whole wholeEntry{ctx.r4.u64}, wholeRequest{ctx.r5.u64};
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 32);
    // Gives the place of a new entry
    const auto Append = [&](uint32_t list, uint32_t countAt, uint32_t size) {
        const uint32_t count = Load32(reads + countAt);
        Store32(reads + countAt, count + 1);
        return reads + list + count * size;
    };
    if (Load32(reads + kRequestCount) == kMost)
    {
        Store32(reads + kTooMany, Load32(reads + kTooMany) + 1);
        return 0;
    }
    const uint32_t number = Load32(reads + kHandleCount);
    const uint32_t copy = Append(kRequests, kRequestCount, kRequestSize);
    for (uint32_t at = 0; at < kRequestSize; at += 8)
        Store64(copy + at, Load64(request + at));
    Store32(Append(kHandles, kHandleCount, 4), entry);
    // How urgent is it? That decides an object which the owner of the list has chosen
    const uint32_t sorter = Load32(reads + kSorter);
    const uint32_t order = CallMethod(ctx, base, sorter, 16, wholeEntry, wholeRequest);
    Store64(Append(kOrders, kOrderCount, 8), uint64_t(order) << 32 | number);
    Store32(Append(kStates, kStateCount, 4), kWaits);
    Store32(reads + kBytes, Load32(request + 20) + Load32(reads + kBytes));
    return 1;
})

// Tells a listener that a block of the level's data couldn't be loaded, if it is one that must be there.
//   In:  r3 listener {its functions: +0 a block is missing, +4 reading it failed, +8 it is damaged}
//        r4 the block: its handle and its address, packed in one number of 64 bits
//        r5 two more words about it, packed in the same way
//        r6 to r9: only handed on
//   Out: r3 = a leftover
// (name unconfirmed)
H3_REPLACE_INT(822AB290, stream_entry_tell_state, {
    constexpr uint32_t kIsMissing = 0, kCouldNotRead = 4, kHasWrongBytes = 8;
    const uint32_t listener = ctx.r3.u32;
    // All are handed on with all 8 bytes, because two numbers may be packed in one
    const h3::native::Whole about{ctx.r4.u64}, more{ctx.r5.u64}, fourth{ctx.r6.u64}, fifth{ctx.r7.u64}, sixth{ctx.r8.u64}, seventh{ctx.r9.u64};
    const uint32_t home = ctx.r1.u32;  // the caller's part of the stack, where a function can keep its arguments
    GuestFrame frame(ctx, base, 32);
    Store64(home + 32, about.bits);
    Store64(home + 40, more.bits);
    const uint32_t block = Load32(home + 36), marks = Load8(block + 2);
    if ((marks & (kReadFailed | kIsDamaged)) == 0 || Short(block + 6) < kMustBeThere)
        return listener;
    CallMethod(ctx, base, listener, kIsMissing, about, more, fourth, fifth, sixth, seventh, marks & kIsDamaged);
    if ((Load8(block + 2) & kReadFailed) != 0)
        CallMethod(ctx, base, listener, kCouldNotRead);
    if ((Load8(block + 2) & kIsDamaged) != 0)
        CallMethod(ctx, base, listener, kHasWrongBytes);
    return ctx.r3.u32;
})

// Reads all parts of a level that must be in memory from the disc: collects what is missing (up to 1,500 at a time), sorts it by its
// place on the disc and reads it, until nothing is missing.
//   In:  r3 cache: the cache {the table of its entries, .., +28 and +36 two lists of bits, .., +44 the reader, +48 and +52 its store}
//        r4 room
//        r5 withWanted: 1: also those that aren't needed yet, but wanted
//        r6 readsThird: 1: those of the third kind are read; 0: they only get their room
//        r7 listener: who is told about each entry that was read
//   Out: r3 = 1 if everything could be read, else 0
// (name unconfirmed)
H3_REPLACE_INT(822AB380, stream_cache_load_all, {
    // An entry (20 bytes) {.., +2 (byte) bits, +3 (byte) its state, .., +6 (2 bytes) who needs it}
    constexpr uint32_t kEntrySize = 20, kBits = 2, kState = 3, kNeed = 6;
    enum EntryBits : uint32_t { kCouldNotBeRead = 2, kIsUseless = 4 };
    enum State : uint32_t { kNotThere = 1, kIsThere = 2, kInFirstList = 3, kInSecondList = 4 };
    enum Need : int32_t { kWanted = 1, kThirdKind = 2, kNeeded = 3 };  // 3 and more: needed
    // The list of what to read {its functions, +4 and those of its order, +8 for each its place on the disc and its number (8 bytes),
    // +12008 how many, +12016 the orders for the disc, 56 bytes each, +96016 how many entries it is about, +96024 which ones, +102024 how
    // many answers, +102028 the answers: 0 = it was read, .., +108044 1: there is more than fits, +108048 the cache, its reader, its store}
    constexpr uint32_t kMostReads = 1500, kCount = 12008, kOrders = 12016, kOrderSize = 56, kEntryCount = 96016, kEntries = 96024;
    constexpr uint32_t kAnswerCount = 102024, kAnswers = 102028, kThereIsMore = 108044, kOwner = 108048;
    const uint32_t cache = ctx.r3.u32, room = ctx.r4.u32, withWanted = ctx.r5.u32, readsThird = ctx.r6.u32, listener = ctx.r7.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 108224);
    const uint32_t entryAt = frame.Address(0), search = frame.Address(4), told = frame.Address(16), reads = frame.Address(32);
    const auto Entry = [&](uint32_t handle) { return Load32(Load32(cache) + 68) + (handle & 0xFFFF) * kEntrySize; };
    bool isGood = true, isDone = false;
    while (isGood && !isDone)
    {
        // Begin with an empty list
        const uint32_t store = Load32(cache + 48), reader = Load32(cache + 44);
        Store32(reads, kReadsFunctions);
        Store32(reads + 4, kReadListFunctions);
        Store32(reads + kCount, 0);
        for (uint32_t i = 0; i < kMostReads; ++i)
            FillWords(reads + kOrders + i * kOrderSize, 0, 2);
        Store32(reads + kEntryCount, 0);
        Store32(reads + kAnswerCount, 0);
        Store32(reads + 108028, 0);
        Store32(reads + 108032, 0);
        Store32(reads + 108040, 0);
        Store32(reads + kThereIsMore, 0);
        Store32(reads + kOwner, cache);
        Store32(reads + kOwner + 4, reader);
        Store32(reads + kOwner + 8, store);

        // Go through all entries: what is missing? {the table, +4 the entry's handle, +8 its number}
        Store32(search, Load32(cache));
        Store32(search + 8, kNone);
        Store32(search + 4, kNone);
        const auto Next = [&] {
            Store32(entryAt, Call(ctx, base, data_iterator_next, search));
            return Load32(entryAt) != 0;
        };
        while (Next())
        {
            const uint32_t handle = Load32(search + 4), entry = Entry(handle);
            if (Load8(entry + kState) >= kIsThere)
                continue;
            const int32_t need = Short(entry + kNeed);
            if (need >= kNeeded || (need == kWanted && True(withWanted)) || (need == kThirdKind && True(readsThird)))
                Call(ctx, base, stream_store_begin_reading, cache, handle, reads, room);
            else if (need == kThirdKind)
                Call(ctx, base, store_entry_get_room, cache, handle, room);
        }

        // Read now. Which ones were read well?
        const bool couldRead = True(Call(ctx, base, resource_reads_run_now, reads));
        const uint32_t count = Load32(reads + kEntryCount);
        for (uint32_t i = 0; i < count; ++i)
        {
            const uint32_t handle = Load32(reads + kEntries + i * 4), answer = Load32(reads + kAnswers + i * 4);
            const uint32_t entry = Entry(handle);
            // For the listener: the entry, and the cache's store, two words each
            Store32(told + 8, Load32(cache + 48));
            Store32(told, handle);
            Store32(told + 12, Load32(cache + 52));
            Store32(told + 4, entry);
            if (answer == 0)
                Call(ctx, base, store_entry_change_state, cache, handle, 1u, room);
            else
            {
                // It is not there. Take it out of the lists in which it was because of its old state
                const auto ClearBit = [&](uint32_t list) {
                    const uint32_t word = Load32(list) + ((handle & 0xFFFF) >> 5) * 4;
                    Store32(word, Load32(word) & ~ShiftBit(handle & 31));
                };
                const uint32_t state = Load8(entry + kState);
                Store8(entry + kState, kNotThere);
                if (state >= kInSecondList)
                    ClearBit(cache + 36);
                if (state >= kInFirstList)
                    ClearBit(cache + 28);
                Store8(entry + kBits, Load8(entry + kBits) | kCouldNotBeRead);
            }
            if ((Load8(entry + kBits) & (kIsUseless | kCouldNotBeRead)) != 0)
                isGood = false;
            Call(ctx, base, stream_entry_tell_state, listener, h3::native::Whole{Load64(told)}, h3::native::Whole{Load64(told + 8)});
        }
        isDone = !couldRead || Load32(reads + kThereIsMore) == 0;
    }
    return isGood;
})

// Reads the blocks of a level from the disc one after the other, waits for each, and tells a listener about those that are missing.
//   In:  r3 the cache
//        r4 extra: handed on
//        r5 withUseful: 1: also those that aren't necessary, but useful
//        r6 readsThird: 1: also those that only need their place; 0: they get their place, but nothing is read
//        r7 the listener
//   Out: r3 = 1 if all are there, else 0
// (name unconfirmed)
H3_REPLACE_INT(822AB6F8, stream_cache_load_each, {
    const uint32_t cache = ctx.r3.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 112);
    const uint32_t listener = ctx.r7.u32, readsThird = ctx.r6.u32, withUseful = ctx.r5.u32, extra = ctx.r4.u32;
    // Who reads: a list that takes one order and reads at once
    const uint32_t reader = frame.Address(0), search = frame.Address(16), about = frame.Address(32);
    Store32(reader + 4, cache);
    Store32(reader, kNowFunctions);
    uint32_t areAllThere = 1;
    ForEachEntry(ctx, base, search, Load32(cache), [&](uint32_t handle) {
        // What the listener is told: {its handle, its address, and the two stores where its data comes from}
        const uint32_t block = Element(Load32(cache), handle, kBlockSize);
        Store32(about + 8, Load32(cache + 48));
        Store32(about, handle);
        Store32(about + 12, Load32(cache + 52));
        Store32(about + 4, block);
        if (Load8(block + 3) < kIsBeingRead)
        {
            const int32_t need = Short(block + 6);
            const bool isRead = need >= kMustBeThere || (need == kUseful && True(withUseful)) || (need == kNeedsPlace && True(readsThird));
            if (isRead)
                Call(ctx, base, stream_store_begin_reading, cache, handle, reader, extra);
            else if (need == kNeedsPlace)
                Call(ctx, base, store_entry_get_room, cache, handle, extra);
        }
        // Wait until it is read
        while (Load8(block + 3) == kIsBeingRead)
        {
            CallMethod(ctx, base, Load32(cache + 44), 4);
            Call(ctx, base, stream_store_finish_reading, cache, extra);
        }
        if (Short(block + 6) >= kMustBeThere && (Load8(block + 2) & (kReadFailed | kIsDamaged)) != 0)
            areAllThere = 0;
        Call(ctx, base, stream_entry_tell_state, listener, h3::native::Whole{Load64(about)}, h3::native::Whole{Load64(about + 8)});
    });
    return areAllThere;
})

// Throws out all blocks of the level's data that nobody needs any more.
H3_REPLACE_INT(822AC478, stream_cache_release_unwanted, {
    const uint32_t cache = ctx.r3.u32;
    GuestFrame frame(ctx, base, 32);
    ForEachEntry(ctx, base, frame.Address(0), Load32(cache), [&](uint32_t handle) {
        const uint32_t block = Element(Load32(cache), handle, kBlockSize);
        const int32_t need = Short(block + 6);
        const bool isNeeded = need == kUseful || need == kNeedsPlace || need == kMustBeThere;
        // One for which nothing is decided yet may still be asked for
        const bool mayBeNeeded = need == 0 && (Load8(block + 2) & kWasAskedFor) != 0;
        if (!isNeeded && !mayBeNeeded)
            Call(ctx, base, cache_block_unload, cache, handle);
    });
    return 0;
})

// Throws out blocks of the level's data that aren't necessary just now, until enough memory is free.
// (name unconfirmed)
H3_REPLACE_INT(822AC628, stream_cache_make_room, {
    const uint32_t cache = ctx.r3.u32, wanted = ctx.r4.u32;
    GuestFrame frame(ctx, base, 80);
    // The search on the stack: {what was found, the table, the handle, how far it is}
    const uint32_t search = frame.Address(0);
    Store32(search + 4, Load32(cache));
    Store32(search + 12, kNone);
    Store32(search + 8, kNone);
    for (uint32_t freed = 0; freed < wanted;)
    {
        const uint32_t found = Call(ctx, base, data_iterator_next, search + 4);
        Store32(search, found);
        if (found == 0)
            break;
        const uint32_t handle = Load32(search + 8), block = Element(Load32(cache), handle, kBlockSize), marks = Load8(block + 2);
        const int32_t need = Short(block + 6);
        const bool mustStay = need >= kNeedsPlace || (need == 0 && (marks & kWasAskedFor) != 0);
        if (mustStay || (marks & kHasMemory) == 0)
            continue;
        const uint32_t sizes = Load32(cache + 48);
        Call(ctx, base, cache_block_unload, cache, handle);
        // What it had, in whole pages
        const uint32_t size = CallMethod(ctx, base, sizes, 4, handle), pageBits = Load32(cache + 4);
        freed += (size + ShiftBit(pageBits) - 1) & ShiftLeft(kNone, pageBits);
    }
    return ctx.r3.u32;
})

// Prepares a sorting step for numbers of 64 bits: puts the first, the middle and the last one in order, and for long lists nine of them.
// The middle is then a good number to split the list.
//   In:  r3 first: where the list begins
//        r4 middle: its middle
//        r5 last: its last number
// (name unconfirmed)
H3_REPLACE_INT(822AD5F8, sort_long_choose_middles, {
    const uint32_t first = ctx.r3.u32, middle = ctx.r4.u32, last = ctx.r5.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    // Puts three numbers in order by changing two of them at a time
    auto orderTwo = [](uint32_t low, uint32_t high) {
        const uint64_t a = Load64(low);
        const uint64_t b = Load64(high);
        if (b < a)
        {
            Store64(low, b);
            Store64(high, a);
        }
    };
    auto orderThree = [&](uint32_t low, uint32_t between, uint32_t high) {
        orderTwo(low, between);
        orderTwo(between, high);
        orderTwo(low, between);
    };

    constexpr int32_t kLong = 40, kNumberBytes = 8;
    // How many numbers are there? 8 bytes each
    const int32_t count = int32_t(last - first) >> 3;
    if (count <= kLong)
    {
        orderThree(first, middle, last);
        return ctx.r3.u32;
    }
    // Nine numbers of a long list: three at each end and three in the middle. The middle one of each three, and of these again the middle one
    const uint32_t step = uint32_t((count + 1) / 8 * kNumberBytes);
    orderThree(first, first + step, first + 2 * step);
    orderThree(middle - step, middle, middle + step);
    orderThree(last - 2 * step, last - step, last);
    orderThree(first + step, middle, last - step);
    return ctx.r3.u32;
})

// Takes the memory for the state of the cache for parts of a level: the list of the entries, and seven lists with one bit for each.
//   In:  r3 control: the state
//        r4 count: how many entries
//        r5 store1: a store that it needs
//        r6 store2: one more
//        r7 store3: one more
//        r8 allocator: what gives the memory
// (name unconfirmed)
H3_REPLACE_INT(822AD860, cache_control_initialize, {
    constexpr uint32_t kControllerName = 0x820415E4;  // "tag resource cache controller"
    constexpr uint32_t kEntries = 8;                  // where the state has the list of the entries
    // Where the state has its lists of bits {the bits, how many}, in the order in which they are made. And where on the stack the piece of
    // the order for that list stands
    struct BitList { uint32_t inState, onStack; };
    constexpr BitList kBitLists[] = {{52, 104}, {60, 88}, {12, 56}, {20, 8}, {28, 24}, {36, 40}, {44, 72}};
    const uint32_t control = ctx.r3.u32, count = ctx.r4.u32, allocator = ctx.r8.u32, places = count * 2;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 288);
    Store32(control, allocator);
    Store32(control + 68, ctx.r5.u32);
    Store32(control + 72, ctx.r6.u32);
    Store32(control + 76, ctx.r7.u32);

    // An order for memory for all lists at once: a list of pieces {its functions, where the address goes, ..}
    const uint32_t order = frame.Address(160), entriesPiece = frame.Address(128);
    Store32(entriesPiece, kTablePart);
    Store32(entriesPiece + 4, control + kEntries);
    Store32(entriesPiece + 8, kTextCacheControlState);
    Store32(entriesPiece + 12, places);
    Store32(entriesPiece + 16, 8);
    Store32(entriesPiece + 20, 2);
    Store32(order, entriesPiece);
    uint32_t pieces = 1;
    for (const BitList& list : kBitLists)
    {
        const uint32_t piece = frame.Address(list.onStack);
        Store32(piece, kBitsPart);
        Store32(piece + 4, control + list.inState);
        Store32(piece + 8, places);
        Store32(order + pieces * 4, piece);
        ++pieces;
    }
    Call(ctx, base, layout_place_parts, allocator, h3::native::Whole{uint64_t(pieces) << 32 | order}, kControllerName, control + 4);

    // No part is known yet, and nothing is marked in any of the lists of bits
    const uint32_t entries = Load32(control + kEntries);
    Store8(entries + 41, 1);
    Call(ctx, base, piece_store_reset, entries);
    for (const BitList& list : kBitLists)
        Call(ctx, base, memory_fill, Load32(control + list.inState), 0u, (Load32(control + list.inState + 4) + 31) / 32 * 4);
    Store32(control + 80, control);
    Store32(control + 84, 0);
    Store8(control + 94, 0);
    Store8(control + 95, 0);
    return ctx.r3.u32;
})

// A level ends: takes all marks from the entries and lets go of what they stand for.
//   In:  r3 control: the state
//        r4 the cache
//   Out: r3 = a leftover
// (name unconfirmed)
H3_REPLACE_INT(822ADA78, cache_control_release_level, {
    const uint32_t control = ctx.r3.u32, cache = ctx.r4.u32;
    GuestFrame frame(ctx, base, 48);
    constexpr uint32_t kHalfSize = 8, kAllMarks = 2 | 4 | 8;
    ForEachEntry(ctx, base, frame.Address(0), Load32(control + 8), [&](uint32_t handle) {
        // {.., +2 (byte) marks: who needs it}
        const uint32_t half = Element(Load32(control + 8), handle, kHalfSize);
        Store8(half + 2, Load8(half + 2) & ~kAllMarks);
        Call(ctx, base, pooled_reference_drop, control, handle);
        ClearBit(Load32(cache) + 28, handle & 0xFFFF);
    });
    return Call(ctx, base, cache_control_tidy, control, cache);
})

// Lets go of the halves of all resources that aren't used any more.
// (name unconfirmed)
H3_REPLACE_INT(822ADF60, cache_control_tidy, {
    const uint32_t control = ctx.r3.u32, cache = ctx.r4.u32;
    GuestFrame frame(ctx, base, 48);
    constexpr uint32_t kHalfSize = 8, kLevelNeedsIt = 2, kFirstStays = 8;
    ForEachEntry(ctx, base, frame.Address(0), Load32(control + 8), [&](uint32_t handle) {
        const uint32_t marks = Load8(Element(Load32(control + 8), handle, kHalfSize) + 2);
        // The top bit of the handle tells which half it is
        const bool isSecond = handle >> 31 != 0;
        if ((marks & kLevelNeedsIt) != 0 || (!isSecond && (marks & kFirstStays) != 0))
            return;
        // Nobody may use it any more, and its data goes
        Call(ctx, base, resource_half_release, control, handle, cache);
        Call(ctx, base, cache_entry_unlink, control, handle);
    });
    return 0;
})

// Takes a value out of one of the short lists that share one big piece of memory. Entries with that value vanish, the others move up.
//   In:  r3 the lists: +8 the big piece of memory, +16 where each one begins
//        r4 which: which list
//        r5 the value
H3_REPLACE_INT(822AEE30, interned_list_remove_value, {
    const uint32_t lists = ctx.r3.u32, which = ctx.r4.u32, value = ctx.r5.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    // {.., +2 (2 bytes) its first place, +4 how many values, 4 bytes each}
    const uint32_t list = Element(Load32(lists + 16), which, 8);
    const uint32_t begin = Load32(lists + 12) + Load16(list + 2) * 4, end = begin + Load16(list + 4) * 4;
    uint32_t to = begin;
    for (uint32_t from = begin; from != end; from += 4)
        if (const uint32_t kept = Load32(from); kept != value)
        {
            // Until the first one is found, all stay where they are
            if (to != from)
                Store32(to, kept);
            to += 4;
        }
    Store16(list + 4, (to - begin) / 4);
    return lists;
})

// Tells a writer into which piece of memory it shall write.
//   In:  r3 the writer
//   Out: r3 = 1
H3_REPLACE_INT(822AF530, copy_unpacker_begin, {
    const uint32_t writer = ctx.r3.u32;
    const uint64_t whole2 = ctx.r4.u64;
    Store64(writer + 4, whole2);
    Store64(writer + 12, whole2);
    return 1;
})

// Writes bytes into a piece of memory, each one turned around with a secret byte, and moves on behind them.
//   In:  r3 writer {.., +12 where it writes next, +16 how much room is left, +20 (byte) the secret}
//        r4 what to write: its address and its size, packed in one number of 64 bits
//        r5 written: gets where they were written and how many, if this isn't 0
//   Out: r3 = 1
H3_REPLACE_INT(822AF548, copy_unpacker_add, {
    const uint32_t writer = ctx.r3.u32, written = ctx.r5.u32;
    const uint64_t bytes = ctx.r4.u64;
    const uint32_t home = ctx.r1.u32;  // the caller's part of the stack, where a function can keep its arguments
    GuestFrame frame(ctx, base, 48);
    Store64(home + 24, bytes);
    const uint32_t from = Load32(home + 24), size = Load32(home + 28), to = Load32(writer + 12);
    // Copy them first, then change them in their new place
    Call(ctx, base, memory_copy, to, from, size);
    const uint32_t secret = Load8(writer + 20);
    for (uint32_t i = 0; i < size; ++i)
        Store8(to + i, Load8(to + i) ^ secret);
    const uint32_t room = Load32(writer + 16);
    Store32(writer + 12, Load32(writer + 12) + size);
    Store32(writer + 16, room - size);
    if (written != 0)
        Store64(written, uint64_t(to) << 32 | size);
    return 1;
})

// For a camera: collects the rooms of the level that can be seen through doors from its own room, and makes a shape of what is visible
// for each.
//   In:  r3 camera: the shape of what the camera sees (560 bytes)
//        r4 room: the part of the level and the room, one byte each
//        r5 list: gets the rooms {(2 bytes) 1, .., +16 the camera, .., +3376 (2 bytes) how many rooms, +3378 the rooms, 26 bytes each, ..,
//          +6708 their order, 4 bytes each, +7220 (2 bytes) how many shapes, .., +7232 the shapes, 368 bytes each}
//   Out: r3 = a leftover
// (name unconfirmed)
H3_REPLACE_INT(822B11D8, camera_collect_rooms_behind_doors, {
    constexpr uint32_t kRoomComesLater = 0x822B1180;  // the function that compares two rooms
    constexpr uint32_t kCamera = 16, kCameraSize = 560, kRoomCount = 3376, kRooms = 3378, kRoomSize = 26, kOrder = 6708;
    constexpr uint32_t kShapeCount = 7220, kShapes = 7232, kShapeSize = 368, kNoPart = 255;
    constexpr int32_t kMostRooms = 128, kMostShapes = 512;
    const uint32_t camera = ctx.r3.u32, room = ctx.r4.u32, list = ctx.r5.u32;
    const uint32_t home = ctx.r1.u32;  // the caller's part of the stack, where a function can keep its arguments
    GuestFrame frame(ctx, base, 640);
    Store16(home + 30, room);
    Call(ctx, base, memory_copy, list + kCamera, camera, kCameraSize);
    const uint32_t itsPart = Load8(home + 30);
    Store16(list + kRoomCount, 0);
    Store16(list, 1);
    Store16(list + kShapeCount, 0);
    // The camera is outside of the level
    if (itsPart == kNoPart)
        return ctx.r3.u32;
    // Which rooms can be seen through the doors? 256 bits for each part of the level
    const uint32_t visible = frame.Address(0);
    Call(ctx, base, cluster_get_visible_through_doors, room, visible);
    const uint32_t parts = Load32(kLoadedParts), scenario = Load32(kScenarioTag);
    for (uint32_t part = 0; part < 32; ++part)
    {
        if ((parts & ShiftBit(part)) == 0)
            continue;
        const uint32_t definition = TagData(Load32(Load32(scenario + 24) + part * 108 + 12));
        for (uint32_t i = 0; int32_t(i) < int32_t(Load32(definition + 180)); ++i)
        {
            if ((Load32(visible + (part * 8 + (i >> 5)) * 4) & ShiftBit(i & 31)) == 0)
                continue;
            const int32_t number = Short(list + kRoomCount);
            if (number >= kMostRooms)
                continue;
            // {the part, the room, +2 (2 bytes) how many shapes, .., +14 (2 bytes) the first of them}
            const uint32_t entry = list + kRooms + uint32_t(number) * kRoomSize;
            Store32(list + kOrder + uint32_t(number) * 4, uint32_t(number));
            Store8(entry, part);
            Store8(entry + 1, i);
            Store16(entry + 2, 0);
            Store16(entry + 14, kNone);
            const uint32_t shape = SignedShort(list + kShapeCount);
            Store16(list + kRoomCount, Load16(list + kRoomCount) + 1);
            if (int32_t(shape) >= kMostShapes)
                continue;
            // What can be seen there: as much as the camera itself sees
            Store16(list + kShapeCount, shape + 1);
            Call(ctx, base, visible_shape_make, camera, 0u, camera + 252, list + kShapes + shape * kShapeSize);
            const uint32_t firstShape = Load16(entry + 14);
            Store16(entry + 2, Load16(entry + 2) + 1);
            if (firstShape == 0xFFFF)
                Store16(entry + 14, shape);
        }
    }
    // Sort them by the part of the level and the number of the room
    const uint32_t roomCount = SignedShort(list + kRoomCount);
    if (roomCount < 2)
        return ctx.r3.u32;
    return Call(ctx, base, sort_values, list + kOrder, roomCount, kRoomComesLater, list);
})

// Says whether a place is in a cone, for example in the light of a lamp.
//   In:  r3 the place
//        r4 matrix: where the cone begins (+40)
//        r5 direction: the direction of the cone
//        r8 distance: gets how far along the cone the place is, if this isn't 0
//        f1 length: how long the cone is
//        f2 width: how wide it is at its end
//   Out: r3 = 1 or 0
H3_REPLACE_INT(822B2368, place_is_in_cone, {
    const double width = ctx.f2.f64;
    const double length = ctx.f1.f64;
    const uint32_t place = ctx.r3.u32, matrix = ctx.r4.u32, direction = ctx.r5.u32, distance = ctx.r8.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 64);
    const double tiny = Real(kTenThousandth);
    // Is there a direction at all, and is the cone a real one?
    const bool hasDirection = std::fabs(Real(direction)) > tiny || std::fabs(Real(direction + 4)) > tiny || std::fabs(Real(direction + 8)) > tiny;
    if (!hasDirection || !(length > tiny) || !(width > tiny))
        return 0;
    // The angle of the cone, from its length and its width
    ctx.f1.f64 = width;
    ctx.f2.f64 = length;
    Call(ctx, base, game_atan2);
    ctx.f1.f64 = Single(Single(ctx.f1.f64) * Real(kTwo));
    Call(ctx, base, math_cosine);
    const double cosine = Single(ctx.f1.f64);
    const double directionX = Real(direction), directionY = Real(direction + 4), directionZ = Real(direction + 8);
    const double x = Real(place), y = Real(place + 4), z = Real(place + 8);
    // The way from the beginning of the cone to the place, and how far along the direction that is
    const double wayX = Single(x - Real(matrix + 40)), wayY = Single(y - Real(matrix + 44)), wayZ = Single(z - Real(matrix + 48));
    const double along = Single(directionY * wayY + Single(directionZ * wayZ + Single(directionX * wayX)));
    // In front of it, and not too far away?
    if (along < Real(kZero) || along > length)
        return 0;
    // And near enough to the middle? The numbers are squares, which saves a square root
    const double distanceSquared = Single(wayY * wayY + Single(wayX * wayX + Single(wayZ * wayZ)));
    if (Single(along * along) < Single(Single(distanceSquared * cosine) * cosine))
        return 0;
    if (distance == 0)
        return 1;
    // (The original adds in another order here, which can change the last digit)
    StoreFloat(distance, Single(directionX * Single(x - Real(matrix + 40)) +
        Single(directionZ * Single(z - Real(matrix + 48)) + Single(directionY * Single(y - Real(matrix + 44))))));
    return 1;
})

// Says whether one of the units in a list sees a flag of the scenario. For scripts.
//   In:  r3 list: the list of the objects
//        r4 flag: which flag
//        f1 angle: how far from the middle of the view it still counts, in degrees
//   Out: r3 = 1 or 0
H3_REPLACE_INT(822BA5B0, objects_can_see_flag, {
    constexpr uint32_t kUnits = 0x1003;                                       // the types of objects that can see
    constexpr uint32_t kFlagCount = 1072, kFlags = 1076, kFlagSize = 28;      // in the scenario
    const uint32_t list = ctx.r3.u32, flag = Signed16(ctx.r4.u32);
    const double angle = ctx.f1.f64;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 64);
    if (list == kNone)
        return 0;
    const uint32_t position = frame.Address(0);  // the next entry of the list
    Store32(position, Load32(TlsElement(ctx, tls::kObjectLists, list, 12) + 8));
    uint32_t object = Call(ctx, base, object_list_get_next, list, position), next = Load32(position);
    while (object != kNone)
    {
        if (Call(ctx, base, object_try_and_get_and_verify_type, object, kUnits) != 0)
        {
            const uint32_t scenario = Load32(kScenarioTag);
            if (int32_t(flag) >= 0 && int32_t(flag) < int32_t(Load32(scenario + kFlagCount)))
            {
                ctx.f1.f64 = Single(angle * Real(kDegree));
                if (True(Call(ctx, base, unit_looks_at_point, object, Load32(scenario + kFlags) + flag * kFlagSize + 8)))
                    return 1;
            }
        }
        if (next == kNone)
            break;
        // The next one. An entry: {.., +4 the object, +8 the entry behind it}
        const uint32_t entries = TlsSlot(ctx, tls::kObjectListEntries);
        const uint32_t entry = Load32(entries + 68) + (next & 0xFFFF) * Load32(entries + 36);
        next = Load32(entry + 8);
        object = Load32(entry + 4);
    }
    return 0;
})

// Goes through the objects of one kind that the scenario's maker put into a folder, and deletes those that aren't used by a player,
// held, or carried.
//   In:  r3 the folder
//        r4 list: the objects of this kind in the scenario: {how many, their address}
//        r6 size: how many bytes each of them has
//   Out: r3 = a leftover
// (name unconfirmed)
H3_REPLACE_INT(822BAE68, folder_objects_may_go, {
    constexpr uint32_t kType = 62, kFolder = 66;                         // in an entry of the scenario
    constexpr uint32_t kFirstOfType = 588, kPlacedObjects = 644;         // in the globals of all objects
    constexpr uint32_t kUnits = 0x1003, kWeapon = 1 << 2, kEquipment = 1 << 3;
    const uint32_t folder = ctx.r3.u32, list = ctx.r4.u32, size = ctx.r6.u32;
    GuestFrame frame(ctx, base, 112);
    // What an object hangs on in the end: for a weapon in a hand it is the character, or the vehicle in which it sits
    const auto Whole = [&](uint32_t object) {
        for (uint32_t carrier; (carrier = Load32(Data(ctx, object) + 16)) != kNone;)
            object = carrier;
        return object;
    };
    // Is it a player's character, or does one sit in it?
    const auto PlayerUses = [&](uint32_t object) {
        const uint32_t whole = Whole(object), playerAt = frame.Address(0), search = frame.Address(4);
        bool isUsed = false;
        BeginTableSearch(search, TlsSlot(ctx, kPlayers));
        const auto Next = [&] {
            // Go through all entries of the table that are in use
            const uint32_t player = Call(ctx, base, data_iterator_next, search);
            Store32(playerAt, player);
            return player;
        };
        while (const uint32_t player = Next())
            if (const uint32_t unit = Load32(player + 40); unit != kNone && Whole(unit) == whole)
                isUsed = true;
        return isUsed;
    };
    const auto IsUsed = [&](uint32_t object, uint32_t typeBit) {
        if ((typeBit & kUnits) != 0)
            return PlayerUses(object);
        const uint32_t data = Data(ctx, object);
        if ((typeBit & kWeapon) != 0)  // {.., +353 somebody has it, .., +364 who}
            return Load8(data + 353) != 0 && Load32(data + 364) != kNone;
        return (typeBit & kEquipment) != 0 && Load8(data + 353) != 0;
    };

    for (int32_t index = 0; index < int32_t(Load32(list)); index = int16_t(index + 1))
    {
        const uint32_t entry = Load32(list + 4) + uint32_t(index) * size;
        if (SignedShort(entry + kFolder) != folder)
            continue;
        // Which object was made from this entry?
        const uint32_t type = Signed8(Load8(entry + kType)), globals = TlsSlot(ctx, tls::kObjectGlobals);
        const uint32_t firstOfType = Load32(globals + kFirstOfType + type * 4);
        if (firstOfType == kNone)
            continue;
        const uint32_t object = Load32(globals + kPlacedObjects + (firstOfType + uint32_t(index)) * 4);
        if (object != kNone && !IsUsed(object, ShiftBit(type)))
            Call(ctx, base, object_delete, object);
    }
    return ctx.r3.u32;
})

// Makes the empty tables that say where each resource (a picture, a sound ..) is in memory and which part of the program still needs it.
// A resource has two halves that are loaded one by one, so most tables have two entries for each.
//   In:  r3 tables {(address) itself, +4 the addresses, 20 bytes for each resource, +12 the halves, 8 bytes each, +20 and +28 a bit for each
//          half, +36 a bit for each resource, .., +52 the users, +60 the memory of all this, +64 the allocator}. (A table is
//          {how many, the address}, a list of bits {the address, how many})
//        r4 how many resources; r5 how many things of its own a user can have; r6 how many users there are; r7 what gives the memory
//   Out: r3 = a leftover
// (name unconfirmed)
H3_REPLACE_INT(822AEEF0, resource_tables_make, {
    // What to know about a piece of memory: {functions that tell its size and place it, +4 where to note it, +8 how many, +12 begins at a
    // multiple of 2 to the power of this}
    enum : uint32_t { kEntries20 = 0x82041660, kEntries8 = 0x82041668, kEntries32 = 0x82041670, kBytes = 0x820412EC, kBits = 0x820415B8 };
    constexpr uint32_t kUserSize = 32;
    const uint32_t tables = ctx.r3.u32, resources = ctx.r4.u32, own = ctx.r5.u32, users = ctx.r6.u32, allocator = ctx.r7.u32;
    const uint32_t halves = resources * 2;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 304);
    const auto BytesOfBits = [](uint32_t bits) { return (bits + 31) / 32 * 4; };

    // Take the memory for everything in one go
    const uint32_t bitsOfHalves = frame.Address(0), bitsOfOwn = frame.Address(24), list = frame.Address(144);
    struct Piece
    {
        uint32_t at, functions, note, count;
    };
    const Piece pieces[] = {
        { frame.Address(96), kEntries20, tables + 4, resources },
        { frame.Address(32), kEntries8, tables + 12, halves },
        { frame.Address(80), kEntries32, tables + 52, users },
        { frame.Address(112), kBytes, bitsOfHalves, halves * users * 2 },
        { frame.Address(128), kBytes, bitsOfOwn, own * users },
        { frame.Address(8), kBits, tables + 20, halves },
        { frame.Address(64), kBits, tables + 28, halves },
        { frame.Address(48), kBits, tables + 36, resources },
    };
    constexpr uint32_t kPieces = std::size(pieces);
    // How much there is of each isn't known yet: the function below writes it in
    Store32(tables + 64, allocator);
    Store32(bitsOfHalves, 0);
    Store32(bitsOfHalves + 4, 0);
    Store32(bitsOfOwn, 0);
    Store32(bitsOfOwn + 4, 0);
    // Put down for each piece what is needed, and make a list of these orders
    for (uint32_t i = 0; i < kPieces; ++i)
    {
        const auto& [at, functions, note, count] = pieces[i];
        Store32(at, functions);
        Store32(at + 4, note);
        Store32(at + 8, count);
        if (functions == kBytes)
            Store32(at + 12, 2);
        Store32(list + i * 4, at);
    }
    Call(ctx, base, layout_place_parts, allocator, h3::native::Whole{ uint64_t(kPieces) << 32 | list }, 0u, tables + 60);

    // A user: {(address) none yet, +4 the halves it wants, +12 the halves it uses, +20 its own things, all as bits, +28 (byte) ..}
    const uint32_t halvesSize = BytesOfBits(halves), ownSize = BytesOfBits(own);
    for (uint32_t i = 0; i < users; ++i)
    {
        const auto User = [&] { return Load32(tables + 56) + i * kUserSize; };
        Store32(User(), 0);
        Store8(User() + 28, 0);
        Store32(User() + 4, Load32(bitsOfHalves) + i * 2 * halvesSize);
        Store32(User() + 8, halves);
        Store32(User() + 12, Load32(bitsOfHalves) + (i * 2 + 1) * halvesSize);
        Store32(User() + 16, halves);
        Store32(User() + 20, Load32(bitsOfOwn) + i * ownSize);
        Store32(User() + 24, own);
    }

    // Nothing is loaded
    for (const uint32_t bits : { tables + 20, tables + 28, tables + 36 })
        Call(ctx, base, memory_fill, Load32(bits), 0u, BytesOfBits(Load32(bits + 4)));
    const uint32_t addresses = Load32(tables + 8), addressCount = Load32(tables + 4);
    for (uint32_t i = 0; i < addressCount; ++i)
    {
        Store32(addresses + i * 20, kNone);
        for (uint32_t k = 4; k < 20; k += 4)
            Store32(addresses + i * 20 + k, 0);
    }
    const uint32_t halfCount = Load32(tables + 12), firstHalf = Load32(tables + 16);
    for (uint32_t i = 0; i < halfCount; ++i)
        Store64(firstHalf + i * 8, ~uint64_t(0));
    Store32(tables, tables);
    return ctx.r3.u32;
})
