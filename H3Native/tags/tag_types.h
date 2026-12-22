// What a definition ("tag") is made of in the game's memory: lists, names of other definitions, plain bytes. The
// highest byte of a number comes first, and addresses have 32 bits.
//
// The structures of all kinds are in generated/tag_layouts.h; tools have made them (tools/tagdefs). The compiler
// checks that each has the right size.

#pragma once

#include <xbox.h>  // be<T> (XenonUtils)

#include <cstdint>

namespace h3::native::tags::layout
{
#pragma pack(push, 1)
    // A name, stored as a number. The file has a list of all names (cache/cache_file.h can look them up)
    using string_id = be<uint32_t>;

    // A list in a definition: how many elements, and where they are
    template <typename T>
    struct tag_block
    {
        be<int32_t> count;
        be<uint32_t> address;
        be<uint32_t> definition;  // unused in cache files
    };
    static_assert(sizeof(tag_block<int>) == 12);

    // A definition that names another one: its kind and its handle (-1: none)
    struct tag_reference
    {
        be<uint32_t> group;
        be<uint32_t> name;         // unused in cache files
        be<uint32_t> nameLength;   // unused in cache files
        be<uint32_t> datum;
    };
    static_assert(sizeof(tag_reference) == 16);

    // Bytes that belong to a definition
    struct tag_data
    {
        be<int32_t> size;
        be<uint32_t> flags;
        be<uint32_t> fileOffset;   // unused in cache files
        be<uint32_t> address;
        be<uint32_t> definition;   // unused in cache files
    };
    static_assert(sizeof(tag_data) == 20);

    // Something large (a sound, a picture, an animation) that is loaded only when it is needed: its number in the
    // file
    struct pageable_resource
    {
        be<uint32_t> handle;
        be<uint32_t> unused;
    };
    static_assert(sizeof(pageable_resource) == 8);
#pragma pack(pop)
}
