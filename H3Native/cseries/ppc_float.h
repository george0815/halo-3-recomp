// The recompiled code's floating-point and 64-bit integer operations, for
// decompiled code that must match it bit for bit (docs/ROADMAP.md 6.2,
// cseries: math). The CRT math functions (sine, exp, log, fmod, ...)
// compute their results with polynomial and table code whose every step
// has to be repeated in the same order; these helpers are the recompiler's
// own expressions (XenonRecomp: fctid / fctidz / fctiwz through simde,
// fmadd as an unfused a * b + c, fsel as >= 0.0), so a port reads like its
// listing. H3Native builds with no FMA, so a * b + c is never contracted.
//
// Functions that return a full double in f1 AND store (most CRT math
// spills f1 / f2 into its caller's parameter area) use replace.h's
// H3_REPLACE_STORES_DOUBLE.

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

    // lfd / lfs from guest memory (the constant tables are read where the
    // original reads them, not copied).
    inline double LoadDouble(uint32_t address)
    {
        return FromBits(uint64_t(objects::Load32(address)) << 32 | objects::Load32(address + 4));
    }
    inline double LoadSingle(uint32_t address) { return double(objects::LoadFloat(address)); }
    inline uint64_t Load64(uint32_t address) { return uint64_t(objects::Load32(address)) << 32 | objects::Load32(address + 4); }

    // fabs / fneg: bit operations (NaN payloads kept, -0.0 handled).
    inline double Abs(double value) { return FromBits(Bits(value) & ~kSignBit); }
    inline double Neg(double value) { return FromBits(Bits(value) ^ kSignBit); }

    // fsel: a >= 0.0 ? b : c (NaN picks c).
    inline double Fsel(double a, double b, double c) { return a >= 0.0 ? b : c; }
    // fnmsub: -(a * b - c), not c - a * b (the sign of a zero result).
    inline double Fnmsub(double a, double b, double c) { return -(a * b - c); }

    // fctid (host rounding mode) / fctidz / fctiwz: LLONG_MAX / INT_MAX
    // above the range, the x86 "integer indefinite" below it and for NaN.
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

    // cntlzd / sld / srd as recompiled (shift counts: bit 0x40 gives 0).
    inline uint64_t Cntlzd(uint64_t value) { return value == 0 ? 64 : uint64_t(__builtin_clzll(value)); }
    inline uint64_t Sld(uint64_t value, uint64_t count) { return (count & 0x40) ? 0 : value << (count & 0x3F); }
    inline uint64_t Srd(uint64_t value, uint64_t count) { return (count & 0x40) ? 0 : value >> (count & 0x3F); }
    inline uint64_t Rotl64(uint64_t value, int count) { return count == 0 ? value : (value << count) | (value >> (64 - count)); }
    inline uint32_t Rotl32(uint32_t value, int count) { return count == 0 ? value : (value << count) | (value >> (32 - count)); }

    // A double's sign / exponent / top mantissa halfword (what lhz of a
    // stored double reads) and the double with it replaced (sth + lfd).
    inline uint32_t HighHalf(double value) { return uint32_t(Bits(value) >> 48); }
    inline double WithHighHalf(double value, uint32_t half)
    {
        return FromBits(uint64_t(half & 0xFFFF) << 48 | (Bits(value) & 0x0000FFFFFFFFFFFFull));
    }

    // Whether the host is in flush-to-zero / denormals-are-zero mode (left
    // on by recompiled VMX code). The originals turn it off first
    // (disableFlushMode); a replacement can't (the context it gets is a
    // copy), so the math ports decline then and the original runs.
    inline bool FlushModeOn()
    {
        PPCFPSCRRegister host{};
        return (host.getcsr() & PPCFPSCRRegister::FlushMask) != 0;
    }

    // Turns that mode off for a replacement's lifetime, on the host and in
    // the context its callees get, and back on at the end. Recompiled code
    // sets the mode it needs again after every call, so a caller can't tell
    // that the original would have left it off.
    class FlushModeOff
    {
    public:
        explicit FlushModeOff(PPCContext& ctx) : m_saved(ctx.fpscr.getcsr())
        {
            ctx.fpscr.csr = m_saved & ~uint32_t(PPCFPSCRRegister::FlushMask);
            ctx.fpscr.setcsr(ctx.fpscr.csr);
        }
        ~FlushModeOff()
        {
            PPCFPSCRRegister host{};
            host.setcsr(m_saved);
        }
        FlushModeOff(const FlushModeOff&) = delete;
        FlushModeOff& operator=(const FlushModeOff&) = delete;

    private:
        uint32_t m_saved;
    };
}
