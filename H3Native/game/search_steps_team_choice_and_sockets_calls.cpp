// Three things that an online match needs: the search for games, whose wishes get wider from round to round (game_search_..); the division of
// the groups of players into teams that are as even as possible (team_.., teams_..); and the connections to servers over the network, which
// are sockets of the system (socket_..).
//
// They call other functions of the game or change its memory, in the same order as the original.
// H3Native/README.md explains how to read these functions; names are guesses.

#include "game/network_clock.h"
#include "objects/call_helpers.h"
#include "replace.h"
#include "types/variables_network.h"

#include <bit>
#include <cmath>
#include <cstdint>

H3_GAME_FUNCTION(82080608, system_milliseconds);
H3_GAME_FUNCTION(82088CB0, NetDll_select);
H3_GAME_FUNCTION(8208F2B0, network_get_last_error);
H3_GAME_FUNCTION(82198250, array_construct);
H3_GAME_FUNCTION(823D28F0, session_search_start);
H3_GAME_FUNCTION(824032D8, found_games_get_state);
H3_GAME_FUNCTION(82403518, found_games_stop_queries);
H3_GAME_FUNCTION(824230E8, skill_range_get_with_room);
H3_GAME_FUNCTION(8243FA38, game_search_note_failure);
H3_GAME_FUNCTION(8243FAC0, game_search_make_first_wishes);
H3_GAME_FUNCTION(8243FE50, game_search_make_second_wishes);
H3_GAME_FUNCTION(8243FF88, game_search_make_third_wishes);
H3_GAME_FUNCTION(82440288, game_search_fill_query);
H3_GAME_FUNCTION(824409A0, team_add_player);
H3_GAME_FUNCTION(82440AF0, team_add_party);
H3_GAME_FUNCTION(82440B68, team_remove_party);
H3_GAME_FUNCTION(82440CB0, team_take_strongest_party);
H3_GAME_FUNCTION(82440DD8, teams_get_largest_size_difference);
H3_GAME_FUNCTION(82441EA8, socket_make_non_blocking);
H3_GAME_FUNCTION(82442520, socket_open);
H3_GAME_FUNCTION(824425F8, address_to_system);
H3_GAME_FUNCTION(8246FD00, user_find_with_own_account);
H3_GAME_FUNCTION(8257B878, playlist_get_skill_distance);
H3_GAME_FUNCTION(8258C298, RtlAllocateHeap);
H3_GAME_FUNCTION(8258D720, library_global_get);
H3_GAME_FUNCTION(8258E090, memory_copy);
H3_GAME_FUNCTION(8258E5C0, memory_fill);  // memset
H3_GAME_FUNCTION(82609C20, network_socket);
H3_GAME_FUNCTION(82609C38, network_closesocket);
H3_GAME_FUNCTION(82609C48, network_shutdown);
H3_GAME_FUNCTION(82609C58, network_ioctlsocket);
H3_GAME_FUNCTION(82609CA8, network_connect);
H3_GAME_FUNCTION(82609CE8, network_recv);  // hkBsdSocket__vf4_helper
H3_GAME_FUNCTION(82609D18, network_sendto);
H3_GAME_FUNCTION(82609D40, network_socket_is_in_set);

namespace
{
    using namespace h3::native::objects::call_helpers;
    using namespace h3::native::vars;
    namespace objects = h3::native::objects;
    namespace ppc = h3::native::cseries::ppc;
    using h3::native::game::Now;
    using h3::native::Call;
    using h3::native::GuestFrame;
    using objects::Load16;
    using objects::Load32;
    using objects::Load8;
    using objects::ShiftBit;
    using objects::Single;

    // Places in the game's memory
    constexpr uint32_t kPropertyKinds = 0x8273A6B0;  // the kind of each value by which the service searches
    constexpr uint32_t kFirstSteps = 0x82808ADC;  // how many steps the first kind of search has
    constexpr uint32_t kSkillFrom = 0x82808AE8;  // how far the skill may be away at the beginning
    constexpr uint32_t kRankFrom = 0x82808AF0;  // the same for the rank
    constexpr uint32_t kRankAtEnd = 0x82808AF4;  // and at the end of the first kind of search
    constexpr uint32_t kSecondSteps = 0x82808B00;  // how many steps the second kind of search has
    constexpr uint32_t kRankAtLast = 0x82808B14;  // how far the average skill may be away at the end of the third kind

    double Fraction(uint32_t whole)
    {
        return Single(double(int32_t(whole)));
    }

    uint32_t KeepBetween(uint32_t number, uint32_t least, uint32_t most)
    {
        return int32_t(number) <= int32_t(least) ? least : int32_t(number) >= int32_t(most) ? most : number;
    }

    // A distance that grows from step to step: `from` in step 0, and `to` when all steps are over
    uint32_t DistanceInStep(uint32_t from, uint32_t to, uint32_t step, uint32_t steps)
    {
        return uint32_t(ppc::Fctiwz(Single(Single(Fraction(to - from) / Fraction(steps)) * Fraction(step) + Fraction(from))));
    }

    // Writes down two numbers: the wish goes from `distance` below the own number to `distance` above it, but not over the limits
    void WishNear(uint32_t wishAt, uint32_t ownAt, uint32_t distance, uint32_t least, uint32_t most)
    {
        Store32(wishAt, KeepBetween(Load32(ownAt) - distance, least, most));
        Store32(wishAt + 4, KeepBetween(Load32(ownAt) + distance, least, most));
    }

    // The same for a fraction without limits. Its distance grows from the number at `fromAt` to the one at `toAt`
    void WishNearFraction(uint32_t wishAt, uint32_t ownAt, uint32_t fromAt, uint32_t toAt, uint32_t step, uint32_t steps)
    {
        const double from = Real(fromAt);
        const double distance = Single(Single(Fraction(step) / Fraction(steps)) * Single(Real(toAt) - from) + from);
        StoreFloat(wishAt, Single(Real(ownAt) - distance));
        StoreFloat(wishAt + 4, Single(Real(ownAt) + distance));
    }

    // What a search doesn't care about any more, one bit for each (in the wishes at +80)
    constexpr uint32_t kAnyRank = 1, kAnySecondSkill = 2, kAnyLevel = 4, kAnyFirstNumber = 8, kAnySecondNumber = 16, kAnyLanguage = 32,
        kAnyConnection = 64, kAlsoLeavers = 128;

    void GiveUp(uint32_t wishes, uint32_t what)
    {
        Store16(wishes + 80, uint32_t(Load16(wishes + 80)) | what);
    }

    // How far two teams are apart at most, in one of the numbers that are kept about each team
    uint32_t LargestDifference(uint32_t teams, uint32_t offset)
    {
        constexpr uint32_t kTeamBytes = 3472;
        const int32_t teamCount = int32_t(Load32(teams));
        uint32_t largest = 0;
        for (uint32_t i = 0; int32_t(i) < teamCount; ++i)
            for (uint32_t j = 0; int32_t(j) < teamCount; ++j)
            {
                const uint32_t difference = Load32(teams + offset + i * kTeamBytes) - Load32(teams + offset + j * kTeamBytes);
                const uint32_t distance = int32_t(difference) < 0 ? 0 - difference : difference;
                if (i != j && int32_t(distance) >= int32_t(largest))
                    largest = distance;
            }
        return largest;
    }
}

// Counts for the present round how many of the games that were found are in which state.
//   In:  r3 search: the state of the search
// (name unconfirmed)
H3_REPLACE_INT(8243F5E0, game_search_count_states, {
    const uint32_t search = ctx.r3.u32;
    GuestFrame frame(ctx, base, 48);
    constexpr uint32_t kRoundBytes = 824, kGameBytes = 5224;
    // The round counts the games: {.., +76, +80 and +84 those in the states 1 to 3, +88 the bad ones, +92 why they are bad (12 reasons), +140 those
    // that this console waits for, +144 what for}
    const uint32_t round = search + Load32(search + 4) * kRoundBytes, count = Load32(kFoundGameCount), found = frame.Address(0);
    const auto CountUp = [&](uint32_t counter) { Store32(counter, Load32(counter) + 1); };
    Store32(search + 28, 0);
    SetToZero(round + 76, 68);
    for (uint32_t i = 0; int32_t(i) < int32_t(count); ++i)
    {
        // Has it answered at least one of the two questions?
        const uint32_t game = Load32(kFoundGameEntries) + i * kGameBytes;
        if (Load8(game + 92) != 0 || Load8(game + 93) != 0)
            CountUp(search + 28);
        // {the state, +4 why it is bad, +8 what the console waits for}. 1 nothing is known, 2 the connection to it was measured, 3 it has also said
        // what is played, 4 this console waits for it, 5 it is bad
        Call(ctx, base, found_games_get_state, kFoundGames, i, found);
        const uint32_t state = Load32(found);
        if (state >= 1 && state <= 3)
            CountUp(round + 72 + state * 4);
        else
        {
            const bool isWaiting = state == 4;
            CountUp(round + (isWaiting ? 140 : 88));
            CountUp(isWaiting ? round + 144 + Load32(found + 8) * 4 : round + 92 + Load32(found + 4) * 4);
        }
    }
    // All of them are done
    if (Load32(round + 88) + Load32(round + 140) == count)
        Store8(search, Load8(search) & 0xEF);
    return kFoundGames;
})

// Begins the next round of a search when the present one is over: first exactly what is wished, then wider and wider. After a failure, and
// when even the widest round was over, the same round is asked again.
//   In:  r3 search: the state of the search {(byte) bits: 4 answers are awaited, 8 the service has failed, +4 which round, +8 which kind of
//           round (0 to 2, 3 all are over), +12 which step of it, .., +24 how many questions, +28 and +32 how many games are asked and
//           were asked, .., +40 when the answers came, .., 824 bytes for each round}
//   Out: r3 = a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(8243F7A8, game_search_begin_round, {
    const uint32_t search = ctx.r3.u32;
    GuestFrame frame(ctx, base, 64);
    constexpr uint32_t kRoundBytes = 824, kLastKind = 3;
    enum : uint32_t { kIsAwaited = 4, kHasFailed = 8 };
    const auto Round = [&] { return search + Load32(search + 4) * kRoundBytes; };
    uint32_t time = search;
    bool mustRepeat = false, isOver = true;
    if (Load32(search + 4) != kNone)
    {
        // The last question failed: wait a while before it is asked again. Otherwise the answer has come: wait a little, so that the players
        // can read it
        mustRepeat = (Load8(search) & kHasFailed) != 0;
        const uint32_t since = Load32(mustRepeat ? Round() + 68 : search + 40);
        time = Now(ctx, base);
        isOver = int32_t(time - since) > int32_t(Load32(mustRepeat ? kSearchFailurePause : kSearchRoundPause));
    }
    // The last kind of round takes a while at least, and is asked again and again
    if (isOver && Load32(search + 8) == kLastKind)
    {
        const uint32_t since = Load32(Round() + 52);
        time = Now(ctx, base);
        isOver = int32_t(time - since) >= int32_t(Load32(kSearchShortestRound));
        mustRepeat = true;
    }
    if (!isOver)
        return time;

    // Give up what is still being asked
    Store32(search + 24, Load32(search + 24) + 1);
    Store8(search, Load8(search) & ~uint32_t(kHasFailed));
    Call(ctx, base, found_games_stop_queries);
    Store32(search + 32, Load32(search + 28) + Load32(search + 32));
    Store32(search + 28, 0);
    if (mustRepeat)
        // +64 of a round counts how often it was asked again
        Store32(Round() + 64, Load32(Round() + 64) + 1);
    else
    {
        // A new round: first nearly the same skill and rank, then a wider range, then nearly everything
        const uint32_t kind = Load32(search + 8), step = Load32(search + 12);
        Store32(search + 4, Load32(search + 4) + 1);
        const uint32_t wishes = Round() + 232;
        uint32_t stepCount = 0;
        if (kind == 0)
        {
            Call(ctx, base, game_search_make_first_wishes, search, step, wishes);
            stepCount = Load32(kFirstSteps);
        }
        else if (kind == 1)
        {
            Call(ctx, base, game_search_make_second_wishes, search, step, wishes);
            stepCount = Load32(kSecondSteps);
        }
        else
        {
            Call(ctx, base, game_search_make_third_wishes, search, step, wishes);
            stepCount = Load32(kSearchThirdSteps);
        }
        // Make a question out of the wishes
        Call(ctx, base, game_search_fill_query, search, wishes, wishes + 88);
        const uint32_t nextStep = Load32(search + 12) + 1;
        Store32(search + 12, nextStep);
        // All steps of this kind were done: the next round is of the next kind
        if (int32_t(nextStep) > int32_t(stepCount))
        {
            Store32(search + 12, 0);
            Store32(search + 8, Load32(search + 8) + 1);
        }
    }
    // Send it. If that doesn't work, try once more later
    if (!True(Call(ctx, base, session_search_start, Round() + 320)))
        return Call(ctx, base, game_search_note_failure, search);
    // Note when it began and of which kind it is (+72). From now on answers are awaited
    time = Now(ctx, base);
    Store32(Round() + 52, time);
    Store32(Round() + 72, Load32(Round() + 232));
    Store8(search, Load8(search) | kIsAwaited);
    return time;
})

// The search service gave an error: counts it and notes the time, so that it is tried once more after a while.
//   In:  r3 search: the state of the search
// (name unconfirmed)
H3_REPLACE_INT(8243FA38, game_search_note_failure, {
    const uint32_t search = ctx.r3.u32;
    GuestFrame frame(ctx, base, 16);
    const uint32_t round = Load32(search + 4);
    const uint32_t isHeld = Load8(kClockIsHeld);
    // +20 counts the failures of the whole search, +60 of a round those of this round. Bit 3 tells the next step about it
    Store32(search + 20, Load32(search + 20) + 1);
    const uint32_t roundOffset = round * 824;
    const uint32_t roundEntry = roundOffset + search;
    Store32(roundEntry + 60, Load32(roundEntry + 60) + 1);
    // The time stands still
    if (isHeld != 0)
    {
        const uint32_t heldTime = Load32(kHeldTime);
        Store32(Load32(search + 4) * 824 + search + 68, heldTime);
        Store8(search, uint32_t(Load8(search)) | 8);
        return heldTime;
    }
    const uint32_t time = Call(ctx, base, system_milliseconds);
    Store32(Load32(search + 4) * 824 + search + 68, time);
    Store8(search, uint32_t(Load8(search)) | 8);
    return time;
})

// Works out what the first kind of round searches: players of nearly the same skill, on fast connections, wider with each step.
//   In:  r3 search: the state of the search {.., +13232 a description of the group that searches (196 bytes): +0 the playlist, +4 how many
//           players, .., +140 their average skill, +144 and +148 the highest and the lowest one, +152 the average of a second kind of skill
//           (a fraction), +156 their average level, .., +172 the worst router (NAT: 1 open, 2 moderate, 3 strict), +176 and +180 two
//           numbers whose meaning isn't known, +184 the language, .., +192 marks; +13428 what matters most to the players: 0 nothing, 1
//           the skill, 2 the connection, 3 the language; +13432 (byte) the playlist is a ranked one}
//        r4 step: the wishes get wider from step to step, so that a match is found at last even if nobody fits well
//        r5 wishes: filled in here {the kind of round, +4 the step, +8 the playlist, +12 and +16 from which skill to which, +20 how many
//           places are needed, .., +28 the router, +32 and +36 the average skill, +40 and +44 the second kind of skill, +48 and +52 the
//           level, .., +64 the language, +68 how slow the connection may be, in milliseconds, .., +76 what matters most, +80 bits: what
//           doesn't matter any more}
// (name unconfirmed)
H3_REPLACE_INT(8243FAC0, game_search_make_first_wishes, {
    const uint32_t wishes = ctx.r5.u32, step = ctx.r4.u32, search = ctx.r3.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 96);
    const uint32_t stepsLeft = Load32(kFirstSteps) - step;
    Store32(wishes, 0);
    Store32(wishes + 4, step);
    Store32(wishes + 76, Load32(search + 13428));
    Store16(wishes + 8, Load16(search + 13232));
    Store32(wishes + 20, Load32(search + 13236));
    Store8(wishes + 24, (uint32_t(Load8(search + 13424)) >> 2) & 1);
    const uint32_t worstNat = Load32(search + 13404);
    // The number for the service is the other way round: 3 open, 2 moderate, 1 strict
    Store32(wishes + 28, worstNat == 1 ? 3 : worstNat == 2 ? 2 : 1);

    // The skill
    const uint32_t skill = search + 0x33B0, skillFrom = Load32(kSkillFrom), skillTo = Load32(kSearchFirstSkillTo);
    const uint32_t skillDistance = DistanceInStep(skillFrom, skillTo, step, Load32(kFirstSteps));
    uint32_t answer = Call(ctx, base, skill_range_get_with_room, skill, skillDistance, wishes + 12, wishes + 16);
    if (stepsLeft == 0)
    {
        // In the last step it is worked out for the widest distance as well, but nobody uses that
        Store32(frame.Address(0), 0);
        Store32(frame.Address(8), 0);
        answer = Call(ctx, base, skill_range_get_with_room, skill, Load32(kSearchFirstSkillTo), frame.Address(0), frame.Address(8));
    }

    // The average skill (1 to 50), and the second kind of skill
    const uint32_t averageFrom = Load32(kRankFrom), averageTo = Load32(kRankAtEnd);
    WishNear(wishes + 32, search + 13372, DistanceInStep(averageFrom, averageTo, step, Load32(kFirstSteps)), 1, 50);
    WishNearFraction(wishes + 40, search + 13384, kSearchSkillFrom, kSearchSkillTo, step, Load32(kFirstSteps));

    // In ranked playlists one of the two unknown numbers (value 36) never matters
    if (Load8(search + 13432) != 0)
        GiveUp(wishes, kAnyFirstNumber);
    // These wishes are the same in each step: the two unknown numbers, the language and the connection
    Store32(wishes + 56, Load32(search + 13408));
    Store32(wishes + 60, Load32(search + 13412));
    Store32(wishes + 64, Load32(search + 13416));
    Store32(wishes + 68, Load32(kSearchFirstSlowest));
    // Is somebody in the group who leaves too many matches? They shall meet others who do so
    Store8(wishes + 72, uint32_t(Load8(search + 13424)) & 1);

    // The level (0 to 13): any one is good in the last step
    if (stepsLeft == 0)
        GiveUp(wishes, kAnyLevel);
    else
        WishNear(wishes + 48, search + 13388, DistanceInStep(Load32(kSearchLevelFrom), 13, step, Load32(kFirstSteps) - 1), 0, 13);
    return answer;
})

// Works out what the second kind of round searches: skills as in the last step of the first kind, slower connections, and more and more of
// the other wishes are given up.
//   In:  r3 search: the state of the search (see game_search_make_first_wishes)
//        r4 step
//        r5 wishes: filled in here
//   Out: r3 = a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(8243FE50, game_search_make_second_wishes, {
    const uint32_t search = ctx.r3.u32, wishes = ctx.r5.u32;
    const int32_t step = ctx.r4.s32;
    constexpr uint32_t kSecondRound = 1;                      // counted from 0
    constexpr uint32_t kConnection = 2, kLanguage = 3;  // what can matter most to the players
    GuestFrame frame(ctx, base, 48);
    const bool isLastStep = Load32(kSecondSteps) == uint32_t(step);
    const uint32_t last = Call(ctx, base, game_search_make_first_wishes, search, Load32(kFirstSteps), wishes);
    const auto MattersMost = [&](uint32_t what) { return Load32(search + 13428) == what; };
    Store32(wishes, kSecondRound);
    Store32(wishes + 4, step);
    Store32(wishes + 76, Load32(search + 13428));
    if (!MattersMost(kConnection))
        Store32(wishes + 68, Load32(kSearchSecondSlowest));
    if (Load8(search + 13432) == 0)
    {
        // In playlists that aren't ranked, all this is given up at once; the language only if it doesn't matter most
        if (step < 0 && !isLastStep)
            return last;
        GiveUp(wishes, kAnySecondNumber);
        GiveUp(wishes, kAnyFirstNumber);
        GiveUp(wishes, kAlsoLeavers);
        if (!MattersMost(kLanguage))
            GiveUp(wishes, kAnyLanguage);
        return last;
    }
    // In a ranked one it goes step by step
    if (step >= 0 || isLastStep)
        GiveUp(wishes, kAnySecondNumber);
    if (!MattersMost(kLanguage) && (step >= 1 || isLastStep))
        GiveUp(wishes, kAnyLanguage);
    if (step >= 3 || isLastStep)
        GiveUp(wishes, kAlsoLeavers);
    return last;
})

// Works out what the third kind of round searches: as the second, but with a much wider range of skill, and with slow connections.
//   In:  r3 search: the state of the search (see game_search_make_first_wishes)
//        r4 step: the wishes get wider from step to step, so that a match is found at last even if nobody fits well
//        r5 wishes: filled in here
//   Out: r3 = a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(8243FF88, game_search_make_third_wishes, {
    const uint32_t wishes = ctx.r5.u32, step = ctx.r4.u32, search = ctx.r3.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 80);
    const uint32_t stepsLeft = Load32(kSearchThirdSteps) - step;
    // Begin with what the second kind has given up at its end
    uint32_t answer = Call(ctx, base, game_search_make_second_wishes, search, Load32(kSecondSteps), wishes);
    Store32(wishes + 4, step);
    Store32(wishes, 2);
    Store32(wishes + 76, Load32(search + 13428));
    // The skill, unless it matters most to the players: at the end all skills that the playlist allows
    if (Load32(search + 13428) != 1)
    {
        const uint32_t widestSkill = Call(ctx, base, playlist_get_skill_distance, Load32(search + 13380));
        const uint32_t distance = DistanceInStep(Load32(kSearchFirstSkillTo), widestSkill, step, Load32(kSearchThirdSteps));
        answer = Call(ctx, base, skill_range_get_with_room, search + 0x33B0, distance, wishes + 12, wishes + 16);
    }
    // The connection, in the same way: at the end any one is good
    if (Load32(search + 13428) != 2)
    {
        // (a wish that is given up isn't sent)
        if (stepsLeft == 0)
            GiveUp(wishes, kAnyConnection);
        else
            Store32(wishes + 68, DistanceInStep(Load32(kSearchSecondSlowest), Load32(kSearchLastSlowest), step, Load32(kSearchThirdSteps) - 1));
    }
    if (stepsLeft == 0)
    {
        // The last step: neither the second kind of skill nor the average skill matters any more
        GiveUp(wishes, kAnySecondSkill);
        GiveUp(wishes, kAnyRank);
        return answer;
    }
    WishNearFraction(wishes + 40, search + 13384, kSearchSkillTo, kSearchSkillWidest, step, Load32(kSearchThirdSteps) - 1);
    WishNear(wishes + 32, search + 13372, DistanceInStep(Load32(kRankAtEnd), Load32(kRankAtLast), step, Load32(kSearchThirdSteps) - 1), 1, 50);
    return answer;
})

// Makes the question for the search service from the wishes of a round.
//   In:  r3 search: the state of the search
//        r4 wishes: the wishes of the round (see game_search_make_first_wishes)
//        r5 query: filled in here {+4 which user asks, +8 how many values, +16 the values, 24 bytes each {its number, +8 (byte) what kind
//           of number, +16 the number}, .., +496 how many settings, +500 the settings, 8 bytes each {which, +4 the number}}
//   Out: r3 = the user who asks, or -1 if nobody here has an account of their own
// (name unconfirmed)
H3_REPLACE_INT(82440288, game_search_fill_query, {
    const uint32_t search = ctx.r3.u32, wishes = ctx.r4.u32, query = ctx.r5.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 48);
    // What the service can search for, by its number
    enum Value : uint32_t
    {
        kPlaylist = 28,
        kLeavesTooMany = 34,
        kLanguage = 35,
        kOfConnection1 = 36,   // two numbers of the host's connection. What they say isn't known
        kOfConnection2 = 37,
        kBigParty = 38,
        kPlacesForOne = 39,    // and so on up to eight: a mark that there is room for so many
        kPlacesForMore = 47,
        kOpenness = 48,        // how freely the routers of the group let others in: 3 open, 2 moderate, 1 strict
        kLowestAverage = 50,
        kHighestAverage = 51,
        kLowestLevel = 52,
        kHighestLevel = 53,
        kLowestSecondSkill = 54,
        kHighestSecondSkill = 55,
        kLowestSkill = 56,
        kHighestSkill = 57
    };
    // What this round doesn't ask for any more (+80 of the wishes)
    enum : uint32_t { kNoAverage = 1, kNoSecondSkill = 2, kNoLevel = 4, kNoConnection1 = 8, kNoConnection2 = 16, kNoLanguage = 32, kNoLeavers = 128 };
    const uint32_t playlist = Load16(wishes + 8);
    // Which user of this console asks? If nobody has an account of their own, the first one
    const uint32_t askingUser = Call(ctx, base, user_find_with_own_account);
    Store32(query + 4, askingUser == kNone ? 0 : askingUser);

    // Two settings come first: 1 is 4 for ranked playlists and 3 for all others, 0 comes from a number of the playlist (+68)
    const auto AddSetting = [&](uint32_t which, uint32_t value)
    {
        const uint32_t count = Load32(query + 496), entry = query + 500 + count * 8;
        Store32(entry, which);
        Store32(entry + 4, value);
        Store32(query + 496, count + 1);
    };
    Store32(query + 496, 0);
    Store32(query, 0);
    AddSetting(1, Load32(search + 13440));
    AddSetting(0, Load32(search + 13436));

    // Then the values. A table says for each of them what kind of number it is (1 a whole one, 5 a fraction)
    const auto AddEntry = [&](uint32_t which)
    {
        const uint32_t count = Load32(query + 8), entry = query + 16 + count * 24;
        Store32(entry, which);
        Store8(entry + 8, Load32(kPropertyKinds + which * 4));
        Store32(query + 8, count + 1);
        return entry + 16;
    };
    const auto Add = [&](uint32_t which, uint32_t value) { Store32(AddEntry(which), value); };
    const auto AddFrom = [&](uint32_t which, uint32_t from)
    {
        const uint32_t to = AddEntry(which);
        Store32(to, Load32(from));
    };
    const auto AddMark = [&](uint32_t which, uint32_t from)
    {
        const uint32_t to = AddEntry(which);
        Store32(to, Load8(from) != 0 ? 1 : 0);
    };
    const auto Asks = [&](uint32_t without) { return (Load16(wishes + 80) & without) == 0; };
    Store32(query + 8, 0);
    Add(kPlaylist, playlist);
    AddFrom(kLowestSkill, wishes + 12);
    AddFrom(kHighestSkill, wishes + 16);
    AddMark(kBigParty, wishes + 24);
    AddFrom(kOpenness, wishes + 28);
    const uint32_t groupSize = Load32(wishes + 20);
    Add(int32_t(groupSize) > 8 ? uint32_t(kPlacesForMore) : kPlacesForOne - 1 + groupSize, 1);

    // Each of the others is only asked for if it still matters
    if (Asks(kNoLeavers))
        AddMark(kLeavesTooMany, wishes + 72);
    if (Asks(kNoLanguage))
        AddFrom(kLanguage, wishes + 64);
    if (Asks(kNoConnection1))
        AddFrom(kOfConnection1, wishes + 56);
    if (Asks(kNoConnection2))
        AddFrom(kOfConnection2, wishes + 60);
    if (Asks(kNoAverage))
    {
        AddFrom(kLowestAverage, wishes + 32);
        AddFrom(kHighestAverage, wishes + 36);
    }
    if (Asks(kNoLevel))
    {
        AddFrom(kLowestLevel, wishes + 48);
        AddFrom(kHighestLevel, wishes + 52);
    }
    if (!Asks(kNoSecondSkill))
        return askingUser;
    // The second kind of skill is a fraction
    const uint32_t lowest = AddEntry(kLowestSecondSkill);
    StoreFloat(lowest, Real(wishes + 40));
    const uint32_t highest = AddEntry(kHighestSecondSkill);
    StoreFloat(highest, Real(wishes + 44));
    return askingUser;
})

// Empties an entry for a player in a group.
//   In:  r3 entry
H3_REPLACE_INT(82440990, party_entry_clear, {
    const uint32_t entry = ctx.r3.u32;
    Store32(entry + 4, kNone);
    Store32(entry + 8, kNone);
    return ctx.r3.u32;
})

// Adds a player to a list of players that is sorted by skill (the best one first), and the player's skill to the sum of the list.
//   In:  r3 team: the list {.., +4 how many players, +8 the sum of their skills, +12 the players, 12 bytes each}
//        r4 player {which console, +4 the skill, +8 the player's handle}
// (name unconfirmed)
H3_REPLACE_INT(824409A0, team_add_player, {
    const uint32_t team = ctx.r3.u32, player = ctx.r4.u32;
    const uint32_t players = team + 12, skill = Load32(player + 4);
    // All that are weaker than the new one move back by one place
    uint32_t place = Load32(team + 4);
    for (; int32_t(place) > 0; --place)
    {
        const uint32_t before = players + (place - 1) * 12;
        if (int32_t(Load32(before + 4)) >= int32_t(skill))
            break;
        Copy(before + 12, before, 12);
    }
    Copy(players + place * 12, player, 12);
    // One player more, and a larger sum
    Store32(team + 4, Load32(team + 4) + 1);
    Store32(team + 8, Load32(team + 8) + skill);
    return team;
})

// Empties a team: it has room for 16 groups of players that belong together, and for 16 players.
//   In:  r3 team {how many groups, +4 the groups, 204 bytes each {its number, +4 how many players, +8 the sum of their skills, +12 the players}, ..,
//           +3268 all players of the team in one list, built like a group}
//   Out: r3 = the team
// (name unconfirmed)
H3_REPLACE_INT(82440A48, team_clear, {
    const uint32_t team = ctx.r3.u32;
    GuestFrame frame(ctx, base, 48);
    constexpr uint32_t kPartyEntryClear = 0x82440990, kPlaces = 16, kGroupBytes = 204, kPlayerBytes = 12, kAll = 3268;
    // The groups, with room for 16 players each
    for (uint32_t i = 0; i < kPlaces; ++i)
    {
        const uint32_t group = team + 4 + i * kGroupBytes;
        Call(ctx, base, array_construct, group + 12, uint32_t(kPlayerBytes), uint32_t(kPlaces), kPartyEntryClear);
        Store32(group, kNone);
        Store32(group + 4, 0);
        Store32(group + 8, 0);
    }
    // The list of all players
    for (uint32_t i = 0; i < kPlaces; ++i)
    {
        const uint32_t player = team + kAll + 12 + i * kPlayerBytes;
        Store32(player + 4, kNone);
        Store32(player + 8, kNone);
    }
    // No players, no groups
    Store32(team, 0);
    Store32(team + kAll, 0);
    Store32(team + kAll + 4, 0);
    Store32(team + kAll + 8, 0);
    return team;
})

// Adds a group of players to a team.
//   In:  r3 team: +0 how many groups, 204 bytes each from +4 on, +3268 the list of all its players
//        r4 party: +4 how many players, 12 bytes each from +12 on
//   Out: r3 = a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(82440AF0, team_add_party, {
    const uint32_t team = ctx.r3.u32, party = ctx.r4.u32;
    GuestFrame frame(ctx, base, 48);
    // Behind the groups that are there already
    const uint32_t copied = Call(ctx, base, memory_copy, Load32(team) * 204 + team + 4, party, 204u);
    Store32(team, Load32(team) + 1);
    if (int32_t(Load32(party + 4)) <= 0)
        return copied;
    // One player after the other
    for (uint32_t playerIndex = 0; int32_t(playerIndex) < int32_t(Load32(party + 4)); ++playerIndex)
    {
        const uint32_t player = party + 12 + playerIndex * 12;
        Call(ctx, base, team_add_player, team + 3268, player);
    }
    return ctx.r3.u32;
})

// Takes a party out of a team.
//   In:  r3 team: {how many parties, +4 the parties, 204 bytes each, .., +3272 how many players, +3276 the sum of their skill, +3280 the players}
//        r4 party: {its number, +4 how many players, .., +12 the players: {.., +4 the skill, +8 who it is}}
// (name unconfirmed)
H3_REPLACE_INT(82440B68, team_remove_party, {
    constexpr uint32_t kPartySize = 204, kPlayerSize = 12;
    const uint32_t party = ctx.r4.u32, team = ctx.r3.u32;
    GuestFrame frame(ctx, base, 48);
    // Where is it?
    const uint32_t number = Load32(party);
    uint32_t place = 0;
    while (Load32(team + 4 + place * kPartySize) != number)
        ++place;
    // The parties behind it move up by one
    uint32_t answer = team;
    Store32(team, Load32(team) - 1);
    for (; int32_t(place) < int32_t(Load32(team)); ++place)
    {
        const uint32_t to = team + 4 + place * kPartySize;
        answer = Call(ctx, base, memory_copy, to, to + kPartySize, kPartySize);
    }
    // The same with each of its players. Those of the team: +3272 how many, +3276 the sum of their skill, 12 bytes each from +3280 on
    for (uint32_t index = 0; int32_t(index) < int32_t(Load32(party + 4)); ++index)
    {
        const uint32_t player = party + 12 + index * kPlayerSize, handle = Load32(player + 8);
        uint32_t slot = 0;
        while (Load32(team + 3280 + slot * kPlayerSize + 8) != handle)
            ++slot;
        Store32(team + 3272, Load32(team + 3272) - 1);
        for (; int32_t(slot) < int32_t(Load32(team + 3272)); ++slot)
        {
            const uint32_t to = team + 3280 + slot * kPlayerSize, from = to + kPlayerSize;
            const uint32_t skill = Load32(from + 4), handleBehind = Load32(from + 8);
            Store32(to, Load32(from));
            Store32(to + 4, skill);
            Store32(to + 8, handleBehind);
            // (only a leftover: nobody uses what this function answers)
            answer = skill;
        }
        // Take the player's skill out of the sum of the team
        Store32(team + 3276, Load32(team + 3276) - Load32(player + 4));
    }
    return answer;
})

// Takes the largest group out of a team; of two of the same size the one with more skill.
//   In:  r3 team: +0 how many groups, 204 bytes each from +4 on
//        r4 party: the group goes here
// (name unconfirmed)
H3_REPLACE_INT(82440CB0, team_take_strongest_party, {
    const uint32_t team = ctx.r3.u32, party = ctx.r4.u32;
    GuestFrame frame(ctx, base, 32);
    constexpr uint32_t kGroupBytes = 204;
    // {.., +4 how many players, +8 the sum of their skills, ..}
    uint32_t best = team + 4;
    for (uint32_t i = 1; int32_t(i) < int32_t(Load32(team)); ++i)
    {
        const uint32_t group = team + 4 + i * kGroupBytes, players = Load32(group + 4), mostPlayers = Load32(best + 4);
        const bool hasMoreSkill = int32_t(Load32(group + 8)) > int32_t(Load32(best + 8));
        if (int32_t(players) > int32_t(mostPlayers) || (players == mostPlayers && hasMoreSkill))
            best = group;
    }
    // Copy it out before it goes away from the team
    Call(ctx, base, memory_copy, party, best, kGroupBytes);
    return Call(ctx, base, team_remove_party, team, party);
})

// Tells how much the skill of two teams is apart at most.
//   In:  r3 teams: +0 how many, 3472 bytes each from +4 on, the sum of their skills at +3276
// (name unconfirmed)
H3_REPLACE_INT(82440D50, teams_get_largest_skill_difference, {
    const uint32_t teams = ctx.r3.u32;
    return LargestDifference(teams, 3280);
})

// Tells how many players more one team has than another at most.
//   In:  r3 teams: +0 how many, 3472 bytes each from +4 on, their number of players at +3272
// (name unconfirmed)
H3_REPLACE_INT(82440DD8, teams_get_largest_size_difference, {
    const uint32_t teams = ctx.r3.u32;
    return LargestDifference(teams, 3276);
})

// Tells whether all teams have a size that the rules allow.
//   In:  r3 teams: +0 how many, 3472 bytes each from +4 on, their number of players at +3272
//        r4 smallest: how many players a team must have
//        r5 largest: how many it may have
//        r6 mostDifference: how many players more one team may have
//        r7 mustBeEven: 1 if that matters
//   Out: r3 = 1 if they are
// (name unconfirmed)
H3_REPLACE_INT(824416A0, teams_are_allowed, {
    const uint32_t teams = ctx.r3.u32, smallest = ctx.r4.u32, largest = ctx.r5.u32, mostDifference = ctx.r6.u32, mustBeEven = ctx.r7.u32;
    GuestFrame frame(ctx, base, 32);
    // The size of the smallest and of the largest team
    const auto Size = [&](uint32_t team) { return int32_t(Load32(teams + 3276 + team * 3472)); };
    int32_t fewest = Size(0), most = fewest;
    for (uint32_t i = 1; int32_t(i) < int32_t(Load32(teams)); ++i)
    {
        fewest = Size(i) < fewest ? Size(i) : fewest;
        most = Size(i) > most ? Size(i) : most;
    }
    if (fewest < int32_t(smallest) || most > int32_t(largest))
        return 0;
    // With even teams the difference must not be too big
    return !True(mustBeEven) || int32_t(Call(ctx, base, teams_get_largest_size_difference, teams)) <= int32_t(mostDifference) ? 1 : 0;
})

// Gives all groups of players that have no team yet to the teams: always the largest one to the team that has the fewest players.
//   In:  r3 division: +4 the teams, 3472 bytes each
//        r5 waiting: the groups without a team
// (name unconfirmed)
H3_REPLACE_INT(824417A8, teams_fill_from_waiting, {
    const uint32_t division = ctx.r3.u32, waiting = ctx.r5.u32;
    GuestFrame frame(ctx, base, 3776);
    constexpr uint32_t kTeamBytes = 3472, kPartyBytes = 204, kMostParties = 16;
    // A team {how many groups, +4 the groups, .., +3272 how many players, +3276 their skill}, and a group {its number, +4 how many players, +8
    // their skill, +12 16 players, 12 bytes each}
    const uint32_t party = frame.Address(0), team = frame.Address(208);
    const auto Team = [&](uint32_t index) { return division + 8 + index * kTeamBytes; };
    const auto Size = [&](uint32_t index) { return int32_t(Load32(Team(index) + 3272)); };
    const auto Skill = [&](uint32_t index) { return int32_t(Load32(Team(index) + 3276)); };
    uint32_t last = division;
    while (int32_t(Load32(waiting)) > 0)
    {
        // Take the largest group of those that wait
        for (uint32_t i = 0; i < 16; ++i)
            FillWords(party + 16 + i * 12, kNone, 2);
        Store32(party + 4, 0);
        Store32(party + 8, 0);
        Store32(party, kNone);
        Call(ctx, base, team_take_strongest_party, waiting, party);
        // The team with the fewest players; if two have the same number, the one with less skill
        const uint32_t teamCount = Load32(division + 4);
        uint32_t smallest = 0;
        for (uint32_t i = 1; int32_t(i) < int32_t(teamCount); ++i)
            if (Size(i) < Size(smallest) || (Size(i) == Size(smallest) && Skill(i) < Skill(smallest)))
                smallest = i;
        // Which numbers do the groups have already? The original looks at a copy of each team
        uint32_t usedNumbers = 0;
        for (uint32_t i = 0; int32_t(i) < int32_t(teamCount); ++i)
        {
            Call(ctx, base, memory_copy, team, Team(i), kTeamBytes);
            for (uint32_t j = 0; int32_t(j) < int32_t(Load32(team)); ++j)
                usedNumbers |= ShiftBit(Load32(team + 4 + j * kPartyBytes));
        }
        // The group gets the first number that is free, and goes into the team
        uint32_t number = 0;
        while (number < kMostParties && (ShiftBit(number) & usedNumbers) != 0)
            ++number;
        Store32(party, number < kMostParties ? number : kNone);
        last = Call(ctx, base, team_add_party, Team(smallest), party);
    }
    return last;
})

// Finds a group of players that could be split, so that the teams get even: the largest one in the largest team.
//   In:  r3 division: +4 the teams, 3472 bytes each
//        r4 mode: 0 only groups whose players come from several consoles, otherwise every one with more than one player
//        r5 teamAt: the team goes here
//        r6 groupAt: the group goes here
//   Out: r3 = 1 if there is one
// (name unconfirmed)
H3_REPLACE_INT(82441930, teams_find_party_to_split, {
    const uint32_t division = ctx.r3.u32, mode = ctx.r4.u32, teamAt = ctx.r5.u32, groupAt = ctx.r6.u32;
    GuestFrame frame(ctx, base, 3824);
    constexpr uint32_t kTeamBytes = 3472, kPartyBytes = 204;
    // The original looks at copies: of a team {how many groups, +4 the groups, .., +3272 how many players}, and of a group {.., +4 how many
    // players, .., +12 the players, 12 bytes each, which begin with the console}
    const uint32_t party = frame.Address(0), team = frame.Address(208);
    const auto CanBeSplit = [&](int32_t size)
    {
        // A single player can't be split
        if (size <= 1)
            return false;
        if (mode != 0)
            return true;
        // Does one play at another console than the first one?
        uint32_t firstConsole = kNone;
        for (int32_t i = 0; i < size; ++i)
        {
            const uint32_t console = Load32(party + 12 + uint32_t(i) * 12);
            if (firstConsole == kNone)
                firstConsole = console;
            else if (console != firstConsole)
                return true;
        }
        return false;
    };

    uint32_t bestTeam = kNone, bestParty = kNone;
    int32_t bestTeamSize = 0, bestSize = 0;
    const uint32_t teamCount = Load32(division + 4);
    for (uint32_t i = 0; int32_t(i) < int32_t(teamCount); ++i)
    {
        Call(ctx, base, memory_copy, team, division + 8 + i * kTeamBytes, kTeamBytes);
        const uint32_t partyCount = Load32(team);
        for (uint32_t j = 0; int32_t(j) < int32_t(partyCount); ++j)
        {
            Call(ctx, base, memory_copy, party, team + 4 + j * kPartyBytes, kPartyBytes);
            const int32_t size = int32_t(Load32(party + 4)), teamSize = int32_t(Load32(team + 3272));
            if (!CanBeSplit(size))
                continue;
            // A larger team counts first, and in teams of the same size the larger group
            if (teamSize <= bestTeamSize && (teamSize != bestTeamSize || size <= bestSize))
                continue;
            bestTeam = i;
            bestParty = j;
            bestTeamSize = teamSize;
            bestSize = size;
        }
    }
    if (bestTeam == kNone || bestParty == kNone)
        return 0;
    Store32(teamAt, bestTeam);
    Store32(groupAt, bestParty);
    return 1;
})

// Makes the entry for a connection over the network, still without one.
//   In:  r3 kind: 0 for single packets (UDP), 1 for single packets in the console's own form (VDP), 2 for a stream (TCP)
//   Out: r3 = the entry (+0 the system's number, -1 so far, +4 the kind, +8 flags), or 0
// (name unconfirmed)
H3_REPLACE_INT(82441E18, socket_make, {
    const uint32_t kind = ctx.r3.u32;
    GuestFrame frame(ctx, base, 16);
    if (Load8(kNetworkCanBeUsed) == 0 || Load8(kNetworkHasBegun) == 0)
        return 0;
    const uint32_t library = Call(ctx, base, library_global_get);
    const uint32_t entry = Call(ctx, base, RtlAllocateHeap, library, 0u, 12u);
    // No memory is left
    if (entry == 0)
        return 0;
    Store32(entry + 4, kind);
    Store32(entry, kNone);
    Store32(entry + 8, 0);
    return entry;
})

// Tells the system that a connection must never let the game wait.
//   In:  r3 entry: the entry of the connection {the system's number, +4 the kind, +8 bits: 1 it is connected, 0x10 calls still wait}
//   Out: r3 = 1 if it worked or was so already
// (name unconfirmed)
H3_REPLACE_INT(82441EA8, socket_make_non_blocking, {
    const uint32_t entry = ctx.r3.u32;
    GuestFrame frame(ctx, base, 32);
    // Without a network there is nothing to do, and that counts as success
    const uint32_t isReady = Load8(kNetworkCanBeUsed);
    const uint32_t mayWork = isReady == 0 || Load8(kNetworkHasBegun) == 0 ? 0u : 1u;
    if (!True(mayWork))
        return 1;
    const uint32_t handle = Load32(entry);
    // No connection
    if (handle == kNone)
        return 0;
    if (((Load32(entry + 8) >> 4) & 1) == 0)
        return 1;
    // 0x8004667E (FIONBIO) with the number 1: from now on the system comes back at once instead of waiting
    Store32(frame.Address(0), 1);
    const uint32_t error = Call(ctx, base, network_ioctlsocket, handle, 0x8004667E, frame.Address(0));
    if (error == 0)
    {
        Store32(entry + 8, Load32(entry + 8) & 0xFFFFFFEF);
        return 1;
    }
    Call(ctx, base, network_get_last_error);
    return 0;
})

// Closes a connection over the network.
//   In:  r3 entry: the entry of the connection
//   Out: r3 = 0, or a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(82441F68, socket_close, {
    const uint32_t entry = ctx.r3.u32;
    GuestFrame frame(ctx, base, 16);
    const uint32_t handle = Load32(entry);
    uint32_t answer = handle;
    if (handle != kNone)
    {
        // It is joined: says goodbye first
        // (the 2 means: in both directions)
        if ((Load32(entry + 8) & 1) != 0)
        {
            const uint32_t error = Call(ctx, base, network_shutdown, handle, 2u);
            if (error != 0)
                Call(ctx, base, network_get_last_error);
        }
        const uint32_t error2 = Call(ctx, base, network_closesocket, Load32(entry));
        answer = error2;
        if (error2 != 0)
            answer = Call(ctx, base, network_get_last_error);
    }
    // The entry stays, but without a connection
    Store32(entry, kNone);
    Store32(entry + 8, 0);
    return answer;
})

// Takes what has come over a connection.
//   In:  r3 entry: the entry of the connection
//        r4 bytes: goes here
//        r5 room: how many bytes there may be
//   Out: r3 = how many bytes, 0 if it is closed, -2 if nothing is there yet, -3 on an error
// (name unconfirmed)
H3_REPLACE_INT(82441FE8, socket_receive, {
    const uint32_t entry = ctx.r3.u32, bytes = ctx.r4.u32, room = ctx.r5.u32;
    GuestFrame frame(ctx, base, 16);
    const uint32_t isReady = Load8(kNetworkCanBeUsed);
    if (isReady == 0 || Load8(kNetworkHasBegun) == 0)
        return 0;
    if ((Load32(entry + 8) & 1) == 0)
        return 0;
    const uint32_t received = Call(ctx, base, network_recv, Load32(entry), bytes, Signed16(room), 0u);
    // Error 10035 (WSAEWOULDBLOCK) only means that nothing is there yet: 1 - 3 = -2
    if (int16_t(received) == -1)
    {
        const uint32_t lastError = Call(ctx, base, network_get_last_error);
        return ((lastError - 10035) == 0 ? 1u : 0u) - 3;
    }
    if (int16_t(received) != 0)
        return Signed16(received);
    // 0 bytes: the other side has closed it, so it isn't connected any more
    Store32(entry + 8, Load32(entry + 8) & 0xFFFFFFDA);
    return Signed16(received);
})

// Sends bytes to an address.
//   In:  r3 entry: the entry of the connection
//        r4 bytes
//        r5 size: how many
//        r6 address: to whom
//   Out: r3 = how many were sent, -2 if there is no room, -1 if nobody can be reached, -3 on an error
// (name unconfirmed)
H3_REPLACE_INT(824420B8, socket_send_to, {
    const uint32_t entry = ctx.r3.u32, bytes = ctx.r4.u32, size = ctx.r5.u32, address = ctx.r6.u32;
    GuestFrame frame(ctx, base, 80);
    if (Load8(kNetworkCanBeUsed) == 0 || Load8(kNetworkHasBegun) == 0)
        return 0xFFFFFFFD;
    // The system has its own form for addresses
    const uint32_t isTranslated = Call(ctx, base, address_to_system, address, frame.Address(0), frame.Address(16));
    if (!True(isTranslated))
        return 0xFFFFFFFD;
    const uint32_t sent = Call(ctx, base, network_sendto, Load32(entry), bytes, Signed16(size), 0u, frame.Address(16),
        Load32(frame.Address(0)));
    if (int16_t(sent) != -1)
        return Signed16(sent);
    const uint32_t lastError = Call(ctx, base, network_get_last_error);
    // 10035 (WSAEWOULDBLOCK): it would have to wait. 10065 (WSAEHOSTUNREACH): there is no way to that address
    if (lastError == 0x2733)
        return 0xFFFFFFFE;
    if (lastError == 0x2751)
        return kNone;
    return 0xFFFFFFFD;
})

// Tells whether something can be sent over a connection now.
//   In:  r3 entry: the entry of the connection
//   Out: r3 = 1 if so
// (name unconfirmed)
H3_REPLACE_INT(82442190, socket_can_send, {
    const uint32_t entry = ctx.r3.u32;
    GuestFrame frame(ctx, base, 304);
    if (Load8(kNetworkCanBeUsed) == 0 || Load8(kNetworkHasBegun) == 0)
        return 0;
    const uint32_t handle = Load32(entry);
    if (handle == kNone)
        return 0;
    // A list with only this connection (+16 how many, +20 which), and no time to wait (0 seconds, 0 microseconds)
    Store32(frame.Address(20), handle);
    Store32(frame.Address(0), 0);
    Store32(frame.Address(4), 0);
    Store32(frame.Address(16), 1);
    const uint32_t readyCount = Call(ctx, base, NetDll_select, 1u, 0u, frame.Address(16), 0u, frame.Address(0));
    // One is ready: is it this one?
    if (readyCount != 1)
        return 0;
    const uint32_t isIn = Call(ctx, base, network_socket_is_in_set, Load32(entry), frame.Address(16));
    if (isIn != 0)
        return 1;
    return 0;
})

// Begins to connect with an address, without waiting for it.
//   In:  r3 entry: the entry of the connection
//        r4 address
//   Out: r3 = 1 if it is on the way
// (name unconfirmed)
H3_REPLACE_INT(82442260, socket_connect, {
    const uint32_t entry = ctx.r3.u32, address = ctx.r4.u32;
    GuestFrame frame(ctx, base, 80);
    if (Load8(kNetworkCanBeUsed) == 0 || Load8(kNetworkHasBegun) == 0)
        return 0;
    const uint32_t systemAddress = frame.Address(16);
    const uint32_t isTranslated = Call(ctx, base, address_to_system, address, frame.Address(0), systemAddress);
    if (!True(isTranslated))
        return 0;
    const uint32_t isOpen = Call(ctx, base, socket_open, entry, address);
    if (!True(isOpen))
        return 0;
    const uint32_t isSet = Call(ctx, base, socket_make_non_blocking, entry);
    if (True(isSet))
    {
        const uint32_t error = Call(ctx, base, network_connect, Load32(entry), frame.Address(16), Load32(frame.Address(0)));
        // It is there at once: bits 0 and 5 say so
        if (error == 0)
        {
            Store32(entry + 8, Load32(entry + 8) | 33);
            return 1;
        }
        const uint32_t lastError = Call(ctx, base, network_get_last_error);
        // It takes a while: that's fine
        if (lastError != 0x2733)
            return 0;
        return 1;
    }
    Call(ctx, base, network_get_last_error);
    return 0;
})

// Asks whether a connection that was begun is there now.
//   In:  r3 entry: the entry of the connection
//        r4 isThereAt: 1 goes here if it is
//   Out: r3 = 1 if there was no error
// (name unconfirmed)
H3_REPLACE_INT(82442360, socket_check_connecting, {
    const uint32_t entry = ctx.r3.u32, isThereAt = ctx.r4.u32;
    GuestFrame frame(ctx, base, 592);
    constexpr uint32_t kMostInList = 64, kIsConnected = 33;
    const uint32_t wait = frame.Address(0), errors = frame.Address(16), writable = frame.Address(288);
    // No time to wait, and two empty lists {how many, +4 the connections}
    Store32(wait, 0);
    Store32(wait + 4, 0);
    Store32(writable, 0);
    Call(ctx, base, memory_fill, writable + 4, 0u, kMostInList * 4);
    Store32(errors, 0);
    Call(ctx, base, memory_fill, errors + 4, 0u, kMostInList * 4);
    Store8(isThereAt, 0);
    if (Load8(kNetworkCanBeUsed) == 0 || Load8(kNetworkHasBegun) == 0)
        return 0;
    const uint32_t handle = Load32(entry);
    if (handle == kNone)
        return 0;
    // Puts the connection on a list, if it isn't there yet
    const auto AddTo = [&](uint32_t list)
    {
        const uint32_t count = Load32(list);
        uint32_t index = 0;
        while (index < count && Load32(list + 4 + index * 4) != handle)
            ++index;
        if (index != count || count >= kMostInList)
            return;
        Store32(list + 4 + index * 4, handle);
        Store32(list, count + 1);
    };
    AddTo(writable);
    AddTo(errors);
    // Ask the system, without waiting
    if (Call(ctx, base, NetDll_select, 0u, 0u, writable, errors, wait) == kNone)
    {
        Call(ctx, base, network_get_last_error);
        return 0;
    }
    if (Call(ctx, base, network_socket_is_in_set, Load32(entry), errors) != 0)
        return 0;
    // When it can be written to, the connection is there
    if (Call(ctx, base, network_socket_is_in_set, Load32(entry), writable) != 0)
    {
        Store8(isThereAt, 1);
        Store32(entry + 8, Load32(entry + 8) | kIsConnected);
    }
    return 1;
})

// Gets a connection of the right kind from the system.
//   In:  r3 entry: the entry of the connection {-1 as long as there is none, +4 the kind (see socket_make), +8 bits}
//        r4 address: whether it is an old or a new kind of address
//   Out: r3 = 1 if there is one
// (name unconfirmed)
H3_REPLACE_INT(82442520, socket_open, {
    const uint32_t entry = ctx.r3.u32, address = ctx.r4.u32;
    GuestFrame frame(ctx, base, 32);
    enum Kind : uint32_t
    {
        kUdp = 0,
        kVdp = 1,  // the console's own way
        kTcp = 2
    };
    constexpr uint32_t kStream = 1, kPackets = 2, kOldAddress = 2, kNewAddress = 23, kCallsWait = 16;  // (see socket_make_non_blocking)
    if (Load32(entry) == kNone)
    {
        const uint32_t kind = Load32(entry + 4), type = kind == kUdp || kind == kVdp ? kPackets : kind == kTcp ? kStream : 0;
        const uint32_t protocol = kind == kUdp ? 17 : kind == kVdp ? 254 : kind == kTcp ? 6 : 0;
        // Addresses of 4 bytes are old ones (IPv4), those of 16 bytes new ones (IPv6)
        const uint32_t addressBytes = SignedShort(address + 18);
        const uint32_t family = addressBytes == 4 ? kOldAddress : addressBytes == 16 ? kNewAddress : kNone;
        const uint32_t handle = Call(ctx, base, network_socket, family, type, protocol);
        Store32(entry, handle);
        if (handle == kNone)
        {
            Call(ctx, base, network_get_last_error);
            return 0;
        }
    }
    Store32(entry + 8, Load32(entry + 8) | kCallsWait);
    return 1;
})

// Translates an address into the form that the system needs.
//   In:  r3 address: +0 the address, +16 the port, +18 how many bytes it has
//        r4 sizeAt: how long the result is goes here
//        r5 systemAddress: filled in here
//   Out: r3 = 1 if it worked
// (name unconfirmed)
H3_REPLACE_INT(824425F8, address_to_system, {
    const uint32_t address = ctx.r3.u32, sizeAt = ctx.r4.u32, systemAddress = ctx.r5.u32;
    const uint32_t addressSize = Load16(address + 18);
    Store32(sizeAt, 0);
    if (int16_t(addressSize) != 4)
    {
        // Neither 4 bytes (IPv4) nor 16 (IPv6): no address
        if (int16_t(addressSize) != 16)
            return 0;
        // IPv6, 28 bytes: {the family 23, +2 the port, .., +8 the address, two bytes at a time}
        Store16(systemAddress, 23);
        const uint32_t part = Load16(address);
        Store32(sizeAt, 28);
        Store16(systemAddress + 8, part);
        Store16(systemAddress + 10, Load16(address + 2));
        Store16(systemAddress + 12, Load16(address + 4));
        Store16(systemAddress + 14, Load16(address + 6));
        Store16(systemAddress + 16, Load16(address + 8));
        Store16(systemAddress + 18, Load16(address + 10));
        Store16(systemAddress + 20, Load16(address + 12));
        Store16(systemAddress + 22, Load16(address + 14));
        Store16(systemAddress + 2, Load16(address + 16));
        return 1;
    }
    // IPv4, 16 bytes: {the family 2, +2 the port, +4 the address}
    Store16(systemAddress, 2);
    const uint32_t address4 = Load32(address);
    Store32(sizeAt, 16);
    Store32(systemAddress + 4, address4);
    Store16(systemAddress + 2, Load16(address + 16));
    return 1;
})
