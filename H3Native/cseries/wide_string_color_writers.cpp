// Wide-string and color writers (docs/ROADMAP.md 6.2, cseries; addresses
// 821AB-82298): a wide string upper-cased in place, a 256-character wide
// string copy, a packed ARGB color unpacked to four reals and a UTF-8
// string decoded to a wide one (821AB440), decompiled as
// H3_REPLACE_STORES (replace.h). No calls; every original is frameless
// (821AB440 saves r24 .. r31 / LR with __savegprlr_24 in its red zone,
// recorded).
// 822987C8's red-zone stores are recorded and it declines in flush mode
// (float arithmetic). Reads that follow a store go through a
// StoreOverlay. Names are guesses ("name unconfirmed").

#include "cseries/ppc_float.h"
#include "cseries/store_overlay.h"
#include "objects/object_reads.h"
#include "replace.h"

#include <cstdint>
#include <optional>

namespace
{
    namespace objects = h3::native::objects;
    namespace ppc = h3::native::cseries::ppc;
    using h3::native::cseries::StoreOverlay;
    using objects::Single;
    using objects::SingleBits;

    // 821AB068 / 821AB440: a string longer than this is stale (declined).
    constexpr uint32_t kMaxCharacters = 0x10000;

    constexpr uint32_t kCopyCharacters = 256;  // 821BFE40: u16 [256], the last forced to 0

    // lis -32252 (0x82040000) - 28012 = 0x82039294 (1 / 255).
    constexpr uint32_t kByteScale = 0x82039294;

    // 821AB068's case map (unsigned ranges): a..z, 0xE0..0xFE, 0x3B1..0x3C9
    // -> - 32; 0x101..0x17E -> - 1; else as is.
    uint16_t UpperCase(uint16_t c)
    {
        if ((c >= 97 && c <= 122) || (c >= 224 && c <= 254) || (c >= 945 && c <= 969))
            return uint16_t(c + 0xFFE0);
        if (c >= 257 && c <= 382)
            return uint16_t(c + 0xFFFF);
        return c;
    }
}

// wide_string_to_upper(r3 string, r4 limit) -> r3 as it came: empty ->
// nothing; else each character is replaced by UpperCase (stored even
// when unchanged) while limit (signed, decremented per character) is not
// negative and the next character isn't 0 (name unconfirmed).
H3_REPLACE_STORES(821AB068, wide_string_to_upper, {
    uint32_t string = ctx.r3.u32;
    int32_t limit = int32_t(ctx.r4.u32);
    StoreOverlay memory(stores);
    if (memory.Load16(string) == 0)
        return string;
    uint32_t at = string;
    for (uint32_t n = 0;; n++)
    {
        if (limit < 0)
            return string;
        if (n >= kMaxCharacters)
            return std::nullopt;
        memory.Store16(at, UpperCase(memory.Load16(at)));
        at += 2;
        limit--;
        if (memory.Load16(at) == 0)
            return string;
    }
})

// wide_string_copy_256(r3 dest, r4 source) -> r3 as it came: u16 copy
// through the first 0 (stored), at most 256 characters; then u16 +510 =
// 0 (name unconfirmed).
H3_REPLACE_STORES(821BFE40, wide_string_copy_256, {
    uint32_t dest = ctx.r3.u32, source = ctx.r4.u32;
    StoreOverlay memory(stores);
    for (uint32_t i = 0; i < kCopyCharacters; i++)
    {
        uint16_t c = memory.Load16(source + 2 * i);
        memory.Store16(dest + 2 * i, c);
        if (c == 0)
            break;
    }
    memory.Store16(dest + 510, 0);
    return dest;
})

// pixel32_to_real_argb(r3 color, r4 out) -> r4 (the original's `mr
// r3,r4`): bytes (color >> 16 / >> 24 / >> 8 / & 0xFF) std to the red
// zone -24 / -32 / -16 / -8 (recorded), converted (fcfid, frsp) and
// scaled by 1 / 255 (0x82039294, fmuls): out +4 = red, +0 = alpha, +8 =
// green, +12 = blue, stored in that order (name unconfirmed).
H3_REPLACE_STORES(822987C8, pixel32_to_real_argb, {
    if (ppc::FlushModeOn())
        return std::nullopt;
    uint64_t color = ctx.r3.u64;
    uint32_t out = ctx.r4.u32, sp = ctx.r1.u32;
    uint64_t red = (color >> 16) & 0xFF, alpha = (color >> 24) & 0xFF, green = (color >> 8) & 0xFF, blue = color & 0xFF;
    stores.Store64(sp - 24, red);
    stores.Store64(sp - 32, alpha);
    stores.Store64(sp - 16, green);
    stores.Store64(sp - 8, blue);
    double scale = double(objects::LoadFloat(kByteScale));
    stores.Store32(out + 4, SingleBits(Single(Single(double(red)) * scale)));
    stores.Store32(out + 0, SingleBits(Single(Single(double(alpha)) * scale)));
    stores.Store32(out + 8, SingleBits(Single(Single(double(green)) * scale)));
    stores.Store32(out + 12, SingleBits(Single(Single(double(blue)) * scale)));
    return out;
})

// utf8_string_to_wide(r3 UTF-8 string, r4 u16 out, r5 out capacity)
// -> r3 as it came: __savegprlr_24 (r24 .. r31 at -72 .. -16, LR at -8;
// no frame) recorded. Each sequence: lead & 0x80 clear -> 1 byte; & 0xE0
// == 0xC0 -> 2 (value & 0x1F); & 0xF0 == 0xE0 -> 3 (& 0x0F); & 0xF8 ==
// 0xF0 -> 4 (& 0x07); else invalid. Continuations shift the value by 6
// and add & 0x3F; one without the 10 prefix (a 0 included) makes the
// sequence invalid. A valid sequence moves on by its length and, while
// fewer than r5 (signed) are stored, stores the value's low half (the
// original's '?' for values above 0xFFFFFFFF never happens); an invalid
// one moves on by one byte and stores nothing. Then out [count] = 0 when
// count < r5, else out [count - 1] = 0 when count > 0 (name
// unconfirmed).
H3_REPLACE_STORES(821AB440, utf8_string_to_wide, {
    uint32_t source = ctx.r3.u32, out = ctx.r4.u32;
    int32_t capacity = int32_t(ctx.r5.u32);
    const PPCRegister* saved[] = { &ctx.r24, &ctx.r25, &ctx.r26, &ctx.r27, &ctx.r28, &ctx.r29, &ctx.r30, &ctx.r31 };
    for (uint32_t i = 0; i < 8; i++)
        stores.Store64(ctx.r1.u32 - 72 + 8 * i, saved[i]->u64);
    stores.Store32(ctx.r1.u32 - 8, uint32_t(ctx.lr));
    StoreOverlay memory(stores);
    uint32_t at = 0;
    int32_t count = 0;
    while (memory.Load8(source + at) != 0)
    {
        if (at >= kMaxCharacters)
            return std::nullopt;
        uint32_t lead = memory.Load8(source + at);
        uint32_t length = 1, value = 0;
        bool valid = true;
        if ((lead & 0x80) == 0)
            value = lead;
        else if ((lead & 0xE0) == 0xC0)
            value = lead & 0x1F, length = 2;
        else if ((lead & 0xF0) == 0xE0)
            value = lead & 0x0F, length = 3;
        else if ((lead & 0xF8) == 0xF0)
            value = lead & 0x07, length = 4;
        else
            valid = false;
        for (uint32_t i = 1; valid && i < length; i++)
        {
            uint32_t next = memory.Load8(source + at + i);
            value = ((value << 6) & 0xFFFFFFC0) | (next & 0x3F);
            if ((next & 0xC0) != 0x80)
                valid = false;
        }
        at += valid ? length : 1;
        if (valid && count < capacity)
        {
            memory.Store16(out + 2 * uint32_t(count), uint16_t(value));
            count++;
        }
    }
    if (count < capacity)
        memory.Store16(out + 2 * uint32_t(count), 0);
    else if (count > 0)
        memory.Store16(out + 2 * uint32_t(count) - 2, 0);
    return ctx.r3.u32;
})

// character_to_wide(r3 u16 out or 0, r4 string, r5 length) -> 0 when r4
// or r5 is 0 (nothing stored) or the first byte is 0 (u16 *r3 = 0 when r3
// is set), else 1 with u16 *r3 = the byte (zero-extended) when r3 is set
// (an mbtowc for single-byte characters; name unconfirmed).
H3_REPLACE_STORES(821885A0, character_to_wide, {
    uint32_t out = ctx.r3.u32, string = ctx.r4.u32;
    if (string == 0 || ctx.r5.u32 == 0)
        return 0u;
    uint8_t c = objects::Load8(string);
    if (out != 0)
        stores.Store16(out, c);
    return c != 0 ? 1u : 0u;
})
