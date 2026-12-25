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

#include "original_stack_room.h"

#include <ppc_recomp_shared.h>

#include <algorithm>
#include <cstdint>
#include <type_traits>

namespace h3::native
{
    using GuestFunction = PPCFunc*;

    // An argument that fills its whole 64-bit register. Most are 32 bits, and Call cuts everything else down to that. But some
    // functions take a pair of flag words, a key or a big counter in one register: write Whole{ctx.r3.u64} for those
    struct Whole
    {
        uint64_t bits;
    };

    namespace detail
    {
        // The register for the first, second... value: r3 to r10
        inline PPCRegister& ArgumentRegister(PPCContext& ctx, int index)
        {
            PPCRegister* registers[] = { &ctx.r3, &ctx.r4, &ctx.r5, &ctx.r6, &ctx.r7, &ctx.r8, &ctx.r9, &ctx.r10 };
            return *registers[index];
        }

        // What an argument looks like in its register: 32 bits, unless it was marked as Whole
        template <typename Arg>
        uint64_t RegisterValue(Arg argument)
        {
            if constexpr (std::is_same_v<Arg, Whole>)
                return argument.bits;
            else
                return uint32_t(argument);
        }

        // Puts the values into r3, r4 and so on
        template <typename... Args>
        void SetArguments(PPCContext& ctx, Args... args)
        {
            static_assert(sizeof...(Args) <= 8, "more than 8 integer arguments go on the stack");
            int index = 0;
            ((ArgumentRegister(ctx, index++).u64 = RegisterValue(args)), ...);
        }
    }

    // Takes the room on the stack that the original would take now, as long as this object exists. Does nothing if a GuestFrame
    // has it already
    class StackRoom
    {
    public:
        explicit StackRoom(PPCContext& ctx) : m_ctx(ctx), m_saved(ctx.r1.u64)
        {
            const uint32_t room = ReservedStackRoom(ctx);
            if (room == 0)
                return;
            m_ctx.r1.u64 = ctx.r1.u32 - room;
            GuestRef<uint32_t>(m_ctx.r1.u32) = uint32_t(m_saved);  // each one notes where the one before it is
        }
        // Gives the room back
        ~StackRoom() { m_ctx.r1.u64 = m_saved; }
        StackRoom(const StackRoom&) = delete;
        StackRoom& operator=(const StackRoom&) = delete;

    private:
        PPCContext& m_ctx;
        uint64_t m_saved;
    };

    // The console has two ways to treat numbers that are almost 0 (smaller than about 1e-38): usual arithmetic keeps them, vector
    // instructions make them 0 ("flush mode"). A called function can leave the second way switched on, and then our own arithmetic
    // after the call would lose such numbers. The original switches back after each call; this does the same for ours: as long as
    // this object exists the called function may change it, and at the end it is as before
    class KeepFlushMode
    {
    public:
        explicit KeepFlushMode(PPCContext& ctx) : m_ctx(ctx), m_before(ctx.fpscr.csr & kMask) {}
        ~KeepFlushMode()
        {
            if ((m_ctx.fpscr.csr & kMask) == m_before)
                return;
            m_ctx.fpscr.csr = (m_ctx.fpscr.csr & ~kMask) | m_before;
            m_ctx.fpscr.setcsr(m_ctx.fpscr.csr);
        }
        KeepFlushMode(const KeepFlushMode&) = delete;
        KeepFlushMode& operator=(const KeepFlushMode&) = delete;

    private:
        static constexpr uint32_t kMask = uint32_t(PPCFPSCRRegister::FlushMask);
        PPCContext& m_ctx;
        const uint32_t m_before;
    };

    // Calls one of the game's functions with whole numbers or addresses, and gives its r3
    template <typename... Args>
    uint32_t Call(PPCContext& ctx, uint8_t* base, GuestFunction function, Args... args)
    {
        detail::SetArguments(ctx, args...);
        StackRoom room(ctx);
        KeepFlushMode mode(ctx);
        function(ctx, base);
        return ctx.r3.u32;
    }

    // The same for a function whose address is only known when the game runs
    template <typename... Args>
    uint32_t CallIndirect(PPCContext& ctx, uint8_t* base, uint32_t address, Args... args)
    {
        detail::SetArguments(ctx, args...);
        StackRoom room(ctx);
        KeepFlushMode mode(ctx);
        PPC_CALL_INDIRECT_FUNC(address);
        return ctx.r3.u32;
    }

    // Makes room on the game's own stack, as long as this object exists. Functions that are called can store
    // their results there. At the new top it notes where the old one was, as the console's rules want it
    class GuestFrame
    {
    public:
        GuestFrame(PPCContext& ctx, uint8_t* base, uint32_t bytes) : m_ctx(ctx), m_saved(ctx.r1.u64)
        {
            constexpr uint32_t kLinkArea = 80;  // what callees may use above r1 (back chain, LR/CR save)
            // At least as much as the original takes
            const uint32_t before = ctx.r1.u32, size = std::max((bytes + kLinkArea + 15) & ~15u, ReservedStackRoom(ctx));
            m_ctx.r1.u64 = before - size;
            PPC_STORE_U32(m_ctx.r1.u32, before);  // back chain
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
        uint64_t m_saved;  // with the note about the room, which counts again afterwards
        uint32_t m_buffers;
    };
}
