// Unicode string list ('unic') lookups, decompiled (docs/ROADMAP.md 6.3
// milestone A; replace.h for the mechanism). The strings live in the
// game's per-language string tables (game state, guest memory) as UTF-8;
// the tag gives each language's range of entries.

#ifdef H3_HAVE_TAG_LAYOUTS

#include "objects/object_reads.h"
#include "replace.h"

#include <vector>

namespace
{
    namespace objects = h3::native::objects;

    // Globals the original reads (lis -32139 = 0x82750000, - 18528;
    // lis -32131 = 0x827D0000, - 2556).
    constexpr uint32_t kCurrentLanguage = 0x8274B7A0;   // s32
    constexpr uint32_t kLanguageTables = 0x827CF604;    // guest address of 68-byte entries per language
    constexpr uint32_t kLanguageTableStrings = 444;     // the string table within an entry
    constexpr uint32_t kStringTableLoaded = 64;         // nonzero once loaded (probably)
    constexpr uint32_t kEmptyString = 0x820009C0;       // lis -32256 = 0x82000000, + 2496: ""
    constexpr uint32_t kMaxCharacters = 1024;           // the wide buffers' size

    // sub_821BFDB0: the string with this id among entries [first, first +
    // count) of a string table (+0 8-byte entries {id, offset}, +4 the
    // string data, +8 the entry count; entries outside it are skipped):
    // its guest address, or the empty string.
    uint32_t StringTableFind(uint32_t table, uint32_t id, int32_t first, int32_t count)
    {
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

    // sub_821AB440 (r6 = 0): UTF-8 to UTF-16 into a kMaxCharacters buffer,
    // as the original decodes: an invalid lead byte or continuation skips
    // one byte and stores nothing, characters keep the low 16 bits, and the
    // buffer is terminated (at its last element when full). Returns the
    // buffer's elements up to and including that terminator.
    std::vector<uint16_t> DecodeUtf8(uint32_t text)
    {
        std::vector<uint16_t> out;
        uint32_t i = 0;
        uint32_t value = 0;
        while (objects::Load8(text + i) != 0)
        {
            uint32_t lead = objects::Load8(text + i);
            bool valid = true;
            uint32_t length = 1;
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
            if (valid)
                for (uint32_t k = 1; k < length && valid; k++)
                {
                    uint32_t next = objects::Load8(text + i + k);
                    value = (value << 6) | (next & 0x3F);
                    valid = (next & 0xC0) == 0x80;
                }
            i += valid ? length : 1;
            if (valid && out.size() < kMaxCharacters)
                out.push_back(uint16_t(value));
        }
        if (out.size() < kMaxCharacters)
            out.push_back(0);
        else
            out.back() = 0;
        return out;
    }
}

// unicode_string_list_get_string(r3 'unic' datum, r4 string id, r5
// language, r6 wide buffer of kMaxCharacters) -> bool: false (no stores)
// for NONE, a language other than the current one, or an unloaded string
// table; else the string (the language's entry range: s16 tag +32 + 4 *
// language first, +34 count; the empty string if missing) converted to
// UTF-16 into the buffer (sub_821BFEB8: copied up to the first zero,
// then the last element zeroed) (name unconfirmed).
H3_REPLACE_STORES(821BFA90, unicode_string_list_get_string, {
    uint32_t datum = ctx.r3.u32, id = ctx.r4.u32, language = ctx.r5.u32, out = ctx.r6.u32;
    if (datum == objects::kNone || int32_t(language) != int32_t(objects::Load32(kCurrentLanguage)))
        return 0u;
    uint32_t table = objects::Load32(kLanguageTables) + language * 68 + kLanguageTableStrings;
    uint32_t tag = objects::RawTagAddress(datum);
    if (objects::Load32(table + kStringTableLoaded) == 0)
        return 0u;
    int32_t first = objects::LoadS16(tag + 32 + language * 4);
    int32_t count = objects::LoadS16(tag + 34 + language * 4);
    uint32_t text = StringTableFind(table, id, first, count);
    if (text == 0)
        return 0u;
    std::vector<uint16_t> wide = DecodeUtf8(text);
    if (run == h3::native::Run::Check)
        stores.Watch(out, kMaxCharacters * 2);
    for (uint32_t k = 0; k < kMaxCharacters; k++)
    {
        stores.Store16(out + k * 2, wide[k]);
        if (wide[k] == 0)
            break;
    }
    stores.Store16(out + (kMaxCharacters - 1) * 2, 0);
    return 1u;
})

#endif
