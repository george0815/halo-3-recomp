// Functions that send news to all consoles of a session, that search for games on the network, that measure how good a connection is,
// and that pack what a player does for the other consoles.
//
// They call other functions of the game or change its memory, in the same order as the original.
// H3Native/README.md explains how to read these functions; names are guesses.

#include <algorithm>
#include "game/shared_values.h"
#include "objects/call_helpers.h"
#include "replace.h"
#include "types/simulation_kinds.h"
#include "types/variables_menus.h"
#include "types/variables_network.h"

#include <bit>
#include <cmath>
#include <cstdint>

H3_GAME_FUNCTION(82080608, system_milliseconds);
H3_GAME_FUNCTION(82085528, datum_delete);
H3_GAME_FUNCTION(8208AF98, local_user_is_online);
H3_GAME_FUNCTION(820995C8, vector3d_from_angles);
H3_GAME_FUNCTION(820A8730, unit_control_begin);
H3_GAME_FUNCTION(820AAE70, datum_new);
H3_GAME_FUNCTION(820AC748, object_try_and_get_and_verify_type);
H3_GAME_FUNCTION(820AC7C0, datum_try_and_get);
H3_GAME_FUNCTION(820C1A90, vector3d_to_angles);
H3_GAME_FUNCTION(821342C8, object_is_moving);
H3_GAME_FUNCTION(8220E4E8, shared_queue_clear);
H3_GAME_FUNCTION(8220E6A0, shared_places_add);
H3_GAME_FUNCTION(8220E770, system_task_cancel);
H3_GAME_FUNCTION(822859E8, shared_heap_allocate);
H3_GAME_FUNCTION(823A1600, session_is_host);
H3_GAME_FUNCTION(823A1660, session_is_leaving);
H3_GAME_FUNCTION(823C9868, session_members_clear_reported);
H3_GAME_FUNCTION(823C9E28, session_find_console_by_secure_address);
H3_GAME_FUNCTION(823C9F90, bit_vector16_first_set);
H3_GAME_FUNCTION(823C9FE0, bit_vector16_next_set);
H3_GAME_FUNCTION(823CC8B0, session_peers_are_established);
H3_GAME_FUNCTION(823CE808, session_close);
H3_GAME_FUNCTION(823CF648, session_would_be_too_full);
H3_GAME_FUNCTION(823D1528, session_send_to_console);
H3_GAME_FUNCTION(823D1748, session_test_player_request);
H3_GAME_FUNCTION(823D2A68, session_search_translate_wish);
H3_GAME_FUNCTION(823D4490, target_pack);
H3_GAME_FUNCTION(823D45A0, target_unpack);
H3_GAME_FUNCTION(823D4678, unit_find_weapons_as_gunner);
H3_GAME_FUNCTION(823D47A8, player_state_pack_weapons);
H3_GAME_FUNCTION(823D8C30, session_is_established_host);
H3_GAME_FUNCTION(823D9568, connection_send);
H3_GAME_FUNCTION(823D9E28, connection_answer);
H3_GAME_FUNCTION(823DB510, connection_clear_address);
H3_GAME_FUNCTION(823FD310, sessions_find_by_id);
H3_GAME_FUNCTION(823FE040, system_session_get_flags);
H3_GAME_FUNCTION(823FE418, system_session_get_id);
H3_GAME_FUNCTION(823FE7A0, system_session_use_new_address);
H3_GAME_FUNCTION(823FE8A0, system_session_finish_change_of_host);
H3_GAME_FUNCTION(824098F0, shared_thing_note_change);
H3_GAME_FUNCTION(8240A9F0, shared_thing_find_object);
H3_GAME_FUNCTION(8240AAC0, object_get_own_shared_thing);
H3_GAME_FUNCTION(8240ABB8, object_get_foreign_shared_thing);
H3_GAME_FUNCTION(82418588, channel_close);
H3_GAME_FUNCTION(82424C78, session_choose_new_host_begin);
H3_GAME_FUNCTION(82582530, CloseHandle);
H3_GAME_FUNCTION(8258E5C0, memory_fill);  // memset
H3_GAME_FUNCTION(8259FBF8, XEnumerate);
H3_GAME_FUNCTION(82609AA0, XNetQosListen);
H3_GAME_FUNCTION(82609AC0, XNetQosLookup);
H3_GAME_FUNCTION(82609B40, XNetQosRelease);
H3_GAME_FUNCTION(82609B50, XNetQosGetListenStats);
H3_GAME_FUNCTION(826BC730, XFriendsCreateEnumerator);
H3_GAME_FUNCTION(826BDC08, XSessionSearchEx);

namespace
{
    using namespace h3::native::objects::call_helpers;
    using namespace h3::native::vars;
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
    constexpr uint32_t kFullTurn = 0x820249C8;  // 6.2831855: 360 degrees
    constexpr uint32_t kMinusOne = 0x82032938;  // -1
    constexpr uint32_t kTaskFunctions = 0x8203E204;  // the functions of any task that waits in the queue for the console's services
    constexpr uint32_t kFriendsText = 0x8204581C;  // the text "XFriendsCreateEnumerator"
    constexpr uint32_t kFriendsSearchFunctions = 0x82045838;  // the functions of the search for friends
    constexpr uint32_t kSessionSearchText = 0x8204585C;  // the text "session-search"
    constexpr uint32_t kSessionByIdText = 0x8204586C;  // the text "session-by-id-search"
    constexpr uint32_t kSessionSearchFunctions = 0x820458BC;  // the functions of the search for games that fit
    constexpr uint32_t kSessionByIdFunctions = 0x820458E0;  // the functions of the search for one game by its number
    constexpr uint32_t kQueryNumbers = 0x8273A2EC;  // the service's numbers for the kinds of searches
    constexpr uint32_t kContextNumbers = 0x8273A494;  // its numbers for settings that are chosen from a list (6)
    constexpr uint32_t kContextValues = 0x8273A4C8;  // its numbers for what can be chosen there
    constexpr uint32_t kPropertyNumbers = 0x8273A5B8;  // its numbers for settings that are numbers or texts
    constexpr uint32_t kSessionManager = 0x828C4484;  // the list of all sessions of this console
    // What time is it, in milliseconds? The clock may be held at one time
    uint32_t Now(PPCContext& ctx, uint8_t* base)
    {
        return Load8(kClockIsHeld) != 0 ? Load32(kHeldTime) : Call(ctx, base, system_milliseconds);
    }

    // Of the 32 buttons of a character only four are sent to the other consoles, each with its own bit
    uint32_t SentButtons(uint32_t buttons)
    {
        return (buttons & 3) | (buttons >> 11 & 1) << 2 | (buttons >> 14 & 1) << 3;
    }
}

// Forgets what the other consoles have already been told, so that all is sent again.
//   In:  r3 the session
//        r4 alsoValues: 1 to do that for the 47 shared settings, too
//   Out: r3 = a leftover
H3_REPLACE_INT(823D05B8, session_forget_what_was_told, {
    const uint32_t session = ctx.r3.u32, alsoValues = ctx.r4.u32;
    GuestFrame frame(ctx, base, 32);
    constexpr uint32_t kSettings = 0x67930, kSettingCount = 47, kKnownBy = 24, kBits = 40, kHasValue = 1, kReset = 60;
    const uint32_t left = Call(ctx, base, session_members_clear_reported, session + 32);
    if (!True(alsoValues))
        return left;
    Store32(session + 424432, 0);
    for (uint32_t i = 0; i < kSettingCount; ++i)
    {
        // One byte for each of the 16 consoles: what it knows about the setting
        const uint32_t setting = Load32(session + kSettings + i * 4), reset = Load32(Load32(setting) + kReset);
        SetToZero(setting + kKnownBy, 16);
        // A wish is forgotten, but not the value. Then the setting's own function clears the rest
        Store32(setting + kBits, Load32(setting + kBits) & kHasValue);
        CallIndirect(ctx, base, reset, setting, 0u, 0u, 0u, 0u, 0u, 0u, reset);
    }
    return ctx.r3.u32;
})

// While the consoles choose a new host, one of them leaves: takes it out. If it was the chosen one, the choice begins again.
//   In:  r3 the session
//        r4 peer: the place of the console
//   Out: r3 = a leftover
// (name unconfirmed)
H3_REPLACE_INT(823D0670, session_election_forget_console, {
    const uint32_t session = ctx.r3.u32, peer = ctx.r4.u32;
    GuestFrame frame(ctx, base, 16);
    const uint32_t chosenPeer = Load32(session + 424472);
    // Take its bit out of those who take part
    Store32(session + 424452, Load32(session + 424452) & ~ShiftBit(peer));
    if (chosenPeer != peer)
        return session;
    // It was the chosen one: nobody is chosen now, and the time for the choice (+424468) begins again
    Store8(session + 424488, 0);
    const uint32_t isHeld = Load8(kClockIsHeld);
    Store8(session + 424478, 0);
    Store32(session + 424472, kNone);
    if (isHeld != 0)
    {
        const uint32_t heldTime = Load32(kHeldTime);
        Store32(session + 424468, heldTime);
        return heldTime;
    }
    const uint32_t now = Call(ctx, base, system_milliseconds);
    Store32(session + 424468, now);
    return now;
})

// The host has changed, and the console's own network service must know that, too. Goes on with it when the part before is done.
//   In:  r3 the session
//        r4 step: the step now, 1 to 4
//   Out: r3 = the next step, or 0 when all is over
// (name unconfirmed)
H3_REPLACE_INT(823D06F8, session_change_of_host_step, {
    const uint32_t session = ctx.r3.u32, step = ctx.r4.u32;
    GuestFrame frame(ctx, base, 48);
    enum Step : uint32_t
    {
        kTakeAddress = 1,
        kTellNewHost = 2,
        kWaitForAnswers = 3,
        kWaitForAll = 4,
        kIsOver = 0
    };
    constexpr uint32_t kConnectionBytes = 4328, kConnections = 32, kHasNewAddress = 1 << 4, kPeerReestablish = 21, kIsConnected = 7;
    const uint32_t systemSession = Load32(session + 426736), flags = frame.Address(0), id = frame.Address(8);
    Call(ctx, base, system_session_get_flags, flags, systemSession);
    // The connection to the host of the session
    const auto HostConnection = [&] { return Load32(session + 19104 + Load32(session + 48) * 12); };
    switch (step)
    {
    case kTakeAddress:
    {
        if ((Load16(flags) & kHasNewAddress) == 0)
            return step;
        Call(ctx, base, system_session_use_new_address, systemSession);
        if (Load32(session + 24) != 1)
            return kTellNewHost;
        const uint32_t connections = Load32(session + 8), number = HostConnection(), connection = connections + number * kConnectionBytes;
        // The way over the old address isn't needed any more, unless it is closed already (0 to 2)
        if (int32_t(Load32(connection + 2628)) > 2)
        {
            Call(ctx, base, connection_clear_address, connections, number, 0u, 18u);
            Store8(connection + 2736, Load8(connection + 2736) & 0xFB);
        }
        Call(ctx, base, connection_answer, Load32(session + 8), 0u, number);
        return kTellNewHost;
    }
    case kTellNewHost:
    {
        // As soon as the connection stands, tell the new host that this console is ready, with the session's own number (8 bytes)
        const uint32_t connections = Load32(session + 8), number = HostConnection();
        if (Load32(connections + number * kConnectionBytes + 2728) != kIsConnected)
            return step;
        SetToZero(id, 8);
        Call(ctx, base, system_session_get_id, systemSession, id);
        if (number != kNone)
            Call(ctx, base, connection_send, connections, Load32(session + 16), number, 0u, kPeerReestablish, 8u, id);
        return kWaitForAnswers;
    }
    case kWaitForAnswers:
        // +19084 says that the new host has everybody's answer
        if (Load8(session + 19084) == 0)
            return step;
        Call(ctx, base, system_session_finish_change_of_host, systemSession);
        // A mark of all connections that was only needed for the change
        for (uint32_t i = 0; i < kConnections; ++i)
        {
            const uint32_t marks = Load32(session + 8) + i * kConnectionBytes + 2736;
            Store8(marks, Load8(marks) & 0xDF);
        }
        return kWaitForAll;
    case kWaitForAll:
        return True(Call(ctx, base, session_peers_are_established, session + 32)) ? uint32_t(kIsOver) : step;
    default:
        return step;
    }
})

// Tells the host again and again that this console wants to leave, until the answer comes.
//   In:  r3 the session
//   Out: r3 = a leftover
H3_REPLACE_INT(823D0BC0, session_ask_to_leave, {
    const uint32_t session = ctx.r3.u32;
    GuestFrame frame(ctx, base, 48);
    constexpr uint32_t kLastAsked = 424456, kConnectionBytes = 4328, kIsConnected = 7, kLeave = 12, kLeaveBytes = 8;
    // The first time at once, and then not too often
    if (const uint32_t lastTime = Load32(session + kLastAsked); lastTime != kNone)
        if (const uint32_t now = Now(ctx, base); int32_t(now - lastTime) <= int32_t(Load32(kLeaveRepeat)))
            return now;
    const uint32_t message = frame.Address(0);
    SetToZero(message, kLeaveBytes);
    Call(ctx, base, system_session_get_id, Load32(session + 426736), message);
    // Tell it to the host: on the connection, if there is one, and also as a single message
    const uint32_t connection = Load32(session + 19104 + Load32(session + 48) * 12);
    if (connection != kNone)
    {
        const uint32_t connections = Load32(session + 8);
        if (Load32(connections + connection * kConnectionBytes + 2728) == kIsConnected)
            Call(ctx, base, connection_send, connections, Load32(session + 16), connection, 0u, kLeave, kLeaveBytes, message);
        Call(ctx, base, connection_send, Load32(session + 8), Load32(session + 16), connection, 1u, kLeave, kLeaveBytes, message);
    }
    const uint32_t now = Now(ctx, base);
    Store32(session + kLastAsked, now);
    return now;
})

// A new host was chosen: tells each console the new session. The chosen one is told last: when all others are noted, or when some time has
// passed.
//   In:  r3 session: the session {.., +424456 the chosen one, +424460 since when, +424468 who was told, +424472 and +424476 who is noted, ..}
//   Out: r3 = always -1
H3_REPLACE_INT(823D0CE0, session_election_tell_choice, {
    const uint32_t session = ctx.r3.u32;
    GuestFrame frame(ctx, base, 176);
    constexpr uint32_t kIsConnected = 7, kHostReestablish = 19, kMessageBytes = 72, kSystemSessionBytes = 1592;
    // Is every console noted already, or has it taken too long?
    const uint32_t noted = ShiftBit(Load32(session + 424456)) | Load32(session + 424476) | Load32(session + 424472);
    const bool mayTellAll = noted == Load32(session + 68)
        || int32_t(Now(ctx, base) - Load32(session + 424460)) >= int32_t(Load32(kElectionRepeat));
    const uint32_t members = session + 32, message = frame.Address(0);
    for (uint32_t i = Call(ctx, base, bit_vector16_first_set, members); i != kNone; i = Call(ctx, base, bit_vector16_next_set, members, i))
    {
        const uint32_t bit = ShiftBit(i);
        // The one who was chosen is told last, and nobody twice
        if ((i == Load32(session + 424456) && !mayTellAll) || (Load32(session + 424468) & bit) != 0)
            continue;
        const uint32_t connection = Load32(session + (i + 1592) * 12), connections = Load32(session + 8);
        if (connection == kNone || Load32(connections + connection * 4328 + 2728) != kIsConnected)
            continue;
        // {the session's number (8 bytes), +8 where the new host is, +68 its user}
        SetToZero(message, kMessageBytes);
        const uint32_t systemSession = Load32(session + 426736), offset = systemSession * kSystemSessionBytes;
        Call(ctx, base, system_session_get_id, systemSession, message);
        Call(ctx, base, memory_copy, message + 8, kSystemSessionNewAddress + offset, 60u);
        Store32(message + 68, Load32(kSystemSessionUser + offset));
        Call(ctx, base, connection_send, connections, Load32(session + 16), connection, 0u, kHostReestablish, kMessageBytes, message);
        Store32(session + 424468, Load32(session + 424468) | bit);
    }
    return kNone;
})

// Asks the host for the newest facts about the session, when none have come for a while.
//   In:  r3 the session
//   Out: r3 = a leftover
H3_REPLACE_INT(823D1278, session_ask_for_update, {
    constexpr uint32_t kMembers = 32, kHostsPeer = 48, kPeerConnections = 19072, kLastNews = 426716, kLastAsked = 426720;  // in the session
    constexpr uint32_t kConnectionSize = 4328, kConnectionState = 2728, kIsConnected = 7;
    constexpr uint32_t kAskForNews = 25, kMessageSize = 28;
    const uint32_t session = ctx.r3.u32;
    GuestFrame frame(ctx, base, 112);
    const uint32_t connection = Load32(session + kMembers + kPeerConnections + Load32(session + kHostsPeer) * 12);
    if (Load32(Load32(session + 8) + connection * kConnectionSize + kConnectionState) != kIsConnected)
        return 0;
    // The host itself has the newest facts already
    if (True(Call(ctx, base, session_is_leaving, session)))
        return 0;
    const auto Now = [&] { return Load8(kClockIsHeld) != 0 ? Load32(kHeldTime) : Call(ctx, base, system_milliseconds); };
    // Has more time passed since then than a setting says? Always, if it never happened
    const auto IsLongAgo = [&](uint32_t time, uint32_t setting) { return time == kNone || int32_t(Now() - time) > int32_t(Load32(setting)); };
    if (!IsLongAgo(Load32(session + kLastNews), kUpdateQuietTime) || !IsLongAgo(Load32(session + kLastAsked), kUpdateRepeat))
        return 0;

    // The question {the number of the player's profile (8 bytes), four times -1, 0}
    const uint32_t message = frame.Address(0);
    for (uint32_t i = 0; i < kMessageSize; i += 4)
        Store32(message + i, 0);
    Call(ctx, base, system_session_get_id, Load32(session + 426736), message);
    for (uint32_t i = 8; i < 24; i += 4)
        Store32(message + i, kNone);
    Store32(message + 24, 0);
    Call(ctx, base, connection_send, Load32(session + 8), Load32(session + 16), connection, 1u, kAskForNews, kMessageSize, message);
    Store32(session + kLastAsked, Now());
    return 0;
})

// The connection to the host is lost: looks for a new host if enough consoles are there, else closes the session.
//   In:  r3 the session
//   Out: r3 = what the called function leaves
H3_REPLACE_INT(823D1400, session_host_is_lost, {
    const uint32_t session = ctx.r3.u32;
    GuestFrame frame(ctx, base, 16);
    constexpr uint32_t kEstablished = 8, kConsoleSize = 280, kConnectionSize = 4328, kLastClosed = 2, kHostIsLost = 17;
    const auto IsMember = [&] { return Load32(session + 424440) >= 4 && Load32(session + 424440) < 10; };
    const auto Console = [&] { return session + 108 + Load32(session + 19092) * kConsoleSize; };
    // This console must be a member, but not the host. Somebody else must be there, and this console must take part fully
    if (True(Call(ctx, base, session_is_leaving, session)) || !IsMember() || True(Call(ctx, base, session_is_host, session)) ||
        Load32(session + 40) == kNone || int32_t(Load32(session + 64)) <= 1 || Load32(Console()) != kEstablished)
    {
        return Call(ctx, base, session_close, session);
    }
    // End the connection to the old host, if it is still open
    const uint32_t connection = Load32(session + 19104 + Load32(session + 48) * 12), connectionAt = Load32(session + 8)
        + connection * kConnectionSize;
    if (int32_t(Load32(connectionAt + 2628)) > int32_t(kLastClosed))
        Call(ctx, base, channel_close, connectionAt + 56, kHostIsLost);
    return Call(ctx, base, session_choose_new_host_begin, session);
})

// Sends a message to one console of the session.
//   In:  r3 the session
//        r4 how: 0 over the connection, 1 as a single packet that may get lost, 2 over the connection if there is one
//        r5 peer: the place of the console
//        r6 kind: the kind of message
//        r7 size: its size
//        r8 message: its bytes
//   Out: r3 = a leftover
H3_REPLACE_INT(823D1528, session_send_to_console, {
    const uint32_t session = ctx.r3.u32, how = ctx.r4.u32, peer = ctx.r5.u32, kind = ctx.r6.u32, size = ctx.r7.u32, message = ctx.r8.u32;
    GuestFrame frame(ctx, base, 64);
    // 12 bytes for each console, from +19100 on, with the number of its connection
    const uint32_t connection = Load32((peer + 1592) * 12 + session);
    if (connection == kNone)
        return session;
    if (how != 0)
    {
        if (how != 2)
        {
            if (how != 1)
                return session;
            return Call(ctx, base, connection_send, Load32(session + 8), Load32(session + 16), connection, 1u, kind, size, message);
        }
        // 7: the connection works
        if (Load32(connection * 4328 + Load32(session + 8) + 2728) != 7)
            return Call(ctx, base, connection_send, Load32(session + 8), Load32(session + 16), connection, 1u, kind, size, message);
    }
    const uint32_t left = Call(ctx, base, connection_send, Load32(session + 8), Load32(session + 16), connection, 0u, kind, size, message);
    if (how != 1 && how != 2)
        return left;
    return Call(ctx, base, connection_send, Load32(session + 8), Load32(session + 16), connection, 1u, kind, size, message);
})

// Sends a message to all consoles of the session.
//   In:  r3 the session
//        r4 how: 0 over the connection, 1 as a single packet that may get lost, 2 over the connection if there is one
//        r5 kind: the kind of message
//        r6 size: its size
//        r7 message: its bytes
//   Out: r3 = a leftover
H3_REPLACE_INT(823D15E8, session_send_to_all, {
    const uint32_t session = ctx.r3.u32, how = ctx.r4.u32, kind = ctx.r5.u32, size = ctx.r6.u32, message = ctx.r7.u32;
    GuestFrame frame(ctx, base, 64);
    const uint32_t members = session + 32;
    // One bit for each place that is taken
    const uint32_t first = Call(ctx, base, bit_vector16_first_set, members);
    if (first == kNone)
        return first;
    // One after the other
    for (uint32_t peer = first; peer != kNone; peer = Call(ctx, base, bit_vector16_next_set, members, peer))
        Call(ctx, base, session_send_to_console, session, how, peer, kind, size, message);
    return ctx.r3.u32;
})

// The host tests whether consoles that want to join may do so.
//   In:  r3 the session
//        r4 request: what they want: +16 how many consoles, then the consoles, then the players
//   Out: r3 = 0 if they may, else the reason why not
H3_REPLACE_INT(823D1B38, session_test_join_request, {
    enum Reason : uint32_t { kMayJoin = 0, kNotOpen = 5, kNotTheHost = 6, kTooFull = 7, kTooManyAtOneConsole = 8, kNobodyPlays = 19 };
    constexpr uint32_t kUsers = 4;
    const uint32_t session = ctx.r3.u32, request = ctx.r4.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 144);
    // Only the host can say it
    if (!True(Call(ctx, base, session_is_host, session)))
        return uint32_t(kNotTheHost);
    // Is the session open? {+20400 bits: 1 if what follows is known, .., +20408 and +20416 (byte) not 0: closed}
    if ((Load32(session + 20400) & 1) != 0 && (Load32(session + 20408) != 0 || Load8(session + 20416) != 0))
        return uint32_t(kNotOpen);

    // Go through the consoles that want to join {the address (36 bytes), +40 for each user the number of the player in the request, or kNone}.
    // Count what comes in addition to what is in the session already
    uint32_t moreConsoles = Load32(request + 16), morePlayers = 0;
    for (uint32_t i = 0; int32_t(i) < int32_t(Load32(request + 16)); ++i)
    {
        const uint32_t console = request + 20 + i * 56;
        const uint32_t known = Call(ctx, base, session_find_console_by_secure_address, session + 32, console);
        uint32_t playersHere = 0;
        for (uint32_t user = 0; user < kUsers; ++user)
        {
            const uint32_t number = Load32(console + 40 + user * 4);
            if (number == kNone)
                continue;
            // A player of the request: {who it is (8 bytes; 0: nobody), .., +17 (byte) comes in any case, +18 (byte) is invited}
            const uint32_t player = request + 920 + number * 64;
            if (Load64(player) == 0)
                continue;
            Store8(frame.Address(7), 0);  // the ninth argument, on the stack
            const uint32_t reason = Call(ctx, base, session_test_player_request, session, player, known, user, 0u, Load8(player + 17),
                Load8(player + 18));
            if (reason != kMayJoin)
                return reason;
            ++playersHere;
        }
        if (int32_t(playersHere) > int32_t(Load32(kMostPlayersOfConsole)))
            return uint32_t(kTooManyAtOneConsole);
        if (playersHere == 0)
            return uint32_t(kNobodyPlays);
        morePlayers += playersHere;
        // It is in the session already: this and its players are counted there
        if (known != kNone)
        {
            morePlayers -= Load32(session + 328 + known * 280);
            --moreConsoles;
        }
    }
    // Is there enough room?
    return uint32_t(True(Call(ctx, base, session_would_be_too_full, session, moreConsoles, morePlayers)) ? kTooFull : kMayJoin);
})

// The host sets who may join. If it is another choice than before, all consoles must be told again.
//   In:  r3 the setting: +24 one byte for each console that has it already, +44 the choice
//        r4 choice: the choice (four numbers)
//   Out: r3 = 1, or 0 if this console isn't the host
H3_REPLACE_INT(823D1DE0, privacy_choice_set, {
    const uint32_t setting = ctx.r3.u32, choice = ctx.r4.u32;
    constexpr uint32_t kValue = 44, kValueBytes = 16;
    GuestFrame frame(ctx, base, 32);
    if (!True(Call(ctx, base, session_is_established_host, setting)))
        return 0;
    if (!h3::native::shared_values::IsNew(setting, kValue, choice, kValueBytes))
        return 1;
    // Keep it, and note that no console has it yet. The value's first function hears of the change
    Copy(setting + kValue, choice, kValueBytes);
    h3::native::shared_values::NoteNewValue(setting);
    CallMethod(ctx, base, setting, 0);
    return 1;
})

// Does nothing.
H3_REPLACE_INT(823D2048, unused_function_823d2048, {
    return ctx.r3.u32;
})

// Notes that something about a shared thing has changed, so that the others are told. Only the host does it.
//   In:  r3 thing: the shared thing
//        r5 change: which parts have changed
//   Out: r3 = a leftover
H3_REPLACE_INT(823D2050, shared_thing_tell_change, {
    const uint32_t thing = ctx.r3.u32, change = ctx.r5.u32;
    const uint32_t world = Load32(kSimulationWorld);
    const uint32_t worldKind = Load32(world + 8);
    // 7 is the host of a match, 8 a client of it. In the campaign (3 to 6) all consoles work the same out for themselves
    if (!h3::native::simulation_world::IsDistributed(worldKind))
        return thing;
    if (h3::native::simulation_world::IsClient(worldKind))
        return thing;
    const uint32_t distributed = Load32(world + 4);
    // The low 10 bits of the number are the place in the table. Bit 4 there: it was told to the others
    if (((uint32_t(Load8((((thing & 0x3FF) + 17) << 2) + Load32(distributed + 4256)))) & 4) == 0)
        return thing;
    return Call(ctx, base, shared_thing_note_change, distributed + 4248, thing, change, 1u);
})

// Does nothing.
H3_REPLACE_INT(823D20E8, unused_function_823d20e8, {
    return ctx.r3.u32;
})

// Says whether a shared thing exists and stands for an object of the level, such as a character, a weapon or a vehicle.
//   In:  r3 thing: the shared thing
//   Out: r3 = 1 or 0
// (name unconfirmed)
H3_REPLACE_INT(823D2418, shared_thing_is_object, {
    const uint32_t thing = ctx.r3.u32;
    if (thing == kNone)
        return 0;
    const uint32_t world = Load32(kSimulationWorld);
    const uint32_t worldKind = Load32(world + 8);
    // There are shared things only in a match: 7 is its host, 8 a client
    if (!h3::native::simulation_world::IsDistributed(worldKind))
        return 0;
    const uint32_t distributed = Load32(world + 4);
    const uint32_t offset = (thing & 0x3FF) * 40;
    const uint32_t things = distributed + 4248;
    const uint32_t entry = offset + things;
    // 40 bytes for each. The number has a salt in its upper bits, so an old number doesn't fit any more
    if (Load32(entry + 16) != thing)
        return 0;
    const uint32_t facts = entry + 16;
    if (facts == 0)
        return 0;
    // The kinds 14 (a character) to 21 (doors and lifts) are objects. Those before are the rules, the points, the players ..
    if ((Load32(entry + 20) - 14) > 7)
        return 0;
    return 1;
})

// Takes a search for friends down: closes it, and takes it out of the queue if it still waits.
//   In:  r3 the search
//   Out: r3 = a leftover
H3_REPLACE_INT(823D2510, friends_search_destroy, {
    const uint32_t search = ctx.r3.u32;
    GuestFrame frame(ctx, base, 16);
    const uint32_t handle = Load32(search + 12);
    // This is what a compiler writes for taking an object down: first the part for friends ..
    Store32(search, kFriendsSearchFunctions);
    uint32_t left = handle;
    if (handle != 0 && handle != kNone)
    {
        const uint32_t leftClosed = Call(ctx, base, CloseHandle, handle);
        Store32(search + 12, kNone);
        left = leftClosed;
    }
    const uint32_t state = SignedShort(search + 6);
    // .. then the part that all tasks have
    Store32(search, kTaskFunctions);
    // 1 to 3: it still waits or runs
    if (!(state == 1 || state == 2 || state == 3))
        return left;
    return Call(ctx, base, system_task_cancel, search);
})

// Gives the name of this kind of search.
//   Out: r3 = the text
H3_REPLACE_INT(823D25B0, friends_search_get_name, {
    return kFriendsText;
})

// Asks the network service of the console for the list of friends of a user (up to 100).
//   In:  r3 the search: +8 which user
//        r4 request: how the console tells that it is done
//   Out: r3 = a code; 997 if it runs now
H3_REPLACE_INT(823D25C0, friends_search_begin, {
    constexpr uint32_t kMostFriends = 100, kResultsSize = 0x4C90, kUserSize = 2512;
    constexpr uint32_t kRunsNow = 997, kFailed = 0x80004005;
    // In the search: which user, the handle of the list, and where the friends are put
    constexpr uint32_t kUser = 8, kHandle = 12, kResults = 16;
    const uint32_t search = ctx.r3.u32, request = ctx.r4.u32;
    GuestFrame frame(ctx, base, 48);
    const uint32_t size = frame.Address(0);
    Store32(size, 0);
    uint32_t code = kFailed;
    if (True(Call(ctx, base, local_user_is_online, kConsoleUsers + Load32(search + kUser) * kUserSize)))
    {
        // Make the list, and then have it filled
        code = Call(ctx, base, XFriendsCreateEnumerator, Load32(search + kUser), 0u, kMostFriends, size, search + kHandle);
        if (code == 0)
            code = Call(ctx, base, XEnumerate, Load32(search + kHandle), search + kResults, kResultsSize, 0u, request);
    }
    // It doesn't run: give the list back
    if (const uint32_t handle = Load32(search + kHandle); code != kRunsNow && handle != 0 && handle != kNone)
    {
        Call(ctx, base, CloseHandle, handle);
        Store32(search + kHandle, kNone);
    }
    return code;
})

// Notes how many friends were found.
//   In:  r3 the search
//        r4 count: how many
H3_REPLACE_INT(823D2688, friends_search_set_count, {
    const uint32_t search = ctx.r3.u32, count = ctx.r4.u32;
    Store32(search + 19616, count);
    return ctx.r3.u32;
})

// Closes the search for friends.
//   In:  r3 the search
//   Out: r3 = a leftover
H3_REPLACE_INT(823D2690, friends_search_close, {
    const uint32_t search = ctx.r3.u32;
    GuestFrame frame(ctx, base, 16);
    const uint32_t handle = Load32(search + 12);
    if (handle == 0)
        return 0;
    if (handle == kNone)
        return handle;
    // +12 is the console's own number for the search
    const uint32_t left = Call(ctx, base, CloseHandle, handle);
    Store32(search + 12, kNone);
    return left;
})

// Takes a search for friends out of the queue, and closes it.
//   In:  r3 the search
//   Out: r3 = a leftover
H3_REPLACE_INT(823D26D8, friends_search_clear, {
    const uint32_t search = ctx.r3.u32;
    GuestFrame frame(ctx, base, 16);
    Call(ctx, base, shared_queue_clear, search);
    const uint32_t handle = Load32(search + 12);
    if (handle == 0)
        return 0;
    if (handle == kNone)
        return handle;
    // +12 is the console's own number for the search
    const uint32_t left = Call(ctx, base, CloseHandle, handle);
    Store32(search + 12, kNone);
    return left;
})

// Gives the name of this kind of search.
//   Out: r3 = the text
H3_REPLACE_INT(823D2728, session_search_get_name, {
    return kSessionSearchText;
})

// Asks the network service of the console for up to 50 games that fit.
//   In:  r3 the search: what is wanted, and the room for the answer
//        r4 request: how the console tells that it is done
//   Out: r3 = a code
// (name unconfirmed)
H3_REPLACE_INT(823D2738, session_search_begin, {
    const uint32_t search = ctx.r3.u32, request = ctx.r4.u32;
    GuestFrame frame(ctx, base, 48);
    // The last arguments of XSessionSearchEx are given on the stack: the size of the room, the room, and the request
    Store32(frame.Address(20), request);
    const uint32_t howManyContexts = Load32(search + 69656);
    const uint32_t howManyProperties = Load32(search + 69708);
    Store32(frame.Address(12), search + 8);
    const uint32_t user = Load32(search + 69652);
    const uint32_t query = Load32(search + 69648);
    // The room is 68 KB
    Store32(search + 69640, 0x11000);
    const uint32_t resultSizeAt = search + 0x11008;
    Store32(frame.Address(4), resultSizeAt);
    // At most 50 games. Settings that are chosen from a list ("contexts", 8 bytes each) and those that are numbers ("properties", 24 bytes)
    return Call(ctx, base, XSessionSearchEx, query, user, 50u, 1u, uint32_t(uint16_t(howManyProperties)), uint32_t(uint16_t(howManyContexts)),
        search + 0x11050, search + 0x1101C);
})

// Gives the name of this kind of search.
//   Out: r3 = the text
H3_REPLACE_INT(823D27E0, session_by_id_search_get_name, {
    return kSessionByIdText;
})

// Makes the two searches for games: one for all games that fit, and one by the number of a game.
//   Out: r3 = the second search
H3_REPLACE_INT(823D2828, session_searches_initialize, {
    GuestFrame frame(ctx, base, 32);
    // Nobody may use them until both are there
    Store32(kSearchesAreReady, 0);
    Store32(kSessionSearch, 0);
    Store32(kSessionByIdSearch, 0);
    // Its beginning is the same as in every task: {functions, +4 and +6 its state}
    const uint32_t search = Call(ctx, base, shared_heap_allocate, 0x11230u);
    if (search == 0)
        Store32(kSessionSearch, 0);
    else
    {
        Store16(search + 4, 0);
        Store16(search + 6, 0);
        Store32(search, kSessionSearchFunctions);
        Store32(kSessionSearch, search);
    }
    // The same for the other one, which needs less room because it has no settings
    const uint32_t searchById = Call(ctx, base, shared_heap_allocate, 0x11018u);
    if (searchById == 0)
        Store32(kSessionByIdSearch, 0);
    else
    {
        Store16(searchById + 4, 0);
        Store16(searchById + 6, 0);
        Store32(searchById, kSessionByIdFunctions);
        Store32(kSessionByIdSearch, searchById);
    }
    // Now they can be used, or those of them for which there was memory
    Store8(kSearchesAreReady, 1);
    return searchById;
})

// Starts a search for games.
//   In:  r3 wanted: what kind of game is wanted
//   Out: r3 = what the called function leaves, or 0 if the wish can't be translated
H3_REPLACE_INT(823D28F0, session_search_start, {
    const uint32_t wanted = ctx.r3.u32;
    GuestFrame frame(ctx, base, 576);
    Store32(frame.Address(0), 0);
    // Begin with everything 0
    Call(ctx, base, memory_fill, frame.Address(4), 0u, 540u);
    const uint32_t isGood = Call(ctx, base, session_search_translate_wish, wanted, frame.Address(0));
    if (!True(isGood))
        return 0;
    const uint32_t search = Load32(kSessionSearch);
    Call(ctx, base, memory_copy, search + 0x11010, frame.Address(0), 544u);
    Store32(search + 69640, 0);
    return Call(ctx, base, shared_places_add, Load32(kSessionSearch));
})

// Gives the state of the search for games: 0 none, 1 it runs, 2 it is done, 3 it has failed.
//   Out: r3 = the state
H3_REPLACE_INT(823D2988, session_search_get_state, {
    const uint32_t state = SignedShort(Load32(kSessionSearch) + 6);
    if (state > 5 || state == 0)
        return 0;
    // A task's own states: 1 to 3 it waits or runs, 4 it went well, 5 it has failed
    if (state == 1 || state == 2 || state == 3)
        return 1;
    if (state == 4)
        return 2;
    return 3;
})

// Gives the state of the search for one game: 0 none, 1 it runs, 2 it is done, 3 it has failed.
//   Out: r3 = the state
H3_REPLACE_INT(823D29F8, session_by_id_search_get_state, {
    const uint32_t state = SignedShort(Load32(kSessionByIdSearch) + 6);
    if (state > 5 || state == 0)
        return 0;
    // A task's own states: 1 to 3 it waits or runs, 4 it went well, 5 it has failed
    if (state == 1 || state == 2 || state == 3)
        return 1;
    if (state == 4)
        return 2;
    return 3;
})

// Translates the wanted kind of game into the numbers that the network service of the console knows.
//   In:  r3 wanted: what kind of game is wanted
//        r4 query: gets the numbers
//   Out: r3 = 1 if all could be translated
H3_REPLACE_INT(823D2A68, session_search_translate_wish, {
    const uint32_t wanted = ctx.r3.u32, query = ctx.r4.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    // What kind of search, for which user, and how many settings that are chosen from a list
    const uint32_t kind = Load32(wanted), contexts = Load32(wanted + 496), user = Load32(wanted + 4);
    Store32(query + 8, contexts);
    const uint32_t queryNumber = Load32(kQueryNumbers + kind * 4);
    Store32(query + 4, user);
    Store32(query, queryNumber);
    bool isGood = true;
    // {which setting, what is chosen}: both have a number of their own for the service. -1 in a table: it doesn't know it
    for (int32_t i = 0; i < int32_t(contexts); ++i)
    {
        const uint32_t from = wanted + 500 + uint32_t(i) * 8, to = query + 12 + uint32_t(i) * 8;
        const uint32_t chosen = Load32(from + 4), setting = Load32(kContextNumbers + Load32(from) * 4);
        const uint32_t value = Load32(kContextValues + chosen * 4);
        Store32(to, setting);
        Store32(to + 4, value);
        isGood = isGood && setting != kNone && value != kNone;
    }
    // Settings that are numbers {which, +8 the value: kind and number}
    const uint32_t properties = Load32(wanted + 8);
    Store32(query + 60, properties);
    for (int32_t i = 0; i < int32_t(properties); ++i)
    {
        const uint32_t from = wanted + 16 + uint32_t(i) * 24, to = query + 64 + uint32_t(i) * 24;
        const uint32_t which = Load32(from);
        const uint64_t second = Load64(from + 16);
        const uint32_t setting = Load32(kPropertyNumbers + which * 4);
        Store64(to + 8, Load64(from + 8));
        Store64(to + 16, second);
        Store32(to, setting);
        isGood = isGood && setting != kNone;
    }
    return isGood ? 1 : 0;
})

// Translates the games that the network service has found into the numbers of the game.
//   In:  r3 found: the games: +0 how many, +4 where they are
//        r4 results: gets the games
//   Out: r3 = 1 if all could be translated
// (name unconfirmed)
H3_REPLACE_INT(823D2BB8, session_search_translate_results, {
    // A game as the network service gives it (XSESSION_SEARCHRESULT)
    constexpr uint32_t kFoundSize = 92, kAddressSize = 60, kPlaces = 60, kPropertyCount = 76, kContextCount = 80;
    constexpr uint32_t kProperties = 84, kContexts = 88;
    // And as the game keeps it: {the name of the host, +64 address, +124 free and used places, +140 how many properties, +144 the
    // properties, +216 how many contexts, +220 the contexts}
    constexpr uint32_t kMostGames = 50, kGameSize = 240, kNameLetters = 33, kMostProperties = 3, kPropertySize = 24;
    constexpr uint32_t kMostContexts = 2, kContextSize = 8, kNumbers = 59, kHostName = 2;
    const uint32_t found = ctx.r3.u32, results = ctx.r4.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 80);
    // Which entry of a table is this number? That is the game's own number for it
    const auto Find = [](uint32_t table, uint32_t count, uint32_t number) -> uint32_t {
        for (uint32_t i = 0; i < count; ++i)
            if (Load32(table + i * 4) == number)
                return i;
        return kNone;
    };
    Store32(results, Load32(found));
    if (Load32(found) > kMostGames)
        return 0;
    for (uint32_t i = 0; i < Load32(found); ++i)
    {
        const uint32_t from = Load32(found + 4) + i * kFoundSize, to = results + 8 + i * kGameSize;
        Call(ctx, base, memory_copy, to + 64, from, kAddressSize);
        Copy(to + 124, from + kPlaces, 16);

        // Settings that are chosen from a list: which setting, and what is chosen
        Store32(to + 216, std::min(Load32(from + kContextCount), kMostContexts));
        for (uint32_t k = 0; k < Load32(to + 216); ++k)
        {
            const uint32_t context = Load32(from + kContexts) + k * kContextSize, contextTo = to + 220 + k * kContextSize;
            // The original gives the service's number here, not the game's, when it is known. Nobody seems to need it
            const uint32_t setting = Load32(context);
            Store32(contextTo, Find(kContextNumbers, 6, setting) != kNone ? setting : kNone);
            Store32(contextTo + 4, Find(kContextValues, kNumbers, Load32(context + 4)));
        }

        // Settings that are numbers or texts {which, +8 the value as the service gives it: kind and number, or text}
        Store32(to + 140, std::min(Load32(from + kPropertyCount), kMostProperties));
        for (uint32_t k = 0; k < Load32(to + 140); ++k)
        {
            const uint32_t property = Load32(from + kProperties) + k * kPropertySize, propertyTo = to + 144 + k * kPropertySize;
            const uint32_t which = Find(kPropertyNumbers, kNumbers, Load32(property));
            Store32(propertyTo, which);
            Store64(propertyTo + 8, Load64(property + 8));
            Store64(propertyTo + 16, Load64(property + 16));
            if (which != kHostName)
                continue;
            // The name of the player who opened the game: keep the text itself, the service's memory will soon be gone
            const uint32_t name = Load32(propertyTo + 20);
            for (uint32_t letter = 0; letter < kNameLetters; ++letter)
            {
                const uint32_t code = Load16(name + letter * 2);
                Store16(to + letter * 2, code);
                if (code == 0)
                    break;
            }
            Store32(propertyTo + 20, to);
        }
    }
    return 1;
})

// Begins to measure how fast up to 64 other consoles can be reached.
//   In:  r3 kind: 0 or 1: which settings to use
//        r4 count: how many consoles
//        r5 consoles: their addresses and keys (60 bytes each)
//        r6 speed: how much may be sent, or kNone for the usual setting
//   Out: r3 = the number of the measurement, or kNone
H3_REPLACE_INT(823D2F40, connections_measure_begin, {
    const uint32_t kind = ctx.r3.u32, count = ctx.r4.u32, consoles = ctx.r5.u32, speed = ctx.r6.u32;
    GuestFrame frame(ctx, base, 880);
    constexpr uint32_t kMost = 64, kConsoleBytes = 60, kEntryBytes = 12;
    if (Load8(kMeasuringIsReady) == 0)
        return kNone;
    const uint32_t tries = Load32(kMeasureTries + kind * 4), mostSpeed = speed == kNone ? Load32(kMeasureSpeed + kind * 4) : speed;
    const uint32_t those = int32_t(count) > int32_t(kMost) ? kMost : count;
    // The system wants three lists, with the places of each console's session number, key and address
    const uint32_t result = frame.Address(32), keys = frame.Address(48), ids = frame.Address(304), addresses = frame.Address(560);
    for (uint32_t i = 0; int32_t(i) < int32_t(those); ++i)
    {
        const uint32_t console = consoles + i * kConsoleBytes;
        Store32(ids + i * 4, console);
        Store32(keys + i * 4, console + 8);
        Store32(addresses + i * 4, console + 24);
    }
    // The arguments 9 to 12 lie on the stack: how much may be sent, no marks, no event, and where the answer goes
    Store32(frame.Address(4), mostSpeed);
    Store32(frame.Address(20), 0);
    Store32(frame.Address(12), 0);
    Store32(frame.Address(28), result);
    // The console measures by itself
    if (Call(ctx, base, XNetQosLookup, those, addresses, ids, keys, 0u, 0u, 0u, tries) != 0)
        return kNone;
    const uint32_t measurement = Call(ctx, base, datum_new, Load32(kMeasurements));
    if (measurement != kNone)
    {
        // Remember that this is running
        const uint32_t entry = Load32(Load32(kMeasurements) + 68) + (measurement & 0xFFFF) * kEntryBytes;
        Store32(entry + 4, 1);
        Store32(entry + 8, Load32(result));
    }
    else
        // There is no room to remember it: take it back
        Call(ctx, base, XNetQosRelease, Load32(result));
    return measurement;
})

// Ends a measurement and gives its memory back.
//   In:  r3 measurement: the number of the measurement
//   Out: r3 = a leftover
H3_REPLACE_INT(823D3088, connections_measure_end, {
    const uint32_t measurement = ctx.r3.u32;
    GuestFrame frame(ctx, base, 32);
    if (Load8(kMeasuringIsReady) == 0)
        return measurement;
    // +8 is what the console has written down for this measurement
    const uint32_t entry = Call(ctx, base, datum_try_and_get, Load32(kMeasurements), measurement);
    if (entry == 0)
        return 0;
    const uint32_t code = Call(ctx, base, XNetQosRelease, Load32(entry + 8), measurement);
    // 0: it worked
    if (code == 0)
        Store32(entry + 8, 0);
    return Call(ctx, base, datum_delete, Load32(kMeasurements), measurement);
})

// Says whether a measurement is complete.
//   In:  r3 measurement: the number of the measurement
//   Out: r3 = 1 or 0; 1 if there is none
H3_REPLACE_INT(823D30F0, connections_measure_is_done, {
    const uint32_t measurement = ctx.r3.u32;
    GuestFrame frame(ctx, base, 16);
    // Without anything that measures there is nothing to wait for
    if (Load8(kMeasuringIsReady) == 0)
        return 1;
    const uint32_t entry = Call(ctx, base, datum_try_and_get, Load32(kMeasurements), measurement);
    if (entry != 0)
        return (Load32(Load32(entry + 8) + 4) == 0 ? 1u : 0u);
    return 1;
})

// Gives what was measured for one console: how many tries, how long the way takes, and how much can be sent.
//   In:  r3 measurement: the number of the measurement
//        r4 console: which of the consoles
//        r5 result: gets eight numbers
//   Out: r3 = 1 if there is a result
H3_REPLACE_INT(823D3258, connections_measure_get_result, {
    // A result as the console's system gives it (XNQOSINFO): how many packets were sent, how many came back, how big an answer is and
    // where, the shortest and the middle way in milliseconds, and how many bits per second go up and down
    constexpr uint32_t kResultSize = 24, kBits = 0, kSent = 2, kReceived = 4, kAnswerSize = 6, kAnswer = 8;
    constexpr uint32_t kShortest = 12, kMiddle = 14, kUp = 16, kDown = 20;
    constexpr uint32_t kIsComplete = 1, kIsReached = 2, kHasAnswer = 8, kIsPartlyComplete = 16;
    const uint32_t measurement = ctx.r3.u32, console = ctx.r4.u32, result = ctx.r5.u32;
    GuestFrame frame(ctx, base, 16);
    const uint32_t entry = Load8(kMeasuringIsReady) != 0 ? Call(ctx, base, datum_try_and_get, Load32(kMeasurements), measurement) : 0;
    if (entry == 0)
        return 0;
    // {how many, how many still run, the results}
    const uint32_t from = Load32(entry + 8) + 8 + console * kResultSize, bits = Load8(from + kBits);
    if ((bits & kIsReached) == 0 || (bits & (kIsComplete | kIsPartlyComplete)) == 0)
        return 0;
    for (uint32_t i = 0; i < 8; ++i)
        Store32(result + i * 4, 0);
    Store32(result, Load16(from + kSent));
    Store32(result + 4, Load16(from + kReceived));
    Store32(result + 8, Load16(from + kShortest));
    Store32(result + 12, Load16(from + kMiddle));
    Store32(result + 16, Load32(from + kUp));
    Store32(result + 20, Load32(from + kDown));
    if ((Load8(from + kBits) & kHasAnswer) != 0)
    {
        Store32(result + 24, Load16(from + kAnswerSize));
        Store32(result + 28, Load32(from + kAnswer));
    }
    return 1;
})

// Lets this console answer when others measure the connection to a session.
//   In:  r3 sessionKey: the key of the session
//   Out: r3 = 1 if it went well
// (name unconfirmed)
H3_REPLACE_INT(823D3368, network_answer_measuring_begin, {
    const uint32_t sessionKey = ctx.r3.u32;
    GuestFrame frame(ctx, base, 16);
    if (Load8(kMeasuringIsReady) == 0)
        return 0;
    // 1 switches the answers on
    const uint32_t code = Call(ctx, base, XNetQosListen, sessionKey, 0u, 0u, 0u, 1u, 0u);
    if (code == 0)
        return 1;
    return 0;
})

// Gives how often others have measured the connection to a session.
//   In:  r3 sessionKey: the key of the session
//        r4 counts: gets the numbers (28 bytes)
//   Out: r3 = 1 if it went well
// (name unconfirmed)
H3_REPLACE_INT(823D33C8, network_answer_measuring_get_counts, {
    const uint32_t sessionKey = ctx.r3.u32, counts = ctx.r4.u32;
    GuestFrame frame(ctx, base, 16);
    // Clear all seven numbers. The first one says how large the whole is, 28 bytes, because the console wants to know that
    SetToZero(counts, 28);
    Store32(counts, 28);
    // The system fills in the rest. 0: it worked
    const uint32_t code = Call(ctx, base, XNetQosGetListenStats, sessionKey, counts, 0u, 0u, 0u, 0u, 0u, 7u);
    if (code == 0)
        return 1;
    return 0;
})

// Gives the time that all consoles of a session have in common.
//   In:  r3 id: the number of the session
//   Out: r3 = the time in milliseconds, or 0 if it isn't known
H3_REPLACE_INT(823D3508, session_get_shared_time, {
    const uint32_t id = ctx.r3.u32;
    GuestFrame frame(ctx, base, 32);
    const uint32_t manager = Load32(kSessionManager);
    if (manager == 0)
        return 0;
    const uint32_t session = Call(ctx, base, sessions_find_by_id, manager, id);
    if (session != 0 && Load8(session + 426724) != 0)
    {
        // +426728 is the difference between this console's clock and that of the session, if it is known (+426724)
        const uint32_t now = Call(ctx, base, system_milliseconds);
        return Load32(session + 426728) + now;
    }
    return 0;
})

// Gives a whole number between two others, as far along as a value is between two borders.
//   In:  r6 lowNumber: the number at the lower border
//        r7 highNumber: the number at the upper border
//   Out: r3 = the number
H3_REPLACE_INT(823D3598, number_between_by_position, {
    const double high = ctx.f3.f64;
    const double low = ctx.f2.f64;
    const double value = ctx.f1.f64;
    const uint32_t lowNumber = ctx.r6.u32, highNumber = ctx.r7.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    // Outside of the borders it is the number of that border
    if (!(value < low))
        return lowNumber;
    if (!(value > high))
        return highNumber;
    // Go back from the upper one: how far the value is from the upper border, as a part of the way
    return ToWhole(-(Single(Single(Single(value - high) / Single(low - high)) * ToReal(highNumber - lowNumber) -
        ToReal(highNumber))));
})

// Packs what a player does in this moment for the other consoles.
//   In:  r3 action: what the player does
//        r4 unit: the player's character, or kNone
//        r5 state: gets it packed (76 bytes)
//   Out: r3 = what the called function leaves
// (name unconfirmed)
H3_REPLACE_INT(823D3930, player_state_pack_action, {
    const uint32_t action = ctx.r3.u32, unit = ctx.r4.u32, state = ctx.r5.u32;
    GuestFrame frame(ctx, base, 48);
    // {1 if there is something, +4 what is controlled, +8 and +12 the angles, +16 and +20 walking, +24 the buttons, +26 the number of the
    // change of weapons, +28 the two weapons, +30 the grenades, +32 to +36 the triggers, +40 the target, +72 (byte) it moves}
    Call(ctx, base, memory_fill, state, 0u, 76u);
    Store32(state, Load32(action));
    Store8(state + 4, Load8(action + 4));
    Store32(state + 8, Load32(action + 12));
    Store32(state + 12, Load32(action + 16));
    // Not while the menu is open
    if (Load8(action + 28) == 0)
    {
        Store32(state + 16, Load32(action + 20));
        Store32(state + 20, Load32(action + 24));
    }
    // The buttons, and two more marks
    const uint32_t bits = SentButtons(Load32(action + 8)) | (Load16(action + 40) & 3) << 4;
    Store16(state + 24, (Load16(state + 24) & ~0x3Fu) | bits);
    // What the character has in its hands: +600 grows with each change, +602 are the two weapons, +656 the grenades
    if (unit == kNone)
    {
        Store16(state + 26, kNone);
        Store16(state + 28, kNone);
        Store16(state + 30, kNone);
    }
    else
    {
        const uint32_t data = Data(ctx, unit);
        Store16(state + 30, Signed8(Load8(data + 656)));
        Store16(state + 26, Load16(data + 600));
        Store16(state + 28, Load16(data + 602));
        Store8(state + 72, Call(ctx, base, object_is_moving, unit));
    }
    // The player wants another weapon. That counts only if it was wished with the weapons of now in mind (the numbers are the same)
    if (Load16(action + 54) == Load16(state + 26))
        Store16(state + 28, Load16(action + 56));
    if (const uint32_t grenade = Load16(action + 60); grenade != 0xFFFF)
        Store16(state + 30, grenade);
    // The same weapon can't be in both hands
    if (const uint32_t first = Load8(state + 28); first != 0xFF && first == Load8(state + 29))
        Store8(state + 29, kNone);
    // The rest is about the weapons
    return Call(ctx, base, player_state_pack_weapons, unit, action + 76, state);
})

// Packs the control of a character for the other consoles.
//   In:  r3 control: how the character is controlled
//        r4 unit: the character
//        r5 state: gets it packed (76 bytes)
//   Out: r3 = what the called function leaves
// (name unconfirmed)
H3_REPLACE_INT(823D3B60, player_state_pack_control, {
    const uint32_t control = ctx.r3.u32, unit = ctx.r4.u32, state = ctx.r5.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 48);
    // (see player_state_pack_action)
    const uint32_t data = Data(ctx, unit), angles = state + 8;
    Call(ctx, base, memory_fill, state, 0u, 76u);
    Store32(state, 1);
    Store8(state + 4, Load8(data + 520));
    Call(ctx, base, vector3d_to_angles, angles, control + 52);
    // The angle goes from 0 to 360 degrees here
    if (const double yaw = Real(angles); yaw < Real(kZero))
        StoreFloat(angles, Single(yaw + Real(kFullTurn)));
    Store32(state + 16, Load32(control + 20));
    Store32(state + 20, Load32(control + 24));
    Store16(state + 24, (Load16(state + 24) & ~0xFu) | SentButtons(Load32(control + 16)));
    // The wished weapons count only if the character still holds what it held at the time of the wish (the number grows with each change)
    const uint32_t changes = Load16(data + 600);
    const bool hasWish = Load16(control + 6) == changes;
    Store16(state + 26, changes);
    Store16(state + 28, Load16(hasWish ? control + 8 : data + 602));
    // Which grenades
    Store16(state + 30, Load16(control + 12));
    return Call(ctx, base, player_state_pack_weapons, unit, control + 88, state);
})

// Turns what was packed about a player into the control of a character.
//   In:  r3 the packed state {what it is, .., +8 two angles, +16 how it walks (2 fractions), +24 (short) buttons, +26 and +28 (short) the
//        weapons it wants, +30 (short) the grenade, +32 (4 bytes) triggers, .., +40 the target}; r4 gets the control
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(823D3EF8, player_state_unpack_control, {
    constexpr uint32_t kIsControl = 1;
    // Of the control: +6 and +8 (short) weapons, +12 (short) grenade, +16 buttons, +20 how it walks, +28 leaning, and three directions
    constexpr uint32_t kButtons = 16, kWalks = 20, kLeans = 28, kAims = 40, kLooks = 52, kFaces = 64, kTarget = 88;
    // A button: its bit in the packed state, and its place in the control
    struct Button { uint32_t packed, bit; };
    constexpr Button kButtonBits[] = {{1, 1}, {2, 2}, {4, 1 << 11}, {8, 1 << 14}};
    constexpr uint32_t kLeansLeft = 0x10, kLeansRight = 0x20;
    constexpr uint32_t kTriggers[] = {1 << 20, 1 << 21, 1 << 25, 1 << 26};  // two of the first weapon, two of the second one
    const uint32_t state = ctx.r3.u32, control = ctx.r4.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 48);
    const uint32_t left = Call(ctx, base, unit_control_begin, control);
    if (Load32(state) != kIsControl)
        return left;

    // It aims, looks and stands in the same direction
    Call(ctx, base, vector3d_from_angles, control + kLooks, state + 8);
    Copy(control + kAims, control + kLooks, 12);
    Copy(control + kFaces, control + kLooks, 12);
    Copy(control + kWalks, state + 16, 8);

    const uint32_t packed = Load16(state + 24);
    StoreFloat(control + kLeans, Real((packed & kLeansLeft) != 0 ? kOne : (packed & kLeansRight) != 0 ? kMinusOne : kZero));
    uint32_t buttons = Load32(control + kButtons);
    const auto Set = [&](uint32_t bit, bool isPressed) { buttons = isPressed ? buttons | bit : buttons & ~bit; };
    for (const Button& button : kButtonBits)
        Set(button.bit, (packed & button.packed) != 0);
    for (uint32_t i = 0; i < 4; ++i)
        Set(kTriggers[i], Load8(state + 32 + i) != 0);
    Store32(control + kButtons, buttons);

    Store16(control + 6, Load16(state + 26));
    Store16(control + 8, Load16(state + 28));
    Store16(control + 12, Load16(state + 30));
    return Call(ctx, base, target_unpack, state + 40, control + kTarget);
})

// Packs what a character aims at for the other consoles. Objects are named by their shared number.
//   In:  r3 target: what is aimed at: +4 the object, +8 the part of it, +12 and +16 two strengths, +20 the place
//        r4 packed: gets it packed
//   Out: r3 = a leftover
H3_REPLACE_INT(823D4490, target_pack, {
    constexpr uint32_t kBit0 = 1 << 0, kHasPlace = 1 << 2;  // bits of the target (I am not sure what the first one means)
    // The packed target {two strengths, the object's shared number, the part, (byte) has it a place, (byte) the other bit, .., +20 the place}
    const uint32_t target = ctx.r3.u32, packed = ctx.r4.u32, object = Load32(target + 4);
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 16);
    if ((Load32(target + 32) & kHasPlace) == 0 || object == kNone || Call(ctx, base, object_try_and_get_and_verify_type, object,
        kNone) == 0) return 0;
    // The number that all consoles know. In these kinds of world another console has made the object
    const uint32_t world = Load32(Load32(kSimulationWorld) + 8);
    const uint32_t shared = h3::native::simulation_world::IsClient(world) ? Call(ctx, base, object_get_foreign_shared_thing, object, 1u)
                                                                   : Call(ctx, base, object_get_own_shared_thing, object, 1u);
    if (shared == kNone)
        return 0;
    Store32(packed + 8, shared);
    Store32(packed + 12, Load32(target + 8));
    StoreFloat(packed, Real(target + 12));
    StoreFloat(packed + 4, Real(target + 16));
    const uint32_t bits = Load32(target + 32);
    Store8(packed + 17, (bits & kBit0) != 0);
    Store8(packed + 16, (bits & kHasPlace) != 0);
    if ((bits & kHasPlace) != 0)
        for (uint32_t i = 0; i < 12; i += 4)
            Store32(packed + 20 + i, Load32(target + 20 + i));
    return 0;
})

// Turns the packed target of a character back. If the object isn't known here, nothing is changed.
//   In:  r3 packed: the packed target
//        r4 target: gets the target
//   Out: r3 = a leftover
H3_REPLACE_INT(823D45A0, target_unpack, {
    const uint32_t packed = ctx.r3.u32, target = ctx.r4.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 32);
    constexpr uint32_t kIsKnown = 1, kHasPlace = 4;
    const uint32_t thing = Load32(packed + 8);
    if (thing == kNone)
        return thing;
    // Each console has its own numbers for objects. Only the number of the shared thing is the same everywhere
    const uint32_t object = Call(ctx, base, shared_thing_find_object, thing);
    if (object == kNone)
        return object;
    Store32(target + 4, object);
    Store32(target + 8, Load32(packed + 12));
    // Two numbers that say how exactly it is aimed at
    StoreFloat(target + 12, Real(packed));
    StoreFloat(target + 16, Real(packed + 4));
    const bool isKnown = Load8(packed + 17) != 0, hasPlace = Load8(packed + 16) != 0;
    Store32(target + 32, (Load32(target + 32) & ~(kIsKnown | kHasPlace)) | (isKnown ? kIsKnown : 0) | (hasPlace ? kHasPlace : 0));
    if (hasPlace)
        for (uint32_t i = 20; i < 32; i += 4)
            Store32(target + i, Load32(packed + i));
    return object;
})

// Looks for the weapons that a character in a vehicle uses: those of the part of the vehicle that the character steers, like a gun on its
// back.
//   In:  r3 unit: the character
//        r4 weapons: +0 and +4 get the two weapons, if they are still NONE
//   Out: r3 = as it came
// (name unconfirmed)
H3_REPLACE_INT(823D4678, unit_find_weapons_as_gunner, {
    constexpr uint32_t kNext = 8, kFirstChild = 12, kParent = 16, kType = 154;          // in the data of an object
    constexpr uint32_t kInHands = 602, kWeapons = 608, kGunner = 668;                   // in the data of a character or vehicle
    constexpr uint32_t kBipedsVehiclesCreatures = 0x1003;                               // the kinds that have weapons, one bit each
    const uint32_t unit = ctx.r3.u32, weapons = ctx.r4.u32;
    if (unit == kNone)
        return unit;
    // Up to the vehicle that carries everything
    uint32_t vehicle = unit;
    for (uint32_t carrier = unit; carrier != kNone; carrier = Load32(Data(ctx, carrier) + kParent))
        vehicle = carrier;

    // Which of the things on it does this character steer?
    uint32_t part = Load32(Data(ctx, vehicle) + kFirstChild);
    for (uint32_t data = 0; part != kNone; part = Load32(data + kNext))
    {
        data = Data(ctx, part);
        if ((ShiftBit(uint32_t(Byte(data + kType))) & kBipedsVehiclesCreatures) == 0)
            continue;
        // Who steers it may be steered as well, so go on to the last one
        uint32_t last = kNone;
        for (uint32_t gunner = Load32(data + kGunner); gunner != kNone; gunner = Load32(Data(ctx, gunner) + kGunner))
            last = gunner;
        if (last != unit)
            continue;
        // These are the weapons: for each hand, which one of its weapons it holds
        for (uint32_t hand = 0; hand < 2; ++hand)
        {
            if (Load32(weapons + hand * 4) != kNone)
                continue;
            const int32_t held = Byte(data + kInHands + hand);
            Store32(weapons + hand * 4, held != -1 ? Load32(data + kWeapons + uint32_t(held) * 4) : kNone);
        }
    }
    return unit;
})

// Packs whether the two weapons of a character fire now, and what is aimed at.
//   In:  r3 unit: the character, or NONE
//        r4 target: what is aimed at
//        r5 state: gets it packed: +32 to +35 the triggers, two for each weapon, +36 whether the target counts, +40 the target
//   Out: r3 = a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(823D47A8, player_state_pack_weapons, {
    constexpr uint32_t kTriggers = 32, kTargetCounts = 36, kTarget = 40;                            // in the packed state
    constexpr uint32_t kParent = 16, kType = 154, kInHands = 602, kWeapons = 608, kGunner = 668;    // in the data of an object
    constexpr uint32_t kBipedsVehiclesCreatures = 0x1003;                                           // kinds of objects, one bit each
    // In the tag of a weapon: its triggers {.., +8 (2 bytes) the barrel, .., +12 (2 bytes) how others may foresee the shots, ..}, and its
    // barrels {.., +52 (2 bytes) the same, ..}
    constexpr uint32_t kTriggerCount = 1104, kTriggerTags = 1108, kTriggerTagSize = 144, kBarrels = 1120, kBarrelSize = 308;
    enum Foresee : int32_t { kAllTheTime = 1, kWhileItLoads = 2 };  // "spew" and "charge"
    constexpr uint32_t kContinuous = 1;                             // of a barrel: the others can show the shots by themselves
    // In the data of a weapon: for each trigger {(byte) what it does now, .., +2 (byte) it is pressed, .., +6 (2 bytes) bits, ..}
    constexpr uint32_t kTriggerStates = 540, kTriggerStateSize = 12, kFires = 0x20;
    const uint32_t unit = ctx.r3.u32, target = ctx.r4.u32, state = ctx.r5.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 80);
    // Begin with nothing pressed and nothing aimed at
    StoreFloat(state + kTarget, Real(kZero));
    StoreFloat(state + kTarget + 4, Real(kZero));
    Store32(state + kTarget + 8, kNone);
    Store32(state + kTarget + 12, kNone);
    SetToZero(state + kTriggers, 5);
    if (unit == kNone)
        return unit;

    // Which weapons are in the hands? The same for a vehicle: which of its guns are used
    const uint32_t weapons = frame.Address(0);
    const auto Weapon = [](uint32_t data, uint32_t hand) -> uint32_t {
        const int32_t held = Byte(data + kInHands + hand);
        return held != -1 ? Load32(data + kWeapons + uint32_t(held) * 4) : kNone;
    };
    const auto TakeWeapons = [&](uint32_t data) {
        Store32(weapons, Weapon(data, 0));
        Store32(weapons + 4, Weapon(data, 1));
        return Load32(weapons) != kNone || Load32(weapons + 4) != kNone;
    };
    if (!TakeWeapons(Data(ctx, unit)))
    {
        // None: maybe the character sits in a vehicle. Then it is the one who shoots, or steers a gun on it
        uint32_t vehicle = unit;
        for (uint32_t carrier = unit; carrier != kNone; carrier = Load32(Data(ctx, carrier) + kParent))
            vehicle = carrier;
        const uint32_t data = Data(ctx, vehicle);
        if ((ShiftBit(uint32_t(Byte(data + kType))) & kBipedsVehiclesCreatures) == 0 || Load32(data + kGunner) != unit || !TakeWeapons(data))
            Call(ctx, base, unit_find_weapons_as_gunner, unit, weapons);
    }

    // For each weapon: does one of its triggers fire now, or load itself up?
    for (uint32_t hand = 0; hand < 2; ++hand)
    {
        const uint32_t weapon = Load32(weapons + hand * 4);
        if (weapon == kNone)
            continue;
        const uint32_t data = Data(ctx, weapon), definition = TagData(Load32(data));
        for (int32_t i = 0; i < int32_t(Load32(definition + kTriggerCount)); ++i)
        {
            const uint32_t tag = Load32(definition + kTriggerTags) + uint32_t(i) * kTriggerTagSize;
            const uint32_t trigger = data + kTriggerStates + uint32_t(i) * kTriggerStateSize;
            const uint32_t isPressedAt = state + kTriggers + hand * 2 + uint32_t(i);
            const int32_t foresee = Short(tag + 12);
            if (foresee == kAllTheTime && ((Load16(trigger + 6) & kFires) != 0 || Load8(trigger + 2) != 0))
            {
                const uint32_t barrel = SignedShort(tag + 8);
                if (barrel != kNone && Load16(Load32(definition + kBarrels) + barrel * kBarrelSize + 52) == kContinuous)
                {
                    Store8(isPressedAt, 1);
                    Store8(state + kTargetCounts, 1);
                }
            }
            else if (foresee == kWhileItLoads && (Byte(trigger) == 1 || Byte(trigger) == 2))
                Store8(isPressedAt, 1);
            // In the states 5 and 6 of a trigger the target counts, too
            if (Byte(trigger) == 5 || Byte(trigger) == 6)
                Store8(state + kTargetCounts, 1);
        }
    }
    if (Load8(state + kTargetCounts) != 0)
        Call(ctx, base, target_pack, target, state + kTarget);
    return ctx.r3.u32;
})
