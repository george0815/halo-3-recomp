// Unpacking compressed data ("inflate", the same as in zip files), and setting many bits at once.
//
// Packed data is read bit by bit. The next bits wait in a buffer of 64 bits; when it runs low, the next 4 bytes are added.
// Common things have short codes and rare ones long codes (Huffman): a table gives the thing for a code of up to 8 bits,
// for longer ones a tree goes on from there.
//
// H3Native/README.md explains how to read these functions; names are guesses.

#include "objects/call_helpers.h"
#include "replace.h"

#include <cstdint>
#include <cstring>

H3_GAME_FUNCTION(820800C8, large_memset);
H3_GAME_FUNCTION(82314990, bitstream_read_byte);

namespace
{
    using namespace h3::native;
    using namespace h3::native::objects::call_helpers;
    using objects::Load32;
    using objects::ShiftBit;

    // Takes some bits off the buffer of a packed stream {+0 64 bits, the next ones lowest, +8 how many are left, +6148 the next byte, +6152 how
    // many bytes are left}. When there aren't enough left, 32 more follow above them
    void BitsTake(PPCContext& ctx, uint8_t* base, uint32_t stream, uint32_t bits)
    {
        const uint64_t buffer = Load64(stream);
        Store32(stream + 8, Load32(stream + 8) - bits);
        Store64(stream, (bits & 0x7F) < 64 ? buffer >> (bits & 0x7F) : 0);
        if (int32_t(Load32(stream + 8)) >= 0)
            return;
        uint32_t more = 0;
        const uint32_t left = Load32(stream + 6152);
        if (int32_t(left - 4) >= 0)
        {
            // Four bytes at once; the lowest comes first
            const uint32_t next = Load32(stream + 6148);
            Store32(stream + 6152, left - 4);
            Store32(stream + 6148, next + 4);
            more = __builtin_bswap32(Load32(next));
        }
        else
            // One after the other: that function loads more of the file when nothing is left
            for (uint32_t i = 0; i < 4; i++)
                more |= Call(ctx, base, bitstream_read_byte, stream) << i * 8;
        const uint32_t place = Load32(stream + 8) + 32, shift = place & 0x7F;
        Store32(stream + 8, place);
        Store64(stream, (shift < 64 ? uint64_t(more) << shift : 0) | Load64(stream));
    }

    // Sets or clears the first bits of a list: whole words first, then some bits in the last one
    void FirstBitsFill(PPCContext& ctx, uint8_t* base, uint32_t bits, uint32_t count, bool isOn)
    {
        const uint32_t words = uint32_t(int32_t(count + 31) >> 5) - 1, last = bits + words * 4;
        if (words != 0)
            Call(ctx, base, large_memset, bits, isOn ? 0xFFFFFFFF : 0u, words * 4);
        const uint32_t mask = ShiftBit(count - words * 32) - 1;
        Store32(last, isOn ? Load32(last) | mask : Load32(last) & ~mask);
    }
}

// Fills much memory with a value.
//   In:  r3 where; r4 value; r5 how many bytes
//   Out: r3 as it came
// (name unconfirmed)
H3_REPLACE_INT(820800C8, large_memset, {
    const uint32_t address = ctx.r3.u32, value = ctx.r4.u32, bytes = ctx.r5.u32;
    std::memset(h3::GuestPtr<uint8_t>(address), int32_t(value & 0xFF), bytes);
    return address;
})

// Sets the first bits of a list of bits.
//   In:  r3 list; r4 how many
//   Out: r3 as it came
// (name unconfirmed)
H3_REPLACE_INT(82302FC0, bits_set_first, {
    const uint32_t bits = ctx.r3.u32, count = ctx.r4.u32;
    GuestFrame frame(ctx, base, 32);
    if (count != 0)
        FirstBitsFill(ctx, base, bits, count, true);
    return bits;
})

// Clears the first bits of a list of bits.
//   In:  r3 list; r4 how many
//   Out: r3 as it came
// (name unconfirmed)
H3_REPLACE_INT(82200CF8, bits_clear_first, {
    const uint32_t bits = ctx.r3.u32, count = ctx.r4.u32;
    GuestFrame frame(ctx, base, 32);
    if (count != 0)
        FirstBitsFill(ctx, base, bits, count, false);
    return bits;
})

// Takes some bits from the packed data.
//   In:  r3 stream (see BitsTake); r4 how many
//   Out: r3 = the bits
// (name unconfirmed)
H3_REPLACE_INT(82314BB0, inflate_bits_read, {
    const uint32_t stream = ctx.r3.u32, bits = ctx.r4.u32;
    constexpr uint32_t kMasks = 0x8202A5E8;  // for each number, so many of the lowest bits are set
    GuestFrame frame(ctx, base, 32);
    const uint32_t value = Load32(kMasks + bits * 4) & uint32_t(Load64(stream));
    BitsTake(ctx, base, stream, bits);
    return value;
})

// Takes the next thing (a letter, or "copy something from before") from the packed data.
//   In:  r3 stream (see BitsTake); r4 table for the first 8 bits; r5 tree for longer codes
//   Out: r3 = its number
// (name unconfirmed)
H3_REPLACE_INT(82314C98, inflate_symbol_read, {
    const uint32_t stream = ctx.r3.u32, table = ctx.r4.u32, tree = ctx.r5.u32;
    GuestFrame frame(ctx, base, 32);
    const uint64_t buffer = Load64(stream);
    uint32_t entry = Load32(table + (uint32_t(buffer) & 0xFF) * 4), code = uint32_t(buffer >> 8);
    // Below 0: the code is longer. Each further bit says left or right in the tree
    while (int32_t(entry) < 0)
    {
        entry = Load32(tree + ((code & 1) - entry - 1) * 4);
        code >>= 1;
    }
    // The upper half of the entry says how long the code was
    BitsTake(ctx, base, stream, entry >> 16);
    return entry & 0xFFFF;
})
