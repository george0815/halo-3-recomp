// Reading a stream of bytes (docs/ROADMAP.md 6.4).
//
// A stream that refills itself when its buffer runs out.
//
// Natives: each H3_REPLACE_* below replaces the recompiled function at its address, checked against it by replaying
// recorded calls (H3Native/README.md explains how to read them). Names are ours, not the original symbols ("name
// unconfirmed"). Each stores in the original's order (missed_stores.h).
#include "cseries/ppc_float.h"
#include "guest_call.h"
#include "native_helpers.h"
#include "objects/object_reads.h"
#include "replace.h"

#include <atomic>
#include <climits>
#include <cmath>
#include <cstdint>
#include <optional>

PPC_EXTERN_FUNC(sub_8259FE40);  // SwitchToFiber

namespace
{
    using namespace h3::native::helpers;
    namespace objects = h3::native::objects;
    namespace ppc = h3::native::cseries::ppc;
    using h3::native::Call;
    using h3::native::GuestFrame;
}

// Gives the next byte of a stream, getting more data first when its buffer is empty.
// A stream at its end gives 255 and counts how often that happened (+12).
//   In:  r3 stream {+6148 next byte, +6152 how many are left, +6180 event to tell the loader}
//   Out: r3 = the byte
// (name unconfirmed)
H3_REPLACE_INT(82314990, bitstream_read_byte, {
    uint32_t reader = ctx.r3.u32;
    // Take one from the count of bytes left
    int32_t count = int32_t(Load32(reader + 6152) - 1);
    Store32(reader + 6152, uint32_t(count));
    if (count < 0)
    {
        GuestFrame frame(ctx, base, 32);
        // The buffer was empty. This byte's flag 0x80 says that the file is at its end
        uint32_t marker = reader + 65536 - 26580;
        do
        {
            // Put back the one we took
            uint32_t left = Load32(reader + 6152) + 1, flags = Load8(marker);
            Store32(reader + 6152, left);
            if ((flags & 0x80) != 0)
            {
                Store32(reader + 12, Load32(reader + 12) + 1);
                return 255;
            }
            // Tell the loader how much was read, and that the buffer can be filled again
            uint32_t total = Load32(reader + 6140);
            Store32(total, Load32(total) - left);
            total = Load32(reader + 6144);
            Store32(total, Load32(total) - Load32(reader + 6164));
            Store32(reader + 6172, 0);
            // Let the loader (which runs as a "fiber", a thread that is switched by hand) do its work, and then try
            // again
            uint32_t event = Load32(reader + 6180);
            if (event != 0)
                Call(ctx, base, sub_8259FE40, event);
            count = int32_t(Load32(reader + 6152) - 1);
            Store32(reader + 6152, uint32_t(count));
        } while (count < 0);
    }
    // Read the byte and go one further
    uint32_t at = Load32(reader + 6148), byte = Load8(at);
    Store32(reader + 6148, at + 1);
    return byte;
})
