// Who is in a session (joining, leaving, waiting in the row), the connections between the consoles, and how the state of a match gets
// from the host to the others.
//
// They call other functions of the game or change its memory, in the same order as the original.
// H3Native/README.md explains how to read these functions; names are guesses.

#include "cseries/random_seeds.h"
#include "game/network_clock.h"
#include "game/open_sessions.h"
#include "game/shared_values.h"
#include "objects/call_helpers.h"
#include "replace.h"
#include "types/shared_things_names.h"
#include "types/simulation_kinds.h"
#include "types/variables_levels.h"
#include "types/variables_matches.h"
#include "types/variables_menus.h"
#include "types/variables_network.h"
#include "types/variables_program.h"

#include <bit>
#include <cmath>
#include <cstdint>

H3_GAME_FUNCTION(82080608, system_milliseconds);
H3_GAME_FUNCTION(82080618, game_in_progress);
H3_GAME_FUNCTION(82082070, csstrncpy);
H3_GAME_FUNCTION(82082308, text_print_256);
H3_GAME_FUNCTION(82082370, text_format_values);
H3_GAME_FUNCTION(82084740, data_iterator_next);
H3_GAME_FUNCTION(82085528, datum_delete);
H3_GAME_FUNCTION(82090958, simulation_is_ready);
H3_GAME_FUNCTION(820980E8, masked_entry_next);
H3_GAME_FUNCTION(820A1970, player_action_clear);
H3_GAME_FUNCTION(820A39F0, game_tick);
H3_GAME_FUNCTION(820AC7C0, datum_try_and_get);
H3_GAME_FUNCTION(820D5C20, player_next_user_get);
H3_GAME_FUNCTION(82139E20, voice_set_outputs);
H3_GAME_FUNCTION(821AAF98, string_length_256);
H3_GAME_FUNCTION(821AB178, wide_text_print);
H3_GAME_FUNCTION(821AB1F0, string16_to_utf8);
H3_GAME_FUNCTION(821B8CA0, game_set_simulation_kind);
H3_GAME_FUNCTION(821E0818, player_belongs_to_this_console);
H3_GAME_FUNCTION(821E4640, main_request_menu);
H3_GAME_FUNCTION(821E4FD0, text_get_length_up_to_128);
H3_GAME_FUNCTION(82221228, bitstream_write_memory);
H3_GAME_FUNCTION(82221398, bitstream_write_bool);
H3_GAME_FUNCTION(82221480, bitstream_write_bits);
H3_GAME_FUNCTION(82245FB8, match_statistics_make_changes);
H3_GAME_FUNCTION(8239F290, simulation_world_flag_get);
H3_GAME_FUNCTION(8239FF30, simulation_view_delete);
H3_GAME_FUNCTION(823A0350, network_session_begin_end);
H3_GAME_FUNCTION(823A0E00, network_get_local_address);
H3_GAME_FUNCTION(823A0FD8, network_addresses_are_same_console);
H3_GAME_FUNCTION(823A1398, network_address_get_text);
H3_GAME_FUNCTION(823A72D0, network_get_nat_type);
H3_GAME_FUNCTION(823AEFA0, entities_mark_new);
H3_GAME_FUNCTION(823AF2C0, simulation_queue_add_game_event);
H3_GAME_FUNCTION(823AF6A8, simulation_queue_add_begin);
H3_GAME_FUNCTION(823B0658, simulation_queue_add_new_things);
H3_GAME_FUNCTION(823B52F8, active_session_get_map_variant);
H3_GAME_FUNCTION(823B5FA8, connection_construct);
H3_GAME_FUNCTION(823BC948, simulation_world_begin);
H3_GAME_FUNCTION(823BCDE8, simulation_world_end);
H3_GAME_FUNCTION(823BD140, simulation_tell_ready);
H3_GAME_FUNCTION(823BD380, simulation_get_ticks_to_play);
H3_GAME_FUNCTION(823BD618, simulation_slot_begin);
H3_GAME_FUNCTION(823BEF68, session_slots_clear);
H3_GAME_FUNCTION(823BF128, simulation_slots_begin);
H3_GAME_FUNCTION(823BF1C8, simulation_host_has_failed);
H3_GAME_FUNCTION(823BF3D8, simulation_queue_add_update);
H3_GAME_FUNCTION(823BFB50, session_stop);
H3_GAME_FUNCTION(823BFD00, simulation_wait_for_consoles_begin);
H3_GAME_FUNCTION(823BFD70, simulation_run_begin);
H3_GAME_FUNCTION(823C4898, text_print_1536);
H3_GAME_FUNCTION(823C4900, text_get_length_up_to_1536);
H3_GAME_FUNCTION(823C8C80, bitstream_write_player_choices);
H3_GAME_FUNCTION(823C9170, bitstream_write_player_look);
H3_GAME_FUNCTION(823C9730, session_members_clear);
H3_GAME_FUNCTION(823C9928, session_add_console);
H3_GAME_FUNCTION(823C9C78, session_find_console_by_address);
H3_GAME_FUNCTION(823C9E28, session_find_console_by_secure_address);
H3_GAME_FUNCTION(823C9F90, bit_vector16_first_set);
H3_GAME_FUNCTION(823C9FE0, bit_vector16_next_set);
H3_GAME_FUNCTION(823CA610, session_find_player);
H3_GAME_FUNCTION(823CA6C8, session_place_add_player);
H3_GAME_FUNCTION(823CA8A0, session_remove_player_at);
H3_GAME_FUNCTION(823CA988, session_fill_player_place);
H3_GAME_FUNCTION(823CAAD8, session_set_player_facts);
H3_GAME_FUNCTION(823CC510, session_row_remove);
H3_GAME_FUNCTION(823CC6C0, session_row_find);
H3_GAME_FUNCTION(823CD4F8, session_join_begin);
H3_GAME_FUNCTION(823CD980, session_set_who_may_join);
H3_GAME_FUNCTION(823CE568, session_remove_machine);
H3_GAME_FUNCTION(823CE808, session_close);
H3_GAME_FUNCTION(823CF648, session_would_be_too_full);
H3_GAME_FUNCTION(823D03A8, session_drop_console);
H3_GAME_FUNCTION(823D16C8, party_status_get_text_index);
H3_GAME_FUNCTION(823D1B38, session_test_join_request);
H3_GAME_FUNCTION(823D1D68, session_send_join_refuse);
H3_GAME_FUNCTION(823D2510, friends_search_destroy);
H3_GAME_FUNCTION(823D6678, match_watcher_add_console);
H3_GAME_FUNCTION(823D71E8, simulation_view_send);
H3_GAME_FUNCTION(823D7410, simulation_view_set_state);
H3_GAME_FUNCTION(823D81F0, simulation_view_give_up);
H3_GAME_FUNCTION(823D9568, connection_send);
H3_GAME_FUNCTION(823D9BF8, connection_has_voice);
H3_GAME_FUNCTION(823D9E28, connection_answer);
H3_GAME_FUNCTION(823D9EA0, connection_get_or_open);
H3_GAME_FUNCTION(823DA2E8, connection_close);
H3_GAME_FUNCTION(823DB510, connection_clear_address);
H3_GAME_FUNCTION(823DB638, connection_get_address_state);
H3_GAME_FUNCTION(823DD2E8, playlist_get_least_players);
H3_GAME_FUNCTION(823DD348, playlist_get_most_players);
H3_GAME_FUNCTION(823DE348, matchmaking_choose_party_sizes);
H3_GAME_FUNCTION(823DEEB8, search_wish_set);
H3_GAME_FUNCTION(823EE0B8, packet_limit_size);
H3_GAME_FUNCTION(823EE8A8, view_add_message);
H3_GAME_FUNCTION(823F78C0, shared_values_clear_all);
H3_GAME_FUNCTION(823F8048, shared_values_name_all);
H3_GAME_FUNCTION(823FD310, sessions_find_by_id);
H3_GAME_FUNCTION(823FD6F8, system_session_create_as_guest);
H3_GAME_FUNCTION(823FD888, system_session_dispose);
H3_GAME_FUNCTION(823FDAD0, system_session_add_players);
H3_GAME_FUNCTION(823FE230, system_session_get_description);
H3_GAME_FUNCTION(823FE418, system_session_get_id);
H3_GAME_FUNCTION(8240A358, shared_thing_get_all_changes);
H3_GAME_FUNCTION(82411610, countdown_note);
H3_GAME_FUNCTION(82416858, thing_list_change_all);
H3_GAME_FUNCTION(82417E48, channel_open);
H3_GAME_FUNCTION(82419420, match_contents_add_kind);
H3_GAME_FUNCTION(8241A780, shared_thing_note_change_for_console);
H3_GAME_FUNCTION(8241BAC8, thing_set_state);
H3_GAME_FUNCTION(8241EE88, voice_pieces_write);
H3_GAME_FUNCTION(82423C70, join_players_write);
H3_GAME_FUNCTION(8243C8B0, rate_counter_initialize);
H3_GAME_FUNCTION(8243CBF0, time_window_clear);
H3_GAME_FUNCTION(8243CEB8, matchmaking_describe_group);
H3_GAME_FUNCTION(8257B530, skill_values_update);
H3_GAME_FUNCTION(8257B878, playlist_get_skill_distance);
H3_GAME_FUNCTION(8258CB80, RtlFreeHeap);
H3_GAME_FUNCTION(8258D720, library_global_get);
PPC_EXTERN_FUNC(sub_8258DEC0);
H3_GAME_FUNCTION(8258E5C0, memory_fill);  // memset
H3_GAME_FUNCTION(8258F5B0, game_wcsncmp);  // wcsncmp
H3_GAME_FUNCTION(82609B40, XNetQosRelease);
H3_GAME_FUNCTION(826BDCF8, XSessionSearchByID);

namespace
{
    using namespace h3::native::objects::call_helpers;
    namespace world_kinds = h3::native::simulation_world;
    namespace simulation = h3::native::simulation;
    using namespace h3::native::vars;
    namespace objects = h3::native::objects;
    namespace ppc = h3::native::cseries::ppc;
    using namespace h3::native::cseries::random_seeds;
    namespace game_events = h3::native::game_events;
    using h3::native::game::Now;
    using h3::native::Call;
    using h3::native::GuestFrame;
    using h3::native::game::open_sessions::OpenSession;
    using objects::Load16;
    using objects::Load32;
    using objects::Load8;
    using objects::ShiftBit;
    using objects::Single;
    using objects::TlsSlot;

    namespace shared_things = h3::native::shared_things;
    namespace shared_events = h3::native::shared_events;

    // Places in the game's memory
    constexpr uint32_t kLowestSkill = 0x820266F4;  // 1, the lowest skill that there is
    constexpr uint32_t kHighestSkill = 0x820266F8;  // 50, the highest one
    constexpr uint32_t kForgeKindFunctions = 0x82045920;  // the functions of the kind of shared thing for Forge (see simulation_type_collection_fill)
    constexpr uint32_t kProgramVersion = 0x8279E200;  // the version of the game; consoles with different ones can't play together
    constexpr uint32_t kSpeedLimit = 0x827ADAE4;  // how many bytes a second are allowed
    constexpr uint32_t kIsOnceMade = 0x827C88A0;  // bit 0: the kind for Forge was made
    constexpr uint32_t kIsMenuWanted = 0x82808571;  // 1: the menu shall be shown
    constexpr uint32_t kTimeBetweenJoinRequests = 0x8280959C;  // in milliseconds
    constexpr uint32_t kTimeBetweenJoinAborts = 0x828095B0;  // in milliseconds
    constexpr uint32_t kForgeKindNumber = 0x8280A38C;  // its number, 6
    constexpr uint32_t kPieceSize = 0x83093268;  // how large the pieces are in which something large is sent
    constexpr uint32_t kForgeKind = 0x8319A490;  // the object of functions for the shared things of Forge

    // The row of the players who want to join is a ring of 4 places: +20192 of the members is its first place, +20196 where it ends
    constexpr uint32_t kRow = 19264, kRowBytes = 232;
    uint32_t NextInRow(uint32_t place) { return uint32_t(int32_t(place + 1) % 4); }
}

// Prepares the place of a player in the state that all consoles share: who it is, and who decides what they do.
//   In:  r3 simulation
//        r4 playerNumber
//        r5 kindOfSimulation: a kind of types/simulation_kinds.h: 1 alone, 2 and 3 when all consoles calculate the match, 4 and 5 when only the host
// does
// (name unconfirmed)
H3_REPLACE_INT(823BD618, simulation_slot_begin, {
    const uint32_t simulation = ctx.r3.u32, playerNumber = ctx.r4.u32, kindOfSimulation = ctx.r5.u32;
    GuestFrame frame(ctx, base, 48);
    constexpr uint32_t kSlotSize = 160, kPlayerSize = 880;
    // Who decides what a player here does (this console, or the host), and what one at another console does (that console, this one, the host)
    enum Who : uint32_t { kThisConsole = 0, kHost = 1, kTheirConsole = 3, kThisForThem = 4, kHostForThem = 5 };
    const bool isHere = True(Call(ctx, base, player_belongs_to_this_console, playerNumber));
    uint32_t whoDecides = kThisConsole;
    switch (kindOfSimulation)
    {
    case simulation::kLocal:
        break;
    case simulation::kSynchronousClient:
    case simulation::kSynchronousServer:
        // All consoles calculate the whole game
        whoDecides = isHere ? kThisConsole : kTheirConsole;
        break;
    case simulation::kClient:
        whoDecides = isHere ? kHost : kHostForThem;
        break;
    default:
        whoDecides = isHere ? kThisConsole : kThisForThem;
        break;
    }
    // Goes through the player's controllers, but does nothing with them
    if (playerNumber != kNone)
    {
        uint32_t user = kNone;
        do
            user = Call(ctx, base, player_next_user_get, playerNumber, user);
        while (user != kNone);
    }
    const uint32_t number = playerNumber & 0xFFFF, slot = simulation + 148 + number * kSlotSize;
    const uint32_t player = TlsElement(ctx, kPlayers, playerNumber, kPlayerSize);
    Store32(slot, number);
    Store32(slot + 4, playerNumber);
    Store32(slot + 8, whoDecides);
    // Which player and which console it is
    CopyBytes(slot + 12, player + 8, 8);
    CopyBytes(slot + 20, player + 20, 6);
    Store32(slot + 28, simulation);
    Store8(slot + 32, 0);
    const uint32_t kind = Load32(simulation + 8);
    Store32(slot + 36, kNone);
    Store8(slot + 33, h3::native::simulation_world::IsClient(kind) ? 1 : 0);
    // They do nothing yet
    const uint32_t action = slot + 40;
    Call(ctx, base, player_action_clear, action);
    return action;
})

// Takes what the players do in a tick from the host, and plays at once what this console still has to catch up on.
//   In:  r3 simulation
//        r4 update: +0 its number
//        r5 updateSize
//   Out: r3 = 1 if it was taken
H3_REPLACE_INT(823BDB40, simulation_receive_update, {
    const uint32_t simulation = ctx.r3.u32, update = ctx.r4.u32, updateSize = ctx.r5.u32;
    GuestFrame frame(ctx, base, 48);
    const uint32_t updateState = Load32(simulation + 5020);
    uint32_t numberWanted = 0;
    // Which update must come next?
    if (updateState == 1)
        numberWanted = Load32(simulation + 5024);
    else if (updateState == 0)
        numberWanted = Load32(simulation + 5024) + 1;
    else
        numberWanted = Load32(simulation + 5016);
    const uint32_t hasFailed = Call(ctx, base, simulation_host_has_failed, simulation);
    if (!True(hasFailed) && ((numberWanted == kNone || Load32(update) == numberWanted)
        && (Load32(simulation + 24) == 4 || Load8(simulation + 37) != 0)))
    {
        const uint32_t isAdded = Call(ctx, base, simulation_queue_add_update, simulation, update, updateSize);
        // No room for it
        if (!True(isAdded))
        {
            Store8(kSimulationLostEvents, 1);
            return 0;
        }
        if (Load8(simulation + 37) == 0)
            return 1;
        // As far as it knows
        while (True(Call(ctx, base, game_in_progress)))
        {
            const uint32_t isReady = Call(ctx, base, simulation_is_ready);
            if (True(isReady))
                break;
            const uint32_t isFlagSet = Call(ctx, base, simulation_world_flag_get, simulation);
            if (True(isFlagSet))
                break;
            const uint32_t ticksToPlay = Call(ctx, base, simulation_get_ticks_to_play, simulation, 0u, 0u);
            if (int32_t(ticksToPlay) <= 0)
                break;
            Call(ctx, base, game_tick);
        }
        return 1;
    }
    // Out of order: tells the host that it isn't ready
    Call(ctx, base, simulation_tell_ready, simulation, 0u);
    return 0;
})

// Prepares the places of all players in the state that all consoles share.
//   In:  r3 simulation
//        r4 kindOfSimulation
// (name unconfirmed)
H3_REPLACE_INT(823BF128, simulation_slots_begin, {
    const uint32_t simulation = ctx.r3.u32, kindOfSimulation = ctx.r4.u32;
    GuestFrame frame(ctx, base, 48);
    Call(ctx, base, session_slots_clear, simulation);
    // Go through the table of players
    const uint32_t search = frame.Address(4);
    BeginTableSearch(search, TlsSlot(ctx, kPlayers));
    const auto NextPlayer = [&]
    {
        const uint32_t player = Call(ctx, base, data_iterator_next, search);
        Store32(frame.Address(0), player);
        return player;
    };
    for (uint32_t player = NextPlayer(); player != 0; player = NextPlayer())
    {
        // Bit 1: this player has left the game, and needs no place
        if ((Load32(player + 4) & 2) == 0)
            Call(ctx, base, simulation_slot_begin, simulation, Load32(search + 4), kindOfSimulation);
    }
    return 0;
})

// This console was the host of a match, and another one takes over: begins the shared state anew, and follows that console.
//   In:  r3 simulation
//   Out: r3 = 1 if it was possible
// (name unconfirmed)
H3_REPLACE_INT(823BF710, simulation_change_to_client, {
    const uint32_t simulation = ctx.r3.u32;
    GuestFrame frame(ctx, base, 336);
    const uint32_t kind = Load32(simulation + 8);
    if (kind != h3::native::simulation_world::kSynchronousHost && kind != h3::native::simulation_world::kDistributedHost)
        return 0;  // from others nothing can be handed over
    // Either every console calculates the whole match: then only the kind changes. Or this one has told the others what happens to each thing
    const bool allCalculate = kind == h3::native::simulation_world::kSynchronousHost;
    const uint32_t newRole = allCalculate ? h3::native::simulation::kSynchronousClient : h3::native::simulation::kClient;
    // Keep what stays the same
    const uint32_t settings = Load32(simulation), session = Load32(simulation + 4), startNumber = Load32(simulation + 20);
    const uint32_t ownAddress = simulation + 13, keptAddress = frame.Address(0);
    CopyBytes(keptAddress, ownAddress, 6);
    const uint32_t wasReady = Load8(simulation + 54);
    // End the old state, and begin the new one
    Call(ctx, base, simulation_world_end, simulation);
    if (Load8(kKeepsStatistics) != 0)
        Store8(kKeepsStatistics, 0);
    if (allCalculate)
        Call(ctx, base, game_set_simulation_kind, newRole);
    const uint32_t types = Load32(kSimulationTypes);
    Store8(kSimulationIsStarting, 0);
    Call(ctx, base, simulation_world_begin, simulation, newRole, 0u, allCalculate ? 1u : 0u, types, settings, session);
    if (!allCalculate)
    {
        // Note for all consoles that it goes on, and which things there are
        const uint32_t things = frame.Address(16);
        Call(ctx, base, simulation_queue_add_begin);
        Call(ctx, base, simulation_queue_add_game_event, game_events::kRestart);
        Call(ctx, base, entities_mark_new, things);
        Call(ctx, base, simulation_queue_add_new_things, things);
    }
    CopyBytes(ownAddress, keptAddress, 6);
    Store32(simulation + 20, startNumber);
    Store8(simulation + 12, 1);
    // The places of the players
    Call(ctx, base, simulation_slots_begin, simulation, newRole);
    if (wasReady != 0)
        Store8(simulation + 54, 1);
    return 1;
})

// This console becomes the host of a match that goes on: begins the shared state anew, with itself as the one who decides.
//   In:  r3 simulation
//   Out: r3 = 1 if it was possible
// (name unconfirmed)
H3_REPLACE_INT(823BF8F8, simulation_change_to_host, {
    const uint32_t world = ctx.r3.u32;
    constexpr uint32_t kAddress = 13, kAddressSize = 6;
    GuestFrame frame(ctx, base, 64);
    const uint32_t kind = Load32(world + 8);
    if (kind == h3::native::simulation_world::kDistributedClient)
    {
        // The old host has told it what happens. So it knows all things already, and only has to take them over
        Call(ctx, base, session_stop, world);
        Store32(world + 8, h3::native::simulation_world::kDistributedHost);
        Call(ctx, base, simulation_queue_add_game_event, game_events::kBecomeHost);
        Call(ctx, base, thing_list_change_all, Load32(world + 4));
        Call(ctx, base, simulation_queue_add_game_event, game_events::kMatchGoesOn);
        Call(ctx, base, simulation_slots_begin, world, uint32_t(simulation::kHost));
        return 1;
    }
    // In the other kind every console calculates the whole match, so this one can go on as the host, if all is well
    if (kind != h3::native::simulation_world::kSynchronousClient || True(Call(ctx, base, simulation_host_has_failed, world)))
        return 0;
    // Begin the state anew, but keep what stays the same: the settings, the session, the number of the start, the own address and whether it was
    // ready
    const uint32_t settings = Load32(world), session = Load32(world + 4), startNumber = Load32(world + 20), wasReady = Load8(world + 54);
    const uint32_t kept = frame.Address(0);
    CopyBytes(kept, world + kAddress, kAddressSize);
    Call(ctx, base, simulation_world_end, world);
    Call(ctx, base, game_set_simulation_kind, uint32_t(simulation::kSynchronousServer));
    Call(ctx, base, simulation_world_begin, world, uint32_t(h3::native::simulation_world::kSynchronousHost), 0u, 0u, Load32(kSimulationTypes),
        settings, session);
    CopyBytes(world + kAddress, kept, kAddressSize);
    Store32(world + 20, startNumber);
    Store8(world + 12, 1);
    Call(ctx, base, simulation_slots_begin, world, uint32_t(simulation::kSynchronousServer));
    if (wasReady != 0)
        Store8(world + 54, 1);
    // Wait for the others
    Call(ctx, base, simulation_wait_for_consoles_begin, world, 0u);
    Call(ctx, base, simulation_run_begin, world);
    return 1;
})

// Sets how loud a voice sounds from each of the six speakers.
//   In:  r3 voiceNumber
//        r4 volumes: six numbers
H3_REPLACE_INT(823C0FB0, voice_set_speaker_volumes, {
    const uint32_t voiceNumber = ctx.r3.u32, volumes = ctx.r4.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 96);
    constexpr uint32_t kSpeakers = 6;
    // Not without the part of the program that plays voices
    if (Load8(kVoicesAreReady) == 0)
        return 0;
    // Six pairs: a speaker and its volume
    const uint32_t list = frame.Address(0), input = frame.Address(8), voices = frame.Address(16), pairs = frame.Address(32);
    for (uint32_t speaker = 0; speaker < kSpeakers; ++speaker)
    {
        Store8(pairs + speaker * 8, speaker);
        StoreFloat(pairs + speaker * 8 + 4, Real(volumes + speaker * 4));
    }
    // {how many voices: 1, +4 the voices}, a voice {its number: 0, +4 its outputs}, its outputs {how many: 6, +4 the pairs}
    Store8(list, kSpeakers);
    Store32(list + 4, pairs);
    Store8(input, 0);
    Store8(voices, 1);
    Store32(frame.Address(12), list);
    Store32(voices + 4, input);
    Call(ctx, base, voice_set_outputs, Load32(kVoiceOutputs + voiceNumber * 8), voices);
    return 0;
})

// Makes the first lines of a request that sends a file to a web server.
//   In:  r3 stream: the request: {.., +4 the page, .., +260 its head, .., +1800 more lines for the head, .., +2832 what kind the file is, .., +2864
//        its name, .., +3132 the size of the file, +3136 how much of it is left out, +3140 what stands in front of it, .., +3396 what stands
//        behind it, .., +3524, +3528 and +3532 the lengths of the three}
//   Out: r3 = how many letters
H3_REPLACE_INT(823C4270, http_post_stream_make_head, {
    constexpr uint32_t kLastLineText = 0x820450B0, kPartHeadText = 0x820450C8, kHeadText = 0x82045130;
    const uint32_t stream = ctx.r3.u32;
    GuestFrame frame(ctx, base, 32);
    const uint32_t lastLine = stream + 3396;
    Call(ctx, base, csstrncpy, lastLine, kLastLineText, 128u);
    Store8(stream + 3523, 0);
    // What stands behind the file
    const uint32_t lengthUpTo128 = Call(ctx, base, text_get_length_up_to_128, lastLine);
    Store32(stream + 3532, lengthUpTo128);
    const uint32_t partHead = stream + 3140;
    // What stands in front of it
    Call(ctx, base, text_print_256, partHead, kPartHeadText, stream + 2864, stream + 2832);
    const uint32_t partHeadSize = Call(ctx, base, string_length_256, partHead);
    const uint32_t lastLineSize = Load32(stream + 3532);
    Store32(stream + 3528, partHeadSize);
    // How long all of it will be: a server must know that before the first byte comes
    const uint32_t dataSize = Load32(stream + 3132);
    const uint32_t dataSkipped = Load32(stream + 3136);
    const uint32_t head = stream + 260;
    const uint32_t dataLeft = dataSize - dataSkipped;
    const uint32_t bodySize = dataLeft + lastLineSize;
    // The head with the whole size
    Call(ctx, base, text_print_1536, head, kHeadText, stream + 4, bodySize + partHeadSize, stream + 1800);
    const uint32_t lengthUpTo1536 = Call(ctx, base, text_get_length_up_to_1536, head);
    Store32(stream + 3524, lengthUpTo1536);
    return lengthUpTo1536;
})

// Writes a text with values in it, 1535 letters at most.
//   In:  r3 text: goes here
//        r4 pattern
H3_REPLACE_INT(823C4898, text_print_1536, {
    const uint32_t text = ctx.r3.u32, pattern = ctx.r4.u32;
    const uint32_t values = StoreArgumentList(ctx, 2);
    GuestFrame frame(ctx, base, 32);
    Call(ctx, base, text_format_values, text, 1535u, pattern, values);
    Store8(text + 1535, 0);
    return text;
})

// Puts together what the makers of the game hear about one player of a match: who it was, and whether the match counts for them.
//   In:  r3 player: which of the 16
//        r4 matchKind: the playlist {.., +28 how many seconds a match with teams lasts, +32 one without}
//        r5 match: the results of the match
//        r6 secondsPlayed: how long the player has been there
//        r7 facts: goes here, 288 bytes {account, +8 look and name, +280 seconds, +284 and +285 and +286 how it ended, +287 1}
// (name unconfirmed)
H3_REPLACE_INT(823C54E8, statistics_describe_player, {
    const uint32_t player = ctx.r3.u32, matchKind = ctx.r4.u32, match = ctx.r5.u32, secondsPlayed = ctx.r6.u32, facts = ctx.r7.u32;
    constexpr uint32_t kPlayers = 1072, kPlayerSize = 304, kLook = 16, kLookSize = 272, kAccount = 80, kIsTeamMatch = 96;  // in the results
    constexpr uint32_t kEnds = 6000, kEndSize = 1048;
    constexpr uint32_t kSeconds = 280, kEnd = 284, kHasLeft = 285, kCounts = 286;  // in the facts
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 64);
    Call(ctx, base, memory_fill, facts, 0u, 288u);
    Store8(facts + 287, 1);
    // Who it was
    const uint32_t entry = match + kPlayers + player * kPlayerSize, end = match + kEnds + player * kEndSize;
    Store64(facts, Load64(entry + kAccount));
    const uint32_t answer = Call(ctx, base, memory_copy, facts + 8, entry + kLook, kLookSize);
    // How it ended for them. The results have a number for each question; 2 and 3 both mean yes
    const auto IsYes = [&](uint32_t at) { return (Load16(end + at) & ~1u) == 2; };
    const bool hasLeft = IsYes(2);
    Store8(facts + kEnd, IsYes(0) ? 1 : 0);
    Store8(facts + kHasLeft, hasLeft ? 1 : 0);
    Store8(facts + kCounts, hasLeft && IsYes(4) ? 1 : 0);
    // They left before the end: did they play for half of the time at least?
    Store32(facts + kSeconds, hasLeft ? secondsPlayed : 0);
    if (hasLeft && int32_t(secondsPlayed) >= int32_t(Load32(matchKind + (Load8(match + kIsTeamMatch) != 0 ? 28 : 32))) / 2)
        Store8(facts + kCounts, 1);
    return answer;
})

// Packs the answer to a console that looks for games in the network: what is played here, by whom, and with which rules.
//   In:  r3 stream: where it is written, bit by bit
//        r4 reply: 4880 bytes; its parts are named below
//   Out: r3 = the stream
H3_REPLACE_INT(823C7550, broadcast_reply_write, {
    constexpr uint32_t kTextDigits = 0x82045708;
    constexpr uint32_t kPlayers = 320, kPlayerSize = 280, kAskedPlayerCount = 316, kValueBits = 4808, kValues = 4812;
    const uint32_t reply = ctx.r4.u32, stream = ctx.r3.u32;
    GuestFrame frame(ctx, base, 128);
    const uint32_t plainName = frame.Address(32);

    const auto Write = [&](uint32_t value, uint32_t bits) { Call(ctx, base, bitstream_write_bits, stream, value, bits); };
    const auto WriteMemory = [&](uint32_t from, uint32_t bits) { Call(ctx, base, bitstream_write_memory, stream, from, bits); };
    const auto WriteYesNo = [&](uint32_t value) { Call(ctx, base, bitstream_write_bool, stream, value); };
    // A text of at most `most` letters, up to and with the zero at its end. The stream also counts (+48) how many bits texts may take: all of
    // their letters, or a single one for an empty text
    const auto WriteText = [&](uint32_t text, uint32_t most, uint32_t bitsOfLetter) {
        const auto Letter = [&](uint32_t index) -> uint32_t { return bitsOfLetter == 8 ? Load8(text + index) : Load16(text + index * 2); };
        Store32(stream + 48, (Letter(0) != 0 ? most : 1) * bitsOfLetter + Load32(stream + 48));
        for (uint32_t index = 0; index < most; ++index)
        {
            const uint32_t letter = Letter(index);
            Write(letter, bitsOfLetter);
            if (letter == 0)
                break;
        }
    };

    // The version, and what kind of answer it is
    Write(SignedShort(reply), 8);
    Write(SignedShort(reply + 2), 2);
    Write(Load32(reply + 4), 3);
    Write(Load32(reply + 8) + 1, 16);
    Write(Load32(reply + 12) + 1, 16);
    Write(Load32(reply + 16), 2);
    const uint32_t kindOfReply = Load32(reply + 16);
    // 2: players who look for a match, and what they look for
    if (kindOfReply == 2)
    {
        Write(Load32(reply + 4852), 2);
        if (Load32(reply + 4852) == 1)
        {
            Write(Load32(reply + 4856), 6);
            Write(Load32(reply + 4860), 6);
        }
        Call(ctx, base, join_players_write, stream, reply + 4864);
        Write(Load32(reply + 4848), 13);
    }
    if (kindOfReply != 1)
        return stream;

    // 1: a game. First its name, with one byte for each letter
    Write(Load32(reply + 24), 2);
    Write(Load32(reply + 28), 2);
    Write(Load32(reply + 32), 2);
    Call(ctx, base, string16_to_utf8, reply + 36, plainName, 32u);
    WriteText(plainName, 32, 8);
    // The number of the session (64 bits), its key (128 bits) and the address of the console (288 bits)
    Write(SignedShort(reply + 100), 5);
    WriteMemory(reply + 102, 64);
    WriteMemory(reply + 146, 128);
    WriteMemory(reply + 110, 288);
    Write(SignedShort(reply + 162), 5);
    Write(SignedShort(reply + 164), 5);
    Write(SignedShort(reply + 166), 5);
    Write(SignedShort(reply + 168), 5);
    // What kind of game it is and how far it has come
    WriteText(reply + 178, 16, 8);
    Write(SignedShort(reply + 170) + 1, 3);
    Write(SignedShort(reply + 172), 3);
    Write(SignedShort(reply + 174), 2);
    Write(SignedShort(reply + 176), 3);
    Write(Load32(reply + 196), 4);
    WriteText(reply + 200, 16, 16);
    // The map and its name, and the name of the rules
    Write(Load32(reply + 232), 32);
    Write(Load32(reply + 236) + 1, 3);
    Write(Load32(reply + 240), 32);
    WriteText(reply + 244, 16, 16);
    WriteText(reply + 276, 16, 16);
    // How many players there are and may be
    WriteYesNo(Load8(reply + 308));
    Write(SignedShort(reply + 310), 5);
    Write(Load16(reply + 312), 16);
    Write(Load16(reply + 314), 16);
    Write(SignedShort(reply + 316), 5);
    // One player after the other: {their number, +8 the console's, +40 how they look, +72 .., +80 three switches, +83 their team or -1,
    // +91 .., +120 whether +132 counts, +208 their name}
    const uint32_t playerCount = SignedShort(reply + kAskedPlayerCount);
    Write(playerCount, 5);
    const uint32_t firstPlayer = reply + kPlayers;
    for (uint32_t number = 0; int32_t(number) < int32_t(playerCount); ++number)
    {
        const uint32_t player = firstPlayer + number * kPlayerSize;
        // Never the case, but the original is prepared for it: more players than there are. Then the first one is copied,
        // with a name that is as long as possible, made of digits
        if (int32_t(number) >= Short(reply + kAskedPlayerCount))
        {
            if (number > 0)
            {
                Store64(player, Load64(firstPlayer));
                Call(ctx, base, memory_copy, player + 8, firstPlayer + 8, kPlayerSize - 8);
            }
            Call(ctx, base, wide_text_print, player + 208, 16u, kTextDigits);
        }
        WriteMemory(player, 64);
        Call(ctx, base, bitstream_write_player_look, stream, player + 40, 1u);
        WriteMemory(player + 72, 64);
        WriteYesNo(Load8(player + 80));
        WriteYesNo(Load8(player + 81));
        WriteYesNo(Load8(player + 82));
        const uint32_t team = Signed8(Load8(player + 83));
        WriteYesNo(team != kNone ? 1 : 0);
        if (Signed8(Load8(player + 83)) != kNone)
            Write(Signed8(Load8(player + 83)), 5);
        Write(Signed8(Load8(player + 91)), 4);
        WriteYesNo(Load8(player + 120));
        if (Load8(player + 120) != 0)
            Write(Load32(player + 132), 6);
        Call(ctx, base, bitstream_write_player_choices, stream, player + 208, 1u);
    }

    // At the end eight values; a bit for each says whether it is there
    Write(Load32(reply + 4800), 2);
    Write(Load32(reply + 4804), 32);
    Write(Load32(reply + kValueBits), 8);
    const uint32_t valueBits = Load32(reply + kValueBits);
    Write(valueBits, 8);
    for (uint32_t index = 0; index < 8; ++index)
    {
        const uint32_t value = (Load32(reply + kValueBits) & ShiftBit(index)) != 0 ? Load32(reply + kValues + index * 4) : 0;
        if ((valueBits & ShiftBit(index)) != 0)
            Write(value, 32);
    }
    return stream;
})

// Tells whether what another console looks for makes sense: every number must be in its limits.
//   In:  r3 search
//   Out: r3 = 1 if so
// (name unconfirmed)
H3_REPLACE_INT(823C93F8, broadcast_search_is_valid, {
    const uint32_t search = ctx.r3.u32;
    constexpr uint32_t kNetworks = 2, kModes = 6, kAny = kNone;
    constexpr int32_t kLast = 65534;
    if (search == 0 || Load16(search + 2) >= kNetworks || Load32(search + 4) >= kModes)
        return 0;
    // The map, then the rules. (The original tests the map's number again where it means the rules)
    const uint32_t map = Load32(search + 8), rules = Load32(search + 12);
    const bool isMapGood = map == kAny || (int32_t(map) > 0 && int32_t(map) <= kLast);
    const bool areRulesGood = rules == kAny || (int32_t(rules) > 0 && int32_t(map) <= kLast);
    return isMapGood && areRulesGood ? 1 : 0;
})

// Puts a console on a free place of the session, and finds or makes the connection to it.
//   In:  r3 members: the list of who is in the session: {its session, .., +32 how many consoles, +36 which, .., 280 bytes for each console}
//        r4 placeNumber: which place
//        r5 consoleState: how far the console is
//        r6 gameVersion: which version of the game it has (11855 is the one that this program is)
//        r7 address: 36 bytes
//        r10 time: when it was added
//   Out: r3 = 1 if it worked
// (name unconfirmed)
H3_REPLACE_INT(823CA0E0, session_place_add_console, {
    const uint32_t members = ctx.r3.u32, placeNumber = ctx.r4.u32, consoleState = ctx.r5.u32, gameVersion = ctx.r6.u32, address = ctx.r7.u32;
    const uint32_t time = ctx.r10.u32;
    GuestFrame frame(ctx, base, 192);
    const uint64_t nonce = ctx.r9.u64, machine = ctx.r8.u64;
    constexpr uint32_t kConnections = 32, kConnectionBytes = 4328, kConsoleBytes = 280, kAddressBytes = 36;
    // The own address; an empty one if it isn't known
    const uint32_t own = frame.Address(0), session = Load32(members);
    if (!True(Call(ctx, base, network_get_local_address, own)))
        SetToZero(own, kAddressBytes);
    // No connection is needed to this console itself
    uint32_t connection = kNone;
    if (session != 0 && !True(Call(ctx, base, network_addresses_are_same_console, address, own)))
    {
        // Is there a connection to it already, one that is in use, and by this session?
        const uint32_t connections = Load32(session + 8), number = Load32(session + 16);
        for (uint32_t i = 0; i < kConnections && connection == kNone; ++i)
        {
            const uint32_t at = connections + i * kConnectionBytes;
            if (Load32(at + 2728) == 0 || (ShiftBit(number) & Load8(at + 2737)) == 0)
                continue;
            if (True(Call(ctx, base, network_addresses_are_same_console, at + 2744, address)))
                connection = i;
        }
        // No: make one
        if (connection == kNone)
            connection = Call(ctx, base, connection_get_or_open, connections, Load32(session + 16), address);
        if (connection == kNone)
            return 0;
    }
    // Note everything about it. The console: {.., +40 its address, +76 how far it is, +80 its version, +84 when it came, .., +280 its number}
    Store32(members + 32, Load32(members + 32) + 1);
    const uint32_t word = members + 36 + uint32_t(int32_t(placeNumber) >> 5) * 4, console = members + placeNumber * kConsoleBytes;
    Store32(word, ShiftBit(placeNumber & 0x1F) | Load32(word));
    Store32(console + 76, consoleState);
    Store32(console + 80, gameVersion);
    Call(ctx, base, memory_copy, console + 40, address, kAddressBytes);
    Store64(console + 280, machine);
    Store64(console + 288, nonce);
    Store32(console + 84, time);
    Store32(members + 19072 + placeNumber * 12, connection);
    return 1;
})

// Puts a player on a free place of the session, for a controller of a console. If they are there already, nothing changes. Somebody else
// at that controller, or the same player at another one, is taken out first.
//   In:  r3 members: the list of the session
//        r4 console
//        r5 controller
//        r6 playerId: 8 bytes
//        r7 account (64 bits)
//        r8 mark: a mark of the player
//        r9 mayPlayOnline
//        r10 mayUseChangedMaps
//        on the stack: (87) isGuest, (95) 1 for a place that is open to all, 0 for a kept one
//   Out: r3 = the player's number, or -1
H3_REPLACE_INT(823CA6C8, session_place_add_player, {
    const uint32_t isGuest = Load8(ctx.r1.u32 + 87), isOnOpenPlace = Load8(ctx.r1.u32 + 95);
    const uint32_t mayUseChangedMaps = ctx.r10.u32, mayPlayOnline = ctx.r9.u32, mark = ctx.r8.u32;
    const uint64_t account = ctx.r7.u64;
    const uint32_t playerId = ctx.r6.u32, controller = ctx.r5.u32, console = ctx.r4.u32, members = ctx.r3.u32;
    GuestFrame frame(ctx, base, 96);
    constexpr int32_t kOrderNumbers = 1 << 20;
    const uint32_t playerThere = Load32(members + 300 + console * 280 + controller * 4);
    if (playerThere != kNone)
    {
        if (CompareBytes(members + 4532 + playerThere * 312, playerId, 8) == 0)
            return playerThere;
        Call(ctx, base, session_remove_player_at, members, playerThere);
    }
    if (const uint32_t known = Call(ctx, base, session_find_player, members, playerId); known != kNone)
        Call(ctx, base, session_remove_player_at, members, known);
    // A free place: one bit for each of the 16
    uint32_t place = 0;
    while (place < 16 && (ShiftBit(place) & Load32(members + 4524)) != 0)
        ++place;
    if (place == 16)
        place = kNone;
    Call(ctx, base, session_fill_player_place, members, place, playerId, console, controller, Load32(members + 9520), isOnOpenPlace);
    // The number that says who came first, for the next one
    Store32(members + 9520, uint32_t(int32_t(Load32(members + 9520) + 1) % kOrderNumbers));
    // What is known about the player. Nothing is chosen yet
    const uint32_t player = members + 4528 + place * 312;
    Store64(player + 96, account);
    Store8(player + 104, mark);
    Store8(player + 105, mayPlayOnline);
    Store8(player + 112, mayUseChangedMaps);
    Store8(player + 113, isGuest);
    Store8(player + 107, kNone);
    Store32(player + 264, kNone);
    Store32(player + 268, kNone);
    // The group must agree again, if it counts down for a match (states 4 to 9)
    const uint32_t session = Load32(members), state = Load32(session + 424440);
    if (state >= 4 && state < 10)
        Call(ctx, base, countdown_note, session + 0x65784, 0u, 0u, 0u, 0u);
    // The list has a new version
    Store32(members + 8, Load32(members + 8) + 1);
    Store32(members + 19064, Load32(members + 19064) + 1);
    return place;
})

// Compares how a player looks and what they are called with what was known before, and notes only what has changed.
//   In:  r3 look: {the player's name (16 letters), +32 the name that is shown (32 letters), +96 .. +188 numbers}
//        r4 lookBefore: the same from before, or 0 if nothing was known
//        r5 change: goes here, 224 bytes. Before each value or group of values there is a byte that is 1 if it follows
//   Out: r3 = what the last comparison leaves
// (name unconfirmed)
H3_REPLACE_INT(823CC0B0, player_look_write_change, {
    const uint32_t change = ctx.r5.u32, lookBefore = ctx.r4.u32, look = ctx.r3.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 48);
    // Copies a text into a place for `most` wide letters; the last one is a zero in any case
    const auto CopyText = [&](uint32_t from, uint32_t to, uint32_t most) {
        for (uint32_t index = 0; index < most; ++index)
        {
            const uint32_t letter = Load16(from + index * 2);
            Store16(to + index * 2, letter);
            if (letter == 0)
                break;
        }
        Store16(to + (most - 1) * 2, 0);
    };

    // The two names belong together: if one of them has changed, both are noted
    uint32_t answer = look;
    if (lookBefore != 0)
    {
        answer = Call(ctx, base, game_wcsncmp, look, lookBefore, 16u);
        if (answer == 0)
            answer = Call(ctx, base, game_wcsncmp, look + 32, lookBefore + 32, 32u);
    }
    if (lookBefore == 0 || answer != 0)
    {
        Store8(change, 1);
        CopyText(look, change + 2, 16);
        CopyText(look + 32, change + 34, 32);
    }
    // These three always go along
    Store8(change + 98, Load8(look + 128));
    Store16(change + 100, Load32(look + 120));
    Store32(change + 104, Load32(look + 124));
    // Each of the other values: its bit is set and it is written if it is new
    if (lookBefore == 0 || Load32(look + 100) != Load32(lookBefore + 100))
    {
        Store8(change + 108, 1);
        Store32(change + 112, Load32(look + 100));
    }
    if (lookBefore == 0 || Load32(look + 104) != Load32(lookBefore + 104) || Load32(look + 108) != Load32(lookBefore + 108))
    {
        Store8(change + 116, 1);
        Store32(change + 120, Load32(look + 104));
        Store32(change + 124, Load32(look + 108));
    }
    if (lookBefore == 0 || Load32(look + 96) != Load32(lookBefore + 96))
    {
        Store8(change + 144, 1);
        Store32(change + 148, Load32(look + 96));
    }
    if (lookBefore == 0 || (Load64(look + 112)) != (Load64(lookBefore + 112)))
    {
        Store8(change + 128, 1);
        Store64(change + 136, Load64(look + 112));
    }
    // The numbers of the look belong together: all or none
    const auto IsSame = [&](uint32_t from, uint32_t to) {
        for (uint32_t at = from; at < to; at += 4)
        {
            if (Load32(look + at) != Load32(lookBefore + at))
                return false;
        }
        return true;
    };
    if (lookBefore == 0 || !IsSame(132, 140) || Load8(look + 140) != Load8(lookBefore + 140) || !IsSame(144, 180))
    {
        Store8(change + 152, 1);
        Store32(change + 156, Load32(look + 132));
        Store32(change + 160, Load32(look + 136));
        Store8(change + 164, Load8(look + 140));
        for (uint32_t at = 0; at < 16; at += 4)
            Store32(change + 168 + at, Load32(look + 144 + at));
        for (uint32_t at = 0; at < 16; at += 4)
            Store32(change + 188 + at, Load32(look + 160 + at));
        Store32(change + 184, Load32(look + 176));
    }
    // The last ones
    if (lookBefore == 0 || Load32(look + 180) != Load32(lookBefore + 180) || Load32(look + 184) != Load32(lookBefore + 184))
    {
        Store8(change + 204, 1);
        Store32(change + 208, Load32(look + 180));
        Store32(change + 212, Load32(look + 184));
    }
    if (lookBefore == 0 || Load32(look + 188) != Load32(lookBefore + 188))
    {
        Store8(change + 216, 1);
        Store32(change + 220, Load32(look + 188));
    }
    return answer;
})

// Puts a player into the row of those who want to join, 4 at most. If they wait already, only what is known about them changes.
//   In:  r3 members: the list of who is in the session: {.., +19264 the row, 232 bytes for each of its 4 places, +20192 its first place, +20196 where
//        it ends}
//        r4 playerId: 8 bytes
//        r5 console: the place of the player's console
//        r6 controller: which controller there
//        r7 userNumber and r8 controllerNumber: numbers of the player at that console
//        r9 look: 200 bytes
//        r10 voiceSettings
//   Out: r3 = 1 if the player waits now
H3_REPLACE_INT(823CC438, session_row_add, {
    const uint32_t members = ctx.r3.u32, playerId = ctx.r4.u32, console = ctx.r5.u32, controller = ctx.r6.u32, userNumber = ctx.r7.u32;
    const uint32_t controllerNumber = ctx.r8.u32, look = ctx.r9.u32, voiceSettings = ctx.r10.u32;
    GuestFrame frame(ctx, base, 80);
    // Do they wait already? Then their old place is used again
    uint32_t place = Call(ctx, base, session_row_find, members, playerId);
    if (place == kNone)
    {
        // Not there yet: is there room? One of the 4 places always stays free
        const uint32_t end = Load32(members + 20196), nextEnd = NextInRow(end);
        if (nextEnd == Load32(members + 20192))
            return 0;
        Store32(members + 20196, nextEnd);
        if (end == kNone)
            return 0;
        place = end;
    }
    // Everything that is needed later to let the player in
    const uint32_t entry = members + kRow + place * kRowBytes;
    Copy(entry, playerId, 8);
    Store32(entry + 8, console);
    Store32(entry + 12, controller);
    Store32(entry + 16, userNumber);
    Store32(entry + 20, controllerNumber);
    Call(ctx, base, memory_copy, entry + 24, look, 200u);
    Store32(entry + 224, voiceSettings);
    return 1;
})

// Takes a player out of the row of those who want to join.
//   In:  r3 members: the list of who is in the session: {.., +19264 the row, .., +20192 its first place, +20196 where it ends}
//        r4 playerId: 8 bytes
H3_REPLACE_INT(823CC510, session_row_remove, {
    const uint32_t members = ctx.r3.u32, playerId = ctx.r4.u32;
    GuestFrame frame(ctx, base, 16);
    const uint32_t placeFound = Call(ctx, base, session_row_find, members, playerId);
    if (placeFound == kNone)
        return placeFound;
    const uint32_t firstPlace = Load32(members + 20192);
    uint32_t last = placeFound;
    uint32_t firstNow = firstPlace;
    // Not the first one: the first one takes this place, or the row gets shorter at the end
    if (placeFound != firstPlace)
    {
        const uint32_t lastPlace = Load32(members + 20196);
        const uint32_t nextPlace = placeFound + 1;
        // It is the last one: the row ends one place earlier
        if ((nextPlace - (uint32_t(int32_t(nextPlace) / 4) << 2)) == lastPlace)
        {
            if (lastPlace == 0)
                Store32(members + 20196, 4);
            Store32(members + 20196, Load32(members + 20196) - 1);
            return placeFound;
        }
        // The first one goes to the empty place, and the row begins one place later
        last = Call(ctx, base, memory_copy, placeFound * 232 + members + 0x4B40, firstPlace * 232 + members + 0x4B40,
            232u);
        firstNow = Load32(members + 20192);
    }
    const uint32_t nextFirst = firstNow + 1;
    Store32(members + 20192, nextFirst - (uint32_t(int32_t(nextFirst) / 4) << 2));
    return last;
})

// Lets the first player of the row into the session.
//   In:  r3 members: the list of who is in the session: {.., +19264 the row, .., +20192 its first place, +20196 where it ends}
// (name unconfirmed)
H3_REPLACE_INT(823CC5E0, session_row_admit_first, {
    const uint32_t members = ctx.r3.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 48);
    // {who (8 bytes), +8 the console, +12 the controller, +16 and +20 the player's numbers there, +24 the look, +88 the machine, +96 .. the team,
    // +104 the kind of
    // place, +105 is a guest, +224 what is known about the voice}
    const uint32_t entry = members + kRow + Load32(members + 20192) * kRowBytes, console = Load32(entry + 8);
    uint32_t isGuestThere = 0;
    // Is there a player of that kind at the same console already?
    for (uint32_t controller = 0; controller < 4; ++controller)
    {
        const uint32_t player = Load32(members + 300 + console * 280 + controller * 4);
        if (player != kNone && Load8(members + 4552 + player * 312) != 0)
        {
            isGuestThere = 1;
            break;
        }
    }
    const uint32_t isGuest = Load8(entry + 105), placeKind = Load8(entry + 104), team = Load8(entry + 97), teamWish = Load8(entry + 96);
    const uint64_t machine = Load64(entry + 88);
    const uint32_t controller = Load32(entry + 12);
    Store8(frame.Address(15), isGuestThere);
    Store8(frame.Address(7), isGuest);
    const uint32_t newPlayer = Call(ctx, base, session_place_add_player, members, console, controller, entry, h3::native::Whole{machine}, teamWish,
        team, placeKind);
    const uint32_t isSet = Call(ctx, base, session_set_player_facts, members, newPlayer, Load32(entry + 16), Load32(entry + 20), entry + 24,
        Load32(entry + 224));
    // The next one is the first now
    Store32(members + 20192, NextInRow(Load32(members + 20192)));
    return isSet;
})

// Finds a player in the row of those who want to join.
//   In:  r3 members: the list of who is in the session: {.., +19264 the row, .., +20192 its first place, +20196 where it ends}
//        r4 playerId: 8 bytes
//   Out: r3 = the place in the row, or -1
H3_REPLACE_INT(823CC6C0, session_row_find, {
    const uint32_t members = ctx.r3.u32, playerId = ctx.r4.u32;
    const uint32_t end = Load32(members + 20196);
    // One after the other. Both are the same when nobody waits
    for (uint32_t place = Load32(members + 20192); place != end; place = NextInRow(place))
        if (CompareBytes(playerId, members + kRow + place * kRowBytes, 8) == 0)
            return place;
    return kNone;
})

// Sets up a session: its number, its connections, its members and the values that all of them share.
//   In:  r3 session
//        r4 sessionNumber
//        r5 kindOfSession
//        r6 gatesGiven: this and the next two are only kept: the function takes them from their places in memory
//        r7 connectionsGiven
//        r8 sessionsGiven
//   Out: r3 = always 1
H3_REPLACE_INT(823CC920, session_construct_with_members, {
    const uint32_t session = ctx.r3.u32, sessionNumber = ctx.r4.u32, kindOfSession = ctx.r5.u32, gatesGiven = ctx.r6.u32;
    const uint32_t connectionsGiven = ctx.r7.u32, sessionsGiven = ctx.r8.u32;
    const uint32_t home = ctx.r1.u32;  // the caller's part of the stack, where a function can keep its arguments
    constexpr uint32_t kSharedValues = 47, kSetToUsual = 32;
    constexpr uint32_t kSharedValueList = 0x67930, kState = 424440, kSystemSession = 426736;
    GuestFrame frame(ctx, base, 48);
    Store32(home + 60, sessionsGiven);
    Store32(home + 44, gatesGiven);
    Store32(home + 52, connectionsGiven);
    // It gets to know the gate for messages, the connections and the list of the sessions
    const uint32_t connections = Load32(kNetworkConnections), sessions = Load32(kNetworkSessions), messageGate = Load32(kNetworkMessageGates);
    Store32(session + 4, messageGate);
    Store32(session + 8, connections);
    Store32(session + 12, sessions);
    Store32(session + 16, sessionNumber);
    Store32(session + 20, kindOfSession);
    // It enters itself into the list, and with the connections as one who looks after them: {the session, +4 its number in the console's system}
    Store32(sessions + sessionNumber * 4, session);
    const uint32_t owner = connections + 20 + Load32(session + 16) * 8;
    Store32(owner, session);
    Store32(owner + 4, kNone);
    // Which kind of session of the system it will be isn't known yet, and nobody is in it
    Store32(session + 24, kNone);
    Store32(session + 32, session);
    Call(ctx, base, session_members_clear, session + 32);
    Store32(session + 424232, session);
    Store32(session + 424236, Load32(session + 8));
    // Each shared value begins with its usual one
    Call(ctx, base, shared_values_name_all, session + 0x4F08);
    for (uint32_t i = 0; i < kSharedValues; ++i)
        if (const uint32_t value = Load32(session + kSharedValueList + i * 4); Load32(value + 16) != 0)
            CallMethod(ctx, base, value, kSetToUsual);
    // It isn't open yet, and nothing else is known
    Store32(session + kState, 0);
    Store32(session + 426712, 0);
    Store32(session + 426716, kNone);
    Store32(session + 426720, kNone);
    Store8(session + 426724, 0);
    Store32(session + kSystemSession, kNone);
    Store8(session + 426752, 0);
    Store32(session + 426768, 0);
    return 1;
})

// Joins a session that another console leads, if the network may be used that way.
//   In:  r3 session: this console's session that will be the same as the other one
//        r4 kindOfPlaces: one bit for each kind
//        r5 kindOfSession
//        r6 mostPlayers
//        r7 sessionId: 8 bytes
//        r8 sessionKey: 16 bytes
//        r9 address: of the console that leads it, 36 bytes
//   Out: r3 = 1 if it begins
// (name unconfirmed)
H3_REPLACE_INT(823CD3E8, session_join_as_guest, {
    const uint32_t attempt = Load32(ctx.r1.u32 + 84);
    const uint32_t session = ctx.r3.u32, kindOfPlaces = ctx.r4.u32, kindOfSession = ctx.r5.u32, mostPlayers = ctx.r6.u32, sessionId = ctx.r7.u32;
    const uint32_t sessionKey = ctx.r8.u32, address = ctx.r9.u32;
    const uint64_t nonce = ctx.r10.u64;
    GuestFrame frame(ctx, base, 2272);
    const uint32_t noPlayers = frame.Address(32);
    // Not in a version of the game with a demo video that knows the service (the released one has none)
    if (Load8(kIsTestVersion) != 0 && (Load32(kTestVersionAllows) == 0 || Load8(kTestNoticeWasRead) == 0))
        return 0;
    // Nobody else comes along, so the list of players for the request stays empty
    Call(ctx, base, memory_fill, noPlayers, 0u, 2168u);
    // The arguments 9 to 12 lie on the stack: the number of the attempt, the list of players, one more value, and the way (2)
    Store64(frame.Address(0), nonce);
    Store32(frame.Address(20), attempt);
    Store32(frame.Address(12), noPlayers);
    Store32(frame.Address(28), 2);
    return Call(ctx, base, session_join_begin, session, kindOfPlaces, kindOfSession, mostPlayers, sessionId, sessionKey, address, 1u);
})

// Begins to join a session that another console leads: makes the same session on this console, and notes what the request will say.
//   In:  r3 session
//        r4 kindOfPlaces: one bit for each kind
//        r5 kindOfSession
//        r6 mostPlayers
//        r7 sessionId
//        r8 sessionKey
//        r9 address
//        r10 isWithoutGroup
//        on the stack: +80 the number of the attempt (8 bytes), +92 the group that wants to join, +100 the facts by which others can search
//        for the session
//   Out: r3 = 1 if it begins
// (name unconfirmed)
H3_REPLACE_INT(823CD4F8, session_join_begin, {
    // The last arguments lie on the caller's stack
    const uint32_t attemptNumberAt = ctx.r1.u32 + 80, group = Load32(ctx.r1.u32 + 92), searchFacts = Load32(ctx.r1.u32 + 100);
    const uint32_t session = ctx.r3.u32, kindOfPlaces = ctx.r4.u32, kindOfSession = ctx.r5.u32, mostPlayers = ctx.r6.u32, sessionId = ctx.r7.u32;
    const uint32_t sessionKey = ctx.r8.u32, address = ctx.r9.u32, isWithoutGroup = ctx.r10.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 2352);
    constexpr uint32_t kSystemSession = 426736, kGroupBytes = 2168, kRequestBytes = 2184, kKindBits = 15;
    const uint32_t localAddress = frame.Address(16), request = frame.Address(64);
    // The console's own session, unless it is in that one already
    bool isMade = false;
    if (Call(ctx, base, sessions_find_by_id, Load32(session + 12), sessionId) == 0 && True(Call(ctx, base, network_get_local_address, localAddress)))
    {
        Store32(frame.Address(4), searchFacts);
        Store32(frame.Address(12), 2);  // how many of them
        const uint32_t made = Call(ctx, base, system_session_create_as_guest, kindOfSession, kindOfPlaces & kKindBits, mostPlayers, 0u, 0u,
            sessionId, address, sessionKey);
        Store32(session + kSystemSession, made);
        isMade = made != kNone;
    }
    if (!isMade)
    {
        // It hasn't worked: no session remains
        if (const uint32_t left = Load32(session + kSystemSession); left != kNone)
        {
            Call(ctx, base, system_session_dispose, left);
            Store32(session + kSystemSession, kNone);
        }
        return 0;
    }
    // Nobody is known in it yet, and the numbers of the attempts from before don't count any more
    SetToZero(session + 426740, 12);
    Store8(session + 426753, 0);
    SetToZero(session + 426756, 16);
    SetToZero(session + 426776, 96);
    // The list of connections must know under which number the console's system knows the session
    Store32(Load32(session + 8) + (Load32(session + 16) + 3) * 8, Load32(session + kSystemSession));
    Store32(session + 24, kindOfSession);
    // Everything else begins from nothing
    Call(ctx, base, session_members_clear, session + 32);
    Call(ctx, base, shared_values_clear_all, session + 0x4F08);
    // Since when
    const uint32_t now = Now(ctx, base);
    Store8(session + 426724, 1);
    Store32(session + 426728, 0 - now);
    // What the request says {how many players, +4 (byte) without a group, +8 the number of the attempt, +16 the group}
    Call(ctx, base, memory_fill, request, 0u, kRequestBytes);
    Store32(request, mostPlayers);
    Store8(request + 4, isWithoutGroup);
    Store64(request + 8, Load64(attemptNumberAt));
    Call(ctx, base, memory_copy, request + 16, group, kGroupBytes);
    const uint32_t stateData = session + 0x67A00;
    Call(ctx, base, memory_fill, stateData, 0u, 2264u);
    Call(ctx, base, memory_copy, stateData, request, kRequestBytes);
    // State 1: it begins to join
    Store32(session + 424440, 1);
    return 1;
})

// Adds all players of a console to the session of the console's system, which counts them for the online service.
//   In:  r3 session
H3_REPLACE_INT(823CE2B0, session_add_console_players, {
    const uint32_t session = ctx.r3.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 224);
    constexpr uint32_t kConsoleBytes = 280, kPlayerBytes = 312, kIsBeingLetIn = 5;
    const uint64_t machine = ctx.r4.u64;
    const uint32_t members = session + 32;
    // For each player: the account (8 bytes), 1 if they may play online, and 1 if they are on a kept place
    const uint32_t accounts = frame.Address(32), mayPlayOnline = frame.Address(0), onKeptPlace = frame.Address(16);
    uint32_t playerCount = 0;
    for (uint32_t i = Call(ctx, base, bit_vector16_first_set, members); i != kNone; i = Call(ctx, base, bit_vector16_next_set, members, i))
    {
        // The console that is meant. (Each one with that number would do, but there is only one)
        const uint32_t console = members + i * kConsoleBytes;
        if (Load64(console + 288) != machine)
            continue;
        for (uint32_t j = 0; j < 4; ++j)
        {
            const uint32_t place = Load32(console + 300 + j * 4), player = members + place * kPlayerBytes;
            if (place == kNone)
                continue;
            Store64(accounts + playerCount * 8, Load64(player + 4624));
            Store8(mayPlayOnline + playerCount, Load8(player + 4633));
            Store8(onKeptPlace + playerCount, Load8(player + 4552) == 0 ? 1 : 0);
            ++playerCount;
        }
        // The list has a new version
        Store32(console + 76, kIsBeingLetIn);
        Store32(session + 40, Load32(session + 40) + 1);
        Store32(session + 19096, Load32(session + 19096) + 1);
    }
    // All at once
    return Call(ctx, base, system_session_add_players, Load32(session + 426736), accounts, mayPlayOnline, onKeptPlace, playerCount);
})

// Answers a player who has asked to join: gives the answer to this console itself, or sends it to the player's.
//   In:  r3 session
//        r4 answerCode: 0 if they may
H3_REPLACE_INT(823CE468, session_answer_player_request, {
    const uint32_t session = ctx.r3.u32, answerCode = ctx.r4.u32;
    constexpr uint32_t kRequestBytes = 32, kLinkBytes = 12, kOwnRequestBytes = 16;
    constexpr uint32_t kAnswerToPlayer = 31, kMessageBytes = 24;  // a kind of message, and its size
    GuestFrame frame(ctx, base, 64);
    // The request {the player's number (8 bytes), +8 which console, +12 its place in that console's own list, ..}
    const uint32_t request = session + 426776, console = Load32(request + 8);
    uint32_t last = session;
    // They may not: out of the row
    if (answerCode != 0)
        last = Call(ctx, base, session_row_remove, session + 32, request);
    if (console == Load32(session + 48))
        // A player of this very console: write the answer into its own list
        Store32(session + 0x68340 + Load32(request + 12) * kOwnRequestBytes, answerCode);
    else
    {
        // {the number of the session (8 bytes), +8 the player's number (8 bytes), +16 the place in the list, +20 the answer}
        const uint32_t message = frame.Address(0);
        SetToZero(message, kMessageBytes);
        last = Call(ctx, base, system_session_get_id, Load32(session + 426736), message);
        Store64(message + 8, Load64(request));
        Store32(message + 16, Load32(request + 12));
        Store32(message + 20, answerCode);
        if (const uint32_t connection = Load32(session + 19104 + console * kLinkBytes); connection != kNone)
            last = Call(ctx, base, connection_send, Load32(session + 8), Load32(session + 16), connection, 0u, uint32_t(kAnswerToPlayer),
                uint32_t(kMessageBytes), message);
    }
    // Forget the request
    SetToZero(request, kRequestBytes);
    return last;
})

// Takes a console out of the session by its number, or leaves the session if it was the host or this console itself.
//   In:  r3 session
H3_REPLACE_INT(823CE568, session_remove_machine, {
    const uint32_t session = ctx.r3.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    const uint64_t machine = ctx.r4.u64;
    GuestFrame frame(ctx, base, 48);
    const uint32_t members = session + 32;
    // Another one
    if ((Load64(Load32(session + 48) * 280 + members + 288)) != machine && (Load64(session + 426744)) != machine)
    {
        const uint32_t first = Call(ctx, base, bit_vector16_first_set, members);
        if (first == kNone)
            return first;
        // One console after the other
        for (uint32_t console = first; console != kNone; console = Call(ctx, base, bit_vector16_next_set, members, console))
        {
            if ((Load64(console * 280 + members + 288)) == machine)
                Call(ctx, base, session_drop_console, session, console, 7u);
        }
        return ctx.r3.u32;
    }
    return Call(ctx, base, session_close, session);
})

// Gives the number and the key of the console's own session.
//   In:  r3 session
//        r4 sessionId: goes here, or 0
//        r5 sessionKey: goes here, 16 bytes, or 0
//   Out: r3 = 1 if there is one
H3_REPLACE_INT(823CE9C8, session_get_system_address, {
    const uint32_t session = ctx.r3.u32, sessionId = ctx.r4.u32, sessionKey = ctx.r5.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 112);
    const uint32_t systemSession = Load32(session + 426736);
    // Such as in a match without a network
    if (systemSession == kNone)
        return 0;
    const uint32_t description = Call(ctx, base, system_session_get_description, systemSession, 0u, frame.Address(16), frame.Address(0));
    // Gives what is wanted of it
    if (!True(description))
        return 1;
    if (sessionId != 0)
        Store64(sessionId, Load64(frame.Address(16)));
    if (sessionKey != 0)
        Call(ctx, base, memory_copy, sessionKey, frame.Address(60), 16u);
    return 1;
})

// Lets a group of consoles and all of their players into the session, or tells them why not.
//   In:  r3 session
//        r4 request: +0 the number of the first console, +16 how many, +20 their addresses, 56 bytes each
//        r5 address
// (name unconfirmed)
H3_REPLACE_INT(823CF860, session_admit_group, {
    const uint32_t session = ctx.r3.u32, request = ctx.r4.u32, address = ctx.r5.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 416);
    enum : uint32_t { kIsFull = 7, kIsThere = 11, kIsUnknown = 11, kNoConnection = 13 };
    constexpr uint32_t kMostConsoles = 16;
    const uint32_t members = session + 32, properties = frame.Address(16), choices = frame.Address(216);
    const auto NoteChange = [&]
    {
        Store32(session + 40, Load32(session + 40) + 1);
        Store32(session + 19096, Load32(session + 19096) + 1);
    };
    const auto ChannelOf = [&](uint32_t place) { return Load32(session + (place + 1592) * 12); };
    // Puts a player of the group on a place. `player` is what the group says: {number, +8 account, +16 a mark, +17 may play online, +18 may use
    // changed maps, +19 is a guest, +20 the rank (4 numbers), +36 what was chosen}
    const auto AdmitPlayer = [&](uint32_t place, uint32_t controller, uint32_t player)
    {
        const uint32_t isGuest = Load8(player + 19), mayUseChangedMaps = Load8(player + 18), mayPlayOnline = Load8(player + 17),
            mark = Load8(player + 16);
        const h3::native::Whole account{Load64(player + 8)};
        Store8(frame.Address(15), Load8(request + 1944));
        Store8(frame.Address(7), isGuest);
        const uint32_t added = Call(ctx, base, session_place_add_player, members, place, controller, player, account, mark, mayPlayOnline,
            mayUseChangedMaps);
        // What is known about them is empty at first, except for what the group has said
        Call(ctx, base, memory_fill, properties, 0u, 200u);
        Call(ctx, base, memory_fill, choices, 0u, 72u);
        Store32(choices + 36, kNone);
        Store32(choices + 32, kNone);
        Call(ctx, base, memory_fill, properties, 0u, 272u);
        Store8(properties + 75, kNone);
        Store64(properties + 64, Load64(player + 8));
        Store8(properties + 72, Load8(player + 16));
        Store8(properties + 73, Load8(player + 17));
        Store8(properties + 80, Load8(player + 18));
        Store8(properties + 81, Load8(player + 19));
        Copy(properties + 112, player + 20, 16);
        Copy(properties + 172, player + 36, 28);
        Store32(choices + 32, kNone);
        Store32(choices + 36, kNone);
        // How good they are
        Call(ctx, base, skill_values_update, properties + 112, properties + 172, choices + 40);
        Call(ctx, base, memory_copy, members + added * 312 + 4560, properties, 272u);
        NoteChange();
    };
    // Lets a console and its players in. Gives the reason if it can't
    const auto AdmitConsole = [&](uint32_t console) -> uint32_t
    {
        if (Call(ctx, base, session_find_console_by_secure_address, members, console) != kNone)
            return kIsThere;
        uint32_t place = 0;
        while (place < kMostConsoles && (ShiftBit(place) & Load32(members + 36)) != 0)
            ++place;
        if (place == kMostConsoles)
            return kIsFull;
        // On that place it is a member from now on
        if (!True(Call(ctx, base, session_add_console, members, place, 2u, Load32(console + 36), console, h3::native::Whole{Load64(request + 8)},
            h3::native::Whole{Load64(request)})))
            return kNoConnection;
        Call(ctx, base, connection_answer, Load32(session + 8), 0u, ChannelOf(place));
        for (uint32_t i = 0; i < 4; ++i)
            if (const uint32_t player = Load32(console + 40 + i * 4); player != kNone)
                AdmitPlayer(place, i, request + 920 + player * 64);
        return 0;
    };
    // May they? Then one console after the other
    uint32_t refusal = Call(ctx, base, session_test_join_request, session, request);
    for (uint32_t i = 0; refusal == 0 && int32_t(i) < int32_t(Load32(request + 16)); ++i)
        refusal = AdmitConsole(request + 20 + i * 56);
    if (refusal == 0)
    {
        // The first console of the group must be known by now
        const uint32_t first = Call(ctx, base, session_find_console_by_address, members, address);
        const uint32_t channel = first != kNone ? ChannelOf(first) : kNone;
        if (channel != kNone)
        {
            const uint32_t itsState = members + first * 280 + 76;
            if (Load32(itsState) == 2)
            {
                Store32(itsState, 4);
                NoteChange();
            }
            // Tell it that all is well
            return Call(ctx, base, connection_answer, Load32(session + 8), 0u, channel);
        }
        refusal = first == kNone ? kIsUnknown : kNoConnection;
    }
    // Tells them why not, and takes those out again that were let in
    Call(ctx, base, session_send_join_refuse, session, address, refusal);
    return Call(ctx, base, session_remove_machine, session, h3::native::Whole{Load64(request)});
})

// A group doesn't want to join any more: takes it out of the row, and its consoles out of the session.
//   In:  r5 machine: which group, a number of 64 bits
//        r3 session
// (name unconfirmed)
H3_REPLACE_INT(823CFB98, session_forget_group, {
    const uint32_t session = ctx.r3.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 64);
    constexpr uint32_t kRequestBytes = 2208, kNothingToDo = 7;  // (a state of the session)
    const uint64_t machine = ctx.r5.u64;
    // One request after the other. Is it one of this group?
    for (uint32_t i = 0; int32_t(i) < int32_t(Load32(kJoinRequestCount));)
    {
        const uint32_t request = kJoinRequests + i * kRequestBytes, last = Load32(kJoinRequestCount) - 1;
        if (Load64(request + 24) != machine)
        {
            ++i;
            continue;
        }
        // Put the last request into its place, and look at this place again
        Call(ctx, base, memory_copy, request, kJoinRequests + last * kRequestBytes, kRequestBytes);
        Store32(kJoinRequestCount, last);
    }
    if (Load32(session + 424440) == kNothingToDo)
        return 0;
    Call(ctx, base, session_remove_machine, session, h3::native::Whole{machine});
    return 1;
})

// Asks the host again and again whether this console may join.
//   In:  r3 session
H3_REPLACE_INT(823D0910, session_send_join_request, {
    const uint32_t session = ctx.r3.u32;
    GuestFrame frame(ctx, base, 2272);
    constexpr uint32_t kKindOfNetwork = 7, kOwnVersion = 0x2E4F, kIsReachable = 2, kJoinRequest = 8, kPeerConnect = 9;
    constexpr uint32_t kGroupBytes = 2168, kRequestBytes = 2192, kConnectBytes = 24;
    if (Load32(session + 40) != kNone || Load32(session + 426692) != kNone)
        return session;
    // Only when the host can be reached, and not too often
    const uint32_t addressState = Call(ctx, base, connection_get_address_state, Load32(session + 8), Load32(session + 424448));
    if (addressState != kIsReachable)
        return addressState;
    const uint32_t now = Now(ctx, base);
    if (int32_t(now - Load32(session + 426704)) <= int32_t(Load32(kTimeBetweenJoinRequests)))
        return now;
    const uint32_t host = session + 0x67A28, systemSession = Load32(session + 426736);
    if (Load8(session + 424508) == 0)
    {
        // {7, +4 the oldest and +8 the newest version of the game with which it can play, +12 the session, +24 the whole group}
        const uint32_t message = frame.Address(32);
        Call(ctx, base, memory_fill, message, 0u, kRequestBytes);
        Store16(message, kKindOfNetwork);
        Store32(message + 4, Load32(kProgramVersion));
        Store32(message + 8, kOwnVersion);
        Call(ctx, base, system_session_get_id, systemSession, message + 12);
        Call(ctx, base, memory_copy, message + 24, session + 0x67A48, kGroupBytes);
        Call(ctx, base, view_add_message, Load32(session + 4), host, kJoinRequest, kRequestBytes, message);
    }
    else
    {
        // Without a group it is only a greeting {7, +4 the session, +16 a number (8 bytes)}
        const uint32_t message = frame.Address(0);
        FillWords(message, 0, 6);
        Store16(message, kKindOfNetwork);
        Call(ctx, base, system_session_get_id, systemSession, message + 4);
        Store64(message + 16, Load64(session + 424512));
        Call(ctx, base, view_add_message, Load32(session + 4), host, kPeerConnect, kConnectBytes, message);
    }
    // Count the attempts, and note the time of this one
    Store32(session + 426700, Load32(session + 426700) + 1);
    const uint32_t askedAt = Now(ctx, base);
    Store32(session + 426704, askedAt);
    return askedAt;
})

// Tells the host again and again that this console doesn't want to join any more (the message "join-abort"), until the host has understood.
//   In:  r3 session
H3_REPLACE_INT(823D0AF0, session_send_join_abort, {
    const uint32_t session = ctx.r3.u32;
    GuestFrame frame(ctx, base, 64);
    constexpr uint32_t kJoinAbort = 10, kMessageBytes = 16;
    // Is it time again?
    const uint32_t now = Now(ctx, base);
    if (int32_t(now - Load32(session + 424560)) <= int32_t(Load32(kTimeBetweenJoinAborts)))
        return now;
    // {the number of the session, +8 the number of the attempt}
    const uint32_t message = frame.Address(0);
    SetToZero(message, kMessageBytes);
    Call(ctx, base, system_session_get_id, Load32(session + 426736), message);
    Store64(message + 8, Load64(session + 424544));
    Call(ctx, base, view_add_message, Load32(session + 4), session + 0x67A24, kJoinAbort, kMessageBytes, message);
    const uint32_t sentAt = Now(ctx, base);
    Store32(session + 424560, sentAt);
    return sentAt;
})

// Tells whether a player may join the session, or why not: too many players, too many at one console, or friends only.
//   In:  r3 the session
//        r4 playerId: 8 bytes
//        r5 console: the place of the player's console, or -1
//        r6 controller: which controller there
//        r8 isInvited: 1 if somebody of the session has invited them
//        r9 mayUseChangedMaps: 1 if they may see what other players have made
//        on the stack: (87) 1 if they are only a guest at that console
//   Out: r3 = 0 if they may, or the number of a reason
// (name unconfirmed)
H3_REPLACE_INT(823D1748, session_test_player_request, {
    const uint32_t isGuest = Load8(ctx.r1.u32 + 87);
    const uint32_t session = ctx.r3.u32, playerId = ctx.r4.u32, console = ctx.r5.u32, controller = ctx.r6.u32, isInvited = ctx.r8.u32;
    const uint32_t mayUseChangedMaps = ctx.r9.u32;
    GuestFrame frame(ctx, base, 112);
    // Why not
    enum : uint32_t
    {
        kIsFull = 7,
        kTooManyAtConsole = 8,
        kConsoleIsUnknown = 10,
        kNoGuests = 18,
        kOnlyInvited = 20,
        kIsAtOtherConsole = 22,
        kChangedMap = 30
    };
    constexpr uint32_t kForMatch = 2, kFriendsOnly = 2, kInMenu = 3;
    // Is the session open at all?
    const uint32_t closed = Call(ctx, base, party_status_get_text_index, session);
    if (closed != 0)
        return closed;
    const uint32_t members = session + 32;
    const uint32_t player = Call(ctx, base, session_find_player, members, playerId);
    int32_t playersThere = 0;
    // They sit at a controller of a console, which nobody may use yet
    const auto IsFree = [&](uint32_t which) { return Load32(session + 332 + console * 280 + which * 4) == kNone; };
    if (console != kNone)
    {
        if ((ShiftBit(console & 31) & Load32(session + 68 + uint32_t(int32_t(console) >> 5) * 4)) == 0)
            return kConsoleIsUnknown;
        // How many players has that console, together with this one ..
        playersThere = int32_t(Load32(session + 328 + console * 280));
        if (Call(ctx, base, session_row_find, members, playerId) == kNone && IsFree(controller))
            ++playersThere;
        // .. and with those who wait in the row? It has four entries and is a ring
        const int32_t start = int32_t(Load32(session + 20224)), end = int32_t(Load32(session + 20228));
        for (int32_t i = 0; i < 4; ++i)
        {
            const uint32_t entry = session + 19296 + uint32_t(i) * 232;
            const bool isInRow = start < end ? i >= start && i < end : start > end && (i >= start || i < end);
            if (isInRow && Load32(entry + 8) == console && IsFree(Load32(entry + 12)))
                ++playersThere;
        }
    }
    if (Load32(session + 20) == kForMatch && isGuest != 0)
        return kNoGuests;
    if (playersThere > int32_t(Load32(kMostPlayersOfConsole)))
        return kTooManyAtConsole;
    if (player != kNone)
    {
        // They are in the session already
        if (Load32(session + 4572 + player * 312) != console)
            return kIsAtOtherConsole;
    }
    else if (console == kNone || IsFree(controller))
    {
        if (True(Call(ctx, base, session_would_be_too_full, session, 0u, 1u)))
            return kIsFull;
    }
    if (Load32(session + 24) == kFriendsOnly && !True(isInvited))
        return kOnlyInvited;
    // A match goes on, on a map that players have changed, and the system may forbid such maps to this user
    if ((True(Call(ctx, base, game_in_progress)) && Load32(TlsSlot(ctx, kGame) + 16) == kInMenu) || True(mayUseChangedMaps))
        return 0;
    const uint32_t map = Call(ctx, base, active_session_get_map_variant);
    return map != 0 && Load8(map + 297) == 0 ? kChangedMap : 0;
})

// Ends a search for friends, and gives its memory back if that is wanted.
//   In:  r3 search
//        r4 mustFree
H3_REPLACE_INT(823D24B0, friends_search_destruct, {
    const uint32_t search = ctx.r3.u32, mustFree = ctx.r4.u32;
    GuestFrame frame(ctx, base, 32);
    Call(ctx, base, friends_search_destroy, search);
    // Give the memory back
    if ((mustFree & 1) != 0 && search != 0)
    {
        const uint32_t library = Call(ctx, base, library_global_get);
        Call(ctx, base, RtlFreeHeap, library, 0u, search);
    }
    return search;
})

// Begins to look for one session by its number at the online service.
//   In:  r3 search: {.., +8 the results, .., +69640 how much room they have, +69644 the session's number (8 bytes), +69652 which user}
//        r4 overlapped: tells later when it is done
//   Out: r3 = 0 or 997 (it goes on) if it began, otherwise the number of the failure
// (name unconfirmed)
H3_REPLACE_INT(823D27F0, session_by_id_search_begin, {
    const uint32_t search = ctx.r3.u32, overlapped = ctx.r4.u32;
    constexpr uint32_t kRoom = 0x11000;
    const uint32_t user = Load32(search + 69652);
    Store32(search + 69640, kRoom);
    const uint32_t roomAt = search + 69640;
    return Call(ctx, base, XSessionSearchByID, h3::native::Whole{Load64(search + 69644)}, user, roomAt, search + 8, overlapped);
})

// Ends all measurements of how good the connections to other consoles are, and gives their memory in the system back.
//   Out: r3 = a leftover, which nobody uses
H3_REPLACE_INT(823D2E50, connections_measure_dispose, {
    GuestFrame frame(ctx, base, 64);
    if (Load8(kMeasuringIsReady) == 0)
        return ctx.r3.u32;
    // One after the other
    const uint32_t found = frame.Address(0), iterator = frame.Address(4);
    Store32(iterator, Load32(kMeasurements));
    FillWords(iterator + 4, kNone, 2);
    while (true)
    {
        Store32(found, Call(ctx, base, data_iterator_next, iterator));
        if (Load32(found) == 0)
            break;
        // Is it really this one? A handle: the version in the upper half, the place in the lower half
        const uint32_t handle = Load32(iterator + 4), place = handle & 0xFFFF, list = Load32(kMeasurements);
        if (Load8(kMeasuringIsReady) == 0 || handle == kNone || int32_t(place) >= int32_t(Load32(list + 56)))
            continue;
        const uint32_t measurement = Load32(list + 68) + Load32(list + 36) * place, version = SignedShort(measurement);
        if (version == 0 || version != uint32_t(int32_t(handle) >> 16))
            continue;
        // The system lets go of it
        if (Call(ctx, base, XNetQosRelease, Load32(measurement + 8)) == 0)
            Store32(measurement + 8, 0);
        Call(ctx, base, datum_delete, Load32(kMeasurements), handle);
    }
    // Nothing can be measured any more
    Store8(Load32(kMeasurements) + 41, 0);
    Store8(kMeasuringIsReady, 0);
    return 0;
})

// Tells how one part of a connection goes on.
//   In:  r3 socket: which measurement
//        r4 partNumber: which of the consoles that are measured, 24 bytes each
//   Out: r3 = 0 nothing, 1 it waits, 2 it is under way, 3 or 5 it has failed, 4 it is done
// (name unconfirmed)
H3_REPLACE_INT(823D3160, socket_part_get_state, {
    const uint32_t socket = ctx.r3.u32, partNumber = ctx.r4.u32;
    GuestFrame frame(ctx, base, 16);
    if (Load8(kMeasuringIsReady) == 0)
        return 3;
    const uint32_t socketData = Call(ctx, base, datum_try_and_get, Load32(kMeasurements), socket);
    // Is it still there?
    if (socketData == 0)
        return 3;
    const uint32_t parts = Load32(socketData + 8);
    const uint32_t partOffset = partNumber * 24;
    const uint32_t part = parts + partOffset;
    const uint32_t flags = Load8(part + 8);
    // Bit 0: it is over; bit 2: well; bit 1: the other console doesn't want it
    if ((flags & 1) != 0)
    {
        if ((flags & 4) != 0)
            return 4;
        // 5 if bit 1 is set, else 3
        return (flags & 2) != 0 ? 5 : 3;
    }
    if ((flags & 0x10) != 0)
        return 2;
    // 1 if anything was sent already
    return Load16(part + 10) != 0 ? 1 : 0;
})

// Makes the list of all kinds of shared things and of all kinds of events that the consoles tell each other (see types/shared_things_names.h).
//   In:  r3 kinds: goes here: {.., +4 the kinds of things, .., +136 the kinds of events}
//        r4 thingKindCountAt: goes here, 22
//        r5 eventKindCountAt: goes here, 34
H3_REPLACE_INT(823D3608, simulation_type_collection_fill, {
    // The object of functions for each kind
    struct Entry
    {
        uint32_t kind, functions;
    };
    static constexpr Entry kThings[] = {
        {shared_things::kSlayerGlobals, 0x827BB420},
        {shared_things::kCtfGlobals, 0x827BB424},
        {shared_things::kAssaultGlobals, 0x827BB428},
        {shared_things::kOddballGlobals, 0x827BB42C},
        {shared_things::kKingGlobals, 0x827BB430},
        {shared_things::kTerritoriesGlobals, 0x827BB434},
        {shared_things::kJuggernautGlobals, 0x827BB438},
        {shared_things::kSandboxGlobals, kForgeKind},
        {shared_things::kInfectionGlobals, 0x827BB43C},
        {shared_things::kVipGlobals, 0x827BB440},
        {shared_things::kGamePlayer, 0x827BB444},
        {shared_things::kStatistics, 0x827BB450},
        {shared_things::kBreakableSurfaceGroup, 0x827BB460},
        {shared_things::kMapVariant, 0x827BB470},
        {shared_things::kUnit, 0x827BB484},
        {shared_things::kItem, 0x827BB4BC},
        {shared_things::kGeneric, 0x827BB4C0},
        {shared_things::kGenericGarbage, 0x827BB4C4},
        {shared_things::kVehicle, 0x827BB4C8},
        {shared_things::kProjectile, 0x827BB4D8},
        {shared_things::kWeapon, 0x827BB500},
        {shared_things::kDevice, 0x827BB520},
    };
    static constexpr Entry kEvents[] = {
        {shared_events::kDamageAftermath, 0x827BB454},
        {shared_events::kDamageSectionResponse, 0x827BB458},
        {shared_events::kBreakableSurfaceDamage, 0x827BB45C},
        {shared_events::kProjectileAttached, 0x827BB4DC},
        {shared_events::kProjectileEffect, 0x827BB4E0},
        {shared_events::kProjectileImpactEffect, 0x827BB4E4},
        {shared_events::kProjectileObjectImpactEffect, 0x827BB4E8},
        {shared_events::kGameEngine, 0x827BB528},
        {shared_events::kUnitBoardVehicle, 0x827BB490},
        {shared_events::kUnitPickup, 0x827BB4B0},
        {shared_events::kWeaponEffect, 0x827BB518},
        {shared_events::kWeaponEmptyClick, 0x827BB51C},
        {shared_events::kUnitExitVehicle, 0x827BB48C},
        {shared_events::kWeaponFire, 0x827BB504},
        {shared_events::kWeaponReload, 0x827BB508},
        {shared_events::kUnitThrowInitiate, 0x827BB494},
        {shared_events::kUnitMeleeInitiate, 0x827BB49C},
        {shared_events::kWeaponPickup, 0x827BB50C},
        {shared_events::kWeaponPutAway, 0x827BB510},
        {shared_events::kWeaponDrop, 0x827BB514},
        {shared_events::kVehicleFlip, 0x827BB4A8},
        {shared_events::kVehicleTrick, 0x827BB4AC},
        {shared_events::kDeviceTouch, 0x827BB524},
        {shared_events::kUnitThrowRelease, 0x827BB498},
        {shared_events::kUnitMeleeDamage, 0x827BB4A0},
        {shared_events::kUnitMeleeClang, 0x827BB4A4},
        {shared_events::kUnitEnterVehicle, 0x827BB488},
        {shared_events::kGameEngineRequestBootPlayer, 0x827BB52C},
        {shared_events::kPlayerRespawnRequest, 0x827BB448},
        {shared_events::kUnitEquipmentUse, 0x827BB4B4},
        {shared_events::kUnitEquipmentPickup, 0x827BB4B8},
        {shared_events::kProjectileSupercombineRequest, 0x827BB4EC},
        {shared_events::kObjectRefresh, 0x827BB328},
        {shared_events::kPlayerEditorRequest, 0x827BB44C},
    };
    constexpr uint32_t kLateKindEnd = 0x8270C590, kLeftOver = 0x827BB4A8;
    const uint32_t eventKindCountAt = ctx.r5.u32, thingKindCountAt = ctx.r4.u32, kinds = ctx.r3.u32;
    const uint32_t home = ctx.r1.u32;  // the caller's part of the stack, where a function can keep its arguments
    GuestFrame frame(ctx, base, 160);
    // The original keeps both addresses on the stack for a while
    Store32(home + 36, eventKindCountAt);
    Store32(home + 28, thingKindCountAt);
    // The one for Forge is only made here, at the first use: it gets its functions and its number, and is taken down when the game ends
    if ((Load32(kIsOnceMade) & 1) == 0)
    {
        Store32(kIsOnceMade, Load32(kIsOnceMade) | 1);
        // An object only has the address of its functions, and here also a number
        Store32(kForgeKind, kForgeKindFunctions);
        Store32(kForgeKindNumber, 6);
        // Its end is noted, so that it is called when the program ends
        Call(ctx, base, sub_8258DEC0, kLateKindEnd);
    }
    for (const Entry& thing : kThings)
        // Each kind of thing at its number
        Store32(kinds + 4 + thing.kind * 4, thing.functions);
    Store32(Load32(home + 28), shared_things::kCount);
    for (const Entry& event : kEvents)
        // And each kind of event
        Store32(kinds + 136 + event.kind * 4, event.functions);
    Store32(Load32(home + 36), shared_events::kCount);
    return kLeftOver;
})

// Looks which consoles are in the match: forgets those that are gone, and takes in the new ones.
//   In:  r3 watcher
//        r5 ownConsole: this console's place in the session; it is only kept
//   Out: r3 = 1 if it worked, 0 if it isn't the host
H3_REPLACE_INT(823D63D8, match_watcher_check_consoles, {
    const uint32_t watcher = ctx.r3.u32, ownConsole = ctx.r5.u32, callersStack = ctx.r1.u32;
    constexpr uint32_t kFollows = 1, kConsoleSize = 280, kConsoles = 32, kIsReady = 8;
    constexpr uint32_t kOwnPlace = 19092, kConnections = 19104, kConnectionSize = 12, kConsoleBits = 68;  // in the session
    GuestFrame frame(ctx, base, 80);
    Store32(callersStack + 36, ownConsole);
    const uint32_t found = frame.Address(0), search = frame.Address(8);  // where the search is, {.., +4 0}
    Store32(search, kNone);
    Store32(search + 4, 0);
    // The consoles that the watcher knows. One that is gone is forgotten; the others are noted, one bit for each
    uint32_t known = 0;
    while (True(Call(ctx, base, masked_entry_next, Load32(watcher + 4), search, found)))
    {
        const uint32_t view = Load32(found);
        if (Load32(view + 44) != 0)
            Call(ctx, base, simulation_view_delete, view);
        else
            known |= ShiftBit(Load32(view + 32));
    }
    // Only the host of the match takes new ones in
    if (Load32(Load32(watcher + 4) + 24) == kFollows)
        return 0;
    // All others of the session that are ready, but not known yet
    const uint32_t session = Load32(watcher + 12), ownPlace = Load32(session + kOwnPlace), consoles = session + kConsoles;
    for (uint32_t console = Call(ctx, base, bit_vector16_first_set, consoles); console != kNone; console = Call(ctx, base, bit_vector16_next_set,
        consoles, console))
    {
        const uint32_t entry = consoles + console * kConsoleSize;
        if (console == ownPlace || Load32(entry + 76) != kIsReady || (known & ShiftBit(console)) != 0)
            continue;
        // Its connection, if it has one
        const uint32_t sessionNow = Load32(watcher + 12);
        const bool hasConnection = (Load32(sessionNow + kConsoleBits + console / 32 * 4) & ShiftBit(console % 32)) != 0;
        Call(ctx, base, match_watcher_add_console, watcher, console, entry + 40, hasConnection
            ? Load32(sessionNow + kConnections + console * kConnectionSize) : kNone);
    }
    return 1;
})

// Begins what this console knows about another one in the match: its connection, and which shared things must be told to it.
//   In:  r3 view: {.., +4 its kind, .., +12 what is sent to the other console, +16 the match on this console, +20 the number of the view, .., +36 the
//        connections, +40 which one, .., +48 and +52 its state, .., +72 what the connection knows of the view, ..}
//        r4 connections: the list of them
//        r5 connection: which one
//        r6 consoleAddress: where the other console is
// (name unconfirmed)
H3_REPLACE_INT(823D6C68, simulation_view_begin, {
    const uint32_t view = ctx.r3.u32, connections = ctx.r4.u32, connection = ctx.r5.u32, consoleAddress = ctx.r6.u32;
    GuestFrame frame(ctx, base, 112);
    constexpr uint32_t kSimulationViewClose = 0x8239FDA0, kMostThings = 1024;
    Call(ctx, base, connection_get_or_open, connections, 3u, consoleAddress);
    const uint32_t channel = connections + 56 + connection * 4328, world = Load32(view + 16), kindOfView = Load32(view + 4);
    Store32(view + 36, connections);
    Store32(view + 40, connection);
    Store32(view + 64, channel);
    Store32(view + 44, 0);
    Store32(view + 68, Load32(channel + 2564));
    // Kinds 3 and 4 are for a match in which the host tells the others about each thing
    const bool hasThings = kindOfView == 3 || kindOfView == 4;
    if (hasThings)
    {
        // What is sent to the other console has three kinds of contents: events, the shared things, and what the players do
        const uint32_t contents = Load32(view + 12), events = contents + 16624, things = contents + 48, players = contents + 16664;
        const uint32_t allThings = Load32(world + 4), allEvents = allThings + 4168;
        const uint32_t number = Load32(view + 20), bit = ShiftBit(number);
        Store32(contents + 12, number);
        FillWords(contents + 16, 0, 7);
        Store8(contents + 8, 1);
        // The part that sends gets to know this view
        Store32(contents + 21560, view);
        Store32(contents + 44, contents + 21560);

        // The events: none is waiting. This view wants to hear of new ones: its bit and its address go into the lists
        Store32(events + 24, allEvents);
        Store32(events + 12, number);
        FillWords(events + 16, 0, 2);
        Store8(events + 8, 1);
        Store8(events + 9, 0);
        FillWords(events + 28, 0, 3);
        Call(ctx, base, match_contents_add_kind, contents + 4, 0u, events);
        Store32(allEvents + 8, bit | Load32(allEvents + 8));
        Store32(allEvents + 12 + number * 4, events);

        // The things: none is known to the other console (no thing, no version, nothing on its way)
        Store32(things + 12, number);
        Store32(things + 24, allThings);
        FillWords(things + 28, 0, 2);
        Store32(things + 16, bit);
        for (uint32_t i = 0; i < kMostThings; ++i)
        {
            const uint32_t entry = things + 40 + i * 16;
            Store32(entry, 0);
            Store32(entry + 4, kNone);
            Store32(entry + 8, 0);
            Store32(entry + 12, 0);
        }
        Call(ctx, base, memory_fill, things + 16424, 0u, 128u);
        FillWords(things + 16552, 0, 6);
        Store8(things + 9, 0);
        Store8(things + 10, 0);
        Store8(things + 8, 1);
        Call(ctx, base, match_contents_add_kind, contents + 4, 1u, things);
        // And into the lists of those who hear of new things
        const uint32_t sender = allThings + 4 + number * 4;
        Store32(sender, things);
        Store32(allThings + 64, bit | Load32(allThings + 64));
        // Tell it of each thing that is there and will not go away
        for (uint32_t i = 0; i < kMostThings; ++i)
        {
            enum : uint32_t { kIsThere = 1, kGoesAway = 2, kIsForAll = 4 };
            const uint32_t thing = allThings + 68 + i * 4;
            if ((Load8(thing) & (kIsThere | kGoesAway | kIsForAll)) != (kIsThere | kIsForAll))
                continue;
            // A handle: the version in the highest 4 bits, the number in the others. Then all of its values
            const uint32_t handle = uint32_t(Load8(thing + 1)) << 28 | i;
            Call(ctx, base, thing_set_state, Load32(sender), handle, 1u);
            const uint32_t allChanges = Call(ctx, base, shared_thing_get_all_changes, Load32(allThings), handle);
            if (allChanges != 0)
                Call(ctx, base, shared_thing_note_change_for_console, Load32(sender), handle, allChanges);
        }

        // What the players do: nothing was sent
        Store8(players + 8, 1);
        FillWords(players + 16, 0, 2);
        FillWords(players + 2584, 0, 2);
        Store32(players + 12, contents + 21560);
        SetToZero(players + 2456, 128);
        Call(ctx, base, match_contents_add_kind, contents + 4, 2u, players);
        Store32(contents + 21728, view);
        SetToZero(contents + 21732, 3);
    }
    // Do the two consoles play the same match with all of its things? Only worlds of the kinds 4, 6 and 8 do that
    const uint32_t kindOfWorld = Load32(world + 8);
    Store8(view + 72, 1);
    Store8(view + 120, h3::native::simulation_world::IsClient(kindOfWorld) ? 0 : 1);
    // What the connection needs: {1, +4 the view, +8 whom to call when it closes, +12 how many kinds of contents, +16 those: a number and the
    // address}. The original puts them on the stack first
    const uint32_t user = view + 72, kinds = frame.Address(0), parts = frame.Address(16);
    const uint32_t count = hasThings ? 1 : 0;
    if (hasThings)
    {
        Store32(kinds, 26);
        Store32(parts, Load32(view + 12) + 4);
    }
    Store32(user + 4, view);
    Store32(user + 8, kSimulationViewClose);
    Store32(user + 12, count);
    for (uint32_t i = 0; i < count; ++i)
    {
        Store32(user + 16 + i * 8, Load32(kinds + i * 4));
        Store32(user + 20 + i * 8, Load32(parts + i * 4));
    }
    Store8(view + 121, 0);
    Store32(channel + 2556, user);
    Store8(view + 124, 0);
    // It begins
    return Call(ctx, base, simulation_view_set_state, view, Load32(view + 48), Load32(view + 52));
})

// Sends the saved state of the match to a console that has come later, piece by piece, as fast as its connection can take it.
//   In:  r3 view
H3_REPLACE_INT(823D8488, simulation_view_send_saved_state, {
    const uint32_t view = ctx.r3.u32;
    GuestFrame frame(ctx, base, 65664);
    enum Step : uint32_t { kBegin = 1, kSendPieces = 3, kSendEnd = 4, kWaitForAnswer = 5 };
    constexpr uint32_t kIsOpen = 5, kGiveUp = 5, kSavedState = 42, kHeadBytes = 16;  // the kind of message, and how large its beginning is
    // The other console has a connection, and has said that it is ready
    if (Load32(view + 64) == 0 || Load8(view + 121) == 0)
        return view;
    // There is no saved state
    if (Load8(kPackedState) == 0)
        return Call(ctx, base, simulation_view_give_up, view, kGiveUp);
    const int32_t neededRoom = int32_t(Load32(kSpeedLimit) * 3) / 2;
    // The channel holds 512 pieces of 32 bytes that nobody has confirmed yet
    const auto Room = [&]
    {
        const uint32_t channel = Load32(view + 64);
        return Load32(channel + 2572) == kIsOpen ? int32_t((Load32(channel + 2452) - Load32(channel + 2448) + 512) << 5) : 0;
    };
    const auto Send = [&](uint32_t message, uint32_t bytes) { return Call(ctx, base, simulation_view_send, view, kSavedState, bytes, message, 0u); };
    uint32_t last = view;
    bool isEnough = false;
    // As long as the connection has enough room
    while (!isEnough && Room() >= neededRoom)
    {
        last = Now(ctx, base);
        const uint32_t step = Load32(view + 160);
        Store32(view + 148, last);
        switch (step)
        {
        case kBegin:
        {
            const uint32_t message = frame.Address(0);
            FillWords(message, 0, 4);
            Store32(message + 4, Load32(view + 144));
            last = Send(message, kHeadBytes);
            Store32(view + 160, kSendPieces);
            break;
        }
        case kSendPieces:
        {
            // The next piece, or what is left of the state: {1, +4 where it begins, +8 how long it is, .., +16 the bytes}
            const uint32_t message = frame.Address(16), pieceSize = Load32(kPieceSize), wholeSize = Load32(kPackedStateSize),
                place = Load32(view + 156);
            uint32_t size = 0;
            if (int32_t(place) >= 0 && int32_t(place) < int32_t(wholeSize))
                size = int32_t(place + pieceSize) >= int32_t(wholeSize) ? wholeSize - place : pieceSize;
            if (int32_t(size) > 0)
            {
                const uint32_t savedState = Load32(kPackedStateData);
                FillWords(message, 0, 4);
                Store8(message, 1);
                Store32(message + 4, place);
                Store32(message + 8, size);
                Call(ctx, base, memory_copy, message + kHeadBytes, savedState + place, size);
                last = Send(message, Load32(message + 8) + kHeadBytes);
                Store32(view + 156, size + Load32(view + 156));
            }
            // It was the last piece
            if (size != Load32(kPieceSize))
                Store32(view + 160, kSendEnd);
            break;
        }
        case kSendEnd:
            last = Send(view + 164, kHeadBytes);
            Store32(view + 160, kWaitForAnswer);
            isEnough = true;
            break;
        case kWaitForAnswer:
            isEnough = true;
            break;
        default:
            // This can't be: give this console up
            last = Call(ctx, base, simulation_view_give_up, view, kGiveUp);
        }
    }
    return last;
})

// Sends to another console what has changed in the results of the match, and notes what it knows now.
//   In:  r3 sender: {the view, .., +8 how many times it has sent, .., +16 what the other console knows already, .., +24736 when it was sent}
H3_REPLACE_INT(823D8AA8, match_statistics_send, {
    const uint32_t sender = ctx.r3.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 25616);
    constexpr uint32_t kChangesBytes = 0x63E0, kPlayerBytes = 312, kMessageStatistics = 43;
    // Nobody has an entry yet: the look (200 bytes), what follows it (72 bytes), and two numbers
    const uint32_t message = frame.Address(0);
    for (uint32_t i = 0; i < 16; ++i)
    {
        const uint32_t player = message + 56 + i * kPlayerBytes;
        Call(ctx, base, memory_fill, player, 0u, 200u);
        Call(ctx, base, memory_fill, player + 200, 0u, 72u);
        Store32(player + 236, kNone);
        Store32(player + 232, kNone);
    }
    Call(ctx, base, memory_fill, message, 0u, uint32_t(kChangesBytes));
    const uint32_t known = sender + 16;
    const uint32_t changes = Call(ctx, base, match_statistics_make_changes, known, message + 8);
    uint32_t last = changes;
    // Something has changed, and the other one hasn't got the final results already
    if (True(changes) && Load8(known) == 0)
    {
        // The message: {which match, +4 the number of the message, +8 what has changed}
        const uint32_t view = Load32(sender);
        Store32(message, Load32(view + 52));
        Store32(message + 4, Load32(sender + 8));
        Call(ctx, base, simulation_view_send, view, uint32_t(kMessageStatistics), uint32_t(kChangesBytes), message, 0u);
        // From now on the other one knows all this
        Store8(sender + 17, Load8(kStatisticsHasPlaces));
        Store32(sender + 20, Load32(kStatisticsStart));
        Store8(sender + 24, Load8(kStatisticsAreValid));
        Store32(sender + 28, Load32(kStatisticsEnd));
        Store8(known, Load8(kStatisticsAreDone));
        Call(ctx, base, memory_copy, sender + 32, kStatisticsPlayers, 4864u);
        Call(ctx, base, memory_copy, sender + 4960, kStatisticsCounts, 0x4BE0u);
        Copy(sender + 4896, kStatisticsTeams, 64);
        last = Call(ctx, base, memory_copy, sender + 0x5F40, kStatisticsConsoles, 352u);
        Store32(sender + 8, Load32(sender + 8) + 1);
    }
    // When this was. The game's clock may stand still
    if (Load8(kClockIsHeld) != 0)
    {
        Store32(sender + 24736, Load32(kHeldTime));
        return last;
    }
    const uint32_t now = Call(ctx, base, system_milliseconds);
    Store32(sender + 24736, now);
    return now;
})

// Sets up the list of all connections to other consoles.
//   In:  r3 connections: the list to set up
//        r5 typesGiven, r6 gatesGiven, r7 handlerGiven: other parts of the network. They are only kept: the function takes them from
//          their places in memory
//        r8 settings: how many bytes and how often, ..
//   Out: r3 = always 1
H3_REPLACE_INT(823D8DC0, connections_construct, {
    const uint32_t home = ctx.r1.u32;  // the caller's part of the stack, where a function can keep its arguments
    const uint32_t settings = ctx.r8.u32, handlerGiven = ctx.r7.u32, gatesGiven = ctx.r6.u32, typesGiven = ctx.r5.u32, connections = ctx.r3.u32;
    GuestFrame frame(ctx, base, 64);
    constexpr uint32_t kOwners = 4, kConnections = 32, kConnectionBytes = 4328;
    Store32(home + 44, gatesGiven);
    Store32(home + 52, handlerGiven);
    Store32(home + 20, connections);
    Store32(home + 36, typesGiven);
    // The list needs other parts of the network, which are there already
    const uint32_t list = Load32(kNetworkConnections);
    Store32(list, Load32(kNetworkLinks));
    Store32(list + 4, Load32(kNetworkMessageGates));
    Store32(list + 8, Load32(kNetworkMessageHandler));
    Store32(list + 12, Load32(kNetworkMessageTypes));
    Store32(list + 16, settings);
    // Places for the sessions that use them
    for (uint32_t i = 0; i < kOwners; ++i)
    {
        Store32(list + 20 + i * 8, 0);
        Store32(list + 24 + i * 8, kNone);
    }
    // Counts how much is sent
    Call(ctx, base, rate_counter_initialize, list + 0x21E58, Load32(Load32(list + 16) + 292));
    // It is ready, but nothing is sent or received yet
    Store8(list + 139090, 1);
    Store8(list + 139091, 0);
    Store8(list + 139092, 0);
    // The time, which the game can hold
    uint32_t isHeld = Load8(kClockIsHeld), heldTime = Load32(kHeldTime);
    const auto Time = [&]
    {
        if (isHeld != 0)
            return heldTime;
        const uint32_t now = Call(ctx, base, system_milliseconds);
        isHeld = Load8(kClockIsHeld);
        heldTime = Load32(kHeldTime);
        return now;
    };
    Store32(list + 139080, Time());
    Store32(list + 139084, Time());
    for (uint32_t i = 0; i < kConnections; ++i)
    {
        const uint32_t connection = list + 56 + i * kConnectionBytes;
        Call(ctx, base, memory_fill, connection, 0u, kConnectionBytes);
        Call(ctx, base, connection_construct, connection);
        Store32(connection + 2788, kNone);
    }
    // Nothing was measured so far
    Store32(list + 138752, 0);
    Store32(list + 138804, Time());
    Store32(list + 138800, 0);
    Store32(list + 138756, 0);
    Store32(list + 139072, kNone);
    Store32(list + 138808, kNone);
    Store32(list + 138772, kNone);
    Store8(list + 138761, 0);
    return 1;
})

// Decides whether a connection sends a packet now, how big it may be, and how much of it the voices get. Usually a connection has a
// number of packets for each second; when a full second is over it may send as many bytes as were measured for it.
//   In:  r3 connections: all of this console: +16 the settings, +56 the connections, 4328 bytes each
//        r4 channel: the connection
//        r5 hasUsual: 1 if one of its usual parts has something to send
//        r6 hasOther: 1 if one of its other parts has something to send
//        r7 isNumbered: 1 if the packet must have a number, so that the other console tells when it has come
//        r8 isNumberedAt, r9 isFullAt, r10 sizeAt: whether it gets a number, whether it is filled up to its full size, and its size go here
//        on the stack (84) voiceSizeAt: how many bytes of voices go with it goes here; (100) voices: these bytes
//   Out: r3 = 1 if it sends
// (name unconfirmed)
H3_REPLACE_INT(823D9688, connection_choose_packet, {
    constexpr uint32_t kFour = 0x8202A1A4, kMinusOneRate = 0x82032938, k128 = 0x82033558, k1000 = 0x820336F0, kRateOfVoices = 0x82809718,
        kVoiceConsoles = 0x82809E9C;
    constexpr uint32_t kConnected = 4, kIsUp = 5, kMostVoice = 512, kHeadSize = 45, kLeastSize = 48, kMostSize = 1536;
    const uint32_t voices = Load32(ctx.r1.u32 + 100);
    const uint32_t voiceSizeAt = Load32(ctx.r1.u32 + 84);
    const uint32_t isNumberedAt = ctx.r8.u32, isFullAt = ctx.r9.u32, sizeAt = ctx.r10.u32;
    uint32_t isNumbered = ctx.r7.u32;
    const bool hasOther = True(ctx.r6.u32);
    const bool hasUsual = True(ctx.r5.u32);
    const uint32_t connections = ctx.r3.u32, channel = ctx.r4.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 176);
    const uint32_t sizeNowAt = frame.Address(0), voiceWishAt = frame.Address(4);
    const double zero = Real(kZero), one = Real(kOne), half = Real(kHalf), noLimit = Real(kMinusOneRate);
    const auto getTime = [&]() { return Load8(kClockIsHeld) != 0 ? Load32(kHeldTime) : Call(ctx, base, system_milliseconds); };
    // Makes a whole number of a fraction, rounded
    const auto rounded = [&](double number) { return ToWhole(Single(number + half)); };

    // Which of the connections is it?
    const uint32_t number = uint32_t(int32_t(channel - connections - 56) / 4328);
    const uint32_t connection = number * 4328 + connections + 56;
    // Has it been quiet for too long? Then something must be sent, whatever the limits say
    bool isOverdue = false;
    if (int32_t(Load32(connection + 2572)) >= int32_t(kConnected))
    {
        const uint32_t lastSent = Load32(connection + 2648);
        isOverdue = int32_t(getTime() - lastSent) >= int32_t(Load32(Load32(connections + 16) + 148));
        if (isOverdue)
            isNumbered = 1;
    }
    const bool hasVoice = True(Call(ctx, base, connection_has_voice, number, 0u, voiceWishAt));
    const uint32_t now = getTime();

    // Is it used for a match, or are there voices? Then it sends regularly. While the connection is measured (+4076) a packet may also be
    // wanted only for its full size (+4083)
    const uint32_t ofMatch = Load32(channel + 2556);
    const bool isMeasured = Load8(channel + 4076) != 0;
    const bool isFull = isMeasured && !isOverdue && Load8(channel + 4083) != 0;
    const bool isRegular = isFull || (!isOverdue && (ofMatch != 0 || hasVoice));

    // How many packets for each second: 0 means none now, -1 no limit
    double rate = zero;
    if (isOverdue)
        rate = noLimit;
    else if (isRegular)
        rate = isMeasured ? Real(channel + 4088) : ofMatch != 0 ? noLimit : Real(kRateOfVoices);
    else if (hasUsual)
        rate = noLimit;
    else if (hasOther && isMeasured && (Load8(channel + 4077) != 0 || Load8(channel + 4078) != 0))
        rate = Real(kFour);

    if (Load32(channel + 2572) == kIsUp && !isOverdue)
    {
        // At most 128 packets may be on the way without an answer (+68 the last one that was sent, +2400 the last one that was answered). The
        // less room is left, the longer the pause between two packets, between two limits of the settings. A higher rate comes down to
        // that, and if nothing wants to go a packet goes at that pace all the same
        const uint32_t settings = Load32(connections + 16);
        const uint32_t room = Load32(channel + 2400) - Load32(channel + 68) + 128;
        const double roomLeft = Single(ToReal(room) / Single(Real(settings + 188) * Real(k128)));
        if (roomLeft < one)
        {
            const double shortest = Real(settings + 192), longest = Real(settings + 196);
            const double pause = Single(Single(longest - shortest) * Single(one - roomLeft) + shortest);
            const double highestRate = Single(one / pause);
            if (!(rate > zero) || !(rate < highestRate))
                rate = highestRate;
        }
    }
    if (isRegular)
        isNumbered = 1;

    // How long ago was the last packet?
    uint32_t since = now - Load32(channel + 4072);
    if (int32_t(since) < 0)
    {
        Store32(channel + 4072, now);
        since = 0;
    }
    // Is it too early for the next one at this rate?
    uint32_t pause = kNone;
    bool maySend = rate != zero;
    if (rate > zero)
    {
        pause = rounded(Single(Real(k1000) / rate));
        maySend = int32_t(since) >= int32_t(pause);
    }

    // How many bytes may it have? As many bits as were measured for one second (+4084), for the time since the last packet; a longer time
    // counts as one second. The head of a packet goes off from that
    const uint32_t bitsPerSecond = isRegular && isMeasured ? Load32(channel + 4084) : kNone;
    uint32_t mostBytes = kNone;
    if (maySend && int32_t(bitsPerSecond) >= 0)
    {
        const uint32_t milliseconds = int32_t(since) > 1000 ? 1000 : since;
        const int32_t bits = int32_t(milliseconds * bitsPerSecond) / 1000;
        mostBytes = uint32_t(bits / 8) - kHeadSize;
        maySend = int32_t(mostBytes) >= int32_t(kLeastSize);
    }
    if (!maySend)
        return 0;
    if (int32_t(pause) >= 0)
        Store32(channel + 4072, now);

    uint32_t voiceSize = 0;
    if (hasVoice)
    {
        // Which part of the packet the voices may have: all of it if nothing else wants to go, otherwise what the settings say
        double share = one;
        if (hasUsual)
        {
            const uint32_t ofMatchNow = Load32(channel + 2556), settings = Load32(connections + 16);
            share = Real(settings + (ofMatchNow == 0 ? 280 : Load8(ofMatchNow + 48) != 0 ? 272 : 276));
        }
        uint32_t voiceRoom = kMostVoice;
        if (int32_t(mostBytes) >= 0)
        {
            const uint32_t wish = rounded(ToReal(mostBytes) * share);
            voiceRoom = int32_t(wish) > int32_t(kMostVoice) ? kMostVoice : wish;
        }
        // Not enough for all that waits: note it
        if (isMeasured && int32_t(voiceRoom) < int32_t(Load32(voiceWishAt)))
            Store8(connection + 4093, 1);
        if (Load8(kVoicesAreReady) != 0 && Load32(kVoiceRules) != 0)
        {
            const uint32_t console = Load32(kVoiceConsoles + (number << 2));
            if (console != kNone)
                voiceSize = Call(ctx, base, voice_pieces_write, kVoicePacketsAreReady, console, voices, voiceRoom);
        }
    }

    // What is left for the rest, but never less than 48 bytes
    uint32_t size = kMostSize;
    if (int32_t(mostBytes) >= 0)
    {
        const uint32_t left = mostBytes - voiceSize;
        size = int32_t(left) <= int32_t(kLeastSize) ? kLeastSize : left;
    }
    Store32(sizeNowAt, size);
    if (!True(Call(ctx, base, packet_limit_size, 0u, voiceSize, sizeNowAt)))
        return 0;
    const uint32_t limitedSize = Load32(sizeNowAt);
    Store8(isNumberedAt, isNumbered);
    Store8(isFullAt, isFull ? 1 : 0);
    Store32(sizeAt, limitedSize);
    Store32(voiceSizeAt, voiceSize);
    return 1;
})

// Gives the connection to a console: the one that there is already, or a new one, or one that nobody uses any more.
//   In:  r3 connections: {.., +16 the settings of the network, +20 for each session the one who looks after its connections, +56 the list}
//        r4 session: the number of the session that needs it
//        r5 address: 36 bytes
//   Out: r3 = its number, or -1
H3_REPLACE_INT(823D9EA0, connection_get_or_open, {
    constexpr uint32_t k1000 = 0x820336F0;
    // One connection, seen from the beginning of its place: {+56 its channel, +2728 its state (0 free, 2 open), +2732 since when it is open,
    // +2736 bits for the sessions that want to hear of news, +2737 bits for the sessions that use it, +2744 the address}
    constexpr uint32_t kSize = 4328, kCount = 32, kState = 2728, kSince = 2732, kWantsNews = 2736, kUsers = 2737, kAddress = 2744;
    const uint32_t address = ctx.r5.u32, session = ctx.r4.u32, connections = ctx.r3.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 400);
    const auto At = [&](uint32_t number) { return connections + number * kSize; };
    const auto Setting = [&](uint32_t offset) { return Load32(Load32(connections + 16) + offset); };

    // Notes that the session uses this connection, and tells the one who looks after its connections
    const auto Use = [&](uint32_t number) {
        const uint32_t entry = At(number);
        const uint32_t wantsNews = Load8(entry + kWantsNews);
        Store8(entry + kUsers, ShiftBit(session) | uint32_t(Load8(entry + kUsers)));
        if ((wantsNews & 2) != 0)
        {
            const uint32_t keeper = Load32((session << 3) + connections + 20);
            CallMethod(ctx, base, keeper, 12, number, Load32(entry + 2740), 1u);
        }
        return number;
    };
    // A window of time in which something is measured: its length in milliseconds, a twentieth of it, and how many of it fit into a second.
    // Nothing is measured so far
    const auto ClearWindow = [&](uint32_t window) {
        const uint32_t length = Setting(292);
        Store64(window, 0);
        Store64(window + 8, 0);
        Store32(window + 16, 0);
        Store32(window + 28, length);
        Store32(window + 32, uint32_t(int32_t(length) / 20));
        StoreFloat(window + 36, Single(Real(k1000) / ToReal(length)));
        Store32(window + 20, 0);
        Store32(window + 24, 0);
        Store32(window + 40, 0);
        Call(ctx, base, memory_fill, window + 44, 0u, 160u);
        Store32(window + 204, 0);
        Store32(window + 208, 0);
    };
    // Sets up a connection from anew
    const auto Open = [&](uint32_t number) {
        const uint32_t entry = At(number);
        // The address as text, for the log
        Call(ctx, base, network_address_get_text, address, frame.Address(32), 256u, 0u, 0u);
        // Open the channel, through which the packets go
        const uint32_t first = Load32(connections), second = Load32(connections + 4), third = Load32(connections + 8),
            fourth = Load32(connections + 12);
        Store32(frame.Address(4), kChannelSettings);
        Call(ctx, base, channel_open, entry + 56, 0u, 0u, first, connections, second, third, fourth);
        const uint32_t firstSpeed = Setting(624);
        Store32(entry + kState, 2);
        Store32(entry + 2472, firstSpeed);
        // The time now, or the time that stands still
        uint32_t isFixed = Load8(kClockIsHeld), fixedTime = Load32(kHeldTime), since = fixedTime;
        if (isFixed == 0)
        {
            since = Call(ctx, base, system_milliseconds);
            isFixed = Load8(kClockIsHeld);
            fixedTime = Load32(kHeldTime);
        }
        Store32(entry + kSince, since);
        Store32(entry + 2740, kNone);
        Call(ctx, base, memory_copy, entry + kAddress, address, 36u);
        Store32(entry + 2880, isFixed != 0 ? fixedTime : Call(ctx, base, system_milliseconds));
        // Nothing is known about the other console yet: usual values for how long a packet takes there and back, and how fast to send
        Store32(entry + 2884, 0);
        Store32(entry + 2888, 0);
        Store32(entry + 2812, kNone);
        Store32(entry + 2824, 0);
        Store32(entry + 2808, kNone);
        Store32(entry + 2820, Load32(kFirstRoundTrip));
        Store32(entry + 2816, Load32(kFirstRoundTrip));
        const uint32_t speed = Setting(624);
        Store32(entry + 2828, speed);
        Store32(entry + 2472, speed);
        ClearWindow(entry + 2896);
        ClearWindow(entry + 3112);
        ClearWindow(entry + 3328);
        // Two windows of another kind
        Store32(entry + 3544, Setting(296));
        Call(ctx, base, time_window_clear, entry + 3544);
        Store32(entry + 3816, Setting(296));
        Call(ctx, base, time_window_clear, entry + 3816);
        Store16(entry + 2738, 0);
        Store32(entry + 2780, 0);
        Store32(entry + 2784, kNone);
        // The address is not known to work so far
        Call(ctx, base, connection_clear_address, connections, number, 0u, 0u);
        for (uint32_t at = 4360; at <= 4368; ++at)
            Store8(entry + at, 0);
        return Use(number);
    };

    // Is there one to this address already?
    for (uint32_t number = 0; number < kCount; ++number)
    {
        if (Load32(At(number) + kState) != 0 && True(Call(ctx, base, network_addresses_are_same_console, address, At(number) + kAddress)))
            return Use(number);
    }
    // No: take a free place
    for (uint32_t number = 0; number < kCount; ++number)
    {
        if (Load32(At(number) + kState) == 0)
            return Open(number);
    }
    // None is free: take one that is open, but that no session uses any more
    for (uint32_t number = 0; number < kCount; ++number)
    {
        if (Load32(At(number) + kState) != 0 && Load8(At(number) + kUsers) == 0)
        {
            Call(ctx, base, connection_close, connections, number);
            return Open(number);
        }
    }
    return kNone;
})

// Chooses which skill the others may have in the search for a match: from the best and the worst of the own group.
//   In:  r3 matchmaking: the search
//        r4 mustBeClose: 1 if a group was found already, whose skill counts now
// (name unconfirmed)
H3_REPLACE_INT(823DE3F0, matchmaking_choose_players, {
    const uint32_t matchmaking = ctx.r3.u32, mustBeClose = ctx.r4.u32;
    GuestFrame frame(ctx, base, 1104);
    constexpr uint32_t kIsGood = 18;
    constexpr int32_t kLowest = 1, kHighest = 50;
    const uint32_t playlist = Load32(kOnlineSettings);
    if (playlist == 0)
        return matchmaking;
    // The whole group must agree
    const uint32_t lifeCycle = Load32(matchmaking + 12), session = Load32(lifeCycle + 80), group = frame.Address(64);
    if (const uint32_t state = Call(ctx, base, matchmaking_describe_group, session, group); state != kIsGood)
        return state;
    const uint32_t lowestSkill = Load32(group + 144), highestSkill = Load32(group + 148);
    // The wish: {the highest skill, +4 the lowest one, +8 the lowest and +12 the highest that others may have, +16 to +24 how large a group may be,
    // +28 and +32 the fewest and the most players}
    const uint32_t wish = frame.Address(16);
    SetToZero(wish, 36);
    Store32(wish, highestSkill);
    Store32(wish + 4, lowestSkill);
    // How far away the others may be; the file of the playlist says that
    const auto InRange = [&](uint32_t skill)
    {
        Store32(frame.Address(0), skill);
        if (int32_t(skill) <= kLowest)
            return Load32(kLowestSkill);
        return int32_t(skill) < kHighest ? skill : Load32(kHighestSkill);
    };
    Store32(wish + 8, InRange(lowestSkill - Call(ctx, base, playlist_get_skill_distance, lowestSkill)));
    Store32(wish + 12, InRange(highestSkill + Call(ctx, base, playlist_get_skill_distance, highestSkill)));
    // How large a group may be. If a group was found already, it is the one that counts now
    if (!True(mustBeClose) || Call(ctx, base, matchmaking_describe_group, Load32(lifeCycle + 88), group) == kIsGood)
        Call(ctx, base, matchmaking_choose_party_sizes, group, playlist, wish + 16, wish + 20, wish + 24);
    else
    {
        Store32(wish + 16, Load32(playlist + 116));
        Store32(wish + 20, Load32(playlist + 120));
    }
    Store32(wish + 28, Call(ctx, base, playlist_get_least_players, playlist));
    Store32(wish + 32, Call(ctx, base, playlist_get_most_players, playlist));
    return Call(ctx, base, search_wish_set, session + 0x66D1C, wish);
})

// The group leaves a match: everybody may join again, the game ends, and the menu comes.
//   In:  r3 lifeCycleState: +56 the number of the match
//        r4 nextState
H3_REPLACE_INT(823E1D90, life_cycle_in_match_exit, {
    const uint32_t lifeCycleState = ctx.r3.u32, nextState = ctx.r4.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 32);
    // The last thing that was called leaves its answer
    uint32_t last = lifeCycleState;
    const uint32_t session = OpenSession(kPartySession);
    if (session != 0)
    {
        // Who may join is as usual again
        Store8(session + 426753, 0);
        last = Call(ctx, base, session_set_who_may_join, session, kNone, kNone, kNone, 0u);
    }
    const uint32_t game = TlsSlot(ctx, kGame);
    const bool isMatchRunning = game != 0 && Load8(game + 63520) != 0 && Load8(game) == 0 && Load8(game + 1) != 0;
    // It is this match that still runs: end it
    if (isMatchRunning && Load64(game + 24) == Load64(lifeCycleState + 56))
        last = Call(ctx, base, network_session_begin_end, 0u);
    if (Load32(nextState + 8) != 4 && Load8(kStaysInMatch) == 0)
        last = Call(ctx, base, main_request_menu);
    Store8(kIsMenuWanted, 1);
    return last;
})

// Chooses whether the group looks for the matches of others, or opens one of its own: with a chance that depends on how many they are.
//   In:  r3 matchmaking: the search
//        r4 mustOpen: 1 if only a match of its own is wanted
//   Out: r3 = 1 to look for others, 2 to open one
// (name unconfirmed)
H3_REPLACE_INT(823E4440, matchmaking_choose_role, {
    const uint32_t matchmaking = ctx.r3.u32, mustOpen = ctx.r4.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 48);
    constexpr uint32_t k0_01 = 0x820334A8, kIsClosed = 3, kLookForOthers = 1, kOpenOwn = 2, kMostPlayers = 16;
    // Others can't reach this console if its network is closed
    if (Call(ctx, base, network_get_nat_type) == kIsClosed)
        return kLookForOthers;
    if (True(mustOpen))
        return kOpenOwn;
    const uint32_t session = Load32(Load32(matchmaking + 12) + 80), playerCount = Load32(session + 4552);
    const double random = NextRandomUnit(NetworkRandomSeed());
    // The file of the playlist has a percent for each number of players, from 1 to 16
    const uint32_t playlist = Load32(kOnlineSettings);
    double chance = Real(kHalf);
    if (playlist != 0)
    {
        const uint32_t place = playerCount - 1 < kMostPlayers - 1 ? playerCount - 1 : kMostPlayers - 1;
        chance = Single(double(Load8(playlist + 208 + place)) * Real(k0_01));
    }
    return random > chance ? kLookForOthers : kOpenOwn;
})
