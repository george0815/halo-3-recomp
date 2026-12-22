// Texts of 16-bit characters (capitals, copies, from UTF-8) and one colour conversion (docs/ROADMAP.md 6.2).
// H3Native/README.md explains how to read these functions; names are guesses.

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

    // A longer text can't be right: then the original function handles it
    constexpr uint32_t kMaxCharacters = 0x10000;

    constexpr uint32_t kCopyCharacters = 256;  // 821BFE40: u16 [256], the last forced to 0

    constexpr uint32_t kByteScale = 0x82039294;  // 1 / 255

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
//   Out: r3 unchanged
// (name unconfirmed)
H3_REPLACE_STORES(821AB068, wide_string_to_upper, {
    uint32_t string = ctx.r3.u32;
    int32_t limit = int32_t(ctx.r4.u32);
    StoreOverlay memory(stores);
    // An empty text: done
    if (memory.Load16(string) == 0)
        return string;
    uint32_t at = string;
    for (uint32_t n = 0;; n++)
    {
        // The limit is used up
        if (limit < 0)
            return string;
        // No text is this long: let the original function handle it
        if (n >= kMaxCharacters)
            return std::nullopt;
        // Written back even when nothing changed, as the original does
        memory.Store16(at, UpperCase(memory.Load16(at)));
        at += 2;
        limit--;
        // The end of the text
        if (memory.Load16(at) == 0)
            return string;
    }
})

// Copies a text of 16-bit characters into a space for 256 of them.
//   In:  r3 where to; r4 the text
//   Out: r3 unchanged. The copy always ends with a 0
// (name unconfirmed)
H3_REPLACE_STORES(821BFE40, wide_string_copy_256, {
    uint32_t dest = ctx.r3.u32, source = ctx.r4.u32;
    StoreOverlay memory(stores);
    for (uint32_t i = 0; i < kCopyCharacters; i++)
    {
        // Copy character by character (2 bytes each), up to and including the 0 at the end
        uint16_t c = memory.Load16(source + 2 * i);
        memory.Store16(dest + 2 * i, c);
        if (c == 0)
            break;
    }
    // Always put a 0 in the last place (255 * 2), in case the text was too long
    memory.Store16(dest + 510, 0);
    return dest;
})

// Turns a colour from four bytes (0 to 255 each) into four floats (0 to 1).
//   In:  r3 the colour: from the top byte down alpha, red, green, blue
//   Out: r4 {alpha, red, green, blue}; r3 = r4
// (name unconfirmed)
H3_REPLACE_STORES(822987C8, pixel32_to_real_argb, {
    // Graphics code uses another way of rounding very small numbers: let the original function handle that
    if (ppc::FlushModeOn())
        return std::nullopt;
    uint64_t color = ctx.r3.u64;
    uint32_t out = ctx.r4.u32, sp = ctx.r1.u32;
    // Move each byte to the bottom and keep only that one (0xFF)
    uint64_t red = (color >> 16) & 0xFF, alpha = (color >> 24) & 0xFF, green = (color >> 8) & 0xFF, blue = color & 0xFF;
    // The original puts them on the stack to turn them into floats; the check compares that
    stores.Store64(sp - 24, red);
    stores.Store64(sp - 32, alpha);
    stores.Store64(sp - 16, green);
    stores.Store64(sp - 8, blue);
    // 1/255, so 255 becomes 1. Single() rounds to a float after each step, as the console does
    double scale = double(objects::LoadFloat(kByteScale));
    stores.Store32(out + 4, SingleBits(Single(Single(double(red)) * scale)));
    stores.Store32(out + 0, SingleBits(Single(Single(double(alpha)) * scale)));
    stores.Store32(out + 8, SingleBits(Single(Single(double(green)) * scale)));
    stores.Store32(out + 12, SingleBits(Single(Single(double(blue)) * scale)));
    return out;
})

// Turns UTF-8 text into 16-bit characters.
// UTF-8 uses 1 byte for plain letters and up to 4 for others. The first byte tells how many; all that follow
// start with the bits 10. Bytes that don't fit this are skipped.
//   In:  r3 the text; r4 where to; r5 the size of that space, in characters
//   Out: r3 unchanged. The result ends with a 0
// (name unconfirmed)
H3_REPLACE_STORES(821AB440, utf8_string_to_wide, {
    uint32_t source = ctx.r3.u32, out = ctx.r4.u32;
    int32_t capacity = int32_t(ctx.r5.u32);
    // The original saves these registers on the stack; the check compares that too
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
        // The first byte of a character. The bits at its top say how many bytes the character has
        uint32_t lead = memory.Load8(source + at);
        uint32_t length = 1, value = 0;
        bool valid = true;
        // 0xxxxxxx: one byte, a plain letter
        if ((lead & 0x80) == 0)
            value = lead;
        else if ((lead & 0xE0) == 0xC0)
            // 110xxxxx: two bytes. The x bits are the first part of the character's number
            value = lead & 0x1F, length = 2;
        else if ((lead & 0xF0) == 0xE0)
            // 1110xxxx: three bytes
            value = lead & 0x0F, length = 3;
        else if ((lead & 0xF8) == 0xF0)
            // 11110xxx: four bytes
            value = lead & 0x07, length = 4;
        else
            // Not the start of a character
            valid = false;
        for (uint32_t i = 1; valid && i < length; i++)
        {
            // Each byte that follows (10xxxxxx) adds 6 bits at the bottom
            uint32_t next = memory.Load8(source + at + i);
            value = ((value << 6) & 0xFFFFFFC0) | (next & 0x3F);
            // It doesn't start with 10: this isn't a real character
            if ((next & 0xC0) != 0x80)
                valid = false;
        }
        // Go on after the character, or one byte further when it wasn't a real one
        at += valid ? length : 1;
        // Write it while there is room. Only the low 16 bits fit
        if (valid && count < capacity)
        {
            memory.Store16(out + 2 * uint32_t(count), uint16_t(value));
            count++;
        }
    }
    // End with a 0: after the last character, or over it when the space is full
    if (count < capacity)
        memory.Store16(out + 2 * uint32_t(count), 0);
    else if (count > 0)
        memory.Store16(out + 2 * uint32_t(count) - 2, 0);
    return ctx.r3.u32;
})

// Turns a text's first character into a 16-bit one (C's mbtowc, for characters of one byte).
//   In:  r3 where to, or 0; r4 the text; r5 its length
//   Out: r3 = 1, or 0 when there is no character
// (name unconfirmed)
H3_REPLACE_STORES(821885A0, character_to_wide, {
    uint32_t out = ctx.r3.u32, string = ctx.r4.u32;
    // No text, or no characters in it
    if (string == 0 || ctx.r5.u32 == 0)
        return 0u;
    // The first byte is the character. It is only stored when the caller gave a place for it
    uint8_t c = objects::Load8(string);
    if (out != 0)
        stores.Store16(out, c);
    // 0 means the text ends here
    return c != 0 ? 1u : 0u;
})
