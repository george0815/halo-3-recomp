// Settings of game variants (the rules of a multiplayer game), and a few small counters and flags of the engine.
//
// "Traits" are what a rule can change about a player: how strong the shield is, how fast one runs, which weapons one
// starts with. Every trait is a small number, where 0 means "unchanged". The copy functions check each number against
// the highest one that is allowed. `force` says that 0 and wrong numbers have to be written too (as 0), instead of
// leaving the old value alone.
// H3Native/README.md explains how to read these functions; names are guesses.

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

    constexpr uint32_t kRealZero = 0x8202251C;  // 0.0
    constexpr uint32_t kRealOne = 0x820221FC;  // 1.0
    constexpr uint32_t kGameEngines = 0x827C5F00;  // the kinds of multiplayer games: for each, where its functions are
    constexpr uint32_t kStackedCount = 0x8275BFF4;  // how many are on that stack
    constexpr uint32_t kStackedEntries = 0x8275BFE0;  // the entries of a stack, 20 bytes each
    constexpr uint32_t kMainThreadOnly = 0x82949AF0;  // whether only the main thread may do this
    constexpr uint32_t kMainGlobals = 0x82948F78;  // the main loop: what was asked of it
    constexpr uint32_t kReasonMask = 0x828A1ED8;  // which reasons count: a bit for each

    // One option copied when it is at most the limit (0 only with force); above it, 0 with force, else left alone.
    void CopyOption8(StoreOverlay& memory, uint32_t to, uint32_t from, uint32_t limit, bool force)
    {
        // Too high: 0 with force, else nothing. In range: write it, but 0 ("unchanged") only with force
        uint8_t value = memory.Load8(from);
        if (value > limit ? force : (value != 0 || force))
            memory.Store8(to, value > limit ? 0 : value);
    }
    void CopyOption16(StoreOverlay& memory, uint32_t to, uint32_t from, uint32_t limit, bool force)
    {
        // The same for a number of 16 bits
        uint16_t value = memory.Load16(from);
        if (value > limit ? force : (value != 0 || force))
            memory.Store16(to, value > limit ? 0 : value);
    }

    void CopyOptionS8(StoreOverlay& memory, uint32_t to, uint32_t from, bool force)
    {
        // -3 and up are allowed; -2 means "unchanged" here (0xFE is -2 in 8 bits)
        int8_t option = int8_t(memory.Load8(from));
        if (option >= -3 ? force || option != -2 : force)
            memory.Store8(to, option >= -3 ? uint8_t(option) : 0xFE);
    }

    // The five groups of a player's settings, each with its own copy function. With "force" all are copied, or
    // else only those that are set
    void WeaponTraits(StoreOverlay& memory, uint32_t to, uint32_t from, bool force)
    {
        // Which byte, and the highest number it can have. The order is the original's
        const uint32_t options[][2] = { { 0, 12 }, { 1, 9 }, { 2, 5 }, { 4, 5 }, { 3, 2 } };
        for (const auto& option : options)
            CopyOption8(memory, to + option[0], from + option[0], option[1], force);
        for (uint32_t i = 5; i < 8; i++)
            memory.Store8(to + i, 0);
    }
    void SpawnTraits(StoreOverlay& memory, uint32_t sp, uint32_t lr, uint32_t to, uint32_t from, bool force)
    {
        // The original leaves these on the stack: where it returns to, and where the stack was
        memory.Store32(sp - 8, lr);
        memory.Store32(sp - 96, sp);
        // The number before "force" is the highest value that the option can have
        CopyOption8(memory, to + 4, from + 4, 12, force);
        CopyOptionS8(memory, to + 2, from + 2, force);
        CopyOptionS8(memory, to + 3, from + 3, force);
        CopyOption16(memory, to, from, 2, force);
        for (uint32_t offset : { 6u, 5u, 7u })
            CopyOption8(memory, to + offset, from + offset, 2, force);
    }
    // How much a player can take: shield and health
    void ShieldTraits(StoreOverlay& memory, uint32_t to, uint32_t from, bool force)
    {
        CopyOption8(memory, to + 0, from + 0, 10, force);
        CopyOption8(memory, to + 1, from + 1, 5, force);
        CopyOption8(memory, to + 2, from + 2, 3, force);
        memory.Store8(to + 3, 0);
    }
    // How a player moves: speed, how strongly they are pulled down, and whether they can use vehicles
    void MovementTraits(StoreOverlay& memory, uint32_t to, uint32_t from, bool force)
    {
        const uint32_t limits[] = { 4, 3, 4, 13 };
        for (uint32_t i = 0; i < 4; i++)
            CopyOption8(memory, to + i, from + i, limits[i], force);
    }
    // What a player sees on the motion tracker
    void SensorTraits(StoreOverlay& memory, uint32_t to, uint32_t from, bool force)
    {
        CopyOption16(memory, to + 0, from + 0, 4, force);
        CopyOption16(memory, to + 2, from + 2, 7, force);
    }

    // An s8 team-like option: 0 and up, -1, -2 ("unchanged") and -3 are valid; -2 is only stored with force, which
    // also turns others into -2.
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

// Sets with which first weapon a player begins, in the rules for a player's weapons (a number from -3 up). See SetOptionS8 above.
//   In:  r3 traits; r4 the number; r5 1 to force it
//   Out: r3 as it came
// (name unconfirmed)
H3_REPLACE_STORES(82266410, weapon_traits_set_first_weapon, {
    SetOptionS8(stores, ctx.r3.u32 + 2, ctx.r4.u32, (ctx.r5.u32 & 0xFF) != 0);
    return ctx.r3.u32;
})

// The same for the second weapon.
//   In:  r3 traits; r4 the number; r5 1 to force it
//   Out: r3 as it came
// (name unconfirmed)
H3_REPLACE_STORES(822664D8, weapon_traits_set_second_weapon, {
    SetOptionS8(stores, ctx.r3.u32 + 3, ctx.r4.u32, (ctx.r5.u32 & 0xFF) != 0);
    return ctx.r3.u32;
})

// Copies the traits about shields and health, and checks them.
//   In:  r3 to; r4 from; r5 1 to force them
//   Out: r3 as it came
// (name unconfirmed)
H3_REPLACE_STORES(82266558, shield_traits_copy, {
    StoreOverlay memory(stores);
    ShieldTraits(memory, ctx.r3.u32, ctx.r4.u32, (ctx.r5.u32 & 0xFF) != 0);
    return ctx.r3.u32;
})

// Copies the traits about moving (speed, jumping...), and checks them.
//   In:  r3 to; r4 from; r5 1 to force them
//   Out: r3 as it came
// (name unconfirmed)
H3_REPLACE_STORES(82266698, movement_traits_copy, {
    StoreOverlay memory(stores);
    MovementTraits(memory, ctx.r3.u32, ctx.r4.u32, (ctx.r5.u32 & 0xFF) != 0);
    return ctx.r3.u32;
})

// Copies the traits about the motion sensor (the radar), and checks them.
//   In:  r3 to; r4 from; r5 1 to force them
//   Out: r3 as it came
// (name unconfirmed)
H3_REPLACE_STORES(82266828, sensor_traits_copy, {
    StoreOverlay memory(stores);
    SensorTraits(memory, ctx.r3.u32, ctx.r4.u32, (ctx.r5.u32 & 0xFF) != 0);
    return ctx.r3.u32;
})

// Fills a player's traits with the normal rules of the game.
//   In:  r3 traits (28 bytes)
//   Out: r3 as it came
// (name unconfirmed)
H3_REPLACE_STORES(822669C0, player_traits_set_defaults, {
    uint32_t traits = ctx.r3.u32;
    // Eight bytes, a number of 16 bits, fourteen bytes and two more numbers. 0xFF is -1
    const uint8_t first[] = { 4, 7, 1, 2, 2, 0, 0, 0 };
    for (uint32_t i = 0; i < 8; i++)
        stores.Store8(traits + i, first[i]);
    stores.Store16(traits + 8, 1);
    const uint8_t second[] = { 0xFF, 0xFF, 6, 2, 1, 1, 5, 3, 3, 0, 1, 2, 1, 1 };
    for (uint32_t i = 0; i < 14; i++)
        stores.Store8(traits + 10 + i, second[i]);
    // Both of these are 16-bit numbers
    stores.Store16(traits + 24, 3);
    stores.Store16(traits + 26, 3);
    return traits;
})

// Copies a setting with five yes / no answers and one choice.
//   In:  r3 to; r4 from {+0 the answers, one bit each; +2 the choice, 0 to 2}
//   Out: r3 as it came
// (name unconfirmed)
H3_REPLACE_STORES(82264418, option_flags_copy, {
    StoreOverlay memory(stores);
    uint32_t to = ctx.r3.u32, from = ctx.r4.u32;
    uint16_t kind = memory.Load16(from + 2);
    // A choice above 2 isn't allowed: leave the old one
    if (kind <= 2)
        memory.Store16(to + 2, kind);
    // The original copies the bits one by one, and stores each time
    for (uint32_t bit = 1; bit <= 16; bit <<= 1)
    {
        bool set = (memory.Load16(from) & bit) != 0;
        uint16_t flags = memory.Load16(to);
        memory.Store16(to, uint16_t(set ? flags | bit : flags & ~bit));
    }
    return to;
})

// Takes a place in a player's list of eight recent events (somebody shot them, for example).
//   In:  r3 player, or NONE; r4 kind of event
//   Out: r3 = the event's number, or -1 without a player or outside multiplayer
// (name unconfirmed)
H3_REPLACE_STORES(82276BA8, player_event_slot_take, {
    // The original leaves two registers on the stack
    stores.Store64(ctx.r1.u32 - 16, ctx.r30.u64);
    stores.Store64(ctx.r1.u32 - 8, ctx.r31.u64);
    uint32_t engine = objects::TlsSlot(ctx, tls::kGameEngineGlobals);
    int32_t kind = int32_t(Load32(engine + 0x13D4C));
    // Is there a multiplayer game going on?
    if (kind < 1 || kind > 10 || Load32(kGameEngines + uint32_t(kind) * 4) == 0 || ctx.r3.u32 == kNone)
        return kNone;
    uint32_t player = Load32(objects::TlsSlot(ctx, tls::kPlayers) + kDataOffset) + (ctx.r3.u32 & 0xFFFF) * 880;
    uint32_t time = objects::TlsSlot(ctx, tls::kGameTimeGlobals), now = Load32(time + 12);
    // Events older than a minute can go (ticks per second times 60)
    int32_t limit = LoadS16(time + 4) * 60, oldest = 0;
    uint32_t chosen = 0;
    for (uint32_t i = 0; i < 8; i++)
    {
        int32_t age = int32_t(now - Load32(player + 808 + i * 8 + 4));
        // This place is free, or its event is too old
        if (Load16(player + 808 + i * 8) == 0xFFFF || age > limit)
        {
            chosen = i;
            break;
        }
        // Remember the oldest, for the case that there is no better one
        if (age > oldest)
        {
            chosen = i;
            oldest = age;
        }
    }
    // Every event gets a number of its own
    uint32_t counter = engine + 65536 - 1628;
    uint16_t number = Load16(counter);
    stores.Store16(counter, uint16_t(number + 1));
    stores.Store8(player + chosen * 8 + 810, uint8_t(ctx.r4.u32));
    stores.Store32(player + chosen * 8 + 812, now);
    stores.Store16(player + chosen * 8 + 808, number);
    return number;
})

// Counts a short timer down, and then shows the next thing that waits. See CountdownBytesUpdate in game_time.
//   In:  r3 record {+20 what is shown, +21 ticks left, +22 what comes next}
//   Out: r3 as it came
// (name unconfirmed)
H3_REPLACE_STORES(8212CD58, countdown_bytes_update, {
    StoreOverlay memory(stores);
    if (!h3::native::game::CountdownBytesUpdate(memory, ctx, ctx.r1.u32, ctx.r3.u32))
        return std::nullopt;
    return ctx.r3.u32;
})

// Mixes two directions, and makes the result one long.
//   In:  r3 a; r4 b; f1 how much of b, 0 to 1; r6 where to put the result
//   Out: r3 as it came
// (name unconfirmed)
H3_REPLACE_STORES(8219CC18, vector3d_blend_normalize, {
    // This version only knows the maths with very small numbers kept: let the original function handle the other
    // case
    if (ppc::FlushModeOn())
        return std::nullopt;
    StoreOverlay memory(stores);
    auto real = [&](uint32_t address) { return double(memory.LoadFloat(address)); };
    uint32_t a = ctx.r3.u32, b = ctx.r4.u32, out = ctx.r6.u32;
    double t = ctx.f1.f64, one = real(kRealOne), rest = Single(one - t);
    for (uint32_t i = 0; i < 12; i += 4)
    {
        // a * (1 - t) + b * t, for x, y and z
        double value = Single(real(a + i) * rest + Single(real(b + i) * t));
        if (std::isnan(value))
            return std::nullopt;
        memory.Store32(out + i, SingleBits(value));
    }
    double x = real(out + 0), y = real(out + 4), z = real(out + 8);
    // The length, squared
    double squared = Single(y * y);
    squared = Single(x * x + squared);
    squared = Single(z * z + squared);
    // A length of 0 can't be made 1
    if (squared == real(kRealZero))
        return ctx.r3.u32;
    // Divide each number by the length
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

// Goes on to the next bit in a comparison of six sets of bits: which pieces of a level have to be loaded or
// dropped.
//   In:  r3 cursor {+0 word, +4 how many words, +8 bits left in the present one}; r4 the six sets; r5 where to put
//        it
//   Out: r3 = 1 and the bit's number, or 0 when there are no more
// (name unconfirmed)
H3_REPLACE_STORES(82087F58, changed_bit_iterator_next, {
    StoreOverlay memory(stores);
    uint32_t sp = ctx.r1.u32, iterator = ctx.r3.u32, masks = ctx.r4.u32;
    // The original leaves its registers on the stack; so do we
    const PPCRegister* registers[] = { &ctx.r29, &ctx.r30, &ctx.r31 };
    for (uint32_t i = 0; i < 3; i++)
    {
        memory.Store32(sp - 32 + i * 8, uint32_t(registers[i]->u64 >> 32));
        memory.Store32(sp - 28 + i * 8, registers[i]->u32);
    }
    memory.Store32(sp - 8, uint32_t(ctx.lr));
    uint32_t word = memory.Load32(iterator), bits = memory.Load32(iterator + 8);
    int32_t words = int32_t(memory.Load32(iterator + 4));
    // The present word is used up: look for the next one with bits in it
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
            // Put the six sets together. (`&` is "both", `|` is "either", `^` is "different", `~` is "not")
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
    // `bits & (bits - 1)` drops the lowest bit that is on; `bits & -bits` keeps only that one
    memory.Store32(iterator + 8, bits & (bits - 1));
    uint32_t lowest = bits & (0u - bits);
    // Its number: 32 for each word before, and its place in the word
    memory.Store32(ctx.r5.u32, word * 32 - uint32_t(std::countl_zero(lowest)) + 31);
    return 1;
})

// Takes the next entry of a small stack (20 bytes each).
//   In:  nothing
//   Out: r3 = the entry
// (name unconfirmed: what the stack is for isn't known)
H3_REPLACE_STORES(821BA870, stacked_entry_push, {
    uint32_t count = Load32(kStackedCount);
    stores.Store32(kStackedCount, count + 1);
    return kStackedEntries + count * 20;
})

// Gives the last entry of that stack back.
//   In:  nothing
//   Out: r3 as it came
// (name unconfirmed)
H3_REPLACE_STORES(821BA8B0, stacked_entry_pop, {
    stores.Store32(kStackedCount, Load32(kStackedCount) - 1);
    return ctx.r3.u32;
})

// Counts how many things want the main loop to pause: one more, or one less.
//   In:  r3 1 for one more, 0 for one less
//   Out: r3 as it came
// (name unconfirmed)
H3_REPLACE_STORES(821A9C08, main_suspend_count_change, {
    // Sometimes only the main thread (number 1) may do this
    if (Load32(kMainThreadOnly) != 0 && objects::TlsSlot(ctx, tls::kThreadIndex) != 1)
        return ctx.r3.u32;
    uint32_t count = Load32(kMainGlobals + 120);
    stores.Store32(kMainGlobals + 120, (ctx.r3.u32 & 0xFF) != 0 ? count + 1 : count - 1);
    return ctx.r3.u32;
})

// Notes for the main loop that a piece of the level (BSP) has to be dropped, and no longer to be loaded.
//   In:  r3 which one
//   Out: r3 as it came
// (name unconfirmed)
H3_REPLACE_STORES(821A9DA8, main_reason_bit_set, {
    // Only those in the mask at 0x828A1ED8 count
    uint32_t bit = objects::ShiftBit(ctx.r3.u32) & Load32(kReasonMask);
    if (bit == 0)
        return ctx.r3.u32;
    bit = objects::ShiftBit(ctx.r3.u32);
    uint32_t set = Load32(kMainGlobals + 108) | bit, waiting = Load32(kMainGlobals + 112) & ~bit;
    stores.Store32(kMainGlobals + 108, set);
    stores.Store32(kMainGlobals + 112, waiting);
    // +82 says whether there is anything to do at all
    bool any = Load32(kMainGlobals + 100) != 0 || Load32(kMainGlobals + 104) != 0 || set != 0 || waiting != 0;
    stores.Store8(kMainGlobals + 82, any ? 1 : 0);
    return ctx.r3.u32;
})

// Clears a slot of a session if it has a certain number in it. (A "nonce" is a number that is used only once, so that
// nobody can send an old message again.)
//   In:  r3 session; r4 which slot (16 bytes each); r5 address of the number (8 bytes)
//   Out: r3 as it came
// (name unconfirmed)
H3_REPLACE_STORES(823CEF48, nonce_slot_clear_if_equal, {
    uint32_t slot = ctx.r3.u32 + (ctx.r4.u32 << 4) + 0x70000 - 31944;
    // Compare it byte by byte
    for (uint32_t i = 0; i < 8; i++)
        if (Load8(ctx.r5.u32 + i) != Load8(slot + i))
            return ctx.r3.u32;
    for (uint32_t i = 0; i < 16; i += 4)
        stores.Store32(slot + i, 0);
    // The original clears the last word twice
    stores.Store32(slot + 12, 0);
    return ctx.r3.u32;
})

// Copies the traits about weapons and damage, and checks them.
//   In:  r3 to; r4 from; r5 1 to force them
//   Out: r3 as it came
// (name unconfirmed)
H3_REPLACE_STORES(82265A98, weapon_traits_copy, {
    StoreOverlay memory(stores);
    WeaponTraits(memory, ctx.r3.u32, ctx.r4.u32, (ctx.r5.u32 & 0xFF) != 0);
    return ctx.r3.u32;
})

// Copies the traits about what one starts with (weapons, grenades), and checks them.
//   In:  r3 to; r4 from; r5 1 to force them
//   Out: r3 as it came
// (name unconfirmed)
H3_REPLACE_STORES(82265ED8, spawn_traits_copy, {
    StoreOverlay memory(stores);
    SpawnTraits(memory, ctx.r1.u32, uint32_t(ctx.lr), ctx.r3.u32, ctx.r4.u32, (ctx.r5.u32 & 0xFF) != 0);
    return ctx.r3.u32;
})

// Copies all traits of a player, and checks them.
//   In:  r3 to; r4 from, or 0 to only clear them; r5 1 to force them
//   Out: r3 = the last group's address, or as it came without a source
// (name unconfirmed)
H3_REPLACE_STORES(82266A50, player_traits_copy, {
    StoreOverlay memory(stores);
    uint32_t sp = ctx.r1.u32, frame = sp - 96, to = ctx.r3.u32, from = ctx.r4.u32;
    bool force = (ctx.r5.u32 & 0xFF) != 0;
    // The original leaves these on the stack: a register it needs, where it returns to, and where the stack was
    stores.Store64(sp - 16, ctx.r31.u64);
    memory.Store32(sp - 8, uint32_t(ctx.lr));
    memory.Store32(frame, sp);
    // The five groups, one after the other
    if (from != 0)
    {
        WeaponTraits(memory, to, from, force);
        SpawnTraits(memory, frame, 0x82266A80, to + 8, from + 8, force);
        ShieldTraits(memory, to + 16, from + 16, force);
        MovementTraits(memory, to + 20, from + 20, force);
        SensorTraits(memory, to + 24, from + 24, force);
        return to + 24;
    }
    // No source: "unchanged" everywhere, which is 0, or -2 (0xFE) for two of them. Three are numbers of 16 bits
    for (uint32_t i = 0; i < 28 && force; i++)
        if (i == 8 || i == 24 || i == 26)
            memory.Store16(to + i++, 0);
        else
            memory.Store8(to + i, i == 10 || i == 11 ? 0xFE : 0);
    return to;
})
