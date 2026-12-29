// Copying maps from the disc to the hard disk and waiting for them, files that are read in several pieces, letters that were used lately, and
// sounds: those that belong to effects, that scripts play, and that belong to a player's weapon.
//
// They call other functions of the game or change its memory, in the same order as the original.
// H3Native/README.md explains how to read these functions; names are guesses.

#include "cseries/atomics.h"
#include "game/game_state_layout.h"
#include "objects/call_helpers.h"
#include "replace.h"
#include "types/variables_levels.h"
#include "types/variables_objects.h"
#include "types/variables_program.h"
#include "types/variables_sound.h"

#include <algorithm>
#include <bit>
#include <cmath>
#include <cstdint>

H3_GAME_FUNCTION(82080608, system_milliseconds);
H3_GAME_FUNCTION(82081AC8, level_load_ahead_step);
H3_GAME_FUNCTION(82081C70, map_copy_request);
H3_GAME_FUNCTION(82081DC8, map_cache_files_update);
H3_GAME_FUNCTION(82081E90, map_get_load_state);
H3_GAME_FUNCTION(82082070, csstrncpy);
H3_GAME_FUNCTION(82084740, data_iterator_next);
H3_GAME_FUNCTION(82085528, datum_delete);
H3_GAME_FUNCTION(82095E20, system_get_date);
H3_GAME_FUNCTION(820A67D8, stream_can_be_written);
H3_GAME_FUNCTION(820D04C8, data_next_handle);
H3_GAME_FUNCTION(820F5268, game_engine_is_running);
H3_GAME_FUNCTION(820F87D8, sound_play_if_heard);
H3_GAME_FUNCTION(820F9528, gain_to_decibels);
H3_GAME_FUNCTION(820FCF30, object_markers_get);
H3_GAME_FUNCTION(8211C330, hash_table_add);
H3_GAME_FUNCTION(821289E8, looping_sound_update);
H3_GAME_FUNCTION(82141A08, page_store_allocate);
H3_GAME_FUNCTION(8219EC48, file_work_add);
H3_GAME_FUNCTION(8219EFC0, wait_until_done);
H3_GAME_FUNCTION(821A0E60, cache_file_header_verify);
H3_GAME_FUNCTION(821A9940, main_idle);
H3_GAME_FUNCTION(821B3790, loader_set_wanted_map);
H3_GAME_FUNCTION(821EC7B0, data_next_index);
H3_GAME_FUNCTION(821ED5D0, file_read_head_later);
H3_GAME_FUNCTION(821ED928, file_size_start);
H3_GAME_FUNCTION(821EE518, stream_finish_pieces);
H3_GAME_FUNCTION(821EE690, stream_restart_reading);
H3_GAME_FUNCTION(821EE9B0, stream_can_be_read);
H3_GAME_FUNCTION(821EEC10, stream_write_buffer);
H3_GAME_FUNCTION(821EECC0, file_reader_read_next);
H3_GAME_FUNCTION(821F0998, loading_progress_note);  // loading progress: bytes about to be read (0: done)
H3_GAME_FUNCTION(821F16F8, font_cache_find_letter);
H3_GAME_FUNCTION(821F18C8, font_letter_forget);
H3_GAME_FUNCTION(821F4460, map_get_importance_of_copy);
H3_GAME_FUNCTION(821F44C8, map_get_importance_of_waiting);
H3_GAME_FUNCTION(821F4628, kept_memory_get);
H3_GAME_FUNCTION(821F4698, kept_memory_release);
H3_GAME_FUNCTION(821F46E8, map_copy_failure_find);
H3_GAME_FUNCTION(821F4778, map_copy_failure_add);
H3_GAME_FUNCTION(821F5390, sound_file_progress_get);
H3_GAME_FUNCTION(821F5428, level_copy_get_size);
H3_GAME_FUNCTION(821F55F0, map_shared_files_match);
H3_GAME_FUNCTION(821F5750, level_copy_is_better_to_replace);
H3_GAME_FUNCTION(821F5828, map_copy_choose_file);
H3_GAME_FUNCTION(821F5970, map_copy_close);
H3_GAME_FUNCTION(821F5AA0, level_copy_get_room);
H3_GAME_FUNCTION(821F5BC0, map_copy_read_header);
H3_GAME_FUNCTION(821F5CA8, map_name_make_path);
H3_GAME_FUNCTION(821F9E48, handle_or_flagged_index);
H3_GAME_FUNCTION(821FA7D8, sound_channel_get_place);
H3_GAME_FUNCTION(821FB270, sound_classes_set_gain);
H3_GAME_FUNCTION(821FCA20, sound_source_initialize);
H3_GAME_FUNCTION(821FCB08, sound_start_tracked);
H3_GAME_FUNCTION(821FD940, scripted_sound_begin);
H3_GAME_FUNCTION(821FDA88, sound_begin);
H3_GAME_FUNCTION(82200A28, sound_print_debug_line);
H3_GAME_FUNCTION(8221A7A0, async_groups_dispose_one);
H3_GAME_FUNCTION(8221B940, packed_file_begin);
H3_GAME_FUNCTION(8223DFF8, sound_permutation_get_duration);
H3_GAME_FUNCTION(82286E08, cache_delete_entry);
H3_GAME_FUNCTION(822879A8, sound_effect_find);
H3_GAME_FUNCTION(822ABE48, visibility_region_is_done);
H3_GAME_FUNCTION(8258E090, memory_copy);  // memcpy
H3_GAME_FUNCTION(8258E5C0, memory_fill);  // memset
H3_GAME_FUNCTION(8258F280, game_strncmp);  // strncmp
H3_GAME_FUNCTION(8259E430, SwitchToThread);
H3_GAME_FUNCTION(8259E508, SleepEx);

namespace
{
    using namespace h3::native::objects::call_helpers;
    using namespace h3::native::vars;
    namespace objects = h3::native::objects;
    namespace tls = h3::native::game::tls;  // the list of each thread: where the parts of the game's state are
    namespace ppc = h3::native::cseries::ppc;
    using h3::native::Call;
    using h3::native::GuestFrame;
    using h3::native::Whole;
    using objects::Load16;
    using objects::Load32;
    using objects::Load8;
    using objects::ShiftBit;
    using objects::Single;
    using objects::TlsSlot;

    namespace atomics = h3::native::cseries::atomics;
    using h3::native::CallIndirect;

    // A file that is read or written in several pieces at a time: {+0 how many pieces, +4 pieces of 32 bytes {.., +12 .., +16 bytes in it,
    // +20 bytes that are meant to be written, +24 bytes that were written, +28 done}, .., +104 0 for reading, 1 for writing, 2 for both,
    // +108 0 it is being read, 1 it is being written, +112 the file, +116 and +120 where it is, +124 how long it is, +128 the piece that
    // is used now, .., +133, +134 something went wrong, +135 (bytes)}
    constexpr uint32_t kPieceBytes = 32, kIsDone = 0x82084F90;  // a function for waiting: the number isn't 0 any more
    uint32_t WaitFor(PPCContext& ctx, uint8_t* base, uint32_t number)
    {
        return Call(ctx, base, wait_until_done, number, kIsDone, 0u, 0u, 0u, 0u);
    }
    // Files can only be used while the thread for them runs
    bool FileThreadRuns() { return Load32(kThreadsHaveCrashed + 12) != 1; }
    // Makes a piece empty, so that it can be used again
    void EmptyPiece(uint8_t* base, uint32_t file, uint32_t piece)
    {
        const uint32_t at = file + piece * kPieceBytes;
        atomics::Barrier();
        atomics::Exchange(base, at + 24, 0);
        Store32(at + 28, 0);
        Store32(at + 20, 0);
        Store32(at + 16, 0);
        atomics::Barrier();
        atomics::Exchange(base, at + 32, 1);
    }
    bool IsHandle(uint32_t file) { return file != 0 && file != kNone; }
}

// Which of two tasks for the file thread should be done first? The more important one, and of two reading tasks the one that is nearer
// behind the place where the disc's reader is.
//   In:  r3 where the reader is {file, place, (byte) known}; r4 and r5 the function of the first and of the second task; r6 and r7 how
//        important they are; r8 and r9 what they are about {file, .., +12 place}
//   Out: r3 = 1 for the first, 0 for the second. The reader is noted at the second one's place, if that reads
// (name unconfirmed)
H3_REPLACE_INT(821ED990, file_task_is_before, {
    constexpr uint32_t kReads = 0x821EF0F8;
    const uint32_t reader = ctx.r3.u32, first = ctx.r8.u32, second = ctx.r9.u32;
    const bool firstReads = ctx.r4.u32 == kReads, secondReads = ctx.r5.u32 == kReads;
    const int32_t firstImportance = int32_t(ctx.r6.u32), secondImportance = int32_t(ctx.r7.u32);
    bool result = false;
    if (firstImportance != secondImportance)
    {
        result = firstImportance > secondImportance;
    }
    else if (firstReads && !secondReads)
    {
        result = true;
    }
    else if (firstReads && Load8(reader + 8) != 0)
    {
        // How far ahead: places behind the reader become very large numbers
        const uint32_t file = Load32(reader), toFirst = Load32(first) - file, toSecond = Load32(second) - file;
        const uint32_t place = Load32(reader + 4);
        result = toFirst != toSecond ? toFirst < toSecond : Load32(first + 12) - place < Load32(second + 12) - place;
    }
    // The next comparison is made from where this one will leave the reader
    if (secondReads)
    {
        const uint32_t place = Load32(second + 12);
        Store32(reader, Load32(second));
        Store32(reader + 4, place);
        Store8(reader + 8, 1);
    }
    return result ? 1u : 0u;
})

// Waits until all pieces of a file are read or written.
//   In:  r3 the file (see kPieceBytes)
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(821EE518, stream_finish_pieces, {
    constexpr uint32_t kReading = 0, kWriting = 1;
    const uint32_t file = ctx.r3.u32, what = Load32(file + 108);
    if (what == kReading)
    {
        for (uint32_t i = 0; int32_t(i) < int32_t(Load32(file)); ++i)
            WaitFor(ctx, base, file + i * kPieceBytes + 32);
        return ctx.r3.u32;
    }
    // Pieces that were filled but not sent off are written now
    if (what != kWriting)
        return file;
    for (uint32_t i = 0; int32_t(i) < int32_t(Load32(file)); ++i)
    {
        const uint32_t piece = file + i * kPieceBytes, done = piece + 32;
        // A piece that has something in it, but was not sent off yet
        const uint32_t isDone = Load32(done);
        atomics::Barrier();
        if (isDone != 0 && int32_t(Load32(piece + 20)) > 0 && Load32(piece + 28) == 0)
            Call(ctx, base, stream_write_buffer, file, i);
        const uint32_t isWritten = Load32(done);
        atomics::Barrier();
        if (isWritten != 0)
            continue;
        WaitFor(ctx, base, done);
        const uint32_t written = Load32(piece + 24);
        atomics::Barrier();
        if (Load32(piece + 28) != written)
            Store8(file + 134, 1);  // not everything was written
        else
            EmptyPiece(base, file, i);
    }
    return ctx.r3.u32;
})

// Begins to read a file again from where it is, into all its pieces, and waits for the first.
//   In:  r3 the file (see kPieceBytes)
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(821EE690, stream_restart_reading, {
    const uint32_t file = ctx.r3.u32;
    if (!FileThreadRuns() || !True(Call(ctx, base, stream_can_be_read, file)))
        return ctx.r3.u32;
    Call(ctx, base, stream_finish_pieces, file);
    for (uint32_t i = 0; int32_t(i) < int32_t(Load32(file)); ++i)
        Call(ctx, base, file_reader_read_next, file, i);
    return WaitFor(ctx, base, file + 32);
})

// Goes to another place in a file.
//   In:  r3 the file (see kPieceBytes); r4 which place, in bytes
//   Out: r3 = 1, or 0 when that isn't possible
// (name unconfirmed)
H3_REPLACE_INT(821EE750, stream_seek, {
    constexpr uint32_t kReading = 0;
    const uint32_t file = ctx.r3.u32, place = ctx.r4.u32;
    if (!FileThreadRuns() || (!True(Call(ctx, base, stream_can_be_written, file)) && !True(Call(ctx, base, stream_can_be_read, file))))
        return 0u;
    Call(ctx, base, stream_finish_pieces, file);
    for (uint32_t i = 0; int32_t(i) < int32_t(Load32(file)); ++i)
        EmptyPiece(base, file, i);

    // It has to be open, for reading, writing or both
    if (!IsHandle(Load32(file + 112)) || Load32(file + 104) > 2 || int32_t(place) > int32_t(Load32(file + 124)))
        return 0u;
    Store32(file + 116, place);
    Store32(file + 120, place);
    Store32(file + 128, 0);
    Store8(file + 133, 0);
    // Read ahead from the new place
    if (Load32(file + 108) == kReading)
        Call(ctx, base, stream_restart_reading, file);
    return 1u;
})

// Sends off the piece of a file that is being filled now, although it isn't full, and goes on with the next.
//   In:  r3 the file (see kPieceBytes)
//   Out: r3 = 1, or 0 when nothing can be written to it
// (name unconfirmed)
H3_REPLACE_INT(821EEA08, stream_flush, {
    const uint32_t file = ctx.r3.u32;
    if (!FileThreadRuns() || !True(Call(ctx, base, stream_can_be_written, file)))
        return 0u;
    const uint32_t piece = Load32(file + 128);
    if (int32_t(Load32(file + piece * kPieceBytes + 20)) > 0)
    {
        Call(ctx, base, stream_write_buffer, file, piece);
        const int32_t next = int32_t(Load32(file + 128) + 1), count = int32_t(Load32(file));
        // Note that pieces were sent off before they were full, and take the next one, round and round
        Store8(file + 135, 1);
        Store32(file + 128, count == 0 ? uint32_t(next) : uint32_t(int64_t(next) % count));
    }
    return 1u;
})

// Keeps the picture of a letter in memory, so that it needn't be read from the font's file again.
//   In:  r3 the store of letters; r4 which letter (and font); r5 its measures (12 bytes), or 0; r6 how many bytes; r7 the picture
//   Out: r3 = its block in the store, or -1 when there is no room
// (name unconfirmed)
H3_REPLACE_INT(821F1780, font_letter_keep, {
    constexpr uint32_t kEntryHead = 24;  // slot: {+0 number, .., +8 where to find letters, +12 store, +16 its memory}
    const uint32_t self = ctx.r3.u32, letter = ctx.r4.u32, measures = ctx.r5.u32, bytes = ctx.r6.u32, picture = ctx.r7.u32;
    GuestFrame frame(ctx, base, 96);
    const uint32_t known = Call(ctx, base, font_cache_find_letter, letter);
    if (known != kNone)
        return known;
    const uint32_t blockAt = frame.Address(0);
    uint32_t block = Call(ctx, base, page_store_allocate, Load32(TlsSlot(ctx, tls::kFontCache) + 12), kNone, bytes + kEntryHead, 1u);
    Store32(blockAt, block);
    if (block == kNone)
        return kNone;

    // Where the block is: the store counts in pages
    const uint32_t letters = TlsSlot(ctx, tls::kFontCache), store = Load32(letters + 12);
    const uint32_t page = Load32(Element(Load32(store + 112), block, 24) + 8), pageShift = Load32(store + 60) & 63;
    const uint32_t entry = uint32_t(uint64_t(page) << pageShift) + Load32(letters + 16), number = Load32(letters);
    Call(ctx, base, memory_fill, entry + 2, 0u, kEntryHead - 2);
    Store32(entry, letter);
    Store32(entry + 4, number);
    Store32(entry + 8, kNone);
    // A letter without measures has no picture either
    if (measures != 0)
    {
        for (uint32_t i = 0; i < 12; i += 2)
            Store16(entry + 12 + i, Load16(measures + i));
        Call(ctx, base, memory_copy, entry + kEntryHead, picture, bytes);
    }
    if (True(Call(ctx, base, hash_table_add, Load32(letters + 8), entry, blockAt)))
        return Load32(blockAt);

    // It couldn't be noted where to find it, so nobody would
    block = Load32(blockAt);
    Call(ctx, base, font_letter_forget, self, block);
    Call(ctx, base, cache_delete_entry, Load32(TlsSlot(ctx, tls::kFontCache) + 12), block, 0u);
    return kNone;
})

// Looks whether the piece of a file that was sent off is written by now, and counts it.
//   In:  r3 {.., +8 bytes written in all, +12 a piece is on its way, .., +20 (byte) all is well, +24 it is done, +28 error, +32 bytes that
//        were written, +36 bytes that should have been}
//   Out: r3 = 1 when nothing is on its way any more, else 0
// (name unconfirmed)
H3_REPLACE_INT(821F3228, copy_writer_check, {
    const uint32_t writer = ctx.r3.u32, isBusy = writer + 12;
    const auto IsDone = [&] {
        const uint32_t done = Load32(writer + 24);
        atomics::Barrier();
        return done != 0;
    };
    const uint32_t busy = Load32(isBusy);
    atomics::Barrier();
    if (busy != 0)
    {
        // The console only tells a thread that something is finished while the thread sleeps
        bool isDone = IsDone();
        if (!isDone)
        {
            Call(ctx, base, SleepEx, 0u, 1u);
            isDone = IsDone();
        }
        if (isDone)
        {
            atomics::Barrier();
            atomics::Exchange(base, isBusy, 0);
            // No error: count the bytes. All is well only as long as every piece was written completely
            if (Load32(writer + 28) == 0)
            {
                const uint32_t written = Load32(writer + 32);
                Store8(writer + 20, written == Load32(writer + 36) ? Load8(writer + 20) & 1 : 0);
                atomics::Barrier();
                atomics::Add(base, writer + 8, int32_t(written));
            }
        }
    }
    // Another thread may have changed it meanwhile
    const uint32_t still = Load32(isBusy);
    atomics::Barrier();
    return still == 0 ? 1u : 0u;
})

namespace
{
    // 15 files on the hard disk for copies of maps: {+0 the file, .., +8 the map's head (12288 bytes), +12296, +12300 another file}
    constexpr uint32_t kCopyBytes = 12304, kHeadBytes = 12288;
    constexpr uint32_t kFailures = kLevelCopies + 0x30000 - 12032, kFailureCount = 8, kFailureBytes = 264, kMostFailures = 3;
    constexpr uint32_t kPathLetters = 256;
    constexpr uint32_t kTaskBytes = 288;  // what a task for the file thread needs, at most

    // Does this map fail to be copied again and again?
    bool FailsAlways(PPCContext& ctx, uint8_t* base, uint32_t path)
    {
        const uint32_t failure = Call(ctx, base, map_copy_failure_find, path);
        return failure != 0 && int32_t(Load32(failure + 260)) >= int32_t(kMostFailures);
    }

    // Maps that are there: 0 not at all, 1 waits, 2 is being copied, 3 there, 4 enough of it to start
    enum MapState : uint32_t { kNotThere, kWaits, kIsCopied, kIsThere, kIsStartable };
}

// Asks for a map to be copied to the hard disk, and may wait until it is there.
//   In:  r3 kind of the game; r4 the map's path; r5 0 only ask, 1 it is needed soon, 2 wait for it
//   Out: r3 = 1; 0 when it was waited for and only enough is there to start
// (name unconfirmed)
H3_REPLACE_INT(821F0188, map_request_copy, {
    constexpr uint32_t kSoon = 1, kWait = 2;
    const uint32_t kind = ctx.r3.u32, path = ctx.r4.u32, how = ctx.r5.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 96);
    uint32_t state = Call(ctx, base, map_get_load_state, path);
    if (state != kIsThere && state != kIsStartable)
    {
        // Put it on the list, or higher on the list
        const uint32_t importance = std::min(how, kWait);
        // How important is it so far? Either it is being copied, or it waits for that
        uint32_t now = Call(ctx, base, map_get_importance_of_copy, path);
        if (now == kNone)
            now = Call(ctx, base, map_get_importance_of_waiting, path);
        if (int32_t(now) < int32_t(importance))
            Call(ctx, base, map_copy_request, path, importance);
        if (importance == kWait)
        {
            const uint32_t size = Call(ctx, base, level_copy_get_size, path);
            if (Load8(kLoadingProgress + 12) != 0)
            {
                Store32(kLoadingProgress + 16, 0);
                Call(ctx, base, loading_progress_note, size);
            }
            do
            {
                // Show how many bytes are left, and keep everything going that has to go on
                Call(ctx, base, sound_file_progress_get, path);
                const double left = Single(Real(kOne) - ctx.f1.f64);
                const double all = Single(double(Call(ctx, base, level_copy_get_size, path)));
                Call(ctx, base, loading_progress_note, uint32_t(int64_t(Single(all * left))));
                Call(ctx, base, map_cache_files_update);
                if (Call(ctx, base, map_get_load_state, path) == kNotThere)
                    Call(ctx, base, map_copy_request, path, importance);
                Call(ctx, base, level_load_ahead_step);
                Call(ctx, base, SwitchToThread);
                Call(ctx, base, main_idle);
                state = Call(ctx, base, map_get_load_state, path);
            } while (state == kIsCopied || state == kWaits || state == kNotThere);
            if (Load8(kLoadingProgress + 12) != 0)
            {
                Call(ctx, base, loading_progress_note, 0u);
                Store32(kLoadingProgress + 16, kNone);
            }
            state = Call(ctx, base, map_get_load_state, path);
        }
    }
    if (how == kWait)
        return state == kIsStartable ? 0u : 1u;
    if (how == kSoon)
    {
        // The data that the map needs first may be loaded already
        // (this is only done when the caller doesn't wait)
        if (const uint32_t store = Load32(kResourceStore + 8); store != 0)
            Call(ctx, base, loader_set_wanted_map, store, kind, path);
    }
    return 1u;
})

// Tells how far a map is loaded. While a game runs, a map that is on the hard disk counts as there only when its data is in memory, too.
//   In:  r3 (16 bits) which part of the campaign it begins with, or -1 for any; r4 the map's path
//   Out: r3 = 0 not at all, 1 being copied, 2 copied, 3 there, 4 enough is there to start
// (name unconfirmed)
H3_REPLACE_INT(821F0370, map_get_ready_state, {
    constexpr uint32_t kCopied = 2;
    const uint32_t part = uint32_t(int32_t(int16_t(ctx.r3.u32))), path = ctx.r4.u32;
    GuestFrame frame(ctx, base, 304);
    uint32_t state = Call(ctx, base, map_get_load_state, path);
    if (state == kIsCopied)
        state = kWaits;
    const uint32_t game = TlsSlot(ctx, kGame);
    const bool isRunning = game != 0 && Load8(game + 63520) != 0 && Load8(game) == 0 && Load8(game + 1) != 0;
    // In the menu, or if it isn't on the hard disk yet, that is all there is to say
    if (!isRunning || state != kIsThere)
        return state;
    const uint32_t store = Load32(kResourceStore + 8);
    if (store == 0)
        return uint32_t(kIsThere);
    if (Load32(store + 40) == kNone)
        return kCopied;

    // Is it this map that is being loaded into memory, and is that finished?
    const uint32_t name = frame.Address(0);
    Store8(name, 0);
    Call(ctx, base, map_name_make_path, path, name);
    if (Load8(store + 607) != 0 || Call(ctx, base, game_strncmp, store + 88, name, kPathLetters) != 0)
        return kCopied;
    // The right part of the campaign, too? Then all that lies near the beginning must have been read
    if (part != kNone && Load32(store + 84) != part)
        return kCopied;
    return True(Call(ctx, base, visibility_region_is_done, store + 0x30000 - 21240)) ? uint32_t(kIsThere) : kCopied;
})

// Notes that a map couldn't be copied to the hard disk. When the list is full, the oldest entry goes.
//   In:  r3 the map's path
//   Out: r3 = its entry {name, +256 when it failed last, +260 how often}
// (name unconfirmed)
H3_REPLACE_INT(821F4778, map_copy_failure_add, {
    const uint32_t path = ctx.r3.u32;
    GuestFrame frame(ctx, base, 288);
    const uint32_t name = frame.Address(0);
    Store8(name, 0);
    Call(ctx, base, map_name_make_path, path, name);
    // Did it fail before? Otherwise take a free entry, or the one that failed longest ago
    uint32_t failure = Call(ctx, base, map_copy_failure_find, name);
    if (failure == 0)
    {
        for (uint32_t i = 0; i < kFailureCount; ++i)
        {
            const uint32_t entry = kFailures + i * kFailureBytes;
            const bool isFree = Load8(entry) == 0;
            if (isFree || failure == 0 || int32_t(Load32(entry + 256)) < int32_t(Load32(failure + 256)))
                failure = entry;
            if (isFree)
                break;
        }
        Call(ctx, base, memory_copy, failure, name, kPathLetters);
        Store32(failure + 260, 0);
    }
    const uint32_t now = Call(ctx, base, system_milliseconds);
    // When it was, and how often by now
    Store32(failure + 256, now);
    Store32(failure + 260, Load32(failure + 260) + 1);
    return Call(ctx, base, map_copy_failure_find, path);
})

// Goes on with copying a map from the disc to the hard disk, by one step at most. Each step waits until the file thread has done the one
// before; so the game can go on meanwhile.
//   Out: r3 = 1, or 0 when something went wrong; then the map is copied anew, three times at most
// (name unconfirmed)
H3_REPLACE_INT(821F4848, map_copy_step, {
    // {+0 the map's head, +12288 how many bytes were read, .., and what is named here}
    constexpr uint32_t kRead = kLevelCopying + 12288, kStarted = kLevelCopying + 12292, kExpected = kLevelCopying + 12296;
    constexpr uint32_t kPlace = kLevelCopying + 12300, kIsMade = kLevelCopying + 12304, kIsHeadWritten = kLevelCopying + 12305,
        kSize = kLevelCopying + 12308;
    constexpr uint32_t kTask = kLevelCopying + 12312, kStepBefore = kLevelCopying + 12316, kStep = kLevelCopying + 12320,
        kEnding = kLevelCopying + 12324;
    constexpr uint32_t kIsTaskDone = kLevelCopying + 12328, kFile = kLevelCopying + 12332, kSource = kLevelCopying + 12336,
        kAllWell = kLevelCopying + 12340;
    constexpr uint32_t kOther = kLevelCopying + 12344, kMemory = kLevelCopying + 12348, kMemoryBytes = kLevelCopying + 12352,
        kStop = kLevelCopying + 12356;
    constexpr uint32_t kPath = kLevelCopying + 12357, kRequest = kLevelCopying + 12616, kNextRequest = kLevelCopying + 12876,
        kSum = kLevelCopying + 13136;
    constexpr uint32_t kRequestBytes = 260, kImportance = kRequest + 256;
    constexpr uint32_t kSumInHead = kLevelCopying + 708, kDateInHead = kLevelCopying + 324;
    constexpr uint32_t kTaskImportances = 0x82039318, kMemoryAmounts = 0x82039334;  // for each importance of the map
    // Functions that the file thread calls
    constexpr uint32_t kOpenFile = 0x821EEF30, kFlushFile = 0x821EFC68, kCopyPiece = 0x821EF4C0, kWriteHead = 0x821EDDC0;
    constexpr uint32_t kCloseFile = 0x821EFBE0, kCloseImportance = 9;
    enum Steps : uint32_t
    {
        kIdle, kOpen, kCheckOpen, kReadHead, kCheckHead, kGetSize, kCheckSize, kMakeFile, kCheckFile, kFlushBefore, kBeginPlain, kCopyPlain,
        kCheckPlain, kBeginUnpacking, kUnpack, kCheckUnpacked, kFlushAfter, kWrite, kCheckWritten, kSucceed, kEnd, kClose, kFinish
    };
    enum : uint32_t { kNoEnding, kGood, kBad = 3 };
    GuestFrame frame(ctx, base, 2208 - 80);
    const uint32_t taskImportance = Load32(kTaskImportances + Load32(kImportance) * 4);
    const uint32_t step = Load32(kStep);
    uint32_t next = step, isGood = 1;

    const auto Clear = [&](uint32_t at, uint32_t bytes) { Call(ctx, base, memory_fill, at, 0u, bytes); };
    const auto AddTask = [&](uint32_t importance, uint32_t task, uint32_t isOrdered, uint32_t function) {
        Store32(kTask, Call(ctx, base, file_work_add, importance, task, isOrdered, function, kIsTaskDone, 1u));
    };
    const auto CopyFile = [&] { return Load32(kLevelCopies + Load32(kFile) * kCopyBytes); };
    const auto ReadBytes = [&] {
        const uint32_t bytes = Load32(kRead);
        atomics::Barrier();
        return bytes;
    };
    const auto BeginCopying = [&] {
        // The head comes last, so that a copy that was broken off isn't taken for a good one
        atomics::Barrier();
        atomics::Exchange(base, kRead, 0);
        Store32(kPlace, kHeadBytes);
        Store32(kStarted, Call(ctx, base, system_milliseconds));
    };
    const uint32_t now = frame.Address(32);  // the time, 8 bytes

    switch (step)
    {
    case kIdle:
        // Is there a map to copy?
        if (Load8(kNextRequest) != 0 && !FailsAlways(ctx, base, kNextRequest) && Call(ctx, base, map_get_load_state,
            kNextRequest) != kIsThere)
        {
            Call(ctx, base, map_name_make_path, kNextRequest, kPath);
            Call(ctx, base, memory_copy, kRequest, kNextRequest, kRequestBytes);
            next = kOpen;
        }
        Clear(kNextRequest, kRequestBytes);
        Store32(kEnding, kNoEnding);
        break;

    // The file thread opens the map on the disc
    case kOpen:
    {
        const uint32_t task = frame.Address(336);
        Clear(task, kTaskBytes);
        Call(ctx, base, csstrncpy, task, kPath, kPathLetters);
        Store8(task + 255, 0);
        Store32(task + 260, 1);
        Store8(task + 276, 0);
        Store32(task + 256, 0x80000000);  // for reading
        Store32(task + 264, 3);           // it has to be there
        Store32(task + 268, 0x60000000);  // reading several pieces at a time, without the console's own memory for files
        Store32(task + 272, kSource);
        AddTask(taskImportance, task, 1, kOpenFile);
        next = kCheckOpen;
        break;
    }
    case kCheckOpen:
        isGood = IsHandle(Load32(kSource)) ? 1 : 0;
        next = kReadHead;
        break;

    // The first 12288 bytes say what the map is, how large it is, and what its check number must be
    case kReadHead:
    {
        Clear(kLevelCopying, kHeadBytes);
        Store8(frame.Address(7), 0);
        const uint32_t task =
            Call(ctx, base, file_read_head_later, Load32(kSource), kLevelCopying, kHeadBytes, 0u, 1u, taskImportance, kRead, kIsTaskDone);
        Store32(kTask, task);
        next = task != kNone ? kCheckHead : kReadHead;
        break;
    }
    case kCheckHead:
        // The copy gets today's date, and its head says where it is from
        Call(ctx, base, system_get_date, now);
        Copy(kDateInHead, now, 8);
        Call(ctx, base, csstrncpy, kLevelCopying + 28, kPath, kPathLetters);
        Store8(kLevelCopying + 283, 0);
        isGood = ReadBytes() == kHeadBytes && True(Call(ctx, base, cache_file_header_verify, kLevelCopying)) ? 1 : 0;
        if (isGood != 0 && !True(Call(ctx, base, map_shared_files_match, kLevelCopying, now)))
            isGood = 0;
        next = kGetSize;
        break;

    // How large is the file?
    case kGetSize:
        Store32(kTask, Call(ctx, base, file_size_start, Load32(kSource), kSize, 1u, taskImportance, kIsTaskDone));
        next = kCheckSize;
        break;

    case kCheckSize:
        isGood = Load32(kSize) != kNone && Load32(kSize) > kHeadBytes ? 1 : 0;
        next = kMakeFile;
        Store32(kSum, 0);
        break;

    case kMakeFile:
    {
        // Choose which copy goes for this one; perhaps there is none that may
        const uint32_t file = Call(ctx, base, map_copy_choose_file, Load32(kLevelCopying + 8), uint32_t(Load16(kLevelCopying + 316)));
        if (file == kNone)
            break;
        Store32(kFile, file);
        Store8(kIsMade, 0);
        Store32(kTask, Call(ctx, base, map_copy_read_header, file, 1u, taskImportance, kIsMade, kIsTaskDone));
        next = kCheckFile;
        break;
    }
    case kCheckFile:
        isGood = ReadBytes() == kHeadBytes ? 1 : 0;
        next = kFlushBefore;
        break;

    // Before the first bytes and after the last ones: what is still in memory for the copy goes to the disk
    case kFlushBefore:
    case kFlushAfter:
    {
        const uint32_t task = frame.Address(step == kFlushBefore ? 1184 : 1472), file = CopyFile();
        Clear(task, kTaskBytes);
        Store32(task, file);
        AddTask(taskImportance, task, 1, kFlushFile);
        next = step == kFlushBefore ? kBeginUnpacking : kWrite;
        break;
    }

    case kBeginUnpacking:
        BeginCopying();
        next = kUnpack;
        break;

    // Copy as much as the memory allows at one time; it is unpacked on the way
    case kUnpack:
    {
        Call(ctx, base, kept_memory_get, Load32(kMemoryAmounts + Load32(kImportance) * 4));
        if (Load32(kMemory) == 0)
            break;
        // One half of the memory is for the packed data, the other one for the unpacked
        atomics::Barrier();
        atomics::Exchange(base, kAllWell, 0);
        const uint32_t file = CopyFile(), memory = Load32(kMemory), half = uint32_t(int32_t(Load32(kMemoryBytes)) / 2);
        const uint32_t place = Load32(kPlace);
        Store32(kLevelUnpacker + 16, Load32(kSum));
        Store8(kLevelUnpacker + 20, 1);
        Store32(kLevelUnpacker + 4, file);
        atomics::Barrier();
        atomics::Exchange(base, kLevelUnpacker + 8, place);
        Store64(kLevelUnpacker + 60, uint64_t(memory) << 32 | half);
        atomics::Barrier();
        atomics::Exchange(base, kLevelUnpacker + 12, 0);
        const uint32_t from = Load32(kPlace), left = Load32(kSize) - from;
        Store32(frame.Address(4), kOther);
        Store32(frame.Address(28), kIsTaskDone);
        Store32(frame.Address(12), kAllWell);
        Store32(frame.Address(20), 0);
        Store8(kLevelUnpacker + 21, 1);
        const uint64_t secondHalf = uint64_t(Load32(kMemory) + half) << 32 | half;
        const uint32_t task = Call(ctx, base, packed_file_begin, taskImportance, Load32(kSource), from, left, 0u, Whole{secondHalf},
            kLevelUnpacker, Whole{0});
        Store32(kTask, task);
        next = kCheckUnpacked;
        break;
    }
    case kCheckUnpacked:
    {
        atomics::Barrier();
        Store32(kLevelUnpacker + 60, 0);
        Store32(kLevelUnpacker + 64, 0);
        Store8(kLevelUnpacker + 21, 0);
        const uint32_t place = Load32(kLevelUnpacker + 8);
        atomics::Barrier();
        Store32(kPlace, place);
        const uint32_t sum = Load32(kLevelUnpacker + 16);
        Store32(kSum, sum);
        if (place < Load32(kSize))
        {
            isGood = Load32(kAllWell) != 0 ? 1 : 0;
            atomics::Barrier();
            next = kUnpack;
        }
        else
        {
            isGood = sum == Load32(kSumInHead) ? 1 : 0;
            next = kFlushAfter;
        }
        break;
    }

    // The same without unpacking
    case kBeginPlain:
        BeginCopying();
        next = kCopyPlain;
        break;

    // As many bytes as the memory holds: read from the disc, and written at the same place of the copy
    case kCopyPlain:
    {
        Call(ctx, base, kept_memory_get, Load32(kMemoryAmounts + Load32(kImportance) * 4));
        const uint32_t memory = Load32(kMemory);
        if (memory == 0)
            break;
        const uint32_t place = Load32(kPlace);
        const uint32_t bytes = uint32_t(std::min(int32_t(Load32(kMemoryBytes)), int32_t(Load32(kSize) - place)));
        Store32(kExpected, bytes);
        const uint32_t source = Load32(kSource), file = CopyFile(), task = frame.Address(48);
        atomics::Barrier();
        atomics::Exchange(base, kRead, 0);
        Clear(task, kTaskBytes);
        Store32(task, source);
        Store32(task + 4, file);
        Store32(task + 8, place);
        Store32(task + 12, place);
        Store32(task + 16, memory);
        Store32(task + 20, bytes);
        Store32(task + 24, kRead);
        Store8(task + 36, 1);
        AddTask(taskImportance, task, 1, kCopyPiece);
        next = kCheckPlain;
        break;
    }
    case kCheckPlain:
    {
        isGood = ReadBytes() == Load32(kExpected) ? 1 : 0;
        // A number that shows whether all bytes are right
        const uint32_t words = ReadBytes() >> 3;
        uint64_t sum = 0;
        for (uint32_t i = 0; i < words; ++i)
            sum ^= Load64(Load32(kMemory) + i * 8);
        const uint32_t both = uint32_t(sum >> 32) ^ uint32_t(sum) ^ Load32(kSum);
        Store32(kSum, both);
        if (isGood == 0)
            break;
        const uint32_t place = ReadBytes() + Load32(kPlace);
        Store32(kPlace, place);
        next = kCopyPlain;
        if (place >= Load32(kSize))
        {
            isGood = both == Load32(kSumInHead) ? 1 : 0;
            next = kFlushAfter;
        }
        break;
    }

    case kWrite:
    {
        // Now the head
        const uint32_t which = Load32(kFile), task = frame.Address(624);
        Call(ctx, base, system_get_date, now);
        const uint32_t file = Load32(kFile);
        Copy(kDateInHead, now, 8);
        Store8(kIsHeadWritten, 0);
        const uint32_t size = Call(ctx, base, level_copy_get_room, file);
        Store32(task, Load32(kLevelCopies + which * kCopyBytes));
        Store32(task + 4, kLevelCopying);
        Store32(task + 8, kHeadBytes);
        Store32(task + 12, size);
        Store8(task + 16, 1);
        Store32(task + 20, kIsHeadWritten);
        AddTask(taskImportance, task, 1, kWriteHead);
        next = kCheckWritten;
        break;
    }
    case kCheckWritten:
        isGood = Load8(kIsHeadWritten);
        next = kSucceed;
        break;

    // It has worked. The file on the disc is closed in the next steps, as after a failure
    case kSucceed:
        next = kEnd;
        Store32(kEnding, kGood);
        break;

    case kEnd:
        next = kClose;
        break;

    case kClose:
        if (const uint32_t source = Load32(kSource); IsHandle(source))
        {
            const uint32_t task = frame.Address(1760);
            Clear(task, kTaskBytes);
            Store32(task, source);
            AddTask(kCloseImportance, task, 0, kCloseFile);
        }
        next = kFinish;
        break;

    // Put everything back. A copy that failed goes on the list again, unless it fails always
    case kFinish:
    {
        const uint32_t request = frame.Address(912);
        Call(ctx, base, memory_copy, request, kRequest, kRequestBytes);
        const uint32_t ending = Load32(kEnding);
        if (ending == kGood)
        {
            // The game knows the heads of all copies
            Call(ctx, base, memory_copy, kLevelCopies + 8 + Load32(kFile) * kCopyBytes, kLevelCopying, kHeadBytes);
            Clear(kLevelCopying, kHeadBytes);
            if (const uint32_t failure = Call(ctx, base, map_copy_failure_find, request); failure != 0)
                Clear(failure, kFailureBytes);
        }
        else if (ending == kBad && !FailsAlways(ctx, base, request))
        {
            Call(ctx, base, map_copy_request, request, Load32(request + 256));
        }
        Call(ctx, base, kept_memory_release);
        Store32(kFile, kNone);
        Clear(kLevelCopying, kHeadBytes);
        Clear(kRequest, kRequestBytes);
        next = kIdle;
        Store8(kPath, 0);
        Store32(kSource, kNone);
        break;
    }
    }

    if (Load8(kStop) != 0)
    {
        // Somebody else needs the memory
        Call(ctx, base, kept_memory_release);
        Store8(kStop, 0);
    }
    if (isGood != 0)
    {
        Store32(kStepBefore, Load32(kStep));
        Store32(kStep, next);
        return isGood;
    }
    Call(ctx, base, kept_memory_release);
    Call(ctx, base, map_copy_failure_add, kPath);
    Store32(kStep, kEnd);
    Store32(kEnding, kBad);
    return 0u;
})

// Chooses which copy of a map on the hard disk is given up for a new one, and closes it.
//   In:  r3 how many bytes the new one needs; r4 (16 bits) kind of map: 0 campaign, 1 multiplayer, 2 the main menu, 3 and 4 what several
//        maps share
//   Out: r3 = which copy, or -1
// (name unconfirmed)
H3_REPLACE_INT(821F5828, map_copy_choose_file, {
    constexpr uint32_t kInUse = kLevelCopies + 0x2D0F0;
    // For each kind of map the first and the last copy that it may use
    static constexpr int32_t kFirst[] = {13, 3, 0, 1, 2};
    static constexpr int32_t kLast[] = {14, 12, 0, 1, 2};
    const uint32_t bytes = ctx.r3.u32, kind = std::min(uint32_t(uint16_t(ctx.r4.u32)), 4u);
    uint32_t best = kNone;
    for (int32_t i = kFirst[kind]; i <= kLast[kind]; ++i)
    {
        // Not one that the game uses now, nor one that is too small; and the best of the others
        if (int32_t(Load32(kInUse)) == i || int32_t(Load32(kInUse + 4)) == i)
            continue;
        if (Call(ctx, base, level_copy_get_room, uint32_t(i)) >= bytes
            && True(Call(ctx, base, level_copy_is_better_to_replace, best, uint32_t(i)))) best = uint32_t(i);
    }
    if (Load8(kHasStorage + 201) != 0 || (Load8(kHasStorage + 2) != 0 && Load8(kHasStorage) == 0))
        Call(ctx, base, map_copy_close, best);
    return best;
})

// Closes the files of a copy of a map on the hard disk, waits for that, and forgets the map's head.
//   In:  r3 which copy
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(821F5970, map_copy_close, {
    constexpr uint32_t kCloseFile = 0x821EFB90, kImportance = 9;
    const uint32_t copy = kLevelCopies + ctx.r3.u32 * kCopyBytes, file = Load32(copy);
    GuestFrame frame(ctx, base, 704 - 80);
    // The head is emptied even when no file is open
    if (!IsHandle(file))
        return Call(ctx, base, memory_fill, copy + 8, 0u, kHeadBytes);
    const uint32_t done = frame.Address(0);
    Store32(done, 0);
    const auto CloseAndWait = [&](uint32_t task, uint32_t which) {
        // Begin with everything 0
        Call(ctx, base, memory_fill, task, 0u, kTaskBytes);
        Store32(task, which);
        Call(ctx, base, file_work_add, kImportance, task, 0u, kCloseFile, done, 1u);
        WaitFor(ctx, base, done);
    };
    CloseAndWait(frame.Address(16), file);
    const uint32_t known = Load32(copy + 12296);
    Store32(copy, kNone);
    Call(ctx, base, async_groups_dispose_one, kFileQueue, known);
    CloseAndWait(frame.Address(304), Load32(copy + 12300));
    Store32(copy + 12300, kNone);
    return Call(ctx, base, memory_fill, copy + 8, 0u, kHeadBytes);
})

namespace
{
    constexpr uint32_t kLoopBytes = 292, kSourceBytes = 28;
    constexpr uint32_t kAhead = 0x8203AACC, kNotMoving = 0x8203600C;  // {1, 0, 0}, and how something moves that stands still
    uint32_t TableEntry(uint32_t tableAt, uint32_t handle, uint32_t size) { return Element(Load32(tableAt), handle, size); }

    // A sound no longer needs what it comes from: {.., +2 (byte) how many need it (from bit 2 on), +3 (byte) bits}. The last one deletes it
    void ReleaseSource(PPCContext& ctx, uint8_t* base, uint32_t source)
    {
        constexpr uint32_t kCount = 0xFC, kIsUsed = 2;
        const uint32_t entry = TableEntry(kSoundImpulses, source, kSourceBytes), bits = Load8(entry + 2);
        const uint32_t left = (bits & 3) | ((bits - 4) & kCount);
        Store8(entry + 2, left);
        if ((left & kCount) == 0)
            Store8(entry + 3, Load8(entry + 3) & ~kIsUsed);
        if ((Load8(entry + 2) & kCount) == 0)
            Call(ctx, base, datum_delete, Load32(kSoundImpulses), source);
    }
    // How sounds are divided between the speakers for one player: 3 pairs of numbers, 8 bytes each: left, middle, right. Or 0
    uint32_t SpeakerNumbers()
    {
        const uint32_t globals = Load32(kGameGlobalsTag), sounds = Load32(globals + 188) != 0 ? Load32(globals + 192) : 0;
        const uint32_t tag = Load32(sounds + 44);
        return tag == kNone ? 0 : TagData(tag);
    }
}

// Ends all sounds that go on and on (engines, waterfalls), without letting them fade out.
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(821F7E70, looping_sounds_delete_all, {
    const uint32_t loops = Load32(kLoopingSoundTable);
    if (loops == 0)
        return ctx.r3.u32;
    GuestFrame frame(ctx, base, 48);
    const uint32_t search = frame.Address(4);
    BeginTableSearch(search, loops);
    // Go through all entries of the table that are in use
    while (Call(ctx, base, data_iterator_next, search) != 0)
    {
        const uint32_t handle = Load32(search + 4), source = Load32(TableEntry(kLoopingSoundTable, handle, kLoopBytes) + 96);
        if (source != kNone)
            ReleaseSource(ctx, base, source);
        Call(ctx, base, datum_delete, Load32(kLoopingSoundTable), handle);
    }
    return 0u;
})

// Ends all sounds that go on and on and that contain a sound of a certain class.
//   In:  r3 class of sounds (their byte +2)
//   Out: r3 = -1
// (name unconfirmed)
H3_REPLACE_INT(821F9CA0, looping_sounds_delete_class, {
    constexpr uint32_t kPlayingBytes = 192;
    const uint32_t wanted = ctx.r3.u32;
    for (uint32_t handle = Call(ctx, base, data_next_handle, Load32(kLoopingSoundTable), kNone); handle != kNone;)
    {
        // {.., +4 the definition, .., +96 where it comes from, .., +148 for each of its tracks which sound plays, 36 bytes each}
        const uint32_t loop = TableEntry(kLoopingSoundTable, handle, kLoopBytes);
        const int32_t tracks = int32_t(Load32(TagData(Load32(loop + 4)) + 40));
        bool isOfClass = false;
        for (int32_t i = 0; i < tracks && !isOfClass; ++i)
        {
            const uint32_t playing = Load32(loop + 148 + uint32_t(i) * 36);
            if (playing != kNone)
                isOfClass = uint32_t(Byte(TagData(Load32(TableEntry(kPlayedSounds, playing, kPlayingBytes) + 12)) + 2)) == wanted;
        }
        if (isOfClass)
        {
            if (const uint32_t source = Load32(loop + 96); source != kNone)
                ReleaseSource(ctx, base, source);
            Call(ctx, base, datum_delete, Load32(kLoopingSoundTable), handle);
        }
        // On to the next one: its handle has the number of its use in the upper half
        const uint32_t table = Load32(kLoopingSoundTable), index = Call(ctx, base, data_next_index, table, (handle + 1) & 0xFFFF);
        handle = index == kNone ? kNone : uint32_t(Load16(Load32(table + 36) * index + Load32(table + 68))) << 16 | index;
    }
    return kNone;
})

// Plays the sounds that belong to a change in a group of sounds (a thing that sounds begins, goes on, or ends).
//   In:  r3 group; r4 what happens: 0 begins, 1 goes on, 2 ends
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(821FA1A8, sound_group_play_event, {
    constexpr uint32_t kGroupBytes = 20, kEffectBytes = 28;  // a slot, and its entries
    constexpr uint32_t kUsualSounds = 0x6C736E64, kOneSound = 0x736E6421;  // "lsnd" goes on and on, "snd!" plays once
    constexpr uint32_t kNumbers = 0x820360A4, kPlaceBytes = 76;
    enum : uint32_t { kBegins, kGoesOn, kEnds };
    const uint32_t group = ctx.r3.u32, event = ctx.r4.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 608 - 80);

    // {.., +3 (byte) what it belongs to, +4 (16 bits) bits, +6 (16 bits) which players hear it, +8 where from, +12 effect, +16 definition}
    const uint32_t entry = TableEntry(kPendingSounds, group, kGroupBytes);
    // Which of several recordings is played is noted with the place it sounds from; without a place, in one entry for all
    uint32_t source = Load32(kSoundCache);
    if (Load32(entry + 8) != kNone)
        source = TableEntry(kSoundImpulses, Load32(entry + 8), kSourceBytes);
    const uint32_t sourceNumber = Load32(source + 4), place = frame.Address(208);
    Store16(place, 0);
    Call(ctx, base, sound_channel_get_place, group, place);
    uint32_t effectKind = 0;
    bool effectBit = false;
    if (Load8(entry + 3) == 2)
    {
        const uint32_t effect = Element(TlsSlot(ctx, tls::kLoopingSounds), Load32(entry + 12), kEffectBytes);
        effectKind = uint32_t(Byte(effect + 2));
        effectBit = (Load16(effect + 4) >> 4 & 1) != 0;
    }

    const uint32_t definition = Load32(entry + 16);
    for (uint32_t i = 0; int32_t(i) < int32_t(Load32(definition + 16)); ++i)
    {
        // {what it is, .., +12 the sound, +16 a number, +20 bits}
        const uint32_t part = Load32(definition + 20) + i * 24, sound = Load32(part + 12), kind = Load32(part);
        const uint32_t bits = Load32(part + 20);
        if (sound == kNone)
            continue;
        if (kind == kOneSound)
        {
            constexpr uint32_t kNotAtBegin = 1, kAtEnd = 2;
            if (!(event == kBegins && (bits & kNotAtBegin) == 0) && !(event == kEnds && (bits & kAtEnd) != 0))
                continue;
            // At its end a group can't be followed any more, so that sound stays where it is
            const uint32_t request = frame.Address(32), hearers = Load16(entry + 6);
            Store32(request, 21);
            Store32(request + 4, hearers);
            Call(ctx, base, memory_copy, request + 12, place, kPlaceBytes);
            if (event != kEnds)
            {
                Store32(request + 92, sourceNumber);
                Store32(request, 53);
                Store32(request + 96, kNumbers);
                Call(ctx, base, memory_fill, request + 100, 0u, 48u);
                Store16(request + 148, 48);
                Store32(request + 140, group);
            }
            Store32(request + 156, Load32(part + 16));
            Store32(request, Load32(request) | 128);
            Call(ctx, base, sound_play_if_heard, sound, request, 0u);
            continue;
        }
        // All that follows is for sounds that go on and on
        if (kind != kUsualSounds)
            continue;

        constexpr uint32_t kFollowsEffect = 0x20, kAlways = 8, kWhenBoth = 0x10;
        const bool followsEffect = (bits & kFollowsEffect) != 0 && Load8(entry + 3) == 2;
        // How it is to change: as the effect says, or as it is usual for a begin, for going on and for an end
        const uint32_t number = Load32(followsEffect ? kNumbers + 44 + effectKind * 4 : kNumbers + 32 + event * 4);
        const uint32_t groupBits = Load16(entry + 4);
        const bool isStrong = followsEffect ? effectBit : (bits & kAlways) != 0 || ((groupBits & 0x12) == 0x12 && (bits & kWhenBoth) != 0);
        const uint32_t soundBits = Load32(TagData(sound));
        uint32_t hearers = Load16(entry + 6);
        // Two bits of the sound take away the first and the second of those who may hear it
        if ((soundBits & 8) != 0)
            hearers &= ~1u;
        if ((soundBits & 0x40) != 0)
            hearers &= ~2u;
        // 1: at full strength, 2: this is its end
        const uint32_t how = (isStrong ? 1u : 0u) | (event == kEnds ? 2u : 0u);
        const uint32_t itsPlace = frame.Address(288);
        Call(ctx, base, memory_copy, itsPlace, place, kPlaceBytes);
        StoreFloat(itsPlace + 8, Single(Real(part + 16) + Real(place + 8)));
        const uint32_t owner = Call(ctx, base, handle_or_flagged_index, entry, group);
        ctx.f1.f64 = Real(kZero);
        Call(ctx, base, looping_sound_update, sound, hearers, owner, sourceNumber, kNone, itsPlace, number, how);
    }
    return ctx.r3.u32;
})

// In multiplayer: makes all sounds silent, but some of them only quieter, such as when a round is over.
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(821FC628, sounds_make_quiet, {
    constexpr uint32_t kSeconds = 0x820221FC, kQuiet = 0x8203385C, kAll = 0x820009C0;  // 1, 0.2, an empty text
    const uint32_t isRunning = Call(ctx, base, game_engine_is_running);
    if (!True(isRunning))
        return isRunning;
    const auto SetLoudness = [&](uint32_t classes, uint32_t loudness) {
        ctx.f1.f64 = Real(loudness);
        const uint32_t decibels = Call(ctx, base, gain_to_decibels);
        ctx.f1.f64 = Real(kSeconds);
        return Call(ctx, base, sound_classes_set_gain, classes, decibels, 0u, 0u);  // the third place belongs to f1
    };
    SetLoudness(kAll, kZero);
    SetLoudness(0x8203D730, kQuiet);
    SetLoudness(0x8203D71C, kQuiet);
    return SetLoudness(0x8203DBB8, kQuiet);
})

// Plays a sound at a place, from the side of a player on which that is: left, right, or in the middle.
//   In:  r3 user; r4 object that it belongs to, or -1; r5 sound; r6 (byte) not 0 = always from the middle; r7 the place; f1 how loud
//   Out: r3 is what the last function leaves
// (name unconfirmed)
H3_REPLACE_INT(821FCD08, sound_play_at_side, {
    constexpr uint32_t kTolerance = 0x820334A8, kHasSpeakers = 2;
    const uint32_t user = ctx.r3.u32, object = ctx.r4.u32, sound = ctx.r5.u32, place = ctx.r7.u32;
    const bool isInMiddle = True(ctx.r6.u32);
    const double loudness = ctx.f1.f64;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 112);
    const uint32_t from = frame.Address(16);  // {.., +1 (byte) bits, .., +28 how it is divided between the speakers}
    Store8(from + 1, 0);
    Call(ctx, base, sound_source_initialize, sound, object, kNone, kZeroVector, kAhead, from);
    if (const uint32_t numbers = SpeakerNumbers(); numbers != 0)
    {
        uint32_t side = 8;
        if (!isInMiddle)
        {
            // How far to the left the place is, seen by the player: along the direction that points to their left
            const uint32_t view = Load32(kSoundSystem) + user * 80 + 172, left = view + 28;
            const double x = Real(left), y = Real(left + 4), z = Real(left + 8);
            const double toPlace = Single(Real(place) * x + Single(Real(place + 8) * z + Single(Real(place + 4) * y)));
            const double toView = Single(Real(view + 52) * x + Single(Real(view + 60) * z + Single(Real(view + 56) * y)));
            const double aside = Single(toPlace - toView);
            if (std::fabs(aside) > Real(kTolerance))
                side = aside > Real(kZero) ? 0 : 16;
        }
        Copy(from + 28, numbers + side, 8);
        Store8(from + 1, Load8(from + 1) | kHasSpeakers);
    }
    ctx.f1.f64 = loudness;
    return Call(ctx, base, sound_start_tracked, object, sound, 0u, from, kNotMoving, 0u, kNone, 0u);  // the sixth place belongs to f1
})

// Plays a sound of an object. When it is one of the two weapons that a player holds, the sound comes from that side.
//   In:  r3 user, or -1; r4 object; r5 sound; f1 how loud
//   Out: r3 is what the last function leaves
// (name unconfirmed)
H3_REPLACE_INT(821FCE88, sound_play_of_weapon, {
    constexpr uint32_t kCharacters = 200, kHeld = 602, kWeapons = 152, kHasSpeakers = 6;
    const uint32_t user = ctx.r3.u32, object = ctx.r4.u32, sound = ctx.r5.u32;
    const double loudness = ctx.f1.f64;
    GuestFrame frame(ctx, base, 80);
    const uint32_t from = frame.Address(0);  // see sound_play_at_side
    Store8(from + 1, 0);
    Call(ctx, base, sound_source_initialize, sound, object, kNone, kZeroVector, kAhead, from);
    const uint32_t numbers = SpeakerNumbers();
    const uint32_t unit = numbers == 0 || user == kNone ? kNone : Load32(TlsSlot(ctx, tls::kPlayerMappingGlobals) + kCharacters + user * 4);
    if (unit != kNone)
    {
        // Two bytes say which of the unit's weapons are in the right and in the left hand
        const uint32_t data = Data(ctx, unit);
        const auto WeaponIn = [&](uint32_t hand) {
            const int32_t which = Byte(data + kHeld + hand);
            return which == -1 ? kNone : Load32(data + (uint32_t(which) + kWeapons) * 4);
        };
        const uint32_t right = WeaponIn(0), left = WeaponIn(1);
        uint32_t side = 8;
        if (object == left && right != kNone)
            side = 0;
        else if (object == right && left != kNone)
            side = 16;
        Copy(from + 28, numbers + side, 8);
        Store8(from + 1, Load8(from + 1) | kHasSpeakers);
    }
    ctx.f1.f64 = loudness;
    return Call(ctx, base, sound_start_tracked, object, sound, 0u, from, kNotMoving, 0u, kNone, 0u);  // the sixth place belongs to f1
})

// Plays a sound that a script of the level asks for, such as a sentence that somebody says.
//   In:  r3 sound, or -1; r4 object that says it, or -1; r8 name of a filter for sounds; r9 where to put how long it is, or 0; f1 how loud
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(821FD468, scripted_sound_play, {
    constexpr uint32_t kSpeechBytes = 68, kEventText = 0x8203DBE4, kNoMotion = 0x82035FEC;
    constexpr uint32_t kMouth = 157, kHasWords = 1, kSoundBegun = 164;
    const uint32_t sound = ctx.r3.u32, object = ctx.r4.u32, filter = ctx.r8.u32, length = ctx.r9.u32;
    double loudness = ctx.f1.f64;
    GuestFrame frame(ctx, base, 352 - 80);
    if (length != 0)
        StoreFloat(length, Real(kZero));
    if (sound == kNone)
        return ctx.r3.u32;
    uint32_t playing = kNone;
    // Get an entry for sounds of scripts, and tell the script how long this one is
    const uint32_t which = Call(ctx, base, scripted_sound_begin, sound);
    if (which != kNone)
    {
        const uint32_t entry = TlsSlot(ctx, tls::kScriptedSounds) + which * 16;
        if (length != 0)
        {
            Call(ctx, base, sound_permutation_get_duration, sound, entry + 12);
            StoreFloat(length, ctx.f1.f64);
        }

        // Does it have words to be shown, and movements of the mouth?
        const uint32_t speech = Load32(Load32(kSoundTags) + 16) + uint32_t(Short(TagData(sound) + 12)) * kSpeechBytes + 52;
        const bool hasSpeech = (Load32(speech) & 7) != 0;
        const bool isBoth = hasSpeech && (Load32(speech) & 1) != 0;
        ctx.f1.f64 = loudness;
        Call(ctx, base, sound_print_debug_line, kEventText, sound);
        loudness = !(loudness > Real(kZero)) ? Real(kZero) : loudness < Real(kOne) ? loudness : Real(kOne);

        // A sound without words and without an object is a simple one
        if (object == kNone && !isBoth)
        {
            // From nowhere: {(16 bits) 1024, .., +4 how loud, .., +76 filter, +80 .., +92 which recording, +96 ..}
            const uint32_t request = frame.Address(48);
            StoreFloat(request + 4, loudness);
            Store32(request + 96, 0);
            Store8(request + 2, 0);
            Store8(request + 3, 0);
            Store32(request + 8, 0);
            Store16(request, 1024);
            Store32(request + 80, kNone);
            Store32(request + 76, Call(ctx, base, sound_effect_find, filter));
            Store32(request + 88, 0);
            Store32(request + 84, kNoMotion);
            Store32(request + 92, entry + 12);
            playing = Call(ctx, base, sound_begin, sound, request);
        }
        else
        {
            // From the mouth of the object. The words are shown even if there is no object
            const uint32_t from = frame.Address(0), marker = frame.Address(48);
            Store8(from + 1, 0);
            if (object != kNone)
            {
                Call(ctx, base, object_markers_get, object, kMouth, marker, 1u, 0u);
                Call(ctx, base, sound_source_initialize, sound, object, uint32_t(Load16(marker)), marker + 44, marker + 8, from);
            }
            const uint32_t bits = Load8(from + 1);
            Store8(from + 1, hasSpeech ? bits | kHasWords : bits & ~kHasWords);
            const uint32_t filterNumber = Call(ctx, base, sound_effect_find, filter);
            ctx.f1.f64 = loudness;  // it takes the sixth place of the numbers below
            playing = Call(ctx, base, sound_start_tracked, object, sound, isBoth ? 2u : 1u, from, kNoMotion, 0u, filterNumber, entry + 12);
        }
        Store32(TlsSlot(ctx, tls::kScriptedSounds) + which * 16 + 8, playing);
    }
    if (object == kNone)
        return ctx.r3.u32;

    // Tell the object: each kind of object has a list of parts that may have a function for this
    const uint32_t type = Load32(kObjectTypes + uint32_t(Byte(Data(ctx, object) + 154)) * 4);
    for (uint32_t i = 0;; ++i)
    {
        const uint32_t part = Load32(type + 172 + i * 4);
        if (part == 0)
            break;
        if (const uint32_t function = Load32(part + kSoundBegun); function != 0)
            CallIndirect(ctx, base, function, object, sound, playing);
    }
    return ctx.r3.u32;
})
