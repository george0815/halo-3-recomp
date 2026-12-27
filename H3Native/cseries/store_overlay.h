// Reading back what we have just stored.
//
// Our versions don't write into the game's memory at once: they note what they want to change (GuestStores in
// replace.h), so that it can be compared with what the original does. But sometimes a function reads something
// again that it has just changed. Then it needs the new value. A StoreOverlay lies over the memory like a sheet of
// glass that one can write on: it shows what we have noted, and the memory where there is nothing. Everything that
// is stored through it also goes to GuestStores, in order.

#pragma once

#include "cseries/noted_bytes.h"
#include "objects/object_reads.h"
#include "replace.h"

#include <cstdint>
#include <cstring>

namespace h3::native::cseries
{
    class StoreOverlay
    {
    public:
        explicit StoreOverlay(GuestStores& stores) : m_stores(stores) {}

        // Read as the original would now: what we have stored, or else the game's memory
        uint8_t Load8(uint32_t address) const
        {
            uint8_t byte;
            return m_bytes.Get(address, byte) ? byte : objects::Load8(address);
        }
        // When nothing in it was stored, read it in one go, as the original does. That matters at the very end of the
        // memory (for the address NONE, 0xFFFFFFFF)
        uint16_t Load16(uint32_t address) const
        {
            // Did we store one of these bytes ourselves? If not, take it from the game's memory
            if (!m_bytes.Any(address, 2))
                return objects::Load16(address);
            return uint16_t(Load8(address) << 8 | Load8(address + 1));
        }
        uint32_t Load32(uint32_t address) const
        {
            // The usual case, a whole word: one look is enough
            if ((address & 3) == 0)
            {
                const NotedBytes::Word* word = m_bytes.Find(address);
                if (!word)
                    return objects::Load32(address);
                // Take the bytes that we have not stored from the game's memory
                return word->mask == 0xFFFFFFFF ? word->value : (objects::Load32(address) & ~word->mask) | word->value;
            }
            // The same for four bytes that lie across two words
            if (!m_bytes.Any(address, 4))
                return objects::Load32(address);
            return uint32_t(Load16(address)) << 16 | Load16(address + 2);
        }
        float LoadFloat(uint32_t address) const
        {
            uint32_t bits = Load32(address);
            float value;
            std::memcpy(&value, &bits, sizeof(value));
            return value;
        }

        // Note a store, so that later reads see it. Each of these writes it down two times: in the list of stores, and
        // byte by byte for our own reads
        void Store8(uint32_t address, uint8_t value)
        {
            m_stores.Store8(address, value);
            m_bytes.NoteNumber(address, value, 1);
        }
        void Store16(uint32_t address, uint16_t value)
        {
            m_stores.Store16(address, value);
            m_bytes.NoteNumber(address, value, 2);
        }
        void Store32(uint32_t address, uint32_t value)
        {
            m_stores.Store32(address, value);
            m_bytes.NoteNumber(address, value, 4);
        }
        void StoreFloat(uint32_t address, float value)
        {
            uint32_t bits;
            std::memcpy(&bits, &value, sizeof(bits));
            Store32(address, bits);
        }

    private:
        GuestStores& m_stores;
        NotedBytes m_bytes;
    };
}
