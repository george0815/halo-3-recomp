// Functions that compare what is known about a session with what it is now, deal with messages from other consoles, and some of the AI:
// changing a behavior, what an actor sees, whether nobody is near.
//
// They call other functions of the game or change its memory, in the same order as the original.
// H3Native/README.md explains how to read these functions; names are guesses.

#include "game/game_state_layout.h"
#include "cseries/bit_streams.h"
#include "objects/call_helpers.h"
#include "replace.h"
#include "types/menu_names.h"
#include "types/network_names.h"
#include "types/variables_ai.h"
#include "types/variables_levels.h"
#include "types/variables_menus.h"
#include "types/variables_network.h"

#include <cmath>
#include <cstdint>

namespace menu = h3::native::menu;  // the game's own names of menus, their parts and texts

H3_GAME_FUNCTION(82080618, game_in_progress);
H3_GAME_FUNCTION(820807A0, game_is_playback);
H3_GAME_FUNCTION(8208A698, user_is_online_guest);
H3_GAME_FUNCTION(8208AF98, local_user_is_online);
H3_GAME_FUNCTION(8208C728, menu_screen_find_front);
H3_GAME_FUNCTION(8208DBD0, slot_list_find_last);
H3_GAME_FUNCTION(820932E8, wanted_file_get_state);
H3_GAME_FUNCTION(8209A080, object_get_origin);
H3_GAME_FUNCTION(8209C9F8, teams_are_enemies);
H3_GAME_FUNCTION(820A9460, ai_iterator_next);
H3_GAME_FUNCTION(820AC748, object_try_and_get_and_verify_type);
H3_GAME_FUNCTION(820B00A8, actor_is_blind);
H3_GAME_FUNCTION(820B1168, view_zone_get);
H3_GAME_FUNCTION(820BEFB0, actor_get_current_grenade_properties);
H3_GAME_FUNCTION(82103118, object_iterator_next);
H3_GAME_FUNCTION(8219D448, point2d_is_near_line);
H3_GAME_FUNCTION(821B8CA0, game_set_simulation_kind);
H3_GAME_FUNCTION(821E35B0, level_begin);
H3_GAME_FUNCTION(821E38B8, main_do_next_level);
H3_GAME_FUNCTION(821E4640, main_request_menu);
H3_GAME_FUNCTION(8221A048, game_difficulty_get_real_value);
H3_GAME_FUNCTION(822210E8, bitstream_reset);
H3_GAME_FUNCTION(82221768, bitstream_read_bits);
H3_GAME_FUNCTION(823A0350, network_session_begin_end);
H3_GAME_FUNCTION(823A1600, session_is_host);
H3_GAME_FUNCTION(823A1660, session_is_leaving);
H3_GAME_FUNCTION(823AF420, simulation_handle_step);
H3_GAME_FUNCTION(823AF9A8, player_receive_respawn_wish);
H3_GAME_FUNCTION(823AFCC0, player_change_receive);
H3_GAME_FUNCTION(823B01D0, forge_request_receive);
H3_GAME_FUNCTION(823B07D0, simulation_entities_receive_deleted);
H3_GAME_FUNCTION(823BF710, simulation_change_to_client);
H3_GAME_FUNCTION(823BF8F8, simulation_change_to_host);
H3_GAME_FUNCTION(823BFB50, session_stop);
H3_GAME_FUNCTION(823BFBB0, simulation_set_wait_state);
H3_GAME_FUNCTION(823C3100, wanted_file_end);
H3_GAME_FUNCTION(823D5498, match_watcher_player_has_left);
H3_GAME_FUNCTION(823D5BA8, match_players_find_place);
H3_GAME_FUNCTION(823D5CE0, match_watcher_note_consoles);
H3_GAME_FUNCTION(823D63D8, match_watcher_check_consoles);
H3_GAME_FUNCTION(823D6548, match_watcher_follow_host);
H3_GAME_FUNCTION(82410560, machine_players_apply_change);
H3_GAME_FUNCTION(8241CC28, event_block_read);
H3_GAME_FUNCTION(8241CF28, thing_block_apply_new);
H3_GAME_FUNCTION(8241D308, thing_block_apply_deleted);
H3_GAME_FUNCTION(8241D588, thing_block_apply_owner);
H3_GAME_FUNCTION(8241DC70, thing_block_read_change);
H3_GAME_FUNCTION(8246C170, squad_player_is_at_host);
H3_GAME_FUNCTION(8246C470, network_session_has_player);
H3_GAME_FUNCTION(8246DAD8, life_cycle_game_is_running);
H3_GAME_FUNCTION(824792B0, lobby_ask_to_start);
H3_GAME_FUNCTION(824A4390, offer_page_read);
H3_GAME_FUNCTION(824A47D0, content_page_read);
H3_GAME_FUNCTION(8252AB28, actor_behavior_state_at_depth);
H3_GAME_FUNCTION(8258E090, memory_copy);  // memcpy
H3_GAME_FUNCTION(8258E5C0, memory_fill);  // memset

namespace
{
    using namespace h3::native::objects::call_helpers;
    using namespace h3::native::cseries::bit_streams;
    using namespace h3::native::vars;
    namespace life_cycle = h3::native::life_cycle;  // what the console is doing in the network
    namespace objects = h3::native::objects;
    namespace tls = h3::native::game::tls;  // the list of each thread: where the parts of the game's state are
    namespace ppc = h3::native::cseries::ppc;
    using h3::native::Call;
    using h3::native::CallIndirect;
    using h3::native::GuestFrame;
    using objects::Load16;
    using objects::Load32;
    using objects::Load8;
    using objects::Single;
    using objects::TlsSlot;

    constexpr uint32_t kSessionState = 0x679F8;      // in a session: 0 none, 4 to 9 running
    constexpr uint32_t kSessionVersion = 19096;      // in a session: grows by one with each change
    constexpr int32_t kBehaviorCount = 197, kLevels = 8;  // behaviors are inside of each other, up to 8 deep

    // Are two pieces of memory the same?
    bool AreSame(uint32_t first, uint32_t second, uint32_t bytes)
    {
        for (uint32_t i = 0; i < bytes; ++i)
            if (Load8(first + i) != Load8(second + i))
                return false;
        return true;
    }

    bool IsRunning(uint32_t state) { return state >= 4 && state < 10; }
}

// Ends the level or the game when that was asked for, once the time for it has come: not during a scene, and in a network game only on the
// console that leads the group. The others are told by it.
//   In:  nothing
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(820848A8, game_end_requests_handle, {
    // {.., +4 the kind of level that comes next, .., +269 (byte) end the game, +270 (byte) start a level, +271 (byte) it is known which,
    //  .., +276, +280 the level's settings}
    constexpr uint32_t kFilmList = 4;
    constexpr uint32_t kCampaign = 1, kMenu = 3;  // kinds of level
    GuestFrame frame(ctx, base, 32);
    uint32_t result = ctx.r3.u32;
    const auto LevelIs = [&](uint32_t kind) {
        result = Call(ctx, base, game_in_progress);
        return True(result) && Load32(TlsSlot(ctx, kGame) + 16) == kind;
    };
    // Does the network leave it to this console? Without a group the answer is always yes
    const auto MayDecide = [] {
        const uint32_t group = Load32(kLifeCycle + 88);
        if (Load8(kLifeCycle) == 0 || !IsRunning(Load32(group + kSessionState)))
            return true;
        return Load32(group + 40) != kNone && Load32(group + 19092) == Load32(group + 44);
    };

    if (Load8(kLevelStage + 269) != 0)
    {
        const uint32_t scenes = TlsSlot(ctx, tls::kCampaignScore), settings = scenes != 0 ? Load32(scenes + 9260) : 0;
        // Wait, and ask again at the next tick
        const bool mustWait = (settings & 2) != 0 && (settings & 8) != 0;
        if (!mustWait)
        {
            if (True(result = Call(ctx, base, game_is_playback)))
            {
                // A film: its menu deals with that
                result = Call(ctx, base, slot_list_find_last, kMenus, kFilmList, menu::kCarnageReport);
                if (result != 0)
                    result = CallMethod(ctx, base, result, 192, 0u, 1u);
            }
            // In the campaign the end can be a different one, which is then already done
            else if (!(LevelIs(kCampaign) && True(result = Call(ctx, base, main_do_next_level))) && MayDecide())
            {
                if (!LevelIs(kMenu))
                    result = Call(ctx, base, network_session_begin_end, 2u);
                result = Call(ctx, base, lobby_ask_to_start);
                if (!True(result))
                    result = Call(ctx, base, main_request_menu);
            }
            Store8(kLevelStage + 269, 0);
        }
    }

    if (Load8(kLevelStage + 270) != 0)
    {
        constexpr uint32_t kNoLevel = 6;
        if (Load8(kLevelStage + 271) == 0)
            result = Call(ctx, base, level_begin, kLevelStage + 280);
        else if (Load32(kLevelStage + 4) != kNoLevel)
            result = Call(ctx, base, level_begin, 0u);
        Store8(kLevelStage + 270, 0);
        Store8(kLevelStage + 271, 0);
        Store32(kLevelStage + 276, 0);
    }
    return result;
})

// Gives where a piece of a resource is and how large it is.
//   In:  r3 where to put it {place, +4 size}; r4 {which resource, +4 passed on, +8 (byte) it is in memory of its own, +12 the resources,
//        .., +20 the owner of that memory}
//   Out: r3 as it came
// (name unconfirmed)
H3_REPLACE_INT(82086780, resource_get_piece, {
    const uint32_t to = ctx.r3.u32, wanted = ctx.r4.u32;
    // From the resource to its entry (8 bytes), and from there to the piece (20 bytes: .., +12 place, +16 size)
    const uint32_t resources = Load32(Load32(wanted + 12)), entries = Load32(Load32(resources + 8) + 68);
    const uint32_t entry = entries + (Load32(wanted) & 0xFFFF) * 8;
    const uint32_t pieces = Load32(Load32(Load32(Load32(resources + 68))) + 68);
    const uint32_t piece = pieces + (Load32(entry + 4) & 0xFFFF) * 20;
    uint32_t place = Load32(piece + 12), size = Load32(piece + 16);
    GuestFrame frame(ctx, base, 48);
    const uint32_t start = Load8(wanted + 8) != 0 ? CallMethod(ctx, base, Load32(wanted + 20), 56, Load32(wanted + 4)) : 0;
    // The owner may have moved the beginning
    if (Load8(wanted + 8) != 0 && start != 0)
    {
        place += start;
        size -= start;
    }
    Store32(to, place);
    Store32(to + 4, size);
    return to;
})

// Gets the memory for one step of a chain of six, unless a later step still has some.
//   In:  r3 chain {.., +17 (byte) wanted, +20 the memory, +24 how much: 20 bytes for each step, .., +136 the memory's owner}; r4 which step
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(82088570, memory_step_begin, {
    constexpr uint32_t kSteps = 6, kStepSize = 20, kWanted = 17, kMemory = 20, kSize = 24;
    const uint32_t chain = ctx.r3.u32, step = chain + ctx.r4.u32 * kStepSize;
    // It has memory already, or doesn't want any
    if (Load32(step + kMemory) != 0 || Load8(step + kWanted) == 0)
        return chain;
    const uint32_t size = Load32(step + kSize);
    // Memory is taken like from a pile: not as long as a later step still has some
    for (int32_t later = int32_t(ctx.r4.u32) + 1; later < int32_t(kSteps); ++later)
        if (const uint32_t other = chain + uint32_t(later) * kStepSize; Load32(other + kMemory) != 0 || Load8(other + kWanted) != 0)
            return chain;
    GuestFrame frame(ctx, base, 16);
    const uint32_t memory = CallMethod(ctx, base, Load32(chain + 136), 0, size);
    if (memory != 0)
        Store32(step + kMemory, memory);
    return memory;
})

// Gives how far one of six things is that a user needs before going online, such as the list of matches or the message of the day.
//   In:  r3 {.., +16 and +4148 states: 0 not begun, 1 just done, 2 done, .., +20 (byte), +24, +32 (64 bits), +4152 (byte)}; r4 user; r5
//        which thing
//   Out: r3 = 0 it is there, else what is missing: 1 and 5 it has to begin, 2 wait, 3 not reachable, 4 not there
// (name unconfirmed)
H3_REPLACE_INT(8208AD68, online_need_get_state, {
    constexpr uint32_t kReady = 0, kBeginFirst = 1, kWait = 2, kUnreachable = 3, kNotThere = 4, kBeginSecond = 5;
    constexpr uint32_t kFirst = 4148, kSecond = 16;  // places of the two states
    const uint32_t needs = ctx.r3.u32, user = ctx.r4.u32, which = ctx.r5.u32;
    GuestFrame frame(ctx, base, 64);
    const uint32_t versionAt = frame.Address(0), sizeAt = frame.Address(4);
    const bool isOnline = True(Call(ctx, base, local_user_is_online, user)) && !True(Call(ctx, base, user_is_online_guest, user));
    // (a thing with another number is answered with its number)
    uint32_t state = which;
    // The match list's job: 2 failed, 1 still at it
    const auto ListState = [&](uint32_t first, uint32_t second) {
        Store32(versionAt, 0);
        Store32(sizeAt, 0);
        return Call(ctx, base, wanted_file_get_state, kOfferRequest, first, second);
    };

    // Not online: everything has to begin again later
    if (!isOnline)
    {
        Store8(needs + 20, 0);
        Store32(needs + 24, 0);
        Store64(needs + 32, 0);
        Store32(needs + kFirst, 0);
        Store32(needs + kSecond, 0);
    }
    else if (which == 0)
    {
        if (Load32(kUserSlotStates) == 0)
        {
            if (Load32(needs + kFirst) == 0)
                return kBeginFirst;
            if (Load32(needs + kSecond) == 0)
                return kBeginSecond;
        }
    }
    else if (which == 1)
        state = Call(ctx, base, content_page_read, needs, user, 1u, 1u);
    else if (which == 2)
    {
        const uint32_t list = ListState(versionAt, sizeAt);
        state = list == 2 ? kUnreachable : list == 1 ? kWait : kReady;
    }
    else if (which == 3)
    {
        const int32_t message = Short(kContentRequest + 6);
        state = message == 4 ? kNotThere : message == 5 ? kReady : kUnreachable;
    }
    else if (which == 4)
    {
        const uint32_t list = ListState(sizeAt, versionAt);
        state = list == 1 ? kNotThere : kReady;
        if (list == 2)
        {
            Store8(needs + 4152, 0);
            Store8(needs + 20, 0);
        }
    }
    else if (which == 5)
        state = Call(ctx, base, offer_page_read, needs, user, 1u, 5u);

    if (state != kReady)
        return state;
    // It is all there: what was just done counts as done from now on
    if (Load32(needs + kFirst) == 1)
        Store32(needs + kFirst, 2);
    if (Load32(needs + kSecond) == 1)
        Store32(needs + kSecond, 2);
    return kReady;
})

// Decides if the picture behind the main menu has to be shown, from the menu that is open now.
//   In:  r3 {.., +8 1: show it}
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(8208DFF0, menu_backdrop_choose, {
    constexpr uint32_t kMainMenu = 2, kGetKind = 132;       // a kind of level; a place in the list of a menu's functions
    constexpr uint32_t kFirstMenu = 0, kLobby = 1, kLast = 5;  // kinds of menu; 2 to 5 have a picture of their own
    const uint32_t backdrop = ctx.r3.u32, scenario = Load32(kScenario);
    if (scenario == 0 || Load16(scenario) != kMainMenu)
    {
        Store32(backdrop + 8, 0);
        return backdrop;
    }
    GuestFrame frame(ctx, base, 32);
    uint32_t foundFront = Call(ctx, base, menu_screen_find_front);
    if (foundFront == 0)
        return foundFront;
    foundFront = CallMethod(ctx, base, foundFront, kGetKind);
    if (foundFront > kLast)
        return foundFront;
    if (foundFront == kFirstMenu)
    {
        if (Load32(kMainMenuChoice) == kNone)
            Store32(backdrop + 8, 1);
        return foundFront;
    }
    bool mustHide = true;
    if (foundFront == kLobby)
    {
        // Hide it for players from other consoles, or when a game is about to begin
        mustHide = false;
        for (uint32_t player = 0; player < 16; ++player)
            if (True(Call(ctx, base, network_session_has_player, player)) && !True(Call(ctx, base, squad_player_is_at_host, player)))
                mustHide = true;
        foundFront = Call(ctx, base, life_cycle_game_is_running);
        mustHide = mustHide || True(foundFront);
    }
    if (mustHide)
        Store32(backdrop + 8, 0);
    return foundFront;
})

// Says which version of a file is wanted. If that changes, the job of getting it begins again.
//   In:  r3 job {.., +276 (byte) a version is known, +277 its 20 bytes: a sum over the file}; r4 the version, or 0 for any
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(820934A8, wanted_file_set_version, {
    constexpr uint32_t kIsKnown = 276, kVersion = 277, kVersionSize = 20;
    const uint32_t job = ctx.r3.u32, version = ctx.r4.u32, isKnown = Load8(job + kIsKnown);
    const bool isSame = version == 0 ? isKnown != 1 : isKnown != 0 && AreSame(version, job + kVersion, kVersionSize);
    // Nothing changes
    if (isSame)
        return job;
    GuestFrame frame(ctx, base, 32);
    // The job ends, and begins again with the new version
    const uint32_t result = Call(ctx, base, wanted_file_end, job);
    if (version == 0)
    {
        Store8(job + kIsKnown, 0);
        return result;
    }
    Store8(job + kIsKnown, 1);
    return Call(ctx, base, memory_copy, job + kVersion, version, kVersionSize);
})

// Brings what this console does in a session in line with the session: joins it, leads it or leaves it.
//   In:  r3 {.., +4 what this console knows about the match {.., +8 its kind: 1 and 2 nobody else is there, 3, 5 and 7 as the host, 4, 6 and 8 as
//           a client, .., +24}, .., +12 the session}
//   Out: r3 = 1 when all is well, else 0
// (name unconfirmed)
H3_REPLACE_INT(820972A8, session_part_update, {
    const uint32_t self = ctx.r3.u32, part = Load32(self + 4);
    const auto IsClientKind = [](uint32_t state) { return state == 4 || state == 6 || state == 8; };
    if (part == 0)
        return 0;
    if (const uint32_t state = Load32(part + 8); state == 1 || state == 2)
        return 1;
    // The network must be ready for a session
    if (Load8(kLifeCycle) == 0 || (Load32(kLifeCycle + life_cycle::kState) != life_cycle::kInGame
                                   && Load32(kLifeCycle + life_cycle::kState) != life_cycle::kInMatch))
        return 0;
    const uint32_t session = Load32(self + 12);
    if (session == 0)
        return 0;
    const uint32_t state = Load32(session + kSessionState);
    // The session isn't there any more, or this console isn't in it as it should be: the match ends for this console
    if (state == 0)
        return 0;
    GuestFrame frame(ctx, base, 48);
    const bool isEstablished = True(Call(ctx, base, session_is_host, session));
    // (the host must be in state 6; all others in one of the states of a running session)
    if (!(isEstablished ? state == 6 : IsRunning(state)))
    {
        Call(ctx, base, session_stop, part);
        return 1;
    }

    // Become the leader or stop being it, as the session says
    const bool leads = True(Call(ctx, base, session_is_host, session));
    uint32_t result = 1;
    if (!leads && !IsClientKind(Load32(part + 8)))
        result = Call(ctx, base, simulation_change_to_client, part);
    else if (leads && IsClientKind(Load32(part + 8)))
        result = Call(ctx, base, simulation_change_to_host, part);
    // It didn't work
    if (!True(result))
        return 0;
    if (True(Call(ctx, base, session_is_leaving, Load32(self + 12))))
    {
        const uint32_t present = Load32(self + 4), step = Load32(present + 24);
        if (leads && step == 4)
            Call(ctx, base, simulation_set_wait_state, present, 5u);
        else if (step >= 3 && step < 6)
            Call(ctx, base, simulation_set_wait_state, present, 6u);
    }

    // Tell the connections who is in the session now
    const uint32_t members = Load32(self + 12) + 32, consoles = members + 40;
    const uint32_t leader = consoles + Load32(members + 16) * 280;
    if (!True(Call(ctx, base, match_watcher_note_consoles, self, leader, Load32(members - 32 + kSessionVersion), Load32(members + 8),
        Load32(members + 19060), Load32(members + 36), consoles))) return 0;
    if (IsClientKind(Load32(Load32(self + 4) + 8)))
        return Call(ctx, base, match_watcher_follow_host, self, Load32(members + 16));
    return Call(ctx, base, match_watcher_check_consoles, self, Load32(self + 12), Load32(members + 19060));
})

// May a search for what is in the way (such as for a shot) hit a part of an object?
//   In:  r3 object; r4 its body {.., +2 (byte) 16: never, +3 (byte) its type}; r5 the object's definition; r6 what the search wants (64
//        bits: the upper half has settings, the lower half one bit for each type); r7, r8 and r9 objects to leave out, with all that is on
//        them
//   Out: r3 = 1 or 0
// (name unconfirmed)
H3_REPLACE_INT(8209F390, collision_search_wants_object, {
    constexpr uint32_t kUnits = 4099, kBiped = 0, kScenery = 6, kCrate = 10;
    const uint32_t object = ctx.r3.u32, body = ctx.r4.u32, definition = ctx.r5.u32;
    const uint32_t settings = uint32_t(ctx.r6.u64 >> 32), types = ctx.r6.u32;
    const uint32_t ignored[3] = { ctx.r7.u32, ctx.r8.u32, ctx.r9.u32 };
    const auto IsIgnored = [&](uint32_t which) { return which == ignored[0] || which == ignored[1] || which == ignored[2]; };
    // Never wanted: one that is left out, a body that can't be hit, or an object without collision
    if (IsIgnored(object) || (Load8(body + 2) & 16) != 0 || (Load32(definition + 4) & 1) != 0)
        return 0;

    // Is it on one of those that are left out, or on something that is on it?
    bool isOnIgnored = false;
    for (uint32_t above = object; above != kNone; above = Load32(Data(ctx, above) + 16))
        isOnIgnored = isOnIgnored || IsIgnored(above);
    if (isOnIgnored)
    {
        // Then only somebody in a seat that can be hit on its own counts
        const uint32_t type = Load8(ObjectEntry(ctx, object) + 3) & 63, data = Data(ctx, object);
        if (type > 31 || (1u << type & kUnits) == 0)
            return 0;
        const uint32_t vehicle = Load32(data + 16);
        const int32_t seat = Short(data + 582);
        if (vehicle == kNone || seat == -1)
            return 0;
        const uint32_t tag = Load32(Data(ctx, vehicle)), vehicleDefinition = Load32(Load32(kTagAddresses) + (tag & 0xFFFF) * 8 + 4);
        if (Short(Load32(vehicleDefinition + 676) + uint32_t(seat) * 228 + 66) == -1)
            return 0;
    }

    // Is this type of object wanted at all? The bit is one higher than the type
    const uint32_t type = Load8(body + 3), typeBit = (type + 1) & 63;
    if (typeBit > 31 || (types & 1u << typeBit) == 0)
        return 0;
    // Each setting of the search passes objects that have a certain mark in their tag, or that lack it
    const auto Wants = [&](uint32_t bit) { return (settings >> bit & 1) != 0; };
    const uint32_t kinds = Load32(definition + 4);
    if (Wants(8) && (kinds >> 20 & 1) != 0)
        return 0;
    if (Wants(6) && (kinds >> 22 & 1) == 0)
        return 0;
    if (Wants(7) && (Load8(definition + 187) & 4) != 0)
        return 0;
    if (Wants(18) && kinds >> 31 == 0)
        return 0;
    if (Wants(20) && (Load32(definition + 172) >> 21 & 1) != 0)
        return 0;
    if (Wants(21) && (Load32(definition + 172) >> 22 & 1) != 0)
        return 0;
    // Some types have a setting of their own that lets a search pass
    if (type == kBiped)
        return !(Wants(9) && (Load32(definition + 276) & 4) != 0);
    if (type == kScenery)
        return !(Wants(19) && (Load32(definition + 352) & 8) != 0);
    if (type == kCrate)
        return !(Wants(10) && (Load32(definition + 352) & 2) != 0);
    return 1;
})

// Compares the players that this console knows of with those that the session has now, and makes a list of what has changed: who left, who
// came, who changed the place, and whose settings are different.
//   In:  r3 {.., +12 the session, .., +24 the version that was compared last, .., +136 the known players: {one bit for each, .., +8 304
//        bytes for each}, .., +5108 (byte) something changed, +5109 (byte) say so quietly}; r4 where the number of changes is; r6 the
//        list, 328 bytes each
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(820A4AF0, session_find_player_changes, {
    constexpr uint32_t kPlayerCount = 16, kKnownSize = 304, kMemberSize = 312, kConsoleSize = 280, kChangeSize = 328, kProfileSize = 272;
    constexpr uint32_t kLeft = 0, kMoved = 1, kMustLeave = 2, kCame = 3, kNewProfile = 4;  // kinds of change
    const uint32_t self = ctx.r3.u32, countAt = ctx.r4.u32, changes = ctx.r6.u32, countBefore = Load32(countAt);
    const uint32_t session = Load32(self + 12);
    if (session == 0 || !IsRunning(Load32(session + kSessionState)))
        return self;
    if ((Load32(session + 20272) & 1) == 0 || Load32(session + 20280) != 3 || Load32(self + 24) == Load32(session + kSessionVersion))
        return self;
    GuestFrame frame(ctx, base, 272);
    const uint32_t mustLeaveAt = frame.Address(0), wordAt = frame.Address(4), addresses = frame.Address(16);
    const uint32_t members = session + 32, known = self + 136;
    uint32_t result = self;
    // {number (8 bytes), +8 (byte) off, .., +16 address, .., +24 which user there, +28, +32 the profile}
    const auto KnownEntry = [&](uint32_t player) { return known + 8 + player * kKnownSize; };
    const auto IsKnown = [&](uint32_t player) { return (Load32(known) & ((player & 63) > 31 ? 0 : 1u << (player & 63))) != 0; };
    // Begins a new entry of the list {player, +4 its number, +12 kind, +16 address, +24, +28, +32, +33, .., +40 its profile, +312 the old
    // place, ..}
    const auto AddChange = [&](uint32_t player, uint32_t kind) {
        const uint32_t count = Load32(countAt) + 1, change = changes + (count - 1) * kChangeSize;
        Store32(countAt, count);
        Store32(change + 12, kind);
        Store32(change, player);
        return change;
    };

    // The short addresses (6 bytes) of all consoles in the session. Copy only knows whole words, and what follows must stay
    const auto CopyAddress = [&](uint32_t to, uint32_t from) {
        Copy(to, from, 4);
        Store16(to + 4, Load16(from + 4));
    };
    for (uint32_t console = 0; console < kPlayerCount; ++console)
        if ((Load32(members + 36) & 1u << console) != 0)
            CopyAddress(addresses + console * 6, members + 50 + console * kConsoleSize);

    // Who isn't there any more?
    for (uint32_t player = 0; player < kPlayerCount; ++player)
    {
        const uint32_t entry = KnownEntry(player), member = members + 4532 + player * kMemberSize;
        if (!IsKnown(player) || Load8(entry + 8) != 0)
            continue;
        const uint32_t present = Load32(members + 4524);
        Store32(wordAt, present);
        if ((present & 1u << player) != 0 && AreSame(entry, member, 8) && AreSame(entry + 16, addresses + Load32(member + 8) * 6, 6)
            && Load32(entry + 24) == Load32(member + 12) && Load32(entry + 28) == Load32(member + 24))
            continue;
        const uint32_t change = AddChange(player, kLeft);
        Copy(change + 4, entry, 8);
        Call(ctx, base, machine_players_apply_change, known, change);
        result = Call(ctx, base, match_watcher_player_has_left, self, player);
    }

    // Who is new or different?
    for (uint32_t player = 0; player < kPlayerCount; ++player)
    {
        // member: {number (8 bytes), +8 console, +12 which user there, .., +24 .., +28 the profile}
        const uint32_t member = members + 4532 + player * kMemberSize, entry = KnownEntry(player);
        if ((Load32(members + 4524) & 1u << player) == 0)
            continue;
        if (IsKnown(player) && Load8(entry + 8) == 0)
        {
            if (AreSame(member + 28, entry + 32, kProfileSize))
                continue;
            const uint32_t change = AddChange(player, kNewProfile);
            Copy(change + 4, member, 8);
            Call(ctx, base, memory_copy, change + 40, member + 28, kProfileSize);
            result = Call(ctx, base, machine_players_apply_change, known, change);
            continue;
        }

        // Its address must not belong to another one that is still known
        const uint32_t address = addresses + Load32(member + 8) * 6, last = Load32(member + 24);
        bool isFree = last != kNone;
        for (uint32_t other = 0; isFree && other < kPlayerCount; ++other)
        {
            const uint32_t otherEntry = KnownEntry(other);
            if (IsKnown(other) && Load8(otherEntry + 8) == 0 && AreSame(otherEntry + 16, address, 6)
                && (Load32(otherEntry + 24) == Load32(member + 12) || Load32(otherEntry + 28) == last))
                isFree = false;
        }
        if (!isFree)
        {
            result = 0;
            continue;
        }

        result = Call(ctx, base, match_players_find_place, known, player, member, wordAt, mustLeaveAt);
        if (const uint32_t before = Load32(wordAt); before != kNone && before != player)
        {
            // It was at another place. What was at this one is noted as well
            const uint32_t change = AddChange(player, kMoved);
            if (IsKnown(player))
                Copy(change + 4, entry, 8);
            else
                Store64(change + 4, 0);
            Store32(change + 312, before);
            if (IsKnown(before))
                Copy(change + 316, KnownEntry(before), 8);
            else
                Store64(change + 316, 0);
            result = Call(ctx, base, machine_players_apply_change, known, change);
        }
        if (Load8(mustLeaveAt) != 0)
        {
            const uint32_t change = AddChange(player, kMustLeave);
            Copy(change + 4, entry, 8);
            result = Call(ctx, base, machine_players_apply_change, known, change);
        }
        const uint32_t change = AddChange(player, kCame);
        Copy(change + 4, member, 8);
        Store8(change + 32, 0);
        Store8(change + 33, Load8(self + 5109) == 0);
        CopyAddress(change + 16, address);
        Store32(change + 24, Load32(member + 12));
        Store32(change + 28, Load32(member + 24));
        Call(ctx, base, memory_copy, change + 40, member + 28, kProfileSize);
        result = Call(ctx, base, machine_players_apply_change, known, change);
    }

    Store32(self + 24, Load32(Load32(self + 12) + kSessionVersion));
    Store8(self + 5108, int32_t(Load32(countAt)) > int32_t(countBefore));
    Store8(self + 5109, 0);
    return result;
})

// Deals with all events that came from the other consoles for this tick.
//   In:  r3 {(byte) there are some, .., +12 how many, .., +20 the first {its kind 1 to 11, +4 the next one, +8 how many bytes, +12 the
//        bytes}}
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(820A6A28, network_events_handle, {
    constexpr uint32_t kCreateObject = 1, kObjectEvent = 3, kEndOfTick = 7;  // the kinds that are dealt with here
    const uint32_t events = ctx.r3.u32;
    uint32_t result = events;
    if (Load8(events) == 0 || int32_t(Load32(events + 12)) <= 0)
        return result;
    GuestFrame frame(ctx, base, 1264);
    const uint32_t stream = frame.Address(0), message = frame.Address(160);

    uint32_t event = Load32(events + 20);
    while (event != 0)
    {
        const uint32_t kind = Load32(event), size = Load32(event + 8), bytes = Load32(event + 12);
        const auto Handler = [&](uint32_t which) { return Load32(Load32(kSimulation + 28) + which * 4); };
        if (kind == kCreateObject)
        {
            Call(ctx, base, memory_fill, message, 0u, 1044u);
            result = Call(ctx, base, event_block_read, bytes, size, message);
            if (True(result))
            {
                const uint32_t first = Load32(message + 4), second = Load32(message + 1040);
                result = CallMethod(ctx, base, Handler(Load32(message) + 34), 52, first, int32_t(first) > 0 ? message + 8 : 0, second,
                                 int32_t(second) > 0 ? message + 16 : 0);
            }
        }
        else if (kind == kObjectEvent)
        {
            // Only in two kinds of film or game
            if (uint32_t(int32_t(int8_t(Load8(TlsSlot(ctx, kGame) + 20)))) - 4 <= 1)
            {
                Call(ctx, base, memory_fill, message, 0u, 1040u);
                result = Call(ctx, base, thing_block_read_change, bytes, size, message);
                if (True(result))
                    result = CallMethod(ctx, base, Handler(Load32(message) + 1), 104, Load32(message + 4), Load32(message + 8),
                                     Load32(message + 1036), message + 12);
            }
        }
        else if (kind == kEndOfTick)
        {
            // One bit says if the game goes on. When it was read well and is 0, the game stops
            Store32(stream + 12, 1);
            Store32(stream + 8, size);
            Store32(stream, bytes);
            Store32(stream + 4, bytes + size);
            Call(ctx, base, bitstream_reset, stream, 0u);
            Call(ctx, base, bitstream_reset, stream, 3u);
            // Read it from the message, each number with as many bits as it was written with
            result = Call(ctx, base, bitstream_read_bits, stream, 1u);
            if (!IsBroken(stream) && result == 0)
                result = Call(ctx, base, game_set_simulation_kind, 4u);
            Store32(stream + 16, 5);
        }
        else if (kind >= 2 && kind <= 11)
        {
            PPCFunc* const handlers[12] = { nullptr, nullptr, thing_block_apply_new, nullptr, thing_block_apply_deleted,
                thing_block_apply_owner, simulation_handle_step, nullptr, player_receive_respawn_wish, player_change_receive,
                simulation_entities_receive_deleted, forge_request_receive };
            result = Call(ctx, base, handlers[kind], event);
        }
        // Handling an event may have ended all of it
        event = Load8(events) != 0 ? Load32(event + 4) : 0;
    }
    return result;
})

// Is an object alone, so that the game may take it away? It must be old enough, no player may be near or look at it, and no enemy may be
// near.
//   In:  r3 object {.., +376 its team, .., +908 since when}
//   Out: r3 = 1 or 0
// (name unconfirmed)
H3_REPLACE_INT(820A95B0, object_is_forgotten, {
    constexpr uint32_t kPlayerTypes = 32;  // the kind of object that stands for a player's eyes
    constexpr uint32_t kUsualSeconds = 0x8202A1A4, kUsualNear = 0x82024264, kUsualFarAway = 0x82022850;
    const uint32_t object = ctx.r3.u32, data = Data(ctx, object);
    ppc::FlushModeOff flushModeOff(ctx);
    // The level's shared data may have other limits
    double seconds = Real(kUsualSeconds), nearSight = Real(kUsualNear), nearIdle = nearSight, nearBusy = Real(kUsualFarAway);
    if (const uint32_t globals = Load32(kGameGlobalsTag); globals != 0 && int32_t(Load32(globals + 200)) > 0)
    {
        const uint32_t limits = Load32(globals + 204) + 404;
        seconds = Real(limits);
        nearSight = Real(limits + 4);
        nearIdle = Real(limits + 8);
        nearBusy = Real(limits + 12);
    }
    const uint32_t time = TlsSlot(ctx, kGameTime);
    const int32_t age = int32_t(Load32(time + 12) - Load32(data + 908));
    if (age < ppc::Fctiwz(Single(double(Short(time + 4)) * seconds + Real(kHalf))))
        return 0;

    GuestFrame frame(ctx, base, 192);
    const uint32_t direction = frame.Address(0), place = frame.Address(8), other = frame.Address(32), search = frame.Address(64);
    Call(ctx, base, object_get_origin, object, place);
    BeginObjectSearch(search, kPlayerTypes);
    // Go through all objects of the kinds that are wanted
    while (True(Call(ctx, base, object_iterator_next, search)))
    {
        // Is it in front of that one? Only the direction seen from above counts
        Call(ctx, base, object_get_origin, Load32(search + 20), other);
        const uint32_t looker = Load32(search);
        double x = Real(looker + 120), y = Real(looker + 124);
        const double length = Single(std::sqrt(Single(y * y + Single(x * x))));
        if (!(std::fabs(length) < Real(kAlmostNothing)))
        {
            const double scale = Single(Real(kOne) / length);
            x = Single(scale * x);
            y = Single(y * scale);
        }
        StoreFloat(direction, x);
        StoreFloat(direction + 4, y);
        ctx.f1.f64 = nearSight;
        if (True(Call(ctx, base, point2d_is_near_line, place, other, direction)))
            return 0;
    }

    // Now all actors of the AI. "other" has the walk through their list
    if (Load8(TlsSlot(ctx, tls::kAiGlobals) + 1) != 0)
    {
        Store32(other + 12, kNone);
        Store32(other + 8, kNone);
        Store32(other + 4, TlsSlot(ctx, kActorSquads));
    }
    const double x = Real(place), y = Real(place + 4), z = Real(place + 8);
    while (const uint32_t group = Call(ctx, base, ai_iterator_next, other))
    {
        // {.., +4 where it is, .., +18 (2 bytes) its team, .., +36 (byte) in use, .., +60 (2 bytes) how many of it fight}
        if (Load8(group + 36) == 0 || !True(Call(ctx, base, teams_are_enemies, Load32(data + 376), uint32_t(Short(group + 18)))))
            continue;
        const double limit = Short(group + 60) > 0 ? nearBusy : nearIdle;
        const double dy = Single(Real(group + 8) - y), dz = Single(Real(group + 12) - z), dx = Single(Real(group + 4) - x);
        const double square = Single(dx * dx + Single(dz * dz + Single(dy * dy)));
        if (Single(std::sqrt(square)) < limit)
            return 0;
    }
    return 1;
})

// In which zone of an actor's view is a place that belongs to somebody whom it knows of?
//   In:  r3 actor; r4 what it knows about that one; r5 1: the actor is careful; r6 how much is in the way; r7 the actor's eyes; r8 the
//        place; r9 where to put if it was too far away, or 0
//   Out: r3 = 0 not at all, 1 at the edge, 2 well, 3 well and near (see view_zone_get, 820B1168)
// (name unconfirmed)
H3_REPLACE_INT(820B0F40, actor_view_zone_of_known, {
    constexpr uint32_t kUnits = 4099, kPropSize = 60, kTrackingSize = 256, kTargetSize = 196;
    constexpr uint32_t kHidden = 0x82022838, kMostlyHidden = 0x82022510, kLongAgo = 0x8202A1A4;  // 0.05, 0.8 and 4 seconds
    const uint32_t handle = ctx.r3.u32, careful = ctx.r5.u32, inTheWay = ctx.r6.u32, eyes = ctx.r7.u32, place = ctx.r8.u32, tooFarAt = ctx.r9.u32;
    const uint32_t prop = TlsElement(ctx, kProps, ctx.r4.u32, kPropSize), actor = Actor(ctx, handle);
    // What is remembered about that one: the actor's own memory, or what all share
    const uint32_t tracking = Load32(prop + 20);
    const uint32_t memory = tracking != kNone ? TlsElement(ctx, kTrackings, tracking, kTrackingSize) + 4
                                              : TlsElement(ctx, kTargets, Load32(prop + 12), kTargetSize) + 84;
    GuestFrame frame(ctx, base, 96);
    const uint32_t unit = Call(ctx, base, object_try_and_get_and_verify_type, Load32(prop + 16), kUnits);
    const int32_t knowledge = Byte(prop + 2);
    const bool isCareful = True(careful), isFirst = knowledge == 1;
    bool isUnseen = True(Call(ctx, base, actor_is_blind, handle));
    if (unit != 0 && Load8(prop + 6) == 255 && Load32(memory + 68) == kNone)
    {
        // It is hard to see (camouflage): the actor needs to know of it already
        const double camouflage = Real(unit + 856);
        if (camouflage > Real(isCareful ? kHidden : kMostlyHidden))
            isUnseen = isUnseen || isFirst || (isCareful && Real(prop + 52) > Real(kLongAgo));
    }
    if (isUnseen)
        return 0;

    // Does the direction in which it looks matter? Not in a few states, in which it knows where to look
    const int32_t order = Short(actor + 4), interest = Byte(prop + 28);
    bool usesAngles = true;
    if (Load16(actor + 908) == 4 || order == 15 || order == 20)
        usesAngles = false;
    else if (!isFirst && knowledge != 3 && knowledge != 7)
        usesAngles = false;
    else if (interest == 1 || interest == 2)
        usesAngles = false;
    else if (order == 24 && knowledge == 3)
        usesAngles = false;
    return Call(ctx, base, view_zone_get, handle, eyes, place, place + 12, inTheWay, uint32_t(usesAngles), careful, tooFarAt);
})

// Lets an actor begin a behavior at one level. What it did there and at all deeper levels ends first.
//   In:  r3 actor {.., +116 the data of its behaviors, .., +628 per level where they begin (2 bytes), +644 (2 bytes) the deepest level};
//        r4 level; r5 behavior; r6 the data to begin with, or 0
//   Out: r3 = 1, or 0 when the behavior didn't want to begin
// (name unconfirmed)
H3_REPLACE_INT(820B7348, actor_behavior_begin, {
    // Places in a behavior's description {.., +2 (2 bytes) 1: it has its data ready, .., +24 may it begin?, +28 it ends}
    constexpr uint32_t kKind = 2, kBegin = 24, kEnd = 28;
    const uint32_t handle = ctx.r3.u32, level = ctx.r4.u32, behavior = ctx.r5.u32, begin = ctx.r6.u32, actor = Actor(ctx, handle);
    const int32_t wantedLevel = int16_t(level);
    const uint32_t entry = kBehaviorTable + uint32_t(int32_t(int16_t(behavior))) * 12, description = Load32(entry);
    // Where the data of the behavior at a level is, or 0 {(2 bytes) which one, +2 (2 bytes), +4 (2 bytes) a deeper one begins, +8 since
    // when, ..}
    const auto DataAt = [&](int32_t which) {
        return which < 0 || which >= kLevels ? 0 : actor + uint32_t(Short(actor + 628 + uint32_t(which) * 2)) + 116;
    };
    GuestFrame frame(ctx, base, 128);
    if (begin != 0)
        Store16(begin, behavior);
    uint32_t mayBegin = 1;
    if (const uint32_t ask = Load32(description + kBegin); ask != 0)
        mayBegin = CallIndirect(ctx, base, ask, handle, begin);
    if (!True(mayBegin))
        return mayBegin;

    // From the deepest one up
    for (int32_t which = Short(actor + 644); which >= wantedLevel; which = int16_t(which - 1))
    {
        const int32_t old = DataAt(which) != 0 ? Short(DataAt(which)) : -1;
        if (old >= 0 && old < kBehaviorCount)
            if (const uint32_t oldDescription = Load32(kBehaviorTable + uint32_t(old) * 12); oldDescription != 0
                && Load32(oldDescription + kEnd) != 0)
                CallIndirect(ctx, base, Load32(oldDescription + kEnd), handle, DataAt(which));
        const uint32_t data = DataAt(which);
        Store16(data, kNone);
        Store32(data + 8, kNone);
        Store16(data + 4, 0);
        Store16(actor + 628 + uint32_t(which) * 2, kNone);
    }

    Store16(actor + 644, level);
    const uint32_t data = Call(ctx, base, actor_behavior_state_at_depth, actor, level);
    if (data == 0)
        return mayBegin;
    if (begin != 0)
    {
        if (Load16(description + kKind) == 1)
            Store16(begin + 2, kNone);
        Call(ctx, base, memory_copy, data, begin, uint32_t(Short(entry + 4)));
    }
    else
    {
        Store16(data + 2, kNone);
        Store16(data, behavior);
    }
    Store32(data + 8, Load32(TlsSlot(ctx, kGameTime) + 12));
    // The one above it has a new one inside
    if (wantedLevel > 0)
        Store16(DataAt(int16_t(wantedLevel - 1)) + 4, 1);
    return mayBegin;
})

// How long does an actor have to wait after a grenade before it can throw the next one?
//   In:  r3 actor
//   Out: f1 = seconds; less with a higher difficulty. Two skulls of the campaign have a time of their own
// (name unconfirmed)
H3_REPLACE_FLOAT(820C3EC0, actor_get_grenade_delay, {
    constexpr uint32_t kCampaign = 1, kToughLuck = 4, kCatch = 8;  // a kind of game; two of its skulls, one bit each
    constexpr uint32_t kDelayByDifficulty = 24, kFourSeconds = 0x8202A1A4;
    GuestFrame frame(ctx, base, 16);
    const uint32_t grenade = Call(ctx, base, actor_get_current_grenade_properties, ctx.r3.u32), game = TlsSlot(ctx, kGame);
    const bool isCampaign = Load32(game + 16) == kCampaign;
    const uint32_t skulls = isCampaign ? Load32(game + 340) : 0;
    // Catch: no wait, they throw all the time. Tough Luck: always 4 seconds
    if ((skulls & kCatch) != 0)
        return Real(kZero);
    if ((skulls & kToughLuck) != 0)
        return Real(kFourSeconds);
    // The time in the tag, times what the difficulty makes of it. Outside of the campaign it is the usual difficulty (1)
    const uint32_t difficulty = isCampaign ? uint32_t(Short(game + 332)) : 1;
    Call(ctx, base, game_difficulty_get_real_value, kDelayByDifficulty, difficulty);
    ppc::FlushModeOff flushModeOff(ctx);
    return ctx.f1.f64 * Real(grenade + 40);
})
