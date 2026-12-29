// Small functions about lists and tables. Most belong to the menus or to drawing; one of them asks whether there is a
// network session.
//
// H3Native/README.md explains how to read these functions; names are guesses.

#include "cseries/ppc_float.h"
#include "game/game_state_layout.h"
#include "objects/call_helpers.h"
#include "replace.h"
#include "types/variables_drawing.h"
#include "types/variables_menus.h"
#include "types/variables_network.h"

#include <algorithm>
#include <cstdint>

H3_GAME_FUNCTION(82482AD8, triple_agrees);

namespace
{
    using namespace h3::native;
    using namespace h3::native::objects::call_helpers;
    using objects::Load16;
    using objects::Load32;
    using objects::Load8;
    using objects::TlsSlot;
    namespace ppc = cseries::ppc;
    using namespace h3::native::vars;
    namespace tls = h3::native::game::tls;  // the list of each thread: where the parts of the game's state are

    // The messages to the menus stand in a ring of lines {+0 next, +4 previous, +8 the message, or 0}. Those from the first to the marker wait,
    // those from the marker on are free
    constexpr uint32_t kFirstWaiting = kMenuMessages + 192, kFirstFree = kMenuMessages + 196;
    constexpr uint32_t kSessionState = 0x679F8;  // in a session: how far it is. 0: there is none

    // The party's session. Puts its address to "out" (unless that is 0) and says whether there is one
    bool FindPartySession(uint32_t out)
    {
        // The network doesn't run
        if (Load8(kLifeCycle) == 0)
            return false;
        const uint32_t session = Load32(kLifeCycle + 88);
        if (Load32(session + kSessionState) == 0)
            return false;
        if (out != 0)
            Store32(out, session);
        return true;
    }
}

// Gives whether something is ready, and if wanted whether it is still in one of its first states.
//   In:  r3 {+8 state, +12 whether it is ready}; r4 where to put the second answer, or 0
//   Out: r3 = whether it is ready
// (name unconfirmed)
H3_REPLACE_INT(8248BD90, ui_state_get_ready_flag, {
    const uint32_t it = ctx.r3.u32, out = ctx.r4.u32;
    // States 0, 1 and 2 are the first ones
    if (out != 0)
        Store8(out, Load32(it + 8) <= 2);
    return Load8(it + 12);
})

// Takes a message to the menus out of the ones that wait. Its line in the ring becomes free.
//   In:  r4 the line {+0 next, +4 previous, +8 the message}
//   Out: r3 = the message
// (name unconfirmed)
H3_REPLACE_INT(82482B08, menu_message_take_out_waiting, {
    const uint32_t line = ctx.r4.u32;
    const uint32_t message = Load32(line + 8);
    // It was the first: now the next one is
    if (line == Load32(kFirstWaiting))
        Store32(kFirstWaiting, Load32(line));
    // Take it out of the ring: its two neighbors now point at each other
    const uint32_t previous = Load32(line + 4);
    Store32(Load32(line) + 4, previous);
    Store32(previous, Load32(line));
    Store32(line + 8, 0);
    // Hang it in behind the first free one
    const uint32_t after = Load32(Load32(kFirstFree));
    Store32(after + 4, line);
    Store32(Load32(kFirstFree), line);
    const uint32_t marker = Load32(kFirstFree);
    Store32(line, after);
    Store32(line + 4, marker);
    return message;
})

// Adds an entry to the list of what is to be drawn in this frame.
//   In:  nothing (the list {1024 entries of 16 bytes, +16384 how many} is the slot 740 of the thread)
//   Out: r3 = the new entry's index, or NONE when the list is full
// (name unconfirmed)
H3_REPLACE_INT(82468F00, render_object_append, {
    constexpr uint32_t kEntries = 1024, kEntryBytes = 16, kCount = 16384, kPresentObject = 0x3C004, kIsUsed = 0x3C008;
    const uint32_t list = TlsSlot(ctx, tls::kRenderObject), count = Load32(list + kCount);
    Store8(list + kIsUsed, 1);
    if (int32_t(count) >= int32_t(kEntries))
        return kNone;
    // The upper half gets the number of the present object, the lower half only keeps its last bit
    const uint32_t entry = list + count * kEntryBytes, object = Load32(list + kPresentObject);
    Store32(entry + 8, 0);
    Store32(entry + 12, 0);
    Store16(entry, object);
    Store32(entry, Load32(entry) & 0xFFFF0001);
    // Read it again: the places could be the same when the count is below 0
    const uint32_t index = Load32(list + kCount);
    Store32(list + kCount, index + 1);
    return index;
})

// Whether the party's session has come far enough to be used (state 4 or more).
//   In:  r3 where to put the session's address, or 0
//   Out: r3 = 1 or 0
// (name unconfirmed)
H3_REPLACE_INT(8246DDD8, session_get_active, {
    const uint32_t out = ctx.r3.u32;
    constexpr uint32_t kIsReady = 4;
    // The original reads the address back from where it was put, even when that is 0
    return FindPartySession(out) && Load32(Load32(out) + kSessionState) >= kIsReady;
})

// Gives the party's session, if there is one. It doesn't matter how far it is.
//   In:  r3 where to put its address, or 0
//   Out: r3 = 1 or 0
// (name unconfirmed)
H3_REPLACE_INT(8208B8A0, party_session_find, {
    return FindPartySession(ctx.r3.u32);
})

// Sets the three copies of a protected value.
//   In:  r3 the three copies; r4 value
//   Out: r3 = 1
// (name unconfirmed)
H3_REPLACE_INT(8248E050, triple_reset, {
    const uint32_t copies = ctx.r3.u32, value = ctx.r4.u32;
    GuestFrame frame(ctx, base, 32);
    // Again if they don't agree (another thread could have written in between)
    do
        FillWords(copies, value, 3);
    while (!True(Call(ctx, base, triple_agrees, copies)));
    return ctx.r3.u32;
})

// Takes the next free place (8 bytes) in one of two tables, for a recorded command that must be filled in later.
//   In:  r4 who wants it {+12 flags, +16 where its places begin, +18 how many it has}
//   Out: r3 = the place's address, or 0 when the table is full
// (name unconfirmed)
H3_REPLACE_INT(824572C8, slot_table_allocate, {
    const uint32_t owner = ctx.r4.u32;
    constexpr uint32_t kPlaces = kShaderRecords + 0x2F008, kTaken = kShaderRecords + 0x47008, kTakenByOwners = kShaderRecords + 0x47024;
    constexpr uint32_t kMost = 12288, kPlaceBytes = 8, kHasItsOwn = 0x03800000;
    if ((Load32(owner + 12) & kHasItsOwn) != 0)
    {
        // From the owner's own part. (Whether there is still room isn't checked here)
        const uint32_t taken = Load32(kTakenByOwners), index = Load16(owner + 16) + taken;
        Store32(kTakenByOwners, taken + 1);
        return kPlaces + index * kPlaceBytes;
    }
    // From the common table, and count one more for the owner
    const uint32_t taken = Load32(kTaken);
    if (int32_t(taken) >= int32_t(kMost))
        return 0;
    Store32(kTaken, taken + 1);
    // It can't be NONE, but the original checks that too
    if (taken == kNone)
        return 0;
    Store16(owner + 18, Load16(owner + 18) + 1);
    return kPlaces + taken * kPlaceBytes;
})

// Adds a ripple to those that begin on the water in this frame (128 at most).
//   In:  r3 its definition; r4 where; r5 in which direction; r6 the water's surface there
//   Out: r3 as it came
// (name unconfirmed)
H3_REPLACE_INT(8244AD78, water_ripple_add, {
    const uint32_t definition = ctx.r3.u32, place = ctx.r4.u32, direction = ctx.r5.u32, surface = ctx.r6.u32;
    constexpr uint32_t kMost = 128, kRippleBytes = 40;
    const uint32_t count = Load32(kLineCount);
    // No room: then this ripple isn't seen
    if (count >= kMost)
        return definition;
    Store32(kLineCount, count + 1);
    // Three times three numbers, then the definition
    const uint32_t ripple = TlsSlot(ctx, tls::kRipples) + count * kRippleBytes;
    Store32(ripple + 36, definition);
    Copy(ripple, place, 12);
    Copy(ripple + 12, direction, 12);
    Copy(ripple + 24, surface, 12);
    return definition;
})

// Marks which of the graphics chip's constants have changed, so that they are sent to it before the next thing is drawn.
//   In:  r3 the first one; r4 how many
//   Out: r3 as it came
// (name unconfirmed)
H3_REPLACE_INT(8244CC78, range_mask_mark, {
    const uint32_t first = ctx.r3.u32, count = ctx.r4.u32;
    // One bit stands for 4 constants, and there are 64 bits. The first constants have the highest bits
    const uint32_t firstBit = first / 4, more = (first + count - 1) / 4 - firstBit;
    // So many bits in a row, beginning at the top (this shift copies the highest bit), are then moved to where they belong
    const uint32_t changed = Load32(kGraphicsDevice);
    const uint64_t row = uint64_t(INT64_MIN >> std::min(more & 0x7F, 63u));
    Store64(changed, Load64(changed) | ppc::Srd(row, firstBit & 0x7F));
    return first;
})

// Goes through the messages to the menus that wait, for one that fits. Called again and again, it gives them all, one after the other.
//   In:  r4 for which screen (its name), or NONE for any; r6 in which window, or 255 or NONE for any; r7 {the last one found, or 0 to begin}
//   Out: r7 = the next one, or 0 when there is none
// (name unconfirmed)
H3_REPLACE_INT(82089828, ui_list_find_next, {
    const uint32_t screen = ctx.r4.u32, window = ctx.r6.u32, place = ctx.r7.u32;
    uint32_t leftover = ctx.r3.u32;
    const uint32_t last = Load32(place), end = Load32(kFirstFree);
    uint32_t line = Load32(kFirstWaiting);
    const auto IsLine = [&] { return line != 0 && line != end; };
    if (last != 0)
    {
        // Look for the last one first, and go on behind it. If it isn't in the list any more, there is no next one
        while (IsLine() && Load32(line + 8) != last)
            line = Load32(line);
        if (IsLine())
            line = Load32(line);
    }
    // Now to the next one that fits. A line without a message is skipped
    for (; IsLine(); line = Load32(line))
    {
        const uint32_t message = Load32(line + 8);
        if (message == 0)
            continue;
        // Is it for the right screen, and for the right window?
        if (screen != kNone)
            leftover = Load32(message + 12);
        if (screen != kNone && leftover != screen)
            continue;
        if (window != 255 && window != kNone && Load32(message + 20) != window)
            continue;
        Store32(place, message);
        return leftover;
    }
    Store32(place, 0);
    return leftover;
})
