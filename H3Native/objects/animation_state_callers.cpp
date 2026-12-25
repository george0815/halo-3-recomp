// The state of an animation that plays: setting it back, copying it, and comparing two.
//
// An object has two at the same time (a "pair"): the one that plays, and behind it (+52) the one that it comes from and
// that fades out.
//
// These versions keep what they want to change in "stores", and it is written at the end. The original calls small
// functions that are ported already; their code is in objects/animation_state_calls.h.
// H3Native/README.md explains how to read these functions; names are guesses.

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

    // Stores a register: 64 bits, the upper half first
    void StoreRegister(StoreOverlay& memory, uint32_t address, uint64_t value)
    {
        // A register has 64 bits: two words
        memory.Store32(address, uint32_t(value >> 32));
        memory.Store32(address + 4, uint32_t(value));
    }

    // The address of something on the console's stack, the way a console register holds it: registers have 64 bits,
    // and the upper half stays what it is in the stack register
    uint64_t FrameRegister(const PPCContext& ctx, uint32_t address)
    {
        return (ctx.r1.u64 & 0xFFFFFFFF00000000ull) | address;
    }

    // The same once more, and the note that it is stopped
    void ClearHeadStopped(StoreOverlay& memory, uint32_t record)
    {
        // Nothing plays: numbers are NONE, times 0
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

// Sets the state of an animation up for the first time: nothing plays.
//   In:  r3 state (52 bytes)
//   Out: r3 as it came
// (name unconfirmed)
H3_REPLACE_STORES(820DB468, animation_state_record_initialize, {
    uint32_t record = ctx.r3.u32;
    StoreOverlay memory(stores);
    // No animation is chosen (-1), and it is at the beginning
    memory.Store16(record + 8, 0xFFFF);
    memory.Store16(record + 10, 0xFFFF);
    memory.Store16(record + 12, 0);
    memory.Store8(record + 15, 0xFF);
    memory.Store8(record + 16, 0);
    memory.Store8(record + 17, 1);
    // The original sets some of them twice; so do we
    memory.Store32(record + 0, 0xFFFFFFFF);
    memory.Store32(record + 4, 0xFFFFFFFF);
    memory.Store16(record + 8, 0xFFFF);
    memory.Store16(record + 10, 0xFFFF);
    memory.Store16(record + 12, 0);
    memory.Store8(record + 14, 0);
    // Which event comes next? None
    for (uint32_t offset = 32; offset <= 38; offset += 2)
        memory.Store16(record + offset, 0xFFFF);
    memory.Store16(record + 44, 0);
    memory.Store16(record + 46, 0);
    memory.Store16(record + 48, 0);
    memory.Store8(record + 50, 0);
    calls::StateRecordClear(memory, record);
    return record;
})

// Clears the state of an animation, and notes that it is stopped.
//   In:  r3 state
//   Out: r3 as it came
// (name unconfirmed)
H3_REPLACE_STORES(820DBAD8, animation_state_record_clear_stopped, {
    uint32_t record = ctx.r3.u32, sp = ctx.r1.u32;
    StoreOverlay memory(stores);
    // What the original function leaves on the stack
    memory.Store32(sp - 8, uint32_t(ctx.lr));
    memory.Store32(sp - 96, sp);
    calls::StateRecordClear(memory, record);
    ClearHeadStopped(memory, record);
    return record;
})

// Clears the states of both animations of an object, and notes that they are stopped.
//   In:  r3 pair
//   Out: r3 as it came
// (name unconfirmed)
H3_REPLACE_STORES(823497F8, animation_state_pair_clear_stopped, {
    uint32_t pair = ctx.r3.u32, sp = ctx.r1.u32;
    StoreOverlay memory(stores);
    // What the original function leaves on the stack
    memory.Store32(sp - 8, uint32_t(ctx.lr));
    StoreRegister(memory, sp - 16, ctx.r31.u64);
    memory.Store32(sp - 96, sp);
    // First the one that fades out, then the one that plays
    calls::StateRecordClear(memory, pair + 52);
    ClearHeadStopped(memory, pair + 52);
    calls::StateRecordClear(memory, pair);
    ClearHeadStopped(memory, pair);
    return pair;
})

// Copies both states into a shorter form, for noting what an object did in this tick.
//   In:  r3 pair; r4 where to put it {+0 how they are mixed, +16 the one that fades out, +60 the one that plays}
//   Out: r3 is what the original leaves there
// (name unconfirmed)
H3_REPLACE_STORES(820DCD80, animation_state_pair_export, {
    uint32_t pair = ctx.r3.u32, out = ctx.r4.u32, sp = ctx.r1.u32, frame = sp - 112;
    StoreOverlay memory(stores);
    // What the original function leaves on the stack
    memory.Store32(sp - 8, uint32_t(ctx.lr));
    StoreRegister(memory, sp - 24, ctx.r30.u64);
    StoreRegister(memory, sp - 16, ctx.r31.u64);
    memory.Store32(frame, sp);
    // The function gets its registers as the original has them there: it leaves them on the stack
    PPCContext call = ctx;
    call.r1.u64 = FrameRegister(ctx, frame);
    call.r30.u64 = ctx.r3.u64;
    call.r31.u64 = ctx.r4.u64;
    call.lr = 0x820DCDA4;
    call.r3.u64 = ctx.r3.u64;
    call.r4.u64 = ctx.r4.u64 + 60;
    if (!calls::StateExport(memory, call))
        return std::nullopt;
    // The same for the second animation, 52 bytes further on
    call.lr = 0x820DCDB0;
    call.r3.u64 = ctx.r3.u64 + 52;
    call.r4.u64 = ctx.r4.u64 + 16;
    std::optional<uint32_t> result = calls::StateExport(memory, call);
    if (!result)
        return std::nullopt;
    // Copy the last four numbers just as they are
    for (uint32_t i = 0; i < 16; i += 4)
        memory.Store32(out + i, memory.Load32(pair + 132 + i));
    return *result;
})

// Compares two such copies.
//   In:  r3 and r4 the two; r5 where to put what is different (three words, a bit for each thing)
//   Out: r3 = 1 when all is the same, else 0
// (name unconfirmed)
H3_REPLACE_STORES(820DD308, animation_state_pair_equal, {
    uint32_t a = ctx.r3.u32, b = ctx.r4.u32, out = ctx.r5.u32, sp = ctx.r1.u32, frame = sp - 128;
    StoreOverlay memory(stores);
    // What the original function leaves on the stack
    StoreRegister(memory, sp - 32, ctx.r29.u64);
    StoreRegister(memory, sp - 24, ctx.r30.u64);
    StoreRegister(memory, sp - 16, ctx.r31.u64);
    memory.Store32(sp - 8, uint32_t(ctx.lr));
    memory.Store32(frame, sp);
    uint32_t flags = frame + 80;
    // First how they are mixed, then the one that plays, then the one that fades out
    calls::StateCompare16(memory, flags, a, b);
    memory.Store32(out + 0, memory.Load32(flags));
    PPCContext call = ctx;
    call.r1.u64 = FrameRegister(ctx, frame);
    call.r29.u64 = ctx.r4.u64;
    call.r30.u64 = ctx.r3.u64;
    call.r31.u64 = ctx.r5.u64;
    // The one that plays
    call.r3.u64 = FrameRegister(ctx, flags);
    call.lr = 0x820DD34C;
    call.r4.u64 = ctx.r3.u64 + 60;
    call.r5.u64 = ctx.r4.u64 + 60;
    if (!calls::StateCompare(memory, call))
        return std::nullopt;
    memory.Store32(out + 8, memory.Load32(flags));
    // The one that fades out
    call.lr = 0x820DD368;
    call.r4.u64 = ctx.r3.u64 + 16;
    call.r5.u64 = ctx.r4.u64 + 16;
    if (!calls::StateCompare(memory, call))
        return std::nullopt;
    // Are all three the same as before? Then there is nothing to send
    uint32_t first = memory.Load32(out + 0);
    uint32_t last = memory.Load32(flags);
    memory.Store32(out + 4, last);
    return first == 0 && memory.Load32(out + 8) == 0 && last == 0 ? 1u : 0u;
})
