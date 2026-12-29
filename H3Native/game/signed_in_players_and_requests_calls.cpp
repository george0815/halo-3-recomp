// Who is signed in at this console and what they may do online, and requests that wait for their turn.
//
// They call other functions of the game or change its memory, in the same order as the original.
// H3Native/README.md explains how to read these functions; names are guesses.

#include "objects/call_helpers.h"
#include "replace.h"
#include "types/variables_menus.h"
#include "types/variables_network.h"

#include <bit>
#include <cstdint>

H3_GAME_FUNCTION(8208A438, user_check_privilege);
H3_GAME_FUNCTION(8208A9D8, console_is_online);
H3_GAME_FUNCTION(820950F8, controller_get_sign_in_info);
H3_GAME_FUNCTION(823A1298, random_bytes_make);
H3_GAME_FUNCTION(823A7A58, report_upload_update);
H3_GAME_FUNCTION(823A7CE0, report_upload_failed);
H3_GAME_FUNCTION(824042A0, web_request_free);
PPC_EXTERN_FUNC(__imp__KeQuerySystemTime);
PPC_EXTERN_FUNC(__imp__XamUserGetSigninInfo);

namespace
{
    using namespace h3::native::objects::call_helpers;
    using namespace h3::native::vars;
    using h3::native::Call;
    using h3::native::GuestFrame;
    using h3::native::objects::Load16;
    using h3::native::objects::Load32;
    using h3::native::objects::Load8;

    // Makes one number out of several words, such that other words almost surely give another number (Bob Jenkins' "lookup3")
    uint32_t MixWords(uint32_t first, uint32_t second, uint32_t bytes, uint32_t seed)
    {
        const uint32_t start = 0xDEADBEEF + bytes + seed;
        uint32_t a = first + start, b = second + start, c = start;
        const auto Mix = [](uint32_t& changed, uint32_t other, int by) {
            changed ^= other;
            changed -= std::rotl(other, by);
        };
        Mix(c, b, 14);
        Mix(a, c, 11);
        Mix(b, a, 25);
        Mix(c, b, 16);
        Mix(a, c, 4);
        Mix(b, a, 14);
        Mix(c, b, 24);
        return c;
    }
}

// Notes who is signed in at each controller: name, number, whether it is a guest, and what the person may do online (the "privileges" of the
// account, which its membership and the settings for families decide).
//   In:  nothing
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(82094AC8, signed_in_players_update, {
    // {(bool) signed in, (bool) can go online, (bool) may play online, (bool) plays online although the membership doesn't cover it, +4 (bool)
    // may see what others have made, +5 (bool) at least what friends have made, +8 which guest or -1, +16 a
    // number for this player at this console, 8 bytes, +24 the player's number, +32 the number online, +40 the name, 16 letters}
    constexpr uint32_t kPlayerSize = 72, kMostPlayers = 4, kNameLetters = 16;
    constexpr uint32_t kUserSize = 2512, kSlotSize = 392, kSlotIsOnline = 2;
    constexpr uint32_t kOnlineNumber = 1, kHereNumber = 2;  // what is asked for
    constexpr uint32_t kPlay = 254, kPlaysBecauseOfMembership = 253, kSeesWhatOthersMade = 247, kSeesWhatFriendsMade = 246;  // rights
    constexpr uint32_t kUnknownLetter = 0x25A1;             // a square
    if (Load8(kNetworkIsReady) == 0)
        return ctx.r3.u32;
    GuestFrame frame(ctx, base, 272);
    // {number, +8 bits: 1 can go online, 2 is a guest, +12 state: 2 online, +16 which guest, +20 whose guest, +24 the name}
    const uint32_t info = frame.Address(32), other = frame.Address(80), answer = frame.Address(4);
    const auto GetInfo = [&](uint32_t player, uint32_t what, uint32_t out) { return Call(ctx, base, controller_get_sign_in_info, player,
        what, out) == 0; };
    const auto GetRight = [&](uint32_t player, uint32_t right) { return Call(ctx, base, user_check_privilege, player, right,
        answer) == 0; };
    bool isBlocked = false, seesOfOthers = true, seesOfFriends = true;

    for (uint32_t i = 0; i < kMostPlayers; ++i)
    {
        const uint32_t entry = kSignedInPlayers + i * kPlayerSize;
        uint32_t host = i;  // for a guest: the player who brought it
        bool guestPlaysWithout = false;
        const auto Look = [&] {
            if (!GetInfo(i, kHereNumber, info))
                return false;
            if ((Load32(info + 8) & 2) == 0)
                return true;
            host = Load32(info + 20);
            const bool hasHost = GetInfo(host, kHereNumber, other);
            if (hasHost)
                Store64(info, Load64(other));
            if (GetRight(host, kPlaysBecauseOfMembership))
                guestPlaysWithout = Load8(entry + 2) != 0 && Load32(answer) == 0;
            return hasHost;
        };
        if (!Look())
        {
            // Nobody there any more: forget everything
            if (Load8(entry) != 0)
            {
                for (uint32_t k = 0; k < kPlayerSize; k += 8)
                    Store64(entry + k, 0);
                Call(ctx, base, random_bytes_make, 8u, entry + 16);  // any number, but not 0
                if (Load64(entry + 16) == 0)
                    Store64(entry + 16, 2);
            }
            continue;
        }

        const uint32_t bits = Load32(info + 8);
        const uint64_t number = Load64(info);
        const bool isGuest = (bits & 2) != 0, wasGuest = Load32(entry + 8) != kNone;
        if (number != Load64(entry + 24) || isGuest != wasGuest)
        {
            // Somebody else. The number for this console is mixed from the player, the console, and for guests the place
            Store64(entry + 32, 0);
            const uint32_t seed = isGuest ? MixWords(i, 0, 4, kNone) : kNone;
            Store32(entry + 8, isGuest ? Load32(info + 16) : kNone);
            const uint32_t low = MixWords(uint32_t(number >> 32), uint32_t(number), 8, seed);
            const uint32_t high = MixWords(Load32(kOwnAddress), Load16(kOwnAddress + 4), 6, low);
            const uint64_t mixed = uint64_t(high) << 32 | low;
            Store64(entry + 16, mixed != 0 ? mixed : 1);
        }
        for (uint32_t k = 0; k < kNameLetters; ++k)
        {
            const uint32_t letter = Load8(info + 24 + k);
            Store16(entry + 40 + k * 2, k == kNameLetters - 1 ? 0 : letter <= 127 ? letter : kUnknownLetter);
            if (letter == 0)
                break;
        }
        const uint32_t canGoOnline = bits & 1;
        Store64(entry + 24, number);
        Store8(entry, 1);
        Store8(entry + 1, canGoOnline);

        if (Load32(info + 12) == 2)
        {
            if (GetInfo(i, kOnlineNumber, other))
                Store64(entry + 32, Load64(other));
            if (GetRight(i, kPlay))
            {
                const bool mayPlay = Load32(answer) == 1;
                Store8(entry + 2, mayPlay ? 1 : 0);
                const int32_t slot = Short(kConsoleUsers + i * kUserSize + 2);
                if (!mayPlay && slot >= 0 && slot < 4 && Load32(kOwnUsers + uint32_t(slot) * kSlotSize) == kSlotIsOnline)
                    isBlocked = true;
            }
            if (Load32(entry + 8) == kNone)
            {
                if (GetRight(i, kPlaysBecauseOfMembership))
                    Store8(entry + 3, Load8(entry + 2) != 0 && Load32(answer) == 0 ? 1 : 0);
            }
            else
                Store8(entry + 3, guestPlaysWithout ? 1 : 0);
        }
        else if (canGoOnline == 0 || True(Call(ctx, base, console_is_online)))
            Store8(entry + 2, 0);

        if (!GetRight(host, kSeesWhatOthersMade) || Load32(answer) != 0)
            continue;
        seesOfOthers = false;
        if (GetRight(host, kSeesWhatFriendsMade) && Load32(answer) == 0)
            seesOfFriends = false;
    }

    // One player who isn't allowed to do something is enough: then nobody at this console is
    for (uint32_t i = 0; i < kMostPlayers; ++i)
    {
        const uint32_t entry = kSignedInPlayers + i * kPlayerSize;
        Store8(entry + 4, seesOfOthers ? 1 : 0);
        Store8(entry + 5, seesOfFriends ? 1 : 0);
        if (isBlocked && Load8(entry) != 0 && Load8(entry + 1) != 0)
            Store8(entry + 2, 0);
    }
    return ctx.r3.u32;
})

// Asks the console's system who is signed in at a controller.
//   In:  r3 which controller; r4 which of the player's numbers: 1 online, 2 at this console; r5 where to put the answer, 40 bytes
//   Out: r3 = 0, or the number of the error
// (name unconfirmed)
H3_REPLACE_INT(820950F8, controller_get_sign_in_info, {
    constexpr uint32_t kFacility = 0x1FFF0000, kUsualErrors = 0x70000, kOtherError = 1627;
    GuestFrame frame(ctx, base, 16);
    const uint32_t result = Call(ctx, base, __imp__XamUserGetSigninInfo, ctx.r3.u32, ctx.r4.u32, ctx.r5.u32);
    if (int32_t(result) >= 0)
        return 0;
    return (result & kFacility) == kUsualErrors ? result & 0xFFFF : kOtherError;
})

// Goes through the two lists of requests to web servers that wait, as long as not too many run at the same time. This version of the game doesn't
// begin any of them: the first one that is found in each list is ended as "given up". Only in the second list a request that is done in several
// steps stays where it is, and those behind it wait, too.
//   In:  nothing
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(820959C8, waiting_requests_start, {
    constexpr uint32_t kPlaces = 16, kListSize = kPlaces * 4, kListCount = 2, kRequestSize = 20;
    constexpr uint32_t kMostAtOnce = 0x82026630;  // for each list
    constexpr uint32_t kGivenUp = 2;              // why it ends
    constexpr uint32_t kInSteps = 4;              // a kind of request
    GuestFrame frame(ctx, base, 80);
    for (uint32_t list = 0; list < kListCount; ++list)
    {
        const int32_t most = int32_t(Load32(kMostAtOnce + list * 4));
        const auto RequestAt = [&](uint32_t place) { return Load32(kWebWaiting + list * kListSize + place * 4); };
        // {the request itself {.., +8 (2 bytes) its kind}, +4 which one comes after it, or -1}
        const auto EntryOf = [&](uint32_t request) { return kWebRequests + request * kRequestSize; };
        int32_t running = 0;
        for (uint32_t i = 0; i < kPlaces; ++i)
            if (const uint32_t request = RequestAt(i); request != kNone && Load32(EntryOf(request) + 4) != kNone)
                ++running;

        for (uint32_t i = 0; i < kPlaces && running < most; ++i)
        {
            const uint32_t request = RequestAt(i);
            ctx.r3.u32 = request;  // what the original leaves in r3
            if (request == kNone || Load32(EntryOf(request) + 4) != kNone)
                continue;
            if (list == 0 || Load16(Load32(EntryOf(request)) + 8) != kInSteps)
                Call(ctx, base, web_request_free, request, kGivenUp);
            break;
        }
    }
    return ctx.r3.u32;
})

// Asks the console's system for the date and time.
//   In:  r3 where to put it: 8 bytes, in steps of 100 nanoseconds since the year 1601
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(82095E20, system_get_date, { return Call(ctx, base, __imp__KeQuerySystemTime, ctx.r3.u32); })

// One step of the connection to a service on the network; when that says that it can't go on, the connection is given up.
//   In:  nothing
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(82095F68, network_service_update, {
    GuestFrame frame(ctx, base, 16);
    if (Load8(kReportsAreWanted) != 0 && !True(Call(ctx, base, report_upload_update)) && Load32(kReportStep) != 0)
        Call(ctx, base, report_upload_failed, 0u);
    return ctx.r3.u32;
})
