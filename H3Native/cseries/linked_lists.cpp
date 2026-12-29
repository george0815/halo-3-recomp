// Linked lists whose elements live in a data array.
//
// A list is kept as the handle of its first element. Each element has a key at +4 and the handle of the next one at
// +8; NONE ends the list. The lists seen so far record which clusters (small areas of the level) an object is in.
// H3Native/README.md explains how to read these functions; names are guesses.

#include "cseries/data_array.h"
#include "objects/call_helpers.h"
#include "replace.h"

#include <cstdint>

H3_GAME_FUNCTION(82085528, datum_delete);
H3_GAME_FUNCTION(820E3468, data_list_remove_by_key);

namespace
{
    using namespace h3::native;
    using namespace h3::native::objects::call_helpers;
    using objects::Load32;
    namespace da = h3::native::cseries::data_array;

    constexpr uint32_t kKey = 4;
    constexpr uint32_t kNext = 8;
}

// Takes one element out of a linked list and deletes it: the first one with this key. Nothing changes when there is none.
//   In:  r3 data array the elements are in; r4 address of the list's first handle; r5 the key to look for
//   Out: r3 is a leftover
// (name unconfirmed)
H3_REPLACE_INT(820E3468, data_list_remove_by_key, {
    const uint32_t array = ctx.r3.u32, head = ctx.r4.u32, key = ctx.r5.u32;
    GuestFrame frame(ctx, base, 32);
    // "link" is where the handle of the next element stands: first at the head, later in the element before
    for (uint32_t link = head; Load32(link) != kNone;)
    {
        // The low 16 bits of a handle are the element's place in the array
        const uint32_t element = Load32(array + da::kElements) + (Load32(link) & 0xFFFF) * Load32(array + da::kElementBytes);
        if (Load32(element + kKey) == key)
        {
            // Remember what comes after it, delete it, then point the one before past it
            const uint32_t next = Load32(element + kNext);
            Call(ctx, base, datum_delete, array, Load32(link));
            Store32(link, next);
            break;
        }
        link = element + kNext;
    }
    return ctx.r3.u32;
})

// Deletes a whole linked list, and everything that pointed back to its owner. Each element names, in its key, another list that has an
// entry for the owner; that entry goes too.
//   In:  r3 owner {+0 data array of the other lists, +4 data array of this list, +8 table of the other lists' first handles}; r4 the key of
//          the owner's entries; r5 address of this list's first handle, which is NONE afterwards
//   Out: r3 is a leftover
// (name unconfirmed)
H3_REPLACE_INT(820E33D0, data_list_delete_with_references, {
    const uint32_t owner = ctx.r3.u32, key = ctx.r4.u32, head = ctx.r5.u32;
    GuestFrame frame(ctx, base, 48);
    for (uint32_t handle = Load32(head); handle != kNone;)
    {
        const uint32_t array = Load32(owner + 4), element = Load32(array + da::kElements) + (handle & 0xFFFF) * Load32(array + da::kElementBytes);
        // Read everything we need from the element first, because deleting it clears it
        const uint32_t next = Load32(element + kNext);
        Store16(frame.Address(0), Load32(element + kKey));
        Call(ctx, base, datum_delete, array, handle);
        // Now find the other list that this element named, and take our entry out of it
        Call(ctx, base, data_list_remove_by_key, Load32(owner), Load32(owner + 8) + SignedShort(frame.Address(0)) * 4, key);
        handle = next;
    }
    Store32(head, kNone);
    return ctx.r3.u32;
})
