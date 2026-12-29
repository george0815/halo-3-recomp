// Finding definitions ("tags") in the game's memory.
//
// When a level is loaded, its table of definitions is in the memory. Two of the game's variables lead to it:
//   kTagIndexHeader  the beginning of the table (cache/cache_file.h explains it)
//   kTagInstances    the list of definitions: 8 bytes for each, with its kind, its salt, and where its data is
//
// This replaces one of the game's functions:
//   sub_82087AF0  tag_get(kind, handle): where the definition's data is, or 0 when the handle is old or of another kind.
//                 Most of the game's functions do the same themselves; 26 places call this one.
//
// H3_CHECK_TAGS=1 compares the table with what our own reader finds in the level's file (CheckTagIndex).

#include "tags/tags.h"
#include "cache/cache_file.h"
#include "config/env.h"
#include "native.h"
#include "replace.h"
#include "kernel/vfs.h"
#include "memory.h"
#include "types/variables_levels.h"

#include <ppc_recomp_shared.h>

#include <atomic>
#include <cstdio>
#include <cstring>
#include <filesystem>
#include <memory>
#include <string>
#include <vector>

namespace h3::native::tags
{
    using namespace h3::native::vars;
    using h3::EnvFlag;
    using h3::EnvString;
    using h3::GuestRef;

    namespace
    {
        constexpr uint32_t kHeaderGroups = 4;             // in the tag index header
        constexpr uint32_t kHeaderTagCount = 8;
        constexpr uint32_t kHeaderChecksum = 0x20;
        constexpr uint32_t kInstanceBytes = 8;   // group index (s16), salt (s16), data address
        constexpr uint32_t kInstanceAddress = 4;
        constexpr uint32_t kGroupBytes = 16;     // tag, parent, grandparent, name
        constexpr uint32_t kSlotMask = 0xFFFF;
    }

    // Where the game keeps the address of the tag table
    uint32_t LoadedIndexHeader() { return GuestRef<uint32_t>(kTagTable); }

    // The checksum of the loaded table
    uint32_t LoadedIndexChecksum()
    {
        uint32_t header = LoadedIndexHeader();
        return header ? uint32_t(GuestRef<uint32_t>(header + kHeaderChecksum)) : 0;
    }

    // The level's file on our disk that the game has loaded. It is found by a number (checksum) that is worked
    // out from its table
    const cache::CacheFile* LoadedCacheFile()
    {
        // All levels' files, opened once
        static const std::vector<std::unique_ptr<cache::CacheFile>> maps = [] {
            std::vector<std::unique_ptr<cache::CacheFile>> files;
            std::optional<std::filesystem::path> folder = kernel::ResolveGuestPath("game:\\maps");
            if (!folder)
                return files;
            // Only the files that really hold definitions are worth keeping open
            for (const auto& entry : std::filesystem::directory_iterator(*folder))
                if (entry.path().extension() == ".map")
                    if (auto file = cache::CacheFile::Open(entry.path().string()))
                        if (file->GetHeader().tagIndexAddress)
                            files.push_back(std::move(file));
            return files;
        }();
        // Which of them has the game loaded now? The one with the same checksum and the same address
        uint32_t header = LoadedIndexHeader(), checksum = LoadedIndexChecksum();
        for (const auto& map : maps)
            if (header && map->Index().checksum == checksum && map->GetHeader().tagIndexAddress == header)
                return map.get();
        return nullptr;
    }

    // The game's tag_get. It compares as numbers with a sign, so that NONE and numbers that are too high give
    // 0. For an empty place it even reads before the beginning of the table of kinds, like the original; that
    // does no harm, because the salt never fits
    uint32_t TagGet(uint32_t groupTag, uint32_t datum)
    {
        uint32_t header = GuestRef<uint32_t>(kTagTable);
        int32_t slot = int16_t(datum & kSlotMask);
        // There is no such place in the table
        if (uint32_t(slot) >= uint32_t(GuestRef<uint32_t>(header + kHeaderTagCount)))
            return 0;
        uint32_t instance = GuestRef<uint32_t>(kTagAddresses) + uint32_t(slot) * kInstanceBytes;
        // An old handle: another definition has this place now
        if (int16_t(datum >> 16) != int16_t(GuestRef<uint16_t>(instance + 2)))
            return 0;
        // Which kind is it? Each has an entry in the list of kinds
        int32_t groupIndex = int16_t(GuestRef<uint16_t>(instance));
        uint32_t group = GuestRef<uint32_t>(header + kHeaderGroups) + uint32_t(groupIndex) * kGroupBytes;
        for (uint32_t level = 0; level < 3; level++)  // the group, its parent, its grandparent
            if (GuestRef<uint32_t>(group + level * 4) == groupTag)
                return GuestRef<uint32_t>(instance + kInstanceAddress);
        return 0;
    }

    // Where the data is, without any checks
    uint32_t TagDataBySlot(uint32_t slot)
    {
        return GuestRef<uint32_t>(GuestRef<uint32_t>(kTagAddresses) + slot * kInstanceBytes + kInstanceAddress);
    }

    // H3_CHECK_TAGS: compares the table that the game has loaded with what our own reader finds in the same file,
    // once for each level. It is called once in each picture
    void CheckTagIndex()
    {
        // Only when it is asked for: comparing takes time
        static const bool enabled = EnvFlag("H3_CHECK_TAGS");
        static uint32_t checkedHeader = 0, checkedChecksum = 0;
        if (!enabled)
            return;
        uint32_t header = GuestRef<uint32_t>(kTagTable);
        if (!header)
            return;
        // Each level only once. The checksum tells two levels apart
        uint32_t checksum = GuestRef<uint32_t>(header + kHeaderChecksum);
        if (header == checkedHeader && checksum == checkedChecksum)
            return;
        checkedHeader = header;
        checkedChecksum = checksum;

        // Find the file this level came from
        const cache::CacheFile* file = LoadedCacheFile();
        if (!file)
        {
            fprintf(stderr, "[tags] no map in game:\\maps has a tag index at %08X with checksum %08X\n", header, checksum);
            return;
        }

        // Compare the two tables entry by entry: the one in memory, and the one we read from the file ourselves
        const auto& tags = file->Index().tags;
        uint32_t count = GuestRef<uint32_t>(header + kHeaderTagCount), table = GuestRef<uint32_t>(kTagAddresses);
        uint32_t differences = 0, checked = 0;
        // Not even as many
        if (count != tags.size())
            fprintf(stderr, "[tags] %s: %u tags loaded, %zu in the file\n", file->GetHeader().name.c_str(), count, tags.size());
        for (uint32_t slot = 0; slot < count && slot < tags.size(); slot++)
        {
            uint32_t instance = table + slot * kInstanceBytes;
            const cache::TagInstance& native = tags[slot];
            uint16_t groupIndex = GuestRef<uint16_t>(instance), salt = GuestRef<uint16_t>(instance + 2);
            uint32_t address = GuestRef<uint32_t>(instance + kInstanceAddress);
            checked++;
            // The same kind, number and address: this one is right
            if (groupIndex == native.groupIndex && salt == native.salt && address == native.address)
            {
                // When both have the same entry, tag_get has to give the same, too
                if (native.Empty())
                    continue;
                uint32_t groupTag = file->Index().groups[native.groupIndex].tag;
                if (TagGet(groupTag, file->Datum(slot)) == native.address)
                    continue;
            }
            if (differences++ < 10)
                fprintf(stderr, "[tags] slot %u: loaded %04X %04X %08X, file %04X %04X %08X (%s)\n", slot, groupIndex, salt,
                    address, native.groupIndex, native.salt, native.address, file->TagName(slot).c_str());
        }
        fprintf(stderr, "[tags] %s: %u of %u tags match the native reader\n", file->GetHeader().name.c_str(), checked - differences,
            checked);
    }
}

PPC_FUNC_IMPL(__imp__sub_82087AF0);
static h3::native::Registration h3_registration_82087AF0(0x82087AF0, "tag_get");

// tag_get: gives the data of a tag (a definition from the level's file), if it is there and of the kind that is asked for.
//   In:  r3 group: the kind, four letters; r4 datum: the tag's handle
//   Out: r3 = the address of its data, or 0
PPC_FUNC(sub_82087AF0)
{
    using namespace h3::native::tags;
    // Settings, read only the first time: use the original function, or run both and compare
    static const bool original = h3::native::UseOriginal("tag_get");
    static const bool check = h3::native::CheckNative();
    static h3::native::NativeCheck checker("tag_get");
    if (original)
    {
        __imp__sub_82087AF0(ctx, base);
        return;
    }
    // Our own version
    uint32_t group = ctx.r3.u32, datum = ctx.r4.u32;
    uint32_t result = TagGet(group, datum);
    if (check)
    {
        // Run the original on a copy of the registers, so that it can't disturb the game, and compare the answers
        PPCContext copy = ctx;
        __imp__sub_82087AF0(copy, base);
        checker.Compare(copy.r3.u32 == result, [&] {
            char text[96];
            snprintf(text, sizeof(text), "tag_get(%08X, %08X): native %08X, original %08X", group, datum, result, copy.r3.u32);
            return std::string(text);
        });
        result = copy.r3.u32;  // the game gets the original's
    }
    // What else is in the registers doesn't matter to those who call it
    ctx.r3.u64 = result;
}
