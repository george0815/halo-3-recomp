// Functions for reading and writing files piece by piece, for the letters of the fonts, for which player sits at which controller, and
// for the tables of the sound.
//
// They call other functions of the game or change its memory, in the same order as the original.
// H3Native/README.md explains how to read these functions; names are guesses.

#include "cseries/whole_numbers.h"
#include "game/game_state_layout.h"
#include "game/state_pieces.h"
#include "objects/call_helpers.h"
#include "replace.h"
#include "types/variables_drawing.h"
#include "types/variables_levels.h"
#include "types/variables_matches.h"
#include "types/variables_menus.h"
#include "types/variables_program.h"
#include "types/variables_sound.h"

#include <bit>
#include <cmath>
#include <cstdint>

H3_GAME_FUNCTION(82081F88, path_is_absolute_outside_maps);
H3_GAME_FUNCTION(82082070, csstrncpy);
H3_GAME_FUNCTION(820846A8, lock_take);
H3_GAME_FUNCTION(820A2B80, real_quantize);
H3_GAME_FUNCTION(820A67D8, stream_can_be_written);
H3_GAME_FUNCTION(820B5108, game_exp);  // exp
H3_GAME_FUNCTION(820D04C8, data_next_handle);
H3_GAME_FUNCTION(820D5C20, player_next_user_get);
H3_GAME_FUNCTION(820F5268, game_engine_is_running);
H3_GAME_FUNCTION(82101E00, get_last_error_thunk);
H3_GAME_FUNCTION(8213B140, sound_stop);
H3_GAME_FUNCTION(82189960, font_lock_holder_create);
H3_GAME_FUNCTION(8218EA38, font_lock_release);
H3_GAME_FUNCTION(821985D8, path_is_on_utility_drive);
H3_GAME_FUNCTION(8219C848, sound_memory_take);
H3_GAME_FUNCTION(8219C8D0, sound_memory_make_table);
H3_GAME_FUNCTION(8219EC48, file_work_add);
H3_GAME_FUNCTION(8219EFC0, wait_until_done);
H3_GAME_FUNCTION(821AC948, physical_memory_take_piece);
H3_GAME_FUNCTION(821D6BB0, shared_buffer_clear_part);
H3_GAME_FUNCTION(821EC160, data_make);
H3_GAME_FUNCTION(821EC580, piece_store_reset);
H3_GAME_FUNCTION(821EC7B0, data_next_index);
H3_GAME_FUNCTION(821ED280, file_work_describe);
H3_GAME_FUNCTION(821ED558, file_work_begin);
H3_GAME_FUNCTION(821ED668, file_write_begin);
H3_GAME_FUNCTION(821ED928, file_size_start);
H3_GAME_FUNCTION(821EE278, stream_close);
H3_GAME_FUNCTION(821EE518, stream_finish_pieces);
H3_GAME_FUNCTION(821EE690, stream_restart_reading);
H3_GAME_FUNCTION(821EE9B0, stream_can_be_read);
H3_GAME_FUNCTION(821EEA08, stream_flush);
H3_GAME_FUNCTION(821F18C8, font_letter_forget);
H3_GAME_FUNCTION(821F2208, font_block_update);
H3_GAME_FUNCTION(821F35F8, map_file_open);
H3_GAME_FUNCTION(821F3798, level_copy_is_open);
H3_GAME_FUNCTION(821F56E0, map_file_find);
H3_GAME_FUNCTION(821F6BA0, random_seeds_make);
H3_GAME_FUNCTION(821F6C58, random_seed_make);
H3_GAME_FUNCTION(821F70F0, random_math_take_state);
H3_GAME_FUNCTION(821F7370, player_mapping_set_controller);
H3_GAME_FUNCTION(821F74F0, user_set_unit);
H3_GAME_FUNCTION(821F7750, local_player_set_unit);
H3_GAME_FUNCTION(821F7890, player_mapping_take_state);
H3_GAME_FUNCTION(821F9F28, pending_sounds_release_all);
H3_GAME_FUNCTION(821FA1A8, sound_group_play_event);
H3_GAME_FUNCTION(821FA6B0, group_sound_stop);
H3_GAME_FUNCTION(821FA9F0, sound_instance_new);
H3_GAME_FUNCTION(821FAAD0, sound_get_reference_block);
H3_GAME_FUNCTION(821FB2F8, sound_classes_take_state);
H3_GAME_FUNCTION(821FEF30, sounds_update_surroundings);
H3_GAME_FUNCTION(82283260, content_open_file_on_storage);
H3_GAME_FUNCTION(822865E0, resource_cache_new);
H3_GAME_FUNCTION(82286F08, hash_table_clear);
H3_GAME_FUNCTION(82287140, hash_table_remove);
H3_GAME_FUNCTION(824555F0, letter_forget);
H3_GAME_FUNCTION(82581930, XFlushUtilityDrive);
H3_GAME_FUNCTION(82582530, CloseHandle);
H3_GAME_FUNCTION(8258E090, memory_copy);
H3_GAME_FUNCTION(8258E5C0, memory_fill);  // memset

namespace
{
    using namespace h3::native::objects::call_helpers;
    using namespace h3::native::game::state_pieces;
    using namespace h3::native::cseries::whole_numbers;
    using namespace h3::native::vars;
    namespace objects = h3::native::objects;
    namespace tls = h3::native::game::tls;  // the list of each thread: where the parts of the game's state are
    namespace ppc = h3::native::cseries::ppc;
    using h3::native::Call;
    using h3::native::GuestFrame;
    using objects::Load16;
    using objects::Load32;
    using objects::Load8;
    using objects::ShiftBit;
    using objects::Single;
    using objects::TlsSlot;

    // Where the addresses of some of the game's tables are in the thread's list
    // which player each user and controller has: +52 by controller, +116 by user, +184 the user's units

    // A file that is read or written piece by piece: {how many buffers it has, +4 the buffers, 32 bytes each: {memory, +4 its size, +8 (byte) the
    // memory belongs to somebody else, ..}, .., +100 (byte) it is written in another way, +104 which direction, +108 which buffer it uses, +112 the
    // console's handle, .., +124 how large it is, .., +132 (byte) it has buffers}
    namespace stream
    {
        constexpr uint32_t kBufferSize = 32, kWrittenInAnotherWay = 100, kDirection = 104, kBuffer = 108, kFile = 112, kSize = 124;
        constexpr uint32_t kHasBuffers = 132;
        enum Direction : uint32_t { kWrites = 0, kReads = 1 };  // all others: both

        uint32_t BufferAt(uint32_t stream, uint32_t i) { return stream + 4 + i * kBufferSize; }
    }
}

// Takes the memory for the buffers of a file that is read or written piece by piece. If one can't be had, all are given back.
//   In:  r3 the stream
//        r4 where the memory comes from: a thing with functions
//        r5 how large each buffer is
//   Out: r3 = 1 if it worked
H3_REPLACE_INT(821EDEF8, stream_buffers_make, {
    constexpr uint32_t kBufferName = 0x8203D3C0, kTake = 0, kGiveBack = 4;
    const uint32_t file = ctx.r3.u32, store = ctx.r4.u32, size = ctx.r5.u32;
    GuestFrame frame(ctx, base, 80);
    bool isMade = true;
    for (uint32_t i = 0; isMade && int32_t(i) < int32_t(Load32(file)); ++i)
    {
        // One after the other, until there is no memory any more
        const uint32_t buffer = stream::BufferAt(file, i), memory = CallMethod(ctx, base, store, kTake, size, kBufferName);
        Store8(buffer + 8, 0);
        Store32(buffer, memory);
        if (memory != 0)
            Store32(buffer + 4, size);
        else
            isMade = false;
    }
    // It didn't work: give back what was taken
    if (!isMade)
        for (uint32_t i = 0; int32_t(i) < int32_t(Load32(file)); ++i)
        {
            const uint32_t buffer = stream::BufferAt(file, i);
            if (const uint32_t memory = Load32(buffer); memory != 0)
                CallMethod(ctx, base, store, kGiveBack, memory);
            Store32(buffer + 4, 0);
        }
    Store8(file + stream::kHasBuffers, isMade ? 1 : 0);
    return isMade ? 1 : 0;
})

// Gives the memory of a stream's buffers back, after waiting for what is still being written.
//   In:  r3 stream: {number of buffers; then 32 bytes for each}
//        r4 store: where the memory came from
//   Out: r3 = what the last function leaves
H3_REPLACE_INT(821EDFF0, stream_buffers_dispose, {
    const uint32_t stream = ctx.r3.u32, store = ctx.r4.u32;
    GuestFrame frame(ctx, base, 48);
    if (Load8(stream + 132) == 0)
        return stream;
    // Close the file. That waits for all that is still being read or written
    const uint32_t done = Call(ctx, base, stream_close, stream);
    uint32_t answer = done;
    if (int32_t(Load32(stream)) > 0)
    {
        uint32_t buffer = 0;
        uint32_t bufferAt = stream + 12;
        do
        {
            // Only memory that was taken for it (see stream_buffers_make)
            if (Load8(bufferAt) == 0)
                answer = CallMethod(ctx, base, store, 4, Load32(bufferAt - 8));
            Store32(bufferAt - 4, 0);
            Store8(bufferAt, 0);
            buffer = buffer + 1;
            bufferAt = bufferAt + 32;
        } while (int32_t(buffer) < int32_t(Load32(stream)));
    }
    Store8(stream + 132, 0);
    return answer;
})

// Opens a file to read or write it piece by piece, and waits until it is open.
//   In:  r3 the stream
//        r4 the path of the file
//        r5 the direction: 0 it is written, 1 it is read, others both
//        r6 0 to make the file anew, 1 to use one that is there
//   Out: r3 = 1 if it worked
// (name unconfirmed)
H3_REPLACE_INT(821EE078, stream_open, {
    constexpr uint32_t kNumberIsSet = 0x82084F90, kFileOpenTask = 0x821EEF30, kOpenWork = 9;
    constexpr uint32_t kMayRead = 1, kMayWrite = 2;
    const uint32_t file = ctx.r3.u32, path = ctx.r4.u32, direction = ctx.r5.u32, mustExist = ctx.r6.u32;
    GuestFrame frame(ctx, base, 384);
    if (Load32(kFilesAreOff) == 1)
        return 0;
    const uint32_t isSizeKnown = frame.Address(0), size = frame.Address(4), isOpen = frame.Address(8), work = frame.Address(16);
    Store32(isOpen, 0);
    const uint32_t access = direction == stream::kWrites ? kMayWrite : direction == stream::kReads ? kMayRead : kMayRead | kMayWrite;
    // Files that are only kept for a while on the hard disk are written in another way
    const bool isForAWhile = (access & kMayWrite) != 0 && True(Call(ctx, base, path_is_on_utility_drive, path));
    Store8(file + stream::kWrittenInAnotherWay, isForAWhile ? 1 : 0);
    // Another thread opens it; wait for that one
    Call(ctx, base, file_work_describe, path, access, mustExist == 0 ? 1u : 0u, 0u, 0u, 0u, file + stream::kFile, work);
    if (Call(ctx, base, file_work_add, kOpenWork, work, 0u, kFileOpenTask, isOpen, 1u) == kNone)
    {
        Store32(file + stream::kFile, kNone);
        return 0;
    }
    Call(ctx, base, wait_until_done, isOpen, kNumberIsSet, 0u);
    if (const uint32_t handle = Load32(file + stream::kFile); handle == 0 || handle == kNone)
        return 0;
    Store32(file + stream::kDirection, direction);
    // A file that was there: how large is it?
    bool isReady = mustExist != 1;
    if (!isReady)
    {
        Store32(size, 0);
        const uint32_t handle = Load32(file + stream::kFile);
        Store32(isSizeKnown, 0);
        if (Call(ctx, base, file_size_start, handle, size, 0u, kOpenWork, isSizeKnown) != kNone)
        {
            Call(ctx, base, wait_until_done, isSizeKnown, kNumberIsSet, 0u);
            Store32(file + stream::kSize, Load32(size));
            isReady = true;
        }
    }
    // Begin at once to read
    if (direction == stream::kReads)
    {
        Store32(file + stream::kBuffer, 0);
        Call(ctx, base, stream_restart_reading, file);
    }
    else if (direction == stream::kWrites)
        Store32(file + stream::kBuffer, 1);
    return isReady ? 1 : 0;
})

// Waits for all pieces that are still being read, and throws them away.
//   In:  r3 the stream
//   Out: r3 = what the last function leaves
// (name unconfirmed)
H3_REPLACE_INT(821EEAD0, stream_finish_reading, {
    const uint32_t stream = ctx.r3.u32;
    GuestFrame frame(ctx, base, 16);
    if ((Load32(kFilesAreOff) - 1) == 0)
        return stream;
    // Nothing to do if the file isn't open
    const uint32_t isUsable = Call(ctx, base, stream_can_be_read, stream);
    if (!True(isUsable))
    {
        const uint32_t isPending = Call(ctx, base, stream_can_be_written, stream);
        if (!True(isPending))
            return isPending;
    }
    // Wait, send off what is still there, and wait for that, too
    Call(ctx, base, stream_finish_pieces, stream);
    Call(ctx, base, stream_flush, stream);
    return Call(ctx, base, stream_finish_pieces, stream);
})

// Begins to write one buffer of a stream into its file.
//   In:  r3 the stream; +116 the place in the file, +124 the file's size
//        r4 buffer: which buffer
//   Out: r3 = the work that writes it; what the closing leaves if it didn't work
// (name unconfirmed)
H3_REPLACE_INT(821EEC10, stream_write_buffer, {
    const uint32_t stream = ctx.r3.u32, buffer = ctx.r4.u32;
    GuestFrame frame(ctx, base, 48);
    const uint32_t bufferOffset = buffer << 5;
    const uint32_t bufferAt = bufferOffset + stream;
    // A buffer: {.., +4 memory, .., +20 how many bytes are in it, +24 how many were written, +28 how many should be, +32 it is done}
    const uint32_t used = Load32(bufferAt + 20);
    const uint32_t memory = Load32(bufferAt + 4);
    // (These two go on the stack: where the thread notes how many it wrote, and that it is done)
    Store32(frame.Address(4), bufferAt + 24);
    Store32(frame.Address(12), bufferAt + 32);
    Store32(bufferAt + 28, used);
    const uint32_t work = Call(ctx, base, file_write_begin, Load32(stream + 112), memory, used, Load32(stream + 116), 0u, 0u, 5u,
        uint32_t(Load8(stream + 100)));
    // The list of work is full: give up
    if (work == kNone)
        return Call(ctx, base, stream_close, stream);
    const uint32_t oldPlace = Load32(stream + 116);
    const uint32_t written = Load32(bufferAt + 28);
    const uint32_t fileSize = Load32(stream + 124);
    const uint32_t newPlace = oldPlace + written;
    // The next buffer goes behind this one, and the file may have grown
    Store32(stream + 116, newPlace);
    const uint32_t newSize = int32_t(fileSize) > int32_t(newPlace) ? fileSize : newPlace;
    Store32(stream + 124, newSize);
    return work;
})

// Closes a file: work for the thread that handles files.
//   In:  r3 task: where the handle of the file is
//   Out: r3 = always 1
// (name unconfirmed)
H3_REPLACE_INT(821EFB90, file_close_whole_work, {
    const uint32_t task = ctx.r3.u32;
    GuestFrame frame(ctx, base, 16);
    const uint32_t isClosed = Call(ctx, base, CloseHandle, Load32(task));
    if (isClosed == 0)
    {
        const uint32_t error = Call(ctx, base, get_last_error_thunk);
        Store32(kLastFileError, error);
    }
    // Have all written to the hard disk now
    if (Load8(kHasStorage) != 0)
        Call(ctx, base, XFlushUtilityDrive);
    return 1;
})

// Tells how much space the picture of a letter needs.
//   In:  r4 letter: the number of the letter in the font file
//   Out: r3 = the size, or kNone
// (name unconfirmed)
H3_REPLACE_INT(821F1358, font_letter_get_size, {
    const uint32_t letter = ctx.r4.u32;
    // No such letter, or only the simple letters of the program are used, which have no pictures in a file
    if (letter == kNone)
        return kNone;
    if (Load8(kUsesEmergencyFont) != 0)
        return kNone;
    const uint32_t font = Load32(TlsSlot(ctx, tls::kFontCache) + 12);
    // {.., +60 how large a page is, as a power of 2, .., +112 the table of the pictures, 24 bytes each: {.., +8 its first page}}
    return Load32(ShiftLeft(Load32(Load32(Load32(font + 112) + 68) + uint32_t(uint16_t(letter)) * 24 + 8),
        Load32(font + 60)) + Load32(TlsSlot(ctx, tls::kFontCache) + 16) + 8);
})

// Makes the tables for the letters that are in memory: one for 200 letters, and one to find a letter quickly.
//   Out: r3 = what the last function leaves
// (name unconfirmed)
H3_REPLACE_INT(821F15C0, font_cache_make_tables, {
    constexpr uint32_t kTableName = 0x8203D454, kFinderName = 0x8203D464, kShortTableBytes = 0x821F19C8, kEntryWordsEqual = 0x821F19D8;
    GuestFrame frame(ctx, base, 64);
    // The letters that will be needed soon
    const uint32_t letters = Call(ctx, base, data_make, kTableName, 200u, 8u, 0u, kMainMemory);
    Store32(TlsSlot(ctx, tls::kFontCache) + 4, letters);
    const uint32_t finder = CallMethod(ctx, base, kMainMemory, 0, 0x4B40u, kFinderName);
    // A table with 1600 places to begin at, for 800 entries of 4 bytes
    if (finder != 0)
    {
        Call(ctx, base, csstrncpy, finder, kFinderName, 32u);
        Store8(finder + 31, 0);
        Store32(finder + 52, kMainMemory);
        Store32(finder + 32, 1600);
        Store32(finder + 36, 800);
        Store32(finder + 44, kShortTableBytes);
        Store32(finder + 48, kEntryWordsEqual);
        Store32(finder + 40, 4);
        Call(ctx, base, hash_table_clear, finder);
    }
    Store32(TlsSlot(ctx, tls::kFontCache) + 8, finder);
    const uint32_t lettersNow = Load32(TlsSlot(ctx, tls::kFontCache) + 4);
    // Bit: the table may be used now
    Store8(lettersNow + 41, 1);
    return Call(ctx, base, piece_store_reset, lettersNow);
})

// Notes that a letter is used for the picture that is being drawn now.
//   In:  r4 letter: the number of the letter
//   Out: r3 = what the last function leaves
// (name unconfirmed)
H3_REPLACE_INT(821F16A0, font_letter_keep_for_picture, {
    constexpr uint32_t kPlace = 0x820010B0;
    const uint32_t letter = ctx.r4.u32;
    GuestFrame frame(ctx, base, 32);
    Call(ctx, base, font_lock_holder_create, frame.Address(0));
    Call(ctx, base, font_letter_forget, frame.Address(0), letter);
    Store32(frame.Address(0), kPlace);
    return Call(ctx, base, font_lock_release, frame.Address(4));
})

// Takes a letter out of the memory for letters.
//   In:  r3 lock: for waiting until nobody draws it
//        r4 letter: the number of the letter
//   Out: r3 = what the last function leaves
// (name unconfirmed)
H3_REPLACE_INT(821F18C8, font_letter_forget, {
    const uint32_t lock = ctx.r3.u32, letter = ctx.r4.u32;
    GuestFrame frame(ctx, base, 32);
    const uint32_t font = Load32(TlsSlot(ctx, tls::kFontCache) + 12);
    const uint32_t pictures = Load32(TlsSlot(ctx, tls::kFontCache) + 16);
    const uint32_t shift = Load32(font + 60);
    // Where its picture is (see font_letter_get_size): {.., +8 which place in the store for drawing}
    const uint32_t pictureNumber = Load32(Load32(Load32(font + 112) + 68) + uint32_t(uint16_t(letter)) * 24 + 8);
    const uint32_t pictureOffset = ShiftLeft(pictureNumber, shift);
    const uint32_t picture = pictureOffset + pictures;
    const uint32_t surface = Load32(picture + 8);
    // It can be in the store for drawing, too (20 bytes for each place there)
    if (surface != kNone && Load32(kLetters + surface * 20) != kNone)
        Call(ctx, base, letter_forget, lock, surface);
    // It can't be found any more
    return Call(ctx, base, hash_table_remove, Load32(TlsSlot(ctx, tls::kFontCache) + 8), picture);
})

// Closes all eight font files.
//   Out: r3 = what the last function leaves
// (name unconfirmed)
H3_REPLACE_INT(821F1F00, font_files_close, {
    constexpr uint32_t kFontFiles = 0x8296E7C0;
    GuestFrame frame(ctx, base, 64);
    Store8(frame.Address(0), 0);
    // This thread doesn't see the fonts yet: take them for a moment
    if (TlsSlot(ctx, tls::kFontCache) == 0)
    {
        // From here on, no other thread may change it
        Call(ctx, base, lock_take, 37u);
        Store8(frame.Address(0), 1);
        Store32(tls::kFontCache + Load32(ctx.r13.u32), kLettersInPicture);
    }
    uint32_t filesLeft = 8;
    uint32_t fileAt = kFontFiles;
    do
    {
        if (Load32(fileAt + 16) != kNone)
            Call(ctx, base, font_block_update, 1u, fileAt);
        Store32(fileAt, kNone);
        Store32(fileAt + 28, 0);
        filesLeft = filesLeft - 1;
        fileAt = fileAt + 0x8020;
    } while (filesLeft != 0);
    return Call(ctx, base, font_lock_release, frame.Address(0));
})

// Clears the list of level files when the program starts.
//   Out: r3 = the address of the list
// (name unconfirmed)
H3_REPLACE_INT(821F3318, map_file_entries_clear, {
    constexpr uint32_t kFiles = 15, kFileBytes = 0x3010;
    // {the file's handle, .., +8 the head of the file, with texts such as its path (+36) and the date of the program (+292)}. The texts are
    // empty now, and twelve numbers of the head are 0
    for (uint32_t i = 0; i < kFiles; ++i)
    {
        const uint32_t file = kLevelCopies + i * kFileBytes;
        for (const uint32_t text : {36, 292, 404, 440, 720})
            Store8(file + text, 0);
        for (uint32_t number = 760; number <= 804; number += 4)
            Store32(file + number, 0);
    }
    // The list of levels that couldn't be copied, 264 bytes each: {the name, ..}
    for (uint32_t i = 0; i < 8; ++i)
        Store8(kLevelsNotCopied + i * 264, 0);
    return kLevelCopies;
})

// Copies the header of a level file, and makes that file the present one.
//   In:  r3 path: the name of the level
//        r4 out: where to put the header, 12,288 bytes
//   Out: r3 = 1 if it worked
// (name unconfirmed)
H3_REPLACE_INT(821F3500, cache_file_header_read, {
    const uint32_t path = ctx.r3.u32, out = ctx.r4.u32;
    GuestFrame frame(ctx, base, 48);
    // Is it one of the 15 level files that the game has open?
    const uint32_t index = Call(ctx, base, map_file_find, path);
    // A path with a drive that isn't in the folder of the levels: it can be on a memory unit
    const uint32_t isAbsoluteOutsideMaps = Call(ctx, base, path_is_absolute_outside_maps, path);
    if (True(isAbsoluteOutsideMaps))
        Call(ctx, base, content_open_file_on_storage, path);
    uint32_t mayOpen = 0;
    // Some versions of the program may open a file that isn't in the list
    if (Load8(kLevelsAreNotCopied) == 0)
    {
        if (Load8(kRunsFromDisc) != 0 && Load8(kHasStorage) == 0)
            mayOpen = 1;
    }
    else
        mayOpen = 1;
    uint32_t file = 0;
    if (True(mayOpen))
    {
        file = index;
        // Not in the list: open it as number 3, the first that isn't shared by all levels
        if (index == kNone)
        {
            const uint32_t isOpened = Call(ctx, base, map_file_open, 3u, path);
            if (!True(isOpened))
                return 0;
            file = 3;
        }
    }
    else
    {
        if (index == kNone)
            return 0;
        file = index;
    }
    Store32(kLevelCopyInUse, file);
    Call(ctx, base, memory_copy, out, file * 0x3010 + kLevelCopyHeads, 0x3000u);
    return 1;
})

// Gives the header of a level file if that file is ready.
//   In:  r3 path: the name of the level
//   Out: r3 = the address of the header, or 0
H3_REPLACE_INT(821F3730, map_file_get_header, {
    const uint32_t path = ctx.r3.u32;
    GuestFrame frame(ctx, base, 16);
    const uint32_t index = Call(ctx, base, map_file_find, path);
    const uint32_t isOpen = Call(ctx, base, level_copy_is_open, index);
    const uint32_t offset = index * 0x3010;
    if (True(isOpen) && Load8(kLevelCopyIsWhole + offset) != 0)
        return offset + kLevelCopySums;
    return 0;
})

// Begins to read something from a section of the present level file.
//   In:  r3 section: which section
//        r4 offset: where in it
//        r5 size: how many bytes
//        r6 out: where to put them
//        r7 done: gets a mark when it is over
//        r8 sixth: handed on
//   Out: r3 = the work that reads it, or kNone
// (name unconfirmed)
H3_REPLACE_INT(821F3828, map_file_read_section, {
    constexpr uint32_t kSectionPlaces = 0x829AED34;
    const uint32_t section = ctx.r3.u32, offset = ctx.r4.u32, size = ctx.r5.u32, out = ctx.r6.u32, done = ctx.r7.u32, sixth = ctx.r8.u32;
    GuestFrame frame(ctx, base, 32);
    const uint32_t file = Load32(kLevelCopyInUse);
    // Where the sections of a file begin is in its head
    const uint32_t sectionStart = Load32(kSectionPlaces + ((file * 3076 + section) << 2));
    // Another thread reads it
    if (sectionStart != kNone)
        return Call(ctx, base, file_work_begin, Load32(kLevelCopies + file * 0x3010), out, size, sectionStart + offset, 2u, 9u, done,
            sixth);
    return kNone;
})

// Tells how much memory the copying of levels wants. The numbers for the stages of the game are explained nowhere that we know of.
//   In:  r4 stage: which stage of the game
//        r5 out: gets {1 if it wants some, how much}
H3_REPLACE_INT(821F4530, map_loader_get_wish, {
    const uint32_t stage = ctx.r4.u32, out = ctx.r5.u32;
    // One megabyte in stage 1, a quarter of it in stages 4 to 6, otherwise nothing
    if (stage == 1)
    {
        Store32(out, 1);
        Store32(out + 4, 0x100000);
        return ctx.r3.u32;
    }
    if (stage == 4 || stage == 5 || stage == 6)
    {
        Store32(out + 4, 0x40000);
        Store32(out, 1);
        return ctx.r3.u32;
    }
    Store32(out, 0);
    Store32(out + 4, 0);
    return ctx.r3.u32;
})

// Makes the tables for sounds that are read from the level file.
//   Out: r3 = where the memory for the sounds begins
// (name unconfirmed)
H3_REPLACE_INT(821F6050, sound_resource_tables_make, {
    constexpr uint32_t kPiecesName = 0x8203D578, kStoreName = 0x8203D584, kAsyncTaskIsDone = 0x821F6230, kLinkedDatumDelete = 0x821F6298;
    GuestFrame frame(ctx, base, 48);
    // The pieces that are read or in memory: 512, 40 bytes each
    const uint32_t requests = Call(ctx, base, data_make, kPiecesName, 512u, 40u, 0u, kMainMemory);
    Store32(frame.Address(4), kMainMemory);
    Store32(frame.Address(12), kNone);
    Store32(kSoundPieces, requests);
    // The store that shares out the memory in 512 pages of 16 KB each (2 to the power 14)
    const uint32_t pages = Call(ctx, base, resource_cache_new, kStoreName, 512u, 14u, 512u, 0u, kLinkedDatumDelete, kAsyncTaskIsDone, 0u);
    Store32(kSoundPageCache, pages);
    Store32(pages + 52, 2);
    // And the memory itself: 8 MB
    const uint32_t memory = Call(ctx, base, physical_memory_take_piece, 1u, 0u, 0x800000u, 0u);
    Store32(kSoundMemory, memory);
    return memory;
})

// Works out how long a recording of a sound takes to play, at the lowest pitch that can be chosen for it.
//   In:  r3 sound: the content of the sound's tag
//        r4 range: the pitch range to which the recording belongs
//        r5 samples: how many samples the recording has
//   Out: f1 = how many thousandths of a second, as if it were played at its natural pitch
// (name unconfirmed)
H3_REPLACE_DOUBLE(821F6488, sound_samples_get_milliseconds, {
    constexpr uint32_t kThousand = 0x820336F0, kSampleRates = 0x82039274, kCents = 0x8205872C;
    const uint32_t sound = ctx.r3.u32, range = ctx.r4.u32, samples = ctx.r5.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 64);
    // The tag only has numbers, which say where in the common data of all sounds its settings are
    const uint32_t numbersIndex = SignedShort(range + 2);
    const uint32_t playbackIndex = SignedShort(sound + 12);
    const uint32_t sounds = Load32(kSoundTags);
    const uint32_t scaleIndex = SignedShort(sound + 14);
    const uint32_t playbacks = Load32(sounds + 16);
    const uint32_t rangeNumbers = Load32(sounds + 52);
    const uint32_t scales = Load32(sounds + 28);
    const uint32_t naturalPitch = SignedShort(numbersIndex * 14 + rangeNumbers);
    const uint32_t playbackOffset = playbackIndex * 68;
    const uint32_t playback = playbackOffset + playbacks;
    // Two settings change the pitch by chance, between two numbers. The lower one of each counts: that takes longest
    const uint32_t lowestPitch = Short(playback + 36) > Short(playback + 38) ? uint32_t(Load16(playback + 38)) : uint32_t(Load16(playback + 36));
    const uint32_t scaleOffset = scaleIndex * 20;
    const uint32_t scale = scaleOffset + scales;
    const uint32_t lowestChange = Short(scale + 8) <= Short(scale + 10) ? uint32_t(Load16(scale + 8)) : uint32_t(Load16(scale + 10));
    const double perCent = Real(kCents);
    // Pitches are in hundredths of a semitone; 1200 more is twice as fast. A power of e makes a factor of it
    ctx.f1.f64 = Single((ToReal(Signed16(lowestChange) + Signed16(lowestPitch))) * perCent);
    Call(ctx, base, game_exp);
    const double speed = ctx.f1.f64;
    ctx.f1.f64 = Single(ToReal(naturalPitch) * perCent);
    Call(ctx, base, game_exp);
    const double naturalSpeed = ctx.f1.f64;
    // 22,050, 44,100 or 32,000 samples a second
    const uint32_t codecIndex = Load16(sound + 4);
    const uint32_t soundsToo = Load32(kSoundTags);
    const uint32_t codecs = Load32(soundsToo + 4);
    const uint32_t rateNumber = Load8(Signed16(codecIndex) * 3 + codecs);
    const uint32_t samplesPerSecond = Load32(kSampleRates + (Signed8(rateNumber) << 2));
    return Single((Single(Single(Single(double(samples)) * Single(naturalSpeed)) * Real(kThousand))) / (Single(ToReal(samplesPerSecond) *
        Single(speed))));
})

// Finds the tag with all sounds of a new level, and marks all pieces of sound as not loaded.
//   In:  nothing
//   Out: r3 = a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(821F6978, sound_layout_connect, {
    constexpr uint32_t kAllSounds = 0x75676821, kIsPrepared = 1 << 27;  // the kind of tag: "ugh!"; a bit of a piece
    constexpr uint32_t kPieceCount = 148, kPieces = 152, kPieceSize = 20;
    // Read right from the disc, without a hard disk, the sounds have fewer variants
    Store8(kSoundTagsAreWide, Load8(kRunsFromDisc) != 0 && Load8(kHasStorage) == 0 ? 1u : 0u);
    // The same level begins again: all is there already
    if (Load8(kLevelIsKept) != 0)
        return ctx.r3.u32;
    // The level has a list of the tags that there is only one of: {the kind, +4 the tag}
    const uint32_t header = Load32(kTagTable), specialTags = Load32(header + 20);
    uint32_t tag = kNone;
    for (uint32_t i = 0; int32_t(i) < int32_t(Load32(header + 16)); ++i)
        if (Load32(specialTags + i * 8) == kAllSounds)
            tag = Load32(specialTags + i * 8 + 4);
    const uint32_t sounds = TagData(tag);
    Store32(kSoundTags, sounds);
    for (uint32_t i = 0; int32_t(i) < int32_t(Load32(sounds + kPieceCount)); ++i)
    {
        // {the page, or -1, +4 bits, +8 where it is in memory, ..}
        const uint32_t piece = Load32(sounds + kPieces) + i * kPieceSize;
        if (Load32(piece) == kNone || (Load32(piece + 4) & kIsPrepared) != 0)
            continue;
        Store32(piece + 8, kNone);
        Store32(piece + 4, Load32(piece + 4) | kIsPrepared);
    }
    return ctx.r3.u32;
})

// Takes the place for the random numbers in the game state.
//   Out: r3 = what the last function leaves
H3_REPLACE_INT(821F6C08, random_math_initialize, {
    constexpr uint32_t kPartName3 = 0x8203B204, kPartName2 = 0x8203D598, kPartName = 0x8275E274;
    GuestFrame frame(ctx, base, 16);
    const uint32_t place = Call(ctx, base, random_math_take_state, kPartName, kPartName2, kPartName3, 4u);
    Store32(tls::kRandomState + Load32(ctx.r13.u32), place);
    return Call(ctx, base, random_seeds_make);
})

// Takes a piece of the game state for the random numbers.
//   In:  r3 owner: gets which piece, and which thread took it
//        r4 name: the name of the piece
//        r5 a second name
//        r6 bytes: how many bytes
//   Out: r3 = where this thread sees it
H3_REPLACE_INT(821F70F0, random_math_take_state, {
    constexpr uint32_t kGameStateSetRandomMath = 0x821F6B90;
    const uint32_t owner = ctx.r3.u32, name = ctx.r4.u32, secondName = ctx.r5.u32, bytes = ctx.r6.u32;
    GuestFrame frame(ctx, base, 32);
    return TakeStatePiece(ctx, base, kSharedBlock, owner, name, secondName, bytes, tls::kRandomState, kGameStateSetRandomMath);
})

// The same without a second name.
//   In:  r3 out: gets which piece, and which thread took it
//        r4 size: how many bytes
//        r5 name: the name of the piece
//   Out: r3 = where this thread sees it
H3_REPLACE_INT(821F7190, random_math_take_state_plain, {
    constexpr uint32_t kPlace = 0x820009C0;
    const uint32_t out = ctx.r3.u32, size = ctx.r4.u32, name = ctx.r5.u32;
    return Call(ctx, base, random_math_take_state, out, name, kPlace, size);
})

// Gives the piece of the game state for the random numbers back.
//   In:  r3 taken: what the function above wrote
//   Out: r3 = what the last function leaves
H3_REPLACE_INT(821F71A8, random_math_give_state_back, {
    const uint32_t taken = ctx.r3.u32;
    const uint32_t piece = Load32(taken + 4);
    Store32(tls::kRandomState + Load32(ctx.r13.u32), 0);
    return Call(ctx, base, shared_buffer_clear_part, 1u, piece);
})

// Forgets which player has which controller and user.
//   Out: r3 = the address of the last field
H3_REPLACE_INT(821F71D8, player_mapping_clear, {
    GuestFrame frame(ctx, base, 32);
    const uint32_t mapping = TlsSlot(ctx, tls::kPlayerMappingGlobals);
    // {(2 bytes) how many play here, +2 (2 bytes) how many controllers, three lists with a word for each of the four places: +4 which player,
    // +20 which character that player controls, +36 which player has the controller; two lists with a word for each of the 16 players: +52
    // which controller, +116 which place}
    Store16(mapping, 0);
    Store16(mapping + 2, 0);
    FillWords(mapping + 4, kNone, 12);
    Call(ctx, base, memory_fill, mapping + 52, kNone, 64u);
    Call(ctx, base, memory_fill, mapping + 116, kNone, 64u);
    // The same for the four parts of the screen, where one can also watch another player: {+180 (2 bytes) how many, +184 which player, +200
    // which character is seen, +216 (a byte for each of the 16 players) in which parts, one bit each}
    Store16(mapping + 180, 0);
    FillWords(mapping + 184, kNone, 8);
    Call(ctx, base, memory_fill, mapping + 216, 0u, 16u);
    return mapping + 216;
})

// Notes which controller belongs to a player.
//   In:  r3 controller: the player
//        r4 the controller, 0 to 3, or kNone to take it away
//   Out: r3 = what the function leaves
H3_REPLACE_INT(821F7370, player_mapping_set_controller, {
    const uint32_t player = ctx.r3.u32, controller = ctx.r4.u32;
    GuestFrame frame(ctx, base, 48);
    const uint32_t placeInList = uint32_t(uint16_t(player)) + 13;
    const uint32_t controllerOf = placeInList << 2;
    const uint32_t oldController = Load32(TlsSlot(ctx, tls::kPlayerMappingGlobals) + controllerOf);
    // That is known already. (+52: the controller of each player, +36: the player of each controller)
    if (oldController == controller)
        return player;
    // Take it out of both lists. One less
    if (controller == kNone)
    {
        Store32(((oldController + 9) << 2) + TlsSlot(ctx, tls::kPlayerMappingGlobals), kNone);
        Store32(TlsSlot(ctx, tls::kPlayerMappingGlobals) + controllerOf, kNone);
        Store16(TlsSlot(ctx, tls::kPlayerMappingGlobals) + 2, uint32_t(Load16(TlsSlot(ctx, tls::kPlayerMappingGlobals) + 2)) - 1);
        return player;
    }
    // Otherwise take the old one out first, then note it in both lists. One more
    const uint32_t cleared = Call(ctx, base, player_mapping_set_controller, player, kNone);
    Store32(TlsSlot(ctx, tls::kPlayerMappingGlobals) + controllerOf, controller);
    Store32(((controller + 9) << 2) + TlsSlot(ctx, tls::kPlayerMappingGlobals), player);
    Store16(TlsSlot(ctx, tls::kPlayerMappingGlobals) + 2, uint32_t(Load16(TlsSlot(ctx, tls::kPlayerMappingGlobals) + 2)) + 1);
    return cleared;
})

// Notes which character a player controls.
//   In:  r3 the player
//        r4 unit: the character, or kNone
//   Out: r3 = what the last function leaves
// (name unconfirmed)
H3_REPLACE_INT(821F7478, player_mapping_set_unit, {
    const uint32_t player = ctx.r3.u32, unit = ctx.r4.u32;
    GuestFrame frame(ctx, base, 32);
    const uint32_t place = Load32(((uint32_t(uint16_t(player)) + 29) << 2) + TlsSlot(ctx, tls::kPlayerMappingGlobals));
    uint32_t lastAnswer = place;
    // Does the player play here? Then whoever sits at that place controls the character
    if (place != kNone)
        lastAnswer = Call(ctx, base, user_set_unit, place, unit);
    uint32_t answer = lastAnswer;
    uint32_t screenPart = kNone;
    // All parts of the screen that show this player see through the eyes of the character now
    while (true)
    {
        if (player != kNone)
        {
            const uint32_t nextPart = Call(ctx, base, player_next_user_get, player, screenPart);
            screenPart = nextPart;
            answer = nextPart;
        }
        if (screenPart == kNone)
            break;
        answer = Call(ctx, base, local_player_set_unit, screenPart, unit);
    }
    return answer;
})

// Takes a player away from all parts of the screen that show them.
//   In:  r3 the player
//   Out: r3 = what the last function leaves
// (name unconfirmed)
H3_REPLACE_INT(821F7648, player_mapping_forget_player, {
    const uint32_t player = ctx.r3.u32;
    GuestFrame frame(ctx, base, 80);
    uint32_t answer = player;
    // One bit for each part of the screen
    if (Load8(uint32_t(uint16_t(player)) + TlsSlot(ctx, tls::kPlayerMappingGlobals) + 216) != 0)
    {
        uint32_t screenPart = kNone;
        uint32_t mapping = TlsSlot(ctx, tls::kPlayerMappingGlobals);
        while (true)
        {
            // Go through these parts
            if (player != kNone)
            {
                const uint32_t nextPart = Call(ctx, base, player_next_user_get, player, screenPart);
                screenPart = nextPart;
                answer = nextPart;
            }
            if (screenPart == kNone)
                break;
            const uint32_t placeInList = screenPart + 46;
            const uint32_t playerOf = placeInList << 2;
            const uint32_t shown = Load32(playerOf + mapping);
            if (shown == kNone)
                continue;
            const uint32_t done = Call(ctx, base, local_player_set_unit, screenPart, kNone);
            // Take it out of both lists. One less
            const uint32_t playerEntry = uint32_t(uint16_t(shown)) + TlsSlot(ctx, tls::kPlayerMappingGlobals);
            Store8(playerEntry + 216, uint32_t(Load8(playerEntry + 216)) & ~ShiftBit(screenPart));
            Store32(playerOf + TlsSlot(ctx, tls::kPlayerMappingGlobals), kNone);
            Store16(TlsSlot(ctx, tls::kPlayerMappingGlobals) + 180, uint32_t(Load16(TlsSlot(ctx, tls::kPlayerMappingGlobals) + 180)) - 1);
            answer = done;
            mapping = TlsSlot(ctx, tls::kPlayerMappingGlobals);
        }
    }
    return answer;
})

// Takes a piece of the game state for the players' places.
//   In:  r3 owner: gets which piece, and which thread took it
//        r4 name: the name of the piece
//        r5 a second name
//        r6 bytes: how many bytes
//   Out: r3 = where this thread sees it
H3_REPLACE_INT(821F7890, player_mapping_take_state, {
    constexpr uint32_t kGameStateSetPlayerMappingGlobals = 0x821F71C8;
    const uint32_t owner = ctx.r3.u32, name = ctx.r4.u32, secondName = ctx.r5.u32, bytes = ctx.r6.u32;
    GuestFrame frame(ctx, base, 32);
    return TakeStatePiece(ctx, base, kGameBlock, owner, name, secondName, bytes, tls::kPlayerMappingGlobals, kGameStateSetPlayerMappingGlobals);
})

// The same without a second name.
//   In:  r3 out: gets which piece, and which thread took it
//        r4 size: how many bytes
//        r5 name: the name of the piece
//   Out: r3 = where this thread sees it
H3_REPLACE_INT(821F7930, player_mapping_take_state_plain, {
    constexpr uint32_t kPlace = 0x820009C0;
    const uint32_t out = ctx.r3.u32, size = ctx.r4.u32, name = ctx.r5.u32;
    return Call(ctx, base, player_mapping_take_state, out, name, kPlace, size);
})

// Gives the piece of the game state for the players' places back.
//   In:  r3 taken: what the function above wrote
//   Out: r3 = what the last function leaves
H3_REPLACE_INT(821F7948, player_mapping_give_state_back, {
    const uint32_t taken = ctx.r3.u32;
    const uint32_t piece = Load32(taken + 4);
    Store32(tls::kPlayerMappingGlobals + Load32(ctx.r13.u32), 0);
    return Call(ctx, base, shared_buffer_clear_part, 3u, piece);
})

// Makes the table for the sounds in memory, and clears its counters.
//   Out: r3 = 1 if it worked
// (name unconfirmed)
H3_REPLACE_INT(821F7AD8, sound_cache_make, {
    constexpr uint32_t kNoName = 0x820009C0, kTableName = 0x82001FA0;
    GuestFrame frame(ctx, base, 48);
    const uint32_t table = Call(ctx, base, sound_memory_make_table, kTableName, 64u, 28u);
    Store32(kSoundImpulses, table);
    // 28 bytes for the state of the memory for sounds: {.., +2 bits, +3 (byte) it is ready, +4 .., +8 a number, +12 four counters}
    const uint32_t cache = Call(ctx, base, sound_memory_take, kNoName, 0u, 28u);
    Store32(kSoundCache, cache);
    if (table == 0)
        return 0;
    uint32_t tableNow = table;
    uint32_t cacheNow = cache;
    // Not enough memory leaves one of them 0
    if (cache != 0)
    {
        Store8(table + 41, 1);
        Call(ctx, base, piece_store_reset, table);
        const uint32_t globals = Load32(kSoundSystem);
        const uint32_t options = Load8(globals + 160);
        // A number mixed from three clocks, so it is never the same twice
        const uint32_t stamp = Call(ctx, base, random_seed_make);
        const uint32_t cacheToo = Load32(kSoundCache);
        const uint32_t flags = Load8(cacheToo + 2);
        Store32(cacheToo + 4, kNone);
        Store8(cacheToo + 3, 1);
        Store32(cacheToo + 8, stamp);
        Store8(cacheToo + 2, (flags & 0xFFFFFFFD) | ((~options << 1) & 2));
        Store32(cacheToo + 12, 0);
        Store32(cacheToo + 16, 0);
        Store32(cacheToo + 20, 0);
        Store32(cacheToo + 24, 0);
        tableNow = Load32(kSoundImpulses);
        cacheNow = cacheToo;
    }
    if (tableNow != 0 && cacheNow != 0)
        return 1;
    return 0;
})

// Does nothing.
H3_REPLACE_INT(821F7C1C, sound_do_nothing_1, {
    return ctx.r3.u32;
})

// Tells whether two points are nearly the same.
//   In:  r3 point1: the one point
//        r4 point2: the other
//   Out: r3 = 1 or 0
H3_REPLACE_INT(821F9290, points_are_near, {
    constexpr uint32_t kPlace = 0x8202490C;
    const uint32_t point1 = ctx.r3.u32, point2 = ctx.r4.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    const double nearly = Real(kPlace);
    return !(std::fabs(Single(Real(point1) - Real(point2))) < nearly) || !(std::fabs(Single(Real(point1 + 4) - Real(point2 + 4))) < nearly)
        || !(std::fabs(Single(Real(point1 + 8) - Real(point2 + 8))) < nearly) ? 0 : 1;
})

// Sets the strength of an effect that changes all sounds, by its name.
//   In:  r3 name: the name of the effect
//        f1 strength: how strong it is
//   Out: r3 = the effect, or kNone
// (name unconfirmed)
H3_REPLACE_INT(821F9E68, sound_global_effect_set, {
    const double strength = ctx.f1.f64;
    const uint32_t name = ctx.r3.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 48);
    Store32(frame.Address(0), 0);
    // Is there such an effect in the level or in the settings of the game?
    const uint32_t isKnown = Call(ctx, base, sound_get_reference_block, kNone, name, frame.Address(0));
    if (!True(isKnown))
        return kNone;
    const uint32_t effect = Call(ctx, base, sound_instance_new, Load32(frame.Address(0)));
    if (effect == kNone)
        return effect;
    const uint32_t effects = Load32(Load32(kPendingSounds) + 68);
    const uint32_t effectOffset = uint32_t(uint16_t(effect)) * 20;
    // An entry of the list, 20 bytes: {.., +3 (byte) .., +6 .., +12 how strong, ..}
    const uint32_t effectAt = effects + effectOffset;
    Store8(effectAt + 3, 0);
    StoreFloat(Load32(Load32(kPendingSounds) + 68) + effectOffset + 12, strength);
    Store16(effectAt + 6, 8);
    Call(ctx, base, sound_group_play_event, effect, 0u);
    return effect;
})

// Does nothing.
H3_REPLACE_INT(821FA650, sound_do_nothing_2, {
    return ctx.r3.u32;
})

// Does nothing.
H3_REPLACE_INT(821FA678, sound_do_nothing_3, {
    return ctx.r3.u32;
})

// Does nothing.
H3_REPLACE_INT(821FA6AC, sound_do_nothing_4, {
    return ctx.r3.u32;
})

// Starts a place that sounds come from anew.
//   In:  r3 first: handed on
//        r4 source: which one
//   Out: r3 = what the called function leaves
// (name unconfirmed)
H3_REPLACE_INT(821FA770, sound_source_begin_again, {
    const uint32_t first = ctx.r3.u32, source = ctx.r4.u32;
    GuestFrame frame(ctx, base, 16);
    const uint32_t done = Call(ctx, base, group_sound_stop, first, source, 1u);
    const uint32_t sources = Load32(Load32(kPlayedSounds) + 68);
    const uint32_t sourceOffset = uint32_t(uint16_t(source)) * 192;
    const uint32_t sourceAt = sourceOffset + sources;
    // It takes over the group that was waiting for it (+144), and has no group of its own now (+140)
    Store32(sourceAt + 20, Load32(sourceAt + 144));
    Store32(sourceAt + 140, 0);
    Store32(sourceAt + 144, 0);
    return done;
})

// Takes the place for the settings of the kinds of sounds in the game state.
//   Out: r3 = the address of them
H3_REPLACE_INT(821FAF90, sound_classes_initialize, {
    constexpr uint32_t kClassesName = 0x820020D4, kClassesPart = 0x827613E0;
    GuestFrame frame(ctx, base, 16);
    const uint32_t classes = Call(ctx, base, sound_classes_take_state, kClassesPart, kClassesName, 0u, 3672u);
    Store32(tls::kSoundClasses + Load32(ctx.r13.u32), classes);
    Call(ctx, base, memory_fill, classes, 0u, 3672u);
    return classes;
})

// Notes that the settings of the kinds of sounds don't belong to a level any more.
H3_REPLACE_INT(821FB050, sound_classes_dispose_from_old_map, {
    Store8(kSoundFadeWaits, 0);
    return ctx.r3.u32;
})

// Forgets where the settings of the kinds of sounds are.
H3_REPLACE_INT(821FB060, sound_classes_dispose, {
    Store32(tls::kSoundClasses + Load32(ctx.r13.u32), 0);
    return ctx.r3.u32;
})

// Takes a piece of the game state for the settings of the kinds of sounds.
//   In:  r3 owner: gets which piece, and which thread took it
//        r4 name: the name of the piece
//        r5 a second name
//        r6 bytes: how many bytes
//   Out: r3 = where this thread sees it
H3_REPLACE_INT(821FB2F8, sound_classes_take_state, {
    constexpr uint32_t kGameStateSetSoundClasses = 0x821FAE40;
    const uint32_t owner = ctx.r3.u32, name = ctx.r4.u32, secondName = ctx.r5.u32, bytes = ctx.r6.u32;
    GuestFrame frame(ctx, base, 32);
    return TakeStatePiece(ctx, base, kSharedBlock, owner, name, secondName, bytes, tls::kSoundClasses, kGameStateSetSoundClasses);
})

// The same without a second name.
//   In:  r3 out: gets which piece, and which thread took it
//        r4 size: how many bytes
//        r5 name: the name of the piece
//   Out: r3 = where this thread sees it
H3_REPLACE_INT(821FB398, sound_classes_take_state_plain, {
    constexpr uint32_t kPlace = 0x820009C0;
    const uint32_t out = ctx.r3.u32, size = ctx.r4.u32, name = ctx.r5.u32;
    return Call(ctx, base, sound_classes_take_state, out, name, kPlace, size);
})

// Gives the piece of the game state for the kinds of sounds back.
//   In:  r3 taken: what the function above wrote
//   Out: r3 = what the last function leaves
H3_REPLACE_INT(821FB3B0, sound_classes_give_state_back, {
    const uint32_t taken = ctx.r3.u32;
    const uint32_t piece = Load32(taken + 4);
    Store32(tls::kSoundClasses + Load32(ctx.r13.u32), 0);
    return Call(ctx, base, shared_buffer_clear_part, 1u, piece);
})

// Forgets where the state of the game's sound is.
H3_REPLACE_INT(821FC000, game_sound_dispose, {
    if (TlsSlot(ctx, tls::kLoopingSounds) == 0)
        return ctx.r3.u32;
    Store32(tls::kLoopingSounds + Load32(ctx.r13.u32), 0);
    return ctx.r3.u32;
})

// Sets the surroundings of the sound back when another part of the level is used: no echo, and nothing is heard through walls yet.
//   In:  r3 first: given back
//   Out: r3 = what the last function leaves
// (name unconfirmed)
H3_REPLACE_INT(821FC1E8, game_sound_initialize_for_new_structure_bsp, {
    const uint32_t first = ctx.r3.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 48);
    if (TlsSlot(ctx, tls::kGameSound) == 0)
        return first;
    const double zero = Real(kZero);
    ctx.f1.f64 = zero;
    // No time has passed: the new surroundings count at once
    const uint32_t environment = Call(ctx, base, sounds_update_surroundings);
    ctx.f1.f64 = zero;
    ctx.f2.f64 = zero;
    ctx.f3.f64 = Real(kOne);
    const uint32_t nothingHeard = Call(ctx, base, real_quantize, environment, 0u, 0u, 16u, 0u, 0u);
    // A number between 0 and 1, packed in 16 bits, for each of 128 places: all 0
    uint32_t placesLeft = 128;
    uint32_t placeAt = TlsSlot(ctx, tls::kGameSound) + 56;
    do
    {
        Store16(placeAt, uint32_t(uint16_t(nothingHeard)));
        placesLeft = placesLeft - 1;
        placeAt = placeAt + 2;
    } while (placesLeft != 0);
    return nothingHeard;
})

// Goes through all places that sounds come from, and stops those that nothing needs any more.
// (name unconfirmed)
H3_REPLACE_INT(821FC558, sound_sources_stop_unneeded, {
    GuestFrame frame(ctx, base, 32);
    const uint32_t isRunning = Call(ctx, base, game_engine_is_running);
    // Only in a multiplayer game, and when there is sound
    if (!True(isRunning))
        return isRunning;
    if (Load8(Load32(kSoundSystem) + 152) == 0)
        return isRunning;
    Call(ctx, base, pending_sounds_release_all);
    const uint32_t first = Call(ctx, base, data_next_handle, Load32(kPlayedSounds), kNone);
    if (first == kNone)
        return first;
    uint32_t source = first;
    do
    {
        const uint32_t sources = Load32(kPlayedSounds);
        uint32_t sourcesNow = sources;
        // It isn't marked as needed: stop it
        if (Load8(uint32_t(uint16_t(source)) * 192 + Load32(sources + 68) + 2) == 0)
        {
            Call(ctx, base, sound_stop, source, 10u);
            sourcesNow = Load32(kPlayedSounds);
        }
        // (The next entry that is in use: its handle has the mark of the entry in the upper half)
        const uint32_t next = Call(ctx, base, data_next_index, sourcesNow, uint32_t(uint16_t(source + 1)));
        source = next != kNone ? std::rotl(uint32_t(Load16(Load32(sourcesNow + 36) * next + Load32(sourcesNow + 68))), 16) | next : kNone;
    } while (source != kNone);
    return ctx.r3.u32;
})
