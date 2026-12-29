// What the console itself knows about the sessions that it has made or joined: at most eight, for the lobby, the match and so on. The
// online service is told step by step; so for each session there is how it shall be, how it was in the last task for the service, and
// how the service knows it now.

#pragma once

#include "game/network_clock.h"
#include "objects/call_helpers.h"
#include "types/variables_network.h"

#include <cstdint>

PPC_EXTERN_FUNC(sub_8258E090);  // memory_copy

namespace h3::native::game::console_sessions
{
    using namespace objects::call_helpers;

    constexpr uint32_t kSessions = 8, kSessionSize = 1592;

    // Where things are in one of them
    constexpr uint32_t kKind = 0;                                        // see Kind
    constexpr uint32_t kUser = 4;                                        // which user has made it
    constexpr uint32_t kFlags = 8;                                       // see Flag
    constexpr uint32_t kUnderWay = 12, kToDo = 14;                       // 2 bytes each: see Work
    constexpr uint32_t kTask = 16;                                       // the task for the service, see below
    constexpr uint32_t kTriedAt = 264;                                   // when something failed the last time
    constexpr uint32_t kWanted = 272, kAsked = 624, kDone = 976;         // the three descriptions, see below
    constexpr uint32_t kChangedPlayers = 1328, kChangedPlaces = 1456;    // whom the last task was about, 16 at most: their numbers, 8
    constexpr uint32_t kChangedTeams = 1472, kChangedCount = 1488;       //   bytes each, kinds of places and teams, and how many they are
    constexpr uint32_t kIsNewHost = 1492, kWasHost = 1493;               // a byte each: this console becomes the host; it was the host before
    constexpr uint32_t kNewAddress = 1494;                               // the address after the host has changed
    constexpr uint32_t kSearchFacts = 1556, kSearchFactCount = 1588;     // two facts by which others can search: {which one, its value}

    // In a description
    constexpr uint32_t kDescriptionSize = 352;
    constexpr uint32_t kOptions = 4;                                     // 2 bytes, see Option
    constexpr uint32_t kPrivatePlaces = 8, kOpenPlaces = 12;             // how many places are kept for friends, and how many are for all
    constexpr uint32_t kAddress = 16;                                    // how others reach it, see below
    constexpr uint32_t kNonce = 80;                                      // a number by chance from the service, 8 bytes
    constexpr uint32_t kSystemHandle = 88;                               // the number that the console has for it, 0 if it isn't there
    constexpr uint32_t kPlayerList = 96;                                 // 16 of 16 bytes: {flags, .., +8 the player's number}

    // An address: the number of the session (8 bytes), the host's address (36 bytes), and the key for the connection (16 bytes)
    constexpr uint32_t kAddressSize = 60, kNumberSize = 8, kHostOfAddress = 8, kKeyOfAddress = 44;

    enum Kind : uint32_t { kLocal = 0, kLocalNetwork = 1, kInternet = 2 };

    enum Flag : uint32_t
    {
        kIsInUse = 1,
        kResultsCount = 2,
        kWaits = 4,                 // something failed: it waits before the next try
        kExists = 16,               // at the service
        kIsRefused = 32,            // the service couldn't make it
        kHostChanges = 64,
        kHostHasChanged = 128,      // and the service knows
        kHasNewKey = 256,           // the key of the new address is registered
        kAddressIsExchanged = 512,  // the new address is in use, and the old one is kept in its place
        kPlayersCome = 1024,
        kPlayersAreIn = 2048,
        kPlayersAreRefused = 4096,
        kMatchHasBegun = 0x2000,    // at the service
        kBeginHasFailed = 0x4000,
        kMatchIsOver = 0x8000,
        kEndHasFailed = 0x10000,
        kPlacesFollowHost = 0x20000,  // the host says how many places there are; 0x40000 when the service knows them
        kPlacesAreFixed = 0x40000,
    };

    enum Option : uint32_t { kIsHost = 1, kOnlyFriends = 2, kIsClosed = 512 };

    // What system_session_get_flags tells about a session, 2 bytes
    namespace told
    {
        constexpr uint32_t kIsBeingMade = 1, kExists = 2, kIsRefused = 4, kHostChanges = 8, kHostHasChanged = 16;
        constexpr uint32_t kPlayersCome = 32, kPlayersAreIn = 64, kPlayersAreRefused = 128;
        constexpr uint32_t kMatchBegins = 256, kMatchHasBegun = 512, kBeginHasFailed = 1024;
        constexpr uint32_t kMatchEnds = 2048, kMatchIsOver = 4096, kEndHasFailed = 8192;
    }

    // What can be done for a session. The one with the lowest bit comes first
    enum Work : uint32_t
    {
        kEnd = 1,
        kFree = 2,             // and the place becomes free
        kMake = 4,
        kForgetNewKey = 8,
        kChangeHost = 16,
        kBringAllInAgain = 32,
        kTakeOut = 64,         // players
        kChange = 128,         // the description
        kBringIn = 256,        // players
        kEndMatch = 512,
        kBeginMatch = 1024,
        kAnyWork = 0x7FF,
    };

    // The task for the service, one for each session: {its functions, .., +6 (2 bytes) how far it is, +8 what kind, ..}
    constexpr uint32_t kTaskState = 6, kTaskIsUnderWay = 2, kTaskBegin = 24;

    inline uint32_t Session(uint32_t which) { return vars::kSystemSessions + which * kSessionSize; }

    // Switches bits in 2 bytes on or off
    inline void SetBits(uint32_t at, uint32_t bits, bool isOn)
    {
        const uint32_t old = objects::Load16(at);
        Store16(at, isOn ? old | bits : old & ~bits);
    }

    inline void SetFlags(uint32_t session, uint32_t flags, bool isOn)
    {
        const uint32_t old = objects::Load32(session + kFlags);
        Store32(session + kFlags, isOn ? old | flags : old & ~flags);
    }

    // Notes what is to do, and that it needn't wait
    inline void DoSoon(uint32_t session, uint32_t work)
    {
        SetBits(session + kToDo, work, true);
        SetFlags(session, kWaits, false);
        Store32(session + kTriedAt, 0);
    }

    // The same, but it waits some time before it tries. Gives the time now
    inline uint32_t DoLater(PPCContext& ctx, uint8_t* base, uint32_t session, uint32_t work)
    {
        SetBits(session + kToDo, work, true);
        SetFlags(session, kWaits, true);
        const uint32_t now = Now(ctx, base);
        Store32(session + kTriedAt, now);
        return now;
    }

    // A task is over: nothing is under way any more
    inline void NoteTaskIsOver(uint32_t session, uint32_t work)
    {
        SetBits(session + kUnderWay, work, false);
        SetBits(vars::kSystemSessionTasks, work, false);
    }

    // Copies one description of a session to another one, but not the players
    inline void CopyDescription(PPCContext& ctx, uint8_t* base, uint32_t to, uint32_t from)
    {
        const uint32_t first = objects::Load32(from), privatePlaces = objects::Load32(from + kPrivatePlaces),
            openPlaces = objects::Load32(from + kOpenPlaces);
        const uint64_t nonce = Load64(from + kNonce);
        Store16(to + kOptions, objects::Load16(from + kOptions));
        Store32(to, first);
        Store32(to + kPrivatePlaces, privatePlaces);
        Store32(to + kOpenPlaces, openPlaces);
        Store64(to + kNonce, nonce);
        Call(ctx, base, sub_8258E090, to + kAddress, from + kAddress, kAddressSize);
        Store32(to + kSystemHandle, objects::Load32(from + kSystemHandle));
    }

    // Notes in all three descriptions whether this console is the host
    inline void NoteWhoIsHost(uint32_t session, uint32_t isHostAt)
    {
        for (const uint32_t description : {kWanted, kAsked, kDone})
            SetBits(session + description + kOptions, kIsHost, objects::Load8(session + isHostAt) != 0);
    }
}
