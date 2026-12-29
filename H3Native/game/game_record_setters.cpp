// Small functions that change a few fields of the game's records. They come from many places: physics, rendering, timing,
// colors, effects.
// H3Native/README.md explains how to read these functions; names are guesses.

#include "cseries/ppc_float.h"
#include "cseries/whole_numbers.h"
#include "game/game_state_layout.h"
#include "objects/call_helpers.h"
#include "replace.h"
#include "types/string_names.h"
#include "types/variables_drawing.h"
#include "types/variables_objects.h"
#include "types/variables_sound.h"

#include <cstdint>

namespace names = h3::native::names;  // the game's own names for parts, animations and values

namespace
{
    using namespace h3::native;
    using namespace h3::native::objects::call_helpers;
    using namespace h3::native::cseries::whole_numbers;
    using objects::Load16;
    using objects::Load32;
    using objects::Load8;
    using objects::Single;
    using objects::TlsSlot;
    using objects::LoadS8;
    using objects::ShiftBit;
    namespace ppc = cseries::ppc;
    using namespace h3::native::vars;
    namespace tls = h3::native::game::tls;
}

// Notes about a contact in the physics whether one of its two shapes is of a special kind.
//   In:  r3 where to note it (+4); r5 node {+0 shape, +12 parent}
//   Out: r3 as it came
// (name unconfirmed)
H3_REPLACE_INT(8225CDA0, node_root_mark, {
    const uint32_t note = ctx.r3.u32, node = ctx.r5.u32;
    // Go up to the shape without a parent
    uint32_t root = node;
    while (const uint32_t parent = Load32(root + 12))
        root = parent;
    // Kind 1 belongs to a body, which lies +16 bytes away
    if (Load8(root + 24) != 1 || Signed8(Load8(root + 16)) + root == 0)
        return note;
    // Shape 30 always counts; others only with -1 as their material
    constexpr uint32_t kAlwaysCounts = 30, kLeastAddress = 16;
    const uint32_t shape = Load32(node);
    if (Load32(shape + 12) != kAlwaysCounts)
    {
        const uint32_t source = Load32(shape + 8);
        if (source > kLeastAddress && Byte(source + 30) != -1)
            return note;
    }
    Store8(note + 4, 1);
    return note;
})

// Goes on to the next of 15 entries whose kind is wanted.
//   In:  r3 table {+88 the entries}; r4 cursor {+0 wanted kinds, one bit each, +4 where we are}; r5 where to put it
//   Out: r3 = 1, or 0 at the end
// (name unconfirmed)
H3_REPLACE_INT(820980E8, masked_entry_next, {
    const uint32_t table = ctx.r3.u32, cursor = ctx.r4.u32, entryOut = ctx.r5.u32;
    constexpr int32_t kMostEntries = 15;
    const int32_t first = int32_t(Load32(cursor + 4));
    if (first < 0)
        return 0;
    int32_t index = first;
    uint32_t found = 0;
    while (index < kMostEntries && found == 0)
    {
        const uint32_t entry = Load32(table + 88 + uint32_t(index) * 4);
        ++index;
        // Is it of a kind that the caller wants? The cursor's first word has one bit for each kind
        if (entry != 0 && (ShiftBit(Load32(entry + 4)) & Load32(cursor)) != 0)
            found = entry;
    }
    // Go on from here the next time
    if (index != first)
        Store32(cursor + 4, uint32_t(index));
    if (found == 0)
        return 0;
    Store32(entryOut, found);
    return 1;
})

// Turns on flag 8 of a sound buffer's entry, and moves it back from state 3 to state 1.
//   In:  r3 which record (36 bytes each; +12 the entry's number)
//   Out: r3 as it came
// (name unconfirmed)
H3_REPLACE_INT(821A73A8, entry_flag_3_set, {
    const uint32_t channel = ctx.r3.u32;
    constexpr uint32_t kState = 0xF000, kState1 = 0x1000, kState3 = 0x3000;  // the upper 4 bits of an entry
    const uint32_t record = Load32(kSoundChannels) + Signed16(channel) * 36, entry = kSoundPlaces + SignedShort(record + 12) * 32;
    const uint32_t state = Load16(entry);
    if ((state & kState) == kState3)
        Store16(entry, kState1 | (state & ~kState));
    Store16(entry + 2, Load16(entry + 2) | 8);
    return channel;
})

// Forgets a value (+4) if it is a certain one.
//   In:  r3 record; r4 value
//   Out: r3 as it came
// (name unconfirmed)
H3_REPLACE_INT(82298990, word_4_clear_if_equal, {
    if (Load32(ctx.r3.u32 + 4) == ctx.r4.u32)
        Store32(ctx.r3.u32 + 4, kNone);
    return ctx.r3.u32;
})

// Gives how much larger the picture is than the screen, across and down; both 1 in the normal case.
//   In:  r3 and r4 where to put them
//   Out: r3 as it came
// (name unconfirmed)
H3_REPLACE_INT(822A55E0, picture_scale_get, {
    const uint32_t across = ctx.r3.u32, down = ctx.r4.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    // As large as the screen, for now
    const double one = Real(kOne);
    StoreFloat(across, one);
    StoreFloat(down, one);
    if (Load8(kFrameState + 20) == 0)
        return across;
    for (uint32_t i = 0; i < 2; ++i)
    {
        const uint32_t ratio = Divide(Load32(kFrameState + 4 + i * 4), Load32(kScreenWidth + i * 4));
        Store64(ctx.r1.u32 - 16, uint64_t(int64_t(int32_t(ratio))));  // The original leaves this on the stack too
        StoreFloat(i == 0 ? across : down, ToReal(ratio));
    }
    return across;
})

// Adds a sample to the statistics about how long loading takes.
//   In:  r3 sample {+0 and +16 copied, +4 to +12 added}
//   Out: r3 as it came
// (name unconfirmed)
H3_REPLACE_INT(821A8398, timing_sample_add, {
    const uint32_t sample = ctx.r3.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    const uint32_t total = TlsSlot(ctx, tls::kGameStateTiming);
    // The first number is copied, the three after it are added up, and the last one is copied again
    Store32(total, Load32(sample));
    for (uint32_t i = 4; i < 16; i += 4)
        StoreFloat(total + i, Single(Real(sample + i) + Real(total + i)));
    Store32(total + 16, Load32(sample + 16));
    return sample;
})

// Moves the place where a stream goes on, after some bytes were used.
//   In:  r3 stream {+0x2ACC4 where, +0x2ACC8 how much is left}; r5 how many bytes
//   Out: r3 as it came
// (name unconfirmed)
H3_REPLACE_INT(821B2F18, buffer_advance, {
    const uint32_t stream = ctx.r3.u32, used = ctx.r5.u32;
    // Both are read before they change
    const uint32_t place = stream + 0x2ACC4, position = Load32(place), left = Load32(place + 4);
    Store32(place, position + used);
    Store32(place + 4, left - used);
    return stream;
})

// Turns flag 8 of an object's record on or off, and keeps count of how many have it (game globals, +63536).
//   In:  r3 record {+8 flags}; r4 1 or 0
//   Out: r3 as it came
// (name unconfirmed)
H3_REPLACE_INT(82389E20, counted_flag_3_set, {
    const uint32_t record = ctx.r3.u32, isOn = ctx.r4.u32;
    constexpr uint32_t kIsOn = 8;
    // Turning it on always counts, even when it was on. Turning it off only counts when it was on
    if (True(isOn) || (Load32(record + 8) & kIsOn) != 0)
    {
        const uint32_t counter = TlsSlot(ctx, tls::kGameGlobals) + 63536;
        Store32(counter, True(isOn) ? Load32(counter) + 1 : Load32(counter) - 1);
    }
    Store32(record + 8, True(isOn) ? Load32(record + 8) | kIsOn : Load32(record + 8) & ~kIsOn);
    return record;
})

// Stores the address of the physics engine's "broadphase" (which finds what is near what) in TLS 192.
//   In:  nothing
//   Out: r3 as it came
// (name unconfirmed)
H3_REPLACE_INT(82332F98, object_broadphase_pointer_save, {
    Store32(TlsSlot(ctx, tls::kObjectBroadphase), Load32(kBroadphasePointer));
    return ctx.r3.u32;
})

// Turns a color from red, green and blue into hue (which color), saturation (how strong) and value (how bright).
//   In:  r3 red, green, blue; r4 where to put hue, saturation, value
//   Out: r3 = r4
// (name unconfirmed)
H3_REPLACE_INT(82298540, rgb_to_hsv, {
    const uint32_t color = ctx.r3.u32, out = ctx.r4.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    constexpr uint32_t kTwo = 0x820242D8, kFour = 0x8202A1A4, kSixth = 0x82000B5C;
    const double red = Real(color), green = Real(color + 4), blue = Real(color + 8), zero = Real(kZero);
    // The largest and the smallest of the three
    const double larger = green > blue ? green : blue, smaller = green > blue ? blue : green;
    const double value = red > larger ? red : larger, least = red > smaller ? smaller : red;
    const double range = Single(value - least);
    // The brightness is the largest one. The saturation is how far apart they are, compared with the largest; black has none
    StoreFloat(out + 8, value);
    const double saturation = value == zero ? zero : Single(range / value);
    StoreFloat(out + 4, saturation);
    // Gray has no hue
    if (saturation == zero)
    {
        StoreFloat(out, zero);
        return out;
    }
    // The input is read again (it may be the output). The hue goes around a circle in six steps: red is at 0, green at 2, blue at 4
    const double redNow = Real(color);
    double hue = 0;
    if (redNow == value)
        hue = Single(Single(Real(color + 4) - Real(color + 8)) / range);
    else if (Real(color + 4) == value)
        hue = Single(Single(Single(Real(color + 8) - redNow) / range) + Real(kTwo));
    else
        hue = Single(Single(Single(redNow - Real(color + 4)) / range) + Real(kFour));
    StoreFloat(out, hue);
    // Turn 0 to 6 into 0 to 1; below 0 go once around
    hue = Single(hue * Real(kSixth));
    StoreFloat(out, hue);
    if (hue < zero)
        StoreFloat(out, Single(hue + Real(kOne)));
    return out;
})

// Tells an effect where its target is: for every place in its definition with the marker "child".
//   In:  r3 effect, or NONE; r4 the point
//   Out: r3 as it came, or 236 when there was one
// (name unconfirmed)
H3_REPLACE_INT(8223B460, effect_marked_locations_set, {
    const uint32_t effect = ctx.r3.u32, place = ctx.r4.u32;
    if (effect == kNone)
        return effect;
    // The handle has to be one that exists: its upper half is the salt of the element, or it is an old handle
    const uint32_t effects = TlsSlot(ctx, tls::kEffects), index = effect & 0xFFFF;
    if (int32_t(index) >= int32_t(Load32(effects + 56)))
        return effect;
    const uint32_t data = Load32(effects + 36) * index + Load32(effects + 68);
    const int32_t salt = Short(data);
    if (salt == 0 || salt != int32_t(effect) >> 16)
        return effect;
    const uint32_t definition = TagData(Load32(data + 8));
    uint32_t left = effect;
    for (uint32_t i = 0; int32_t(i) < int32_t(Load32(definition + 32)); ++i)
    {
        // Only the places with this marker's name that exist (+92 of the effect says which)
        const uint32_t location = Load32(data + 92 + i * 4);
        if (Load32(Load32(definition + 36) + i * 12) != names::kChild || location == kNone)
            continue;
        left = tls::kEffectLocations;
        Store32(data + 4, Load32(data + 4) | 0x00200000);
        Copy(TlsElement(ctx, tls::kEffectLocations, location, 64) + 52, place, 12);
    }
    return left;
})
