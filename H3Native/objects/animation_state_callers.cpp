// Animation-state record initializers and pair exports / comparisons
// that call their helpers (docs/ROADMAP.md 6.4, objects; addresses
// 820DB-82349), decompiled as H3_REPLACE_STORES (replace.h). Each inlines
// its callees as their natives compute them (objects/animation_state_calls.h:
// 820DB4C8 animation_state_record_clear, 820DD038
// animation_state_compare_16, 820DD0D0 animation_state_compare, 820DCDF0
// animation_state_export, all H3_REPLACE_STORES natives), which record
// the callees' frames from the registers as they are at each bl. Our own
// frames (LR, saved registers, back chain) are recorded. The comparisons
// and exports decline in flush mode as their callees do. Reads that
// follow a store go through a StoreOverlay. Names are guesses ("name
// unconfirmed").

#include "cseries/store_overlay.h"
#include "objects/animation_state_calls.h"
#include "objects/object_reads.h"
#include "replace.h"

#include <cstdint>
#include <optional>

namespace
{
    namespace calls = h3::native::objects::animation_calls;
    using h3::native::cseries::StoreOverlay;

    // A 64-bit register stored (std) through memory.
    void StoreRegister(StoreOverlay& memory, uint32_t address, uint64_t value)
    {
        memory.Store32(address, uint32_t(value >> 32));
        memory.Store32(address + 4, uint32_t(value));
    }

    // A frame address as the 64-bit register addi rN,r1,N builds (stwu
    // keeps r1's high word).
    uint64_t FrameRegister(const PPCContext& ctx, uint32_t address)
    {
        return (ctx.r1.u64 & 0xFFFFFFFF00000000ull) | address;
    }

    // The stores 820DBAD8 / 823497F8 make after 820DB4C8: the record's
    // head again (byte +15 = -1, +16 = 0, +0 / +4 NONE, u16 +8 / +10 -1,
    // +12 0, byte +14 0) and byte +17 = 0 (not playing).
    void ClearHeadStopped(StoreOverlay& memory, uint32_t record)
    {
        memory.Store8(record + 15, 0xFF);
        memory.Store8(record + 16, 0);
        memory.Store32(record + 0, 0xFFFFFFFF);
        memory.Store32(record + 4, 0xFFFFFFFF);
        memory.Store16(record + 8, 0xFFFF);
        memory.Store16(record + 10, 0xFFFF);
        memory.Store16(record + 12, 0);
        memory.Store8(record + 14, 0);
        memory.Store8(record + 17, 0);
    }
}

// animation_state_record_initialize(r3 record) -> r3 as it came: u16 +8
// / +10 = -1, +12 = 0, bytes +15 / +16 / +17 = -1 / 0 / 1, +0 / +4 NONE,
// u16 +8 / +10 / +12 again, byte +14 = 0, u16 +32 .. +38 = -1, +44 / +46 /
// +48 = 0, byte +50 = 0, then falls through into 820DB4C8 (name
// unconfirmed).
H3_REPLACE_STORES(820DB468, animation_state_record_initialize, {
    uint32_t record = ctx.r3.u32;
    StoreOverlay memory(stores);
    memory.Store16(record + 8, 0xFFFF);
    memory.Store16(record + 10, 0xFFFF);
    memory.Store16(record + 12, 0);
    memory.Store8(record + 15, 0xFF);
    memory.Store8(record + 16, 0);
    memory.Store8(record + 17, 1);
    memory.Store32(record + 0, 0xFFFFFFFF);
    memory.Store32(record + 4, 0xFFFFFFFF);
    memory.Store16(record + 8, 0xFFFF);
    memory.Store16(record + 10, 0xFFFF);
    memory.Store16(record + 12, 0);
    memory.Store8(record + 14, 0);
    for (uint32_t offset = 32; offset <= 38; offset += 2)
        memory.Store16(record + offset, 0xFFFF);
    memory.Store16(record + 44, 0);
    memory.Store16(record + 46, 0);
    memory.Store16(record + 48, 0);
    memory.Store8(record + 50, 0);
    calls::StateRecordClear(memory, record);
    return record;
})

// animation_state_record_clear_stopped(r3 record) -> r3 as it came: LR
// and the 96-byte frame recorded; 820DB4C8, then the head cleared again
// with byte +17 = 0 (ClearHeadStopped) (name unconfirmed).
H3_REPLACE_STORES(820DBAD8, animation_state_record_clear_stopped, {
    uint32_t record = ctx.r3.u32, sp = ctx.r1.u32;
    StoreOverlay memory(stores);
    memory.Store32(sp - 8, uint32_t(ctx.lr));
    memory.Store32(sp - 96, sp);
    calls::StateRecordClear(memory, record);
    ClearHeadStopped(memory, record);
    return record;
})

// animation_state_pair_clear_stopped(r3 pair) -> r3 as it came: LR, r31
// at -16 and the 96-byte frame recorded; for the record at +52, then the
// one at +0: 820DB4C8 and ClearHeadStopped (name unconfirmed).
H3_REPLACE_STORES(823497F8, animation_state_pair_clear_stopped, {
    uint32_t pair = ctx.r3.u32, sp = ctx.r1.u32;
    StoreOverlay memory(stores);
    memory.Store32(sp - 8, uint32_t(ctx.lr));
    StoreRegister(memory, sp - 16, ctx.r31.u64);
    memory.Store32(sp - 96, sp);
    calls::StateRecordClear(memory, pair + 52);
    ClearHeadStopped(memory, pair + 52);
    calls::StateRecordClear(memory, pair);
    ClearHeadStopped(memory, pair);
    return pair;
})

// animation_state_pair_export(r3 pair, r4 out) -> the second 820DCDF0's
// result: LR, r30 / r31 at -24 / -16 and the 112-byte frame recorded.
// 820DCDF0(pair, out +60), 820DCDF0(pair +52, out +16), then out +0 ..
// +12 = pair +132 .. +144 (name unconfirmed).
H3_REPLACE_STORES(820DCD80, animation_state_pair_export, {
    uint32_t pair = ctx.r3.u32, out = ctx.r4.u32, sp = ctx.r1.u32, frame = sp - 112;
    StoreOverlay memory(stores);
    memory.Store32(sp - 8, uint32_t(ctx.lr));
    StoreRegister(memory, sp - 24, ctx.r30.u64);
    StoreRegister(memory, sp - 16, ctx.r31.u64);
    memory.Store32(frame, sp);
    PPCContext call = ctx;
    call.r1.u64 = FrameRegister(ctx, frame);
    call.r30.u64 = ctx.r3.u64;
    call.r31.u64 = ctx.r4.u64;
    call.lr = 0x820DCDA4;
    call.r3.u64 = ctx.r3.u64;
    call.r4.u64 = ctx.r4.u64 + 60;
    if (!calls::StateExport(memory, call))
        return std::nullopt;
    call.lr = 0x820DCDB0;
    call.r3.u64 = ctx.r3.u64 + 52;
    call.r4.u64 = ctx.r4.u64 + 16;
    std::optional<uint32_t> result = calls::StateExport(memory, call);
    if (!result)
        return std::nullopt;
    for (uint32_t i = 0; i < 16; i += 4)
        memory.Store32(out + i, memory.Load32(pair + 132 + i));
    return *result;
})

// animation_state_pair_equal(r3 a, r4 b, r5 out flags) -> bool:
// __savegprlr_29 and the 128-byte frame recorded. 820DD038(frame +80,
// a, b) -> out +0; 820DD0D0(frame +80, a +60, b +60) -> out +8;
// 820DD0D0(frame +80, a +16, b +16) -> out +4; r3 = all three 0 (name
// unconfirmed).
H3_REPLACE_STORES(820DD308, animation_state_pair_equal, {
    uint32_t a = ctx.r3.u32, b = ctx.r4.u32, out = ctx.r5.u32, sp = ctx.r1.u32, frame = sp - 128;
    StoreOverlay memory(stores);
    StoreRegister(memory, sp - 32, ctx.r29.u64);
    StoreRegister(memory, sp - 24, ctx.r30.u64);
    StoreRegister(memory, sp - 16, ctx.r31.u64);
    memory.Store32(sp - 8, uint32_t(ctx.lr));
    memory.Store32(frame, sp);
    uint32_t flags = frame + 80;
    calls::StateCompare16(memory, flags, a, b);
    memory.Store32(out + 0, memory.Load32(flags));
    PPCContext call = ctx;
    call.r1.u64 = FrameRegister(ctx, frame);
    call.r29.u64 = ctx.r4.u64;
    call.r30.u64 = ctx.r3.u64;
    call.r31.u64 = ctx.r5.u64;
    call.r3.u64 = FrameRegister(ctx, flags);
    call.lr = 0x820DD34C;
    call.r4.u64 = ctx.r3.u64 + 60;
    call.r5.u64 = ctx.r4.u64 + 60;
    if (!calls::StateCompare(memory, call))
        return std::nullopt;
    memory.Store32(out + 8, memory.Load32(flags));
    call.lr = 0x820DD368;
    call.r4.u64 = ctx.r3.u64 + 16;
    call.r5.u64 = ctx.r4.u64 + 16;
    if (!calls::StateCompare(memory, call))
        return std::nullopt;
    uint32_t first = memory.Load32(out + 0);
    uint32_t last = memory.Load32(flags);
    memory.Store32(out + 4, last);
    return first == 0 && memory.Load32(out + 8) == 0 && last == 0 ? 1u : 0u;
})
