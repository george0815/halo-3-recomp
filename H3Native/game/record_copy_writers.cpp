// Records about the consoles in a network game. They are only written, and counted as changed, when something is really
// different: each change has to be sent to the others.
//
// H3Native/README.md explains how to read these functions; names are guesses.

#include "objects/call_helpers.h"
#include "replace.h"
#include "types/variables_network.h"

#include <cstdint>

H3_GAME_FUNCTION(823CA598, session_console_is_awaited);
H3_GAME_FUNCTION(8258E090, memory_copy);

namespace
{
    using namespace h3::native;
    using namespace h3::native::objects::call_helpers;
    using namespace h3::native::vars;
    using objects::Load32;
    using objects::Load8;

    constexpr uint32_t kRecordBytes = 392;   // what is told about one user
    constexpr uint32_t kReportBytes = 272;   // of it: the report itself
    constexpr uint32_t kConsoleBytes = 280;  // a console in the list of all that play together

    // Whether the bytes in two places are the same
    bool BytesEqual(uint32_t a, uint32_t b, uint32_t count)
    {
        // Byte by byte, until one is different
        for (uint32_t i = 0; i < count; i++)
            if (Load8(a + i) != Load8(b + i))
                return false;
        return true;
    }

    // Counts how often the list of consoles was changed: whoever has an older number needs the list again
    void CountChange(uint32_t list)
    {
        Store32(list + 8, Load32(list + 8) + 1);
        Store32(list + 19064, Load32(list + 19064) + 1);
    }
}

// Gives what this console tells the others about one of its players, if that player is there.
//   In:  r3 which of the four users; r4, r5 and r6 where to put the number that the report has, the report (272 bytes) and another number, or 0
//   Out: r3 = 1, or 0 when the player isn't there
// (name unconfirmed)
H3_REPLACE_INT(823B2C80, own_report_get, {
    const uint32_t user = ctx.r3.u32, keyOut = ctx.r4.u32, reportOut = ctx.r5.u32, numberOut = ctx.r6.u32;
    GuestFrame frame(ctx, base, 32);
    const uint32_t record = kOwnReports + user * kRecordBytes;
    // Is this user there?
    if (Load32(record + 176) != 1)
        return 0;
    if (keyOut != 0)
        Store32(keyOut, Load32(record + 188));
    if (reportOut != 0)
        Call(ctx, base, memory_copy, reportOut, record + 192, kReportBytes);
    if (numberOut != 0)
        Store32(numberOut, Load32(record + 532));
    return 1;
})

// Changes what this console tells the others about one of its players, if it is different.
//   In:  r3 which of the four users; r4 the number that the report has; r5 the report (272 bytes); r6 another number
//   Out: r3 = where the report is kept
// (name unconfirmed)
H3_REPLACE_INT(823B2D08, own_report_set, {
    const uint32_t user = ctx.r3.u32, key = ctx.r4.u32, report = ctx.r5.u32, number = ctx.r6.u32;
    GuestFrame frame(ctx, base, 32);
    const uint32_t record = kOwnReports + user * kRecordBytes, kept = record + 192;
    if (BytesEqual(kept, report, kReportBytes) && Load32(record + 188) == key && Load32(record + 532) == number)
        return kept;
    Store32(record + 188, key);
    Store32(record + 464, Load32(record + 464) + 1);  // how often it was changed
    Call(ctx, base, memory_copy, kept, report, kReportBytes);
    Store32(record + 532, number);
    return kept;
})

// Notes the network address of a console in the game, if it is different.
//   In:  r3 list of the consoles; r4 which console; r5 address (36 bytes)
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(823CA380, session_peer_address_set, {
    const uint32_t list = ctx.r3.u32, console = ctx.r4.u32, address = ctx.r5.u32;
    constexpr uint32_t kAddressBytes = 36;
    GuestFrame frame(ctx, base, 16);
    // The others only get the list again when something is different
    const uint32_t kept = list + 40 + console * kConsoleBytes;
    if (BytesEqual(kept, address, kAddressBytes))
        return kept;
    Call(ctx, base, memory_copy, kept, address, kAddressBytes);
    CountChange(list);
    return kept;
})

// Notes how a console in the game is doing (its connection and so on), if it is different.
//   In:  r3 list {+0 owner, .., +40 consoles, 280 bytes each, .., +19072 which connection each has, 12 bytes each}; r4 which console; r5 how it
//          is doing (192 bytes)
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(823CA4A0, session_console_state_set, {
    const uint32_t list = ctx.r3.u32, console = ctx.r4.u32, state = ctx.r5.u32;
    constexpr uint32_t kStateBytes = 192, kConnectionBytes = 4328;
    GuestFrame frame(ctx, base, 48);
    const uint32_t connections = Load32(list) + 8, kept = list + 88 + console * kConsoleBytes;
    if (BytesEqual(kept, state, kStateBytes))
        return kept;
    Call(ctx, base, memory_copy, kept, state, kStateBytes);
    if (const uint32_t which = Load32(list + 19072 + console * 12); which != kNone)
    {
        // While the others still wait for this console, its connection has to know that. (A setting can switch this off)
        if (Load8(kNetworkSettings + 4288) == 0)
        {
            const uint32_t isAwaited = Call(ctx, base, session_console_is_awaited, list, console);
            Store8(Load32(connections) + which * kConnectionBytes + 2832, isAwaited);
        }
        // How much the connection can take
        const uint32_t connection = Load32(connections) + which * kConnectionBytes;
        Store32(connection + 2836, Load32(state + 136));
        Store32(connection + 2840, Load32(state + 132));
    }
    CountChange(list);
    return ctx.r3.u32;
})
