// Object-entry packers over native leaves (docs/ROADMAP.md 6.4 objects;
// address 821051B8): a table entry's object turned into two scaled
// integer fields, decompiled as H3_REPLACE_STORES (replace.h). The callee
// 820A9548 (an H3_REPLACE_INT native, frameless: the first of ten
// 12-byte definition slots in use) is inlined as its original reads guest
// memory. The frame (LR, r31, back chain) and the fctiwz / stfiwx spills
// into it are recorded. fctiwz follows the recompiler (ppc::Fctiwz), so
// a NaN converts the same way on both sides; declines in flush mode
// (ppc::FlushModeOn). Reads that follow a store go through a
// StoreOverlay. Names are guesses ("name unconfirmed").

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

    // lis -32116 (0x828C0000) + 16988 = 0x828C425C: a data array of
    // 144-byte entries (+8 an object handle). lis -32131 - 244 = 0x827CFF0C:
    // the tag table (8-byte entries, address at +4). lis -32254 + 9500 =
    // 0x8202251C (0.0), + 8700 = 0x820221FC (1.0); lis -32253 + 13656 =
    // 0x82033558 (128.0), - 680 = 0x820332B0 (256.0).
    constexpr uint32_t kEntryTable = 0x828C425C;
    constexpr uint32_t kTagTable = 0x827CFF0C;
    constexpr uint32_t kRealZero = 0x8202251C;
    constexpr uint32_t kRealOne = 0x820221FC;
    constexpr uint32_t kReal128 = 0x82033558;
    constexpr uint32_t kReal256 = 0x820332B0;

    double Real(const StoreOverlay& memory, uint32_t address) { return double(memory.LoadFloat(address)); }

    // An object's definition: the tag table entry of its first word's index.
    uint32_t ObjectDefinition(const StoreOverlay& memory, uint32_t object)
    {
        return memory.Load32(memory.Load32(kTagTable) + ((memory.Load32(object) << 3) & 0x7FFF8) + 4);
    }
}

// object_entry_pack_scaled(r3 source, r4 out, r5 index) -> the
// definition slot index (820A9548) when the entry's object (0x828C425C's
// entry, 144 bytes, +8 handle) is of type 1, else the handle: f = 0.0 and
// keep = (the object's +664 not NONE or its +372 bit 1) when the
// definition's +780 bit 0 is set; 820A9548 (first of ten words at the
// definition's +784 + 12 i that is nonzero, else 11) == 6 -> f = 1.0,
// keep = 0. Source byte +64 bit 0x40 -> keep = 1, f = 0.0. Not keep -> f
// = source +52. u16 out +12 = fctiwz(f x 256.0), byte out +14 =
// fctiwz(source +56 x 128.0), both through the frame +80 (stfiwx). The
// original's stale `lfs f0,80(r1)` on the other paths is always
// replaced before use. LR, r31 and the 112-byte frame recorded (name
// unconfirmed).
H3_REPLACE_STORES(821051B8, object_entry_pack_scaled, {
    if (ppc::FlushModeOn())
        return std::nullopt;
    uint32_t source = ctx.r3.u32, out = ctx.r4.u32, sp = ctx.r1.u32, frame = sp - 112;
    StoreOverlay memory(stores);
    memory.Store32(sp - 8, uint32_t(ctx.lr));
    cseries::StoreRegister(memory, sp - 16, ctx.r31.u64);
    memory.Store32(frame, sp);
    uint32_t entry = memory.Load32(memory.Load32(kEntryTable) + kDataOffset) + (ctx.r5.u32 & 0xFFFF) * 144;
    uint32_t handle = memory.Load32(entry + 8);
    uint32_t objectData = memory.Load32(objects::TlsSlot(ctx, kTlsObjects) + kDataOffset);
    uint32_t header = objectData + ((handle << 4) & 0x000FFFF0);
    uint32_t type = memory.Load8(header + 3);
    uint32_t result = handle;
    bool keep = false;
    double f = 0.0;  // the stale frame value is never used (see above)
    if ((((type & 0x20) ? 0u : 1u << (type & 31)) & 2) != 0)
    {
        uint32_t object = memory.Load32(header + 12);
        if ((memory.Load32(ObjectDefinition(memory, object) + 780) & 1) != 0)
        {
            if (memory.Load32(object + 664) != 0xFFFFFFFF)
                keep = true;
            else
                keep = ((memory.Load32(object + 372) >> 1) & 1) != 0;
            f = Real(memory, kRealZero);
        }
        // 820A9548(handle), frameless: the header re-read from the handle.
        uint32_t definition = ObjectDefinition(memory, memory.Load32(objectData + ((handle << 4) & 0x000FFFF0) + 12));
        result = 11;
        for (uint32_t i = 0; i < 10; i++)
            if (memory.Load32(definition + 784 + 12 * i) != 0)
            {
                result = i;
                break;
            }
        if (result == 6)
        {
            f = Real(memory, kRealOne);
            keep = false;
        }
    }
    if ((memory.Load8(source + 64) & 0x40) != 0)
    {
        keep = true;
        f = Real(memory, kRealZero);
    }
    if (!keep)
        f = Real(memory, source + 52);
    int32_t half = ppc::Fctiwz(Single(f * Real(memory, kReal256)));
    memory.Store32(frame + 80, uint32_t(half));
    memory.Store16(out + 12, uint16_t(half));
    int32_t byte = ppc::Fctiwz(Single(Real(memory, source + 56) * Real(memory, kReal128)));
    memory.Store32(frame + 80, uint32_t(byte));
    memory.Store8(out + 14, uint8_t(byte));
    return result;
})
