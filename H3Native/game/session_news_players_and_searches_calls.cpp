// Functions for network games: what the consoles of a session tell each other, who leads it, searches for connections, and what the
// console's own menu can offer. Also one that chooses a biped's animation in the air.
//
// They call other functions of the game or change its memory, in the same order as the original.
// H3Native/README.md explains how to read these functions; names are guesses.

#include "cseries/atomics.h"
#include "game/game_state_layout.h"
#include "game/network_clock.h"
#include "objects/call_helpers.h"
#include "replace.h"
#include "types/menu_names.h"
#include "types/shared_things_names.h"
#include "types/simulation_kinds.h"
#include "types/variables_levels.h"
#include "types/variables_menus.h"
#include "types/variables_network.h"
#include "types/variables_program.h"

#include <cstdint>
#include <cstring>

namespace menu = h3::native::menu;  // the game's own names of menus, their parts and texts

namespace simulation = h3::native::simulation;  // how this console works together with others

H3_GAME_FUNCTION(820807A0, game_is_playback);
H3_GAME_FUNCTION(82082070, csstrncpy);
H3_GAME_FUNCTION(82089550, user_interface_shared_globals_get);
H3_GAME_FUNCTION(8208A3C0, ustrncpy);
H3_GAME_FUNCTION(8208B8A0, party_session_find);
H3_GAME_FUNCTION(82094818, network_game_get_session);
H3_GAME_FUNCTION(820980E8, masked_entry_next);
H3_GAME_FUNCTION(820A2788, bit_stream_start);
H3_GAME_FUNCTION(820A2DC0, bitstream_write_finish);
H3_GAME_FUNCTION(8219EFC0, wait_until_done);
H3_GAME_FUNCTION(821BF5E8, language_from_console);
H3_GAME_FUNCTION(821BFA40, text_list_read);
H3_GAME_FUNCTION(821CE428, bitstream_initialize);
H3_GAME_FUNCTION(821E58E8, loaded_things_list_names);
H3_GAME_FUNCTION(8229F860, engine_get_shared_player_object);
H3_GAME_FUNCTION(823A0E00, network_get_local_address);
H3_GAME_FUNCTION(823A72D0, network_get_nat_type);
H3_GAME_FUNCTION(823AD490, file_read_header_block);
H3_GAME_FUNCTION(823AD5A0, file_read_block);
H3_GAME_FUNCTION(823AD858, file_test_end_block);
H3_GAME_FUNCTION(823AE320, bitstream_write_player_change);
H3_GAME_FUNCTION(823B24D8, session_collect_bandwidth);
H3_GAME_FUNCTION(823BFD00, simulation_wait_for_consoles_begin);
H3_GAME_FUNCTION(823BFE40, simulation_queue_make_room);
H3_GAME_FUNCTION(823C0018, simulation_queue_add);
H3_GAME_FUNCTION(823C1D08, network_users_add_new);
H3_GAME_FUNCTION(823C1E88, network_users_remove_gone);
H3_GAME_FUNCTION(823C2080, network_players_refresh);
H3_GAME_FUNCTION(823C2400, session_get_leader_values);
H3_GAME_FUNCTION(823C24E0, network_peer_get_session_id);
H3_GAME_FUNCTION(823C3690, search_request_cancel);
H3_GAME_FUNCTION(823C9C08, session_find_peer_of);
H3_GAME_FUNCTION(823CEA68, session_send_own_description);
H3_GAME_FUNCTION(823D1FB0, shared_object_note_change);
H3_GAME_FUNCTION(823D7510, simulation_view_send_state);
H3_GAME_FUNCTION(823D7F60, simulation_view_update_state);
H3_GAME_FUNCTION(823D8C30, session_is_established_host);
H3_GAME_FUNCTION(823D91D0, bit_history_percentages);
H3_GAME_FUNCTION(824064B8, server_queue_remove);
H3_GAME_FUNCTION(8240A6C8, network_event_send_to_player);
H3_GAME_FUNCTION(82410250, player_character_state_read);
H3_GAME_FUNCTION(8258E090, memory_copy);  // memcpy
H3_GAME_FUNCTION(8258E5C0, memory_fill);  // memset
H3_GAME_FUNCTION(8259F080, XGetLanguage);

namespace
{
    using namespace h3::native::objects::call_helpers;
    using namespace h3::native::vars;
    using h3::native::Whole;
    namespace objects = h3::native::objects;
    namespace tls = h3::native::game::tls;  // the list of each thread: where the parts of the game's state are
    namespace atomics = h3::native::cseries::atomics;
    namespace ppc = h3::native::cseries::ppc;
    namespace shared_events = h3::native::shared_events;  // the kinds of events of a match, with the names of the game
    using h3::native::game::Now;
    using h3::native::Call;
    using h3::native::GuestFrame;
    using objects::Load16;
    using objects::ShiftBit;
    using objects::Load32;
    using objects::Load8;
    using objects::Single;
    using objects::TlsSlot;

    constexpr uint32_t kSessionState = 0x679F8;      // in a session: how far it is; 4 and more: it runs
    constexpr uint32_t kConsoleSize = 280;           // in a session, for each console

}

// Chooses the name of a biped's animation while it is in the air or falls.
//   In:  r3 the biped; r4 the names {.., +4 this one}; r5 how it lands or was hit, 1 to 5
//   Out: r3 = the biped
// (name unconfirmed)
H3_REPLACE_INT(823929A8, biped_choose_air_animation, {
    constexpr uint32_t kFlies = 32, kUpwards = 77, kDownwards = 31;           // a setting of the biped; names of animations
    static constexpr uint32_t kNames[5] = {12, 24, 23, 21, 22};
    const uint32_t biped = ctx.r3.u32, names = ctx.r4.u32, how = ctx.r5.u32, data = Data(ctx, biped);
    if (Load8(data + uint32_t(Short(data + 358)) + 8) == 0)
        return biped;
    if (const uint32_t movement = Load8(data + 442);
        (Load16(data + 364) & kFlies) != 0 && (movement == 1 || movement == 3) && Load32(data + 16) == kNone)
        Store32(names + 4, Real(data + 128) > Real(kZero) ? kUpwards : kDownwards);  // its speed upwards
    else if (how >= 1 && how <= 5)
        Store32(names + 4, kNames[how - 1]);
    return biped;
})

// Tells the console which things its own menu shall offer for the game: the service record, the shared files, and the details of the
// match.
//   In:  r4 (byte) withDetails: also the details of the match
//   Out: r3 is the console's answer
// (name unconfirmed)
H3_REPLACE_INT(8239E7B8, guide_set_actions, {
    constexpr uint32_t kTestVersionAllows = kNetworkSettings + 5408;
    constexpr uint32_t kGuide = kMessageTask + 10548;                // {(handle), +4 64 bits: whose menu}
    constexpr uint32_t kActionSize = 52, kLetters = 23;              // {(2 bytes) which, +2 text, 16 bits a letter, .., +48 = 1}
    const bool withDetails = True(ctx.r4.u32);
    GuestFrame frame(ctx, base, 2320);
    const uint32_t actions = frame.Address(0), text = frame.Address(208);
    uint32_t count = 0;
    Store16(text, 0);
    // Nothing is offered in a version of the game with a demo video (the same question as in test_version_lacks_matchmaking). The released one has
    // none
    const auto HasDemoVideo = [&] { return Load8(kIsTestVersion) != 0 && (Load32(kTestVersionAllows) == 0 || Load8(kTestNoticeWasRead) == 0); };
    // Puts one more on the list, with its text in the user's language
    const auto Offer = [&](uint32_t which, uint32_t textNumber) {
        Store16(text, 0);
        const uint32_t menus = Call(ctx, base, user_interface_shared_globals_get);
        if (menus == 0 || Load32(menus + 28) == kNone || !True(Call(ctx, base, text_list_read, Load32(menus + 28), textNumber, text)))
            return;
        const uint32_t action = actions + count * kActionSize;
        Store16(action, which);
        Call(ctx, base, ustrncpy, action + 2, text, kLetters);
        Store32(action + 48, 1);
        ++count;
    };
    if (!HasDemoVideo())
    {
        Offer(0, menu::kShowServiceRecord);
        Offer(1, menu::kSharedFiles);
    }
    if (!HasDemoVideo() && withDetails)
        Offer(2, menu::kShowGameDetails);
    return Call(ctx, base, __imp__XCustomSetDynamicActions, Load32(kGuide), Whole{Load64(kGuide + 4)}, actions, count);
})

// Sets one of a session's settings (a byte that all consoles get), if this console leads it.
//   In:  r3 the setting's part of the session {functions, .., +24 16 bytes: who knows it, +40 1 it is set, +44 (byte) the setting}; r4
//        where the new one is
//   Out: r3 = 1, or 0 when this console doesn't lead the session
// (name unconfirmed)
H3_REPLACE_INT(823A2EC8, session_setting_set, {
    constexpr uint32_t kIsSet = 1;
    const uint32_t part = ctx.r3.u32, value = ctx.r4.u32;
    GuestFrame frame(ctx, base, 32);
    // Only the leading console may change what all share
    if (!True(Call(ctx, base, session_is_established_host, part)))
        return 0;
    // It is like that already: nothing to tell
    if (Load8(part + 44) == Load8(value) && (Load32(part + 40) & kIsSet) != 0)
        return 1;
    Store8(part + 44, Load8(value));
    Store32(part + 40, Load32(part + 40) | kIsSet);
    for (uint32_t k = 0; k < 16; ++k)
        Store8(part + 24 + k, 0);  // nobody knows the new one yet
    // Each setting has a function of its own for what else has to happen after a change
    CallMethod(ctx, base, part, 0);
    return 1;
})

// Tells the other consoles that something about a player in the rules of a game has changed.
//   In:  r3 the player; r4 what, one bit for each kind of change
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(823A9FD8, player_rules_changed, {
    constexpr uint32_t kSharedSize = 16;  // slot {.., +4 shared object}
    const uint32_t player = ctx.r3.u32, what = ctx.r4.u32;
    // Only the host tells it, and only in a real match
    if (Load8(TlsSlot(ctx, kGame) + 20) != simulation::kHost)
        return player;
    GuestFrame frame(ctx, base, 16);
    if (const uint32_t isFilm = Call(ctx, base, game_is_playback); True(isFilm))
        return isFilm;
    // The other consoles know the player as a shared thing; without one there is nobody to tell
    const uint32_t which = Call(ctx, base, engine_get_shared_player_object, player);
    if (which == kNone)
        return which;
    const uint32_t shared = Load32(TlsElement(ctx, tls::kNetworkEntities, which, kSharedSize) + 4);
    return shared == kNone ? shared : Call(ctx, base, shared_object_note_change, shared, kNone, what);
})

// Tells the console of a player that the player's character has picked something up (the event "unit pickup"), so that it can be shown
// there.
//   In:  r3 the character; r4 the tag of what it is; r5 another tag, for what isn't a weapon; r6 (2 bytes) how many
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(823AB750, unit_tell_pickup, {
    constexpr uint32_t kIsWeapon = 1u << 2, kLongestWait = kNetworkSettings + 1324, kEventBytes = 12;
    const uint32_t unit = ctx.r3.u32, tag = ctx.r4.u32, other = ctx.r5.u32, count = ctx.r6.u32;
    if (unit == kNone || tag == kNone || other == kNone)
        return unit;
    const uint32_t player = Load32(Data(ctx, unit) + 380);
    // Nobody plays this character: there is no display that could show it
    if (player == kNone)
        return unit;
    GuestFrame frame(ctx, base, 48);
    // The event: {(2 bytes) 1, +4 the tag, +8 (2 bytes) how many}
    const uint32_t objects = frame.Address(0), event = frame.Address(8);
    Store32(objects, unit);
    // The first 2 bytes of an object's tag say which type of object it is
    const uint32_t type = Load16(Load32(Load32(kTagAddresses) + (tag & 0xFFFF) * 8 + 4));
    Store32(event + 8, 0);
    Store32(event + 4, type < 32 && (1u << type & kIsWeapon) != 0 ? tag : other);
    Store16(event, 1);
    Store16(event + 8, count);
    return Call(ctx, base, network_event_send_to_player, shared_events::kUnitPickup, 1u, objects, player, kEventBytes, event,
        Load32(kLongestWait));
})

// Checks a file that came through the network, and finds a certain block in it. The game's own files are made of blocks: a head ("_blf"),
// then the content, then an end ("_eof") with a check number.
//   In:  r3 the file; r4 its size; r5 the four letters of the wanted block; r6 its version; r7 which kind of check number the end must have; r8 where
//        to put the content's size, or 0
//   Out: r3 = the content's address, or 0 when the file isn't valid
// (name unconfirmed)
H3_REPLACE_INT(823ADA60, network_message_unpack, {
    constexpr uint32_t kSmallest = 77;
    const uint32_t message = ctx.r3.u32, size = ctx.r4.u32, sizeAt = ctx.r8.u32;
    const uint32_t wantedName = ctx.r5.u32, wantedVersion = ctx.r6.u32, wantedCheck = ctx.r7.u32;
    GuestFrame frame(ctx, base, 128);
    const uint32_t byteAt = frame.Address(16), offsetAt = frame.Address(20), contentSizeAt = frame.Address(24), contentAt = frame.Address(28);
    Store32(contentSizeAt, 0);
    if (sizeAt != 0)
        Store32(sizeAt, 0);
    // The least that there can be: a head (48 bytes), the head of one block (12) and an end (17)
    if (size < kSmallest)
        return 0;
    Store32(offsetAt, 0);
    // The head tells how long it is itself, and in which order the bytes of each number stand
    if (!True(Call(ctx, base, file_read_header_block, message, size, byteAt, offsetAt)))
        return 0;
    const uint32_t isSwapped = Load8(byteAt);  // the sender's numbers begin with the lowest byte
    uint32_t part = message + Load32(offsetAt), content = 0;
    Store32(contentAt, 0);
    Store8(byteAt, 0);
    // From block to block, until the end block was found. The wanted one is remembered on the way
    for (;;)
    {
        Store32(frame.Address(4), 0);
        Store32(frame.Address(12), byteAt);
        if (!True(Call(ctx, base, file_read_block, part, message - part + size, isSwapped, wantedName, wantedVersion, offsetAt, contentAt,
            contentSizeAt))) return 0;
        if (Load32(contentAt) != 0)
        {
            content = Load32(contentAt);
            if (sizeAt != 0)
                Store32(sizeAt, Load32(contentSizeAt));
        }
        if (Load8(byteAt) != 0)
            break;  // that was the last part
        part += Load32(offsetAt);
    }
    // Only when nothing was changed on the way (by the check number) the content counts
    return True(Call(ctx, base, file_test_end_block, message, size, isSwapped, part, wantedCheck)) ? content : 0;
})

// Packs an event of the game and puts it on the list of messages for the other consoles.
//   In:  r3 the event
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(823AFB60, game_event_send_to_others, {
    constexpr uint32_t kSpace = 1024, kKind = 9;  // game: +20 (byte)
    const uint32_t event = ctx.r3.u32;
    GuestFrame frame(ctx, base, 1232);
    const uint32_t messageAt = frame.Address(0), stream = frame.Address(16), space = frame.Address(176);
    if (const uint32_t isFilm = Call(ctx, base, game_is_playback); True(isFilm) || Load8(TlsSlot(ctx, kGame) + 20) == simulation::kSynchronousClient)
        return isFilm;
    Call(ctx, base, bitstream_initialize, stream, space, kSpace);
    Call(ctx, base, bit_stream_start, stream, 1u);
    Call(ctx, base, bitstream_write_player_change, stream, event);
    uint32_t result = Call(ctx, base, bitstream_write_finish, stream);
    // {.., +8 room in bytes, .., +20 (byte) it didn't fit, +24 bits so far, .., +40 more bits}
    const int32_t bits = int32_t(Load32(stream + 24)), bytes = int32_t(Load32(stream + 24) + Load32(stream + 40) + 7) / 8;
    if (bits > int32_t(Load32(stream + 8) << 3) || Load8(stream + 20) != 0)
        return result;
    const uint32_t list = Load32(kSimulation + 20);
    Store32(messageAt, 0);
    result = Call(ctx, base, simulation_queue_make_room, list, kKind, uint32_t(bytes), messageAt);
    const uint32_t message = Load32(messageAt);
    if (message == 0)
        return result;
    Call(ctx, base, memory_copy, Load32(message + 12), space, uint32_t(bytes));
    return Call(ctx, base, simulation_queue_add, list, message);
})

// Brings what this console tells the session about itself up to date: its name, its connection, which maps it has. Not more often than it
// is allowed to.
//   In:  r3 session {.., +16 which one, .., +32 its members, ..}; r4 what the session knows now {.., +36 state, .., +48 192 bytes}
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(823B3D28, session_update_own_description, {
    // {.., +2 name, 16 letters, +34 another one, 32 letters, +98 (byte), +120, +140 .. +164, +1744 ..}
    constexpr uint32_t kLastTimes = kOwnReports + 2444;     // for each session, when it was done
    constexpr uint32_t kMostMaps = 32, kKnownMaps = kNetworkSettings + 5444;
    constexpr uint32_t kSize = 192, kAddressSize = 36, kStateWithoutCheck = 6;
    const uint32_t session = ctx.r3.u32, known = ctx.r4.u32;
    GuestFrame frame(ctx, base, 480);
    const uint32_t countAt = frame.Address(0), address = frame.Address(16), own = frame.Address(64), maps = frame.Address(256);

    // Too early for another report?
    const uint32_t lastTimeAt = kLastTimes + Load32(session + 16) * 4, lastTime = Load32(lastTimeAt), now = Now(ctx, base);
    if (int32_t(now - lastTime) < int32_t(Load32(kNetworkSettings + 900)))
        return now;
    Store32(own + 188, 0);
    const uint32_t connection = Load8(kLifeCycle) != 0 ? Load32(kLifeCycle + 100) : 0;
    // Begin with everything 0
    Call(ctx, base, memory_fill, own, 0u, kSize);

    // The two names
    const auto CopyText = [&](uint32_t to, uint32_t from, uint32_t most) {
        for (uint32_t i = 0; i < most; ++i)
        {
            const uint32_t letter = Load16(from + i * 2);
            Store16(to + i * 2, letter);
            if (letter == 0)
                break;
        }
        Store16(to + (most - 1) * 2, 0);
    };
    CopyText(own, kOwnReports + 2, 16);
    CopyText(own + 32, kOwnReports + 34, 32);
    Store32(own + 132, 0);
    Store32(own + 136, 0);
    Store8(own + 140, 0);
    Store32(own + 144, 0);

    // Where in the world it is, and how good the connection is
    if (Load32(kConsoleLanguage) == kNone)
        Store32(kConsoleLanguage, Call(ctx, base, language_from_console, Call(ctx, base, XGetLanguage)));
    Store32(own + 176, Load32(kConsoleLanguage));
    Call(ctx, base, session_collect_bandwidth, session, own + 160);
    Call(ctx, base, bit_history_percentages, connection, own + 148, own + 152, own + 156);
    Store32(own + 144, Call(ctx, base, network_get_nat_type));
    if (Load8(kOwnReports + 98) != 0)
    {
        Store32(own + 132, Load32(kOwnReports + 120));
        if (const uint32_t speed = Load32(connection + 0x21F40); speed != kNone)
        {
            Store32(own + 136, speed);
            Store8(own + 140, Load8(connection + 0x21E0A));
        }
    }

    // Which of the game's maps it has, one bit each
    Store8(own + 128, Load8(kHasStorage));
    Store32(countAt, kMostMaps);
    Call(ctx, base, loaded_things_list_names, maps, countAt);
    uint32_t hasMaps = 0;
    for (int32_t i = 0; i < int32_t(Load32(countAt)); ++i)
        for (uint32_t k = 0; k < kMostMaps; ++k)
            if (Load32(kKnownMaps + k * 8) == Load32(maps + uint32_t(i) * 4))
            {
                hasMaps |= 1u << k;
                break;
            }
    // What the parts of the game have noted about this console since then
    Store32(own + 96, hasMaps);
    Store32(own + 180, 1);
    Store32(own + 184, 1);
    Store32(own + 120, Load16(kOwnReports + 144));
    Store32(own + 124, Load32(kOwnReports + 148));
    Store32(own + 100, Load32(kOwnReports + 156));
    Store32(own + 104, Load32(kOwnReports + 160));
    Store32(own + 108, Load32(kOwnReports + 164));
    Store64(own + 112, Load64(kOwnReports + 1744));
    Store32(own + 188, Load32(kOwnReports + 140));

    // The console's address: the present one, and the one that the session has
    const uint32_t members = Load32(session + kSessionState) != 0 && Load32(session + 40) != kNone ? session + 32 : 0;
    uint32_t localAddress = Call(ctx, base, network_get_local_address, address);
    if (!True(localAddress))
    {
        for (uint32_t k = 0; k < kAddressSize; k += 4)
            Store32(address + k, 0);
        for (uint32_t k = 0; k < 6; ++k)
            Store8(address + 10 + k, Load8(kOwnAddress + k));
    }
    const bool isMember = members != 0 && Load32(members + 8) != kNone;
    const uint32_t knownAddress = isMember ? members + Load32(members + 19060) * kConsoleSize + 40 : address;
    if (Load32(known + 36) != kStateWithoutCheck && std::memcmp(base + known + 48, base + own, kSize) == 0
        && std::memcmp(base + address, base + knownAddress, kAddressSize) == 0)
        return localAddress;  // nothing is new
    localAddress = Call(ctx, base, session_send_own_description, session, address, own);
    if (!True(localAddress))
        return localAddress;
    const uint32_t sent = Now(ctx, base);
    Store32(lastTimeAt, sent);
    return sent;
})

// Puts a task on a list of eight for another thread, which reads or writes a file (or the like).
//   In:  r3 the tasks {.., +16 the last number, .., +10632 the list, 592 bytes each, .., +15368 a thread or -1, +15372}
//        r4 which kind of task
//        r5 264 bytes that belong to it
//        r6 a text
//        r7 33 bytes with a name, or 0
//        r8, r9 (64 bits each), r10 and one more byte on the stack: numbers that belong to it
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(823B7708, task_list_add, {
    constexpr uint32_t kList = 10632, kTaskSize = 592, kCount = 8, kTextSize = 256;
    constexpr uint32_t kIsReady = 0x82084F90;  // a function: is the other thread ready?
    const uint32_t tasks = ctx.r3.u32, kind = ctx.r4.u32, details = ctx.r5.u32, text = ctx.r6.u32, name = ctx.r7.u32, thirdNumber = ctx.r10.u32;
    const uint64_t firstNumber = ctx.r8.u64, secondNumber = ctx.r9.u64;
    const uint32_t note = Load8(ctx.r1.u32 + 87);
    GuestFrame frame(ctx, base, 928);
    // The task is put together here first, so that the other thread never sees a half of it
    const uint32_t task = frame.Address(0), textCopy = frame.Address(592);
    Call(ctx, base, csstrncpy, textCopy, text, kTextSize);
    Store8(textCopy + kTextSize - 1, 0);
    // Begin with everything 0
    Call(ctx, base, memory_fill, task, 0u, kTaskSize);
    Store32(task, kind);
    Call(ctx, base, memory_copy, task + 8, details, 264u);
    atomics::Barrier();
    Store32(task + 272, atomics::Add(base, tasks + 16, -1));  // its number: they go down
    Store8(task + 332, note);
    uint32_t result = Call(ctx, base, csstrncpy, task + 333, textCopy, kTextSize);
    Store8(task + 588, 0);
    if (name != 0)
        result = Call(ctx, base, memory_copy, task + 276, name, 33u);
    const uint32_t list = tasks + kList;
    Store64(task + 312, firstNumber);
    Store64(task + 320, secondNumber);
    Store32(task + 328, thirdNumber);
    // Let the other thread finish what it is doing with the list
    if (Load32(list + 4736) != kNone)
        result = Call(ctx, base, wait_until_done, list + 4740, kIsReady, 1u, 0u, 0u, 0u);
    // Into the first free place. If there is none, the task is forgotten
    for (uint32_t i = 0; i < kCount; ++i)
        if (const uint32_t place = list + i * kTaskSize; Load32(place) == 0)
            return Call(ctx, base, memory_copy, place, task, kTaskSize);
    return result;
})

// Sends the states of players to the consoles of a session, but not to the console that a player plays on.
//   In:  r3 session {.., +148 the players, 160 bytes each {which, .., +20 its console's address, 6 bytes}}; r4 which players, one bit
//        each; r5 a message for each, 116 bytes
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(823BDE18, session_send_player_states, {
    constexpr uint32_t kPlayerCount = 16, kPlayerSize = 160, kMessageSize = 116, kStateSize = 76, kAddressSize = 6;
    const uint32_t session = ctx.r3.u32, players = ctx.r4.u32, messages = ctx.r5.u32;
    GuestFrame frame(ctx, base, 208);
    const uint32_t foundAt = frame.Address(0), cursor = frame.Address(24), state = frame.Address(32);
    uint32_t result = session;
    for (uint32_t i = 0; i < kPlayerCount; ++i)
    {
        // Only for players who are there and who are wanted
        const uint32_t player = session + 148 + i * kPlayerSize;
        if (Load32(player) == kNone || (players >> i & 1) == 0)
            continue;
        result = Call(ctx, base, player_character_state_read, player, messages + i * kMessageSize, 0u, state);
        // A player without a character has no state
        if (!True(result))
            continue;
        const uint32_t which = Load32(player);
        Store32(cursor, 16);  // all consoles
        Store32(cursor + 4, 0);
        // Each console has a list of states of its own that still have to be sent to it
        while (True(result = Call(ctx, base, masked_entry_next, session, cursor, foundAt)))
        {
            const uint32_t console = Load32(foundAt);
            // The player's own console knows it best
            if (std::memcmp(base + console + 24, base + player + 20, kAddressSize) == 0)
                continue;
            const uint32_t states = Load32(console + 12) + 16664;  // {.., +16 which are new, one bit each, .., +24 those}
            if (states == 0)
                continue;
            Call(ctx, base, memory_copy, states + which * kStateSize + 24, state, kStateSize);
            Store32(states + 16, ShiftBit(which) | Load32(states + 16));
        }
    }
    return result;
})

// Reacts to a console that takes too long to load a map: the leader notes it, the others begin the connection to the leader again.
//   In:  r3 {session's address, .., +8 what this console does}
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(823BE658, session_restart_connection, {
    constexpr uint32_t kIsNoted = 0x1F368, kNote = 0x1F369;  // (bytes)
    constexpr uint32_t kRuns = 4;
    const uint32_t part = ctx.r3.u32;
    GuestFrame frame(ctx, base, 48);
    const uint32_t foundAt = frame.Address(0), cursor = frame.Address(8);
    Store32(foundAt, 0);
    Store32(cursor, 10);  // the leader
    Store32(cursor + 4, 0);
    const uint32_t hasLeader = Call(ctx, base, masked_entry_next, part, cursor, foundAt);
    // The host (its kinds are 3 to 6): only a note, which other parts of the game look at
    if (const uint32_t does = Load32(part + 8); does >= 3 && does <= 6)
    {
        if (Load8(kSavedGames + kIsNoted) == 0)
            Store8(kSavedGames + kNote, 1);
        return hasLeader;
    }
    const uint32_t leader = Load32(foundAt);
    // Is there a connection to the leader that can be begun again?
    if (leader == 0 || Load32(leader + 64) == 0 || Load32(leader + 44) != 0)
        return hasLeader;
    const uint32_t session = Load32(Load32(part) + 12);
    if (session == 0 || Load32(session + kSessionState) != kRuns)
        return hasLeader;
    // Back to the first step of the exchange with the leader, unless it is there already
    if (Load32(leader + 48) != 1 || Load32(leader + 52) != kNone)
    {
        Store32(leader + 52, kNone);
        Store32(leader + 48, 1);
        Call(ctx, base, simulation_view_send_state, leader);
        Call(ctx, base, simulation_view_update_state, leader);
    }
    return Call(ctx, base, simulation_wait_for_consoles_begin, part, 0u);
})

// Are two players of a network game in the same team?
//   In:  r3 and r4 the players
//   Out: r3 = 1 or 0
// (name unconfirmed)
H3_REPLACE_INT(823C0648, network_players_same_team, {
    constexpr uint32_t kIsNetworkGame = 953, kFirst = 172, kUserSize = 36;  // (byte); a player: {team, .., +20 (byte) 1 is there, ..}
    if (Load8(kVoices + kIsNetworkGame) == 0)
        return 0;
    const auto Team = [](uint32_t player) {
        const uint32_t user = kVoices + kFirst + player * kUserSize;
        return (Load8(user + 20) & 1) != 0 ? Load32(user) : kNone;
    };
    const uint32_t team = Team(ctx.r3.u32);
    return team != kNone && team == Team(ctx.r4.u32) ? 1 : 0;
})

// Copies who is in the session, who leads it, and which console is which to the table that the rest of the game reads (that of the
// voices).
//   In:  nothing
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(823C2168, network_users_refresh, {
    constexpr uint32_t kIsNetworkGame = 953, kMode = 20, kLeader = 24, kLeadingConsole = 28, kOthers = 32, kConsoles = 36, kConsoleCount = 32;
    enum Mode : uint32_t { kInMenus = 1, kInGame = 2 };
    GuestFrame frame(ctx, base, 64);
    const uint32_t sessionAt = frame.Address(0), leaderAt = frame.Address(4), consoleAt = frame.Address(8);
    const uint32_t members = Call(ctx, base, network_peer_get_session_id);
    Store32(sessionAt, 0);
    Store32(leaderAt, kNone);
    Store32(consoleAt, kNone);
    uint32_t hasSession = 0;
    // In the menus it is the session of the group, in a match that of the match
    if (Load8(kVoices + kIsNetworkGame) != 0)
    {
        if (const uint32_t mode = Load32(kVoices + kMode); mode == kInMenus)
            hasSession = Call(ctx, base, party_session_find, sessionAt);
        else if (mode == kInGame)
            hasSession = Call(ctx, base, network_game_get_session, sessionAt);
    }
    uint32_t result;
    if (True(hasSession) && members != 0 && True(Call(ctx, base, session_get_leader_values, leaderAt, consoleAt)))
    {
        // With a session: its leader, and all consoles with which the leader is connected, except the leader itself
        const uint32_t leader = Load32(leaderAt);
        Store32(kVoices + kLeader, leader);
        Store32(kVoices + kLeadingConsole, Load32(consoleAt));
        const uint32_t itself = (leader & 63) < 32 ? 1u << (leader & 31) : 0;
        Store32(kVoices + kOthers, Load16(members + leader * kConsoleSize + 248) & ~itself);
        for (uint32_t i = 0; i < kConsoleCount; ++i)
            Store32(kVoices + kConsoles + i * 4, Call(ctx, base, session_find_peer_of, members, i));
        // Who has left goes out first, then those who are new come in
        Call(ctx, base, network_users_remove_gone, members);
        result = Call(ctx, base, network_users_add_new, members);
    }
    else
    {
        // Without a session nobody is left in the table
        Store32(kVoices + kLeader, kNone);
        Store32(kVoices + kLeadingConsole, kNone);
        Store32(kVoices + kOthers, 0);
        for (uint32_t i = 0; i < kConsoleCount; ++i)
            Store32(kVoices + kConsoles + i * 4, kNone);
        result = Call(ctx, base, network_users_remove_gone, members);
    }
    return members != 0 ? Call(ctx, base, network_players_refresh, members) : result;
})

// Ends the getting of a file from the online service that something has asked for, and sets the next pause to two
// seconds.
//   In:  r3 the request {.., +272 which connection, .., +1640 how far it is, +1644 its number, .., +1668 how long to wait, +1672}
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(823C3100, wanted_file_end, {
    constexpr uint32_t kSessionSize = 0xF858, kPause = 2000;  // milliseconds
    enum Step : uint32_t { kNone_ = 0, kAsks = 1, kWaits = 2, kMeasures = 3, kAnswers = 4 };
    const uint32_t search = ctx.r3.u32, step = Load32(search + 1640);
    GuestFrame frame(ctx, base, 32);
    uint32_t result = search;
    // Stop what is under way at the moment: a question to the service, or the measuring of a connection
    if (step == kAsks || step == kAnswers)
        result = Call(ctx, base, search_request_cancel, search);
    else if (step == kMeasures)
        result = Call(ctx, base, server_queue_remove, kWebConnections + Load32(search + 272) * kSessionSize, Load32(search + 1644));
    // Nothing is under way any more
    Store32(search + 1640, kNone_);
    Store32(search + 1668, kPause);
    Store32(search + 1672, kNone);
    return result;
})
