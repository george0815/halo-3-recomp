// CRC-32 (docs/ROADMAP.md 6.2, cseries: CRC / hashes), decompiled as
// H3_REPLACE_INT (replace.h). The reflected polynomial 0xEDB88320 (lis
// -4680 / ori 33568), table built on first use. Name is a guess from
// Halo's cseries crc ("name unconfirmed").

#include "objects/object_reads.h"
#include "replace.h"

#include <cstdint>
#include <optional>

namespace
{
    namespace objects = h3::native::objects;

    // lis -31974 = 0x831A0000: - 23571 the table-built flag (byte),
    // - 21928 the 256-word table.
    constexpr uint32_t kTableBuilt = 0x8319A3ED;
    constexpr uint32_t kTable = 0x8319AA58;
    // Longest buffer the replacement walks.
    constexpr int32_t kMaxBytes = 1 << 26;
}

// crc_checksum_buffer(r3 crc, r4 buffer, r5 size) -> the CRC-32 update
// of crc over size bytes (crc = crc >> 8 ^ table[(crc ^ byte) & 0xFF]);
// crc unchanged for size <= 0. Until the table is built the original
// runs (it builds it).
H3_REPLACE_INT(82183EF0, crc_checksum_buffer, {
    if (objects::Load8(kTableBuilt) == 0)
        return std::nullopt;
    uint32_t crc = ctx.r3.u32, buffer = ctx.r4.u32;
    int32_t size = ctx.r5.s32;
    if (size > kMaxBytes)
        return std::nullopt;
    for (int32_t i = 0; i < size; i++)
        crc = (crc >> 8) ^ objects::Load32(kTable + (((crc ^ objects::Load8(buffer + uint32_t(i))) & 0xFF) << 2));
    return crc;
})
