#pragma once

// Changed-input testing (--fuzz-calls, H3Recomp/debug/call_record.cpp): with -DH3_LOG_LOADS=ON, every value that the
// recompiled game code reads from memory is reported to h3LogLoad while g_h3LogLoads is set, with the line of
// generated code that reads it. So the test knows which inputs of a function it can change, and which parts of the
// function have run. Force-included into the executable's library before ppc_context.h. Slow: only for that test.

#include <cstdint>

extern "C" void h3LogLoad(const char* function, uint32_t address, uint32_t size, uint32_t line);
extern bool g_h3LogLoads;

template <typename T>
static inline __attribute__((always_inline)) T h3LoggedLoad(uint8_t* base, uint32_t address, const char* function, uint32_t line)
{
    if (__builtin_expect(g_h3LogLoads, 0))
        h3LogLoad(function, address, sizeof(T), line);
    return *(volatile T*)(base + address);
}

// What is stored only tells which parts have run: size 0, never changed
template <typename T>
static inline __attribute__((always_inline)) void h3LoggedStore(uint8_t* base, uint32_t address, T value, const char* function, uint32_t line)
{
    if (__builtin_expect(g_h3LogLoads, 0))
        h3LogLoad(function, address, 0, line);
    *(volatile T*)(base + address) = value;
}

#define PPC_STORE_U8(x, y) h3LoggedStore<uint8_t>(base, (x), (y), __func__, __LINE__)
#define PPC_STORE_U16(x, y) h3LoggedStore<uint16_t>(base, (x), __builtin_bswap16(y), __func__, __LINE__)
#define PPC_STORE_U32(x, y) h3LoggedStore<uint32_t>(base, (x), __builtin_bswap32(y), __func__, __LINE__)
#define PPC_STORE_U64(x, y) h3LoggedStore<uint64_t>(base, (x), __builtin_bswap64(y), __func__, __LINE__)
#define PPC_LOAD_U8(x) h3LoggedLoad<uint8_t>(base, (x), __func__, __LINE__)
#define PPC_LOAD_U16(x) __builtin_bswap16(h3LoggedLoad<uint16_t>(base, (x), __func__, __LINE__))
#define PPC_LOAD_U32(x) __builtin_bswap32(h3LoggedLoad<uint32_t>(base, (x), __func__, __LINE__))
#define PPC_LOAD_U64(x) __builtin_bswap64(h3LoggedLoad<uint64_t>(base, (x), __func__, __LINE__))
