// Small questions about the game and its players, a hash table, and a search in a divided area (docs/ROADMAP.md 6.3
// and 6.4).
//
// The hash table here is a list of entries cut into many short lists. A key always belongs to the same short list,
// so only that one has to be searched:
//   +0       for each short list, the number of its first entry (-1 for an empty one)
//   +1024    the entries, 8 bytes each: a word, the key (+4), the number of the next entry (+6)
//   +0x8400  how many entries there are; +0x8402 how many short lists there are, minus 1
// H3Native/README.md explains how to read these functions; names are guesses.

#include "cseries/data_array.h"
#include "cseries/ppc_float.h"
#include "game/game_state_layout.h"
#include "objects/call_helpers.h"
#include "replace.h"
#include "types/variables_drawing.h"
#include "types/variables_films.h"

#include <cstdint>

H3_GAME_FUNCTION(820B0C08, hash_table_find);
H3_GAME_FUNCTION(820B0C90, hash_table_insert);

namespace
{
    using namespace h3::native;
    using namespace h3::native::objects::call_helpers;
    using objects::Load16;
    using objects::Load32;
    using objects::Load8;
    using objects::Single;
    using objects::TlsSlot;
    namespace ppc = cseries::ppc;
    using namespace h3::native::vars;
    namespace tls = h3::native::game::tls;
}

// Tells whether a saved film is being watched: the game plays one, it isn't recorded at the same time, and it hasn't ended.
//   Out: r3 = 1 or 0
// (name unconfirmed)
H3_REPLACE_INT(820A4288, film_is_watched, {
    // A level has to be loaded and running (+63520), and it has to come from a film (+320 is 1)
    const uint32_t game = TlsSlot(ctx, tls::kGameGlobals);
    if (game == 0 || Load8(game + 63520) == 0 || Load8(game) != 0 || Load8(game + 1) == 0 || Load16(game + 320) != 1)
        return 0;
    // The film's file is 0 unless it is written; the last byte says that the film was ended
    return Load32(kFilm + 64) == 0 && Load8(kFilm + 0x10202) == 0 ? 1u : 0u;
})

// Tells whether a stream (a file that is read or written piece by piece) is open for writing.
//   In:  r3 stream {.., +104 what for: 0 writing, 1 reading, 2 both, .., +112 the file}
//   Out: r3 = 1 or 0
// (name unconfirmed)
H3_REPLACE_INT(820A67D8, stream_can_be_written, {
    const uint32_t file = Load32(ctx.r3.u32 + 112), use = Load32(ctx.r3.u32 + 104);
    return file != 0 && file != kNone && (use == 0 || use == 2) ? 1u : 0u;
})

// Whether any player has just joined while the game was already running. The others then have to send everything about the game.
//   Out: r3 = 1 or 0
// (name unconfirmed)
H3_REPLACE_INT(820A8208, any_player_is_new, {
    // Go through all players that exist
    const uint32_t players = TlsSlot(ctx, tls::kPlayers);
    for (int32_t i = cseries::DataNextIndex(players, 0); i != -1; i = cseries::DataNextIndex(players, i + 1))
        // Bit 0: there is such a player, 1: they have left, 13: they are new. 0x2001 means: 0 and 13 on, 1 off
        if ((Load32(cseries::DataElement(players, uint32_t(i)) + 4) & 0x2003) == 0x2001)
            return 1;
    return 0;
})

// Finds an entry in a hash table (a table where the key itself says in which short list to look).
//   In:  r3 the table; r4 and r5 two numbers that together choose the list; r6 the key
//   Out: r3 = the entry's address, or 0
// (name unconfirmed)
H3_REPLACE_INT(820B0C08, hash_table_find, {
    const uint32_t table = ctx.r3.u32, first = ctx.r4.u32, second = ctx.r5.u32, key = ctx.r6.u32;
    // The two numbers are mixed and cut to the table's size, which gives the place where a list begins
    constexpr uint32_t kEntries = 1024, kEntryBytes = 8, kHashMask = 0x8402;  // an entry: {+0 a value, +4 the key, +6 the next one}
    const uint32_t place = Signed16((first * 3307 + second * 3) & Load16(table + kHashMask));
    for (int32_t which = Short(table + place * 2); which != -1;)
    {
        const uint32_t entry = table + kEntries + uint32_t(which) * kEntryBytes;
        if (Load16(entry + 4) == (key & 0xFFFF))
            return entry;
        which = Short(entry + 6);
    }
    return 0;
})

// Adds an entry to this thread's own hash table, unless it is there already.
//   In:  r3 and r4 two numbers; together they are the key
//   Out: r3 = 1 when it was added; 0 when it was there or the table is full
// (name unconfirmed)
H3_REPLACE_INT(820B0B70, thread_hash_table_add, {
    const uint32_t first = ctx.r3.u32, second = ctx.r4.u32;
    constexpr uint32_t kTableBytes = 50196, kTableOffset = 16400;
    GuestFrame frame(ctx, base, 48);
    // The key is one number in the upper 4 bits and the other in the lower 12
    const uint32_t key = (first << 12 | second) & 0xFFFF;
    // Every thread has its own table (the thread's number begins at 1), so that they don't disturb each other
    const uint32_t table = kSearchNotes + (TlsSlot(ctx, tls::kThreadIndex) - 1) * kTableBytes + kTableOffset;
    // It is there already
    if (Call(ctx, base, hash_table_find, table, second, first, key) != 0)
        return 0;
    return Call(ctx, base, hash_table_insert, table, second, first, key, kNone);
})

// The same as bsp2d_find_leaf for a larger tree: finds which part of a flat, divided area a point is in.
//   In:  r3 the tree {+36 how many lines, +40 the lines}; r4 the first line; r5 the point {x, y}
//   Out: r3 = the area's number, or NONE for outside
// (name unconfirmed)
H3_REPLACE_INT(820B2420, bsp2d_find_leaf_large, {
    uint32_t block = ctx.r3.u32, node = ctx.r4.u32, point = ctx.r5.u32;
    // Do the maths as the game's normal code does: keep very small numbers instead of making them 0
    ppc::FlushModeOff flushModeOff(ctx);
    // Here the top bit (31) marks a line; without it, it is an area
    while (node != kNone && (node >> 31) != 0)
    {
        // 0x7FFFFFFF takes the mark off
        const uint32_t index = node & 0x7FFFFFFF;
        if (int32_t(index) >= int32_t(Load32(block + 36)))
            return kNone;
        // Each line is 20 bytes: a, b and c, then what comes on either side
        const uint32_t plane = Load32(block + 40) + index * 20;
        // a*x + b*y - c is positive on one side of the line and negative on the other
        double distance = Single(Real(plane + 4) * Real(point + 4) + Single(Real(plane) * Real(point)));
        distance = Single(distance - Real(plane + 8));
        node = Load32(plane + (distance > Real(kZero) ? 12 : 16));
    }
    return node;
})
