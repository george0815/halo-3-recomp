// Small functions that change a few fields of the game's records. They come from many places: physics, rendering, timing,
// colours, effects.
// H3Native/README.md explains how to read these functions; names are guesses.

#include "cseries/ppc_float.h"
#include "cseries/store_overlay.h"
#include "game/game_state_layout.h"
#include "objects/object_reads.h"
#include "replace.h"
#include "types/string_names.h"

#include <cmath>
#include <cstdint>
#include <optional>

namespace names = h3::native::names;  // the game's own names for parts, animations and values

namespace
{
    namespace objects = h3::native::objects;
    namespace ppc = h3::native::cseries::ppc;
    namespace tls = h3::native::game::tls;
    using h3::native::cseries::StoreOverlay;
    using objects::FloatRegisterBits;
    using objects::Load16;
    using objects::Load32;
    using objects::Load8;
    using objects::Single;
    using objects::SingleBits;

    constexpr uint32_t kNone = 0xFFFFFFFF;
    constexpr uint32_t kDataOffset = 68;  // data array: the elements
    constexpr uint32_t kMaximumSteps = 1u << 16;

    constexpr uint32_t kRealOne = 0x820221FC;  // 1.0
    constexpr uint32_t kRealZero = 0x8202251C;  // 0.0
    constexpr uint32_t kRealTwo = 0x820242D8;  // 2.0
    constexpr uint32_t kRealFour = 0x8202A1A4;  // 4.0
    constexpr uint32_t kRealSixth = 0x82000B5C;  // 1 / 6
    constexpr uint32_t kEntryFlags = 0x829DFD80;  // flags of the sounds that are kept in memory, 32 bytes for each
    constexpr uint32_t kRecordsPointer = 0x827D1F08;  // the sound channels, 36 bytes each
    constexpr uint32_t kTickCounters = 0x828C4330;  // counts ticks and frames; +20 whether it does
    constexpr uint32_t kTickDivisors = 0x8273A248;  // 1152 and 640, to divide by
    constexpr uint32_t kBroadphasePointer = 0x827F1A0C;  // where the physics engine's list of who could touch whom is

    constexpr uint32_t kEffectLocations = 236;  // TLS, 64 bytes
}

// Notes about a contact in the physics whether one of its two shapes is of a special kind.
//   In:  r3 where to note it (+4); r5 node {+0 shape, +12 parent}
//   Out: r3 as it came
// (name unconfirmed)
H3_REPLACE_STORES(8225CDA0, node_root_mark, {
    uint32_t node = ctx.r5.u32, root = node;
    // Go up to the node without a parent
    for (uint32_t steps = 0; uint32_t parent = Load32(root + 12); steps++)
    {
        if (steps == kMaximumSteps)
            return std::nullopt;
        root = parent;
    }
    // Kind 1 belongs to a body, which is +16 bytes away
    if (Load8(root + 24) != 1 || uint32_t(int32_t(objects::LoadS8(root + 16))) + root == 0)
        return ctx.r3.u32;
    uint32_t record = Load32(node);
    // Shape 30 always counts; others only with -1 as their material
    if (Load32(record + 12) != 30)
    {
        uint32_t source = Load32(record + 8);
        if (source > 16 && objects::LoadS8(source + 30) != -1)
            return ctx.r3.u32;
    }
    stores.Store8(ctx.r3.u32 + 4, 1);
    return ctx.r3.u32;
})

// Goes on to the next of 15 entries whose kind is wanted.
//   In:  r3 table {+88 the entries}; r4 cursor {+0 wanted kinds, one bit each, +4 where we are}; r5 where to put it
//   Out: r3 = 1, or 0 at the end
// (name unconfirmed)
H3_REPLACE_STORES(820980E8, masked_entry_next, {
    uint32_t cursor = ctx.r4.u32;
    int32_t index = int32_t(Load32(cursor + 4)), first = index;
    uint32_t found = 0;
    if (index < 0)
        return 0;
    while (index < 15 && found == 0)
    {
        // 22 words is +88
        uint32_t entry = Load32((uint32_t(index) + 22) * 4 + ctx.r3.u32);
        index++;
        // Is it of a kind that the caller wants? The cursor's first word has one bit for each kind
        if (entry != 0 && (objects::ShiftBit(Load32(entry + 4)) & Load32(cursor)) != 0)
            found = entry;
    }
    // Go on from here the next time
    if (index != first)
        stores.Store32(cursor + 4, uint32_t(index));
    if (found == 0)
        return 0;
    stores.Store32(ctx.r5.u32, found);
    return 1;
})

// Turns on flag 8 of a sound buffer's entry, and moves it back from state 3 to state 1.
//   In:  r3 which record (36 bytes each; +12 the entry's number)
//   Out: r3 as it came
// (name unconfirmed)
H3_REPLACE_STORES(821A73A8, entry_flag_3_set, {
    uint32_t record = Load32(kRecordsPointer) + uint32_t(int32_t(int16_t(ctx.r3.u32)) * 36);
    uint32_t entry = kEntryFlags + uint32_t(int32_t(objects::LoadS16(record + 12))) * 32;
    // The upper 4 bits are the state (0xF000 is a mask for them), the lower 12 stay
    uint16_t state = Load16(entry);
    if ((state & 0xF000) == 0x3000)
        stores.Store16(entry, uint16_t(0x1000 | (state & 0xFFF)));
    stores.Store16(entry + 2, uint16_t(Load16(entry + 2) | 8));
    return ctx.r3.u32;
})

// Forgets a value (+4) if it is a certain one.
//   In:  r3 record; r4 value
//   Out: r3 as it came
// (name unconfirmed)
H3_REPLACE_STORES(82298990, word_4_clear_if_equal, {
    if (Load32(ctx.r3.u32 + 4) == ctx.r4.u32)
        stores.Store32(ctx.r3.u32 + 4, kNone);
    return ctx.r3.u32;
})

// Gives how much larger the picture is than the screen, across and down; both 1 in the normal case.
//   In:  r3 and r4 where to put them
//   Out: r3 as it came
// (name unconfirmed)
H3_REPLACE_STORES(822A55E0, picture_scale_get, {
    StoreOverlay memory(stores);
    uint32_t one = FloatRegisterBits(memory.Load32(kRealOne));
    memory.Store32(ctx.r3.u32, one);
    memory.Store32(ctx.r4.u32, one);
    if (memory.Load8(kTickCounters + 20) == 0)
        return ctx.r3.u32;
    uint32_t sp = ctx.r1.u32;
    for (uint32_t i = 0; i < 2; i++)
    {
        int32_t count = int32_t(memory.Load32(kTickCounters + 4 + i * 4)), divisor = int32_t(memory.Load32(kTickDivisors + i * 4));
        // A division that can't be done: let the original function handle it
        if (divisor == 0 || (divisor == -1 && count == INT32_MIN))
            return std::nullopt;
        int32_t ratio = count / divisor;
        // The original leaves this on the stack too
        memory.Store32(sp - 16, ratio < 0 ? 0xFFFFFFFFu : 0u);
        memory.Store32(sp - 12, uint32_t(ratio));
        memory.Store32(i == 0 ? ctx.r3.u32 : ctx.r4.u32, SingleBits(double(ratio)));
    }
    return ctx.r3.u32;
})

// Adds a sample to the statistics about how long loading takes.
//   In:  r3 sample {+0 and +16 copied, +4 to +12 added}
//   Out: r3 as it came
// (name unconfirmed)
H3_REPLACE_STORES(821A8398, timing_sample_add, {
    // This version only knows the maths with very small numbers kept: let the original function handle the other
    // case
    if (ppc::FlushModeOn())
        return std::nullopt;
    StoreOverlay memory(stores);
    uint32_t sample = ctx.r3.u32, total = objects::TlsSlot(ctx, tls::kGameStateTiming);
    // The first number is copied, the three after it are added up, and the last one is copied again
    memory.Store32(total, memory.Load32(sample));
    for (uint32_t i = 4; i < 16; i += 4)
    {
        double a = double(memory.LoadFloat(sample + i)), b = double(memory.LoadFloat(total + i));
        if (std::isnan(a) || std::isnan(b))
            return std::nullopt;
        memory.Store32(total + i, SingleBits(Single(a + b)));
    }
    memory.Store32(total + 16, memory.Load32(sample + 16));
    return ctx.r3.u32;
})

// Moves the place where a stream goes on, after some bytes were used.
//   In:  r3 stream {+0x2ACC4 where, +0x2ACC8 how much is left}; r5 how many bytes
//   Out: r3 as it came
// (name unconfirmed)
H3_REPLACE_STORES(821B2F18, buffer_advance, {
    uint32_t cursor = ctx.r3.u32 + 0x30000 - 21308;
    uint32_t position = Load32(cursor), room = Load32(cursor + 4);
    stores.Store32(cursor, position + ctx.r5.u32);
    stores.Store32(cursor + 4, room - ctx.r5.u32);
    return ctx.r3.u32;
})

// Turns flag 8 of an object's record on or off, and keeps count of how many have it (game globals, +63536).
//   In:  r3 record {+8 flags}; r4 1 or 0
//   Out: r3 as it came
// (name unconfirmed)
H3_REPLACE_STORES(82389E20, counted_flag_3_set, {
    StoreOverlay memory(stores);
    uint32_t record = ctx.r3.u32;
    bool set = (ctx.r4.u32 & 0xFF) != 0;
    // Turning it on always counts, even when it was on. Turning it off only counts when it was on
    if (set || (memory.Load32(record + 8) & 8) != 0)
    {
        uint32_t counter = objects::TlsSlot(ctx, tls::kGameGlobals) + 65536 - 2000;
        memory.Store32(counter, memory.Load32(counter) + (set ? 1u : uint32_t(-1)));
    }
    uint32_t flags = memory.Load32(record + 8);
    memory.Store32(record + 8, set ? flags | 8 : flags & ~8u);
    return ctx.r3.u32;
})

// Stores the address of the physics engine's "broadphase" (which finds what is near what) in TLS 192.
//   In:  nothing
//   Out: r3 as it came
// (name unconfirmed)
H3_REPLACE_STORES(82332F98, object_broadphase_pointer_save, {
    stores.Store32(objects::TlsSlot(ctx, tls::kObjectBroadphase), Load32(kBroadphasePointer));
    return ctx.r3.u32;
})

// Turns a colour from red, green and blue into hue (which colour), saturation (how strong) and value (how bright).
//   In:  r3 red, green, blue; r4 where to put hue, saturation, value
//   Out: r3 = r4
// (name unconfirmed)
H3_REPLACE_STORES(82298540, rgb_to_hsv, {
    // This version only knows the maths with very small numbers kept: let the original function handle the other
    // case
    if (ppc::FlushModeOn())
        return std::nullopt;
    StoreOverlay memory(stores);
    auto real = [&](uint32_t address) { return double(memory.LoadFloat(address)); };
    uint32_t in = ctx.r3.u32, out = ctx.r4.u32;
    double r = real(in), g = real(in + 4), b = real(in + 8), zero = real(kRealZero);
    if (std::isnan(r) || std::isnan(g) || std::isnan(b))
        return std::nullopt;
    // The largest and the smallest of the three
    double larger = g > b ? g : b, smaller = g > b ? b : g;
    double value = r > larger ? r : larger;
    double least = r > smaller ? smaller : r;
    double range = Single(value - least);
    // The brightness is the largest one
    memory.Store32(out + 8, SingleBits(value));
    // The saturation is how far apart they are, compared with the largest. Black has none
    double saturation = value == zero ? zero : Single(range / value);
    if (std::isnan(saturation))
        return std::nullopt;
    memory.Store32(out + 4, SingleBits(saturation));
    // Grey has no hue
    if (saturation == zero)
    {
        memory.Store32(out, SingleBits(zero));
        return out;
    }
    // The input is read again (it may be the output).
    r = real(in);
    // The hue goes around a circle in six steps: red is at 0, green at 2, blue at 4
    double hue;
    // Red is the strongest
    if (r == value)
        hue = Single(Single(real(in + 4) - real(in + 8)) / range);
    // Green
    else if (real(in + 4) == value)
        hue = Single(Single(Single(real(in + 8) - r) / range) + real(kRealTwo));
    // Blue
    else
        hue = Single(Single(Single(r - real(in + 4)) / range) + real(kRealFour));
    if (std::isnan(hue))
        return std::nullopt;
    memory.Store32(out, SingleBits(hue));
    // Turn 0 to 6 into 0 to 1; below 0 go once around
    hue = Single(hue * real(kRealSixth));
    memory.Store32(out, SingleBits(hue));
    if (hue < zero)
        memory.Store32(out, SingleBits(Single(hue + real(kRealOne))));
    return out;
})

// Tells an effect where its target is: for every place in its definition with the marker "child".
//   In:  r3 effect, or NONE; r4 the point
//   Out: r3 as it came, or 236 when there was one
// (name unconfirmed)
H3_REPLACE_STORES(8223B460, effect_marked_locations_set, {
    StoreOverlay memory(stores);
    uint32_t sp = ctx.r1.u32, effect = ctx.r3.u32;
    // The original leaves a register on the stack
    memory.Store32(sp - 8, uint32_t(ctx.r31.u64 >> 32));
    memory.Store32(sp - 4, uint32_t(ctx.r31.u64));
    if (effect == kNone)
        return effect;
    uint32_t array = objects::TlsSlot(ctx, tls::kEffects);
    uint32_t index = effect & 0xFFFF;
    // The handle has to be one that exists
    if (int32_t(index) >= int32_t(Load32(array + 56)))
        return effect;
    uint32_t data = Load32(array + 36) * index + Load32(array + kDataOffset);
    // The upper half of a handle has to be the element's number, or it is an old handle
    int32_t salt = objects::LoadS16(data);
    if (salt == 0 || salt != int32_t(effect) >> 16)
        return effect;
    uint32_t definition = objects::RawTagAddress(Load32(data + 8));
    uint32_t result = effect;
    for (uint32_t i = 0; int32_t(i) < int32_t(memory.Load32(definition + 32)); i++)
    {
        // Can't be right: let the original function handle it
        if (i == kMaximumSteps)
            return std::nullopt;
        uint32_t location = memory.Load32(data + 92 + i * 4);
        if (memory.Load32(memory.Load32(definition + 36) + i * 12) != names::kChild || location == kNone)
            continue;
        uint32_t record = memory.Load32(objects::TlsSlot(ctx, kEffectLocations) + kDataOffset) + ((location << 6) & 0x003FFFC0);
        // The original happens to leave this in r3
        result = kEffectLocations;
        memory.Store32(data + 4, memory.Load32(data + 4) | 0x00200000);
        for (uint32_t j = 0; j < 12; j += 4)
            memory.Store32(record + 52 + j, memory.Load32(ctx.r4.u32 + j));
    }
    return result;
})
