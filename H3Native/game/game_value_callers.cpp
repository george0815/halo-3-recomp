// Callers of small value getters (docs/ROADMAP.md 6.4 simulation;
// addresses 8223E-82337): a TLS 204 entry's three scale reals through a
// transition function, and an object-definition flag test rolled
// against a difficulty value, decompiled as H3_REPLACE_STORES
// (replace.h). The getters are inlined as their originals compute them:
// transition_function_evaluate 8209B150 (verified H3_REPLACE_FLOAT,
// real_conversions.cpp; frameless, its red-zone stfiwx / std's below our
// frame recorded) and game_difficulty_get_real_value 8221A048 (verified,
// game_globals_queries.cpp; frameless, read from the game globals
// 0x827CF604 as the original reads it). Float steps follow the listings
// one single-precision rounding at a time; any NaN in the arithmetic
// declines (Batch 30's rule; a NaN that only picks a branch is followed
// as the recompiled branch does); declines in flush mode
// (ppc::FlushModeOn). Reads that follow a store go through a
// StoreOverlay; frames (saved registers, LR, back chain, stack words) are
// recorded. Names are guesses ("name unconfirmed").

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

    // lis -32254 (0x82020000) + 9500 = 0x8202251C (0.0), + 8700 =
    // 0x820221FC (1.0), + 11712 = 0x82022DC0 (0.5), 0x82022DC0 - 4 =
    // 0x82022DBC (0.1); lis -32256 + 2716 = 0x82000A9C (1023.0), + 2868 =
    // 0x82000B34 (1/65535); lis -32252 - 28012 = 0x82039294 (1/255); lis
    // -32139 - 28488 = 0x827490B8 (1024-byte transition tables); lis -32131
    // - 2556 = 0x827CF604 (the game globals: +272 count, +276 the
    // difficulty reals); lis -32131 - 244 = 0x827CFF0C (the tag table).
    constexpr uint32_t kRealZero = 0x8202251C;
    constexpr uint32_t kRealOne = 0x820221FC;
    constexpr uint32_t kRealHalf = 0x82022DC0;
    constexpr uint32_t kRealTenth = 0x82022DBC;
    constexpr uint32_t kReal1023 = 0x82000A9C;
    constexpr uint32_t kRealInverse65535 = 0x82000B34;
    constexpr uint32_t kRealOver255 = 0x82039294;
    constexpr uint32_t kTransitionTables = 0x827490B8;
    constexpr uint32_t kGameGlobals = 0x827CF604;
    constexpr uint32_t kTagTable = 0x827CFF0C;

    constexpr uint32_t kTlsGlobals128 = 128;  // +16 a mode word, s16 +332 the difficulty
    constexpr uint32_t kTlsObjects = 168;     // 16-byte object headers (+12 data)
    constexpr uint32_t kTlsEntries204 = 204;  // 164-byte entries (a plain array)
    constexpr uint32_t kTlsSeed = 700;        // a random seed word

    double Real(const StoreOverlay& memory, uint32_t address) { return double(memory.LoadFloat(address)); }

    uint32_t Tag(const StoreOverlay& memory, uint32_t datum)
    {
        return memory.Load32(memory.Load32(kTagTable) + ((datum << 3) & 0x7FFF8) + 4);
    }

    // transition_function_evaluate (8209B150) as its native computes it,
    // with r1 = sp: t clamped to [0, 1] (`bge` / `ble`: NaN kept); function
    // 0 -> t; else the table at t x 1023: stfiwx fctiwz(t 1023 - 0.1 + 0.5)
    // at sp - 16 (its s16 low half the index), the table byte(s) std at sp
    // - 16 (and sp - 8), lerped; the result clamped to (0, 1) as listed
    // (NaN -> 0.0).
    double TransitionEvaluate(StoreOverlay& memory, uint32_t sp, uint32_t function, double t)
    {
        double zero = double(objects::LoadFloat(kRealZero)), one = double(objects::LoadFloat(kRealOne));
        if (t < zero)
            t = zero;
        else if (t > one)
            t = one;
        int32_t index16 = int16_t(uint16_t(function));
        if (index16 == 0)
            return t;
        auto tableReal = [&](uint32_t byte) {
            return Single(Single(double(byte)) * double(objects::LoadFloat(kRealOver255)));
        };
        uint32_t table = (uint32_t(index16) << 10) + kTransitionTables;
        double scaled = Single(t * double(objects::LoadFloat(kReal1023)));
        double biased = Single(Single(scaled - double(objects::LoadFloat(kRealTenth))) + double(objects::LoadFloat(kRealHalf)));
        memory.Store32(sp - 16, uint32_t(ppc::Fctiwz(biased)));
        double fraction = Single(scaled - double(ppc::Fctidz(scaled)));
        int32_t index = int16_t(memory.Load16(sp - 14));
        double value;
        if (index == 1023)
        {
            uint32_t byte = memory.Load8(table + 1023);
            cseries::StoreRegister(memory, sp - 16, byte);
            value = tableReal(byte);
        }
        else
        {
            uint32_t at = uint32_t(index) + table;
            uint32_t a = memory.Load8(at), b = memory.Load8(at + 1);
            double rest = Single(one - fraction);
            cseries::StoreRegister(memory, sp - 16, a);
            cseries::StoreRegister(memory, sp - 8, b);
            value = Single(tableReal(a) * rest + Single(tableReal(b) * fraction));
        }
        if (!(value > zero))
            return zero;
        if (!(value < one))
            return one;
        return value;
    }
}

// tls204_entry_scales_get(r3 index, r4 out) -> r3 (the function index
// when 8209B150 ran): out = (1, 1, 1); index not NONE -> entry = TLS 204
// + 164 index + 52; s16 +130 above 0 or byte +140 bit 1 -> f = 1.0, or,
// when +56 is above 0.0 (`ble`), transition_function_evaluate(u16 +62,
// s16 +130 / +56) (inlined, LR 0x8223EAC8; std s16 +130 at frame +80);
// out +0 / +4 / +8 = +68 / +64 / +72 x f + 1.0 (fmadds), each raised to
// 0.0 when below (`bge`). LR and the 96-byte frame recorded (name
// unconfirmed).
H3_REPLACE_STORES(8223EA30, tls204_entry_scales_get, {
    if (ppc::FlushModeOn())
        return std::nullopt;
    uint32_t index = ctx.r3.u32, out = ctx.r4.u32, sp = ctx.r1.u32, frame = sp - 96;
    StoreOverlay memory(stores);
    memory.Store32(sp - 8, uint32_t(ctx.lr));
    memory.Store32(frame, sp);
    uint32_t oneBits = objects::FloatRegisterBits(objects::Load32(kRealOne));
    double one = double(objects::LoadFloat(kRealOne)), zero = double(objects::LoadFloat(kRealZero));
    memory.Store32(out + 0, oneBits);
    memory.Store32(out + 4, oneBits);
    memory.Store32(out + 8, oneBits);
    if (index == 0xFFFFFFFF)
        return index;
    uint32_t entry = index * 164 + objects::TlsSlot(ctx, kTlsEntries204) + 52;
    int32_t count = int16_t(memory.Load16(entry + 130));
    if (count <= 0 && (memory.Load8(entry + 140) & 2) == 0)
        return index;
    double f = one;
    uint32_t result = index;
    double duration = Real(memory, entry + 56);
    if (duration > zero)
    {
        result = memory.Load16(entry + 62);
        cseries::StoreRegister(memory, frame + 80, uint64_t(int64_t(count)));
        double t = Single(Single(double(count)) / duration);
        if (std::isnan(t))
            return std::nullopt;
        f = TransitionEvaluate(memory, frame, result, t);
    }
    // lfs of the next real comes before each stfs, as listed.
    const uint32_t from[3] = { 68, 64, 72 };
    double next = Real(memory, entry + from[0]);
    for (uint32_t i = 0; i < 3; i++)
    {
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

// object_definition_flag_roll(r3 object, r4 record, r5 flag byte, f1
// unused) -> 1 when the byte ends set: byte set, the record's definition
// (+0 tag) +20 bit 0x1000, then byte = 0; slw(1, the object's s8 +154) &
// 0x800, the object definition's +248 bit 1 and r3 != record +12 -> v =
// game_difficulty_get_real_value(8, TLS 128 +16 == 1 ? s16 +332 : 1)
// (inlined), byte = 1; definition +20 bit 0x400 with record +4 bit 0x40
// -> 0. v above 0.0 (`ble`) -> the TLS 700 seed advanced x 0x19660D +
// 0x3C6EF35F (stored), r = its high half (std at frame +80) x 1/65535;
// r below v x 0.5 (`bge`: NaN keeps) -> byte = 0. __savegprlr_29 and the
// 128-byte frame recorded; f1 is left as on entry (the original leaves
// v) (name unconfirmed).
H3_REPLACE_STORES(82337DF0, object_definition_flag_roll, {
    if (ppc::FlushModeOn())
        return std::nullopt;
    uint32_t object = ctx.r3.u32, record = ctx.r4.u32, flag = ctx.r5.u32, sp = ctx.r1.u32, frame = sp - 128;
    StoreOverlay memory(stores);
    cseries::StoreRegister(memory, sp - 32, ctx.r29.u64);
    cseries::StoreRegister(memory, sp - 24, ctx.r30.u64);
    cseries::StoreRegister(memory, sp - 16, ctx.r31.u64);
    memory.Store32(sp - 8, uint32_t(ctx.lr));
    memory.Store32(frame, sp);
    uint32_t definition = Tag(memory, memory.Load32(record + 0));
    uint32_t data = memory.Load32(memory.Load32(objects::TlsSlot(ctx, kTlsObjects) + 68) + ((object << 4) & 0x000FFFF0) + 12);
    if (memory.Load8(flag) == 0)
        return 0u;
    uint32_t bits = memory.Load32(definition + 20);
    if ((bits & 0x1000) == 0)
        return 0u;
    memory.Store8(flag, 0);
    int32_t shift = int8_t(memory.Load8(data + 154));
    if ((objects::ShiftBit(uint32_t(shift)) & 0x800) == 0)
        return 0u;
    uint32_t objectDefinition = Tag(memory, memory.Load32(data + 0));
    if (((memory.Load32(objectDefinition + 248) >> 1) & 1) == 0)
        return 0u;
    if (object == memory.Load32(record + 12))
        return 0u;
    uint32_t globals128 = objects::TlsSlot(ctx, kTlsGlobals128);
    int32_t difficulty = memory.Load32(globals128 + 16) == 1 ? int16_t(memory.Load16(globals128 + 332)) : 1;
    // game_difficulty_get_real_value(8, difficulty) as the original reads.
    double value = double(objects::LoadFloat(kRealOne));
    uint32_t globals = memory.Load32(kGameGlobals);
    if (globals != 0 && memory.Load32(globals + 272) != 0 && memory.Load32(globals + 276) != 0)
    {
        int32_t level = int16_t(uint16_t(difficulty));
        level = level <= 0 ? 0 : level >= 3 ? 3 : level;
        value = Real(memory, memory.Load32(globals + 276) + uint32_t(8 * 4 + level) * 4);
    }
    memory.Store8(flag, 1);
    if ((bits & 0x400) != 0 && (memory.Load32(record + 4) & 0x40) != 0)
        memory.Store8(flag, 0);
    if (value > double(objects::LoadFloat(kRealZero)))
    {
        double chance = Single(value * double(objects::LoadFloat(kRealHalf)));
        if (std::isnan(chance))
            return std::nullopt;
        uint32_t seedAt = objects::TlsSlot(ctx, kTlsSeed);
        uint32_t seed = memory.Load32(seedAt) * 0x19660D + 0x3C6EF35F;
        memory.Store32(seedAt, seed);
        uint32_t random = seed >> 16;
        cseries::StoreRegister(memory, frame + 80, random);
        double r = Single(Single(double(random)) * double(objects::LoadFloat(kRealInverse65535)));
        if (r < chance)
            memory.Store8(flag, 0);
    }
    return memory.Load8(flag) != 0 ? 1u : 0u;
})

// property_owner_flag_mismatch(r3 state, r4, r5 node) -> r3 (see below):
// the node's +12 parent chain to its root (step cap); root byte +24 == 1
// and owner = root + s8 +16 not 0 -> r3 = property_list_find_2001(owner)
// (820FE330 as its native: frameless; the +76 / +80 list's 0x2001 +12
// value, -1 for none or 0); then the node's +0 record: +12 != 30 and its
// +8 word above 16 (a pointer) whose s8 +30 isn't -1 -> nothing; else
// (kind 30, +8 in [0, 16] or the -1 byte) state +12 NONE or not r3 ->
// state bytes +4 / +8 = 1. Otherwise r3 stays (root kind not 1) or is 0
// (no owner). LR and the 96-byte frame recorded (name unconfirmed).
H3_REPLACE_STORES(821BE2B8, property_owner_flag_mismatch, {
    constexpr uint32_t kMaxChain = 4096;
    constexpr int32_t kMaxEntries = 1 << 20;
    uint32_t state = ctx.r3.u32, node = ctx.r5.u32, sp = ctx.r1.u32;
    StoreOverlay memory(stores);
    memory.Store32(sp - 8, uint32_t(ctx.lr));
    memory.Store32(sp - 96, sp);
    uint32_t root = node;
    for (uint32_t steps = 0; memory.Load32(root + 12) != 0; steps++)
    {
        if (steps > kMaxChain)
            return std::nullopt;
        root = memory.Load32(root + 12);
    }
    if (memory.Load8(root + 24) != 1)
        return state;
    uint32_t owner = root + uint32_t(int32_t(int8_t(memory.Load8(root + 16))));
    if (owner == 0)
        return 0u;
    // property_list_find_2001(owner).
    int32_t count = int32_t(memory.Load32(owner + 80));
    if (count >= kMaxEntries)
        return std::nullopt;
    uint32_t list = memory.Load32(owner + 76), value = 0;
    for (int32_t i = 0; i < count; i++)
        if (memory.Load32(list + uint32_t(i) * 16) == 0x2001)
        {
            value = memory.Load32(list + uint32_t(i) * 16 + 12);
            break;
        }
    uint32_t result = value != 0 ? value : 0xFFFFFFFFu;
    uint32_t record = memory.Load32(node + 0);
    bool skip = false;
    if (memory.Load32(record + 12) != 30)
    {
        uint32_t word = memory.Load32(record + 8);
        if (word != 0 && word > 16)
            skip = int8_t(memory.Load8(word + 30)) != -1;
    }
    if (skip)
        return result;
    uint32_t current = memory.Load32(state + 12);
    if (current != 0xFFFFFFFF && current == result)
        return result;
    memory.Store8(state + 4, 1);
    memory.Store8(state + 8, 1);
    return result;
})

// tls204_fade_get(r3 index, r4 out) -> r3 as the original leaves it: out
// +4 = 0.0; TLS 204's s16 +4 not -1 (a global fade): out +8 = 1.0, +0 =
// 2, +12 .. +20 = the words at 0x827EA8D4 (r3 = the second); s16 +4 above
// 0 -> t = single(game tick (TLS 188 +12) - +0) / single(+4) (std's at
// frame +80 / +88), 0 for NaN / <= 0, 1 for >= 1 -> f = transition(5, t)
// (TransitionEvaluate, LR 0x82179324 / 0x82179338; r3 = 5), else f = 1.0;
// out +4 = f, or 1 - f when byte +6 is 0. Else index not NONE: entry = TLS
// 204 + 164 index + 52 with s16 +128 above 0 or byte +140 bit 0 -> out +0
// = s16 +24, +12 / +16 / +8 / +20 = +44 / +48 / +40 / +52 (r3 = +48);
// +28 above 0.0 -> f = transition(u16 +32, s16 +128 / +28) (std at frame
// +88; LR 0x8217941C; r3 = the function) x +36, else +36. The value is
// then stored clamped: >= 1 -> 1.0, not > 0 (NaN too) -> 0.0. LR and the
// 112-byte frame recorded; f1 left as on entry (the caller reloads it)
// (name unconfirmed).
H3_REPLACE_STORES(82179248, tls204_fade_get, {
    constexpr uint32_t kTlsGameTime = 188;
    constexpr uint32_t kFadeDefaults = 0x827EA8D4;
    if (ppc::FlushModeOn())
        return std::nullopt;
    uint32_t index = ctx.r3.u32, out = ctx.r4.u32, sp = ctx.r1.u32, frame = sp - 112;
    StoreOverlay memory(stores);
    memory.Store32(sp - 8, uint32_t(ctx.lr));
    memory.Store32(frame, sp);
    uint32_t tls = memory.Load32(ctx.r13.u32);
    uint32_t globals = memory.Load32(tls + kTlsEntries204);
    uint32_t zeroBits = objects::FloatRegisterBits(objects::Load32(kRealZero));
    uint32_t oneBits = objects::FloatRegisterBits(objects::Load32(kRealOne));
    double zero = double(objects::LoadFloat(kRealZero)), one = double(objects::LoadFloat(kRealOne));
    memory.Store32(out + 4, zeroBits);
    int32_t global = int16_t(memory.Load16(globals + 4));
    uint32_t result = index;
    double value;
    if (global != -1)
    {
        memory.Store32(out + 8, oneBits);
        uint32_t a = memory.Load32(kFadeDefaults + 0), b = memory.Load32(kFadeDefaults + 4), c = memory.Load32(kFadeDefaults + 8);
        result = b;
        memory.Store32(out + 0, 2);
        memory.Store32(out + 12, a);
        memory.Store32(out + 16, b);
        memory.Store32(out + 20, c);
        double f = one;
        if (global > 0)
        {
            int64_t elapsed = int32_t(memory.Load32(memory.Load32(tls + kTlsGameTime) + 12) - memory.Load32(globals + 0));
            cseries::StoreRegister(memory, frame + 80, uint64_t(int64_t(global)));
            cseries::StoreRegister(memory, frame + 88, uint64_t(elapsed));
            double ratio = Single(Single(double(elapsed)) / Single(double(global)));
            double t = zero;
            if (ratio > zero && ratio >= one)
                t = one;
            else if (ratio > zero)
                t = ratio;
            result = 5;
            f = TransitionEvaluate(memory, frame, 5, t);
        }
        memory.Store32(out + 4, SingleBits(f));
        if (memory.Load8(globals + 6) == 0)
            memory.Store32(out + 4, SingleBits(Single(one - f)));
        value = Real(memory, out + 4);
    }
    else
    {
        if (index == 0xFFFFFFFF)
            return index;
        uint32_t entry = index * 164 + globals + 52;
        uint32_t record = entry + 24;
        int32_t count = int16_t(memory.Load16(entry + 128));
        if (count <= 0 && (memory.Load8(entry + 140) & 1) == 0)
            return index;
        double duration = Real(memory, record + 4);
        uint32_t w20 = memory.Load32(record + 20), w24 = memory.Load32(record + 24), w16 = memory.Load32(record + 16),
                 w28 = memory.Load32(record + 28);
        memory.Store32(out + 0, uint32_t(int32_t(int16_t(memory.Load16(record + 0)))));
        memory.Store32(out + 12, w20);
        memory.Store32(out + 16, w24);
        memory.Store32(out + 8, w16);
        memory.Store32(out + 20, w28);
        result = w24;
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
                return std::nullopt;  // host NaN bits (rule 5)
            memory.Store32(out + 4, SingleBits(value));
        }
        else
        {
            value = Real(memory, record + 12);
            memory.Store32(out + 4, objects::FloatRegisterBits(memory.Load32(record + 12)));
        }
    }
    if (value > zero && value >= one)
        memory.Store32(out + 4, oneBits);
    else if (value > zero)
        memory.Store32(out + 4, objects::FloatRegisterBits(memory.Load32(out + 4)));
    else
        memory.Store32(out + 4, zeroBits);
    return result;
})
