// Functions that read requests from other consoles, that change the choices of a lobby (map, rules, film), and that set up the memory of
// the network code.
//
// They call other functions of the game or change its memory, in the same order as the original.
// H3Native/README.md explains how to read these functions; names are guesses.

#include "game/game_state_layout.h"
#include "cseries/bit_streams.h"
#include "game/open_sessions.h"
#include "game/shared_values.h"
#include "objects/call_helpers.h"
#include "replace.h"
#include "types/variables_network.h"

#include <bit>
#include <cmath>
#include <cstdint>

H3_GAME_FUNCTION(82082070, csstrncpy);
H3_GAME_FUNCTION(82085528, datum_delete);
H3_GAME_FUNCTION(8208B7E8, current_session_get_membership);
H3_GAME_FUNCTION(820A31C8, real_dequantize);
H3_GAME_FUNCTION(820AAE70, datum_new);
H3_GAME_FUNCTION(821018A0, datum_new_at_index);
H3_GAME_FUNCTION(82142720, graphics_chip_take);
H3_GAME_FUNCTION(821AC948, physical_memory_take_piece);
H3_GAME_FUNCTION(821AED20, file_reference_get_path);
H3_GAME_FUNCTION(821C29C8, game_rules_copy);
H3_GAME_FUNCTION(821D9B70, player_from_index);
H3_GAME_FUNCTION(821EC2E8, data_initialize);
H3_GAME_FUNCTION(821EC580, piece_store_reset);
H3_GAME_FUNCTION(822210E8, bitstream_reset);
H3_GAME_FUNCTION(822212E0, bitstream_read_raw);
H3_GAME_FUNCTION(82221648, bitstream_read_bool);
H3_GAME_FUNCTION(82221768, bitstream_read_bits);
H3_GAME_FUNCTION(8226D3F8, forge_player_take_hold);
H3_GAME_FUNCTION(8226D5E0, forge_let_go_of_index);
H3_GAME_FUNCTION(8226D7E8, forge_is_running);
H3_GAME_FUNCTION(8226D880, forge_set_quota);
H3_GAME_FUNCTION(8226DBA8, forge_set_map_setting);
H3_GAME_FUNCTION(8226DCA0, forge_set_object_settings);
H3_GAME_FUNCTION(8226DE28, forge_player_change_mode);
H3_GAME_FUNCTION(8226DE88, forge_place_object);
H3_GAME_FUNCTION(8226EEB8, forge_delete_object);
H3_GAME_FUNCTION(82276F88, game_engine_player_event_44);
H3_GAME_FUNCTION(823A2E38, session_setting_ask);
H3_GAME_FUNCTION(823A9FD8, player_rules_changed);
H3_GAME_FUNCTION(823ADDB0, bitstream_read_point);
H3_GAME_FUNCTION(823AE408, bitstream_read_player_change);
H3_GAME_FUNCTION(823B0ED8, session_is_led_by_this_console);
H3_GAME_FUNCTION(823B2060, session_get_privacy);
H3_GAME_FUNCTION(823B2110, session_is_closed);
H3_GAME_FUNCTION(823B3608, session_get_membership);
H3_GAME_FUNCTION(823B5898, map_choice_set_or_ask);
H3_GAME_FUNCTION(823B5930, number_choice_set_or_ask);
H3_GAME_FUNCTION(823B5A50, map_choice_set);
H3_GAME_FUNCTION(823B5B20, short_choice_set);
H3_GAME_FUNCTION(823B5BF0, session_part_set_number);
H3_GAME_FUNCTION(823B5FA8, connection_construct);
H3_GAME_FUNCTION(823B6140, connection_destroy);
H3_GAME_FUNCTION(823B61B8, session_construct);
H3_GAME_FUNCTION(823B6290, session_members_construct);
H3_GAME_FUNCTION(823B6318, simulation_view_construct);
H3_GAME_FUNCTION(823B6CF0, network_memory_count);
H3_GAME_FUNCTION(823CD980, session_set_who_may_join);
H3_GAME_FUNCTION(823CF288, session_give_lead_to_console);
H3_GAME_FUNCTION(823CF3F8, session_throw_console_out);
H3_GAME_FUNCTION(823D8C30, session_is_established_host);
H3_GAME_FUNCTION(823D8CA0, setting_may_be_asked_for);
H3_GAME_FUNCTION(823ED500, shared_two_numbers_set_second);
H3_GAME_FUNCTION(823EDFC8, network_ports_close);
H3_GAME_FUNCTION(823F6968, shared_values_construct);
H3_GAME_FUNCTION(8240EBD8, tag_read_from_message);
H3_GAME_FUNCTION(824107E0, player_apply_leave);
H3_GAME_FUNCTION(824108D0, player_change_swap);
H3_GAME_FUNCTION(82410A78, player_apply_remove);
H3_GAME_FUNCTION(82410B68, player_change_add);
H3_GAME_FUNCTION(82410FA0, player_apply_look);
H3_GAME_FUNCTION(824116C0, countdown_set_or_ask);
H3_GAME_FUNCTION(82412D08, shared_screen_set_all);
H3_GAME_FUNCTION(82412E50, shared_changed_map_set_all);
H3_GAME_FUNCTION(82413140, shared_match_rules_set);
H3_GAME_FUNCTION(82413400, shared_match_settings_set);
H3_GAME_FUNCTION(824153C0, kept_messages_reset);
H3_GAME_FUNCTION(8246F138, test_version_has_few_levels);
H3_GAME_FUNCTION(8246F190, test_version_lacks_campaign);
H3_GAME_FUNCTION(8258E5C0, memory_fill);  // memset
H3_GAME_FUNCTION(825A0378, XLaunchNewImage);

namespace
{
    using namespace h3::native::objects::call_helpers;
    using namespace h3::native::cseries::bit_streams;
    namespace objects = h3::native::objects;
    namespace tls = h3::native::game::tls;  // the list of each thread: where the parts of the game's state are
    namespace ppc = h3::native::cseries::ppc;
    using h3::native::Call;
    using h3::native::CallIndirect;
    using h3::native::GuestFrame;
    using h3::native::vars::kLifeCycle, h3::native::vars::kPartySession, h3::native::vars::kThirdSession;
    using h3::native::game::open_sessions::OpenSession;
    using objects::Load16;
    using objects::Load32;
    using objects::Load8;
    using objects::ShiftBit;
    using objects::TlsSlot;

    // Where the addresses of some of the game's tables are in the thread's list

    // Places in the game's memory
    constexpr uint32_t kTextObjectDefinitionIndex = 0x82044814;  // the text "object-definition-index"
    constexpr uint32_t kTextSimulationDistributedView = 0x82044870;  // the text "simulation distributed view"
    constexpr uint32_t kGateFunctions = 0x8204488C;  // the functions of what sends and receives single packets
    constexpr uint32_t kSessionFunctions = 0x82044890;  // the functions of a session
    constexpr uint32_t kTrackerFunctions = 0x820448A4;  // the functions of what watches the shared things of a match
    constexpr uint32_t kPacketsFunctions = 0x820448B8;  // the functions of a connection's part for packets
    constexpr uint32_t kKeptMessagesFunctions = 0x820448D8;  // the functions of a connection's part for messages that must arrive
    constexpr uint32_t kAnswersFunctions = 0x820448F8;  // the functions of a connection's part for answers
    constexpr uint32_t kViewFunctions1 = 0x82044918;  // the functions of the first part of what is known about another console in a match
    constexpr uint32_t kViewFunctions2 = 0x82044938;  // the same for its second part
    constexpr uint32_t kViewFunctions3 = 0x8204495C;  // the same for its third part
    constexpr uint32_t kViewFunctions4 = 0x82044980;  // the same for its fourth part
    constexpr uint32_t kCacheMemory = 0x8274B7EC;  // the store that most tables get their memory from
    constexpr uint32_t kNetworkMemorySize = 0x82808780;  // how much memory the network code has taken
    constexpr uint32_t kNetworkMemoryBegin = 0x82808784;  // the lowest address of it
    constexpr uint32_t kNetworkMemoryEnd = 0x82808788;  // the highest address of it
    constexpr uint32_t kIsDistributed = 0x8280878C;  // 1 if each console calculates the game itself and is corrected by the host
    constexpr uint32_t kSimulationWorldMemory = 0x82808790;  // the memory for the shared things
    constexpr uint32_t kViews = 0x82808794;  // the list of the other consoles
    constexpr uint32_t kDistributedViews = 0x82808798;  // the list with more facts about the other consoles
    constexpr uint32_t kLifeCycleState = 0x82F11310;  // what the console does in the network, see types/network_names.h: 3 = it is in a match
    constexpr uint32_t kReportName = 0x82F283CA;  // the name of what is played (up to 15 letters)
    constexpr uint32_t kReportText = 0x82F283EA;  // its description (up to 31 letters)
    constexpr uint32_t kUserStates = 0x82F28478;  // what is known about each user of this console (392 bytes each)
    constexpr uint32_t kUserNumbers = 0x82F2847C;  // in kUserStates: the user's own number, 8 bytes
    constexpr uint32_t kUserAccounts = 0x82F284C8;  // in kUserStates: the number of the user's account, 8 bytes
    constexpr uint32_t kUserIsInNetwork = 0x82F284D1;  // in kUserStates (byte): 1 if the account may use the network
    constexpr uint32_t kUserTeams = 0x82F285E4;  // in kUserStates: the team that the user wants, or -1
    constexpr uint32_t kLinks = 0x82F28D88;  // (byte) the links to the network are open. Here the memory of the network code begins
    constexpr uint32_t kLinks24 = 0x82F28DA0;  // one more value of the links; it isn't known so far
    constexpr uint32_t kCounter1 = 0x82F28DC4;  // the links count four times how much is sent, 216 bytes for each counter. In the first one: a sum
    constexpr uint32_t kGate = 0x82F29780;  // for single packets: {functions, (byte) .., .., +21 a packet of 1536 bytes, +1584 its stream}
    constexpr uint32_t kGate4 = 0x82F29784;  // in it (byte)
    constexpr uint32_t kGate8 = 0x82F29788;  // in it
    constexpr uint32_t kGate12 = 0x82F2978C;  // in it
    constexpr uint32_t kGate16 = 0x82F29790;  // in it
    constexpr uint32_t kMessageHandler = 0x82F29E50;  // what does something with the messages that come in (byte: it is ready)
    constexpr uint32_t kAllConnections = 0x82F29E68;  // {.., +20 four who can use them, 8 bytes each, +56 32 connections of 4328 bytes, ..}
    constexpr uint32_t kConnectionsEnd = 0x82F4BBA0;  // where the 32 connections end
    constexpr uint32_t kCounterOfAll = 0x82F4BCDC;  // the counter of all connections together: a sum
    constexpr uint32_t kAllSessions = 0x82F4BDE8;  // the three sessions, 0x68378 bytes each
    constexpr uint32_t kSessionsEnd = 0x83084850;  // where they end; the kinds of shared settings follow
    constexpr uint32_t kValuesCount = 0x83084E38;  // how many entries of the list after it are in use, it seems
    constexpr uint32_t kEntries160 = 0x83084ECC;  // the third number of the first of 16 entries, 160 bytes each
    constexpr uint32_t kEntries144 = 0x830858CC;  // the third number of the first of 16 entries, 144 bytes each
    constexpr uint32_t kTracker = 0x83086220;  // what watches the shared things of a match: {functions, ..}
    constexpr uint32_t kEventTracker = 0x83087618;  // what watches the events of a match: the first entry, or -1
    constexpr uint32_t kEventEntries = 0x8308761C;  // its entries, 128 bytes
    constexpr uint32_t kEventTracker2 = 0x8308769C;  // the same for a second list
    constexpr uint32_t kEventEntries2 = 0x830876A0;  // its entries, 256 bytes

    // Asks the host to change a setting that all consoles of a session share. The wished value has been written already
    //   setting {functions, .., +12 session, .., +40 bits: 2: this console wishes another value, .., wished value}
    uint32_t AskHost(PPCContext& ctx, uint8_t* base, uint32_t setting)
    {
        constexpr uint32_t kIsWished = 2, kAsk = 4;
        const uint32_t functions = Load32(setting);
        Store32(setting + 40, Load32(setting + 40) | kIsWished);
        CallIndirect(ctx, base, Load32(functions + kAsk), setting);
        return 1;
    }

    // Lays a stream over the bytes of a message {.., +8 its size, +12 its bytes}, so that single bits can be read
    void LayStreamOver(PPCContext& ctx, uint8_t* base, uint32_t stream, uint32_t message)
    {
        const uint32_t size = Load32(message + 8), bytes = Load32(message + 12);
        Store32(stream, bytes);
        Store32(stream + 4, bytes + size);
        Store32(stream + 8, size);
        Store32(stream + 12, 1);
        Call(ctx, base, bitstream_reset, stream, 0u);
    }

    namespace shared_values = h3::native::shared_values;
}

// The host gets a wish from a player: another player beside whom to come back after dying, or a switch that is on or off. It reads the
// message and notes the wish.
//   In:  r3 the message: +8 its size, +12 its bytes
//   Out: r3 = a leftover
// (name unconfirmed)
H3_REPLACE_INT(823AF9A8, player_receive_respawn_wish, {
    const uint32_t message = ctx.r3.u32;
    GuestFrame frame(ctx, base, 192);
    constexpr uint32_t kFriend = 760, kFriendHasChanged = 0x8000, kSwitches = 4, kSwitchHasChanged = 8192;
    const uint32_t stream = frame.Address(0);
    LayStreamOver(ctx, base, stream, message);
    Call(ctx, base, bitstream_reset, stream, 3u);
    // Four bits are the place among the 16 players. The game's full number has the count of uses in its upper half
    const auto PlayerAt = [&](uint32_t place)
    {
        const uint32_t players = TlsSlot(ctx, kPlayers);
        return place != kNone ? uint32_t(Load16(Load32(players + 68) + place * Load32(players + 36))) << 16 | place : kNone;
    };
    const uint32_t kind = Call(ctx, base, bitstream_read_bits, stream, 2u);
    const uint32_t place = Call(ctx, base, bitstream_read_bits, stream, 4u);
    const uint32_t asking = PlayerAt(place);
    if (IsBroken(stream))
        return place;
    // The first kind of wish: with whom to come back. It is sent with 1 added, so that -1 (nobody) becomes 0
    if (kind != 0)
    {
        const uint32_t friendPlace = Call(ctx, base, bitstream_read_bits, stream, 5u) - 1;
        const uint32_t companion = PlayerAt(friendPlace);
        Store32(TlsElement(ctx, kPlayers, asking, 880) + kFriend, companion);
        return Call(ctx, base, player_rules_changed, Signed16(asking), uint32_t(kFriendHasChanged));
    }
    // The second kind: the first one of the player's switches, on or off
    const uint32_t isOn = Call(ctx, base, bitstream_read_bool, stream);
    const uint32_t player = TlsElement(ctx, kPlayers, asking, 880), bits = Load32(player + kSwitches);
    if ((bits & 1) == (isOn & 0xFF))
        return isOn;
    Store32(player + kSwitches, True(isOn) ? bits | 1 : bits & ~1u);
    if (True(isOn))
        Call(ctx, base, game_engine_player_event_44, asking);
    return Call(ctx, base, player_rules_changed, Signed16(asking), uint32_t(kSwitchHasChanged));
})

// Gets a message that a player has come, gone, or changed something, and carries the change out.
//   In:  r3 the message: +8 its size, +12 its bytes
//   Out: r3 = what the called function leaves
// (name unconfirmed)
H3_REPLACE_INT(823AFCC0, player_change_receive, {
    enum What : uint32_t { kLeaves = 0, kGetsAnotherPlace = 1, kIsTakenOut = 2, kIsNew = 3, kHasAnotherLook = 4 };
    const uint32_t message = ctx.r3.u32;
    GuestFrame frame(ctx, base, 512);
    // {.., +8 how long it is, .., +20 (byte) 1: it was too short, +24 how many bits were read}
    const uint32_t reader = frame.Address(0);
    // An empty change {.., +12 what has happened, .., +40 how the player looks and what they have chosen (200 bytes), +240 72 bytes more, ..}
    const uint32_t change = frame.Address(160);
    Store32(change, 0);
    Call(ctx, base, memory_fill, change + 4, 0u, 308u);
    Call(ctx, base, memory_fill, change + 40, 0u, 200u);
    Call(ctx, base, memory_fill, change + 240, 0u, 72u);
    const uint32_t size = Load32(message + 8), bytes = Load32(message + 12);
    Store32(change + 276, kNone);
    Store32(change + 272, kNone);
    FillWords(change + 312, 0, 4);

    // Read the message
    Store32(reader + 8, size);
    Store32(reader, bytes);
    Store32(reader + 12, 1);
    Store32(reader + 4, bytes + size);
    Call(ctx, base, bitstream_reset, reader, 0u);
    Call(ctx, base, bitstream_reset, reader, 3u);
    const uint32_t wasRead = Call(ctx, base, bitstream_read_player_change, reader, change);
    // Only a message that was whole counts
    if (Load8(reader + 20) != 0 || int32_t(Load32(reader + 24)) > int32_t(Load32(reader + 8) << 3))
        return wasRead;
    switch (Load32(change + 12))
    {
    case kLeaves: return Call(ctx, base, player_apply_leave, change);
    case kGetsAnotherPlace: return Call(ctx, base, player_change_swap, change);
    case kIsTakenOut: return Call(ctx, base, player_apply_remove, change);
    case kIsNew: return Call(ctx, base, player_change_add, change);
    case kHasAnotherLook: return Call(ctx, base, player_apply_look, change);
    default: return wasRead;
    }
})

// The host gets the wish of a player who builds a level (Forge): make a thing, delete it, move it, or change its settings. Reads the
// message and carries it out.
//   In:  r3 the message: +8 its size, +12 its bytes
//   Out: r3 = a leftover
// (name unconfirmed)
H3_REPLACE_INT(823B01D0, forge_request_receive, {
    enum Wish : uint32_t { kPlaceNew, kDelete, kSwitch, kTakeHold, kLetGo, kThingSettings, kQuota, kMapNumber };
    constexpr uint32_t kBegin = 0, kReading = 3;  // for the reader
    const uint32_t message = ctx.r3.u32, size = Load32(message + 8), bytes = Load32(message + 12);
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 272);
    const double zero = Real(kZero);

    // Reads a message bit by bit {the bytes, their end, how many, 1, .., +20 (byte) something was wrong, +24 how many bits were read}
    const uint32_t reader = frame.Address(64);
    Store32(reader, bytes);
    Store32(reader + 4, bytes + size);
    Store32(reader + 8, size);
    Store32(reader + 12, 1);
    Call(ctx, base, bitstream_reset, reader, kBegin);
    Call(ctx, base, bitstream_reset, reader, kReading);
    // Read it from the message, each number with as many bits as it was written with
    const auto Read = [&](uint32_t bits) { return Call(ctx, base, bitstream_read_bits, reader, bits); };
    const auto ReadDefinition = [&] { return Call(ctx, base, tag_read_from_message, kTextObjectDefinitionIndex, reader); };

    // What the player wants. Which of these numbers there are depends on the kind of the wish
    const uint32_t place = frame.Address(24), speedAt = frame.Address(16), settings = frame.Address(40);
    uint32_t playerNumber = kNone, definition = 0, thing = 0, number = 0, largest = 0, smallest = 0;
    for (uint32_t i = 0; i < 12; i += 4)
        Store32(place + i, 0);
    Store32(speedAt, 0);
    // The settings of a thing {(2 bytes) bits, then six bytes, and 128 bits that depend on its kind}
    Store16(settings, 0);
    Store8(settings + 2, 12);
    Store8(settings + 3, 9);
    for (uint32_t i = 4; i < 8; ++i)
        Store8(settings + i, 0);
    for (uint32_t i = 8; i < 24; i += 4)
        StoreFloat(settings + i, zero);

    const uint32_t wish = Read(4);
    if (wish <= kMapNumber && wish != kLetGo)
        playerNumber = Read(5) - 1;
    switch (wish)
    {
    case kPlaceNew:
        definition = ReadDefinition();
        Call(ctx, base, bitstream_read_point, reader, place, 16u, 0u);
        break;
    case kDelete:
    case kTakeHold: thing = Read(32); break;
    case kLetGo:
    {
        thing = Read(32);
        // The speed comes as one byte, from 0 to 1
        const uint32_t step = Read(8);
        ctx.f1.f64 = zero;
        ctx.f2.f64 = Real(kOne);
        Call(ctx, base, real_dequantize, step, 0u, 0u, 8u, 0u);
        StoreFloat(speedAt, ctx.f1.f64);
        break;
    }
    case kThingSettings:
        thing = Read(16);
        Store16(settings, Read(16));
        for (const uint32_t at : {5u, 4u, 3u, 2u, 6u, 7u})
            Store8(settings + at, Read(8));
        Call(ctx, base, bitstream_read_raw, reader, settings + 8, 128u);
        break;
    case kQuota:
        definition = ReadDefinition();
        largest = Read(8) & 0xFF;
        smallest = Read(8) & 0xFF;
        break;
    case kMapNumber: number = Read(32); break;
    default: break;
    }
    // Was the message too short, or wrong?
    if (IsBroken(reader))
        return 0;

    // A thing can be let go for a player who isn't there any more. Everything else needs the player, and mostly the body
    if (wish == kLetGo)
    {
        ctx.f1.f64 = Real(speedAt);
        return Call(ctx, base, forge_let_go_of_index, thing, 0u, 0u);
    }
    const uint32_t player = playerNumber != kNone ? Call(ctx, base, player_from_index, playerNumber) : kNone;
    if (player == kNone || (wish != kMapNumber && Load32(TlsElement(ctx, kPlayers, player, 880) + 40) == kNone))
        return 0;
    switch (wish)
    {
    case kPlaceNew: return Call(ctx, base, forge_place_object, definition, player, place);
    case kDelete:
        // Only while the level is being built. Then the player no longer holds it
        if (!True(Call(ctx, base, forge_is_running)))
            return 0;
        Store32(TlsSlot(ctx, tls::kGameEngineGlobals) + ((player & 0xFFFF) + 0x3916) * 4, kNone);
        return Call(ctx, base, forge_delete_object, player, thing);
    case kSwitch: return Call(ctx, base, forge_player_change_mode, player);
    case kTakeHold: return Call(ctx, base, forge_player_take_hold, player, thing);
    case kThingSettings: return Call(ctx, base, forge_set_object_settings, player, thing, settings);
    case kQuota: return Call(ctx, base, forge_set_quota, player, definition, largest, smallest);
    default: return Call(ctx, base, forge_set_map_setting, player, number);
    }
})

// Gets a list with one bit for each shared thing, and deletes all things whose bit is set.
//   In:  r3 the message: +8 its size, +12 its bytes
H3_REPLACE_INT(823B07D0, simulation_entities_receive_deleted, {
    const uint32_t message = ctx.r3.u32;
    GuestFrame frame(ctx, base, 464);
    constexpr uint32_t kThings = 2048, kWords = kThings / 32, kEntryBytes = 16;
    const uint32_t stream = frame.Address(0), deleted = frame.Address(160);
    LayStreamOver(ctx, base, stream, message);
    Call(ctx, base, memory_fill, deleted, 0u, uint32_t(kWords * 4));
    Call(ctx, base, bitstream_reset, stream, 3u);
    for (uint32_t i = 0; i < kWords; ++i)
    {
        const uint32_t word = Call(ctx, base, bitstream_read_bits, stream, 32u);
        Store32(deleted + i * 4, word);
    }
    // Nothing is deleted if the message is damaged
    if (IsBroken(stream))
        return ctx.r3.u32;
    for (uint32_t place = 0; place < kThings; ++place)
    {
        if ((Load32(deleted + place / 32 * 4) & ShiftBit(place % 32)) == 0)
            continue;
        // An entry begins with the count of uses, which is the upper half of the thing's number
        const uint32_t entities = TlsSlot(ctx, tls::kNetworkEntities), uses = Load16(Load32(entities + 68) + place * kEntryBytes);
        Call(ctx, base, datum_delete, entities, uses << 16 | place);
    }
    return ctx.r3.u32;
})

// Looks for the first player of the host's console in the current session.
//   Out: r3 = its place in the list, or kNone
// (name unconfirmed)
H3_REPLACE_INT(823B0A50, session_get_host_peer, {
    // The list of players: one bit for each place that is used, and 312 bytes for each player {.., +12 the player's console}
    constexpr uint32_t kPlaces = 4556, kPlayers = 4560, kPlayerSize = 312, kMostPlayers = 16, kHostConsole = 48;
    constexpr uint32_t kFirstOpenState = 4, kFirstClosedState = 10;
    const uint32_t session = OpenSession(kPartySession), state = session != 0 ? Load32(session + 424440) : 0;
    if (state < kFirstOpenState || state >= kFirstClosedState)
        return kNone;
    const uint32_t host = Load32(session + kHostConsole);
    for (uint32_t player = 0; player < kMostPlayers; ++player)
        if ((Load32(session + kPlaces) & ShiftBit(player)) != 0 && Load32(session + kPlayers + player * kPlayerSize + 12) == host)
            return player;
    return kNone;
})

// Does nothing.
H3_REPLACE_INT(823B0B7C, unused_function_823b0b7c, {
    return ctx.r3.u32;
})

// Changes how many players may be in the lobby. The host does it at once, others ask the host.
//   In:  r3 limit: how many players
//   Out: r3 = 1 if it was done or asked for
H3_REPLACE_INT(823B0B80, session_set_player_limit, {
    constexpr uint32_t kSetting = 0x4F4C;  // two numbers; the limit is the second one
    const uint32_t limit = ctx.r3.u32;
    GuestFrame frame(ctx, base, 32);
    const uint32_t session = OpenSession(kPartySession), setting = session + kSetting;
    // Not fewer than there are already
    if (session == 0 || int32_t(limit) < int32_t(Load32(session + 4552)))
        return 0;
    // The host does it at once, others ask the host
    if (True(Call(ctx, base, session_is_established_host, setting)))
        return Call(ctx, base, shared_two_numbers_set_second, setting, limit);
    if (!True(Call(ctx, base, setting_may_be_asked_for, setting)))
        return 0;
    const uint32_t first = Load32(setting + 44);
    Store32(setting + 56, limit);
    Store32(setting + 52, first);
    return AskHost(ctx, base, setting);
})

// Changes who may join the lobby, such as everybody or only friends.
//   In:  r3 the choice
//   Out: r3 = 1, or 0 if there is no session
// (name unconfirmed)
H3_REPLACE_INT(823B0C68, session_choose_who_may_join, {
    const uint32_t choice = ctx.r3.u32;
    GuestFrame frame(ctx, base, 16);
    const uint32_t session = OpenSession(kPartySession);
    if (session == 0)
        return 0;
    Call(ctx, base, session_set_who_may_join, session, kNone, choice, kNone, kNone);
    return 1;
})

// Like session_get_membership, for the second session. Each place where an answer goes may be 0.
//   In:  r4 hostAt: gets which console leads
//        r10 playerCountAt: gets how many players there are
//        on the stack: (84) playerBitsAt: gets which ones, one bit for each; (92) playersAt: gets where their records are
//   Out: r3 = 1 or 0
// (name unconfirmed)
H3_REPLACE_INT(823B0E20, other_session_get_membership, {
    // This function has more arguments than there are registers for them; the last two lie on the caller's stack
    const uint32_t playersAt = Load32(ctx.r1.u32 + 92);
    const uint32_t playerBitsAt = Load32(ctx.r1.u32 + 84);
    const uint32_t hostAt = ctx.r4.u32, playerCountAt = ctx.r10.u32;
    GuestFrame frame(ctx, base, 32);
    const uint32_t session = OpenSession(kThirdSession);
    if (session == 0)
        return 0;
    Store32(frame.Address(4), playerCountAt);
    Store32(frame.Address(20), playersAt);
    Store32(frame.Address(12), playerBitsAt);
    return Call(ctx, base, session_get_membership, session, 0u, hostAt, 0u, 0u, 0u, 0u, 0u);
})

// Says whether this console leads the current session, and the session is of the kind in which a lobby can be changed.
//   Out: r3 = 1 or 0
// (name unconfirmed)
H3_REPLACE_INT(823B0ED8, session_is_led_by_this_console, {
    const uint32_t session = OpenSession(kPartySession);
    if (session == 0)
        return 0;
    // {.., +40 the version of the list of members, or NONE if they aren't known yet, +44 the place of the leader, .., +19092 the place of this
    // console, .., +20272 bits of "session-mode" (1 it is known), .., +20280 the mode, .., +424440 the state, ..}
    constexpr uint32_t kFirstStateInside = 4, kEndOfStatesInside = 10, kIsKnown = 1, kInLobby = 1;
    const uint32_t state = Load32(session + 424440);
    if (state < kFirstStateInside || state >= kEndOfStatesInside)
        return 0;
    if (Load32(session + 40) == kNone || Load32(session + 44) != Load32(session + 19092))
        return 0;
    return (Load32(session + 20272) & kIsKnown) != 0 && Load32(session + 20280) == kInLobby ? 1 : 0;
})

// Gives the map that is chosen in the lobby.
//   In:  r3 campaignAt: gets the number of the campaign, or kNone
//        r4 mapAt: gets the number of the map, or kNone
//        r5 path: gets the path of the map (128 bytes)
//   Out: r3 = a leftover
H3_REPLACE_INT(823B11C0, session_get_map_choice, {
    const uint32_t campaignAt = ctx.r3.u32, mapAt = ctx.r4.u32, path = ctx.r5.u32;
    GuestFrame frame(ctx, base, 32);
    // "No map" is the answer as long as nothing better is found
    Store8(path, 0);
    Store32(campaignAt, kNone);
    Store32(mapAt, kNone);
    const uint32_t session = OpenSession(kPartySession);
    // The setting "map": bit 0 says that one is chosen. Then come the campaign, the map, and its path
    if (session == 0 || (Load32(session + 20528) & 1) == 0)
        return campaignAt;
    const uint32_t choice = session + 20532;
    Store32(campaignAt, Load32(choice));
    Store32(mapAt, Load32(choice + 4));
    // 128 bytes at most, always with an end mark
    Call(ctx, base, csstrncpy, path, choice + 8, 128u);
    Store8(path + 127, 0);
    return path;
})

// Chooses a map for the lobby. A countdown to the start of the match is stopped.
//   In:  r3 campaign: the number of the campaign
//        r4 map: the number of the map
//        r5 path: the path of the map
//   Out: r3 = 1 if it was done
H3_REPLACE_INT(823B1298, session_choose_map, {
    const uint32_t campaign = ctx.r3.u32, map = ctx.r4.u32, path = ctx.r5.u32;
    GuestFrame frame(ctx, base, 304);
    const uint32_t isLeader = Call(ctx, base, session_is_led_by_this_console);
    if (!True(isLeader))
        return 0;
    const uint32_t session = OpenSession(kPartySession);
    // Begin with everything 0
    // The choice as it is kept: {campaign, map, +8 the path}
    Call(ctx, base, memory_fill, frame.Address(0), 0u, 256u);
    Store32(frame.Address(0), campaign);
    Store32(frame.Address(4), map);
    Call(ctx, base, csstrncpy, frame.Address(8), path, 128u);
    Store8(frame.Address(135), 0);
    const uint32_t wasSet = Call(ctx, base, map_choice_set_or_ask, session + 0x5008, frame.Address(0));
    // Stop the countdown, because the players must see the new map first
    if (!True(wasSet))
        return 0;
    const uint32_t wasChanged = Call(ctx, base, countdown_set_or_ask, session + 0x65784, 0u, 0u, 0u, 0u);
    if (True(wasChanged))
        return 1;
    return 0;
})

// Changes the kind of the lobby: campaign, matchmaking, a game of one's own, Forge, or theater.
//   In:  r3 the kind
//   Out: r3 = 1 if it was done or asked for
// (name unconfirmed)
H3_REPLACE_INT(823B1390, session_choose_lobby_kind, {
    constexpr uint32_t kSetting = 0x4FD4;
    const uint32_t choice = ctx.r3.u32;
    GuestFrame frame(ctx, base, 32);
    if (!True(Call(ctx, base, session_is_led_by_this_console)))
        return 0;
    const uint32_t session = OpenSession(kPartySession), setting = session + kSetting;
    if (session == 0)
        return 0;
    // The host does it at once, others ask the host
    if (True(Call(ctx, base, session_is_established_host, setting)))
        return Call(ctx, base, shared_screen_set_all, setting, choice);
    if (!True(Call(ctx, base, setting_may_be_asked_for, setting)))
        return 0;
    Store32(setting + 48, choice);
    return AskHost(ctx, base, setting);
})

// Chooses a changed level (from Forge) for the lobby, or takes the choice back.
//   In:  r3 variant: the changed level (57,488 bytes), or 0
//   Out: r3 = 1 if it was done or asked for
H3_REPLACE_INT(823B1480, session_choose_map_variant, {
    // Places in a session: the setting "map-variant", and in it the wish for another one
    constexpr uint32_t kSetting = 0xB050, kIsWished = 102680, kWished = 0x19120, kVariantSize = 0xE090;
    const uint32_t variant = ctx.r3.u32;
    GuestFrame frame(ctx, base, 32);
    if (!True(Call(ctx, base, session_is_led_by_this_console)))
        return 0;
    const uint32_t session = OpenSession(kPartySession), setting = session + kSetting;
    // The host does it at once, others ask the host
    if (True(Call(ctx, base, session_is_established_host, setting)))
        return Call(ctx, base, shared_changed_map_set_all, setting, variant);
    if (!True(Call(ctx, base, setting_may_be_asked_for, setting)))
        return 0;
    Store8(session + kIsWished, variant != 0 ? 1 : 0);
    if (variant == 0)
        Call(ctx, base, memory_fill, session + kWished, 0u, kVariantSize);
    else
        Call(ctx, base, memory_copy, session + kWished, variant, kVariantSize);
    return AskHost(ctx, base, setting);
})

// Chooses the rules of the match for the lobby, or takes the choice back.
//   In:  r3 the rules, or 0
//   Out: r3 = 1 if all was done
H3_REPLACE_INT(823B15A0, session_choose_rules, {
    // Places in a session: the setting "game-variant" and the wish in it, "simulation-protocol", and the countdown
    constexpr uint32_t kSetting = 0x7AE8, kIsWished = 32124, kWished = 0x7D80, kRulesSize = 612, kProtocolSetting = 0x7924, kCountdown = 0x65784;
    // How the consoles work together in the match: not at all, all calculate the same, or the host calculates for all
    enum { kAlone = 0, kSynchronous = 1, kDistributed = 2 };
    const uint32_t rules = ctx.r3.u32;
    GuestFrame frame(ctx, base, 64);
    if (!True(Call(ctx, base, session_is_led_by_this_console)))
        return 0;
    const uint32_t session = OpenSession(kPartySession), setting = session + kSetting, protocol = frame.Address(0);
    Store32(protocol, Load32(session + 24) == 0 ? kAlone : rules != 0 ? kDistributed : kSynchronous);
    // The host sets the rules, others ask the host
    const auto SetRules = [&] {
        if (True(Call(ctx, base, session_is_established_host, setting)))
            return Call(ctx, base, shared_match_rules_set, setting, rules);
        if (!True(Call(ctx, base, setting_may_be_asked_for, setting)))
            return 0u;
        Store8(session + kIsWished, rules != 0 ? 1 : 0);
        if (rules != 0)
            Call(ctx, base, game_rules_copy, session + kWished, rules);
        else
            Call(ctx, base, memory_fill, session + kWished, 0u, kRulesSize);
        return AskHost(ctx, base, setting);
    };
    // Then also how the consoles work together, and at last stop the countdown: the players must see the new rules first
    const bool isDone = True(SetRules()) && True(Call(ctx, base, number_choice_set_or_ask, session + kProtocolSetting, protocol))
        && True(Call(ctx, base, countdown_set_or_ask, session + kCountdown, 0u, 0u, 0u, 0u));
    return isDone ? 1 : 0;
})

// Chooses a film to look at for the lobby.
//   In:  r3 campaign: which campaign the film shows, or -1
//        r4 map: which level
//        r5 options: how the match was set up (63,504 bytes)
//   Out: r3 = 1 if it was done or asked for
// (name unconfirmed)
H3_REPLACE_INT(823B1850, session_choose_film, {
    const uint32_t campaign = ctx.r3.u32, map = ctx.r4.u32, options = ctx.r5.u32;
    GuestFrame frame(ctx, base, 48);
    constexpr uint32_t kSetting = 0x35678, kWished = 63560, kOptionBytes = 0xF810;  // "saved-film-game-options"
    if (!True(Call(ctx, base, session_is_led_by_this_console)))
        return 0;
    const uint32_t session = OpenSession(kPartySession), setting = session + kSetting;
    // The host sets it at once. Others put it into the wish and let the setting ask the host
    if (True(Call(ctx, base, session_is_established_host, setting)))
        return Call(ctx, base, shared_match_settings_set, setting, campaign, map, options);
    if (!True(Call(ctx, base, setting_may_be_asked_for, setting)))
        return 0;
    Store32(setting + kWished, campaign);
    Store32(setting + kWished + 4, map);
    Call(ctx, base, memory_copy, setting + kWished + 8, options, kOptionBytes);
    return AskHost(ctx, base, setting);
})

// Gives the difficulty of the campaign that is chosen in the lobby; 1 (normal) if there is no lobby or nothing was chosen.
//   Out: r3 = the difficulty, 0 to 3
// (name unconfirmed)
H3_REPLACE_INT(823B1970, session_get_difficulty, {
    const uint32_t session = OpenSession(kPartySession);
    if (session == 0)
        return 1;
    // The setting "campaign-difficulty": bit 1 says that it has a value
    if ((Load32(session + 31104) & 1) == 0)
        return 1;
    const uint32_t difficulty = session + 0x7984;
    if (difficulty == 0)
        return 1;
    return Load32(session + 31108);
})

// Tells for whom the lobby is open.
//   Out: r3 = 0 for all, 1 for friends, 2 by invitation only, 3 if nobody can join now
// (name unconfirmed)
H3_REPLACE_INT(823B1FF8, session_get_openness, {
    GuestFrame frame(ctx, base, 16);
    // The setting "privacy-mode" has a reason why nobody can join, whatever the players chose
    const uint32_t isClosed = Call(ctx, base, session_is_closed);
    if (True(isClosed))
        return 3;
    const uint32_t privacy = Call(ctx, base, session_get_privacy);
    // Any other number than 1 and 2 counts as 0
    if (privacy == 2)
        return privacy;
    return ((privacy - 1) == 0 ? 1u : 0u);
})

// Makes the console of another player the leader of the lobby. Only the leader may do it.
//   In:  r3 player: the player's place in the lobby
//   Out: r3 = 1 if it was done or asked for
H3_REPLACE_INT(823B21E0, session_give_lead_to_player, {
    const uint32_t player = ctx.r3.u32;
    GuestFrame frame(ctx, base, 80);
    const uint32_t session = OpenSession(kPartySession);
    if (session == 0)
        return 0;
    // Two of the answers go through the stack: which players there are (one bit each), and where their records lie
    Store32(frame.Address(4), frame.Address(24));
    Store32(frame.Address(12), frame.Address(28));
    const uint32_t isKnown = Call(ctx, base, current_session_get_membership, 0u, frame.Address(16), 0u, frame.Address(20), frame.Address(40),
        frame.Address(36), frame.Address(32), 0u);
    if (!True(isKnown))
        return 0;
    // Only the leader may do it, and the player must be there
    const uint32_t own = Load32(frame.Address(16)), leader = Load32(frame.Address(20)), playersThere = Load32(frame.Address(24));
    if (own != leader || (ShiftBit(player) & playersThere) == 0)
        return 0;
    // A console is made the leader, not a player: +12 of the player's record (312 bytes) says which one. This console leads already
    const uint32_t console = Load32(Load32(frame.Address(28)) + player * 312 + 12);
    if (console == own)
        return 0;
    return True(Call(ctx, base, session_give_lead_to_console, session, Load32(frame.Address(32)) + console * 280)) ? 1 : 0;
})

// Asks that the match ends and all go back to the lobby. Only the leader may do it.
//   Out: r3 = 1 if it was asked for
// (name unconfirmed)
H3_REPLACE_INT(823B22F0, session_ask_to_end_match, {
    GuestFrame frame(ctx, base, 32);
    constexpr uint32_t kMatchRuns = 3;
    const uint32_t session = OpenSession(kPartySession);
    if (session == 0 || Load32(kLifeCycleState) != kMatchRuns)
        return 0;
    // Without a version (+40) the members aren't known yet. +44 is the place of the leader, +19092 this console's own
    if (Load32(session + 40) == kNone || Load32(session + 44) != Load32(session + 19092))
        return 0;
    // The setting "end-game" becomes 1
    Store8(frame.Address(0), 1);
    return True(Call(ctx, base, session_setting_ask, session + 0x7A84, frame.Address(0))) ? 1 : 0;
})

// Throws a player out of the lobby.
//   In:  r3 player: the player's place in the lobby
//   Out: r3 = 1 if it was done
// (name unconfirmed)
H3_REPLACE_INT(823B23C8, session_remove_player, {
    const uint32_t player = ctx.r3.u32;
    GuestFrame frame(ctx, base, 80);
    const uint32_t session = OpenSession(kPartySession);
    if (session == 0)
        return 0;
    // Two of the answers go through the stack: which players there are (one bit each), and where their records lie
    Store32(frame.Address(4), frame.Address(24));
    Store32(frame.Address(12), frame.Address(28));
    const uint32_t isKnown = Call(ctx, base, current_session_get_membership, 0u, frame.Address(16), 0u, frame.Address(20), frame.Address(40),
        frame.Address(36), frame.Address(32), 0u);
    if (!True(isKnown))
        return 0;
    // Only the leader may do it, and the player must be there
    const uint32_t own = Load32(frame.Address(16)), leader = Load32(frame.Address(20)), playersThere = Load32(frame.Address(24));
    if (own != leader || (ShiftBit(player) & playersThere) == 0)
        return 0;
    // The player's whole console goes: +12 of the player's record (312 bytes) says which one. Nobody can throw out their own
    const uint32_t console = Load32(Load32(frame.Address(28)) + player * 312 + 12);
    if (console == own)
        return 0;
    return True(Call(ctx, base, session_throw_console_out, session, Load32(frame.Address(32)) + console * 280)) ? 1 : 0;
})

// Keeps the name and the description of what is played, for the reports to the other consoles.
//   In:  r3 the name, up to 15 letters of two bytes
//        r4 the description, up to 31 letters
// (name unconfirmed)
H3_REPLACE_INT(823B29E0, session_name_set, {
    const uint32_t name = ctx.r3.u32, description = ctx.r4.u32;
    constexpr uint32_t kNameLetters = 16, kTextLetters = 32;
    // 0 ends a text. There is always an end mark, also when it is too long
    const auto Keep = [&](uint32_t to, uint32_t from, uint32_t letters)
    {
        for (uint32_t i = 0; i < letters; ++i)
        {
            const uint32_t letter = Load16(from + i * 2);
            Store16(to + i * 2, letter);
            if (letter == 0)
                break;
        }
        Store16(to + (letters - 1) * 2, 0);
    };
    // Up to 15 and 31 letters
    Keep(kReportName, name, kNameLetters);
    Keep(kReportText, description, kTextLetters);
    return name;
})

// Forgets what is known about a user of this console. In a version of the game that isn't the full one, the game itself ends when it was a
// user in the network who isn't only somebody's guest.
//   In:  r3 user: which user
//   Out: r3 = where the facts are
// (name unconfirmed)
H3_REPLACE_INT(823B2AD0, user_clear_state, {
    const uint32_t user = ctx.r3.u32;
    GuestFrame frame(ctx, base, 16);
    constexpr uint32_t kUserBytes = 392, kIsThere = 1, kMadeForNetwork = 9, kGuestBits = 0xC0;
    const uint32_t offset = user * kUserBytes, state = kUserStates + offset;
    // Only in a certain kind of test version: does somebody leave who plays over the network?
    const bool endsWithUser = True(Call(ctx, base, test_version_lacks_campaign)) && !True(Call(ctx, base, test_version_has_few_levels));
    if (endsWithUser && Load32(state) == kIsThere && Load8(kUserIsInNetwork + offset) != 0)
    {
        // The highest bits of an account's number say what kind of account it is
        const uint32_t account = Load16(kUserAccounts + offset);
        const bool isGuest = (account & 0xF) == kMadeForNetwork && (account & kGuestBits) != 0;
        if (!isGuest)
        {
            Call(ctx, base, graphics_chip_take);
            // Without the name of a program this starts the console's own menu, so the game is over
            Call(ctx, base, XLaunchNewImage, 0u, 0u);
        }
    }
    Call(ctx, base, memory_fill, state, 0u, kUserBytes);
    // No wish for a team
    Store32(kUserTeams + offset, kNone);
    return state;
})

// Starts or stops the lobby's countdown in the name of one user.
//   In:  r3 runs: 1 to let it run, 0 to stop it
//        r4 seconds: how many seconds
//        r5 stopReason: what stops it: 0 nothing, 1 a player
//        r6 user: which user
//   Out: r3 = 1 if it was done
H3_REPLACE_INT(823B2E38, countdown_set_for_user, {
    const uint32_t runs = ctx.r3.u32, seconds = ctx.r4.u32, stopReason = ctx.r5.u32, user = ctx.r6.u32;
    GuestFrame frame(ctx, base, 16);
    const uint32_t session = OpenSession(kPartySession);
    if (session == 0)
        return 0;
    // 4 to 9: this console is in the session
    const uint32_t state = Load32(session + 424440);
    if (state < 4 || state >= 10)
        return 0;
    // 392 bytes for each user; state 1 = somebody is there. The user's own number goes with the request
    const uint32_t offset = user * 392;
    if (Load32(kUserStates + offset) != 1)
        return 0;
    return True(Call(ctx, base, countdown_set_or_ask, session + 0x65784, runs, seconds, stopReason, kUserNumbers + offset)) ? 1 : 0;
})

// Sets the map of the lobby. The host does it at once, others ask the host.
//   In:  r3 the setting
//        r4 choice: the choice (256 bytes)
//   Out: r3 = 1 if it was done or asked for
H3_REPLACE_INT(823B5898, map_choice_set_or_ask, {
    // The wish lies after the value itself
    constexpr uint32_t kWished = 300, kChoiceSize = 256;
    const uint32_t setting = ctx.r3.u32, choice = ctx.r4.u32;
    GuestFrame frame(ctx, base, 32);
    if (True(Call(ctx, base, session_is_established_host, setting)))
        return Call(ctx, base, map_choice_set, setting, choice);
    // Others put it into the wish and ask the host
    if (!True(Call(ctx, base, setting_may_be_asked_for, setting)))
        return 0;
    Call(ctx, base, memory_copy, setting + kWished, choice, kChoiceSize);
    return AskHost(ctx, base, setting);
})

// Sets a choice that is one number. The host does it at once, others ask the host.
//   In:  r3 the setting
//        r4 choice: where the number is
//   Out: r3 = 1 if it was done or asked for
H3_REPLACE_INT(823B5930, number_choice_set_or_ask, {
    const uint32_t setting = ctx.r3.u32, choice = ctx.r4.u32;
    GuestFrame frame(ctx, base, 32);
    if (True(Call(ctx, base, session_is_established_host, setting)))
        return Call(ctx, base, session_part_set_number, setting, choice);
    if (!True(Call(ctx, base, setting_may_be_asked_for, setting)))
        return 0;
    Store32(setting + 48, Load32(choice));
    return AskHost(ctx, base, setting);
})

// Sets a choice that is a number of two bytes. The host does it at once, others ask the host.
//   In:  r3 the setting
//        r4 choice: where the number is
//   Out: r3 = 1 if it was done or asked for
H3_REPLACE_INT(823B59C0, short_choice_set_or_ask, {
    const uint32_t setting = ctx.r3.u32, choice = ctx.r4.u32;
    GuestFrame frame(ctx, base, 32);
    if (True(Call(ctx, base, session_is_established_host, setting)))
        return Call(ctx, base, short_choice_set, setting, choice);
    if (!True(Call(ctx, base, setting_may_be_asked_for, setting)))
        return 0;
    Store16(setting + 46, Load16(choice));
    return AskHost(ctx, base, setting);
})

// The host sets the map. If it is another one than before, all consoles must be told again.
//   In:  r3 the setting: see game/shared_values.h; the choice is at +44
//        r4 choice: the choice (256 bytes)
//   Out: r3 = 1, or 0 if this console isn't the host
H3_REPLACE_INT(823B5A50, map_choice_set, {
    const uint32_t setting = ctx.r3.u32, choice = ctx.r4.u32;
    constexpr uint32_t kChoice = 44, kChoiceBytes = 256;
    GuestFrame frame(ctx, base, 32);
    if (!True(Call(ctx, base, session_is_established_host, setting)))
        return 0;
    return shared_values::Set(ctx, base, setting, kChoice, choice, kChoiceBytes);
})

// The host sets a choice of two bytes. If it is another one than before, all consoles must be told again.
//   In:  r3 the setting: +24 one byte for each console that has it already, +44 the choice
//        r4 choice: where the number is
//   Out: r3 = 1, or 0 if this console isn't the host
H3_REPLACE_INT(823B5B20, short_choice_set, {
    const uint32_t setting = ctx.r3.u32, choice = ctx.r4.u32;
    GuestFrame frame(ctx, base, 32);
    if (!True(Call(ctx, base, session_is_established_host, setting)))
        return 0;
    // Is it set already (bit 0 of +40), and the same?
    const uint32_t bits = Load32(setting + 40);
    if (Load16(setting + 44) == Load16(choice) && (bits & 1) != 0)
        return 1;
    // Note that no console has it yet
    Store16(setting + 44, Load16(choice));
    Store32(setting + 40, bits | 1);
    SetToZero(setting + 24, 16);
    // The setting's first function: it has changed
    CallMethod(ctx, base, setting, 0);
    return 1;
})

// The host sets the film that is shown (536 bytes). If it is another one than before, all consoles must be told again.
//   In:  r3 the setting: see game/shared_values.h; the choice is at +44
//        r4 the choice
//   Out: r3 = 1, or 0 if this console isn't the host
H3_REPLACE_INT(823B5CC0, film_choice_set, {
    const uint32_t setting = ctx.r3.u32, choice = ctx.r4.u32;
    constexpr uint32_t kChoice = 44, kChoiceBytes = 536;
    GuestFrame frame(ctx, base, 32);
    if (!True(Call(ctx, base, session_is_established_host, setting)))
        return 0;
    return shared_values::Set(ctx, base, setting, kChoice, choice, kChoiceBytes);
})

// The host sets a choice of two numbers. If they are others than before, all consoles must be told again.
//   In:  r3 the setting: see game/shared_values.h; the choice is at +44
//        r4 choice: the two numbers
//   Out: r3 = 1, or 0 if this console isn't the host
H3_REPLACE_INT(823B5D90, two_numbers_choice_set, {
    const uint32_t setting = ctx.r3.u32, choice = ctx.r4.u32;
    constexpr uint32_t kChoice = 44, kChoiceBytes = 8;
    GuestFrame frame(ctx, base, 32);
    if (!True(Call(ctx, base, session_is_established_host, setting)))
        return 0;
    if (!shared_values::IsNew(setting, kChoice, choice, kChoiceBytes))
        return 1;
    // Keep it, and note that no console has it yet. The value's first function hears of the change
    Copy(setting + kChoice, choice, kChoiceBytes);
    shared_values::NoteNewValue(setting);
    CallMethod(ctx, base, setting, 0);
    return 1;
})

// The host sets a choice of 64 bytes. If it is another one than before, all consoles must be told again.
//   In:  r3 the setting: see game/shared_values.h; the choice is at +44
//        r4 the choice
//   Out: r3 = 1, or 0 if this console isn't the host
H3_REPLACE_INT(823B5E68, name_choice_set, {
    const uint32_t setting = ctx.r3.u32, choice = ctx.r4.u32;
    constexpr uint32_t kChoice = 44, kChoiceBytes = 64;
    GuestFrame frame(ctx, base, 32);
    if (!True(Call(ctx, base, session_is_established_host, setting)))
        return 0;
    return shared_values::Set(ctx, base, setting, kChoice, choice, kChoiceBytes);
})

// Says whether the part of a connection for answers has something to send, and how much room it needs.
//   In:  r3 the part: +4 and +5 whether it is used
//        r4 bitsAt: gets the room it needs (11 bits), or 0
//   Out: r3 = 1 or 0
// (name unconfirmed)
H3_REPLACE_INT(823B5F38, answers_must_be_sent, {
    const uint32_t part = ctx.r3.u32, bitsAt = ctx.r4.u32;
    if (Load8(part + 4) == 0)
        return 0;
    if (Load8(part + 5) == 0)
        return 0;
    // Nobody wants to know how much
    if (bitsAt == 0)
        return 1;
    Store32(bitsAt, 11);
    return 1;
})

// Says whether the part of a connection for kept messages has something to send, and how much room it needs.
//   In:  r3 the part: +4 and +5 whether it is used
//        r4 bitsAt: gets the room it needs (12 bits), or 0
//   Out: r3 = 1 or 0
// (name unconfirmed)
H3_REPLACE_INT(823B5F70, kept_messages_need_room, {
    const uint32_t part = ctx.r3.u32, bitsAt = ctx.r4.u32;
    if (Load8(part + 4) == 0)
        return 0;
    if (Load8(part + 5) == 0)
        return 0;
    // Nobody wants to know how much
    if (bitsAt == 0)
        return 1;
    Store32(bitsAt, 12);
    return 1;
})

// Takes a connection down: its kept messages are thrown away.
//   In:  r3 the connection
//   Out: r3 = a leftover
H3_REPLACE_INT(823B6140, connection_destroy, {
    const uint32_t connection = ctx.r3.u32;
    GuestFrame frame(ctx, base, 32);
    // The parts are taken down in the opposite order in which they were made
    Store32(connection + 2520, kAnswersFunctions);
    const uint32_t isUsed = Load8(connection + 2424);
    Store32(connection + 2420, kKeptMessagesFunctions);
    uint32_t left = connection;
    // Messages that wait to be sent again have memory of their own, which is given back
    if (isUsed != 0)
    {
        const uint32_t messages = connection + 2420;
        const uint32_t leftNow = Call(ctx, base, kept_messages_reset, messages);
        Store8(connection + 2424, 0);
        Store32(connection + 2432, 0);
        left = leftNow;
    }
    Store32(connection + 20, kPacketsFunctions);
    return left;
})

// Sets up a session at the start of the program: nothing is in it.
//   In:  r3 the session
H3_REPLACE_INT(823B61B8, session_construct, {
    const uint32_t session = ctx.r3.u32;
    constexpr uint32_t kMembers = 40, kToldMembers = 9560, kUsersAt = 19320, kUserSize = 232, kUserBytes = 200, kUsers = 4, kSharedValues = 20232;
    constexpr uint32_t kState = 424440;
    GuestFrame frame(ctx, base, 32);
    Store32(session, kSessionFunctions);
    // The list of the members, and the copy of what was told about it last
    Call(ctx, base, session_members_construct, session + kMembers);
    Call(ctx, base, session_members_construct, session + kToldMembers);
    // What is kept for each user of this console, and the 47 settings that all consoles of a session share
    for (uint32_t user = 0; user < kUsers; ++user)
        Call(ctx, base, memory_fill, session + kUsersAt + user * kUserSize, 0u, kUserBytes);
    Call(ctx, base, shared_values_construct, session + kSharedValues);
    SetToZero(session + 424428, 8);
    Call(ctx, base, memory_fill, session + 424240, 0u, 188u);
    SetToZero(session + 424232, 8);
    // No number, no connections, no kind, no state
    Store32(session + 20, 0);
    Store32(session + 4, 0);
    Store32(session + 24, kNone);
    Store32(session + kState, kNone);
    return session;
})

// Sets up the list of the consoles and players of a session: all places are free.
//   In:  r3 members: the list: 16 consoles of 280 bytes, then 16 players of 312 bytes
H3_REPLACE_INT(823B6290, session_members_construct, {
    const uint32_t members = ctx.r3.u32;
    GuestFrame frame(ctx, base, 48);
    // Of each console only the bits
    for (uint32_t i = 0; i < 16; ++i)
        Store32(members + 268 + i * 280, 0);
    // Of each player: the look (200 bytes), what follows it (72 bytes), and two numbers that aren't known
    for (uint32_t i = 0; i < 16; ++i)
    {
        const uint32_t player = members + 4552 + i * 312;
        Call(ctx, base, memory_fill, player, 0u, 200u);
        Call(ctx, base, memory_fill, player + 200, 0u, 72u);
        Store32(player + 236, kNone);
        Store32(player + 232, kNone);
    }
    return members;
})

// Sets up what is known about another console during a match: which things and events were sent to it, and what its players do.
//   In:  r3 view: the facts about the other console
H3_REPLACE_INT(823B6318, simulation_view_construct, {
    const uint32_t view = ctx.r3.u32;
    GuestFrame frame(ctx, base, 48);
    constexpr uint32_t kThings = 1024, kThingBytes = 16, kPlayerFacts = 0x5510, kPlayerBytes = 304;
    // Four parts, each with functions of its own; (byte) 0 = it isn't in use
    Store32(view + 4, kViewFunctions1);
    Store8(view + 8, 0);
    Store32(view + 48, kViewFunctions3);
    // What was told about each shared thing
    for (uint32_t i = 0; i < kThings; ++i)
        Store16(view + 88 + i * kThingBytes, 0);
    Store8(view + 56, 0);
    Store8(view + 16632, 0);
    Store32(view + 16624, kViewFunctions2);
    Store32(view + 16664, kViewFunctions4);
    Store8(view + 16672, 0);
    // What the other console knows about each player: the look (200 bytes), what follows it (72 bytes), and two numbers
    for (uint32_t i = 0; i < 16; ++i)
    {
        const uint32_t player = view + kPlayerFacts + i * kPlayerBytes;
        Call(ctx, base, memory_fill, player, 0u, 200u);
        Call(ctx, base, memory_fill, player + 200, 0u, 72u);
        Store32(player + 236, kNone);
        Store32(player + 232, kNone);
    }
    return view;
})

// Sets up all memory of the network code at the start of the program: 32 connections, 3 sessions, and the lists of found games.
H3_REPLACE_INT(823B63E0, network_memory_construct, {
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 64);
    constexpr uint32_t kCounterBytes = 216, kConnections = 32, kConnectionBytes = 4328, kUsers = 4, kSessions = 3, kSessionBytes = 0x68378;
    constexpr uint32_t kEntries = 16, kPlayers = 16, kPlayerBytes = 304, kPacketBytes = 1536;
    // Counts how much is sent {a sum, +4 another one, +8 a real number}
    const auto ClearCounter = [&](uint32_t counter)
    {
        SetToZero(counter, 8);
        StoreFloat(counter + 8, Real(kZero));
    };
    for (uint32_t i = 0; i < 4; ++i)
        ClearCounter(kCounter1 + i * kCounterBytes);
    // The links to the network aren't open yet (what their other values mean isn't known)
    Store8(kLinks, 0);
    SetToZero(kLinks + 4, 8);
    Store8(kLinks + 12, 0);
    SetToZero(kLinks + 16, 12);
    // What sends and receives single packets, with a stream {where it begins, +4 where it ends, +8 how large, +12 1} that fills a packet
    const uint32_t packet = kGate + 21, stream = kGate + 1584;
    Store32(kGate, kGateFunctions);
    Store32(stream + 12, 1);
    Store32(stream, packet);
    Store32(stream + 4, packet + kPacketBytes);
    Store32(stream + 8, kPacketBytes);
    Call(ctx, base, bitstream_reset, stream, 0u);
    SetToZero(kGate + 8, 12);
    Store8(kGate + 4, 0);
    // Nothing handles messages yet
    Store8(kMessageHandler, 0);
    for (uint32_t i = 0; i < kConnections; ++i)
    {
        // A connection, and its three counters for how much is sent and received
        const uint32_t connection = kAllConnections + 56 + i * kConnectionBytes;
        Call(ctx, base, connection_construct, connection);
        for (uint32_t j = 0; j < 3; ++j)
            ClearCounter(connection + 2868 + j * kCounterBytes);
        Store32(connection + 3488, 0);
        Store32(connection + 3760, 0);
    }
    // The counter for all connections together
    ClearCounter(kCounterOfAll);
    Store32(kAllConnections, 0);
    Store32(kAllConnections + 12, 0);
    // Four can use the connections {.., +4 their functions}: nobody does so far
    for (uint32_t i = 0; i < kUsers; ++i)
    {
        const uint32_t user = kAllConnections + 20 + i * 8;
        Store32(user, 0);
        Store32(user + 4, kNone);
    }
    for (uint32_t i = 0; i < kSessions; ++i)
        Call(ctx, base, session_construct, kAllSessions + i * kSessionBytes);
    // Two lists with 16 entries each; what they are for isn't known. -1 = the entry is free
    for (uint32_t i = 0; i < kEntries; ++i)
    {
        const uint32_t entry = kEntries160 - 8 + i * 160;
        FillWords(entry, kNone, 3);
        SetToZero(entry + 12, 8);
        Store32(entry + 28, 0);
        Store8(entry + 33, 0);
        Store8(entry + 32, 0);
    }
    for (uint32_t i = 0; i < kEntries; ++i)
    {
        const uint32_t entry = kEntries144 - 8 + i * 144;
        FillWords(entry, kNone, 2);
        Store32(entry + 8, 0);
        Store8(entry + 12, 0);
    }
    Store32(kValuesCount, 0);
    // What watches the shared things of a match, with 16 players {the look, +200 72 more bytes, +232 two numbers that aren't known}
    Store32(kTracker, kTrackerFunctions);
    for (uint32_t i = 0; i < kPlayers; ++i)
    {
        const uint32_t player = kTracker + 176 + i * kPlayerBytes;
        Call(ctx, base, memory_fill, player, 0u, 200u);
        Call(ctx, base, memory_fill, player + 200, 0u, 72u);
        FillWords(player + 232, kNone, 2);
    }
    SetToZero(kTracker + 4, 12);
    // The two lists for the events of a match are empty
    Store32(kEventTracker, kNone);
    Call(ctx, base, memory_fill, kEventEntries, 0u, 128u);
    Store32(kEventTracker2, kNone);
    Call(ctx, base, memory_fill, kEventEntries2, 0u, 256u);
    return kLinks;
})

// Takes all objects of the network code down at the end of the program: the 3 sessions, the 32 connections, and the parts behind them. They lie
// at fixed places, so no memory is given back; only their lists of functions are changed to those of the bare base class.
//   Out: r3 = a leftover, which nobody uses
H3_REPLACE_INT(823B66C0, network_memory_destroy, {
    constexpr uint32_t kSessions = 3, kSessionSize = 0x68378, kConnections = 32, kConnectionSize = 4328;
    GuestFrame frame(ctx, base, 32);
    Store32(kTracker, kTrackerFunctions);
    // From the last one to the first one. The two addresses are the ends of the lists
    for (uint32_t i = 1; i <= kSessions; ++i)
        Store32(kSessionsEnd - i * kSessionSize, kSessionFunctions);
    for (uint32_t i = 1; i <= kConnections; ++i)
        Call(ctx, base, connection_destroy, kConnectionsEnd - i * kConnectionSize);

    // The part that watches the connections: its owner must forget it
    const bool isUsed = Load8(kGate4) != 0;
    Store32(kGate, kGateFunctions);
    if (isUsed)
    {
        if (const uint32_t owner = Load32(kGate8); owner != 0)
        {
            Store32(owner + 24, 0);
            Store32(kGate8, 0);
        }
        Store32(kGate16, 0);
        Store32(kGate12, 0);
        Store8(kGate4, 0);
    }
    const uint32_t leftover = Call(ctx, base, network_ports_close, kLinks);
    Store32(kLinks24, 0);
    Store8(kLinks, 0);
    return leftover;
})

// Takes the memory with which the things that all consoles of a match share are sent, if this kind of program needs it: one block for what
// this console knows about the match (the world), and one for 15 views, one for each other console.
//   In:  r3 kind: the kind of program; 4, 5 and 6 don't need it
//   Out: r3 = a leftover, which nobody uses
H3_REPLACE_INT(823B6B48, simulation_memory_allocate, {
    constexpr uint32_t kWorldSize = 0xB0BC, kViewsSize = 0xAA350, kViewSize = 0xB588, kMostViews = 15, kThings = 1024;
    // Places in the world: 1,024 things of 4 bytes, and two records behind them
    constexpr uint32_t kThingsBegin = 68, kFirstRecord = 4248, kSecondRecord = 45224;
    const uint32_t kind = ctx.r3.u32;
    GuestFrame frame(ctx, base, 32);
    const bool isNeeded = kind != 4 && kind != 5 && kind != 6;
    Store8(kIsDistributed, isNeeded ? 1 : 0);
    if (!isNeeded)
        return kind;

    // The world: nothing is in use yet
    const uint32_t memory = Call(ctx, base, physical_memory_take_piece, 4u, 0u, kWorldSize, 0u);
    Store32(kSimulationWorldMemory, memory);
    Call(ctx, base, network_memory_count, kWorldSize, memory);
    if (const uint32_t world = Load32(kSimulationWorldMemory); world != 0)
    {
        for (uint32_t i = 0; i < kThings; ++i)
            Store8(world + kThingsBegin + i * 4, 0);
        // The first record has 3 words behind its mark, the second one 4
        Store8(world + kFirstRecord, 0);
        for (uint32_t at = 4; at <= 12; at += 4)
            Store32(world + kFirstRecord + at, 0);
        Store8(world + kSecondRecord, 0);
        for (uint32_t at = 4; at <= 16; at += 4)
            Store32(world + kSecondRecord + at, 0);
    }

    // The views: a table of the usual kind, which is filled later
    const uint32_t views = Call(ctx, base, physical_memory_take_piece, 4u, 0u, kViewsSize, 0u);
    Store32(kDistributedViews, views);
    Call(ctx, base, network_memory_count, kViewsSize, views);
    Call(ctx, base, data_initialize, Load32(kDistributedViews), kTextSimulationDistributedView, kMostViews, kViewSize, 0u, kCacheMemory);
    const uint32_t table = Load32(kDistributedViews);
    Store8(table + 41, 1);
    return Call(ctx, base, piece_store_reset, table);
})

// Gives the memory with which shared things are sent back.
H3_REPLACE_INT(823B6CB0, simulation_memory_free, {
    if (Load32(kSimulationWorldMemory) != 0)
        Store32(kSimulationWorldMemory, 0);
    const uint32_t list = Load32(kDistributedViews);
    Store8(kIsDistributed, 0);
    if (list == 0)
        return ctx.r3.u32;
    // This byte says that the list can be used
    Store8(list + 41, 0);
    Store32(kDistributedViews, 0);
    return ctx.r3.u32;
})

// Counts a block of memory that the network code has taken: the sum, the lowest and the highest address.
//   In:  r3 size: how many bytes
//        r4 block: where it is
H3_REPLACE_INT(823B6CF0, network_memory_count, {
    const uint32_t size = ctx.r3.u32, block = ctx.r4.u32;
    const uint32_t sum = Load32(kNetworkMemorySize);
    // The first block: its two ends are the lowest and the highest address
    if (sum == 0)
    {
        Store32(kNetworkMemoryBegin, block);
        const uint32_t end = size + block;
        Store32(kNetworkMemoryEnd, end);
        Store32(kNetworkMemorySize, sum + size);
        return ctx.r3.u32;
    }
    // Later ones can only make the range larger
    if (Load32(kNetworkMemoryBegin) > block)
        Store32(kNetworkMemoryBegin, block);
    const uint32_t end2 = size + block;
    if (Load32(kNetworkMemoryEnd) <= end2)
        Store32(kNetworkMemoryEnd, end2);
    Store32(kNetworkMemorySize, sum + size);
    return ctx.r3.u32;
})

// Takes a free place for the facts about another console, and sets it up.
//   In:  r3 viewAt: gets the place, or 0
//        r4 distributedAt: gets the place with more facts, or 0 if they aren't needed
//   Out: r3 = its number, or kNone
H3_REPLACE_INT(823B6D48, simulation_view_allocate, {
    constexpr uint32_t kViewSize = 184, kDistributedSize = 0xB588;
    const uint32_t viewAt = ctx.r3.u32, distributedAt = ctx.r4.u32;
    GuestFrame frame(ctx, base, 64);
    // The place of a number in one of the two lists {.., +68 where its entries begin}
    const auto EntryOf = [](uint32_t list, uint32_t number, uint32_t size) { return Load32(list + 68) + (number & 0xFFFF) * size; };
    const uint32_t views = Load32(kViews), number = Call(ctx, base, datum_new, views);
    uint32_t view = 0, distributed = 0;
    if (number != kNone)
    {
        view = EntryOf(views, number, kViewSize);
        if (view != 0)
        {
            // Nothing is known about the other console yet
            Store8(view + 72, 0);
            for (uint32_t i = 76; i < 120; i += 4)
                Store32(view + i, 0);
            Store8(view + 121, 0);
        }
        // Does every console calculate the match by itself? Then there is a second, larger entry with the same number
        if (Load8(kIsDistributed) != 0)
        {
            const uint32_t list = Load32(kDistributedViews), same = Call(ctx, base, datum_new_at_index, list, number);
            distributed = EntryOf(list, same, kDistributedSize);
            if (distributed != 0)
                Call(ctx, base, simulation_view_construct, distributed);
        }
    }
    Store32(viewAt, view);
    Store32(distributedAt, distributed);
    return number;
})

// Gives the name of a file without its folder, at most 16 letters.
//   In:  r3 reference: where the file is noted
//        r4 name: gets the name (17 bytes)
//   Out: r3 = the name
H3_REPLACE_INT(823B6E90, file_reference_get_short_name, {
    const uint32_t reference = ctx.r3.u32, name = ctx.r4.u32;
    GuestFrame frame(ctx, base, 272);
    Call(ctx, base, file_reference_get_path, Load32(reference), 4u, frame.Address(0));
    Call(ctx, base, csstrncpy, name, frame.Address(0), 17u);
    Store8(name + 16, 0);
    return name;
})
