// Four numbers at once.
//
// The console's processor can calculate with four numbers (x, y, z, w) in one step. The game uses this where it has to
// be fast: matrices, long lists of points, and copying. In our code such a group of four is a `Four`, and calculating
// with it looks the same as with one number: `a * b + c` does it for x, for y, for z and for w.
//
//     // The point (x, y, z) turned and moved by a matrix with four rows
//     const Four point = LoadFour(at);
//     StoreFour(to, AllX(point) * right + AllY(point) * up + AllZ(point) * forward + position);
//
// Every operation here does exactly what the original instruction does (its name is at the end of each comment), down to
// the last bit. Two things to know:
//
//   * a * b + c rounds twice, once after each step. (The console's instruction rounds only once, but the recompiled game,
//     with which ours is compared, does it like this.)
//   * The original treats extremely small numbers (below about 1e-38) as 0 here, but not where it calculates with single
//     numbers. So put `FourMode fourMode(ctx);` in front of these calculations, in the smallest block { } around them.

#pragma once

#include "replace.h"

#include <bit>
#include <cstddef>
#include <cstdint>

namespace h3::native
{
    // Our lanes run from x to w. The recompiled game keeps them the other way round (w first), because it turns all 16
    // bytes around when it loads them. That can't be seen from outside, except in the registers of ctx: FromRegister and
    // ToRegister turn them
    struct Four
    {
        simde__m128 lanes;

        float operator[](size_t which) const
        {
            alignas(16) float all[4];
            simde_mm_store_ps(all, lanes);
            return all[which];
        }
        simde__m128i Bits() const { return simde_mm_castps_si128(lanes); }
        static Four FromBits(simde__m128i bits) { return {simde_mm_castsi128_ps(bits)}; }
    };

    // Makes extremely small numbers count as 0 as long as this object exists. At the end it is as before
    class FourMode
    {
    public:
        explicit FourMode(PPCContext& ctx) : m_ctx(ctx), m_saved(ctx.fpscr.getcsr())
        {
            m_ctx.fpscr.csr = m_saved | uint32_t(PPCFPSCRRegister::FlushMask);
            m_ctx.fpscr.setcsr(m_ctx.fpscr.csr);
        }
        ~FourMode()
        {
            m_ctx.fpscr.csr = m_saved;
            m_ctx.fpscr.setcsr(m_saved);
        }
        FourMode(const FourMode&) = delete;
        FourMode& operator=(const FourMode&) = delete;

    private:
        PPCContext& m_ctx;
        uint32_t m_saved;
    };

    // --- Making them ---

    // The same number four times
    inline Four AllOf(float number) { return {simde_mm_set1_ps(number)}; }
    // The same 32 bits four times (vspltisw)
    inline Four AllBits(uint32_t bits) { return Four::FromBits(simde_mm_set1_epi32(int(bits))); }
    inline Four FourZeros() { return {simde_mm_setzero_ps()}; }
    inline Four MakeFour(float x, float y, float z, float w) { return {simde_mm_setr_ps(x, y, z, w)}; }

    // --- Memory. The game's memory has the bytes of each number in the other order ---

    namespace detail
    {
        inline simde__m128i TurnBytes(simde__m128i four)
        {
            return simde_mm_shuffle_epi8(four, simde_mm_setr_epi8(3, 2, 1, 0, 7, 6, 5, 4, 11, 10, 9, 8, 15, 14, 13, 12));
        }
    }

    // The four numbers at an address. It is rounded down to a multiple of 16, as the original does (lvx)
    inline Four LoadFour(uint32_t address)
    {
        return Four::FromBits(detail::TurnBytes(simde_mm_loadu_si128(
            reinterpret_cast<const simde__m128i*>(&h3::GuestRef<uint32_t>(address & ~15u)))));
    }

    // Writes four numbers, rounded down in the same way (stvx)
    inline void StoreFour(uint32_t address, Four four)
    {
        simde_mm_storeu_si128(reinterpret_cast<simde__m128i*>(&h3::GuestRef<uint32_t>(address & ~15u)),
            detail::TurnBytes(four.Bits()));
    }

    // Four numbers at any address (lvlx and lvrx, put together with vor)
    inline Four LoadFourAnywhere(uint32_t address)
    {
        return Four::FromBits(detail::TurnBytes(simde_mm_loadu_si128(
            reinterpret_cast<const simde__m128i*>(&h3::GuestRef<uint32_t>(address)))));
    }

    // The bytes from an address up to the next multiple of 16; the rest is 0 (lvlx). Together with AllX this is how the
    // original loads one number four times: write AllOf(LoadFloat(address)) for that
    inline Four LoadFourUpToEdge(uint32_t address)
    {
        uint8_t all[16] = {};
        for (uint32_t i = 0; i < 16 - (address & 15); i++)
            all[i] = h3::GuestRef<uint8_t>(address + i);
        return Four::FromBits(detail::TurnBytes(simde_mm_loadu_si128(reinterpret_cast<const simde__m128i*>(all))));
    }

    // The other part: the bytes from the last multiple of 16 up to an address, at the end of the four; the rest is 0 (lvrx)
    inline Four LoadFourFromEdge(uint32_t address)
    {
        uint8_t all[16] = {};
        const uint32_t count = address & 15;
        for (uint32_t i = 0; i < count; i++)
            all[16 - count + i] = h3::GuestRef<uint8_t>(address - count + i);
        return Four::FromBits(detail::TurnBytes(simde_mm_loadu_si128(reinterpret_cast<const simde__m128i*>(all))));
    }

    // Writes only one of the four: the one that belongs to this place in its row of 16 bytes (stvewx)
    inline void StoreOneOfFour(uint32_t address, Four four)
    {
        alignas(16) uint32_t all[4];
        simde_mm_store_si128(reinterpret_cast<simde__m128i*>(all), four.Bits());
        h3::GuestRef<uint32_t>(address & ~3u) = all[(address & 15) >> 2];
    }

    // --- Registers, for functions that hand over a Four in one ---

    inline Four FromRegister(const PPCVRegister& reg)
    {
        return Four::FromBits(simde_mm_shuffle_epi32(simde_mm_loadu_si128(reinterpret_cast<const simde__m128i*>(reg.u32)), 0x1B));
    }
    inline void ToRegister(PPCVRegister& reg, Four four)
    {
        simde_mm_storeu_si128(reinterpret_cast<simde__m128i*>(reg.u32), simde_mm_shuffle_epi32(four.Bits(), 0x1B));
    }

    // --- Calculating: each number with the one in the same place ---

    inline Four operator+(Four a, Four b) { return {simde_mm_add_ps(a.lanes, b.lanes)}; }  // vaddfp
    inline Four operator-(Four a, Four b) { return {simde_mm_sub_ps(a.lanes, b.lanes)}; }  // vsubfp
    inline Four operator*(Four a, Four b) { return {simde_mm_mul_ps(a.lanes, b.lanes)}; }  // vmulfp128
    // Turns the sign around. The original's "c - a * b" is -(a * b - c), and has to be written like that: it gives -0
    // where c - a * b gives 0 (vnmsubfp)
    inline Four operator-(Four a) { return {simde_mm_xor_ps(a.lanes, simde_mm_set1_ps(-0.0f))}; }

    inline Four Larger(Four a, Four b) { return {simde_mm_max_ps(a.lanes, b.lanes)}; }                       // vmaxfp
    inline Four Smaller(Four a, Four b) { return {simde_mm_min_ps(a.lanes, b.lanes)}; }                      // vminfp
    inline Four OneOver(Four a) { return {simde_mm_div_ps(simde_mm_set1_ps(1), a.lanes)}; }                  // vrefp
    inline Four OneOverRoot(Four a) { return {simde_mm_div_ps(simde_mm_set1_ps(1), simde_mm_sqrt_ps(a.lanes))}; }  // vrsqrtefp

    // a.x * b.x + a.y * b.y + a.z * b.z, as the same number four times. Used for lengths and angles (vmsum3fp128).
    // The recompiled game adds them up from the last one to the first, and another order would change the last bit
    inline Four Dot3(Four a, Four b)
    {
        return {simde_mm_dp_ps(simde_mm_permute_ps(a.lanes, 0x1B), simde_mm_permute_ps(b.lanes, 0x1B), 0xEF)};
    }
    // The same with w as well (vmsum4fp128)
    inline Four Dot4(Four a, Four b)
    {
        return {simde_mm_dp_ps(simde_mm_permute_ps(a.lanes, 0x1B), simde_mm_permute_ps(b.lanes, 0x1B), 0xFF)};
    }

    // --- Choosing and moving places ---

    inline Four AllX(Four a) { return {simde_mm_permute_ps(a.lanes, 0x00)}; }  // vspltw 0
    inline Four AllY(Four a) { return {simde_mm_permute_ps(a.lanes, 0x55)}; }  // vspltw 1
    inline Four AllZ(Four a) { return {simde_mm_permute_ps(a.lanes, 0xAA)}; }  // vspltw 2
    inline Four AllW(Four a) { return {simde_mm_permute_ps(a.lanes, 0xFF)}; }  // vspltw 3

    namespace detail
    {
        // Four letters that name places: "yzxw"
        struct Places
        {
            int order = 0;
            consteval Places(const char (&letters)[5])
            {
                for (int i = 0; i < 4; i++)
                    order |= Number(letters[i]) << (2 * i);
            }
            static consteval int Number(char letter)
            {
                switch (letter)
                {
                    case 'x': return 0;
                    case 'y': return 1;
                    case 'z': return 2;
                    case 'w': return 3;
                }
                throw "only x, y, z and w";
            }
        };

        // Some of the letters x, y, z, w: "zw"
        struct Which
        {
            int bits = 0;
            template <size_t N>
            consteval Which(const char (&letters)[N])
            {
                for (size_t i = 0; i + 1 < N; i++)
                    bits |= 1 << Places::Number(letters[i]);
            }
        };
    }

    // Puts the numbers in another order: Arrange<"yzxw">(a) has a's y first, then its z, x and w (vpermwi128)
    template <detail::Places places>
    inline Four Arrange(Four a)
    {
        return {simde_mm_permute_ps(a.lanes, places.order)};
    }

    // a, but with some places taken from b: With<"w">(a, b) is a.x, a.y, a.z, b.w.
    // The original can turn b around at the same time (vrlimi128 a, b, places, turn: x = 8, y = 4, z = 2, w = 1).
    // Write that as an Arrange of b: "yzwx" for a turn of 1, "zwxy" for 2 and "wxyz" for 3
    template <detail::Which which>
    inline Four With(Four a, Four b)
    {
        return {simde_mm_blend_ps(a.lanes, b.lanes, which.bits)};
    }

    inline Four FirstHalves(Four a, Four b) { return {simde_mm_unpacklo_ps(a.lanes, b.lanes)}; }   // a.x b.x a.y b.y (vmrghw)
    inline Four SecondHalves(Four a, Four b) { return {simde_mm_unpackhi_ps(a.lanes, b.lanes)}; }  // a.z b.z a.w b.w (vmrglw)
    inline Four EndAndBegin(Four a, Four b) { return {simde_mm_shuffle_ps(a.lanes, b.lanes, 0x4E)}; }  // a.z a.w b.x b.y (vsldoi 8)

    // Bytes that go on from a into b: ShiftIn<4>(a, b) is a.y, a.z, a.w, b.x (vsldoi)
    template <int bytes>
    inline Four ShiftIn(Four a, Four b)
    {
        return Four::FromBits(detail::TurnBytes(simde_mm_alignr_epi8(detail::TurnBytes(b.Bits()), detail::TurnBytes(a.Bits()), bytes)));
    }

    // Each of the four has room for two numbers of 16 bits, the upper one counts as the first. From two fours a and b:
    // the first four numbers of each in turns, a b a b .. (vmrghh); the last four (vmrglh); one of the eight, eight times (vsplth)
    namespace detail
    {
        inline simde__m128i TurnShorts(Four a) { return simde_mm_shufflehi_epi16(simde_mm_shufflelo_epi16(a.Bits(), 0xB1), 0xB1); }
    }
    inline Four FirstShorts(Four a, Four b)
    {
        return Four::FromBits(simde_mm_unpacklo_epi16(detail::TurnShorts(b), detail::TurnShorts(a)));
    }
    inline Four SecondShorts(Four a, Four b)
    {
        return Four::FromBits(simde_mm_unpackhi_epi16(detail::TurnShorts(b), detail::TurnShorts(a)));
    }
    template <int which>
    inline Four AllShort(Four a)
    {
        alignas(16) uint32_t all[4];
        simde_mm_store_si128(reinterpret_cast<simde__m128i*>(all), a.Bits());
        const uint32_t one = all[which / 2] >> (which % 2 == 0 ? 16 : 0) & 0xFFFF;
        return AllBits(one << 16 | one);
    }

    // --- Questions: the answer has all bits on where it is true, and none where it isn't ---

    inline Four IsGreater(Four a, Four b) { return {simde_mm_cmpgt_ps(a.lanes, b.lanes)}; }         // vcmpgtfp
    inline Four IsGreaterOrEqual(Four a, Four b) { return {simde_mm_cmpge_ps(a.lanes, b.lanes)}; }  // vcmpgefp
    inline Four IsEqual(Four a, Four b) { return {simde_mm_cmpeq_ps(a.lanes, b.lanes)}; }           // vcmpeqfp
    // b where the answer is true, a where it isn't (vsel a, b, answer)
    inline Four Choose(Four a, Four b, Four answer)
    {
        return {simde_mm_or_ps(simde_mm_andnot_ps(answer.lanes, a.lanes), simde_mm_and_ps(answer.lanes, b.lanes))};
    }

    inline Four operator&(Four a, Four b) { return {simde_mm_and_ps(a.lanes, b.lanes)}; }  // vand
    inline Four operator|(Four a, Four b) { return {simde_mm_or_ps(a.lanes, b.lanes)}; }   // vor
    inline Four operator^(Four a, Four b) { return {simde_mm_xor_ps(a.lanes, b.lanes)}; }  // vxor

    // --- Whole numbers and small numbers ---

    // Four whole numbers, each made into a fraction and divided by 2 a few times (vcfsx a, times)
    inline Four FromWholes(Four a, int times = 0)
    {
        return {simde_mm_mul_ps(simde_mm_cvtepi32_ps(a.Bits()), simde_mm_set1_ps(1.0f / float(1u << times)))};
    }
    // The other way round, first multiplied by 2 a few times. What is too large becomes the largest whole number (vctsxs)
    inline Four ToWholes(Four a, int times = 0)
    {
        return Four::FromBits(simde_mm_vctsxs(simde_mm_mul_ps(a.lanes, simde_mm_set1_ps(float(1u << times)))));
    }

    // Four fractions of 16 bits each, packed in z and w (vupkd3d128 a, 20)
    inline Four UnpackHalves(Four a)
    {
        alignas(16) uint32_t all[4];
        simde_mm_store_si128(reinterpret_cast<simde__m128i*>(all), a.Bits());
        return MakeFour(ppc_unpack_half(uint16_t(all[2] >> 16)), ppc_unpack_half(uint16_t(all[2])),
            ppc_unpack_half(uint16_t(all[3] >> 16)), ppc_unpack_half(uint16_t(all[3])));
    }

    // Two of them, packed in w; z is 0 and w is 1 (vupkd3d128 a, 12)
    inline Four UnpackTwoHalves(Four a)
    {
        alignas(16) uint32_t all[4];
        simde_mm_store_si128(reinterpret_cast<simde__m128i*>(all), a.Bits());
        return MakeFour(ppc_unpack_half(uint16_t(all[3] >> 16)), ppc_unpack_half(uint16_t(all[3])), 0.0f, 1.0f);
    }

    // A color of 4 bytes, packed in w: red, green, blue and alpha go to x, y, z and w, each added to the last bits of 1.0
    // (vupkd3d128 a, 0)
    inline Four UnpackColor(Four a)
    {
        alignas(16) uint32_t all[4];
        simde_mm_store_si128(reinterpret_cast<simde__m128i*>(all), a.Bits());
        const auto close = [](uint32_t byte) { return std::bit_cast<float>(0x3F800000u | (byte & 0xFF)); };
        return MakeFour(close(all[3] >> 16), close(all[3] >> 8), close(all[3]), close(all[3] >> 24));
    }

    // Four whole numbers of 16 bits each, packed in z and w, added to the last bits of 3.0: so -32768..32767 become numbers
    // close to 3, and a subtraction and a multiplication make them -1..1 (vupkd3d128 a, 16)
    inline Four UnpackShortsAtThree(Four a)
    {
        alignas(16) uint32_t all[4];
        simde_mm_store_si128(reinterpret_cast<simde__m128i*>(all), a.Bits());
        const auto close = [](uint32_t number) { return std::bit_cast<float>(0x40400000u + uint32_t(int32_t(int16_t(number)))); };
        return MakeFour(close(all[2] >> 16), close(all[2]), close(all[3] >> 16), close(all[3]));
    }

    // Two of them, packed in w; z is 0 and w is 1 (vupkd3d128 a, 4)
    inline Four UnpackTwoShortsAtThree(Four a)
    {
        alignas(16) uint32_t all[4];
        simde_mm_store_si128(reinterpret_cast<simde__m128i*>(all), a.Bits());
        const auto close = [](uint32_t number) { return std::bit_cast<float>(0x40400000u + uint32_t(int32_t(int16_t(number)))); };
        return MakeFour(close(all[3] >> 16), close(all[3]), 0.0f, 1.0f);
    }
}
