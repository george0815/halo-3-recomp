// What our copies of the definitions are made of (tag_cache.h explains them): lists, names of other definitions,
// plain bytes; and the converter that makes them from the game's.
//
// The structures themselves are in generated/tag_host.h. Tools have made those from the descriptions of the kinds.
//
// A list has the address where the game has it, too. So our code can hand that to one of the game's own functions.

#pragma once

#include "tags/tag_types.h"

#include <cstdint>
#include <cstring>
#include <memory>
#include <type_traits>
#include <vector>

namespace h3::native::tags::host
{
    constexpr uint32_t kNone = 0xFFFFFFFF;  // datum index / group of nothing

    // A list in a definition: so many elements of T
    template <typename T>
    struct Block
    {
        T* elements = nullptr;
        int32_t count = 0;
        uint32_t address = 0;      // guest address of the elements
        int32_t storedCount = 0;   // the cache file's count (count is 0 when the
                                   // elements aren't readable: filled in at runtime)

        // So that one can write: for (auto& element : block)
        T* begin() const { return elements; }
        T* end() const { return elements + count; }
        T& operator[](int32_t i) const { return elements[i]; }
        // Nothing in it
        bool empty() const { return count == 0; }
    };

    // A definition that names another one
    struct TagReference
    {
        uint32_t group = kNone;
        uint32_t datum = kNone;
    };

    // Bytes that belong to a definition, as they are in the file
    struct TagData
    {
        const uint8_t* bytes = nullptr;
        int32_t size = 0;
        uint32_t flags = 0;
        uint32_t address = 0;
    };

    // Something large (a picture, a sound) that is loaded only when it is needed: its number in the file
    struct PageableResource
    {
        uint32_t handle = kNone;
    };

    // Gives out memory in large pieces, and frees all of it at once, when the level is over. Only one thread may use
    // it at a time
    class Arena
    {
    public:
        // So many bytes: from the present piece, or from a new one of 4 MB (or more) when it is full
        void* Allocate(size_t bytes, size_t alignment)
        {
            // Round up to the next place where such a thing may stand
            m_used = (m_used + alignment - 1) & ~(alignment - 1);
            if (m_chunks.empty() || m_used + bytes > m_chunkBytes)
            {
                m_chunkBytes = std::max(kChunkBytes, bytes + alignment);
                m_chunks.push_back(std::make_unique<uint8_t[]>(m_chunkBytes));
                m_used = 0;
            }
            void* p = m_chunks.back().get() + m_used;
            m_used += bytes;
            m_total += bytes;
            return p;
        }
        // Room for so many elements
        template <typename T>
        T* New(size_t count = 1)
        {
            T* p = static_cast<T*>(Allocate(sizeof(T) * count, alignof(T)));
            for (size_t i = 0; i < count; i++)
                new (p + i) T();
            return p;
        }
        // How much it has given out so far
        size_t TotalBytes() const { return m_total; }

    private:
        static constexpr size_t kChunkBytes = 4 << 20;
        std::vector<std::unique_ptr<uint8_t[]>> m_chunks;
        size_t m_chunkBytes = 0, m_used = 0, m_total = 0;
    };

    // Makes our copies: turns the bytes round, and makes real pointers from addresses. "read" gets it the bytes: from
    // the game's memory, or from a file in the tools. Lists that can't be right become empty, and are counted
    class Converter
    {
    public:
        using Reader = const uint8_t* (*)(void* context, uint32_t address, uint32_t bytes);

        // "arena" is where the copies go, "read" where the bytes come from
        Converter(Arena& arena, Reader read, void* context) : m_arena(arena), m_read(read), m_context(context) {}

        // The bytes at an address, or 0 when one can't read there
        const uint8_t* Read(uint32_t address, uint32_t bytes) const { return m_read(m_context, address, bytes); }
        // Where the copies go
        Arena& GetArena() { return m_arena; }
        // How many lists couldn't be copied
        uint32_t Errors() const { return m_errors; }

        template <typename Host, typename Layout>
        void ConvertBlock(const layout::tag_block<Layout>& in, Block<Host>& out);
        // Copies the bytes that belong to a definition
        void ConvertData(const layout::tag_data& in, TagData& out)
        {
            out.size = in.size.get();
            out.flags = in.flags.get();
            out.address = in.address.get();
            if (out.size <= 0)
            {
                out.size = 0;
                // Nothing in it
                return;
            }
            const uint8_t* bytes = Read(out.address, uint32_t(out.size));
            if (!bytes)
            {
                m_errors++;
                out.size = 0;
                return;
            }
            // Copy them, so that we don't need the console's memory any more
            uint8_t* copy = static_cast<uint8_t*>(m_arena.Allocate(size_t(out.size), 16));
            memcpy(copy, bytes, size_t(out.size));
            out.bytes = copy;
        }

    private:
        static constexpr int32_t kMaxElements = 1 << 20;
        Arena& m_arena;
        Reader m_read;
        void* m_context;
        uint32_t m_errors = 0;
    };

    // The other way round: writes our structures back to where they came from in the game's memory. It checks
    // that nothing gets lost on the way: the bytes have to be the same as before
    class Unconverter
    {
    public:
        using Writer = uint8_t* (*)(void* context, uint32_t address, uint32_t bytes);

        // "write" is where the bytes go
        Unconverter(Writer write, void* context) : m_write(write), m_context(context) {}

        // Where to write for an address, or 0 when one can't
        uint8_t* Write(uint32_t address, uint32_t bytes) const { return m_write(m_context, address, bytes); }
        // How many lists couldn't be written
        uint32_t Errors() const { return m_errors; }

        template <typename Host, typename Layout>
        void UnconvertBlock(const Block<Host>& in, layout::tag_block<Layout>& out);
        // Writes such bytes back
        void UnconvertData(const TagData& in, layout::tag_data& out)
        {
            out.size = in.size;
            out.flags = in.flags;
            out.address = in.address;
            if (in.size <= 0)
                return;
            if (uint8_t* bytes = Write(in.address, uint32_t(in.size)))
                memcpy(bytes, in.bytes, size_t(in.size));
            else
                m_errors++;
        }
        // For the generated code, when it finds something wrong
        void NoteError() { m_errors++; }

    private:
        Writer m_write;
        void* m_context;
        uint32_t m_errors = 0;
    };

    // There is one Convert for each structure; tools have made them (generated/tag_convert.cpp)
    template <typename Host, typename Layout>
    void Converter::ConvertBlock(const layout::tag_block<Layout>& in, Block<Host>& out)
    {
        int32_t count = in.count.get();
        out.address = in.address.get();
        out.storedCount = count;
        // A structure without anything in it has no bytes in the file
        if (count == 0 || std::is_empty_v<Layout>)
            return;
        // Read all at once, if the number makes sense
        const uint8_t* bytes = count > 0 && count <= kMaxElements ? Read(out.address, uint32_t(count) * sizeof(Layout)) : nullptr;
        if (!bytes)
        {
            m_errors++;
            return;
        }
        out.elements = m_arena.New<Host>(size_t(count));
        out.count = count;
        const Layout* elements = reinterpret_cast<const Layout*>(bytes);
        // Convert each element
        for (int32_t i = 0; i < count; i++)
            Convert(elements[i], out.elements[i], *this);
    }

    // Writes a list back: first how many and where, then each element to where it came from
    template <typename Host, typename Layout>
    void Unconverter::UnconvertBlock(const Block<Host>& in, layout::tag_block<Layout>& out)
    {
        out.count = in.storedCount;
        out.address = in.address;
        if (in.count == 0 || std::is_empty_v<Layout>)
            return;
        uint8_t* bytes = Write(in.address, uint32_t(in.count) * sizeof(Layout));
        if (!bytes)
        {
            m_errors++;
            return;
        }
        // Write each element back
        Layout* elements = reinterpret_cast<Layout*>(bytes);
        for (int32_t i = 0; i < in.count; i++)
            Unconvert(in.elements[i], elements[i], *this);
    }

    // The simplest things: names of other definitions and numbers of resources are just copied
    inline void Convert(const layout::tag_reference& in, TagReference& out, Converter&)
    {
        out.group = in.group.get();
        out.datum = in.datum.get();
    }
    inline void Convert(const layout::pageable_resource& in, PageableResource& out, Converter&)
    {
        out.handle = in.handle.get();
    }
    inline void Convert(const layout::tag_data& in, TagData& out, Converter& c) { c.ConvertData(in, out); }

    // And back again
    inline void Unconvert(const TagReference& in, layout::tag_reference& out, Unconverter&)
    {
        out.group = in.group;
        out.datum = in.datum;
    }
    inline void Unconvert(const PageableResource& in, layout::pageable_resource& out, Unconverter&)
    {
        out.handle = in.handle;
    }
    inline void Unconvert(const TagData& in, layout::tag_data& out, Unconverter& u) { u.UnconvertData(in, out); }
}
