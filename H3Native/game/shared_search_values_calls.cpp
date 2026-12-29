// The values that all consoles of a session share: the joining and the search for other players. The host sets them and sends them to
// the others; the others can only send a wish. Every type of value has the same functions, in a list that the value begins with.
//
// They call other functions of the game or change its memory, in the same order as the original.
// H3Native/README.md explains how to read these functions; names are guesses.

#include "game/shared_values.h"
#include "objects/call_helpers.h"
#include "replace.h"

#include <bit>
#include <cmath>
#include <cstdint>

H3_GAME_FUNCTION(82183EF0, crc_checksum_buffer);
H3_GAME_FUNCTION(821CE428, bitstream_initialize);
H3_GAME_FUNCTION(822210E8, bitstream_reset);
H3_GAME_FUNCTION(823FD158, shared_changed_map_clear_pieces);
H3_GAME_FUNCTION(823FD230, shared_film_settings_clear_pieces);
H3_GAME_FUNCTION(8258E5C0, memory_fill);  // memset

namespace
{
    using namespace h3::native::objects::call_helpers;
    namespace objects = h3::native::objects;
    namespace ppc = h3::native::cseries::ppc;
    namespace shared_values = h3::native::shared_values;
    using h3::native::Call;
    using h3::native::GuestFrame;
    using objects::Load32;
    using objects::Load8;

    // Copies the next piece of something that is sent to a console in pieces of 128 bytes.
    //   peer: the console; copy: {which piece, +4 the piece, and with the first one +132 how many pieces, +136 how many bytes, +140 checksum}
    //   sentAt, dataAt, sizeAt: where in the shared value is: which piece each console got last, the data, {how many bytes, +4 checksum, +8 how many
    // pieces}
    uint32_t GetNextPiece(PPCContext& ctx, uint8_t* base, uint32_t shared, uint32_t peer, uint32_t copy, uint32_t sentAt, uint32_t dataAt,
        uint32_t sizeAt)
    {
        constexpr uint32_t kPieceSize = 128;
        const uint32_t bytes = Load32(shared + sizeAt), pieces = Load32(shared + sizeAt + 8);
        if (int32_t(pieces) <= 0 || int32_t(bytes) <= 0)
            return shared;
        const uint32_t piece = Load32(shared + sentAt + peer * 4) + 1;
        Store32(copy, piece);
        // The first piece also tells how much there is in all, and its checksum
        if (piece == 0)
        {
            Store32(copy + 132, pieces);
            Store32(copy + 136, bytes);
            Store32(copy + 140, Load32(shared + sizeAt + 4));
        }
        // All pieces have 128 bytes, only the last one may have fewer
        const uint32_t size = piece == pieces - 1 ? bytes - piece * kPieceSize : kPieceSize;
        return Call(ctx, base, memory_copy, copy + 4, shared + dataAt + piece * kPieceSize, size);
    }
}

// Copies what kind of players the search looks for (36 bytes) out of the session, to be sent to the others.
//   In:  r3 shared: the shared value (+24 which consoles have it, +40 its flags: 1 set, 2 asked for)
//        r5 copy: where the copy goes
H3_REPLACE_INT(823FCC68, shared_search_criteria_get, {
    const uint32_t shared = ctx.r3.u32, copy = ctx.r5.u32;
    // Copy it word by word
    Copy(copy, shared + 44, 36);
    return ctx.r3.u32;
})

// Tells how many bytes the copy of what kind of players the search looks for (36 bytes) needs.
//   Out: r3 = the size
H3_REPLACE_INT(823FCC90, shared_search_criteria_get_size, {
    return 36;
})

// Takes over what kind of players the search looks for (36 bytes) as the host has sent it.
//   In:  r3 shared: the shared value (+24 which consoles have it, +40 its flags: 1 set, 2 asked for)
//        r4 newValue: what has arrived
//   Out: r3 = 1 if it was all right
H3_REPLACE_INT(823FCC98, shared_search_criteria_take, {
    const uint32_t shared = ctx.r3.u32, newValue = ctx.r4.u32;
    // Copy it word by word
    Copy(shared + 44, newValue, 36);
    return 1;
})

// Copies the wish for what kind of players the search looks for (36 bytes) (what this console would like the host to set), to be sent to
// the host.
//   In:  r3 shared: the shared value (+24 which consoles have it, +40 its flags: 1 set, 2 asked for)
//        r5 copy: where the copy goes
H3_REPLACE_INT(823FCCC8, shared_search_criteria_get_wish, {
    const uint32_t shared = ctx.r3.u32, copy = ctx.r5.u32;
    // Copy it word by word
    Copy(copy, shared + 80, 36);
    return ctx.r3.u32;
})

// Sets what kind of players the search looks for (36 bytes). The host does this when somebody has asked for a change; if it is new, all
// other consoles must get it.
//   In:  r3 shared: the shared value (+24 which consoles have it, +40 its flags: 1 set, 2 asked for)
//        r4 newValue
//   Out: r3 = 1 if it was all right
H3_REPLACE_INT(823FCCF0, shared_search_criteria_set, {
    const uint32_t shared = ctx.r3.u32, newValue = ctx.r4.u32;
    constexpr uint32_t kValue = 44, kValueBytes = 36;
    GuestFrame frame(ctx, base, 16);
    if (!shared_values::IsNew(shared, kValue, newValue, kValueBytes))
        return 1;
    // Keep it, and note that no console has it yet. The value's first function hears of the change
    Copy(shared + kValue, newValue, kValueBytes);
    shared_values::NoteNewValue(shared);
    CallMethod(ctx, base, shared, 0);
    return 1;
})

// Empties what kind of players the search looks for (36 bytes) and the wish for it.
//   In:  r3 shared: the shared value (+24 which consoles have it, +40 its flags: 1 set, 2 asked for)
H3_REPLACE_INT(823FCC08, shared_search_criteria_clear, {
    const uint32_t shared = ctx.r3.u32;
    // Empty this part
    SetToZero(shared + 44, 36);
    // Empty this part
    SetToZero(shared + 80, 36);
    return ctx.r3.u32;
})

// Empties the wish for what kind of players the search looks for (36 bytes).
//   In:  r3 shared: the shared value (+24 which consoles have it, +40 its flags: 1 set, 2 asked for)
H3_REPLACE_INT(823FCC48, shared_search_criteria_clear_wish, {
    const uint32_t shared = ctx.r3.u32;
    // Empty this part
    SetToZero(shared + 80, 36);
    return ctx.r3.u32;
})

// Copies what is known about the leader (64 bytes) out of the session, to be sent to the others.
//   In:  r3 shared: the shared value (+24 which consoles have it, +40 its flags: 1 set, 2 asked for)
//        r5 copy: where the copy goes
H3_REPLACE_INT(823FCFD8, shared_leader_get, {
    const uint32_t shared = ctx.r3.u32, copy = ctx.r5.u32;
    return Call(ctx, base, memory_copy, copy, shared + 44, 64u);
})

// Takes over what is known about the leader (64 bytes) as the host has sent it.
//   In:  r3 shared: the shared value (+24 which consoles have it, +40 its flags: 1 set, 2 asked for)
//        r4 newValue: what has arrived
//   Out: r3 = 1 if it was all right
H3_REPLACE_INT(823FCFF0, shared_leader_take, {
    const uint32_t shared = ctx.r3.u32, newValue = ctx.r4.u32;
    GuestFrame frame(ctx, base, 16);
    Call(ctx, base, memory_copy, shared + 44, newValue, 64u);
    return 1;
})

// Copies the wish for what is known about the leader (64 bytes) (what this console would like the host to set), to be sent to the host.
//   In:  r3 shared: the shared value (+24 which consoles have it, +40 its flags: 1 set, 2 asked for)
//        r5 copy: where the copy goes
H3_REPLACE_INT(823FD020, shared_leader_get_wish, {
    const uint32_t shared = ctx.r3.u32, copy = ctx.r5.u32;
    return Call(ctx, base, memory_copy, copy, shared + 108, 64u);
})

// Sets what is known about the leader (64 bytes). The host does this when somebody has asked for a change; if it is new, all other
// consoles must get it.
//   In:  r3 shared: the shared value (+24 which consoles have it, +40 its flags: 1 set, 2 asked for)
//        r4 the new value
//   Out: r3 = 1 if it was all right
H3_REPLACE_INT(823FD038, shared_leader_set, {
    const uint32_t shared = ctx.r3.u32, newValue = ctx.r4.u32;
    GuestFrame frame(ctx, base, 16);
    return shared_values::Set(ctx, base, shared, 44, newValue, 64);
})

// Empties what is known about the leader (64 bytes) and the wish for it.
//   In:  r3 shared: the shared value (+24 which consoles have it, +40 its flags: 1 set, 2 asked for)
H3_REPLACE_INT(823FCF80, shared_leader_clear, {
    const uint32_t shared = ctx.r3.u32;
    GuestFrame frame(ctx, base, 16);
    Call(ctx, base, memory_fill, shared + 44, 0u, 64u);
    const uint32_t place = shared + 108;
    Call(ctx, base, memory_fill, place, 0u, 64u);
    return place;
})

// Empties the wish for what is known about the leader (64 bytes).
//   In:  r3 shared: the shared value (+24 which consoles have it, +40 its flags: 1 set, 2 asked for)
H3_REPLACE_INT(823FCFC8, shared_leader_clear_wish, {
    const uint32_t shared = ctx.r3.u32;
    const uint32_t place = shared + 108;
    Call(ctx, base, memory_fill, place, 0u, 64u);
    return place;
})

// Notes that a console has got one more piece of the rules of the game, sent in pieces of 128 bytes.
//   In:  r3 shared: the shared value (+24 which consoles have it, +40 its flags: 1 set, 2 asked for)
//        r4 peer: the number of the console
H3_REPLACE_INT(823F97E0, shared_rules_note_piece_sent, {
    const uint32_t shared = ctx.r3.u32, peer = ctx.r4.u32;
    const uint32_t peerWord = peer + 319;
    const uint32_t offset = peerWord << 2;
    Store32(offset + shared, Load32(offset + shared) + 1);
    return ctx.r3.u32;
})

// Notes that one more piece of the wish for the rules of the game, sent in pieces of 128 bytes has gone to the host.
//   In:  r3 shared: the shared value (+24 which consoles have it, +40 its flags: 1 set, 2 asked for)
H3_REPLACE_INT(823F97F8, shared_rules_note_wish_piece_sent, {
    const uint32_t shared = ctx.r3.u32;
    Store32(shared + 1340, Load32(shared + 1340) + 1);
    return ctx.r3.u32;
})

// Tells whether a console has got the last piece of the rules of the game, sent in pieces of 128 bytes.
//   In:  r3 shared: the shared value (+24 which consoles have it, +40 its flags: 1 set, 2 asked for)
//        r4 peer: the number of the console
//   Out: r3 = 1 if it has
H3_REPLACE_INT(823F9808, shared_rules_was_sent_whole, {
    const uint32_t shared = ctx.r3.u32, peer = ctx.r4.u32;
    return ((Load32(shared + 7504) - 1 - Load32(((peer + 319) << 2) + shared)) == 0 ? 1u : 0u);
})

// Tells whether the last piece of the wish for the rules of the game, sent in pieces of 128 bytes has gone to the host.
//   In:  r3 shared: the shared value (+24 which consoles have it, +40 its flags: 1 set, 2 asked for)
//   Out: r3 = 1 if it has
H3_REPLACE_INT(823F9830, shared_rules_wish_was_sent_whole, {
    const uint32_t shared = ctx.r3.u32;
    return ((Load32(shared + 13660) - 1 - Load32(shared + 1340)) == 0 ? 1u : 0u);
})

// Tells whether all pieces of the rules of the game, sent in pieces of 128 bytes have arrived here.
//   In:  r3 shared: the shared value (+24 which consoles have it, +40 its flags: 1 set, 2 asked for)
//   Out: r3 = 1 if nothing is missing
H3_REPLACE_INT(823F9D88, shared_rules_is_whole, {
    const uint32_t shared = ctx.r3.u32;
    const uint32_t lastPiece = Load32(shared + 1344);
    if (lastPiece == kNone)
        return 0;
    // How many pieces there are is told with the first one
    const uint32_t pieceCount = Load32(shared + 7504);
    if (pieceCount == kNone)
        return 0;
    if (Load32(shared + 7496) == kNone)
        return 0;
    // Was the last one the end?
    if (lastPiece != (pieceCount - 1))
        return 0;
    return 1;
})

// Copies the rules of the game, sent in pieces of 128 bytes out of the session, to be sent to the others.
//   In:  r3 shared: the shared value (+24 which consoles have it, +40 its flags: 1 set, 2 asked for)
//        r4 peer: the console that it is for
//        r5 copy: where the copy goes
H3_REPLACE_INT(823F9850, shared_rules_get, {
    const uint32_t shared = ctx.r3.u32, peer = ctx.r4.u32, copy = ctx.r5.u32;
    return GetNextPiece(ctx, base, shared, peer, copy, 1276, 1352, 7496);
})

// Tells how many bytes the copy of the rules of the game, sent in pieces of 128 bytes needs.
//   Out: r3 = the size
H3_REPLACE_INT(823FB890, shared_rules_get_size, {
    return 144;
})

// Takes over the rules of the game, sent in pieces of 128 bytes as the host has sent it.
//   In:  r3 shared: the shared value {.., +44 the rules, .., +1344 the number of the last piece, .., +1352 the bytes so far, .., +7496 how
//          many bytes there will be, +7500 their checksum, +7504 how many pieces, .., +13664 how many pieces there may be}
//        r4 newValue: what has arrived {the number of the piece, +4 its bytes, +132, +136, +140 how many pieces, bytes, and the checksum}
//   Out: r3 = 1 if it was all right
H3_REPLACE_INT(823F98D8, shared_rules_take, {
    const uint32_t shared = ctx.r3.u32, newValue = ctx.r4.u32, piece = Load32(newValue);
    constexpr uint32_t kPieceBytes = 128, kMostBytes = 6144, kRulesBytes = 616, kIsRead = 3;
    constexpr uint32_t kLastPiece = 1344, kBytes = 1352, kHowManyBytes = 7496, kChecksum = 7500, kPieces = 7504, kMostPieces = 13664;
    constexpr uint32_t kReadRules = 68;  // a function of the shared value
    GuestFrame frame(ctx, base, 816);
    // Is it the piece that was expected? The first one tells how many there are
    bool isExpected = false;
    if (piece == 0)
    {
        const uint32_t pieces = Load32(newValue + 132), bytes = Load32(newValue + 136);
        isExpected = int32_t(pieces) > 0 && int32_t(pieces) <= int32_t(Load32(shared + kMostPieces)) && int32_t(bytes) > 0
            && bytes <= kMostBytes;
        if (isExpected)
        {
            Store32(shared + kPieces, pieces);
            Store32(shared + kHowManyBytes, bytes);
            Store32(shared + kChecksum, Load32(newValue + 140));
        }
    }
    else
        isExpected = int32_t(piece) > 0 && int32_t(piece) < int32_t(Load32(shared + kPieces)) && piece == Load32(shared + kLastPiece) + 1;

    uint32_t isGood = 0;
    if (isExpected)
    {
        // Put it behind the others
        const bool isLast = piece == Load32(shared + kPieces) - 1;
        const uint32_t before = piece * kPieceBytes, bytes = isLast ? Load32(shared + kHowManyBytes) - before : kPieceBytes;
        Call(ctx, base, memory_copy, shared + kBytes + before, newValue + 4, bytes);
        Store32(shared + kLastPiece, piece);
        if (!isLast)
            return 1;
        // That was the last one. If the checksum is right, unpack the rules, and use them if that works
        if (Call(ctx, base, crc_checksum_buffer, kNone, shared + kBytes, Load32(shared + kHowManyBytes)) == Load32(shared + kChecksum))
        {
            const uint32_t stream = frame.Address(0), rules = frame.Address(160);
            Call(ctx, base, bitstream_initialize, stream, shared + kBytes, Load32(shared + kHowManyBytes));
            // (The original empties the rules more than once)
            Store32(rules + 4, 0);
            Call(ctx, base, memory_fill, rules + 8, 0u, kRulesBytes - 8);
            Call(ctx, base, memory_fill, rules + 8, 0u, kRulesBytes - 8);
            Call(ctx, base, memory_fill, rules, 0u, kRulesBytes);
            Call(ctx, base, bitstream_reset, stream, kIsRead);
            isGood = CallMethod(ctx, base, shared, kReadRules, stream, rules);
            if (True(isGood))
                Call(ctx, base, memory_copy, shared + 44, rules, kRulesBytes);
        }
    }
    // Something was wrong: forget all pieces, so that they are sent again
    if (!True(isGood))
        for (uint32_t at : { kChecksum, kPieces, kHowManyBytes, kLastPiece })
            Store32(shared + at, kNone);
    return isGood;
})

// Copies the wish for the rules of the game, sent in pieces of 128 bytes (what this console would like the host to set), to be sent to
// the host.
//   In:  r3 shared: the shared value (+24 which consoles have it, +40 its flags: 1 set, 2 asked for)
//        r5 copy: where the copy goes
H3_REPLACE_INT(823F9AB0, shared_rules_get_wish, {
    const uint32_t shared = ctx.r3.u32, copy = ctx.r5.u32;
    if (int32_t(Load32(shared + 13660)) <= 0)
        return shared;
    if (int32_t(Load32(shared + 13652)) <= 0)
        return shared;
    const uint32_t lastSent = Load32(shared + 1340);
    const uint32_t piece = lastSent + 1;
    Store32(copy, piece);
    // The first piece also tells how much there is in all, and its checksum
    if (piece == 0)
    {
        Store32(copy + 132, Load32(shared + 13660));
        Store32(copy + 136, Load32(shared + 13652));
        Store32(copy + 140, Load32(shared + 13656));
    }
    const uint32_t pieceNow = Load32(copy);
    // All pieces have 128 bytes, only the last one may have fewer
    uint32_t bytes = 128;
    if (pieceNow == (Load32(shared + 13660) - 1))
    {
        const uint32_t before = pieceNow << 7;
        bytes = Load32(shared + 13652) - before;
    }
    const uint32_t offset = pieceNow << 7;
    return Call(ctx, base, memory_copy, copy + 4, offset + shared + 7508, bytes);
})

// Takes over the rules of the game, which are sent in pieces of 128 bytes. Whoever has them all looks whether they are new.
//   In:  r3 shared: the shared value {the functions, .., +24 which consoles have it, +40 bits: 1 set, 2 asked for, +44 the rules, 616 bytes,
//          .., +1348 the last piece, .., +7508 the pieces, .., +13652 how many bytes, +13656 the checksum, +13660 how many pieces, +13664 how
//          many at most}
//        r4 newValue: {which piece, +4 the piece, +132 how many pieces, +136 how many bytes in all, +140 the checksum}
//   Out: r3 = 1 if it was all right
H3_REPLACE_INT(823F9B30, shared_rules_set, {
    const uint32_t shared = ctx.r3.u32, newValue = ctx.r4.u32;
    constexpr uint32_t kHaveIt = 24, kFlags = 40, kRules = 44, kLastPiece = 1348, kAll = 7508, kBytes = 13652, kChecksum = 13656, kPieces = 13660,
                       kMostPieces = 13664;
    constexpr uint32_t kRulesSize = 616, kPieceSize = 128, kIsSet = 1;
    constexpr uint32_t kUnpack = 76, kIsChanged = 0;  // functions of the shared value
    constexpr uint32_t kRead = 3, kIsOver = 5;       // states of a stream
    GuestFrame frame(ctx, base, 816);
    // Is this piece the one that was expected? The first one tells how many there are, and how many bytes in all
    const uint32_t piece = Load32(newValue);
    bool isNext = false;
    if (piece == 0)
    {
        const int32_t pieces = int32_t(Load32(newValue + 132));
        isNext = pieces > 0 && pieces <= int32_t(Load32(shared + kMostPieces)) && int32_t(Load32(newValue + 136)) > 0;
        if (isNext)
        {
            Store32(shared + kPieces, uint32_t(pieces));
            Store32(shared + kBytes, Load32(newValue + 136));
            Store32(shared + kChecksum, Load32(newValue + 140));
        }
    }
    else
        isNext = int32_t(piece) > 0 && int32_t(piece) < int32_t(Load32(shared + kPieces)) && piece == Load32(shared + kLastPiece) + 1;

    uint32_t isGood = 0;
    if (isNext)
    {
        // Put it behind the others. The last one is as long as what is left
        const uint32_t all = shared + kAll;
        const auto IsLast = [&] { return Load32(newValue) == Load32(shared + kPieces) - 1; };
        Call(ctx, base, memory_copy, all + piece * kPieceSize, newValue + 4, IsLast() ? Load32(shared + kBytes) - piece * kPieceSize : kPieceSize);
        Store32(shared + kLastPiece, Load32(newValue));
        if (!IsLast())
            return 1;
        // That was the last one: is the checksum right?
        if (Call(ctx, base, crc_checksum_buffer, kNone, all, Load32(shared + kBytes)) == Load32(shared + kChecksum))
        {
            // Read the rules out of the bytes, into an empty record. (The original empties it three times)
            const uint32_t stream = frame.Address(0), rules = frame.Address(160);
            Call(ctx, base, bitstream_initialize, stream, all, Load32(shared + kBytes));
            Store32(rules + 4, 0);
            Call(ctx, base, memory_fill, rules + 8, 0u, kRulesSize - 8);
            Call(ctx, base, memory_fill, rules + 8, 0u, kRulesSize - 8);
            Call(ctx, base, memory_fill, rules, 0u, kRulesSize);
            Call(ctx, base, bitstream_reset, stream, kRead);
            isGood = CallMethod(ctx, base, shared, kUnpack, stream, rules);
            Store32(stream + 16, kIsOver);
            // If that worked, and they aren't the ones that are used now: use them. Nobody else has them so far
            if (True(isGood) && (CompareBytes(shared + kRules, rules, kRulesSize) != 0 || (Load32(shared + kFlags) & kIsSet) == 0))
            {
                Call(ctx, base, memory_copy, shared + kRules, rules, kRulesSize);
                Store32(shared + kFlags, Load32(shared + kFlags) | kIsSet);
                SetToZero(shared + kHaveIt, 16);
                CallMethod(ctx, base, shared, kIsChanged);
            }
        }
    }
    if (True(isGood))
        return isGood;
    // Something was wrong: forget all pieces, so that they are sent again
    for (const uint32_t number : { kChecksum, kLastPiece, kPieces, kBytes })
        Store32(shared + number, kNone);
    return isGood;
})

// Notes that a console has nothing of the rules of the game, sent in pieces of 128 bytes yet.
//   In:  r3 shared: the shared value (+24 which consoles have it, +40 its flags: 1 set, 2 asked for)
//        r4 peer: the number of the console
H3_REPLACE_INT(823F9DC8, shared_rules_forget_peer, {
    const uint32_t shared = ctx.r3.u32, peer = ctx.r4.u32;
    Store32(((peer + 319) << 2) + shared, kNone);
    return ctx.r3.u32;
})

// Empties the rules of the game, sent in pieces of 128 bytes and the wish for it.
//   In:  r3 shared: the shared value (+24 which consoles have it, +40 its flags: 1 set, 2 asked for)
H3_REPLACE_INT(823F9DE0, shared_rules_clear, {
    const uint32_t shared = ctx.r3.u32;
    GuestFrame frame(ctx, base, 32);
    // Empty this part
    FillWords(shared + 1276, kNone, 16);
    Store32(shared + 1340, kNone);
    // Begin with everything 0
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
    Call(ctx, base, memory_fill, shared + 44, 0u, 616u);
    const uint32_t place = shared + 660;
    Call(ctx, base, memory_fill, place, 0u, 616u);
    return place;
})

// Empties the wish for the rules of the game. They are sent in pieces of 128 bytes.
//   In:  r3 shared: the shared value (+24 which consoles have it, +40 its flags: 1 set, 2 asked for)
//   Out: r3 = a leftover
H3_REPLACE_INT(823F9E80, shared_rules_clear_wish, {
    const uint32_t shared = ctx.r3.u32;
    constexpr uint32_t kWish = 660, kWishBytes = 616, kPieces = 1276, kPieceCount = 17, kBytes = 6144;
    GuestFrame frame(ctx, base, 32);
    // No piece is there, neither of the rules nor of the wish for them
    FillWords(shared + kPieces, kNone, kPieceCount);
    Call(ctx, base, memory_fill, shared + 1352, 0u, kBytes);
    FillWords(shared + 7496, kNone, 3);
    Call(ctx, base, memory_fill, shared + 7508, 0u, kBytes);
    FillWords(shared + 13652, kNone, 3);
    FillWords(shared + 1344, kNone, 2);
    // If rules are set, the value's first function hears of the change
    if ((Load32(shared + shared_values::kBits) & shared_values::kIsSet) != 0)
        CallMethod(ctx, base, shared, 0);
    // And the wish itself
    Call(ctx, base, memory_fill, shared + kWish, 0u, kWishBytes);
    return shared + kWish;
})

// Notes that a console has got one more piece of the map as somebody has changed it, sent in pieces of 128 bytes.
//   In:  r3 shared: the shared value (+24 which consoles have it, +40 its flags: 1 set, 2 asked for)
//        r4 peer: the number of the console
H3_REPLACE_INT(823FA350, shared_changed_map_note_piece_sent, {
    const uint32_t shared = ctx.r3.u32, peer = ctx.r4.u32;
    const uint32_t peerWord = peer + 0x7058;
    const uint32_t offset = peerWord << 2;
    Store32(offset + shared, Load32(offset + shared) + 1);
    return ctx.r3.u32;
})

// Notes that one more piece of the wish for the map as somebody has changed it, sent in pieces of 128 bytes has gone to the host.
//   In:  r3 shared: the shared value (+24 which consoles have it, +40 its flags: 1 set, 2 asked for)
H3_REPLACE_INT(823FA368, shared_changed_map_note_wish_piece_sent, {
    const uint32_t shared = ctx.r3.u32;
    Store32(shared + 115104, Load32(shared + 115104) + 1);
    return ctx.r3.u32;
})

// Tells whether a console has got the last piece of the map as somebody has changed it, sent in pieces of 128 bytes.
//   In:  r3 shared: the shared value (+24 which consoles have it, +40 its flags: 1 set, 2 asked for)
//        r4 peer: the number of the console
//   Out: r3 = 1 if it has
H3_REPLACE_INT(823FA380, shared_changed_map_was_sent_whole, {
    const uint32_t shared = ctx.r3.u32, peer = ctx.r4.u32;
    return ((Load32(shared + 143796) - 1 - Load32(((peer + 0x7058) << 2) + shared)) == 0 ? 1u : 0u);
})

// Tells whether the last piece of the wish for the map as somebody has changed it, sent in pieces of 128 bytes has gone to the host.
//   In:  r3 shared: the shared value (+24 which consoles have it, +40 its flags: 1 set, 2 asked for)
//   Out: r3 = 1 if it has
H3_REPLACE_INT(823FA3B0, shared_changed_map_wish_was_sent_whole, {
    const uint32_t shared = ctx.r3.u32;
    return ((Load32(shared + 172480) - 1 - Load32(shared + 115104)) == 0 ? 1u : 0u);
})

// Tells whether all pieces of the map as somebody has changed it, sent in pieces of 128 bytes have arrived here.
//   In:  r3 shared: the shared value (+24 which consoles have it, +40 its flags: 1 set, 2 asked for)
//   Out: r3 = 1 if nothing is missing
H3_REPLACE_INT(823FA9B0, shared_changed_map_is_whole, {
    const uint32_t shared = ctx.r3.u32;
    const uint32_t lastPiece = Load32(shared + 115108);
    if (lastPiece == kNone)
        return 0;
    // How many pieces there are is told with the first one
    const uint32_t pieceCount = Load32(shared + 143796);
    if (pieceCount == kNone)
        return 0;
    if (Load32(shared + 143788) == kNone)
        return 0;
    // Was the last one the end?
    if (lastPiece != (pieceCount - 1))
        return 0;
    return 1;
})

// Copies the map as somebody has changed it, sent in pieces of 128 bytes out of the session, to be sent to the others.
//   In:  r3 shared: the shared value (+24 which consoles have it, +40 its flags: 1 set, 2 asked for)
//        r4 peer: the console that it is for
//        r5 copy: where the copy goes
H3_REPLACE_INT(823FA3E0, shared_changed_map_get, {
    const uint32_t shared = ctx.r3.u32, peer = ctx.r4.u32, copy = ctx.r5.u32;
    return GetNextPiece(ctx, base, shared, peer, copy, 115040, 115116, 143788);
})

// Copies the wish for the map as somebody has changed it, sent in pieces of 128 bytes (what this console would like the host to set), to
// be sent to the host.
//   In:  r3 shared: the shared value (+24 which consoles have it, +40 its flags: 1 set, 2 asked for)
//        r5 copy: where the copy goes
H3_REPLACE_INT(823FA688, shared_changed_map_get_wish, {
    const uint32_t shared = ctx.r3.u32, copy = ctx.r5.u32;
    if (int32_t(Load32(shared + 172480)) <= 0)
        return shared;
    if (int32_t(Load32(shared + 172472)) <= 0)
        return shared;
    const uint32_t lastSent = Load32(shared + 115104);
    const uint32_t piece = lastSent + 1;
    Store32(copy, piece);
    // The first piece also tells how much there is in all, and its checksum
    if (piece == 0)
    {
        Store32(copy + 132, Load32(shared + 172480));
        Store32(copy + 136, Load32(shared + 172472));
        Store32(copy + 140, Load32(shared + 172476));
    }
    const uint32_t pieceNow = Load32(copy);
    // All pieces have 128 bytes, only the last one may have fewer
    uint32_t bytes = 128;
    if (pieceNow == (Load32(shared + 172480) - 1))
    {
        const uint32_t before = pieceNow << 7;
        bytes = Load32(shared + 172472) - before;
    }
    const uint32_t offset = pieceNow << 7;
    return Call(ctx, base, memory_copy, copy + 4, offset + shared + 0x231B8, bytes);
})

// Notes that a console has nothing of the map as somebody has changed it, sent in pieces of 128 bytes yet.
//   In:  r3 shared: the shared value (+24 which consoles have it, +40 its flags: 1 set, 2 asked for)
//        r4 peer: the number of the console
H3_REPLACE_INT(823FAA08, shared_changed_map_forget_peer, {
    const uint32_t shared = ctx.r3.u32, peer = ctx.r4.u32;
    Store32(((peer + 0x7058) << 2) + shared, kNone);
    return ctx.r3.u32;
})

// Empties the map as somebody has changed it, sent in pieces of 128 bytes and the wish for it.
//   In:  r3 shared: the shared value (+24 which consoles have it, +40 its flags: 1 set, 2 asked for)
H3_REPLACE_INT(823FAA20, shared_changed_map_clear, {
    const uint32_t shared = ctx.r3.u32;
    GuestFrame frame(ctx, base, 16);
    Call(ctx, base, shared_changed_map_clear_pieces, shared);
    // Begin with everything 0
    Call(ctx, base, memory_fill, shared + 48, 0u, 0xE098u);
    const uint32_t place = shared + 0xE0C8;
    Call(ctx, base, memory_fill, place, 0u, 0xE098u);
    return place;
})

// Empties the wish for the map as somebody has changed it, sent in pieces of 128 bytes.
//   In:  r3 shared: the shared value (+24 which consoles have it, +40 its flags: 1 set, 2 asked for)
H3_REPLACE_INT(823FAA78, shared_changed_map_clear_wish, {
    const uint32_t shared = ctx.r3.u32;
    GuestFrame frame(ctx, base, 16);
    Call(ctx, base, shared_changed_map_clear_pieces, shared);
    if ((Load32(shared + 40) & 1) != 0)
        // Its first function hears of the change
        CallMethod(ctx, base, shared, 0);
    const uint32_t place = shared + 0xE0C8;
    Call(ctx, base, memory_fill, place, 0u, 0xE098u);
    return place;
})

// Copies the map as somebody has changed it, sent as a whole out of the session, to be sent to the others.
//   In:  r3 shared: the shared value (+24 which consoles have it, +40 its flags: 1 set, 2 asked for)
//        r5 copy: where the copy goes
H3_REPLACE_INT(823FAB50, shared_whole_map_get, {
    const uint32_t shared = ctx.r3.u32, copy = ctx.r5.u32;
    return Call(ctx, base, memory_copy, copy, shared + 48, 0xE098u);
})

// Tells how many bytes the copy of the map as somebody has changed it, sent as a whole needs.
//   Out: r3 = the size
H3_REPLACE_INT(823FABB8, shared_whole_map_get_size, {
    return 0xE098;
})

// Takes over the map as somebody has changed it, sent as a whole as the host has sent it.
//   In:  r3 shared: the shared value (+24 which consoles have it, +40 its flags: 1 set, 2 asked for)
//        r4 newValue: what has arrived
//   Out: r3 = 1 if it was all right
H3_REPLACE_INT(823FAB68, shared_whole_map_take, {
    const uint32_t shared = ctx.r3.u32, newValue = ctx.r4.u32;
    GuestFrame frame(ctx, base, 16);
    Call(ctx, base, memory_copy, shared + 48, newValue, 0xE098u);
    return 1;
})

// Copies the wish for the map as somebody has changed it, sent as a whole (what this console would like the host to set), to be sent to
// the host.
//   In:  r3 shared: the shared value (+24 which consoles have it, +40 its flags: 1 set, 2 asked for)
//        r5 copy: where the copy goes
H3_REPLACE_INT(823FAB98, shared_whole_map_get_wish, {
    const uint32_t shared = ctx.r3.u32, copy = ctx.r5.u32;
    return Call(ctx, base, memory_copy, copy, shared + 0xE0C8, 0xE098u);
})

// Sets the map as somebody has changed it, sent as a whole. The host does this when somebody has asked for a change; if it is new, all
// other consoles must get it.
//   In:  r3 shared: the shared value (+24 which consoles have it, +40 its flags: 1 set, 2 asked for)
//        r4 the new value
//   Out: r3 = 1 if it was all right
H3_REPLACE_INT(823FABC8, shared_whole_map_set, {
    const uint32_t shared = ctx.r3.u32, newValue = ctx.r4.u32;
    GuestFrame frame(ctx, base, 16);
    return shared_values::Set(ctx, base, shared, 48, newValue, 57496);
})

// Empties the map as somebody has changed it, sent as a whole and the wish for it.
//   In:  r3 shared: the shared value (+24 which consoles have it, +40 its flags: 1 set, 2 asked for)
H3_REPLACE_INT(823FAAE0, shared_whole_map_clear, {
    const uint32_t shared = ctx.r3.u32;
    GuestFrame frame(ctx, base, 16);
    Call(ctx, base, memory_fill, shared + 48, 0u, 0xE098u);
    const uint32_t place = shared + 0xE0C8;
    Call(ctx, base, memory_fill, place, 0u, 0xE098u);
    return place;
})

// Empties the wish for the map as somebody has changed it, sent as a whole.
//   In:  r3 shared: the shared value (+24 which consoles have it, +40 its flags: 1 set, 2 asked for)
H3_REPLACE_INT(823FAB38, shared_whole_map_clear_wish, {
    const uint32_t shared = ctx.r3.u32;
    const uint32_t place = shared + 0xE0C8;
    Call(ctx, base, memory_fill, place, 0u, 0xE098u);
    return place;
})

// Copies the settings of the game that a film shows, sent as a whole out of the session, to be sent to the others.
//   In:  r3 shared: the shared value (+24 which consoles have it, +40 its flags: 1 set, 2 asked for)
//        r5 copy: where the copy goes
H3_REPLACE_INT(823FBCC0, shared_whole_film_settings_get, {
    const uint32_t shared = ctx.r3.u32, copy = ctx.r5.u32;
    return Call(ctx, base, memory_copy, copy, shared + 48, 0xF818u);
})

// Tells how many bytes the copy of the settings of the game that a film shows, sent as a whole needs.
//   Out: r3 = the size
H3_REPLACE_INT(823FBD28, shared_whole_film_settings_get_size, {
    return 0xF818;
})

// Takes over the settings of the game that a film shows, sent as a whole as the host has sent it.
//   In:  r3 shared: the shared value (+24 which consoles have it, +40 its flags: 1 set, 2 asked for)
//        r4 newValue: what has arrived
//   Out: r3 = 1 if it was all right
H3_REPLACE_INT(823FBCD8, shared_whole_film_settings_take, {
    const uint32_t shared = ctx.r3.u32, newValue = ctx.r4.u32;
    GuestFrame frame(ctx, base, 16);
    Call(ctx, base, memory_copy, shared + 48, newValue, 0xF818u);
    return 1;
})

// Copies the wish for the settings of the game that a film shows, sent as a whole (what this console would like the host to set), to be
// sent to the host.
//   In:  r3 shared: the shared value (+24 which consoles have it, +40 its flags: 1 set, 2 asked for)
//        r5 copy: where the copy goes
H3_REPLACE_INT(823FBD08, shared_whole_film_settings_get_wish, {
    const uint32_t shared = ctx.r3.u32, copy = ctx.r5.u32;
    return Call(ctx, base, memory_copy, copy, shared + 0xF848, 0xF818u);
})

// Sets the settings of the game that a film shows, sent as a whole. The host does this when somebody has asked for a change; if it is
// new, all other consoles must get it.
//   In:  r3 shared: the shared value (+24 which consoles have it, +40 its flags: 1 set, 2 asked for)
//        r4 the new value
//   Out: r3 = 1 if it was all right
H3_REPLACE_INT(823FBD38, shared_whole_film_settings_set, {
    const uint32_t shared = ctx.r3.u32, newValue = ctx.r4.u32;
    GuestFrame frame(ctx, base, 16);
    return shared_values::Set(ctx, base, shared, 48, newValue, 63512);
})

// Empties the settings of the game that a film shows, sent as a whole and the wish for it.
//   In:  r3 shared: the shared value (+24 which consoles have it, +40 its flags: 1 set, 2 asked for)
H3_REPLACE_INT(823FBC50, shared_whole_film_settings_clear, {
    const uint32_t shared = ctx.r3.u32;
    GuestFrame frame(ctx, base, 16);
    Call(ctx, base, memory_fill, shared + 48, 0u, 0xF818u);
    const uint32_t place = shared + 0xF848;
    Call(ctx, base, memory_fill, place, 0u, 0xF818u);
    return place;
})

// Empties the wish for the settings of the game that a film shows, sent as a whole.
//   In:  r3 shared: the shared value (+24 which consoles have it, +40 its flags: 1 set, 2 asked for)
H3_REPLACE_INT(823FBCA8, shared_whole_film_settings_clear_wish, {
    const uint32_t shared = ctx.r3.u32;
    const uint32_t place = shared + 0xF848;
    Call(ctx, base, memory_fill, place, 0u, 0xF818u);
    return place;
})

// Notes that a console has got one more piece of the settings of the game that a film shows, sent in pieces of 128 bytes.
//   In:  r3 shared: the shared value (+24 which consoles have it, +40 its flags: 1 set, 2 asked for)
//        r4 peer: the number of the console
H3_REPLACE_INT(823FB4B8, shared_film_settings_note_piece_sent, {
    const uint32_t shared = ctx.r3.u32, peer = ctx.r4.u32;
    const uint32_t peerWord = peer + 0x7C18;
    const uint32_t offset = peerWord << 2;
    Store32(offset + shared, Load32(offset + shared) + 1);
    return ctx.r3.u32;
})

// Notes that one more piece of the wish for the settings of the game that a film shows, sent in pieces of 128 bytes has gone to the
// host.
//   In:  r3 shared: the shared value (+24 which consoles have it, +40 its flags: 1 set, 2 asked for)
H3_REPLACE_INT(823FB4D0, shared_film_settings_note_wish_piece_sent, {
    const uint32_t shared = ctx.r3.u32;
    Store32(shared + 127136, Load32(shared + 127136) + 1);
    return ctx.r3.u32;
})

// Tells whether a console has got the last piece of the settings of the game that a film shows, sent in pieces of 128 bytes.
//   In:  r3 shared: the shared value (+24 which consoles have it, +40 its flags: 1 set, 2 asked for)
//        r4 peer: the number of the console
//   Out: r3 = 1 if it has
H3_REPLACE_INT(823FB4E8, shared_film_settings_was_sent_whole, {
    const uint32_t shared = ctx.r3.u32, peer = ctx.r4.u32;
    return ((Load32(shared + 161972) - 1 - Load32(((peer + 0x7C18) << 2) + shared)) == 0 ? 1u : 0u);
})

// Tells whether the last piece of the wish for the settings of the game that a film shows, sent in pieces of 128 bytes has gone to the
// host.
//   In:  r3 shared: the shared value (+24 which consoles have it, +40 its flags: 1 set, 2 asked for)
//   Out: r3 = 1 if it has
H3_REPLACE_INT(823FB518, shared_film_settings_wish_was_sent_whole, {
    const uint32_t shared = ctx.r3.u32;
    return ((Load32(shared + 196800) - 1 - Load32(shared + 127136)) == 0 ? 1u : 0u);
})

// Tells whether all pieces of the settings of the game that a film shows, sent in pieces of 128 bytes have arrived here.
//   In:  r3 shared: the shared value (+24 which consoles have it, +40 its flags: 1 set, 2 asked for)
//   Out: r3 = 1 if nothing is missing
H3_REPLACE_INT(823FBB20, shared_film_settings_is_whole, {
    const uint32_t shared = ctx.r3.u32;
    const uint32_t lastPiece = Load32(shared + 127140);
    if (lastPiece == kNone)
        return 0;
    // How many pieces there are is told with the first one
    const uint32_t pieceCount = Load32(shared + 161972);
    if (pieceCount == kNone)
        return 0;
    if (Load32(shared + 161964) == kNone)
        return 0;
    // Was the last one the end?
    if (lastPiece != (pieceCount - 1))
        return 0;
    return 1;
})

// Copies the settings of the game that a film shows, sent in pieces of 128 bytes out of the session, to be sent to the others.
//   In:  r3 shared: the shared value (+24 which consoles have it, +40 its flags: 1 set, 2 asked for)
//        r4 peer: the console that it is for
//        r5 copy: where the copy goes
H3_REPLACE_INT(823FB548, shared_film_settings_get, {
    const uint32_t shared = ctx.r3.u32, peer = ctx.r4.u32, copy = ctx.r5.u32;
    return GetNextPiece(ctx, base, shared, peer, copy, 127072, 127148, 161964);
})

// Copies the wish for the settings of the game that a film shows, sent in pieces of 128 bytes (what this console would like the host to
// set), to be sent to the host.
//   In:  r3 shared: the shared value (+24 which consoles have it, +40 its flags: 1 set, 2 asked for)
//        r5 copy: where the copy goes
H3_REPLACE_INT(823FB7F0, shared_film_settings_get_wish, {
    const uint32_t shared = ctx.r3.u32, copy = ctx.r5.u32;
    if (int32_t(Load32(shared + 196800)) <= 0)
        return shared;
    if (int32_t(Load32(shared + 196792)) <= 0)
        return shared;
    const uint32_t lastSent = Load32(shared + 127136);
    const uint32_t piece = lastSent + 1;
    Store32(copy, piece);
    // The first piece also tells how much there is in all, and its checksum
    if (piece == 0)
    {
        Store32(copy + 132, Load32(shared + 196800));
        Store32(copy + 136, Load32(shared + 196792));
        Store32(copy + 140, Load32(shared + 196796));
    }
    const uint32_t pieceNow = Load32(copy);
    // All pieces have 128 bytes, only the last one may have fewer
    uint32_t bytes = 128;
    if (pieceNow == (Load32(shared + 196800) - 1))
    {
        const uint32_t before = pieceNow << 7;
        bytes = Load32(shared + 196792) - before;
    }
    const uint32_t offset = pieceNow << 7;
    return Call(ctx, base, memory_copy, copy + 4, offset + shared + 0x278B8, bytes);
})

// Notes that a console has nothing of the settings of the game that a film shows, sent in pieces of 128 bytes yet.
//   In:  r3 shared: the shared value (+24 which consoles have it, +40 its flags: 1 set, 2 asked for)
//        r4 peer: the number of the console
H3_REPLACE_INT(823FBB78, shared_film_settings_forget_peer, {
    const uint32_t shared = ctx.r3.u32, peer = ctx.r4.u32;
    Store32(((peer + 0x7C18) << 2) + shared, kNone);
    return ctx.r3.u32;
})

// Empties the settings of the game that a film shows, sent in pieces of 128 bytes and the wish for it.
//   In:  r3 shared: the shared value (+24 which consoles have it, +40 its flags: 1 set, 2 asked for)
H3_REPLACE_INT(823FBB90, shared_film_settings_clear, {
    const uint32_t shared = ctx.r3.u32;
    GuestFrame frame(ctx, base, 16);
    Call(ctx, base, shared_film_settings_clear_pieces, shared);
    // Begin with everything 0
    Call(ctx, base, memory_fill, shared + 48, 0u, 0xF818u);
    const uint32_t place = shared + 0xF848;
    Call(ctx, base, memory_fill, place, 0u, 0xF818u);
    return place;
})

// Empties the wish for the settings of the game that a film shows, sent in pieces of 128 bytes.
//   In:  r3 shared: the shared value (+24 which consoles have it, +40 its flags: 1 set, 2 asked for)
H3_REPLACE_INT(823FBBE8, shared_film_settings_clear_wish, {
    const uint32_t shared = ctx.r3.u32;
    GuestFrame frame(ctx, base, 16);
    Call(ctx, base, shared_film_settings_clear_pieces, shared);
    if ((Load32(shared + 40) & 1) != 0)
        // Its first function hears of the change
        CallMethod(ctx, base, shared, 0);
    const uint32_t place = shared + 0xF848;
    Call(ctx, base, memory_fill, place, 0u, 0xF818u);
    return place;
})
