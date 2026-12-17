// Guest reads that see a replacement's own recorded stores (docs/ROADMAP.md
// 6.2, cseries): H3_REPLACE_STORES bodies record their stores instead of
// writing them, so an original that reads back memory it stored (copies
// between overlapping ranges, in-place vector math with aliased outputs)
// needs its reads to go through what it has stored so far. Every store
// goes to GuestStores as well, in order.

#pragma once

#include "objects/object_reads.h"
#include "replace.h"

#include <cstdint>
#include <cstring>
#include <unordered_map>

namespace h3::native::cseries
{
    class StoreOverlay
    {
    public:
        explicit StoreOverlay(GuestStores& stores) : m_stores(stores) {}

        // Guest memory as the original would read it now (big-endian).
        uint8_t Load8(uint32_t address) const
        {
            auto found = m_bytes.find(address);
            return found != m_bytes.end() ? found->second : objects::Load8(address);
        }
        // A word or halfword none of whose bytes were stored is read whole, as
        // the original reads it: at the top of the address space (a NONE
        // pointer, 0xFFFFFFFF) its bytes run on past 4 GB instead of
        // wrapping to address 0 (record_64_initialize's replay calls).
        uint16_t Load16(uint32_t address) const
        {
            if (m_bytes.empty() || (!m_bytes.count(address) && !m_bytes.count(address + 1)))
                return objects::Load16(address);
            return uint16_t(Load8(address) << 8 | Load8(address + 1));
        }
        uint32_t Load32(uint32_t address) const
        {
            if (m_bytes.empty() ||
                (!m_bytes.count(address) && !m_bytes.count(address + 1) && !m_bytes.count(address + 2) && !m_bytes.count(address + 3)))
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

        // Records a store (GuestStores) and makes later loads see it.
        void Store8(uint32_t address, uint8_t value)
        {
            m_stores.Store8(address, value);
            m_bytes[address] = value;
        }
        void Store16(uint32_t address, uint16_t value)
        {
            m_stores.Store16(address, value);
            Bytes(address, value, 2);
        }
        void Store32(uint32_t address, uint32_t value)
        {
            m_stores.Store32(address, value);
            Bytes(address, value, 4);
        }
        void StoreFloat(uint32_t address, float value)
        {
            uint32_t bits;
            std::memcpy(&bits, &value, sizeof(bits));
            Store32(address, bits);
        }

    private:
        void Bytes(uint32_t address, uint32_t value, uint32_t size)
        {
            for (uint32_t i = 0; i < size; i++)
                m_bytes[address + i] = uint8_t(value >> (8 * (size - 1 - i)));
        }

        GuestStores& m_stores;
        std::unordered_map<uint32_t, uint8_t> m_bytes;
    };
}
