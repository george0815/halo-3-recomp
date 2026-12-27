// Remembers which bytes of the game's memory one of our functions has changed, and to what.
//
// Our versions note what they want to store and only write it at the end (GuestStores in replace.h). When they need
// one of those values again before that, they ask here. store_overlay.h uses it.
//
// This is asked very often, for every single read of some functions, so it has to be fast. It keeps whole words of
// 4 bytes together, with a mark for each byte that was stored. The words are in a table in which the address tells
// where to look first (a "hash table"). The first few have their place inside the object itself, so that most calls
// need no memory from the system.

#pragma once

#include <cstdint>
#include <memory>

namespace h3::native::cseries
{
    class NotedBytes
    {
    public:
        // One word: where it is, and which of its bytes were stored. In "value" and "mask" the byte at the lowest
        // address is the highest one, as on the console. A byte that was stored has FF in the mask
        struct Word
        {
            uint32_t key;  // the address with 1 added, so that 0 can mean "free"
            uint32_t mask;
            uint32_t value;
        };

        NotedBytes() = default;
        // It is never copied: the table can be inside
        NotedBytes(const NotedBytes&) = delete;
        NotedBytes& operator=(const NotedBytes&) = delete;

        bool Empty() const { return m_count == 0; }

        // The word at this address (which has to be a multiple of 4), or nothing if none of its bytes was stored
        const Word* Find(uint32_t address) const
        {
            if (m_count == 0)
                return nullptr;
            // Look at the place that belongs to the address, and then at the next ones until one is free. The table is
            // never full, so there always is a free one
            for (uint32_t i = First(address);; i = (i + 1) & (m_size - 1))
            {
                const Word& word = m_words[i];
                if (word.key == address + 1)
                    return &word;
                if (word.key == 0)
                    return nullptr;
            }
        }

        // Notes the bytes of a word that are marked in the mask
        void Note(uint32_t address, uint32_t value, uint32_t mask)
        {
            // Keep a quarter of the table free: the fuller it is, the longer one has to look
            if ((m_count + 1) * 4 > m_size * 3)
                Grow();
            Word& word = Place(address);
            if (word.key == 0)
            {
                word = { address + 1, 0, 0 };
                m_count++;
            }
            word.value = (word.value & ~mask) | (value & mask);
            word.mask |= mask;
        }

        // Notes 1, 2 or 4 bytes at any address. They can lie across two words
        void NoteNumber(uint32_t address, uint32_t value, uint32_t size)
        {
            const uint32_t offset = address & 3, word = address & ~3u;
            // Put the number at the upper end of 64 bits and move it to where it begins: the upper half is the first
            // word, and the lower half what goes over into the next
            const uint64_t ones = size == 4 ? 0xFFFFFFFFull : (1ull << (8 * size)) - 1;
            const uint32_t shift = 64 - 8 * size - 8 * offset;
            const uint64_t bits = (value & ones) << shift, mask = ones << shift;
            Note(word, uint32_t(bits >> 32), uint32_t(mask >> 32));
            if (uint32_t(mask) != 0)
                Note(word + 4, uint32_t(bits), uint32_t(mask));
        }

        // Whether any of these bytes (at most 4) was stored
        bool Any(uint32_t address, uint32_t size) const
        {
            if (m_count == 0)
                return false;
            for (uint32_t i = 0; i < size; i++)
                if (uint8_t byte; Get(address + i, byte))
                    return true;
            return false;
        }

        // Gives one byte, if it was stored
        bool Get(uint32_t address, uint8_t& byte) const
        {
            const Word* word = Find(address & ~3u);
            const uint32_t shift = 24 - 8 * (address & 3);
            if (!word || (word->mask >> shift & 0xFF) == 0)
                return false;
            byte = uint8_t(word->value >> shift);
            return true;
        }

        // Calls "use" with each word, in no certain order
        template <typename Use>
        void ForEach(Use&& use) const
        {
            for (uint32_t i = 0; i < m_size; i++)
                if (m_words[i].key != 0)
                    use(m_words[i].key - 1, m_words[i]);
        }

    private:
        static constexpr uint32_t kInside = 16;  // so many places are in the object itself; always a power of two

        // Where to look first. Multiplying mixes the bits of the address, so that neighbors don't crowd together
        uint32_t First(uint32_t address) const { return (address >> 2) * 0x9E3779B1u >> 7 & (m_size - 1); }

        // The word's place: where it is already, or else a free one
        Word& Place(uint32_t address)
        {
            uint32_t i = First(address);
            while (m_words[i].key != 0 && m_words[i].key != address + 1)
                i = (i + 1) & (m_size - 1);
            return m_words[i];
        }

        // Makes the table four times as large. Each word gets a new place, because that depends on the size
        void Grow()
        {
            std::unique_ptr<Word[]> old = std::move(m_more);
            const Word* before = m_words;
            const uint32_t size = m_size;
            m_size *= 4;
            m_more = std::make_unique<Word[]>(m_size);  // all zero: all free
            m_words = m_more.get();
            for (uint32_t i = 0; i < size; i++)
                if (before[i].key != 0)
                    Place(before[i].key - 1) = before[i];
        }

        Word m_inside[kInside] = {};
        std::unique_ptr<Word[]> m_more;  // the table, once it has become too large for that
        Word* m_words = m_inside;
        uint32_t m_size = kInside, m_count = 0;
    };
}
