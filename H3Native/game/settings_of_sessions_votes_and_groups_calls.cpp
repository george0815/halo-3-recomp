// What the consoles of a session have in common: its settings, who has received them, the vote on the next match, whether a group can
// play, and how good the connections are.
//
// They call other functions of the game or change its memory, in the same order as the original.
// H3Native/README.md explains how to read these functions; names are guesses.

#include "interface/widget_kinds.h"
#include "cseries/bit_streams.h"
#include "objects/call_helpers.h"
#include "replace.h"
#include "types/menu_names.h"
#include "types/network_names.h"
#include "types/string_names.h"

#include <bit>
#include <cmath>
#include <cstdint>

namespace widgets = h3::native::interface::widgets;  // the kinds of the parts of a menu page
namespace names = h3::native::names;  // the game's own names for parts, animations and values

namespace menu = h3::native::menu;  // the game's own names of menus, their parts and texts

H3_GAME_FUNCTION(82080608, system_milliseconds);
H3_GAME_FUNCTION(8208A410, ustrlen);
H3_GAME_FUNCTION(822212E0, bitstream_read_raw);
H3_GAME_FUNCTION(82221768, bitstream_read_bits);
H3_GAME_FUNCTION(823A0FD8, network_addresses_are_same_console);
H3_GAME_FUNCTION(823A1600, session_is_host);
H3_GAME_FUNCTION(823BD7A8, simulation_get_players_in_match);
H3_GAME_FUNCTION(823C9048, session_measure_connections);
H3_GAME_FUNCTION(823C9F90, bit_vector16_first_set);
H3_GAME_FUNCTION(823C9FE0, bit_vector16_next_set);
H3_GAME_FUNCTION(823CF560, session_host_drops_console);
H3_GAME_FUNCTION(823D1D68, session_send_join_refuse);
H3_GAME_FUNCTION(823D5A30, session_player_matches);
H3_GAME_FUNCTION(823D81F0, simulation_view_give_up);
H3_GAME_FUNCTION(823DD348, playlist_get_most_players);
H3_GAME_FUNCTION(823EBD18, matchmaking_give_match_up);
H3_GAME_FUNCTION(823ED6C8, session_parameter_set_number);
H3_GAME_FUNCTION(823F8B20, session_settings_have_arrived);
H3_GAME_FUNCTION(8243D108, gathering_split_parties);
H3_GAME_FUNCTION(8243D2A0, gathering_check_guests);
H3_GAME_FUNCTION(8243D4E0, gathering_compare_skills);
H3_GAME_FUNCTION(8243E110, gathering_check_quitters);
H3_GAME_FUNCTION(8243E240, gathering_is_ready);
H3_GAME_FUNCTION(8243E648, gathering_choose_teams);
H3_GAME_FUNCTION(8243EC80, gathering_find_own_group);
H3_GAME_FUNCTION(82482A48, triple_value_get);
H3_GAME_FUNCTION(824842C0, widget_color_apply);
H3_GAME_FUNCTION(82489948, widget_get_first_controller);
H3_GAME_FUNCTION(8248A580, widget_refresh_inside);
H3_GAME_FUNCTION(8248BFA0, widget_find_child);
H3_GAME_FUNCTION(8248C120, widget_find_child_by_type_second_list);
H3_GAME_FUNCTION(8257AE80, match_files_get_state);
H3_GAME_FUNCTION(8257B8E0, experience_get_rank);
H3_GAME_FUNCTION(8257EAD8, heap_get_or_make_room);
H3_GAME_FUNCTION(8258E090, memory_copy);
H3_GAME_FUNCTION(8258E5C0, memory_fill);  // memset
H3_GAME_FUNCTION(8258F740, game_wcsnicmp);
H3_GAME_FUNCTION(8258F840, game_iswalpha);  // iswalpha
H3_GAME_FUNCTION(8258F850, game_iswspace);  // iswspace

namespace
{
    using namespace h3::native::objects::call_helpers;
    using namespace h3::native::cseries::bit_streams;
    namespace objects = h3::native::objects;
    namespace ppc = h3::native::cseries::ppc;
    using h3::native::Call;
    using h3::native::GuestFrame;
    using objects::Load16;
    using objects::Load32;
    using objects::Load8;
    using objects::ShiftBit;

    // ---- the settings of a session ----

    constexpr uint32_t kSettings = 0x4F08, kSettingList = 0x62A28;  // where they are in a session; where the pointers to them are in the settings
    constexpr uint32_t kSettingCount = 47;

    // Goes through the consoles of a session. members: {which places are taken, .., +16 the own place, ..}
    template <typename Function>
    void ForEachMember(PPCContext& ctx, uint8_t* base, uint32_t members, Function function)
    {
        for (uint32_t member = Call(ctx, base, bit_vector16_first_set, members); member != kNone; member = Call(ctx, base,
            bit_vector16_next_set, members, member)) if (!function(member)) return;
    }

    // The clock of the program can be held at one time (for films and tests)
    constexpr uint32_t kClockIsHeld = 0x828C447C, kHeldTime = 0x828C4480;

    // ---- which state the lobby goes to ----

    namespace life_cycle = h3::native::life_cycle;  // the states of the lobby, with the names of the game
    enum { kBack = 0, kStay = 1, kGo = 2 };
    // What a session does at the moment; its leader sets it ("session-mode")
    enum Mode : uint32_t { kMatchBegins = 3, kPreparesSearch = 6, kFoundMatch = 9, kMatchGivenUp = 10, kHostIsChosen = 12 };
    constexpr uint32_t kStepIsSet = 20272, kStep = 20280;  // in a session: the step on which its consoles agree is known; the step

    uint32_t StepOf(uint32_t session) { return (Load32(session + kStepIsSet) & 1) != 0 ? Load32(session + kStep) : 0; }

    // Notes the next state of the lobby, and that it needs nothing to know (factSize bytes with 0)
    uint32_t GoTo(PPCContext& ctx, uint8_t* base, uint32_t manager, uint32_t state, uint32_t factSize, uint32_t facts)
    {
        Store32(manager + 104, factSize);
        Store8(manager + 96, 1);
        Store32(manager + 100, state);
        for (uint32_t i = 0; i < 16; i += 4)
            Store32(manager + 108 + i, 0);
        if (const uint32_t size = Load32(manager + 104); int32_t(size) > 0)
            Call(ctx, base, memory_copy, manager + 108, facts, size);
        return kGo;
    }

    // As long as the party isn't ready, its own session decides: back to the search, or wait
    uint32_t NextByLobby(PPCContext& ctx, uint8_t* base, uint32_t manager, uint32_t lobby)
    {
        constexpr uint32_t kNoFacts = 0x820266C0, kFactBytes = 12;
        const uint32_t step = StepOf(lobby);
        return step == kPreparesSearch ? GoTo(ctx, base, manager, life_cycle::kMatchmakingStart, kFactBytes, kNoFacts)
            : step == kFoundMatch      ? kStay
                                       : kBack;
    }

    // The match can't be: tells the party's session, if this console leads it, to go back to the search
    void LeaveMatch(PPCContext& ctx, uint8_t* base, uint32_t lobby)
    {
        if (True(Call(ctx, base, session_is_host, lobby)))
            Call(ctx, base, session_parameter_set_number, lobby + kSettings, uint32_t(kPreparesSearch));
    }

    // ---- reading a packet ----

    // Reads a text of up to 32 letters. If its end doesn't come, the packet is broken
    void ReadName(PPCContext& ctx, uint8_t* base, uint32_t packet, uint32_t to)
    {
        constexpr uint32_t kMost = 32;
        for (uint32_t i = 0; i < kMost; ++i)
        {
            const uint32_t letter = Call(ctx, base, bitstream_read_bits, packet, 8u);
            Store8(to + i, letter);
            if (uint8_t(letter) == 0)
                return;
        }
        Store8(to + kMost - 1, 0);
        Store8(packet + 20, 1);
    }
}

// Notes how the measurement of a connection went, once for each connection, in a list for the last 128 of them.
//   In:  r3 connections: {.., +138624 the list, one bit for each, the newest is the lowest}
//        r4 which: which one
//        r5 hasWorked: (bool) 0: notes a 1
H3_REPLACE_INT(823D9318, connection_note_measurement, {
    constexpr uint32_t kConnectionSize = 4328, kHistory = 138624;
    const uint32_t connections = ctx.r3.u32, connection = connections + ctx.r4.u32 * kConnectionSize;
    const bool hasWorked = uint8_t(ctx.r5.u32) != 0;
    if (Load8(connection + 2832) != 0 || Load8(connection + 4360) != 0)
        return connections;
    // All move on by one place
    const uint64_t newer = Load64(connections + kHistory), older = Load64(connections + kHistory + 8);
    Store64(connections + kHistory + 8, older << 1 | newer >> 63);
    Store64(connections + kHistory, newer << 1 | (hasWorked ? 0 : 1));
    Store8(connection + 4360, 1);
    return connections;
})

// Tells which level a player still needs for a higher rank, if the experience is enough for that rank already.
//   In:  r3 gamesPlayed: how many matches the player has played
//        r5 level: the level that the player has
//   Out: r3 = the level; kNone if there is no such rank
H3_REPLACE_INT(8257BA88, experience_get_level_for_next_rank, {
    constexpr uint32_t kRanks = 14, kGrades = 4;
    constexpr uint32_t kExperience = 0x82809BAC;  // for each rank the experience that its four grades ask for; 0: there is no such grade
    constexpr uint32_t kLevels = 0x82809C8C;      // for each rank the level that it asks for
    const uint32_t gamesPlayed = ctx.r3.u32, level = ctx.r5.u32;
    GuestFrame frame(ctx, base, 32);
    const uint32_t rankAt = frame.Address(0), experienceAt = frame.Address(4), gradeAt = frame.Address(8);
    Call(ctx, base, experience_get_rank, gamesPlayed, 0u, level, experienceAt, rankAt, gradeAt);
    const int32_t experience = int32_t(Load32(experienceAt));
    for (uint32_t rank = Load32(rankAt) + 1; int32_t(rank) < int32_t(kRanks); ++rank)
    {
        const uint32_t needed = Load32(kLevels + rank * 4);
        if (int32_t(needed) <= int32_t(level))
            continue;
        // Only the level is missing. Is the experience enough for one of the grades?
        for (uint32_t grade = 0; grade < kGrades; ++grade)
            if (const uint32_t asked = Load32(kExperience + (rank * kGrades + grade) * 4); asked != 0 && int32_t(asked) <= experience)
            {
                if (needed != kNone)
                    return needed;
                break;
            }
    }
    return kNone;
})

// Tells whether all other consoles of a session have received certain settings.
//   In:  r3 settings: the session's settings {.., +0x62A28 a pointer to each of the 47, .., +404000 the session}
//        r4 which: (8 bytes) one bit for each setting
//   Out: r3 = 1 if they have
H3_REPLACE_INT(823F8B20, session_settings_have_arrived, {
    const uint32_t settings = ctx.r3.u32;
    const uint64_t which = ctx.r4.u64;
    GuestFrame frame(ctx, base, 48);
    const uint32_t members = Load32(settings + 404000) + 32, self = Load32(members + 16);
    bool haveAll = true;
    ForEachMember(ctx, base, members, [&](uint32_t member) {
        if (member == self)
            return true;
        // Which of the settings that have a value hasn't this console yet?
        uint64_t missing = 0;
        for (uint32_t i = 0; i < kSettingCount; ++i)
        {
            // {.., +24 for each console a byte: it has it, +40 bit 0: it is set, ..}
            const uint32_t setting = Load32(settings + kSettingList + i * 4);
            if ((Load32(setting + 40) & 1) != 0 && Load8(setting + 24 + member) == 0)
                missing |= uint64_t(1) << i;
        }
        haveAll = (missing & which) == 0;
        return haveAll;
    });
    return haveAll ? 1u : 0u;
})

// Takes the new values of a session's settings out of a message, one after another.
//   In:  r3 settings: the session's settings
//        r4 which: (8 bytes) which ones are in the message: one bit for each
//        r5 values: where they are in the message
//        r7 sizeAt: gets how many bytes they are
//        r8 takenAt: (8 bytes) gets which ones were taken
//   Out: r3 = 0 if one couldn't be taken
H3_REPLACE_INT(823F8F78, session_settings_take_values, {
    // The functions of a setting
    enum { kIsSetByValue = 24, kGetSize = 32, kTake = 36 };
    const uint32_t settings = ctx.r3.u32, sizeAt = ctx.r7.u32, takenAt = ctx.r8.u32;
    const uint64_t which = ctx.r4.u64;
    uint32_t values = ctx.r5.u32, size = 0, result = 1;
    uint64_t taken = 0;
    GuestFrame frame(ctx, base, 128);
    for (uint32_t i = 0; i < kSettingCount; ++i)
    {
        const uint32_t setting = Load32(settings + kSettingList + i * 4);
        const auto Ask = [&](uint32_t function, auto... arguments) {
            return CallMethod(ctx, base, setting, function, arguments...);
        };
        // This one isn't in the message
        if ((which >> i & 1) == 0)
            continue;
        // Each value stands behind a number of 4 bytes
        const uint32_t itsSize = Ask(kGetSize) + 4;
        result = Ask(kTake, values + 4);
        // A value that makes no sense: the rest of the message isn't trusted either
        if (!True(result))
            break;
        if (True(Ask(kIsSetByValue)))
            Store32(setting + 40, Load32(setting + 40) | 1);
        values += itsSize;
        size += itsSize;
        taken |= uint64_t(1) << i;
    }
    Store32(sizeAt, size);
    Store64(takenAt, taken);
    return result;
})

// The state in which the map is loaded and voted on ("matchmaking prepare map"): says which state comes next.
//   In:  r3 state: the state of the lobby
//   Out: r3 = 0 back, 1 stay, 2 go to the state that was noted
H3_REPLACE_INT(823E95F0, life_cycle_voting_get_next, {
    const uint32_t manager = Load32(ctx.r3.u32 + 12), match = Load32(manager + 88), lobby = Load32(manager + 80);
    GuestFrame frame(ctx, base, 32);
    // What the leader of the match says: it begins, or it can't be (then the own group decides), or go on here
    switch (StepOf(match))
    {
    case kMatchBegins: return GoTo(ctx, base, manager, life_cycle::kInMatch, 0, 0);
    case kMatchGivenUp: LeaveMatch(ctx, base, lobby); [[fallthrough]];
    case kHostIsChosen: return NextByLobby(ctx, base, manager, lobby);
    default: return kBack;
    }
})

// The state in which the best host is looked for ("matchmaking select host"): says which state comes next.
//   In:  r3 state: the state of the lobby
//   Out: r3 = 0 back, 1 stay, 2 go to the state that was noted
H3_REPLACE_INT(823E7838, life_cycle_choosing_host_get_next, {
    const uint32_t manager = Load32(ctx.r3.u32 + 12), match = Load32(manager + 88), lobby = Load32(manager + 80);
    GuestFrame frame(ctx, base, 32);
    // As soon as there is a host, the map is prepared. If the match can't be, the own group decides
    switch (StepOf(match))
    {
    case kMatchBegins:
    case kHostIsChosen: return GoTo(ctx, base, manager, life_cycle::kMatchmakingPrepareMap, 0, 0);
    case kMatchGivenUp: LeaveMatch(ctx, base, lobby); [[fallthrough]];
    case 2: return NextByLobby(ctx, base, manager, lobby);
    default: return kBack;
    }
})

// Looks how far all consoles are with loading the match, while its players vote on it. Who can't load it is thrown out, or another match
// is chosen. When all have it and some seconds are over, the vote begins or ends.
//   In:  r3 state: the state of the lobby {.., +12 the manager, .., +40 (byte) steps that are done, .., +48 and +52 times}
//        r4 vote: {+0 how far it is, +4 how many percent are loaded, .., +12, +16 how many consoles vote, +20 how many matches failed,
//          +24 (byte) this one has failed}
H3_REPLACE_INT(823E9920, life_cycle_voting_update_loading, {
    // How far the vote is, and how far a console is with loading (0 is not begun, 3 it has the match)
    enum { kWaits = 0, kVotes = 1, kIsChosen = 3, kBegins = 5 };
    enum { kHasFailed = 1, kIsLoading = 2 };
    // Places in a session: whether a setting has a value (bit 0), and that value
    enum { kMapIsSet = 20528, kMap = 0x5034, kRulesAreSet = 31504, kChangedMapIsSet = 45176, kPlaylistIsSet = 420784, kPlaylist = 0x66BB4 };
    enum { kMapArrived = 1 << 7, kRulesArrived = 1 << 19 | 1 << 20 };  // settings with these numbers: the map; the rules and the changed map
    constexpr uint32_t kMemberSize = 280, kReason = 2, kMostFailed = 4, kSecondsToWait = 0x82808A2C;
    const uint32_t state = ctx.r3.u32, vote = ctx.r4.u32, manager = Load32(state + 12), session = Load32(manager + 88),
        members = session + 32;
    GuestFrame frame(ctx, base, 112);
    const auto IsSet = [&](uint32_t setting) { return (Load32(session + setting) & 1) != 0; };
    const bool knowsMatch = IsSet(kMapIsSet) && IsSet(kRulesAreSet) && IsSet(kChangedMapIsSet);
    const auto GiveUp = [&] { Call(ctx, base, matchmaking_give_match_up, state); };
    const auto ChooseOther = [&] { Store8(state + 40, Load8(state + 40) | 1); };
    // Only the host decides here
    if (!True(Call(ctx, base, session_is_host, session)))
        return ctx.r3.u32;
    // No match was chosen that can be played: try another one, four times at most
    if (!knowsMatch)
    {
        const uint32_t failed = Load32(vote + 20) + 1;
        if (int32_t(failed) >= int32_t(kMostFailed))
        {
            GiveUp();
            return ctx.r3.u32;
        }
        Store32(vote + 20, failed);
        ChooseOther();
        return ctx.r3.u32;
    }
    // Not all consoles have heard yet which map it is
    if (!True(Call(ctx, base, session_settings_have_arrived, session + kSettings, uint32_t(kMapArrived))))
    {
        Store32(vote + 4, 0);
        return ctx.r3.u32;
    }

    // Each console tells how far it is {.., +188 with which match, +192 how far, +196 how many percent}
    const uint32_t match = Load32((IsSet(kMapIsSet) ? session + kMap : 0) + 4);
    uint32_t haveFailed = 0, percent = 100;
    bool haveAll = true;
    ForEachMember(ctx, base, members, [&](uint32_t member) {
        const uint32_t its = members + member * kMemberSize, progress = Load32(its + 192);
        // It is still busy with another map
        if (Load32(its + 188) != match)
        {
            haveAll = false;
            percent = 0;
            return false;
        }
        if (progress == 0)
        {
            haveAll = false;
            percent = 0;
        }
        else if (progress == kHasFailed)
            haveFailed |= ShiftBit(member);
        else if (progress == kIsLoading)
        {
            haveAll = false;
            if (int32_t(percent) > int32_t(Load32(its + 196)))
                percent = Load32(its + 196);
        }
        return true;
    });
    if (haveFailed != 0)
    {
        if (Load8(vote + 24) == 0)
        {
            // The first time: try another match
            const uint32_t failed = Load32(vote + 20) + 1;
            if (int32_t(failed) >= int32_t(kMostFailed))
                GiveUp();
            else
            {
                Store32(vote + 20, failed);
                ChooseOther();
            }
            Store8(vote + 24, 1);
            Store8(manager + 39156, 1);
            return ctx.r3.u32;
        }
        // Then it is the consoles. If it is this one, nobody can play
        Store8(manager + 39157, 1);
        const auto Drop = [&](uint32_t member) { Call(ctx, base, session_host_drops_console, session, member, kReason); };
        if (const uint32_t self = Load32(session + 19092); (ShiftBit(self) & haveFailed) != 0)
        {
            Drop(self);
            GiveUp();
            return ctx.r3.u32;
        }
        ForEachMember(ctx, base, members, [&](uint32_t member) {
            if ((ShiftBit(member) & haveFailed) != 0)
                Drop(member);
            return true;
        });
        return ctx.r3.u32;
    }

    const uint32_t playlist = IsSet(kPlaylistIsSet) ? session + kPlaylist : 0;  // {.., +4 (byte) the players may vote}
    Store32(vote + 4, percent);
    if (!haveAll)
        return ctx.r3.u32;
    const uint32_t begun = Load32(state + 52);
    uint32_t isHeld = Load8(kClockIsHeld), heldTime = Load32(kHeldTime), now = heldTime;
    if (isHeld == 0)
    {
        now = Call(ctx, base, system_milliseconds);
        isHeld = Load8(kClockIsHeld);
        heldTime = Load32(kHeldTime);
    }
    if (!True(Call(ctx, base, session_settings_have_arrived, session + kSettings, uint32_t(kRulesArrived))))
    {
        Store32(vote + 4, 99);
        return ctx.r3.u32;
    }
    if (int32_t(now - begun) / 1000 <= int32_t(Load32(kSecondsToWait)))
        return ctx.r3.u32;
    const uint32_t time = isHeld != 0 ? heldTime : Call(ctx, base, system_milliseconds), before = Load32(vote);
    Store32(state + 48, time);
    if (before != kWaits)
        Store32(vote, kBegins);
    else if (Load8(playlist + 4) == 0 || int32_t(Load32(vote + 20)) >= 3)
        Store32(vote, kIsChosen);  // nothing to vote on
    else
    {
        const uint32_t consoles = Load32(session + 4552);
        Store32(vote, kVotes);
        Store32(vote + 12, 0);
        Store32(vote + 16, consoles);
    }
    return ctx.r3.u32;
})

// Describes a group that looks for a match: how many they are, who belongs together, how good they are. Tells why they can't play, if
// so.
//   In:  r3 session: the session of the group
//        r4 group: gets the description, 992 bytes
//   Out: r3 = 18: all is well; 2 no playlist, 3 not everybody knows which one, 4 its files aren't there yet, 8 too many players, 10 guests; other
//          numbers come from the called functions
H3_REPLACE_INT(8243CEB8, matchmaking_describe_group, {
    enum { kIsWell = 18, kNoPlaylist = 2, kOthersDoNotKnow = 3, kNoFiles = 4, kTooMany = 8 };
    constexpr uint32_t kGroupSize = 992, kMemberSize = 280, kPlaylist = 0x8315FC60, kFilesAreThere = 2;
    constexpr uint32_t kPlaylistIsSet = 420784, kPlaylistNumber = 420788;  // in the session: which playlist was chosen
    const uint32_t session = ctx.r3.u32, group = ctx.r4.u32, members = session + 32;
    GuestFrame frame(ctx, base, 64);
    const uint32_t reasonAt = frame.Address(0);
    Store32(reasonAt, 0);
    // Begin with everything 0
    Call(ctx, base, memory_fill, group, 0u, kGroupSize);
    const uint32_t playlist = Load32(kPlaylist);
    if (playlist == 0)
        return kNoPlaylist;
    if ((Load32(session + kPlaylistIsSet) & 1) == 0 || Load16(session + kPlaylistNumber) != Load16(playlist + 52))
        return kOthersDoNotKnow;
    if (Call(ctx, base, match_files_get_state) != kFilesAreThere)
        return kNoFiles;
    if (!True(Call(ctx, base, gathering_is_ready, members, playlist, reasonAt)))
        if (const uint32_t reason = Load32(reasonAt); reason != kIsWell)
            return reason;

    // What is played, and how many they are
    const uint32_t kind = Load32(playlist + 60);
    Store16(group, Load16(playlist + 52));
    Store8(group + 2, kind == 1 || kind == 3 ? 1 : 0);
    Store32(group + 4, Load32(session + 4552));
    Store32(group + 8, Load32(session + 4556));
    if (const uint32_t most = Call(ctx, base, playlist_get_most_players, playlist); int32_t(Load32(group + 4)) > int32_t(most))
        return kTooMany;
    // Each of these fills in a part, or tells why the group can't play
    for (PPCFunc* const Check : { gathering_split_parties, gathering_check_guests, gathering_compare_skills, gathering_check_quitters,
        gathering_choose_teams }) if (const uint32_t reason = Call(ctx, base, Check, members, playlist,
        group); reason != kIsWell) return reason;

    // How well each console can be reached from the internet: the worst of them counts (NAT: 1 open, 2 moderate, 3 strict)
    uint32_t highest = 0;
    ForEachMember(ctx, base, members, [&](uint32_t member) {
        if (const uint32_t its = Load32(members + member * kMemberSize + 232); int32_t(highest) <= int32_t(its))
            highest = its;
        return true;
    });
    Store32(group + 172, highest);
    // How many of them would be good hosts, and how good their connections are
    Call(ctx, base, session_measure_connections, members, 0u, group + 984, group + 988, 0u, group + 168);
    const uint32_t reason = Call(ctx, base, gathering_find_own_group, members, group);
    if (reason == kIsWell)
        Store8(group + 192, Load8(group + 192) | 8);
    return reason;
})

// Sends a console away that waits to join, if this wish is newer than what is known. The original only ever looks at the first one that
// waits, but as often as there are some.
//   In:  r3 address: the network address of the console
//        r4 number: (8 bytes) a number that is larger for a newer wish
H3_REPLACE_INT(82407C18, join_queue_refuse, {
    enum { kJoinsGroup = 1, kJoinsMatch = 3 };
    // the consoles that wait
    constexpr uint32_t kTarget = 0x8280A890, kWaitingCount = 0x8280A894, kWaiting = 0x8280A8A0, kWaitingSize = 2208;
    constexpr uint32_t kSessionsAreReady = 0x82F11308, kGroupSession = 0x82F11360, kMatchSession = 0x82F11368;
    constexpr uint32_t kReason = 10, kAddressSize = 56;
    const uint32_t address = ctx.r3.u32;
    const uint64_t number = ctx.r4.u64;
    GuestFrame frame(ctx, base, 64);
    const uint32_t target = Load32(kTarget);
    if (target != kJoinsGroup && target != kJoinsMatch)
        return ctx.r3.u32;
    const uint32_t session = Load8(kSessionsAreReady) != 0 ? Load32(target == kJoinsGroup ? kGroupSession : kMatchSession) : 0;
    if (session == 0)
        return ctx.r3.u32;
    // {.., +24 its number, .., +40 how many addresses, +44 the addresses}
    for (uint32_t i = 0; int32_t(i) < int32_t(Load32(kWaitingCount)); ++i)
        for (uint32_t k = 0; int32_t(k) < int32_t(Load32(kWaiting + 40)); ++k)
        {
            if (!True(Call(ctx, base, network_addresses_are_same_console, kWaiting + 44 + k * kAddressSize, address)))
                continue;
            if (number > Load64(kWaiting + 24))
            {
                // Off the list: the last one takes its place
                Call(ctx, base, session_send_join_refuse, session, kWaiting, kReason);
                Call(ctx, base, memory_copy, kWaiting, kWaiting + (Load32(kWaitingCount) - 1) * kWaitingSize, kWaitingSize);
                Store32(kWaitingCount, Load32(kWaitingCount) - 1);
            }
            return ctx.r3.u32;
        }
    return ctx.r3.u32;
})

// Reads the four matches on which the players can vote from a packet: the names of the rules and of the maps, and their checksums.
//   In:  r3 packet: {.., +8 how large it is, .., +20 (byte) something was wrong, +24 how many bits are read}
//        r4 matches: 108 bytes each: a number, a name with 32 letters, its checksum (20 bytes), and a second name with its checksum
//   Out: r3 = 1 if all is well
H3_REPLACE_INT(824138A8, session_value_vote_matches_read, {
    constexpr uint32_t kMatches = 4, kMatchSize = 108, kChecksumBits = 160;
    const uint32_t packet = ctx.r3.u32, matches = ctx.r4.u32;
    GuestFrame frame(ctx, base, 64);
    // Each match has two such pairs: name and checksum of the rules, then those of the map
    for (uint32_t match = matches; match != matches + kMatches * kMatchSize; match += kMatchSize)
    {
        // Read it from the message, each number with as many bits as it was written with
        Store32(match, Call(ctx, base, bitstream_read_bits, packet, 32u));
        for (const uint32_t name : { match + 4, match + 56 })
        {
            ReadName(ctx, base, packet, name);
            Call(ctx, base, bitstream_read_raw, packet, name + 32, kChecksumBits);
        }
    }
    return IsBroken(packet) ? 0 : 1;
})

// The other console tells which players of the match it knows. If one is missing or wrong, the exchange with it ends.
//   In:  r3 view: what is known about the other console {+4 which kind, .., +16 the match, .., +48 how far it is, .., +64 and +121
//          (byte) it is in use, .., +128 the players that it knows}
//        r4 known: one bit for each player that it knows
//        r5 ready: one bit for each player that is ready there
//        r6 ids: the players' names in the network, 8 bytes each
//   Out: r3 = 1 if the view is in use
H3_REPLACE_INT(823D79C8, view_take_player_acknowledge, {
    constexpr uint32_t kPlayers = 16, kPlayerSize = 160, kIsHost = 2, kReason = 8;
    const uint32_t view = ctx.r3.u32, both = ctx.r4.u32 & ctx.r5.u32, ids = ctx.r6.u32;
    if (Load32(view + 64) == 0 || Load8(view + 121) == 0)
        return 0;
    GuestFrame frame(ctx, base, 80);
    uint32_t agreed = 0;
    for (uint32_t i = 0; i < kPlayers; ++i)
    {
        if ((ShiftBit(i) & both) == 0)
            continue;
        // {the session, .., +148 of each player: which one, or -1 if there is none, .., +160 the number in the network}
        const uint32_t match = Load32(view + 16), player = match + i * kPlayerSize;
        if (Load32(player + 148) != kNone && Load64(ids + i * 8) == Load64(player + 160)
            && True(Call(ctx, base, session_player_matches, Load32(match), i, ids + i * 8)))
            agreed |= ShiftBit(i);
    }
    // As soon as it plays, it must know all of them
    if (int32_t(Load32(view + 48)) >= (Load32(view + 4) == kIsHost ? 5 : 3))
        if ((Call(ctx, base, simulation_get_players_in_match, Load32(view + 16)) & ~agreed) != 0)
            Call(ctx, base, simulation_view_give_up, view, kReason);
    Store32(view + 128, agreed);
    return 1;
})

// Notes that another console was told a change of a shared thing: in the packet, so that it can be sent again if it gets lost, and in
// the list of things that wait.
//   In:  r3 sender: the sender of shared things for one console {.., +10 (byte) no memory, .., +28 the packets that are under way, +32
//          the one that is being written, .., +44 for each thing 16 bytes, .., +16424 one bit for each that waits, .., +16564 how many
//          wait}
//        r4 the thing
//        r5 changes: one bit for each part of it
H3_REPLACE_INT(8241B070, thing_sender_note_change, {
    constexpr uint32_t kNetworkHeap = 0x828087A0, kNoteSize = 16, kWaitsForAnswer = 3;
    const uint32_t sender = ctx.r3.u32, thing = ctx.r4.u32, changes = ctx.r5.u32, index = thing & 0x3FF;
    GuestFrame frame(ctx, base, 48);
    // A note in the packet {the thing, +4 what was told, +8 a newer note about the same thing, +12 the next note of this packet}
    const uint32_t note = Call(ctx, base, heap_get_or_make_room, Load32(kNetworkHeap), kNoteSize);
    // Only with a note the change can be told again if the packet gets lost
    if (note != 0)
    {
        const uint32_t packet = Load32(sender + 32);
        Store32(note + 8, 0);
        Store32(note + 12, Load32(packet + 8));
        Store32(packet + 8, note);
        // The last packet under way that tells about the same thing gets to know it
        uint32_t older = 0;
        for (uint32_t other = Load32(sender + 28); other != 0; other = Load32(other + 12))
            for (uint32_t its = Load32(other + 8); its != 0; its = Load32(its + 12))
                if (Load32(its) == thing)
                {
                    older = its;
                    break;
                }
        if (older != 0)
            Store32(older + 8, note);
        Store32(note, thing);
        Store32(note + 4, changes);
        Store32(note + 8, 0);
    }
    else
        Store8(sender + 10, 1);

    // {.., +42 (2 bytes) how far it is, +44 the thing, +48 what still has to be told, +52 when it was told}
    const uint32_t waiting = sender + index * 16;
    const bool isHeld = Load8(kClockIsHeld) != 0;
    // These parts are told now
    Store32(waiting + 48, Load32(waiting + 48) & ~changes);
    const uint32_t time = isHeld ? Load32(kHeldTime) : Call(ctx, base, system_milliseconds);
    const uint32_t howFar = Load16(waiting + 42);
    Store32(waiting + 52, time);
    // Nothing is left to tell about it: it doesn't wait any more
    if (howFar == kWaitsForAnswer && Load32(waiting + 48) == 0)
    {
        Store32(sender + 16564, Load32(sender + 16564) - 1);
        const uint32_t bits = sender + 16424 + index / 64 * 8;
        Store64(bits, Load64(bits) & ~(uint64_t(1) << (index & 63)));
    }
    return time;
})

// Shows the present data in the pause menu, with the player's name in the color of the armor.
//   In:  r3 the menu
//        r4 time: is handed on
H3_REPLACE_INT(82498590, pause_menu_refresh, {
    constexpr uint32_t kUsers = 0x831402B8, kUserSize = 2512;
    const uint32_t menu = ctx.r3.u32, time = ctx.r4.u32;
    GuestFrame frame(ctx, base, 48);
    // Whose menu is it?
    const uint32_t controller = Call(ctx, base, widget_get_first_controller, menu);
    const uint32_t name = Call(ctx, base, widget_find_child, menu, widgets::kText, names::kPlayerName),
        color = Load32(kUsers + controller * kUserSize);
    Call(ctx, base, widget_refresh_inside, menu, time);
    // The name at the top
    if (name != 0)
        Call(ctx, base, widget_color_apply, name, color, 0u);
    // The lists of players, too. The pointers are kept three times, against damage
    const auto After = [&](uint32_t place) { return Call(ctx, base, triple_value_get, place); };
    for (uint32_t page = After(menu + 28); page != 0; page = After(page + 40))
        for (uint32_t part = Call(ctx, base, widget_find_child, page, widgets::kPicture, menu::kBaseColor); part != 0;)
        {
            Call(ctx, base, widget_color_apply, part, color, 0u);
            do
                part = Call(ctx, base, widget_find_child_by_type_second_list, part, widgets::kPicture);
            while (part != 0 && Load32(part + 64) != menu::kBaseColor);
        }
    return 0;
})

// Finds the command that stands in a text in angle brackets, and runs it. A command begins with a letter, or with one of / ? !, and
// after its name comes a space, a / or a >.
//   In:  r3 reader: {its functions, +4 how many commands there are, +8 the commands {its functions, its name}, +12 1: a command failed}
//        r4 text: the text from the bracket on, 2 bytes for each letter
//        r5 readAt: gets how much of the text belongs to the command
//        r6 to: where the command puts its own text
//        r7 room: how many letters fit there
//        r8 writtenAt: gets how many it has put there
//   Out: r3 = (bool) the command was found and has worked
H3_REPLACE_INT(8257FFD0, text_reader_run_command, {
    enum { kNoBreakSpace = 160 };
    const uint32_t reader = ctx.r3.u32, text = ctx.r4.u32, readAt = ctx.r5.u32, to = ctx.r6.u32, room = ctx.r7.u32,
        writtenAt = ctx.r8.u32;
    const uint64_t textAsGiven = ctx.r4.u64;
    GuestFrame frame(ctx, base, 96);
    // Begin with nothing found. After a failed command nothing else is tried
    Store32(readAt, 0);
    Store32(writtenAt, 0);
    if ((Load32(reader + 12) & 1) != 0)
        return 0;
    // Can a command begin with this letter?
    if (Call(ctx, base, game_iswalpha, uint32_t(Load16(text + 2))) == 0)
        if (const uint32_t first = Load16(text + 2); first != '/' && first != '?' && first != '!')
            return 0;

    for (uint32_t i = 0; int32_t(i) < int32_t(Load32(reader + 4)); ++i)
    {
        const auto Name = [&] { return Load32(Load32(Load32(reader + 8) + i * 4) + 4); };
        // Does the text begin with the name of this command? (Large and small letters count the same)
        const uint32_t length = Call(ctx, base, ustrlen, Name());
        if (Call(ctx, base, game_wcsnicmp, text, Name(), length) != 0)
            continue;
        // The name must end there: a space, or one of the two marks, has to follow
        const uint32_t behind = Load16(text + length * 2);
        if (behind != kNoBreakSpace && Call(ctx, base, game_iswspace, behind) == 0)
            if (const uint32_t mark = Load16(text + length * 2); mark != '/' && mark != '>')
                continue;
        // Run it: function +0. If it doesn't work, that is noted
        const uint32_t command = Load32(Load32(reader + 8) + i * 4);
        const uint32_t hasWorked
            = CallMethod(ctx, base, command, 0, h3::native::Whole{textAsGiven}, readAt, to, room, writtenAt);
        if (!True(hasWorked))
            Store32(reader + 12, Load32(reader + 12) | 1);
        return hasWorked;
    }
    return 0;
})
