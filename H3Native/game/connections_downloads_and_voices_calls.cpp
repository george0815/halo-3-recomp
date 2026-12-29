// Functions for network games: connections between consoles, who joins a session, stored files that are downloaded, and who hears whom.
//
// They call other functions of the game or change its memory, in the same order as the original.
// H3Native/README.md explains how to read these functions; names are guesses.

#include "game/network_clock.h"
#include "cseries/bit_streams.h"
#include "objects/call_helpers.h"
#include "replace.h"
#include "types/variables_levels.h"
#include "types/variables_network.h"

#include <cstdint>
#include <cstring>

H3_GAME_FUNCTION(820817B0, memory_copy_fast);
H3_GAME_FUNCTION(82082070, csstrncpy);
H3_GAME_FUNCTION(820846A8, lock_take);
H3_GAME_FUNCTION(820847D0, lock_release);
H3_GAME_FUNCTION(82085528, datum_delete);
H3_GAME_FUNCTION(82095E20, system_get_date);
H3_GAME_FUNCTION(820A2DC0, bitstream_write_finish);
H3_GAME_FUNCTION(82126AC8, simulation_view_flush);
H3_GAME_FUNCTION(821ED7A8, file_read_whole_begin);
H3_GAME_FUNCTION(822210E8, bitstream_reset);
H3_GAME_FUNCTION(82221398, bitstream_write_bool);
H3_GAME_FUNCTION(82221480, bitstream_write_bits);
H3_GAME_FUNCTION(82221768, bitstream_read_bits);
H3_GAME_FUNCTION(8226D7E8, forge_is_running);
H3_GAME_FUNCTION(8239EAC0, list16_initialize);
H3_GAME_FUNCTION(823A1600, session_is_host);
H3_GAME_FUNCTION(823B2C80, own_report_get);
H3_GAME_FUNCTION(823B2D08, own_report_set);
H3_GAME_FUNCTION(823C0648, network_players_same_team);
H3_GAME_FUNCTION(823C0B90, network_player_get_controller);
H3_GAME_FUNCTION(823C0BD8, network_player_is_flagged);
H3_GAME_FUNCTION(823C82D0, match_description_unpack);
H3_GAME_FUNCTION(823CC438, session_row_add);
H3_GAME_FUNCTION(823CC510, session_row_remove);
H3_GAME_FUNCTION(823D1748, session_test_player_request);
H3_GAME_FUNCTION(823D30F0, connections_measure_is_done);
H3_GAME_FUNCTION(823D3160, socket_part_get_state);
H3_GAME_FUNCTION(823D3258, connections_measure_get_result);
H3_GAME_FUNCTION(823D9568, connection_send);
H3_GAME_FUNCTION(823DB288, connections_get_messages_per_second);
H3_GAME_FUNCTION(823DD230, address_is_same);
H3_GAME_FUNCTION(823EE0B8, packet_limit_size);
H3_GAME_FUNCTION(823EE168, network_send_packet);
H3_GAME_FUNCTION(823FE418, system_session_get_id);
H3_GAME_FUNCTION(824037F0, found_games_note_bad);
H3_GAME_FUNCTION(82405210, web_cache_find_file);
H3_GAME_FUNCTION(824052C0, web_cache_stop_entry);
H3_GAME_FUNCTION(824059C8, text_print_260);
H3_GAME_FUNCTION(82418588, channel_close);
H3_GAME_FUNCTION(8241FFC0, voice_is_recent);
H3_GAME_FUNCTION(82420868, voice_dead_can_hear);
H3_GAME_FUNCTION(82421000, voice_update_talk_button);
H3_GAME_FUNCTION(8258E090, memory_copy);  // memcpy
H3_GAME_FUNCTION(8258E5C0, memory_fill);  // memset
H3_GAME_FUNCTION(8258F280, game_strncmp);  // strncmp
H3_GAME_FUNCTION(8259E4F0, XeCryptShaInit);
H3_GAME_FUNCTION(8259E4F8, XeCryptShaUpdate);
H3_GAME_FUNCTION(8259E500, XeCryptShaFinal);
H3_GAME_FUNCTION(82609B40, XNetQosRelease);

namespace
{
    using namespace h3::native::objects::call_helpers;
    using namespace h3::native::cseries::bit_streams;
    using namespace h3::native::vars;
    namespace vars = h3::native::vars;
    using h3::native::Whole;
    namespace objects = h3::native::objects;
    namespace ppc = h3::native::cseries::ppc;
    using h3::native::game::Now;
    using h3::native::Call;
    using h3::native::CallIndirect;
    using h3::native::GuestFrame;
    using objects::Load16;
    using objects::Load32;
    using objects::Load8;
    using objects::Single;
    using objects::TlsSlot;

    constexpr uint32_t kSessionState = 0x679F8;      // in a session: how far it is; 4 and more: it runs

    // The data of a tag, by its number
    uint32_t TagOf(uint32_t tag) { return Load32(Load32(kTagAddresses) + (tag & 0xFFFF) * 8 + 4); }
}

// Empties the last 88 bytes of what is noted at a place, and counts that.
//   In:  r3 which one of the places, 2336 bytes each
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(823C6FF8, record_block_clear_end, {
    constexpr uint32_t kPlaceSize = 2336, kChanged = 6;
    const uint32_t which = ctx.r3.u32, place = kNetworkSavesUsers + which * kPlaceSize;
    GuestFrame frame(ctx, base, 320);
    const uint32_t keyAt = frame.Address(0), numberAt = frame.Address(4), data = frame.Address(16);  // 272 bytes
    // Begin with everything 0
    Call(ctx, base, memory_fill, data, 0u, 200u);
    Call(ctx, base, memory_fill, data + 200, 0u, 72u);
    Store32(data + 236, kNone);
    Store32(data + 232, kNone);
    uint32_t result = Call(ctx, base, own_report_get, which, keyAt, data, numberAt);
    if (True(result))
    {
        Call(ctx, base, memory_fill, data + 112, 0u, 88u);
        result = Call(ctx, base, own_report_set, which, Load32(keyAt), data, Load32(numberAt));
    }
    // It counts as changed in any case
    Store32(place + 48, kChanged);
    Store32(place + 60, Load32(place + 60) + 1);
    return result;
})

// Handles the wish of a player at this console to join a session: the console that leads adds them, any other one asks the leader. Asks
// again only after some time.
//   In:  r3 session; r4 which of its places for wishes; r5 the player's id (8 bytes); r6 and r7 the numbers of the user and
//        of the controller; r8 who the player is, 200 bytes; r9 the settings of the voice
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(823CEB90, session_ask_to_add_player, {
    constexpr uint32_t kWishes = 426808, kWishSize = 16;   // {id, 8 bytes, +8 answer, +12 when we asked}
    constexpr uint32_t kNoAnswer = 21, kMessage = 30, kMessageSize = 240, kWait = kNetworkSettings + 904;
    const uint32_t session = ctx.r3.u32, place = ctx.r4.u32, id = ctx.r5.u32, userNumber = ctx.r6.u32, controllerNumber = ctx.r7.u32;
    const uint32_t player = ctx.r8.u32, voiceSettings = ctx.r9.u32;
    const uint32_t wish = session + kWishes + place * kWishSize, members = session + 32;
    GuestFrame frame(ctx, base, 352);
    const bool isSame = std::memcmp(base + wish, base + id, 8) == 0;
    if (isSame && Load32(wish + 8) != kNoAnswer)
        return session;  // it has its answer already
    if (!isSame)
    {
        // A new wish
        Copy(wish, id, 8);
        Store32(wish + 8, kNoAnswer);
        Store32(wish + 12, 0);
    }
    if (const uint32_t state = Load32(session + kSessionState); state < 4 || state >= 10)
        return session;  // this console isn't in it, or it leaves already

    const uint32_t lastTime = Load32(wish + 12);
    if (int32_t(Now(ctx, base) - lastTime) < int32_t(Load32(kWait)))
        return Load32(kHeldTime);
    Store32(wish + 12, Now(ctx, base));
    const uint32_t ownConsole = Load32(session + 19092);
    uint32_t result = Call(ctx, base, session_row_add, members, id, ownConsole, place, userNumber, controllerNumber, player, voiceSettings);
    if (!True(result))
        return result;
    if (True(Call(ctx, base, session_is_host, session)))
    {
        // This console is the host
        Store8(frame.Address(7), 1);
        const uint32_t answer = Call(ctx, base, session_test_player_request, session, id, Load32(session + 19092), place,
            Whole{Load64(player + 64)}, Load8(player + 73),
                                     Load8(player + 80));
        if (answer == 0)
            return answer;
        Store32(wish + 8, answer);
        return Call(ctx, base, session_row_remove, members, id);
    }
    result = Call(ctx, base, session_is_host, session);
    if (True(result))
        return result;

    // {the session's name, 8 bytes, +8 place, +12 id, +20, +24, .., +32 the player, 200 bytes, +232}
    const uint32_t message = frame.Address(16);
    Call(ctx, base, memory_fill, message + 32, 0u, 200u);
    Call(ctx, base, memory_fill, message, 0u, kMessageSize);
    Call(ctx, base, system_session_get_id, Load32(session + 426736), message);
    Store32(message + 8, place);
    Store32(message + 20, userNumber);
    Store32(message + 24, controllerNumber);
    Store64(message + 12, Load64(id));
    result = Call(ctx, base, memory_copy, message + 32, player, 200u);
    Store32(message + 232, voiceSettings);
    const uint32_t connection = Load32(session + (Load32(session + 48) + 1592) * 12);  // to the console that leads
    if (connection == kNone)
        return result;
    return Call(ctx, base, connection_send, Load32(session + 8), Load32(session + 16), connection, 0u, kMessage, kMessageSize, message);
})

// Tells as which kind of thing an object is kept the same on all consoles.
//   In:  r3 the object's tag; r4 NONE when nobody made it (only matters for weapons); r5 (byte) for crates: another kind
//   Out: r3 = the kind, or NONE when each console has its own
// (name unconfirmed)
H3_REPLACE_INT(823D2188, object_get_network_kind, {
    enum Type : uint32_t { kBiped = 0, kVehicle = 1, kWeapon = 2, kEquipment = 3, kTerminal = 4, kProjectile = 5, kScenery = 6,
                kMachine = 7, kControl = 8, kCrate = 10 };
    enum Kind : uint32_t { kKindBiped = 14, kKindEquipment = 15, kKindThing = 16, kKindVehicle = 18, kKindProjectile = 19,
                kKindWeapon = 20, kKindDevice = 21 };
    const uint32_t tag = ctx.r3.u32, definition = TagOf(tag);
    switch (uint32_t(Short(definition)))
    {
        case kBiped: return kKindBiped;
        case kVehicle: return kKindVehicle;
        case kWeapon: return ctx.r4.u32 == kNone ? kKindWeapon : kNone;
        case kEquipment: return kKindEquipment;
        case kProjectile: return kKindProjectile;
        case kTerminal:
        case kMachine:
        case kControl: return kKindDevice;
        case kScenery:
        {
            // Only scenery that means something in a multiplayer game, or that can break
            GuestFrame frame(ctx, base, 16);
            if (True(Call(ctx, base, forge_is_running)))
                return int32_t(Load32(definition + 236)) > 0 ? kKindThing : kNone;
            const uint32_t modelTag = Load32(definition + 64);
            if (modelTag == kNone || int32_t(Load32(TagOf(modelTag) + 136)) <= 0)
                return kNone;
            // Can it break? Its model says into which parts, and what happens to them
            const uint32_t damage = Load32(TagOf(modelTag) + 140);
            return int32_t(Load32(damage + 196)) > 0 || int32_t(Load32(damage + 244)) > 0 ? kKindThing : kNone;
        }
        case kCrate:
        {
            const bool isOther = True(ctx.r5.u32);
            const uint32_t modelTag = Load32(definition + 64);
            // Without a model there is nothing to see or to push
            if (modelTag == kNone)
                return kNone;
            // One that can't move doesn't need it
            if (const uint32_t physics = Load32(TagOf(modelTag) + 60); physics != kNone && (Load32(TagOf(physics)) & 2) != 0)
                return kNone;
            return kKindThing + (isOther ? 1 : 0);
        }
        default: return kNone;
    }
})

// Moves the waiting messages of one list to the end of another one, until one comes that begins something new.
//   In:  r3 the list that gets them; r4 the other one {(byte) in use, +4 how many in all, +8 bytes in all, +12 how many, +16 bytes, +20
//        first, +24 last}; a message is {kind, +4 the next one, +8 size, +12 its bytes}
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(823D6800, message_lists_join, {
    constexpr uint32_t kUpdate = 6, kHeaderSize = 16;  // 16 bytes for each message
    constexpr uint32_t kReads = 3, kFinished = 5;
    const uint32_t to = ctx.r3.u32, from = ctx.r4.u32;
    GuestFrame frame(ctx, base, 240);
    const uint32_t stream = frame.Address(0);  // {bytes, +4 end, +8 size, +12, +16 what it does, +20 (byte) error, +24 bits so far, ..}
    uint32_t result = to;
    const int32_t count = Load8(from) != 0 ? int32_t(Load32(from + 12)) : 0;
    for (int32_t i = 0; i < count; ++i)
    {
        // Take the first one off
        const uint32_t message = Load32(from + 20);
        if (message != 0)
        {
            Store32(from + 20, Load32(message + 4));
            Store32(from + 12, Load32(from + 12) - 1);
            Store32(from + 16, Load32(from + 16) - Load32(message + 8) - kHeaderSize);
            Store32(message + 4, 0);
        }
        if (Load32(from + 20) == 0)
            Store32(from + 24, 0);
        const uint32_t size = Load32(message + 8) + kHeaderSize;
        Store32(from + 4, Load32(from + 4) - 1);
        Store32(from + 8, Load32(from + 8) - size);

        // Put it at the end of the other list
        Store32(to + 4, Load32(to + 4) + 1);
        Store32(to + 8, Load32(to + 8) + size);
        if (Load8(to) != 0)
        {
            Store32(Load32(to + 24) != 0 ? Load32(to + 24) + 4 : to + 20, message);
            Store32(to + 24, message);
            Store32(to + 12, Load32(to + 12) + 1);
            Store32(to + 16, Load32(to + 16) + size);
        }
        if (Load32(message) != kUpdate)
            continue;

        // Its first four bits say what it is
        const uint32_t byteCount = Load32(message + 8), bytes = Load32(message + 12);
        Store32(stream + 12, 1);
        Store32(stream + 8, byteCount);
        Store32(stream, bytes);
        Store32(stream + 4, bytes + byteCount);
        Call(ctx, base, bitstream_reset, stream, 0u);
        Call(ctx, base, bitstream_reset, stream, kReads);
        // Read it from the message, each number with as many bits as it was written with
        result = Call(ctx, base, bitstream_read_bits, stream, 4u);
        const bool isBroken = IsBroken(stream);
        Store32(stream + 16, kFinished);
        if (!isBroken && int32_t(result) >= 3 && int32_t(result) <= 5)
            break;
    }
    Store8(to, 1);
    return result;
})

// Begins to measure how much a console can send, from the start.
//   In:  r3 the connections of this console {.., +16 settings, .., +56 32 connections, 4328 bytes each, .., +138764 what we know now}
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(823D8F98, connections_restart_measuring, {
    constexpr uint32_t kConnectionCount = 32, kConnectionSize = 4328;
    const uint32_t all = ctx.r3.u32, settings = Load32(all + 16), measured = all + 138764, history = all + 138840;
    GuestFrame frame(ctx, base, 48);
    Store8(all + 138780, 0);
    Store32(all + 138828, 1024);
    Store32(all + 138768, kNone);
    Store32(all + 138776, kNone);
    Store32(all + 138824, Load32(settings + 356));  // the least that we send
    Store64(all + 138784, 0);
    Store64(history, 0);
    Store64(history + 8, 0);
    for (const uint32_t at : {16u, 20u, 24u, 40u, 204u, 208u})
        Store32(history + at, 0);
    // Begin with everything 0
    Call(ctx, base, memory_fill, history + 44, 0u, 160u);

    // Begin a little below what was measured last, in units of 1024
    const int32_t begin = int32_t(uint32_t(int32_t(Load32(measured)) / 1024) - Load32(Load32(all + 16) + 352)), least = int32_t(Load32(all + 138824));
    Store32(all + 138832, uint32_t(begin > least ? begin : least));
    Store32(all + 139056, 0);
    Store32(all + 139060, 0);
    Copy(all + 139064, kZero, 4);
    Copy(all + 139068, kZero, 4);
    Store32(all + 139080, Now(ctx, base));
    Store32(all + 139084, Now(ctx, base));
    Store8(all + 139090, 1);
    const uint32_t now = Now(ctx, base);
    Store32(all + 139104, now);

    for (uint32_t i = 0; i < kConnectionCount; ++i)
    {
        const uint32_t connection = all + 56 + i * kConnectionSize;
        if (Load32(connection + 2672) == 0)
            continue;  // not in use
        if (Load8(connection + 4076) != 0)
        {
            if (Load8(connection + 4078) != 0)
            {
                Store32(connection + 4032, 0);
                Store32(connection + 4036, 0);
                Store32(connection + 4040, 0x100000);
                Store32(connection + 4044, 0);
                Store32(connection + 4048, 0);
            }
            Store8(connection + 4076, 0);
        }
        for (uint32_t at = 4052; at <= 4068; at += 4)
            Store32(connection + at, 0);
    }
    return now;
})

// Ends a connection that has been bad for too long, or notes that it is good now.
//   In:  r3 the connections of this console {.., +16 settings, .., +56 the connections, 4328 bytes each}; r4 which one
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(823DA928, connection_check_quality, {
    constexpr uint32_t kIsUp = 5, kTooBad = 16;  // a state; a reason to end it
    const uint32_t all = ctx.r3.u32, connection = all + 56 + ctx.r4.u32 * 4328;
    if (Load32(connection + 2672) == 0)
        return all;
    GuestFrame frame(ctx, base, 64);
    if (Load32(connection + 2572) == kIsUp)
    {
        const uint32_t lastGood = Load32(connection + 2644);
        if (int32_t(Now(ctx, base) - lastGood) < int32_t(Load32(Load32(all + 16) + 152)))
        {
            const uint32_t badSince = Load32(connection + 2824);
            const uint32_t badFor = Now(ctx, base) - badSince;
            const uint32_t upSince = int32_t(Load32(connection + 2572)) > 2 ? Load32(connection + 2656) : 0;
            const uint32_t now = Now(ctx, base), upFor = now - upSince;
            // How long both may last: other limits while we still measure what we can send
            const bool isMeasured = Load8(connection + 4076) != 0 && (Load8(connection + 4078) == 0 || Load8(connection + 4081) == 0);
            const uint32_t limits = Load32(all + 16) + (isMeasured ? 164 : 172);
            if (int32_t(badFor) >= int32_t(Load32(limits)) && int32_t(upFor) >= int32_t(Load32(limits + 4)))
                return Call(ctx, base, channel_close, connection, kTooBad);
            return now;
        }
    }
    const uint32_t now = Now(ctx, base);
    Store32(connection + 2824, now);
    return now;
})

// Sets how much may be sent through a connection, and works out if that is so little that it matters.
//   In:  r3 the connections of this console {.., +16 settings, ..}; r4 which one; r5 the size of a packet; f1 packets in a second
//   Out: r3 as it came
// (name unconfirmed)
H3_REPLACE_INT(823DC918, connection_set_rate, {
    constexpr uint32_t kFactor = 0x8202AF7C, kOther = 0x82022BBC;
    const uint32_t all = ctx.r3.u32, connection = all + ctx.r4.u32 * 4328, size = ctx.r5.u32;  // the connections begin at +56
    if (Load32(connection + 4140) == size)
        return all;
    GuestFrame frame(ctx, base, 32);
    Call(ctx, base, connections_get_messages_per_second, all, size, Load8(connection + 4134), Load8(connection + 4136));
    const double rate = ctx.f1.f64;  // the called function gives how many packets fit into a second
    const uint32_t settings = Load32(all + 16);
    const int32_t least = int32_t(Load32(settings + 376));
    bool isLittle = Load8(connection + 4133) != 0 && Single(rate + Real(kAlmostNothing)) < Single(Real(settings + 316) * Real(kFactor));
    if (Load8(connection + 4134) != 0 && Single(rate + Real(kAlmostNothing)) < Real(Load8(connection + 4136) != 0 ? kOther : kFactor))
        isLittle = true;
    StoreFloat(connection + 4144, rate);
    Store32(connection + 4140, uint32_t(std::max(int32_t(size), least)));
    Store8(connection + 4148, isLittle ? 1 : 0);
    return all;
})

// Adds a message to the packet that a view is filling for another console. A packet that is full, or that goes to another address, is sent
// first.
//   In:  r3 view {.., +8 who sends it, +12 the kinds of messages, 36 bytes each, .., +20 (byte) a packet is open, +21 its bytes, .., +1560
//        its address, 20 bytes, .., +1584 the stream}; r4 the address; r5 the message's kind; r6 its size; r7 the message
//   Out: r3 = 1, or 0 when it doesn't fit even into an empty packet
// (name unconfirmed)
H3_REPLACE_INT(823EE8A8, view_add_message, {
    constexpr uint32_t kPacketSize = 1536, kPlaceSize = 24, kHasNoBody = 2;
    const uint32_t view = ctx.r3.u32, address = ctx.r4.u32, kind = ctx.r5.u32, size = ctx.r6.u32, message = ctx.r7.u32;
    // a stream can keep where it was: +56 24 bytes for each, +52 how many
    const uint32_t stream = view + 1584, sizeAt = stream + 8, depthAt = stream + 52;
    GuestFrame frame(ctx, base, 112);
    const uint32_t roomAt = frame.Address(0);
    if (Load8(view + 20) != 0 && !True(Call(ctx, base, address_is_same, view + 1560, address)))
        Call(ctx, base, simulation_view_flush, view);

    // Forgets the message that was just written
    const auto GoBack = [&] {
        Store32(depthAt, Load32(depthAt) - 1);
        Call(ctx, base, memory_copy_fast, stream + 24, stream + 56 + Load32(depthAt) * kPlaceSize, kPlaceSize);
    };
    for (;;)
    {
        bool isNew = false;
        if (Load8(view + 20) == 0)
        {
            // Open a new packet
            Store32(roomAt, kPacketSize);
            if (!True(Call(ctx, base, packet_limit_size, 1u, 0u, roomAt)))
                return 0;
            const uint32_t room = Load32(roomAt), bytes = view + 21;
            Store32(stream, bytes);
            Store32(stream + 4, bytes + room);
            Store32(sizeAt, room);
            Call(ctx, base, bitstream_reset, stream, 0u);
            Store32(stream + 12, 1);
            Store32(stream + 16, 1);
            Store8(stream + 20, 0);
            for (const uint32_t at : {24u, 28u, 32u, 36u, 40u, 48u, 52u, 152u, 156u})
                Store32(stream + at, 0);
            Store32(stream + 44, Load32(stream));
            Copy(view + 1560, address, 20);
            isNew = true;
            Store8(view + 20, 1);
        }

        // Remember this place, then write: another message comes, its kind, its size, itself
        Call(ctx, base, memory_copy_fast, stream + 56 + Load32(depthAt) * kPlaceSize, stream + 24, kPlaceSize);
        Store32(depthAt, Load32(depthAt) + 1);
        Call(ctx, base, bitstream_write_bool, stream, 1u);
        const uint32_t description = Load32(view + 12) + kind * 36;  // {.., +8 settings, .., +20 function that writes it, ..}
        Call(ctx, base, bitstream_write_bits, stream, kind, 8u);
        Call(ctx, base, bitstream_write_bits, stream, size, 16u);
        if ((Load32(description + 8) & kHasNoBody) == 0)
            CallIndirect(ctx, base, Load32(description + 20), stream, size, message);
        if (int32_t(Load32(stream + 24) + 1) <= int32_t(Load32(sizeAt) << 3))
        {
            Store32(depthAt, Load32(depthAt) - 1);
            return 1;
        }
        GoBack();
        if (isNew)
            return 0;
        if (Load8(view + 20) != 0)
        {
            // Full: say that nothing comes any more, and send it
            Call(ctx, base, bitstream_write_bool, stream, 0u);
            Call(ctx, base, bitstream_write_finish, stream);
            Call(ctx, base, network_send_packet, Load32(view + 8), stream, view + 1560);
            Store8(view + 20, 0);
        }
    }
})

// Counts the entries in a list of eight that are in use and ready.
//   Out: r3 = how many
// (name unconfirmed)
H3_REPLACE_INT(823FE4A8, session_descriptions_count_ready, {
    constexpr uint32_t kEntrySize = 1592, kCount = 8;
    uint32_t count = 0;
    for (uint32_t i = 0; i < kCount; ++i)
        count += (Load32(kSystemSessionTasks + i * kEntrySize + 16) & 3) == 3 ? 1 : 0;
    return count;
})

// Goes through the files that a download brings (saved films, maps and the like): keeps those that have arrived and fit this game, gives
// up those that failed, and ends the download when all are done or it takes too long.
//   In:  r4 which download
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(82403B60, file_download_update, {
    // {.., +4 the kind of files we want, +8 (byte) bit 2: something is new, +12 list to fill, +16 how many files, .., +24 the files, ..,
    // +48 the downloads}
    constexpr uint32_t kDownloadSize = 16, kFileSize = 5224;
    constexpr uint32_t kOldestVersion = 0x8279E200, kNewestVersion = 11855, kFormat = 5, kLongest = kNetworkSettings + 704;
    constexpr uint32_t kDescriptionSize = 5064, kListRoom = 400, kListEntrySize = 64;
    enum Reason : uint32_t { kFailed = 1, kNotThere = 2, kNoName = 3, kIsEmpty = 4, kUnreadable = 5, kWrongKind = 6,
                kTooLate = 7, kWrongVersion = 8 };
    enum Progress : uint32_t { kHasArrived = 5, kIsNotThere = 3, kHasFailed = 4 };
    // {transfer, +4 what it is for, +8, +12 when it began}
    const uint32_t which = ctx.r4.u32, download = kFoundGames + 48 + which * kDownloadSize;
    const uint32_t transfer = Load32(download);
    if (transfer == kNone)
        return transfer;
    GuestFrame frame(ctx, base, 5200);
    const uint32_t description = frame.Address(0);  // {.., +4 format, +8 version, +12 version, +16 kind, ..}
    const bool isDone = True(Call(ctx, base, connections_measure_is_done, transfer));
    uint32_t result = ctx.r3.u32;
    const auto Refuse = [&](uint32_t file, uint32_t reason) { result = Call(ctx, base, found_games_note_bad, kFoundGames, file,
        reason); };
    // A file: {(byte) settings, .., +32 name and more, .., +92 (byte for each use) it is here, +96 which download, +100 its number there,
    //          +104 how far it is, +108 its name, 32 bytes, +132 its bytes, +136 their size, .., +144 its description, .., +5208 when it
    //          came}
    const auto Release = [&](uint32_t file) {
        Store32(file + 96, kNone);
        Store32(file + 100, kNone);
    };

    // Does the arrived file fit? 0 means yes
    const auto Judge = [&](uint32_t file) -> uint32_t {
        Call(ctx, base, list16_initialize, description);
        result = Call(ctx, base, match_description_unpack, Load32(file + 132), Load32(file + 136), description);
        if (!True(result))
            return kUnreadable;
        if (Load32(description + 4) != kFormat || int32_t(Load32(description + 8)) < int32_t(Load32(kOldestVersion))
            || int32_t(Load32(description + 12)) > int32_t(kNewestVersion))
            return kWrongVersion;
        return Load32(kFoundGames + 4) != Load32(description + 16) ? kWrongKind : 0;
    };

    // Puts the arrived file on the list and keeps its description
    const auto Keep = [&](uint32_t file) {
        const uint32_t list = Load32(kFoundGames + 12);  // {.., +192 how many, +196 the entries}
        if (list != 0 && Load32(download + 4) == 1 && (Load8(file) & 2) == 0 && int32_t(Load32(list + 192)) < int32_t(kListRoom))
        {
            const uint32_t entry = list + 196 + Load32(list + 192) * kListEntrySize;
            Copy(entry, file + 32, 8);
            Store16(entry + 8, Load16(file + 40));
            Call(ctx, base, memory_copy, entry + 10, file + 48, 20u);
            Copy(entry + 32, file + 108, 32);
            Store32(list + 192, Load32(list + 192) + 1);
        }
        Call(ctx, base, memory_copy, file + 144, description, kDescriptionSize);
        Store8(file, Load8(file) & 253);
        result = Now(ctx, base);
        Store32(file + 5208, result);
        Store8(file + Load32(download + 4) + 92, 1);
    };

    for (int32_t i = 0; i < int32_t(Load32(kFoundGames + 16)); ++i)
    {
        const uint32_t file = Load32(kFoundGames + 24) + uint32_t(i) * kFileSize;
        if (Load32(file + 96) != which)
            continue;
        const uint32_t number = Load32(file + 100);
        const uint32_t progress = Call(ctx, base, socket_part_get_state, Load32(download), number);
        result = progress;
        if (progress == Load32(file + 104))
            continue;
        Store32(file + 104, progress);
        if (progress < kIsNotThere)
            continue;  // still on its way
        if (progress == kIsNotThere)
            Refuse(file, kNotThere);
        else if (progress == kHasFailed)
            Refuse(file, kFailed);
        else if (!True(result = Call(ctx, base, connections_measure_get_result, Load32(download), number, file + 108)))
            Refuse(file, kNoName);
        else if (Load32(file + 132) == 0)
            Refuse(file, kIsEmpty);
        else
        {
            if (const uint32_t reason = Judge(file); reason != 0)
                Refuse(file, reason);
            else
                Keep(file);
            Store32(file + 132, 0);
            Store32(file + 136, 0);
            Store8(kFoundGames + 8, Load8(kFoundGames + 8) | 2);
        }
        Release(file);
    }

    // Too long? Only the first kind of download has a limit
    bool isLate = false;
    if (!isDone && Load32(download + 4) == 1)
    {
        const uint32_t began = Load32(download + 12);
        result = Now(ctx, base);
        isLate = int32_t(result - began) > int32_t(Load32(kLongest));
    }
    if (!isDone && !isLate)
        return result;
    for (int32_t i = 0; i < int32_t(Load32(kFoundGames + 16)); ++i)
    {
        const uint32_t file = Load32(kFoundGames + 24) + uint32_t(i) * kFileSize;
        if (Load32(file + 96) != which || (Load8(file) & 12) != 0)
            continue;
        if (isLate)
            Refuse(file, kTooLate);
        Release(file);
    }

    // Close the transfer, if its handle is still good
    const uint32_t handle = Load32(download);
    if (handle == kNone)
        return result;
    if (Load8(kMeasuringIsReady) != 0)
    {
        const uint32_t table = Load32(kMeasuringIsReady + 4), index = handle & 0xFFFF;
        if (int32_t(index) < int32_t(Load32(table + 56)))
        {
            const uint32_t entry = Load32(table + 68) + Load32(table + 36) * index;
            if (const int32_t salt = Short(entry); salt != 0 && salt == int32_t(handle) >> 16)
            {
                if (Call(ctx, base, XNetQosRelease, Load32(entry + 8)) == 0)
                    Store32(entry + 8, 0);
                result = Call(ctx, base, datum_delete, Load32(kMeasuringIsReady + 4), handle);
            }
        }
    }
    Store32(download + 8, 0);
    Store32(download + 12, 0);
    Store32(download, kNone);
    Store32(download + 4, kNone);
    return result;
})

// Begins to read a file from the web cache: files from the internet that are kept on the disk.
//   In:  r3 the cache {(byte) in use, +4 the next number, .., files of 180 bytes each}; r4 and r5 name and check number of the file; r6 where
//        to put its bytes; r7 how much room is there; r8 gets how many came; r9 where to put the number of this reading, or 0
//   Out: r3 = 1 when it has begun, else 0
// (name unconfirmed)
H3_REPLACE_INT(82404F18, web_cache_begin_reading, {
    constexpr uint32_t kLock = 50, kFileSize = 180, kFormat = 0x8203D118, kFolder = 0x82046D68, kIsRead = 2;
    const uint32_t list = ctx.r3.u32, name = ctx.r4.u32, id = ctx.r5.u32, bytes = ctx.r6.u32, size = ctx.r7.u32,
        sizeReadAt = ctx.r8.u32, numberAt = ctx.r9.u32;
    GuestFrame frame(ctx, base, 336);
    const uint32_t path = frame.Address(0);
    // From here on, no other thread may change it
    Call(ctx, base, lock_take, kLock);
    uint32_t hasBegun = 0;
    const uint32_t which = Load8(list) != 0 ? Call(ctx, base, web_cache_find_file, list, name, id) : kNone;
    // {.., +12 state, +16 number, +20 job, +24 the job has worked, +28 it is over, +32 the date, +40 where the bytes go, .., +144 its size,
    // +148 its name on the disk}
    const uint32_t file = list + which * kFileSize;
    if (which != kNone && int32_t(size) >= int32_t(Load32(file + 144)))
    {
        Call(ctx, base, text_print_260, path, kFormat, kFolder, file + 148);
        Call(ctx, base, web_cache_stop_entry, list, which);
        const uint32_t number = Load32(list + 4);
        Store32(file + 16, number);
        Store32(list + 4, number + 1);
        if (numberAt != 0)
            Store32(numberAt, Load32(file + 16));
        const uint32_t job = Call(ctx, base, file_read_whole_begin, path, bytes, size, sizeReadAt, 9u, 5u, file + 24, file + 28);
        Store32(file + 20, job);
        if (job != kNone)
        {
            Store32(file + 40, bytes);
            hasBegun = 1;
            Store32(file + 12, kIsRead);
            Call(ctx, base, system_get_date, file + 32);
        }
    }
    // Now the other threads may use it again
    Call(ctx, base, lock_release, kLock);
    return hasBegun;
})

// Remembers the checksum of something that was downloaded, so that it needn't be loaded again as long as it stays the same.
//   In:  r3 its name; r4 its bytes; r5 their size
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(82407D58, download_checksum_remember, {
    constexpr uint32_t kEntrySize = 276, kCount = 32, kNameSize = 256;
    constexpr uint32_t kFirstTime = kDownloadSums + kCount * kEntrySize;                            // when the first one came
    const uint32_t name = ctx.r3.u32, bytes = ctx.r4.u32, size = ctx.r5.u32;
    GuestFrame frame(ctx, base, 160);
    const uint32_t checksum = frame.Address(0);
    // The entry with this name; if there is none, the last one that is free
    uint32_t entry = 0;
    for (uint32_t i = 0; i < kCount; ++i)
    {
        const uint32_t each = kDownloadSums + i * kEntrySize;
        const bool isFree = Load8(each) == 0;
        if (!isFree && Call(ctx, base, game_strncmp, each, name, kNameSize) != 0)
            continue;
        entry = each;
        if (!isFree)
            break;
    }
    if (entry == 0)
        entry = kDownloadSums + (Load32(kFirstTime) & (kCount - 1)) * kEntrySize;  // all are taken: any one has to go
    Call(ctx, base, csstrncpy, entry, name, kNameSize);
    Store8(entry + kNameSize - 1, 0);
    Call(ctx, base, XeCryptShaInit, checksum);
    Call(ctx, base, XeCryptShaUpdate, checksum, bytes, size);
    const uint32_t result = Call(ctx, base, XeCryptShaFinal, checksum, entry + kNameSize);
    if (Load32(kFirstTime) != 0)
        return result;
    const uint32_t now = Now(ctx, base);
    Store32(kFirstTime, now);
    return now;
})

// Tells which players of a network game a player may talk to: in the menus all, in a running game only their own team.
//   In:  r4 player
//   Out: r3 = one bit for each of the 16 players
// (name unconfirmed)
H3_REPLACE_INT(8241FDF8, voice_get_possible_listeners, {
    constexpr uint32_t kIsNetworkGame = vars::kVoices + 953, kPlayers16 = 16, kUserSize = 36;  // (bytes)
    enum Mode : int32_t { kAfterGame = 3, kInGame = 4 };
    const uint32_t player = ctx.r4.u32;
    const int32_t mode = int32_t(Load32(vars::kVoices + 16));
    // No voices, or not at a time when somebody may talk
    if (Load8(kVoiceNotes) == 0 || Load8(kIsNetworkGame) == 0 || (mode != kAfterGame && mode != kInGame))
        return 0;
    const auto IsThere = [](uint32_t which) { return (Load8(vars::kVoices + 192 + which * kUserSize) & 1) != 0; };
    if (mode == kInGame && !IsThere(player))
        return 0;
    GuestFrame frame(ctx, base, 48);
    // In a running match only the others of the same team
    uint32_t listeners = 0;
    for (uint32_t i = 0; i < kPlayers16; ++i)
        if (IsThere(i) && (mode != kInGame || (i != player && True(Call(ctx, base, network_players_same_team, player, i)))))
            listeners |= 1u << i;
    return listeners;
})

// Works out which players at other consoles hear the players at this one.
//   In:  nothing
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(82420B88, voice_update_who_hears, {
    // {(byte) is on, .., +68 for each player who hears them, .., +840 who is silent}, bits
    constexpr uint32_t kHears = kVoiceNotes + 68;
    constexpr uint32_t kPlayers16 = 16, kUserSize = 36, kMultiplayer = 2;
    enum User : uint32_t { kIsThere = 1, kPlaysHere = 2, kTalks = 8 };
    uint32_t result = ctx.r3.u32;
    GuestFrame frame(ctx, base, 80);
    // Begin with: nobody hears anybody
    for (uint32_t i = 0; i < kPlayers16; ++i)
        Store32(kHears + i * 4, 0);
    const uint32_t game = TlsSlot(ctx, kGame);
    if (game == 0 || Load8(game + 63520) == 0 || Load8(game) != 0 || Load8(game + 1) == 0 || Load32(game + 16) != kMultiplayer)
        return result;
    const auto Has = [](uint32_t player, uint32_t what) {
        return Load8(vars::kVoices + 953) != 0 && (Load8(vars::kVoices + 192 + player * kUserSize) & what) != 0;
    };
    for (uint32_t i = 0; i < kPlayers16; ++i)
    {
        if (!Has(i, kPlaysHere) || !True(result = Call(ctx, base, network_player_is_flagged, i)) || !Has(i, kTalks))
            continue;
        // Somebody who was silenced isn't heard
        if (Load8(kVoiceNotes) != 0 && (Load32(kVoiceNotes + 840) >> i & 1) != 0)
            continue;
        Call(ctx, base, voice_update_talk_button, kVoiceNotes, i, Call(ctx, base, network_player_get_controller, i));
        result = Call(ctx, base, voice_is_recent, kVoiceNotes, i);
        if (!True(result))
            continue;
        const uint32_t hears = kHears + i * 4;
        // Who of the others hears this player? In some games the dead can be heard, or only those who are near
        for (uint32_t k = 0; k < kPlayers16; ++k)
        {
            if (!Has(k, kIsThere) || Has(k, kPlaysHere) || !True(result = Call(ctx, base, network_player_is_flagged, k)))
                continue;
            result = Call(ctx, base, voice_dead_can_hear, kVoiceNotes, i, k);
            Store32(hears, True(result) ? Load32(hears) | 1u << k : Load32(hears) & ~(1u << k));
        }
    }
    return result;
})
