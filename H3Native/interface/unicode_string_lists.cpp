// Texts of the menus and the display, in the player's language.
//
// The game has one large table with all texts of a language. A list of texts (a tag) only says which of them are its own.
// Texts are stored as UTF-8 (a letter has 1 to 4 bytes); the game works with 16 bits for each letter.
// H3Native/README.md explains how to read these functions; names are guesses.

#ifdef H3_HAVE_TAG_LAYOUTS

#include "objects/object_reads.h"
#include "replace.h"

#include <vector>

namespace
{
    namespace objects = h3::native::objects;

    constexpr uint32_t kCurrentLanguage = 0x8274B7A0;   // s32
    constexpr uint32_t kLanguageTables = 0x827CF604;    // guest address of 68-byte entries per language
    constexpr uint32_t kLanguageTableStrings = 444;     // the string table within an entry
    constexpr uint32_t kStringTableLoaded = 64;         // nonzero once loaded (probably)
    constexpr uint32_t kEmptyString = 0x820009C0;  // an empty text
    constexpr uint32_t kMaxCharacters = 1024;           // the wide buffers' size

    // sub_821BFDB0: the string with this id among entries [first, first + count) of a string table (+0 8-byte entries
    // {id, offset}, +4 the string data, +8 the entry count; entries outside it are skipped): its guest address, or
    // the empty string.
    uint32_t StringTableFind(uint32_t table, uint32_t id, int32_t first, int32_t count)
    {
        // Look at each one that belongs to the list
        int32_t end = first + count;
        for (int32_t i = first; i < end; i++)
        {
            if (i < 0 || i >= int32_t(objects::Load32(table + 8)))
                continue;
            uint32_t entry = objects::Load32(table) + uint32_t(i) * 8;
            if (objects::Load32(entry) == id)
                return objects::Load32(entry + 4) + objects::Load32(table + 4);
        }
        return kEmptyString;
    }

    // sub_821AB440 (r6 = 0): UTF-8 to UTF-16 into a kMaxCharacters buffer, as the original decodes: an invalid lead
    // byte or continuation skips one byte and stores nothing, characters keep the low 16 bits, and the buffer is
    // terminated (at its last element when full). Returns the buffer's elements up to and including that terminator.
    std::vector<uint16_t> DecodeUtf8(uint32_t text)
    {
        std::vector<uint16_t> out;
        uint32_t i = 0;
        uint32_t value = 0;
        while (objects::Load8(text + i) != 0)
        {
            // The first byte says how many there are: 0xxxxxxx one, 110xxxxx two, 1110xxxx three, 11110xxx four
            uint32_t lead = objects::Load8(text + i);
            bool valid = true;
            uint32_t length = 1;
            // The other bits of the first byte are the highest ones of the letter
            if ((lead & 0x80) == 0)
                value = lead;
            else if ((lead & 0xE0) == 0xC0)
                value = lead & 0x1F, length = 2;
            else if ((lead & 0xF0) == 0xE0)
                value = lead & 0x0F, length = 3;
            else if ((lead & 0xF8) == 0xF0)
                value = lead & 0x07, length = 4;
            // Anything else can't begin a letter
            else
                valid = false;
            if (valid)
                for (uint32_t k = 1; k < length && valid; k++)
                {
                    // Each further byte is 10xxxxxx and gives 6 more bits
                    uint32_t next = objects::Load8(text + i + k);
                    value = (value << 6) | (next & 0x3F);
                    valid = (next & 0xC0) == 0x80;
                }
            // Broken: leave this byte out
            i += valid ? length : 1;
            if (valid && out.size() < kMaxCharacters)
                out.push_back(uint16_t(value));
        }
        // A 0 marks the end
        if (out.size() < kMaxCharacters)
            out.push_back(0);
        else
            out.back() = 0;
        return out;
    }
}

// Gives a text by its name.
//   In:  r3 list; r4 name (a number that stands for it); r5 language; r6 where to put it (1024 letters)
//   Out: r3 = 1, or 0 when there is none
// (name unconfirmed)
H3_REPLACE_STORES(821BFA90, unicode_string_list_get_string, {
    uint32_t datum = ctx.r3.u32, id = ctx.r4.u32, language = ctx.r5.u32, out = ctx.r6.u32;
    // Only the current language is loaded
    if (datum == objects::kNone || int32_t(language) != int32_t(objects::Load32(kCurrentLanguage)))
        return 0u;
    uint32_t table = objects::Load32(kLanguageTables) + language * 68 + kLanguageTableStrings;
    uint32_t tag = objects::RawTagAddress(datum);
    if (objects::Load32(table + kStringTableLoaded) == 0)
        return 0u;
    // Which part of the table belongs to this list?
    int32_t first = objects::LoadS16(tag + 32 + language * 4);
    int32_t count = objects::LoadS16(tag + 34 + language * 4);
    // Find the text with this name in that part
    uint32_t text = StringTableFind(table, id, first, count);
    if (text == 0)
        return 0u;
    std::vector<uint16_t> wide = DecodeUtf8(text);
    if (run == h3::native::Run::Check)
        stores.Watch(out, kMaxCharacters * 2);
    // Copy it with 16 bits per letter, up to and with the 0 at the end
    for (uint32_t k = 0; k < kMaxCharacters; k++)
    {
        stores.Store16(out + k * 2, wide[k]);
        if (wide[k] == 0)
            break;
    }
    // In any case a 0 at the very end
    stores.Store16(out + (kMaxCharacters - 1) * 2, 0);
    return 1u;
})

#endif
