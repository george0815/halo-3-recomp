// Parts of a match with other consoles: how a console that joins gets everything, how a group gathers players and joins with another one, what the
// server hears about each player, what happens when a packet has arrived or was lost, and who hears whom.
//
// They call other functions of the game or change its memory, in the same order as the original.
// H3Native/README.md explains how to read these functions; names are guesses.

#include "game/game_state_layout.h"
#include "objects/call_helpers.h"
#include "replace.h"
#include "types/simulation_kinds.h"
#include "types/variables_network.h"

#include <cstdint>

H3_GAME_FUNCTION(82080608, system_milliseconds);
H3_GAME_FUNCTION(82090988, session_is_hosted_here);
H3_GAME_FUNCTION(82092A18, remote_join_leaves_old_group);
H3_GAME_FUNCTION(820A7970, players_iterator_next_active);
H3_GAME_FUNCTION(820FC278, user_next_with_player);
H3_GAME_FUNCTION(823A1250, random_number_make_not_zero);
H3_GAME_FUNCTION(823A1600, session_is_host);
H3_GAME_FUNCTION(823B6E28, network_memory_free);
H3_GAME_FUNCTION(823BD7A8, simulation_get_players_in_match);
H3_GAME_FUNCTION(823C02F0, voice_player_speaks);
H3_GAME_FUNCTION(823C6F10, statistics_get_column);
H3_GAME_FUNCTION(823C96C8, session_set_places);
H3_GAME_FUNCTION(823D72C0, simulation_view_fail);
H3_GAME_FUNCTION(823D7510, simulation_view_send_state);
H3_GAME_FUNCTION(823D7938, simulation_view_has_all_things);
H3_GAME_FUNCTION(823D7F60, simulation_view_update_state);
H3_GAME_FUNCTION(823D81F0, simulation_view_give_up);
H3_GAME_FUNCTION(823D8278, simulation_view_begin_sending_state);
H3_GAME_FUNCTION(823D8418, simulation_view_end_sending_state);
H3_GAME_FUNCTION(823D8488, simulation_view_send_saved_state);
H3_GAME_FUNCTION(823D86F8, simulation_view_waits_for_things);
H3_GAME_FUNCTION(823E5458, matchmaking_describe_party_for_gathering);
H3_GAME_FUNCTION(823ED6C8, session_parameter_set_number);
H3_GAME_FUNCTION(82402F68, found_games_mark_bad);
H3_GAME_FUNCTION(82403518, found_games_stop_queries);
H3_GAME_FUNCTION(824167F0, shared_thing_free_if_unused);
H3_GAME_FUNCTION(8241BAC8, thing_set_state);
H3_GAME_FUNCTION(8243CEB8, matchmaking_describe_group);
H3_GAME_FUNCTION(8243ED60, game_search_update);
H3_GAME_FUNCTION(8243EE28, game_search_begin);
H3_GAME_FUNCTION(8243EF80, game_search_get_found_game);
H3_GAME_FUNCTION(8243F090, game_search_get_start_time);
H3_GAME_FUNCTION(8243F0F0, game_search_go_on);
H3_GAME_FUNCTION(8258E090, memory_copy);  // memcpy
H3_GAME_FUNCTION(8258E5C0, memory_fill);  // memset

namespace
{
    using namespace h3::native::objects::call_helpers;
    using namespace h3::native::vars;
    namespace objects = h3::native::objects;
    namespace tls = h3::native::game::tls;  // the list of each thread: where the parts of the game's state are
    using h3::native::Call;
    using h3::native::GuestFrame;
    using objects::Load16;
    using objects::Load32;
    using objects::Load8;
    using objects::ShiftBit;
    using objects::TlsSlot;

    // The time in milliseconds; while a step of the network runs, it stands still
    uint32_t Now(PPCContext& ctx, uint8_t* base)
    {
        return Load8(kClockIsHeld) != 0 ? Load32(kHeldTime) : Call(ctx, base, system_milliseconds);
    }

    // ---- a console that joins ----

    // How far another console is with joining. Both consoles go through these steps one after the other
    enum JoinStep : uint32_t { kGetsReady = 3, kGetsThings = 4, kPlays = 5 };

    // Goes on to the next step, and tells the other console. A step can't be left out; only from the last one it can go back to getting things
    void GoToStep(PPCContext& ctx, uint8_t* base, uint32_t view, uint32_t next)
    {
        constexpr uint32_t kWrongStep = 7;  // why the connection ends
        const uint32_t step = Load32(view + 48);
        const bool isAllowed = step + 1 == next || (next == kGetsThings && step == kPlays && int32_t(Load32(view + 52)) >= 0);
        if (!isAllowed)
        {
            Call(ctx, base, simulation_view_give_up, view, kWrongStep);
            return;
        }
        Store32(view + 48, next);
        Call(ctx, base, simulation_view_send_state, view);
        Call(ctx, base, simulation_view_update_state, view);
    }
}

// The leading console goes on with another one that joins the match: first it must know all players, then it gets the state of the game, and when
// nothing is missing any more, it plays.
//   In:  r3 world: the match {.., +8 its kind, .., +24 what it waits for, .., +36 and +53 (bytes) 1 if it has begun, .., +5012 when a sending
//        failed}
//        r4 view: what is known about the other console {.., +4 its kind, .., +12 what it does, .., +48 its step, +52 the attempt, .., +128 one bit
//        for each player whom it knows, .., +140 how often a sending failed, .., +156 the saved state that it gets, or -1}
//   Out: r3 = 0 not yet, 1 it has everything, 3 it failed
// (name unconfirmed)
H3_REPLACE_INT(823BE920, simulation_update_joining_view, {
    enum Result : uint32_t { kNotYet = 0, kReady = 1, kFailed = 3 };
    // The other console either gets the input of all players and the whole state of the game at the beginning (in the campaign), or it is told all
    // the time where the things are
    constexpr uint32_t kWorksInStep = 2;
    constexpr uint32_t kWaitsForConsoles = 3, kWaitsForThings = 4;  // what the match waits for
    const uint32_t world = ctx.r3.u32, view = ctx.r4.u32;
    GuestFrame frame(ctx, base, 80);
    const auto Step = [&] { return Load32(view + 48); };
    const auto WorksInStep = [&] { return Load32(view + 4) == kWorksInStep; };
    const auto KnowsAllPlayers = [&] {
        const uint32_t players = Call(ctx, base, simulation_get_players_in_match, world);
        return (Load32(view + 128) & players) == players;
    };
    if (int32_t(Step()) < int32_t(kGetsReady) && (WorksInStep() || KnowsAllPlayers()))
        GoToStep(ctx, base, view, kGetsReady);

    uint32_t result = kNotYet;
    if (Step() == kGetsReady)
    {
        bool goesOn = false;
        if (!WorksInStep())
        {
            // Listen to what its players do from now on
            const uint32_t input = Load32(view + 12);
            Store32(input + 68, Now(ctx, base));
            Store8(input + 57, 1);
            goesOn = true;
        }
        else if (Load32(world + 24) != kWaitsForConsoles)
            result = kFailed;
        else if (Load8(world + 53) == 0 && Load8(world + 36) == 0 && Load32(TlsSlot(ctx, tls::kGameTimeGlobals) + 12) == 0)
            goesOn = true;  // the match hasn't begun: there is no state to send
        else
        {
            // If the last sending failed, wait a while
            const uint32_t failedAt = Load32(world + 5012);
            if (failedAt == kNone || int32_t(Now(ctx, base) - failedAt) >= int32_t(Load32(kNetworkSettings + 1120)))
            {
                goesOn = True(Call(ctx, base, simulation_view_begin_sending_state, view));
                if (!goesOn)
                {
                    const uint32_t failures = Load32(view + 140);
                    Store32(world + 5012, Now(ctx, base));
                    if (int32_t(failures) >= int32_t(Load32(kNetworkSettings + 1116)))
                        result = kFailed;
                }
            }
        }
        if (goesOn)
            GoToStep(ctx, base, view, kGetsThings);
    }

    if (result == kFailed)
    {
        Call(ctx, base, simulation_view_fail, view);
        return result;
    }
    if (Step() != kGetsThings)
        return result;
    // Has it got everything?
    const bool hasAll = True(Call(ctx, base, simulation_view_has_all_things, view));
    const uint32_t kind = Load32(world + 8);
    if (!hasAll)
    {
        const bool isInStep = h3::native::simulation_world::IsSynchronous(kind);
        if (isInStep && Load32(view + 156) != kNone)
            Call(ctx, base, simulation_view_send_saved_state, view);
        return kNotYet;
    }
    if (h3::native::simulation_world::IsDistributed(kind) && !KnowsAllPlayers())
        return kNotYet;
    if (Step() == kGetsThings && Load32(world + 24) == kWaitsForThings)
    {
        if (!WorksInStep())
            Call(ctx, base, simulation_view_waits_for_things, view);  // the answer isn't used
        else if (Load32(view + 156) != kNone)
            Call(ctx, base, simulation_view_end_sending_state, view);
        GoToStep(ctx, base, view, kPlays);
    }
    return kReady;
})

// One step of a group that has opened a match of its own and gathers players: searches for other groups that do the same. When it has waited long
// enough, it joins one of them.
//   In:  r3 state: the state {.., +12 the life cycle, .., +40 (byte) see GatheringBits, .., +48 the search, .., +84 since when, .., +13280 the
//        group as it was described last, .., +13496 the game that was found, .., +18888 (byte), +18892 and +18896 the search before this one}
//   Out: r3 = a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(823E5C10, life_cycle_gathering_join_others, {
    enum GatheringBits : uint32_t { kSearches = 4, kMayJoin = 8, kJoins = 16, kHasJoined = 32 };
    enum JoinResult : uint32_t { kIsDone = 0, kGoesOn = 1, kNotAllowed = 2 };  // others: why it failed
    enum SearchBit : uint32_t { kAwaitsResults = 4, kTestsConnections = 16 };
    // The wish to join another session
    constexpr uint32_t kWishNumber = 0x8280A750, kWishWord = 0x8280A758, kWishSession = 0x8280A75C, kWishKey = 0x8280A764, kWishAddress = 0x8280A774;
    constexpr uint32_t kWishMark = 0x8280A7A0, kWishKind = 0x8280A7AC, kWishGroup = 0x8280A7B0, kWishIsOver = 0x8280A888, kWishEnd = 0x8280A88C;
    constexpr uint32_t kJoinsAfter = 0x82808A18;  // how long it waits for others before it joins them, in milliseconds
    constexpr uint32_t kRoundBytes = 824, kDescriptionBytes = 196, kCanNotJoin = 10;
    const uint32_t state = ctx.r3.u32;
    h3::native::cseries::ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 1312);
    const uint32_t manager = Load32(state + 12), group = Load32(manager + 80), search = state + 48, game = state + 13496;
    const uint32_t wishes = frame.Address(0), party = frame.Address(16), description = frame.Address(240);
    const auto Bits = [&] { return uint32_t(Load8(state + 40)); };
    // Counts for this round of the search why a game couldn't be joined, and doesn't try this one again
    const auto MarkBad = [&](uint32_t reason) {
        const uint32_t counter = search + Load32(search + 4) * kRoundBytes + 152 + reason * 4;
        Store32(counter, Load32(counter) + 1);
        return Call(ctx, base, found_games_mark_bad, game + 16, kCanNotJoin);
    };

    if ((Bits() & kSearches) == 0)
    {
        // Begin: {what matters most to the players, +4 (byte) 1, +5 (byte), +8, +12 the search before this one}
        Call(ctx, base, matchmaking_describe_group, group, description);
        SetToZero(wishes, 16);
        Store32(wishes, Load32((Load32(group + 421028) & 1) != 0 ? group + 421032 : 0));
        Store8(wishes + 5, Load8(state + 18888));
        Store32(wishes + 12, Load32(state + 18896));
        Store32(wishes + 8, Load32(state + 18892));
        Store8(wishes + 4, 1);
        Call(ctx, base, game_search_begin, search, wishes, description, manager + 128);
        Store8(state + 40, Bits() | kSearches);
    }
    // If somebody came or left, it goes on with the new group
    Call(ctx, base, matchmaking_describe_group, group, description);
    if (CompareBytes(state + 13280, description, kDescriptionBytes) != 0)
        Call(ctx, base, game_search_go_on, search, description);
    Call(ctx, base, game_search_update, search);

    const uint32_t since = Load32(state + 84);
    const bool hasWaited = int32_t(Now(ctx, base) - since) > int32_t(Load32(kJoinsAfter));
    const uint32_t begunAt = Call(ctx, base, game_search_get_start_time, search);
    const bool isTimeOver = int32_t(Now(ctx, base) - begunAt) >= int32_t(Load32(kSearchLeastTime));
    // Has nobody come into the match yet but this group?
    const bool isAlone = Load32(Load32(manager + 88) + 64) == Load32(group + 64);
    if (isTimeOver && (Bits() & kJoins) == 0)
    {
        // No new questions
        if ((Load8(search) & kAwaitsResults) != 0)
            Store8(search, Load8(search) & ~uint32_t(kAwaitsResults));
        Store8(search, Load8(search) & ~uint32_t(kTestsConnections));
        Call(ctx, base, found_games_stop_queries);
    }
    const uint32_t bits = hasWaited ? Bits() | kMayJoin : Bits() & ~uint32_t(kMayJoin);
    Store8(state + 40, bits);

    if ((bits & kMayJoin) != 0 && (bits & (kJoins | kHasJoined)) == 0 && !isTimeOver && !True(Call(ctx, base, session_is_hosted_here))
        && Load32(kJoinRequestCount) == 0 && isAlone)
    {
        // Take the best of the games that were found
        if (!True(Call(ctx, base, game_search_get_found_game, search, game)))
            return ctx.r3.u32;
        Call(ctx, base, memory_fill, party, 0u, 216u);
        if (!True(Call(ctx, base, matchmaking_describe_party_for_gathering, state, party)))
            return MarkBad(kNotAllowed);
        // Note the wish to join: which session, where, and who comes; the sessions' own update does the rest
        Store32(party + 4, Load32(game + 88));
        Store32(kJoinProgress, kGoesOn);
        Store32(kJoinOrderReason, 2);
        Store64(kWishSession, Load64(game + 16));
        Call(ctx, base, memory_copy, kWishKey, game + 60, 16u);
        Call(ctx, base, memory_copy, kWishAddress, game + 24, 36u);
        Call(ctx, base, random_number_make_not_zero);
        Store64(kWishNumber, ctx.r3.u64);
        Store32(kWishWord, 0);
        Store8(kWishMark, 1);
        Store32(kWishKind, 2);
        const uint32_t last = Call(ctx, base, memory_copy, kWishGroup, party, 216u);
        Store8(kJoinMayBegin, 0);
        Store8(kJoinMustEnd, 1);
        Store8(kJoinMustGoToThird, 0);
        Store8(state + 40, Bits() | kJoins);
        return last;
    }
    if ((bits & kJoins) != 0)
    {
        // It is joining a game: how did it end?
        const uint32_t result = Load32(kJoinProgress);
        if (result == kGoesOn)
            return ctx.r3.u32;
        if (result != kIsDone)
            MarkBad(result);
        else
        {
            // Nobody else may come into its own match now
            const uint32_t match = Load32(manager + 88);
            if (True(Call(ctx, base, session_is_host, match)))
                Call(ctx, base, session_set_places, match + 32, 0u, 0u, 0u);
            Store8(kWishIsOver, 1);
            Store32(kWishEnd, 1);
            Store8(kJoinMayBegin, 0);
            Store8(kJoinMustEnd, 0);
            Store8(kJoinMustGoToThird, 0);
            Store32(manager + 260, Load32(state + 13584));
            Store8(state + 40, Bits() | kHasJoined);
        }
        Store8(state + 40, Bits() & ~uint32_t(kJoins));
        Store32(kJoinProgress, 0);
    }
    else if ((bits & kHasJoined) != 0 && !True(Call(ctx, base, remote_join_leaves_old_group)))
    {
        // Both groups are together: tell the group that it is in another session now
        Store8(state + 40, Bits() & ~uint32_t(kHasJoined));
        Call(ctx, base, session_parameter_set_number, group + 20232, 9u);
    }
    return ctx.r3.u32;
})

// Makes one number of the statistics that the server keeps about a player: for example 1 if a ranked match was won. The server adds it to what
// it has.
//   In:  r3 kind: which number, see Statistics
//        r4 match: the match {.., +16 the points for a good match, +20 the points for one who left, +24 (byte) 1 if it belongs to a playlist, +25
//        (byte) 1 if it is ranked, .., +36 how long it took}
//        r5 the player, 288 bytes {.., +108 bits, .., +116 (byte), .., +124, +128, +144, +156 numbers of the account, .., +268 its rank,
//        .., +284 (byte) 1 if it was there, +285 (byte) 1 if it stayed to the end, +286 (byte) 1 if it counts as won}
//        r6 column: gets the number {which column, +8 (byte) the kind of the value, +16 the value}, 24 bytes
//   Out: r3 = the number of the column
// (name unconfirmed)
H3_REPLACE_INT(823C4FD8, statistics_make_column, {
    enum Statistics : uint32_t { kRank = 2, kPlayed, kFinished, kWon, kPoints, kLostPoints, kRankOrOne, kRankedPlayed, kRankedFinished, kRankedWon,
        kSocialPlayed, kSocialFinished, kSocialWon, kLength, kLengthToo, kOwnGamesFinished, kOwnGamesWon };
    constexpr uint32_t kKindsOfValues = 0x8273A6B0;  // for each column
    constexpr uint32_t kGetsNoPoints = 1 << 9;
    const uint32_t kind = ctx.r3.u32, match = ctx.r4.u32, player = ctx.r5.u32, column = ctx.r6.u32, value = column + 16;
    GuestFrame frame(ctx, base, 16);
    // The value stays 0 unless one of the rules below gives another one. A table says of what kind it is
    SetToZero(column, 24);
    const uint32_t number = Call(ctx, base, statistics_get_column, kind);
    Store32(column, number);
    Store8(column + 8, Load32(kKindsOfValues + number * 4));

    // What is known about the player and the match
    const auto WasThere = [&] { return Load8(player + 284) != 0; };
    const auto HasFinished = [&] { return Load8(player + 285) != 0; };
    const auto HasWon = [&] { return Load8(player + 286) != 0; };
    const auto IsInPlaylist = [&] { return Load8(match + 24) != 0; };
    const auto IsRanked = [&] { return Load8(match + 25) != 0; };
    const auto One = [&](bool counts) {
        if (counts)
            Store32(value, 1);
    };
    switch (kind)
    {
    case kRank:
        Store32(value, Load32(player + 268));
        break;
    case kPlayed:
        Store32(value, WasThere());
        break;
    case kFinished:
        Store32(value, HasFinished());
        break;
    case kWon:
        Store32(value, HasWon());
        break;
    // For a match won to its end
    case kPoints:
        if (HasFinished() && HasWon() && Load8(player + 116) == 0 && (Load32(player + 108) & kGetsNoPoints) == 0)
            Store32(value, Load32(match + 16));
        // Who has none of all four numbers yet gets at least one point
        if (HasFinished() && Load32(player + 144) == 0 && Load32(player + 156) == 0 && Load32(player + 124) == 0 && Load32(player + 128) == 0)
            Store32(value, int32_t(Load32(value)) >= 1 ? Load32(value) : 1);
        break;
    case kLostPoints:
        if (!HasFinished())
            Store32(value, Load32(match + 20));
        break;
    case kRankOrOne:
        Store32(value, IsRanked() ? Load32(player + 268) : 1);
        break;
    // Matches with a rank count apart from the social ones
    case kRankedPlayed:
        One(IsRanked() && WasThere());
        break;
    case kRankedFinished:
        One(IsRanked() && HasFinished());
        break;
    case kRankedWon:
        One(IsRanked() && HasWon());
        break;
    case kSocialPlayed:
        One(!IsRanked() && WasThere());
        break;
    case kSocialFinished:
        One(!IsRanked() && HasFinished());
        break;
    case kSocialWon:
        One(!IsRanked() && HasWon());
        break;
    // How long the match took
    case kLength:
    case kLengthToo:
        Store32(value, Load32(match + 36));
        break;
    // Matches that players have made themselves, without a playlist
    case kOwnGamesFinished:
        One(!IsInPlaylist() && HasFinished());
        break;
    default:
        One(!IsInPlaylist() && HasWon());
        break;
    }
    return number;
})

// Another console has got a packet with news about the shared things, or the packet was lost. If it was lost, the news in it must be sent again,
// but only what isn't in a later packet.
//   In:  r3 sender: the shared things for this console, see thing_sender_tell_deleted {.., +28 the packets that are on their way, the oldest first
//        {its number, +4 the things that were made or deleted, +8 the things that have changed, +12 the next packet}, .., +16552 how many new
//        things have arrived, .., +16560 how many changes, +16564 how many things have changed, +16568 how many the console has forgotten}
//        r4 number: the number of the packet
//        r5 (byte) 1 if it has arrived, 0 if it was lost
//   Out: r3 = a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(8241B6E8, thing_sender_packet_arrived_or_lost, {
    enum States : uint32_t { kUnused, kNew, kOnItsWay, kKnown };  // of a thing for this console
    constexpr uint32_t kArrivedNew = 16552, kArrivedChanges = 16560, kHasChanged = 16564, kIsForgotten = 16568, kNewsBits = 16424;
    const uint32_t sender = ctx.r3.u32, number = ctx.r4.u32;
    const bool hasArrived = True(ctx.r5.u32);
    GuestFrame frame(ctx, base, 80);
    // Find the packet, and the place that leads to it
    const uint32_t firstAt = sender + 28;
    uint32_t packetAt = firstAt;
    while (Load32(packetAt) != 0 && Load32(Load32(packetAt)) != number)
        packetAt = Load32(packetAt) + 12;
    const uint32_t packet = Load32(packetAt);
    if (packet == 0)
        return ctx.r3.u32;
    const auto Entry = [&](uint32_t thing) { return sender + 40 + (thing & 0x3FF) * 16; };  // {.., +2 (2 bytes) the state, .., +8 what has changed}
    // In the list of things: one bit for each console that must still hear that the thing is gone
    const auto MustHearAt = [&](uint32_t thing) { return Load32(sender + 24) + ((thing & 0x3FF) + 17) * 4 + 2; };
    const auto MustHear = [&](uint32_t thing) { return (ShiftBit(Load32(sender + 12)) & Load16(MustHearAt(thing))) != 0; };

    // The changes {the thing, +4 what has changed, one bit for each part, +8 the same thing's changes in a later packet, +12 the next ones}
    for (uint32_t change = Load32(packet + 8); change != 0;)
    {
        const uint32_t thing = Load32(change), next = Load32(change + 12);
        if (hasArrived)
            Store32(sender + kArrivedChanges, Load32(sender + kArrivedChanges) + 1);
        else
        {
            uint32_t parts = Load32(change + 4);
            for (uint32_t later = Load32(packet + 12); later != 0; later = Load32(later + 12))
                for (uint32_t other = Load32(later + 8); other != 0; other = Load32(other + 12))
                    if (Load32(other) == thing)
                        parts &= ~Load32(other + 4);
            const uint32_t entry = Entry(thing);
            if (parts != 0 && Load32(entry + 8) == 0 && Load16(entry + 2) == kKnown && !MustHear(thing))
            {
                // There is news about this thing again
                const uint32_t news = sender + kNewsBits + ((thing & 0x3FF) >> 6) * 8;
                Store32(sender + kHasChanged, Load32(sender + kHasChanged) + 1);
                Store64(news, Load64(news) | 1ull << (thing & 63));
            }
            Store32(entry + 8, Load32(entry + 8) | parts);
        }
        // An earlier packet that points at this entry points at the one behind it from now on
        const auto Unlink = [&] {
            for (uint32_t earlier = Load32(firstAt); earlier != 0 && earlier != packet; earlier = Load32(earlier + 12))
                for (uint32_t other = Load32(earlier + 8); other != 0; other = Load32(other + 12))
                    if (Load32(other) == thing && Load32(other + 8) == change)
                    {
                        Store32(other + 8, Load32(change + 8));
                        return;
                    }
        };
        Unlink();
        Call(ctx, base, network_memory_free, change);
        change = next;
    }

    // The things that were made or deleted {the thing, +4 1 if it was made, +8 the next one}
    for (uint32_t event = Load32(packet + 4); event != 0;)
    {
        const uint32_t thing = Load32(event), next = Load32(event + 8), mustHearAt = MustHearAt(thing);
        const bool wasMade = Load32(event + 4) == 1;
        if (wasMade && hasArrived)
        {
            Call(ctx, base, thing_set_state, sender, thing, kKnown);
            Store32(sender + kArrivedNew, Load32(sender + kArrivedNew) + 1);
        }
        else if (wasMade)
            Call(ctx, base, thing_set_state, sender, thing, MustHear(thing) ? kKnown : kNew);
        else if (!hasArrived)
            Call(ctx, base, thing_set_state, sender, thing, kKnown);
        else
        {
            // The console knows that it is gone. If this was the last one, its place is free again
            Call(ctx, base, thing_set_state, sender, thing, kUnused);
            Store16(mustHearAt, Load16(mustHearAt) & ~ShiftBit(Load32(sender + 12)));
            Call(ctx, base, shared_thing_free_if_unused, Load32(sender + 24), Load32(sender + 12), thing);
            Store32(sender + kIsForgotten, Load32(sender + kIsForgotten) + 1);
        }
        Call(ctx, base, network_memory_free, event);
        event = next;
    }
    Store32(packetAt, Load32(packet + 12));
    return Call(ctx, base, network_memory_free, packet);
})

// Counts for each user of this console for how many steps each other player has been heard. The display shows the names of those who speak.
//   Out: r3 = a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(8220C8A8, game_engine_count_heard_players, {
    constexpr uint32_t kUsers = 4, kMostPlayers = 16;
    constexpr uint32_t kPlayerOfUser = 184, kUserOfPlayer = 116, kHeardFor = 68;  // places in two parts of the state
    constexpr uint32_t kMayHear = kVoiceNotes + 324, kHeadsets = kVoiceNotes + 388;  // for each player one bit for every other
    GuestFrame frame(ctx, base, 144);
    const auto PlayerOf = [&](uint32_t user) { return Load32(TlsSlot(ctx, tls::kPlayerMappingGlobals) + kPlayerOfUser + user * 4); };
    // For how many steps {(2 bytes) for each of 16 players} for each user
    const auto HeardAt = [&](uint32_t user, uint32_t player) {
        return TlsSlot(ctx, tls::kLocalGameEngineGlobals) + kHeardFor + (user * kMostPlayers + player) * 2;
    };
    uint32_t user = 0;
    while (user < kUsers && PlayerOf(user) == kNone)
        ++user;
    uint32_t usersWhoPlay = 0;
    for (user = user < kUsers ? user : kNone; user != kNone; user = Call(ctx, base, user_next_with_player, user))
    {
        const uint32_t own = PlayerOf(user);
        if (own == kNone)
            continue;
        // Go through all players on other consoles
        const uint32_t cursor = frame.Address(0);  // {the player's data, +4 a search in the table {the table, +4 the player, +8}}
        BeginTableSearch(cursor + 4, TlsSlot(ctx, kPlayers));
        uint32_t heard = 0;
        while (True(Call(ctx, base, players_iterator_next_active, cursor)))
        {
            const uint32_t player = Load32(cursor + 8), index = player & 0xFFFF;
            if (player == own || Load32(TlsSlot(ctx, tls::kPlayerMappingGlobals) + kUserOfPlayer + index * 4) != kNone)
                continue;
            if (Load8(kVoicesAreReady) == 0 || !True(Call(ctx, base, voice_player_speaks, index)))
                continue;
            const bool areKept = Load8(kVoiceNotes) != 0;
            const uint32_t mayHear = areKept ? Load32(kMayHear + (own & 0xFFFF) * 4) : 0;
            const uint32_t headsets = areKept ? Load32(kHeadsets + (own & 0xFFFF) * 4) : 0;
            if (((headsets | mayHear) & ShiftBit(index)) == 0)
                continue;
            heard |= ShiftBit(index);
            Store16(HeardAt(user, index), Load16(HeardAt(user, index)) + 1);
        }
        for (uint32_t i = 0; i < kMostPlayers; ++i)
            if ((heard & ShiftBit(i)) == 0)
                Store16(HeardAt(user, i), 0);
        usersWhoPlay |= ShiftBit(user);
    }
    // Users without a player hear nobody
    for (uint32_t i = 0; i < kUsers; ++i)
        if ((usersWhoPlay & ShiftBit(i)) == 0)
            SetToZero(HeardAt(i, 0), kMostPlayers * 2);
    return ctx.r3.u32;
})
