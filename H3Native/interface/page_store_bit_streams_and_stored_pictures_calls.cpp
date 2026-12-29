// Functions for the store of data that is read when needed, for writing texts and directions with few bits, and for the list of stored
// pictures.
//
// They call other functions of the game or change its memory, in the same order as the original.
// H3Native/README.md explains how to read these functions; names are guesses.

#include "cseries/vectors.h"
#include "cseries/whole_numbers.h"
#include "interface/page_parts.h"
#include "objects/call_helpers.h"
#include "replace.h"
#include "types/variables_levels.h"
#include "types/variables_menus.h"
#include "types/variables_program.h"

#include <bit>
#include <cmath>
#include <cstdint>

H3_GAME_FUNCTION(82081228, game_atan2);  // atan2
H3_GAME_FUNCTION(820855F0, waiting_jobs_cancel);
H3_GAME_FUNCTION(82088058, resource_changes_begin_view);
H3_GAME_FUNCTION(8209B308, vector3d_normalize);
H3_GAME_FUNCTION(820A2B80, real_quantize);
H3_GAME_FUNCTION(820A31C8, real_dequantize);
H3_GAME_FUNCTION(8219EFC0, wait_until_done);
H3_GAME_FUNCTION(821AB1F0, string16_to_utf8);
H3_GAME_FUNCTION(821AEC40, file_reference_make);
H3_GAME_FUNCTION(821B7030, user_is_present);
H3_GAME_FUNCTION(821E5090, allocation_is_live);
H3_GAME_FUNCTION(821E7E70, stored_file_delete_begin);
H3_GAME_FUNCTION(821E7F08, stored_file_rename_begin);
H3_GAME_FUNCTION(821EBDA8, big_memory_release);
H3_GAME_FUNCTION(821ED7A8, file_read_whole_begin);
H3_GAME_FUNCTION(8221C5D8, signal_take_all_places);
H3_GAME_FUNCTION(8221C690, signal_release_as_often_as_needed);
H3_GAME_FUNCTION(8221CB40, resource_loader_drop_wish_list);
H3_GAME_FUNCTION(8221E498, page_lists_add);
H3_GAME_FUNCTION(8221E910, pair_list_add);
H3_GAME_FUNCTION(8221EE60, surface_kind_list_add);
H3_GAME_FUNCTION(8221EFE8, collector_add_mesh_shaders);
H3_GAME_FUNCTION(82220088, bit_masks_merge);
H3_GAME_FUNCTION(822204F8, direction_make_side_axes);
H3_GAME_FUNCTION(822205E8, direction_get_turn);
H3_GAME_FUNCTION(82220668, direction_from_up_and_angle);
H3_GAME_FUNCTION(82220D10, fractions_are_same_when_packed);
H3_GAME_FUNCTION(82221398, bitstream_write_bool);
H3_GAME_FUNCTION(82221480, bitstream_write_bits);
H3_GAME_FUNCTION(82221648, bitstream_read_bool);
H3_GAME_FUNCTION(82221768, bitstream_read_bits);
H3_GAME_FUNCTION(82221C08, picture_line_make);
H3_GAME_FUNCTION(822222D8, picture_list_forget_shown);
H3_GAME_FUNCTION(82222538, picture_list_let_go);
H3_GAME_FUNCTION(82283F08, content_catalogue_find_by_path);
H3_GAME_FUNCTION(82284630, content_file_open);
H3_GAME_FUNCTION(822AC628, stream_cache_make_room);
H3_GAME_FUNCTION(822AC770, block_store_compact);
H3_GAME_FUNCTION(822AC808, block_store_finish);
H3_GAME_FUNCTION(822ACDF8, block_store_resize);
H3_GAME_FUNCTION(822AE110, resources_need_all_ready);
H3_GAME_FUNCTION(822AE650, resource_user_entry_make);
H3_GAME_FUNCTION(822AE7B0, resource_user_entry_delete);
H3_GAME_FUNCTION(822AEE30, interned_list_remove_value);
H3_GAME_FUNCTION(822AF1E8, resource_addresses_set);
H3_GAME_FUNCTION(822AF250, resource_addresses_clear);
H3_GAME_FUNCTION(822AFB18, vector3d_pack_19_bits);
H3_GAME_FUNCTION(822AFC18, vector3d_unpack_19_bits);
H3_GAME_FUNCTION(822AFD40, vector3d_equal_when_packed);
H3_GAME_FUNCTION(823ADA60, network_message_unpack);
H3_GAME_FUNCTION(82484E90, menu_memory_allocate);
H3_GAME_FUNCTION(82484F88, menu_memory_free);
H3_GAME_FUNCTION(82491D68, listed_file_construct);
H3_GAME_FUNCTION(82492460, picture_widget_load_from_memory);
H3_GAME_FUNCTION(8258E090, memory_copy);
H3_GAME_FUNCTION(8258E5C0, memory_fill);  // memset

namespace
{
    using namespace h3::native::objects::call_helpers;
    using namespace h3::native::cseries::vectors;
    using namespace h3::native::cseries::whole_numbers;
    using namespace h3::native::vars;
    using namespace h3::native::menu_pages;
    namespace objects = h3::native::objects;
    namespace ppc = h3::native::cseries::ppc;
    using h3::native::Call;
    using h3::native::CallIndirect;
    using h3::native::GuestFrame;
    using objects::Load16;
    using objects::Load32;
    using objects::Load8;
    using objects::ShiftBit;
    using objects::Single;

    // Places in the game's memory
    constexpr uint32_t kLetterRanges = 0x820358B0;  // six pairs of letters, from .. to, that a short text may contain
    constexpr uint32_t kUpX = 0x8203AAE4;  // the direction "up"
    constexpr uint32_t kUpY = 0x8203AAE8;  // its second part
    constexpr uint32_t kUpZ = 0x8203AAEC;  // its third part
    constexpr uint32_t kWaitTimes = 0x82084F90;  // how long to wait for the console
    constexpr uint32_t kPictureList = 0x828C29C8;  // the list of stored pictures while a menu shows them
}

// Adds the two parts of a resource to the store: each one gets an entry, its place in the list of its owner, and its page.
//   In:  r3 cache: the store
//        r4 the resource
//   Out: r3 = what the last function leaves
// (name unconfirmed)
H3_REPLACE_INT(8221D1C8, resource_cache_add_both_parts, {
    const uint32_t cache = ctx.r3.u32, resource = ctx.r4.u32;
    GuestFrame frame(ctx, base, 64);
    // The number of a part: whether it is the first (the highest bit), how often the place of the resource was used (turned around), twice
    // the number of the resource, and 1 for the second part
    const uint32_t usedOften = ~resource & 0x7FFF0000, twice = resource << 1 & 0x1FFFE;
    const uint32_t firstPart = 0x80000000 | usedOften | twice, secondPart = usedOften | (twice + 1);
    // What the owner says about the resource: at 36 whether there is a second part, 40 a first one, 44 and 48 to which group each belongs
    const auto AskOwner = [&](uint32_t method) { return CallMethod(ctx, base, Load32(cache + 300), method, resource); };
    const auto MakeEntry = [&](uint32_t part) { Call(ctx, base, resource_user_entry_make, cache + 108, part); };
    // Notes the part as the last one of its group. 20 bytes for each group {.., +8 how many members}; 8 bytes for its list {.., +2 where it
    // begins, +4 how many}
    const auto AddToGroup = [&](uint32_t part, uint32_t group) {
        const uint32_t groupAt = Element(Load32(cache + 8), group, 20);
        Store16(groupAt + 8, Load16(groupAt + 8) + 1);
        const uint32_t list = Element(Load32(cache + 292), group, 8);
        Store32(Load32(cache + 288) + (Load16(list + 2) + Load16(list + 4)) * 4, part);
        Store16(list + 4, Load16(list + 4) + 1);
    };
    // Notes where the part lies in memory
    const auto NoteAddress = [&](uint32_t part) {
        const uint32_t sameResource = 0x80000000 | (~part & 0x7FFF0000) | (part >> 1 & 0x7FFF), isFirst = part >> 31;
        const uint32_t address = CallMethod(ctx, base, Load32(cache + 184), 12, sameResource, isFirst);
        Call(ctx, base, resource_addresses_set, cache + 208, part, address);
    };
    MakeEntry(secondPart);
    if (True(AskOwner(36)))
        AddToGroup(secondPart, AskOwner(44));
    NoteAddress(secondPart);
    if (True(AskOwner(40)))
    {
        MakeEntry(firstPart);
        AddToGroup(firstPart, AskOwner(48));
        NoteAddress(firstPart);
    }
    return ctx.r3.u32;
})

// Takes the two parts of a resource out of the store again.
//   In:  r3 cache: the store
//        r4 the resource
//   Out: r3 = what the last function leaves
// (name unconfirmed)
H3_REPLACE_INT(8221D3F8, resource_cache_remove_both_parts, {
    const uint32_t cache = ctx.r3.u32, resource = ctx.r4.u32;
    GuestFrame frame(ctx, base, 48);
    // The lists know each half of a resource by a number of its own: bit 31 = the first half, bits 16 to 30 the resource's salt with all bits turned
    // round, then the resource's place in the table, and the lowest bit = the second half
    const uint32_t salt = ~resource & 0x7FFF0000, place = resource << 1 & 0x1FFFE;
    const uint32_t firstHalf = 0x80000000 | salt | place, secondHalf = salt | (place + 1);
    // Where does it lie? Forget that
    const auto ForgetPlace = [&](uint32_t half) {
        const uint32_t page = CallMethod(ctx, base, Load32(cache + 184), 12, 0x80000000 | (~half & 0x7FFF0000) | (half >> 1 & 0x7FFF), half >> 31);
        Call(ctx, base, resource_addresses_clear, cache + 208, half);
        return page;
    };
    // Its group has one member less. 20 bytes for each group {.., +8 how many members}
    const auto LeaveGroup = [&](uint32_t group, uint32_t half) {
        const uint32_t members = Load32(Load32(cache + 8) + 68) + (group & 0xFFFF) * 20 + 8;
        Store16(members, Load16(members) - 1);
        Call(ctx, base, interned_list_remove_value, cache + 276, group, half);
    };
    // Functions 9 to 12 of the owner (+300) say whether there is a half, and to which group it belongs
    if (True(CallMethod(ctx, base, Load32(cache + 300), 40)))
    {
        const uint32_t page = ForgetPlace(firstHalf);
        LeaveGroup(CallMethod(ctx, base, Load32(cache + 300), 48, resource, page), firstHalf);
        Call(ctx, base, resource_user_entry_delete, cache + 108, firstHalf);
    }
    const uint32_t page = ForgetPlace(secondHalf);
    if (True(CallMethod(ctx, base, Load32(cache + 300), 36, resource, page)))
        LeaveGroup(CallMethod(ctx, base, Load32(cache + 300), 44, resource), secondHalf);
    return Call(ctx, base, resource_user_entry_delete, cache + 108, secondHalf);
})

// Changes how much memory the store may use: waits until nobody reads, makes the memory larger or smaller, and works out the tables
// anew.
//   In:  r3 cache: the store
//        r4 size: the new size
//   Out: r3 = what the last function leaves
// (name unconfirmed)
H3_REPLACE_INT(8221DDC0, resource_cache_change_size, {
    const uint32_t cache = ctx.r3.u32, size = ctx.r4.u32;
    GuestFrame frame(ctx, base, 48);
    const uint32_t memory = cache + 8;
    Call(ctx, base, block_store_finish, memory, cache + 4);
    // Until this is done, nobody else may read (+716 the signal; +736 and +772: the memory is being changed)
    Call(ctx, base, signal_take_all_places, cache + 716);
    Store8(cache + 736, 1);
    Store8(cache + 772, 1);
    Call(ctx, base, resource_loader_drop_wish_list, cache);
    Call(ctx, base, waiting_jobs_cancel, cache, 1u);
    Call(ctx, base, stream_cache_make_room, memory, size);
    Call(ctx, base, block_store_compact, memory);
    const uint32_t pages = Load32(cache + 20);
    uint32_t end = 0;
    // Where does the last block end? 24 bytes for each {.., +4 where it begins, +8 how large it is}, counted in pages
    if (Load32(pages + 72) != kNone)
    {
        const uint32_t last = Load32(pages + 76);
        const uint32_t blocks = Load32(Load32(pages + 112) + 68);
        const uint32_t lastOffset = uint32_t(uint16_t(last)) * 24;
        const uint32_t lastBlock = lastOffset + blocks;
        end = Load32(lastBlock + 8) + Load32(lastBlock + 4);
    }
    // Give the rest back
    Call(ctx, base, block_store_resize, cache + 12, ShiftLeft(end, Load32(pages + 60)));
    // All that has moved has to be found at its new place
    Call(ctx, base, resources_need_all_ready, cache + 108, cache + 208);
    Call(ctx, base, resource_changes_begin_view, cache);
    const uint32_t done = Call(ctx, base, signal_release_as_often_as_needed, cache + 716);
    Store8(cache + 736, 0);
    Store8(cache + 772, 0);
    return done;
})

// Clears the large lists that say which data each part of the level needs.
//   In:  r3 the lists
//   Out: r3 = the address of the last part
// (name unconfirmed)
H3_REPLACE_INT(8221DFE0, page_lists_clear, {
    const uint32_t lists = ctx.r3.u32;
    GuestFrame frame(ctx, base, 32);
    Store32(lists + 163848, 0);
    Store32(lists + 163844, 0);
    Store32(lists + 163856, 0);
    Store32(lists + 163852, 0);
    Store32(lists + 163864, 0);
    Store32(lists + 163860, 0);
    Store32(lists + 163872, 0);
    Store32(lists + 163868, 0);
    Store32(lists, 0);
    // Begin with everything 0
    Call(ctx, base, memory_fill, lists + 0x20004, 0u, 0x4000u);
    Call(ctx, base, memory_fill, lists + 0x24004, 0xFFFFu, 0x4000u);
    Store32(lists + 163876, 0);
    Call(ctx, base, memory_fill, lists + 0x30028, 0u, 4096u);
    const uint32_t lastPart = lists + 0x31028;
    Call(ctx, base, memory_fill, lastPart, 0xFFFFu, 4096u);
    // How many places are used in the tables that follow
    Store32(lists + 565300, 0);
    Store32(lists + 270384, 0);
    Store32(lists + 712760, 0);
    Store32(lists + 778300, 0);
    // Four notes that one of the tables was full
    Store8(lists + 778308, 0);
    Store8(lists + 778309, 0);
    Store8(lists + 778310, 0);
    Store8(lists + 778311, 0);
    return lastPart;
})

// Looks for an entry whose list contains everything that another entry's list has.
//   In:  r3 the lists
//        r4 index: the entry
//   Out: r3 = the other entry with its number, the entry itself if there is none, kNone if it is empty
// (name unconfirmed)
H3_REPLACE_INT(8221E378, page_lists_find_wider, {
    const uint32_t lists = ctx.r3.u32, index = ctx.r4.u32;
    // 8 bytes for each entry {a number that tells old from new, +2 how many members, +4 where they begin}. The members of all entries stand in one
    // table
    constexpr uint32_t kEntries = 270388, kMembers = 0x32030, kEntryCount = 565300;
    const uint32_t entry = ((index << 3) & 0x7FFF8) + lists + kEntries, count = Load16(entry + 2);
    if (count == 0)
        return kNone;
    const auto Member = [&](uint32_t ofEntry, uint32_t which) { return Load32(lists + kMembers + (Load32(ofEntry + 4) + which) * 4); };
    // Does an entry have each member of the first one, in any order?
    const auto HasAll = [&](uint32_t other) {
        for (uint32_t i = 0; i < count; ++i)
        {
            const uint32_t wanted = Member(entry, i);
            bool isThere = false;
            for (uint32_t k = 0; k < count && !isThere; ++k)
                isThere = Member(other, k) == wanted;
            if (!isThere)
                return false;
        }
        return true;
    };
    // Look at all other lists that are as long
    const uint32_t entryCount = Load32(lists + kEntryCount);
    for (uint32_t i = 0; int32_t(i) < int32_t(entryCount); ++i)
    {
        const uint32_t other = lists + kEntries + i * 8;
        // Its full number: the lower half is the place, the upper half tells old from new
        if (Load16(other + 2) == count && Load32(other + 4) != Load32(entry + 4) && HasAll(other))
            return Load16(other) << 16 | i;
    }
    return index;
})

// Adds something to the list of an entry, or to that of a part of the level.
//   In:  r3 the lists
//        r4 part: the part of the level, or kNone
//        r5 index: the entry, or kNone
//        r6 what: what to add, or kNone
//        r7 kind: handed on
// (name unconfirmed)
H3_REPLACE_INT(8221E498, page_lists_add, {
    const uint32_t lists = ctx.r3.u32, part = ctx.r4.u32, index = ctx.r5.u32, what = ctx.r6.u32, kind = ctx.r7.u32;
    if (what == kNone)
        return lists;
    if (index != kNone)
    {
        const uint32_t offset = index << 3;
        // 8 bytes for each entry {.., +270390 how many members, +270392 where they begin}
        const uint32_t entry = (offset & 0x7FFF8) + lists;
        Call(ctx, base, pair_list_add, lists, Load32(entry + 270392), entry + 0x42036, what, kind);
        return lists;
    }
    if (part == kNone)
        return lists;
    const uint32_t partOffset = part << 3;
    const uint32_t partAt = partOffset + lists;
    // This part has no list yet: it begins at the end
    if (Load16(partAt + 712770) == 0xFFFF)
        Store16(partAt + 712770, Load32(lists + 270384));
    Call(ctx, base, pair_list_add, lists, SignedShort(partAt + 712770), partAt + 0xAE040, what, kind);
    return lists;
})

// Does nothing.
H3_REPLACE_INT(8221E508, page_lists_do_nothing, {
    return ctx.r3.u32;
})

// Is called for each thing that a part of the level needs: adds it to the list.
//   In:  r3 visitor: {.., +4 the lists, +8 the part of the level}
//        r4 index: the entry
//        r5 what: what to add
//   Out: r3 = always 1, to go on
// (name unconfirmed)
H3_REPLACE_INT(8221E608, page_lists_visit_add, {
    const uint32_t visitor = ctx.r3.u32, index = ctx.r4.u32, what = ctx.r5.u32;
    GuestFrame frame(ctx, base, 16);
    Call(ctx, base, page_lists_add, Load32(visitor + 4), Load32(visitor + 8), index, what, 1u);
    return 1;
})

// Adds a page to a list, if it isn't in there.
//   In:  r3 the lists
//        r4 start: where the list begins
//        r5 countAt: the number of pages in it; grows
//        r6 the page
//   Out: r3 = 1 if it was added
// (name unconfirmed)
H3_REPLACE_INT(8221EA38, page_lists_add_page, {
    const uint32_t lists = ctx.r3.u32, start = ctx.r4.u32, countAt = ctx.r5.u32, page = ctx.r6.u32;
    const uint32_t count = Load16(countAt);
    const uint32_t firstIndex = start + 0x2280E;
    const uint32_t firstOffset = firstIndex << 2;
    // All lists stand in one table, from +0x8A038 on (0x2280E * 4)
    const uint32_t first = firstOffset + lists;
    uint32_t pageAt = first;
    const uint32_t size = std::rotl(count, 2);
    const uint32_t end = size + first;
    if (first != end)
    {
        do
        {
            if (Load32(pageAt) == page)
                break;
            pageAt = pageAt + 4;
        } while (pageAt != end);
    }
    if (pageAt != end)
        return 0;
    // Not in the list: it goes to the end of the table, so only the last list can grow
    if (Load32(lists + 712760) != 0x9000)
    {
        const uint32_t used = Load32(lists + 712760);
        Store32(lists + 712760, used + 1);
        Store32((used << 2) + lists + 0x8A038, page);
        Store16(countAt, uint32_t(Load16(countAt)) + 1);
        return 1;
    }
    // All 36,864 places are used; note that
    Store8(lists + 778310, 1);
    if (Load8(lists + 778306) == 0)
    {
        Store8(lists + 778306, 1);
        return 0;
    }
    return 0;
})

// Tells which kinds of surfaces (metal, sand, ..) a shader stands for. Most shaders name one, those for the ground name four.
//   In:  r3 tag: the shader's tag
//        r4 listToFill: {how many fit into the list, where it is}, both in one register
//   Out: r3 = how many were found
// (name unconfirmed)
H3_REPLACE_INT(8221EEE0, shader_tag_get_surface_kinds, {
    const h3::native::Whole listToFill{ ctx.r4.u64 };  // both numbers, so all 64 bits
    const uint32_t tag = ctx.r3.u32;
    GuestFrame frame(ctx, base, 32);
    Store32(frame.Address(0), 0);
    if (tag != kNone)
    {
        // The kind of the tag, as four letters in one number
        const uint32_t kind = Load32(((SignedShort((Signed16(tag) << 3) + Load32(kTagAddresses))) << 4)
            + Load32(Load32(kTagTable) + 4));
        // 0x726D6867 is "rmhg" (halogram); with less than that: "rmcs" (custom), "rmct" (cortana), "rmfl" (foliage)
        if (kind <= 0x726D6867)
        {
            const uint32_t kindNumber = kind + 0x8D929C8D;
            if (kind == 0x726D6867 || kindNumber == 0 || kindNumber == 1 || kindNumber == 761)
                Call(ctx, base, surface_kind_list_add, Load32(TagData(tag) + 64), listToFill, frame.Address(0));
        }
        else
        {
            const uint32_t kindNumber = kind + 0x8D928C98;
            // "rmsh" (an ordinary shader) and "rmsk" (skin): +64 is the name of the kind of surface
            if (kindNumber == 0 || kindNumber == 3)
            {
                Call(ctx, base, surface_kind_list_add, Load32(TagData(tag) + 64), listToFill, frame.Address(0));
            }
            else if (kindNumber == 266)
            {
                // "rmtr" (the ground) mixes four, with a name for each
                const uint32_t thing = TagData(tag);
                Call(ctx, base, surface_kind_list_add, Load32(thing + 64), listToFill, frame.Address(0));
                Call(ctx, base, surface_kind_list_add, Load32(thing + 68), listToFill, frame.Address(0));
                Call(ctx, base, surface_kind_list_add, Load32(thing + 72), listToFill, frame.Address(0));
                Call(ctx, base, surface_kind_list_add, Load32(thing + 76), listToFill, frame.Address(0));
            }
        }
    }
    return Load32(frame.Address(0));
})

// Hands on the shaders of all parts of a mesh.
//   In:  r3 collector: gets them: an object with functions
//        r4 the shapes: {.., +8 the meshes}
//        r5 the shaders: {how many, where}
//        r6 mesh: which mesh, or kNone
//   Out: r3 = what the last function leaves
// (name unconfirmed)
H3_REPLACE_INT(8221EFE8, collector_add_mesh_shaders, {
    const uint32_t collector = ctx.r3.u32, shapes = ctx.r4.u32, shaders = ctx.r5.u32, mesh = ctx.r6.u32;
    GuestFrame frame(ctx, base, 48);
    if (mesh == kNone)
        return collector;
    // 76 bytes for each mesh {+0 how many parts, +4 the parts (16 bytes, first the number of the shader), .., +52 and +56 meshes
    // that stand in it many times}
    const uint32_t meshes = Load32(shapes + 8);
    const uint32_t offset = mesh * 76;
    const uint32_t meshEntry = offset + meshes;
    if (int32_t(Load32(meshEntry)) <= 0)
        return collector;
    uint32_t lastResult = collector;
    for (uint32_t part = 0; int32_t(part) < int32_t(Load32(meshEntry)); ++part)
    {
        const uint32_t itemOffset = part * 16;
        const uint32_t shaderNumber = SignedShort(Load32(meshEntry + 4) + itemOffset);
        if (shaderNumber == kNone)
            continue;
        const uint32_t shader = Load32(shaderNumber * 36 + Load32(shaders + 4) + 12);
        // 36 bytes for each shader, its tag is at +12
        if (shader != kNone)
        {
            // Function 5 takes it
            lastResult = CallMethod(ctx, base, collector, 20, shader, shaders);
        }
    }
    return lastResult;
})

// Hands on the shaders of the meshes that stand in a mesh many times ("instances").
//   In:  r3 collector: gets them: an object with functions
//        r4 the shapes: {.., +8 the meshes}
//        r5 the shaders: {how many, where}
//        r6 mesh: which mesh, or kNone
// (name unconfirmed)
H3_REPLACE_INT(8221F088, collector_add_instanced_mesh_shaders, {
    const uint32_t collector = ctx.r3.u32, shapes = ctx.r4.u32, shaders = ctx.r5.u32, mesh = ctx.r6.u32;
    GuestFrame frame(ctx, base, 64);
    // Only meshes that hold others have something in this list
    if (mesh == kNone)
        return collector;
    const uint32_t meshes = Load32(shapes + 8);
    const uint32_t offset = mesh * 76;
    const uint32_t meshEntry = offset + meshes;
    if (int32_t(Load32(meshEntry + 52)) <= 0)
        return collector;
    // 16 bytes for each of them; the first two say which mesh it is
    for (uint32_t instance = 0; int32_t(instance) < int32_t(Load32(meshEntry + 52)); ++instance)
    {
        const uint32_t instanceOffset = instance * 16;
        Call(ctx, base, collector_add_mesh_shaders, collector, shapes, shaders, uint32_t(Load16(Load32(meshEntry + 56) + instanceOffset)));
    }
    return ctx.r3.u32;
})

// Sets a bit in a row of bits, unless the number is kNone.
//   In:  r3 bits: the row; begins at +4
//        r4 index: which bit
// (name unconfirmed)
H3_REPLACE_INT(8221F6E0, bits_set_if_valid, {
    const uint32_t bits = ctx.r3.u32, index = ctx.r4.u32;
    if (int16_t(index) == -1)
        return ctx.r3.u32;
    // 32 bits in each word
    const uint32_t word = uint32_t(int16_t(index) >> 5);
    const uint32_t wordOffset = word << 2;
    const uint32_t words = bits + 4;
    Store32(wordOffset + words, (ShiftBit(Signed16(index) & 0x1F)) | Load32(wordOffset + words));
    return ctx.r3.u32;
})

// Puts the marks of a whole list of resource lists together: what is marked in one of them is marked in the result.
//   In:  r3 marks: gets the marks {see bit_masks_merge}
//        r4 list: {how many, where}, 120 bytes each
//   Out: r3 = the marks, as they came
// (name unconfirmed)
H3_REPLACE_INT(82220028, bit_masks_merge_list, {
    const uint32_t marks = ctx.r3.u32, list = ctx.r4.u32;
    GuestFrame frame(ctx, base, 16);
    // Nothing to add: the marks stay
    if (int32_t(Load32(list)) <= 0)
        return marks;
    for (uint32_t entry = 0; int32_t(entry) < int32_t(Load32(list)); ++entry)
    {
        const uint32_t offset = entry * 120;
        // Each entry is worked into the state
        Call(ctx, base, bit_masks_merge, marks, Load32(list + 4) + offset);
    }
    return marks;
})

// Finds out where something is whose place is packed into one number: the highest three bits say from where it counts.
//   In:  r3 resolver: an object with functions
//        r4 which: what to look for
//        r5 third: handed on
//   Out: r3 = the place, 0 if the kind isn't known
// (name unconfirmed)
H3_REPLACE_INT(82220168, packed_address_unpack, {
    // Handed on with all 8 bytes, because two numbers may be packed in one (an address and a size)
    const h3::native::Whole wholeThird{ctx.r5.u64};
    const h3::native::Whole wholeWhich{ctx.r4.u64};
    const uint32_t resolver = ctx.r3.u32;
    // Handed on with all 8 bytes, because two numbers may be packed in one (an address and a size)
    const h3::native::Whole wholeResolver{ctx.r3.u64};
    GuestFrame frame(ctx, base, 48);
    CallIndirect(ctx, base, Load32(Load32(resolver) + 4), frame.Address(0), wholeResolver, wholeWhich);
    CallIndirect(ctx, base, Load32(Load32(resolver)), frame.Address(8), wholeResolver, wholeWhich, wholeThird);
    const uint32_t packed = Load32(frame.Address(0));
    uint32_t place = packed & 0x1FFFFFFF;
    const uint32_t kind = packed >> 29;
    if (kind == 0)
        return place;
    if (kind == 1)
        return (packed & 0x1FFFFFFF) + Load32(frame.Address(8));
    return 0;
})

// Writes a short text with 7 bits for each letter, if it has only plain letters, digits and a few signs; otherwise nothing but an end.
//   In:  r3 stream: where to write
//        r5 the text
//        r6 size: how many letters at most
// (name unconfirmed)
H3_REPLACE_INT(82220330, bits_write_name, {
    constexpr uint32_t kBitsPerLetter = 7, kRanges = 6;
    const uint32_t stream = ctx.r3.u32, text = ctx.r5.u32, size = ctx.r6.u32;
    GuestFrame frame(ctx, base, 48);
    // +48 counts all bits. (The original counts the full size as soon as there is one letter)
    Store32(stream + 48, Load32(stream + 48) + (size == 0 || Load16(text) == 0 ? 1 : size) * kBitsPerLetter);

    // Six ranges of letters are allowed {first letter, last letter}, one byte each. Each letter gets a number: first come all of the first
    // range, then those of the second, and so on. kNone if it is in no range
    const auto NumberOf = [](uint32_t letter) {
        uint32_t before = 0;
        for (uint32_t range = 0; range < kRanges; ++range)
        {
            const uint32_t first = Signed8(Load8(kLetterRanges + range * 2)), last = Signed8(Load8(kLetterRanges + range * 2 + 1));
            if (int32_t(letter) >= int32_t(first) && int32_t(letter) <= int32_t(last))
                return uint32_t(uint16_t(letter - first + before));
            before += last - first + 1;
        }
        return kNone;
    };
    bool isPlain = true;
    for (uint32_t i = 0; int32_t(i) < int32_t(size); ++i)
    {
        const uint32_t letter = Load16(text + i * 2);
        if (NumberOf(letter) == kNone)
            isPlain = false;
        if (letter == 0)
            break;
    }
    if (!isPlain)
    {
        // Only an end: the reader gets no name
        Call(ctx, base, bitstream_write_bits, stream, 0u, kBitsPerLetter);
        return stream;
    }
    for (uint32_t i = 0; int32_t(i) < int32_t(size); ++i)
    {
        const uint32_t number = NumberOf(Load16(text + i * 2));
        Call(ctx, base, bitstream_write_bits, stream, number, kBitsPerLetter);
        // The end of the text was written, too
        if (number == 0)
            break;
    }
    return stream;
})

// Makes two directions that stand at right angles to a direction and to each other.
//   In:  r3 the direction
//        r4 side1: gets the first
//        r5 side2: gets the second
//   Out: r3 = the same as argument 3
// (name unconfirmed)
H3_REPLACE_INT(822204F8, direction_make_side_axes, {
    const uint32_t direction = ctx.r3.u32, side1 = ctx.r4.u32, side2 = ctx.r5.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 32);
    // Take the axis of the world, x or y, that is further away from the direction. The first side is the cross product with it. (That is where all
    // the
    // multiplications with 0 come from. They stay, because they decide how the result is rounded)
    const double x = Real(direction), y = Real(direction + 4), z = Real(direction + 8), zero = Real(kZero);
    const double x0 = Single(x * zero), y0 = Single(y * zero), z0 = Single(z * zero);
    if (std::fabs(Single(Single(y * zero + x) + z0)) < std::fabs(Single(Single(x0 + z0) + y)))
        WriteVector(side1, { Single(y * zero - z0), Single(z - x0), Single(x0 - y) });
    else
        WriteVector(side1, { Single(z - y0), -Single(z * zero - x0), Single(y0 - x) });
    Call(ctx, base, vector3d_normalize, side1);
    // The second side is at right angles to both
    WriteVector(side2, Cross(ReadVector(direction), ReadVector(side1)));
    Call(ctx, base, vector3d_normalize, side2);
    return side2;
})

// Works out by which angle an object is turned around its "up" direction.
//   In:  r3 forward: where its front looks
//        r4 up: its "up" direction
//   Out: f1 = the angle
// (name unconfirmed)
H3_REPLACE_DOUBLE(822205E8, direction_get_turn, {
    const uint32_t forward = ctx.r3.u32, up = ctx.r4.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 48);
    Call(ctx, base, direction_make_side_axes, up, frame.Address(0), frame.Address(16));
    const double forwardZ = Real(forward + 8);
    const double forwardX = Real(forward);
    const double forwardY = Real(forward + 4);
    // How far the front points along each of the two side axes ..
    ctx.f1.f64 = Single(forwardY * Real(frame.Address(20))
        + (Single(forwardX * Real(frame.Address(16)) + Single(forwardZ * Real(frame.Address(24))))));
    ctx.f2.f64 = Single(forwardY * Real(frame.Address(4))
        + (Single(forwardX * Real(frame.Address(0)) + Single(forwardZ * Real(frame.Address(8))))));
    // .. gives the angle
    Call(ctx, base, game_atan2);
    const double angle = ctx.f1.f64;
    return Single(angle);
})

// Writes how an object is turned with few bits: one bit if it stands upright, otherwise 19 bits for "up", and 8 bits for the angle.
//   In:  r3 stream: where to write
//        r5 forward: where its front looks
//        r6 up: its "up" direction
// (name unconfirmed)
H3_REPLACE_INT(822208B0, bits_write_axes, {
    constexpr uint32_t kMinusHalfTurn = 0x82000C20, kNearly = 0x8202490C, kHalfTurn = 0x82024F00;
    const uint32_t stream = ctx.r3.u32, forward = ctx.r5.u32, up = ctx.r6.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 80);
    const double nearly = Real(kNearly);
    if (std::fabs(Real(up)) < nearly && std::fabs(Real(up + 4)) < nearly && std::fabs(Single(Real(up + 8) - Real(kOne))) < nearly)
    {
        // It stands upright: one bit
        Call(ctx, base, bitstream_write_bool, stream, 1u);
        Store32(frame.Address(0), Load32(kUpX));
        const uint32_t upZ = Load32(kUpZ);
        Store32(frame.Address(4), Load32(kUpY));
        Store32(frame.Address(8), upZ);
    }
    else
    {
        const uint32_t packedUp = Call(ctx, base, vector3d_pack_19_bits, up);
        Call(ctx, base, bitstream_write_bool, stream, 0u);
        Call(ctx, base, bitstream_write_bits, stream, packedUp, 19u);
        // Use the packed direction from here on, as the reader will
        Call(ctx, base, vector3d_unpack_19_bits, packedUp, frame.Address(0));
    }
    const double halfTurn = Real(kHalfTurn);
    const double minusHalfTurn = Real(kMinusHalfTurn);
    const uint32_t turn = Call(ctx, base, direction_get_turn, forward, frame.Address(0));
    const double angle = ctx.f1.f64;
    ctx.f1.f64 = angle;
    ctx.f2.f64 = minusHalfTurn;
    ctx.f3.f64 = halfTurn;
    // 256 steps for a full turn
    const uint32_t packedAngle = Call(ctx, base, real_quantize, turn, 0u, 0u, 8u, 1u, 0u);
    Call(ctx, base, bitstream_write_bits, stream, packedAngle, 8u);
    Store32(stream + 48, Load32(stream + 48) + 8);
    return stream;
})

// Reads a text with 16 bits for each letter.
//   In:  r3 stream: where to read
//        r5 out: gets the text
//        r6 size: how many letters fit there
//   Out: r3 = the last letter read
// (name unconfirmed)
H3_REPLACE_INT(822209D0, bits_read_text_16, {
    const uint32_t stream = ctx.r3.u32, out = ctx.r5.u32, size = ctx.r6.u32;
    GuestFrame frame(ctx, base, 48);
    if (int32_t(size) > 0)
    {
        for (uint32_t letter = 0; int32_t(letter) < int32_t(size); ++letter)
        {
            // Read it from the message, each number with as many bits as it was written with
            const uint32_t letterNow = Call(ctx, base, bitstream_read_bits, stream, 16u);
            Store16(out + letter * 2, uint32_t(uint16_t(letterNow)));
            if (uint32_t(uint16_t(letterNow)) == 0)
            {
                if (int32_t(letter) < int32_t(size))
                    return letterNow;
                Store16((size << 1) + out - 2, 0);
                // It was too long: note that the message is broken
                Store8(stream + 20, 1);
                return letterNow;
            }
        }
    }
    Store16((size << 1) + out - 2, 0);
    Store8(stream + 20, 1);
    return ctx.r3.u32;
})

// Reads a short text with 7 bits for each letter; the opposite of the function that writes it.
//   In:  r3 stream: where to read
//        r5 out: gets the text
//        r6 size: how many letters fit there
//   Out: r3 = the last number read
// (name unconfirmed)
H3_REPLACE_INT(82220A50, bits_read_name, {
    const uint32_t stream = ctx.r3.u32, out = ctx.r5.u32, size = ctx.r6.u32;
    constexpr uint32_t kRanges = 6;
    GuestFrame frame(ctx, base, 64);
    // 7 bits for each letter; six ranges of letters {the first one, the last one} stand for the 128 numbers
    const auto Letter = [&](uint32_t code) {
        uint32_t before = 0;
        for (uint32_t i = 0; i < kRanges; ++i)
        {
            const uint32_t first = Signed8(Load8(kLetterRanges + i * 2)), letters = Signed8(Load8(kLetterRanges + i * 2 + 1)) - first + 1;
            if (int32_t(code - before) < int32_t(letters))
                return (first + code - before) & 0xFFFF;
            // Not in this range: count its letters, and look in the next one
            before += letters;
        }
        // No range has this number: it stays as it is
        return code;
    };
    uint32_t lastRead = stream;
    for (uint32_t i = 0; int32_t(i) < int32_t(size); ++i)
    {
        lastRead = Call(ctx, base, bitstream_read_bits, stream, 7u);
        const uint32_t letter = Letter(lastRead & 0xFFFF);
        Store16(out + i * 2, letter);
        // The end of the text
        if (letter == 0)
            return lastRead;
    }
    // It ends with a 0 in any case; if there was none, the message is broken
    Store16(out + size * 2 - 2, 0);
    Store8(stream + 20, 1);
    return lastRead;
})

// Reads how an object is turned; the opposite of the function that writes it.
//   In:  r3 stream: where to read
//        r5 forward: gets where its front looks
//        r6 up: gets its "up" direction
//   Out: r3 = what the last function leaves
// (name unconfirmed)
H3_REPLACE_INT(82220C70, bits_read_axes, {
    constexpr uint32_t kMinusHalfTurn = 0x82000C20, kHalfTurn = 0x82024F00;
    const uint32_t stream = ctx.r3.u32, forward = ctx.r5.u32, up = ctx.r6.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 32);
    // One bit: does it stand upright?
    const uint32_t isUpright = Call(ctx, base, bitstream_read_bool, stream);
    if (True(isUpright))
    {
        Store32(up, Load32(kUpX));
        Store32(up + 4, Load32(kUpY));
        Store32(up + 8, Load32(kUpZ));
        const uint32_t packedAngle = Call(ctx, base, bitstream_read_bits, stream, 8u);
        ctx.f1.f64 = Real(kMinusHalfTurn);
        ctx.f2.f64 = Real(kHalfTurn);
        Call(ctx, base, real_dequantize, packedAngle, 0u, 0u, 8u, 1u);
        const double angle = ctx.f1.f64;
        ctx.f1.f64 = angle;
        return Call(ctx, base, direction_from_up_and_angle, up, 0u, forward);
    }
    // Else 19 bits say where "up" is
    const uint32_t packedUp = Call(ctx, base, bitstream_read_bits, stream, 19u);
    Call(ctx, base, vector3d_unpack_19_bits, packedUp, up);
    // In both cases 8 bits for the angle around it
    const uint32_t packedAngle = Call(ctx, base, bitstream_read_bits, stream, 8u);
    ctx.f1.f64 = Real(kMinusHalfTurn);
    ctx.f2.f64 = Real(kHalfTurn);
    Call(ctx, base, real_dequantize, packedAngle, 0u, 0u, 8u, 1u);
    const double angle = ctx.f1.f64;
    ctx.f1.f64 = angle;
    return Call(ctx, base, direction_from_up_and_angle, up, 0u, forward);
})

// Tells whether two ways of being turned are the same after packing, so that nothing needs to be sent.
//   In:  r3 forward1: where the front looks, the first
//        r4 up1: "up", the first
//        r5 forward2: where the front looks, the second
//        r6 up2: "up", the second
//   Out: r3 = 1 or 0
// (name unconfirmed)
H3_REPLACE_INT(82221030, axes_are_same_when_packed, {
    const uint32_t forward1 = ctx.r3.u32, up1 = ctx.r4.u32, forward2 = ctx.r5.u32, up2 = ctx.r6.u32;
    constexpr uint32_t kMinusHalfTurn = 0x82000C20, kHalfTurn = 0x82024F00;  // -3.14159 and 3.14159
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 64);
    if (!True(Call(ctx, base, vector3d_equal_when_packed, up1, up2)))
        return 0;
    // Both angles around the same "up"
    Call(ctx, base, direction_get_turn, forward1, up1);
    const double firstTurn = ctx.f1.f64;
    Call(ctx, base, direction_get_turn, forward2, up1);
    const double secondTurn = ctx.f1.f64;
    // Do they give the same of the 256 steps (8 bits)?
    ctx.f1.f64 = firstTurn;
    ctx.f2.f64 = secondTurn;
    ctx.f3.f64 = Real(kMinusHalfTurn);
    ctx.f4.f64 = Real(kHalfTurn);
    return Call(ctx, base, fractions_are_same_when_packed, 0u, 0u, 0u, 0u, 8u, 1u, 1u);
})

// Tells whether an entry of a list of stored things has something behind it.
//   In:  r3 item: the entry
//   Out: r3 = 1 or 0
// (name unconfirmed)
H3_REPLACE_INT(82221998, stored_item_is_there, {
    const uint32_t item = ctx.r3.u32;
    return (Load32(item + 8) != kNone ? 1u : 0u);
})

// Tells which kind of stored file an entry is.
//   In:  r3 item: the entry
//   Out: r3 = the kind
// (name unconfirmed)
H3_REPLACE_INT(822219B0, stored_item_get_kind, {
    const uint32_t item = ctx.r3.u32;
    return Load32(item + 16);
})

// Sets the name of an entry, at most 15 letters.
//   In:  r3 item: the entry
//        r4 text: the name
H3_REPLACE_INT(822219B8, stored_item_set_name, {
    const uint32_t item = ctx.r3.u32, text = ctx.r4.u32;
    CopyText(item + 32, text, 16);
    return item;
})

// Sets the description of an entry, at most 127 letters.
//   In:  r3 item: the entry
//        r4 text: the description
H3_REPLACE_INT(82221A38, stored_item_set_description, {
    const uint32_t item = ctx.r3.u32, text = ctx.r4.u32;
    CopyText(item + 64, text, 128);
    return item;
})

// Gives the address of an entry's name.
//   In:  r3 item: the entry
//   Out: r3 = the address
H3_REPLACE_INT(82221AB8, stored_item_get_name, {
    const uint32_t item = ctx.r3.u32;
    return item + 32;
})

// Gives the address of an entry's description.
//   In:  r3 item: the entry
//   Out: r3 = the address
H3_REPLACE_INT(82221AC0, stored_item_get_description, {
    const uint32_t item = ctx.r3.u32;
    return item + 64;
})

// Gives the text of an entry with one byte for each letter.
//   In:  r3 item: the entry: an object with functions
//        r4 out: gets the text
//        r5 size: how many letters fit there
//   Out: r3 = the same as argument 2
// (name unconfirmed)
H3_REPLACE_INT(82221AC8, stored_item_get_name_short, {
    const uint32_t item = ctx.r3.u32, out = ctx.r4.u32, size = ctx.r5.u32;
    GuestFrame frame(ctx, base, 32);
    const uint32_t text = CallMethod(ctx, base, item, 20);
    Call(ctx, base, string16_to_utf8, text, out, size);
    return out;
})

// Gives the first of three marks of an entry.
//   In:  r3 item: the entry
//   Out: r3 = the mark
// (name unconfirmed)
H3_REPLACE_INT(82221B20, stored_item_get_mark_1, {
    const uint32_t item = ctx.r3.u32;
    return uint32_t(Load8(item + 20));
})

// Tells whether the file of an entry is damaged (the second of three marks).
//   In:  r3 item: the entry
//   Out: r3 = 1 or 0
// (name unconfirmed)
H3_REPLACE_INT(82221B28, stored_item_get_mark_2, {
    const uint32_t item = ctx.r3.u32;
    return uint32_t(Load8(item + 21));
})

// Gives the third of three marks of an entry.
//   In:  r3 item: the entry
//   Out: r3 = the mark
// (name unconfirmed)
H3_REPLACE_INT(82221B30, stored_item_get_mark_3, {
    const uint32_t item = ctx.r3.u32;
    return uint32_t(Load8(item + 22));
})

// Tells how much memory the list of stored pictures wants in each kind of level: only the menu needs some.
//   In:  r4 stage: the kind of level
//        r5 out: {1 if it wants some, how much}
H3_REPLACE_INT(82221B38, picture_list_get_wish, {
    const uint32_t stage = ctx.r4.u32, out = ctx.r5.u32;
    // 1 is the menu: 600 KB for one large picture
    if (stage == 1)
    {
        Store32(out, 1);
        Store32(out + 4, 0x96000);
        return ctx.r3.u32;
    }
    Store32(out + 4, 0);
    Store32(out, 0);
    return ctx.r3.u32;
})

// Waits for the reading of a picture, and gives its memory back.
//   Out: r3 = what the last function leaves
// (name unconfirmed)
H3_REPLACE_INT(82221B68, picture_list_stop, {
    GuestFrame frame(ctx, base, 32);
    const uint32_t list = Load32(kPictureList);
    // The reading may still go on in the background, and it writes into that memory
    Call(ctx, base, wait_until_done, list + 0x8CB8, kWaitTimes, 1u);
    Call(ctx, base, picture_list_let_go, list);
    // +36040 where a large picture is loaded to, +36056 which one it is, +36060 whether it is there
    const uint32_t memory = Load32(list + 36040);
    Store32(list + 36056, Load32(list + 36052));
    Store8(list + 36060, 0);
    if (memory != 0)
    {
        Call(ctx, base, big_memory_release, 2u, memory);
        Store32(list + 36040, 0);
    }
    const uint32_t done = Call(ctx, base, picture_list_forget_shown, list);
    Store8(list, 0);
    return done;
})

// Makes an empty entry for the list of pictures.
//   In:  r3 line: the memory for it, 720 bytes
// (name unconfirmed)
H3_REPLACE_INT(82221C08, picture_line_make, {
    constexpr uint32_t kNoText = 0x82000A74, kPictureLineFunctions = 0x820567F4;
    const uint32_t line = ctx.r3.u32;
    GuestFrame frame(ctx, base, 32);
    Call(ctx, base, listed_file_construct, line, kNone, kNoText, kNoText, kNone, kNone);
    Store32(line + 400, kNone);
    // It is a stored thing of a special kind: +404 its file, +712 which line of the menu shows it
    Store32(line, kPictureLineFunctions);
    // Begin with everything 0
    Call(ctx, base, memory_fill, line + 404, 0u, 272u);
    Store32(line + 712, kNone);
    return line;
})

// Opens the list of a player's stored pictures, with room for 50. If it is open already, only counts one more user.
//   In:  r3 controller: whose pictures
//   Out: r3 = the list, or 0
// (name unconfirmed)
H3_REPLACE_INT(82221D70, picture_list_open, {
    constexpr uint32_t kMayHavePictures = 0x82806464;
    const uint32_t controller = ctx.r3.u32;
    GuestFrame frame(ctx, base, 64);
    if (Load8(kMayHavePictures + controller * 72) == 0)
        return 0;
    const uint32_t list = Load32(kPictureList);
    // Not without a place to store things. Is it the first user?
    if (list == 0)
    {
        // Take memory for it; without memory it is left out
        const uint32_t newList = Call(ctx, base, menu_memory_allocate, 0x8E08u);
        if (newList == 0)
            return 0;
        Store8(newList, 0);
        Store32(newList + 4, 0);
        for (uint32_t i = 0; i < 50; ++i)
            Call(ctx, base, picture_line_make, newList + 8 + i * 720);
        Store32(kPictureList, newList);
        // +36008 how many pictures, +36012 what goes on (0 nothing), +36016 the work in the background, +36028 whose pictures
        Store32(newList + 36008, 0);
        Store32(newList + 36012, 0);
        Store32(newList + 36016, kNone);
        Store32(newList + 36020, 0);
        Store32(newList + 36024, 1);
        Store32(newList + 36028, controller);
        Store8(newList + 36032, 0);
        Store32(newList + 36036, kNone);
        Store32(newList + 4, Load32(newList + 4) + 1);
        return newList;
    }
    // Somebody else's pictures: the original gives the list all the same, without counting
    if (Load32(list + 36028) != controller)
        return list;
    Store32(list + 4, Load32(list + 4) + 1);
    return list;
})

// Takes one user of the list of pictures away; the last one throws it away.
//   Out: r3 = what the last function leaves, or the list
// (name unconfirmed)
H3_REPLACE_INT(82221EC0, picture_list_close, {
    GuestFrame frame(ctx, base, 48);
    const uint32_t list = Load32(kPictureList), usersLeft = Load32(list + 4) - 1;
    Store32(list + 4, usersLeft);
    if (usersLeft != 0)
        return list;
    // Does some work still go on in the background? Wait for it
    if (Load32(list + 36016) != kNone)
    {
        Call(ctx, base, wait_until_done, list + 0x8CB8, kWaitTimes, 1u);
        Store32(list + 36016, kNone);
    }
    // The place for the large picture
    const uint32_t memory = Load32(list + 36040);
    if (memory != 0)
    {
        Call(ctx, base, big_memory_release, 2u, memory);
        Store32(list + 36040, 0);
        Store8(list, 0);
    }
    // And the list itself
    const uint32_t done = Call(ctx, base, menu_memory_free, Load32(kPictureList));
    Store32(kPictureList, 0);
    return done;
})

// Copies an entry of the list of pictures.
//   In:  r3 out: where to put it
//        r4 line: the entry
H3_REPLACE_INT(82222208, picture_line_copy, {
    const uint32_t out = ctx.r3.u32, line = ctx.r4.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 32);
    // +8 to +22: what it is; +24 its head
    Store32(out + 8, Load32(line + 8));
    Store32(out + 12, Load32(line + 12));
    Store32(out + 16, Load32(line + 16));
    Store8(out + 20, Load8(line + 20));
    Store8(out + 21, Load8(line + 21));
    Store8(out + 22, Load8(line + 22));
    Call(ctx, base, memory_copy, out + 24, line + 24, 376u);
    Store32(out + 400, Load32(line + 400));
    // Which file it is, and who took it
    Call(ctx, base, memory_copy, out + 404, line + 404, 272u);
    // Copy 16 bytes
    for (uint32_t i = 0; i < 16; ++i)
    {
        const uint32_t byteAt = out + 676 + i;
        Store8(byteAt, Load8(line - out + byteAt));
    }
    // The date, the size, and which line shows it
    Store64(out + 696, Load64(line + 696));
    Store64(out + 704, Load64(line + 704));
    Store32(out + 712, Load32(line + 712));
    return out;
})

// Forgets which picture is shown, if nothing is being worked on.
//   In:  r3 the list
//   Out: r3 = 1 if it was possible
// (name unconfirmed)
H3_REPLACE_INT(822222D8, picture_list_forget_shown, {
    const uint32_t list = ctx.r3.u32;
    if (Load32(list + 36012) != 0)
        return 0;
    // No pictures, and none is loaded
    Store8(list + 36032, 0);
    Store32(list + 36008, 0);
    Store32(list + 36056, kNone);
    Store8(list + 36060, 0);
    return 1;
})

// Begins to load a picture of the list, or takes it at once if it is there already.
//   In:  r3 the list
//        r4 line: which picture
//   Out: r3 = 1 if it worked
// (name unconfirmed)
H3_REPLACE_INT(82222338, picture_list_begin_loading, {
    const uint32_t list = ctx.r3.u32, line = ctx.r4.u32;
    GuestFrame frame(ctx, base, 608);
    // Nothing is being loaded yet
    if (Load32(list + 36012) != 0 || Load32(list + 36016) != kNone)
        return 0;
    // Is the player still there?
    const uint32_t controller = Load32(list + 36028);
    const uint32_t controllerOffset = controller * 2512;
    const uint32_t controllerAt = controllerOffset + kConsoleUsers;
    const uint32_t isHere = Call(ctx, base, user_is_present, controllerAt);
    if (!True(isHere))
        return 0;
    // The number of the controller again
    const uint32_t offsetBack = controllerAt - kConsoleUsers;
    const uint32_t index = uint32_t(int32_t(offsetBack) / 2512);
    const uint32_t listOffset = index * 672;
    const uint32_t storedList = listOffset + kStoredFiles;
    // And their files?
    const uint32_t isUsable = Call(ctx, base, allocation_is_live, storedList);
    if (!True(isUsable))
        return 0;
    const uint32_t lineOffset = line * 720;
    const uint32_t lineBase = lineOffset + list;
    const uint32_t lineAt = lineBase + 8;
    // A picture that belongs to the game itself needn't be loaded
    const uint32_t isBuiltIn = CallIndirect(ctx, base, Load32(Load32(lineBase + 8) + 32), lineAt);
    if (!True(isBuiltIn))
    {
        // Find the file and lock it
        CallIndirect(ctx, base, Load32(Load32(lineBase + 8) + 8), lineAt, frame.Address(0), 256u);
        const uint32_t path = Call(ctx, base, file_reference_make, frame.Address(256), frame.Address(0), 0u);
        const uint32_t item = Call(ctx, base, content_catalogue_find_by_path, storedList, path);
        Store32(list + 36036, item);
        if (item == kNone)
            return 0;
        const uint32_t isLocked = Call(ctx, base, content_file_open, storedList, item, 1u);
        if (!True(isLocked))
            return 0;
        // Let the thread for files read it
        const uint32_t work = Call(ctx, base, file_read_whole_begin, frame.Address(0), Load32(list + 36040),
            Load32(list + 36044), list + 0x8CD0, 8u, 0u, list + 0x8CB4, list + 0x8CB8);
        Store32(list + 36016, work);
        if (work == kNone)
            return 0;
        Store32(list + 36012, 2);
        Store32(list + 36052, line);
        Store32(list + 36056, kNone);
        Store8(list + 36060, 0);
        return 1;
    }
    // Nothing to read: it can be shown at once
    Store32(list + 36056, line);
    Store8(list + 36060, 0);
    return 1;
})

// Begins to delete a picture of the list.
//   In:  r3 the list
//        r4 line: which picture
//   Out: r3 = 1 if it worked
// (name unconfirmed)
H3_REPLACE_INT(822225E8, picture_list_begin_deleting, {
    const uint32_t list = ctx.r3.u32, line = ctx.r4.u32;
    GuestFrame frame(ctx, base, 64);
    if (Load32(list + 36012) != 0)
        return 0;
    const uint32_t controller = Load32(list + 36028);
    const uint32_t controllerOffset = controller * 2512;
    const uint32_t controllerAt = controllerOffset + kConsoleUsers;
    const uint32_t isHere = Call(ctx, base, user_is_present, controllerAt);
    if (!True(isHere))
        return 0;
    // The number of the controller again
    const uint32_t offsetBack = controllerAt - kConsoleUsers;
    const uint32_t index = uint32_t(int32_t(offsetBack) / 2512);
    const uint32_t listOffset = index * 672;
    // 672 bytes for each user: the list of all that is stored
    const uint32_t storedList = listOffset + kStoredFiles;
    const uint32_t isUsable = Call(ctx, base, allocation_is_live, storedList);
    if (!True(isUsable))
        return 0;
    // Which of the stored files is it? 720 bytes for each picture, its file is at +412
    const uint32_t item = Call(ctx, base, content_catalogue_find_by_path, storedList, line * 720 + list + 412);
    if (item != kNone)
    {
        const uint32_t work = Call(ctx, base, stored_file_delete_begin, Load32(list + 36028), item, list + 0x8CB4,
            list + 0x8CB8);
        Store32(list + 36016, work);
    }
    if (Load32(list + 36016) != kNone)
    {
        Store32(list + 36012, 3);
        return 1;
    }
    return 0;
})

// Begins to give a picture of the list another name, or another description, or both.
//   In:  r3 the list
//        r4 line: which picture
//        r5 name: the new name, or 0
//        r6 description: the new description, or 0
//   Out: r3 = 1 if it worked
// (name unconfirmed)
H3_REPLACE_INT(822226F8, picture_list_begin_renaming, {
    constexpr uint32_t kSettingsBytes = 2512, kStoredListBytes = 672, kPictureBytes = 720, kNameLetters = 16, kDescriptionLetters = 128;
    const uint32_t list = ctx.r3.u32, line = ctx.r4.u32, name = ctx.r5.u32, description = ctx.r6.u32;
    GuestFrame frame(ctx, base, 384);
    // Only when nothing else is going on
    if (Load32(list + 36012) != 0)
        return 0;
    // No new name (+36094) and no new description (+36352) yet
    const uint32_t controller = Load32(list + 36028);
    Store8(list + 36094, 0);
    Store8(list + 36352, 0);
    if (!True(Call(ctx, base, user_is_present, kConsoleUsers + controller * kSettingsBytes)))
        return 0;
    // The list of all that this user has stored. (The original goes from the place of the user back to the number)
    const uint32_t user = uint32_t(int32_t(controller * kSettingsBytes) / int32_t(kSettingsBytes));
    const uint32_t storedList = kStoredFiles + user * kStoredListBytes;
    if (!True(Call(ctx, base, allocation_is_live, storedList)))
        return 0;
    // Copy the name and the description, because the work goes on after this function
    uint32_t nameCopy = 0, descriptionCopy = 0;
    if (name != 0)
    {
        nameCopy = list + 36062;
        CopyText(nameCopy, name, kNameLetters);
        Store8(list + 36094, 1);
    }
    if (description != 0)
    {
        descriptionCopy = list + 36096;
        CopyText(descriptionCopy, description, kDescriptionLetters);
        Store8(list + 36352, 1);
    }
    // Which file is behind this line of the list? The work itself goes on in the background
    const uint32_t picture = list + 8 + line * kPictureBytes;
    CallMethod(ctx, base, picture, 8, frame.Address(0), 256u);
    if (const uint32_t file = Call(ctx, base, content_catalogue_find_by_path, storedList, picture + 404); file != kNone)
        Store32(list + 36016, Call(ctx, base, stored_file_rename_begin, Load32(list + 36028), file, nameCopy, descriptionCopy, list + 36020,
            list + 36024));
    if (Load32(list + 36016) == kNone)
        return 0;
    // 4: a picture is being renamed
    Store32(list + 36012, 4);
    Store32(list + 36356, line);
    return 1;
})

// Hands the picture on that has been loaded, so that the menu can show it.
//   In:  r3 the list
//        r4 surface: where to put the picture, or 0
//        r5 format: and r6: only handed on
//   Out: r3 = 1 if it worked
// (name unconfirmed)
H3_REPLACE_INT(82222C78, picture_list_show_loaded, {
    const uint32_t list = ctx.r3.u32, surface = ctx.r4.u32, format = ctx.r5.u32, fourth = ctx.r6.u32;
    GuestFrame frame(ctx, base, 80);
    if (surface == 0 || Load8(list + 36060) == 0)
        return 0;
    const uint32_t line = Load32(list + 36056);
    if (int32_t(line) < 0 || line >= 50)
        return 0;
    Store32(frame.Address(0), 0);
    // The file holds several pieces; "scnd" (0x73636E64) is the picture: {its size, the picture}
    const uint32_t part = Call(ctx, base, network_message_unpack, Load32(list + 36040), Load32(list + 36044), 0x73636E64u, 1u, 0u,
        frame.Address(0));
    if (part != 0)
    {
        const uint32_t size = Load32(part);
        // Is it there as a whole?
        if ((Load32(frame.Address(0)) - 4) == size)
        {
            const uint32_t isShown = Call(ctx, base, picture_widget_load_from_memory, surface, format, part + 4, size, fourth);
            if (True(isShown))
                return 1;
        }
    }
    // It can't be read: note that at its entry
    Store8(Load32(list + 36056) * 720 + list + 29, 1);
    Store8(list + 36060, 0);
    return 0;
})

// Tells the store of memory who asks for the list of pictures.
// (name unconfirmed)
H3_REPLACE_INT(82222D88, picture_list_initialize, {
    constexpr uint32_t kPictureListMemoryOwner = 0x82761554;
    // Whoever hands out the memory looks here for its owner
    Store32(kPictureStoreUser, kPictureListMemoryOwner);
    return ctx.r3.u32;
})
