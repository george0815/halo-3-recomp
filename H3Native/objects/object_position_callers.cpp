// How fast an object moves and turns, and whether an animal or vehicle is stuck.
//
// While the physics engine (Havok) moves an object, it knows its velocity best; the game's own numbers are only put right
// at the end of the tick. So ask it, if nobody else is working with it just now.
//
// These versions keep what they want to change in "stores", and it is written at the end.
// H3Native/README.md explains how to read these functions; names are guesses.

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

    constexpr uint32_t kHeapDescriptors = 0x8294A504;  // the descriptions of the heaps (pieces of memory to give out), 3208 bytes each
    constexpr uint32_t kHeapDescriptorBytes = 3208;
    constexpr uint32_t kEntryArray = 0x828C425C;  // the physics bodies, 144 bytes each
    constexpr uint32_t kVectorZero = 0x8203AA90;  // (0, 0, 0)

    constexpr uint32_t kMaxChain = 0x10000;  // parent chains longer than this are stale

    void CopyWords(StoreOverlay& memory, uint32_t to, uint32_t from)
    {
        for (uint32_t o = 0; o < 12; o += 4)
            memory.Store32(to + o, memory.Load32(from + o));
    }

    // Whether this thread has locked the heap (while one thread changes it, the others have to wait). Each thread has
    // a number
    bool CurrentLockOwned(const StoreOverlay& memory, const PPCContext& ctx, uint32_t heap)
    {
        // Several locks are used in turn; which one is it now?
        int32_t count = int32_t(memory.Load32(heap + 108));
        if (count <= 0)
            return false;
        int32_t position = int32_t(memory.Load32(heap + 76)) % count;
        uint32_t lock = memory.Load32(heap + uint32_t(position) * 16 + 20);
        // Nobody holds it
        if ((memory.Load32(lock) & 1) == 0)
            return false;
        // Is it this thread?
        return memory.Load32(lock + 20) == objects::TlsSlot(ctx, kTlsThreadIndex);
    }

    // A direction from a part of a physics body: how fast it moves or turns. A part of the kind that never moves
    // gives 0
    void BodyVector(StoreOverlay& memory, uint32_t owner, uint32_t index, uint32_t out, uint32_t offset)
    {
        // 72 bytes for each part of a physics body; that knows the physics engine's own record
        uint32_t record = memory.Load32(memory.Load32(owner + 32) + index * 72 + 64);
        // Kind 7 never moves
        if (memory.Load8(record + 168) == 7)
        {
            CopyWords(memory, out, kVectorZero);
            return;
        }
        // The three numbers; the original writes z before y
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
    // How fast an object moves; if it is on another one, how fast that one moves. The original calls a function
    // for this, which leaves some registers on the stack; so do we
    std::optional<uint32_t> RootPositionCall(StoreOverlay& memory, const PPCContext& ctx, uint32_t sp, uint32_t lr, uint64_t r30,
        uint64_t r31, uint32_t object, uint32_t outPosition, uint32_t outVelocity)
    {
        // What the original function leaves on the stack
        uint32_t frame = sp - 112;
        memory.Store32(sp - 8, lr);
        cseries::StoreRegister(memory, sp - 24, r30);
        cseries::StoreRegister(memory, sp - 16, r31);
        memory.Store32(frame, sp);
        uint32_t objectsData = memory.Load32(objects::TlsSlot(ctx, kTlsObjects) + 68);
        // An object that is on another moves with that one: go up to the outermost
        uint32_t root = 0xFFFFFFFF;
        for (uint32_t handle = object, steps = 0; handle != 0xFFFFFFFF; steps++)
        {
            if (steps > kMaxChain)
                return std::nullopt;
            root = handle;
            handle = memory.Load32(memory.Load32(objectsData + ((handle << 4) & 0x000FFFF0) + 12) + 16);
        }
        uint32_t data = memory.Load32(objectsData + ((root << 4) & 0x000FFFF0) + 12);
        // It is held in its place
        if (((memory.Load32(data + 172) >> 9) & 1) != 0)
        {
            if (outPosition != 0)
                CopyWords(memory, outPosition, kVectorZero);
            if (outVelocity != 0)
                CopyWords(memory, outVelocity, kVectorZero);
            return object;
        }
        // May we ask the physics engine now? Only the main thread may, and only if its memory is there and isn't
        // locked by ourselves. (The original calls two functions for that, and leaves their registers on the stack,
        // too)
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
            // Does it have a physics body, and which part is the main one?
            uint32_t handle = memory.Load32(data + 160);
            if (handle != 0xFFFFFFFF)
            {
                uint32_t entry = (handle & 0xFFFF) * 144 + memory.Load32(memory.Load32(kEntryArray) + 68);
                int32_t index = int8_t(memory.Load8(entry + 12));
                // Outside the list: there is none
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
                // It has no physics body: then the object's own data has both. (This is easy to forget: a film
                // once went wrong because of it)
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

// Gives how fast an object moves and turns.
//   In:  r3 object; r4 where to put the velocity, or 0; r5 where to put how it turns, or 0
//   Out: r3 is what the original leaves there
// (name unconfirmed)
H3_REPLACE_STORES(8209CB80, object_get_velocities, {
    StoreOverlay memory(stores);
    return RootPositionCall(memory, ctx, ctx.r1.u32, uint32_t(ctx.lr), ctx.r30.u64, ctx.r31.u64, ctx.r3.u32, ctx.r4.u32, ctx.r5.u32);
})

// Counts for how many ticks a vehicle has gone the other way than its driver wants (or has some other trouble); 254
// at most.
//   In:  r3 where the counter is; r4 vehicle {+96 forward, +392 flags, +496 how much gas, below 0 backwards}
//   Out: r3 is what the original leaves there
// (name unconfirmed)
H3_REPLACE_STORES(82366A98, object_visible_turn_counter_update, {
    constexpr uint32_t kRealOne = 0x820221FC;  // 1.0
    constexpr uint32_t kRealZero = 0x8202251C;  // 0.0
    constexpr uint32_t kRealEpsilon = 0x8202490C;  // 0.0001
    if (h3::native::cseries::ppc::FlushModeOn())
        return std::nullopt;
    uint32_t counter = ctx.r3.u32, sp = ctx.r1.u32, frame = sp - 144;
    StoreOverlay memory(stores);
    // What the original function leaves on the stack
    const PPCRegister* saved[] = { &ctx.r28, &ctx.r29, &ctx.r30, &ctx.r31 };
    for (int n = 28; n <= 31; n++)
        cseries::StoreRegister(memory, sp - 8 * uint32_t(33 - n), saved[n - 28]->u64);
    memory.Store32(sp - 8, uint32_t(ctx.lr));
    cseries::StoreRegister(memory, sp - 48, ctx.f31.u64);
    memory.Store32(frame, sp);
    // The object's data, by way of the table of all objects
    auto real = [&](uint32_t address) { return double(memory.LoadFloat(address)); };
    uint32_t data = memory.Load32(memory.Load32(objects::TlsSlot(ctx, kTlsObjects) + 68) + ((ctx.r4.u32 << 4) & 0x000FFFF0) + 12);
    uint32_t result = ctx.r4.u32;
    bool set = false;
    double zero = double(objects::LoadFloat(kRealZero));
    // A flag says so
    if ((memory.Load32(data + 392) & 2) != 0)
        set = true;
    // Only when the driver wants to go somewhere: how fast does it move, and in which direction?
    else if (!(real(data + 496) == zero))
    {
        if (!RootPositionCall(memory, ctx, frame, 0x82366B0C, 0xFFFFFFFF820221FCull, data, ctx.r4.u32, frame + 80, 0))
            return std::nullopt;
        // Make the vector 1 long; how long was it?
        uint32_t v = frame + 80;
        double y = real(v + 4), x = real(v + 0), z = real(v + 8);
        // The length is the root of x * x + y * y + z * z
        double squared = objects::Single(y * y);
        squared = objects::Single(x * x + squared);
        squared = objects::Single(z * z + squared);
        double length = objects::Single(std::sqrt(squared));
        if (std::isnan(length))
            return std::nullopt;
        // So short that it has no direction: count it as 0
        if (std::fabs(length) < double(objects::LoadFloat(kRealEpsilon)))
            length = zero;
        else
        {
            // Divide by the length
            double inverse = objects::Single(double(objects::LoadFloat(kRealOne)) / length);
            double out[3] = { objects::Single(x * inverse), objects::Single(y * inverse), objects::Single(z * inverse) };
            for (double value : out)
                if (std::isnan(value))
                    return std::nullopt;
            for (uint32_t i = 0; i < 3; i++)
                memory.Store32(v + 4 * i, objects::SingleBits(out[i]));
        }
        result = v;
        // Only if it moves at all
        if (length > double(objects::LoadFloat(kRealOne)))
        {
            // Backwards, but it goes forward; or forward, but it goes backwards
            double facing = real(data + 496);
            if (facing < zero)
            {
                // How much does it move along its own direction? Below 0 means backwards
                double d = objects::Single(real(data + 104) * real(v + 8));
                d = objects::Single(real(data + 100) * real(v + 4) + d);
                d = objects::Single(real(data + 96) * real(v + 0) + d);
                set = d > zero;
            }
            else if (facing > zero)
            {
                // The same for the other case
                double d = objects::Single(real(data + 104) * real(v + 8));
                d = objects::Single(real(data + 100) * real(v + 4) + d);
                d = objects::Single(real(v + 0) * real(data + 96) + d);
                set = d < zero;
            }
        }
    }
    // Count, or begin anew
    if (set)
    {
        int32_t value = int32_t(memory.Load8(counter)) + 1;
        memory.Store8(counter, uint8_t(value < 254 ? value : 254));
    }
    else
        memory.Store8(counter, 0);
    return result;
})
