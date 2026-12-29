// Functions that keep the lists of all data that a tag or a part of the level needs, collect what a room needs, read and compare directions
// and speeds that are packed into a few bits, and list the pictures of a user.
//
// They call other functions of the game or change its memory, in the same order as the original.
// H3Native/README.md explains how to read these functions; names are guesses.

#include "cseries/atomics.h"
#include "objects/call_helpers.h"
#include "replace.h"
#include "types/variables_levels.h"
#include "types/variables_menus.h"

#include <bit>
#include <cmath>
#include <cstdint>

H3_GAME_FUNCTION(82081358, math_sine);  // sin
H3_GAME_FUNCTION(82081428, math_cosine);  // cos
H3_GAME_FUNCTION(82082070, csstrncpy);
H3_GAME_FUNCTION(82084740, data_iterator_next);
H3_GAME_FUNCTION(82088BD8, resource_list_hold);
H3_GAME_FUNCTION(82088EF8, resource_list_release);
H3_GAME_FUNCTION(8209B308, vector3d_normalize);
H3_GAME_FUNCTION(820A31C8, real_dequantize);
H3_GAME_FUNCTION(820B5108, game_exp);  // exp
H3_GAME_FUNCTION(820F17B8, list_get_smallest);
H3_GAME_FUNCTION(820F9610, game_log);  // log
H3_GAME_FUNCTION(82140D00, bit_vector_mark_entry_indices);
H3_GAME_FUNCTION(821413C0, collector_add_pictures);
H3_GAME_FUNCTION(82141438, collector_add_picture);
H3_GAME_FUNCTION(821E5090, allocation_is_live);
H3_GAME_FUNCTION(821E9AE0, stored_head_make_long);
H3_GAME_FUNCTION(821EBD10, big_memory_get);
H3_GAME_FUNCTION(8221DEB0, bit_vectors_mark_entry_closure);
H3_GAME_FUNCTION(8221E1F8, list_group_end);
H3_GAME_FUNCTION(8221E378, page_lists_find_wider);
H3_GAME_FUNCTION(8221E510, tag_list_table_find);
H3_GAME_FUNCTION(8221E648, tag_list_get_or_make);
H3_GAME_FUNCTION(8221EA38, page_lists_add_page);
H3_GAME_FUNCTION(8221EBF0, tag_list_table_add);
H3_GAME_FUNCTION(8221ED10, group_table_add);
H3_GAME_FUNCTION(8221EEE0, shader_tag_get_surface_kinds);
H3_GAME_FUNCTION(8221F3B8, collector_add_mesh_surface_kinds);
H3_GAME_FUNCTION(822204F8, direction_make_side_axes);
H3_GAME_FUNCTION(82220D10, fractions_are_same_when_packed);
H3_GAME_FUNCTION(82220DA0, speeds_are_same_when_packed);
H3_GAME_FUNCTION(82221648, bitstream_read_bool);
H3_GAME_FUNCTION(82221768, bitstream_read_bits);
H3_GAME_FUNCTION(822219B8, stored_item_set_name);
H3_GAME_FUNCTION(82221A38, stored_item_set_description);
H3_GAME_FUNCTION(82221C88, picture_list_entry_make);
H3_GAME_FUNCTION(82221F68, picture_list_fill);
H3_GAME_FUNCTION(82222208, picture_line_copy);
H3_GAME_FUNCTION(822222D8, picture_list_forget_shown);
H3_GAME_FUNCTION(82222538, picture_list_let_go);
H3_GAME_FUNCTION(82222978, picture_list_end_renaming);
H3_GAME_FUNCTION(82283C38, content_catalogue_first);
H3_GAME_FUNCTION(82283CE0, content_catalogue_next);
H3_GAME_FUNCTION(822847D0, content_file_let_go);
H3_GAME_FUNCTION(82284858, content_file_get_kind);
H3_GAME_FUNCTION(82284A10, content_file_is_broken);
H3_GAME_FUNCTION(82284B30, content_file_get_description);
H3_GAME_FUNCTION(82284D70, content_file_get_place);
H3_GAME_FUNCTION(822AF3D0, level_part_get_instances);
H3_GAME_FUNCTION(822AFC18, vector3d_unpack_19_bits);
H3_GAME_FUNCTION(822AFD40, vector3d_equal_when_packed);
H3_GAME_FUNCTION(8258E090, memory_copy);
H3_GAME_FUNCTION(8258E5C0, memory_fill);  // memset

namespace
{
    using namespace h3::native::objects::call_helpers;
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
    using objects::ShiftBit;
    using objects::Single;

    // Places in the game's memory
    constexpr uint32_t kPictureList = 0x828C29C8;  // the list of the pictures of a user

    // The tables that say which data has to be loaded for what. A "list" has the numbers of all pieces of data that one tag needs. A "group" has
    // all lists that a part of the level needs, for example a room.
    namespace tables_of_lists
    {
        // First come two sorted tables, see SortedTable: which group belongs to a part of the level, and which list belongs to a tag
        constexpr uint32_t kGroupNames = 0, kGroupNameCount = 8192, kTagNames = 0x28024, kTagNameCount = 2048;
        // Between them, for those who only read: how many there are and where they are, for each of the four tables below
        constexpr uint32_t kSizes = 0x28004, kSizeOfPieces = kSizes, kSizeOfLists = kSizes + 8, kSizeOfGroupLists = kSizes + 16,
            kSizeOfGroups = kSizes + 24;
        // Who tells which data a tag needs (an object with functions), and a number that tells new lists from old ones
        constexpr uint32_t kSource = 0x32028, kNextSalt = 0x3202C;
        // The numbers of the pieces of data of all lists, behind each other, and how many there are
        constexpr uint32_t kPieces = 0x32030, kPieceCount = 0x42030;
        // The lists, 8 bytes each: {the salt, +2 how many pieces, +4 which one is the first}
        constexpr uint32_t kLists = 0x42034, kListSize = 8, kMostLists = 0x9000, kListCount = 0x8A034;
        // The numbers of the lists of all groups, behind each other
        constexpr uint32_t kGroupLists = 0x8A038, kGroupListCount = 0xAE038;
        // The groups, 8 bytes each: {how many lists, +2 which one is the first, +4 how many pieces of its own, +6 which one is the first}
        constexpr uint32_t kGroups = 0xAE03C, kGroupSize = 8, kGroupCount = 0xBE03C;
        // Notes that the table with the lists was full: at any time, and in this level
        constexpr uint32_t kListsWereFull = 0xBE041, kListsAreFull = 0xBE045;

        // Notes for those who only read how large a table is now. onStack: where the original puts the two numbers together
        void NoteSize(uint32_t tables, uint32_t size, uint32_t countAt, uint32_t table, uint32_t onStack)
        {
            Store32(onStack + 4, tables + table);
            Store32(onStack, Load32(tables + countAt));
            Store64(tables + size, Load64(onStack));
        }
    }

    // A table in which something is found quickly by three numbers: how many there are, then the places, 16 bytes each {what belongs to it, the three
    // numbers}, then two short numbers for each place: how many entries want to stand here, and where the one that stands here wants to stand. Is
    // that place taken already, an entry stands on the next free one behind it.
    struct SortedTable
    {
        uint32_t at, places;

        uint32_t Entry(uint32_t place) const { return at + 4 + place * 16; }
        uint32_t WantedBy(uint32_t place) const { return at + 4 + places * 16 + place * 2; }
        uint32_t WantsPlace(uint32_t place) const { return at + 4 + places * 18 + place * 2; }
        // The place that an entry wants, from a number that is made of its three numbers
        uint32_t PlaceFor(uint32_t mixed) const { return (int32_t(mixed) < 0 ? 0u - mixed : mixed) % places; }

        // Puts something in. Gives its place, or kNone when the table is full
        uint32_t Add(uint32_t mixed, uint32_t first, uint32_t second, uint32_t third) const
        {
            if (int32_t(Load32(at)) >= int32_t(places))
                return kNone;
            const uint32_t wanted = PlaceFor(mixed);
            uint32_t place = wanted;
            // Go past all those that want the same place, and on to one that is free
            for (uint32_t left = SignedShort(WantedBy(wanted)); int32_t(left) > 0; ++place)
                if (SignedShort(WantsPlace(place % places)) == wanted)
                    --left;
            while (SignedShort(WantsPlace(place % places)) != kNone)
                ++place;
            place %= places;
            const uint32_t entry = Entry(place);
            Store32(entry + 4, first);
            Store32(entry + 8, second);
            Store32(entry + 12, third);
            Store16(WantsPlace(place), wanted);
            Store16(WantedBy(wanted), Load16(WantedBy(wanted)) + 1);
            Store32(at, Load32(at) + 1);
            return place;
        }
    };

    // The list of the pictures that a user has taken and stored
    namespace picture_list
    {
        // The entries begin at +8, 720 bytes each, at most 50: {functions, .., +8 what kind of file, .., +20 (byte) it can be used, +21 (byte) it is
        // broken, .., +24 its head, 376 bytes, +400 whose it is, +404 where the file is, +676 who has taken it, 16 letters, +696 when, +704 how
        // many bytes, +712 which line of the menu shows it}
        constexpr uint32_t kEntries = 8, kEntrySize = 720, kMostEntries = 50, kCount = 36008;
        constexpr uint32_t kDoes = 36012;     // what goes on in the background, see Work
        constexpr uint32_t kTask = 36016;     // its task for the thread that reads and writes files, or kNone
        constexpr uint32_t kHasWorked = 36020, kIsOver = 36024;  // the answers of that thread
        constexpr uint32_t kUser = 36028, kIsFilled = 36032;     // whose pictures, and (byte) whether the entries are there
        constexpr uint32_t kOpenFile = 36036;                    // the file that is held while it is read
        constexpr uint32_t kMemory = 36040, kMemorySize = 36044, kBytesRead = 36048;  // where a picture is loaded to
        constexpr uint32_t kLoads = 36052, kShown = 36056, kIsLoaded = 36060;         // which one: that is loaded, that is there; (byte) it is fine
        // What has been written to a file: the new name and (byte) whether there is one, the same for the description, and which entry
        constexpr uint32_t kNewName = 36062, kHasNewName = 36094, kNewText = 36096, kHasNewText = 36352, kChanged = 36356;
        enum Work : uint32_t { kNothing = 0, kHasBegun = 1, kLoadsPicture = 2, kDeletes = 3, kRenames = 4 };

        constexpr uint32_t kPictureFile = 14;                                   // a kind of stored file
        constexpr uint32_t kFileFunctions = 0x82056C64, kFunctions = 0x820567F4;  // the functions of an entry for any file, and for a picture
        constexpr uint32_t kHeadSize = 376, kPathSize = 272;

        // Nothing goes on in the background any more
        void EndWork(uint8_t* base, uint32_t list)
        {
            Store32(list + kTask, kNone);
            Store32(list + kDoes, kNothing);
            Barrier();
            Exchange(base, list + kHasWorked, 0u);
        }
        // Reads a number that another thread writes
        uint32_t Answer(uint32_t at)
        {
            const uint32_t answer = Load32(at);
            Barrier();
            return answer;
        }
    }
}

// Ends the group whose needs were noted last: lets it share its list with an older group that needs the same, and marks all data that it
// needs.
//   In:  r3 wishes: {.., +4 the tables, +16 bits: the pieces of data that are wished for, .., +24592 the group that is open, or kNone}
//   Out: r3 = a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(8221CCA0, resource_wishes_end_group, {
    const uint32_t wishes = ctx.r3.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 32);
    namespace tables = tables_of_lists;
    constexpr uint32_t kTables = 4, kPiecesWished = 16, kListsWished = 8208, kGroupsWished = 16400, kOpenGroup = 24592, kMostBits = 0xFFFF;
    const uint32_t group = Load32(wishes + kOpenGroup);
    if (group == kNone)
        return wishes;
    Call(ctx, base, list_group_end, Load32(Load32(wishes + kTables) + 4), group);
    // Two pairs of numbers: where the bits are, and how many there can be
    const auto Bits = [&](uint32_t which) { return h3::native::Whole{uint64_t(wishes + which) << 32 | kMostBits}; };
    if (const uint32_t groupNow = Load32(wishes + kOpenGroup); groupNow != kNone)
        Call(ctx, base, bit_vectors_mark_entry_closure, Load32(Load32(wishes + kTables)) + tables::kSizes, groupNow, Bits(kListsWished),
            Bits(kPiecesWished));
    // The group is wished for, too, and it is closed
    const uint32_t ended = Load32(wishes + kOpenGroup), word = ((ended & 0xFFFF) >> 5) * 4 + wishes + kGroupsWished;
    Store32(word, ShiftBit(ended & 31) | Load32(word));
    Store32(wishes + kOpenGroup, kNone);
    return ctx.r3.u32;
})

// Notes that a tag is needed as a whole: adds the list with all its data to the open group, and marks that data as wished for.
//   In:  r3 wishes: {.., +4 the tables, +16 bits: the pieces of data that are wished for, .., +24592 the open group}
//        r4 page: the tag
//   Out: r3 = a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(8221CD80, resource_wishes_add_tag, {
    const uint32_t wishes = ctx.r3.u32, page = ctx.r4.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 48);
    namespace tables = tables_of_lists;
    constexpr uint32_t kTables = 4, kPiecesWished = 16, kOpenGroup = 24592, kMostBits = 0xFFFF;
    const uint32_t source = Load32(wishes + kTables);
    if (source == 0 || page == kNone)
        return wishes;
    const uint32_t lists = Load32(source + 4), found = frame.Address(0), bits = frame.Address(8);
    Store32(bits, wishes + kPiecesWished);
    Store32(bits + 4, kMostBits);
    if (lists == 0)
        return 0;
    // See to it that the tag has a list. If that didn't work, the table was full
    Call(ctx, base, tag_list_get_or_make, lists, Load32(wishes + kOpenGroup), page);
    const uint32_t listsNow = Load32(source + 4);
    Store32(found, kNone);
    const uint32_t isFound = Call(ctx, base, tag_list_table_find, listsNow + tables::kTagNames, page, found);
    if (!True(isFound) || Load32(found) == kNone)
        return isFound;
    // Every piece of data in the list is wished for from now on
    Call(ctx, base, bit_vector_mark_entry_indices, listsNow + tables::kSizes, Load32(found), h3::native::Whole{Load64(bits)});
    return listsNow + tables::kSizes;
})

// Copies a part of a page of level data to where it is wanted, if the page is in memory already.
//   In:  r3 the loader {.., +8 the table of the pages, .., +300 the store that keeps them in memory}
//        r4 the page
//        r5 1 when the page is only looked up, else it is held
//        r6 where in the page; r7 how many bytes
//        r8 where to put them, and how much room there is: two numbers in one register
//   Out: r3 = 1 when it was in memory
H3_REPLACE_INT(8221D9B0, data_store_read_memory, {
    // Functions of the store: they give the entry of a page and where in memory it begins
    constexpr uint32_t kHold = 44, kGetPlaceOfHeld = 52, kLookUp = 48, kGetPlace = 56;
    constexpr uint32_t kStore = 300, kEntrySize = 20, kIsLoaded = 4;
    const uint32_t loader = ctx.r3.u32, page = ctx.r4.u32, offset = ctx.r6.u32, size = ctx.r7.u32;
    const bool onlyLooks = ctx.r5.u32 == 1;
    // Handed on with all 8 bytes, because two numbers may be packed in one (an address and a size)
    const h3::native::Whole wholeKind{ctx.r5.u64}, wholeOffset{ctx.r6.u64}, wholeSize{ctx.r7.u64}, wholeTo{ctx.r8.u64};
    ppc::FlushModeOff flushModeOff(ctx);
    const uint32_t keptTo = ctx.r1.u32 + 56;  // the caller's part of the stack, where a function can keep its arguments
    GuestFrame frame(ctx, base, 64);
    Store64(keptTo, wholeTo.bits);
    const uint32_t handle = CallMethod(ctx, base, Load32(loader + kStore), onlyLooks ? kLookUp : kHold, page, wholeKind, wholeOffset, wholeSize,
        wholeTo);
    const uint32_t place = CallMethod(ctx, base, Load32(loader + kStore), onlyLooks ? kGetPlace : kGetPlaceOfHeld, page);
    // {.., +3 (byte) how far it is, .., +12 where its memory is, +16 how large}
    const uint32_t entry = Load32(Load32(loader + 8) + 68) + (handle & 0xFFFF) * kEntrySize;
    if (Load8(entry + 3) != kIsLoaded)
        return 0;
    const uint32_t memory = frame.Address(0);
    Store64(memory, Load64(entry + 12));
    Call(ctx, base, memory_copy, Load32(keptTo), Load32(memory) + place + offset, size);
    return 1;
})

// Goes through all wishes for data while nobody can change the list. In the finished game nothing is done with them; perhaps they were
// written down here for the people who made it.
//   In:  r3 the loader: {.., +8 the table with the wishes, .., +320 the list of loaded data}
//   Out: r3 = a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(8221DCE0, resource_wish_list_walk, {
    const uint32_t loader = ctx.r3.u32;
    GuestFrame frame(ctx, base, 48);
    constexpr uint32_t kWishes = 8, kLoaded = 320;
    const uint32_t list = loader + kLoaded, held = Call(ctx, base, resource_list_hold, list), current = frame.Address(0), search = frame.Address(4);
    // A search through a table: {the table, +4 the entry's number, +8 its place}
    Store32(search + 8, kNone);
    Store32(search + 4, kNone);
    Store32(search, Load32(loader + kWishes));
    do
    {
        const uint32_t entry = Call(ctx, base, data_iterator_next, search);
        Store32(current, entry);
    } while (Load32(current) != 0);
    // From here on others can change the list again
    return Call(ctx, base, resource_list_release, list, held);
})

// Ends a group of lists. If an earlier group has the same lists, in any order, both share them, and the space of the new ones is free again.
//   In:  r3 the tables, see tables_of_lists
//        r4 group: which group
//   Out: r3 as it came
H3_REPLACE_INT(8221E1F8, list_group_end, {
    const uint32_t tables = ctx.r3.u32, group = ctx.r4.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    namespace t = tables_of_lists;
    const uint32_t entry = tables + t::kGroups + group * t::kGroupSize, count = Load16(entry), onStack = ctx.r1.u32 - 64;
    // Which list is the number i of a group?
    const auto List = [&](uint32_t groupAt, uint32_t i) { return Load32(tables + t::kGroupLists + (SignedShort(groupAt + 2) + i) * 4); };
    const auto HasList = [&](uint32_t groupAt, uint32_t wanted) {
        for (uint32_t i = 0; i < count; ++i)
            if (List(groupAt, i) == wanted)
                return true;
        return false;
    };
    const auto HasAllLists = [&](uint32_t groupAt) {
        for (uint32_t i = 0; i < count; ++i)
            if (!HasList(groupAt, List(entry, i)))
                return false;
        return true;
    };
    // Look through all groups before the last one, which is this one
    for (uint32_t i = 0; int32_t(i) < int32_t(Load32(tables + t::kGroupCount) - 1); ++i)
    {
        const uint32_t other = tables + t::kGroups + i * t::kGroupSize;
        if (Load16(other) != count || !HasAllLists(other))
            continue;
        Store32(tables + t::kGroupListCount, SignedShort(entry + 2));
        Store16(entry + 2, Load16(other + 2));
        break;
    }
    // The tables have grown
    t::NoteSize(tables, t::kSizeOfPieces, t::kPieceCount, t::kPieces, onStack);
    t::NoteSize(tables, t::kSizeOfGroups, t::kGroupCount, t::kGroups, onStack);
    t::NoteSize(tables, t::kSizeOfGroupLists, t::kGroupListCount, t::kGroupLists, onStack + 8);
    return tables;
})

// Finds something in a sorted table with 2,048 places, by one number (the other two of its name are 0). See SortedTable.
//   In:  r3 the table
//        r4 page: the number: a tag
//        r5 out: gets what is noted for it
//   Out: r3 = 1 when it is found
H3_REPLACE_INT(8221E510, tag_list_table_find, {
    const uint32_t table = ctx.r3.u32, page = ctx.r4.u32, out = ctx.r5.u32;
    const SortedTable sorted{table, tables_of_lists::kTagNameCount};
    const uint32_t wanted = sorted.PlaceFor(page * 3307);
    uint32_t place = wanted, left = SignedShort(sorted.WantedBy(wanted));
    // Go from the place that it wants on to the next ones, until all that want the same place were seen
    for (uint32_t steps = 0; int32_t(left) > 0 && steps <= sorted.places; ++steps)
    {
        if (SignedShort(sorted.WantsPlace(place)) == wanted)
        {
            // One that wants the same place: is it the one that is looked for?
            const uint32_t entry = sorted.Entry(place);
            if (Load32(entry + 4) == page && Load32(entry + 8) == 0 && Load32(entry + 12) == 0)
            {
                Store32(out, Load32(entry));
                return 1;
            }
            --left;
        }
        place = (place + 1) % sorted.places;
    }
    return 0;
})

// Finds the list of all data that a tag needs, or makes it, and adds it to a group.
//   In:  r3 the tables, see tables_of_lists
//        r4 the group, or kNone
//        r5 page: the tag
//   Out: r3 = a leftover, which nobody uses
H3_REPLACE_INT(8221E648, tag_list_get_or_make, {
    const uint32_t tables = ctx.r3.u32, group = ctx.r4.u32, page = ctx.r5.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 160);
    namespace t = tables_of_lists;
    constexpr uint32_t kVisitorFunctions = 0x8203E4A0;  // its function adds one piece of data to a list: page_lists_visit_add
    const uint32_t found = frame.Address(0), onStack = frame.Address(8), onStackToo = frame.Address(16), visitor = frame.Address(24);
    const uint32_t names = tables + t::kTagNames;
    Store32(found, kNone);

    // Begins a new list. Gives its number, or kNone when there is no room
    const auto BeginList = [&]() -> uint32_t {
        const uint32_t index = Load32(tables + t::kListCount);
        if (index == t::kMostLists)
        {
            Store8(tables + t::kListsAreFull, 1);
            if (Load8(tables + t::kListsWereFull) == 0)
                Store8(tables + t::kListsWereFull, 1);
            return kNone;
        }
        Store32(tables + t::kListCount, index + 1);
        // The salt goes from 0x8000 to 0xFFFE
        if (Load16(tables + t::kNextSalt) == 0xFFFF)
            Store16(tables + t::kNextSalt, 0x8000);
        const uint32_t salt = Load16(tables + t::kNextSalt), list = tables + t::kLists + index * t::kListSize;
        Store16(tables + t::kNextSalt, salt + 1);
        Store16(list, salt);
        Store16(list + 2, 0);
        Store32(list + 4, kNone);
        return salt << 16 | index;
    };
    // Makes the list for this tag. Gives its number. If that didn't work, it gives what the search has left, which is kNone
    const auto MakeList = [&]() -> uint32_t {
        const uint32_t number = BeginList();
        if (number == kNone)
            return Load32(found);
        const uint32_t index = number & 0xFFFF, list = tables + t::kLists + index * t::kListSize;
        Store32(list + 4, Load32(tables + t::kPieceCount));
        Store16(list + 2, 0);
        // Let somebody else tell what the tag needs: each piece of data is added to the list
        const uint32_t source = Load32(tables + t::kSource);
        Store32(visitor, kVisitorFunctions);
        Store32(visitor + 4, tables);
        Store32(visitor + 8, group);
        const bool hasWorked = True(CallMethod(ctx, base, source, 0, page, number, visitor));
        t::NoteSize(tables, t::kSizeOfPieces, t::kPieceCount, t::kPieces, onStack);
        t::NoteSize(tables, t::kSizeOfLists, t::kListCount, t::kLists, onStackToo);
        if (!hasWorked)
            return Load32(found);
        // Is there an older list that has all of it? Then take that one, and throw the new one away
        const uint32_t wider = Call(ctx, base, page_lists_find_wider, tables, number);
        if (wider != number)
        {
            const uint32_t firstPiece = Load32(list + 4);
            Store32(tables + t::kListCount, index);
            Store32(tables + t::kPieceCount, firstPiece);
            t::NoteSize(tables, t::kSizeOfPieces, t::kPieceCount, t::kPieces, onStackToo);
            t::NoteSize(tables, t::kSizeOfGroups, t::kGroupCount, t::kGroups, onStackToo);
            t::NoteSize(tables, t::kSizeOfGroupLists, t::kGroupListCount, t::kGroupLists, onStack);
        }
        // Note it for the tag
        const uint32_t place = Call(ctx, base, tag_list_table_add, names, page);
        if (place == kNone)
            return Load32(found);
        Store32(names + 4 + place * 16, wider);
        return wider;
    };
    const bool isKnown = True(Call(ctx, base, tag_list_table_find, names, page, found));
    const uint32_t list = isKnown || Load32(tables + t::kSource) == 0 ? Load32(found) : MakeList();
    if (list == kNone || group == kNone)
        return ctx.r3.u32;
    const uint32_t groupAt = tables + t::kGroups + group * t::kGroupSize;
    return Call(ctx, base, page_lists_add_page, tables, SignedShort(groupAt + 2), groupAt, list);
})

// Takes over the tables that a level brings with it (in its zone tag), which say what data will be needed next in each part of it: empties the sorted
// table and puts the names
// of all groups into it.
//   In:  r3 the tables, see tables_of_lists
//        r4 to r8: five tables of the level, for each one how many entries it has (upper half of the register) and where it is: the names of
//        the groups, 12 bytes each, the numbers of the pieces of data, the lists, the lists of the groups, and the groups
//   Out: r3 = a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(8221EB10, list_tables_begin_level, {
    const uint32_t tables = ctx.r3.u32;
    namespace t = tables_of_lists;
    const uint32_t given = ctx.r1.u32 + 24;  // the caller's part of the stack, where a function can keep its arguments
    const uint64_t names = ctx.r4.u64, pieces = ctx.r5.u64, lists = ctx.r6.u64, groupLists = ctx.r7.u64, groups = ctx.r8.u64;
    GuestFrame frame(ctx, base, 64);
    const SortedTable sorted{tables + t::kGroupNames, t::kGroupNameCount};
    Store64(given, names);
    // Nothing is in the sorted table: nobody wants any place, and nobody stands anywhere
    Store32(sorted.at, 0);
    Call(ctx, base, memory_fill, sorted.WantedBy(0), 0u, sorted.places * 2);
    Call(ctx, base, memory_fill, sorted.WantsPlace(0), 0xFFFFu, sorted.places * 2);
    const uint32_t count = Load32(given), list = Load32(given + 4);
    // The other tables are used where they are
    Store64(tables + t::kSizeOfPieces, pieces);
    Store64(tables + t::kSizeOfLists, lists);
    Store64(tables + t::kSizeOfGroupLists, groupLists);
    Store64(tables + t::kSizeOfGroups, groups);
    for (uint32_t i = 0; int32_t(i) < int32_t(count); ++i)
    {
        const uint32_t name = list + i * 12;
        const uint32_t place = Call(ctx, base, group_table_add, tables, Load32(name), Load32(name + 4), Load32(name + 8));
        // (If the table were full, the original would write to address 0)
        Store32(place != kNone ? sorted.Entry(place) : 0, i);
    }
    return ctx.r3.u32;
})

// Puts a tag into a sorted table with 2,048 places. See SortedTable.
//   In:  r3 the table
//        r4 page: the tag
//   Out: r3 = its place, or kNone when the table is full
// (name unconfirmed)
H3_REPLACE_INT(8221EBF0, tag_list_table_add, {
    const uint32_t table = ctx.r3.u32, page = ctx.r4.u32;
    return SortedTable{table, tables_of_lists::kTagNameCount}.Add(page * 3307, page, 0, 0);
})

// Puts the name of a group, three numbers, into a sorted table with 8,192 places. See SortedTable.
//   In:  r3 the table
//        r4 first: the first number: a tag
//        r5 second: the second one, such as the number of a room
//        r6 third: the third one
//   Out: r3 = its place, or kNone when the table is full
// (name unconfirmed)
H3_REPLACE_INT(8221ED10, group_table_add, {
    const uint32_t table = ctx.r3.u32, first = ctx.r4.u32, second = ctx.r5.u32, third = ctx.r6.u32;
    return SortedTable{table, tables_of_lists::kGroupNameCount}.Add(first * 3307 + second * 3 + third * 337, first, second, third);
})

// Adds a kind of surface (metal, sand, ..) to a short list, by its name: looks up its number in the globals of the game. Without such a
// kind, or without room, nothing is added.
//   In:  r3 model: the name of the kind, as a number
//        r4 {how many fit into the list, where it is}, both in one register
//        r5 count: how many the list has; grows
//   Out: r3 as it came
// (name unconfirmed)
H3_REPLACE_INT(8221EE60, surface_kind_list_add, {
    const uint32_t model = ctx.r3.u32, count = ctx.r5.u32;
    constexpr uint32_t kSurfaces = 380, kSurfaceSize = 368;
    const uint32_t given = ctx.r1.u32 + 24;  // the caller's part of the stack, where a function can keep its arguments
    Store64(given, ctx.r4.u64);
    const uint32_t used = Load32(count);
    if (int32_t(used) >= int32_t(Load32(given)))
        return ctx.r3.u32;
    const uint32_t globals = Load32(kGameGlobalsTag), surfaces = Load32(globals + kSurfaces);
    for (uint32_t i = 0; int32_t(i) < int32_t(surfaces); ++i)
    {
        // The first number of a kind of surface is its name
        if (Load32(Load32(globals + kSurfaces + 4) + i * kSurfaceSize) != model)
            continue;
        if (int16_t(i) != -1)
        {
            Store16(Load32(given + 4) + used * 2, i);
            Store32(count, used + 1);
        }
        break;
    }
    return ctx.r3.u32;
})

// Collects the pictures that a room of the level needs besides those of its walls: those of its decorators (the small plants and stones),
// each once, and the ones that shiny things in it reflect.
//   In:  r3 collector: who collects them
//        r4 level: the tag of the level (scenario)
//        r5 room: which part of the level (high byte) and which room in it (low byte)
//   Out: r3 = a leftover, which nobody uses
H3_REPLACE_INT(8221F100, collector_add_room_decorators_and_reflections, {
    const uint32_t collector = ctx.r3.u32, level = ctx.r4.u32, room = ctx.r5.u32;
    constexpr uint32_t kParts = 24, kPartSize = 108, kPartTag = 12, kReflections = 84;  // in the tag of the level
    constexpr uint32_t kRooms = 184, kRoomSize = 220, kDecoratorSets = 448, kMostSets = 48;  // in the tag of a part (scenario_structure_bsp)
    constexpr uint32_t kDecorators = 172, kDecoratorsSize = 48, kReflectionPoints = 208;     // in a room
    constexpr uint32_t kSetPicture = 44;                                                     // in the tag of a decorator set
    const uint32_t given = ctx.r1.u32 + 38;  // the caller's part of the stack, where a function can keep its arguments
    GuestFrame frame(ctx, base, 96);
    Store16(given, room);
    const uint32_t partOffset = Signed8(Load8(given)) * kPartSize, definition = TagData(level);
    const auto Part = [&] { return partOffset + Load32(definition + kParts); };
    const uint32_t isUsed = frame.Address(0);  // a bit for each decorator set
    Store32(isUsed, 0);
    Store32(isUsed + 4, 0);
    const uint32_t partTag = TagData(Load32(Part() + kPartTag)), roomAt = Load8(given + 1) * kRoomSize + Load32(partTag + kRooms);
    const auto SetTag = [&](uint32_t set) { return Load32(Load32(partTag + kDecoratorSets) + set * 16 + 12); };
    // Which sets are used in the room?
    for (uint32_t i = 0; int32_t(i) < int32_t(Load32(roomAt + kDecorators)); ++i)
    {
        const uint32_t set = Load8(Load32(roomAt + kDecorators + 4) + i * kDecoratorsSize + 2), word = isUsed + (set >> 5) * 4;
        if (SetTag(set) != kNone)
            Store32(word, ShiftBit(set & 31) | Load32(word));
    }
    for (uint32_t set = 0; set < kMostSets; ++set)
        if ((Load32(isUsed + (set >> 5) * 4) & ShiftBit(set & 31)) != 0)
            Call(ctx, base, collector_add_pictures, collector, Load32(TagData(SetTag(set)) + kSetPicture));
    // What is reflected was painted at some points of the room when the level was made; all of these pictures are in one tag
    const uint32_t part = Part();
    if (Load32(part + kReflections) != kNone)
        for (uint32_t i = 0; int32_t(i) < int32_t(Load32(roomAt + kReflectionPoints)); ++i)
            Call(ctx, base, collector_add_picture, collector, Load32(part + kReflections), SignedShort(Load32(roomAt + kReflectionPoints + 4)
                + i * 16 + 14));
    return ctx.r3.u32;
})

// Collects the tags of the decals (dirt, signs and so on, painted on the walls) for a room. The original first notes which kinds there are in
// this room, but then it takes all kinds that the level has.
//   In:  r3 collector: who collects them
//        r4 level: the tag of the level (scenario)
//        r5 room: which part of the level (high byte) and which room in it (low byte)
//   Out: r3 = a leftover, which nobody uses
H3_REPLACE_INT(8221F290, collector_add_room_decals, {
    const uint32_t collector = ctx.r3.u32, level = ctx.r4.u32, room = ctx.r5.u32;
    constexpr uint32_t kParts = 24, kPartSize = 108, kPartTag = 12, kDecalKinds = 860;  // in the tag of the level
    constexpr uint32_t kRooms = 184, kRoomSize = 220, kDecals = 360, kDecalSize = 36;   // in the tag of a part (scenario_structure_bsp)
    constexpr uint32_t kFirstDecal = 42, kDecalCount = 44;                              // in a room
    constexpr uint32_t kAddTag = 20;                                                    // a function of the collector
    const uint32_t given = ctx.r1.u32 + 38;  // the caller's part of the stack, where a function can keep its arguments
    GuestFrame frame(ctx, base, 64);
    Store16(given, room);
    const uint32_t definition = TagData(level), isUsed = frame.Address(0);  // a bit for each kind of decal
    SetToZero(isUsed, 16);
    const uint32_t part = Signed8(Load8(given)) * kPartSize + Load32(definition + kParts), partTag = TagData(Load32(part + kPartTag));
    const uint32_t roomAt = Load8(given + 1) * kRoomSize + Load32(partTag + kRooms);
    for (uint32_t i = 0; int32_t(i) < int32_t(Load16(roomAt + kDecalCount)); ++i)
    {
        const uint32_t kind = SignedShort((SignedShort(roomAt + kFirstDecal) + i) * kDecalSize + Load32(partTag + kDecals));
        const uint32_t word = isUsed + uint32_t(int32_t(kind) >> 5) * 4;
        Store32(word, ShiftBit(kind & 31) | Load32(word));
    }
    // The bits are never looked at again
    for (uint32_t i = 0; int32_t(i) < int32_t(Load32(definition + kDecalKinds)); ++i)
        if (const uint32_t tag = Load32(Load32(definition + kDecalKinds + 4) + i * 16 + 12); tag != kNone)
            CallMethod(ctx, base, collector, kAddTag, tag);
    return ctx.r3.u32;
})

// Hands on which kinds of surfaces (metal, sand, ..) a mesh has: each of its parts has a shader, and that names one or, for the ground,
// four kinds.
//   In:  r3 collector: gets them: an object with functions
//        r4 instances: the shapes: {.., +8 the meshes, 76 bytes each}
//        r5 kinds: the materials: {how many, +4 where they are, 36 bytes each}
//        r6 list: which mesh
//   Out: r3 = a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(8221F3B8, collector_add_mesh_surface_kinds, {
    const uint32_t collector = ctx.r3.u32, instances = ctx.r4.u32, kinds = ctx.r5.u32, list = ctx.r6.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 96);
    constexpr uint32_t kMeshes = 8, kMeshSize = 76, kMaterialSize = 36, kShader = 12, kPartSize = 16, kMostKinds = 4;
    const uint32_t mesh = list * kMeshSize + Load32(instances + kMeshes), found = frame.Address(0), foundList = frame.Address(8);
    for (uint32_t i = 0; int32_t(i) < int32_t(Load32(mesh)); ++i)
    {
        // Which material the part has; without a shader there is nothing to tell
        const uint32_t material = SignedShort(i * kPartSize + Load32(mesh + 4)) * kMaterialSize + Load32(kinds + 4);
        if (Load32(material + kShader) == kNone)
            continue;
        for (uint32_t k = 0; k < kMostKinds; ++k)
            Store16(found + k * 2, kNone);
        const uint32_t shader = Load32(material + kShader);
        // The list that is filled: {how many fit, where it is}
        Store32(foundList, kMostKinds);
        Store32(foundList + 4, found);
        const uint32_t count = Call(ctx, base, shader_tag_get_surface_kinds, shader, h3::native::Whole{Load64(foundList)});
        for (uint32_t k = 0; int32_t(k) < int32_t(count); ++k)
            CallMethod(ctx, base, collector, 0, uint32_t(Load16(found + k * 2)));
    }
    return ctx.r3.u32;
})

// Hands on which kinds of surfaces (metal, sand, ..) a room of the level has: those of its own mesh, and those of the meshes that stand
// in it many times.
//   In:  r3 collector: gets them: an object with functions
//        r4 level: the tag of the level (scenario)
//        r5 room: which part of the level (high byte) and which room in it (low byte)
//   Out: r3 = a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(8221F4A0, collector_add_room_surface_kinds, {
    const uint32_t collector = ctx.r3.u32, level = ctx.r4.u32, room = ctx.r5.u32;
    constexpr uint32_t kParts = 24, kPartSize = 108, kPartTag = 12;                     // in the tag of the level
    constexpr uint32_t kRooms = 184, kMaterials = 192, kRoomSize = 220, kRoomMesh = 156;  // in the tag of a part (scenario_structure_bsp)
    constexpr uint32_t kMeshes = 8, kMeshSize = 76, kInstances = 52;                      // in the shapes of a part
    const uint32_t given = ctx.r1.u32 + 38;  // the caller's part of the stack, where a function can keep its arguments
    GuestFrame frame(ctx, base, 64);
    Store16(given, room);
    const uint32_t part = Signed8(Load8(given)), roomIndex = Load8(given + 1);
    const uint32_t partTag = TagData(Load32(Load32(TagData(level) + kParts) + part * kPartSize + kPartTag)), rooms = Load32(partTag + kRooms);
    const uint32_t shapes = Call(ctx, base, level_part_get_instances, level, part), materials = partTag + kMaterials, roomAt = roomIndex * kRoomSize
        + rooms;
    Call(ctx, base, collector_add_mesh_surface_kinds, collector, shapes, materials, SignedShort(roomAt + kRoomMesh));
    // What stands there many times, such as rocks: {(2 bytes) the mesh, ..}, 16 bytes each
    const uint32_t mesh = SignedShort(roomAt + kRoomMesh) * kMeshSize + Load32(shapes + kMeshes);
    for (uint32_t i = 0; int32_t(i) < int32_t(Load32(mesh + kInstances)); ++i)
        Call(ctx, base, collector_add_mesh_surface_kinds, collector, shapes, materials, uint32_t(Load16(Load32(mesh + kInstances + 4) + i * 16)));
    return ctx.r3.u32;
})

// Tells whether a tag is loaded together with whatever uses it. That is so for most of them, but not for the large ones that are loaded for
// themselves, such as models, objects, levels and characters. Only projectiles go along although they are objects.
//   In:  r3 the tag
//   Out: r3 = 1 or 0
// (name unconfirmed)
H3_REPLACE_INT(8221FE50, tag_goes_with_its_users, {
    const uint32_t tag = ctx.r3.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 80);
    constexpr uint32_t kLoadedForThemselves[] = {
        0x6D6F6465, 0x6F626A65, 0x666F6F74, 0x73627370,  // mode (model), obje (object), foot (effects of steps), sbsp (part of a level)
        0x73636E72, 0x726D6F70, 0x63686474, 0x63686172,  // scnr (level), rmop (options of shaders), chdt (what the helmet shows), char (character)
    };
    constexpr uint32_t kProjectile = 0x70726F6A;  // proj
    const uint32_t one = frame.Address(0), pair = frame.Address(8), eight = frame.Address(16);
    const uint32_t groupIndex = SignedShort(Signed16(tag) * 8 + Load32(kTagAddresses)),
        kind = Load32(groupIndex * 16 + Load32(Load32(kTagTable) + 4));
    // Each kind of tag can be a special form of another one (a projectile is an object, for example). How many steps is it to the nearest of these?
    const auto StepsTo = [&](uint32_t kinds, uint32_t count) {
        Store32(pair + 4, kinds);
        Store32(pair, count);
        return int32_t(Call(ctx, base, list_get_smallest, kind, h3::native::Whole{Load64(pair)}));
    };
    for (uint32_t i = 0; i < 8; ++i)
        Store32(eight + i * 4, kLoadedForThemselves[i]);
    const int32_t stepsToLarge = StepsTo(eight, 8);
    Store32(one, kProjectile);
    return stepsToLarge >= StepsTo(one, 1) ? 1 : 0;
})

// Works out where the front of a thing is from the direction that is up for it and an angle: starts with a fixed direction beside "up" and
// turns it around it.
//   In:  r3 up: the direction that is up
//        r5 forward: gets the front
//        f1 the angle, from -pi to pi
//   Out: r3 = the front
H3_REPLACE_INT(82220668, direction_from_up_and_angle, {
    const double angle = ctx.f1.f64;
    const uint32_t up = ctx.r3.u32, forward = ctx.r5.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 80);
    constexpr uint32_t kMinusPi = 0x82000C20, kPi = 0x82024F00, kMinusOne = 0x82032938;
    Call(ctx, base, direction_make_side_axes, up, frame.Address(0), frame.Address(16));
    // The first of the two is where it begins; the second one isn't needed
    Copy(forward, frame.Address(0), 12);
    double sine = Real(kZero), cosine = Real(kMinusOne);
    // For half a turn both are known exactly
    if (angle != Real(kPi) && angle != Real(kMinusPi))
    {
        ctx.f1.f64 = angle;
        Call(ctx, base, math_sine);
        sine = Single(ctx.f1.f64);
        ctx.f1.f64 = angle;
        Call(ctx, base, math_cosine);
        cosine = Single(ctx.f1.f64);
    }
    // Turn it around "up"
    const double x = Real(forward), y = Real(forward + 4), z = Real(forward + 8);
    const double upX = Real(up), upY = Real(up + 4), upZ = Real(up + 8);
    const double along = Single(z * upZ + Single(x * upX + Single(y * upY)));
    const double share = Single(along * Single(Real(kOne) - cosine));
    StoreFloat(forward, -Single(Single(y * upZ - Single(upY * z)) * sine - Single(upX * share + Single(x * cosine))));
    StoreFloat(forward + 4, -Single(Single(upX * z - Single(x * upZ)) * sine - Single(Real(up + 4) * share + Single(y * cosine))));
    StoreFloat(forward + 8, -Single(Single(x * upY - Single(upX * y)) * sine - Single(Real(up + 8) * share + Single(z * cosine))));
    Call(ctx, base, vector3d_normalize, forward);
    return forward;
})

// Reads a speed from a stream of bits: one bit for "it stands still", 19 bits for the direction and some for how fast. What is sent is the
// logarithm of the speed, so small speeds are more exact than large ones.
//   In:  r3 bits: the stream
//        r5 out: gets the speed, 3 numbers
//        r8 speedBits: how many bits say how fast
//        f1 smallest: the smallest speed
//        f2 largest: the largest speed
//   Out: r3 = a leftover, which nobody uses
H3_REPLACE_INT(82220B48, bits_read_speed, {
    const double largest = ctx.f2.f64;
    const double smallest = ctx.f1.f64;
    const uint32_t bits = ctx.r3.u32, out = ctx.r5.u32, speedBits = ctx.r8.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 64);
    constexpr uint32_t kDirectionBits = 19;
    const uint32_t direction = frame.Address(0);
    if (const uint32_t standsStill = Call(ctx, base, bitstream_read_bool, bits); True(standsStill))
    {
        Copy(out, kZeroVector, 12);
        return standsStill;
    }
    Call(ctx, base, vector3d_unpack_19_bits, Call(ctx, base, bitstream_read_bits, bits, kDirectionBits), direction);
    // 0 stands for the smallest speed, and all bits set for the largest one
    const uint32_t packed = Call(ctx, base, bitstream_read_bits, bits, speedBits);
    double speed = smallest;
    if (int32_t(packed) >= int32_t(ShiftBit(speedBits) - 1) && packed != 0)
        speed = largest;
    else if (packed != 0)
    {
        // Something between: go back from the logarithm
        ctx.f1.f64 = smallest;
        Call(ctx, base, game_log);
        const double logSmallest = Single(ctx.f1.f64);
        ctx.f1.f64 = largest;
        Call(ctx, base, game_log);
        ctx.f2.f64 = Single(ctx.f1.f64);
        ctx.f1.f64 = logSmallest;
        Call(ctx, base, real_dequantize, packed, 0u, 0u, speedBits, 0u);
        Call(ctx, base, game_exp);
        speed = Single(ctx.f1.f64);
    }
    // The direction has the length 1, so this makes it as long as the speed
    for (uint32_t i = 0; i < 12; i += 4)
        StoreFloat(out + i, Single(speed * Real(direction + i)));
    return packed;
})

// Tells whether two numbers would be the same once they are packed into a few bits.
//   In:  r7 bitCount: how many bits
//        r8 hasMiddle: 1 when the middle can be packed exactly
//        r9 isRound: 1 when the end is also the beginning, as with angles
//        f1 a: the first number
//        f2 b: the second one
//        f3 lowest: the smallest possible number
//        f4 highest: the largest possible one
//   Out: r3 = 1 or 0
H3_REPLACE_INT(82220D10, fractions_are_same_when_packed, {
    const double highest = ctx.f4.f64;
    const double lowest = ctx.f3.f64;
    const double b = ctx.f2.f64;
    const double a = ctx.f1.f64;
    const uint32_t bitCount = ctx.r7.u32, hasMiddle = ctx.r8.u32, isRound = ctx.r9.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    const uint32_t highestStep = ShiftBit(bitCount) - 1;
    // To have a step that is exactly the middle, their number must be even
    const uint32_t steps = True(hasMiddle) ? uint32_t(int32_t(highestStep) / 2 * 2) : highestStep;
    const double difference = std::fabs(Single(b - a)), range = Single(highest - lowest), step = Single(range / ToReal(steps));
    if (difference < step)
        return 1;
    // With angles, those at both ends are near each other, too
    return True(isRound) && std::fabs(Single(difference - range)) < step ? 1 : 0;
})

// Tells whether two speeds would be the same once they are packed. Their logarithms are compared, as they are what is packed.
//   In:  r7 bitCount: how many bits
//        f1 a: the first speed
//        f2 b: the second one
//        f3 lowest: the smallest speed
//        f4 highest: the largest one
//   Out: r3 = 1 or 0
H3_REPLACE_INT(82220DA0, speeds_are_same_when_packed, {
    const double highest = ctx.f4.f64;
    const double lowest = ctx.f3.f64;
    const double b = ctx.f2.f64;
    const double a = ctx.f1.f64;
    const uint32_t bitCount = ctx.r7.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 48);
    const double nothing = Real(kZero);
    // There is no logarithm of a number below 0
    if (a < nothing || b < nothing)
        return 0;
    const auto Logarithm = [&](double number) {
        ctx.f1.f64 = number;
        Call(ctx, base, game_log);
        return Single(ctx.f1.f64);
    };
    const double logHighest = Logarithm(highest), logLowest = Logarithm(lowest), logA = Logarithm(a), logB = Logarithm(b);
    // The logarithms are what is packed, so compare them
    ctx.f1.f64 = logA;
    ctx.f2.f64 = logB;
    ctx.f3.f64 = logLowest;
    ctx.f4.f64 = logHighest;
    return Call(ctx, base, fractions_are_same_when_packed, 0u, 0u, 0u, 0u, bitCount, 0u, 0u);
})

// Tells whether two speeds with directions would be the same once they are packed into bits, so that nothing new has to be sent.
//   In:  r3 the first one; r4 the second one
//        r7 how many bits the length gets
//        f1 the smallest speed that is sent; f2 the largest one
//   Out: r3 = 1 or 0
// (name unconfirmed)
H3_REPLACE_INT(82220E68, velocities_are_same_when_packed, {
    const double smallest = ctx.f1.f64, largest = ctx.f2.f64;
    const uint32_t first = ctx.r3.u32, second = ctx.r4.u32, bitCount = ctx.r7.u32;
    GuestFrame frame(ctx, base, 112);
    // Take each apart into a direction, which is 1 long, and a length
    const uint32_t directionB = frame.Address(0), directionA = frame.Address(16);
    Copy(directionA, first, 12);
    Copy(directionB, second, 12);
    Call(ctx, base, vector3d_normalize, directionA);
    const double lengthA = ctx.f1.f64;
    Call(ctx, base, vector3d_normalize, directionB);
    const double lengthB = ctx.f1.f64;
    const auto BecomeTheSame = [&](double one, double other) {
        ctx.f1.f64 = one;
        ctx.f2.f64 = other;
        ctx.f3.f64 = smallest;
        ctx.f4.f64 = largest;
        // (The four speeds take the places of the first four arguments)
        return True(Call(ctx, base, speeds_are_same_when_packed, 0u, 0u, 0u, 0u, bitCount));
    };
    // What is slower than the smallest speed is sent as standing still
    const bool standsA = lengthA < smallest, standsB = lengthB < smallest;
    const bool isSlowestA = !standsA && BecomeTheSame(lengthA, smallest), isSlowestB = !standsB && BecomeTheSame(lengthB, smallest);
    if (standsA && standsB)
        return 1;
    // Only one of them stands still: that is only the same if the other one is as slow as possible
    if ((standsA && !isSlowestB) || (standsB && !isSlowestA))
        return 0;
    return True(Call(ctx, base, vector3d_equal_when_packed, directionA, directionB)) && BecomeTheSame(lengthA, lengthB) ? 1 : 0;
})

// Fills in an entry of the list of pictures: the head of the file, who has taken the picture and where it is.
//   In:  r3 the entry
//        r4 description: the head of the file, which tells about it
//        r5 author: who has taken it
//        r6 when (8 bytes)
//        r7 how many bytes it has (8 bytes)
//        r9 user: whose list it is
//        r10 reference: where the file is
//        on the stack: (byte) whether the file is broken
//   Out: r3 = the entry
// (name unconfirmed)
H3_REPLACE_INT(82221C88, picture_list_entry_make, {
    const uint32_t entry = ctx.r3.u32, description = ctx.r4.u32, author = ctx.r5.u32, user = ctx.r9.u32, reference = ctx.r10.u32;
    namespace pictures = picture_list;
    constexpr uint32_t kStoredFile = 6, kAuthorSize = 16;
    const uint32_t isBroken = Load8(ctx.r1.u32 + 87);
    const uint64_t when = ctx.r6.u64, size = ctx.r7.u64;
    GuestFrame frame(ctx, base, 96);
    // First what an entry for any stored file has
    Store8(entry + 21, isBroken);
    Store32(entry + 16, 1);
    Store32(entry, pictures::kFileFunctions);
    Store32(entry + 8, kStoredFile);
    Store32(entry + 12, kNone);
    Store8(entry + 20, 1);
    Store8(entry + 22, 0);
    Call(ctx, base, memory_fill, entry + 24, 0u, pictures::kHeadSize);
    Call(ctx, base, stored_head_make_long, entry + 24, description);
    Store32(entry + 400, user);
    // Then what only a picture has
    Store32(entry, pictures::kFunctions);
    Call(ctx, base, memory_fill, entry + 404, 0u, pictures::kPathSize);
    Store64(entry + 696, when);
    Store64(entry + 704, size);
    Store32(entry + 712, kNone);
    Call(ctx, base, memory_copy, entry + 404, reference, 264u);
    Call(ctx, base, csstrncpy, entry + 676, author, kAuthorSize);
    // See to it that the name ends
    Store8(entry + 676 + kAuthorSize - 1, 0);
    return entry;
})

// Fills the list of the pictures that a user has on their storage device, at most 50, the newest one first.
//   In:  r3 the list, see picture_list
//   Out: r3 = a leftover, which nobody uses
H3_REPLACE_INT(82221F68, picture_list_fill, {
    const uint32_t list = ctx.r3.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 1360);
    namespace pictures = picture_list;
    constexpr uint32_t kUserFilesSize = 672, kFilesBits = 664, kFilesAreKnown = 2, kHeadAuthor = 168, kHeadSizeOfFile = 200, kHeadWhen = 208;
    if (Load8(list + pictures::kIsFilled) != 0)
        return list;
    const uint32_t files = Load32(list + pictures::kUser) * kUserFilesSize + kStoredFiles;
    const uint32_t isBrokenOnStack = frame.Address(7), copy = frame.Address(16), head = frame.Address(736), place = frame.Address(992);
    const auto Entry = [&](uint32_t i) { return list + pictures::kEntries + i * pictures::kEntrySize; };
    if (files != 0 && True(Call(ctx, base, allocation_is_live, files)))
    {
        // What is on the device isn't known yet: try again next time
        if ((Load32(files + kFilesBits) & kFilesAreKnown) == 0)
            return ctx.r3.u32;
        for (uint32_t file = Call(ctx, base, content_catalogue_first, files);
             file != kNone && int32_t(Load32(list + pictures::kCount)) < int32_t(pictures::kMostEntries);
             file = Call(ctx, base, content_catalogue_next, files, file))
        {
            if (Call(ctx, base, content_file_get_kind, files, file) != pictures::kPictureFile)
                continue;
            // Where it is, and what it tells about itself; without both of them it is left out
            const uint32_t isBroken = Call(ctx, base, content_file_is_broken, files, file);
            if (!True(Call(ctx, base, content_file_get_place, files, file, place)) ||
                !True(Call(ctx, base, content_file_get_description, files, file, head)))
                continue;
            const uint32_t number = Load32(list + pictures::kCount), user = Load32(list + pictures::kUser);
            const h3::native::Whole size{Load64(head + kHeadSizeOfFile)}, when{Load64(head + kHeadWhen)};
            Store8(isBrokenOnStack, isBroken);
            Store32(list + pictures::kCount, number + 1);
            const uint32_t entry = Call(ctx, base, picture_list_entry_make, copy, head, head + kHeadAuthor, when, size, 0u, user, place);
            Call(ctx, base, picture_line_copy, Entry(number), entry);
        }
        // The newest file was the last one: turn the order around
        for (uint32_t i = 0; int32_t(i) < int32_t(Load32(list + pictures::kCount)) / 2; ++i)
        {
            // First keep this entry on the stack
            const uint32_t entry = Entry(i);
            Copy(copy + 8, entry + 8, 12);
            CopyBytes(copy + 20, entry + 20, 3);
            Call(ctx, base, memory_copy, copy + 24, entry + 24, pictures::kHeadSize);
            const uint32_t user = Load32(entry + 400);
            Store32(copy, pictures::kFunctions);
            Store32(copy + 400, user);
            Call(ctx, base, memory_copy, copy + 404, entry + 404, pictures::kPathSize);
            const uint32_t other = Entry(Load32(list + pictures::kCount) - i - 1);
            Copy(copy + 676, entry + 676, 16);
            Store64(copy + 696, Load64(entry + 696));
            Store64(copy + 704, Load64(entry + 704));
            Store32(copy + 712, Load32(entry + 712));
            // Then change it for the one at the other end
            Call(ctx, base, picture_line_copy, entry, other);
            Call(ctx, base, picture_line_copy, other, copy);
        }
    }
    Store32(list + pictures::kDoes, pictures::kNothing);
    Store8(list + pictures::kIsFilled, 1);
    return ctx.r3.u32;
})

// Lets go of the file of the picture that was loaded last.
//   In:  r3 the list, see picture_list
//   Out: r3 = a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(82222538, picture_list_let_go, {
    const uint32_t list = ctx.r3.u32;
    GuestFrame frame(ctx, base, 32);
    namespace pictures = picture_list;
    constexpr uint32_t kUserFilesSize = 672;
    const uint32_t user = Load32(list + pictures::kUser);
    pictures::EndWork(base, list);
    // Others can change or delete the file again
    const uint32_t last = Call(ctx, base, content_file_let_go, user * kUserFilesSize + kStoredFiles, Load32(list + pictures::kOpenFile), 1u);
    Store32(list + pictures::kOpenFile, kNone);
    return last;
})

// When a new name or a new description of a picture has been written to the storage device, puts it into the list as well.
//   In:  r3 the list, see picture_list
//   Out: r3 = a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(82222978, picture_list_end_renaming, {
    const uint32_t list = ctx.r3.u32;
    GuestFrame frame(ctx, base, 48);
    namespace pictures = picture_list;
    // Is that what goes on, and has it ended?
    if (Load32(list + pictures::kDoes) != pictures::kRenames || Load32(list + pictures::kTask) == kNone
        || pictures::Answer(list + pictures::kIsOver) != 1)
        return list;
    uint32_t last = list;
    if (pictures::Answer(list + pictures::kHasWorked) == 1)
    {
        // It has worked: is the picture still in the list?
        const uint32_t changed = Load32(list + pictures::kChanged), entry = list + pictures::kEntries + changed * pictures::kEntrySize;
        if (int32_t(changed) >= 0 && int32_t(changed) < int32_t(Load32(list + pictures::kCount)) && entry != 0)
        {
            if (Load8(list + pictures::kHasNewName) != 0)
                last = Call(ctx, base, stored_item_set_name, entry, list + pictures::kNewName);
            if (Load8(list + pictures::kHasNewText) != 0)
                last = Call(ctx, base, stored_item_set_description, entry, list + pictures::kNewText);
        }
    }
    pictures::EndWork(base, list);
    return last;
})

// Keeps the list of pictures going, once per frame: takes memory for a picture, fills the list, and ends what was done in the background:
// loading, deleting and renaming.
//   In:  r3 the list, see picture_list
//   Out: r3 = a leftover, which nobody uses
H3_REPLACE_INT(82222A98, picture_list_update, {
    const uint32_t list = ctx.r3.u32;
    GuestFrame frame(ctx, base, 80);
    namespace pictures = picture_list;
    constexpr uint32_t kMemoryKind = 2, kMostBytes = 0x96159, kMemoryOwner = 0x82761554;
    // The file: {.., +324 how many bytes the picture has}, and so many bytes are around it
    constexpr uint32_t kPictureBytes = 324, kBytesAround = 345;
    // The first byte: whether there is memory for a picture
    if (Load8(list) == 0)
    {
        const uint32_t shared = Load32(kPictureList);
        Store32(shared + pictures::kMemorySize, kMostBytes);
        const uint32_t memory = Call(ctx, base, big_memory_get, kMemoryKind, 0u, kMostBytes, kMemoryOwner);
        Store32(shared + pictures::kMemory, memory);
        if (memory != 0)
        {
            Store32(shared + pictures::kDoes, pictures::kHasBegun);
            Store8(Load32(kPictureList), 1);
        }
    }
    if (Load8(list) == 0)
        return ctx.r3.u32;
    Call(ctx, base, picture_list_fill, list);
    const auto IsOver = [&](uint32_t work) {
        return Load32(list + pictures::kDoes) == work && Load32(list + pictures::kTask) != kNone && pictures::Answer(list + pictures::kIsOver) == 1;
    };
    if (IsOver(pictures::kLoadsPicture))
    {
        if (pictures::Answer(list + pictures::kHasWorked) != 1)
        {
            Store8(list + pictures::kIsLoaded, 0);
            Store32(list + pictures::kShown, Load32(list + pictures::kLoads));
        }
        // Has all of it been read?
        else if (Load32(list + pictures::kBytesRead) >= Load32(Load32(list + pictures::kMemory) + kPictureBytes) + kBytesAround)
        {
            Store8(list + pictures::kIsLoaded, 1);
            Store32(list + pictures::kShown, Load32(list + pictures::kLoads));
        }
        Call(ctx, base, picture_list_let_go, list);
    }
    if (IsOver(pictures::kDeletes))
    {
        pictures::Answer(list + pictures::kHasWorked);
        pictures::EndWork(base, list);
        Call(ctx, base, picture_list_forget_shown, list);
    }
    return Call(ctx, base, picture_list_end_renaming, list);
})
