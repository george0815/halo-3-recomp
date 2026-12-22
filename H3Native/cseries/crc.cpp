// Checksums (docs/ROADMAP.md 6.2): a number worked out from some data, to notice when the data was changed or
// damaged. The name is a guess from other Halo games' source.
// H3Native/README.md explains how to read these functions.

#include "objects/object_reads.h"
#include "replace.h"

#include <cstdint>
#include <optional>

namespace
{
    namespace objects = h3::native::objects;

    constexpr uint32_t kTableBuilt = 0x8319A3ED;  // whether the table is made
    constexpr uint32_t kTable = 0x8319AA58;  // 256 numbers, made when they are needed for the first time
    // Longest buffer the replacement walks.
    constexpr int32_t kMaxBytes = 1 << 26;
}

// Works out a CRC-32 checksum: a number that changes when any byte of some data changes.
// The usual method (the same as in zip files) with a table of 256 numbers, one for each value a byte can have.
//   In:  r3 the checksum so far; r4 the data; r5 how many bytes
//   Out: r3 = the new checksum
H3_REPLACE_INT(82183EF0, crc_checksum_buffer, {
    // The table is made the first time it is needed. The original function does that
    if (objects::Load8(kTableBuilt) == 0)
        return std::nullopt;
    uint32_t crc = ctx.r3.u32, buffer = ctx.r4.u32;
    int32_t size = ctx.r5.s32;
    // More than 64 MB can't be right: let the original function handle it
    if (size > kMaxBytes)
        return std::nullopt;
    // One byte at a time
    for (int32_t i = 0; i < size; i++)
        // Mix the byte with the checksum's lowest byte: that picks one of the 256 numbers (<< 2 is times 4, the size
        // of each). Then drop the lowest byte and mix the number in
        crc = (crc >> 8) ^ objects::Load32(kTable + (((crc ^ objects::Load8(buffer + uint32_t(i))) & 0xFF) << 2));
    return crc;
})
