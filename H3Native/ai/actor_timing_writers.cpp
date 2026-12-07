// Actor timing writers (docs/ROADMAP.md 6.4 simulation, AI): a direction
// vector from flag bits, a random delay in ticks from the character's
// ranges (advances the global random seed), the behavior state stack's
// slot at a depth, and the expiry of a TLS 160 record's timed entries,
// decompiled as H3_REPLACE_STORES (replace.h). None of them calls
// anything. Float natives decline when the host is in flush mode
// (ppc::FlushModeOn). Known stack writes are recorded. Names are guesses
// ("name unconfirmed").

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
    using h3::native::Run;
    using h3::native::cseries::StoreOverlay;
    using objects::Single;

    // lis -32254 (0x82020000) + 8700: 1.0; + 9500: 0.0; + 11712: 0.5.
    // lis -32253 (0x82030000) + 10552: -1.0. lis -32256 + 2868: 1 / 65535.
    constexpr uint32_t kRealOne = 0x820221FC;
    constexpr uint32_t kRealZero = 0x8202251C;
    constexpr uint32_t kRealHalf = 0x82022DC0;
    constexpr uint32_t kRealMinusOne = 0x82032938;
    constexpr uint32_t kHalfwordScale = 0x82000B34;

    // lis -32141 (0x82730000) - 11432: the AI behavior table (12-byte
    // entries; +4 u16 the behavior's state bytes).
    constexpr uint32_t kBehaviorTable = 0x8272D358;

    constexpr uint32_t kTlsRandomSeed = 700;    // the global seed's address (random_math.cpp)
    constexpr uint32_t kTlsTimedOwners = 160;   // data array, 264-byte elements
    constexpr uint32_t kTlsTimedTargets = 180;  // data array, 204-byte elements
    constexpr uint32_t kDataOffset = 68;        // data array: the elements

    // Most parent characters 82568ED0 walks before the original runs
    // instead (a cycle).
    constexpr uint32_t kMaxCharacters = 64;

    uint32_t RealBits(uint32_t address) { return objects::FloatRegisterBits(objects::Load32(address)); }
}

// ai_direction_from_flags(r3 flags, r4 out) -> r3 as it came: the first
// of bits 0x10 / 0x20 / 0x40 / 0x80 / 0x100 / 0x200 set picks +z / -z /
// +y / -y / +x / -x as out (0.0 / 1.0 / -1.0 stored in the listing's
// order per case); none: nothing (name unconfirmed).
H3_REPLACE_STORES(8250B200, ai_direction_from_flags, {
    uint32_t flags = ctx.r3.u32, out = ctx.r4.u32;
    uint32_t zero = RealBits(kRealZero), one = RealBits(kRealOne), minus = RealBits(kRealMinusOne);
    if (flags & 0x10)
    {
        stores.Store32(out + 0, zero);
        stores.Store32(out + 8, one);
        stores.Store32(out + 4, zero);
    }
    else if (flags & 0x20)
    {
        stores.Store32(out + 0, zero);
        stores.Store32(out + 4, zero);
        stores.Store32(out + 8, minus);
    }
    else if (flags & 0x40)
    {
        stores.Store32(out + 0, zero);
        stores.Store32(out + 4, one);
        stores.Store32(out + 8, zero);
    }
    else if (flags & 0x80)
    {
        stores.Store32(out + 0, zero);
        stores.Store32(out + 8, zero);
        stores.Store32(out + 4, minus);
    }
    else if (flags & 0x100)
    {
        stores.Store32(out + 8, zero);
        stores.Store32(out + 0, one);
        stores.Store32(out + 4, zero);
    }
    else if (flags & 0x200)
    {
        stores.Store32(out + 0, minus);
        stores.Store32(out + 8, zero);
        stores.Store32(out + 4, zero);
    }
    return ctx.r3.u32;
})

// actor_random_delay_ticks(r3 actor, r5 alternate) -> ticks: the
// actor's character (+92) or the first parent (+16) whose +156 count is
// above 0, its +160 block: reals (+48, +52) / (+56, +60) for s16 +770 <
// 2, (+64, +68) / (+72, +76) from 2 on, the second pair when r5's low
// byte is set; the seed (TLS 700) advanced, r3 = fctiwz((low + (high -
// low) x (seed >> 16) / 65535) x ticks per second + 0.5). Without a
// character (NONE at the end of the chain or a null block) r3 = 3 x ticks
// per second. The red-zone spills (-32 the result, -24 / -16 the fcfid
// inputs) are recorded (name unconfirmed).
H3_REPLACE_STORES(82568ED0, actor_random_delay_ticks, {
    if (ppc::FlushModeOn())
        return std::nullopt;
    uint32_t sp = ctx.r1.u32;
    uint32_t actor = objects::Load32(objects::TlsSlot(ctx, tls::kActors) + kDataOffset) + (ctx.r3.u32 & 0xFFFF) * 2700;
    uint32_t time = objects::TlsSlot(ctx, tls::kGameTimeGlobals);
    uint32_t r3 = uint32_t(int32_t(objects::LoadS16(time + 4))) * 3;
    stores.Store32(sp - 32, r3);
    uint32_t character = objects::Load32(actor + 92);
    if (character == objects::kNone)
        return r3;
    uint32_t tag = 0;
    for (uint32_t walked = 0;; walked++)
    {
        if (walked >= kMaxCharacters)
            return std::nullopt;
        tag = objects::RawTagAddress(character);
        if (int32_t(objects::Load32(tag + 156)) > 0)
            break;
        character = objects::Load32(tag + 16);
        if (character == objects::kNone)
            return r3;
    }
    uint32_t block = objects::Load32(tag + 160);
    if (block == 0)
        return r3;
    bool alternate = (ctx.r5.u32 & 0xFF) != 0;
    uint32_t pair = objects::LoadS16(actor + 770) >= 2 ? (alternate ? 72 : 64) : (alternate ? 56 : 48);
    double low = double(objects::LoadFloat(block + pair));
    double high = double(objects::LoadFloat(block + pair + 4));
    double range = Single(high - low);
    uint32_t seedAddress = objects::TlsSlot(ctx, kTlsRandomSeed);
    if (run == Run::Check && seedAddress >= 0x10000)
        stores.Watch(seedAddress, 4);
    uint32_t seed = objects::Load32(seedAddress) * 0x19660Du + 0x3C6EF35Fu;
    stores.Store32(seedAddress, seed);
    uint64_t random = seed >> 16;
    int32_t ticksPerSecond = objects::LoadS16(time + 4);
    stores.Store64(sp - 24, random);
    stores.Store64(sp - 16, uint64_t(int64_t(ticksPerSecond)));
    double f10 = Single(double(int64_t(random)));
    double f11 = Single(double(int64_t(ticksPerSecond)));
    double f13 = Single(f10 * double(objects::LoadFloat(kHalfwordScale)));
    f13 = Single(f13 * range + low);
    double f0 = Single(f13 * f11 + double(objects::LoadFloat(kRealHalf)));
    uint32_t ticks = uint32_t(objects::TruncateToInt32(f0));
    stores.Store32(sp - 32, ticks);
    return ticks;
})

// actor_behavior_state_at_depth(r3 actor, r4 s16 depth) -> r3: the
// behavior state stack's offsets are u16 at +628 + 2 x depth. Depth 0:
// that slot = 0; depth < 8 (negative too): slot = the parent's (depth -
// 1, when 0..7; else 0, zero-extended) + the parent behavior's state
// size (behavior = s16 u16 at actor + s16 parent slot + 116, -1 without
// a parent; table entry +4, s16). Then r3 = actor + s16 slot + 116 for
// depth 0..7, else 0 (name unconfirmed).
H3_REPLACE_STORES(8252AB28, actor_behavior_state_at_depth, {
    uint32_t actor = ctx.r3.u32;
    int32_t depth = int16_t(uint16_t(ctx.r4.u32));
    StoreOverlay memory(stores);
    auto slot = [&](int32_t d) { return actor + uint32_t(d + 314) * 2; };
    if (depth == 0)
    {
        memory.Store16(actor + 628, 0);
    }
    else if (depth < 8)
    {
        int32_t parent = int16_t(uint16_t(depth - 1));
        bool inRange = parent >= 0 && parent < 8;
        int32_t behavior = -1;
        if (inRange)
            behavior = int16_t(memory.Load16(actor + uint32_t(int32_t(int16_t(memory.Load16(slot(parent))))) + 116));
        int32_t size = int16_t(memory.Load16(kBehaviorTable + 4 + uint32_t(behavior) * 12));
        uint32_t base = inRange ? memory.Load16(slot(parent)) : 0;
        memory.Store16(slot(depth), uint16_t(base + uint32_t(size)));
    }
    if (depth < 0 || depth >= 8)
        return 0u;
    return actor + uint32_t(int32_t(int16_t(memory.Load16(slot(depth))))) + 116;
})

// timed_entries_expire(r3 owner handle) -> r3 as it came: the owner (TLS
// 160, 264 bytes) has ten 16-byte entries at +104 (u16 +0, +2; +4; +8
// target handle; +12 expiry time). An entry in use (u16 +0 != 0xFFFF and
// +8 != NONE) whose expiry is set and below the game time (s32, TLS 188
// +12): its target (TLS 180, 204 bytes) +136 = NONE, then the entry's
// +0 / +2 = 0xFFFF, +4 / +12 = 0, +8 = NONE (listing order) (name
// unconfirmed).
H3_REPLACE_STORES(820AC818, timed_entries_expire, {
    uint32_t owner = objects::Load32(objects::TlsSlot(ctx, kTlsTimedOwners) + kDataOffset) + (ctx.r3.u32 & 0xFFFF) * 264;
    StoreOverlay memory(stores);
    for (int32_t i = 0; i < 10; i++)
    {
        uint32_t entry = owner + 104 + uint32_t(i) * 16;
        if (memory.Load16(entry + 0) == 0xFFFF || memory.Load32(entry + 8) == objects::kNone)
            continue;
        int32_t expiry = int32_t(memory.Load32(entry + 12));
        if (expiry == -1)
            continue;
        if (!(expiry < int32_t(memory.Load32(objects::TlsSlot(ctx, tls::kGameTimeGlobals) + 12))))
            continue;
        uint32_t target = memory.Load32(objects::TlsSlot(ctx, kTlsTimedTargets) + kDataOffset)
            + (memory.Load32(entry + 8) & 0xFFFF) * 204;
        memory.Store32(target + 136, objects::kNone);
        memory.Store16(entry + 0, 0xFFFF);
        memory.Store32(entry + 12, 0);
        memory.Store32(entry + 8, objects::kNone);
        memory.Store16(entry + 2, 0xFFFF);
        memory.Store32(entry + 4, 0);
    }
    return ctx.r3.u32;
})
