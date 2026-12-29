// Functions for paths of files, and for the loader that brings the data of a level from the disc while the game runs.
//
// They call other functions of the game or change its memory, in the same order as the original.
// H3Native/README.md explains how to read these functions; names are guesses.

#include "cseries/whole_numbers.h"
#include "objects/call_helpers.h"
#include "replace.h"
#include "types/variables_levels.h"
#include "types/variables_program.h"

#include <algorithm>
#include <bit>
#include <cmath>
#include <cstdint>

H3_GAME_FUNCTION(82081FF0, csstrstr);
H3_GAME_FUNCTION(82082070, csstrncpy);
H3_GAME_FUNCTION(82087AF0, tag_get);
H3_GAME_FUNCTION(8219A6C0, text_append);
H3_GAME_FUNCTION(821A9940, main_idle);
H3_GAME_FUNCTION(821AD5B0, file_create);
H3_GAME_FUNCTION(821AD930, file_exists);
H3_GAME_FUNCTION(821AE838, path_add_part);
H3_GAME_FUNCTION(821AE8C8, path_remove_last_part);
H3_GAME_FUNCTION(821AE928, path_split);
H3_GAME_FUNCTION(821AEA50, path_make_full);
H3_GAME_FUNCTION(821AEC40, file_reference_make);
H3_GAME_FUNCTION(821AECC0, file_reference_set_name);
H3_GAME_FUNCTION(821AED20, file_reference_get_path);
H3_GAME_FUNCTION(821AF2C8, output_choose);
H3_GAME_FUNCTION(821AF5E0, kept_blocks_find);
H3_GAME_FUNCTION(821AF798, kept_blocks_add);
H3_GAME_FUNCTION(821B0230, level_data_loader_clear_members);
H3_GAME_FUNCTION(821B1B68, level_get_shared_files);
H3_GAME_FUNCTION(821B1C80, data_store_open_map);
H3_GAME_FUNCTION(821B3270, resource_mark_with_dependents);
H3_GAME_FUNCTION(821B3368, level_get_open_file);
H3_GAME_FUNCTION(821B44A0, packed_reader_make);
H3_GAME_FUNCTION(821EC160, data_make);
H3_GAME_FUNCTION(821EC580, piece_store_reset);
H3_GAME_FUNCTION(821EC680, data_new_at_index);
H3_GAME_FUNCTION(8221ABB8, loader_read_blocks);
H3_GAME_FUNCTION(8221BED8, joined_table_has);
H3_GAME_FUNCTION(8221BFD8, joined_table_get_handle);
H3_GAME_FUNCTION(8221C278, joined_table_get_entry);
H3_GAME_FUNCTION(8221C388, joined_table_get_by_handle);
H3_GAME_FUNCTION(8221C490, list_pair_first_get);
H3_GAME_FUNCTION(8221C4F8, list_pair_second_get);
H3_GAME_FUNCTION(8221C6E8, resource_loader_begin_level);
H3_GAME_FUNCTION(8221FE50, tag_goes_with_its_users);
H3_GAME_FUNCTION(82582530, CloseHandle);
H3_GAME_FUNCTION(8258E5C0, memory_fill);  // memset

namespace
{
    using namespace h3::native::objects::call_helpers;
    using namespace h3::native::cseries::whole_numbers;
    using namespace h3::native::vars;
    namespace objects = h3::native::objects;
    namespace ppc = h3::native::cseries::ppc;
    using h3::native::Call;
    using h3::native::GuestFrame;
    using objects::Load16;
    using objects::Load32;
    using objects::Load8;
    using objects::ShiftBit;

    constexpr uint8_t kBackslash = '\\', kDot = '.';
    constexpr uint32_t kPathSize = 256;

    // Where the end of a text is
    uint32_t EndOf(uint32_t text)
    {
        while (Load8(text) != 0)
            ++text;
        return text;
    }

    // In the object that loads the data of a level. The data of a level lies in blocks (88 bytes for each: {.., +4 (2 bytes) in which file, +6
    // (2 bytes) its number there, .., +16 how large it is, .., +24 its check sum, 20 bytes, .., +84 (2 bytes) how many use it, ..})
    constexpr uint32_t kOtherFile = 80;             // a file besides those that the level names
    constexpr uint32_t kOpenFiles = 0x2B0BC;        // the level's own file, and the three that levels share: numbers in the table of open files
    constexpr uint32_t kFileCount = 0x2B0CC, kOpenFileTable = 0x2B0D0;
    constexpr uint32_t kBlocks = 0x2B0F4;           // three tables that are used as one: the level's own blocks, and those of two others
    constexpr uint32_t kKeptBlocks = 0x2B30C;       // those that still lie in memory
    constexpr uint32_t kSharedFileSize = 264;       // {the path, 256 letters, +256 (2 bytes) its first block, +258 (2 bytes) marks, ..}
    constexpr uint32_t kOpenFileSize = 28;          // {.., +4 the file, .., +16 the check sums of its blocks or 0, +20 where it begins, ..}

    // The number of an open file. file: -1 the level itself, 0 to 2 one that it shares with others, 3 or -2 the one besides
    uint32_t OpenFileOf(uint32_t loader, uint32_t file)
    {
        return file == 0xFFFFFFFE || file == 3 ? Load32(loader + kOtherFile) : Load32(loader + kOpenFiles + (file + 1) * 4);
    }
    // How many blocks there are in all three tables
    int32_t CountBlocks(uint32_t tables)
    {
        const uint32_t own = Load32(tables), second = Load32(Load32(tables + 4)), third = Load32(Load32(tables + 8));
        return int32_t(Load32(own + 8) + Load32(second + 32) + Load32(third + 60));
    }

    // Rounds a number up to a multiple of 2 to the power of `power`
    uint32_t RoundUp(uint32_t number, uint32_t power) { return (number + ShiftBit(power) - 1) & ShiftLeft(kNone, power); }
}

// Begins to look for all files in a folder.
//   In:  r3 search: the state of the search
//        r4 flags: how to search
//        r5 the folder, as a description of a file
//        r6 pattern: what the names must look like
//   Out: r3 = where the pattern was copied to
H3_REPLACE_INT(821AE418, file_search_begin, {
    const uint32_t search = ctx.r3.u32, flags = ctx.r4.u32, folder = ctx.r5.u32, pattern = ctx.r6.u32;
    GuestFrame frame(ctx, base, 48);
    constexpr uint32_t kDepth = 4, kDrive = 6, kFolder = 8, kPattern = 264, kHandles = 520, kMostDepth = 16;
    // Up to 16 folders inside of each other; none is open yet
    FillWords(search + kHandles, kNone, kMostDepth);
    Store32(search, flags);
    Store16(search + kDepth, 0);
    Store16(search + kDrive, Load16(folder + 6));
    // Copies of the folder's path and of the pattern, because the search goes on later
    Call(ctx, base, csstrncpy, search + kFolder, folder + 8, kPathSize);
    Store8(search + kFolder + kPathSize - 1, 0);
    Call(ctx, base, csstrncpy, search + kPattern, pattern, kPathSize);
    Store8(search + kPattern + kPathSize - 1, 0);
    return search + kPattern;
})

// Ends the search for files: closes all folders that are still open.
//   In:  r3 search: the state of the search
H3_REPLACE_INT(821AE4A0, file_search_end, {
    const uint32_t search = ctx.r3.u32;
    GuestFrame frame(ctx, base, 48);
    constexpr uint32_t kDepth = 4, kHandles = 520;
    const int32_t depth = Short(search + kDepth);
    if (depth < 0)
        return search;
    // From the innermost folder outwards
    for (int32_t level = depth; level >= 0; --level)
    {
        const uint32_t handleAt = search + kHandles + uint32_t(level) * 4, handle = Load32(handleAt);
        if (handle != 0 && handle != kNone)
        {
            Call(ctx, base, CloseHandle, handle);
            Store32(handleAt, kNone);
        }
    }
    return ctx.r3.u32;
})

// Adds a folder or a file name to a path, with a backslash between them. A path has at most 256 letters.
//   In:  r3 the path
//        r5 part: what to add
//   Out: r3 = where the added part begins
H3_REPLACE_INT(821AE838, path_add_part, {
    const uint32_t path = ctx.r3.u32, part = ctx.r5.u32;
    GuestFrame frame(ctx, base, 32);
    if (Load8(part) == 0)
        return path;
    uint32_t end = EndOf(path);
    // One backslash is enough
    if (end != path && Load8(end - 1) != kBackslash)
    {
        Store8(end, kBackslash);
        Store8(end + 1, 0);
        ++end;
    }
    // Only as many letters as still fit; the last one is always the end
    Call(ctx, base, csstrncpy, end, part, path + kPathSize - end);
    Store8(path + kPathSize - 1, 0);
    return end;
})

// Cuts the last part of a path off, together with its backslash.
//   In:  r3 the path
H3_REPLACE_INT(821AE8C8, path_remove_last_part, {
    const uint32_t path = ctx.r3.u32;
    // Go back to the last backslash, and end the path there. If there is none, nothing is left
    int32_t at = int16_t(EndOf(path) - path);
    while (at > 0 && Load8(path + uint32_t(at)) != kBackslash)
        --at;
    Store8(path + uint32_t(at), 0);
    return ctx.r3.u32;
})

// Finds the parts of a path: folders, the last folder, file name, and ending. It writes a 0 between them, so the path itself is changed.
//   In:  r3 the path
//        r4 foldersOut: gets where the folders begin
//        r5 lastFolderOut: gets where the last folder begins
//        r6 nameOut: gets where the file name begins
//        r7 endingOut: gets where the ending begins
//        r8 hasName: 1 if the last part is a file, 0 if it is a folder
H3_REPLACE_INT(821AE928, path_split, {
    const uint32_t path = ctx.r3.u32, foldersOut = ctx.r4.u32, lastFolderOut = ctx.r5.u32, nameOut = ctx.r6.u32, endingOut = ctx.r7.u32;
    const uint32_t hasName = ctx.r8.u32;
    const uint32_t end = EndOf(path);
    const auto IsEmpty = [](uint32_t textAt) { return Load8(Load32(textAt)) == 0; };
    // None found so far: all are empty
    for (const uint32_t out : {foldersOut, lastFolderOut, nameOut, endingOut})
        Store32(out, end);
    // Go from the end to the front
    for (uint32_t at = end; int32_t(at - path) > 0; --at)
    {
        const uint32_t letter = Load8(at);
        if (letter == kDot && True(hasName) && IsEmpty(nameOut) && IsEmpty(endingOut))
        {
            // Behind the last dot is the ending, such as "map"
            Store8(at, 0);
            Store32(endingOut, at + 1);
        }
        else if (letter == kBackslash && True(hasName) && IsEmpty(nameOut))
        {
            // Behind the last backslash is the name
            Store8(at, 0);
            Store32(nameOut, at + 1);
        }
        else if (letter == kBackslash && IsEmpty(lastFolderOut))
            Store32(lastFolderOut, at + 1);
    }
    // No backslash: all of it is the name of a file. Otherwise the folders begin at the front
    if (True(hasName) && IsEmpty(nameOut))
        Store32(nameOut, path);
    else if (Load32(nameOut) != path)
        Store32(foldersOut, path);
    return ctx.r3.u32;
})

// Puts the drive in front of a path, if it has none: the game's disc.
//   In:  r4 the path
//        r5 out: where to put the full path
//        r6 size: how many letters fit there
//   Out: r3 = where the path begins in it
H3_REPLACE_INT(821AEA50, path_make_full, {
    const uint32_t path = ctx.r4.u32, out = ctx.r5.u32, size = ctx.r6.u32;
    GuestFrame frame(ctx, base, 48);
    constexpr uint32_t kBehindDrive = 0x82000AE4, kDisc = 0x82021340;  // ":\" and "d:\"
    Store8(out, 0);
    // Does it have a drive already? (0 = not found)
    if (Call(ctx, base, csstrstr, path, kBehindDrive) <= path)
    {
        Call(ctx, base, csstrncpy, out, kDisc, size);
        Store8(out + size - 1, 0);
    }
    return Call(ctx, base, text_append, out, path, size);
})

// Makes the description of a file or folder from a path. The game uses such descriptions for everything that it does with files.
//   In:  r3 file: where to put it, 272 bytes: {'filo', bits, which drive, the path, .., the handle}
//        r4 the path
//        r5 isFolder: 1 for a folder
H3_REPLACE_INT(821AEC40, file_reference_make, {
    const uint32_t file = ctx.r3.u32, path = ctx.r4.u32, isFolder = ctx.r5.u32;
    GuestFrame frame(ctx, base, 32);
    constexpr uint32_t kSize = 272, kMark = 0x66696C6F, kDrive = 6, kPath = 8, kHandle = 264;  // "filo"
    Call(ctx, base, memory_fill, file, 0u, kSize);
    Store32(file, kMark);
    Store16(file + kDrive, kNone);
    Store32(file + kHandle, kNone);
    // A file has a name behind its folders, a folder hasn't
    if (True(isFolder))
        Call(ctx, base, path_add_part, file + kPath, 0u, path);
    else
        Call(ctx, base, file_reference_set_name, file, path);
    return file;
})

// Sets the file name in the description of a file. If it has one already, that goes away.
//   In:  r3 file: the description
//        r4 name: the new name
// (name unconfirmed)
H3_REPLACE_INT(821AECC0, file_reference_set_name, {
    const uint32_t file = ctx.r3.u32, name = ctx.r4.u32;
    GuestFrame frame(ctx, base, 16);
    constexpr uint32_t kMarks = 4, kHasName = 1, kPath = 8;
    if ((Load16(file + kMarks) & kHasName) != 0)
        Call(ctx, base, path_remove_last_part, file + kPath);
    // Now the path is only folders, so the new name comes behind them
    Call(ctx, base, path_add_part, file + kPath, 0u, name);
    Store16(file + kMarks, Load16(file + kMarks) | kHasName);
    return file;
})

// Gives the path of a file, or only some of its parts.
//   In:  r3 file: the description of the file
//        r4 parts: which: 1 the folders, 2 the last folder, 4 the name, 8 the ending
//        r5 out: where to put it, 256 letters
//   Out: r3 = the same as argument 3
H3_REPLACE_INT(821AED20, file_reference_get_path, {
    const uint32_t file = ctx.r3.u32, parts = ctx.r4.u32, out = ctx.r5.u32;
    GuestFrame frame(ctx, base, 320);
    Store8(frame.Address(16), 0);
    // Begin with everything 0
    Call(ctx, base, memory_fill, frame.Address(17), 0u, 255u);
    Call(ctx, base, path_make_full, uint32_t(Load16(file + 6)), file + 8, frame.Address(16), 256u);
    // Split it into its parts
    Call(ctx, base, path_split, frame.Address(16), frame.Address(4), frame.Address(12), frame.Address(0), frame.Address(8),
        uint32_t(Load16(file + 4)) & 1);
    Store8(out, 0);
    // Put the wanted ones together
    if ((parts & 1) != 0)
        Call(ctx, base, path_add_part, out, 0u, Load32(frame.Address(4)));
    if ((parts & 2) != 0)
        Call(ctx, base, path_add_part, out, 0u, Load32(frame.Address(12)));
    if ((parts & 4) != 0)
        Call(ctx, base, path_add_part, out, 0u, Load32(frame.Address(0)));
    // The ending comes after a dot
    if ((parts & 8) != 0)
    {
        const uint32_t ending = Load32(frame.Address(8));
        if (Load8(ending) != 0)
        {
            uint32_t letterAt = out;
            do
            {
                letterAt = letterAt + 1;
            } while (Load8(letterAt - 1) != 0);
            const uint32_t lengthAndOne = letterAt - out;
            const uint32_t length = lengthAndOne - 1;
            const uint32_t end = length + out;
            uint32_t target = end;
            uint32_t used = length;
            if (end != out)
            {
                Store8(end, 46);
                Store8(end + 1, 0);
                const uint32_t afterDot = end + 1;
                target = afterDot;
                used = lengthAndOne;
            }
            const uint32_t room = 256 - used;
            Call(ctx, base, csstrncpy, target, ending, room);
            Store8(room + target - 1, 0);
        }
    }
    return out;
})

// Makes a folder, and before that all the folders that it is in, as far as they don't exist.
//   In:  r3 folder: the description of the folder
//   Out: r3 = 1 if it is there in the end
H3_REPLACE_INT(821AEE60, folder_make_all, {
    const uint32_t folder = ctx.r3.u32;
    GuestFrame frame(ctx, base, 848);
    const uint32_t part = frame.Address(0), path = frame.Address(256), partFile = frame.Address(512);
    const auto SkipBackslashes = [](uint32_t at) {
        while (Load8(at) == kBackslash)
            ++at;
        return at;
    };
    Call(ctx, base, file_reference_get_path, folder, 1u, path);
    uint32_t answer = 1;
    for (uint32_t partAt = path, next = 0;; partAt = next)
    {
        // Go over one part of the path
        const uint32_t nameAt = SkipBackslashes(partAt);
        uint32_t end = nameAt;
        while (Load8(end) != 0 && Load8(end) != kBackslash)
            ++end;
        next = SkipBackslashes(end);
        if (next == partAt)
            return answer;  // nothing is left
        // Two backslashes in front: the name of another computer. That can't be made
        if (nameAt == partAt + 2)
            continue;
        // The path up to here, with a backslash at the end
        const uint32_t length = next - path;
        Call(ctx, base, csstrncpy, part, path, length + 1);
        Store8(part + length, 0);
        if (Load8(part + length - 1) != kBackslash)
        {
            Store8(part + length, kBackslash);
            Store8(part + length + 1, 0);
        }
        // Is it there? If not, make it
        Call(ctx, base, file_reference_make, partFile, part, 1u);
        if (!True(Call(ctx, base, file_exists, partFile)))
        {
            answer = Call(ctx, base, file_create, partFile);
            if (!True(answer))
                return answer;
        }
    }
})

// Calls the second function of an object, and hands the last argument on twice.
//   In:  r3 the object
//        r4 and r5: only handed on
// (name unconfirmed)
H3_REPLACE_INT(821AEFC8, forward_with_argument_twice, {
    // Handed on with all 8 bytes, because two numbers may be packed in one (an address and a size)
    const h3::native::Whole wholeThird{ctx.r5.u64};
    const h3::native::Whole wholeSecond{ctx.r4.u64};
    const uint32_t object = ctx.r3.u32;
    return CallMethod(ctx, base, object, 4, wholeSecond, wholeThird, wholeThird, 0u);
})

// Takes memory from the end of a store. Sizes are rounded up to a multiple of 4.
//   In:  r3 store: +12 the end of what is free, +16 how much was taken
//        r4 size: how many bytes
//   Out: r3 = the memory
// (name unconfirmed)
H3_REPLACE_INT(821AEFE0, bump_store_take, {
    const uint32_t store = ctx.r3.u32, size = ctx.r4.u32;
    constexpr uint32_t kEnd = 12, kTaken = 16;
    const uint32_t rounded = (size + 3) & ~3u, memory = Load32(store + kEnd) - rounded;
    // The end moves towards the beginning; nothing is ever given back one by one
    Store32(store + kEnd, memory);
    Store32(store + kTaken, Load32(store + kTaken) + rounded);
    return memory;
})

// Tells whether two places in a list are the same, and forgets the caller's object in that case.
//   In:  r3 the list: +4 and +12 the places
//        r4 object: two numbers to clear, or 0
//   Out: r3 = 1 or 0
// (name unconfirmed)
H3_REPLACE_INT(821AF0A0, list_is_at_end, {
    const uint32_t list = ctx.r3.u32, object = ctx.r4.u32;
    if (object != 0 && Load32(list + 4) == Load32(list + 12))
    {
        Store32(object, 0);
        Store32(object + 4, 0);
    }
    return ((Load32(list + 12) - Load32(list + 4)) == 0 ? 1u : 0u);
})

// The same as the function after it; only the arguments come in another order.
//   In:  r3 the object
//        r5 and r6: only handed on
// (name unconfirmed)
H3_REPLACE_INT(821AF2B8, output_choose_plain, {
    // Handed on with all 8 bytes, because two numbers may be packed in one (an address and a size)
    const h3::native::Whole wholeFourth{ctx.r6.u64};
    const uint32_t object = ctx.r3.u32, third = ctx.r5.u32;
    return Call(ctx, base, output_choose, object, third, wholeFourth);
})

// Chooses where unpacked data goes: to one of the known outputs, to one that is made for it, or to a plain one in the object itself.
//   In:  r3 the object
//        r4 which: the output's number; kNone for the plain one, with the highest bit set for one from a list
//        r5 third: this and the rest are handed on
//   Out: r3 = the output
// (name unconfirmed)
H3_REPLACE_INT(821AF2C8, output_choose, {
    constexpr uint32_t kPlace = 0x8203BBBC;
    // Handed on with all 8 bytes, because two numbers may be packed in one (an address and a size)
    const h3::native::Whole wholeThird{ctx.r5.u64};
    const uint32_t object = ctx.r3.u32, which = ctx.r4.u32;
    GuestFrame frame(ctx, base, 32);
    uint32_t output = 0;
    if (which == kNone)
    {
        const uint32_t ownPlace = object + 555;
        // The plain one, on a multiple of 4
        if ((ownPlace & 0xFFFFFFFC) != 0)
        {
            Store32(ownPlace & 0xFFFFFFFC, kPlace);
            Store32((ownPlace & 0xFFFFFFFC) + 4, 0);
            Store32((ownPlace & 0xFFFFFFFC) + 8, 0);
            Store32((ownPlace & 0xFFFFFFFC) + 12, 0);
            Store32(object + 568, ownPlace & 0xFFFFFFFC);
            output = ownPlace & 0xFFFFFFFC;
        }
        else
        {
            Store32(object + 568, 0);
            output = 0;
        }
        CallMethod(ctx, base, output, 0, wholeThird);
    }
    else
    {
        uint32_t found = 0;
        // One of the known ones
        if ((which & 0x80000000) == 0)
        {
            const uint32_t known = Load32(((which + 1) << 2) + object);
            const uint32_t fromKnown = CallMethod(ctx, base, known, 8, wholeThird, wholeThird);
            found = fromKnown;
        }
        else
        {
            // Make one for a certain kind of packing
            const uint32_t made = Call(ctx, base, packed_reader_make, object + 524, (which << 4) + Load32(object + 520));
            CallMethod(ctx, base, made, 0, wholeThird, wholeThird);
            found = made;
        }
        output = found;
    }
    return output;
})

// Lets the output go that the function before has chosen.
//   In:  r3 the object
//        r5 which: the output's number
//        r6 fourth: handed on
// (name unconfirmed)
H3_REPLACE_INT(821AF3B0, output_release, {
    // Handed on with all 8 bytes, because two numbers may be packed in one (an address and a size)
    const h3::native::Whole wholeFourth{ctx.r6.u64};
    const uint32_t object = ctx.r3.u32, which = ctx.r5.u32;
    // The plain one belongs to the object itself, so there is nothing to give back
    if (which == kNone)
    {
        Store32(object + 568, 0);
        return object;
    }
    // One of the known ones: it has a function for this
    if ((which & 0x80000000) == 0)
    {
        const uint32_t known = Load32(((which + 1) << 2) + object);
        return CallMethod(ctx, base, known, 12, wholeFourth);
    }
    Store32(object + 548, 0);
    return object;
})

// Sets a mark in an object.
//   In:  r3 the object
// (name unconfirmed)
H3_REPLACE_INT(821AFA20, flag_set, {
    const uint32_t object = ctx.r3.u32;
    Store8(object + 4, 1);
    return ctx.r3.u32;
})

// Clears a mark in an object.
//   In:  r3 the object
// (name unconfirmed)
H3_REPLACE_INT(821AFA30, flag_clear, {
    const uint32_t object = ctx.r3.u32;
    Store8(object + 4, 0);
    return ctx.r3.u32;
})

// Gives the next piece of data (a picture, a sound ..) in the level's list that can be loaded from the disc.
//   In:  r3 iterator: +4 the list, +8 where it is, +12 (byte) 1 to take all kinds
//        r4 out: gets the piece's number
//   Out: r3 = 1 if there was one
// (name unconfirmed)
H3_REPLACE_INT(821AFDA8, resource_iterator_next_loadable, {
    const uint32_t iterator = ctx.r3.u32, out = ctx.r4.u32;
    // In the list: the kinds of data {28 bytes each: .., +16 marks, ..}, and the pieces {64 bytes each: .., +16 (2 bytes) tells new ones from
    // old ones, or -1, +18 (byte) which kind, ..}
    constexpr uint32_t kKinds = 8, kKindSize = 28, kPieceCount = 88, kPieces = 92, kPieceSize = 64, kIsLeftOut = 2;
    while (true)
    {
        const uint32_t list = Load32(iterator + 4), index = Load32(iterator + 8);
        if (index >= Load32(list + kPieceCount))
            return 0;
        // Is this place used, and does its kind of data get loaded?
        const uint32_t piece = Load32(list + kPieces) + index * kPieceSize, salt = SignedShort(piece + 16), kind = Signed8(Load8(piece + 18));
        const bool isGood = salt != kNone && kind != kNone
            && (Load8(iterator + 12) != 0 || (Load32(Load32(list + kKinds) + kind * kKindSize + 16) & kIsLeftOut) == 0);
        if (isGood)
            Store32(out, salt << 16 | index);
        Store32(iterator + 8, Load32(iterator + 8) + 1);
        if (isGood)
            return 1;
    }
})

// Gives the next block of the level's data in which there is something.
//   In:  r3 iterator: +4 the tables of blocks, +12 where it is
//        r4 out: gets the block
//        r5 usersOut: gets how many pieces of data are in it, or 0
//   Out: r3 = 1 if there was one
// (name unconfirmed)
H3_REPLACE_INT(821AFE48, block_iterator_next_filled, {
    const uint32_t usersOut = ctx.r5.u32, out = ctx.r4.u32, iterator = ctx.r3.u32;
    GuestFrame frame(ctx, base, 48);
    while (true)
    {
        // The blocks of the level itself, and those of the files that it shares with others
        const uint32_t tables = Load32(iterator + 4), index = Load32(iterator + 12);
        if (int32_t(index) >= CountBlocks(tables))
            return 0;
        bool isGood = false;
        if (True(Call(ctx, base, joined_table_has, tables, index)))
        {
            // An empty one has no size
            const uint32_t block = Call(ctx, base, joined_table_get_entry, tables, index);
            isGood = Load32(block + 16) > 0;
            if (isGood)
            {
                Store32(out, Call(ctx, base, joined_table_get_handle, tables, index));
                if (usersOut != 0)
                    Store32(usersOut, Load16(block + 84));
            }
        }
        Store32(iterator + 12, Load32(iterator + 12) + 1);
        if (isGood)
            return 1;
    }
})

// Sets up the object that loads data of a level while the game runs: the functions of all its parts, and everything else empty.
//   In:  r3 loader: the object, 0x8B650 bytes
// (name unconfirmed)
H3_REPLACE_INT(821AFF08, level_data_loader_construct, {
    const uint32_t loader = ctx.r3.u32;
    GuestFrame frame(ctx, base, 64);
    // The object consists of several others, one inside of the other. Each has a list of functions; here is where it notes which one
    struct Word
    {
        uint32_t at, value;
    };
    constexpr Word kFunctions[] = { { 0, 0x82000CC8 }, { 4, 0x8203BC00 }, { 8, 0x8203BC10 }, { 12, 0x8203BC14 }, { 16, 0x82000DEC },
        { 20, 0x82000998 }, { 24, 0x8203BC30 }, { 28, 0x8203BC3C }, { 32, 0x8203BC40 }, { 175272, 0x82001B88 }, { 175300, 0x8200111C },
        { 176288, 0x8203BBB4 }, { 570140, 0x8203BBD4 }, { 570764, 0x8203BBE8 } };
    constexpr uint32_t kPageLoader = 0x2AD00, kInnerPart = 0x2B0A0, kMostKept = 0x4000, kKeptSize = 24;
    for (const auto& [at, functions] : kFunctions)
        Store32(loader + at, functions);
    Store32(loader + 620, loader + kInnerPart);
    // No level, no file, no memory: {where, how many words}
    constexpr Word kNothing[] = { { 608, 3 }, { 164468, 8 }, { 175256, 4 }, { 175284, 2 }, { 175308, 8 }, { 175344, 2 } };
    for (const auto& [at, count] : kNothing)
        FillWords(loader + at, 0, count);
    for (const uint32_t isDone : {88u, 348u})
        Store8(loader + isDone, 0);
    Call(ctx, base, level_data_loader_clear_members, loader + kPageLoader);
    constexpr Word kNothingBehind[] = { { 176232, 4 }, { 176292, 6 }, { 176332, 1 }, { 176340, 6 }, { 570124, 3 }, { 570652, 3 }, { 570688, 1 },
        { 570708, 3 }, { 570732, 2 }, { 570756, 2 } };
    for (const auto& [at, count] : kNothingBehind)
        FillWords(loader + at, 0, count);
    for (const uint32_t isDone : {176392u, 176652u, 570720u, 570909u})
        Store8(loader + isDone, 0);
    // Nothing is being read
    FillWords(loader + 176248, kNone, 3);
    Store32(loader + 570724, kNone);
    // The blocks that are kept in memory: {.., +16 where, +20 how large}
    for (uint32_t i = 0; i < kMostKept; ++i)
        SetToZero(loader + kKeptBlocks + i * kKeptSize + 16, 8);
    return loader;
})

// Prepares the loader when the program starts: nothing is loaded, and the table for blocks is made.
//   In:  r3 the loader
//   Out: r3 = the table
// (name unconfirmed)
H3_REPLACE_INT(821B0400, level_data_loader_begin, {
    const uint32_t loader = ctx.r3.u32;
    GuestFrame frame(ctx, base, 64);
    constexpr uint32_t kTableName = 0x8203BB3C;  // "shared file handles"
    constexpr uint32_t kPageLoader = 0x2AD00, kGroups = 0x8B598, kGroupCount = 6, kGroupSize = 20, kMostFiles = 5;
    // 1 if the game runs from the disc and has no hard disk
    const uint32_t hasOnlyDisc = Load8(kRunsFromDisc) != 0 && Load8(kHasStorage) == 0 ? 1u : 0u;
    Store8(loader + 570908, hasOnlyDisc);
    Store32(loader + 176384, 0);
    Store32(loader + 570904, 0);
    Store32(loader + 40, kNone);
    Call(ctx, base, resource_loader_begin_level, loader + kPageLoader);
    // Whoever wants memory of the level's: this object gets to know when the borders change
    Store32(kMemoryUsers, loader + 24);
    Store8(loader + 570768, 0);
    // Clear six groups of five numbers
    const uint32_t zeros = frame.Address(0);
    SetToZero(zeros, kGroupSize);
    for (uint32_t i = 0; i < kGroupCount; ++i)
        Copy(loader + kGroups + i * kGroupSize, zeros, kGroupSize);
    Store32(kLevelStore, loader + 0x8B58C);
    // The table of open files
    const uint32_t table = Call(ctx, base, data_make, kTableName, kMostFiles, kOpenFileSize, 0u, kMainMemory);
    Store32(loader + kOpenFileTable, table);
    Store32(loader + 176648, kNone);
    Store8(loader + 176652, 0);
    Store32(loader + 176388, kNone);
    Store8(loader + 176392, 0);
    return table;
})

// Works out how much space the parts of a piece of data need, when each begins at a multiple of its own size. Such parts are things for the
// graphics chip: pictures, lists of points ..
//   In:  r3 resource: +52 how many parts, +56 the parts: {.., +4 the kind}
//        r4 space: {how strict the beginning is, as a power of two; how much is used}; is changed
//        r5 beginOut: gets where the first one begins, or 0
//        r6 sizeOut: gets how much was added, or 0
//   Out: r3 = 1, or 0 if there are no parts
H3_REPLACE_INT(821B12E0, resource_kinds_get_space, {
    const uint32_t resource = ctx.r3.u32, space = ctx.r4.u32, beginOut = ctx.r5.u32, sizeOut = ctx.r6.u32;
    constexpr uint32_t kKinds = 0x82746030, kSize = 32, kPower = 36;  // for each kind the address of what is known about it
    const auto KindOf = [&](uint32_t part) { return Load32(kKinds + Load32(Load32(resource + 56) + part * 8 + 4) * 4); };
    if (int32_t(Load32(resource + 52)) <= 0)
        return 0;
    const uint32_t usedBefore = Load32(space + 4), firstPower = Load32(KindOf(0) + kPower);
    for (uint32_t i = 0; int32_t(i) < int32_t(Load32(resource + 52)); ++i)
    {
        const uint32_t kind = KindOf(i), size = Load32(kind + kSize);
        // The strictest part counts for all
        const uint32_t power = std::max(Load32(space), Load32(kind + kPower)), used = Load32(space + 4);
        Store32(space, power);
        Store32(space + 4, RoundUp(used, power) + size);
    }
    const uint32_t usedAfter = Load32(space + 4), begin = RoundUp(usedBefore, firstPower);
    if (beginOut != 0)
        Store32(beginOut, begin);
    if (sizeOut != 0)
        Store32(sizeOut, usedAfter - begin);
    return 1;
})

// Tells which part of the memory still holds data of the level before.
//   In:  r3 out: gets {where it begins, +4 how large it is}
//        r4 part: +4 the loader
// (name unconfirmed)
H3_REPLACE_INT(821B13D8, loader_get_kept_memory, {
    const uint32_t out = ctx.r3.u32, part = ctx.r4.u32;
    constexpr uint32_t kKeptBegin = 570128, kKeptSize = 570132;
    const uint32_t loader = Load32(part + 4), size = Load32(loader + kKeptSize);
    Store32(out, Load32(loader + kKeptBegin));
    Store32(out + 4, size);
    return ctx.r3.u32;
})

// When a new level begins, some blocks that it needs may still lie in memory from the level before, because both share them. This gives the
// next one of them, so that it needn't be read again.
//   In:  r3 iterator: +4 the loader, +8 where it is
//        r4 out: gets the block
//        r5 rangeOut: gets where it lies, and how large it is
//        r6 endOut: (byte) is set to 0 when there was one
//   Out: r3 = 1 if there was one
// (name unconfirmed)
H3_REPLACE_INT(821B13F8, block_iterator_next_kept, {
    constexpr uint32_t kSums = 16, kSumCount = 18, kFirstSum = 48, kSumSize = 28;
    const uint32_t endOut = ctx.r6.u32, rangeOut = ctx.r5.u32, out = ctx.r4.u32, iterator = ctx.r3.u32;
    GuestFrame frame(ctx, base, 112);
    // If the level was copied to the hard disk, there is a check sum for each block of the copy. Compare it with that of the level
    const auto IsRight = [&](uint32_t block, uint32_t sums) {
        const uint32_t files = Call(ctx, base, level_get_shared_files, Load32(iterator + 4)), file = SignedShort(block + 4);
        const uint32_t firstBlock = file < Load32(files) ? SignedShort(Load32(files + 4) + file * kSharedFileSize + 256) : 0u;
        const int32_t number = int32_t(SignedShort(block + 6) - firstBlock);
        return number >= 0 && number < int32_t(Load16(sums + kSumCount))
            && CompareBytes(block + 24, sums + kFirstSum + uint32_t(number) * kSumSize, 20) == 0;
    };
    while (true)
    {
        const uint32_t loader = Load32(iterator + 4), index = Load32(iterator + 8), blocks = loader + kBlocks;
        if (int32_t(index) >= CountBlocks(blocks))
            return 0;
        bool isGood = false;
        if (True(Call(ctx, base, joined_table_has, blocks, index)))
        {
            // Is the file open in which the block is, and does the block still lie in memory?
            const uint32_t block = Call(ctx, base, joined_table_get_entry, blocks, index), open = OpenFileOf(loader, SignedShort(block + 4));
            if (open != kNone)
            {
                const uint32_t file = Load32(Load32(loader + kOpenFileTable) + 68) + (open & 0xFFFF) * kOpenFileSize;
                if (True(Call(ctx, base, kept_blocks_find, loader + kKeptBlocks, file, block, rangeOut)))
                {
                    // It does. But is it the same data?
                    const uint32_t handle = Call(ctx, base, joined_table_get_handle, Load32(iterator + 4) + kBlocks, Load32(iterator + 8));
                    const uint32_t sums = Load32(file + kSums);
                    isGood = sums == 0 || IsRight(block, sums);
                    if (isGood)
                        Store32(out, handle);
                }
            }
        }
        Store32(iterator + 8, Load32(iterator + 8) + 1);
        if (isGood)
        {
            Store8(endOut, 0);
            return 1;
        }
    }
})

// Notes where a block of the level lies in memory, so that it needn't be read again if the next level needs the same one.
//   In:  r3 part: +4 the loader
//        r4 block: the block's number
//        r5 where it lies in memory: the address and the size, 4 bytes each
// (name unconfirmed)
H3_REPLACE_INT(821B1AC8, block_note_kept, {
    const uint32_t part = ctx.r3.u32, block = ctx.r4.u32;
    GuestFrame frame(ctx, base, 16);
    const h3::native::Whole memory{ctx.r5.u64};  // all 8 bytes: two numbers in one
    const uint32_t loader = Load32(part + 4), data = Call(ctx, base, joined_table_get_by_handle, loader + kBlocks, block),
        file = SignedShort(data + 4);
    if (OpenFileOf(loader, file) == kNone)
        return data;
    // Blocks of different levels are the same if they come from the same place of the same file
    const uint32_t openFile = Call(ctx, base, level_get_open_file, loader, file);
    Call(ctx, base, kept_blocks_add, loader + kKeptBlocks, openFile, data, memory);
    return loader + kKeptBlocks;
})

// Finds the lists of a loaded level's files and blocks: either in a tag of its own ('play') or in the one about all its data ('zone').
//   In:  r3 files: +36 the tags of the level, +40 the number of the 'zone' tag
//   Out: r3 = the lists
// (name unconfirmed)
H3_REPLACE_INT(821B1BF8, loader_get_level_resources, {
    const uint32_t files = ctx.r3.u32;
    constexpr uint32_t kPlay = 0x706C6179, kInZone = 28;
    const uint32_t tags = Load32(files + 36);
    // {.., +12 the tags, 8 bytes each {.., +4 the data}, +16 how many are important, +20 those: {which kind, +4 the tag}}
    const uint32_t list = Load32(tags + 20);
    uint32_t playTag = kNone;
    for (uint32_t i = 0; int32_t(i) < int32_t(Load32(tags + 16)); ++i)
        if (Load32(list + i * 8) == kPlay)
            playTag = Load32(list + i * 8 + 4);
    // The data of a tag, or 0 if it isn't loaded
    const auto DataOf = [&](uint32_t tag) { return Load32(Load32(tags + 12) + Signed16(tag) * 8 + 4); };
    if (const uint32_t play = playTag != kNone ? DataOf(playTag) : 0; play != 0)
        return play;
    return DataOf(Load32(files + 40)) + kInZone;
})

// Opens the files that a level's data comes from. The first is the level itself; if it was copied to the hard disk, that copy is used.
//   In:  r3 the loader
//   Out: r3 = what the last opening leaves
// (name unconfirmed)
H3_REPLACE_INT(821B1F80, loader_open_level_files, {
    const uint32_t loader = ctx.r3.u32;
    GuestFrame frame(ctx, base, 48);
    constexpr uint32_t kMostCopies = 15, kCopySize = 0x3010, kIsNotUsed = 2;
    constexpr uint32_t kCopyBegin = 0x478, kCopyNumber = 0x3008, kCopyOther = 0x300C;  // in a copy: +0 the open file, ..
    const uint32_t openFiles = Load32(loader + kOpenFileTable);
    Store8(openFiles + 41, 1);
    // Forget the files of the old level
    Call(ctx, base, piece_store_reset, openFiles);
    const uint32_t files = Call(ctx, base, level_get_shared_files, loader);
    Store32(loader + kFileCount, Load32(files) + 1);
    FillWords(loader + kOpenFiles, kNone, Load32(loader + kFileCount));
    const uint32_t number = Call(ctx, base, data_new_at_index, Load32(loader + kOpenFileTable), 0u);
    const uint32_t file = Load32(Load32(loader + kOpenFileTable) + 68) + (number & 0xFFFF) * kOpenFileSize;
    // Is there a copy on the hard disk? Then that is the file, and it has check sums if it is whole
    uint32_t sums = 0;
    if (const uint32_t copyNumber = Load32(kLevelCopyInUse); copyNumber < kMostCopies)
    {
        const uint32_t offset = copyNumber * kCopySize, copy = kLevelCopies + offset;
        Store32(file + 12, Load32(copy + kCopyNumber));
        Store32(file + 20, Load32(copy + kCopyBegin));
        Store32(file + 4, Load32(copy));
        Store32(file + 8, Load32(copy + kCopyOther));
        sums = Load8(kLevelCopyIsWhole + offset) != 0 ? kLevelCopySums + offset : 0;
    }
    Store32(file + 16, sums);
    Store32(loader + kOpenFiles, number);
    // The files that several levels share, except those that aren't used
    uint32_t last = number;
    for (uint32_t i = 0; int32_t(i) < int32_t(Load32(files)); ++i)
        if ((Load16(Load32(files + 4) + i * kSharedFileSize + 258) & kIsNotUsed) == 0)
            last = Call(ctx, base, data_store_open_map, loader, i);
    return last;
})

// Finds the last file in the level's list that has a certain mark. (What the mark means isn't known.)
//   In:  r3 the loader
//   Out: r3 = its number, or kNone
// (name unconfirmed)
H3_REPLACE_INT(821B2290, loader_get_last_shared_file, {
    const uint32_t loader = ctx.r3.u32;
    GuestFrame frame(ctx, base, 16);
    constexpr uint32_t kMark = 4;
    const uint32_t files = Call(ctx, base, level_get_shared_files, loader);
    // From the end to the front, so the first one that is found is the last one
    for (int32_t i = int32_t(Load32(files)) - 1; i >= 0; --i)
        if ((Load16(Load32(files + 4) + uint32_t(i) * kSharedFileSize + 258) & kMark) != 0)
            return uint32_t(i);
    return kNone;
})

// Sets a mark in the loader.
//   In:  r3 the loader
// (name unconfirmed)
H3_REPLACE_INT(821B2CE8, loader_set_mark, {
    const uint32_t loader = ctx.r3.u32;
    Store8(loader + 175328, 1);
    return ctx.r3.u32;
})

// Goes on with other work while the loader waits.
// (name unconfirmed)
H3_REPLACE_INT(821B2F48, loader_wait_a_little, {
    return Call(ctx, base, main_idle);
})

// Lets the object for files read something for the loader, and marks that it is busy meanwhile.
//   In:  r3 part: the second part of the loader, 16 bytes behind its start
//        r4 second: handed on
//   Out: r3 = always 1
// (name unconfirmed)
H3_REPLACE_INT(821B2F50, loader_read_file_now, {
    const uint32_t part = ctx.r3.u32, second = ctx.r4.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 16);
    Store8(part + 570704, 1);
    // Whoever asks is one part of a larger object. The one who gets to know is another part of it (of nothing, if there is no object)
    const uint32_t listener = (part - 16) == 0 ? 0 : part + 4;
    Call(ctx, base, loader_read_blocks, kFileQueue, listener, part + 0x8B30C, second, h3::native::Whole{Load64(part + 570696)});
    Store8(part + 570704, 0);
    return 1;
})

// Marks a tag, and everything that it needs, as wanted. It calls itself for each of those.
//   In:  r3 state: {the tag where it began; +4 the lists of the level's data; +8 the marks, a bit for each tag; +12 how deep it is}
//        r4 piece: the tag's entry, 44 bytes: {which kind, .., +12 the tag, .., +32 how many others it needs, +36 which entries those have}
// (name unconfirmed)
H3_REPLACE_INT(821B3270, resource_mark_with_dependents, {
    const uint32_t state = ctx.r3.u32, piece = ctx.r4.u32;
    GuestFrame frame(ctx, base, 48);
    constexpr uint32_t kEntries = 456, kEntrySize = 44;
    const uint32_t tag = Load32(piece + 12);
    if (tag == kNone)
        return state;
    const uint32_t data = Call(ctx, base, tag_get, Load32(piece), tag);
    if (data == 0)
        return 0;
    // Some kinds of tags, such as models and characters, are loaded for themselves, so it doesn't go on through them
    if (Load32(state) != tag)
        if (const uint32_t goesAlong = Call(ctx, base, tag_goes_with_its_users, tag); !True(goesAlong))
            return goesAlong;
    // Marked already
    const uint32_t word = Load32(state + 8) + ((tag & 0xFFFF) >> 5) * 4, bit = 1u << (tag & 31);
    if ((Load32(word) & bit) != 0)
        return data;
    Store32(word, Load32(word) | bit);
    Store32(state + 12, Load32(state + 12) + 1);
    // What it needs itself
    for (uint32_t i = 0; int32_t(i) < int32_t(Load32(piece + 32)); ++i)
    {
        const uint32_t needed = Load32(Load32(piece + 36) + i * 4);
        Call(ctx, base, resource_mark_with_dependents, state, Load32(Load32(state + 4) + kEntries) + needed * kEntrySize);
    }
    Store32(state + 12, Load32(state + 12) - 1);
    return ctx.r3.u32;
})

// Tells whether a piece of data is of a kind that can wait.
//   In:  r3 part: the loader's part: +4 the tags, +8 the number of the table's tag, +20 1 if nothing may wait
//        r4 resource: the piece's number
//   Out: r3 = 1 or 0
// (name unconfirmed)
H3_REPLACE_INT(821B33C0, loader_resource_is_optional, {
    const uint32_t part = ctx.r3.u32, resource = ctx.r4.u32;
    const uint32_t table = Load32((Signed16(Load32(part + 8)) << 3) + Load32(Load32(part + 4) + 12) + 4);
    return (((Load32(Signed8(Load8(((resource << 6) & 0x3FFFC0) + Load32(table + 92) + 18)) * 28 + Load32(table + 8)
        + 16)) >> 1) & 1) == 0 || Load8(part + 20) != 0 ? 0 : 1;
})

// Gives where the first part of a piece of data is in the files.
//   In:  r3 part: the loader's part
//        r4 resource: the piece's number
// (name unconfirmed)
H3_REPLACE_INT(821B3428, loader_get_first_block, {
    const uint32_t part = ctx.r3.u32, resource = ctx.r4.u32;
    return Call(ctx, base, list_pair_first_get, Load32(part + 24),
        SignedShort(Load32(Load32((Signed16(Load32(part + 8)) << 3) + Load32(Load32(part + 4) + 12) + 4) + 92)
        + ((resource << 6) & 0x3FFFC0) + 34));
})

// Gives where the second part of a piece of data is in the files.
//   In:  r3 part: the loader's part
//        r4 resource: the piece's number
// (name unconfirmed)
H3_REPLACE_INT(821B3460, loader_get_second_block, {
    const uint32_t part = ctx.r3.u32, resource = ctx.r4.u32;
    return Call(ctx, base, list_pair_second_get, Load32(part + 24),
        SignedShort(Load32(Load32((Signed16(Load32(part + 8)) << 3) + Load32(Load32(part + 4) + 12) + 4) + 92)
        + ((resource << 6) & 0x3FFFC0) + 34));
})
