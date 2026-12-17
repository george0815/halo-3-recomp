// The game's data arrays and datum handles, as laid out in guest memory
// (big-endian; the "decompiled in place" stage reads them there). The
// header layout is the retail code's (every data_array_* function reads
// it this way; the fields tools/re/data_arrays.py documents, which finds
// arrays in a snapshot by the 'd@t@' signature). Fields the retail code
// hasn't shown a use for are named unknownNN. The game state slot each array lives in is in
// game_state_slots.h.

#pragma once

#include <cstddef>
#include <cstdint>

namespace h3::native::types
{
    // Big-endian guest field (read with the byte swap; no host layout yet).
    template <typename T>
    struct be
    {
        T raw;
    };

    // A datum handle: index in the low 16 bits, the element's salt in the
    // high 16; 0xFFFFFFFF is NONE. Element address = elements +
    // (handle & 0xFFFF) * elementBytes.
    using datum_handle = uint32_t;
    inline constexpr datum_handle kNone = 0xFFFFFFFF;
    constexpr uint16_t DatumIndex(datum_handle h) { return uint16_t(h & 0xFFFF); }
    constexpr uint16_t DatumSalt(datum_handle h) { return uint16_t(h >> 16); }

    inline constexpr uint32_t kDataArraySignature = 0x64407440;  // 'd@t@'

    // s_data_array (0x48 bytes, then the active bits at +0x48 onwards in
    // the same allocation).
    struct DataArrayHeader
    {
        char name[32];                 // +0x00
        be<int32_t> maximumCount;      // +0x20
        be<int32_t> elementBytes;      // +0x24
        uint8_t alignmentBits;         // +0x28
        uint8_t valid;                 // +0x29
        be<uint16_t> flags;            // +0x2A
        be<uint32_t> signature;        // +0x2C 'd@t@'
        be<uint32_t> unknown30;        // +0x30
        be<int32_t> nextIndex;         // +0x34 where the next search for a free element starts
        be<int32_t> firstUnallocated;  // +0x38 one past the highest element in use
        be<int32_t> actualCount;       // +0x3C elements in use
        be<uint16_t> nextSalt;         // +0x40
        be<uint16_t> pad42;            // +0x42
        be<uint32_t> elements;         // +0x44 guest address of element 0 (the code reads +68)
    };
    static_assert(sizeof(DataArrayHeader) == 0x48);
    static_assert(offsetof(DataArrayHeader, maximumCount) == 0x20);
    static_assert(offsetof(DataArrayHeader, signature) == 0x2C);
    static_assert(offsetof(DataArrayHeader, nextIndex) == 0x34);
    static_assert(offsetof(DataArrayHeader, firstUnallocated) == 0x38);
    static_assert(offsetof(DataArrayHeader, actualCount) == 0x3C);
    static_assert(offsetof(DataArrayHeader, elements) == 0x44);

    // Every element starts with its salt (u16; 0 = free).
    struct DatumHeader
    {
        be<uint16_t> salt;  // +0x00
    };

    // The object array's 16-byte headers (slot "object"): +12 points at the
    // object's data; +0 is the datum salt.
    struct ObjectHeader
    {
        be<uint16_t> salt;      // +0x00
        uint8_t unknown2;       // +0x02
        int8_t type;            // +0x03 object type (game/game_state_layout.h object::Type)
        be<uint32_t> unknown4;  // +0x04
        be<uint32_t> unknown8;  // +0x08
        be<uint32_t> data;      // +0x0C guest address of the object's data
    };
    static_assert(sizeof(ObjectHeader) == 16);
}
