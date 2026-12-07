// H3_LOG_SOUND_SLOTS=1 (debugging): logs the TLS 4 data array (28-byte
// looping sound instances; names unconfirmed) as it changes: each allocation
// in sub_821FC710 (looping sound start) with its handle, the array's next
// index / first unallocated index and active bits, and each call of the two
// functions seen deleting from it (sub_821FE5C0, sub_821FC268) with the
// active bits before and after. Lines go to stderr prefixed [sndslot].

#include "config/env.h"
#include "memory.h"

#include <ppc_recomp_shared.h>

#include <cstdint>
#include <cstdio>
#include <string>

namespace
{
    constexpr uint32_t kTlsGameTime = 188;
    constexpr uint32_t kGameTimeTick = 12;
    constexpr uint32_t kTlsSlotArray = 4;
    constexpr uint32_t kMaximumCount = 32, kNextIndex = 52, kFirstUnallocated = 56, kActiveBits = 72;

    bool Enabled()
    {
        static const bool on = h3::EnvFlag("H3_LOG_SOUND_SLOTS");
        return on;
    }

    uint32_t GameTick(const PPCContext& ctx)
    {
        uint32_t gameTime = h3::GuestRef<uint32_t>(uint32_t(h3::GuestRef<uint32_t>(ctx.r13.u32)) + kTlsGameTime);
        return gameTime ? uint32_t(h3::GuestRef<uint32_t>(gameTime + kGameTimeTick)) : 0u;
    }

    uint32_t SlotArray(const PPCContext& ctx)
    {
        return h3::GuestRef<uint32_t>(uint32_t(h3::GuestRef<uint32_t>(ctx.r13.u32)) + kTlsSlotArray);
    }

    // "next/first bits..." for the array (bits as hex words).
    std::string ArrayState(uint32_t array)
    {
        if (array == 0)
            return "none";
        char buffer[64];
        uint32_t maximum = h3::GuestRef<uint32_t>(array + kMaximumCount);
        snprintf(buffer, sizeof buffer, "next %d first %d bits", int32_t(uint32_t(h3::GuestRef<uint32_t>(array + kNextIndex))),
                 int32_t(uint32_t(h3::GuestRef<uint32_t>(array + kFirstUnallocated))));
        std::string out = buffer;
        uint32_t bits = h3::GuestRef<uint32_t>(array + kActiveBits);
        for (uint32_t word = 0; word < (maximum + 31) / 32 && word < 16; word++)
        {
            snprintf(buffer, sizeof buffer, " %08X", uint32_t(h3::GuestRef<uint32_t>(bits + word * 4)));
            out += buffer;
        }
        return out;
    }
}

PPC_FUNC_IMPL(__imp__sub_821FC710);
PPC_FUNC(sub_821FC710)
{
    if (!Enabled())
    {
        __imp__sub_821FC710(ctx, base);
        return;
    }
    uint32_t lr = uint32_t(ctx.lr), sound = ctx.r4.u32;
    std::string before = ArrayState(SlotArray(ctx));
    __imp__sub_821FC710(ctx, base);
    fprintf(stderr, "[sndslot] tick %u new %08X sound %08X lr %08X | %s\n", GameTick(ctx), ctx.r3.u32, sound, lr, before.c_str());
}

PPC_FUNC_IMPL(__imp__sub_821FE5C0);
PPC_FUNC(sub_821FE5C0)
{
    if (!Enabled())
    {
        __imp__sub_821FE5C0(ctx, base);
        return;
    }
    uint32_t lr = uint32_t(ctx.lr), handle = ctx.r3.u32;
    std::string before = ArrayState(SlotArray(ctx));
    __imp__sub_821FE5C0(ctx, base);
    std::string after = ArrayState(SlotArray(ctx));
    if (after != before)
        fprintf(stderr, "[sndslot] tick %u upd %08X lr %08X ret %08X | %s -> %s\n", GameTick(ctx), handle, lr, ctx.r3.u32, before.c_str(),
                after.c_str());
}

PPC_FUNC_IMPL(__imp__sub_821FC268);
PPC_FUNC(sub_821FC268)
{
    if (!Enabled())
    {
        __imp__sub_821FC268(ctx, base);
        return;
    }
    uint32_t lr = uint32_t(ctx.lr), arg = ctx.r3.u32;
    std::string before = ArrayState(SlotArray(ctx));
    __imp__sub_821FC268(ctx, base);
    std::string after = ArrayState(SlotArray(ctx));
    if (after != before)
        fprintf(stderr, "[sndslot] tick %u sweep %08X lr %08X | %s -> %s\n", GameTick(ctx), arg, lr, before.c_str(), after.c_str());
}
