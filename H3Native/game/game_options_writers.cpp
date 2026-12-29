// Settings of game variants (the rules of a multiplayer game), and a few small counters and flags of the engine.
//
// "Traits" are what a rule can change about a player: how strong the shield is, how fast one runs, which weapons one
// starts with. Every trait is a small number, where 0 means "unchanged". The copy functions check each number against
// the highest one that is allowed. `force` says that 0 and wrong numbers have to be written too (as 0), instead of
// leaving the old value alone.
// H3Native/README.md explains how to read these functions; names are guesses.

#include "cseries/ppc_float.h"
#include "game/countdown_bytes.h"
#include "game/game_state_layout.h"
#include "objects/call_helpers.h"
#include "replace.h"
#include "types/variables_levels.h"
#include "types/variables_matches.h"
#include "types/variables_program.h"

#include <bit>
#include <cmath>
#include <cstdint>
#include <initializer_list>

H3_GAME_FUNCTION(82265A98, vitality_traits_copy);
H3_GAME_FUNCTION(82265ED8, weapon_traits_copy);
H3_GAME_FUNCTION(82266410, weapon_traits_set_first_weapon);
H3_GAME_FUNCTION(822664D8, weapon_traits_set_second_weapon);
H3_GAME_FUNCTION(82266558, movement_traits_copy);
H3_GAME_FUNCTION(82266698, appearance_traits_copy);
H3_GAME_FUNCTION(82266828, sensor_traits_copy);

namespace
{
    using namespace h3::native;
    using namespace h3::native::objects::call_helpers;
    using objects::Load16;
    using objects::Load32;
    using objects::Load8;
    using objects::LoadS16;
    using objects::Single;
    using objects::TlsSlot;
    using objects::ShiftBit;
    namespace ppc = cseries::ppc;
    using namespace h3::native::vars;
    namespace tls = h3::native::game::tls;

    constexpr uint32_t kStackedEntries = 0x8275BFE0;  // the entries of a stack, 20 bytes each

    // One option copied when it is at most the limit (0 only with force); above it, 0 with force, else left alone.
    void CopyOption8(uint32_t to, uint32_t from, uint32_t limit, bool force)
    {
        // Too high: 0 with force, else nothing. In range: write it, but 0 ("unchanged") only with force
        uint8_t value = Load8(from);
        if (value > limit ? force : (value != 0 || force))
            Store8(to, value > limit ? 0 : value);
    }
    void CopyOption16(uint32_t to, uint32_t from, uint32_t limit, bool force)
    {
        // The same for a number of 16 bits
        uint16_t value = Load16(from);
        if (value > limit ? force : (value != 0 || force))
            Store16(to, value > limit ? 0 : value);
    }

    void CopyOptionS8(uint32_t to, uint32_t from, bool force)
    {
        // -3 and up are allowed; -2 means "unchanged" here (0xFE is -2 in 8 bits)
        int8_t option = int8_t(Load8(from));
        if (option >= -3 ? force || option != -2 : force)
            Store8(to, option >= -3 ? uint8_t(option) : 0xFE);
    }

    // The five groups of a player's settings, each with its own copy function. With "force" all are copied, or
    // else only those that are set
    void VitalityTraits(uint32_t to, uint32_t from, bool force)
    {
        // Which byte, and the highest number it can have: +0 how much damage they take, +1 how fast the shield comes back, +2 damage that they
        // do heals them, +4 how strong the shield is, +3 shots in the head do no more than others. The order is the original's
        const uint32_t options[][2] = { { 0, 12 }, { 1, 9 }, { 2, 5 }, { 4, 5 }, { 3, 2 } };
        for (const auto& option : options)
            CopyOption8(to + option[0], from + option[0], option[1], force);
        for (uint32_t i = 5; i < 8; i++)
            Store8(to + i, 0);
    }
    // How a player moves: +0 the speed, +1 how heavy they are, +2 which seats of vehicles they may take
    void MovementTraits(uint32_t to, uint32_t from, bool force)
    {
        CopyOption8(to + 0, from + 0, 10, force);
        CopyOption8(to + 1, from + 1, 5, force);
        CopyOption8(to + 2, from + 2, 3, force);
        Store8(to + 3, 0);
    }
    // How others see a player: +0 how invisible they are, +1 who sees the mark over their head, +2 which glow they have, +3 which color they get
    void AppearanceTraits(uint32_t to, uint32_t from, bool force)
    {
        const uint32_t limits[] = { 4, 3, 4, 13 };
        for (uint32_t i = 0; i < 4; i++)
            CopyOption8(to + i, from + i, limits[i], force);
    }
    // What a player sees on the motion sensor: +0 which things, +2 how far it reaches
    void SensorTraits(uint32_t to, uint32_t from, bool force)
    {
        CopyOption16(to + 0, from + 0, 4, force);
        CopyOption16(to + 2, from + 2, 7, force);
    }

    // An s8 team-like option: 0 and up, -1, -2 ("unchanged") and -3 are valid; -2 is only stored with force, which
    // also turns others into -2.
    void SetOptionS8(uint32_t to, uint32_t value, bool force)
    {
        int8_t option = int8_t(value);
        if (option >= -3)
        {
            if (force || option != -2)
                Store8(to, uint8_t(option));
        }
        else if (force)
            Store8(to, 0xFE);
    }
}

// Sets with which first weapon a player begins, in the rules for a player's weapons (a number from -3 up). See SetOptionS8 above.
//   In:  r3 traits; r4 the number; r5 1 to force it
//   Out: r3 as it came
// (name unconfirmed)
H3_REPLACE_INT(82266410, weapon_traits_set_first_weapon, {
    SetOptionS8(ctx.r3.u32 + 2, ctx.r4.u32, (ctx.r5.u32 & 0xFF) != 0);
    return ctx.r3.u32;
})

// The same for the second weapon.
//   In:  r3 traits; r4 the number; r5 1 to force it
//   Out: r3 as it came
// (name unconfirmed)
H3_REPLACE_INT(822664D8, weapon_traits_set_second_weapon, {
    SetOptionS8(ctx.r3.u32 + 3, ctx.r4.u32, (ctx.r5.u32 & 0xFF) != 0);
    return ctx.r3.u32;
})

// Copies the traits about moving (speed, weight, vehicles), and checks them.
//   In:  r3 to; r4 from; r5 1 to force them
//   Out: r3 as it came
// (name unconfirmed)
H3_REPLACE_INT(82266558, movement_traits_copy, {
    MovementTraits(ctx.r3.u32, ctx.r4.u32, (ctx.r5.u32 & 0xFF) != 0);
    return ctx.r3.u32;
})

// Copies the traits about how others see a player (invisible, mark, glow, color), and checks them.
//   In:  r3 to; r4 from; r5 1 to force them
//   Out: r3 as it came
// (name unconfirmed)
H3_REPLACE_INT(82266698, appearance_traits_copy, {
    AppearanceTraits(ctx.r3.u32, ctx.r4.u32, (ctx.r5.u32 & 0xFF) != 0);
    return ctx.r3.u32;
})

// Copies the traits about the motion sensor (the radar), and checks them.
//   In:  r3 to; r4 from; r5 1 to force them
//   Out: r3 as it came
// (name unconfirmed)
H3_REPLACE_INT(82266828, sensor_traits_copy, {
    SensorTraits(ctx.r3.u32, ctx.r4.u32, (ctx.r5.u32 & 0xFF) != 0);
    return ctx.r3.u32;
})

// Fills a player's traits with the normal rules of the game.
//   In:  r3 traits (28 bytes)
//   Out: r3 as it came
// (name unconfirmed)
H3_REPLACE_INT(822669C0, player_traits_set_defaults, {
    const uint32_t traits = ctx.r3.u32;
    // Eight bytes, a number of 16 bits, fourteen bytes and two more numbers, each the choice that means "100 percent", "off" or "as the map has
    // it" (see the groups above). 0xFF is -1: the weapon that the map gives
    const uint8_t first[] = { 4, 7, 1, 2, 2, 0, 0, 0 };
    for (uint32_t i = 0; i < 8; i++)
        Store8(traits + i, first[i]);
    Store16(traits + 8, 1);
    const uint8_t second[] = { 0xFF, 0xFF, 6, 2, 1, 1, 5, 3, 3, 0, 1, 2, 1, 1 };
    for (uint32_t i = 0; i < 14; i++)
        Store8(traits + 10 + i, second[i]);
    // Both of these are 16-bit numbers
    Store16(traits + 24, 3);
    Store16(traits + 26, 3);
    return traits;
})

// Copies a setting with five yes / no answers and one choice.
//   In:  r3 to; r4 from {+0 the answers, one bit each; +2 the choice, 0 to 2}
//   Out: r3 as it came
// (name unconfirmed)
H3_REPLACE_INT(82264418, option_flags_copy, {
    const uint32_t to = ctx.r3.u32, from = ctx.r4.u32;
    const uint16_t kind = Load16(from + 2);
    // A choice above 2 isn't allowed: leave the old one
    if (kind <= 2)
        Store16(to + 2, kind);
    // The original copies the bits one by one, and stores each time
    for (uint32_t bit = 1; bit <= 16; bit <<= 1)
    {
        const bool set = (Load16(from) & bit) != 0;
        const uint16_t flags = Load16(to);
        Store16(to, uint16_t(set ? flags | bit : flags & ~bit));
    }
    return to;
})

// Takes a place in a player's list of eight recent events (somebody shot them, for example).
//   In:  r3 player, or NONE; r4 kind of event
//   Out: r3 = the event's number, or -1 without a player or outside multiplayer
// (name unconfirmed)
H3_REPLACE_INT(82276BA8, player_event_slot_take, {
    // The original leaves two registers on the stack
    Store64(ctx.r1.u32 - 16, ctx.r30.u64);
    Store64(ctx.r1.u32 - 8, ctx.r31.u64);
    const uint32_t engine = TlsSlot(ctx, tls::kGameEngineGlobals);
    const int32_t kind = int32_t(Load32(engine + 0x13D4C));
    // Is there a multiplayer game going on?
    if (kind < 1 || kind > 10 || Load32(kGameEngines + uint32_t(kind) * 4) == 0 || ctx.r3.u32 == kNone)
        return kNone;
    const uint32_t player = TlsElement(ctx, tls::kPlayers, ctx.r3.u32, 880);
    const uint32_t time = TlsSlot(ctx, tls::kGameTimeGlobals), now = Load32(time + 12);
    // Events older than a minute can go (ticks per second times 60)
    int32_t limit = LoadS16(time + 4) * 60, oldest = 0;
    uint32_t chosen = 0;
    for (uint32_t i = 0; i < 8; i++)
    {
        const int32_t age = int32_t(now - Load32(player + 808 + i * 8 + 4));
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
    const uint32_t counter = engine + 65536 - 1628;
    const uint16_t number = Load16(counter);
    Store16(counter, uint16_t(number + 1));
    Store8(player + chosen * 8 + 810, uint8_t(ctx.r4.u32));
    Store32(player + chosen * 8 + 812, now);
    Store16(player + chosen * 8 + 808, number);
    return number;
})

// Counts a short timer down, and then shows the next thing that waits.
//   In:  r3 record {+20 what is shown, +21 ticks left, +22 what comes next}
//   Out: r3 as it came
// (name unconfirmed)
H3_REPLACE_INT(8212CD58, countdown_bytes_update, {
    ppc::FlushModeOff flushModeOff(ctx);
    const uint32_t record = ctx.r3.u32;
    const uint32_t left = Load8(record + 21);
    if (left == 0)
        return record;
    Store8(record + 21, left - 1);
    if (left != 1)
        return record;
    // It has run out: the next one is shown now
    const uint32_t next = Load8(record + 22);
    Store8(record + 20, next);
    if (next == 0)
    {
        Store8(record + 21, 0);
        return record;
    }
    // The countdown starts again with half a second, in ticks. Plus a half to round to the nearest
    const uint32_t rate = SignedShort(TlsSlot(ctx, tls::kGameTimeGlobals) + 4), scratch = ctx.r1.u32 - 16;
    Store8(record + 22, 0);
    Store64(scratch, int32_t(rate));
    const double half = Real(kHalf);
    const uint32_t ticks = ToWhole(Single(ToReal(rate) * half + half));
    Store32(scratch, ticks);
    Store8(record + 21, ticks);
    return record;
})

// Mixes two directions, and makes the result one long.
//   In:  r3 a; r4 b; f1 how much of b, 0 to 1; r6 where to put the result
//   Out: r3 as it came
// (name unconfirmed)
H3_REPLACE_INT(8219CC18, vector3d_blend_normalize, {
    ppc::FlushModeOff flushModeOff(ctx);
    const uint32_t a = ctx.r3.u32, b = ctx.r4.u32, out = ctx.r6.u32;
    const double t = ctx.f1.f64, one = Real(kOne), rest = Single(one - t);
    for (uint32_t i = 0; i < 12; i += 4)
    {
        // a * (1 - t) + b * t, for x, y and z
        double value = Single(Real(a + i) * rest + Single(Real(b + i) * t));
        StoreFloat(out + i, value);
    }
    const double x = Real(out + 0), y = Real(out + 4), z = Real(out + 8);
    // The length, squared
    double squared = Single(y * y);
    squared = Single(x * x + squared);
    squared = Single(z * z + squared);
    // A length of 0 can't be made 1
    if (squared == Real(kZero))
        return ctx.r3.u32;
    // Divide each number by the length
    const double scale = Single(one / Single(std::sqrt(squared)));
    const double values[] = { x, y, z };
    for (uint32_t i = 0; i < 3; i++)
    {
        double value = Single(values[i] * scale);
        StoreFloat(out + i * 4, value);
    }
    return ctx.r3.u32;
})

// Goes on to the next bit in a comparison of six sets of bits: which pieces of a level have to be loaded or
// dropped.
//   In:  r3 cursor {+0 word, +4 how many words, +8 bits left in the present one}; r4 the six sets; r5 where to put
//        it
//   Out: r3 = 1 and the bit's number, or 0 when there are no more
// (name unconfirmed)
H3_REPLACE_INT(82087F58, changed_bit_iterator_next, {
    const uint32_t sp = ctx.r1.u32, iterator = ctx.r3.u32, masks = ctx.r4.u32;
    // The original leaves its registers on the stack; so do we
    const PPCRegister* registers[] = { &ctx.r29, &ctx.r30, &ctx.r31 };
    for (uint32_t i = 0; i < 3; i++)
    {
        Store32(sp - 32 + i * 8, uint32_t(registers[i]->u64 >> 32));
        Store32(sp - 28 + i * 8, registers[i]->u32);
    }
    Store32(sp - 8, uint32_t(ctx.lr));
    uint32_t word = Load32(iterator), bits = Load32(iterator + 8);
    const int32_t words = int32_t(Load32(iterator + 4));
    // The present word is used up: look for the next one with bits in it
    if (bits == 0)
    {
        auto mask = [&](uint32_t offset) { return Load32(Load32(masks + offset) + word * 4); };
        while (bits == 0)
        {
            Store32(iterator, ++word);
            if (int32_t(word) >= words)
                break;
            // Put the six sets together. (`&` is "both", `|` is "either", `^` is "different", `~` is "not")
            const uint32_t a = mask(4), b = mask(12), e = mask(20), c = mask(28), d = mask(36), f = mask(44);
            const uint32_t outside = a & ~b, kept = ((c & b) | outside) & d;
            bits = ((kept & b) ^ f) | ((b & e) ^ f);
            bits |= ~(d | ~outside) | ~(d | ~e) | (kept ^ e);
            Store32(iterator + 8, bits);
        }
    }
    word = Load32(iterator);
    if (int32_t(word) >= int32_t(Load32(iterator + 4)))
        return 0;
    bits = Load32(iterator + 8);
    // `bits & (bits - 1)` drops the lowest bit that is on; `bits & -bits` keeps only that one
    Store32(iterator + 8, bits & (bits - 1));
    const uint32_t lowest = bits & (0u - bits);
    // Its number: 32 for each word before, and its place in the word
    Store32(ctx.r5.u32, word * 32 - uint32_t(std::countl_zero(lowest)) + 31);
    return 1;
})

// Takes the next entry of a small stack (20 bytes each).
//   In:  nothing
//   Out: r3 = the entry
// (name unconfirmed: what the stack is for isn't known)
H3_REPLACE_INT(821BA870, stacked_entry_push, {
    const uint32_t count = Load32(kStackedCount);
    Store32(kStackedCount, count + 1);
    return kStackedEntries + count * 20;
})

// Gives the last entry of that stack back.
//   In:  nothing
//   Out: r3 as it came
// (name unconfirmed)
H3_REPLACE_INT(821BA8B0, stacked_entry_pop, {
    Store32(kStackedCount, Load32(kStackedCount) - 1);
    return ctx.r3.u32;
})

// Counts how many things want the main loop to pause: one more, or one less.
//   In:  r3 1 for one more, 0 for one less
//   Out: r3 as it came
// (name unconfirmed)
H3_REPLACE_INT(821A9C08, main_suspend_count_change, {
    // Sometimes only the main thread (number 1) may do this
    if (Load32(kThreadsRun) != 0 && TlsSlot(ctx, tls::kThreadIndex) != 1)
        return ctx.r3.u32;
    const uint32_t count = Load32(kMainRequests + 120);
    Store32(kMainRequests + 120, (ctx.r3.u32 & 0xFF) != 0 ? count + 1 : count - 1);
    return ctx.r3.u32;
})

// Notes for the main loop that a piece of the level (BSP) has to be dropped, and no longer to be loaded.
//   In:  r3 which one
//   Out: r3 as it came
// (name unconfirmed)
H3_REPLACE_INT(821A9DA8, main_reason_bit_set, {
    // Only those in the mask at 0x828A1ED8 count
    uint32_t bit = ShiftBit(ctx.r3.u32) & Load32(kActiveCinematics);
    if (bit == 0)
        return ctx.r3.u32;
    bit = ShiftBit(ctx.r3.u32);
    const uint32_t set = Load32(kMainRequests + 108) | bit, waiting = Load32(kMainRequests + 112) & ~bit;
    Store32(kMainRequests + 108, set);
    Store32(kMainRequests + 112, waiting);
    // +82 says whether there is anything to do at all
    const bool any = Load32(kMainRequests + 100) != 0 || Load32(kMainRequests + 104) != 0 || set != 0 || waiting != 0;
    Store8(kMainRequests + 82, any ? 1 : 0);
    return ctx.r3.u32;
})

// Clears a slot of a session if it has a certain number in it. (A "nonce" is a number that is used only once, so that
// nobody can send an old message again.)
//   In:  r3 session; r4 which slot (16 bytes each); r5 address of the number (8 bytes)
//   Out: r3 as it came
// (name unconfirmed)
H3_REPLACE_INT(823CEF48, nonce_slot_clear_if_equal, {
    const uint32_t slot = ctx.r3.u32 + (ctx.r4.u32 << 4) + 0x70000 - 31944;
    // Compare it byte by byte
    for (uint32_t i = 0; i < 8; i++)
        if (Load8(ctx.r5.u32 + i) != Load8(slot + i))
            return ctx.r3.u32;
    for (uint32_t i = 0; i < 16; i += 4)
        Store32(slot + i, 0);
    // The original clears the last word twice
    Store32(slot + 12, 0);
    return ctx.r3.u32;
})

// Copies the traits about health and shield, and checks them.
//   In:  r3 to; r4 from; r5 1 to force them
//   Out: r3 as it came
// (name unconfirmed)
H3_REPLACE_INT(82265A98, vitality_traits_copy, {
    VitalityTraits(ctx.r3.u32, ctx.r4.u32, (ctx.r5.u32 & 0xFF) != 0);
    return ctx.r3.u32;
})

// Copies the traits about weapons (the damage they do, what one starts with, grenades), and checks them.
//   In:  r3 to; r4 from {+0 how many grenades, +2 and +3 the two weapons that they begin with, +4 how much damage they do, +5 used grenades
//          come back, +6 they never run out of ammunition, +7 they may pick up weapons}; r5 1 to force them
//   Out: r3 as it came
// (name unconfirmed)
H3_REPLACE_INT(82265ED8, weapon_traits_copy, {
    const uint32_t to = ctx.r3.u32, from = ctx.r4.u32, forced = ctx.r5.u32;
    GuestFrame frame(ctx, base, 16);
    const bool force = True(forced);
    // The number before "force" is the highest value that the option can have
    CopyOption8(to + 4, from + 4, 12, force);
    Call(ctx, base, weapon_traits_set_first_weapon, to, Load8(from + 2), forced);
    Call(ctx, base, weapon_traits_set_second_weapon, to, Load8(from + 3), forced);
    CopyOption16(to, from, 2, force);
    for (uint32_t offset : {6, 5, 7})
        CopyOption8(to + offset, from + offset, 2, force);
    return to;
})

// Copies all traits of a player, and checks them.
//   In:  r3 to; r4 from, or 0 to only clear them; r5 1 to force them
//   Out: r3 is a leftover
// (name unconfirmed)
H3_REPLACE_INT(82266A50, player_traits_copy, {
    const uint32_t to = ctx.r3.u32, from = ctx.r4.u32, forced = ctx.r5.u32;
    GuestFrame frame(ctx, base, 16);
    if (from != 0)
    {
        // The five groups, one after the other
        Call(ctx, base, vitality_traits_copy, to, from, forced);
        Call(ctx, base, weapon_traits_copy, to + 8, from + 8, forced);
        Call(ctx, base, movement_traits_copy, to + 16, from + 16, forced);
        Call(ctx, base, appearance_traits_copy, to + 20, from + 20, forced);
        return Call(ctx, base, sensor_traits_copy, to + 24, from + 24, forced);
    }
    // No source: "unchanged" everywhere, which is 0, or -2 (0xFE) for the two weapons that they begin with
    if (True(forced))
    {
        for (uint32_t i = 0; i < 28; i += 4)
            Store32(to + i, 0);
        Store16(to + 10, 0xFEFE);
    }
    return ctx.r3.u32;
})
