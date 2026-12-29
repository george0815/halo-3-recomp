// The part of the shared match state that all kinds of games have, events of the game rules that are told to the other consoles, and the
// search for other players.
//
// They call other functions of the game or change its memory, in the same order as the original.
// H3Native/README.md explains how to read these functions; names are guesses.

#include "cseries/whole_numbers.h"
#include "game/change_writer.h"
#include "game/game_state_layout.h"
#include "game/match_engine.h"
#include "game/network_clock.h"
#include "objects/call_helpers.h"
#include "replace.h"
#include "types/variables_matches.h"
#include "types/variables_network.h"

#include <bit>
#include <cmath>
#include <cstdint>

H3_GAME_FUNCTION(82080608, system_milliseconds);
H3_GAME_FUNCTION(82082070, csstrncpy);
H3_GAME_FUNCTION(821858B8, text_print_limited);
H3_GAME_FUNCTION(8219A6C0, text_append);
H3_GAME_FUNCTION(8220C798, player_throw_out);
H3_GAME_FUNCTION(82221398, bitstream_write_bool);
H3_GAME_FUNCTION(82221480, bitstream_write_bits);
H3_GAME_FUNCTION(82221648, bitstream_read_bool);
H3_GAME_FUNCTION(82221768, bitstream_read_bits);
H3_GAME_FUNCTION(8224B220, report_matchmaking_send);
H3_GAME_FUNCTION(8229F760, engine_get_shared_kind);
H3_GAME_FUNCTION(8229F8C0, engine_state_apply);
H3_GAME_FUNCTION(8229FEC0, game_event_take);
H3_GAME_FUNCTION(8239EAC0, list16_initialize);
H3_GAME_FUNCTION(823A0E00, network_get_local_address);
H3_GAME_FUNCTION(823A0FD8, network_addresses_are_same_console);
H3_GAME_FUNCTION(823CAC90, bit_vector16_first_set_4524);
H3_GAME_FUNCTION(823CACE0, bit_vector16_next_set_4524);
H3_GAME_FUNCTION(823D2988, session_search_get_state);
H3_GAME_FUNCTION(823D2BB8, session_search_translate_results);
H3_GAME_FUNCTION(82402F68, found_games_mark_bad);
H3_GAME_FUNCTION(82402FD8, found_games_note_wait);
H3_GAME_FUNCTION(82403198, found_games_initialize);
H3_GAME_FUNCTION(824032D8, found_games_get_state);
H3_GAME_FUNCTION(82403378, found_games_get_description);
H3_GAME_FUNCTION(82403518, found_games_stop_queries);
H3_GAME_FUNCTION(82403600, found_games_add);
H3_GAME_FUNCTION(8243F1A0, game_search_set_wishes);
H3_GAME_FUNCTION(8243F4F8, game_search_check_connections);
H3_GAME_FUNCTION(8243FA38, game_search_note_failure);
H3_GAME_FUNCTION(82446E88, change_writer_begin);
H3_GAME_FUNCTION(8258E090, memory_copy);
H3_GAME_FUNCTION(8258E5C0, memory_fill);  // memset
H3_GAME_FUNCTION(825A0108, XUserSetPropertyEx);

namespace
{
    using namespace h3::native::objects::call_helpers;
    using h3::native::game::EngineOfMatch;
    using namespace h3::native::cseries::whole_numbers;
    using namespace h3::native::vars;
    namespace objects = h3::native::objects;
    namespace tls = h3::native::game::tls;  // the list of each thread: where the parts of the game's state are
    namespace ppc = h3::native::cseries::ppc;
    using h3::native::game::Now;
    using h3::native::Call;
    using h3::native::GuestFrame;
    using h3::native::game::change_writer::WriteValue;
    using objects::Load16;
    using objects::Load32;
    using objects::Load8;
    using objects::ShiftBit;
    using objects::Single;
    using objects::TlsSlot;

    // Where the addresses of some of the game's tables are in the thread's list

    // Places in the game's memory
    constexpr uint32_t kWorthOfRequest = 0x82022510;  // 0.8
    constexpr uint32_t kThousand = 0x820336F0;  // 1000.0
    constexpr uint32_t kStatisticNumbers = 0x8273A5B8;  // the number of each statistic on the server
    constexpr uint32_t kStatisticResults = 0x8281BE78;
    constexpr uint32_t kStatisticFirst = 0x8281BE80;
    constexpr uint32_t kStatisticSecond = 0x8281BE88;
}

// Fills in what all consoles share about the game that is played, as it is at the beginning.
//   In:  r3 kind: the functions of its kind
//        r4 second: this and the others are only handed on
//        r5 third
//        r6 fourth
//        r7 fifth
//   Out: r3 = 1 if this kind of game is the one that is played
// (name unconfirmed)
H3_REPLACE_INT(8243B710, match_shared_begin_state, {
    const uint32_t kind = ctx.r3.u32, second = ctx.r4.u32, third = ctx.r5.u32, fourth = ctx.r6.u32, fifth = ctx.r7.u32;
    GuestFrame frame(ctx, base, 64);
    // Is this kind of game the one that is played at the moment? If not, there is nothing to fill in
    const uint32_t kindPlayed = Call(ctx, base, engine_get_shared_kind, kind, second, third, fourth, fifth);
    const uint32_t kindMeant = CallMethod(ctx, base, kind, 0);
    if (kindMeant != kindPlayed)
        return 0;
    // The rules of the present game, one of ten (flag, slayer, oddball, ...)
    const uint32_t game = EngineOfMatch(ctx);
    // The game that is played fills it in
    CallMethod(ctx, base, game, 264, third, fourth, fifth);
    return 1;
})

// Takes over what another console says about the game that is played.
//   In:  r3 kind: the functions of its kind
//        r5 changes: which values are new
//        r6 size: how many bytes the state has
//        r7 state: the values
//   Out: r3 = 1 if it worked
// (name unconfirmed)
H3_REPLACE_INT(8243B7C8, match_shared_take_changes, {
    const uint32_t kind = ctx.r3.u32, changes = ctx.r5.u32, size = ctx.r6.u32, state = ctx.r7.u32;
    GuestFrame frame(ctx, base, 64);
    const uint32_t mayBeDone = CallMethod(ctx, base, kind, 32);
    if (!True(mayBeDone))
        return 0;
    // Do both play the same kind of game?
    const uint32_t kindPlayed = Call(ctx, base, engine_get_shared_kind, mayBeDone);
    const uint32_t kindMeant = CallMethod(ctx, base, kind, 0);
    if (kindMeant == kindPlayed)
        return Call(ctx, base, engine_state_apply, changes, size, state);
    return 0;
})

// Notes what stands for the shared values about the game that is played.
//   In:  r3 kind: the functions of its kind
//        r4 part: what stands for them
//   Out: r3 = 1 if this kind of game is the one that is played
// (name unconfirmed)
H3_REPLACE_INT(8243B850, match_shared_change_owner, {
    const uint32_t kind = ctx.r3.u32, part = ctx.r4.u32;
    GuestFrame frame(ctx, base, 48);
    const uint32_t mayBeDone = CallMethod(ctx, base, kind, 32);
    if (!True(mayBeDone))
        return 0;
    const uint32_t kindPlayed = Call(ctx, base, engine_get_shared_kind, mayBeDone);
    const uint32_t kindMeant = CallMethod(ctx, base, kind, 0);
    // Is it the game that is played?
    if (kindMeant == kindPlayed)
    {
        Store32(TlsSlot(ctx, tls::kGameEngineGlobals) + 44, part);
        return 1;
    }
    return 0;
})

// Another console has made the shared values about the game that is played: notes what stands for them, and takes over the first ones.
//   In:  r3 kind: the functions of its kind
//        r4 part: what stands for them
//        r5 only handed on
//        r6 fourth
//        r7 changes: which values are there
//        r8 size: how many bytes the state has
//        r9 state: the values
//   Out: r3 = always 1
// (name unconfirmed)
H3_REPLACE_INT(8243B940, match_shared_make, {
    const uint32_t kind = ctx.r3.u32, part = ctx.r4.u32, third = ctx.r5.u32, fourth = ctx.r6.u32, changes = ctx.r7.u32, size = ctx.r8.u32;
    const uint32_t state = ctx.r9.u32;
    GuestFrame frame(ctx, base, 48);
    // Call the general function first; then its kind sets the values to what they are at the beginning
    Call(ctx, base, engine_get_shared_kind, kind, part, third, fourth, changes, size);
    CallMethod(ctx, base, kind, 0);
    Store32(TlsSlot(ctx, tls::kGameEngineGlobals) + 44, part);
    // Take over the first values
    if (changes != 0)
        Call(ctx, base, engine_state_apply, changes, size, state);
    return 1;
})

// The shared values about the game that is played are gone: nothing stands for them any more.
//   In:  r3 kind: the functions of its kind
//   Out: r3 = 1 if that was possible
H3_REPLACE_INT(8243B9B0, match_shared_delete, {
    const uint32_t kind = ctx.r3.u32;
    GuestFrame frame(ctx, base, 16);
    const uint32_t mayBeDone = CallMethod(ctx, base, kind, 32);
    if (True(mayBeDone))
    {
        Store32(TlsSlot(ctx, tls::kGameEngineGlobals) + 44, kNone);
        return 1;
    }
    return 0;
})

// Tells how many bits the smallest of the changed values takes in a packet that all kinds of games have.
//   In:  r3 changesAt: which values have changed, one bit for each
// (name unconfirmed)
H3_REPLACE_INT(8243BA28, match_shared_common_get_fewest_bits, {
    const uint32_t changesAt = ctx.r3.u32;
    const uint32_t changes = Load32(changesAt);
    // At first a number that is larger than all others
    uint32_t fewest = 0x7FFFFFFF;
    // Each value has its own size
    if ((changes & 1) != 0)
        fewest = 75;
    if ((changes & 2) != 0 && int32_t(fewest) > 64)
        fewest = 64;
    if ((changes & 4) != 0 && int32_t(fewest) > 9)
        fewest = 9;
    if ((changes & 8) != 0 && int32_t(fewest) > 7)
        fewest = 7;
    if ((changes & 0x10) != 0 && int32_t(fewest) > 11)
        fewest = 11;
    if ((changes & 0x20) != 0 && int32_t(fewest) > 22)
        return 22;
    if (fewest != 0x7FFFFFFF)
        return fewest;
    return 0;
})

// Writes as a text which of the values that all kinds of games have were changed.
//   In:  r3 changesAt: which values have changed, one bit for each
//        r5 text: where the text goes, room for 1024 letters
// (name unconfirmed)
H3_REPLACE_INT(8243BAD8, match_shared_common_print_changes, {
    const uint32_t changesAt = ctx.r3.u32, text = ctx.r5.u32;
    GuestFrame frame(ctx, base, 32);
    constexpr uint32_t kEmptyText = 0x820009C0, kRoom = 1024, kCount = 6;
    // The words "team-mapping:", "shared-team-lives:", "current-state:", "game-finished:", "current-round:" and "round-timer:"
    constexpr uint32_t kWords[kCount] = { 0x82049B40, 0x82049B50, 0x82049B64, 0x82049B74, 0x82049B84, 0x82049B94 };
    const uint32_t changes = Load32(changesAt);
    Call(ctx, base, csstrncpy, text, kEmptyText, kRoom);
    Store8(text + kRoom - 1, 0);
    // One word for each value that has changed
    uint32_t result = text;
    for (uint32_t i = 0; i < kCount; ++i)
        if ((changes >> i & 1) != 0)
            result = Call(ctx, base, text_append, text, kWords[i], kRoom);
    return result;
})

// Writes the changed values that all kinds of games have into a packet, each with a bit in front of it.
//   In:  r3 changes: which values have changed, one bit for each
//        r4 writtenAt: the ones that were written are added here
//        r5 state: the values {(2 bytes) which teams there are, one bit each, +2 (2 bytes) which marks of teams are given away, +4, +6, +8
//          (2 bytes each), +10 for each mark: whose it is (2 bytes), +28 for each team: how many lives it has left (byte), +36 (byte) at
//          which point the match is, +37 (byte) 1 = it is over, +38 (2 bytes) which round, +40 (2 bytes) how much time that has left}
//        r6 stream: the packet
//        r7 bitsToKeep: how many bits the rest of the packet needs
//   Out: r3 = 1 if there was room
H3_REPLACE_INT(8243BBE8, match_shared_common_write_state, {
    const uint32_t changes = ctx.r3.u32, writtenAt = ctx.r4.u32, state = ctx.r5.u32, stream = ctx.r6.u32, bitsToKeep = ctx.r7.u32;
    constexpr uint32_t kTextTeamMappingExists = 0x82049BA4, kTextSharedTeamLivesExists = 0x82049BB8, kTextCurrentStateExists = 0x82049BD4,
        kTextGameFinishedExists = 0x82049BEC, kTextCurrentRoundExists = 0x82049C04, kTextRoundTimerExists = 0x82049C1C;
    constexpr uint32_t kValues = 6, kMarks = 9, kTeams = 8;
    GuestFrame frame(ctx, base, 112);
    const uint32_t writer = frame.Address(0);  // {.., +20 what was written, one bit for each value}
    Store32(writer, 0);
    if (!True(Call(ctx, base, change_writer_begin, writer, stream, bitsToKeep, 0u, kValues, changes)))
        return 0;
    const auto Write = [&](uint32_t value, uint32_t bits) { Call(ctx, base, bitstream_write_bits, stream, value, bits); };
    // Which teams take part, and which number each of them has
    WriteValue(ctx, base, writer, 0, kTextTeamMappingExists, [&] {
        Write(Load16(state), 8);
        Write(Load16(state + 2), 9);
        for (uint32_t offset = 4; offset < 10; offset += 2)
            Write(Load16(state + offset), 8);
        for (uint32_t mark = 0; mark < kMarks; ++mark)
            if ((ShiftBit(mark) & uint32_t(Load16(state + 2))) != 0)
                Write(SignedShort(state + 10 + mark * 2) + 1, 4);
    });
    // How many lives each team has left
    WriteValue(ctx, base, writer, 1, kTextSharedTeamLivesExists, [&] {
        for (uint32_t team = 0; team < kTeams; ++team)
            Write(Load8(state + 28 + team), 8);
    });
    // At which point the match is, and whether it is over
    WriteValue(ctx, base, writer, 2, kTextCurrentStateExists, [&] { Write(Load8(state + 36), 3); });
    WriteValue(ctx, base, writer, 3, kTextGameFinishedExists, [&] {
        Call(ctx, base, bitstream_write_bool, stream, Load8(state + 37) != 0 ? 1u : 0u);
    });
    // Which round it is, and how much time it has left (1 more, so that -1 becomes 0)
    WriteValue(ctx, base, writer, 4, kTextCurrentRoundExists, [&] { Write(SignedShort(state + 38), 5); });
    WriteValue(ctx, base, writer, 5, kTextRoundTimerExists, [&] { Write(SignedShort(state + 40) + 1, 16); });
    Store32(writtenAt, Load32(writtenAt) | Load32(writer + 20));
    return 1;
})

// Reads the changed values that all kinds of games have from a packet, each with a bit in front of it.
//   In:  r3 changesAt: the ones that were in the packet are added here
//        r4 state: filled in here
//        r5 stream: the packet
//   Out: r3 = 1 if everything in it makes sense
H3_REPLACE_INT(8243BE48, match_shared_common_read_state, {
    const uint32_t changesAt = ctx.r3.u32, state = ctx.r4.u32, stream = ctx.r5.u32;
    GuestFrame frame(ctx, base, 80);
    constexpr uint32_t kTeams = 8, kNumbers = 9;
    enum : uint32_t { kTeamNumbers = 1, kLives = 2, kPointOfMatch = 4, kIsOver = 8, kRound = 16, kTimeLeft = 32 };  // bits: what has changed
    uint32_t changes = 0;
    const auto Read = [&](uint32_t bits) { return Call(ctx, base, bitstream_read_bits, stream, bits); };
    // Is this value in the packet?
    const auto Has = [&](uint32_t value) {
        const bool has = True(Call(ctx, base, bitstream_read_bool, stream));
        changes |= has ? value : 0;
        return has;
    };
    bool isGood = true;
    if (Has(kTeamNumbers))
    {
        // Five groups of teams, one bit for each team. The second one says which numbers are given away
        for (uint32_t i = 0; i < 5; ++i)
            Store16(state + i * 2, Read(i == 1 ? kNumbers : kTeams));
        for (uint32_t number = 0; number < kNumbers; ++number)
        {
            // To which team does the number belong, 0 to 7? One was added, so that 0 can stand for none
            const uint32_t teamAt = state + 10 + number * 2;
            if ((Load16(state + 2) & ShiftBit(number)) == 0)
            {
                Store16(teamAt, kNone);
                continue;
            }
            const uint32_t team = Signed16(Read(4) - 1);
            Store16(teamAt, team);
            isGood = isGood && team < kTeams;
        }
    }
    if (Has(kLives))  // how many lives each team has left
        for (uint32_t team = 0; team < kTeams; ++team)
            Store8(state + 28 + team, Read(8));
    if (Has(kPointOfMatch))
        Store8(state + 36, Read(3));
    if (Has(kIsOver))
        Store8(state + 37, Call(ctx, base, bitstream_read_bool, stream));
    if (Has(kRound))
        Store16(state + 38, Read(5));
    if (Has(kTimeLeft))
        Store16(state + 40, Read(16) - 1);
    Store32(changesAt, Load32(changesAt) | changes);
    return isGood ? 1 : 0;
})

// Gives the number 40. Several lists of functions use it, for sizes and the like.
H3_REPLACE_INT(8243C060, number_get_40, {
    return 40;
})

// Tells whether a console knows all players that an event of the game rules names.
//   In:  r4 the event, +24 its bytes
//        r5 the console, +8 one bit for each player that it knows
//   Out: r3 = 1 if it does
// (name unconfirmed)
H3_REPLACE_INT(8243C068, engine_event_may_be_sent, {
    const uint32_t event = ctx.r4.u32, console = ctx.r5.u32;
    const uint32_t bytes = Load32(event + 24);
    const uint32_t player = Load32(bytes + 12);
    uint32_t answer = 1;
    // The one who did it
    if (player != kNone)
        answer = ((ShiftBit(player) & Load32(console + 8)) != 0 ? 1u : 0u);
    const uint32_t otherPlayer = Load32(bytes + 16);
    // The one it was done to
    if (otherPlayer != kNone)
    {
        answer = !True(answer) || (ShiftBit(otherPlayer) & Load32(console + 8)) == 0 ? 0u : 1u;
    }
    const uint32_t thirdPlayer = Load32(bytes + 24);
    if (thirdPlayer == kNone)
        return answer;
    return !True(answer) || (ShiftBit(thirdPlayer) & Load32(console + 8)) == 0 ? 0 : 1;
})

// Tells how many bits an event of the game rules needs at least in a packet, see engine_event_write.
//   In:  r4 change: what is to be sent {.., +24 the event}
//   Out: r3 = how many bits
// (name unconfirmed)
H3_REPLACE_INT(8243C110, engine_event_get_fewest_bits, {
    const uint32_t event = Load32(ctx.r4.u32 + 24);
    // What is always there, and 4 bits more for one kind. (That kind is found by another number than in engine_event_write)
    constexpr uint32_t kKindWithMore = 9, kAlways = 22;
    uint32_t bits = Load32(event + 4) == kKindWithMore ? kAlways + 4 : kAlways;
    // (Two of these need 5 bits, but the original counts 4 for each)
    for (uint32_t at : { 12u, 16u, 20u, 24u, 28u })
        if (Load32(event + at) != kNone)
            bits += 4;
    if (const uint32_t number = Load32(event + 32); number != 0)
        bits += number == 1 ? 1 : 33;
    return bits;
})

// Tells how much an event of the game rules matters to a console: 1 if one of its own players is named, else 0.
//   In:  r4 the event, +24 its bytes
//        r5 the console, +12 how many players it has, +16 the players
// (name unconfirmed)
H3_REPLACE_DOUBLE(8243C1D0, engine_event_get_worth, {
    const uint32_t event = ctx.r4.u32, console = ctx.r5.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    const uint32_t playerCount = Load32(console + 12);
    const uint32_t bytes = Load32(event + 24);
    // One of its players after the other
    const double zero = Real(kZero);
    if (int32_t(playerCount) <= 0)
        return zero;
    // +16 the player who did it, +24 a third one who is named in it
    const uint32_t player = Load32(bytes + 16);
    for (uint32_t playerIndex = 0; int32_t(playerIndex) < int32_t(playerCount); ++playerIndex)
    {
        const uint32_t ownPlayer = console + 16 + playerIndex * 36;
        const uint32_t ownNow = Load32(ownPlayer);
        if (ownNow == player)
            return Real(kOne);
        if (ownNow == Load32(bytes + 24))
            return Real(kOne);
    }
    return zero;
})

// Writes the name of this kind of event as a text.
//   In:  r7 size: how much room there is
//        r8 text: where it goes
H3_REPLACE_INT(8243C230, engine_event_print, {
    constexpr uint32_t kTextGameEngine = 0x82049C30;
    const uint32_t size = ctx.r7.u32, text = ctx.r8.u32;
    GuestFrame frame(ctx, base, 64);
    return Call(ctx, base, text_print_limited, text, size, kTextGameEngine);
})

// Writes an event of the game rules into a packet: something that the rules say to the players.
//   In:  r5 event: the event {three numbers, +12 who did it, +16 to whom, +20, +24, +28 more about it, each -1 if there is none, +32 a
//          number, +36 (2 bytes) only for kind 9}
//        r6 stream: the packet
//   Out: r3 = the packet
// (name unconfirmed)
H3_REPLACE_INT(8243C260, engine_event_write, {
    const uint32_t event = ctx.r5.u32, stream = ctx.r6.u32;
    constexpr uint32_t kKindWithMore = 9;
    GuestFrame frame(ctx, base, 16);
    const auto WriteBits = [&](uint32_t value, uint32_t bits) { Call(ctx, base, bitstream_write_bits, stream, value, bits); };
    const auto WriteBool = [&](bool value) { Call(ctx, base, bitstream_write_bool, stream, value ? 1u : 0u); };
    WriteBits(Load32(event), 4);
    WriteBits(Load32(event + 4), 6);
    WriteBits(Load32(event + 8), 6);
    // A bit in front of each says that there is none
    constexpr uint32_t kOptional[][2] = { { 12, 4 }, { 16, 4 }, { 20, 5 }, { 24, 4 }, { 28, 5 } };  // {where, how many bits}
    for (const auto& [at, bits] : kOptional)
    {
        WriteBool(Load32(event + at) == kNone);
        if (const uint32_t value = Load32(event + at); value != kNone)
            WriteBits(value, bits);
    }
    // The number: one bit if it is 0, two if it is 1
    WriteBool(Load32(event + 32) == 0);
    if (const uint32_t number = Load32(event + 32); number != 0)
    {
        WriteBool(number == 1);
        if (const uint32_t largeNumber = Load32(event + 32); largeNumber != 1)
            WriteBits(largeNumber, 32);
    }
    if (Load32(event) == kKindWithMore)
        WriteBits(SignedShort(event + 36) + 1, 4);
    return stream;
})

// Reads the bytes of this kind of event from a packet: something that the game rules say to the players.
//   In:  r5 event: the bytes of the event, filled in here {what kind of game, +4 what has happened, +8 who hears it, +12 the player, +16
//          the other player, +20 to +28 which place, team and the like, +32 a number, +36 (2 bytes) a team}
//        r6 stream: the packet
//   Out: r3 = 1
// (name unconfirmed)
H3_REPLACE_INT(8243C3D8, engine_event_read, {
    const uint32_t event = ctx.r5.u32, stream = ctx.r6.u32;
    constexpr uint32_t kKindWithTeam = 9;
    GuestFrame frame(ctx, base, 32);
    const auto Read = [&](uint32_t bits) { return Call(ctx, base, bitstream_read_bits, stream, bits); };
    const auto IsSet = [&] { return True(Call(ctx, base, bitstream_read_bool, stream)); };
    Store32(event, Read(4));
    Store32(event + 4, Read(6));
    Store32(event + 8, Read(6));
    // Each of these has a bit in front of it: 1 = there is none
    struct Value { uint32_t at, bits; };
    constexpr Value kMayMiss[] = { { 12, 4 }, { 16, 4 }, { 20, 5 }, { 24, 4 }, { 28, 5 } };
    for (const Value& value : kMayMiss)
    {
        Store32(event + value.at, kNone);
        if (!IsSet())
            Store32(event + value.at, Read(value.bits));
    }
    // The number is mostly small: one bit if it is 0, two if it is 1
    Store32(event + 32, 0);
    if (!IsSet())
    {
        Store32(event + 32, 1);
        if (!IsSet())
            Store32(event + 32, Read(32));
    }
    Store16(event + 36, Load32(event) == kKindWithTeam ? Read(4) - 1 : 0);
    return 1;
})

// Another console says that something happened in the game rules: shows it to the players here, if the players in it are known.
//   In:  r7 the event, 40 bytes {.., +12 who did it, +16 to whom, .., +24 a third player, ..}, each player as a number, or -1
//   Out: r3 = 1 if all players in it are known
// (name unconfirmed)
H3_REPLACE_INT(8243C578, engine_event_apply, {
    const uint32_t event = ctx.r7.u32;
    constexpr uint32_t kEventBytes = 40;
    GuestFrame frame(ctx, base, 64);
    const uint32_t copy = frame.Address(0);
    Copy(copy, event, kEventBytes);
    for (uint32_t at : { 12u, 16u, 24u })
    {
        const uint32_t player = Load32(event + at), players = TlsSlot(ctx, kPlayers);
        if (player == kNone)
            continue;
        // {.., +36 how large an entry is, .., +56 how many there are, .., +68 the entries}
        if (int32_t(player) < 0 || int32_t(player) >= int32_t(Load32(players + 56)))
            return 0;
        // The copy gets the full handle: how often the place in the table was used in the upper half. 0 = nobody has this place now
        const uint32_t round = SignedShort(Load32(players + 68) + player * Load32(players + 36));
        if (round == 0)
            return 0;
        Store32(copy + at, round << 16 | player);
    }
    Call(ctx, base, game_event_take, copy, 1u);
    return 1;
})

// Tells how much the wish to throw a player out matters: a lot.
H3_REPLACE_DOUBLE(8243C710, boot_request_get_worth, {
    ppc::FlushModeOff flushModeOff(ctx);
    return Real(kWorthOfRequest);
})

// Writes the name of this kind of event as a text.
//   In:  r7 size: how much room there is
//        r8 text: where it goes
H3_REPLACE_INT(8243C720, boot_request_print, {
    constexpr uint32_t kTextGameEngineRequestBootPlayer = 0x82049C3C;
    const uint32_t size = ctx.r7.u32, text = ctx.r8.u32;
    GuestFrame frame(ctx, base, 64);
    return Call(ctx, base, text_print_limited, text, size, kTextGameEngineRequestBootPlayer);
})

// Writes the bytes of this kind of event into a packet: a player wants to throw another one out.
//   In:  r5 event: the bytes of the event
//        r6 stream: the packet
H3_REPLACE_INT(8243C750, boot_request_write, {
    const uint32_t event = ctx.r5.u32, stream = ctx.r6.u32;
    GuestFrame frame(ctx, base, 16);
    Call(ctx, base, bitstream_write_bits, stream, Load32(event), 4u);
    Call(ctx, base, bitstream_write_bits, stream, Load32(event + 4), 4u);
    return stream;
})

// Reads the bytes of this kind of event from a packet: a player wants to throw another one out.
//   In:  r5 event: the bytes of the event, filled in here
//        r6 stream: the packet
H3_REPLACE_INT(8243C798, boot_request_read, {
    const uint32_t event = ctx.r5.u32, stream = ctx.r6.u32;
    GuestFrame frame(ctx, base, 32);
    // Read it from the message, each number with as many bits as it was written with
    const uint32_t player = Call(ctx, base, bitstream_read_bits, stream, 4u);
    Store32(event, player);
    const uint32_t otherPlayer = Call(ctx, base, bitstream_read_bits, stream, 4u);
    Store32(event + 4, otherPlayer);
    return 1;
})

// A player at another console wants to throw out a friend who has killed them: does that, if both are there.
//   In:  r7 request: +0 the player to throw out, +4 the one who wants it
//   Out: r3 = 1 if both are there
// (name unconfirmed)
H3_REPLACE_INT(8243C7F8, boot_request_apply, {
    const uint32_t request = ctx.r7.u32;
    GuestFrame frame(ctx, base, 16);
    const uint32_t player = Load32(request);
    // The one to throw out
    if (player == kNone)
        return 0;
    if (int32_t(player) < 0)
        return 0;
    if (int32_t(player) >= int32_t(Load32(TlsSlot(ctx, kPlayers) + 56)))
        return 0;
    const uint32_t round = SignedShort(Load32(TlsSlot(ctx, kPlayers) + 36) * player + Load32(TlsSlot(ctx, kPlayers) + 68));
    if (round == 0)
        return 0;
    const uint32_t askingPlayer = Load32(request + 4);
    // The one who wants it
    if (askingPlayer == kNone)
        return 0;
    if (int32_t(askingPlayer) < 0)
        return 0;
    if (int32_t(askingPlayer) >= int32_t(Load32(TlsSlot(ctx, kPlayers) + 56)))
        return 0;
    if (Load16(Load32(TlsSlot(ctx, kPlayers) + 36) * askingPlayer + Load32(TlsSlot(ctx, kPlayers) + 68)) == 0)
        return 0;
    Call(ctx, base, player_throw_out, (round << 16) | player);
    return 1;
})

// Sets up a counter that measures how much is sent in a second, in ten parts.
//   In:  r3 the counter, 212 bytes
//        r4 period: how long it measures, in milliseconds
// (name unconfirmed)
H3_REPLACE_INT(8243C8B0, rate_counter_initialize, {
    const uint32_t counter = ctx.r3.u32, period = ctx.r4.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 32);
    Store32(counter + 28, period);
    Store64(counter, 0);
    Store64(counter + 8, 0);
    Store32(counter + 16, 0);
    // How long each part is, and what one of its bytes makes in a second
    const double thousand = Real(kThousand);
    Store32(counter + 32, uint32_t(int32_t(period) / 20));
    StoreFloat(counter + 36, Single(thousand / ToReal(period)));
    // All parts are empty
    Store32(counter + 20, 0);
    Store32(counter + 24, 0);
    Store32(counter + 40, 0);
    const uint32_t parts = counter + 44;
    Call(ctx, base, memory_fill, parts, 0u, 160u);
    Store32(counter + 204, 0);
    Store32(counter + 208, 0);
    return parts;
})

// Empties a list of amounts with their times: every entry is 0, from now.
//   In:  r3 window: the list {how many entries, +4 which is next, +8 the entries {when, +4 how much}, .., +264 the sum, +268 how long it
//          covers}
//   Out: r3 = now, in milliseconds
// (name unconfirmed)
H3_REPLACE_INT(8243CBF0, time_window_clear, {
    const uint32_t window = ctx.r3.u32;
    GuestFrame frame(ctx, base, 16);
    const uint32_t now = Now(ctx, base);  // (the game can hold this clock)
    for (uint32_t i = 0; int32_t(i) < int32_t(Load32(window)); ++i)
    {
        Store32(window + 8 + i * 8, now);
        Store32(window + 12 + i * 8, 0);
    }
    for (uint32_t at : { 4u, 264u, 268u })
        Store32(window + at, 0);
    return now;
})

// Writes a new amount into a list of amounts with their times, instead of the oldest one, and keeps the sum right.
//   In:  r3 window: the list {how many entries, +4 which one is next, +8 the entries {the time, the amount}, .., +264 the sum, +268 how
//          long it covers}
//        r4 amount
//   Out: r3 = what time it is
// (name unconfirmed)
H3_REPLACE_INT(8243CC78, time_window_add, {
    const uint32_t window = ctx.r3.u32, amount = ctx.r4.u32;
    constexpr uint32_t kEntryBytes = 8;
    GuestFrame frame(ctx, base, 32);
    const uint32_t now = Now(ctx, base);
    // The oldest one goes out of the sum
    const uint32_t next = Load32(window + 4), entry = window + 8 + next * kEntryBytes, sum = Load32(window + 264);
    Store32(window + 268, now - Load32(entry));
    Store32(window + 264, sum - Load32(entry + 4));
    Store32(entry, now);
    Store32(entry + 4, amount);
    Store32(window + 264, Load32(window + 264) + amount);
    // Behind the last entry comes the first one again
    Store32(window + 4, Remainder(next + 1, Load32(window)));
    return now;
})

// Empties the state of a gathering of players, and writes the address of this console into it.
//   In:  r3 state
// (name unconfirmed)
H3_REPLACE_INT(8243CD30, gathering_state_clear, {
    const uint32_t state = ctx.r3.u32;
    GuestFrame frame(ctx, base, 64);
    Store8(state, 0);
    // Begin with everything 0
    Call(ctx, base, memory_fill, state + 8, 0u, 0x9870u);
    const uint32_t localAddress = Call(ctx, base, network_get_local_address, frame.Address(0));
    if (!True(localAddress))
        return localAddress;
    // The address of this console
    const uint32_t addressPart = Load32(frame.Address(4));
    const uint32_t port = Load16(frame.Address(8));
    Store32(state + 160, Load32(frame.Address(0)));
    Store32(state + 164, addressPart);
    Store16(state + 168, port);
    return Call(ctx, base, memory_copy, state + 170, frame.Address(16), 20u);
})

// Fills in the state of a gathering of players from the session.
//   In:  r3 state: +0 1 if it is good
// (name unconfirmed)
H3_REPLACE_INT(8243CDB8, gathering_state_fill, {
    const uint32_t state = ctx.r3.u32;
    GuestFrame frame(ctx, base, 16);
    // Good, as long as nothing goes wrong
    Store8(state, 1);
    const uint32_t isFilled = Call(ctx, base, report_matchmaking_send, state + 8);
    if (!True(isFilled))
        return isFilled;
    Store8(state, 0);
    return isFilled;
})

// Sends a number about the search to the server, and notes it.
//   In:  r3 controller: whose
//        r4 which: which of the numbers
//        r5 valueAt: the number, 16 bytes
// (name unconfirmed)
H3_REPLACE_INT(8243CE08, matchmaking_send_statistic, {
    const uint32_t controller = ctx.r3.u32, which = ctx.r4.u32, valueAt = ctx.r5.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 16);
    // Each number has its own name for the server; each controller has 1888 bytes of notes, 24 for each number
    const uint32_t number = Load32(kStatisticNumbers + (which << 2));
    const uint32_t controllerOffset = controller * 1888;
    const uint32_t statisticOffset = which * 24;
    const uint32_t entryOffset = controllerOffset + statisticOffset;
    Store64(kStatisticFirst + entryOffset, Load64(valueAt));
    const uint64_t second = Load64(valueAt + 8);
    Store8(kStatisticResults + entryOffset, 1);
    Store64(kStatisticSecond + entryOffset, second);
    // To the server
    return Call(ctx, base, XUserSetPropertyEx, controller, number, 4u, entryOffset + kStatisticSecond, 0u);
})

// Tells why a search goes on or ends, from the state of the session.
//   In:  r3 session: +60 its state
//   Out: r3 = 16, or a number of the session
// (name unconfirmed)
H3_REPLACE_INT(8243CE98, gathering_get_reason, {
    const uint32_t session = ctx.r3.u32;
    if (Load32(session + 60) != 3)
        return 16;
    return Load32(session + 592);
})

// Counts the guests in a group (users without an account of their own, who came with somebody), and how many each team has. Are guests
// allowed in this kind of match?
//   In:  r3 session: the group's players {.., +4540 312 bytes for each {.., +84 the account, ..}}
//        r4 settings: the kind of match {.., +143 (byte) 1 if guests are allowed}
//        r5 result: {.., +8 a bit for each player that counts, .., +16 for each player 8 bytes {the team, ..}, .., +196 the guests are counted
//          here, .., +476 and here those of each team, 32 bytes apart}
//   Out: r3 = 18: all is well, 10: guests aren't allowed
H3_REPLACE_INT(8243D2A0, gathering_check_guests, {
    const uint32_t session = ctx.r3.u32, settings = ctx.r4.u32, result = ctx.r5.u32;
    constexpr uint32_t kMostPlayers = 16, kPlayerSize = 312, kIsWell = 18, kNoGuests = 10;
    const auto CountUp = [](uint32_t at) { Store32(at, Load32(at) + 1); };
    for (uint32_t i = 0; i < kMostPlayers; ++i)
    {
        if ((Load32(result + 8) & ShiftBit(i)) == 0)
            continue;
        // The accounts of guests begin with 9 and one of two bits
        const uint32_t kind = Load16(session + 4540 + i * kPlayerSize + 84);
        if ((kind & 0xF) != 9 || (kind & 0xC0) == 0)
            continue;
        CountUp(result + 196);
        CountUp(result + 476 + Load32(result + 16 + i * 8) * 32);
    }
    return int32_t(Load32(result + 196)) <= 0 || Load8(settings + 143) != 0 ? kIsWell : kNoGuests;
})

// Tells whether all players of a group are ready to look for a match, and why not.
//   In:  r3 members: the group's consoles and players {.., +4524 a bit for each player that is there, .., +4540 the players, 312 bytes each,
//          .., +19060 which console is this one}
//        r5 reasonAt: why not: 5 something about a player hasn't come from the server yet, 6 a player isn't allowed to (bit 2), 7 nobody at
//          this console has an account; guests alone can't look for a match
//   Out: r3 = 1 if they are
H3_REPLACE_INT(8243E240, gathering_is_ready, {
    const uint32_t members = ctx.r3.u32, reasonAt = ctx.r5.u32;
    constexpr uint32_t kMostPlayers = 16, kPlayerSize = 312;
    // Of a player: {which console, .., +16 which user there, .., +84 the account (8 bytes), .., +120 bits}, and four bytes that are 1 when
    // that part has come from the server
    constexpr uint32_t kFromServer[] = { 132, 192, 260, 276 };
    enum : uint32_t { kPartIsMissing = 5, kIsNotAllowed = 6, kOnlyGuests = 7 };
    uint32_t reason = 0;
    bool hasAccount = false;
    for (uint32_t i = 0; i < kMostPlayers && reason == 0; ++i)
    {
        if ((Load32(members + 4524) & ShiftBit(i)) == 0)
            continue;
        const uint32_t player = members + 4540 + i * kPlayerSize;
        for (const uint32_t part : kFromServer)
            if (Load8(player + part) == 0)
                reason = kPartIsMissing;
        if ((Load32(player + 120) & 2) != 0)
            reason = kIsNotAllowed;
        // A user of this console? The accounts of guests begin with 9 and one of two bits
        if (Load32(player) == Load32(members + 19060) && Load32(player + 16) != kNone)
            if (const uint32_t kind = Load16(player + 84); (kind & 0xF) != 9 || (kind & 0xC0) == 0)
                hasAccount = true;
    }
    if (reason == 0 && !hasAccount)
        reason = kOnlyGuests;
    if (reason == 0)
        return 1;
    Store32(reasonAt, reason);
    return 0;
})

// Finds the first console in a session that belongs to the group of this one and has a good connection, and notes how good it is.
//   In:  r3 session
//        r4 result: +176 to +188 filled in here
//   Out: r3 = why the search goes on: 16 or 18
// (name unconfirmed)
H3_REPLACE_INT(8243EC80, gathering_find_own_group, {
    const uint32_t session = ctx.r3.u32, result = ctx.r4.u32;
    GuestFrame frame(ctx, base, 32);
    // +19060 which entry of the session is this console; its connection and its place are noted first
    const uint32_t ownConsole = Load32(session + 19060);
    const uint32_t ownOffset = ownConsole * 280;
    const uint32_t ownEntry = ownOffset + session;
    Store32(result + 184, Load32(ownEntry + 264));
    Store32(result + 188, Load32(ownEntry + 232));
    const uint32_t first = Call(ctx, base, bit_vector16_first_set_4524, session);
    if (first == kNone)
        return 16;
    // One console after the other
    for (uint32_t member = first; member != kNone; member = Call(ctx, base, bit_vector16_next_set_4524, session, member))
    {
        const uint32_t memberOffset = member * 312;
        const uint32_t memberEntry = memberOffset + session;
        if (Load32(memberEntry + 4540) != ownConsole || Load32(memberEntry + 4556) == kNone)
            continue;
        const uint32_t connection = Load16(memberEntry + 4624);
        // 9 in the lowest four bits: connected, but not yet tested; then bits 6 and 7 tell how the test went
        if ((connection & 0xF) == 9 && (connection & 0xC0) != 0)
            continue;
        Store32(result + 180, Load32(memberEntry + 4648));
        Store32(result + 176, Load32(memberEntry + 4652));
        return 18;
    }
    return 16;
})

// Begins a search for games of other players.
//   In:  r3 search: the state of the search
//        r4 settings: what matters most to the players (0 nothing, 1 skill, 2 connection, 3 language), +4 a flag, +5 whether it goes on
//        from an earlier search, +8 and +12 from where
//        r5 wishes: the description of the group that searches, 196 bytes
//        r6 owner: for whom the list is
//   Out: r3 = 1 if it has begun
// (name unconfirmed)
H3_REPLACE_INT(8243EE28, game_search_begin, {
    const uint32_t search = ctx.r3.u32, settings = ctx.r4.u32, wishes = ctx.r5.u32, owner = ctx.r6.u32;
    GuestFrame frame(ctx, base, 48);
    Store8(search, 0);
    Store32(search + 4, kNone);
    Store32(search + 20, 0);
    Store32(search + 16, 0);
    Store32(search + 24, 0);
    Store32(search + 32, 0);
    Store32(search + 28, 0);
    // Nothing found so far
    Call(ctx, base, memory_fill, search + 48, 0u, 0x3380u);
    Store32(search + 8, 0);
    Store32(search + 12, 0);
    Store32(search + 13428, 0);
    Store32(search + 36, 0);
    Store32(search + 40, 0);
    Call(ctx, base, memory_fill, search + 0x33B0, 0u, 196u);
    // What shall be searched
    const uint32_t preference = Load32(settings);
    Store8(search + 13432, 0);
    Store32(search + 13436, 0);
    Store32(search + 13440, 0);
    Call(ctx, base, game_search_set_wishes, search, wishes, preference);
    // What time is it? (The game can hold its clock)
    const uint32_t time = Now(ctx, base);
    // When it began
    const uint32_t isLater = Load8(settings + 5);
    Store32(search + 36, time);
    // It goes on from an earlier one
    if (isLater != 0)
    {
        const uint32_t earlierRounds = Load32(settings + 12);
        Store32(search + 32, Load32(settings + 8));
        Store32(search + 24, earlierRounds);
        Store32(search + 8, 2);
        Store32(search + 12, Load32(kSearchThirdSteps));
    }
    const uint32_t flags = Load8(settings + 4) != 0 ? uint32_t(Load8(search)) | 2 : uint32_t(Load8(search)) & 0xFD;
    Store8(search, flags);
    const uint32_t isGood = Call(ctx, base, found_games_initialize, kFoundGames, 0u, 0u, owner);
    const uint32_t flagsNow = Load8(search);
    // Bit 0: it works, bit 6: it doesn't
    if (True(isGood))
    {
        Store8(search, flagsNow | 1);
        return isGood;
    }
    Store8(search, flagsNow | 64);
    return isGood;
})

// Gives the first of the games that were found which can be joined.
//   In:  r3 search: the state of the search
//        r4 description: the game goes here
//   Out: r3 = 1 if there is one
// (name unconfirmed)
H3_REPLACE_INT(8243EF80, game_search_get_found_game, {
    const uint32_t search = ctx.r3.u32, description = ctx.r4.u32;
    GuestFrame frame(ctx, base, 64);
    const uint32_t foundCount = Load32(kFoundGameCount);
    // Bit 4: a search is running, and has found something
    if ((uint32_t(Load8(search)) & 0x10) == 0)
        return 0;
    Call(ctx, base, game_search_check_connections, search);
    // One game after the other
    for (uint32_t game = 0; int32_t(game) < int32_t(foundCount); ++game)
    {
        Call(ctx, base, found_games_get_state, kFoundGames, game, frame.Address(0));
        // 3: all is known about it, and it can be joined
        if (Load32(frame.Address(0)) == 3)
        {
            Call(ctx, base, found_games_get_description, kFoundGames, game, description);
            return 1;
        }
    }
    return 0;
})

// Copies all steps of a search for games into a list for the statistics.
//   In:  r3 search: the state of the search {(byte) bits, .., +4 which step now, .., +48 the steps, 824 bytes each}
//        r4 history: the list {.., +25796 how many there are, .., from +25800 on the same}
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(8243F008, game_search_add_to_history, {
    const uint32_t search = ctx.r3.u32, history = ctx.r4.u32;
    constexpr uint32_t kStepBytes = 824, kCount = 25796, kSteps = 25800, kRuns = 1;
    constexpr int32_t kMostSteps = 16;
    GuestFrame frame(ctx, base, 48);
    if ((Load8(search) & kRuns) == 0)
        return search;
    for (uint32_t i = 0; int32_t(i) <= int32_t(Load32(search + 4)); ++i)
        if (const uint32_t count = Load32(history + kCount); int32_t(count) < kMostSteps)
        {
            Call(ctx, base, memory_copy, history + kSteps + count * kStepBytes, search + 48 + i * kStepBytes, kStepBytes);
            Store32(history + kCount, Load32(history + kCount) + 1);
        }
    return ctx.r3.u32;
})

// Tells when the present round of the search has begun.
//   In:  r3 search: the state of the search
//   Out: r3 = the time in milliseconds, or the present time if there is none
H3_REPLACE_INT(8243F090, game_search_get_start_time, {
    const uint32_t search = ctx.r3.u32;
    GuestFrame frame(ctx, base, 16);
    constexpr uint32_t kRoundSize = 824, kStart = 52;
    // The present time; it may be held still
    const uint32_t now = Now(ctx, base);
    const uint32_t round = Load32(search + 4);
    return int32_t(round) < 0 ? now : Load32(search + round * kRoundSize + kStart);
})

// Goes on with a search with other wishes.
//   In:  r3 search: the state of the search {(byte) bits, .., +4 which round, +8 which step, +12 how many tries, .., +13428 its kind}
//        r4 wishes: what kind of game, 196 bytes
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(8243F0F0, game_search_go_on, {
    const uint32_t search = ctx.r3.u32, wishes = ctx.r4.u32;
    constexpr uint32_t kIsAsked = 4, kHasFound = 16, kThirdStep = 2, kLastStep = 3;
    GuestFrame frame(ctx, base, 32);
    // The service isn't asked any more, and what was found doesn't count
    Store8(search, Load8(search) & ~(kIsAsked | kHasFound));
    Call(ctx, base, found_games_stop_queries);
    // The kind of the search stays as it was
    const uint32_t last = Call(ctx, base, game_search_set_wishes, search, wishes, Load32(search + 13428));
    // From the last step one back
    if (Load32(search + 8) == kLastStep)
    {
        const uint32_t round = Load32(search + 4);
        Store32(search + 8, kThirdStep);
        Store32(search + 12, Load32(kSearchThirdSteps));
        Store32(search + 4, uint32_t(std::max(int32_t(round - 1), 0)));
    }
    return last;
})

// Notes who searches, and what matters most to them. A few numbers for the search service follow from the chosen playlist.
//   In:  r3 search: the state of the search
//        r4 wishes: the description of the group that searches, 196 bytes
//        r5 searchKind: what matters most: 0 nothing, 1 skill, 2 connection, 3 language
// (name unconfirmed)
H3_REPLACE_INT(8243F1A0, game_search_set_wishes, {
    const uint32_t search = ctx.r3.u32, wishes = ctx.r4.u32, preference = ctx.r5.u32;
    GuestFrame frame(ctx, base, 32);
    // Keep the whole description, and what matters most
    const uint32_t copied = Call(ctx, base, memory_copy, search + 0x33B0, wishes, 196u);
    Store32(search + 13428, preference);
    const uint32_t playlist = Load32(kOnlineSettings);
    Store32(search + 13436, Load32(playlist + 68) + 23);
    // Kinds 1 and 3 are the ranked playlists, without and with teams
    const uint32_t playlistKind = Load32(playlist + 60);
    const uint32_t isRanked = playlistKind == 1 || playlistKind == 3 ? 1u : 0u;
    // The service gets two numbers from it: the playlist's number + 23, and 3 or 4
    Store8(search + 13432, isRanked);
    Store32(search + 13440, (isRanked != 0 ? 1u : 0u) + 3);
    return copied;
})

// Takes over the games that the search service has found, asks each of them how good the connection is, and notes the present state.
//   In:  r3 search: the state of the search {bits, .., +4 which round it is, .., +16 how many games were found, .., +40 when, +48 for each
//          round 824 bytes {how many games, .., +8 when, ..}}
H3_REPLACE_INT(8243F238, game_search_take_results, {
    const uint32_t search = ctx.r3.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 12128);
    constexpr uint32_t kRoundSize = 824, kResultSize = 240, kMostResults = 50, kNameLetters = 16;
    constexpr uint32_t kTextUNKNOWN = 0x8203B9FC;
    enum : uint32_t { kIsAsked = 1, kHasFailed = 3 };  // what the search service is doing; 0: nothing
    enum : uint32_t { kMustWait = 4, kIsBad = 5 };     // a found game: something must happen first; it can't be used
    enum : uint32_t { kWaitsForAnswer = 4, kHasFoundGames = 16 };  // bits of the search
    const uint32_t state = Call(ctx, base, session_search_get_state);
    const bool isOver = state != kIsAsked;
    bool hasFailed = state == 0 || state == kHasFailed;
    uint32_t last = state;
    if (isOver && !hasFailed)
    {
        // There are results: {how many, .., +8 for each game 240 bytes {its name, .., +64 how to reach it, +72 the address of its console, ..}}
        const uint32_t name = frame.Address(0), stateAt = frame.Address(16), results = frame.Address(32);
        Store32(results, 0);
        Call(ctx, base, memory_fill, results + 8, 0u, kMostResults * kResultSize);
        last = Call(ctx, base, session_search_translate_results, Load32(kSessionSearch) + 8, results);
        hasFailed = !True(last);
        if (!hasFailed)
        {
            // Note how many games came in this round and when, and how many there are in all. (The game can hold its clock)
            const auto Now = [&] { return Load8(kClockIsHeld) != 0 ? Load32(kHeldTime) : Call(ctx, base, system_milliseconds); };
            const uint32_t round = search + 48 + Load32(search + 4) * kRoundSize;
            Store8(search, uint32_t(Load8(search)) | kHasFoundGames);
            Store32(round, Load32(results));
            Store32(round + 8, Now());
            last = Now();
            Store32(search + 40, last);
            Store32(search + 16, Load32(search + 16) + Load32(results));
            for (uint32_t i = 0; int32_t(i) < int32_t(Load32(results)); ++i)
            {
                // The name of the game in plain letters; a "?" for those that aren't plain
                const uint32_t result = results + 8 + i * kResultSize;
                Call(ctx, base, csstrncpy, name, kTextUNKNOWN, kNameLetters);
                Store8(name + kNameLetters - 1, 0);
                for (uint32_t letterAt = 0; letterAt < kNameLetters; ++letterAt)
                {
                    const uint32_t letter = Load16(result + letterAt * 2);
                    Store8(name + letterAt, letterAt == kNameLetters - 1 ? 0 : letter <= 127 ? letter : '?');
                    if (letter == 0)
                        break;
                }
                // Not a game of this console itself
                last = Call(ctx, base, network_addresses_are_same_console, kTransportAddress, result + 72);
                if (!True(last))
                    last = Call(ctx, base, found_games_add, kFoundGames, name, result + 64);
            }
            // Is there no game left that one could join, but some that were bad? Then forget which ones were bad: they get another chance
            const uint32_t games = Load32(kFoundGameCount);
            uint32_t waiting = 0, bad = 0;
            for (uint32_t i = 0; int32_t(i) < int32_t(games); ++i)
            {
                last = Call(ctx, base, found_games_get_state, kFoundGames, i, stateAt);
                if (const uint32_t itsState = Load32(stateAt); itsState == kIsBad)
                    ++bad;
                else if (itsState == kMustWait)
                    ++waiting;
            }
            if (int32_t(bad) > 0 && waiting + bad == games)
            {
                Store32(kBadGameCount, 0);
                last = Call(ctx, base, memory_fill, Load32(kBadGameNumbers), 0u, Load32(kBadGameRoom));
            }
        }
    }
    if (hasFailed)
        last = Call(ctx, base, game_search_note_failure, search);
    // The answer is there: nothing is being asked any more
    if (isOver)
        Store8(search, uint32_t(Load8(search)) & (0xFF & ~kWaitsForAnswer));
    return last;
})

// Goes through the games that were found, and sorts out those with a bad connection.
//   In:  r3 search: the state of the search {.., +4 which step, ..; for each step 824 bytes {.., +300 how long an answer may take, ..,
//          +312 (2 bytes) bits}}
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(8243F4F8, game_search_check_connections, {
    const uint32_t search = ctx.r3.u32;
    constexpr uint32_t kIsKnown = 3, kCantBeRead = 11, kIsSlow = 1;  // the state of a game; why it is bad; what is waited for
    constexpr uint32_t kStepBytes = 824, kMayBeSlow = 64;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 5264);
    // a game's description {.., +16 its number, .., +88 how long its answer took, ..}
    const uint32_t state = frame.Address(8), game = frame.Address(32);
    for (uint32_t i = 0, count = Load32(kFoundGameCount); int32_t(i) < int32_t(count); ++i)
    {
        Call(ctx, base, found_games_get_state, kFoundGames, i, state);
        if (Load32(state) != kIsKnown)
            continue;
        Call(ctx, base, list16_initialize, game + 112);
        if (!True(Call(ctx, base, found_games_get_description, kFoundGames, i, game)))
        {
            Call(ctx, base, found_games_mark_bad, game + 16, kCantBeRead);
            continue;
        }
        const uint32_t step = search + Load32(search + 4) * kStepBytes;
        if ((Load16(step + 312) & kMayBeSlow) == 0 && int32_t(Load32(game + 88)) > int32_t(Load32(step + 300)))
            Call(ctx, base, found_games_note_wait, game + 16, kIsSlow);
    }
    return ctx.r3.u32;
})
