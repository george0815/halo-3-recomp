// Game record writers (docs/ROADMAP.md 6.4 simulation): a timer update
// that resets on a flag, a TLS 108 cursor reset, a multiplayer object ->
// owner player lookup with an out pointer and a property-list pair
// lookup, decompiled as H3_REPLACE_STORES (replace.h). Their callees are
// verified natives (game_time_timer_update 820D63F8, data_next_handle
// 820D04C8, property_list_find_2001 / _2002 820FE330 / 82104E40) or a
// pure leaf (8226D250), inlined as those compute them, so no body calls
// anything. Every one keeps a stack frame (LR at -8 and the back chain,
// plus a saved r31 for 820D4560): those stores are recorded; the frames
// of the callees (natives now) are not. Names are guesses ("name
// unconfirmed").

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

    // lis -32254 (0x82020000) + 9500: 0.0; + 18700: 1e-4 (the timers' end
    // margin, as game_time.cpp).
    constexpr uint32_t kRealZero = 0x8202251C;
    constexpr uint32_t kTimerEpsilon = 0x8202490C;
    constexpr uint32_t kSecondsPerTick = 8;  // game time globals (TLS 188), real

    // A leaf with a frame (mflr; stw r12,-8(r1); stwu r1,-bytes(r1)).
    void StoreFrame(GuestStores& stores, const PPCContext& ctx, uint32_t bytes)
    {
        stores.Store32(ctx.r1.u32 - 8, uint32_t(ctx.lr));
        stores.Store32(ctx.r1.u32 - bytes, ctx.r1.u32);
    }

    // The property lists (owner +76 16-byte entries, +80 s32 count) and
    // the cap hash_tables.cpp's natives decline past.
    constexpr uint32_t kPropertyList = 76;
    constexpr uint32_t kPropertyCount = 80;
    constexpr int32_t kMaxProperties = 1 << 20;
}

// timer_update_with_reset(r3 record) -> r3: game_time_timer_update on the
// timer at +104 (820D63F8, inlined as its native: count up to the target
// +4 or down to 0 by seconds per tick, +10 bit 1 when done; 0 when the
// target is 0.0 or it was done), then, when the record's u16 +114 (the
// timer's +10) has bit 1 (read after the update's stores), the timer's +0
// and +4 = 0.0 and +10 = 0. r3 = the update's result (name unconfirmed).
H3_REPLACE_STORES(820D63A0, timer_update_with_reset, {
    if (ppc::FlushModeOn())
        return std::nullopt;
    uint32_t timer = ctx.r3.u32 + 104;
    StoreFrame(stores, ctx, 96);
    StoreOverlay memory(stores);
    uint32_t result = 0;
    uint32_t targetBits = memory.Load32(timer + 4);
    double target = double(memory.LoadFloat(timer + 4));
    uint16_t flags = memory.Load16(timer + 10);
    if (target != double(objects::LoadFloat(kRealZero)) && ((flags >> 1) & 1) == 0)
    {
        result = 1;
        double epsilon = double(objects::LoadFloat(kTimerEpsilon));
        double perTick = double(memory.LoadFloat(objects::TlsSlot(ctx, tls::kGameTimeGlobals) + kSecondsPerTick));
        double current = double(memory.LoadFloat(timer + 0));
        if (flags & 1)
        {
            double end = objects::Single(target - epsilon);    // fsubs f11,f13,f0
            double next = objects::Single(perTick + current);  // fadds f0,f0,f12
            if (next != next)
                return std::nullopt;  // NaN payloads: the original runs (as 820D63F8's native)
            memory.Store32(timer + 0, objects::SingleBits(next));
            if (!(next < end))
            {
                memory.Store32(timer + 0, objects::FloatRegisterBits(targetBits));
                memory.Store16(timer + 10, uint16_t(flags | 2));
            }
        }
        else
        {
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
    if ((memory.Load16(timer + 10) >> 1) & 1)
    {
        uint32_t zero = objects::FloatRegisterBits(objects::Load32(kRealZero));
        memory.Store32(timer + 0, zero);
        memory.Store16(timer + 10, 0);
        memory.Store32(timer + 4, zero);
    }
    return result;
})

// tls108_cursor_reset(r3 cursor) -> the cursor's new handle (r3 as it came
// when the gate is closed): nothing when TLS 336's
// +0 byte is clear; else +4 = +5 = 1, +0 = NONE, +6 = 0, then +0 = the
// first active handle of the TLS 108 data array (data_next_handle from
// NONE). Its frame (LR, r31 at -16, back chain at -96) is recorded (name
// unconfirmed).
H3_REPLACE_STORES(820D4560, tls108_cursor_reset, {
    constexpr uint32_t kTlsGate = 336;
    constexpr uint32_t kTlsArray = 108;
    uint32_t cursor = ctx.r3.u32;
    stores.Store32(ctx.r1.u32 - 8, uint32_t(ctx.lr));
    stores.Store64(ctx.r1.u32 - 16, ctx.r31.u64);
    stores.Store32(ctx.r1.u32 - 96, ctx.r1.u32);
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

// multiplayer_object_get_owner_player(r3 object, r4 out or null) -> r3 1
// when the object's owner player was found (*r4 = its handle), else 0
// (*r4 untouched, except NONE stored when the lookup itself fails). Only
// when the game engine globals' (TLS 100) s32 +0x13D4C is 1..10 with a
// non-null engine at 0x827C5F00 + 4 x it, the game globals' (TLS 128) +16
// is 2 and their s16 +568 (the low half of the word) is 5. The lookup
// (8226D250, inlined): the object's s16 +24 searched among TLS 100's 16
// words at +0xE198; index k -> the players array's handle (salt << 16 |
// k) (name unconfirmed).
H3_REPLACE_STORES(820A15C0, multiplayer_object_get_owner_player, {
    constexpr uint32_t kEngineVariant = 0x13D4C;   // lis 1 | 15692
    constexpr uint32_t kEngines = 0x827C5F00;      // lis -32132 (0x827C0000) + 24320
    constexpr uint32_t kGameMode = 16;
    constexpr uint32_t kGameOption568 = 568;       // +16 + 552
    constexpr uint32_t kEnginePlayerIds = 0xE198;  // addis 1 - 7784
    constexpr uint32_t kObjectOwnerId = 24;
    StoreFrame(stores, ctx, 96);
    uint32_t engine = objects::TlsSlot(ctx, tls::kGameEngineGlobals);
    int32_t variant = int32_t(objects::Load32(engine + kEngineVariant));
    if (variant < 1 || variant > 10)
        return 0;
    if (objects::Load32(kEngines + uint32_t(variant) * 4) == 0)
        return 0;
    uint32_t game = objects::TlsSlot(ctx, tls::kGameGlobals);
    if (int32_t(objects::Load32(game + kGameMode)) != 2)
        return 0;
    if (int16_t(uint16_t(objects::Load32(game + kGameOption568))) != 5)
        return 0;
    // 8226D250
    uint32_t object = ctx.r3.u32, player = objects::kNone;
    if (object != objects::kNone)
    {
        uint32_t data = objects::Load32(objects::ObjectHeader(ctx, object) + 12);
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

// property_lists_get_pair(r3 owner, r4 index, r5 out, r6 out) -> r3: the
// entry index of the owner's +116 12-byte table holds at +8 a record whose
// +20 / +24 are property lists: *r5 = the low word of list +20's 0x2002
// value (0 when none); then *r6 = NONE and r3 = NONE when list +24 has no
// nonzero 0x2001 value, else *r6 = r3 = the low word of its 0x2002 value.
// The second list is read after the *r5 store (overlay) (name
// unconfirmed).
H3_REPLACE_STORES(82247E50, property_lists_get_pair, {
    StoreFrame(stores, ctx, 96);
    StoreOverlay memory(stores);
    // property_list_find_2002 / _2001's loops (hash_tables.cpp), low words.
    auto find = [&](uint32_t owner, uint32_t key, uint32_t& value) {
        int32_t count = int32_t(memory.Load32(owner + kPropertyCount));
        if (count >= kMaxProperties)
            return false;
        uint32_t list = memory.Load32(owner + kPropertyList);
        value = 0;
        for (int32_t i = 0; i < count; i++)
        {
            uint32_t entry = list + uint32_t(i) * 16;
            if (memory.Load32(entry) == key)
            {
                value = memory.Load32(entry + 12);
                break;
            }
        }
        return true;
    };
    uint32_t record = memory.Load32(memory.Load32(ctx.r3.u32 + 116) + ctx.r4.u32 * 12 + 8);
    uint32_t first = memory.Load32(record + 20), second = memory.Load32(record + 24);
    uint32_t value = 0;
    if (!find(first, 0x2002, value))
        return std::nullopt;
    memory.Store32(ctx.r5.u32, value);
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
