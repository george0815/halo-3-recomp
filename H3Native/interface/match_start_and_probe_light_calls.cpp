// Why a match can't be started from the lobby, and the light of a place as it is stored on the map.
//
// They call other functions of the game or change its memory, in the same order as the original.
// H3Native/README.md explains how to read these functions; names are guesses.

#include "game/start_status.h"
#include "objects/call_helpers.h"
#include "replace.h"
#include "types/variables_network.h"

#include <cstdint>

H3_GAME_FUNCTION(8208A9D8, console_is_online);
H3_GAME_FUNCTION(82095E20, system_get_date);
H3_GAME_FUNCTION(8216B908, real_from_half);
H3_GAME_FUNCTION(823B1E60, network_session_get_start_mode);
H3_GAME_FUNCTION(823C9F90, bit_vector16_first_set);
H3_GAME_FUNCTION(823C9FE0, bit_vector16_next_set);
H3_GAME_FUNCTION(823CAC90, bit_vector16_first_set_4524);
H3_GAME_FUNCTION(823CACE0, bit_vector16_next_set_4524);
H3_GAME_FUNCTION(8246F1F0, test_version_lacks_own_games);
H3_GAME_FUNCTION(8257AF18, hopper_find_by_number);
H3_GAME_FUNCTION(8257C588, matches_get_problem);
H3_GAME_FUNCTION(8257E0F0, matches_check_players);

namespace
{
    using namespace h3::native;
    using namespace h3::native::objects::call_helpers;
    using namespace h3::native::vars;
    using objects::Load16;
    using objects::Load32;
    using objects::Load8;
    using objects::ShiftBit;
    using objects::Single;
    using objects::TlsSlot;
    namespace ppc = cseries::ppc;

    constexpr uint32_t kNoneShort = 0xFFFF;
    constexpr uint32_t kControllerSize = 72, kControllerCount = 4;
    constexpr uint32_t kUp = 0x8203AAE4, kTen = 0x82022850;
    constexpr uint32_t kMembers = 4524;  // offset in a session of the players, 312 bytes each

    using namespace h3::native::game::start_status;  // why it can't start
}

// Why the players in the lobby can't start the match that they chose, and who of them is the reason.
//   In:  r3 number: which playlist of the matchmaking, 0xFFFF none
//        r4 needsOnline: whether they play over the online service, so that everybody needs an account for it
//        r5 isMatchmaking: whether the game looks for others to play with
//        r6 session: the players and consoles of the lobby
//        r7 to: gets the players who are the reason, one bit for each (2 bytes), or 0
//   Out: r3 = the problem (game/start_status.h), 0 if they can start
// (name unconfirmed)
H3_REPLACE_INT(8257C940, match_get_reason_not_to_start, {
    const uint32_t number = ctx.r3.u32 & 0xFFFF, needsOnline = ctx.r4.u32, isMatchmaking = ctx.r5.u32, session = ctx.r6.u32, to = ctx.r7.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 160);
    const uint32_t nowAt = frame.Address(0), state = frame.Address(16);
    uint32_t players = 0;
    const uint32_t match = Call(ctx, base, hopper_find_by_number);
    const auto AddPlayer = [&](uint32_t player) { players |= ShiftBit(player) & 0xFFFF; };
    // Adds everybody who may not play online
    const auto AddThoseWhoMayNot = [&] {
        bool isAny = false;
        for (uint32_t i = Call(ctx, base, bit_vector16_first_set_4524, session); i != kNone; i = Call(ctx, base, bit_vector16_next_set_4524,
            session, i)) if (Load8(session + i * 312 + kMembers + 109) == 0) {
                AddPlayer(i);
                isAny = true;
            }
        return isAny;
    };

    // Matchmaking in a lobby that isn't on the online service: what do the players at this console need for it?
    const auto CheckControllers = [&]() -> uint32_t {
        if (!True(Call(ctx, base, console_is_online)))
            for (uint32_t i = 0; i < kControllerCount; ++i)
                if (Load8(kSignedInPlayers + i * kControllerSize + 1) != 0)
                    return kMustConnect;
        for (uint32_t i = 0; i < kControllerCount; ++i)
            if (Load8(kSignedInPlayers + i * kControllerSize) != 0 && Load8(kSignedInPlayers + i * kControllerSize + 2) == 0)
            {
                AddThoseWhoMayNot();
                return kNeedsOnlineAccounts;
            }
        return kNeedsOnlineService;
    };
    // Their accounts, the version of the game, and how many play on one split screen
    const auto CheckPlayers = [&]() -> uint32_t {
        if (True(needsOnline) && AddThoseWhoMayNot())
            return kMayNotPlayOnline;
        if (Call(ctx, base, network_session_get_start_mode) == 1 && True(Call(ctx, base, test_version_lacks_own_games)))
            return kNoOwnGamesInTestVersion;
        uint32_t reason = kNoProblem, i = Call(ctx, base, bit_vector16_first_set, session);
        const int32_t mostOnScreen = int32_t(Load32(kMostPlayersOfConsole));
        for (; i != kNone; i = Call(ctx, base, bit_vector16_next_set, session, i))
        {
            const uint32_t machine = session + i * 280;
            if (int32_t(Load32(machine + 296)) > mostOnScreen)
                for (uint32_t j = 0; j < 4; ++j)
                    if (const uint32_t player = Load32(machine + 300 + j * 4); player != kNone)
                        AddPlayer(player);
            if (players != 0)
                reason = kTooManyOnSplitScreen;
        }
        return reason;
    };
    // The playlist: is it open now, and is the group neither too small nor too large?
    const auto CheckMatch = [&]() -> uint32_t {
        if (number == kNoneShort)
            return kNoProblem;
        const uint64_t now = Load64(nowAt), begin = Load64(match + 80), end = Load64(match + 88);
        if (begin != 0 && begin > now)
            return kTooEarly;
        if (end != 0 && end < now)
            return kTooLate;
        const int32_t count = int32_t(Load32(session + 4520));
        if (count < int32_t(Load32(match + 116)))
            return kGroupTooSmall;
        return count > int32_t(Load32(match + 120)) ? kGroupTooLarge : kNoProblem;
    };
    // What the playlist asks from its players. The state has a set of players for each condition; +0 is all of them
    const auto CheckConditions = [&]() -> uint32_t {
        Call(ctx, base, matches_check_players, match, session, state);
        const uint32_t all = Load32(state);
        const auto Fails = [&](uint32_t offset, bool needsAll) {
            const uint32_t those = Load32(state + offset);
            if (needsAll ? those == all : those != 0)
                return false;
            players = (needsAll ? all & ~those : all) & 0xFFFF;
            return true;
        };
        // What the machines have found themselves comes first
        if (Fails(16, true))
            return Load32(state + 20);
        if (Load32(state + 20) != 0)
            return Load32(state + 20);
        if (Fails(64, true))
            return kMapsAreMissing;
        if (Fails(12, true))
            return kIsBanned;
        if (Fails(8, true))
            return kWaitsForPlayerStatistics;
        // For some lists it is enough when one player of the group fulfills this
        const bool allNeedGames = Load8(match + 132) != 0, allNeedExperience = Load8(match + 133) != 0;
        if (Fails(40, allNeedGames))
            return kTooFewGames;
        if (Fails(44, allNeedGames))
            return kTooManyGames;
        if (Fails(48, allNeedExperience))
            return kTooLittleExperience;
        if (Fails(52, allNeedExperience))
            return kTooMuchExperience;
        // Lists that only some players may see, or only one kind of account
        if (Load32(match + 124) != kNone && Fails(56, Load8(match + 134) != 0))
            return kNoAccess;
        if (Fails(60, Load8(match + 135) != 0))
            return kNeedsPaidAccount + (Load32(match + 128) != 0 ? 1 : 0);
        if (Fails(24, true))
            return kWrongRegion;
        // Some lists allow no guests
        if (Load8(match + 143) == 0 && Load32(state + 4) != 0)
        {
            players = Load32(state + 4) & 0xFFFF;
            return kGuestNotAllowed;
        }
        return kNoProblem;
    };

    uint32_t reason = kNoProblem;
    // Which of the questions matter here? The first answer that isn't "they can" counts
    if (True(isMatchmaking) && !True(needsOnline))
        reason = CheckControllers();
    else
    {
        if (True(isMatchmaking))
        {
            reason = Call(ctx, base, matches_get_problem, isMatchmaking, number != kNoneShort ? 1u : 0u);
            if (reason == kNoProblem && (number == kNoneShort || match == 0))
                reason = kInvalidPlaylist;
        }
        if (reason == kNoProblem)
            reason = CheckPlayers();
    }
    Call(ctx, base, system_get_date, nowAt);
    if (reason == kNoProblem)
        reason = CheckMatch();
    if (reason == kNoProblem && match != 0)
        reason = CheckConditions();
    if (to != 0)
        Store16(to, players);
    return reason;
})

// Unpacks the light of one place: how much of it comes from where, for red, green and blue.
//   In:  r3 the light as it is stored, 35 short numbers; r4 the place; r5 where to put it {+0 place, +12, +156 and +300 nine numbers
//        for red, green and blue, +444 zero, +456 up, +468 direction of the strongest light, +480 its color, +492 ten, +496 off}
//   Out: r3 left over
// (name unconfirmed)
H3_REPLACE_INT(825804A0, probe_light_unpack, {
    const uint32_t stored = ctx.r3.u32, place = ctx.r4.u32, to = ctx.r5.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 32);
    const double zero = Real(kZero);
    const uint32_t x = Load32(place), y = Load32(place + 4);
    for (uint32_t i = 0; i < 12; i += 4)
        StoreFloat(to + 444 + i, zero);
    const uint32_t z = Load32(place + 8);
    StoreFloat(to + 492, Real(kTen));
    Store8(to + 496, 0);
    // Where it is, and what isn't stored: up is always up, and nothing is hidden
    Store32(to, x);
    Store32(to + 4, y);
    Store32(to + 8, z);
    Copy(to + 456, kUp, 12);

    // The numbers are stored with half of the usual size
    const auto Unpack = [&](uint32_t offset, uint32_t from) {
        Call(ctx, base, real_from_half, uint32_t(Load16(stored + from)));
        StoreFloat(to + offset, ctx.f1.f64);
    };
    // The strongest light first: its direction, then its color
    for (uint32_t i = 0; i < 3; ++i)
        Unpack(468 + i * 4, i * 2);
    for (uint32_t i = 0; i < 3; ++i)
        Unpack(480 + i * 4, 8 + i * 2);
    for (uint32_t i = 0; i < 9; ++i)
    {
        Unpack(12 + i * 4, 16 + i * 2);
        Unpack(156 + i * 4, 34 + i * 2);
        Unpack(300 + i * 4, 52 + i * 2);
    }
    return ctx.r3.u32;
})
