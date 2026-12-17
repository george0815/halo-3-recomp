// Game option and engine record writers (docs/ROADMAP.md 6.4 simulation;
// addresses 8208-823C): validated copies of small option blocks (the
// game variants' traits), their defaults, a player's event slots, a
// countdown byte pair, a normalized blend, a bit iterator over six masks
// and a few counters, decompiled as H3_REPLACE_STORES (replace.h). None
// calls anything; 82087F58 saves r29-r31 and LR without a frame, 82276BA8
// r30 / r31, 8212CD58 converts at -16: all recorded. Float natives
// decline when the host is in flush mode and on NaN inputs. Reads that
// follow a store go through a StoreOverlay. Names are guesses ("name
// unconfirmed").

#include "cseries/ppc_float.h"
#include "cseries/store_overlay.h"
#include "game/countdown_bytes.h"
#include "game/game_state_layout.h"
#include "objects/object_reads.h"
#include "replace.h"

#include <bit>
#include <cmath>
#include <cstdint>
#include <optional>

namespace
{
    namespace objects = h3::native::objects;
    namespace ppc = h3::native::cseries::ppc;
    namespace tls = h3::native::game::tls;
    using h3::native::GuestStores;
    using h3::native::cseries::StoreOverlay;
    using objects::Load16;
    using objects::Load32;
    using objects::Load8;
    using objects::LoadS16;
    using objects::LoadS8;
    using objects::Single;
    using objects::SingleBits;

    constexpr uint32_t kNone = 0xFFFFFFFF;
    constexpr uint32_t kDataOffset = 68;  // data array: the elements

    // lis -32254 (0x82020000) + 9500: 0.0, - 800: 1.0.
    constexpr uint32_t kRealZero = 0x8202251C;
    constexpr uint32_t kRealOne = 0x820221FC;
    // lis -32132 (0x827C0000) + 24320: 11 pointers by game engine.
    constexpr uint32_t kGameEngines = 0x827C5F00;
    // lis -32139 (0x82750000) - 18160 + 0x10000 + 1764 / + 1744.
    constexpr uint32_t kStackedCount = 0x8275BFF4;
    constexpr uint32_t kStackedEntries = 0x8275BFE0;
    // lis -32107 (0x82950000) - 25872 / - 28808; lis -32118 (0x828A0000) +
    // 7896.
    constexpr uint32_t kMainThreadOnly = 0x82949AF0;
    constexpr uint32_t kMainGlobals = 0x82948F78;
    constexpr uint32_t kReasonMask = 0x828A1ED8;

    // One option copied when it is at most the limit (0 only with force);
    // above it, 0 with force, else left alone.
    void CopyOption8(StoreOverlay& memory, uint32_t to, uint32_t from, uint32_t limit, bool force)
    {
        uint8_t value = memory.Load8(from);
        if (value > limit ? force : (value != 0 || force))
            memory.Store8(to, value > limit ? 0 : value);
    }
    void CopyOption16(StoreOverlay& memory, uint32_t to, uint32_t from, uint32_t limit, bool force)
    {
        uint16_t value = memory.Load16(from);
        if (value > limit ? force : (value != 0 || force))
            memory.Store16(to, value > limit ? 0 : value);
    }

    void CopyOptionS8(StoreOverlay& memory, uint32_t to, uint32_t from, bool force)
    {
        int8_t option = int8_t(memory.Load8(from));
        if (option >= -3 ? force || option != -2 : force)
            memory.Store8(to, option >= -3 ? uint8_t(option) : 0xFE);
    }

    // The bodies of the five trait copies (82265A98, 82265ED8 with its LR
    // and 96-byte frame at sp, 82266558, 82266698, 82266828).
    void WeaponTraits(StoreOverlay& memory, uint32_t to, uint32_t from, bool force)
    {
        const uint32_t options[][2] = { { 0, 12 }, { 1, 9 }, { 2, 5 }, { 4, 5 }, { 3, 2 } };
        for (const auto& option : options)
            CopyOption8(memory, to + option[0], from + option[0], option[1], force);
        for (uint32_t i = 5; i < 8; i++)
            memory.Store8(to + i, 0);
    }
    void SpawnTraits(StoreOverlay& memory, uint32_t sp, uint32_t lr, uint32_t to, uint32_t from, bool force)
    {
        memory.Store32(sp - 8, lr);
        memory.Store32(sp - 96, sp);
        CopyOption8(memory, to + 4, from + 4, 12, force);
        CopyOptionS8(memory, to + 2, from + 2, force);
        CopyOptionS8(memory, to + 3, from + 3, force);
        CopyOption16(memory, to, from, 2, force);
        for (uint32_t offset : { 6u, 5u, 7u })
            CopyOption8(memory, to + offset, from + offset, 2, force);
    }
    void ShieldTraits(StoreOverlay& memory, uint32_t to, uint32_t from, bool force)
    {
        CopyOption8(memory, to + 0, from + 0, 10, force);
        CopyOption8(memory, to + 1, from + 1, 5, force);
        CopyOption8(memory, to + 2, from + 2, 3, force);
        memory.Store8(to + 3, 0);
    }
    void MovementTraits(StoreOverlay& memory, uint32_t to, uint32_t from, bool force)
    {
        const uint32_t limits[] = { 4, 3, 4, 13 };
        for (uint32_t i = 0; i < 4; i++)
            CopyOption8(memory, to + i, from + i, limits[i], force);
    }
    void SensorTraits(StoreOverlay& memory, uint32_t to, uint32_t from, bool force)
    {
        CopyOption16(memory, to + 0, from + 0, 4, force);
        CopyOption16(memory, to + 2, from + 2, 7, force);
    }

    // An s8 team-like option: 0 and up, -1, -2 ("unchanged") and -3 are
    // valid; -2 is only stored with force, which also turns others into -2.
    void SetOptionS8(GuestStores& stores, uint32_t to, uint32_t value, bool force)
    {
        int8_t option = int8_t(value);
        if (option >= -3)
        {
            if (force || option != -2)
                stores.Store8(to, uint8_t(option));
        }
        else if (force)
            stores.Store8(to, 0xFE);
    }
}

// trait_byte_2_set / trait_byte_3_set(r3 traits, r4 s8 value, r5 bool
// force) -> r3 as it came (names unconfirmed).
H3_REPLACE_STORES(82266410, trait_byte_2_set, {
    SetOptionS8(stores, ctx.r3.u32 + 2, ctx.r4.u32, (ctx.r5.u32 & 0xFF) != 0);
    return ctx.r3.u32;
})
H3_REPLACE_STORES(822664D8, trait_byte_3_set, {
    SetOptionS8(stores, ctx.r3.u32 + 3, ctx.r4.u32, (ctx.r5.u32 & 0xFF) != 0);
    return ctx.r3.u32;
})

// shield_traits_copy(r3 to, r4 from, r5 bool force) -> r3 as it came:
// three options (at most 10, 5, 3), byte +3 = 0 (name unconfirmed).
H3_REPLACE_STORES(82266558, shield_traits_copy, {
    StoreOverlay memory(stores);
    ShieldTraits(memory, ctx.r3.u32, ctx.r4.u32, (ctx.r5.u32 & 0xFF) != 0);
    return ctx.r3.u32;
})

// movement_traits_copy(r3 to, r4 from, r5 bool force) -> r3 as it came:
// four options (at most 4, 3, 4, 13) (name unconfirmed).
H3_REPLACE_STORES(82266698, movement_traits_copy, {
    StoreOverlay memory(stores);
    MovementTraits(memory, ctx.r3.u32, ctx.r4.u32, (ctx.r5.u32 & 0xFF) != 0);
    return ctx.r3.u32;
})

// sensor_traits_copy(r3 to, r4 from, r5 bool force) -> r3 as it came: two
// u16 options (at most 4, 7) (name unconfirmed).
H3_REPLACE_STORES(82266828, sensor_traits_copy, {
    StoreOverlay memory(stores);
    SensorTraits(memory, ctx.r3.u32, ctx.r4.u32, (ctx.r5.u32 & 0xFF) != 0);
    return ctx.r3.u32;
})

// player_traits_set_defaults(r3 traits (28 bytes)) -> r3 as it came (name
// unconfirmed).
H3_REPLACE_STORES(822669C0, player_traits_set_defaults, {
    uint32_t traits = ctx.r3.u32;
    const uint8_t first[] = { 4, 7, 1, 2, 2, 0, 0, 0 };
    for (uint32_t i = 0; i < 8; i++)
        stores.Store8(traits + i, first[i]);
    stores.Store16(traits + 8, 1);
    const uint8_t second[] = { 0xFF, 0xFF, 6, 2, 1, 1, 5, 3, 3, 0, 1, 2, 1, 1 };
    for (uint32_t i = 0; i < 14; i++)
        stores.Store8(traits + 10 + i, second[i]);
    stores.Store16(traits + 24, 3);
    stores.Store16(traits + 26, 3);
    return traits;
})

// option_flags_copy(r3 to, r4 from) -> r3 as it came: u16 +2 when at most
// 2, then bits 0-4 of u16 +0 one at a time (name unconfirmed).
H3_REPLACE_STORES(82264418, option_flags_copy, {
    StoreOverlay memory(stores);
    uint32_t to = ctx.r3.u32, from = ctx.r4.u32;
    uint16_t kind = memory.Load16(from + 2);
    if (kind <= 2)
        memory.Store16(to + 2, kind);
    for (uint32_t bit = 1; bit <= 16; bit <<= 1)
    {
        bool set = (memory.Load16(from) & bit) != 0;
        uint16_t flags = memory.Load16(to);
        memory.Store16(to, uint16_t(set ? flags | bit : flags & ~bit));
    }
    return to;
})

// player_event_slot_take(r3 player, r4 byte kind) -> the event's number
// or -1 (no multiplayer engine, no player): the first of the player's
// eight 8-byte slots (+808) that is free or older than 60 seconds, else
// the oldest, gets the engine globals' next number (+63908), the kind and
// the time. Saves r30 / r31 (name unconfirmed).
H3_REPLACE_STORES(82276BA8, player_event_slot_take, {
    stores.Store64(ctx.r1.u32 - 16, ctx.r30.u64);
    stores.Store64(ctx.r1.u32 - 8, ctx.r31.u64);
    uint32_t engine = objects::TlsSlot(ctx, tls::kGameEngineGlobals);
    int32_t kind = int32_t(Load32(engine + 0x13D4C));
    if (kind < 1 || kind > 10 || Load32(kGameEngines + uint32_t(kind) * 4) == 0 || ctx.r3.u32 == kNone)
        return kNone;
    uint32_t player = Load32(objects::TlsSlot(ctx, tls::kPlayers) + kDataOffset) + (ctx.r3.u32 & 0xFFFF) * 880;
    uint32_t time = objects::TlsSlot(ctx, tls::kGameTimeGlobals), now = Load32(time + 12);
    int32_t limit = LoadS16(time + 4) * 60, oldest = 0;
    uint32_t chosen = 0;
    for (uint32_t i = 0; i < 8; i++)
    {
        int32_t age = int32_t(now - Load32(player + 808 + i * 8 + 4));
        if (Load16(player + 808 + i * 8) == 0xFFFF || age > limit)
        {
            chosen = i;
            break;
        }
        if (age > oldest)
        {
            chosen = i;
            oldest = age;
        }
    }
    uint32_t counter = engine + 65536 - 1628;
    uint16_t number = Load16(counter);
    stores.Store16(counter, uint16_t(number + 1));
    stores.Store8(player + chosen * 8 + 810, uint8_t(ctx.r4.u32));
    stores.Store32(player + chosen * 8 + 812, now);
    stores.Store16(player + chosen * 8 + 808, number);
    return number;
})

// countdown_bytes_update(r3 record) -> r3 as it came: s8 +21 counts down;
// at 0 the pending byte +22 moves to +20 and the count restarts at half a
// second of ticks, or without one +20 and +21 become 0 (name
// unconfirmed).
H3_REPLACE_STORES(8212CD58, countdown_bytes_update, {
    StoreOverlay memory(stores);
    if (!h3::native::game::CountdownBytesUpdate(memory, ctx, ctx.r1.u32, ctx.r3.u32))
        return std::nullopt;
    return ctx.r3.u32;
})

// vector3d_blend_normalize(r3 a, r4 b, f1 t, r6 out) -> r3 as it came:
// a x (1.0 - t) + b x t, then over its length unless that is 0.0 (name
// unconfirmed).
H3_REPLACE_STORES(8219CC18, vector3d_blend_normalize, {
    if (ppc::FlushModeOn())
        return std::nullopt;
    StoreOverlay memory(stores);
    auto real = [&](uint32_t address) { return double(memory.LoadFloat(address)); };
    uint32_t a = ctx.r3.u32, b = ctx.r4.u32, out = ctx.r6.u32;
    double t = ctx.f1.f64, one = real(kRealOne), rest = Single(one - t);
    for (uint32_t i = 0; i < 12; i += 4)
    {
        double value = Single(real(a + i) * rest + Single(real(b + i) * t));
        if (std::isnan(value))
            return std::nullopt;
        memory.Store32(out + i, SingleBits(value));
    }
    double x = real(out + 0), y = real(out + 4), z = real(out + 8);
    double squared = Single(y * y);
    squared = Single(x * x + squared);
    squared = Single(z * z + squared);
    if (squared == real(kRealZero))
        return ctx.r3.u32;
    double scale = Single(one / Single(std::sqrt(squared)));
    if (std::isnan(scale))
        return std::nullopt;
    const double values[] = { x, y, z };
    for (uint32_t i = 0; i < 3; i++)
    {
        double value = Single(values[i] * scale);
        if (std::isnan(value))
            return std::nullopt;
        memory.Store32(out + i * 4, SingleBits(value));
    }
    return ctx.r3.u32;
})

// changed_bit_iterator_next(r3 iterator {word, words, bits}, r4 masks, r5
// out index) -> bool: the next set bit of a word combined from six masks
// (+4, +12, +20, +28, +36, +44 of r4); out = its index. Saves r29-r31 and
// LR without a frame (name unconfirmed).
H3_REPLACE_STORES(82087F58, changed_bit_iterator_next, {
    StoreOverlay memory(stores);
    uint32_t sp = ctx.r1.u32, iterator = ctx.r3.u32, masks = ctx.r4.u32;
    const PPCRegister* registers[] = { &ctx.r29, &ctx.r30, &ctx.r31 };
    for (uint32_t i = 0; i < 3; i++)
    {
        memory.Store32(sp - 32 + i * 8, uint32_t(registers[i]->u64 >> 32));
        memory.Store32(sp - 28 + i * 8, registers[i]->u32);
    }
    memory.Store32(sp - 8, uint32_t(ctx.lr));
    uint32_t word = memory.Load32(iterator), bits = memory.Load32(iterator + 8);
    int32_t words = int32_t(memory.Load32(iterator + 4));
    if (bits == 0)
    {
        auto mask = [&](uint32_t offset) { return memory.Load32(memory.Load32(masks + offset) + word * 4); };
        for (uint32_t steps = 0; bits == 0; steps++)
        {
            if (steps == 0x10000)
                return std::nullopt;
            memory.Store32(iterator, ++word);
            if (int32_t(word) >= words)
                break;
            uint32_t a = mask(4), b = mask(12), e = mask(20), c = mask(28), d = mask(36), f = mask(44);
            uint32_t outside = a & ~b, kept = ((c & b) | outside) & d;
            bits = ((kept & b) ^ f) | ((b & e) ^ f);
            bits |= ~(d | ~outside) | ~(d | ~e) | (kept ^ e);
            memory.Store32(iterator + 8, bits);
        }
    }
    word = memory.Load32(iterator);
    if (int32_t(word) >= int32_t(memory.Load32(iterator + 4)))
        return 0;
    bits = memory.Load32(iterator + 8);
    memory.Store32(iterator + 8, bits & (bits - 1));
    uint32_t lowest = bits & (0u - bits);
    memory.Store32(ctx.r5.u32, word * 32 - uint32_t(std::countl_zero(lowest)) + 31);
    return 1;
})

// stacked_entry_push() -> the next 20-byte entry (0x8275BFE0); the count
// goes up. stacked_entry_pop() -> r3 as it came: down (names
// unconfirmed).
H3_REPLACE_STORES(821BA870, stacked_entry_push, {
    uint32_t count = Load32(kStackedCount);
    stores.Store32(kStackedCount, count + 1);
    return kStackedEntries + count * 20;
})
H3_REPLACE_STORES(821BA8B0, stacked_entry_pop, {
    stores.Store32(kStackedCount, Load32(kStackedCount) - 1);
    return ctx.r3.u32;
})

// main_suspend_count_change(r3 bool up) -> r3 as it came: +120 of the
// main loop's globals up or down, from the main thread only (TLS 116 ==
// 1) while 0x82949AF0 is set (name unconfirmed).
H3_REPLACE_STORES(821A9C08, main_suspend_count_change, {
    if (Load32(kMainThreadOnly) != 0 && objects::TlsSlot(ctx, tls::kThreadIndex) != 1)
        return ctx.r3.u32;
    uint32_t count = Load32(kMainGlobals + 120);
    stores.Store32(kMainGlobals + 120, (ctx.r3.u32 & 0xFF) != 0 ? count + 1 : count - 1);
    return ctx.r3.u32;
})

// main_reason_bit_set(r3 bit) -> r3 as it came: a bit of the mask at
// 0x828A1ED8 joins +108 and leaves +112; byte +82 = whether any of +100,
// +104, +108, +112 has bits (name unconfirmed).
H3_REPLACE_STORES(821A9DA8, main_reason_bit_set, {
    uint32_t bit = objects::ShiftBit(ctx.r3.u32) & Load32(kReasonMask);
    if (bit == 0)
        return ctx.r3.u32;
    bit = objects::ShiftBit(ctx.r3.u32);
    uint32_t set = Load32(kMainGlobals + 108) | bit, waiting = Load32(kMainGlobals + 112) & ~bit;
    stores.Store32(kMainGlobals + 108, set);
    stores.Store32(kMainGlobals + 112, waiting);
    bool any = Load32(kMainGlobals + 100) != 0 || Load32(kMainGlobals + 104) != 0 || set != 0 || waiting != 0;
    stores.Store8(kMainGlobals + 82, any ? 1 : 0);
    return ctx.r3.u32;
})

// nonce_slot_clear_if_equal(r3 session, r4 slot, r5 8 bytes) -> r3 as it
// came: the 16-byte slot at +0x68338 whose first 8 bytes equal them is
// zeroed (its last word twice, as the original does) (name unconfirmed).
H3_REPLACE_STORES(823CEF48, nonce_slot_clear_if_equal, {
    uint32_t slot = ctx.r3.u32 + (ctx.r4.u32 << 4) + 0x70000 - 31944;
    for (uint32_t i = 0; i < 8; i++)
        if (Load8(ctx.r5.u32 + i) != Load8(slot + i))
            return ctx.r3.u32;
    for (uint32_t i = 0; i < 16; i += 4)
        stores.Store32(slot + i, 0);
    stores.Store32(slot + 12, 0);
    return ctx.r3.u32;
})

// weapon_traits_copy(r3 to, r4 from, r5 bool force) -> r3 as it came:
// options +0, +1, +2, +4, +3 (at most 12, 9, 5, 5, 2), bytes +5 to +7 = 0
// (name unconfirmed).
H3_REPLACE_STORES(82265A98, weapon_traits_copy, {
    StoreOverlay memory(stores);
    WeaponTraits(memory, ctx.r3.u32, ctx.r4.u32, (ctx.r5.u32 & 0xFF) != 0);
    return ctx.r3.u32;
})

// spawn_traits_copy(r3 to, r4 from, r5 bool force) -> r3 as it came:
// option +4 (at most 12), the s8 ones +2 and +3, u16 +0 and +6, +5, +7 (at
// most 2). LR and the 96-byte frame recorded (name unconfirmed).
H3_REPLACE_STORES(82265ED8, spawn_traits_copy, {
    StoreOverlay memory(stores);
    SpawnTraits(memory, ctx.r1.u32, uint32_t(ctx.lr), ctx.r3.u32, ctx.r4.u32, (ctx.r5.u32 & 0xFF) != 0);
    return ctx.r3.u32;
})

// player_traits_copy(r3 to, r4 optional from, r5 bool force) -> to + 24,
// or r3 as it came without a source: the five groups of the 28 bytes copied
// (+0 weapon, +8 spawn, +16 shield, +20 movement, +24 sensor traits);
// without a source and forced, all 0 but +10 / +11 = -2. LR, r31 and the
// 96-byte frame recorded (name unconfirmed).
H3_REPLACE_STORES(82266A50, player_traits_copy, {
    StoreOverlay memory(stores);
    uint32_t sp = ctx.r1.u32, frame = sp - 96, to = ctx.r3.u32, from = ctx.r4.u32;
    bool force = (ctx.r5.u32 & 0xFF) != 0;
    stores.Store64(sp - 16, ctx.r31.u64);
    memory.Store32(sp - 8, uint32_t(ctx.lr));
    memory.Store32(frame, sp);
    if (from != 0)
    {
        WeaponTraits(memory, to, from, force);
        SpawnTraits(memory, frame, 0x82266A80, to + 8, from + 8, force);
        ShieldTraits(memory, to + 16, from + 16, force);
        MovementTraits(memory, to + 20, from + 20, force);
        SensorTraits(memory, to + 24, from + 24, force);
        return to + 24;
    }
    for (uint32_t i = 0; i < 28 && force; i++)
        if (i == 8 || i == 24 || i == 26)
            memory.Store16(to + i++, 0);
        else
            memory.Store8(to + i, i == 10 || i == 11 ? 0xFE : 0);
    return to;
})
