// Functions for files: making, opening, reading, writing and deleting them, some that use them, and other functions that the tool could
// not write before.
//
// They call other functions of the game or change its memory, in the same order as the original.
// H3Native/README.md explains how to read these functions; names are guesses.

#include "game/game_state_layout.h"
#include "objects/call_helpers.h"
#include "replace.h"
#include "types/variables_films.h"
#include "types/variables_levels.h"
#include "types/variables_menus.h"
#include "types/variables_program.h"

#include <bit>
#include <cmath>
#include <cstdint>

H3_GAME_FUNCTION(820807A0, game_is_playback);
H3_GAME_FUNCTION(82082070, csstrncpy);
H3_GAME_FUNCTION(82082308, text_print_256);
H3_GAME_FUNCTION(8208A4C8, user_is_signed_in);
H3_GAME_FUNCTION(82101C28, file_read);
H3_GAME_FUNCTION(82101E00, get_last_error_thunk);
H3_GAME_FUNCTION(82141D58, code_read_and_compare);
H3_GAME_FUNCTION(82183EF0, crc_checksum_buffer);
H3_GAME_FUNCTION(821878D0, set_last_error_thunk);
H3_GAME_FUNCTION(821985D8, path_is_on_utility_drive);
H3_GAME_FUNCTION(8219EC48, file_work_add);
H3_GAME_FUNCTION(8219F168, hash_get_file_name);
H3_GAME_FUNCTION(821A0890, language_file_get_name);
H3_GAME_FUNCTION(821A0BE0, kept_file_wait);
H3_GAME_FUNCTION(821A1C60, cache_file_read);
H3_GAME_FUNCTION(821AC948, physical_memory_take_piece);
H3_GAME_FUNCTION(821AD5B0, file_create);
H3_GAME_FUNCTION(821AD6D0, file_delete);
H3_GAME_FUNCTION(821AD7D0, file_delete_with_contents);
H3_GAME_FUNCTION(821AD930, file_exists);
H3_GAME_FUNCTION(821ADBF8, file_open);
H3_GAME_FUNCTION(821AE008, file_close);
H3_GAME_FUNCTION(821AE0C8, file_set_position);
H3_GAME_FUNCTION(821AE198, file_get_size);
H3_GAME_FUNCTION(821AE220, file_read_bytes);
H3_GAME_FUNCTION(821AE2D8, file_write);
H3_GAME_FUNCTION(821AE380, file_get_size_by_name);
H3_GAME_FUNCTION(821AE418, file_search_begin);
H3_GAME_FUNCTION(821AE4A0, file_search_end);
H3_GAME_FUNCTION(821AE500, file_search_next);
H3_GAME_FUNCTION(821AE838, path_add_part);
H3_GAME_FUNCTION(821AE8C8, path_remove_last_part);
H3_GAME_FUNCTION(821AEA50, path_make_full);
H3_GAME_FUNCTION(821AEAC0, file_error_report);
H3_GAME_FUNCTION(821AEC40, file_reference_make);
H3_GAME_FUNCTION(821AECC0, file_reference_set_name);
H3_GAME_FUNCTION(821AED20, file_reference_get_path);
H3_GAME_FUNCTION(821AEE60, folder_make_all);
H3_GAME_FUNCTION(821B7030, user_is_present);
H3_GAME_FUNCTION(821BF5E8, language_from_console);
H3_GAME_FUNCTION(821C2B68, game_rules_set_kind);
H3_GAME_FUNCTION(821CEBA0, map_variant_copy_details_cleanly);
H3_GAME_FUNCTION(821E5090, allocation_is_live);
H3_GAME_FUNCTION(821E5500, campaign_get_index_of_level);
H3_GAME_FUNCTION(821E8D88, film_head_is_in_order);
H3_GAME_FUNCTION(821E9D80, controller_get_storage);
H3_GAME_FUNCTION(821E9E28, controller_make_storage_path);
H3_GAME_FUNCTION(821EA8E8, stored_file_head_read);
H3_GAME_FUNCTION(821EA9F0, stored_file_head_replace);
H3_GAME_FUNCTION(821EBA38, stored_file_let_go);
H3_GAME_FUNCTION(821EBDA8, big_memory_release);
H3_GAME_FUNCTION(82205DB8, file_writer_load_block);
H3_GAME_FUNCTION(8220F130, film_stop);
H3_GAME_FUNCTION(8220F220, movie_end);
H3_GAME_FUNCTION(82210208, predict_bink_movie_from_tag);
H3_GAME_FUNCTION(822103A0, film_begin_loading);
H3_GAME_FUNCTION(82210510, film_take_description);
H3_GAME_FUNCTION(82210598, movie_begin);
H3_GAME_FUNCTION(82219420, campaign_points_find_player);
H3_GAME_FUNCTION(82265878, game_names_copy);
H3_GAME_FUNCTION(82284630, content_file_open);
H3_GAME_FUNCTION(822847D0, content_file_let_go);
H3_GAME_FUNCTION(822859E8, shared_heap_allocate);
H3_GAME_FUNCTION(82285AA0, shared_heap_free);
H3_GAME_FUNCTION(822989A8, collision_shape_add_ball);
H3_GAME_FUNCTION(82298B20, collision_shape_add_pillar);
H3_GAME_FUNCTION(82299020, collision_shape_add_wall);
H3_GAME_FUNCTION(822A6618, user_unlock_achievement);
H3_GAME_FUNCTION(822A8CC0, minidump_write_memory_places);
H3_GAME_FUNCTION(822A8DA0, minidump_write_memory_places_64);
H3_GAME_FUNCTION(822A8E70, crash_file_write_pieces);
H3_GAME_FUNCTION(822A8F10, minidump_write_other_memory_places);
H3_GAME_FUNCTION(822A9058, minidump_write_other_memory_places_64);
H3_GAME_FUNCTION(822A9198, minidump_write_other_memory);
H3_GAME_FUNCTION(822A9308, minidump_write_module_memory_places);
H3_GAME_FUNCTION(822A9458, minidump_write_module_memory_places_64);
H3_GAME_FUNCTION(822A95A0, minidump_write_module_memory);
H3_GAME_FUNCTION(822A9708, crash_file_get_pieces_size);
H3_GAME_FUNCTION(822A9798, crash_file_get_modules_size);
H3_GAME_FUNCTION(822A9898, minidump_write_word);
H3_GAME_FUNCTION(822A9938, minidump_write_long);
H3_GAME_FUNCTION(823ADA60, network_message_unpack);
H3_GAME_FUNCTION(823C3100, wanted_file_end);
H3_GAME_FUNCTION(82581930, XFlushUtilityDrive);
H3_GAME_FUNCTION(82582338, CreateFileA);
H3_GAME_FUNCTION(82582530, CloseHandle);
H3_GAME_FUNCTION(82582578, MoveFileA);
H3_GAME_FUNCTION(82589738, SetFileAttributesA);
H3_GAME_FUNCTION(82589818, DeleteFileA);
H3_GAME_FUNCTION(82589C38, CopyFileA);
H3_GAME_FUNCTION(8258E090, memory_copy);
H3_GAME_FUNCTION(8258E5C0, memory_fill);  // memset
H3_GAME_FUNCTION(8259E5D0, CreateDirectoryA);
H3_GAME_FUNCTION(8259E660, GetFileAttributesA);
H3_GAME_FUNCTION(8259E6C8, RemoveDirectoryA);
H3_GAME_FUNCTION(8259E720, SetFilePointer);
H3_GAME_FUNCTION(8259E890, GetFileSize);
H3_GAME_FUNCTION(8259E9A0, WriteFile);
H3_GAME_FUNCTION(8259EAC8, GetFileAttributesExA);
H3_GAME_FUNCTION(8259F080, XGetLanguage);

namespace
{
    using namespace h3::native::objects::call_helpers;
    using namespace h3::native::vars;
    namespace objects = h3::native::objects;
    namespace tls = h3::native::game::tls;  // the list of each thread: where the parts of the game's state are
    namespace ppc = h3::native::cseries::ppc;
    using h3::native::Call;
    using h3::native::GuestFrame;
    using objects::Load16;
    using objects::Load32;
    using objects::Load8;
    using objects::Single;
    using objects::TlsSlot;

    // Where the addresses of some of the game's tables are in the thread's list

    // Places in the game's memory
    constexpr uint32_t kSoundMemory = 0x828A1EE4;  // where this memory begins
    constexpr uint32_t kSoundUsed = 0x828A1EE8;  // how many bytes of the memory of the sound are used
    constexpr uint32_t kSoundSum = 0x828A1EEC;  // a check sum of all sizes

    // A file or folder as the game describes it: {'filo', +4 (2 bytes) bits, +6 (2 bytes) which drive, +8 the path, 256 letters, +264 the
    // number that the system gave to the open file, or -1, +268 the place in the file}
    constexpr uint32_t kFileBits = 4, kFileDrive = 6, kFilePath = 8, kFileHandle = 264, kFilePosition = 268;
    constexpr uint32_t kPathLetters = 256;
    constexpr uint32_t kIsFile = 1;  // bit: a file, not a folder
    constexpr uint32_t kMustFlush = 2;  // bit: it is written to and lies on the part of the disk that the game uses for itself
    constexpr uint32_t kNoSuchHandle = 6, kEndOfFile = 38;  // problems, as the system numbers them

    bool IsFile(uint32_t file) { return (uint32_t(Load16(file + kFileBits)) & kIsFile) != 0; }
    bool IsOpen(uint32_t handle) { return handle != 0 && handle != kNone; }

    // Makes room for a path, 256 letters, empty
    void ClearPath(PPCContext& ctx, uint8_t* base, uint32_t path)
    {
        Store8(path, 0);
        Call(ctx, base, memory_fill, path + 1, 0u, kPathLetters - 1);
    }

    // Writes the full path of a file, with the drive, into such room
    void WritePath(PPCContext& ctx, uint8_t* base, uint32_t file, uint32_t path)
    {
        Call(ctx, base, path_make_full, uint32_t(Load16(file + kFileDrive)), file + kFilePath, path, kPathLetters);
    }

    // Both
    void MakePath(PPCContext& ctx, uint8_t* base, uint32_t file, uint32_t path)
    {
        ClearPath(ctx, base, path);
        WritePath(ctx, base, file, path);
    }

    // The system keeps changes on the game's own part of the disk ("utility drive") for a while. This has them written at once
    void Flush(PPCContext& ctx, uint8_t* base)
    {
        if (Load8(kHasStorage) != 0)
            Call(ctx, base, XFlushUtilityDrive);
    }

    // The same, but only if the file lies there. path: room for its path
    void FlushIfThere(PPCContext& ctx, uint8_t* base, uint32_t file, uint32_t path)
    {
        constexpr uint32_t kFoldersNameAndEnding = 1 + 4 + 8;
        Call(ctx, base, file_reference_get_path, file, kFoldersNameAndEnding, path);
        const uint32_t isThere = Call(ctx, base, path_is_on_utility_drive, path);
        if (True(isThere))
            Flush(ctx, base);
    }

    // Deletes one file. Without this first step a file that is marked "only for reading" would stay
    uint32_t DeleteOneFile(PPCContext& ctx, uint8_t* base, uint32_t path)
    {
        constexpr uint32_t kNormal = 128;
        const uint32_t isNormal = Call(ctx, base, SetFileAttributesA, path, kNormal);
        return isNormal != 0 && Call(ctx, base, DeleteFileA, path) != 0 ? 1 : 0;
    }

    // Reads a file from the place where a user stores their things. reference: room for the file's description; problem: for the number of a
    // problem. Gives 1 if it worked
    uint32_t ReadFileOfUser(PPCContext& ctx, uint8_t* base, uint32_t user, uint32_t out, uint32_t name, uint32_t size, uint32_t reference,
        uint32_t problem)
    {
        const uint32_t userOffset = user * 2512;
        const uint32_t isSignedIn = Call(ctx, base, user_is_signed_in, userOffset + kConsoleUsers);
        if (!True(isSignedIn))
            return 0;
        const uint32_t storage = Call(ctx, base, controller_get_storage, user, 0u);
        if (storage == kNone)
            return 0;
        // The game works the number of the user out of the address of their record again
        const uint32_t files = uint32_t(int32_t(userOffset) / 2512) * 672 + kStoredFiles;
        const uint32_t isReady = Call(ctx, base, content_file_open, files, storage, 1u);
        if (!True(isReady))
            return 0;
        uint32_t isRead = 0;
        const uint32_t hasPath = Call(ctx, base, controller_make_storage_path, user, userOffset + kUserName, name, reference);
        if (True(hasPath))
        {
            const uint32_t isOpened = Call(ctx, base, file_open, reference, 1u, problem);
            if (True(isOpened))
            {
                isRead = Call(ctx, base, file_read_bytes, reference, size, 0u, out);
                Call(ctx, base, file_close, reference);
            }
        }
        if (!True(isRead))
            Call(ctx, base, stored_file_let_go, user, storage);
        return isRead;
    }

    // Reads a stored file as a whole, has something in it changed, and writes it back. size: how long such a file is; what is missing in a
    // shorter one becomes 0. letters and version: which piece it must contain. sizeAt: room for a number. Gives 1 if it worked
    template <typename Change>
    uint32_t ChangeStoredFile(PPCContext& ctx, uint8_t* base, uint32_t file, uint32_t size, uint32_t letters, uint32_t version, uint32_t sizeAt,
        Change change)
    {
        const uint32_t isAtBegin = Call(ctx, base, file_set_position, file, 0u, 0u);
        const uint32_t content = True(isAtBegin) ? Call(ctx, base, shared_heap_allocate, size) : 0;
        if (content == 0)
            return 0;
        const auto ChangeContent = [&]() -> uint32_t {
            Store32(sizeAt, 0);
            Call(ctx, base, memory_fill, content, 0u, size);
            const uint32_t hasSize = Call(ctx, base, file_get_size_by_name, file, sizeAt);
            if (!True(hasSize))
                return 0;
            const uint32_t used = Load32(sizeAt) >= size ? size : Load32(sizeAt);
            const uint32_t isRead = Call(ctx, base, file_read_bytes, file, used, 0u, content);
            // Is it really such a file?
            if (!True(isRead) || Call(ctx, base, network_message_unpack, content, used, letters, version, 0u, 0u) == 0)
                return 0;
            change(content);
            const uint32_t isBack = Call(ctx, base, file_set_position, file, 0u, 0u);
            if (!True(isBack))
                return 0;
            const uint32_t isWritten = Call(ctx, base, file_write, file, size, content);
            return True(isWritten) ? 1 : 0;
        };
        const uint32_t isDone = ChangeContent();
        Call(ctx, base, shared_heap_free, content);
        return isDone;
    }

    // What writes a crash file: {the file, .., +12 where the memory comes from, .., +28 the parts so far, 12 bytes each: {which kind, how many
    // bytes, where in the file}, .., +636 how many parts, .., +644 how many pieces of memory were noted}
    constexpr uint32_t kMostParts = 8;

    // Notes the next part at the head of the crash file; it begins where the file is now
    void NotePart(PPCContext& ctx, uint8_t* base, uint32_t writer, uint32_t kind, uint32_t bytes)
    {
        const uint32_t position = CallMethod(ctx, base, Load32(writer), 20);
        const uint32_t partCount = Load32(writer + 636);
        if (partCount >= kMostParts)
            return;
        const uint32_t part = writer + 28 + partCount * 12;
        Store32(part + 8, position);
        Store32(part + 4, bytes);
        Store32(part, kind);
        Store32(writer + 636, partCount + 1);
    }

    // Asks how many pieces of memory there will be: those that were noted, those that the process itself names (their number goes to
    // othersAt), and those of each loaded program (the number of programs goes to programsAt)
    uint32_t CountPieces(PPCContext& ctx, uint8_t* base, uint32_t writer, uint32_t programsAt, uint32_t othersAt, uint32_t piecesAt)
    {
        CallMethod(ctx, base, Load32(writer + 12), 72, othersAt);
        CallMethod(ctx, base, Load32(writer + 12), 36, programsAt);
        uint32_t count = Load32(writer + 644) + Load32(othersAt);
        for (uint32_t program = 0; program < Load32(programsAt); ++program)
        {
            CallMethod(ctx, base, Load32(writer + 12), 96, program, piecesAt);
            count += Load32(piecesAt);
        }
        return count;
    }
}

// Takes a piece from the memory that sounds use. Pieces are never given back one by one.
//   In:  r5 size: how many bytes
//   Out: r3 = where it is, or 0
// (name unconfirmed)
H3_REPLACE_INT(8219C848, sound_memory_take, {
    constexpr uint32_t kBytesInAll = 0x2F0000;
    const uint32_t size = ctx.r5.u32;
    GuestFrame frame(ctx, base, 32);
    const uint32_t used = Load32(kSoundUsed);
    const uint32_t end = Load32(kSoundMemory) + used;
    // Each piece begins at an address that is a multiple of 4
    const uint32_t piece = (end + 3) & ~3u;
    const uint32_t sizeWithGap = piece - end + size;
    Store32(frame.Address(0), sizeWithGap);
    if (used + sizeWithGap > kBytesInAll)
        return 0;
    // Keep a check sum of all sizes
    const uint32_t sum = Load32(kSoundSum);
    Store32(kSoundUsed, used + sizeWithGap);
    const uint32_t newSum = Call(ctx, base, crc_checksum_buffer, sum, frame.Address(0), 4u);
    Store32(kSoundSum, newSum);
    return piece;
})

// Finds out in which language the letters (fonts) of the game must be: that of the console, if there is a file with letters for it.
//   In:  r3: only given back when nothing is to be done
//   Out: r3 = nothing of use
// (name unconfirmed)
H3_REPLACE_INT(821A07C8, fonts_choose_language, {
    constexpr uint32_t kFontsFolder = 0x8203AEF0;
    constexpr uint32_t kReferenceBytes = 264;
    GuestFrame frame(ctx, base, 832);
    const uint32_t file = frame.Address(0), name = frame.Address(272), folder = frame.Address(528);
    // The first time, ask the console for its language
    uint32_t language = Load32(kConsoleLanguage);
    if (language == kNone)
    {
        const uint32_t consoleLanguage = Call(ctx, base, XGetLanguage);
        language = Call(ctx, base, language_from_console, consoleLanguage);
        Store32(kConsoleLanguage, language);
    }
    // Is there a file with the letters of this language? Without one the English letters (0) are used
    if (language != 0)
    {
        Call(ctx, base, language_file_get_name, language, name);
        Call(ctx, base, file_reference_make, folder, kFontsFolder, 1u);
        Call(ctx, base, memory_copy, file, folder, kReferenceBytes);
        Call(ctx, base, file_reference_set_name, file, name);
        const uint32_t isThere = Call(ctx, base, file_exists, file);
        if (!True(isThere))
            language = 0;
    }
    Store32(kFontLanguage, language);
    return ctx.r3.u32;
})

// Closes the file with the letters of the game and forgets what was known about it.
//   Out: r3 = where it was kept
// (name unconfirmed)
H3_REPLACE_INT(821A09A0, font_file_close, {
    constexpr uint32_t kIsOpenByte = 0x8293DE24, kFileOfLetters = 0x8293DE25;
    GuestFrame frame(ctx, base, 16);
    // It may still be opened by another thread
    Call(ctx, base, kept_file_wait, kFontFile);
    if (Load8(kIsOpenByte) != 0)
        Call(ctx, base, file_close, kFileOfLetters);
    // Begin with everything 0
    Call(ctx, base, memory_fill, kFontFile, 0u, 328u);
    Call(ctx, base, memory_fill, kFontFile, 0u, 328u);
    Store32(kFontHeader, 0);
    return kFontFile;
})

// Writes bytes through a store in memory: only when the store is full it goes to the disk, because many small writes would be slow.
//   In:  r3 writer: {the file, +4 the store, +8 its size, +12 how much of it is used}
//        r4 data: the bytes
//        r5 size: how many
//   Out: r3 = 1 if it worked
// (name unconfirmed)
H3_REPLACE_INT(821A80D8, file_writer_write, {
    const uint32_t writer = ctx.r3.u32, data = ctx.r4.u32, size = ctx.r5.u32;
    GuestFrame frame(ctx, base, 64);
    uint32_t isFine = 1;
    uint32_t from = data;
    uint32_t bytesLeft = size;
    while (int32_t(bytesLeft) > 0)
    {
        // As much as still fits into the store
        const uint32_t used = Load32(writer + 12);
        const uint32_t room = Load32(writer + 8) - used;
        const uint32_t part = int32_t(bytesLeft) <= int32_t(room) ? bytesLeft : room;
        // A new store begins with what the file has there, because it is written as a whole later
        if (used == 0)
        {
            const uint32_t isLoaded = Call(ctx, base, file_writer_load_block, writer);
            if (!True(isLoaded))
                return 0;
        }
        Call(ctx, base, memory_copy, Load32(writer + 4) + Load32(writer + 12), from, part);
        const uint32_t usedNow = Load32(writer + 12) + part;
        const uint32_t storeSize = Load32(writer + 8);
        Store32(writer + 12, usedNow);
        // It is full: to the disk with it
        if (usedNow == storeSize)
        {
            isFine = Call(ctx, base, file_write, Load32(writer), storeSize, Load32(writer + 4));
            Store32(writer + 12, 0);
            if (!True(isFine))
                break;
        }
        bytesLeft -= part;
        from += part;
    }
    return isFine;
})

// Makes a file or a folder. A file is empty afterwards, also if it was there before.
//   In:  r3 file: the description of the file (see the head of this file)
//   Out: r3 = 1 if it worked
// (name unconfirmed)
H3_REPLACE_INT(821AD5B0, file_create, {
    constexpr uint32_t kFunctionName = 0x8203BA1C;
    constexpr uint32_t kForWriting = 0x40000000, kNewAndEmpty = 2, kNormal = 128;
    const uint32_t file = ctx.r3.u32;
    GuestFrame frame(ctx, base, 544);
    // The system wants the whole path as a text
    const uint32_t path = frame.Address(0);
    MakePath(ctx, base, file, path);
    uint32_t isDone = 0;
    if (!IsFile(file))
        isDone = Call(ctx, base, CreateDirectoryA, path) != 0 ? 1 : 0;
    else
    {
        // The system makes a file by opening it. The game opens it again when it needs it
        const uint32_t handle = Call(ctx, base, CreateFileA, path, kForWriting, 0u, 0u, kNewAndEmpty, kNormal);
        if (IsOpen(handle))
        {
            Call(ctx, base, CloseHandle, handle);
            isDone = 1;
        }
    }
    if (isDone == 0)
        Call(ctx, base, file_error_report, kFunctionName, file, 0u, 0u);
    else if ((uint32_t(Load16(file + kFileBits)) & kMustFlush) != 0)
        FlushIfThere(ctx, base, file, frame.Address(256));
    return isDone;
})

// Deletes a file or an empty folder.
//   In:  r3 file: the description of the file
//   Out: r3 = 1 if it worked
// (name unconfirmed)
H3_REPLACE_INT(821AD6D0, file_delete, {
    constexpr uint32_t kFunctionName = 0x8203BA28;
    const uint32_t file = ctx.r3.u32;
    GuestFrame frame(ctx, base, 544);
    const uint32_t path = frame.Address(0);
    MakePath(ctx, base, file, path);
    uint32_t isDone = 0;
    // The system has different functions for files and folders
    if (IsFile(file))
        isDone = DeleteOneFile(ctx, base, path);
    else
        isDone = Call(ctx, base, RemoveDirectoryA, path) != 0 ? 1 : 0;
    // Whether it worked or not
    FlushIfThere(ctx, base, file, frame.Address(256));
    if (isDone == 0)
        Call(ctx, base, file_error_report, kFunctionName, file, 0u, 0u);
    return isDone;
})

// Deletes a file, or a folder with everything in it.
//   In:  r3 file: the description of the file
//   Out: r3 = 1 if it worked
// (name unconfirmed)
H3_REPLACE_INT(821AD7D0, file_delete_with_contents, {
    constexpr uint32_t kFunctionName = 0x8203BA34, kEverything = 0x8203BAF8;
    const uint32_t file = ctx.r3.u32;
    GuestFrame frame(ctx, base, 1456);
    const uint32_t path = frame.Address(0), thingInside = frame.Address(256), search = frame.Address(528);
    MakePath(ctx, base, file, path);
    uint32_t isDone = 0;
    // One file is easy
    if (IsFile(file))
        isDone = DeleteOneFile(ctx, base, path);
    else
    {
        // A folder must be empty before the system deletes it: first everything inside, by this same function
        Call(ctx, base, file_search_begin, search, 4u, file, kEverything);
        uint32_t isEmpty = 1;
        while (isEmpty != 0 && True(Call(ctx, base, file_search_next, search, thingInside, 0u)))
        {
            const uint32_t isDeleted = Call(ctx, base, file_delete_with_contents, thingInside);
            isEmpty = True(isDeleted) ? 1 : 0;
        }
        Call(ctx, base, file_search_end, search);
        isDone = isEmpty != 0 && Call(ctx, base, RemoveDirectoryA, path) != 0 ? 1 : 0;
    }
    if (isDone == 0)
        Call(ctx, base, file_error_report, kFunctionName, file, 0u, 0u);
    return isDone;
})

// Tells whether a file or a folder is there.
//   In:  r3 file: the description of the file
//   Out: r3 = 1 or 0
// (name unconfirmed)
H3_REPLACE_INT(821AD930, file_exists, {
    constexpr uint32_t kFunctionName = 0x8203BA4C;
    constexpr uint32_t kFileNotFound = 2, kPathNotFound = 3, kAccessDenied = 5;
    const uint32_t file = ctx.r3.u32;
    GuestFrame frame(ctx, base, 288);
    const uint32_t path = frame.Address(0);
    MakePath(ctx, base, file, path);
    // Ask for the attributes of the file; only something that is there has some
    if (Call(ctx, base, GetFileAttributesA, path) != kNone)
        return 1;
    // A file that the game may not touch is there, too
    const uint32_t problem = Call(ctx, base, get_last_error_thunk);
    if (problem == kAccessDenied)
        return 1;
    if (problem != kFileNotFound && problem != kPathNotFound)
        Call(ctx, base, file_error_report, kFunctionName, file, 0u, 0u);
    return 0;
})

// Gives a file another name in the same folder.
//   In:  r3 file: the description of the file
//        r4 name: the new name
//   Out: r3 = 1 if it worked
// (name unconfirmed)
H3_REPLACE_INT(821AD9E0, file_rename, {
    constexpr uint32_t kFunctionName = 0x8203BA58;
    const uint32_t file = ctx.r3.u32, name = ctx.r4.u32;
    GuestFrame frame(ctx, base, 816);
    const uint32_t newPath = frame.Address(0), oldPath = frame.Address(256);
    ClearPath(ctx, base, oldPath);
    ClearPath(ctx, base, newPath);
    WritePath(ctx, base, file, oldPath);
    // The new path: the same folders with the new name
    Call(ctx, base, csstrncpy, newPath, oldPath, kPathLetters);
    Store8(newPath + kPathLetters - 1, 0);
    Call(ctx, base, path_remove_last_part, newPath);
    Call(ctx, base, path_add_part, newPath, 0u, name);
    const uint32_t isDone = Call(ctx, base, MoveFileA, oldPath, newPath) != 0 ? 1 : 0;
    // The description gets the new name, too
    if (isDone != 0)
    {
        Call(ctx, base, path_remove_last_part, file + kFilePath);
        Call(ctx, base, path_add_part, file + kFilePath, 0u, name);
    }
    FlushIfThere(ctx, base, file, frame.Address(512));
    if (isDone == 0)
        Call(ctx, base, file_error_report, kFunctionName, file, 0u, 0u);
    return isDone;
})

// Copies a file.
//   In:  r3 file: the description of the file
//        r4 target: the description of the new file
//   Out: r3 = 1 if it worked
// (name unconfirmed)
H3_REPLACE_INT(821ADB00, file_copy, {
    constexpr uint32_t kFunctionName = 0x8203BA64;
    const uint32_t file = ctx.r3.u32, target = ctx.r4.u32;
    GuestFrame frame(ctx, base, 800);
    const uint32_t fromPath = frame.Address(0), toPath = frame.Address(256);
    ClearPath(ctx, base, fromPath);
    ClearPath(ctx, base, toPath);
    // The folders of the new file must be there
    Call(ctx, base, folder_make_all, target);
    WritePath(ctx, base, file, fromPath);
    WritePath(ctx, base, target, toPath);
    // An old file with this name is written over
    const uint32_t isDone = Call(ctx, base, CopyFileA, fromPath, toPath, 0u) != 0 ? 1 : 0;
    FlushIfThere(ctx, base, target, frame.Address(512));
    if (isDone == 0)
        Call(ctx, base, file_error_report, kFunctionName, file, target, 0u);
    return isDone;
})

// Opens a file that is there already.
//   In:  r3 the file, see kFileBits; gets the system's number for the open file
//        r4 what for, one bit each: 1 to read, 2 to write, 4 to write at its end, 8 others may read it while it is written, 16 say nothing if it
//          doesn't work; and hints for the system: 0x20 it is needed only for a while, 0x40 delete it when it is closed, 0x80 it is read here
//          and there, 0x100 it is read from the beginning to the end
//        r5 where to put why it didn't work: 0, or 1 there is no such file, 2 it isn't allowed, 3 no such folder, 4 no such drive, 5 somebody
//          else uses it, 6 anything else
//   Out: r3 = 1 if it worked
// (name unconfirmed)
H3_REPLACE_INT(821ADBF8, file_open, {
    constexpr uint32_t kPlace = 0x8203BA74;  // the name of this part of the program, for a message
    constexpr uint32_t kToRead = 1, kToWrite = 2, kAtEnd = 4, kIsShared = 8, kIsQuiet = 16;
    // Numbers of the system
    constexpr uint32_t kSystemReads = 0x80000000, kSystemWrites = 0x40000000, kOthersMayRead = 1, kMustBeThere = 3, kFromEnd = 2, kUsualHint = 0x80;
    // {the game's, the system's}
    constexpr uint32_t kHints[][2] = { { 0x20, 0x100 }, { 0x40, 0x04000000 }, { 0x80, 0x10000000 }, { 0x100, 0x08000000 } };
    const uint32_t file = ctx.r3.u32, how = ctx.r4.u32, problemAt = ctx.r5.u32;
    GuestFrame frame(ctx, base, 592);
    const uint32_t path = frame.Address(0), otherPath = frame.Address(256);
    ClearPath(ctx, base, path);
    Store32(problemAt, 0);
    WritePath(ctx, base, file, path);
    const uint32_t access = ((how & kToRead) != 0 ? kSystemReads : 0) | ((how & kToWrite) != 0 ? kSystemWrites : 0);
    const uint32_t sharing = (how & kToWrite) == 0 || (how & kIsShared) != 0 ? kOthersMayRead : 0;
    uint32_t hint = kUsualHint;
    for (const auto& pair : kHints)
        if ((how & pair[0]) != 0)
            hint = pair[1];
    const uint32_t handle = Call(ctx, base, CreateFileA, path, access, sharing, 0u, kMustBeThere, hint);
    bool isOpen = IsOpen(handle);
    if (isOpen)
    {
        Store32(file + kFileHandle, handle);
        Store32(file + kFilePosition, 0);
    }
    else
    {
        // Why not? The system has many reasons, the game only six
        const auto Reason = [](uint32_t error) -> uint32_t {
            switch (error)
            {
            case 2: return 1;
            case 5: return 2;
            case 3: return 3;
            case 15: return 4;
            case 32: return 5;
            default: return 6;
            }
        };
        Store32(problemAt, Reason(Call(ctx, base, get_last_error_thunk)));
    }
    // New bytes go to the end
    if (isOpen && (how & kAtEnd) != 0)
    {
        const uint32_t end = Call(ctx, base, SetFilePointer, Load32(file + kFileHandle), 0u, 0u, kFromEnd);
        Store32(file + kFilePosition, end);
        if (end == kNone)
        {
            Call(ctx, base, CloseHandle, Load32(file + kFileHandle));
            Store32(file + kFilePosition, 0);
            Store32(file + kFileHandle, kNone);
            isOpen = false;
        }
    }
    // What is written to the game's own part of the disk must be sent there by hand later: note whether the file lies there
    if ((how & kToWrite) != 0)
    {
        constexpr uint32_t kFoldersNameAndEnding = 1 + 4 + 8;
        Call(ctx, base, file_reference_get_path, file, kFoldersNameAndEnding, otherPath);
        const bool isThere = True(Call(ctx, base, path_is_on_utility_drive, otherPath));
        const uint32_t bits = Load16(file + kFileBits);
        Store16(file + kFileBits, isThere ? bits | kMustFlush : bits & ~kMustFlush);
    }
    if (!isOpen)
        Call(ctx, base, file_error_report, kPlace, file, 0u, (how & kIsQuiet) != 0 ? 1u : 0u);
    return isOpen ? 1 : 0;
})

// Closes a file.
//   In:  r3 file: the description of the file
//   Out: r3 = 1 if it worked
// (name unconfirmed)
H3_REPLACE_INT(821AE008, file_close, {
    constexpr uint32_t kFunctionName = 0x8203BA80;
    const uint32_t file = ctx.r3.u32;
    GuestFrame frame(ctx, base, 32);
    const uint32_t handle = Load32(file + kFileHandle);
    uint32_t isDone = 0;
    // Closed already, or never open: that counts as a problem
    if (!IsOpen(handle))
        Call(ctx, base, set_last_error_thunk, kNoSuchHandle);
    else if (Call(ctx, base, CloseHandle, handle) != 0)
    {
        Store32(file + kFileHandle, kNone);
        Store32(file + kFilePosition, 0);
        isDone = 1;
    }
    // What was written must be on the disk now
    if ((uint32_t(Load16(file + kFileBits)) & kMustFlush) != 0)
        Flush(ctx, base);
    if (isDone == 0)
        Call(ctx, base, file_error_report, kFunctionName, file, 0u, 0u);
    return isDone;
})

// Goes to a place in an open file, where the next reading or writing begins.
//   In:  r3 file: the description of the file
//        r4 position: the place, in bytes from the beginning
//        r5 isQuiet: 1 if nobody is to be told about a problem
//   Out: r3 = 1 if it worked
// (name unconfirmed)
H3_REPLACE_INT(821AE0C8, file_set_position, {
    constexpr uint32_t kFunctionName = 0x8203BA8C;
    const uint32_t file = ctx.r3.u32, position = ctx.r4.u32, isQuiet = ctx.r5.u32;
    GuestFrame frame(ctx, base, 48);
    // It is there already
    if (Load32(file + kFilePosition) == position)
        return 1;
    // The system gives the new place, or -1 when it didn't work
    const uint32_t handle = Load32(file + kFileHandle);
    if (IsOpen(handle))
        Store32(file + kFilePosition, Call(ctx, base, SetFilePointer, handle, position, 0u, 0u));
    else
        Call(ctx, base, set_last_error_thunk, kNoSuchHandle);
    if (Load32(file + kFilePosition) == kNone)
    {
        Call(ctx, base, file_error_report, kFunctionName, file, 0u, isQuiet);
        return 0;
    }
    if ((uint32_t(Load16(file + kFileBits)) & kMustFlush) != 0)
        Flush(ctx, base);
    return 1;
})

// Tells how long an open file is.
//   In:  r3 file: the description of the file
//   Out: r3 = the number of bytes, or kNone
// (name unconfirmed)
H3_REPLACE_INT(821AE198, file_get_size, {
    constexpr uint32_t kFunctionName = 0x8203BAA0;
    const uint32_t file = ctx.r3.u32;
    GuestFrame frame(ctx, base, 32);
    uint32_t size = kNone;
    const uint32_t handle = Load32(file + kFileHandle);
    // Only the system knows
    if (IsOpen(handle))
        size = Call(ctx, base, GetFileSize, handle, 0u);
    else
        Call(ctx, base, set_last_error_thunk, kNoSuchHandle);
    // Not open, or the system couldn't tell
    if (size == kNone)
        Call(ctx, base, file_error_report, kFunctionName, file, 0u, 0u);
    return size;
})

// Reads from an open file, from the place where it is.
//   In:  r3 file: the description of the file
//        r4 size: how many bytes
//        r5 isQuiet: 1 if nobody is to be told about a problem
//        r6 out: where to put them
//   Out: r3 = 1 if it worked
// (name unconfirmed)
H3_REPLACE_INT(821AE220, file_read_bytes, {
    constexpr uint32_t kFunctionName = 0x8203BAB0;
    const uint32_t file = ctx.r3.u32, size = ctx.r4.u32, isQuiet = ctx.r5.u32, out = ctx.r6.u32;
    GuestFrame frame(ctx, base, 48);
    const uint32_t bytesRead = frame.Address(0);
    const uint32_t handle = Load32(file + kFileHandle);
    Store32(bytesRead, 0);
    uint32_t isDone = 0;
    if (!IsOpen(handle))
        Call(ctx, base, set_last_error_thunk, kNoSuchHandle);
    else if (Call(ctx, base, file_read, handle, out, size, bytesRead, 0u) != 0)
    {
        // Fewer bytes than wanted count as a problem, too
        isDone = Load32(bytesRead) == size ? 1 : 0;
        if (isDone == 0)
            Call(ctx, base, set_last_error_thunk, kEndOfFile);
    }
    // The next reading goes on behind these bytes
    Store32(file + kFilePosition, Load32(file + kFilePosition) + Load32(bytesRead));
    if (isDone == 0)
        Call(ctx, base, file_error_report, kFunctionName, file, 0u, isQuiet);
    return isDone;
})

// Writes into an open file, at the place where it is.
//   In:  r3 file: the description of the file
//        r4 size: how many bytes
//        r5 data: the bytes
//   Out: r3 = 1 if it worked
// (name unconfirmed)
H3_REPLACE_INT(821AE2D8, file_write, {
    constexpr uint32_t kFunctionName = 0x8203BABC;
    const uint32_t file = ctx.r3.u32, size = ctx.r4.u32, data = ctx.r5.u32;
    GuestFrame frame(ctx, base, 48);
    const uint32_t bytesWritten = frame.Address(0);
    const uint32_t handle = Load32(file + kFileHandle);
    Store32(bytesWritten, 0);
    uint32_t isDone = 0;
    // Only if all bytes were written it counts as done; there may be no room left
    if (IsOpen(handle))
        isDone = Call(ctx, base, WriteFile, handle, data, size, bytesWritten, 0u) != 0 && Load32(bytesWritten) == size ? 1 : 0;
    else
        Call(ctx, base, set_last_error_thunk, kNoSuchHandle);
    // The next writing goes on behind these bytes
    Store32(file + kFilePosition, Load32(file + kFilePosition) + Load32(bytesWritten));
    if (isDone == 0)
        Call(ctx, base, file_error_report, kFunctionName, file, 0u, 0u);
    return isDone;
})

// Tells how long a file is without opening it.
//   In:  r3 file: the description of the file
//        r4 out: gets the number of bytes
//   Out: r3 = 1 if it worked
// (name unconfirmed)
H3_REPLACE_INT(821AE380, file_get_size_by_name, {
    constexpr uint32_t kFunctionName = 0x8203BAE8;
    const uint32_t file = ctx.r3.u32, out = ctx.r4.u32;
    GuestFrame frame(ctx, base, 336);
    const uint32_t facts = frame.Address(0), path = frame.Address(48);
    MakePath(ctx, base, file, path);
    // The system tells what it knows about the file; the size is at +32
    if (Call(ctx, base, GetFileAttributesExA, path, 0u, facts) == 0)
    {
        Call(ctx, base, file_error_report, kFunctionName, file, 0u, 0u);
        return 0;
    }
    Store32(out, Load32(facts + 32));
    return 1;
})

// Takes memory for the texts of a language, reads them from the level's file, and checks that they are whole.
//   In:  r3 pack: the texts: {gets where each text begins, 8 bytes for each, +4 gets the letters, +8 how many texts, +12 how many bytes of letters,
//        +16 and +20 where both are in the file, +24 and +44 their check sums, 20 bytes each, +64 gets 1 when they are whole}
//   Out: r3 = 1 if they are whole
// (name unconfirmed)
H3_REPLACE_INT(821BFC48, language_pack_read, {
    const uint32_t pack = ctx.r3.u32;
    GuestFrame frame(ctx, base, 1136);
    // First where each text begins
    const uint32_t offsets = Call(ctx, base, physical_memory_take_piece, 5u, 0u, Load32(pack + 8) << 3, 0u);
    const uint32_t textCount = Load32(pack + 8);
    Store32(pack, offsets);
    const uint32_t offsetBytes = textCount << 3;
    // The disk is read in sectors of 4096 bytes, so the size goes up to the next full one
    const uint32_t offsetSectors = (offsetBytes & 0xFFF) != 0 ? (offsetBytes | 4095) + 1 : offsetBytes;
    Call(ctx, base, cache_file_read, 3u, Load32(pack + 16), offsetSectors, offsets);
    // The same for the letters
    const uint32_t letters = Call(ctx, base, physical_memory_take_piece, 5u, 0u, Load32(pack + 12), 0u);
    const uint32_t letterBytes = Load32(pack + 12);
    Store32(pack + 4, letters);
    const uint32_t letterSectors = (letterBytes & 0xFFF) != 0 ? (letterBytes | 4095) + 1 : letterBytes;
    Call(ctx, base, cache_file_read, 3u, Load32(pack + 20), letterSectors, letters);
    // Does the check sum of each part fit?
    const uint32_t offsetSum = pack + 24;
    const uint32_t areOffsetsWhole = Call(ctx, base, code_read_and_compare, Load32(pack), Load32(pack + 8) << 3, 0u, offsetSum, frame.Address(32));
    const uint32_t letterSum = pack + 44;
    const uint32_t areLettersWhole = Call(ctx, base, code_read_and_compare, Load32(pack + 4), Load32(pack + 12), 0u, letterSum, frame.Address(0));
    if ((uint32_t(uint8_t(areLettersWhole)) & (areOffsetsWhole & 1)) != 0)
    {
        Store32(pack + 64, 1);
        return 1;
    }
    // They are broken. The original makes texts of the check sums for a message, which this version of the game doesn't show
    Call(ctx, base, hash_get_file_name, frame.Address(32), frame.Address(64));
    Call(ctx, base, hash_get_file_name, offsetSum, frame.Address(320));
    Call(ctx, base, hash_get_file_name, frame.Address(0), frame.Address(576));
    Call(ctx, base, hash_get_file_name, letterSum, frame.Address(832));
    return 0;
})

// Reads the head of a user's saved campaign game ("gamestate.hdr", 63896 bytes) from the place where they store things.
//   In:  r3 user: which user
//        r4 out: where to put it
//   Out: r3 = 1 if it worked
// (name unconfirmed)
H3_REPLACE_INT(821E75C8, user_read_saved_game_head, {
    constexpr uint32_t kFileName = 0x8203D23C, kBytes = 0xF998;
    const uint32_t user = ctx.r3.u32, out = ctx.r4.u32;
    GuestFrame frame(ctx, base, 352);
    return ReadFileOfUser(ctx, base, user, out, kFileName, kBytes, frame.Address(16), frame.Address(0));
})

// Reads a user's saved campaign game ("mmiof.bmf", 8257536 bytes: a copy of the whole state of the game) from the place where they store
// things.
//   In:  r3 user: which user
//        r4 out: where to put it
//   Out: r3 = 1 if it worked
// (name unconfirmed)
H3_REPLACE_INT(821E76F8, user_read_saved_game, {
    constexpr uint32_t kFileName = 0x8203D24C, kBytes = 0x7E0000;
    const uint32_t user = ctx.r3.u32, out = ctx.r4.u32;
    GuestFrame frame(ctx, base, 352);
    return ReadFileOfUser(ctx, base, user, out, kFileName, kBytes, frame.Address(16), frame.Address(0));
})

// Opens a stored file, and reads and checks its head.
//   In:  r3 file: the description of the file
//        r4 head: gets the head
//   Out: r3 = 1 if it worked
// (name unconfirmed)
H3_REPLACE_INT(821E82E8, stored_file_read_head, {
    const uint32_t file = ctx.r3.u32, head = ctx.r4.u32;
    GuestFrame frame(ctx, base, 48);
    const uint32_t isOpened = Call(ctx, base, file_open, file, 1u, frame.Address(0));
    if (!True(isOpened))
        return 0;
    // Somebody may have changed the file from outside, so its head is checked before it is used
    const uint32_t isRead = Call(ctx, base, stored_file_head_read, file, head);
    const uint32_t isRight = True(isRead) ? Call(ctx, base, film_head_is_in_order, head) : 0;
    Call(ctx, base, file_close, file);
    return True(isRight) ? 1 : 0;
})

// Opens a stored file and puts another head into it.
//   In:  r3 file: the description of the file
//        r4 head: the new head
//        r5 kind: what kind of file
//   Out: r3 = 1 if it worked
// (name unconfirmed)
H3_REPLACE_INT(821E8370, stored_file_write_head_to, {
    const uint32_t file = ctx.r3.u32, head = ctx.r4.u32, kind = ctx.r5.u32;
    GuestFrame frame(ctx, base, 48);
    // For reading and writing, because the check sum is made anew
    const uint32_t isOpened = Call(ctx, base, file_open, file, 3u, frame.Address(0));
    if (True(isOpened))
    {
        const uint32_t isWritten = Call(ctx, base, stored_file_head_replace, file, head, kind);
        Call(ctx, base, file_close, file);
        return isWritten;
    }
    return 0;
})

// Puts the names of a new head into a stored set of rules or a stored map as well, where they are written a second time.
//   In:  r3 file: the description of the open file
//        r4 the head
//        r5 kind: what kind of file
//   Out: r3 = 1 if it worked
// (name unconfirmed)
H3_REPLACE_INT(821EAB50, stored_file_change_head, {
    constexpr uint32_t kMap = 1, kFirstRules = 3, kLastRules = 11;  // kinds of files
    constexpr uint32_t kRulesBytes = 956, kRulesLetters = 0x6D707672, kRulesVersion = 3;  // "mpvr"
    constexpr uint32_t kMapBytes = 0xE1F0, kMapLetters = 0x6D617076, kMapVersion = 12;  // "mapv"
    const uint32_t file = ctx.r3.u32, head = ctx.r4.u32, kind = ctx.r5.u32;
    GuestFrame frame(ctx, base, 64);
    const uint32_t sizeAt = frame.Address(0);
    // A map that was changed in Forge: it holds the names once more, behind the head
    if (kind == kMap)
        return ChangeStoredFile(ctx, base, file, kMapBytes, kMapLetters, kMapVersion, sizeAt,
            [&](uint32_t map) { Call(ctx, base, map_variant_copy_details_cleanly, map + 328, head); });
    // Films and pictures have nothing more to change
    if (int32_t(kind) < int32_t(kFirstRules) || int32_t(kind) > int32_t(kLastRules))
        return 1;
    // The rules of a kind of game: they hold the names and the kind once more
    return ChangeStoredFile(ctx, base, file, kRulesBytes, kRulesLetters, kRulesVersion, sizeAt, [&](uint32_t rules) {
        Call(ctx, base, game_rules_set_kind, rules + 324, Load32(head + 228));
        Store16(rules + 752, uint32_t(Load16(rules + 752)) & ~1u);
        Call(ctx, base, game_names_copy, rules + 328, head);
    });
})

// Begins to copy a piece of a film ("cache1:\\sf_snippet.film") to a new file, beside the game: the game goes on while another thread
// copies.
//   In:  r4 target: the path of the new file
//        in r1+100: the details of the work; r1+116: where a 1 is put when it is done; r1+124 and r1+132: get the handles of the old and the new file
//   Out: r3 = the work, or kNone
// (name unconfirmed)
H3_REPLACE_INT(821ED3E0, stored_file_copy_begin, {
    constexpr uint32_t kSnippetFile = 0x82040AF8, kCopyWork = 0x821EA650;
    constexpr uint32_t kReadWriteAndClose = 9, kImportance = 8;
    // The caller's stack holds the other arguments
    const uint32_t details = Load32(ctx.r1.u32 + 100), doneAt = Load32(ctx.r1.u32 + 116);
    const uint32_t sourceHandleAt = Load32(ctx.r1.u32 + 124), targetHandleAt = Load32(ctx.r1.u32 + 132);
    const uint32_t targetPath = ctx.r4.u32;
    GuestFrame frame(ctx, base, 624);
    const uint32_t problem = frame.Address(0), target = frame.Address(16), source = frame.Address(288);
    Store32(sourceHandleAt, 0);
    Store32(targetHandleAt, 0);
    Call(ctx, base, file_reference_make, source, kSnippetFile, 0u);
    Call(ctx, base, file_reference_make, target, targetPath, 0u);
    // The new file isn't there yet: make it, with its folders
    uint32_t isMade = 0;
    if (!True(Call(ctx, base, file_exists, target)))
    {
        Call(ctx, base, folder_make_all, target);
        isMade = Call(ctx, base, file_create, target);
    }
    // Open the old one for reading and the new one for writing
    if (True(Call(ctx, base, file_open, source, 1u, problem)))
    {
        if (True(Call(ctx, base, file_open, target, 2u, problem)))
        {
            Store32(sourceHandleAt, Load32(source + kFileHandle));
            if (Load32(sourceHandleAt) != 0)
                Store32(targetHandleAt, Load32(target + kFileHandle));
            // Both are open: the thread for files does the rest
            if (IsOpen(Load32(source + kFileHandle)) && IsOpen(Load32(target + kFileHandle)))
            {
                const uint32_t work = Call(ctx, base, file_work_add, kReadWriteAndClose, details, kImportance, kCopyWork, doneAt, 1u);
                if (work != kNone)
                    return work;
            }
            // It didn't work: put everything back
            Call(ctx, base, file_close, target);
        }
        Call(ctx, base, file_close, source);
    }
    if (True(isMade))
        Call(ctx, base, file_delete, target);
    return kNone;
})

// Reads the next part of a file into the store of a writer, and stays at the same place in the file.
//   In:  r3 writer: {file, store, size, used}
//   Out: r3 = 1 if it worked
// (name unconfirmed)
H3_REPLACE_INT(82205DB8, file_writer_load_block, {
    const uint32_t writer = ctx.r3.u32;
    GuestFrame frame(ctx, base, 48);
    uint32_t isDone = 1, bytesRead = 0;
    // At the end of the file there is nothing to read
    const uint32_t position = Load32(Load32(writer) + kFilePosition);
    if (position != Call(ctx, base, file_get_size, Load32(writer)))
    {
        // Read as much as the store holds, but not more than the whole file has
        const uint32_t file = Load32(writer);
        const uint32_t before = Load32(file + kFilePosition);
        const uint32_t size = Call(ctx, base, file_get_size, file);
        const uint32_t storeSize = Load32(writer + 8);
        bytesRead = size > storeSize ? storeSize : Call(ctx, base, file_get_size, Load32(writer));
        const uint32_t isRead = Call(ctx, base, file_read_bytes, Load32(writer), bytesRead, 1u, Load32(writer + 4));
        // Back to where it was: the store is written there later
        const uint32_t isBack = True(isRead) ? Call(ctx, base, file_set_position, Load32(writer), before, 1u) : 0;
        isDone = True(isBack) ? 1 : 0;
    }
    // As many bytes as weren't read become 0. (The original clears them at the beginning of the store, not behind what was read)
    Call(ctx, base, memory_fill, Load32(writer + 4), 0u, Load32(writer + 8) - bytesRead);
    return isDone;
})

// Stops the short film (movie) that runs and frees its memory.
//   Out: r3 = what the last function leaves
// (name unconfirmed)
H3_REPLACE_INT(8220EEE0, bink_stop_and_free, {
    constexpr uint32_t kMemory = 0x829E7E4C, kMemorySize = 0x829E7E50;
    GuestFrame frame(ctx, base, 288);
    Store8(frame.Address(0), 0);
    Call(ctx, base, film_take_description, kMoviePlayer, frame.Address(0));
    const uint32_t stopped = Call(ctx, base, film_stop);
    // Give back its memory, if it had some
    if (Load32(kMemorySize) == 0)
        return stopped;
    const uint32_t freed = Call(ctx, base, big_memory_release, 1u, Load32(kMemory));
    Store32(kMemory, 0);
    Store32(kMemorySize, 0);
    return freed;
})

// Begins to play a short film (movie) from the disk, the file "d:\bink\name_60.bik".
//   In:  r3 name: its name
//   Out: r3 = nothing of use
H3_REPLACE_INT(82210048, play_bink_movie, {
    constexpr uint32_t kPathFormat = 0x8204E048, kOptions = 30, kPicturesPerSecond = 60;
    const uint32_t name = ctx.r3.u32;
    GuestFrame frame(ctx, base, 272);
    const uint32_t path = frame.Address(0);
    Store8(path, 0);
    Call(ctx, base, text_print_256, path, kPathFormat, name, kPicturesPerSecond);
    // One that runs already ends first
    const auto OneRuns = [] { return Load8(kMoviesAreReady) != 0 && Load8(kMovieRuns) != 0; };
    if (OneRuns())
        Call(ctx, base, movie_end);
    if (OneRuns())
        return ctx.r3.u32;
    // Load it, and begin
    const uint32_t isNext = Call(ctx, base, predict_bink_movie_from_tag, path, kNone, kOptions);
    if (!True(isNext))
        return isNext;
    Call(ctx, base, film_begin_loading);
    Store32(kMovieIsWanted, 1);
    return Call(ctx, base, movie_begin, kOptions);
})

// Ends the sending of a file to the server of the makers of the game (file_upload_begin): closes the file and lets it go.
//   In:  r3 session: the console's network services {.., +312 the request, .., +3016 the user, +3020 1 while a file is sent, .., +3300 which stored
//        file, +3304 the file}
//   Out: r3 = nothing of use
// (name unconfirmed)
H3_REPLACE_INT(822110C8, file_upload_end, {
    const uint32_t session = ctx.r3.u32;
    GuestFrame frame(ctx, base, 32);
    if (Load32(session + 3020) != 1)
        return session;
    // The request ends first; it still reads the file
    Call(ctx, base, wanted_file_end, session + 312);
    if (Load32(session + 3300) != kNone)
    {
        const uint32_t user = Load32(session + 3016);
        Call(ctx, base, file_close, session + 3304);
        // Is the user still there, and the place where they store things? (The original asks for the place twice)
        const uint32_t userOffset = user * 2512;
        const uint32_t files = uint32_t(int32_t(userOffset) / 2512) * 672 + kStoredFiles;
        if (True(Call(ctx, base, user_is_present, userOffset + kConsoleUsers)) && True(Call(ctx, base, allocation_is_live, files))
            && True(Call(ctx, base, allocation_is_live, files)))
            Call(ctx, base, content_file_let_go, files, Load32(session + 3300), 1u);
        Store32(session + 3300, kNone);
    }
    Store32(session + 3020, 0);
    return ctx.r3.u32;
})

// Gives the achievements for reaching enough points in a mission of the campaign.
//   In:  r3: only given back when nothing is to be done
//   Out: r3 = nothing of use
// (name unconfirmed)
H3_REPLACE_INT(82218F58, campaign_check_score_achievements, {
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 128);
    // Only in a campaign game where points are counted (two bits can turn that off while playing), and not in a film
    if (Load8(TlsSlot(ctx, kGame) + 338) == 0 || (Load32(TlsSlot(ctx, tls::kCampaignScore) + 9260) & 0x30) != 0)
        return ctx.r3.u32;
    const uint32_t isFilm = Call(ctx, base, game_is_playback);
    if (True(isFilm))
        return isFilm;
    // How many points does the level ask for? It is in the level's settings for points
    const uint32_t scenario = Load32(kScenario);
    const uint32_t scoring = Load32(scenario + 1904) != 0 ? Load32(scenario + 1908) : 0;
    Store32(frame.Address(0), 0);
    if (scoring != 0)
        Store32(frame.Address(0), ToWhole(Real(scoring + 12)));
    const uint32_t pointsNeeded = Load32(frame.Address(0));

    // The achievement of each mission. The first and the last one have none
    uint32_t achievement = kNone;
    const uint32_t map = Load32(TlsSlot(ctx, kGame) + 48);
    if (map != kNone)
    {
        constexpr uint32_t kMissions = 11, kFirstAchievement = 13;
        const uint32_t campaign = Load32(TlsSlot(ctx, kGame) + 44), achievements = frame.Address(16);
        Store32(achievements, kNone);
        Store32(achievements + (kMissions - 1) * 4, kNone);
        for (uint32_t i = 1; i < kMissions - 1; ++i)
            Store32(achievements + i * 4, kFirstAchievement + i - 1);
        const int32_t mission = int16_t(Call(ctx, base, campaign_get_index_of_level, campaign, map));
        if (mission >= 0 && mission < int32_t(kMissions))
            achievement = Load32(achievements + uint32_t(mission) * 4);
    }
    if (int32_t(pointsNeeded) <= 0 || achievement == kNone)
        return ctx.r3.u32;

    // Every player at this console with enough points gets it
    uint32_t user = 0;
    do
    {
        const uint32_t isPresent = Call(ctx, base, user_is_present, user * 2512 + kConsoleUsers);
        const uint32_t player = True(isPresent) ? Load32(TlsSlot(ctx, tls::kPlayerMappingGlobals) + 36 + user * 4) : kNone;
        if (player != kNone)
        {
            const uint32_t points = Call(ctx, base, campaign_points_find_player, TlsSlot(ctx, tls::kCampaignScore), player, 1u);
            if (points != 0 && int32_t(Load32(points + 1004)) >= int32_t(pointsNeeded))
                Call(ctx, base, user_unlock_achievement, user, achievement, 0u);
        }
        user = NextUser(user);
    } while (user != kNone);
    return ctx.r3.u32;
})

// Adds a triangle to what a moving body can touch. The body has a height and a radius, so each corner becomes a ball, each edge a rod, and
// the triangle a thick wall.
//   In:  r3 list: gets the shapes
//        r4 material: handed on
//        r5 triangle: the triangle {its plane, .., +32 the three corners}
//        f2 height: how high the body is
//        f3 radius: how wide it is
//   Out: r3 = what the last function leaves
// (name unconfirmed)
H3_REPLACE_INT(82226D10, soft_ceiling_add_triangle, {
    const double radius = ctx.f3.f64;
    const double height = ctx.f2.f64;
    const uint32_t list = ctx.r3.u32, material = ctx.r4.u32, triangle = ctx.r5.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 176);
    constexpr uint32_t kCorners = 3, kCornerBytes = 12;
    const uint32_t corners = triangle + 32;
    // (Each shape needs more arguments than fit into the registers. The rest goes over the stack: the list, and marks that say "no object")
    const uint32_t direction = frame.Address(48);
    // A ball around each corner
    for (uint32_t i = 0; i < kCorners; ++i)
    {
        Store32(frame.Address(20), list);
        Store16(frame.Address(14), kNone);
        Store8(frame.Address(7), 0);
        ctx.f1.f64 = height;
        ctx.f2.f64 = radius;
        Call(ctx, base, collision_shape_add_ball, corners + i * kCornerBytes, 0u, 0u, kNone, kNone, material, kNone, 0u);
    }
    // A rod along each edge, from one corner to the next; after the last one comes the first one again
    for (uint32_t i = 0; i < kCorners; ++i)
    {
        const uint32_t from = corners + i * kCornerBytes, to = corners + (i + 1) % kCorners * kCornerBytes;
        Store32(frame.Address(28), list);
        Store16(frame.Address(22), kNone);
        Store8(frame.Address(15), 0);
        Store8(frame.Address(7), 0);
        for (uint32_t axis = 0; axis < 12; axis += 4)
            StoreFloat(direction + axis, Single(Real(to + axis) - Real(from + axis)));
        ctx.f1.f64 = height;
        ctx.f2.f64 = radius;
        Call(ctx, base, collision_shape_add_pillar, from, direction, 0u, 0u, kNone, kNone, material, kNone);
    }
    // A wall for the triangle itself
    Store32(frame.Address(36), list);
    Store16(frame.Address(30), kNone);
    Store8(frame.Address(23), 0);
    Store8(frame.Address(15), 0);
    Store32(frame.Address(4), kNone);
    ctx.f1.f64 = height;
    ctx.f2.f64 = radius;
    return Call(ctx, base, collision_shape_add_wall, kCorners, corners, triangle, 0u, 0u, kNone, kNone, material);
})

// Writes the pieces of memory that belong into a crash file: those that were noted, those of the loaded programs, and those that the
// process itself names. First a list with the place of each, then the memory.
//   In:  r3 writer: what writes the crash file
//   Out: r3 = 1 if it worked
// (name unconfirmed)
H3_REPLACE_INT(822A84E8, crash_file_write_memory_and_pieces, {
    constexpr uint32_t kMemoryList = 5, kEntryBytes = 16;
    const uint32_t writer = ctx.r3.u32;
    GuestFrame frame(ctx, base, 64);
    const uint32_t programsAt = frame.Address(0), othersAt = frame.Address(4), piecesAt = frame.Address(8);
    Store32(othersAt, 0);
    Store32(programsAt, 0);
    Store32(piecesAt, 0);
    const uint32_t isOpen = CallMethod(ctx, base, Load32(writer), 8);
    if (!True(isOpen) || Load32(writer + 12) == 0)
        return 0;
    // The part begins with a list that says where each piece is: how many, then 16 bytes for each
    const uint32_t pieceCount = CountPieces(ctx, base, writer, programsAt, othersAt, piecesAt);
    NotePart(ctx, base, writer, kMemoryList, pieceCount * kEntryBytes + 4);
    uint32_t isFine = Call(ctx, base, minidump_write_word, writer, pieceCount);
    // Behind the list come the pieces: those that were noted, those of the programs, and those that the process itself names
    const uint32_t noted = CallMethod(ctx, base, Load32(writer), 20) + pieceCount * kEntryBytes;
    if (True(isFine))
        isFine = Call(ctx, base, minidump_write_memory_places, writer, noted);
    const uint32_t ofPrograms = noted + Call(ctx, base, crash_file_get_pieces_size, writer);
    if (True(isFine))
        isFine = Call(ctx, base, minidump_write_module_memory_places, writer, ofPrograms, Load32(programsAt));
    const uint32_t others = ofPrograms + Call(ctx, base, crash_file_get_modules_size, writer, Load32(programsAt));
    if (True(isFine))
        isFine = Call(ctx, base, minidump_write_other_memory_places, writer, others);
    // Now the memory itself, in the same order
    if (True(isFine))
        isFine = Call(ctx, base, crash_file_write_pieces, writer);
    if (True(isFine))
        isFine = Call(ctx, base, minidump_write_module_memory, writer, Load32(programsAt));
    if (True(isFine))
        isFine = Call(ctx, base, minidump_write_other_memory, writer, Load32(othersAt));
    return True(isFine) ? 1 : 0;
})

// Writes the same pieces of memory in the newer form for very large files, where all memory comes at the end of the file.
//   In:  r3 writer: what writes the crash file
//   Out: r3 = 1 if it worked
// (name unconfirmed)
H3_REPLACE_INT(822A8798, crash_file_write_memory_64, {
    constexpr uint32_t kMemoryList64 = 9, kEntryBytes = 16;
    const uint32_t writer = ctx.r3.u32;
    GuestFrame frame(ctx, base, 64);
    const uint32_t programsAt = frame.Address(0), othersAt = frame.Address(4), piecesAt = frame.Address(8);
    Store32(othersAt, 0);
    Store32(programsAt, 0);
    Store32(piecesAt, 0);
    const uint32_t isOpen = CallMethod(ctx, base, Load32(writer), 8);
    if (!True(isOpen) || Load32(writer + 12) == 0)
        return 0;
    // The part begins with a list: how many pieces, where the first one is in the file, then 16 bytes for each, its address and its size. The
    // pieces come one after another, so that nothing else has to be said
    const uint32_t pieceCount = CountPieces(ctx, base, writer, programsAt, othersAt, piecesAt);
    NotePart(ctx, base, writer, kMemoryList64, (pieceCount + 1) * kEntryBytes);
    uint32_t isFine = Call(ctx, base, minidump_write_long, writer, pieceCount);
    const uint32_t start = CallMethod(ctx, base, Load32(writer), 20);
    if (True(isFine))
        isFine = Call(ctx, base, minidump_write_long, writer, start + pieceCount * kEntryBytes + 8);
    if (True(isFine))
        isFine = Call(ctx, base, minidump_write_memory_places_64, writer);
    Call(ctx, base, crash_file_get_pieces_size, writer);  // (nobody uses the answer here)
    if (True(isFine))
        isFine = Call(ctx, base, minidump_write_module_memory_places_64, writer, Load32(programsAt));
    if (True(isFine))
        isFine = Call(ctx, base, minidump_write_other_memory_places_64, writer);
    // Now the memory itself, in the same order
    if (True(isFine))
        isFine = Call(ctx, base, crash_file_write_pieces, writer);
    if (True(isFine))
        isFine = Call(ctx, base, minidump_write_module_memory, writer, Load32(programsAt));
    if (True(isFine))
        isFine = Call(ctx, base, minidump_write_other_memory, writer, Load32(othersAt));
    return True(isFine) ? 1 : 0;
})

// Tells what kind of value a setting of the rules for multiplayer has.
//   In:  r3 setting: the number of the setting, 0 to 620
//   Out: r3 = 1 for the name and the description of a set of rules, 0 for the others, or kNone if there is no such setting
// (name unconfirmed)
H3_REPLACE_INT(821C3138, setting_get_value_kind, {
    const uint32_t setting = ctx.r3.u32;
    if (setting > 620)
        return kNone;
    // The first of each pair: a name, and a description right behind it
    for (const uint32_t first : { 22u, 52u, 67u, 75u, 96u, 117u, 156u, 189u, 222u, 254u,
             275u, 296u, 317u, 347u, 373u, 394u, 431u, 452u, 473u, 509u, 530u, 555u, 585u, 606u })
    {
        if (setting == first || setting == first + 1)
            return 1;
    }
    return 0;
})
