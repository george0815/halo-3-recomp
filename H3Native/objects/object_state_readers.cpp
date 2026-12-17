// States of bipeds, parts of animations, comparisons of sounds and entries
// and other small questions (docs/ROADMAP.md 6.3 readers; addresses 8238-
// 8239, 824A-8257). Decompiled with H3_REPLACE_INT (replace.h); those that
// leave a number on the stack as H3_REPLACE_STORES. Names are guesses
// ("name unconfirmed").

#include "cseries/ppc_float.h"
#include "game/game_state_layout.h"
#include "guest_call.h"
#include "objects/object_reads.h"
#include "replace.h"

#include <cmath>
#include <cstdint>
#include <optional>

PPC_EXTERN_FUNC(sub_8209A080);  // object_get_origin
PPC_EXTERN_FUNC(sub_820A0538);  // object_channel_plays
PPC_EXTERN_FUNC(sub_820AC748);  // object_try_and_get
PPC_EXTERN_FUNC(sub_820B7FD8);  // the squared distance of two positions

namespace
{
    namespace objects = h3::native::objects;
    namespace ppc = h3::native::cseries::ppc;
    namespace tls = h3::native::game::tls;
    using h3::native::Call;
    using h3::native::GuestFrame;
    using objects::Load16;
    using objects::Load32;
    using objects::Load8;
    using objects::Single;

    constexpr uint32_t kNone = 0xFFFFFFFF;

    double Real(uint32_t address) { return double(objects::LoadFloat(address)); }
    int32_t Short(uint32_t address) { return int16_t(Load16(address)); }
    int32_t Byte(uint32_t address) { return int8_t(Load8(address)); }
    uint32_t Header(const PPCContext& ctx, uint32_t object)
    {
        return Load32(objects::TlsSlot(ctx, tls::kObjects) + 68) + ((object << 4) & 0x000FFFF0);
    }
    uint32_t Data(const PPCContext& ctx, uint32_t object) { return Load32(Header(ctx, object) + 12); }
    uint32_t Biped(const PPCContext& ctx)
    {
        uint32_t data = Data(ctx, ctx.r3.u32);
        return data + uint32_t(Short(data + 358));
    }
}

// biped_jump_kind_get(r3 biped) -> s8 +24 of its state (s16 +358).
H3_REPLACE_INT(82389F48, biped_jump_kind_get, { return uint32_t(Byte(Biped(ctx) + 24)); })

// biped_state_allows(r3 biped, r5 what) -> bool: 1 by its state's byte +28,
// nothing else.
H3_REPLACE_INT(8238C100, biped_state_allows, { return ctx.r5.u32 == 1 && Load8(Biped(ctx) + 28) != 0 ? 1u : 0u; })

// ease_in_out_get(r3 record) -> f1: how far its ticks (byte +14) are in a
// short time, eased. The ticks (sp - 16) recorded.
H3_REPLACE_STORES_FLOAT(82394B78, ease_in_out_get, {
    ppc::FlushModeOff flushModeOff(ctx);
    uint32_t ticks = Load8(ctx.r3.u32 + 14);
    stores.Store64(ctx.r1.u32 - 16, ticks);
    double seconds = Single(double(ticks) * Real(objects::TlsSlot(ctx, tls::kGameTimeGlobals) + 8));
    if (!(seconds < Real(0x820271B8)))  // lis -32254 + 29112
        return 1.0f;
    double part = Single(seconds * Real(0x820586F8));  // lis -32250 - 30984
    double eased = part < 0.5 ? Single(-(part * 2.0 - 1.0)) : Single(Single(part - 0.5) * 2.0);
    return float(Single(Single(eased + 1.0) * 0.5));
})

// definition_list_tag_get(r3 list, r4 index, r5 bool) -> the tag (+88) of
// its entry's (20 bytes, +16) definition: those with a flag 2 or 4, or
// those without; NONE for the others, 0 without a definition.
H3_REPLACE_INT(824A3998, definition_list_tag_get, {
    uint32_t tag = Load32(ctx.r3.u32 + ctx.r4.u32 * 20 + 16);
    if (tag == kNone)
        return 0;
    uint32_t definition = objects::RawTagAddress(tag);
    return ((Load16(definition) & 6) != 0) == ((ctx.r5.u32 & 0xFF) != 0) ? Load32(definition + 88) : kNone;
})

// unit_get_controlled(r3 object, r4 bool) -> what a unit drives (+668, when
// asked) or sits in (+664), itself without; NONE when it isn't a unit.
H3_REPLACE_INT(824F8F38, unit_get_controlled, {
    uint32_t object = ctx.r3.u32, second = ctx.r4.u32 & 0xFF;
    uint32_t data = object != kNone ? Call(ctx, base, sub_820AC748, object, 4099u) : 0;
    if (data == 0)
        return kNone;
    if (second != 0 && Load32(data + 668) != kNone)
        return Load32(data + 668);
    return Load32(data + 664) != kNone ? Load32(data + 664) : object;
})

// user_record_find(r3 id) -> the first of TLS 388's four (44 bytes) with
// it, or 0.
H3_REPLACE_INT(824FAD58, user_record_find, {
    uint32_t record = objects::TlsSlot(ctx, 388);
    for (uint32_t i = 0; i < 4; i++, record += 44)
        if (Load32(record) == ctx.r3.u32)
            return record;
    return 0;
})

// entries_compare_by_distance(r3, r4) -> -1 when the first is further (+8),
// 1 when nearer; as far: -1 when only the second has no object (+12).
H3_REPLACE_INT(82555960, entries_compare_by_distance, {
    uint32_t a = ctx.r3.u32, b = ctx.r4.u32;
    double first = Real(a + 8), second = Real(b + 8);
    if (first > second)
        return kNone;
    if (first < second)
        return 1;
    return Load32(a + 12) != kNone && Load32(b + 12) == kNone ? kNone : 1u;
})

// record_older_than_30_seconds(r3 record) -> 0 once its time (+4) is that
// long ago, else -1. The ticks (sp - 16) recorded.
H3_REPLACE_STORES(82557B58, record_older_than_30_seconds, {
    ppc::FlushModeOff flushModeOff(ctx);
    uint32_t time = objects::TlsSlot(ctx, tls::kGameTimeGlobals);
    int32_t ticks = int32_t(Load32(time + 12) - Load32(ctx.r3.u32 + 4));
    stores.Store64(ctx.r1.u32 - 16, uint64_t(int64_t(ticks)));
    return Single(Single(double(ticks)) * Real(time + 8)) > Real(0x8202AF7C) ? 0u : kNone;
})

// Choices by a record's reals (r5) +12 and +24: without the first by flag 1
// of u16 +2 (r3); else 2 without the second, or -1.
H3_REPLACE_INT(82557BA8, choice_by_first_real,
    { return Real(ctx.r5.u32 + 12) == 0.0 ? uint32_t(Load16(ctx.r3.u32 + 2) & 1) : kNone; })
H3_REPLACE_INT(82557BF8, choice_by_both_reals, {
    if (Real(ctx.r5.u32 + 12) == 0.0)
        return uint32_t(Load16(ctx.r3.u32 + 2) & 1);
    return Real(ctx.r5.u32 + 24) == 0.0 ? 2u : kNone;
})

// firing_points_compare(r3, r4 indices) -> whether the first of two
// 136-byte entries is better: byte +76 clear, byte +77 set, the lower sum
// of +88 and +92.
H3_REPLACE_INT(82561748, firing_points_compare, {
    ppc::FlushModeOff flushModeOff(ctx);
    uint32_t entries = Load32(0x828C495C), a = entries + ctx.r3.u32 * 136, b = entries + ctx.r4.u32 * 136;
    if (Load8(a + 76) != Load8(b + 76))
        return Load8(a + 76) == 0 ? 1u : 0u;
    if (Load8(a + 77) != Load8(b + 77))
        return Load8(a + 77) != 0 ? 1u : 0u;
    return Single(Real(a + 92) + Real(a + 88)) < Single(Real(b + 92) + Real(b + 88)) ? 1u : 0u;
})

// object_plays_animation_1(r4 object) -> 2 when it does, else 0.
H3_REPLACE_INT(82565088, object_plays_animation_1,
    { return (Call(ctx, base, sub_820A0538, ctx.r4.u32, 1u) & 0xFF) != 0 ? 2u : 0u; })

// object_left_area(r4 object, r6 area) -> 2 further than the area's radius
// (+24) from its point (+8), else 0.
H3_REPLACE_INT(825678A8, object_left_area, {
    ppc::FlushModeOff flushModeOff(ctx);
    uint32_t area = ctx.r6.u32;
    GuestFrame buffer(ctx, base, 16);
    Call(ctx, base, sub_8209A080, ctx.r4.u32, buffer.Address(0));
    Call(ctx, base, sub_820B7FD8, area + 8, buffer.Address(0));
    return Single(std::sqrt(ctx.f1.f64)) > Real(area + 24) ? 2u : 0u;
})

// object_permitted_in(r3 object, r4 bit, r5 {u16 count, u16 first} or
// NONE) -> bool: the bit of the object's definition in those of the
// scenario's lists (+1156, 12 bytes: tag, two words).
H3_REPLACE_INT(82577E80, object_permitted_in, {
    if (ctx.r5.u32 == kNone)
        return 1;
    uint32_t tag = Load32(Data(ctx, ctx.r3.u32)), count = ctx.r5.u32 >> 16, bit = ctx.r4.u32;
    uint32_t entry = Load32(Load32(0x827CFF08) + 1156) + (ctx.r5.u32 & 0xFFFF) * 12;
    for (uint32_t i = 0; i < count; i++, entry += 12)
        if (Load32(entry) == tag)
            return Load32(entry + uint32_t((int32_t(bit) >> 5) + 1) * 4) >> (bit & 31) & 1u;
    return 0;
})
