// How slippery and how bouncy an object is, for the physics engine.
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
    using objects::Single;

    constexpr uint32_t kDataOffset = 68;  // data array: the elements
    constexpr uint32_t kTlsObjects = 168; // TLS 168: objects (16-byte headers, +3 type, +12 data)

    constexpr uint32_t kEntryTable = 0x828C425C;  // the physics bodies, 144 bytes each
    constexpr uint32_t kTagTable = 0x827CFF0C;  // the tag table: 8 bytes for each definition, +4 where it is
    constexpr uint32_t kRealZero = 0x8202251C;  // 0.0
    constexpr uint32_t kRealOne = 0x820221FC;  // 1.0
    constexpr uint32_t kReal128 = 0x82033558;  // 128.0
    constexpr uint32_t kReal256 = 0x820332B0;  // 256.0

    double Real(const StoreOverlay& memory, uint32_t address) { return double(memory.LoadFloat(address)); }

    // An object's definition: the tag table entry of its first word's index.
    uint32_t ObjectDefinition(const StoreOverlay& memory, uint32_t object)
    {
        return memory.Load32(memory.Load32(kTagTable) + ((memory.Load32(object) << 3) & 0x7FFF8) + 4);
    }
}

// Tells the physics engine how much a shape brakes when it slides (friction), and how much it bounces off
// (restitution).
//   In:  r3 shape {+52 friction, +56 restitution, +64 flags}; r4 where to put it {+12, +14}; r5 physics body
//   Out: r3 is what the original leaves there
// (name unconfirmed)
H3_REPLACE_STORES(821051B8, object_entry_pack_scaled, {
    if (ppc::FlushModeOn())
        return std::nullopt;
    uint32_t source = ctx.r3.u32, out = ctx.r4.u32, sp = ctx.r1.u32, frame = sp - 112;
    StoreOverlay memory(stores);
    // What the original function leaves on the stack
    memory.Store32(sp - 8, uint32_t(ctx.lr));
    cseries::StoreRegister(memory, sp - 16, ctx.r31.u64);
    memory.Store32(frame, sp);
    // To which object does the body belong?
    uint32_t entry = memory.Load32(memory.Load32(kEntryTable) + kDataOffset) + (ctx.r5.u32 & 0xFFFF) * 144;
    uint32_t handle = memory.Load32(entry + 8);
    uint32_t objectData = memory.Load32(objects::TlsSlot(ctx, kTlsObjects) + kDataOffset);
    uint32_t header = objectData + ((handle << 4) & 0x000FFFF0);
    uint32_t type = memory.Load8(header + 3);
    uint32_t result = handle;
    bool keep = false;
    double f = 0.0;  // the stale frame value is never used (see above)
    // Vehicles have their own way of braking: their tires do that
    if ((((type & 0x20) ? 0u : 1u << (type & 31)) & 2) != 0)
    {
        uint32_t object = memory.Load32(header + 12);
        if ((memory.Load32(ObjectDefinition(memory, object) + 780) & 1) != 0)
        {
            // So the vehicle itself is slippery while somebody drives it
            if (memory.Load32(object + 664) != 0xFFFFFFFF)
                keep = true;
            else
                keep = ((memory.Load32(object + 372) >> 1) & 1) != 0;
            f = Real(memory, kRealZero);
        }
        // Look the object up again, like the original
        uint32_t definition = ObjectDefinition(memory, memory.Load32(objectData + ((handle << 4) & 0x000FFFF0) + 12));
        // Which kind of vehicle is it? The definition has a list for each kind, and only one of them isn't empty
        result = 11;
        for (uint32_t i = 0; i < 10; i++)
            if (memory.Load32(definition + 784 + 12 * i) != 0)
            {
                result = i;
                break;
            }
        // A turret that was set down shouldn't slide
        if (result == 6)
        {
            f = Real(memory, kRealOne);
            keep = false;
        }
    }
    // This shape is always slippery
    if ((memory.Load8(source + 64) & 0x40) != 0)
    {
        keep = true;
        f = Real(memory, kRealZero);
    }
    if (!keep)
        f = Real(memory, source + 52);
    // The physics engine wants whole numbers: 256 is 1 (and below, 128 is 1)
    int32_t half = ppc::Fctiwz(Single(f * Real(memory, kReal256)));
    memory.Store32(frame + 80, uint32_t(half));
    memory.Store16(out + 12, uint16_t(half));
    int32_t byte = ppc::Fctiwz(Single(Real(memory, source + 56) * Real(memory, kReal128)));
    memory.Store32(frame + 80, uint32_t(byte));
    memory.Store8(out + 14, uint8_t(byte));
    return result;
})
