// Small simulation state setters, third set (docs/ROADMAP.md 6.4;
// addresses 820A-8256): a random seed advanced for pending requests, an
// index range to bit mask, a weighted pick, bandwidth shares, a key table
// entry, event filters, default options, main loop flag resets, stream
// cursors, a hash table relocation and a few AI / object fields,
// decompiled as H3_REPLACE_STORES (replace.h). All but 820A6118 (LR, a
// 96-byte frame) are leaves; saved registers without a frame and red zone
// conversions are recorded. Float natives decline when the host is in
// flush mode and on NaN inputs. Reads that follow a store go through a
// StoreOverlay. Names are guesses ("name unconfirmed").

#include "cseries/call_frame.h"
#include "cseries/ppc_float.h"
#include "cseries/store_overlay.h"
#include "game/game_state_layout.h"
#include "guest_call.h"
#include "objects/object_reads.h"
#include "replace.h"

#include <algorithm>
#include <bit>
#include <cmath>
#include <cstdint>
#include <optional>

PPC_EXTERN_FUNC(sub_820807A0);  // game_globals_option_304_active
PPC_EXTERN_FUNC(sub_82280130);  // the last used entry of 16 (reads only)

namespace
{
    namespace objects = h3::native::objects;
    namespace ppc = h3::native::cseries::ppc;
    namespace tls = h3::native::game::tls;
    using h3::native::Call;
    using h3::native::cseries::PushFrame;
    using h3::native::cseries::Store64;
    using h3::native::cseries::StoreOverlay;
    using objects::FloatRegisterBits;
    using objects::Load16;
    using objects::Load32;
    using objects::Load8;
    using objects::Single;
    using objects::SingleBits;

    constexpr uint32_t kNone = 0xFFFFFFFF;
    constexpr uint32_t kDataOffset = 68;  // data array: the elements
    constexpr uint32_t kRandomSeedSlot = 700;

    // lis -32254 (0x82020000) + 9500 0.0, + 8700 1.0, + 11712 0.5, + 5400
    // more 2.0; lis -32256 + 2868: 1 / 65535.
    constexpr uint32_t kRealZero = 0x8202251C;
    constexpr uint32_t kRealOne = 0x820221FC;
    constexpr uint32_t kRealHalf = 0x82022DC0;
    constexpr uint32_t kRealTwo = 0x820242D8;
    constexpr uint32_t kRandomScale = 0x82000B34;
    constexpr uint32_t kKeyTable = 0x82F02E40;      // lis -32016 (0x82F00000) + 11840
    constexpr uint32_t kMainGlobals = 0x82948F78;   // lis -32107 (0x82950000) - 28808

    uint32_t RandomNext(uint32_t seed) { return seed * 0x0019660Du + 0x3C6EF35Fu; }

    // A game is running: globals, flashlights allowed (+63520), not
    // initializing (+0), a map loaded (+1).
    bool GameRunning(uint32_t globals)
    {
        return globals != 0 && Load8(globals + 63520) != 0 && Load8(globals) == 0 && Load8(globals + 1) != 0;
    }
}

// requests_random_seed_advance(r3 requests {+8 mask of 16, 116-byte
// entries with reals +28 / +32}) -> r3 as it came: in a running campaign,
// each set request steps the random seed n times: n = (+32 above 0.0: 1,
// below: 2, else 0) | (+28 above 0.0: 4, else 8). std r31 -8 (name
// unconfirmed).
H3_REPLACE_STORES(821B98B8, requests_random_seed_advance, {
    StoreOverlay memory(stores);
    Store64(memory, ctx.r1.u32 - 8, ctx.r31.u64);
    uint32_t globals = objects::TlsSlot(ctx, tls::kGameGlobals), requests = ctx.r3.u32;
    if (!GameRunning(globals) || Load32(globals + 16) != 1)
        return requests;
    uint32_t seedAddress = objects::TlsSlot(ctx, kRandomSeedSlot), seed = Load32(seedAddress), steps = 0;
    double zero = double(objects::LoadFloat(kRealZero));
    for (uint32_t i = 0; i < 16; i++)
    {
        if ((Load32(requests + 8) & (1u << i)) == 0)
            continue;
        double first = double(objects::LoadFloat(requests + i * 116 + 32)), second = double(objects::LoadFloat(requests + i * 116 + 28));
        uint32_t count = (first > zero ? 1u : first < zero ? 2u : 0u) | (second > zero ? 4u : 8u);
        steps += count;
        while (count-- != 0)
            seed = RandomNext(seed);
    }
    if (steps != 0)
        memory.Store32(seedAddress, seed);
    return requests;
})

// index_ranges_to_bits(r3 owner, r4 record, r5 bits, r6 first, r7 row, r8
// {pairs, count} ranges, r9 {indices, count}) -> whether either list has
// entries: for each pair of s16 bounds, the u16 values between those
// entries of the record's (+68, 32 bytes) table +24 (two per row) set
// their bits; so do the listed indices. Saves r26-r31 and LR without a
// frame (name unconfirmed).
H3_REPLACE_STORES(822AFF48, index_ranges_to_bits, {
    StoreOverlay memory(stores);
    uint32_t sp = ctx.r1.u32, bits = ctx.r5.u32, ranges = ctx.r8.u32, list = ctx.r9.u32;
    const PPCRegister* registers[] = { &ctx.r26, &ctx.r27, &ctx.r28, &ctx.r29, &ctx.r30, &ctx.r31 };
    for (uint32_t i = 0; i < 6; i++)
        Store64(memory, sp - 56 + i * 8, registers[i]->u64);
    memory.Store32(sp - 8, uint32_t(ctx.lr));
    uint32_t record = memory.Load32(ctx.r3.u32 + 68) + (ctx.r4.u32 << 5), row = ctx.r7.u32 * 2;
    uint32_t any = int32_t(memory.Load32(ranges + 4)) > 0 || int32_t(memory.Load32(list + 4)) > 0 ? 1 : 0;
    auto set = [&](uint32_t word, uint32_t bit) { memory.Store32(word, memory.Load32(word) | (1u << bit)); };
    for (int32_t i = 0; i < int32_t(memory.Load32(ranges + 4)); i += 2)
    {
        uint32_t pair = memory.Load32(ranges) + uint32_t(i) * 4, table = memory.Load32(record + 24);
        uint32_t low = uint32_t(int32_t(int16_t(memory.Load32(pair)))) + row + ctx.r6.u32;
        uint32_t high = uint32_t(int32_t(int16_t(memory.Load32(pair + 4)))) + row + ctx.r6.u32;
        int32_t from = memory.Load16(low * 2 + table), to = memory.Load16(high * 2 + table);
        for (int32_t value = from; value <= to; value++)
        {
            uint32_t index = memory.Load16((uint32_t(int32_t(int16_t(value))) + row) * 2 + memory.Load32(record + 24));
            set(bits + ((index >> 3) & 0x1FFFFFFC), index & 31);
        }
    }
    for (int32_t i = 0; i < int32_t(memory.Load32(list + 4)); i++)
    {
        int32_t index = int32_t(memory.Load32(memory.Load32(list) + uint32_t(i) * 4));
        set(bits + uint32_t(index >> 5) * 4, uint32_t(index) & 31);
    }
    return any;
})

// weighted_index_pick(r3 count, r4 entries (28 bytes, weight +24)) ->
// index: -1 for none, 0 for one without a roll, else the first whose
// running weight sum is at or past the roll x the total, or the last
// (name unconfirmed).
H3_REPLACE_STORES(82263AF8, weighted_index_pick, {
    int32_t count = ctx.r3.s32;
    if (count <= 1)
        return count == 1 ? 0u : kNone;
    if (ppc::FlushModeOn())
        return std::nullopt;
    StoreOverlay memory(stores);
    auto weight = [&](int32_t i) { return double(memory.LoadFloat(ctx.r4.u32 + uint32_t(i) * 28 + 24)); };
    double total = double(memory.LoadFloat(kRealZero)), running = total;
    for (int32_t i = 0; i < count; i++)
        total = Single(weight(i) + total);
    if (std::isnan(total))
        return std::nullopt;
    uint32_t seedAddress = objects::TlsSlot(ctx, kRandomSeedSlot), seed = RandomNext(memory.Load32(seedAddress));
    memory.Store32(seedAddress, seed);
    Store64(memory, ctx.r1.u32 - 16, seed >> 16);
    double roll = Single(Single(Single(double(seed >> 16)) * double(memory.LoadFloat(kRandomScale))) * total);
    for (int32_t i = 0; i < count; i++)
    {
        running = Single(weight(i) + running);
        if (!(roll > running) || i == count - 1)
            return uint32_t(i);
    }
    return kNone;
})

// bit_history_percentages(r3 session, r4 out a, r5 out b, r6 out c) ->
// session + 0x21D80: the share of set bits, in percent, of the 128-bit
// histories at +0x21D80 (a), the largest of those at +0x21D50 / +0x21D70
// (b) and of those at +0x21D40 / +0x21D60 (c). Saves r27-r31 and LR
// without a frame (name unconfirmed).
H3_REPLACE_STORES(823D91D0, bit_history_percentages, {
    StoreOverlay memory(stores);
    uint32_t sp = ctx.r1.u32, histories = ctx.r3.u32 + 0x20000 + 7488;
    const PPCRegister* registers[] = { &ctx.r27, &ctx.r28, &ctx.r29, &ctx.r30, &ctx.r31 };
    for (uint32_t i = 0; i < 5; i++)
        Store64(memory, sp - 48 + i * 8, registers[i]->u64);
    memory.Store32(sp - 8, uint32_t(ctx.lr));
    auto percent = [&](uint32_t address) {
        int set = 0;
        for (uint32_t i = 0; i < 16; i += 4)
            set += std::popcount(memory.Load32(address + i));
        return set * 100 / 128;
    };
    int first = percent(histories + 64), even = std::max({ 0, percent(histories), percent(histories + 32) });
    int odd = std::max({ 0, percent(histories + 16), percent(histories + 48) });
    memory.Store32(ctx.r4.u32, uint32_t(first));
    memory.Store32(ctx.r5.u32, uint32_t(odd));
    memory.Store32(ctx.r6.u32, uint32_t(even));
    return histories + 64;
})

// key_table_entry_set(r3 key record, r4 values) -> the entry's index or
// -1 (r3 as it came outside a running multiplayer game that records or
// plays; 0 when it doesn't): the 24-byte entry sub_82280130 finds in the
// table at 0x82F02E40 gets +0 / +4 = the values' +4 / +8, +12 = the key,
// byte +22 = 0, +23 = 1; table byte +396 = 0. LR and the 96-byte frame
// recorded (name unconfirmed).
H3_REPLACE_STORES(820A6118, key_table_entry_set, {
    StoreOverlay memory(stores);
    uint32_t key = ctx.r3.u32, values = ctx.r4.u32, globals = objects::TlsSlot(ctx, tls::kGameGlobals);
    PushFrame(memory, ctx, 32, 96);
    if (!GameRunning(globals) || Load32(globals + 16) != 2)
        return key;
    if ((Call(ctx, base, sub_820807A0) & 0xFF) == 0)
        return 0;
    uint32_t index = Call(ctx, base, sub_82280130, kKeyTable + 4);
    if (index != kNone)
    {
        uint32_t entry = kKeyTable + 4 + index * 24;
        memory.Store32(entry + 0, memory.Load32(values + 4));
        memory.Store32(entry + 4, memory.Load32(values + 8));
        memory.Store32(entry + 12, memory.Load32(key));
        memory.Store8(entry + 22, 0);
        memory.Store8(entry + 23, 1);
    }
    memory.Store8(kKeyTable + 396, 0);
    return index;
})

// event_filter_check(r3 out byte, r4 filter {+8 ids, +72 count}, r5 id) ->
// r3 as it came: 1, or 0 for eight fixed ids and the filter's own (name
// unconfirmed).
H3_REPLACE_STORES(82260998, event_filter_check, {
    const uint32_t fixed[] = { 13535u << 16 | 21652, 12280u << 16 | 49516, 12280u << 16 | 49517, 12280u << 16 | 49519,
        uint32_t(-21179) << 16 | 54337, 14577u << 16 | 10093, 22412u << 16 | 61264, 28301u << 16 | 5691 };
    uint32_t id = ctx.r5.u32, filter = ctx.r4.u32;
    stores.Store8(ctx.r3.u32, 1);
    bool blocked = std::find(std::begin(fixed), std::end(fixed), id) != std::end(fixed);
    if (blocked)
        stores.Store8(ctx.r3.u32, 0);
    int32_t count = int32_t(Load32(filter + 72));
    if (count > 0x10000)
        return std::nullopt;
    for (int32_t i = 0; i < count; i++)
        if (Load32(filter + 8 + uint32_t(i) * 4) == id)
        {
            stores.Store8(ctx.r3.u32, 0);
            break;
        }
    return ctx.r3.u32;
})

// player_traits_set_unchanged(r3 block (36 bytes)) -> r3 as it came: bytes
// +3, +4, +5, +7 = 5, +18 / +19 = -2, the rest 0 (name unconfirmed).
H3_REPLACE_STORES(82264088, player_traits_set_unchanged, {
    for (uint32_t i = 0; i < 36; i++)
    {
        uint8_t value = i == 3 || i == 4 || i == 5 || i == 7 ? 5 : i == 18 || i == 19 ? 0xFE : 0;
        if (i == 16 || i == 32 || i == 34)
            stores.Store16(ctx.r3.u32 + i++, 0);
        else
            stores.Store8(ctx.r3.u32 + i, value);
    }
    return ctx.r3.u32;
})

// main_pending_flags_clear() -> r3 as it came: of the main loop's globals,
// flag byte +77 with its word +92 = NONE, +78 with +96 = NONE, +82 with
// +100..+112 = 0, each only when set (name unconfirmed).
H3_REPLACE_STORES(821AA2E8, main_pending_flags_clear, {
    for (uint32_t i = 0; i < 2; i++)
        if (Load8(kMainGlobals + 77 + i) != 0)
        {
            stores.Store8(kMainGlobals + 77 + i, 0);
            stores.Store32(kMainGlobals + 92 + i * 4, kNone);
        }
    if (Load8(kMainGlobals + 82) != 0)
    {
        stores.Store8(kMainGlobals + 82, 0);
        for (uint32_t i = 100; i < 116; i += 4)
            stores.Store32(kMainGlobals + i, 0);
    }
    return ctx.r3.u32;
})

// stream_window_set(r3 stream, r4 out pair, r5 size) -> r3 as it came:
// +0x2ACD0 and out = {the word at +0x2ACC0, the size}, built in the red
// zone (name unconfirmed).
H3_REPLACE_STORES(821B2C28, stream_window_set, {
    StoreOverlay memory(stores);
    uint32_t sp = ctx.r1.u32, stream = ctx.r3.u32, size = ctx.r5.u32;
    uint32_t start = memory.Load32(stream + 0x2ACC0), rest = memory.Load32(stream + 0x2ACC4);
    memory.Store32(sp - 12, size);
    memory.Store32(sp - 8, start);
    memory.Store32(sp - 4, rest);
    memory.Store32(sp - 16, start);
    for (uint32_t to : { stream + 0x2ACD0, ctx.r4.u32 })
    {
        memory.Store32(to, start);
        memory.Store32(to + 4, size);
    }
    return stream;
})

// stream_window_advance(r3 stream, r4 out pair) -> r3 as it came: as
// above with the size up to the smaller of the filled end (+0x2ACC8 +
// +0x2ACCC) and the limit +0x2ACD8 (name unconfirmed).
H3_REPLACE_STORES(821B2C60, stream_window_advance, {
    StoreOverlay memory(stores);
    uint32_t sp = ctx.r1.u32, stream = ctx.r3.u32;
    uint32_t filled = memory.Load32(stream + 0x2ACCC) + memory.Load32(stream + 0x2ACC8);
    uint32_t end = std::min(filled, memory.Load32(stream + 0x2ACD8)), start = memory.Load32(stream + 0x2ACC0);
    memory.Store32(sp - 16, start);
    memory.Store32(sp - 12, end - start);
    for (uint32_t to : { stream + 0x2ACD0, ctx.r4.u32 })
    {
        memory.Store32(to, start);
        memory.Store32(to + 4, end - start);
    }
    return stream;
})

// tls716_byte_3878_set() -> r3 as it came: = 1 unless game globals s8 +20
// is 2 to 5 (name unconfirmed).
H3_REPLACE_STORES(82202E88, tls716_byte_3878_set, {
    int32_t kind = objects::LoadS8(objects::TlsSlot(ctx, tls::kGameGlobals) + 20);
    if (kind < 2 || kind > 5)
        stores.Store8(objects::TlsSlot(ctx, 716) + 3878, 1);
    return ctx.r3.u32;
})

// tls196_flag_4_set(r3 flags) -> r3: with 0x400 set, TLS 196 +9260 gets
// 0x10 (name unconfirmed).
H3_REPLACE_STORES(82219288, tls196_flag_4_set, {
    if ((ctx.r3.u32 & 0x400) != 0)
    {
        uint32_t flags = objects::TlsSlot(ctx, 196) + 9260;
        stores.Store32(flags, Load32(flags) | 0x10);
    }
    return ctx.r3.u32;
})

// delayed_index_add(r3 u16 index, f1 seconds) -> r3 as it came: the first
// free (0xFFFF) of TLS 184's four 6-byte entries (+8) gets the index and
// u16 +2 = minus the delay in ticks. Converts at -16 (name unconfirmed).
H3_REPLACE_STORES(8223F9F8, delayed_index_add, {
    uint32_t entries = objects::TlsSlot(ctx, 184) + 8, slot = 0;
    while (slot < 4 && Load16(entries + slot * 6) != 0xFFFF)
        slot++;
    if (slot == 4)
        return ctx.r3.u32;
    if (ppc::FlushModeOn() || std::isnan(ctx.f1.f64))
        return std::nullopt;
    StoreOverlay memory(stores);
    memory.Store16(entries + slot * 6, uint16_t(ctx.r3.u32));
    int32_t rate = objects::LoadS16(objects::TlsSlot(ctx, tls::kGameTimeGlobals) + 4);
    Store64(memory, ctx.r1.u32 - 16, uint64_t(int64_t(rate)));
    uint32_t ticks =
        uint32_t(objects::TruncateToInt32(Single(Single(double(rate)) * ctx.f1.f64 + double(objects::LoadFloat(kRealHalf)))));
    memory.Store32(ctx.r1.u32 - 16, ticks);
    memory.Store16(entries + slot * 6 + 2, uint16_t(0u - ticks));
    return ctx.r3.u32;
})

// hash_table_relocate(r3 table) -> r3 as it came: the table's element
// pointers (+32 buckets from +64, the free list +60, each element's next
// +8) move from the old element base +56 to the one behind the buckets,
// which becomes +56; elements are +40 + 12 bytes, +36 of them (name
// unconfirmed).
H3_REPLACE_STORES(82286FB0, hash_table_relocate, {
    StoreOverlay memory(stores);
    uint32_t table = ctx.r3.u32, stride = memory.Load32(table + 40) + 12;
    uint32_t buckets = memory.Load32(table + 32), elements = (buckets + 16) * 4 + table;
    if (stride == 0 || int32_t(buckets) > 0x100000 || int32_t(memory.Load32(table + 36)) > 0x100000)
        return std::nullopt;
    auto move = [&](uint32_t at) {
        uint32_t pointer = memory.Load32(at);
        if (pointer != 0)
            memory.Store32(at, (pointer - memory.Load32(table + 56)) / stride * stride + elements);
    };
    for (int32_t i = 0; i < int32_t(memory.Load32(table + 32)); i++)
        move(table + 64 + uint32_t(i) * 4);
    move(table + 60);
    for (int32_t i = 0; i < int32_t(memory.Load32(table + 36)); i++)
        move(elements + 8 + uint32_t(i) * stride);
    memory.Store32(table + 56, elements);
    return table;
})

// object_real_1704_set_one(r3 object) -> 1 (name unconfirmed).
H3_REPLACE_STORES(82382348, object_real_1704_set_one, {
    uint32_t headers = Load32(objects::TlsSlot(ctx, tls::kObjects) + kDataOffset);
    uint32_t data = Load32(headers + ((ctx.r3.u32 << 4) & 0x000FFFF0) + 12);
    stores.Store32(data + 1704, FloatRegisterBits(Load32(kRealOne)));
    return 1;
})

// tls108_wait_clear(r3 element) -> r3 as it came: +8 = 0; byte +29
// without bit 7 gets bits 6 and 7 (name unconfirmed).
H3_REPLACE_STORES(824FBDF0, tls108_wait_clear, {
    uint32_t element = Load32(objects::TlsSlot(ctx, 108) + kDataOffset) + (ctx.r3.u32 & 0xFFFF) * 1316;
    uint8_t flags = Load8(element + 29);
    stores.Store32(element + 8, 0);
    if ((flags & 0x80) == 0)
        stores.Store8(element + 29, uint8_t(0xC0 | (flags & 0x3F)));
    return ctx.r3.u32;
})

// record_real_36_copy(r3 to, r4 from) -> r3: +36 = the other's real +4
// (name unconfirmed).
H3_REPLACE_STORES(8252AC08, record_real_36_copy, {
    stores.Store32(ctx.r3.u32 + 36, FloatRegisterBits(Load32(ctx.r4.u32 + 4)));
    return ctx.r3.u32;
})

// behavior_state_byte_36_clear(r4 state) -> 1 (name unconfirmed).
H3_REPLACE_STORES(825404D8, behavior_state_byte_36_clear, {
    stores.Store8(ctx.r4.u32 + 36, 0);
    return 1;
})

// real_to_short_2(r5 from, r6 to) -> 1: u16 +2 = the real +4 truncated,
// through the red zone (-16) (name unconfirmed).
H3_REPLACE_STORES(82565048, real_to_short_2, {
    int32_t value = objects::TruncateToInt32(double(objects::LoadFloat(ctx.r5.u32 + 4)));
    stores.Store64(ctx.r1.u32 - 16, uint64_t(int64_t(value)));
    stores.Store16(ctx.r6.u32 + 2, uint16_t(value));
    return 1;
})

// look_order_initialize(r3 actor, r4 unit, r5 source, r6 order) -> 0 for
// the actor's own unit (+20) while it has a vehicle (+904), else 1: the
// order's u16 +6 bits 5-7 = 5, +8 = 0, reals +12 / +16 = the source's +4 /
// +8, u16 +2 = two seconds of ticks. Converts at -16 (name unconfirmed).
H3_REPLACE_STORES(82566708, look_order_initialize, {
    uint32_t actor = Load32(objects::TlsSlot(ctx, tls::kActors) + kDataOffset) + (ctx.r3.u32 & 0xFFFF) * 2700;
    if (ctx.r4.u32 == Load32(actor + 20) && Load32(actor + 904) != kNone)
        return 0;
    if (ppc::FlushModeOn())
        return std::nullopt;
    StoreOverlay memory(stores);
    uint32_t order = ctx.r6.u32, source = ctx.r5.u32, sp = ctx.r1.u32;
    memory.Store16(order + 6, uint16_t((memory.Load16(order + 6) & ~0xE0) | 0xA0));
    memory.Store16(order + 8, 0);
    memory.Store32(order + 12, FloatRegisterBits(memory.Load32(source + 4)));
    memory.Store32(order + 16, FloatRegisterBits(memory.Load32(source + 8)));
    int32_t rate = objects::LoadS16(objects::TlsSlot(ctx, tls::kGameTimeGlobals) + 4);
    Store64(memory, sp - 16, uint64_t(int64_t(rate)));
    uint32_t ticks = uint32_t(objects::TruncateToInt32(
        Single(Single(double(rate)) * double(objects::LoadFloat(kRealTwo)) + double(objects::LoadFloat(kRealHalf)))));
    memory.Store32(sp - 16, ticks);
    memory.Store16(order + 2, uint16_t(ticks));
    return 1;
})
