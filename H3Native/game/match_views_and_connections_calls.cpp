// Functions with which a console joins a running match and stays in step with it, and functions that open, watch and close the
// connections to other consoles.
//
// They call other functions of the game or change its memory, in the same order as the original.
// H3Native/README.md explains how to read these functions; names are guesses.

#include "game/game_state_layout.h"
#include "game/network_clock.h"
#include "objects/call_helpers.h"
#include "replace.h"
#include "types/simulation_kinds.h"

#include <algorithm>
#include <bit>
#include <cmath>
#include <cstdint>

H3_GAME_FUNCTION(82080608, system_milliseconds);
H3_GAME_FUNCTION(820807A0, game_is_playback);
H3_GAME_FUNCTION(8208B8A0, party_session_find);
H3_GAME_FUNCTION(82094818, network_game_get_session);
H3_GAME_FUNCTION(820980E8, masked_entry_next);
H3_GAME_FUNCTION(820A24C8, player_record_find_by_console);
H3_GAME_FUNCTION(82126AC8, simulation_view_flush);
H3_GAME_FUNCTION(82183EF0, crc_checksum_buffer);
H3_GAME_FUNCTION(8219C470, packed_state_pack_now);
H3_GAME_FUNCTION(821A18D0, kept_memory_get_level_checksum);
H3_GAME_FUNCTION(821A1948, level_checksum_is_same);
H3_GAME_FUNCTION(821E2528, film_read_first_state);
H3_GAME_FUNCTION(8239F6C0, simulation_restart_world);
H3_GAME_FUNCTION(8239FDD8, simulation_view_new);
H3_GAME_FUNCTION(823A0E60, address_from_secure_address);
H3_GAME_FUNCTION(823A0FD8, network_addresses_are_same_console);
H3_GAME_FUNCTION(823A1138, address_connect);
H3_GAME_FUNCTION(823A1190, address_get_connection_state);
H3_GAME_FUNCTION(823A1538, session_id_get_text);
H3_GAME_FUNCTION(823A15A0, address_get_number);
H3_GAME_FUNCTION(823B0CF0, session_set_peer_value);
H3_GAME_FUNCTION(823BD2C8, simulation_set_next_step);
H3_GAME_FUNCTION(823BD538, simulation_catch_up);
H3_GAME_FUNCTION(823BE7A0, simulation_wait_for_host);
H3_GAME_FUNCTION(823BEE08, network_state_send_to_first);
H3_GAME_FUNCTION(823BF538, simulation_find_console);
H3_GAME_FUNCTION(823BFB50, session_stop);
H3_GAME_FUNCTION(823BFD00, simulation_wait_for_consoles_begin);
H3_GAME_FUNCTION(823C9C08, session_find_peer_of);
H3_GAME_FUNCTION(823C9D48, session_find_console_by_machine);
H3_GAME_FUNCTION(823CA610, session_find_player);
H3_GAME_FUNCTION(823CF560, session_host_drops_console);
H3_GAME_FUNCTION(823D4A78, match_views_are_ready);
H3_GAME_FUNCTION(823D5920, match_watcher_find_console);
H3_GAME_FUNCTION(823D6678, match_watcher_add_console);
H3_GAME_FUNCTION(823D6C68, simulation_view_begin);
H3_GAME_FUNCTION(823D71E8, simulation_view_send);
H3_GAME_FUNCTION(823D7410, simulation_view_set_state);
H3_GAME_FUNCTION(823D7510, simulation_view_send_state);
H3_GAME_FUNCTION(823D7868, simulation_view_test_level);
H3_GAME_FUNCTION(823D7F60, simulation_view_update_state);
H3_GAME_FUNCTION(823D81F0, simulation_view_give_up);
H3_GAME_FUNCTION(823D8418, simulation_view_end_sending_state);
H3_GAME_FUNCTION(823D86F8, simulation_view_waits_for_things);
H3_GAME_FUNCTION(823D8820, input_sender_set_active);
H3_GAME_FUNCTION(823DA388, connection_update_address);
H3_GAME_FUNCTION(823DA470, connection_update_channel);
H3_GAME_FUNCTION(823DA878, connection_set_state);
H3_GAME_FUNCTION(823DB438, session_make_connection_address);
H3_GAME_FUNCTION(823DB510, connection_clear_address);
H3_GAME_FUNCTION(823DB638, connection_get_address_state);
H3_GAME_FUNCTION(823DC918, connection_set_rate);
H3_GAME_FUNCTION(823DCFD0, network_send_speed_update);
H3_GAME_FUNCTION(823DD1C0, address_is_set);
H3_GAME_FUNCTION(823DD230, address_is_same);
H3_GAME_FUNCTION(823EE8A8, view_add_message);
H3_GAME_FUNCTION(823FE230, system_session_get_description);
H3_GAME_FUNCTION(823FE300, system_session_get_address);
H3_GAME_FUNCTION(824102E0, machine_players_construct);
H3_GAME_FUNCTION(82410348, player_change_collect);
H3_GAME_FUNCTION(82410480, machine_players_get_late_ones);
H3_GAME_FUNCTION(82417FC0, channel_begin_connecting);
H3_GAME_FUNCTION(82418148, channel_note_partner);
H3_GAME_FUNCTION(82418588, channel_close);
H3_GAME_FUNCTION(82419D68, event_sender_reset);
H3_GAME_FUNCTION(8241A690, thing_sender_reset);
H3_GAME_FUNCTION(8241EAE0, voice_has_pieces_for_console);
H3_GAME_FUNCTION(8241EBE8, voice_get_size_for_console);
H3_GAME_FUNCTION(8258DEF0, memory_move);
H3_GAME_FUNCTION(8258E090, memory_copy);
H3_GAME_FUNCTION(8258E5C0, memory_fill);  // memset
H3_GAME_FUNCTION(82609A60, XNetUnregisterInAddr);

namespace
{
    using namespace h3::native::objects::call_helpers;
    namespace world_kinds = h3::native::simulation_world;
    namespace objects = h3::native::objects;
    namespace tls = h3::native::game::tls;  // the list of each thread: where the parts of the game's state are
    namespace ppc = h3::native::cseries::ppc;
    using h3::native::game::Now;
    using h3::native::Call;
    using h3::native::GuestFrame;
    using objects::Load32;
    using objects::Load8;
    using objects::ShiftBit;
    using objects::Single;
    using objects::TlsSlot;

    // Where the addresses of some of the game's tables are in the thread's list

    // Places in the game's memory
    constexpr uint32_t kFifteen = 0x82022BBC;  // 15
    constexpr uint32_t kThirty = 0x8202AF7C;  // 30
    constexpr uint32_t kUnknownText = 0x8203B9FC;  // the text "UNKNOWN"
    constexpr uint32_t kNoIdText = 0x82046B68;  // a session number of zeros, as text
    constexpr uint32_t kSystemSessionBits = 0x827ADCD8;  // bits for each session of the console's own code (1,592 bytes apart)
    constexpr uint32_t kSystemSessionIds = 0x827AE0B0;  // the number of each such session
    constexpr uint32_t kNetworkGameIsReady = 0x827FC4F8;  // 1 when network games can be played
    constexpr uint32_t kFirstStateWasSent = 0x8280856D;  // 1 if the first state of the match was sent already
    constexpr uint32_t kRateSteps = 0x82808970;  // the steps for how much a console can send
    constexpr uint32_t kFirstRoundTrip = 0x82809A60;  // how long the way to another console takes at first
    constexpr uint32_t kVoiceSessionIsSet = 0x82809E88;  // not 0 when voices belong to a session
    constexpr uint32_t kVoiceConsoles = 0x82809E9C;  // which console each connection belongs to
    constexpr uint32_t kVoicesAreReady = 0x8280A231;  // 1 when voices can be used
    constexpr uint32_t kNetworkSpeedSettings = 0x8280A2C8;  // where the settings for measuring the speed of the network are
    constexpr uint32_t kNetworkSpeedHistory = 0x8280A2CC;  // the last measurements {how many, +4 eight speeds, .., +104 how many games were faster}
    constexpr uint32_t kNetworkSpeedIsMeasured = 0x8280A2D8;  // (byte) 1 if the speed comes from measurements, and not only from how games went
    constexpr uint32_t kNetworkSpeedNow = 0x8280A2DC;  // how fast this console can send, as far as is known; -1 not known
    constexpr uint32_t kSendsPlayerInput = 0x828C4046;  // 1 while this console sends what its players do
    constexpr uint32_t kClockIsHeld = 0x828C447C;  // 1 if the clock of the program is held at one time
    constexpr uint32_t kHeldTime = 0x828C4480;  // that time, in milliseconds
    constexpr uint32_t kGameMemory = 0x828E3D98;  // where the state of the game lies in memory: all that a saved game has
    constexpr uint32_t kPackedState = 0x828E3DB8;  // (byte) 1 if there is memory for a packed state of the game, for a console that joins
    constexpr uint32_t kPackedStateData = 0x828E3DC4;  // in it: where the packed state is
    constexpr uint32_t kPackedStateSize = 0x828E3DCC;  // in it: how large it is
    constexpr uint32_t kPackedStateStep = 0x828E3DD0;  // in it: how far it is: 1 a part has come, 3 it can be used
    constexpr uint32_t kPackedStateIsNew = 0x82948FCC;  // 1 if the packed state has come from another console
    constexpr uint32_t kSessionsAreReady = 0x82F11308;  // 1 when the sessions can be used
    constexpr uint32_t kConnectionWatcher = 0x82F1136C;  // who hears of new and lost connections
    constexpr uint32_t kVoiceQueues = 0x8308EEE8;

    // The view of the host, on a console that follows one, or 0
    uint32_t FindViewOfHost(PPCContext& ctx, uint8_t* base, const GuestFrame& frame, uint32_t world)
    {
        constexpr uint32_t kViewsOfHost = 1 << 1 | 1 << 3;  // the kinds 1 and 3 of a view
        const uint32_t found = frame.Address(0), cursor = frame.Address(8);
        Store32(found, 0);
        Store32(cursor, kViewsOfHost);
        Store32(cursor + 4, 0);
        Call(ctx, base, masked_entry_next, world, cursor, found);
        return Load32(found);
    }
}

// At the start of a match: notes which consoles take part, and which of them is this one. Without a session (a film, or alone) that is
// taken from the description of the match.
//   In:  r3 watcher: the state: +4 the match, +8 the connections, +12 the session, +28 the consoles, +36 their hardware numbers
//   Out: r3 = a leftover
// (name unconfirmed)
H3_REPLACE_INT(823D4C08, match_watcher_begin, {
    constexpr uint32_t kCampaign = 1, kMultiplayer = 2;                            // what is played
    constexpr uint32_t kConsoles = 16, kMachineSize = 6, kMachinesSize = 96;       // the hardware number of a console has 6 bytes
    constexpr uint32_t kSession = 12, kPeers = 28, kOwnPeer = 32, kMachines = 36, kHasSession = 132;  // in the watcher
    constexpr uint32_t kIsInUse = 424440, kPeerSize = 280;                         // in a session, and in its list of consoles
    // What is known about the match without a session {.., which consoles, their hardware numbers, .., 1 if the next is known, the own one}
    constexpr uint32_t kOldPeers = 58672, kOldMachines = 0xE534, kOldHasOwn = 58772, kOldOwn = 0xE595;
    const uint32_t watcher = ctx.r3.u32, machines = watcher + kMachines;
    GuestFrame frame(ctx, base, 160);
    const auto Session = [&] { return Load32(watcher + kSession); };
    const auto IsUsable = [&](uint32_t session) { return Load32(session + kIsInUse) != 0 && Load32(session + 40) != kNone; };
    const auto CopyMachine = [&](uint32_t to, uint32_t from) {
        for (uint32_t i = 0; i < kMachineSize; ++i)
            Store8(to + i, Load8(from + i));
    };
    // The match gets the number of this console, and its place among them {.., +12 (byte) 1 when that is known, +13 the number, +20}
    const auto TellMatch = [&] {
        const uint32_t match = Load32(watcher + 4), own = Load32(watcher + kOwnPeer);
        CopyMachine(match + 13, machines + own * kMachineSize);
        Store8(match + 12, 1);
        Store32(match + 20, own);
    };

    // Which session is it? The one of the match, or else the lobby
    if (const uint32_t mode = Load32(TlsSlot(ctx, kGame) + 16); mode == kCampaign || mode == kMultiplayer)
    {
        const uint32_t sessionAt = frame.Address(0);
        Store32(sessionAt, 0);
        if (Load8(kNetworkGameIsReady) != 0
            && (True(Call(ctx, base, network_game_get_session, sessionAt)) || True(Call(ctx, base, party_session_find, sessionAt)))
            && IsUsable(Load32(sessionAt)))
            Store32(watcher + kSession, Load32(sessionAt));
    }

    if (Session() == 0)
    {
        // There is none: take the consoles from the description of the match
        Store32(watcher + kPeers, Load32(TlsSlot(ctx, kGame) + kOldPeers));
        Call(ctx, base, memory_copy, machines, TlsSlot(ctx, kGame) + kOldMachines, kMachinesSize);
        Store8(watcher + kHasSession, 0);
        Store32(watcher + kOwnPeer, kNone);
        // Which one is this console?
        if (Load8(TlsSlot(ctx, kGame) + kOldHasOwn) != 0)
        {
            const uint32_t peers = Load32(watcher + kPeers), ownMachine = TlsSlot(ctx, kGame) + kOldOwn;
            for (uint32_t i = 0; i < kConsoles; ++i)
                if ((ShiftBit(i) & peers) != 0 && CompareBytes(machines + i * kMachineSize, ownMachine, kMachineSize) == 0)
                    Store32(watcher + kOwnPeer, i);
        }
        if (Load32(watcher + kOwnPeer) != kNone)
            TellMatch();
        return 0;
    }

    // Tell the one who watches the connections which session it is about {.., +44 this watcher, +48 the session's number}
    const uint32_t members = IsUsable(Session()) ? Session() + 32 : 0;
    const uint32_t connections = Load8(kSessionsAreReady) != 0 ? Load32(kConnectionWatcher) : 0;
    Store32(watcher + 8, connections);
    Store32(connections + 44, watcher);
    Store32(connections + 48, kNone);
    Store32(Load32(watcher + 8) + 48, Load32(Session() + 426736));

    // The hardware numbers of all consoles that are in the session; 0 for the others
    const uint32_t peers = Load32(members + 36), found = frame.Address(16);
    for (uint32_t at = 0; at < kMachinesSize; at += 4)
        Store32(found + at, 0);
    for (uint32_t i = 0; i < kConsoles; ++i)
        if ((ShiftBit(i) & Load32(members + 36)) != 0)
            CopyMachine(found + i * kMachineSize, members + 50 + i * kPeerSize);
    Store32(watcher + 16, Load32(Session() + 19096));
    Store32(watcher + 20, Load32(members + 8));
    Store32(watcher + kPeers, peers);
    Store32(watcher + kOwnPeer, Load32(members + 19060));
    Call(ctx, base, memory_copy, machines, found, kMachinesSize);
    TellMatch();
    Store8(watcher + kHasSession, 1);
    Store8(watcher + 5108, 1);
    return 0;
})

// At the start of a match: notes which players belong to which console.
//   In:  r3 watcher: the state
//   Out: r3 = a leftover
H3_REPLACE_INT(823D53B0, match_watcher_note_players, {
    const uint32_t watcher = ctx.r3.u32;
    constexpr uint32_t kPlayersAt = 136, kConsoleBits = 5008, kAddresses = 5012, kAddressBytes = 96, kIsKnown = 5108;  // in the watcher
    constexpr uint32_t kPlayersOfWorld = 148, kPlayerSize = 160, kPlayerCount = 16, kMark = 33;                        // in the world
    GuestFrame frame(ctx, base, 32);
    // The list of the players and their consoles; it begins with those who are there now
    Call(ctx, base, machine_players_construct, watcher + kPlayersAt);
    Call(ctx, base, player_change_collect, watcher + kPlayersAt);
    // Which consoles the match has at this moment, and their addresses (16 with 6 bytes each)
    Store32(watcher + kConsoleBits, Load32(TlsSlot(ctx, tls::kPlayersGlobals) + 8));
    const uint32_t answer = Call(ctx, base, memory_copy, watcher + kAddresses, TlsSlot(ctx, tls::kPlayersGlobals) + 12, kAddressBytes);
    Store32(watcher + 24, kNone);
    Store8(watcher + kIsKnown, 1);
    // Beside a host, the host does the rest
    const uint32_t world = Load32(watcher + 4), kind = Load32(world + 8);
    if (h3::native::simulation_world::IsClient(kind))
        return answer;
    // Whoever is in the world loses a mark
    for (uint32_t i = 0; i < kPlayerCount; ++i)
        if (const uint32_t player = world + kPlayersOfWorld + i * kPlayerSize; Load32(player) != kNone)
            Store8(player + kMark, 0);
    return answer;
})

// The host notes that a player has left the match, and tells it to the session.
//   In:  r3 watcher: the state
//        r4 the player
//   Out: r3 = a leftover
H3_REPLACE_INT(823D5498, match_watcher_player_has_left, {
    enum { kSynchronousHost = 3, kSynchronousClient = 4, kFilmClient = 6, kDistributedClient = 8 };
    constexpr uint32_t kCampaign = 1, kMostPlayers = 16, kRecordSize = 160, kFirstOpenState = 4, kFirstClosedState = 10, kPlayerLeft = 3;
    const uint32_t watcher = ctx.r3.u32, player = ctx.r4.u32;
    GuestFrame frame(ctx, base, 48);
    // Only the host does it, and only for a player that is known {.., +148 its number, .., +180 (byte) has left, +181 (byte) comes in}
    const uint32_t world = Load32(watcher + 4), kind = Load32(world + 8), index = player & 0xFFFF;
    if (h3::native::simulation_world::IsClient(kind))
        return watcher;
    if (index >= kMostPlayers || Load32(world + 148 + index * kRecordSize) == kNone)
        return watcher;

    // In the campaign the session has to know from which console the player was
    const uint32_t session = Load32(watcher + 12), sessionState = session != 0 ? Load32(session + 424440) : 0;
    if (Load32(world + 8) == h3::native::simulation_world::kSynchronousHost && Load32(TlsSlot(ctx, kGame) + 16) == kCampaign
        && sessionState >= kFirstOpenState
        && sessionState < kFirstClosedState)
    {
        const uint32_t members = session + 32;
        const uint32_t member = Call(ctx, base, session_find_player, members, watcher + 144 + player * 304);
        const uint32_t console = member != kNone ? Load32(members + 4540 + member * 312) : kNone;
        const uint32_t connection = console != kNone ? Load32(members + 19072 + console * 12) : kNone;
        Call(ctx, base, session_set_peer_value, kPlayerLeft, connection);
    }
    const uint32_t record = Load32(watcher + 4) + player * kRecordSize;
    Store8(record + 181, 0);
    Store8(record + 180, 1);
    return ctx.r3.u32;  // whatever the last function left
})

// Says whether the game must still wait, because there is news from the network that wasn't handled yet.
//   In:  r3 watcher: the state
//   Out: r3 = 1 or 0
// (name unconfirmed)
H3_REPLACE_INT(823D5618, match_watcher_must_wait, {
    const uint32_t watcher = ctx.r3.u32;
    GuestFrame frame(ctx, base, 32);
    constexpr uint32_t kIsOver = 1, kInMatch = 3;
    const uint32_t world = Load32(watcher + 4);
    if (world == 0 || Load32(world + 24) == kIsOver)
        return 0;
    // Not in a film (2, 5 and 6), and not when this console follows a host in the campaign (4)
    if (const uint32_t role = Load32(world + 8); h3::native::simulation_world::RepeatsSteps(role))
        return 0;
    if (!True(Call(ctx, base, match_views_are_ready, world)))
        return 0;
    // The list of the consoles has changed
    bool mustWait = Load8(watcher + 132) != 0;
    // During a match: has the session's list a newer version than the one that was handled?
    if (const uint32_t session = Load32(watcher + 12); session != 0)
    {
        const uint32_t state = Load32(session + 424440);
        if (state >= 4 && state < 10 && (Load32(session + 20272) & 1) != 0 && Load32(session + 20280) == kInMatch)
            mustWait |= Load32(watcher + 24) != Load32(session + 19096);
    }
    // Two queues with things and events {it is used, .., +12 how many}: does one of them have something?
    const auto HasNews = [&](uint32_t queue) { return Load8(queue) != 0 && Load32(queue + 12) != 0; };
    const uint32_t worldNow = Load32(watcher + 4);
    return mustWait || HasNews(worldNow + 5044) || HasNews(worldNow + 5072) ? 1 : 0;
})

// Gives which consoles and players take part, if that has changed since the last time.
//   In:  r3 watcher: the state
//        r4 always: 1 to give it also if nothing has changed
//        r5 consolesAt: gets the consoles, one bit each
//        r6 machines: gets their hardware numbers (96 bytes)
//        r7 playersAt: gets the players, one bit each
//        r8 lateAt: gets the players who came late
//        r9 names: gets the number of each player's account
//   Out: r3 = 1 or 0
H3_REPLACE_INT(823D5778, match_watcher_get_consoles, {
    constexpr uint32_t kPlayerCount = 16, kNameSize = 8, kPlayerSize = 304;
    constexpr uint32_t kConsoles = 28, kMachines = 36, kPlayersNow = 136, kNames = 144, kHasChanged = 5108;  // in the watcher
    const uint32_t watcher = ctx.r3.u32, always = ctx.r4.u32, consolesAt = ctx.r5.u32, machines = ctx.r6.u32, playersAt = ctx.r7.u32;
    const uint32_t lateAt = ctx.r8.u32, names = ctx.r9.u32;
    GuestFrame frame(ctx, base, 48);
    if (!True(always) && Load8(watcher + kHasChanged) == 0)
        return 0;
    Store32(consolesAt, Load32(watcher + kConsoles));
    Call(ctx, base, memory_copy, machines, watcher + kMachines, 96u);
    Store32(playersAt, Load32(watcher + kPlayersNow));
    Store32(lateAt, Call(ctx, base, machine_players_get_late_ones, watcher + kPlayersNow));
    // The number of each player's account; 0 for those who don't take part
    Call(ctx, base, memory_fill, names, 0u, kPlayerCount * kNameSize);
    for (uint32_t i = 0; i < kPlayerCount; ++i)
        if ((ShiftBit(i) & Load32(watcher + kPlayersNow)) != 0)
            for (uint32_t k = 0; k < kNameSize; ++k)
                Store8(names + i * kNameSize + k, Load8(watcher + kNames + i * kPlayerSize + k));
    Store8(watcher + kHasChanged, 0);
    return 1;
})

// Looks for a console of the match by its hardware number (six bytes).
//   In:  r3 watcher: the state
//        r4 machine: the number
//   Out: r3 = which console, or kNone
H3_REPLACE_INT(823D5920, match_watcher_find_console, {
    const uint32_t watcher = ctx.r3.u32, machine = ctx.r4.u32;
    constexpr uint32_t kConsoles = 16, kMachineSize = 6;
    // +28 has one bit for each console, +36 their numbers
    const uint32_t consoles = Load32(watcher + 28);
    uint32_t found = kNone;
    // The original goes on to the end, so the last one counts
    for (uint32_t console = 0; console < kConsoles; ++console)
        if ((ShiftBit(console) & consoles) != 0 && CompareBytes(watcher + 36 + console * kMachineSize, machine, kMachineSize) == 0)
            found = console;
    return found;
})

// Takes some consoles out of the match and out of the session.
//   In:  r3 watcher: the state
//        r4 consoles: which ones (one bit each)
//        r5 reason: why
//   Out: r3 = a leftover
H3_REPLACE_INT(823D59A8, match_watcher_drop_consoles, {
    const uint32_t watcher = ctx.r3.u32, consoles = ctx.r4.u32, reason = ctx.r5.u32;
    GuestFrame frame(ctx, base, 64);
    constexpr uint32_t kMost = 16, kMachineBytes = 6;
    uint32_t last = watcher;
    for (uint32_t i = 0; i < kMost; ++i)
    {
        // Is this console in the match, and shall it go?
        if ((Load32(watcher + 28) & consoles & ShiftBit(i)) == 0)
            continue;
        // The session has its own order of the consoles
        last = Call(ctx, base, session_find_console_by_machine, Load32(watcher + 12) + 32, watcher + 36 + i * kMachineBytes);
        if (last != kNone)
            last = Call(ctx, base, session_host_drops_console, Load32(watcher + 12), last, reason);
    }
    return last;
})

// Says whether there is an open connection to a console of the match.
//   In:  r3 watcher: the state
//        r4 machine: the hardware number of the console
//   Out: r3 = 1 or 0
H3_REPLACE_INT(823D5AA8, match_watcher_console_is_connected, {
    // A connection {state, .., +9 (byte) bits: 8: the console is known, .., +26 its hardware number}
    constexpr uint32_t kFirst = 2728, kConnectionSize = 4328, kIsKnown = 8, kIsOpen = 7, kMachineSize = 6;
    constexpr int32_t kMostConnections = 32;
    const uint32_t watcher = ctx.r3.u32, machine = ctx.r4.u32;
    GuestFrame frame(ctx, base, 32);
    const uint32_t connections = Load32(watcher + 8);
    if (connections == 0 || Call(ctx, base, match_watcher_find_console, watcher, machine) == kNone)
        return 0;
    for (int32_t i = 0; i < kMostConnections; ++i)
    {
        const uint32_t connection = connections + kFirst + uint32_t(i) * kConnectionSize;
        if (Load32(connection) != 0 && (Load8(connection + 9) & kIsKnown) != 0
            && CompareBytes(machine, connection + 26, kMachineSize) == 0)
            return Load32(connection) == kIsOpen ? 1 : 0;
    }
    return 0;
})

// Looks for the place of a player who comes into the match: the place of before if the player was there already, else a free one, else
// the one of the player who left first.
//   In:  r3 players: the players of the match {one bit for each place in use, .., +8 304 bytes for each: the account's number, +8 (byte) 1 if the
//        player has left, .., +12 when}
//        r4 wanted: the place that the player would like to have
//        r5 name: the number of the player's account
//        r6 placeAt: gets the place, or kNone if the wanted one is good
//        r7 mustLeaveAt: gets 1 if the one who has the wanted place must leave first
// (name unconfirmed)
H3_REPLACE_INT(823D5BA8, match_players_find_place, {
    const uint32_t players = ctx.r3.u32, wanted = ctx.r4.u32, name = ctx.r5.u32, placeAt = ctx.r6.u32, mustLeaveAt = ctx.r7.u32;
    constexpr uint32_t kPlaces = 16, kPlaceBytes = 304;
    // Which places are taken, one bit for each
    const uint32_t used = Load32(players);
    const auto Place = [&](uint32_t which) { return players + 8 + which * kPlaceBytes; };
    const auto IsUsed = [&](uint32_t which) { return (ShiftBit(which) & used) != 0; };
    const auto HasLeft = [&](uint32_t which) { return Load8(Place(which) + 8) != 0; };
    Store32(placeAt, kNone);
    Store8(mustLeaveAt, IsUsed(wanted) ? 1 : 0);
    // Was the player here before?
    uint32_t before = kNone;
    for (uint32_t i = 0; i < kPlaces; ++i)
        if (IsUsed(i) && HasLeft(i) && CompareBytes(Place(i), name, 8) == 0)
            before = i;
    // It was: this place again, whatever the player wants
    if (before == wanted)
    {
        Store8(mustLeaveAt, 0);
        return ctx.r3.u32;
    }
    if (before != kNone)
    {
        Store32(placeAt, before);
        Store8(mustLeaveAt, 0);
        return ctx.r3.u32;
    }
    if (!IsUsed(wanted) || !HasLeft(wanted))
        return ctx.r3.u32;
    // The one who had the wanted place has left as well. Better is any free place, else the place of the one who left first
    int32_t earliest = 0x7FFFFFFF;
    for (uint32_t i = 0; i < kPlaces; ++i)
    {
        if (!IsUsed(i))
        {
            Store32(placeAt, i);
            Store8(mustLeaveAt, 0);
            break;
        }
        if (HasLeft(i) && int32_t(Load32(Place(i) + 12)) < earliest)
        {
            Store32(placeAt, i);
            earliest = int32_t(Load32(Place(i) + 12));
        }
    }
    return ctx.r3.u32;
})

// Gives how a connection is used by the match: 1 not at all, 2 it is used, 3 the state of the game is sent over it.
//   In:  r3 watcher: the state
//        r4 connection: the number of the connection
//   Out: r3 = 1, 2 or 3
H3_REPLACE_INT(823D62F0, connection_get_match_state, {
    const uint32_t watcher = ctx.r3.u32, connection = ctx.r4.u32;
    GuestFrame frame(ctx, base, 48);
    enum : uint32_t { kNotUsed = 1, kUsed = 2, kStateIsSent = 3 };
    const uint32_t world = Load32(watcher + 4);
    if (world == 0)
        return kNotUsed;
    // Go through the views of all kinds: a view is what this console knows about another one in the match
    const uint32_t found = frame.Address(0), walk = frame.Address(8);  // {which kinds, +4 which one is next}
    Store32(walk, kNone);
    Store32(walk + 4, 0);
    while (True(Call(ctx, base, masked_entry_next, world, walk, found)))
    {
        // Which of them uses this connection?
        const uint32_t view = Load32(found);
        if (Load32(view + 40) != connection)
            continue;
        // Views of a multiplayer match (3 and 4) don't send a packed state. +156 is how much of the state was sent, -1 = nothing is to be sent
        if (const uint32_t kind = Load32(view + 4); view == 0 || kind == 3 || kind == 4)
            return kNotUsed;
        return Load32(view + 156) != kNone ? kStateIsSent : kUsed;
    }
    return kNotUsed;
})

// On a console that isn't the host: tests whether the match still belongs to the right host, and opens a new way to the host if there is
// none.
//   In:  r3 watcher: {.., +4 the match as this console sees it, +8 the connections, +12 the session}
//        r4 hostNumber: the number of the match that the host has given
//   Out: r3 = 1, or 0 if the match is over
H3_REPLACE_INT(823D6548, match_watcher_follow_host, {
    const uint32_t watcher = ctx.r3.u32, hostNumber = ctx.r4.u32;
    constexpr uint32_t kIsOver = 1, kNoLongerHost = 12;  // a state of the match; the game's reason "no-longer-authority"
    GuestFrame frame(ctx, base, 64);
    const auto World = [&] { return Load32(watcher + 4); };
    // No host, or the exchange with it has ended (+44 is why)? Or is it the host of another match?
    const uint32_t host = FindViewOfHost(ctx, base, frame, World());
    if (host == 0 || Load32(host + 44) != 0)
        Call(ctx, base, session_stop, World());
    else if (Load32(host + 32) != hostNumber)
        Call(ctx, base, simulation_view_give_up, host, uint32_t(kNoLongerHost));
    if (Load32(World() + 24) == kIsOver)
        return 0;
    if (FindViewOfHost(ctx, base, frame, World()) != 0)
        return 1;
    // Nobody to follow now: begin anew with the host, if the session knows who that is
    // {.., +16 the host, .., +36 a bit for each place that is taken, +40 the consoles (their address first), .., +19072 the connection of each}
    constexpr uint32_t kConsoleBytes = 280, kConnectionBytes = 12;
    const uint32_t members = Load32(watcher + 12) + 32, place = Load32(members + 16);
    const bool isThere = place != kNone && (Load32(members + 36 + uint32_t(int32_t(place) >> 5) * 4) & ShiftBit(place & 31)) != 0;
    const uint32_t connection = isThere ? Load32(members + 19072 + place * kConnectionBytes) : kNone;
    Call(ctx, base, match_watcher_add_console, watcher, hostNumber, members + 40 + place * kConsoleBytes, connection);
    return 1;
})

// Begins to exchange the match with another console, if there is an open connection to it.
//   In:  r3 watcher: {.., +4 the match as this console sees it, +8 the connections, +12 the session}
//        r4 number: a number that belongs to the console
//        r5 address: its secured address
//        r6 connection: the number of the connection
//   Out: r3 = 1 if it was done
H3_REPLACE_INT(823D6678, match_watcher_add_console, {
    const uint32_t watcher = ctx.r3.u32, number = ctx.r4.u32, address = ctx.r5.u32, connection = ctx.r6.u32;
    constexpr uint32_t kConnectionBytes = 4328, kWorks = 7, kIsOpen = 5;
    GuestFrame frame(ctx, base, 80);
    const auto World = [&] { return Load32(watcher + 4); };
    // The match must take new consoles (+54), and there must be a connection that works, with an open channel
    if (Load8(World() + 54) == 0 || connection == kNone || Call(ctx, base, session_find_peer_of, Load32(watcher + 12) + 32, connection) == kNone)
        return 0;
    const uint32_t line = Load32(watcher + 8) + connection * kConnectionBytes;
    if (Load32(line + 2728) != kWorks || Load32(line + 2628) != kIsOpen)
        return 0;
    // How this console sees the other one. When all of them calculate the same steps: as the host, or as one that follows. When the host
    // decides everything: as the host, or as one that is told
    enum ViewKind : uint32_t { kHostOfSteps = 1, kFollower = 2, kHostOfThings = 3, kIsTold = 4 };
    const uint32_t role = Load32(World() + 8);
    uint32_t kind = role == world_kinds::kDistributedHost ? kIsTold : kHostOfThings;
    if (world_kinds::IsSynchronous(role))
        kind = world_kinds::IsClient(role) ? kHostOfSteps : kFollower;
    // The hardware number of the console is in its address, from +10 on
    const uint32_t hardware = frame.Address(0);
    CopyBytes(hardware, address + 10, 6);
    Call(ctx, base, simulation_view_new, kind, hardware, number);
    // Was there room for a new one? Then begin. (A console that follows a host has only this one view)
    const uint32_t view = world_kinds::IsClient(Load32(World() + 8)) ? FindViewOfHost(ctx, base, frame, World()) : Call(ctx, base,
        simulation_find_console, World(), hardware);
    if (view == 0)
        return 0;
    Call(ctx, base, simulation_view_begin, view, Load32(watcher + 8), connection, address);
    return 1;
})

// Compares the lists of the messages in two steps of a match.
//   In:  r3 first: the first list: +12 how many, +16 how many bytes, +20 the first message
//        r4 second: the second list
//   Out: r3 = 1 or 0
H3_REPLACE_INT(823D6A00, update_messages_are_equal, {
    // A list {(byte) is it in use, .., +12 how many messages, +16 how many bytes, +20 the first one},
    // a message {its kind, the next one, how many bytes, the bytes}
    const uint32_t first = ctx.r3.u32, second = ctx.r4.u32;
    const bool isUsed1 = Load8(first) != 0, isUsed2 = Load8(second) != 0;
    const uint32_t count1 = Load32(first + 12), count2 = isUsed2 ? Load32(second + 12) : 0;
    if (count1 != count2 || Load32(first + 16) != (isUsed2 ? Load32(second + 16) : 0))
        return 0;
    uint32_t message1 = isUsed1 && int32_t(count1) > 0 ? Load32(first + 20) : 0;
    uint32_t message2 = isUsed2 && int32_t(count2) > 0 ? Load32(second + 20) : 0;
    while (message1 != 0 && message2 != 0)
    {
        const uint32_t size = Load32(message1 + 8);
        if (Load32(message1) != Load32(message2) || size != Load32(message2 + 8)
            || CompareBytes(Load32(message1 + 12), Load32(message2 + 12), size) != 0)
            return 0;
        message1 = Load32(message1 + 4);
        message2 = Load32(message2 + 4);
    }
    return message1 == 0 && message2 == 0;  // both must end at the same time
})

// Ends the exchange of the match with another console: the connection is free again, and nothing more is sent.
//   In:  r3 view: what is known about the other console
//   Out: r3 = a leftover
H3_REPLACE_INT(823D7040, simulation_view_disconnect, {
    const uint32_t view = ctx.r3.u32;
    GuestFrame frame(ctx, base, 80);
    constexpr uint32_t kHostCalculates = 3, kClientOfHost = 4, kConnectionBytes = 4328, kUsesMatch = 8;
    uint32_t last = view;
    // The exchange has begun already: stop it
    if (Load32(view + 48) != 0)
        last = Call(ctx, base, simulation_view_set_state, view, 0u, kNone);
    const uint32_t kind = Load32(view + 4);
    const bool hasSharedThings = kind == kHostCalculates || kind == kClientOfHost;
    // If the packed state of the game was being sent, that ends now
    if (!hasSharedThings && Load32(view + 156) != kNone)
    {
        Store32(view + 156, kNone);
        Store32(view + 160, 0);
        Store32(view + 144, kNone);
        Store32(view + 148, kNone);
    }
    // The connection doesn't belong to a view any more
    Store32(Load32(view + 64) + 2556, 0);
    Store8(view + 72, 0);
    if (hasSharedThings)
    {
        const uint32_t lists = Load32(Load32(view + 16) + 4), sender = Load32(view + 12);
        // The counts of what was on its way are taken out of the sum (+40)
        Store32(sender + 40, Load32(sender + 40) - Load32(sender + 32) - Load32(sender + 28));
        Store32(sender + 20, 0);
        Store32(sender + 16, 0);
        Store32(sender + 44, 0);
        // The view's place in the two lists: who is told about things, and who gets events
        const uint32_t slot = Load32(view + 20), ofThings = lists + 4 + slot * 4, ofEvents = lists + 4180 + slot * 4;
        Call(ctx, base, thing_sender_reset, Load32(ofThings));
        Store32(ofThings, 0);
        Store32(lists + 64, Load32(lists + 64) & ~ShiftBit(slot));
        Call(ctx, base, event_sender_reset, Load32(ofEvents));
        Store32(lists + 4176, Load32(lists + 4176) & ~ShiftBit(slot));
        Store32(ofEvents, 0);
        Store8(sender + 16672, 0);
        Store32(sender + 16676, 0);
        last = Call(ctx, base, event_sender_reset, sender + 16624);
        Store8(sender + 16632, 0);
        Store8(sender + 56, 0);
        Store8(sender + 8, 0);
    }
    // The match doesn't use this connection any more
    const uint32_t connection = Load32(view + 36) + Load32(view + 40) * kConnectionBytes;
    Store8(connection + 2737, uint32_t(Load8(connection + 2737)) & ~kUsesMatch);
    Store32(view + 68, kNone);
    Store32(view + 64, 0);
    Store32(view + 40, kNone);
    Store32(view + 36, 0);
    return last;
})

// The sending of the state of the game has failed: stops it, and gives the other console up.
//   In:  r3 view: what is known about the other console
//   Out: r3 = what the called function leaves
H3_REPLACE_INT(823D72C0, simulation_view_fail, {
    const uint32_t view = ctx.r3.u32;
    GuestFrame frame(ctx, base, 16);
    const uint32_t viewKind = Load32(view + 4);
    const uint32_t isDistributed = viewKind == 3 || viewKind == 4 ? 1u : 0u;
    if (!True(isDistributed) && Load32(view + 156) != kNone)
        Call(ctx, base, simulation_view_end_sending_state, view);
    return Call(ctx, base, simulation_view_give_up, view, 3u);
})

// Sets how far this console is in joining a match with another one. The steps must follow each other, or the exchange ends.
//   In:  r3 view: what is known about the other console: +48 the state, +52 the number of the attempt
//        r4 state: the new state: 0 and 1 nothing was agreed on, 2 to 5 the steps up to the running match
//        r5 attempt: the number of the attempt, or kNone
//   Out: r3 = a leftover
H3_REPLACE_INT(823D7410, simulation_view_set_state, {
    const uint32_t view = ctx.r3.u32, state = ctx.r4.u32, attempt = ctx.r5.u32;
    GuestFrame frame(ctx, base, 16);
    constexpr uint32_t kAgreed = 2, kReady = 4, kRuns = 5, kModeError = 7;  // the last one is the game's own name for the reason
    const uint32_t stateNow = Load32(view + 48), attemptNow = Load32(view + 52);
    bool isAllowed;
    if (int32_t(state) < int32_t(kAgreed))
        isAllowed = attempt == kNone;  // without an agreement there is no attempt
    else if (state == kAgreed || (stateNow == kRuns && state == kReady))
        isAllowed = int32_t(attempt) >= 0;  // a new attempt can begin at any time, also from the running match
    else
        isAllowed = attempt == attemptNow && state == stateNow + 1;
    if (!isAllowed)
        return Call(ctx, base, simulation_view_give_up, view, uint32_t(kModeError));
    // Only something new is told to the other console
    if (stateNow == state && attemptNow == attempt)
        return view;
    Store32(view + 48, state);
    Store32(view + 52, attempt);
    Call(ctx, base, simulation_view_send_state, view);
    return Call(ctx, base, simulation_view_update_state, view);
})

// Tells another console how far this one is with joining. In state 2 also the check number of the level is sent.
//   In:  r3 view: what is known about the other console
//   Out: r3 = what the called function leaves
H3_REPLACE_INT(823D7510, simulation_view_send_state, {
    constexpr uint32_t kViewEstablishment = 36, kMessageSize = 76;  // which message, and how long it is
    constexpr uint32_t kCompareLevels = 2;
    const uint32_t view = ctx.r3.u32;
    GuestFrame frame(ctx, base, 128);
    // {state, +4 the attempt, +8 (byte) 1 if the rest is there, +12 how large the level's check number is, +16 the check number}
    const uint32_t message = frame.Address(16);
    SetToZero(message, kMessageSize);
    const uint32_t state = Load32(view + 48), attempt = Load32(view + 52);
    Store32(message, state);
    Store32(message + 4, attempt);
    if (state == kCompareLevels)
    {
        // Both consoles must have the same level. If this one doesn't know its number, it says so with the size 0
        const uint32_t sizeAt = frame.Address(0), numberAt = frame.Address(4);
        Store32(sizeAt, 0);
        Store32(numberAt, 0);
        const bool isKnown = True(Call(ctx, base, kept_memory_get_level_checksum, sizeAt, numberAt));
        const uint32_t size = isKnown ? Load32(sizeAt) : 0;
        Store32(message + 12, size);
        if (int32_t(size) > 0)
            Call(ctx, base, memory_copy, message + 16, Load32(numberAt), size);
        Store8(message + 8, 1);
    }
    return Call(ctx, base, simulation_view_send, view, kViewEstablishment, kMessageSize, message, 0u);
})

// Another console tells how far it is with joining: goes one step on, or ends the exchange if that doesn't fit.
//   In:  r3 view: what is known about the other console {.., +4 its kind, .., +16 the simulation, .., +44 why the exchange ended, or 0, +48
//          how far this console is, +52 the number of our attempt, +56 how far the other one is, +60 the number of its attempt, +64 the
//          connection, ..}
//        r4 state: how far the other one is: 0 and 1 nothing was agreed on, 2 to 5 the steps up to the running match
//        r5 attempt: the number of its attempt, or kNone
//        r6 levelSize, r7 levelNumbers: which level it has (the check number and its size), or kNone and nothing
//   Out: r3 = 1 if all is well
// (name unconfirmed)
H3_REPLACE_INT(823D75E0, simulation_view_receive_state, {
    // Why an exchange ends, with the game's own names
    enum Failure : uint32_t { kEnded = 6, kModeError = 7, kSignatureInvalid = 13 };
    // In views of the kinds 2 and 4 this console leads: it says which attempt counts, and the other one follows. In the others it follows
    constexpr uint32_t kLeads = 1 << 2 | 1 << 4;
    const uint32_t view = ctx.r3.u32, state = ctx.r4.u32, attempt = ctx.r5.u32, levelSize = ctx.r6.u32, levelNumbers = ctx.r7.u32;
    GuestFrame frame(ctx, base, 64);
    if (Load32(view + 16) == 0 || Load32(view + 64) == 0)
        return 0;
    const uint32_t stateBefore = Load32(view + 56), attemptBefore = Load32(view + 60);
    Store32(view + 56, state);
    Store32(view + 60, attempt);
    const auto GiveUp = [&](Failure why) { Call(ctx, base, simulation_view_give_up, view, uint32_t(why)); };

    // This console leads. Gives whether the other one has to be told where we are
    const auto Lead = [&] {
        const uint32_t ownState = Load32(view + 48), ownAttempt = Load32(view + 52);
        // Nothing is agreed on yet, but the other one seems to think so
        if (int32_t(ownState) < 2)
            return int32_t(state) >= 2 || attempt != kNone;
        if (ownState == 2)
        {
            // We have proposed an attempt, and it agrees
            if (state == 2 && attempt == ownAttempt)
                return false;
            // It had agreed already and now says something else
            if (stateBefore == 2 && attemptBefore == ownAttempt)
            {
                GiveUp(kModeError);
                return false;
            }
            if (int32_t(state) >= 1)
                return true;
            // It has begun anew. So do we. If the packed state of the game was being sent, that ends (not in matches, kinds 3 and 4)
            const uint32_t kind = Load32(view + 4);
            if (kind != 3 && kind != 4 && Load32(view + 156) != kNone)
            {
                Store32(view + 156, kNone);
                Store32(view + 160, 0);
                Store32(view + 144, kNone);
                Store32(view + 148, kNone);
            }
            Store32(view + 48, 1);
            Store32(view + 52, kNone);
            Call(ctx, base, simulation_view_send_state, view);
            Call(ctx, base, simulation_view_update_state, view);
            return false;
        }
        // We are farther. It has to come after us step by step, and never farther than we are; from 5 it may also go back to 4
        const bool comesAfter = int32_t(state) > 2 && int32_t(state) <= int32_t(ownState) && state == stateBefore + 1;
        if (state == 0)
            GiveUp(kEnded);
        else if (attempt != ownAttempt || !(comesAfter || (state == 4 && stateBefore == 5)))
            GiveUp(kModeError);
        return false;
    };

    // This console follows. Gives whether the other one has to be told where we are
    const auto Follow = [&] {
        const uint32_t ownAttempt = Load32(view + 52);
        // It proposes an attempt, or goes a step on with the one that we have agreed on
        if ((state == 2 && ownAttempt == kNone) || (int32_t(state) >= 2 && ownAttempt == attempt))
        {
            Call(ctx, base, simulation_view_set_state, view, state, attempt);
            return false;
        }
        // It speaks of another attempt, though ours has begun
        if (int32_t(Load32(view + 48)) >= 2)
        {
            GiveUp(kEnded);
            return false;
        }
        return stateBefore == 0 && int32_t(state) > 0;
    };

    bool hasToAnswer = false;
    if (Load32(view + 44) == 0)
        hasToAnswer = (ShiftBit(Load32(view + 4)) & kLeads) != 0 ? Lead() : Follow();
    if (Load32(view + 44) == 0)
    {
        // Is its level the same as ours? With state 2 it has to say which it is
        if (levelSize != kNone)
        {
            if (!True(Call(ctx, base, simulation_view_test_level, view, levelSize, levelNumbers)))
                GiveUp(kSignatureInvalid);
        }
        else if (state == 2)
            GiveUp(kModeError);
    }
    if (hasToAnswer)
        Call(ctx, base, simulation_view_send_state, view);
    Call(ctx, base, simulation_view_update_state, view);
    return 1;
})

// Tests whether another console has the same level: the check numbers must be equal.
//   In:  r4 size: the size of the other check number; it must be 60
//        r5 checksum: the other check number
//   Out: r3 = 1 or 0
H3_REPLACE_INT(823D7868, simulation_view_test_level, {
    constexpr uint32_t kChecksumSize = 60, kCampaign = 1;
    const uint32_t size = ctx.r4.u32, checksum = ctx.r5.u32;
    GuestFrame frame(ctx, base, 48);
    const uint32_t ownSizeAt = frame.Address(4), ownNumberAt = frame.Address(0);
    Store32(ownSizeAt, 0);
    Store32(ownNumberAt, 0);
    if (!True(Call(ctx, base, kept_memory_get_level_checksum, ownSizeAt, ownNumberAt)))
        return 0;
    // In a running campaign level the test isn't so strict. {(byte) the game has begun, +1 (byte) a level is there, .., +16 which kind of game}
    const uint32_t game = TlsSlot(ctx, kGame);
    const bool isInLevel = game != 0 && (Load8(game) != 0 || Load8(game + 1) != 0);
    const uint32_t isStrict = isInLevel && Load32(game + 16) == kCampaign ? 0 : 1;
    // A number of another size comes from another version of the game
    if (size != kChecksumSize)
        return 0;
    return True(Call(ctx, base, level_checksum_is_same, checksum, Load32(ownSizeAt), Load32(ownNumberAt), isStrict)) ? 1 : 0;
})

// Says whether another console has got the whole state of the game.
//   In:  r3 view: what is known about the other console
//   Out: r3 = 1 or 0
H3_REPLACE_INT(823D7938, simulation_view_has_all_things, {
    const uint32_t view = ctx.r3.u32;
    GuestFrame frame(ctx, base, 16);
    const uint32_t viewKind = Load32(view + 4);
    // In a multiplayer match (3 and 4) the shared things are sent one by one
    if (viewKind == 3 || viewKind == 4)
    {
        const uint32_t waitsForThings = Call(ctx, base, simulation_view_waits_for_things, view);
        if (True(waitsForThings))
            return 0;
        return 1;
    }
    // Else the whole state is sent in pieces; -1 = nothing is left to send
    if (Load32(view + 156) == kNone)
        return 1;
    return 0;
})

// Gets a piece of the packed state of the game from the host: first the beginning, then the pieces, then the check number at the end.
//   In:  r3 view: what is known about the host: +156 how much has come
//        r4 head: the head of the message: +0 the kind, +4 and +8 the numbers for it
//        r5 the bytes
//   Out: r3 = 1 if all is well
H3_REPLACE_INT(823D7B48, simulation_view_receive_state_piece, {
    const uint32_t view = ctx.r3.u32, head = ctx.r4.u32, bytes = ctx.r5.u32;
    GuestFrame frame(ctx, base, 48);
    constexpr uint32_t kStateBytes = 0x400000, kWaitsForHost = 3;
    enum : uint32_t { kBegins = 0, kPiece = 1, kEnds = 2 };
    if (Load8(kPackedState) == 0)
        return 0;
    switch (Load8(head))
    {
    case kBegins:
    {
        if (Load32(Load32(view + 16) + 24) != kWaitsForHost || Load32(view + 156) != kNone)
            return 0;
        Store32(view + 156, 0);
        Store32(view + 148, Now(ctx, base));
        // The match goes on from this step
        const uint32_t world = Load32(view + 16);
        Store32(view + 152, kNone);
        Call(ctx, base, simulation_set_next_step, world, Load32(head + 4), 1u);
        const uint32_t worldNow = Load32(view + 16), kind = Load32(worldNow + 8);
        Store32(view + 160, 2);
        // Catch up with the others
        if (!h3::native::simulation_world::IsFilm(kind))
            Call(ctx, base, simulation_catch_up, worldNow, 1u);
        return 1;
    }
    case kPiece:
    {
        // Does it follow the last one?
        const uint32_t from = Load32(head + 4), size = Load32(head + 8), done = Load32(view + 156);
        if (done == kNone || done != from)
            return 0;
        if (from < kStateBytes)
        {
            const uint32_t fitting = int32_t(from + size) >= int32_t(kStateBytes) ? kStateBytes - from : size;
            Call(ctx, base, memory_copy, Load32(kPackedStateData) + from, bytes, fitting);
        }
        Store32(kPackedStateStep, 1);
        Store32(view + 156, Load32(head + 8) + Load32(head + 4));
        return 1;
    }
    case kEnds:
    {
        // That was the last one. Is all of it right? If not, give up
        const auto IsRight = [&](uint32_t size)
        {
            Store32(kPackedStateSize, size);
            return Call(ctx, base, crc_checksum_buffer, kNone, Load32(kPackedStateData), size) == Load32(head + 4);
        };
        if (const uint32_t size = Load32(view + 156); size == kNone || !IsRight(size))
        {
            Call(ctx, base, simulation_view_give_up, view, 5u);
            return 0;
        }
        // Then it can be unpacked
        if (Load8(kPackedStateIsNew) == 0)
            Store8(kPackedStateIsNew, 1);
        Store8(Load32(view + 16) + 55, 1);
        Store32(view + 160, 5);
        return 1;
    }
    default:
        return 0;
    }
})

// Gets what up to four players of another console do.
//   In:  r3 view: what is known about the other console
//        r4 number: the number of the message
//        r5 step: the step of the match for which it is
//        r6 players: which of the four are in it (one bit each)
//        r7 actions: what they do (116 bytes each)
//        r8 extra: one more number
//   Out: r3 = 1 if it could be used
H3_REPLACE_INT(823D7D60, simulation_view_receive_player_actions, {
    enum { kMatchRuns = 4, kFromNetwork = 3 };
    constexpr uint32_t kActionsSize = 116, kMostUsers = 4;
    const uint32_t view = ctx.r3.u32, number = ctx.r4.u32, step = ctx.r5.u32, players = ctx.r6.u32;
    const uint32_t actions = ctx.r7.u32, extra = ctx.r8.u32;
    GuestFrame frame(ctx, base, 80);
    // In a film nobody plays. Also not something older than what is known already, or for a step that is still to come
    const uint32_t world = Load32(view + 16), kind = Load32(world + 8);
    if (h3::native::simulation_world::IsFilm(kind))
        return 0;
    if (int32_t(number) < int32_t(Load32(view + 132)) || int32_t(step) < int32_t(Load32(view + 136))
        || int32_t(step) >= int32_t(Load32(world + 40)))
        return 0;
    // Before the match runs and after it, the message is right, but nothing is done with it
    if (Load32(world + 24) != kMatchRuns)
        return 1;
    // The newest one so far. Each console can have up to four players
    Store32(view + 132, number);
    Store32(view + 136, step);
    for (uint32_t user = 0; user < kMostUsers; ++user)
    {
        if ((ShiftBit(user) & players) == 0)
            continue;
        // What is kept for this player {.., +8 who controls it, .., +36 when it was heard last, +40 what the player does, +156 extra}
        const uint32_t record = Call(ctx, base, player_record_find_by_console, world, view + 24, user);
        if (record == 0 || Load32(record + 8) != kFromNetwork)
            continue;
        Call(ctx, base, memory_copy, record + 40, actions + user * kActionsSize, kActionsSize);
        Store32(record + 156, extra);
        Store32(record + 36, Load32(TlsSlot(ctx, kGameTime) + 12));
    }
    return 1;
})

// Compares how far both consoles are: begins or stops to exchange the shared things, when both have come to that point.
//   In:  r3 view: what is known about the other console
//   Out: r3 = a leftover
// (name unconfirmed)
H3_REPLACE_INT(823D7F60, simulation_view_update_state, {
    const uint32_t view = ctx.r3.u32;
    GuestFrame frame(ctx, base, 80);
    constexpr uint32_t kHostKinds = 1 << 1 | 1 << 3, kClientKinds = 1 << 2 | 1 << 4;  // the kinds of views of a host and of a client
    constexpr uint32_t kActiveState = 2, kMatchState = 5, kWaitsForHost = 3, kMatchRuns = 4;
    // Both must speak of the same attempt, and must have come to that state
    const bool isSameTry = Load32(view + 16) != 0 && Load32(view + 64) != 0 && Load32(view + 52) == Load32(view + 60);
    const auto BothReached = [&](uint32_t state)
    {
        return isSameTry && int32_t(Load32(view + 48)) >= int32_t(state) && int32_t(Load32(view + 56)) >= int32_t(state);
    };
    const uint32_t isActive = BothReached(kActiveState) ? 1 : 0, isInMatch = BothReached(kMatchState) ? 1 : 0;
    const uint32_t wasActive = Load32(view + 64) != 0 ? uint32_t(Load8(view + 121)) : 0;
    uint32_t last = view;
    // Is it the view of the host?
    const auto IsHostsView = [&](uint32_t world)
    {
        const uint32_t found = frame.Address(0), place = frame.Address(8);
        Store32(found, 0);
        Store32(place, kHostKinds);
        Store32(place + 4, 0);
        last = Call(ctx, base, masked_entry_next, world, place, found);
        return Load32(found) == view;
    };
    if (isActive != wasActive)
    {
        Store8(view + 121, isActive);
        const uint32_t viewKind = Load32(view + 4);
        // It isn't active any more: forget what it did last and what it still had to get
        const auto ForgetSavedState = [&]
        {
            if (Load32(view + 156) == kNone)
                return;
            Store32(view + 144, kNone);
            Store32(view + 148, kNone);
            Store32(view + 156, kNone);
            Store32(view + 160, 0);
        };
        // (The game tests a bit here; for the kinds that exist, 0 to 4, it is the same as the comparisons below)
        if (isActive == 0 && (ShiftBit(viewKind) & kClientKinds) != 0)
            Store32(view + 128, 0);
        if (isActive == 0 && viewKind == 1)
        {
            Store32(view + 180, 0);
            ForgetSavedState();
        }
        else if (isActive == 0 && viewKind == 2)
        {
            FillWords(view + 132, kNone, 2);
            ForgetSavedState();
        }
        else if (isActive == 0 && viewKind == 4)
            Store8(Load32(view + 12) + 57, 0);
        // In a multiplayer match the players' actions are sent on their own
        if (viewKind == 3 || viewKind == 4)
            last = Call(ctx, base, input_sender_set_active, Load32(view + 12) + 0x54E0, isActive);
        // The host is there: the shared game begins anew here, and the host is told about the players
        const uint32_t world = Load32(view + 16);
        if (isActive != 0 && IsHostsView(world))
        {
            last = Call(ctx, base, simulation_restart_world);
            if (Load8(kFirstStateWasSent) == 0)
                last = Call(ctx, base, network_state_send_to_first, world, 1u);
        }
    }
    // The same for the match (+124 is whether both were in it so far)
    if (Load8(view + 124) != isInMatch)
    {
        const uint32_t world = Load32(view + 16);
        Store8(view + 124, isInMatch);
        // This console waited for the host: the match goes on
        if (isInMatch != 0 && IsHostsView(world) && Load32(world + 24) == kWaitsForHost)
            Call(ctx, base, simulation_wait_for_host, world);
        // The host isn't there any more while the match runs: wait for it
        if (IsHostsView(world) && Load32(world + 24) == kMatchRuns && isInMatch == 0 && Load32(view + 48) == 4)
            last = Call(ctx, base, simulation_wait_for_consoles_begin, world, 0u);
    }
    return last;
})

// Ends the exchange with another console because something went wrong, and notes what.
//   In:  r3 view: what is known about the other console
//        r4 reason: why; types and names are in the game's list ("disconnected" 1, "out-of-sync" 2, "failed-to-join" 3 ..)
//   Out: r3 = a leftover
H3_REPLACE_INT(823D81F0, simulation_view_give_up, {
    const uint32_t view = ctx.r3.u32, reason = ctx.r4.u32;
    GuestFrame frame(ctx, base, 32);
    // It has ended already; the first reason stays
    if (Load32(view + 44) != 0)
        return view;
    const uint32_t left = Call(ctx, base, simulation_view_set_state, view, 0u, kNone);
    const uint32_t world = Load32(view + 16);
    Store32(view + 44, reason);
    // Only the host of a match in which all calculate the same
    if (Load32(world + 8) != h3::native::simulation_world::kSynchronousHost)
        return left;
    // In the campaign (1) such a console is taken out of the session: 3 is "disconnected"
    if (Load32(TlsSlot(ctx, kGame) + 16) != 1)
        return left;
    return Call(ctx, base, session_set_peer_value, 3u, Load32(view + 40));
})

// The host begins to send the whole packed state of the game to a console that joins.
//   In:  r3 view: what is known about the other console
//   Out: r3 = 1 if it went well
H3_REPLACE_INT(823D8278, simulation_view_begin_sending_state, {
    const uint32_t view = ctx.r3.u32;
    GuestFrame frame(ctx, base, 64);
    constexpr uint32_t kCanBeUsed = 3, kOnItsWay = 1, kPacked = 2, kStateSize = 0x7E0000;
    Store32(view + 140, Load32(view + 140) + 1);
    // Another console may have joined just before; then the state is packed already
    bool isPacked = Load8(kPackedState) == 0 || Load32(kPackedStateStep) == kCanBeUsed;
    if (!isPacked && True(Call(ctx, base, game_is_playback)))
    {
        // In a film the state comes from the file
        isPacked = True(Call(ctx, base, film_read_first_state));
    }
    else if (!isPacked)
    {
        const uint32_t world = Load32(view + 16), kind = Load32(world + 8);
        Store32(frame.Address(0), 0);
        // Not when this console itself only follows a host
        if (!h3::native::simulation_world::IsClient(kind))
            Store8(world + 51, 1);
        isPacked = True(Call(ctx, base, packed_state_pack_now, kPackedState, 0u, 0u, frame.Address(0), frame.Address(4)));
    }
    if (!isPacked)
        return 0;
    // +156 how much was sent, +160 1 = it is on its way, +144 and +148 the step and the time of the state
    Store32(view + 156, 0);
    Store32(view + 160, kOnItsWay);
    Store32(view + 144, Load32(Load32(view + 16) + 40));
    Store32(view + 148, Load8(kClockIsHeld) != 0 ? Load32(kHeldTime) : Call(ctx, base, system_milliseconds));
    Store32(view + 152, kNone);
    // The head that is sent first: {(byte) the kind of state, +4 the check number, .., +12 one of the whole memory for the game}
    const uint32_t head = view + 164;
    for (uint32_t i = 0; i < 16; i += 4)
        Store32(head + i, 0);
    Store8(head, kPacked);
    Store32(head + 4, Call(ctx, base, crc_checksum_buffer, kNone, Load32(kPackedStateData), Load32(kPackedStateSize)));
    Store32(head + 12, kNone);
    // All of the memory for the game's state, before it was packed
    Store32(head + 12, Call(ctx, base, crc_checksum_buffer, kNone, Load32(kGameMemory), kStateSize));
    return 1;
})

// Ends the sending of the packed state of the game, and notes the time.
//   In:  r3 view: what is known about the other console
//   Out: r3 = the time
H3_REPLACE_INT(823D8418, simulation_view_end_sending_state, {
    const uint32_t view = ctx.r3.u32;
    GuestFrame frame(ctx, base, 16);
    // While the program's clock is held, all of a step has the same time
    if (Load8(kClockIsHeld) != 0)
    {
        const uint32_t heldTime = Load32(kHeldTime);
        const uint32_t done = Load32(view + 156);
        Store32(view + 152, heldTime);
        // Nothing was being sent
        if (done == kNone)
            return heldTime;
        // Nothing more to send, and no step or time that belong to it
        Store32(view + 156, kNone);
        Store32(view + 160, 0);
        Store32(view + 144, kNone);
        Store32(view + 148, kNone);
        return heldTime;
    }
    const uint32_t now = Call(ctx, base, system_milliseconds);
    const uint32_t doneNow = Load32(view + 156);
    Store32(view + 152, now);
    // Nothing was being sent
    if (doneNow == kNone)
        return now;
    Store32(view + 156, kNone);
    Store32(view + 160, 0);
    Store32(view + 144, kNone);
    Store32(view + 148, kNone);
    return now;
})

// Says whether another console still needs a shared thing without which it can't begin.
//   In:  r3 view: what is known about the other console
//   Out: r3 = 1 or 0
H3_REPLACE_INT(823D86F8, simulation_view_waits_for_things, {
    constexpr uint32_t kThings = 1024, kIsOver = 1 << 1;
    enum State : uint32_t { kNotKnown = 1, kKnown = 2 };  // of a thing at the other console; other states don't matter here
    const uint32_t view = ctx.r3.u32;
    GuestFrame frame(ctx, base, 48);
    if (Load8(Load32(view + 12) + 57) == 0)
        return 0;
    // All shared things {.., +68 bits for each (4 bytes), .., +4248 the things (40 bytes each), .., +4260 the kinds of things}
    const uint32_t shared = Load32(Load32(view + 16) + 4);
    uint32_t next = 0;
    while (true)
    {
        // What is known about the things at the other console, 16 bytes each {.., +42 (2 bytes) the state, +44 the handle}
        const uint32_t things = Load32(view + 12) + 48;
        uint32_t thing = kNone;
        for (uint32_t i = next; i < kThings && thing == kNone; ++i)
            if (const uint32_t state = SignedShort(things + 42 + i * 16); state == kNotKnown || state == kKnown)
            {
                thing = Load32(things + 44 + i * 16);
                break;
            }
        if (thing == kNone)
            return 0;
        const uint32_t index = thing & (kThings - 1);
        next = index + 1;
        if ((Load8(shared + 68 + index * 4) & kIsOver) != 0)
            continue;
        // Ask the kind of the thing whether a console can begin without it
        const uint32_t entry = shared + 4248 + index * 40;
        const uint32_t kind = Load32(Load32(shared + 4260) + (Load32(entry + 20) + 1) * 4);
        if (True(CallMethod(ctx, base, kind, 24, entry + 16)))
            return 1;
    }
})

// Begins or stops to exchange what the players do with another console.
//   In:  r3 sender: the state of the exchange {the view, .., +5 (byte) it gets what others do, +6 (byte) it sends what the own players do}
//        r4 isActive: 1 to begin
//   Out: r3 = a leftover
H3_REPLACE_INT(823D8820, input_sender_set_active, {
    const uint32_t sender = ctx.r3.u32, isActive = ctx.r4.u32;
    GuestFrame frame(ctx, base, 32);
    if (True(isActive))
    {
        // Is it the view of a client (kinds 2 and 4)? Then this console gets what the client's players do
        if ((ShiftBit(Load32(Load32(sender) + 4)) & 0x14) != 0)
        {
            const uint32_t memory = sender + 16;
            // Begin with everything 0
            Call(ctx, base, memory_fill, memory, 0u, 0x6090u);
            Store8(sender + 5, 1);
            Store32(sender + 24736, kNone);
            Store32(sender + 8, 0);
            return memory;
        }
        // It is the view of the host: this console sends what its own players do
        const uint32_t memoryNow = sender + 16;
        Call(ctx, base, memory_fill, memoryNow, 0u, 0x6090u);
        Store32(sender + 8, 0);
        Store8(kSendsPlayerInput, 1);
        Store8(sender + 6, 1);
        return memoryNow;
    }
    // Stop it, in whichever direction it goes
    if (Load8(sender + 5) != 0)
        Store8(sender + 5, 0);
    if (Load8(sender + 6) == 0)
        return sender;
    Store8(kSendsPlayerInput, 0);
    Store8(sender + 6, 0);
    return sender;
})

// Says whether this console may ask the host to change a shared setting: some may be changed by all, others only by the leader.
//   In:  r3 the setting: +12 the session, +20 who may change it
//   Out: r3 = 1 or 0
H3_REPLACE_INT(823D8CA0, setting_may_be_asked_for, {
    const uint32_t setting = ctx.r3.u32;
    const uint32_t session = Load32(setting + 12);
    const uint32_t state = Load32(session + 424440);
    // 4 to 9: this console is in the session
    if (state < 4 || state >= 10)
        return 0;
    const uint32_t whoMay = Load32(setting + 20);
    // 2: everybody, 1: only the leader, 0: nobody
    if (whoMay == 2)
        return 1;
    if (whoMay != 1)
        return 0;
    // Without a version (+40) the members aren't known yet. +44 is the place of the leader, +19092 this console's own
    if (Load32(session + 40) == kNone)
        return 0;
    return ((Load32(session + 44) - Load32(session + 19092)) == 0 ? 1u : 0u);
})

// Gives the number of a session as a text.
//   In:  r3 owner: who belongs to the session: +12 the session
//   Out: r3 = the text
H3_REPLACE_INT(823D8D20, session_get_id_text, {
    const uint32_t owner = ctx.r3.u32;
    const uint32_t session = Load32(owner + 12);
    if (session == 0)
        return kUnknownText;
    const uint32_t systemSession = Load32(session + 426736);
    // 1592 bytes for each of the system's sessions. Bit 4: it has its number already
    if (!(systemSession != kNone && ((Load32(kSystemSessionBits + systemSession * 1592) >> 4) & 1) != 0))
        return kUnknownText;
    if (systemSession != kNone)
        return Call(ctx, base, session_id_get_text, systemSession * 1592 + kSystemSessionIds);
    return kNoIdText;
})

// Says whether a channel to another console is open.
//   In:  r3 the channel
//   Out: r3 = 1 or 0
H3_REPLACE_INT(823D8DA0, channel_is_open, {
    const uint32_t channel = ctx.r3.u32;
    return int32_t(Load32(channel + 2572)) < 4 ? 0 : 1;
})

// Gives the number of the connection to which a channel belongs, if a session uses it.
//   In:  r3 connections: all connections
//        r4 user: which session (0 to 3)
//        r5 the channel
//   Out: r3 = the number, or kNone
H3_REPLACE_INT(823D9518, connections_find_by_channel, {
    const uint32_t connections = ctx.r3.u32, user = ctx.r4.u32, channel = ctx.r5.u32;
    // This connection isn't in use
    if (Load32(channel + 2672) == 0)
        return kNone;
    if ((uint32_t(Load8(channel + 2681)) & ShiftBit(user)) == 0)
        return kNone;
    // The connections begin at +56 and have 4328 bytes each. Multiplying with this number is a fast way to divide by 4328
    const uint32_t distance = channel - connections;
    const uint32_t offset = distance - 56;
    return uint32_t(int32_t(offset) / 4328);
})

// Says whether pieces of a voice wait for a connection, and how much room they need.
//   In:  r3 connection: the number of the connection
//        r5 bitsAt: gets how much room they need
//   Out: r3 = 1 or 0
H3_REPLACE_INT(823D9BF8, connection_has_voice, {
    const uint32_t connection = ctx.r3.u32, bitsAt = ctx.r5.u32;
    GuestFrame frame(ctx, base, 48);
    // Voices must be possible, and there must be a session for them
    if (Load8(kVoicesAreReady) == 0 || Load32(kVoiceSessionIsSet) == 0)
        return 0;
    // To which console does the connection go?
    const auto Console = [&] { return Load32(kVoiceConsoles + connection * 4); };
    if (Console() == kNone || !True(Call(ctx, base, voice_has_pieces_for_console, kVoiceQueues, Console())))
        return 0;
    // How many bits does a packet need for them?
    const uint32_t bits = Console() != kNone ? Call(ctx, base, voice_get_size_for_console, kVoiceQueues, Console()) : 0;
    Store32(bitsAt, bits);
    return 1;
})

// Says whether this console has sent no packet with a number (one that must be answered) over an open connection for some time, or the
// connection is still very new.
//   In:  r3 connections: all connections
//        r5 connection: the number of the connection
//   Out: r3 = 1 or 0
// (name unconfirmed)
H3_REPLACE_INT(823D9D58, connection_is_quiet, {
    constexpr uint32_t kIsOpen = 5;  // state of a connection
    const uint32_t connections = ctx.r3.u32, entry = connections + ctx.r5.u32 * 4328;
    GuestFrame frame(ctx, base, 48);
    if (Load32(entry + 2628) != kIsOpen)
        return 0;
    // The program's clock in milliseconds; it can be held, and then it doesn't go on
    const auto Time = [&] { return Load8(kClockIsHeld) != 0 ? Load32(kHeldTime) : Call(ctx, base, system_milliseconds); };
    const uint32_t lastSent = Load32(entry + 2704);
    const uint32_t sinceSent = Time() - lastSent;
    // Only a connection with a state above 2 has a time at which it was opened
    const uint32_t openedAt = int32_t(Load32(entry + 2628)) > 2 ? Load32(entry + 2716) : 0;
    const uint32_t sinceOpened = Time() - openedAt;
    // The settings say how long is "for some time" (+156), and how long a connection is new (+160)
    const uint32_t settings = Load32(connections + 16);
    return int32_t(sinceSent) >= int32_t(Load32(settings + 156)) || int32_t(sinceOpened) < int32_t(Load32(settings + 160)) ? 1 : 0;
})

// Sets the state of a connection, and tells it to the sessions that use it when the connection is lost.
//   In:  r3 connections: all connections
//        r4 connection: the number of the connection
//        r5 state: the new state
//   Out: r3 = a leftover
H3_REPLACE_INT(823DA878, connection_set_state, {
    constexpr uint32_t kIsLost = 1, kUserCount = 4, kConnectionBytes = 4328, kTellLost = 16;
    const uint32_t connections = ctx.r3.u32, connection = ctx.r4.u32, state = ctx.r5.u32;
    const uint32_t entry = connections + connection * kConnectionBytes;
    GuestFrame frame(ctx, base, 48);
    if (Load32(entry + 2728) == state)
        return connections;
    // The new state, and since when
    Store32(entry + 2728, state);
    const uint32_t time = Load8(kClockIsHeld) != 0 ? Load32(kHeldTime) : Call(ctx, base, system_milliseconds);
    const bool isLost = Load32(entry + 2728) == kIsLost;
    Store32(entry + 2732, time);
    // Up to four sessions use the connections; a bit of the connection for each says which of them use this one
    uint32_t last = time;
    for (uint32_t user = 0; user < kUserCount && isLost; ++user)
    {
        if ((ShiftBit(user) & Load8(entry + 2737)) == 0)
            continue;
        const uint32_t session = Load32(connections + 20 + user * 8);
        last = CallMethod(ctx, base, session, kTellLost, connection);
    }
    return last;
})

// Gives how many messages for each second can be sent when only some bits for each second are there. The settings have a list with
// steps; with little room, fewer messages are sent.
//   In:  r3 connections: all connections: +16 the settings
//        r4 bits: how many bits for each second
//        r5 isLarge: 1 for large messages
//        r6 isLimited: 1 to give at most 15
//   Out: f1 = a leftover
H3_REPLACE_DOUBLE(823DB288, connections_get_messages_per_second, {
    const uint32_t connections = ctx.r3.u32, bits = ctx.r4.u32, isLarge = ctx.r5.u32, isLimited = ctx.r6.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    // The settings: {.., +200 how many steps, +204 the steps, from many to few messages (one for each of the 30 pictures in a second is 1), ..,
    // +308 and +312 how large a small and a large message is}
    const uint32_t settings = Load32(connections + 16), steps = Load32(settings + 200), size = Load32(settings + (True(isLarge) ? 312 : 308));
    const auto Messages = [&](uint32_t step) { return Single(Real(settings + 204 + step * 4) * Real(kThirty)); };
    // 45 bytes of each packet are for the network itself; 8 bits for each byte
    const double possible = Single(ToReal(bits) / ToReal((size + 45) * 8));
    // The first step that isn't too much; if there is none, the last one
    double messages = Messages(steps - 1);
    for (uint32_t i = 0; int32_t(i) < int32_t(steps - 1); ++i)
    {
        const double wanted = Messages(i);
        if (possible < wanted)
            continue;
        if (wanted != Real(kZero))  // 0 isn't a step
            messages = wanted;
        break;
    }
    return True(isLimited) && messages > Real(kFifteen) ? Real(kFifteen) : messages;
})

// Tries to reach another console through the next session that knows its address.
//   In:  r3 connections: all connections
//        r4 connection: the number of the connection
//   Out: r3 = 1 if a way was found
H3_REPLACE_INT(823DB360, connection_try_next_address, {
    const uint32_t connections = ctx.r3.u32, connection = ctx.r4.u32;
    GuestFrame frame(ctx, base, 48);
    constexpr uint32_t kConnectionBytes = 4328, kUsers = 4;
    // 1 and 2: the way over the present address works, or is being tried
    if (Call(ctx, base, connection_get_address_state, connections, connection) - 1 <= 1)
        return 1;
    Call(ctx, base, connection_clear_address, connections, connection, 0u, 0u);
    const uint32_t at = connections + connection * kConnectionBytes;
    // Four can use a connection: the three sessions and the match
    for (uint32_t user = 0; user < kUsers; ++user)
    {
        // Is it one of them (+2737), and wasn't its key tried so far (+2780)?
        if ((Load8(at + 2737) & ShiftBit(user)) == 0 || (Load32(at + 2780) & ShiftBit(user)) != 0)
            continue;
        const uint32_t way = uint32_t(Load8(at + 2736)) >> 5 & 1;
        if (True(Call(ctx, base, session_make_connection_address, connections, user, way, at + 2744, at + 2788)))
        {
            // Remember with whose key it was made
            Store32(at + 2784, user);
            return 1;
        }
    }
    return 0;
})

// Makes a normal address out of the secured address of a console, with the key of a session, and begins to connect.
//   In:  r3 connections: all connections
//        r4 user: which session (0 to 3)
//        r5 useNew: 1 to use the new key of the session
//        r6 secure: the secured address
//        r7 address: gets the address (20 bytes), or zeros
//   Out: r3 = 1 if it went well
H3_REPLACE_INT(823DB438, session_make_connection_address, {
    constexpr uint32_t kAddressSize = 20, kPort = 1000;
    const uint32_t connections = ctx.r3.u32, user = ctx.r4.u32, useNew = ctx.r5.u32, secure = ctx.r6.u32, address = ctx.r7.u32;
    GuestFrame frame(ctx, base, 144);
    const uint32_t made = frame.Address(0), description = frame.Address(32);
    // The session as the console's system knows it: its description has the key. With that the address can be made
    const uint32_t systemSession = Load32(connections + 24 + user * 8);
    if (systemSession != kNone && True(Call(ctx, base, system_session_get_description, systemSession, useNew, description, 0u))
        && True(Call(ctx, base, address_from_secure_address, description, secure, kPort, made))
            && True(Call(ctx, base, address_connect, made)))
    {
        Copy(address, made, kAddressSize);
        return 1;
    }
    // It didn't work: no address
    for (uint32_t i = 0; i < kAddressSize; i += 4)
        Store32(address + i, 0);
    return 0;
})

// Closes a connection, and forgets the address over which it went.
//   In:  r3 connections: all connections
//        r4 connection: the number of the connection
//        r5 wasTried: 1 to note that this way doesn't work
//        r6 reason: why
//   Out: r3 = a leftover
H3_REPLACE_INT(823DB510, connection_clear_address, {
    const uint32_t connections = ctx.r3.u32, connection = ctx.r4.u32, wasTried = ctx.r5.u32, reason = ctx.r6.u32;
    GuestFrame frame(ctx, base, 64);
    constexpr uint32_t kConnectionSize = 4328, kLastClosed = 2, kUsers = 4;
    const uint32_t connectionAt = connections + connection * kConnectionSize, address = connectionAt + 2788, owner = Load32(connections + 4);
    // States of the channel: 0 to 2 are closed ones
    if (int32_t(Load32(connectionAt + 2628)) > int32_t(kLastClosed))
        Call(ctx, base, channel_close, connectionAt + 56, reason);
    const uint32_t isSet = Call(ctx, base, address_is_set, address);
    if (!True(isSet))
        return isSet;
    // A packet is just being filled. If it is for this address, send it now
    if (Load8(owner + 20) != 0 && True(Call(ctx, base, address_is_same, owner + 1560, address)))
        Call(ctx, base, simulation_view_flush, owner);
    // Note that the address made with this session's key (0 to 3) didn't work
    const uint32_t user = Load32(connectionAt + 2784);
    if (True(wasTried) && user < kUsers)
        Store32(connectionAt + 2780, ShiftBit(user) | Load32(connectionAt + 2780));
    uint32_t last = Call(ctx, base, address_get_number, address, frame.Address(0));
    if (True(last))
    {
        // The system may forget the address, too. That also ends the protected way to it
        last = Call(ctx, base, address_get_connection_state, address);
        if (last == 1 || last == 2)
            last = Call(ctx, base, XNetUnregisterInAddr, Load32(frame.Address(0)));
    }
    // No address: 20 bytes with 0
    for (uint32_t i = 0; i < 20; i += 4)
        Store32(address + i, 0);
    return last;
})

// Gives the state of the address over which a connection goes.
//   In:  r3 connections: all connections
//        r4 connection: the number of the connection
//   Out: r3 = the state, or 0 without an address
H3_REPLACE_INT(823DB638, connection_get_address_state, {
    const uint32_t connections = ctx.r3.u32, connection = ctx.r4.u32;
    GuestFrame frame(ctx, base, 16);
    const uint32_t offset = connection * 4328;
    const uint32_t connectionAt = offset + connections;
    const uint32_t address = connectionAt + 2788;
    // +2788 is the address, 20 bytes
    const uint32_t isSet = Call(ctx, base, address_is_set, address);
    if (True(isSet))
        return Call(ctx, base, address_get_connection_state, address);
    return 0;
})

// Another console wants a connection: tests the wish, closes an older connection to the same console, and opens the new one.
//   In:  r3 connections: all connections
//        r4 address: the address of the other console
//        r5 request: the wish: +0 a number, +4 bits
//   Out: r3 = a leftover
// (name unconfirmed)
H3_REPLACE_INT(823DB698, connection_receive_request, {
    const uint32_t connections = ctx.r3.u32, address = ctx.r4.u32, request = ctx.r5.u32;
    GuestFrame frame(ctx, base, 304);
    enum Why : uint32_t { kMakesNoSense = 1, kNoConnection = 3, kNoSafeWay = 4 };
    constexpr uint32_t kConnections = 32, kConnectionBytes = 4328, kSafeWay = 2, kBegunAnew = 6, kConnecting = 6;
    // Answers with the message "connect-refuse" (5), 8 bytes: {the number of the request, why}
    const auto Refuse = [&](Why why) -> uint32_t
    {
        const uint32_t answer = frame.Address(0);
        Store32(answer + 4, why);
        Store32(answer, Load32(request));
        return Call(ctx, base, view_add_message, Load32(connections + 4), address, 5u, 8u, answer);
    };
    if (Call(ctx, base, address_get_connection_state, address) != kSafeWay)
        return Refuse(kNoSafeWay);
    // Both of the two lowest bits at once: the request makes no sense
    if ((Load32(request + 4) & 3) == 3)
        return Refuse(kMakesNoSense);
    // With the key of which session was the address made? That also gives the console's lasting address
    const uint32_t lastingAddress = frame.Address(48), oldAddress = frame.Address(16);
    const uint32_t session = Call(ctx, base, system_session_get_address, address, 0u, frame.Address(96), lastingAddress);
    if (session == kNone)
        return Refuse(kNoConnection);

    // Which connection is in use for the same console, and by a session?
    for (uint32_t i = 0; i < kConnections; ++i)
    {
        const uint32_t connection = connections + 56 + i * kConnectionBytes;
        if (Load32(connection + 2672) == 0 || !True(Call(ctx, base, network_addresses_are_same_console, lastingAddress, connection + 2688))
            || Load8(connection + 2681) == 0)
            continue;
        const uint32_t state = Load32(connection + 2572), numberBefore = Load32(connection + 2568);
        if (state != 0 && state != 1)
            Copy(oldAddress, connection + 2600, 20);
        // There is a channel already. With another address or number, the other console has begun anew: close the old one
        if (int32_t(state) > 2)
        {
            if (!True(Call(ctx, base, address_is_same, oldAddress, address)))
            {
                Call(ctx, base, system_session_get_address, oldAddress, 0u, frame.Address(160), frame.Address(96));
                Call(ctx, base, address_get_connection_state, oldAddress);
                Call(ctx, base, channel_close, connection, kBegunAnew);
            }
            else if (numberBefore != kNone && numberBefore != Load32(request))
                Call(ctx, base, channel_close, connection, kBegunAnew);
        }
        // It is closed now: take the new address, and accept
        if (int32_t(Load32(connection + 2572)) <= 2)
        {
            Call(ctx, base, address_connect, address);
            Copy(connection + 2732, address, 20);
            // Which of the four sessions has the key?
            Store32(connection + 2728, kNone);
            for (uint32_t j = 0; j < 4; ++j)
            {
                if (Load32(connections + 24 + j * 8) != session)
                    continue;
                Store32(connection + 2728, j);
                break;
            }
            Call(ctx, base, channel_begin_connecting, connection, address, 0u, kNone);
            Call(ctx, base, connection_set_state, connections, i, kConnecting);
            Store16(connection + 2682, 0);
            Call(ctx, base, connection_update_channel, connections, i);
        }
        // Note the number of the other side
        Call(ctx, base, channel_note_partner, connection, Load32(request));
        Call(ctx, base, connection_update_address, connections, i);
        return Call(ctx, base, connection_update_channel, connections, i);
    }
    return Refuse(kNoConnection);
})

// Sets the numbers with which a new connection is watched to their first values: how fast it is, and how much is lost.
//   In:  r3 connections: all connections {.., +16 the settings, ..}
//        r4 connection: the number of the connection
//   Out: r3 = connections
H3_REPLACE_INT(823DC780, connection_begin_measuring, {
    const uint32_t connections = ctx.r3.u32, connection = ctx.r4.u32;
    constexpr uint32_t kConnectionBytes = 4328, kMeasuringBytes = 228, kHighestSpeed = 0x100000, kSharesHaveChanged = 139090;
    GuestFrame frame(ctx, base, 64);
    const uint32_t own = connections + connection * kConnectionBytes;
    const auto Settings = [&] { return Load32(connections + 16); };
    // How long packets take (+2816, +2820), how many may be on their way (+2472, +2828), and how many were lost (+2824)
    Store32(own + 2808, kNone);
    Store32(own + 2812, kNone);
    Store32(own + 2824, 0);
    Store32(own + 2820, Load32(kFirstRoundTrip));
    Store32(own + 2816, Load32(kFirstRoundTrip));
    const uint32_t firstWindow = Load32(Settings() + 624);
    Store32(own + 2828, firstWindow);
    Store32(own + 2472, firstWindow);
    // The measuring itself {(byte) it runs, .., +2 a match uses it, +3 the host is here, +4 the host is there, ..}. The part of a match that uses
    // this
    // connection knows (+48, byte) whether this console is the host
    const uint32_t measuring = own + 4132;
    Call(ctx, base, memory_fill, measuring, 0u, uint32_t(kMeasuringBytes));
    const uint32_t ofMatch = Load32(own + 2612);
    const bool isOfMatch = ofMatch != 0, isHost = isOfMatch && Load8(ofMatch + 48) != 0;
    Store8(measuring + 1, 0);
    Store8(measuring, 1);
    Store8(measuring + 2, isOfMatch);
    Store8(measuring + 3, isHost);
    Store8(measuring + 4, isOfMatch && !isHost);
    // Nothing was measured so far, and no time was noted
    for (const uint32_t at : {28u, 32u, 44u, 48u, 52u, 64u, 68u, 72u, 120u, 124u, 128u, 220u})
        Store32(measuring + at, kNone);
    Store32(measuring + 208, 0);
    Store32(measuring + 212, 0);
    // The first speed to try comes from the settings, and so does the first size of a packet
    Store32(measuring + 164, Load32(Settings() + 376));
    Store32(measuring + 168, Load32(Settings() + 380) + 1024);
    Store8(measuring + 224, 0);
    Store32(measuring + 8, 0);
    if (isOfMatch)
    {
        // For a match, begin with the highest speed that there is
        for (const uint32_t at : {4088u, 4092u, 4100u, 4104u})
            Store32(own + at, 0);
        Store32(own + 4096, kHighestSpeed);
    }
    Store32(measuring + 132, kNone);
    Store32(measuring + 136, kNone);
    Store8(measuring + 140, 0);
    Call(ctx, base, connection_set_rate, connections, connection, Load32(Settings() + 376));
    // The speeds of all connections must be shared out anew
    Store8(connections + kSharesHaveChanged, 1);
    return connections;
})

// Notes how much waits to be sent over a connection. After some notes (a period) it judges the connection: does the waiting always end, or
// does more and more pile up?
//   In:  r3 connections: all connections {.., +16 the settings, ..}
//        r4 connection: which one
//        r6 bytes: how much waits now
//   Out: nothing (r3 stays as it is)
// (name unconfirmed)
H3_REPLACE_INT(823DC9F8, connection_note_waiting_bytes, {
    constexpr uint32_t kConnectionSize = 4328, kLargest = 0x100000;
    // Places in a connection. The last four count periods of each sort
    constexpr uint32_t kPeriods = 4088, kNotes = 4092, kLeast = 4096, kMost = 4100, kMostBefore = 4104;
    constexpr uint32_t kPilesUp = 4108, kWasEmpty = 4116, kGoesDown = 4120, kWasLittle = 4124;
    // Places in the settings
    constexpr uint32_t kNotesInPeriod = 596, kLittle = 600, kShare = 604;
    const uint32_t connections = ctx.r3.u32, connection = ctx.r4.u32;
    const int32_t bytes = ctx.r6.s32;
    ppc::FlushModeOff flushModeOff(ctx);
    const uint32_t entry = connections + connection * kConnectionSize;
    const auto Count = [&](uint32_t place) { Store32(entry + place, Load32(entry + place) + 1); };

    // The least and the most of this period
    const int32_t least = std::min(int32_t(Load32(entry + kLeast)), bytes), most = std::max(int32_t(Load32(entry + kMost)), bytes);
    Store32(entry + kLeast, uint32_t(least));
    Store32(entry + kMost, uint32_t(most));
    Count(kNotes);
    const uint32_t settings = Load32(connections + 16);
    if (int32_t(Load32(entry + kNotes)) < int32_t(Load32(settings + kNotesInPeriod)))
        return ctx.r3.u32;

    // The period is over. The first one only begins the comparison
    if (Load32(entry + kPeriods) != 0)
    {
        const int32_t mostOfBoth = std::max(most, int32_t(Load32(entry + kMostBefore)));
        if (least == 0)
            Count(kWasEmpty);  // at some time nothing was waiting: that is good
        else if (mostOfBoth <= int32_t(Load32(settings + kLittle)))
            Count(kWasLittle);
        else if (Single(double(least)) < Single(Real(settings + kShare) * Single(double(mostOfBoth))))
            Count(kGoesDown);
        else
            Count(kPilesUp);
    }
    // Begin the next one
    Store32(entry + kMostBefore, uint32_t(most));
    Count(kPeriods);
    Store32(entry + kNotes, 0);
    Store32(entry + kLeast, kLargest);
    Store32(entry + kMost, 0);
    return ctx.r3.u32;
})

// Gives how many players a console can serve as the host, from how much it can send.
//   In:  r3 speed: how much it can send
//   Out: r3 = 1 to 16
H3_REPLACE_INT(823DCB18, network_get_players_for_speed, {
    // For each number of players, 1 to 16, how much a host must be able to send
    constexpr int32_t kMostPlayers = 16;
    constexpr uint32_t kNeededForMost = kRateSteps + 4;
    const int32_t speed = int32_t(ctx.r3.u32);
    // From the largest number down to the first one for which it is enough
    for (int32_t players = kMostPlayers; players > 1; --players)
    {
        if (speed >= int32_t(Load32(kNeededForMost - uint32_t(kMostPlayers - players) * 4)))
            return uint32_t(players);
    }
    return 1;  // it can always play alone
})

// Adds a measurement to the last eight ones about the speed of this console's network, and calculates the speed again.
//   In:  r3 measurement: what was measured {.., +16 the speed}
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(823DCBA8, network_speed_add_measurement, {
    const uint32_t measurement = ctx.r3.u32;
    constexpr uint32_t kMost = 8, kTimesMuchFaster = 104;
    GuestFrame frame(ctx, base, 32);
    // {how many, +4 the last eight, .., +104 how often a speed was much higher than what is known}
    const auto History = [&] { return Load32(kNetworkSpeedHistory); };
    if (History() == 0)
        return measurement;
    // The list is full: the oldest one goes
    if (const uint32_t history = History(); int32_t(Load32(history)) >= int32_t(kMost))
    {
        Store32(history, kMost - 1);
        Call(ctx, base, memory_move, history + 4, history + 8, (kMost - 1) * 4);
    }
    const uint32_t history = History();
    Store32(history + 4 + Load32(history) * 4, Load32(measurement + 16));
    Store32(history, Load32(history) + 1);
    // Work out the speed from all of them
    const uint32_t last = Call(ctx, base, network_send_speed_update);
    if (Load8(kNetworkSpeedIsMeasured) == 0)
        return last;
    // Much faster than what is known so far: count it. After some games a higher speed is taken for true
    if (int32_t(Load32(measurement + 16)) <= int32_t(Load32(Load32(kNetworkSpeedSettings) + 28) + Load32(kNetworkSpeedNow)))
        return last;
    const uint32_t timesAt = History() + kTimesMuchFaster;
    Store32(timesAt, Load32(timesAt) + 1);
    return Call(ctx, base, network_send_speed_update);
})
