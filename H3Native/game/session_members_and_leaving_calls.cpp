// Functions for the list of the consoles and players of a lobby or match: adding and removing them, looking for them, and leaving the
// session.
//
// They call other functions of the game or change its memory, in the same order as the original.
// H3Native/README.md explains how to read these functions; names are guesses.

#include "objects/call_helpers.h"
#include "cseries/bit_streams.h"
#include "replace.h"
#include "types/variables_network.h"

#include <algorithm>
#include <bit>
#include <cmath>
#include <cstdint>

H3_GAME_FUNCTION(82080608, system_milliseconds);
H3_GAME_FUNCTION(821E0460, player_look_is_valid);
H3_GAME_FUNCTION(82220330, bits_write_name);
H3_GAME_FUNCTION(82220A50, bits_read_name);
H3_GAME_FUNCTION(82221398, bitstream_write_bool);
H3_GAME_FUNCTION(82221480, bitstream_write_bits);
H3_GAME_FUNCTION(82221648, bitstream_read_bool);
H3_GAME_FUNCTION(82221768, bitstream_read_bits);
H3_GAME_FUNCTION(823A0ED8, address_get_machine_address);
H3_GAME_FUNCTION(823A0FD8, network_addresses_are_same_console);
H3_GAME_FUNCTION(823A1600, session_is_host);
H3_GAME_FUNCTION(823A1660, session_is_leaving);
H3_GAME_FUNCTION(823C93F8, broadcast_search_is_valid);
H3_GAME_FUNCTION(823C9730, session_members_clear);
H3_GAME_FUNCTION(823C99D8, session_remove_console);
H3_GAME_FUNCTION(823C9C08, session_find_peer_of);
H3_GAME_FUNCTION(823C9C78, session_find_console_by_address);
H3_GAME_FUNCTION(823C9E28, session_find_console_by_secure_address);
H3_GAME_FUNCTION(823C9F90, bit_vector16_first_set);
H3_GAME_FUNCTION(823C9FE0, bit_vector16_next_set);
H3_GAME_FUNCTION(823CA0E0, session_place_add_console);
H3_GAME_FUNCTION(823CA298, session_clear_console);
H3_GAME_FUNCTION(823CAA48, session_clear_player);
H3_GAME_FUNCTION(823CAAD8, session_set_player_facts);
H3_GAME_FUNCTION(823CBFD8, session_update_skill);
H3_GAME_FUNCTION(823CE618, session_leave);
H3_GAME_FUNCTION(823CE808, session_close);
H3_GAME_FUNCTION(823CF700, session_become_only_host);
H3_GAME_FUNCTION(823D03A8, session_drop_console);
H3_GAME_FUNCTION(823D0670, session_election_forget_console);
H3_GAME_FUNCTION(823D1660, session_parameters_get_player_limit);
H3_GAME_FUNCTION(823D1DE0, privacy_choice_set);
H3_GAME_FUNCTION(823D8C30, session_is_established_host);
H3_GAME_FUNCTION(823D8CA0, setting_may_be_asked_for);
H3_GAME_FUNCTION(823D9388, connection_note_results);
H3_GAME_FUNCTION(823D9518, connections_find_by_channel);
H3_GAME_FUNCTION(823D9568, connection_send);
H3_GAME_FUNCTION(823D9EA0, connection_get_or_open);
H3_GAME_FUNCTION(823DD230, address_is_same);
H3_GAME_FUNCTION(823ED500, shared_two_numbers_set_second);
H3_GAME_FUNCTION(823ED6C8, session_parameter_set_number);
H3_GAME_FUNCTION(823F78C0, shared_values_clear_all);
H3_GAME_FUNCTION(823F7A68, shared_values_forget_peer);
H3_GAME_FUNCTION(823F8A50, shared_values_are_there);
H3_GAME_FUNCTION(823FD888, system_session_dispose);
H3_GAME_FUNCTION(823FDA08, system_session_set_places);
H3_GAME_FUNCTION(823FDB60, system_session_remove_players);
H3_GAME_FUNCTION(823FE040, system_session_get_flags);
H3_GAME_FUNCTION(823FE418, system_session_get_id);
H3_GAME_FUNCTION(823FFD38, session_player_list_remove);
H3_GAME_FUNCTION(82411610, countdown_note);
H3_GAME_FUNCTION(82412D08, shared_screen_set_all);
H3_GAME_FUNCTION(82424790, session_begin_handoff);
H3_GAME_FUNCTION(82479CE8, session_tell_thrown_out);
H3_GAME_FUNCTION(8258E090, memory_copy);
H3_GAME_FUNCTION(8258E5C0, memory_fill);  // memset

namespace
{
    using namespace h3::native::objects::call_helpers;
    using namespace h3::native::cseries::bit_streams;
    using namespace h3::native::vars;
    namespace objects = h3::native::objects;
    namespace ppc = h3::native::cseries::ppc;
    using h3::native::Call;
    using h3::native::CallIndirect;
    using h3::native::GuestFrame;
    using objects::Load16;
    using objects::Load32;
    using objects::Load8;
    using objects::ShiftBit;

    // Places in the game's memory
    // What time is it, in milliseconds? The clock may be held at one time
    uint32_t Now(PPCContext& ctx, uint8_t* base)
    {
        return Load8(kClockIsHeld) != 0 ? Load32(kHeldTime) : Call(ctx, base, system_milliseconds);
    }

    // The state of a session (at kSessionState): 4 to 9, this console is in it
    constexpr uint32_t kSessionState = 424440, kIsJoining = 2;
    bool IsInSession(uint32_t session)
    {
        const uint32_t state = Load32(session + kSessionState);
        return state >= 4 && state < 10;
    }
    // While this console is joining, the address of the host is kept with the state
    constexpr uint32_t kHostToJoin = 0x67A28;
}

// Reads what a player has chosen in the lobby from a message: the name, the team, and the grades. Tests that all numbers are allowed.
//   In:  r3 stream: the message
//        r4 player: gets the facts about the player
//        r5 isShort: 1 if there is only what is needed for a report
//   Out: r3 = 1 if all was right
// (name unconfirmed)
H3_REPLACE_INT(823C8DA8, bitstream_read_player_choices, {
    const uint32_t stream = ctx.r3.u32, player = ctx.r4.u32, isShort = ctx.r5.u32;
    GuestFrame frame(ctx, base, 48);
    const auto ReadFlag = [&]() { return Call(ctx, base, bitstream_read_bool, stream); };
    const auto ReadBits = [&](uint32_t count) { return Call(ctx, base, bitstream_read_bits, stream, count); };
    const auto IsWithin = [&](uint32_t at, int32_t least, int32_t most) {
        const int32_t value = int32_t(Load32(player + at));
        return value >= least && value <= most;
    };
    Call(ctx, base, bits_read_name, stream, 0u, player, 16u);  // the name

    // The team, and the one that the player would like. -1: none
    Store32(player + 32, True(ReadFlag()) ? ReadBits(5) : kNone);
    Store32(player + 36, isShort == 0 && True(ReadFlag()) ? ReadBits(5) : kNone);

    // The rank: points (18 bits, may be below 0), the grade, and the step within the grade
    const uint32_t hasRank = ReadFlag();
    Store8(player + 40, hasRank);
    if (True(hasRank))
    {
        const uint32_t points = ReadBits(18);
        Store32(player + 44, (points & 0x20000) != 0 ? points | 0xFFFC0000 : points);
        Store32(player + 48, ReadBits(4));
        Store32(player + 52, ReadBits(2));
    }

    // The skill: the level that is shown, and two more numbers that a report doesn't need
    const uint32_t hasSkill = ReadFlag();
    Store8(player + 56, hasSkill);
    if (True(hasSkill))
    {
        Store32(player + 64, ReadBits(6));
        if (isShort == 0)
        {
            Store32(player + 60, ReadBits(6));
            Store32(player + 68, ReadBits(7));
        }
    }

    // Is every number possible?
    if (!IsWithin(32, -1, 15) || !IsWithin(36, -1, 15))
        return 0;
    if (Load8(player + 40) != 0 && (!IsWithin(48, 0, 13) || !IsWithin(52, 0, 3)))
        return 0;
    if (Load8(player + 56) == 0)
        return 1;
    return IsWithin(64, 1, 50) && (isShort != 0 || (IsWithin(60, 1, 50) && IsWithin(68, 0, 100)));
})

// Looks at all consoles of a session: which numbers for sending are the best that a host would have, and how many consoles are good
// enough to be the host.
//   In:  r3 members: the consoles
//        r5 rateAt: gets the first number of the best one, or 0
//        r6 bandwidthAt: gets its second number, or 0
//        r8 countAt: gets how many are good enough, or 0
//   Out: r3 = a leftover
// (name unconfirmed)
H3_REPLACE_INT(823C9048, session_measure_connections, {
    constexpr uint32_t kConsoleBytes = 280, kRate = 220, kBandwidth = 224, kNetworkKind = 232, kVersion = 248, kStrictNetwork = 3;
    const uint32_t members = ctx.r3.u32, rateAt = ctx.r5.u32, bandwidthAt = ctx.r6.u32, countAt = ctx.r8.u32;
    GuestFrame frame(ctx, base, 112);
    // Begin with this console's own numbers
    const uint32_t own = members + Load32(members + 16) * kConsoleBytes;
    uint32_t bestRate = Load32(own + kRate), bestBandwidth = Load32(own + kBandwidth), count = 0;
    uint32_t peer = Call(ctx, base, bit_vector16_first_set, members);
    for (; peer != kNone; peer = Call(ctx, base, bit_vector16_next_set, members, peer))
    {
        const uint32_t console = members + peer * kConsoleBytes;
        // A console that others can't always reach is no good host
        if (Load8(kHostMustBeOpen) != 0 && Load32(console + kNetworkKind) == kStrictNetwork)
            continue;
        const int32_t rate = int32_t(Load32(console + kRate)), bandwidth = int32_t(Load32(console + kBandwidth));
        if (rate < int32_t(Load32(kHostLeastRate)) || bandwidth < int32_t(Load32(kHostLeastBandwidth))
            || Load16(console + kVersion) != Load32(members + 36))
            continue;
        if (rate >= int32_t(Load32(kHostGoodRate)) && bandwidth >= int32_t(Load32(kHostGoodBandwidth)))
            ++count;
        // It must be clearly better than the best one so far
        if (bandwidth >= int32_t(Load32(kHostBandwidthStep) + bestBandwidth))
        {
            bestBandwidth = uint32_t(bandwidth);
            bestRate = uint32_t(rate);
        }
    }
    // Here the original looks in a table how many players that is enough for, but uses the answer for nothing
    if (rateAt != 0)
        Store32(rateAt, bestRate);
    if (bandwidthAt != 0)
        Store32(bandwidthAt, bestBandwidth);
    if (countAt != 0)
        Store32(countAt, count);
    return peer;
})

// Writes the look of a player into a message: colors, armor, the emblem, and the short name on the armor.
//   In:  r3 stream: the message
//        r4 the look
//        r5 isShort: 1 to leave the armor out
//   Out: r3 = the message
H3_REPLACE_INT(823C9170, bitstream_write_player_look, {
    const uint32_t stream = ctx.r3.u32, look = ctx.r4.u32, isShort = ctx.r5.u32;
    GuestFrame frame(ctx, base, 48);
    constexpr uint32_t kLettersOfName = 4, kPiecesOfArmor = 8;
    const auto Write = [&](uint32_t at, uint32_t bits) { Call(ctx, base, bitstream_write_bits, stream, uint32_t(Load8(look + at)), bits); };
    // Colors are sent with 1 added, so that -1 (no choice) becomes 0
    const auto WriteColor = [&](uint32_t at) { Call(ctx, base, bitstream_write_bits, stream, Signed8(Load8(look + at)) + 1, 6u); };
    Call(ctx, base, bitstream_write_bool, stream, uint32_t(Load8(look)) & 1);
    WriteColor(1);
    WriteColor(2);
    WriteColor(3);
    // +4 is which of the two kinds of bodies the player wants
    Call(ctx, base, bitstream_write_bits, stream, Signed8(Load8(look + 4)), 1u);
    // +14: two sets of armor (human and Elite), with four pieces each
    if (isShort == 0)
    {
        for (uint32_t piece = 0; piece < kPiecesOfArmor; ++piece)
            Write(14 + piece, 5);
    }
    Call(ctx, base, bits_write_name, stream, 0u, look + 22, kLettersOfName);
    // The emblem: two pictures, marks, and three colors
    Write(6, 7);
    Write(7, 7);
    Write(8, 3);
    for (uint32_t at = 9; at <= 11; ++at)
        Call(ctx, base, bitstream_write_bits, stream, Signed8(Load8(look + at)), 6u);
    return stream;
})

// Reads the look of a player from a message: colors, armor, the emblem, and the short name on the armor.
//   In:  r3 stream: the message
//        r4 look: gets the look (30 bytes)
//        r5 isShort: 1 if the armor was left out
//   Out: r3 = 1 if all numbers are allowed
// (name unconfirmed)
H3_REPLACE_INT(823C9288, bitstream_read_player_look, {
    const uint32_t stream = ctx.r3.u32, look = ctx.r4.u32, isShort = ctx.r5.u32;
    GuestFrame frame(ctx, base, 48);
    const auto Read = [&](uint32_t bits) { return Call(ctx, base, bitstream_read_bits, stream, bits); };
    Call(ctx, base, memory_fill, look, 0u, 30u);
    // {bit 0: an elite, +1 three colors of the armor, .., +6 the mark on the armor (3 bytes), +9 its three colors, .., +14 the parts of the
    // armor, +22 the letters of the unit}
    const uint32_t isElite = Call(ctx, base, bitstream_read_bool, stream);
    Store8(look, (Load8(look) & ~1u) | (True(isElite) ? 1 : 0));
    for (uint32_t i = 0; i < 3; ++i)
        Store8(look + 1 + i, Read(6) - 1);
    Store8(look + 4, Read(1));
    if (isShort == 0)
        for (uint32_t i = 0; i < 8; ++i)
            Store8(look + 14 + i, Read(5));
    Call(ctx, base, bits_read_name, stream, 0u, look + 22, 4u);
    Store8(look + 6, Read(7));
    Store8(look + 7, Read(7));
    Store8(look + 8, Read(3));
    for (uint32_t i = 0; i < 3; ++i)
        Store8(look + 9 + i, Read(6));
    // Does all of it make sense?
    return Call(ctx, base, player_look_is_valid, look);
})

// Reads the head of the description of a match from a message, and tests it.
//   In:  r3 stream: the message
//        r4 head: gets five numbers
//   Out: r3 = 1 if all was right
// (name unconfirmed)
H3_REPLACE_INT(823C94D8, bitstream_read_match_kind, {
    const uint32_t stream = ctx.r3.u32, head = ctx.r4.u32;
    GuestFrame frame(ctx, base, 32);
    const uint32_t version = Call(ctx, base, bitstream_read_bits, stream, 8u);
    Store16(head, version);
    const uint32_t kindOfNetwork = Call(ctx, base, bitstream_read_bits, stream, 2u);
    Store16(head + 2, kindOfNetwork);
    const uint32_t kindOfGame = Call(ctx, base, bitstream_read_bits, stream, 3u);
    Store32(head + 4, kindOfGame);
    // The last two were sent with 1 added, so that -1 becomes 0
    const uint32_t firstPlusOne = Call(ctx, base, bitstream_read_bits, stream, 16u);
    Store32(head + 8, firstPlusOne - 1);
    const uint32_t secondPlusOne = Call(ctx, base, bitstream_read_bits, stream, 16u);
    Store32(head + 12, secondPlusOne - 1);
    // Were there as many bits as were read? (+24 how many were read, +8 how many bytes there are)
    if (IsBroken(stream))
        return 0;
    const uint32_t isGood = Call(ctx, base, broadcast_search_is_valid, head);
    if (True(isGood))
        return 1;
    return 0;
})

// Takes the list of consoles and players over from another session. All consoles get a new time, and connections to them are looked for.
//   In:  r3 members: gets the list
//        r4 source: the list of the other session
//        r5 session: the session to which the new list belongs
//   Out: r3 = 1 if there is a connection to each console
// (name unconfirmed)
H3_REPLACE_INT(823C95C8, session_members_take_from_other, {
    constexpr uint32_t kMemberSize = 280, kListSize = 0x4EE8;
    const uint32_t members = ctx.r3.u32, source = ctx.r4.u32, session = ctx.r5.u32;
    GuestFrame frame(ctx, base, 80);
    const uint32_t now = Load8(kClockIsHeld) != 0 ? Load32(kHeldTime) : Call(ctx, base, system_milliseconds);
    const uint32_t connections = Load32(session + 8);
    Call(ctx, base, memory_copy, members, source, kListSize);
    // What belongs to this session only: whose list it is, its first version, and what the other consoles have got of it so far (nothing)
    Store32(members, session);
    Store32(members + 8, 1);
    Call(ctx, base, memory_fill, members + 9528, 0u, 9520u);
    bool isGood = true;
    for (uint32_t peer = Call(ctx, base, bit_vector16_first_set, members); peer != kNone; peer = Call(ctx, base, bit_vector16_next_set,
        members, peer))
    {
        // A console {.., +40 its address, .., +84 when it was heard last}, and its connection {is it good (byte), +4 which one, +8 the one to ask}
        const uint32_t console = members + peer * kMemberSize, link = members + 19068 + peer * 12;
        Store32(console + 84, now);
        Store8(link, 0);
        Store32(link + 8, kNone);
        // Where there was a connection, there must be one for this session, too
        if (Load32(link + 4) != kNone && Call(ctx, base, connection_get_or_open, connections, Load32(session + 16), console + 40) == kNone)
            isGood = false;
    }
    return isGood;
})

// Sets how many places a session has, open ones and private ones, and tells it to the console's own code.
//   In:  r3 members: the list of the session
//        r4 openPlaces: how many open places
//        r5 privatePlaces: how many private places
//        r6 bits: one more setting
//   Out: r3 = a leftover
// (name unconfirmed)
H3_REPLACE_INT(823C96C8, session_set_places, {
    const uint32_t members = ctx.r3.u32, openPlaces = ctx.r4.u32, privatePlaces = ctx.r5.u32, bits = ctx.r6.u32;
    GuestFrame frame(ctx, base, 16);
    // The list notes the numbers. The system keeps its own list for the session (+426736 is its number), which has to know them, too
    const uint32_t session = Load32(members);
    Store32(members + 20, openPlaces);
    Store32(members + 24, privatePlaces);
    Store8(members + 28, bits);
    uint32_t left = members;
    if (session != 0)
    {
        const uint32_t systemSession = Load32(session + 426736);
        Call(ctx, base, system_session_set_places, systemSession, openPlaces, privatePlaces, bits, uint32_t(Load8(members + 29)));
        left = systemSession;
    }
    const uint32_t changes = Load32(members + 19064);
    // The list is a new version now, and the other consoles have to be told
    Store32(members + 8, Load32(members + 8) + 1);
    Store32(members + 19064, changes + 1);
    return left;
})

// Takes all players and consoles out of a session.
//   In:  r3 members: the list
H3_REPLACE_INT(823C9730, session_members_clear, {
    const uint32_t members = ctx.r3.u32;
    GuestFrame frame(ctx, base, 32);
    constexpr uint32_t kPlaces = 16, kConsolesInUse = 36, kPlayersInUse = 4524, kConsoleUsers = 300, kConsoleBytes = 280, kLastTold = 9520,
        kLinks = 19072;
    for (uint32_t player = 0; player < kPlaces; ++player)
    {
        if ((Load32(members + kPlayersInUse) & ShiftBit(player)) != 0)
            Call(ctx, base, session_clear_player, members, player);
    }
    for (uint32_t console = 0; console < kPlaces; ++console)
    {
        if ((Load32(members + kConsolesInUse) & ShiftBit(console)) != 0)
            Call(ctx, base, session_clear_console, members, console);
    }
    // Everything goes, except for which session it is and the count of changes. -1 means "not known"
    const uint32_t session = Load32(members), changes = Load32(members + 19064);
    Call(ctx, base, memory_fill, members, 0u, 0x4EE8u);
    Store32(members, session);
    Store32(members + 19064, changes);
    Store32(members + 8, kNone);
    Store32(members + 16, kNone);
    Store32(members + 9528, kNone);
    Store32(members + 19056, kNone);
    Store32(members + 19060, kNone);
    for (uint32_t i = 0; i < kPlaces; ++i)
    {
        // The four users of each console, in the list itself and in the copy of what was told last
        const uint32_t users = members + kConsoleUsers + i * kConsoleBytes;
        FillWords(users, kNone, 4);
        FillWords(users + kLastTold, kNone, 4);
        // Its connection
        FillWords(members + kLinks + i * 12, kNone, 2);
    }
    return members;
})

// Forgets the second half of the list: what the leader has told last about the members. All must be told again.
//   In:  r3 members: the list
//   Out: r3 = where the second half is
H3_REPLACE_INT(823C9868, session_members_clear_reported, {
    const uint32_t members = ctx.r3.u32;
    // The copy has the same form as the list itself {.., +36 one bit for each place that is in use by a console, .., the consoles, 280 bytes each,
    // ..}
    constexpr uint32_t kSize = 9528, kConsoles = 16, kFirst = 292, kConsoleSize = 280;
    constexpr uint32_t kLinks = 9540, kLinkSize = 12;  // behind the copy: what was told about each console {(byte) something, .., +8 what}
    GuestFrame frame(ctx, base, 16);
    const uint32_t reported = members + kSize;
    Call(ctx, base, memory_fill, reported, 0u, 9520u);
    Store32(reported, kNone);
    Store32(reported + kSize, kNone);
    for (uint32_t i = 0; i < kConsoles; ++i)
        FillWords(reported + kFirst + i * kConsoleSize, kNone, 4);
    for (uint32_t i = 0; i < kConsoles; ++i)
        if ((Load32(members + 36) & ShiftBit(i)) != 0)
        {
            Store32(reported + kLinks + i * kLinkSize + 8, kNone);
            Store8(reported + kLinks + i * kLinkSize, 0);
        }
    return reported;
})

// Puts a console into the list of a session.
//   In:  r3 members: the list
//        r4 peer: its place in the list
//        r5 consoleState: how far the console is
//        r6 gameVersion: which version of the game it has
//        r7 address: 36 bytes
//        r8 machine: which console it is, 8 bytes
//        r9 nonce: the random number of its wish to join, 8 bytes
//   Out: r3 = 1 if it was done
H3_REPLACE_INT(823C9928, session_add_console, {
    const h3::native::Whole nonce{ctx.r9.u64};
    const h3::native::Whole machine{ctx.r8.u64};
    const uint32_t members = ctx.r3.u32, peer = ctx.r4.u32, consoleState = ctx.r5.u32, gameVersion = ctx.r6.u32, address = ctx.r7.u32;
    GuestFrame frame(ctx, base, 64);
    const uint32_t time = Now(ctx, base);
    const uint32_t wasAdded = Call(ctx, base, session_place_add_console, members, peer, consoleState, gameVersion, address, machine,
        nonce, time);
    // The new console knows none of the shared settings, so they are all sent to it
    if (!True(wasAdded))
        return wasAdded;
    Call(ctx, base, shared_values_forget_peer, Load32(members) + 0x4F08, peer);
    const uint32_t changes = Load32(members + 19064);
    // The list is a new version now, and the other consoles have to be told
    Store32(members + 8, Load32(members + 8) + 1);
    Store32(members + 19064, changes + 1);
    return wasAdded;
})

// Takes a console and its players out of a session. If it was the host's console, the one with the latest time becomes the next.
//   In:  r3 members: the list
//        r4 peer: its place in the list
//   Out: r3 = a leftover
H3_REPLACE_INT(823C99D8, session_remove_console, {
    // The list: {+0 the session, .., +8 changes, +12 the host's place, .., the consoles from +48 on, .., the players from +4576 on, ..,
    // +19064 all changes}
    constexpr uint32_t kConsoleBytes = 280, kMemberBytes = 312, kSystemSessionBytes = 1592, kPlayersPerConsole = 4;
    const uint32_t members = ctx.r3.u32, peer = ctx.r4.u32, session = Load32(members);
    const uint32_t players = members + peer * kConsoleBytes + 300;  // the places of its players, or -1
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 96);

    // The console's own code has to forget the players, too. It knows them by numbers of 8 bytes
    const uint32_t names = frame.Address(0);
    uint32_t count = 0;
    for (uint32_t i = 0; i < kPlayersPerConsole; ++i)
        if (const uint32_t player = Load32(players + i * 4); player != kNone)
            Store64(names + count++ * 8, Load64(members + player * kMemberBytes + 4624));
    const uint32_t system = Load32(session + 426736) * kSystemSessionBytes;
    Call(ctx, base, session_player_list_remove, kSystemSessionPlayersWanted + system, 0u, names, count);
    Store16(kSystemSessionToDo + system, Load16(kSystemSessionToDo + system) | 64 | 128);
    Store32(kSystemSessionFlags + system, Load32(kSystemSessionFlags + system) & ~4u);
    Store32(kSystemSessionTriedAt + system, 0);

    // Now the list itself: first the players, then the console, then what it had been asked
    for (uint32_t i = 0; i < kPlayersPerConsole; ++i)
        if (const uint32_t player = Load32(players + i * 4); player != kNone)
            Call(ctx, base, session_clear_player, members, player);
    Call(ctx, base, session_clear_console, members, peer);
    Call(ctx, base, shared_values_forget_peer, session + 0x4F08, peer);
    if (const uint32_t state = Load32(session + 424440); state >= 4 && state < 10)  // is the session running?
        Call(ctx, base, countdown_note, session + 0x65784, 0u, 0u, 0u, 0u);

    // Was it the host's console? Then another one takes its place: the one whose time (+84) is the latest
    if (Load32(members + 12) == peer)
    {
        uint32_t best = kNone;
        int32_t bestAge = -1;
        for (uint32_t other = Call(ctx, base, bit_vector16_first_set, members); other != kNone; other = Call(ctx, base,
            bit_vector16_next_set, members, other))
        {
            const uint32_t since = Load32(members + other * kConsoleBytes + 84);
            const uint32_t now = Load8(kClockIsHeld) != 0 ? Load32(kHeldTime) : Call(ctx, base, system_milliseconds);
            const int32_t age = int32_t(now - since);
            if (best == kNone || age < bestAge)
            {
                best = other;
                bestAge = age;
            }
        }
        if (best != kNone)
            Store32(members + 12, best);
    }

    // Everybody who keeps a copy of the list sees by these numbers that it has changed
    const uint32_t changes = Load32(members + 19064);
    Store32(members + 8, Load32(members + 8) + 1);
    Store32(members + 19064, changes + 1);
    return ctx.r3.u32;
})

// Looks for the console that has an address of the network.
//   In:  r3 members: the list of the session
//        r4 the address
//   Out: r3 = its place in the list, or kNone
H3_REPLACE_INT(823C9C78, session_find_console_by_address, {
    constexpr uint32_t kSystemSessionSize = 1592;
    const uint32_t members = ctx.r3.u32, address = ctx.r4.u32, session = Load32(members);
    GuestFrame frame(ctx, base, 80);
    const uint32_t consoleKey = frame.Address(16);
    // Without a running session nobody can be found
    if (Load32(session + 424440) == 0)
        return kNone;
    // The console's own system knows the session under a number of its own; it must have a key for it
    const uint32_t systemSession = Load32(session + 426736), offset = systemSession * kSystemSessionSize;
    if (systemSession == kNone || (Load32(kSystemSessionFlags + offset) >> 4 & 1) == 0)
        return kNone;
    // The address and that key together say which console it is
    if (!True(Call(ctx, base, address_get_machine_address, address, Load32(kSystemSessionUser + offset), consoleKey)))
        return kNone;
    return Call(ctx, base, session_find_console_by_secure_address, members, consoleKey);
})

// Looks for the console with a hardware number of six bytes.
//   In:  r3 members: the list of the session
//        r4 machine: the number
//   Out: r3 = its place in the list, or kNone
H3_REPLACE_INT(823C9D48, session_find_console_by_machine, {
    constexpr uint32_t kPeerSize = 280, kMachine = 50, kMachineSize = 6;  // of a console in the list; where its number is
    const uint32_t members = ctx.r3.u32, machine = ctx.r4.u32;
    GuestFrame frame(ctx, base, 32);
    // Not without a session
    if (Load32(Load32(members) + 424440) == 0 || Load32(members + 8) == kNone)
        return kNone;
    uint32_t peer = Call(ctx, base, bit_vector16_first_set, members);
    while (peer != kNone && CompareBytes(members + kMachine + peer * kPeerSize, machine, kMachineSize) != 0)
        peer = Call(ctx, base, bit_vector16_next_set, members, peer);
    return peer;
})

// Looks for the console that has a secured address (36 bytes).
//   In:  r3 members: the list of the session
//        r4 the address
//   Out: r3 = its place in the list, or kNone
H3_REPLACE_INT(823C9E28, session_find_console_by_secure_address, {
    const uint32_t members = ctx.r3.u32, address = ctx.r4.u32;
    GuestFrame frame(ctx, base, 48);
    // +424440 is the state of the session, 0 = there is none; without a version (+8) the list isn't known yet
    if (Load32(Load32(members) + 424440) == 0 || Load32(members + 8) == kNone)
        return kNone;
    const uint32_t first = Call(ctx, base, bit_vector16_first_set, members);
    if (first == kNone)
        return kNone;
    // 280 bytes for each console, from +40 on; they begin with its address
    for (uint32_t peer = first; peer != kNone; peer = Call(ctx, base, bit_vector16_next_set, members, peer))
    {
        const uint32_t isSame = Call(ctx, base, network_addresses_are_same_console, address, peer * 280 + members + 40);
        if (True(isSame))
            return peer;
    }
    return kNone;
})

// Says whether an address belongs to the host of a session, or to the host that this console wants to join.
//   In:  r3 members: the list of the session
//        r4 the address
//   Out: r3 = 1 or 0
// (name unconfirmed)
H3_REPLACE_INT(823C9EC8, session_address_is_host, {
    const uint32_t members = ctx.r3.u32, address = ctx.r4.u32;
    GuestFrame frame(ctx, base, 48);
    const uint32_t session = Load32(members);
    const bool isJoining = Load32(session + kSessionState) == kIsJoining;
    if (isJoining && True(Call(ctx, base, address_is_same, address, session + kHostToJoin)))
        return 1;
    if (!isJoining && !IsInSession(session))
        return 0;
    // {.., +16 the host's place, .., +19060 the place of this console, ..}
    const uint32_t place = Call(ctx, base, session_find_console_by_address, members, address);
    return place != kNone && place != Load32(members + 19060) && place == Load32(members + 16) ? 1 : 0;
})

// Gives the lowest version that is good for all consoles of a session, or kNone if they don't fit together.
//   In:  r3 members: the list of the session
//   Out: r3 = the version, or kNone
// (name unconfirmed)
H3_REPLACE_INT(823CA038, session_get_common_version, {
    const uint32_t members = ctx.r3.u32;
    GuestFrame frame(ctx, base, 32);
    const uint32_t first = Call(ctx, base, bit_vector16_first_set, members);
    uint32_t lowest = kNone;
    if (first != kNone)
    {
        uint32_t peer = first;
        uint32_t highestNeeded = kNone;
        do
        {
            const uint32_t consoleOffset = peer * 280;
            const uint32_t console = consoleOffset + members;
            // Each console says which version it has at most (+268) and which it needs at least (+272)
            if (lowest == kNone || int32_t(Load32(console + 268)) < int32_t(lowest))
                lowest = Load32(console + 268);
            if (highestNeeded == kNone || int32_t(Load32(console + 272)) > int32_t(highestNeeded))
                highestNeeded = Load32(console + 272);
            peer = Call(ctx, base, bit_vector16_next_set, members, peer);
        } while (peer != kNone);
        // One console needs a newer version than another one has
        if (int32_t(highestNeeded) > int32_t(lowest))
            return kNone;
    }
    return lowest;
})

// Clears the place of a console in the list of a session.
//   In:  r3 members: the list of the session
//        r4 peer: its place
//   Out: r3 = where its facts were
H3_REPLACE_INT(823CA298, session_clear_console, {
    const uint32_t members = ctx.r3.u32, peer = ctx.r4.u32;
    GuestFrame frame(ctx, base, 48);
    const uint32_t session = Load32(members);
    const uint32_t connections = session != 0 ? Load32(session + 8) : 0;
    const uint32_t linkIndex = peer + 1589;
    const uint32_t linkOffset = linkIndex * 12;
    // 12 bytes for the way to each console: {what was told, +4 the number of the connection, +8}
    const uint32_t link = linkOffset + members;
    const uint32_t connection = Load32(link + 4);
    // The connection has one bit for each session that uses it (+2737)
    if (connection != kNone)
    {
        const uint32_t connectionOffset = connection * 4328;
        const uint32_t connectionAt = connectionOffset + connections;
        Store8(connectionAt + 2737, uint32_t(Load8(connectionAt + 2737)) & ~ShiftBit(Load32(session + 16)));
    }
    // No connection, and nothing was told
    Store32(link, 0);
    Store32(link + 4, 0);
    Store32(link + 8, 0);
    Store32(link + 8, kNone);
    Store32(link + 4, kNone);
    const uint32_t consoleOffset = peer * 280;
    const uint32_t console = consoleOffset + members;
    const uint32_t facts = console + 40;
    // 280 bytes for each console. The four numbers are the places of its players: none
    Call(ctx, base, memory_fill, facts, 0u, 280u);
    Store32(console + 300, kNone);
    Store32(console + 304, kNone);
    Store32(console + 308, kNone);
    Store32(console + 312, kNone);
    const uint32_t word = uint32_t(int32_t(peer) >> 5);
    const uint32_t wordOffset = word << 2;
    const uint32_t peerBits = members + 36;
    // This place is free again, and there is one console less
    Store32(wordOffset + peerBits, Load32(wordOffset + peerBits) & ~ShiftBit(peer & 0x1F));
    Store32(members + 32, Load32(members + 32) - 1);
    return facts;
})

// Says whether each console of a session is connected with all others.
//   In:  r3 members: the list of the session
//   Out: r3 = 1 or 0
H3_REPLACE_INT(823CA410, session_all_are_connected, {
    const uint32_t members = ctx.r3.u32;
    GuestFrame frame(ctx, base, 16);
    const uint32_t allPeers = Load32(members + 36);
    const uint32_t first = Call(ctx, base, bit_vector16_first_set, members);
    if (first == kNone)
        return 1;
    for (uint32_t peer = first; peer != kNone; peer = Call(ctx, base, bit_vector16_next_set, members, peer))
    {
        const uint32_t consoleOffset = peer * 280;
        const uint32_t console = consoleOffset + members;
        // +250 has one bit for each console that this one is connected with; none may be missing
        if ((allPeers & ~uint32_t(Load16(console + 250))) != 0)
            return 0;
        // Without this it hasn't told yet with whom it is connected
        if (Load32(console + 224) == 0)
            return 0;
    }
    return 1;
})

// Takes a player out of a session, also for the console's own code.
//   In:  r3 members: the list of the session
//        r4 player: the player's place
//   Out: r3 = a leftover
H3_REPLACE_INT(823CA8A0, session_remove_player_at, {
    const uint32_t members = ctx.r3.u32, player = ctx.r4.u32;
    constexpr uint32_t kPlayerBytes = 312, kConsoleBytes = 280, kCountdown = 0x65784;
    constexpr int32_t kIsJoiningNow = 5;  // a state of a console in the list; those above are in the session
    GuestFrame frame(ctx, base, 32);
    // The system knows the player only if the player's console has come so far. {.., +76 the state of the first console, .., +4540 the console
    // of the first player, .., +4624 the player's number}
    const uint32_t entry = members + player * kPlayerBytes, console = members + Load32(entry + 4540) * kConsoleBytes;
    if (int32_t(Load32(console + 76)) >= kIsJoiningNow)
        Call(ctx, base, system_session_remove_players, Load32(Load32(members) + 426736), entry + 4624, 1u);
    uint32_t last = Call(ctx, base, session_clear_player, members, player);
    // When the players change, the countdown of the lobby stops
    if (const uint32_t session = Load32(members); IsInSession(session))
        last = Call(ctx, base, countdown_note, session + kCountdown, 0u, 0u, 0u, 0u);
    // The list is a new version now, and the other consoles have to be told
    Store32(members + 8, Load32(members + 8) + 1);
    Store32(members + 19064, Load32(members + 19064) + 1);
    return last;
})

// Puts a player into a free place of the list of a session.
//   In:  r3 members: the list of the session
//        r4 player: the place
//        r5 name: the number of the player's account (8 bytes)
//        r6 console: the player's console
//        r7 user: which user of that console
//        r8 number: one more number
//        r9 isOnOpenPlace: 1 for a place that is open to all, 0 for one that is kept for friends
//   Out: r3 = where the player's facts are
// (name unconfirmed)
H3_REPLACE_INT(823CA988, session_fill_player_place, {
    constexpr uint32_t kCount = 4520, kPlaces = 4524, kPlayers = 4528, kPlayerSize = 312, kConsoles = 40, kConsoleSize = 280;
    const uint32_t members = ctx.r3.u32, player = ctx.r4.u32, name = ctx.r5.u32, console = ctx.r6.u32, user = ctx.r7.u32;
    const uint32_t number = ctx.r8.u32, isOnOpenPlace = ctx.r9.u32;
    // The place is used now: one bit for each, and how many there are
    const uint32_t word = members + kPlaces + uint32_t(int32_t(player) >> 5) * 4;
    Store32(word, Load32(word) | ShiftBit(player & 31));
    Store32(members + kCount, Load32(members + kCount) + 1);
    // The player {.., +4 account, +12 console, +16 which user there, +20 number, +24 (byte) 1 for an open place, +28 -1: nothing chosen yet, ..}
    const uint32_t entry = members + kPlayers + player * kPlayerSize;
    for (uint32_t i = 0; i < 8; ++i)
        Store8(entry + 4 + i, Load8(name + i));
    Store32(entry + 12, console);
    Store32(entry + 16, user);
    Store32(entry + 20, number);
    Store8(entry + 24, isOnOpenPlace);
    Store32(entry + 28, kNone);
    // The console knows its players, too {.., +256 how many, +260 the player of each user}
    if (console != kNone && user != kNone)
    {
        const uint32_t consoleAt = members + kConsoles + console * kConsoleSize;
        Store32(consoleAt + 260 + user * 4, player);
        Store32(consoleAt + 256, Load32(consoleAt + 256) + 1);
    }
    Store32(entry + 264, kNone);
    Store32(entry + 268, kNone);
    return entry;
})

// Clears the place of a player in the list of a session.
//   In:  r3 members: the list of the session
//        r4 player: the place
//   Out: r3 = where the player's facts were
H3_REPLACE_INT(823CAA48, session_clear_player, {
    const uint32_t members = ctx.r3.u32, player = ctx.r4.u32;
    const uint32_t playerOffset = player * 312;
    const uint32_t entry = playerOffset + members;
    const uint32_t peer = Load32(entry + 4540);
    // The player's console has a list with the place of each of its four users, and how many they are
    if (peer != kNone)
    {
        const uint32_t user = Load32(entry + 4544);
        if (user != kNone)
        {
            const uint32_t consoleOffset = peer * 280;
            const uint32_t console = consoleOffset + members;
            Store32(((user + 65) << 2) + console + 40, kNone);
            Store32(console + 296, Load32(console + 296) - 1);
        }
    }
    const uint32_t word = uint32_t(int32_t(player) >> 5);
    const uint32_t wordOffset = word << 2;
    const uint32_t playerBits = members + 4524;
    // This place is free again, and there is one player less
    Store32(wordOffset + playerBits, Load32(wordOffset + playerBits) & ~ShiftBit(player & 0x1F));
    Store32(members + 4520, Load32(members + 4520) - 1);
    const uint32_t facts = entry + 4528;
    // 312 bytes for each player
    Call(ctx, base, memory_fill, facts, 0u, 312u);
    return facts;
})

// Sets the facts about a player in a session. If something is new, the others are told.
//   In:  r3 members: the list of the session
//        r4 player: the player's place
//        r5 the controller
//        r6 number: one more number
//        r7 facts: the facts (200 bytes)
//        r8 voice: the settings for the voice
//   Out: r3 = a leftover
// (name unconfirmed)
H3_REPLACE_INT(823CAAD8, session_set_player_facts, {
    const uint32_t members = ctx.r3.u32, player = ctx.r4.u32, controller = ctx.r5.u32, number = ctx.r6.u32, facts = ctx.r7.u32, voice = ctx.r8.u32;
    GuestFrame frame(ctx, base, 48);
    constexpr uint32_t kPlayerBytes = 312, kFactsBytes = 200;
    const uint32_t entry = members + player * kPlayerBytes, knownFacts = entry + 4560;
    bool isNew = false;
    const auto Note = [&](uint32_t at, uint32_t value)
    {
        if (Load32(at) == value)
            return;
        Store32(at, value);
        isNew = true;
    };
    // Another controller or number: a new player
    Note(entry + 4528, controller);
    Note(entry + 4556, number);
    uint32_t last = knownFacts;
    if (CompareBytes(knownFacts, facts, kFactsBytes) != 0)
    {
        last = Call(ctx, base, memory_copy, knownFacts, facts, kFactsBytes);
        // The leader works out the skill of all. +16 is the leader's place, +19060 this console's own
        const uint32_t leader = Load32(members + 16);
        if (Load32(members + 8) != kNone && leader != kNone && leader == Load32(members + 19060))
            last = Call(ctx, base, session_update_skill, members, player);
        isNew = true;
    }
    Note(entry + 4832, voice);
    // The list is a new version now, and the other consoles have to be told
    if (isNew)
    {
        Store32(members + 8, Load32(members + 8) + 1);
        Store32(members + 19064, Load32(members + 19064) + 1);
    }
    return last;
})

// Says whether a bit is set for all consoles of a session.
//   In:  r3 members: the list of the session
//        r4 which: 0 all consoles, 1 only the host, 2 all but the host
//        r5 flag: the number of the bit
//   Out: r3 = 1 or 0
H3_REPLACE_INT(823CBC88, session_all_consoles_have_flag, {
    const uint32_t members = ctx.r3.u32, which = ctx.r4.u32, flag = ctx.r5.u32;
    enum Which : uint32_t { kEverybody = 0, kOnlyHost = 1 };
    constexpr uint32_t kConsoles = 16, kConsoleBytes = 280;
    const auto IsAsked = [&](uint32_t place) {
        // {.., +16 the host's place, .., +36 one bit for each place that is in use, +40 the consoles}
        if ((Load32(members + 36) & ShiftBit(place)) == 0)
            return false;
        return which == kEverybody || (place == Load32(members + 16)) == (which == kOnlyHost);
    };
    // One console without it is enough for a no
    for (uint32_t place = 0; place < kConsoles; ++place)
        if (IsAsked(place) && (ShiftBit(flag) & Load32(members + 40 + place * kConsoleBytes + 236)) == 0)
            return 0;
    return 1;
})

// Says whether a bit is set for at least one console of a session.
//   In:  r3 members: the list of the session
//        r4 flag: the number of the bit
//   Out: r3 = 1 or 0
H3_REPLACE_INT(823CBD38, session_any_console_has_flag, {
    const uint32_t members = ctx.r3.u32, flag = ctx.r4.u32;
    for (uint32_t peer = 0; peer < 16; ++peer)
    {
        const uint32_t bitsAt = members + 276 + peer * 280;
        // +36 of the list has one bit for each place that is in use, +236 of a console are its own bits
        if ((ShiftBit(peer & 0x1F) & (Load32(((uint32_t(int32_t(peer) >> 5) + 9) << 2) + members))) != 0
            && (ShiftBit(flag) & Load32(bitsAt)) != 0)
        {
            // One console is enough
            return 1;
        }
    }
    return 0;
})

// Takes news about a console into its facts: its names, its connection, its version, and more. For each part there is a bit that says
// whether it is in the news.
//   In:  r3 facts: the facts about the console
//        r4 change: the news
H3_REPLACE_INT(823CBDA0, session_console_apply_change, {
    const uint32_t facts = ctx.r3.u32, change = ctx.r4.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    const auto IsInNews = [&](uint32_t at) { return Load8(change + at) != 0; };
    const auto Take = [&](uint32_t to, uint32_t from) { Store32(facts + to, Load32(change + from)); };
    // Takes a text of at most this many letters (2 bytes each, with the 0 at the end), and clears the rest of its place
    const auto TakeText = [&](uint32_t to, uint32_t from, uint32_t letters) {
        for (uint32_t i = 0; i < letters; i += 4)
            Store64(facts + to + i * 2, 0);
        for (uint32_t i = 0; i < letters; ++i)
        {
            const uint32_t letter = Load16(change + from + i * 2);
            Store16(facts + to + i * 2, letter);
            if (letter == 0)
                break;
        }
        Store16(facts + to + (letters - 1) * 2, 0);
    };

    // The two names of the console: a short and a long one
    if (IsInNews(0))
    {
        TakeText(0, 2, 16);
        TakeText(32, 34, 32);
    }

    // These are always there
    Store8(facts + 128, Load8(change + 98));
    Store32(facts + 120, Load16(change + 100));
    Take(124, 104);

    // Each of the other parts has a byte in front that says whether it is in the news
    if (IsInNews(108))
        Take(100, 112);
    if (IsInNews(116))
    {
        Take(104, 120);
        Take(108, 124);
    }
    if (IsInNews(144))
        Take(96, 148);
    if (IsInNews(128))
        Store64(facts + 112, Load64(change + 136));
    if (IsInNews(152))
    {
        // How good its connection is. The last number comes from the middle of the news
        Take(132, 156);
        Take(136, 160);
        Store8(facts + 140, Load8(change + 164));
        for (uint32_t i = 0; i < 16; i += 4)
            Take(144 + i, 168 + i);
        for (uint32_t i = 0; i < 16; i += 4)
            Take(160 + i, 188 + i);
        Take(176, 184);
    }
    if (IsInNews(204))
    {
        Take(180, 208);
        Take(184, 212);
    }
    if (IsInNews(216))
        Take(188, 220);
    return ctx.r3.u32;
})

// Says whether a session runs so far that the game may ask it things.
//   In:  r3 the session
//   Out: r3 = 1 or 0
// (name unconfirmed)
H3_REPLACE_INT(823CD790, session_is_usable, {
    const uint32_t session = ctx.r3.u32;
    GuestFrame frame(ctx, base, 32);
    Call(ctx, base, system_session_get_flags, frame.Address(0), Load32(session + 426736));
    // Bit 1: the system has made its own session for it already
    if (((uint32_t(Load16(frame.Address(0))) >> 1) & 1) == 0)
        return 0;
    const uint32_t state = Load32(session + 424440);
    if (!(state < 4 || state >= 10))
        return 1;
    // 2: still joining. That is enough if the list has a version, the settings are there, and this console has come far enough
    if (state != 2 || Load32(session + 40) == kNone)
        return 0;
    const uint32_t hasValues = Call(ctx, base, shared_values_are_there, session + 0x4F08);
    if (True(hasValues) && int32_t(Load32(Load32(session + 19092) * 280 + session + 32 + 76)) >= 4)
        return 1;
    return 0;
})

// The new leader of a session sets all shared settings to their first values: 16 consoles, who may join, and the rest.
//   In:  r3 the session
//   Out: r3 = what the called function leaves
H3_REPLACE_INT(823CD870, session_values_begin, {
    const uint32_t session = ctx.r3.u32;
    GuestFrame frame(ctx, base, 48);
    // The choice who may join begins with 0, or with 1 for one kind of session (+20 which of the console's three, +24 its kind)
    const uint32_t kind = Load32(session + 20);
    Store32(frame.Address(0), 0);
    Store32(frame.Address(4), 0);
    Store32(frame.Address(8), 0);
    Store32(frame.Address(12), 0);
    if (kind == 1 && Load32(session + 24) == 2)
        Store32(frame.Address(0), 1);
    // Forget all shared settings, then set the first ones. The marks (|= 1) say that a setting has a value
    const uint32_t values = session + 0x4F08;
    Call(ctx, base, shared_values_clear_all, values);
    Store32(session + 424428, Load32(session + 424428) | 1);
    Call(ctx, base, session_parameter_set_number, values, 1u);
    const uint32_t peerLimit = session + 0x4F4C;
    const uint32_t isHost = Call(ctx, base, session_is_established_host, peerLimit);
    // At most 16 consoles, and none of them has said anything yet. This tells the others, too, if something has changed
    if (True(isHost) && (Load32(session + 20344) != 16 || (Load32(session + 20340) & 1) == 0))
    {
        const uint32_t bits = Load32(session + 20340);
        Store32(session + 20344, 16);
        Store32(session + 20340, bits | 1);
        SetToZero(session + 0x4F64, 16);
        CallIndirect(ctx, base, Load32(Load32(session + 20300)), peerLimit);
    }
    // At most 16 players, who may join, and which page the lobby shows (none)
    Call(ctx, base, shared_two_numbers_set_second, peerLimit, 16u);
    Call(ctx, base, privacy_choice_set, session + 0x4F88, frame.Address(0));
    return Call(ctx, base, shared_screen_set_all, session + 0x4FD4, kNone);
})

// Changes the setting that says who may join a lobby. Each part that is kNone stays as it was.
//   In:  r3 the session
//        r4 first: the first part
//        r5 choice: the second part
//        r6 isClosed: the fourth part
//        r7 the third part: how many players there may be at most; 0, or 16 and more, is no limit
//   Out: r3 = a leftover
// (name unconfirmed)
H3_REPLACE_INT(823CD980, session_set_who_may_join, {
    const uint32_t session = ctx.r3.u32, first = ctx.r4.u32, choice = ctx.r5.u32, isClosed = ctx.r6.u32, places = ctx.r7.u32;
    GuestFrame frame(ctx, base, 32);
    // Only the leader of the lobby may do it
    if (Load32(session + 40) == kNone || Load32(session + 44) != Load32(session + 19092))
        return session;

    // The setting is shared by all consoles. It has what is known, and what this console has asked for but isn't known yet
    const uint32_t setting = session + 20360;
    const uint32_t stateAt = session + 20400;  // bits: 1 something is known, 2 something was asked for
    const uint32_t known = session + 20404;
    const uint32_t wanted = session + 20420;
    const uint32_t state = Load32(stateAt);
    const uint32_t current = (state & 1) == 0 ? 0 : (state & 2) != 0 ? wanted : known;

    // The new setting: four parts, 16 bytes. What isn't given stays as it is, or gets its usual value
    const uint32_t wish = frame.Address(0);
    auto partOr = [&](uint32_t offset, uint32_t usual) { return current != 0 ? Load32(current + offset) : usual; };
    constexpr uint32_t kUsualFirst = 2;
    Store32(wish, first != kNone ? first : partOr(0, kUsualFirst));
    Store32(wish + 4, choice != kNone ? choice : partOr(4, 0));
    if (places == kNone)
        Store32(wish + 8, partOr(8, 0));
    else
        Store32(wish + 8, int32_t(places) >= 16 ? 0 : places);
    Store32(wish + 12, 0);
    if (isClosed == kNone)
        Store8(wish + 12, current != 0 ? Load8(current + 12) : 0);
    else
        Store8(wish + 12, isClosed != 0 ? 1 : 0);

    // The host sets it, and the others get it from there
    if (True(Call(ctx, base, session_is_established_host, setting)))
        return Call(ctx, base, privacy_choice_set, setting, wish);
    // Another console notes its wish and asks the host
    const uint32_t mayAsk = Call(ctx, base, setting_may_be_asked_for, setting);
    if (!True(mayAsk))
        return mayAsk;
    Copy(wanted, wish, 16);
    Store32(stateAt, Load32(stateAt) | 2);
    // The setting's second function sends the wish to the host
    return CallMethod(ctx, base, setting, 4);
})

// Leaves a session and gives back what belongs to it.
//   In:  r3 the session
//   Out: r3 = a leftover
H3_REPLACE_INT(823CE808, session_close, {
    const uint32_t session = ctx.r3.u32;
    GuestFrame frame(ctx, base, 48);
    // There is no session
    if (Load32(session + 424440) == 0)
        return session;
    // This session shall not end but go on with this console alone
    if (Load32(session + 426768) == 2)
        return Call(ctx, base, session_become_only_host, session, ((Load32(session + 20) - 2) == 0 ? 1u : 0u));
    Call(ctx, base, session_leave, session, 1u);
    Call(ctx, base, session_members_clear, session + 32);
    Call(ctx, base, shared_values_clear_all, session + 0x4F08);
    // All requests that are still open are out of date now; none waits for an answer
    Store32(session + 426712, Load32(session + 426712) + 1);
    Store32(session + 20224, 0);
    Store32(session + 20228, 0);
    const uint32_t systemSession = Load32(session + 426736);
    Store32(session + 426716, kNone);
    Store32(session + 426720, kNone);
    Store8(session + 426724, 0);
    Store32(session + 424440, 0);
    if (systemSession == kNone)
        return systemSession;
    // The system gives its own session back
    const uint32_t left = Call(ctx, base, system_session_dispose, systemSession);
    const uint32_t number = Load32(session + 16);
    const uint32_t connections = Load32(session + 8);
    Store32(session + 426736, kNone);
    // The connections don't belong to a session of the system any more
    Store32(((number + 3) << 3) + connections, kNone);
    return left;
})

// Says whether a session has a number of eight bytes. The older number of the session counts too.
//   In:  r3 the session
//        r4 id: the number
//   Out: r3 = 1 or 0
H3_REPLACE_INT(823CE908, session_has_id, {
    const uint32_t session = ctx.r3.u32, id = ctx.r4.u32;
    constexpr uint32_t kSessionSize = 1592, kHasNumber = 1 << 4, kNumberSize = 8;  // of one of the system's sessions
    const uint32_t systemSession = Load32(session + 426736);
    // Without a session of the system there is no number yet
    if (systemSession == kNone)
        return 0;
    const uint32_t offset = systemSession * kSessionSize;
    if ((Load32(kSystemSessionFlags + offset) & kHasNumber) != 0 && CompareBytes(id, kSystemSessionDoneAddress + offset, kNumberSize) == 0)
        return 1;
    // When the lead changes, the session gets a new number; until all know it, both are right
    return CompareBytes(id, kSystemSessionNewAddress + offset, kNumberSize) == 0 ? 1 : 0;
})

// Tells the others about a player of this console. The leader notes it in the list, others send it to the leader.
//   In:  r3 the session
//        r4 user: which user
//        r5 the controller
//        r6 number: one more number
//        r7 facts: the facts (200 bytes)
//        r8 voice: the settings for the voice
//   Out: r3 = 1 if it was done
// (name unconfirmed)
H3_REPLACE_INT(823CEFB0, session_send_player_facts, {
    const uint32_t session = ctx.r3.u32, user = ctx.r4.u32, controller = ctx.r5.u32, number = ctx.r6.u32, facts = ctx.r7.u32, voice = ctx.r8.u32;
    GuestFrame frame(ctx, base, 304);
    const uint32_t state = Load32(session + 424440);
    // 4 to 9: this console is in the session
    if (state < 4 || state >= 10)
        return 0;
    const uint32_t isHost = Call(ctx, base, session_is_host, session);
    // The host writes it into the list, from which all others get it
    if (True(isHost))
    {
        const uint32_t members = session + 32;
        // Each console has a list with the places of its four users
        const uint32_t player = Load32(((Load32(session + 19092) * 70 + user + 75) << 2) + members);
        if (player == kNone)
            return 0;
        Call(ctx, base, session_set_player_facts, members, player, controller, number, facts, voice);
        return 1;
    }
    // The message "player-properties": {the number of the session, +8 the user, controller, +16 the other number, +24 the facts,
    // +224 the voice}
    Call(ctx, base, memory_fill, frame.Address(24), 0u, 200u);
    Call(ctx, base, memory_fill, frame.Address(0), 0u, 232u);
    Call(ctx, base, system_session_get_id, Load32(session + 426736), frame.Address(0));
    Store32(frame.Address(8), user);
    Store32(frame.Address(12), controller);
    Store32(frame.Address(16), number);
    Store32(frame.Address(224), voice);
    Call(ctx, base, memory_copy, frame.Address(24), facts, 200u);
    // +48 is the host's place; each place has 12 bytes for the way to it
    const uint32_t connection = Load32((Load32(session + 48) + 1592) * 12 + session);
    if (connection != kNone)
        Call(ctx, base, connection_send, Load32(session + 8), Load32(session + 16), connection, 0u, 33u, 232u, frame.Address(0));
    return 1;
})

// Makes another console the leader of the lobby. The host notes it, others ask the host.
//   In:  r3 the session
//        r4 address: the secured address of the console
//   Out: r3 = 1 if it was done or asked for
H3_REPLACE_INT(823CF288, session_give_lead_to_console, {
    // In a session: how often the leader has changed (kNone: there is none) and who it is, the place of this console, how often the list has
    // changed, how far the session is, and the number of the console's own session
    constexpr uint32_t kLeadChanges = 40, kLeader = 44, kSelf = 19092, kListChanges = 19096, kState = 424440, kSystemSession = 426736;
    constexpr uint32_t kGiveLead = 28;  // a kind of message
    constexpr uint32_t kMessageSize = 44, kAddressSize = 36;
    const uint32_t session = ctx.r3.u32, address = ctx.r4.u32;
    GuestFrame frame(ctx, base, 96);
    // Only while the session goes on, and only the leader itself can give the lead away
    const uint32_t state = Load32(session + kState);
    if (state < 4 || state >= 10 || Load32(session + kLeadChanges) == kNone || Load32(session + kLeader) != Load32(session + kSelf))
        return 0;
    const uint32_t peer = Call(ctx, base, session_find_console_by_secure_address, session + 32, address);
    if (peer == kNone || peer == Load32(session + kLeader))
        return 0;
    // The host writes it down; the consoles get it with the next list
    if (True(Call(ctx, base, session_is_host, session)))
    {
        Store32(session + kLeader, peer);
        Store32(session + kLeadChanges, Load32(session + kLeadChanges) + 1);
        Store32(session + kListChanges, Load32(session + kListChanges) + 1);
        return 1;
    }
    // Others ask the host {the key of the session (8 bytes), the address of the new leader}
    const uint32_t message = frame.Address(0);
    for (uint32_t i = 0; i < kMessageSize; i += 4)
        Store32(message + i, 0);
    Call(ctx, base, system_session_get_id, Load32(session + kSystemSession), message);
    Call(ctx, base, memory_copy, message + 8, address, kAddressSize);
    const uint32_t connection = Load32(session + 19104 + Load32(session + 48) * 12);
    if (connection != kNone)
        Call(ctx, base, connection_send, Load32(session + 8), Load32(session + 16), connection, 0u, kGiveLead, kMessageSize, message);
    return 1;
})

// Throws a console out of the lobby. The host does it, others ask the host.
//   In:  r3 the session
//        r4 address: the secured address of the console
//   Out: r3 = 1 if it was done or asked for
H3_REPLACE_INT(823CF3F8, session_throw_console_out, {
    constexpr uint32_t kFirstOpenState = 4, kFirstClosedState = 10, kThrownOut = 4, kAskMessage = 29, kAskSize = 48, kAddressSize = 36;
    const uint32_t session = ctx.r3.u32, address = ctx.r4.u32, members = session + 32;
    GuestFrame frame(ctx, base, 96);
    const uint32_t state = Load32(session + 424440);
    // 4 to 9: this console is in the session
    if (state < kFirstOpenState || state >= kFirstClosedState)
        return 0;
    // Only the leader may do that, and not to the own console
    const uint32_t own = Load32(session + 19092);
    if (Load32(session + 40) == kNone || Load32(session + 44) != own)
        return 0;
    const uint32_t console = Call(ctx, base, session_find_console_by_secure_address, members, address);
    if (console == kNone || console == Load32(session + 19092))
        return 0;
    if (True(Call(ctx, base, session_is_host, session)))
    {
        Call(ctx, base, session_drop_console, session, console, kThrownOut);
        return 1;
    }
    // This console leads the lobby, but another one is the host: ask it. The message {number of the session (8 bytes), why, whom}
    const uint32_t message = frame.Address(0);
    for (uint32_t at = 0; at < kAskSize; at += 8)
        Store64(message + at, 0);
    Call(ctx, base, system_session_get_id, Load32(session + 426736), message);
    Call(ctx, base, memory_copy, message + 12, address, kAddressSize);
    // The message 29 is "boot-machine"
    const uint32_t host = Load32(session + 48);
    Store32(message + 8, kThrownOut);
    const uint32_t connection = Load32(members + 19072 + host * 12);
    if (connection != kNone)
        Call(ctx, base, connection_send, Load32(session + 8), Load32(session + 16), connection, 0u, kAskMessage, kAskSize, message);
    return 1;
})

// The host takes a console out of the session. If it is the host's own console, the session is left.
//   In:  r3 the session
//        r4 peer: the place of the console
//        r5 reason: why
//   Out: r3 = 1 if it was done
H3_REPLACE_INT(823CF560, session_host_drops_console, {
    const uint32_t session = ctx.r3.u32, peer = ctx.r4.u32, reason = ctx.r5.u32;
    GuestFrame frame(ctx, base, 48);
    const uint32_t isHost = Call(ctx, base, session_is_host, session);
    if (!True(isHost))
        return 0;
    // +19092 is the place of this console
    if (Load32(session + 19092) == peer)
    {
        // First tell the users why, because the session is gone afterwards
        Call(ctx, base, session_tell_thrown_out, Load32(session + 20), reason);
        Call(ctx, base, session_leave, session, 0u);
        return 1;
    }
    Call(ctx, base, session_drop_console, session, peer, reason);
    return 1;
})

// Begins to take consoles out of a session that this console leads, or to hand the lead over.
//   In:  r3 the session
//        r4 newHost: which console shall lead, or -1 if any will do
//        r5 isUrgent: 1 if there is no time to wait
//        r6 isForced: a yes or no that is kept with the new state of the session
//   Out: r3 = 1 if it was done
// (name unconfirmed)
H3_REPLACE_INT(823CF5E8, session_begin_handing_over, {
    const uint32_t session = ctx.r3.u32, newHost = ctx.r4.u32, isUrgent = ctx.r5.u32, isForced = ctx.r6.u32;
    GuestFrame frame(ctx, base, 16);
    // 6: this console is the host, and it isn't busy with such a change already
    if (Load32(session + 424440) == 6)
    {
        Call(ctx, base, session_begin_handoff, session, newHost, 0u, isUrgent, isForced);
        return 1;
    }
    return 0;
})

// Says whether a session had too many consoles or players if some more came.
//   In:  r3 the session
//        r4 consoles: how many more consoles
//        r5 players: how many more players
//   Out: r3 = 1 or 0
H3_REPLACE_INT(823CF648, session_would_be_too_full, {
    const uint32_t session = ctx.r3.u32, consoles = ctx.r4.u32, players = ctx.r5.u32;
    GuestFrame frame(ctx, base, 16);
    const uint32_t state = Load32(session + 424440);
    // 4 to 9: this console is in the session
    if (state < 4 || state >= 10)
        return 0;
    // The shared settings may give a limit; 16 is the most. +64 is how many consoles there are, +4552 how many players
    const uint32_t consoleLimit = (Load32(session + 20340) & 1) != 0 ? Load32(session + 20344) : 16;
    const uint32_t playerLimit = Call(ctx, base, session_parameters_get_player_limit, session);
    const uint32_t isTooFull = int32_t(Load32(session + 64) + consoles) > int32_t(consoleLimit) ? 1u : 0u;
    return True(isTooFull) || int32_t(Load32(session + 4552) + players) > int32_t(playerLimit) ? 1 : 0;
})

// The host doesn't let this console join. For reason 27 it asks again later, else the session is closed.
//   In:  r3 the session
//        r4 address: the address of the host
//        r5 reason: why
//   Out: r3 = a leftover
H3_REPLACE_INT(823CFD40, session_join_was_refused, {
    const uint32_t session = ctx.r3.u32, address = ctx.r4.u32, reason = ctx.r5.u32;
    constexpr uint32_t kNotNow = 27;  // (this meaning is a guess)
    constexpr uint32_t kLastTry = 426692, kWhyRefused = 426740;
    GuestFrame frame(ctx, base, 32);
    // Is it from the host that this console wants to join?
    const bool isJoining = Load32(session + kSessionState) == kIsJoining;
    const uint32_t isFromHost = isJoining ? Call(ctx, base, address_is_same, address, session + kHostToJoin) : 0;
    if (!True(isFromHost))
        return isJoining ? isFromHost : address;
    // Only note the time; the next try comes some time later
    if (reason == kNotNow)
    {
        const uint32_t now = Now(ctx, base);
        Store32(session + kLastTry, now);
        return now;
    }
    // Any other answer ends it; the reason is shown to the user
    Store32(session + kWhyRefused, reason);
    return Call(ctx, base, session_close, session);
})

// A console has said that it leaves: answers it, and takes it out of the session.
//   In:  r3 the session
//        r4 peer: the place of the console
//   Out: r3 = 1 if it was done
// (name unconfirmed)
H3_REPLACE_INT(823CFE00, session_console_has_left, {
    enum State : uint32_t { kLeaving = 7, kSearchesHost = 8, kHandsOver = 9 };  // what the session does; names unconfirmed
    constexpr uint32_t kNetwork = 2, kLeaveAnswer = 13, kStateAt = 424440, kConnectionBytes = 4328;
    const uint32_t session = ctx.r3.u32, peer = ctx.r4.u32;
    GuestFrame frame(ctx, base, 64);
    const uint32_t connection = Load32((peer + 1592) * 12 + session);
    if (Load32(session + 24) == kNetwork)
    {
        // Something that was begun on this connection hasn't worked: note that for the statistics
        const uint32_t connections = Load32(session + 8), entry = connections + connection * kConnectionBytes;
        if (Load8(entry + 4132) != 0 && Load8(entry + 4134) != 0)
            Call(ctx, base, connection_note_results, connections, uint32_t(int32_t(entry - connections) / int32_t(kConnectionBytes)), 0u);
    }

    // The session goes on, and the console belongs to it {+32 members, .., +68 one bit for each console}: answer, and take it out
    const uint32_t state = Load32(session + kStateAt);
    const bool isEnding = state == kSearchesHost || state == kLeaving || state == kHandsOver;
    const uint32_t memberBits = Load32(session + 68 + uint32_t(int32_t(peer) >> 5) * 4);
    if (!isEnding && (ShiftBit(peer & 31) & memberBits) != 0)
    {
        const uint32_t id = frame.Address(0);  // 8 bytes of this console's profile; 0 if they aren't known
        Store32(id, 0);
        Store32(id + 4, 0);
        Call(ctx, base, system_session_get_id, Load32(session + 426736), id);
        Call(ctx, base, connection_send, Load32(session + 8), Load32(session + 16), connection, 1u, kLeaveAnswer, 8u, id);
        Call(ctx, base, session_remove_console, session + 32, peer);
        return 1;
    }
    // A new host is looked for: it can't be this console any more
    if (state == kSearchesHost)
    {
        Call(ctx, base, session_election_forget_console, session, peer);
        return 1;
    }
    // Only note that it has gone
    if (state != kHandsOver)
        return 0;
    const uint32_t goneAt = session + 424476, gone = Load32(goneAt), bit = ShiftBit(peer);
    if ((gone & bit) == 0)
        Store32(goneAt, gone | bit);
    return 1;
})

// Says whether a session needs a connection: the host needs all, the others only the one to the host.
//   In:  r3 the session
//        r4 connection: the number of the connection
//   Out: r3 = 1 or 0
H3_REPLACE_INT(823CFFA8, session_connection_is_wanted, {
    const uint32_t session = ctx.r3.u32, connection = ctx.r4.u32;
    GuestFrame frame(ctx, base, 32);
    // Without a version, the list of the consoles isn't known yet
    if (Load32(session + 40) == kNone)
        return 0;
    const uint32_t peer = Call(ctx, base, session_find_peer_of, session + 32, connection);
    const uint32_t hostPeer = Load32(session + 48);
    if (peer == hostPeer)
        return 1;
    // This console is the host itself (+19092 is its place): any console of the session counts
    if (Load32(session + 19092) == hostPeer && peer != kNone)
        return 1;
    return 0;
})

// Calls the first function of the session, and gives its answer as 1 or 0.
//   In:  r3 the session
//   Out: r3 = 1 or 0
// (name unconfirmed)
H3_REPLACE_INT(823D0020, session_ask_first_function, {
    const uint32_t session = ctx.r3.u32;
    GuestFrame frame(ctx, base, 16);
    return True(CallMethod(ctx, base, session, 0)) ? 1 : 0;
})

// Says whether a connection of a session may stay as it is.
//   In:  r3 the session
//        r4 connection: the number of the connection
//        r5 isLeftOut: 1 to skip one of the tests
//   Out: r3 = 1 or 0
// (name unconfirmed)
H3_REPLACE_INT(823D0060, session_connection_may_stay, {
    const uint32_t session = ctx.r3.u32, connection = ctx.r4.u32, isLeftOut = ctx.r5.u32;
    GuestFrame frame(ctx, base, 32);
    const uint32_t peer = Call(ctx, base, session_find_peer_of, session + 32, connection);
    if (peer == kNone)
        return 0;
    const uint32_t state = Load32(session + 424440);
    const uint32_t isInSession = state < 4 || state >= 10 ? 0u : 1u;
    const uint32_t console = True(isInSession) ? peer * 280 + session + 72 : 0;
    const uint32_t isHost = Call(ctx, base, session_is_host, session);
    if (True(isHost) && !True(isLeftOut))
    {
        // For the host, a console without players (+256 is how many) isn't worth a connection, unless the caller says otherwise
        if (console == 0)
            return 0;
        if (Load32(console + 256) == 0)
            return 0;
    }
    const uint32_t isLeaving = Call(ctx, base, session_is_leaving, session);
    // While the session is being left, only the host still needs the connection
    if (!True(isLeaving))
        return 1;
    const uint32_t isHostToo = Call(ctx, base, session_is_host, session);
    if (!True(isHostToo))
        return 0;
    return 1;
})

// A connection of a session has begun or has ended. When it has begun, the host is told; when it has ended, the console must be told
// everything again later.
//   In:  r3 the session
//        r4 connection: the number of the connection
//        r6 isOpen: 1 if it has begun
//   Out: r3 = a leftover
H3_REPLACE_INT(823D0148, session_connection_has_changed, {
    const uint32_t session = ctx.r3.u32, connection = ctx.r4.u32, isOpen = ctx.r6.u32;
    GuestFrame frame(ctx, base, 48);
    constexpr uint32_t kIntroduce = 22, kLeadChanges = 9, kLinkSize = 12;
    const uint32_t peer = Call(ctx, base, session_find_peer_of, session + 32, connection);
    if (peer == kNone)
        return peer;
    // For each console: {(byte) it must be told everything again, +4 its connection, +8 .., 12 bytes}
    const uint32_t link = session + 19100 + peer * kLinkSize, state = Load32(session + 424440);
    if (True(isOpen))
    {
        // Is it the way to the host, and is this console in the session (states 4 to 9)?
        if (state < 4 || state >= 10 || peer != Load32(session + 48))
            return peer;
        // Tell the host who we are
        const uint32_t id = frame.Address(0);
        Store32(id, 0);
        Store32(id + 4, 0);
        const uint32_t last = Call(ctx, base, system_session_get_id, Load32(session + 426736), id);
        const uint32_t toHost = Load32(link + 4);
        return toHost != kNone ? Call(ctx, base, connection_send, Load32(session + 8), Load32(session + 16), toHost, 0u, kIntroduce, 8u, id) : last;
    }
    uint32_t last = Call(ctx, base, session_is_host, session);
    if (True(last))
    {
        // It is closed: the host takes the console out
        Store32(link + 8, kNone);
        Store8(link, 1);
        last = Call(ctx, base, shared_values_forget_peer, session + 0x4F08, peer);
    }
    else if (peer == Load32(session + 48))
    {
        // The host itself has gone. All requests that are still open are out of date now; none waits for an answer
        Store32(session + 426712, Load32(session + 426712) + 1);
        Store32(session + 20224, 0);
        Store32(session + 20228, 0);
        Store32(session + 426716, kNone);
        Store32(session + 426720, kNone);
    }
    // The lead changes, and this console waits for answers from the others. This one can't answer any more
    if (Load32(session + 424440) == kLeadChanges)
    {
        Store32(session + 424468, Load32(session + 424468) & ~ShiftBit(peer));
        Store32(session + 424472, Load32(session + 424472) & ~ShiftBit(peer));
    }
    return last;
})

// Says whether an address belongs to the connection to the host.
//   In:  r3 the session
//        r4 the address
//   Out: r3 = 1 or 0
H3_REPLACE_INT(823D0300, session_connection_is_to_host, {
    const uint32_t session = ctx.r3.u32, address = ctx.r4.u32;
    GuestFrame frame(ctx, base, 32);
    const uint32_t state = Load32(session + 424440);
    const uint32_t isInSession = state < 4 || state >= 10 ? 0u : 1u;
    // 4 to 9: in the session, 2: joining
    if (!True(isInSession) && state != 2)
        return 0;
    const uint32_t isHost = Call(ctx, base, session_is_host, session);
    // The host has no connection to itself
    if (True(isHost))
        return 0;
    const uint32_t connection = Call(ctx, base, connections_find_by_channel, Load32(session + 8), Load32(session + 16), address);
    const uint32_t peer = Call(ctx, base, session_find_peer_of, session + 32, connection);
    if (peer != kNone && peer == Load32(session + 48))
        return 1;
    return 0;
})

// The host tells a console that it must leave, and takes it out of the session.
//   In:  r3 the session
//        r4 peer: the place of the console
//        r5 reason: why
//   Out: r3 = a leftover
H3_REPLACE_INT(823D03A8, session_drop_console, {
    const uint32_t session = ctx.r3.u32, peer = ctx.r4.u32, reason = ctx.r5.u32;
    GuestFrame frame(ctx, base, 48);
    const uint32_t state = Load32(session + 424440);
    // 7, 8 and 9: the session is ending or its lead is changing; then the others are told in another way
    if (state == 8 || state == 7 || state == 9)
        return session;
    // The message 15, "session-boot": {the number of the session (8 bytes), why}
    Store32(frame.Address(0), 0);
    Store32(frame.Address(4), 0);
    const uint32_t systemSession = Load32(session + 426736);
    Store32(frame.Address(8), 0);
    Call(ctx, base, system_session_get_id, systemSession, frame.Address(0));
    Store32(frame.Address(8), reason);
    const uint32_t connection = Load32((peer + 1592) * 12 + session);
    if (connection != kNone)
    {
        const uint32_t connections = Load32(session + 8);
        // 7: the connection works, so send it there (0). Also as a single packet (1), which may get lost but needs no connection
        if (Load32(connection * 4328 + connections + 2728) == 7)
            Call(ctx, base, connection_send, connections, Load32(session + 16), connection, 0u, 15u, 12u, frame.Address(0));
        Call(ctx, base, connection_send, Load32(session + 8), Load32(session + 16), connection, 1u, 15u, 12u, frame.Address(0));
    }
    return Call(ctx, base, session_remove_console, session + 32, peer);
})

// The host tells a console that the session is over for it. A console that is fully there or not yet connected is taken out at once; the others
// are only marked.
//   In:  r3 the session
//        r4 peer: the place of the console
//   Out: r3 = a leftover
// (name unconfirmed)
H3_REPLACE_INT(823D04A0, session_let_console_go, {
    const uint32_t session = ctx.r3.u32, peer = ctx.r4.u32;
    GuestFrame frame(ctx, base, 48);
    const uint32_t consoleOffset = peer * 280;
    const uint32_t state = Load32(consoleOffset + session + 108);
    if (state == 8 || state == 1)
    {
        const uint32_t systemSession = Load32(session + 426736);
        // The message 14, "session-disband": the number of the session (8 bytes)
        Store32(frame.Address(0), 0);
        Store32(frame.Address(4), 0);
        Call(ctx, base, system_session_get_id, systemSession, frame.Address(0));
        const uint32_t connection = Load32((peer + 1592) * 12 + session);
        if (connection != kNone)
        {
            const uint32_t connections = Load32(session + 8);
            // 7: the connection works, so send it there (0). Also as a single packet (1), which may get lost but needs no connection
            if (Load32(connection * 4328 + connections + 2728) == 7)
                Call(ctx, base, connection_send, connections, Load32(session + 16), connection, 0u, 14u, 8u, frame.Address(0));
            Call(ctx, base, connection_send, Load32(session + 8), Load32(session + 16), connection, 1u, 14u, 8u, frame.Address(0));
        }
        return Call(ctx, base, session_remove_console, session + 32, peer);
    }
    // State 3 is "disconnected". The list is a new version now, so all consoles hear of it
    Store32(consoleOffset + session + 32 + 76, 3);
    const uint32_t changes = Load32(session + 19096);
    Store32(session + 40, Load32(session + 40) + 1);
    Store32(session + 19096, changes + 1);
    return session;
})
