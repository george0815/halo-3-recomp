// Small game record setters (docs/ROADMAP.md 6.4 simulation; addresses
// 8209-8254): a node flag through a parent chain, a masked entry cursor,
// a table flag, matched-word clears, tick ratios, frame time samples,
// a buffer advance, a counted flag, an RGB to HSV
// conversion and an effect's marked location points, decompiled as
// H3_REPLACE_STORES (replace.h). None calls anything or has a frame;
// 822A55E0 converts through the red zone (-16) and 8223B460 saves r31
// (-8), both recorded. Float natives decline when the host is in flush
// mode; 82298540 also on NaN inputs. Chain walks have a step cap (then the
// original runs). Reads that follow a store go through a StoreOverlay.
// Names are guesses ("name unconfirmed").

#include "cseries/ppc_float.h"
#include "cseries/store_overlay.h"
#include "game/game_state_layout.h"
#include "objects/object_reads.h"
#include "replace.h"

#include <cmath>
#include <cstdint>
#include <optional>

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

    // lis -32254 (0x82020000) + 8700 = 1.0; + 800 more 0.0, + 8412 2.0,
    // + 32680 4.0. lis -32256 (0x82000000) + 2908: 1 / 6.
    constexpr uint32_t kRealOne = 0x820221FC;
    constexpr uint32_t kRealZero = 0x8202251C;
    constexpr uint32_t kRealTwo = 0x820242D8;
    constexpr uint32_t kRealFour = 0x8202A1A4;
    constexpr uint32_t kRealSixth = 0x82000B5C;
    // 821A73A8: lis -32098 (0x829E0000) - 680 + 40, 32-byte entries; lis
    // -32131 (0x827D0000) + 7944, the pointer to the 36-byte records.
    constexpr uint32_t kEntryFlags = 0x829DFD80;
    constexpr uint32_t kRecordsPointer = 0x827D1F08;
    // 822A55E0: lis -32116 (0x828C0000) + 17200; lis -32140 (0x82740000)
    // - 23992, two divisors.
    constexpr uint32_t kTickCounters = 0x828C4330;
    constexpr uint32_t kTickDivisors = 0x8273A248;
    // 82332F98: lis -32129 (0x827F0000) + 6668.
    constexpr uint32_t kBroadphasePointer = 0x827F1A0C;

    constexpr uint32_t kEffectLocations = 236;  // TLS, 64 bytes
}

// node_root_mark(r3 out, r5 node) -> r3 as it came: the node's last
// parent (+12 chain) has byte +24 == 1 and a nonzero s8 offset +16; the
// node's own +0 record is of kind 30 (+12), or its +8 is 0, 1-16 or
// points at a byte +30 of -1 -> out byte +4 = 1 (name unconfirmed).
H3_REPLACE_STORES(8225CDA0, node_root_mark, {
    uint32_t node = ctx.r5.u32, root = node;
    for (uint32_t steps = 0; uint32_t parent = Load32(root + 12); steps++)
    {
        if (steps == kMaximumSteps)
            return std::nullopt;
        root = parent;
    }
    if (Load8(root + 24) != 1 || uint32_t(int32_t(objects::LoadS8(root + 16))) + root == 0)
        return ctx.r3.u32;
    uint32_t record = Load32(node);
    if (Load32(record + 12) != 30)
    {
        uint32_t source = Load32(record + 8);
        if (source > 16 && objects::LoadS8(source + 30) != -1)
            return ctx.r3.u32;
    }
    stores.Store8(ctx.r3.u32 + 4, 1);
    return ctx.r3.u32;
})

// masked_entry_next(r3 table, r4 cursor {mask, index}, r5 out) -> bool:
// the next of the table's 15 entry pointers (from +88) whose word +4 is a
// bit set in the mask; the index moves past it. A negative index -> 0
// (name unconfirmed).
H3_REPLACE_STORES(820980E8, masked_entry_next, {
    uint32_t cursor = ctx.r4.u32;
    int32_t index = int32_t(Load32(cursor + 4)), first = index;
    uint32_t found = 0;
    if (index < 0)
        return 0;
    while (index < 15 && found == 0)
    {
        uint32_t entry = Load32((uint32_t(index) + 22) * 4 + ctx.r3.u32);
        index++;
        if (entry != 0 && (objects::ShiftBit(Load32(entry + 4)) & Load32(cursor)) != 0)
            found = entry;
    }
    if (index != first)
        stores.Store32(cursor + 4, uint32_t(index));
    if (found == 0)
        return 0;
    stores.Store32(ctx.r5.u32, found);
    return 1;
})

// entry_flag_3_set(s16 r3 record) -> r3 as it came: the 36-byte record's
// s16 +12 picks a 32-byte entry; a state (top 4 bits of its u16 +0) of 3
// goes back to 1, and u16 +2 gets 0x8 (name unconfirmed).
H3_REPLACE_STORES(821A73A8, entry_flag_3_set, {
    uint32_t record = Load32(kRecordsPointer) + uint32_t(int32_t(int16_t(ctx.r3.u32)) * 36);
    uint32_t entry = kEntryFlags + uint32_t(int32_t(objects::LoadS16(record + 12))) * 32;
    uint16_t state = Load16(entry);
    if ((state & 0xF000) == 0x3000)
        stores.Store16(entry, uint16_t(0x1000 | (state & 0xFFF)));
    stores.Store16(entry + 2, uint16_t(Load16(entry + 2) | 8));
    return ctx.r3.u32;
})

// word_4_clear_if_equal(r3 record, r4 value) -> r3 as it came: +4 == the
// value -> NONE (name unconfirmed).
H3_REPLACE_STORES(82298990, word_4_clear_if_equal, {
    if (Load32(ctx.r3.u32 + 4) == ctx.r4.u32)
        stores.Store32(ctx.r3.u32 + 4, kNone);
    return ctx.r3.u32;
})

// tick_ratios_get(r3 out a, r4 out b) -> r3 as it came: both 1.0, or with
// byte 0x828C4330 +20 set the words +4 / +8 over the two divisors at
// 0x8273A248 (whole division) as reals (name unconfirmed).
H3_REPLACE_STORES(822A55E0, tick_ratios_get, {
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
        if (divisor == 0 || (divisor == -1 && count == INT32_MIN))
            return std::nullopt;
        int32_t ratio = count / divisor;
        memory.Store32(sp - 16, ratio < 0 ? 0xFFFFFFFFu : 0u);
        memory.Store32(sp - 12, uint32_t(ratio));
        memory.Store32(i == 0 ? ctx.r3.u32 : ctx.r4.u32, SingleBits(double(ratio)));
    }
    return ctx.r3.u32;
})

// timing_sample_add(r3 sample) -> r3 as it came: into the game state's
// timing samples (TLS 208): +0 and +16 copied, the reals +4, +8 and +12
// added (name unconfirmed).
H3_REPLACE_STORES(821A8398, timing_sample_add, {
    if (ppc::FlushModeOn())
        return std::nullopt;
    StoreOverlay memory(stores);
    uint32_t sample = ctx.r3.u32, total = objects::TlsSlot(ctx, tls::kGameStateTiming);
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

// buffer_advance(r3 object, r5 bytes) -> r3 as it came: the cursor at
// +0x2ACC4 goes up, the room after it down (name unconfirmed).
H3_REPLACE_STORES(821B2F18, buffer_advance, {
    uint32_t cursor = ctx.r3.u32 + 0x30000 - 21308;
    uint32_t position = Load32(cursor), room = Load32(cursor + 4);
    stores.Store32(cursor, position + ctx.r5.u32);
    stores.Store32(cursor + 4, room - ctx.r5.u32);
    return ctx.r3.u32;
})

// counted_flag_3_set(r3 record, r4 bool) -> r3 as it came: record +8 bit
// 3 = the bool; the game globals' count (+63536) goes up for a set (even
// when it was set already), down when a set bit is cleared (name
// unconfirmed).
H3_REPLACE_STORES(82389E20, counted_flag_3_set, {
    StoreOverlay memory(stores);
    uint32_t record = ctx.r3.u32;
    bool set = (ctx.r4.u32 & 0xFF) != 0;
    if (set || (memory.Load32(record + 8) & 8) != 0)
    {
        uint32_t counter = objects::TlsSlot(ctx, tls::kGameGlobals) + 65536 - 2000;
        memory.Store32(counter, memory.Load32(counter) + (set ? 1u : uint32_t(-1)));
    }
    uint32_t flags = memory.Load32(record + 8);
    memory.Store32(record + 8, set ? flags | 8 : flags & ~8u);
    return ctx.r3.u32;
})

// object_broadphase_pointer_save() -> r3 as it came: TLS 192 +0 = the
// pointer at 0x827F1A0C (name unconfirmed).
H3_REPLACE_STORES(82332F98, object_broadphase_pointer_save, {
    stores.Store32(objects::TlsSlot(ctx, tls::kObjectBroadphase), Load32(kBroadphasePointer));
    return ctx.r3.u32;
})

// rgb_to_hsv(r3 rgb, r4 out hsv) -> out: value = the largest, saturation
// = (largest - smallest) / largest (0.0 for a largest of 0.0), hue in
// turns from the largest's channel (0.0 without saturation) (name
// unconfirmed).
H3_REPLACE_STORES(82298540, rgb_to_hsv, {
    if (ppc::FlushModeOn())
        return std::nullopt;
    StoreOverlay memory(stores);
    auto real = [&](uint32_t address) { return double(memory.LoadFloat(address)); };
    uint32_t in = ctx.r3.u32, out = ctx.r4.u32;
    double r = real(in), g = real(in + 4), b = real(in + 8), zero = real(kRealZero);
    if (std::isnan(r) || std::isnan(g) || std::isnan(b))
        return std::nullopt;
    double larger = g > b ? g : b, smaller = g > b ? b : g;
    double value = r > larger ? r : larger;
    double least = r > smaller ? smaller : r;
    double range = Single(value - least);
    memory.Store32(out + 8, SingleBits(value));
    double saturation = value == zero ? zero : Single(range / value);
    if (std::isnan(saturation))
        return std::nullopt;
    memory.Store32(out + 4, SingleBits(saturation));
    if (saturation == zero)
    {
        memory.Store32(out, SingleBits(zero));
        return out;
    }
    // The input is read again (it may be the output).
    r = real(in);
    double hue;
    if (r == value)
        hue = Single(Single(real(in + 4) - real(in + 8)) / range);
    else if (real(in + 4) == value)
        hue = Single(Single(Single(real(in + 8) - r) / range) + real(kRealTwo));
    else
        hue = Single(Single(Single(r - real(in + 4)) / range) + real(kRealFour));
    if (std::isnan(hue))
        return std::nullopt;
    memory.Store32(out, SingleBits(hue));
    hue = Single(hue * real(kRealSixth));
    memory.Store32(out, SingleBits(hue));
    if (hue < zero)
        memory.Store32(out, SingleBits(Single(hue + real(kRealOne))));
    return out;
})

// effect_marked_locations_set(r3 effect, r4 point) -> r3 as it came, or
// 236 (the slot it loads) once a location was set: for each location of
// the effect's definition (+32, 12 bytes) with marker string id 181, the
// effect's location record (+92, TLS 236, 64 bytes) gets the point at
// +52, and effect +4 gets 0x200000. std r31 -8. A stale handle: nothing
// (name unconfirmed).
H3_REPLACE_STORES(8223B460, effect_marked_locations_set, {
    StoreOverlay memory(stores);
    uint32_t sp = ctx.r1.u32, effect = ctx.r3.u32;
    memory.Store32(sp - 8, uint32_t(ctx.r31.u64 >> 32));
    memory.Store32(sp - 4, uint32_t(ctx.r31.u64));
    if (effect == kNone)
        return effect;
    uint32_t array = objects::TlsSlot(ctx, tls::kEffects);
    uint32_t index = effect & 0xFFFF;
    if (int32_t(index) >= int32_t(Load32(array + 56)))
        return effect;
    uint32_t data = Load32(array + 36) * index + Load32(array + kDataOffset);
    int32_t salt = objects::LoadS16(data);
    if (salt == 0 || salt != int32_t(effect) >> 16)
        return effect;
    uint32_t definition = objects::RawTagAddress(Load32(data + 8));
    uint32_t result = effect;
    for (uint32_t i = 0; int32_t(i) < int32_t(memory.Load32(definition + 32)); i++)
    {
        if (i == kMaximumSteps)
            return std::nullopt;
        uint32_t location = memory.Load32(data + 92 + i * 4);
        if (memory.Load32(memory.Load32(definition + 36) + i * 12) != 181 || location == kNone)
            continue;
        uint32_t record = memory.Load32(objects::TlsSlot(ctx, kEffectLocations) + kDataOffset) + ((location << 6) & 0x003FFFC0);
        result = kEffectLocations;
        memory.Store32(data + 4, memory.Load32(data + 4) | 0x00200000);
        for (uint32_t j = 0; j < 12; j += 4)
            memory.Store32(record + 52 + j, memory.Load32(ctx.r4.u32 + j));
    }
    return result;
})
