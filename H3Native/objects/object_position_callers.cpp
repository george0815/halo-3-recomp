// An object's root position / velocity pair (docs/ROADMAP.md 6.4
// objects; address 8209CB80), decompiled as H3_REPLACE_STORES
// (replace.h). Its callees are verified natives, inlined as their
// originals run: main_thread_heap3_mapped_unlocked 82320948 (LR, 96-byte
// frame) -> game_state_heap_mapped_unlocked 8209CD60 (LR, 96-byte frame)
// -> heap_current_lock_owned_by_thread 8209CDC8 (frameless), and
// body_get_position 8209CE30 / physics_entry_get_position 820EB010
// (frameless, lfs / stfs copies: objects::FloatRegisterBits). Their frames
// and ours (LR, r30 / r31, back chain) are recorded. Reads that follow a
// store go through a StoreOverlay. Names are guesses ("name
// unconfirmed").

#include "cseries/data_array.h"
#include "cseries/ppc_float.h"
#include "cseries/store_overlay.h"
#include "objects/object_reads.h"
#include "replace.h"

#include <cmath>
#include <cstdint>
#include <optional>

namespace
{
    namespace objects = h3::native::objects;
    namespace cseries = h3::native::cseries;
    using h3::native::cseries::StoreOverlay;
    using objects::FloatRegisterBits;

    constexpr uint32_t kTlsObjects = 168;      // TLS 168: objects (16-byte headers, +12 data)
    constexpr uint32_t kTlsThreadIndex = 116;  // TLS 116: the calling thread's index (1: main)
    constexpr uint32_t kTlsHeap3Base = 60;     // TLS 48 + 4 x 3: heap 3's mapped base

    // lis -32107 - 23292 = 0x8294A504: game state heap descriptors (3208
    // bytes each); lis -32116 + 16988 = 0x828C425C: a data array of
    // 144-byte entries (+12 s8 index, +32 bodies, +36 count); lis -32252 -
    // 21872 = 0x8203AA90: (0, 0, 0).
    constexpr uint32_t kHeapDescriptors = 0x8294A504;
    constexpr uint32_t kHeapDescriptorBytes = 3208;
    constexpr uint32_t kEntryArray = 0x828C425C;
    constexpr uint32_t kVectorZero = 0x8203AA90;

    constexpr uint32_t kMaxChain = 0x10000;  // parent chains longer than this are stale

    void CopyWords(StoreOverlay& memory, uint32_t to, uint32_t from)
    {
        for (uint32_t o = 0; o < 12; o += 4)
            memory.Store32(to + o, memory.Load32(from + o));
    }

    // heap_current_lock_owned_by_thread (8209CDC8, frameless): the lock
    // record of the heap's current ring entry (+76 position mod +108 count,
    // 16-byte entries at +20) is held (+0 bit 0) by this thread (+20 ==
    // TLS 116); false for an empty ring.
    bool CurrentLockOwned(const StoreOverlay& memory, const PPCContext& ctx, uint32_t heap)
    {
        int32_t count = int32_t(memory.Load32(heap + 108));
        if (count <= 0)
            return false;
        int32_t position = int32_t(memory.Load32(heap + 76)) % count;
        uint32_t lock = memory.Load32(heap + uint32_t(position) * 16 + 20);
        if ((memory.Load32(lock) & 1) == 0)
            return false;
        return memory.Load32(lock + 20) == objects::TlsSlot(ctx, kTlsThreadIndex);
    }

    // 8209CE30 / 820EB010 (frameless): the entry's body (owner +32, 72
    // bytes each) +64 record; byte +168 == 7 -> (0, 0, 0) words; else the
    // reals at +offset .. stored x, z, y (lfs / stfs).
    void BodyVector(StoreOverlay& memory, uint32_t owner, uint32_t index, uint32_t out, uint32_t offset)
    {
        uint32_t record = memory.Load32(memory.Load32(owner + 32) + index * 72 + 64);
        if (memory.Load8(record + 168) == 7)
        {
            CopyWords(memory, out, kVectorZero);
            return;
        }
        uint32_t z = FloatRegisterBits(memory.Load32(record + offset + 8));
        uint32_t y = FloatRegisterBits(memory.Load32(record + offset + 4));
        uint32_t x = FloatRegisterBits(memory.Load32(record + offset + 0));
        memory.Store32(out + 0, x);
        memory.Store32(out + 8, z);
        memory.Store32(out + 4, y);
    }
}

namespace
{
    // object_root_position_get's body (8209CB80) at sp with return address
    // lr and r30 / r31 (64 bits) as the caller holds them at the bl: what
    // it stores and returns.
    std::optional<uint32_t> RootPositionCall(StoreOverlay& memory, const PPCContext& ctx, uint32_t sp, uint32_t lr, uint64_t r30,
        uint64_t r31, uint32_t object, uint32_t outPosition, uint32_t outVelocity)
    {
        uint32_t frame = sp - 112;
        memory.Store32(sp - 8, lr);
        cseries::StoreRegister(memory, sp - 24, r30);
        cseries::StoreRegister(memory, sp - 16, r31);
        memory.Store32(frame, sp);
        uint32_t objectsData = memory.Load32(objects::TlsSlot(ctx, kTlsObjects) + 68);
        uint32_t root = 0xFFFFFFFF;
        for (uint32_t handle = object, steps = 0; handle != 0xFFFFFFFF; steps++)
        {
            if (steps > kMaxChain)
                return std::nullopt;
            root = handle;
            handle = memory.Load32(memory.Load32(objectsData + ((handle << 4) & 0x000FFFF0) + 12) + 16);
        }
        uint32_t data = memory.Load32(objectsData + ((root << 4) & 0x000FFFF0) + 12);
        if (((memory.Load32(data + 172) >> 9) & 1) != 0)
        {
            if (outPosition != 0)
                CopyWords(memory, outPosition, kVectorZero);
            if (outVelocity != 0)
                CopyWords(memory, outVelocity, kVectorZero);
            return object;
        }
        // 82320948 below our frame, 8209CD60 below its.
        uint32_t frame2 = frame - 96;
        memory.Store32(frame - 8, 0x8209CC68);
        memory.Store32(frame2, frame);
        bool unlocked = false;
        if (objects::TlsSlot(ctx, kTlsThreadIndex) == 1)
        {
            memory.Store32(frame2 - 8, 0x82320970);
            memory.Store32(frame2 - 96, frame2);
            if (objects::TlsSlot(ctx, kTlsHeap3Base) != 0)
                unlocked = !CurrentLockOwned(memory, ctx, kHeapDescriptors + 3 * kHeapDescriptorBytes);
        }
        uint32_t result = unlocked ? 1u : 0u;
        if (unlocked)
        {
            uint32_t handle = memory.Load32(data + 160);
            if (handle != 0xFFFFFFFF)
            {
                uint32_t entry = (handle & 0xFFFF) * 144 + memory.Load32(memory.Load32(kEntryArray) + 68);
                int32_t index = int8_t(memory.Load8(entry + 12));
                if (index < 0 || index >= int32_t(memory.Load32(entry + 36)))
                    index = -1;
                if (index != -1)
                {
                    if (outPosition != 0)
                        BodyVector(memory, entry, uint32_t(index), outPosition, 384);
                    if (outVelocity != 0)
                        BodyVector(memory, entry, uint32_t(index), outVelocity, 400);
                    return entry;
                }
                // No body (s8 index outside [0, +36)): the data's own
                // position and velocity below, r3 still the entry (the
                // original falls through with r7 = 0). Batch 37 returned
                // here without the copies: covenant's film errored at
                // segment 2 tick 3440 (2026-12-08).
                result = entry;
            }
        }
        if (outPosition != 0)
            CopyWords(memory, outPosition, data + 120);
        if (outVelocity != 0)
            CopyWords(memory, outVelocity, data + 132);
        return result;
    }
}

// object_root_position_get(r3 object, r4 out position, r5 out velocity)
// -> r3 as it came, or the heap test's result / the entry: the top of the
// object's parent chain (+16 links; NONE reads element 0xFFFF, as the
// original); its data +172 bit 9 -> both outs (when non-null) = (0, 0,
// 0). Else, on the main thread with heap 3 mapped and not locked by it
// (82320948 -> 8209CD60 -> 8209CDC8, their frames below ours) and data
// +160 not NONE: entry = 0x828C425C's 144-byte element (r3), its s8 +12
// within [0, +36) -> r4 = its body's +384 .. (8209CE30), r5 = +400 ..
// (820EB010). Otherwise (that index outside too) r4 = data +120 .., r5 =
// data +132 .. (words). LR, r30 / r31
// and the 112-byte frame recorded (RootPositionCall; name unconfirmed).
H3_REPLACE_STORES(8209CB80, object_root_position_get, {
    StoreOverlay memory(stores);
    return RootPositionCall(memory, ctx, ctx.r1.u32, uint32_t(ctx.lr), ctx.r30.u64, ctx.r31.u64, ctx.r3.u32, ctx.r4.u32, ctx.r5.u32);
})

// object_visible_turn_counter_update(r3 counter byte, r4 object) -> r4, or
// frame +80 once normalized: data +392 bit 1 -> set; else data +496 ==
// 0.0 (`beq`) -> clear; else object_root_position_get(r4, frame +80, 0)
// (8209CB80, RootPositionCall, LR 0x82366B0C, r30 = 0xFFFFFFFF820221FC,
// r31 = data) and vector3d_normalize(frame +80) (8209B308, frameless; a
// NaN declines as its native) not above 1.0 (`ble`) -> clear; else d =
// data +96 .. . frame +80 .. (fmuls / fmadds as listed): +496 below 0.0
// -> set when d > 0.0, +496 above 0.0 -> set when d < 0.0 (NaN: clear).
// Set -> byte + 1 capped at 254, clear -> 0. __savegprlr_28, f31 (stfd)
// and the 144-byte frame recorded (name unconfirmed).
H3_REPLACE_STORES(82366A98, object_visible_turn_counter_update, {
    // lis -32254 + 8700 = 0x820221FC (1.0), + 800 = 0x8202251C (0.0), +
    // 9200 more = 0x8202490C (1e-4).
    constexpr uint32_t kRealOne = 0x820221FC;
    constexpr uint32_t kRealZero = 0x8202251C;
    constexpr uint32_t kRealEpsilon = 0x8202490C;
    if (h3::native::cseries::ppc::FlushModeOn())
        return std::nullopt;
    uint32_t counter = ctx.r3.u32, sp = ctx.r1.u32, frame = sp - 144;
    StoreOverlay memory(stores);
    const PPCRegister* saved[] = { &ctx.r28, &ctx.r29, &ctx.r30, &ctx.r31 };
    for (int n = 28; n <= 31; n++)
        cseries::StoreRegister(memory, sp - 8 * uint32_t(33 - n), saved[n - 28]->u64);
    memory.Store32(sp - 8, uint32_t(ctx.lr));
    cseries::StoreRegister(memory, sp - 48, ctx.f31.u64);
    memory.Store32(frame, sp);
    auto real = [&](uint32_t address) { return double(memory.LoadFloat(address)); };
    uint32_t data = memory.Load32(memory.Load32(objects::TlsSlot(ctx, kTlsObjects) + 68) + ((ctx.r4.u32 << 4) & 0x000FFFF0) + 12);
    uint32_t result = ctx.r4.u32;
    bool set = false;
    double zero = double(objects::LoadFloat(kRealZero));
    if ((memory.Load32(data + 392) & 2) != 0)
        set = true;
    else if (!(real(data + 496) == zero))
    {
        if (!RootPositionCall(memory, ctx, frame, 0x82366B0C, 0xFFFFFFFF820221FCull, data, ctx.r4.u32, frame + 80, 0))
            return std::nullopt;
        // vector3d_normalize (8209B308) as its native: y^2, + x^2, + z^2
        // (fmadds), fsqrts; below 1e-4 -> 0.0 and nothing stored.
        uint32_t v = frame + 80;
        double y = real(v + 4), x = real(v + 0), z = real(v + 8);
        double squared = objects::Single(y * y);
        squared = objects::Single(x * x + squared);
        squared = objects::Single(z * z + squared);
        double length = objects::Single(std::sqrt(squared));
        if (std::isnan(length))
            return std::nullopt;
        if (std::fabs(length) < double(objects::LoadFloat(kRealEpsilon)))
            length = zero;
        else
        {
            double inverse = objects::Single(double(objects::LoadFloat(kRealOne)) / length);
            double out[3] = { objects::Single(x * inverse), objects::Single(y * inverse), objects::Single(z * inverse) };
            for (double value : out)
                if (std::isnan(value))
                    return std::nullopt;
            for (uint32_t i = 0; i < 3; i++)
                memory.Store32(v + 4 * i, objects::SingleBits(out[i]));
        }
        result = v;
        if (length > double(objects::LoadFloat(kRealOne)))
        {
            double facing = real(data + 496);
            if (facing < zero)
            {
                double d = objects::Single(real(data + 104) * real(v + 8));
                d = objects::Single(real(data + 100) * real(v + 4) + d);
                d = objects::Single(real(data + 96) * real(v + 0) + d);
                set = d > zero;
            }
            else if (facing > zero)
            {
                double d = objects::Single(real(data + 104) * real(v + 8));
                d = objects::Single(real(data + 100) * real(v + 4) + d);
                d = objects::Single(real(v + 0) * real(data + 96) + d);
                set = d < zero;
            }
        }
    }
    if (set)
    {
        int32_t value = int32_t(memory.Load8(counter)) + 1;
        memory.Store8(counter, uint8_t(value < 254 ? value : 254));
    }
    else
        memory.Store8(counter, 0);
    return result;
})
