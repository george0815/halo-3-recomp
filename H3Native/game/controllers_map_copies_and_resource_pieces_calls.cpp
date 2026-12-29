// Small services of the game: the motors in the controller, the copies of maps on the hard disk, writing to files, pieces of loaded resources and
// where they are in the memory, the background work, and who is signed in at which controller.
//
// They call other functions of the game or change its memory, in the same order as the original.
// H3Native/README.md explains how to read these functions; names are guesses.

#include "cseries/atomics.h"
#include "game/game_state_layout.h"
#include "objects/call_helpers.h"
#include "replace.h"
#include "types/variables_levels.h"
#include "types/variables_menus.h"
#include "types/variables_network.h"
#include "types/variables_program.h"

#include <cstdint>

H3_GAME_FUNCTION(82080608, system_milliseconds);
H3_GAME_FUNCTION(82081E90, map_get_load_state);
H3_GAME_FUNCTION(82082070, csstrncpy);
H3_GAME_FUNCTION(82082F00, crt_data_block_get);
H3_GAME_FUNCTION(82084740, data_iterator_next);
H3_GAME_FUNCTION(82084C68, game_playback_is_active);
H3_GAME_FUNCTION(82084EF0, io_completion_wait);
H3_GAME_FUNCTION(82086140, resource_piece_make_ready);
H3_GAME_FUNCTION(82086FF0, format_get_element_sizes);
H3_GAME_FUNCTION(82087088, texture_make_header);
H3_GAME_FUNCTION(820878A0, resource_piece_get_address);
H3_GAME_FUNCTION(82087B90, resource_page_set_state);
H3_GAME_FUNCTION(82087F58, changed_bit_iterator_next);
H3_GAME_FUNCTION(82089AE8, user_update_sign_in);
H3_GAME_FUNCTION(8208A4C8, user_is_signed_in);
H3_GAME_FUNCTION(8208A588, controller_get_sign_in_state);
H3_GAME_FUNCTION(8208A590, user_request_start);
H3_GAME_FUNCTION(8208A9D8, console_is_online);
H3_GAME_FUNCTION(8208AA78, user_content_list_update);
H3_GAME_FUNCTION(8208AC48, user_slot_update_state);
H3_GAME_FUNCTION(8208B8A0, party_session_find);
H3_GAME_FUNCTION(82094818, network_game_get_session);
H3_GAME_FUNCTION(82101E00, get_last_error_thunk);
H3_GAME_FUNCTION(82187790, crt_errno_address);
H3_GAME_FUNCTION(821A9940, main_idle);
H3_GAME_FUNCTION(821AB178, wide_text_print);
H3_GAME_FUNCTION(821BF5E8, language_from_console);
H3_GAME_FUNCTION(821E5090, allocation_is_live);
H3_GAME_FUNCTION(821F39B8, map_copy_is_off);  // sound_system_is_paused
H3_GAME_FUNCTION(821F54C8, file_thread_ask_for_start);
H3_GAME_FUNCTION(821F5CA8, map_name_make_path);
H3_GAME_FUNCTION(821F5D50, map_names_are_same);
H3_GAME_FUNCTION(8220E6A0, shared_places_add);
H3_GAME_FUNCTION(8220E9D0, async_task_poll_overlapped);
H3_GAME_FUNCTION(8220EAB0, async_task_complete);
H3_GAME_FUNCTION(82282CE8, user_begin_sign_in_check);
H3_GAME_FUNCTION(822AE5B0, cache_entry_unlink);
H3_GAME_FUNCTION(822AEC30, resource_entry_get_handle);
H3_GAME_FUNCTION(8239DCE8, text_request_set);
H3_GAME_FUNCTION(8242D298, stub_return_false);
H3_GAME_FUNCTION(8247D988, service_tag_make_random);
H3_GAME_FUNCTION(8247DC18, profile_set_short_name_for_internet);
H3_GAME_FUNCTION(8247DD08, user_settings_set_text_flag);
H3_GAME_FUNCTION(82494790, player_message_show);
H3_GAME_FUNCTION(8258E090, memory_copy);  // memcpy
H3_GAME_FUNCTION(8258E5C0, memory_fill);  // memset
H3_GAME_FUNCTION(8258F5B0, game_wcsncmp);  // wcsncmp
H3_GAME_FUNCTION(825944F0, game_fileno);
H3_GAME_FUNCTION(82594978, game_getbuf);
H3_GAME_FUNCTION(82597208, game_write);
H3_GAME_FUNCTION(82599318, game_lseeki64);
H3_GAME_FUNCTION(8259F080, XGetLanguage);
PPC_EXTERN_FUNC(__imp__RtlEnterCriticalSection);
PPC_EXTERN_FUNC(__imp__RtlLeaveCriticalSection);
PPC_EXTERN_FUNC(__imp__XamInputGetCapabilities);
PPC_EXTERN_FUNC(__imp__XamInputSetState);

namespace
{
    using namespace h3::native::objects::call_helpers;
    namespace tls = h3::native::game::tls;  // the list of each thread: where the parts of the game's state are
    using namespace h3::native::vars;
    namespace atomics = h3::native::cseries::atomics;
    using h3::native::Call;
    using h3::native::CallIndirect;
    using h3::native::GuestFrame;
    using h3::native::objects::Load16;
    using h3::native::objects::Load32;
    using h3::native::objects::Load8;
    using h3::native::objects::TlsSlot;

    // A user is one of the up to four people at this console: 2512 bytes each {+0 bits, +2 controller slot, +8 a request, .., +2448 name}
    constexpr uint32_t kUserSize = 2512;
    uint32_t UserIndex(uint32_t user) { return uint32_t(int32_t(user - kConsoleUsers) / int32_t(kUserSize)); }
    constexpr uint32_t kIsGuest = 4;  // a bit of a user (name unconfirmed)

    // The options of a user, 672 bytes each
    constexpr uint32_t kOptionsSize = 672;

    // A piece of a resource has two names: its handle, and a key that is made from it. Bit 31 of a key is always set
    uint32_t KeyOf(uint32_t handle) { return 0x80000000 | (~(handle >> 16) & 0x7FFF) << 16 | (handle >> 1 & 0x7FFF); }

    // Gives an address from the list of functions that belongs to one of the game's C++ objects: its first word is where the list is
    uint32_t Method(uint32_t object, uint32_t offset) { return Load32(Load32(object) + offset); }
}

// Lets a controller shake. On consoles with an old system the two motors of steering wheels were the wrong way round, so they are swapped there.
//   In:  r3 which controller; r4 how fast {left motor, +2 right motor}
//   Out: r3 = 0 if it worked, or the console's error number
// (name unconfirmed)
H3_REPLACE_INT(82080800, controller_set_vibration, {
    constexpr uint32_t kSystemVersion = 0x820007D4;  // where the address of the console's version is: {2, 0, build}
    constexpr uint32_t kFirstCorrectBuild = 0x15EB, kWheel = 2, kBothMotors = 3;
    const uint32_t controller = ctx.r3.u32, wanted = ctx.r4.u32;
    GuestFrame frame(ctx, base, 64);
    const uint32_t speeds = frame.Address(0), abilities = frame.Address(16);  // {type, +1 kind, +2 bits, ..}
    Store32(speeds, Load32(wanted));
    const uint32_t version = Load32(kSystemVersion);
    const bool isOldSystem = Load16(version) == 2 && Load16(version + 2) == 0 && Load16(version + 4) < kFirstCorrectBuild;
    if (isOldSystem && Call(ctx, base, __imp__XamInputGetCapabilities, controller, 1u, abilities) == 0 && Load8(abilities + 1) == kWheel &&
        (Load16(abilities + 2) & kBothMotors) == kBothMotors)
    {
        Store16(speeds, Load16(wanted + 2));
        Store16(speeds + 2, Load16(wanted));
    }
    return Call(ctx, base, __imp__XamInputSetState, controller, 0u, speeds, 0u);
})

// Asks for a map to be copied from the disc to the hard disk, from where it loads faster. One map is copied at a time and one more can wait.
//   In:  r3 which map; r4 how important this is
//   Out: r3 = 1 if it is being copied, waits, or is there already
// (name unconfirmed)
H3_REPLACE_INT(82081C70, map_copy_request, {
    constexpr uint32_t kCurrent = 0x829DF348, kNext = 0x829DF44C;  // {path, 256 letters, .., +256 how important}
    constexpr uint32_t kImportance = 256, kRequestSize = 260;
    enum : uint32_t { kNotThere = 0, kWaits = 1, kIsCopied = 2, kIsThere = 3 };
    constexpr int32_t kMostWhileOff = 2;
    const uint32_t map = ctx.r3.u32;
    const int32_t importance = ctx.r4.s32;
    GuestFrame frame(ctx, base, 304);
    const uint32_t path = frame.Address(0);
    const uint32_t state = Call(ctx, base, map_get_load_state, map);
    Store8(path, 0);
    Call(ctx, base, map_name_make_path, map, path);

    const auto Request = [&] {
        if (state == kNotThere)
        {
            // It takes the place of the one that waits, unless that one is more important
            bool mayWait;
            if (True(Call(ctx, base, map_copy_is_off)))
                mayWait = importance <= kMostWhileOff;
            else
                mayWait = Load8(kNext) == 0 || importance >= int32_t(Load32(kNext + kImportance));
            if (!mayWait)
                return false;
            Call(ctx, base, memory_fill, kNext, 0u, kRequestSize);
            Call(ctx, base, csstrncpy, kNext, path, 256u);
            Store8(kNext + 255, 0);
            Store32(kNext + kImportance, uint32_t(importance));
            return true;
        }
        if (state == kIsCopied || state == kWaits)
        {
            // It was asked for already: only note how important it is now
            const uint32_t request = state == kIsCopied ? kCurrent : kNext;
            if (True(Call(ctx, base, map_names_are_same, path, request)))
                Store32(request + kImportance, uint32_t(importance));
            return true;
        }
        return state == kIsThere;
    };
    const bool isComing = Request();
    // If the one that waits is at least as important as the one that is being copied, that copy stops
    if (Load8(kCurrent) != 0 && Load8(kNext) != 0 && int32_t(Load32(kNext + kImportance)) >= int32_t(Load32(kCurrent + kImportance)))
        Call(ctx, base, file_thread_ask_for_start);
    return isComing ? 1 : 0;
})

// Part of the C library (_flsbuf): writes one letter to a file whose buffer is full, or that has no buffer yet.
//   In:  r3 the letter; r4 the file {+0 where the next letter goes, +4 how many fit, +8 buffer, +12 bits, .., +24 size of the buffer}
//   Out: r3 = the letter, or -1 if that didn't work
// (name unconfirmed)
H3_REPLACE_INT(82082F10, crt_flush_buffer, {
    enum : uint32_t { kReads = 0x01, kWrites = 0x02, kHasBuffer = 0x0C, kIsAtEnd = 0x10, kHasFailed = 0x20, kIsText = 0x40, kBoth = 0x80 };
    constexpr uint32_t kHasFixedBuffer = 0x100, kBadFile = 9, kOutOfRange = 34;
    constexpr uint32_t kFileSize = 44, kNoFile = 0x82721264, kAppends = 0x20, kFromEnd = 2;
    const uint32_t letterAt = ctx.r1.u32 + 20, stream = ctx.r4.u32;
    Store32(letterAt, ctx.r3.u32);
    GuestFrame frame(ctx, base, 48);
    const uint32_t file = Call(ctx, base, game_fileno, stream);
    const auto Fail = [&] {
        Store32(stream + 12, Load32(stream + 12) | kHasFailed);
        return kNone;
    };
    const auto FailWith = [&](uint32_t error) {
        Store32(Call(ctx, base, crt_errno_address), error);  // errno
        return Fail();
    };

    const uint32_t bits = Load32(stream + 12);
    // It wasn't opened for writing, or it is a text in memory and not a file
    if ((bits & (kWrites | kBoth)) == 0)
        return FailWith(kBadFile);
    if ((bits & kIsText) != 0)
        return FailWith(kOutOfRange);
    if ((bits & kReads) != 0)
    {
        // It was read until now. That can only change at its end
        Store32(stream + 4, 0);
        if ((bits & kIsAtEnd) == 0)
            return Fail();
        Store32(stream, Load32(stream + 8));
        Store32(stream + 12, bits & ~uint32_t(kReads));
    }
    const uint32_t bitsNow = (Load32(stream + 12) & ~uint32_t(kIsAtEnd)) | kWrites;
    Store32(stream + 4, 0);
    Store32(stream + 12, bitsNow);
    if ((bitsNow & (kHasBuffer | kHasFixedBuffer)) == 0)
    {
        // It gets a buffer now, except when it is a text screen (stdout and stderr)
        const bool isOutput = stream == Call(ctx, base, crt_data_block_get) + 32 || stream == Call(ctx, base, crt_data_block_get) + 64;
        if (!isOutput || Call(ctx, base, stub_return_false) == 0)
            Call(ctx, base, game_getbuf, stream);
    }

    uint32_t count = 1, written = 0;
    if ((Load32(stream + 12) & (kHasFixedBuffer | 8)) != 0)
    {
        // Writes what is in the buffer, and then the letter is the first one in it
        const uint32_t buffer = Load32(stream + 8);
        count = Load32(stream) - buffer;
        Store32(stream + 4, Load32(stream + 24) - 1);
        Store32(stream, buffer + 1);
        // If nothing was in the buffer, a file to which is only added must go to its end first
        if (int32_t(count) > 0)
            written = Call(ctx, base, game_write, file, buffer, count);
        else
        {
            const bool isKnown = file != kNone && file != kNone - 1;
            const uint32_t entry = isKnown ? Load32(kLibraryFiles + uint32_t(int32_t(file) >> 5) * 4) + (file & 31) * kFileSize : kNoFile;
            if ((Load8(entry + 4) & kAppends) != 0 && Call(ctx, base, game_lseeki64, file, 0u, kFromEnd) == kNone)
                return Fail();
        }
        Store8(Load32(stream + 8), Load32(letterAt));
    }
    else
        written = Call(ctx, base, game_write, file, letterAt, 1u);
    if (written != count)
        return Fail();
    return Load32(letterAt) & 0xFF;
})

// Finds the network session that counts now: the one of the party, or the one of a match with players who were found for it.
//   In:  r3 where to put its address
//   Out: r3 = 1 if there is one, else 0
// (name unconfirmed)
H3_REPLACE_INT(820844F0, active_session_find, {
    const uint32_t mode = Load8(kLifeCycle) != 0 ? Load32(kLifeCycleState) : 0;
    GuestFrame frame(ctx, base, 16);
    if (mode >= 1 && mode <= 11)
        return Call(ctx, base, party_session_find, ctx.r3.u32);
    if (mode >= 12 && mode <= 17)
        return Call(ctx, base, network_game_get_session, ctx.r3.u32);
    return 0;
})

// Tells if the usual course of the game is interrupted just now: a film, a menu of the console, loading, and so on. Each of these sets a switch.
//   In:  nothing
//   Out: r3 = 1 if it is
// (name unconfirmed)
H3_REPLACE_INT(82084AF0, game_is_interrupted, {
    constexpr uint32_t kSwitches[] = {0x82948FC4, kMainWishRestart, kMainWishRevert, 0x82948FD0};
    constexpr uint32_t kMoreSwitches[] =
        {kMainPackedStateIsNew, kPackedStateIsSent, 0x82948FCD, 0x82948FC5, kMainWishStop, kMainWishSkip, kMainWishLeave,
                                          0x82948F7D, 0x82948F7E, 0x82948FC9, 0x82948FCE, kMainWishZones};
    // The game asks for these with one byte for each wish: go back to the saved game, begin again, load another part of the level ..
    const uint32_t last = Load8(kStaysInMatch) != 0 ? 1 : 0;
    GuestFrame frame(ctx, base, 16);
    for (const uint32_t at : kSwitches)
        if (Load8(at) != 0)
            return 1;
    if (True(Call(ctx, base, game_playback_is_active)))
        return 1;
    for (const uint32_t at : kMoreSwitches)
        if (Load8(at) != 0)
            return 1;
    // The store of loaded data is waiting for something
    if (const uint32_t screen = Load32(kDataLoader); screen != 0 && Load8(screen + 607) != 0)
        return 1;
    return last;
})

// Looks which files the console has finished reading or writing in the background, and tells those who wait for them.
//   In:  r3 the queue {+0 the console's own, .., +12 for each kind of work how much is open, 12 bytes each, .., +392 how much altogether};
//        r4 (bool) wait until one is finished. Otherwise it only takes those that are finished already
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(82084DD0, io_queue_update, {
    constexpr uint32_t kKindSize = 12, kOpen = 392, kExpected = 20, kResult = 24;
    const uint32_t queue = ctx.r3.u32;
    const bool waits = True(ctx.r4.u32);
    GuestFrame frame(ctx, base, 80);
    const uint32_t workAt = frame.Address(0), kindAt = frame.Address(4), bytesAt = frame.Address(8);
    // Let the rest of the game do a little while this waits
    if (waits)
        Call(ctx, base, main_idle);
    if (Load32(queue + kOpen) == 0)
        return ctx.r3.u32;
    bool isFinished;
    do
    {
        const uint32_t patience = waits ? kNone : 0;  // for ever, or not at all
        isFinished = Call(ctx, base, io_completion_wait, Load32(queue), bytesAt, kindAt, workAt, patience) != 0;
        if (!isFinished)
            Call(ctx, base, get_last_error_thunk);
        // One less is open, of its kind and altogether
        if (const uint32_t work = Load32(workAt); work != 0)
        {
            const uint32_t openOfKind = queue + (Load32(kindAt) + 1) * kKindSize;
            Store32(openOfKind, Load32(openOfKind) - 1);
            Store32(queue + kOpen, Load32(queue + kOpen) - 1);
            // Another thread waits for this note: 1 it worked, and all of it was read
            const bool isComplete = isFinished && Load32(work + kExpected) <= Load32(bytesAt);
            atomics::Barrier();
            atomics::Exchange(base, work + kResult, isComplete ? 1 : 0);
        }
    } while (isFinished && !waits && Load32(queue + kOpen) != 0);
    return ctx.r3.u32;
})

// Ends a piece of background work: tells whoever it was for, and notes for others that it is over.
//   In:  r3 the work {+0 number, +4 (bool) it runs, .., +16 the note, .., +20 (bool) it worked, +24 for whom: -1 and below 0 two special ones, or
//        which listener, +28 what to tell it}; r4 the listeners {+4 one address each, .., +548, +568, +580 busy signs}
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(82084FA8, background_work_finish_and_tell, {
    const uint32_t work = ctx.r3.u32, listeners = ctx.r4.u32;
    GuestFrame frame(ctx, base, 32);
    Store8(listeners + 580, 0);
    const uint32_t whom = Load32(work + 24), message = Load32(work + 28);
    // Its reader is free again: the plain one, the one for packed files, or one of the game's own
    if (whom == kNone)
        Store32(listeners + 568, 0);
    else if ((whom & 0x80000000) != 0)
        Store32(listeners + 548, 0);
    else
    {
        const uint32_t listener = Load32(listeners + (whom + 1) * 4);
        CallIndirect(ctx, base, Method(listener, 12), listener, message);
    }
    // Whoever waits sees the result. The number goes last, because -1 means that the work's place is free
    const uint32_t result = Load8(work + 20) != 0 ? 1 : 0;
    atomics::Barrier();
    atomics::Exchange(base, Load32(work + 16) + 24, result);
    Store8(work + 4, 0);
    Store32(work, kNone);
    return ctx.r3.u32;
})

// Takes care of a loaded piece of a resource that isn't used now: gives its memory to somebody else if that is
// possible, or else notes that it can go.
//   In:  r3 the store {.., +8 table of pieces, 8 bytes each {.., +2 bits, +3 state}, .., +72 who wants memory, +76 who has it, +80 .., +93 ..};
//        r4 the piece's handle
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(82085FD8, resource_piece_let_go, {
    enum : uint32_t { kIsLetGo = 1, kStays = 16 };  // bits of a piece
    enum : uint32_t { kLoads = 2, kIsLoaded = 3, kIsGiven = 4 };  // states; names unconfirmed
    const uint32_t store = ctx.r3.u32, handle = ctx.r4.u32;
    GuestFrame frame(ctx, base, 96);
    // {handle, +4 key, +8 upper bit of the handle, +9 .., +12 .., +16 the piece's entry, +20 who has the memory}
    const uint32_t piece = frame.Address(0), owner = Load32(store + 76), key = KeyOf(handle);
    const uint32_t entry = Load32(Load32(store + 8) + 68) + (handle & 0xFFFF) * 8;
    Store32(piece, handle);
    Store32(piece + 12, store + 80);
    Store8(piece + 9, Load8(store + 93));
    Store32(piece + 20, owner);
    Store32(piece + 16, entry);
    Store8(piece + 8, handle >> 31);
    Store32(piece + 4, key);
    if ((Load8(entry + 2) & kIsLetGo) != 0)
        return ctx.r3.u32;
    if (Load8(entry + 3) == kLoads)
        Call(ctx, base, resource_piece_make_ready, store, handle);
    if (Load8(entry + 3) != kIsLoaded)
        return ctx.r3.u32;

    const uint32_t addressToo = Call(ctx, base, resource_piece_get_address, piece);
    bool isTaken = (Load8(entry + 2) & kStays) != 0;
    if (!isTaken)
    {
        const uint32_t start = CallIndirect(ctx, base, Method(owner, 16), owner, key);
        const uint32_t size = CallIndirect(ctx, base, Method(owner, 20), owner, key);
        const uint32_t taker = Load32(store + 72);
        isTaken = True(CallIndirect(ctx, base, Method(taker, 0), taker, size, start, addressToo));
    }
    if (isTaken)
        return Call(ctx, base, resource_page_set_state, piece, kIsGiven);
    const uint32_t result = Call(ctx, base, cache_entry_unlink, store, handle);
    Store8(entry + 2, Load8(entry + 2) | kIsLetGo);
    return result;
})

// Makes the description of a picture (texture) for the graphics chip, and tells how much memory the picture needs.
//   In:  r3 width; r4 height; r5 depth; r6 how many smaller versions (0 all); r7 bits: how it is used; r8 format; r9 brightness; r10 other bits; on
//        stack: 9th .., 10th where the picture is, 11th where its smaller versions are (-1 behind it), 12th bytes in a row, .., 14th kind, .., 15th
//        where to put the description or 0, .., 17th and 19th where to put both sizes, or 0
//   Out: r3 = how many bytes it needs altogether
// (name unconfirmed)
H3_REPLACE_INT(82086DF0, texture_describe_for_chip, {
    constexpr uint32_t kPlain = 3, kHeaderSize = 52, kPage = 4096, kLowBits = kPage - 1;
    const uint32_t width = ctx.r3.u32, height = ctx.r4.u32, depth = ctx.r5.u32, levels = ctx.r6.u32, use = ctx.r7.u32, format = ctx.r8.u32,
                   brightness = ctx.r9.u32, more = ctx.r10.u32, callerStack = ctx.r1.u32;
    const uint32_t ninth = Load32(callerStack + 84), place = Load32(callerStack + 92), smallPlace = Load32(callerStack + 100),
                   rowBytes = Load32(callerStack + 108), kind = Load32(callerStack + 116), headerOut = Load32(callerStack + 124),
                   sizeOut = Load32(callerStack + 132), smallSizeOut = Load32(callerStack + 140);
    GuestFrame frame(ctx, base, 192);
    const uint32_t sizeAt = frame.Address(48), smallSizeAt = frame.Address(52), header = frame.Address(64);
    Call(ctx, base, format_get_element_sizes, format & 0x3F, smallSizeAt, sizeAt);  // first they hold how large one point of the picture is

    // Only a simple picture can have rows of any length: then the chip wants their length in points
    const auto AllAre = [&](uint32_t size) { return width == size && height == size && depth == size; };
    const bool isSimple = levels == 1 || (levels == 0 && ((AllAre(1) && more == 0) || (AllAre(3) && more != 0)));
    uint32_t rowPoints = 0;
    if (isSimple && kind == kPlain)
        rowPoints = rowBytes / Load32(sizeAt);

    for (uint32_t i = 0; i < kHeaderSize; i += 4)
        Store32(header + i, 0);
    Store32(frame.Address(20), rowPoints);  // the values after the eighth go on the stack
    Store32(frame.Address(4), more);
    Store32(frame.Address(44), smallSizeAt);
    Store32(frame.Address(12), ninth);
    Store32(frame.Address(36), sizeAt);
    Store32(frame.Address(28), header);
    Call(ctx, base, texture_make_header, kind, width, height, depth, levels, use, format, brightness);

    // Fills in the first words, and where it is. The lower 12 bits of an address mean something else
    const auto WithAddress = [](uint32_t word, uint32_t address) { return (address & ~kLowBits) | (word & kLowBits); };
    uint32_t bits = 3;
    if ((use & 4) != 0)
        bits = 0x200003;
    if ((use & 0x200) != 0)
        bits |= 0x400000;
    Store32(header, bits);
    Store32(header + 4, 1);
    Store32(header + 20, 0xFFFF0000);
    Store32(header + 24, 0xFFFF0000);
    Store32(header + 32, WithAddress(Load32(header + 32), place));
    const uint32_t smallSize = Load32(smallSizeAt), smallWord = Load32(header + 48);
    uint32_t size = Load32(sizeAt);
    if (smallSize == 0)
        Store32(header + 48, smallWord & kLowBits);
    else if (smallPlace == kNone)
    {
        // The smaller versions begin at the next page behind the picture
        size = (size + kLowBits) & ~kLowBits;
        Store32(header + 48, WithAddress(smallWord, size + place));
    }
    else
        Store32(header + 48, WithAddress(smallWord, smallPlace));
    if (sizeOut != 0)
        Store32(sizeOut, size);
    if (smallSizeOut != 0)
        Store32(smallSizeOut, smallSize);
    if (headerOut != 0)
        Call(ctx, base, memory_copy, headerOut, header, kHeaderSize);
    return size + smallSize;
})

// Where a piece of a resource is in the memory.
//   In:  r3 the piece {.., +4 key, +8 (bool) .., .., +20 who has the memory}
//   Out: r3 = the address, or 0
// (name unconfirmed)
H3_REPLACE_INT(820878A0, resource_piece_get_address, {
    enum : uint32_t { kFixed = 0, kInBlock = 1 };  // the upper 3 bits of a place tell how to read it
    const uint32_t piece = ctx.r3.u32;
    GuestFrame frame(ctx, base, 48);
    const uint32_t placeAt = frame.Address(0), owner = Load32(piece + 20);
    CallIndirect(ctx, base, Method(owner, 4), placeAt, owner, Load32(piece + 4));
    // Where the block begins. The bool decides which of two answers the owner gives
    const uint32_t ownerNow = Load32(piece + 20), block = frame.Address(Load8(piece + 8) != 0 ? 8 : 16);
    CallIndirect(ctx, base, Method(ownerNow, 0), block, ownerNow, Load32(piece + 4), uint32_t(Load8(piece + 8)));
    const uint32_t place = Load32(placeAt), offset = place & 0x1FFFFFFF;
    switch (place >> 29)
    {
    case kFixed:
        return offset;
    case kInBlock:
        return offset + Load32(block);
    default:
        return 0;
    }
})

// Makes a number by which pieces of resources can be sorted: those that belong together, and that lie next to each other on the disc, come
// together.
//   In:  r3 the piece {handle, +4 when it was used, +8 (bool) it has a second half, +12 where the store's address is}
//   Out: r3 = the number, 64 bits: 17 bits for the second half, 17 for the first one, 30 for when it was used
// (name unconfirmed)
H3_REPLACE_INT64(82087C80, resource_piece_get_order, {
    constexpr uint64_t kPlaceBits = 0x1FFFF;
    constexpr uint32_t kIsOnDisc = 0x20;
    const uint32_t piece = ctx.r3.u32, handle = Load32(piece), usedAt = Load32(piece + 4), store = Load32(Load32(piece + 12));
    GuestFrame frame(ctx, base, 16);
    const uint32_t used = (usedAt & 0x7FFF) << 15 | (usedAt >> 16 & 0x7FFF);  // both halves change places
    uint32_t first = kNone, last;
    if (Load8(piece + 8) == 0)
        last = Call(ctx, base, resource_entry_get_handle, store, handle);
    else
    {
        // Where is the first half on the disc?
        const uint32_t entry = Load32(Load32(store + 8) + 68) + (handle & 0xFFFF) * 8;
        if ((Load8(entry + 2) & kIsOnDisc) != 0)
        {
            const uint32_t which = Load32(entry + 4) & 0xFFFF, list = Load32(Load32(store + 68));
            if (Load8(Load32(Load32(list) + 68) + which * 20 + 3) >= 3)
                first = Load32(Load32(Load32(Load32(list + 12) + 112) + 68) + which * 24 + 8);
        }
        // The other one's handle is made from the key
        const uint32_t key = KeyOf(handle);
        last = Call(ctx, base, resource_entry_get_handle, store, (~(key >> 16) & 0x7FFF) << 16 | ((key << 1 & 0x1FFFE) + 1));
    }
    return (last & kPlaceBits) << 47 | (first & kPlaceBits) << 30 | used;
})

// Goes through all entries of a table and works out how each one differs between several copies of the game's state. Nothing is done with that
// here: only the first test counts.
//   In:  r3 {.., +8 the table, +12, +20, +28, +52 and +60 sets of bits {address, how many}, .., +95 (bool) which set}; r4 where the address of
//        another one is {.., +20 a set of bits}
//   Out: r3 = 0
// (name unconfirmed)
H3_REPLACE_INT(82087DD8, state_find_changes, {
    const uint32_t state = ctx.r3.u32, table = Load32(state + 8), other = Load32(ctx.r4.u32);
    GuestFrame frame(ctx, base, 160);
    const uint32_t sets = frame.Address(0), changes = frame.Address(48), entries = frame.Address(80), words = frame.Address(96);
    BeginTableSearch(entries + 4, table);

    // The six sets, first as they are {address, number of bits}, then the same with the number of words
    Copy(sets, state + (Load8(state + 95) != 0 ? 12 : 60), 8);
    Copy(sets + 8, state + 28, 8);
    Copy(sets + 16, state + 12, 8);
    Copy(sets + 24, other + 20, 8);
    Copy(sets + 32, state + 20, 8);
    Copy(changes, state + 52, 8);
    const auto WordCount = [](uint32_t bits) { return uint32_t(int32_t(bits + 31) >> 5); };
    const uint32_t order[6] = {sets + 8, sets + 16, sets + 24, sets, sets + 32, changes};
    for (uint32_t i = 0; i < 6; ++i)
    {
        Store32(words + i * 8, WordCount(Load32(order[i] + 4)));
        Store32(words + i * 8 + 4, Load32(order[i]));
    }
    // {which one is next, how many words, (bool) .., }
    Store32(changes, kNone);
    Store32(changes + 4, (Load32(table + 56) + 31) >> 5);
    Store32(changes + 8, 0);
    if (!True(Call(ctx, base, changed_bit_iterator_next, changes, words, sets)))
        return ctx.r3.u32;
    for (;;)
    {
        const uint32_t entry = Call(ctx, base, data_iterator_next, entries + 4);
        Store32(entries, entry);
        if (entry == 0)
            return entry;
        // From the second one on: is the upper bit of its handle set?
        Store8(changes + 8, Load32(entries + 8) >> 31);
    }
})

// Looks after all work that the console does in the background, 64 at most: ends what is finished, and starts what waits. At most three run at once.
//   In:  nothing
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(82088880, async_tasks_update, {
    constexpr uint32_t kTaskSize = 40;
    constexpr uint32_t kLock = 0x82949E54;    // {.., +4 which thread has it, +8 how often, +12 the console's own lock}
    constexpr uint32_t kWasStarted = 0x827E86C8, kStartTime = 0x827E86C0;
    constexpr uint32_t kTaskCount = 64, kMostRunning = 3;
    enum : uint32_t { kWaits = 1, kRuns = 2 };  // states, at +6 of what is done
    GuestFrame frame(ctx, base, 112);
    const uint32_t kindAt = frame.Address(0), errorAt = frame.Address(4), moreAt = frame.Address(8), resultAt = frame.Address(12);
    const auto Lock = [&] {
        Call(ctx, base, __imp__RtlEnterCriticalSection, kLock + 12);
        atomics::Exchange(base, kLock + 4, TlsSlot(ctx, tls::kThreadIndex));
        atomics::Add(base, kLock + 8, 1);
    };
    const auto Unlock = [&] {
        atomics::Add(base, kLock + 8, -1);
        Call(ctx, base, __imp__RtlLeaveCriticalSection, kLock + 12);
    };
    const auto StateIs = [](uint32_t task, uint32_t state) {
        const uint32_t work = Load32(task + 28);
        return work != 0 && Load16(work + 6) == state;
    };
    for (uint32_t i = 0; i < kTaskCount; ++i)
    {
        const uint32_t task = kSystemTasks + i * kTaskSize;
        Lock();
        if (StateIs(task, kRuns))
        {
            // Is it finished? If not, the work can do something meanwhile
            const bool isFinished = True(Call(ctx, base, async_task_poll_overlapped, task, kindAt, resultAt, moreAt, errorAt));
            const uint32_t kind = Load32(kindAt);
            // Whoever asked for the work is told what came of it
            if (isFinished)
                Call(ctx, base, async_task_complete, task, kind, Load32(resultAt), Load32(moreAt), Load32(errorAt));
            else
            {
                const uint32_t work = Load32(task + 28);
                CallIndirect(ctx, base, Method(work, 12), work, kind);
            }
        }
        Unlock();
        Lock();
        if (StateIs(task, kWaits))
        {
            uint32_t running = 0;
            for (uint32_t j = 0; j < kTaskCount; ++j)
                running += StateIs(kSystemTasks + j * kTaskSize, kRuns) ? 1 : 0;
            // There is room for one more: begin it, and note when
            if (running < kMostRunning)
            {
                const uint32_t now = Call(ctx, base, system_milliseconds), work = Load32(task + 28);
                const uint32_t answer = CallIndirect(ctx, base, Method(work, 8), work, task);
                const uint32_t workNow = Load32(task + 28);
                Store32(task + 32, answer);
                Store16(workNow + 6, kRuns);
                Store8(task + 36, 0);
                Store8(kWasStarted, 1);
                Store32(kStartTime, now);
            }
        }
        Unlock();
    }
    return ctx.r3.u32;
})

// Looks after one user of this console: is the person still signed in, is there something to load or save, and what does the controller slot do?
//   In:  r3 the user
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(82089910, user_update, {
    constexpr uint32_t kIsKnown = 8;
    constexpr uint32_t kSaveSize = 40;
    constexpr uint32_t kTaskSize = 1060, kTaskCount = 32, kAnyUser = 255;
    const uint32_t user = ctx.r3.u32, index = UserIndex(user), options = kStoredFiles + index * kOptionsSize;
    GuestFrame frame(ctx, base, 48);
    // Did somebody sign in or out?
    Call(ctx, base, user_update_sign_in, user);
    const auto IsSignedIn = [&] { return True(Call(ctx, base, user_is_signed_in, user)); };

    // Loads what was saved, but only when nothing else is going on
    const auto MayLoad = [&] {
        if (!IsSignedIn())
            return false;
        atomics::Barrier();
        if ((Load32(kMenuState) >> 3 & 1) != 0 || True(Call(ctx, base, allocation_is_live, options)) || (Load16(user) & kIsKnown) != 0)
            return false;
        if (const int32_t state = Short(kSignInWorkFunctions + index * kSaveSize + 6); state >= 1 && state <= 3)
            return false;
        for (uint32_t i = 0; i < kTaskCount; ++i)
        {
            const uint32_t task = kPlayerMessages + i * kTaskSize, whose = Load32(task + 28);
            if (Load8(task) != 0 && (index == kAnyUser || whose == kAnyUser || whose == index))
                return false;
        }
        return true;
    };
    if (MayLoad())
        Call(ctx, base, user_begin_sign_in_check, index);
    // Requests to the online service, also for guests
    if (IsSignedIn() || (Load16(user) & kIsGuest) != 0)
        Call(ctx, base, user_request_start, user + 8, index);
    Call(ctx, base, user_content_list_update, options);
    return Call(ctx, base, user_slot_update_state, Load32(user + 2504));
})

// Is this user signed in with an account of its own, and at a controller that is ready?
//   In:  r3 the user
//   Out: r3 (bool)
// (name unconfirmed)
H3_REPLACE_INT(8208A4C8, user_is_signed_in, {
    constexpr uint32_t kSlotSize = 392, kIsReady = 1;
    constexpr uint32_t kSignedIn = 1, kSignedInOnline = 2;                  // the console's answers
    const uint32_t user = ctx.r3.u32;
    const int32_t slot = Short(user + 2);
    GuestFrame frame(ctx, base, 16);
    const bool isReady =
        slot >= 0 && slot < 4 && Load32(kOwnUsers + uint32_t(slot) * kSlotSize) == kIsReady && (Load16(user) & kIsGuest) == 0;
    const uint32_t state = Call(ctx, base, controller_get_sign_in_state, UserIndex(user));
    return isReady && (state == kSignedIn || state == kSignedInOnline) ? 1 : 0;
})

// The page of the menus on which players choose their service tag: makes the texts with it that must be allowed, and if they changed, asks the
// online service whether they are. A tag that isn't allowed is replaced by a random one.
//   In:  r3 the page {.., +12 which user, .., +232 and +240 the text before and now, .., +248 (bool) .., +249 (bool) off, .., +320 the saved
//        text {.., +6 state, .., +12 three texts of 256 letters}, .., +2380 how many texts there are, +2384 three switches}
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(8208A6F0, user_texts_update, {
    constexpr uint32_t kLetters = 256, kTextBytes = kLetters * 2, kTextCount = 3, kBothTexts = 0x82001328;
    constexpr uint32_t kSaveTask = 0x0002005F;
    const uint32_t page = ctx.r3.u32, user = kConsoleUsers + Load32(page + 12) * kUserSize;
    GuestFrame frame(ctx, base, 1664);
    // Only for somebody who is signed in, and while the menus take the buttons
    if (!True(Call(ctx, base, user_is_signed_in, user)) && (Load16(user) & kIsGuest) == 0)
        return ctx.r3.u32;
    if (!True(Call(ctx, base, console_is_online)))
        return ctx.r3.u32;
    const uint32_t text = page + 240, saved = page + 320;
    // Four letters are compared: nothing has changed
    if (Call(ctx, base, game_wcsncmp, text, page + 232, 4u) == 0 || Load8(page + 249) != 0)
        return ctx.r3.u32;
    if (const int32_t state = Short(saved + 6); state >= 1 && state <= 3)
        return ctx.r3.u32;  // it is being saved or loaded

    // Three texts: this one alone, both of them, and both the other way round
    const uint32_t name = user + 2448, list = frame.Address(48), texts = frame.Address(64);
    // The first text is a copy, letter for letter
    for (uint32_t i = 0; i < kLetters; ++i)
    {
        const uint32_t letter = Load16(text + i * 2);
        Store16(texts + i * 2, letter);
        if (letter == 0)
            break;
    }
    Store16(texts + kTextBytes - 2, 0);
    Call(ctx, base, wide_text_print, texts + kTextBytes, kLetters, kBothTexts, text, name);
    Call(ctx, base, wide_text_print, texts + kTextBytes * 2, kLetters, kBothTexts, name, text);
    for (uint32_t i = 0; i < kTextCount; ++i)
        Store32(list + i * 4, texts + i * kTextBytes);

    // Were just these three texts asked about already?
    bool areSame = false;
    if (Load32(page + 2380) == kTextCount)
    {
        areSame = true;
        for (uint32_t i = 0; i < kTextCount; ++i)
            if (Call(ctx, base, game_wcsncmp, saved + 12 + i * kTextBytes, texts + i * kTextBytes, kLetters) != 0)
                areSame = false;
    }
    if (areSame)
    {
        if ((Load8(page + 2386) & Load8(page + 2385) & Load8(page + 2384) & 1) != 0)
            return Call(ctx, base, profile_set_short_name_for_internet, page, text, 1u);
        if (Load8(page + 248) == 0)
        {
            Call(ctx, base, user_settings_set_text_flag, page, 1u, 1u);
            return Call(ctx, base, player_message_show, kPlayerMessages, kSaveTask, 0u, 0u, Load32(page + 12), 0u, 1u);
        }
        Call(ctx, base, service_tag_make_random, text);
    }
    // Asks for the texts to be checked, in the language of this console
    CallIndirect(ctx, base, Method(saved, 28), saved);
    uint32_t language = Load32(kConsoleLanguage);
    if (language == kNone)
    {
        language = Call(ctx, base, language_from_console, Call(ctx, base, XGetLanguage));
        Store32(kConsoleLanguage, language);
    }
    Call(ctx, base, text_request_set, saved, language, list, kTextCount);
    return Call(ctx, base, shared_places_add, saved);
})
