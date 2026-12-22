// Reads the files of Halo 3's levels (maps/*.map of the Xbox 360 version, "cache files").
//
// Such a file has four parts: names, large data (pictures, sounds), the definitions ("tags") and texts. This reader
// gets the beginning, the names and the table of definitions, and can read a definition's data. It works on its
// own, without the game.
//
// In the file the highest byte of a number comes first. The beginning has 0x3000 bytes:
//
//   0x000 'head'  0x004 version (11)  0x008 how large the file is
//   0x010 address of the tag table (in the part with the definitions)
//   0x014 and 0x018 address of that part, and how large it is
//   0x11C which version of the game made it ("11855.07.08.20.2317.halo3_ship")
//   0x13C what kind of level (0 campaign, 1 multiplayer, 2 main menu, 3 shared data)
//   0x158 names: how many, how large, where each begins, where the texts are
//   0x18C name of the level  0x1B0 its path
//   0x2B4 paths of the definitions: how many, where the texts are, how large, where each begins
//   0x2E8 where the definitions go in the memory
//   0x2F0 six pieces of the definitions (address, size)
//   0x46C for each of the four parts, what to add to an address to get the place in the file
//   0x47C for each of the four parts, address and size
//   0x2FFC 'foot'
//
// The definitions are loaded into the memory just as they are, always to the same place. So the addresses in the
// file are right in the memory, too.
//
// The tag table begins with:
//   +0x00 how many kinds       +0x04 the list of kinds
//   +0x08 how many definitions +0x0C the list of definitions
//   +0x10 how many that there is only one of, +0x14 their list, +0x20 checksum, +0x24 'tags'
// A kind (16 bytes): its four letters, the two kinds that it is built on, its name.
// A definition (8 bytes): number of its kind (0xFFFF: empty), its salt, where its data is. Its handle is the salt in the
// upper half and the number in the lower half.
// One that there is only one of (8 bytes): kind and handle.

#pragma once

#include <array>
#include <cstdint>
#include <cstdio>
#include <memory>
#include <optional>
#include <string>
#include <vector>

namespace h3::native::cache
{
    // Four letters as a number, as the game stores them: 'scnr' is 0x73636E72
    constexpr uint32_t GroupTag(const char (&name)[5])
    {
        return uint32_t(uint8_t(name[0])) << 24 | uint32_t(uint8_t(name[1])) << 16 | uint32_t(uint8_t(name[2])) << 8 |
            uint32_t(uint8_t(name[3]));
    }
    // And back again
    std::string GroupTagString(uint32_t tag);

    constexpr uint32_t kNoGroup = 0xFFFFFFFF;    // a group's missing parent
    constexpr uint32_t kNoDatum = 0xFFFFFFFF;    // datum index of nothing
    constexpr uint16_t kEmptySlot = 0xFFFF;      // tag table slot without a tag

    // What kind of level a file is for
    enum class MapType : uint16_t
    {
        Campaign = 0,
        Multiplayer = 1,
        MainMenu = 2,
        Shared = 3,
    };

    // The four parts of such a file
    enum class Section
    {
        Debug,     // string ids, tag names
        Resource,  // streamed resources (sound, bitmaps, geometry)
        Tags,      // tag definitions, loaded at the virtual base
        Locale,    // localized strings
        Count,
    };

    // Where a part is: its addresses, and what to add to one to get the place in the file
    struct SectionBounds
    {
        uint32_t address = 0;  // within the section's own address space
        uint32_t size = 0;
        uint32_t offsetMask = 0;  // address + mask = file offset

        // The place in the file
        uint32_t FileOffset(uint32_t sectionAddress) const { return sectionAddress + offsetMask; }
    };

    // One of six pieces of the part with the definitions. The game protects them after loading
    struct Partition
    {
        uint32_t address = 0;  // virtual
        uint32_t size = 0;
    };

    // What we need from the beginning of the file
    struct Header
    {
        uint32_t version = 0;
        uint32_t fileSize = 0;
        uint32_t tagIndexAddress = 0;
        std::string build;
        MapType type = MapType::Campaign;
        std::string name;
        std::string scenarioPath;
        // Where the file expects to be in memory, and its parts
        uint32_t virtualBase = 0;
        std::array<Partition, 6> partitions{};
        std::array<SectionBounds, size_t(Section::Count)> sections{};
        // The lists of names
        uint32_t stringIdCount = 0, stringTableSize = 0, stringIndexAddress = 0, stringTableAddress = 0;
        uint32_t tagNameCount = 0, tagNameTableAddress = 0, tagNameTableSize = 0, tagNameIndexAddress = 0;
    };

    // A kind of definition: its four letters, the kinds that it is built on, and its full name
    struct TagGroup
    {
        uint32_t tag = 0;
        uint32_t parent = kNoGroup;
        uint32_t grandparent = kNoGroup;
        uint32_t nameId = 0;  // string id
    };

    // One place in the tag table: which kind, the salt (the upper half of the handle), and where the data is
    struct TagInstance
    {
        uint16_t groupIndex = kEmptySlot;  // into TagIndex::groups
        uint16_t salt = 0;
        uint32_t address = 0;  // virtual address of its data (0: not in this map)

        // Nothing in it
        bool Empty() const { return groupIndex == kEmptySlot; }
    };

    // A definition that there is only one of (the level, the globals...). The game finds it by its kind alone
    struct GlobalTag
    {
        uint32_t group = 0;
        uint32_t datum = kNoDatum;
    };

    // The tag table: the kinds, all places, and those that there is only one of
    struct TagIndex
    {
        uint32_t checksum = 0;
        std::vector<TagGroup> groups;
        std::vector<TagInstance> tags;  // by slot (datum index & 0xFFFF)
        std::vector<GlobalTag> globals;
    };

    // An open level file. Open() reads the beginning and the table, the others answer questions about it, and
    // ReadTagData() reads a definition's data
    class CacheFile
    {
    public:
        // Opens a file. 0 when it isn't one of Halo 3's; then "error" says why. The file stays open
        static std::unique_ptr<CacheFile> Open(const std::string& path, std::string* error = nullptr);
        ~CacheFile();

        // What the beginning of the file says
        const Header& GetHeader() const { return m_header; }
        const TagIndex& Index() const { return m_index; }

        // A definition by its handle, or 0 when it is empty or the salt doesn't fit
        const TagInstance* Tag(uint32_t datum) const;
        uint32_t Datum(uint32_t slot) const { return uint32_t(m_index.tags[slot].salt) << 16 | slot; }
        // A kind, or 0
        const TagGroup* Group(uint32_t groupTag) const;
        // Whether a definition is of this kind, or built on it
        bool IsA(const TagInstance& tag, uint32_t groupTag) const;

        // The definition's path, like "globals\globals"; empty when it has none
        const std::string& TagName(uint32_t slot) const;
        // The text of a name. The upper part of the number says which group of names, the lower one which of
        // them; for an unknown one it gives "<group>:<number>"
        std::string StringId(uint32_t id) const;

        // Where in the file an address is, if it belongs to the definitions
        std::optional<uint32_t> TagFileOffset(uint32_t address) const;
        // Reads the bytes at an address, as they are in the file
        bool ReadTagData(uint32_t address, void* out, size_t size) const;

    private:
        CacheFile() = default;
        bool Load(std::string* error);
        bool ReadAt(uint32_t offset, void* out, size_t size) const;
        // Reads a table of texts: first where each text begins (-1 for none), then the texts, one after the other
        bool ReadStringTable(uint32_t count, uint32_t indexOffset, uint32_t tableOffset, uint32_t tableSize,
            std::vector<std::string>* out) const;

        FILE* m_file = nullptr;
        Header m_header;
        TagIndex m_index;
        std::vector<std::string> m_strings;   // string id table, in file order
        std::vector<std::string> m_tagNames;  // by tag slot
    };
}
