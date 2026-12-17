// Small simulation-range writers (docs/ROADMAP.md 6.4; addresses
// 8210-8224): a byte phase counter with toggles, a running extent merge
// and a 48-character wide string copy, decompiled as H3_REPLACE_STORES
// (replace.h). No float, no calls; every original is frameless and
// stack-free. Reads that follow a store go through a StoreOverlay. Names
// are guesses ("name unconfirmed").

#include "cseries/store_overlay.h"
#include "objects/object_reads.h"
#include "replace.h"

#include <cstdint>
#include <optional>

namespace
{
    using h3::native::cseries::StoreOverlay;

    constexpr uint32_t kStringCharacters = 48;  // 82244198: u16 [48], the last forced to 0
}

// phase_counter_advance(r3 owner) -> r3 as it came: byte +319 + 1 (u8);
// its (value - 4) & 7 == 0 -> byte +317 ^= 1; (+319 reread) & 7 == 0 ->
// +317 ^= 2; & 15 == 0 -> +319 = 0, byte +318 = 1 - +318 (name
// unconfirmed).
H3_REPLACE_STORES(82103740, phase_counter_advance, {
    uint32_t owner = ctx.r3.u32;
    StoreOverlay memory(stores);
    uint8_t counter = uint8_t(memory.Load8(owner + 319) + 1);
    memory.Store8(owner + 319, counter);
    if (((uint32_t(counter) - 4) & 7) == 0)
        memory.Store8(owner + 317, uint8_t(memory.Load8(owner + 317) ^ 1));
    if ((memory.Load8(owner + 319) & 7) == 0)
        memory.Store8(owner + 317, uint8_t(memory.Load8(owner + 317) ^ 2));
    if ((memory.Load8(owner + 319) & 15) != 0)
        return owner;
    uint8_t phase = memory.Load8(owner + 318);
    memory.Store8(owner + 319, 0);
    memory.Store8(owner + 318, uint8_t(1 - phase));
    return owner;
})

// extent_merge(r3 extent, r4 owner, r5 source) -> r3 as it came: owner
// +40 null -> nothing. Else (signed) +8 = max(+8, source +0), then max
// with source +4; +12 / +16 / +20 += source +4 / +8 / +12; the owner's
// record (+40) u16 +20 / +22 / +24 += source +4 / +8 / +12; +8 = max(+8,
// record u16 +20) (every word reread as the original does) (name
// unconfirmed).
H3_REPLACE_STORES(82105FF8, extent_merge, {
    uint32_t extent = ctx.r3.u32, owner = ctx.r4.u32, source = ctx.r5.u32;
    StoreOverlay memory(stores);
    if (memory.Load32(owner + 40) == 0)
        return extent;
    int32_t value = int32_t(memory.Load32(source + 0));
    int32_t current = int32_t(memory.Load32(extent + 8));
    if (current > value)
        value = current;
    memory.Store32(extent + 8, uint32_t(value));
    int32_t second = int32_t(memory.Load32(source + 4));
    if (value > second)
        second = value;
    memory.Store32(extent + 8, uint32_t(second));
    uint32_t add = memory.Load32(source + 4);
    uint32_t a = memory.Load32(extent + 12), b = memory.Load32(extent + 16), c = memory.Load32(extent + 20);
    memory.Store32(extent + 12, a + add);
    memory.Store32(extent + 16, memory.Load32(source + 8) + b);
    memory.Store32(extent + 20, c + memory.Load32(source + 12));
    uint32_t record = memory.Load32(owner + 40);
    uint32_t dz = memory.Load32(source + 12), dx = memory.Load32(source + 4), dy = memory.Load32(source + 8);
    uint32_t z = memory.Load16(record + 24) + dz;
    uint32_t x = memory.Load16(record + 20) + dx;
    uint32_t y = memory.Load16(record + 22) + dy;
    memory.Store16(record + 24, uint16_t(z));
    memory.Store16(record + 20, uint16_t(x));
    memory.Store16(record + 22, uint16_t(y));
    uint32_t low = memory.Load16(memory.Load32(owner + 40) + 20);
    int32_t merged = int32_t(memory.Load32(extent + 8));
    if (!(merged > int32_t(low)))
        merged = int32_t(low);
    memory.Store32(extent + 8, uint32_t(merged));
    return extent;
})

// wide_string_copy_48(r3 out, r4 string) -> r3 as it came: u16
// characters copied up to and including the first 0, at most 48; out
// u16 +94 (the 48th) = 0 (name unconfirmed).
H3_REPLACE_STORES(82244198, wide_string_copy_48, {
    uint32_t out = ctx.r3.u32, string = ctx.r4.u32;
    StoreOverlay memory(stores);
    for (uint32_t i = 0; i < kStringCharacters; i++)
    {
        uint16_t character = memory.Load16(string + 2 * i);
        memory.Store16(out + 2 * i, character);
        if (character == 0)
            break;
    }
    memory.Store16(out + 2 * (kStringCharacters - 1), 0);
    return out;
})
