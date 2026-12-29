// Checksums (docs/ROADMAP.md 6.2): a number worked out from some data, to notice when the data was changed or
// damaged. The name is a guess from other Halo games' source.
// H3Native/README.md explains how to read these functions.

#include "objects/call_helpers.h"
#include "replace.h"

#include <cstdint>

namespace
{
    using namespace h3::native::objects::call_helpers;
    using h3::native::objects::Load32;
    using h3::native::objects::Load8;

    constexpr uint32_t kTableBuilt = 0x8319A3ED;  // whether the table is made
    constexpr uint32_t kTable = 0x8319AA58;  // 256 numbers, made when they are needed for the first time
}

// Works out a CRC-32 checksum: a number that changes when any byte of some data changes.
// The usual method (the same as in zip files) with a table of 256 numbers, one for each value a byte can have.
//   In:  r3 the checksum so far; r4 the data; r5 how many bytes
//   Out: r3 = the new checksum
H3_REPLACE_INT(82183EF0, crc_checksum_buffer, {
    // The table is made when it is needed for the first time. Each of its numbers is what a byte does to the checksum: eight times
    // one bit falls out on the right, and each time that this was a 1, the rest is mixed with the number that CRC-32 is known by
    if (Load8(kTableBuilt) == 0)
    {
        constexpr uint32_t kPolynomial = 0xEDB88320;
        for (uint32_t byte = 0; byte < 256; ++byte)
        {
            uint32_t mixed = byte;
            for (int bit = 0; bit < 8; ++bit)
                mixed = (mixed >> 1) ^ ((mixed & 1) != 0 ? kPolynomial : 0);
            Store32(kTable + byte * 4, mixed);
        }
        Store8(kTableBuilt, 1);
    }
    uint32_t checksum = ctx.r3.u32;
    const uint32_t bytes = ctx.r4.u32;
    // One byte at a time: mix it with the lowest byte of the checksum, which picks one of the 256 numbers. Then drop that lowest byte and
    // mix the number in
    for (int32_t i = 0; i < ctx.r5.s32; ++i)
        checksum = (checksum >> 8) ^ Load32(kTable + ((checksum ^ Load8(bytes + uint32_t(i))) & 0xFF) * 4);
    return checksum;
})
