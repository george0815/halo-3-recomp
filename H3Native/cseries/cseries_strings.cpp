// Text: copying, comparing and searching (docs/ROADMAP.md 6.2).
//
// A text is a row of characters that ends with a 0. Most here have 8-bit characters; those with "u", "w" or
// "wide" in their name have 16-bit ones, 2 bytes each. Some are the game's own functions, others belong to the
// C library that was built into it (strncmp, wcschr...); those have their real names.
//
// Copies go through a StoreOverlay, which remembers what was written, because the two texts may overlap. Loops
// stop at kMaxLength, a length no real text has, and leave the call to the original.
// H3Native/README.md explains how to read these functions; the other names are guesses.

#include "cseries/store_overlay.h"
#include "objects/object_reads.h"
#include "replace.h"

#include <cstdint>
#include <optional>

namespace
{
    namespace objects = h3::native::objects;
    using h3::native::GuestStores;
    using h3::native::Run;
    using h3::native::cseries::StoreOverlay;
    using objects::Load16;
    using objects::Load32;
    using objects::Load8;

    // Longest string (characters) or copy the replacements walk.
    constexpr uint32_t kMaxLength = 1u << 20;

    constexpr uint32_t kLocale = 0x82721220;  // which language the C library uses; +200 is its table of kinds of letters

    // csstrncpy's body (sub_82082070): strncpy through memory.
    void StringCopy(StoreOverlay& memory, uint32_t dest, uint32_t source, uint32_t size)
    {
        uint32_t i = 0;
        // Copy character by character, up to and including the 0 at the end
        for (; i < size; i++)
        {
            uint8_t c = memory.Load8(source + i);
            memory.Store8(dest + i, c);
            if (c == 0)
            {
                i++;
                break;
            }
        }
        // Fill what is left with zeros
        for (; i < size; i++)
            memory.Store8(dest + i, 0);
    }

    // Finds a text in another one, like the C function strstr. No value when they are too long
    std::optional<uint32_t> StringFind(uint32_t string, uint32_t sub)
    {
        // Looking for nothing: found right at the start
        if (Load8(sub) == 0)
            return string;
        // Try every place in the text
        for (uint32_t at = string, n = 0; Load8(at) != 0; at++, n++)
        {
            if (n > kMaxLength)
                return std::nullopt;
            // Compare from here until something differs, or one of the two ends
            uint32_t i = 0;
            for (;; i++)
            {
                if (i > kMaxLength)
                    return std::nullopt;
                uint8_t s = Load8(sub + i);
                if (s == 0 || Load8(at + i) != s)
                    break;
                // The text ends after this character: stop here, one further
                if (Load8(at + i + 1) == 0)
                {
                    i++;
                    break;
                }
            }
            // We got to the end of what we look for, so all of it was the same
            if (Load8(sub + i) == 0)
                return at;
        }
        return 0u;
    }

    // How many letters at the beginning aren't in a set of letters, like the C function strcspn. No value when
    // they are too long
    std::optional<uint32_t> StringSpanExcluding(uint32_t string, uint32_t set)
    {
        // A table with one yes or no per possible byte: is it in the set? The 0 at the end of a text always is
        bool in[256] = {};
        in[0] = true;
        for (uint32_t n = 0; Load8(set + n) != 0; n++)
        {
            if (n > kMaxLength)
                return std::nullopt;
            in[Load8(set + n)] = true;
        }
        // Count characters until one is in the set
        uint32_t i = 0;
        for (; !in[Load8(string + i)]; i++)
            if (i > kMaxLength)
                return std::nullopt;
        return i;
    }
}

// Copies a text of at most a given size, and fills the rest of the space with zeros (C's strncpy).
//   In:  r3 where to; r4 the text; r5 the size of the space
//   Out: r3 unchanged. A text that is too long is cut off and gets no 0 at its end
// (name unconfirmed)
H3_REPLACE_STORES(82082070, csstrncpy, {
    uint32_t dest = ctx.r3.u32, source = ctx.r4.u32, size = ctx.r5.u32;
    // No text is this long: let the original function handle it
    if (size > kMaxLength)
        return std::nullopt;
    // Only for the replay check: also compare the whole space with what the original leaves there
    if (run == Run::Check && dest >= 0x10000 && size != 0)
        stores.Watch(dest, size);
    StoreOverlay memory(stores);
    // All the work is in StringCopy above
    StringCopy(memory, dest, source, size);
    return dest;
})

// Copies a text of 16-bit characters. Unlike csstrncpy, the copy always ends with a 0.
//   In:  r3 where to; r4 the text; r5 the size of the space, in characters
//   Out: r3 unchanged
// (name unconfirmed)
H3_REPLACE_STORES(8208A3C0, ustrncpy, {
    uint32_t dest = ctx.r3.u32, source = ctx.r4.u32, count = ctx.r5.u32;
    // The last place in the space. No text is this long: let the original function handle it
    int32_t last = int32_t(count) - 1;
    if (last >= int32_t(kMaxLength))
        return std::nullopt;
    // Only for the replay check: also compare the whole space with what the original leaves there
    if (run == Run::Check && dest >= 0x10000 && last >= 0)
        stores.Watch(dest, uint32_t(last + 1) * 2);
    StoreOverlay memory(stores);
    // Copy character by character (2 bytes each), up to and including the 0 at the end
    for (int32_t i = 0; i <= last; i++)
    {
        uint16_t c = memory.Load16(source + uint32_t(i) * 2);
        memory.Store16(dest + uint32_t(i) * 2, c);
        if (c == 0)
            break;
    }
    // Always put a 0 in the last place, in case the text was too long. With a size of 0 this writes just before the
    // space, a mistake that the original makes too
    memory.Store16(dest + ((count << 1) & 0xFFFFFFFEu) - 2, 0);
    return dest;
})

// Finds a text inside another (C's strstr).
//   In:  r3 the text to search; r4 what to look for
//   Out: r3 = where it starts, or 0. An empty r4 is found at once
// (name unconfirmed)
H3_REPLACE_INT(82081FF0, csstrstr, {
    return StringFind(ctx.r3.u32, ctx.r4.u32);
})

// Gives the length of a text of 16-bit characters.
//   In:  r3 the text
//   Out: r3 = how many characters, without the 0 at the end
// (name unconfirmed)
H3_REPLACE_INT(8208A410, ustrlen, {
    uint32_t string = ctx.r3.u32, at = string;
    // Walk to the 0 at the end, 2 bytes at a time
    for (uint32_t n = 0; Load16(at) != 0; n++, at += 2)
        if (n > kMaxLength)
            return std::nullopt;
    // The original walks one past it and takes 1 off again. >> 1 turns bytes into characters
    at += 2;
    return uint32_t((int32_t(at - string) >> 1) - 1);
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
    uint32_t table = Load32(Load32(kLocale) + 200);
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
        if (i > kMaxLength)
            return std::nullopt;
        // Compare one character of each
        uint8_t x = Load8(a + i), y = Load8(b + i);
        uint32_t difference = uint32_t(int32_t(x) - int32_t(y));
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
    for (uint32_t i = 0;; i++, a += 2, b += 2)
    {
        if (i > kMaxLength)
            return std::nullopt;
        // Compare one character of each (2 bytes)
        uint16_t x = Load16(a), y = Load16(b);
        int32_t difference = int32_t(x) - int32_t(y);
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
    uint32_t at = ctx.r3.u32;
    uint16_t c = uint16_t(ctx.r4.u32);
    // Walk until the character or the end
    for (uint32_t n = 0; Load16(at) != 0 && Load16(at) != c; n++, at += 2)
        if (n > kMaxLength)
            // Which of the two was it?
            return std::nullopt;
    return Load16(at) == c ? at : 0;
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
    for (uint32_t n = 0; left != 0; n++)
    {
        if (n > kMaxLength)
            return std::nullopt;
        // Stop at the end of the text, or where they differ
        uint16_t x = Load16(a);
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
    uint32_t at = ctx.r3.u32;
    int32_t c = ctx.r4.s32;
    // Looking for 0 means looking for the text's end
    if (c == 0)
    {
        for (uint32_t n = 0; Load8(at) != 0; n++, at++)
            if (n > kMaxLength)
                return std::nullopt;
        return at;
    }
    // Go through the whole text, and remember the newest place we saw it
    uint32_t last = 0;
    for (uint32_t n = 0;; n++, at++)
    {
        if (n > kMaxLength)
            return std::nullopt;
        uint8_t ch = Load8(at);
        if (int32_t(ch) == c)
            last = at;
        else if (ch == 0)
            return last;
    }
})

// Gives how many characters come before the first one from a set (C's strcspn).
//   In:  r3 the text; r4 the set, as a text
//   Out: r3 = the count; the whole length when none is in it
H3_REPLACE_INT(82590998, strcspn, {
    return StringSpanExcluding(ctx.r3.u32, ctx.r4.u32);
})

// Copies a text of 16-bit characters into a space for 1024 of them.
//   In:  r3 where to; r4 the text
//   Out: r3 unchanged. The copy always ends with a 0
// (name unconfirmed)
H3_REPLACE_STORES(821BFEB8, wchar_string_copy_1024, {
    uint32_t dest = ctx.r3.u32, source = ctx.r4.u32;
    // Only for the replay check: also compare the whole space with what the original leaves there
    if (run == Run::Check && dest >= 0x10000)
        stores.Watch(dest, 2048);
    StoreOverlay memory(stores);
    for (uint32_t i = 0; i < 1024; i++)
    {
        // Copy character by character (2 bytes each), up to and including the 0 at the end
        uint16_t c = memory.Load16(source + i * 2);
        memory.Store16(dest + i * 2, c);
        if (c == 0)
            break;
    }
    // Always put a 0 in the last place (1023 * 2), in case the text was too long
    memory.Store16(dest + 2046, 0);
    return dest;
})

namespace
{
    constexpr uint32_t kWideCtypeTable = 0x82721A78;  // where the C library's table of kinds of letters is

    // iswctype for the first 256 characters: WEOF (0xFFFF) and anything above 255 test false.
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
    uint32_t s = ctx.r3.u32;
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

namespace
{
    // csstrnlwr_256's loop (sub_820822A8, after its first-character test):
    // A-Z lowered in place, every character up to the terminator or the
    // 256th stored back.
    void StringLowercase256(StoreOverlay& memory, uint32_t string)
    {
        uint32_t at = string;
        for (uint32_t left = 256; left != 0; left--)
        {
            // 65 to 90 are A to Z; the small letters are 32 higher
            int32_t character = int8_t(memory.Load8(at));
            if (character >= 65 && character <= 90)
                character += 32;
            // Written back even when nothing changed, as the original does
            memory.Store8(at, uint8_t(character));
            at++;
            if (memory.Load8(at) == 0)
                break;
        }
    }
}

// Turns A to Z into a to z in a text, in place, for 256 characters at most.
//   In:  r3 the text; r4 is only left on the caller's stack
//   Out: r3 unchanged
// (name unconfirmed)
H3_REPLACE_STORES(820822A8, csstrnlwr_256, {
    uint32_t string = ctx.r3.u32;
    StoreOverlay memory(stores);
    uint8_t c = memory.Load8(string);
    // The original leaves r4 in its caller's part of the stack, so we do too
    memory.Store32(ctx.r1.u32 + 28, ctx.r4.u32);
    // An empty text: done
    if (c == 0)
        return string;
    // Only for the replay check: also compare the text with what the original leaves there
    if (run == Run::Check && string >= 0x10000)
        stores.Watch(string, 256);
    StringLowercase256(memory, string);
    return string;
})

namespace
{
    // towlower (sub_8258EE38) of a narrow character as the callers pass it: sign-extended, then the low 16 bits (bytes
    // >= 0x80 become 0xFF80..).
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
    constexpr uint32_t kExtensionDot = 0x82000AF0;  // 2.910383e-11
    constexpr uint32_t kMapsDirectoryPrefix = 0x8319A3E0;  // where the text with the folder of the levels is
}

// Compares two texts without caring about capital letters.
//   In:  r3 and r4 the texts
//   Out: r3 = -1 when the first comes earlier, 0 when they are the same, 1 when it comes later
// (name unconfirmed)
H3_REPLACE_INT(8219A540, csstricmp, {
    uint32_t a = ctx.r3.u32, b = ctx.r4.u32;
    // Take the first character of each, as a small letter
    uint32_t x = LowerNarrow(Load8(a)), y = LowerNarrow(Load8(b));
    for (uint32_t i = 0; x != 0; i++)
    {
        if (i > kMaxLength)
            return std::nullopt;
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
H3_REPLACE_STORES(82081F88, path_is_absolute_outside_maps, {
    uint32_t path = ctx.r3.u32;
    // Look for ":\"
    std::optional<uint32_t> drive = StringFind(path, kDriveSeparator);
    if (!drive)
        return std::nullopt;
    // No drive in it: a normal path inside the game
    if (*drive == 0)
        return 0;
    // Look for "d:\maps\"
    std::optional<uint32_t> maps = StringFind(path, kMapsDirectory);
    if (!maps)
        return std::nullopt;
    // The original sets this pointer to that text along the way
    if (run == Run::Check)
        stores.Watch(kMapsDirectoryPrefix, 4);
    stores.Store32(kMapsDirectoryPrefix, kMapsDirectory);
    return *maps == 0 ? 1u : 0u;
})

// Copies a file name without its extension, in small letters.
//   In:  r3 the name; r4 where to; 256 characters at most
//   Out: r3 = r4
// (name unconfirmed)
H3_REPLACE_STORES(821F5C40, string_copy_base_name_lowercase, {
    uint32_t source = ctx.r3.u32, dest = ctx.r4.u32;
    // How many characters come before the first dot
    std::optional<uint32_t> length = StringSpanExcluding(source, kExtensionDot);
    if (!length)
        return std::nullopt;
    // Plus one for the 0 at the end, and 256 at most
    uint32_t size = *length + 1 < 256 ? *length + 1 : 256;
    if (run == Run::Check && dest >= 0x10000)
        stores.Watch(dest, size);
    StoreOverlay memory(stores);
    // Copy that much, and make sure it ends with a 0 (what was copied last is the dot)
    StringCopy(memory, dest, source, size);
    memory.Store8(dest + size - 1, 0);
    // Not empty: turn it into small letters
    if (memory.Load8(dest) != 0)
        StringLowercase256(memory, dest);
    return dest;
})
