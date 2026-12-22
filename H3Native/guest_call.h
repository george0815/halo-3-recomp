// Calling the game's own functions from ours.
//
// Most of the game still runs as code that a program has made from the original ("recompiled"). It works with the
// console's registers, which are in ctx. By the console's rules the first eight values for a function go into r3 to
// r10, and what it returns comes back in r3.
//
//   Call(ctx, base, sub_XXXXXXXX, a, b, ...)  calls such a function, and gives r3
//   CallIndirect(ctx, base, address, a, ...)  the same for a function whose address is in the game's memory
//   GuestFrame frame(ctx, base, bytes)        room on the game's stack, for functions that store a result where they are
//                                             told to: frame.Address(0) is where it begins
//
// A called function gives r14 to r31 back as they were. All others can have changed afterwards: get what you need
// from ctx before the first call.

#pragma once

#include <ppc_recomp_shared.h>

#include <cstdint>

namespace h3::native
{
    using GuestFunction = PPCFunc*;

    namespace detail
    {
        // The register for the first, second... value: r3 to r10
        inline PPCRegister& ArgumentRegister(PPCContext& ctx, int index)
        {
            PPCRegister* registers[] = { &ctx.r3, &ctx.r4, &ctx.r5, &ctx.r6, &ctx.r7, &ctx.r8, &ctx.r9, &ctx.r10 };
            return *registers[index];
        }

        // Puts the values into r3, r4 and so on
        template <typename... Args>
        void SetArguments(PPCContext& ctx, Args... args)
        {
            static_assert(sizeof...(Args) <= 8, "more than 8 integer arguments go on the stack");
            int index = 0;
            ((ArgumentRegister(ctx, index++).u64 = uint64_t(uint32_t(args))), ...);
        }
    }

    // Calls one of the game's functions with whole numbers or addresses, and gives its r3
    template <typename... Args>
    uint32_t Call(PPCContext& ctx, uint8_t* base, GuestFunction function, Args... args)
    {
        detail::SetArguments(ctx, args...);
        function(ctx, base);
        return ctx.r3.u32;
    }

    // The same for a function whose address is only known when the game runs
    template <typename... Args>
    uint32_t CallIndirect(PPCContext& ctx, uint8_t* base, uint32_t address, Args... args)
    {
        detail::SetArguments(ctx, args...);
        PPC_CALL_INDIRECT_FUNC(address);
        return ctx.r3.u32;
    }

    // Makes room on the game's own stack, as long as this object exists. Functions that are called can store
    // their results there. At the new top it notes where the old one was, as the console's rules want it
    class GuestFrame
    {
    public:
        GuestFrame(PPCContext& ctx, uint8_t* base, uint32_t bytes) : m_ctx(ctx), m_saved(ctx.r1.u32)
        {
            constexpr uint32_t kLinkArea = 80;  // what callees may use above r1 (back chain, LR/CR save)
            uint32_t size = (bytes + kLinkArea + 15) & ~15u;
            m_ctx.r1.u64 = m_saved - size;
            PPC_STORE_U32(m_ctx.r1.u32, m_saved);  // back chain
            m_buffers = m_ctx.r1.u32 + kLinkArea;
        }
        // Gives the room back
        ~GuestFrame() { m_ctx.r1.u64 = m_saved; }
        GuestFrame(const GuestFrame&) = delete;
        GuestFrame& operator=(const GuestFrame&) = delete;

        // Where a place in this room is, for the called function
        uint32_t Address(uint32_t offset) const { return m_buffers + offset; }

    private:
        PPCContext& m_ctx;
        uint32_t m_saved;
        uint32_t m_buffers;
    };
}
