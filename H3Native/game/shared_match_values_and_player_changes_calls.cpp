// Values that all consoles of a session share, second part: how they are written into messages and read again, and who joins or leaves a
// match that runs already.
//
// They call other functions of the game or change its memory, in the same order as the original.
// H3Native/README.md explains how to read these functions; names are guesses.

#include "cseries/bit_streams.h"
#include "game/shared_values.h"
#include "objects/call_helpers.h"
#include "replace.h"

#include <bit>
#include <cmath>
#include <cstdint>

H3_GAME_FUNCTION(821B6FA8, bit_count);
H3_GAME_FUNCTION(821B7880, game_options_are_valid);
H3_GAME_FUNCTION(821B7E40, game_options_write);
H3_GAME_FUNCTION(821B8100, game_options_read_from_network);
H3_GAME_FUNCTION(821B8578, four_players_read);
H3_GAME_FUNCTION(821C2878, rules_write_to_network);
H3_GAME_FUNCTION(821C28D8, game_variant_read);
H3_GAME_FUNCTION(821CFF58, map_variant_write_to_network);
H3_GAME_FUNCTION(821D0388, map_variant_read);
H3_GAME_FUNCTION(821D08B0, map_variant_clear_what_does_not_count);
H3_GAME_FUNCTION(821D7FD8, player_set_look);
H3_GAME_FUNCTION(821D8AF0, player_remove);
H3_GAME_FUNCTION(821DF898, player_leave_game);
H3_GAME_FUNCTION(82221228, bitstream_write_memory);
H3_GAME_FUNCTION(822212E0, bitstream_read_raw);
H3_GAME_FUNCTION(82221398, bitstream_write_bool);
H3_GAME_FUNCTION(82221480, bitstream_write_bits);
H3_GAME_FUNCTION(82221648, bitstream_read_bool);
H3_GAME_FUNCTION(82221768, bitstream_read_bits);
H3_GAME_FUNCTION(82243820, rules_are_valid);
H3_GAME_FUNCTION(823C8638, bitstream_write_player_properties);
H3_GAME_FUNCTION(823C8C80, bitstream_write_player_choices);
H3_GAME_FUNCTION(823D8C30, session_is_established_host);
H3_GAME_FUNCTION(82414520, session_value_progress_gathering_read);
H3_GAME_FUNCTION(82414670, session_value_progress_preparing_read);
H3_GAME_FUNCTION(8258E5C0, memory_fill);  // memset

namespace
{
    using namespace h3::native::objects::call_helpers;
    namespace bit_streams = h3::native::cseries::bit_streams;
    namespace objects = h3::native::objects;
    namespace ppc = h3::native::cseries::ppc;
    namespace shared_values = h3::native::shared_values;
    using h3::native::Call;
    using h3::native::CallIndirect;
    using h3::native::GuestFrame;
    using objects::Load16;
    using objects::Load32;
    using objects::Load8;
    using objects::ShiftBit;
    using objects::TlsSlot;
}

// Tells whether two descriptions of how a character moves are exactly the same.
//   In:  r3 motion: the first one: vectors at +12, +24, +36, +48 and +60
//        r4 other: the second one
// (name unconfirmed)
H3_REPLACE_INT(8240FF80, player_motions_are_equal, {
    const uint32_t motion = ctx.r3.u32, other = ctx.r4.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    // As soon as one of the vectors is different, the rest isn't compared any more
    for (uint32_t vector : { 60, 24, 12, 48, 36 })
        for (uint32_t axis = 0; axis < 12; axis += 4)
            if (Real(motion + vector + axis) != Real(other + vector + axis))
                return 0;
    return 1;
})

// Empties the list of the players in a match over the network: 16 entries, nobody there.
//   In:  r3 players: the list {.., +16 the entries, 304 bytes each {(byte) 1 = used, .., +4 who it is, .., +16 and +20}}
//   Out: r3 = the list
// (name unconfirmed)
H3_REPLACE_INT(824102E0, machine_players_construct, {
    const uint32_t players = ctx.r3.u32;
    constexpr uint32_t kEntries = 16, kEntryBytes = 304, kListBytes = 4872;
    GuestFrame frame(ctx, base, 16);
    Call(ctx, base, memory_fill, players, 0u, kListBytes);
    for (uint32_t i = 0; i < kEntries; ++i)
    {
        const uint32_t entry = players + 16 + i * kEntryBytes;
        Store8(entry, 0);
        Store32(entry + 4, kNone);
        Store32(entry + 20, kNone);
        Store32(entry + 16, kNone);
    }
    return players;
})

// Tells which of the players that take part have no console at the moment.
//   In:  r3 players: {a bit for each player that takes part, .., +16 for each of the 16 players 304 bytes {(byte) 1 if the console is there,
//          ..}}
//   Out: r3 = one bit for each
H3_REPLACE_INT(82410480, machine_players_get_late_ones, {
    const uint32_t players = ctx.r3.u32;
    constexpr uint32_t kMostPlayers = 16, kPlayerSize = 304;
    const uint32_t playing = Load32(players);
    uint32_t late = 0;
    for (uint32_t i = 0; i < kMostPlayers; ++i)
        if ((playing & ShiftBit(i)) != 0 && Load8(players + 16 + i * kPlayerSize) == 0)
            late |= ShiftBit(i);
    return late;
})

// Notes in the list of players that one has left (0), that two have changed places (1), or that one is there with new values.
//   In:  r3 players: the list of the 16 players, 304 bytes each
//        r4 change: what has happened: +0 which player, +4 their number, +12 the kind, +16 their values, +312 the other player
// (name unconfirmed)
H3_REPLACE_INT(82410560, machine_players_apply_change, {
    // What has happened. Any other kind: only their values are new
    enum PlayerChange : uint32_t
    {
        kHasLeft, kPlacesExchanged, kIsGone, kIsThere
    };
    const uint32_t players = ctx.r3.u32, change = ctx.r4.u32;
    GuestFrame frame(ctx, base, 48);
    const uint32_t player = Load32(change);
    const uint32_t kind = Load32(change + 12);
    // The list begins with one bit for each player who takes part (8 bytes); then come the entries. Counted from here an entry has: +8 their
    // number (8 bytes), +16 1 if they have left or come while the game was running, +20 when that was, +24 their input (16 bytes), +40 their
    // values (272 bytes)
    const uint32_t entry = player * 304 + players;
    const auto copyBytes = [](uint32_t from, uint32_t to, uint32_t count)
    {
        for (uint32_t i = 0; i < count; i++)
            Store8(to + i, Load8(from + i));
    };
    const auto withBit = [](uint32_t bits, uint32_t bit, bool isSet) { return isSet ? bits | bit : bits & ~bit; };

    if (kind == kHasLeft)
    {
        // They give no input any more
        Store8(entry + 16, 1);
        Store32(entry + 20, Load32(TlsSlot(ctx, kGameTime) + 12));
        Store32(entry + 24, 0);
        Store16(entry + 28, 0);
        Store32(entry + 32, kNone);
        Store32(entry + 36, kNone);
        return players;
    }
    if (kind == kPlacesExchanged)
    {
        // Each place gets the bit, the mark and the time of the other one. The message has the two numbers: +316 for the first place and +4
        // for the second
        const uint32_t other = Load32(change + 312);
        const uint32_t otherEntry = other * 304 + players;
        const uint32_t bits = Load32(players);
        const uint32_t mark = Load8(entry + 16), time = Load32(entry + 20);
        const uint32_t otherMark = Load8(otherEntry + 16), otherTime = Load32(otherEntry + 20);
        Store32(players, withBit(bits, ShiftBit(player), (bits & ShiftBit(other)) != 0));
        copyBytes(change + 316, entry + 8, 8);
        Store8(entry + 16, otherMark);
        Store32(entry + 20, otherTime);
        Store32(players, withBit(Load32(players), ShiftBit(Load32(change + 312)), (bits & ShiftBit(player)) != 0));
        copyBytes(change + 4, otherEntry + 8, 8);
        Store8(otherEntry + 16, mark);
        Store32(otherEntry + 20, time);
        return players;
    }
    if (kind == kIsGone)
    {
        // The place is empty again
        Store32(players, withBit(Load32(players), ShiftBit(player), false));
        Store64(entry + 8, 0);
        Store8(entry + 16, 0);
        Store32(entry + 20, kNone);
        return players;
    }
    if (kind == kIsThere)
    {
        const uint32_t bits = Load32(players);
        if ((bits & ShiftBit(player)) == 0)
        {
            // They take part from now on, with the number that the message has
            Store32(players, bits | ShiftBit(player));
            copyBytes(change + 4, entry + 8, 8);
            // They came while the game was running: note when
            if (Load8(change + 32) != 0)
            {
                Store8(entry + 16, 1);
                Store32(entry + 20, Load32(TlsSlot(ctx, kGameTime) + 12));
            }
        }
        else
        {
            // They take part already, so they have come back: there is no time of leaving any more
            Store8(entry + 16, 0);
            Store32(entry + 20, kNone);
        }
        copyBytes(change + 16, entry + 24, 6);
        Store32(entry + 32, Load32(change + 24));
        Store32(entry + 36, Load32(change + 28));
    }
    return Call(ctx, base, memory_copy, entry + 40, change + 40, 272u);
})

// Another console says that a player has left the match: does the same here, if it is still the same player.
//   In:  r3 change: +0 which player, +4 their number, 8 bytes
//   Out: r3 = 1 if they were there
// (name unconfirmed)
H3_REPLACE_INT(824107E0, player_apply_leave, {
    const uint32_t change = ctx.r3.u32;
    GuestFrame frame(ctx, base, 16);
    const uint32_t player = Load32(change);
    uint32_t entry = 0;
    // Is there such a player?
    if (player != kNone && int32_t(player) >= 0 && int32_t(player) < int32_t(Load32(TlsSlot(ctx, kPlayers) + 56)))
    {
        const uint32_t entrySize = Load32(TlsSlot(ctx, kPlayers) + 36);
        const uint32_t entries = Load32(TlsSlot(ctx, kPlayers) + 68);
        const uint32_t offset = entrySize * player;
        const uint32_t found = offset + entries;
        if (Load16(found) != 0)
            entry = found;
    }
    if (entry == 0)
        return 0;
    const uint32_t difference = CompareBytes(entry + 8, change + 4, 8);
    // The same one, and not gone yet
    if (difference != 0 || (Load32(entry + 4) & 2) != 0)
        return 0;
    const uint32_t handle = player != kNone
        ? std::rotl(uint32_t(Load16(Load32(TlsSlot(ctx, kPlayers) + 36) * player + Load32(TlsSlot(ctx, kPlayers) + 68))),
        16) | player : kNone;
    Call(ctx, base, player_leave_game, handle);
    return 1;
})

// Another console says that a player who had left is to be removed: does the same here, if it is still the same player.
//   In:  r3 change: +0 which player, +4 their number, 8 bytes
//   Out: r3 = 1 if they were there
// (name unconfirmed)
H3_REPLACE_INT(82410A78, player_apply_remove, {
    const uint32_t change = ctx.r3.u32;
    GuestFrame frame(ctx, base, 16);
    const uint32_t player = Load32(change);
    uint32_t entry = 0;
    // Is there such a player?
    if (player != kNone && int32_t(player) >= 0 && int32_t(player) < int32_t(Load32(TlsSlot(ctx, kPlayers) + 56)))
    {
        const uint32_t entrySize = Load32(TlsSlot(ctx, kPlayers) + 36);
        const uint32_t entries = Load32(TlsSlot(ctx, kPlayers) + 68);
        const uint32_t offset = entrySize * player;
        const uint32_t found = offset + entries;
        if (Load16(found) != 0)
            entry = found;
    }
    if (entry == 0)
        return 0;
    const uint32_t difference = CompareBytes(entry + 8, change + 4, 8);
    // The same one, and they have left before
    if (difference != 0 || (Load32(entry + 4) & 2) == 0)
        return 0;
    const uint32_t handle = player != kNone
        ? std::rotl(uint32_t(Load16(Load32(TlsSlot(ctx, kPlayers) + 36) * player + Load32(TlsSlot(ctx, kPlayers) + 68))),
        16) | player : kNone;
    Call(ctx, base, player_remove, handle);
    return 1;
})

// Another console says how a player looks now: does the same here, if it is still the same player.
//   In:  r3 change: +0 which player, +4 their number, 8 bytes, +40 the look
//   Out: r3 = 1 if they were there
// (name unconfirmed)
H3_REPLACE_INT(82410FA0, player_apply_look, {
    const uint32_t change = ctx.r3.u32;
    GuestFrame frame(ctx, base, 16);
    const uint32_t player = Load32(change);
    uint32_t entry = 0;
    // Is there such a player?
    if (player != kNone && int32_t(player) >= 0 && int32_t(player) < int32_t(Load32(TlsSlot(ctx, kPlayers) + 56)))
    {
        const uint32_t entrySize = Load32(TlsSlot(ctx, kPlayers) + 36);
        const uint32_t entries = Load32(TlsSlot(ctx, kPlayers) + 68);
        const uint32_t offset = entrySize * player;
        const uint32_t found = offset + entries;
        if (Load16(found) != 0)
            entry = found;
    }
    if (entry == 0)
        return 0;
    const uint32_t difference = CompareBytes(entry + 8, change + 4, 8);
    // The same one
    if (difference != 0)
        return 0;
    const uint32_t handle = player != kNone
        ? std::rotl(uint32_t(Load16(Load32(TlsSlot(ctx, kPlayers) + 36) * player + Load32(TlsSlot(ctx, kPlayers) + 68))),
        16) | player : kNone;
    Call(ctx, base, player_set_look, handle, change + 40);
    return 1;
})

// Fills in what the lists in the menus show about a player: the name, how they look, and their ranks and points.
//   In:  r3 card: 92 bytes, filled in here
//        r4 player: what is known about the player {the name, .., +32 how they look, 30 bytes, .., and many numbers}
// (name unconfirmed)
H3_REPLACE_INT(82411088, player_card_fill, {
    const uint32_t card = ctx.r3.u32, player = ctx.r4.u32;
    constexpr uint32_t kCardBytes = 92, kLetters = 16, kLooksBytes = 30;
    GuestFrame frame(ctx, base, 32);
    Call(ctx, base, memory_fill, card, 0u, kCardBytes);
    // The name, up to 15 letters and a 0 behind them
    for (uint32_t i = 0; i < kLetters; ++i)
    {
        const uint32_t letter = Load16(player + i * 2);
        Store16(card + i * 2, letter);
        if (letter == 0)
            break;
    }
    Store16(card + (kLetters - 1) * 2, 0);
    const uint32_t last = Call(ctx, base, memory_copy, card + 32, player + 32, kLooksBytes);
    // Points and ranks are never shown below 0
    const auto AtLeast0 = [](uint32_t number) { return uint32_t(std::max(int32_t(number), 0)); };
    Store32(card + 64, Signed8(Load8(player + 83)));
    Store32(card + 68, Load32(player + 124));
    Store32(card + 72, AtLeast0(Load32(player + 244)));
    Store32(card + 76, AtLeast0(Load32(player + 116)));
    Store32(card + 80, Load32(player + 248));
    Store32(card + 84, Load32(player + 252));
    Store32(card + 88, Load32(player + 148) + Load32(player + 136));
    return last;
})

// Sets the shared value that says which statistics are to be shown to everybody; only the leading console may do it.
//   In:  r3 shared: the shared value: +24 which consoles have it, +40 flags, +44 the value
//        r4 newValue: the new one, 8 bytes
//   Out: r3 = 1 if this console may do it
// (name unconfirmed)
H3_REPLACE_INT(824111A8, shared_statistics_choice_set, {
    const uint32_t shared = ctx.r3.u32, newValue = ctx.r4.u32;
    constexpr uint32_t kValue = 44, kValueBytes = 8;
    GuestFrame frame(ctx, base, 32);
    if (!True(Call(ctx, base, session_is_established_host, shared)))
        return 0;
    if (!shared_values::IsNew(shared, kValue, newValue, kValueBytes))
        return 1;
    // Keep it, and note that no console has it yet. The value's first function hears of the change
    Copy(shared + kValue, newValue, kValueBytes);
    shared_values::NoteNewValue(shared);
    CallMethod(ctx, base, shared, 0);
    return 1;
})

// Packs the session value "statistics-choice" into a packet for another console. Which statistics are to be shown to everybody.
//   In:  r3 the packet
//        r4 the value
H3_REPLACE_INT(82411280, session_value_statistics_choice_write, {
    const uint32_t packet = ctx.r3.u32, value = ctx.r4.u32;
    GuestFrame frame(ctx, base, 16);
    Call(ctx, base, bitstream_write_bits, packet, Load32(value) + 1, 32u);
    Call(ctx, base, bitstream_write_bits, packet, Load32(value + 4) + 1, 32u);
    return packet;
})

// Takes the session value "statistics-choice" out of a packet and checks it. Which statistics are to be shown to everybody.
//   In:  r3 the packet
//        r4 the value, filled in here
//   Out: r3 = 1 if the packet was complete and everything in it makes sense
H3_REPLACE_INT(824112C8, session_value_statistics_choice_read, {
    const uint32_t packet = ctx.r3.u32, value = ctx.r4.u32;
    GuestFrame frame(ctx, base, 32);
    const uint32_t firstAndOne = Call(ctx, base, bitstream_read_bits, packet, 32u);
    Store32(value, firstAndOne - 1);
    const uint32_t secondAndOne = Call(ctx, base, bitstream_read_bits, packet, 32u);
    Store32(value + 4, secondAndOne - 1);
    // Did the packet end too early?
    return bit_streams::IsBroken(packet) ? 0 : 1;
})

// Packs the session value "tip" into a packet for another console. Which of the hints all consoles show while they look for a match.
//   In:  r3 the packet
//        r4 the value
H3_REPLACE_INT(82411360, session_value_tip_write, {
    const uint32_t packet = ctx.r3.u32, value = ctx.r4.u32;
    Call(ctx, base, bitstream_write_bits, packet, Load32(value), 6u);
    return packet;
})

// Takes the session value "tip" out of a packet and checks it. Which of the hints all consoles show while they look for a match.
//   In:  r3 the packet
//        r4 the value, filled in here
//   Out: r3 = 1 if the packet was complete and everything in it makes sense
H3_REPLACE_INT(82411370, session_value_tip_read, {
    const uint32_t packet = ctx.r3.u32, value = ctx.r4.u32;
    GuestFrame frame(ctx, base, 32);
    const uint32_t tip = Call(ctx, base, bitstream_read_bits, packet, 6u);
    Store32(value, tip);
    // Did the packet end too early?
    return bit_streams::IsBroken(packet) ? 0 : 1;
})

// Packs the session value "start-status" into a packet for another console. Whether the match can start, and if not, why, and because of
// whom.
//   In:  r3 the packet
//        r4 the value
H3_REPLACE_INT(824114D0, session_value_start_status_write, {
    const uint32_t packet = ctx.r3.u32, value = ctx.r4.u32;
    GuestFrame frame(ctx, base, 16);
    // Write it into the message, each number with as many bits as it needs
    Call(ctx, base, bitstream_write_bits, packet, Load32(value), 3u);
    Call(ctx, base, bitstream_write_bits, packet, Load32(value + 4), 6u);
    Call(ctx, base, bitstream_write_bits, packet, uint32_t(Load16(value + 8)), 16u);
    Call(ctx, base, bitstream_write_bits, packet, uint32_t(Load16(value + 10)), 7u);
    return packet;
})

// Sets the shared countdown to the start of a match; only the leading console calls it.
//   In:  r3 shared: the shared value {.., +44 how many seconds are left, +48 what has stopped it, +52 at how many seconds, +56 who, 8 bytes,
//          +64 (byte) 1 = it runs}
//        r4 runs: (byte) 1 if it runs
//        r5 seconds: how many are left
//        r7 stopReason: what stops it, or 0; 1 stands for a player
//        r8 player: who that is, 8 bytes
//   Out: r3 = always 1
// (name unconfirmed)
H3_REPLACE_INT(824117D0, shared_countdown_set_values, {
    const uint32_t shared = ctx.r3.u32, runs = ctx.r4.u32, seconds = ctx.r5.u32, stopReason = ctx.r7.u32, player = ctx.r8.u32;
    constexpr uint32_t kStoppedByPlayer = 1;
    GuestFrame frame(ctx, base, 32);
    const auto NoteStop = [&](uint32_t reason, uint32_t when) {
        Store32(shared + 48, reason);
        Store32(shared + 52, when);
        Store32(shared + 56, 0);
        Store32(shared + 60, 0);
    };
    bool isNew = false;
    // The countdown was begun anew: forget what had stopped it
    if (Load32(shared + 48) != 0 && int32_t(Load32(shared + 52)) > int32_t(seconds))
    {
        NoteStop(0, kNone);
        isNew = true;
    }
    const bool isStopped = stopReason != 0 && True(runs) && Load8(shared + 64) != 0;
    if (Load8(shared + 64) != (runs & 0xFF) || Load32(shared + 44) != seconds || Load32(shared + 48) != stopReason)
    {
        Store8(shared + 64, runs);
        Store32(shared + 44, seconds);
        if (isStopped && stopReason == kStoppedByPlayer)
        {
            Store32(shared + 48, stopReason);
            Store32(shared + 52, seconds);
            CopyBytes(shared + 56, player, 8);
        }
        else
            NoteStop(isStopped ? stopReason : 0, isStopped ? seconds : kNone);
        isNew = true;
    }
    if (!isNew)
        return 1;
    // Tell all consoles about it. The value's first function hears of the change
    shared_values::NoteNewValue(shared);
    CallMethod(ctx, base, shared, 0);
    return 1;
})

// Packs the session value "countdown" into a packet for another console. The countdown to the start of a match, and who has stopped it.
//   In:  r3 the packet
//        r4 the value
H3_REPLACE_INT(82411938, session_value_countdown_write, {
    const uint32_t packet = ctx.r3.u32, value = ctx.r4.u32;
    GuestFrame frame(ctx, base, 16);
    // Write it into the message, each number with as many bits as it needs
    Call(ctx, base, bitstream_write_bool, packet, uint32_t(Load8(value + 20)));
    Call(ctx, base, bitstream_write_bits, packet, Load32(value), 6u);
    Call(ctx, base, bitstream_write_bits, packet, Load32(value + 4), 2u);
    Call(ctx, base, bitstream_write_bits, packet, Load32(value + 8) + 1, 6u);
    Call(ctx, base, bitstream_write_memory, packet, value + 12, 64u);
    return packet;
})

// Takes the session value "map-choice" out of a packet and checks it. Which map is to be played: its number, its path, and who has it.
//   In:  r3 packet: the packet {.., +8 how many bytes it has, .., +20 (byte) 1 if it is broken, +24 how many bits were read}
//        r4 the value, filled in here: {two numbers, +8 the path, 128 letters, +136 four players}
//   Out: r3 = 1 if the packet was complete and everything in it makes sense
H3_REPLACE_INT(82411BA0, session_value_map_choice_read, {
    constexpr uint32_t kMostLetters = 128;
    const uint32_t packet = ctx.r3.u32, value = ctx.r4.u32;
    GuestFrame frame(ctx, base, 48);
    const auto Read = [&](uint32_t bits) { return Call(ctx, base, bitstream_read_bits, packet, bits); };
    Store32(value, Read(32));
    Store32(value + 4, Read(32));
    const uint32_t path = value + 8;
    uint32_t length = 0;
    for (; length < kMostLetters; ++length)
    {
        const uint32_t letter = Read(8);
        Store8(path + length, letter);
        if ((letter & 0xFF) == 0)
            break;
    }
    // A path without an end: the message is bad
    if (length == kMostLetters)
    {
        Store8(path + kMostLetters - 1, 0);
        Store8(packet + 20, 1);
    }
    // Which of the players of the campaign take part. And was nothing read behind the end of the packet?
    if (!True(Call(ctx, base, four_players_read, packet, value + 136)))
        return 0;
    return Load8(packet + 20) == 0 && int32_t(Load32(packet + 24)) <= int32_t(Load32(packet + 8) << 3) ? 1 : 0;
})

// Sets the shared list of the players with whom a match begins; only the leading console may do it.
//   In:  r3 shared: the shared value: +24 which consoles have it, +40 flags, +48 whether there is a list, +52 the consoles, +160 the
//          players
//        r4 machines: the consoles, 108 bytes, or 0 for no list
//        r5 the players, 4736 bytes
//   Out: r3 = 1 if this console may do it
// (name unconfirmed)
H3_REPLACE_INT(82411C98, shared_first_players_set, {
    const uint32_t shared = ctx.r3.u32, machines = ctx.r4.u32, players = ctx.r5.u32;
    constexpr uint32_t kIsThere = 48, kMachines = 52, kMachinesBytes = 108, kPlayers = 160, kPlayersBytes = 4736;
    GuestFrame frame(ctx, base, 48);
    if (!True(Call(ctx, base, session_is_established_host, shared)))
        return 0;
    // A new list, or none
    if (machines == 0)
    {
        Store8(shared + kIsThere, 0);
        Call(ctx, base, memory_fill, shared + kMachines, 0u, kMachinesBytes);
        Call(ctx, base, memory_fill, shared + kPlayers, 0u, kPlayersBytes);
    }
    else
    {
        Store8(shared + kIsThere, 1);
        Call(ctx, base, memory_copy, shared + kMachines, machines, kMachinesBytes);
        Call(ctx, base, memory_copy, shared + kPlayers, players, kPlayersBytes);
    }
    // No console has it yet. The value's first function hears of the change
    shared_values::NoteNewValue(shared);
    CallMethod(ctx, base, shared, 0);
    return 1;
})

// Packs the session value "first-players" into a packet for another console: the players and consoles with whom a match begins.
//   In:  r3 the packet
//        r4 value: the value {(byte) 1 = there is one, .., +4 which consoles take part, one bit each, +8 their numbers, 6 bytes each, .., +112
//          the players, 296 bytes each {(byte) 1 = there is one, +1 (byte) 1 = a character of the computer's, +2 (2 bytes) which controller,
//          +4 (4 bytes), +8 the console's number, 6 bytes, +14 who it is, 8 bytes, .., +24 and +224 how they look and what they chose}}
//   Out: r3 = the packet
H3_REPLACE_INT(82411D68, session_value_first_players_write, {
    const uint32_t packet = ctx.r3.u32, value = ctx.r4.u32;
    constexpr uint32_t kConsoles = 16, kConsoleBytes = 6, kPlayers = 16, kPlayerBytes = 296;
    GuestFrame frame(ctx, base, 48);
    const auto WriteMemory = [&](uint32_t from, uint32_t bytes) { Call(ctx, base, bitstream_write_memory, packet, from, bytes * 8); };
    // One bit: is there anything at all?
    Call(ctx, base, bitstream_write_bool, packet, uint32_t(Load8(value)));
    if (Load8(value) == 0)
        return packet;
    // Which consoles take part, and the number of each of them
    Call(ctx, base, bitstream_write_bits, packet, Load32(value + 4), kConsoles);
    for (uint32_t i = 0; i < kConsoles; ++i)
        if ((Load32(value + 4) & ShiftBit(i)) != 0)
            WriteMemory(value + 8 + i * kConsoleBytes, kConsoleBytes);
    // Then the players. Each begins with a bit that says whether there is one
    for (uint32_t i = 0; i < kPlayers; ++i)
    {
        const uint32_t player = value + 112 + i * kPlayerBytes;
        Call(ctx, base, bitstream_write_bool, packet, uint32_t(Load8(player)));
        if (Load8(player) == 0)
            continue;
        Call(ctx, base, bitstream_write_bool, packet, uint32_t(Load8(player + 1)));
        // Somebody who sits at a console
        if (Load8(player + 1) == 0)
        {
            WriteMemory(player + 8, kConsoleBytes);
            Call(ctx, base, bitstream_write_bits, packet, SignedShort(player + 2), 2u);
            Call(ctx, base, bitstream_write_bits, packet, Load32(player + 4), 2u);
        }
        // Who it is, how they look, and what they chose
        WriteMemory(player + 14, 8);
        Call(ctx, base, bitstream_write_player_properties, packet, player + 24, 0u);
        Call(ctx, base, bitstream_write_player_choices, packet, player + 224, 0u);
    }
    return packet;
})

// Takes the session value "number-32" out of a packet and checks it. A number of 32 bits, such as the start of the random numbers or the
// skulls.
//   In:  r3 the packet
//        r4 the value, filled in here
//   Out: r3 = 1 if the packet was complete and everything in it makes sense
H3_REPLACE_INT(82412240, session_value_number_32_read, {
    const uint32_t packet = ctx.r3.u32, value = ctx.r4.u32;
    GuestFrame frame(ctx, base, 32);
    const uint32_t number = Call(ctx, base, bitstream_read_bits, packet, 32u);
    Store32(value, number);
    // Did the packet end too early?
    return bit_streams::IsBroken(packet) ? 0 : 1;
})

// Packs the session value "language" into a packet for another console. The language of the leading console.
//   In:  r3 the packet
//        r4 the value
H3_REPLACE_INT(824122C0, session_value_language_write, {
    const uint32_t packet = ctx.r3.u32, value = ctx.r4.u32;
    Call(ctx, base, bitstream_write_bits, packet, Load32(value), 4u);
    return packet;
})

// Takes the session value "language" out of a packet and checks it. The language of the leading console.
//   In:  r3 the packet
//        r4 the value, filled in here
//   Out: r3 = 1 if the packet was complete and everything in it makes sense
H3_REPLACE_INT(824122D0, session_value_language_read, {
    const uint32_t packet = ctx.r3.u32, value = ctx.r4.u32;
    GuestFrame frame(ctx, base, 32);
    const uint32_t language = Call(ctx, base, bitstream_read_bits, packet, 4u);
    Store32(value, language);
    // Did the packet end too early?
    return bit_streams::IsBroken(packet) || int32_t(language) < 0 || int32_t(language) >= 12 ? 0 : 1;
})

// Packs the session value "match-version" into a packet for another console. Which version of the game's rules of movement everybody
// must have.
//   In:  r3 the packet
//        r4 the value
H3_REPLACE_INT(82412370, session_value_match_version_write, {
    const uint32_t packet = ctx.r3.u32, value = ctx.r4.u32;
    Call(ctx, base, bitstream_write_bits, packet, Load32(value) + 1, 9u);
    return packet;
})

// Takes the session value "match-version" out of a packet and checks it. Which version of the game's rules of movement everybody must
// have.
//   In:  r3 the packet
//        r4 the value, filled in here
//   Out: r3 = 1 if the packet was complete and everything in it makes sense
H3_REPLACE_INT(82412380, session_value_match_version_read, {
    const uint32_t packet = ctx.r3.u32, value = ctx.r4.u32;
    GuestFrame frame(ctx, base, 32);
    const uint32_t versionAndOne = Call(ctx, base, bitstream_read_bits, packet, 9u);
    Store32(value, versionAndOne - 1);
    // Did the packet end too early?
    return bit_streams::IsBroken(packet) ? 0 : 1;
})

// Packs the session value "number-2" into a packet for another console. A small number of 2 bits, such as how the consoles work together
// in the match.
//   In:  r3 the packet
//        r4 the value
H3_REPLACE_INT(82412408, session_value_number_2_write, {
    const uint32_t packet = ctx.r3.u32, value = ctx.r4.u32;
    Call(ctx, base, bitstream_write_bits, packet, Load32(value), 2u);
    return packet;
})

// Takes the session value "match-protocol" out of a packet and checks it. How the consoles work together in the match: 0 to 2.
//   In:  r3 the packet
//        r4 the value, filled in here
//   Out: r3 = 1 if the packet was complete and everything in it makes sense
H3_REPLACE_INT(82412418, session_value_match_protocol_read, {
    const uint32_t packet = ctx.r3.u32, value = ctx.r4.u32;
    GuestFrame frame(ctx, base, 32);
    // Read it from the message, each number with as many bits as it was written with
    const uint32_t protocol = Call(ctx, base, bitstream_read_bits, packet, 2u);
    Store32(value, protocol);
    if (int32_t(protocol) < 0 || int32_t(protocol) >= 3)
        return 0;
    // Was there enough in the packet?
    return bit_streams::IsBroken(packet) ? 0 : 1;
})

// Packs the session value "number-3" into a packet for another console. A small number of 3 bits or none, such as how hard the campaign
// is.
//   In:  r3 the packet
//        r4 the value
H3_REPLACE_INT(824124C8, session_value_number_3_write, {
    const uint32_t packet = ctx.r3.u32, value = ctx.r4.u32;
    Call(ctx, base, bitstream_write_bits, packet, Load32(value) + 1, 3u);
    return packet;
})

// Takes the session value "difficulty" out of a packet and checks it. How hard the campaign is: 0 to 3, or -1 for none.
//   In:  r3 the packet
//        r4 the value, filled in here
//   Out: r3 = 1 if the packet was complete and everything in it makes sense
H3_REPLACE_INT(824124D8, session_value_difficulty_read, {
    const uint32_t packet = ctx.r3.u32, value = ctx.r4.u32;
    constexpr uint32_t kDifficulties = 4;
    GuestFrame frame(ctx, base, 32);
    // It is written one higher, so that -1 becomes 0
    const uint32_t difficulty = Call(ctx, base, bitstream_read_bits, packet, 3u) - 1;
    Store32(value, difficulty);
    const bool isKnown = difficulty == kNone || difficulty < kDifficulties;
    return isKnown && !bit_streams::IsBroken(packet) ? 1 : 0;
})

// Packs the session value "number-32" into a packet for another console. A number of 32 bits, such as the start of the random numbers or
// the skulls.
//   In:  r3 the packet
//        r4 the value
H3_REPLACE_INT(82412598, session_value_number_32_write, {
    const uint32_t packet = ctx.r3.u32, value = ctx.r4.u32;
    Call(ctx, base, bitstream_write_bits, packet, Load32(value), 32u);
    return packet;
})

// Packs the session value "small-number" into a packet for another console. A small number of 2 bits, such as where the campaign begins.
//   In:  r3 the packet
//        r4 the value
H3_REPLACE_INT(824125A8, session_value_small_number_write, {
    const uint32_t packet = ctx.r3.u32, value = ctx.r4.u32;
    Call(ctx, base, bitstream_write_bits, packet, SignedShort(value), 2u);
    return packet;
})

// Takes the session value "small-number" out of a packet and checks it. A small number of 2 bits, such as where the campaign begins.
//   In:  r3 the packet
//        r4 the value, filled in here
//   Out: r3 = 1 if the packet was complete and everything in it makes sense
H3_REPLACE_INT(824125B8, session_value_small_number_read, {
    const uint32_t packet = ctx.r3.u32, value = ctx.r4.u32;
    GuestFrame frame(ctx, base, 32);
    const uint32_t number = Call(ctx, base, bitstream_read_bits, packet, 2u);
    Store16(value, number);
    // Did the packet end too early?
    return bit_streams::IsBroken(packet) ? 0 : 1;
})

// Packs the session value "flag" into a packet for another console. A yes or no.
//   In:  r3 the packet
//        r4 the value
H3_REPLACE_INT(82412638, session_value_flag_write, {
    const uint32_t packet = ctx.r3.u32, value = ctx.r4.u32;
    Call(ctx, base, bitstream_write_bool, packet, uint32_t(Load8(value)));
    return packet;
})

// Packs the session value "privacy" into a packet for another console. Who may join: friends, everybody, and how many.
//   In:  r3 the packet
//        r4 the value
H3_REPLACE_INT(82412640, session_value_privacy_write, {
    const uint32_t packet = ctx.r3.u32, value = ctx.r4.u32;
    GuestFrame frame(ctx, base, 16);
    // Write it into the message, each number with as many bits as it needs
    Call(ctx, base, bitstream_write_bits, packet, Load32(value), 2u);
    Call(ctx, base, bitstream_write_bits, packet, Load32(value + 4), 2u);
    Call(ctx, base, bitstream_write_bits, packet, Load32(value + 8), 4u);
    Call(ctx, base, bitstream_write_bool, packet, uint32_t(Load8(value + 12)));
    return packet;
})

// Takes the session value "start-mode" out of a packet and checks it. How the match is to be started: 0 to 3.
//   In:  r3 the packet
//        r4 the value, filled in here
//   Out: r3 = 1 if the packet was complete and everything in it makes sense
H3_REPLACE_INT(824127A8, session_value_start_mode_read, {
    const uint32_t packet = ctx.r3.u32, value = ctx.r4.u32;
    GuestFrame frame(ctx, base, 32);
    // Read it from the message, each number with as many bits as it was written with
    const uint32_t startMode = Call(ctx, base, bitstream_read_bits, packet, 2u);
    Store32(value, startMode);
    if (int32_t(startMode) < 0 || int32_t(startMode) >= 4)
        return 0;
    // Was there enough in the packet?
    return bit_streams::IsBroken(packet) ? 0 : 1;
})

// Packs the session value "voice-repeater" into a packet for another console. Which console sends the voices on to the others, or none.
//   In:  r3 the packet
//        r4 the value
H3_REPLACE_INT(82412858, session_value_voice_repeater_write, {
    const uint32_t packet = ctx.r3.u32, value = ctx.r4.u32;
    Call(ctx, base, bitstream_write_bits, packet, Load32(value) + 1, 5u);
    return packet;
})

// Takes the session value "voice-repeater" out of a packet and checks it. Which console sends the voices on to the others: 0 to 15, or
// -1 for none.
//   In:  r3 the packet
//        r4 the value, filled in here
//   Out: r3 = 1 if the packet was complete and everything in it makes sense
H3_REPLACE_INT(82412868, session_value_voice_repeater_read, {
    const uint32_t packet = ctx.r3.u32, value = ctx.r4.u32;
    constexpr uint32_t kMostConsoles = 16;
    GuestFrame frame(ctx, base, 32);
    // It is written one higher, so that -1 becomes 0
    const uint32_t console = Call(ctx, base, bitstream_read_bits, packet, 5u) - 1;
    Store32(value, console);
    const bool isKnown = console == kNone || console < kMostConsoles;
    return isKnown && !bit_streams::IsBroken(packet) ? 1 : 0;
})

// Packs the session value "out-of-step" into a packet for another console. Whether the consoles have got out of step, and whether all
// have been told.
//   In:  r3 the packet
//        r4 the value
H3_REPLACE_INT(82412920, session_value_out_of_step_write, {
    const uint32_t packet = ctx.r3.u32, value = ctx.r4.u32;
    GuestFrame frame(ctx, base, 16);
    Call(ctx, base, bitstream_write_bool, packet, uint32_t(Load8(value)));
    Call(ctx, base, bitstream_write_bool, packet, uint32_t(Load8(value + 1)));
    return packet;
})

// Takes the session value "out-of-step" out of a packet and checks it. Whether the consoles have got out of step, and whether all have
// been told. The second needs the first.
//   In:  r3 the packet
//        r4 the value, filled in here
//   Out: r3 = 1 if the packet was complete and everything in it makes sense
H3_REPLACE_INT(82412958, session_value_out_of_step_read, {
    const uint32_t packet = ctx.r3.u32, value = ctx.r4.u32;
    GuestFrame frame(ctx, base, 16);
    const uint32_t isOutOfStep = Call(ctx, base, bitstream_read_bool, packet);
    Store8(value, isOutOfStep);
    const uint32_t isTold = Call(ctx, base, bitstream_read_bool, packet);
    Store8(value + 1, isTold);
    // Did the packet end too early?
    if (bit_streams::IsBroken(packet))
        return 0;
    // To be told without being out of step makes no sense
    return Load8(value) != 0 || !True(isTold) ? 1 : 0;
})

// Packs the session value "campaign-quit" into a packet for another console. That somebody wants to end the campaign, and who.
//   In:  r3 the packet
//        r4 the value
H3_REPLACE_INT(82412A08, session_value_campaign_quit_write, {
    const uint32_t packet = ctx.r3.u32, value = ctx.r4.u32;
    GuestFrame frame(ctx, base, 16);
    Call(ctx, base, bitstream_write_bits, packet, Load32(value), 2u);
    Call(ctx, base, bitstream_write_bits, packet, Load32(value + 4) + 1, 5u);
    return packet;
})

// Takes the session value "leader-text" out of a packet and checks it. A text of the leading console, up to 63 letters.
//   In:  r3 the packet
//        r4 the value, filled in here
//   Out: r3 = 1 if the packet was complete and everything in it makes sense
H3_REPLACE_INT(82412BF0, session_value_leader_text_read, {
    const uint32_t packet = ctx.r3.u32, value = ctx.r4.u32;
    constexpr uint32_t kMostLetters = 64, kLetterBits = 8;
    GuestFrame frame(ctx, base, 32);
    // One letter after the other, up to a 0
    uint32_t letters = 0;
    for (; letters < kMostLetters; ++letters)
    {
        const uint32_t letter = Call(ctx, base, bitstream_read_bits, packet, kLetterBits);
        Store8(value + letters, letter);
        if (uint8_t(letter) == 0)
            break;
    }
    // A text without an end: the message is bad
    if (letters == kMostLetters)
    {
        Store8(value + kMostLetters - 1, 0);
        Store8(packet + 20, 1);
    }
    return bit_streams::IsBroken(packet) ? 0 : 1;
})

// Takes the session value "flag" out of a packet and checks it. A yes or no.
//   In:  r3 the packet
//        r4 the value, filled in here
//   Out: r3 = 1 if the packet was complete and everything in it makes sense
H3_REPLACE_INT(82412C98, session_value_flag_read, {
    const uint32_t packet = ctx.r3.u32, value = ctx.r4.u32;
    GuestFrame frame(ctx, base, 16);
    const uint32_t flag = Call(ctx, base, bitstream_read_bool, packet);
    Store8(value, flag);
    // Did the packet end too early?
    return bit_streams::IsBroken(packet) ? 0 : 1;
})

// Takes the session value "number-3" out of a packet and checks it. A small number of 3 bits or none, such as which screen everybody
// sees.
//   In:  r3 the packet
//        r4 the value, filled in here
//   Out: r3 = 1 if the packet was complete and everything in it makes sense
H3_REPLACE_INT(82412DC8, session_value_number_3_read, {
    const uint32_t packet = ctx.r3.u32, value = ctx.r4.u32;
    GuestFrame frame(ctx, base, 32);
    const uint32_t numberAndOne = Call(ctx, base, bitstream_read_bits, packet, 3u);
    Store32(value, numberAndOne - 1);
    // Did the packet end too early?
    return bit_streams::IsBroken(packet) ? 0 : 1;
})

// Writes the changed map (made in Forge) into a message, if there is one.
//   In:  r4 stream: the message
//        r5 newValue: +0 whether there is one, +8 the map
H3_REPLACE_INT(82412FF0, shared_changed_map_write, {
    const uint32_t stream = ctx.r4.u32, newValue = ctx.r5.u32;
    GuestFrame frame(ctx, base, 16);
    // Write it into the message, each number with as many bits as it needs
    Call(ctx, base, bitstream_write_bool, stream, uint32_t(Load8(newValue)));
    if (Load8(newValue) == 0)
        return stream;
    return Call(ctx, base, map_variant_write_to_network, newValue + 8, stream);
})

// Reads the changed map (made in Forge) from a message, if there is one.
//   In:  r4 stream: the message
//        r5 newValue: filled in here {(byte) 1 = there is one, .., +8 the map, 57,488 bytes}
//   Out: r3 = 1 if it is good
// (name unconfirmed)
H3_REPLACE_INT(82413040, shared_changed_map_read, {
    const uint32_t stream = ctx.r4.u32, newValue = ctx.r5.u32, map = newValue + 8;
    constexpr uint32_t kMapBytes = 57488;
    GuestFrame frame(ctx, base, 32);
    const uint32_t isThere = Call(ctx, base, bitstream_read_bool, stream);
    Store8(newValue, isThere);
    bool isGood = true;
    if (True(isThere))
        isGood = True(Call(ctx, base, map_variant_read, map, stream));
    else
        Call(ctx, base, memory_fill, map, 0u, kMapBytes);
    return isGood && !bit_streams::IsBroken(stream) ? 1 : 0;
})

// Prepares two changed maps for comparing them byte by byte: bytes that mean nothing become 0.
//   In:  r4 one: the first one
//        r5 other: the second one
H3_REPLACE_INT(82413100, shared_changed_map_prepare_compare, {
    const uint32_t one = ctx.r4.u32, other = ctx.r5.u32;
    Store8(one + 3, 0);
    Store8(one + 2, 0);
    Store8(one + 1, 0);
    return Call(ctx, base, map_variant_clear_what_does_not_count, one + 8, other + 8);
})

// Calls the function at +64 of the list of this shared value.
//   In:  r3 shared: the shared value
H3_REPLACE_INT(82413120, shared_changed_map_call_17, {
    const uint32_t shared = ctx.r3.u32;
    return CallMethod(ctx, base, shared, 64);
})

// Calls the function at +68 of the list of this shared value.
//   In:  r3 shared: the shared value
H3_REPLACE_INT(82413130, shared_changed_map_call_18, {
    const uint32_t shared = ctx.r3.u32;
    return CallMethod(ctx, base, shared, 68);
})

// Writes the rules of the match into a message, if there are any.
//   In:  r4 stream: the message
//        r5 newValue: +0 whether there are any, +4 the rules
H3_REPLACE_INT(824132A8, shared_rules_write, {
    const uint32_t stream = ctx.r4.u32, newValue = ctx.r5.u32;
    GuestFrame frame(ctx, base, 16);
    // Write it into the message, each number with as many bits as it needs
    Call(ctx, base, bitstream_write_bool, stream, uint32_t(Load8(newValue)));
    if (Load8(newValue) == 0)
        return stream;
    return Call(ctx, base, rules_write_to_network, newValue + 4, stream);
})

// Reads the rules of the match from a message, if there are any.
//   In:  r4 stream: the message
//        r5 newValue: filled in here {(byte) 1 = there are some, .., +4 the rules, 612 bytes {which kind of game, ..}}
//   Out: r3 = 1 if they are good
// (name unconfirmed)
H3_REPLACE_INT(824132F8, shared_rules_read, {
    const uint32_t stream = ctx.r4.u32, newValue = ctx.r5.u32, rules = newValue + 4;
    constexpr uint32_t kRulesBytes = 612;
    GuestFrame frame(ctx, base, 32);
    const uint32_t areThere = Call(ctx, base, bitstream_read_bool, stream);
    Store8(newValue, areThere);
    bool isGood = true;
    if (True(areThere))
        isGood = True(Call(ctx, base, game_variant_read, rules, stream)) && Load32(rules) != 0 && True(Call(ctx, base, rules_are_valid, rules));
    else
        Call(ctx, base, memory_fill, rules, 0u, kRulesBytes);
    return isGood && !bit_streams::IsBroken(stream) ? 1 : 0;
})

// Sets the shared settings of the match, if they are possible; only the leading console may do it.
//   In:  r3 shared: the shared value: +24 which consoles have it, +40 flags, +48 two numbers, +56 the settings, 63,504 bytes
//        r4 first: the first number
//        r5 second: the second number
//        r6 settings: the new settings
//   Out: r3 = 1 if they are taken
// (name unconfirmed)
H3_REPLACE_INT(82413400, shared_match_settings_set, {
    const uint32_t shared = ctx.r3.u32, first = ctx.r4.u32, second = ctx.r5.u32, settings = ctx.r6.u32;
    GuestFrame frame(ctx, base, 48);
    const uint32_t isEstablishedHost = Call(ctx, base, session_is_established_host, shared);
    if (!True(isEstablishedHost))
        return 0;
    const uint32_t areValid = Call(ctx, base, game_options_are_valid, settings);
    // Are they possible?
    if (True(areValid))
    {
        // Only if there is anything new
        if ((Load32(shared + 40) & 1) != 0 && Load32(shared + 48) == first && Load32(shared + 52) == second)
        {
            const uint32_t difference = CompareBytes(shared + 56, settings, 63504);
            // They are: tell all consoles
            if (difference != 0)
            {
                // Use them. The lowest bit says that there is a value
                Store32(shared + 48, first);
                Store32(shared + 52, second);
                Call(ctx, base, memory_copy, shared + 56, settings, 0xF810u);
                Store32(shared + 40, Load32(shared + 40) | 1);
                // None of the 16 consoles has the new value yet
                SetToZero(shared + 24, 16);
                CallMethod(ctx, base, shared, 0);
            }
        }
        else
        {
            // The lowest bit says that there is a value
            Store32(shared + 48, first);
            Store32(shared + 52, second);
            Call(ctx, base, memory_copy, shared + 56, settings, 0xF810u);
            Store32(shared + 40, Load32(shared + 40) | 1);
            // None of the 16 consoles has the new value yet
            SetToZero(shared + 24, 16);
            CallMethod(ctx, base, shared, 0);
        }
        return 1;
    }
    // None of the 16 consoles has the new value yet
    SetToZero(shared + 24, 16);
    const uint32_t functions = Load32(shared);
    // Impossible settings: now there are none
    Store32(shared + 40, 0);
    CallIndirect(ctx, base, Load32(functions + 56), shared);
    return 0;
})

// Writes the shared settings of a match into a message, with two numbers in front of them.
//   In:  r4 stream: the message
//        r5 newValue: the two numbers, and the settings at +8
// (name unconfirmed)
H3_REPLACE_INT(82413550, shared_film_settings_write, {
    const uint32_t stream = ctx.r4.u32, newValue = ctx.r5.u32;
    GuestFrame frame(ctx, base, 16);
    Call(ctx, base, bitstream_write_bits, stream, Load32(newValue), 32u);
    Call(ctx, base, bitstream_write_bits, stream, Load32(newValue + 4), 32u);
    return Call(ctx, base, game_options_write, stream, newValue + 8);
})

// Reads the shared settings of a match from a message, with two numbers in front of them.
//   In:  r4 stream: the message
//        r5 newValue: filled in here: the two numbers, and the settings at +8
//   Out: r3 = 1 if they are good
// (name unconfirmed)
H3_REPLACE_INT(824135A0, shared_film_settings_read, {
    const uint32_t stream = ctx.r4.u32, newValue = ctx.r5.u32;
    GuestFrame frame(ctx, base, 32);
    // Read it from the message, each number with as many bits as it was written with
    const uint32_t first = Call(ctx, base, bitstream_read_bits, stream, 32u);
    Store32(newValue, first);
    const uint32_t second = Call(ctx, base, bitstream_read_bits, stream, 32u);
    Store32(newValue + 4, second);
    const uint32_t areRead = Call(ctx, base, game_options_read_from_network, stream, newValue + 8);
    // They were good, and the message was long enough
    if (uint32_t(uint8_t(areRead)) != 0)
    {
        if (!bit_streams::IsBroken(stream))
            return 1;
    }
    return 0;
})

// Prepares two settings of a match for comparing them byte by byte: bytes of the map that mean nothing become 0.
//   In:  r4 one: the first ones
//        r5 other: the second ones
// (name unconfirmed)
H3_REPLACE_INT(82413668, shared_film_settings_prepare_compare, {
    const uint32_t one = ctx.r4.u32, other = ctx.r5.u32;
    return Call(ctx, base, map_variant_clear_what_does_not_count, one + 1176, other + 1176);
})

// Packs the session value "match-number" into a packet for another console. The number that the match has at the online service, 8
// bytes.
//   In:  r3 the packet
//        r4 the value
H3_REPLACE_INT(82413678, session_value_match_number_write, {
    const uint32_t packet = ctx.r3.u32, value = ctx.r4.u32;
    Call(ctx, base, bitstream_write_memory, packet, value, 64u);
    return packet;
})

// Takes the session value "match-number" out of a packet and checks it. The number that the match has at the online service, 8 bytes.
//   In:  r3 the packet
//        r4 the value, filled in here
//   Out: r3 = 1 if the packet was complete and everything in it makes sense
H3_REPLACE_INT(82413680, session_value_match_number_read, {
    const uint32_t packet = ctx.r3.u32, value = ctx.r4.u32;
    GuestFrame frame(ctx, base, 16);
    Call(ctx, base, bitstream_read_raw, packet, value, 64u);
    // Did the packet end too early?
    return bit_streams::IsBroken(packet) ? 0 : 1;
})

// Sets the shared list of the playlists that can be chosen; only the leading console may do it.
//   In:  r3 shared: the shared value: +24 which consoles have it, +40 flags, +44 the value
//        r4 newValue: the new list, 1700 bytes
//   Out: r3 = 1 if this console may do it
// (name unconfirmed)
H3_REPLACE_INT(824139E0, shared_playlists_set_all, {
    const uint32_t shared = ctx.r3.u32, newValue = ctx.r4.u32;
    GuestFrame frame(ctx, base, 32);
    if (!True(Call(ctx, base, session_is_established_host, shared)))
        return 0;
    return shared_values::Set(ctx, base, shared, 44, newValue, 1700);
})

// Packs the session value "wanted-playlist" into a packet for another console. Which playlist the players want.
//   In:  r3 the packet
//        r4 the value
H3_REPLACE_INT(82413F80, session_value_wanted_playlist_write, {
    const uint32_t packet = ctx.r3.u32, value = ctx.r4.u32;
    Call(ctx, base, bitstream_write_bits, packet, uint32_t(Load16(value)), 16u);
    return packet;
})

// Takes the session value "wanted-playlist" out of a packet and checks it. Which playlist the players want.
//   In:  r3 the packet
//        r4 the value, filled in here
//   Out: r3 = 1 if the packet was complete and everything in it makes sense
H3_REPLACE_INT(82413F90, session_value_wanted_playlist_read, {
    const uint32_t packet = ctx.r3.u32, value = ctx.r4.u32;
    GuestFrame frame(ctx, base, 32);
    const uint32_t playlist = Call(ctx, base, bitstream_read_bits, packet, 16u);
    Store16(value, playlist);
    // Did the packet end too early?
    return bit_streams::IsBroken(packet) ? 0 : 1;
})

// Sets the shared description of the playlist that is played; only the leading console may do it.
//   In:  r3 shared: the shared value: +24 which consoles have it, +40 flags, +44 the value
//        r4 newValue: the new description, 76 bytes
//   Out: r3 = 1 if this console may do it
// (name unconfirmed)
H3_REPLACE_INT(82414010, shared_playlist_set_all, {
    const uint32_t shared = ctx.r3.u32, newValue = ctx.r4.u32;
    GuestFrame frame(ctx, base, 32);
    if (!True(Call(ctx, base, session_is_established_host, shared)))
        return 0;
    return shared_values::Set(ctx, base, shared, 44, newValue, 76);
})

// Packs the session value "playlist" into a packet for another console. The playlist that is played: its number, how many players and
// teams, what it demands of them, and its limits.
//   In:  r3 the packet
//        r4 the value
H3_REPLACE_INT(824140E0, session_value_playlist_write, {
    const uint32_t packet = ctx.r3.u32, value = ctx.r4.u32;
    GuestFrame frame(ctx, base, 16);
    // Each number takes only as many bits as it needs
    // +0 the number of the playlist, +2 to +6 how many players and which switches
    Call(ctx, base, bitstream_write_bits, packet, uint32_t(Load16(value)), 16u);
    // Write it into the message, each number with as many bits as it needs
    Call(ctx, base, bitstream_write_bits, packet, uint32_t(Load8(value + 2)), 5u);
    Call(ctx, base, bitstream_write_bool, packet, uint32_t(Load8(value + 3)));
    Call(ctx, base, bitstream_write_bool, packet, uint32_t(Load8(value + 4)));
    Call(ctx, base, bitstream_write_bool, packet, uint32_t(Load8(value + 5)));
    Call(ctx, base, bitstream_write_bits, packet, Load32(value + 40), 10u);
    Call(ctx, base, bitstream_write_bool, packet, uint32_t(Load8(value + 6)));
    // +8 to +36: how long, how good the players have to be, and which rating counts
    Call(ctx, base, bitstream_write_bits, packet, Load32(value + 8), 7u);
    Call(ctx, base, bitstream_write_memory, packet, value + 12, 32u);
    Call(ctx, base, bitstream_write_memory, packet, value + 16, 32u);
    Call(ctx, base, bitstream_write_bits, packet, Load32(value + 20), 30u);
    Call(ctx, base, bitstream_write_bits, packet, Load32(value + 24), 30u);
    Call(ctx, base, bitstream_write_bool, packet, uint32_t(Load8(value + 28)));
    Call(ctx, base, bitstream_write_memory, packet, value + 32, 32u);
    Call(ctx, base, bitstream_write_bits, packet, Load32(value + 36) - 1, 4u);
    // +44 to +72: the limits for teams and guests
    Call(ctx, base, bitstream_write_bits, packet, Load32(value + 44), 7u);
    Call(ctx, base, bitstream_write_bits, packet, Load32(value + 48), 4u);
    Call(ctx, base, bitstream_write_bits, packet, Load32(value + 52), 4u);
    Call(ctx, base, bitstream_write_bits, packet, Load32(value + 56), 4u);
    Call(ctx, base, bitstream_write_bits, packet, Load32(value + 60), 2u);
    Call(ctx, base, bitstream_write_bits, packet, Load32(value + 64), 2u);
    Call(ctx, base, bitstream_write_bits, packet, Load32(value + 68), 2u);
    Call(ctx, base, bitstream_write_bool, packet, uint32_t(Load8(value + 72)));
    return packet;
})

// Takes the session value "search-wish" out of a packet and checks it. What matters most in the search for a match: 0 to 3.
//   In:  r3 the packet
//        r4 the value, filled in here
//   Out: r3 = 1 if the packet was complete and everything in it makes sense
H3_REPLACE_INT(824144D0, session_value_search_wish_read, {
    const uint32_t packet = ctx.r3.u32, value = ctx.r4.u32;
    GuestFrame frame(ctx, base, 16);
    const uint32_t wish = Call(ctx, base, bitstream_read_bits, packet, 2u);
    Store32(value, wish);
    return int32_t(wish) < 0 || int32_t(wish) >= 4 ? 0 : 1;
})

// Packs the session value "search-progress" into a packet for another console. How far the search for a match is. What follows the kind
// depends on it.
//   In:  r3 the packet
//        r4 the value
H3_REPLACE_INT(82414788, session_value_search_progress_write, {
    const uint32_t packet = ctx.r3.u32, value = ctx.r4.u32;
    GuestFrame frame(ctx, base, 16);
    Call(ctx, base, bitstream_write_bits, packet, Load32(value), 3u);
    const uint32_t kind = Load32(value);
    const uint32_t kindBefore = kind - 1;
    switch (kindBefore)
    {
    case 0:
        // 1: looking for other groups
        Call(ctx, base, bitstream_write_bits, packet, Load32(value + 4), 2u);
        Call(ctx, base, bitstream_write_bits, packet, Load32(value + 8), 6u);
        Call(ctx, base, bitstream_write_bits, packet, Load32(value + 12), 6u);
        Call(ctx, base, bitstream_write_bits, packet, Load32(value + 16), 10u);
        Call(ctx, base, bitstream_write_bits, packet, Load32(value + 20), 6u);
        Call(ctx, base, bitstream_write_bits, packet, Load32(value + 24), 6u);
        break;
    case 1:
        // 2: the players are being gathered
        Call(ctx, base, bitstream_write_bits, packet, Load32(value + 4), 10u);
        Call(ctx, base, bitstream_write_bits, packet, Load32(value + 8), 10u);
        Call(ctx, base, bitstream_write_bits, packet, Load32(value + 12), 8u);
        break;
    case 3:
    case 4:
        // 4: the match is being prepared
        if (kindBefore == 3)
        {
            Call(ctx, base, bitstream_write_bits, packet, Load32(value + 4), 3u);
            Call(ctx, base, bitstream_write_bits, packet, Load32(value + 8), 7u);
            Call(ctx, base, bitstream_write_bits, packet, Load32(value + 12), 10u);
            Call(ctx, base, bitstream_write_bits, packet, Load32(value + 16), 5u);
            Call(ctx, base, bitstream_write_bits, packet, Load32(value + 20), 5u);
            Call(ctx, base, bitstream_write_bits, packet, Load32(value + 24), 2u);
            // 5: it is done
            Call(ctx, base, bitstream_write_bool, packet, uint32_t(Load8(value + 28)));
            return packet;
        }
        Call(ctx, base, bitstream_write_bool, packet, uint32_t(Load8(value + 4)));
        Call(ctx, base, bitstream_write_bits, packet, Load32(value + 8), 10u);
        break;
    }
    return packet;
})

// Takes the session value "search-progress" out of a packet and checks it. How far the search for a match is. What follows the kind
// depends on it.
//   In:  r3 the packet
//        r4 the value, filled in here
//   Out: r3 = 1 if the packet was complete and everything in it makes sense
H3_REPLACE_INT(824148E0, session_value_search_progress_read, {
    const uint32_t packet = ctx.r3.u32, value = ctx.r4.u32;
    GuestFrame frame(ctx, base, 32);
    enum : uint32_t { kSearching = 1, kGathering = 2, kPreparing = 4, kDone = 5 };
    const auto Read = [&](uint32_t bits) { return Call(ctx, base, bitstream_read_bits, packet, bits); };
    // {.., +8 how many bytes, .., +20 not 0 = something is wrong, +24 how many bits were read}
    const auto IsWhole = [&] { return int32_t(Load32(packet + 24)) <= int32_t(Load32(packet + 8) * 8) && Load8(packet + 20) == 0; };
    const uint32_t kind = Read(3);
    Store32(value, kind);
    bool isGood = true;
    switch (kind)
    {
    case kSearching:
        // Looking for other groups
        isGood = True(Call(ctx, base, session_value_progress_gathering_read, packet, value + 4));
        break;
    case kGathering:
        // The players are being gathered
        Store32(value + 4, Read(10));
        Store32(value + 8, Read(10));
        Store32(value + 12, Read(8));
        isGood = IsWhole();
        break;
    case kPreparing:
        isGood = True(Call(ctx, base, session_value_progress_preparing_read, packet, value + 4));
        break;
    case kDone:
        Store8(value + 4, Call(ctx, base, bitstream_read_bool, packet));
        Store32(value + 8, Read(10));
        isGood = IsWhole();
        break;
    default:
        break;
    }
    return isGood && IsWhole() ? 1 : 0;
})

// Packs the session value "search-limits" into a packet for another console. How near the found players must be in rank and skill, and
// how many of them are wanted.
//   In:  r3 the packet
//        r4 the value
H3_REPLACE_INT(82414A68, session_value_search_limits_write, {
    const uint32_t packet = ctx.r3.u32, value = ctx.r4.u32;
    GuestFrame frame(ctx, base, 16);
    // Write it into the message, each number with as many bits as it needs
    Call(ctx, base, bitstream_write_bits, packet, Load32(value), 6u);
    Call(ctx, base, bitstream_write_bits, packet, Load32(value + 4), 6u);
    Call(ctx, base, bitstream_write_bits, packet, Load32(value + 8), 6u);
    Call(ctx, base, bitstream_write_bits, packet, Load32(value + 12), 6u);
    Call(ctx, base, bitstream_write_bits, packet, Load32(value + 16) - 1, 4u);
    // Numbers of players from 1 to 16 are sent as 0 to 15
    Call(ctx, base, bitstream_write_bits, packet, Load32(value + 20) - 1, 4u);
    Call(ctx, base, bitstream_write_bool, packet, uint32_t(Load8(value + 24)));
    Call(ctx, base, bitstream_write_bits, packet, Load32(value + 28) - 1, 4u);
    Call(ctx, base, bitstream_write_bits, packet, Load32(value + 32) - 1, 4u);
    return packet;
})

// Packs the session value "machines-to-remove" into a packet for another console. Which consoles are to be sent away, one bit for each.
//   In:  r3 the packet
//        r4 the value
H3_REPLACE_INT(82414D50, session_value_machines_to_remove_write, {
    const uint32_t packet = ctx.r3.u32, value = ctx.r4.u32;
    Call(ctx, base, bitstream_write_bits, packet, Load32(value), 16u);
    return packet;
})

// Takes the session value "machines-to-remove" out of a packet and checks it. Which consoles are to be sent away, one bit for each: not
// none, and not all 16.
//   In:  r3 the packet
//        r4 the value, filled in here
//   Out: r3 = 1 if the packet was complete and everything in it makes sense
H3_REPLACE_INT(82414D60, session_value_machines_to_remove_read, {
    const uint32_t packet = ctx.r3.u32, value = ctx.r4.u32;
    GuestFrame frame(ctx, base, 16);
    const uint32_t machines = Call(ctx, base, bitstream_read_bits, packet, 16u);
    Store32(value, machines);
    if (machines == 0)
        return 0;
    // Not all of them
    const uint32_t count = Call(ctx, base, bit_count, machines);
    if (count < 16)
        return 1;
    return 0;
})

// Sets the shared list of who wants to play another match with the same people; only the leading console may do it.
//   In:  r3 shared: the shared value: +24 which consoles have it, +40 flags, +44 the value
//        r4 newValue: the new list, 1156 bytes
//   Out: r3 = 1 if this console may do it
// (name unconfirmed)
H3_REPLACE_INT(82414DB8, shared_rematch_set_all, {
    const uint32_t shared = ctx.r3.u32, newValue = ctx.r4.u32;
    GuestFrame frame(ctx, base, 32);
    if (!True(Call(ctx, base, session_is_established_host, shared)))
        return 0;
    return shared_values::Set(ctx, base, shared, 44, newValue, 1156);
})

// Tells whether a console's wish to play another match with the same people is possible.
//   In:  r3 wish: the list: one bit for each console, then 72 bytes for each
//   Out: r3 = 1 if it is
// (name unconfirmed)
H3_REPLACE_INT(82414F60, shared_rematch_wish_is_valid, {
    const uint32_t wish = ctx.r3.u32;
    constexpr int kMostConsoles = 16;
    constexpr uint32_t kEntrySize = 72;
    // Exactly one console
    const uint32_t consoles = Load32(wish);
    if (std::popcount(consoles) != 1 || std::countr_zero(consoles) >= kMostConsoles)
        return 0;
    // Does it say yes, with its place (0 to 15) and its number?
    const uint32_t entry = wish + uint32_t(std::countr_zero(consoles)) * kEntrySize;
    const int32_t place = int32_t(Load32(entry + 4));
    return Load8(entry + 12) != 0 && place >= 0 && place < kMostConsoles && Load32(entry + 8) != 0 ? 1 : 0;
})

// Packs the session value "rematch" into a packet for another console. Who wants to play another match with the same people.
//   In:  r3 the packet
//        r4 the value
H3_REPLACE_INT(82415078, session_value_rematch_write, {
    const uint32_t packet = ctx.r3.u32, value = ctx.r4.u32;
    GuestFrame frame(ctx, base, 48);
    // Write it into the message, each number with as many bits as it needs
    Call(ctx, base, bitstream_write_bits, packet, Load32(value), 16u);
    // Only the consoles whose bit is there
    for (uint32_t machine = 0; machine < 16; ++machine)
    {
        const uint32_t entry = value + 12 + machine * 72;
        if ((ShiftBit(machine) & Load32(value)) == 0)
            continue;
        Call(ctx, base, bitstream_write_bits, packet, Load32(entry - 8), 4u);
        Call(ctx, base, bitstream_write_bits, packet, Load32(entry - 4), 16u);
        Call(ctx, base, bitstream_write_bool, packet, uint32_t(Load8(entry)));
        if (Load8(entry) != 0)
            Call(ctx, base, bitstream_write_memory, packet, entry + 1, 480u);
    }
    return packet;
})

// Takes the session value "rematch" out of a packet and checks it. Who wants to play another match with the same people.
//   In:  r3 the packet
//        r4 the value, filled in here
//   Out: r3 = 1 if the packet was complete and everything in it makes sense
H3_REPLACE_INT(82415108, session_value_rematch_read, {
    const uint32_t packet = ctx.r3.u32, value = ctx.r4.u32;
    GuestFrame frame(ctx, base, 48);
    constexpr uint32_t kConsoles = 16, kEntrySize = 72;
    // Read it from the message, each number with as many bits as it was written with
    Store32(value, Call(ctx, base, bitstream_read_bits, packet, kConsoles));
    for (uint32_t i = 0; i < kConsoles; ++i)
    {
        // Only the consoles whose bit is there {its place, +4 its number, +8 (byte) it says yes, +9 more about it, 60 bytes}
        if ((ShiftBit(i) & Load32(value)) == 0)
            continue;
        const uint32_t entry = value + 4 + i * kEntrySize;
        Store32(entry, Call(ctx, base, bitstream_read_bits, packet, 4u));
        Store32(entry + 4, Call(ctx, base, bitstream_read_bits, packet, 16u));
        Store8(entry + 8, Call(ctx, base, bitstream_read_bool, packet));
        if (Load8(entry + 8) != 0)
            Call(ctx, base, bitstream_read_raw, packet, entry + 9, 480u);
    }
    // Was there enough to read {.., +8 how many bytes, .., +20 (byte) it is broken, +24 how many bits were read}?
    const bool isPastEnd = int32_t(Load32(packet + 24)) > int32_t(Load32(packet + 8) << 3);
    return Load8(packet + 20) == 0 && !isPastEnd ? 1 : 0;
})

// Packs the session value "search-message" into a packet for another console. A message to show during the search for a match, about
// whom, and for how long.
//   In:  r3 the packet
//        r4 the value
H3_REPLACE_INT(82415298, session_value_search_message_write, {
    const uint32_t packet = ctx.r3.u32, value = ctx.r4.u32;
    GuestFrame frame(ctx, base, 16);
    // Write it into the message, each number with as many bits as it needs
    Call(ctx, base, bitstream_write_bits, packet, Load32(value), 3u);
    Call(ctx, base, bitstream_write_bits, packet, Load32(value + 4), 4u);
    Call(ctx, base, bitstream_write_bits, packet, Load32(value + 8), 20u);
    return packet;
})

// Takes the session value "search-message" out of a packet and checks it. A message to show during the search for a match: 0 to 4, about
// whom, and for how long.
//   In:  r3 the packet
//        r4 the value, filled in here
//   Out: r3 = 1 if the packet was complete and everything in it makes sense
H3_REPLACE_INT(824152E8, session_value_search_message_read, {
    const uint32_t packet = ctx.r3.u32, value = ctx.r4.u32;
    GuestFrame frame(ctx, base, 32);
    // Read it from the message, each number with as many bits as it was written with
    const uint32_t kind = Call(ctx, base, bitstream_read_bits, packet, 3u);
    Store32(value, kind);
    const uint32_t player = Call(ctx, base, bitstream_read_bits, packet, 4u);
    Store32(value + 4, player);
    const uint32_t time = Call(ctx, base, bitstream_read_bits, packet, 20u);
    const uint32_t kindAgain = Load32(value);
    Store32(value + 8, time);
    // Is there such a message?
    if (int32_t(kindAgain) < 0 || int32_t(kindAgain) >= 5)
        return 0;
    return bit_streams::IsBroken(packet) ? 0 : 1;
})
