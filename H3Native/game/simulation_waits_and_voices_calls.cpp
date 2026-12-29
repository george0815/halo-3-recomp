// The network while a game runs: what a console says about itself to the others, the connections of the simulation and when it begins or
// gives up, the ticks that wait to be played, and who may talk to whom.
//
// They call other functions of the game or change its memory, in the same order as the original.
// H3Native/README.md explains how to read these functions; names are guesses.

#include "objects/call_helpers.h"
#include "replace.h"
#include "types/network_names.h"
#include "types/simulation_kinds.h"
#include "types/variables_films.h"
#include "types/variables_levels.h"
#include "types/variables_network.h"
#include "types/variables_program.h"

#include <cstdint>

H3_GAME_FUNCTION(82080608, system_milliseconds);
H3_GAME_FUNCTION(82080618, game_in_progress);
H3_GAME_FUNCTION(82082070, csstrncpy);
H3_GAME_FUNCTION(820980E8, masked_entry_next);
H3_GAME_FUNCTION(8219C418, packed_state_release);
H3_GAME_FUNCTION(82278020, game_engine_teams_are_enemies);
H3_GAME_FUNCTION(82278638, rules_get_most_teams_on_map);
H3_GAME_FUNCTION(8239D5F8, player_name_is_from_list);
H3_GAME_FUNCTION(8239D7B8, player_name_choose_unused);
H3_GAME_FUNCTION(823A2F98, session_ready_setting_set);
H3_GAME_FUNCTION(823AF2C0, simulation_queue_add_game_event);
H3_GAME_FUNCTION(823B1740, session_set_film);
H3_GAME_FUNCTION(823B4BD0, session_give_players_teams);
H3_GAME_FUNCTION(823B5E68, name_choice_set);
H3_GAME_FUNCTION(823BD2C8, simulation_set_next_step);
H3_GAME_FUNCTION(823BD538, simulation_catch_up);
H3_GAME_FUNCTION(823BD908, simulation_get_steps_to_play);
H3_GAME_FUNCTION(823BE920, simulation_update_joining_view);
H3_GAME_FUNCTION(823BED30, simulation_view_begin_joining);
H3_GAME_FUNCTION(823BF4A8, simulation_find_view);
H3_GAME_FUNCTION(823BFB50, session_stop);
H3_GAME_FUNCTION(823BFBB0, simulation_set_wait_state);
H3_GAME_FUNCTION(823BFD00, simulation_wait_for_consoles_begin);
H3_GAME_FUNCTION(823BFD70, simulation_run_begin);
H3_GAME_FUNCTION(823C0B90, network_player_get_controller);
H3_GAME_FUNCTION(823C19B8, voice_get_rules_from_playlist);
H3_GAME_FUNCTION(823C1A80, voice_get_team_rules_from_playlist);
H3_GAME_FUNCTION(823C2700, voice_set_player_use);
H3_GAME_FUNCTION(823C28B0, microphone_send_pieces);
H3_GAME_FUNCTION(823C2F70, voice_get_playlist_rules);
H3_GAME_FUNCTION(823CAC90, bit_vector16_first_set_4524);
H3_GAME_FUNCTION(823CACE0, bit_vector16_next_set_4524);
H3_GAME_FUNCTION(823CEFB0, session_send_player_facts);
H3_GAME_FUNCTION(823D3B60, player_state_pack_control);
H3_GAME_FUNCTION(823D71E8, simulation_view_send);
H3_GAME_FUNCTION(823D72C0, simulation_view_fail);
H3_GAME_FUNCTION(823D7510, simulation_view_send_state);
H3_GAME_FUNCTION(823D7F60, simulation_view_update_state);
H3_GAME_FUNCTION(823D81F0, simulation_view_give_up);
H3_GAME_FUNCTION(823D8418, simulation_view_end_sending_state);
H3_GAME_FUNCTION(823D8C30, session_is_established_host);
H3_GAME_FUNCTION(823D8CA0, setting_may_be_asked_for);
H3_GAME_FUNCTION(8258E090, memory_copy);  // memcpy
H3_GAME_FUNCTION(8258E5C0, memory_fill);  // memset
H3_GAME_FUNCTION(8258F528, game_wcscmp);  // wcscmp

namespace
{
    using namespace h3::native::objects::call_helpers;
    namespace vars = h3::native::vars;  // this file has its own kVoicePlayers, so the names that it needs are taken one by one
    using vars::kClockIsHeld, vars::kFilm, vars::kGameGlobalsTag, vars::kLifeCycle, vars::kMainRequests, vars::kNetworkSettings,
        vars::kOwnReports, vars::kSavedGames, vars::kSimulation, vars::kVoiceEngine, vars::kVoices;
    namespace life_cycle = h3::native::life_cycle;
    namespace objects = h3::native::objects;
    namespace ppc = h3::native::cseries::ppc;
    namespace game_events = h3::native::game_events;
    using h3::native::Call;
    using h3::native::CallIndirect;
    using h3::native::GuestFrame;
    using h3::native::Whole;
    using objects::Load16;
    using objects::Load32;
    using objects::Load8;
    using objects::ShiftBit;
    using objects::Single;

    constexpr uint32_t kSessionState = 0x679F8, kSessionParts = 20232, kPeers = 32;  // in a session
    constexpr uint32_t kReport = 176, kReportBytes = 392, kReportCount = 4;          // for each player here
    constexpr uint32_t kHasBegun = 0x1F368, kIsAsked = 0x1F369, kPhase = 0x1F380;  // of the main loop
    constexpr uint32_t kVoicePlayers = 180, kVoicePlayerBytes = 36, kVoiceIsOn = 953;  // {id at -8, controller, .., +12 bits, .., +18 bits}
    constexpr uint32_t kPartIsAsked = 2;            // a bit of a session's part, at +40
    constexpr uint32_t kMostPlayers = 16;

    // The time in milliseconds
    uint32_t Milliseconds(PPCContext& ctx, uint8_t* base)
    {
        return Load8(kClockIsHeld) != 0 ? Load32(kClockIsHeld + 4) : Call(ctx, base, system_milliseconds);
    }
    // Does the simulation run or wait for its players: the states 3 to 6
    bool IsRunning(uint32_t simulation)
    {
        const uint32_t state = Load32(simulation + 8);
        return h3::native::simulation_world::IsSynchronous(state);
    }
    uint32_t CountOfBits(uint32_t bits) { return uint32_t(__builtin_popcount(bits)); }
    // Lets a part of the session ask the host for what was written into it
    void AskForPart(PPCContext& ctx, uint8_t* base, uint32_t part)
    {
        const uint32_t bits = Load32(part + 40), functions = Load32(part);
        Store32(part + 40, bits | kPartIsAsked);
        CallIndirect(ctx, base, Load32(functions + 4), part);
    }
    // How many ticks lie ready in the queue without something to wait for
    int32_t TicksReady(uint32_t simulation)
    {
        const uint32_t count = Load32(simulation + 5028);
        if (count == 0 || Load32(simulation + 5032) == count)
            return int32_t(count);
        int32_t ready = 0;
        for (uint32_t tick = Load32(simulation + 5036); tick != 0 && Load32(tick) == 0; tick = Load32(tick + 5316))
            ++ready;
        return ready;
    }
}

// Keeps two parts of a session right: the variant that is played (an empty one if the present one isn't confirmed in time), and the name of
// the player here that comes first in the alphabet.
//   In:  r3 the session
// (name unconfirmed)
H3_REPLACE_INT(823B4100, session_update_variant_and_name, {
    constexpr uint32_t kVariantPart = 0x30000 + 784, kNamePart = 0x60000 + 10612;
    constexpr uint32_t kVariantBytes = 536, kNameBytes = 64;
    constexpr uint32_t kSince = kOwnReports + 2428, kConfirmed = kOwnReports + 1892;  // since when it isn't confirmed; the confirmed one
    const uint32_t session = ctx.r3.u32, parts = session + kSessionParts;
    GuestFrame frame(ctx, base, 688);
    // First: is the variant confirmed? A part of the session is there when bit 0 of its +40 is set
    const uint32_t bestName = frame.Address(16), noVariant = frame.Address(80);
    if (const uint32_t part = parts + kVariantPart; (Load32(part + 40) & 1) != 0)
    {
        const uint32_t variant = part + 44, kind = Load32(variant);
        bool isFine = kind == 0 || kind == 6;
        // Not confirmed: is it the one that was confirmed last, or is there still time?
        if (const uint32_t since = Load32(kSince); !isFine && since != kNone)
        {
            const int32_t elapsed = int32_t(Milliseconds(ctx, base) - since);
            uint32_t same = 0;
            while (same < kVariantBytes && Load8(variant + same) == Load8(kConfirmed + same))
                ++same;
            isFine = same == kVariantBytes || elapsed < int32_t(Load32(kNetworkSettings + 916));
        }
        // Too late: an empty variant takes its place, and the time begins again
        if (!isFine)
        {
            Call(ctx, base, memory_fill, noVariant, 0u, kVariantBytes);
            Store32(noVariant, 0);
            Store32(noVariant + 12, 1);
            Store32(noVariant + 528, kNone);
            Call(ctx, base, session_set_film, noVariant);
            Store32(kSince, Milliseconds(ctx, base));
        }
    }

    // Which name comes first
    const auto Compare = [](uint32_t a, uint32_t b) {
        for (;; ++a, ++b)
        {
            const int32_t letter = Load8(a), difference = letter - int32_t(Load8(b));
            if (letter == 0 || difference != 0)
                return difference;
        }
    };
    for (uint32_t i = 0; i < kNameBytes; i += 4)
        Store32(bestName + i, 0);
    uint32_t best = 0;
    for (uint32_t i = 0; i < kReportCount; ++i)
    {
        const uint32_t report = kOwnReports + kReport + i * kReportBytes, name = report + 292;
        // 1: this player is here
        if (Load32(report) == 1 && Load8(name) != 0 && (best == 0 || Compare(name, best) < 0))
            best = name;
    }
    if (best != 0)
        Call(ctx, base, csstrncpy, bestName, best, kNameBytes);

    // If that is another one than the session's, set it (as the host) or ask for it
    const uint32_t part = parts + kNamePart;
    if ((Load32(part + 40) & 1) != 0 && Compare(bestName, part + 44) == 0)
        return ctx.r3.u32;
    const uint32_t state = Load32(Load32(part + 12) + kSessionState);
    if (state >= 6 && state <= 9)
        Call(ctx, base, name_choice_set, part, bestName);
    else if (True(Call(ctx, base, setting_may_be_asked_for, part)))
    {
        Call(ctx, base, memory_copy, part + 108, bestName, kNameBytes);
        AskForPart(ctx, base, part);
    }
    return ctx.r3.u32;
})

// Sends what this console says about one of its players again, if the last time is long enough ago.
//   In:  r3 the session; r4 which player
// (name unconfirmed)
H3_REPLACE_INT(823B4450, session_send_player_report, {
    const uint32_t session = ctx.r3.u32, which = ctx.r4.u32, report = kOwnReports + kReport + which * kReportBytes;
    GuestFrame frame(ctx, base, 288);
    const uint32_t copy = frame.Address(0), sessionNumber = Load32(session + 16);
    // The team that the player wished for: that is over when the teams are fixed, or when the player is in it
    if (const uint32_t team = Load32(report + 364); team != kNone)
    {
        const uint32_t parts = session + kSessionParts, peers = session + kPeers;
        bool isOver = false;
        if ((Load32(parts + 11272) & 1) != 0)
        {
            const uint32_t options = Load8(parts + 11276) != 0 ? parts + 11280 : 0;
            isOver = (Load8(options + 260) & 1) == 0;
        }
        else
            isOver = true;
        if (!isOver)
        {
            const uint32_t player = Load32(peers + (Load32(peers + 19060) * 70 + which + 75) * 4);
            isOver = player == kNone || Load32(peers + player * 312 + 4792) == team;
        }
        // Forget the wish; the number at +288 grows with each change, so that the others notice it
        if (isOver)
        {
            const uint32_t changes = Load32(report + 288);
            Store32(report + 364, kNone);
            Store32(report + 288, changes + 1);
        }
    }
    const uint32_t sentAt = report + (sessionNumber + 92) * 4, sent = Load32(sentAt);
    // Not too often
    if (int32_t(Milliseconds(ctx, base) - sent) < int32_t(Load32(kNetworkSettings + 912)))
        return ctx.r3.u32;
    // What is sent: 200 bytes about the player, with the wished team in them
    Call(ctx, base, memory_copy, copy, report + 16, 200u);
    if (const uint32_t team = Load32(report + 364); team != kNone && sessionNumber == Load32(report + 360))
        Store8(copy + 75, team);
    if (True(Call(ctx, base, session_send_player_facts, session, which, Load32(report + 288), Load32(report + 12), copy,
        Load32(report + 356)))) Store32(sentAt, Milliseconds(ctx, base));
    return ctx.r3.u32;
})

// The host gives all players names that differ, and puts them into teams when the options changed.
//   In:  r3 the session
// (name unconfirmed)
H3_REPLACE_INT(823B4610, session_update_player_names_and_teams, {
    constexpr uint32_t kOffline = kMainRequests + 120;
    constexpr uint32_t kPlayersAt = 4528, kPlayerBytes = 312;       // {.., +32 the wished name, .., +96 bits, .., +232 the given name}
    constexpr uint32_t kNameBytes = 32, kLetters = 16;
    constexpr uint32_t kNamesFor = kOwnReports + 2456;                 // for each session: for which players the names are
    constexpr uint32_t kHadTeams = kOwnReports + 2468, kHadChoice = kOwnReports + 2471, kTeams = kOwnReports + 2476;
    const uint32_t session = ctx.r3.u32;
    GuestFrame frame(ctx, base, 240);
    const uint32_t names = frame.Address(16);
    // Only with the map's own tags, and not while a game begins or ends
    const uint32_t globals = Load32(kGameGlobalsTag), handle = globals != 0 ? Load32(globals + 416) : kNone;
    const uint32_t tag = handle != kNone ? TagData(handle) : 0, state = Load32(session + kSessionState);
    if (tag == 0 || int32_t(Load32(tag)) <= 0 || (state >= 7 && state <= 9) || Load32(kOffline) != 0)
        return ctx.r3.u32;
    const uint32_t parts = session + kSessionParts, number = Load32(session + 16);
    uint32_t options = 0;
    if ((Load32(parts + 11272) & 1) != 0 && Load8(parts + 11276) != 0)
        options = parts + 11280;

    bool isNew = false;
    if (Load32(kNamesFor + number * 4) != Load32(session + 40))
    {
        const uint32_t peers = session + kPeers;
        const auto Player = [&](uint32_t i) { return peers + kPlayersAt + i * kPlayerBytes; };
        const auto First = [&] { return Call(ctx, base, bit_vector16_first_set_4524, peers); };
        const auto Next = [&](uint32_t i) { return Call(ctx, base, bit_vector16_next_set_4524, peers, i); };
        const auto Clear = [](uint32_t text) {
            for (uint32_t i = 0; i < kNameBytes; i += 4)
                Store32(text + i, 0);
        };
        const auto IsSame = [&](uint32_t a, uint32_t b) { return Call(ctx, base, game_wcscmp, a, b) == 0; };
        for (uint32_t i = 0; i < kMostPlayers; ++i)
            Store32(names + i * 4, 0);
        isNew = true;
        bool isChanged = false;

        // The names that are given already
        for (uint32_t i = First(); i != kNone; i = Next(i))
        {
            const uint32_t given = Player(i) + 232;
            if (Load16(Player(i) + 32) == 0)
                Clear(given);
            else if (Load16(given) != 0)
                Store32(names + i * 4, given);
        }
        // Can a player have the wished name? Not a guest of another player, nor when somebody has it already
        const auto IsFree = [&](uint32_t player) {
            if (const uint32_t bits = Load16(player + 96); (bits & 0xF) == 9 && (bits & 0xC0) != 0)
                return true;
            for (uint32_t i = First(); i != kNone; i = Next(i))
                if (const uint32_t other = Load32(names + i * 4); other != 0 && IsSame(player + 32, other))
                    return false;
            return true;
        };
        const auto Give = [&](uint32_t player) {
            Clear(player + 232);
            for (uint32_t i = 0; i <= kLetters; ++i)
            {
                const uint32_t letter = Load16(player + 32 + i * 2);
                Store16(player + 232 + i * 2, letter);
                if (letter == 0)
                    break;
            }
        };
        // Makes up a name that nobody has
        const auto MakeUp = [&](uint32_t given) { Call(ctx, base, player_name_choose_unused, given, kLetters, kLetters, names); };

        // Those who have another name than they wish
        for (uint32_t i = First(); i != kNone; i = Next(i))
        {
            const uint32_t player = Player(i), given = player + 232;
            if (Load16(given) == 0 || IsSame(player + 32, given))
                continue;
            if (IsFree(player))
            {
                Give(player);
                isChanged = true;
            }
            else if (!True(Call(ctx, base, player_name_is_from_list, given)))
            {
                MakeUp(given);
                isChanged = true;
            }
            Store32(names + i * 4, given);
        }
        // Those who have none
        for (uint32_t i = First(); i != kNone; i = Next(i))
        {
            const uint32_t player = Player(i), given = player + 232;
            if (Load16(player + 32) == 0 || Load16(given) != 0)
                continue;
            if (IsFree(player))
                Give(player);
            else
                MakeUp(given);
            isChanged = true;
            Store32(names + i * 4, given);
        }
        if (isChanged)
        {
            const uint32_t changes = Load32(peers + 8), playerChanges = Load32(peers + 19064);
            Store32(peers + 8, changes + 1);
            Store32(peers + 19064, playerChanges + 1);
        }
        Store32(kNamesFor + number * 4, Load32(session + 40));
    }

    // Are there teams, may the players choose them, and how many are there?
    if (Load32(session + 20) != 1)
        return ctx.r3.u32;
    uint32_t hasTeams = 0, mayChoose = 1, teams = 8;
    if (options != 0)
    {
        hasTeams = Load8(options + 260) & 1;
        mayChoose = 0;
        if ((Load32(parts + 296) & 1) != 0)
        {
            teams = Call(ctx, base, rules_get_most_teams_on_map, options, Load32(parts + 304));
            if (teams == 0 && hasTeams != 0)
                return ctx.r3.u32;
        }
    }
    const uint32_t had = Load8(kHadTeams + number);
    if (!isNew && had == hasTeams && Load8(kHadChoice + number) == mayChoose && Load32(kTeams + number * 4) == teams)
        return ctx.r3.u32;
    Call(ctx, base, session_give_players_teams, session, hasTeams, had, mayChoose, teams);
    Store8(kHadTeams + number, hasTeams);
    Store8(kHadChoice + number, mayChoose);
    Store32(kTeams + number * 4, teams);
    return ctx.r3.u32;
})

// The host sets a part of the session that is one number, if it isn't that already.
//   In:  r3 the part; r4 where the number is
//   Out: r3 = 1 if it is set, 0 if this console isn't the host
// (name unconfirmed)
H3_REPLACE_INT(823B5BF0, session_part_set_number, {
    const uint32_t part = ctx.r3.u32, value = ctx.r4.u32;
    GuestFrame frame(ctx, base, 32);
    if (!True(Call(ctx, base, session_is_established_host, part)))
        return 0;
    // Is it that already?
    if (Load32(part + 44) == Load32(value) && (Load32(part + 40) & 1) != 0)
        return 1;
    const uint32_t bits = Load32(part + 40);
    Store32(part + 44, Load32(value));
    Store32(part + 40, bits | 1);
    for (uint32_t i = 0; i < 16; i += 4)
        Store32(part + 24 + i, 0);  // nobody has got it yet
    // Tell the part that it has changed, so that it is sent
    CallMethod(ctx, base, part, 0);
    return 1;
})

// Takes the note that the game ends here out of the queue of ticks, if it is the next one.
//   In:  r3 the simulation {.., +5016 the tick, .., +5028 how many wait, .., +5036 the first, +5040 the last}
// (name unconfirmed)
H3_REPLACE_INT(823BD028, simulation_take_end_of_game, {
    constexpr uint32_t kIsEnd = 1;                      // a kind of entry {kind, .., +5308 why, +5312 a tick, +5316 next}
    constexpr uint32_t kQueueMemory = 0x8280877C + 36;  // the memory for entries {functions.., +4 how many are used}
    constexpr uint32_t kWhy = kFilm + 0x10214;          // for the game: why it ends
    const uint32_t simulation = ctx.r3.u32;
    GuestFrame frame(ctx, base, 64);
    const uint32_t sizeAt = frame.Address(0);
    if (int32_t(Load32(simulation + 5028)) <= 0)
        return ctx.r3.u32;
    const uint32_t entry = Load32(simulation + 5036);
    if (Load32(entry) != kIsEnd)
        return ctx.r3.u32;
    const uint32_t why = Load32(entry + 5308), tick = Load32(entry + 5312), last = Load32(simulation + 5040);
    Store32(simulation + 5036, Load32(entry + 5316));
    if (last == entry)
        Store32(simulation + 5040, 0);
    // Give its memory back
    uint32_t memory = Load32(Load32(kQueueMemory));
    if (!True(CallMethod(ctx, base, memory, 4, entry, sizeAt)))
        Store32(sizeAt, kNone);
    const uint32_t memories = Load32(kQueueMemory);
    memory = Load32(memories);
    CallMethod(ctx, base, memory, 0, entry, kNone);
    Store32(memories + 4, Load32(memories + 4) - 1);
    Store32(simulation + 5028, Load32(simulation + 5028) - 1);
    if (tick != kNone)
        Store32(simulation + 5016, tick);
    Store32(kWhy, why);
    Store8(kSimulation + 2, 1);
    return ctx.r3.u32;
})

// Tells the session once that this console's simulation is ready.
//   In:  r3 the simulation {.., +48 1 when it is told, +49 how}; r4 a byte: how
// (name unconfirmed)
H3_REPLACE_INT(823BD140, simulation_tell_ready, {
    constexpr uint32_t kReadyPart = 0x60000 + 30616;
    const uint32_t simulation = ctx.r3.u32, how = ctx.r4.u32;
    GuestFrame frame(ctx, base, 48);
    const uint32_t value = frame.Address(0);
    // Only once
    if (Load8(simulation + 48) != 0)
        return ctx.r3.u32;
    Store8(value + 1, how);
    Store8(value, 1);
    // The host sets the part of the session itself; everybody else asks the host for it
    const uint32_t part = Load32(kLifeCycle + 88) + kReadyPart;
    if (True(Call(ctx, base, session_is_established_host, part)))
        Call(ctx, base, session_ready_setting_set, part, value);
    else if (True(Call(ctx, base, setting_may_be_asked_for, part)))
    {
        Store16(part + 46, Load16(value));
        AskForPart(ctx, base, part);
    }
    // Remember it
    Store8(simulation + 48, 1);
    Store8(simulation + 49, how);
    return ctx.r3.u32;
})

// How many ticks can the simulation play now?
//   In:  r3 the simulation {.., +8 how it works with other consoles (see simulation_kinds.h), .., +36 1 while it is active}; r4 where to say
//        whether it must keep up with somebody else, or 0; r5 where to put how many ticks there are at all, or 0
//   Out: r3 = how many
// (name unconfirmed)
H3_REPLACE_INT(823BD380, simulation_get_ticks_to_play, {
    constexpr int32_t kAny = 0x7FFFFFFF;
    namespace world = h3::native::simulation_world;
    const uint32_t simulation = ctx.r3.u32, mustKeepUpAt = ctx.r4.u32, allAt = ctx.r5.u32;
    GuestFrame frame(ctx, base, 48);
    int32_t ticks = 0, all = 0;
    bool mustKeepUp = false;
    if (Load8(simulation + 36) != 0)
    {
        ticks = all = kAny;
        // As many as there are controls of all consoles for
        const auto Allowed = [&] { return int32_t(Call(ctx, base, simulation_get_steps_to_play, simulation)); };
        const uint32_t kind = Load32(simulation + 8);
        if (kind < world::kLocal || kind > world::kDistributedClient)
            return std::nullopt;
        // Where all consoles calculate the match together, the host waits for the controls of all. In a film, too, but it also can't play
        // more than has been read from the film
        if (kind == world::kSynchronousHost)
            ticks = Allowed();
        else if (kind == world::kFilmHost)
        {
            const int32_t allowed = Allowed();
            all = TicksReady(simulation);
            ticks = all > allowed ? allowed : all;
        }
        else if (world::RepeatsSteps(kind) && kind != world::kFilmHost)
        {
            ticks = all = TicksReady(simulation);
            mustKeepUp = kind != world::kLocalFilm;
        }
    }
    // Those who follow somebody else play all that has arrived
    if (allAt != 0)
        Store32(allAt, uint32_t(all));
    if (mustKeepUpAt != 0)
        Store8(mustKeepUpAt, mustKeepUp ? 1 : 0);
    return uint32_t(ticks);
})

// The host sends a tick, with the controls of all players, to every console that plays along.
//   In:  r3 the simulation; r4 the tick (5288 bytes); r5 12 more bytes {bits, .., the numbers of what it needs}
// (name unconfirmed)
H3_REPLACE_INT(823BDA30, simulation_send_tick, {
    constexpr uint32_t kTickBytes = 5288, kMessageBytes = 5300, kFrameBytes = 5472;
    constexpr uint32_t kTickMessage = 38, kPlays = 5;  // a kind of message, and a state of a console
    const uint32_t simulation = ctx.r3.u32, tick = ctx.r4.u32, extra = ctx.r5.u32;
    GuestFrame frame(ctx, base, kFrameBytes);
    const uint32_t iterator = frame.Address(0), consoleAt = frame.Address(12), message = frame.Address(16);
    // Without the bit 2, the message says "nothing more" instead
    uint32_t more[3] = {2u << 16, 0, 0};
    if ((Load16(extra) & 4) != 0)
        for (uint32_t i = 0; i < 3; ++i)
            more[i] = Load32(extra + i * 4);
    Store32(iterator, 4);
    Store32(iterator + 4, 0);
    while (True(Call(ctx, base, masked_entry_next, simulation, iterator, consoleAt)))
    {
        const uint32_t console = Load32(consoleAt);
        if (Load32(console + 48) != kPlays)
            continue;
        Call(ctx, base, memory_fill, message, 0u, kMessageBytes);
        Call(ctx, base, memory_copy, message, tick, kTickBytes);
        for (uint32_t i = 0; i < 3; ++i)
            Store32(message + kTickBytes + i * 4, more[i]);
        Call(ctx, base, simulation_view_send, console, kTickMessage, kMessageBytes, message, 0u);
    }
    return ctx.r3.u32;
})

// Notes for all other consoles how the units of players move, so that it is sent to them.
//   In:  r3 the simulation {.., +2708 16 players, 144 bytes each {the unit's number, +4 the unit}}; r4 for which players, one bit each;
//        r5 their controls, 124 bytes each
// (name unconfirmed)
H3_REPLACE_INT(823BDF98, simulation_note_player_motions, {
    constexpr uint32_t kControlBytes = 124, kUnitBytes = 144, kUnits = 2708;
    constexpr uint32_t kMotionBytes = 76, kMotions = 16664;  // for each console {.., +16 which are new, .., +24 the motions}
    const uint32_t simulation = ctx.r3.u32, which = ctx.r4.u32, controls = ctx.r5.u32;
    GuestFrame frame(ctx, base, 192);
    const uint32_t consoleAt = frame.Address(0), iterator = frame.Address(8), motion = frame.Address(16);
    for (uint32_t i = 0; i < kMostPlayers; ++i)
    {
        const uint32_t unit = simulation + kUnits + i * kUnitBytes;
        // Has this player a unit, and is it one of the wished ones?
        if (Load32(unit) == kNone || (which >> i & 1) == 0)
            continue;
        Call(ctx, base, player_state_pack_control, controls + i * kControlBytes, Load32(unit + 4), motion);
        const uint32_t place = Load32(unit) + 16;
        Store32(iterator, 16);
        Store32(iterator + 4, 0);
        // Note it for each other console; a bit says that it is new
        while (True(Call(ctx, base, masked_entry_next, simulation, iterator, consoleAt)))
        {
            const uint32_t motions = Load32(Load32(consoleAt) + 12) + kMotions;
            if (motions == 0)
                continue;
            Call(ctx, base, memory_copy, motions + 24 + place * kMotionBytes, motion, kMotionBytes);
            Store32(motions + 16, Load32(motions + 16) | ShiftBit(place));
        }
    }
    return ctx.r3.u32;
})

// Begins the simulation again, or asks the main loop for that when it runs.
//   In:  r3 the simulation
// (name unconfirmed)
H3_REPLACE_INT(823BE090, simulation_restart, {
    const uint32_t simulation = ctx.r3.u32;
    GuestFrame frame(ctx, base, 16);
    // While the game runs, the main loop does it at a better moment
    if (IsRunning(simulation) && Load8(kSavedGames + kHasBegun) == 0)
    {
        Store8(kSavedGames + kIsAsked, 1);
        return ctx.r3.u32;
    }
    // Alone there is nobody to wait for: begin at once
    if (const uint32_t kind = Load32(simulation + 8); kind == h3::native::simulation_world::kLocal || kind == h3::native::simulation_world::kLocalFilm)
    {
        Call(ctx, base, simulation_wait_for_consoles_begin, simulation, 0u);
        Call(ctx, base, simulation_run_begin, simulation);
    }
    else
        // Otherwise wait for all others first
        Call(ctx, base, simulation_wait_for_consoles_begin, simulation, Load32(Load32(simulation) + 28));
    return ctx.r3.u32;
})

// While the simulation waits for the other consoles: looks which of them are ready, ends the connections of those that take too long, and
// begins when enough are there.
//   In:  r3 the simulation {the players, .., +20 which console this is, .., +28 since when it waits, +32 which ones take part}
// (name unconfirmed)
H3_REPLACE_INT(823BE188, simulation_wait_for_consoles, {
    constexpr uint32_t kSeveralTimes = 4;
    const uint32_t simulation = ctx.r3.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 144);
    const uint32_t since = Load32(simulation + 28), expected = Load32(Load32(simulation) + 28);
    const int32_t elapsed = int32_t(Milliseconds(ctx, base) - since);
    // Which other consoles are there, for which must it wait, and which are settled: they have everything, or it went wrong?
    uint32_t present = 0, waiting = 0, settled = 0;
    const auto Console = [&](uint32_t which) { return Call(ctx, base, simulation_find_view, simulation, which); };
    for (uint32_t i = 0; i < kMostPlayers; ++i)
    {
        const uint32_t bit = 1u << i;
        if ((bit & expected) == 0 || i == Load32(simulation + 20))
            continue;
        const uint32_t console = Console(i);
        present |= bit;
        if (console == 0 || Load32(console + 44) != 0)
            continue;
        // Not connected as a player yet: begin with that
        if (Load32(console + 64) == 0 || Load8(console + 121) == 0)
            Call(ctx, base, simulation_view_begin_joining, simulation, console);
        // It takes part: has it got everything?
        else if ((Load32(simulation + 32) & bit) != 0)
        {
            if (Call(ctx, base, simulation_update_joining_view, simulation, console) == 0)
                waiting |= bit;
            else
                settled |= bit;
        }
    }
    bool isLate = elapsed >= int32_t(Load32(kNetworkSettings + 1100));
    const uint32_t missing = Load32(simulation + 32) & ~settled & present;

    // Are few enough missing, after some time?
    bool isEnough = false;
    if (elapsed >= int32_t(Load32(kNetworkSettings + 1096)))
    {
        const double part = Single(Single(double(CountOfBits(missing))) / Single(double(CountOfBits(expected))));
        isEnough = Single(part - Real(kNetworkSettings + 1112)) < Real(kAlmostNothing);
    }
    if (IsRunning(simulation))
    {
        // Then it can't go on without them, but ends the connections of those that take too long
        const bool endsAll = elapsed >= int32_t(Load32(kNetworkSettings + 1092) * kSeveralTimes);
        isEnough = false;
        if (!endsAll)
            isLate = false;
        for (uint32_t i = 0; i < kMostPlayers; ++i)
        {
            const uint32_t bit = 1u << i;
            if ((bit & present) == 0 || (bit & waiting) == 0)
                continue;
            const uint32_t console = Console(i), heard = Load32(console + 148);
            const int32_t longest = int32_t(Load32(kNetworkSettings + 1092));
            if (heard == kNone)
                continue;
            if (int32_t(Milliseconds(ctx, base) - heard) > longest || endsAll)
                Call(ctx, base, simulation_view_fail, console);
        }
    }
    // Go on waiting
    if (missing != 0 && !isLate && !isEnough)
        return ctx.r3.u32;
    if (IsRunning(simulation))
        Call(ctx, base, simulation_queue_add_game_event, game_events::kNobodyIsNew);
    const uint32_t isActive = Load8(simulation + 36);
    Store32(simulation + 56, 0);
    // Begin: catch up with what was missed, or start with the right step
    if (isActive == 0)
        Call(ctx, base, simulation_set_next_step, simulation, Load32(simulation + 40), 1u);
    else
        Call(ctx, base, simulation_catch_up, simulation, 0u);
    Call(ctx, base, simulation_set_wait_state, simulation, 4u);
    Store32(simulation + 28, 0);
    return ctx.r3.u32;
})

// Begins with those consoles that joined while the game runs, and lets go of those with a fault.
//   In:  r3 the simulation
// (name unconfirmed)
H3_REPLACE_INT(823BE590, simulation_restart_joined_consoles, {
    constexpr uint32_t kIsConnected = 2, kFault = 7;  // a state of a console, and why it goes
    const uint32_t simulation = ctx.r3.u32;
    GuestFrame frame(ctx, base, 48);
    const uint32_t consoleAt = frame.Address(0), iterator = frame.Address(8);
    Store32(iterator, kNone);
    Store32(iterator + 4, 0);
    while (True(Call(ctx, base, masked_entry_next, simulation, iterator, consoleAt)))
    {
        const uint32_t console = Load32(consoleAt);
        if (Load32(console + 44) != 0 || int32_t(Load32(console + 48)) <= int32_t(kIsConnected))
            continue;
        // A number below 0: something went wrong with it
        const uint32_t attempt = Load32(console + 52);
        if (int32_t(attempt) < 0)
        {
            Call(ctx, base, simulation_view_give_up, console, kFault);
            continue;
        }
        // Back to "connected"; then it gets the state of the game
        Store32(console + 48, kIsConnected);
        Store32(console + 52, attempt);
        Call(ctx, base, simulation_view_send_state, console);
        Call(ctx, base, simulation_view_update_state, console);
    }
    return ctx.r3.u32;
})

// While this console joins a game: goes on with the host, or stops when the host doesn't answer for too long.
//   In:  r3 the simulation
// (name unconfirmed)
H3_REPLACE_INT(823BE7A0, simulation_wait_for_host, {
    constexpr uint32_t kIsHost = 10, kPlays = 5, kIsReady = 44;  // a kind of console, a state, and a kind of message
    const uint32_t simulation = ctx.r3.u32;
    GuestFrame frame(ctx, base, 64);
    const uint32_t hostAt = frame.Address(0), iterator = frame.Address(8);
    Store32(hostAt, 0);
    Store32(iterator, kIsHost);
    Store32(iterator + 4, 0);
    Call(ctx, base, masked_entry_next, simulation, iterator, hostAt);
    const uint32_t host = Load32(hostAt);
    bool stops = host == 0;
    if (!stops)
    {
        if (Load8(host + 124) != 0)
        {
            Call(ctx, base, simulation_run_begin, simulation);  // it is there: begin
            return ctx.r3.u32;
        }
        const auto Since = [&](uint32_t time) { return int32_t(Milliseconds(ctx, base) - time); };
        int32_t elapsed = 0;
        if (const uint32_t state = Load32(simulation + 8); h3::native::simulation_world::IsDistributed(state))
            elapsed = Since(Load32(simulation + 28));
        else if (Load32(host + 156) == kNone)
        {
            // How long has this console waited for an answer?
            const uint32_t asked = Load32(host + 152);
            elapsed = Since(asked != kNone ? asked : Load32(simulation + 28));
        }
        else
        {
            // The host plays already: tell it when the state has arrived here
            if (Load32(host + 160) == kPlays)
            {
                const uint32_t phase = Load32(kSavedGames + kPhase);
                switch (phase)
                {
                case 0:
                    Call(ctx, base, simulation_view_end_sending_state, host);
                    Call(ctx, base, simulation_view_send, host, kIsReady, 0u, 0u, 0u);
                    break;
                case 1:
                case 2:
                    break;
                default:
                    stops = true;
                    break;
                }
            }
        }
        stops |= elapsed >= int32_t(Load32(kNetworkSettings + 1092));
    }
    if (stops)
        Call(ctx, base, session_stop, simulation);
    return ctx.r3.u32;
})

// Finds the console with an address among those that the simulation knows.
//   In:  r3 the simulation; r4 the address, 6 bytes
//   Out: r3 = the console, or 0
// (name unconfirmed)
H3_REPLACE_INT(823BF538, simulation_find_console, {
    constexpr uint32_t kAnyKind = 20, kAddressBytes = 6;
    const uint32_t simulation = ctx.r3.u32, address = ctx.r4.u32;
    GuestFrame frame(ctx, base, 48);
    const uint32_t consoleAt = frame.Address(0), iterator = frame.Address(16);
    // Go through all of them, and compare the 6 bytes
    Store32(iterator, kAnyKind);
    Store32(iterator + 4, 0);
    while (True(Call(ctx, base, masked_entry_next, simulation, iterator, consoleAt)))
    {
        const uint32_t console = Load32(consoleAt);
        // How many bytes at the beginning are the same?
        uint32_t same = 0;
        while (same < kAddressBytes && Load8(console + 24 + same) == Load8(address + same))
            ++same;
        if (same == kAddressBytes)
            // All six: this is the one
            return console;
    }
    return 0;
})

// Sets in which state the wait of the simulation is, and counts how long and how often it waited.
//   In:  r3 the simulation {.., +24 the state, +28 since when, .., +56 how often, +60 when it began, .., +68 how long}; r4 the new state
// (name unconfirmed)
H3_REPLACE_INT(823BFBB0, simulation_set_wait_state, {
    enum { kWaits = 3, kRuns = 4 };
    constexpr uint32_t kWaitingRoom = kSavedGames + 0x20000 - 3224;
    const uint32_t simulation = ctx.r3.u32, state = ctx.r4.u32;
    GuestFrame frame(ctx, base, 32);
    // It doesn't run any more
    if (state != kRuns)
    {
        Call(ctx, base, simulation_catch_up, simulation, 0u);
        if (Load8(simulation + 36) != 0)
            Store8(simulation + 36, 0);
    }
    const uint32_t before = Load32(simulation + 24);
    // It ran until now: note when the waiting began
    if (before == kRuns)
    {
        ctx.r3.u64 = Milliseconds(ctx, base);  // (stays in r3, like the other one below)
        Store32(simulation + 60, ctx.r3.u32);
    }
    // It waited: add that to the time, unless this console only follows others
    else if (before == kWaits)
    {
        if (const uint32_t kind = Load32(simulation + 8); !h3::native::simulation_world::IsClient(kind))
        {
            const uint32_t since = Load32(simulation + 28);
            ctx.r3.u64 = Milliseconds(ctx, base);
            Store32(simulation + 68, Load32(simulation + 68) - since + ctx.r3.u32);
        }
        if (state != kRuns)
            Store32(simulation + 56, Load32(simulation + 56) + 1);
    }
    // The waiting is over: forget the wish to begin again, and let go of the memory with the state
    if (state != kWaits)
    {
        if (Load8(kSavedGames + kIsAsked) != 0)
            Store8(kSavedGames + kIsAsked, 0);
        if (Load8(kSavedGames + kHasBegun) != 0)
            Call(ctx, base, packed_state_release, kWaitingRoom);
    }
    Store32(simulation + 24, state);
    return ctx.r3.u32;
})

// Does a player speak now?
//   In:  r3 which player
//   Out: r3 = 1 if so
// (name unconfirmed)
H3_REPLACE_INT(823C02F0, voice_player_speaks, {
    constexpr uint32_t kIsHere = 2;
    constexpr uint64_t kRemotePlayer = uint64_t(0x5F77E57F) << 33;  // with a player's number: the name of one on another console
    const uint32_t player = ctx.r3.u32;
    GuestFrame frame(ctx, base, 16);
    if (Load8(kVoices + kVoiceIsOn) == 0)
        return 0;
    // A player at this console: ask by the controller
    if ((Load8(kVoices + kVoicePlayers + 12 + player * kVoicePlayerBytes) & kIsHere) != 0)
    {
        const uint32_t controller = Call(ctx, base, network_player_get_controller, player);
        if (controller == kNone || Load8(kVoiceEngine + 4) == 0)
            return 0;
        const uint32_t speech = Load32(kVoiceEngine);
        return CallMethod(ctx, base, speech, 56, controller) != 0 ? 1 : 0;
    }
    // Somebody else: ask by the name that the system knows them by
    if (Load8(kVoiceEngine + 4) == 0)
        return 0;
    const uint32_t speech = Load32(kVoiceEngine);
    const Whole name{kRemotePlayer | uint64_t(int64_t(int32_t(player)))};
    return CallMethod(ctx, base, speech, 60, name) != 0 ? 1 : 0;
})

// Can one player hear another one, as the rules of the game say?
//   In:  r3 and r4 the players
//   Out: r3 = 1 if so
// (name unconfirmed)
H3_REPLACE_INT(823C0748, voice_players_can_hear, {
    const uint32_t first = ctx.r3.u32, second = ctx.r4.u32;
    GuestFrame frame(ctx, base, 16);
    // The player's number in the game, or -1
    const auto InGame = [](uint32_t player) {
        const uint32_t record = kVoices + kVoicePlayers + player * kVoicePlayerBytes;
        return Load8(kVoices + kVoiceIsOn) != 0 && (Load8(record + 12) & 1) != 0 ? Load32(record - 8) : kNone;
    };
    const uint32_t a = InGame(first), b = InGame(second);
    if (a == kNone || b == kNone)
        return 0;
    // The rules are asked whether they forbid it
    return True(Call(ctx, base, game_engine_teams_are_enemies, a, b)) ? 0 : 1;
})

// Takes what the players here have said since the last time, and sends it on.
// (name unconfirmed)
H3_REPLACE_INT(823C13B8, voice_send_own, {
    constexpr uint32_t kIsHere = 2, kMaySpeak = 8;
    constexpr uint32_t kNothingYet = 0x8000000A, kMostBytes = 100;
    GuestFrame frame(ctx, base, 208);
    const uint32_t bytesAt = frame.Address(0), packetsAt = frame.Address(4), buffer = frame.Address(16);
    for (uint32_t i = 0; i < kMostPlayers; ++i)
    {
        const uint32_t record = kVoices + kVoicePlayers + i * kVoicePlayerBytes, bits = Load8(record + 12);
        // Only players at this console who may speak
        if ((bits & kIsHere) == 0 || (bits & kMaySpeak) == 0)
            continue;
        const uint32_t controller = Load8(kVoices + kVoiceIsOn) != 0 ? Load32(record) : kNone;
        if (Load8(kVoiceEngine + 4) == 0)
            continue;
        // Is there something from this controller?
        uint32_t speech = Load32(kVoiceEngine);
        const uint32_t ready = CallMethod(ctx, base, speech, 72);
        // One bit for each controller that has something
        if ((ready & ShiftBit(controller)) == 0)
            continue;
        Store32(packetsAt, 0);
        if (Load8(kVoiceEngine + 4) == 0)
            continue;
        speech = Load32(kVoiceEngine);
        Store32(bytesAt, kMostBytes);
        const uint32_t answer = CallMethod(ctx, base, speech, 76, controller, buffer, bytesAt, packetsAt);
        // Send it in pieces
        if (answer != kNothingYet && int32_t(answer) >= 0)
            Call(ctx, base, microphone_send_pieces, controller, buffer, Load32(bytesAt), Load32(packetsAt));
    }
    return ctx.r3.u32;
})

// Lets the system listen to a player's microphone, or not any more.
//   In:  r3 which player
// (name unconfirmed)
H3_REPLACE_INT(823C18D8, voice_update_player, {
    constexpr uint32_t kHasMicrophone = 1, kIsSilent = 2, kMayNotSpeak = 4, kListens = 8;
    const uint32_t player = ctx.r3.u32, record = kVoices + kVoicePlayers + player * kVoicePlayerBytes;
    GuestFrame frame(ctx, base, 32);
    uint32_t bits = 0;
    // What is known about the player: is there a microphone, and has anybody silenced them?
    if (Load8(kVoices + kVoiceIsOn) != 0 && (Load8(record + 12) & 1) != 0)
        bits = Load16(record + 18);
    const bool may = (bits & kHasMicrophone) != 0 && (bits & (kIsSilent | kMayNotSpeak)) == 0;
    // Tell the system, and remember it
    const bool listens = True(Call(ctx, base, voice_set_player_use, player, may ? 1u : 0u)) && may;
    Store8(record + 12, listens ? Load8(record + 12) | kListens : Load8(record + 12) & ~kListens);
    return ctx.r3.u32;
})

// Chooses who may speak with whom, for the state that the sessions are in: 0 nobody, 1 as the game's rules say, 3 all, and so on.
// (name unconfirmed)
H3_REPLACE_INT(823C1B20, voice_choose_rules, {
    constexpr uint32_t kRules = kVoices + 16;
    enum { kNobody = 0, kAsInGame = 1, kAll = 3, kFriends = 4 };
    GuestFrame frame(ctx, base, 32);
    const uint32_t choice = frame.Address(0);
    const uint32_t state = Load8(kLifeCycle) != 0 ? Load32(kLifeCycle + life_cycle::kState) : 0;
    const auto Plays = [&] { return True(Call(ctx, base, game_in_progress)); };
    uint32_t rules = kNobody;
    // Before a game and while the console looks for one everybody may speak with everybody
    switch (state)
    {
    case life_cycle::kPreGame:
    case life_cycle::kStartGame:
    case life_cycle::kEndGameWriteStats:
    case life_cycle::kMatchmakingStart:
    case life_cycle::kMatchmakingFindMatchClient:
    case life_cycle::kMatchmakingFindMatch:
    case life_cycle::kMatchmakingFindAndAssembleMatch:
    case life_cycle::kMatchmakingAssembleMatch:
    case life_cycle::kMatchmakingArbitration:
    case life_cycle::kMatchmakingSelectHost:
        rules = kAll;
        break;
    case life_cycle::kInGame:
        rules = Plays() ? kAsInGame : kAll;
        break;
    // Matchmaking: the playlist says who may speak
    case life_cycle::kMatchmakingPrepareMap:
        rules = Call(ctx, base, voice_get_rules_from_playlist);
        break;
    case life_cycle::kInMatch:
        rules = Plays() ? Call(ctx, base, voice_get_team_rules_from_playlist) : Call(ctx, base, voice_get_rules_from_playlist);
        break;
    case life_cycle::kEndMatchWriteStats:
        rules = Call(ctx, base, voice_get_team_rules_from_playlist);
        break;
    case life_cycle::kPostMatch:
        // As the playlist says after a game
        if (True(Call(ctx, base, voice_get_playlist_rules, choice)))
        {
            const uint32_t after = Load32(choice + 8);
            rules = after <= 1 ? kAll : after == 2 ? kFriends : kNobody;
        }
        break;
    default:
        break;
    }
    // Everything else: nobody
    Store32(kRules, rules);
    return ctx.r3.u32;
})
