// What happens when the console's own sessions have answered, how a group chooses a new host when the old one is lost, and some more
// events that go to other consoles.
//
// They call other functions of the game or change its memory, in the same order as the original.
// H3Native/README.md explains how to read these functions; names are guesses.

#include "game/console_sessions.h"
#include "game/game_state_layout.h"
#include "game/match_engine.h"
#include "game/network_clock.h"
#include "objects/call_helpers.h"
#include "replace.h"
#include "types/variables_matches.h"
#include "types/variables_network.h"

#include <bit>
#include <cmath>
#include <cstdint>

H3_GAME_FUNCTION(82080608, system_milliseconds);
H3_GAME_FUNCTION(8229F760, engine_get_shared_kind);
H3_GAME_FUNCTION(82359030, terminal_or_control_use);
H3_GAME_FUNCTION(823A0FD8, network_addresses_are_same_console);
H3_GAME_FUNCTION(823AF198, simulation_entity_get_object_of_kind);
H3_GAME_FUNCTION(823C9868, session_members_clear_reported);
H3_GAME_FUNCTION(823C9F90, bit_vector16_first_set);
H3_GAME_FUNCTION(823C9FE0, bit_vector16_next_set);
H3_GAME_FUNCTION(823CE618, session_leave);
H3_GAME_FUNCTION(823D04A0, session_let_console_go);
H3_GAME_FUNCTION(823D0CE0, session_election_tell_choice);
H3_GAME_FUNCTION(823D0E90, session_send_parameters);
H3_GAME_FUNCTION(823EDD28, network_port_open);
H3_GAME_FUNCTION(823EDFC8, network_ports_close);
H3_GAME_FUNCTION(823F79C8, session_membership_send);
H3_GAME_FUNCTION(823FE040, system_session_get_flags);
H3_GAME_FUNCTION(823FE7A0, system_session_use_new_address);
H3_GAME_FUNCTION(823FE8A0, system_session_finish_change_of_host);
H3_GAME_FUNCTION(823FE988, system_session_undo_change_of_host);
H3_GAME_FUNCTION(823FFD38, session_player_list_remove);
H3_GAME_FUNCTION(823FFFD0, system_session_note_made);
H3_GAME_FUNCTION(82400620, system_session_note_players_in);
H3_GAME_FUNCTION(82400748, system_session_note_players_out);
H3_GAME_FUNCTION(82400920, system_session_give_up);
H3_GAME_FUNCTION(82424708, session_begin_leading);
H3_GAME_FUNCTION(82424790, session_begin_handoff);
H3_GAME_FUNCTION(8243C068, engine_event_may_be_sent);
H3_GAME_FUNCTION(8243C110, engine_event_get_fewest_bits);
H3_GAME_FUNCTION(8258DEF0, memory_move);
H3_GAME_FUNCTION(8258E090, memory_copy);
H3_GAME_FUNCTION(8258E5C0, memory_fill);  // memset

namespace
{
    using namespace h3::native::objects::call_helpers;
    using h3::native::game::EngineOfMatch;
    using namespace h3::native::vars;
    using namespace h3::native::game::console_sessions;
    namespace objects = h3::native::objects;
    namespace tls = h3::native::game::tls;  // the list of each thread: where the parts of the game's state are
    namespace ppc = h3::native::cseries::ppc;
    using h3::native::game::Now;
    using h3::native::Call;
    using h3::native::GuestFrame;
    using objects::Load16;
    using objects::Load32;
    using objects::Load8;
    using objects::ShiftBit;
    using objects::Single;
    using objects::TlsSlot;

    // Places in the game's memory
    constexpr uint32_t kNearSquared = 0x8202A1A4;  // 4.0
    constexpr uint32_t kEngineEventName = 0x82049AE4;
    constexpr uint32_t kBootEventName = 0x82049AF0;
    constexpr uint32_t kElectionTime = 0x828095D4;

    // Takes over the options and the numbers of places from another description of the same session
    void CopyOptionsAndPlaces(uint32_t to, uint32_t from)
    {
        const uint32_t privatePlaces = Load32(from + kPrivatePlaces), openPlaces = Load32(from + kOpenPlaces);
        Store16(to + kOptions, Load16(from + kOptions));
        Store32(to + kPrivatePlaces, privatePlaces);
        Store32(to + kOpenPlaces, openPlaces);
    }
}

// Opens the two connections to the network over which everything goes.
//   In:  r3 links: +12 whether they are open, +16 and +20 the connections
//   Out: r3 = 1 if both are open
H3_REPLACE_INT(823EDF20, network_ports_open, {
    const uint32_t links = ctx.r3.u32;
    GuestFrame frame(ctx, base, 16);
    const uint32_t first = Call(ctx, base, network_port_open, 1u, 1000u, 0u, links + 16);
    // The one for packets, then the one for whole streams
    if (uint32_t(uint8_t(first)) != 0)
    {
        const uint32_t second = Call(ctx, base, network_port_open, 0u, 1001u, 1u, links + 20);
        if (True(second))
        {
            Store8(links + 12, 1);
            return uint32_t(Load8(links + 12));
        }
    }
    // It didn't work: closes what was opened
    Call(ctx, base, network_ports_close, links);
    return uint32_t(Load8(links + 12));
})

// Does nothing; what it was given comes back.
// (name unconfirmed)
H3_REPLACE_INT(823F98D0, shared_value_give_back_1, {
    return ctx.r3.u32;
})

// Does nothing; what it was given comes back.
// (name unconfirmed)
H3_REPLACE_INT(823F9B28, shared_value_give_back_2, {
    return ctx.r3.u32;
})

// Does nothing; what it was given comes back.
// (name unconfirmed)
H3_REPLACE_INT(823FA47C, shared_value_give_back_3, {
    return ctx.r3.u32;
})

// Does nothing; what it was given comes back.
// (name unconfirmed)
H3_REPLACE_INT(823FA724, shared_value_give_back_4, {
    return ctx.r3.u32;
})

// Does nothing; what it was given comes back.
// (name unconfirmed)
H3_REPLACE_INT(823FB5E4, shared_value_give_back_5, {
    return ctx.r3.u32;
})

// Does nothing; what it was given comes back.
// (name unconfirmed)
H3_REPLACE_INT(823FB88C, shared_value_give_back_6, {
    return ctx.r3.u32;
})

// Makes one of the console's sessions anew at the online service, with this console as the host: ends it there, makes it again, and brings
// the players in again.
//   In:  r3 which: which of the eight
//        r4 waitsFirst: 1 to wait for some time before it begins, 0 to begin at once
//   Out: r3 = a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(823FD908, system_session_make_anew, {
    const uint32_t which = ctx.r3.u32, waitsFirst = ctx.r4.u32;
    GuestFrame frame(ctx, base, 16);
    const uint32_t session = Session(which);
    SetBits(session + kToDo, kEnd, true);
    // The change to another host is off
    SetBits(session + kWanted + kOptions, kIsHost, true);
    Store8(session + kIsNewHost, 1);
    SetBits(session + kToDo, kChangeHost, false);
    // Everything that the service must hear of again
    const uint32_t work = kMake | kChange | kBringIn;
    if (True(waitsFirst))
        return DoLater(ctx, base, session, work);
    DoSoon(session, work);
    return which;
})

// The service has answered whether it has made a session. If not, it is tried again later.
//   In:  r3 which: which of the eight
//        r4 isGood
//   Out: r3 = a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(82400140, system_session_made_answer, {
    const uint32_t which = ctx.r3.u32, isGood = ctx.r4.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 16);
    const uint32_t session = Session(which);
    NoteTaskIsOver(session, kMake);
    if (True(isGood))
        return Call(ctx, base, system_session_note_made, which);
    // Forget what was asked for
    CopyDescription(ctx, base, session + kAsked, session + kDone);
    SetFlags(session, kExists, false);
    SetFlags(session, kIsRefused, true);
    return DoLater(ctx, base, session, kMake);
})

// The service has answered whether it has changed a session: its options and how many places it has. If not, the session is given up.
//   In:  r3 which: which of the eight
//        r4 isGood
//   Out: r3 = a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(824005B0, system_session_changed_answer, {
    const uint32_t which = ctx.r3.u32, isGood = ctx.r4.u32;
    const uint32_t session = Session(which);
    NoteTaskIsOver(session, kChange);
    if (True(isGood))
    {
        // What was asked for is how it is now
        CopyOptionsAndPlaces(session + kDone, session + kAsked);
        return which;
    }
    CopyOptionsAndPlaces(session + kAsked, session + kDone);
    return Call(ctx, base, system_session_give_up, which);
})

// The service has answered whether players were taken into a session.
//   In:  r3 which: which of the eight
//        r4 isGood
//   Out: r3 = a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(824006A0, system_session_players_in_answer, {
    const uint32_t which = ctx.r3.u32, isGood = ctx.r4.u32;
    GuestFrame frame(ctx, base, 32);
    const uint32_t session = Session(which);
    NoteTaskIsOver(session, kBringIn);
    if (True(isGood))
        return Call(ctx, base, system_session_note_players_in, which);
    // It didn't work: then they shall not be in it any more
    const uint32_t count = Load32(session + kChangedCount), flags = Load32(session + kFlags), list = session + kWanted + kPlayerList;
    if (count != 0)
        Call(ctx, base, session_player_list_remove, list, 0u, session + kChangedPlayers, count);
    // Nobody waits for an answer any more
    Store32(session + kChangedCount, 0);
    Store32(session + kFlags, (flags & ~uint32_t(kPlayersCome)) | kPlayersAreRefused);
    return count != 0 ? list : which;
})

// The service has answered whether players were taken out of a session.
//   In:  r3 which: which of the eight
//        r4 isGood
//   Out: r3 = a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(824007A8, system_session_players_out_answer, {
    const uint32_t which = ctx.r3.u32, isGood = ctx.r4.u32;
    GuestFrame frame(ctx, base, 16);
    const uint32_t session = Session(which);
    NoteTaskIsOver(session, kTakeOut);
    if (True(isGood))
        return Call(ctx, base, system_session_note_players_out, which);
    // It didn't work: try it again later. Who has to go is worked out anew then
    const uint32_t now = DoLater(ctx, base, session, kTakeOut);
    Store32(session + kChangedCount, 0);
    return now;
})

// The service has answered whether it knows that a match has begun in a session.
//   In:  r3 which: which of the eight
//        r4 isGood
//   Out: r3 as it came
// (name unconfirmed)
H3_REPLACE_INT(82400860, system_session_match_begun_answer, {
    const uint32_t which = ctx.r3.u32, isGood = ctx.r4.u32;
    const uint32_t session = Session(which);
    NoteTaskIsOver(session, kBeginMatch);
    SetFlags(session, True(isGood) ? kMatchHasBegun : kBeginHasFailed, true);
    return which;
})

// The service has answered whether it knows that a match is over in a session.
//   In:  r3 which: which of the eight
//        r4 isGood
//   Out: r3 as it came
// (name unconfirmed)
H3_REPLACE_INT(824008C0, system_session_match_ended_answer, {
    const uint32_t which = ctx.r3.u32, isGood = ctx.r4.u32;
    const uint32_t session = Session(which);
    NoteTaskIsOver(session, kEndMatch);
    SetFlags(session, True(isGood) ? kMatchIsOver : kEndHasFailed, true);
    return which;
})

// Lets the consoles of a session elect a new host, because the old one is lost: makes a list of all of them, in an order that is the
// same everywhere, and puts the session into state 10.
//   In:  r3 session: a session of the game: +8 the connections, +32 its members, +48 the host, +424440 its state, +424448 its values, ..
//   Out: r3 = a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(82424C78, session_choose_new_host_begin, {
    const uint32_t session = ctx.r3.u32;
    GuestFrame frame(ctx, base, 896);
    constexpr uint32_t kMembers = 32, kHost = 48, kConsoleSize = 280, kConsoleAddress = 40, kHostInList = 16, kSelfInList = 19060;
    constexpr uint32_t kState = 424440, kValues = 424448, kElects = 10, kValuesSize = 2264, kUsesParty = 426752;
    constexpr uint32_t kConnections = 32, kConnectionSize = 4328, kHasAnsweredBit = 0x20;
    // The values of state 10: {since when, +4 when the others were asked last, +8 this console's place in the list, +12 the address of the old
    // host, 36 bytes, +48 how many are in the list, +52 their addresses, .., +632 whom each of them reaches, .., +696 who has answered, +700 who
    // is given up, +704 when each one was asked}
    constexpr uint32_t kSelfPlace = 8, kOldHost = 12, kCount = 48, kAddresses = 52, kReaches = 632, kHaveAnswered = 696, kGivenUp = 700,
        kAskedAt = 704;
    constexpr uint32_t kElectionSize = 768, kAddressBytes = 36;
    const uint32_t flagsAt = frame.Address(0), election = frame.Address(16), members = session + kMembers;

    // Is the console's own session about to change its host? Take that back first
    const uint32_t systemSession = Load32(session + 426736);
    Call(ctx, base, system_session_get_flags, flagsAt, systemSession);
    const uint32_t flags = Load16(flagsAt);
    if (((flags & told::kHostHasChanged) == 0 || Load32(session + 24) != 2) && (flags & told::kHostChanges) != 0)
    {
        Call(ctx, base, system_session_undo_change_of_host, systemSession);
        // Nobody has answered yet
        const uint32_t connections = Load32(session + 8);
        for (uint32_t i = 0; i < kConnections; ++i)
        {
            const uint32_t at = connections + i * kConnectionSize + 2736;
            Store8(at, Load8(at) & ~kHasAnsweredBit);
        }
    }
    Call(ctx, base, session_members_clear_reported, members);

    // Who takes part? The members of the party, if there is one and its list is right; otherwise those of this session
    uint32_t list = members;
    if (Load8(session + kUsesParty) != 0 && Load8(kLifeCycle) != 0)
    {
        const uint32_t party = Load32(kPartySession), state = Load32(party + kState);
        if (state >= 4 && state < 10)
            list = party + kMembers;
    }
    Call(ctx, base, memory_fill, election, 0u, kElectionSize);
    Store32(election, Now(ctx, base));
    Store32(election + 4, Now(ctx, base));

    // Put all of them into the list, sorted by their addresses
    const auto AddressOf = [&](uint32_t member) { return member * kConsoleSize + list + kConsoleAddress; };
    const auto Place = [&](uint32_t i) { return election + kAddresses + i * kAddressBytes; };
    uint32_t count = 0;
    for (uint32_t member = Call(ctx, base, bit_vector16_first_set, list); member != kNone; member = Call(ctx, base, bit_vector16_next_set, list,
        member))
    {
        uint32_t place = 0;
        while (place < count && int32_t(CompareBytes(AddressOf(member), Place(place), kAddressBytes)) >= 0)
            ++place;
        // Make room in the middle of the list
        if (place < count)
            Call(ctx, base, memory_move, Place(place + 1), Place(place), (count - place) * kAddressBytes);
        Call(ctx, base, memory_copy, Place(place), AddressOf(member), kAddressBytes);
        ++count;
    }
    // Which of them is this console, and which one was the host?
    const uint32_t self = Load32(list + kSelfInList), host = Load32(list + kHostInList);
    uint32_t selfPlace = kNone, hostPlace = kNone;
    for (uint32_t i = 0; i < count; ++i)
    {
        if (True(Call(ctx, base, network_addresses_are_same_console, AddressOf(self), Place(i))))
            selfPlace = i;
        if (True(Call(ctx, base, network_addresses_are_same_console, AddressOf(host), Place(i))))
            hostPlace = i;
    }
    Call(ctx, base, memory_copy, election + kOldHost, Load32(session + kHost) * kConsoleSize + members + kConsoleAddress, kAddressBytes);
    Store32(election + kSelfPlace, selfPlace);
    Store32(election + kCount, count);
    // So far this console has heard only of itself, and the old host counts as gone
    Store32(election + kHaveAnswered, ShiftBit(selfPlace));
    Store32(selfPlace * 4 + election + kReaches, ShiftBit(selfPlace));
    if (hostPlace != kNone && hostPlace != selfPlace)
        Store32(election + kGivenUp, ShiftBit(hostPlace));
    for (uint32_t i = 0; i < count; ++i)
        Store32(election + kAskedAt + i * 4, Now(ctx, base));

    // Another state begins: forget what belonged to the last one
    Store32(session + 426712, Load32(session + 426712) + 1);
    Store32(session + 20224, 0);
    Store32(session + 20228, 0);
    Store32(session + 426716, kNone);
    Store32(session + 426720, kNone);
    Call(ctx, base, memory_fill, session + kValues, 0u, kValuesSize);
    const uint32_t last = Call(ctx, base, memory_copy, session + kValues, election, kElectionSize);
    Store32(session + kState, kElects);
    return last;
})

// Goes on with a change of the host that the host itself wants: gets a new address for the session, tells it to all, and leaves then if that
// was wished.
//   In:  r3 the session: {.., +32 its members: {.., +36 who is there, one bit for each console}, .., +424448 the step, +424452 and +424453
//          (bytes) leave afterwards, or let somebody else be the host, .., +424460 since when, +424464 which consoles don't count, ..,
//          +424472 which have the new address, +424476 which are gone, .., +426736 the console's own session}
//   Out: r3 = a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(82425828, session_change_host_update, {
    enum Step : uint32_t { kNothing = 0, kAsksForAddress = 1, kTellsOthers = 2 };
    constexpr uint32_t kSystemSessionSize = 1592, kHasNewAddress = 1 << 4, kAddressWork = 1 << 4;  // a bit of the state; the same of the work
    constexpr uint32_t kHostWasChanged = 1 << 6, kWorkFailed = 1 << 2;                            // two of kSystemSessionFlags
    constexpr uint32_t kStep = 424448, kLeaves = 424452, kHandsOver = 424453, kSince = 424460, kDoNotCount = 424464, kHaveIt = 424472, kGone = 424476;
    constexpr uint32_t kConsoles = 68, kOwnConsole = 19092, kConsoleCount = 16, kConsoleSize = 280, kConnectionCount = 32, kConnectionSize = 4328;
    const uint32_t session = ctx.r3.u32, members = session + 32;
    GuestFrame frame(ctx, base, 96);
    const uint32_t systemSession = Load32(session + 426736), systemState = frame.Address(0);
    Call(ctx, base, system_session_get_flags, systemState, systemSession);
    const bool hasNewAddress = (Load16(systemState) & kHasNewAddress) != 0;
    const uint32_t step = Load32(session + kStep);
    if (step == kAsksForAddress && !hasNewAddress)
    {
        const uint32_t entry = systemSession * kSystemSessionSize;
        // An old change must be undone first
        uint32_t result = systemState;
        if ((Load32(kSystemSessionFlags + entry) & kHostWasChanged) != 0)
            result = Call(ctx, base, system_session_undo_change_of_host, systemSession);
        // Give the work to the console's own session
        const uint32_t options = Load16(kSystemSessionWanted + entry);
        Store8(kSystemSessionIsNewHost + entry, 1);
        Store8(kSystemSessionWasHost + entry, options & 1);
        Store16(kSystemSessionToDo + entry, Load16(kSystemSessionToDo + entry) | kAddressWork);
        Store32(kSystemSessionFlags + entry, Load32(kSystemSessionFlags + entry) & ~kWorkFailed);
        Store32(kSystemSessionTriedAt + entry, 0);
        Store32(kSystemSessionFlags + entry, Load32(kSystemSessionFlags + entry) | kHostWasChanged);
        Store32(session + kStep, kTellsOthers);
        return result;
    }
    if (step != kTellsOthers || !hasNewAddress)
        return systemState;

    // Tell the others, until all who are still there have it, or until the time is over
    Call(ctx, base, session_election_tell_choice, session);
    const uint32_t counts = ~Load32(session + kDoNotCount);
    if (((Load32(session + kGone) | Load32(session + kHaveIt)) & counts) != (Load32(session + kConsoles) & counts))
    {
        const uint32_t since = Load32(session + kSince), now = Now(ctx, base);
        if (int32_t(now - since) < int32_t(Load32(kElectionTime)))
            return now;
    }
    Store32(session + kStep, kNothing);

    // This console is the host with the new address now
    const bool leaves = Load8(session + kLeaves) != 0, handsOver = Load8(session + kHandsOver) != 0;
    Store32(session + 426764, 0);
    Store32(session + 426756, Now(ctx, base));
    Call(ctx, base, system_session_use_new_address, Load32(session + 426736));
    Call(ctx, base, system_session_finish_change_of_host, Load32(session + 426736));
    // No connection waits for the new host any more
    for (uint32_t i = 0; i < kConnectionCount; ++i)
    {
        const uint32_t bits = Load32(session + 8) + 2736 + i * kConnectionSize;
        Store8(bits, Load8(bits) & ~0x20u);
    }
    // Let those go who are gone or don't have the new address, but not this console itself
    const uint32_t without = (Load32(session + kConsoles) & ~Load32(session + kHaveIt)) | Load32(session + kGone);
    Call(ctx, base, session_begin_leading, session);
    for (uint32_t console = kConsoleCount; without != 0 && console-- > 0;)
        if ((Load32(session + kConsoles) & ShiftBit(console)) != 0 && console != Load32(session + kOwnConsole)
            && (without & ShiftBit(console)) != 0)
            Call(ctx, base, session_let_console_go, session, console);
    // The others must hear of everything again
    for (uint32_t console = Call(ctx, base, bit_vector16_first_set, members); console != kNone; console = Call(ctx, base, bit_vector16_next_set,
        members, console))
    {
        const uint32_t entry = members + console * kConsoleSize;
        Store32(entry + 76, 8);
        Store64(entry + 288, 0);
        Store32(session + 40, Load32(session + 40) + 1);
        Store32(session + 19096, Load32(session + 19096) + 1);
    }
    Call(ctx, base, session_send_parameters, session);
    const uint32_t result = Call(ctx, base, session_membership_send, session + 0x4F08);
    if (leaves)
        return Call(ctx, base, session_leave, session, 0u);
    if (handsOver)
        return Call(ctx, base, session_begin_handoff, session, kNone, 0u, 0u, 0u);
    return result;
})

// Does nothing; what it was given comes back.
// (name unconfirmed)
H3_REPLACE_INT(82433FBC, shared_value_give_back_7, {
    return ctx.r3.u32;
})

// Another console says that a device and a weapon belong together: does the same here, if they are near each other.
//   In:  r5 things: +0 the device, +4 the weapon
//   Out: r3 = always 0
// (name unconfirmed)
H3_REPLACE_INT(8243B448, network_event_weapon_opens_device_apply, {
    const uint32_t things = ctx.r5.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 16);
    constexpr uint32_t kDevices = 400, kUnitsAndWeapons = 4099;  // kinds of objects, one bit each
    constexpr uint32_t kMarks = 276, kIsCarried = 4, kPlace = 32;
    const uint32_t device = Call(ctx, base, simulation_entity_get_object_of_kind, Load32(things), kDevices);
    const uint32_t user = Call(ctx, base, simulation_entity_get_object_of_kind, Load32(things + 4), kUnitsAndWeapons);
    if (device == kNone || user == kNone)
        return 0;
    // Is it free, and not more than 2 units away?
    const uint32_t userData = Data(ctx, user);
    if ((Load32(userData + kMarks) & kIsCarried) != 0)
        return 0;
    const uint32_t deviceData = Data(ctx, device);
    const auto Difference = [&](uint32_t axis) { return Single(Real(deviceData + kPlace + axis) - Real(userData + kPlace + axis)); };
    const double x = Difference(0), y = Difference(4), z = Difference(8);
    if (Single(y * y + Single(x * x + Single(z * z))) < Real(kNearSquared))
        Call(ctx, base, terminal_or_control_use, device, user);
    return 0;
})

// Gives the name of this kind of event: something in the match has happened.
//   Out: r3 = the address of the text
H3_REPLACE_INT(8243B520, engine_event_get_name, {
    return kEngineEventName;
})

// Tells how important this kind of event is, whether it may be sent, and how many bits it needs at least: something in the match has
// happened.
//   In:  r3 answerAt: the answer goes here
//        r5 event
//        r6 console
// (name unconfirmed)
H3_REPLACE_INT(8243B530, network_event_engine_event_get_importance, {
    const uint32_t answerAt = ctx.r3.u32, event = ctx.r5.u32, console = ctx.r6.u32;
    GuestFrame frame(ctx, base, 32);
    const uint32_t answerNow = Load32(answerAt);
    Store32(answerAt, answerNow & 0xFFFFFF);
    // Bit 23 says that it may be sent
    const uint32_t isAllowed = Call(ctx, base, engine_event_may_be_sent, 0u, event, console);
    const uint32_t allowedBit = uint32_t(uint8_t(isAllowed)) << 23;
    Store32(answerAt, (answerNow & 0x7FFFFF) | (allowedBit & 0x800000));
    // The low 23 bits say how many bits it needs
    const uint32_t bitsNeeded = Call(ctx, base, engine_event_get_fewest_bits, 0u, event);
    Store32(answerAt, (((answerNow & 0x7FFFFF) | (allowedBit & 0x800000)) & 0xFF800000) | (bitsNeeded & 0x7FFFFF));
    return answerAt;
})

// Gives the size of the bytes that belong to this kind of event: a player is to be thrown out.
H3_REPLACE_INT(8243B5B0, boot_request_get_size, {
    return 27;
})

// Gives the name of this kind of event: a player is to be thrown out.
//   Out: r3 = the address of the text
H3_REPLACE_INT(8243B5B8, boot_request_get_name, {
    return kBootEventName;
})

// Tells how this kind of event is sent: a player is to be thrown out. It takes 8 bits.
//   In:  r3 answerAt: the answer goes here: the lowest 23 bits how many bits it takes, bit 23 that it may be sent, from bit 25 on how
//          many things it has
H3_REPLACE_INT(8243B5C8, boot_request_get_importance, {
    const uint32_t answerAt = ctx.r3.u32;
    Store32(answerAt, 0x800008);
    return ctx.r3.u32;
})

// Tells whether a shared thing stands for the rules of the match that is played now.
//   In:  r3 kind: the functions of its kind (not needed)
//        r4 thing: the shared thing
//   Out: r3 = 1 if so
// (name unconfirmed)
H3_REPLACE_INT(8243B5D8, match_shared_is_for_engine, {
    const uint32_t thing = ctx.r4.u32;
    GuestFrame frame(ctx, base, 32);
    constexpr uint32_t kItsThing = 44;
    Call(ctx, base, engine_get_shared_kind);
    // Only while a match with rules is played: 1 to 10 are capture the flag, slayer and so on
    const uint32_t state = TlsSlot(ctx, tls::kGameEngineGlobals);
    const bool isPlayed = EngineOfMatch(ctx) != 0;
    return (isPlayed ? Load32(state + kItsThing) : kNone) == thing ? 1 : 0;
})

// Takes over what is shared about the match at its beginning.
//   In:  r3 kind: the functions of its kind
//        r6 beginState
//        r7 beginSize
//   Out: r3 = 1 if it belongs to this kind of match
// (name unconfirmed)
H3_REPLACE_INT(8243B668, match_shared_apply_begin_state, {
    const uint32_t kind = ctx.r3.u32, beginState = ctx.r6.u32, beginSize = ctx.r7.u32;
    GuestFrame frame(ctx, base, 48);
    const uint32_t engineWanted = CallMethod(ctx, base, kind, 0);
    const uint32_t engineNow = Call(ctx, base, engine_get_shared_kind, engineWanted);
    // Another kind of match: not for this one
    if (engineWanted != engineNow)
        return 0;
    const uint32_t engine = EngineOfMatch(ctx);
    CallMethod(ctx, base, engine, 260, beginState, beginSize);
    return 1;
})
