// Finding definitions ("tags") in the game's memory. tags.cpp explains how.

#pragma once

#include <cstdint>

namespace h3::native::cache
{
    class CacheFile;
}

namespace h3::native::tags
{
    // Where the data of a definition is in the game's memory, if the handle is still good and it is of this kind (or
    // built on it); or else 0. (The game's tag_get)
    uint32_t TagGet(uint32_t groupTag, uint32_t datum);

    // The same without any checks, as most of the game does it
    uint32_t TagDataBySlot(uint32_t slot);

    // The tag table's address (0 when nothing is loaded), and its checksum. When they change, another level was
    // loaded
    uint32_t LoadedIndexHeader();
    uint32_t LoadedIndexChecksum();

    // The level's file, or 0. It is found by the checksum
    const cache::CacheFile* LoadedCacheFile();

    // H3_CHECK_TAGS: compares the table that the game has loaded with what our own reader finds in the file, once for
    // each level. (Called once in each picture)
    void CheckTagIndex();
}
