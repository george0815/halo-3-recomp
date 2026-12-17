// Game-range iterators (docs/ROADMAP.md 6.4; addresses 82140890,
// 8215C040): the output-user listener iterator (player mapping globals,
// TLS 216; sound listeners, TLS 716) and a linked datum list cursor (TLS
// 12), decompiled as H3_REPLACE_STORES (replace.h). No float, no calls;
// the originals are frameless and stack-free. Reads that
// follow a store go through a StoreOverlay. Names are guesses ("name
// unconfirmed").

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
    // A stale (negative) starting user walks up from there: past this many
    // steps the native declines.
    constexpr uint32_t kMaxSteps = 4096;
}

// output_user_listener_iterator_next(r3 iterator) -> 1 / 0: +8 (count)
// below +0 (limit, signed) or 0, nothing stored. Else +8 + 1, user = +12
// + 1 stored; from it, users whose player word is NONE are skipped (+12
// = user + 1, a NONE user counting as none) while below 4; at 4 -> +12 =
// NONE, r3 0; a user found -> +16 = the listener's +272 (TLS 716 + 968
// user). A stale negative user walks up from there as the original does
// (reading words below the mapping's +184; capped) (name unconfirmed).
H3_REPLACE_STORES(82140890, output_user_listener_iterator_next, {
    uint32_t iterator = ctx.r3.u32;
    StoreOverlay memory(stores);
    int32_t limit = int32_t(memory.Load32(iterator + 0));
    int32_t count = int32_t(memory.Load32(iterator + 8));
    if (!(count < limit))
        return 0u;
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

// linked_datum_list_next(r3 cursor, r4 out) -> the element's +4 word, or
// -1 (nothing stored) when *r3 is NONE: element = TLS 12's data array
// element of *r3 (size +36, mullw); *r4 = element + 12; *r3 = its +8 (the
// next handle; the original's dcbt of the next element is a hint, a no-op
// recompiled) (name unconfirmed).
H3_REPLACE_STORES(8215C040, linked_datum_list_next, {
    constexpr uint32_t kTlsLinkedData = 12;  // TLS 12: a data array (+36 element size, +68 elements)
    uint32_t cursor = ctx.r3.u32, out = ctx.r4.u32;
    StoreOverlay memory(stores);
    uint32_t array = objects::TlsSlot(ctx, kTlsLinkedData);
    uint32_t handle = memory.Load32(cursor);
    if (handle == 0xFFFFFFFF)
        return 0xFFFFFFFFu;
    uint32_t element = (handle & 0xFFFF) * memory.Load32(array + 36) + memory.Load32(array + 68);
    uint32_t next = memory.Load32(element + 8);
    memory.Store32(out, element + 12);
    memory.Store32(cursor, next);
    return memory.Load32(element + 4);
})
