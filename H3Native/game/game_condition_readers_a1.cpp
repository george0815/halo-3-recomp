// Small conditions on the game's globals and players, a hash table's
// lookup and a 2D BSP walk (docs/ROADMAP.md 6.3 / 6.4). H3_REPLACE_INT
// (replace.h). Names are guesses ("name unconfirmed").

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

    double Real(uint32_t address) { return double(objects::LoadFloat(address)); }

    // Hash tables (heads s16 +0, entries of 8 bytes +1024: word, u16 key
    // +4, s16 next +6; s16 count and mask at the end).
    constexpr uint32_t kHashCount = 0x8400;
    constexpr uint32_t kHashMask = 0x8402;
    constexpr int32_t kHashEntries = 4096;

    uint32_t HashHead(uint32_t table, uint32_t a, uint32_t b)
    {
        return table + uint32_t(int32_t(int16_t((a * 3307 + b * 3) & Load16(table + kHashMask)))) * 2;
    }

    // The entry with the key, 0 for none; nullopt when the list runs away.
    std::optional<uint32_t> HashFind(uint32_t table, uint32_t a, uint32_t b, uint32_t key)
    {
        int32_t entry = LoadS16(HashHead(table, a, b));
        for (int32_t steps = 0; entry != -1; steps++)
        {
            if (steps > kHashEntries)
                return std::nullopt;
            uint32_t address = table + uint32_t(entry + 128) * 8;
            if (Load16(address + 4) == (key & 0xFFFF))
                return address;
            entry = LoadS16(address + 6);
        }
        return 0;
    }
}

// game_is_single_player_mode(): the game globals (TLS 128; in a game +0
// clear, +1 and +63520 set) have the u16 +320 at 1, and a global's word
// +64 and byte +0x10202 are 0.
H3_REPLACE_INT(820A4288, game_is_single_player_mode, {
    constexpr uint32_t kGlobals = 0x8294E3B0;  // lis -32107 - 7248
    uint32_t game = objects::TlsSlot(ctx, tls::kGameGlobals);
    if (game == 0 || Load8(game + 63520) == 0 || Load8(game) != 0 || Load8(game + 1) == 0 || Load16(game + 320) != 1)
        return 0;
    return Load32(kGlobals + 64) == 0 && Load8(kGlobals + 0x10202) == 0 ? 1u : 0u;
})

// request_is_pending(r3 record) -> bool: +112 neither 0 nor NONE and the
// state +104 is 0 or 2.
H3_REPLACE_INT(820A67D8, request_is_pending, {
    uint32_t handle = Load32(ctx.r3.u32 + 112), state = Load32(ctx.r3.u32 + 104);
    return handle != 0 && handle != kNone && (state == 0 || state == 2) ? 1u : 0u;
})

// any_player_has_flag_13() -> bool: a player with flags (+4) 0 and 13
// set, 1 clear.
H3_REPLACE_INT(820A8208, any_player_has_flag_13, {
    uint32_t players = objects::TlsSlot(ctx, tls::kPlayers);
    for (int32_t i = cseries::DataNextIndex(players, 0); i != -1; i = cseries::DataNextIndex(players, i + 1))
        if ((Load32(cseries::DataElement(players, uint32_t(i)) + 4) & 0x2003) == 0x2001)
            return 1;
    return 0;
})

// hash_table_find(r3 table, r4 a, r5 b, r6 u16 key) -> the entry, 0 for none.
H3_REPLACE_INT(820B0C08, hash_table_find, { return HashFind(ctx.r3.u32, ctx.r4.u32, ctx.r5.u32, ctx.r6.u32); })

// thread_hash_table_add(r3 b, r4 a) -> bool: adds b << 12 | a (u16) with
// the word NONE to this thread's table when it isn't there and there is
// room (hash_table_insert inlined, with its frame).
H3_REPLACE_STORES(820B0B70, thread_hash_table_add, {
    constexpr uint32_t kTables = 0x82A18D30;  // lis -32094 - 29392
    constexpr uint32_t kTableBytes = 50196, kTableOffset = 16400;
    uint32_t b = ctx.r3.u32, a = ctx.r4.u32, key = (b << 12 | a) & 0xFFFF;
    uint32_t table = kTables + (objects::TlsSlot(ctx, tls::kThreadIndex) - 1) * kTableBytes + kTableOffset;
    std::optional<uint32_t> found = HashFind(table, a, b, key);
    if (!found)
        return std::nullopt;
    StoreOverlay memory(stores);
    uint32_t sp = cseries::PushFrame(memory, ctx, 28, 128);
    if (*found != 0)
        return 0;
    cseries::Store64(memory, sp - 16, ctx.r4.u64);
    cseries::Store64(memory, sp - 8, ctx.r3.u64);
    int32_t count = LoadS16(table + kHashCount);
    if (count >= kHashEntries)
        return 0;
    uint32_t head = HashHead(table, a, b), entry = table + uint32_t(count + 128) * 8;
    uint16_t next = Load16(head);
    memory.Store16(table + kHashCount, uint16_t(count + 1));
    memory.Store16(head, uint16_t(count));
    memory.Store16(entry + 4, uint16_t(key));
    memory.Store32(entry, kNone);
    memory.Store16(entry + 6, next);
    return 1;
})

// bsp2d_find_leaf(r3 block, r4 node, r5 point2d) -> the leaf: while the
// node's top bit is set, the child (+12 in front of the 20-byte node's
// plane, else +16); NONE outside the block (count +36, elements +40).
H3_REPLACE_INT(820B2420, bsp2d_find_leaf, {
    constexpr uint32_t kRealZero = 0x8202251C;  // lis -32254 + 9500: 0.0
    uint32_t block = ctx.r3.u32, node = ctx.r4.u32, point = ctx.r5.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    for (uint32_t steps = 0; node != kNone && (node >> 31) != 0; steps++)
    {
        if (steps > 65536)
            return std::nullopt;
        uint32_t index = node & 0x7FFFFFFF;
        if (int32_t(index) >= int32_t(Load32(block + 36)))
            return kNone;
        uint32_t plane = Load32(block + 40) + index * 20;
        double distance = Single(Real(plane + 4) * Real(point + 4) + Single(Real(plane) * Real(point)));
        distance = Single(distance - Real(plane + 8));
        node = Load32(plane + (distance > Real(kRealZero) ? 12 : 16));
    }
    return node;
})
