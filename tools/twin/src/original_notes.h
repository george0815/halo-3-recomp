// Goes in front of the recompiled originals when they are compiled for the twin test. add_notes.py has changed them so that they call
// what is declared here: they note what they load and compare, and which way each branch goes, while they do their usual work.
//
// All of this happens many million times, so it is kept short.
#pragma once

#include <cstddef>
#include <cstdint>
#include <cstring>

struct PPCContext;
// A call through a pointer
void twinIndirect(PPCContext& ctx, uint8_t* base, uint32_t target, int arguments);
// Ends the run
[[noreturn]] void twinStop(int why);

// One number that was loaded. The last kTwinLoads of them are kept
struct TwinLoad
{
    uint32_t address;
    uint32_t sizeAndSite;  // the lowest 8 bits: how many bytes. The others: which instruction it was, counted from the first one of the program
    uint64_t value;
    uint32_t Bytes() const { return sizeAndSite & 255; }
    uint32_t Site() const { return 0x82080000u + (sizeAndSite >> 8) * 4; }
};
constexpr uint32_t kTwinLoads = 1 << 17;
extern TwinLoad g_loads[kTwinLoads];
extern uint32_t g_loadCount;  // how many there were in this run; the newest is at (g_loadCount - 1) % kTwinLoads

// The two sides of the last comparison for each of the eight places where results of comparisons are kept (cr0 to cr7)
struct TwinCompare
{
    uint64_t a, b;
    int kind;  // 4 or 8 bytes; 0: fractions (then a and b are the bits of two doubles)
};
extern TwinCompare g_compares[8];

inline void twinNoteLoad(uint32_t site, uint32_t address, uint32_t bytes, uint64_t value)
{
    TwinLoad& load = g_loads[g_loadCount++ & (kTwinLoads - 1)];
    load.address = address;
    load.sizeAndSite = ((site - 0x82080000u) >> 2) << 8 | bytes;
    load.value = value;
}

// The console has the highest byte of a number first
inline uint8_t twinLoad8(uint8_t* base, uint32_t site, uint32_t address)
{
    const uint8_t value = *(volatile uint8_t*)(base + address);
    twinNoteLoad(site, address, 1, value);
    return value;
}
inline uint16_t twinLoad16(uint8_t* base, uint32_t site, uint32_t address)
{
    const uint16_t value = __builtin_bswap16(*(volatile uint16_t*)(base + address));
    twinNoteLoad(site, address, 2, value);
    return value;
}
inline uint32_t twinLoad32(uint8_t* base, uint32_t site, uint32_t address)
{
    const uint32_t value = __builtin_bswap32(*(volatile uint32_t*)(base + address));
    twinNoteLoad(site, address, 4, value);
    return value;
}
inline uint64_t twinLoad64(uint8_t* base, uint32_t site, uint32_t address)
{
    const uint64_t value = __builtin_bswap64(*(volatile uint64_t*)(base + address));
    twinNoteLoad(site, address, 8, value);
    return value;
}
#define TWIN_LOAD_U8(site, x) twinLoad8(base, site, uint32_t(x))
#define TWIN_LOAD_U16(site, x) twinLoad16(base, site, uint32_t(x))
#define TWIN_LOAD_U32(site, x) twinLoad32(base, site, uint32_t(x))
#define TWIN_LOAD_U64(site, x) twinLoad64(base, site, uint32_t(x))

// The address of a vector of 16 bytes: the processor leaves out the last four bits. The game's vectors are always at multiples of 16, so it is
// noted when those bits aren't 0: such an input can't come up in the game
extern bool g_isCrooked;
inline uint32_t twinVector(uint32_t address)
{
    if (address & 15)
        g_isCrooked = true;
    return address & ~0xFu;
}

#define PPC_CALL_INDIRECT_FUNC(x) twinIndirect(ctx, base, x, 8)
#define PPC_SWITCH_UNREACHABLE(address, value) twinStop(3)  // (kImpossibleCase in twin.h)

// A branch: notes the way that it goes ("way" if it jumps, "way + 1" if it doesn't), and gives back whether it jumps.
// field: which of the eight comparisons it asks. twinWayC: the end of a loop that counts down
bool twinWay(uint32_t way, int field, bool jumps);
bool twinWayC(uint32_t way, uint32_t counter, bool jumps);
void twinSwitch(uint32_t way, uint32_t value, uint32_t count);

// A comparison
template <typename T, typename Field, typename Xer>
inline void twinCmp(int field, Field& result, T a, T b, const Xer& xer)
{
    result.template compare<T>(a, b, xer);
    g_compares[field] = { uint64_t(a), uint64_t(b), int(sizeof(T)) };
}
template <typename Field>
inline void twinCmpF(int field, Field& result, double a, double b)
{
    result.compare(a, b);
    TwinCompare& noted = g_compares[field];
    memcpy(&noted.a, &a, 8);
    memcpy(&noted.b, &b, 8);
    noted.kind = 0;
}
