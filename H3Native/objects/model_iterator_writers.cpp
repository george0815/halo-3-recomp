// Model-range getters and iterators (docs/ROADMAP.md 6.4; addresses
// 8209C-8209F): a body's position copied out (zero for kind 7) and a
// region / permutation / section iterator over a model's 16-byte regions,
// and a body's three position vectors gathered into its entry (820E9AD8,
// inlining 8209CE30 and 820EB010 as their natives compute them; its LR
// and 144-byte frame recorded, reads after its stores through a
// StoreOverlay), decompiled as H3_REPLACE_STORES (replace.h). No float
// arithmetic (positions are lfs / stfs copies, objects::FloatRegisterBits).
// 8209CE30 / 8209F9D0 are frameless and stack-free, and store after their
// last read. Names are guesses ("name unconfirmed").

#include "cseries/store_overlay.h"
#include "objects/object_reads.h"
#include "replace.h"

#include <cstdint>
#include <optional>

namespace
{
    namespace objects = h3::native::objects;
    using objects::FloatRegisterBits;
    using h3::native::cseries::StoreOverlay;

    // lis -32252 (0x82040000) - 21872 = 0x8203AA90 (0, 0, 0).
    constexpr uint32_t kVectorZero = 0x8203AA90;

    constexpr uint32_t kStaticKind = 7;  // 8209CE30: byte +168

    // 8209F9D0: a region count past this is stale state (declined).
    constexpr int32_t kMaxRegions = 0x10000;
}

// body_get_position(r3 owner, r4 index, r5 out) -> r3 as it came: body =
// (owner +32) + 72 index, its +64 record; byte +168 == 7 -> out = (0, 0,
// 0) (0x8203AA90, three words); else out +0 / +8 / +4 = record +384 /
// +392 / +388 (lfs / stfs copies, stored in that order) (name
// unconfirmed).
H3_REPLACE_STORES(8209CE30, body_get_position, {
    uint32_t out = ctx.r5.u32;
    uint32_t nine = ((ctx.r4.u32 << 3) & 0xFFFFFFF8) + ctx.r4.u32;
    uint32_t body = ((nine << 3) & 0xFFFFFFF8) + objects::Load32(ctx.r3.u32 + 32);
    uint32_t record = objects::Load32(body + 64);
    if (objects::Load8(record + 168) == kStaticKind)
    {
        for (uint32_t i = 0; i < 3; i++)
            stores.Store32(out + 4 * i, objects::Load32(kVectorZero + 4 * i));
        return ctx.r3.u32;
    }
    uint32_t z = FloatRegisterBits(objects::Load32(record + 392));
    uint32_t y = FloatRegisterBits(objects::Load32(record + 388));
    uint32_t x = FloatRegisterBits(objects::Load32(record + 384));
    stores.Store32(out + 0, x);
    stores.Store32(out + 8, z);
    stores.Store32(out + 4, y);
    return ctx.r3.u32;
})

// model_section_iterator_next(r3 iterator) -> 1 / 0: iterator +0 model
// (+32 region count, +36 16-byte regions: +4 permutation count, +8
// 40-byte permutations: +4 section count, +8 100-byte sections), s8
// permutation per region at iterator +4 + region, cursor +20 (bytes
// region / permutation / section) or NONE, out +24. A cursor whose
// permutation pointer is non-null and section + 1 below its count steps
// to that section; else the regions after the cursor's (from 0 for
// NONE) are scanned for one whose s8 permutation is in [0, count) with a
// section count > 0 (section 0). Found: +24 = section address + 4, +20 =
// region << 24 | permutation << 16 | section << 8 | low byte of the
// section's s16 +0 (rlwimi chain), r3 = +24 != 0; none: +20 = NONE, +24
// = 0, r3 0 (name unconfirmed).
H3_REPLACE_STORES(8209F9D0, model_section_iterator_next, {
    uint32_t iterator = ctx.r3.u32;
    uint32_t model = objects::Load32(iterator + 0);
    int32_t region = -1;
    uint32_t permutationByte = 0, permutation = 0, section = 0;
    bool found = false;
    if (objects::Load32(iterator + 20) != 0xFFFFFFFF)
    {
        region = objects::Load8(iterator + 20);
        permutationByte = objects::Load8(iterator + 21);
        uint32_t current = objects::Load8(iterator + 22);
        uint32_t regions = objects::Load32(model + 36) + (uint32_t(region) << 4);
        uint32_t entry = objects::Load32(regions + 8) + (((permutationByte * 5) << 3) & 0xFFFFFFF8);
        if (entry != 0 && int32_t(current + 1) < int32_t(objects::Load32(entry + 4)))
        {
            permutation = entry;
            section = current + 1;
            found = true;
        }
    }
    if (!found)
    {
        int32_t count = int32_t(objects::Load32(model + 32));
        if (count > kMaxRegions)
            return std::nullopt;
        for (;;)
        {
            region = region == -1 ? 0 : region + 1;
            if (region >= count)
                break;
            uint32_t regionEntry = objects::Load32(model + 36) + ((uint32_t(region) << 4) & 0xFFFFFFF0);
            int32_t index = int8_t(objects::Load8(iterator + 4 + uint32_t(region)));
            if (index < 0 || index >= int32_t(objects::Load32(regionEntry + 4)))
                continue;
            uint32_t entry = objects::Load32(regionEntry + 8) + (((uint32_t(index) * 5) << 3) & 0xFFFFFFF8);
            if (int32_t(objects::Load32(entry + 4)) <= 0)
                continue;
            permutationByte = uint32_t(index);
            permutation = entry;
            section = 0;
            found = true;
            break;
        }
    }
    if (!found)
    {
        stores.Store32(iterator + 20, 0xFFFFFFFF);
        stores.Store32(iterator + 24, 0);
        return 0u;
    }
    uint32_t address = section * 100 + objects::Load32(permutation + 8);
    uint32_t key = (uint32_t(region) << 8) | (permutationByte & 0xFF);  // rlwimi ..,8,0,23 = shift by 8
    key = (key << 8) | (section & 0xFF);
    key = (key << 8) | (uint32_t(int32_t(objects::LoadS16(address))) & 0xFF);
    stores.Store32(iterator + 24, address + 4);
    stores.Store32(iterator + 20, key);
    return address + 4 != 0 ? 1u : 0u;
})

// body_store_positions(r3 owner, r4 index) -> the frame word at +104 (the
// body position's z bits, as the original leaves r3): LR and the 144-byte
// frame recorded. body = (owner +32) + 72 index; frame +80..+88 = its +64
// record's reals +224..+232 (lfs / stfs); 8209CE30 (body_get_position,
// inlined) to frame +96, 820EB010 (physics_entry_get_position: +400 /
// +404 / +408 stored x, z, y, or the zero vector for kind 7, inlined) to
// frame +112; then body +28..+36, +40..+48, +52..+60 = the three frame
// vectors as words (name unconfirmed).
H3_REPLACE_STORES(820E9AD8, body_store_positions, {
    uint32_t sp = ctx.r1.u32, frame = sp - 144;
    StoreOverlay memory(stores);
    memory.Store32(sp - 8, uint32_t(ctx.lr));
    memory.Store32(frame, sp);
    uint32_t nine = ((ctx.r4.u32 << 3) & 0xFFFFFFF8) + ctx.r4.u32;
    uint32_t body = ((nine << 3) & 0xFFFFFFF8) + memory.Load32(ctx.r3.u32 + 32);
    uint32_t record = memory.Load32(body + 64);
    for (uint32_t i = 0; i < 3; i++)
        memory.Store32(frame + 80 + 4 * i, FloatRegisterBits(memory.Load32(record + 224 + 4 * i)));
    auto position = [&](uint32_t out, uint32_t first) {
        uint32_t at = memory.Load32(body + 64);
        if (memory.Load8(at + 168) == kStaticKind)
        {
            for (uint32_t i = 0; i < 3; i++)
                memory.Store32(out + 4 * i, memory.Load32(kVectorZero + 4 * i));
            return;
        }
        uint32_t z = FloatRegisterBits(memory.Load32(at + first + 8));
        uint32_t y = FloatRegisterBits(memory.Load32(at + first + 4));
        uint32_t x = FloatRegisterBits(memory.Load32(at + first + 0));
        memory.Store32(out + 0, x);
        memory.Store32(out + 8, z);
        memory.Store32(out + 4, y);
    };
    position(frame + 96, 384);
    position(frame + 112, 400);
    uint32_t words[9];
    for (uint32_t i = 0; i < 9; i++)
        words[i] = memory.Load32(frame + 80 + 4 * i + (i >= 3 ? 4 : 0) + (i >= 6 ? 4 : 0));
    for (uint32_t i = 0; i < 9; i++)
        memory.Store32(body + 28 + 4 * i, words[i]);
    return words[5];
})
