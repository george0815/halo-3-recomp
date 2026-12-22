// Going through the players at this console, and through a list.
//
// These versions keep what they want to change in "stores", and it is written at the end.
// H3Native/README.md explains how to read these functions; names are guesses.

#include "cseries/store_overlay.h"
#include "objects/object_reads.h"
#include "replace.h"

#include <cstdint>
#include <optional>

namespace
{
    namespace objects = h3::native::objects;
    using h3::native::cseries::StoreOverlay;

    constexpr uint32_t kPlayerMapping = 216;  // TLS 216: +184 + 4 user = the user's player (NONE: none)
    constexpr uint32_t kListeners = 716;      // TLS 716: 968-byte listeners, +272 the position
    constexpr int32_t kOutputUsers = 4;
    // More steps than this can't be right: then the original function handles it
    constexpr uint32_t kMaxSteps = 4096;
}

// Goes on to the next player at this console, and gives where their camera is.
//   In:  r3 cursor {+0 how many there are, +8 how many so far, +12 which one, +16 address of the camera's position}
//   Out: r3 = 1, or 0 at the end
// (name unconfirmed)
H3_REPLACE_STORES(82140890, output_user_listener_iterator_next, {
    uint32_t iterator = ctx.r3.u32;
    StoreOverlay memory(stores);
    int32_t limit = int32_t(memory.Load32(iterator + 0));
    int32_t count = int32_t(memory.Load32(iterator + 8));
    // We had all of them
    if (!(count < limit))
        return 0u;
    // One more, and on to the next user of this console
    int32_t user = int32_t(memory.Load32(iterator + 12)) + 1;
    memory.Store32(iterator + 8, uint32_t(count + 1));
    memory.Store32(iterator + 12, uint32_t(user));
    uint32_t result = 1;
    if (user < kOutputUsers)
    {
        for (uint32_t steps = 0;; steps++)
        {
            if (steps >= kMaxSteps)
                return std::nullopt;
            int32_t current = int32_t(memory.Load32(iterator + 12));
            // Is there a player at this place? If not, on to the next
            bool valid = false;
            if (current != -1)
            {
                uint32_t mapping = objects::TlsSlot(ctx, kPlayerMapping);
                valid = memory.Load32(mapping + ((uint32_t(current + 46) << 2) & 0xFFFFFFFC)) != 0xFFFFFFFF;
            }
            if (valid)
                break;
            memory.Store32(iterator + 12, uint32_t(current + 1));
            if (current + 1 >= kOutputUsers)
                break;
        }
    }
    // At the end
    if (int32_t(memory.Load32(iterator + 12)) >= kOutputUsers)
    {
        memory.Store32(iterator + 12, 0xFFFFFFFF);
        result = 0;
    }
    int32_t found = int32_t(memory.Load32(iterator + 12));
    if (found == -1)
        return result;
    memory.Store32(iterator + 16, uint32_t(found * 968) + objects::TlsSlot(ctx, kListeners) + 272);
    return result;
})

// Goes on to the next one in a list. Each element knows the handle of the next.
//   In:  r3 where the handle of the next one is; r4 where to put the address of its data
//   Out: r3 = what the element belongs to, or NONE at the end
// (name unconfirmed)
H3_REPLACE_STORES(8215C040, linked_datum_list_next, {
    constexpr uint32_t kTlsLinkedData = 12;  // TLS 12: a data array (+36 element size, +68 elements)
    uint32_t cursor = ctx.r3.u32, out = ctx.r4.u32;
    StoreOverlay memory(stores);
    uint32_t array = objects::TlsSlot(ctx, kTlsLinkedData);
    uint32_t handle = memory.Load32(cursor);
    if (handle == 0xFFFFFFFF)
        return 0xFFFFFFFFu;
    // The lower half of a handle is the number; the array knows how large its elements are
    uint32_t element = (handle & 0xFFFF) * memory.Load32(array + 36) + memory.Load32(array + 68);
    uint32_t next = memory.Load32(element + 8);
    memory.Store32(out, element + 12);
    memory.Store32(cursor, next);
    return memory.Load32(element + 4);
})
