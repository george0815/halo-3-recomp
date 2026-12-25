// The room that a script calls "seen", and something that an object's animation points at.
//
// These versions keep what they want to change in "stores", and it is written at the end.
// H3Native/README.md explains how to read these functions; names are guesses.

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

    // A longer list can't be right: then the original function handles it
    constexpr uint32_t kMaxChain = 0x10000;

    constexpr uint32_t kStateKinds = 0x8279D458;  // the three mixing boards, 300 bytes each; see types/mixing_boards.h

    // An object's data, if the object still exists and is of one of the types in "mask"; or else 0
    uint32_t ObjectTry(const StoreOverlay& memory, const PPCContext& ctx, uint32_t handle, uint32_t mask)
    {
        uint32_t array = objects::TlsSlot(ctx, kTlsObjects);
        if (handle == 0xFFFFFFFF)
            return 0;
        int32_t index = int32_t(handle & 0xFFFF);
        if (index >= int32_t(memory.Load32(array + 56)))
            return 0;
        uint32_t header = memory.Load32(array + 36) * uint32_t(index) + memory.Load32(array + kElements);
        // The upper half of a handle has to be the element's number (salt), or it is an old handle
        int32_t salt = int16_t(memory.Load16(header));
        if (salt == 0 || salt != (int32_t(handle) >> 16))
            return 0;
        // Is it one of the kinds wanted?
        if ((objects::ShiftBit(memory.Load8(header + 3)) & mask) == 0)
            return 0;
        return memory.Load32(header + 12);
    }
}

// Gives the room that counts as seen although no player is there. A script can say so, with a room or with an
// object: then it is the room that object is in.
//   Out: r3 = where the room is (part of the level, room), or NONE
// (name unconfirmed)
H3_REPLACE_STORES(821B9248, scripted_visible_cluster_get, {
    StoreOverlay memory(stores);
    uint32_t sp = ctx.r1.u32;
    // What the original function leaves on the stack
    memory.Store32(sp - 8, uint32_t(ctx.lr));
    cseries::StoreRegister(memory, sp - 24, ctx.r30.u64);
    cseries::StoreRegister(memory, sp - 16, ctx.r31.u64);
    memory.Store32(sp - 112, sp);
    uint32_t base = objects::TlsSlot(ctx, 128);
    uint32_t modeAddress = base + 0x10000 - 454;
    int32_t mode = int16_t(memory.Load16(modeAddress));
    // 2: a room
    if (mode == 2)
        return uint32_t(memory.Load16(base + 0xFE3C));
    // 1: an object
    if (mode != 1)
        return 0xFFFFFFFFu;
    uint32_t handle = memory.Load32(base + 0xFE3C);
    // It no longer exists: forget it
    if (ObjectTry(memory, ctx, handle, 0xFFFFFFFF) == 0)
    {
        memory.Store16(modeAddress, 0);
        return 0xFFFFFFFFu;
    }
    uint32_t objectsData = memory.Load32(objects::TlsSlot(ctx, kTlsObjects) + kElements);
    uint32_t root = 0xFFFFFFFF;
    // An object that is on another is where that one is: go up to the outermost
    for (uint32_t steps = 0; handle != 0xFFFFFFFF; steps++)
    {
        if (steps > kMaxChain)
            return std::nullopt;
        root = handle;
        handle = memory.Load32(memory.Load32(objectsData + ((handle << 4) & 0xFFFF0) + 12) + 16);
    }
    uint32_t object = memory.Load32(memory.Load32(objects::TlsSlot(ctx, kTlsObjects) + kElements) + ((root << 4) & 0xFFFF0) + 12);
    // Is it in the level at all?
    if (((memory.Load32(object + 4) >> 8) & 1) == 0 || memory.Load8(object + 28) == 0xFF)
        return 0xFFFFFFFFu;
    return uint32_t(memory.Load16(object + 28));
})

// Tells the face of a biped which sound it speaks, so that its mouth moves with it.
//   In:  r3 object; r4 the sound; r5 the version of it {+15 its number}; f1 for how many seconds it has been playing
//   Out: r3 is what the original leaves there
// (name unconfirmed)
H3_REPLACE_STORES(822001F8, biped_face_set_sound, {
    if (ppc::FlushModeOn())
        return std::nullopt;
    StoreOverlay memory(stores);
    uint32_t sp = ctx.r1.u32;
    // What the original function leaves on the stack
    memory.Store32(sp - 8, uint32_t(ctx.lr));
    cseries::StoreRegister(memory, sp - 16, ctx.r31.u64);
    memory.Store32(sp - 96, sp);
    uint32_t object = ObjectTry(memory, ctx, ctx.r3.u32, 0xFFFFFFFF);
    if (memory.Load8(objects::TlsSlot(ctx, 4) + 41) == 0 || object == 0)
        return object;
    uint32_t header = memory.Load32(objects::TlsSlot(ctx, kTlsObjects) + kElements) + ((ctx.r3.u32 << 4) & 0xFFFF0);
    if (memory.Load16(memory.Load32(header + 12) + 336) == 0xFFFF)
        return object;
    // The part of the object's data that is for animations
    uint32_t block = object + uint32_t(int32_t(int16_t(memory.Load16(object + 336))));
    if (block == 0)
        return object;
    // There are three mixing boards, and only the one for bipeds has a face
    uint32_t kind = memory.Load32(block + 116);
    int32_t source = int8_t(memory.Load8(ctx.r5.u32 + 15));
    if (kind > 2)
        return object;
    uint32_t entry = kStateKinds + kind * 300;
    if (entry == 0 || int32_t(memory.Load32(entry + 56)) <= 0)
        return object;
    // Note it there: flag 4 says that it speaks
    uint32_t slot = memory.Load32(entry + 52) + block + 176;
    if (slot == 0)
        return object;
    memory.Store32(slot + 72, objects::SingleBits(ctx.f1.f64));
    memory.Store32(slot + 64, ctx.r4.u32);
    memory.Store32(slot + 68, uint32_t(source));
    memory.Store8(slot + 91, uint8_t(memory.Load8(slot + 91) | 4));
    return object;
})
