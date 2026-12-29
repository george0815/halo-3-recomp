// Reading another console's answer about its game, who is in a match, and the fast part of unpacking (zlib).
//
// They call other functions of the game or change its memory, in the same order as the original.
// H3Native/README.md explains how to read these functions; names are guesses.

#include "cseries/four_numbers.h"
#include "objects/call_helpers.h"
#include "replace.h"

#include <algorithm>
#include <bit>
#include <cmath>
#include <cstdint>

H3_GAME_FUNCTION(820980E8, masked_entry_next);
H3_GAME_FUNCTION(821AB440, utf8_string_to_wide);
H3_GAME_FUNCTION(822209D0, bits_read_text_16);
H3_GAME_FUNCTION(822212E0, bitstream_read_raw);
H3_GAME_FUNCTION(82221648, bitstream_read_bool);
H3_GAME_FUNCTION(82221768, bitstream_read_bits);
H3_GAME_FUNCTION(8239FF30, simulation_view_delete);
H3_GAME_FUNCTION(823C71B0, match_description_is_valid);
H3_GAME_FUNCTION(823C8850, bitstream_read_player_properties);
H3_GAME_FUNCTION(823C8DA8, bitstream_read_player_choices);
H3_GAME_FUNCTION(823C94D8, bitstream_read_match_kind);
H3_GAME_FUNCTION(82422F08, search_answer_read);
H3_GAME_FUNCTION(8258E090, memory_copy);
H3_GAME_FUNCTION(8258E5C0, memory_fill);  // memset

namespace
{
    using namespace h3::native::objects::call_helpers;
    namespace objects = h3::native::objects;
    namespace ppc = h3::native::cseries::ppc;
    using h3::native::Call;
    using h3::native::GuestFrame;
    using objects::Load32;
    using objects::Load8;
    using objects::ShiftBit;
    using h3::native::With;

    // ---- who is in a match ----

    constexpr uint32_t kMostConsoles = 16, kAddressSize = 6;

    // Finds an address among those of the consoles that are there. kNone if it isn't one of them
    uint32_t FindConsole(uint32_t addresses, uint32_t present, uint32_t address)
    {
        for (uint32_t i = 0; i < kMostConsoles; ++i)
            if ((present >> i & 1) != 0 && CompareBytes(addresses + i * kAddressSize, address, kAddressSize) == 0)
                return i;
        return kNone;
    }

    // ---- unpacking (zlib) ----

    enum { kDone = 0, kAtEnd = 1, kWrongData = -3 };
    constexpr uint32_t kMostLetters = 258, kMostInput = 10;                                // for one step
    constexpr uint32_t kLowBits = 0x8273A9B8;                                              // {0, 1, 3, 7, ..}
    constexpr uint32_t kWrongLength = 0x82043FE0, kWrongDistance = 0x82043FFC;             // messages

    struct Unpacker
    {
        // Kinds of entries in the tables. With none of these bits it leads to another entry, or is a letter if it is 0
        enum { kHasMoreBits = 15, kIsNumber = 16, kIsLast = 32, kIsWrong = 64 };

        uint8_t* base;
        uint32_t blocks, stream, lengths, distances, lengthMask, distanceMask;
        uint32_t input = Load32(stream), inputLeft = Load32(stream + 4);
        uint32_t bits = Load32(blocks + 32), bitCount = Load32(blocks + 28);
        uint32_t output = Load32(blocks + 52), room = 0;

        uint32_t LookAt(uint32_t count) const { return bits & Load32(kLowBits + count * 4); }
        void Drop(uint32_t count)
        {
            bits = uint32_t(uint64_t(bits) >> (count & 63));
            bitCount -= count;
        }
        void Need(uint32_t count)
        {
            for (; bitCount < count; bitCount += 8)
            {
                --inputLeft;
                bits |= uint32_t(uint64_t(Load8(input++)) << (bitCount & 63));
            }
        }
        int32_t Wrong(uint32_t message)
        {
            Store32(stream + 24, message);
            return kWrongData;
        }

        // Writes letters that were there before, some way back in the window
        void Repeat(uint32_t length, uint32_t distance)
        {
            const auto CopyLetters = [&](uint32_t from, uint32_t count) {
                do
                    Store8(output++, Load8(from++));
                while (--count != 0);
            };
            const uint32_t window = Load32(blocks + 40);
            room -= length;
            uint32_t from = output - distance;
            if (from < window)
            {
                // It begins at the other end of the window
                const uint32_t end = Load32(blocks + 44);
                do
                    from += end - window;
                while (from < window);
                if (const uint32_t beforeEnd = end - from; length > beforeEnd)
                {
                    CopyLetters(from, beforeEnd);
                    length -= beforeEnd;
                    from = Load32(blocks + 40);
                }
            }
            CopyLetters(from, length);
        }

        // Unpacks a letter, or a length with a distance. Gives kDone, or why it ends
        int32_t Step()
        {
            Need(20);
            uint32_t entry = lengths + (bits & lengthMask) * 8;
            uint32_t kind = 0;
            while (true)
            {
                kind = Load8(entry);
                Drop(Load8(entry + 1));
                if (kind == 0)
                {
                    Store8(output++, Load32(entry + 4));
                    --room;
                    return kDone;
                }
                if ((kind & kIsNumber) != 0)
                    break;
                if ((kind & kIsWrong) != 0)
                    return (kind & kIsLast) != 0 ? int32_t(kAtEnd) : Wrong(kWrongLength);
                entry += (Load32(entry + 4) + LookAt(kind)) * 8;
            }
            const uint32_t length = Load32(entry + 4) + LookAt(kind & kHasMoreBits);
            Drop(kind & kHasMoreBits);

            Need(15);
            entry = distances + (bits & distanceMask) * 8;
            while (true)
            {
                kind = Load8(entry);
                Drop(Load8(entry + 1));
                if ((kind & kIsNumber) != 0)
                    break;
                if ((kind & kIsWrong) != 0)
                    return Wrong(kWrongDistance);
                entry += (Load32(entry + 4) + LookAt(kind)) * 8;
            }
            Need(kind & kHasMoreBits);
            const uint32_t distance = Load32(entry + 4) + LookAt(kind & kHasMoreBits);
            Drop(kind & kHasMoreBits);
            Repeat(length, distance);
            return kDone;
        }

        int32_t Run()
        {
            const uint32_t read = Load32(blocks + 48);
            room = output < read ? read - output - 1 : Load32(blocks + 44) - output;
            int32_t result = kDone;
            do
                result = Step();
            while (result == kDone && room >= kMostLetters && inputLeft >= kMostInput);
            // Whole bytes that weren't used go back
            const uint32_t back = std::min(bitCount >> 3, Load32(stream + 4) - inputLeft);
            input -= back;
            Store32(blocks + 32, bits);
            Store32(blocks + 28, bitCount - back * 8);
            Store32(stream + 4, inputLeft + back);
            Store32(stream + 8, Load32(stream + 8) - Load32(stream) + input);
            Store32(stream, input);
            Store32(blocks + 52, output);
            return result;
        }
    };
}

// Unpacks the answer of another console to the question which games there are: what is played there, by whom, and with which rules.
//   In:  r3 stream: where to read, bit by bit {.., +8 how many bytes it has, .., +20 (byte) something was wrong, +24 how many bits were
//          read}
//        r4 reply: gets it, 4880 bytes; the parts are named in broadcast_reply_write
//   Out: r3 = 1 if the answer is good
H3_REPLACE_INT(823C7DB0, broadcast_reply_read, {
    enum { kGame = 1, kSearch = 2 };                                                              // what is answered
    constexpr uint32_t kRulesName = 0x820456C8, kMapName = 0x820456E4, kFilmName = 0x820456F8;      // names of the parts, for messages
    constexpr uint32_t kPlayers = 320, kPlayerSize = 280, kValueBits = 4808, kValues = 4812;
    const uint32_t stream = ctx.r3.u32, reply = ctx.r4.u32;
    GuestFrame frame(ctx, base, 192 - 80);
    const uint32_t name = frame.Address(0);
    bool isGood = true;
    const auto Read = [&](uint32_t bits) { return Call(ctx, base, bitstream_read_bits, stream, bits); };
    const auto ReadMemory = [&](uint32_t to, uint32_t bits) { Call(ctx, base, bitstream_read_raw, stream, to, bits); };
    const auto ReadWideText = [&](uint32_t part, uint32_t to) { Call(ctx, base, bits_read_text_16, stream, part, to, 16u); };
    // A text with one byte for each letter. If there is no zero at its end, something is wrong
    const auto ReadText = [&](uint32_t to, uint32_t most) {
        for (uint32_t i = 0; i < most; ++i)
        {
            const uint32_t letter = Read(8);
            Store8(to + i, letter);
            if ((letter & 0xFF) == 0)
                return;
        }
        Store8(to + most - 1, 0);
        Store8(stream + 20, 1);
    };

    Call(ctx, base, bitstream_read_match_kind, stream, reply);
    const uint32_t kind = Read(2);
    Store32(reply + 16, kind);
    if (kind == kGame)
    {
        // Its name, the session's number, its key, and the address of the console
        Store8(name, 0);
        Call(ctx, base, memory_fill, name + 1, 0u, 31u);
        Store32(reply + 24, Read(2));
        Store32(reply + 28, Read(2));
        Store32(reply + 32, Read(2));
        ReadText(name, 32);
        Call(ctx, base, utf8_string_to_wide, name, reply + 36, 32u);
        Store16(reply + 100, Read(5));
        ReadMemory(reply + 102, 64);
        ReadMemory(reply + 146, 128);
        ReadMemory(reply + 110, 288);
        for (uint32_t i = 0; i < 4; ++i)
            Store16(reply + 162 + i * 2, Read(5));
        // What kind of game it is and how far it has come
        ReadText(reply + 178, 16);
        Store16(reply + 170, Read(3) - 1);
        Store16(reply + 172, Read(3));
        Store16(reply + 174, Read(2));
        Store16(reply + 176, Read(3));
        Store32(reply + 196, Read(4));
        // The map and its name, and the name of the rules
        ReadWideText(kRulesName, reply + 200);
        Store32(reply + 232, Read(32));
        Store32(reply + 236, Read(3) - 1);
        Store32(reply + 240, Read(32));
        ReadWideText(kMapName, reply + 244);
        ReadWideText(kFilmName, reply + 276);
        // How many players there are and may be
        Store8(reply + 308, Call(ctx, base, bitstream_read_bool, stream));
        Store16(reply + 310, Read(5));
        Store16(reply + 312, Read(16));
        Store16(reply + 314, Read(16));
        constexpr int32_t kMost = 16;
        Store16(reply + 316, Read(5));
        const int32_t asked = Short(reply + 316);
        const int32_t sent = int32_t(Read(5));
        isGood = asked >= 0 && asked <= kMost && sent >= asked && sent <= kMost;
        const int32_t count = std::min(std::max(sent, asked), kMost);
        for (int32_t i = 0; isGood && i < count; ++i)
        {
            const uint32_t player = reply + kPlayers + uint32_t(i) * kPlayerSize;
            ReadMemory(player, 64);
            Call(ctx, base, bitstream_read_player_properties, stream, player + 8, 1u);
            Call(ctx, base, bitstream_read_player_choices, stream, player + 208, 1u);
        }
        // At the end eight values; a bit for each says whether it is there
        Store32(reply + 4800, Read(2));
        Store32(reply + 4804, Read(32));
        Store32(reply + kValueBits, Read(8));
        const uint32_t valuesSent = Read(8);
        for (uint32_t i = 0; i < 8; ++i)
            if ((valuesSent & ShiftBit(i)) != 0)
                if (const uint32_t value = Read(32); (Load32(reply + kValueBits) & ShiftBit(i)) != 0)
                    Store32(reply + kValues + i * 4, value);
    }
    else if (kind == kSearch)
    {
        Call(ctx, base, search_answer_read, stream, reply + 4848);
    }
    // Was there as much as was read, and is all of it allowed?
    if (!isGood || int32_t(Load32(stream + 24)) > int32_t(Load32(stream + 8) << 3) || Load8(stream + 20) != 0)
        return 0;
    return True(Call(ctx, base, match_description_is_valid, reply)) ? 1 : 0;
})

// Notes which consoles are in the session now. The connections to those that aren't any more end, and their players leave the match.
//   In:  r3 watcher: {.., +4 this console's part of the match, .., +16 the session's version that it knows, +20 a second one, .., +28
//          which consoles there are, one bit each, +32 which one is this console, +36 their addresses, 6 bytes each, .., +132 (byte)
//          something is new, .., +5108 (byte) the same}
//        r4 leader: isn't used
//        r5 version: the session's version
//        r6 secondVersion
//        r8 present: one bit for each console
//        r9 the consoles, 280 bytes each {.., +10 the address, ..}
//   Out: r3 = 1 if this console is one of them, or if nothing has changed
H3_REPLACE_INT(823D5CE0, match_watcher_note_consoles, {
    enum { kLeads1 = 4, kLeads2 = 6, kLeads3 = 8 };                // states of this console's part as the leader
    enum { kNumber = 0, kPlayerAddress = 20, kHasLeft = 32, kComesIn = 33 };  // a player of the match
    constexpr uint32_t kPlayers = 148, kPlayerSize = 160, kMostPlayers = 16, kConsoleSize = 280;
    const uint32_t watcher = ctx.r3.u32, version = ctx.r5.u32, secondVersion = ctx.r6.u32, present = ctx.r8.u32, consoles = ctx.r9.u32;
    if (Load32(watcher + 16) == version)
        return 1;
    GuestFrame frame(ctx, base, 288 - 80);
    const uint32_t found = frame.Address(0), search = frame.Address(16), addresses = frame.Address(32);
    for (uint32_t i = 0; i < kMostConsoles * kAddressSize; i += 4)
        Store32(addresses + i, 0);
    for (uint32_t i = 0; i < kMostConsoles; ++i)
        if ((present >> i & 1) != 0)
            for (uint32_t j = 0; j < kAddressSize; ++j)
                Store8(addresses + i * kAddressSize + j, Load8(consoles + i * kConsoleSize + 10 + j));

    // This console itself. It may have another place now
    const uint32_t part = Load32(watcher + 4), own = FindConsole(addresses, present, part + 13);
    if (own == kNone)
        return 0;
    if (own != Load32(part + 20))
        Store32(part + 20, own);
    // The connections to the others: those that are gone end
    Store32(search + 4, 0);
    Store32(search, kNone);
    while (True(Call(ctx, base, masked_entry_next, Load32(watcher + 4), search, found)))
    {
        const uint32_t view = Load32(found), place = FindConsole(addresses, present, view + 24);
        if (place == kNone)
            Call(ctx, base, simulation_view_delete, view);
        else if (place != Load32(view + 32))
            Store32(view + 32, place);
    }
    // And the players of the match. If this console leads it, somebody else takes care of that
    const uint32_t state = Load32(Load32(watcher + 4) + 8);
    if (state != kLeads1 && state != kLeads2 && state != kLeads3)
        for (uint32_t i = 0; i < kMostPlayers; ++i)
        {
            const uint32_t player = Load32(watcher + 4) + kPlayers + i * kPlayerSize;
            if (Load32(player + kNumber) == kNone || Load8(player + kComesIn) == 0)
                continue;
            if (FindConsole(addresses, present, player + kPlayerAddress) != kNone)
                continue;
            Store8(player + kComesIn, 0);
            Store8(player + kHasLeft, 1);
        }
    // Now this is what is known
    Store32(watcher + 16, version);
    Store32(watcher + 20, secondVersion);
    Store32(watcher + 28, present);
    Store32(watcher + 32, Load32(Load32(watcher + 4) + 20));
    Call(ctx, base, memory_copy, watcher + 36, addresses, kMostConsoles * kAddressSize);
    Store8(watcher + 132, 1);
    Store8(watcher + 5108, 1);
    return 1;
})

// Unpacks many letters at once (zlib). It needs at least 10 bytes of packed data and room for 258 letters, and so doesn't have to ask
// each time whether there is enough.
//   In:  r3 lengthBits: how many bits lead into the first table
//        r4 distanceBits: the same for the second one
//        r5 lengths: the table for letters and lengths, 8 bytes for each entry {(byte) its kind, +1 (byte) how many bits it takes, ..,
//          +4 its value}
//        r6 distances: the table for distances
//        r7 blocks: the state {.., +28 how many bits wait, +32 those, .., +40 the window, +44 its end, +48 what was read from it, +52
//          what was written}
//        r8 stream: {the data, +4 how many bytes, +8 how many there were, .., +24 a message}
//   Out: r3 = 0 = go on, 1 = the end, -3 = the data is wrong
H3_REPLACE_INT(8239D148, inflate_fast, {
    const uint32_t lengthMask = Load32(kLowBits + ctx.r3.u32 * 4), distanceMask = Load32(kLowBits + ctx.r4.u32 * 4);
    Unpacker unpacker{base, ctx.r7.u32, ctx.r8.u32, ctx.r5.u32, ctx.r6.u32, lengthMask, distanceMask};
    return uint32_t(unpacker.Run());
})
