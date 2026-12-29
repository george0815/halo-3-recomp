// Text: copying, comparing and searching (docs/ROADMAP.md 6.2).
//
// A text is a row of characters that ends with a 0. Most here have 8-bit characters; those with "u", "w" or
// "wide" in their name have 16-bit ones, 2 bytes each. Some are the game's own functions, others belong to the
// C library that was built into it (strncmp, wcschr...); those have their real names.
//
// H3Native/README.md explains how to read these functions; the other names are guesses.

#include "objects/call_helpers.h"
#include "replace.h"
#include "types/variables_levels.h"
#include "types/variables_program.h"

#include <algorithm>
#include <cstdint>

H3_GAME_FUNCTION(82081FF0, csstrstr);
H3_GAME_FUNCTION(82082070, csstrncpy);
H3_GAME_FUNCTION(820822A8, csstrnlwr_256);
H3_GAME_FUNCTION(82590998, game_strcspn);  // strcspn

namespace
{
    using namespace h3::native;
    using namespace h3::native::objects::call_helpers;
    using namespace h3::native::vars;
    using objects::Load16;
    using objects::Load32;
    using objects::Load8;
}

// Copies a text of at most a given size, and fills the rest of the space with zeros (C's strncpy).
//   In:  r3 where to; r4 the text; r5 the size of the space
//   Out: r3 as it came. A text that is too long is cut off and gets no 0 at its end
// (name unconfirmed)
H3_REPLACE_INT(82082070, csstrncpy, {
    const uint32_t to = ctx.r3.u32, text = ctx.r4.u32, size = ctx.r5.u32;
    // Copy letter by letter, up to and including the 0 at the end
    uint32_t i = 0;
    for (bool isOver = false; i < size && !isOver; i++)
    {
        const uint32_t letter = Load8(text + i);
        Store8(to + i, letter);
        isOver = letter == 0;
    }
    // Fill what is left with zeros
    for (; i < size; i++)
        Store8(to + i, 0);
    return to;
})

// Copies a text of 16-bit characters. Unlike csstrncpy, the copy always ends with a 0.
//   In:  r3 where to; r4 the text; r5 the size of the space, in characters
//   Out: r3 as it came
// (name unconfirmed)
H3_REPLACE_INT(8208A3C0, ustrncpy, {
    const uint32_t to = ctx.r3.u32, text = ctx.r4.u32, size = ctx.r5.u32;
    // Copy character by character (2 bytes each), up to and including the 0 at the end
    for (int32_t i = 0; i < int32_t(size); i++)
    {
        const uint32_t character = Load16(text + uint32_t(i) * 2);
        Store16(to + uint32_t(i) * 2, character);
        if (character == 0)
            break;
    }
    // Always put a 0 in the last place, in case the text was too long. With a size of 0 this writes just before the space, a mistake that the
    // original makes too
    Store16(to + size * 2 - 2, 0);
    return to;
})

// Finds a text inside another (C's strstr).
//   In:  r3 the text to search; r4 what to look for
//   Out: r3 = where it starts, or 0. An empty r4 is found at once
// (name unconfirmed)
H3_REPLACE_INT(82081FF0, csstrstr, {
    const uint32_t text = ctx.r3.u32, wanted = ctx.r4.u32;
    if (Load8(wanted) == 0)
        return text;
    // Try every place in the text
    for (uint32_t at = text; Load8(at) != 0; at++)
    {
        // Compare from here until something differs, or what we look for ends: then all of it was the same
        uint32_t same = 0;
        while (Load8(wanted + same) != 0 && Load8(at + same) == Load8(wanted + same))
            same++;
        if (Load8(wanted + same) == 0)
            return at;
    }
    return 0;
})

// Gives the length of a text of 16-bit characters.
//   In:  r3 the text
//   Out: r3 = how many characters, without the 0 at the end
// (name unconfirmed)
H3_REPLACE_INT(8208A410, ustrlen, {
    const uint32_t text = ctx.r3.u32;
    // Walk to the 0 at the end, 2 bytes at a time
    uint32_t end = text;
    while (Load16(end) != 0)
        end += 2;
    return (end - text) / 2;
})

// Turns A to Z into a to z, and leaves every other 16-bit character alone (C's towlower).
//   In:  r3 the character
//   Out: r3 = the small letter
H3_REPLACE_INT(8258EE38, towlower, {
    uint32_t c = ctx.r3.u32 & 0xFFFF;
    // 0xFFFF is "no character" and stays as it is
    if (c == 0xFFFF)
        return ctx.r3.u32;
    // 65 to 90 are A to Z; the small letters are 32 higher
    if (c >= 65 && c <= 90)
        c += 32;
    return c & 0xFFFF;
})

// Tells whether a byte is the first of a two-byte character, as in Japanese text (C's isleadbyte).
//   In:  r3 the byte
//   Out: r3 = 0 or not 0
H3_REPLACE_INT(8258F820, isleadbyte, {
    // The C library has a table with one 16-bit number of flags per byte value
    const uint32_t table = Load32(Load32(kLibraryLanguage) + 200);
    // << 1 is times 2, the size of each; the top flag (0x8000) is the one we want
    return uint32_t(Load16(table + (ctx.r3.u32 << 1 & 0x1FE))) & 0xFFFF8000u;
})

// Compares the first characters of two texts (C's strncmp).
//   In:  r3 and r4 the texts; r5 how many characters at most
//   Out: r3 = 0 when they are the same, else the difference between the first two that aren't
H3_REPLACE_INT(8258F280, strncmp, {
    uint32_t a = ctx.r3.u32, b = ctx.r4.u32, counter = ctx.r5.u32;
    // No characters to compare: the same
    if (ctx.r5.s32 <= 0)
        return 0;
    for (uint32_t i = 0;; i++)
    {
        // Compare one character of each
        const uint8_t x = Load8(a + i), y = Load8(b + i);
        const uint32_t difference = uint32_t(int32_t(x) - int32_t(y));
        // Stop at the last one allowed, at the end of the text, or where they differ
        if (--counter == 0 || x == 0 || difference != 0)
            return difference;
    }
})

// Compares two texts of 16-bit characters (C's wcscmp).
//   In:  r3 and r4 the texts
//   Out: r3 = -1 when the first comes earlier, 0 when they are the same, 1 when it comes later
H3_REPLACE_INT(8258F528, wcscmp, {
    uint32_t a = ctx.r3.u32, b = ctx.r4.u32;
    for (;; a += 2, b += 2)
    {
        // Compare one character of each (2 bytes)
        const uint16_t x = Load16(a), y = Load16(b);
        const int32_t difference = int32_t(x) - int32_t(y);
        // The first difference decides
        if (difference != 0)
            return difference < 0 ? 0xFFFFFFFFu : 1u;
        // Both end here: the same
        if (y == 0)
            return 0;
    }
})

// Finds the first place of a character in a text of 16-bit characters (C's wcschr).
//   In:  r3 the text; r4 the character; 0 finds the text's end
//   Out: r3 = where it is, or 0
H3_REPLACE_INT(8258F570, wcschr, {
    const uint32_t text = ctx.r3.u32, wanted = ctx.r4.u32;
    // Walk until the character or the end
    const uint32_t character = wanted & 0xFFFF;
    uint32_t at = text;
    while (Load16(at) != 0 && Load16(at) != character)
        at += 2;
    return Load16(at) == character ? at : 0;
})

// Compares the first characters of two texts of 16-bit characters (C's wcsncmp).
//   In:  r3 and r4 the texts; r5 how many characters at most
//   Out: r3 = 0 when they are the same, else the difference between the first two that aren't
H3_REPLACE_INT(8258F5B0, wcsncmp, {
    uint32_t a = ctx.r3.u32, b = ctx.r4.u32, left = ctx.r5.u32;
    if (left == 0)
        return 0;
    // Leave the last character for the end of this function, which compares wherever we stopped
    left--;
    while (left != 0)
    {
        // Stop at the end of the text, or where they differ
        const uint16_t x = Load16(a);
        if (x == 0 || x != Load16(b))
            break;
        left--;
        a += 2;
        b += 2;
    }
    return uint32_t(int32_t(Load16(a)) - int32_t(Load16(b)));
})

// Finds the last place of a character in a text (C's strrchr).
//   In:  r3 the text; r4 the character; 0 finds the text's end
//   Out: r3 = where it is, or 0
H3_REPLACE_INT(825901D0, strrchr, {
    const uint32_t text = ctx.r3.u32, character = ctx.r4.u32;
    // Go through the whole text with the 0 at its end, and remember the newest place where it was
    uint32_t last = 0;
    for (uint32_t at = text;; at++)
    {
        if (Load8(at) == character)
            last = at;
        if (Load8(at) == 0)
            return last;
    }
})

// Gives how many characters come before the first one from a set (C's strcspn).
//   In:  r3 the text; r4 the set, as a text
//   Out: r3 = the count; the whole length when none is in it
H3_REPLACE_INT(82590998, strcspn, {
    const uint32_t text = ctx.r3.u32, set = ctx.r4.u32;
    // The original keeps a list on the stack: one bit for each of the 256 letters, on when it is in the set. The 0 at the end of a text always is
    const uint32_t list = ctx.r1.u32 - 32;
    FillWords(list, 0, 8);
    for (uint32_t at = set; Load8(at) != 0; at++)
        Store8(list + Load8(at) / 8, Load8(list + Load8(at) / 8) | 1u << Load8(at) % 8);
    Store8(list, Load8(list) | 1);
    // Count characters until one is in the set
    uint32_t count = 0;
    while ((Load8(list + Load8(text + count) / 8) & 1u << Load8(text + count) % 8) == 0)
        count++;
    return count;
})

// Copies a text of 16-bit characters into a space for 1024 of them.
//   In:  r3 where to; r4 the text
//   Out: r3 as it came. The copy always ends with a 0
// (name unconfirmed)
H3_REPLACE_INT(821BFEB8, wchar_string_copy_1024, {
    const uint32_t to = ctx.r3.u32, text = ctx.r4.u32;
    constexpr uint32_t kRoom = 1024;
    for (uint32_t i = 0; i < kRoom; i++)
    {
        // Copy character by character (2 bytes each), up to and including the 0 at the end
        const uint32_t character = Load16(text + i * 2);
        Store16(to + i * 2, character);
        if (character == 0)
            break;
    }
    // Always put a 0 in the last place, in case the text was too long
    Store16(to + (kRoom - 1) * 2, 0);
    return to;
})

namespace
{
    constexpr uint32_t kWideCtypeTable = 0x82721A78;  // where the C library's table of kinds of letters is

    // Which of the asked kinds a character is
    uint32_t WideCtype(uint32_t c, uint32_t mask)
    {
        c &= 0xFFFF;
        // "No character", or one the table doesn't have
        if (c == 0xFFFF || c >= 256)
            return 0;
        // The table has a 16-bit number per character, with one bit for each kind it is
        return Load16(Load32(kWideCtypeTable) + c * 2) & (mask & 0xFFFF);
    }
}

// Gives the length of a text of 16-bit characters, but looks at 256 at most.
//   In:  r3 the text
//   Out: r3 = how many characters
// (name unconfirmed)
H3_REPLACE_INT(821981E8, ustrnlen_256, {
    const uint32_t s = ctx.r3.u32;
    for (uint32_t n = 0; n < 256; n++)
        if (Load16(s + n * 2) == 0)
            return n;
    return 256;
})

// Asks what kinds a character is: letter, digit, space and so on (C's iswctype).
//   In:  r3 the character; r4 the kinds, one bit each
//   Out: r3 = those it is; always 0 for characters above 255
H3_REPLACE_INT(82594110, iswctype, {
    return WideCtype(ctx.r3.u32, ctx.r4.u32);
})

// Tells whether a character is a space, tab or line end (C's iswspace).
//   In:  r3 the character
//   Out: r3 = 0 or not 0
H3_REPLACE_INT(8258F850, iswspace, {
    // 8 is the bit for "space"
    return WideCtype(ctx.r3.u32, 8);
})

// Tells whether a character is a letter (C's iswalpha).
//   In:  r3 the character
//   Out: r3 = 0 or not 0
H3_REPLACE_INT(8258F840, iswalpha, {
    // 0x103 has the bits for capital letter, small letter, and other letters
    return WideCtype(ctx.r3.u32, 0x103);
})

// Turns A to Z into a to z in a text, in place, for 256 characters at most.
//   In:  r3 the text; r4 is only left on the caller's stack
//   Out: r3 as it came
// (name unconfirmed)
H3_REPLACE_INT(820822A8, csstrnlwr_256, {
    const uint32_t text = ctx.r3.u32, unused = ctx.r4.u32;
    constexpr uint32_t kMost = 256;
    Store32(ctx.r1.u32 + 28, unused);
    for (uint32_t at = text; at != text + kMost && Load8(at) != 0; at++)
    {
        // The small letters are 32 higher
        const uint32_t letter = Load8(at);
        if (letter >= 'A' && letter <= 'Z')
            Store8(at, letter + 32);
    }
    return text;
})

namespace
{
    // A letter as csstricmp compares it: A to Z become a to z
    uint32_t LowerNarrow(uint8_t c)
    {
        // A byte above 127 counts as negative here, and ends up as 0xFF80 or higher
        uint32_t wide = uint32_t(int32_t(int8_t(c))) & 0xFFFF;
        // 65 to 90 are A to Z; the small letters are 32 higher
        if (wide >= 65 && wide <= 90)
            wide += 32;
        return wide;
    }

    constexpr uint32_t kDriveSeparator = 0x82000AE4;  // the text ":\"
    constexpr uint32_t kMapsDirectory = 0x82000E18;  // the text "d:\maps\"
    constexpr uint32_t kDot = 0x82000AF0;  // the text "."
}

// Compares two texts without caring about capital letters.
//   In:  r3 and r4 the texts
//   Out: r3 = -1 when the first comes earlier, 0 when they are the same, 1 when it comes later
// (name unconfirmed)
H3_REPLACE_INT(8219A540, csstricmp, {
    const uint32_t a = ctx.r3.u32, b = ctx.r4.u32;
    // Take the first character of each, as a small letter
    uint32_t x = LowerNarrow(Load8(a)), y = LowerNarrow(Load8(b));
    for (uint32_t i = 0; x != 0; i++)
    {
        // The second text ended first, so the first comes later
        if (y == 0)
            return 1;
        // The first difference decides
        if (x != y)
            return int32_t(x) > int32_t(y) ? 1u : 0xFFFFFFFFu;
        // On to the next character of each
        x = LowerNarrow(Load8(a + i + 1));
        y = LowerNarrow(Load8(b + i + 1));
    }
    // The first text ended. If the second did too they are the same, else the first comes earlier
    return y == 0 ? 0u : 0xFFFFFFFFu;
})

// Tells whether a file path names a drive (it has ":\" in it) but isn't in the maps folder, "d:\maps\".
//   In:  r3 the path
//   Out: r3 = 1 or 0; for a path with a drive, 0x8319A3E0 now points at the text "d:\maps\"
// (name unconfirmed)
H3_REPLACE_INT(82081F88, path_is_absolute_outside_maps, {
    const uint32_t path = ctx.r3.u32;
    GuestFrame frame(ctx, base, 16);
    // No drive in it: a normal path inside the game
    if (Call(ctx, base, csstrstr, path, kDriveSeparator) == 0)
        return 0;
    // The original sets this pointer to that text along the way
    Store32(kMapsFolder, kMapsDirectory);
    return Call(ctx, base, csstrstr, path, kMapsDirectory) == 0;
})

// Copies a file name without its extension, in small letters.
//   In:  r3 the name; r4 where to; 256 characters at most
//   Out: r3 = r4
// (name unconfirmed)
H3_REPLACE_INT(821F5C40, string_copy_base_name_lowercase, {
    const uint32_t name = ctx.r3.u32, to = ctx.r4.u32;
    constexpr uint32_t kMost = 256;
    GuestFrame frame(ctx, base, 32);
    // Copy what comes before the first dot, and one more for the 0 at the end. What was copied last is the dot, so write that 0
    const uint32_t size = std::min(Call(ctx, base, game_strcspn, name, kDot) + 1, kMost);
    Call(ctx, base, csstrncpy, to, name, size);
    Store8(to + size - 1, 0);
    return Call(ctx, base, csstrnlwr_256, to, kMost);
})
