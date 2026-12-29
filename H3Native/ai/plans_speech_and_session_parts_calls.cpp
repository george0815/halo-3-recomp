// Steps of an AI character's plan, what it says and where it looks, parts of menus, and small jobs of a network session.
//
// They call other functions of the game or change its memory, in the same order as the original.
// H3Native/README.md explains how to read these functions; names are guesses.

#include "game/shared_values.h"
#include "types/string_names.h"
#include "types/speech_names.h"
#include "interface/page_parts.h"
#include "game/game_state_layout.h"
#include "objects/call_helpers.h"
#include "replace.h"
#include "types/behavior_names.h"
#include "types/variables_ai.h"
#include "types/variables_drawing.h"
#include "types/variables_levels.h"
#include "types/variables_menus.h"
#include "types/variables_network.h"
#include "types/menu_names.h"
#include "types/simulation_kinds.h"

#include <algorithm>
#include <bit>
#include <cmath>
#include <cstdint>

namespace menu = h3::native::menu;  // the game's own names of menus, their parts and texts
namespace simulation = h3::native::simulation;  // how this console works together with others

H3_GAME_FUNCTION(82082070, csstrncpy);
H3_GAME_FUNCTION(82082308, text_print_256);
H3_GAME_FUNCTION(8208C7E8, session_is_active);
H3_GAME_FUNCTION(820AAE70, datum_new);
H3_GAME_FUNCTION(820AC748, object_try_and_get_and_verify_type);
H3_GAME_FUNCTION(820AC7C0, datum_try_and_get);
H3_GAME_FUNCTION(820AE5E0, actor_find_behavior_depth);
H3_GAME_FUNCTION(820AF9F0, prop_reference_position);
H3_GAME_FUNCTION(820AFB40, actor_get_current_weapon_properties);
H3_GAME_FUNCTION(820B19D8, object_get_ai_place);
H3_GAME_FUNCTION(820B36B8, pathfinding_sector_reference_valid);
H3_GAME_FUNCTION(820BBF40, prop_reference_record_initialize);
H3_GAME_FUNCTION(820C1300, reference_frame_point_to_local);
H3_GAME_FUNCTION(820C51D0, ai_point_get_world_position);
H3_GAME_FUNCTION(820C82C0, actor_slot_iterator_next);
H3_GAME_FUNCTION(820CD828, ai_point_distance_squared);
H3_GAME_FUNCTION(820CEBD8, reference_frame_vector_to_world);
H3_GAME_FUNCTION(820D04C8, data_next_handle);
H3_GAME_FUNCTION(820D4F60, ai_reference_search_begin);
H3_GAME_FUNCTION(820D5040, squad_actors_iterator_next);
H3_GAME_FUNCTION(82110A98, objects_detach);
H3_GAME_FUNCTION(821120E8, effects_set_player);
H3_GAME_FUNCTION(8211EAC8, destination_initialize);
H3_GAME_FUNCTION(8211EBA8, actor_set_destination);
H3_GAME_FUNCTION(821963B0, actor_get_direction_to_goal);
H3_GAME_FUNCTION(821AB178, wide_text_print);
H3_GAME_FUNCTION(821D8BC0, game_consoles_change);
H3_GAME_FUNCTION(821D8E38, game_set_own_console);
H3_GAME_FUNCTION(821E0818, player_belongs_to_this_console);
H3_GAME_FUNCTION(821EC7B0, data_next_index);
H3_GAME_FUNCTION(821EC830, data_array_connect);
H3_GAME_FUNCTION(8228E1A8, animations_choose_set);
H3_GAME_FUNCTION(8228EBC8, animation_build_node_map);
H3_GAME_FUNCTION(823559C8, unit_has_active_stimulus);
H3_GAME_FUNCTION(823A1600, session_is_host);
H3_GAME_FUNCTION(823A3070, server_get_for_job);
H3_GAME_FUNCTION(823A9548, object_get_player_in_control);
H3_GAME_FUNCTION(823CA380, session_peer_address_set);
H3_GAME_FUNCTION(823CA4A0, session_console_state_set);
H3_GAME_FUNCTION(823CAC90, bit_vector16_first_set_4524);
H3_GAME_FUNCTION(823CACE0, bit_vector16_next_set_4524);
H3_GAME_FUNCTION(823D53B0, match_watcher_note_players);
H3_GAME_FUNCTION(823D8C30, session_is_established_host);
H3_GAME_FUNCTION(823D9568, connection_send);
H3_GAME_FUNCTION(823FE418, system_session_get_id);
H3_GAME_FUNCTION(82406C10, server_address_complete);
H3_GAME_FUNCTION(82408A28, http_stream_open);
H3_GAME_FUNCTION(82474C00, hud_part_stop_sound);
H3_GAME_FUNCTION(82475CE0, first_person_update_bones);
H3_GAME_FUNCTION(82476CA0, first_person_weapon_reset);
H3_GAME_FUNCTION(82476D28, first_person_start_weapon);
H3_GAME_FUNCTION(82482250, menus_remove);
H3_GAME_FUNCTION(82482A48, triple_value_get);
H3_GAME_FUNCTION(82482B08, menu_message_take_out_waiting);
H3_GAME_FUNCTION(82484E90, menu_memory_allocate);
H3_GAME_FUNCTION(82484F88, menu_memory_free);
H3_GAME_FUNCTION(82485230, screen_make_lists);
H3_GAME_FUNCTION(824896B0, menu_forget_places);
H3_GAME_FUNCTION(8248B098, widget_start_animation);
H3_GAME_FUNCTION(8248B648, widget_find_own_screen);
H3_GAME_FUNCTION(8248E050, triple_reset);
H3_GAME_FUNCTION(824E1958, list_widget_initialize);
H3_GAME_FUNCTION(824E6438, text_widget_create);
H3_GAME_FUNCTION(824E7798, button_widget_initialize);
H3_GAME_FUNCTION(824FBB30, actor_begin_command_script);
H3_GAME_FUNCTION(824FD1B0, actor_plan_step_end);
H3_GAME_FUNCTION(8250AEF8, cs_command_script_running);
H3_GAME_FUNCTION(82515190, path_point_record_initialize);
H3_GAME_FUNCTION(82519258, character_get_entry_for);
H3_GAME_FUNCTION(82523068, vocalization_timers_get_for_team);
H3_GAME_FUNCTION(82523550, speech_new);
H3_GAME_FUNCTION(8252A0F8, actor_find_animation_start);
H3_GAME_FUNCTION(8252A1E8, actor_test_place);
H3_GAME_FUNCTION(8253DC98, vehicle_is_manned);
H3_GAME_FUNCTION(8254F518, actor_switch_berserk_weapon);
H3_GAME_FUNCTION(825584F0, joint_ask_others);
H3_GAME_FUNCTION(82558A98, joint_behavior_leave);
H3_GAME_FUNCTION(82558DB0, joint_invite_actor);
H3_GAME_FUNCTION(82558F60, joint_state_new);
H3_GAME_FUNCTION(82559018, joint_state_try_to_join);
H3_GAME_FUNCTION(82559190, reservation_leave);
H3_GAME_FUNCTION(825592F0, ai_order_member_done);
H3_GAME_FUNCTION(8255B108, flock_new);
H3_GAME_FUNCTION(8255C4C8, flock_set_growing);
H3_GAME_FUNCTION(82564C58, clump_line_fits_situation);
H3_GAME_FUNCTION(8256AD78, cover_find_standing_place);
H3_GAME_FUNCTION(8258E5C0, memory_fill);  // memset

namespace
{
    namespace behaviors = h3::native::behaviors;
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
    constexpr uint32_t kSlot272 = 272;

    // Places in the game's memory
    constexpr uint32_t kPlanStepTraits = 0x8272FCA0;  // 12 bytes for each kind of step

    namespace names = h3::native::names;            // the game's own names for parts, animations and values
    namespace speech = h3::native::speech;          // the lines that the characters say
    namespace menu_pages = h3::native::menu_pages;  // helpers for the pages of the menus

    // Is it dead? (Of a unit)
    bool IsDead(uint32_t objectData)
    {
        constexpr uint32_t kIsDead = 1 << 2;
        return (Load32(objectData + 276) & kIsDead) != 0;
    }

    // The script for characters that the level's designers have chosen for a group or for a starting place, or kNone. name: its name, 32 letters;
    // numberAt: its number, 2 bytes
    uint32_t ChosenScript(uint32_t name, uint32_t numberAt)
    {
        constexpr uint32_t kScriptCount = 1012, kScripts = 1016, kScriptSize = 52, kKind = 32, kForCharacters = 4;
        const uint32_t scenario = Load32(kScenario);
        const int32_t number = Short(numberAt);
        if (number < 0 || number >= int32_t(Load32(scenario + kScriptCount)) || Load8(name) == 0)
            return kNone;
        const uint32_t script = Load32(scenario + kScripts) + uint32_t(number) * kScriptSize;
        return Load16(script + kKind) == kForCharacters ? uint32_t(number) : kNone;
    }
}

// In a network game: does an object belong to a player on the console that leads the game?
//   In:  r3 the object
//        r4 extra: handed on
//   Out: r3 = 1 if so; 0 if not, or if this isn't such a network game
// (name unconfirmed)
H3_REPLACE_INT(823A94C8, object_player_is_here_on_client, {
    const uint32_t object = ctx.r3.u32, extra = ctx.r4.u32;
    GuestFrame frame(ctx, base, 16);
    if (Load8(TlsSlot(ctx, kGame) + 20) != simulation::kClient)
        return 0;
    // Which player it belongs to
    const uint32_t player2 = Call(ctx, base, object_get_player_in_control, object, extra, frame.Address(0));
    if (True(player2))
        return Call(ctx, base, player_belongs_to_this_console, Load32(frame.Address(0)));
    return 0;
})

// Gives the thread's table in slot 384 its memory after the state of the game was loaded.
//   In:  r3 the table
//   Out: r3 = the address of the slot
// (name unconfirmed)
H3_REPLACE_INT(823AEF88, table_384_connect, {
    const uint32_t table = ctx.r3.u32;
    const uint32_t place = tls::kNetworkEntities + Load32(ctx.r13.u32);
    Call(ctx, base, data_array_connect, place, table);
    return place;
})

// Gives each player of a session a team. Without teams, everybody has a team of their own. With teams, a player gets the team that they
// asked for, or keeps the one that they have; those without any come into the smallest team.
//   In:  r3 the session
//        r4 withTeams: 1 for a game with teams
//        r7 teamCount: how many teams there can be
//   Out: r3 = a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(823B4BD0, session_give_players_teams, {
    constexpr uint32_t kPlayers = 4528, kPlayerSize = 312;            // in the list of members
    constexpr uint32_t kWish = 107, kTeam = 264, kPlannedTeam = 268;  // of a player: the wished team (1 byte), the one that counts, the next one
    constexpr uint32_t kVersion = 8, kPlayersVersion = 19064;         // of the list: both grow with each change
    constexpr int32_t kFewestTeams = 2, kMostInTeam = 16;
    constexpr uint32_t kTeams = 8;
    const uint32_t members = ctx.r3.u32 + 32;
    const bool withTeams = True(ctx.r4.u32);
    const int32_t teamCount = ctx.r7.s32;
    GuestFrame frame(ctx, base, 96);
    bool hasChanged = false;
    const auto ForEachPlayer = [&](const auto& Do) {
        uint32_t player = Call(ctx, base, bit_vector16_first_set_4524, members);
        while (player != kNone)
        {
            Do(player, members + kPlayers + player * kPlayerSize);
            player = Call(ctx, base, bit_vector16_next_set_4524, members, player);
        }
    };
    const auto Set = [&](uint32_t at, uint32_t team) {
        if (Load32(at) == team)
            return;
        Store32(at, team);
        hasChanged = true;
    };
    if (!withTeams)
        // Each player's team is their own number
        ForEachPlayer([&](uint32_t player, uint32_t entry) { Set(entry + kTeam, player); });
    else
    {
        // How many players each team has, and which empty teams may be used, too (one byte each)
        const uint32_t counts = frame.Address(16), mayBeUsed = frame.Address(0);
        SetToZero(counts, kTeams * 4);
        SetToZero(mayBeUsed, kTeams);
        const auto CountOf = [&](uint32_t team) { return Load32(counts + team * 4); };
        const auto AddTo = [&](uint32_t team) { Store32(counts + team * 4, CountOf(team) + 1); };
        int32_t teamsInUse = 0;
        ForEachPlayer([&](uint32_t, uint32_t entry) {
            const int32_t wish = Byte(entry + kWish), before = int32_t(Load32(entry + kPlannedTeam));
            const bool hasWish = wish != -1 && wish < teamCount;
            if (!hasWish && (before == -1 || before >= teamCount))
            {
                // Neither a wish nor a team that exists: they are placed below
                Store32(entry + kPlannedTeam, kNone);
                hasChanged = true;
                return;
            }
            // The first one in a team? (Without a wish the original still looks at the wished team here, though it should be the other one)
            if (CountOf(uint32_t(wish)) == 0)
                ++teamsInUse;
            if (hasWish)
                Set(entry + kPlannedTeam, uint32_t(wish));
            AddTo(uint32_t(hasWish ? wish : before));
        });
        // There have to be two teams at least: allow the first empty ones
        for (uint32_t team = 0; teamsInUse < kFewestTeams; ++team)
            if (CountOf(team) == 0)
            {
                Store8(mayBeUsed + team, 1);
                ++teamsInUse;
            }
        // Those without a team go to the smallest one
        ForEachPlayer([&](uint32_t, uint32_t entry) {
            if (Load32(entry + kPlannedTeam) != kNone)
                return;
            uint32_t smallest = kNone;
            int32_t fewest = kMostInTeam;
            for (int32_t team = 0; team < teamCount; ++team)
            {
                const int32_t count = int32_t(CountOf(uint32_t(team)));
                if (count < fewest && (count > 0 || Load8(mayBeUsed + uint32_t(team)) != 0))
                {
                    fewest = count;
                    smallest = uint32_t(team);
                }
            }
            Store32(entry + kPlannedTeam, smallest);
            AddTo(smallest);
        });
        // Now the planned teams count
        ForEachPlayer([&](uint32_t, uint32_t entry) { Set(entry + kTeam, Load32(entry + kPlannedTeam)); });
    }
    // Something changed: with the higher numbers the others are told
    if (hasChanged)
    {
        Store32(members + kVersion, Load32(members + kVersion) + 1);
        Store32(members + kPlayersVersion, Load32(members + kPlayersVersion) + 1);
    }
    return ctx.r3.u32;
})

// Tells a session what the player of this console looks like. The leading console writes it down itself, the others send it to it.
//   In:  r3 the session
//        r4 look: 36 bytes about the console
//        r5 description: 192 bytes about the player
//   Out: r3 = 1 if it was told; 0 if the session isn't running
// (name unconfirmed)
H3_REPLACE_INT(823CEA68, session_send_own_description, {
    const uint32_t session = ctx.r3.u32, look = ctx.r4.u32, description = ctx.r5.u32;
    GuestFrame frame(ctx, base, 288);
    const uint32_t state = Load32(session + 424440);
    if (state < 4 || state >= 10)
        return 0;
    const uint32_t isHost = Call(ctx, base, session_is_host, session);
    // This console leads: no message is needed
    if (True(isHost))
    {
        const uint32_t membership = session + 32;
        Call(ctx, base, session_peer_address_set, membership, Load32(session + 19092), look);
        Call(ctx, base, session_console_state_set, membership, Load32(session + 19092), description);
        return 1;
    }
    Store32(frame.Address(236), 0);
    // The message: who, and the two descriptions
    Call(ctx, base, memory_fill, frame.Address(0), 0u, 240u);
    Call(ctx, base, system_session_get_id, Load32(session + 426736), frame.Address(0));
    Call(ctx, base, memory_copy, frame.Address(8), look, 36u);
    Call(ctx, base, memory_copy, frame.Address(48), description, 192u);
    const uint32_t toHost = Load32((Load32(session + 48) + 1592) * 12 + session);
    if (toHost != kNone)
        Call(ctx, base, connection_send, Load32(session + 8), Load32(session + 16), toHost, 0u, 27u, 240u, frame.Address(0));
    return 1;
})

// Finds out which of the game's consoles this one is. After a game that was shared with others it begins again with this console alone.
//   In:  r3 the watcher: {.., +4 the world, .., +28 how many consoles, +32 which one this is, +36 their hardware numbers, 6 bytes each, ..,
//          +132 (byte) it belongs to a session}
//        r4 what ended, one bit for each part: 2 all sessions were left
//   Out: r3 = a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(823D5030, session_update_console_choice, {
    constexpr uint32_t kSessionsLeft = 2, kNumberSize = 6, kConsoleCount = 16;
    constexpr uint32_t kWorld = 4, kCount = 28, kOwn = 32, kNumbers = 36, kHasSession = 132;    // in the watcher
    constexpr uint32_t kHasOwnNumber = 12, kOwnNumber = 13, kOwnIndex = 20;                     // in the world: which console this is
    constexpr uint32_t kUsedPlaces = 8, kNumbersOfGame = 12, kHasNumber = 108, kNumber = 109;   // in the game's own list of consoles
    namespace worlds = h3::native::simulation_world;
    const uint32_t watcher = ctx.r3.u32, whatEnded = ctx.r4.u32;
    GuestFrame frame(ctx, base, 176);
    const uint32_t own = frame.Address(0), numbers = frame.Address(16), world = Load32(watcher + kWorld);
    const auto Consoles = [&] { return TlsSlot(ctx, tls::kPlayersGlobals); };
    // Looks for this console in the list of those that play together. If it isn't there, it only watches
    const auto FindOwnConsole = [&] {
        const uint32_t usedPlaces = Load32(Consoles() + kUsedPlaces);
        Call(ctx, base, memory_copy, numbers, Consoles() + kNumbersOfGame, kConsoleCount * kNumberSize);
        CopyBytes(own, world + kOwnNumber, kNumberSize);
        uint32_t found = 0;
        for (uint32_t i = 0; i < kConsoleCount; ++i)
            if ((usedPlaces & ShiftBit(i)) != 0 && CompareBytes(numbers + i * kNumberSize, own, kNumberSize) == 0)
                found = numbers + i * kNumberSize;
        const uint32_t result = Call(ctx, base, game_set_own_console, found);
        Store8(watcher + kHasSession, 1);
        return result;
    };
    // In a film nobody plays, so there is nothing to find out; beside a host the players are noted when it says so
    if (const uint32_t kind = Load32(world + 8); worlds::RepeatsSteps(kind))
        return kind == worlds::kSynchronousClient ? FindOwnConsole() : watcher;
    if ((whatEnded & kSessionsLeft) == 0)
    {
        FindOwnConsole();
        return Call(ctx, base, match_watcher_note_players, watcher);
    }
    // Begin again with one console: this one
    const bool hasNumber = Load8(Consoles() + kHasNumber) != 0;
    if (hasNumber)
        CopyBytes(own, Consoles() + kNumber, kNumberSize);
    Store32(watcher + kCount, 1);
    Store32(watcher + kOwn, 0);
    Call(ctx, base, memory_fill, watcher + kNumbers, 0u, kConsoleCount * kNumberSize);
    const auto OwnNumber = [&] { return watcher + kNumbers + Load32(watcher + kOwn) * kNumberSize; };
    if (hasNumber)
        CopyBytes(OwnNumber(), own, kNumberSize);
    CopyBytes(world + kOwnNumber, OwnNumber(), kNumberSize);
    Store8(world + kHasOwnNumber, 1);
    Store32(world + kOwnIndex, Load32(watcher + kOwn));
    Call(ctx, base, game_consoles_change, Load32(watcher + kCount), watcher + kNumbers);
    Call(ctx, base, game_set_own_console, OwnNumber());
    Store8(watcher + kHasSession, 0);
    return Call(ctx, base, match_watcher_note_players, watcher);
})

// Begins a job of the queue for the internet server: works out the address and starts to send or to fetch.
//   In:  r3 the queue
//        r4 job: the job {.., +4 state, +12 the address, +268 0 fetch or 1 send, ..}
//   Out: r3 = 0 when it runs or has to wait, 2 when it failed
// (name unconfirmed)
H3_REPLACE_INT(824066E0, server_job_begin, {
    constexpr uint32_t kNoteFormat = 0x82046DB8;
    const uint32_t queue = ctx.r3.u32, job = ctx.r4.u32;
    GuestFrame frame(ctx, base, 592);
    Store8(frame.Address(0), 0);
    const uint32_t address = job + 12;
    // The whole address as text
    Call(ctx, base, text_print_256, frame.Address(0), kNoteFormat, address);
    const uint32_t permission = queue + 0xCF10;
    const uint32_t permissionLeft = queue + 0xCF14;
    // Permission from the server for this user
    const uint32_t answerOfServer = Call(ctx, base, server_get_for_job, kServerConnections, Load32(job + 1636), queue + 0xCF0C, permission,
        permissionLeft, frame.Address(0));
    // 1 it may begin, 0 not yet, everything else an error
    if (answerOfServer == 1)
    {
        const uint32_t isSending = Load32(job + 268);
        Store8(frame.Address(256), 0);
        uint32_t request = 0;
        // Two requests are kept ready: one that fetches and one that sends
        if (isSending == 0)
            request = queue + 0xDF78;
        else if (isSending == 1)
        {
            Call(ctx, base, memory_copy, queue + 0xF590, job + 1320, 312u);
            const uint32_t sendRequest = queue + 0xEA84;
            CallIndirect(ctx, base, Load32(Load32(queue + 60036) + 20), sendRequest);
            request = sendRequest;
        }
        CallMethod(ctx, base, request, 20);
        Call(ctx, base, csstrncpy, request + 1800, job + 293, 1024u);
        Store8(request + 2823, 0);
        Call(ctx, base, server_address_complete, address, frame.Address(256));
        const uint32_t isOpen = Call(ctx, base, http_stream_open, queue + 0xCF18, request, Load32(queue + 53008),
            uint32_t(Load16(queue + 53012)), frame.Address(256), 0u);
        // Open the connection. State 1: it runs
        if (True(isOpen))
        {
            Store32(job + 4, 1);
            return 0;
        }
        return 2;
    }
    return answerOfServer != 0 ? 2 : 0;
})

// Sets the shared value "game-start-status" (12 bytes): how far the start of a game has come. If it is new, all consoles must be told
// again. Only the leading console does this.
//   In:  r3 setting: the shared value {.., +12 the session, .., +24 one byte for each console that has it, +40 1: it is set, +44 the 12 bytes}
//        r4 status: the new 12 bytes
//   Out: r3 = 1 if this console leads the session
// (name unconfirmed)
H3_REPLACE_INT(824113F0, session_start_status_set, {
    const uint32_t setting = ctx.r3.u32, status = ctx.r4.u32;
    constexpr uint32_t kValue = 44, kValueBytes = 12;
    GuestFrame frame(ctx, base, 32);
    if (!True(Call(ctx, base, session_is_established_host, setting)))
        return 0;
    if (!h3::native::shared_values::IsNew(setting, kValue, status, kValueBytes))
        return 1;
    // Keep it, and note that no console has it yet. The value's first function hears of the change
    Copy(setting + kValue, status, kValueBytes);
    h3::native::shared_values::NoteNewValue(setting);
    CallMethod(ctx, base, setting, 0);
    return 1;
})

// Forgets which things of the graphics belong to the lights and to the other entries of a table, so that they are made again.
// (name unconfirmed)
H3_REPLACE_INT(8244EB98, render_handles_forget, {
    GuestFrame frame(ctx, base, 48);
    const uint32_t count = Load32(kDrawDataCount);
    // One number for each of them
    if (int32_t(count) > 0 && count != 0)
    {
        uint32_t left = count;
        uint32_t handleAt = TlsSlot(ctx, tls::kObjectRenderData);
        do
        {
            Store32(handleAt, kNone);
            left = left - 1;
            handleAt = handleAt + 4;
        } while (left != 0);
    }
    // And one number in every entry of the table
    const uint32_t firstEntry = Call(ctx, base, data_next_handle, TlsSlot(ctx, tls::kObjectRenderStates), kNone);
    if (firstEntry == kNone)
        return firstEntry;
    uint32_t answer = firstEntry;
    do
    {
        Store32(TlsElement(ctx, tls::kObjectRenderStates, answer, 1228) + 8, kNone);
        const uint32_t nextIndex = Call(ctx, base, data_next_index, TlsSlot(ctx, tls::kObjectRenderStates), uint32_t(uint16_t(answer + 1)));
        answer = nextIndex != kNone ? std::rotl(uint32_t(Load16(Load32(TlsSlot(ctx, tls::kObjectRenderStates) + 36) * nextIndex + Load32(TlsSlot(ctx,
            kSlot272) + 68))), 16) | nextIndex : kNone;
    } while (answer != kNone);
    return answer;
})

// Puts a weapon and the arms that hold it into the view of a player: finds out which bones of both models the animations move, and begins the
// right animation.
//   In:  r3 user: which player at this console
//        r4 hand: 0 the right hand, 1 the left one
//        r5 what: what to show, 10 numbers: {the body, +4 the kind of player, +8 the weapon, +12 how it is held, +16 its model, +20 the
//                 animations, +24 the model of the arms, +28 the model of the own body, +32 how many bones the weapon's model has,
//                 +36 how many the arms have}
//        r6 always: 1 to do it again even if nothing has changed
//   Out: r3 = a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(82476F50, first_person_set_weapon, {
    enum What : uint32_t { kBody = 0, kKind = 4, kWeapon = 8, kHolding = 12, kModel = 16, kAnimations = 20, kArms = 24, kBodyModel = 28,
        kWhatSize = 40 };
    constexpr uint32_t kModelSize = 32, kArmsSize = 36;  // of what to show, too: how many bones
    constexpr uint32_t kViewSize = 9264, kHandSize = 4540, kHasPose = 2;  // the last one is a bit of the view
    // Of each hand. The lists have 64 numbers: which bone of the animations moves this bone of the model, or -1
    constexpr uint32_t kBits = 48, kShown = 52, kChannel = 92, kGraph = 216, kModelBoneCount = 400, kArmsBoneCount = 404;
    constexpr uint32_t kModelBones = 408, kArmsBones = 664, kArmsBonesHere = 920, kListSize = 256;
    constexpr uint32_t kWeaponRoot = 1176, kOtherHand = 1178, kHasBones = 1184, kCameraBone = 4516, kCameraPlace = 4520;
    enum Bits : uint32_t { kHasEffects = 1, kMustGoOn = 2, kKnowsModel = 4, kKnowsArms = 8, kKnowsCamera = 16 };
    // Of the animations' tag: 32 bytes for each bone {its name, .., +8 (2 bytes) the bone above it, +10 (1 byte) what it belongs to}
    constexpr uint32_t kBoneCount = 20, kBones = 24, kBoneSize = 32, kAbove = 8, kBelongsTo = 10;
    constexpr uint32_t kIsLeftHand = 8, kIsRightHand = 0x10, kIsLeftArm = 0x20, kCameraControl = 207;  // the last one: a bone's name
    const bool always = True(ctx.r6.u32);
    const uint32_t what = ctx.r5.u32, hand = ctx.r4.u32, user = ctx.r3.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 224);
    const uint32_t view = TlsSlot(ctx, tls::kFirstPersonWeapons) + user * kViewSize, seen = view + hand * kHandSize, shown = seen + kShown;
    const auto Has = [&](uint32_t bits) { return (Load32(seen + kBits) & bits) == bits; };
    const auto Set = [&](uint32_t bits) { Store32(seen + kBits, Load32(seen + kBits) | bits); };
    const auto Clear = [&](uint32_t bits) { Store32(seen + kBits, Load32(seen + kBits) & ~bits); };
    const bool mustGoOn = Has(kMustGoOn);
    Clear(kMustGoOn);
    // The effects of the old weapon are no longer seen by this player
    if (Has(kHasEffects))
    {
        Clear(kHasEffects);
        Call(ctx, base, effects_set_player, user, Load32(shown + kWeapon), 0u);
    }
    // What is different from before? (The weapon itself and the way of holding it are looked at below)
    const uint32_t before = frame.Address(16);
    Copy(before, shown, kWhatSize);
    const bool isOtherBody = Load32(what + kBody) != Load32(shown + kBody);
    bool isOtherLook = Load32(what + kModelSize) != Load32(seen + kModelBoneCount) || Load32(what + kArmsSize) != Load32(seen + kArmsBoneCount);
    for (const uint32_t field : {uint32_t(kKind), uint32_t(kModel), uint32_t(kAnimations), uint32_t(kArms), uint32_t(kBodyModel), kModelSize,
        kArmsSize})
        isOtherLook = isOtherLook || Load32(what + field) != Load32(shown + field);
    bool isSeen = true;
    if (always || isOtherBody)
    {
        // Forget where the last animation had the camera: 13 numbers, the size, three directions and the place
        for (uint32_t i = 0; i < 13; ++i)
            StoreFloat(seen + kCameraPlace + i * 4, Real(i == 0 || i == 1 || i == 5 || i == 9 ? kOne : kZero));
        Clear(kKnowsCamera);
        isSeen = Load32(what + kBody) != kNone;
    }
    bool isComplete = isSeen;
    if (!isSeen || always || isOtherLook)
    {
        // Match the bones of the models with those of the animations anew
        isComplete = false;
        Store32(view, Load32(view) & ~kHasPose);
        Store32(seen + kHasBones, 0);
        Clear(kKnowsModel | kKnowsArms);
        const uint32_t graph = Load32(what + kAnimations);
        if (Load32(what + kBody) == kNone || Load32(what + kWeapon) == kNone)
            isSeen = false;
        else if (graph != kNone)
        {
            if (graph != Load32(shown + kAnimations))
                Call(ctx, base, animations_choose_set, seen + kChannel, graph, kNone, 0u);
            const uint32_t skeleton = TagData(Load32(seen + kGraph));
            // Gives the first bone for which the question is answered with yes, or -1
            const auto FindBone = [&](const auto& IsIt) {
                const uint32_t bones = Load32(skeleton + kBones);
                const int32_t count = int32_t(Load32(skeleton + kBoneCount));
                for (int32_t i = 0; i < count; ++i)
                    if (IsIt(bones + uint32_t(i) * kBoneSize))
                        return uint32_t(i);
                return kNone;
            };
            const auto BelongsTo = [&](uint32_t bone, uint32_t part) { return (Load8(bone + kBelongsTo) & part) != 0; };
            Store32(seen + kCameraBone, FindBone([&](uint32_t bone) { return Load32(bone) == kCameraControl; }));
            const uint32_t arms = Load32(what + kArms);
            if (arms == kNone)
            {
                Set(kKnowsArms);
                Call(ctx, base, memory_fill, seen + kArmsBones, kNone, kListSize);
                Store32(seen + kArmsBoneCount, 0);
            }
            else if (True(Call(ctx, base, animation_build_node_map, seen + kChannel, arms, seen + kArmsBoneCount, seen + kArmsBones)))
            {
                Set(kKnowsArms);
                Call(ctx, base, memory_copy, seen + kArmsBonesHere, seen + kArmsBones, kListSize);
                // With a weapon in each hand, the left one moves only the left arm
                if (hand != 0)
                    for (uint32_t i = 0; int32_t(i) < int32_t(Load32(seen + kArmsBoneCount)); ++i)
                        if (const uint32_t bone = Load32(seen + kArmsBones + i * 4);
                            bone != kNone && !BelongsTo(Load32(skeleton + kBones) + bone * kBoneSize, kIsLeftArm))
                            Store32(seen + kArmsBonesHere + i * 4, kNone);
            }
            const uint32_t model = Load32(what + kModel);
            if (model == kNone)
            {
                Set(kKnowsModel);
                Call(ctx, base, memory_fill, seen + kModelBones, kNone, kListSize);
                Store32(seen + kModelBoneCount, 0);
                Store16(seen + kWeaponRoot, kNone);
                Store16(seen + kOtherHand, kNone);
            }
            else if (True(Call(ctx, base, animation_build_node_map, seen + kChannel, model, seen + kModelBoneCount, seen + kModelBones)))
            {
                Store16(seen + kWeaponRoot, kNone);
                Store16(seen + kOtherHand, kNone);
                Set(kKnowsModel);
                // The animations are made for one hand only. For the left one note the weapon's first bone, and the hand on which it has to hang
                // instead: the other one than in the animations
                const uint32_t root = hand != 0 && int32_t(Load32(seen + kModelBoneCount)) > 0 ? Load32(seen + kModelBones) : kNone;
                const uint32_t bones = Load32(skeleton + kBones), above = root != kNone ? SignedShort(bones + root * kBoneSize + kAbove) : kNone;
                if (above != kNone)
                {
                    const uint32_t wanted = BelongsTo(bones + above * kBoneSize, kIsLeftHand) ? kIsRightHand : kIsLeftHand;
                    const uint32_t other = FindBone([&](uint32_t bone) { return BelongsTo(bone, wanted); });
                    Store16(seen + kOtherHand, other);
                    if ((other & 0xFFFF) != 0xFFFF)
                        Store16(seen + kWeaponRoot, root);
                }
            }
            isComplete = Has(kKnowsModel | kKnowsArms);
        }
    }
    // From now on this is what is shown. Nothing swings, and nothing goes over from the pose before
    StoreFloat(seen + 384, Real(kZero));
    StoreFloat(seen + 388, Real(kZero));
    Store16(seen + 392, 0);
    Copy(shown, what, kWhatSize);
    Call(ctx, base, hud_part_stop_sound, user, hand);
    StoreFloat(seen + 196, Real(kZero));
    Store16(seen + 206, 0);
    StoreFloat(seen + 200, Real(kZero));
    Store16(view + 9138, 0);
    StoreFloat(view + 9128, Real(kZero));
    StoreFloat(view + 9132, Real(kZero));
    if (!isSeen)
        return Call(ctx, base, first_person_weapon_reset, user, hand);
    // The effects of the new weapon are seen
    if (!Has(kHasEffects))
    {
        Set(kHasEffects);
        Call(ctx, base, effects_set_player, user, Load32(shown + kWeapon), 1u);
    }
    // The same body with the same weapon, or with another one that looks and is held like it: the arms may move on
    const bool isLikeBefore = Load32(before + kWeapon) == Load32(shown + kWeapon) || (Load32(before + kHolding) == Load32(shown + kHolding)
        && !isOtherLook);
    Call(ctx, base, first_person_start_weapon, user, hand, isComplete && isLikeBefore && !isOtherBody && !always ? 1u : 0u);
    if (mustGoOn)
        Set(kMustGoOn);
    if (always || isOtherLook)
        Call(ctx, base, first_person_update_bones, user, hand);
    return ctx.r3.u32;
})

// Is this the name of one of the menus that the game can open by itself?
//   In:  r3 name: the name's number
//   Out: r3 = 1 or 0
// (name unconfirmed)
H3_REPLACE_INT(824818D0, menu_name_is_known, {
    const uint32_t name = ctx.r3.u32;
    // The main menu and the one that START opens, with all their pages
    if (name != menu::kErrorOk && name != menu::kMainMenu && name != menu::kStartMenu && name != menu::kStartMenuGameCampaign
        && name != menu::kStartMenuGameMultiplayer && name != menu::kStartMenuGameEditor && name != menu::kStartMenuGameSavedFilm
        && name != menu::kStartMenuHq && name != menu::kStartMenuHqServiceRecord && name != menu::kStartMenuHqServiceRecordFileShare
            && name != menu::kStartMenuHqServiceRecordFileShareBungie && name != menu::kStartMenuHqServiceRecordFileShareChooseCategory
            && name != menu::kStartMenuHqServiceRecordFileShareChooseItem
        && name != menu::kStartMenuHqServiceRecordFileShareItemSelected && name != menu::kStartMenuHqScreenshots
            && name != menu::kStartMenuHqScreenshotsItemOptions && name != menu::kStartMenuHqTransfers
            && name != menu::kStartMenuHqTransfersItemSelected && name != menu::kStartMenuSettings
        && name != menu::kStartMenuSettingsControls && name != menu::kStartMenuSettingsControlsButton
            && name != menu::kStartMenuSettingsControlsThumbstick && name != menu::kStartMenuSettingsAppearance
            && name != menu::kStartMenuSettingsAppearanceModel && name != menu::kStartMenuSettingsAppearanceEmblem
        && name != menu::kStartMenuSettingsAppearanceColors && name != menu::kStartMenuSettingsVoice && name != menu::kStartMenuSettingsCamera
            // Screenshots, messages and questions
            && name != menu::kStartMenuSettingsDisplay && name != menu::kStartMenuSettingsFilmAutosave && name != menu::kScreenshotsViewer
        && name != menu::kScreenshotsFileSharePreviewer && name != menu::kGuiAlertNonblocking && name != menu::kGuiAlertToast
            && name != menu::kGuiAlertIngameFull && name != menu::kGuiAlertIngameSplit && name != menu::kGuiDialogTwoItems
        && name != menu::kGuiDialogFourItems && name != menu::kInProgress && name != menu::kInProgressMini && name != menu::kInProgressMiniMe
            && name != menu::kSpartanMilestoneDialog && name != menu::kSpartanRankDialog
        // The lobby, and what can be chosen there
        && name != menu::kCampaignSettings && name != menu::kCampaignSelectDifficulty && name != menu::kCampaignSelectLevel
            && name != menu::kPregameLobbyCampaign && name != menu::kPregameLobbyMatchmaking && name != menu::kPregameLobbyMultiplayer
        && name != menu::kPregameLobbyMapeditor && name != menu::kPregameLobbyTheater && name != menu::kPregameSwitchLobby
            && name != menu::kPregameSelection && name != menu::kPregameAdvancedOptionsMatchmaking && name != menu::kPostgameLobby
        && name != menu::kPlayerSelect && name != menu::kGameBrowser && name != menu::kBootBetrayer && name != menu::kBootBetrayerSplitscreen
            && name != menu::kMaximumPartySize && name != menu::kGameDetails
        // Laws and news, the points of a match, Forge, films and terminals
        && name != menu::kGameOptions && name != menu::kAlphaLegal && name != menu::kAlphaMotd && name != menu::kAlphaLockedDown
            && name != menu::kForgeLegal && name != menu::kCarnageReport
        && name != menu::kCarnageReportPlayerDetails && name != menu::kScoreboard && name != menu::kScoreboardHalf
            && name != menu::kScoreboardPlayerSelect && name != menu::kScoreboardPlayerSelectSplitscreen && name != menu::kMatchmakingSearching
        && name != menu::kMatchmakingMatchFound && name != menu::kSandboxBudgetScreen && name != menu::kSandboxBudgetScreenSplitscreen
            && name != menu::kSandboxObjectsMenu && name != menu::kSandboxObjectsMenuSplitscreen && name != menu::kSandboxObjectPropertiesPanel
        && name != menu::kSandboxObjectPropertiesPanelSplitscreen && name != menu::kObserverCameraListScreen
            && name != menu::kObserverCameraListSplitscreen && name != menu::kSavedFilmControlPad && name != menu::kSavedFilmTakeScreenshot
            && name != menu::kSavedFilmSnippet
        && name != menu::kTerminalScreen)
        return 0;
    return 1;
})

// Closes a screen. If it has an animation for this reason it plays that first, otherwise it is removed at once.
//   In:  r3 menus: all menus
//        r4 the screen
//        r5 reason: why it closes, 0 for no animation
// (name unconfirmed)
H3_REPLACE_INT(824820F8, menus_close_screen, {
    const uint32_t menus = ctx.r3.u32, screen = ctx.r4.u32, reason = ctx.r5.u32;
    GuestFrame frame(ctx, base, 32);
    // The screen may do it in its own way
    const uint32_t isHandled = CallMethod(ctx, base, screen, 188);
    uint32_t answer = isHandled;
    if (True(isHandled))
        return answer;
    if (reason != 0)
    {
        uint32_t animation = kNone;
        // Each reason has its own animation
        if (reason <= 6)
        {
            if (reason == 1)
                return Call(ctx, base, widget_start_animation, screen, 6u, kNone, 1u);
            if (reason == 2)
                return Call(ctx, base, widget_start_animation, screen, 8u, kNone, 1u);
            if (reason == 3)
                return Call(ctx, base, widget_start_animation, screen, 12u, kNone, 1u);
            if (reason == 4)
                return Call(ctx, base, widget_start_animation, screen, 13u, kNone, 1u);
            if (reason == 5)
                return Call(ctx, base, widget_start_animation, screen, 33u, kNone, 1u);
            animation = 35;
        }
        return Call(ctx, base, widget_start_animation, screen, animation, kNone, 1u);
    }
    // Without an animation
    return Call(ctx, base, menus_remove, menus, screen);
})

// How much memory the menus keep for messages.
//   Out: r3 = 0x7800 bytes
// (name unconfirmed)
H3_REPLACE_INT(82482A40, menu_get_message_room, {
    return 0x7800;
})

// Puts a message to the menus at the end of the list, so that the others come first. Only in the menus before a game.
//   In:  r3 the message
// (name unconfirmed)
H3_REPLACE_INT(82482C40, menu_messages_move_to_end, {
    const uint32_t message = ctx.r3.u32;
    if (!(TlsSlot(ctx, kGame) != 0 && Load8(TlsSlot(ctx, kGame) + 63520) != 0 && Load8(TlsSlot(ctx, kGame)) == 0
        && Load8(TlsSlot(ctx, kGame) + 1) != 0))
        return message;
    // The list: each node is {the next one, .., +8 the message}
    const uint32_t firstMessage = Load32(kMenuMessagesFirst);
    if (firstMessage == 0)
        return message;
    const uint32_t lastMessage = Load32(kMenuMessagesFree);
    // Look for it in the list
    for (uint32_t node = firstMessage; node != 0; node = Load32(node))
    {
        if (node == lastMessage)
            return message;
        const uint32_t messageNow = Load32(node + 8);
        if (messageNow != 0 && messageNow == message)
            return Call(ctx, base, menu_message_take_out_waiting, kMenuMessages, node);
    }
    return message;
})

// Lets go of all lists that a screen gets its lines from.
//   In:  r3 screen: the screen {.., +404 the lists, .., +532 how many}
// (name unconfirmed)
H3_REPLACE_INT(824853E8, screen_remove_lists, {
    const uint32_t screen = ctx.r3.u32;
    uint32_t answer = screen;
    GuestFrame frame(ctx, base, 48);
    if (int32_t(Load32(screen + 532)) > 0)
    {
        uint32_t index = 0;
        uint32_t at = screen + 404;
        do
        {
            const uint32_t list = Load32(at);
            answer = list;  // 0 when this place is empty
            if (list != 0)
            {
                CallMethod(ctx, base, list, 8);
                const uint32_t sameList = Load32(at);
                CallMethod(ctx, base, sameList, 0, 0u);
                answer = Call(ctx, base, menu_memory_free, sameList);
                // It is gone
                Store32(at, 0);
            }
            index = index + 1;
            at = at + 4;
        } while (int32_t(index) < int32_t(Load32(screen + 532)));
    }
    Store32(screen + 532, 0);
    return answer;
})

// Removes the parts of a screen that are on their way out. After each one it begins from the front, as the list has changed.
//   In:  r3 the screen
// (name unconfirmed)
H3_REPLACE_INT(82485D20, screen_remove_leaving_parts, {
    const uint32_t screen = ctx.r3.u32;
    GuestFrame frame(ctx, base, 32);
    uint32_t answer = 0;
    uint32_t again = 0;
    do
    {
        // +28 the first child, +40 the next one beside it
        const uint32_t firstPart = Call(ctx, base, triple_value_get, screen + 28);
        again = 0;
        answer = firstPart;
        if (firstPart != 0)
        {
            while (true)
            {
                // 8: it is leaving
                if (Load32(answer + 8) != 8)
                {
                    const uint32_t nextPart = Call(ctx, base, triple_value_get, answer + 40);
                    if (nextPart == 0)
                    {
                        answer = nextPart;
                        break;
                    }
                    answer = nextPart;
                    continue;
                }
                // Found one: take it away and begin again
                answer = Call(ctx, base, menus_remove, kMenus, answer);
                again = 1;
                break;
            }
        }
    } while (True(again));
    return answer;
})

// Gives a page its list with one line for each controller, and lights the line of the user whom the page belongs to.
//   In:  r3 the page: {.., +252 the list that is lit first, +256 its line, .., +404 its lists, .., +6792 this list, +6796 the user, or -1}
//   Out: r3 = 1 if the list could be made
// (name unconfirmed)
H3_REPLACE_INT(82488DF8, screen_make_controller_list, {
    constexpr uint32_t kListFunctions = 0x8204E8C8, kListSize = 432, kFill = 112;
    // in the list: {the controller, +4 the kind of entry}
    constexpr uint32_t kEntryCount = 268, kEntries = 272, kEntrySize = 8, kMostEntries = 20;
    constexpr uint32_t kLitList = 252, kLitLine = 256, kControllerList = 6792, kUser = 6796, kIsController = 2;  // in the page
    const uint32_t page = ctx.r3.u32;
    GuestFrame frame(ctx, base, 48);
    Call(ctx, base, screen_make_lists, page);
    // An empty list. Without memory there is none
    const uint32_t list = Call(ctx, base, menu_memory_allocate, kListSize);
    if (list != 0)
    {
        Store32(list + 4, 0);
        Store32(list + 264, 0);
        Store32(list, kListFunctions);
        Store32(list + kEntryCount, 0);
        for (uint32_t i = 0; i < kMostEntries; ++i)
        {
            Store32(list + kEntries + i * kEntrySize, kNone);
            Store32(list + kEntries + i * kEntrySize + 4, kIsController);
        }
    }
    Store32(page + kControllerList, list);
    if (list == 0)
        return 0;
    // Fill it, and give it to the page if that worked
    const uint32_t user = Load32(page + kUser);
    const uint32_t controller = user != kNone ? Load32(TlsSlot(ctx, tls::kPlayerMappingGlobals) + (user + 46) * 4) : kNone;
    const uint32_t isFilled = CallMethod(ctx, base, list, kFill, menu::kCameraListDatasource, controller);
    const uint32_t result = menu_pages::KeepList(ctx, base, page, Load32(page + kControllerList), isFilled);
    if (!True(isFilled) || controller == kNone)
        return result;
    // Light the line of the user's controller
    uint32_t lit = kNone;
    const uint32_t listNow = Load32(page + kControllerList);
    for (uint32_t i = 0; int32_t(i) < int32_t(Load32(listNow + kEntryCount)) && lit == kNone; ++i)
        if (const uint32_t entry = listNow + kEntries + i * kEntrySize; Load32(entry) == controller && Load32(entry + 4) == kIsController)
            lit = i;
    Store32(page + kLitLine, lit);
    Store32(page + kLitList, menu::kCameraList);
    return isFilled;
})

// Makes a part of a menu that shows text.
//   Out: r3 = the new part, or 0 when there is no memory
H3_REPLACE_INT(8248ADE8, text_widget_new, {
    GuestFrame frame(ctx, base, 16);
    const uint32_t memory = Call(ctx, base, menu_memory_allocate, 288u);
    if (memory != 0)
        return Call(ctx, base, text_widget_create, memory);
    return 0;
})

// Makes a part of a menu that shows a list.
//   Out: r3 = the new part, or 0 when there is no memory
H3_REPLACE_INT(8248AF38, list_widget_new, {
    GuestFrame frame(ctx, base, 16);
    const uint32_t memory = Call(ctx, base, menu_memory_allocate, 320u);
    if (memory != 0)
        return Call(ctx, base, list_widget_initialize, memory);
    return 0;
})

// Makes a part of a menu that is a button.
//   Out: r3 = the new part, or 0 when there is no memory
H3_REPLACE_INT(8248AF88, button_widget_new, {
    GuestFrame frame(ctx, base, 16);
    const uint32_t memory = Call(ctx, base, menu_memory_allocate, 264u);
    if (memory != 0)
        return Call(ctx, base, button_widget_initialize, memory);
    return 0;
})

// Puts a new part into another part of a menu, behind those that are there already.
//   In:  r3 parent: the part that gets it
//        r4 child: the new part
// (name unconfirmed)
H3_REPLACE_INT(8248BBC0, widget_add_child, {
    const uint32_t parent = ctx.r3.u32, child = ctx.r4.u32;
    GuestFrame frame(ctx, base, 48);
    const uint32_t firstChildAt = parent + 28;
    const uint32_t firstChild = Call(ctx, base, triple_value_get, firstChildAt);
    uint32_t backLinkAt = firstChildAt;
    uint32_t before = 0;
    // The children of a part form a chain: {.., +16 the parent, .., +28 the first child, .., +40 the next one, +52 the one before}
    if (firstChild == 0)
        before = child;
    else
    {
        const uint32_t childNow = Call(ctx, base, triple_value_get, firstChildAt);
        const uint32_t nextAt = childNow + 40;
        const uint32_t second = Call(ctx, base, triple_value_get, nextAt);
        if (second == 0)
            before = childNow;
        else
        {
            uint32_t nextAtNow = nextAt;
            // Go to the last one
            while (true)
            {
                const uint32_t lastSoFar = Call(ctx, base, triple_value_get, nextAtNow);
                const uint32_t nextAtToo = lastSoFar + 40;
                const uint32_t after = Call(ctx, base, triple_value_get, nextAtToo);
                nextAtNow = nextAtToo;
                before = lastSoFar;
                if (after == 0)
                    break;
            }
        }
        Call(ctx, base, triple_reset, before + 40, child);
        backLinkAt = child + 52;
    }
    Call(ctx, base, triple_reset, backLinkAt, before);
    // The child knows whom it belongs to
    return Call(ctx, base, triple_reset, child + 16, parent);
})

// A list in a menu forgets which lines stand where.
//   In:  r3 the list
// (name unconfirmed)
H3_REPLACE_INT(824E1AF8, list_widget_forget_places, {
    const uint32_t list = ctx.r3.u32;
    return Call(ctx, base, menu_forget_places, list);
})

// Hands a call for a button on to the text in it: the function at 64 of the text.
//   In:  r3 the button
//        r4 second: the rest is only handed on
// (name unconfirmed)
H3_REPLACE_INT(824E7890, button_widget_call_text_64, {
    const uint32_t button = ctx.r3.u32, second = ctx.r4.u32;
    GuestFrame frame(ctx, base, 16);
    const uint32_t textChild = Call(ctx, base, widget_find_own_screen, button);
    return CallMethod(ctx, base, textChild, 64, second);
})

// Hands a call for a button on to the text in it: the function at 68 of the text.
//   In:  r3 the button
//        r4 second: the rest is only handed on
// (name unconfirmed)
H3_REPLACE_INT(824E78D0, button_widget_call_text_68, {
    const uint32_t button = ctx.r3.u32, second = ctx.r4.u32;
    GuestFrame frame(ctx, base, 16);
    const uint32_t textChild = Call(ctx, base, widget_find_own_screen, button);
    return CallMethod(ctx, base, textChild, 68, second);
})

// Hands a call for a button on to the text in it: the function at 80 of the text.
//   In:  r3 the button
//        r4 second: the rest is only handed on
// (name unconfirmed)
H3_REPLACE_INT(824E7990, button_widget_call_text_80, {
    const uint32_t button = ctx.r3.u32, second = ctx.r4.u32;
    GuestFrame frame(ctx, base, 16);
    const uint32_t textChild = Call(ctx, base, widget_find_own_screen, button);
    return CallMethod(ctx, base, textChild, 80, second);
})

// Writes how far the group's session has come with its work, 0 to 100, for a text in the menus.
//   In:  r4 text: where to write
//        r5 size: its size in letters
//   Out: r3 = 1 if there was something to write
// (name unconfirmed)
H3_REPLACE_INT(824F33E0, menu_print_session_progress, {
    constexpr uint32_t kNumberAsText = 0x82000C80, kZeroText = 0x820503AC;
    const uint32_t text = ctx.r4.u32, size = ctx.r5.u32;
    GuestFrame frame(ctx, base, 64);
    const uint32_t isInSession = Call(ctx, base, session_is_active);
    if (!True(isInSession))
        return 0;
    uint32_t session = 0;
    uint32_t hasSession = 0;
    // Is there a session of the group?
    if (Load8(kLifeCycle) != 0)
    {
        const uint32_t groupSession = Load32(kPartySession);
        if (Load32(groupSession + 424440) != 0)
        {
            session = groupSession;
            hasSession = 1;
        }
    }
    if (!True(hasSession))
        return 0;
    const uint32_t state = Load32(session + 424440);
    const uint32_t isRunning = state < 4 || state >= 10 ? 0u : 1u;
    // Only while it runs, and only if it has set this value (kind 13)
    if (!True(isRunning) || (Load32(session + 415592) & 1) == 0 || Load32(session + 415600) != 13)
        return 0;
    const uint32_t percent = Load16(session + 415606);
    // Not more than 100, whatever it says
    if (percent == kNone)
        return 0;
    if (percent == 0)
    {
        Call(ctx, base, wide_text_print, text, size, kZeroText);
        return 1;
    }
    Call(ctx, base, wide_text_print, text, size, kNumberAsText, std::min(percent, 100u));
    return 1;
})

// Gives the table of the scripts that AI characters follow its memory after the state of the game was loaded.
//   In:  r3 the table
//   Out: r3 = the address of its slot
// (name unconfirmed)
H3_REPLACE_INT(824FB848, scripts_connect, {
    const uint32_t table = ctx.r3.u32;
    const uint32_t place = tls::kCommandScripts + Load32(ctx.r13.u32);
    Call(ctx, base, data_array_connect, place, table);
    return place;
})

// Empties a step of an AI character's plan.
//   In:  r6 the step, 36 bytes
// (name unconfirmed)
H3_REPLACE_INT(824FCF80, plan_step_clear, {
    const uint32_t step = ctx.r6.u32;
    SetToZero(step, 36);
    Store16(step, kNone);
    Store16(step + 4, kNone);
    return kNone;
})

// Begins a step of an AI character's plan, after ending the one before it.
//   In:  r3 actor: the character
//        r4 script: handed on to the step's function
//        r5 order: what to do: {which kind of step (byte), ..}
//        r6 state: the state of the step: {kind, .., +4 how far it is}
//        r7 extra: handed on
//   Out: r3 = how far it is: 1 it goes on, 2 it is done
// (name unconfirmed)
H3_REPLACE_INT(824FCFB0, actor_plan_step_begin, {
    const uint32_t actor = ctx.r3.u32, script = ctx.r4.u32, order = ctx.r5.u32, state = ctx.r6.u32, extra = ctx.r7.u32;
    GuestFrame frame(ctx, base, 64);
    const uint32_t kind = Load8(order);
    const uint32_t functions = Load32(kPlanStepKinds + (Signed8(kind) << 2));
    // A character of this kind can't do such a step
    if (Load8(Actor(ctx, actor) + 7) != 0 && (uint32_t(Load8(kPlanStepTraits + Signed8(kind) * 12))) == 0)
        return 1;
    // End the one before
    if (Load16(state + 4) == 2)
        Call(ctx, base, actor_plan_step_end, actor, script, 0u, state, extra);
    SetToZero(state, 36);
    Store16(state, kNone);
    Store16(state + 4, kNone);
    Store16(state, Signed8(Load8(order)));
    const uint32_t beginFunction = Load32(functions);
    // The step's own function
    if (beginFunction != 0)
    {
        const uint32_t isOver = CallIndirect(ctx, base, beginFunction, actor, script, order, state, extra);
        const uint32_t howFar = (uint32_t(uint8_t(isOver)) != 0 ? 1u : 0u) + 1;
        Store16(state + 4, howFar);
        return howFar;
    }
    Store16(state + 4, 2);
    return 2;
})

// Ends a step of an AI character's plan with the step's own function for that.
//   In:  r3 actor: the character
//        r4 script: handed on
//        r6 state: the state of the step
//        r7 extra: the rest is handed on
// (name unconfirmed)
H3_REPLACE_INT(824FD1B0, actor_plan_step_end, {
    const uint32_t actor = ctx.r3.u32, script = ctx.r4.u32, state = ctx.r6.u32, extra = ctx.r7.u32;
    GuestFrame frame(ctx, base, 16);
    // There are 29 kinds of steps; each has {the function to begin, .., +8 the one to end}
    const uint32_t kind = SignedShort(state);
    if (int32_t(kind) >= 0 && int32_t(kind) < 29)
    {
        const uint32_t endFunction = Load32(Load32(kPlanStepKinds + (kind << 2)) + 8);
        if (endFunction != 0)
            CallIndirect(ctx, base, endFunction, actor, script, state, extra);
    }
    Store16(state + 4, 0);
    return 0;
})

// Gives the table of the AI characters its memory after the state of the game was loaded.
//   In:  r3 the table
//   Out: r3 = the address of its slot
// (name unconfirmed)
H3_REPLACE_INT(824FD5F8, actors_connect, {
    const uint32_t table = ctx.r3.u32;
    const uint32_t place = tls::kActors + Load32(ctx.r13.u32);
    Call(ctx, base, data_array_connect, place, table);
    return place;
})

// Finds the body of the first AI character that a script's name for some of them stands for.
//   In:  r3 who: the reference to a squad, a group or one character
//   Out: r3 = the body, or kNone
H3_REPLACE_INT(82506BF8, ai_reference_get_first_body, {
    const uint32_t who = ctx.r3.u32;
    GuestFrame frame(ctx, base, 80);
    if (who == kNone)
        return kNone;
    Call(ctx, base, ai_reference_search_begin, who, frame.Address(0));
    const uint32_t firstActor = Call(ctx, base, squad_actors_iterator_next, frame.Address(0));
    // Only the first one that is found
    if (firstActor != 0)
        return Load32(firstActor + 20);
    return kNone;
})

// Lets a flock of small animals appear, by its name. The level's designers place it; a script starts it.
//   In:  r3 name: its name
//   Out: r3 = 1 if it worked
H3_REPLACE_INT(8250AE30, flock_create, {
    const uint32_t name = ctx.r3.u32;
    const uint32_t scenarioTag = Load32(kScenario);
    const uint32_t flockCount = Load32(scenarioTag + 1548);
    uint32_t flock = kNone;
    if (int32_t(flockCount) > 0)
    {
        const uint32_t flocks = Load32(scenarioTag + 1552);
        uint32_t index = 0;
        uint32_t indexNow = 0;
        do
        {
            // Look for the name
            if (Load32(index * 72 + flocks) == name)
            {
                flock = indexNow;
                break;
            }
            const uint32_t nextIndex = index + 1;
            indexNow = Signed16(nextIndex);
            index = Signed16(nextIndex);
        } while (int32_t(indexNow) < int32_t(flockCount));
    }
    if (int16_t(flock) == -1)
        return 0;
    // +6: in which part of the level it is. That part has to be loaded
    const uint32_t partOfLevel = SignedShort(Signed16(flock) * 72 + Load32(scenarioTag + 1552) + 6);
    if (!(partOfLevel > 15 || (ShiftBit(partOfLevel) & Load32(kActiveParts)) == 0))
        return Call(ctx, base, flock_new, Signed16(flock));
    return 0;
})

// Gives the table of the squads' objectives its memory after the state of the game was loaded.
//   In:  r3 the table
//   Out: r3 = the address of its slot
// (name unconfirmed)
H3_REPLACE_INT(8250D000, objectives_connect, {
    const uint32_t table = ctx.r3.u32;
    const uint32_t place = tls::kObjectives + Load32(ctx.r13.u32);
    Call(ctx, base, data_array_connect, place, table);
    return place;
})

// Gives the table of the lines that are being spoken its memory after the state of the game was loaded.
//   In:  r3 the table
//   Out: r3 = the address of its slot
// (name unconfirmed)
H3_REPLACE_INT(8251E398, spoken_lines_connect, {
    const uint32_t table = ctx.r3.u32;
    const uint32_t place = tls::kSpokenLines + Load32(ctx.r13.u32);
    Call(ctx, base, data_array_connect, place, table);
    return place;
})

// Lets a character say a line, and stops its team from saying the same again for some time.
//   In:  r3 dialogue: the list of all lines
//        r4 extra: handed on
//        r5 speech: what to say: {which line, .., +4 who, +8 .., +12 .., +20 .., +36 more about it}
//        r6 spokenAt: where to put the spoken line, or 0
//   Out: r3 = 1 if somebody says it
// (name unconfirmed)
H3_REPLACE_INT(825205D0, speech_say_and_start_timer, {
    const uint32_t dialogue = ctx.r3.u32, extra = ctx.r4.u32, speech = ctx.r5.u32, spokenAt = ctx.r6.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 144);
    Store16(frame.Address(16), 0);
    // Begin with everything 0
    Call(ctx, base, memory_fill, frame.Address(18), 0u, 30u);
    const uint32_t speaker = Load32(speech + 4);
    const uint32_t now = Load32(TlsSlot(ctx, kGameTime) + 12);
    const uint32_t forTeam = Call(ctx, base, vocalization_timers_get_for_team, Signed16(Load32(Data(ctx, speaker) + 376)));
    if (spokenAt != 0)
        Store32(spokenAt, kNone);
    // What the line is about: {which kind, +4 whom, +8 24 bytes more}
    Store32(frame.Address(16), 0);
    Store32(frame.Address(20), 0);
    Store32(frame.Address(24), 0);
    Store32(frame.Address(28), 0);
    Store32(frame.Address(32), 0);
    Store32(frame.Address(36), 0);
    Store32(frame.Address(40), 0);
    Store32(frame.Address(44), 0);
    Store16(frame.Address(16), Load16(speech + 20));
    Store32(frame.Address(20), Load32(speech + 8));
    Copy(frame.Address(24), speech + 36, 24);
    // Say it
    const uint32_t newSpeech = Call(ctx, base, speech_new, speech + 20, speaker, uint32_t(Load16(speech)), Load32(speech + 12), extra,
        Load32(speech + 24), frame.Address(16));
    uint32_t answer = 0;
    if (newSpeech != kNone)
    {
        if (spokenAt != 0)
            Store32(spokenAt, newSpeech);
        answer = 1;
    }
    if (!True(answer))
        return answer;
    const uint32_t line = SignedShort(speech);
    const uint32_t lines = Load32(dialogue + 20);
    const uint32_t ticksPerSecond = SignedShort(TlsSlot(ctx, kGameTime) + 4);
    // How long the team doesn't say it again
    const double silence = Real(line * 92 + lines + 44);
    const double half = Real(kHalf);
    Store32((line << 2) + forTeam, (ToWhole(Single(silence * ToReal(ticksPerSecond) + half))) + now);
    return answer;
})

// Belongs a kind of line to those that a character may say even if it says nothing else now?
//   In:  r3 the kind
//   Out: r3 = 1 or 0
// (name unconfirmed)
H3_REPLACE_INT(825211A0, speech_kind_is_always_allowed, {
    const uint32_t kind = ctx.r3.u32;
    const uint32_t place = Signed16(kind) - 62;
    if (place > 44)
        return 0;
    return place == 0 || place == 1 || place == 2 || place == 23 || place == 24 || place == 28 || place == 29 || place == 30 || place == 43
        || place == 44 ? 1 : 0;
})

// Can a line that waits still be said? Not if it is too late, if the speaker is dead or has something more important to say, or if the one
// whom it is about is gone.
//   In:  r3 all lines that there are: {.., +20 their definitions}
//        r4 the line that waits
//        r5 where to put 1 if it can be forgotten, or 0
//   Out: r3 = 1 if it can be said
// (name unconfirmed)
H3_REPLACE_INT(82523DD8, speech_may_begin, {
    constexpr uint32_t kDefinitionSize = 92, kSpokenSize = 92, kClumpSize = 264;
    const uint32_t definitions = Load32(ctx.r3.u32 + 20), spoken = ctx.r4.u32, forgetAt = ctx.r5.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 32);
    // {.., +2 which line, +4 who says it, .., +16 since when it waits, .., +36 the conversation that it belongs to, or 0, +40 what it is about,
    // one of h3::native::speech, .., +44 whom, .., +48 it can be forgotten if it can't be said}
    const uint32_t line = TlsElement(ctx, tls::kSpokenLines, spoken, kSpokenSize);
    const uint32_t definition = definitions + SignedShort(line + 2) * kDefinitionSize;
    if (forgetAt != 0)
        Store8(forgetAt, 0);
    const auto CanBeSaid = [&] {
        // May the characters talk at all, and is there no pause at the moment?
        const uint32_t talk = TlsSlot(ctx, tls::kAiGlobals) + 32;
        if (Load8(talk) == 0 || Short(talk + 2) > 0)
            return false;
        // Too late?
        const uint32_t time = TlsSlot(ctx, kGameTime);
        const uint32_t mostTicks = ToWhole(Single(ToReal(SignedShort(time + 4)) * Real(definition + 28) + Real(kHalf)));
        if (int32_t(Load32(time + 12) - Load32(line + 16)) > int32_t(mostTicks))
            return false;
        const uint32_t speaker = Data(ctx, Load32(line + 4));
        if (IsDead(speaker))
            return false;
        // A player may say it at any time
        if (Load32(speaker + 364) == kNone)
            return true;
        const uint32_t actor = Actor(ctx, Load32(speaker + 364));
        if (Short(actor + 770) > Short(definition + 18))
            return false;
        // Does the group around the speaker still have the same conversation?
        if (const uint32_t conversation = Load32(line + 36); conversation != 0)
        {
            const uint32_t clump = Load32(actor + 108);
            if (clump == kNone || Load32(TlsElement(ctx, kActorSquads, clump, kClumpSize) + 84) != conversation)
                return false;
        }
        // What is said to somebody only makes sense while they are alive
        switch (Load16(line + 40))
        {
        case speech::kCurses:
        case speech::kThreatens:
        case speech::kAttacks:
        case speech::kPlayerIsTraitor:
        case speech::kForgivesPlayer:
        case speech::kFloodGetsUp:
        case 83:  // not known: nobody has a line for it
        {
            const uint32_t whom = Load32(line + 44);
            if (whom == kNone)
                return true;
            const uint32_t data = Call(ctx, base, object_try_and_get_and_verify_type, whom, kNone);
            return data != 0 && !IsDead(data);
        }
        }
        return true;
    };
    if (CanBeSaid())
        return 1;
    if (forgetAt != 0)
        Store8(forgetAt, Load32(line + 48) != 0 ? 1u : 0u);
    return 0;
})

// Checks whether a character that goes somewhere has arrived.
//   In:  r3 actor: the character
//   Out: r3 = kNone when it is there, -2 while it goes on
// (name unconfirmed)
H3_REPLACE_INT(8252AC98, behavior_go_to_check, {
    const uint32_t actor = ctx.r3.u32;
    if (Load16(Actor(ctx, actor) + 1828) != 2)
        return behaviors::kGoOn;
    return behaviors::kIsOver;
})

// Chooses where a character goes: to an object, to someone whom it knows, to its enemy or to a place.
//   In:  r3 actorHandle: the character
//        r4 state: the state of the behavior: {.., +12 it wants to go, +13 what to, +16 the object or the place, +36 how near}
//   Out: r3 = 1 if it is on its way
// (name unconfirmed)
H3_REPLACE_INT(8252ACD0, behavior_go_to_decide, {
    const uint32_t actorHandle = ctx.r3.u32, state = ctx.r4.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 192);
    if (Load8(state + 12) != 1)
        return 0;
    const uint32_t actor = Actor(ctx, actorHandle);
    if (Load8(actor + 60) == 0)
        return 1;
    // An empty destination
    Store16(frame.Address(34), 0);
    Store32(frame.Address(116), 0);
    Store32(frame.Address(120), 0);
    Store32(frame.Address(124), 0);
    Store32(frame.Address(128), 0);
    Store32(frame.Address(132), 0);
    Call(ctx, base, memory_fill, frame.Address(88), 0u, 48u);
    SetToZero(frame.Address(32), 104);
    Call(ctx, base, destination_initialize, frame.Address(32));
    const uint32_t goalKind = Load8(state + 13);
    switch (Signed8(goalKind))
    {
    case 0:
    {
        // To an object
        Call(ctx, base, object_get_ai_place, Load32(state + 16), frame.Address(0), frame.Address(16));
        const uint32_t isValid = Call(ctx, base, pathfinding_sector_reference_valid, frame.Address(0));
        if (True(isValid))
        {
            Call(ctx, base, path_point_record_initialize, frame.Address(32), frame.Address(16), frame.Address(0));
            Store32(frame.Address(56), Load32(state + 16));
        }
        break;
    }
    case 1:
        // To someone whom it knows
        Call(ctx, base, prop_reference_record_initialize, frame.Address(32), Load32(state + 16));
        break;
    case 2:
        // To its enemy
        Call(ctx, base, prop_reference_record_initialize, frame.Address(32), Load32(actor + 1196));
        break;
    case 3:
    {
        // To a place
        const uint32_t pointReference = state + 32;
        const uint32_t isValidPoint = Call(ctx, base, pathfinding_sector_reference_valid, pointReference);
        if (True(isValidPoint))
            Call(ctx, base, path_point_record_initialize, frame.Address(32), state + 16, pointReference);
        break;
    }
    case 4:
    case 5:
    case 6:
    case 7:
        if (Signed8(goalKind) != 4 && Signed8(goalKind) != 5 && Signed8(goalKind) != 6 && Short(actor + 1220) > 0)
        {
            // 7: to another one whom it knows. What +1236 stands for isn't known
            const uint32_t otherKnown = Load32(actor + 1236);
            if (otherKnown != kNone)
                Call(ctx, base, prop_reference_record_initialize, frame.Address(32), otherKnown);
        }
        break;
    }
    if (Load16(frame.Address(32)) == 0)
        return 0;
    const double nearness = Real(state + 36);
    // It needn't go all the way
    if (nearness > Real(kZero))
        StoreFloat(frame.Address(68), nearness);
    return Call(ctx, base, actor_set_destination, actorHandle, frame.Address(32), 0u);
})

// If a character is the last one of its kind in its clump, it goes berserk.
//   In:  r3 actorHandle: the character
//   Out: r3 = kNone: this isn't a behavior that goes on
// (name unconfirmed)
H3_REPLACE_INT(8252C160, impulse_last_man_berserk, {
    const uint32_t actorHandle = ctx.r3.u32;
    GuestFrame frame(ctx, base, 16);
    const uint32_t actor = Actor(ctx, actorHandle);
    const uint32_t clump = Load32(actor + 108);
    if (clump == kNone)
        return kNone;
    // Go through the clump: +32 its first member, +112 of a character the next one
    uint32_t otherHandle = Load32(TlsElement(ctx, kActorSquads, clump, 264) + 32);
    uint32_t hasOther = 0;
    while (true)
    {
        if (otherHandle == kNone)
            break;
        const uint32_t other = Actor(ctx, otherHandle);
        // Is there another one of the same kind?
        if (other == actor || Load16(other + 4) != uint32_t(Load16(actor + 4)))
        {
            otherHandle = Load32(other + 112);
            continue;
        }
        hasOther = 1;
        break;
    }
    if (!True(hasOther))
        Call(ctx, base, actor_switch_berserk_weapon, actorHandle, 1u, 0u);
    return kNone;
})

// Does a character want to take cover? Yes if it has an enemy and is the kind of character that can do it.
//   In:  r3 actorHandle: the character
//   Out: r3 = 3 if it does, 0 if not
// (name unconfirmed)
H3_REPLACE_INT(82530AA8, behavior_cover_wants, {
    const uint32_t actorHandle = ctx.r3.u32;
    const uint32_t actor = Actor(ctx, actorHandle);
    if (Load32(actor + 1196) == kNone)
        return 0;
    if (Load8(actor + 7) != 0)
        return 0;
    return 3;
})

// Does a character want to go and look for an enemy whom it has lost? It needs to remember where the enemy was.
//   In:  r3 actorHandle: the character
//   Out: r3 = 3 if it does, 0 if not
// (name unconfirmed)
H3_REPLACE_INT(82536DA8, behavior_investigate_wants, {
    const uint32_t actorHandle = ctx.r3.u32;
    const uint32_t actor = Actor(ctx, actorHandle);
    // Not for small ones that move as a swarm
    if (Load8(actor + 7) != 0)
        return 0;
    const uint32_t enemy = Load32(actor + 1196);
    if (enemy == kNone)
        return 0;
    const uint32_t known = TlsElement(ctx, kProps, enemy, 60);
    // It must remember where the enemy was
    const uint32_t tracked = Load32(known + 20);
    if (tracked == kNone)
        return 0;
    const uint32_t tracking = TlsElement(ctx, kTrackings, tracked, 256);
    if (tracking == 0)
        return 0;
    // Only if it doesn't perceive the enemy well enough any more. (3 is one of the steps of +28; their names aren't known)
    if (int8_t(uint32_t(Load8(known + 28))) < 3)
        return 0;
    return 3;
})

// May a character that patrols go on to the next point? It has to end the script for this point first, if there is one.
//   In:  r3 actor: the character
//        r4 state: the state of the patrol: {.., +40 (2 bytes) it stays, .., +58 bits, +60 the script}
//   Out: r3 = 1 if it can go on
// (name unconfirmed)
H3_REPLACE_INT(82537FB0, patrol_step_is_over, {
    const uint32_t actor = ctx.r3.u32, state = ctx.r4.u32;
    GuestFrame frame(ctx, base, 32);
    const uint32_t script = SignedShort(state + 60);
    uint32_t yes = 1;
    if (script != kNone)
    {
        // Bit 3: the script has begun. Is it over?
        if ((uint32_t(Load16(state + 58)) & 8) != 0)
        {
            const uint32_t result = Call(ctx, base, cs_command_script_running, (actor & 0x1FFFFFFF) | 0x60000000, script);
            if (!True(result))
            {
                return Load16(state + 40) != 0 ? 0 : 1;
            }
        }
        // It runs, or it has yet to begin
        yes = 0;
    }
    return !True(yes) || Load16(state + 40) != 0 ? 0 : 1;
})

// Does a character want to go on shooting at a dead enemy? Only if its weapon is exact, and the enemy has just died.
//   In:  r3 actor: the character
//   Out: r3 = 3 if it does, 0 if not
// (name unconfirmed)
H3_REPLACE_INT(825384D0, behavior_shoot_corpse_wants, {
    constexpr uint32_t kExactEnough = 0x82022514;  // 0.6
    const uint32_t actor = ctx.r3.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 32);
    const uint32_t currentWeaponProperties = Call(ctx, base, actor_get_current_weapon_properties, actor);
    if (currentWeaponProperties == 0)
        return 0;
    // +24 of the weapon's description: how exact it is; it must be below 0.6
    if (!(Real(currentWeaponProperties + 24) < Real(kExactEnough)))
        return 0;
    const uint32_t enemy = Load32(Actor(ctx, actor) + 1196);
    if (enemy == kNone)
        return 0;
    const uint32_t known = TlsElement(ctx, kProps, enemy, 60);
    // 6: it knows that this enemy is dead
    if (Load8(known + 2) != 6)
        return 0;
    // Bit 0 of the body: somebody has done this already, or it lies too long. (What it says exactly isn't known)
    if ((uint32_t(Load8(Data(ctx, Load32(known + 16)) + 187)) & 1) != 0)
        return 0;
    return 3;
})

// Counts the other characters of a clump that are in the behavior 56 because of the same enemy, and lets them do something together.
//   In:  r3 actorHandle: the character that asks
//        r4 with: what they do together
//   Out: r3 = how many
// (name unconfirmed)
H3_REPLACE_INT(8253BB50, clump_count_others_following, {
    const uint32_t actorHandle = ctx.r3.u32, with = ctx.r4.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 96);
    const uint32_t actor = Actor(ctx, actorHandle);
    const uint32_t clump = Load32(actor + 108);
    uint32_t answer = 0;
    if (clump != kNone)
    {
        const uint32_t enemy = Load32(actor + 1196);
        if (enemy != kNone)
        {
            const double one = Real(kOne);
            uint32_t otherHandle = Load32(TlsElement(ctx, kActorSquads, clump, 264) + 32);
            while (true)
            {
                // Everyone in the clump
                if (otherHandle == kNone)
                    break;
                const uint32_t other = Actor(ctx, otherHandle);
                const uint32_t next = Load32(other + 112);
                // +820: is it able to fight?
                if (other == actor || Load8(other + 820) == 0)
                {
                    otherHandle = next;
                    continue;
                }
                // Its memory of that behavior
                const uint32_t behaviorDepth = Call(ctx, base, actor_find_behavior_depth, otherHandle, 56u);
                if (int16_t(behaviorDepth) == -1 || int16_t(behaviorDepth) < 0 || int16_t(behaviorDepth) >= 8)
                {
                    otherHandle = next;
                    continue;
                }
                const uint32_t memoryOffset = SignedShort(((Signed16(behaviorDepth) + 314) << 1) + other);
                const uint32_t memoryAt = memoryOffset + other;
                // Do both mean the same enemy?
                const uint32_t theirEnemy = Load32(memoryAt + 160);
                if (theirEnemy == kNone)
                {
                    otherHandle = next;
                    continue;
                }
                const uint32_t theirKnown = Call(ctx, base, datum_try_and_get, TlsSlot(ctx, kProps), theirEnemy);
                if (theirKnown == 0 || Load32(TlsElement(ctx, kProps, enemy, 60) + 16) != Load32(theirKnown + 16))
                {
                    otherHandle = next;
                    continue;
                }
                ctx.f1.f64 = one;
                // It takes part
                const uint32_t isInvited = Call(ctx, base, joint_invite_actor, actorHandle, otherHandle, with);
                if (!True(isInvited))
                {
                    otherHandle = next;
                    continue;
                }
                answer = Signed16(answer + 1);
                otherHandle = next;
            }
        }
    }
    return answer;
})

// Does a character want to shoot at the place where its enemy disappeared? Yes if the enemy can't be far from there.
//   In:  r3 actorHandle: the character
//   Out: r3 = 3 if it does, 0 if not
// (name unconfirmed)
H3_REPLACE_INT(8253CDF8, behavior_suppressing_fire_wants, {
    constexpr uint32_t kNear = 0x820242D4, kNearSeated = 0x820397E4;
    const uint32_t actorHandle = ctx.r3.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 16);
    const uint32_t actor = Actor(ctx, actorHandle);
    const uint32_t enemy = Load32(actor + 1196);
    // Without an enemy there is nothing to shoot at.
    if (enemy == kNone)
        return 0;
    const uint32_t known = TlsElement(ctx, kProps, enemy, 60);
    const uint32_t tracked = Load32(known + 20);
    if (tracked == kNone)
        return 0;
    const uint32_t tracking = TlsElement(ctx, kTrackings, tracked, 256);
    if (tracking != 0)
    {
        // How it knows about the enemy: 3 is needed, or for one who sits in something anything but 2
        const uint32_t perception = SignedShort(tracking + 124);
        if (perception != 3)
        {
            if (Load8(actor + 901) == 0)
                return 0;
            if (perception == 2)
                return 0;
        }
        const uint32_t place = Call(ctx, base, prop_reference_position, known);
        // How near it must be depends on where the character sits
        if (Load8(actor + 901) != 0)
        {
            const double reach = Real(kNearSeated);
            Call(ctx, base, ai_point_distance_squared, place + 76, tracking + 140);
            const double distanceSquared = ctx.f1.f64;
            if (Single(std::sqrt(distanceSquared)) < reach)
                return 3;
            return 0;
        }
        const double reachOnFoot = Real(kNear);
        Call(ctx, base, ai_point_distance_squared, place + 76, tracking + 140);
        const double distanceSquaredToo = ctx.f1.f64;
        if (Single(std::sqrt(distanceSquaredToo)) < reachOnFoot)
            return 3;
    }
    return 0;
})

// A character in a vehicle with a crew may patrol with it while it fights.
//   In:  r3 actor: the character
//   Out: r3 = 137 (patrol), the behavior for that, or kNone
// (name unconfirmed)
H3_REPLACE_INT(8253DD60, impulse_vehicle_engage_patrol, {
    const uint32_t actor = ctx.r3.u32;
    GuestFrame frame(ctx, base, 32);
    const uint32_t isManned = Call(ctx, base, vehicle_is_manned, actor);
    if (!True(isManned))
        return kNone;
    // +1352: which posture or place it has in the vehicle; only with 1 it may patrol. (The number itself doesn't matter)
    const uint32_t pointKinds = Load16(Actor(ctx, actor) + 1352) == 1 ? 3 : 0;
    if (int16_t(pointKinds) > 0)
        return behaviors::kPatrol;
    return kNone;
})

// Lets a character take part in what others do together, behavior 79. If it already takes part more than once it leaves the others, and
// if there is nothing yet it begins it.
//   In:  r3 actor: the character
//        r4 state: the state of its behavior
//   Out: r3 = what they do together, or kNone
// (name unconfirmed)
H3_REPLACE_INT(82542CA0, actor_join_or_begin_ambush, {
    const uint32_t actor = ctx.r3.u32, state = ctx.r4.u32;
    GuestFrame frame(ctx, base, 64);
    // Go through all that it takes part in, but only the kind 79
    Store16(frame.Address(6), 79);
    Store32(frame.Address(0), actor);
    Store8(frame.Address(8), 0);
    Store16(frame.Address(4), kNone);
    const uint32_t firstPart = Call(ctx, base, actor_slot_iterator_next, frame.Address(0));
    uint32_t answer = 0;
    uint32_t isIn = 0;
    if (firstPart == 0)
    {
        const uint32_t newJointStateToo = Call(ctx, base, joint_state_new, actor, 79u, state);
        const uint32_t isMadeToo = newJointStateToo != kNone ? 1u : 0u;
        answer = newJointStateToo;
        isIn = isMadeToo;
    }
    else
    {
        uint32_t part = firstPart;
        answer = kNone;
        do
        {
            uint32_t jointNow = 0;
            if (answer == kNone)
            {
                // The first one counts
                jointNow = Call(ctx, base, joint_state_try_to_join, actor, part, state);
            }
            else
            {
                if (Load32(part + 4) == 1)
                {
                    // Leave the others
                    Call(ctx, base, reservation_leave, part);
                }
                jointNow = answer;
            }
            part = Call(ctx, base, actor_slot_iterator_next, frame.Address(0));
            answer = jointNow;
        } while (part != 0);
        if (answer == kNone)
        {
            // Nothing to join: begin it, so that others can join
            const uint32_t newJointState = Call(ctx, base, joint_state_new, actor, 79u, state);
            const uint32_t isMade = newJointState != kNone ? 1u : 0u;
            answer = newJointState;
            isIn = isMade;
        }
        else
            isIn = 1;
    }
    if (True(isIn) || answer == kNone)
        return answer;
    // It couldn't begin
    Call(ctx, base, ai_order_member_done, actor, state);
    return kNone;
})

// Does a character want to take the posture that its point asks for? Not while it does something else with its body.
//   In:  r3 actor: the character
//        r4 point: what it does at the point: {5: a posture (byte), .., +4 which}
//   Out: r3 = 3 if it does, 0 if not
// (name unconfirmed)
H3_REPLACE_INT(82547AF8, behavior_posture_wants, {
    constexpr uint32_t kPostureKinds = 0x820237B0;
    const uint32_t actor = ctx.r3.u32, point = ctx.r4.u32;
    GuestFrame frame(ctx, base, 16);
    // (An order of another kind has no posture)
    const uint32_t posture = Load8(point) == 5 ? SignedShort(point + 4) : kNone;
    // 35 postures, 16 bytes each; the first number must be 2
    if (int16_t(posture) < 0 || int16_t(posture) >= 35 || (Load32(kPostureKinds + (Signed16(posture) << 4))) != 2)
        return 0;
    const uint32_t unit = Load32(Actor(ctx, actor) + 20);
    if (unit != kNone)
    {
        const uint32_t hasActiveStimulus = Call(ctx, base, unit_has_active_stimulus, unit);
        return True(hasActiveStimulus) ? 0 : 3;
    }
    return 0;
})

// Does a character want to do the usual activity of its point?
//   In:  r4 point: what it does at the point: {5: a posture (byte), .., +4 which}
//   Out: r3 = 3 if it does, 0 if not
// (name unconfirmed)
H3_REPLACE_INT(825482D8, behavior_activity_default_wants, {
    const uint32_t point = ctx.r4.u32;
    if (Load8(point) != 5)
        return 0;
    const uint32_t value = SignedShort(point + 4);
    if (int32_t(value) < 0)
        return 0;
    if (int32_t(value) >= 35)
        return 0;
    return 3;
})

// Ends an activity: takes away the thing that the character held for it.
//   In:  r3 actorHandle: the character
//        r4 state: the state of the behavior: {.., +38 and +40 which activity}
// (name unconfirmed)
H3_REPLACE_INT(82548B68, behavior_activity_end, {
    const uint32_t actorHandle = ctx.r3.u32, state = ctx.r4.u32;
    GuestFrame frame(ctx, base, 32);
    const uint32_t actor = Actor(ctx, actorHandle);
    const uint32_t unit = Load32(actor + 20);
    if (unit == kNone)
        return actorHandle;
    // The character's tag tells which thing belongs to which activity
    const uint32_t entryFor = Call(ctx, base, character_get_entry_for, Load32(actor + 92), uint32_t(Load16(state + 38)),
        uint32_t(Load16(state + 40)));
    if (entryFor == 0)
        return 0;
    const uint32_t thing = Load32(entryFor + 16);
    // This one needs nothing in the hand
    if (thing == kNone)
        return entryFor;
    const uint32_t firstThing = Load32(Data(ctx, unit) + 12);
    if (firstThing == kNone)
        return firstThing;
    uint32_t answer = firstThing;
    // Look for it among all that hangs on the body
    do
    {
        const uint32_t data = Data(ctx, answer);
        if (Load32(data) == thing)
            return Call(ctx, base, objects_detach, answer);
        answer = Load32(data + 8);
    } while (answer != kNone);
    return answer;
})

// Gives the table of the squads its memory after the state of the game was loaded.
//   In:  r3 the table
//   Out: r3 = the address of its slot
// (name unconfirmed)
H3_REPLACE_INT(8254A078, squads_connect, {
    const uint32_t table = ctx.r3.u32;
    const uint32_t place = tls::kSquads + Load32(ctx.r13.u32);
    Call(ctx, base, data_array_connect, place, table);
    return place;
})

// Gives the thread's table in slot 324 its memory after the state of the game was loaded.
//   In:  r3 the table
//   Out: r3 = the address of its slot
// (name unconfirmed)
H3_REPLACE_INT(8254A090, table_324_connect, {
    const uint32_t table = ctx.r3.u32;
    const uint32_t place = tls::kSquadGroups + Load32(ctx.r13.u32);
    Call(ctx, base, data_array_connect, place, table);
    return place;
})

// Lets a new member of a squad begin the script that the level's designers chose for it: the one of its starting place, or that of its group.
//   In:  r3 the new member
//        r4 its squad
//        r5 which group of the squad
//        r6 which starting place of the group
//   Out: r3 = a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(8254BDD0, squad_member_begin_script, {
    // A squad has groups, and each group has starting places
    constexpr uint32_t kSquads = 912, kSquadSize = 64, kGroups = 52, kGroupSize = 96, kPlaces = 88, kPlaceSize = 136;
    const uint32_t actor = ctx.r3.u32, squad = ctx.r4.u32, group = ctx.r5.u32, start = ctx.r6.u32;
    const uint32_t groups = Load32(Load32(Load32(kScenario) + kSquads) + (squad & 0xFFFF) * kSquadSize + kGroups);
    const uint32_t itsGroup = groups + Signed16(group) * kGroupSize, itsPlace = Load32(itsGroup + kPlaces) + Signed16(start) * kPlaceSize;
    uint32_t script = ChosenScript(itsPlace + 76, itsPlace + 108);
    if (script == kNone)
        script = ChosenScript(itsGroup + 24, itsGroup + 56);
    if (script == kNone)
        return actor;
    return Call(ctx, base, actor_begin_command_script, actor, script, kNone);
})

// How likely is it that a stronger character comes in place of this one? That depends on how difficult the game is, and on what the level's
// designers want for this place. If this kind of character has no such numbers, the one that it comes from is asked.
//   In:  r3 the kind of character: the handle of its tag, or -1
//        r4 what the designers want, see Wish
//        r5 where to put 1 if a stronger one comes for sure; not written if the chance decides
//        r6 where to put 1 if the chance decides
//        r7 where to put the chance, 0 to 1
//   Out: r3 = a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(8254CF10, character_get_upgrade_chance, {
    enum Wish : int32_t { kUsual = 0, kFew = 1, kMany = 2, kNoStrongerOnes = 3, kOnlyStrongerOnes = 4 };
    constexpr uint32_t kUpgradeCount = 132, kUpgrades = 136, kComesFrom = 16;  // in the tag of a character
    constexpr uint32_t kCampaign = 1, kNormal = 1, kThunderstorm = 1 << 6;
    const uint32_t character = ctx.r3.u32, isSureAt = ctx.r5.u32, mayComeAt = ctx.r6.u32, chanceAt = ctx.r7.u32;
    const int32_t wish = int16_t(ctx.r4.u16);
    ppc::FlushModeOff flushModeOff(ctx);
    const uint32_t game = TlsSlot(ctx, kGame);
    const bool isCampaign = Load32(game + 16) == kCampaign;
    // The chances: {.., +4 three tables, for few, the usual number and many, each with a number for the four difficulties}
    uint32_t chances = 0;
    for (uint32_t kind = character; kind != kNone;)
    {
        const uint32_t definition = TagData(kind);
        if (int32_t(Load32(definition + kUpgradeCount)) > 0)
        {
            chances = Load32(definition + kUpgrades);
            break;
        }
        kind = Load32(definition + kComesFrom);
    }
    const auto Chance = [&](uint32_t table) {
        const int32_t difficulty = isCampaign ? Short(game + 332) : int32_t(kNormal);
        return Real(chances + table + uint32_t(difficulty) * 4);
    };
    constexpr uint32_t kChancesForFew = 4, kUsualChances = 20, kChancesForMany = 36;
    if (chances == 0 || wish == kNoStrongerOnes)
    {
        Store8(isSureAt, 0);
        Store8(mayComeAt, 0);
    }
    else if (wish == kOnlyStrongerOnes)
    {
        // Only if there can be many of them at all
        const bool isPossible = Chance(kChancesForMany) > Real(kZero);
        if (isPossible)
            Store8(isSureAt, 1);
        else
            StoreFloat(chanceAt, Real(kZero));
        Store8(mayComeAt, isPossible ? 0 : 1);
    }
    else
    {
        Store8(mayComeAt, 1);
        StoreFloat(chanceAt, Chance(wish == kFew ? kChancesForFew : wish == kMany ? kChancesForMany : kUsualChances));
    }
    // With the skull "Thunderstorm" all characters are the stronger ones
    if (isCampaign && (Load32(game + 340) & kThunderstorm) != 0)
    {
        Store8(mayComeAt, 0);
        Store8(isSureAt, 1);
    }
    return ctx.r3.u32;
})

// Finds the place and the direction for an order that a script gives a character at a point: a posture, a cover, an animation and so on.
//   In:  r3 the order: {its kind, +4 (byte) it has a place, +8 what: a posture, or which cover, +12 the place: x, y, z, and to what it is
//          relative (2 bytes at +24), +28 which direction, or -1}
//        r4 the character
//        r5 where they are, in the same form as the place of the order
//        r6 the point that they use
//        r7 where to put the place, or 0
//        r8 where to put the direction, or 0
//        r9 where to put the point, or 0
//   Out: r3 = 1 if there is such a place
// (name unconfirmed)
H3_REPLACE_INT(8254EBD8, script_order_find_place, {
    enum Kind : uint32_t { kPosture = 1, kCover = 2, kAnimationInDirection = 3 };  // all others: a landing
    constexpr uint32_t kUp = 0x8203AAE4, kPerchWallLeft = 479, kLand = 687;
    const uint32_t order = ctx.r3.u32, actor = ctx.r4.u32, from = ctx.r5.u32, pointAt = ctx.r6.u32;
    const uint32_t placeTo = ctx.r7.u32, directionTo = ctx.r8.u32, pointTo = ctx.r9.u32;
    GuestFrame frame(ctx, base, 192);
    const uint32_t point = frame.Address(32), direction = frame.Address(40), place = frame.Address(96);
    // The first three kinds need a place on the same thing on which the character stands (or on none), and a direction
    const auto HasPlaceAndDirection = [&] {
        return Load16(order + 24) == Load16(from + 12) && Load8(order + 4) != 0 && Load32(order + 28) != kNone;
    };
    const auto GetDirection = [&] { return True(Call(ctx, base, actor_get_direction_to_goal, order + 28, actor, 1u, 0u, direction, 0u, 0u)); };
    // Gives a place in the world as one that is relative to the same thing as that of the order
    const auto MakeRelative = [&](uint32_t inWorld) {
        Copy(place, order + 12, 16);
        return True(Call(ctx, base, reference_frame_point_to_local, uint32_t(Load16(order + 24)), inWorld, place));
    };
    bool isFound = false;
    switch (Load32(order))
    {
    case kPosture:
    {
        // Can they stand there in this posture?
        const uint32_t inWorld = frame.Address(56);
        if (!HasPlaceAndDirection())
            break;
        Call(ctx, base, ai_point_get_world_position, order + 12, inWorld);
        if (!GetDirection() || !True(Call(ctx, base, reference_frame_vector_to_world, uint32_t(Load16(order + 24)), direction, direction)))
            break;
        Store32(frame.Address(4), point);
        isFound = True(Call(ctx, base, actor_test_place, actor, Load32(order + 8), 0u, inWorld, direction, 0u, place));
        break;
    }
    case kCover:
    {
        // Where do they stand behind this cover? {which cover, +2 (byte) they stand in the open}
        if (!HasPlaceAndDirection() || !GetDirection())
            break;
        const uint32_t cover = Load16(order + 8), standsInTheOpen = Load8(order + 10), pointNow = Load32(pointAt);
        Store32(frame.Address(4), point);
        isFound = True(Call(ctx, base, cover_find_standing_place, actor, from, pointNow, order + 12, direction, cover, standsInTheOpen, place));
        break;
    }
    case kAnimationInDirection:
    {
        // Where must they begin to climb onto a wall, so that they end at the place? No point is used
        const uint32_t end = frame.Address(56), begin = frame.Address(72);
        if (!HasPlaceAndDirection())
            break;
        Call(ctx, base, ai_point_get_world_position, order + 12, end);
        if (!GetDirection())
            break;
        Store32(frame.Address(20), 0);
        Store32(frame.Address(4), 0);
        Store32(frame.Address(12), direction);
        if (!True(Call(ctx, base, actor_find_animation_start, actor, kPerchWallLeft, names::kEnter, 0u, 0u, end, direction, begin))
            || !MakeRelative(begin))
            break;
        Store16(point, kNone);
        Store16(point + 2, kNone);
        isFound = true;
        break;
    }
    default:
    {
        // Where must they begin to land, so that they end at the place? The direction comes from the animation
        const uint32_t end = frame.Address(72), begin = frame.Address(56);
        if (Load8(order + 4) == 0)
            break;
        Call(ctx, base, ai_point_get_world_position, order + 12, end);
        Store32(frame.Address(20), 0);
        Store32(frame.Address(4), 0);
        Store32(frame.Address(12), direction);
        if (!True(Call(ctx, base, actor_find_animation_start, actor, names::kFlight, kLand, 0u, 0u, end, kUp, begin)) || !MakeRelative(begin))
            break;
        Store32(point, Load32(pointAt));
        isFound = true;
        break;
    }
    }
    if (!isFound)
        return 0;
    // Give the results to those who want them
    if (placeTo != 0)
        Copy(placeTo, place, 16);
    if (pointTo != 0)
        Store32(pointTo, Load32(point));
    if (directionTo != 0)
        Copy(directionTo, direction, 12);
    return 1;
})

// Gives the table of the enemies that clumps know its memory after the state of the game was loaded.
//   In:  r3 the table
//   Out: r3 = the address of its slot
// (name unconfirmed)
H3_REPLACE_INT(82552D30, targets_connect, {
    const uint32_t table = ctx.r3.u32;
    const uint32_t place = tls::kProps + Load32(ctx.r13.u32);
    Call(ctx, base, data_array_connect, place, table);
    return place;
})

// Gives the table of what each AI character knows of others its memory after the state of the game was loaded.
//   In:  r3 the table
//   Out: r3 = the address of its slot
// (name unconfirmed)
H3_REPLACE_INT(82552D48, known_things_connect, {
    const uint32_t table = ctx.r3.u32;
    const uint32_t place = tls::kPropReferences + Load32(ctx.r13.u32);
    Call(ctx, base, data_array_connect, place, table);
    return place;
})

// Gives the table of those whom AI characters follow in their minds its memory after the state of the game was loaded.
//   In:  r3 the table
//   Out: r3 = the address of its slot
// (name unconfirmed)
H3_REPLACE_INT(82552D60, trackings_connect, {
    const uint32_t table = ctx.r3.u32;
    const uint32_t place = tls::kTrackings + Load32(ctx.r13.u32);
    Call(ctx, base, data_array_connect, place, table);
    return place;
})

// Gives the table of the clumps, AI characters who fight together, its memory after the state of the game was loaded.
//   In:  r3 the table
//   Out: r3 = the address of its slot
// (name unconfirmed)
H3_REPLACE_INT(825541E8, clumps_connect, {
    const uint32_t table = ctx.r3.u32;
    const uint32_t place = tls::kClumps + Load32(ctx.r13.u32);
    Call(ctx, base, data_array_connect, place, table);
    return place;
})

// Two groups of characters become one: puts together what both know of the same enemy. (What most of the numbers mean isn't known.)
//   In:  r3 what the group knows that stays
//        r4 what the other one knows
//   Out: r3 = a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(82556F48, target_merge, {
    const uint32_t to = ctx.r3.u32, from = ctx.r4.u32;
    GuestFrame frame(ctx, base, 32);
    const auto Larger = [&](uint32_t at) { return uint32_t(Load16((Short(to + at) > Short(from + at) ? to : from) + at)); };
    const auto Smaller = [&](uint32_t at) { return uint32_t(Load16((Short(to + at) > Short(from + at) ? from : to) + at)); };
    // These come from the other one
    Store16(to + 4, Load16(from + 4));
    const uint32_t result = Call(ctx, base, memory_copy, to + 84, from + 84, 112u);
    CopyBytes(to + 78, from + 78, 2);
    CopyBytes(to + 80, from + 80, 4);
    CopyBytes(to + 58, from + 58, 20);
    // Of these one counts
    Store16(to + 52, Larger(52));
    Store16(to + 54, Smaller(54));
    Store16(to + 56, Smaller(56));
    // And these are bits: what one of the two groups knows, both know now
    Store16(to + 48, Load16(from + 48) | Load16(to + 48));
    Store8(to + 50, Load8(from + 50) | Load8(to + 50));
    Store8(to + 51, Load8(from + 51) | Load8(to + 51));
    return result;
})

// Gives the table of what AI characters do together its memory after the state of the game was loaded.
//   In:  r3 the table
//   Out: r3 = the address of its slot
// (name unconfirmed)
H3_REPLACE_INT(825581F8, joints_connect, {
    const uint32_t table = ctx.r3.u32;
    const uint32_t place = tls::kJointStates + Load32(ctx.r13.u32);
    Call(ctx, base, data_array_connect, place, table);
    return place;
})

// Lets a character begin something that several do together, and asks the others to join.
//   In:  r3 actor: the character
//        r4 state: the state of its behavior: {which behavior, .., +36 what they do together, +40 .., +44 it must ask}
//   Out: r3 = 1 if it begins
// (name unconfirmed)
H3_REPLACE_INT(825589A8, joint_behavior_start, {
    const uint32_t actor = ctx.r3.u32, state = ctx.r4.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 48);
    const uint32_t behavior = Load32(kBehaviorTable + SignedShort(state) * 12);
    const uint32_t makeFunction = Load32(behavior + 80);
    uint32_t answer = 0;
    uint32_t jointNow = 0;
    // The behavior's own function makes it
    if (makeFunction == 0)
        jointNow = kNone;
    else
    {
        const uint32_t joint = CallIndirect(ctx, base, makeFunction, actor);
        if (joint != kNone)
        {
            answer = 1;
            if (Load8(state + 44) != 0)
            {
                ctx.f1.f64 = Real(behavior + 108);
                // Ask the others
                const uint32_t haveCome = Call(ctx, base, joint_ask_others, actor, state, joint, Load32(behavior + 100),
                    uint32_t(Load16(behavior + 104)), 0u, Load32(behavior + 96));
                if (!True(haveCome))
                {
                    // Nobody came
                    Call(ctx, base, joint_behavior_leave, actor, state);
                }
                answer = haveCome;
            }
        }
        jointNow = joint;
    }
    if (True(answer))
        Store16(state + 40, Signed8(Load8(TlsElement(ctx, tls::kJointStates, jointNow, 204) + 128)));
    return answer;
})

// A character stops taking part in what several do together.
//   In:  r3 actor: the character
//        r4 state: the state of its behavior
// (name unconfirmed)
H3_REPLACE_INT(82558A98, joint_behavior_leave, {
    const uint32_t actor = ctx.r3.u32, state = ctx.r4.u32;
    GuestFrame frame(ctx, base, 32);
    const uint32_t which = Load32(state + 36);
    const uint32_t joint = TlsElement(ctx, tls::kJointStates, which, 204);
    if (joint == 0)
        return actor;
    const uint32_t leaveFunction = Load32((Load32(kBehaviorTable + SignedShort(state) * 12)) + 84);
    // The behavior can have a function for that
    if (leaveFunction != 0)
        CallIndirect(ctx, base, leaveFunction, actor, state, joint);
    return Call(ctx, base, ai_order_member_done, actor, state);
})

// Gives the table of the flocks its memory after the state of the game was loaded.
//   In:  r3 the table
//   Out: r3 = the address of its slot
// (name unconfirmed)
H3_REPLACE_INT(8255AEA8, flocks_connect, {
    const uint32_t table = ctx.r3.u32;
    const uint32_t place = tls::kFlocks + Load32(ctx.r13.u32);
    Call(ctx, base, data_array_connect, place, table);
    return place;
})

// Makes the record of a flock of small animals, still empty.
//   In:  r3 flock: which flock of the level
//   Out: r3 = 1 if it worked
// (name unconfirmed)
H3_REPLACE_INT(8255B108, flock_new, {
    const uint32_t flock = ctx.r3.u32;
    GuestFrame frame(ctx, base, 80);
    const uint32_t scenarioTag = Load32(kScenario);
    const uint32_t flocks = Load32(scenarioTag + 1552);
    const uint32_t definition = flocks + (flock * 72);
    const uint32_t animal = SignedShort(definition + 64);
    // It needs a kind of animal and something to move by
    if (int32_t(animal) < 0 || int32_t(animal) >= int32_t(Load32(scenarioTag + 1588)) || Load32(animal * 48 + Load32(scenarioTag + 1592) +
        12) == kNone)
        return 0;
    const uint32_t flockKind = SignedShort(definition + 4);
    if (int32_t(flockKind) < 0 || int32_t(flockKind) >= int32_t(Load32(scenarioTag + 1536)))
        return 0;
    const uint32_t flockTag = Load32((flockKind << 4) + Load32(scenarioTag + 1540) + 12);
    // All is there: fill in a new entry of the table
    if (flockTag == kNone)
        return 0;
    const uint32_t handle = Call(ctx, base, datum_new, TlsSlot(ctx, tls::kFlocks));
    if (handle == kNone)
        return 0;
    const uint32_t entry = TlsElement(ctx, tls::kFlocks, handle, 76);
    Store16(entry + 12, 0);
    Store16(entry + 2, flock);
    Store32(entry + 8, kNone);
    Store16(entry + 14, kNone);
    Store32(entry + 4, flockTag);
    Store16(entry + 48, 0);
    Store8(entry + 16, 0);
    Store8(entry + 17, 1);
    Store16(entry + 26, 0);
    // It begins to grow
    Call(ctx, base, flock_set_growing, entry, Signed16(flock) * 72 + Load32(scenarioTag + 1552), 1u);
    SetToZero(entry + 52, 24);
    // Bit 2: it doesn't begin by itself
    if ((uint32_t(Load16(definition + 10)) & 4) != 0)
        Store8(TlsElement(ctx, tls::kFlocks, handle, 76) + 17, 0);
    return 1;
})

// Gives a firing point more or fewer points for what it was made for: some are for fighting, others for hiding or for walking around.
// This is one of the functions that together choose a character's next firing point.
//   In:  r4 wish: what the character looks for: {.., +20 (byte) points with another use are allowed, .., +89 (byte) it has an order, ..,
//          +1816 (byte) this function counts, .., +1920 the most points that a point can get, .., +5920 (byte)}
//        r5 position: the point: {its data in the level, .., +8 what for (2 bytes), .., +76 (byte) it can be used, +77 (byte), .., +88 its
//          points, .., +96 (byte) it is in the area of the order}; 0 to work out the most that it can get
//   Out: r3 = 1 if the point can be used
// (name unconfirmed)
H3_REPLACE_INT(825611C0, firing_position_rate_use, {
    ppc::FlushModeOff flushModeOff(ctx);
    // 6, 15, 8, 12; and -10, 4, 10
    constexpr uint32_t kSix = 0x820397E4, kFifteen = 0x82022BBC, kEight = 0x82026480, kTwelve = 0x8202B100;
    constexpr uint32_t kMinusTen = 0x820225D0, kFour = 0x8202A1A4, kTen = 0x82022850;
    constexpr uint32_t kUses = 5, kIsAlwaysGood = 0x10;  // the kinds of points (what they are called isn't known); a bit of the point's data
    const uint32_t wish = ctx.r4.u32, position = ctx.r5.u32;
    // Does this function count at all for what the character looks for?
    if (Load8(wish + 1816) == 0)
        return position == 0 ? 1 : Load8(position + 76);
    // Only the most points are asked for
    if (position == 0)
    {
        StoreFloat(wish + 1920, Single(Real(wish + 1920) + Real(kFifteen)));
        return 1;
    }
    const uint32_t use = Load16(position + 8);
    uint32_t pointsAt = kZero;
    if (Load8(position + 96) != 0 && Load8(wish + 89) != 0)
    {
        // The character has an order for this area: then the uses 2 and 4 are best
        static constexpr uint32_t kWithOrder[kUses] = { kSix, kSix, kFifteen, kEight, kTwelve };
        pointsAt = use < kUses ? kWithOrder[use] : kZero;
    }
    else if (use >= 2)
    {
        static constexpr uint32_t kWithoutOrder[kUses] = { kZero, kZero, kTwelve, kFour, kTen };
        pointsAt = use < kUses ? kWithoutOrder[use] : kZero;
    }
    else if (use == 0 || (Load16(Load32(position) + 16) & kIsAlwaysGood) == 0)
    {
        // The uses 0 and 1 aren't meant for a character without an order. They get fewer points, or can only be taken if the wish allows them
        if (Load8(wish + 5920) != 0)
            pointsAt = kMinusTen;
        else
        {
            Store8(position + 77, 1);
            if (Load8(wish + 20) == 0)
                Store8(position + 76, 0);
        }
    }
    StoreFloat(position + 88, Single(Real(position + 88) + Real(pointsAt)));
    return Load8(position + 76);
})

// Does something that a character could say about someone fit the situation of its clump?
//   In:  r3 actor: the character
//        r4 known: what it knows of the other one, or kNone
//        r5 situation: in which situation it is said
//   Out: r3 = 1 or 0
// (name unconfirmed)
H3_REPLACE_INT(82564DF8, actor_line_fits_situation, {
    const uint32_t actor = ctx.r3.u32, known = ctx.r4.u32, situation = ctx.r5.u32;
    const uint32_t clump = Load32(Actor(ctx, actor) + 108);
    if (clump == kNone)
        return 0;
    // What the whole clump knows about the other one
    const uint32_t target = known != kNone ? Load32(TlsElement(ctx, kProps, known, 60) + 12) : kNone;
    return Call(ctx, base, clump_line_fits_situation, clump, target, situation);
})

// An object goes away: a character that looks at it, aims at it or turns to it stops doing so. Where it aims, it goes on in the same
// direction.
//   In:  r3 actorHandle: the character
//        r4 the object
// (name unconfirmed)
H3_REPLACE_INT(825695A8, actor_forget_looking_at, {
    constexpr uint32_t kForwardX = 0x8203AACC, kForwardY = 0x8203AAD0, kForwardZ = 0x8203AAD4;
    const uint32_t actorHandle = ctx.r3.u32, object = ctx.r4.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 128);
    const uint32_t actor = Actor(ctx, actorHandle);
    // A goal for looking has 24 bytes: {the kind, +4 which object or which direction, ..}. Kind 7 is an object, 3 a direction, kNone nothing
    if (Load32(actor + 1516) == 7 && Load32(actor + 1520) == object)
    {
        Store32(actor + 1516, kNone);
        // (Nothing: with the usual direction, straight ahead)
        Store32(actor + 1520, Load32(kForwardX));
        Store32(actor + 1524, Load32(kForwardY));
        const uint32_t forwardZ1 = Load32(kForwardZ);
        Store16(actor + 1532, kNone);
        Store16(actor + 1534, kNone);
        Store32(actor + 1528, forwardZ1);
    }
    // The second thing that it can look at
    if (Load32(actor + 1540) == 7 && Load32(actor + 1544) == object)
    {
        Store32(actor + 1540, kNone);
        Store32(actor + 1544, Load32(kForwardX));
        Store32(actor + 1548, Load32(kForwardY));
        const uint32_t forwardZ2 = Load32(kForwardZ);
        Store16(actor + 1556, kNone);
        Store16(actor + 1558, kNone);
        Store32(actor + 1552, forwardZ2);
    }
    // What it looks at just now
    if (Load32(actor + 2196) == 7 && Load32(actor + 2200) == object)
    {
        Store32(actor + 2196, kNone);
        Store32(actor + 2200, Load32(kForwardX));
        Store32(actor + 2204, Load32(kForwardY));
        const uint32_t forwardZ3 = Load32(kForwardZ);
        Store16(actor + 2212, kNone);
        Store16(actor + 2214, kNone);
        Store32(actor + 2208, forwardZ3);
    }
    uint32_t answer = actorHandle;
    if (Load32(actor + 2228) == 7 && Load32(actor + 2232) == object)
    {
        // What it aims at
        uint32_t left = 5;
        uint32_t copyAt = frame.Address(48);
        const uint32_t aim = actor + 2228;
        uint32_t aimAt = aim;
        do
        {
            Store32(copyAt, Load32(aimAt));
            left = left - 1;
            copyAt = copyAt + 4;
            aimAt = aimAt + 4;
        } while (left != 0);
        // Aim in the same direction as before
        const uint32_t isKnown = Call(ctx, base, actor_get_direction_to_goal, frame.Address(48), actorHandle, 2u, 0u,
            frame.Address(24), frame.Address(0), frame.Address(8));
        if (True(isKnown) && Load8(frame.Address(0)) != 0)
        {
            const uint32_t directionY = Load32(frame.Address(12));
            const uint32_t directionZ = Load32(frame.Address(16));
            Store32(actor + 2232, Load32(frame.Address(8)));
            Store32(actor + 2228, 3);
            Store32(actor + 2236, directionY);
            Store32(actor + 2240, directionZ);
            Copy(actor + 2248, aim, 20);
        }
        answer = isKnown;
    }
    // The direction isn't known: aim at nothing
    if (Load32(actor + 2228) == 7 && Load32(actor + 2232) == object)
    {
        Store32(actor + 2228, kNone);
        Store32(actor + 2232, Load32(kForwardX));
        Store32(actor + 2236, Load32(kForwardY));
        const uint32_t forwardZ4 = Load32(kForwardZ);
        Store16(actor + 2244, kNone);
        Store16(actor + 2246, kNone);
        Store32(actor + 2240, forwardZ4);
    }
    // The copy of that for the last step
    if (Load32(actor + 2248) == 7 && Load32(actor + 2252) == object)
    {
        Store32(actor + 2248, kNone);
        Store32(actor + 2252, Load32(kForwardX));
        Store32(actor + 2256, Load32(kForwardY));
        const uint32_t forwardZ5 = Load32(kForwardZ);
        Store16(actor + 2264, kNone);
        Store16(actor + 2266, kNone);
        Store32(actor + 2260, forwardZ5);
    }
    // The one who stood in its way
    if (Load32(actor + 1108) != object)
        return answer;
    Store32(actor + 1108, kNone);
    StoreFloat(actor + 1112, Real(kZero));
    return answer;
})

// Does a character want to sneak up on its enemy together with others? Only if the enemy doesn't know of them.
//   In:  r3 actor: the character
//   Out: r3 = 3 if it does, 0 if not
// (name unconfirmed)
H3_REPLACE_INT(82572E00, behavior_stealth_stalk_group_wants, {
    const uint32_t actor = ctx.r3.u32;
    const uint32_t enemy = Load32(Actor(ctx, actor) + 1196);
    if (enemy == kNone)
        return 0;
    if (int32_t((uint32_t(Load8(TlsElement(ctx, kProps, enemy, 60) + 30)) << 24) & 0xF0000000) < 268435456)
        return 0;
    return 3;
})
