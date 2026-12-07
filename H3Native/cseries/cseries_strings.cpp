// String helpers: the game's cseries copies (csstrncpy, ustrncpy, csstrstr,
// ustrlen) and the CRT's narrow / wide string functions it links
// (docs/ROADMAP.md 6.2: cseries strings, CRT pieces), decompiled as
// H3_REPLACE_INT / H3_REPLACE_STORES (replace.h). Strings are read in
// guest memory; copies record their stores through a StoreOverlay, so
// overlapping source and destination behave as the originals' byte order
// makes them. Loops are capped (kMaxLength): past it the original runs.
// CRT names are the standard functions the code implements; the cseries
// names are guesses from Halo's cseries ("name unconfirmed").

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

    // lis -32142 = 0x82720000 + 4640: the CRT locale pointer; its +200 is
    // the ctype table (u16 per character).
    constexpr uint32_t kLocale = 0x82721220;

    // csstrncpy's body (sub_82082070): strncpy through memory.
    void StringCopy(StoreOverlay& memory, uint32_t dest, uint32_t source, uint32_t size)
    {
        uint32_t i = 0;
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
        for (; i < size; i++)
            memory.Store8(dest + i, 0);
    }

    // csstrstr's body (sub_82081FF0): strstr; nullopt past kMaxLength.
    std::optional<uint32_t> StringFind(uint32_t string, uint32_t sub)
    {
        if (Load8(sub) == 0)
            return string;
        for (uint32_t at = string, n = 0; Load8(at) != 0; at++, n++)
        {
            if (n > kMaxLength)
                return std::nullopt;
            uint32_t i = 0;
            for (;; i++)
            {
                if (i > kMaxLength)
                    return std::nullopt;
                uint8_t s = Load8(sub + i);
                if (s == 0 || Load8(at + i) != s)
                    break;
                if (Load8(at + i + 1) == 0)
                {
                    i++;
                    break;
                }
            }
            if (Load8(sub + i) == 0)
                return at;
        }
        return 0u;
    }

    // strcspn's body (sub_82590998); nullopt past kMaxLength.
    std::optional<uint32_t> StringSpanExcluding(uint32_t string, uint32_t set)
    {
        bool in[256] = {};
        in[0] = true;
        for (uint32_t n = 0; Load8(set + n) != 0; n++)
        {
            if (n > kMaxLength)
                return std::nullopt;
            in[Load8(set + n)] = true;
        }
        uint32_t i = 0;
        for (; !in[Load8(string + i)]; i++)
            if (i > kMaxLength)
                return std::nullopt;
        return i;
    }
}

// csstrncpy(r3 dest, r4 source, r5 size) -> r3: strncpy: copies up to size
// characters, stopping after the terminator, then zero-fills to size
// (name unconfirmed).
H3_REPLACE_STORES(82082070, csstrncpy, {
    uint32_t dest = ctx.r3.u32, source = ctx.r4.u32, size = ctx.r5.u32;
    if (size > kMaxLength)
        return std::nullopt;
    if (run == Run::Check && dest >= 0x10000 && size != 0)
        stores.Watch(dest, size);
    StoreOverlay memory(stores);
    StringCopy(memory, dest, source, size);
    return dest;
})

// ustrncpy(r3 dest, r4 source, r5 count) -> r3: copies up to count wide
// characters, stopping after the terminator, then stores a terminator at
// dest[count - 1] (dest[-1] for count 0, as the original) (name
// unconfirmed).
H3_REPLACE_STORES(8208A3C0, ustrncpy, {
    uint32_t dest = ctx.r3.u32, source = ctx.r4.u32, count = ctx.r5.u32;
    int32_t last = int32_t(count) - 1;
    if (last >= int32_t(kMaxLength))
        return std::nullopt;
    if (run == Run::Check && dest >= 0x10000 && last >= 0)
        stores.Watch(dest, uint32_t(last + 1) * 2);
    StoreOverlay memory(stores);
    for (int32_t i = 0; i <= last; i++)
    {
        uint16_t c = memory.Load16(source + uint32_t(i) * 2);
        memory.Store16(dest + uint32_t(i) * 2, c);
        if (c == 0)
            break;
    }
    memory.Store16(dest + ((count << 1) & 0xFFFFFFFEu) - 2, 0);
    return dest;
})

// csstrstr(r3 string, r4 substring) -> the first occurrence of r4 in r3,
// r3 for an empty r4, 0 for none (strstr) (name unconfirmed).
H3_REPLACE_INT(82081FF0, csstrstr, {
    return StringFind(ctx.r3.u32, ctx.r4.u32);
})

// ustrlen(r3 string) -> its length in wide characters (name unconfirmed).
H3_REPLACE_INT(8208A410, ustrlen, {
    uint32_t string = ctx.r3.u32, at = string;
    for (uint32_t n = 0; Load16(at) != 0; n++, at += 2)
        if (n > kMaxLength)
            return std::nullopt;
    at += 2;
    return uint32_t((int32_t(at - string) >> 1) - 1);
})

// towlower(r3) (C locale): 'A'..'Z' -> 'a'..'z' on the low 16 bits; 0xFFFF
// (WEOF) returns r3 as it came.
H3_REPLACE_INT(8258EE38, towlower, {
    uint32_t c = ctx.r3.u32 & 0xFFFF;
    if (c == 0xFFFF)
        return ctx.r3.u32;
    if (c >= 65 && c <= 90)
        c += 32;
    return c & 0xFFFF;
})

// isleadbyte(r3): the CRT ctype table's 0x8000 bit (_LEADBYTE) for the
// low byte of r3.
H3_REPLACE_INT(8258F820, isleadbyte, {
    uint32_t table = Load32(Load32(kLocale) + 200);
    return uint32_t(Load16(table + (ctx.r3.u32 << 1 & 0x1FE))) & 0xFFFF8000u;
})

// strncmp(r3, r4, r5) -> the byte difference at the first mismatch, the
// terminator or the r5th character; 0 for r5 <= 0.
H3_REPLACE_INT(8258F280, strncmp, {
    uint32_t a = ctx.r3.u32, b = ctx.r4.u32, counter = ctx.r5.u32;
    if (ctx.r5.s32 <= 0)
        return 0;
    for (uint32_t i = 0;; i++)
    {
        if (i > kMaxLength)
            return std::nullopt;
        uint8_t x = Load8(a + i), y = Load8(b + i);
        uint32_t difference = uint32_t(int32_t(x) - int32_t(y));
        if (--counter == 0 || x == 0 || difference != 0)
            return difference;
    }
})

// wcscmp(r3, r4) -> -1, 0 or 1.
H3_REPLACE_INT(8258F528, wcscmp, {
    uint32_t a = ctx.r3.u32, b = ctx.r4.u32;
    for (uint32_t i = 0;; i++, a += 2, b += 2)
    {
        if (i > kMaxLength)
            return std::nullopt;
        uint16_t x = Load16(a), y = Load16(b);
        int32_t difference = int32_t(x) - int32_t(y);
        if (difference != 0)
            return difference < 0 ? 0xFFFFFFFFu : 1u;
        if (y == 0)
            return 0;
    }
})

// wcschr(r3, r4) -> the first r4 (low 16 bits) in r3, the terminator for
// 0, or 0.
H3_REPLACE_INT(8258F570, wcschr, {
    uint32_t at = ctx.r3.u32;
    uint16_t c = uint16_t(ctx.r4.u32);
    for (uint32_t n = 0; Load16(at) != 0 && Load16(at) != c; n++, at += 2)
        if (n > kMaxLength)
            return std::nullopt;
    return Load16(at) == c ? at : 0;
})

// wcsncmp(r3, r4, r5) -> the wide character difference where they part,
// at the terminator or at the r5th character; 0 for r5 = 0.
H3_REPLACE_INT(8258F5B0, wcsncmp, {
    uint32_t a = ctx.r3.u32, b = ctx.r4.u32, left = ctx.r5.u32;
    if (left == 0)
        return 0;
    left--;
    for (uint32_t n = 0; left != 0; n++)
    {
        if (n > kMaxLength)
            return std::nullopt;
        uint16_t x = Load16(a);
        if (x == 0 || x != Load16(b))
            break;
        left--;
        a += 2;
        b += 2;
    }
    return uint32_t(int32_t(Load16(a)) - int32_t(Load16(b)));
})

// strrchr(r3, r4) -> the last r4 in r3 (compared as a whole int), the
// terminator for 0, or 0.
H3_REPLACE_INT(825901D0, strrchr, {
    uint32_t at = ctx.r3.u32;
    int32_t c = ctx.r4.s32;
    if (c == 0)
    {
        for (uint32_t n = 0; Load8(at) != 0; n++, at++)
            if (n > kMaxLength)
                return std::nullopt;
        return at;
    }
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

// strcspn(r3, r4) -> the length of r3's leading run of characters not in
// r4 (the terminator always ends it).
H3_REPLACE_INT(82590998, strcspn, {
    return StringSpanExcluding(ctx.r3.u32, ctx.r4.u32);
})

// wchar_string_copy_1024(r3 dest, r4 source) -> r3: copies wide
// characters through the terminator, at most 1024, then stores 0 at
// dest[1023] (a wchar_t[1024] buffer: batch 8's unicode_string_list_get_
// string emulates it) (name unconfirmed).
H3_REPLACE_STORES(821BFEB8, wchar_string_copy_1024, {
    uint32_t dest = ctx.r3.u32, source = ctx.r4.u32;
    if (run == Run::Check && dest >= 0x10000)
        stores.Watch(dest, 2048);
    StoreOverlay memory(stores);
    for (uint32_t i = 0; i < 1024; i++)
    {
        uint16_t c = memory.Load16(source + i * 2);
        memory.Store16(dest + i * 2, c);
        if (c == 0)
            break;
    }
    memory.Store16(dest + 2046, 0);
    return dest;
})

// ---------------------------------------------------------------------------
// Batch 15: a bounded wide-string length and the CRT's wide ctype tests.

namespace
{
    // lis -32142 + 6776: the CRT's pointer to its wide ctype table (u16 per
    // character, 256 entries; _UPPER 1, _LOWER 2, _DIGIT 4, _SPACE 8, ...,
    // _ALPHA 0x103).
    constexpr uint32_t kWideCtypeTable = 0x82721A78;

    // iswctype for the first 256 characters: WEOF (0xFFFF) and anything
    // above 255 test false.
    uint32_t WideCtype(uint32_t c, uint32_t mask)
    {
        c &= 0xFFFF;
        if (c == 0xFFFF || c >= 256)
            return 0;
        return Load16(Load32(kWideCtypeTable) + c * 2) & (mask & 0xFFFF);
    }
}

// ustrnlen_256(r3 string) -> the number of u16 characters before the
// terminator, at most 256 (the original reads 4 per iteration) (name
// unconfirmed).
H3_REPLACE_INT(821981E8, ustrnlen_256, {
    uint32_t s = ctx.r3.u32;
    for (uint32_t n = 0; n < 256; n++)
        if (Load16(s + n * 2) == 0)
            return n;
    return 256;
})

// iswctype(r3 c, r4 mask) -> the ctype bits of c in mask (CRT; c >= 256
// gives 0 here).
H3_REPLACE_INT(82594110, iswctype, {
    return WideCtype(ctx.r3.u32, ctx.r4.u32);
})

// iswspace(r3 c) -> iswctype(c, _SPACE) (CRT).
H3_REPLACE_INT(8258F850, iswspace, {
    return WideCtype(ctx.r3.u32, 8);
})

// iswalpha(r3 c) -> iswctype(c, _ALPHA) (CRT).
H3_REPLACE_INT(8258F840, iswalpha, {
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
            int32_t character = int8_t(memory.Load8(at));
            if (character >= 65 && character <= 90)
                character += 32;
            memory.Store8(at, uint8_t(character));
            at++;
            if (memory.Load8(at) == 0)
                break;
        }
    }
}

// csstrnlwr_256(r3 string) -> r3: lowercases A-Z in place, at most 256
// characters; every character up to the terminator (or the limit) is
// stored back, changed or not. The original also stores r4 at its
// caller's r1 + 28 (recorded) (name unconfirmed).
H3_REPLACE_STORES(820822A8, csstrnlwr_256, {
    uint32_t string = ctx.r3.u32;
    StoreOverlay memory(stores);
    uint8_t c = memory.Load8(string);
    memory.Store32(ctx.r1.u32 + 28, ctx.r4.u32);
    if (c == 0)
        return string;
    if (run == Run::Check && string >= 0x10000)
        stores.Watch(string, 256);
    StringLowercase256(memory, string);
    return string;
})

// ---------------------------------------------------------------------------
// Batch 17: a case-insensitive compare and two path helpers built on the
// functions above.

namespace
{
    // towlower (sub_8258EE38) of a narrow character as the callers pass it:
    // sign-extended, then the low 16 bits (bytes >= 0x80 become 0xFF80..).
    uint32_t LowerNarrow(uint8_t c)
    {
        uint32_t wide = uint32_t(int32_t(int8_t(c))) & 0xFFFF;
        if (wide >= 65 && wide <= 90)
            wide += 32;
        return wide;
    }

    // lis -32256 + 2788 / + 3608 / + 2800: ":\", "d:\maps\", ".".
    constexpr uint32_t kDriveSeparator = 0x82000AE4;
    constexpr uint32_t kMapsDirectory = 0x82000E18;
    constexpr uint32_t kExtensionDot = 0x82000AF0;
    // lis -31974 - 23584: the maps directory prefix pointer.
    constexpr uint32_t kMapsDirectoryPrefix = 0x8319A3E0;
}

// csstricmp(r3, r4) -> 0 when equal ignoring A-Z case, else 1 / -1 by the
// first differing lowered character (signed); a shorter r3 gives -1, a
// shorter r4 1 (name unconfirmed).
H3_REPLACE_INT(8219A540, csstricmp, {
    uint32_t a = ctx.r3.u32, b = ctx.r4.u32;
    uint32_t x = LowerNarrow(Load8(a)), y = LowerNarrow(Load8(b));
    for (uint32_t i = 0; x != 0; i++)
    {
        if (i > kMaxLength)
            return std::nullopt;
        if (y == 0)
            return 1;
        if (x != y)
            return int32_t(x) > int32_t(y) ? 1u : 0xFFFFFFFFu;
        x = LowerNarrow(Load8(a + i + 1));
        y = LowerNarrow(Load8(b + i + 1));
    }
    return y == 0 ? 0u : 0xFFFFFFFFu;
})

// path_is_absolute_outside_maps(r3 path) -> whether the path contains
// ":\" but not "d:\maps\"; when it contains ":\", the prefix pointer
// 0x8319A3E0 is set to "d:\maps\" first (name unconfirmed).
H3_REPLACE_STORES(82081F88, path_is_absolute_outside_maps, {
    uint32_t path = ctx.r3.u32;
    std::optional<uint32_t> drive = StringFind(path, kDriveSeparator);
    if (!drive)
        return std::nullopt;
    if (*drive == 0)
        return 0;
    std::optional<uint32_t> maps = StringFind(path, kMapsDirectory);
    if (!maps)
        return std::nullopt;
    if (run == Run::Check)
        stores.Watch(kMapsDirectoryPrefix, 4);
    stores.Store32(kMapsDirectoryPrefix, kMapsDirectory);
    return *maps == 0 ? 1u : 0u;  // beq taken (not found) with r11 = 1
})

// string_copy_base_name_lowercase(r3 source, r4 dest) -> r4: copies the
// source up to its first '.' (at most 255 characters) into dest
// (csstrncpy, then a terminator), then lowercases it (csstrnlwr_256)
// (name unconfirmed).
H3_REPLACE_STORES(821F5C40, string_copy_base_name_lowercase, {
    uint32_t source = ctx.r3.u32, dest = ctx.r4.u32;
    std::optional<uint32_t> length = StringSpanExcluding(source, kExtensionDot);
    if (!length)
        return std::nullopt;
    uint32_t size = *length + 1 < 256 ? *length + 1 : 256;
    if (run == Run::Check && dest >= 0x10000)
        stores.Watch(dest, size);
    StoreOverlay memory(stores);
    StringCopy(memory, dest, source, size);
    memory.Store8(dest + size - 1, 0);
    if (memory.Load8(dest) != 0)
        StringLowercase256(memory, dest);
    return dest;
})
