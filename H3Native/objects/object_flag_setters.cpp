// Small object state setters (docs/ROADMAP.md 6.4 simulation, objects;
// addresses 8234-8239): dropped target handles, a weapon's scaled tick
// byte, a flag test, device / unit block resets, decompiled as
// H3_REPLACE_STORES (replace.h). Objects are reached through TLS 168
// (16-byte headers, the data at +12). None calls anything; all are
// frameless (8234AC10 converts through the red zone, -16: recorded, and
// declines when the host is in flush mode). Names are guesses ("name
// unconfirmed").

#include "cseries/ppc_float.h"
#include "cseries/store_overlay.h"
#include "game/game_state_layout.h"
#include "objects/object_reads.h"
#include "replace.h"

#include <cstdint>
#include <optional>

namespace
{
    namespace objects = h3::native::objects;
    namespace ppc = h3::native::cseries::ppc;
    namespace tls = h3::native::game::tls;
    using h3::native::cseries::StoreOverlay;
    using objects::Load16;
    using objects::Load32;
    using objects::Load8;
    using objects::LoadFloat;
    using objects::LoadS16;
    using objects::Single;

    constexpr uint32_t kNone = 0xFFFFFFFF;
    constexpr uint32_t kDataOffset = 68;      // data array: the elements
    constexpr uint32_t kTypeBlock = 358;      // object: s16 offset of its type's block
    constexpr uint32_t kAnimationBlock = 336; // object: s16 offset of another block

    // lis -32127 (0x82810000) - 30808 + 3520; lis -32254 (0x82020000) + 11712 (0.5).
    constexpr uint32_t kTickScale = 0x82809568;
    constexpr uint32_t kRealHalf = 0x82022DC0;
    // lis -32134 (0x827A0000) - 11176: three 300-byte records.
    constexpr uint32_t kRecords300 = 0x8279D458;

    // The object's data as the originals read it: header by index, no checks.
    uint32_t ObjectData(const PPCContext& ctx, uint32_t object)
    {
        uint32_t headers = Load32(objects::TlsSlot(ctx, tls::kObjects) + kDataOffset);
        return Load32(headers + ((object << 4) & 0x000FFFF0) + 12);
    }

    // An s16 offset in the object's data, added to the data.
    uint32_t Block(uint32_t data, uint32_t field) { return data + uint32_t(int32_t(LoadS16(data + field))); }
}

// object_forget_target(r3 object, r4 handle) -> r3 as it came: +380 ==
// the handle -> +380 = NONE and u16 +384 = 0xFFFF; +388 == the handle ->
// NONE (name unconfirmed; projectiles keep their target there).
H3_REPLACE_STORES(82340DF0, object_forget_target, {
    uint32_t data = ObjectData(ctx, ctx.r3.u32), handle = ctx.r4.u32;
    if (Load32(data + 380) == handle)
    {
        stores.Store32(data + 380, kNone);
        stores.Store16(data + 384, 0xFFFF);
    }
    if (Load32(data + 388) == handle)
        stores.Store32(data + 388, kNone);
    return ctx.r3.u32;
})

// weapon_tick_byte_set(r3 object) -> r3 as it came: when game globals
// byte +20 is 4, data byte +383 = min(int(single(ticks per second) x
// [0x82809568] + 0.5), 255), signed (name unconfirmed).
H3_REPLACE_STORES(8234AC10, weapon_tick_byte_set, {
    if (Load8(objects::TlsSlot(ctx, tls::kGameGlobals) + 20) != 4)
        return ctx.r3.u32;
    if (ppc::FlushModeOn())
        return std::nullopt;
    int64_t rate = LoadS16(objects::TlsSlot(ctx, tls::kGameTimeGlobals) + 4);
    uint32_t data = ObjectData(ctx, ctx.r3.u32);
    stores.Store64(ctx.r1.u32 - 16, uint64_t(rate));
    double value = Single(Single(double(rate)) * double(LoadFloat(kTickScale)) + double(LoadFloat(kRealHalf)));
    int32_t ticks = objects::TruncateToInt32(value);
    stores.Store32(ctx.r1.u32 - 16, uint32_t(ticks));
    stores.Store8(data + 383, uint8_t(ticks < 255 ? ticks : 255));
    return ctx.r3.u32;
})

// object_flag_7_report(r3 object, r5 out byte) -> 1 and the byte = 1 when
// data flags +352 have 0x80, else (or for NONE) 0 (name unconfirmed).
H3_REPLACE_STORES(82358B60, object_flag_7_report, {
    if (ctx.r3.u32 == kNone || (Load32(ObjectData(ctx, ctx.r3.u32) + 352) & 0x80) == 0)
        return 0;
    stores.Store8(ctx.r5.u32, 1);
    return 1;
})

// object_byte_1714_clear(r3 object) -> r3 as it came (name unconfirmed).
H3_REPLACE_STORES(82385780, object_byte_1714_clear, {
    stores.Store8(ObjectData(ctx, ctx.r3.u32) + 1714, 0);
    return ctx.r3.u32;
})

// object_type_block_reset_two(r3 object) -> 1: the type block's u16 +8
// and +4 = 0 (name unconfirmed).
H3_REPLACE_STORES(8238A2C8, object_type_block_reset_two, {
    uint32_t block = Block(ObjectData(ctx, ctx.r3.u32), kTypeBlock);
    stores.Store16(block + 8, 0);
    stores.Store16(block + 4, 0);
    return 1;
})

// object_type_block_reset_five(r3 object) -> 1: as above, then bytes +10
// = 1, +11 = 0, +12 = 0 (name unconfirmed).
H3_REPLACE_STORES(8238B498, object_type_block_reset_five, {
    uint32_t block = Block(ObjectData(ctx, ctx.r3.u32), kTypeBlock);
    stores.Store16(block + 8, 0);
    stores.Store16(block + 4, 0);
    stores.Store8(block + 10, 1);
    stores.Store8(block + 11, 0);
    stores.Store8(block + 12, 0);
    return 1;
})

// object_type_block_mark_11(r3 object) -> 1: a type block whose first
// word is 11 gets byte +8 = 1 (name unconfirmed).
H3_REPLACE_STORES(823911F8, object_type_block_mark_11, {
    uint32_t block = Block(ObjectData(ctx, ctx.r3.u32), kTypeBlock);
    if (Load32(block) == 11)
        stores.Store8(block + 8, 1);
    return 1;
})

// object_record_flag_3_set(r3 object, r4 bool) -> r3 as it came: the
// block at s16 +336, its word +116 picks one of three 300-byte records
// (0x8279D458; above 2: nothing); with a count +56 above 0, byte +91 of
// block + record +52 + 176 gets or loses bit 3 (name unconfirmed).
H3_REPLACE_STORES(8235AF70, object_record_flag_3_set, {
    if (ctx.r3.u32 == kNone)
        return ctx.r3.u32;
    uint32_t block = Block(ObjectData(ctx, ctx.r3.u32), kAnimationBlock);
    uint32_t kind = Load32(block + 116);
    if (kind > 2)
        return ctx.r3.u32;
    uint32_t record = kRecords300 + kind * 300;
    if (int32_t(Load32(record + 56)) <= 0)
        return ctx.r3.u32;
    uint32_t target = Load32(record + 52) + block + 176;
    if (target == 0)
        return ctx.r3.u32;
    uint8_t flags = Load8(target + 91);
    stores.Store8(target + 91, (ctx.r4.u32 & 0xFF) != 0 ? uint8_t(flags | 8) : uint8_t(flags & 0xF7));
    return ctx.r3.u32;
})
