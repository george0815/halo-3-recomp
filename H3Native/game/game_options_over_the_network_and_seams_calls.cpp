// Functions for the options of a game as they go over the network, for seams between parts of a level, for a bit more of the data
// loader, and for calendar days.
//
// They call other functions of the game or change its memory, in the same order as the original.
// H3Native/README.md explains how to read these functions; names are guesses.

#include "game/game_state_layout.h"
#include "game/state_pieces.h"
#include "objects/call_helpers.h"
#include "replace.h"
#include "types/simulation_kinds.h"
#include "types/variables_levels.h"
#include "types/variables_matches.h"
#include "types/variables_menus.h"
#include "types/variables_network.h"
#include "types/variables_players.h"
#include "types/variables_program.h"

#include <bit>
#include <cmath>
#include <cstdint>

H3_GAME_FUNCTION(82080618, game_in_progress);
H3_GAME_FUNCTION(820807A0, game_is_playback);
H3_GAME_FUNCTION(82085528, datum_delete);
H3_GAME_FUNCTION(82088B10, resource_loader_hold_for_thread);
H3_GAME_FUNCTION(82088D50, thread_scratch_release);
H3_GAME_FUNCTION(8208D430, crt_sort);
H3_GAME_FUNCTION(8209CD60, game_state_heap_mapped_unlocked);
H3_GAME_FUNCTION(820A3EA0, status_line_print);
H3_GAME_FUNCTION(821B2290, loader_get_last_shared_file);
H3_GAME_FUNCTION(821B4360, owned_memory_release);
H3_GAME_FUNCTION(821B5D80, kept_blocks_exchange_halves);
H3_GAME_FUNCTION(821B6D90, seams_get_both_sides_loaded);
H3_GAME_FUNCTION(821B6E18, seams_state_write_begin);
H3_GAME_FUNCTION(821B7030, user_is_present);
H3_GAME_FUNCTION(821B7880, game_options_are_valid);
H3_GAME_FUNCTION(821B8578, four_players_read);
H3_GAME_FUNCTION(821B8D38, game_award_level_complete_achievements);
H3_GAME_FUNCTION(821B9100, game_note_finished);
H3_GAME_FUNCTION(821B9BE8, clock_get_date_and_time);
H3_GAME_FUNCTION(821B9D88, game_globals_write_begin);
H3_GAME_FUNCTION(821C28D8, game_variant_read);
H3_GAME_FUNCTION(821C2DB0, game_rules_begin);
H3_GAME_FUNCTION(821CE960, map_variant_begin);
H3_GAME_FUNCTION(821CEE08, map_variant_is_valid);
H3_GAME_FUNCTION(821D0388, map_variant_read);
H3_GAME_FUNCTION(821D6BB0, shared_buffer_clear_part);
H3_GAME_FUNCTION(821D7C38, player_add_at_begin);
H3_GAME_FUNCTION(821D7CC0, controllers_give_to_players);
H3_GAME_FUNCTION(821D8BC0, game_consoles_change);
H3_GAME_FUNCTION(821D8E38, game_set_own_console);
H3_GAME_FUNCTION(821E5500, campaign_get_index_of_level);
H3_GAME_FUNCTION(821EC580, piece_store_reset);
H3_GAME_FUNCTION(821F5CA8, map_name_make_path);
H3_GAME_FUNCTION(82217E98, campaign_scoring_is_allowed);
H3_GAME_FUNCTION(82219140, campaign_metagame_end_level);
H3_GAME_FUNCTION(8221BFD8, joined_table_get_handle);
H3_GAME_FUNCTION(8221C168, page_get_size_in_blocks);
H3_GAME_FUNCTION(82221228, bitstream_write_memory);
H3_GAME_FUNCTION(822212E0, bitstream_read_raw);
H3_GAME_FUNCTION(82221398, bitstream_write_bool);
H3_GAME_FUNCTION(82221648, bitstream_read_bool);
H3_GAME_FUNCTION(82221768, bitstream_read_bits);
H3_GAME_FUNCTION(82243820, rules_are_valid);
H3_GAME_FUNCTION(82243980, rules_make_valid);
H3_GAME_FUNCTION(8224AEF8, report_campaign_send);
H3_GAME_FUNCTION(822AC8E0, cache_block_release);
H3_GAME_FUNCTION(82331A98, objects_place_automatic);
H3_GAME_FUNCTION(823338B0, light_new_for_vehicle_place);
H3_GAME_FUNCTION(823D53B0, match_watcher_note_players);
H3_GAME_FUNCTION(8246B000, game_stop_for_bad_disc);
H3_GAME_FUNCTION(8247CF80, user_settings_set_insertion_point);
H3_GAME_FUNCTION(82589E70, SetThreadPriority);
H3_GAME_FUNCTION(8258E090, memory_copy);
H3_GAME_FUNCTION(8258E5C0, memory_fill);  // memset
H3_GAME_FUNCTION(8258EFF0, game_controlfp);
H3_GAME_FUNCTION(8258F280, game_strncmp);  // strncmp
H3_GAME_FUNCTION(8259E318, GetLocalTime);

namespace
{
    using namespace h3::native::objects::call_helpers;
    using namespace h3::native::game::state_pieces;
    using namespace h3::native::vars;
    namespace objects = h3::native::objects;
    namespace tls = h3::native::game::tls;  // the list of each thread: where the parts of the game's state are
    namespace ppc = h3::native::cseries::ppc;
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
    constexpr uint32_t kPhysicsIsInGameTick = 0x828A1F03;  // 1 when the physics runs as part of a tick
}

// Hands a question about a block of the level's files on to the table of blocks.
//   In:  r3 part: +4 the table
//        r4 the block
//   Out: r3 = the answer
// (name unconfirmed)
H3_REPLACE_INT(821B3508, loader_block_is_there, {
    const uint32_t part = ctx.r3.u32, block = ctx.r4.u32;
    return Call(ctx, base, page_get_size_in_blocks, Load32(part + 4), block);
})

// Notes in the loader which map on the hard disk is wanted next. Nothing happens if that is noted already.
//   In:  r3 loader: the loader {.., +40 kNone if there is no such work, .., +88 the map that is there now, 256 letters, +344 which kind, +348 the
//        map that is wanted}
//        r4 kind: the kind of map
//        r5 path: the map's path
// (name unconfirmed)
H3_REPLACE_INT(821B3790, loader_set_wanted_map, {
    const uint32_t loader = ctx.r3.u32, kind = ctx.r4.u32, path = ctx.r5.u32;
    GuestFrame frame(ctx, base, 288);
    if (Load32(loader + 40) == kNone)
        return loader;
    Store8(frame.Address(0), 0);
    // Two different names can mean the same map: compare the whole paths
    Call(ctx, base, map_name_make_path, path, frame.Address(0));
    const uint32_t result = Call(ctx, base, game_strncmp, loader + 88, frame.Address(0), 256u);
    if (result == 0 && Load32(loader + 344) == Signed16(kind))
        return result;
    // It is another one: note it
    Store32(loader + 344, Signed16(kind));
    return Call(ctx, base, memory_copy, loader + 348, frame.Address(0), 256u);
})

// Throws all blocks out that came from the last file which several levels share, and takes them out of the lists of blocks.
//   In:  r3 the loader
// (name unconfirmed)
H3_REPLACE_INT(821B3C18, loader_forget_shared_blocks, {
    const uint32_t loader = ctx.r3.u32;
    GuestFrame frame(ctx, base, 64);
    const uint32_t lastSharedFile = Call(ctx, base, loader_get_last_shared_file, loader);
    uint32_t leftover = lastSharedFile;
    if (lastSharedFile == kNone)
        return leftover;
    // Which place has the open file? 0xFFFFFFFE is the level's own one; the shared ones follow from 0x2B0C0 on
    const uint32_t openFile = lastSharedFile != 0xFFFFFFFE
        && (lastSharedFile + 1) != 4 ? Load32(((lastSharedFile + 0xAC30) << 2) + loader) : Load32(loader + 80);
    if (openFile == kNone)
        return leftover;
    // The blocks of the shared file stand in one row: where they begin, and how many
    const uint32_t firstBlock = Load32(Load32(loader + 176372) + 8);
    const uint32_t firstOfEnd = Load32(Load32(loader + 176372) + 8);
    const uint32_t blockCount = Load32(Load32(Load32(loader + 176376)) + 60);
    const uint32_t end = blockCount + firstOfEnd;
    // Each block of that file
    if (firstBlock != end)
    {
        for (uint32_t block = firstBlock; block != end; ++block)
        {
            const uint32_t files = loader + 0x2B0F4;
            const uint32_t blockNumber = Call(ctx, base, joined_table_get_handle, files, block);
            const uint32_t cache = loader + 0x2AD08;
            Call(ctx, base, cache_block_release, cache, blockNumber);
            Call(ctx, base, datum_delete, Load32(loader + 175368), blockNumber);
            Call(ctx, base, datum_delete, Load32(loader + 175652), blockNumber);
        }
    }
    const uint32_t wasReset = Call(ctx, base, piece_store_reset, Load32(loader + 176364));
    // Then the table of its contents is empty, and closed until the next one is opened
    Store8(Load32(loader + 176364) + 41, 0);
    return wasReset;
})

// Gives back the memory that an object owns.
//   In:  r3 owner: {memory, .., +8 its size, +12 the store that it comes from}
// (name unconfirmed)
H3_REPLACE_INT(821B4360, owned_memory_release, {
    const uint32_t owner = ctx.r3.u32;
    GuestFrame frame(ctx, base, 32);
    // It owns nothing
    if (Load32(owner + 8) == 0)
        return owner;
    const uint32_t store = Load32(owner + 12);
    const uint32_t memory = Load32(owner);
    Store32(owner + 8, 0);
    const uint32_t result = CallMethod(ctx, base, store, 4, memory);
    Store32(owner, 0);
    Store32(owner + 4, 0);
    return result;
})

// Takes the object down that loads data while the game runs, at the end of the program.
//   In:  nothing
//   Out: r3 = what giving the memory back leaves
// (name unconfirmed)
H3_REPLACE_INT(821B43C8, data_loader_dispose, {
    constexpr uint32_t kLoaderMemoryIsUsed = 0x8274B89C, kLoaderStore = 0x8274B8A4;
    GuestFrame frame(ctx, base, 32);
    const uint32_t loader = Load32(kDataLoader);
    // Let go of the threads and files
    if (Load32(loader + 570708) != 0)
        Store32(loader + 570708, 0);
    if (Load32(loader + 570688) != 0)
        Store32(loader + 570688, 0);
    const uint32_t blockLists = loader + 0x2B020;
    // Nothing is being read any more
    Store32(blockLists + 88, kNone);
    Store32(blockLists + 92, kNone);
    Store32(blockLists + 96, kNone);
    Store32(loader + 176076, kNone);
    Store32(loader + 176080, kNone);
    Store32(loader + 176084, kNone);
    Call(ctx, base, owned_memory_release, loader + 608);
    Store32(kDataLoader, 0);
    // Give its own memory back
    const uint32_t store = Load32(kLoaderStore);
    const uint32_t result = CallMethod(ctx, base, store, 4, Load32(kResourceStore));
    Store32(kResourceStore, 0);
    Store32(kLoaderMemoryIsUsed, 0);
    return result;
})

// Makes an object that reads packed data which lies in several pieces, and sets it to the beginning.
//   In:  r3 place_: memory for it, 28 bytes; it begins at the next multiple of 4, and +24 tells where
//        r4 pieces: {.., +4 how many pieces, +8 those: {where it begins in the data, its size}}
//   Out: r3 = the object
// (name unconfirmed)
H3_REPLACE_INT(821B44A0, packed_reader_make, {
    constexpr uint32_t kReaderFunctions = 0x8203BBC8;
    const uint32_t place = ctx.r3.u32, pieces = ctx.r4.u32;
    const uint32_t roundedUp = place + 3;
    // {its functions, +4 the pieces, +8 in which piece it is, +12 and +16 where, +20 the whole size}
    if ((roundedUp & 0xFFFFFFFC) != 0)
    {
        Store32((roundedUp & 0xFFFFFFFC) + 4, pieces);
        Store32(roundedUp & 0xFFFFFFFC, kReaderFunctions);
        Store32((roundedUp & 0xFFFFFFFC) + 8, 0);
        Store32((roundedUp & 0xFFFFFFFC) + 12, 0);
        const uint32_t piecesNow = Load32((roundedUp & 0xFFFFFFFC) + 4);
        Store32((roundedUp & 0xFFFFFFFC) + 16, 0);
        const uint32_t count = Load32(piecesNow + 4);
        // The whole size: where the last piece begins, and its size
        uint32_t allSize = 0;
        if (count != 0)
        {
            const uint32_t list = Load32(piecesNow + 8);
            const uint32_t listSize = count << 3;
            const uint32_t listEnd = listSize + list;
            allSize = Load32(listEnd - 4) + Load32(listEnd - 8);
        }
        Store32((roundedUp & 0xFFFFFFFC) + 20, allSize);
        Store32(place + 24, roundedUp & 0xFFFFFFFC);
        return roundedUp & 0xFFFFFFFC;
    }
    // No memory for it
    Store32(place + 24, 0);
    return 0;
})

// Sorts a list of entries by their first 16 bytes. Each entry goes to the left as far as needed, which is quick when the list is nearly
// in order. This is the last step of a faster way to sort.
//   In:  r3 first: the first entry, 24 bytes each
//        r4 end: the end of the list
// (name unconfirmed)
H3_REPLACE_INT(821B5468, checksums_sort_nearly_sorted, {
    const uint32_t first = ctx.r3.u32, end = ctx.r4.u32;
    constexpr uint32_t kEntryBytes = 24;
    GuestFrame frame(ctx, base, 48);
    if (first == end)
        return first;
    // Is the first 16 bytes' number of one entry smaller than that of the other?
    const auto IsSmaller = [](uint32_t entry, uint32_t other) { return int32_t(CompareBytes(entry, other, 16)) < 0; };
    // Take one entry after the other
    for (uint32_t entry = first + kEntryBytes; entry != end; entry += kEntryBytes)
    {
        // Smaller than the first one: it goes to the very front. Otherwise look for its place from the right
        uint32_t place = first;
        if (!IsSmaller(entry, first))
            for (place = entry; IsSmaller(entry, place - kEntryBytes);)
                place -= kEntryBytes;
        // Move it there; all between go one place to the right
        if (place != entry)
            Call(ctx, base, kept_blocks_exchange_halves, place, entry, entry + kEntryBytes);
    }
    return ctx.r3.u32;
})

// Gives "none". It stands where a function is needed but there is nothing to tell.
//   Out: r3 = always kNone
// (name unconfirmed)
H3_REPLACE_INT(821B6054, return_none_821b6054, {
    return kNone;
})

// Sets how important one of the program's threads is: a more important one runs first when there are not enough processors.
//   In:  r3 which: the thread's number in the table
//        r4 level: 1 (only when nobody else wants to run) to 6 or 7 (before everything else), or 0 for what the table says
//   Out: r3 = what the console answered
H3_REPLACE_INT(821B6358, thread_set_priority, {
    const uint32_t which = ctx.r3.u32, level = ctx.r4.u32;
    constexpr uint32_t kUsualLevels = 0x8203A94C;
    // The system's own numbers: idle, lowest, below normal, normal, above normal, highest; and "at once" for every other level
    constexpr int32_t kPriorities[] = {-15, -2, -1, 0, 1, 2}, kAtOnce = 15;
    // The table has 24 bytes for each thread
    const uint32_t wanted = level == 0 ? Load32(kUsualLevels + which * 24) : level;
    const uint32_t priority = wanted >= 1 && wanted <= 6 ? kPriorities[wanted - 1] : kAtOnce;
    return Call(ctx, base, SetThreadPriority, Load32(kThreadHandles + which * 4), priority);
})

// Works out for a part of the level which of its openings lead to another part that isn't loaded now.
//   In:  r3 level: the tag of the level
//        r4 out: gets one bit for each opening, 64 bytes
//        r5 part: the number of the part
//   Out: r3 = the same as argument 2
// (name unconfirmed)
H3_REPLACE_INT(821B65C0, seams_get_open_clusters, {
    const uint32_t level = ctx.r3.u32, out = ctx.r4.u32, part = ctx.r5.u32;
    GuestFrame frame(ctx, base, 32);
    // {.., +20 how many parts, +24 the parts, 108 bytes each {.., +12 the tag with their shape}}
    const uint32_t shape = TagData(Load32(Load32(TagData(level) + 24) + part * 108 + 12));
    // Begin with everything 0
    Call(ctx, base, memory_fill, out, 0u, 64u);
    // 24 bytes for each opening {.., +20 which seam it belongs to, or -1}. The seams have a bit each: both sides are loaded
    for (uint32_t i = 0; int32_t(i) < int32_t(Load32(shape + 36)); ++i)
    {
        const uint32_t seam = SignedShort(Load32(shape + 40) + i * 24 + 20);
        const uint32_t loadedAt = TlsSlot(ctx, tls::kStructureSeams) + 0x8500 + uint32_t(int32_t(seam) >> 5) * 4;
        const bool isClosed = seam != kNone && (Load32(loadedAt) & ShiftBit(seam & 31)) != 0;
        // One bit for each opening, 32 in a word
        const uint32_t word = out + (i >> 5) * 4, bit = ShiftBit(i & 31);
        Store32(word, isClosed ? Load32(word) & ~bit : Load32(word) | bit);
    }
    return out;
})

// Takes one part of the level out of all seams. The links that no part needs any more are removed, and the others move together.
//   In:  r4 part: the number of the part
//   Out: r3 = where the new bits were worked out
// (name unconfirmed)
H3_REPLACE_INT(821B6A28, structure_seams_part_goes_away, {
    constexpr uint32_t kSeamBytes = 516, kLinkBytes = 16, kNoPart = 255;
    const uint32_t part = ctx.r4.u32;
    GuestFrame frame(ctx, base, 64);
    const auto Seams = [&ctx] { return TlsSlot(ctx, tls::kStructureSeams); };
    const uint32_t definition = TagData(Load32(Load32(TagData(Load32(kScenarioTagNumber)) + 24) + part * 108 + 12));
    // 516 bytes for each seam {the part on the one side, the part on the other side (bytes, 255 is none), +2 how many links, +4 the links,
    // 16 bytes each {.., +12 and +13 the opening on each side, +14 and +15 one more number for each side}}
    uint32_t seam = Seams() + 1024;
    for (uint32_t i = 0; int32_t(i) < int32_t(Load32(definition + 12)); ++i, seam += kSeamBytes)
    {
        const uint32_t links = seam + 4;
        const bool isOnSecondSide = Signed8(Load8(seam + 1)) == part;
        if (!isOnSecondSide && Signed8(Load8(seam)) != part)
            continue;
        // Forget the numbers of this side in all links
        const uint32_t side = isOnSecondSide ? 1 : 0;
        Store8(seam + side, kNoPart);
        for (uint32_t link = 0; int32_t(link) < Short(seam + 2); ++link)
        {
            Store8(links + link * kLinkBytes + 12 + side, kNoPart);
            Store8(links + link * kLinkBytes + 14 + side, kNoPart);
        }
        // A link without any side is removed: those behind it move one place forward
        for (uint32_t link = 0; int32_t(link) < Short(seam + 2);)
        {
            const uint32_t linkAt = links + link * kLinkBytes;
            if (Load8(linkAt + 12) != kNoPart || Load8(linkAt + 13) != kNoPart)
            {
                ++link;
                continue;
            }
            for (uint32_t moved = link; int32_t(moved) < Short(seam + 2) - 1; ++moved)
                Copy(links + moved * kLinkBytes, links + (moved + 1) * kLinkBytes, kLinkBytes);
            Store16(seam + 2, Load16(seam + 2) - 1);
        }
    }
    // Work out which of the 64 seams have both sides loaded, a bit for each; and at +34056 this part isn't loaded any more
    const uint32_t bothSides = frame.Address(0);
    Call(ctx, base, seams_get_both_sides_loaded, bothSides);
    Store32(Seams() + 34048, Load32(bothSides));
    Store32(Seams() + 34052, Load32(bothSides + 4));
    Store32(Seams() + 34056, Load32(Seams() + 34056) & ~ShiftBit(part));
    return bothSides;
})

// Tells for each of the 64 seams whether the parts on both sides are loaded.
//   In:  r3 out: gets one bit for each, 8 bytes
H3_REPLACE_INT(821B6D90, seams_get_both_sides_loaded, {
    const uint32_t out = ctx.r3.u32;
    Store32(out, 0);
    Store32(out + 4, 0);
    uint32_t entry = TlsSlot(ctx, tls::kStructureSeams) + 1024;
    for (uint32_t seam = 0; seam < 64; ++seam)
    {
        // 255 means that this side isn't loaded
        const uint32_t isBoth = Load8(entry) == 255 || Load8(entry + 1) == 255 ? 0u : 1u;
        const uint32_t word = uint32_t(int32_t(seam) >> 5);
        const uint32_t wordOffset = word << 2;
        const uint32_t old = Load32(wordOffset + out);
        uint32_t bits = 0;
        // Set the seam's bit, or clear it
        if (True(isBoth))
        {
            const uint32_t bit = ShiftBit(seam & 0x1F);
            bits = bit | old;
        }
        else
        {
            const uint32_t bitToo = ShiftBit(seam & 0x1F);
            bits = old & ~bitToo;
        }
        Store32(wordOffset + out, bits);
        // 516 bytes for each seam
        entry = entry + 516;
    }
    return ctx.r3.u32;
})

// Gets a new piece of memory in which the main thread writes the state of the seams.
//   In:  r3 owner: gets which piece, and which thread took it
//        r4 name: the name of the piece
//        r5 a second name
//        r6 bytes: how many bytes
//   Out: r3 = where this thread sees it
// (name unconfirmed)
H3_REPLACE_INT(821B6E18, seams_state_write_begin, {
    constexpr uint32_t kGameStateSetStructureSeamGlobals = 0x821B65B0;
    const uint32_t owner = ctx.r3.u32, name = ctx.r4.u32, secondName = ctx.r5.u32, bytes = ctx.r6.u32;
    GuestFrame frame(ctx, base, 32);
    return TakeStatePiece(ctx, base, kGameBlock, owner, name, secondName, bytes, tls::kStructureSeams, kGameStateSetStructureSeamGlobals);
})

// The same as the function before, without the text that says what for.
//   In:  r3 scope: gets which piece it is
//        r4 bytes: and r5: only handed on
//   Out: r3 = the address
// (name unconfirmed)
H3_REPLACE_INT(821B6EB8, seams_state_write_begin_plain, {
    constexpr uint32_t kPlace = 0x820009C0;
    const uint32_t scope = ctx.r3.u32, bytes = ctx.r4.u32, name = ctx.r5.u32;
    return Call(ctx, base, seams_state_write_begin, scope, name, kPlace, bytes);
})

// Ends the writing of the state of the seams.
//   In:  r3 scope: +4 which piece it is
//   Out: r3 = what the called function leaves
// (name unconfirmed)
H3_REPLACE_INT(821B6ED0, seams_state_write_end, {
    const uint32_t scope = ctx.r3.u32;
    const uint32_t buffer = Load32(scope + 4);
    Store32(tls::kStructureSeams + Load32(ctx.r13.u32), 0);
    return Call(ctx, base, shared_buffer_clear_part, 3u, buffer);
})

// Starts all parts of the game when the program begins: 92 of them, in a fixed order, from a table.
//   In:  nothing
H3_REPLACE_INT(821B7098, game_initialize, {
    constexpr uint32_t kSystems = 0x820397F0, kGameGlobalsName = 0x8203BD68, kGameGlobalsStore = 0x8274B8D0;
    GuestFrame frame(ctx, base, 32);
    // Memory for what is known about the game itself
    const uint32_t game = Call(ctx, base, game_globals_write_begin, kGameGlobalsStore, kGameGlobalsName, 0u, 0xFE40u);
    Store32(tls::kGameGlobals + Load32(ctx.r13.u32), game);
    Call(ctx, base, memory_fill, game, 0u, 0xFE40u);
    const uint32_t wantsFloatFaults = Load8(kChecksRounding);
    Store32(game + 4, 0);
    // (For the makers of the game: a wrong calculation shall stop the program)
    if (wantsFloatFaults != 0)
        Call(ctx, base, game_controlfp, 0x100001Fu, 0xFFFFFu);
    // Then the function of each part
    // 48 bytes for each part; its first word is the function for the start of the program
    for (uint32_t i = 0; i < 92; ++i)
        CallIndirect(ctx, base, Load32(kSystems + i * 48));
    return ctx.r3.u32;
})

// Puts all objects into the level that are there from the beginning, and the lights at their places.
//   In:  r3 isInside: 1 if the caller has prepared the memory already
//   Out: r3 = what the last function leaves
// (name unconfirmed)
H3_REPLACE_INT(821B7440, game_begin_place_objects_and_lights, {
    const uint32_t isInside = ctx.r3.u32;
    GuestFrame frame(ctx, base, 64);
    const uint32_t scope = frame.Address(0);
    Store32(scope, isInside == 0 ? Call(ctx, base, resource_loader_hold_for_thread) : 0);
    // Which objects depends on the kind of game
    uint32_t leftover = Call(ctx, base, objects_place_automatic, Load32(TlsSlot(ctx, kGame) + 16), 0u);
    const uint32_t gameKind = Load32(TlsSlot(ctx, kGame) + 16), level = Load32(kScenario);
    // The lights: +464 of the level how many, +468 the places, 140 bytes each, which begin with the number of the kind; +476 how
    // many kinds, +480 the kinds, 48 bytes each {.., +12 the tag}
    for (uint32_t i = 0; int32_t(i) < int32_t(Load32(level + 464)); ++i)
    {
        const uint32_t scenario = Load32(kScenario), entry = Load32(scenario + 468) + i * 140, kind = SignedShort(entry);
        if (int32_t(kind) < 0 || int32_t(kind) >= int32_t(Load32(scenario + 476)))
            continue;
        const uint32_t tag = Load32(Load32(scenario + 480) + kind * 48 + 12);
        leftover = tag != kNone ? Call(ctx, base, light_new_for_vehicle_place, tag, i, gameKind == 4 ? 1u : 0u, entry) : tag;
    }
    // Give back the memory that was prepared here
    return isInside == 0 ? Call(ctx, base, thread_scratch_release, scope) : leftover;
})

// Tells the part for sessions which consoles and players the new game has.
//   In:  r3 leftoverFirst: only given back
//   Out: r3 = what the last function leaves
// (name unconfirmed)
H3_REPLACE_INT(821B7538, game_begin_tell_session, {
    const uint32_t leftoverFirst = ctx.r3.u32;
    GuestFrame frame(ctx, base, 48);
    uint32_t leftover = leftoverFirst;
    // Not if the same level only begins again: then they are still the same
    if (Load8(kLevelIsKept) == 0)
    {
        // Which of 16 places have a console, and the address of each, 6 bytes
        Call(ctx, base, game_consoles_change, Load32(TlsSlot(ctx, kGame) + 58672), TlsSlot(ctx, kGame) + 0xE534);
        // And which one is this console, if that is known?
        const uint32_t ownAddress = Load8(TlsSlot(ctx, kGame) + 58772) != 0 ? TlsSlot(ctx, kGame) + 0xE595 : 0;
        leftover = Call(ctx, base, game_set_own_console, ownAddress);
        uint32_t address = TlsSlot(ctx, kGame) + 0xE5A0;
        for (uint32_t player = 0; player < 16; ++player)
        {
            if (Load8(address) != 0)
            {
                // Each of up to 16 players
                leftover = Call(ctx, base, player_add_at_begin, player, address, 0u);
            }
            address = address + 296;
        }
        uint32_t isBegun = 0;
        if (TlsSlot(ctx, kGame) != 0 && (Load8(TlsSlot(ctx, kGame)) != 0 || Load8(TlsSlot(ctx, kGame) + 1) != 0))
            isBegun = 1;
        // Is a film played (+320)? Then the controllers are given to the players anew
        if (!(!True(isBegun) || Load16(TlsSlot(ctx, kGame) + 320) == 0))
            leftover = Call(ctx, base, controllers_give_to_players, 1u);
        if (Load8(kSimulation) != 0 && Load8(kSimulationIsStopped) == 0)
        {
            const uint32_t state = Load32(Load32(kSimulationWorld) + 8);
            // Not in the states of the match's world where it is only watched or taken down
            if (!h3::native::simulation_world::IsFilm(state))
                return Call(ctx, base, match_watcher_note_players, Load32(kSimulationWatcher));
        }
    }
    return leftover;
})

// Makes sure that the options of a game contain usable rules and a usable changed map; otherwise begins a new, empty one.
//   In:  r3 options: the options {.., +552 the rules, .., +1168 the changed map, .., +1424 (in it) which level it belongs to}
// (name unconfirmed)
H3_REPLACE_INT(821B7828, game_options_make_map_valid, {
    const uint32_t options = ctx.r3.u32;
    GuestFrame frame(ctx, base, 16);
    Call(ctx, base, rules_make_valid, options + 552);
    const uint32_t map = options + 1168;
    const uint32_t isValid = Call(ctx, base, map_variant_is_valid, map);
    if (True(isValid))
        return isValid;
    // An empty one for the same level
    return Call(ctx, base, map_variant_begin, map, Load32(options + 1424));
})

// Reads the options of a game from a message, number by number, each with just as many bits as it needs. At the end it is checked
// whether they make sense, because the message comes from another machine.
//   In:  r3 the message
//        r4 options: where to put them
//   Out: r3 = 1 if they are right
// (name unconfirmed)
H3_REPLACE_INT(821B8100, game_options_read_from_network, {
    constexpr uint32_t kPath = 36, kPathLetters = 260, kRules = 552, kMap = 1168;
    const uint32_t message = ctx.r3.u32, options = ctx.r4.u32;
    GuestFrame frame(ctx, base, 48);
    const auto Bits = [&](uint32_t count) { return Call(ctx, base, bitstream_read_bits, message, count); };
    const auto Bit = [&] { return Call(ctx, base, bitstream_read_bool, message); };
    // {the kind of game, +4 how the consoles work together, +5 how far, +6 ticks in a second, +8 the game's number (64 bits), +16 where the
    // random numbers begin, +20 the language, +24 probably the version of the simulation, +28 the campaign, +32 the level}
    Store32(options, Bits(3));
    Store8(options + 4, Bits(3));
    Store8(options + 5, Bits(2));
    Store16(options + 6, Bits(6));
    Call(ctx, base, bitstream_read_raw, message, options + 8, 64u);
    Store32(options + 16, Bits(32));
    Store32(options + 20, Bits(4));
    Store32(options + 24, Bits(8));
    Store32(options + 28, Bits(32));
    Store32(options + 32, Bits(32));
    // The path of the level, letter by letter, up to a 0
    bool hasEnd = false;
    for (uint32_t i = 0; !hasEnd && i < kPathLetters; ++i)
    {
        const uint32_t letter = Bits(8);
        Store8(options + kPath + i, letter);
        hasEnd = uint8_t(letter) == 0;
    }
    // It didn't end: the message is broken, and is marked so. The rest is read all the same
    if (!hasEnd)
    {
        Store8(options + kPath + kPathLetters - 1, 0);
        Store8(message + 20, 1);
    }
    // {+296 which parts of the level are loaded first, +332 what the campaign's players carry at the beginning, +298 to +301 not known, +302 a
    // test of the makers, +304 whether a film is played, +306 not known, +308 and +312 where in the film, +316 the difficulty, +318 where
    // the level begins}
    Store16(options + 296, Bits(6));
    const bool isRead = True(Call(ctx, base, four_players_read, message, options + 332));
    Store8(options + 298, Bit());
    Store8(options + 299, Bits(5) - 1);
    Store8(options + 300, Bit());
    Store8(options + 301, Bit());
    Store8(options + 302, Bit());
    Store16(options + 304, Bits(2));
    Store8(options + 306, Bit());
    Store32(options + 308, Bits(32));
    Store32(options + 312, Bits(32));
    Store16(options + 316, Bits(2));
    Store16(options + 318, Bits(2));
    // {+320 how points are counted in the campaign, +322 whether they are, +323 not known, +324 and +328 the skulls that are on, one bit each,
    // +452 the server has put the players together, +460 and from which list, 92 bytes}
    Store16(options + 320, Bits(2));
    Store8(options + 322, Bit());
    Store8(options + 323, Bit());
    Store32(options + 324, Bits(32));
    Store32(options + 328, Bits(32));
    Store8(options + 452, Bit());
    Call(ctx, base, bitstream_read_raw, message, options + 460, 736u);
    // The rules, if they are sent; otherwise the usual ones
    bool isRight = isRead;
    if (True(Bit()))
        isRight = isRead && True(Call(ctx, base, game_variant_read, options + kRules, message)) && Load32(options + kRules) != 0
            && True(Call(ctx, base, rules_are_valid, options + kRules));
    else
        Call(ctx, base, game_rules_begin, options + kRules, 0u);
    // The changed map. A useless one doesn't matter: an empty one takes its place
    isRight = isRight && True(Call(ctx, base, map_variant_read, options + kMap, message));
    if (isRight && !True(Call(ctx, base, map_variant_is_valid, options + kMap)))
        Call(ctx, base, map_variant_begin, options + kMap, Load32(options + kMap + 256));
    // The machines and the players
    Call(ctx, base, bitstream_read_raw, message, options + 58656, 864u);
    Call(ctx, base, bitstream_read_raw, message, options + 58768, 0x9400u);
    // Good only when everything together makes sense
    return True(Call(ctx, base, game_options_are_valid, options)) && isRight ? 1 : 0;
})

// Writes what the four players of the campaign carry at the beginning into a message, if there is something; otherwise only a 0.
//   In:  r3 the message
//        r4 block: four entries of 30 bytes; the first byte is 1 if the entry is used
//   Out: r3 = the message
// (name unconfirmed)
H3_REPLACE_INT(821B84F8, four_players_write_if_any, {
    const uint32_t message = ctx.r3.u32, block = ctx.r4.u32;
    GuestFrame frame(ctx, base, 32);
    for (uint32_t index = 0; index < 4; ++index)
    {
        const uint32_t entry = block + index * 30;
        if (Load8(entry) == 0)
            continue;
        // 1: here it comes. 960 bits are 120 bytes
        Call(ctx, base, bitstream_write_bool, message, 1u);
        Call(ctx, base, bitstream_write_memory, message, block, 960u);
        return message;
    }
    // 0: none of the four carries anything special
    Call(ctx, base, bitstream_write_bool, message, 0u);
    return message;
})

// Reads what the function before has written.
//   In:  r3 the message
//        r4 block: where to put it
//   Out: r3 = 1 if the message was long enough
H3_REPLACE_INT(821B8578, four_players_read, {
    const uint32_t message = ctx.r3.u32, block = ctx.r4.u32;
    GuestFrame frame(ctx, base, 16);
    // Read it from the message, each number with as many bits as it was written with
    const uint32_t isThere = Call(ctx, base, bitstream_read_bool, message);
    if (True(isThere))
        Call(ctx, base, bitstream_read_raw, message, block, 960u);
    const uint32_t isTooLong = int32_t(Load32(message + 24)) <= int32_t(Load32(message + 8) << 3) ? 0u : 1u;
    const uint32_t isBroken = Load8(message + 20) != 0 ? 1 : isTooLong;
    return (uint32_t(uint8_t(isBroken)) == 0 ? 1u : 0u);
})

// Compares two numbers for sorting: small ones first, and kNone at the end.
//   In:  r3 first: where the first number is
//        r4 second: where the second one is
//   Out: r3 = 1, 0 or -1
H3_REPLACE_INT(821B8708, compare_users_none_last, {
    const uint32_t first = ctx.r3.u32, second = ctx.r4.u32;
    const uint32_t firstNumber = Load32(first);
    const uint32_t secondNumber = Load32(second);
    // The first one is kNone: it goes behind the other one, or both are the same
    if (firstNumber == kNone)
    {
        if (secondNumber != kNone || int32_t(firstNumber) > int32_t(secondNumber))
            return 1;
        if (int32_t(firstNumber) < int32_t(secondNumber))
            return kNone;
        return 0;
    }
    if (secondNumber == kNone)
        return kNone;
    // Two real numbers
    if (int32_t(firstNumber) > int32_t(secondNumber))
        return 1;
    if (int32_t(firstNumber) < int32_t(secondNumber))
        return kNone;
    return 0;
})

// Fills in this console and its first player in the options of a game that is played alone: the address, which controller, no name and no look.
//   In:  r4 options: the options {.., +58656 one bit for each console, +58660 their addresses, 6 bytes each, +58756 (byte) 1: the own one is
//        known, +58757 its address, .., +58768 16 players, 296 bytes each}
//   Out: r3 = the address of the player's look
// (name unconfirmed)
H3_REPLACE_INT(821B8750, game_options_add_own_player, {
    constexpr uint32_t kCompareUsersNoneLast = 0x821B8708, kMultiplayer = 2;  // a kind of game
    constexpr uint32_t kUsers = 4, kAddressBytes = 6, kAllPlayersBytes = 4736, kLookBytes = 30, kNoColor = 255;
    const uint32_t options = ctx.r4.u32, console = options + 58660, ownConsole = options + 58757, player = options + 58768;
    GuestFrame frame(ctx, base, 80);
    // Only console 0 takes part, and that is this one
    Store32(options + 58656, 1);
    CopyBytes(console, kOwnAddress, kAddressBytes);
    Store8(options + 58756, 1);
    CopyBytes(ownConsole, console, kAddressBytes);
    // Which users have a controller (one byte each), and the list of the controllers. At first: nobody
    const uint32_t hasController = frame.Address(0), controllers = frame.Address(16);
    for (uint32_t i = 0; i < kUsers; ++i)
    {
        Store8(hasController + i, 0);
        Store32(controllers + i * 4, kNone);
    }
    // The first controller at which somebody sits, or the first of all. Those without a controller are sorted behind it
    uint32_t controller = 0;
    while (controller < kUsers && Load8(kInputState + 18 + controller) == 0)
        ++controller;
    if (controller == kUsers)
        controller = 0;
    Store32(controllers, controller);
    Store8(hasController + controller, 1);
    Call(ctx, base, crt_sort, controllers, kUsers, 4u, kCompareUsersNoneLast);
    // The first player {(byte) 1: is there, +1 (byte) 1: isn't there any more, +2 (2 bytes) which user of the console, +4 the controller, +8 the
    // console, +14 the number (8 bytes), +24 the name (16 letters), +56 the look, .., +256 not known: 1 except in a multiplayer game}
    Call(ctx, base, memory_fill, player, 0u, kAllPlayersBytes);
    Store8(player, 1);
    Store8(player + 1, 0);
    CopyBytes(player + 8, ownConsole, kAddressBytes);
    Store16(player + 2, 0);
    Store32(player + 4, Load32(controllers));
    SetToZero(player + 14, 8);
    Store8(player + 15, kNoColor);
    Store8(player + 16, kNoColor);
    Store8(player + 17, kNoColor);
    // No name and no look
    Store16(player + 24, 0);
    Store16(player + 54, 0);
    Call(ctx, base, memory_fill, player + 56, 0u, kLookBytes);
    Store32(player + 256, Load32(options) != kMultiplayer ? 1 : 0);
    return ctx.r3.u32;
})

// Sets how the game works together with other consoles, and shows that in a line for the makers of the game.
//   In:  r3 kind: which way: none, local, synchronous or distributed, as client or server (types/simulation_kinds.h)
//   Out: r3 = nothing of use
// (name unconfirmed)
H3_REPLACE_INT(821B8CA0, game_set_simulation_kind, {
    constexpr uint32_t kTextFormat = 0x8203AE44, kLineName = 0x8203BDA8, kSimulationNames = 0x8274B578;
    const uint32_t kind = ctx.r3.u32;
    GuestFrame frame(ctx, base, 32);
    Store8(TlsSlot(ctx, kGame) + 20, kind);
    const uint32_t nameOffset = kind << 2;
    // Its name from the table of the six ways
    return Call(ctx, base, status_line_print, kLineName, kTextFormat, Load32(kSimulationNames + nameOffset));
})

// Tells whether the game goes on when one of several players of the campaign has died. It doesn't with the first of the skulls ("Iron"):
// then all begin again at the last checkpoint.
//   In:  nothing
//   Out: r3 = 1 or 0; always 1 outside of the campaign
// (name unconfirmed)
H3_REPLACE_INT(821B8CF8, game_can_lose_co_op_player, {
    if (Load32(TlsSlot(ctx, kGame) + 16) == 1)
        return ((Load32(TlsSlot(ctx, kGame) + 340) & 1) == 0 ? 1u : 0u);
    return 1u;
})

// Ends a game that was won. In the campaign the points are written down and the next level will come; in multiplayer only the round is over.
//   In:  nothing
// (name unconfirmed)
H3_REPLACE_INT(821B9010, game_won, {
    constexpr uint32_t kCampaignLevelIsWon = 0x8295E715;
    GuestFrame frame(ctx, base, 32);
    const uint32_t isInProgress = Call(ctx, base, game_in_progress);
    if (!True(isInProgress))
        return isInProgress;
    const uint32_t gameKind = Load32(TlsSlot(ctx, kGame) + 16);
    // The campaign
    if (gameKind == 1)
    {
        Call(ctx, base, game_award_level_complete_achievements);
        const uint32_t hasScore = Call(ctx, base, campaign_scoring_is_allowed);
        if (True(hasScore))
            Call(ctx, base, campaign_metagame_end_level);
        const uint32_t isPlayback = Call(ctx, base, game_is_playback);
        uint32_t leftover = isPlayback;
        // In a film nothing is saved
        if (!True(isPlayback))
        {
            const uint32_t totals = Load8(kCampaignHasPoints) != 0 ? kCampaignTotalPoints : 0;
            const uint32_t scores = TlsSlot(ctx, tls::kCampaignScore) != 0
                && (Load32(TlsSlot(ctx, tls::kCampaignScore) + 9260) & 2) != 0 ? TlsSlot(ctx, tls::kCampaignScore) : 0;
            leftover = Call(ctx, base, report_campaign_send, TlsSlot(ctx, kGame) + 16, scores, totals);
        }
        // Only set here, and set back when the program starts
        Store8(kCampaignLevelIsWon, 1);
        return leftover;
    }
    if (gameKind != 2)
        return isInProgress;
    Call(ctx, base, game_note_finished);
    return isInProgress;
})

// Notes that the game is finished and how many ticks remain until the picture changes.
//   In:  nothing
// (name unconfirmed)
H3_REPLACE_INT(821B9100, game_note_finished, {
    constexpr uint32_t kSevenSeconds = 0x820397E8;  // 7.0
    ppc::FlushModeOff flushModeOff(ctx);
    // Only once
    if (Load8(TlsSlot(ctx, kGame) + 63528) != 0)
        return ctx.r3.u32;
    Store8(TlsSlot(ctx, kGame) + 63528, 1);
    const double seconds = Real(kSevenSeconds);
    const uint32_t ticksPerSecond = SignedShort(TlsSlot(ctx, kGameTime) + 4);
    // 7 seconds, counted in ticks
    Store32(TlsSlot(ctx, kGame) + 63532, ToWhole(Single(ToReal(ticksPerSecond) * seconds + Real(kHalf))));
    Store8(TlsSlot(ctx, kGame) + 63529, 0);
    return ctx.r3.u32;
})

// Lets the players at this console begin the level at a later place ("Rally Point") from now on. That is written into their profiles.
//   In:  r3 point: 0 to 3
H3_REPLACE_INT(821B9180, game_insertion_point_unlock, {
    const uint32_t point = ctx.r3.u32;
    GuestFrame frame(ctx, base, 48);
    if (int16_t(point) < 0)
        return point;
    if (int16_t(point) >= 4)
        return point;
    // What kind of game is it? 1 is the campaign, 2 a multiplayer game
    if (Load32(TlsSlot(ctx, kGame) + 16) != 1)
        return point;
    const uint32_t isPlayback = Call(ctx, base, game_is_playback);
    if (True(isPlayback))
        return isPlayback;
    const uint32_t levelIndex = Call(ctx, base, campaign_get_index_of_level, Load32(TlsSlot(ctx, kGame) + 44),
        Load32(TlsSlot(ctx, kGame) + 48));
    // There are bits for 32 levels in a profile
    if (Signed16(levelIndex) > 31)
        return levelIndex;
    // Each controller at which somebody with a profile sits
    for (uint32_t controller = 0; controller != kNone; controller = NextUser(controller))
    {
        const uint32_t offset = controller * 2512;
        const uint32_t isPresent = Call(ctx, base, user_is_present, offset + kConsoleUsers);
        if (True(isPresent))
            Call(ctx, base, user_settings_set_insertion_point, offset + kUserSettingsKept, Signed16(levelIndex), point, 1u, 1u);
    }
    return ctx.r3.u32;
})

// Gives the date and the time of the console's clock.
//   In:  r3 out: gets {year, month, day, hour, minute, second}
//   Out: r3 = what the console answered
H3_REPLACE_INT(821B9BE8, clock_get_date_and_time, {
    const uint32_t out = ctx.r3.u32;
    GuestFrame frame(ctx, base, 32);
    SetToZero(out, 24);
    // (The answer to this question isn't used)
    Call(ctx, base, game_state_heap_mapped_unlocked, 1u);
    const uint32_t result = Call(ctx, base, GetLocalTime, frame.Address(0));
    // {year, month, day of the week, day, hour, minute, second, thousandths}, 2 bytes each. The day of the week is left out
    const uint32_t month = Load16(frame.Address(2));
    const uint32_t day = Load16(frame.Address(6));
    const uint32_t hour = Load16(frame.Address(8));
    const uint32_t minute = Load16(frame.Address(10));
    const uint32_t second = Load16(frame.Address(12));
    Store32(out, Load16(frame.Address(0)));
    Store32(out + 4, month);
    Store32(out + 8, day);
    Store32(out + 12, hour);
    Store32(out + 16, minute);
    Store32(out + 20, second);
    return result;
})

// Tells whether today is one of nine special days, such as Halloween (October 31) or Christmas (December 25).
//   In:  nothing
//   Out: r3 = 1 to 9, or 0 on other days
H3_REPLACE_INT(821B9C70, calendar_get_special_day, {
    GuestFrame frame(ctx, base, 48);
    Call(ctx, base, clock_get_date_and_time, frame.Address(0));
    const uint32_t month = Load32(frame.Address(4));
    // January 1, April 22, May 5, July 4 and 7
    switch (month)
    {
    case 1:
        return Load32(frame.Address(8)) == 1 ? 1u : 0u;
    case 4:
        return Load32(frame.Address(8)) == 22 ? 2 : 0;
    case 5:
        return Load32(frame.Address(8)) == 5 ? 3 : 0;
    case 7:
    {
        const uint32_t dayInJuly = Load32(frame.Address(8));
        // July 4, and Bungie Day, July 7 (the game's makers celebrate the 7)
        if (dayInJuly == 4)
            return 4;
        return dayInJuly == 7 ? 5 : 0;
    }
    default:
        // October 31, November 11, December 12 and 25
        switch (month)
        {
        case 10:
            return Load32(frame.Address(8)) == 31 ? 6 : 0;
        case 11:
            return Load32(frame.Address(8)) == 11 ? 7 : 0;
        case 12:
        {
            const uint32_t dayInDecember = Load32(frame.Address(8));
            if (dayInDecember == 12)
                return 8;
            return dayInDecember == 25 ? 9 : 0;
        }
        }
        break;
    }
    return 0;
})

// Gets a new piece of memory in which the main thread writes what is known about the game itself.
//   In:  r3 owner: gets which piece, and which thread took it
//        r4 name: the name of the piece
//        r5 a second name
//        r6 bytes: how many bytes
//   Out: r3 = where this thread sees it
// (name unconfirmed)
H3_REPLACE_INT(821B9D88, game_globals_write_begin, {
    constexpr uint32_t kGameStateSetTls128 = 0x821B7088;
    const uint32_t owner = ctx.r3.u32, name = ctx.r4.u32, secondName = ctx.r5.u32, bytes = ctx.r6.u32;
    GuestFrame frame(ctx, base, 32);
    return TakeStatePiece(ctx, base, kGameBlock, owner, name, secondName, bytes, tls::kGameGlobals, kGameStateSetTls128);
})

// The same as the function before, without the text that says what for.
//   In:  r3 scope: gets which piece it is
//        r4 bytes: and r5: only handed on
//   Out: r3 = the address
// (name unconfirmed)
H3_REPLACE_INT(821B9E28, game_globals_write_begin_plain, {
    constexpr uint32_t kPlace = 0x820009C0;
    const uint32_t scope = ctx.r3.u32, bytes = ctx.r4.u32, name = ctx.r5.u32;
    return Call(ctx, base, game_globals_write_begin, scope, name, kPlace, bytes);
})

// Ends the writing of what is known about the game itself.
//   In:  r3 scope: +4 which piece it is
//   Out: r3 = what the called function leaves
// (name unconfirmed)
H3_REPLACE_INT(821B9E40, game_globals_write_end, {
    const uint32_t scope = ctx.r3.u32;
    const uint32_t buffer = Load32(scope + 4);
    Store32(tls::kGameGlobals + Load32(ctx.r13.u32), 0);
    return Call(ctx, base, shared_buffer_clear_part, 3u, buffer);
})

// Notes that something in the physics needs work, or does it at once when that is allowed now.
//   In:  r3 the state; the mark is at +5
// (name unconfirmed)
H3_REPLACE_INT(821BA700, physics_note_first_need, {
    const uint32_t state = ctx.r3.u32;
    if (Load8(kPhysicsIsInGameTick) != 0)
        return Call(ctx, base, game_stop_for_bad_disc);
    Store8(state + 5, 1);
    return state;
})

// The same as the function before, with another mark.
//   In:  r3 the state; the mark is at +6
// (name unconfirmed)
H3_REPLACE_INT(821BA720, physics_note_second_need, {
    const uint32_t state = ctx.r3.u32;
    if (Load8(kPhysicsIsInGameTick) != 0)
        return Call(ctx, base, game_stop_for_bad_disc);
    Store8(state + 6, 1);
    return state;
})

// The same as the function before, with a third mark.
//   In:  r3 the state; the mark is at +7
// (name unconfirmed)
H3_REPLACE_INT(821BA740, physics_note_third_need, {
    const uint32_t state = ctx.r3.u32;
    if (Load8(kPhysicsIsInGameTick) != 0)
        return Call(ctx, base, game_stop_for_bad_disc);
    Store8(state + 7, 1);
    return state;
})
