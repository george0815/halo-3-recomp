// Functions for games over the network: packets between two consoles, the search for the makers' servers, what a session does with
// messages, and the set of values that all consoles of a session share.
//
// They call other functions of the game or change its memory, in the same order as the original.
// H3Native/README.md explains how to read these functions; names are guesses.

#include "cseries/random_seeds.h"
#include "cseries/bit_streams.h"
#include "game/open_sessions.h"
#include "objects/call_helpers.h"
#include "replace.h"
#include "types/variables_network.h"

#include <bit>
#include <cmath>
#include <cstdint>
#include <iterator>

H3_GAME_FUNCTION(820817B0, memory_copy_fast);
H3_GAME_FUNCTION(82082070, csstrncpy);
H3_GAME_FUNCTION(82126A50, channel_next_used);
H3_GAME_FUNCTION(8219A840, game_description_clear);
H3_GAME_FUNCTION(821CE428, bitstream_initialize);
H3_GAME_FUNCTION(821CE8D0, map_variant_construct);
H3_GAME_FUNCTION(8220E4E8, shared_queue_clear);
H3_GAME_FUNCTION(8220E7E8, system_task_let_run_alone);
H3_GAME_FUNCTION(82221228, bitstream_write_memory);
H3_GAME_FUNCTION(82221398, bitstream_write_bool);
H3_GAME_FUNCTION(82221480, bitstream_write_bits);
H3_GAME_FUNCTION(82221768, bitstream_read_bits);
H3_GAME_FUNCTION(822859E8, shared_heap_allocate);
H3_GAME_FUNCTION(82285AA0, shared_heap_free);
H3_GAME_FUNCTION(823A1600, session_is_host);
H3_GAME_FUNCTION(823A9298, text_print_16);
H3_GAME_FUNCTION(823C9C08, session_find_peer_of);
H3_GAME_FUNCTION(823C9C78, session_find_console_by_address);
H3_GAME_FUNCTION(823CE808, session_close);
H3_GAME_FUNCTION(823CE908, session_has_id);
H3_GAME_FUNCTION(823CFD40, session_join_was_refused);
H3_GAME_FUNCTION(823CFE00, session_console_has_left);
H3_GAME_FUNCTION(823D8C30, session_is_established_host);
H3_GAME_FUNCTION(823D8CA0, setting_may_be_asked_for);
H3_GAME_FUNCTION(823D9518, connections_find_by_channel);
H3_GAME_FUNCTION(823DD230, address_is_same);
H3_GAME_FUNCTION(823E5520, matchmaking_describe_match_while_gathering);
H3_GAME_FUNCTION(823E6408, matchmaking_describe_match_while_choosing);
H3_GAME_FUNCTION(823ED118, shared_join_data_set_as_host);
H3_GAME_FUNCTION(823EDC90, server_connections_close);
H3_GAME_FUNCTION(823EE030, channel_find_by_address);
H3_GAME_FUNCTION(823EE338, link_send_packet_now);
H3_GAME_FUNCTION(823EE6A8, packet_get_size_on_wire);
H3_GAME_FUNCTION(823EEC58, message_read_head);
H3_GAME_FUNCTION(823F8D68, session_parameters_take_requests);
H3_GAME_FUNCTION(823F93D0, shared_rules_construct);
H3_GAME_FUNCTION(823F9F38, shared_changed_map_construct);
H3_GAME_FUNCTION(823FB098, shared_film_settings_construct);
H3_GAME_FUNCTION(823FBDF8, shared_join_data_construct);
H3_GAME_FUNCTION(823FD0F0, participants_clear_all);
H3_GAME_FUNCTION(823FD158, shared_changed_map_clear_pieces);
H3_GAME_FUNCTION(823FD230, shared_film_settings_clear_pieces);
H3_GAME_FUNCTION(823FD310, sessions_find_by_id);
H3_GAME_FUNCTION(82417FC0, channel_begin_connecting);
H3_GAME_FUNCTION(82418148, channel_note_partner);
H3_GAME_FUNCTION(82418588, channel_close);
H3_GAME_FUNCTION(824186D8, channel_take_packet);
H3_GAME_FUNCTION(82418E00, channel_note_time);
H3_GAME_FUNCTION(8241EFE8, voice_packet_take);
H3_GAME_FUNCTION(8243C960, traffic_count_add);
H3_GAME_FUNCTION(824420B8, socket_send_to);
H3_GAME_FUNCTION(82582530, CloseHandle);
H3_GAME_FUNCTION(8258E090, memory_copy);
H3_GAME_FUNCTION(8258E5C0, memory_fill);  // memset
H3_GAME_FUNCTION(8259FBF8, XEnumerate);
H3_GAME_FUNCTION(82609A60, XNetUnregisterInAddr);
H3_GAME_FUNCTION(826BDE98, XTitleServerCreateEnumerator);

namespace
{
    using namespace h3::native::objects::call_helpers;
    using namespace h3::native::cseries::bit_streams;
    using namespace h3::native::vars;
    namespace objects = h3::native::objects;
    namespace ppc = h3::native::cseries::ppc;
    using namespace h3::native::cseries::random_seeds;
    using h3::native::Call;
    using h3::native::CallIndirect;
    using h3::native::GuestFrame;
    using h3::native::game::open_sessions::OpenSession;
    using objects::Load16;
    using objects::Load32;
    using objects::Load8;
    using objects::ShiftBit;

    // Places in the game's memory
    constexpr uint32_t kServerSearchName = 0x82045C48;  // "lsp search", the name of this piece of work
    constexpr uint32_t kGameBuild = 0x8279E200;  // which version of the game this is
    // 16 entries of 8 bytes for the servers in use: -4 whether it is used, +0 the address
    constexpr uint32_t kServerAddresses = 0x8280A310;  // 16 entries of 8 bytes: the address of a server; 4 bytes before it 1 if the system knows it

    // The types of the shared values. Each one is the address of a list of the game's functions for this type: how such a value is written into
    // a packet, read from it, compared and so on
    enum class SharedType : uint32_t
    {
        kStartStatus = 0x820462F8,
        kCountdown = 0x82046338,
        kParticipants = 0x82046380,
        kUiGameMode = 0x820463C0,
        kGameVariant = 0x82046400,
        kMapVariant = 0x820464A0,
        kHopperList = 0x82046588,
        kHopper = 0x820465C8,
        kRematch = 0x82046608,
        kFilmGame = 0x82046648,
        kJoinData = 0x82046730,
        kSessionMode = 0x82046770,
        kPrivacyMode = 0x820467B0,
        kMap = 0x820467F0,
        kLongNumber = 0x82046830,
        kShortNumber = 0x82046870,
        kYesOrNo = 0x820468B0,
        kNumber = 0x820468F0,
        kFilm = 0x82046930,
        kGameList = 0x82046970,
        kProgress = 0x820469B0,
        kSearchCriteria = 0x820469F0,
        kOutOfSync = 0x82046A30,
        kNumbersOf8Bytes = 0x82046A70,
        kLeader = 0x82046AB0
    };

    // One of the 47 values that all consoles of a session share. In the game's memory it looks like this: +0 the functions of its type, +4 its
    // number, +8 its name, +12 the session, +16 whether it gets its usual value when a session is made, +20 who may ask for a change, +24
    // a byte for each of the 16 consoles that says whether it has the newest value, +40 some switches (1 = there is a value), and then the
    // value itself and the wish for it, one after the other
    struct SharedValue
    {
        uint32_t place;                // where it lies in the set
        uint32_t number;               // its number in the messages between the consoles
        uint32_t name;                 // the address of its name; the text is in the comment
        bool isSetWithSession;         // whether it gets its usual value when a session is made
        uint32_t whoMayAsk;            // it seems: 0 nobody, 1 the leader or everybody, 2 a special case
        SharedType type;
        uint32_t size;                 // how many bytes the value has; 0 if a function of its own makes it
    };
    // All of them, in the order in which they lie in memory
    constexpr SharedValue kSharedValues[] = {
        {0x0, 1, 0x820456A8, true, 1, SharedType::kSessionMode, 12},  // "session-mode": what the session does at the moment
        {0x44, 0, 0x82045FA8, true, 1, SharedType::kNumbersOf8Bytes, 8},  // "session-size": how many players there may be
        {0x80, 2, 0x820456B8, true, 1, SharedType::kPrivacyMode, 16},  // "privacy-mode": who may join
        {0xCC, 3, 0x82045FB8, true, 1, SharedType::kUiGameMode, 4},  // "ui-game-mode": what the menus show as the kind of game
        {0x100, 7, 0x8203CF6C, false, 1, SharedType::kMap, 256},  // "map": the map
        {0x330, 8, 0x82045FC8, false, 0, SharedType::kParticipants, 4848},  // "initial-participants": who takes part at the start of the game
        {0x2940, 9, 0x8203BDC8, false, 0, SharedType::kLongNumber, 8},  // "game-instance": the number of the match
        {0x2980, 10, 0x8203BDD8, false, 0, SharedType::kNumber, 4},  // "random-seed": the number that all random numbers begin with
        {0x29B4, 11, 0x8203BDE4, false, 0, SharedType::kNumber, 4},  // "language": the language
        // "determinism-version": the version of the rules for a match that runs the same everywhere
        {0x29E8, 12, 0x8203BDF0, false, 0, SharedType::kNumber, 4},
        {0x2A1C, 13, 0x82045FE0, false, 1, SharedType::kNumber, 4},  // "simulation-protocol": the version of the network messages
        {0x2A50, 14, 0x8203BE04, false, 1, SharedType::kNumber, 4},  // "campaign-difficulty": the difficulty of the campaign
        {0x2A84, 15, 0x8203BE50, false, 1, SharedType::kNumber, 4},  // "campaign-active-primary-skulls": the skulls that make the campaign harder
        {0x2AB8, 16, 0x8203BE70, false, 1, SharedType::kNumber, 4},  // "campaign-active-secondary-skulls": the other skulls
        {0x2AEC, 17, 0x8203BE34, false, 1, SharedType::kShortNumber, 2},  // "campaign-metagame-scoring": how points are counted in the campaign
        {0x2B1C, 18, 0x8204629C, false, 1, SharedType::kShortNumber, 2},  // "campaign-insertion_point": where in the campaign it begins
        {0x2B4C, 5, 0x82045FF4, false, 1, SharedType::kYesOrNo, 1},  // "ui-state": what the menus are doing
        {0x2B7C, 6, 0x82046000, false, 1, SharedType::kYesOrNo, 1},  // "end-game": whether the game shall end
        {0x2BAC, 4, 0x8204600C, false, 1, SharedType::kNumber, 4},  // "start-mode": how the game is started
        {0x2BE0, 19, 0x82046018, false, 1, SharedType::kGameVariant, 0},  // "game-variant": the rules of the game
        {0x6148, 20, 0x82046028, false, 1, SharedType::kMapVariant, 0},  // "map-variant": the changed map
        {0x30310, 21, 0x82046034, false, 1, SharedType::kFilm, 536},  // "saved-film": the saved film
        {0x30770, 22, 0x82046040, false, 0, SharedType::kFilmGame, 0},  // "saved-film-game-options": the settings of the game that the film shows
        {0x60838, 23, 0x82046058, false, 0, SharedType::kStartStatus, 12},  // "game-start-status": how far the start of the game has come
        {0x6087C, 24, 0x8204606C, false, 2, SharedType::kCountdown, 24},  // "countdown-timer": the seconds until the start
        {0x608D8, 25, 0x8204607C, false, 0, SharedType::kNumber, 4},  // "voice-repeater": who passes on the voices
        {0x60910, 26, 0x8204608C, false, 1, SharedType::kJoinData, 0},  // "requested-remote-join-data": the wish to join another session together
        {0x60A10, 27, 0x820460A8, false, 0, SharedType::kJoinData, 0},  // "remote-join-data": what is needed to join another session
        // "matchmaking-arbitration-nonce": the number that the players sign the match with
        {0x60B10, 28, 0x820460BC, false, 0, SharedType::kLongNumber, 8},
        // "matchmaking-hopper-list": the list of the kinds of ranked and social games
        {0x60B50, 29, 0x820460DC, false, 0, SharedType::kHopperList, 1700},
        {0x618C4, 30, 0x820460F4, false, 0, SharedType::kGameList, 432},  // "matchmaking-game-list": the list of the games in one of them
        {0x61C50, 31, 0x8204610C, false, 1, SharedType::kShortNumber, 2},  // "matchmaking-requested-hopper": the kind of game that the leader wants
        {0x61C80, 32, 0x8204612C, false, 0, SharedType::kHopper, 76},  // "matchmaking-hopper": the kind of game that has been chosen
        {0x61D44, 33, 0x820462B8, false, 1, SharedType::kYesOrNo, 1},  // "matchmaking-abort-requested": whether the search shall be broken off
        {0x61D74, 34, 0x82046154, false, 1, SharedType::kNumber, 4},  // "matchmaking-search-preference": what matters most in the search
        {0x61DA8, 35, 0x82046174, false, 0, SharedType::kProgress, 32},  // "matchmaking-progress": how far the search has come
        // "matchmaking-progress-search-criteria": what is searched for at the moment
        {0x61E14, 36, 0x8204618C, false, 0, SharedType::kSearchCriteria, 36},
        // "matchmaking-assembly-peer-evict-mask": which consoles are thrown out while the match is put together
        {0x61E88, 37, 0x820461B4, false, 0, SharedType::kNumber, 4},
        {0x61EBC, 38, 0x820461DC, false, 2, SharedType::kRematch, 1156},  // "matchmaking-rematch-data": for playing against the same ones again
        // "matchmaking-hopper-statistics": how many players are in each kind of game
        {0x627F0, 39, 0x820462D4, false, 0, SharedType::kNumbersOf8Bytes, 8},
        {0x6282C, 40, 0x82046210, false, 0, SharedType::kNumber, 4},  // "matchmaking-tip": the tip that is shown while searching
        // "matchmaking-suppress-progress": whether the progress is kept from the players
        {0x62860, 41, 0x82046220, false, 0, SharedType::kYesOrNo, 1},
        // "synchronous-out-of-sync": whether the match runs differently on the consoles
        {0x62890, 42, 0x82046240, false, 2, SharedType::kOutOfSync, 2},
        {0x628C0, 43, 0x82046258, false, 0, SharedType::kStartStatus, 12},  // "matchmaking-messaging": the notices about the search
        {0x62904, 44, 0x82045C34, false, 0, SharedType::kNumber, 4},  // "host-frame-quality": how well the host keeps up
        // "request-campaign-quit": whether somebody wants to leave the campaign
        {0x62938, 45, 0x82046270, false, 2, SharedType::kNumbersOf8Bytes, 8},
        {0x62974, 46, 0x82046288, false, 1, SharedType::kLeader, 64}  // "leader-properties": what is known about the leader
    };
    static_assert(std::size(kSharedValues) == 47);
}

// Fills in what this console tells others about its game: the version, and what the session is doing.
//   In:  r4 announcement: what is sent, filled in here
//   Out: r3 = 1 if there is a game to tell about
// (name unconfirmed)
H3_REPLACE_INT(823ECF90, game_announcement_fill, {
    const uint32_t announcement = ctx.r4.u32;
    GuestFrame frame(ctx, base, 16);
    constexpr uint32_t kFindAndAssemble = 10, kAssemble = 11;
    // Which kind of message, and which version of the game: 11855
    Store16(announcement, 7);
    Store16(announcement + 2, 0);
    Store32(announcement + 4, 5);
    Store32(announcement + 8, 11855);
    Store32(announcement + 12, Load32(kGameBuild));
    Store32(announcement + 16, 2);
    // Only while the network is ready
    if (OpenSession(kThirdSession) == 0)
        return 0;
    // Two states have something to tell, each in its own way
    const uint32_t details = announcement + 4848, state = Load32(kLifeCycleState);
    uint32_t isFilled = 0;
    if (state == kFindAndAssemble)
        isFilled = Call(ctx, base, matchmaking_describe_match_while_gathering, kStateFindAndAssemble, details);
    else if (state == kAssemble)
        isFilled = Call(ctx, base, matchmaking_describe_match_while_choosing, kStateAssembleMatch, details);
    return True(isFilled) ? 1 : 0;
})

// Changes what a console needs to join another session. The host sets it at once; the others keep it as a wish and send that to the
// host.
//   In:  r3 shared: the shared value (+40 its flags: 1 set, 2 asked for; +152 the wish)
//        r4 newValue: 104 bytes
//   Out: r3 = 1 if it worked
// (name unconfirmed)
H3_REPLACE_INT(823ED080, shared_join_data_ask, {
    const uint32_t shared = ctx.r3.u32, newValue = ctx.r4.u32;
    GuestFrame frame(ctx, base, 32);
    const uint32_t isEstablishedHost = Call(ctx, base, session_is_established_host, shared);
    if (True(isEstablishedHost))
        return Call(ctx, base, shared_join_data_set_as_host, shared, newValue);
    // Not the host: keep it as a wish, and tell the value that there is one
    const uint32_t mayAsk = Call(ctx, base, setting_may_be_asked_for, shared);
    if (!True(mayAsk))
        return 0;
    Call(ctx, base, memory_copy, shared + 152, newValue, 104u);
    // Its second function is for a new wish: it takes care that the host hears of it
    const uint32_t functions = Load32(shared);
    const uint32_t wishFunction = Load32(functions + 4);
    Store32(shared + 40, Load32(shared + 40) | 2);
    CallIndirect(ctx, base, wishFunction, shared);
    return 1;
})

// Sets what a console needs to join another session. Only the host may do that.
//   In:  r3 shared: the shared value (+24 which consoles have it, +40 its flags: 1 set, 2 asked for)
//        r4 newValue: 104 bytes
//   Out: r3 = 1 if this console is the host
// (name unconfirmed)
H3_REPLACE_INT(823ED118, shared_join_data_set_as_host, {
    const uint32_t shared = ctx.r3.u32, newValue = ctx.r4.u32;
    GuestFrame frame(ctx, base, 32);
    const uint32_t isEstablishedHost = Call(ctx, base, session_is_established_host, shared);
    if (!True(isEstablishedHost))
        return 0;
    const uint32_t kept = shared + 48;
    const uint32_t difference = CompareBytes(newValue, kept, 104);
    // Only if it is new, all other consoles must get it
    if (difference == 0 && (Load32(shared + 40) & 1) != 0)
        return 1;
    Call(ctx, base, memory_copy, kept, newValue, 104u);
    const uint32_t flags = Load32(shared + 40);
    Store32(shared + 40, flags | 1);
    // None of the 16 consoles has the new value yet
    SetToZero(shared + 24, 16);
    CallMethod(ctx, base, shared, 0);
    return 1;
})

// Packs which other session the members shall join together.
//   In:  r3 writer: the packet
//        r4 joinData: 100 bytes: {+0 the step, .., +16 the number of the wish (8 bytes), +24 a switch, +28 the number of that session (8 bytes),
//        +36 its key (16 bytes), +52 the address of its leader (36 bytes), +88 why it is joined, +92 a number, +96 a switch}
H3_REPLACE_INT(823ED1E8, session_value_remote_join_data_write, {
    const uint32_t writer = ctx.r3.u32, joinData = ctx.r4.u32;
    GuestFrame frame(ctx, base, 16);
    // Each value takes only as many bits as it needs
    Call(ctx, base, bitstream_write_bits, writer, Load32(joinData), 3u);
    Call(ctx, base, bitstream_write_bits, writer, Load32(joinData + 4), 1u);
    Call(ctx, base, bitstream_write_bits, writer, Load32(joinData + 8), 1u);
    Call(ctx, base, bitstream_write_bits, writer, Load32(joinData + 12), 1u);
    Call(ctx, base, bitstream_write_bits, writer, Load32(joinData + 24), 1u);
    // The numbers and the key of that session
    Call(ctx, base, bitstream_write_memory, writer, joinData + 28, 64u);
    Call(ctx, base, bitstream_write_memory, writer, joinData + 36, 128u);
    Call(ctx, base, bitstream_write_memory, writer, joinData + 52, 288u);
    // Why, and which attempt it is
    Call(ctx, base, bitstream_write_bits, writer, Load32(joinData + 88), 2u);
    Call(ctx, base, bitstream_write_memory, writer, joinData + 16, 64u);
    Call(ctx, base, bitstream_write_bits, writer, Load32(joinData + 92), 5u);
    Call(ctx, base, bitstream_write_bool, writer, uint32_t(Load8(joinData + 96)));
    return writer;
})

// Sets the second of two numbers that all consoles of the session share. Only the host may do that.
//   In:  r3 shared: the shared value (+24 which consoles have it, +40 its flags, +48 the second number)
//        r4 number: the new number
//   Out: r3 = 1 if this console is the host
// (name unconfirmed)
H3_REPLACE_INT(823ED500, shared_two_numbers_set_second, {
    const uint32_t shared = ctx.r3.u32, number = ctx.r4.u32;
    GuestFrame frame(ctx, base, 32);
    const uint32_t isEstablishedHost = Call(ctx, base, session_is_established_host, shared);
    if (!True(isEstablishedHost))
        return 0;
    // Only if it is new, all other consoles must get it
    if (number == Load32(shared + 48) && (Load32(shared + 40) & 1) != 0)
        return 1;
    const uint32_t flags = Load32(shared + 40);
    Store32(shared + 48, number);
    Store32(shared + 40, flags | 1);
    // None of the 16 consoles has the new value yet
    SetToZero(shared + 24, 16);
    CallMethod(ctx, base, shared, 0);
    return 1;
})

// Packs the session value "session-size" into a packet for another console. How many players there may be, and how many of the places
// are open to all.
//   In:  r3 the packet
//        r4 the value
H3_REPLACE_INT(823ED5A0, session_value_session_size_write, {
    const uint32_t packet = ctx.r3.u32, value = ctx.r4.u32;
    GuestFrame frame(ctx, base, 16);
    Call(ctx, base, bitstream_write_bits, packet, Load32(value), 5u);
    Call(ctx, base, bitstream_write_bits, packet, Load32(value + 4), 5u);
    return packet;
})

// Takes the session value "session-size" out of a packet and checks it. How many players there may be, and how many of the places are
// open to all.
//   In:  r3 the packet
//        r4 the value, filled in here
//   Out: r3 = 1 if the packet was complete and everything in it makes sense
H3_REPLACE_INT(823ED5E0, session_value_session_size_read, {
    const uint32_t packet = ctx.r3.u32, value = ctx.r4.u32;
    constexpr int32_t kMostPlaces = 16;
    GuestFrame frame(ctx, base, 32);
    // {how many places there are, +4 how many of them are open to all}. 5 bits can say 0 to 31
    Store32(value, Call(ctx, base, bitstream_read_bits, packet, 5u));
    Store32(value + 4, Call(ctx, base, bitstream_read_bits, packet, 5u));
    const auto MakesSense = [&](uint32_t placesAt) {
        const int32_t places = int32_t(Load32(placesAt));
        return places >= 0 && places <= kMostPlaces;
    };
    return MakesSense(value) && MakesSense(value + 4) && !IsBroken(packet) ? 1 : 0;
})

// Packs the session value "session-mode" into a packet for another console. What the session does at the moment (waiting, starting,
// playing ..), and since when.
//   In:  r3 the packet
//        r4 the value
H3_REPLACE_INT(823ED810, session_value_session_mode_write, {
    const uint32_t packet = ctx.r3.u32, value = ctx.r4.u32;
    GuestFrame frame(ctx, base, 16);
    Call(ctx, base, bitstream_write_bits, packet, Load32(value), 32u);
    Call(ctx, base, bitstream_write_bits, packet, Load32(value + 4), 5u);
    Call(ctx, base, bitstream_write_bits, packet, Load32(value + 8), 32u);
    return packet;
})

// Takes the session value "host-frame-quality" out of a packet and checks it. How well the host's console keeps up.
//   In:  r3 the packet
//        r4 the value, filled in here
//   Out: r3 = 1 if the packet was complete and everything in it makes sense
H3_REPLACE_INT(823ED950, session_value_host_frame_quality_read, {
    const uint32_t packet = ctx.r3.u32, value = ctx.r4.u32;
    GuestFrame frame(ctx, base, 32);
    const uint32_t result = Call(ctx, base, bitstream_read_bits, packet, 2u);
    Store32(value, result);
    // Did the packet end too early?
    return IsBroken(packet) ? 0 : 1;
})

// Gives the name of this piece of work, for messages about faults.
//   Out: r3 = the address of the text
H3_REPLACE_INT(823ED9D0, server_search_get_name, {
    return kServerSearchName;
})

// Begins to ask the console's online service for the servers of the game's makers: takes memory for up to 16 of them.
//   In:  r3 search: the search (+8 the list of the online service, +3340 the memory)
//        r4 overlapped: tells later when it is done
//   Out: r3 = 0 if it began, otherwise the number of the fault
// (name unconfirmed)
H3_REPLACE_INT(823ED9E0, server_search_begin, {
    const uint32_t search = ctx.r3.u32, overlapped = ctx.r4.u32;
    GuestFrame frame(ctx, base, 48);
    Store32(frame.Address(0), 0);
    // First ask how much memory is needed
    const uint32_t listAt = search + 8;
    const uint32_t failure = Call(ctx, base, XTitleServerCreateEnumerator, 0u, 16u, frame.Address(0), listAt);
    if (failure != 0)
        return failure;
    // Then begin, with that much
    const uint32_t memory = Call(ctx, base, shared_heap_allocate, Load32(frame.Address(0)));
    Store32(search + 3340, memory);
    if (memory != 0)
        return Call(ctx, base, XEnumerate, Load32(search + 8), memory, Load32(frame.Address(0)), 0u, overlapped);
    return 1223;
})

// Takes over the servers that were found, and mixes up their order, so that not all consoles use the same one.
//   In:  r3 search: the search (+12 up to 16 servers of 208 bytes, +3344 how many)
//        r4 found: how many were found
// (name unconfirmed)
H3_REPLACE_INT(823EDA68, server_search_take_results, {
    const uint32_t search = ctx.r3.u32, found = ctx.r4.u32;
    GuestFrame frame(ctx, base, 288);
    constexpr uint32_t kServerBytes = 208, kTextBytes = 200;
    const uint32_t servers = search + 12, kept = frame.Address(0);
    Store32(search + 3344, found);
    if (found == 0)
        return search;
    Call(ctx, base, memory_copy, servers, Load32(search + 3340), found * kServerBytes);
    // (The original copies each text into memory of its own to put an end there; nobody uses that copy)
    for (uint32_t i = 0; i < Load32(search + 3344); ++i)
    {
        Call(ctx, base, csstrncpy, kept, servers + i * kServerBytes + 8, kTextBytes);
        Store8(kept + kTextBytes - 1, 0);
    }
    // Swap each one with a random one that comes later in the list
    const uint32_t count = Load32(search + 3344);
    for (uint32_t i = 0; i < count - 1; ++i)
    {
        // The next random number; the network has a seed of its own when saved films are compared
        Store32(NetworkRandomSeed(), Load32(NetworkRandomSeed()) * 0x19660D + 0x3C6EF35F);
        // A number of 16 bits, times how many are left, divided by 65536: one of those that are left
        const uint32_t ahead = (Signed16(count) - Signed16(i)) * Load16(NetworkRandomSeed()) >> 16;
        const uint32_t server = servers + i * kServerBytes, other = servers + Signed16(Signed16(i) + ahead) * kServerBytes;
        Call(ctx, base, memory_copy, kept, server, kServerBytes);
        Call(ctx, base, memory_copy, server, other, kServerBytes);
        Call(ctx, base, memory_copy, other, kept, kServerBytes);
    }
    return ctx.r3.u32;
})

// Ends the search for servers and gives back its memory.
//   In:  r3 the search
// (name unconfirmed)
H3_REPLACE_INT(823EDB80, server_search_dispose, {
    const uint32_t search = ctx.r3.u32;
    GuestFrame frame(ctx, base, 16);
    // +8 is the search of the system, +3340 the memory for its results
    const uint32_t list = Load32(search + 8);
    if (list != 0 && list != kNone)
    {
        Call(ctx, base, CloseHandle, list);
        Store32(search + 8, kNone);
    }
    // And the memory, if there is any
    const uint32_t memory = Load32(search + 3340);
    if (memory == 0)
        return 0;
    const uint32_t result = Call(ctx, base, shared_heap_free, memory);
    Store32(search + 3340, 0);
    return result;
})

// Empties the search for servers, so that it can begin again.
//   In:  r3 the search
// (name unconfirmed)
H3_REPLACE_INT(823EDBE0, server_search_reset, {
    const uint32_t search = ctx.r3.u32;
    GuestFrame frame(ctx, base, 16);
    const uint32_t result = Call(ctx, base, shared_queue_clear, search);
    Store32(search + 3344, 0);
    return result;
})

// Closes the connections to all servers, and stops the work that is still under way for them.
// (name unconfirmed)
H3_REPLACE_INT(823EDC18, server_connections_reset, {
    GuestFrame frame(ctx, base, 16);
    // First the connections, then the work that waits for them
    Call(ctx, base, server_connections_close);
    const uint32_t queue = Load32(kServerQueue);
    const uint32_t queueState = SignedShort(queue + 6);
    const uint32_t isBusy = queueState == 1 || queueState == 2 || queueState == 3 ? 1u : 0u;
    uint32_t answer = queue;
    // Work is under way (three states mean that): stop it
    if (True(isBusy))
        answer = Call(ctx, base, system_task_let_run_alone, queue);
    Store32(kServerQueueState, 0);
    return answer;
})

// Closes the connections to all of the up to 16 servers.
//   In:  r3 not used
// (name unconfirmed)
H3_REPLACE_INT(823EDC90, server_connections_close, {
    const uint32_t unused = ctx.r3.u32;
    GuestFrame frame(ctx, base, 64);
    constexpr uint32_t kAddressText = 0x82047174, kServers = 16;
    uint32_t last = unused;
    for (uint32_t i = 0; i < kServers; ++i)
    {
        const uint32_t server = kServerAddresses - 4 + i * 8;  // {the system knows it, +4 its address}
        if (Load8(server) == 0)
            continue;
        const uint32_t address = Load32(server + 4), text = frame.Address(0);
        last = Call(ctx, base, XNetUnregisterInAddr, address);
        if (last != 0)
        {
            // It didn't work: write the four parts of the address into a text (nobody reads it in this version; the last two arguments are left over)
            Store8(text, 0);
            last = Call(ctx, base, text_print_16, text, kAddressText, address >> 24, address >> 16 & 0xFF, address >> 8 & 0xFF, address & 0xFF);
        }
        // The place is free again
        Store8(server, 0);
        Store32(server + 4, 0);
    }
    return last;
})

// Finds the connection to a console by its address.
//   In:  r3 the address
//   Out: r3 = the connection, or 0
// (name unconfirmed)
H3_REPLACE_INT(823EE030, channel_find_by_address, {
    const uint32_t address = ctx.r3.u32;
    GuestFrame frame(ctx, base, 16);
    const uint32_t firstChannel = Call(ctx, base, channel_next_used, 0u);
    uint32_t channel = firstChannel;
    if (firstChannel != 0)
    {
        uint32_t chosen = address;
        // Go through all connections that are in use
        do
        {
            const uint32_t state = Load32(channel + 2572);
            uint32_t isIt = 0;
            // Only an open one has an address
            if (state != 0 && state != 1)
                isIt = Call(ctx, base, address_is_same, channel + 2600, chosen);
            if (True(isIt))
                return channel;
            channel = Call(ctx, base, channel_next_used, channel);
        } while (channel != 0);
    }
    return channel;
})

// Sends a packet to an address that need not have a connection: puts it together from up to two parts, message and voice.
//   In:  r3 link: the link to the network
//        r4 the message: +0 where, +8 how many bytes; or 0
//        r5 voiceSize: how many bytes of voice
//        r6 voice: where they are
//        r7 address: where to send it, 20 bytes
//        r8 sentSize: where the size goes that was sent, or 0
// (name unconfirmed)
H3_REPLACE_INT(823EE228, link_send_loose_packet, {
    const uint32_t link = ctx.r3.u32, message = ctx.r4.u32, voiceSize = ctx.r5.u32, voice = ctx.r6.u32, address = ctx.r7.u32;
    const uint32_t sentSize = ctx.r8.u32;
    GuestFrame frame(ctx, base, 2144);
    constexpr uint32_t kMostMessage = 1536, kMostVoice = 512;
    // An empty packet: {the kind, +4 (byte) .., +8 the address, +28 the size of the message, +32 the message, +1568 the size of the voice, then the
    // voice}
    const uint32_t packet = frame.Address(0);
    SetToZero(packet + 8, 24);
    Store32(packet + 1568, 0);
    Copy(packet + 8, address, 20);
    Store32(packet, 0);
    Store8(packet + 4, 0);
    uint32_t last = link;
    bool fits = true;
    // A part that is too long isn't sent, and then the other one isn't sent either
    if (message != 0)
    {
        const uint32_t messageSize = Load32(message + 8);
        Store32(packet + 28, messageSize);
        fits = messageSize <= kMostMessage;
        if (fits)
            last = Call(ctx, base, memory_copy, packet + 32, Load32(message), messageSize);
    }
    if (fits && int32_t(voiceSize) > 0)
    {
        Store32(packet + 1568, voiceSize);
        fits = voiceSize <= kMostVoice;
        if (fits)
            last = Call(ctx, base, memory_copy, packet + 1572, voice, voiceSize);
    }
    // Send it only if both parts fit, and work out how long it was on the wire
    if (fits)
    {
        Call(ctx, base, link_send_packet_now, link, packet);
        last = Call(ctx, base, packet_get_size_on_wire, link, packet);
    }
    if (sentSize != 0)
        Store32(sentSize, fits ? last : 0);
    return last;
})

// Sends a packet: puts its two parts one behind the other, counts the traffic, and hands it to the socket. If the other side is gone,
// its connection is marked.
//   In:  r3 link: the link to the network (+16 its sockets)
//        r4 packet: +0 the kind (1: without a connection), +8 the address, +28 the size of the message, +32 the message, then the voice
// (name unconfirmed)
H3_REPLACE_INT(823EE338, link_send_packet_now, {
    const uint32_t link = ctx.r3.u32, packet = ctx.r4.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 4176);
    constexpr uint32_t kWithoutConnection = 1, kLargest = 1264, kUsualPort = 1000, kOtherPort = 1001;
    const uint32_t to = frame.Address(0), bytes = frame.Address(32), messageSize = Load32(packet + 28);
    uint32_t size = messageSize;
    if (Load32(packet) == kWithoutConnection)
        Call(ctx, base, memory_copy, bytes, packet + 32, messageSize);
    else
    {
        // The size of the message comes first, so that the other side can take the two apart
        Store16(bytes, messageSize);
        Call(ctx, base, memory_copy, bytes + 2, packet + 32, messageSize);
        const uint32_t voiceSize = Load32(packet + 1568);
        Call(ctx, base, memory_copy, bytes + 2 + messageSize, packet + 1572, voiceSize);
        size = voiceSize + messageSize + 2;
    }
    // Count the traffic, with and without what the network adds
    Call(ctx, base, traffic_count_add, link + 32, messageSize);
    const uint32_t counted = Call(ctx, base, traffic_count_add, link + 464, Call(ctx, base, packet_get_size_on_wire, link, packet));
    // More doesn't fit into one packet of a network at home, so longer ones aren't sent at all
    if (size - 1 > kLargest - 1)
        return counted;
    const uint32_t address = packet + 8, kind = Load32(packet);
    Copy(to, address, 20);
    Store16(to + 16, kind < 1 ? kUsualPort : kOtherPort);
    // The link has a socket for each kind of packets
    const uint32_t socket = Load32(link + 16 + kind * 4);
    if (socket == 0)
        return socket;
    const uint32_t sent = Call(ctx, base, socket_send_to, socket, bytes, Signed16(size), to);
    if (int16_t(sent) != -1 || kind != 0)
        return sent;
    // Nothing went out: note at the connection that the other side can't be reached. Only when it really exists (states above 2)
    const uint32_t channel = Call(ctx, base, channel_find_by_address, address);
    if (channel != 0 && int32_t(Load32(channel + 2572)) > 2)
        Store8(channel + 2668, 1);
    return channel;
})

// Takes a packet that has arrived: counts the traffic, and hands the message to its connection, and the voice to the one who plays it.
//   In:  r3 link: the link to the network (+24 who takes packets without a connection)
//        r4 the packet: +0 the kind, +8 from where, +28 the size of the message, +32 the message, +1568 the size of the voice
// (name unconfirmed)
H3_REPLACE_INT(823EE498, link_take_packet, {
    const uint32_t link = ctx.r3.u32, packet = ctx.r4.u32;
    GuestFrame frame(ctx, base, 192);
    const uint32_t wireSize = Call(ctx, base, packet_get_size_on_wire, link, packet);
    Call(ctx, base, traffic_count_add, link + 248, Load32(packet + 28));
    Call(ctx, base, traffic_count_add, link + 680, wireSize);
    // A packet without a connection (somebody searches for games, or answers)
    if (Load32(packet) >= 1)
    {
        const uint32_t streamAnswer = Call(ctx, base, bitstream_initialize, frame.Address(0), packet + 32, Load32(packet + 28));
        const uint32_t taker = Load32(link + 24);
        if (taker == 0)
            return streamAnswer;
        return CallMethod(ctx, base, taker, 0, packet + 8, frame.Address(0));
    }
    // Which connection does it belong to?
    const uint32_t channel = Call(ctx, base, channel_find_by_address, packet + 8);
    if (channel == 0)
        return 0;
    if (!(int32_t(Load32(channel + 2572)) > 2))
        return channel;
    const uint32_t messageSize = Load32(packet + 28);
    uint32_t answer = channel;
    // The message
    if (int32_t(messageSize) > 0)
    {
        Call(ctx, base, bitstream_initialize, frame.Address(0), packet + 32, messageSize);
        answer = Call(ctx, base, channel_take_packet, channel, frame.Address(0), wireSize, 0u);
    }
    const uint32_t voiceSize = Load32(packet + 1568);
    if (int32_t(voiceSize) <= 0)
        return answer;
    // The voice
    if (Load8(kVoicesAreReady) != 0 && Load32(kVoiceRules) != 0)
        Call(ctx, base, voice_packet_take, kVoicePacketsAreReady, packet + 1572, voiceSize);
    return Call(ctx, base, channel_note_time, channel, 5u);
})

// Takes the bytes that have come in over a socket apart into message and voice. The size of the message stands in the first two bytes.
//   In:  r4 size: how many bytes came in
//        r5 the bytes
//        r6 the packet, filled in here (+0 already says which kind it is)
//   Out: r3 = 1 if the sizes make sense
// (name unconfirmed)
H3_REPLACE_INT(823EE5D8, link_unpack_packet, {
    const uint32_t size = ctx.r4.u32, bytes = ctx.r5.u32, packet = ctx.r6.u32;
    GuestFrame frame(ctx, base, 32);
    // A packet of a connection has both parts
    // Kind 1 comes without a connection
    if (Load32(packet) != 1)
    {
        if (int32_t(size) < 2)
            return 0;
        const uint32_t messageSize = Load16(bytes);
        Store32(packet + 28, messageSize);
        const uint32_t rest = size - messageSize;
        const uint32_t voiceSize = rest - 2;
        Store32(packet + 1568, voiceSize);
        // Whoever has sent it, no size may be larger than the memory for it
        if (int32_t(messageSize) < 0)
            return 0;
        if (messageSize > 1536)
            return 0;
        if (int32_t(voiceSize) < 0)
            return 0;
        if (voiceSize > 512)
            return 0;
        Call(ctx, base, memory_copy_fast, packet + 32, bytes + 2, messageSize);
        Call(ctx, base, memory_copy_fast, packet + 1572, Load32(packet + 28) + bytes + 2, Load32(packet + 1568));
        return 1;
    }
    // A packet without a connection is nothing but a message
    if (size > 1536)
        return 0;
    Store32(packet + 28, size);
    Call(ctx, base, memory_copy_fast, packet + 32, bytes, size);
    return 1;
})

// Remembers where a stream of bits stands now, so that what is written after this can be taken back if it doesn't fit.
//   In:  r3 stream: {.., +24 where it stands, 24 bytes, .., +52 how many places it remembers, +56 these places}
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(823EE730, message_types_add_current, {
    const uint32_t stream = ctx.r3.u32;
    constexpr uint32_t kPlaceBytes = 24;
    GuestFrame frame(ctx, base, 16);
    const uint32_t count = stream + 52;
    const uint32_t last = Call(ctx, base, memory_copy_fast, stream + 56 + Load32(count) * kPlaceBytes, stream + 24, uint32_t(kPlaceBytes));
    Store32(count, Load32(count) + 1);
    return last;
})

// Packs a message into a packet: first its kind and its size, then its contents, by the function for this kind.
//   In:  r3 kinds: the kinds of messages, 36 bytes each: +8 flags, +12 the smallest and +16 the largest size, +20 packs it, +24 takes it
//          out
//        r4 the packet
//        r5 kind: the number of the kind
//        r6 size: how many bytes the message has
//        r7 the message
// (name unconfirmed)
H3_REPLACE_INT(823EEB48, message_write, {
    const uint32_t kinds = ctx.r3.u32, packet = ctx.r4.u32, kind = ctx.r5.u32, size = ctx.r6.u32, message = ctx.r7.u32;
    GuestFrame frame(ctx, base, 32);
    Call(ctx, base, bitstream_write_bits, packet, kind, 8u);
    Call(ctx, base, bitstream_write_bits, packet, size, 16u);
    // What is known about this kind: 36 bytes for each
    const uint32_t offset = kind * 36;
    const uint32_t entry = offset + kinds;
    // Some kinds have no contents
    if ((Load32(entry + 8) & 2) != 0)
        return packet;
    return CallIndirect(ctx, base, Load32(entry + 20), packet, size, message);
})

// Takes the next message out of a packet: its kind, its size and its contents.
//   In:  r3 kinds: the kinds of messages
//        r4 the packet
//        r5 kindAt: where the number of the kind goes
//        r6 sizeAt: where the size goes
//        r7 message: where the message goes
//   Out: r3 = 1 if it is all right
// (name unconfirmed)
H3_REPLACE_INT(823EEBB8, message_read, {
    const uint32_t kinds = ctx.r3.u32, packet = ctx.r4.u32, kindAt = ctx.r5.u32, sizeAt = ctx.r6.u32, message = ctx.r7.u32;
    GuestFrame frame(ctx, base, 64);
    const uint32_t isGood = Call(ctx, base, message_read_head, kinds, packet, kindAt, sizeAt);
    if (!True(isGood))
        return 0;
    const uint32_t kind = Load32(kindAt);
    const uint32_t offset = kind * 36;
    const uint32_t entry = offset + kinds;
    // Some kinds have no contents
    if ((Load32(entry + 8) & 2) != 0)
        return 1;
    const uint32_t size = Load32(sizeAt);
    // Take the contents out, with the function for this kind
    Call(ctx, base, memory_fill, message, 0u, size);
    return CallIndirect(ctx, base, Load32(entry + 24), packet, size, message);
})

// Takes the kind and the size of the next message out of a packet, and checks both.
//   In:  r3 kinds: the kinds of messages
//        r4 the packet
//        r5 kindAt: where the number of the kind goes
//        r6 sizeAt: where the size goes
//   Out: r3 = 1 if they make sense
// (name unconfirmed)
H3_REPLACE_INT(823EEC58, message_read_head, {
    const uint32_t kinds = ctx.r3.u32, packet = ctx.r4.u32, kindAt = ctx.r5.u32, sizeAt = ctx.r6.u32;
    GuestFrame frame(ctx, base, 48);
    constexpr uint32_t kKinds = 46, kKindBytes = 36;
    const uint32_t kind = Call(ctx, base, bitstream_read_bits, packet, 8u);
    Store32(kindAt, kind);
    const uint32_t size = Call(ctx, base, bitstream_read_bits, packet, 16u);
    Store32(sizeAt, size);
    // Has the packet ended before the two numbers were complete, or was something else wrong already?
    if (IsBroken(packet))
        return 0;
    // Each kind is {(byte) there is such a kind, .., +12 its smallest size, +16 the largest one, ..}
    const uint32_t entry = kinds + kind * kKindBytes;
    if (kind >= kKinds || Load8(entry) == 0)
        return 0;
    return int32_t(size) >= int32_t(Load32(entry + 12)) && int32_t(size) <= int32_t(Load32(entry + 16)) ? 1 : 0;
})

// Does what the message "join-refuse" asks for: this console may not come into a session. If it was joining that one, it gives up; if it
// was only looking at it, it goes on to the next.
//   In:  r3 handler: who takes the messages (+20 the sessions of this console)
//        r4 address: from whom the message is
//        r5 message: +0 the session, +8 why
// (name unconfirmed)
H3_REPLACE_INT(823F5518, session_handle_join_refuse, {
    const uint32_t handler = ctx.r3.u32, address = ctx.r4.u32, message = ctx.r5.u32;
    constexpr uint32_t kState = 424440, kHostWhileLeaving = 424484, kHostWhileJoining = 424488;
    enum : uint32_t { kIsJoining = 2, kDoesntWantToJoin = 3 };  // the state of the session. The second one: it waits for the host to know that
    GuestFrame frame(ctx, base, 48);
    const uint32_t session = Call(ctx, base, sessions_find_by_id, Load32(handler + 20), message);
    if (session == 0)
        return 0;
    const uint32_t state = Load32(session + kState);
    if (state == kIsJoining && True(Call(ctx, base, address_is_same, address, session + kHostWhileJoining)))
        return Call(ctx, base, session_join_was_refused, session, address, Load32(message + 8));
    if (state != kDoesntWantToJoin)
        return 0;
    // Now both agree: the session is closed. (The original asks twice whether the message is from the host)
    uint32_t isFromHost = Call(ctx, base, address_is_same, address, session + kHostWhileLeaving);
    if (True(isFromHost))
        isFromHost = Call(ctx, base, address_is_same, address, session + kHostWhileLeaving);
    return True(isFromHost) ? Call(ctx, base, session_close, session) : isFromHost;
})

// Does what the message "leave-session" asks for: another console leaves the session.
//   In:  r3 handler: who takes the messages (+20 the sessions of this console)
//        r4 address: from whom the message is
//        r5 message: +0 the session
// (name unconfirmed)
H3_REPLACE_INT(823F55F8, session_handle_leave, {
    const uint32_t handler = ctx.r3.u32, address = ctx.r4.u32, message = ctx.r5.u32;
    GuestFrame frame(ctx, base, 32);
    const uint32_t session = Call(ctx, base, sessions_find_by_id, Load32(handler + 20), message);
    // This console isn't in that session any more
    if (session == 0)
        return 0;
    const uint32_t isHost = Call(ctx, base, session_is_host, session);
    // Only the host keeps the list of the members
    if (!True(isHost))
        return isHost;
    const uint32_t peer = Call(ctx, base, session_find_console_by_address, session + 32, address);
    if (peer == kNone)
        return peer;
    // Not this console itself
    if (peer == Load32(session + 19092))
        return peer;
    return Call(ctx, base, session_console_has_left, session, peer);
})

// Does what the message "parameters-request" asks for: a member wishes to have other values than the ones that all consoles of the session
// share now. Only the host of the session decides that, and only for a console that belongs to it.
//   In:  r3 handler: who takes the messages (+20 the sessions of this console)
//        r4 channel: over which connection it came
//        r5 message: +0 the session, then the values
// (name unconfirmed)
H3_REPLACE_INT(823F5770, session_handle_shared_value_wishes, {
    const uint32_t handler = ctx.r3.u32, channel = ctx.r4.u32, message = ctx.r5.u32;
    GuestFrame frame(ctx, base, 32);
    const uint32_t session = Call(ctx, base, sessions_find_by_id, Load32(handler + 20), message);
    if (session == 0)
        return 0;
    const uint32_t isHost = Call(ctx, base, session_is_host, session);
    if (!True(isHost))
        return isHost;
    const uint32_t state = Load32(session + 424440);
    // Not in the session yet, or not any more
    if (state < 4 || state >= 10)
        return isHost;
    // (Once more: other functions that were put in here by the compiler ask this again)
    const uint32_t isHost2 = Call(ctx, base, session_is_host, session);
    if (!True(isHost2))
        return isHost2;
    const uint32_t address = Call(ctx, base, connections_find_by_channel, Load32(session + 8), Load32(session + 16), channel);
    const uint32_t peerOf = Call(ctx, base, session_find_peer_of, session + 32, address);
    if (peerOf == kNone)
        return peerOf;
    // From this console itself
    if (peerOf == Load32(session + 19092))
        return peerOf;
    return Call(ctx, base, session_parameters_take_requests, session + 0x4F08, 0u, message);
})

// Does what the message "connect-establish" asks for: the other side agrees to the connection. If it has begun a new one in the
// meantime, this one is opened anew first.
//   In:  r3 channel: the connection: +2564 its own number, +2568 the number at the other side, +2572 its state, +2600 the address
//        r4 message: +0 this side's number, +4 the other side's number
// (name unconfirmed)
H3_REPLACE_INT(823F5848, channel_handle_connect_establish, {
    const uint32_t channel = ctx.r3.u32, message = ctx.r4.u32;
    GuestFrame frame(ctx, base, 64);
    const uint32_t state = Load32(channel + 2572);
    if (!(int32_t(state) > 2))
        return channel;
    const uint32_t ownNumber = Load32(channel + 2564);
    // It is meant for an older connection
    if (ownNumber != Load32(message))
        return channel;
    const uint32_t isEstablished = int32_t(state) < 4 ? 0u : 1u;
    uint32_t answer = channel;
    // Already connected, but to another number: the other side has begun again
    if (True(isEstablished) && Load32(channel + 2568) != Load32(message + 4))
    {
        const uint32_t numberToUse = Load8(channel + 2427) == 0 ? ownNumber : kNone;
        if (state != 0 && state != 1)
            Copy(frame.Address(0), channel + 2600, 20);
        // Close it, and open it with the same address
        Call(ctx, base, channel_close, channel, 6u);
        answer = Call(ctx, base, channel_begin_connecting, channel, frame.Address(0), 0u, numberToUse);
    }
    if (!(int32_t(Load32(channel + 2572)) > 2))
        return answer;
    // Now both know each other's number
    return Call(ctx, base, channel_note_partner, channel, Load32(message + 4));
})

// Makes the set of 47 values that all consoles of a session share: every one empty, and not known to any console yet. See SharedValue
// above for what one looks like.
//   In:  r3 values: the set
// (name unconfirmed)
H3_REPLACE_INT(823F6968, shared_values_construct, {
    // The numbers of the values that need something more
    constexpr uint32_t kInitialParticipants = 8, kGameVariant = 19, kMapVariant = 20, kFilmGameOptions = 22, kWishToJoin = 26, kJoinData = 27;
    // A value of this size or more is emptied by the game's own function
    constexpr uint32_t kLargeSize = 64;
    const uint32_t values = ctx.r3.u32;
    GuestFrame frame(ctx, base, 96);
    for (const SharedValue& value : kSharedValues)
    {
        const uint32_t shared = values + value.place;
        // Those that go over the network in pieces, and those for joining, are made by functions of their own
        if (value.size == 0)
        {
            switch (value.number)
            {
            case kGameVariant:
                Call(ctx, base, shared_rules_construct, shared);
                break;
            case kMapVariant:
                Call(ctx, base, shared_changed_map_construct, shared);
                break;
            case kFilmGameOptions:
                Call(ctx, base, shared_film_settings_construct, shared);
                break;
            case kWishToJoin:
            case kJoinData:
                Call(ctx, base, shared_join_data_construct, shared);
                break;
            }
            Store32(shared, uint32_t(value.type));
            continue;
        }

        // It has no number, no name and no session yet (shared_values_name_all gives them), and none of the 16 consoles has it
        Store32(shared + 16, kNone);
        Store32(shared + 20, kNone);
        Store32(shared + 4, kNone);
        Store32(shared + 8, 0);
        Store32(shared + 12, 0);
        for (uint32_t console = 0; console < 16; console++)
            Store8(shared + 24 + console, 0);
        Store32(shared + 40, 0);

        // The value and the wish for it are empty. A number of 64 bits, and the list of the players, which has some, begin at +48
        const bool hasLongNumbers = value.type == SharedType::kLongNumber || value.type == SharedType::kParticipants;
        const uint32_t first = shared + (hasLongNumbers ? 48 : 44), wish = first + value.size;
        if (value.number == kInitialParticipants)
        {
            Call(ctx, base, participants_clear_all, first);
            Call(ctx, base, participants_clear_all, wish);
        }
        if (value.size >= kLargeSize)
        {
            Call(ctx, base, memory_fill, first, 0u, value.size);
            Call(ctx, base, memory_fill, wish, 0u, value.size);
        }
        else
        {
            for (uint32_t i = 0; i < value.size * 2; i++)
                Store8(first + i, 0);
        }
        Store32(shared, uint32_t(value.type));
    }
    return values;
})

// Empties all shared values of a session, when the console leaves it or a new one begins.
//   In:  r3 values: the set
// (name unconfirmed)
H3_REPLACE_INT(823F78C0, shared_values_clear_all, {
    constexpr uint32_t kValues = 47, kAddresses = 404008, kConsoles = 16;
    const uint32_t values = ctx.r3.u32;
    GuestFrame frame(ctx, base, 32);
    Store32(values + 404196, 0);
    Store32(values + 404200, 0);
    // Nobody has the value now, and it isn't set
    for (uint32_t i = 0; i < kValues; ++i)
    {
        const uint32_t shared = Load32(values + kAddresses + i * 4);
        // None of the 16 consoles has the new value yet
        SetToZero(shared + 24, kConsoles);
        const uint32_t functions = Load32(shared);
        Store32(shared + 40, 0);
        // Each type has its own way to empty it
        CallIndirect(ctx, base, Load32(functions + 56), shared, 0u, 0u, 0u, 0u, 0u, 0u, kConsoles);
    }
    return ctx.r3.u32;
})

// Notes that a console has none of the shared values yet, because it is new or has left.
//   In:  r3 values: the set: {.., +404008 the addresses of its 47 values, .., +404200 which consoles have all of them}
//        r4 peer: the number of the console
// (name unconfirmed)
H3_REPLACE_INT(823F7A68, shared_values_forget_peer, {
    constexpr uint32_t kValues = 47, kAddresses = 404008;
    const uint32_t values = ctx.r3.u32, peer = ctx.r4.u32;
    GuestFrame frame(ctx, base, 48);
    // It hasn't all of them any more
    const uint32_t before = Load32(values + 404200), now = before & ~ShiftBit(peer);
    Store32(values + 404200, now);
    // Its byte in every value, and each type may forget more
    for (uint32_t i = 0; i < kValues; ++i)
    {
        const uint32_t shared = Load32(values + kAddresses + i * 4);
        Store8(shared + 24 + peer, 0);
        CallMethod(ctx, base, shared, 52, peer, 0u, 0u, 0u, 0u, before, now);
    }
    return ctx.r3.u32;
})

// Gives each of the 47 shared values its number, its name, and the session that it belongs to, and says who may ask for a change. See
// SharedValue above.
//   In:  r3 values: the set (+404000 the session, +404008 the list of the values)
// (name unconfirmed)
H3_REPLACE_INT(823F8048, shared_values_name_all, {
    constexpr uint32_t kSession = 404000, kList = 404008;
    const uint32_t values = ctx.r3.u32;
    const uint32_t session = Load32(values + kSession);
    for (const SharedValue& value : kSharedValues)
    {
        // Into the list goes where it lies, at the place of its number
        const uint32_t shared = values + value.place;
        Store32(values + kList + value.number * 4, shared);
        // {.., +4 its number, +8 its name, +12 the session, +16 it is set with the session, +20 who may ask for a change}
        Store32(shared + 4, value.number);
        Store32(shared + 8, value.name);
        Store32(shared + 12, session);
        Store32(shared + 16, value.isSetWithSession ? 1 : 0);
        Store32(shared + 20, value.whoMayAsk);
    }
    return values;
})

// Tells whether this console knows the values of its session: always when the session runs, otherwise when the first set has arrived.
//   In:  r3 values: the set
//   Out: r3 = 1 if they are there
// (name unconfirmed)
H3_REPLACE_INT(823F8A50, shared_values_are_there, {
    const uint32_t values = ctx.r3.u32;
    GuestFrame frame(ctx, base, 16);
    const uint32_t isHost = Call(ctx, base, session_is_host, Load32(values + 404000));
    if (True(isHost))
        return 1;
    return Load32(values + 404196) & 1;
})

// Makes the shared value for the rules of a game. It is too big for one packet, so it goes over the network in pieces of 128 bytes; for
// each console it is noted which piece it got last.
//   In:  r3 shared: the shared value: +44 the rules, +660 the wish, +1276 the last piece sent to each console, +1352 the packed rules,
//          +7508 the packed wish
// (name unconfirmed)
H3_REPLACE_INT(823F93D0, shared_rules_construct, {
    constexpr uint32_t kPlace = 0x82046450;
    const uint32_t shared = ctx.r3.u32;
    GuestFrame frame(ctx, base, 48);
    Store32(shared + 16, kNone);
    Store32(shared + 20, kNone);
    Store32(shared + 4, kNone);
    Store32(shared + 8, 0);
    Store32(shared + 12, 0);
    // No console has the new value yet
    SetToZero(shared + 24, 16);
    // There is no value yet and no wish
    Store32(shared + 40, 0);
    Store32(shared + 48, 0);
    const uint32_t kept = shared + 52;
    Call(ctx, base, memory_fill, kept, 0u, 608u);
    Call(ctx, base, memory_fill, kept, 0u, 608u);
    Store32(shared + 664, 0);
    const uint32_t wish = shared + 668;
    Call(ctx, base, memory_fill, wish, 0u, 608u);
    Call(ctx, base, memory_fill, wish, 0u, 608u);
    Call(ctx, base, memory_fill, shared + 44, 0u, 616u);
    Call(ctx, base, memory_fill, shared + 660, 0u, 616u);
    // The biggest size, and the functions of this type
    Store32(shared + 13664, 48);
    Store32(shared, kPlace);
    // Empty this part
    FillWords(shared + 1276, kNone, 16);
    // Nothing has arrived so far: the pieces that this console sends, and those that it gets
    Store32(shared + 1340, kNone);
    Call(ctx, base, memory_fill, shared + 1352, 0u, 6144u);
    Store32(shared + 7496, kNone);
    Store32(shared + 7504, kNone);
    Store32(shared + 7500, kNone);
    Call(ctx, base, memory_fill, shared + 7508, 0u, 6144u);
    Store32(shared + 13652, kNone);
    Store32(shared + 13660, kNone);
    Store32(shared + 13656, kNone);
    Store32(shared + 1344, kNone);
    Store32(shared + 1348, kNone);
    return shared;
})

// Makes the shared value for a map that somebody has changed. It goes over the network in pieces of 128 bytes.
//   In:  r3 shared: the shared value: +48 the map, +0xE0C8 the wish
// (name unconfirmed)
H3_REPLACE_INT(823F9F38, shared_changed_map_construct, {
    constexpr uint32_t kFunctions = 0x820464F8, kBaseFunctions = 0x82046548;
    const uint32_t shared = ctx.r3.u32;
    GuestFrame frame(ctx, base, 16);
    // Nothing is known yet: no number, no name, no session (see shared_values_name_all)
    Store32(shared + 16, kNone);
    Store32(shared + 20, kNone);
    Store32(shared + 4, kNone);
    Store32(shared + 8, 0);
    Store32(shared + 12, 0);
    // No console has the new value yet
    SetToZero(shared + 24, 16);
    Store32(shared + 40, 0);
    // First the functions that all shared values have, later its own; a compiler does this for every such object
    Store32(shared, kBaseFunctions);
    // An empty map for the value, and one for the wish
    Call(ctx, base, map_variant_construct, shared + 56);
    Call(ctx, base, map_variant_construct, shared + 0xE0D0);
    Call(ctx, base, memory_fill, shared + 48, 0u, 0xE098u);
    Call(ctx, base, memory_fill, shared + 0xE0C8, 0u, 0xE098u);
    Store32(shared, kFunctions);
    // 224 pieces of 128 bytes: that is as large as the packed map may be
    Store32(shared + 172484, 224);
    Call(ctx, base, shared_changed_map_clear_pieces, shared);
    return shared;
})

// Makes the shared value for the settings of the game that a film shows. It goes over the network in pieces of 128 bytes.
//   In:  r3 shared: the shared value: +48 the settings, +0xF848 the wish
// (name unconfirmed)
H3_REPLACE_INT(823FB098, shared_film_settings_construct, {
    constexpr uint32_t kFunctions = 0x820466A0, kBaseFunctions = 0x820466F0;
    const uint32_t shared = ctx.r3.u32;
    GuestFrame frame(ctx, base, 16);
    // Nothing is known yet: no number, no name, no session (see shared_values_name_all)
    Store32(shared + 16, kNone);
    Store32(shared + 20, kNone);
    Store32(shared + 4, kNone);
    Store32(shared + 8, 0);
    Store32(shared + 12, 0);
    // No console has the new value yet
    SetToZero(shared + 24, 16);
    Store32(shared + 40, 0);
    // First the functions that all shared values have, later its own; a compiler does this for every such object
    Store32(shared, kBaseFunctions);
    // Empty settings for the value, and for the wish
    Call(ctx, base, game_description_clear, shared + 56);
    Call(ctx, base, game_description_clear, shared + 0xF850);
    Call(ctx, base, memory_fill, shared + 48, 0u, 0xF818u);
    Call(ctx, base, memory_fill, shared + 0xF848, 0u, 0xF818u);
    Store32(shared, kFunctions);
    // 272 pieces of 128 bytes: that is as large as the packed settings may be
    Store32(shared + 196804, 272);
    Call(ctx, base, shared_film_settings_clear_pieces, shared);
    return shared;
})

// Makes the shared value for what a console needs to join another session.
//   In:  r3 shared: the shared value: +48 the data, +152 the wish, 104 bytes each
// (name unconfirmed)
H3_REPLACE_INT(823FBDF8, shared_join_data_construct, {
    constexpr uint32_t kFunctions = 0x82046730;
    const uint32_t shared = ctx.r3.u32;
    GuestFrame frame(ctx, base, 16);
    // Nothing is known yet: no number, no name, no session (see shared_values_name_all)
    Store32(shared + 16, kNone);
    Store32(shared + 20, kNone);
    Store32(shared + 4, kNone);
    Store32(shared + 8, 0);
    Store32(shared + 12, 0);
    // No console has the new value yet
    SetToZero(shared + 24, 16);
    Store32(shared + 40, 0);
    Store32(shared, kFunctions);
    // Neither a session to join nor a wish
    Call(ctx, base, memory_fill, shared + 48, 0u, 104u);
    Call(ctx, base, memory_fill, shared + 152, 0u, 104u);
    return shared;
})

// Empties the list of the 16 players who are there at the start of a game.
//   In:  r3 participants: the list, 296 bytes for each
// (name unconfirmed)
H3_REPLACE_INT(823FD0F0, participants_clear_all, {
    const uint32_t participants = ctx.r3.u32;
    constexpr uint32_t kPlayersAt = 136, kPlayerSize = 296, kPlayerCount = 16, kChosenSize = 200, kOtherSize = 72;
    GuestFrame frame(ctx, base, 48);
    for (uint32_t i = 0; i < kPlayerCount; ++i)
    {
        // What the player has chosen, and what else is known about them
        const uint32_t player = participants + kPlayersAt + i * kPlayerSize;
        Call(ctx, base, memory_fill, player, 0u, kChosenSize);
        Call(ctx, base, memory_fill, player + kChosenSize, 0u, kOtherSize);
        Store32(player + 232, kNone);
        Store32(player + 236, kNone);
    }
    return participants;
})

// Forgets all pieces of a changed map that were sent or have arrived.
//   In:  r3 shared: the shared value: {.., +0x1C160 the last piece that each of the 16 consoles has got, .., +0x1C1AC the packed map (28 KB), ..,
//        +0x231B8 the packed wish, .., +172484 how many pieces there may be}
// (name unconfirmed)
H3_REPLACE_INT(823FD158, shared_changed_map_clear_pieces, {
    const uint32_t shared = ctx.r3.u32;
    GuestFrame frame(ctx, base, 32);
    // No console has got a piece so far, and none of the wish has gone to the host
    FillWords(shared + 0x1C160, kNone, 16);
    Store32(shared + 115104, kNone);
    // The packed map, its size, its check sum and how many pieces it has: -1 is not known
    Call(ctx, base, memory_fill, shared + 0x1C1AC, 0u, 0x7000u);
    Store32(shared + 143788, kNone);
    Store32(shared + 143796, kNone);
    Store32(shared + 143792, kNone);
    // The same for the wish
    const uint32_t packedWish = shared + 0x231B8;
    Call(ctx, base, memory_fill, packedWish, 0u, 0x7000u);
    Store32(shared + 172472, kNone);
    Store32(shared + 172480, kNone);
    Store32(shared + 172476, kNone);
    // Which piece has arrived here last
    Store32(shared + 115108, kNone);
    Store32(shared + 115112, kNone);
    return packedWish;
})

// Forgets all pieces of a film's settings that were sent or have arrived.
//   In:  r3 shared: the shared value: {.., +0x1F060 the last piece that each of the 16 consoles has got, .., +0x1F0AC the packed settings (34 KB),
//        .., +0x278B8 the packed wish, .., +196804 how many pieces there may be}
// (name unconfirmed)
H3_REPLACE_INT(823FD230, shared_film_settings_clear_pieces, {
    const uint32_t shared = ctx.r3.u32;
    GuestFrame frame(ctx, base, 32);
    // No console has got a piece so far, and none of the wish has gone to the host
    FillWords(shared + 0x1F060, kNone, 16);
    Store32(shared + 127136, kNone);
    // The packed settings, their size, check sum and how many pieces they have: -1 is not known
    Call(ctx, base, memory_fill, shared + 0x1F0AC, 0u, 0x8800u);
    Store32(shared + 161964, kNone);
    Store32(shared + 161972, kNone);
    Store32(shared + 161968, kNone);
    // The same for the wish
    const uint32_t packedWish = shared + 0x278B8;
    Call(ctx, base, memory_fill, packedWish, 0u, 0x8800u);
    Store32(shared + 196792, kNone);
    Store32(shared + 196800, kNone);
    Store32(shared + 196796, kNone);
    // Which piece has arrived here last
    Store32(shared + 127140, kNone);
    Store32(shared + 127144, kNone);
    return packedWish;
})

// Finds the session of this console with a certain number. There are up to three: the group that stays together (the party), the session
// of the game, and one more.
//   In:  r3 sessions: the addresses of the three sessions
//        r4 sessionId: the number
//   Out: r3 = the session, or 0
// (name unconfirmed)
H3_REPLACE_INT(823FD310, sessions_find_by_id, {
    const uint32_t sessions = ctx.r3.u32, sessionId = ctx.r4.u32;
    GuestFrame frame(ctx, base, 48);
    uint32_t wanted = sessionId;
    // Compare the numbers of all that there are
    for (uint32_t index = 0; index < 3; ++index)
    {
        const uint32_t entry = sessions + index * 4;
        const uint32_t session = Load32(entry);
        // Not each of the three has to exist
        if (session == 0)
            continue;
        const uint32_t isIt = Call(ctx, base, session_has_id, session, wanted);
        if (True(isIt))
            return Load32((index << 2) + sessions);
    }
    return 0;
})
