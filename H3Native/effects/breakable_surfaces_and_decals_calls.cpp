// Functions for glass and other surfaces that break, for marks on walls ("decals"), and for the tables of effects.
//
// They call other functions of the game or change its memory, in the same order as the original.
// H3Native/README.md explains how to read these functions; names are guesses.

#include "game/game_state_layout.h"
#include "game/state_pieces.h"
#include "objects/call_helpers.h"
#include "replace.h"
#include "types/variables_drawing.h"
#include "types/variables_levels.h"
#include "types/variables_program.h"

#include <bit>
#include <cmath>
#include <cstdint>

H3_GAME_FUNCTION(8209B308, vector3d_normalize);
H3_GAME_FUNCTION(8209E468, breakable_surface_set_get);
H3_GAME_FUNCTION(8209E520, structure_bsp_get_breakable_surface_set_count);
H3_GAME_FUNCTION(8209FB10, matrix4x3_inverse_transform_point);
H3_GAME_FUNCTION(8209FBF0, matrix4x3_inverse_transform_vector);
H3_GAME_FUNCTION(820AAE70, datum_new);
H3_GAME_FUNCTION(820F6DD8, effect_make);  // effect_create_at_object_helper
H3_GAME_FUNCTION(82116310, hit_notes_make_effects);  // effects_dispose_from_old_structure_bsp_helper
H3_GAME_FUNCTION(82142468, thread_notes_clear);
H3_GAME_FUNCTION(8215ECD8, buffer_lock);
H3_GAME_FUNCTION(8215F828, thread_buffer_unlock);
H3_GAME_FUNCTION(821AD6D0, file_delete);
H3_GAME_FUNCTION(821D6BB0, shared_buffer_clear_part);
H3_GAME_FUNCTION(821EC160, data_make);
H3_GAME_FUNCTION(821EC288, data_dispose);
H3_GAME_FUNCTION(821EC580, piece_store_reset);
H3_GAME_FUNCTION(82228C40, stored_file_make_begin);
H3_GAME_FUNCTION(82228F08, stored_files_list);
H3_GAME_FUNCTION(8222B590, breakable_surfaces_reset);
H3_GAME_FUNCTION(8222B888, breakable_surface_add_to_break);
H3_GAME_FUNCTION(8222BCB8, breakable_hits_take_entry);
H3_GAME_FUNCTION(8222CC80, structure_bsp_get_instance_geometry);
H3_GAME_FUNCTION(8222D0E0, breakable_surfaces_take_state);
H3_GAME_FUNCTION(82232580, decal_counts_take_state);
H3_GAME_FUNCTION(82232658, decal_vertices_make);
H3_GAME_FUNCTION(82232708, decal_buffer_dispose);
H3_GAME_FUNCTION(82232768, decal_indices_make);
H3_GAME_FUNCTION(82232858, decal_messages_take_state);
H3_GAME_FUNCTION(82232AB0, shared_list_clear_256);
H3_GAME_FUNCTION(82234120, record_112_set);
H3_GAME_FUNCTION(822865E0, resource_cache_new);
H3_GAME_FUNCTION(82286810, cache_delete_all_entries);
H3_GAME_FUNCTION(822B3F08, particles_initialize_for_new_map);
H3_GAME_FUNCTION(822B3FC0, particles_dispose_from_old_map);
H3_GAME_FUNCTION(822B4620, contrails_initialize_for_new_map);
H3_GAME_FUNCTION(822B46D8, contrails_dispose_from_old_map);
H3_GAME_FUNCTION(822B6598, light_volumes_initialize_for_new_map);
H3_GAME_FUNCTION(822B6AD0, beams_initialize_for_new_map);
H3_GAME_FUNCTION(8245A200, vertex_buffer_lock);
H3_GAME_FUNCTION(8245A268, vertex_buffer_unlock);
H3_GAME_FUNCTION(8245A2D0, corner_buffer_make);
H3_GAME_FUNCTION(8258DEF0, memory_move);
H3_GAME_FUNCTION(8258E090, memory_copy);
H3_GAME_FUNCTION(8258E518, memory_copy_words);
H3_GAME_FUNCTION(8258E5C0, memory_fill);  // memset
H3_GAME_FUNCTION(8259EB68, CompareFileTime);  // map_shared_files_match_helper
H3_GAME_FUNCTION(825A7618, D3DResource_Release);
H3_GAME_FUNCTION(825A77B0, D3DDevice_CreateIndexBuffer);

namespace
{
    using namespace h3::native::objects::call_helpers;
    using namespace h3::native::game::state_pieces;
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
    // the state of all surfaces that can break: {may they, has something changed, +4 how many, +8 parts of the level, +12 and +16 a ring
    // of 127 hits}
    constexpr uint32_t kDecalCounts = 424;  // counters for marks on walls

    // Places in the game's memory
}

// Fills in the frame of a file for the rules of a game: the head, empty rules, and the end.
//   In:  r3 file: the memory for it
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(82228E68, stored_rules_file_make, {
    const uint32_t file = ctx.r3.u32;
    GuestFrame frame(ctx, base, 48);
    // The head of every such file (312 bytes); it says what the file is and who made it
    Call(ctx, base, stored_file_make_begin, file);
    Store32(file + 324, 0);
    // All rules are 0; the original clears them twice
    const uint32_t rules = file + 328;
    Call(ctx, base, memory_fill, rules, 0u, 608u);
    Call(ctx, base, memory_fill, rules, 0u, 608u);
    // "mpvr", its size and version
    Store32(file + 312, 0x6D707672);
    Store16(file + 322, 1);
    Store32(file + 316, 624);
    Store16(file + 320, 3);
    // "_eof", the end
    Store32(file + 936, 0x5F656F66);
    Store32(file + 940, 17);
    Store16(file + 944, 1);
    Store16(file + 946, 1);
    Store32(file + 948, 0);
    Store8(file + 952, 0);
    return file;
})

// Deletes the oldest files that the game has saved by itself, until there are few enough and they take little enough space.
//   In:  r3 kind: the kind of file
//   Out: r3 = 1 if it worked
// (name unconfirmed)
H3_REPLACE_INT(822290F8, autosaved_files_make_room, {
    constexpr uint32_t kBytesWanted = 0x82745CE4;  // for each kind of file: how many bytes shall be free
    constexpr uint32_t kFileBytes = 536, kMostFiles = 26;
    const uint32_t kind = ctx.r3.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 14176);
    // How many files there are, the free room in bytes, their sizes, and their descriptions {.., +528 when it was written}
    const uint32_t countAt = frame.Address(0), freeAt = frame.Address(4), sizes = frame.Address(16), files = frame.Address(128);
    Store32(countAt, 0);
    Store32(freeAt, 0);
    while (true)
    {
        const uint32_t isListed = Call(ctx, base, stored_files_list, kind, files, sizes, kMostFiles, countAt, freeAt);
        if (!True(isListed))
            return isListed;
        // Which of them is the oldest one, and how much do they take together?
        const uint32_t count = Load32(countAt);
        uint32_t oldest = kNone, fileBytes = 0;
        for (uint32_t file = 0; int32_t(file) < int32_t(count); ++file)
        {
            const uint32_t size = Load32(sizes + file * 4);
            if (oldest == kNone || int32_t(Call(ctx, base, CompareFileTime, files + oldest * kFileBytes + 528, files + file * kFileBytes + 528)) > 0)
                oldest = file;
            fileBytes += size;
        }
        // There is room enough: nothing to do
        const int32_t freeBytes = int32_t(Load32(freeAt)), wanted = int32_t(Load32(kBytesWanted + kind * 4));
        if (freeBytes > wanted)
            return isListed;
        // To delete them wouldn't make enough room, and there aren't too many: leave them
        if (int32_t(fileBytes + uint32_t(freeBytes)) <= wanted && int32_t(count) < int32_t(kMostFiles))
            return isListed;
        const uint32_t oldFile = files + oldest * kFileBytes, oldSize = sizes + oldest * 4;
        if (!True(Call(ctx, base, file_delete, oldFile)))
            return isListed;
        // Close the gap in both lists, and look again
        const uint32_t behind = count - oldest - 1;
        Call(ctx, base, memory_move, oldFile, oldFile + kFileBytes, behind * kFileBytes);
        Call(ctx, base, memory_move, oldSize, oldSize + 4, behind * 4);
        Store32(countAt, count - 1);
    }
})

// Takes a piece of the game state for surfaces that break, and makes the table for 64 breaks that are drawn at a time.
//   Out: r3 = that table
H3_REPLACE_INT(82229B08, breakable_surfaces_initialize, {
    constexpr uint32_t kNameOfState = 0x8203E694, kNameOfBreaks = 0x8203E6C0, kStateOwner = 0x8278306C, kBreaksOwner = 0x82783078;
    GuestFrame frame(ctx, base, 32);
    // {is it on, was something broken, how many sets, which parts of the level, the hits, the sets}
    const uint32_t breakable = Call(ctx, base, breakable_surfaces_take_state, kStateOwner, kNameOfState, 0u, 0x3CE18u);
    Store32(Load32(ctx.r13.u32) + tls::kBreakableSurfaces, breakable);
    // 64 entries of 1124 bytes. Each thread notes where they are in its own memory (+172, +332)
    const uint32_t breaks = Call(ctx, base, data_make, kNameOfBreaks, 64u, 1124u, 0u, kBreaksOwner);
    Store32(Load32(ctx.r13.u32) + tls::kBrokenSurfaces, breaks);
    // From now on surfaces can break
    Store8(TlsSlot(ctx, tls::kBreakableSurfaces), 1);
    Store8(TlsSlot(ctx, tls::kBreakableSurfaces) + 1, 0);
    return breaks;
})

// Throws the table of breaks away.
//   Out: r3 = what the last function leaves
H3_REPLACE_INT(82229BA8, breakable_surfaces_dispose, {
    GuestFrame frame(ctx, base, 32);
    const uint32_t done = Call(ctx, base, data_dispose, TlsSlot(ctx, tls::kBrokenSurfaces));
    Store32(tls::kBrokenSurfaces + Load32(ctx.r13.u32), 0);
    return done;
})

// Makes all surfaces whole for a new level.
//   Out: r3 = what the last function leaves
H3_REPLACE_INT(82229BF0, breakable_surfaces_initialize_for_new_map, {
    GuestFrame frame(ctx, base, 32);
    // +41 allows to use the table; then it is emptied
    Store8(TlsSlot(ctx, tls::kBrokenSurfaces) + 41, 1);
    Call(ctx, base, piece_store_reset, TlsSlot(ctx, tls::kBrokenSurfaces));
    // All surfaces are whole; the original empties the table a second time
    Call(ctx, base, breakable_surfaces_reset);
    const uint32_t cleared = Call(ctx, base, piece_store_reset, TlsSlot(ctx, tls::kBrokenSurfaces));
    // No sets have a number yet, and no part of the level is loaded
    Store32(TlsSlot(ctx, tls::kBreakableSurfaces) + 4, 0);
    Store32(TlsSlot(ctx, tls::kBreakableSurfaces) + 8, 0);
    return cleared;
})

// Notes that the table of breaks doesn't belong to a level any more.
//   Out: r3 as it was
H3_REPLACE_INT(82229C58, breakable_surfaces_dispose_from_old_map, {
    Store8(TlsSlot(ctx, tls::kBrokenSurfaces) + 41, 0);
    return ctx.r3.u32;
})

// Gives each set of breakable surfaces in the new parts of the level its place in the list of all sets.
//   In:  r3 parts: one bit for each part of the level that is new
//   Out: r3 = what the last function leaves
// (name unconfirmed)
H3_REPLACE_INT(82229C70, breakable_surfaces_initialize_for_new_structure_bsp, {
    constexpr uint32_t kMostParts = 16, kMostInstances = 4096, kPartBytes = 108, kPlacesOfParts = 0x1CDF8, kPlacesOfInstances = 0x1CE18;
    const uint32_t parts = ctx.r3.u32;
    GuestFrame frame(ctx, base, 96);
    const uint32_t scenario = Load32(kScenario);
    // {.., +4 how many sets there are so far, +8 the parts of the level that are done, a bit each, .., for each part (2 bytes) where its own sets
    // begin, for each body in it (2 bytes) where those of the body begin}
    const auto Surfaces = [&] { return TlsSlot(ctx, tls::kBreakableSurfaces); };
    // Gives numbers to so many sets, and notes the first one
    const auto Number = [&](uint32_t at, uint32_t sets)
    {
        if (sets == 0)
        {
            Store16(at, kNone);
            return;
        }
        const uint32_t countAt = Surfaces() + 4, count = Load32(countAt);
        Store16(at, count);
        Store32(countAt, count + sets);
    };
    uint32_t last = parts;
    for (uint32_t part = 0; part < kMostParts; ++part)
    {
        // Only parts that have come and aren't done yet
        const uint32_t bit = ShiftBit(part);
        if ((bit & parts) == 0 || (bit & Load32(Surfaces() + 8)) != 0)
            continue;
        // The surfaces in the part itself, then those in each body in it
        Number(Surfaces() + kPlacesOfParts + part * 2, Load32(TagData(Load32(Load32(scenario + 24) + part * kPartBytes + 12)) + 228));
        const uint32_t places = Surfaces() + kPlacesOfInstances + part * kMostInstances * 2;
        for (uint32_t instance = 0; instance < kMostInstances; ++instance)
        {
            last = Call(ctx, base, structure_bsp_get_breakable_surface_set_count, part, instance);
            Number(places + instance * 2, last);
        }
        Store32(Surfaces() + 8, bit | Load32(Surfaces() + 8));
    }
    return last;
})

// Makes all surfaces whole again: fills the first entry, and copies it over all others.
//   Out: r3 = the address of the second entry
// (name unconfirmed)
H3_REPLACE_INT(8222B590, breakable_surfaces_reset, {
    constexpr uint32_t kNewestHit = 12, kOldestHit = 16, kEntries = 3576, kEntrySize = 56, kBytesOfTheRest = 0x1BFC8;
    GuestFrame frame(ctx, base, 96);
    const auto Surfaces = [&] { return TlsSlot(ctx, tls::kBreakableSurfaces); };
    // An entry {its last break, +4 (byte) is one of its surfaces cracked, +8 a bit for each whole surface, 32 bytes, +40 its hits, 16 bytes}
    const uint32_t whole = frame.Address(0);
    Store32(whole, kNone);
    Store8(whole + 4, 0);
    FillWords(whole + 8, kNone, 12);
    // This is the first one. The copy to the second place overlaps itself: so the first entry fills the whole table
    const uint32_t first = Surfaces() + kEntries;
    Call(ctx, base, memory_copy, first, whole, kEntrySize);
    const uint32_t second = Surfaces() + kEntries + kEntrySize;
    Call(ctx, base, memory_copy_words, second, first, kBytesOfTheRest);
    // No hits either
    Store32(Surfaces() + kOldestHit, kNone);
    Store32(Surfaces() + kNewestHit, 0);
    return second;
})

// Tells whether a surface is still whole.
//   In:  r3 part: the part of the level
//        r4 instance: the piece of the building, or kNone
//        r5 set: the set of surfaces
//        r6 the surface
//   Out: r3 = 1 or 0
// (name unconfirmed)
H3_REPLACE_INT(8222B760, breakable_surface_is_whole, {
    const uint32_t part = ctx.r3.u32, instance = ctx.r4.u32, set = ctx.r5.u32, surface = ctx.r6.u32;
    GuestFrame frame(ctx, base, 32);
    // The first set of this part or piece; 56 bytes for each set
    const uint32_t sets = Call(ctx, base, breakable_surface_set_get, part, instance);
    if (sets != 0)
    {
        const uint32_t offset = set * 56;
        const uint32_t setAt = offset + sets;
        if (setAt != 0)
        {
            // Whole only if the part of the level is loaded, and the surface's bit is still set (32 in a word, from +8 on)
            const uint32_t isLoaded = part > 15 || (ShiftBit(part) & Load32(kActiveParts)) == 0 ? 0u : 1u;
            if (True(isLoaded) && (ShiftBit(surface & 0x1F) & (Load32(((uint32_t(int32_t(surface) >> 5) + 2) << 2) + setAt))) != 0)
                return 1;
        }
    }
    return 0;
})

// Notes that a surface is broken.
//   In:  r3 part: the part of the level
//        r4 instance: the piece of the building, or kNone
//        r5 set: the set of surfaces
//        r6 the surface
//   Out: r3 = what the called function leaves
// (name unconfirmed)
H3_REPLACE_INT(8222B810, breakable_surface_mark_broken, {
    const uint32_t part = ctx.r3.u32, instance = ctx.r4.u32, set = ctx.r5.u32, surface = ctx.r6.u32;
    GuestFrame frame(ctx, base, 32);
    if (Load8(TlsSlot(ctx, tls::kBreakableSurfaces)) == 0)
        return part;
    const uint32_t sets = Call(ctx, base, breakable_surface_set_get, part, instance);
    if (sets == 0)
        return sets;
    const uint32_t offset = set * 56;
    const uint32_t setAt = offset + sets;
    if (setAt == 0)
        return sets;
    // One bit for each surface, 32 in a word, from +8 on. Broken: the bit goes away
    const uint32_t word = uint32_t(int32_t(surface) >> 5);
    const uint32_t wordOffset = word << 2;
    const uint32_t bits = setAt + 8;
    Store32(wordOffset + bits, Load32(wordOffset + bits) & ~ShiftBit(surface & 0x1F));
    // Notes that something is new, for those who draw it
    Store8(TlsSlot(ctx, tls::kBreakableSurfaces) + 2, 1);
    return sets;
})

// Adds a surface to the break that is drawn for its set in this tick; makes a new one if there is none yet.
//   In:  r3 point: where it was hit
//        r4 direction: in which direction
//        r5 damage: the kind of damage
//        r6 part: the part of the level
//        r7 instance: the piece of the building, or kNone
//        r8 set: the set of surfaces
//        r9 the surface
//        r10 eighth: a number to note
//   Out: r3 = what the last function leaves
// (name unconfirmed)
H3_REPLACE_INT(8222B888, breakable_surface_add_to_break, {
    constexpr uint32_t kSetBytes = 56, kBreakBytes = 1124, kMostBreaks = 64, kPartBytes = 108, kInstanceBytes = 120;
    const uint32_t eighth = ctx.r10.u32, surface = ctx.r9.u32, set = ctx.r8.u32, instance = ctx.r7.u32, part = ctx.r6.u32, damage = ctx.r5.u32;
    const uint32_t direction = ctx.r4.u32, point = ctx.r3.u32;
    GuestFrame frame(ctx, base, 128);
    // A set: {the break that belongs to it now, ..}
    const uint32_t sets = Call(ctx, base, breakable_surface_set_get, part, instance), setAt = sets + set * kSetBytes;
    if (sets == 0 || setAt == 0)
        return sets;
    // A break: {.., +4 one bit for each surface, .., +1064 the kind of damage, +1068 .., +1080 the point, +1092 the direction, +1104 the break
    // before it, +1108 a number of the caller, +1112 the tick, +1116 the set, +1120 (2 bytes) the body, +1122 (byte) the part of the level}
    const auto Break = [&](uint32_t which) { return TlsElement(ctx, tls::kBrokenSurfaces, which, kBreakBytes); };
    const auto AddSurface = [&](uint32_t breakAt)
    {
        const uint32_t word = breakAt + 4 + uint32_t(int32_t(surface) >> 5) * 4;
        Store32(word, ShiftBit(surface & 31) | Load32(word));
    };
    const auto Tick = [&] { return Load32(TlsSlot(ctx, kGameTime) + 12); };
    const uint32_t oldBreak = Load32(setAt);
    uint32_t last = sets;
    // The first hit of this set in this tick: a new break, as long as there is room
    if (oldBreak == kNone || Load32(Break(oldBreak) + 1112) != Tick())
    {
        last = TlsSlot(ctx, tls::kBrokenSurfaces);
        if (int32_t(Load32(last + 60)) < int32_t(kMostBreaks))
        {
            const uint32_t level = TagData(Load32(Load32(Load32(kScenario) + 24) + part * kPartBytes + 12));
            const uint32_t newBreak = Call(ctx, base, datum_new, last);
            Store32(setAt, newBreak);
            const uint32_t breakAt = Break(newBreak), pointAt = breakAt + 1080, directionAt = breakAt + 1092;
            // Who did it, with what, when and where
            Store32(breakAt + 1108, eighth);
            Copy(breakAt + 1064, damage, 4);
            Store32(breakAt + 1104, oldBreak);
            Store8(breakAt + 1122, part);
            Store16(breakAt + 1120, instance);
            Store32(breakAt + 1116, set);
            Store32(breakAt + 1112, Tick());
            AddSurface(breakAt);
            if (instance == kNone)
            {
                Copy(pointAt, point, 12);
                Copy(directionAt, direction, 12);
            }
            else
            {
                // In a body of the level: turn both into its own space
                const uint32_t body = Load32(level + 436) + instance * kInstanceBytes;
                Call(ctx, base, matrix4x3_inverse_transform_point, body, point, pointAt);
                Call(ctx, base, matrix4x3_inverse_transform_vector, body, direction, directionAt);
            }
            // The direction has to be of length one
            Call(ctx, base, vector3d_normalize, directionAt);
            last = directionAt;
        }
    }
    // Now add the surface to the break
    if (const uint32_t breakNow = Load32(setAt); breakNow != kNone)
        AddSurface(Break(breakNow));
    return last;
})

// Breaks a surface that is named by its place in the list of surfaces.
//   In:  r3 part: the part of the level
//        r4 instance: the piece of the building, or kNone
//        r5 the surface
//        r6 point: where it was hit
//        r7 damage: the kind of damage
//   Out: r3 = what the last function leaves
// (name unconfirmed)
H3_REPLACE_INT(8222BAA0, breakable_surface_break_by_index, {
    const uint32_t part = ctx.r3.u32, instance = ctx.r4.u32, surface = ctx.r5.u32, point = ctx.r6.u32, damage = ctx.r7.u32;
    GuestFrame frame(ctx, base, 32);
    // Where the surfaces are: of the part itself, or of the kind of piece that this one is a copy of
    const uint32_t geometry = instance == kNone ? Load32(kStructureTable + (((TlsSlot(ctx, tls::kThreadIndex) << 6) + part) << 2))
        : (SignedShort((Load32(TagData(Load32(Load32(Load32(kScenario) + 24) + part * 108 + 12)) + 436)) + instance * 120
        + 52)) * 184 + Load32(kStructurePieces + (TlsSlot(ctx, tls::kThreadIndex) << 8) + part * 12) + 20;
    const uint32_t surfaces = Load32(geometry + 64);
    uint32_t out = point;
    if (Load8(TlsSlot(ctx, tls::kBreakableSurfaces)) == 0)
        return out;
    // 12 bytes for each surface {.., +6 which one it is in its set, +8 the set, ..}
    const uint32_t offset = surface * 12;
    const uint32_t surfaceAt = surfaces + offset;
    return Call(ctx, base, breakable_surface_add_to_break, point, 0u, damage, part, instance, SignedShort(surfaceAt + 8),
        SignedShort(surfaceAt + 6), surface);
})

// Tells whether a certain edge is the shortest one of a surface.
//   In:  r3 geometry: the shapes {.., +64 the surfaces (12 bytes each, +2 the first edge), .., +76 the edges, .., +88 the corners}
//        r4 the surface
//        r5 the edge
//   Out: r3 = 1 or 0
// (name unconfirmed)
H3_REPLACE_INT(8222BBD0, surface_edge_is_shortest, {
    ppc::FlushModeOff flushModeOff(ctx);
    constexpr uint32_t kSurfaceBytes = 12, kEdgeBytes = 12, kCornerBytes = 16;
    const uint32_t edge = ctx.r5.u32, surface = ctx.r4.u32, geometry = ctx.r3.u32;
    const uint32_t edges = Load32(geometry + 76), corners = Load32(geometry + 88),
        firstEdge = Load16(Load32(geometry + 64) + surface * kSurfaceBytes + 2);
    double smallest = Real(kLargest);
    uint32_t shortest = kNone, edgeNow = firstEdge;
    // Go once around the surface
    do
    {
        // An edge, 2 bytes each: {its two corners, +4 and +6 the next edge on each side, +8 and +10 the surfaces on both sides}
        const uint32_t entry = edges + edgeNow * kEdgeBytes, from = corners + Load16(entry) * kCornerBytes,
            to = corners + Load16(entry + 2) * kCornerBytes;
        const double x = Single(Real(to) - Real(from)), y = Single(Real(to + 4) - Real(from + 4)), z = Single(Real(to + 8) - Real(from + 8));
        const double lengthSquared = Single(y * y + Single(x * x + Single(z * z)));
        if (lengthSquared < smallest)
        {
            shortest = edgeNow;
            smallest = lengthSquared;
        }
        // Which one is next depends on the side of the edge that the surface lies on
        edgeNow = Load16(entry + (SignedShort(entry + 10) == surface ? 6 : 4));
    } while (edgeNow != firstEdge);
    return shortest == edge ? 1 : 0;
})

// Gives the next entry of the ring of 127 hits. If the ring is full, the oldest hit is forgotten.
//   Out: r3 = the entry
// (name unconfirmed)
H3_REPLACE_INT(8222BCB8, breakable_hits_take_entry, {
    constexpr int32_t kMostHits = 127;
    constexpr uint32_t kHitBytes = 28, kSetBytes = 56, kHitsOfSet = 16;
    GuestFrame frame(ctx, base, 32);
    // {.., +12 the entry to use next, +16 the oldest one or kNone, .., +26 the hits: {(2 bytes) the set, +2 (2 bytes) the part of the level, +4
    // (2 bytes) the body in it, ..}}
    const auto Surfaces = [&] { return TlsSlot(ctx, tls::kBreakableSurfaces); };
    const uint32_t oldest = Load32(Surfaces() + 16), entry = Load32(Surfaces() + 12);
    // The first of all
    if (oldest == kNone)
    {
        Store32(Surfaces() + 12, 1);
        Store32(Surfaces() + 16, 0);
        return entry;
    }
    const auto Next = [](uint32_t number) { return uint32_t(int32_t(number + 1) % kMostHits); };
    if (entry != oldest)
    {
        Store32(Surfaces() + 12, Next(entry));
        return entry;
    }
    // The ring is full. Take the oldest hit out of the list of its set {.., +40 the numbers of its hits, a byte each}
    const uint32_t hit = Surfaces() + 26 + entry * kHitBytes, sets = Call(ctx, base, breakable_surface_set_get, SignedShort(hit + 2),
        SignedShort(hit + 4));
    const uint32_t itsHits = (sets != 0 ? sets + SignedShort(hit) * kSetBytes : 0) + 40;
    for (uint32_t i = 0; i < kHitsOfSet; ++i)
    {
        if (Signed8(Load8(itsHits + i)) == entry)
            Store8(itsHits + i, kNone);
    }
    // Now the oldest hit is the one behind the new one
    const uint32_t next = Next(Load32(Surfaces() + 12));
    Store32(Surfaces() + 12, next);
    Store32(Surfaces() + 16, next);
    return entry;
})

// Notes a hit on a surface that isn't broken by it, so that a crack can be drawn there.
//   In:  r3 point: where it was hit
//        r4 part: the part of the level
//        r5 instance: the piece of the building, or kNone
//        r6 the surface
//   Out: r3 = what the called function leaves
// (name unconfirmed)
H3_REPLACE_INT(8222BDE8, breakable_hits_add, {
    const uint32_t point = ctx.r3.u32, part = ctx.r4.u32, instance = ctx.r5.u32, surface = ctx.r6.u32;
    GuestFrame frame(ctx, base, 96);
    // Which surface of which piece? {.., +6 (2 bytes) its material, +8 (2 bytes) the set to which it belongs}
    constexpr uint32_t kSurfaceBytes = 12, kSetBytes = 56;
    const uint32_t geometry = Call(ctx, base, structure_bsp_get_instance_geometry, part, instance, frame.Address(0));
    const uint32_t itsSurface = Load32(geometry + 64) + surface * kSurfaceBytes;
    const uint32_t sets = Call(ctx, base, breakable_surface_set_get, part, instance);
    if (sets == 0)
        return sets;
    const uint32_t set = sets + SignedShort(itsSurface + 8) * kSetBytes;
    if (set == 0)
        return sets;
    // A set has room for 16 hits: from +40 on one byte for each, 255 where nothing is. The last free one is taken; without one nothing is added
    constexpr uint32_t kHitsOfSet = 16, kFree = 255;
    uint32_t freePlace = kNone;
    for (uint32_t i = 0; i < kHitsOfSet; i++)
        if (Load8(set + 40 + i) == kFree)
            freePlace = i;
    if (freePlace == kNone)
        return sets;
    // The new hit {when, +4 the material, +6 the set, +8 the part, +10 the piece, +12 the surface, +16 the place}. The hits begin at +20
    constexpr uint32_t kHitBytes = 28;
    const uint32_t newest = Load32(TlsSlot(ctx, tls::kBreakableSurfaces) + 12);
    const uint32_t hit = Call(ctx, base, breakable_hits_take_entry);
    Store8(set + 40 + freePlace, hit);
    const uint32_t entry = TlsSlot(ctx, tls::kBreakableSurfaces) + 20 + newest * kHitBytes;
    Store32(entry, Load32(TlsSlot(ctx, kGameTime) + 12));
    Store16(entry + 4, Load16(itsSurface + 6));
    Store16(entry + 6, Load16(itsSurface + 8));
    Store16(entry + 8, part);
    Store16(entry + 10, instance);
    Store16(entry + 12, surface);
    Copy(entry + 16, point, 12);
    return hit;
})

// Takes a piece of the game state for surfaces that break.
//   In:  r3 owner: gets which piece, and which thread took it
//        r4 name: the name of the piece
//        r5 a second name
//        r6 bytes: how many bytes
//   Out: r3 = where this thread sees it
H3_REPLACE_INT(8222D0E0, breakable_surfaces_take_state, {
    constexpr uint32_t kGameStateSetBreakableSurfaceGlobals = 0x82229AE0;
    const uint32_t owner = ctx.r3.u32, name = ctx.r4.u32, secondName = ctx.r5.u32, bytes = ctx.r6.u32;
    GuestFrame frame(ctx, base, 32);
    return TakeStatePiece(ctx, base, kGameBlock, owner, name, secondName, bytes, tls::kBreakableSurfaces, kGameStateSetBreakableSurfaceGlobals);
})

// The same without a second name.
//   In:  r3 out: gets which piece, and which thread took it
//        r4 size: how many bytes
//        r5 name: the name of the piece
//   Out: r3 = where this thread sees it
H3_REPLACE_INT(8222D180, breakable_surfaces_take_state_plain, {
    constexpr uint32_t kPlace = 0x820009C0;
    const uint32_t out = ctx.r3.u32, size = ctx.r4.u32, name = ctx.r5.u32;
    return Call(ctx, base, breakable_surfaces_take_state, out, name, kPlace, size);
})

// Gives that piece of the game state back.
//   In:  r3 taken: what the function above wrote
//   Out: r3 = what the last function leaves
H3_REPLACE_INT(8222D198, breakable_surfaces_give_state_back, {
    const uint32_t taken = ctx.r3.u32;
    const uint32_t piece = Load32(taken + 4);
    Store32(tls::kBreakableSurfaces + Load32(ctx.r13.u32), 0);
    return Call(ctx, base, shared_buffer_clear_part, 3u, piece);
})

// Takes a piece of the game state for the table of breaks that are drawn, and connects the table with it.
//   In:  r3 owner: gets which piece, and which thread took it
//        r4 bytes: how many bytes
//        r5 name: the name of the piece
//   Out: r3 = where this thread sees it
H3_REPLACE_INT(8222D1B8, breakable_breaks_take_state, {
    constexpr uint32_t kGameStateConnectBreakableSurfaceSetBrokenEvents = 0x82229AF0;
    const uint32_t owner = ctx.r3.u32, bytes = ctx.r4.u32, name = ctx.r5.u32;
    GuestFrame frame(ctx, base, 32);
    return TakeStateTable(ctx, base, kGameBlock, owner, name, bytes, tls::kBrokenSurfaces, kGameStateConnectBreakableSurfaceSetBrokenEvents);
})

// Gives that piece of the game state back.
//   In:  r3 taken: what the function above wrote
//   Out: r3 = what the last function leaves
H3_REPLACE_INT(8222D258, breakable_breaks_give_state_back, {
    const uint32_t taken = ctx.r3.u32;
    Store32(tls::kBrokenSurfaces + Load32(ctx.r13.u32), 0);
    return Call(ctx, base, shared_buffer_clear_part, 3u, Load32(taken + 4));
})

// Adds a number with another one to a small table that finds it quickly.
//   In:  r3 map: the table: 1024 lists, then up to 4096 entries of 8 bytes, then {how many, which bits choose the list}
//        r4 key: the number
//        r6 keyToo: the number again, as it is stored
//        r7 value: what belongs to it
//   Out: r3 = 1, or 0 if the table is full
// (name unconfirmed)
H3_REPLACE_INT(8222D278, number_map_add, {
    const uint32_t map = ctx.r3.u32, key = ctx.r4.u32, keyToo = ctx.r6.u32, value = ctx.r7.u32;
    const uint32_t count = SignedShort(map + 34816);
    if (int32_t(count) >= 4096)
        return 0;
    // Which of the lists: the lowest bits of the number say it
    const uint32_t mask = Load16(map + 34818);
    const uint32_t listOffset = Signed16(mask & key) << 1;
    const uint32_t firstOfList = Load16(listOffset + map);
    // The new entry comes first in its list, and the old first one after it
    Store16(map + 34816, count + 1);
    Store16(listOffset + map, count);
    // {the number, the next entry, what belongs to it}
    const uint32_t entryOffset = count << 3;
    const uint32_t entryAt = entryOffset + map;
    Store16(entryAt + 2052, keyToo);
    Store32(((count + 256) << 3) + map, value);
    Store16(entryAt + 2054, firstOfList);
    return 1;
})

// Makes the memory for the corners of marks on walls.
//   In:  r3 buffer: {.., +4 how many, +8 the memory}
//   Out: r3 = what the called function leaves
// (name unconfirmed)
H3_REPLACE_INT(8222D308, vertex_buffer_make_for_marks, {
    const uint32_t buffer = ctx.r3.u32;
    return Call(ctx, base, corner_buffer_make, buffer + 8, 1u, Load32(buffer + 4));
})

// Makes the memory for the list of corners of marks on walls, two bytes for each entry.
//   In:  r3 buffer: {.., +4 how many, +8 kind, +10 how many, +12 the memory}
//   Out: r3 = the memory, or 0
// (name unconfirmed)
H3_REPLACE_INT(8222D318, index_buffer_make_for_marks, {
    const uint32_t buffer = ctx.r3.u32;
    GuestFrame frame(ctx, base, 16);
    constexpr uint32_t kBytesPerEntry = 2, kKind = 5;
    const uint32_t count = Load32(buffer + 4), canDraw = Load32(kGraphicsDeviceMade);
    Store8(buffer + 8, kKind);
    Store16(buffer + 10, count);
    // Without a graphics device (a server) there is no memory for it
    const uint32_t memory = canDraw != 0 ? Call(ctx, base, D3DDevice_CreateIndexBuffer, count * kBytesPerEntry, 0u, 1u) : 0;
    Store32(buffer + 12, memory);
    return memory;
})

// Makes all tables for marks on walls: kinds, counters, a list of messages, the marks, and twice the memory for their corners.
//   Out: r3 = what the last function leaves
H3_REPLACE_INT(8222E650, decals_initialize, {
    constexpr uint32_t kNameOfSystems = 0x8203E6F4, kNameOfCounters = 0x8203E704, kNameOfMessages = 0x8203E714, kNameOfMarks = 0x8203E734,
        kCountersOwner = 0x82783090, kMessagesOwner = 0x8278309C, kSystemsOwner = 0x827830A8, kMarksOwner = 0x827830B4, kDecalOrderFirst = 0x827830D8;
    GuestFrame frame(ctx, base, 32);
    // Up to 704 kinds of marks in use at a time, 80 bytes each
    const uint32_t systems = Call(ctx, base, data_make, kNameOfSystems, 704u, 80u, 0u, kSystemsOwner);
    Store32(Load32(ctx.r13.u32) + tls::kDecalSystems, systems);
    // Eight counters
    const uint32_t counters = Call(ctx, base, decal_counts_take_state, kCountersOwner, kNameOfCounters, 0u, 32u);
    Store32(Load32(ctx.r13.u32) + tls::kDecalCounts, counters);
    // Drawing and the game run at the same time, so they tell each other by messages what to add and to delete
    const uint32_t messages = Call(ctx, base, decal_messages_take_state, kMessagesOwner, kNameOfMessages, 0u, 2084u, 4u);
    Store32(Load32(ctx.r13.u32) + tls::kDecalMessages, messages);
    Call(ctx, base, shared_list_clear_256, messages);
    // Up to 704 marks, 196 bytes each
    const uint32_t marks = Call(ctx, base, data_make, kNameOfMarks, 704u, 196u, 0u, kMarksOwner);
    Store32(Load32(ctx.r13.u32) + tls::kDecals, marks);
    // The memory for the corners and their order, for each of two uses
    Call(ctx, base, decal_vertices_make, kDecalCorners);
    Call(ctx, base, decal_indices_make, kDecalOrderFirst);
    Call(ctx, base, decal_vertices_make, kDecalCornersSecond);
    const uint32_t done = Call(ctx, base, decal_indices_make, kDecalOrder);
    // All eight counters to 0
    Store32(TlsSlot(ctx, tls::kDecalCounts), 0);
    Store32(TlsSlot(ctx, tls::kDecalCounts) + 4, 0);
    Store32(TlsSlot(ctx, tls::kDecalCounts) + 8, 0);
    Store32(TlsSlot(ctx, tls::kDecalCounts) + 12, 0);
    Store32(TlsSlot(ctx, tls::kDecalCounts) + 16, 0);
    Store32(TlsSlot(ctx, tls::kDecalCounts) + 20, 0);
    Store32(TlsSlot(ctx, tls::kDecalCounts) + 24, 0);
    Store32(TlsSlot(ctx, tls::kDecalCounts) + 28, 0);
    return done;
})

// Forgets all marks when a level begins.
//   Out: r3 = the address of a list that is cleared, too
H3_REPLACE_INT(8222E788, decals_initialize_for_new_map, {
    GuestFrame frame(ctx, base, 32);
    // +41 allows to use the table; then it is emptied
    Store8(TlsSlot(ctx, tls::kDecalSystems) + 41, 1);
    Call(ctx, base, piece_store_reset, TlsSlot(ctx, tls::kDecalSystems));
    Store8(TlsSlot(ctx, tls::kDecals) + 41, 1);
    Call(ctx, base, piece_store_reset, TlsSlot(ctx, tls::kDecals));
    // All eight counters to 0
    Store32(TlsSlot(ctx, tls::kDecalCounts), 0);
    Store32(TlsSlot(ctx, tls::kDecalCounts) + 4, 0);
    Store32(TlsSlot(ctx, tls::kDecalCounts) + 8, 0);
    Store32(TlsSlot(ctx, tls::kDecalCounts) + 12, 0);
    Store32(TlsSlot(ctx, tls::kDecalCounts) + 16, 0);
    Store32(TlsSlot(ctx, tls::kDecalCounts) + 20, 0);
    Store32(TlsSlot(ctx, tls::kDecalCounts) + 24, 0);
    Store32(TlsSlot(ctx, tls::kDecalCounts) + 28, 0);
    // Nor has any room of the level marks in it: 128 lists
    Call(ctx, base, memory_fill, kDecalClusters, 0u, 512u);
    return kDecalClusters;
})

// Throws all marks away when a level ends.
//   Out: r3 = what the last function leaves
H3_REPLACE_INT(8222E820, decals_dispose_from_old_map, {
    constexpr uint32_t kDecalOrderFirstTable = 0x827830D0, kDecalCornersTable = 0x827830E8, kDecalOrderSecondTable = 0x82783100;
    GuestFrame frame(ctx, base, 32);
    // +41: nobody may use the table any more
    Store8(TlsSlot(ctx, tls::kDecals) + 41, 0);
    // Empties the four tables that share out the memory for corners
    Call(ctx, base, cache_delete_all_entries, Load32(kDecalCornersTable));
    Call(ctx, base, cache_delete_all_entries, Load32(kDecalOrderFirstTable));
    Call(ctx, base, cache_delete_all_entries, Load32(kDecalOldMap));
    const uint32_t done = Call(ctx, base, cache_delete_all_entries, Load32(kDecalOrderSecondTable));
    Store8(TlsSlot(ctx, tls::kDecalSystems) + 41, 0);
    // All eight counters to 0
    Store32(TlsSlot(ctx, tls::kDecalCounts), 0);
    Store32(TlsSlot(ctx, tls::kDecalCounts) + 4, 0);
    Store32(TlsSlot(ctx, tls::kDecalCounts) + 8, 0);
    Store32(TlsSlot(ctx, tls::kDecalCounts) + 12, 0);
    Store32(TlsSlot(ctx, tls::kDecalCounts) + 16, 0);
    Store32(TlsSlot(ctx, tls::kDecalCounts) + 20, 0);
    Store32(TlsSlot(ctx, tls::kDecalCounts) + 24, 0);
    Store32(TlsSlot(ctx, tls::kDecalCounts) + 28, 0);
    return done;
})

// Throws the tables for marks away.
//   Out: r3 = what the last function leaves
H3_REPLACE_INT(8222E8D8, decals_dispose, {
    constexpr uint32_t kCornersTable = 0x827830E8, kCornersMemory = 0x827830EC, kOldMapMemory = 0x8278311C;
    constexpr uint32_t kEntries = 112, kOwner = 120, kDelete = 4, kCountBytes = 32;
    GuestFrame frame(ctx, base, 48);
    // This thread doesn't know the table of marks any more
    Store32(Load32(ctx.r13.u32) + tls::kDecals, 0);
    // Both memories for corners go in the same way: first the entries of its table, then the table itself, by a function of its owner
    const auto Dispose = [&](uint32_t tableAt, uint32_t memoryAt, uint32_t buffer) {
        const uint32_t table = Load32(tableAt), owner = Load32(table + kOwner);
        Call(ctx, base, data_dispose, Load32(table + kEntries));
        CallMethod(ctx, base, owner, kDelete, table);
        Store32(tableAt, 0);
        Store32(memoryAt, 0);
        return Call(ctx, base, decal_buffer_dispose, buffer);
    };
    Dispose(kCornersTable, kCornersMemory, kDecalCorners);
    const uint32_t last = Dispose(kDecalOldMap, kOldMapMemory, kDecalCornersSecond);
    // Forget the counters, and set them to 0
    const uint32_t counts = TlsSlot(ctx, tls::kDecalCounts);
    Store32(Load32(ctx.r13.u32) + kDecalCounts, 0);
    SetToZero(counts, kCountBytes);
    Store32(Load32(ctx.r13.u32) + tls::kDecalSystems, 0);
    return last;
})

// Takes a piece of the game state for the counters of marks on walls.
//   In:  r3 owner: gets which piece, and which thread took it
//        r4 name: the name of the piece
//        r5 a second name
//        r6 bytes: how many bytes
//   Out: r3 = where this thread sees it
H3_REPLACE_INT(82232580, decal_counts_take_state, {
    constexpr uint32_t kGameStateSetDecalCounts = 0x8222D2F8;
    const uint32_t owner = ctx.r3.u32, name = ctx.r4.u32, secondName = ctx.r5.u32, bytes = ctx.r6.u32;
    GuestFrame frame(ctx, base, 32);
    return TakeStatePiece(ctx, base, kDecalBlock, owner, name, secondName, bytes, tls::kDecalCounts, kGameStateSetDecalCounts);
})

// The same without a second name.
//   In:  r3 out: gets which piece, and which thread took it
//        r4 size: how many bytes
//        r5 name: the name of the piece
//   Out: r3 = where this thread sees it
H3_REPLACE_INT(82232620, decal_counts_take_state_plain, {
    constexpr uint32_t kPlace = 0x820009C0;
    const uint32_t out = ctx.r3.u32, size = ctx.r4.u32, name = ctx.r5.u32;
    return Call(ctx, base, decal_counts_take_state, out, name, kPlace, size);
})

// Gives that piece of the game state back.
//   In:  r3 taken: what the function above wrote
//   Out: r3 = what the last function leaves
H3_REPLACE_INT(82232638, decal_counts_give_state_back, {
    const uint32_t taken = ctx.r3.u32;
    const uint32_t piece = Load32(taken + 4);
    Store32(tls::kDecalCounts + Load32(ctx.r13.u32), 0);
    return Call(ctx, base, shared_buffer_clear_part, 4u, piece);
})

// Makes the memory for the corners of marks, and a table that shares it out.
//   In:  r3 buffer: {functions, how many, .., +16 the table, +20 where the memory is}
//   Out: r3 = the table
// (name unconfirmed)
H3_REPLACE_INT(82232658, decal_vertices_make, {
    constexpr uint32_t kNameOfTable = 0x8203E73C, kMayBeTaken = 0x82428800, kKindGetNumber1 = 0x8242D380, kStubEmpty = 0x825BEC98;
    const uint32_t buffer = ctx.r3.u32;
    GuestFrame frame(ctx, base, 48);
    // The buffer's own first function gets the memory for it
    CallMethod(ctx, base, buffer, 0);
    const uint32_t memory = buffer + 8;
    // Asks where the memory is, and gives it free again at once
    const uint32_t address = Call(ctx, base, vertex_buffer_lock, memory);
    Store32(buffer + 20, address);
    Call(ctx, base, vertex_buffer_unlock, memory);
    const uint32_t count = Load32(buffer + 4);
    Store32(frame.Address(12), kNone);
    Store32(frame.Address(4), kMainMemory);
    // The table shares it out: 32 bytes for each corner, up to 704 users
    const uint32_t table = Call(ctx, base, resource_cache_new, kNameOfTable, count << 5, 0u, 704u, 0u, kStubEmpty, kKindGetNumber1,
        kMayBeTaken);
    Store32(buffer + 16, table);
    return table;
})

// Throws a memory for corners and its table away.
//   In:  r3 buffer: what the function above made
//   Out: r3 = what the last function leaves
// (name unconfirmed)
H3_REPLACE_INT(82232708, decal_buffer_dispose, {
    const uint32_t buffer = ctx.r3.u32;
    GuestFrame frame(ctx, base, 32);
    const uint32_t table = Load32(buffer + 16);
    const uint32_t owner = Load32(table + 120);
    // The table's entries, then the table itself, by its owner's own function
    Call(ctx, base, data_dispose, Load32(table + 112));
    CallMethod(ctx, base, owner, 4, table);
    const uint32_t memory = Load32(buffer + 12);
    Store32(buffer + 16, 0);
    Store32(buffer + 20, 0);
    // Then the memory for the corners, if there is one
    if (memory == 0)
        return memory;
    return Call(ctx, base, D3DResource_Release, memory);
})

// Makes the memory for the lists of corners, and a table that shares it out.
//   In:  r3 buffer: {functions, how many, .., +16 the table, +20 where the memory is}
//   Out: r3 = the table
// (name unconfirmed)
H3_REPLACE_INT(82232768, decal_indices_make, {
    constexpr uint32_t kNameOfTable = 0x8203E73C, kMayBeTaken = 0x82428800, kKindGetNumber1 = 0x8242D380, kStubEmpty = 0x825BEC98;
    const uint32_t buffer = ctx.r3.u32;
    GuestFrame frame(ctx, base, 48);
    // The buffer's own first function gets the memory for it
    CallMethod(ctx, base, buffer, 0);
    uint32_t address = 0;
    // Where is the memory? Without a graphics device there is none; only the thread that draws has to lock it
    if (Load32(kGraphicsDevice) != 0)
    {
        if (TlsSlot(ctx, tls::kDrawState) == 0)
            address = Load32(Load32(buffer + 12) + 24);
        else
            address = Call(ctx, base, buffer_lock, Load32(buffer + 12), 0u, 0u, 0u);
    }
    Store32(buffer + 20, address);
    Call(ctx, base, thread_buffer_unlock, buffer + 8);
    const uint32_t count = Load32(buffer + 4);
    Store32(frame.Address(12), kNone);
    Store32(frame.Address(4), kMainMemory);
    // The table shares it out: 2 bytes for each entry, up to 704 users
    const uint32_t table = Call(ctx, base, resource_cache_new, kNameOfTable, count << 1, 0u, 704u, 0u, kStubEmpty, kKindGetNumber1,
        kMayBeTaken);
    Store32(buffer + 16, table);
    return table;
})

// Takes a piece of the game state for the list of messages about marks on walls.
//   In:  r3 owner: gets which piece, and which thread took it
//        r4 name: the name of the piece
//        r5 a second name
//        r6 bytes: how many bytes
//        r7 alignment: it begins at a multiple of this power of two
//   Out: r3 = where this thread sees it
H3_REPLACE_INT(82232858, decal_messages_take_state, {
    constexpr uint32_t kGameStateSetDecalMessagingQueue = 0x8222E628, kAfterLoading = 0x8222EC70;
    const uint32_t owner = ctx.r3.u32, name = ctx.r4.u32, secondName = ctx.r5.u32, bytes = ctx.r6.u32, alignment = ctx.r7.u32;
    GuestFrame frame(ctx, base, 32);
    return TakeStatePiece(ctx, base, kGameBlock, owner, name, secondName, bytes, tls::kDecalMessages, kGameStateSetDecalMessagingQueue, alignment,
        kAfterLoading);
})

// The same without a second name.
//   In:  r3 out: gets which piece, and which thread took it
//        r4 size: how many bytes
//        r5 name: the name of the piece
//   Out: r3 = where this thread sees it
H3_REPLACE_INT(822328F8, decal_messages_take_state_plain, {
    constexpr uint32_t kPlace = 0x820009C0;
    const uint32_t out = ctx.r3.u32, size = ctx.r4.u32, name = ctx.r5.u32;
    return Call(ctx, base, decal_messages_take_state, out, name, kPlace, size, 0u);
})

// Gives that piece of the game state back.
//   In:  r3 taken: what the function above wrote
//   Out: r3 = what the last function leaves
H3_REPLACE_INT(82232910, decal_messages_give_state_back, {
    const uint32_t taken = ctx.r3.u32;
    const uint32_t piece = Load32(taken + 4);
    Store32(tls::kDecalMessages + Load32(ctx.r13.u32), 0);
    return Call(ctx, base, shared_buffer_clear_part, 3u, piece);
})

// Takes a piece of the game state for the table of kinds of marks on walls, and connects the table with it.
//   In:  r3 owner: gets which piece, and which thread took it
//        r4 bytes: how many bytes
//        r5 name: the name of the piece
//   Out: r3 = where this thread sees it
H3_REPLACE_INT(82232930, decal_systems_take_state, {
    constexpr uint32_t kGameStateConnectDecalSystem = 0x8222E638;
    const uint32_t owner = ctx.r3.u32, bytes = ctx.r4.u32, name = ctx.r5.u32;
    GuestFrame frame(ctx, base, 32);
    return TakeStateTable(ctx, base, kDecalBlock, owner, name, bytes, tls::kDecalSystems, kGameStateConnectDecalSystem);
})

// Gives that piece of the game state back.
//   In:  r3 taken: what the function above wrote
//   Out: r3 = what the last function leaves
H3_REPLACE_INT(822329D0, decal_systems_give_state_back, {
    const uint32_t taken = ctx.r3.u32;
    Store32(tls::kDecalSystems + Load32(ctx.r13.u32), 0);
    return Call(ctx, base, shared_buffer_clear_part, 4u, Load32(taken + 4));
})

// Takes a piece of the game state for the table of marks on walls, and connects the table with it.
//   In:  r3 owner: gets which piece, and which thread took it
//        r4 bytes: how many bytes
//        r5 name: the name of the piece
//   Out: r3 = where this thread sees it
H3_REPLACE_INT(822329F0, decal_marks_take_state, {
    constexpr uint32_t kGameStateConnectTls588 = 0x82230138;
    const uint32_t owner = ctx.r3.u32, bytes = ctx.r4.u32, name = ctx.r5.u32;
    GuestFrame frame(ctx, base, 32);
    return TakeStateTable(ctx, base, kDecalBlock, owner, name, bytes, tls::kDecals, kGameStateConnectTls588);
})

// Gives that piece of the game state back.
//   In:  r3 taken: what the function above wrote
//   Out: r3 = what the last function leaves
H3_REPLACE_INT(82232A90, decal_marks_give_state_back, {
    const uint32_t taken = ctx.r3.u32;
    Store32(tls::kDecals + Load32(ctx.r13.u32), 0);
    return Call(ctx, base, shared_buffer_clear_part, 4u, Load32(taken + 4));
})

// Forgets where all tables of effects are.
//   Out: r3 = always 392
// (name unconfirmed)
H3_REPLACE_INT(82233040, effects_dispose, {
    // Beams, light volumes, trails and particles: this thread doesn't know their tables any more
    constexpr uint32_t kForgotten[] = {
        tls::kBeamGpuRows, tls::kBeamGpu, tls::kBeamsSecond, tls::kBeams, tls::kBeamSystems,
        tls::kLightVolumeGpuRows, tls::kLightVolumeGpu, tls::kLightVolumesSecond, tls::kLightVolumes, tls::kLightVolumeSystems,
        tls::kContrailGpuRows, tls::kContrailGpu, tls::kContrailProfiles, tls::kContrailsSecond, tls::kContrails, tls::kContrailSystems,
        tls::kParticleGpuRows, tls::kParticleGpu, tls::kParticleLocations, tls::kParticleEmitters, tls::kParticles, tls::kParticleSystems};
    for (const uint32_t slot : kForgotten)
        Store32(Load32(ctx.r13.u32) + slot, 0);
    // The tables of the effects themselves, if they were made at all
    constexpr uint32_t kIfMade[] = {
        tls::kEffects, tls::kEffectEvents, tls::kEffectLocations, tls::kEffectSamples, tls::kEffectLightprobes, tls::kEffectCounts};
    for (const uint32_t slot : kIfMade)
        if (TlsSlot(ctx, slot) != 0)
            Store32(Load32(ctx.r13.u32) + slot, 0);
    // No messages about effects are waiting
    Store32(kEffectMessageCount, 0);
    return 392;
})

// Clears all tables of effects for a new level.
//   Out: r3 = what the last function leaves
// (name unconfirmed)
H3_REPLACE_INT(82233230, effects_initialize_for_new_map, {
    GuestFrame frame(ctx, base, 32);
    // The level's numbers for drawing say how many effects there may be
    const uint32_t tag = Load32(Load32(kGameGlobalsTag) + 1360);
    const uint32_t rasterizer = tag != kNone ? TagData(tag) : 0;
    Store32(kEffectLimits, rasterizer);
    // +41 allows to use the table; then it is emptied. Effects, their events, their places, and one more
    Store8(TlsSlot(ctx, tls::kEffects) + 41, 1);
    Call(ctx, base, piece_store_reset, TlsSlot(ctx, tls::kEffects));
    Store8(TlsSlot(ctx, tls::kEffectEvents) + 41, 1);
    Call(ctx, base, piece_store_reset, TlsSlot(ctx, tls::kEffectEvents));
    Store8(TlsSlot(ctx, tls::kEffectLocations) + 41, 1);
    Call(ctx, base, piece_store_reset, TlsSlot(ctx, tls::kEffectLocations));
    Store8(TlsSlot(ctx, tls::kEffectSamples) + 41, 1);
    Call(ctx, base, piece_store_reset, TlsSlot(ctx, tls::kEffectSamples));
    // The same for particles, trails, light volumes and beams
    Call(ctx, base, particles_initialize_for_new_map);
    Call(ctx, base, contrails_initialize_for_new_map);
    Call(ctx, base, light_volumes_initialize_for_new_map);
    const uint32_t done = Call(ctx, base, beams_initialize_for_new_map);
    // And no messages, places or counters
    Store32(kEffectMessageCount, 0);
    Store32(TlsSlot(ctx, tls::kEffectCounts) + 12, 0);
    Store32(TlsSlot(ctx, tls::kEffectCounts), 0);
    Store32(TlsSlot(ctx, tls::kEffectCounts) + 16, 0);
    Store32(TlsSlot(ctx, tls::kEffectCounts) + 4, 0);
    Store32(TlsSlot(ctx, tls::kEffectCounts) + 20, 0);
    Store32(kEffectPlaceCount, 0);
    Store32(TlsSlot(ctx, tls::kEffectCounts) + 8, 0);
    return done;
})

// Closes all tables of effects when a level ends.
//   Out: r3 = what the last function leaves
// (name unconfirmed)
H3_REPLACE_INT(82233310, effects_dispose_from_old_map, {
    GuestFrame frame(ctx, base, 32);
    // +41: nobody may use the table any more. First the five tables of the beams ..
    Store8(TlsSlot(ctx, tls::kBeamGpuRows) + 41, 0);
    Store8(TlsSlot(ctx, tls::kBeamGpu) + 41, 0);
    Store32(kBeamUpdateEntry, 0);
    Store32(kBeamInputs, 0);
    Store32(kBeamDrawInputs, 0);
    Store8(TlsSlot(ctx, tls::kBeamsSecond) + 41, 0);
    Store8(TlsSlot(ctx, tls::kBeams) + 41, 0);
    Store8(TlsSlot(ctx, tls::kBeamSystems) + 41, 0);
    // .. then those of the light volumes
    Store8(TlsSlot(ctx, tls::kLightVolumeGpuRows) + 41, 0);
    Store8(TlsSlot(ctx, tls::kLightVolumeGpu) + 41, 0);
    Store32(kLightVolumeUpdateEntry, 0);
    Store32(kLightVolumeInputs, 0);
    Store32(kLightVolumeConstants, 0);
    Store8(TlsSlot(ctx, tls::kLightVolumesSecond) + 41, 0);
    Store8(TlsSlot(ctx, tls::kLightVolumes) + 41, 0);
    Store8(TlsSlot(ctx, tls::kLightVolumeSystems) + 41, 0);
    // Trails and particles
    Call(ctx, base, contrails_dispose_from_old_map);
    Call(ctx, base, particles_dispose_from_old_map);
    // And the effects themselves
    Store8(TlsSlot(ctx, tls::kEffects) + 41, 0);
    Store32(kEffectLimits, 0);
    Store8(TlsSlot(ctx, tls::kEffectEvents) + 41, 0);
    Store8(TlsSlot(ctx, tls::kEffectLocations) + 41, 0);
    Store8(TlsSlot(ctx, tls::kEffectSamples) + 41, 0);
    const uint32_t done = Call(ctx, base, thread_notes_clear, 1u);
    Store32(kEffectMessageCount, 0);
    return done;
})

// Takes the effects away that belong to a part of the level that isn't used any more.
//   Out: r3 = what the called function leaves
H3_REPLACE_INT(82233748, effects_dispose_from_old_structure_bsp, {
    return Call(ctx, base, hit_notes_make_effects);
})

// Starts an effect at places that the caller knows already: fills in what effect_make wants to know.
//   In:  r3 effect: the effect's tag
//        r4 passedOn: 12 bytes that the effect keeps (what they mean isn't known), or 0
//        r5 marker: the name of the marker
//        r6 speed: how the places move, or 0
//        r7 placeCount: how many places
//        r8 places: where they are, and how they are turned
//        r10 room: the part of the map
//        f1 strong: how strong it is
//        f2 large: how large it is
//        r1 + 100 and r1 + 108: two numbers that effect_make doesn't look at
//        r1 + 116 mayFail: 1 if the effect may be left out
//   Out: r3 = the effect's handle, or NONE
// (name unconfirmed)
H3_REPLACE_INT(82234198, effect_new_at_point, {
    const uint32_t stack = ctx.r1.u32, effect = ctx.r3.u32, passedOn = ctx.r4.u32, marker = ctx.r5.u32, speed = ctx.r6.u32, placeCount = ctx.r7.u32;
    const uint32_t places = ctx.r8.u32, room = ctx.r10.u32, unused1 = Load32(stack + 100), unused2 = Load32(stack + 108),
        mayFail = Load32(stack + 116);
    const double strong = ctx.f1.f64, large = ctx.f2.f64;
    constexpr uint32_t kEvenIfNotSeen = 1;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 160);
    // The usual order for a new effect: which one, where, and in which part of the map
    const uint32_t order = frame.Address(0);
    Store32(order, 0);
    Call(ctx, base, record_112_set, order, effect, placeCount, places, 0u, room, kEvenIfNotSeen);
    // Only what was given is written over it
    if (passedOn != 0)
        Copy(order + 12, passedOn, 12);
    if (speed != 0)
        Copy(order + 48, speed, 12);
    Store32(order + 36, mayFail);
    Store32(order + 60, marker);
    StoreFloat(order + 76, strong);
    StoreFloat(order + 80, large);
    Store32(order + 84, unused1);
    Store32(order + 88, unused2);
    return Call(ctx, base, effect_make, order);
})
