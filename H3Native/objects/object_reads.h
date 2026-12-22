// Small helpers for reading the game's memory. Nearly every file uses them.
//
// The console stores the highest byte of a number first, a PC the lowest. So each of these turns the bytes round.
// An address here is always a number of 32 bits: an address in the console's memory.

#pragma once

#include "objects/object_access.h"

#include <cstdint>
#include <cstring>

namespace h3::native::objects
{
    // Read 8, 16 or 32 bits. Those with an S can be below 0
    inline uint8_t Load8(uint32_t address) { return GuestRef<uint8_t>(address); }
    inline int8_t LoadS8(uint32_t address) { return int8_t(Load8(address)); }
    inline uint16_t Load16(uint32_t address) { return GuestRef<uint16_t>(address); }
    inline int16_t LoadS16(uint32_t address) { return int16_t(Load16(address)); }
    inline float LoadFloat(uint32_t address)
    {
        uint32_t bits = Load32(address);
        float value;
        std::memcpy(&value, &bits, sizeof(value));
        return value;
    }

    // An address from the current thread's own list: where one of the game's tables or structures is
    // (game/game_state_layout.h has the names)
    inline uint32_t TlsSlot(const PPCContext& ctx, uint32_t slot) { return Load32(Load32(ctx.r13.u32) + slot); }

    // Where a definition's data is. The tag table has 8 bytes for each: +4 the address. As the game does it:
    // only the lower half of the handle is used, and nothing is checked. 0 for an empty place
    inline uint32_t RawTagAddress(uint32_t datum)
    {
        constexpr uint32_t kTagInstances = 0x827CFF0C;  // the tag table: 8 bytes for each definition, +4 where it is
        return Load32(Load32(kTagInstances) + (datum & 0xFFFF) * 8 + 4);
    }

    // A word with only this bit set; 0 from bit 32 on, as on the console
    inline uint32_t ShiftBit(uint32_t shift)
    {
        shift &= 63;
        return shift < 32 ? 1u << shift : 0u;
    }

    // An object's entry in the object table (16 bytes): +2 flags, +3 its type, +12 where its data is
    inline uint32_t ObjectHeader(const PPCContext& ctx, uint32_t object)
    {
        return DataArrayElement(ctx, kTlsObjects, object, kObjectHeaderBytes);
    }

    // Rounds a result to 32 bits, as the console does after each step. This is what makes the results the same to the
    // last bit
    inline double Single(double value) { return double(float(value)); }

    // Copies a number, the way the console's float registers do it: a few special NaN values change
    inline uint32_t FloatRegisterBits(uint32_t bits)
    {
        if ((bits & 0x7F800000u) == 0x7F800000u && (bits & 0x007FFFFFu) != 0)
            bits |= 0x00400000u;
        return bits;
    }

    // The 32 bits of a number, as it is stored
    inline uint32_t SingleBits(double value)
    {
        float single = float(value);
        uint32_t bits;
        std::memcpy(&bits, &single, sizeof(bits));
        return bits;
    }

    // From a real number to a whole one, cut off. What is too large becomes the largest one; what is too small,
    // or no number (NaN), becomes the smallest one
    inline int32_t TruncateToInt32(double value)
    {
        if (value > 2147483647.0)
            return 2147483647;
        if (!(value >= -2147483648.0))
            return int32_t(0x80000000u);
        return int32_t(value);
    }
}
