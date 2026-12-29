// Functions for the settings of the network, for achievements, and for talking to the servers of the game (reports, uploads).
//
// They call other functions of the game or change its memory, in the same order as the original.
// H3Native/README.md explains how to read these functions; names are guesses.

#include "game/game_state_layout.h"
#include "objects/call_helpers.h"
#include "replace.h"
#include "types/shared_things_names.h"
#include "types/variables_matches.h"
#include "types/variables_menus.h"
#include "types/variables_network.h"
#include "types/variables_program.h"

#include <bit>
#include <cmath>
#include <cstdint>
#include <initializer_list>
#include <iterator>

H3_GAME_FUNCTION(82080608, system_milliseconds);
H3_GAME_FUNCTION(820807A0, game_is_playback);
H3_GAME_FUNCTION(82082070, csstrncpy);
H3_GAME_FUNCTION(820846A8, lock_take);
H3_GAME_FUNCTION(820847D0, lock_release);
H3_GAME_FUNCTION(82085528, datum_delete);
H3_GAME_FUNCTION(8208A4C8, user_is_signed_in);
H3_GAME_FUNCTION(8208A698, user_is_online_guest);
H3_GAME_FUNCTION(820932E8, wanted_file_get_state);
H3_GAME_FUNCTION(82183EF0, crc_checksum_buffer);
H3_GAME_FUNCTION(821ADBF8, file_open);
H3_GAME_FUNCTION(821AE008, file_close);
H3_GAME_FUNCTION(821AE220, file_read_bytes);
H3_GAME_FUNCTION(821AE380, file_get_size_by_name);
H3_GAME_FUNCTION(821AEC40, file_reference_make);
H3_GAME_FUNCTION(821B7030, user_is_present);
H3_GAME_FUNCTION(821EC2E8, data_initialize);
H3_GAME_FUNCTION(8220E770, system_task_cancel);
H3_GAME_FUNCTION(822859E8, shared_heap_allocate);
H3_GAME_FUNCTION(82285AA0, shared_heap_free);
H3_GAME_FUNCTION(8229F760, engine_get_shared_kind);
H3_GAME_FUNCTION(8229F7C0, engine_get_shared_entry);
H3_GAME_FUNCTION(823A0C80, network_transport_prepare);
H3_GAME_FUNCTION(823A23A0, session_states_dispose);
H3_GAME_FUNCTION(823A2EC8, session_setting_set);
H3_GAME_FUNCTION(823A3070, server_get_for_job);
H3_GAME_FUNCTION(823A3490, server_connection_mark_used);
H3_GAME_FUNCTION(823A3530, server_connection_end);
H3_GAME_FUNCTION(823A3610, server_connections_clear);
H3_GAME_FUNCTION(823A53C0, user_has_achievement);
H3_GAME_FUNCTION(823A6238, network_settings_set_usual_1);
H3_GAME_FUNCTION(823A6498, network_settings_set_usual_2);
H3_GAME_FUNCTION(823A6578, network_settings_set_usual_3);
H3_GAME_FUNCTION(823A74A0, network_cable_is_in);
H3_GAME_FUNCTION(823A74F8, network_begin);
H3_GAME_FUNCTION(823A7710, network_end);
H3_GAME_FUNCTION(823A7CE0, report_upload_failed);
H3_GAME_FUNCTION(823A7E28, report_upload_end);
H3_GAME_FUNCTION(823A7E88, report_upload_is_time_out);
H3_GAME_FUNCTION(823A8C48, build_date_make_text);
H3_GAME_FUNCTION(823ADA60, network_message_unpack);
H3_GAME_FUNCTION(823AF0D0, table384_new);
H3_GAME_FUNCTION(823B6A30, network_memory_dispose);
H3_GAME_FUNCTION(823CE808, session_close);
H3_GAME_FUNCTION(823D1EC8, shared_thing_make_for_entry);
H3_GAME_FUNCTION(823D20F0, shared_object_release);
H3_GAME_FUNCTION(823D2E50, connections_measure_dispose);
H3_GAME_FUNCTION(823D8C30, session_is_established_host);
H3_GAME_FUNCTION(823D8CA0, setting_may_be_asked_for);
H3_GAME_FUNCTION(823DA2E8, connection_close);
H3_GAME_FUNCTION(823DD420, life_cycle_change_state);
H3_GAME_FUNCTION(823ED6C8, session_parameter_set_number);
H3_GAME_FUNCTION(823EDC18, server_connections_reset);
H3_GAME_FUNCTION(823EDF20, network_ports_open);
H3_GAME_FUNCTION(823EDFC8, network_ports_close);
H3_GAME_FUNCTION(82402D88, game_search_dispose);
H3_GAME_FUNCTION(82403278, found_games_dispose);
H3_GAME_FUNCTION(824042A0, web_request_free);
H3_GAME_FUNCTION(824043A8, web_requests_reset);
H3_GAME_FUNCTION(82408238, stats_tasks_dispose);
H3_GAME_FUNCTION(824089F8, http_stream_is_busy);
H3_GAME_FUNCTION(82408A28, http_stream_open);
H3_GAME_FUNCTION(82408B50, stream_end_current);
H3_GAME_FUNCTION(82408BD8, http_stream_update);
H3_GAME_FUNCTION(82409838, shared_object_set_up);
H3_GAME_FUNCTION(82582530, CloseHandle);
H3_GAME_FUNCTION(8258E090, memory_copy);
H3_GAME_FUNCTION(8258E5C0, memory_fill);  // memset
H3_GAME_FUNCTION(8258F280, game_strncmp);  // strncmp
H3_GAME_FUNCTION(8259E540, Sleep);
H3_GAME_FUNCTION(8259FBF8, XEnumerate);
H3_GAME_FUNCTION(8259FFF0, XUserWriteAchievements);
H3_GAME_FUNCTION(825A02A0, XUserCreateAchievementEnumerator);

namespace
{
    using namespace h3::native::objects::call_helpers;
    using namespace h3::native::vars;
    namespace vars = h3::native::vars;
    namespace objects = h3::native::objects;
    namespace tls = h3::native::game::tls;  // the list of each thread: where the parts of the game's state are
    namespace shared_things = h3::native::shared_things;
    namespace ppc = h3::native::cseries::ppc;
    using h3::native::Call;
    using h3::native::CallIndirect;
    using h3::native::GuestFrame;
    using objects::Load16;
    using objects::Load32;
    using objects::Load8;
    using objects::ShiftBit;
    using objects::TlsSlot;

    // Where the addresses of some of the game's tables are in the thread's list

    // Places in the game's memory
    constexpr uint32_t kNumber0_65 = 0x820008C8;  // 0.65
    constexpr uint32_t kThird = 0x820008D8;  // 0.333333
    constexpr uint32_t kNumber0_66 = 0x82000960;  // 0.66
    constexpr uint32_t kNumber0_68 = 0x82000AEC;  // 0.68
    constexpr uint32_t kNineteenTwentieths = 0x8202215C;  // 0.95
    constexpr uint32_t kFourFifths = 0x82022510;  // 0.8
    constexpr uint32_t kThreeFifths = 0x82022514;  // 0.6
    constexpr uint32_t kThreeTenths = 0x82022518;  // 0.3
    constexpr uint32_t kSevenTenths = 0x820226CC;  // 0.7
    constexpr uint32_t kTwentieth = 0x82022838;  // 0.05
    constexpr uint32_t kThreeQuarters = 0x82022B14;  // 0.75
    constexpr uint32_t kHundred = 0x82022BA4;  // 100
    constexpr uint32_t kTwoAndHalf = 0x82022C0C;  // 2.5
    constexpr uint32_t kTwoFifths = 0x82022DB8;  // 0.4
    constexpr uint32_t kTenth = 0x82022DBC;  // 0.1
    constexpr uint32_t kFive = 0x82024264;  // 5
    constexpr uint32_t kThree = 0x820242D4;  // 3
    constexpr uint32_t kTwo = 0x820242D8;  // 2
    constexpr uint32_t kNine = 0x82024440;  // 9
    constexpr uint32_t kNumber0_73 = 0x820254D0;  // 0.73
    constexpr uint32_t kNineTenths = 0x820265BC;  // 0.9
    constexpr uint32_t kNumber0_35 = 0x820271BC;  // 0.35
    constexpr uint32_t kAchievementNumbers = 0x820271D0;  // the console's number of each of the 49 achievements
    constexpr uint32_t kNumber0_99 = 0x82028BEC;  // 0.99
    constexpr uint32_t kNumber0_16 = 0x8202908C;  // 0.16
    constexpr uint32_t kNumber0_72 = 0x82029730;  // 0.72
    constexpr uint32_t kNumber7_5 = 0x8202A320;  // 7.5
    constexpr uint32_t kThirty = 0x8202AF7C;  // 30
    constexpr uint32_t kTwelve = 0x8202B100;  // 12
    constexpr uint32_t kThreeTwentieths = 0x8202B10C;  // 0.15
    constexpr uint32_t kNumber0_82 = 0x8202B1FC;  // 0.82
    constexpr uint32_t kNumber0_24 = 0x820328E8;  // 0.24
    constexpr uint32_t kTwenty = 0x82032900;  // 20
    constexpr uint32_t kFifth = 0x8203385C;  // 0.2
    constexpr uint32_t kQuarter = 0x82033BC0;  // 0.25
    constexpr uint32_t kTextXUserCreateAch = 0x820445C0;  // the text "XUserCreateAchievementEnumerator"
    constexpr uint32_t kTextXUserWriteAchi = 0x820445E4;  // the text "XUserWriteAchievements"
    constexpr uint32_t kAchievementListFunctions = 0x8204462C;  // the functions of the task that asks for a user's achievements
    constexpr uint32_t kAchievementWriteFunctions = 0x82044650;  // the functions of the task that gives achievements
    constexpr uint32_t kTextDONE = 0x82044694;  // the text "DONE"
    constexpr uint32_t kTextUploadServerUploadAshx = 0x820446A8;  // the text "/upload_server/upload.ashx"
    constexpr uint32_t kTextCrashUpload = 0x820447C0;  // the text "crash upload"
    constexpr uint32_t kTextAt = 0x820447F0;  // the text "@"
    constexpr uint32_t kTextTransportQosAttempts = 0x82045904;  // the text "transport qos attempts"
    constexpr uint32_t kNumber0_000390625 = 0x82058644;  // 0.000390625
    constexpr uint32_t kTwoThirds = 0x82058648;  // 0.666667
    constexpr uint32_t kNumber0_79 = 0x8205864C;  // 0.79
    constexpr uint32_t kNumber0_04 = 0x82058650;  // 0.04
    constexpr uint32_t kNumber0_19 = 0x82058654;  // 0.19
    constexpr uint32_t kNumber0_63 = 0x82058658;  // 0.63
    constexpr uint32_t kNumber0_13 = 0x8205865C;  // 0.13
    constexpr uint32_t kNumber0_23 = 0x82058660;  // 0.23
    constexpr uint32_t kNumber0_83 = 0x82058664;  // 0.83
    constexpr uint32_t kNumber0_32 = 0x82058668;  // 0.32
    constexpr uint32_t kNumber0_55 = 0x8205866C;  // 0.55
    constexpr uint32_t kAboutTwoThirds = 0x82058670;  // 0.67
    constexpr uint32_t kNumber0_27 = 0x82058674;  // 0.27
    constexpr uint32_t kNumber0_51 = 0x82058678;  // 0.51
    constexpr uint32_t kNumber0_61 = 0x8205867C;  // 0.61
    constexpr uint32_t kNumber0_999 = 0x82058788;  // 0.999
    constexpr uint32_t kNumber0_994 = 0x8205878C;  // 0.994
    constexpr uint32_t kReportFile = 0x827AC705;  // the file that is being sent (272 bytes)
    constexpr uint32_t kAchievementWriteTask = 0x82808688;  // the work of giving achievements to a user, or 0
    constexpr uint32_t kNewAchievements = 0x82808690;  // for each user which achievements were just reached: one bit each, 2 words per user
    constexpr uint32_t kAchievementsUnknownReal = 0x828086B0;  // a number with a fraction, 0 at first (what it is for isn't known)
    constexpr uint32_t kSetting08BC0 = 0x82808BC0;  // a setting of the network
    constexpr uint32_t kSetting08BC4 = 0x82808BC4;  // a setting of the network
    constexpr uint32_t kSetting08BC8 = 0x82808BC8;  // a setting of the network
    constexpr uint32_t kSetting08BCC = 0x82808BCC;  // a setting of the network
    constexpr uint32_t kSetting08BD0 = 0x82808BD0;  // a setting of the network
    constexpr uint32_t kSetting08BD4 = 0x82808BD4;  // a setting of the network
    constexpr uint32_t kSetting08BDC = 0x82808BDC;  // a setting of the network
    constexpr uint32_t kSetting08BE8 = 0x82808BE8;  // a setting of the network
    constexpr uint32_t kSetting08BEC = 0x82808BEC;  // a setting of the network
    constexpr uint32_t kSetting08BF0 = 0x82808BF0;  // a setting of the network
    constexpr uint32_t kSetting08BF4 = 0x82808BF4;  // a setting of the network
    constexpr uint32_t kSetting08C00 = 0x82808C00;  // a setting of the network
    constexpr uint32_t kSetting08C04 = 0x82808C04;  // a setting of the network
    constexpr uint32_t kSetting08C08 = 0x82808C08;  // a setting of the network
    constexpr uint32_t kSetting08C0C = 0x82808C0C;  // a setting of the network
    constexpr uint32_t kSetting08C10 = 0x82808C10;  // a setting of the network
    constexpr uint32_t kSetting0955C = 0x8280955C;  // a setting of the network
    constexpr uint32_t kSetting09560 = 0x82809560;  // a setting of the network
    constexpr uint32_t kSessionNameLast = 0x82F24BEF;  // the last character of kSessionName, always 0
    constexpr uint32_t kUserAchievements = 0x83140BA8;  // which achievements each user has (one bit each)
    constexpr uint32_t kUserAchievements2 = 0x83140BAC;  // (the second part)
    constexpr uint32_t kMeasuringList = 0x8319A48C;  // the connections that are tested ("transport qos attempts"), or 0
}

// The leader of a group asks that the match begins. If this console is not the host, the wish is sent to it.
//   Out: r3 = 1 if it is asked
H3_REPLACE_INT(823A2B78, session_group_ask_to_start, {
    constexpr uint32_t kNoSession = 0, kAlone = 1;  // states; the second name is a guess
    GuestFrame frame(ctx, base, 32);
    if (Load32(kLifeCycleState) == kNoSession)
        return 0;
    if (Load32(kLifeCycleState) == kAlone)
        return 1;  // nobody has to be asked
    // Only the leader of the group may ask {.., +40 this console's place in the session, .., +44 its number, .., +19092 the leader's}
    const uint32_t session = Load32(kPartySession);
    if (Load32(session + 40) == kNone || Load32(session + 44) != Load32(session + 19092))
        return 0;
    // "The match begins" is one of the settings of the session. The host changes it by itself
    const uint32_t setting = session + 0x4F08;
    if (True(Call(ctx, base, session_is_established_host, setting)))
        return True(Call(ctx, base, session_parameter_set_number, setting, 1u)) ? 1 : 0;
    // Another console sends its wish to the host {+0 functions, .., +40 bits: 2 = a wish is under way, .., +60 the wish}
    if (!True(Call(ctx, base, setting_may_be_asked_for, setting)))
        return 0;
    const uint32_t bits = Load32(setting + 40), send = Load32(Load32(setting) + 4);
    Store32(setting + 60, 1);
    Store32(setting + 40, bits | 2);
    CallIndirect(ctx, base, send, setting, 0u, 0u, 0u, 0u, 0u, 1u);
    return 1;
})

// Goes to state 5 if the state now allows this.
//   Out: r3 = a leftover
// (name unconfirmed)
H3_REPLACE_INT(823A2C68, session_leave_if_state_allows, {
    const uint32_t leftover = ctx.r3.u32;
    GuestFrame frame(ctx, base, 16);
    if (((uint32_t(Load8(Load32(kLifeCycleStates + (Load32(kLifeCycleState) << 2)) + 16))) & 0x20) == 0)
        return leftover;
    Store8(frame.Address(0), 0);
    return Call(ctx, base, life_cycle_change_state, kLifeCycleState, 5u, 1u, frame.Address(0));
})

// Sets a setting of a session that has one switch. If this console is not the host, the wish is sent to it.
//   In:  r3 setting: the shared setting {+0 its functions, .., +12 the session, .., +40 bit 1 it is set, bit 2 a wish waits for the host, +44 the
//        value, +45 the wish}
//        r4 wanted: where the wanted switch is (one byte)
//   Out: r3 = 1 if it is set or asked
H3_REPLACE_INT(823A2E38, session_setting_ask, {
    const uint32_t setting = ctx.r3.u32, wanted = ctx.r4.u32;
    GuestFrame frame(ctx, base, 32);
    const uint32_t isHost = Call(ctx, base, session_is_established_host, setting);
    if (True(isHost))
        return Call(ctx, base, session_setting_set, setting, wanted);
    // Not the host: some settings may only be asked for by the leader
    const uint32_t mayAsk = Call(ctx, base, setting_may_be_asked_for, setting);
    if (!True(mayAsk))
        return 0;
    const uint32_t bits = Load32(setting + 40);
    const uint32_t functions = Load32(setting);
    // Remember the wish, and let the kind of setting (its second function) send it to the host
    Store8(setting + 45, Load8(wanted));
    const uint32_t function = Load32(functions + 4);
    Store32(setting + 40, bits | 2);
    CallIndirect(ctx, base, function, setting, wanted, 0u, 0u, 0u, 0u, functions, function);
    return 1;
})

// Sets a setting with two switches, if this console is the host and something is different. The answers of the others are forgotten.
//   In:  r3 setting: the shared setting {+0 its functions, .., +24 16 bytes: who has it already, +40 bit 1 it is set, +44 and +45 the two
//        switches}
//        r4 wanted: where the two wanted switches are (two bytes)
//   Out: r3 = 1 if this console is the host
H3_REPLACE_INT(823A2F98, session_ready_setting_set, {
    const uint32_t setting = ctx.r3.u32, wanted = ctx.r4.u32;
    GuestFrame frame(ctx, base, 32);
    if (!True(Call(ctx, base, session_is_established_host, setting)))
        return 0;
    // Only if something changes, or if nothing was set so far
    const uint32_t bits = Load32(setting + 40);
    if (Load8(setting + 44) == Load8(wanted) && Load8(setting + 45) == Load8(wanted + 1) && (bits & 1) != 0)
        return 1;
    Store8(setting + 45, Load8(wanted + 1));
    Store32(setting + 40, bits | 1);
    Store8(setting + 44, Load8(wanted));
    // Nobody has the new value yet: it must be sent to all. Then the kind of setting hears of it
    SetToZero(setting + 24, 16);
    CallMethod(ctx, base, setting, 0);
    return 1;
})

// Marks a connection to a server of the game as one that has worked. (Whoever uses it calls this when an answer has come.)
//   In:  r3 servers: the servers of the game {.., +160 16 connections of 60 bytes: +0 state (0 free, 1 new, 2 has worked), .., +8 the number of
//        the job}
//        r4 connection: the number of the job for which it was opened
//   Out: r3 = what the called function leaves
H3_REPLACE_INT(823A3490, server_connection_mark_used, {
    const uint32_t servers = ctx.r3.u32, connection = ctx.r4.u32;
    GuestFrame frame(ctx, base, 32);
    // From here on, no other thread may change it
    Call(ctx, base, lock_take, 28u);
    for (uint32_t place = 0; place < 16; ++place)
    {
        // Look at all 16 for the one with this number
        const uint32_t numberAt = servers + 168 + place * 60;
        if (Load32(numberAt - 8) == 0 || Load32(numberAt) != connection)
            continue;
        const uint32_t offset = place * 60;
        const uint32_t entry = offset + servers;
        if (Load32(entry + 160) == 1)
            Store32(entry + 160, 2);
        return Call(ctx, base, lock_release, 28u);
    }
    return Call(ctx, base, lock_release, 28u);
})

// Forgets all five addresses of servers and all sixteen connections.
//   In:  r3 servers: the servers of the game {.., +4 five addresses of 12 bytes: +0 which server, +4 address, +8 port, .., +160 16 connections of
//        60 bytes: +0 state, +4 the socket, +8 the job, +12 (byte) in use}
H3_REPLACE_INT(823A3610, server_connections_clear, {
    const uint32_t servers = ctx.r3.u32;
    // No address is known
    for (uint32_t i = 0; i < 5; ++i)
    {
        const uint32_t addressAt = servers + 8 + i * 12;
        Store32(addressAt - 4, kNone);
        Store32(addressAt, 0);
        Store16(addressAt + 4, 0);
    }
    // And no connection is open. (Nothing is closed here)
    for (uint32_t k = 0; k < 16; ++k)
    {
        const uint32_t connectionAt = servers + 164 + k * 60;
        Store32(connectionAt - 4, 0);
        Store32(connectionAt, kNone);
        Store32(connectionAt + 4, kNone);
        Store8(connectionAt + 8, 0);
    }
    return ctx.r3.u32;
})

// Forgets everything about the servers of the game: numbers, addresses and connections.
//   In:  r3 servers: the servers of the game {.., +4 the addresses, +64 how many, +72, +76, +80 80 bytes of numbers, +160 the connections}
H3_REPLACE_INT(823A3668, servers_reset, {
    const uint32_t servers = ctx.r3.u32;
    GuestFrame frame(ctx, base, 32);
    Store32(servers + 72, 0);
    Store32(servers + 76, 0);
    const uint32_t numbers = servers + 80;
    // Begin with everything 0
    Call(ctx, base, memory_fill, numbers, 0u, 80u);
    Store32(kServerIsWanted, 0);
    // State 2 or 3: a request to a server is still under way. Stop it first
    const uint32_t state = Load32(kServerQueueState);
    if (state == 2 || state == 3)
        Call(ctx, base, server_connections_reset);
    Call(ctx, base, server_connections_clear, servers);
    Store32(servers + 64, 0);
    return servers;
})

// Counts the letters of a text, but at most 200.
//   In:  r3 the text
//   Out: r3 = how many letters
H3_REPLACE_INT(823A3C30, text_get_length_200, {
    const uint32_t text = ctx.r3.u32;
    uint32_t length = 0;
    // The end of the text is a 0
    while (length < 200 && Load8(text + length) != 0)
        ++length;
    return length;
})

// Ends everything that has to do with the network: requests, tasks, sessions, connections, and the lists for them.
//   In:  nothing
//   Out: r3 = a leftover
H3_REPLACE_INT(823A46E8, networking_dispose, {
    constexpr uint32_t kRequests = 32, kGameEnds = 13;
    constexpr uint32_t kSessions = 3, kSessionSize = 0x68378, kSessionState = 424440;
    constexpr uint32_t kConnections = 32, kConnectionSize = 4328, kConnectionState = 2728;
    GuestFrame frame(ctx, base, 112);
    if (Load8(kNetworkIsReady) == 0)
        return ctx.r3.u32;
    const auto Clear = [&](uint32_t at, uint32_t size) { Call(ctx, base, memory_fill, at, 0u, size); };
    const auto Cancel = [&](uint32_t task) { Call(ctx, base, system_task_cancel, task); };
    // Ends an object with the first one of its functions, and gives its memory back
    const auto Delete = [&](uint32_t object) {
        CallMethod(ctx, base, object, 0, 0u);
        Call(ctx, base, shared_heap_free, object);
    };

    // The requests to web servers, and the connections to the game's servers
    for (uint32_t i = 0; i < kRequests; ++i)
        Call(ctx, base, web_request_free, i, kGameEnds);
    Call(ctx, base, web_requests_reset);
    // The work that the console does for messages and invitations
    Cancel(kMessageTask);
    Cancel(kInviteTask);
    Store32(kServerIsWanted, 0);
    if (const uint32_t state = Load32(kServerQueueState); state == 2 || state == 3)
        Call(ctx, base, server_connections_reset);
    Cancel(Load32(kServerQueue));
    Call(ctx, base, server_connections_reset);
    Delete(Load32(kServerQueue));
    Store32(kServerQueue, 0);
    Clear(kSigningKeys, 128);

    // The tasks that do something in the background
    Delete(Load32(kStatisticsRequest));
    Store32(kStatisticsAreReady, 0);
    Store32(kStatisticsRequest, 0);
    Call(ctx, base, stats_tasks_dispose);
    Delete(Load32(kSessionSearch));
    Delete(Load32(kSessionByIdSearch));
    Store32(kSearchesAreReady, 0);
    Store32(kSessionSearch, 0);
    Store32(kSessionByIdSearch, 0);
    Store8(kNetworkQuality, 0);
    Clear(kNetworkSaves, 9512);
    Clear(kHistoryRequest, 408);
    Store32(kHistoryUser, kNone);
    Clear(kOwnReports, 2496);

    // The states of the sessions, and the search for games
    Call(ctx, base, session_states_dispose);
    Call(ctx, base, game_search_dispose);
    // What was fetched from the network, and the places of the work that waits
    Clear(kOnlineCache, 0xC6C8);
    for (const uint32_t at : {kLocalSearch, kLocalSearchMessages, kLocalSearchFound, kLocalSearchNumber, kLocalSearchRoom})
        Store64(at, 0);
    if ((Load8(kFoundGameBits) & 1) != 0)
        Call(ctx, base, found_games_dispose);

    // The three sessions {.., +4, +8, +12 what manages them, +16 the place there, +20, +24, ..}
    for (uint32_t i = 0; i < kSessions; ++i)
    {
        const uint32_t session = Load32(kNetworkObservers) + i * kSessionSize;
        if (const uint32_t manager = Load32(session + 12); manager != 0)
            Store32(manager + Load32(session + 16) * 4, 0);
        if (Load32(session + kSessionState) != kNone)
        {
            Store32(session + 426768, 1);
            Call(ctx, base, session_close, session);
        }
        Store32(session + kSessionState, kNone);
        Store32(session + 24, kNone);
        Store32(session + 20, 0);
        Store32(session + 4, 0);
        Store32(session + 8, 0);
    }

    // All connections, and the four who use them (8 bytes each)
    const uint32_t connections = Load32(kNetworkConnections);
    for (uint32_t i = 0; i < kConnections; ++i)
        if (Load32(connections + kConnectionState + i * kConnectionSize) != 0)
            Call(ctx, base, connection_close, connections, i);
    for (uint32_t i = 0; i < 4; ++i)
    {
        Store32(connections + 20 + i * 8, 0);
        Store32(connections + 24 + i * 8, kNone);
    }
    Store32(connections + 16, 0);
    Store32(connections + 12, 0);
    Store32(connections, 0);
    Clear(Load32(kNetworkValueTypes), 1504);
    Clear(kSystemSessions, 0x31C0);

    // The lists that name each other: take each one out of the other
    if (Load32(kSimulationMemory) != 0)
        Store32(kSimulationMemory, 0);
    if (const uint32_t views = Load32(kSimulationViewParts); views != 0)
    {
        Store8(views + 41, 0);
        Store32(kSimulationViewParts, 0);
    }
    // The part that handles messages, and the one that lets them in
    const uint32_t watcher = Load32(kNetworkMessageHandler);
    const bool isWatching = Load8(watcher) != 0;
    Store8(kSimulationIsDistributed, 0);
    if (isWatching)
    {
        if (const uint32_t watched = Load32(watcher + 12); watched != 0)
        {
            Store32(watched + 16, 0);
            Store32(watcher + 12, 0);
        }
        Store32(watcher + 20, 0);
        Store32(watcher + 8, 0);
        Store32(watcher + 4, 0);
        Store8(watcher, 0);
    }
    if (const uint32_t observer = Load32(kNetworkMessageGates); Load8(observer + 4) != 0)
    {
        if (const uint32_t observed = Load32(observer + 8); observed != 0)
        {
            Store32(observed + 24, 0);
            Store32(observer + 8, 0);
        }
        Store32(observer + 16, 0);
        Store32(observer + 12, 0);
        Store8(observer + 4, 0);
    }
    Clear(Load32(kNetworkMessageTypes), 1656);

    // At last the two ports, and the memory
    const uint32_t ports = Load32(kNetworkLinks);
    Call(ctx, base, network_ports_close, ports);
    Store32(ports + 24, 0);
    Store8(ports, 0);
    Store32(kNetworkObservers, 0);
    Store8(kNetworkIsReady, 0);
    for (const uint32_t at : {kNetworkLinks, kNetworkMessageTypes, kNetworkMessageGates, kNetworkMessageHandler, kNetworkConnections})
        Store32(at, 0);
    Call(ctx, base, network_memory_dispose);
    Clear(kNetworkSettings, 5704);
    return ctx.r3.u32;
})

// Opens the ports of the network when a level begins.
//   In:  r3 leftover: only returned if the network isn't ready
//   Out: r3 = a leftover
// (name unconfirmed)
H3_REPLACE_INT(823A4B10, networking_begin_level, {
    const uint32_t leftover = ctx.r3.u32;
    // Without a network there is nothing to do
    if (Load8(kNetworkIsReady) == 0)
        return leftover;
    const uint32_t ports = Load32(kNetworkLinks);
    if (ports == 0)
        return 0;
    return Call(ctx, base, network_ports_open, ports);
})

// Does nothing.
H3_REPLACE_INT(823A4B34, unused_function_823a4b34, {
    return ctx.r3.u32;
})

// Closes the ports of the network when a level ends, and lets the connections end theirs.
//   In:  r3 leftover: only returned if the network isn't ready
//   Out: r3 = a leftover
// (name unconfirmed)
H3_REPLACE_INT(823A4B38, networking_end_level, {
    const uint32_t leftover = ctx.r3.u32;
    GuestFrame frame(ctx, base, 16);
    // Without a network there is nothing to do
    if (Load8(kNetworkIsReady) == 0)
        return leftover;
    const uint32_t ports = Load32(kNetworkLinks);
    uint32_t leftNow = ports;
    if (ports != 0)
    {
        leftNow = Call(ctx, base, network_ports_close, ports);
    }
    // In the end the connections: they forget that a level was running (+138761)
    const uint32_t connections = Load32(kNetworkConnections);
    if (connections == 0)
        return leftNow;
    // No connection belongs to a level now
    Store8(connections + 138761, 0);
    return leftNow;
})

// Gives the name of a task of the console: "XUserCreateAchievementEnumerator", which lists the achievements of a user.
//   Out: r3 = the name
H3_REPLACE_INT(823A4BA0, achievement_list_get_name, {
    return kTextXUserCreateAch;
})

// Asks the console which achievements a user has.
//   In:  r3 task: the task {.., +8 the user, +12 the list that the console makes, +16 the room for it}
//        r4 overlapped: gets told when it is done
//   Out: r3 = 0, or an error
H3_REPLACE_INT(823A4BB0, achievement_list_start, {
    const uint32_t task = ctx.r3.u32, overlapped = ctx.r4.u32;
    GuestFrame frame(ctx, base, 48);
    const uint32_t user = Load32(task + 8);
    const uint32_t offset = user * 2512;
    // Forget what was known. One bit for each achievement, 2,512 bytes per user
    Store32(kUserAchievements + offset, 0);
    Store32(kUserAchievements2 + offset, 0);
    const uint32_t isSignedIn = Call(ctx, base, user_is_signed_in, offset + kConsoleUsers);
    // "Unspecified error"
    if (!True(isSignedIn))
        return 0x80004005;
    // For the whole account (0 stands for itself), 49 achievements at most, without pictures (32: only names and state)
    const uint32_t enumeratorAt = task + 12;
    const uint32_t error = Call(ctx, base, XUserCreateAchievementEnumerator, 0u, Load32(task + 8), 0u, 32u, 0u, 49u, frame.Address(0),
        enumeratorAt);
    if (error != 0)
        return error;
    // 36 bytes for each of the 49. (More than that: something is wrong, 8 means "no memory")
    if (Load32(frame.Address(0)) > 1764)
        return 8;
    const uint32_t buffer = Call(ctx, base, shared_heap_allocate, 1764u);
    Store32(task + 16, buffer);
    if (buffer == 0)
        return 8;
    return Call(ctx, base, XEnumerate, Load32(task + 12), buffer, 1764u, 0u, overlapped);
})

// Takes the answer of the console: marks each achievement that the user has.
//   In:  r3 the task: +8 the user, +16 the list
//        r4 count: how many there are
H3_REPLACE_INT(823A4C88, achievement_list_take_results, {
    const uint32_t task = ctx.r3.u32, count = ctx.r4.u32;
    constexpr uint32_t kMost = 49;
    const uint32_t user = Load32(task + 8), listed = int32_t(count) > int32_t(kMost) ? kMost : count;
    // Go through the list of the console: 36 bytes for each achievement {its number, .., +20 the points for it, .., +32 bits}
    for (uint32_t i = 0; int32_t(i) < int32_t(listed); ++i)
    {
        const uint32_t entry = Load32(task + 16) + i * 36;
        Store32(kAchievementPoints + i * 4, Load32(entry + 20));
        // Was this one reached already? Then look for its number in the game's own list
        if ((Load32(entry + 32) & 0x20000) == 0)
            continue;
        const uint32_t number = Load32(entry);
        uint32_t achievement = 0;
        while (achievement < kMost && Load32(kAchievementNumbers + achievement * 4) != number)
            ++achievement;
        if (achievement == kMost)
            continue;
        // Note it: one bit for each from +2496 of the user on
        const uint32_t word = user * 2512 + kConsoleUsers + 2496 + (achievement >> 5) * 4;
        Store32(word, Load32(word) | ShiftBit(achievement & 31));
    }
    return ctx.r3.u32;
})

// Gives back what the task for listing achievements has used.
//   In:  r3 task: the task {.., +12 the list that the console made, +16 the room for it}
//   Out: r3 = a leftover
H3_REPLACE_INT(823A4D80, achievement_list_free, {
    const uint32_t task = ctx.r3.u32;
    GuestFrame frame(ctx, base, 16);
    // The list that the console makes: end it
    const uint32_t enumerator = Load32(task + 12);
    if (enumerator != 0 && enumerator != kNone)
    {
        Call(ctx, base, CloseHandle, enumerator);
        Store32(task + 12, kNone);
    }
    // And the room for the answer
    const uint32_t buffer = Load32(task + 16);
    if (buffer == 0)
        return 0;
    const uint32_t wasFreed = Call(ctx, base, shared_heap_free, buffer);
    Store32(task + 16, 0);
    return wasFreed;
})

// Gives the name of a task of the console: "XUserWriteAchievements", which gives achievements to a user.
//   Out: r3 = the name
H3_REPLACE_INT(823A4DE0, achievement_write_get_name, {
    return kTextXUserWriteAchi;
})

// Gives achievements to a user: makes a list with the console's numbers and hands it over.
//   In:  r3 the task: +8 the user, +12 one bit for each achievement, +20 the list
//        r4 overlapped: tells when it is done
//   Out: r3 = 0, or an error
H3_REPLACE_INT(823A4DF0, achievement_write_start, {
    const uint32_t task = ctx.r3.u32, overlapped = ctx.r4.u32;
    constexpr uint32_t kMost = 49, kUnspecifiedError = 0x80004005;
    GuestFrame frame(ctx, base, 48);
    const uint32_t userData = Load32(task + 8) * 2512 + kConsoleUsers;
    // One bit for each achievement that shall be given, from +12 of the task on
    const auto IsWanted = [&](uint32_t i) { return (Load32(task + 12 + (i >> 5) * 4) & ShiftBit(i & 31)) != 0; };
    // Note them as reached (from +2496 of the user on) and count them
    uint32_t count = 0;
    for (uint32_t i = 0; i < kMost; ++i)
    {
        if (!IsWanted(i))
            continue;
        const uint32_t word = userData + 2496 + (i >> 5) * 4;
        Store32(word, Load32(word) | ShiftBit(i & 31));
        ++count;
    }
    if (count == 0)
        return kUnspecifiedError;
    // Make the list for the console
    const uint32_t list = Call(ctx, base, shared_heap_allocate, count * 8);
    Store32(task + 20, list);
    if (list == 0)
        return 8;
    // Each achievement has a number of its own in the console's list, 0 if it has none. The list gets 8 bytes for each: {the user, that number}
    uint32_t place = 0;
    for (uint32_t i = 0; i < kMost; ++i)
    {
        if (!IsWanted(i))
            continue;
        const uint32_t consoleNumber = Load32(kAchievementNumbers + i * 4);
        if (consoleNumber == 0)
        {
            --count;
            continue;
        }
        Store32(Load32(task + 20) + place, Load32(task + 8));
        Store32(Load32(task + 20) + place + 4, consoleNumber);
        place += 8;
    }
    // Hand the list to the console, if the user is still there
    if (int32_t(count) <= 0 || !True(Call(ctx, base, user_is_signed_in, userData)))
        return kUnspecifiedError;
    return Call(ctx, base, XUserWriteAchievements, count, Load32(task + 20), overlapped);
})

// Gives back the list of the task for giving achievements.
//   In:  r3 task: the task {.., +20 the list}
//   Out: r3 = a leftover
H3_REPLACE_INT(823A4F78, achievement_write_free, {
    const uint32_t task = ctx.r3.u32;
    GuestFrame frame(ctx, base, 16);
    // The list that was handed to the console
    const uint32_t list = Load32(task + 20);
    if (list == 0)
        return 0;
    const uint32_t wasFreed = Call(ctx, base, shared_heap_free, list);
    Store32(task + 20, 0);
    return wasFreed;
})

// Prepares the two tasks for achievements at the start of the game: one asks the console for the list, the other gives new ones.
//   Out: r3 = the second task, or 0 if there was no room
H3_REPLACE_INT(823A4FB8, achievements_initialize, {
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 32);
    // The task that asks for the list
    const uint32_t listTask = Call(ctx, base, shared_heap_allocate, 24u);
    if (listTask == 0)
        Store32(kAchievementTask, 0);
    else
    {
        Store16(listTask + 4, 0);
        Store16(listTask + 6, 0);
        Store32(listTask + 8, kNone);
        Store32(listTask + 12, 0);
        Store32(listTask + 16, 0);
        Store32(listTask + 20, 0);
        Store32(listTask, kAchievementListFunctions);
        Store32(kAchievementTask, listTask);
    }
    // The task that gives an achievement
    // Each task {+0 its functions, +4 and +6 state, +8 the user (none), +12 to +20 what it needs}
    const uint32_t writeTask = Call(ctx, base, shared_heap_allocate, 24u);
    if (writeTask == 0)
        Store32(kAchievementWriteTask, 0);
    else
    {
        Store16(writeTask + 4, 0);
        Store16(writeTask + 6, 0);
        Store32(writeTask + 8, kNone);
        Store32(writeTask, kAchievementWriteFunctions);
        Store32(writeTask + 12, 0);
        Store32(writeTask + 16, 0);
        Store32(writeTask + 20, 0);
        Store32(writeTask + 12, 0);
        Store32(writeTask + 16, 0);
        Store32(kAchievementWriteTask, writeTask);
    }
    // Which achievements each user has got so far (one bit each)
    for (uint32_t user = 0; user < 4; ++user)
    {
        const uint32_t bitsAt = kNewAchievements + user * 8;
        Store8(kAchievementsAreNew + user, 0);
        Store32(bitsAt, 0);
        Store32(bitsAt + 4, 0);
    }
    // (What this number is for isn't known)
    StoreFloat(kAchievementsUnknownReal, Real(kZero));
    return writeTask;
})

// Deletes the two tasks for achievements at the end of the game.
//   In:  r3 leftover: only returned if there is nothing to delete
//   Out: r3 = a leftover
H3_REPLACE_INT(823A50C0, achievements_dispose, {
    const uint32_t leftover = ctx.r3.u32;
    GuestFrame frame(ctx, base, 32);
    const uint32_t listTask = Load32(kAchievementTask);
    uint32_t left = leftover;
    // The first function of a task ends it
    if (listTask != 0)
    {
        CallMethod(ctx, base, listTask, 0, 0u);
        const uint32_t wasFreed = Call(ctx, base, shared_heap_free, listTask);
        Store32(kAchievementTask, 0);
        left = wasFreed;
    }
    // The same for the other one
    const uint32_t writeTask = Load32(kAchievementWriteTask);
    if (writeTask == 0)
        return left;
    CallMethod(ctx, base, writeTask, 0, 0u);
    const uint32_t wasFreed = Call(ctx, base, shared_heap_free, writeTask);
    Store32(kAchievementWriteTask, 0);
    return wasFreed;
})

// Says whether a user has an achievement, or gets it just now.
//   In:  r3 user: which user, 0 to 3
//        r4 achievement: the number of the achievement
//   Out: r3 = 1 or 0
H3_REPLACE_INT(823A53C0, user_has_achievement, {
    const uint32_t user = ctx.r3.u32, achievement = ctx.r4.u32;
    constexpr uint32_t kAchievements = 49, kUserSize = 2512, kNewSize = 8;
    // One bit for each achievement, in words of 32 bits
    const auto HasBit = [&](uint32_t bits) {
        return (Load32(bits + uint32_t(int32_t(achievement) >> 5) * 4) & ShiftBit(achievement & 31)) != 0;
    };
    // The console's own list, or given to the user since the game has begun
    if (achievement < kAchievements && HasBit(kUserAchievements + user * kUserSize))
        return 1;
    return HasBit(kNewAchievements + user * kNewSize) ? 1 : 0;
})

// Gives an achievement to a user, if the user has none yet; not while a film is played.
//   In:  r3 user: which user, 0 to 3
//        r4 achievement: the number of the achievement
//   Out: r3 = a leftover
// (name unconfirmed)
H3_REPLACE_INT(823A5458, user_give_achievement, {
    const uint32_t user = ctx.r3.u32, achievement = ctx.r4.u32;
    GuestFrame frame(ctx, base, 32);
    // Not while a film is played: it was done before
    const uint32_t isFilm = Call(ctx, base, game_is_playback);
    if (True(isFilm))
        return isFilm;
    const uint32_t offset = user * 2512;
    const uint32_t userData = offset + kConsoleUsers;
    // Guests can't get achievements, and neither can users of bit 4 (a guest at this console)
    const uint32_t isPresent = Call(ctx, base, user_is_present, userData);
    if (!True(isPresent))
        return isPresent;
    const uint32_t isBlocked = Call(ctx, base, user_is_online_guest, userData);
    if (True(isBlocked))
        return isBlocked;
    if (((uint32_t(Load16(kConsoleUsers + offset)) >> 2) & 1) != 0)
        return isBlocked;
    // Not twice
    const uint32_t hasIt = Call(ctx, base, user_has_achievement, user, achievement);
    if (True(hasIt))
        return hasIt;
    // Note it: one bit for each achievement, 2 words for each user. The task that gives achievements looks here
    const uint32_t userWords = user << 1;
    const uint32_t wordNumber = uint32_t(int32_t(achievement) >> 5);
    const uint32_t wordPlace = userWords + wordNumber;
    const uint32_t wordOffset = wordPlace << 2;
    Store32(kNewAchievements + wordOffset, ShiftBit(achievement & 0x1F) | Load32(kNewAchievements + wordOffset));
    return hasIt;
})

// Sets the usual values of settings of the network, first part: limits for how much may be sent.
H3_REPLACE_INT(823A6238, network_settings_set_usual_1, {
    // One entry for each kind of event: {+0 a fixed worth, +4 for how many milliseconds an event stays worth sending (-1: always), +8 up to
    // which distance it counts at all, +12 what a far one is worth, +16 what a near one is worth}. event_get_worth reads the worths, and
    // whoever sends an event reads the time. If there isn't enough room for all, the events with the highest worth go first
    constexpr uint32_t kEventBytes = 20;
    struct ByDistance
    {
        uint32_t far, near, milliseconds;
    };
    struct Fixed
    {
        uint32_t worth, milliseconds;
    };
    // Events that matter less if they happen far away
    static constexpr ByDistance kByDistance[] = {
        { kQuarter, kNumber0_73, 3000 },     // 0: damage
        { kTenth, kNumber0_73, 3000 },      // 1: an effect on a part of a thing
        { kTenth, kNumber0_73, 5000 },      // 2
        { kNumber0_27, kNumber0_73, 5000 },     // 3: a shot that sticks to something
        { kTenth, kNumber0_73, 5000 },      // 4: an explosion
        { kTenth, kNumber0_73, 5000 },      // 5: a shot that hits
        { kTenth, kNumber0_73, 5000 },      // 6: a shot that hits
        { kNumber0_16, kNumber0_73, 3000 },     // 7: a message for the players
        { kFifth, kNumber0_73, 5000 },      // 8: somebody climbs onto a vehicle
        { kThreeTwentieths, kNumber0_73, 5000 },     // 9: a thing was picked up or given
        { kFifth, kSevenTenths, 1000 },       // 10: a change at one place of a thing
        { kThreeTwentieths, kNumber0_73, 5000 },     // 11
        { kHalf, kThreeQuarters, 5000 },           // 12: somebody leaves a seat
        { kNumber0_51, kThreeQuarters, 1500 },     // 13
        { kThreeTenths, kSevenTenths, 5000 },       // 14: a weapon is reloaded
        { kHalf, kThreeQuarters, 5000 },           // 15: a grenade or a piece of equipment is taken out
        { kHalf, kThreeQuarters, 5000 },           // 16: a shot, or a blow
    };
    // Events that always matter the same, mostly questions to the host and their answers
    static constexpr Fixed kFixed[] = {
        { kThreeQuarters, 5000 },                  // 17: picking up a weapon
        { kSevenTenths, kNone },                  // 18: asking to pick up a weapon
        { kSevenTenths, kNone },                  // 19: asking to drop a weapon
        { kThreeFifths, 5000 },                   // 20: getting into a vehicle
        { kNumber0_35, 5000 },                  // 21: a new team for a thing
        { kThreeQuarters, 5000 },                  // 22
        { kNumber0_68, 5000 },                  // 23: asking to throw a grenade
        { kThreeFifths, 5000 },                   // 24: a throw
        { kThreeFifths, 5000 },                   // 25: asking for the damage of a blow
        { kThreeQuarters, 5000 },                  // 26
        { kNineTenths, 10000 },                  // 27: throwing somebody out of the game
        { kNumber0_61, 10000 },                 // 28: whom a dead player watches
        { kThreeQuarters, 5000 },                  // 29
        { kThreeQuarters, 5000 },                  // 30
        { kNumber0_65, 5000 },                  // 31: asking how many one may carry
        { kThreeTenths, 5000 },                   // 32
        { kSevenTenths, kNone },                  // 33: asking the host for a change
    };
    ppc::FlushModeOff flushModeOff(ctx);
    uint32_t entry = kEventWorth;
    for (const ByDistance& event : kByDistance)
    {
        // The fixed worth stays 0, so the distance decides
        Store32(entry + 4, event.milliseconds);
        StoreFloat(entry + 8, Real(kHundred));
        StoreFloat(entry + 12, Real(event.far));
        StoreFloat(entry + 16, Real(event.near));
        entry += kEventBytes;
    }
    for (const Fixed& event : kFixed)
    {
        StoreFloat(entry, Real(event.worth));
        Store32(entry + 4, event.milliseconds);
        entry += kEventBytes;
    }
    return ctx.r3.u32;
})

// Sets the usual values of settings of the network, second part: how important each kind of message is.
H3_REPLACE_INT(823A6498, network_settings_set_usual_2, {
    // One entry for each kind of shared thing (types/shared_things_names.h): how important it is that the other consoles get to know about a new
    // one {a fixed worth, or 0 if it depends on the distance; +4 up to which distance it counts, +8 what a far one is worth, +12 a near one, ..}
    constexpr uint32_t kThings = kMakingWorth, kThingSize = 76;
    struct ByDistance
    {
        uint32_t kind, far, near;
    };
    static constexpr ByDistance kByDistance[] = {
        {shared_things::kGamePlayer, kHalf, kFourFifths},
        {shared_things::kUnit, kHalf, kFourFifths},
        {shared_things::kProjectile, kTwoFifths, kFourFifths},
        {shared_things::kVehicle, kNumber0_35, kFourFifths},
        {shared_things::kWeapon, kTenth, kFourFifths},
        {shared_things::kItem, kTenth, kSevenTenths},
        {shared_things::kGeneric, kTenth, kSevenTenths},
        {shared_things::kDevice, kTenth, kNumber0_65},
        {shared_things::kBreakableSurfaceGroup, kTenth, kNumber0_65},
        {shared_things::kMapVariant, kTenth, kNumber0_65},
        {shared_things::kGenericGarbage, kTenth, kThreeFifths},
    };
    ppc::FlushModeOff flushModeOff(ctx);
    // The rules of the game and the points always matter the same
    for (uint32_t kind = shared_things::kSlayerGlobals; kind <= shared_things::kVipGlobals; ++kind)
        StoreFloat(kThings + kind * kThingSize, Real(kSevenTenths));
    StoreFloat(kThings + shared_things::kStatistics * kThingSize, Real(kSevenTenths));
    for (const ByDistance& thing : kByDistance)
    {
        const uint32_t entry = kThings + thing.kind * kThingSize;
        StoreFloat(entry + 4, Real(kHundred));
        StoreFloat(entry + 8, Real(thing.far));
        StoreFloat(entry + 12, Real(thing.near));
    }
    return ctx.r3.u32;
})

// Sets the usual values of settings of the network, third part: how the importance changes with time and distance.
H3_REPLACE_INT(823A6578, network_settings_set_usual_3, {
    // One entry for each kind of shared thing (76 bytes): how much it matters to a console to hear about its changes.
    // shared_thing_get_changing_worth reads it:
    //   +4 up to which distance it counts. From that comes a nearness, 0 to 1
    //   +8 and +12: at the lower nearness the pause between two packets is the longest (+20), at the higher one the shortest (+16)
    //   +24 and +28 the worth of a far and a near one during the pause, +36 and +40 after it, +44 once +32 milliseconds have gone by
    //   +48, +52 and +56 are only used by single kinds
    constexpr uint32_t kThingBytes = 76, kCharacter = 14, kWeapon = 18, kLongAgo = 1000;
    struct Thing
    {
        uint32_t lowerNearness, shortestPause, longestPause, soonFar, soonNear, laterFar, laterNear, longAgo;
    };
    // The first 10 kinds are all alike
    static constexpr uint32_t kAlike = 10;
    static constexpr Thing kUsual = { kThreeFifths, 0, 1000, kTwentieth, kFifth, kFifth, kAboutTwoThirds, kFourFifths };
    static constexpr Thing kOthers[] = {
        { kThreeFifths, 0, 1000, kTenth, kFifth, kNumber0_35, kAboutTwoThirds, kFourFifths },      // 10
        { kThreeFifths, 0, 1000, kTenth, kFifth, kNumber0_35, kAboutTwoThirds, kFourFifths },      // 11
        { kThreeFifths, 0, 1000, kTwentieth, kFifth, kFifth, kNumber0_63, kFourFifths },      // 12
        { kFourFifths, 200, 1000, kTenth, kNumber0_24, kThreeTenths, kAboutTwoThirds, kNumber0_83 },   // 13
        { kThreeFifths, 0, 800, kNumber0_32, kNumber0_55, kNumber0_55, kSevenTenths, kNumber0_83 },     // 14: a character
        { kFourFifths, 200, 1000, kTenth, kNumber0_23, kThreeTenths, kAboutTwoThirds, kNumber0_82 },   // 15
        { kFourFifths, 200, 1000, kTenth, kNumber0_23, kThreeTenths, kAboutTwoThirds, kNumber0_82 },   // 16
        { kThreeFifths, 200, 1000, kNumber0_04, kNumber0_19, kNumber0_19, kThreeFifths, kNumber0_79 },  // 17
        { kThreeFifths, 0, 800, kQuarter, kNumber0_55, kNumber0_55, kSevenTenths, kNumber0_83 },     // 18: a weapon
        { kThreeFifths, 0, 500, kThreeTenths, kThreeFifths, kThreeFifths, kNumber0_73, kNumber0_82 },       // 19: a shot
        { kFourFifths, 200, 1000, kTenth, kNumber0_23, kFifth, kNumber0_72, kNumber0_82 },   // 20
        { kFourFifths, 200, 1000, kNumber0_13, kNumber0_23, kNumber0_23, kAboutTwoThirds, kFourFifths },  // 21
    };
    ppc::FlushModeOff flushModeOff(ctx);
    for (uint32_t kind = 0; kind < kAlike + std::size(kOthers); ++kind)
    {
        const Thing& thing = kind < kAlike ? kUsual : kOthers[kind - kAlike];
        const uint32_t entry = kChangingWorth + kind * kThingBytes;
        StoreFloat(entry + 4, Real(kHundred));
        StoreFloat(entry + 8, Real(thing.lowerNearness));
        StoreFloat(entry + 12, Real(kOne));
        Store32(entry + 16, thing.shortestPause);
        Store32(entry + 20, thing.longestPause);
        StoreFloat(entry + 24, Real(thing.soonFar));
        StoreFloat(entry + 28, Real(thing.soonNear));
        Store32(entry + 32, kLongAgo);
        StoreFloat(entry + 36, Real(thing.laterFar));
        StoreFloat(entry + 40, Real(thing.laterNear));
        StoreFloat(entry + 44, Real(thing.longAgo));
    }

    // A character: its own player's console must always know, and so must everybody after some changes. A weapon in somebody's hands
    // matters a little more
    const uint32_t character = kChangingWorth + kCharacter * kThingBytes;
    StoreFloat(character + 48, Real(kNineTenths));
    StoreFloat(character + 52, Real(kNineTenths));
    StoreFloat(kChangingWorth + kWeapon * kThingBytes + 56, Real(kTenth));
    return ctx.r3.u32;
})

// Sets the usual values of settings of the network: how good a connection must be, how long to wait, and the three other parts.
H3_REPLACE_INT(823A68F8, network_settings_set_usual_numbers, {
    // Where a setting is, and what it gets: a whole number, or the address of a number with a fraction
    struct Setting
    {
        uint32_t address, number;
    };
    static constexpr Setting kWithFraction[] = {
        // What is important to a player. The first four: something that the player looks at (the cosine of the angle to the middle of the
        // picture, and what it is worth at least), without and with a zoom
        {kSightCosine, kNumber0_994}, {kSightCosineZoomed, kNumber0_999}, {kSightWorth, kNineteenTwentieths}, {kSightWorthZoomed, kOne},
        // Voices: up to where one hears somebody, up to where wholly, and from where least
        {kNearnessRange, kHundred}, {kNearnessNear, kOne}, {kNearnessFar, kThreeFifths},
        // Places: nearer than this counts wholly; the same if the player looks at it; what is more to the side or behind counts less, and
        // not at all from this distance on
        {kPlaceNear, kOne}, {kPlaceLookAtCosine, kNumber0_99}, {kPlaceLookAwayCosine, kHalf}, {kPlaceFar, kFive},
        // After how long a message is too old; which part of the needles must be in a body so that they explode
        {kActionLongestAge, kTwo}, {kNeedlesPart, kHalf},
        // Which part of the packets may be missing
        {kStartMostMissing, kQuarter}, {kSetting08C00, kHalf}, {kQueueMostFirst, kNineTenths}, {kQueueMostSecond, kNineTenths},
    };
    static constexpr Setting kWhole[] = {
        {kNearnessNearNumber, 0}, {kNearnessFarNumber, 1000},  // voices: the numbers for near and for far ones
        {kConnectionBestLimit, 6}, {kConnectionGoodLimit, 60}, {kConnectionBadLimit, 800}, {kSetting08BC0, 20}, {kSetting08BC4, 2},
            {kSetting08BC8, 30},
        {kSetting08BCC, 6}, {kSetting08BD0, 0}, {kSetting08BD4, 20}, {kStatisticsPause, 10000}, {kSetting08BDC, 5000}, {kSetting08BE8, 8},
        {kSetting08BEC, 45000}, {kSetting08BF0, 30000}, {kSetting08BF4, 135000}, {kStartLongestWait, 150000},  // how long to wait, in milliseconds
        {kSetting08C04, 3}, {kSetting08C08, 2000}, {kSetting08C0C, 5}, {kSetting08C10, 180000},
    };
    // How far a player may be from where the host has the player: on foot and in a vehicle, two numbers each; and more
    static constexpr Setting kDistances[] = {
        {kCorrectionFar, kThree}, {kCorrectionFarSecond, kTwoAndHalf}, {kCorrectionDriving, kNine}, {kCorrectionDrivingSecond, kNumber7_5},
        {kSetting0955C, kFive}, {kSetting09560, kQuarter}, {kWeaponHoldSeconds, kTenth}, {kWeaponTickSeconds, kOne},
        {kShotTooEarlyShare, kNumber0_66}, {kShotTooEarlySeconds, kTenth},
    };
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 32);
    for (const Setting& setting : kWithFraction)
        StoreFloat(setting.address, Real(setting.number));
    for (const Setting& setting : kWhole)
        Store32(setting.address, setting.number);
    // And the other three groups
    Call(ctx, base, network_settings_set_usual_1);
    Call(ctx, base, network_settings_set_usual_2);
    Call(ctx, base, network_settings_set_usual_3);
    for (const Setting& setting : kDistances)
        StoreFloat(setting.address, Real(setting.number));
    return 0;
})

// Sets the usual values of about 250 more settings of the network: times to wait, sizes of messages, and how often to try.
H3_REPLACE_INT(823A6AC8, network_settings_set_usual_limits, {
    // The settings of the connections, in the order of their places. networking_initialize hands the whole block over, so most of them
    // are read through its address. The numbers are how far from the beginning; what lies between them isn't set here
    ppc::FlushModeOff flushModeOff(ctx);
    const auto Words = [](uint32_t at, std::initializer_list<uint32_t> values) {
        for (const uint32_t value : values)
        {
            Store32(kConnectionSettings + at, value);
            at += 4;
        }
    };
    const auto Reals = [](uint32_t at, std::initializer_list<uint32_t> constants) {
        for (const uint32_t constant : constants)
        {
            StoreFloat(kConnectionSettings + at, Real(constant));
            at += 4;
        }
    };
    const auto Bytes = [](uint32_t at, std::initializer_list<uint32_t> values) {
        for (const uint32_t value : values)
            Store8(kConnectionSettings + at++, value);
    };

    Words(0, { 1, 0 });
    Words(36, { 3, 0, 500, 500 });
    Words(72, { 3, 500, 500, 1000 });
    Words(108, { 4, 500, 500, 1000, 2000 });
    Words(144, { 15000, 1000, 2000, 500, 2000, 4000, 4000, 4000 });
    // +180: after how many milliseconds a connection ends whose queue is full, and one that is silent
    Words(176, { 10000, 1000, 5000 });
    Reals(188, { kHalf, kOne, kThirty });
    Words(200, { 7 });
    Reals(204, { kOne, kTwoThirds, kHalf, kThird, kQuarter, kFifth, kTenth });
    Words(268, { 200 });
    // +284: read by connection_choose_packet
    Reals(272, { kQuarter, kHalf, kThreeQuarters, kTwelve });
    Words(288, { 2000, 2000, 30, 4000 });
    Reals(304, { kHalf });
    Words(308, { 64, 96 });
    Reals(316, { kThird });
    Words(320, { 0x2800, 1000 });
    Reals(328, { kHalf });
    Words(332, { 3, 40, 5000, 15, 100, 50, 50, 15 });
    Words(364, { 8 });
    Bytes(368, { 1 });
    Words(372, { 2000, 1024, 0x80000, 1000, 0x8430, 0x56400, 0x7F000, 8192 });
    Words(404, { 0x11800, 0x5C00, 0x8C00, 0x11800, 0x7800, 0xA000, 0xA000, 0x7800 });
    // +452: read by session_choose_quality
    Words(436, { 0xB400, 0x80000, 0x3000, 0x7800, 0xA000, 40, 320, 3 });
    Words(468, { 32 });
    Reals(472, { kTenth });
    Words(476, { 4 });
    Reals(480, { kFourFifths });
    Words(484, { 10, 21, 3072 });
    Reals(496, { kFifth });
    Words(500, { 5120 });
    Reals(504, { kThreeTenths });
    Words(508, { 5000, 1500, 1500, 0x7800 });
    Reals(524, { kThreeQuarters });
    Words(528, { 60000, 2, 6144, 20000, 6 });
    Reals(548, { kHalf, kTwenty });
    Words(556, { 0 });
    Reals(560, { kNumber0_000390625 });
    Words(564, { 160, 20, 120, 3, 10, 10, 3, 8000 });
    Words(596, { 6, 8192 });
    Reals(604, { kThird });
    Words(608, { 4096, 25, 50 });
    // +620: three switches, all off: one for blocks, one for looking after the connections, one for sharing out what may be sent
    Bytes(620, { 0, 0, 0 });
    Words(624, { 9999, 1000, 5, 4096, 128, 4096, 128, 5 });
    Words(656, { 2, 60000, 3, 2, 0, 2, 4, 2 });
    Words(688, { 4096, 4, 25, 200, 2, 3, 2, 2 });
    Words(720, { 8192, 0x4000, 4096, 8192, 400, 15, 4, 125 });
    Words(752, { 50, 50, 50, 100, 75, 50, 50, 600000 });
    Words(784, { 6, 0x4000, 8192, 250, 100, 20, 120, 16 });
    Words(816, { 2, 1, 4, 5, 1024 });
    Bytes(836, { 0, 0, 1, 0, 0, 1, 1, 1 });
    Words(844, { 60, 4, 1 });

    // Four kinds of connection, 48 bytes each
    for (uint32_t i = 0; i < 4; ++i)
    {
        const uint32_t kind = 856 + i * 48;
        const bool isSecond = i == 1;  // the second kind has no limits of its own at the end, and a shorter time
        Words(kind, { 1024, 0, 2, isSecond ? 2000u : 5000u, 2000, 6000 });
        Reals(kind + 24, { kFourFifths });
        Words(kind + 28, { 1024, 5000 });
        if (isSecond)
            Words(kind + 36, { 0, 0, 0 });
        else
            Words(kind + 36, { 128, 8192, 2 });
    }
    return ctx.r3.u32;
})

// Gives a text with settings that was loaded from the server. It comes packed: the first time, and when there is a newer one, it is unpacked and
// tested.
//   In:  r3 store: {.., +1676 the version that was loaded, .., +9592 the version that was unpacked, +9596 the text, +9600 its size}
//        r4 textAt: gets the text, or 0 (may be 0)
//        r5 sizeAt: gets the size, or 0 (may be 0)
//   Out: r3 = how far the loading is; 2 is done
// (name unconfirmed)
H3_REPLACE_INT(823A7200, network_settings_get_text, {
    constexpr uint32_t kIsLoaded = 2, kSignature = 0x6E657463, kVersion = 125;  // the signature is "netc"
    constexpr uint32_t kLoadedVersion = 1676, kUnpackedVersion = 9592, kText = 9596, kSize = 9600;
    const uint32_t store = ctx.r3.u32, textAt = ctx.r4.u32, sizeAt = ctx.r5.u32;
    GuestFrame frame(ctx, base, 64);
    const uint32_t dataAt = frame.Address(0), dataSizeAt = frame.Address(4);
    Store32(dataAt, 0);
    Store32(dataSizeAt, 0);
    const uint32_t state = Call(ctx, base, wanted_file_get_state, store, dataAt, dataSizeAt);
    const uint32_t data = state == kIsLoaded ? Load32(dataAt) : 0;
    if (data == 0)
    {
        // Nothing there (yet)
        Store32(store + kText, 0);
        Store32(store + kSize, 0);
    }
    else if (Load32(store + kUnpackedVersion) != Load32(store + kLoadedVersion))
    {
        Store32(store + kText, Call(ctx, base, network_message_unpack, data, Load32(dataSizeAt), kSignature, kVersion, 0u, store + kSize));
    }
    if (textAt != 0)
        Store32(textAt, Load32(store + kText));
    if (sizeAt != 0)
        Store32(sizeAt, Load32(store + kText) != 0 ? Load32(store + kSize) : 0);
    return state;
})

// Prepares the connection to the network at the start of the game, and the list with which the quality of connections is tested.
//   In:  nothing
//   Out: r3 = a leftover
H3_REPLACE_INT(823A7360, network_transport_initialize, {
    GuestFrame frame(ctx, base, 48);
    // Begin with everything 0
    Call(ctx, base, memory_fill, kNetworkCanBeUsed, 0u, 136u);
    Call(ctx, base, network_transport_prepare);
    Store32(kMeasuringIsReady, 0);
    Store32(kMeasurements, 0);
    // The list of tests: how good the way to other consoles is ("transport qos attempts"), 32 of them, 12 bytes each
    const uint32_t memory = Load32(kMeasuringList);
    uint32_t list = memory;
    if (memory == 0)
    {
        const uint32_t newMemory = CallMethod(ctx, base, kMainMemory, 0, 472u, kTextTransportQosAttempts);
        Store32(kMeasuringList, newMemory);
        list = newMemory;
    }
    Call(ctx, base, memory_fill, list, 0u, 472u);
    Store32(kMeasurements, list);
    Call(ctx, base, data_initialize, list, kTextTransportQosAttempts, 32u, 12u, 0u, kMainMemory);
    const uint32_t listNow = Load32(kMeasurements);
    // (Bit 4 of +42 isn't known)
    Store16(listNow + 42, uint32_t(Load16(listNow + 42)) | 4);
    Store8(kNetworkCanBeUsed, 1);
    const uint32_t isOn = Call(ctx, base, network_cable_is_in);
    if (!True(isOn))
        return isOn;
    return Call(ctx, base, network_begin);
})

// Ends the connection to the network at the end of the game.
//   In:  r3 leftover: only returned if the network wasn't ready
//   Out: r3 = a leftover
H3_REPLACE_INT(823A7440, network_transport_dispose, {
    const uint32_t leftover = ctx.r3.u32;
    GuestFrame frame(ctx, base, 16);
    // 1 once network_transport_initialize has run
    if (Load8(kNetworkCanBeUsed) == 0)
        return leftover;
    Call(ctx, base, network_end);
    const uint32_t left = Call(ctx, base, connections_measure_dispose);
    // The list of the tests: it is only forgotten, not given back
    if (Load32(kMeasurements) != 0)
        Store32(kMeasurements, 0);
    Store32(kNetworkPartCount, 0);
    Store8(kNetworkCanBeUsed, 0);
    return left;
})

// Prepares the sending of reports at the start of the game: nothing is sent now.
//   Out: r3 = a leftover
H3_REPLACE_INT(823A7798, simulation_initialize, {
    GuestFrame frame(ctx, base, 16);
    Store8(kReportsAreWanted, 1);
    Store8(kReportsAreAllowed, 0);
    Store32(kReportPackedSize, 0);
    // Begin with everything 0
    Call(ctx, base, memory_fill, kReportFile, 0u, 272u);
    Store32(kReportStep, 0);
    Store32(kReportConnection, kNone);
    Store32(kReportTries, 0);
    Store32(kReportPause, 0);
    Store32(kReportNextTry, 0);
    return kReportFile;
})

// Marks the network game as not in use at the end of the game.
H3_REPLACE_INT(823A7840, simulation_dispose, {
    Store8(kReportsAreWanted, 0);
    return ctx.r3.u32;
})

// Looks whether the server has answered to a report. "DONE" means that it has it.
//   Out: r3 = a leftover
H3_REPLACE_INT(823A7BA8, report_upload_take_answer, {
    constexpr uint32_t kMostBytes = 1024, kAnswerSize = 4, kWentWell = 1;
    constexpr uint32_t kConnection = kReportConnection, kWhenDone = kReportListener;  // the function that hears how it went
    GuestFrame frame(ctx, base, 1056);
    const uint32_t isComplete = frame.Address(0), size = frame.Address(4), answer = frame.Address(16);
    Store8(isComplete, 0);
    Store32(size, kMostBytes);
    const bool isRunning = True(Call(ctx, base, http_stream_update, kReportStream, isComplete, answer, size, 0u));
    if (isRunning && !True(Call(ctx, base, report_upload_is_time_out)))
    {
        // Nothing yet, but there is still time
        if (Load8(isComplete) == 0)
            return ctx.r3.u32;
        if (Load32(size) == kAnswerSize && Call(ctx, base, game_strncmp, answer, kTextDONE, kAnswerSize) == 0)
        {
            // The server has it: end the connection, and tell the one who waits for it
            Call(ctx, base, report_upload_end);
            if (const uint32_t connection = Load32(kConnection); connection != kNone)
            {
                Call(ctx, base, server_connection_end, kServerConnections, connection, 1u);
                Store32(kConnection, kNone);
            }
            if (Load32(kWhenDone) != 0)
            {
                CallIndirect(ctx, base, Load32(kWhenDone), kWentWell);
                Store32(kWhenDone, 0);
            }
            return ctx.r3.u32;  // whatever the last function left
        }
    }
    // Another answer, no connection, or it takes too long: try it again later
    return Call(ctx, base, report_upload_failed, 0u);
})

// Sending a report has failed: it is tried again after some time, three times at most.
//   In:  r3 isFinal: 1 to stop at once
//   Out: r3 = a leftover
H3_REPLACE_INT(823A7CE0, report_upload_failed, {
    constexpr int32_t kMostTries = 3;
    // What is remembered about the report that is sent
    constexpr uint32_t kConnection = kReportConnection, kTries = kReportTries, kWait = kReportPause, kTryAgainAt = kReportNextTry;
    constexpr uint32_t kWhenDone = kReportListener;  // the function that hears how it went
    const bool isFinal = True(ctx.r3.u32);
    GuestFrame frame(ctx, base, 32);
    Store32(kTries, Load32(kTries) + 1);
    // Stop what goes on
    Call(ctx, base, stream_end_current, kReportStream);
    if (const uint32_t connection = Load32(kConnection); connection != kNone)
    {
        Call(ctx, base, server_connection_end, kServerConnections, connection, 0u);
        Store32(kConnection, kNone);
    }
    // The time for this try is over: when does the next one begin? The wait is in seconds, the clock in milliseconds
    uint32_t last = Call(ctx, base, report_upload_is_time_out);
    if (True(last))
    {
        if (Load32(kWait) == kNone)
            Store32(kTryAgainAt, kNone);
        else
        {
            last = Call(ctx, base, system_milliseconds);
            Store32(kTryAgainAt, Load32(kWait) * 1000 + last);
        }
    }
    if (isFinal)
        return Call(ctx, base, report_upload_end);
    if (int32_t(Load32(kTries)) < kMostTries)
        return last;
    // Given up: tell the one who waits for it
    last = Call(ctx, base, report_upload_end);
    if (const uint32_t function = Load32(kWhenDone); function != 0)
    {
        last = CallIndirect(ctx, base, function, 0u);
        Store32(kWhenDone, 0);
    }
    return last;
})

// Ends the sending of a report (or of its file), and closes the file if one is open.
//   In:  r3 leftover: only returned if no file was open
//   Out: r3 = a leftover
H3_REPLACE_INT(823A7E28, report_upload_end, {
    const uint32_t leftover = ctx.r3.u32;
    GuestFrame frame(ctx, base, 16);
    uint32_t left = leftover;
    // 4: a file is being sent. (What the others mean isn't known)
    if (Load32(kReportStep) == 4)
        left = Call(ctx, base, file_close, kReportFile);
    Store32(kReportStep, 0);
    return left;
})

// Says whether the time for a report is over.
//   Out: r3 = 1 or 0
H3_REPLACE_INT(823A7E88, report_upload_is_time_out, {
    GuestFrame frame(ctx, base, 16);
    if (Load32(kReportNextTry) == kNone)
        return 0;
    const uint32_t now = Call(ctx, base, system_milliseconds);
    if (now >= Load32(kReportNextTry))
        return 1;
    return 0;
})

// Puts a file into the list of files to send to the server. If there is no room, the caller is told at once.
//   In:  r3 leftover: only returned
//        r4 fileName: the name of the file
//        r5 progressFunction: is called while it is sent, or 0
//        r6 doneFunction: is called when it is done, or 0
//   Out: r3 = a leftover
H3_REPLACE_INT(823A7FF8, upload_add, {
    // An entry of the list {(byte) is used, a text, .., +260 and +264 the two functions, +268 what they get, +272 the file}
    constexpr uint32_t kUploads = 10, kEntrySize = 548, kLock = 4;
    const uint32_t fileName = ctx.r4.u32, progressFunction = ctx.r5.u32, doneFunction = ctx.r6.u32;
    GuestFrame frame(ctx, base, 608);
    bool wasAdded = false;
    if (Load8(kUploadsAreReady) != 0)  // the list is ready
    {
        // From here on, no other thread may change it
        Call(ctx, base, lock_take, kLock);
        const uint32_t entry = frame.Address(0);
        // Begin with everything 0
        Call(ctx, base, memory_fill, entry + 1, 0u, kEntrySize - 1);
        Store8(entry, 1);
        Store8(entry + 1, 0);
        Store32(entry + 260, progressFunction);
        Store32(entry + 264, doneFunction);
        Store32(entry + 268, 0);
        Call(ctx, base, file_reference_make, entry + 272, fileName, 0u);
        // Into the first place that is free
        for (uint32_t i = 0; i < kUploads && !wasAdded; ++i)
            if (const uint32_t place = vars::kUploads + i * kEntrySize; Load8(place) == 0)
            {
                Call(ctx, base, memory_copy, place, entry, kEntrySize);
                wasAdded = true;
            }
        // Now the other threads may use it again
        Call(ctx, base, lock_release, kLock);
    }
    if (!wasAdded && doneFunction != 0)
        CallIndirect(ctx, base, doneFunction, 0u, 0u);
    return 0;
})

// Sends a file to the server of the game and waits for its answer, half an hour at most.
//   In:  r3 stream: the stream to the server
//        r4 request: what is sent
//        r6 upload: the entry of the list: +260 the function for the progress
//   Out: r3 = 1 if the server has it
H3_REPLACE_INT(823A8980, upload_send_file, {
    constexpr uint32_t kLongestTime = 1800000;                // half an hour, in milliseconds
    constexpr uint32_t kUploadServer = 4, kHasServer = 1;     // the kind of the server; that one was found
    constexpr uint32_t kProgress = 260;                       // in the entry: the function for the progress, or 0
    const uint32_t stream = ctx.r3.u32, request = ctx.r4.u32, upload = ctx.r6.u32;
    GuestFrame frame(ctx, base, 80);
    if (Load8(kNetworkCanBeUsed) == 0 || Load8(kNetworkHasBegun) == 0)
        return 0;  // the network isn't ready
    const auto Now = [&] { return Call(ctx, base, system_milliseconds); };
    const auto LetOthersRun = [&] { Call(ctx, base, Sleep, 0u); };
    const auto CloseStream = [&] { Call(ctx, base, stream_end_current, stream); };

    // Wait for the address of the server
    const uint32_t portAt = frame.Address(0), addressAt = frame.Address(4), jobAt = frame.Address(8);
    Store32(addressAt, 0);
    Store16(portAt, 0);
    uint32_t search;
    do
    {
        search = Call(ctx, base, server_get_for_job, kServerConnections, kUploadServer, jobAt, addressAt, portAt, kTextCrashUpload);
        LetOthersRun();
    } while (search == 0);
    if (search != kHasServer)
        return 0;

    bool isAnswered = false;
    const bool isOpen = True(Call(ctx, base, http_stream_open, stream, request, Load32(addressAt), Load16(portAt),
        kTextUploadServerUploadAshx, 1u));
    uint32_t job = Load32(jobAt);
    if (isOpen)
    {
        // Until there is an answer, or the time is over
        const uint32_t answeredAt = frame.Address(0);
        Store8(answeredAt, 0);
        const uint32_t end = Now() + kLongestTime;
        while (!isAnswered && Now() < end)
        {
            if (!True(Call(ctx, base, http_stream_update, stream, answeredAt, 0u, 0u, 0u)))
            {
                CloseStream();
                break;
            }
            // Tell how much was sent, and how much there is
            if (Load32(upload + kProgress) != 0)
            {
                const uint32_t source = Load32(stream + 52), sent = CallMethod(ctx, base, source, 12);
                CallIndirect(ctx, base, Load32(upload + kProgress), Load32(Load32(stream + 52) + 2824), sent);
            }
            isAnswered = Load8(answeredAt) != 0;
            if (isAnswered)
            {
                Call(ctx, base, server_connection_end, kServerConnections, job, 1u);
                job = kNone;
            }
            if (True(Call(ctx, base, http_stream_is_busy, stream)))
                Call(ctx, base, server_connection_mark_used, kServerConnections, job);
            LetOthersRun();
        }
        if (Now() >= end)
            CloseStream();
    }
    // It didn't work: count that for this server
    if (!isAnswered)
        Call(ctx, base, server_connection_end, kServerConnections, job, 0u);
    return isAnswered;
})

// Finds the check number of a file that is sent, 1,024 bytes at a time.
//   In:  r3 upload: the work {.., +272 the name of the file, .., +544 gets the check number}
//   Out: r3 = what the last function leaves
H3_REPLACE_INT(823A8B70, upload_find_checksum, {
    const uint32_t upload = ctx.r3.u32;
    constexpr uint32_t kName = 272, kChecksum = 544, kPieceBytes = 1024, kForReading = 1;
    GuestFrame frame(ctx, base, 1104);
    const uint32_t number = frame.Address(0), piece = frame.Address(16), file = upload + kName;
    Store32(number, 0);
    const uint32_t isOpen = Call(ctx, base, file_open, file, kForReading, number);
    if (!True(isOpen))
        return isOpen;
    Store32(number, 0);
    Call(ctx, base, file_get_size_by_name, file, number);
    // Read the file piece by piece. The check number begins with all bits 1, and each piece changes it
    uint32_t left = Load32(number);
    bool isGood = true;
    Store32(upload + kChecksum, kNone);
    while (isGood && left != 0)
    {
        const uint32_t portion = left < kPieceBytes ? left : kPieceBytes;
        isGood = True(Call(ctx, base, file_read_bytes, file, portion, 1u, piece));
        if (isGood)
            Store32(upload + kChecksum, Call(ctx, base, crc_checksum_buffer, Load32(upload + kChecksum), piece, portion));
        left -= portion;
    }
    // If something went wrong, the number is 0 and the file isn't sent
    if (!isGood)
        Store32(upload + kChecksum, 0);
    return Call(ctx, base, file_close, file);
})

// Makes a name for this run of the program: when the game was built, "@", and the name of the console. (With it the server can tell which console
// sent something.)
//   Out: r3 = a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(823A9150, run_name_make, {
    constexpr uint32_t kSize = 128;
    GuestFrame frame(ctx, base, 16);
    // Puts a text behind the one that is there already
    const auto Append = [&](uint32_t text) {
        uint32_t length = 0;
        while (length < kSize && Load8(kSessionName + length) != 0)
            ++length;
        Call(ctx, base, csstrncpy, kSessionName + length, text, kSize - length);
        Store8(kSessionNameLast, 0);
    };
    Call(ctx, base, build_date_make_text);
    // Put it together: the date is there already
    Append(kTextAt);
    Append(kSystemName);
    return ctx.r3.u32;
})

// Adds a text to the end of another one that has room for 64 letters.
//   In:  r3 the text
//        r4 more: what is added
H3_REPLACE_INT(823A9368, text_append_64, {
    constexpr uint32_t kRoom = 65;  // with the 0 at the end
    const uint32_t text = ctx.r3.u32, more = ctx.r4.u32;
    GuestFrame frame(ctx, base, 16);
    uint32_t length = 0;
    while (length < kRoom && Load8(text + length) != 0)
        ++length;
    Call(ctx, base, csstrncpy, text + length, more, kRoom - length);
    Store8(text + kRoom - 1, 0);
    return text;
})

// Finds the player who controls an object: the one in it, or for things such as weapons the one who holds it.
//   In:  r3 the object
//        r4 how: 0 the driver, 1 the gunner, above 1 only the object itself
//        r5 playerAt: gets the player, or 0
//   Out: r3 = 1 if there is one
H3_REPLACE_INT(823A9548, object_get_player_in_control, {
    constexpr uint32_t kCharactersAndVehicles = 0x1003, kWeaponsAndEquipment = 0xC;  // kinds of objects, one bit each
    constexpr uint32_t kPlayer = 380, kDriver = 664, kGunner = 668, kHolder = 364;   // in an object's data
    const uint32_t object = ctx.r3.u32, how = ctx.r4.u32, playerAt = ctx.r5.u32;
    const auto PlayerOf = [&](uint32_t character) { return character != kNone ? Load32(Data(ctx, character) + kPlayer) : kNone; };
    uint32_t player = kNone;
    // Only in the two kinds of game that several consoles play together
    if (const uint32_t game = Signed8(Load8(TlsSlot(ctx, kGame) + 20)); game == 4 || game == 5)
    {
        const uint32_t data = Data(ctx, object), kind = ShiftBit(Signed8(Load8(data + 154)));
        if ((kind & kCharactersAndVehicles) != 0)
        {
            player = Load32(data + kPlayer);
            if (player == kNone && how <= 1)
                player = PlayerOf(Load32(data + (how == 0 ? kDriver : kGunner)));
        }
        else if ((kind & kWeaponsAndEquipment) != 0 && how == 1)
            player = PlayerOf(Load32(data + kHolder));
    }
    if (playerAt != 0)
        Store32(playerAt, player);
    return player != kNone;
})

// At the start of a match on a network: creates the thing with which the state of the rules is shared with the other consoles.
//   In:  r3 leftover: only returned if there is nothing to share
//   Out: r3 = a leftover
H3_REPLACE_INT(823A96C0, game_engine_share_rules, {
    const uint32_t leftover = ctx.r3.u32;
    GuestFrame frame(ctx, base, 32);
    const uint32_t simulationKind = Load8(TlsSlot(ctx, kGame) + 20);
    // Only the host shares the rules (5, see types/simulation_kinds.h)
    if (Signed8(simulationKind) == 2 || Signed8(simulationKind) == 4)
        return leftover;
    if (!((Signed8(simulationKind) - 4) <= 1))
        return leftover;
    // An entry of the table of things that are shared
    const uint32_t thing = Call(ctx, base, table384_new);
    Store32(TlsSlot(ctx, tls::kGameEngineGlobals) + 44, thing);
    Store32(TlsElement(ctx, tls::kNetworkEntities, thing, 16) + 8, kNone);
    // In a film nobody has to be told
    const uint32_t isFilm = Call(ctx, base, game_is_playback);
    if (True(isFilm))
        return isFilm;
    // The kind of shared thing of these rules, such as 5 for Slayer (types/shared_things_names.h)
    const uint32_t kindOfRules = Call(ctx, base, engine_get_shared_kind, isFilm);
    if (kindOfRules == kNone)
        return kindOfRules;
    const uint32_t shared = Call(ctx, base, shared_thing_make_for_entry, kindOfRules, 0u, thing);
    if (shared == kNone)
        return shared;
    return Call(ctx, base, shared_object_set_up, Load32(Load32(kSimulationWorld) + 4) + 4248, shared);
})

// At the end of a match on a network: deletes the thing with which the state of the rules was shared.
//   In:  r3 leftover: only returned if there is nothing shared
//   Out: r3 = a leftover
H3_REPLACE_INT(823A9880, game_engine_stop_sharing_rules, {
    const uint32_t leftover = ctx.r3.u32;
    GuestFrame frame(ctx, base, 32);
    const uint32_t simulationKind = Load8(TlsSlot(ctx, kGame) + 20);
    // Only the host (5) has shared the rules
    if (Signed8(simulationKind) == 2 || Signed8(simulationKind) == 4)
        return leftover;
    if (!((Signed8(simulationKind) - 4) <= 1))
        return leftover;
    const uint32_t thing = Call(ctx, base, engine_get_shared_entry);
    uint32_t left = thing;
    if (thing != kNone)
    {
        const uint32_t isFilm = Call(ctx, base, game_is_playback);
        if (!True(isFilm))
        {
            const uint32_t shared = Load32(TlsElement(ctx, tls::kNetworkEntities, thing, 16) + 4);
            if (shared != kNone)
                Call(ctx, base, shared_object_release, shared);
        }
        left = Call(ctx, base, datum_delete, TlsSlot(ctx, tls::kNetworkEntities), thing);
    }
    // Nothing is shared any more
    Store32(TlsSlot(ctx, tls::kGameEngineGlobals) + 44, kNone);
    return left;
})
