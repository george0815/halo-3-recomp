// Functions for the bombs in matches of Assault, for drawing the picture in parts, for achievements, and for the file that is written when the
// game crashes.
//
// They call other functions of the game or change its memory, in the same order as the original.
// H3Native/README.md explains how to read these functions; names are guesses.

#include "game/game_state_layout.h"
#include "game/match_news.h"
#include "game/match_statistics_layout.h"
#include "objects/call_helpers.h"
#include "replace.h"
#include "types/menu_names.h"
#include "types/simulation_kinds.h"
#include "types/string_names.h"
#include "types/variables_drawing.h"
#include "types/variables_levels.h"
#include "types/variables_matches.h"
#include "types/variables_menus.h"
#include "types/variables_network.h"
#include "types/variables_players.h"
#include "types/variables_program.h"

#include <algorithm>
#include <bit>
#include <cmath>
#include <cstdint>

namespace names = h3::native::names;  // the game's own names for parts, animations and values

namespace matches = h3::native::matches;  // the game's own names of texts for multiplayer matches

namespace simulation = h3::native::simulation;  // how this console works together with others

H3_GAME_FUNCTION(820807A0, game_is_playback);
H3_GAME_FUNCTION(8208A698, user_is_online_guest);
H3_GAME_FUNCTION(8209A080, object_get_origin);
H3_GAME_FUNCTION(820A7970, players_iterator_next_active);
H3_GAME_FUNCTION(820A8458, player_let_come_back_now);
H3_GAME_FUNCTION(820A8988, object_changed);
H3_GAME_FUNCTION(820A94D0, object_get_root_location);
H3_GAME_FUNCTION(820AC748, object_try_and_get_and_verify_type);
H3_GAME_FUNCTION(820AC7C0, datum_try_and_get);
H3_GAME_FUNCTION(820F4318, object_placement_data_initialize);
H3_GAME_FUNCTION(820F53B0, object_set_vector_192);
H3_GAME_FUNCTION(82103118, object_iterator_next);
H3_GAME_FUNCTION(82110A98, objects_detach);
H3_GAME_FUNCTION(82147098, view_draw_whole);
H3_GAME_FUNCTION(8214C8A8, render_target_choose);
H3_GAME_FUNCTION(8214C918, drawing_table_find_entry);
H3_GAME_FUNCTION(8214CAA8, device_set_render_target_entrance);
H3_GAME_FUNCTION(82168618, depth_target_choose);
H3_GAME_FUNCTION(8216EC10, picture_clear);
H3_GAME_FUNCTION(82177748, surface_copy_to_memory);
H3_GAME_FUNCTION(82185D90, screen_step_draw);
H3_GAME_FUNCTION(821909C0, screen_draw_scene_overlay);
H3_GAME_FUNCTION(821A7D48, visibility_clear_marks);
H3_GAME_FUNCTION(821B7030, user_is_present);
H3_GAME_FUNCTION(821C2700, game_options_find_player);
H3_GAME_FUNCTION(821E0818, player_belongs_to_this_console);
H3_GAME_FUNCTION(821EC2E8, data_initialize);
H3_GAME_FUNCTION(822085C8, engine_round_counts);
H3_GAME_FUNCTION(82208C38, player_add_points);
H3_GAME_FUNCTION(8220A158, game_engine_put_object_at_place);
H3_GAME_FUNCTION(8220A290, engine_record_find);
H3_GAME_FUNCTION(822342D8, effect_start_at_place);
H3_GAME_FUNCTION(82244BB8, statistics_add);
H3_GAME_FUNCTION(82245250, statistics_note_player_place);
H3_GAME_FUNCTION(82247518, statistics_award_achievement);
H3_GAME_FUNCTION(8224FC40, game_event_send);
H3_GAME_FUNCTION(82250188, player_find_weapon_of_type);
H3_GAME_FUNCTION(82277C80, give_medal);
H3_GAME_FUNCTION(82277F40, team_is_active);
H3_GAME_FUNCTION(82278110, team_get_role);
H3_GAME_FUNCTION(822A2F60, bomb_match_find_goal);
H3_GAME_FUNCTION(822A30C0, bomb_match_find_player_in_area);
H3_GAME_FUNCTION(822A31C8, bomb_match_show_effects);
H3_GAME_FUNCTION(822A34A0, bomb_match_release_bomb);
H3_GAME_FUNCTION(822A3578, bomb_match_explode);
H3_GAME_FUNCTION(822A38A8, flag_places_find_active);
H3_GAME_FUNCTION(822A3C60, screenshot_set_part);
H3_GAME_FUNCTION(822A3EF8, screenshot_begin_part);
H3_GAME_FUNCTION(822A40A8, screenshot_finish_part);
H3_GAME_FUNCTION(822A46E8, screenshot_clear_sum);
H3_GAME_FUNCTION(822A4A80, screenshot_make_glow_of_part);
H3_GAME_FUNCTION(822A4E30, screenshot_begin_sum);
H3_GAME_FUNCTION(822A4F70, screenshot_add_to_sum);
H3_GAME_FUNCTION(822A6618, user_unlock_achievement);
H3_GAME_FUNCTION(822A6760, achievement_is_allowed);
H3_GAME_FUNCTION(822A7188, crash_file_write_parts);
H3_GAME_FUNCTION(822A83C8, crash_file_write_memory_list);
H3_GAME_FUNCTION(822A84E8, crash_file_write_memory_and_pieces);
H3_GAME_FUNCTION(822A8798, crash_file_write_memory_64);
H3_GAME_FUNCTION(822A8A60, crash_file_write_all_memory);
H3_GAME_FUNCTION(822A8CC0, minidump_write_memory_places);
H3_GAME_FUNCTION(822A8E70, crash_file_write_pieces);
H3_GAME_FUNCTION(822A8F10, minidump_write_other_memory_places);
H3_GAME_FUNCTION(822A9198, minidump_write_other_memory);
H3_GAME_FUNCTION(822A9308, minidump_write_module_memory_places);
H3_GAME_FUNCTION(822A95A0, minidump_write_module_memory);
H3_GAME_FUNCTION(822A9798, crash_file_get_modules_size);
H3_GAME_FUNCTION(822A9898, minidump_write_word);
H3_GAME_FUNCTION(822A99F8, minidump_write_text);
H3_GAME_FUNCTION(822A9D18, minidump_describe_exception);
H3_GAME_FUNCTION(822A9DF8, minidump_add_stream);
H3_GAME_FUNCTION(822A9F28, minidump_count_memory_left_out);
H3_GAME_FUNCTION(822E4828, flag_match_player_killed);
H3_GAME_FUNCTION(822E6450, flag_set_defending_team);
H3_GAME_FUNCTION(822E7020, player_is_in_enemy_flag_area);
H3_GAME_FUNCTION(822FE9B8, game_area_is_on);
H3_GAME_FUNCTION(822FF3D8, minidump_swap_system);
H3_GAME_FUNCTION(822FF5E0, minidump_swap_exception);
H3_GAME_FUNCTION(822FF720, minidump_swap_module);
H3_GAME_FUNCTION(82318A80, object_move_and_tell);
H3_GAME_FUNCTION(8231AE90, object_attach_to_marker);
H3_GAME_FUNCTION(82336BC0, damage_area);
H3_GAME_FUNCTION(82351D30, area_contains_point);
H3_GAME_FUNCTION(82351E38, player_is_in_area);
H3_GAME_FUNCTION(823A5458, user_give_achievement);
H3_GAME_FUNCTION(823A97C0, engine_state_note_change);
H3_GAME_FUNCTION(823AAE90, weapon_tell_effect_at_place);
H3_GAME_FUNCTION(82456778, picture_make_glow);
H3_GAME_FUNCTION(82495220, session_find_game_list);
H3_GAME_FUNCTION(8258E5C0, memory_fill);  // memset
H3_GAME_FUNCTION(825A3DF0, D3DDevice_BlockUntilIdle);

namespace
{
    using namespace h3::native::objects::call_helpers;
    using namespace h3::native::vars;
    namespace objects = h3::native::objects;
    namespace tls = h3::native::game::tls;  // the list of each thread: where the parts of the game's state are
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
    constexpr uint32_t kUpX = 0x8203AAE4;  // its x
    constexpr uint32_t kFileWriter = 0x820428D8;  // the functions for writing a file
    constexpr uint32_t kAllowsGlow = 0x82737654;  // 1 when the glow may be drawn
    constexpr uint32_t kPictureCount = 0x828C433C;  // how many pictures are taken for one
    constexpr uint32_t kShowsScreen = 0x828C4346;  // 1 to draw the screen as well
    constexpr uint32_t kIsAveraging = 0x828C434C;  // 1 to put several pictures into one
    constexpr uint32_t kResultAchievements = 0x82A357CA;  // what each of them has reached in the match

    namespace match_news = h3::native::game::match_news;
    namespace statistics = h3::native::game::statistics;
}

// Looks after a bomb, once in every tick. A bomb that was dropped comes back to its place after a while. One that is planted explodes when
// its fuse has burned down, unless a player of the other team stands there long enough to disarm it.
//   In:  r4 entry: the bomb: {object, +4 its place, .., +12 who carries it}
//   Out: r3 = 1 if the bomb must go back to its place, or has exploded
// (name unconfirmed)
H3_REPLACE_INT(822A1D20, bomb_match_update_bomb, {
    const uint32_t entry = ctx.r4.u32;
    GuestFrame frame(ctx, base, 176);
    enum Mark : uint32_t { kIsAway = 1, kIsArmed = 4 };
    constexpr uint32_t kTimeChanged = 0x2000, kArmingChanged = 0x1000, kMarksChanged = 0x4000;
    const int32_t resetSeconds = Short(Load32(kBombRules) + 444);
    const uint32_t bomb = Data(ctx, Load32(entry)), team = SignedShort(bomb + 390);
    // Only on the console that leads the match
    if (team > 8 || Load8(TlsSlot(ctx, kGame) + 20) == simulation::kClient)
        return 0;
    // Each team's bomb has a few values in the state of the match
    const auto Match = [&] { return TlsSlot(ctx, tls::kGameEngineGlobals); };
    const uint32_t marksAt = team + 63502, secondsAt = team * 2 + 63484, ticksAt = team * 2 + 63548, armingAt = team * 4 + 63448;
    const uint32_t carrier = Load32(entry + 12), marks = Load8(Match() + marksAt);
    // Counts ticks, and out of them seconds. Tells when so many seconds are over
    const auto CountTo = [&](int32_t most)
    {
        const uint32_t ticks = Match() + ticksAt, seconds = Match() + secondsAt;
        Store16(ticks, Load16(ticks) + 1);
        if (Short(ticks) < Short(TlsSlot(ctx, kGameTime) + 4))
            return false;
        Store16(seconds, Load16(seconds) + 1);
        Call(ctx, base, engine_state_note_change, kTimeChanged);
        Store16(Match() + ticksAt, kNone);
        return Short(Match() + secondsAt) >= most;
    };
    const auto ChangeArming = [&](uint32_t by)
    {
        Store32(Match() + armingAt, Load32(Match() + armingAt) + by);
        Call(ctx, base, engine_state_note_change, kArmingChanged);
    };
    const auto Disarm = [&]
    {
        Store8(Match() + marksAt, Load8(Match() + marksAt) & ~uint32_t(kIsArmed));
        Call(ctx, base, engine_state_note_change, kMarksChanged);
    };
    // Note for the statistics where the one who carries it goes
    if (carrier != kNone)
        Call(ctx, base, statistics_note_player_place, carrier, 2u, SignedShort(entry + 4));

    if ((marks & kIsArmed) == 0)
    {
        // While it isn't lost, the time until it comes back stands still
        const bool isLost = carrier == kNone && (marks & kIsAway) != 0;
        if (!isLost && Short(Match() + secondsAt) != -1)
        {
            Store16(Match() + ticksAt, kNone);
            Store16(Match() + secondsAt, kNone);
            Call(ctx, base, engine_state_note_change, kTimeChanged);
        }
        // Carried to where it must be brought: it is being armed
        if (carrier != kNone && True(Call(ctx, base, player_is_in_enemy_flag_area, Load32(entry + 12), 0u)))
            return 0;
        // It lies somewhere: it comes back after a time, but not while it still moves
        bool isOver = isLost && resetSeconds > 0 && CountTo(resetSeconds);
        if ((Load32(bomb + 4) & 0x100) == 0 && Load8(bomb + 20) == 255)
            isOver = false;
        // What was already done to arm it is lost again, tick by tick
        if (int32_t(Load32(Match() + armingAt)) > 0)
            ChangeArming(kNone);
        return isOver ? 1 : 0;
    }

    // The bomb is armed, and its fuse burns: +450 of the rules says for how many seconds
    const bool hasExploded = CountTo(Short(Load32(kBombRules) + 450));
    if (hasExploded)
    {
        Call(ctx, base, bomb_match_explode, team);
        Disarm();
        Store8(Match() + 63428, 1);
    }
    // At whose place does it lie, and does a player of that team stand there to disarm it?
    const uint32_t found = frame.Address(0);
    Store32(found, 0);
    const uint32_t goal = Call(ctx, base, bomb_match_find_goal, Load32(entry), found);
    const uint32_t goalPlace = Load32(found);
    Store32(found, 0);
    if (!True(Call(ctx, base, bomb_match_find_player_in_area, goalPlace, goal, found)))
    {
        // Nobody: whatever was already done of that is lost again, tick by tick
        if (int32_t(Load32(Match() + armingAt)) < Short(TlsSlot(ctx, kGameTime) + 4) * Short(Load32(kBombRules) + 448))
            ChangeArming(1);
        return hasExploded ? 1 : 0;
    }
    // One tick less until it is disarmed
    if (int32_t(Load32(Match() + armingAt)) > 0)
    {
        ChangeArming(kNone);
        return hasExploded ? 1 : 0;
    }
    // Disarmed. The statistics count that for the player (21), and everybody is told (12)
    Disarm();
    const uint32_t savior = Load32(found), saviorData = TlsElement(ctx, kPlayers, savior, 880);
    if (saviorData != 0)
        Call(ctx, base, statistics_add, uint32_t(uint16_t(savior)), Load32(saviorData + 312), 21u, 1u);
    const uint32_t event = frame.Address(16);
    match_news::Send(ctx, base, event,
        { .kind = match_news::kAssault, .which = match_news::assault::kBombDisarmed, .player = savior, .team = Load32(saviorData + 312) });
    Call(ctx, base, bomb_match_release_bomb, team);
    // The rules can say that a disarmed bomb goes back to its place at once
    return hasExploded || (Load16(Load32(kBombRules) + 432) & 1) != 0 ? 1 : 0;
})

// Says which announcement belongs to a kill: number 41 if the victim carried a bomb.
//   In:  r4 player: who killed
//        r5 victim: who was killed
//        r6 isFriend: 1 if they are in one team
//   Out: r3 = the number, or kNone
// (name unconfirmed)
H3_REPLACE_INT(822A2180, bomb_match_get_kill_sound, {
    const uint32_t player = ctx.r4.u32, victim = ctx.r5.u32, isFriend = ctx.r6.u32;
    GuestFrame frame(ctx, base, 16);
    // Only for killing an enemy who had a bomb in the hands (a weapon of kind 1)
    if (player == kNone || victim == kNone || True(isFriend))
        return kNone;
    const uint32_t victimBomb = Call(ctx, base, player_find_weapon_of_type, victim, 1u);
    if (victimBomb != kNone)
        return 41;
    return kNone;
})

// Does what is needed in Assault when a player was killed: first the same as in a match with flags, then a medal for killing whoever carried
// a bomb.
//   In:  r3 engine: the rules of the match
//        r4 player: who killed
//        r5 killerObject: the character that did it
//        r6 victim: who was killed
//        r7 isFriend: 1 if they are in one team
//        r8 how: one bit for each special thing about the kill
//   Out: r3 = what the last function leaves
// (name unconfirmed)
H3_REPLACE_INT(822A21E0, bomb_match_player_killed, {
    const uint32_t engine = ctx.r3.u32, player = ctx.r4.u32, victim = ctx.r6.u32, isFriend = ctx.r7.u32;
    const uint32_t how = ctx.r8.u32;
    GuestFrame frame(ctx, base, 48);
    const uint32_t done = Call(ctx, base, flag_match_player_killed, engine, player, 0u, victim, isFriend, how);
    if (player == kNone)
        return done;
    if (victim == kNone)
        return done;
    // No medal for killing a friend, and none if nobody did it
    if (True(isFriend))
        return done;
    const uint32_t victimBomb = Call(ctx, base, player_find_weapon_of_type, victim, 1u);
    if (victimBomb == kNone)
        return victimBomb;
    Store32(frame.Address(0), 0);
    // 47 is the medal; its mark for the screen goes to the frame, where nobody reads it
    return Call(ctx, base, give_medal, 47u, uint32_t(uint16_t(player)), player, victim, frame.Address(0));
})

// Tells whether a team has a bomb in this match; number 8 is the one that belongs to nobody.
//   In:  r4 the team
//   Out: r3 = 1 or 0
// (name unconfirmed)
H3_REPLACE_INT(822A2258, bomb_match_has_bomb, {
    const uint32_t team = ctx.r4.u32;
    GuestFrame frame(ctx, base, 16);
    // +63446: bit 1 = there is only one bomb, which belongs to nobody (number 8); bit 0 = only one team has one
    if (team <= 7)
    {
        const uint32_t marks = Load16(TlsSlot(ctx, tls::kGameEngineGlobals) + 63446);
        if (((marks >> 1) & 1) != 0)
            return 0;
        const uint32_t isPlaying = Call(ctx, base, team_is_active, team);
        if (!True(isPlaying))
            return 0;
        if ((marks & 1) != 0)
            // +63432 is the team that defends; the other one has the bomb
            return ((Load32(TlsSlot(ctx, tls::kGameEngineGlobals) + 63432) - team) != 0 ? 1u : 0u);
        return 1;
    }
    if (team == 8)
        return (uint32_t(Load16(TlsSlot(ctx, tls::kGameEngineGlobals) + 63446)) >> 1) & 1;
    return 0;
})

// Prepares the copy of what the other consoles were told about a match of Assault: nothing is known yet, and the first team defends.
//   In:  r3 engine: the rules of the match
//        r5 out: the copy, 136 bytes
//   Out: r3 = what the last function leaves
// (name unconfirmed)
H3_REPLACE_INT(822A2358, bomb_match_share_begin, {
    const uint32_t engine = ctx.r3.u32, out = ctx.r5.u32;
    GuestFrame frame(ctx, base, 32);
    // First what every kind of game writes
    Call(ctx, base, memory_fill, out, 0u, 136u);
    const uint32_t done = CallMethod(ctx, base, engine, 248, out);
    // The first team that plays
    const uint32_t teams = Load16(TlsSlot(ctx, tls::kGameEngineGlobals) + 12);
    for (uint32_t team = 0; team < 8; ++team)
    {
        if ((ShiftBit(team) & teams) == 0)
            continue;
        Store32(out + 44, team);
        // No bomb is lost
        Store32(out + 48, kNone);
        Store32(out + 52, kNone);
        Store32(out + 56, kNone);
        Store32(out + 60, kNone);
        Store16(out + 64, kNone);
        // Nothing is noted yet in any of the 9 places
        FillWords(out + 96, kNone, 9);
        return done;
    }
    // No team plays
    Store32(out + 44, kNone);
    Store32(out + 48, kNone);
    Store32(out + 52, kNone);
    Store32(out + 56, kNone);
    Store32(out + 60, kNone);
    Store16(out + 64, kNone);
    // Nothing is noted yet in any of the 9 places
    FillWords(out + 96, kNone, 9);
    return done;
})

// Compares the state of a match of Assault with what the other consoles were told last, notes the new values there, and says what has changed.
//   In:  r3 engine: the rules of the match
//        r4 changed: which values shall be compared, one bit each; gets the ones that are different
//        r6 told: what the others were told {.., +44 the team that defends, +48 seconds that each bomb has been lying or armed, +66 how
//          far it is armed, +84 its marks, +96 who has planted it, +132 marks of the match}
//   Out: r3 = 1 if it worked
// (name unconfirmed)
H3_REPLACE_INT(822A2430, bomb_match_share_collect, {
    const uint32_t engine = ctx.r3.u32, changed = ctx.r4.u32, told = ctx.r6.u32;
    GuestFrame frame(ctx, base, 32);
    constexpr uint32_t kUsual = 0x3F;  // the values that every kind of game has
    enum Value : uint32_t { kDefender = 0x40, kGameMarks = 0x800, kArming = 0x1000, kSeconds = 0x2000, kMarks = 0x4000, kPlanter = 0x8000 };
    constexpr uint32_t kBombs = 9;
    const uint32_t foundAt = frame.Address(0), usual = Load32(changed) & kUsual;
    Store32(foundAt, 0);
    uint32_t last = engine;
    if (usual != 0)
        last = CallMethod(ctx, base, engine, 252, usual, foundAt, told, 0u);
    const auto IsAsked = [&](uint32_t value) { return (Load32(changed) & value) != 0; };
    const auto Note = [&](uint32_t value) { Store32(foundAt, Load32(foundAt) | value); };
    const uint32_t globals = TlsSlot(ctx, tls::kGameEngineGlobals);
    if (const uint32_t defender = Load32(globals + 63432); IsAsked(kDefender) && Load32(told + 44) != defender)
    {
        Store32(told + 44, defender);
        Note(kDefender);
    }
    // For how many seconds each bomb has been lying somewhere, or its fuse has burned
    for (uint32_t i = 0; IsAsked(kSeconds) && i < kBombs; ++i)
        if (const uint32_t seconds = Load16(globals + 0xF7FC + i * 2); Load16(told + 48 + i * 2) != seconds)
        {
            Store16(told + 48 + i * 2, seconds);
            Note(kSeconds);
        }
    // How far each one is armed, or how long it still takes to disarm it
    for (uint32_t i = 0; IsAsked(kArming) && i < kBombs; ++i)
        if (const uint32_t arming = Load32(globals + 0xF7D8 + i * 4); SignedShort(told + 66 + i * 2) != arming)
        {
            Store16(told + 66 + i * 2, arming);
            Note(kArming);
        }
    // The marks of each one: 1 it isn't at its place, 4 it is armed
    for (uint32_t i = 0; IsAsked(kMarks) && i < kBombs; ++i)
        if (const uint32_t marks = Load8(globals + 0xF80E + i); Load8(told + 84 + i) != marks)
        {
            Store8(told + 84 + i, marks);
            Note(kMarks);
        }
    // Who has planted each one. Only the place of the player is sent, not the upper half of the number, which may be different on other consoles
    for (uint32_t i = 0; IsAsked(kPlanter) && i < kBombs; ++i)
    {
        const uint32_t player = Load32(globals + 0xF818 + i * 4), planter = player != kNone ? player & 0xFFFF : kNone;
        if (Load32(told + 96 + i * 4) == planter)
            continue;
        Store32(told + 96 + i * 4, planter);
        Note(kPlanter);
    }
    // The marks of the whole game
    uint32_t found = Load32(foundAt);
    if (const uint32_t gameMarks = Load16(globals + 63444); IsAsked(kGameMarks) && Load16(told + 132) != gameMarks)
    {
        Store16(told + 132, gameMarks);
        found |= kGameMarks;
    }
    Store32(changed, found);
    return last;
})

// Takes what another console has sent about the state of a match of Assault.
//   In:  r3 engine: the rules of the match
//        r4 changed: which values were sent, one bit each
//        r6 sent: the values, as in the function before
//   Out: r3 = 1 if it worked
// (name unconfirmed)
H3_REPLACE_INT(822A26B0, bomb_match_share_take, {
    const uint32_t engine = ctx.r3.u32, changed = ctx.r4.u32, sent = ctx.r6.u32;
    GuestFrame frame(ctx, base, 48);
    constexpr uint32_t kBombs = 9;
    // Which values were sent
    constexpr uint32_t kForAllGames = 0x3F, kDefender = 0x40, kGameMarks = 0x800, kArming = 0x1000, kSeconds = 0x2000, kBombMarks = 0x4000;
    constexpr uint32_t kPlanters = 0x8000;
    const uint32_t engines = TlsSlot(ctx, tls::kGameEngineGlobals);
    uint32_t isDone = 1;
    // First what every kind of game takes over
    if ((changed & kForAllGames) != 0)
        isDone = True(CallMethod(ctx, base, engine, 256, changed & kForAllGames, sent, sent)) ? 1 : 0;
    // Which team defends
    if (const uint32_t defender = Load32(sent + 44); (changed & kDefender) != 0 && Load32(engines + 63432) != defender)
        Call(ctx, base, flag_set_defending_team, defender);
    // For how many seconds each of the nine bombs has been lying somewhere, or its fuse has burned
    if ((changed & kSeconds) != 0)
        CopyBytes(engines + 0xF7FC, sent + 48, kBombs * 2);
    // How far each bomb is armed, or how long it still takes to disarm it
    if ((changed & kArming) != 0)
        for (uint32_t i = 0; i < kBombs; ++i)
            Store32(engines + 0xF7D8 + i * 4, SignedShort(sent + 66 + i * 2));
    // The marks of each bomb: 1 it isn't at its place, 4 it is armed
    if ((changed & kBombMarks) != 0)
        CopyBytes(engines + 0xF80E, sent + 84, kBombs);
    // Who has planted each bomb. Only the place in the list of players was sent; the number needs the mark that the player has here
    const auto PlayerAt = [&](uint32_t place) -> uint32_t
    {
        const uint32_t players = TlsSlot(ctx, kPlayers);
        if (int32_t(place) < 0 || int32_t(place) >= int32_t(Load32(players + 56)))
            return kNone;
        const uint32_t mark = Load16(Load32(players + 68) + place * Load32(players + 36));
        return mark != 0 ? mark << 16 | place : kNone;
    };
    if ((changed & kPlanters) != 0)
        for (uint32_t i = 0; i < kBombs; ++i)
            Store32(engines + 0xF818 + i * 4, PlayerAt(Load32(sent + 96 + i * 4)));
    // The marks of the whole game
    if ((changed & kGameMarks) != 0)
        Store16(engines + 63444, Load16(sent + 132));
    return isDone;
})

// Tells for the display on a bomb how far it is armed.
//   In:  r3 bomb: the object
//   Out: f1 = 0 nobody has begun, 1 it is armed
// (name unconfirmed)
H3_REPLACE_DOUBLE(822A2C28, bomb_get_arming_share, {
    const uint32_t bomb = ctx.r3.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    constexpr uint32_t kIsArmed = 4;
    // +446 of the rules: how many seconds it takes to arm a bomb; at least 1, because it is divided by it
    const double seconds = std::max(ToReal(SignedShort(Load32(kBombRules) + 446)), Real(kOne));
    // +390 is the number of the bomb, which is the team that it belongs to
    const uint32_t team = SignedShort(Data(ctx, bomb) + 390), globals = TlsSlot(ctx, tls::kGameEngineGlobals);
    if (team == kNone)
        return Real(kZero);
    if ((Load8(globals + 63502 + team) & kIsArmed) != 0)
        return Real(kOne);
    // +63448: for how many ticks somebody has already armed it. +8 of the time is how many seconds a tick takes
    const uint32_t ticks = std::max(int32_t(Load32(globals + 63448 + team * 4)), 0);
    return Single(Single(Real(TlsSlot(ctx, kGameTime) + 8) / seconds) * ToReal(ticks));
})

// Plants a bomb that a player has armed: it goes out of the player's hands to its place at the goal, and everybody is told. From now on its fuse
// burns.
//   In:  r3 bomb: the object
//        r4 player: who plants it
//        r5 place: the area where the player stands, 100 bytes {.., +64 the middle, .., +96 the object that marks it}
//   Out: r3 = what the last function leaves
// (name unconfirmed)
H3_REPLACE_INT(822A2D00, bomb_match_plant_bomb, {
    const uint32_t bomb = ctx.r3.u32, player = ctx.r4.u32, area = ctx.r5.u32;
    constexpr uint32_t kMatchBits = 63444, kIsMoving = 1 << 0;                                          // in the state of the match
    constexpr uint32_t kPlanter = 0xF818, kTicksLeft = 0xF7D8, kSecondsLeft = 0xF7FC, kQuietFor = 0xF83C;  // the same: one entry for each team's bomb
    constexpr uint32_t kPlanterChanged = 0x8000, kTicksChanged = 0x1000, kSecondsChanged = 0x2000, kObjectChanged = 0x800;
    constexpr uint32_t kBombsPlanted = 19, kMedal = 46;
    GuestFrame frame(ctx, base, 160);
    const uint32_t team = SignedShort(Data(ctx, bomb) + 390);
    if (team == kNone)
        return bomb;
    const auto Match = [&] { return TlsSlot(ctx, tls::kGameEngineGlobals); };
    const auto TeamOf = [&](uint32_t who) { return Load32(TlsElement(ctx, kPlayers, who, 880) + 312); };

    // The statistics count it, and there is a medal
    const uint32_t none = frame.Address(0);
    Call(ctx, base, statistics_add, player & 0xFFFF, TeamOf(player), kBombsPlanted, 1u);
    Store32(none, 0);
    Call(ctx, base, give_medal, kMedal, player & 0xFFFF, player, kNone, none);

    // The bomb goes to the middle of the area. While this bit is set, it isn't told as news that the player loses the bomb
    const uint32_t middle = frame.Address(8);
    Copy(middle, area + 64, 12);
    Store16(Match() + kMatchBits, Load16(Match() + kMatchBits) | kIsMoving);
    Call(ctx, base, game_engine_put_object_at_place, bomb, middle);
    Store16(Match() + kMatchBits, Load16(Match() + kMatchBits) & ~kIsMoving);
    // It is fastened to the object that marks the area
    Call(ctx, base, object_attach_to_marker, Load32(area + 96), matches::kSpawn, bomb, matches::kSpawn);
    Call(ctx, base, object_changed, bomb, kObjectChanged);

    // Note who has planted it; that player gets the point later
    Store32(Match() + kPlanter + team * 4, player);
    Call(ctx, base, engine_state_note_change, kPlanterChanged);
    // The fuse starts from its beginning. +448 of the rules: how many seconds it takes to disarm the bomb
    Store32(Match() + kTicksLeft + team * 4, SignedShort(TlsSlot(ctx, kGameTime) + 4) * SignedShort(Load32(kBombRules) + 448));
    Call(ctx, base, engine_state_note_change, kTicksChanged);
    Store16(Match() + kSecondsLeft + team * 2, kNone);
    Call(ctx, base, engine_state_note_change, kSecondsChanged);
    Store16(Match() + kQuietFor + team * 2, kNone);
    Call(ctx, base, engine_state_note_change, kSecondsChanged);

    // Tell everybody who has planted a bomb, and at whose place
    const uint32_t news = frame.Address(32), marker = Load32(area + 96);
    match_news::Fill(news, { .kind = match_news::kAssault, .which = match_news::assault::kBombPlanted, .player = player, .team = TeamOf(player) });
    // The marker's part for matches (+340) has the number of its team at +10
    const uint32_t markerData = Call(ctx, base, object_try_and_get_and_verify_type, marker, kNone);
    uint32_t markerMatchData = 0;
    if (markerData != 0 && SignedShort(markerData + 340) != kNone)
        markerMatchData = markerData + SignedShort(markerData + 340);
    Store32(news + match_news::kOtherTeam, SignedShort(Match() + 16 + Load16(markerMatchData + 10) * 2));
    Call(ctx, base, game_event_send, news);

    // Forget who has moved the bomb last {the player, +4 the object, +8 (byte) the team, ..}
    const uint32_t mover = frame.Address(8);
    FillWords(mover, kNone, 2);
    Store32(mover + 8, 0);
    Store8(mover + 8, kNone);
    return Call(ctx, base, object_set_vector_192, bomb, mover, 1u);
})

// Finds out in whose place an armed bomb lies.
//   In:  r3 bomb: the object
//        r4 out: gets the area in which it lies, or 0 if that isn't wanted
//   Out: r3 = whose place, or 9 if it isn't armed or lies elsewhere
// (name unconfirmed)
H3_REPLACE_INT(822A2F60, bomb_match_find_goal, {
    const uint32_t bomb = ctx.r3.u32, out = ctx.r4.u32;
    GuestFrame frame(ctx, base, 80);
    constexpr uint32_t kTeams = 9, kPlaceBytes = 316, kAreaBytes = 100, kIsArmed = 4;
    const uint32_t globals = TlsSlot(ctx, tls::kGameEngineGlobals), team = SignedShort(Data(ctx, bomb) + 390);
    if (team == kNone || (Load8(globals + 63502 + team) & kIsArmed) == 0)
        return kTeams;
    // Where is the bomb?
    const uint32_t position = frame.Address(0);
    Call(ctx, base, object_get_origin, bomb, position);
    const auto IsIn = [&](uint32_t area) { return True(Call(ctx, base, area_contains_point, position, area)); };
    // A place for each team: {three areas of 100 bytes, +300 how many are used, ..}
    for (uint32_t i = 0; i < kTeams; ++i)
    {
        const uint32_t place = globals + 0xE18C + i * kPlaceBytes;
        if (int32_t(Load32(place + 300)) <= 0 || !True(Call(ctx, base, engine_round_counts)))
            continue;
        // One of the areas may be the only one that counts now
        if (const uint32_t active = Call(ctx, base, flag_places_find_active, place); active != 0)
        {
            if (IsIn(active))
                return i;
            continue;
        }
        for (uint32_t j = 0; int32_t(j) < int32_t(Load32(place + 300)); ++j)
        {
            const uint32_t area = place + j * kAreaBytes;
            if (!IsIn(area))
                continue;
            if (out != 0)
                Store32(out, area);
            return i;
        }
    }
    return kTeams;
})

// Finds a player of a team who stands in an area and doesn't sit in a vehicle: somebody who can disarm the bomb there.
//   In:  r3 the area
//        r4 the team
//        r5 out: gets the player
//   Out: r3 = 1 if there is one
// (name unconfirmed)
H3_REPLACE_INT(822A30C0, bomb_match_find_player_in_area, {
    const uint32_t area = ctx.r3.u32, team = ctx.r4.u32, out = ctx.r5.u32;
    GuestFrame frame(ctx, base, 96);
    Store32(frame.Address(12), kNone);
    Store32(frame.Address(8), kNone);
    Store32(frame.Address(4), TlsSlot(ctx, kPlayers));
    // Go through all entries of the table that are in use and take part
    while (True(Call(ctx, base, players_iterator_next_active, frame.Address(0))))
    {
        const uint32_t playerTeam = Call(ctx, base, team_get_role, Load32(Load32(frame.Address(0)) + 312));
        // +312 of a player is the team
        if (playerTeam != team)
            continue;
        const uint32_t player = Load32(frame.Address(8));
        if (area == 0)
            continue;
        const uint32_t isInside = Call(ctx, base, player_is_in_area, player, area);
        if (!True(isInside))
            continue;
        const uint32_t unit = Load32(TlsElement(ctx, kPlayers, player, 880) + 40);
        if (unit == kNone)
            continue;
        uint32_t top = 0;
        for (uint32_t next = unit; next != kNone; next = Load32(Data(ctx, next) + 16))
        {
            top = next;
            // +16 is what an object hangs on or sits in: go up to the last one. If there is one, the player sits in something
        }
        if (top == unit)
        {
            Store32(out, player);
            return 1;
        }
    }
    return 0;
})

// Shows and plays what belongs to a bomb that explodes or was disarmed: up to two effects, and damage around it.
//   In:  r3 bomb: the object
//        r4 effect: the first effect, or kNone
//        r5 effect2: the second one, or kNone
//        r6 damage: the damage that it does, or kNone
//        r7 isReset: handed on
//   Out: r3 = what the last function leaves
// (name unconfirmed)
H3_REPLACE_INT(822A31C8, bomb_match_show_effects, {
    const uint32_t bomb = ctx.r3.u32, effect = ctx.r4.u32, effect2 = ctx.r5.u32, damage = ctx.r6.u32, isReset = ctx.r7.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 304);
    constexpr uint32_t kDown = 0x8203AB18, kMinusZero = 0x82000AA8, kMinusOne = 0x82032938;  // (0, 0, -1), -0.0 and -1.0
    constexpr uint32_t kPoints = 5, kPointBytes = 28, kSpeed = 192;
    constexpr uint32_t kPointNames[] = {names::kForward, names::kGravity, names::kUp, names::kBackward, names::kRoot};
    uint32_t last = bomb;
    if (effect != kNone)
    {
        // The effect at the place where the bomb is now. It flies with the bomb
        const uint32_t speed = frame.Address(8), place = frame.Address(24), points = frame.Address(48);
        Call(ctx, base, object_get_origin, bomb, place);
        CopyBytes(speed, Data(ctx, bomb) + kSpeed, 12);
        // Its points {the place, +12 the direction, +24 the name}: they all lie at the same place. The effect finds them by their names
        for (uint32_t i = 0; i < kPoints; ++i)
        {
            const uint32_t point = points + i * kPointBytes;
            CopyBytes(point, place, 12);
            CopyBytes(point + 12, kPointNames[i] == names::kGravity ? kDown : kUpX, 12);
            Store32(point + 24, kPointNames[i]);
        }
        // "Backward" is the first direction turned around
        const uint32_t backward = points + 3 * kPointBytes + 12;
        StoreFloat(backward, Real(kMinusZero));
        StoreFloat(backward + 4, Real(kMinusZero));
        StoreFloat(backward + 8, Real(kMinusOne));
        // Show it here and tell the others. Then the second effect at the same points
        const auto Show = [&](uint32_t which)
        {
            Call(ctx, base, effect_start_at_place, which, speed, 0u, kPoints, points, 0u, 0u, 1u);
            return Call(ctx, base, weapon_tell_effect_at_place, bomb, place, isReset);
        };
        last = Show(effect);
        if (effect2 != kNone)
            last = Show(effect2);
    }
    if (damage == kNone)
        return last;
    // The damage goes out from the bomb, with its full strength and by nobody: {.., +8 the speed, .., +32 the part of the level, +36 and +48 the
    // place, +60 the direction up, .., +84 how strong, .., +128 the material, .., +136 (byte) marks}
    const uint32_t place = frame.Address(8), description = frame.Address(48);
    Store16(description + 128, kNone);
    Call(ctx, base, object_get_origin, bomb, place);
    Call(ctx, base, object_placement_data_initialize, description, damage);
    StoreFloat(description + 84, Real(kOne));
    CopyBytes(description + 8, Data(ctx, bomb) + kSpeed, 12);
    Call(ctx, base, object_get_root_location, bomb, description + 32);
    CopyBytes(description + 36, place, 12);
    CopyBytes(description + 48, place, 12);
    CopyBytes(description + 60, kUpX, 12);
    Store8(description + 136, 132);
    return Call(ctx, base, damage_area, description, kNone, kNone);
})

// A bomb was disarmed: takes it off the place where it was planted, so that it can be picked up again, and shows an effect.
//   In:  r3 team: whose bomb it is
//   Out: r3 = what the last function leaves
// (name unconfirmed)
H3_REPLACE_INT(822A34A0, bomb_match_release_bomb, {
    constexpr uint32_t kHigher = 0x82022DBC;  // 0.1
    const uint32_t team = ctx.r3.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 48);
    // The effects stand in the tag with the settings for multiplayer games, which the tag of all settings names at +416
    const uint32_t globals = Load32(kGameGlobalsTag);
    const uint32_t tag = Load32(globals + 416);
    const uint32_t settings = TagData(tag);
    const uint32_t general = Load32(settings + 16);
    const uint32_t effects = Load32(general + 280);
    // A record of 16 bytes: {the bomb, ..}
    const uint32_t entry = Call(ctx, base, engine_record_find, Signed16(team));
    if (entry == 0)
        return 0;
    const uint32_t bomb = Load32(entry);
    if (bomb == kNone)
        return entry;
    // It isn't fastened any more. A little higher, so that it doesn't fall through the floor
    Call(ctx, base, objects_detach, bomb);
    Call(ctx, base, object_get_origin, bomb, frame.Address(0));
    StoreFloat(frame.Address(8), Single(Real(frame.Address(8)) + Real(kHigher)));
    Call(ctx, base, object_move_and_tell, bomb, frame.Address(0), 0u, 0u, 0u, 0u);
    Call(ctx, base, object_changed, bomb, 2050u);
    // Effect +448: a bomb is disarmed. No second one, no damage
    return Call(ctx, base, bomb_match_show_effects, bomb, Load32(effects + 448), kNone, kNone, 1u);
})

// A bomb explodes at the place of a team: shows it, does damage around it, gives the player who has planted it a point, and tells everybody.
// Then players who are dead may come back at once, if the rules say so.
//   In:  r3 team: whose bomb it is
//   Out: r3 = what the last function leaves
// (name unconfirmed)
H3_REPLACE_INT(822A3578, bomb_match_explode, {
    const uint32_t team = ctx.r3.u32;
    constexpr uint32_t kNowhere = 9, kPlantersChanged = 0x8000;
    constexpr uint32_t kPlanters = 63512, kTeamOfPlace = 16;  // in the state of the match: who has planted the bomb of each team; whose each place is
    constexpr uint32_t kWhoComesBack = 434;                    // in the rules (2 bytes): which dead players may come back after an explosion
    enum { kOwnTeam = 1, kOthers = 2, kEverybody = 3 };
    enum : uint32_t { kTakesPart = 1, kHasLeft = 2 };          // bits of a player
    GuestFrame frame(ctx, base, 144);
    const auto Match = [&] { return TlsSlot(ctx, tls::kGameEngineGlobals); };
    const auto TeamOf = [&](uint32_t player) { return Load32(TlsElement(ctx, kPlayers, player, 880) + 312); };
    // How it looks and what it does stands in the tag with the settings for multiplayer
    const uint32_t settings = TagData(Load32(Load32(kGameGlobalsTag) + 416)), effects = Load32(Load32(settings + 16) + 280);
    const uint32_t entry = Call(ctx, base, engine_record_find, Signed16(team)), bomb = entry != 0 ? Load32(entry) : kNone;
    if (team == kNone || bomb == kNone)
        return entry;
    // At whose place does it lie? If it lies nowhere, nothing happens
    const uint32_t place = Call(ctx, base, bomb_match_find_goal, bomb, 0u);
    if (place == kNowhere)
        return place;
    const uint32_t planter = Load32(Match() + kPlanters + team * 4), hitTeam = SignedShort(Match() + kTeamOfPlace + place * 2);
    const uint32_t planterData = Call(ctx, base, datum_try_and_get, TlsSlot(ctx, kPlayers), planter);
    // Two effects of the explosion, and its damage
    const uint32_t shown = Call(ctx, base, bomb_match_show_effects, bomb, Load32(effects + 400), Load32(effects + 416), Load32(effects + 432), 0u);
    if (hitTeam == kNone || planter == kNone)
        return shown;
    if (Call(ctx, base, datum_try_and_get, TlsSlot(ctx, kPlayers), planter) == 0)
        return 0;
    // The one who has planted it gets a point, which the statistics count, too
    if (True(Call(ctx, base, player_add_points, planter, 1u)))
        Call(ctx, base, statistics_add, planter & 0xFFFF, TeamOf(planter), uint32_t(statistics::number::kAssaultBombDetonations), 1u);
    // Tell everybody
    const uint32_t news = frame.Address(16);
    match_news::Send(ctx, base, news,
        { .kind = match_news::kAssault, .which = match_news::assault::kBombExploded, .player = planter, .team = TeamOf(planter),
            .otherTeam = hitTeam });
    // That is done: nobody has planted this bomb any more
    Store32(Match() + kPlanters + team * 4, kNone);
    const uint32_t told = Call(ctx, base, engine_state_note_change, kPlantersChanged);
    if (Load16(Load32(kBombRules) + kWhoComesBack) == 0)
        return told;
    // Now dead players may come back at once: those of the planter's team, those of the others, or everybody
    const uint32_t cursor = frame.Address(0), handleAt = frame.Address(8);  // {player, a walk through the table: +4 the table, +8 handle, +12 index}
    BeginTableSearch(cursor + 4, TlsSlot(ctx, kPlayers));
    uint32_t isFound = Call(ctx, base, players_iterator_next_active, cursor);
    for (; True(isFound); isFound = Call(ctx, base, players_iterator_next_active, cursor))
    {
        // {.., +4 bits, .., +40 the character, NONE while they are dead, .., +312 the team}
        const uint32_t player = Load32(cursor), bits = Load32(player + 4);
        if ((bits & kHasLeft) != 0 || (bits & kTakesPart) == 0 || Load32(player + 40) != kNone)
            continue;
        const int32_t who = Short(Load32(kBombRules) + kWhoComesBack);
        const bool isOwnTeam = Load32(player + 312) == Load32(planterData + 312);
        if (who == kEverybody || who == (isOwnTeam ? kOwnTeam : kOthers))
            Call(ctx, base, player_let_come_back_now, Load32(handleAt));
    }
    return isFound;
})

// Prepares the three areas of a team's place: none is used.
//   In:  r3 the place, 316 bytes
// (name unconfirmed)
H3_REPLACE_INT(822A37F8, flag_places_construct, {
    const uint32_t place = ctx.r3.u32;
    constexpr uint32_t kUsualColor = 0x8203ACA0, kAreas = 3, kAreaBytes = 100;
    // An area: {.., +80 its color (how much it covers, red, green, blue), +96 the object that marks it, or -1}
    for (uint32_t i = 0; i < kAreas; ++i)
    {
        const uint32_t area = place + i * kAreaBytes;
        Store32(area + 96, kNone);
        Copy(area + 80, kUsualColor, 16);
    }
    // How many of them are used
    Store32(place + 300, 0);
    Store32(place + 308, 0);
    Store32(place + 312, 0);
    return place;
})

// Finds the first area of a place that is in use.
//   In:  r3 the place
//   Out: r3 = the area, or 0
// (name unconfirmed)
H3_REPLACE_INT(822A38A8, flag_places_find_active, {
    const uint32_t place = ctx.r3.u32;
    constexpr uint32_t kAreaSize = 100;
    GuestFrame frame(ctx, base, 16);
    // +300 is how many of the areas are used. An area can be switched off; the object that marks it knows that
    const uint32_t end = place + Load32(place + 300) * kAreaSize;
    for (uint32_t area = place; area != end; area += kAreaSize)
        if (True(Call(ctx, base, game_area_is_on, area)))
            return area;
    return 0;
})

// Prepares drawing one part of a large picture: forgets what was drawn before, and clears the targets.
//   In:  r3 settings: the settings of the picture
//   Out: r3 = what the last function leaves
// (name unconfirmed)
H3_REPLACE_INT(822A3EF8, screenshot_begin_part, {
    constexpr uint32_t kMemoryValue = 0x820008F8, kMemoryLimit = 0x82865310;
    const uint32_t settings = ctx.r3.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 80);
    // Forget the light of every object, so that it is made anew for the new part
    Store32(frame.Address(0), 0);
    Store32(frame.Address(24), 0x86868686);
    Store32(frame.Address(4), kNone);
    Store32(frame.Address(8), 0);
    Store32(frame.Address(12), 0);
    Store32(frame.Address(16), 0);
    Store32(frame.Address(20), kNone);
    // Go through all objects of the kinds that are wanted
    const uint32_t isFound = Call(ctx, base, object_iterator_next, frame.Address(0));
    if (True(isFound))
    {
        while (true)
        {
            const uint32_t cached = Load32(((Load32(frame.Address(20)) << 2) & 0x3FFFC) + TlsSlot(ctx, tls::kObjectRenderData));
            // +580 is the light that was worked out for the object; -1 lets the drawing do it again
            if (cached != kNone)
                Store32(TlsElement(ctx, tls::kObjectRenderStates, cached, 1228) + 580, kNone);
            const uint32_t isMore = Call(ctx, base, object_iterator_next, frame.Address(0));
            if (!True(isMore))
                break;
        }
    }
    // The world is drawn once with its full size
    const uint32_t size = Load32(settings + 4);
    Store32(kRenderHeapUsed, 0);
    StoreFloat(kMemoryLimit, Real(kMemoryValue));
    Store32(kPictureHeightNow, 0);
    Store32(kScreenshotTarget, 0);
    Call(ctx, base, view_draw_whole, size, 0u);
    Store8(kTargetsAreSplit, 0);
    Call(ctx, base, render_target_choose, 0u, 14u);
    Call(ctx, base, screen_draw_scene_overlay, 1u, 0u);
    Store8(kTargetsAreSplit, 0);
    Call(ctx, base, render_target_choose, 0u, 13u);
    Store8(kTargetsAreSplit, 0);
    Call(ctx, base, render_target_choose, 1u, 14u);
    // A part of a large picture has to wait until the console has drawn it
    if (Load8(kFrameState) != 0)
    {
        Call(ctx, base, D3DDevice_BlockUntilIdle, Load32(kGraphicsDevice));
        Store8(kTargetsAreSplit, 0);
        return Call(ctx, base, surface_copy_to_memory, 13u, 0u, 0u, 0u, 0u);
    }
    Store8(kTargetsAreSplit, 0);
    Call(ctx, base, surface_copy_to_memory, 13u, 0u, 0u, 0u, 0u);
    Store8(kTargetsAreSplit, 0);
    return Call(ctx, base, surface_copy_to_memory, 14u, 1u, 0u, 0u, 0u);
})

// Clears the picture in which the parts are added.
//   In:  r3 the color
//   Out: r3 = what the last function leaves
// (name unconfirmed)
H3_REPLACE_INT(822A46E8, screenshot_clear_sum, {
    const uint32_t color = ctx.r3.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 16);
    Call(ctx, base, render_target_choose, 0u, 30u);
    ctx.f1.f64 = Real(kOne);
    Call(ctx, base, picture_clear, 15u, color);
    return Call(ctx, base, surface_copy_to_memory, 30u, 0u, 0u, 0u, 0u);
})

// Makes a picture softer and smaller step by step, until the wanted size is reached.
//   In:  r3 width: how wide the softening still is
//        r4 height: how high it still is
//        r7 target: which picture
//        f1 widthLimit: how wide the softening may be
//        f2 heightLimit: how high
//   Out: r3 = what the last function leaves
// (name unconfirmed)
H3_REPLACE_INT(822A4900, picture_blur_until_small, {
    const double heightLimit = ctx.f2.f64;
    const double widthLimit = ctx.f1.f64;
    const uint32_t width = ctx.r3.u32, height = ctx.r4.u32, target = ctx.r7.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 128);
    constexpr uint32_t kAverageOfPoints = 29;  // the shader
    // It may stay up to half as large again as wanted
    const double widthGoal = Single(widthLimit * 1.5), heightGoal = Single(heightLimit * 1.5);
    bool isWide = Real(width) > widthGoal, isHigh = Real(height) > heightGoal;
    uint32_t last = width;
    while (isWide || isHigh)
    {
        // Only the direction that is still too large is made half as large: two points of the old picture for one of the new, and half a point
        // aside, so that each new point lies between two old ones
        Store32(frame.Address(12), 0);
        ctx.f1.f64 = isWide ? 2.0 : 1.0;
        ctx.f2.f64 = isHigh ? 2.0 : 1.0;
        ctx.f3.f64 = isWide ? -0.5 : 0.0;
        ctx.f4.f64 = isHigh ? -0.5 : 0.0;
        Call(ctx, base, screen_step_draw, kAverageOfPoints, target, target, 2u, 3u);
        last = Call(ctx, base, surface_copy_to_memory, target, 0u, 0u, 0u, 0u);
        // The new size, and is it still too large?
        const double widthNow = Single(Real(width) * (isWide ? 0.5 : 1.0));
        StoreFloat(width, widthNow);
        const double heightNow = Single(Real(height) * (isHigh ? 0.5 : 1.0));
        StoreFloat(height, heightNow);
        isWide = widthNow > widthGoal;
        isHigh = heightNow > heightGoal;
    }
    return last;
})

// Draws all parts of a large picture once more, only to find out how much glow it needs.
//   In:  r3 settings: the settings of the picture
//   Out: r3 = what the last function leaves
// (name unconfirmed)
H3_REPLACE_INT(822A4D68, screenshot_draw_glow, {
    const uint32_t settings = ctx.r3.u32;
    GuestFrame frame(ctx, base, 48);
    constexpr uint32_t kColumns = 84, kRows = 88;  // how many parts lie side by side, and how many rows of them there are
    // Without what is drawn over the scene, so that only the scene counts
    const uint32_t showsScreen = Load8(kShowsScreen);
    Store8(kShowsScreen, 0);
    Call(ctx, base, screenshot_clear_sum, 0u);
    for (uint32_t row = 0; int32_t(row) < int32_t(Load32(settings + kRows)); ++row)
        for (uint32_t column = 0; int32_t(column) < int32_t(Load32(settings + kColumns)); ++column)
        {
            Call(ctx, base, screenshot_set_part, settings, column, row);
            Call(ctx, base, screenshot_begin_part, settings);
            Call(ctx, base, screenshot_make_glow_of_part, settings, column, row);
        }
    Store8(kShowsScreen, showsScreen);
    // Now that all parts are in one sum, make the glow from it; the usual glow stays off meanwhile
    const uint32_t allowsGlow = Load8(kAllowsGlow);
    Store8(kAllowsGlow, 0);
    const uint32_t glow = Call(ctx, base, picture_make_glow, 30u, Load32(settings + 8), 0u);
    Store8(kAllowsGlow, allowsGlow);
    return glow;
})

// Draws a large picture part by part, several times if it is made of more than one.
//   In:  r3 settings: the settings of the picture
//   Out: r3 = what the last function leaves
// (name unconfirmed)
H3_REPLACE_INT(822A5340, screenshot_draw, {
    const uint32_t settings = ctx.r3.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 96);
    constexpr uint32_t kGlowPictureSecond = 0x82832EE8, kColor = 13, kSecondColor = 14, kPartIsDone = 9;
    // Gives the graphics chip one of the two pictures into which it draws
    const auto UseTarget = [&](uint32_t table, uint32_t isIn, uint32_t which, uint32_t target)
    {
        Store8(kTargetsAreSplit, 0);
        Store32(isIn, target);
        const uint32_t entry = Call(ctx, base, drawing_table_find_entry, table, target);
        Call(ctx, base, device_set_render_target_entrance, Load32(kGraphicsDevice), which, Load32(entry));
    };
    const auto DrawPart = [&](uint32_t column, uint32_t row)
    {
        // Can this part be seen at all?
        bool isVisible = true;
        if (Load8(kFrameState) == 0)
        {
            Call(ctx, base, depth_target_choose, 3u);
            isVisible = True(Call(ctx, base, screenshot_set_part, settings, column, row));
        }
        if (isVisible)
        {
            Call(ctx, base, screenshot_begin_part, settings);
            return;
        }
        // No: only clear the memory. Depth 1.0: as far away as possible
        UseTarget(kGlowPicture, kColorTargets, 0, kColor);
        UseTarget(kGlowPictureSecond, kColorTargetSecond, 1, kSecondColor);
        ctx.f1.f64 = 1.0;
        Call(ctx, base, picture_clear, 15u, 0u);
        Store8(kTargetsAreSplit, 0);
        Call(ctx, base, surface_copy_to_memory, kColor, 0u, 0u, 0u, 0u);
        Store8(kTargetsAreSplit, 0);
        Call(ctx, base, surface_copy_to_memory, kSecondColor, 1u, 0u, 0u, 0u);
    };
    // {.., +68 and +72 the size of the whole picture, +76 and +80 of one part, +84 how many parts lie side by side, +88 how many rows, ..}
    uint32_t last = settings;
    for (uint32_t picture = 0; int32_t(picture) < int32_t(Load32(kPictureCount)); ++picture)
    {
        if (Load8(kIsAveraging) != 0)
            last = Call(ctx, base, screenshot_begin_sum);
        for (uint32_t row = 0; int32_t(row) < int32_t(Load32(settings + 88)); ++row)
        {
            for (uint32_t column = 0; int32_t(column) < int32_t(Load32(settings + 84)); ++column)
            {
                DrawPart(column, row);
                // Take this part to the large picture, and tell the one who has asked for it
                last = Call(ctx, base, screenshot_finish_part, settings, column, row);
                if (Load8(kIsAveraging) != 0)
                    last = Call(ctx, base, screenshot_add_to_sum, settings, column, row);
                if (const uint32_t tell = Load32(kScreenshotPartDone); tell != 0)
                {
                    const uint32_t isFirst = Load8(kScreenshotIsFirst) != 0 ? 0 : 1;
                    last = CallIndirect(ctx, base, tell, column, row, Load32(settings + 76), Load32(settings + 80), Load32(settings + 68),
                        Load32(settings + 72), picture, isFirst + kPartIsDone);
                }
            }
        }
    }
    return last;
})

// Begins to take a picture of a certain size.
//   In:  r3 width: how wide
//        r4 height: how high
//   Out: r3 = 1
// (name unconfirmed)
H3_REPLACE_INT(822A5560, screenshot_begin, {
    constexpr uint32_t kUsualShows = 0x82737640, kScreenshotUnknown1 = 0x828C4345, kScreenshotShows = 0x828C4348, kScreenshotShowsNow = 0x828C4349,
        kScreenshotUnknown2 = 0x828C434B, kScreenshotUnknown3 = 0x828C434D, kScreenshotUnknown4 = 0x828C4350;
    const uint32_t width = ctx.r3.u32, height = ctx.r4.u32;
    const uint32_t mark = Load32(kUsualShows);
    Store8(kFrameState, 0);
    Store32(kScreenshotWidth, Signed16(width));
    Store32(kScreenshotHeight, Signed16(height));
    // One picture, not many that are added up for a softer one
    Store32(kPictureCount, 1);
    // What the switches with "Unknown" do isn't known
    Store8(kScreenshotUnknown1, 0);
    Store8(kShowsScreen, 1);
    // Nobody has asked yet to be told when a part or the whole is done, or to get it in the memory
    Store32(kScreenshotPartDone, 0);
    Store8(kScreenshotToMemory, 0);
    Store32(kScreenshotWhenDone, 0);
    Store8(kScreenshotShows, (mark != 0 ? 1u : 0u));
    Store8(kScreenshotShowsNow, Load8(kScreenshotShows));
    Store8(kScreenshotIsFirst, 0);
    Store8(kScreenshotUnknown2, 1);
    Store8(kIsAveraging, 1);
    Store8(kScreenshotIsWhole, 0);
    Store8(kScreenshotUnknown3, 0);
    Store32(kScreenshotUnknown4, 0);
    return 1;
})

// Tells whether a button is pressed at one of the four controllers.
//   In:  r3 the button
//   Out: r3 = 1 or 0
// (name unconfirmed)
H3_REPLACE_INT(822A6080, controllers_button_is_pressed, {
    const uint32_t button = ctx.r3.u32;
    constexpr uint32_t kControllerBytes = 60;
    // When a test gives the input, there is one state for all controllers
    const bool isReplaced = Load8(kInputIsReplaced) != 0;
    uint32_t isPressed = 0;
    for (uint32_t i = 0; i != kNone; i = NextUser(i))
    {
        // One byte for each button from +4 on; not 0 means pressed
        const uint32_t state = isReplaced ? kInputReplacement : kInputButtons + i * kControllerBytes;
        if (Load8(kInputIsThere + i) != 0 && Load8(state + 4 + button) != 0)
            isPressed = 1;
    }
    return isPressed;
})

// Tells how many bytes a piece of memory may need in addition, so that it begins at a multiple.
//   In:  r3 part: the piece
//   Out: r3 = the number of bytes
// (name unconfirmed)
H3_REPLACE_INT(822A62F0, layout_aligned_get_extra, {
    const uint32_t part = ctx.r3.u32;
    const uint32_t size = Load32(part + 8);
    if (size != 0)
        return (ShiftBit(Load32(part + 12)) + size) - 1;
    return 0;
})

// Gives a piece of memory its place behind the ones before it, at a multiple of a power of two.
//   In:  r3 part: the piece {.., +4 where to note its place and size, +8 how many bytes, +12 the power of two}
//        r4 the block, +8 how much of it is used
// (name unconfirmed)
H3_REPLACE_INT(822A6320, layout_aligned_place, {
    const uint32_t part = ctx.r3.u32, block = ctx.r4.u32;
    const uint32_t shift = Load32(part + 12);
    const uint32_t used = Load32(block + 8);
    const uint32_t multiple = ShiftBit(shift);
    // Add one less than the multiple and cut off the lowest bits: that rounds up to the next multiple
    const uint32_t less = multiple - 1;
    const uint32_t end = used + less;
    const uint32_t start = end & ~less;
    Store32(block + 8, start + Load32(part + 8));
    const uint32_t size = Load32(part + 8);
    const uint32_t out = Load32(part + 4);
    // The place is counted from the start of the block, because the block isn't there yet
    Store32(out, start);
    Store32(out + 4, size);
    return ctx.r3.u32;
})

// Tells how many bytes a list of bits needs at most.
//   In:  r3 part: the piece
//   Out: r3 = the number of bytes
// (name unconfirmed)
H3_REPLACE_INT(822A6360, layout_bits_get_size, {
    const uint32_t part = ctx.r3.u32;
    return (((Load32(part + 8) + 31) >> 3) & 0x1FFFFFFC) + 3;
})

// Gives a list of bits its place behind the pieces before it.
//   In:  r3 part: the piece {.., +4 where to note its place and size, +8 how many bits}
//        r4 the block, +8 how much of it is used
// (name unconfirmed)
H3_REPLACE_INT(822A6378, layout_bits_place, {
    const uint32_t part = ctx.r3.u32, block = ctx.r4.u32;
    // 32 bits in each word; add 31 so that the last word counts even if it isn't full
    const uint32_t bits = Load32(part + 8), place = Load32(part + 4), bytes = ((bits + 31) >> 5) * 4;
    uint32_t start = 0;
    if (bytes != 0)
    {
        // Behind what is used so far, at a multiple of 4
        start = (Load32(block + 8) + 3) & ~3u;
        Store32(block + 8, start + bytes);
    }
    Store32(place, start);
    Store32(place + 4, bits);
    return ctx.r3.u32;
})

// Tells how many bytes a table of the game needs at most.
//   In:  r3 part: the piece
//   Out: r3 = the number of bytes
// (name unconfirmed)
H3_REPLACE_INT(822A63D0, layout_table_get_size, {
    const uint32_t part = ctx.r3.u32;
    const uint32_t shift = Load32(part + 20);
    const uint32_t count = Load32(part + 12);
    if (shift != 0)
        return Load32(part + 16) * count + (uint32_t(int32_t(count + 31) >> 5) << 2) + ShiftBit(shift) - 1 + 87;
    return Load32(part + 16) * count + (uint32_t(int32_t(count + 31) >> 5) << 2) + 87;
})

// Gives a table of the game its place behind the pieces before it, and makes it.
//   In:  r3 part: the piece {.., +4 where to note its place, +8 its name, +12 how many entries, +16 how large each is, +20 at which power of two they
//        begin}
//        r4 the block, +8 how much of it is used
//   Out: r3 = what the last function leaves
// (name unconfirmed)
H3_REPLACE_INT(822A6418, layout_table_place, {
    const uint32_t part = ctx.r3.u32, block = ctx.r4.u32;
    GuestFrame frame(ctx, base, 32);
    const uint32_t shift = Load32(part + 20);
    const uint32_t count = Load32(part + 12);
    // Room to begin the entries at a multiple
    const uint32_t extra = shift != 0 ? ShiftBit(shift) - 1 : 0;
    const uint32_t used = Load32(block + 8);
    const uint32_t start = used + 3;
    // The head of a table has 84 bytes (21 words), then one bit for each entry (in use or not), then the entries
    Store32(block + 8, ((uint32_t(int32_t(count + 31) >> 5) + 21) << 2) + Load32(part + 16) * count + (start & 0xFFFFFFFC) + extra);
    const uint32_t made = Call(ctx, base, data_initialize, start & 0xFFFFFFFC, Load32(part + 8), Load32(part + 12), Load32(part + 16),
        Load32(part + 20), kCacheMemory);
    Store32(Load32(part + 4), start & 0xFFFFFFFC);
    return made;
})

// Lets a player have an achievement, if they play on this console, and notes it in the numbers of the match.
//   In:  r3 the player
//        r4 achievement: which one
//   Out: r3 = what the last function leaves
// (name unconfirmed)
H3_REPLACE_INT(822A64C8, player_unlock_achievement, {
    const uint32_t player = ctx.r3.u32, achievement = ctx.r4.u32;
    GuestFrame frame(ctx, base, 64);
    const uint32_t isFilm = Call(ctx, base, game_is_playback);
    if (True(isFilm))
        return isFilm;
    const uint32_t isClient = Load8(TlsSlot(ctx, kGame) + 20) == simulation::kClient ? 1 : uint32_t(uint8_t(isFilm));
    // Only the host decides (4 is a client of a multiplayer game)
    if (True(isClient))
        return isFilm;
    const uint32_t playerData = TlsElement(ctx, kPlayers, player, 880);
    // +8 is the player's own number, +20 the console; together they tell the place in the list of the match (0 to 15)
    const uint32_t member = Call(ctx, base, game_options_find_player, playerData + 8, playerData + 20);
    if (member > 15)
        return member;
    const uint32_t isAllowed = Call(ctx, base, achievement_is_allowed, member, achievement);
    if (!True(isAllowed))
        return isAllowed;
    // Only the own console can write it into the profile; +32 is the user there
    const uint32_t isHere = Call(ctx, base, player_belongs_to_this_console, player);
    uint32_t out = isHere;
    if (True(isHere))
        out = Call(ctx, base, user_unlock_achievement, Load32(playerData + 32), achievement, 1u);
    // What kind of game is it? 1 is the campaign, 2 a multiplayer game
    if (Load32(TlsSlot(ctx, kGame) + 16) != 2)
        return out;
    if (Load8(TlsSlot(ctx, kGame) + 20) == simulation::kClient)
        return out;
    // The statistics of a multiplayer game keep it for the players of all consoles
    if (Load8(kKeepsStatistics) == 0)
        return out;
    if (Load8(kStatisticsAreFixed) != 0)
        return out;
    if (Load8(kStatisticsPlayers + uint32_t(uint16_t(player)) * 304) == 0)
        return out;
    // 524 numbers of 2 bytes for each player. Bit 0 is a mark, the count is above it: 2 means "once"
    const uint32_t offset = uint32_t(uint16_t(player)) * 524;
    const uint32_t index = offset + achievement;
    const uint32_t byteOffset = index << 1;
    Store16(kResultAchievements + byteOffset, (uint32_t(Load16(kResultAchievements + byteOffset)) & 1) | 2);
    return Call(ctx, base, statistics_award_achievement, uint32_t(uint16_t(player)), achievement);
})

// Lets a user at this console have an achievement, if they are signed in and the game allows it.
//   In:  r3 the user
//        r4 achievement: which one
//        r5 isChecked: 1 if it is known to be allowed
//   Out: r3 = what the last function leaves
// (name unconfirmed)
H3_REPLACE_INT(822A6618, user_unlock_achievement, {
    const uint32_t user = ctx.r3.u32, achievement = ctx.r4.u32, isChecked = ctx.r5.u32;
    GuestFrame frame(ctx, base, 48);
    constexpr uint32_t kPlaces = 16, kPlayerBytes = 296, kIsGuest = 4;
    // Never while a film is shown
    const uint32_t isFilm = Call(ctx, base, game_is_playback);
    if (True(isFilm))
        return isFilm;
    // Is somebody signed in, and no guest?
    const uint32_t account = kConsoleUsers + user * 2512, isPresent = Call(ctx, base, user_is_present, account);
    if (!True(isPresent) || (Load16(account) & kIsGuest) != 0)
        return isPresent;
    const uint32_t isOnlineGuest = Call(ctx, base, user_is_online_guest, account);
    if (True(isOnlineGuest))
        return isOnlineGuest;
    if (!True(isChecked))
    {
        // Find the user's place in the game: {1 if used, +4 which user of the console, +8 the console's address, ..}
        const uint32_t players = TlsSlot(ctx, kGame) + 0xE5A0;
        uint32_t place = 0;
        for (; place < kPlaces; ++place)
        {
            const uint32_t player = players + place * kPlayerBytes;
            if (Load8(player) != 0 && Load32(player + 4) == user && CompareBytes(kTransportIsReady + 72, player + 8, 6) == 0)
                break;
        }
        if (place == kPlaces)
            return place;
        // Do the rules of this game allow it?
        const uint32_t isAllowed = Call(ctx, base, achievement_is_allowed, place, achievement);
        if (!True(isAllowed))
            return isAllowed;
    }
    return Call(ctx, base, user_give_achievement, user, achievement);
})

// Tells whether an achievement can be had in this game: some only in the campaign, others only in ranked matches.
//   In:  r3 member: the player's place in the match
//        r4 achievement: which one
//   Out: r3 = 1 or 0
// (name unconfirmed)
H3_REPLACE_INT(822A6760, achievement_is_allowed, {
    const uint32_t member = ctx.r3.u32, achievement = ctx.r4.u32;
    GuestFrame frame(ctx, base, 144);
    constexpr uint32_t kMostMembers = 16, kCampaign = 1, kMatch = 2, kListSize = 84, kDifficulties = 4, kNormal = 1;
    // Never while a film is shown
    if (True(Call(ctx, base, game_is_playback)) || member >= kMostMembers)
        return 0;
    // Room for one list of the matchmaking (a playlist); +82 (byte) tells whether its matches are ranked
    const uint32_t list = frame.Address(0), game = TlsSlot(ctx, kGame), kind = Load32(game + 16);
    SetToZero(list, kListSize);
    // +468 says that the matchmaking made this match, +476 from which list
    const bool isMatched = kind == kMatch && Load8(game + 468) != 0;
    const bool isRanked = isMatched && True(Call(ctx, base, session_find_game_list, uint32_t(Load16(game + 476)), list)) && Load8(list + 82) != 0;
    const bool isTeams = kind == kMatch && (Load8(game + 828) & 1) != 0;
    const bool isCampaign = kind == kCampaign;
    // The difficulty: 0 easy to 3 legendary
    const uint32_t difficulty = SignedShort(game + 332);
    const bool isHardEnough = difficulty >= kNormal && difficulty < kDifficulties;
    // Each group of achievements needs its own kind of game
    if (achievement <= 21)
        return isCampaign;
    if (achievement <= 30)
        return isCampaign && isHardEnough;
    if (achievement <= 33 || achievement > 48)
        return 1;
    switch (achievement)
    {
    case 35:
        return isRanked && isTeams;
    case 43:
        return isMatched && !isTeams;
    case 44:
    case 46:
        return (isRanked && !isTeams) || isCampaign;
    case 45:
    case 47:
    case 48:
        return isRanked || isCampaign;
    default:
        // 34 and 36 to 42: only in ranked matches where everybody plays alone
        return isRanked && !isTeams;
    }
})

// Works out a function of a tag that is made of three slopes, one after another. Each slope rises from 0 to 1.
//   In:  r3 function: the function {.., +36 to +44 where each slope begins, +52 to +60 how steep, +64 a number that is always added, +68 to +76
//        how much each slope counts}
//        f1 input: where to work it out
//   Out: f1 = its value
// (name unconfirmed)
H3_REPLACE_DOUBLE(822A6B48, function_three_ramps_evaluate, {
    const double input = ctx.f1.f64;
    const uint32_t function = ctx.r3.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    // How high is a slope there? 0 before its beginning, and never more than 1
    const auto Slope = [&](uint32_t which)
    {
        const double past = Single(input - Real(function + 36 + which * 4)), height = Single(past * Real(function + 52 + which * 4));
        return !(height > 0.0) ? 0.0 : height < 1.0 ? height : 1.0;
    };
    // Each one counts as much as its weight
    const double third = Single(Real(function + 76) * Slope(2) + Single(Real(function + 72) * Slope(1)));
    return Single(Single(Real(function + 68) * Slope(0) + third) + Real(function + 64));
})

// Tells whether such a kind of function (14 to 39) has something in addition.
//   In:  r3 the kind
//   Out: r3 = 1 or 0
// (name unconfirmed)
H3_REPLACE_INT(822A6D50, function_kind_has_second_part, {
    const uint32_t kind = ctx.r3.u32;
    const uint32_t index = Signed16(kind) - 14;
    if (index > 25)
        return 0;
    return (index >= 0 && index <= 2) || (index >= 16 && index <= 25) ? 1 : 0;
})

// Tells whether a kind isn't one of those between 20 and 34 that need more.
//   In:  r3 the kind
//   Out: r3 = 1 or 0
// (name unconfirmed)
H3_REPLACE_INT(822A6DF0, function_kind_is_plain, {
    const uint32_t kind = ctx.r3.u32;
    const uint32_t index = Signed16(kind) - 20;
    if (index > 14)
        return 1;
    return index == 0 || index == 2 || (index >= 4 && index <= 9) || index == 13 || index == 14 ? 0 : 1;
})

// Writes the file about a crash, in the form of a minidump.
//   In:  r3 writer: what writes the crash file {+0 what writes to the disk, +4 what crashed, +8 how, +12 what knows about the system, ..}
//        r4 path: where to write it
//        r5 crash: {what crashed, +4 how}
//   Out: r3 = 1 if it worked
// (name unconfirmed)
H3_REPLACE_INT(822A7050, crash_file_write, {
    const uint32_t writer = ctx.r3.u32, path = ctx.r4.u32, crash = ctx.r5.u32;
    constexpr uint32_t kIsOpen = 8, kClose = 4;  // functions of what writes to the disk
    if (path == 0 || Load32(writer + 12) == 0 || Load32(crash) == 0)
        return 0;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 4912);
    // What writes to the disk is an object {its functions, .., +4400 its buffer}. It is made here on the stack, for this one time
    const uint32_t file = frame.Address(0), buffer = frame.Address(4400);
    Store32(file, kFileWriter);
    Store8(file + 4, 0);
    SetToZero(file + 8, 8);
    SetToZero(file + 292, 12);
    SetToZero(buffer, 20);
    Store32(writer, file);
    CallIndirect(ctx, base, Load32(kFileWriter), file, path, crash, 0u, 0u, 0u, 0u, file);  // opens the file
    uint32_t isDone = 0;
    if (True(CallMethod(ctx, base, Load32(writer), kIsOpen)))
    {
        // Write all parts, and close it
        Copy(writer + 4, crash, 8);
        const bool isWritten = True(Call(ctx, base, crash_file_write_parts, writer));
        const bool isClosed = True(CallMethod(ctx, base, Load32(writer), kClose));
        isDone = isWritten && isClosed ? 1 : 0;
    }
    // It ends here, and gives back what its buffer holds
    Store32(writer, 0);
    Call(ctx, base, visibility_clear_marks, buffer);
    return isDone;
})

// Writes the part about the console: which processor and which version. (The crash file has the form of a "minidump" from Windows, so that
// the usual tools can open it. Each part has a number there; this one is 7, SystemInfo.)
//   In:  r3 writer: what writes the crash file
//   Out: r3 = 1 if it worked
// (name unconfirmed)
H3_REPLACE_INT(822A7788, crash_file_write_system, {
    const uint32_t writer = ctx.r3.u32;
    GuestFrame frame(ctx, base, 352);
    constexpr uint32_t kFactsBytes = 56, kVersionBytes = 260, kSystemInfo = 7;
    constexpr uint32_t kIsOpen = 8, kWrite = 12, kGetPlace = 20;       // functions of the file ..
    constexpr uint32_t kDescribeSystem = 52, kDescribeVersion = 56;  // .. and of the source of all facts
    const uint32_t file = Load32(writer), facts = frame.Address(0), version = frame.Address(64);
    if (!True(CallMethod(ctx, base, file, kIsOpen)) || Load32(writer + 12) == 0)
        return 0;
    const uint32_t source = Load32(writer + 12);
    SetToZero(facts, kFactsBytes);
    CallMethod(ctx, base, source, kDescribeSystem, facts);
    // The name of the version is a text, which comes right behind these 56 bytes
    Store32(facts + 24, CallMethod(ctx, base, file, kGetPlace) + kFactsBytes);
    Call(ctx, base, minidump_add_stream, writer, CallMethod(ctx, base, file, kGetPlace), kFactsBytes, kSystemInfo);
    // The file is read on a computer whose bytes stand the other way round, so turn all numbers around
    if (Load32(writer + 20) == 0)
        Call(ctx, base, minidump_swap_system, facts);
    const uint32_t isWritten = CallMethod(ctx, base, file, kWrite, facts, kFactsBytes);
    CallMethod(ctx, base, source, kDescribeVersion, version, kVersionBytes);
    return True(isWritten) && True(Call(ctx, base, minidump_write_text, writer, version)) ? 1 : 0;
})

// Writes the registers of all threads (2624 bytes for each) into the crash file.
//   In:  r3 writer: what writes the crash file
//        r4 the threads, 2680 bytes each
//        r5 count: how many
//   Out: r3 = 1 if it worked
// (name unconfirmed)
H3_REPLACE_INT(822A7D08, crash_file_write_registers, {
    const uint32_t writer = ctx.r3.u32, threads = ctx.r4.u32, count = ctx.r5.u32;
    GuestFrame frame(ctx, base, 48);
    constexpr uint32_t kThreadBytes = 2680, kRegisters = 48, kRegisterBytes = 2624;
    constexpr uint32_t kIsOpen = 8, kWrite = 12, kGetPlace = 20;  // the functions 2, 3 and 5 of the file
    if (!True(CallMethod(ctx, base, Load32(writer), kIsOpen, threads, count)))
        return 0;
    // The parts are written one after another until one fails, for example because the disk is full
    bool isFine = true;
    for (uint32_t i = 0; isFine && int32_t(i) < int32_t(count); ++i)
    {
        const uint32_t thread = threads + i * kThreadBytes;
        uint32_t registers = thread + kRegisters;
        if (Load32(writer + 8) == Load32(thread))
        {
            // This is the thread that has crashed. Its registers from that moment are in the report, not in the list. The part about the crash
            // points to their place in the file
            Store32(writer + 640, CallMethod(ctx, base, Load32(writer), kGetPlace));
            registers = Load32(Load32(writer + 4) + 4);
        }
        isFine = True(CallMethod(ctx, base, Load32(writer), kWrite, registers, kRegisterBytes));
    }
    return isFine ? 1 : 0;
})

// Writes the part about the programs that are loaded: one entry for each.
//   In:  r3 writer: what writes the crash file
//   Out: r3 = 1 if it worked
// (name unconfirmed)
H3_REPLACE_INT(822A7DF8, crash_file_write_modules, {
    const uint32_t writer = ctx.r3.u32;
    GuestFrame frame(ctx, base, 448);
    constexpr uint32_t kModuleList = 4, kEntryBytes = 108, kNameBytes = 260;
    const uint32_t countAt = frame.Address(0), entry = frame.Address(16), name = frame.Address(128);
    Store32(countAt, 0);
    Store8(name, 0);
    Call(ctx, base, memory_fill, name + 1, 0u, kNameBytes - 1);
    if (!True(CallMethod(ctx, base, Load32(writer), 8)))
        return 0;
    const uint32_t source = Load32(writer + 12);
    if (source == 0)
        return 0;
    // Note the list in the head of the file
    CallMethod(ctx, base, source, 36, countAt);
    const uint32_t listBytes = Load32(countAt) * kEntryBytes;
    Call(ctx, base, minidump_add_stream, writer, CallMethod(ctx, base, Load32(writer), 20), listBytes + 4, kModuleList);
    uint32_t isFine = Call(ctx, base, minidump_write_word, writer, Load32(countAt));
    // One program after the other. The names come after the list
    uint32_t nameAt = CallMethod(ctx, base, Load32(writer), 20) + listBytes;
    for (uint32_t i = 0; True(isFine) && i < Load32(countAt); ++i)
    {
        SetToZero(entry, kEntryBytes);
        CallMethod(ctx, base, Load32(writer + 12), 40, i, entry);
        CallMethod(ctx, base, Load32(writer + 12), 44, i, name, kNameBytes);
        Store32(entry + 20, nameAt);
        // A name has its length (4 bytes), two bytes for each letter, and an end mark
        uint32_t letters = 0;
        while (Load8(name + letters) != 0)
            ++letters;
        nameAt += 4 + (letters + 1) * 2;
        if (Load32(writer + 20) == 0)
            Call(ctx, base, minidump_swap_module, entry);
        isFine = CallMethod(ctx, base, Load32(writer), 12, entry, kEntryBytes);
    }
    return isFine;
})

// Writes the names of the programs that are loaded.
//   In:  r3 writer: what writes the crash file
//   Out: r3 = 1 if it worked
// (name unconfirmed)
H3_REPLACE_INT(822A7FD8, crash_file_write_module_names, {
    const uint32_t writer = ctx.r3.u32;
    GuestFrame frame(ctx, base, 304);
    constexpr uint32_t kIsOpen = 8, kCountModules = 36, kGetModuleName = 44, kNameBytes = 260;
    const uint32_t count = frame.Address(0), name = frame.Address(16);
    const uint32_t file = Load32(writer);
    Store32(count, 0);
    // Without an open file, or without something that knows the programs, there is nothing to write
    if (!True(CallMethod(ctx, base, file, kIsOpen)) || Load32(writer + 12) == 0)
        return 0;
    Call(ctx, base, memory_fill, name, 0u, uint32_t(kNameBytes));
    // What knows the programs is an object with functions
    const auto Source = [&] { return Load32(writer + 12); };
    CallMethod(ctx, base, Source(), kCountModules, count);
    // One name after the other, until one can't be written
    uint32_t isFine = 1;
    for (uint32_t i = 0; True(isFine) && i < Load32(count); ++i)
    {
        CallMethod(ctx, base, Source(), kGetModuleName, i, name, uint32_t(kNameBytes));
        isFine = Call(ctx, base, minidump_write_text, writer, name);
    }
    return isFine;
})

// Writes the part about what went wrong (number 6 of a "minidump", Exception).
//   In:  r3 writer: what writes the crash file
//   Out: r3 = 1 if it worked
// (name unconfirmed)
H3_REPLACE_INT(822A80B8, crash_file_write_exception, {
    const uint32_t writer = ctx.r3.u32;
    GuestFrame frame(ctx, base, 192);
    const uint32_t file = Load32(writer);
    const uint32_t isOpen = CallMethod(ctx, base, file, 8);
    // 168 bytes: which thread, what happened and at which address, and where its registers stand in the file
    if (!True(isOpen) || Load32(writer + 12) == 0)
        return 0;
    SetToZero(frame.Address(0), 168);
    Call(ctx, base, minidump_describe_exception, writer, frame.Address(0));
    const uint32_t source = Load32(writer + 12);
    CallMethod(ctx, base, source, 60, frame.Address(0));
    // The file is read on a computer whose bytes stand the other way round
    if (Load32(writer + 20) == 0)
        Call(ctx, base, minidump_swap_exception, frame.Address(0));
    const uint32_t fileNow = Load32(writer);
    // Note in the list of parts where this one begins, then write it
    const uint32_t position = CallMethod(ctx, base, fileNow, 20);
    Call(ctx, base, minidump_add_stream, writer, position, 168u, 6u);
    const uint32_t fileToo = Load32(writer);
    return CallMethod(ctx, base, fileToo, 12, frame.Address(0), 168u, 6u);
})

// Writes the part about when the program was started and how long it ran (number 15 of a "minidump", MiscInfo).
//   In:  r3 writer: what writes the crash file
//   Out: r3 = 1 if it worked
// (name unconfirmed)
H3_REPLACE_INT(822A81B8, crash_file_write_misc, {
    const uint32_t writer = ctx.r3.u32;
    GuestFrame frame(ctx, base, 64);
    constexpr uint32_t kMiscInfo = 15, kFactBytes = 24;
    constexpr uint32_t kIsOpen = 8, kWrite = 12, kGetPlace = 20, kGetFacts = 48;  // functions of the file, and one of the source of all facts
    if (!True(CallMethod(ctx, base, Load32(writer), kIsOpen)) || Load32(writer + 12) == 0)
        return 0;
    // {size, +4 which are valid, +8 the number of the program, +12 when it began, +16 and +20 two times}
    const uint32_t source = Load32(writer + 12), facts = frame.Address(0);
    SetToZero(facts, kFactBytes);
    CallMethod(ctx, base, source, kGetFacts, facts);
    // The file is read on a computer whose bytes stand the other way round
    if (Load32(writer + 20) == 0)
        for (uint32_t at = 0; at < kFactBytes; at += 4)
            Store32(facts + at, __builtin_bswap32(Load32(facts + at)));
    // Note in the list of parts where this one begins, then write it
    const uint32_t position = CallMethod(ctx, base, Load32(writer), kGetPlace);
    Call(ctx, base, minidump_add_stream, writer, position, kFactBytes, kMiscInfo);
    return CallMethod(ctx, base, Load32(writer), kWrite, facts, kFactBytes, kMiscInfo);
})

// Writes the memory into the file: as much of it as was asked for.
//   In:  r3 writer: what writes the crash file
//   Out: r3 = 1 if it worked
// (name unconfirmed)
H3_REPLACE_INT(822A8310, crash_file_write_memory, {
    const uint32_t writer = ctx.r3.u32;
    GuestFrame frame(ctx, base, 32);
    const uint32_t file = Load32(writer);
    // Function 2 of the file (+8): is it open?
    const uint32_t isOpen = CallMethod(ctx, base, file, 8);
    if (!True(isOpen) || Load32(writer + 12) == 0)
        return 0;
    // 0: only a list of pieces, 1: some more, 2: all memory, 3: all memory in the form for programs with 64 bits
    const uint32_t howMuch = Load32(writer + 16);
    if (howMuch == 0)
        return Call(ctx, base, crash_file_write_memory_list, writer);
    if (howMuch == 1)
        return Call(ctx, base, crash_file_write_memory_and_pieces, writer);
    if (howMuch == 2)
        return Call(ctx, base, crash_file_write_all_memory, writer);
    if (howMuch == 3)
        return Call(ctx, base, crash_file_write_memory_64, writer);
    return 0;
})

// Writes only the pieces of memory from a list (number 5 of a "minidump", MemoryList).
//   In:  r3 writer: what writes the crash file
//   Out: r3 = 1 if it worked
// (name unconfirmed)
H3_REPLACE_INT(822A83C8, crash_file_write_memory_list, {
    const uint32_t writer = ctx.r3.u32;
    constexpr uint32_t kIsOpen = 8, kGetPlace = 20;                   // functions of the file
    constexpr uint32_t kMemoryList = 5, kPieceBytes = 16;  // which part of a "minidump" this is
    GuestFrame frame(ctx, base, 32);
    const auto File = [&] { return Load32(writer); };
    const auto PieceCount = [&] { return Load32(writer + 644); };
    if (!True(CallMethod(ctx, base, File(), kIsOpen)) || Load32(writer + 12) == 0)
        return 0;
    // First how many, then 16 bytes for each: {address, size, where in the file}. The memory itself comes behind the whole list
    const uint32_t listBytes = 4 + PieceCount() * kPieceBytes, start = CallMethod(ctx, base, File(), kGetPlace);
    Call(ctx, base, minidump_add_stream, writer, start, listBytes, uint32_t(kMemoryList));
    const uint32_t isCountWritten = Call(ctx, base, minidump_write_word, writer, PieceCount()), listAt = CallMethod(ctx, base, File(), kGetPlace);
    if (!True(isCountWritten))
        return 0;
    // The memory of the first piece will be behind the list
    if (!True(Call(ctx, base, minidump_write_memory_places, writer, listAt + PieceCount() * kPieceBytes)))
        return 0;
    return True(Call(ctx, base, crash_file_write_pieces, writer)) ? 1 : 0;
})

// Writes all memory of the game except for some parts that are left out (number 5 of a "minidump", MemoryList).
//   In:  r3 writer: what writes the crash file
//   Out: r3 = 1 if it worked
// (name unconfirmed)
H3_REPLACE_INT(822A8A60, crash_file_write_all_memory, {
    const uint32_t writer = ctx.r3.u32;
    GuestFrame frame(ctx, base, 64);
    constexpr uint32_t kMostParts = 8, kPartBytes = 12, kMemoryList = 5;
    // How many programs are loaded, how many threads and other pieces there are, and how many pieces one program has
    const uint32_t programCount = frame.Address(0), otherCount = frame.Address(4), programPieces = frame.Address(8);
    Store32(otherCount, 0);
    Store32(programCount, 0);
    Store32(programPieces, 0);
    if (!True(CallMethod(ctx, base, Load32(writer), 8)))
        return 0;
    const uint32_t source = Load32(writer + 12);
    if (source == 0)
        return 0;
    CallMethod(ctx, base, source, 72, otherCount);
    const uint32_t leftOutCount = Call(ctx, base, minidump_count_memory_left_out, writer, Load32(otherCount));
    CallMethod(ctx, base, Load32(writer + 12), 36, programCount);
    uint32_t pieceCount = leftOutCount;
    for (uint32_t i = 0; i < Load32(programCount); ++i)
    {
        CallMethod(ctx, base, Load32(writer + 12), 96, i, programPieces);
        pieceCount += Load32(programPieces);
    }
    // The writer has room for 8 parts of the file: {number, size, where it begins}
    const uint32_t position = CallMethod(ctx, base, Load32(writer), 20), partCount = Load32(writer + 636);
    if (partCount < kMostParts)
    {
        const uint32_t part = writer + 28 + partCount * kPartBytes;
        Store32(part + 8, position);
        Store32(part + 4, pieceCount * 16 + 4);
        Store32(part, kMemoryList);
        Store32(writer + 636, partCount + 1);
    }
    // The places of all pieces come first, then the memory. Each step is only done if the last one worked
    bool isFine = True(Call(ctx, base, minidump_write_word, writer, pieceCount));
    const uint32_t memoryStart = CallMethod(ctx, base, Load32(writer), 20) + pieceCount * 16;
    isFine = isFine && True(Call(ctx, base, minidump_write_module_memory_places, writer, memoryStart, Load32(programCount)));
    // The other pieces lie behind the memory of the programs
    const uint32_t programBytes = Call(ctx, base, crash_file_get_modules_size, writer, Load32(programCount));
    isFine = isFine && True(Call(ctx, base, minidump_write_other_memory_places, writer, memoryStart + programBytes));
    isFine = isFine && True(Call(ctx, base, minidump_write_module_memory, writer, Load32(programCount)));
    return isFine && True(Call(ctx, base, minidump_write_other_memory, writer, leftOutCount)) ? 1 : 0;
})

// Writes the pieces of memory of the list one after another.
//   In:  r3 writer: what writes the crash file
//   Out: r3 = 1 if it worked
// (name unconfirmed)
H3_REPLACE_INT(822A8E70, crash_file_write_pieces, {
    const uint32_t writer = ctx.r3.u32;
    GuestFrame frame(ctx, base, 32);
    constexpr uint32_t kWrite = 12, kIsOpen = 8, kPieceCount = 644, kPieces = 124;
    const uint32_t file = Load32(writer);
    if (!True(CallMethod(ctx, base, file, kIsOpen)) || Load32(writer + 12) == 0)
        return 0;
    // Each piece: {address, size}
    uint32_t isFine = 1;
    for (uint32_t i = 0; True(isFine) && i < Load32(writer + kPieceCount); ++i)
    {
        const uint32_t piece = writer + kPieces + i * 8, fileNow = Load32(writer);
        isFine = CallMethod(ctx, base, fileNow, kWrite, Load32(piece), Load32(piece + 4));
    }
    return isFine;
})

// Adds up how large the pieces of the list are.
//   In:  r3 writer: what writes the crash file
//   Out: r3 = the number of bytes
// (name unconfirmed)
H3_REPLACE_INT(822A9708, crash_file_get_pieces_size, {
    const uint32_t writer = ctx.r3.u32;
    constexpr uint32_t kIsOpen = 8;                          // a function of the file
    constexpr uint32_t kPieces = 124, kPieceCount = 644;     // in the writer: {address, size}, 8 bytes each
    GuestFrame frame(ctx, base, 32);
    if (!True(CallMethod(ctx, base, Load32(writer), kIsOpen)) || Load32(writer + 12) == 0)
        return 0;
    uint32_t sum = 0;
    for (uint32_t i = 0; i < Load32(writer + kPieceCount); ++i)
        sum += Load32(writer + kPieces + i * 8 + 4);
    return sum;
})

// Adds up how large the memory of the loaded programs is.
//   In:  r3 writer: what writes the crash file
//        r4 count: how many programs
//   Out: r3 = the number of bytes
// (name unconfirmed)
H3_REPLACE_INT(822A9798, crash_file_get_modules_size, {
    const uint32_t writer = ctx.r3.u32, count = ctx.r4.u32;
    GuestFrame frame(ctx, base, 48);
    constexpr uint32_t kBegin = 88, kEnd = 92, kNext = 100;  // functions of the one who knows the programs
    const uint32_t size = frame.Address(0), place = frame.Address(4);
    Store32(place, 0);
    Store32(size, 0);
    if (!True(CallMethod(ctx, base, Load32(writer), 8, count)) || Load32(writer + 12) == 0)
        return 0;
    uint32_t sum = 0;
    for (uint32_t i = 0; i < count; ++i)
    {
        // Each program has several pieces. Without any, nothing is added
        if (!True(CallMethod(ctx, base, Load32(writer + 12), kBegin, i)))
            continue;
        while (True(CallMethod(ctx, base, Load32(writer + 12), kNext, place, size)))
            sum += Load32(size);
        CallMethod(ctx, base, Load32(writer + 12), kEnd);
    }
    return sum;
})
