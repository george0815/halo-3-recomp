// Our own copies of the loaded level's definitions. tag_cache.h explains them.

#include "tags/tag_cache.h"

#ifdef H3_HAVE_TAG_LAYOUTS

#include "cache/cache_file.h"
#include "config/env.h"
#include "memory.h"
#include "tags/tags.h"

#include <atomic>
#include <chrono>
#include <cstdio>
#include <memory>
#include <mutex>
#include <vector>

namespace h3::native::tags
{
    namespace
    {
        // The game's loaded tag index in guest memory (tags.cpp has the layout): header +4 group table, +8 tag count;
        // 8-byte tag entries.
        constexpr uint32_t kTagInstances = 0x827CFF0C;  // u32: guest address of the tag table
        constexpr uint32_t kHeaderGroups = 4;
        constexpr uint32_t kHeaderTagCount = 8;
        constexpr uint32_t kInstanceBytes = 8;
        constexpr uint32_t kInstanceAddress = 4;
        constexpr uint32_t kGroupBytes = 16;
        constexpr uint32_t kEmptyGroup = 0xFFFF;

        // Our copies of the definitions of one level
        struct LoadedTags
        {
            uint32_t header = 0, checksum = 0;  // which load this is
            uint32_t sectionBase = 0, sectionSize = 0;  // the tag section in guest memory
            host::Arena arena;
            std::vector<const void*> slots;     // host tag per slot (nullptr: not converted yet)
            std::vector<uint8_t> converted;     // per slot: conversion attempted
            uint32_t errors = 0;
        };

        // Threads that only read never wait here. (They run at their own speed; when the sound's thread had to wait
        // for a level's tags, one could hear it.) A finished copy is made public through g_published and never
        // changes afterwards, so it needs no lock. g_mutex is for making the copy; who finds it locked lets the
        // original function do the work. The copy of a level that is over isn't freed at once but at the next change,
        // in case somebody still reads it
        std::mutex g_mutex;
        std::unique_ptr<LoadedTags> g_loaded;
        std::unique_ptr<LoadedTags> g_retired;
        std::atomic<LoadedTags*> g_published{ nullptr };

        // Takes the present copies out of use. The caller has the lock
        void RetireLoaded()
        {
            if (g_published.load() == g_loaded.get())
                g_published.store(nullptr, std::memory_order_release);
            if (g_loaded)
                g_retired = std::move(g_loaded);
        }

        // The bytes at an address, if they belong to the definitions
        const uint8_t* ReadGuest(void* context, uint32_t address, uint32_t bytes)
        {
            auto* loaded = static_cast<LoadedTags*>(context);
            if (address < loaded->sectionBase || uint64_t(address - loaded->sectionBase) + bytes > loaded->sectionSize)
                return nullptr;
            return GuestPtr<uint8_t>(address);
        }

        // The copies for the present level (empty when it has just been loaded), or 0. The caller has the lock
        LoadedTags* Current()
        {
            uint32_t header = LoadedIndexHeader();
            if (!header)
                return nullptr;
            // Still the same level as the last time? Then the copies we have are right
            uint32_t checksum = LoadedIndexChecksum();
            if (g_loaded && g_loaded->header == header && g_loaded->checksum == checksum)
                return g_loaded.get();
            // Which file on the disk is this level? Its header tells how large the definitions are
            const cache::CacheFile* file = LoadedCacheFile();
            if (!file)
                return nullptr;
            // Another level: begin with an empty set of copies. "slots" has a place for each definition, "converted"
            // says which of them we have tried already
            auto loaded = std::make_unique<LoadedTags>();
            loaded->header = header;
            loaded->checksum = checksum;
            loaded->sectionBase = file->GetHeader().virtualBase;
            loaded->sectionSize = file->GetHeader().sections[size_t(cache::Section::Tags)].size;
            // One place for each definition, all empty: they are converted when somebody asks for them
            uint32_t count = GuestRef<uint32_t>(header + kHeaderTagCount);
            loaded->slots.assign(count, nullptr);
            loaded->converted.assign(count, 0);
            static const bool log = EnvFlag("H3_CHECK_TAGS");
            if (log)
                fprintf(stderr, "[tags] tag cache: %s, %u tags\n", file->GetHeader().name.c_str(), count);
            // Put the old copies aside rather than delete them: another thread may still be reading one
            RetireLoaded();
            g_loaded = std::move(loaded);
            return g_loaded.get();
        }

        // The kind of the definition in this place, or 0
        uint32_t SlotGroup(uint32_t slot, uint32_t* parent = nullptr, uint32_t* grandparent = nullptr)
        {
            uint32_t header = LoadedIndexHeader();
            if (!header || slot >= uint32_t(GuestRef<uint32_t>(header + kHeaderTagCount)))
                return 0;
            // Each definition that is loaded has one short record; it begins with the number of its kind
            uint32_t instance = GuestRef<uint32_t>(kTagInstances) + slot * kInstanceBytes;
            uint16_t groupIndex = GuestRef<uint16_t>(instance);
            if (groupIndex == kEmptyGroup)
                return 0;
            // The list of kinds has the kind itself, and after it the kinds it is built on (a "weapon" is also an
            // "item", which is also an "object")
            uint32_t group = GuestRef<uint32_t>(header + kHeaderGroups) + groupIndex * kGroupBytes;
            if (parent)
                *parent = GuestRef<uint32_t>(group + 4);
            if (grandparent)
                *grandparent = GuestRef<uint32_t>(group + 8);
            return GuestRef<uint32_t>(group);
        }
    }

    // The same for other files
    uint32_t SlotGroupTag(uint32_t slot) { return SlotGroup(slot); }

    namespace
    {
        // Published by the tag load (cache/cache_file_tags.cpp).
        constexpr uint32_t kScenarioDatum = 0x8274B794;  // number of the level's file in the tag table
        constexpr uint32_t kGlobalsDatum = 0x8274B798;  // number of the file with the game's globals in the tag table
    }

    // The level's definition
    const host::scenario_tag* GlobalScenario()
    {
        uint32_t datum = GuestRef<uint32_t>(kScenarioDatum);
        return datum == host::kNone ? nullptr : TagBySlotOf<host::scenario_tag>(datum & 0xFFFF);
    }

    // The game's globals
    const host::globals_tag* GlobalGameGlobals()
    {
        uint32_t datum = GuestRef<uint32_t>(kGlobalsDatum);
        return datum == host::kNone ? nullptr : TagBySlotOf<host::globals_tag>(datum & 0xFFFF);
    }

    // How many places the tag table has
    uint32_t TagSlotCount()
    {
        uint32_t header = LoadedIndexHeader();
        return header ? uint32_t(GuestRef<uint32_t>(header + kHeaderTagCount)) : 0;
    }

    // Where the data of a definition is in the game's memory
    uint32_t TagSlotAddress(uint32_t slot)
    {
        uint32_t table = GuestRef<uint32_t>(kTagInstances);
        if (table == 0 || slot >= TagSlotCount() || SlotGroup(slot) == 0)
            return 0;
        return GuestRef<uint32_t>(table + slot * kInstanceBytes + kInstanceAddress);
    }

    // A number that changes with every level
    uint32_t LoadedTagsIdentity()
    {
        uint32_t header = LoadedIndexHeader();
        return header ? header ^ LoadedIndexChecksum() : 0;
    }

    // Where the game's globals are in the game's memory
    uint32_t GlobalGameGlobalsAddress()
    {
        uint32_t datum = GuestRef<uint32_t>(kGlobalsDatum);
        uint32_t table = GuestRef<uint32_t>(kTagInstances);
        if (datum == host::kNone || table == 0)
            return 0;
        return GuestRef<uint32_t>(table + (datum & 0xFFFF) * kInstanceBytes + kInstanceAddress);
    }

    // A level was just loaded: make all copies now, in one go
    void OnTagsLoaded()
    {
        static const bool log = EnvFlag("H3_CHECK_TAGS");
        std::lock_guard lock(g_mutex);
        auto start = std::chrono::steady_clock::now();
        LoadedTags* loaded = Current();
        if (!loaded)
            return;
        uint32_t converted = 0;
        // Go through the game's own table of definitions; it says where each one is in memory
        uint32_t table = GuestRef<uint32_t>(kTagInstances);
        for (uint32_t slot = 0; slot < loaded->slots.size(); slot++)
        {
            // Tried, whether it works or not: no need to do it again later
            loaded->converted[slot] = 1;
            uint32_t group = SlotGroup(slot);
            // Not every kind of definition can be copied; those that can't stay empty
            const host::GroupConverter* converter = group ? host::FindGroupConverter(group) : nullptr;
            uint32_t address = GuestRef<uint32_t>(table + slot * kInstanceBytes + kInstanceAddress);
            if (!converter || !address)
                continue;
            // Turn the console's bytes into a C++ structure
            host::Converter c(loaded->arena, ReadGuest, loaded);
            loaded->slots[slot] = converter->convert(address, c);
            loaded->errors += c.Errors();
            converted++;
        }
        // From now on other threads can use the copies without waiting for the lock
        g_published.store(loaded, std::memory_order_release);
        if (log)
        {
            double ms = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - start).count();
            fprintf(stderr, "[tags] tag cache: %u tags converted at load in %.0f ms (%zu MB, %u errors)\n", converted, ms,
                loaded->arena.TotalBytes() >> 20, loaded->errors);
        }
    }

    // The level is over: the copies aren't needed any more
    void OnTagsUnloaded()
    {
        std::lock_guard lock(g_mutex);
        RetireLoaded();
    }

    // The kind of a definition, if the handle is still good and it is of this kind or built on it
    uint32_t CheckedGroup(uint32_t datum, uint32_t group)
    {
        uint32_t slot = datum & 0xFFFF;
        uint32_t header = LoadedIndexHeader();
        // No level, no handle, or a number that is too high
        if (!header || datum == host::kNone || slot >= uint32_t(GuestRef<uint32_t>(header + kHeaderTagCount)))
            return 0;
        // The upper half of the handle has to fit, too: else it is an old handle
        uint32_t instance = GuestRef<uint32_t>(kTagInstances) + slot * kInstanceBytes;
        if (uint16_t(GuestRef<uint16_t>(instance + 2)) != uint16_t(datum >> 16))
            return 0;
        uint32_t parent = 0, grandparent = 0;
        uint32_t own = SlotGroup(slot, &parent, &grandparent);
        return own && (own == group || parent == group || grandparent == group) ? own : 0;
    }

    // Finds a definition. No lock is needed when the finished copy is that of the loaded level, as usual.
    // Otherwise it tries to get the lock; 0 when somebody else has it, and then the original function does the
    // work
    const void* TagBySlot(uint32_t slot)
    {
        // The finished copies, if they are for the loaded level: no lock needed. The normal case: everything was copied
        // when the level was loaded
        if (LoadedTags* published = g_published.load(std::memory_order_acquire))
            if (published->header == LoadedIndexHeader() && published->checksum == LoadedIndexChecksum())
                return slot < published->slots.size() ? published->slots[slot] : nullptr;
        // Otherwise make this one copy now. If another thread has the lock, don't wait: the caller then uses the
        // original function
        std::unique_lock lock(g_mutex, std::try_to_lock);
        if (!lock.owns_lock())
            return nullptr;
        LoadedTags* loaded = Current();
        if (!loaded || slot >= loaded->slots.size())
            return nullptr;
        // Tried before: give what came out of it, which can be nothing
        if (loaded->converted[slot])
            return loaded->slots[slot];
        loaded->converted[slot] = 1;
        // Look up what kind of definition it is and where it is, and copy it
        uint32_t group = SlotGroup(slot);
        const host::GroupConverter* converter = group ? host::FindGroupConverter(group) : nullptr;
        uint32_t address = GuestRef<uint32_t>(GuestRef<uint32_t>(kTagInstances) + slot * kInstanceBytes + kInstanceAddress);
        if (!converter || !address)
            return nullptr;
        host::Converter c(loaded->arena, ReadGuest, loaded);
        loaded->slots[slot] = converter->convert(address, c);
        loaded->errors += c.Errors();
        return loaded->slots[slot];
    }

    // H3_CHECK_TAGS: some time after a level was loaded, writes all copies back into a memory of its own and compares
    // that with the game's. Bytes that are different are values that the game has changed meanwhile, and our copies
    // don't know about that
    void RuntimeChangeReport()
    {
        static const bool enabled = EnvFlag("H3_CHECK_TAGS");
        static uint32_t reportedChecksum = 0, frames = 0;
        if (!enabled)
            return;
        uint32_t checksum = LoadedIndexChecksum();
        if (!checksum || checksum == reportedChecksum)
        {
            frames = 0;
            return;
        }
        constexpr uint32_t kReportDelay = 600;  // ~10 s: the level has started
        if (++frames < kReportDelay)
            return;
        reportedChecksum = checksum;

        std::lock_guard lock(g_mutex);
        LoadedTags* loaded = Current();
        if (!loaded)
            return;
        struct Scratch
        {
            std::vector<uint8_t> bytes;
            std::vector<std::pair<uint32_t, uint32_t>> written;  // (address, bytes) for the current tag
            uint32_t base;
        } scratch{ std::vector<uint8_t>(loaded->sectionSize), {}, loaded->sectionBase };
        // The copies are written back into "scratch", not into the game's memory. Anything outside of the definitions
        // is refused
        auto write = [](void* context, uint32_t address, uint32_t bytes) -> uint8_t* {
            auto* s = static_cast<Scratch*>(context);
            if (address < s->base || uint64_t(address - s->base) + bytes > s->bytes.size())
                return nullptr;
            // Remember what was written, so that it can be compared with the game's memory afterwards
            s->written.push_back({ address, bytes });
            return s->bytes.data() + (address - s->base);
        };
        // For the report: how much was compared for each kind of definition
        struct GroupReport
        {
            uint32_t bytes = 0, tags = 0, first = 0;
        };
        std::vector<std::pair<uint32_t, GroupReport>> groups;
        auto start = std::chrono::steady_clock::now();
        host::Arena arena;
        uint32_t tags = 0;
        // Turn each definition into a copy and back again. If the game has not changed it, the bytes have to be the
        // same as before
        for (uint32_t slot = 0; slot < loaded->slots.size(); slot++)
        {
            uint32_t group = SlotGroup(slot);
            const host::GroupConverter* converter = group ? host::FindGroupConverter(group) : nullptr;
            uint32_t address = GuestRef<uint32_t>(GuestRef<uint32_t>(kTagInstances) + slot * kInstanceBytes + kInstanceAddress);
            // We don't know this kind, or there is nothing
            if (!converter || !address)
                continue;
            scratch.written.clear();
            // There and back again
            host::Converter c(arena, ReadGuest, loaded);
            host::Unconverter u(write, &scratch);
            converter->unconvert(converter->convert(address, c), address, u);
            tags++;
            // Count the differences for each kind of definition
            GroupReport* report = nullptr;
            for (auto& [g, r] : groups)
                if (g == group)
                    report = &r;
            // Some lists are used by several definitions, so some bytes are counted more than once
            for (auto [at, n] : scratch.written)
                for (uint32_t i = 0; i < n; i++)
                    if (scratch.bytes[at - scratch.base + i] != *GuestPtr<uint8_t>(at + i))
                    {
                        if (!report)
                        {
                            // The first difference in this kind: begin a new report
                            groups.push_back({ group, {} });
                            report = &groups.back().second;
                        }
                        if (!report->bytes)
                            report->first = at + i;
                        report->bytes++;
                    }
            if (report)
                report->tags++;
        }
        // Report what was found: definitions that the game changes while it runs can't be used from a copy
        double ms = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - start).count();
        fprintf(stderr, "[tags] runtime changes: %u tags checked in %.0f ms; %zu groups have bytes the game changed%s\n", tags, ms,
            groups.size(), groups.empty() ? "" : ":");
        for (const auto& [group, r] : groups)
            fprintf(stderr, "[tags]   %s: %u bytes in %u tags (first at %08X)\n", cache::GroupTagString(group).c_str(), r.bytes, r.tags,
                r.first);
    }
}

#else

namespace h3::native::tags
{
    // Without the generated structures there are no copies: nothing to do
    void RuntimeChangeReport() {}
    void OnTagsLoaded() {}
    void OnTagsUnloaded() {}
}

#endif
