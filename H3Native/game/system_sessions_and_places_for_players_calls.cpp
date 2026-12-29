// The console's own sessions. The online service of the console wants to know who plays with whom, so each session of the game also has
// one there; asking the service takes a while, so every change is written down first and then done as a task.
//
// They call other functions of the game or change its memory, in the same order as the original.
// H3Native/README.md explains how to read these functions; names are guesses.

#include "game/console_sessions.h"
#include "objects/call_helpers.h"
#include "replace.h"
#include "types/variables_menus.h"
#include "types/variables_network.h"

#include <bit>
#include <cmath>
#include <cstdint>

H3_GAME_FUNCTION(8208A4C8, user_is_signed_in);
H3_GAME_FUNCTION(8208A9D8, console_is_online);
H3_GAME_FUNCTION(8220E6A0, shared_places_add);
H3_GAME_FUNCTION(8220E7E8, system_task_let_run_alone);
H3_GAME_FUNCTION(823A0D50, network_make_session_description);
H3_GAME_FUNCTION(823A0F68, address_get_machine_address_and_key);
H3_GAME_FUNCTION(823CF700, session_become_only_host);
H3_GAME_FUNCTION(823D3368, network_answer_measuring_begin);
H3_GAME_FUNCTION(823DCFD0, network_send_speed_update);
H3_GAME_FUNCTION(823FD908, system_session_make_anew);
H3_GAME_FUNCTION(823FDFB0, system_session_end_game);
H3_GAME_FUNCTION(823FE040, system_session_get_flags);
H3_GAME_FUNCTION(823FE7A0, system_session_use_new_address);
H3_GAME_FUNCTION(823FE988, system_session_undo_change_of_host);
H3_GAME_FUNCTION(823FF238, system_session_begin_dispose_task);
H3_GAME_FUNCTION(823FFC38, session_player_list_add);
H3_GAME_FUNCTION(823FFD38, session_player_list_remove);
H3_GAME_FUNCTION(823FFDE8, system_session_take_entry);
H3_GAME_FUNCTION(823FFEE0, users_find_first_not_guest);
H3_GAME_FUNCTION(82400260, system_session_note_disposed);
H3_GAME_FUNCTION(824003C0, system_session_note_new_host);
H3_GAME_FUNCTION(82400468, system_session_forget_new_address);
H3_GAME_FUNCTION(82400920, system_session_give_up);
H3_GAME_FUNCTION(82582530, CloseHandle);
H3_GAME_FUNCTION(8258E090, memory_copy);
H3_GAME_FUNCTION(8258E5C0, memory_fill);  // memset
H3_GAME_FUNCTION(826099F8, XNetRegisterKey);
H3_GAME_FUNCTION(82609A08, XNetUnregisterKey);
H3_GAME_FUNCTION(82609AA0, XNetQosListen);

namespace
{
    using namespace h3::native::objects::call_helpers;
    using namespace h3::native::vars;
    using namespace h3::native::game::console_sessions;
    namespace objects = h3::native::objects;
    namespace ppc = h3::native::cseries::ppc;
    using h3::native::Call;
    using h3::native::CallIndirect;
    using h3::native::GuestFrame;
    using objects::Load16;
    using objects::Load32;
    using objects::Load8;

    // Places in the game's memory
    constexpr uint32_t kTaskFunctions = 0x82046B80;  // the functions of a task

    // Writes down the options of a new session. The meaning of three of them isn't known
    void NoteOptions(uint32_t entry, uint32_t options, uint32_t always)
    {
        constexpr uint32_t kCount = 1, kFriendsOnly = 2, kThird = 4, kFourth = 8;
        const uint32_t flags = Load32(entry + kFlags);
        Store32(entry + kFlags, (options & kCount) != 0 ? flags | kResultsCount : flags & ~uint32_t(kResultsCount));
        const uint32_t wanted = entry + kWanted + kOptions;
        SetBits(wanted, always | 32 | 4, true);
        SetBits(wanted, 8, (options & kThird) != 0);
        SetBits(wanted, kOnlyFriends, (options & kFriendsOnly) != 0);
        SetBits(wanted, 16, (options & kFourth) != 0);
    }

    // Two facts by which others can search for a session at the online service: {which, its value, which, its value}
    void NoteSearchFacts(uint32_t entry, uint32_t facts)
    {
        Store32(entry + kSearchFactCount, 2);
        Copy(entry + kSearchFacts, facts, 16);
    }

    // The new address of a session goes everywhere where the old one is, and the old one is kept in its place, in case it is needed again
    //   old: room for an address
    uint32_t ExchangeAddresses(PPCContext& ctx, uint8_t* base, uint32_t entry, uint32_t old)
    {
        Call(ctx, base, memory_copy, old, entry + kDone + kAddress, kAddressSize);
        for (const uint32_t description : {kWanted, kAsked, kDone})
            Call(ctx, base, memory_copy, entry + description + kAddress, entry + kNewAddress, kAddressSize);
        return Call(ctx, base, memory_copy, entry + kNewAddress, old, kAddressSize);
    }
}

// Gives the name of a task for the console's online service, for messages about problems.
//   In:  r3 task: the task (+8 its kind)
//   Out: r3 = the address of the text
// (name unconfirmed)
H3_REPLACE_INT(823FD378, system_session_task_get_name, {
    const uint32_t task = ctx.r3.u32;
    constexpr uint32_t kTextUnknown = 0x8203C3D0, kKinds = 8;
    // Kind 2, another host, has no name
    constexpr uint32_t kTexts[kKinds] = {
        0x82046AF0,    // "SessionCreate"
        0x82046B00,    // "SessionDelete"
        kTextUnknown,
        0x82046B10,    // "SessionModify"
        0x82046B20,    // "SessionAddPlayers"
        0x82046B34,    // "SessionRemovePlayers"
        0x82046B4C,    // "SessionStart"
        0x82046B5C,    // "SessionEnd"
    };
    const uint32_t kind = Load32(task + 8);
    return kind < kKinds ? kTexts[kind] : kTextUnknown;
})

// Notes that a task for the online service has worked.
//   In:  r3 task: the task (+32 it worked, +36 the answer)
//        r4 result: the answer
// (name unconfirmed)
H3_REPLACE_INT(823FD418, system_session_task_note_success, {
    const uint32_t task = ctx.r3.u32, result = ctx.r4.u32;
    Store32(task + 36, result);
    Store8(task + 32, 1);
    return ctx.r3.u32;
})

// Notes that a task for the online service has failed.
//   In:  r3 task: the task (+32 it worked, +36 the answer)
//        r6 error: the number of the error
// (name unconfirmed)
H3_REPLACE_INT(823FD428, system_session_task_note_failure, {
    const uint32_t task = ctx.r3.u32, error = ctx.r6.u32;
    Store32(task + 36, error);
    Store8(task + 32, 0);
    return ctx.r3.u32;
})

// Tells the one who has begun a task that it is over. They have given a function for that.
//   In:  r3 task: the task (+24 for which session, +28 the function, +32 it worked, +36 the answer)
// (name unconfirmed)
H3_REPLACE_INT(823FD438, system_session_task_tell, {
    const uint32_t task = ctx.r3.u32;
    return CallIndirect(ctx, base, Load32(task + 28), Load32(task + 24), uint32_t(Load8(task + 32)), Load32(task + 36));
})

// Tells whether a kind of game over the network can be played now. Over the internet that needs a user who isn't just a guest, and the
// online service.
//   In:  r3 kind: 0 this console only, 1 the local network, 2 the internet
//   Out: r3 = 1 if it can
// (name unconfirmed)
H3_REPLACE_INT(823FD458, network_kind_is_allowed, {
    const uint32_t kind = ctx.r3.u32;
    GuestFrame frame(ctx, base, 32);
    // Ask everything first; the original does so, too, even if it isn't needed
    const uint32_t owner = Call(ctx, base, users_find_first_not_guest), isNetworkOpen = Load8(kTransportIsOpen);
    const uint32_t isOnline = Call(ctx, base, console_is_online);
    switch (kind)
    {
    case kInternet:
        return owner != kNone && isNetworkOpen != 0 && True(isOnline) ? 1 : 0;
    case kLocalNetwork:
        return isNetworkOpen;
    default:
        return 1;
    }
})

// Finds the console's session with a certain number. While its address is being changed, both the old and the new one count.
//   In:  r3 the number, 8 bytes
//   Out: r3 = which of the eight, or -1 if there is none or more than one
// (name unconfirmed)
H3_REPLACE_INT(823FD4E8, system_session_find_by_number, {
    const uint32_t number = ctx.r3.u32;
    uint32_t found = kNone;
    for (uint32_t session = 0; session < kSessions; ++session)
    {
        const uint32_t entry = Session(session);
        if ((Load32(entry + kFlags) & kIsInUse) == 0)
            continue;
        // Is it the number that it shall have, or the one that the service knows?
        if (CompareBytes(number, entry + kWanted + kAddress, kNumberSize) != 0 && CompareBytes(number, entry + kDone + kAddress, kNumberSize) != 0)
            continue;
        // Two with the same number: then it isn't clear which one is meant
        if (found != kNone)
            return kNone;
        found = session;
    }
    return found;
})

// Makes one of the console's sessions as its host. First it is only written down here; the task for the online service follows later.
//   In:  r3 kind: 0 local, 1 in the local network, 2 over the internet
//        r4 options: 1 the results count, 2 only friends may join, 4 and 8 more about who may join
//        r8 searchFacts: two facts by which others can search for it {which, its value, which, its value}
//   Out: r3 = which of the eight, or -1. (If all are taken, it comes back as 8, and nobody checks that)
// (name unconfirmed)
H3_REPLACE_INT(823FD5B8, system_session_create, {
    const uint32_t kind = ctx.r3.u32, options = ctx.r4.u32, searchFacts = ctx.r8.u32;
    GuestFrame frame(ctx, base, 32);
    const uint32_t session = Call(ctx, base, system_session_take_entry);
    if (session == kNone)
        return session;
    // Nobody knows an address yet: the service gives one. The places are set later
    const uint32_t entry = Session(session);
    Store32(entry + kKind, kind);
    Store32(entry + kUser, 0);
    Store32(entry + kWanted + kOpenPlaces, 0);
    Store32(entry + kWanted + kPrivatePlaces, 0);
    NoteOptions(entry, options, kIsHost);
    // How others can find it, and the first thing to do: make it at the service
    NoteSearchFacts(entry, searchFacts);
    SetBits(entry + kToDo, kMake, true);
    return session;
})

// Makes one of the console's sessions for a game that another console leads. Its address is known already.
//   In:  r3 kind: 0 local, 1 in the local network, 2 over the internet
//        r4 options: 1 the results count, 2 only friends may join, 4 and 8 more about who may join
//        r5 user: which user makes it
//        r8 number: the number of the session, 8 bytes
//        r9 host: the address of the host, 36 bytes
//        r10 key: the key for the connection, 16 bytes
//        on the stack: (84) searchFacts: two facts by which others can search for it {which, its value, which, its value}
//   Out: r3 = which of the eight, or -1. (If all are taken, it comes back as 8, and nobody checks that)
// (name unconfirmed)
H3_REPLACE_INT(823FD6F8, system_session_create_as_guest, {
    constexpr uint32_t kMostPlayers = 16;
    const uint32_t searchFacts = Load32(ctx.r1.u32 + 84);
    const uint32_t key = ctx.r10.u32, host = ctx.r9.u32, number = ctx.r8.u32, user = ctx.r5.u32, options = ctx.r4.u32, kind = ctx.r3.u32;
    GuestFrame frame(ctx, base, 80);
    const uint32_t session = Call(ctx, base, system_session_take_entry);
    if (session == kNone)
        return session;
    // There are 16 places until the host says something else
    const uint32_t entry = Session(session), address = entry + kWanted + kAddress;
    Store32(entry + kKind, kind);
    Store32(entry + kUser, user);
    Store32(entry + kWanted + kOpenPlaces, 0);
    Store32(entry + kWanted + kPrivatePlaces, kMostPlayers);
    // How others find it: its number, its host and its key
    Call(ctx, base, memory_copy, address + kHostOfAddress, host, 36u);
    CopyBytes(address, number, kNumberSize);
    Call(ctx, base, memory_copy, address + kKeyOfAddress, key, 16u);
    NoteOptions(entry, options, 0);
    NoteSearchFacts(entry, searchFacts);
    // The first thing to do: make it at the service
    SetBits(entry + kToDo, kMake, true);
    return session;
})

// Ends one of the console's sessions: at once if nothing is under way for it, otherwise as soon as possible.
//   In:  r3 session: which of the eight
//   Out: r3 = a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(823FD888, system_session_dispose, {
    const uint32_t session = ctx.r3.u32;
    const uint32_t entry = Session(session);
    if ((Load32(entry + kFlags) & kExists) == 0 && (Load16(entry + kUnderWay) & kAnyWork) == 0)
    {
        SetBits(entry + kToDo, kEnd | kFree, true);
        return Call(ctx, base, system_session_begin_dispose_task, session, entry);
    }
    // The service knows it, or something is under way: only write down that it shall end
    DoSoon(entry, kEnd | kFree);
    return session;
})

// Sets how many players may be in a session and who may join. If it is new, the online service must hear of it.
//   In:  r3 session: which of the eight
//        r4 openPlaces: places for all
//        r5 privatePlaces: places that are kept for friends
//        r6 isClosed: 1 when nobody may join any more
//        r7 fromHost: 1 when the host says so and this console must follow
//   Out: r3 as it came
// (name unconfirmed)
H3_REPLACE_INT(823FDA08, system_session_set_places, {
    const uint32_t session = ctx.r3.u32, openPlaces = ctx.r4.u32, privatePlaces = ctx.r5.u32, isClosed = ctx.r6.u32, fromHost = ctx.r7.u32;
    // Is anything new?
    const uint32_t entry = Session(session), wanted = entry + kWanted;
    const uint32_t wasClosed = (Load16(wanted + kOptions) & kIsClosed) != 0 ? 1 : 0;
    if (Load32(wanted + kOpenPlaces) != openPlaces || Load32(wanted + kPrivatePlaces) != privatePlaces || wasClosed != uint8_t(isClosed))
    {
        Store32(wanted + kOpenPlaces, openPlaces);
        Store32(wanted + kPrivatePlaces, privatePlaces);
        SetBits(wanted + kOptions, kIsClosed, True(isClosed));
        DoSoon(entry, kChange);
    }
    // If the results count, the places can't be changed any more later; that goes for a session whose places are fixed already, too
    if (True(fromHost) && (Load32(entry + kFlags) & (kResultsCount | kPlacesAreFixed)) == 0)
        SetFlags(entry, kPlacesFollowHost, true);
    return session;
})

// Writes down that players come into a session; the online service hears of it later.
//   In:  r3 session: which of the eight
//        r4 players: their numbers, 8 bytes each
//        r5 places: for each: kept place or open place
//        r6 teams: for each: the team
//        r7 count: how many
//   Out: r3 = a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(823FDAD0, system_session_add_players, {
    const uint32_t session = ctx.r3.u32, players = ctx.r4.u32, places = ctx.r5.u32, teams = ctx.r6.u32, count = ctx.r7.u32;
    GuestFrame frame(ctx, base, 16);
    const uint32_t entry = Session(session), list = entry + kWanted + kPlayerList;
    Call(ctx, base, session_player_list_add, list, 0u, players, places, teams, count);
    SetFlags(entry, kPlayersCome, true);
    // The service must hear of it
    DoSoon(entry, kChange | kBringIn);
    return list;
})

// Writes down that players leave a session; the online service hears of it later.
//   In:  r3 session: which of the eight
//        r4 players: their numbers, 8 bytes each
//        r5 count: how many
//   Out: r3 = a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(823FDB60, system_session_remove_players, {
    const uint32_t session = ctx.r3.u32, players = ctx.r4.u32, count = ctx.r5.u32;
    GuestFrame frame(ctx, base, 16);
    const uint32_t entry = Session(session), list = entry + kWanted + kPlayerList;
    Call(ctx, base, session_player_list_remove, list, 0u, players, count);
    // The service must hear of it
    DoSoon(entry, kTakeOut | kChange);
    return list;
})

// Writes down that a match begins in a session. If the last one is still counted as going on, it is ended first.
//   In:  r3 session: which of the eight
//   Out: r3 = a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(823FDF00, system_session_begin_game, {
    const uint32_t session = ctx.r3.u32;
    GuestFrame frame(ctx, base, 16);
    const uint32_t flagsAt = frame.Address(0);
    Call(ctx, base, system_session_get_flags, flagsAt, session);
    const bool stillRuns = (Load16(flagsAt) & (told::kMatchHasBegun | told::kMatchEnds | told::kMatchIsOver)) == told::kMatchHasBegun;
    if (stillRuns)
        Call(ctx, base, system_session_end_game, session);
    // Begin the new one, and try it at once
    const uint32_t entry = Session(session);
    SetFlags(entry, kMatchHasBegun | kBeginHasFailed, false);
    DoSoon(entry, kBeginMatch);
    return stillRuns ? session : flagsAt;
})

// Writes down that a match is over in a session. If the online service hasn't even heard of its beginning, nothing needs to be done.
//   In:  r3 session: which of the eight
//   Out: r3 as it came
// (name unconfirmed)
H3_REPLACE_INT(823FDFB0, system_session_end_game, {
    const uint32_t session = ctx.r3.u32;
    const uint32_t entry = Session(session);
    if ((Load16(entry + kToDo) & kBeginMatch) != 0)
    {
        // The beginning is still waiting: take both as done
        SetBits(entry + kToDo, kBeginMatch, false);
        SetFlags(entry, kMatchHasBegun | kMatchIsOver, true);
        DoSoon(entry, 0);
    }
    else
    {
        SetFlags(entry, kMatchIsOver | kEndHasFailed, false);
        DoSoon(entry, kEndMatch);
    }
    return session;
})

// Finds the session to which a protected address belongs, and gives how others reach it. While the host changes, both the old and the new
// number of the session count.
//   In:  r3 address: a protected address of another console
//        r5 sessionAddress: gets how others reach the session, 60 bytes: its number, its host and its key
//        r6 lastingAddress: gets the address that the other console always has, 36 bytes
//   Out: r3 = which of the eight, or -1 if there is none
// (name unconfirmed)
H3_REPLACE_INT(823FE300, system_session_get_address, {
    const uint32_t address = ctx.r3.u32, sessionAddress = ctx.r5.u32, lastingAddress = ctx.r6.u32;
    GuestFrame frame(ctx, base, 48);
    // Which console is behind the address, and to which session does the key belong?
    const uint32_t number = frame.Address(0);
    if (!True(Call(ctx, base, address_get_machine_address_and_key, address, 0u, number, lastingAddress)))
        return kNone;
    for (uint32_t session = 0; session < kSessions; ++session)
    {
        const uint32_t entry = Session(session);
        if ((Load32(entry + kFlags) & kIsInUse) == 0)
            continue;
        // The address that is in use, or the one after the change of the host
        for (const uint32_t place : {entry + kDone + kAddress, entry + kNewAddress})
            if (CompareBytes(number, place, kNumberSize) == 0)
            {
                Call(ctx, base, memory_copy, sessionAddress, place, kAddressSize);
                return session;
            }
    }
    return kNone;
})

// Another console becomes the host of a session: writes down how others find it from now on. Without a new address this console leaves
// with its own session.
//   In:  r3 session: which of the eight
//        r4 newAddress: 60 bytes; all 0 if there is none
// (name unconfirmed)
H3_REPLACE_INT(823FE638, system_session_change_host, {
    const uint32_t session = ctx.r3.u32, newAddress = ctx.r4.u32;
    GuestFrame frame(ctx, base, 112);
    const uint32_t empty = frame.Address(0);
    SetToZero(empty, kAddressSize);
    if (CompareBytes(newAddress, empty, kAddressSize) == 0)
        return Call(ctx, base, system_session_give_up, session);
    // An earlier change of the host isn't finished: take it back first
    const uint32_t entry = Session(session);
    if ((Load32(entry + kFlags) & kHostChanges) != 0)
        Call(ctx, base, system_session_undo_change_of_host, session);
    const uint32_t options = Load16(entry + kWanted + kOptions);
    Store8(entry + kIsNewHost, 0);
    Store8(entry + kWasHost, options & kIsHost);
    uint32_t last = Call(ctx, base, memory_copy, entry + kNewAddress, newAddress, kAddressSize);
    // If it is the one that the service has already, there is nothing more to do. Else the service must be told
    if (CompareBytes(newAddress, entry + kDone + kAddress, kAddressSize) == 0)
        last = Call(ctx, base, system_session_note_new_host, session);
    else
        DoSoon(entry, kChangeHost);
    SetFlags(entry, kHostChanges, true);
    return last;
})

// Exchanges the old address of a session for the one that it got when the host changed, everywhere where it is kept. The old one is kept
// in the place of the new one, in case it is needed again.
//   In:  r3 session: which of the eight
// (name unconfirmed)
H3_REPLACE_INT(823FE7A0, system_session_use_new_address, {
    const uint32_t session = ctx.r3.u32;
    GuestFrame frame(ctx, base, 96);
    const uint32_t entry = Session(session);
    const uint32_t last = ExchangeAddresses(ctx, base, entry, frame.Address(0));
    SetFlags(entry, kAddressIsExchanged, true);
    // Is this console the host now?
    NoteWhoIsHost(entry, kIsNewHost);
    return last;
})

// The change of the host has worked: from now on the new address counts, and players of the old host are told to the service again.
//   In:  r3 session: which of the eight
//   Out: r3 = a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(823FE8A0, system_session_finish_change_of_host, {
    const uint32_t session = ctx.r3.u32;
    GuestFrame frame(ctx, base, 16);
    const uint32_t entry = Session(session), flags = Load32(entry + kFlags);
    uint32_t last = session;
    if ((flags & kHostHasChanged) != 0)
    {
        if ((flags & kAddressIsExchanged) == 0)
            last = Call(ctx, base, system_session_use_new_address, session);
        // The key of the old address isn't needed any more
        SetBits(entry + kToDo, kForgetNewKey, true);
        NoteWhoIsHost(entry, kIsNewHost);
    }
    SetFlags(entry, kHostChanges | kAddressIsExchanged, false);
    return last;
})

// A change of the host didn't work, or another one follows: goes back to what the online service really knows.
//   In:  r3 session: which of the eight
//   Out: r3 = a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(823FE988, system_session_undo_change_of_host, {
    const uint32_t session = ctx.r3.u32;
    GuestFrame frame(ctx, base, 112);
    const uint32_t entry = Session(session), spare = frame.Address(0);
    SetBits(entry + kToDo, kChangeHost, false);
    const uint32_t flags = Load32(entry + kFlags);
    const bool isExchanged = (flags & kAddressIsExchanged) != 0, hasChanged = (flags & kHostHasChanged) != 0;
    uint32_t last = session;
    if (Load32(entry + kKind) == kInternet && hasChanged)
    {
        // The service knows the new host already: then the new address counts after all
        if (!isExchanged)
            last = ExchangeAddresses(ctx, base, entry, spare);
        SetBits(entry + kToDo, kForgetNewKey, true);
    }
    else
    {
        // Back to the old address, and to the host that it had before
        if (isExchanged)
            last = ExchangeAddresses(ctx, base, entry, spare);
        if ((Load16(entry + kUnderWay) & kChangeHost) != 0 || hasChanged)
            SetBits(entry + kToDo, kForgetNewKey, true);
        NoteWhoIsHost(entry, kWasHost);
    }
    // Nothing is being changed any more
    SetFlags(entry, kHostChanges | kAddressIsExchanged, false);
    return last;
})

// Ends a session at the online service: takes its key back, and begins the task. If the service never knew it, its entry becomes free at
// once.
//   In:  r3 session: which of the eight
//        r4 entry: its 1592 bytes
//   Out: r3 = a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(823FF238, system_session_begin_dispose_task, {
    const uint32_t session = ctx.r3.u32, entry = ctx.r4.u32;
    GuestFrame frame(ctx, base, 32);
    constexpr uint32_t kWhenDone = 0x82400340, kEndsSession = 1, kStopAnswering = 16;  // system_session_dispose_done; the kind of the task; an option
    if ((Load32(entry + kFlags) & kExists) == 0)
    {
        // The service doesn't know it
        SetFlags(entry, kExists | kIsRefused, false);
        if ((Load16(entry + kToDo) & kFree) == 0)
            return session;
        // The whole entry shall go. A task that is under way ends without it
        SetBits(entry + kToDo, kFree, false);
        uint32_t last = session;
        const uint32_t own = Session(session);
        if (Load16(own + kTask + kTaskState) == kTaskIsUnderWay)
            last = Call(ctx, base, system_task_let_run_alone, own + kTask);
        SetFlags(own, kIsInUse, false);
        return last;
    }
    const uint32_t kind = Load32(entry + kKind);
    if (kind == kLocal)
        return Call(ctx, base, system_session_note_disposed, session);
    // Don't answer any more when others measure the connection
    if (Load8(kMeasuringIsReady) != 0)
        Call(ctx, base, XNetQosListen, entry + kDone + kAddress, 0u, 0u, 0u, kStopAnswering);
    if (Load32(entry + kKind) == kLocalNetwork)
    {
        // Only the key has to go
        if (Load32(entry + kUser) == 0)
            Call(ctx, base, XNetUnregisterKey, entry + kAsked + kAddress);
        return Call(ctx, base, system_session_note_disposed, session);
    }
    // The task: {.., +8 its kind, +12 the description, .., +24 which session, +28 what to do then, +32 (byte) it has worked, .., +36 the answer}
    SetBits(entry + kUnderWay, kEnd, true);
    SetBits(kSystemSessionTasks, kEnd, true);
    const uint32_t task = entry + kTask;
    Store32(task + 8, kEndsSession);
    Store32(task + 12, entry + kDone);
    Store32(task + 24, session);
    Store32(task + 28, kWhenDone);
    Store8(task + 32, 0);
    Store32(task + 36, 0);
    // Another thread does it. If that has no place for it, do it here
    const uint32_t isTaken = Call(ctx, base, shared_places_add, task);
    return True(isTaken) ? isTaken : CallMethod(ctx, base, task, kTaskBegin);
})

// Tells the online service that a session has another host now. In the local network the new key is enough.
//   In:  r3 session: which of the eight
//        r4 entry: its 1592 bytes
//   Out: r3 = a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(823FF7D8, system_session_begin_change_of_host, {
    const uint32_t session = ctx.r3.u32, entry = ctx.r4.u32;
    GuestFrame frame(ctx, base, 32);
    constexpr uint32_t kWhenDone = 0x824004C0, kChangesHost = 2;  // system_session_change_of_host_done; the kind of the task
    const uint32_t isNewHost = Load8(entry + kIsNewHost), kind = Load32(entry + kKind), newAddress = entry + kNewAddress;
    if (isNewHost != 0 && Load8(entry + kWasHost) != 0)
    {
        // This console was the host already: nothing changes
        Call(ctx, base, memory_copy, newAddress, entry + kDone + kAddress, kAddressSize);
        return Call(ctx, base, system_session_note_new_host, session);
    }
    if (kind == kLocal)
        return Call(ctx, base, system_session_note_new_host, session);
    if (kind == kLocalNetwork)
    {
        // The new host makes a new number and a key, and registers it, so that others can connect with it
        const bool hasAddress = isNewHost == 0 || True(Call(ctx, base, network_make_session_description, newAddress, Load32(entry + kUser)));
        if (hasAddress && Load32(entry + kUser) == 0 && Call(ctx, base, XNetRegisterKey, newAddress, newAddress + kKeyOfAddress) == 0)
            SetFlags(entry, kHasNewKey, true);
        return Call(ctx, base, system_session_note_new_host, session);
    }
    // Over the internet: the service gives the new address
    if (isNewHost != 0)
        Call(ctx, base, memory_fill, newAddress, 0u, kAddressSize);
    SetBits(entry + kUnderWay, kChangeHost, true);
    SetBits(kSystemSessionTasks, kChangeHost, true);
    // The task: {.., +8 its kind, +12 the description, .., +24 which session, +28 what to do then, +32 (byte) it has worked, .., +36 the answer,
    // .., +42 (byte) whether this console is the host, +44 the new address}
    const uint32_t task = entry + kTask;
    const uint32_t isHost = Load8(entry + kIsNewHost);
    Store32(task + 8, kChangesHost);
    Store32(task + 12, entry + kDone);
    Store32(task + 44, newAddress);
    Store32(task + 24, session);
    Store32(task + 28, kWhenDone);
    Store8(task + 32, 0);
    Store32(task + 36, 0);
    Store8(task + 42, isHost);
    // Another thread does it. If that has no place for it, do it here
    const uint32_t isTaken = Call(ctx, base, shared_places_add, task);
    return True(isTaken) ? isTaken : CallMethod(ctx, base, task, kTaskBegin);
})

// Takes back the key that belonged to the change of the host, and forgets the new address.
//   In:  r3 session: which of the eight
//        r4 entry: its 1592 bytes
//   Out: r3 = a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(823FF978, system_session_forget_new_key, {
    const uint32_t session = ctx.r3.u32, entry = ctx.r4.u32;
    GuestFrame frame(ctx, base, 16);
    // Only the local network needs that; over the internet the service does it
    if ((Load32(entry + kFlags) & kHasNewKey) != 0 && Load32(entry + kKind) == kLocalNetwork && Load32(entry + kUser) == 0)
        Call(ctx, base, XNetUnregisterKey, entry + kNewAddress);
    return Call(ctx, base, system_session_forget_new_address, session);
})

// Finds a free one among the console's eight sessions, and empties it.
//   Out: r3 = which one, or 8 with nothing done if all are taken
// (name unconfirmed)
H3_REPLACE_INT(823FFDE8, system_session_take_entry, {
    GuestFrame frame(ctx, base, 32);
    uint32_t session = 0;
    while (session < kSessions && (Load32(Session(session) + kFlags) & kIsInUse) != 0)
        ++session;
    if (session == kSessions)
        return session;
    // Everything is 0 at first, and it has no kind
    const uint32_t entry = Session(session);
    Call(ctx, base, memory_fill, entry, 0u, kSessionSize);
    Store32(entry + kFlags, 0);
    Store32(entry + kKind, kNone);
    Store32(entry + kFlags, kIsInUse);
    Store16(entry + kUnderWay, 0);
    Store16(entry + kToDo, 0);
    for (const uint32_t description : {kWanted, kAsked, kDone})
        Call(ctx, base, memory_fill, entry + description, 0u, kDescriptionSize);
    // The task that belongs to it
    Store16(entry + kTask + 4, 0);
    Store16(entry + kTask + kTaskState, 0);
    Store32(entry + kTask, kTaskFunctions);
    return session;
})

// Finds the first user of this console who isn't the guest of somebody else. A session on the internet is made in their name.
//   Out: r3 = which of the four users, or -1 if there is none
// (name unconfirmed)
H3_REPLACE_INT(823FFEE0, users_find_first_not_guest, {
    GuestFrame frame(ctx, base, 48);
    constexpr uint32_t kUserSize = 2512, kIsHereWithoutAccount = 4, kAccounts = 4, kAccountSize = 392;
    // The first 16 bits of an account's number say what it is: 9 in the lowest four is an online account, 0xC0 is the number of a guest of it
    constexpr uint32_t kAccountKind = 0xF, kIsOnlineAccount = 9, kGuestNumber = 0xC0;
    for (uint32_t user = 0; user != kNone; user = NextUser(user))
    {
        // Is there somebody?
        const uint32_t entry = kConsoleUsers + user * kUserSize;
        if (!True(Call(ctx, base, user_is_signed_in, entry)) && (Load16(entry) & kIsHereWithoutAccount) == 0)
            continue;
        // Without an account they can't be the guest of one
        const uint32_t account = SignedShort(kUserPlayer + user * kUserSize);
        if (account >= kAccounts)
            return user;
        const uint32_t number = Load16(kOwnUserAccounts + account * kAccountSize);
        if ((number & kAccountKind) != kIsOnlineAccount || (number & kGuestNumber) == 0)
            return user;
    }
    return kNone;
})

// The online service has made a session, or changed it: takes over what was asked for as what is there. The players must be brought in
// again.
//   In:  r3 session: which of the eight
//   Out: r3 = a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(823FFFD0, system_session_note_made, {
    const uint32_t session = ctx.r3.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 48);
    constexpr uint32_t kMostPlayers = 16, kPlayerSize = 16, kIsUsed = 1;
    const uint32_t entry = Session(session), asked = entry + kAsked, done = entry + kDone, list = done + kPlayerList;
    CopyDescription(ctx, base, done, asked);
    // The address that the service has given counts for the wanted description, too
    Call(ctx, base, memory_copy, entry + kWanted + kAddress, asked + kAddress, kAddressSize);
    Store32(entry + kWanted + kSystemHandle, Load32(done + kSystemHandle));
    // It exists now
    Store32(entry + kFlags, (Load32(entry + kFlags) | kExists) & ~uint32_t(kIsRefused));
    // Were there players in it? Then the service must hear of them again
    for (uint32_t i = 0; i < kMostPlayers; ++i)
        if ((Load16(list + i * kPlayerSize) & kIsUsed) != 0)
        {
            Call(ctx, base, memory_fill, list, 0u, kMostPlayers * kPlayerSize);
            SetFlags(entry, kPlayersCome, true);
            SetBits(entry + kToDo, kChange | kBringIn, true);
            break;
        }
    const uint32_t kind = Load32(entry + kKind);
    if (kind == kLocal)
        return list;
    // Over the network: measure its speed again if this isn't the internet, and answer when others measure the connection
    constexpr uint32_t kAnswer = 1;
    Store8(kNetworkSpeedIsKnown, kind == kInternet ? 1 : 0);
    Store8(Load32(kNetworkSpeed) + 138761, kind == kInternet ? 1 : 0);
    const uint32_t last = Call(ctx, base, network_send_speed_update);
    return Load8(kMeasuringIsReady) != 0 ? Call(ctx, base, XNetQosListen, done + kAddress, 0u, 0u, 0u, kAnswer) : last;
})

// A session doesn't exist at the online service any more: empties what was known about it, or frees the whole entry if it shall go.
//   In:  r3 session: which of the eight
//   Out: r3 = a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(82400260, system_session_note_disposed, {
    const uint32_t session = ctx.r3.u32;
    GuestFrame frame(ctx, base, 16);
    constexpr uint32_t kHandle = 88;  // in a description: the number that the console has for it
    const uint32_t entry = Session(session);
    Store32(entry + kDone + kHandle, 0);
    SetFlags(entry, kExists | kIsRefused, false);
    if ((Load16(entry + kToDo) & kFree) != 0)
    {
        // The whole entry shall go: a task that is under way ends without it
        SetBits(entry + kToDo, kFree, false);
        uint32_t last = session;
        if (Load16(entry + kTask + kTaskState) == kTaskIsUnderWay)
            last = Call(ctx, base, system_task_let_run_alone, entry + kTask);
        SetFlags(entry, kIsInUse, false);
        return last;
    }
    // It can be made again later
    Call(ctx, base, memory_fill, entry + kNewAddress, 0u, kAddressSize);
    Call(ctx, base, memory_fill, entry + kDone, 0u, kDescriptionSize);
    Call(ctx, base, memory_fill, entry + kAsked, 0u, kDescriptionSize);
    return entry + kAsked;
})

// Called when the task "end the session" is over, no matter whether it has worked.
//   In:  r3 session: which of the eight
//   Out: r3 = a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(82400340, system_session_dispose_done, {
    const uint32_t session = ctx.r3.u32;
    GuestFrame frame(ctx, base, 32);
    const uint32_t entry = Session(session);
    NoteTaskIsOver(entry, kEnd);
    Call(ctx, base, CloseHandle, Load32(entry + kDone + kSystemHandle));
    // None of the three handles is good any more
    for (const uint32_t description : {kWanted, kAsked, kDone})
        Store32(entry + description + kSystemHandle, 0);
    return Call(ctx, base, system_session_note_disposed, session);
})

// The online service knows about the new host of a session.
//   In:  r3 session: which of the eight
//   Out: r3 = a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(824003C0, system_session_note_new_host, {
    const uint32_t session = ctx.r3.u32;
    const uint32_t entry = Session(session);
    SetFlags(entry, kHostHasChanged, true);
    NoteWhoIsHost(entry, kIsNewHost);
    // In the local network the others must hear of it from this console
    return Load32(entry + kKind) == kLocalNetwork ? Call(ctx, base, network_answer_measuring_begin, entry + kDone + kAddress) : session;
})

// Does nothing. The end of a function that has lost its work in this version of the game.
// (name unconfirmed)
H3_REPLACE_INT(82400460, system_session_nothing_1, {
    return ctx.r3.u32;
})

// Forgets the address that a session should get with a new host, unless the online service must still hear of it.
//   In:  r3 session: which of the eight
//   Out: r3 = a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(82400468, system_session_forget_new_address, {
    const uint32_t session = ctx.r3.u32;
    const uint32_t entry = Session(session);
    SetFlags(entry, kHostHasChanged | kHasNewKey, false);
    // It is still needed for telling the service
    if ((Load16(entry + kToDo) & kChangeHost) != 0)
        return session;
    Call(ctx, base, memory_fill, entry + kNewAddress, 0u, kAddressSize);
    return entry + kNewAddress;
})

// Does nothing. The end of a function that has lost its work in this version of the game.
// (name unconfirmed)
H3_REPLACE_INT(824004B8, system_session_nothing_2, {
    return ctx.r3.u32;
})

// Called when the task "change the host" is over. Without a new address the game goes on with this console as the only one.
//   In:  r3 session: which of the eight
//        r4 worked: 1 if it has worked
//   Out: r3 = a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(824004C0, system_session_change_of_host_done, {
    const uint32_t session = ctx.r3.u32, worked = ctx.r4.u32;
    GuestFrame frame(ctx, base, 80);
    const uint32_t entry = Session(session), empty = frame.Address(0);
    NoteTaskIsOver(entry, kChangeHost);
    SetToZero(empty, kAddressSize);
    if (CompareBytes(entry + kNewAddress, empty, kAddressSize) == 0 || !True(worked))
        return Call(ctx, base, system_session_give_up, session);
    // From now on the service knows the new host
    SetFlags(entry, kHasNewKey, true);
    return Call(ctx, base, system_session_note_new_host, session);
})

// The players of the last task are in the session at the online service now.
//   In:  r3 session: which of the eight
//   Out: r3 = a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(82400620, system_session_note_players_in, {
    const uint32_t session = ctx.r3.u32;
    GuestFrame frame(ctx, base, 32);
    const uint32_t entry = Session(session), count = Load32(entry + kChangedCount), flags = Load32(entry + kFlags),
        list = entry + kDone + kPlayerList;
    // They come on the list of those who are in
    if (count != 0)
        Call(ctx, base, session_player_list_add, list, 0u, entry + kChangedPlayers, entry + kChangedPlaces, entry + kChangedTeams, count);
    Store32(entry + kChangedCount, 0);
    Store32(entry + kFlags, (flags & ~uint32_t(kPlayersCome | kPlayersAreIn)) | kPlayersAreIn);
    return count != 0 ? list : session;
})

// The players of the last task are out of the session at the online service now.
//   In:  r3 session: which of the eight
//   Out: r3 = a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(82400748, system_session_note_players_out, {
    const uint32_t session = ctx.r3.u32;
    GuestFrame frame(ctx, base, 16);
    const uint32_t entry = Session(session), count = Load32(entry + kChangedCount), list = entry + kDone + kPlayerList;
    // They go off the list of those who are in
    if (count != 0)
        Call(ctx, base, session_player_list_remove, list, 0u, entry + kChangedPlayers, count);
    Store32(entry + kChangedCount, 0);
    return count != 0 ? list : session;
})

// The online service has failed for a session, or there is no new host for it: the game's session goes on with this console alone. If none
// of the game's sessions belongs to it, it is made anew.
//   In:  r3 session: which of the eight
//   Out: r3 = a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(82400920, system_session_give_up, {
    const uint32_t session = ctx.r3.u32;
    constexpr uint32_t kGameSessions = 3, kState = 424440, kSystemNumber = 426736;
    // Which of the game's three sessions (lobby, group and match) is it?
    const uint32_t sessions = Load32(kNetworkSessions);
    for (uint32_t i = 0; i < kGameSessions; ++i)
    {
        const uint32_t gameSession = Load32(sessions + i * 4);
        if (gameSession != 0 && Load32(gameSession + kState) != 0 && Load32(gameSession + kSystemNumber) == session)
            return Call(ctx, base, session_become_only_host, gameSession, 0u);
    }
    return Call(ctx, base, system_session_make_anew, session, 0u);
})
