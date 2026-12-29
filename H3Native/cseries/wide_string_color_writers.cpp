// Texts of 16-bit characters (capitals, copies, from UTF-8) and one color conversion (docs/ROADMAP.md 6.2).
// H3Native/README.md explains how to read these functions; names are guesses.

#include "cseries/ppc_float.h"
#include "objects/call_helpers.h"
#include "replace.h"

#include <cstdint>

namespace
{
    using namespace h3::native;
    using namespace h3::native::objects::call_helpers;
    using objects::Load16;
    using objects::Load8;
    using objects::Single;
    namespace ppc = cseries::ppc;

    // From small to capital letters: a to z, the letters with accents, and the Greek ones
    uint16_t UpperCase(uint16_t c)
    {
        // a to z, the accented letters of western Europe, and Greek: the capital is 32 lower. Adding 0xFFE0 to a
        // 16-bit number is the same as taking off 32. (This also changes the division sign, 247, a mistake of the
        // original)
        if ((c >= 97 && c <= 122) || (c >= 224 && c <= 254) || (c >= 945 && c <= 969))
            return uint16_t(c + 0xFFE0);
        // Letters of central Europe, where capital and small letters take turns: the capital is 1 lower. (Where the
        // small one has the even number, or for a letter that is a capital already, this gives a wrong letter. So
        // does the original)
        if (c >= 257 && c <= 382)
            return uint16_t(c + 0xFFFF);
        return c;
    }
}

// Turns the letters of a text of 16-bit characters into capitals, in place, accented and Greek ones too.
//   In:  r3 the text; r4 how many characters at most, minus 1
//   Out: r3 as it came
// (name unconfirmed)
H3_REPLACE_INT(821AB068, wide_string_to_upper, {
    const uint32_t text = ctx.r3.u32, most = ctx.r4.u32;
    // Written back even when nothing changes, as the original does
    int32_t left = int32_t(most);
    for (uint32_t at = text; Load16(at) != 0 && left >= 0; at += 2, left--)
        Store16(at, UpperCase(Load16(at)));
    return text;
})

// Copies a text of 16-bit characters into a space for 256 of them. The copy always ends with a 0.
//   In:  r3 where to; r4 the text
//   Out: r3 as it came
// (name unconfirmed)
H3_REPLACE_INT(821BFE40, wide_string_copy_256, {
    const uint32_t out = ctx.r3.u32, text = ctx.r4.u32;
    constexpr uint32_t kPlaces = 256;
    for (uint32_t i = 0; i < kPlaces; i++)
    {
        const uint32_t character = Load16(text + i * 2);
        Store16(out + i * 2, character);
        if (character == 0)
            break;
    }
    // Always put a 0 in the last place, in case the text was too long
    Store16(out + (kPlaces - 1) * 2, 0);
    return out;
})

// Turns a color from four bytes (0 to 255 each) into four real numbers (0 to 1).
//   In:  r3 the color: from the top byte down how solid, red, green, blue; r4 where to put the four numbers, in the same order
//   Out: r3 = that address
// (name unconfirmed)
H3_REPLACE_INT(822987C8, pixel32_to_real_argb, {
    const uint32_t color = ctx.r3.u32, out = ctx.r4.u32;
    constexpr uint32_t kByteToUnit = 0x82039294;  // 1 / 255
    ppc::FlushModeOff flushModeOff(ctx);
    for (uint32_t i = 0; i < 4; i++)
    {
        // The original leaves each byte on the stack; so do we
        const uint32_t part = color >> (24 - i * 8) & 0xFF;
        Store64(ctx.r1.u32 - 32 + i * 8, part);
        StoreFloat(out + i * 4, Single(ToReal(part) * Real(kByteToUnit)));
    }
    return out;
})

// Turns UTF-8 text into 16-bit characters. UTF-8 uses 1 byte for plain letters and up to 4 for others. The first byte tells how many; all that
// follow start with the bits 10. Bytes that don't fit this are skipped.
//   In:  r3 the text; r4 where to; r5 the size of that space, in characters
//   Out: r3 as it came. The result ends with a 0
// (name unconfirmed)
H3_REPLACE_INT(821AB440, utf8_string_to_wide, {
    const uint32_t text = ctx.r3.u32, out = ctx.r4.u32, places = ctx.r5.u32;
    uint32_t at = text, written = 0;
    while (Load8(at) != 0)
    {
        // The bits at the top of the first byte say how many bytes the character has: 0 one, 110 two, 1110 three, 11110 four. (0: this byte isn't
        // the beginning of a character.) The bits below them are the first part of the character's number
        const uint32_t lead = Load8(at),
                       bytes = lead < 0x80 ? 1
            : (lead & 0xE0) == 0xC0        ? 2
            : (lead & 0xF0) == 0xE0        ? 3
            : (lead & 0xF8) == 0xF0        ? 4
                                           : 0;
        uint32_t character = bytes < 2 ? lead : lead & 0xFF >> (bytes + 1);
        bool isValid = bytes != 0;
        // Each byte that follows (10xxxxxx) adds 6 bits at the bottom
        for (uint32_t i = 1; isValid && i < bytes; i++)
        {
            const uint32_t next = Load8(at + i);
            character = character << 6 | (next & 0x3F);
            isValid = (next & 0xC0) == 0x80;
        }
        // Go on after the character, or one byte further when it wasn't a real one
        at += isValid ? bytes : 1;
        // Write it while there is room. Only the lower 16 bits fit
        if (isValid && int32_t(written) < int32_t(places))
            Store16(out + written++ * 2, character);
    }
    // End with a 0: after the last character, or over it when the space is full
    if (int32_t(written) < int32_t(places))
        Store16(out + written * 2, 0);
    else if (written != 0)
        Store16(out + written * 2 - 2, 0);
    return text;
})

// Turns a text's first character into a 16-bit one (C's mbtowc, for characters of one byte).
//   In:  r3 where to, or 0; r4 the text; r5 its length
//   Out: r3 = 1, or 0 when there is no character
// (name unconfirmed)
H3_REPLACE_INT(821885A0, character_to_wide, {
    const uint32_t out = ctx.r3.u32, text = ctx.r4.u32, bytes = ctx.r5.u32;
    if (text == 0 || bytes == 0)
        return 0;
    // 0 means that the text ends here; it is stored, too
    const uint32_t character = Load8(text);
    if (out != 0)
        Store16(out, character);
    return character != 0;
})
