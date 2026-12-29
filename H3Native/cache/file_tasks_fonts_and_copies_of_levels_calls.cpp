// The tasks that read, write, copy and delete files in the background, the letters that are kept in memory, and the copies of levels on
// the hard disk.
//
// They call other functions of the game or change its memory, in the same order as the original.
// H3Native/README.md explains how to read these functions; names are guesses.

#include "cseries/atomics.h"
#include "cseries/whole_numbers.h"
#include "game/game_state_layout.h"
#include "objects/call_helpers.h"
#include "replace.h"
#include "types/variables_levels.h"
#include "types/variables_menus.h"
#include "types/variables_program.h"

#include <bit>
#include <cmath>
#include <cstdint>

H3_GAME_FUNCTION(82081FF0, csstrstr);
H3_GAME_FUNCTION(820846A8, lock_take);
H3_GAME_FUNCTION(82084740, data_iterator_next);
H3_GAME_FUNCTION(82085528, datum_delete);
H3_GAME_FUNCTION(82101C28, file_read);
H3_GAME_FUNCTION(82101E00, get_last_error_thunk);
H3_GAME_FUNCTION(821858B8, text_print_limited);
H3_GAME_FUNCTION(821878D0, set_last_error_thunk);
H3_GAME_FUNCTION(82189960, font_lock_holder_create);
H3_GAME_FUNCTION(8218EA38, font_lock_release);
H3_GAME_FUNCTION(821985D8, path_is_on_utility_drive);
H3_GAME_FUNCTION(8219C848, sound_memory_take);
H3_GAME_FUNCTION(8219EFC0, wait_until_done);
H3_GAME_FUNCTION(8219F3B0, shared_state_begin_reading);
H3_GAME_FUNCTION(8219F408, stored_settings_release);
H3_GAME_FUNCTION(821A0E60, cache_file_header_verify);
H3_GAME_FUNCTION(821AD6D0, file_delete);
H3_GAME_FUNCTION(821AEC40, file_reference_make);
H3_GAME_FUNCTION(821BF5E8, language_from_console);
H3_GAME_FUNCTION(821EC288, data_dispose);
H3_GAME_FUNCTION(821ED188, file_reserve_space);
H3_GAME_FUNCTION(821ED280, file_work_describe);
H3_GAME_FUNCTION(821ED928, file_size_start);
H3_GAME_FUNCTION(821EEF30, file_open_task);
H3_GAME_FUNCTION(821F1260, font_load_wanted_letters);
H3_GAME_FUNCTION(821F15C0, font_cache_make_tables);
H3_GAME_FUNCTION(821F18C8, font_letter_forget);
H3_GAME_FUNCTION(821F1F00, font_files_close);
H3_GAME_FUNCTION(821F35F8, map_file_open);
H3_GAME_FUNCTION(821F38B8, level_copies_delete);
H3_GAME_FUNCTION(821F3A00, level_copies_check_language);
H3_GAME_FUNCTION(821F3B00, level_copies_check_version);
H3_GAME_FUNCTION(821F3BF8, level_copy_open_files);
H3_GAME_FUNCTION(821F3DF8, level_copies_open_all);
H3_GAME_FUNCTION(821F5530, level_copy_read_header);
H3_GAME_FUNCTION(821F5970, map_copy_close);
H3_GAME_FUNCTION(821F5AA0, level_copy_get_room);
H3_GAME_FUNCTION(821F5AF0, level_copy_get_path);
H3_GAME_FUNCTION(821F5BC0, map_copy_read_header);
H3_GAME_FUNCTION(821F5CA8, map_name_make_path);
H3_GAME_FUNCTION(8221A688, checked_file_open);
H3_GAME_FUNCTION(822865E0, resource_cache_new);
H3_GAME_FUNCTION(822867B8, resource_cache_store_dispose);
H3_GAME_FUNCTION(82286E08, cache_delete_entry);
H3_GAME_FUNCTION(82454C38, letters_forget_all);
H3_GAME_FUNCTION(82581930, XFlushUtilityDrive);
H3_GAME_FUNCTION(82582338, CreateFileA);
H3_GAME_FUNCTION(82582530, CloseHandle);
H3_GAME_FUNCTION(82589818, DeleteFileA);
H3_GAME_FUNCTION(8258CB80, RtlFreeHeap);
H3_GAME_FUNCTION(8258D720, library_global_get);
H3_GAME_FUNCTION(8258E090, memory_copy);
H3_GAME_FUNCTION(8258E5C0, memory_fill);  // memset
H3_GAME_FUNCTION(8259E508, SleepEx);
H3_GAME_FUNCTION(8259E720, SetFilePointer);
H3_GAME_FUNCTION(8259E890, GetFileSize);
H3_GAME_FUNCTION(8259E8F8, SetEndOfFile);
H3_GAME_FUNCTION(8259E9A0, WriteFile);
H3_GAME_FUNCTION(8259EB68, CompareFileTime);  // map_shared_files_match_helper
H3_GAME_FUNCTION(8259F080, XGetLanguage);
H3_GAME_FUNCTION(8259F830, ReadFileEx);
H3_GAME_FUNCTION(8259F8C0, FlushFileBuffers);

namespace
{
    using namespace h3::native::objects::call_helpers;
    using namespace h3::native::vars;
    namespace objects = h3::native::objects;
    namespace tls = h3::native::game::tls;  // the list of each thread: where the parts of the game's state are
    namespace ppc = h3::native::cseries::ppc;
    using namespace h3::native::cseries::atomics;
    using namespace h3::native::cseries::whole_numbers;
    using h3::native::Call;
    using h3::native::GuestFrame;
    using objects::Load32;
    using objects::Load8;
    using objects::ShiftBit;
    using objects::Single;
    using objects::TlsSlot;

    // Places in the game's memory
    constexpr uint32_t kLevelCopyThird = 0x829DB9B8;  // a third choice beside kLevelCopyInUse and kLevelCopyWanted

    // A task in the background reads or writes at most so many bytes in one step, so that others get their turn too
    constexpr uint32_t kStep = 0x20000;

    // Remembers why the last work with a file failed
    void NoteFileError(PPCContext& ctx, uint8_t* base)
    {
        Store32(kLastFileError, Call(ctx, base, get_last_error_thunk));
    }

    // Writes an answer to the place where another thread looks for it. place: 0 when nobody wants to know
    void Tell(uint8_t* base, uint32_t place, uint32_t answer)
    {
        if (place == 0)
            return;
        Barrier();
        Exchange(base, place, answer);
    }

    // Takes the lock of the letters, unless this thread has it already. isTaken: where to note (1 byte) whether it has to be given back
    void TakeLettersLock(PPCContext& ctx, uint8_t* base, uint32_t isTaken)
    {
        constexpr uint32_t kLettersLock = 37;
        Store8(isTaken, 0);
        if (TlsSlot(ctx, tls::kFontCache) != 0)
            return;
        Call(ctx, base, lock_take, kLettersLock);
        Store8(isTaken, 1);
        // From here on, this thread may see the letters
        Store32(tls::kFontCache + Load32(ctx.r13.u32), kLettersInPicture);
    }

    // While the program starts, and on the thread with number 3, the kept settings can't be read
    bool SettingsAreClosed(PPCContext& ctx) { return Load32(kThreadsRun) == 0 || TlsSlot(ctx, tls::kThreadIndex) == 3; }

    // The copies of levels on the hard disk. The first three are the files that all levels share: the main menu's, the one for multiplayer
    // and the one for the campaign
    constexpr uint32_t kCopyCount = 15, kSharedCount = 3, kCopySize = 0x3010;
    // In a copy: {the file, .., +8 the head of the level, .., +12300 the file once more}
    constexpr uint32_t kCopyHead = 8, kHeadSize = 0x3000, kCopyPlaceInList = 12296, kCopySecondFile = 12300;
    // In the head of a level: +28 the path, +360 which of the shared files it needs, one bit each, +364 when it was made, +372 when those
    // shared files were made, 8 bytes each, +816 a checksum
    constexpr uint32_t kHeadPath = 28, kHeadNeeds = 360, kHeadTime = 364, kHeadSharedTimes = 372, kHeadChecksum = 816, kChecksumSize = 60;

    // Are there no copies at all? Then the levels are read from the disc, or from the folder of the game
    bool HasNoCopies() { return Load8(kLevelsAreNotCopied) != 0 || (Load8(kRunsFromDisc) != 0 && Load8(kHasStorage) == 0); }

    // Is the copy of a shared file still the same as the file itself? Both must have the same checksum and the same time.
    //   head: the head of the copy; path, original and countAt: room for the path, for the head of the file, and for the number of bytes read
    bool IsLikeOriginal(PPCContext& ctx, uint8_t* base, uint32_t head, uint32_t path, uint32_t original, uint32_t countAt)
    {
        constexpr uint32_t kMayRead = 0x80000000, kMustExist = 3;
        // Empty the texts and the twelve numbers in the head, in case nothing can be read
        for (const uint32_t text : {kHeadPath, 284u, 396u, 432u, 712u})
            Store8(original + text, 0);
        for (uint32_t number = 752; number < 800; number += 4)
            Store32(original + number, 0);
        Store8(path, 0);
        Call(ctx, base, map_name_make_path, head + kHeadPath, path);
        const uint32_t file = Call(ctx, base, CreateFileA, path, kMayRead, 0u, 0u, kMustExist, 0u);
        if (file == kNone)
            return false;
        const bool isRight = Call(ctx, base, file_read, file, original, kHeadSize, countAt, 0u) != 0 && Load32(countAt) == kHeadSize &&
            True(Call(ctx, base, cache_file_header_verify, original));
        Call(ctx, base, CloseHandle, file);
        return isRight && CompareBytes(head + kHeadChecksum, original + kHeadChecksum, kChecksumSize) == 0 &&
            Call(ctx, base, CompareFileTime, original + kHeadTime, head + kHeadTime) == 0;
    }
}

// One step of the copying of a file: looks how long it is, then reads and writes in turns, a piece in each step.
//   In:  r3 copy: {stage, from, to, size, bytes read, bytes written, memory, its size, .., +36 where the caller looks}
//   Out: r3 = 1 when it is over
H3_REPLACE_INT(821EDAA0, file_copy_step, {
    const uint32_t copy = ctx.r3.u32;
    GuestFrame frame(ctx, base, 48);
    constexpr uint32_t kFrom = 4, kTo = 8, kSize = 12, kCame = 16, kWritten = 20, kMemory = 24, kRoom = 28, kIsOnDisk = 32, kWorked = 36;
    enum : uint32_t { kBegin, kGoToStart, kRead, kWrite, kAllDone };
    bool isOver = false, hasFailed = false;
    switch (Load32(copy))
    {
    // How long is the file? And go to its start
    case kBegin:
    {
        const uint32_t from = Load32(copy + kFrom);
        Store32(copy, kGoToStart);
        const uint32_t size = Call(ctx, base, GetFileSize, from, 0u), fromNow = Load32(copy + kFrom);
        Store32(copy + kSize, size);
        Store32(frame.Address(0), 0);
        hasFailed = Call(ctx, base, SetFilePointer, fromNow, 0u, frame.Address(0), 0u) != 0;
        break;
    }
    // The same with the file that is written
    case kGoToStart:
    {
        const uint32_t to = Load32(copy + kTo);
        Store32(frame.Address(0), 0);
        Store32(copy, kRead);
        hasFailed = Call(ctx, base, SetFilePointer, to, 0u, frame.Address(0), 0u) != 0;
        break;
    }
    // Read as much as there is memory for
    case kRead:
        hasFailed = Call(ctx, base, file_read, Load32(copy + kFrom), Load32(copy + kMemory), Load32(copy + kRoom), copy + kCame, 0u) == 0;
        Store32(copy, kWrite);
        break;
    case kWrite:
    {
        const uint32_t isWritten = Call(ctx, base, WriteFile, Load32(copy + kTo), Load32(copy + kMemory), Load32(copy + kCame), frame.Address(0), 0u);
        Store32(copy + kWritten, Load32(copy + kWritten) + Load32(frame.Address(0)));
        // A piece that didn't fill the memory was the last one
        Store32(copy, Load32(copy + kCame) < Load32(copy + kRoom) ? kAllDone : kRead);
        hasFailed = isWritten == 0;
        break;
    }
    default:
        isOver = true;
    }
    if (hasFailed)
    {
        Call(ctx, base, get_last_error_thunk);
        Tell(base, Load32(copy + kWorked), 0);
        isOver = true;
    }
    if (!isOver)
        return 0;
    // Close both files and tell the caller
    Call(ctx, base, CloseHandle, Load32(copy + kFrom));
    Call(ctx, base, CloseHandle, Load32(copy + kTo));
    if (Load8(copy + kIsOnDisk) != 0 && Load8(kHasStorage) != 0)
        Call(ctx, base, XFlushUtilityDrive);
    Tell(base, Load32(copy + kWorked), hasFailed ? 0 : 1);
    return 1;
})

// Sets the numbers of a reader of files back, so that it can begin with another file. Such a reader has some pieces of memory that are
// filled in the background.
//   In:  r3 the reader
H3_REPLACE_INT(821EEB60, stream_clear, {
    const uint32_t reader = ctx.r3.u32;
    constexpr uint32_t kPieces = 16, kPieceSize = 32;
    // No file, and nothing read yet
    Store8(reader + 135, 0);
    Store32(reader + 104, kNone);
    Store32(reader + 108, kNone);
    Store8(reader + 133, 0);
    for (uint32_t number = 116; number <= 128; number += 4)
        Store32(reader + number, 0);
    Store8(reader + 134, 0);
    Store32(reader + 112, kNone);
    // The pieces of memory: {.., +4 and +12 what is in it, +8 how much has come, +16 (bool) nobody fills it now}
    for (uint32_t i = 0; int32_t(i) < int32_t(Load32(reader)); ++i)
    {
        const uint32_t piece = reader + kPieces + i * kPieceSize;
        Tell(base, piece + 8, 0);
        Store32(piece + 12, 0);
        Store32(piece + 4, 0);
        Store32(piece, 0);
        Tell(base, piece + 16, 1);
    }
    return reader;
})

// A task for the background: reads bytes from a file, at most 128 KB in each step.
//   In:  r3 task: {file, to, size, position, where the caller looks for how many came, bytes done}
//   Out: r3 = 1 when it is over
H3_REPLACE_INT(821EF0F8, file_read_work, {
    const uint32_t task = ctx.r3.u32;
    GuestFrame frame(ctx, base, 48);
    constexpr uint32_t kTo = 4, kSize = 8, kPosition = 12, kCaller = 16, kDone = 20;
    const uint32_t left = Load32(task + kSize) - Load32(task + kDone), toDo = left <= kStep ? left : kStep;
    const uint32_t came = frame.Address(0), high = frame.Address(4);
    Store32(came, 0);
    Store32(high, 0);
    if (Call(ctx, base, SetFilePointer, Load32(task), Load32(task + kPosition), high, 0u) == kNone)
        NoteFileError(ctx, base);
    else
    {
        // Read a piece
        if (Call(ctx, base, file_read, Load32(task), Load32(task + kTo) + Load32(task + kDone), toDo, came, 0u) == 0)
            NoteFileError(ctx, base);
        const uint32_t done = Load32(task + kDone) + Load32(came);
        Store32(task + kDone, done);
        Store32(task + kPosition, Load32(task + kPosition) + Load32(came));
        // Tell the caller how far it is
        Tell(base, Load32(task + kCaller), done);
    }
    // Go on, unless all is there or less came than was asked for
    return Load32(task + kSize) != Load32(task + kDone) && Load32(came) >= toDo ? 0 : 1;
})

// The same without waiting for the drive: a step only starts the reading of a piece, and a later one looks whether it has come.
//   In:  r3 task: {file, to, size, position, .., +44 whether the piece has come, +48 error, +52 how many bytes, +56 how many were
//          wanted, +60 whether a piece is being read}
//   Out: r3 = 1 when it is over
H3_REPLACE_INT(821EF200, file_read_without_waiting_work, {
    const uint32_t task = ctx.r3.u32;
    GuestFrame frame(ctx, base, 32);
    constexpr uint32_t kFileReadDone = 0x822865A8;  // the function that the console calls when a piece has come
    constexpr uint32_t kTo = 4, kSize = 8, kPosition = 12, kCaller = 16, kDone = 20, kConsoleWork = 24;
    constexpr uint32_t kHasCome = 44, kFault = 48, kCame = 52, kWanted = 56, kIsReading = 60;
    const uint32_t done = Load32(task + kDone), to = Load32(task + kTo);
    // No piece is on its way: ask for the next one
    if (Load8(task + kIsReading) == 0)
    {
        const uint32_t left = Load32(task + kSize) - done, piece = left > kStep ? kStep : left, hasCome = task + kHasCome;
        // What the console wants to know: {.., +8 the position (its upper half behind it), +16 a value for the function}
        Store32(task + kConsoleWork + 8, Load32(task + kPosition));
        Store32(task + kConsoleWork + 16, hasCome);
        Store32(task + kConsoleWork + 12, 0);
        Store32(task + kWanted, piece);
        Tell(base, hasCome, 0);
        if (Call(ctx, base, ReadFileEx, Load32(task), to + done, piece, task + kConsoleWork, kFileReadDone) == 0)
        {
            NoteFileError(ctx, base);
            return 1;
        }
        Store8(task + kIsReading, 1);
        return 0;
    }
    const uint32_t isHere = Load32(task + kHasCome);
    Barrier();
    // Give the system a chance to report it
    if (isHere == 0)
        Call(ctx, base, SleepEx, 0u, 1u);
    const uint32_t isHereNow = Load32(task + kHasCome);
    Barrier();
    if (isHereNow == 0)
        return 0;
    if (Load32(task + kFault) != 0)
        return 1;
    const uint32_t came = Load32(task + kCame), doneNow = came + Load32(task + kDone);
    Store32(task + kDone, doneNow);
    Store32(task + kPosition, came + Load32(task + kPosition));
    Tell(base, Load32(task + kCaller), doneNow);
    // Over when all is there, or when less came than was asked for
    if (Load32(task + kDone) == Load32(task + kSize) || Load32(task + kWanted) != Load32(task + kCame))
        return 1;
    Store8(task + kIsReading, 0);
    return 0;
})

// A task for the background: writes bytes into a file, at most 128 KB in each step.
//   In:  r3 task: {file, from, size, position, where the caller looks for how many were written, bytes done, marks: +1 empty the drive's
//          memory at the end}
//   Out: r3 = 1 when it is over
H3_REPLACE_INT(821EF398, file_write_work, {
    const uint32_t task = ctx.r3.u32;
    GuestFrame frame(ctx, base, 48);
    constexpr uint32_t kFrom = 4, kSize = 8, kPosition = 12, kCaller = 16, kDone = 20, kMarks = 24, kEmptiesMemory = 1;
    const uint32_t written = frame.Address(0), high = frame.Address(4);
    // What waits in the drive's memory has to be on the disk at the end, if the caller wants that
    const auto Finish = [&] {
        if ((Load32(task + kMarks) & kEmptiesMemory) != 0)
            Call(ctx, base, FlushFileBuffers, Load32(task));
        return 1u;
    };
    Store32(written, kNone);
    Store32(high, 0);
    if (Call(ctx, base, SetFilePointer, Load32(task), Load32(task + kPosition), high, 0u) == kNone)
    {
        NoteFileError(ctx, base);
        return Finish();
    }
    // Write a piece
    const uint32_t done = Load32(task + kDone), left = Load32(task + kSize) - done, toDo = left <= kStep ? left : kStep;
    if (Call(ctx, base, WriteFile, Load32(task), Load32(task + kFrom) + done, toDo, written, 0u) == 0)
        NoteFileError(ctx, base);
    const uint32_t count = Load32(written), size = Load32(task + kSize), doneNow = count + Load32(task + kDone);
    Store32(task + kDone, doneNow);
    Store32(task + kPosition, count + Load32(task + kPosition));
    if (size != doneNow && count >= toDo)
        return 0;
    // The caller hears of it only at the end
    Tell(base, Load32(task + kCaller), doneNow);
    return Finish();
})

// A task for the background: copies bytes from one file to another; it reads in one step and writes in the next one.
//   In:  r3 task: {from, to, position in both, memory, size, where the caller looks, bytes done, whether to write next}
//   Out: r3 = 1 when it is over
H3_REPLACE_INT(821EF4C0, file_copy_work, {
    const uint32_t task = ctx.r3.u32;
    GuestFrame frame(ctx, base, 64);
    constexpr uint32_t kTo = 4, kReadAt = 8, kWriteAt = 12, kMemory = 16, kSize = 20, kCaller = 24, kDone = 28, kWritesNow = 32;
    const uint32_t left = Load32(task + kSize) - Load32(task + kDone), toDo = left <= kStep ? left : kStep;
    const uint32_t countAt = frame.Address(0), high = frame.Address(4);
    const uint32_t writesNow = Load32(task + kWritesNow);
    Store32(countAt, 0);
    // (the upper half of the position is always 0: no file of the game is longer than 4 GB)
    Store32(high, 0);
    // Reading and writing go the same way: go to the position, do it, and count only what worked
    uint32_t count = 0;
    if (Call(ctx, base, SetFilePointer, Load32(writesNow != 0 ? task + kTo : task), Load32(task + (writesNow != 0 ? kWriteAt : kReadAt)), high,
        0u) == kNone)
        NoteFileError(ctx, base);
    else
    {
        const uint32_t memory = Load32(task + kMemory) + Load32(task + kDone);
        const uint32_t worked = writesNow != 0 ? Call(ctx, base, WriteFile, Load32(task + kTo), memory, toDo, countAt, 0u)
                                   : Call(ctx, base, file_read, Load32(task), memory, toDo, countAt, 0u);
        // The error is noted even if only a part came
        if (worked == 0 || Load32(countAt) != toDo)
            NoteFileError(ctx, base);
        count = worked != 0 ? Load32(countAt) : 0;
        if (writesNow != 0)
        {
            Store32(task + kDone, Load32(task + kDone) + count);
            Store32(task + kWriteAt, Load32(task + kWriteAt) + count);
        }
        else
            Store32(task + kReadAt, Load32(task + kReadAt) + count);
    }
    // The next step does the other half
    Store32(task + kWritesNow, writesNow != 0 ? 0 : 1);
    const bool isAllWritten = writesNow != 0 && Load32(task + kSize) == Load32(task + kDone);
    Tell(base, Load32(task + kCaller), Load32(task + kDone));
    return isAllWritten || count < toDo ? 1 : 0;
})

// A task for the background: makes a file exactly as long as it has to be.
//   In:  r3 task: {file, length, where the caller looks}
//   Out: r3 = 1
H3_REPLACE_INT(821EF6C8, file_set_size_work, {
    const uint32_t task = ctx.r3.u32;
    GuestFrame frame(ctx, base, 48);
    // Go to the place where the file shall end, and cut it off there
    uint32_t isSet = 0;
    const uint32_t size = Load32(task + 4), file = Load32(task);
    Store32(frame.Address(0), 0);
    if (Call(ctx, base, SetFilePointer, file, size, frame.Address(0), 0u) != kNone)
        isSet = Call(ctx, base, SetEndOfFile, Load32(task));
    if (isSet == 0)
        NoteFileError(ctx, base);
    Tell(base, Load32(task + 8), isSet != 0 ? 1 : 0);
    return 1;
})

// A task for the background: deletes a file.
//   In:  r3 task: {path, +256 whether it is a folder, +260 where the caller looks}
//   Out: r3 = 1
H3_REPLACE_INT(821EF790, file_delete_work, {
    const uint32_t task = ctx.r3.u32;
    GuestFrame frame(ctx, base, 288);
    constexpr uint32_t kIsFolder = 256, kCaller = 260;
    const uint32_t file = frame.Address(0);
    Call(ctx, base, file_reference_make, file, task, uint32_t(Load8(task + kIsFolder)));
    // The task keeps only the path as a text; the console's functions need the game's own description of a file
    const uint32_t isDeleted = Call(ctx, base, file_delete, file);
    Tell(base, Load32(task + kCaller), True(isDeleted) ? 1 : 0);
    return 1;
})

// A task for the background: reads a whole file. The first step opens it, the second one looks how long it is, the third one reads.
//   In:  r3 task: {path, +256 to, +260 room, +264 gets the size, +268 where the caller looks, +272 the file, +276 its size}
//   Out: r3 = 1 when it is over
H3_REPLACE_INT(821EF810, file_read_whole_work, {
    const uint32_t task = ctx.r3.u32;
    GuestFrame frame(ctx, base, 48);
    constexpr uint32_t kTo = 256, kRoom = 260, kSizeOut = 264, kCaller = 268, kFile = 272, kSize = 276;
    constexpr uint32_t kMayRead = 0x80000000, kOthersMayRead = 1, kMustExist = 3, kUsual = 128;
    const uint32_t file = Load32(task + kFile), size = Load32(task + kSize);
    bool isGood = false, isLast = false;
    if (file == kNone)
    {
        // First step: open it
        const uint32_t opened = Call(ctx, base, CreateFileA, task, kMayRead, kOthersMayRead, 0u, kMustExist, kUsual);
        Store32(task + kFile, opened);
        isGood = opened != 0 && opened != kNone;
    }
    else if (size == kNone)
    {
        // Second step: how large is it?
        const uint32_t sizeNow = Call(ctx, base, GetFileSize, file, 0u);
        Store32(task + kSize, sizeNow);
        isGood = sizeNow != kNone;
        if (const uint32_t sizeOut = Load32(task + kSizeOut); isGood && sizeOut != 0)
            Store32(sizeOut, sizeNow);
    }
    else
    {
        // Third step: read it, as much as there is room for
        const uint32_t room = Load32(task + kRoom), toRead = size <= room ? size : room;
        if (Call(ctx, base, file_read, file, Load32(task + kTo), toRead, frame.Address(0), 0u) == 0)
            NoteFileError(ctx, base);
        else
            isGood = Load32(frame.Address(0)) == toRead;
        isLast = true;
    }
    if (isGood && !isLast)
        return 0;
    // Over: close it and tell the caller
    if (Load32(task + kFile) != kNone)
        Call(ctx, base, CloseHandle, Load32(task + kFile));
    Tell(base, Load32(task + kCaller), isGood ? 1 : 0);
    return 1;
})

// A task for the background: writes a whole file. The console can only write whole pieces of 4096 bytes, so the last one is filled up
// with zeros.
//   In:  r3 task: {path, +256 from, +260 size, +264 whether there is room for a whole last piece, +268 where the caller looks, +272 the
//          file}
//   Out: r3 = 1 when it is over
H3_REPLACE_INT(821EF998, file_write_whole_work, {
    const uint32_t task = ctx.r3.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 4144);
    constexpr uint32_t kFrom = 256, kSize = 260, kMayBeExact = 264, kCaller = 268, kFile = 272, kPieceSize = 4096;
    constexpr uint32_t kMayWrite = 0x40000000, kMakeNew = 2, kUsual = 128;
    const uint32_t written = frame.Address(0), lastPiece = frame.Address(16);
    const auto Writes = [&](uint32_t from, uint32_t count) {
        return Call(ctx, base, WriteFile, Load32(task + kFile), from, count, written, 0u) != 0 && Load32(written) == count;
    };
    bool isGood = true, isLast = false;
    if (Load32(task + kFile) == kNone)
    {
        // First step: make the file
        const uint32_t opened = Call(ctx, base, CreateFileA, task, kMayWrite, 0u, 0u, kMakeNew, kUsual);
        Store32(task + kFile, opened);
        isGood = opened != kNone;
    }
    else
    {
        // Second step: write it. First the whole pieces, then the last one with zeros behind it.
        // (If the whole pieces can't be written, the original still says that it worked)
        const uint32_t size = Load32(task + kSize), whole = size & ~(kPieceSize - 1), from = Load32(task + kFrom);
        if (size != 0 && whole == size && Load32(task + kMayBeExact) != 0)
            isGood = Writes(from, size);
        else if (size != 0 && (whole == 0 || Writes(from, whole)))
        {
            const uint32_t rest = Load32(task + kSize) - whole;
            Call(ctx, base, memory_copy, lastPiece, Load32(task + kFrom) + whole, rest);
            Call(ctx, base, memory_fill, lastPiece + rest, 0u, kPieceSize - rest);
            isGood = Writes(lastPiece, kPieceSize);
        }
        isLast = true;
    }
    if (isGood && !isLast)
        return 0;
    // Over: close it and tell the caller
    if (Load32(task + kFile) != kNone)
    {
        Call(ctx, base, CloseHandle, Load32(task + kFile));
        if (True(Call(ctx, base, path_is_on_utility_drive, task)) && Load8(kHasStorage) != 0)
            Call(ctx, base, XFlushUtilityDrive);
    }
    Tell(base, Load32(task + kCaller), isGood ? 1 : 0);
    return 1;
})

// Begins to show how far the loading of a level is. For each level it is known how many bytes each stage of the loading reads, from disc
// and from the hard disk.
//   In:  r3 level: the name of the level
//   Out: r3 = what the last function leaves
H3_REPLACE_INT(821F06C0, loading_progress_begin, {
    const uint32_t level = ctx.r3.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 240);
    // How many bytes the second stage reads, and the third one without and with a hard disk
    struct LevelBytes
    {
        uint32_t name, second, third, thirdWithDisk;
    };
    constexpr LevelBytes kLevels[] = {
        {0x8203D3CC, 0x0EC0000, 0x150BD22, 0x3346EF4},  // "005_intro"
        {0x8203D3D8, 0x2650000, 0x0EFCE00, 0x418DB6D},  // "010_jungle"
        {0x8203D3E4, 0x2C60000, 0x1E28023, 0x46DA671},  // "020_base"
        {0x8203D3F0, 0x2D30000, 0x119DBE1, 0x25E8F9B},  // "030_outskirts"
        {0x8203D400, 0x3130000, 0x13E45B2, 0x2DCFD50},  // "040_voi"
        {0x8203D408, 0x2E50000, 0x14D678C, 0x2F78539},  // "050_floodvoi"
        {0x8203D418, 0x3430000, 0x19941A3, 0x33C655C},  // "070_waste"
        {0x8203D424, 0x3490000, 0x17D2AC3, 0x1C8117A},  // "100_citadel"
        {0x8203D430, 0x21C0000, 0x12C183F, 0x22DA39B},  // "110_hc"
        {0x8203D438, 0x2EB0000, 0x19E8C40, 0x3C77B7F},  // "120_halo"
        {0x8203D444, 0x0E60000, 0x127C005, 0x29EC507},  // "130_epilogue"
    };
    constexpr uint32_t kEntrySize = 16;
    // Nothing is known yet
    Store32(kLoadingProgress, level);
    Store8(kLoadingIsShown, 1);
    Store32(kLoadingStage, kNone);
    for (const uint32_t number : {kLoadingSizes, kLoadingSizeSecond, kLoadingSizeThird, kLoadingLeftFirst, kLoadingLeftSecond, kLoadingLeftThird})
        Store32(number, 0);
    StoreFloat(kLoadingDone, Real(kZero));
    if (level == 0)
        return 0;
    // The original puts this list together on its stack
    const uint32_t list = frame.Address(16);
    for (uint32_t i = 0; i < std::size(kLevels); ++i)
    {
        Store32(list + i * kEntrySize, kLevels[i].name);
        Store32(list + i * kEntrySize + 4, kLevels[i].second);
        Store32(list + i * kEntrySize + 8, kLevels[i].third);
        Store32(list + i * kEntrySize + 12, kLevels[i].thirdWithDisk);
    }
    for (uint32_t i = 0; i < std::size(kLevels); ++i)
    {
        const uint32_t entry = list + i * kEntrySize, found = Call(ctx, base, csstrstr, level, Load32(entry));
        if (found == 0)
            continue;
        // All of it is still to be read. The first stage tells by itself how much it reads
        const double second = Single(double(Load32(entry + 4)));
        const double third = Single(double(Load32(entry + (Load8(kHasStorage) + 2) * 4)));
        StoreFloat(kLoadingSizeSecond, second);
        StoreFloat(kLoadingLeftSecond, second);
        StoreFloat(kLoadingSizeThird, third);
        StoreFloat(kLoadingLeftThird, third);
        return found;
    }
    return 0;
})

// Notes how many bytes of the present stage of the loading are still to be read, and works out how much of the whole is done. The three
// stages aren't equally fast, so each one counts by the time that it usually takes.
//   In:  r3 bytes: how many are left in this stage
// (name unconfirmed)
H3_REPLACE_INT(821F0998, loading_progress_note, {
    const uint32_t bytes = ctx.r3.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 32);
    constexpr uint32_t kUsualSpeed = 0x82058730, kDiskSpeed = 0x820008EC, kShortest = 0x8202490C;  // 8 MB and 16 MB in a second; 0.0001
    constexpr uint32_t kStageCount = 3;
    // Only while the picture of loading is shown, and only in its three stages
    const uint32_t stage = Load32(kLoadingStage);
    if (Load8(kLoadingIsShown) == 0 || stage >= kStageCount)
        return bytes;
    // How fast each stage goes, without and with a hard disk. Without one, the first stage doesn't exist
    const double usual = Real(kUsualSpeed), fromDisk = Real(kDiskSpeed);
    const uint32_t speeds = frame.Address(0);
    StoreFloat(speeds + 4, usual);
    StoreFloat(speeds + 8, usual);
    StoreFloat(speeds + 16, usual);
    StoreFloat(speeds, Real(kZero));
    StoreFloat(speeds + 12, fromDisk);
    StoreFloat(speeds + 20, fromDisk);
    // More is left than was expected: the stage is larger
    const double left = Single(double(bytes)), expected = Real(kLoadingSizes + stage * 4);
    StoreFloat(kLoadingSizes + stage * 4, left > expected ? left : expected);
    const uint32_t column = speeds + Load8(kHasStorage) * 4;
    StoreFloat(kLoadingLeftFirst + stage * 4, left);
    // The time for a stage is its size through its speed
    const double one = Real(kOne);
    const double slow3 = Single(one / Real(column + 16)), slow2 = Single(one / Real(column + 8)), slow1 = Single(one / Real(column));
    const double time12 = Single(slow2 * Real(kLoadingSizeSecond) + Single(slow1 * Real(kLoadingSizes)));
    const double timeAll = Single(slow3 * Real(kLoadingSizeThird) + time12);
    if (!(timeAll > Real(kShortest)))
    {
        StoreFloat(kLoadingDone, Real(kZero));
        return bytes;
    }
    // How far is it? 1 minus the part of the time that is left
    const double left12 = Single(slow2 * Real(kLoadingLeftSecond) + Single(slow1 * Real(kLoadingLeftFirst)));
    const double timeLeft = Single(slow3 * Real(kLoadingLeftThird) + left12);
    StoreFloat(kLoadingDone, Single(one - Single(timeLeft / timeAll)));
    return bytes;
})

// Sorts a small list by its number, and entries with the same number by a mark: the entry that comes last is looked for and put at the
// end, then the same with the rest.
//   In:  r3 first: the first entry, 12 bytes each {(byte) the mark, .., +8 the number}
//        r4 last: the last one
//        r6 whether 4 bytes can be moved at once; the result is the same
// (name unconfirmed)
H3_REPLACE_INT(821F0DD8, slot_candidates_sort, {
    const uint32_t first = ctx.r3.u32, last = ctx.r4.u32;
    constexpr uint32_t kEntrySize = 12;
    // Does an entry belong behind another one? The higher number, or of equal ones the lower mark
    const auto IsBehind = [](uint32_t entry, uint32_t other) {
        const int32_t number = int32_t(Load32(entry + 8)), otherNumber = int32_t(Load32(other + 8));
        return number > otherNumber || (number == otherNumber && Load8(entry) < Load8(other));
    };
    for (uint32_t end = last; end > first; end -= kEntrySize)
    {
        // Which of those up to here belongs at the end?
        uint32_t lastOne = first;
        for (uint32_t entry = first + kEntrySize; entry <= end; entry += kEntrySize)
            if (IsBehind(entry, lastOne))
                lastOne = entry;
        // The two change places
        for (uint32_t i = 0; i < kEntrySize; i += 4)
        {
            const uint32_t kept = Load32(lastOne + i);
            Store32(lastOne + i, Load32(end + i));
            Store32(end + i, kept);
        }
    }
    return first;
})

// Makes the place in memory where the pictures of letters are kept that were used last: 80 KB for the small ones, and pages of the
// graphics memory for drawing.
//   Out: r3 = what the last function leaves
H3_REPLACE_INT(821F0EC0, font_cache_initialize, {
    GuestFrame frame(ctx, base, 80);
    constexpr uint32_t kNoName = 0x820009C0, kStoreName = 0x8203D480;  // "" and "font character data lruv"
    constexpr uint32_t kKeepsLetter = 0x821F16A0, kIsInUse = 0x821F16F0;  // two functions that say which letters must stay
    constexpr uint32_t kPages = 12, kMemory = 16, kMemorySize = 0x14000, kStoreSize = 0x2800, kPageBits = 3, kLetterCount = 800;
    const uint32_t lock = frame.Address(16);
    TakeLettersLock(ctx, base, lock);
    // The simple letters of the program need none of that
    if (Load8(kUsesEmergencyFont) == 0)
    {
        Call(ctx, base, font_cache_make_tables);
        const uint32_t letters = Call(ctx, base, sound_memory_take, kNoName, 0u, kMemorySize);
        Store32(TlsSlot(ctx, tls::kFontCache) + kMemory, letters);
        // The ninth and the tenth argument lie on the stack: whose memory, and which lock
        Store32(frame.Address(12), 37);
        Store32(frame.Address(4), kMainMemory);
        const uint32_t pages = Call(ctx, base, resource_cache_new, kStoreName, kStoreSize, kPageBits, kLetterCount, 0u, kKeepsLetter, kIsInUse, 0u);
        Store32(TlsSlot(ctx, tls::kFontCache) + kPages, pages);
        Store32(Load32(TlsSlot(ctx, tls::kFontCache) + kPages) + 52, 0);
    }
    Tell(base, kFontCacheIsReady, 1);
    return Call(ctx, base, font_lock_release, lock);
})

// Gives back the memory for the pictures of letters.
//   Out: r3 = what the last function leaves
H3_REPLACE_INT(821F0FD0, font_cache_dispose, {
    GuestFrame frame(ctx, base, 48);
    constexpr uint32_t kWanted = 4, kLetters = 8, kPages = 12, kMemory = 16;
    const auto Part = [&](uint32_t part) { return TlsSlot(ctx, tls::kFontCache) + part; };
    const uint32_t lock = frame.Address(0);
    TakeLettersLock(ctx, base, lock);
    // From now on nobody asks for letters any more
    Tell(base, kFontCacheIsReady, 0);
    if (const uint32_t pages = Load32(Part(kPages)); pages != 0)
    {
        Call(ctx, base, resource_cache_store_dispose, pages);
        Store32(Part(kPages), 0);
    }
    if (const uint32_t memory = Load32(Part(kMemory)); memory != 0)
    {
        Call(ctx, base, RtlFreeHeap, Call(ctx, base, library_global_get), 0u, memory);
        Store32(Part(kMemory), 0);
    }
    if (const uint32_t letters = Load32(Part(kLetters)); letters != 0)
    {
        // +52: who has given the memory for it
        CallMethod(ctx, base, Load32(letters + 52), 4, letters);
        Store32(Part(kLetters), 0);
    }
    // And the list of letters that are waited for
    if (const uint32_t wanted = Load32(Part(kWanted)); wanted != 0)
    {
        Call(ctx, base, data_dispose, wanted);
        Store32(Part(kWanted), 0);
    }
    return Call(ctx, base, font_lock_release, lock);
})

//   In:  nothing; r3 is given back when nothing was to be done
H3_REPLACE_INT(821F10E0, font_cache_clear, {
    const uint32_t none = ctx.r3.u32;
    GuestFrame frame(ctx, base, 80);
    constexpr uint32_t kLockIsOver = 0x820010B0;  // the functions of a lock that was given back
    constexpr uint32_t kWanted = 4, kPages = 12, kMemory = 16, kPageSize = 24;
    const auto Part = [&](uint32_t part) { return Load32(TlsSlot(ctx, tls::kFontCache) + part); };
    const uint32_t isReady = Load32(kFontCacheIsReady);
    Barrier();
    if (isReady == 0 || Load8(kUsesEmergencyFont) != 0)
        return none;
    // Only one thread at a time
    const uint32_t lock = frame.Address(0), found = frame.Address(16), search = frame.Address(20);
    Call(ctx, base, font_lock_holder_create, lock);
    // Forget all letters that are waited for. The search: {the table, the handle, the index}
    Store32(search + 8, kNone);
    Store32(search + 4, kNone);
    Store32(search, Part(kWanted));
    while (true)
    {
        const uint32_t letter = Call(ctx, base, data_iterator_next, search);
        Store32(found, letter);
        if (letter == 0)
            break;
        Call(ctx, base, datum_delete, Part(kWanted), Load32(search + 4));
    }
    // Finish the letters that are being read
    Call(ctx, base, font_load_wanted_letters);
    Call(ctx, base, font_load_wanted_letters);
    // Now the pages with letters. This search begins 4 bytes before the other one
    const uint32_t pageSearch = frame.Address(16);
    Store32(pageSearch + 8, kNone);
    Store32(pageSearch + 4, kNone);
    Store32(pageSearch, Load32(Part(kPages) + 112));
    Call(ctx, base, data_iterator_next, pageSearch);
    for (uint32_t page = Load32(pageSearch + 4); page != kNone; page = Load32(pageSearch + 4))
    {
        const uint32_t pages = Part(kPages), entry = Load32(Load32(pages + 112) + 68) + uint32_t(uint16_t(page)) * kPageSize;
        const uint32_t letter = ShiftLeft(Load32(entry + 8), Load32(pages + 60)) + Part(kMemory);
        // Letters that the last picture still uses have to stay
        if (int32_t(Part(0) - Load32(letter + 4)) > 1)
        {
            Call(ctx, base, font_letter_forget, lock, page);
            Call(ctx, base, cache_delete_entry, Part(kPages), page, 0u);
        }
        Call(ctx, base, data_iterator_next, pageSearch);
    }
    Call(ctx, base, font_files_close);
    Call(ctx, base, letters_forget_all);
    // Others may go on
    Store32(lock, kLockIsOver);
    return Call(ctx, base, font_lock_release, lock + 4);
})

// Clears the places for the 8 files with letters.
//   Out: r3 = what the last function leaves
H3_REPLACE_INT(821F1E08, font_files_initialize, {
    GuestFrame frame(ctx, base, 48);
    constexpr uint32_t kFileCount = 0x8296E7BC, kFiles = 0x8296E7C0, kMostFiles = 8, kFileSize = 0x8020;
    const uint32_t lock = frame.Address(0);
    TakeLettersLock(ctx, base, lock);
    Store32(kFileCount, 0);
    for (uint32_t i = 0; i < kMostFiles; ++i)
    {
        // {the file, .., +12, +16 the work that reads, +20 and +24 its answers, +28, its bytes}
        const uint32_t file = kFiles + i * kFileSize;
        Store32(file, kNone);
        Store32(file + 12, 0);
        Store32(file + 16, kNone);
        Tell(base, file + 20, 0);
        Tell(base, file + 24, 0);
        Store32(file + 28, 0);
    }
    // All pieces may be read again
    Tell(base, kFontBlocks, 1);
    return Call(ctx, base, font_lock_release, lock);
})

// Tests all numbers in the head of a font: heights and widths, the table that tells for each group of letters where it begins, the
// number of letters and the size of their pictures.
//   In:  r3 font: the head
//   Out: r3 = 1 or 0
H3_REPLACE_INT(821F28E8, font_header_is_valid, {
    const uint32_t font = ctx.r3.u32;
    constexpr uint32_t kVersion = 0xF0000005, kHeadSize = 348, kGroupCount = 256, kMostLetters = 65536;
    const auto IsIn = [](uint32_t number, int32_t least, int32_t most) { return int32_t(number) >= least && int32_t(number) <= most; };
    if (Load32(font) != kVersion)
        return 0;
    // How far the letters go up and down, and the free space between lines and before them
    const uint32_t up = SignedShort(font + 36), down = SignedShort(font + 38);
    if (!IsIn(up, 0, 64) || !IsIn(down, 0, 64) || int32_t(up + down) <= 0 || !IsIn(SignedShort(font + 40), 0, 64) ||
        !IsIn(SignedShort(font + 42), 0, 256))
        return 0;
    // The pairs of letters that stand closer together. For each first letter a byte tells where its pairs begin, each at or after the one before
    const uint32_t pairsAt = Load32(font + 44), pairCount = Load32(font + 48);
    if (pairsAt < kHeadSize || !IsIn(pairCount, 0, 255))
        return 0;
    uint32_t before = 0;
    for (uint32_t i = 0; i < kGroupCount; ++i)
    {
        const uint32_t begin = Load8(font + 52 + i);
        if (begin > pairCount || begin < before)
            return 0;
        before = begin;
    }
    // The table of the letters lies behind the pairs, 2 bytes each
    const uint32_t tableAt = Load32(font + 308), tableSize = Load32(font + 312), letterCount = Load32(font + 316);
    if (tableAt < pairsAt + pairCount * 2 || !IsIn(tableSize, 0, kMostLetters) || !IsIn(letterCount, 1, kMostLetters) ||
        int32_t(letterCount) > int32_t(tableSize))
        return 0;
    // The letter that is drawn when one is missing: where it is (21 bits, in steps of 8 bytes) and how large
    if (const uint32_t spare = Load32(font + 328); spare != kNone)
    {
        const uint32_t place = spare & 0x1FFFFF, size = spare >> 21;
        if (size < 1 || size > 1026 || int32_t(place + size) > int32_t(Load32(font + 324)) / 8)
            return 0;
    }
    // The largest picture of a letter, packed and unpacked, and all pictures together
    return IsIn(Load32(font + 332), 1, 0x2000) && IsIn(Load32(font + 336), 1, 0x8000) && IsIn(Load32(font + 340), 1, 0x8000000) ? 1 : 0;
})

// Tests the head of the file with all fonts: how many fonts it has, that they lie one behind the other inside the file, and which font
// is used for what.
//   In:  r3 header: the head
//   Out: r3 = 1 or 0
H3_REPLACE_INT(821F2D58, font_package_header_is_valid, {
    const uint32_t header = ctx.r3.u32;
    constexpr uint32_t kVersion = 0xC0000003, kHeadSize = 280, kFontHeadSize = 348, kEntrySize = 12, kUseCount = 16;
    // How many fonts, where they lie, and where the pieces with the letters are
    const uint32_t fontCount = Load32(header + 4), fontsAt = Load32(header + 264), fontsEnd = Load32(header + 268) + fontsAt;
    const uint32_t blocksAt = Load32(header + 272), blockCount = Load32(header + 276);
    if (Load32(header) != kVersion || int32_t(fontCount) < 2 || int32_t(fontCount) > 16 || fontsAt < kHeadSize
        || int32_t(fontsEnd) > int32_t(blocksAt) ||
        int32_t(blockCount) < 1 || int32_t(blockCount) > 65536)
        return 0;
    for (uint32_t i = 0; i < fontCount; ++i)
    {
        // {where the font's head is, how large, +8 (2 bytes) its first piece, +10 how many}
        const uint32_t font = header + 8 + i * kEntrySize, begin = Load32(font), size = Load32(font + 4);
        const int32_t firstBlock = int32_t(SignedShort(font + 8));
        if (size < kFontHeadSize || int32_t(begin) < int32_t(fontsAt) || int32_t(begin + size) > int32_t(fontsEnd) || firstBlock < 0 ||
            int32_t(SignedShort(font + 10)) + firstBlock > int32_t(blockCount))
            return 0;
        // It has to lie behind all fonts before it; one piece may belong to both
        for (uint32_t j = 0; j < i; ++j)
        {
            const uint32_t earlier = header + 8 + j * kEntrySize;
            if (int32_t(Load32(earlier) + Load32(earlier + 4)) > int32_t(begin) ||
                int32_t(SignedShort(earlier + 8) + SignedShort(earlier + 10) - 1) > firstBlock)
                return 0;
        }
    }
    // 16 uses, each with the number of a font or none
    for (uint32_t i = 0; i < kUseCount; ++i)
        if (const uint32_t font = Load32(header + 200 + i * 4); font != kNone && font >= fontCount)
            return 0;
    return 1;
})

// Prepares the copies of levels on the hard disk, which load faster than the disc: looks which ones are there from the last time and
// which are still good.
//   Out: r3 = what the last function leaves
H3_REPLACE_INT(821F33E8, level_copies_initialize, {
    GuestFrame frame(ctx, base, 32);
    constexpr uint32_t kCopiesSize = 0x2D940, kCopyingSize = 0x3358, kMayGoOn = 0x829DF228, kLastWork = 0x829DF22C;
    Store8(kLevelsAreNotCopied, Load8(kRunsFromDisc) == 0 || Load8(kHasStorage) == 0 ? 1 : 0);
    // Begin with everything 0
    Call(ctx, base, memory_fill, kLevelCopies, 0u, kCopiesSize);
    Call(ctx, base, memory_fill, kLevelCopying, 0u, kCopyingSize);
    Store32(kLevelCopyInUse, kNone);
    Store32(kLevelCopyWanted, kNone);
    Store32(kLevelCopyThird, kNone);
    Tell(base, kMayGoOn, 1);
    Store32(kLevelCopyTask, kNone);
    Store32(kLastWork, kNone);
    // Another language or another version of the game makes all copies useless
    Call(ctx, base, level_copies_check_language);
    Call(ctx, base, level_copies_check_version);
    const uint32_t hasAll = frame.Address(0);
    Store8(hasAll, 0);
    const uint32_t last = Call(ctx, base, level_copies_open_all, hasAll);
    // From now on the copies may be asked to give memory back
    Store32(kStoreUsers, kLevelCopyMemoryUser);
    return last;
})

// Tells whether a copy of a level is open and in use.
//   In:  r3 copy: the number of the copy
//   Out: r3 = 1 or 0
// (name unconfirmed)
H3_REPLACE_INT(821F3798, level_copy_is_open, {
    const uint32_t copy = ctx.r3.u32;
    if (copy == kNone)
        return 0;
    if (14 < copy)
        return 0;
    if (Load8(kLevelCopyPaths + copy * 0x3010) == 0)
        return 0;
    if (copy != Load32(kLevelCopyInUse) && copy != Load32(kLevelCopyWanted) && copy != 0 && copy != 1 && copy != 2)
        return 0;
    return 1;
})

// Deletes copies of levels from the hard disk, in both folders where they may lie.
//   In:  r3 first: the first number
//        r4 end: behind the last one
//   Out: r3 = what the last function leaves
H3_REPLACE_INT(821F38B8, level_copies_delete, {
    const uint32_t first = ctx.r3.u32, end = ctx.r4.u32;
    GuestFrame frame(ctx, base, 368);
    constexpr uint32_t kFirstFolder = 0x82021314, kSecondFolder = 0x82021334, kEnding = 0x8203AF20;  // "cache0:\", "cache1:\" and ".map"
    constexpr uint32_t kPath = 0x8203D548, kPathSize = 256;                                            // "%scache%03d%s"
    const uint32_t path = frame.Address(48);
    bool isAny = false;
    for (uint32_t copy = first; int32_t(copy) < int32_t(end); ++copy)
        for (const uint32_t folder : {kFirstFolder, kSecondFolder})
        {
            Call(ctx, base, text_print_limited, path, kPathSize, kPath, folder, copy, kEnding);
            if (Call(ctx, base, DeleteFileA, path) != 0)
                isAny = true;
        }
    // It is no problem that some weren't there
    Call(ctx, base, set_last_error_thunk, 0u);
    return isAny && Load8(kHasStorage) != 0 ? Call(ctx, base, XFlushUtilityDrive) : 0;
})

//   In:  nothing; r3 is given back when nothing was to be done
H3_REPLACE_INT(821F3A00, level_copies_check_language, {
    const uint32_t none = ctx.r3.u32;
    GuestFrame frame(ctx, base, 48);
    constexpr uint32_t kLanguage = 36, kMustBeWritten = 1;  // in the kept settings
    const uint32_t lock = frame.Address(0);
    uint32_t last = none;
    if (Load32(kConsoleLanguage) == kNone)
    {
        last = Call(ctx, base, language_from_console, Call(ctx, base, XGetLanguage));
        Store32(kConsoleLanguage, last);
    }
    const uint32_t language = Load32(kConsoleLanguage);
    uint32_t lastLanguage = kNone;
    if (!SettingsAreClosed(ctx))
    {
        Call(ctx, base, shared_state_begin_reading, lock);
        lastLanguage = Load32(TlsSlot(ctx, tls::kPreferences) + kLanguage);
        last = Call(ctx, base, stored_settings_release, lock);
    }
    // The texts and voices of a level belong to one language. Is it still the same?
    if (lastLanguage == language)
        return last;
    last = Call(ctx, base, level_copies_delete, 0u, kCopyCount);
    if (SettingsAreClosed(ctx))
        return last;
    // Remember the new one
    Call(ctx, base, shared_state_begin_reading, lock);
    Store32(TlsSlot(ctx, tls::kPreferences) + kLanguage, language);
    Store8(TlsSlot(ctx, tls::kPreferences) + kMustBeWritten, 1);
    return Call(ctx, base, stored_settings_release, lock);
})

// Deletes all copies of levels when they come from another version of the game (11855 is this one), and remembers the version.
//   Out: r3 = what the last function leaves
H3_REPLACE_INT(821F3B00, level_copies_check_version, {
    GuestFrame frame(ctx, base, 32);
    constexpr uint32_t kVersion = 11855, kVersionPlace = 52, kMustBeWritten = 1;  // the last two in the kept settings
    const uint32_t lock = frame.Address(0);
    if (!SettingsAreClosed(ctx))
    {
        Call(ctx, base, shared_state_begin_reading, lock);
        const uint32_t version = Load32(TlsSlot(ctx, tls::kPreferences) + kVersionPlace), last = Call(ctx, base, stored_settings_release, lock);
        if (version == kVersion)
            return last;
    }
    const uint32_t deleted = Call(ctx, base, level_copies_delete, 0u, kCopyCount);
    if (SettingsAreClosed(ctx))
        return deleted;
    // Remember this version
    Call(ctx, base, shared_state_begin_reading, lock);
    Store32(TlsSlot(ctx, tls::kPreferences) + kVersionPlace, kVersion);
    Store8(TlsSlot(ctx, tls::kPreferences) + kMustBeWritten, 1);
    return Call(ctx, base, stored_settings_release, lock);
})

// Opens the copy of a level on the hard disk twice: once for reading while waiting, and once for reading in the background.
//   In:  r3 copy: the entry of the copy
//        r4 path: its file
//   Out: r3 = 1 when it worked
H3_REPLACE_INT(821F3BF8, level_copy_open_files, {
    const uint32_t copy = ctx.r3.u32, path = ctx.r4.u32;
    GuestFrame frame(ctx, base, 368);
    constexpr uint32_t kMayRead = 1, kMayWrite = 2, kOthersToo = 8, kOpenOrMake = 3, kKindOfWork = 9;
    constexpr uint32_t kWholePieces = 1, kKeepsRoom = 16, kInBackground = 8, kListPlaces = 32, kIsUsed = 4;
    // Without copies the files are those of the game itself, which nobody may change
    const bool isReadOnly = HasNoCopies();
    const uint32_t access = isReadOnly ? kMayRead : kMayRead | kMayWrite | kOthersToo, options = isReadOnly ? kWholePieces : kWholePieces
        | kKeepsRoom;
    const uint32_t work = frame.Address(16);
    const auto OpenNow = [&](uint32_t how, uint32_t openOptions, uint32_t file) {
        Call(ctx, base, file_work_describe, path, access, how, openOptions, 0u, kKindOfWork, file, work);
        while (Call(ctx, base, file_open_task, work) != 1)
        {
        }
    };
    Store32(frame.Address(0), 0);
    OpenNow(isReadOnly ? 0 : kOpenOrMake, options, copy);
    if (const uint32_t file = Load32(copy); file == 0 || file == kNone)
        return 0;
    // Look for a free place in the list of files that are tested while they are read, from the last one. One bit for each place that is used
    for (uint32_t place = kListPlaces - 1; int32_t(place) >= 0; --place)
        if ((Load32(kFileQueue + kIsUsed) & ShiftBit(place)) == 0)
        {
            if (True(Call(ctx, base, checked_file_open, kFileQueue, place, 0u, path)))
                Store32(copy + kCopyPlaceInList, place);
            break;
        }
    // And open it once more, for reading without waiting
    OpenNow(0, options | kInBackground, copy + kCopySecondFile);
    return 1;
})

// Opens all copies of levels that lie on the hard disk, makes new empty files for those that are missing, and tests whether there is
// enough room. When there are no copies on this console, it opens the three shared files of the game instead.
//   In:  r3 out: gets 1 when no file is missing
H3_REPLACE_INT(821F3DF8, level_copies_open_all, {
    const uint32_t out = ctx.r3.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 13008);
    constexpr uint32_t kMainMenu = 0x820011D4, kCampaign = 0x82001304, kMultiplayer = 0x820014C8;  // "levels\ui\mainmenu\mainmenu", ..
    constexpr uint32_t kFirstFolder = 0x82021314, kSecondFolder = 0x82021334, kNumberIsSet = 0x82084F90, kKindOfWork = 9;
    const uint32_t sharedIsGood = frame.Address(2), path = frame.Address(320), work = frame.Address(8), sizeWork = frame.Address(12);
    const uint32_t usedRoom = frame.Address(16), sizeAt = frame.Address(28), isRead = frame.Address(0);
    for (uint32_t i = 0; i < kSharedCount; ++i)
        Store8(sharedIsGood + i, 1);
    bool isAnyMissing = false;
    if (HasNoCopies())
    {
        for (uint32_t i = 0; i < kCopyCount; ++i)
        {
            Store32(kLevelCopies + i * kCopySize, kNone);
            Store32(kLevelCopies + i * kCopySize + kCopySecondFile, kNone);
        }
        // {the name, which} for each of the shared files
        const uint32_t list = frame.Address(32);
        Store32(list + 4, 0);
        Store32(list + 12, 1);
        Store32(list, kMainMenu);
        Store32(list + 8, kMultiplayer);
        Store32(list + 16, kCampaign);
        Store32(list + 20, 2);
        for (uint32_t i = 0; i < kSharedCount; ++i)
            Store8(sharedIsGood + i, Call(ctx, base, map_file_open, Load32(list + i * 8 + 4), Load32(list + i * 8)));
    }
    else
    {
        // Older versions of the game had more of them
        Call(ctx, base, level_copies_delete, kCopyCount, 20u);
        bool mayDelete = true;
        for (uint32_t copy = 0; copy < kCopyCount; ++copy)
        {
            const uint32_t entry = kLevelCopies + copy * kCopySize, head = entry + kCopyHead;
            Store32(work, 0);
            Call(ctx, base, level_copy_get_path, copy, path);
            const uint32_t size = Call(ctx, base, level_copy_get_room, copy);
            // hasRoom: the file is there, as large as it must be. isRight: there is a good level in it
            bool hasRoom = false, isRight = false;
            if (True(Call(ctx, base, level_copy_open_files, entry, path)))
            {
                // Ten in one folder and five in the other
                const uint32_t folder = copy < 10 ? kFirstFolder : kSecondFolder;
                Store64(usedRoom, 0);
                uint32_t isReserved = Call(ctx, base, file_reserve_space, folder, Load32(entry), size, usedRoom);
                if (True(isReserved) && Load64(usedRoom) == 0)
                {
                    // It had that size before, so it may be a copy from the last time
                    hasRoom = true;
                    isRight = true;
                }
                else
                {
                    // A new file: throw away all those behind it once, which gives more room, and try again
                    if (mayDelete)
                        Call(ctx, base, level_copies_delete, copy + 1, kCopyCount);
                    mayDelete = false;
                    if (!True(isReserved))
                        isReserved = Call(ctx, base, file_reserve_space, folder, Load32(entry), size, usedRoom);
                    if (True(isReserved))
                    {
                        hasRoom = true;
                        // Part of the room was there already: test whether it can be read
                        if (Load64(usedRoom) != size)
                        {
                            Call(ctx, base, map_copy_read_header, copy, 0u, kKindOfWork, isRead, work);
                            Call(ctx, base, wait_until_done, work, kNumberIsSet, 0u);
                            hasRoom = Load8(isRead) != 0;
                        }
                    }
                }
            }
            // Is the level in it whole?
            if (isRight)
                isRight = True(Call(ctx, base, level_copy_read_header, copy));
            if (isRight)
            {
                const uint32_t file = Load32(entry);
                Store32(sizeWork, 0);
                Call(ctx, base, file_size_start, file, sizeAt, 0u, kKindOfWork, sizeWork);
                Call(ctx, base, wait_until_done, sizeWork, kNumberIsSet, 0u);
                isRight = Call(ctx, base, level_copy_get_room, copy) == Load32(sizeAt);
            }
            // The shared files must be like those of the game
            if (isRight && copy < kSharedCount)
                isRight = IsLikeOriginal(ctx, base, head, frame.Address(64), frame.Address(576), frame.Address(24));
            // And the others need the same shared files as when they were made
            for (uint32_t i = 0; isRight && copy >= kSharedCount && i < kSharedCount; ++i)
                if ((Load8(head + kHeadNeeds) & (1 << i)) != 0)
                    isRight = Load8(sharedIsGood + i) != 0 &&
                        Call(ctx, base, CompareFileTime, kLevelCopies + i * kCopySize + kCopyHead + kHeadTime, head + kHeadSharedTimes + i * 8) == 0;
            if (!hasRoom)
            {
                isAnyMissing = true;
                Call(ctx, base, map_copy_close, copy);
            }
            // Not a good one: its place is free for another level
            if (!isRight)
            {
                Call(ctx, base, memory_fill, head, 0u, kHeadSize);
                if (copy < kSharedCount)
                    Store8(sharedIsGood + copy, 0);
            }
        }
    }
    Store8(out, isAnyMissing ? 0 : 1);
    if (Load8(kHasStorage) != 0)
        Call(ctx, base, XFlushUtilityDrive);
    return ctx.r3.u32;
})
