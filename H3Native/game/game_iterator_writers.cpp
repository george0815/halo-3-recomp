// Going through the players at this console, and through a list.
//
// H3Native/README.md explains how to read these functions; names are guesses.

#include "game/game_state_layout.h"
#include "objects/call_helpers.h"
#include "replace.h"

#include <cstdint>

namespace
{
    using namespace h3::native;
    using namespace h3::native::objects::call_helpers;
    using objects::Load32;
    using objects::TlsSlot;
    namespace tls = h3::native::game::tls;  // the list of each thread: where the parts of the game's state are

    constexpr int32_t kOutputUsers = 4;
}

// Goes on to the next player at this console, and gives where their camera is.
//   In:  r3 cursor {+0 how many there are, +8 how many so far, +12 which one, +16 address of the camera's position}
//   Out: r3 = 1, or 0 at the end
// (name unconfirmed)
H3_REPLACE_INT(82140890, output_user_listener_iterator_next, {
    const uint32_t iterator = ctx.r3.u32;
    const int32_t limit = int32_t(Load32(iterator + 0));
    const int32_t count = int32_t(Load32(iterator + 8));
    // We had all of them
    if (!(count < limit))
        return 0u;
    // One more, and on to the next user of this console
    const int32_t user = int32_t(Load32(iterator + 12)) + 1;
    Store32(iterator + 8, uint32_t(count + 1));
    Store32(iterator + 12, uint32_t(user));
    uint32_t result = 1;
    if (user < kOutputUsers)
    {
        for (;;)
        {
            const int32_t current = int32_t(Load32(iterator + 12));
            // Is there a player at this place? If not, on to the next
            bool valid = false;
            if (current != -1)
            {
                const uint32_t mapping = TlsSlot(ctx, tls::kPlayerMappingGlobals);
                valid = Load32(mapping + ((uint32_t(current + 46) << 2) & 0xFFFFFFFC)) != 0xFFFFFFFF;
            }
            if (valid)
                break;
            Store32(iterator + 12, uint32_t(current + 1));
            if (current + 1 >= kOutputUsers)
                break;
        }
    }
    // At the end
    if (int32_t(Load32(iterator + 12)) >= kOutputUsers)
    {
        Store32(iterator + 12, 0xFFFFFFFF);
        result = 0;
    }
    const int32_t found = int32_t(Load32(iterator + 12));
    if (found == -1)
        return result;
    Store32(iterator + 16, uint32_t(found * 968) + TlsSlot(ctx, tls::kObservers) + 272);
    return result;
})

// Goes on to the next one in a list. Each element knows the handle of the next.
//   In:  r3 where the handle of the next one is; r4 where to put the address of its data
//   Out: r3 = what the element belongs to, or NONE at the end
// (name unconfirmed)
H3_REPLACE_INT(8215C040, linked_datum_list_next, {
    const uint32_t cursor = ctx.r3.u32, out = ctx.r4.u32;
    const uint32_t array = TlsSlot(ctx, tls::kClusterCollideables);
    const uint32_t handle = Load32(cursor);
    // The end of the list
    if (handle == 0xFFFFFFFF)
        return 0xFFFFFFFFu;
    // The lower half of a handle is the number; the array knows how large its elements are
    const uint32_t element = (handle & 0xFFFF) * Load32(array + 36) + Load32(array + 68);
    const uint32_t next = Load32(element + 8);
    Store32(out, element + 12);
    Store32(cursor, next);
    return Load32(element + 4);
})
