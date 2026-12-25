// Calculating with real numbers just as the console does.
//
// A film only plays back correctly if every result is the same to the last bit. So the order of the steps matters,
// and how each is rounded. These helpers do the same as the code that the recompiler (XenonRecomp) has made from
// the game: for example, a * b + c is rounded after the multiplication too, although the console has an instruction
// that doesn't. (H3Native is built in a way that the compiler doesn't change that.)
//
// They are used above all by the sine, logarithm and so on in real_math_double.cpp.

#pragma once

#include "objects/object_reads.h"
#include "replace.h"

#include <climits>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <optional>
#include <string>

namespace h3::native::cseries::ppc
{
    constexpr uint64_t kSignBit = 0x8000000000000000ull;

    inline uint64_t Bits(double value)
    {
        uint64_t bits;
        std::memcpy(&bits, &value, sizeof(bits));
        return bits;
    }
    inline double FromBits(uint64_t bits)
    {
        double value;
        std::memcpy(&value, &bits, sizeof(value));
        return value;
    }

    // Reads numbers from the game's memory. The original's constants are read from where it has them, not copied into
    // this program
    inline double LoadDouble(uint32_t address)
    {
        return FromBits(uint64_t(objects::Load32(address)) << 32 | objects::Load32(address + 4));
    }
    inline double LoadSingle(uint32_t address) { return double(objects::LoadFloat(address)); }
    inline uint64_t Load64(uint32_t address) { return uint64_t(objects::Load32(address)) << 32 | objects::Load32(address + 4); }

    // Without the sign, and with the other sign. Both only change one bit
    inline double Abs(double value) { return FromBits(Bits(value) & ~kSignBit); }
    inline double Neg(double value) { return FromBits(Bits(value) ^ kSignBit); }

    // One of two values, by whether the first is below 0. "Not a number" (NaN) picks c
    inline double Fsel(double a, double b, double c) { return a >= 0.0 ? b : c; }
    // Written in this way and not as c - a * b, because the sign of a 0 is different
    inline double Fnmsub(double a, double b, double c) { return -(a * b - c); }

    // From a real number to a whole one. What is too large becomes the largest one; what is too small, or no
    // number (NaN), becomes the smallest one
    inline int64_t Fctid(double value)
    {
        return value > double(LLONG_MAX) ? LLONG_MAX : simde_mm_cvtsd_si64(simde_mm_load_sd(&value));
    }
    inline int64_t Fctidz(double value)
    {
        return value > double(LLONG_MAX) ? LLONG_MAX : simde_mm_cvttsd_si64(simde_mm_load_sd(&value));
    }
    inline int32_t Fctiwz(double value)
    {
        return value > double(INT_MAX) ? INT_MAX : simde_mm_cvttsd_si32(simde_mm_load_sd(&value));
    }

    // How many 0 bits there are from the top on, and moving bits to the left or right. As on the console, a move by
    // 64 or more places gives 0
    inline uint64_t Cntlzd(uint64_t value) { return value == 0 ? 64 : uint64_t(__builtin_clzll(value)); }
    inline uint64_t Sld(uint64_t value, uint64_t count) { return (count & 0x40) ? 0 : value << (count & 0x3F); }
    inline uint64_t Srd(uint64_t value, uint64_t count) { return (count & 0x40) ? 0 : value >> (count & 0x3F); }
    inline uint64_t Rotl64(uint64_t value, int count) { return count == 0 ? value : (value << count) | (value >> (64 - count)); }
    inline uint32_t Rotl32(uint32_t value, int count) { return count == 0 ? value : (value << count) | (value >> (32 - count)); }

    // The upper 16 bits of a number: its sign, its exponent, and the first bits of its value. And the same number
    // with other ones
    inline uint32_t HighHalf(double value) { return uint32_t(Bits(value) >> 48); }
    inline double WithHighHalf(double value, uint32_t half)
    {
        return FromBits(uint64_t(half & 0xFFFF) << 48 | (Bits(value) & 0x0000FFFFFFFFFFFFull));
    }

    // Whether the processor treats tiny numbers as 0. The console's vector code wants that, so it can still be on
    // from there. The original function turns it off first
    inline bool FlushModeOn()
    {
        PPCFPSCRRegister host{};
        return (host.getcsr() & PPCFPSCRRegister::FlushMask) != 0;
    }

    // Turns that off as long as this object exists, and back on at the end. The vector code turns it on again
    // itself when it needs it, so nobody can tell the difference
    class FlushModeOff
    {
    public:
        // Remember how it was, and turn it off
        explicit FlushModeOff(PPCContext& ctx) : m_ctx(ctx), m_saved(ctx.fpscr.getcsr())
        {
            ctx.fpscr.csr = m_saved & ~uint32_t(PPCFPSCRRegister::FlushMask);
            ctx.fpscr.setcsr(ctx.fpscr.csr);
        }
        // Put it back at the end of the block. ctx has a copy of the processor's setting, and the recompiled code only looks at
        // the copy to see whether it must change anything: if just one of the two went back, it would go on with the wrong one
        ~FlushModeOff()
        {
            m_ctx.fpscr.csr = m_saved;
            m_ctx.fpscr.setcsr(m_saved);
        }
        FlushModeOff(const FlushModeOff&) = delete;
        FlushModeOff& operator=(const FlushModeOff&) = delete;

    private:
        PPCContext& m_ctx;
        uint32_t m_saved;
    };
}
