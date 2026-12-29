// Before a match with players who were found: writing the match down at the server, the console's own sessions, teams, and the first
// part of a packet.
//
// They call other functions of the game or change its memory, in the same order as the original.
// H3Native/README.md explains how to read these functions; names are guesses.

#include "game/game_state_layout.h"
#include "game/match_engine.h"
#include "objects/call_helpers.h"
#include "replace.h"
#include "types/variables_matches.h"
#include "types/variables_network.h"

#include <bit>
#include <cmath>
#include <cstdint>

H3_GAME_FUNCTION(82080608, system_milliseconds);
H3_GAME_FUNCTION(8208A9D8, console_is_online);
H3_GAME_FUNCTION(820A0A10, multiplayer_engine_get);
H3_GAME_FUNCTION(820ADE58, matrix4x3_transform_point);
H3_GAME_FUNCTION(8220E6A0, shared_places_add);
H3_GAME_FUNCTION(82221648, bitstream_read_bool);
H3_GAME_FUNCTION(82221768, bitstream_read_bits);
H3_GAME_FUNCTION(82278410, players_set_looks_again);
H3_GAME_FUNCTION(82278490, team_get_next_active);
H3_GAME_FUNCTION(822784E0, team_get_next_inactive);
H3_GAME_FUNCTION(82344510, projectile_stick);
H3_GAME_FUNCTION(823A0D50, network_make_session_description);
H3_GAME_FUNCTION(823A1600, session_is_host);
H3_GAME_FUNCTION(823A97C0, engine_state_note_change);
H3_GAME_FUNCTION(823AF198, simulation_entity_get_object_of_kind);
H3_GAME_FUNCTION(823CA410, session_all_are_connected);
H3_GAME_FUNCTION(823CAC90, bit_vector16_first_set_4524);
H3_GAME_FUNCTION(823CACE0, bit_vector16_next_set_4524);
H3_GAME_FUNCTION(823CBC88, session_all_consoles_have_flag);
H3_GAME_FUNCTION(823CBD38, session_any_console_has_flag);
H3_GAME_FUNCTION(823CC8B0, session_peers_are_established);
H3_GAME_FUNCTION(823DD7A0, match_start_can_be_made);
H3_GAME_FUNCTION(823DE8A0, matchmaking_make_teams);
H3_GAME_FUNCTION(823DEDD0, search_progress_set);
H3_GAME_FUNCTION(823E8530, registering_fetch_history);
H3_GAME_FUNCTION(823E86C0, matchmaking_teams_are_unchanged);
H3_GAME_FUNCTION(823E8900, registering_begin_match);
H3_GAME_FUNCTION(823E8A48, registering_send_start);
H3_GAME_FUNCTION(823E8C10, registering_is_done);
H3_GAME_FUNCTION(823E8D30, matchmaking_own_players_are_signed_in);
H3_GAME_FUNCTION(823E8E18, registering_calculate_risk);
H3_GAME_FUNCTION(823EBD18, matchmaking_give_match_up);
H3_GAME_FUNCTION(823ED6C8, session_parameter_set_number);
H3_GAME_FUNCTION(823FD4E8, system_session_find_by_number);
H3_GAME_FUNCTION(823FFB08, system_session_collect_coming_players);
H3_GAME_FUNCTION(823FFEE0, users_find_first_not_guest);
H3_GAME_FUNCTION(823FFFD0, system_session_note_made);
H3_GAME_FUNCTION(82400620, system_session_note_players_in);
H3_GAME_FUNCTION(82409970, shared_thing_get_priority);
H3_GAME_FUNCTION(82417658, packets_note_received);
H3_GAME_FUNCTION(824178A8, packets_take_answer);
H3_GAME_FUNCTION(82426B58, session_has_several_groups);
H3_GAME_FUNCTION(8243CEB8, matchmaking_describe_group);
H3_GAME_FUNCTION(82446800, shared_thing_get_changing_worth);
H3_GAME_FUNCTION(8258E090, memory_copy);
H3_GAME_FUNCTION(825A0070, XUserSetContextEx);
H3_GAME_FUNCTION(826099F8, XNetRegisterKey);

namespace
{
    using namespace h3::native::objects::call_helpers;
    using h3::native::game::EngineOfMatch;
    using namespace h3::native::vars;
    namespace objects = h3::native::objects;
    namespace tls = h3::native::game::tls;  // the list of each thread: where the parts of the game's state are
    namespace ppc = h3::native::cseries::ppc;
    using h3::native::Call;
    using h3::native::GuestFrame;
    using objects::Load16;
    using objects::Load32;
    using objects::Load8;
    using objects::ShiftBit;
    using objects::Single;
    using objects::TlsSlot;

    uint32_t Now(PPCContext& ctx, uint8_t* base) { return Load8(kClockIsHeld) != 0 ? Load32(kHeldTime)
        : Call(ctx, base, system_milliseconds); }

    bool Bit(uint32_t bits, uint32_t which) { return (bits >> which & 1) != 0; }

    // ---- writing a match down at the server ----

    // The steps of it, bits at +40 of the state
    enum : uint32_t
    {
        kIsClosed = 1 << 0,         // nobody can join any more
        kHasHistory = 1 << 3,       // the older results of all players are there
        kAllHaveHistory = 1 << 4,
        kTeamsAreMade = 1 << 5,
        kRiskIsKnown = 1 << 6,      // what this console's players can win or lose
        kMayStart = 1 << 7,
        kHistoryFailed = 1 << 8,
        kIsRegistered = 1 << 10,
        kHasOneGroup = 1 << 16,     // all players came here together, so there is nobody to play against
        kPlayerHasGone = 1 << 17,
        kAllWereTold = 1 << 18,     // the time for the second part runs
    };
    // The bits with which the consoles of a session tell the others how far they are
    enum { kRiskIsHere = 4, kIsReady = 5, kHasFailed = 3 };

    // Do all consoles other than this one have the older results? members {.., +16 this console, .., +36 which places are taken, ..}
    bool OthersHaveHistory(uint32_t members)
    {
        constexpr uint32_t kMembers = 16, kMemberSize = 280, kMemberBits = 276;
        for (uint32_t i = 0; i < kMembers; ++i)
            if (Bit(Load32(members + 36), i) && i != Load32(members + 16) && !Bit(Load32(members + kMemberBits + i * kMemberSize), 2))
                return false;
        return true;
    }

    // Are the numbers of all players known at the server? They are in a list from +4524 on
    bool AllPlayersAreKnown(PPCContext& ctx, uint8_t* base, uint32_t members)
    {
        constexpr uint32_t kPlayerSize = 312, kPlayerState = 4664;
        bool areKnown = true;
        for (uint32_t player = Call(ctx, base, bit_vector16_first_set_4524, members); player != kNone; player = Call(ctx, base,
            bit_vector16_next_set_4524, members, player)) if (Load32(members + player * kPlayerSize + kPlayerState) == kNone) areKnown
            = false;
        return areKnown;
    }

    // The host's part, as soon as all know the older results: makes the teams, and then looks whether the match can start.
    // Gives false if the match can't be
    bool PrepareTeams(PPCContext& ctx, uint8_t* base, uint32_t state, uint32_t session, uint32_t steps)
    {
        constexpr uint32_t kFoundPlayers = 16;
        const auto Note = [&](uint32_t step) { Store32(state + 40, Load32(state + 40) | step); };
        if ((steps & kHistoryFailed) != 0)
            return false;
        if ((steps & kTeamsAreMade) == 0)
        {
            if (!True(Call(ctx, base, matchmaking_teams_are_unchanged, state))
                || !True(Call(ctx, base, matchmaking_make_teams, state, 1u, 0u))) return false;
            if (!True(Call(ctx, base, session_has_several_groups, session)))
            {
                Note(kHasOneGroup);
                return false;
            }
            Store32(kReportMatchmakingBits, Load32(kReportMatchmakingBits) | kFoundPlayers);
            Note(kTeamsAreMade);
        }
        else if ((steps & kMayStart) == 0)
        {
            const uint32_t members = session + 32;
            if (True(Call(ctx, base, session_all_consoles_have_flag, members, 0u, uint32_t(kIsReady)))
                && AllPlayersAreKnown(ctx, base, members))
            {
                if (!True(Call(ctx, base, match_start_can_be_made, state, session)))
                    return false;
                Note(kMayStart);
            }
        }
        return true;
    }

    // ---- the console's own sessions ----

    constexpr uint32_t kSessionSize = 1592;
    enum { kOnlyHere = 0, kLocalNetwork = 1, kInternet = 2 };

    // Is all there that a new session needs? If not, notes what it waits for
    bool CanMakeSession(PPCContext& ctx, uint8_t* base, uint32_t session, uint32_t entry, uint32_t owner)
    {
        const uint32_t kind = Load32(entry);
        if (Load32(entry + 272) == kNone && kind == kInternet)
            return false;
        if (kind != kOnlyHere && (Load8(kNetworkCanBeUsed) == 0 || Load8(kNetworkHasBegun) == 0 || Load8(kTransportIsOpen) == 0))
        {
            Store8(entry + 269, 1);
            return false;
        }
        if (kind == kInternet && !True(Call(ctx, base, console_is_online)))
        {
            Store8(entry + 268, 1);
            return false;
        }
        // The session of another host: its number must belong to this one
        if ((Load16(entry + 276) & 1) == 0 && Call(ctx, base, system_session_find_by_number, entry + 288) != session)
        {
            Store8(entry + 270, 1);
            return false;
        }
        return true;
    }

    // ---- which team plays which role ----

    constexpr uint32_t // the globals of the match {.., +8 roles, +10 teams, +12 teams with players (2 bytes, one bit for each), .., +16 which team has which role,
        // ..}
        kTeams = 8;

    uint32_t TeamsWithPlayers(const PPCContext& ctx) { return Load16(TlsSlot(ctx, tls::kGameEngineGlobals) + 12); }

    // ---- pages of memory ----

    constexpr uint32_t kPage = 4096;

    bool PageIsFree(uint32_t heap, uint32_t page) { return (ShiftBit(page & 31) & Load32(heap + 16 + uint32_t(int32_t(page) >> 5) * 4)) == 0; }

    // The first page from which on `count` pages are free. It can be too near to the end. step: the address must be a multiple of so many pages
    uint32_t FindFreePages(uint32_t heap, uint32_t first, uint32_t count, uint32_t step)
    {
        const uint32_t pages = Load32(heap + 12);
        uint32_t begin = first;
        while (int32_t(begin + count) <= int32_t(pages))
        {
            uint32_t page = begin;
            bool isFree = true;
            for (; int32_t(page) < int32_t(begin + count) && isFree; ++page)
                isFree = PageIsFree(heap, page);
            if (isFree)
                break;
            // Go on behind the one that is taken
            const uint32_t next = int32_t(begin + 1) > int32_t(page) ? begin + 1 : page;
            begin = ((next - first + step - 1) & ~(step - 1)) + first;
        }
        return begin;
    }
}

// The state in which the match is told to the server goes on: one step after another, and all consoles must do their part. If something
// goes wrong or takes too long, the match is given up.
//   In:  r3 state: the state of the lobby {.., +12 the manager, .., +40 steps that are done, one bit each, +44 since when, +48 since
//          when all is told}
H3_REPLACE_INT(823E7B48, life_cycle_registering_update, {
    constexpr uint32_t kFacts = 0x66CB0, kSettings = 0x4F08;
    enum { kRegisters = 3, kIsWell = 18, kAll = 0, kOnlyThisOne = 1, kGoesOn = 2 };
    const uint32_t state = ctx.r3.u32, session = Load32(Load32(state + 12) + 88), members = session + 32, bitsAt = state + 40;
    GuestFrame frame(ctx, base, 1184 - 80);
    const auto IsHost = [&] { return True(Call(ctx, base, session_is_host, session)); };
    const auto GiveUp = [&] { Call(ctx, base, matchmaking_give_match_up, state); };
    // Has more time gone by than some seconds?
    const auto IsLate = [&](uint32_t sinceAt, uint32_t secondsAt) {
        const bool isHeld = Load8(kClockIsHeld) != 0;
        const uint32_t since = Load32(sinceAt), now = isHeld ? Load32(kHeldTime) : Call(ctx, base, system_milliseconds);
        return int32_t(now - since) >= int32_t(Load32(secondsAt) * 1000);
    };

    // The host tells all others that the match is written down now
    if (IsHost())
    {
        const uint32_t facts = frame.Address(0);
        for (uint32_t i = 0; i < 32; i += 4)
            Store32(facts + i, 0);
        Store32(facts, kRegisters);
        Call(ctx, base, search_progress_set, session + kFacts, facts);
    }
    // It gives up when something takes too long, when a connection is bad, or when these players can't play together
    if (IsHost() && (Load32(bitsAt) & kIsClosed) == 0)
        return GiveUp(), ctx.r3.u32;
    if (IsHost() && (Load32(bitsAt) & kAllWereTold) == 0 && IsLate(state + 44, kRegisteringSeconds))
        return GiveUp(), ctx.r3.u32;
    if (IsHost() && (Load32(bitsAt) & kAllWereTold) != 0 && IsLate(state + 48, kRegisteredSeconds))
        return GiveUp(), ctx.r3.u32;
    if (IsHost() && !True(Call(ctx, base, session_peers_are_established, members)))
        return ctx.r3.u32;
    if (IsHost() && !True(Call(ctx, base, session_all_are_connected, members)))
        return ctx.r3.u32;
    if (IsHost() && Call(ctx, base, matchmaking_describe_group, session, frame.Address(32)) != kIsWell)
        return GiveUp(), ctx.r3.u32;
    if (IsHost() && !True(Call(ctx, base, matchmaking_make_teams, state, 0u, 0u)))
        return GiveUp(), ctx.r3.u32;

    // The older results: first the other consoles ask for them, then the host
    if ((Load32(bitsAt) & kHasHistory) == 0 && !IsHost())
        Call(ctx, base, registering_fetch_history, state);
    if (const uint32_t steps = Load32(bitsAt); (steps & kAllHaveHistory) == 0 && IsHost())
    {
        if ((steps & kAllWereTold) == 0)
        {
            Store32(state + 48, Now(ctx, base));
            Store32(bitsAt, Load32(bitsAt) | kAllWereTold);
        }
        if (True(Call(ctx, base, session_any_console_has_flag, members, uint32_t(kHasFailed))))
            GiveUp();
        else if (OthersHaveHistory(members))
            Call(ctx, base, registering_fetch_history, state);
    }
    if (const uint32_t steps = Load32(bitsAt); (steps & kAllHaveHistory) != 0 && IsHost()
        && !PrepareTeams(ctx, base, state, session, steps))
        GiveUp();

    // Each console works out what its players can win or lose
    if (const uint32_t steps = Load32(bitsAt);
        (steps & kRiskIsKnown) == 0
            && True(Call(ctx, base, session_all_consoles_have_flag, members, uint32_t(kOnlyThisOne), uint32_t(kRiskIsHere))))
    {
        if (True(Call(ctx, base, matchmaking_own_players_are_signed_in, state)))
            Call(ctx, base, registering_calculate_risk, state);
        else if ((steps & kPlayerHasGone) == 0)
            Store32(bitsAt, steps | kPlayerHasGone);
    }
    // The players' teams are set: tell the console's network service, and then the server
    if ((Load32(session + 21088) & 1) != 0)
        Call(ctx, base, registering_begin_match, state);
    if ((Load32(bitsAt) & kIsRegistered) != 0)
        Call(ctx, base, registering_send_start, state);
    if (IsHost() && True(Call(ctx, base, registering_is_done, state)))
        Call(ctx, base, session_parameter_set_number, session + kSettings, uint32_t(kGoesOn));
    return ctx.r3.u32;
})

// Begins to make a session at the network service of the console, if the network can be used and the users are ready. A session that is
// only for this console needs no service.
//   In:  r3 session: which of the eight
//        r4 entry: its 1592 bytes {what kind: 0 only this console, 1 local network, 2 internet, +4 has no key, +8 bits, +12 (2 bytes)
//          work that is under way, +14 (2 bytes) work to be done, +16 the task, +264 when it was tried, +268 to +270 (bytes) what it
//          waits for, +272 which user, +276 the wanted session, +624 the same as it was asked for, .., +1556 what others can search for:
//          which value, and the value, .., +1588 how many}
H3_REPLACE_INT(823FF3C0, system_session_begin_create_task, {
    constexpr uint32_t kTaskDone = 0x82400140, kWork = 4, kBegin = 24;
    constexpr uint32_t kValueNames = 0x8273A494, kValueKinds = 0x8273A4C8;
    const uint32_t session = ctx.r3.u32, entry = ctx.r4.u32, bitsAt = entry + 8, workAt = entry + 14, wanted = entry + 276,
        asked = entry + 624;
    GuestFrame frame(ctx, base, 112);
    // Nothing was tried yet, and nothing is waited for
    Store32(entry + 264, 0);
    Store8(entry + 269, 0);
    Store8(entry + 268, 0);
    // It is made in the name of the first user who isn't a guest
    const uint32_t owner = Call(ctx, base, users_find_first_not_guest);
    Store32(entry + 272, owner);
    // Bit 3: from now on it is only for this console
    if (const uint32_t bits = Load32(bitsAt); Bit(bits, 3))
    {
        Store32(entry, kOnlyHere);
        Store32(bitsAt, Load32(bitsAt) & ~8u);
    }

    bool hasFailed = !CanMakeSession(ctx, base, session, entry, owner);
    if (!hasFailed)
    {
        // What was wanted becomes what is asked for {options, +4 places for friends, +8 for everybody, +12 the address, +76 the number,
        // +84 the handle}
        const uint32_t options = Load16(wanted), user = Load32(entry + 272), friends = Load32(wanted + 4), open = Load32(wanted + 8);
        const uint64_t number = Load64(wanted + 76);
        const uint32_t description = asked + 16;
        Store16(asked + 4, options);
        Store32(asked, user);
        Store32(asked + 8, friends);
        Store32(asked + 12, open);
        Store64(asked + 80, number);
        Call(ctx, base, memory_copy, description, wanted + 12, 60u);
        const uint32_t handle = Load32(wanted + 84), kind = Load32(entry);
        Store32(asked + 88, handle);
        if (kind == kOnlyHere)
            Call(ctx, base, system_session_note_made, session);
        else if (kind == kLocalNetwork)
        {
            // The host makes the key, the others only have to tell the console about it
            if ((options & 1) != 0)
                hasFailed = !True(Call(ctx, base, network_make_session_description, description, Load32(entry + 4)));
            if (!hasFailed)
                hasFailed = Load32(entry + 4) != 0 || Call(ctx, base, XNetRegisterKey, description, description + 44) != 0;
            if (!hasFailed)
                Call(ctx, base, system_session_note_made, session);
        }
        else
        {
            // By these values others can find it
            for (uint32_t i = 0; int32_t(i) < int32_t(Load32(entry + 1588)); ++i)
            {
                const uint32_t which = Load32(entry + 1556 + i * 8), value = Load32(entry + 1560 + i * 8), whose = Load32(entry + 272);
                const uint32_t known = kUserMedals + (whose * 236 + which) * 8;
                const uint32_t name = Load32(kValueNames + which * 4), itsKind = Load32(kValueKinds + value * 4);
                Store32(known + 4, value);
                Store8(known, 1);
                Call(ctx, base, XUserSetContextEx, whose, name, itsKind, 0u);
            }
            // Give the task to another thread; if that can't take one more, begin at once
            const uint32_t task = entry + 16, places = Load32(entry) == kLocalNetwork ? 1021 : 1023;
            Store16(entry + 12, Load16(entry + 12) | kWork);
            Store16(kSystemSessionTasks, Load16(kSystemSessionTasks) | kWork);
            Store32(task + 8, 0);
            Store32(task + 12, asked);
            Store32(task + 24, session);
            Store32(task + 28, kTaskDone);
            Store8(task + 32, 0);
            Store32(task + 36, 0);
            Store16(task + 40, places);
            if (!True(Call(ctx, base, shared_places_add, task)))
                CallMethod(ctx, base, task, kBegin);
        }
    }
    if (!hasFailed)
        return ctx.r3.u32;

    // It has to be tried again. What was to be done with the old session is done
    Store32(bitsAt, Load32(bitsAt) & ~16u);
    Store32(bitsAt, Load32(bitsAt) | 32);
    if (Bit(Load16(workAt), 8))
    {
        Store16(workAt, Load16(workAt) & 0xFEFF);
        Call(ctx, base, system_session_collect_coming_players, session);
        Call(ctx, base, system_session_note_players_in, session);
    }
    const uint32_t bitsOfSession = kSystemSessionFlags + session * kSessionSize;
    // Work that is done with that: only a note for each stays
    if (Bit(Load16(workAt), 10))
    {
        Store16(workAt, Load16(workAt) & 0xFBFF);
        Store32(bitsOfSession, Load32(bitsOfSession) | 0x2000);
    }
    if (Bit(Load16(workAt), 9))
    {
        Store16(workAt, Load16(workAt) & 0xFDFF);
        Store32(bitsOfSession, Load32(bitsOfSession) | 0x8000);
    }
    const bool isHeld = Load8(kClockIsHeld) != 0;
    Store16(workAt, Load16(workAt) | kWork);
    Store32(bitsAt, Load32(bitsAt) | 4);
    Store32(entry + 264, isHeld ? Load32(kHeldTime) : Call(ctx, base, system_milliseconds));
    return ctx.r3.u32;
})

// Decides which team plays which role in this round (attackers, defenders...). Teams with players come first; then empty ones are taken,
// too.
H3_REPLACE_INT(82278198, teams_assign_to_roles, {
    enum { kRoles = 8, kRoleTeams = 16, kRoleIsPlayed = 36, kGetFirstTeam = 172 };
    GuestFrame frame(ctx, base, 80);
    const uint32_t engine = EngineOfMatch(ctx);
    uint32_t team = CallMethod(ctx, base, engine, kGetFirstTeam);
    if (team == kNone)
        for (uint32_t i = 0; i < kTeams; ++i)
            if ((ShiftBit(i) & TeamsWithPlayers(ctx)) != 0)
            {
                team = i;
                break;
            }
    // No role is given out so far
    const uint32_t first = team, match = TlsSlot(ctx, tls::kGameEngineGlobals);
    Store16(match + 8, 0);
    Store16(match + 10, 0);
    for (uint32_t i = 0; i < 9; ++i)
        Store16(match + kRoleTeams + i * 2, 0xFFFF);

    bool takesEmptyTeams = false;
    for (uint32_t role = 0; role < kRoles; ++role)
    {
        const uint32_t played = Call(ctx, base, multiplayer_engine_get);
        // Only roles that this kind of match has
        if (!True(CallMethod(ctx, base, played, kRoleIsPlayed, role)))
            continue;
        const uint32_t now = TlsSlot(ctx, tls::kGameEngineGlobals);
        Store16(now + kRoleTeams + role * 2, team);
        Store16(now + 8, Load16(now + 8) | ShiftBit(role));
        Store16(now + 10, Load16(now + 10) | ShiftBit(team));
        // Teams without players, each only once
        if (takesEmptyTeams)
        {
            uint32_t next = team + 1;
            team = kNone;
            for (; int32_t(next) < int32_t(kTeams) && team == kNone; ++next)
                if ((ShiftBit(next) & Load16(now + 12)) == 0)
                    team = next;
            continue;
        }
        // The next team with players; after the last one comes the first
        team = Call(ctx, base, team_get_next_active, team);
        if (team == kNone)
            team = Call(ctx, base, team_get_next_active, kNone);
        if (team == first)
        {
            team = Call(ctx, base, team_get_next_inactive, kNone);
            takesEmptyTeams = true;
        }
    }
    Call(ctx, base, players_set_looks_again);
    return Call(ctx, base, engine_state_note_change, 1u);
})

// Another console tells that a projectile sticks to something: does the same here, if both are there.
//   In:  r3 event: isn't used
//        r5 things: the shared things: the projectile, and the object to which it sticks
//        r7 facts: {(byte) it sticks to an object, +4 to which bone of it, or -1, +12 where, +24 the direction, first byte 255: there is
//          none}
//   Out: r3 = 1 if it was done
H3_REPLACE_INT(824369F8, projectile_attached_apply, {
    constexpr uint32_t kProjectileKind = 32, kAllKinds = kNone, kBoneSize = 52, kNoDirection = 255;
    const uint32_t things = ctx.r5.u32, facts = ctx.r7.u32;
    GuestFrame frame(ctx, base, 64);
    const uint32_t projectile = Call(ctx, base, simulation_entity_get_object_of_kind, Load32(things), kProjectileKind);
    const uint32_t target = Call(ctx, base, simulation_entity_get_object_of_kind, Load32(things + 4), kAllKinds);
    if (projectile == kNone)
        return 0;
    const uint32_t direction = Load8(facts + 24) == kNoDirection ? 0 : facts + 24;
    const bool sticksToObject = Load8(facts) != 0;
    const uint32_t bone = Load32(facts + 4);
    // To the level: then there is no bone. To an object: it must be here, too
    if (sticksToObject ? target == kNone || bone == kNone : bone != kNone)
        return 0;

    const uint32_t place = frame.Address(0);
    Copy(place, facts + 12, 12);
    if (sticksToObject)
    {
        // The place is given as seen from the bone
        const uint32_t object = Data(ctx, target);
        if (int32_t(bone) < 0 || int32_t(bone) >= int32_t(SignedShort(object + 314) / kBoneSize))
            return 0;
        Call(ctx, base, matrix4x3_transform_point, object + SignedShort(object + 316) + bone * kBoneSize, facts + 12, place);
        // It can't stick to something that hangs on the projectile itself
        for (uint32_t holder = target; holder != kNone; holder = Load32(Data(ctx, holder) + 16))
            if (holder == projectile)
                return 0;
    }
    Call(ctx, base, projectile_stick, projectile, target, Signed16(Load32(facts + 4)), place, direction);
    return 1;
})

// Lists what this console wants to tell another one about shared things: new ones, deleted ones and changes. For each it says how
// important it is and how many bits it takes.
//   In:  r3 sender: the sender of shared things for one console {.., +4 its number, +9 (byte) it is in use, +12 which console, .., +24
//          the things, .., +42 for each thing 16 bytes, .., +16424 one bit for each that waits}
//        r4 view: what is known about the other console
//        r5 room: how many fit into the list
//        r6 list: {how important, +4 how many bits, +8 which thing, +12 (2 bytes) the sender, +14 (2 bytes) 1 new, 2 deleted, 3
//          changed}, 16 bytes each
//   Out: r3 = how many there are
H3_REPLACE_INT(8241A858, thing_sender_list_news, {
    ppc::FlushModeOff flushModeOff(ctx);
    enum { kNew = 1, kDeleted = 2, kChanged = 3, kWaitsForNews = 3, kGetChangeBits = 48 };
    constexpr uint32_t kThings = 1024, kWaiting = 16424, kThingSize = 40, kHeadBits = 17, kMostImportant = 55705, kTo16Bits = 0x82058620;
    const uint32_t sender = ctx.r3.u32, view = ctx.r4.u32, room = ctx.r5.u32, list = ctx.r6.u32, console = ShiftBit(Load32(sender + 12));
    GuestFrame frame(ctx, base, 256 - 80);
    const double to16Bits = Real(kTo16Bits);
    uint32_t count = 0;
    if (Load8(sender + 9) == 0)
        return 0;

    // Fills in one line of the list. Gives false if there is nothing to tell
    const auto Describe = [&](uint32_t index, uint32_t line) {
        // {which thing, +4 what has changed, +8 when it was told}
        const uint32_t waiting = sender + 44 + index * 16;
        const auto Begin = [&](uint32_t kind) {
            Store32(line + 8, index);
            Store16(line + 14, kind);
            Store16(line + 12, Load32(sender + 4));
        };
        if (Load16(waiting - 2) != kWaitsForNews)
        {
            const uint32_t changes = Load32(waiting + 4), thing = Load32(waiting);
            Begin(kNew);
            const uint32_t bits = Call(ctx, base, shared_thing_get_priority, Load32(Load32(sender + 24)), thing, changes, view, line);
            if (bits == kNone)
                return false;
            Store32(line + 4, bits + kHeadBits);
            return true;
        }
        // The other console knows the thing already
        const uint32_t which = Load32(waiting) & 0x3FF;
        if ((Load16(Load32(sender + 24) + which * 4 + 70) & console) != 0)
        {
            Begin(kDeleted);
            const bool isKept = Byte(Load32(Load32(sender + 24)) + which * kThingSize + 25) > 0;
            Store32(line, isKept ? 0 : kMostImportant);
            if (isKept)
                return false;
            Store32(line + 4, kHeadBits);
            return true;
        }
        Begin(kChanged);
        const uint32_t things = Load32(Load32(sender + 24)), thing = things + which * kThingSize + 16;
        const uint32_t changes = Load32(waiting + 4), toldAt = Load32(waiting + 8);
        const uint32_t kind = Load32(Load32(things + 12) + (Load32(thing + 4) + 1) * 4);
        // Changes have to wait until the other console has all things
        if (Load8(view + 4) != 0)
        {
            Store32(line, 0);
            return false;
        }
        const uint32_t facts = frame.Address(0);
        Store32(facts, changes);
        Store32(facts + 4, toldAt);
        Store32(facts + 8, view);
        // How much is there to tell, and how important is it?
        const uint32_t bits = CallMethod(ctx, base, kind, kGetChangeBits, thing, facts);
        Call(ctx, base, shared_thing_get_changing_worth, thing, facts, 0u, 0u);
        Store32(line, ToWhole(Single(ctx.f1.f64 * to16Bits)));
        if (bits == kNone)
            return false;
        Store32(line + 4, bits + kHeadBits);
        return true;
    };

    // Goes through the bits, 64 things at once
    for (uint32_t index = 0; index < kThings; index += 64)
    {
        const uint64_t waits = Load64(sender + kWaiting + index / 64 * 8);
        for (uint32_t k = 0; k < 64 && waits != 0; ++k)
        {
            if ((waits >> k & 1) == 0)
                continue;
            if (int32_t(count) >= int32_t(room))
                return count;
            if (Describe(index + k, list + count * 16))
                ++count;
        }
    }
    return count;
})

// Reads the first part of a packet: its number, and which of our packets have arrived. The numbers of the missing ones come in the
// shortest of four ways.
//   In:  r3 packets: what is known about the packets
//        r4 numberAt: gets the full number of the packet, or -1
//        r5 stream: the packet {.., +16 4: nothing may be changed, ..}
//   Out: r3 = 0 all is well, 2 it is too old or can't be taken now
H3_REPLACE_INT(82417098, packets_read_head, {
    enum { kIsWell = 0, kIsBad = 2, kIsBusy = 4, kOnlyLooks = 4 };
    const uint32_t packets = ctx.r3.u32, numberAt = ctx.r4.u32, stream = ctx.r5.u32;
    GuestFrame frame(ctx, base, 112);
    const auto ReadBit = [&] { return True(Call(ctx, base, bitstream_read_bool, stream)); };
    const auto Read = [&](uint32_t bits) { return Call(ctx, base, bitstream_read_bits, stream, bits); };
    if (True(CallMethod(ctx, base, packets, kIsBusy, 0u)))
        return kIsBad;

    // The number of this packet
    uint32_t result = kIsWell;
    const uint32_t hasNumber = Call(ctx, base, bitstream_read_bool, stream), shortNumber = Read(8), openCount = Read(7);
    if (Load32(stream + 16) == kOnlyLooks)
        Store32(numberAt, True(hasNumber) ? Load32(packets + 48) : kNone);
    else
        result = Call(ctx, base, packets_note_received, packets, hasNumber, shortNumber, openCount, numberAt);
    if (result != kIsWell)
        return result;

    // Which of our packets has the other console got last, and which ones before it are missing?
    const uint32_t answered = Read(8), missing = frame.Address(16);
    uint32_t count = 0, isIdle = 0;
    const bool isMany = ReadBit(), isOne = ReadBit();
    for (uint32_t i = 0; i < 16; i += 4)
        Store32(missing + i, 0);
    if (!isMany && !isOne)
        isIdle = Call(ctx, base, bitstream_read_bool, stream);  // none
    else if (!isMany)
    {
        // Only one of the last eight
        const uint32_t which = Read(3);
        count = which + 1;
        Store32(missing, Load32(missing) | ShiftBit(which));
    }
    else if (!isOne)
    {
        // One bit for each of the last eight
        uint32_t bits = Load32(missing);
        for (uint32_t i = 0; i < 8; ++i)
            if (ReadBit())
            {
                bits |= ShiftBit(i);
                count = i + 1;
            }
        Store32(missing, bits);
    }
    else if (ReadBit())
        return result;  // this doesn't exist
    else
    {
        count = Read(7);
        for (uint32_t i = 0; int32_t(i) < int32_t(count); ++i)
        {
            const bool isMissing = ReadBit();
            const uint32_t at = missing + i / 32 * 4, bit = ShiftBit(i & 31);
            Store32(at, isMissing ? Load32(at) | bit : Load32(at) & ~bit);
        }
    }
    if (Load32(stream + 16) == kOnlyLooks)
        return result;
    return Call(ctx, base, packets_take_answer, packets, Load32(numberAt), answered, count, missing, isIdle);
})

// Finds free pages of 4 KB in a row and takes them.
//   In:  r3 heap: {.., +4 where its memory is, .., +12 how many pages, +16 one bit for each: it is taken, .., +4092 how many are taken
//          stands there}
//        r4 alignment: the address must be a multiple of this + 1: 4095, 8191, 16383, 32767 or 65535
//        r5 size: how many bytes
//   Out: r3 = where they are, or 0
H3_REPLACE_INT(8257E8C8, physical_heap_get_pages, {
    const uint32_t heap = ctx.r3.u32, alignment = ctx.r4.u32, size = ctx.r5.u32;
    if (alignment != 0xFFF && alignment != 0x1FFF && alignment != 0x3FFF && alignment != 0x7FFF && alignment != 0xFFFF)
        return 0;
    // The first page with such an address, and how many pages are needed
    const uint32_t start = Load32(heap + 4), first = uint32_t(int32_t(((start + alignment) & ~alignment) - start) / int32_t(kPage));
    const uint32_t count = uint32_t(int32_t(size + kPage - 1) / int32_t(kPage));
    const uint32_t begin = FindFreePages(heap, first, count, (alignment + 1) / kPage);
    // No room is left
    if (int32_t(begin + count) > int32_t(Load32(heap + 12)))
        return 0;
    // Take them
    for (uint32_t page = begin; int32_t(page) < int32_t(begin + count); ++page)
    {
        const uint32_t bits = heap + 16 + uint32_t(int32_t(page) >> 5) * 4;
        Store32(bits, ShiftBit(page & 31) | Load32(bits));
    }
    const uint32_t takenAt = Load32(heap + 4092), result = begin * kPage + Load32(heap + 4);
    Store32(takenAt, Load32(takenAt) + count);
    return result;
})
