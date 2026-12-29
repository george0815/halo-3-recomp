// Functions for the lists with stored maps, games and films, for their groups, for pictures that the menus make while running, and for
// the list with the missions.
//
// They call other functions of the game or change its memory, in the same order as the original.
// H3Native/README.md explains how to read these functions; names are guesses.

#include "interface/list_columns.h"
#include "objects/call_helpers.h"
#include "replace.h"
#include "types/variables_levels.h"
#include "types/variables_menus.h"
#include "types/variables_program.h"
#include "types/string_names.h"
#include "types/menu_names.h"

#include <bit>
#include <cmath>
#include <cstdint>

namespace menu = h3::native::menu;  // the game's own names of menus, their parts and texts
namespace names = h3::native::names;  // the game's own names for parts, animations and values

H3_GAME_FUNCTION(820846A8, lock_take);
H3_GAME_FUNCTION(820847D0, lock_release);
H3_GAME_FUNCTION(8208A3C0, ustrncpy);
H3_GAME_FUNCTION(8208B188, text_list_find_by_number);
H3_GAME_FUNCTION(8208D430, crt_sort);
H3_GAME_FUNCTION(821AEA50, path_make_full);
H3_GAME_FUNCTION(821BFA40, text_list_read);
H3_GAME_FUNCTION(821BFE40, wide_string_copy_256);
H3_GAME_FUNCTION(821BFEB8, wchar_string_copy_1024);
H3_GAME_FUNCTION(821E5090, allocation_is_live);
H3_GAME_FUNCTION(821E7238, level_table_find);
H3_GAME_FUNCTION(821E8A58, saved_file_make_head);
H3_GAME_FUNCTION(821E9AE0, stored_head_make_long);
H3_GAME_FUNCTION(821E9C20, listed_file_get_text);
H3_GAME_FUNCTION(821EBB00, wide_text_get_length);
H3_GAME_FUNCTION(8220CDF8, game_kind_get_text);
H3_GAME_FUNCTION(822283F0, stored_file_search_begin);
H3_GAME_FUNCTION(82243A08, game_rules_make_default);
H3_GAME_FUNCTION(82243AD8, built_in_rules_count);
H3_GAME_FUNCTION(82244198, wide_string_copy_48);
H3_GAME_FUNCTION(82283C38, content_catalogue_first);
H3_GAME_FUNCTION(82283CE0, content_catalogue_next);
H3_GAME_FUNCTION(82284A10, content_file_is_broken);
H3_GAME_FUNCTION(82284AA0, content_file_is_new);
H3_GAME_FUNCTION(82284B30, content_file_get_description);
H3_GAME_FUNCTION(82284D70, content_file_get_place);
H3_GAME_FUNCTION(8246F190, test_version_lacks_campaign);
H3_GAME_FUNCTION(82482078, menu_find_screen);
H3_GAME_FUNCTION(82491D68, listed_file_construct);
H3_GAME_FUNCTION(824EB9E0, map_file_entry_make);
H3_GAME_FUNCTION(824EC3B0, map_file_copy);
H3_GAME_FUNCTION(824EC978, map_file_list_take_found);
H3_GAME_FUNCTION(824ECB08, map_file_list_read_storage);
H3_GAME_FUNCTION(824ECE70, rules_file_entry_make);
H3_GAME_FUNCTION(824ED368, game_group_list_add);
H3_GAME_FUNCTION(824ED4F0, game_list_find_picture);
H3_GAME_FUNCTION(824ED960, game_file_copy);
H3_GAME_FUNCTION(824EDE00, rules_file_list_take_found);
H3_GAME_FUNCTION(824EDF88, game_file_list_read_storage);
H3_GAME_FUNCTION(824EE2B0, film_file_construct);
H3_GAME_FUNCTION(824EE330, film_file_entry_make);
H3_GAME_FUNCTION(824EE7A8, film_group_list_add);
H3_GAME_FUNCTION(824EF3F0, film_file_copy);
H3_GAME_FUNCTION(824EF650, file_belongs_to_list);
H3_GAME_FUNCTION(8258E090, memory_copy);
H3_GAME_FUNCTION(8258E5C0, memory_fill);  // memset
H3_GAME_FUNCTION(8258F528, game_wcscmp);  // wcscmp
H3_GAME_FUNCTION(825A49B0, D3DTexture_GetSurfaceLevel);
PPC_EXTERN_FUNC(sub_825A3AE0);
H3_GAME_FUNCTION(825A7618, D3DResource_Release);
PPC_EXTERN_FUNC(sub_825B4A60);
H3_GAME_FUNCTION(825F2468, XGOffsetResourceAddress);

namespace
{
    using namespace h3::native::objects::call_helpers;
    using namespace h3::native::vars;
    namespace objects = h3::native::objects;
    namespace ppc = h3::native::cseries::ppc;
    using h3::native::Call;
    using h3::native::CallIndirect;
    using h3::native::menu_lists::AddColumns;
    using h3::native::GuestFrame;
    using objects::Load16;
    using objects::Load32;
    using objects::Load8;

    // Places in the game's memory
    constexpr uint32_t kEmptyText = 0x82000A74;  // an empty text
    constexpr uint32_t kListedFileFunctions = 0x82056C64;  // the functions of a file in a list
}

// Tells how many stored maps are in the list.
//   In:  r3 list: the list {.., +102952 how many}
//   Out: r3 = the number
// (name unconfirmed)
H3_REPLACE_INT(824EC968, map_file_list_get_count, {
    const uint32_t list = ctx.r3.u32;
    return Load32(list + 102952);
})

// Tells how many lines the list with the kinds of games has.
//   In:  r3 list: the list {.., +8304 how many}
//   Out: r3 = the number
// (name unconfirmed)
H3_REPLACE_INT(824ED5D8, game_group_list_get_count, {
    const uint32_t list = ctx.r3.u32;
    return Load32(list + 8304);
})

// Tells how many stored games (their rules) are in the list.
//   In:  r3 list: the list {.., +104160 how many}
//   Out: r3 = the number
// (name unconfirmed)
H3_REPLACE_INT(824EDDF0, game_file_list_get_count, {
    const uint32_t list = ctx.r3.u32;
    return Load32(list + 104160);
})

// Tells how many groups of films are in the list.
//   In:  r3 list: the list {.., +4580 how many}
//   Out: r3 = the number
// (name unconfirmed)
H3_REPLACE_INT(824EE9D0, film_group_list_get_count, {
    const uint32_t list = ctx.r3.u32;
    return Load32(list + 4580);
})

// Tells how many stored films are in the list.
//   In:  r3 list: the list {.., +105368 how many}
//   Out: r3 = the number
// (name unconfirmed)
H3_REPLACE_INT(824EF250, film_file_list_get_count, {
    const uint32_t list = ctx.r3.u32;
    return Load32(list + 105368);
})

// Tells how many missions are in the list.
//   In:  r3 list: the list {.., +26896 how many}
//   Out: r3 = the number
// (name unconfirmed)
H3_REPLACE_INT(824F0308, mission_list_get_count, {
    const uint32_t list = ctx.r3.u32;
    return Load32(list + 26896);
})

// Begins a list with the stored maps: either those last played, or all that were made from one map. The map itself comes first.
//   In:  r3 list: the list {.., +268 the map, .., +272 the files, 680 bytes each, .., +102952 how many, +102956 the user}
//        r4 name: its name
//        r5 map: which map, or -1 for those last played
//        r6 controller: the user
//   Out: r3 = 1 if it worked
// (name unconfirmed)
H3_REPLACE_INT(824EC258, map_file_list_begin, {
    const uint32_t list = ctx.r3.u32, name = ctx.r4.u32, map = ctx.r5.u32, controller = ctx.r6.u32;
    GuestFrame frame(ctx, base, 1584);
    Store32(list + 4, name);
    Store32(list + 268, map);
    Store32(list + 102952, 0);
    Store32(list + 102956, controller);
    // No map given: read the files that are stored.
    if (map == kNone)
    {
        Call(ctx, base, stored_file_search_begin, list + 0x19238, 10u);
        return 1;
    }
    // The map that comes with the game: get its name and picture
    const uint32_t isKnown = Call(ctx, base, level_table_find, Load32(kMatchLevels), map, frame.Address(656));
    if (!True(isKnown))
        return 0;
    // Describe it as if it were a stored file (10 = a map), so that the list can treat all lines alike
    Call(ctx, base, saved_file_make_head, frame.Address(16), controller, 10u, frame.Address(664), kEmptyText, 0u, 0u);
    Store32(frame.Address(240), map);
    Call(ctx, base, stored_head_make_long, frame.Address(272), frame.Address(16));
    // Copy the description of the map letter by letter, 128 letters at most
    uint32_t textTo = frame.Address(312);
    uint32_t textFrom = frame.Address(728);
    uint32_t index = 0;
    while (true)
    {
        const uint32_t letter = Load16(textFrom);
        Store16(textTo, letter);
        const uint32_t nextIndex = index + 1;
        if (letter == 0 || int32_t(nextIndex) > 127)
            break;
        textTo = textTo + 2;
        textFrom = textFrom + 2;
        index = nextIndex;
    }
    // It becomes the next line of the list
    const uint32_t count = Load32(list + 102952);
    const uint32_t pictureNumber = Load32(frame.Address(1500));
    Store8(frame.Address(7), 0);
    Store16(frame.Address(566), 0);
    const uint32_t entry = Call(ctx, base, map_file_entry_make, frame.Address(656), frame.Address(272), 0u, controller, 0u, pictureNumber,
        0u, 0u);
    Call(ctx, base, map_file_copy, count * 680 + list + 272, entry);
    Store32(list + 102952, Load32(list + 102952) + 1);
    return 1;
})

// Copies the entry of a stored map.
//   In:  r3 to: where to
//        r4 from: where from
// (name unconfirmed)
H3_REPLACE_INT(824EC3B0, map_file_copy, {
    const uint32_t to = ctx.r3.u32, from = ctx.r4.u32;
    GuestFrame frame(ctx, base, 32);
    // What each listed file has: {.., +8 kind, +12 .., +16 where it is, three bytes, +24 what is known about it, 376 bytes}
    Store32(to + 8, Load32(from + 8));
    Store32(to + 12, Load32(from + 12));
    Store32(to + 16, Load32(from + 16));
    Store8(to + 20, Load8(from + 20));
    Store8(to + 21, Load8(from + 21));
    Store8(to + 22, Load8(from + 22));
    Call(ctx, base, memory_copy, to + 24, from + 24, 376u);
    // What only a map has: {+400 the user, +404 its file, +676 its number among the maps of the game}
    Store32(to + 400, Load32(from + 400));
    Call(ctx, base, memory_copy, to + 404, from + 404, 272u);
    Store32(to + 676, Load32(from + 676));
    return to;
})

// Looks for more files of a list with stored maps.
//   In:  r3 list: the list {.., +268 the map, or -1 for those last played}
// (name unconfirmed)
H3_REPLACE_INT(824EC498, map_file_list_update, {
    const uint32_t list = ctx.r3.u32;
    if (Load32(list + 268) == kNone)
        return Call(ctx, base, map_file_list_take_found, list);
    return Call(ctx, base, map_file_list_read_storage, list);
})

// Tells which columns the list with stored maps has.
//   In:  r4 columns: where to write them
//        r5 countAt: where to write how many
//   Out: r3 = one of the columns (a leftover)
// (name unconfirmed)
H3_REPLACE_INT(824EC4B0, map_file_list_get_columns, {
    const uint32_t columns = ctx.r4.u32, countAt = ctx.r5.u32;
    Store32(countAt, 0);
    // Texts and pictures of a line, then the notes and small signs that it can show
    AddColumns(columns, countAt, { names::kTitle, names::kDescription, menu::kImageIndex, names::kLocked, menu::kItemSaved,
                                   menu::kImageName, menu::kNoHdd, menu::kNoItems, menu::kItemCanBeSaved, menu::kItemBuiltIn,
                                   menu::kItemOptions });
    return menu::kNoHdd;
})

// Gives a text about a stored map, from its description.
//   In:  r3 list: the list {.., +272 the files, 680 bytes each, .., +102952 how many}
//        r4 line: which line
//        r5 column: which text
//        r6 textAt: where to put it
//   Out: r3 = 1 if there is one
// (name unconfirmed)
H3_REPLACE_INT(824EC7C0, map_file_list_get_file_text, {
    const uint32_t list = ctx.r3.u32, line = ctx.r4.u32, column = ctx.r5.u32, textAt = ctx.r6.u32;
    GuestFrame frame(ctx, base, 400);
    // Only for a line that exists
    if (int32_t(line) < 0)
        return 0;
    if (int32_t(line) >= int32_t(Load32(list + 102952)))
        return 0;
    const uint32_t offset = line * 680;
    const uint32_t entry = offset + list;
    const uint32_t file = entry + 272;
    // +24 of a file's functions: give a copy of what is known about the file
    const uint32_t description = CallIndirect(ctx, base, Load32(Load32(entry + 272) + 24), file, frame.Address(0));
    return Call(ctx, base, listed_file_get_text, description, column, textAt);
})

// Gives the name of the part of the page that belongs to a column.
//   In:  r5 column: which column
//        r6 nameAt: where to put it
//   Out: r3 = 1 if there is one
// (name unconfirmed)
H3_REPLACE_INT(824EC848, map_file_list_get_part_name, {
    const uint32_t column = ctx.r5.u32, nameAt = ctx.r6.u32;
    // Columns that are pictures: a line shows or hides the part of the page with this name
    if (column == menu::kImageName)
    {
        Store32(nameAt, menu::kMapVariantImage);
        return 1;
    }
    // Two notes: no place to store files, and nothing there
    if (column == menu::kNoHdd)
    {
        Store32(nameAt, menu::kRecentMapsNoHdd);
        return 1;
    }
    if (column == menu::kNoItems)
    {
        Store32(nameAt, menu::kRecentMapsNoItems);
        return 1;
    }
    // Small signs: it can be stored, it is stored, it comes with the game, it has a menu
    if (column == menu::kItemCanBeSaved)
    {
        Store32(nameAt, menu::kMapVariantCanBeSaved);
        return 1;
    }
    if (column == menu::kItemSaved)
    {
        Store32(nameAt, menu::kMapVariantSaved);
        return 1;
    }
    if (column == menu::kItemBuiltIn)
    {
        Store32(nameAt, menu::kMapVariantBuiltIn);
        return 1;
    }
    if (column != menu::kItemOptions)
        return 0;
    Store32(nameAt, menu::kMapVariantOptions);
    return 1;
})

// Gives the data of a stored map.
//   In:  r3 list: the list {.., +272 the files, 680 bytes each, .., +102952 how many}
//        r4 line: which line
//   Out: r3 = its address, or 0
// (name unconfirmed)
H3_REPLACE_INT(824EC930, map_file_list_get_entry, {
    const uint32_t list = ctx.r3.u32, line = ctx.r4.u32;
    if (int32_t(line) < 0)
        return 0;
    if (int32_t(line) >= int32_t(Load32(list + 102952)))
        return 0;
    return line * 680 + list + 272;
})

// Reads which maps the user has stored that were made from the list's map, and sorts them. Done once.
//   In:  r3 list: the list {.., +268 the map, .., +272 the files, 680 bytes each, .., +102952 how many, +102956 the user, +102960 1 =
//          done}
// (name unconfirmed)
H3_REPLACE_INT(824ECB08, map_file_list_read_storage, {
    constexpr uint32_t kMapFileCompare = 0x824ECCB8;
    const uint32_t list = ctx.r3.u32;
    GuestFrame frame(ctx, base, 1696);
    if (Load8(list + 102960) != 0)
        return list;
    const uint32_t controller = Load32(list + 102956);
    const uint32_t storageOffset = controller * 672;
    const uint32_t storage = storageOffset + kStoredFiles;
    // Only if the place for storing is there.
    const uint32_t isLive = Call(ctx, base, allocation_is_live, storage);
    if (!True(isLive))
        return isLive;
    if (((Load32(kStoredFilesBits + storageOffset) >> 1) & 1) == 0)
        return isLive;
    const uint32_t first = Call(ctx, base, content_catalogue_first, storage);
    if (first != kNone)
    {
        uint32_t file = first;
        // Each stored file
        do
        {
            if (int32_t(Load32(list + 102952)) >= 151)
            {
                const uint32_t sortedFull = Call(ctx, base, crt_sort, list + 272, Load32(list + 102952), 680u, kMapFileCompare);
                Store8(list + 102960, 1);
                return sortedFull;
            }
            const uint32_t hasHead = Call(ctx, base, content_file_get_description, storage, file, frame.Address(16));
            // The right kind of file: a map of this game.
            if (True(hasHead) && Load32(frame.Address(200)) == 10 && Load32(frame.Address(240)) == Load32(list + 268))
            {
                const uint32_t hasPath = Call(ctx, base, content_file_get_place, storage, file, frame.Address(272));
                if (True(hasPath))
                {
                    Call(ctx, base, stored_head_make_long, frame.Address(544), frame.Address(16));
                    const uint32_t count = Load32(list + 102952);
                    Store32(list + 102952, count + 1);
                    const uint32_t isNew = Call(ctx, base, content_file_is_new, storage, file);
                    const uint32_t isDamaged = Call(ctx, base, content_file_is_broken, storage, file);
                    const uint32_t controller2 = Load32(list + 102956);
                    Store8(frame.Address(7), isNew);
                    const uint32_t entry = Call(ctx, base, map_file_entry_make, frame.Address(928), frame.Address(544), 1u, controller2,
                        frame.Address(272), 0u, 0u, isDamaged);
                    Call(ctx, base, map_file_copy, count * 680 + list + 272, entry);
                }
            }
            file = Call(ctx, base, content_catalogue_next, storage, file);
        } while (file != kNone);
    }
    // Put them in order.
    const uint32_t sorted = Call(ctx, base, crt_sort, list + 272, Load32(list + 102952), 680u, kMapFileCompare);
    Store8(list + 102960, 1);
    return sorted;
})

// Tells whether the list with stored maps isn't complete yet.
//   In:  r3 list: the list {.., +102960 1 = done}
//   Out: r3 = 1 if it is still being filled
// (name unconfirmed)
H3_REPLACE_INT(824ECCA0, map_file_list_is_busy, {
    const uint32_t list = ctx.r3.u32;
    return (uint32_t(Load8(list + 102960)) == 0 ? 1u : 0u);
})

// Makes an empty entry for a stored kind of game.
//   In:  r3 file: the entry, 688 bytes
// (name unconfirmed)
H3_REPLACE_INT(824ECDF0, game_file_construct, {
    constexpr uint32_t kGameFileFunctions = 0x820566E4;
    const uint32_t file = ctx.r3.u32;
    GuestFrame frame(ctx, base, 16);
    Call(ctx, base, listed_file_construct, file, kNone, kEmptyText, kEmptyText, kNone, kNone);
    Store32(file + 400, kNone);
    Store32(file, kGameFileFunctions);
    Store32(file + 404, kNone);
    // Begin with everything 0
    Call(ctx, base, memory_fill, file + 408, 0u, 272u);
    Store32(file + 680, 0);
    return file;
})

// Gives the full path of a stored kind of game, if it lies on the disk.
//   In:  r3 file: the file {.., +414 which disk, +416 the path}
//        r4 path: where to write it
//        r5 size: how many letters fit
//   Out: r3 = 1 if it has one
// (name unconfirmed)
H3_REPLACE_INT(824ED180, game_file_get_path, {
    const uint32_t file = ctx.r3.u32, path = ctx.r4.u32, size = ctx.r5.u32;
    GuestFrame frame(ctx, base, 32);
    // Only for files that are stored (1) or that were found elsewhere (2), not for what comes with the game
    const uint32_t fileKind = CallMethod(ctx, base, file, 4);
    if (fileKind != 1)
    {
        const uint32_t fileKind2 = CallMethod(ctx, base, file, 4);
        if (fileKind2 != 2)
            return 0;
    }
    Call(ctx, base, path_make_full, uint32_t(Load16(file + 414)), file + 416, path, size);
    return 1;
})

// Fills the list with the kinds of games, and with two groups for other files. It sorts them.
//   In:  r3 list: the list {.., +268, +364 the first group's name and description, .., +876, +972 those of the second one, .., +1484 the
//          entries, 620 bytes each, .., +8304 how many}
//        r4 name: its name
//   Out: r3 = 1
// (name unconfirmed)
H3_REPLACE_INT(824ED200, game_group_list_begin, {
    constexpr uint32_t kGroupListCompare = 0x824EE148;
    const uint32_t list = ctx.r3.u32, name = ctx.r4.u32;
    GuestFrame frame(ctx, base, 48);
    Store32(list + 4, name);
    // The list with all games that come with the game; the pictures are taken from there
    const uint32_t gameList = Call(ctx, base, text_list_find_by_number, names::kGameVariant);
    Store32(list + 8304, 0);
    if (gameList == 0)
        return 1;
    // {kind: 0 those last played, 1 the second group, 2 a kind of game; +4 which kind of game, +8 name, +104 description, +616 place}
    Store32(list + 1484, 0);
    Store32(Load32(list + 8304) * 620 + list + 1488, 0);
    Call(ctx, base, wide_string_copy_48, Load32(list + 8304) * 620 + list + 1492, list + 268);
    Call(ctx, base, wide_string_copy_256, Load32(list + 8304) * 620 + list + 1588, list + 364);
    // -2 as its place: before all others
    Store32(Load32(list + 8304) * 620 + list + 2100, 0xFFFFFFFE);
    const uint32_t hasStorage = Load8(kHasStorage);
    const uint32_t count = Load32(list + 8304);
    const uint32_t countNow = count + 1;
    Store32(list + 8304, countNow);
    if (hasStorage != 0)
    {
        Store32(countNow * 620 + list + 1484, 1);
        Store32(Load32(list + 8304) * 620 + list + 1488, 0);
        Call(ctx, base, wide_string_copy_48, Load32(list + 8304) * 620 + list + 1492, list + 876);
        Call(ctx, base, wide_string_copy_256, Load32(list + 8304) * 620 + list + 1588, list + 972);
        // -1: the second one
        Store32(Load32(list + 8304) * 620 + list + 2100, kNone);
        Store32(list + 8304, Load32(list + 8304) + 1);
    }
    // All kinds of games, but not 0 (none) and 5 (the Forge)
    for (uint32_t gameKind = 0; gameKind < 11; ++gameKind)
    {
        if (gameKind != 0 && gameKind != 5)
            Call(ctx, base, game_group_list_add, list, gameList, gameKind);
    }
    Call(ctx, base, crt_sort, list + 1484, Load32(list + 8304), 620u, kGroupListCompare);
    return 1;
})

// Adds a kind of game to the list, with its name and description.
//   In:  r3 list: the list {.., +1484 the entries, 620 bytes each, .., +8304 how many}
//        r4 gameList: the list with all ready made games
//        r5 gameKind: which kind of game
//   Out: r3 = nothing of use
// (name unconfirmed)
H3_REPLACE_INT(824ED368, game_group_list_add, {
    const uint32_t list = ctx.r3.u32, gameList = ctx.r4.u32, gameKind = ctx.r5.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 4768);
    Store16(frame.Address(624), 0);
    Store32(frame.Address(0), 0);
    // No rules yet.
    Call(ctx, base, memory_fill, frame.Address(4), 0u, 608u);
    // Begin with everything 0
    Call(ctx, base, memory_fill, frame.Address(4), 0u, 608u);
    Call(ctx, base, game_rules_make_default, frame.Address(0), gameKind);
    const uint32_t nameNumber = CallMethod(ctx, base, frame.Address(4), 0);
    Call(ctx, base, game_kind_get_text, nameNumber, frame.Address(624));
    Store16(frame.Address(2672), 0);
    const uint32_t globals = Load32(kGameGlobalsTag);
    if (globals != 0)
    {
        const uint32_t rulesTag = Load32(globals + 416);
        // The name of the group stands in the texts of the game.
        if (rulesTag != kNone)
        {
            const uint32_t rules = TagData(rulesTag);
            if (int32_t(Load32(rules)) > 0)
            {
                const uint32_t kinds = Load32(rules + 4);
                const uint32_t textNumber = CallMethod(ctx, base, frame.Address(4), 4);
                if (textNumber != kNone)
                    Call(ctx, base, text_list_read, Load32(kinds + 68), textNumber, frame.Address(2672));
            }
        }
    }
    const uint32_t length = Call(ctx, base, wide_text_get_length, frame.Address(624));
    // Without a name, or without ready made games of this kind, there is no line
    if (int32_t(length) <= 0)
        return length;
    const uint32_t gameCount = Call(ctx, base, built_in_rules_count, gameKind);
    if (int32_t(gameCount) <= 0)
        return gameCount;
    Store32(Load32(list + 8304) * 620 + list + 1484, 2);
    Store32(Load32(list + 8304) * 620 + list + 1488, gameKind);
    Call(ctx, base, wide_string_copy_48, Load32(list + 8304) * 620 + list + 1492, frame.Address(624));
    Call(ctx, base, wide_string_copy_256, Load32(list + 8304) * 620 + list + 1588, frame.Address(2672));
    const uint32_t count = Load32(list + 8304);
    const uint32_t picture = Call(ctx, base, game_list_find_picture, gameList, gameKind);
    Store32(count * 620 + list + 2100, picture);
    Store32(list + 8304, Load32(list + 8304) + 1);
    return picture;
})

// Looks through a list for the first game of a kind, and gives its number for the picture.
//   In:  r3 the list
//        r4 gameKind: which kind of game
//   Out: r3 = the number, or 0
// (name unconfirmed)
H3_REPLACE_INT(824ED4F0, game_list_find_picture, {
    const uint32_t list = ctx.r3.u32, gameKind = ctx.r4.u32;
    GuestFrame frame(ctx, base, 64);
    // +24 of a list's functions: the first line, +28: the next one, +44: the number in a column
    const uint32_t first = CallMethod(ctx, base, list, 24, gameKind);
    if (first == kNone)
        return 0;
    for (uint32_t line = first; line != kNone; line = CallMethod(ctx, base, list, 28, line))
    {
        const uint32_t functions = Load32(list);
        // Is this line a game of the wished kind? Then its number for the order is the answer
        Store32(frame.Address(0), kNone);
        Store32(frame.Address(4), kNone);
        const uint32_t hasKind = CallIndirect(ctx, base, Load32(functions + 44), list, line, menu::kGameEngineIndex, frame.Address(0));
        if (!True(hasKind) || Load32(frame.Address(0)) != gameKind)
            continue;
        const uint32_t hasNumber = CallMethod(ctx, base, list, 44, line, menu::kSortOrder, frame.Address(4));
        if (True(hasNumber))
            return Load32(frame.Address(4));
    }
    return 0;
})

// Gives the name or the description of a kind of game.
//   In:  r3 list: the list {.., +1484 the entries, 620 bytes each, .., +8304 how many}
//        r4 line: which line
//        r5 column: which column: names::kTitle or names::kDescription
//        r6 textAt: where to put it
//   Out: r3 = 1 if there is one
// (name unconfirmed)
H3_REPLACE_INT(824ED5E0, game_group_list_get_text, {
    const uint32_t list = ctx.r3.u32, line = ctx.r4.u32, column = ctx.r5.u32, textAt = ctx.r6.u32;
    GuestFrame frame(ctx, base, 16);
    // Only for a line that exists
    if (int32_t(line) < 0)
        return 0;
    if (int32_t(line) >= int32_t(Load32(list + 8304)))
        return 0;
    if (column != names::kTitle)
    {
        if (column != names::kDescription)
            return 0;
        // +104 of an entry is the description, +8 the name
        Call(ctx, base, wchar_string_copy_1024, textAt, line * 620 + list + 1588);
        return 1;
    }
    Call(ctx, base, wchar_string_copy_1024, textAt, line * 620 + list + 1492);
    return 1;
})

// Gives the number, the group or the picture of a kind of game.
//   In:  r3 list: the list {.., +1484 the entries, 620 bytes each, .., +8304 how many}
//        r4 line: which line
//        r5 column: which column
//        r6 numberAt: where to put it
//   Out: r3 = 1 if there is one
// (name unconfirmed)
H3_REPLACE_INT(824ED650, game_group_list_get_number, {
    const uint32_t list = ctx.r3.u32, line = ctx.r4.u32, column = ctx.r5.u32, numberAt = ctx.r6.u32;
    Store32(numberAt, kNone);
    // Only for a line that exists
    if (int32_t(line) < 0)
        return 0;
    if (int32_t(line) >= int32_t(Load32(list + 8304)))
        return 0;
    if (column != names::kCategory)
    {
        if (column != menu::kImageIndex)
        {
            // What kind of line it is: 0 those last played, 1 those on the file share, 2 a kind of game
            if (column != menu::kSpecialStatus)
                return 0;
            Store32(numberAt, Load32(line * 620 + list + 1484));
            return 1;
        }
        // Which picture: 0 for those last played, 11 for the file share, otherwise the one of the kind of game
        const uint32_t offset = line * 620;
        const uint32_t entry = offset + list;
        const uint32_t entryKind = Load32(entry + 1484);
        if (entryKind == 0)
        {
            Store32(numberAt, 0);
            return 1;
        }
        if (entryKind != 1)
        {
            Store32(numberAt, Load32(entry + 1488));
            return 1;
        }
        Store32(numberAt, 11);
        return 1;
    }
    Store32(numberAt, Load32(line * 620 + list + 1488));
    return 1;
})

// Gives the name of the part that shows the picture of a kind of game.
//   In:  r5 column: which column; only 0x10326
//        r6 nameAt: where to put it
//   Out: r3 = 1 if there is one
// (name unconfirmed)
H3_REPLACE_INT(824ED6F8, game_group_list_get_picture_name, {
    const uint32_t column = ctx.r5.u32, nameAt = ctx.r6.u32;
    if (column != menu::kImageName)
        return 0;
    Store32(nameAt, menu::kGametypeImage);
    return 1;
})

// Copies the entry of a stored kind of game.
//   In:  r3 to: where to
//        r4 from: where from
// (name unconfirmed)
H3_REPLACE_INT(824ED960, game_file_copy, {
    const uint32_t to = ctx.r3.u32, from = ctx.r4.u32;
    GuestFrame frame(ctx, base, 32);
    // What each listed file has: {.., +8 kind, +12 .., +16 where it is, three bytes, +24 what is known about it, 376 bytes}
    Store32(to + 8, Load32(from + 8));
    Store32(to + 12, Load32(from + 12));
    Store32(to + 16, Load32(from + 16));
    Store8(to + 20, Load8(from + 20));
    Store8(to + 21, Load8(from + 21));
    Store8(to + 22, Load8(from + 22));
    Call(ctx, base, memory_copy, to + 24, from + 24, 376u);
    // What only rules have: {+400 the user, +404 its number among those of the game, +408 its file, +680 its number in the list}
    Store32(to + 400, Load32(from + 400));
    Store32(to + 404, Load32(from + 404));
    Call(ctx, base, memory_copy, to + 408, from + 408, 272u);
    Store32(to + 680, Load32(from + 680));
    return to;
})

// Looks for more files of a list with stored kinds of games.
//   In:  r3 list: the list {.., +268 the kind of game, or 0}
// (name unconfirmed)
H3_REPLACE_INT(824EDA50, game_file_list_update, {
    const uint32_t list = ctx.r3.u32;
    if (Load32(list + 268) == 0)
        return Call(ctx, base, rules_file_list_take_found, list);
    return Call(ctx, base, game_file_list_read_storage, list);
})

// Gives a text about a stored kind of game, from its description.
//   In:  r3 list: the list {.., +272 the files, 688 bytes each, .., +104160 how many}
//        r4 line: which line
//        r5 column: which text
//        r6 textAt: where to put it
//   Out: r3 = 1 if there is one
// (name unconfirmed)
H3_REPLACE_INT(824EDC48, game_file_list_get_file_text, {
    const uint32_t list = ctx.r3.u32, line = ctx.r4.u32, column = ctx.r5.u32, textAt = ctx.r6.u32;
    GuestFrame frame(ctx, base, 400);
    // Only for a line that exists
    if (int32_t(line) < 0)
        return 0;
    if (int32_t(line) >= int32_t(Load32(list + 104160)))
        return 0;
    const uint32_t offset = line * 688;
    const uint32_t entry = offset + list;
    const uint32_t file = entry + 272;
    // +24 of a file's functions: give a copy of what is known about the file
    const uint32_t description = CallIndirect(ctx, base, Load32(Load32(entry + 272) + 24), file, frame.Address(0));
    return Call(ctx, base, listed_file_get_text, description, column, textAt);
})

// Gives the name of the part of the page that belongs to a column.
//   In:  r5 column: which column
//        r6 nameAt: where to put it
//   Out: r3 = 1 if there is one
// (name unconfirmed)
H3_REPLACE_INT(824EDCD0, game_file_list_get_part_name, {
    const uint32_t column = ctx.r5.u32, nameAt = ctx.r6.u32;
    // Columns that are pictures: a line shows or hides the part of the page with this name
    if (column == menu::kImageName)
    {
        Store32(nameAt, menu::kGametypeVariantImage);
        return 1;
    }
    // Two notes: no place to store files, and nothing there
    if (column == menu::kNoHdd)
    {
        Store32(nameAt, menu::kRecentGamesNoHdd);
        return 1;
    }
    if (column == menu::kNoItems)
    {
        Store32(nameAt, menu::kRecentGamesNoItems);
        return 1;
    }
    // Small signs: it can be stored, it is stored, it comes with the game, it has a menu
    if (column == menu::kItemCanBeSaved)
    {
        Store32(nameAt, menu::kGameVariantCanBeSaved);
        return 1;
    }
    if (column == menu::kItemSaved)
    {
        Store32(nameAt, menu::kGameVariantSaved);
        return 1;
    }
    if (column == menu::kItemBuiltIn)
    {
        Store32(nameAt, menu::kGameVariantBuiltIn);
        return 1;
    }
    if (column != menu::kItemOptions)
        return 0;
    Store32(nameAt, menu::kGameVariantOptions);
    return 1;
})

// Gives the data of a stored kind of game.
//   In:  r3 list: the list {.., +272 the files, 688 bytes each, .., +104160 how many}
//        r4 line: which line
//   Out: r3 = its address, or 0
// (name unconfirmed)
H3_REPLACE_INT(824EDDB8, game_file_list_get_entry, {
    const uint32_t list = ctx.r3.u32, line = ctx.r4.u32;
    if (int32_t(line) < 0)
        return 0;
    if (int32_t(line) >= int32_t(Load32(list + 104160)))
        return 0;
    return line * 688 + list + 272;
})

// Reads which games of the list's kind the user has stored, and sorts them. Done once.
//   In:  r3 list: the list {.., +268 the kind of game, +272 the files, 688 bytes each, .., +104160 how many, +104164 the user, +104168 1
//          = done}
// (name unconfirmed)
H3_REPLACE_INT(824EDF88, game_file_list_read_storage, {
    constexpr uint32_t kGameFileCompare = 0x824EE178;
    const uint32_t list = ctx.r3.u32;
    GuestFrame frame(ctx, base, 1696);
    if (Load8(list + 104168) != 0)
        return list;
    const uint32_t controller = Load32(list + 104164);
    const uint32_t storageOffset = controller * 672;
    const uint32_t storage = storageOffset + kStoredFiles;
    // Only if the place for storing is there.
    const uint32_t isLive = Call(ctx, base, allocation_is_live, storage);
    if (!True(isLive))
        return isLive;
    if (((Load32(kStoredFilesBits + storageOffset) >> 1) & 1) == 0)
        return isLive;
    const uint32_t first = Call(ctx, base, content_catalogue_first, storage);
    if (first != kNone)
    {
        uint32_t file = first;
        // Each stored file
        do
        {
            if (int32_t(Load32(list + 104160)) >= 151)
            {
                const uint32_t sortedFull = Call(ctx, base, crt_sort, list + 272, Load32(list + 104160), 688u, kGameFileCompare);
                Store8(list + 104168, 1);
                return sortedFull;
            }
            const uint32_t hasHead = Call(ctx, base, content_file_get_description, storage, file, frame.Address(16));
            if (True(hasHead))
            {
                const uint32_t isDamaged = Call(ctx, base, content_file_is_broken, storage, file);
                // Files of the kinds 1 to 9 are rules; a damaged one is listed with every kind of game
                if ((Load32(frame.Address(200)) - 1) <= 8 && (Load32(frame.Address(244)) == Load32(list + 268) || True(isDamaged)))
                {
                    const uint32_t hasPath = Call(ctx, base, content_file_get_place, storage, file, frame.Address(272));
                    if (True(hasPath))
                    {
                        Call(ctx, base, stored_head_make_long, frame.Address(544), frame.Address(16));
                        const uint32_t count = Load32(list + 104160);
                        Store32(list + 104160, count + 1);
                        const uint32_t isNew = Call(ctx, base, content_file_is_new, storage, file);
                        Store8(frame.Address(7), isNew);
                        const uint32_t entry = Call(ctx, base, rules_file_entry_make, frame.Address(928), frame.Address(544), 1u,
                            Load32(list + 104164), frame.Address(272), Load32(list + 104160), 0u, isDamaged);
                        Call(ctx, base, game_file_copy, count * 688 + list + 272, entry);
                    }
                }
            }
            file = Call(ctx, base, content_catalogue_next, storage, file);
        } while (file != kNone);
    }
    // Put them in order.
    const uint32_t sorted = Call(ctx, base, crt_sort, list + 272, Load32(list + 104160), 688u, kGameFileCompare);
    Store8(list + 104168, 1);
    return sorted;
})

// Tells whether the list with stored kinds of games isn't complete yet.
//   In:  r3 list: the list {.., +104168 1 = done}
//   Out: r3 = 1 if it is still being filled
// (name unconfirmed)
H3_REPLACE_INT(824EE130, game_file_list_is_busy, {
    const uint32_t list = ctx.r3.u32;
    return (uint32_t(Load8(list + 104168)) == 0 ? 1u : 0u);
})

// Compares two groups of a list, for sorting them: by their place, then by name.
//   In:  r3 first: the one: {.., +8 the name, .., +616 the place}
//        r4 second: the other
//   Out: r3 = below 0 if the first one comes first, above 0 if the second one
// (name unconfirmed)
H3_REPLACE_INT(824EE148, group_list_compare, {
    const uint32_t first = ctx.r3.u32, second = ctx.r4.u32;
    const uint32_t firstPlace = Load32(first + 616);
    const uint32_t secondPlace = Load32(second + 616);
    // The smaller place comes first; with the same place the name decides
    if (int32_t(firstPlace) < int32_t(secondPlace))
        return kNone;
    if (int32_t(firstPlace) > int32_t(secondPlace))
        return 1;
    return Call(ctx, base, game_wcscmp, first + 8, second + 8);
})

// Makes an empty entry for a stored film.
//   In:  r3 file: the entry, 696 bytes
// (name unconfirmed)
H3_REPLACE_INT(824EE2B0, film_file_construct, {
    constexpr uint32_t kFilmFileFunctions = 0x820567F4;
    const uint32_t file = ctx.r3.u32;
    GuestFrame frame(ctx, base, 16);
    Call(ctx, base, listed_file_construct, file, kNone, kEmptyText, kEmptyText, kNone, kNone);
    Store32(file + 400, kNone);
    Store32(file, kFilmFileFunctions);
    // Begin with everything 0
    Call(ctx, base, memory_fill, file + 404, 0u, 272u);
    Store64(file + 680, 0);
    Store32(file + 688, 0);
    return file;
})

// Gives the full path of a stored film.
//   In:  r3 file: the file {.., +410 which disk, +412 the path}
//        r4 path: where to write it
//        r5 size: how many letters fit
//   Out: r3 = 1
// (name unconfirmed)
H3_REPLACE_INT(824EE5E0, film_file_get_path, {
    const uint32_t file = ctx.r3.u32, path = ctx.r4.u32, size = ctx.r5.u32;
    GuestFrame frame(ctx, base, 16);
    Call(ctx, base, path_make_full, uint32_t(Load16(file + 410)), file + 412, path, size);
    return 1;
})

// Fills the list with the groups of films: those last seen, the stored ones, and those by kind of game.
//   In:  r3 the list
//        r4 name: its name
//   Out: r3 = 1
// (name unconfirmed)
H3_REPLACE_INT(824EE618, film_group_list_begin, {
    const uint32_t list = ctx.r3.u32, name = ctx.r4.u32;
    GuestFrame frame(ctx, base, 16);
    Store32(list + 4, name);
    // The numbers: which films belong to the group (file_belongs_to_list), and its place in the list
    Call(ctx, base, film_group_list_add, list, menu::kRecentFilms, menu::kRecentFilmsDescription, 1u, 0u);
    if (Load8(kHasStorage) != 0)
        Call(ctx, base, film_group_list_add, list, menu::kFileShareOwner, menu::kFileShareOwnerDescription, 0u, 1u);
    // A test version without the campaign has only films of matches
    const uint32_t isTestVersion = Call(ctx, base, test_version_lacks_campaign);
    if (!True(isTestVersion))
    {
        Call(ctx, base, film_group_list_add, list, menu::kFilmClip, menu::kFilmClipDescription, 2u, 2u);
        Call(ctx, base, film_group_list_add, list, menu::kCampaignFilm, menu::kCampaignFilmDescription, 3u, 2u);
    }
    Call(ctx, base, film_group_list_add, list, menu::kMultiplayerFilm, menu::kMultiplayerFilmDescription, 4u, 2u);
    const uint32_t isTestVersionToo = Call(ctx, base, test_version_lacks_campaign);
    if (!True(isTestVersionToo))
        Call(ctx, base, film_group_list_add, list, menu::kEditorFilm, menu::kEditorFilmDescription, 5u, 2u);
    return 1;
})

// Tells which columns the list with groups of films has.
//   In:  r4 columns: where to write them
//        r5 countAt: where to write how many
// (name unconfirmed)
H3_REPLACE_INT(824EE738, film_group_list_get_columns, {
    const uint32_t columns = ctx.r4.u32, countAt = ctx.r5.u32;
    Store32(countAt, 0);
    AddColumns(columns, countAt, { names::kCategory, names::kTitle, names::kDescription, menu::kSpecialStatus });
    return ctx.r3.u32;
})

// Adds a group to the list with groups of films, with its name and description. There is room for seven.
//   In:  r3 list: the list {.., +268 the entries, 616 bytes each: {name, .., description, .., group, place}, .., +4580 how many, +4584
//          the screen}
//        r4 nameId: the name of its name
//        r5 descriptionId: the name of its description
//        r6 group: which group
//        r7 place: 0 the first one, 1 the second one, 2 the others
//   Out: r3 = nothing of use
// (name unconfirmed)
H3_REPLACE_INT(824EE7A8, film_group_list_add, {
    const uint32_t list = ctx.r3.u32, nameId = ctx.r4.u32, descriptionId = ctx.r5.u32, group = ctx.r6.u32, place = ctx.r7.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 4160);
    const uint32_t screenNumber = Load32(list + 4584);
    Store16(frame.Address(0), 0);
    Store16(frame.Address(2048), 0);
    // The texts belong to the screen. +124 of its functions gives one by its name
    const uint32_t screen = Call(ctx, base, menu_find_screen, kMenus, screenNumber);
    if (int32_t(Load32(list + 4580)) >= 7)
        return screen;
    const uint32_t hasName = CallMethod(ctx, base, screen, 124, nameId, frame.Address(0));
    if (!True(hasName))
        return hasName;
    const uint32_t hasDescription = CallMethod(ctx, base, screen, 124, descriptionId, frame.Address(2048));
    if (!True(hasDescription))
        return hasDescription;
    // The name, 48 letters at most, and the description, 256 letters at most
    Call(ctx, base, ustrncpy, Load32(list + 4580) * 616 + list + 268, frame.Address(0), 48u);
    const uint32_t count = Load32(list + 4580);
    const uint32_t offset = count * 616;
    const uint32_t entry = offset + list;
    const uint32_t description = entry + 364;
    Call(ctx, base, ustrncpy, description, frame.Address(2048), 256u);
    // +608 of an entry is the group, +612 its place
    Store32(Load32(list + 4580) * 616 + list + 876, group);
    Store32(Load32(list + 4580) * 616 + list + 880, place);
    Store32(list + 4580, Load32(list + 4580) + 1);
    return description;
})

// Gives the number, the place or the picture of a group of films.
//   In:  r3 list: the list {.., +268 the entries, 616 bytes each, .., +4580 how many}
//        r4 line: which line
//        r5 column: which column
//        r6 numberAt: where to put it
//   Out: r3 = 1 if there is one
// (name unconfirmed)
H3_REPLACE_INT(824EE8B0, film_group_list_get_number, {
    const uint32_t list = ctx.r3.u32, line = ctx.r4.u32, column = ctx.r5.u32, numberAt = ctx.r6.u32;
    Store32(numberAt, kNone);
    // Only for a line that exists
    if (int32_t(line) < 0)
        return 0;
    if (int32_t(line) >= int32_t(Load32(list + 4580)))
        return 0;
    if (column != names::kCategory)
    {
        if (column != menu::kImageIndex)
        {
            // The place: 0 those last seen, 1 the file share, 2 others
            if (column != menu::kSpecialStatus)
                return 0;
            Store32(numberAt, Load32(line * 616 + list + 880));
            return 1;
        }
        // Which picture: the first two have their own, the others that of their group
        const uint32_t offset = line * 616;
        const uint32_t entry = offset + list;
        const uint32_t entryPlace = Load32(entry + 880);
        if (entryPlace == 0)
        {
            Store32(numberAt, 0);
            return 1;
        }
        if (entryPlace == 1)
        {
            Store32(numberAt, 1);
            return 1;
        }
        Store32(numberAt, Load32(entry + 876));
        return 1;
    }
    Store32(numberAt, Load32(line * 616 + list + 876));
    return 1;
})

// Gives the name or the description of a group of films.
//   In:  r3 list: the list {.., +268 the entries, 616 bytes each, .., +4580 how many}
//        r4 line: which line
//        r5 column: which column: names::kTitle or names::kDescription
//        r6 textAt: where to put it
//   Out: r3 = 1 if there is one
// (name unconfirmed)
H3_REPLACE_INT(824EE960, film_group_list_get_text, {
    const uint32_t list = ctx.r3.u32, line = ctx.r4.u32, column = ctx.r5.u32, textAt = ctx.r6.u32;
    GuestFrame frame(ctx, base, 16);
    // Only for a line that exists
    if (int32_t(line) < 0)
        return 0;
    if (int32_t(line) >= int32_t(Load32(list + 4580)))
        return 0;
    if (column != names::kTitle)
    {
        if (column != names::kDescription)
            return 0;
        // +96 of an entry is the description, +0 the name
        Call(ctx, base, wchar_string_copy_1024, textAt, line * 616 + list + 364);
        return 1;
    }
    Call(ctx, base, wchar_string_copy_1024, textAt, line * 616 + list + 268);
    return 1;
})

// Gives the name of the part that shows the picture of a group of films.
//   In:  r5 column: which column; only 0x10326
//        r6 nameAt: where to put it
//   Out: r3 = 1 if there is one
// (name unconfirmed)
H3_REPLACE_INT(824EE9D8, film_group_list_get_picture_name, {
    const uint32_t column = ctx.r5.u32, nameAt = ctx.r6.u32;
    if (column != menu::kImageName)
        return 0;
    Store32(nameAt, menu::kFilmCategoryImage);
    return 1;
})

// Makes a list with stored films: room for 151.
//   In:  r3 list: the list {.., +272 the files, 696 bytes each, .., +105368 how many, +105372 the group, +105376 the user, +105380 1 =
//          done}
//        r4 controller: the user
//        r5 group: which group of films
// (name unconfirmed)
H3_REPLACE_INT(824EEA00, film_file_list_construct, {
    constexpr uint32_t kFilmListFunctions = 0x82056890;
    const uint32_t list = ctx.r3.u32, controller = ctx.r4.u32, group = ctx.r5.u32;
    GuestFrame frame(ctx, base, 64);
    Store32(list + 4, 0);
    Store32(list + 264, 0);
    Store32(list, kFilmListFunctions);
    // 151 empty entries of 696 bytes
    uint32_t at = list + 272;
    uint32_t left = 150;
    do
    {
        Call(ctx, base, film_file_construct, at);
        at = at + 696;
        left = left - 1;
    } while (int32_t(left) >= 0);
    // Nothing has been read yet
    Store32(list + 105368, 0);
    Store32(list + 105372, group);
    Store32(list + 105376, controller);
    Store8(list + 105380, 0);
    // The search for films that aren't on this console: not begun, nothing found
    Store32(list + 105384, kNone);
    Store32(list + 105388, 0);
    Store32(list + 119328, 0);
    Store32(list + 119332, 0);
    Store32(list + 120240, kNone);
    Store32(list + 120244, 1);
    Store32(list + 120248, 0);
    return list;
})

// Begins a list with stored films. For those last seen it asks for them.
//   In:  r3 list: the list {.., +105372 the group; 1 = last seen}
//        r4 name: its name
//   Out: r3 = 1
// (name unconfirmed)
H3_REPLACE_INT(824EEB68, film_file_list_begin, {
    const uint32_t list = ctx.r3.u32, name = ctx.r4.u32;
    GuestFrame frame(ctx, base, 16);
    Store32(list + 4, name);
    if (Load32(list + 105372) == 1)
        Call(ctx, base, stored_file_search_begin, list + 0x19BA8, 11u);
    return 1;
})

// Tells which columns the list with stored films has.
//   In:  r4 columns: where to write them
//        r5 countAt: where to write how many
//   Out: r3 = one of the columns (a leftover)
// (name unconfirmed)
H3_REPLACE_INT(824EEC20, film_file_list_get_columns, {
    const uint32_t columns = ctx.r4.u32, countAt = ctx.r5.u32;
    Store32(countAt, 0);
    // Texts and pictures of a line, then the notes and small signs that it can show
    AddColumns(columns, countAt, { names::kTitle, names::kDescription, names::kLocked, menu::kGameEngineIndex, menu::kMapId,
                                   menu::kItemSaved, menu::kImageName, menu::kNoHdd, menu::kNoItems, menu::kItemCanBeSaved,
                                   menu::kItemBuiltIn, menu::kItemOptions });
    return menu::kImageName;
})

// Gives a text about a stored film, from its description.
//   In:  r3 list: the list {.., +272 the files, 696 bytes each, .., +105368 how many}
//        r4 line: which line
//        r5 column: which text
//        r6 textAt: where to put it
//   Out: r3 = 1 if there is one
// (name unconfirmed)
H3_REPLACE_INT(824EF070, film_file_list_get_file_text, {
    const uint32_t list = ctx.r3.u32, line = ctx.r4.u32, column = ctx.r5.u32, textAt = ctx.r6.u32;
    GuestFrame frame(ctx, base, 400);
    // Only for a line that exists
    if (int32_t(line) < 0)
        return 0;
    if (int32_t(line) >= int32_t(Load32(list + 105368)))
        return 0;
    const uint32_t offset = line * 696;
    const uint32_t entry = offset + list;
    const uint32_t file = entry + 272;
    // +24 of a file's functions: give a copy of what is known about the file
    const uint32_t description = CallIndirect(ctx, base, Load32(Load32(entry + 272) + 24), file, frame.Address(0));
    return Call(ctx, base, listed_file_get_text, description, column, textAt);
})

// Gives the name of the part of the page that belongs to a column.
//   In:  r3 list: the list {.., +105372 the group}
//        r5 column: which column
//        r6 nameAt: where to put it
//   Out: r3 = 1 if there is one
// (name unconfirmed)
H3_REPLACE_INT(824EF0F8, film_file_list_get_part_name, {
    const uint32_t list = ctx.r3.u32, column = ctx.r5.u32, nameAt = ctx.r6.u32;
    // Each column has its own part in the line.
    if (column == menu::kImageName)
    {
        Store32(nameAt, menu::kFilmImage);
        return 1;
    }
    // Notes: no place to store files, and nothing there (with another text for a group)
    if (column == menu::kNoHdd)
    {
        Store32(nameAt, menu::kRecentFilmsNoHdd);
        return 1;
    }
    if (column == menu::kNoItems)
    {
        if (Load32(list + 105372) == 1)
        {
            Store32(nameAt, menu::kRecentFilmsNoItems);
            return 1;
        }
        Store32(nameAt, menu::kRecentFilmsNoItemsInCategory);
        return 1;
    }
    // Small signs: it can be stored, it is stored, it comes with the game, it has a menu
    if (column == menu::kItemCanBeSaved)
    {
        Store32(nameAt, menu::kFilmCanBeSaved);
        return 1;
    }
    if (column == menu::kItemSaved)
    {
        Store32(nameAt, menu::kFilmSaved);
        return 1;
    }
    if (column == menu::kItemBuiltIn)
    {
        Store32(nameAt, menu::kFilmBuiltIn);
        return 1;
    }
    if (column != menu::kItemOptions)
        return 0;
    Store32(nameAt, menu::kFilmOptions);
    return 1;
})

// Gives the data of a stored film.
//   In:  r3 list: the list {.., +272 the files, 696 bytes each, .., +105368 how many}
//        r4 line: which line
//   Out: r3 = its address, or 0
// (name unconfirmed)
H3_REPLACE_INT(824EF218, film_file_list_get_entry, {
    const uint32_t list = ctx.r3.u32, line = ctx.r4.u32;
    if (int32_t(line) < 0)
        return 0;
    if (int32_t(line) >= int32_t(Load32(list + 105368)))
        return 0;
    return line * 696 + list + 272;
})

// Reads which films of the list's group the user has stored, and sorts them. Done once.
//   In:  r3 list: the list {.., +272 the files, 696 bytes each, .., +105368 how many, +105372 the group, +105376 the user, +105380 1 =
//          done}
// (name unconfirmed)
H3_REPLACE_INT(824EF490, film_file_list_read_storage, {
    constexpr uint32_t kFilmFileCompare = 0x824EF768;
    const uint32_t list = ctx.r3.u32;
    GuestFrame frame(ctx, base, 1328);
    if (Load8(list + 105380) != 0)
        return list;
    const uint32_t controller = Load32(list + 105376);
    const uint32_t storageOffset = controller * 672;
    const uint32_t storage = storageOffset + kStoredFiles;
    // Only if the place for storing is there.
    const uint32_t isLive = Call(ctx, base, allocation_is_live, storage);
    if (!True(isLive))
        return isLive;
    if (((Load32(kStoredFilesBits + storageOffset) >> 1) & 1) == 0)
        return isLive;
    const uint32_t first = Call(ctx, base, content_catalogue_first, storage);
    if (first != kNone)
    {
        uint32_t file = first;
        // Each stored file
        do
        {
            if (int32_t(Load32(list + 105368)) >= 151)
            {
                const uint32_t sortedFull = Call(ctx, base, crt_sort, list + 272, Load32(list + 105368), 696u, kFilmFileCompare);
                Store8(list + 105380, 1);
                return sortedFull;
            }
            const uint32_t hasHead = Call(ctx, base, content_file_get_description, storage, file, frame.Address(16));
            if (True(hasHead))
            {
                const uint32_t fileKind = Load32(frame.Address(200));
                // A film or a clip.
                if (fileKind == 11 || fileKind == 12)
                {
                    const uint32_t belongsHere = Call(ctx, base, file_belongs_to_list, list, frame.Address(16));
                    if (True(belongsHere))
                    {
                        const uint32_t hasPath = Call(ctx, base, content_file_get_place, storage, file, frame.Address(272));
                        if (True(hasPath))
                        {
                            const uint32_t count = Load32(list + 105368);
                            Store32(list + 105368, count + 1);
                            const uint32_t isNew = Call(ctx, base, content_file_is_new, storage, file);
                            const uint32_t isDamaged = Call(ctx, base, content_file_is_broken, storage, file);
                            const uint32_t user = Load32(list + 105376);
                            const uint32_t group = Load32(list + 105372);
                            // 1 = it is stored
                            Store8(frame.Address(7), isNew);
                            const uint32_t entry = Call(ctx, base, film_file_entry_make, frame.Address(544), frame.Address(16), group, 1u,
                                user, frame.Address(272), 0u, isDamaged);
                            Call(ctx, base, film_file_copy, count * 696 + list + 272, entry);
                        }
                    }
                }
            }
            file = Call(ctx, base, content_catalogue_next, storage, file);
        } while (file != kNone);
    }
    // Put them in order.
    const uint32_t sorted = Call(ctx, base, crt_sort, list + 272, Load32(list + 105368), 696u, kFilmFileCompare);
    Store8(list + 105380, 1);
    return sorted;
})

// Tells whether the list with stored films isn't complete yet.
//   In:  r3 list: the list {.., +105380 1 = done}
//   Out: r3 = 1 if it is still being filled
// (name unconfirmed)
H3_REPLACE_INT(824EF638, film_file_list_is_busy, {
    const uint32_t list = ctx.r3.u32;
    return (uint32_t(Load8(list + 105380)) == 0 ? 1u : 0u);
})

// Gives memory to a picture that is made while the game runs. The picture itself needs an address that divides by 4096.
//   In:  r3 picture: the picture {+0, +4 where from, .., +60 1 = has memory, .., +72 the memory, +76 the rounded address, +80 how much
//          is left, +84 the console's record}
//        r4 first: kept at +0
//        r5 second: kept at +4
//        r6 the memory
//        r7 size: its size
// (name unconfirmed)
H3_REPLACE_INT(824EF958, dynamic_picture_set_memory, {
    const uint32_t picture = ctx.r3.u32, first = ctx.r4.u32, second = ctx.r5.u32, memory = ctx.r6.u32, size = ctx.r7.u32;
    GuestFrame frame(ctx, base, 48);
    // From here on, no other thread may change it
    Call(ctx, base, lock_take, 20u);
    Store32(picture + 72, memory);
    Store32(picture, first);
    Store32(picture + 4, second);
    const uint32_t roundedUp = memory + 4095;
    Store32(picture + 76, roundedUp & 0xFFFFF000);
    // What is left of the memory behind the rounded address
    Store32(picture + 80, memory - (roundedUp & 0xFFFFF000) + size);
    Call(ctx, base, XGOffsetResourceAddress, picture + 84, roundedUp & 0xFFFFF000);
    Store8(picture + 60, 1);
    return Call(ctx, base, lock_release, 20u);
})

// Makes a JPEG file of a picture that the picture chip has drawn, such as a photo from a film. The work is done in memory that is given for it.
//   In:  r3 the picture {.., +60 (byte) it has memory, .., +68 (byte) it is there, .., +84 the console's description of it}
//        r6 where to put the file; r7 how much room there is
//        r8 memory for the work; r9 how much
//        r10 where to put how large the file is, or 0
//   Out: r3 = 1 if it worked
// (name unconfirmed)
H3_REPLACE_INT(824EFD98, dynamic_picture_pack, {
    constexpr uint32_t kDrawingLock = 20, kTexture = 84, kJpeg = 1, kWorkKind = 129;
    constexpr uint32_t kRelease = 8, kGetMemory = 12, kGetSize = 16;  // functions of a piece of memory that the console's library makes
    const uint32_t picture = ctx.r3.u32, to = ctx.r6.u32, room = ctx.r7.u32, work = ctx.r8.u32, workSize = ctx.r9.u32, sizeAt = ctx.r10.u32;
    GuestFrame frame(ctx, base, 80);
    uint32_t isMade = 0;
    // Nobody may draw now
    Call(ctx, base, lock_take, kDrawingLock);
    if (Load8(picture + 60) != 0 && Load8(picture + 68) != 0)
    {
        // The library that packs pictures gets its memory from here instead of the usual place
        const auto SetApart = [](uint32_t memory, uint32_t size, uint32_t isOn) {
            Store32(kSetApartKind, kWorkKind);
            Store32(kSetApartMemory, memory);
            Store32(kSetApartSize, size);
            Store32(kSetApartUsed, 0);
            Store8(kSetApartIsOn, isOn);
        };
        SetApart(work, workSize, 1);
        if (const uint32_t surface = Call(ctx, base, D3DTexture_GetSurfaceLevel, picture + kTexture, 0u); surface != 0)
        {
            const uint32_t fileAt = frame.Address(0);
            const auto Ask = [&](uint32_t what) { return CallMethod(ctx, base, Load32(fileAt), what); };
            Store32(fileAt, 0);
            if (sizeAt != 0)
                Store32(sizeAt, 0);
            // The library makes the file in memory of its own; then it is copied, if there is room for it. (Below 0: it didn't work)
            if (int32_t(Call(ctx, base, sub_825B4A60, fileAt, kJpeg, surface, 0u, 0u)) >= 0)
            {
                if (sizeAt != 0)
                    Store32(sizeAt, Ask(kGetSize));
                if (Ask(kGetSize) <= room)
                {
                    const uint32_t size = Ask(kGetSize), memory = Ask(kGetMemory);
                    Call(ctx, base, memory_copy, to, memory, size);
                    isMade = 1;
                }
                Ask(kRelease);
            }
            Call(ctx, base, D3DResource_Release, surface);
            SetApart(0, 0, 0);
        }
    }
    Call(ctx, base, lock_release, kDrawingLock);
    return isMade;
})

// Lets go of a picture of the console, after it isn't used for drawing any more.
//   In:  r3 picture: the picture {.., +52, .., +64 the console's picture, +68 1 = is loaded}
// (name unconfirmed)
H3_REPLACE_INT(824EFF20, dynamic_picture_give_back, {
    const uint32_t picture = ctx.r3.u32;
    GuestFrame frame(ctx, base, 16);
    // From here on, no other thread may change it
    Call(ctx, base, lock_take, 20u);
    const uint32_t texture = Load32(picture + 64);
    if (!(texture == 0 || texture == kNone))
    {
        const uint32_t texture2 = Load32(picture + 64);
        // 0 and -1 both mean that there is no picture
        const uint32_t isThere = texture2 == 0 || texture2 == kNone ? 0u : 1u;
        const uint32_t toRelease = True(isThere) ? texture2 : 0;
        Call(ctx, base, sub_825A3AE0, toRelease);
        const uint32_t texture3 = Load32(picture + 64);
        if (!(texture3 == 0 || texture3 == kNone))
            Store32(picture + 64, kNone);
        Store32(picture + 52, Load32(picture + 64));
    }
    Store8(picture + 68, 0);
    return Call(ctx, base, lock_release, 20u);
})

// Forgets a picture of the console without letting go of it.
//   In:  r3 picture: the picture {.., +52, .., +64 the console's picture, +68 1 = is loaded}
// (name unconfirmed)
H3_REPLACE_INT(824EFFF8, dynamic_picture_forget, {
    const uint32_t picture = ctx.r3.u32;
    GuestFrame frame(ctx, base, 16);
    // From here on, no other thread may change it
    Call(ctx, base, lock_take, 20u);
    const uint32_t texture = Load32(picture + 64);
    if (!(texture == 0 || texture == kNone))
    {
        const uint32_t texture2 = Load32(picture + 64);
        if (!(texture2 == 0 || texture2 == kNone))
            Store32(picture + 64, kNone);
        Store32(picture + 52, Load32(picture + 64));
    }
    Store8(picture + 68, 0);
    return Call(ctx, base, lock_release, 20u);
})

// Makes the entry for a mission in a list.
//   In:  r3 the entry, 416 bytes
//        r4 name: the mission's name
//        r5 description: its description
//        r6 campaign: which campaign
//        r7 mission: which mission
//        r8 isLocked: 1 if the players haven't got there yet, so that it can't be chosen
// (name unconfirmed)
H3_REPLACE_INT(824F0098, mission_entry_construct, {
    const uint32_t entry = ctx.r3.u32, name = ctx.r4.u32, description = ctx.r5.u32, campaign = ctx.r6.u32, mission = ctx.r7.u32;
    const uint32_t isLocked = ctx.r8.u32;
    GuestFrame frame(ctx, base, 48);
    // First what each listed file has
    Call(ctx, base, listed_file_construct, entry, 0u, name, description, 2u, kNone);
    // Then what only a mission has
    Store32(entry + 400, campaign);
    Store32(entry + 404, mission);
    Store8(entry + 408, isLocked);
    Store16(entry + 410, 0);
    Store32(entry, kListedFileFunctions);
    return entry;
})

// Copies the entry of a mission.
//   In:  r3 to: where to
//        r4 from: where from
// (name unconfirmed)
H3_REPLACE_INT(824F0270, mission_entry_copy, {
    const uint32_t to = ctx.r3.u32, from = ctx.r4.u32;
    GuestFrame frame(ctx, base, 32);
    // What each listed file has: {.., +8 kind, +12 .., +16 where it is, three bytes, +24 what is known about it, 376 bytes}
    Store32(to + 8, Load32(from + 8));
    Store32(to + 12, Load32(from + 12));
    Store32(to + 16, Load32(from + 16));
    Store8(to + 20, Load8(from + 20));
    Store8(to + 21, Load8(from + 21));
    Store8(to + 22, Load8(from + 22));
    Call(ctx, base, memory_copy, to + 24, from + 24, 376u);
    // What only a mission has: {+400 the campaign, +404 which mission, +408 (byte) it is still locked}
    Store32(to + 400, Load32(from + 400));
    Store32(to + 404, Load32(from + 404));
    Store8(to + 408, Load8(from + 408));
    Store16(to + 410, Load16(from + 410));
    return to;
})

// Gives the name or the description of a mission.
//   In:  r3 list: the list {.., +272 the missions, 416 bytes each, .., +26896 how many}
//        r4 line: which line
//        r5 column: which column: names::kTitle or names::kDescription
//        r6 textAt: where to put it
//   Out: r3 = 1 if there is one
// (name unconfirmed)
H3_REPLACE_INT(824F0310, mission_list_get_text, {
    const uint32_t list = ctx.r3.u32, line = ctx.r4.u32, column = ctx.r5.u32, textAt = ctx.r6.u32;
    GuestFrame frame(ctx, base, 16);
    // Only for a line that exists
    if (int32_t(line) < 0)
        return 0;
    if (int32_t(line) >= int32_t(Load32(list + 26896)))
        return 0;
    if (column != names::kTitle)
    {
        if (column != names::kDescription)
            return 0;
        const uint32_t offset = line * 416;
        const uint32_t entry = offset + list;
        const uint32_t file = entry + 272;
        // The file gives its texts itself: +20 of its functions the description, +12 the name
        const uint32_t description = CallIndirect(ctx, base, Load32(Load32(entry + 272) + 20), file);
        Call(ctx, base, wchar_string_copy_1024, textAt, description);
        return 1;
    }
    const uint32_t offsetToo = line * 416;
    const uint32_t entryToo = offsetToo + list;
    const uint32_t fileToo = entryToo + 272;
    const uint32_t name = CallIndirect(ctx, base, Load32(Load32(entryToo + 272) + 12), fileToo, line, column, textAt);
    Call(ctx, base, wchar_string_copy_1024, textAt, name);
    return 1;
})

// Gives the number of a mission.
//   In:  r3 list: the list {.., +272 the missions, 416 bytes each, .., +26896 how many}
//        r4 line: which line
//        r5 column: which column; only names::kCategory
//        r6 numberAt: where to put it
//   Out: r3 = 1 if there is one
// (name unconfirmed)
H3_REPLACE_INT(824F03A8, mission_list_get_number, {
    const uint32_t list = ctx.r3.u32, line = ctx.r4.u32, column = ctx.r5.u32, numberAt = ctx.r6.u32;
    Store32(numberAt, kNone);
    // Only for a line that exists. The number (+404) tells which mission it is
    if (int32_t(line) < 0)
        return 0;
    if (int32_t(line) >= int32_t(Load32(list + 26896)))
        return 0;
    if (column != names::kCategory)
        return 0;
    Store32(numberAt, Load32(line * 416 + list + 672));
    return 1;
})

// Makes the list with the maps for several players, empty: room for 64.
//   In:  r3 list: the list {.., +368 the maps, 512 bytes each, .., +33040 how many}
// (name unconfirmed)
H3_REPLACE_INT(824F03F0, map_list_construct, {
    constexpr uint32_t kMapListFunctions = 0x82056970;
    const uint32_t list = ctx.r3.u32;
    GuestFrame frame(ctx, base, 64);
    Store32(list + 4, 0);
    Store32(list + 264, 0);
    Store32(list, kMapListFunctions);
    // 64 empty entries of 512 bytes. `at` lies 404 bytes behind the begin of each
    uint32_t left = 63;
    uint32_t at = list + 772;
    do
    {
        Call(ctx, base, listed_file_construct, at - 404, kNone, kEmptyText, kEmptyText, kNone, kNone);
        // {.., +400 the campaign, +404 which mission, +408 (byte) it is still locked}: nothing yet
        Store32(at - 4, kNone);
        Store32(at - 404, kListedFileFunctions);
        Store32(at, kNone);
        Store8(at + 4, 0);
        Store16(at + 6, 0);
        left = left - 1;
        at = at + 512;
    } while (int32_t(left) >= 0);
    Store32(list + 33040, 0);
    return list;
})
