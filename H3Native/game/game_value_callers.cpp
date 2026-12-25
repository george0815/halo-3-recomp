// Effects on a player's screen (a flash, a fade, wrong colors), and a check for damage that depends on the difficulty.
//
// Effects come and go along a curve: slowly at first and then faster, for example. The curves are tables with 1024 values
// of 0 to 255; the number of a curve is called "transition function" here.
//
// These versions keep what they want to change in "stores", and it is written at the end.
// H3Native/README.md explains how to read these functions; names are guesses.

#include "cseries/data_array.h"
#include "cseries/ppc_float.h"
#include "cseries/store_overlay.h"
#include "objects/object_reads.h"
#include "replace.h"

#include <cmath>
#include <cstdint>
#include <optional>

namespace
{
    namespace objects = h3::native::objects;
    namespace cseries = h3::native::cseries;
    namespace ppc = h3::native::cseries::ppc;
    using h3::native::cseries::StoreOverlay;
    using objects::Single;
    using objects::SingleBits;

    constexpr uint32_t kRealZero = 0x8202251C;  // 0.0
    constexpr uint32_t kRealOne = 0x820221FC;  // 1.0
    constexpr uint32_t kRealHalf = 0x82022DC0;  // 0.5
    constexpr uint32_t kRealTenth = 0x82022DBC;  // 0.1
    constexpr uint32_t kReal1023 = 0x82000A9C;  // 1023.0
    constexpr uint32_t kRealInverse65535 = 0x82000B34;  // 1 / 65535
    constexpr uint32_t kRealOver255 = 0x82039294;  // 1 / 255
    constexpr uint32_t kTransitionTables = 0x827490B8;  // tables of ways to go from 0 to 1, 1024 bytes for each
    constexpr uint32_t kGameGlobals = 0x827CF604;  // the game's globals: values that count for the whole game
    constexpr uint32_t kTagTable = 0x827CFF0C;  // the tag table: 8 bytes for each definition, +4 where it is

    constexpr uint32_t kTlsGlobals128 = 128;  // +16 a mode word, s16 +332 the difficulty
    constexpr uint32_t kTlsObjects = 168;     // 16-byte object headers (+12 data)
    constexpr uint32_t kTlsEntries204 = 204;  // 164-byte entries (a plain array)
    constexpr uint32_t kTlsSeed = 700;        // a random seed word

    double Real(const StoreOverlay& memory, uint32_t address) { return double(memory.LoadFloat(address)); }

    uint32_t Tag(const StoreOverlay& memory, uint32_t datum)
    {
        // The table has 8 bytes for each tag; its address is at +4
        return memory.Load32(memory.Load32(kTagTable) + ((datum << 3) & 0x7FFF8) + 4);
    }

    // Goes from 0 to 1 in the way of a table (evenly, slowly first, slowly at last...). Without a table:
    // evenly. The table has 1024 bytes; between two of them it takes a part of each. (The code of
    // transition_function_evaluate.) The original leaves some numbers on the stack on the way; so do we
    double TransitionEvaluate(StoreOverlay& memory, uint32_t sp, uint32_t function, double t)
    {
        double zero = double(objects::LoadFloat(kRealZero)), one = double(objects::LoadFloat(kRealOne));
        // Keep it between 0 and 1
        if (t < zero)
            t = zero;
        else if (t > one)
            t = one;
        int32_t index16 = int16_t(uint16_t(function));
        // Curve 0 is a straight line: nothing to look up
        if (index16 == 0)
            return t;
        auto tableReal = [&](uint32_t byte) {
            return Single(Single(double(byte)) * double(objects::LoadFloat(kRealOver255)));
        };
        uint32_t table = (uint32_t(index16) << 10) + kTransitionTables;
        // Where in the table? Between two values it takes a bit of both
        double scaled = Single(t * double(objects::LoadFloat(kReal1023)));
        double biased = Single(Single(scaled - double(objects::LoadFloat(kRealTenth))) + double(objects::LoadFloat(kRealHalf)));
        // The original leaves its numbers on the stack; so do we
        memory.Store32(sp - 16, uint32_t(ppc::Fctiwz(biased)));
        double fraction = Single(scaled - double(ppc::Fctidz(scaled)));
        int32_t index = int16_t(memory.Load16(sp - 14));
        double value;
        // The last one has no next one
        if (index == 1023)
        {
            uint32_t byte = memory.Load8(table + 1023);
            cseries::StoreRegister(memory, sp - 16, byte);
            value = tableReal(byte);
        }
        else
        {
            // Take the two entries around the place we want, and mix them: the closer one counts for more
            uint32_t at = uint32_t(index) + table;
            uint32_t a = memory.Load8(at), b = memory.Load8(at + 1);
            double rest = Single(one - fraction);
            cseries::StoreRegister(memory, sp - 16, a);
            cseries::StoreRegister(memory, sp - 8, b);
            value = Single(tableReal(a) * rest + Single(tableReal(b) * fraction));
        }
        // Never less than 0 and never more than 1
        if (!(value > zero))
            return zero;
        if (!(value < one))
            return one;
        return value;
    }
}

// Gives how much stronger the motion blur of a player's picture is just now (when hurt, for example): for its limits, its
// amounts, and its middle.
//   In:  r3 which player, or NONE; r4 where to put them
//   Out: r3 is what the original leaves there
// (name unconfirmed)
H3_REPLACE_STORES(8223EA30, player_motion_blur_scales_get, {
    if (ppc::FlushModeOn())
        return std::nullopt;
    uint32_t index = ctx.r3.u32, out = ctx.r4.u32, sp = ctx.r1.u32, frame = sp - 96;
    StoreOverlay memory(stores);
    // What the original function leaves on the stack
    memory.Store32(sp - 8, uint32_t(ctx.lr));
    memory.Store32(frame, sp);
    uint32_t oneBits = objects::FloatRegisterBits(objects::Load32(kRealOne));
    double one = double(objects::LoadFloat(kRealOne)), zero = double(objects::LoadFloat(kRealZero));
    // Unless there is an effect: as they are
    memory.Store32(out + 0, oneBits);
    memory.Store32(out + 4, oneBits);
    memory.Store32(out + 8, oneBits);
    if (index == 0xFFFFFFFF)
        return index;
    uint32_t entry = index * 164 + objects::TlsSlot(ctx, kTlsEntries204) + 52;
    int32_t count = int16_t(memory.Load16(entry + 130));
    // It is over
    if (count <= 0 && (memory.Load8(entry + 140) & 2) == 0)
        return index;
    // How strong is it still? The time that is left, divided by how long it takes, along its curve
    double f = one;
    uint32_t result = index;
    double duration = Real(memory, entry + 56);
    // 0 seconds: then it doesn't fade at all
    if (duration > zero)
    {
        result = memory.Load16(entry + 62);
        cseries::StoreRegister(memory, frame + 80, uint64_t(int64_t(count)));
        double t = Single(Single(double(count)) / duration);
        if (std::isnan(t))
            return std::nullopt;
        f = TransitionEvaluate(memory, frame, result, t);
    }
    // The order is that of the original: it reads the next number before it stores the last one
    const uint32_t from[3] = { 68, 64, 72 };
    double next = Real(memory, entry + from[0]);
    for (uint32_t i = 0; i < 3; i++)
    {
        // From "as it is" towards the effect's color, but not below 0
        double value = Single(next * f + one);
        if (std::isnan(value))
            return std::nullopt;
        if (value < zero)
            value = zero;
        if (i < 2)
            next = Real(memory, entry + from[i + 1]);
        memory.Store32(out + 4 * i, SingleBits(value));
    }
    return result;
})

// Whether a shot into the head kills at once. For some kinds of character that depends on luck and on the
// difficulty.
//   In:  r3 who is hit; r4 damage {+0 definition, +4 flags, +12 who did it}; r5 flag: the shot hit the head
//   Out: r3 = 1 or 0; the flag is changed, too
// (name unconfirmed)
H3_REPLACE_STORES(82337DF0, object_definition_flag_roll, {
    if (ppc::FlushModeOn())
        return std::nullopt;
    uint32_t object = ctx.r3.u32, record = ctx.r4.u32, flag = ctx.r5.u32, sp = ctx.r1.u32, frame = sp - 128;
    StoreOverlay memory(stores);
    // What the original function leaves on the stack
    cseries::StoreRegister(memory, sp - 32, ctx.r29.u64);
    cseries::StoreRegister(memory, sp - 24, ctx.r30.u64);
    cseries::StoreRegister(memory, sp - 16, ctx.r31.u64);
    memory.Store32(sp - 8, uint32_t(ctx.lr));
    memory.Store32(frame, sp);
    uint32_t definition = Tag(memory, memory.Load32(record + 0));
    uint32_t data = memory.Load32(memory.Load32(objects::TlsSlot(ctx, kTlsObjects) + 68) + ((object << 4) & 0x000FFFF0) + 12);
    if (memory.Load8(flag) == 0)
        return 0u;
    // Does this kind of damage do such a thing at all?
    uint32_t bits = memory.Load32(definition + 20);
    if ((bits & 0x1000) == 0)
        return 0u;
    memory.Store8(flag, 0);
    // One bit for each type of object: it has to be a creature
    int32_t shift = int8_t(memory.Load8(data + 154));
    if ((objects::ShiftBit(uint32_t(shift)) & 0x800) == 0)
        return 0u;
    uint32_t objectDefinition = Tag(memory, memory.Load32(data + 0));
    if (((memory.Load32(objectDefinition + 248) >> 1) & 1) == 0)
        return 0u;
    // Not when one hits oneself
    if (object == memory.Load32(record + 12))
        return 0u;
    uint32_t globals128 = objects::TlsSlot(ctx, kTlsGlobals128);
    // Outside the campaign it counts as normal
    int32_t difficulty = memory.Load32(globals128 + 16) == 1 ? int16_t(memory.Load16(globals128 + 332)) : 1;
    // game_difficulty_get_real_value(8, difficulty) as the original reads.
    double value = double(objects::LoadFloat(kRealOne));
    uint32_t globals = memory.Load32(kGameGlobals);
    if (globals != 0 && memory.Load32(globals + 272) != 0 && memory.Load32(globals + 276) != 0)
    {
        // Each number is there four times, once for each difficulty
        int32_t level = int16_t(uint16_t(difficulty));
        level = level <= 0 ? 0 : level >= 3 ? 3 : level;
        value = Real(memory, memory.Load32(globals + 276) + uint32_t(8 * 4 + level) * 4);
    }
    // Yes, as long as nothing below says no
    memory.Store8(flag, 1);
    if ((bits & 0x400) != 0 && (memory.Load32(record + 4) & 0x40) != 0)
        memory.Store8(flag, 0);
    // Something can be found by chance: half of the number is how likely "no" is
    if (value > double(objects::LoadFloat(kRealZero)))
    {
        double chance = Single(value * double(objects::LoadFloat(kRealHalf)));
        if (std::isnan(chance))
            return std::nullopt;
        // The game's random step. The upper half is the number, 0 to 65535; make it 0 to 1
        uint32_t seedAt = objects::TlsSlot(ctx, kTlsSeed);
        uint32_t seed = memory.Load32(seedAt) * 0x19660D + 0x3C6EF35F;
        memory.Store32(seedAt, seed);
        uint32_t random = seed >> 16;
        cseries::StoreRegister(memory, frame + 80, random);
        double r = Single(Single(double(random)) * double(objects::LoadFloat(kRealInverse65535)));
        // The number was low enough: no
        if (r < chance)
            memory.Store8(flag, 0);
    }
    return memory.Load8(flag) != 0 ? 1u : 0u;
})

// Notes while a page or scene of the menus is worked out that a node belongs to another owner than the last one.
//   In:  r3 state {+4 and +8 flags, +12 owner}; r5 node {+0 what, +12 parent}
//   Out: r3 = owner, NONE when there is none
// (name unconfirmed: this may be from a library the game uses)
H3_REPLACE_STORES(821BE2B8, property_owner_flag_mismatch, {
    constexpr uint32_t kMaxChain = 4096;
    constexpr int32_t kMaxEntries = 1 << 20;
    uint32_t state = ctx.r3.u32, node = ctx.r5.u32, sp = ctx.r1.u32;
    StoreOverlay memory(stores);
    memory.Store32(sp - 8, uint32_t(ctx.lr));
    memory.Store32(sp - 96, sp);
    // Go up to the outermost one
    uint32_t root = node;
    for (uint32_t steps = 0; memory.Load32(root + 12) != 0; steps++)
    {
        if (steps > kMaxChain)
            return std::nullopt;
        root = memory.Load32(root + 12);
    }
    // Only one kind has an owner. How far away from it the owner begins is a number in it (+16)
    if (memory.Load8(root + 24) != 1)
        return state;
    uint32_t owner = root + uint32_t(int32_t(int8_t(memory.Load8(root + 16))));
    if (owner == 0)
        return 0u;
    // havok_body_get_object(owner).
    int32_t count = int32_t(memory.Load32(owner + 80));
    if (count >= kMaxEntries)
        return std::nullopt;
    uint32_t list = memory.Load32(owner + 76), value = 0;
    // The owner has a list of properties; look for the one with the number 0x2001
    for (int32_t i = 0; i < count; i++)
        if (memory.Load32(list + uint32_t(i) * 16) == 0x2001)
        {
            value = memory.Load32(list + uint32_t(i) * 16 + 12);
            break;
        }
    uint32_t result = value != 0 ? value : 0xFFFFFFFFu;
    uint32_t record = memory.Load32(node + 0);
    // Some kinds of node don't count
    bool skip = false;
    if (memory.Load32(record + 12) != 30)
    {
        uint32_t word = memory.Load32(record + 8);
        if (word != 0 && word > 16)
            skip = int8_t(memory.Load8(word + 30)) != -1;
    }
    if (skip)
        return result;
    // Has the chosen node changed? Then tell the others with the two flags
    uint32_t current = memory.Load32(state + 12);
    if (current != 0xFFFFFFFF && current == result)
        return result;
    memory.Store8(state + 4, 1);
    memory.Store8(state + 8, 1);
    return result;
})

// Gives how far a player's screen is faded to a color: when dying, or between two scenes.
//   In:  r3 which player, or NONE; r4 where to put it {kind, strength, how much of the color, color}
//   Out: r3 is what the original leaves there
// (name unconfirmed)
H3_REPLACE_STORES(82179248, player_effects_fade_get, {
    constexpr uint32_t kTlsGameTime = 188;
    constexpr uint32_t kFadeDefaults = 0x827EA8D4;  // the usual color and strength, when nothing fades
    if (ppc::FlushModeOn())
        return std::nullopt;
    uint32_t index = ctx.r3.u32, out = ctx.r4.u32, sp = ctx.r1.u32, frame = sp - 112;
    StoreOverlay memory(stores);
    // What the original function leaves on the stack
    memory.Store32(sp - 8, uint32_t(ctx.lr));
    memory.Store32(frame, sp);
    uint32_t tls = memory.Load32(ctx.r13.u32);
    // Is there a fade for all players? Scripts make those
    uint32_t globals = memory.Load32(tls + kTlsEntries204);
    // 0 and 1 are read from the game's own memory, as the original does
    uint32_t zeroBits = objects::FloatRegisterBits(objects::Load32(kRealZero));
    uint32_t oneBits = objects::FloatRegisterBits(objects::Load32(kRealOne));
    double zero = double(objects::LoadFloat(kRealZero)), one = double(objects::LoadFloat(kRealOne));
    // No fade, unless one is found below
    memory.Store32(out + 4, zeroBits);
    // How many ticks the fade takes: -1 means there is none, 0 that it happens at once
    int32_t global = int16_t(memory.Load16(globals + 4));
    uint32_t result = index;
    double value;
    if (global != -1)
    {
        // Full strength, and the usual colour
        memory.Store32(out + 8, oneBits);
        uint32_t a = memory.Load32(kFadeDefaults + 0), b = memory.Load32(kFadeDefaults + 4), c = memory.Load32(kFadeDefaults + 8);
        result = b;
        memory.Store32(out + 0, 2);
        memory.Store32(out + 12, a);
        memory.Store32(out + 16, b);
        memory.Store32(out + 20, c);
        // The strength: all of it, or less while it comes or goes
        double f = one;
        if (global > 0)
        {
            // How far is it? The ticks since it began, divided by how many it takes
            int64_t elapsed = int32_t(memory.Load32(memory.Load32(tls + kTlsGameTime) + 12) - memory.Load32(globals + 0));
            cseries::StoreRegister(memory, frame + 80, uint64_t(int64_t(global)));
            cseries::StoreRegister(memory, frame + 88, uint64_t(elapsed));
            double ratio = Single(Single(double(elapsed)) / Single(double(global)));
            // Keep it between 0 and 1
            double t = zero;
            if (ratio > zero && ratio >= one)
                t = one;
            else if (ratio > zero)
                t = ratio;
            result = 5;
            f = TransitionEvaluate(memory, frame, 5, t);
        }
        memory.Store32(out + 4, SingleBits(f));
        // It goes the other way: from the color back to the game
        if (memory.Load8(globals + 6) == 0)
            memory.Store32(out + 4, SingleBits(Single(one - f)));
        value = Real(memory, out + 4);
    }
    else
    {
        if (index == 0xFFFFFFFF)
            return index;
        // Else one's own: how much time is left, divided by how long it takes. Each player has 164 bytes, with room for
        // one fade
        uint32_t entry = index * 164 + globals + 52;
        uint32_t record = entry + 24;
        // How many ticks are left? Nothing is left and it isn't meant to stay: there is no fade
        int32_t count = int16_t(memory.Load16(entry + 128));
        if (count <= 0 && (memory.Load8(entry + 140) & 1) == 0)
            return index;
        // Its kind, colour and strength go into the answer
        double duration = Real(memory, record + 4);
        uint32_t w20 = memory.Load32(record + 20), w24 = memory.Load32(record + 24), w16 = memory.Load32(record + 16),
                 w28 = memory.Load32(record + 28);
        memory.Store32(out + 0, uint32_t(int32_t(int16_t(memory.Load16(record + 0)))));
        memory.Store32(out + 12, w20);
        memory.Store32(out + 16, w24);
        memory.Store32(out + 8, w16);
        memory.Store32(out + 20, w28);
        result = w24;
        // It has a duration, so the strength changes with time: a curve (one of a few kinds) gives a number from 0 to
        // 1 for how much time is left
        if (duration > zero)
        {
            result = memory.Load16(record + 8);
            cseries::StoreRegister(memory, frame + 88, uint64_t(int64_t(count)));
            double t = Single(Single(double(count)) / duration);
            if (std::isnan(t))
                return std::nullopt;
            double f = TransitionEvaluate(memory, frame, result, t);
            value = Single(f * Real(memory, record + 12));
            if (std::isnan(value))
                return std::nullopt;  // "Not a number" (NaN) could come out differently: let the original function handle it
            memory.Store32(out + 4, SingleBits(value));
        }
        else
        {
            value = Real(memory, record + 12);
            memory.Store32(out + 4, objects::FloatRegisterBits(memory.Load32(record + 12)));
        }
    }
    // Keep it between 0 and 1
    if (value > zero && value >= one)
        memory.Store32(out + 4, oneBits);
    else if (value > zero)
        memory.Store32(out + 4, objects::FloatRegisterBits(memory.Load32(out + 4)));
    else
        memory.Store32(out + 4, zeroBits);
    return result;
})
