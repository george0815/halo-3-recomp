// Very small functions without stores of their own (docs/ROADMAP.md 6.3 /
// 6.4; all over the game's code): constants, fields, comparisons for sorts
// and searches, bits of numbers. Decompiled with H3_REPLACE_INT (replace.h);
// those that leave an argument on the stack as H3_REPLACE_STORES. Names are
// guesses ("name unconfirmed").

#include "cseries/store_overlay.h"
#include "objects/object_reads.h"
#include "replace.h"

#include <cstdint>
#include <cstring>
#include <optional>

namespace
{
    namespace objects = h3::native::objects;
    using h3::native::cseries::StoreOverlay;
    using objects::Load16;
    using objects::Load32;
    using objects::Load8;

    constexpr uint32_t kNone = 0xFFFFFFFF;
    constexpr uint32_t kRealZero = 0x8202251C;  // lis -32254 + 9500: 0.0
    // String ids of the same kind: 0x10000 + a number.
    constexpr uint32_t kStringSet = 0x10000;

    double Real(uint32_t address) { return double(objects::LoadFloat(address)); }
}

// game_type_is_4() -> whether the game globals' (TLS 128) byte +20 is 4.
H3_REPLACE_INT(820A7860, game_globals_type_is_4, { return Load8(objects::TlsSlot(ctx, 128) + 20) == 4 ? 1u : 0u; })

// behavior_wait_result(r4 state) -> -1 while its byte +36 is set, else -2.
H3_REPLACE_INT(820D2C50, behavior_wait_result, { return Load8(ctx.r4.u32 + 36) != 0 ? kNone : uint32_t(-2); })

// int_to_long(r4) -> r4 sign-extended to 64 bits.
H3_REPLACE_INT64(82101958, int_to_long, { return uint64_t(int64_t(ctx.r4.s32)); })

// byte_4_is_zero(r3 record).
H3_REPLACE_INT(821037B8, byte_4_is_zero, { return Load8(ctx.r3.u32 + 4) == 0 ? 1u : 0u; })

// queue_is_full(r3 queue) -> one more than its count (+20) reaches +12.
H3_REPLACE_INT(82107328, queue_is_full, {
    return int32_t(Load32(ctx.r3.u32 + 20) + 1) >= int32_t(Load32(ctx.r3.u32 + 12)) ? 1u : 0u;
})

// words_equal(r3, r4).
H3_REPLACE_INT(8211C3D0, words_equal, { return ctx.r3.u32 == ctx.r4.u32 ? 1u : 0u; })

// Constants: an element's size, none, a behavior's result, string ids.
H3_REPLACE_INT(821C1248, element_size_48, { return 48u; })
H3_REPLACE_INT(821C1258, none_get, { return kNone; })
H3_REPLACE_INT(82572E60, behavior_result_done, { return uint32_t(-2); })
H3_REPLACE_INT(824C6BC8, string_id_690, { return kStringSet | 690; })
H3_REPLACE_INT(824C6BE8, string_id_699, { return kStringSet | 699; })
H3_REPLACE_INT(824C6BA8, string_id_707_or_712, { return kStringSet | ((ctx.r4.u32 & 0xFF) != 0 ? 707u : 712u); })

// short_table_bytes(r3 count) -> 4 bytes for each (u16).
H3_REPLACE_INT(821F19C8, short_table_bytes, { return uint32_t(Load16(ctx.r3.u32)) * 4; })

// Comparisons for tables: equal words; a key below (-1), at (0) or above (1)
// an entry's; the difference; the larger real first; a real +4 in order.
H3_REPLACE_INT(821F19D8, entry_words_equal, { return Load32(ctx.r3.u32) == Load32(ctx.r4.u32) ? 1u : 0u; })
H3_REPLACE_INT(821F2678, key_compare, {
    uint32_t key = ctx.r3.u32, entry = Load32(ctx.r4.u32);
    return key < entry ? kNone : key == entry ? 0u : 1u;
})
H3_REPLACE_INT(82337698, entry_words_compare, { return Load32(ctx.r3.u32) - Load32(ctx.r4.u32); })
H3_REPLACE_INT(82336BA0, entry_reals_compare_descending, { return Real(ctx.r3.u32) > Real(ctx.r4.u32) ? 1u : kNone; })
H3_REPLACE_INT(82562860, entry_reals_compare, { return Real(ctx.r3.u32 + 4) < Real(ctx.r4.u32 + 4) ? 1u : kNone; })

// handle_or_flagged_index(r3 record, r4 index) -> +12 when its byte +3 is
// set, else the index | 0x4000.
H3_REPLACE_INT(821F9E48, handle_or_flagged_index, {
    return Load8(ctx.r3.u32 + 3) != 0 ? Load32(ctx.r3.u32 + 12) : ctx.r4.u32 | 0x4000;
})

// node_region_count(r3 object_regions_by_node's result, r4 node or NONE).
H3_REPLACE_INT(822503E8, node_region_count, {
    uint32_t node = ctx.r4.u32;
    return Load32(ctx.r3.u32 + (node == kNone ? 17476 : (node + 1) * 68));
})

// Fields: s8 +26; +6040; u16 +4 of the fourth argument; the addresses of
// parts at +212 and +200.
H3_REPLACE_INT(8225F028, record_byte_26_get, { return uint32_t(int32_t(int8_t(Load8(ctx.r3.u32 + 26)))); })
H3_REPLACE_INT(824E9020, record_word_6040_get, { return Load32(ctx.r3.u32 + 6040); })
H3_REPLACE_INT(824FD378, fourth_argument_short_4_get, { return uint32_t(Load16(ctx.r6.u32 + 4)); })
H3_REPLACE_INT(824E6578, record_part_212, { return ctx.r3.u32 + 212; })
H3_REPLACE_INT(824E8138, record_part_200, { return ctx.r3.u32 + 200; })

// Whether a record's (r4) real at +16 / +24 is above 0.0.
H3_REPLACE_INT(82557BD0, record_real_16_is_positive, { return Real(ctx.r4.u32 + 16) > Real(kRealZero) ? 1u : 0u; })
H3_REPLACE_INT(82557C38, record_real_24_is_positive, { return Real(ctx.r4.u32 + 24) > Real(kRealZero) ? 1u : 0u; })

// count_2_mode(r6 record) -> 2 when its s16 +2 is above 0, else 0.
H3_REPLACE_INT(82565068, count_2_mode, { return int16_t(Load16(ctx.r6.u32 + 2)) > 0 ? 2u : 0u; })

// double_exponent_get(f1) -> its exponent (frexp's). Its home (sp + 16)
// recorded.
H3_REPLACE_STORES(820C44D0, double_exponent_get, {
    uint64_t bits;
    double value = ctx.f1.f64;
    std::memcpy(&bits, &value, sizeof(bits));
    stores.Store64(ctx.r1.u32 + 16, bits);
    return uint32_t(int32_t(int16_t(uint16_t((bits >> 52 & 0x7FF) - 1022))));
})

// handle_type_offset(r3) -> 4 x its byte 1. Its home (sp + 20) recorded.
H3_REPLACE_STORES(8211C3C0, handle_type_offset, {
    stores.Store32(ctx.r1.u32 + 20, ctx.r3.u32);
    return (ctx.r3.u32 >> 16 & 0xFF) * 4;
})

// high_short_get(r3) -> its upper half, signed. Its home recorded.
H3_REPLACE_STORES(8224DF70, high_short_get, {
    stores.Store32(ctx.r1.u32 + 20, ctx.r3.u32);
    return uint32_t(ctx.r3.s32 >> 16);
})

// high_short_make(r3) -> the short as an upper half. sp - 16 recorded.
H3_REPLACE_STORES(8224DF80, high_short_make, {
    stores.Store32(ctx.r1.u32 - 16, ctx.r3.u32 << 16);
    return ctx.r3.u32 << 16;
})

// int_to_real_bits(r3) -> the bits of the number as a real. sp - 16
// recorded.
H3_REPLACE_STORES(8224DED8, int_to_real_bits, {
    StoreOverlay memory(stores);
    uint32_t bits = objects::SingleBits(objects::Single(double(ctx.r3.s32)));
    memory.Store32(ctx.r1.u32 - 12, ctx.r3.u32);
    memory.Store32(ctx.r1.u32 - 16, bits);
    return bits;
})
