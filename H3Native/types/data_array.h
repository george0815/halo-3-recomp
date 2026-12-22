// The game's arrays and handles.
//
// Nearly everything in a game (objects, players, actors, sounds...) is an element of an array that all look the
// same. The beginning of the array says how large its elements are, how many there are at most and now, and where
// they are. There is a bit for each element: is it in use?
//
// One doesn't name an element by its number alone but by a handle: the lower half is the number, the upper half a
// "salt", a number that is different for each new element in the same place. So one notices when a handle is for
// something that no longer exists.
//
// What isn't known yet is called unknownNN. Which array is where: game_state_slots.h.

#pragma once

#include <cstddef>
#include <cstdint>

namespace h3::native::types
{
    // A value in the game's memory. Reading it turns the bytes round
    template <typename T>
    struct be
    {
        T raw;
    };

    // A handle: the number in the lower half, the salt in the upper half; 0xFFFFFFFF is NONE. An element is at:
    // elements + (handle & 0xFFFF) * elementBytes
    using datum_handle = uint32_t;
    inline constexpr datum_handle kNone = 0xFFFFFFFF;
    constexpr uint16_t DatumIndex(datum_handle h) { return uint16_t(h & 0xFFFF); }
    constexpr uint16_t DatumSalt(datum_handle h) { return uint16_t(h >> 16); }

    inline constexpr uint32_t kDataArraySignature = 0x64407440;  // 'd@t@'

    // The beginning of an array (72 bytes). After it come the bits that say which elements are in use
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

    // Every element begins with its salt; 0 means that it is free
    struct DatumHeader
    {
        be<uint16_t> salt;  // +0x00
    };

    // The array of objects: only 16 bytes for each. +12 is where the object's data is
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
