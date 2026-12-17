// object_try_and_get_and_verify_type callers (docs/ROADMAP.md 6.4
// objects; addresses 821B9-82200): a game-state target's root object
// value (clearing the target mode when the object is gone) and an object
// state slot's target set, decompiled as H3_REPLACE_STORES (replace.h).
// The getter (820AC748, a verified H3_REPLACE_INT native, data_array.cpp)
// is a frameless leaf, inlined as its original reads guest memory (the
// type bit by slw: types past 31 give 0). Our frames (LR, saved
// registers, back chain) are recorded. Reads that follow a store go
// through a StoreOverlay. Names are guesses ("name unconfirmed").

#include "cseries/data_array.h"
#include "cseries/ppc_float.h"
#include "cseries/store_overlay.h"
#include "objects/object_reads.h"
#include "replace.h"

#include <cstdint>
#include <optional>

namespace
{
    namespace objects = h3::native::objects;
    namespace cseries = h3::native::cseries;
    namespace ppc = h3::native::cseries::ppc;
    using h3::native::cseries::StoreOverlay;

    constexpr uint32_t kElements = 68;     // data array: the elements
    constexpr uint32_t kTlsObjects = 168;  // 16-byte object headers (+3 type, +12 data)

    // Parent chains longer than this are stale (declined).
    constexpr uint32_t kMaxChain = 0x10000;

    // lis -32134 - 11176 = 0x8279D458: three 300-byte object state kinds
    // (+52 offset into the block, +56 count).
    constexpr uint32_t kStateKinds = 0x8279D458;

    // object_try_and_get_and_verify_type (820AC748).
    uint32_t ObjectTry(const StoreOverlay& memory, const PPCContext& ctx, uint32_t handle, uint32_t mask)
    {
        uint32_t array = objects::TlsSlot(ctx, kTlsObjects);
        if (handle == 0xFFFFFFFF)
            return 0;
        int32_t index = int32_t(handle & 0xFFFF);
        if (index >= int32_t(memory.Load32(array + 56)))
            return 0;
        uint32_t header = memory.Load32(array + 36) * uint32_t(index) + memory.Load32(array + kElements);
        int32_t salt = int16_t(memory.Load16(header));
        if (salt == 0 || salt != (int32_t(handle) >> 16))
            return 0;
        if ((objects::ShiftBit(memory.Load8(header + 3)) & mask) == 0)
            return 0;
        return memory.Load32(header + 12);
    }
}

// target_root_value_get() -> a u16 or -1: LR, r30 / r31 and the 112-byte
// frame recorded. TLS 128 + 0xFE3A s16 mode: 2 -> u16 at + 0xFE3C; 1 ->
// the object handle at + 0xFE3C: gone (820AC748 with mask -1 gives 0) ->
// mode = 0, -1; else the top of its parent chain (+16 links): its data
// +4 bit 8 set and byte +28 != 0xFF -> u16 +28, else -1; other modes -> -1
// (name unconfirmed).
H3_REPLACE_STORES(821B9248, target_root_value_get, {
    StoreOverlay memory(stores);
    uint32_t sp = ctx.r1.u32;
    memory.Store32(sp - 8, uint32_t(ctx.lr));
    cseries::StoreRegister(memory, sp - 24, ctx.r30.u64);
    cseries::StoreRegister(memory, sp - 16, ctx.r31.u64);
    memory.Store32(sp - 112, sp);
    uint32_t base = objects::TlsSlot(ctx, 128);
    uint32_t modeAddress = base + 0x10000 - 454;
    int32_t mode = int16_t(memory.Load16(modeAddress));
    if (mode == 2)
        return uint32_t(memory.Load16(base + 0xFE3C));
    if (mode != 1)
        return 0xFFFFFFFFu;
    uint32_t handle = memory.Load32(base + 0xFE3C);
    if (ObjectTry(memory, ctx, handle, 0xFFFFFFFF) == 0)
    {
        memory.Store16(modeAddress, 0);
        return 0xFFFFFFFFu;
    }
    uint32_t objectsData = memory.Load32(objects::TlsSlot(ctx, kTlsObjects) + kElements);
    uint32_t root = 0xFFFFFFFF;
    for (uint32_t steps = 0; handle != 0xFFFFFFFF; steps++)
    {
        if (steps > kMaxChain)
            return std::nullopt;
        root = handle;
        handle = memory.Load32(memory.Load32(objectsData + ((handle << 4) & 0xFFFF0) + 12) + 16);
    }
    uint32_t object = memory.Load32(memory.Load32(objects::TlsSlot(ctx, kTlsObjects) + kElements) + ((root << 4) & 0xFFFF0) + 12);
    if (((memory.Load32(object + 4) >> 8) & 1) == 0 || memory.Load8(object + 28) == 0xFF)
        return 0xFFFFFFFFu;
    return uint32_t(memory.Load16(object + 28));
})

// object_state_slot_set_target(r3 object, r4 target, r5 source, f1
// value) -> the object's data (820AC748, mask -1) or 0: LR, r31 and the
// 96-byte frame recorded. TLS 4 byte +41 set, the object found, its
// header's data u16 +336 != 0xFFFF; block = data + s16 +336 (nonzero);
// kind = block +116 (unsigned <= 2), entry 0x8279D458 + 300 kind with
// s32 +56 > 0; slot = block + entry +52 + 176 (nonzero): +72 = stfs f1,
// +64 = r4, +68 = s8 r5 +15, byte +91 |= 4 (name unconfirmed).
H3_REPLACE_STORES(822001F8, object_state_slot_set_target, {
    if (ppc::FlushModeOn())
        return std::nullopt;
    StoreOverlay memory(stores);
    uint32_t sp = ctx.r1.u32;
    memory.Store32(sp - 8, uint32_t(ctx.lr));
    cseries::StoreRegister(memory, sp - 16, ctx.r31.u64);
    memory.Store32(sp - 96, sp);
    uint32_t object = ObjectTry(memory, ctx, ctx.r3.u32, 0xFFFFFFFF);
    if (memory.Load8(objects::TlsSlot(ctx, 4) + 41) == 0 || object == 0)
        return object;
    uint32_t header = memory.Load32(objects::TlsSlot(ctx, kTlsObjects) + kElements) + ((ctx.r3.u32 << 4) & 0xFFFF0);
    if (memory.Load16(memory.Load32(header + 12) + 336) == 0xFFFF)
        return object;
    uint32_t block = object + uint32_t(int32_t(int16_t(memory.Load16(object + 336))));
    if (block == 0)
        return object;
    uint32_t kind = memory.Load32(block + 116);
    int32_t source = int8_t(memory.Load8(ctx.r5.u32 + 15));
    if (kind > 2)
        return object;
    uint32_t entry = kStateKinds + kind * 300;
    if (entry == 0 || int32_t(memory.Load32(entry + 56)) <= 0)
        return object;
    uint32_t slot = memory.Load32(entry + 52) + block + 176;
    if (slot == 0)
        return object;
    memory.Store32(slot + 72, objects::SingleBits(ctx.f1.f64));
    memory.Store32(slot + 64, ctx.r4.u32);
    memory.Store32(slot + 68, uint32_t(source));
    memory.Store8(slot + 91, uint8_t(memory.Load8(slot + 91) | 4));
    return object;
})
