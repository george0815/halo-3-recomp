// The small helpers most natives use, in one place (see H3Native/README.md first).
//
// A native reads and writes the game's memory through these instead of C++ pointers: every address is a 32-bit
// "guest" address in the console's memory, and values there are big-endian. Include this header and add `using
// namespace h3::native::helpers;` inside the file's anonymous namespace.
//
// Older files define their own copies of these at the top; new files should use this header.

#pragma once

#include "cseries/ppc_float.h"
#include "objects/object_reads.h"

#include <cstdint>

namespace h3::native::helpers
{
    using objects::Load16;
    using objects::Load32;
    using objects::Load8;
    using objects::Single;

    // No handle, or not found: -1
    inline constexpr uint32_t kNone = 0xFFFFFFFF;

    // Where the game keeps three numbers that it needs again and again: Real(kHalf) is 0.5
    inline constexpr uint32_t kZero = 0x8202251C;
    inline constexpr uint32_t kHalf = 0x82022DC0;
    inline constexpr uint32_t kOne = 0x820221FC;

    // Reads a real number with 32 bits
    inline double Real(uint32_t address) { return double(objects::LoadFloat(address)); }

    // Stores of each size. StoreFloat rounds to 32 bits
    inline void Store8(uint32_t address, uint32_t value) { h3::GuestRef<uint8_t>(address) = uint8_t(value); }
    inline void Store16(uint32_t address, uint32_t value) { h3::GuestRef<uint16_t>(address) = uint16_t(value); }
    inline void Store32(uint32_t address, uint32_t value) { h3::GuestRef<uint32_t>(address) = value; }
    inline void StoreFloat(uint32_t address, double value) { h3::GuestRef<float>(address) = float(value); }
    inline uint64_t Load64(uint32_t address) { return h3::GuestRef<uint64_t>(address); }
    inline void Store64(uint32_t address, uint64_t value) { h3::GuestRef<uint64_t>(address) = value; }

    // Yes or no, from one of the game's functions: only the lowest byte counts
    inline bool True(uint32_t result) { return (result & 0xFF) != 0; }

    // Copies words as they are, without calculating with them
    inline void Copy(uint32_t to, uint32_t from, uint32_t bytes)
    {
        for (uint32_t i = 0; i < bytes; i += 4)
            Store32(to + i, Load32(from + i));
    }

    // A number in which only some bits are set, for picking bits out of another one. The console counts bits from the
    // top: bit 0 is the highest, bit 31 the lowest. From bit mb to bit me; when mb is larger, it goes round the end
    constexpr uint32_t Mask(int mb, int me)
    {
        uint32_t from = 0xFFFFFFFFu >> mb, to = 0xFFFFFFFFu << (31 - me);
        return mb <= me ? from & to : from | to;
    }

    // Puts some bits of s into a: turns s to the left by sh places (what goes out on the left comes in on the
    // right), and takes the bits from mb to me of it. All others stay as they are in a
    constexpr uint32_t Insert(uint32_t a, uint32_t s, int sh, int mb, int me)
    {
        return (cseries::ppc::Rotl32(s, sh) & Mask(mb, me)) | (a & ~Mask(mb, me));
    }

    // The element that a handle names in one of the game's arrays. Its elements begin at +68, with "size" bytes
    // each. Only the lower half of the handle counts (the number); nothing is checked
    inline uint32_t Element(uint32_t array, uint32_t handle, uint32_t size) { return Load32(array + 68) + (handle & 0xFFFF) * size; }

    // The same for an array that the current thread's list of addresses has: TlsElement(ctx, 92, actor, 2700)
    // is the actor's data
    inline uint32_t TlsElement(const PPCContext& ctx, uint32_t slot, uint32_t handle, uint32_t size)
    {
        return Element(objects::TlsSlot(ctx, slot), handle, size);
    }

    // An object's data from its handle: the object table has 16 bytes for each, and at +12 where the data is
    inline uint32_t ObjectOf(const PPCContext& ctx, uint32_t handle) { return Load32(TlsElement(ctx, 168, handle, 16) + 12); }

    // An actor's data from its handle (2700 bytes each)
    inline uint32_t ActorOf(const PPCContext& ctx, uint32_t handle) { return TlsElement(ctx, 92, handle, 2700); }

    // The game's random numbers. They come from one "seed": each is worked out from the one before (times
    // 1664525, plus 1013904223), and the upper half of it, as a number from 0 to 1, is the result. Films depend
    // on them being the same
    inline double NextRandom(const PPCContext& ctx)
    {
        uint32_t seed = objects::TlsSlot(ctx, 700), next = Load32(seed) * 1664525u + 1013904223u;
        Store32(seed, next);
        return Single(Single(double(next >> 16)) * double(objects::LoadFloat(0x82000B34)));  // 1 / 65535
    }

    // How many ticks a number of seconds is, rounded to the nearest, in the way the game does it. Call it inside a
    // ppc::FlushModeOff block
    inline int32_t SecondsToTicks(const PPCContext& ctx, double seconds)
    {
        double count = Single(double(int16_t(Load16(objects::TlsSlot(ctx, 188) + 4))));
        return cseries::ppc::Fctiwz(Single(count * seconds + Real(kHalf)));
    }
}
