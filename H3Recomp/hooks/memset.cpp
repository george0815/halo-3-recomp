// In short: The game's function for filling memory with one value. In film tests it also clears a
// few bytes at the end of an object that the game forgets. It can also write down who fills a
// certain address, for finding faults.
//
// The game's memset (sub_8258E5C0).
//
// Film determinism (H3_LOCKSTEP + H3_AUDIO_LOCKSTEP): object memory is
// cleared to the end of its block. When an object's memory grows
// (sub_820E3120, a new block of its data), the game clears the bytes it
// asked for, but the object memory pool rounds each block up to 16 bytes
// (sub_82285E70), and the few bytes past the end keep whatever was there
// before: at a level load, what the menu's objects left. Never read, but
// they made two replays' states differ (Tsavo: objects f41712a1 +0xE24,
// ec050a8f +0x1540, ec6c0af6 +0x1F8 and the word after each).
//
// H3_LOG_MEMSET_AT=<guest address>[,...] (debugging): logs every call whose
// range covers one of those addresses: the caller, destination, fill byte
// and size. For finding who clears (or stops just short of) memory that
// keeps stale bytes.

#include <ppc_recomp_shared.h>

#include "config/env.h"
#include "hooks/tick_rate.h"

#include <cstdio>
#include <cstdlib>
#include <vector>

namespace
{
    // The addresses to watch, from H3_LOG_MEMSET_AT: hexadecimal, with commas between them
    const std::vector<uint32_t>& Watched()
    {
        static const std::vector<uint32_t> addresses = [] {
            std::vector<uint32_t> out;
            const char* spec = h3::EnvString("H3_LOG_MEMSET_AT");
            while (spec && *spec)
            {
                char* end;
                out.push_back(uint32_t(strtoul(spec, &end, 16)));
                spec = *end == ',' ? end + 1 : end + (*end != 0);
            }
            return out;
        }();
        return addresses;
    }
}

// void* memset(void* destination (r3), int fill (r4), size_t bytes (r5))
PPC_FUNC_IMPL(__imp__sub_8258E5C0);
PPC_FUNC(sub_8258E5C0)
{
    const auto& watched = Watched();
    if (!watched.empty())
    {
        uint32_t destination = ctx.r3.u32, bytes = ctx.r5.u32;
        for (uint32_t address : watched)
            if (address - destination < bytes || (address + 8 > destination && address < destination + bytes + 8))
                fprintf(stderr, "[memset] %08X: lr %08X dest %08X fill %02X bytes %X (end %08X) tick %u\n", address,
                        uint32_t(ctx.lr), destination, ctx.r4.u32 & 0xFF, bytes, destination + bytes,
                        h3::hooks::CurrentGameTick());
    }
    // The return address of the object data block clear in sub_820E3120.
    // Our version of that function (object_header_block_allocate, H3Native) sets the same one.
    constexpr uint32_t kObjectBlockClear = 0x820E321C;
    const bool film = h3::hooks::FilmDeterminism();
    if (film && uint32_t(ctx.lr) == kObjectBlockClear)
    {
        uint32_t end = ctx.r3.u32 + ctx.r5.u32;
        ctx.r5.u64 = ((end + 15) & ~15u) - ctx.r3.u32;
    }
    __imp__sub_8258E5C0(ctx, base);
}
