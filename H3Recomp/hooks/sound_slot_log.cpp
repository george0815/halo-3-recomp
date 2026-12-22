// In short: For finding faults: writes down how the list of looping sounds (engines, wind, music)
// changes.
//
// H3_LOG_SOUND_SLOTS=1 (debugging): logs the TLS 4 data array (28-byte
// looping sound instances; names unconfirmed) as it changes: each allocation
// in sub_821FC710 (looping sound start) with its handle, the array's next
// index / first unallocated index and active bits, and each call of the two
// functions seen deleting from it (sub_821FE5C0, sub_821FC268) with the
// active bits before and after. Lines go to stderr prefixed [sndslot].
// H3_LOG_SOUND_SLOT_ENTRY=<handle hex>[,<handle>...] also logs that slot's
// 28 bytes before and after every sub_821FE5C0 call on it ([sndentry]).

#include "apu/audio_system.h"
#include "config/env.h"
#include "memory.h"

#include <ppc_recomp_shared.h>

#include <cstdint>
#include <cstdio>
#include "hooks/tick_rate.h"
#include "kernel/thread.h"

#include <algorithm>
#include <map>
#include <mutex>
#include <tuple>
#include <cstdlib>
#include <string>
#include <vector>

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

    // The number of the present tick, from the game's clock
    uint32_t GameTick(const PPCContext& ctx)
    {
        uint32_t gameTime = h3::GuestRef<uint32_t>(uint32_t(h3::GuestRef<uint32_t>(ctx.r13.u32)) + kTlsGameTime);
        return gameTime ? uint32_t(h3::GuestRef<uint32_t>(gameTime + kGameTimeTick)) : 0u;
    }

    // Where the array of looping sounds is
    uint32_t SlotArray(const PPCContext& ctx)
    {
        return h3::GuestRef<uint32_t>(uint32_t(h3::GuestRef<uint32_t>(ctx.r13.u32)) + kTlsSlotArray);
    }

    // A slot's 28 bytes as hex words.
    std::string EntryBytes(uint32_t entry)
    {
        std::string out;
        char buffer[16];
        for (uint32_t i = 0; i < 28; i += 4)
        {
            snprintf(buffer, sizeof buffer, "%s%08X", i ? " " : "", uint32_t(h3::GuestRef<uint32_t>(entry + i)));
            out += buffer;
        }
        return out;
    }

    // "next/first bits..." for the array (bits as hex words).
    std::string ArrayState(uint32_t array)
    {
        if (array == 0)
            return "none";
        // Which place is given out next, and how many have been used at all
        char buffer[64];
        uint32_t maximum = h3::GuestRef<uint32_t>(array + kMaximumCount);
        snprintf(buffer, sizeof buffer, "next %d first %d bits", int32_t(uint32_t(h3::GuestRef<uint32_t>(array + kNextIndex))),
                 int32_t(uint32_t(h3::GuestRef<uint32_t>(array + kFirstUnallocated))));
        std::string out = buffer;
        // One bit for each place: is it in use?
        uint32_t bits = h3::GuestRef<uint32_t>(array + kActiveBits);
        for (uint32_t word = 0; word < (maximum + 31) / 32 && word < 16; word++)
        {
            snprintf(buffer, sizeof buffer, " %08X", uint32_t(h3::GuestRef<uint32_t>(bits + word * 4)));
            out += buffer;
        }
        return out;
    }
}

// A looping sound begins
PPC_FUNC_IMPL(__imp__sub_821FC710);
PPC_FUNC(sub_821FC710)
{
    if (!Enabled())
    {
        __imp__sub_821FC710(ctx, base);
        return;
    }
    // Note how the list was before, let the original do its work, and write down both
    uint32_t lr = uint32_t(ctx.lr), sound = ctx.r4.u32;
    std::string before = ArrayState(SlotArray(ctx));
    __imp__sub_821FC710(ctx, base);
    fprintf(stderr, "[sndslot] tick %u new %08X sound %08X lr %08X | %s\n", GameTick(ctx), ctx.r3.u32, sound, lr, before.c_str());
}

// A looping sound is updated, or ends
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
    // Which ones to watch closely (numbers with commas between them)
    static const std::vector<uint32_t> watched = []
    {
        std::vector<uint32_t> list;
        if (const char* text = h3::EnvString("H3_LOG_SOUND_SLOT_ENTRY"))
            for (const char* p = text; *p;)
            {
                char* next;
                uint32_t value = uint32_t(strtoul(p, &next, 16));
                if (next == p)
                    break;
                list.push_back(value);
                p = *next == ',' ? next + 1 : next;
            }
        return list;
    }();
    bool watch = std::find(watched.begin(), watched.end(), handle) != watched.end();
    uint32_t entry = 0;
    std::string entryBefore;
    // Watch this one: note its data before
    if (watch && SlotArray(ctx))
    {
        entry = uint32_t(h3::GuestRef<uint32_t>(SlotArray(ctx) + 68)) + (handle & 0xFFFF) * 28;
        entryBefore = EntryBytes(entry);
    }
    __imp__sub_821FE5C0(ctx, base);
    if (entry)
    {
        // Listener 0: TLS 716 + 272 (position, 3 reals) and the sound
        // listeners block (*0x827D1F10, 80 bytes each) first 32 bytes.
        uint32_t tls716 = h3::GuestRef<uint32_t>(uint32_t(h3::GuestRef<uint32_t>(ctx.r13.u32)) + 716);
        uint32_t listeners = h3::GuestRef<uint32_t>(0x827D1F10u);
        std::string where;
        char buffer[16];
        for (uint32_t i = 0; tls716 && i < 12; i += 4)
        {
            snprintf(buffer, sizeof buffer, " %08X", uint32_t(h3::GuestRef<uint32_t>(tls716 + 272 + i)));
            where += buffer;
        }
        where += " |";
        for (uint32_t i = 0; listeners && i < 32; i += 4)
        {
            snprintf(buffer, sizeof buffer, " %08X", uint32_t(h3::GuestRef<uint32_t>(listeners + i)));
            where += buffer;
        }
        fprintf(stderr, "[sndentry] tick %u %08X @%08X %s -> %s ret %08X listener@%08X%s\n", GameTick(ctx), handle, entry, entryBefore.c_str(),
                EntryBytes(entry).c_str(), ctx.r3.u32, tls716 + 272, where.c_str());
    }
    std::string after = ArrayState(SlotArray(ctx));
    if (after != before)
        fprintf(stderr, "[sndslot] tick %u upd %08X lr %08X ret %08X | %s -> %s\n", GameTick(ctx), handle, lr, ctx.r3.u32, before.c_str(),
                after.c_str());
}

// Looks through the list, and removes what has ended
PPC_FUNC_IMPL(__imp__sub_821FC268);
PPC_FUNC(sub_821FC268)
{
    if (!Enabled())
    {
        __imp__sub_821FC268(ctx, base);
        return;
    }
    // The same again: before, the original, after
    uint32_t lr = uint32_t(ctx.lr), arg = ctx.r3.u32;
    std::string before = ArrayState(SlotArray(ctx));
    __imp__sub_821FC268(ctx, base);
    std::string after = ArrayState(SlotArray(ctx));
    if (after != before)
        fprintf(stderr, "[sndslot] tick %u sweep %08X lr %08X | %s -> %s\n", GameTick(ctx), arg, lr, before.c_str(), after.c_str());
}

// H3_LOG_CAMERA=1 (debugging): sub_82204940's inputs (r3 user, r4 position,
// r6 offset, f1 scale; writes TLS 716 + user * 968 + 272, the camera /
// sound listener position) once per call, as [camera] lines.
PPC_FUNC_IMPL(__imp__sub_82204940);
PPC_FUNC(sub_82204940)
{
    static const bool on = h3::EnvFlag("H3_LOG_CAMERA");
    if (on)
    {
        auto word = [&](uint32_t address) { return uint32_t(h3::GuestRef<uint32_t>(address)); };
        uint32_t p = ctx.r4.u32, o = ctx.r6.u32;
        // TLS 204 (camera shake / effect state sub_8212BF98 reads) first 64 bytes.
        uint32_t tls204 = word(uint32_t(word(ctx.r13.u32)) + 204);
        std::string shake;
        char buffer[16];
        for (uint32_t i = 0; tls204 && i < 64; i += 4)
        {
            snprintf(buffer, sizeof buffer, " %08X", word(tls204 + i));
            shake += buffer;
        }
        fprintf(stderr, "[camera] tick %u user %u f1 %.9g pos %08X %08X %08X off %08X %08X %08X lr %08X tls204%s\n", GameTick(ctx), ctx.r3.u32,
                ctx.f1.f64, word(p), word(p + 4), word(p + 8), word(o), word(o + 4), word(o + 8), uint32_t(ctx.lr), shake.c_str());
    }
    __imp__sub_82204940(ctx, base);
}

// H3_LOG_CAMERA=1: sub_82205078 (camera step: r5 offset direction, r8
// distance out, f3 seconds, f1 / f2 limits) before and after.
PPC_FUNC_IMPL(__imp__sub_82205078);
PPC_FUNC(sub_82205078)
{
    static const bool on = h3::EnvFlag("H3_LOG_CAMERA");
    if (!on)
    {
        __imp__sub_82205078(ctx, base);
        return;
    }
    // Reads a word of the game's memory
    auto word = [&](uint32_t address) { return uint32_t(h3::GuestRef<uint32_t>(address)); };
    // Keep the addresses: the original may change the registers
    uint32_t r5 = ctx.r5.u32, r8 = ctx.r8.u32, r6 = ctx.r6.u32;
    char before[160];
    snprintf(before, sizeof before, "f1 %.9g f2 %.9g f3 %.9g dir %08X %08X %08X r6 %08X %08X %08X", ctx.f1.f64, ctx.f2.f64, ctx.f3.f64, word(r5),
             word(r5 + 4), word(r5 + 8), word(r6), word(r6 + 4), word(r6 + 8));
    uint32_t tick = GameTick(ctx);
    __imp__sub_82205078(ctx, base);
    fprintf(stderr, "[camstep] tick %u %s -> dir %08X %08X %08X dist %08X\n", tick, before, word(r5), word(r5 + 4), word(r5 + 8), word(r8));
}

// H3_LOG_CAMERA=1: sub_82202A50 (moves user r3's camera, TLS 716 + r3 *
// 968 + 272, by its parent's / shake matrix) camera position before and after.
PPC_FUNC_IMPL(__imp__sub_82202A50);
PPC_FUNC(sub_82202A50)
{
    static const bool on = h3::EnvFlag("H3_LOG_CAMERA");
    if (!on || ctx.r3.s32 < 0)
    {
        __imp__sub_82202A50(ctx, base);
        return;
    }
    auto word = [&](uint32_t address) { return uint32_t(h3::GuestRef<uint32_t>(address)); };
    // Where this player's camera is: 968 bytes for each
    uint32_t camera = word(uint32_t(word(ctx.r13.u32)) + 716) + ctx.r3.u32 * 968 + 272;
    uint32_t tick = GameTick(ctx), user = ctx.r3.u32;
    char before[64];
    snprintf(before, sizeof before, "%08X %08X %08X", word(camera), word(camera + 4), word(camera + 8));
    __imp__sub_82202A50(ctx, base);
    // The parent matrix it may use: TLS 728 + user * 9264 + 48 (+0 flags,
    // +4468 handle, +4472 matrix 52 bytes).
    uint32_t parent = word(uint32_t(word(ctx.r13.u32)) + 728) + user * 9264 + 48;
    std::string matrix;
    char buffer[16];
    for (uint32_t i = 0; i < 52; i += 4)
    {
        snprintf(buffer, sizeof buffer, " %08X", word(parent + 4472 + i));
        matrix += buffer;
    }
    fprintf(stderr, "[cammove] tick %u user %u %s -> %08X %08X %08X parent %08X %08X%s\n", tick, user, before, word(camera), word(camera + 4),
            word(camera + 8), word(parent), word(parent + 4468), matrix.c_str());
}

// sound update (sub_82126F80: walks the looping sound slots, freeing those
// whose playback ended through sub_821FE5C0). H3_AUDIO_LOCKSTEP: waits for
// the audio threads to finish what this tick handed them first
// (apu::WaitForAudioIdle), so playback state reads the same in every replay.
PPC_FUNC_IMPL(__imp__sub_82126F80);
PPC_FUNC(sub_82126F80)
{
    h3::apu::WaitForAudioIdle();
    __imp__sub_82126F80(ctx, base);
}

// H3_LOG_TIMERS=1 (debugging): counts calls of the game's real-time clocks
// (sub_8259FA48 QueryPerformanceCounter; sub_82080608, the tick count,
// has a native) by
// return address and thread after the level starts; prints the table every
// 60000 calls ([timers]).
namespace
{
    // Counts who asks for the time, and writes a list every 2000 times
    void CountTimer(const char* which, const PPCContext& ctx)
    {
        static const bool on = h3::EnvFlag("H3_LOG_TIMERS");
        if (!on || h3::hooks::CurrentGameTick() == 0)
            return;
        static std::mutex mutex;
        static std::map<std::tuple<const char*, uint32_t, uint32_t>, uint64_t> counts;
        static uint64_t total = 0;
        std::lock_guard lock(mutex);
        counts[{ which, uint32_t(ctx.lr), h3::kernel::CurrentThread()->kthread }]++;
        if (++total % 2000 == 0)
        {
            fprintf(stderr, "[timers] after %llu calls (tick %u):\n", (unsigned long long)total, h3::hooks::CurrentGameTick());
            for (const auto& [key, count] : counts)
                fprintf(stderr, "[timers]   %s lr %08X thread %08X: %llu\n", std::get<0>(key), std::get<1>(key), std::get<2>(key),
                        (unsigned long long)count);
        }
    }
}

PPC_FUNC_IMPL(__imp__sub_8259FA48);
PPC_FUNC(sub_8259FA48)
{
    CountTimer("qpc", ctx);
    __imp__sub_8259FA48(ctx, base);
}

// H3_LOG_SOUND_STARTS=1 (debugging, determinism): each attempt to start a
// sound (sub_820F87D8: r3 sound tag; it draws from the local random seed)
// with the result and the callers' return addresses, as [sndstart] lines,
// what was asked for and why it was refused ([sndask], [sndstep]), the volumes
// of its group ([sndgroup]), and the
// sound class's and sound system's state ([sndclass], [sndglobals]);
// and each playing impulse sound the sound update finds ready for its next
// step (sub_821FA018 true: the voice's state, sub_8213AFB8, said so) with
// its 20-byte entry, as [sndnext] lines.
namespace
{
    bool LogSoundStarts()
    {
        static const bool on = h3::EnvFlag("H3_LOG_SOUND_STARTS");
        return on;
    }
}

PPC_FUNC_IMPL(__imp__sub_820F87D8);
PPC_FUNC(sub_820F87D8)
{
    if (!LogSoundStarts())
    {
        __imp__sub_820F87D8(ctx, base);
        return;
    }
    // Who has started it? Follow the stack upwards, up to six functions
    uint32_t sound = ctx.r3.u32, lr = uint32_t(ctx.lr), frame = ctx.r1.u32;
    std::string chain;
    for (int i = 0; i < 6 && frame >= 0x40000000 && frame < 0xC0000000; i++)
    {
        frame = h3::GuestRef<uint32_t>(frame);  // back chain: the caller's frame
        if (frame < 0x40000000 || frame >= 0xC0000000)
            break;
        char buffer[16];
        snprintf(buffer, sizeof buffer, " %08X", uint32_t(h3::GuestRef<uint32_t>(frame - 8)));
        chain += buffer;
    }
    uint32_t tick = GameTick(ctx);
    uint32_t request = ctx.r4.u32, reasonOut = ctx.r5.u32;
    __imp__sub_820F87D8(ctx, base);
    fprintf(stderr, "[sndstart] tick %u sound %08X -> %08X lr %08X%s\n", tick, sound, ctx.r3.u32, lr, chain.c_str());
    // Why: the sound's class state (68 bytes) and, once per tick, the sound
    // globals (*0x827D1F10, 660 bytes), as [sndclass] / [sndglobals] lines.
    // For the log: some bytes of the memory as words
    auto words = [](uint32_t address, uint32_t bytes)
    {
        std::string out;
        char buffer[16];
        for (uint32_t i = 0; i < bytes; i += 4)
        {
            snprintf(buffer, sizeof buffer, " %08X", uint32_t(h3::GuestRef<uint32_t>(address + i)));
            out += buffer;
        }
        return out;
    };
    uint32_t definition = h3::GuestRef<uint32_t>(uint32_t(h3::GuestRef<uint32_t>(0x827CFF0Cu)) + (sound & 0xFFFF) * 8 + 4);
    // Why it was refused (0 it wasn't; 1 left out by chance; 2 its present step still goes on; 3 no free
    // place; 4 not loaded, too far away or too quiet; 5 the sound system is off), and the request itself: [sndask]
    fprintf(stderr, "[sndask] tick %u sound %08X reason %d request%s\n", tick, sound,
            reasonOut ? int(uint32_t(h3::GuestRef<uint32_t>(reasonOut))) : -1, words(request, 152).c_str());
    // The volumes of the sound's group (TLS 552, 68 bytes each): five to go to, five now, five times that are left,
    // and flags: [sndgroup]
    int group = int8_t(uint8_t(h3::GuestRef<uint8_t>(definition + 2)));
    fprintf(stderr, "[sndgroup] tick %u sound %08X group %d%s\n", tick, sound, group,
            words(uint32_t(h3::GuestRef<uint32_t>(uint32_t(h3::GuestRef<uint32_t>(ctx.r13.u32)) + 552)) + group * 68, 68).c_str());
    // The step the sound is in (36 bytes, sub_821A3FD0), if it has steps: [sndstep]
    int step = int8_t(uint8_t(h3::GuestRef<uint8_t>(definition + 16)));
    if (step != -1)
        fprintf(stderr, "[sndstep] tick %u sound %08X%s\n", tick, sound,
                words(uint32_t(h3::GuestRef<uint32_t>(uint32_t(h3::GuestRef<uint32_t>(0x827E3640u)) + 164)) + step * 36, 36).c_str());
    uint32_t classes = h3::GuestRef<uint32_t>(uint32_t(h3::GuestRef<uint32_t>(0x827E3640u)) + 16);
    uint32_t index = uint16_t(h3::GuestRef<uint16_t>(definition + 12));
    fprintf(stderr, "[sndclass] tick %u sound %08X class %u%s\n", tick, sound, index, words(classes + index * 68, 68).c_str());
    static uint32_t lastTick = 0xFFFFFFFF;
    if (tick != lastTick)
        fprintf(stderr, "[sndglobals] tick %u%s\n", tick, words(h3::GuestRef<uint32_t>(0x827D1F10u), 660).c_str());
    lastTick = tick;
}

PPC_FUNC_IMPL(__imp__sub_821FA018);
PPC_FUNC(sub_821FA018)
{
    uint32_t handle = ctx.r3.u32;
    __imp__sub_821FA018(ctx, base);
    if (!LogSoundStarts() || !(ctx.r3.u32 & 0xFF))
        return;
    uint32_t entries = h3::GuestRef<uint32_t>(uint32_t(h3::GuestRef<uint32_t>(0x827E3654u)) + 68);
    uint32_t entry = entries + (handle & 0xFFFF) * 20;
    std::string words;
    for (uint32_t i = 0; i < 20; i += 4)
    {
        char buffer[16];
        snprintf(buffer, sizeof buffer, " %08X", uint32_t(h3::GuestRef<uint32_t>(entry + i)));
        words += buffer;
    }
    fprintf(stderr, "[sndnext] tick %u handle %08X%s\n", GameTick(ctx), handle, words.c_str());
}
