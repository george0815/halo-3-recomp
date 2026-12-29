// Functions for teams, for finding what a player aims at, for choosing where a player comes back to life, and for writing and reading
// saved films.
//
// They call other functions of the game or change its memory, in the same order as the original.
// H3Native/README.md explains how to read these functions; names are guesses.

#include "cseries/vectors.h"
#include "game/game_state_layout.h"
#include "game/match_engine.h"
#include "game/match_news.h"
#include "objects/call_helpers.h"
#include "replace.h"
#include "types/simulation_kinds.h"
#include "types/variables_films.h"
#include "types/variables_levels.h"
#include "types/variables_matches.h"
#include "types/variables_menus.h"
#include "types/variables_objects.h"

#include <bit>
#include <cmath>
#include <cstdint>

namespace simulation = h3::native::simulation;  // how this console works together with others

H3_GAME_FUNCTION(82080608, system_milliseconds);
H3_GAME_FUNCTION(820807A0, game_is_playback);
H3_GAME_FUNCTION(82081358, math_sine);  // sin
H3_GAME_FUNCTION(82081428, math_cosine);  // cos
H3_GAME_FUNCTION(82082070, csstrncpy);
H3_GAME_FUNCTION(8208D430, crt_sort);
H3_GAME_FUNCTION(8209A080, object_get_origin);
H3_GAME_FUNCTION(8209BB88, level_find_leaf_of_point);
H3_GAME_FUNCTION(8209BCE8, aim_collect_rooms_in_cone);
H3_GAME_FUNCTION(8209C2F8, sphere_is_in_cone);
H3_GAME_FUNCTION(8209C390, objects_collect_from_room_groups);
H3_GAME_FUNCTION(8209C9F8, teams_are_enemies);
H3_GAME_FUNCTION(8209CA90, teams_are_allied);
H3_GAME_FUNCTION(8209CB80, object_get_velocities);
H3_GAME_FUNCTION(8209E788, structure_bsp_leaf_get_cluster_reference);
H3_GAME_FUNCTION(8209E7E0, place_is_blocked);
H3_GAME_FUNCTION(8209FCB8, object_get_center_of_mass);
H3_GAME_FUNCTION(8209FF18, object_early_mover_transform_point);
H3_GAME_FUNCTION(820A0A10, multiplayer_engine_get);
H3_GAME_FUNCTION(820A6508, film_write);
H3_GAME_FUNCTION(820A6598, file_writer_put);
H3_GAME_FUNCTION(820A67D8, stream_can_be_written);
H3_GAME_FUNCTION(820A7970, players_iterator_next_active);
H3_GAME_FUNCTION(820A8988, object_changed);
H3_GAME_FUNCTION(820AC748, object_try_and_get_and_verify_type);
H3_GAME_FUNCTION(820AC7C0, datum_try_and_get);
H3_GAME_FUNCTION(820ADE58, matrix4x3_transform_point);
H3_GAME_FUNCTION(820BAB88, cluster_reference_from_point);  // pvs_set_camera
H3_GAME_FUNCTION(820C9180, object_get_world_matrix);
H3_GAME_FUNCTION(820E8F00, unit_state_ask_at_28);
H3_GAME_FUNCTION(820F07D0, matrix4x3_from_forward_and_up);
H3_GAME_FUNCTION(820F7D68, vector3d_perpendicular);
H3_GAME_FUNCTION(820FC278, user_next_with_player);
H3_GAME_FUNCTION(820FC560, object_delete);
H3_GAME_FUNCTION(820FCF30, object_markers_get);
H3_GAME_FUNCTION(82103118, object_iterator_next);
H3_GAME_FUNCTION(821031D8, unit_child_iterator_next);
H3_GAME_FUNCTION(8210DF38, object_group_index_get);
H3_GAME_FUNCTION(82111810, multiplayer_object_iterator_next);
H3_GAME_FUNCTION(82113F00, body_get_speed_at_point);
H3_GAME_FUNCTION(82130D90, slots_in_use_count);
H3_GAME_FUNCTION(8219A840, game_description_clear);
H3_GAME_FUNCTION(821AC948, physical_memory_take_piece);
H3_GAME_FUNCTION(821AD9E0, file_rename);
H3_GAME_FUNCTION(821AEC40, file_reference_make);
H3_GAME_FUNCTION(821AED20, file_reference_get_path);
H3_GAME_FUNCTION(821BE1E0, physics_shape_touches_anything);
H3_GAME_FUNCTION(821C21D0, data_get_hash);
H3_GAME_FUNCTION(821E1BF0, film_jump_to_tick);
H3_GAME_FUNCTION(821E1FE0, film_note_cameras);
H3_GAME_FUNCTION(821EE078, stream_open);
H3_GAME_FUNCTION(821EE278, stream_close);
H3_GAME_FUNCTION(821EE360, stream_read);
H3_GAME_FUNCTION(821EE750, stream_seek);
H3_GAME_FUNCTION(821EEA08, stream_flush);
H3_GAME_FUNCTION(821EEB60, stream_clear);
H3_GAME_FUNCTION(821EFCA8, text_append_256);
H3_GAME_FUNCTION(82201690, director_set_camera);
H3_GAME_FUNCTION(82207248, player_set_wait);
H3_GAME_FUNCTION(822072B0, player_is_in_round);
H3_GAME_FUNCTION(822085C8, engine_round_counts);
H3_GAME_FUNCTION(8220A290, engine_record_find);
H3_GAME_FUNCTION(82228C40, stored_file_make_begin);
H3_GAME_FUNCTION(8224FE90, multiplayer_vehicle_for_place);
H3_GAME_FUNCTION(82277EE8, engine_has_teams);
H3_GAME_FUNCTION(82278020, game_engine_teams_are_enemies);
H3_GAME_FUNCTION(82278110, team_get_role);
H3_GAME_FUNCTION(82278198, teams_assign_to_roles);
H3_GAME_FUNCTION(82278530, match_update_teams);
H3_GAME_FUNCTION(82278A20, engine_note_teams_at_start);
H3_GAME_FUNCTION(82279258, aim_collect_targets);
H3_GAME_FUNCTION(82279418, aim_collect_from_objects);
H3_GAME_FUNCTION(82279580, object_can_be_aimed_at);
H3_GAME_FUNCTION(82279A20, aim_add_points_of_object);
H3_GAME_FUNCTION(82279C68, aim_target_describe);
H3_GAME_FUNCTION(8227A098, aim_judge_target);
H3_GAME_FUNCTION(8227A5E0, way_between_places_is_free);
H3_GAME_FUNCTION(8227B730, match_players_may_spawn_bits);
H3_GAME_FUNCTION(8227BD90, spawn_influence_get_share);
H3_GAME_FUNCTION(8227C0E0, spawn_influence_make);
H3_GAME_FUNCTION(8227C5C8, spawn_influence_from_area);
H3_GAME_FUNCTION(8227C840, spawn_influence_from_settings);
H3_GAME_FUNCTION(8227C958, spawn_influence_from_weapon);
H3_GAME_FUNCTION(8227CAF8, spawn_influence_from_vehicle);
H3_GAME_FUNCTION(8227CC68, spawn_influence_from_projectile);
H3_GAME_FUNCTION(8227CD78, spawn_influence_from_equipment);
H3_GAME_FUNCTION(8227CEA8, spawn_collect_enemies);
H3_GAME_FUNCTION(8227CF90, spawn_collect_enemies_near);
H3_GAME_FUNCTION(8227D110, spawn_collect_allies);
H3_GAME_FUNCTION(8227D218, spawn_collect_dead_teammates);
H3_GAME_FUNCTION(8227D458, spawn_collect_areas);
H3_GAME_FUNCTION(8227D608, spawn_collect_enemy_weapons);
H3_GAME_FUNCTION(8227D8A8, spawn_collect_vehicles);
H3_GAME_FUNCTION(8227D9E8, spawn_collect_projectiles);
H3_GAME_FUNCTION(8227DB20, spawn_collect_equipment);
H3_GAME_FUNCTION(8227DC58, spawn_collect_from_engine);
H3_GAME_FUNCTION(8227DD60, multiplayer_globals_get_constants);
H3_GAME_FUNCTION(8227DDC0, multiplayer_get_weapon_spawn_influence);
H3_GAME_FUNCTION(8227DEC0, vehicle_get_spawn_influence);
H3_GAME_FUNCTION(8227E018, projectile_get_spawn_settings);
H3_GAME_FUNCTION(8227E148, multiplayer_get_equipment_spawn_influence);
H3_GAME_FUNCTION(8227E248, players_are_enemies);
H3_GAME_FUNCTION(8227E3B0, film_header_construct);
H3_GAME_FUNCTION(8227E768, film_file_begin);
H3_GAME_FUNCTION(8227EB80, film_streams_clear);
H3_GAME_FUNCTION(8227ED00, film_file_finish);
H3_GAME_FUNCTION(8227EE38, film_file_write_end);
H3_GAME_FUNCTION(8227F118, file_stream_read_all);
H3_GAME_FUNCTION(8227F178, film_head_is_valid);
H3_GAME_FUNCTION(8227F5A0, film_buffers_take);
H3_GAME_FUNCTION(8227F8C0, downloaded_file_get);
H3_GAME_FUNCTION(8227FFD0, note_list_get_free);
H3_GAME_FUNCTION(82280198, note_list_find_before);
H3_GAME_FUNCTION(82280308, film_states_find_after);
H3_GAME_FUNCTION(82281B00, film_clip_fill_block);
H3_GAME_FUNCTION(82283F08, content_catalogue_find_by_path);
H3_GAME_FUNCTION(82284630, content_file_open);
H3_GAME_FUNCTION(822847D0, content_file_let_go);
H3_GAME_FUNCTION(822E6AD8, flag_get_by_place_in_list);
H3_GAME_FUNCTION(82318F30, object_description_begin);
H3_GAME_FUNCTION(823195B0, object_new);
H3_GAME_FUNCTION(82328908, unit_give_weapon);
H3_GAME_FUNCTION(82329148, unit_has_weapon);
H3_GAME_FUNCTION(8234B6B0, weapon_slot_muzzle_get);
H3_GAME_FUNCTION(82351C40, object_get_spawn_place);
H3_GAME_FUNCTION(82351FF8, unit_describe_body);
H3_GAME_FUNCTION(823A97C0, engine_state_note_change);
H3_GAME_FUNCTION(823AD388, file_write_author_block);
H3_GAME_FUNCTION(8247BAB8, user_find_who_may_keep_films);
H3_GAME_FUNCTION(8258DEF0, memory_move);
H3_GAME_FUNCTION(8258E090, memory_copy);
H3_GAME_FUNCTION(8258E5C0, memory_fill);  // memset

namespace
{
    using namespace h3::native::objects::call_helpers;
    namespace match_news = h3::native::game::match_news;
    using h3::native::game::EngineOfMatch;
    using h3::native::game::RulesOfMatch;
    using namespace h3::native::vars;
    namespace objects = h3::native::objects;
    namespace tls = h3::native::game::tls;  // the list of each thread: where the parts of the game's state are
    namespace ppc = h3::native::cseries::ppc;
    using h3::native::Call;
    using h3::native::GuestFrame;
    using h3::native::cseries::vectors::ReadVector;
    using h3::native::cseries::vectors::Vector;
    using h3::native::cseries::vectors::WriteVector;
    using objects::Load16;
    using objects::Load32;
    using objects::Load8;
    using objects::ShiftBit;
    using objects::Single;
    using objects::TlsSlot;

    // Where the addresses of some of the game's tables are in the thread's list

    // Places in the game's memory
    constexpr uint32_t kNoPlace = 0x8203AAC8;  // a place without turn or shift, 52 bytes
    constexpr uint32_t kFilmMemory = 0x827833B4;  // where the memory for films comes from
    constexpr uint32_t kAimToSort = 0x828C4270;  // the settings for aiming while the targets are sorted

        // One entry of the list of players {.., +40 their character, or kNone while they are dead, .., +312 their team}
        constexpr uint32_t kPlayerSize = 880, kPlayerUnit = 40;

        // An "influence" is something that makes the places around it better or worse for a player who comes back to life: {(byte) its shape, +1
        // (byte)
        // what it is, +2 (2 bytes) for which team, +4 to +12 its measures, +16 where it is and how it is turned (52 bytes, the place at +40 of them),
        // +68 the weight: how much it counts}. A list of them is {.., +2 (2 bytes) how many, +4 the entries}
        constexpr uint32_t kInfluenceSize = 72, kInfluencePlace = 16 + 40, kInfluenceWeight = 68, kMostInfluences = 222;
        enum InfluenceKind : uint32_t
        {
            kEnemyNear = 1,
            kDeadFriend = 4,
            kArea = 5,
            kWeapon = 6,
            kVehicle = 7,
            kShot = 8,
            kEquipment = 9,
            kTerritory1 = 13,  // two goals of a match that have limits like an area; names unconfirmed
            kTerritory2 = 14
        };
        enum InfluenceShape : uint32_t { kCylinder = 0, kRod = 1, kCone = 2, kBox = 3, kBall = 4 };

        // Begins an influence: empty, for all teams (8), at the place of an object
        void BeginInfluence(PPCContext& ctx, uint8_t* base, uint32_t influence, uint32_t kind, uint32_t object)
        {
            constexpr uint32_t kAllTeams = 8, kPlaceBytes = 52;
            SetToZero(influence, kInfluenceSize);
            Store8(influence + 1, kind);
            Store16(influence + 2, kAllTeams);
            if (object == kNone)
                Call(ctx, base, memory_copy, influence + 16, kNoPlace, kPlaceBytes);
            else
                Call(ctx, base, object_get_world_matrix, object, influence + 16);
        }

        // Puts a copy of an influence at the end of a list. Gives false if the list is full
        bool AddInfluence(PPCContext& ctx, uint8_t* base, uint32_t list, uint32_t influence)
        {
            const uint32_t count = list + 2;
            if (Load16(count) >= kMostInfluences)
                return false;
            Call(ctx, base, memory_copy, list + 4 + SignedShort(count) * kInfluenceSize, influence, kInfluenceSize);
            Store16(count, Load16(count) + 1u);
            return true;
        }

        // Goes through all objects of one type, and adds an influence for each one that counts, until there are "most" of them.
        //   search: 28 free bytes for the search, and 4 bytes behind them room for one influence; types: one bit for each type; make: the function
        // that
        //   gives an influence its shape and weight, and says whether it counts
        uint32_t CollectObjects(PPCContext& ctx, uint8_t* base, uint32_t list, uint32_t search, uint32_t types, uint32_t most, uint32_t kind,
            h3::native::GuestFunction make)
        {
            const uint32_t influence = search + 32;
            BeginObjectSearch(search, types);
            uint32_t count = 0;
            while (True(Call(ctx, base, object_iterator_next, search)) && count < most)
            {
                const uint32_t object = Load32(search + 20);
                BeginInfluence(ctx, base, influence, kind, object);
                if (!True(Call(ctx, base, make, object, influence)))
                    continue;
                if (!AddInfluence(ctx, base, list, influence))
                    break;
                ++count;
            }
            return ctx.r3.u32;
        }

        // Makes a rod out of an influence, which lies along the way that something moves: its middle is half of its length ahead.
        //   speedAt: how it moves; sideAt: 12 free bytes
        void PutAhead(PPCContext& ctx, uint8_t* base, uint32_t influence, uint32_t speedAt, uint32_t sideAt, double length)
        {
            const uint32_t place = influence + kInfluencePlace;
            const Vector speed = ReadVector(speedAt), from = ReadVector(place);
            const uint32_t side = Call(ctx, base, vector3d_perpendicular, speedAt, sideAt);
            Call(ctx, base, matrix4x3_from_forward_and_up, influence + 16, side, speedAt);
            const double half = Single(length * Real(kHalf));
            WriteVector(place, { Single(half * speed.x + from.x), Single(half * speed.y + from.y), Single(half * speed.z + from.z) });
        }

        // The weapon in the hands of a character, or the gun of a vehicle, or kNone.
        //   data: the object's data {.., +602 (s8) in which slot it is, or -1, .., +608 the weapons in all slots}
        uint32_t WeaponInUse(uint32_t data)
        {
            const int32_t slot = Byte(data + 602);
            return slot != -1 ? Load32(data + 608 + uint32_t(slot) * 4) : kNone;
        }

        // The settings for multiplayer that all levels share {.., +268 and +272 how many grenades a player begins with, .., +280 those for coming
        // back
        // to life}, or 0
        uint32_t SharedMultiplayerSettings()
        {
            const uint32_t globals = Load32(kGameGlobalsTag), tag = globals != 0 ? Load32(globals + 416) : kNone;
            const uint32_t multiplayer = tag != kNone ? TagData(tag) : 0;
            return multiplayer != 0 && int32_t(Load32(multiplayer + 12)) > 0 ? Load32(multiplayer + 16) : 0;
        }

        // Kind of the running game (kGame, +16): a match of multiplayer. (1 is the campaign)
        constexpr uint32_t kMatch = 2;

        // The stored states of a film: 16 entries of 24 bytes {.., +4 the tick, .., +20 (byte) 1 if it must stay, +21 (byte) 1 while it is whole, ..,
        // +23 (byte) 1 if the entry is in use}
        constexpr uint32_t kStoredStates = 16, kStoredStateSize = 24, kStateTick = 4, kStateStays = 20, kStateIsWhole = 21, kStateIsUsed = 23;
}

// Tells which teams play in this round, one bit for each. (In games without teams: none.)
//   Out: r3 = the bits, or 0
// (name unconfirmed)
H3_REPLACE_INT(82278088, teams_get_with_lives, {
    GuestFrame frame(ctx, base, 16);
    if (EngineOfMatch(ctx) == 0)
        return 0;
    const uint32_t hasTeams = Call(ctx, base, engine_has_teams);
    if (True(hasTeams))
        return uint32_t(Load16(TlsSlot(ctx, tls::kGameEngineGlobals) + 10));
    return 0;
})

// The map doesn't name teams, it names roles, such as defender and attacker. In each round the rules decide which team plays which role.
// Tells which role a team has now.
//   In:  r3 the team
//   Out: r3 = its role, 0 to 7, or 8 if it has none
// (name unconfirmed)
H3_REPLACE_INT(82278110, team_get_role, {
    const uint32_t team = ctx.r3.u32;
    // +8 in the state of the match: one bit for each role that is played. +16: which team plays it, 2 bytes for each role
    uint32_t role = 0;
    uint32_t teamAt = 16;
    do
    {
        uint32_t isPlayed = 0;
        // Roles that nobody plays in this round don't count
        if (role <= 8)
            isPlayed = ((uint32_t(Load16(TlsSlot(ctx, tls::kGameEngineGlobals) + 8)) & ShiftBit(role)) != 0 ? 1u : 0u);
        if (True(isPlayed) && SignedShort(TlsSlot(ctx, tls::kGameEngineGlobals) + teamAt) == team)
        {
            // None was it: 8 stands for "no role"
            if (role == 9)
                return 8;
            return role;
        }
        role = role + 1;
        teamAt = teamAt + 2;
    } while (int32_t(teamAt) < 34);
    if (role == 9)
        return 8;
    return role;
})

// Decides at the beginning of a round which teams play and which roles they have. Only the console that runs the match does this.
//   In:  r3 first: comes back if there is nothing to do
//   Out: r3 = a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(82278360, engine_choose_teams, {
    const uint32_t first = ctx.r3.u32;
    GuestFrame frame(ctx, base, 16);
    // The others are told by the console that runs the match
    if (Load8(TlsSlot(ctx, kGame) + 20) == simulation::kClient)
        return first;
    // Which kind of match is it, 1 to 10? Without one there is nothing to decide
    if (EngineOfMatch(ctx) == 0)
        return first;
    const uint32_t hasTeams = Call(ctx, base, engine_has_teams);
    if (!True(hasTeams))
        return hasTeams;
    // In the first round nobody has noted yet which teams there are
    if (Load16(TlsSlot(ctx, tls::kGameEngineGlobals) + 6) == 0)
        Call(ctx, base, engine_note_teams_at_start);
    Call(ctx, base, teams_assign_to_roles);
    return Call(ctx, base, match_update_teams);
})

// Gives the next team after this one that has players who are really there.
//   In:  r3 the team, or kNone to begin with the first one
//   Out: r3 = the next team, or kNone if there is none behind it
// (name unconfirmed)
H3_REPLACE_INT(82278490, team_get_next_active, {
    const uint32_t team = ctx.r3.u32;
    const uint32_t first = team + 1;
    // There are 8 teams
    if (int32_t(first) >= 8)
        return kNone;
    // +12 in the state of the match: one bit for each team with players
    const uint32_t active = Load16(TlsSlot(ctx, tls::kGameEngineGlobals) + 12);
    uint32_t next = first;
    do
    {
        if ((ShiftBit(next) & active) != 0)
            return next;
        next = next + 1;
    } while (int32_t(next) < 8);
    return kNone;
})

// Gives the next team after this one that has no players. Such teams get the roles that are left over.
//   In:  r3 the team, or kNone to begin with the first one
//   Out: r3 = the next team, or kNone if there is none behind it
// (name unconfirmed)
H3_REPLACE_INT(822784E0, team_get_next_inactive, {
    const uint32_t team = ctx.r3.u32;
    const uint32_t first = team + 1;
    // There are 8 teams
    if (int32_t(first) >= 8)
        return kNone;
    // +12 in the state of the match: one bit for each team with players
    const uint32_t active = Load16(TlsSlot(ctx, tls::kGameEngineGlobals) + 12);
    uint32_t next = first;
    do
    {
        if ((ShiftBit(next) & active) == 0)
            return next;
        next = next + 1;
    } while (int32_t(next) < 8);
    return kNone;
})

// Tells whether the players of a team have no lives left.
//   In:  r3 the team
//   Out: r3 = 1 or 0
// (name unconfirmed)
H3_REPLACE_INT(822786B0, team_has_no_lives, {
    const uint32_t team = ctx.r3.u32;
    GuestFrame frame(ctx, base, 48);
    const uint32_t hasTeams = Call(ctx, base, engine_has_teams);
    // Only matters with teams, and only in matches where lives are counted
    if (!True(hasTeams))
        return 0;
    const uint32_t areLivesCounted = Call(ctx, base, match_players_may_spawn_bits);
    if (!True(areLivesCounted))
        return 0;
    Store32(frame.Address(12), kNone);
    Store32(frame.Address(8), kNone);
    Store32(frame.Address(4), TlsSlot(ctx, kPlayers));
    // Go through all entries of the table that are in use and take part
    const uint32_t isThere = Call(ctx, base, players_iterator_next_active, frame.Address(0));
    if (!True(isThere))
        return 1;
    uint32_t lives = 0;
    while (true)
    {
        const uint32_t player = Load32(frame.Address(0));
        // +312 is the player's team, +710 how many lives they have left. The lives of all of them together count
        const uint32_t livesNow = Load32(player + 312) == team ? SignedShort(player + 710) + lives : lives;
        const uint32_t isNext = Call(ctx, base, players_iterator_next_active, frame.Address(0));
        lives = livesNow;
        // That was the last player
        if (!True(isNext))
            break;
    }
    // Somebody can still come back
    if (int32_t(lives) > 0)
        return 0;
    return 1;
})

// Counts the players of a team who are alive.
//   In:  r3 the team
//   Out: r3 = how many
// (name unconfirmed)
H3_REPLACE_INT(82278790, team_count_living, {
    const uint32_t team = ctx.r3.u32;
    GuestFrame frame(ctx, base, 48);
    const uint32_t hasTeams = Call(ctx, base, engine_has_teams);
    uint32_t count_ = 0;
    // +10 in the state of the match: one bit for each team that plays in this round
    if (True(hasTeams) && !(team > 7 || (uint32_t(Load16(TlsSlot(ctx, tls::kGameEngineGlobals) + 10)) & ShiftBit(team)) == 0))
    {
        Store32(frame.Address(12), kNone);
        Store32(frame.Address(8), kNone);
        Store32(frame.Address(4), TlsSlot(ctx, kPlayers));
        // Go through all entries of the table that are in use and take part
        while (True(Call(ctx, base, players_iterator_next_active, frame.Address(0))))
        {
            const uint32_t player = Load32(frame.Address(0));
            // +312 is the player's team, +40 their character (none while they are dead)
            count_ = Load32(player + 312) == team && Load32(player + 40) != kNone ? count_ + 1 : count_;
        }
    }
    return count_;
})

// Notes which teams have players, and adds more teams until there are as many as the map has places for.
//   Out: r3 = what the last function leaves
// (name unconfirmed)
H3_REPLACE_INT(82278A20, engine_note_teams_at_start, {
    // the players in the settings of the match: {(byte) in use, .., +256 the team}
    constexpr uint32_t kSeats = 16, kSeatsAt = 58784, kSeatSize = 296;
    constexpr uint32_t kMostTeams = 8, kLives = 34;
    GuestFrame frame(ctx, base, 32);
    // Which teams have players? One bit for each team
    uint32_t teams = 0, count = 0;
    for (uint32_t i = 0; i < kSeats; ++i)
    {
        const uint32_t seat = TlsSlot(ctx, kGame) + kSeatsAt + i * kSeatSize, team = Load32(seat + 256);
        if (Load8(seat) == 0 || team == kNone || (teams & ShiftBit(team)) != 0)
            continue;
        teams = uint16_t(teams | ShiftBit(team));
        ++count;
    }
    // The map has places for some teams (9 bits; the last one stands for "everybody"). If there are fewer teams than that, empty ones are added, but
    // not when nobody plays at all
    const uint32_t state = TlsSlot(ctx, tls::kGameEngineGlobals), possible = uint32_t(std::popcount(Load16(state + 4) & 0x1FFu));
    const uint32_t wanted = possible < kMostTeams ? possible : kMostTeams;
    if (count > 0)
        for (uint32_t team = 0; team < kMostTeams && count < wanted; ++team)
            if ((teams & ShiftBit(team)) == 0)
            {
                teams |= ShiftBit(team);
                ++count;
            }
    Store16(state + 6, teams);
    Call(ctx, base, engine_state_note_change, 1u);

    // Each team gets its lives. The rules of a match begin at +568 {.., +266 (byte) how many lives a team has}
    const uint32_t rules = RulesOfMatch(ctx), lives = Load8(rules + 266);
    for (uint32_t team = 0; team < kMostTeams; ++team)
        Store8(TlsSlot(ctx, tls::kGameEngineGlobals) + kLives + team, lives);
    return Call(ctx, base, engine_state_note_change, 2u);
})

// Finds what a player aims at: collects everything in a cone in front of them, sorts it, and takes the first thing that nothing stands
// before.
//   In:  r3 settings: how the weapon helps with aiming
//        r4 position: the player's eye
//        r5 forward: where they look
//        r6 team: their team
//        r7 ignored: their own body
//        r8 sixth: handed on
//        r9 out: gets the target, 108 bytes
//   Out: r3 = 1 if there is one
// (name unconfirmed)
H3_REPLACE_INT(82279120, aim_find_target, {
    constexpr uint32_t kAimCompareTargets = 0x8227A490;
    const uint32_t settings = ctx.r3.u32, position = ctx.r4.u32, forward = ctx.r5.u32, team = ctx.r6.u32, ignored = ctx.r7.u32, sixth = ctx.r8.u32;
    const uint32_t out = ctx.r9.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 7008);
    // In which room are they?
    const uint32_t leaf = Call(ctx, base, level_find_leaf_of_point, position, frame.Address(0));
    uint32_t cluster = 0;
    if (leaf == kNone)
        cluster = kNone;
    else
        cluster = Call(ctx, base, structure_bsp_leaf_get_cluster_reference, Load32(frame.Address(0)), leaf);
    Store16(frame.Address(0), cluster);
    if (Load8(frame.Address(0)) == 255)
        return 0;
    // Collect all who could be meant
    const uint32_t count_ = Call(ctx, base, aim_collect_targets, settings, cluster, position, forward, team, ignored, sixth,
        frame.Address(16));
    if (int32_t(count_) <= 0)
        return 0;
    // The best one first
    Store32(kAimToSort, settings);
    Call(ctx, base, crt_sort, frame.Address(16), count_, 108u, kAimCompareTargets);
    Store32(kAimToSort, 0);
    uint32_t target = 0;
    uint32_t targetAt = frame.Address(48);
    while (true)
    {
        // Take the first one that no wall hides
        const uint32_t isFree = Call(ctx, base, way_between_places_is_free, position, targetAt - 24, 0u, ignored,
            Load32(targetAt - 32), uint32_t(Load8(settings + 1)));
        if (!True(isFree))
        {
            const uint32_t next = target + 1;
            if (int32_t(next) >= int32_t(count_))
                break;
            target = next;
            targetAt = targetAt + 108;
            continue;
        }
        Call(ctx, base, memory_copy, out, target * 108 + frame.Address(16), 108u);
        return 1;
    }
    return 0;
})

// Collects up to 64 things in a cone, from all groups of rooms that the cone meets.
//   In:  r3 settings: how the weapon helps with aiming
//        r4 cluster: the room of the eye
//        r5 position: the eye
//        r6 forward: where they look
//        r7 team: their team
//        r8 ignored: their own body
//        r9 seventh: handed on
//        r10 out: gets the things
//   Out: r3 = how many
// (name unconfirmed)
H3_REPLACE_INT(82279258, aim_collect_targets, {
    const uint32_t settings = ctx.r3.u32, cluster = ctx.r4.u32, position = ctx.r5.u32, forward = ctx.r6.u32, team = ctx.r7.u32, ignored = ctx.r8.u32;
    const uint32_t seventh = ctx.r9.u32, out = ctx.r10.u32;
    constexpr uint32_t kMostTargets = 64;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 8864);
    // There are three kinds of help with aiming, each with an angle and a reach. Take the widest angle and the longest reach of them
    const auto Larger = [](double a, double b) { return a > b ? a : b; };
    const double reach = Larger(Real(settings + 8), Larger(Real(settings + 40), Real(settings + 20)));
    const double angle = Larger(Real(settings + 4), Larger(Real(settings + 36), Real(settings + 16)));
    // A weapon that doesn't help at all has no targets
    const double zero = Real(kZero);
    if (!(reach > zero && angle > zero))
        return 0;
    // Together they are a cone in front of the player
    ctx.f1.f64 = angle;
    Call(ctx, base, math_sine);
    const double sine = Single(ctx.f1.f64);
    ctx.f1.f64 = angle;
    Call(ctx, base, math_cosine);
    const double cosine = Single(ctx.f1.f64);
    const auto PassCone = [&] {
        ctx.f1.f64 = reach;
        ctx.f2.f64 = sine;
        ctx.f3.f64 = cosine;
    };
    // Which rooms does the cone reach, and what is in them?
    const uint32_t rooms = frame.Address(32), objects = frame.Address(544);
    Store32(frame.Address(4), 0);  // (the 9th argument)
    PassCone();
    const uint32_t roomCount = Call(ctx, base, aim_collect_rooms_in_cone, cluster, position, forward, 0u, 0u, 0u, 0u, rooms);
    const uint32_t objectCount = Call(ctx, base, objects_collect_from_room_groups, 1u, 0u, 0u, roomCount, rooms, 0u, objects);
    // Look at one thing after the other, with all that hangs on it
    uint32_t count = 0;
    for (uint32_t i = 0; int32_t(i) < int32_t(objectCount) && int32_t(count) < int32_t(kMostTargets); ++i)
    {
        // (These are the 9th to the 12th argument: there are too many for the registers)
        Store32(frame.Address(28), out);
        Store32(frame.Address(20), count);
        Store32(frame.Address(12), seventh);
        Store32(frame.Address(4), ignored);
        PassCone();
        count = Call(ctx, base, aim_collect_from_objects, settings, Load32(objects + i * 4), position, forward, 0u, 0u, 0u, team);
    }
    return count;
})

// Goes through a chain of things and all that hangs on them, and collects those in the cone.
//   In:  r3 settings: how the weapon helps with aiming
//        r4 first: the first thing
//        r5 position: the eye
//        r6 forward: where they look
//        r10 team: the player's team
//        r1 + 92 stackArgument92_: handed on
//        r1 + 84 stackArgument84_: handed on
//        r1 + 108 stackArgument108_: handed on
//        r1 + 100 stackArgument100_: handed on
//        f1 reach: how far they can aim
//        f2 sine: the sine of half the cone
//        f3 cosine: its cosine
//   Out: r3 = how many
// (name unconfirmed)
H3_REPLACE_INT(82279418, aim_collect_from_objects, {
    const uint32_t settings = ctx.r3.u32, first = ctx.r4.u32, position = ctx.r5.u32, forward = ctx.r6.u32, team = ctx.r10.u32;
    // Four arguments come over the stack
    const uint32_t callersStack = ctx.r1.u32, ignored = Load32(callersStack + 84), seventh = Load32(callersStack + 92),
        out = Load32(callersStack + 108);
    const double reach = ctx.f1.f64, sine = ctx.f2.f64, cosine = ctx.f3.f64;
    constexpr int32_t kMostTargets = 64;
    uint32_t count = Load32(callersStack + 100);
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 176);
    const uint32_t isFriend = frame.Address(32);  // (byte)
    uint32_t object = first;
    do
    {
        // {.., +8 the next one beside it, +12 the first one that hangs on it, .., +32 the middle of a ball around it, +44 how large the ball is}
        const uint32_t data = Data(ctx, object);
        Store8(isFriend, 0);
        // Does the ball around the thing touch the cone at all?
        ctx.f1.f64 = Real(data + 44);
        ctx.f2.f64 = reach;
        ctx.f3.f64 = sine;
        ctx.f4.f64 = cosine;
        if (True(Call(ctx, base, sphere_is_in_cone, data + 32, 0u, position, forward)))
        {
            // Is it something that a player may aim at?
            if (True(Call(ctx, base, object_can_be_aimed_at, object, team, ignored, seventh, isFriend)))
                count = Call(ctx, base, aim_add_points_of_object, settings, object, team, uint32_t(Load8(isFriend)), position, forward, count, out);
            if (int32_t(count) >= kMostTargets)
                return count;
            // Then what hangs on it, in the same way
            if (const uint32_t child = Load32(data + 12); child != kNone)
            {
                Store32(frame.Address(28), out);
                Store32(frame.Address(20), count);
                Store32(frame.Address(12), seventh);
                Store32(frame.Address(4), ignored);
                ctx.f1.f64 = reach;
                ctx.f2.f64 = sine;
                ctx.f3.f64 = cosine;
                count = Call(ctx, base, aim_collect_from_objects, settings, child, position, forward, 0u, 0u, 0u, team);
                if (int32_t(count) >= kMostTargets)
                    return count;
            }
        }
        // And the next one beside it
        object = Load32(data + 8);
    } while (object != kNone);
    return count;
})

// Looks at who sits in a vehicle, for the help with aiming: it doesn't pull the crosshair to a vehicle that a friend sits in.
//   In:  r3 object: the vehicle
//        r4 team: the team of the one who aims
//        r5 out: (byte) gets 1 if a friend sits in it
//   Out: r3 = 1 if somebody sits in it who matters, a friend or an enemy
// (name unconfirmed)
H3_REPLACE_INT(822798D0, vehicle_has_friend_and_enemy, {
    const uint32_t object = ctx.r3.u32, team = ctx.r4.u32, out = ctx.r5.u32;
    GuestFrame frame(ctx, base, 96);
    // The iterator: {the vehicle, +4 who sits there, +8 (2 bytes) in which seat, +12 what comes next}
    Store32(frame.Address(0), object);
    Store32(frame.Address(4), kNone);
    Store16(frame.Address(8), kNone);
    const uint32_t objectData = Data(ctx, object);
    const uint32_t tag = Load32(objectData);
    const uint32_t definition = TagData(tag);
    Store8(out, 0);
    Store32(frame.Address(12), Load32(Data(ctx, object) + 12));
    uint32_t hasEnemy = 0;
    // Everybody who sits in it
    while (Call(ctx, base, unit_child_iterator_next, frame.Address(0)))
    {
        const uint32_t seat = SignedShort(frame.Address(8));
        uint32_t hasEnemyNow = 0;
        // Things that hang on the vehicle without a seat don't count
        if (seat == kNone)
            hasEnemyNow = hasEnemy;
        else
        {
            // +376 of a character is its team
            const uint32_t riderTeam = Load32(Data(ctx, Load32(frame.Address(4))) + 376);
            const uint32_t areEnemies = Call(ctx, base, teams_are_enemies, team, riderTeam);
            uint32_t isFriend = 0;
            if (True(areEnemies))
            {
                const uint32_t areAllied = Call(ctx, base, teams_are_allied, team, riderTeam);
                isFriend = True(areAllied) ? 1u : 0u;
            }
            else
                isFriend = 1;
            if (True(isFriend))
            {
                // A friend decides at once. But not one who only holds on to it to throw the driver out (bit 11: a seat for boarding)
                if (((Load32(seat * 228 + Load32(definition + 676)) >> 11) & 1) == 0)
                {
                    Store8(out, 1);
                    return 1;
                }
                hasEnemyNow = hasEnemy;
            }
            else
                hasEnemyNow = 1;
        }
        hasEnemy = hasEnemyNow;
    }
    return hasEnemy;
})

// Adds the points of a thing that one can aim at: the thing itself, and the marked places of its model.
//   In:  r3 settings: how the weapon helps with aiming
//        r4 the object
//        r5 team: the player's team
//        r6 isFriend: 1 for a friend
//        r7 position: the eye
//        r8 forward: where they look
//        r9 count_: how many there are already
//        r10 out: the list
//   Out: r3 = how many
// (name unconfirmed)
H3_REPLACE_INT(82279A20, aim_add_points_of_object, {
    const uint32_t settings = ctx.r3.u32, object = ctx.r4.u32, team = ctx.r5.u32, isFriend = ctx.r6.u32, position = ctx.r7.u32, forward = ctx.r8.u32;
    const uint32_t before = ctx.r9.u32, out = ctx.r10.u32;
    constexpr uint32_t kVehicleType = 1, kMostTargets = 64, kTargetSize = 108;
    constexpr uint32_t kIsUnimportant = 1 << 4;                                    // bit of a model
    constexpr uint32_t kPointSize = 32, kMarkerSize = 112, kMarkerPlace = 56;  // a point that the model names; a marker that was found
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 368);
    // The settings can leave out vehicles
    const uint32_t definition = TagData(Load32(Data(ctx, object)));
    if (Load8(settings + 1) != 0 && Load8(ObjectEntry(ctx, object) + 3) == kVehicleType)
        return before;
    // The points of an unimportant model count less. How much less is in the settings of the game
    double weight = Real(kOne);
    if (const uint32_t model = Load32(definition + 64); model != kNone && (Load32(TagData(model) + 232) & kIsUnimportant) != 0)
        weight = Real(Load32(Load32(kGameGlobalsTag) + 264) + 8);

    // Adds one point to the list, if there is room and it is inside of the cone.
    //   point: what the model says about it {the name of a marker, .., +16 how much it counts}, or 0 for the middle of the thing
    uint32_t count = before;
    const auto Add = [&](uint32_t number, uint32_t point, uint32_t place, uint32_t otherPlace) {
        if (int32_t(count) >= int32_t(kMostTargets))
            return;
        const uint32_t target = out + count * kTargetSize;
        Store32(frame.Address(20), target);
        Store32(frame.Address(12), forward);
        Store32(frame.Address(4), position);
        if (!True(Call(ctx, base, aim_target_describe, settings, object, team, isFriend, number, point, place, otherPlace)))
            return;
        ctx.f1.f64 = point == 0 ? weight : Single(Real(point + 16) * weight);
        if (True(Call(ctx, base, aim_judge_target, settings, 0u, target)))
            ++count;
    };
    Add(kNone, 0, 0, 0);
    // And the points that the model names, such as head and body {.., +148 how many, +152 where they are}
    const uint32_t modelTag = Load32(definition + 64);
    if (modelTag == kNone)
        return count;
    const uint32_t model = TagData(modelTag), markers = frame.Address(32);
    for (uint32_t i = 0; int32_t(i) < int32_t(Load32(model + 148)); ++i)
    {
        // A point can have two ends, like a line
        const uint32_t point = Load32(model + 152) + i * kPointSize, found = uint16_t(Call(ctx, base, object_markers_get, object, Load32(point),
            markers, 2u, 0u));
        if (found != 0)
            Add(i, point, markers + kMarkerPlace, found == 2 ? markers + kMarkerSize + kMarkerPlace : 0);
    }
    return count;
})

// Compares two things that a player may aim at: first how well they aim, then the angles and the distances.
//   In:  r3 first: the one
//        r4 second: the other
//   Out: r3 = -1 if the first is better, 1 if the second is, or the difference of their numbers
// (name unconfirmed)
H3_REPLACE_INT(8227A490, aim_compare_targets, {
    const uint32_t first = ctx.r3.u32, second = ctx.r4.u32;
    constexpr uint32_t kBits = 100, kIsFriend = 52;
    ppc::FlushModeOff flushModeOff(ctx);
    double firstScore = Real(first + 88), secondScore = Real(second + 88);
    // The settings may prefer some points (+32: two bits); the others lose a half
    if (const uint32_t settings = Load32(kAimToSort); settings != 0)
    {
        struct Preference { uint32_t ofSettings, ofTarget; };
        for (const Preference wish : { Preference{ 1 << 5, 1 << 0 }, Preference{ 1 << 4, 1 << 1 } })
        {
            if ((Load32(settings + 32) & wish.ofSettings) == 0)
                continue;
            if ((Load32(first + kBits) & wish.ofTarget) == 0)
                firstScore = Single(firstScore - Real(kHalf));
            if ((Load32(second + kBits) & wish.ofTarget) == 0)
                secondScore = Single(secondScore - Real(kHalf));
        }
    }
    if (firstScore > secondScore)
        return kNone;
    if (firstScore < secondScore)
        return 1;
    // Then two more numbers, where the larger one is better too
    for (const uint32_t at : { 92u, 96u })
    {
        if (Real(first + at) > Real(second + at))
            return kNone;
        if (Real(first + at) < Real(second + at))
            return 1;
    }
    // Then the smaller angle, and then the shorter distance
    for (const uint32_t at : { 80u, 84u })
    {
        if (Real(first + at) < Real(second + at))
            return kNone;
        if (Real(first + at) > Real(second + at))
            return 1;
    }
    // An enemy before a friend
    const bool isFirstFriend = Load8(first + kIsFriend) != 0, isSecondFriend = Load8(second + kIsFriend) != 0;
    if (isFirstFriend != isSecondFriend)
        return isFirstFriend ? 1u : kNone;
    // Everything is equal: the lower part of the handle decides, so that the order stays the same
    return (Load32(first) & 0xFFFF) - (Load32(second) & 0xFFFF);
})

// Tells how fast a thing moves that a player aims at, and on which body it stands, so that the aiming can go along with it.
//   In:  r3 the object
//        r4 isRelative: 1 to take the speed of the ground away
//        r5 speed: gets the speed
//        r6 belowAt: gets the object below
//        r7 vehicleAt: gets the vehicle below
//        r8 bodyAt: gets the number of its body
//   Out: r3 = what the last function leaves
// (name unconfirmed)
H3_REPLACE_INT(8227A740, aim_get_target_motion, {
    const uint32_t object = ctx.r3.u32, isRelative = ctx.r4.u32, speed = ctx.r5.u32, belowAt = ctx.r6.u32, vehicleAt = ctx.r7.u32,
        bodyAt = ctx.r8.u32;
    constexpr uint32_t kCharacterType = 0, kLiesStill = 1 << 9;
    constexpr uint32_t kMovesHow = 1218, kStandsOn = 1316, kStandsOnBody = 1256, kGroundOut = 1324;  // in a character's data
    constexpr uint32_t kOnGround = 1;                                                               // how it moves
    constexpr uint32_t kPhysicsSize = 144;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 144);
    // Begin with: it stands on nothing
    Store32(bodyAt, kNone);
    Store32(belowAt, kNone);
    Store32(vehicleAt, kNone);
    // Only a character on its own feet stands on something {.., +16 what it hangs on, .., +172 bits}. Of all other things take just the speed
    const uint32_t data = Data(ctx, object);
    if (Load8(ObjectEntry(ctx, object) + 3) != kCharacterType || Load32(data + 16) != kNone || (Load32(data + 172) & kLiesStill) != 0)
        return Call(ctx, base, object_get_velocities, object, speed, 0u);

    // How fast does the ground move?
    const uint32_t groundSpeed = frame.Address(0), groundTurn = frame.Address(16), place = frame.Address(32);
    Copy(groundSpeed, kZeroVector, 12);
    Copy(groundTurn, kZeroVector, 12);
    Call(ctx, base, object_get_center_of_mass, object, place);
    if (True(Call(ctx, base, object_early_mover_transform_point, object, place, groundSpeed, groundTurn, 0u, 0u)))
        // It stands on a part of the level that moves, such as a lift
        Store32(belowAt, Call(ctx, base, object_group_index_get, object));
    else if (Load8(data + kMovesHow) == kOnGround)
    {
        // Or on a vehicle {.., +160 which entry it has in the table of the physics: .., +32 its bodies, +36 how many}
        const uint32_t vehicle = Load32(data + kStandsOn);
        const uint32_t vehicleData = vehicle != kNone ? Call(ctx, base, object_try_and_get_and_verify_type, vehicle, kNone) : 0;
        if (const uint32_t entry = vehicleData != 0 ? Load32(vehicleData + 160) : kNone; entry != kNone)
        {
            const uint32_t body = Load32(data + kStandsOnBody), physics = Load32(Load32(kPhysicsBodies) + 68) + (entry & 0xFFFF) * kPhysicsSize;
            if (int32_t(body) >= 0 && int32_t(body) < int32_t(Load32(physics + 36)))
            {
                Call(ctx, base, object_get_origin, object, place);
                Call(ctx, base, body_get_speed_at_point, physics, body, groundSpeed, place);
                Store32(vehicleAt, vehicle);
                Store32(bodyAt, body);
            }
        }
    }

    // Its own speed
    uint32_t result = Call(ctx, base, object_get_velocities, object, speed, 0u);
    const Vector ground = ReadVector(groundSpeed);
    if (Load8(data + kMovesHow) == kOnGround)
    {
        result = Call(ctx, base, unit_state_ask_at_28, object);
        if (!True(result))
        {
            // It stands: replace the part of the speed that goes into the ground, or away from it, with what the ground itself does
            const Vector out = ReadVector(data + kGroundOut), own = ReadVector(speed);
            const auto Along = [&](const Vector& v) { return Single(v.z * out.z + Single(v.x * out.x + Single(v.y * out.y))); };
            const double ownPart = Along(own), groundPart = Along(ground);
            const auto Replace = [&](double value, double direction) {
                return Single(Single(value - Single(direction * ownPart)) + Single(direction * groundPart));
            };
            WriteVector(speed, { Replace(own.x, out.x), Replace(own.y, out.y), Replace(own.z, out.z) });
        }
    }
    // As seen from the ground
    if (True(isRelative))
    {
        const Vector now = ReadVector(speed);
        WriteVector(speed, { Single(now.x - ground.x), Single(now.y - ground.y), Single(now.z - ground.z) });
    }
    return result;
})

// Tells whether a figure fits into a place: nothing may be in the shape of its body.
//   In:  r3 tag: the kind of figure
//        r4 position: the place
//   Out: r3 = 1 or 0
// (name unconfirmed)
H3_REPLACE_INT(8227AEA0, spawn_place_has_room, {
    constexpr uint32_t kAboveGround = 0x8203385C, kWallFilter = 0x82F03BAC;
    const uint32_t tag = ctx.r3.u32, position = ctx.r4.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 128);
    if (tag == kNone)
        return 0;
    // In the campaign the places are always good
    if (Load32(TlsSlot(ctx, kGame) + 16) == 1)
        return 1;
    Call(ctx, base, cluster_reference_from_point, frame.Address(0), position);
    // Which shape does the body have? It stands or it crouches
    const uint32_t unit = TagData(tag);
    uint32_t shape = 0;
    if (Load32(unit + 952) == 0)
    {
        const uint32_t shapes = Load32(unit + 968);
        shape = (Load32(unit + 908) & 1) != 0 ? shapes + 32 : shapes + 64;
    }
    else
        shape = Load32(unit + 956) + 32;
    // Where the shape stands: a matrix without a turn, at the place, but 0.2 higher, so that it doesn't touch the ground
    Store32(frame.Address(80), Load32(position + 8));
    Store32(frame.Address(72), Load32(position));
    Store32(frame.Address(76), Load32(position + 4));
    const double zero = Real(kZero);
    const double one = Real(kOne);
    StoreFloat(frame.Address(40), zero);
    StoreFloat(frame.Address(44), zero);
    StoreFloat(frame.Address(48), zero);
    StoreFloat(frame.Address(56), zero);
    StoreFloat(frame.Address(60), zero);
    StoreFloat(frame.Address(64), zero);
    StoreFloat(frame.Address(32), one);
    StoreFloat(frame.Address(36), one);
    StoreFloat(frame.Address(52), one);
    StoreFloat(frame.Address(68), one);
    StoreFloat(frame.Address(80), Single(Real(frame.Address(80)) + Real(kAboveGround)));
    // Does it touch anything?
    const uint32_t isFilled = Call(ctx, base, physics_shape_touches_anything, shape, kNone, frame.Address(32), 11u);
    if (True(isFilled))
        return 0;
    // And is the middle of the body outside of all walls?
    const double half = Real(kHalf);
    Store32(frame.Address(16), Load32(position + 8));
    const double middleZ = Real(frame.Address(16));
    const uint64_t filter = Load64(kWallFilter);
    Store32(frame.Address(8), Load32(position));
    Store32(frame.Address(12), Load32(position + 4));
    StoreFloat(frame.Address(16), Single(Real(unit + 912) * half + middleZ));
    const uint32_t isBlocked = Call(ctx, base, place_is_blocked, h3::native::Whole{filter}, frame.Address(8), kNone, kNone, 0u);
    return True(isBlocked) ? 0u : 1u;
})

// Gives a player who comes to life the weapons and grenades that the rules or the map name.
//   In:  r3 unit: their body
//   Out: r3 = what the last function leaves
// (name unconfirmed)
H3_REPLACE_INT(8227B2B8, player_give_start_weapons, {
    const uint32_t unit = ctx.r3.u32;
    constexpr uint32_t kGrenadeKinds = 4, kGrenades = 652, kGrenadeInHand = 650;  // in the character's data
    constexpr uint32_t kWishes = 730;                                             // of the player: (2 bytes) which weapons they want, or 255
    GuestFrame frame(ctx, base, 496);
    Store32(frame.Address(4), 0);
    Store32(frame.Address(0), 0);

    // How many grenades do the rules give? They only know the first two kinds
    uint32_t byRules[kGrenadeKinds] = {};
    const uint32_t unitData = Data(ctx, unit);
    if (const uint32_t shared = SharedMultiplayerSettings(); shared != 0)
    {
        byRules[0] = uint8_t(Load32(shared + 268));
        byRules[1] = uint8_t(Load32(shared + 272));
    }

    // With which two weapons do they begin? A wish that can't be granted becomes a random one
    const uint32_t biped = Call(ctx, base, object_try_and_get_and_verify_type, unit, 4099u);
    const uint32_t player = TlsElement(ctx, kPlayers, biped != 0 ? Load32(biped + 380) : kNone, kPlayerSize);
    for (uint32_t i = 0; i < 2; ++i)
    {
        const uint32_t wish = player + kWishes + i;
        uint32_t weapon = Call(ctx, base, multiplayer_vehicle_for_place, uint32_t(Byte(wish)), i);
        if (Load8(wish) != 255 && weapon == kNone)
            weapon = Call(ctx, base, multiplayer_vehicle_for_place, kNone, i);
        Store32(frame.Address(8 + i * 4), weapon);
    }
    // Make each weapon, and give it to them if they don't have the same already
    for (uint32_t i = 0; i < 2; ++i)
    {
        const uint32_t tag = Load32(frame.Address(8 + i * 4)), description = frame.Address(16);
        if (tag == kNone)
            continue;
        Store16(description + 340, 0);
        Store8(description + 347, 0);
        Call(ctx, base, object_description_begin, description, tag, kNone, 0u);
        Store32(description + 12, 0);
        const uint32_t weapon = Call(ctx, base, object_new, description);
        if (weapon == kNone)
            continue;
        if (True(Call(ctx, base, unit_has_weapon, unit, Load32(Data(ctx, weapon)))))
            Call(ctx, base, object_delete, weapon);
        else
            Call(ctx, base, unit_give_weapon, unit, weapon, 1u);
    }

    // What the level says about grenades counts, too {.., +584 how many settings for new players, +588 the first one: +80 (4 bytes) the grenades}
    uint32_t byLevel[kGrenadeKinds] = {};
    if (const uint32_t scenario = Load32(kScenario); int32_t(Load32(scenario + 584)) > 0)
        if (const uint32_t settings = Load32(scenario + 588); settings != 0 && Load16(player + 728) != 2)
            for (uint32_t i = 0; i < kGrenadeKinds; ++i)
                byLevel[i] = Load8(settings + 80 + i);
    // They get the smaller number of both
    for (uint32_t i = 0; i < kGrenadeKinds; ++i)
        Store8(unitData + kGrenades + i, byLevel[i] <= byRules[i] ? byLevel[i] : byRules[i]);
    // The first kind that they have is the one in the hand, and shall stay there
    for (uint32_t i = 0; i < kGrenadeKinds; ++i)
        if (Byte(unitData + kGrenades + i) > 0)
        {
            Store8(unitData + kGrenadeInHand, i);
            Store8(unitData + kGrenadeInHand + 1, i);
            break;
        }
    return Call(ctx, base, object_changed, unit, 0x4000000u);
})

// Counts the time until a player may come back to life, and sounds the last three seconds.
//   In:  r3 the player
//   Out: r3 = 1 if they may
// (name unconfirmed)
H3_REPLACE_INT(8227B5A8, player_wait_for_life, {
    const uint32_t player = ctx.r3.u32;
    GuestFrame frame(ctx, base, 128);
    if (EngineOfMatch(ctx) == 0)
        return 1;
    // Only while a round runs
    const uint32_t isInRound = Call(ctx, base, player_is_in_round, player);
    if (!True(isInRound))
        return 0;
    const uint32_t isRunningNow = Call(ctx, base, engine_round_counts);
    if (!True(isRunningNow))
        return 0;
    const uint32_t entry = TlsElement(ctx, kPlayers, player, 880);
    const uint32_t wait = Load32(entry + 632);
    if (int32_t(wait) > 0)
    {
        // Three, two and one second before they come back they hear a sound
        const uint32_t rate = SignedShort(TlsSlot(ctx, kGameTime) + 4);
        if (wait == (rate * 3) || wait == (rate << 1) || wait == rate)
        {
            match_news::Send(ctx, base, frame.Address(48),
                { .kind = match_news::kAnyGame, .which = match_news::any::kComesBackSoon, .listener = player, .player = player });
        }
        else if (wait == 1)
        {
            // And another one when they do
            match_news::Send(ctx, base, frame.Address(0),
                { .kind = match_news::kAnyGame, .which = match_news::any::kComesBack, .listener = player, .player = player });
        }
        // One tick less to wait
        Call(ctx, base, player_set_wait, player, Load32(entry + 632) - 1);
    }
    return int32_t(Load32(entry + 632)) > 0 ? 0 : 1;
})

// Compares two places by their weights, for sorting.
//   In:  r3 first: the number of the one
//        r4 second: the number of the other
//        r5 the weights
//   Out: r3 = 1 if the first isn't less
// (name unconfirmed)
H3_REPLACE_INT(8227B948, spawn_weight_is_less, {
    const uint32_t first = ctx.r3.u32, second = ctx.r4.u32, weights = ctx.r5.u32;
    return !(Real((first << 2) + weights) < Real((second << 2) + weights)) ? 0 : 1;
})

// Gives the place where a character would stand who comes back at this point. For characters whose own place is in their middle it is a bit
// in front of the point, by the width of their body.
//   In:  r3 the point
//        r4 tag: the kind of character
//        r5 out: gets the place
//   Out: r3 = what the last function leaves
// (name unconfirmed)
H3_REPLACE_INT(8227B970, spawn_point_get_place, {
    const uint32_t point = ctx.r3.u32, tag = ctx.r4.u32, out = ctx.r5.u32;
    constexpr uint32_t kIsInMiddle = 1 << 0;  // bit of the kind of character ("centered at origin")
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 64);
    // The kind of character {.., +908 bits, .., +920 how wide the body is}
    const uint32_t character = TagData(tag);
    // The place of the point, and in which direction it looks
    const uint32_t forwardAt = frame.Address(0), left = Call(ctx, base, object_get_spawn_place, point, out, frame.Address(16), forwardAt);
    if ((Load32(character + 908) & kIsInMiddle) == 0)
        return left;
    const Vector place = ReadVector(out), forward = ReadVector(forwardAt);
    const double width = Real(character + 920);
    WriteVector(out, { Single(forward.x * width + place.x), Single(forward.y * width + place.y), Single(forward.z * width + place.z) });
    return left;
})

// Collects everything that makes a place good or bad for a player to come back to life: friends, enemies, deaths, weapons, vehicles,
// shots, and what the kind of game says.
//   In:  r3 the player
//        r4 list: gets up to 222 things
//   Out: r3 = what the last function leaves
// (name unconfirmed)
H3_REPLACE_INT(8227BB78, spawn_influences_collect, {
    const uint32_t player = ctx.r3.u32, list = ctx.r4.u32;
    GuestFrame frame(ctx, base, 48);
    // The list: {(2 bytes) for which player, +2 (2 bytes) how many influences, +4 the influences, 72 bytes each}
    Store16(list, player);
    Store16(list + 2, 0);
    Call(ctx, base, spawn_collect_areas, player, list);
    // What the kind of match (1 to 10) names, such as the hill or the ball
    if (EngineOfMatch(ctx) != 0)
        Call(ctx, base, spawn_collect_from_engine, player, list);
    Call(ctx, base, spawn_collect_enemies, player, 0u, list);
    Call(ctx, base, spawn_collect_enemies_near, player, 0u, list);
    // Then all characters and things that are dangerous or helpful
    const uint32_t playerState = TlsElement(ctx, kPlayers, player, 880);
    Call(ctx, base, spawn_collect_allies, player, playerState, list);
    Call(ctx, base, spawn_collect_dead_teammates, player, 0u, list);
    Call(ctx, base, spawn_collect_enemy_weapons, player, 0u, list);
    Call(ctx, base, spawn_collect_vehicles, playerState, list);
    Call(ctx, base, spawn_collect_projectiles, playerState, list);
    return Call(ctx, base, spawn_collect_equipment, playerState, list);
})

// Notes where a player has died, so that nobody comes back to life there soon. The last 64 deaths are kept.
//   In:  r3 the player
//   Out: r3 = what the last function leaves
// (name unconfirmed)
H3_REPLACE_INT(8227BC80, spawn_note_death, {
    const uint32_t player = ctx.r3.u32;
    // in the state of the match: {who, +4 in which tick, +8 where}, the newest first
    constexpr uint32_t kDeaths = 64, kDeathsAt = 63912, kDeathSize = 20;
    GuestFrame frame(ctx, base, 96);
    // Only in a match that is loaded
    const uint32_t game = TlsSlot(ctx, kGame);
    if (game == 0 || (Load8(game) == 0 && Load8(game + 1) == 0) || Load32(game + 16) != kMatch || int16_t(player) < 0 || int16_t(player) >= 16)
        return player;
    const uint32_t entry = Call(ctx, base, datum_try_and_get, TlsSlot(ctx, kPlayers), player);
    if (entry == 0)
        return 0;
    // Where is the dead one's body?
    const uint32_t unit = Load32(entry + kPlayerUnit), matrix = frame.Address(0);
    if (unit == kNone)
        return unit;
    Call(ctx, base, object_get_world_matrix, unit, matrix);
    // All older deaths go one place back, and the last one is lost
    const uint32_t deaths = TlsSlot(ctx, tls::kGameEngineGlobals) + kDeathsAt;
    const uint32_t left = Call(ctx, base, memory_move, deaths + kDeathSize, deaths, (kDeaths - 1) * kDeathSize);
    Store32(deaths, player);
    Store32(deaths + 4, Load32(TlsSlot(ctx, kGameTime) + 12));
    Copy(deaths + 8, matrix + 40, 12);
    return left;
})

// Adds up how good a place is for a player to come back to life: everything around it makes the number larger or smaller.
//   In:  r3 position: the place
//        r4 isFree, r5 isFree2: if both are 1, the sum has no limits
//        r8 list: the influences (see spawn_influences_collect)
//        f1 height, f2 radius: the sum begins with these two numbers together (it isn't sure that they are a height and a radius)
//   Out: f1 = the number
// (name unconfirmed)
H3_REPLACE_DOUBLE(8227BFA8, spawn_place_get_weight, {
    const uint32_t position = ctx.r3.u32, isFree = ctx.r4.u32, isFree2 = ctx.r5.u32, list = ctx.r8.u32;
    const double height = ctx.f1.f64, radius = ctx.f2.f64;
    constexpr uint32_t kSmallest = 0x82022024;  // the smallest number there is: -3.4 * 10^38
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 96);
    const uint32_t shareAt = frame.Address(0);
    const double zero = Real(kZero);
    // Begin with the two numbers from outside
    double sum = Single(height + radius);
    for (uint32_t i = 0; int32_t(i) < Short(list + 2); ++i)
    {
        // Is this influence near enough to count, and how much of it?
        const uint32_t influence = list + 4 + i * kInfluenceSize;
        if (!True(Call(ctx, base, spawn_influence_get_share, position, influence, shareAt)))
            continue;
        const double weight = Real(influence + kInfluenceWeight), changed = Single(weight * Real(shareAt) + sum);
        if (True(isFree) && True(isFree2))
        {
            sum = changed;
            continue;
        }
        // Areas and two goals can't push the sum further than their own weight, up or down
        const uint32_t kind = Load8(influence + 1);
        const bool hasLimits = kind == kArea || kind == kTerritory1 || kind == kTerritory2;
        const double least = !hasLimits ? Real(kSmallest) : weight > zero ? -weight : weight;
        const double most = hasLimits ? weight : Real(kLargest);
        const double limited = changed > least ? changed : least;
        sum = limited < most ? limited : most;
    }
    return sum;
})

// Makes a thing for the list from an area of the map ("respawn zone"): its team, weight and shape.
//   In:  r3 the object
//        r4 out: gets the thing
//   Out: r3 = 1 if it has a shape
// (name unconfirmed)
H3_REPLACE_INT(8227C5C8, spawn_influence_from_area, {
    const uint32_t object = ctx.r3.u32, out = ctx.r4.u32;
    constexpr uint32_t kGetKind = 0, kCaptureTheFlag = 1;                                       // the first function of a match, and one answer
    constexpr uint32_t kWithFlagAway = 44, kWithFlagHome = 48;                                  // additional weights of an area
    constexpr uint32_t kIsBall = 1, kIsCylinder = 2, kIsBox = 3;                                // the area's shape
    constexpr uint32_t kRadius = 8, kLength = 12, kAbove = 16, kBelow = 20, kPlace = 24;  // in the description of a body
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 176);
    const uint32_t data = Call(ctx, base, object_try_and_get_and_verify_type, object, kNone);
    if (data == 0)
        return 0;
    // {.., +3 (byte) its shape, .., +10 (2 bytes) for which role, .., +36 the weight, ..}
    const uint32_t where = SignedShort(data + 340), area = data + where;
    if (where == kNone || area == 0)
        return 0;
    Store16(out + 2, Load16(area + 10));
    StoreFloat(out + kInfluenceWeight, Real(area + 36));

    // When a flag must be captured, the area has one more weight for each: while the flag of its owners is at home, and while it is away
    if (CallMethod(ctx, base, EngineOfMatch(ctx), kGetKind, kNone) == kCaptureTheFlag)
    {
        // In the state of the match: +16 which team plays each role (2 bytes)
        const auto TeamOfRole = [&](uint32_t role) { return SignedShort(TlsSlot(ctx, tls::kGameEngineGlobals) + 16 + role * 2); };
        const auto AddWeight = [&](uint32_t at) { StoreFloat(out + kInfluenceWeight, Single(Real(area + at) + Real(out + kInfluenceWeight))); };
        const uint32_t owner = TeamOfRole(Load16(area + 10));
        const bool isMatch = EngineOfMatch(ctx) != 0;
        bool isHome = false;
        if (isMatch)
        {
            const uint32_t role = Call(ctx, base, team_get_role, owner), flag = TeamOfRole(role);
            // Bit 0 of the flag's state: it is away
            if (role <= 8 && Call(ctx, base, engine_record_find, flag) != 0)
                isHome = (Load8(TlsSlot(ctx, tls::kGameEngineGlobals) + 63540 + flag) & 1) == 0;
        }
        if (isHome)
            AddWeight(kWithFlagHome);
        else if (isMatch && True(Call(ctx, base, flag_get_by_place_in_list, Call(ctx, base, team_get_role, owner), frame.Address(0))))
            AddWeight(kWithFlagAway);
    }

    const uint32_t body = frame.Address(16), shape = Load8(area + 3);
    Call(ctx, base, unit_describe_body, object, body);
    if (shape == kIsBall)
    {
        StoreFloat(out + 4, Real(body + kRadius));
        Store8(out, kBall);
        return 1;
    }
    if (shape != kIsCylinder && shape != kIsBox)
        return 0;
    // How wide it is: a cylinder has the same radius twice (it counts as much at the edge as in the middle), a box has two sides
    Store8(out, shape == kIsCylinder ? kCylinder : kBox);
    Call(ctx, base, memory_copy, out + 16, body + kPlace, 52u);
    StoreFloat(out + 4, Real(body + kRadius));
    StoreFloat(out + 8, Real(body + (shape == kIsCylinder ? kRadius : kLength)));
    // And how high, below and above the middle
    StoreFloat(out + 12, Single(std::fabs(Real(body + kBelow)) + Real(body + kAbove)));
    return 1;
})

// Makes an influence from the settings of the level or of the game: a standing cylinder around the place that is there already.
//   In:  r3 settings: {how wide it counts fully, +4 how wide it counts at all, +8 how far up, +12 how far down, +16 the weight}
//        r5 out: gets the influence
//   Out: r3 = 1
// (name unconfirmed)
H3_REPLACE_INT(8227C840, spawn_influence_from_settings, {
    constexpr uint32_t kTiny = 0x8202490C, kNoTurnX = 0x8203AACC, kNoTurnY = 0x8203AAD0, kNoTurnZ = 0x8203AAD4, kNoTurnLeftX = 0x8203AAD8,
        kNoTurnLeftY = 0x8203AADC, kNoTurnLeftZ = 0x8203AAE0, kNoTurnUpX = 0x8203AAE4, kNoTurnUpY = 0x8203AAE8, kNoTurnUpZ = 0x8203AAEC;
    const uint32_t settings = ctx.r3.u32, out = ctx.r5.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 48);
    const double below = Real(settings + 12);
    const double above = Real(settings + 8);
    const double half = Real(kHalf);
    // How far down may be written with or without a minus
    const double belowSize = std::fabs(below);
    const double height = Single(belowSize + above);
    const double halfHeight = height * half;
    // The place shall be the middle of the cylinder, so it moves if it reaches further up than down
    const double shift = Single(halfHeight - above);
    const double shiftDown = -shift;
    if (std::fabs(shiftDown) > Real(kTiny))
    {
        const double zero = Real(kZero);
        StoreFloat(frame.Address(0), zero);
        StoreFloat(frame.Address(4), zero);
        StoreFloat(frame.Address(8), shiftDown);
        Call(ctx, base, matrix4x3_transform_point, out + 16, frame.Address(0), out + 56);
    }
    // It stands upright: the usual directions, no turn
    Store32(out + 20, Load32(kNoTurnX));
    Store32(out + 24, Load32(kNoTurnY));
    Store32(out + 28, Load32(kNoTurnZ));
    Store32(out + 32, Load32(kNoTurnLeftX));
    Store32(out + 36, Load32(kNoTurnLeftY));
    Store32(out + 40, Load32(kNoTurnLeftZ));
    Store32(out + 44, Load32(kNoTurnUpX));
    Store32(out + 48, Load32(kNoTurnUpY));
    const uint32_t last = Load32(kNoTurnUpZ);
    // The shape 0 is a cylinder: {.., +4 and +8 the two radii, +12 the height, .., +68 the weight}
    Store8(out, 0);
    Store32(out + 52, last);
    StoreFloat(out + 4, Real(settings));
    StoreFloat(out + 8, Real(settings + 4));
    StoreFloat(out + 12, height);
    StoreFloat(out + 68, Real(settings + 16));
    return 1;
})

// Makes an influence from a weapon that somebody holds in the hands: a cone in the direction where they aim. Nobody wants to come back to
// life in front of a sniper.
//   In:  r3 object: the weapon
//        r4 out: gets the influence
//   Out: r3 = 1 if it counts
// (name unconfirmed)
H3_REPLACE_INT(8227C958, spawn_influence_from_weapon, {
    const uint32_t object = ctx.r3.u32, out = ctx.r4.u32;
    constexpr uint32_t kCharacterType = 0, kWeaponType = 2;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 80);
    // The settings of this weapon; without any it has no influence
    const uint32_t settings = Call(ctx, base, multiplayer_get_weapon_spawn_influence, object);
    if (settings == 0)
        return 0;
    // Who holds it?
    uint32_t holder = kNone;
    if (Load8(ObjectEntry(ctx, object) + 3) == kWeaponType)
    {
        // {.., +353 (byte) 1 while somebody has it, .., +364 who}
        const uint32_t data = Data(ctx, object);
        if (Load8(data + 353) != 0)
            holder = Load32(data + 364);
    }
    else
        // No weapon: go up from what it hangs on to the next one, until there is a character
        for (holder = object; holder != kNone && Load8(ObjectEntry(ctx, holder) + 3) != kCharacterType;)
            holder = Load32(Data(ctx, holder) + 16);
    // Only the weapon in the hands counts, not the one on the back
    if (holder == kNone || WeaponInUse(Data(ctx, holder)) != object)
        return 0;

    // The cone begins at the muzzle, if that is known, and points where the character aims
    const uint32_t holderData = Data(ctx, holder), aim = frame.Address(0), muzzle = frame.Address(16), place = out + kInfluencePlace;
    Copy(aim, holderData + 424, 12);
    const bool hasMuzzle = True(Call(ctx, base, weapon_slot_muzzle_get, object, 0u, muzzle));
    const Vector from = ReadVector(hasMuzzle ? muzzle : place);
    const uint32_t side = Call(ctx, base, vector3d_perpendicular, aim, frame.Address(32));
    Call(ctx, base, matrix4x3_from_forward_and_up, out + 16, aim, side);
    WriteVector(place, from);
    // Its measures, and how much it counts. Settings: {.., +16 how far it counts fully, +20 how far it counts at all, +24 how wide the cone is, +28
    // the
    // weight}
    Store8(out, kCone);
    StoreFloat(out + 4, Real(settings + 16));
    StoreFloat(out + 8, Real(settings + 20));
    StoreFloat(out + 12, Real(settings + 24));
    StoreFloat(out + kInfluenceWeight, Real(settings + 28));
    return 1;
})

// Makes an influence from a vehicle that drives: long in the direction where it goes, so that nobody comes back to life right in front of it.
//   In:  r3 object: the vehicle
//        r4 out: gets the influence
//   Out: r3 = 1 if it counts
// (name unconfirmed)
H3_REPLACE_INT(8227CAF8, spawn_influence_from_vehicle, {
    const uint32_t object = ctx.r3.u32, out = ctx.r4.u32;
    constexpr uint32_t kLiesStill = 1 << 9, kSlowest = 0x82022838, kTiny = 0x820334A8;  // 0.05, 0.01
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 96);
    if ((Load32(Data(ctx, object) + 172) & kLiesStill) != 0)
        return 0;
    // Its settings {.., +20 how many seconds ahead, +24 the speed from which on it counts, +28 the weight}, its speed, and how wide it is
    const uint32_t radiusAt = frame.Address(0), speedAt = frame.Address(8), settings = Call(ctx, base, vehicle_get_spawn_influence, object, speedAt,
        radiusAt);
    if (settings == 0)
        return 0;
    const double radius = Real(radiusAt);
    if (!(radius > Real(kZero)))
        return 0;
    // It has to be fast enough
    const double least = Real(settings + 24) > Real(kSlowest) ? Real(settings + 24) : Real(kSlowest);
    const Vector way = ReadVector(speedAt);
    const double square = Single(way.x * way.x + Single(way.z * way.z + Single(way.y * way.y)));
    if (square < Single(least * least))
        return 0;
    // How far will it drive in that time?
    const double tiny = Real(kTiny), speed = Single(std::sqrt(square)), distance = Single(Real(settings + 20) * speed);
    const double length = distance < tiny ? tiny : distance;
    if (speed > tiny)
        PutAhead(ctx, base, out, speedAt, frame.Address(24), length);
    // Its measures, and how much it counts
    Store8(out, kRod);
    StoreFloat(out + 4, radius);
    StoreFloat(out + 8, length);
    StoreFloat(out + kInfluenceWeight, Real(settings + 28));
    return 1;
})

// Makes a thing for the list from a shot, if it isn't too fast.
//   In:  r3 the object
//        r4 out: gets the thing
//   Out: r3 = 1 if it counts
// (name unconfirmed)
H3_REPLACE_INT(8227CC68, spawn_influence_from_projectile, {
    const uint32_t object = ctx.r3.u32, out = ctx.r4.u32;
    constexpr uint32_t kTooFast = 0x82000994, kTiny = 0x820334A8;  // 10,000 (100 per second, as a square), 0.01
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 64);
    // The settings of this kind of shot {.., +16 how many seconds ahead, +20 how wide, +24 the weight}, and its speed
    const uint32_t speedAt = frame.Address(0), settings = Call(ctx, base, projectile_get_spawn_settings, object, speedAt);
    if (settings == 0)
        return 0;
    // Only while it moves slowly enough
    const Vector way = ReadVector(speedAt);
    const double square = Single(way.x * way.x + Single(way.z * way.z + Single(way.y * way.y)));
    if (square > Real(kTooFast))
        return 0;
    // How far will it fly in that time?
    const double tiny = Real(kTiny), speed = Single(std::sqrt(square)), distance = Single(Real(settings + 16) * speed);
    const double length = distance < tiny ? tiny : distance;
    if (speed > tiny)
        PutAhead(ctx, base, out, speedAt, frame.Address(16), length);
    // Its measures, and how much it counts
    Store8(out, kRod);
    StoreFloat(out + 4, Real(settings + 20));
    StoreFloat(out + 8, length);
    StoreFloat(out + kInfluenceWeight, Real(settings + 24));
    return 1;
})

// Makes a thing for the list from a piece of equipment, such as a mine: a ball, a cylinder or a box.
//   In:  r3 the object
//        r4 out: gets the thing
//   Out: r3 = 1 if it counts
// (name unconfirmed)
H3_REPLACE_INT(8227CD78, spawn_influence_from_equipment, {
    const uint32_t object = ctx.r3.u32, out = ctx.r4.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 32);
    const uint32_t settings = Call(ctx, base, multiplayer_get_equipment_spawn_influence, object);
    if (settings == 0)
        return 0;
    const uint32_t data = Call(ctx, base, object_try_and_get_and_verify_type, object, kNone);
    if (data == 0)
        return 0;
    const uint32_t offset = SignedShort(data + 340);
    // Without data for multiplayer matches it has no shape
    if (offset == kNone)
        return 0;
    const uint32_t multiplayerData = offset + data;
    if (multiplayerData == 0)
        return 0;
    // The shape is kept there, too: 1 a ball, 2 a cylinder, 3 a box. +16 of the settings is the weight
    const uint32_t shape = Load8(multiplayerData + 3);
    if (Signed8(shape) != 1)
    {
        if (Signed8(shape) != 2)
        {
            // No shape: it doesn't count
            if (Signed8(shape) != 3)
                return 0;
            // The box: {.., +4 width, +8 length, +12 height: from below the middle to above it}
            Store8(out, Signed8(shape));
            StoreFloat(out + 4, Real(multiplayerData + 20));
            StoreFloat(out + 8, Real(multiplayerData + 24));
            StoreFloat(out + 12, Single(std::fabs(Real(multiplayerData + 32)) + Real(multiplayerData + 28)));
            StoreFloat(out + 68, Real(settings + 16));
            return 1;
        }
        // The cylinder, which counts fully up to its edge
        Store8(out, 0);
        StoreFloat(out + 8, Real(multiplayerData + 20));
        StoreFloat(out + 4, Real(multiplayerData + 20));
        StoreFloat(out + 12, Single(std::fabs(Real(multiplayerData + 32)) + Real(multiplayerData + 28)));
        StoreFloat(out + 68, Real(settings + 16));
        return 1;
    }
    // The ball
    Store8(out, 4);
    StoreFloat(out + 4, Real(multiplayerData + 20));
    StoreFloat(out + 68, Real(settings + 16));
    return 1;
})

// Adds all living enemies to the list, as "enemy forbid": right beside an enemy nobody shall come back to life.
//   In:  r3 the player
//        r5 the list
//   Out: r3 = a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(8227CEA8, spawn_collect_enemies, {
    const uint32_t player = ctx.r3.u32, list = ctx.r5.u32;
    GuestFrame frame(ctx, base, 128);
    const uint32_t walk = frame.Address(0), influence = frame.Address(16);
    // Go through all players {their entry, +4 the search}
    BeginTableSearch(walk + 4, TlsSlot(ctx, kPlayers));
    while (True(Call(ctx, base, players_iterator_next_active, walk)))
    {
        const uint32_t other = Load32(walk);
        if (Load32(other + kPlayerUnit) == kNone || !True(Call(ctx, base, players_are_enemies, player, Load32(walk + 8))))
            continue;
        // (Kind 0: right beside an enemy)
        if (True(Call(ctx, base, spawn_influence_make, 0u, Load32(other + kPlayerUnit), influence, 0u)) && !AddInfluence(ctx, base, list, influence))
            break;
    }
    return ctx.r3.u32;
})

// Adds all living enemies to the list once more, as "enemy bias": in a wider circle around an enemy the places are worse, but not forbidden.
//   In:  r3 the player
//        r5 the list
//   Out: r3 = a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(8227CF90, spawn_collect_enemies_near, {
    const uint32_t player = ctx.r3.u32, list = ctx.r5.u32;
    GuestFrame frame(ctx, base, 224);
    const uint32_t walk = frame.Address(0), influence = frame.Address(16);
    // Go through all players {their entry, +4 the search}
    BeginTableSearch(walk + 4, TlsSlot(ctx, kPlayers));
    while (True(Call(ctx, base, players_iterator_next_active, walk)))
    {
        const uint32_t other = Load32(walk);
        if (Load32(other + kPlayerUnit) == kNone || !True(Call(ctx, base, players_are_enemies, player, Load32(walk + 8))))
            continue;
        BeginInfluence(ctx, base, influence, kEnemyNear, Load32(other + kPlayerUnit));
        // The level's own settings (+656), or those that all levels share
        const uint32_t scenario = Load32(kScenario);
        uint32_t settings = 0;
        if (scenario != 0 && int32_t(Load32(scenario + 656)) > 0)
            settings = Load32(scenario + 660);
        else if (const uint32_t shared = Call(ctx, base, multiplayer_globals_get_constants); shared != 0)
            settings = shared + 20;
        if (settings != 0 && True(Call(ctx, base, spawn_influence_from_settings, settings, 0u, influence)) && !AddInfluence(ctx, base, list,
            influence))
            break;
    }
    return ctx.r3.u32;
})

// Adds all living friends to the list, as "ally bias": places near them are better. The one friend whom the player has chosen while waiting
// counts in another way ("selected ally").
//   In:  r3 the player
//        r4 entry: their entry in the list of players
//        r5 the list
//   Out: r3 = a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(8227D110, spawn_collect_allies, {
    const uint32_t player = ctx.r3.u32, entry = ctx.r4.u32, list = ctx.r5.u32;
    constexpr uint32_t kFriend = 2, kChosenFriend = 3;  // what the influence is
    constexpr uint32_t kChosen = 760;                     // in the player's entry: the chosen friend
    GuestFrame frame(ctx, base, 144);
    const uint32_t walk = frame.Address(0), influence = frame.Address(16);
    // Go through all players {their entry, +4 the search}
    BeginTableSearch(walk + 4, TlsSlot(ctx, kPlayers));
    while (True(Call(ctx, base, players_iterator_next_active, walk)))
    {
        const uint32_t other = Load32(walk + 8), otherEntry = Load32(walk);
        if (other == player || Load32(otherEntry + kPlayerUnit) == kNone || True(Call(ctx, base, players_are_enemies, player, other)))
            continue;
        const uint32_t kind = other == Load32(entry + kChosen) ? kChosenFriend : kFriend;
        if (True(Call(ctx, base, spawn_influence_make, kind, Load32(otherEntry + kPlayerUnit), influence, 0u)) && !AddInfluence(ctx, base, list,
            influence))
            break;
    }
    return ctx.r3.u32;
})

// Adds the places where friends have died lately to the list ("dead teammate"): there it is dangerous.
//   In:  r3 the player
//        r5 the list
//   Out: r3 = a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(8227D218, spawn_collect_dead_teammates, {
    const uint32_t player = ctx.r3.u32, list = ctx.r5.u32;
    constexpr uint32_t kUsualSeconds = 0x82022BBC;                           // 15.0
    // in the state of the match: {who, +4 in which tick, +8 where}, the newest first
    constexpr uint32_t kDeaths = 64, kDeathsAt = 63912, kDeathSize = 20;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 192);
    const uint32_t influence = frame.Address(16);
    BeginInfluence(ctx, base, influence, kDeadFriend, kNone);
    // The settings for it: the level's own ones (+692), or those that all levels share {.., +80 the influence, +100 for how many seconds a death
    // counts}
    const uint32_t scenario = Load32(kScenario), shared = Call(ctx, base, multiplayer_globals_get_constants);
    const bool hasOwn = scenario != 0 && int32_t(Load32(scenario + 692)) > 0;
    const double seconds = Real(shared == 0 ? kUsualSeconds : shared + 100);
    const uint32_t settings = hasOwn ? Load32(scenario + 696) : shared != 0 ? shared + 80 : 0;
    if (settings == 0 || !True(Call(ctx, base, spawn_influence_from_settings, settings, 0u, influence)))
        return ctx.r3.u32;

    // Go through the deaths that are remembered
    const auto Seconds = [&](uint32_t ticks) { return Single(ToReal(ticks) * Real(TlsSlot(ctx, kGameTime) + 8)); };
    const double oldest = Single(Seconds(Load32(TlsSlot(ctx, kGameTime) + 12)) - seconds);
    for (uint32_t i = 0; i < kDeaths; ++i)
    {
        const uint32_t death = TlsSlot(ctx, tls::kGameEngineGlobals) + kDeathsAt + i * kDeathSize, victim = Load32(death);
        if (victim == kNone)
            break;
        // This one is too long ago, so forget it; those behind it are older still
        if (Seconds(Load32(death + 4)) < oldest)
        {
            Store32(death, kNone);
            break;
        }
        // Only the deaths of friends say that a place is dangerous
        if (Call(ctx, base, datum_try_and_get, TlsSlot(ctx, kPlayers), victim) == 0 || True(Call(ctx, base, players_are_enemies, player, victim)))
            continue;
        // The influence is the same for all, only the place is another one
        Copy(influence + kInfluencePlace, death + 8, 12);
        if (!AddInfluence(ctx, base, list, influence))
            break;
    }
    return ctx.r3.u32;
})

// Adds up to 16 areas of the map that belong to the role of the player's team or to everybody.
//   In:  r3 the player
//        r4 the list
//   Out: r3 = a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(8227D458, spawn_collect_areas, {
    const uint32_t player = ctx.r3.u32, list = ctx.r4.u32;
    constexpr uint32_t kSceneryType = 1 << 6, kAreaThings = 8, kMost = 16;  // what is looked for
    constexpr uint32_t kHasMatchData = 340;                                 // in an object: where its data for matches begin, 0xFFFF without
    constexpr uint32_t kGetTeam = 176, kEverybody = 8;                      // the match's function that tells the team of a player
    GuestFrame frame(ctx, base, 176);
    const uint32_t search = frame.Address(0), influence = frame.Address(32);
    BeginObjectSearch(search, kSceneryType);
    Store32(search + 12, kAreaThings);
    uint32_t count = 0;
    while (True(Call(ctx, base, multiplayer_object_iterator_next, search)) && count < kMost)
    {
        const uint32_t area = Load32(search + 20);
        if (Load16(Data(ctx, area) + kHasMatchData) == 0xFFFF)
            continue;
        BeginInfluence(ctx, base, influence, kArea, area);
        if (!True(Call(ctx, base, spawn_influence_from_area, area, influence)))
            continue;
        // Does the area count for their team?
        const uint32_t engine = Call(ctx, base, multiplayer_engine_get), team = CallMethod(ctx, base, engine, kGetTeam, player),
            areaTeam = Load16(influence + 2);
        if (areaTeam != kEverybody && team != kEverybody && areaTeam != team)
            continue;
        if (!AddInfluence(ctx, base, list, influence))
            break;
        ++count;
    }
    return ctx.r3.u32;
})

// Adds the weapons of all enemies to the list: the gun of a vehicle that they sit at, or that one of their own which reaches the farthest.
//   In:  r3 the player
//        r5 the list
//   Out: r3 = a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(8227D608, spawn_collect_enemy_weapons, {
    const uint32_t player = ctx.r3.u32, list = ctx.r5.u32;
    constexpr uint32_t kGunner = 1 << 3, kMayUseOwnWeapon = 1 << 5;  // bits of a seat
    constexpr uint32_t kSeatSize = 228, kWeapons = 608, kReach = 8;  // the reach is in an influence that is a cone
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 288);
    const uint32_t walk = frame.Address(0), one = frame.Address(16), farthest = frame.Address(96);
    // Makes the influence of a weapon; false if it has none
    const auto Make = [&](uint32_t weapon, uint32_t influence) {
        BeginInfluence(ctx, base, influence, kWeapon, weapon);
        return True(Call(ctx, base, spawn_influence_from_weapon, weapon, influence));
    };
    // Go through all players {their entry, +4 the search}
    BeginTableSearch(walk + 4, TlsSlot(ctx, kPlayers));
    while (True(Call(ctx, base, players_iterator_next_active, walk)))
    {
        // Only living enemies
        if (!True(Call(ctx, base, players_are_enemies, player, Load32(walk + 8))))
            continue;
        const uint32_t unit = Load32(Load32(walk) + kPlayerUnit);
        if (unit == kNone)
            continue;
        bool isFound = false, mayUseOwn = true;
        const uint32_t unitData = Data(ctx, unit), vehicle = Load32(unitData + 16), seat = SignedShort(unitData + 582);
        if (vehicle != kNone && seat != kNone)
        {
            // They sit in a vehicle: at its gun, or in a seat from which one can shoot with one's own weapon, or neither
            const uint32_t vehicleData = Data(ctx, vehicle), seatBits = Load32(Load32(TagData(Load32(vehicleData)) + 676) + seat * kSeatSize);
            mayUseOwn = (seatBits & kGunner) == 0 && (seatBits & kMayUseOwnWeapon) != 0;
            if ((seatBits & kGunner) != 0)
                if (const uint32_t gun = WeaponInUse(vehicleData); gun != kNone)
                    isFound = Make(gun, farthest);
        }
        if (mayUseOwn)
        {
            // Of their four weapons take the one that reaches the farthest
            double reach = Real(kZero);
            for (uint32_t i = 0; i < 4; ++i)
            {
                const uint32_t weapon = Load32(unitData + kWeapons + i * 4);
                if (weapon == kNone || !Make(weapon, one) || !(Real(one + kReach) > reach))
                    continue;
                reach = Real(one + kReach);
                Call(ctx, base, memory_copy, farthest, one, kInfluenceSize);
                isFound = true;
            }
        }
        if (isFound && !AddInfluence(ctx, base, list, farthest))
            break;
    }
    return ctx.r3.u32;
})

// Adds up to 16 vehicles that drive to the list.
//   In:  r4 the list
//   Out: r3 = a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(8227D8A8, spawn_collect_vehicles, {
    const uint32_t list = ctx.r4.u32;
    constexpr uint32_t kVehicles = 1 << 1, kMost = 16;
    GuestFrame frame(ctx, base, 176);
    return CollectObjects(ctx, base, list, frame.Address(0), kVehicles, kMost, kVehicle, spawn_influence_from_vehicle);
})

// Adds up to 32 shots that are in the air to the list.
//   In:  r4 the list
//   Out: r3 = a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(8227D9E8, spawn_collect_projectiles, {
    const uint32_t list = ctx.r4.u32;
    constexpr uint32_t kProjectiles = 1 << 5, kMost = 32;
    GuestFrame frame(ctx, base, 160);
    return CollectObjects(ctx, base, list, frame.Address(0), kProjectiles, kMost, kShot, spawn_influence_from_projectile);
})

// Adds up to 16 pieces of equipment to the list.
//   In:  r4 the list
//   Out: r3 = a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(8227DB20, spawn_collect_equipment, {
    const uint32_t list = ctx.r4.u32;
    constexpr uint32_t kEquipmentType = 1 << 3, kMost = 16;
    GuestFrame frame(ctx, base, 176);
    return CollectObjects(ctx, base, list, frame.Address(0), kEquipmentType, kMost, kEquipment, spawn_influence_from_equipment);
})

// Adds up to 16 things that the kind of match names to the list, such as the hill, the ball or the flags.
//   In:  r3 the player
//        r4 the list
//   Out: r3 = a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(8227DC58, spawn_collect_from_engine, {
    const uint32_t player = ctx.r3.u32, list = ctx.r4.u32;
    constexpr uint32_t kNameThings = 116, kMost = 16;  // the match's function; how many it may name
    GuestFrame frame(ctx, base, 256);
    // {which kind of influence, +4 the object} for each one
    const uint32_t countAt = frame.Address(0), influence = frame.Address(16), things = frame.Address(96);
    Store32(countAt, kMost);
    CallMethod(ctx, base, EngineOfMatch(ctx), kNameThings, player, things, countAt, 0u, kMost);
    for (uint32_t i = 0; int32_t(i) < int32_t(Load32(countAt)); ++i)
    {
        const uint32_t thing = things + i * 8;
        if (True(Call(ctx, base, spawn_influence_make, Load32(thing), Load32(thing + 4), influence, 0u)) && !AddInfluence(ctx, base, list, influence))
            break;
    }
    return ctx.r3.u32;
})

// Gives the settings that say how a kind of shot keeps players from coming back to life near it: first those of the level, then those of
// the game.
//   In:  r3 the object
//        r4 speedOut: gets its speed
//   Out: r3 = the settings, or 0
// (name unconfirmed)
H3_REPLACE_INT(8227E018, projectile_get_spawn_settings, {
    const uint32_t object = ctx.r3.u32, speed = ctx.r4.u32;
    GuestFrame frame(ctx, base, 16);
    const uint32_t data = Data(ctx, object);
    // Looks for this kind of shot in a list {how many, +4 where}. Each entry has 28 bytes: {.., +12 the kind of shot, +16 how many seconds ahead, +20
    // how
    // wide, +24 the weight}
    const auto Find = [&](uint32_t list) -> uint32_t {
        for (uint32_t i = 0; int32_t(i) < int32_t(Load32(list)); ++i)
            if (const uint32_t settings = Load32(list + 4) + i * 28; Load32(settings + 12) == Load32(data))
            {
                Call(ctx, base, object_get_velocities, object, speed, 0u);
                return settings;
            }
        return 0;
    };
    // First what the level itself says, then what is the same for all levels
    if (const uint32_t scenario = Load32(kScenario); scenario != 0)
        if (const uint32_t settings = Find(scenario + 728); settings != 0)
            return settings;
    const uint32_t shared = SharedMultiplayerSettings(), forSpawning = shared != 0 ? Load32(shared + 280) : 0;
    return forSpawning != 0 ? Find(forSpawning + 128) : 0;
})

// Tells whether two players are enemies: they are in different teams, or on different sides if there are no teams.
//   In:  r3 first: the one
//        r4 second: the other
//   Out: r3 = 1 if they are enemies, 0 if not. Nobody is their own enemy
// (name unconfirmed)
H3_REPLACE_INT(8227E248, players_are_enemies, {
    const uint32_t first = ctx.r3.u32, second = ctx.r4.u32;
    GuestFrame frame(ctx, base, 32);
    if (first == second)
        return 0;
    const uint32_t hasTeams = Call(ctx, base, engine_has_teams);
    if (True(hasTeams))
    {
        // +312 is the player's team. The kind of match decides (zombies and humans, for example)
        const uint32_t entry = TlsElement(ctx, kPlayers, first, 880);
        return Call(ctx, base, game_engine_teams_are_enemies, Load32(entry + 312), Load32(TlsElement(ctx, kPlayers, second, 880) + 312), 0u);
    }
    const uint32_t engine = Call(ctx, base, multiplayer_engine_get);
    // Function 176 of a match tells which side a player is on; 8 is "on none"
    const uint32_t team1 = CallMethod(ctx, base, engine, 176, first);
    const uint32_t team2 = CallMethod(ctx, base, engine, 176, second);
    // Whoever is on no side is everybody's enemy
    if (team1 != 8 && team2 != 8)
        return ((team2 - team1) != 0 ? 1u : 0u);
    return 1;
})

// Prepares the memory of a film: nothing is open, and nothing is written.
//   In:  r3 the film
//   Out: r3 = the film again
// (name unconfirmed)
H3_REPLACE_INT(8227E328, film_streams_construct, {
    const uint32_t film = ctx.r3.u32;
    GuestFrame frame(ctx, base, 32);
    // {state, +4 the head of the file, 65536 bytes, .., +0x10010 the file, .., +0x10098 its path, ..}
    Call(ctx, base, film_header_construct, film + 4);
    Store32(film + 65552, 2);
    // Three things that belong to the file, 32 bytes each, are empty
    uint32_t filesLeft = 2;
    uint32_t fileAt = film + 0x10030;
    do
    {
        Store32(fileAt - 8, 0);
        Store32(fileAt, 0);
        filesLeft = filesLeft - 1;
        fileAt = fileAt + 32;
    } while (int32_t(filesLeft) >= 0);
    const uint32_t file = film + 0x10010;
    Call(ctx, base, stream_clear, file);
    Store8(film + 65684, 0);
    Call(ctx, base, film_streams_clear, film);
    return film;
})

// Prepares the head of a film's file. It is made of pieces, and each begins with a mark of four letters, its size and its version.
//   In:  r3 header: the head
//   Out: r3 = the head again
// (name unconfirmed)
H3_REPLACE_INT(8227E3B0, film_header_construct, {
    const uint32_t header = ctx.r3.u32;
    GuestFrame frame(ctx, base, 32);
    Call(ctx, base, stored_file_make_begin, header);
    // Who made it, and what the match is
    Call(ctx, base, file_write_author_block, header + 312);
    Call(ctx, base, game_description_clear, header + 672);
    // "flmh" (film head): 0xFE6C bytes, version 10.1. The description of the match lies in it, too
    Store32(header + 392, 0x666C6D68);
    Store32(header + 396, 0xFE6C);
    Store16(header + 402, 1);
    Store16(header + 400, 10);
    Store16(header + 65532, 1);
    // "flmd" (film data): 12 bytes, version 1.1. Then come the steps themselves
    Store32(header + 65524, 0x666C6D64);
    Store32(header + 65528, 12);
    Store16(header + 65534, 1);
    return header;
})

// Opens a film of a user, checks its head, and gives the settings of the game in it.
//   In:  r3 the film
//        r4 path: the file
//        r5 the user, or a larger number for none
//        r6 options: gets the settings of the game
//   Out: r3 = 1 if it worked
// (name unconfirmed)
H3_REPLACE_INT(8227E448, film_file_open_from_store, {
    const uint32_t film = ctx.r3.u32, path = ctx.r4.u32, user = ctx.r5.u32, options = ctx.r6.u32;
    GuestFrame frame(ctx, base, 80);
    uint32_t isFault = 0;
    // The film lies in the store of a player's files: it has to be locked first
    if (user <= 3)
    {
        const uint32_t pathToo = film + 0x10098;
        Call(ctx, base, file_reference_make, pathToo, path, 0u);
        const uint32_t offset = user * 672;
        const uint32_t store = offset + kStoredFiles;
        const uint32_t entry = Call(ctx, base, content_catalogue_find_by_path, store, pathToo);
        if (entry != kNone)
        {
            const uint32_t isLocked = Call(ctx, base, content_file_open, store, entry, 1u);
            if (True(isLocked))
                Store32(film + 65960, user);
            else
                isFault = 1;
        }
    }
    uint32_t isDone = 0;
    if (!True(isFault))
    {
        // Open the file and read the head of the film
        const uint32_t isOpen = Call(ctx, base, stream_open, film + 0x10010, path, 1u, 1u);
        isDone = isOpen;
        if (True(isOpen))
        {
            Store32(film, 0);
            const uint32_t header = film + 4;
            const uint32_t isRead = Call(ctx, base, file_stream_read_all, film, header, 0x10000u);
            isDone = isRead;
            if (True(isRead))
            {
                // Does the head fit to this version of the game?
                const uint32_t isValid = Call(ctx, base, film_head_is_valid, film, header, options);
                if (True(isValid))
                    Store32(film + 65544, 0x10000);
                isDone = isValid;
            }
        }
    }
    // It didn't work: put everything back
    if (!True(isDone))
        Call(ctx, base, film_file_finish, film);
    return isDone;
})

// Reads a state of the game from the file: how long it is, and a sum that says whether it is whole.
//   In:  r3 the film
//        r5 out: where to put it
//        r6 room: how much fits there
//        r7 sizeOut: gets how long it is
//        r8 stepOut: gets for which step it is
//   Out: r3 = 1 if it worked
// (name unconfirmed)
H3_REPLACE_INT(8227E688, film_read_state_of_game, {
    const uint32_t film = ctx.r3.u32, out = ctx.r5.u32, room = ctx.r6.u32, sizeOut = ctx.r7.u32, stepOut = ctx.r8.u32;
    GuestFrame frame(ctx, base, 96);
    // Its head: {how long, +4 the sum over it, +8 for which step}
    Store32(frame.Address(8), 0);
    Store32(frame.Address(0), 0);
    Store32(frame.Address(12), 0);
    Store32(frame.Address(16), 0);
    Call(ctx, base, stream_read, film + 0x10010, frame.Address(8), 12u, frame.Address(0));
    // Was the whole head there, and does the state fit?
    if (Load32(frame.Address(0)) != 12)
        return 0;
    const uint32_t size = Load32(frame.Address(8));
    if (int32_t(size) > int32_t(room))
        return 0;
    const uint32_t isRead = Call(ctx, base, file_stream_read_all, film, out, size);
    if (!True(isRead))
        return 0;
    // The sum over it must be the one from the time when it was written
    const uint32_t hash = Call(ctx, base, data_get_hash, kNone, out, size);
    if (hash != Load32(frame.Address(12)))
        return 0;
    const uint32_t step = Load32(frame.Address(16));
    Store32(sizeOut, size);
    Store32(stepOut, step);
    return 1;
})

// Forgets everything about a film.
//   In:  r3 the film
//   Out: r3 = what the last function leaves
// (name unconfirmed)
H3_REPLACE_INT(8227EB80, film_streams_clear, {
    const uint32_t film = ctx.r3.u32;
    GuestFrame frame(ctx, base, 32);
    // No state: it is neither written nor read
    Store32(film, kNone);
    // Begin with everything 0
    Call(ctx, base, memory_fill, film + 4, 0u, 0x10000u);
    Store32(film + 65540, 0);
    Store32(film + 65544, 0);
    Store32(film + 65548, 0);
    // No file and no path
    Call(ctx, base, stream_clear, film + 0x10010);
    const uint32_t pathNow = film + 0x10098;
    Call(ctx, base, memory_fill, pathNow, 0u, 272u);
    // +65960 the user in whose list the film is, +65964 (byte) 1 when something went wrong
    Store32(film + 65960, kNone);
    Store8(film + 65964, 0);
    Store8(film + 65965, 0);
    return pathNow;
})

// Writes a state of the game into the file, with its length and a sum over it.
//   In:  r3 the film
//        r4 step: for which step it is
//        r5 the state
//        r6 size: how long it is
//   Out: r3 = 1 if it worked
// (name unconfirmed)
H3_REPLACE_INT(8227EC20, film_write_state_of_game, {
    const uint32_t film = ctx.r3.u32, step = ctx.r4.u32, state = ctx.r5.u32, size = ctx.r6.u32;
    GuestFrame frame(ctx, base, 80);
    Store32(frame.Address(12), 0);
    Store32(frame.Address(16), 0);
    // What comes next in the file: the kind in the upper bits (a state of the game), and how long its head is, 12 bytes
    Store32(frame.Address(0), 0x4000000C);
    // The head: {how long, +4 the sum over it, +8 for which step}
    Store32(frame.Address(8), size);
    const uint32_t hash = Call(ctx, base, data_get_hash, kNone, state, size);
    Store32(frame.Address(12), hash);
    Store32(frame.Address(16), step);
    const uint32_t isHead1 = Call(ctx, base, film_write, film, frame.Address(0), 4u);
    if (True(isHead1))
    {
        const uint32_t isHead2 = Call(ctx, base, film_write, film, frame.Address(8), 12u);
        if (True(isHead2))
        {
            const uint32_t isWritten = Call(ctx, base, film_write, film, state, size);
            if (True(isWritten))
            {
                // The film has such states now, so one can jump to them
                Store8(film + 541, 1);
                return 1;
            }
        }
    }
    // Something went wrong: the film won't be kept
    Store8(film + 65964, 1);
    return 0;
})

// Closes a film: writes its end, gives the file its final name, and takes it off the user's list of films that are in use.
//   In:  r3 the film
//   Out: r3 = 1 if it worked
// (name unconfirmed)
H3_REPLACE_INT(8227ED00, film_file_finish, {
    constexpr uint32_t kFilmEnding = 0x8203D2B8;
    const uint32_t film = ctx.r3.u32;
    GuestFrame frame(ctx, base, 560);
    // 0: nothing is open, 1: it was being written
    const uint32_t state = Load32(film);
    uint32_t isComplete = 0;
    uint32_t isDone = 0;
    if (state >= 1)
    {
        if (state == 1)
        {
            // Only a film whose end could be written, without any trouble before, is a whole one
            const uint32_t isWritten = Call(ctx, base, film_file_write_end, film);
            if (True(isWritten) && Load8(film + 65964) == 0)
            {
                isComplete = 1;
                isDone = 1;
            }
        }
    }
    else
        isDone = 1;
    Call(ctx, base, stream_close, film + 0x10010);
    // Until now the file had another name; now it gets one that ends with ".film"
    if (True(isComplete) && True(isDone))
    {
        Store8(frame.Address(0), 0);
        const uint32_t path = film + 0x10098;
        Call(ctx, base, file_reference_get_path, path, 4u, frame.Address(256));
        Call(ctx, base, csstrncpy, frame.Address(0), frame.Address(256), 256u);
        Store8(frame.Address(255), 0);
        Call(ctx, base, text_append_256, frame.Address(0), kFilmEnding);
        Call(ctx, base, file_rename, path, frame.Address(0));
    }
    // In whose list of films does it stand? There are 4 users at most, with 672 bytes each
    const uint32_t user = Load32(film + 65960);
    if (int32_t(user) >= 0 && int32_t(user) < 4)
    {
        const uint32_t offset = user * 672;
        const uint32_t store = offset + kStoredFiles;
        const uint32_t entry = Call(ctx, base, content_catalogue_find_by_path, store, film + 0x10098);
        if (entry != kNone)
            Call(ctx, base, content_file_let_go, store, entry, 0u);
    }
    Call(ctx, base, film_streams_clear, film);
    return isDone;
})

// Prepares the memory of a file that films are written through: none is open.
//   In:  r3 the file
//   Out: r3 = the file again
// (name unconfirmed)
H3_REPLACE_INT(8227F458, film_memory_file_construct, {
    const uint32_t file = ctx.r3.u32;
    GuestFrame frame(ctx, base, 32);
    // How the file is written: 1. What that means exactly isn't known
    Store32(file + 16, 1);
    // Three parts, 32 bytes each, are empty
    uint32_t partsLeft = 2;
    uint32_t partAt = file + 48;
    do
    {
        Store32(partAt - 8, 0);
        Store32(partAt, 0);
        partsLeft = partsLeft - 1;
        partAt = partAt + 32;
    } while (int32_t(partsLeft) >= 0);
    const uint32_t stream = file + 16;
    Call(ctx, base, stream_clear, stream);
    Store8(file + 148, 0);
    return file;
})

// Asks for 19 MB of memory for loading and saving films, and shares it out.
//   In:  r3 the buffers
//   Out: r3 = what the last function leaves
// (name unconfirmed)
H3_REPLACE_INT(8227F4D0, film_buffers_allocate, {
    const uint32_t buffers = ctx.r3.u32;
    constexpr uint32_t kBytes = 0x128F000;                                // 19,460,096
    constexpr uint32_t kUsers = 2, kUserSize = 152, kPieceSize = 32;  // the loading and the saving of films
    GuestFrame frame(ctx, base, 16);
    // {(byte) 1 it is there, .., +4 where, +8 how large, .., +28 the users}
    Store32(buffers + 8, kBytes);
    const uint32_t memory = Call(ctx, base, physical_memory_take_piece, Load32(kFilmMemory), 0u, kBytes, 1u);
    Store32(buffers + 4, memory);
    if (memory == 0)
        return 0;
    // Both users get the same memory: they need it one after the other. {how many pieces, +4 the pieces, .., +132 (byte) 1 when it is ready}
    uint32_t left = memory;
    for (uint32_t i = 0; i < kUsers; ++i)
    {
        const uint32_t user = buffers + 28 + i * kUserSize, bytes = Load32(buffers + 8);
        for (uint32_t piece = 0; int32_t(piece) < int32_t(Load32(user)); ++piece)
        {
            // {where, +4 how large, +8 (byte) 1 while it is free}
            const uint32_t entry = user + 4 + piece * kPieceSize;
            Store32(entry, Load32(buffers + 4 + piece * 4));
            Store32(entry + 4, bytes);
            Store8(entry + 8, 1);
            left = Load32(user);
        }
        Store8(user + 132, 1);
    }
    Store8(buffers, 1);
    return left;
})

// Takes the memory for films for one purpose, if nobody uses it for another one.
//   In:  r3 the buffers
//        r4 purpose: 0 or 1
//   Out: r3 = where the note about the memory is, or 0
// (name unconfirmed)
H3_REPLACE_INT(8227F5A0, film_buffers_take, {
    constexpr uint32_t kPurposes = 2, kPurposeSize = 152;
    const uint32_t buffers = ctx.r3.u32, purpose = ctx.r4.u32;
    if (Load8(buffers) == 0)
        return 0;
    const uint32_t entry = buffers + purpose * kPurposeSize;
    const uint32_t memory = entry + 12;  // is it taken? how many hold it? where is it? how large is it?
    uint32_t holders = 0;
    // This purpose has it already: one more holder
    if (Load32(memory) == 1)
        holders = Load32(memory + 4);
    // Nobody may use the memory for the other purpose at the same time
    else
        for (uint32_t i = 0; i < kPurposes; ++i)
            if (Load32(buffers + 12 + i * kPurposeSize) != 0)
                return 0;
    Store32(memory, 1);
    Store32(memory + 4, holders + 1);
    Store32(memory + 8, Load32(buffers + 4));
    Store32(memory + 12, Load32(buffers + 8));
    return memory;
})

// Tells whether the memory for films is free: takes it and gives it back.
//   Out: r3 = 1 or 0
// (name unconfirmed)
H3_REPLACE_INT(8227F650, film_buffers_try_take, {
    GuestFrame frame(ctx, base, 32);
    // 0 as the last argument: don't wait. If it is free, let go of it at once; this was only a question
    const uint32_t note = Call(ctx, base, film_buffers_take, kFilmBuffers, 0u);
    if (note == 0)
        return 0;
    const uint32_t holders = Load32(kFilmBuffersHolds);
    const uint32_t less = holders - 1;
    Store32(kFilmBuffersHolds, less);
    if (less == 0)
        Store32(kFilmBuffersLess, less);
    return 1;
})

// Stores the state of the game in the file with states when a film was loaded; if that fails, a message is shown.
//   Out: r3 = a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(8227F6C0, film_store_first_state, {
    constexpr uint32_t kParts[] = { 0, 0x1F8000, 0x3F0000, 0x7DFFFC };  // of the state: 4 bytes of each one go into the check sum
    constexpr uint32_t kBegin = 0x10000, kWhole = 0x7E0000;               // how many bytes are written, both times from the beginning on
    constexpr uint32_t kCouldNotStore = 10;                               // which message
    GuestFrame frame(ctx, base, 80);
    // Only when a film of a match is played
    const uint32_t game = TlsSlot(ctx, kGame);
    if (game == 0 || Load8(game + 63520) == 0 || Load8(game) != 0 || Load8(game + 1) == 0)
        return ctx.r3.u32;
    if (!True(Call(ctx, base, game_is_playback)) || Load32(TlsSlot(ctx, kGame) + 16) != kMatch)
        return ctx.r3.u32;

    bool isStored = false;
    if (Call(ctx, base, slots_in_use_count, kFilmStateList) == 0)
    {
        // There is no state of the game in the store yet: write the first one. The file may have to be opened before
        if (Load32(kFilmStates) == 0)
            Store32(kFilmStates, Call(ctx, base, downloaded_file_get));
        if (True(Call(ctx, base, stream_can_be_written, Load32(kFilmStates))))
        {
            const uint32_t entry = Call(ctx, base, note_list_get_free, kFilmStateList, 1u), writtenAt = frame.Address(0);
            Call(ctx, base, stream_seek, Load32(kFilmStates), Load32(entry + 8));
            Store32(writtenAt, 0);
            // A check sum of four places, to know later that nothing is damaged
            const uint32_t state = Load32(kGameMemory);
            uint32_t sum = kNone;
            for (const uint32_t part : kParts)
                sum = Call(ctx, base, data_get_hash, sum, state + part, 4u);
            Store32(entry + 16, sum);
            // Write it, and see to it that it really gets to the disk
            isStored = true;
            for (const uint32_t bytes : { kBegin, kWhole })
            {
                Call(ctx, base, file_writer_put, Load32(kFilmStates), state, bytes, writtenAt);
                isStored = isStored && Load32(writtenAt) == bytes;
                if (!isStored)
                    break;
            }
            isStored = isStored && True(Call(ctx, base, stream_flush, Load32(kFilmStates)));
        }
    }
    if (isStored)
        Store8(kFilmStateWasLoaded, 1);
    else if (Load8(kFilmHasProblem) == 0)
    {
        // It couldn't be written: the player gets a message
        Store8(kFilmHasProblem, 1);
        Store32(kFilmProblem, kCouldNotStore);
    }
    return ctx.r3.u32;
})

// Looks to which stored state of the game a film shall jump: back or forward.
//   In:  r3 direction: 1 back, 2 forward
//   Out: r3 = the number of the state, or kNone
// (name unconfirmed)
H3_REPLACE_INT(8227FE30, film_find_jump_target, {
    const uint32_t direction = ctx.r3.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 48);
    const uint32_t now = Call(ctx, base, system_milliseconds);
    const uint32_t step = Load32(kFilmTick);
    const uint32_t found = Call(ctx, base, note_list_find_before, kFilmStateList, step, 0u);
    // Back: to the last state before now
    if (direction == 1)
    {
        uint32_t isHere = 0;
        if (found != kNone)
            isHere = ((step - Load32(kFilmStateTicks + found * 24)) == 0 ? 1u : 0u);
        // Pressed again within half a second it goes to the one before that
        if (!True(isHere))
        {
            const uint32_t snapshotTime = Load32(kFilmJumpTime);
            if ((Single(double((now - snapshotTime) / 1000))) > Real(kHalf))
                return found;
        }
        if (found == kNone)
            return kNone;
        // Right at the first tick there is nothing before
        const uint32_t foundStep = Load32(kFilmStateTicks + found * 24);
        const uint32_t wanted = foundStep - 1;
        if (int32_t(wanted) < 0)
            return found;
        return Call(ctx, base, note_list_find_before, kFilmStateList, wanted, 0u);
    }
    // Forward: to the first state after now
    if (direction == 2)
        return Call(ctx, base, film_states_find_after, kFilmStateList, step);
    return kNone;
})

// Forgets all stored states of a film.
//   Out: r3 = what the last function leaves
// (name unconfirmed)
H3_REPLACE_INT(8227FF48, film_states_clear, {
    GuestFrame frame(ctx, base, 16);
    // 16 entries of 24 bytes: {the state, +4 its tick, +8 and +12 .., +20 (byte) shall be kept, +21 (byte) it is whole, +23 (byte) in use}
    uint32_t entry = kFilmStateList;
    do
    {
        SetToZero(entry, 24);
        Store32(entry, kNone);
        Store32(entry + 8, kNone);
        Store32(entry + 12, kNone);
        entry = entry + 24;
    } while (int32_t(entry) < int32_t(kFilmStateList + 16 * 24));
    // And the time of the last jump is now
    Store32(kFilmStatesLast, 0);
    const uint32_t now = Call(ctx, base, system_milliseconds);
    Store32(kFilmJumpTime, now);
    Store8(kFilmStateWasLoaded, 0);
    return now;
})

// Looks for the first stored state after a step.
//   In:  r3 states: the list of stored states (see film_states_clear)
//        r4 step: the tick
//   Out: r3 = its number in the list, or kNone
// (name unconfirmed)
H3_REPLACE_INT(82280308, film_states_find_after, {
    const uint32_t states = ctx.r3.u32, step = ctx.r4.u32;
    // The one that comes next: later than the step, and nearer to it than all others
    uint32_t next = kNone, nextTick = 0;
    for (uint32_t i = 0; i < kStoredStates; ++i)
    {
        const uint32_t state = states + i * kStoredStateSize, tick = Load32(state + kStateTick);
        if (Load8(state + kStateIsUsed) == 0 || int32_t(tick) <= int32_t(step))
            continue;
        if (next == kNone || int32_t(tick - step) < int32_t(nextTick - step))
        {
            next = i;
            nextTick = tick;
        }
    }
    return next;
})

// Chooses the oldest stored state that may be thrown away, to make room for a new one. All states before it are no longer whole after that.
//   In:  r3 states: the list of stored states (see film_states_clear)
//   Out: r3 = its number, or kNone
// (name unconfirmed)
H3_REPLACE_INT(82280418, film_states_free_oldest, {
    const uint32_t states = ctx.r3.u32;
    const auto Tick = [&](uint32_t i) { return int32_t(Load32(states + i * kStoredStateSize + kStateTick)); };
    // The oldest one that isn't among those that must stay
    uint32_t oldest = kNone;
    for (uint32_t i = 0; i < kStoredStates; ++i)
    {
        const uint32_t state = states + i * kStoredStateSize;
        if (Load8(state + kStateIsUsed) != 0 && Load8(state + kStateStays) == 0 && (oldest == kNone || Tick(i) < Tick(oldest)))
            oldest = i;
    }
    // Those before it can't be reached without it
    for (uint32_t i = 0; i < kStoredStates; ++i)
    {
        const uint32_t state = states + i * kStoredStateSize;
        if (Load8(state + kStateIsUsed) != 0 && Tick(i) < Tick(oldest))
            Store8(state + kStateIsWhole, 0);
    }
    return oldest;
})

// Begins to cut a piece out of a film: opens the files, and stores the state of the game.
//   Out: r3 = 1 if it worked
// (name unconfirmed)
H3_REPLACE_INT(822805C8, film_clip_begin, {
    constexpr uint32_t kFilmPath = 0x82040AF8, kStatePath = 0x82040B10;
    GuestFrame frame(ctx, base, 32);
    const uint32_t step = Load32(kFilmTick);
    // One file for the state of the game at this moment, and one for the film from here on
    const uint32_t isOpen = Call(ctx, base, stream_open, kClipFile, kStatePath, 2u, 0u);
    if (!True(isOpen))
        return 0;
    const uint32_t options = Call(ctx, base, user_find_who_may_keep_films);
    const uint32_t isBegun = Call(ctx, base, film_file_begin, kClipFilm, kFilmPath, TlsSlot(ctx, kGame) + 16, options);
    if (!True(isBegun))
        return 0;
    const uint32_t isStored = Call(ctx, base, film_jump_to_tick, step, 0u);
    // Remember what the cameras show, and where the piece begins
    if (!True(isStored))
        return 0;
    Call(ctx, base, film_note_cameras, kClipHead);
    Store32(kClipBegin, step);
    Store32(kClipState, 1);
    return 1;
})

// Ends the piece of a film: writes how long it is and closes the file.
//   Out: r3 = 1 if it worked
// (name unconfirmed)
H3_REPLACE_INT(82280698, film_clip_end, {
    constexpr uint32_t kIsPiece = 0x8278367E, kPieceLength = 0x82792F1C, kStepsLeftToWrite = 0x8279346C;
    GuestFrame frame(ctx, base, 32);
    // The end must come after the beginning
    const uint32_t step = Load32(kFilmTick);
    if (int32_t(step) < 0)
        return 0;
    const uint32_t begin = Load32(kClipBegin);
    if (int32_t(step) < int32_t(begin))
        return 0;
    // How many ticks the piece has: the number in the film's head is corrected
    const uint32_t already = Load32(kStepsLeftToWrite);
    const uint32_t rest = already - step;
    const uint32_t length_ = rest + begin;
    if (int32_t(length_) < 0)
        return 0;
    Store8(kIsPiece, 1);
    Store32(kPieceLength, length_);
    Store32(kClipEnd, step);
    const uint32_t isClosed = Call(ctx, base, film_file_finish, kClipFilm);
    // Say what kind of film it is, and that the piece is there
    if (!True(isClosed))
        return 0;
    const uint32_t isSaved = Call(ctx, base, film_clip_fill_block);
    if (True(isSaved))
    {
        Store32(kClipState, 4);
        return 1;
    }
    return 0;
})

// Goes back to the beginning of the piece of a film that was cut out, and gives all users the usual camera of a film again.
//   Out: r3 = 1 if it worked
// (name unconfirmed)
H3_REPLACE_INT(82280770, film_clip_go_back, {
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 48);
    const uint32_t isOpen = Call(ctx, base, stream_seek, kClipFile, 0u);
    if (!True(isOpen))
        return 0;
    const uint32_t isLoaded = Call(ctx, base, film_jump_to_tick, Load32(kClipBegin), 0u);
    if (!True(isLoaded))
        return 0;
    // Find the first user at this console with a player
    uint32_t playerAt = TlsSlot(ctx, tls::kPlayerMappingGlobals) + 184;
    uint32_t first = kNone;
    for (uint32_t user = 0; user < 4; ++user)
    {
        if (Load32(playerAt) != kNone)
        {
            first = user;
            break;
        }
        playerAt = playerAt + 4;
    }
    // Nobody plays here: then there is no camera to change
    if (first != kNone)
    {
        const double zero = Real(kZero);
        // Camera 7 for each of them: it follows somebody in a film. At once, not little by little
        uint32_t userNow = first;
        do
        {
            ctx.f1.f64 = zero;
            Call(ctx, base, director_set_camera, userNow * 352 + TlsSlot(ctx, tls::kDirectors), 7u, 0u, 0u);
            userNow = Call(ctx, base, user_next_with_player, userNow);
        } while (userNow != kNone);
    }
    Store32(kClipState, 5);
    return 1;
})
