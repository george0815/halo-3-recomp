// Functions for matches of infection (zombies turn the other players into zombies), and for cleaning up when a level or a part of it is
// left.
//
// They call other functions of the game or change its memory, in the same order as the original.
// H3Native/README.md explains how to read these functions; names are guesses.

#include "game/game_state_layout.h"
#include "game/match_engine.h"
#include "game/match_news.h"
#include "game/screen_marks.h"
#include "objects/call_helpers.h"
#include "replace.h"
#include "types/simulation_kinds.h"
#include "types/variables_drawing.h"
#include "types/variables_matches.h"
#include "types/variables_objects.h"

#include <algorithm>
#include <bit>
#include <cmath>
#include <cstdint>
#include <utility>

namespace simulation = h3::native::simulation;  // how this console works together with others

H3_GAME_FUNCTION(82085528, datum_delete);
H3_GAME_FUNCTION(8208D430, crt_sort);
H3_GAME_FUNCTION(820A7970, players_iterator_next_active);
H3_GAME_FUNCTION(820D04C8, data_next_handle);
H3_GAME_FUNCTION(820E2B70, object_set_velocities_and_wake);
H3_GAME_FUNCTION(820F6048, game_engine_get_state);
H3_GAME_FUNCTION(820FC560, object_delete);
H3_GAME_FUNCTION(82103118, object_iterator_next);
H3_GAME_FUNCTION(821109A0, objects_remove_forge_parts);
H3_GAME_FUNCTION(82129C18, object_get_relative_velocities);
H3_GAME_FUNCTION(82133240, keyed_record_store);
H3_GAME_FUNCTION(821BBA50, object_restart_body);
H3_GAME_FUNCTION(821EC7B0, data_next_index);
H3_GAME_FUNCTION(82206E50, player_get_score_for_limit);
H3_GAME_FUNCTION(822085C8, engine_round_counts);
H3_GAME_FUNCTION(82208668, game_engine_get_round_index);
H3_GAME_FUNCTION(82208758, round_end);
H3_GAME_FUNCTION(82208C38, player_add_points);
H3_GAME_FUNCTION(82209EF0, player_has_no_lives);
H3_GAME_FUNCTION(82244BB8, statistics_add);
H3_GAME_FUNCTION(82266A50, player_traits_copy);
H3_GAME_FUNCTION(82277C80, give_medal);
H3_GAME_FUNCTION(8227B730, match_players_may_spawn_bits);
H3_GAME_FUNCTION(82286040, offset_list_unlink);
H3_GAME_FUNCTION(8229B5E8, points_add_to_player);
H3_GAME_FUNCTION(8229E4A8, leaders_get);
H3_GAME_FUNCTION(822E11E0, match_draw_player_marks);
H3_GAME_FUNCTION(822E1798, match_update_player);
H3_GAME_FUNCTION(822E1C60, match_player_killed);
H3_GAME_FUNCTION(822EF180, juggernaut_prepare_goals);
H3_GAME_FUNCTION(822EF208, juggernaut_choose_next_goal);
H3_GAME_FUNCTION(822EF358, juggernaut_find_active_goal);
H3_GAME_FUNCTION(822EF510, areas_find_goals_of_juggernaut);
H3_GAME_FUNCTION(822F3CA0, infection_choose_zombies);
H3_GAME_FUNCTION(822F3E48, player_is_zombie);
H3_GAME_FUNCTION(822F3EB8, player_is_human);
H3_GAME_FUNCTION(822F3F28, infection_set_zombie);
H3_GAME_FUNCTION(822F3FE8, infection_send_new_zombie);
H3_GAME_FUNCTION(822F4088, infection_note_zombie_teams);
H3_GAME_FUNCTION(822F4170, infection_end_round);
H3_GAME_FUNCTION(822F42D0, infection_count_humans);
H3_GAME_FUNCTION(822F43B8, infection_get_last_human);
H3_GAME_FUNCTION(822F4490, match_get_round_seconds);
H3_GAME_FUNCTION(822F44F0, infection_count_first_zombies);
H3_GAME_FUNCTION(822F45F0, infection_reward_last_human);
H3_GAME_FUNCTION(822F4658, infection_find_winner);
H3_GAME_FUNCTION(822F4AC8, push_limit_speed);
H3_GAME_FUNCTION(822FE9B8, game_area_is_on);
H3_GAME_FUNCTION(82351E38, player_is_in_area);
H3_GAME_FUNCTION(82351ED0, area_show);
H3_GAME_FUNCTION(82364010, recycling_clear);
H3_GAME_FUNCTION(823A97C0, engine_state_note_change);
H3_GAME_FUNCTION(823A9A60, game_rules_note_change);
H3_GAME_FUNCTION(823A9FD8, player_rules_changed);
H3_GAME_FUNCTION(8258E5C0, memory_fill);  // memset

namespace
{
    using namespace h3::native::objects::call_helpers;
    namespace match_news = h3::native::game::match_news;
    using h3::native::game::EngineOfMatch;
    using namespace h3::native::vars;
    namespace objects = h3::native::objects;
    namespace tls = h3::native::game::tls;  // the list of each thread: where the parts of the game's state are
    namespace marks = h3::native::game::marks;  // what is where in a mark on the screen
    namespace ppc = h3::native::cseries::ppc;
    using h3::native::Call;
    using h3::native::CallIndirect;
    using h3::native::GuestFrame;
    using objects::Load16;
    using objects::Load32;
    using objects::Load8;
    using objects::ShiftBit;
    using objects::Single;
    using objects::TlsSlot;

    // Where the addresses of some of the game's tables are in the thread's list

    // Places in the game's memory
    constexpr uint32_t kQuarter = 0x82033BC0;  // 0.25
    // the last entry in the list of the game's parts: here the function to call when a part of the level is left
    constexpr uint32_t kLastSystem = 0x8203A918;
    constexpr uint32_t kCompareFirstZombies = 0x822F47B0;  // infection_compare_players: which of two players should rather be a zombie
    constexpr uint32_t kWidgetKinds = 0x8273E328;  // for each kind of small thing, its functions
    constexpr uint32_t kInfectionRules = 0x828C43D8;  // the settings of infection
}

// Prepares a round of infection: chooses the first zombies, notes which teams have zombies, and switches on a safe place if the settings
// have them.
//   Out: r3 = always 1
H3_REPLACE_INT(822F23C8, infection_begin_round, {
    GuestFrame frame(ctx, base, 64);
    // +433 is the kind of safe place: 0 none, 1 one after the other, 2 by chance
    if (Load8(Load32(kInfectionRules) + 433) != 0)
        Call(ctx, base, juggernaut_prepare_goals, TlsSlot(ctx, tls::kGameEngineGlobals) + 0xE198, 0u, 4096u);
    Store8(TlsSlot(ctx, tls::kGameEngineGlobals) + 59096, 0);
    // Only the host decides, the others are told
    if (Load8(TlsSlot(ctx, kGame) + 20) == simulation::kClient)
        return 1;
    const uint32_t round = Call(ctx, base, game_engine_get_round_index);
    // A later round: the zombies are known already, only tell everybody
    if (round != 0 && Load8(Load32(kInfectionRules) + 434) != 3)
    {
        Store32(frame.Address(12), kNone);
        Store32(frame.Address(8), kNone);
        Store32(frame.Address(4), TlsSlot(ctx, kPlayers));
        while (True(Call(ctx, base, players_iterator_next_active, frame.Address(0))))
        {
            const uint32_t player = Load32(frame.Address(8));
            const uint32_t isZombie = Call(ctx, base, player_is_zombie, player);
            if (True(isZombie))
                Call(ctx, base, infection_send_new_zombie, player, 1u);
        }
    }
    else
    {
        // Otherwise choose them now
        Store16(TlsSlot(ctx, tls::kGameEngineGlobals) + 57740, 0);
        const uint32_t wanted = Call(ctx, base, infection_count_first_zombies);
        Call(ctx, base, infection_choose_zombies, wanted);
        Store16(TlsSlot(ctx, tls::kGameEngineGlobals) + 57742, Load16(TlsSlot(ctx, tls::kGameEngineGlobals) + 57740));
        Call(ctx, base, engine_state_note_change, 192u);
    }
    Call(ctx, base, infection_note_zombie_teams);
    const uint32_t safePlaceKind = Load8(Load32(kInfectionRules) + 433);
    // Which place is the first one, and when it moves (+436 are the seconds)
    if (Signed8(safePlaceKind) == 0)
        return 1;
    Call(ctx, base, juggernaut_choose_next_goal, TlsSlot(ctx, tls::kGameEngineGlobals) + 0xE198, ((Signed8(safePlaceKind) - 2) != 0
        ? 1u : 0u));
    Store32(TlsSlot(ctx, tls::kGameEngineGlobals) + 57744,
        SignedShort(TlsSlot(ctx, kGameTime) + 4) * SignedShort(Load32(kInfectionRules) + 436));
    Call(ctx, base, engine_state_note_change, 512u);
    return 1;
})

// Decides who are the first zombies of the next round. The settings can say: the winners, the losers, the same ones again, or by chance.
//   In:  r3 engine: the rules
//        r4 moment: what has happened; only number 3 matters: the round is over
//   Out: r3 = a leftover
// (name unconfirmed)
H3_REPLACE_INT(822F2670, infection_choose_next_zombies, {
    constexpr uint32_t kRoundIsOver = 3;
    // The setting: who begins as a zombie in the next round. 3 and more: decided when the round begins, by chance
    enum NextZombies : int32_t { kWinners = 0, kInTurn = 1, kTheSame = 2 };
    // In the state of the match, one bit for each player: who is a zombie now, and who was one from the beginning of the round
    constexpr uint32_t kZombies = 57740, kFirstZombies = 57742;
    constexpr uint32_t kZombiesHaveChanged = 64, kFirstZombiesHaveChanged = 128;  // what the other consoles are told
    const uint32_t moment = ctx.r4.u32;
    GuestFrame frame(ctx, base, 224);
    if (Load8(TlsSlot(ctx, kGame) + 20) == simulation::kClient || moment != kRoundIsOver)
        return 0;
    const auto Match = [&](uint32_t offset) { return TlsSlot(ctx, tls::kGameEngineGlobals) + offset; };
    const auto WantedZombies = [&] { return int32_t(Call(ctx, base, infection_count_first_zombies)); };
    // The players in the order of their points in this round {their handles (4 bytes each), .., +120 (2 bytes) how many}
    const uint32_t list = frame.Address(0);
    Call(ctx, base, leaders_get, list, 0u);
    const auto Player = [&](int32_t i) { return Load32(list + uint32_t(i) * 4); };

    int32_t begin = 0, wanted = 0;
    const int32_t setting = int32_t(Signed8(Load8(Load32(kInfectionRules) + 434)));
    if (setting == kWinners)
    {
        // Those at the top of the list
        Store16(Match(kFirstZombies), 0);
        Store16(Match(kZombies), 0);
        wanted = WantedZombies();
    }
    else if (setting == kInTurn)
    {
        // Sort it by how much the players should be a zombie (kCompareFirstZombies), and begin with the first one who
        // was not among the first zombies. But don't reach into those who are still human
        wanted = WantedZombies();
        const int32_t count = int32_t(SignedShort(list + 120));
        Call(ctx, base, crt_sort, list, uint32_t(count), 4u, kCompareFirstZombies);
        const auto WasFirstZombie = [&](uint32_t player) { return (ShiftBit(player & 0xFFFF) & Load16(Match(kFirstZombies))) != 0; };
        while (begin < count && WasFirstZombie(Player(begin)))
            ++begin;
        int32_t firstHuman = 0;
        while (firstHuman < count && !True(Call(ctx, base, player_is_human, Player(firstHuman))))
            ++firstHuman;
        begin = std::max(std::min(begin, firstHuman - wanted), 0);
    }
    else if (setting == kTheSame)
    {
        Store16(Match(kZombies), Load16(Match(kFirstZombies)));
        return Call(ctx, base, engine_state_note_change, kZombiesHaveChanged);
    }
    else
        return 0;

    Store16(Match(kFirstZombies), 0);
    for (int32_t i = begin; i < begin + wanted; ++i)
        Store16(Match(kFirstZombies), Load16(Match(kFirstZombies)) | ShiftBit(Player(i) & 0xFFFF));
    Store16(Match(kZombies), Load16(Match(kFirstZombies)));
    return Call(ctx, base, engine_state_note_change, kZombiesHaveChanged | kFirstZombiesHaveChanged);
})

// Says whether a kind of goal is used in this match: all except the kinds 11 and 12.
//   In:  r4 the kind
//   Out: r3 = 1 or 0
// (name unconfirmed)
H3_REPLACE_INT(822F28E8, infection_can_use_goal, {
    const uint32_t kind = ctx.r4.u32;
    if (kind != 11 && kind != 12)
        return 1;
    return 0;
})

// Makes the mark over the place that is safe from zombies. The zombies themselves don't see it.
//   In:  r3 engine: the rules
//        r4 screen: which part of the screen, or kNone
//        r5 ownPlayer: the player whose view it is
//   Out: r3 = a leftover
H3_REPLACE_INT(822F2908, infection_draw_safe_place_mark, {
    const uint32_t engine = ctx.r3.u32, screen = ctx.r4.u32, ownPlayer = ctx.r5.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 80);
    const uint32_t mark = frame.Address(0);
    const uint32_t player = screen != kNone ? Load32(TlsSlot(ctx, tls::kPlayerMappingGlobals) + (screen + 46) * 4) : kNone;
    // First the marks over the players, as in every kind of match
    Call(ctx, base, match_draw_player_marks, engine, screen, ownPlayer);
    if (True(Call(ctx, base, player_is_zombie, player)))
        return ctx.r3.u32;
    const uint32_t foundActiveGoal = Call(ctx, base, juggernaut_find_active_goal, TlsSlot(ctx, tls::kGameEngineGlobals) + 0xE198);
    if (foundActiveGoal == 0)
        return 0;
    Store32(mark + marks::kObject, 0);
    Store32(mark + marks::kKind, marks::kThingOrPlace);
    Store32(mark + marks::kPicture, marks::kGoal);
    Store32(mark + marks::kWhose, marks::kOwn);
    Store32(mark + marks::kBits, 1);
    StoreFloat(mark + marks::kHowClear, Real(kOne));
    Store16(mark + marks::kLetters, 0);
    Copy(mark + marks::kPlace, foundActiveGoal + 64, 12);  // its middle
    marks::ShowMark(ctx, base, screen, mark);
    return ctx.r3.u32;
})

// Prepares a new player: not a zombie, not in the safe place, and no points for the time.
//   In:  r3 engine: the kind of game
//        r4 the player
//   Out: r3 = nothing of use
H3_REPLACE_INT(822F2A10, infection_player_enter, {
    const uint32_t engine = ctx.r3.u32, player = ctx.r4.u32;
    GuestFrame frame(ctx, base, 48);
    if (Load8(TlsSlot(ctx, kGame) + 20) == simulation::kClient)
        return engine;
    // Three facts of the match are changed, each of which the other consoles must hear about: the zombies (+57740), who is in
    // the safe place (+57750), and the points
    Call(ctx, base, infection_set_zombie, player, 0u, 0u);
    Store16(TlsSlot(ctx, tls::kGameEngineGlobals) + 57750,
        uint32_t(Load16(TlsSlot(ctx, tls::kGameEngineGlobals) + 57750)) & ~ShiftBit(uint32_t(uint16_t(player))));
    Call(ctx, base, engine_state_note_change, 256u);
    const uint32_t state = Call(ctx, base, game_engine_get_state);
    if (state == 0)
        return 0;
    // 52 bytes for each player: +16 the seconds as a human, +18 the infections, +20 the killed zombies
    Store16(uint32_t(uint16_t(player)) * 52 + state + 16, 0);
    Call(ctx, base, game_rules_note_change, ShiftBit(uint32_t(uint16_t(player))));
    Store16(uint32_t(uint16_t(player)) * 52 + state + 18, 0);
    Call(ctx, base, game_rules_note_change, ShiftBit(uint32_t(uint16_t(player))));
    Store16(uint32_t(uint16_t(player)) * 52 + state + 20, 0);
    return Call(ctx, base, game_rules_note_change, ShiftBit(uint32_t(uint16_t(player))));
})

// Sends the news that a match of infection begins, to one player.
//   In:  r3 engine: the kind of game
//        r4 player: who shall hear it
//   Out: r3 = nothing of use
H3_REPLACE_INT(822F2AE8, infection_event_send, {
    const uint32_t engine = ctx.r3.u32, player = ctx.r4.u32;
    GuestFrame frame(ctx, base, 48);
    if (Load8(TlsSlot(ctx, kGame) + 20) == simulation::kClient)
        return engine;
    // "Infection begins"
    return match_news::Send(ctx, base, frame.Address(0),
        { .kind = match_news::kInfection, .which = match_news::infection::kBegins, .listener = player });
})

// A player leaves the match. If it was a human, the time as a human is written down.
//   In:  r3 engine: the kind of game
//        r4 the player
//   Out: r3 = nothing of use
H3_REPLACE_INT(822F2B70, infection_player_leave, {
    const uint32_t engine = ctx.r3.u32, player = ctx.r4.u32;
    GuestFrame frame(ctx, base, 16);
    if (Load8(TlsSlot(ctx, kGame) + 20) == simulation::kClient)
        return engine;
    // For zombies it was written down when they became one
    const uint32_t isHuman = Call(ctx, base, player_is_human, player);
    if (!True(isHuman))
        return isHuman;
    // Once for the statistics (number 50) and once for the points of the match (8 is the time as a human)
    Call(ctx, base, statistics_add, uint32_t(uint16_t(player)), kNone, 50u, Call(ctx, base, match_get_round_seconds));
    const uint32_t seconds = Call(ctx, base, match_get_round_seconds), state = Call(ctx, base, game_engine_get_state);
    return Call(ctx, base, points_add_to_player, state, player, 8u, Signed16(seconds), kNone, 0u);
})

// A player has got another handle: it takes over everything that was noted about the old one.
//   In:  r4 oldPlayer: the player so far
//        r5 newPlayer: the player from now on
//   Out: r3 = a leftover
H3_REPLACE_INT(822F2C10, infection_replace_player, {
    // In the state of the match, one bit for each player
    constexpr uint32_t kFirstZombies = 57742, kInSafePlace = 57750, kZombies = 57740;
    constexpr uint32_t kChanges = 64 | 128 | 256;  // what the other consoles are told: all three have changed
    const uint32_t oldBit = ShiftBit(ctx.r4.u32 & 0xFFFF), newBit = ShiftBit(ctx.r5.u32 & 0xFFFF);
    // On a client all this comes from the host
    if (Load8(TlsSlot(ctx, kGame) + 20) == simulation::kClient)
        return 0;
    for (const uint32_t which : {kFirstZombies, kInSafePlace, kZombies})
    {
        const uint32_t word = TlsSlot(ctx, tls::kGameEngineGlobals) + which, bits = Load16(word);
        Store16(word, (bits & oldBit) != 0 ? bits | newBit : bits & ~newBit);
    }
    return Call(ctx, base, engine_state_note_change, kChanges);
})

// Does nothing.
H3_REPLACE_INT(822F2CE4, unused_function_822f2ce4, {
    return ctx.r3.u32;
})

// A player comes into the world: the counted kills begin at 0, and the team is noted as a team with or without zombies.
//   In:  r3 engine: the kind of game
//        r4 the player
//   Out: r3 = nothing of use
H3_REPLACE_INT(822F2CE8, infection_player_spawn, {
    const uint32_t engine = ctx.r3.u32, player = ctx.r4.u32;
    GuestFrame frame(ctx, base, 32);
    // How many humans this player has infected in a row, and how many zombies killed in a row
    Store32(((uint32_t(uint16_t(player)) + 0x3996) << 2) + TlsSlot(ctx, tls::kGameEngineGlobals), 0);
    Store32(((uint32_t(uint16_t(player)) + 0x39A6) << 2) + TlsSlot(ctx, tls::kGameEngineGlobals), 0);
    if (Load8(TlsSlot(ctx, kGame) + 20) == simulation::kClient)
        return engine;
    const uint32_t isZombie = Call(ctx, base, player_is_zombie, player);
    const uint32_t team = Load32(TlsElement(ctx, kPlayers, player, 880) + 312);
    const uint32_t teamBit = ShiftBit(team);
    // +57748 has a bit for each team with zombies. Is it right already?
    if (uint32_t(uint8_t(isZombie)) == (((uint32_t(Load16(TlsSlot(ctx, tls::kGameEngineGlobals) + 57748)) & teamBit) != 0 ? 1u : 0u)))
        return isZombie;
    const uint32_t zombieTeams = Load16(TlsSlot(ctx, tls::kGameEngineGlobals) + 57748);
    if (True(isZombie))
    {
        Store16(TlsSlot(ctx, tls::kGameEngineGlobals) + 57748, zombieTeams | teamBit);
        return Call(ctx, base, engine_state_note_change, 1024u);
    }
    Store16(TlsSlot(ctx, tls::kGameEngineGlobals) + 57748, zombieTeams & ~teamBit);
    return Call(ctx, base, engine_state_note_change, 1024u);
})

// Gives a player the special abilities from the settings: for zombies, for the first zombies, for the last human, and for those in the
// safe place.
//   In:  r3 engine: the rules
//        r4 the player
//        r5 traits: where the abilities go
//   Out: r3 = a leftover
H3_REPLACE_INT(822F2DD0, infection_get_player_traits, {
    const uint32_t engine = ctx.r3.u32, player = ctx.r4.u32, traits = ctx.r5.u32;
    constexpr uint32_t kZombie = 444, kFirstZombie = 472, kInSafePlace = 500, kLastHuman = 528;  // abilities in the rules of this kind of match
    constexpr uint32_t kMultiplayer = 2, kSafePlaces = 0xE198, kFirstZombies = 57742;
    GuestFrame frame(ctx, base, 48);
    if (Load32(TlsSlot(ctx, kGame) + 16) != kMultiplayer)
        return engine;
    const auto Give = [&](uint32_t which) { return Call(ctx, base, player_traits_copy, traits, Load32(kInfectionRules) + which, 0u); };
    // Where is this player, and what are they?
    const uint32_t safePlace = Call(ctx, base, juggernaut_find_active_goal, TlsSlot(ctx, tls::kGameEngineGlobals) + kSafePlaces);
    const uint32_t firstZombies = Load16(TlsSlot(ctx, tls::kGameEngineGlobals) + kFirstZombies);
    const uint32_t lastHuman = Call(ctx, base, infection_get_last_human);
    const bool isSafe = safePlace != 0 && True(Call(ctx, base, player_is_in_area, player, safePlace));
    uint32_t answer = Call(ctx, base, player_is_zombie, player);
    // A zombie, and more for those who were one from the start
    if (True(answer))
    {
        answer = Give(kZombie);
        return (firstZombies & ShiftBit(player & 0xFFFF)) != 0 ? Give(kFirstZombie) : answer;
    }
    // The last human, and a human in the safe place
    if (lastHuman == player)
        answer = Give(kLastHuman);
    return isSafe ? Give(kInSafePlace) : answer;
})

// Makes a list with the safe place: kind 15 for humans, kind 16 for zombies.
//   In:  r3 engine: the kind of game
//        r4 the player
//        r5 list: gets the list {what kind of mark, the object that it is about}
//        r6 countAt: gets how many there are, 0 or 1
//   Out: r3 = nothing of use
H3_REPLACE_INT(822F2F28, infection_collect_goals, {
    const uint32_t engine = ctx.r3.u32, player = ctx.r4.u32, list = ctx.r5.u32, countAt = ctx.r6.u32;
    GuestFrame frame(ctx, base, 48);
    Store32(countAt, 0);
    // The settings have no safe place
    if (Load8(Load32(kInfectionRules) + 433) == 0)
        return engine;
    const uint32_t activeGoal = Call(ctx, base, juggernaut_find_active_goal, TlsSlot(ctx, tls::kGameEngineGlobals) + 0xE198);
    if (activeGoal == 0)
        return 0;
    const uint32_t isZombie = Call(ctx, base, player_is_zombie, player);
    // A human shall go there, a zombie shall keep them away: +96 is the object that stands for the place
    const uint32_t goalKind = !True(isZombie) ? 15 : 16;
    Store32(list, goalKind);
    Store32(list + 4, Load32(activeGoal + 96));
    Store32(countAt, 1);
    return isZombie;
})

// Does what is needed in a match of infection when a player was killed: a human who is killed by a zombie becomes one. Points,
// statistics and medals for both sides.
//   In:  r4 killer: who did it
//        r5 third: handed on
//        r6 victim: who was killed
//        r7 isBetrayal: 1 if both are in the same team
//        r8 how: one bit for each special thing about the kill
//        r9 seventh: handed on
//   Out: r3 = a leftover
H3_REPLACE_INT(822F2FB8, infection_player_killed, {
    constexpr uint32_t kPlayerSize = 880;
    // In the rules: the points for each way to kill (one signed byte each)
    constexpr uint32_t kForZombie = 438, kForInfection = 439, kForOwnFault = 441, kForBetrayal = 442;
    // In the state of the match: who is a zombie now, which teams are zombies (one bit each); and for each player how many
    // zombies were killed in a row, and how many humans infected
    constexpr uint32_t kZombies = 57740, kZombieTeams = 57748, kKillsInARow = 0x39A6 * 4, kInfectionsInARow = 0x3996 * 4;
    enum Medal : uint32_t { kFiveInfections = 27, kTenInfections = 28, kFiveZombies = 29, kTenZombies = 30 };
    enum Number : uint32_t { kTimeAsHuman = 8, kInfections = 9, kZombieKills = 10 };                    // of the players' points
    enum Statistic : uint32_t { kZombieKillsOfAll = 48, kInfectionsOfAll = 49, kTimeAsHumanOfAll = 50 };  // of the statistics
    const uint32_t killer = ctx.r4.u32, victim = ctx.r6.u32;
    GuestFrame frame(ctx, base, 160);
    Call(ctx, base, match_player_killed, ctx.r3.u32, killer, ctx.r5.u32, victim, ctx.r7.u32, ctx.r8.u32, ctx.r9.u32);
    // On a client all this comes from the host
    if (Load8(TlsSlot(ctx, kGame) + 20) == simulation::kClient)
        return 0;
    const uint32_t zombiesBefore = Load16(TlsSlot(ctx, tls::kGameEngineGlobals) + kZombies);
    const auto Points = [&] { return Call(ctx, base, game_engine_get_state); };
    const uint32_t points = Points();
    const auto GivePoints = [&](uint32_t rule) { Call(ctx, base, player_add_points, killer,
        Signed8(Load8(Load32(kInfectionRules) + rule))); };
    const auto IsZombie = [&](uint32_t player) { return True(Call(ctx, base, player_is_zombie, player)); };
    const auto AddStatistic = [&](uint32_t player, Statistic which, uint32_t amount) {
        Call(ctx, base, statistics_add, player & 0xFFFF, kNone, uint32_t(which), amount);
    };
    // One more in a row: medals for 5 and for 10
    const auto CountInARow = [&](uint32_t counts, Medal forFive, Medal forTen) {
        const uint32_t count = TlsSlot(ctx, tls::kGameEngineGlobals) + counts + (killer & 0xFFFF) * 4, now = Load32(count) + 1;
        Store32(count, now);
        if (now != 5 && now != 10)
            return;
        const uint32_t marks = frame.Address(0);
        Store32(marks, 0);
        Call(ctx, base, give_medal, uint32_t(now == 5 ? forFive : forTen), killer & 0xFFFF, killer, victim, marks);
    };

    if (killer == victim)
        GivePoints(kForOwnFault);
    else if (const bool isKillerZombie = IsZombie(killer); killer == kNone)
        ;  // nobody did it
    else if (isKillerZombie
        && (ShiftBit(Load32(TlsElement(ctx, kPlayers, killer, kPlayerSize) + 312)) & Load16(TlsSlot(ctx,
            tls::kGameEngineGlobals) + kZombieTeams)) != 0)
    {
        if (IsZombie(victim))
            GivePoints(kForBetrayal);
        else
        {
            // A zombie has killed a human: tell everybody, and make the victim a zombie
            // {the group of messages, which one, .., +16 who, .., +24 whom, .., +32, +36}
            const uint32_t news = frame.Address(16);
            match_news::Send(ctx, base, news,
                { .kind = match_news::kInfection, .which = match_news::infection::kInfected, .player = killer, .otherPlayer = victim });
            Call(ctx, base, infection_set_zombie, victim, 1u, 0u);
            GivePoints(kForInfection);
            Call(ctx, base, points_add_to_player, points, killer, uint32_t(kInfections), 1u, kNone, 0u);
            AddStatistic(killer, kInfectionsOfAll, 1);
            CountInARow(kInfectionsInARow, kFiveInfections, kTenInfections);
        }
    }
    else if (IsZombie(victim))
    {
        // A human has killed a zombie. (A zombie whose team doesn't count as zombies yet is treated like a human)
        GivePoints(kForZombie);
        AddStatistic(killer, kZombieKillsOfAll, 1);
        Call(ctx, base, points_add_to_player, Points(), killer, uint32_t(kZombieKills), 1u, kNone, 0u);
        CountInARow(kKillsInARow, kFiveZombies, kTenZombies);
    }
    else
        GivePoints(kForBetrayal);

    // The victim was a human
    if ((zombiesBefore & ShiftBit(victim & 0xFFFF)) != 0)
        return 0;
    // It was the last one: a medal
    if (Call(ctx, base, infection_count_humans) == 0)
        Call(ctx, base, infection_reward_last_human, victim);
    // Who doesn't come back as a human: write down how long that was so
    const bool hasNoMoreLives = True(Call(ctx, base, match_players_may_spawn_bits))
        && Load16(TlsElement(ctx, kPlayers, victim, kPlayerSize) + 710) == 0;
    if (!hasNoMoreLives && !IsZombie(killer))
        return 0;
    const auto Seconds = [&] { return Call(ctx, base, match_get_round_seconds); };
    Call(ctx, base, points_add_to_player, points, victim, uint32_t(kTimeAsHuman), Signed16(Seconds()), kNone, 0u);
    AddStatistic(victim, kTimeAsHumanOfAll, Seconds());
    return 0;
})

// Looks after a player in a match of infection: a human who reaches the safe place gets points, once.
//   In:  r3 engine: the rules
//        r4 the player
//   Out: r3 = nothing of use
H3_REPLACE_INT(822F3340, infection_player_update, {
    constexpr uint32_t kSafePlaces = 0xE198, kInSafePlace = 57750;  // one bit for each player who was in the safe place until now
    constexpr uint32_t kHasSafePlaces = 433, kPoints = 440;         // rules
    constexpr uint32_t kPlayersAreInPlace = 256;                    // a change that the other consoles are told about
    const uint32_t engine = ctx.r3.u32, player = ctx.r4.u32;
    GuestFrame frame(ctx, base, 80);
    const uint32_t usual = Call(ctx, base, match_update_player, engine, player);
    // The host counts
    if (Load8(TlsSlot(ctx, kGame) + 20) == simulation::kClient)
        return usual;
    uint32_t answer = Call(ctx, base, juggernaut_find_active_goal, TlsSlot(ctx, tls::kGameEngineGlobals) + kSafePlaces);
    const uint32_t wereInside = Load16(TlsSlot(ctx, tls::kGameEngineGlobals) + kInSafePlace), itsBit = ShiftBit(player & 0xFFFF);
    const bool wasInside = (wereInside & itsBit) != 0;
    // Is there a safe place, and is the player in it?
    uint32_t isInside = 0;
    if (answer != 0)
    {
        answer = Call(ctx, base, player_is_in_area, player, answer);
        isInside = answer & 0xFF;
    }
    // The points for reaching it
    const uint32_t rules = Load32(kInfectionRules);
    if (Load8(rules + kHasSafePlaces) != 0 && isInside != 0 && !wasInside)
    {
        answer = Call(ctx, base, player_is_zombie, player);
        if (!True(answer))
            answer = Call(ctx, base, player_add_points, player, Signed8(Load8(rules + kPoints)));
    }
    if ((wasInside ? 1u : 0u) == isInside)
        return answer;
    // Gone in or out: note it, and tell the other consoles
    const uint32_t noted = TlsSlot(ctx, tls::kGameEngineGlobals) + kInSafePlace;
    Store16(noted, isInside != 0 ? Load16(noted) | itsBit : Load16(noted) & ~itsBit);
    return Call(ctx, base, engine_state_note_change, kPlayersAreInPlace);
})

// Notes for a player's screen: bit 1 for a zombie, bit 2 for the last human.
//   In:  r3 engine: the kind of game (not used)
//        r4 the player
//        r5 display: what is shown {.., +420 the bits}
//   Out: r3 = the last human, or kNone
H3_REPLACE_INT(822F3480, infection_fill_player_display, {
    const uint32_t player = ctx.r4.u32, display = ctx.r5.u32;
    GuestFrame frame(ctx, base, 32);
    const uint32_t isZombie = Call(ctx, base, player_is_zombie, player);
    // Bit 1 (the lowest one): this is a zombie
    const uint32_t bits = Load32(display + 420);
    if (True(isZombie))
    {
        Store32(display + 420, bits | 1);
        // (The compiler has written the question for the last human out twice: here for a zombie, below for a human)
        const uint32_t lastHuman = Call(ctx, base, infection_get_last_human);
        const uint32_t bitsNow = Load32(display + 420);
        if (player == lastHuman)
        {
            Store32(display + 420, bitsNow | 2);
            return lastHuman;
        }
        Store32(display + 420, bitsNow & 0xFFFFFFFD);
        return lastHuman;
    }
    Store32(display + 420, bits & ~1u);
    const uint32_t lastHumanToo = Call(ctx, base, infection_get_last_human);
    const uint32_t bitsOfHuman = Load32(display + 420);
    // Bit 2: this is the last human
    if (player == lastHumanToo)
    {
        Store32(display + 420, bitsOfHuman | 2);
        return lastHumanToo;
    }
    Store32(display + 420, bitsOfHuman & 0xFFFFFFFD);
    return lastHumanToo;
})

// The regular work of a match of infection: moves the safe place after some time, finds the last human, and ends the round when the time
// is over, or when there are no zombies or no humans left.
//   In:  r3 engine: the rules
//   Out: r3 = a leftover
H3_REPLACE_INT(822F3500, infection_update, {
    constexpr uint32_t kPlayerSize = 880;
    // In the rules
    constexpr uint32_t kMinutes = 257, kRules = 432, kSafePlaceKind = 433, kSafePlaceSeconds = 436, kAllComeBack = 1 << 0;
    // In the state of the match: when the safe place moves, when the round has begun, the safe places and how many, and
    // whether all know who is the last human
    constexpr uint32_t kSafePlaceTicks = 57744, kRoundBegin = 57612, kSafePlaces = 57752, kSafePlaceCount = 58952, kLastHumanIsKnown = 59096;
    constexpr uint32_t kSafePlaceSize = 100;
    constexpr uint32_t kTimesHaveChanged = 512, kSafePlaceHasChanged = 256;  // what the other consoles are told
    GuestFrame frame(ctx, base, 128);
    const auto Match = [&](uint32_t offset) { return TlsSlot(ctx, tls::kGameEngineGlobals) + offset; };
    const auto Rules = [&](uint32_t offset) { return Load32(kInfectionRules) + offset; };
    const auto TicksPerSecond = [&] { return SignedShort(TlsSlot(ctx, kGameTime) + 4); };
    // Goes through all players {the player's data, the list, the player's number, ..}
    const uint32_t cursor = frame.Address(0);
    const auto BeginPlayers = [&] {
        Store32(cursor + 4, TlsSlot(ctx, kPlayers));
        Store32(cursor + 8, kNone);
        Store32(cursor + 12, kNone);
    };
    const auto NextPlayer = [&] { return True(Call(ctx, base, players_iterator_next_active, cursor)); };

    const auto MoveSafePlace = [&] {
        if (Load8(Rules(kSafePlaceKind)) == 0 || Load16(Rules(kSafePlaceSeconds)) == 0)
            return;
        const uint32_t ticksLeft = Load32(Match(kSafePlaceTicks)) - 1;
        Store32(Match(kSafePlaceTicks), ticksLeft);
        if (int32_t(ticksLeft) > 0)
        {
            Call(ctx, base, engine_state_note_change, kTimesHaveChanged);
            return;
        }
        // Time for another one: one after the other (2), or by chance
        Store32(Match(kSafePlaceTicks), TicksPerSecond() * SignedShort(Rules(kSafePlaceSeconds)));
        Call(ctx, base, juggernaut_choose_next_goal, Match(kSafePlaces), Load8(Rules(kSafePlaceKind)) != 2);
        Store16(Match(57750), 0);
        Call(ctx, base, engine_state_note_change, kTimesHaveChanged | kSafePlaceHasChanged);
        // Dead players can come back at once, if the settings say so
        if ((Load8(Rules(kRules)) & kAllComeBack) == 0)
            return;
        BeginPlayers();
        while (NextPlayer())
            if (const uint32_t player = Load32(cursor); int32_t(Load32(player + 632)) > 0)
            {
                const uint32_t number = Load32(cursor + 8);
                Store32(player + 632, 0);
                Store32(player + 644, 0);
                Call(ctx, base, player_rules_changed, Signed16(number), 11u);
            }
    };

    // Is there only one human left? Tell everybody, but only once
    const auto FindLastHuman = [&] {
        const uint32_t human = Call(ctx, base, infection_get_last_human);
        if (human == kNone)
            Store8(Match(kLastHumanIsKnown), 0);
        else if (Load8(Match(kLastHumanIsKnown)) == 0)
        {
            // {the group of messages, which one, .., +16 the player and +20 the player's team, and once more, .., +32, +36}
            const uint32_t news = frame.Address(16), team = Load32(TlsElement(ctx, kPlayers, human, kPlayerSize) + 312);
            match_news::Send(ctx, base, news,
                { .kind = match_news::kInfection, .which = match_news::infection::kLastHuman, .player = human, .team = team, .otherPlayer = human,
                    .otherTeam = team });
            Store8(Match(kLastHumanIsKnown), 1);
        }
        return human;
    };

    const auto CheckEnd = [&] {
        const uint32_t lastHuman = FindLastHuman();
        const auto EndRound = [&] { Call(ctx, base, infection_end_round); };
        const auto HumansWin = [&] {
            if (lastHuman != kNone)
                Call(ctx, base, infection_reward_last_human, lastHuman);
            EndRound();
        };
        // The time is over (0 minutes: without a limit)
        const uint32_t ticks = TicksPerSecond() * Load8(Rules(kMinutes)) * 60;
        if (int32_t(ticks) > 0)
        {
            const int32_t since = int32_t(Load32(TlsSlot(ctx, kGameTime) + 12) - Load32(Match(kRoundBegin)));
            if (int32_t(ticks - uint32_t(std::max(since, 0))) <= 0)
                return HumansWin();
        }
        // How many zombies are there?
        uint32_t zombies = 0;
        BeginPlayers();
        while (NextPlayer())
            if (True(Call(ctx, base, player_is_zombie, Load32(cursor + 8))))
                ++zombies;
        if (zombies == 0)
            return HumansWin();
        // No human left: the zombies have won
        if (Call(ctx, base, infection_count_humans) == 0 && int32_t(Load32(TlsSlot(ctx, kPlayers) + 60)) > 1)
            EndRound();
    };

    // On a client all this comes from the host
    if (Load8(TlsSlot(ctx, kGame) + 20) != simulation::kClient)
    {
        MoveSafePlace();
        if (True(Call(ctx, base, engine_round_counts)))
            CheckEnd();
    }
    // Show the safe places that are switched on {.., +80 its color, .., +96 the object that marks it}
    if (Load8(Rules(kSafePlaceKind)) == 0)
        return 0;
    const uint32_t places = Match(kSafePlaces);
    Call(ctx, base, areas_find_goals_of_juggernaut, places);
    for (uint32_t i = 0; i != Load32(Match(kSafePlaceCount)); ++i)
    {
        const uint32_t place = places + i * kSafePlaceSize;
        if (True(Call(ctx, base, game_area_is_on, place)))
            Call(ctx, base, area_show, place, place + 80, Load32(place + 96));
    }
    return 0;
})

// Says whether two teams are enemies: one has zombies, the other has not.
//   In:  r4 team: the first team
//        r5 otherTeam: the second team
//   Out: r3 = 1 or 0
H3_REPLACE_INT(822F38B8, infection_teams_are_enemies, {
    const uint32_t team = ctx.r4.u32, otherTeam = ctx.r5.u32;
    const uint32_t zombieTeams = Load16(TlsSlot(ctx, tls::kGameEngineGlobals) + 57748);
    return ((((ShiftBit(otherTeam) & zombieTeams) != 0 ? 1u : 0u) - ((ShiftBit(team) & zombieTeams) != 0 ? 1u : 0u)) != 0 ? 1u : 0u);
})

// Says whether a number is 1.
//   In:  r4 kind: the number
//   Out: r3 = 1 or 0
// (name unconfirmed)
H3_REPLACE_INT(822F3910, infection_accepts_kind_1, {
    const uint32_t kind = ctx.r4.u32;
    if (kind != 1)
        return 0;
    return 1;
})

// Fills in the state of a match of infection as it is before anything was sent over the network.
//   In:  r3 engine: the rules
//        r5 state: the state (56 bytes)
//   Out: r3 = what the usual part leaves
H3_REPLACE_INT(822F3928, infection_state_clear, {
    const uint32_t engine = ctx.r3.u32, state = ctx.r5.u32;
    GuestFrame frame(ctx, base, 32);
    Call(ctx, base, memory_fill, state, 0u, 56u);
    return CallMethod(ctx, base, engine, 248, state);
})

// Compares a match of infection with the state that was last sent to the other consoles, and copies what has changed.
//   In:  r3 engine: the rules
//        r4 changesAt: one bit for each part: which ones to look at; gets those that have changed
//        r6 state: the state that was sent
//   Out: r3 = a leftover
H3_REPLACE_INT(822F3988, infection_state_collect, {
    const uint32_t engine = ctx.r3.u32, changesAt = ctx.r4.u32, state = ctx.r6.u32;
    enum Part : uint32_t
    {
        kUsualParts = 0x3F,
        kZombies = 0x40,
        kFirstZombies = 0x80,
        kInSafePlace = 0x100,
        kTimeLeft = 0x200,
        kZombieTeams = 0x400
    };
    GuestFrame frame(ctx, base, 32);
    const uint32_t changesSoFar = frame.Address(0), usual = Load32(changesAt) & kUsualParts;
    Store32(changesSoFar, 0);
    // The first six parts are the same in every kind of match
    const uint32_t leftover = usual != 0 ? CallMethod(ctx, base, engine, 252, usual, changesSoFar) : engine;
    uint32_t changes = Load32(changesSoFar);
    const uint32_t match = TlsSlot(ctx, tls::kGameEngineGlobals);
    const auto IsWanted = [&](uint32_t part) { return (Load32(changesAt) & part) != 0; };
    const auto Note = [&](uint32_t part) {
        changes |= part;
        if (part != kZombieTeams)
            Store32(changesSoFar, changes);
    };
    // Compares 2 bytes of the match with what was sent, and takes them over if they are new
    const auto Compare = [&](uint32_t part, uint32_t inMatch, uint32_t inState) {
        const uint32_t now = Load16(match + inMatch);
        if (!IsWanted(part) || Load16(state + inState) == now)
            return;
        Store16(state + inState, now);
        Note(part);
    };
    // One bit for each player: who is a zombie, who was one from the start, and who is in the safe place
    Compare(kZombies, 57740, 44);
    Compare(kFirstZombies, 57742, 46);
    Compare(kInSafePlace, 57750, 52);
    // The steps until the safe place moves
    const uint32_t stepsLeft = Load32(match + 57744);
    if (IsWanted(kTimeLeft) && Load32(state + 48) != stepsLeft)
    {
        Store32(state + 48, stepsLeft);
        Note(kTimeLeft);
    }
    // Which teams have zombies
    Compare(kZombieTeams, 57748, 54);
    Store32(changesAt, changes);
    return leftover;
})

// Takes over the state of a match of infection that another console has sent.
//   In:  r3 engine: the rules
//        r4 changes: one bit for each part that was sent
//        r6 the state
//   Out: r3 = 1 if all went well
H3_REPLACE_INT(822F3B40, infection_state_apply, {
    const uint32_t engine = ctx.r3.u32, changes = ctx.r4.u32, state = ctx.r6.u32;
    constexpr uint32_t kUsualParts = 0x3F, kTakeUsualParts = 256;  // parts that all kinds of matches have, and the function that takes them over
    // in the state of the match
    constexpr uint32_t kZombies = 57740, kFirstZombies = 57742, kPlaceMoves = 57744, kZombieTeams = 57748, kSafePlayers = 57750;
    GuestFrame frame(ctx, base, 32);
    const auto Match = [&] { return TlsSlot(ctx, tls::kGameEngineGlobals); };
    bool isFine = true;
    if ((changes & kUsualParts) != 0)
        isFine = True(CallMethod(ctx, base, engine, kTakeUsualParts, changes & kUsualParts, state));
    // Who is a zombie, and who was one from the start: one bit for each player
    if ((changes & 0x40) != 0)
        Store16(Match() + kZombies, Load16(state + 44));
    if ((changes & 0x80) != 0)
        Store16(Match() + kFirstZombies, Load16(state + 46));
    // Who is in the safe place, when it moves, and which teams have zombies
    if ((changes & 0x100) != 0)
        Store16(Match() + kSafePlayers, Load16(state + 52));
    if ((changes & 0x200) != 0)
        Store32(Match() + kPlaceMoves, Load32(state + 48));
    if ((changes & 0x400) != 0)
        Store16(Match() + kZombieTeams, Load16(state + 54));
    return isFine ? 1 : 0;
})

// Chooses the first zombies by chance. Players who were not among the last ones are taken first.
//   In:  r3 wanted: how many
//   Out: r3 = a leftover
H3_REPLACE_INT(822F3CA0, infection_choose_zombies, {
    constexpr uint32_t kPlayers16 = 16, kFirstZombies = 57742;  // in the state of the match: who was one before, one bit for each player
    const int32_t wanted = int32_t(ctx.r3.u32);
    GuestFrame frame(ctx, base, 192);
    // Make a list of all players: at the front (`fresh` of them) those who were not chosen the last time
    uint32_t list[kPlayers16 + 1] = {};
    int32_t count = 0, fresh = 0;
    // Goes through all players {the player's data, the list, the player's handle, ..}
    const uint32_t cursor = frame.Address(0);
    Store32(cursor + 4, TlsSlot(ctx, kPlayers));
    Store32(cursor + 8, kNone);
    Store32(cursor + 12, kNone);
    while (True(Call(ctx, base, players_iterator_next_active, cursor)) && count < int32_t(kPlayers16))
    {
        const uint32_t player = Load32(cursor + 8);
        list[count] = player;
        if ((ShiftBit(player & 0xFFFF) & Load16(TlsSlot(ctx, tls::kGameEngineGlobals) + kFirstZombies)) == 0)
            std::swap(list[count], list[fresh++]);
        ++count;
    }
    // At least one must stay a human, but somebody who is alone becomes a zombie
    const int32_t number = count == 1 ? 1 : std::min(wanted, count - 1);
    for (int32_t i = 0; i < number; ++i)
    {
        // Choose by chance, as long as possible from the front part
        const uint32_t picked = NextRandomBelow(TlsSlot(ctx, tls::kRandomState), fresh > 0 ? fresh : count);
        Call(ctx, base, infection_set_zombie, list[picked], 1u, 1u);
        // Close the gap: with the last one of the front part, and that gap with the last one of all
        if (int32_t(picked) < fresh)
        {
            list[picked] = list[fresh - 1];
            list[--fresh] = list[count - 1];
        }
        else
            list[picked] = list[count - 1];
        --count;
    }
    return 0;
})

// Says whether a player is a zombie and still in the match.
//   In:  r3 the player, or kNone
//   Out: r3 = 1 or 0
H3_REPLACE_INT(822F3E48, player_is_zombie, {
    const uint32_t player = ctx.r3.u32;
    GuestFrame frame(ctx, base, 16);
    if (player == kNone || (ShiftBit(uint32_t(uint16_t(player))) & uint32_t(Load16(TlsSlot(ctx, tls::kGameEngineGlobals) + 57740))) == 0)
        return 0;
    const uint32_t isOut = Call(ctx, base, player_has_no_lives, player);
    if (!True(isOut))
        return 1;
    return 0;
})

// Says whether a player is a human (not a zombie) and still in the match.
//   In:  r3 the player, or kNone
//   Out: r3 = 1 or 0
H3_REPLACE_INT(822F3EB8, player_is_human, {
    const uint32_t player = ctx.r3.u32;
    GuestFrame frame(ctx, base, 16);
    if (player == kNone || (ShiftBit(uint32_t(uint16_t(player))) & uint32_t(Load16(TlsSlot(ctx, tls::kGameEngineGlobals) + 57740))) != 0)
        return 0;
    const uint32_t isOut = Call(ctx, base, player_has_no_lives, player);
    if (!True(isOut))
        return 1;
    return 0;
})

// Makes a player a zombie, or a human again.
//   In:  r3 the player
//        r4 isZombie: 1 for a zombie
//        r5 isFirst: 1 if it is one of the first zombies
//   Out: r3 = nothing of use
H3_REPLACE_INT(822F3F28, infection_set_zombie, {
    // In the state of the match, one bit for each player; and what has changed, for the other consoles
    constexpr uint32_t kZombies = 57740, kFirstZombies = 57742, kZombiesHaveChanged = 64, kFirstZombiesHaveChanged = 128;
    const uint32_t player = ctx.r3.u32, isFirst = ctx.r5.u32, bit = ShiftBit(player & 0xFFFF);
    const bool isZombie = True(ctx.r4.u32);
    GuestFrame frame(ctx, base, 32);
    // A new zombie: everybody gets the news
    if (isZombie)
        Call(ctx, base, infection_send_new_zombie, player, isFirst);
    const uint32_t zombies = TlsSlot(ctx, tls::kGameEngineGlobals) + kZombies;
    Store16(zombies, isZombie ? Load16(zombies) | bit : Load16(zombies) & ~bit);
    Call(ctx, base, engine_state_note_change, kZombiesHaveChanged);
    if (isZombie)
        return ctx.r3.u32;
    // A human isn't one of the first zombies, either
    const uint32_t firstZombies = TlsSlot(ctx, tls::kGameEngineGlobals) + kFirstZombies;
    Store16(firstZombies, Load16(firstZombies) & ~bit);
    return Call(ctx, base, engine_state_note_change, kFirstZombiesHaveChanged);
})

// Tells everybody that a player is a zombie now.
//   In:  r3 the player
//        r4 isFirst: 1 if it is one of the first zombies: other news
//   Out: r3 = nothing of use
H3_REPLACE_INT(822F3FE8, infection_send_new_zombie, {
    const uint32_t player = ctx.r3.u32, isFirst = ctx.r4.u32;
    GuestFrame frame(ctx, base, 48);
    if (Load8(TlsSlot(ctx, kGame) + 20) == simulation::kClient)
        return player;
    // Who has become a zombie
    return match_news::Send(ctx, base, frame.Address(0),
        { .kind = match_news::kInfection, .which = True(isFirst) ? match_news::infection::kFirstZombie : match_news::infection::kNewZombie,
            .player = player });
})

// Finds out which teams have zombies.
//   Out: r3 = nothing of use
H3_REPLACE_INT(822F4088, infection_note_zombie_teams, {
    GuestFrame frame(ctx, base, 64);
    Store32(frame.Address(12), kNone);
    Store32(frame.Address(8), kNone);
    // No team at first. Then look at every player
    Store16(TlsSlot(ctx, tls::kGameEngineGlobals) + 57748, 0);
    Store32(frame.Address(4), TlsSlot(ctx, kPlayers));
    while (True(Call(ctx, base, players_iterator_next_active, frame.Address(0))))
    {
        const uint32_t player = Load32(frame.Address(8));
        uint32_t isZombie = 0;
        // Who is a zombie (+57740) and can still come back
        if (player != kNone && (ShiftBit(uint32_t(uint16_t(player))) & uint32_t(Load16(TlsSlot(ctx, tls::kGameEngineGlobals) + 57740))) != 0)
        {
            const uint32_t isOut = Call(ctx, base, player_has_no_lives, player);
            isZombie = True(isOut) ? 0u : 1u;
        }
        if (True(isZombie))
            Store16(TlsSlot(ctx, tls::kGameEngineGlobals) + 57748,
                ShiftBit(Load32(Load32(frame.Address(0)) + 312)) | uint32_t(Load16(TlsSlot(ctx, tls::kGameEngineGlobals) + 57748)));
    }
    return Call(ctx, base, engine_state_note_change, 1024u);
})

// Ends the round: writes down for all humans how long they have survived, and finds the winner.
//   Out: r3 = nothing of use
H3_REPLACE_INT(822F4170, infection_end_round, {
    GuestFrame frame(ctx, base, 80);
    const uint32_t kind = Load32(TlsSlot(ctx, tls::kGameEngineGlobals) + 81228), statistics = TlsSlot(ctx, tls::kGameEngineGlobals) + 0xFEA8,
                   players = frame.Address(0);
    if (int32_t(kind) >= 1 && int32_t(kind) <= 10 && Load32(kGameEngines + (kind << 2)) != 0 && statistics != 0)
    {
        Store32(players + 12, kNone);
        Store32(players + 8, kNone);
        Store32(players + 4, TlsSlot(ctx, kPlayers));
        // Each human who is left. (The zombies have their bits at +57740)
        while (True(Call(ctx, base, players_iterator_next_active, players)))
        {
            const uint32_t player = Load32(players + 8);
            if (player == kNone || (ShiftBit(uint32_t(uint16_t(player))) & Load16(TlsSlot(ctx, tls::kGameEngineGlobals) + 57740)) != 0
                || True(Call(ctx, base, player_has_no_lives, player)))
                continue;
            // Once for the points of the match (8 is the time as a human) and once for the statistics (number 50)
            Call(ctx, base, points_add_to_player, statistics, player, 8u, Signed16(Call(ctx, base, match_get_round_seconds)), kNone, 0u);
            Call(ctx, base, statistics_add, uint32_t(uint16_t(player)), kNone, 50u, Call(ctx, base, match_get_round_seconds));
        }
    }
    // With a single player nobody has won. 19 is the reason: a round of infection is over
    const uint32_t playerCount = Load32(TlsSlot(ctx, tls::kPlayersGlobals)), winner = Call(ctx, base, infection_find_winner);
    return Call(ctx, base, round_end, winner, playerCount == 1 ? 1u : 0u, 19u);
})

// Counts the players who are not zombies and are alive, or can still come back.
//   Out: r3 = how many
H3_REPLACE_INT(822F42D0, infection_count_humans, {
    GuestFrame frame(ctx, base, 64);
    Store32(frame.Address(12), kNone);
    Store32(frame.Address(8), kNone);
    Store32(frame.Address(4), TlsSlot(ctx, kPlayers));
    uint32_t count = 0;
    while (True(Call(ctx, base, players_iterator_next_active, frame.Address(0))))
    {
        const uint32_t player = Load32(frame.Address(8));
        uint32_t isZombie = 0;
        // A zombie who can't come back any more counts as a human here. (The next question leaves them out, if lives are limited)
        if (player != kNone && (ShiftBit(uint32_t(uint16_t(player))) & uint32_t(Load16(TlsSlot(ctx, tls::kGameEngineGlobals) + 57740))) != 0)
        {
            const uint32_t isOut = Call(ctx, base, player_has_no_lives, player);
            isZombie = True(isOut) ? 0u : 1u;
        }
        uint32_t countNow = count;
        if (!True(isZombie))
        {
            // Are lives limited? Then only somebody with a life left counts (+710)
            const uint32_t hasLives = Call(ctx, base, match_players_may_spawn_bits);
            if (!True(hasLives) || Short(Load32(frame.Address(0)) + 710) > 0)
                countNow = count + 1;
        }
        count = countNow;
    }
    return count;
})

// Finds the last human.
//   Out: r3 = the player, or kNone if there is more than one, or nobody
H3_REPLACE_INT(822F43B8, infection_get_last_human, {
    GuestFrame frame(ctx, base, 80);
    Store32(frame.Address(12), kNone);
    Store32(frame.Address(8), kNone);
    Store32(frame.Address(4), TlsSlot(ctx, kPlayers));
    uint32_t lastHuman = kNone;
    while (True(Call(ctx, base, players_iterator_next_active, frame.Address(0))))
    {
        const uint32_t player = Load32(frame.Address(8));
        uint32_t isHuman = 0;
        // No zombie, and not out of the round
        if (player != kNone && (ShiftBit(uint32_t(uint16_t(player))) & uint32_t(Load16(TlsSlot(ctx, tls::kGameEngineGlobals) + 57740))) == 0)
        {
            const uint32_t isOut = Call(ctx, base, player_has_no_lives, player);
            isHuman = True(isOut) ? 0u : 1u;
        }
        if (!True(isHuman))
            continue;
        // A second one: then there is no last human
        if (lastHuman != kNone)
            return kNone;
        lastHuman = player;
    }
    return lastHuman;
})

// Tells for how many seconds the round has been going on.
//   Out: r3 = the seconds
H3_REPLACE_INT(822F4490, match_get_round_seconds, {
    ppc::FlushModeOff flushModeOff(ctx);
    const uint32_t now = Load32(TlsSlot(ctx, kGameTime) + 12);
    const uint32_t roundBegin = Load32(TlsSlot(ctx, tls::kGameEngineGlobals) + 57612);
    const uint32_t steps = now - roundBegin;
    const uint32_t stepsNow = int32_t(steps) < 0 ? 0 : steps;
    const double secondsPerStep = Real(TlsSlot(ctx, kGameTime) + 8);
    return ToWhole(Single(secondsPerStep * ToReal(stepsNow)));
})

// Works out how many players are zombies from the start: a quarter of them, half of them, or a fixed number, but at least one, and never
// all.
//   Out: r3 = how many
H3_REPLACE_INT(822F44F0, infection_count_first_zombies, {
    enum How : int32_t { kAQuarter = 0, kAHalf = 1 };  // 2 one player, 3 two players and so on
    ppc::FlushModeOff flushModeOff(ctx);
    const auto PlayerCount = [&] { return Load32(TlsSlot(ctx, tls::kPlayersGlobals)); };
    const int32_t how = int8_t(Load8(Load32(kInfectionRules) + 435));
    int32_t wanted = how - 1;
    if (how == kAQuarter)
        wanted = int32_t(ToWhole(Single(ToReal(PlayerCount()) * Real(kQuarter) + Real(kHalf))));  // to the nearest number
    else if (how == kAHalf)
        wanted = int32_t(ToWhole(Single(Single(ToReal(PlayerCount()) + Real(kOne)) * Real(kHalf))));  // half a player more counts as one
    // At least one, and one less than there are at most
    return uint32_t(std::min(std::max(wanted, 1), int32_t(PlayerCount() - 1)));
})

// Gives the last human points and a medal.
//   In:  r3 the player
//   Out: r3 = nothing of use
H3_REPLACE_INT(822F45F0, infection_reward_last_human, {
    const uint32_t player = ctx.r3.u32;
    GuestFrame frame(ctx, base, 32);
    const uint32_t left = Call(ctx, base, player_add_points, player, Signed8(Load8(Load32(kInfectionRules) + 443)));
    if (player == kNone)
        return left;
    Store32(frame.Address(0), 0);
    return Call(ctx, base, give_medal, 54u, uint32_t(uint16_t(player)), player, kNone, frame.Address(0));
})

// Finds the player with the most points. If two have the same, the one who has survived the longest wins.
//   Out: r3 = the player, or kNone if nobody is better than all others
H3_REPLACE_INT(822F4658, infection_find_winner, {
    constexpr uint32_t kMostPlayers = 16, kStateSize = 52, kTimeAsHuman = 16;
    GuestFrame frame(ctx, base, 128);
    // Make a list of all players, with an iterator {.., +4 the list, +8 the player, +12 where it is}
    const uint32_t iterator = frame.Address(0), players = frame.Address(16);
    Store32(iterator + 12, kNone);
    Store32(iterator + 8, kNone);
    Store32(iterator + 4, TlsSlot(ctx, kPlayers));
    uint32_t count = 0;
    bool hasNext = True(Call(ctx, base, players_iterator_next_active, iterator));
    for (; hasNext && count < kMostPlayers; ++count)
    {
        Store32(players + count * 4, Load32(iterator + 8));
        hasNext = True(Call(ctx, base, players_iterator_next_active, iterator));
    }
    if (count == 0)
        return kNone;

    // Is a player better than another one? Above 0: yes, 0: as good, below 0: no
    const auto Compare = [&](uint32_t player, uint32_t other) {
        const auto Points = [&](uint32_t who) { return int32_t(Call(ctx, base, player_get_score_for_limit, who)); };
        const int32_t points = Points(player);
        if (points > Points(other))
            return 1;
        const int32_t pointsNow = Points(player);
        if (pointsNow != Points(other))
            return -1;
        // The same points: compare for how long they were human
        const uint32_t state = Call(ctx, base, game_engine_get_state);
        if (state == 0)
            return 0;
        const auto Time = [&](uint32_t who) { return Short(state + (who & 0xFFFF) * kStateSize + kTimeAsHuman); };
        return Time(player) - Time(other);
    };
    // The best so far, and whether another one is as good
    uint32_t best = Load32(players);
    bool isEven = false;
    for (uint32_t i = 1; i < count; ++i)
    {
        const uint32_t player = Load32(players + i * 4);
        const int32_t better = Compare(player, best);
        if (better > 0)
        {
            best = player;
            isEven = false;
        }
        else if (better == 0)
            isEven = true;
    }
    return isEven ? kNone : best;
})

// Compares two players, to sort them for the choice of the next first zombies: by the time as a human, then by kills.
//   In:  r3 firstAt: where the first player's handle is
//        r4 secondAt: where the second player's handle is
//   Out: r3 = below 0, 0 or above 0: which one comes first
H3_REPLACE_INT(822F47B0, infection_compare_players, {
    const uint32_t firstAt = ctx.r3.u32, secondAt = ctx.r4.u32;
    GuestFrame frame(ctx, base, 64);
    const uint32_t engineState = EngineOfMatch(ctx) != 0 ? TlsSlot(ctx, tls::kGameEngineGlobals) + 0xFEA8 : 0;
    const uint32_t second = Load32(secondAt);
    const uint32_t first = Load32(firstAt);
    // 52 bytes for each player {.., +16 the seconds as a human, +18 the infections, +20 the killed zombies}. The shorter time
    // comes first
    const uint32_t offsetOfSecond = uint32_t(uint16_t(second)) * 52;
    const uint32_t recordOfSecond = offsetOfSecond + engineState;
    const uint32_t secondTime = SignedShort(recordOfSecond + 16);
    const uint32_t offsetOfFirst = uint32_t(uint16_t(first)) * 52;
    const uint32_t recordOfFirst = offsetOfFirst + engineState;
    const uint32_t firstTime = SignedShort(recordOfFirst + 16);
    // Equal times: often two who were zombies from the start
    if (firstTime == secondTime)
    {
        const uint32_t secondInfections = SignedShort(recordOfSecond + 18);
        const uint32_t secondKills = SignedShort(recordOfSecond + 20);
        const uint32_t firstInfections = SignedShort(recordOfFirst + 18);
        const uint32_t firstKills = SignedShort(recordOfFirst + 20);
        // One of the first zombies of this round: who has turned more into zombies?
        if ((uint32_t(Load16(TlsSlot(ctx, tls::kGameEngineGlobals) + 57742)) & ShiftBit(uint32_t(uint16_t(first)))) != 0)
            return secondInfections - firstInfections;
        const uint32_t isFirstZombie = Call(ctx, base, player_is_zombie, first);
        // Zombies come before humans; two of them are compared by both numbers
        if (True(isFirstZombie))
        {
            const uint32_t isSecondZombieToo = Call(ctx, base, player_is_zombie, second);
            if (True(isSecondZombieToo))
                return firstKills - secondKills - secondInfections + firstInfections;
            return kNone;
        }
        // Two humans: the one who has killed fewer zombies comes first
        const uint32_t isSecondZombie = Call(ctx, base, player_is_zombie, second);
        if (True(isSecondZombie))
            return 1;
        return firstKills - secondKills;
    }
    return firstTime - secondTime;
})

// Deletes a flock and all animals in it.
//   In:  r3 flock: the number of the flock
//   Out: r3 = nothing of use
H3_REPLACE_INT(820D3370, flock_delete, {
    const uint32_t flock = ctx.r3.u32;
    GuestFrame frame(ctx, base, 48);
    uint32_t animal = Load32(TlsElement(ctx, tls::kFlocks, flock, 76) + 8);
    while (animal != kNone)
    {
        // +368 says what kind of thing moves it: 1 is an animal of a flock. Its own part of the data {which flock, +4 the next animal} stands
        // where +374 says
        const uint32_t data = Data(ctx, animal), part = Load32(data + 368) == 1 ? data + SignedShort(data + 374) : 0;
        // Look the next one up before deleting this one
        const uint32_t next = part != 0 ? Load32(part + 4) : kNone;
        if (part != 0)
            Store32(part, kNone);
        Call(ctx, base, object_delete, animal);
        animal = next;
    }
    return Call(ctx, base, datum_delete, TlsSlot(ctx, tls::kFlocks), flock);
})

// Is called when parts of the level are left: forgets which objects were seen there, and lets every part of the game clean up.
//   In:  r3 oldParts: one bit for each part that is left
//        r4 newParts: one bit for each part that stays
//   Out: r3 = nothing of use
H3_REPLACE_INT(820D5310, game_dispose_from_old_structure_bsp, {
    const uint32_t oldParts = ctx.r3.u32;
    GuestFrame frame(ctx, base, 64);
    uint32_t seenAt = TlsSlot(ctx, kGame) + 0xF838;
    // There are 16 parts at most, with 32 bytes for each: one bit for each of its 256 rooms. The first table says which rooms
    // players can see
    for (uint32_t part = 0; part < 16; ++part)
    {
        if ((ShiftBit(part) & oldParts) != 0)
            SetToZero(seenAt, 32);
        seenAt = seenAt + 32;
    }
    // The same for a second table, which effects and the weather look at
    uint32_t secondAt = TlsSlot(ctx, kGame) + 0xFA38;
    for (uint32_t partToo = 0; partToo < 16; ++partToo)
    {
        if ((ShiftBit(partToo) & oldParts) != 0)
            SetToZero(secondAt, 32);
        secondAt = secondAt + 32;
    }
    // And for a third one. (What it is for isn't known)
    uint32_t partOfThird = 0, thirdAt = TlsSlot(ctx, kGame) + 0xFC38;
    for (; partOfThird < 16; ++partOfThird, thirdAt += 32)
        if ((ShiftBit(partOfThird) & oldParts) != 0)
            SetToZero(thirdAt, 32);
    // Meanwhile nothing may be woken up in the physics
    Store32(kPhysicsLockCount, Load32(kPhysicsLockCount) + 1);
    // Call the function of every part of the game, from the last to the first
    constexpr uint32_t kFirstSystem = 0x82039808;
    for (uint32_t systemAt = kLastSystem; systemAt >= kFirstSystem; systemAt -= 48)
    {
        const uint32_t function = Load32(systemAt);
        // (The last two are only what is left from the loop above; the original hands them on by accident)
        if (function != 0)
            CallIndirect(ctx, base, function, oldParts, 0u, 1u, TlsSlot(ctx, kGame), partOfThird, thirdAt);
    }
    const uint32_t result = Call(ctx, base, objects_remove_forge_parts);
    Store32(kPhysicsLockCount, Load32(kPhysicsLockCount) - 1);
    Store32(TlsSlot(ctx, kGame) + 4, 0);
    return result;
})

// Tells all objects that a player is gone, or has another handle now. Each kind of object can have functions for that.
//   In:  r3 the player
//   Out: r3 = nothing of use
// (name unconfirmed)
H3_REPLACE_INT(820D6290, objects_note_player_gone, {
    constexpr uint32_t kParts = 172, kNoteLeaving = 124;  // the parts of a kind of object, and the 32nd function of a part
    const uint32_t player = ctx.r3.u32;
    GuestFrame frame(ctx, base, 112);
    // Go through all objects of the kinds that want to know it (one bit each; none: all kinds)
    const uint32_t search = frame.Address(0), kinds = Load32(kTypesThatNoteLeaving);
    BeginObjectSearch(search, kinds == 0 ? kNone : kinds);
    while (True(Call(ctx, base, object_iterator_next, search)))
    {
        const uint32_t object = Load32(search + 20);
        const uint32_t kind = Load32(kObjectTypes + uint32_t(Byte(Data(ctx, object) + 154)) * 4);
        // An object consists of parts (character, item, weapon ..), and each part has a list of functions
        for (uint32_t i = 0; Load32(kind + kParts + i * 4) != 0; ++i)
            if (const uint32_t function = Load32(Load32(kind + kParts + i * 4) + kNoteLeaving); function != 0)
                CallIndirect(ctx, base, function, object, player);
    }
    return ctx.r3.u32;
})

// Does nothing.
H3_REPLACE_INT(820DF844, unused_function_820df844, {
    return ctx.r3.u32;
})

// A character leaves the state in which something else has moved it: its body moves by itself again.
//   In:  r3 unit: the character
//   Out: r3 = nothing of use
H3_REPLACE_INT(820E0E80, motor_external_leave, {
    const uint32_t unit = ctx.r3.u32;
    const uint32_t data = Data(ctx, unit);
    const uint32_t partOffset = SignedShort(data + 358);
    const uint32_t part = partOffset + data;
    const uint32_t bits = SignedShort(part + 4);
    // Bit 2 of its movement: something else moves the body. If that isn't so, nothing has to be done
    if ((bits & 4) == 0)
        return unit;
    Store16(part + 4, bits & 0xFFFFFFFB);
    return Call(ctx, base, object_restart_body, unit, 0u);
})

// Does nothing.
H3_REPLACE_INT(820E0ECC, unused_function_820e0ecc, {
    return ctx.r3.u32;
})

// Does nothing.
H3_REPLACE_INT(820E20F0, unused_function_820e20f0, {
    return ctx.r3.u32;
})

// Is called when a level is left: deletes all objects, and marks all lists that belong to them as not in use.
//   Out: r3 = nothing of use
H3_REPLACE_INT(820E3C98, objects_dispose_from_old_map, {
    constexpr uint32_t kInUse = 41;                         // of a list (byte)
    constexpr uint32_t kKindsOfWidgets = 4, kWidgetKindSize = 64;
    constexpr uint32_t kNextPart = 236, kCleanUp = 40;      // of a kind of part that objects consist of
    GuestFrame frame(ctx, base, 48);
    const auto Close = [&](uint32_t slot) { Store8(TlsSlot(ctx, slot) + kInUse, 0); };
    const auto CloseIfUsed = [&](uint32_t slot) {
        if (Load8(TlsSlot(ctx, slot) + kInUse) != 0)
            Close(slot);
    };
    // The small things attached to objects, and the kinds of parts that objects consist of: each one may have something to clean up
    for (uint32_t i = 0; i < kKindsOfWidgets; ++i)
        if (const uint32_t cleanUp = Load32(kWidgetKinds + i * kWidgetKindSize); cleanUp != 0)
            CallIndirect(ctx, base, cleanUp);
    Close(tls::kWidgets);
    for (uint32_t part = Load32(kObjectTypeParts); part != 0; part = Load32(part + kNextPart))
        if (const uint32_t cleanUp = Load32(part + kCleanUp); cleanUp != 0)
            CallIndirect(ctx, base, cleanUp);
    Close(tls::kLights);
    CloseIfUsed(tls::kLightClusters);
    CloseIfUsed(tls::kClusterLights);

    // Nothing is kept for drawing any more
    const int32_t count = int32_t(Load32(kDrawDataCount));
    for (uint32_t i = 0, cacheAt = TlsSlot(ctx, tls::kObjectRenderData); int32_t(i) < count; ++i)
        Store32(cacheAt + i * 4, kNone);
    Call(ctx, base, memory_fill, TlsSlot(ctx, tls::kRecyclingVolumes), 0u, 328u);
    Close(tls::kRecyclingGroups);
    Call(ctx, base, recycling_clear);

    uint32_t leftover = TlsSlot(ctx, tls::kObjects);
    if (Load8(leftover + kInUse) != 0)
    {
        // Delete one object after the other: take its memory out of the pool, then the object out of the list
        uint32_t object = leftover = Call(ctx, base, data_next_handle, TlsSlot(ctx, tls::kObjects), kNone);
        while (object != kNone)
        {
            if (const uint32_t data = Data(ctx, object); data != 0)
            {
                Call(ctx, base, offset_list_unlink, TlsSlot(ctx, tls::kObjectPool), data - TlsSlot(ctx, tls::kObjectPool));
                Store32(ObjectEntry(ctx, object) + 12, 0);
            }
            Call(ctx, base, datum_delete, TlsSlot(ctx, tls::kObjects), object);
            // A handle: the mark of the entry (the upper 2 bytes) and its place in the list
            const uint32_t next = leftover = Call(ctx, base, data_next_index, TlsSlot(ctx, tls::kObjects), uint32_t(uint16_t(object + 1)));
            const uint32_t list = TlsSlot(ctx, tls::kObjects);
            object = next == kNone ? kNone : std::rotl(uint32_t(Load16(Load32(list + 68) + Load32(list + 36) * next)), 16) | next;
        }
        Close(tls::kObjects);
    }
    // The lists of what is where
    CloseIfUsed(tls::kCollideableClusters);
    CloseIfUsed(tls::kClusterCollideables);
    CloseIfUsed(tls::kNoncollideableClusters);
    CloseIfUsed(tls::kClusterNoncollideables);
    return leftover;
})

// Empties the coarse search for objects when a part of the level is left.
//   Out: r3 = its memory
H3_REPLACE_INT(820E40E8, object_broadphase_dispose_from_old_structure_bsp, {
    GuestFrame frame(ctx, base, 16);
    Call(ctx, base, memory_fill, TlsSlot(ctx, tls::kObjectBroadphase), 0u, 0x321D0u);
    Store8(TlsSlot(ctx, tls::kObjectBroadphase) + 205261, 0);
    return TlsSlot(ctx, tls::kObjectBroadphase);
})

// Changes the speed of a character by a push, if the ground lets it.
//   In:  r3 movement: the character's movement
//        r4 unit: the character
//   Out: r3 = nothing of use
// (name unconfirmed)
H3_REPLACE_INT(822F49E0, character_apply_push, {
    const uint32_t movement = ctx.r3.u32, unit = ctx.r4.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 80);
    // F0 the speed of its own movement, F16 the speed of what it stands on
    Call(ctx, base, object_get_relative_velocities, unit, frame.Address(0), 0u, frame.Address(16), 0u);
    const uint32_t mustSlowDown = Call(ctx, base, push_limit_speed, movement, frame.Address(0));
    uint32_t left = mustSlowDown;
    // The own speed was changed: the new speed of the body is both together
    if (True(mustSlowDown))
    {
        StoreFloat(frame.Address(32), Single(Real(frame.Address(16)) + Real(frame.Address(0))));
        StoreFloat(frame.Address(36), Single(Real(frame.Address(20)) + Real(frame.Address(4))));
        StoreFloat(frame.Address(40), Single(Real(frame.Address(24)) + Real(frame.Address(8))));
        left = Call(ctx, base, object_set_velocities_and_wake, unit, frame.Address(32), 0u);
    }
    // Only a character (type 0) has bit 14 of +1096: it says that it moves on its own now
    if ((ShiftBit(uint32_t(Load8(ObjectEntry(ctx, unit) + 3))) & 1) == 0)
        return left;
    const uint32_t data = Data(ctx, unit);
    Store16(data + 1096, uint32_t(Load16(data + 1096)) | 0x4000);
    return left;
})
