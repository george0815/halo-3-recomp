// The message that tells the other consoles how a match goes: who plays, the points, medals and achievements.
//
// One function writes the message, the other reads it; both go through the same fields in the same order. Most fields are only sent when
// they have changed, so nearly everything begins with one bit: "does something follow?"
// They call other functions of the game in the same order as the original.
// H3Native/README.md explains how to read these functions; names are guesses, except those of the statistics (see "Numbers" below).

#include "game/match_statistics_layout.h"
#include "cseries/bit_streams.h"
#include "objects/call_helpers.h"
#include "replace.h"

#include <cstdint>

H3_GAME_FUNCTION(82221228, bitstream_write_memory);
H3_GAME_FUNCTION(822212E0, bitstream_read_raw);
H3_GAME_FUNCTION(82221398, bitstream_write_bool);
H3_GAME_FUNCTION(82221480, bitstream_write_bits);
H3_GAME_FUNCTION(82221560, bitstream_write_bits_64);  // bitstream_write_qword
H3_GAME_FUNCTION(82221648, bitstream_read_bool);
H3_GAME_FUNCTION(82221768, bitstream_read_bits);
H3_GAME_FUNCTION(82221888, bitstream_read_bits_64);  // bitstream_read_qword
H3_GAME_FUNCTION(822453F8, statistics_read_changed_numbers);
H3_GAME_FUNCTION(82247448, player_record_read);
H3_GAME_FUNCTION(823C8638, bitstream_write_player_properties);
H3_GAME_FUNCTION(823C8C80, bitstream_write_player_choices);
H3_GAME_FUNCTION(8258E5C0, memory_fill);  // memset

namespace
{

using namespace h3::native::objects::call_helpers;
using namespace h3::native::cseries::bit_streams;
using h3::native::Call;
using h3::native::GuestFrame;
using h3::native::objects::Load16;
using h3::native::objects::Load32;
using h3::native::objects::Load8;
using h3::native::Whole;

// What the changes look like in memory is told there
using namespace h3::native::game::statistics;
using namespace h3::native::game::statistics::changes;

// Numbers. Each has 2 bytes: bit 0 = it has changed, the bits above = the number.
// The game has a table for each group: {name, .., +8 smallest, +10 largest (2 bytes each), +12 how many bits it needs}. So the names of
// all of them are known ("kills", "ctf-flag-returns", "medeal-perfection" (sic), "_achievement_iron_skull" ..).
struct Numbers
{
    uint32_t limits, count;
};
constexpr Numbers kGeneral = { 0x827450E0, kGeneralNumbers };       // "games-played", "kills", "seconds-alive", "king-time-on-hill" ..
// with one kind of weapon: "damage-kills", -deaths, -betrayals, -suicides, -headshots
constexpr Numbers kDamage = { 0x82745410, kDamageNumbers };
constexpr Numbers kAgainst = { 0x82745460, kAgainstNumbers };        // "player-vs-player-kills", "player-vs-player-deaths"
constexpr Numbers kMedals = { 0x82745480, kMedalNumbers };
constexpr Numbers kAchievements = { 0x82745820, kAchievementNumbers };
constexpr uint32_t kLimitsSize = 16;

}  // namespace

// Writes how a match goes into a message, but only what has changed.
//   In:  r3 stream: the message
//        r4 changes: what has changed (see the top of this file)
//   Out: r3 = what the last function leaves
// (name unconfirmed)
H3_REPLACE_INT(822454A8, match_changes_write, {
    const uint32_t stream = ctx.r3.u32, changes = ctx.r4.u32;
    GuestFrame frame(ctx, base, 96);

    // Writes a byte that is 0 or 1 as one bit; is it 1?
    const auto WriteBool = [&](uint32_t flag) {
        Call(ctx, base, bitstream_write_bool, stream, uint32_t(Load8(flag)));
        return Load8(flag) != 0;
    };
    // A small number from -1 to 30 (-1 = none), so one more than it is
    const auto WriteIndex = [&](uint32_t index) { Call(ctx, base, bitstream_write_bits, stream, Signed8(Load8(index)) + 1, 5u); };
    // Some bytes as one number
    const auto WriteBytes = [&](uint32_t bytes, uint32_t count) {
        uint64_t all = 0;
        for (uint32_t i = 0; i < count; ++i)
            all = all << 8 | Load8(bytes + i);
        Call(ctx, base, bitstream_write_bits_64, stream, Whole{ all }, count * 8);
    };
    // Those numbers of a group that have changed. They are written as "so much more than the smallest"
    const auto WriteNumbers = [&](uint32_t numbers, const Numbers& group) {
        for (uint32_t i = 0; i < group.count; ++i)
        {
            const uint32_t number = numbers + i * 2, limits = group.limits + i * kLimitsSize;
            Call(ctx, base, bitstream_write_bool, stream, uint32_t(Load16(number)) & 1);
            if (const uint32_t now = Load16(number); (now & 1) != 0)
                Call(ctx, base, bitstream_write_bits, stream, (now >> 1) - uint32_t(Load16(limits + 8)), Load32(limits + 12));
        }
    };

    // When it began, what is played, and whether it is over
    if (WriteBool(changes))
        Call(ctx, base, bitstream_write_memory, stream, changes + 4, 32u);
    if (WriteBool(changes + 8))
        Call(ctx, base, bitstream_write_memory, stream, changes + 12, 32u);
    WriteBool(changes + kIsOver);

    for (uint32_t i = 0; i < kMost; ++i)
    {
        const uint32_t player = changes + kPlayersAt + i * kPlayerSize, record = player + kRecord;
        if (!WriteBool(player))
            continue;
        // Either everything about this player, or only whether they are there and the last number
        if (WriteBool(player + 1))
        {
            WriteBool(record);
            WriteIndex(record + 1);
            Call(ctx, base, bitstream_write_memory, stream, record + 2, 64u);
            Call(ctx, base, bitstream_write_player_properties, stream, record + 16, 0u);
            Call(ctx, base, bitstream_write_player_choices, stream, record + 216, 0u);
            WriteIndex(record + 288);
            Call(ctx, base, bitstream_write_memory, stream, record + 300, 16u);
        }
        else
        {
            WriteBool(record);
            WriteIndex(record + 288);
        }
    }

    // A team {hasChanged, +1 (byte) as a whole, +2 (byte) is there, +3 (byte) its place, +4 (short) its points}
    for (uint32_t i = 0; i < kMost; ++i)
    {
        const uint32_t team = changes + kTeamsAt + i * kTeamSize;
        if (!WriteBool(team))
            continue;
        if (WriteBool(team + 1))
        {
            WriteBytes(team + 2, 4);
        }
        else
        {
            WriteBool(team + 2);
            WriteIndex(team + 3);
            Call(ctx, base, bitstream_write_bits, stream, uint32_t(Load16(team + 4)), 16u);
        }
    }

    for (uint32_t i = 0; i < kMost; ++i)
    {
        const uint32_t numbers = changes + kPlayerNumbersAt + i * kPlayerNumbersSize;
        if (!WriteBool(numbers))
            continue;
        if (WriteBool(numbers + kOwnGeneral))
            WriteNumbers(numbers + kOwnGeneral + 1, kGeneral);
        if (WriteBool(numbers + kOwnMedals))
            WriteNumbers(numbers + kOwnMedals + 2, kMedals);
        if (WriteBool(numbers + kOwnAchievements))
            WriteNumbers(numbers + kOwnAchievements + 2, kAchievements);
        for (uint32_t kind = 0; kind < kDamageKinds; ++kind)
            if (const uint32_t damage = numbers + kOwnDamage + kind * kDamageSize; WriteBool(damage))
                WriteNumbers(damage + 2, kDamage);
    }

    // Every player against every other
    for (uint32_t i = 0; i < kMost * kMost; ++i)
        if (const uint32_t pair = changes + kPairsAt + i * kPairSize; WriteBool(pair))
            WriteNumbers(pair + 2, kAgainst);

    for (uint32_t i = 0; i < kMost; ++i)
        if (const uint32_t team = changes + kTeamNumbersAt + i * kTeamNumbersSize; WriteBool(team))
            WriteNumbers(team + 2, kGeneral);

    // The consoles {hasChanged, +2 its address, 6 bytes, +8 to +12 five bytes that are 0 or 1, +14 its session, 10 bytes}
    for (uint32_t i = 0; i < kMost; ++i)
    {
        const uint32_t console = changes + kConsolesAt + i * kConsoleSize;
        if (!WriteBool(console))
            continue;
        WriteBytes(console + 2, 6);
        for (const uint32_t flag : { 8, 9, 11, 10, 12 })
            WriteBool(console + flag);
        Call(ctx, base, bitstream_write_memory, stream, console + 14, 80u);
    }
    return ctx.r3.u32;
})

// Reads how a match goes from a message.
//   In:  r3 stream: the message
//        r4 changes: gets what has changed (see the top of this file)
//   Out: r3 = 1 if it makes sense: all numbers are within their limits, and the message was long enough
// (name unconfirmed)
H3_REPLACE_INT(822459E8, match_changes_read, {
    const uint32_t stream = ctx.r3.u32, changes = ctx.r4.u32;
    GuestFrame frame(ctx, base, 96);
    bool isValid = true;

    // Reads one bit into a byte; is it 1?
    const auto ReadBool = [&](uint32_t flag) {
        const uint32_t isSet = Call(ctx, base, bitstream_read_bool, stream);
        Store8(flag, isSet);
        return True(isSet);
    };
    // A small number from -1 to 30 that was written as one more than it is
    const auto ReadIndex = [&](uint32_t index) { Store8(index, Call(ctx, base, bitstream_read_bits, stream, 5u) - 1); };
    // Some bytes that were written as one number
    const auto ReadBytes = [&](uint32_t bytes, uint32_t count) {
        Call(ctx, base, bitstream_read_bits_64, stream, count * 8);
        const uint64_t all = ctx.r3.u64;
        for (uint32_t i = 0; i < count; ++i)
            Store8(bytes + i, uint32_t(all >> (count - 1 - i) * 8));
    };
    // A group of numbers. After the first mistake nothing more is read
    const auto ReadNumbers = [&](uint32_t numbers, const Numbers& group) {
        isValid = isValid && True(Call(ctx, base, statistics_read_changed_numbers, stream, numbers, group.count, group.limits));
    };

    Call(ctx, base, memory_fill, changes, 0u, kChangesSize);

    // When it began, what is played, and whether it is over
    if (ReadBool(changes))
        ReadBytes(changes + 4, 4);
    if (ReadBool(changes + 8))
        ReadBytes(changes + 12, 4);
    ReadBool(changes + kIsOver);

    for (uint32_t i = 0; i < kMost; ++i)
    {
        const uint32_t player = changes + kPlayersAt + i * kPlayerSize, record = player + kRecord;
        if (!ReadBool(player))
            continue;
        // Either everything about this player, or only whether they are there and the last number
        if (ReadBool(player + 1))
        {
            Call(ctx, base, player_record_read, stream, record);
        }
        else
        {
            ReadBool(record);
            ReadIndex(record + 288);
        }
    }

    for (uint32_t i = 0; i < kMost; ++i)
    {
        const uint32_t team = changes + kTeamsAt + i * kTeamSize;
        if (!ReadBool(team))
            continue;
        if (ReadBool(team + 1))
        {
            ReadBytes(team + 2, 4);
        }
        else
        {
            ReadBool(team + 2);
            ReadIndex(team + 3);
            Store16(team + 4, Call(ctx, base, bitstream_read_bits, stream, 16u));
        }
    }

    for (uint32_t i = 0; i < kMost; ++i)
    {
        const uint32_t numbers = changes + kPlayerNumbersAt + i * kPlayerNumbersSize;
        if (!ReadBool(numbers))
            continue;
        if (ReadBool(numbers + kOwnGeneral))
            ReadNumbers(numbers + kOwnGeneral + 1, kGeneral);
        if (ReadBool(numbers + kOwnMedals))
            ReadNumbers(numbers + kOwnMedals + 2, kMedals);
        if (ReadBool(numbers + kOwnAchievements))
            ReadNumbers(numbers + kOwnAchievements + 2, kAchievements);
        for (uint32_t kind = 0; kind < kDamageKinds; ++kind)
            if (const uint32_t damage = numbers + kOwnDamage + kind * kDamageSize; ReadBool(damage))
                ReadNumbers(damage + 2, kDamage);
    }

    // Every player against every other
    for (uint32_t i = 0; i < kMost * kMost; ++i)
        if (const uint32_t pair = changes + kPairsAt + i * kPairSize; ReadBool(pair))
            ReadNumbers(pair + 2, kAgainst);

    for (uint32_t i = 0; i < kMost; ++i)
        if (const uint32_t team = changes + kTeamNumbersAt + i * kTeamNumbersSize; ReadBool(team))
            ReadNumbers(team + 2, kGeneral);

    for (uint32_t i = 0; i < kMost; ++i)
    {
        const uint32_t console = changes + kConsolesAt + i * kConsoleSize;
        if (!ReadBool(console))
            continue;
        ReadBytes(console + 2, 6);
        for (const uint32_t flag : { 8, 9, 11, 10, 12 })
            ReadBool(console + flag);
        Call(ctx, base, bitstream_read_raw, stream, console + 14, 80u);
    }

    // Has it read past the end? {+8 how many bytes the message has, +20 (byte) something went wrong, +24 how many bits were read}
    return isValid && !IsBroken(stream) ? 1u : 0u;
})
