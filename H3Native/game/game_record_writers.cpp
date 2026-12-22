// Timers, a script cursor, and looking something up in lists of properties.
//
// These versions keep what they want to change in "stores", and it is written at the end. The original functions call
// others that are ported already; here their code is written out.
// H3Native/README.md explains how to read these functions; names are guesses.

#include "cseries/data_array.h"
#include "cseries/ppc_float.h"
#include "cseries/store_overlay.h"
#include "game/game_state_layout.h"
#include "objects/object_reads.h"
#include "replace.h"

#include <cstdint>
#include <optional>

namespace
{
    namespace objects = h3::native::objects;
    namespace ppc = h3::native::cseries::ppc;
    namespace tls = h3::native::game::tls;
    using h3::native::GuestStores;
    using h3::native::cseries::StoreOverlay;

    constexpr uint32_t kRealZero = 0x8202251C;  // 0.0
    constexpr uint32_t kTimerEpsilon = 0x8202490C;  // 0.0001
    constexpr uint32_t kSecondsPerTick = 8;  // game time globals (TLS 188), real

    // What a function leaves on the stack when it starts: where to return to, and where the stack was before
    void StoreFrame(GuestStores& stores, const PPCContext& ctx, uint32_t bytes)
    {
        stores.Store32(ctx.r1.u32 - 8, uint32_t(ctx.lr));
        stores.Store32(ctx.r1.u32 - bytes, ctx.r1.u32);
    }

    // Lists of values that belong to an object: where, and how many
    constexpr uint32_t kPropertyList = 76;
    constexpr uint32_t kPropertyCount = 80;
    constexpr int32_t kMaxProperties = 1 << 20;
}

// Moves a timer on by one tick; when it is done, sets it back.
//   In:  r3 record {+104 timer: +0 time, +4 goal, +10 flags: 1 counts up, 2 done}
//   Out: r3 = 1 while it runs, else 0
// (name unconfirmed)
H3_REPLACE_STORES(820D63A0, timer_update_with_reset, {
    if (ppc::FlushModeOn())
        return std::nullopt;
    uint32_t timer = ctx.r3.u32 + 104;
    StoreFrame(stores, ctx, 96);
    StoreOverlay memory(stores);
    uint32_t result = 0;
    // Is there a goal, and isn't it done yet?
    uint32_t targetBits = memory.Load32(timer + 4);
    double target = double(memory.LoadFloat(timer + 4));
    uint16_t flags = memory.Load16(timer + 10);
    if (target != double(objects::LoadFloat(kRealZero)) && ((flags >> 1) & 1) == 0)
    {
        result = 1;
        // A tiny number, as adding up ticks isn't quite exact
        double epsilon = double(objects::LoadFloat(kTimerEpsilon));
        double perTick = double(memory.LoadFloat(objects::TlsSlot(ctx, tls::kGameTimeGlobals) + kSecondsPerTick));
        double current = double(memory.LoadFloat(timer + 0));
        if (flags & 1)
        {
            // Counting up to the goal
            double end = objects::Single(target - epsilon);    // fsubs f11,f13,f0
            double next = objects::Single(perTick + current);  // fadds f0,f0,f12
            if (next != next)
                return std::nullopt;  // "Not a number" (NaN) could come out differently: let the original function handle it
            memory.Store32(timer + 0, objects::SingleBits(next));
            if (!(next < end))
            {
                memory.Store32(timer + 0, objects::FloatRegisterBits(targetBits));
                memory.Store16(timer + 10, uint16_t(flags | 2));
            }
        }
        else
        {
            // Counting down to 0
            double next = objects::Single(current - perTick);  // fsubs f0,f0,f13
            if (next != next)
                return std::nullopt;
            memory.Store32(timer + 0, objects::SingleBits(next));
            if (!(next > epsilon))
            {
                memory.Store32(timer + 0, objects::FloatRegisterBits(objects::Load32(kRealZero)));
                memory.Store16(timer + 10, uint16_t(flags | 2));
            }
        }
    }
    // Done: set it back
    if ((memory.Load16(timer + 10) >> 1) & 1)
    {
        uint32_t zero = objects::FloatRegisterBits(objects::Load32(kRealZero));
        memory.Store32(timer + 0, zero);
        memory.Store16(timer + 10, 0);
        memory.Store32(timer + 4, zero);
    }
    return result;
})

// Begins to go through all threads (running scripts) of the script language.
//   In:  r3 cursor {+0 this one, +4 and +5 what is wanted, +6 a flag}
//   Out: r3 = the first one, or NONE; as it came when no scripts run
// (name unconfirmed)
H3_REPLACE_STORES(820D4560, hs_thread_cursor_reset, {
    constexpr uint32_t kTlsGate = 336;
    constexpr uint32_t kTlsArray = 108;
    uint32_t cursor = ctx.r3.u32;
    // What the original function leaves on the stack
    stores.Store32(ctx.r1.u32 - 8, uint32_t(ctx.lr));
    stores.Store64(ctx.r1.u32 - 16, ctx.r31.u64);
    stores.Store32(ctx.r1.u32 - 96, ctx.r1.u32);
    // Scripts are off
    if (objects::Load8(objects::TlsSlot(ctx, kTlsGate)) == 0)
        return ctx.r3.u32;
    stores.Store8(cursor + 4, 1);
    stores.Store8(cursor + 5, 1);
    stores.Store32(cursor + 0, objects::kNone);
    stores.Store8(cursor + 6, 0);
    uint32_t handle = h3::native::cseries::DataNextHandle(objects::TlsSlot(ctx, kTlsArray), objects::kNone);
    stores.Store32(cursor + 0, handle);
    return handle;  // r3 is data_next_handle's result
})

// Gives the player to whom an object belongs, in one certain kind of multiplayer game.
//   In:  r3 object {+24 its team or player}; r4 where to put the player, or 0
//   Out: r3 = 1 or 0
// (name unconfirmed)
H3_REPLACE_STORES(820A15C0, multiplayer_object_get_owner_player, {
    constexpr uint32_t kEngineVariant = 0x13D4C;
    constexpr uint32_t kEngines = 0x827C5F00;  // the kinds of multiplayer games: for each, where its functions are
    constexpr uint32_t kGameMode = 16;
    constexpr uint32_t kGameOption568 = 568;       // +16 + 552
    constexpr uint32_t kEnginePlayerIds = 0xE198;  // where the players' ids are in the game engine's data
    constexpr uint32_t kObjectOwnerId = 24;
    StoreFrame(stores, ctx, 96);
    // Is one of the ten kinds of games going on?
    uint32_t engine = objects::TlsSlot(ctx, tls::kGameEngineGlobals);
    int32_t variant = int32_t(objects::Load32(engine + kEngineVariant));
    if (variant < 1 || variant > 10)
        return 0;
    if (objects::Load32(kEngines + uint32_t(variant) * 4) == 0)
        return 0;
    // 2: multiplayer. And only with this setting
    uint32_t game = objects::TlsSlot(ctx, tls::kGameGlobals);
    if (int32_t(objects::Load32(game + kGameMode)) != 2)
        return 0;
    if (int16_t(uint16_t(objects::Load32(game + kGameOption568))) != 5)
        return 0;
    // Whose is it? The game keeps a list with a number for each of the 16 players
    uint32_t object = ctx.r3.u32, player = objects::kNone;
    if (object != objects::kNone)
    {
        uint32_t data = objects::Load32(objects::ObjectHeader(ctx, object) + 12);
        // The object belongs to somebody only when it has a number there
        if (data != 0)
        {
            int32_t id = objects::LoadS16(data + kObjectOwnerId);
            if (id != -1)
            {
                for (uint32_t k = 0; k < 16; k++)
                {
                    if (int32_t(objects::Load32(engine + kEnginePlayerIds + k * 4)) != id)
                        continue;
                    uint32_t players = objects::TlsSlot(ctx, objects::kTlsPlayers);
                    // A handle: the element's number (salt) in the upper half, the place in the lower half
                    player = uint32_t(objects::Load16(h3::native::cseries::DataElement(players, k))) << 16 | k;
                    break;
                }
            }
        }
    }
    if (ctx.r4.u32 != 0)
        stores.Store32(ctx.r4.u32, player);
    return player != objects::kNone ? 1u : 0u;
})

// Gives two properties of an entry. Properties are kept as a list of {key, value}.
//   In:  r3 owner {+116 entries of 12 bytes}; r4 which; r5 and r6 where to put them
//   Out: r3 = the second, or NONE
// (name unconfirmed)
H3_REPLACE_STORES(82247E50, property_lists_get_pair, {
    StoreFrame(stores, ctx, 96);
    StoreOverlay memory(stores);
    // havok_body_get_index / _2001's loops (hash_tables.cpp), low words.
    // Go through the list until the key is found; else it is 0
    auto find = [&](uint32_t owner, uint32_t key, uint32_t& value) {
        // A list this long can't be right
        int32_t count = int32_t(memory.Load32(owner + kPropertyCount));
        if (count >= kMaxProperties)
            return false;
        uint32_t list = memory.Load32(owner + kPropertyList);
        value = 0;
        for (int32_t i = 0; i < count; i++)
        {
            // Each entry has 16 bytes: the key, and at +12 the value
            uint32_t entry = list + uint32_t(i) * 16;
            if (memory.Load32(entry) == key)
            {
                value = memory.Load32(entry + 12);
                break;
            }
        }
        return true;
    };
    // Each entry has two lists
    uint32_t record = memory.Load32(memory.Load32(ctx.r3.u32 + 116) + ctx.r4.u32 * 12 + 8);
    uint32_t first = memory.Load32(record + 20), second = memory.Load32(record + 24);
    uint32_t value = 0;
    if (!find(first, 0x2002, value))
        return std::nullopt;
    memory.Store32(ctx.r5.u32, value);
    // 0x2001 says whether there is one, 0x2002 what it is
    uint32_t present = 0;
    if (!find(second, 0x2001, present))
        return std::nullopt;
    if (present == 0)
    {
        memory.Store32(ctx.r6.u32, objects::kNone);
        return objects::kNone;
    }
    if (!find(second, 0x2002, value))
        return std::nullopt;
    memory.Store32(ctx.r6.u32, value);
    return value;
})
