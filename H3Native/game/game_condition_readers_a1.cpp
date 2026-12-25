// Small questions about the game and its players, a hash table, and a search in a divided area (docs/ROADMAP.md 6.3
// and 6.4).
//
// The hash table here is a list of entries cut into many short lists. A key always belongs to the same short list,
// so only that one has to be searched:
//   +0       for each short list, the number of its first entry (-1 for an empty one)
//   +1024    the entries, 8 bytes each: a word, the key (+4), the number of the next entry (+6)
//   +0x8400  how many entries there are; +0x8402 how many short lists there are, minus 1
// H3Native/README.md explains how to read these functions; names are guesses.

#include "cseries/call_frame.h"
#include "cseries/data_array.h"
#include "cseries/ppc_float.h"
#include "game/game_state_layout.h"
#include "objects/object_reads.h"
#include "replace.h"

#include <cstdint>
#include <optional>

namespace
{
    namespace cseries = h3::native::cseries;
    namespace objects = h3::native::objects;
    namespace ppc = h3::native::cseries::ppc;
    namespace tls = h3::native::game::tls;
    using cseries::StoreOverlay;
    using objects::kNone;
    using objects::Load16;
    using objects::Load32;
    using objects::Load8;
    using objects::LoadS16;
    using objects::Single;

    // Reads a float from the game's memory
    double Real(uint32_t address) { return double(objects::LoadFloat(address)); }

    // Hash tables: a formula makes a place from the key, and all with the same place form a list. First where
    // each list begins, then the entries (8 bytes: a value, the key, the next one), then how many
    constexpr uint32_t kHashCount = 0x8400;
    constexpr uint32_t kHashMask = 0x8402;
    constexpr int32_t kHashEntries = 4096;

    uint32_t HashHead(uint32_t table, uint32_t a, uint32_t b)
    {
        // The two numbers are mixed and cut to the table's size, which gives the place of the list's first entry
        return table + uint32_t(int32_t(int16_t((a * 3307 + b * 3) & Load16(table + kHashMask)))) * 2;
    }

    // The entry with this key, or 0. No value when the list doesn't end
    std::optional<uint32_t> HashFind(uint32_t table, uint32_t a, uint32_t b, uint32_t key)
    {
        int32_t entry = LoadS16(HashHead(table, a, b));
        for (int32_t steps = 0; entry != -1; steps++)
        {
            // More steps than there are entries: the list goes around in a circle
            if (steps > kHashEntries)
                return std::nullopt;
            // The entries (8 bytes each) start at +1024, which is 128 * 8
            uint32_t address = table + uint32_t(entry + 128) * 8;
            if (Load16(address + 4) == (key & 0xFFFF))
                return address;
            // Go on to the next one in the list
            entry = LoadS16(address + 6);
        }
        return 0;
    }
}

// Tells whether a game is running with 1 at +320 of its settings, and two other things are off.
//   Out: r3 = 1 or 0
// (name unconfirmed: "single player" is a guess)
H3_REPLACE_INT(820A4288, game_is_single_player_mode, {
    constexpr uint32_t kGlobals = 0x8294E3B0;  // the film that is recorded or played
    // A game has to be loaded and running, with 1 at +320
    uint32_t game = objects::TlsSlot(ctx, tls::kGameGlobals);
    if (game == 0 || Load8(game + 63520) == 0 || Load8(game) != 0 || Load8(game + 1) == 0 || Load16(game + 320) != 1)
        return 0;
    return Load32(kGlobals + 64) == 0 && Load8(kGlobals + 0x10202) == 0 ? 1u : 0u;
})

// Tells whether a request was sent and isn't finished yet.
//   In:  r3 the request {+104 its state, +112 its handle}
//   Out: r3 = 1 or 0
// (name unconfirmed)
H3_REPLACE_INT(820A67D8, request_is_pending, {
    // There is a request, and it is in state 0 or 2
    uint32_t handle = Load32(ctx.r3.u32 + 112), state = Load32(ctx.r3.u32 + 104);
    return handle != 0 && handle != kNone && (state == 0 || state == 2) ? 1u : 0u;
})

// Whether any player has just joined while the game was already running. The others then have to send everything about the game.
//   Out: r3 = 1 or 0
// (name unconfirmed)
H3_REPLACE_INT(820A8208, any_player_is_new, {
    // Go through all players that exist
    uint32_t players = objects::TlsSlot(ctx, tls::kPlayers);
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
H3_REPLACE_INT(820B0C08, hash_table_find, { return HashFind(ctx.r3.u32, ctx.r4.u32, ctx.r5.u32, ctx.r6.u32); })

// Adds an entry to this thread's own hash table, unless it is there already.
//   In:  r3 and r4 two numbers; together they are the key
//   Out: r3 = 1 when it was added; 0 when it was there or the table is full
// (name unconfirmed)
H3_REPLACE_STORES(820B0B70, thread_hash_table_add, {
    constexpr uint32_t kTables = 0x82A18D30;  // hash tables, one for each thread
    constexpr uint32_t kTableBytes = 50196, kTableOffset = 16400;
    // The key is one number in the upper 4 bits and the other in the lower 12
    uint32_t b = ctx.r3.u32, a = ctx.r4.u32, key = (b << 12 | a) & 0xFFFF;
    // Every thread has its own table (the thread's number begins at 1), so that they don't disturb each other
    uint32_t table = kTables + (objects::TlsSlot(ctx, tls::kThreadIndex) - 1) * kTableBytes + kTableOffset;
    // Is it there already? (No answer at all means that the list is broken: let the original function handle it)
    std::optional<uint32_t> found = HashFind(table, a, b, key);
    if (!found)
        return std::nullopt;
    // The overlay lets us read back what we have just stored
    StoreOverlay memory(stores);
    // What the original leaves on the stack; the check compares that too
    uint32_t sp = cseries::PushFrame(memory, ctx, 28, 128);
    if (*found != 0)
        return 0;
    cseries::Store64(memory, sp - 16, ctx.r4.u64);
    cseries::Store64(memory, sp - 8, ctx.r3.u64);
    // The table is full
    int32_t count = LoadS16(table + kHashCount);
    if (count >= kHashEntries)
        return 0;
    // Take the next free entry, and put it in front of the list: the list's start points to it, and it points to
    // what was the first one before
    uint32_t head = HashHead(table, a, b), entry = table + uint32_t(count + 128) * 8;
    uint16_t next = Load16(head);
    memory.Store16(table + kHashCount, uint16_t(count + 1));
    memory.Store16(head, uint16_t(count));
    memory.Store16(entry + 4, uint16_t(key));
    memory.Store32(entry, kNone);
    memory.Store16(entry + 6, next);
    return 1;
})

// The same as bsp2d_find_leaf for a larger tree: finds which part of a flat, divided area a point is in.
//   In:  r3 the tree {+36 how many lines, +40 the lines}; r4 the first line; r5 the point {x, y}
//   Out: r3 = the area's number, or NONE for outside
// (name unconfirmed)
H3_REPLACE_INT(820B2420, bsp2d_find_leaf_large, {
    constexpr uint32_t kRealZero = 0x8202251C;  // 0.0
    uint32_t block = ctx.r3.u32, node = ctx.r4.u32, point = ctx.r5.u32;
    // Do the maths as the game's normal code does: keep very small numbers instead of making them 0
    ppc::FlushModeOff flushModeOff(ctx);
    // Here the top bit (31) marks a line; without it, it is an area
    for (uint32_t steps = 0; node != kNone && (node >> 31) != 0; steps++)
    {
        // More steps than there can be lines: let the original function handle it
        if (steps > 65536)
            return std::nullopt;
        // 0x7FFFFFFF takes the mark off
        uint32_t index = node & 0x7FFFFFFF;
        if (int32_t(index) >= int32_t(Load32(block + 36)))
            return kNone;
        // Each line is 20 bytes: a, b and c, then what comes on either side
        uint32_t plane = Load32(block + 40) + index * 20;
        // a*x + b*y - c is positive on one side of the line and negative on the other
        double distance = Single(Real(plane + 4) * Real(point + 4) + Single(Real(plane) * Real(point)));
        distance = Single(distance - Real(plane + 8));
        node = Load32(plane + (distance > Real(kRealZero) ? 12 : 16));
    }
    return node;
})
