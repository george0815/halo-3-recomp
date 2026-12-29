// Small functions of the network, the files that come from it, the list of files on this console, and the online requests.
//
// They call other functions of the game or change its memory, in the same order as the original.
// H3Native/README.md explains how to read these functions; names are guesses.

#include "game/game_state_layout.h"
#include "objects/call_helpers.h"
#include "replace.h"
#include "types/menu_names.h"
#include "types/simulation_kinds.h"
#include "types/variables_drawing.h"
#include "types/variables_levels.h"
#include "types/variables_menus.h"
#include "types/variables_network.h"
#include "types/variables_objects.h"
#include "types/variables_program.h"

#include <algorithm>
#include <cmath>
#include <cstdint>

namespace menu = h3::native::menu;  // the game's own names of menus, their parts and texts

H3_GAME_FUNCTION(82080608, system_milliseconds);
H3_GAME_FUNCTION(82082308, text_print_256);
H3_GAME_FUNCTION(82089550, user_interface_shared_globals_get);
H3_GAME_FUNCTION(820933D8, wanted_file_set);
H3_GAME_FUNCTION(82094860, storage_format_path);
H3_GAME_FUNCTION(82094A58, text_print_more_256);
H3_GAME_FUNCTION(82095EA0, player_message_matches);
H3_GAME_FUNCTION(820980E8, masked_entry_next);
H3_GAME_FUNCTION(820A8730, unit_control_begin);
H3_GAME_FUNCTION(820AC748, object_try_and_get_and_verify_type);
H3_GAME_FUNCTION(82160D08, resource_get_kind);
H3_GAME_FUNCTION(821EFCA8, text_append_256);
H3_GAME_FUNCTION(823B2C80, own_report_get);
H3_GAME_FUNCTION(823B2D08, own_report_set);
H3_GAME_FUNCTION(823B5FA8, connection_construct);
H3_GAME_FUNCTION(823BD5A0, simulation_delete_all_views);
H3_GAME_FUNCTION(823BFDE0, simulation_wait_for_host_begin);
H3_GAME_FUNCTION(823C0BD8, network_player_is_flagged);
H3_GAME_FUNCTION(823C0D58, network_player_get_data);
H3_GAME_FUNCTION(823C3100, wanted_file_end);
H3_GAME_FUNCTION(823C4130, network_address_initialize);
H3_GAME_FUNCTION(823C6600, user_record_make);
H3_GAME_FUNCTION(823D3088, connections_measure_end);
H3_GAME_FUNCTION(823D3930, player_state_pack_action);
H3_GAME_FUNCTION(823D5778, match_watcher_get_consoles);
H3_GAME_FUNCTION(823D71E8, simulation_view_send);
H3_GAME_FUNCTION(823D8C30, session_is_established_host);
H3_GAME_FUNCTION(823D9388, connection_note_results);
H3_GAME_FUNCTION(823DA388, connection_update_address);
H3_GAME_FUNCTION(823DA470, connection_update_channel);
H3_GAME_FUNCTION(823DA878, connection_set_state);
H3_GAME_FUNCTION(823DAF28, connection_update_beginning);
H3_GAME_FUNCTION(823DB510, connection_clear_address);
H3_GAME_FUNCTION(823EE8A8, view_add_message);
H3_GAME_FUNCTION(823FE418, system_session_get_id);
H3_GAME_FUNCTION(824098F0, shared_thing_note_change);
H3_GAME_FUNCTION(824117D0, shared_countdown_set_values);
H3_GAME_FUNCTION(82416740, shared_thing_release_everywhere);
H3_GAME_FUNCTION(82418658, channel_dispose);
H3_GAME_FUNCTION(82441F68, socket_close);
H3_GAME_FUNCTION(82450BC0, loading_is_recent);
H3_GAME_FUNCTION(8246DD68, squad_session_is_ready);
H3_GAME_FUNCTION(8246F190, test_version_lacks_campaign);
H3_GAME_FUNCTION(82482250, menus_remove);
H3_GAME_FUNCTION(82482A48, triple_value_get);
H3_GAME_FUNCTION(82483240, screen_request_construct);
H3_GAME_FUNCTION(82484F88, menu_memory_free);
H3_GAME_FUNCTION(82485008, menu_screen_new);
H3_GAME_FUNCTION(82487830, hud_show_again_for_all);
H3_GAME_FUNCTION(8248B228, menu_part_set_settings);
H3_GAME_FUNCTION(8248C970, rectangle_scale_at_edge);
H3_GAME_FUNCTION(8248E050, triple_reset);
H3_GAME_FUNCTION(8257EB80, counted_memory_free);
H3_GAME_FUNCTION(8258DEF0, memory_move);  // memmove
H3_GAME_FUNCTION(8258E090, memory_copy);  // memcpy
H3_GAME_FUNCTION(8258E5C0, memory_fill);  // memset
H3_GAME_FUNCTION(825A01A8, XUserGetName);  // XamUserGetName
H3_GAME_FUNCTION(825A01B0, XUserAreUsersFriends);  // XamUserAreUsersFriends
H3_GAME_FUNCTION(825A4B28, texture_get_level_description);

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
    using objects::TlsSlot;

    constexpr uint32_t kChannelSize = 4328;        // a connection to another console; the first is at +56 of the list
    constexpr uint32_t kSharedSize = 40;           // an object that all consoles share
    constexpr int32_t kRequestLists = 5;           // the lists of running online requests

    // The entry of a user of a network game, or 0 if there is none: {(byte) bit 0 in use, .., +4 and +6 what it may do, one bit each}
    uint32_t UserEntry(uint32_t user)
    {
        if (Load8(kVoices + 953) == 0)
            return 0;
        const uint32_t entry = kVoices + 192 + user * 36;
        return (Load8(entry) & 1) != 0 ? entry : 0;
    }

    // Does the network game run, with this console as one that tells (7) or one that is told (8)?
    bool IsShared(uint32_t role) { return role == 7 || role == 8; }

    // The list of shared objects: {.., +8 a word of settings for each, .., +12 their kinds, +16 the objects, 40 bytes each}
    uint32_t SharedObjects() { return Load32(Load32(kSimulation + 20) + 4) + 4248; }

    // Has the shared object with this handle the setting 4?
    bool HasSetting4(uint32_t shared, uint32_t handle) { return (Load8(Load32(shared + 8) + ((handle & 0x3FF) + 17) * 4) & 4) != 0; }

    // The session of the group, from +32 on, if a member is there; else 0
    //   {.., +4524 the members that are there, one bit each, .., +4540 per member (312 bytes) which console, .., +4624 its number}
    uint32_t SessionWithMember(PPCContext& ctx, uint8_t* base, uint32_t member)
    {
        GuestFrame frame(ctx, base, 16);
        const uint32_t sessionAt = frame.Address(0);
        Store32(sessionAt, 0);
        if (!True(Call(ctx, base, squad_session_is_ready, sessionAt)))
            return 0;
        const uint32_t session = Load32(sessionAt) + 32;
        const uint32_t word = Load32(session + uint32_t((int32_t(member) >> 5) + 1131) * 4);
        return (word & 1u << (member & 31)) != 0 ? session : 0;
    }
}

// Gives how many seconds are left until the group's game begins: the lobby fades and plays its warning sounds by this number.
//   In:  nothing
//   Out: r3 = the seconds, or -1 when there is no countdown
// (name unconfirmed)
H3_REPLACE_INT(823B2F20, group_session_get_countdown, {
    constexpr uint32_t kState = 0x679F8, kCountdown = 0x65784;  // in a session
    if (Load8(kLifeCycle) == 0)
        return kNone;
    const uint32_t session = Load32(kLifeCycle + 88), state = Load32(session + kState);
    // The states 4 to 9 are those of a running session
    if (state < 4 || state >= 10)
        return kNone;
    const uint32_t countdown = session + kCountdown;
    if ((Load32(countdown + 40) & 1) == 0 || Load8(countdown + 64) == 0)
        return kNone;
    return Load32(countdown + 44);
})

// Gives a piece of the network's memory back.
//   In:  r3 the piece
//   Out: r3 = a leftover
// (name unconfirmed)
H3_REPLACE_INT(823B6E28, network_memory_free, {
    const uint32_t piece = ctx.r3.u32;
    GuestFrame frame(ctx, base, 32);
    // The owner first notes something about the piece; nobody reads what it gives back
    CallMethod(ctx, base, Load32(Load32(kNetworkHeap)), 4, piece, frame.Address(0));
    return Call(ctx, base, counted_memory_free, Load32(kNetworkHeap), piece);
})

// Sends the present state of something to the first console in a list that is ready for it.
//   In:  r3 list {+0 where the state comes from, .., +88 the entries}; r4 what (its lowest byte counts)
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(823BEE08, network_state_send_to_first, {
    constexpr uint32_t kWantedKinds = 10, kMessage = 37, kMessageSize = 136;
    const uint32_t list = ctx.r3.u32, what = ctx.r4.u32;
    GuestFrame frame(ctx, base, 288);
    const uint32_t entryAt = frame.Address(0), cursor = frame.Address(8), message = frame.Address(16);
    Store32(entryAt, 0);
    Store32(cursor, kWantedKinds);
    Store32(cursor + 4, 0);
    // Look for the first console of the wanted kind
    uint32_t result = Call(ctx, base, masked_entry_next, list, cursor, entryAt);
    const uint32_t entry = Load32(entryAt);
    // It must have a connection, and must have said that it is ready
    if (entry == 0 || Load32(entry + 64) == 0 || Load8(entry + 121) == 0)
        return result;
    // Fill the message in
    result = Call(ctx, base, match_watcher_get_consoles, Load32(list), what, entryAt, frame.Address(160), message, frame.Address(20),
        frame.Address(24));
    if (!True(result))
        return result;
    return Call(ctx, base, simulation_view_send, entry, kMessage, kMessageSize, message, 0u);
})

// Gives a character a number in the network, by which all consoles of a match know that they mean the same one. There are 16 at most.
//   In:  r3 list: the match on this console {.., +2708 the characters, 144 bytes each: {+0 its number, +4 its handle, +8 the match, .., +20 what
//        it does}}
//        r4 which number, or -1 for the first free one
//        r5 use: the character's handle
//   Out: r3 = the number, or -1 when all are taken
// (name unconfirmed)
H3_REPLACE_INT(823BF000, simulation_add_character, {
    constexpr uint32_t kFirst = 2708, kSize = 144, kCount = 16;
    const uint32_t list = ctx.r3.u32, use = ctx.r5.u32;
    uint32_t index = ctx.r4.u32;
    if (index == kNone)
    {
        // A free entry has -1 instead of its number
        index = 0;
        while (Load32(list + kFirst + index * kSize) != kNone)
            if (++index == kCount)
                return kNone;
    }
    const uint32_t entry = list + kFirst + index * kSize;
    Store32(entry, index);
    Store32(entry + 4, use);
    Store32(entry + 8, list);
    Store32(entry + 16, kNone);
    GuestFrame frame(ctx, base, 16);
    // It does nothing yet
    Call(ctx, base, unit_control_begin, entry + 20);
    return index;
})

// Takes a session down as far as its present state needs it.
//   In:  r3 session {.., +24 its state}
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(823BFB50, session_stop, {
    const uint32_t session = ctx.r3.u32;
    GuestFrame frame(ctx, base, 16);
    const uint32_t result = Call(ctx, base, simulation_delete_all_views, session);
    const uint32_t state = Load32(session + 24);
    return state >= 3 && state <= 6 ? Call(ctx, base, simulation_wait_for_host_begin, session) : result;
})

// Is somebody a friend of a user at this console?
//   In:  r3 user; r4 the other one's online number (64 bits)
//   Out: r3 = 1 or 0; also 0 when the console can't tell
// (name unconfirmed)
H3_REPLACE_INT(823C00D0, user_is_friend, {
    const uint32_t user = ctx.r3.u32;
    const uint64_t other = ctx.r4.u64;
    GuestFrame frame(ctx, base, 32);
    const uint32_t answer = frame.Address(0), numbers = frame.Address(8);
    Store64(numbers, other);
    Store32(answer, 0);
    // The console's own function takes a list of numbers. This list has one
    if (Call(ctx, base, XUserAreUsersFriends, user, numbers, 1u, answer, 0u) != 0)
        return 0;
    return Load32(answer) != 0;
})

// Has a user of the network game one of 16 marks?
//   In:  r3 user; r4 which mark
//   Out: r3 = 1 or 0
// (name unconfirmed)
H3_REPLACE_INT(823C04B0, network_user_has_mark, {
    const uint32_t entry = UserEntry(ctx.r3.u32), mark = ctx.r4.u32 & 63;
    if (entry == 0 || mark > 31)
        return 0;
    return (Load16(entry + 4) & 1u << mark) != 0;
})

// Has a user of the network game the setting 16 in its second set of marks?
//   In:  r3 user
//   Out: r3 = 1 or 0
// (name unconfirmed)
H3_REPLACE_INT(823C0A08, network_user_has_setting_16, {
    const uint32_t entry = UserEntry(ctx.r3.u32);
    return entry != 0 && (Load16(entry + 6) & 16) != 0;
})

// Is the network game's second state 2?
//   In:  nothing
//   Out: r3 = 1 or 0
// (name unconfirmed)
H3_REPLACE_INT(823C0DB8, network_users_second_state_is_2, {
    return Load8(kVoices + 953) != 0 && Load32(kVoices + 20) == 2;
})

// Is the network game's first state 3 or 4?
//   In:  nothing
//   Out: r3 = 1 or 0
// (name unconfirmed)
H3_REPLACE_INT(823C0F10, network_users_state_is_3_or_4, {
    const uint32_t state = Load32(kVoices + 16);
    return Load8(kVoices + 953) != 0 && (state == 3 || state == 4);
})

// Sets up the job of getting a file from the network. It wants nothing yet.
//   In:  r3 job (wanted_file_step, 8208F7E8, says what is in it); r4 where the file goes; r5 how much room there is
//   Out: r3 = the job
// (name unconfirmed)
H3_REPLACE_INT(823C3070, wanted_file_construct, {
    constexpr uint32_t kFunctions = 0x82044674;
    const uint32_t job = ctx.r3.u32, to = ctx.r4.u32, room = ctx.r5.u32;
    GuestFrame frame(ctx, base, 48);
    Store32(job, kFunctions);
    // No name, and nothing known about it
    Store8(job + 4, 0);
    Store32(job + 260, 0);
    Store32(job + 264, 0);
    Store32(job + 268, 600);
    Store32(job + 272, 0);
    Store8(job + 276, 0);
    Call(ctx, base, network_address_initialize, job + 300);
    Store8(job + 612, 0);
    Store8(job + 613, 0);
    Store32(job + 1640, 0);       // look for it first
    Store32(job + 1644, 0);
    Store32(job + 1648, kNone);   // no request
    Store32(job + 1652, to);
    Store32(job + 1656, room);
    Store32(job + 1660, 0);
    Store32(job + 1664, 0);
    Store32(job + 1668, 2000);    // the first wait: two seconds
    Store32(job + 1672, kNone);
    Store32(job + 1676, 0);
    return job;
})

// Writes which file has the list of matches ("00123/game_set_006.bin") for a list number.
//   In:  r3 where to {+0 the path, .., +260 1: it comes from the common files, .., +268 0}; r4 the list's number (its lower half counts)
//   Out: r3 = the path
// (name unconfirmed)
H3_REPLACE_INT(823C49A0, match_set_file_name, {
    constexpr uint32_t kName = 0x82045308, kVersion = 6;  // "%05u/game_set_%03u.bin"
    const uint32_t file = ctx.r3.u32, number = ctx.r4.u32 & 0xFFFF;
    GuestFrame frame(ctx, base, 32);
    Call(ctx, base, storage_format_path, file);
    const uint32_t result = Call(ctx, base, text_print_more_256, file, kName, number, kVersion);
    Store32(file + 260, 1);
    Store32(file + 268, 0);
    return result;
})

// Writes where the network keeps a player's own file: "/storage/user/A/B/CD/<number>/user.bin". A, B and CD are the number's last two bytes,
// so that no folder gets too full.
//   In:  r3 where to {+0 the path, .., +256 1: it belongs to a player, .., +268 0}; r4 the player's online number (64 bits)
//   Out: r3 = the path
// (name unconfirmed)
H3_REPLACE_INT(823C4A00, player_file_name, {
    constexpr uint32_t kFolder = 0x82045504, kName = 0x82045388;
    const uint32_t file = ctx.r3.u32;
    const uint64_t player = ctx.r4.u64;
    const uint32_t last = uint32_t(player & 0xFF), secondLast = uint32_t(player >> 8 & 0xFF);
    GuestFrame frame(ctx, base, 16);
    // The folder, then the name in it
    Call(ctx, base, text_print_256, file, kFolder, last >> 4, last & 15, secondLast, h3::native::Whole{player});
    const uint32_t result = Call(ctx, base, text_append_256, file, kName);
    Store32(file + 256, 1);
    Store32(file + 268, 0);
    return result;
})

// Gives the name of a user at this console, with 16 bits per letter.
//   In:  r3 user; r4 where to put it, room for 16 letters
//   Out: r3 = 1, or 0 when nobody is signed in there
// (name unconfirmed)
H3_REPLACE_INT(823C4A70, user_get_wide_name, {
    constexpr uint32_t kLetters = 16, kUnknownLetter = 0x25A1;  // an empty square
    const uint32_t user = ctx.r3.u32, to = ctx.r4.u32;
    GuestFrame frame(ctx, base, 48);
    const uint32_t name = frame.Address(0);
    if (Call(ctx, base, XUserGetName, user, name, kLetters) != 0)
        return 0;
    for (uint32_t i = 0; i < kLetters; ++i)
    {
        const uint32_t letter = Load8(name + i);
        // The last place always gets the end of the text
        Store16(to + i * 2, i == kLetters - 1 ? 0 : letter > 127 ? kUnknownLetter : letter);
        if (letter == 0)
            break;
    }
    return 1;
})

// Brings what the network tells about a user up to date, if there is something about it already.
//   In:  r3 user
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(823C6A10, user_record_refresh, {
    const uint32_t user = ctx.r3.u32;
    GuestFrame frame(ctx, base, 304);
    // The record: 200 bytes, then 72 more, where two words begin with -1 for "none"
    const uint32_t key = frame.Address(0), number = frame.Address(4), record = frame.Address(16);
    Call(ctx, base, memory_fill, record, 0u, 200u);
    Call(ctx, base, memory_fill, record + 200, 0u, 72u);
    Store32(record + 236, kNone);
    Store32(record + 232, kNone);
    const uint32_t found = Call(ctx, base, own_report_get, user, key, record, number);
    if (!True(found))
        return found;
    // Only the part from +112 on is made anew
    Call(ctx, base, user_record_make, user, record + 112);
    return Call(ctx, base, own_report_set, user, Load32(key), record, Load32(number));
})

// Must a console of the session still be waited for? That is so when its time isn't over, or when one of its up to four players has the
// setting 32.
//   In:  r3 session {.., +40 the consoles, 280 bytes each {.., +204 until when, .., +260 its players}, .., +4660 per player (312 bytes) settings}
//        r4 which console
//   Out: r3 = 1 or 0
// (name unconfirmed)
H3_REPLACE_INT(823CA598, session_console_is_awaited, {
    constexpr uint32_t kNow = 0x82809860;
    const uint32_t session = ctx.r3.u32, console = session + 40 + ctx.r4.u32 * 280;
    // Its time isn't over yet
    if (int32_t(Load32(console + 204)) > int32_t(Load32(kNow)))
        return 1;
    for (uint32_t i = 0; i < 4; ++i)
        if (const uint32_t player = Load32(console + 260 + i * 4); player != kNone && (Load32(session + 4660 + player * 312) & 32) != 0)
            return 1;
    return 0;
})

// Tells a console that it may not join the session (the message 11, "join-refuse"), and why.
//   In:  r3 session {.., +4 its connections, .., +0x682F0 which of the running sessions it is}; r4 which console; r5 the reason
//   Out: r3 = a leftover
// (name unconfirmed)
H3_REPLACE_INT(823D1D68, session_send_join_refuse, {
    constexpr uint32_t kWhich = 0x682F0, kMessage = 11, kSize = 12;
    const uint32_t session = ctx.r3.u32, console = ctx.r4.u32, value = ctx.r5.u32;
    GuestFrame frame(ctx, base, 48);
    // {+0 the session's number (8 bytes), +8 the value}
    const uint32_t message = frame.Address(0);
    Store64(message, 0);
    Store32(message + 8, 0);
    Call(ctx, base, system_session_get_id, Load32(session + kWhich), message);
    Store32(message + 8, value);
    return Call(ctx, base, view_add_message, Load32(session + 4), console, kMessage, kSize, message);
})

// Tells the other consoles that something about a shared object has changed. Only the console that leads the game does so.
//   In:  r3 the shared object; r5 what has changed (r4 isn't used)
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(823D1FB0, shared_object_note_change, {
    const uint32_t handle = ctx.r3.u32, what = ctx.r5.u32;
    const uint32_t role = Load32(Load32(kSimulation + 20) + 8);
    // The others are only told
    if (role != h3::native::simulation_world::kDistributedHost)
        return handle;
    const uint32_t shared = SharedObjects();
    if (!HasSetting4(shared, handle))
        return handle;
    return Call(ctx, base, shared_thing_note_change, shared, handle, what, 0u);
})

// Lets a shared object go: from now on it belongs to no object of this level.
//   In:  r3 the shared object
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(823D20F0, shared_object_release, {
    const uint32_t handle = ctx.r3.u32;
    // Only in a match with shared objects
    if (!IsShared(Load32(Load32(kSimulation + 20) + 8)))
        return handle;
    const uint32_t shared = SharedObjects(), entry = shared + 16 + (handle & 0x3FF) * kSharedSize;
    const bool mustTell = HasSetting4(shared, handle);
    // No object belongs to it any more. The others hear of that if they knew the object
    Store8(entry + 8, 0);
    Store32(entry + 12, kNone);
    return mustTell ? Call(ctx, base, shared_thing_release_everywhere, Load32(shared + 8), handle) : handle;
})

// Gives the object of this level that a shared object stands for.
//   In:  r3 the shared object, or -1
//   Out: r3 = the object, or -1
// (name unconfirmed)
H3_REPLACE_INT(823D2398, shared_object_get_object, {
    const uint32_t handle = ctx.r3.u32;
    if (handle == kNone || !IsShared(Load32(Load32(kSimulation + 20) + 8)))
        return kNone;
    const uint32_t entry = SharedObjects() + 16 + (handle & 0x3FF) * kSharedSize;
    // Another handle there: the place has been used again
    return Load32(entry) == handle ? Load32(entry + 12) : kNone;
})

// Is a connection too full to send more of one kind? There are 64 KB for what is on its way. At least 16 KB of them must be free, or 48 KB
// for the kinds that have to leave room for others.
//   In:  r3 the connections; r5 which one {.., +2448 and +2452 pieces of 128 bytes: sent and confirmed, .., +2572 state, .., +4320 (64 bits)
//        the kinds that leave more room}; r6 which kind of message
//   Out: r3 = 1 if it is too full, else 0; 0 also when the connection isn't in the state 5
// (name unconfirmed)
H3_REPLACE_INT(823D9CD0, connection_is_too_full, {
    const uint32_t channel = ctx.r3.u32 + 56 + ctx.r5.u32 * kChannelSize, kind = ctx.r6.u32 & 127;
    if (Load32(channel + 2572) != 5)
        return 0;
    const bool leavesMore = kind < 64 && (Load64(channel + 4320) >> kind & 1) != 0;
    const int32_t freeBytes = int32_t((Load32(channel + 2452) - Load32(channel + 2448) + 512) << 7);
    return freeBytes < (leavesMore ? 0xC000 : 0x4000);
})

// Brings a connection that waits for its answer one step further, and then does all of its regular work.
//   In:  r3 the connections; r5 which one {.., +2672 state, .., +2680 (byte) settings, +2682 how often it was tried}
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(823D9E28, connection_answer, {
    constexpr uint32_t kWaits = 1, kAnswered = 2;
    const uint32_t channels = ctx.r3.u32, index = ctx.r5.u32, channel = channels + 56 + index * kChannelSize;
    GuestFrame frame(ctx, base, 32);
    if (Load32(channel + 2672) == kWaits)
    {
        Call(ctx, base, connection_set_state, channels, index, kAnswered);
        Store16(channel + 2682, 0);
    }
    // Bit 0: it was answered
    Store8(channel + 2680, Load8(channel + 2680) | 1);
    Call(ctx, base, connection_update_address, channels, index);
    Call(ctx, base, connection_update_channel, channels, index);
    return Call(ctx, base, connection_update_beginning, channels, index);
})

// Closes a connection and makes its entry ready for another one.
//   In:  r3 the connections; r4 which one {.., +2572 state, .., +2788 a handle or -1}
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(823DA2E8, connection_close, {
    constexpr uint32_t kReason = 14;  // "connection closed"
    const uint32_t channels = ctx.r3.u32, index = ctx.r4.u32, channel = channels + 56 + index * kChannelSize;
    GuestFrame frame(ctx, base, 32);
    Call(ctx, base, connection_note_results, channels, index, 0u);
    Call(ctx, base, connection_clear_address, channels, index, 0u, kReason);
    if (Load32(channel + 2572) != 0)
        Call(ctx, base, channel_dispose, channel);
    if (const uint32_t handle = Load32(channel + 2788); handle != kNone)
    {
        Call(ctx, base, connections_measure_end, handle);
        Store32(channel + 2788, kNone);
    }
    // Empty all of it, then set up what a new connection needs
    uint32_t result = Call(ctx, base, memory_fill, channel, 0u, kChannelSize);
    if (channel != 0)
        result = Call(ctx, base, connection_construct, channel);
    Store32(channel + 2788, kNone);
    return result;
})

// Asks the network again for the list of all files that it has ("manifest_001.bin").
//   In:  r3 {+0 how many files are known, +4, +8 (byte) what is known, .., +524 the job that gets the list (see wanted_file_construct), .., +17216
//        its misses}
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(82404620, file_manifest_request, {
    constexpr uint32_t kName = 0x820451E0, kVersion = 1;
    const uint32_t manifest = ctx.r3.u32, job = manifest + 524;
    GuestFrame frame(ctx, base, 304);
    // The name of the wanted file: {+0 the path, .., +256, +260, +264 how long it may take, +268}
    const uint32_t wanted = frame.Address(0);
    Store8(wanted, 0);
    Store32(wanted + 256, 0);
    Store32(wanted + 260, 0);
    Store32(wanted + 264, 600);
    Store32(wanted + 268, 0);
    Call(ctx, base, storage_format_path, wanted);
    Call(ctx, base, text_print_more_256, wanted, kName, kVersion);
    Store32(wanted + 260, 0);
    Store32(wanted + 268, 0);
    // Nothing of the old list counts any more. The job begins again with the new name
    Store32(manifest, 0);
    Call(ctx, base, wanted_file_set, job, wanted);
    const uint32_t result = Call(ctx, base, wanted_file_end, job);
    Store32(job + 16692, Load32(job + 1676));
    Store32(manifest + 4, 0);
    Store8(manifest + 8, 0);
    return result;
})

// How far is the question that was sent to the online service for one of the four users?
//   In:  r3 which user: the table has the address of the question {.., +6 (2 bytes) its state}
//   Out: r3 = 1 for the states 1 to 3: it is under way; 2 for the state 4: the answer is there; 3 for the state 5: it has failed; else 0
// (name unconfirmed)
H3_REPLACE_INT(824084B8, user_statistics_query_get_state, {
    switch (Load16(Load32(kStatisticsQueries + ctx.r3.u32 * 4) + 6))
    {
    // Asked, sent or waiting
    case 1:
    case 2:
    case 3:
        return 1;
    case 4:
        return 2;
    case 5:
        return 3;
    default:
        return 0;
    }
})

// Ends the thing that a stream is busy with, if there is one.
//   In:  r3 stream {.., +48 the thing's memory, +52 who works on it, .., +4160 how many are open, .., +4188 not 0: busy}
//   Out: r3 = 1 when there was nothing to end or the end went well, else 0
// (name unconfirmed)
H3_REPLACE_INT(82408B50, stream_end_current, {
    const uint32_t stream = ctx.r3.u32;
    // It does nothing at the moment
    if (Load32(stream + 4188) == 0)
        return 1;
    GuestFrame frame(ctx, base, 32);
    const bool isGood = True(CallMethod(ctx, base, Load32(stream + 52), 20));
    Call(ctx, base, socket_close, Load32(stream + 48));
    const uint32_t open = Load32(stream + 4160);
    Store32(stream + 4188, 0);
    Store32(stream + 4160, open - 1);
    return isGood;
})

// Sets a shared object up with the first values of its kind. After that all of its parts count as changed.
//   In:  r3 the list of shared objects; r4 which one {+16 its handle, +20 kind, +24 (byte) ready, +28, .., +32 changed parts, one bit each, +36,
//        +40 and +44 how large and where its first data is, +48 and +52 the same for its present data}
//   Out: r3 = how many parts it has
// (name unconfirmed)
H3_REPLACE_INT(82409838, shared_object_set_up, {
    constexpr uint32_t kPartCount = 16, kMakeFirst = 76, kMakePresent = 80;  // places in the list of a kind's functions
    const uint32_t shared = ctx.r3.u32, entry = shared + (ctx.r4.u32 & 0x3FF) * kSharedSize;
    GuestFrame frame(ctx, base, 32);
    const uint32_t kind = Load32(Load32(shared + 12) + (Load32(entry + 20) + 1) * 4);
    CallMethod(ctx, base, kind, kMakeFirst, Load32(entry + 28), Load32(entry + 40), Load32(entry + 44));
    CallMethod(ctx, base, kind, kMakePresent, Load32(entry + 40), Load32(entry + 44), Load32(entry + 48), Load32(entry + 52));
    Store8(entry + 24, 1);
    const uint32_t parts = CallMethod(ctx, base, kind, kPartCount);
    Store32(entry + 36, 0);
    // One bit for each part
    Store32(entry + 32, ((parts & 63) > 31 ? 0 : 1u << (parts & 63)) - 1);
    return parts;
})

// Reads a player's state from a message and says if it can be used.
//   In:  r3 the reader {.., +4 the player}; r4 where to put it; r5 always: it can be used in any case; r6 the message
//   Out: r3 = 1 or 0: the player has no character
// (name unconfirmed)
H3_REPLACE_INT(82410250, player_character_state_read, {
    constexpr uint32_t kPlayerSize = 880;
    const uint32_t to = ctx.r4.u32, always = ctx.r5.u32, message = ctx.r6.u32;
    const uint32_t player = Load32(TlsSlot(ctx, kPlayers) + 68) + (Load32(ctx.r3.u32 + 4) & 0xFFFF) * kPlayerSize;
    GuestFrame frame(ctx, base, 32);
    Call(ctx, base, player_state_pack_action, to, Load32(player + 40), message);
    return True(always) || Load32(player + 40) != kNone;
})

// Sets the countdown to the start of a match, which all consoles share. The first time, it also clears who has it.
//   In:  r3 {.., +12 session, .., +24 16 bytes, one for each console, +40 settings (1: has begun), .., +52 at which second it was stopped};
//        r4 1 if it runs; r5 how many seconds are left; r6 what stops it, or 0; r7 the player who stops it
//   Out: r3 = 1, or 0 when the session isn't established here
// (name unconfirmed)
H3_REPLACE_INT(82411610, countdown_note, {
    constexpr uint32_t kHasBegun = 1;
    const uint32_t notes = ctx.r3.u32, runs = ctx.r4.u32, seconds = ctx.r5.u32, stopReason = ctx.r6.u32, player = ctx.r7.u32;
    GuestFrame frame(ctx, base, 64);
    // Only the host sets the seconds until the start
    if (!True(Call(ctx, base, session_is_established_host, notes)))
        return 0;
    Call(ctx, base, shared_countdown_set_values, notes, runs, seconds, Load32(notes + 52), stopReason, player);
    if (const uint32_t settings = Load32(notes + 40); (settings & kHasBegun) == 0)
    {
        Store32(notes + 40, settings | kHasBegun);
        for (uint32_t i = 0; i < 16; ++i)
            Store8(notes + 24 + i, 0);
        CallMethod(ctx, base, notes, 0);
    }
    return 1;
})

// Has something about a player's voice happened only a short time ago?
//   In:  r4 which player
//   Out: r3 = 1 or 0
// (name unconfirmed)
H3_REPLACE_INT(8241FFC0, voice_is_recent, {
    constexpr uint32_t kThousand = 0x820336F0;  // 1000.0
    const uint32_t player = ctx.r4.u32;
    if (Load8(kVoiceNotes) == 0)
        return 0;
    const uint32_t happened = Load32(kVoiceNotes + 516 + player * 4);
    if (happened == 0)
        return 0;
    GuestFrame frame(ctx, base, 32);
    const uint32_t now = Load8(kClockIsHeld) != 0 ? Load32(kClockIsHeld + 4) : Call(ctx, base, system_milliseconds);
    ppc::FlushModeOff flushModeOff(ctx);
    return float(int32_t(now - happened)) < float(Real(kTalkLongestSeconds) * Real(kThousand));
})

// Is a player of the network game in the game, and not just leaving?
//   In:  r3 player
//   Out: r3 = 1 or 0
// (name unconfirmed)
H3_REPLACE_INT(82422A88, network_player_is_playing, {
    constexpr uint32_t kIsThere = 1, kLeaves = 8;
    const uint32_t player = ctx.r3.u32;
    GuestFrame frame(ctx, base, 16);
    if (!True(Call(ctx, base, network_player_is_flagged, player)))
        return 0;
    const uint32_t data = Call(ctx, base, network_player_get_data, player);
    return data != 0 && (Load32(data + 4) & (kIsThere | kLeaves)) == kIsThere;
})

// Gives a length across the ground from a slanted one: the root of its square minus 2.5.
//   In:  r3 settings that may have a length of their own {+0 bit 0: they do, .., +16 the length}, or 0 for the common one
//   Out: f1 = the length, at least 0.004
// (name unconfirmed)
H3_REPLACE_FLOAT(8244A788, length_across_ground, {
    constexpr uint32_t kScale = 0x82058618, kHeightSquared = 0x82022C0C, kSmallest = 0x82001B78;
    const uint32_t settings = ctx.r3.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    float length = float(Real(TlsSlot(ctx, tls::kDepthOfField) + 48));
    if (settings != 0 && (Load32(settings) & 1) != 0)
        length = float(Real(settings + 16) * Real(kScale));
    const float square = float(double(length) * double(length));
    const float across = float(std::sqrt(double(float(double(square) - Real(kHeightSquared)))));
    // Too short, or no root at all
    const float smallest = float(Real(kSmallest));
    return across > smallest ? across : smallest;
})

// Notes which object somebody looks through, and starts the turning of that view from zero.
//   In:  r3 object; r4 a value that belongs to it
//   Out: r3 = the object's data, or 0 when it doesn't exist any more: then nothing is noted
// (name unconfirmed)
H3_REPLACE_INT(8244D308, view_object_note, {
    const uint32_t object = ctx.r3.u32, value = ctx.r4.u32;
    GuestFrame frame(ctx, base, 16);
    const uint32_t data = Call(ctx, base, object_try_and_get_and_verify_type, object, kNone);
    if (data == 0)
        return 0;
    const uint32_t view = TlsSlot(ctx, tls::kTextureCamera);
    // Begin anew with this object
    Store32(view + 8, 0);
    Store32(view + 28, object);
    Store32(view + 32, value);
    for (uint32_t i = 0; i < 3; ++i)
        StoreFloat(view + 40 + i * 4, Real(kZero));
    return data;
})

// Describes the largest picture of a texture.
//   In:  r3 texture; r5 where to put it
//   Out: r3 = 1
// (name unconfirmed)
H3_REPLACE_INT(8245F090, texture_describe_largest, {
    constexpr uint32_t kLargest = 0;
    const uint32_t texture = ctx.r3.u32, to = ctx.r5.u32;
    GuestFrame frame(ctx, base, 32);
    // The original asks for the texture's kind here, but then does the same for all kinds
    Call(ctx, base, resource_get_kind, texture);
    Call(ctx, base, texture_get_level_description, texture, kLargest, to);
    return 1;
})

// Gives the data of one of the textures that the game itself draws into.
//   In:  r3 which one
//   Out: r3 = its entry (40 bytes) in the table of textures, or 0 when it has none
// (name unconfirmed)
H3_REPLACE_INT(82467F40, screen_target_get_texture, {
    constexpr uint32_t kTextureSize = 40;
    const uint32_t texture = Load32(kViewTextureNumbers + ctx.r3.u32 * 4);
    if (texture == kNone)
        return 0;
    return Load32(Load32(kViewTextureList) + 68) + (texture & 0xFFFF) * kTextureSize;
})

// Tells the four parts of the drawing about something, those that want to hear of it.
//   In:  r3 what they are told
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(82469638, drawing_parts_tell, {
    constexpr uint32_t kPartSize = 64, kWants = 4;
    const uint32_t what = ctx.r3.u32;
    uint32_t result = what;
    // Not while a picture is drawn inside of another one
    if (Load32(kDrawingDepth) != 0)
        return result;
    GuestFrame frame(ctx, base, 32);
    for (uint32_t i = 0; i < 4; ++i)
        if (const uint32_t part = kAttachmentKinds + i * kPartSize; (Load32(part + 4) & kWants) != 0 && Load32(part + 60) != 0)
            result = CallIndirect(ctx, base, Load32(part + 60), what);
    return result;
})

// Gives the online number of the console that a member of the group plays on.
//   In:  r3 member
//   Out: r3 = the number (64 bits), or -1 when the member isn't there
// (name unconfirmed)
H3_REPLACE_INT64(8246C1F8, group_member_get_console, {
    const uint32_t member = ctx.r3.u32, session = SessionWithMember(ctx, base, member);
    if (session == 0)
        return ~uint64_t(0);
    const uint32_t console = Load32(session + 4540 + member * 312);
    return Load64(session + (console + 1) * 280);
})

// Gives the online number of a member of the group.
//   In:  r3 member
//   Out: r3 = the number (64 bits), or 0 when the member isn't there
// (name unconfirmed)
H3_REPLACE_INT64(8246C800, group_member_get_number, {
    const uint32_t member = ctx.r3.u32, session = SessionWithMember(ctx, base, member);
    return session != 0 ? Load64(session + 4624 + member * 312) : 0;
})

// Is the group's session of the kind 2?
//   In:  nothing
//   Out: r3 = 1 or 0
// (name unconfirmed)
H3_REPLACE_INT(8246DBB8, group_session_is_kind_2, {
    GuestFrame frame(ctx, base, 16);
    const uint32_t sessionAt = frame.Address(0);
    Store32(sessionAt, 0);
    return True(Call(ctx, base, squad_session_is_ready, sessionAt)) && Load32(Load32(sessionAt) + 20) == 2;
})

// Is this a test version of the game without matches that one makes up oneself? The menus take out the line for it. The finished game
// always gives 0.
//   In:  nothing
//   Out: r3 = 1 or 0
// (name unconfirmed)
H3_REPLACE_INT(8246F1F0, test_version_lacks_own_games, {
    if (Load8(kIsTestVersion) == 0)
        return 0;
    GuestFrame frame(ctx, base, 16);
    if (True(Call(ctx, base, test_version_lacks_campaign)) && Load8(kTestHasNoCustomGames) != 0)
        return 1;
    return Load8(kTestNoticeWasRead) == 0;
})

// Drops the oldest of the five lines of subtitles, because there is no more room: all others move one place up, and the last becomes empty.
//   In:  nothing
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(82471268, captions_drop_oldest, {
    constexpr uint32_t kSize = 12, kCount = 5;
    GuestFrame frame(ctx, base, 16);
    // {bits, .., +12 five lines of 12 bytes}
    const uint32_t result = Call(ctx, base, memory_move, kCaptions + kSize, kCaptions + 2 * kSize, 4 * kSize);
    for (uint32_t i = 0; i < 3; ++i)
        Store32(kCaptions + 60 + i * 4, 0);
    // The second number of each line begins again, too
    for (uint32_t i = 0; i < kCount; ++i)
        Store16(kCaptions + 14 + i * kSize, 0);
    return result;
})

// Finds the place for a new entry in a list of four: a free one, or else the oldest.
//   In:  r3 list {four times 36 bytes: +0 (byte) in use, .., +8 since when, ..}
//   Out: r3 = which one; -1 when all are from the future
// (name unconfirmed)
H3_REPLACE_INT(8247AB18, list_of_four_get_place, {
    const uint32_t list = ctx.r3.u32;
    // Begin with a time that is later than all
    int32_t oldest = int32_t(Load32(TlsSlot(ctx, kGameTime) + 12) + 1);
    uint32_t place = kNone;
    for (uint32_t i = 0; i < 4; ++i)
    {
        const uint32_t entry = list + i * 36;
        // A free one
        if (Load8(entry) == 0)
            return i;
        if (const int32_t since = int32_t(Load32(entry + 8)); since < oldest)
        {
            oldest = since;
            place = i;
        }
    }
    return place;
})

// Ends all online requests that are still running, in all five lists.
//   In:  r3 the lists {.., +8 five times room for 10 requests, +208 how many each has}
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(82482418, online_requests_end_all, {
    const uint32_t lists = ctx.r3.u32;
    uint32_t result = lists;
    GuestFrame frame(ctx, base, 48);
    for (uint32_t i = 0; i < uint32_t(kRequestLists); ++i)
        // Each call takes the first one out of its list
        while (int32_t(Load32(lists + 208 + i * 4)) > 0)
            result = Call(ctx, base, menus_remove, lists, Load32(lists + 8 + i * 40));
    return result;
})

// Gives the online request that is in front of another one.
//   In:  r3 the lists {.., +8 five times room for 10 requests, +208 how many each has}; r4 which list; r5 the request
//   Out: r3 = the one before it, or 0 when it is the first or isn't in the list
// (name unconfirmed)
H3_REPLACE_INT(824825A8, menu_screen_get_behind, {
    const uint32_t lists = ctx.r3.u32, list = ctx.r4.u32, request = ctx.r5.u32;
    const uint32_t count = lists + (list + 52) * 4, entries = lists + 8 + list * 40;
    uint32_t previous = 0;
    for (int32_t i = 0; i < int32_t(Load32(count)); ++i)
    {
        const uint32_t entry = Load32(entries + uint32_t(i) * 4);
        // Here it is: the one that was looked at before stands in front of it
        if (entry == request)
            return previous;
        previous = entry;
    }
    return 0;
})

// Gives the online request that comes after another one.
//   In:  r3 the lists {.., +8 five times room for 10 requests, +208 how many each has}; r4 which list; r5 the request
//   Out: r3 = the one after it, or 0 when it is the last or isn't in the list
// (name unconfirmed)
H3_REPLACE_INT(82482628, online_request_get_next, {
    const uint32_t lists = ctx.r3.u32, list = ctx.r4.u32, request = ctx.r5.u32;
    const uint32_t entries = lists + 8 + list * 40;
    uint32_t next = 0;
    // From the last one to the first
    for (int32_t i = int32_t(Load32(lists + (list + 52) * 4)) - 1; i >= 0; --i)
    {
        const uint32_t entry = Load32(entries + uint32_t(i) * 4);
        if (entry == request)
            return next;
        next = entry;
    }
    return 0;
})

// Do the three copies of a protected value agree?
//   In:  r3 the three copies
//   Out: r3 = 1 or 0
// (name unconfirmed)
H3_REPLACE_INT(82482AD8, triple_agrees, {
    const uint32_t copies = ctx.r3.u32, first = Load32(copies);
    return first == Load32(copies + 4) && first == Load32(copies + 8);
})

// Makes a message for the menus that opens the window that asks the player to wait ("in progress").
//   In:  r3 request: the memory for it, 72 bytes
//        r4 user: for which controller; 255 for nobody
//        r5 window: in which window
//        r6 title: the name of its title
//        r7 text: the name of its text
//   Out: r3 = the message
// (name unconfirmed)
H3_REPLACE_INT(82483428, wait_window_request_construct, {
    constexpr uint32_t kFunctions = 0x8204E4BC;
    const uint32_t request = ctx.r3.u32, user = ctx.r4.u32, window = ctx.r5.u32, title = ctx.r6.u32, text = ctx.r7.u32;
    GuestFrame frame(ctx, base, 32);
    const uint32_t made = Call(ctx, base, screen_request_construct, request, menu::kInProgress, user, window, menu::kTopMost);
    Store32(made + 60, title);
    Store32(made + 64, text);
    Store8(made + 68, 1);
    // It is a message of its own kind, with two texts
    Store32(made, kFunctions);
    Store8(made + 69, 0);
    Store8(made + 56, 1);
    return made;
})

// Sets a description of something on the screen up as empty.
//   In:  r3 {+0 four words, +16 four fractions, .., +48, +52, +56 none, +60 nine words, +96 none, +100 a text of 32 letters, +132 (2 bytes) none}
//   Out: r3 = the same
// (name unconfirmed)
H3_REPLACE_INT(82487228, screen_item_construct, {
    const uint32_t item = ctx.r3.u32;
    // Where it is and how large: nothing
    for (uint32_t at = 0; at < 16; at += 4)
        Store32(item + at, 0);
    for (uint32_t at = 16; at < 32; at += 4)
        StoreFloat(item + at, Real(kZero));
    // No names and no colors
    for (uint32_t at = 48; at < 60; at += 4)
        Store32(item + at, kNone);
    for (uint32_t at = 60; at < 96; at += 4)
        Store32(item + at, 0);
    Store32(item + 96, kNone);
    for (uint32_t at = 100; at < 132; at += 4)
        Store32(item + at, 0);
    Store16(item + 132, kNone);
    return item;
})

// Ends the menu that belongs to the level's script, and what it kept from the players.
//   In:  nothing
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(824878C8, script_menu_end, {
    const uint32_t menuAt = TlsSlot(ctx, tls::kCortanaEffect), menu = Load32(menuAt), before = ctx.r3.u32;
    if (menu == kNone)
        return before;
    const uint32_t entry = Load32(kTagAddresses) + (menu & 0xFFFF) * 8;
    const uint32_t view = TlsSlot(ctx, tls::kTextureCamera), hidden = TlsSlot(ctx, tls::kScriptedCamera), data = Load32(entry + 4);
    // No menu any more: no picture of its own camera, and the script's camera is free
    Store32(menuAt, kNone);
    Store8(hidden + 84, 0);
    Store8(view, 0);
    Store8(view + 1, 0);
    // Did it have something of its own running?
    if (Load32(data + 72) == kNone)
        return before;
    return Call(ctx, base, hud_show_again_for_all);
})

// Works out again where a part of a menu is on the screen.
//   In:  r3 part {+0 its functions, .., +8 what it is fixed to, .., +72 (64 bits) settings; 16: its place is known}
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(82489610, menu_part_place, {
    constexpr uint32_t kGetData = 36, kGetSize = 40;  // places in the list of its functions
    const uint32_t part = ctx.r3.u32;
    GuestFrame frame(ctx, base, 48);
    const uint32_t box = frame.Address(0);  // {left, top, right, bottom}
    Store64(part + 72, Load64(part + 72) | 16);
    const uint32_t data = CallMethod(ctx, base, part, kGetData);
    CallMethod(ctx, base, part, kGetSize, box);
    const uint32_t result = Call(ctx, base, rectangle_scale_at_edge, Load32(part + 8), box, Load32(data + 8));
    Copy(data + 16, box, 16);
    return result;
})

// Says that the places of all parts of a menu aren't known any more, so that they are worked out again.
//   In:  r3 menu {.., +28 its first part (protected), .., +72 (64 bits) settings; 16: its place is known}
//   Out: r3 = 0
// (name unconfirmed)
H3_REPLACE_INT(824896B0, menu_forget_places, {
    constexpr uint32_t kForget = 12, kKeepsPlace = 8;  // a place in the list of functions; a kind of part that stays where it is
    const uint32_t menu = ctx.r3.u32;
    GuestFrame frame(ctx, base, 32);
    uint32_t part = Call(ctx, base, triple_value_get, menu + 28);
    while (part != 0)
    {
        if (Load32(part + 8) != kKeepsPlace)
            CallMethod(ctx, base, part, kForget);
        part = Call(ctx, base, triple_value_get, part + 40);
    }
    Store64(menu + 72, Load64(menu + 72) & ~uint64_t(16));
    return 0;
})

// Gives a part of a menu its settings, and on demand all parts inside of it as well.
//   In:  r3 part {.., +28 the first part inside (protected), .., +40 the next one beside it (protected), .., +80 the settings, 112 bytes};
//        r4 settings; r5 alsoInside: also those inside
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(8248B228, menu_part_set_settings, {
    const uint32_t part = ctx.r3.u32, settings = ctx.r4.u32, alsoInside = ctx.r5.u32;
    GuestFrame frame(ctx, base, 32);
    const uint32_t result = Call(ctx, base, memory_copy, part + 80, settings, 112u);
    if (!True(alsoInside))
        return result;
    uint32_t inside = Call(ctx, base, triple_value_get, part + 28);
    // One part after the other, each with all that is inside of it
    while (inside != 0)
    {
        Call(ctx, base, menu_part_set_settings, inside, settings, alsoInside);
        inside = Call(ctx, base, triple_value_get, inside + 40);
    }
    return 0;
})

// Gives the four numbers at +32 of a menu part's data (probably its color).
//   In:  r3 part; r4 where to put them
//   Out: r3 = r4
// (name unconfirmed)
H3_REPLACE_INT(8248B808, menu_part_get_color, {
    constexpr uint32_t kGetData = 36;  // a place in the list of its functions
    const uint32_t part = ctx.r3.u32, to = ctx.r4.u32;
    GuestFrame frame(ctx, base, 16);
    const uint32_t data = CallMethod(ctx, base, part, kGetData);
    Copy(to, data + 32, 16);
    return to;
})

// Takes all parts out of a menu, and gives their memory back.
//   In:  r3 menu {.., +28 its first part (protected)}
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(8248BCE8, menu_delete_parts, {
    constexpr uint32_t kEnd = 16, kDestroy = 4;  // places in the list of functions
    const uint32_t firstAt = ctx.r3.u32 + 28;
    GuestFrame frame(ctx, base, 32);
    uint32_t part = Call(ctx, base, triple_value_get, firstAt);
    uint32_t result = Call(ctx, base, triple_reset, firstAt, 0u);
    // Note the next one before this one is gone
    while (part != 0)
    {
        const uint32_t next = Call(ctx, base, triple_value_get, part + 40);
        Call(ctx, base, triple_reset, part + 16, 0u);
        CallMethod(ctx, base, part, kEnd);
        CallMethod(ctx, base, part, kDestroy, 0u);
        result = Call(ctx, base, menu_memory_free, part);
        part = next;
    }
    return result;
})

// Sets up the page that asks whether a player who has killed a friend shall be thrown out ("boot betrayer"). Nobody is named on it yet.
//   In:  r3 screen {+0 its functions, .., +6792 8 bytes, +6800 8 more, +6808 a mark}
//        r4 its name
//   Out: r3 = the screen
// (name unconfirmed)
H3_REPLACE_INT(824912A0, boot_betrayer_screen_construct, {
    constexpr uint32_t kFunctions = 0x8204ECC0;
    const uint32_t screen = ctx.r3.u32, name = ctx.r4.u32;
    GuestFrame frame(ctx, base, 16);
    Call(ctx, base, menu_screen_new, screen, name);
    Store32(screen, kFunctions);
    // All that only this page has
    for (uint32_t at = 6792; at <= 6808; ++at)
        Store8(screen + at, 0);
    return screen;
})

// Takes a message away from the 32 that are shown to the players or wait for that.
//   In:  r3 list, 1060 bytes each {(byte) in use, ..}; r4 which message; r5 the user, or 255 for all; r6 its name, or 0
//   Out: r3 = 1 when there was one, else 0
// (name unconfirmed)
H3_REPLACE_INT(82494920, player_message_remove, {
    const uint32_t list = ctx.r3.u32, kind = ctx.r4.u32, user = ctx.r5.u32, name = ctx.r6.u32;
    GuestFrame frame(ctx, base, 64);
    uint32_t matches = 0;
    for (uint32_t i = 0; i < 32; ++i)
    {
        const uint32_t entry = list + i * 1060;
        matches = Call(ctx, base, player_message_matches, entry, user, kind, name);
        if (!True(matches))
            continue;
        // This place in the list is free again
        Store8(entry, 0);
        break;
    }
    return matches;
})

// Gives one of eight values, which come from two different lists.
//   In:  r3 which one (2 bytes); r4 the list for 2 to 5; r5 the list for 0 and 1
//   Out: f1 = the value; 0 for all others
// (name unconfirmed)
H3_REPLACE_FLOAT(8249D440, value_from_two_lists, {
    const uint32_t which = uint32_t(int32_t(int16_t(ctx.r3.u16)));
    if (which < 2)
        return Real(ctx.r5.u32 + (which + 4) * 4);
    if (which < 6)
        return Real(ctx.r4.u32 + (which + 4) * 4);
    return 0.0f;
})

// How long may a menu wait, in milliseconds? Three seconds while the level is loading, else what the menus' own settings say.
//   In:  nothing
//   Out: r3 = the time, 0 without settings
// (name unconfirmed)
H3_REPLACE_INT(824A0C28, menu_get_wait, {
    GuestFrame frame(ctx, base, 16);
    const uint32_t settings = Call(ctx, base, user_interface_shared_globals_get), wait = settings != 0 ? Load32(settings + 64) : 0;
    return True(Call(ctx, base, loading_is_recent)) ? 3000 : wait;
})

// Puts a line number of the present list between 0 and the number of lines.
//   In:  r4 the line; r5 where to put it
//   Out: r3 = 1
// (name unconfirmed)
H3_REPLACE_INT(824A3F58, list_limit_line, {
    const uint32_t list = Load32(Load32(kDisplaySettings) + 88), to = ctx.r5.u32;
    // There is no list at the moment
    if (list == kNone)
        return 1;
    const int32_t line = std::max(int32_t(ctx.r4.u32), 0);
    const uint32_t data = Load32(Load32(kTagAddresses) + (list & 0xFFFF) * 8 + 4);
    Store32(to, uint32_t(std::min(line, int32_t(Load32(data + 84)))));
    return 1;
})

// Sets up the page that shows the files that a player shares with others ("file share"). It shows nothing yet.
//   In:  r3 screen; r4 its name
//   Out: r3 = the screen
// (name unconfirmed)
H3_REPLACE_INT(824AFFD8, file_share_screen_construct, {
    constexpr uint32_t kFunctions = 0x820514E8;
    const uint32_t screen = ctx.r3.u32, name = ctx.r4.u32;
    GuestFrame frame(ctx, base, 16);
    Call(ctx, base, menu_screen_new, screen, name);
    // Its functions, and what only this page has
    Store32(screen + 6916, kNone);
    Store32(screen, kFunctions);
    StoreFloat(screen + 6908, Real(kZero));
    StoreFloat(screen + 6912, Real(kZero));
    // Two online numbers and two words, and the same again further back
    Store64(screen + 6936, 0);
    Store64(screen + 6944, 0);
    Store32(screen + 6952, 0);
    Store32(screen + 6956, 0);
    Store64(screen + 23344, 0);
    Store32(screen + 23352, 0);
    Store32(screen + 23356, 0);
    Store16(screen + 23364, 0);
    Store8(screen + 31480, 0);
    Store32(screen + 31484, 0);
    Store32(screen + 31496, 0);
    Store8(screen + 31500, 0);
    return screen;
})
