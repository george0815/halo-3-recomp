// Functions for the network: the states that a match goes through, addresses and random numbers, how good a connection is, statistics,
// voices, and joining a session.
//
// They call other functions of the game or change its memory, in the same order as the original.
// H3Native/README.md explains how to read these functions; names are guesses.

#include "game/network_clock.h"
#include "objects/call_helpers.h"
#include "replace.h"
#include "types/variables_menus.h"
#include "types/variables_network.h"

#include <bit>
#include <cmath>
#include <cstdint>

H3_GAME_FUNCTION(82080608, system_milliseconds);
H3_GAME_FUNCTION(82082070, csstrncpy);
H3_GAME_FUNCTION(820844F0, active_session_find);
H3_GAME_FUNCTION(8208AF98, local_user_is_online);
H3_GAME_FUNCTION(820958C8, wanted_file_copy);
H3_GAME_FUNCTION(82095DB8, time_get_seconds);
H3_GAME_FUNCTION(820980E8, masked_entry_next);
H3_GAME_FUNCTION(821858B8, text_print_limited);
H3_GAME_FUNCTION(821AED20, file_reference_get_path);
H3_GAME_FUNCTION(821F6C58, random_seed_make);
H3_GAME_FUNCTION(82211440, text_get_length_up_to_1024);
H3_GAME_FUNCTION(822212E0, bitstream_read_raw);
H3_GAME_FUNCTION(82221648, bitstream_read_bool);
H3_GAME_FUNCTION(82221768, bitstream_read_bits);
H3_GAME_FUNCTION(82221888, bitstream_read_bits_64);
H3_GAME_FUNCTION(823A0FD8, network_addresses_are_same_console);
H3_GAME_FUNCTION(823A1250, random_number_make_not_zero);
H3_GAME_FUNCTION(823A3070, server_get_for_job);
H3_GAME_FUNCTION(823A3490, server_connection_mark_used);
H3_GAME_FUNCTION(823A7BA8, report_upload_take_answer);
H3_GAME_FUNCTION(823A7CE0, report_upload_failed);
H3_GAME_FUNCTION(823A7E88, report_upload_is_time_out);
H3_GAME_FUNCTION(823BC338, file_read_header);
H3_GAME_FUNCTION(823BD860, simulation_get_steps_behind);
H3_GAME_FUNCTION(823C0FB0, voice_set_speaker_volumes);
H3_GAME_FUNCTION(823C3070, wanted_file_construct);
H3_GAME_FUNCTION(823C3100, wanted_file_end);
H3_GAME_FUNCTION(823C3820, text_reader_next_line);
H3_GAME_FUNCTION(823C4068, text_reader_line_begins_with);
H3_GAME_FUNCTION(823C4A70, user_get_wide_name);
H3_GAME_FUNCTION(823C4FD8, statistics_make_column);
H3_GAME_FUNCTION(823C8850, bitstream_read_player_properties);
H3_GAME_FUNCTION(823C8DA8, bitstream_read_player_choices);
H3_GAME_FUNCTION(823C9730, session_members_clear);
H3_GAME_FUNCTION(823CA0E0, session_place_add_console);
H3_GAME_FUNCTION(823CA298, session_clear_console);
H3_GAME_FUNCTION(823CA598, session_console_is_awaited);
H3_GAME_FUNCTION(823CA988, session_fill_player_place);
H3_GAME_FUNCTION(823CAA48, session_clear_player);
H3_GAME_FUNCTION(823CAAD8, session_set_player_facts);
H3_GAME_FUNCTION(823CBBB0, user_storage_flush);
H3_GAME_FUNCTION(823CBDA0, session_console_apply_change);
H3_GAME_FUNCTION(823CC748, session_membership_hash);
H3_GAME_FUNCTION(823CF700, session_become_only_host);
H3_GAME_FUNCTION(823D9388, connection_note_results);
H3_GAME_FUNCTION(823D9CD0, connection_is_too_full);
H3_GAME_FUNCTION(823FDA08, system_session_set_places);
H3_GAME_FUNCTION(82408758, stats_write_own);
H3_GAME_FUNCTION(82408850, stats_write_for_player);
H3_GAME_FUNCTION(82408A28, http_stream_open);
H3_GAME_FUNCTION(8258E090, memory_copy);
H3_GAME_FUNCTION(8258E5C0, memory_fill);  // memset
H3_GAME_FUNCTION(82591830, game_ctime);
H3_GAME_FUNCTION(82591B48, game_gmtime);
H3_GAME_FUNCTION(82591BB8, game_atoi64);
H3_GAME_FUNCTION(826099D8, XNetRandom);
H3_GAME_FUNCTION(82609A70, XNetXnAddrToMachineId);

namespace
{
    using namespace h3::native::objects::call_helpers;
    using namespace h3::native::vars;
    namespace objects = h3::native::objects;
    namespace ppc = h3::native::cseries::ppc;
    using h3::native::game::Now;
    using h3::native::Call;
    using h3::native::GuestFrame;
    using objects::Load16;
    using objects::Load32;
    using objects::Load8;
    using objects::ShiftBit;
    using objects::Single;

    // Places in the game's memory
    constexpr uint32_t kHasOwnNumber = 0x827FC3A4;  // 1 when the number below has been made
    constexpr uint32_t kOwnNumber = 0x827FC3A8;  // a random number for this console, 8 bytes
}

// The random number of this console. It is made when it is asked for the first time
uint32_t OwnNumber(PPCContext& ctx, uint8_t* base)
{
    if (Load8(kHasOwnNumber) != 0)
        return uint32_t(Load64(kOwnNumber));
    Call(ctx, base, random_number_make_not_zero);
    const uint64_t number = ctx.r3.u64;
    Store64(kOwnNumber, number);
    Store8(kHasOwnNumber, 1);
    return uint32_t(number);
}

// Turns four measurements of a connection into one level. Each measurement lies between a good and a bad limit, and the worst of the
// four decides.
//   In:  r4 measured: {.., +8 to +14 the four measurements, 2 bytes each}
//        r5 levelAt: gets the level, from 1 up to the highest one
//   Out: r3 = 1 if there are measurements that count
// (name unconfirmed)
H3_REPLACE_INT(823A0A50, connection_quality_get_level, {
    constexpr uint32_t kTenth = 0x82022DBC, kPerThousand = 0x82001040, kIsMeasured = 0x8280856E;
    const uint32_t measured = ctx.r4.u32, levelAt = ctx.r5.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    const uint32_t highest = Load32(kConnectionBestLimit), hasNumbers = Load16(measured + 8) != 0 && Load8(kIsMeasured) != 0 ? 1 : 0;
    // The measurements in the units of their limits
    const auto Measured = [measured](uint32_t at) { return ToReal(Load16(measured + at)); };
    const double amounts[] = {Measured(8), Single(Measured(10) * Real(kTenth)), Single(Single(Measured(12) * Real(kTenth)) * Real(kPerThousand)),
        Measured(14)};
    uint32_t lowest = highest;
    for (uint32_t i = 0; i < 4; ++i)
    {
        // 1 at the good limit, 0 at the bad one, and a straight line between them. For some a small number is good, for the others a large one
        const uint32_t good = Load32(kConnectionGoodLimit + i * 8), bad = Load32(kConnectionBadLimit + i * 8);
        const double amount = amounts[i], goodReal = ToReal(good), badReal = ToReal(bad);
        double part;
        if (int32_t(good) <= int32_t(bad))
            part = !(amount > goodReal) ? Real(kOne)
                : amount < badReal ? Single(Single(badReal - amount) / ToReal(bad - good)) : Real(kZero);
        else
            part = !(amount < goodReal) ? Real(kOne)
                : amount > badReal ? Single(Single(amount - badReal) / ToReal(good - bad)) : Real(kZero);
        // From that the level, rounded; the lowest of the four counts
        const uint32_t level = ToWhole(Single(ToReal(highest - 1) * part + Real(kHalf))) + 1;
        if (int32_t(lowest) > int32_t(level))
            lowest = level;
    }
    Store32(levelAt, lowest);
    return hasNumbers;
})

// Tells whether two network addresses belong to the same console. The console's network library knows that best; without it the hardware
// numbers and the short addresses are compared.
//   In:  r3 first: an address, 36 bytes {the short address, +4 the one online, .., +10 the hardware's number (6 bytes)}
//        r4 second: the other one
//   Out: r3 = 1 or 0
H3_REPLACE_INT(823A0FD8, network_addresses_are_same_console, {
    const uint32_t first = ctx.r3.u32, second = ctx.r4.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 48);
    // If both are online: ask for the number of the console that belongs to each. (0 = no error)
    const uint32_t firstConsole = frame.Address(0), secondConsole = frame.Address(8);
    if (Load32(first + 4) != 0 && Load32(second + 4) != 0 && Call(ctx, base, XNetXnAddrToMachineId, first, firstConsole) == 0
        && Call(ctx, base, XNetXnAddrToMachineId, second, secondConsole) == 0)
        return Load64(firstConsole) == Load64(secondConsole) ? 1 : 0;
    // Otherwise the hardware must be the same
    if (Load64(first + 10) >> 16 != Load64(second + 10) >> 16)
        return 0;
    // An address that isn't known yet doesn't count against it
    const uint32_t firstShort = Load32(first), secondShort = Load32(second);
    return firstShort == 0 || secondShort == 0 || firstShort == secondShort ? 1 : 0;
})

// Fills a place with random bytes: with those of the console's network library if it runs, or else with a simple sum that begins with
// the clock.
//   In:  r3 count: how many bytes
//        r4 out: where to put them
//   Out: r3 = what the last step leaves
H3_REPLACE_INT(823A1298, random_bytes_make, {
    const uint32_t count = ctx.r3.u32, out = ctx.r4.u32;
    GuestFrame frame(ctx, base, 32);
    const uint32_t isOn = Load8(kTransportIsReady);
    uint32_t lastResult = count;
    uint32_t isDone = 0;
    if (isOn != 0)
    {
        lastResult = Call(ctx, base, XNetRandom, out, count);
        isDone = 1;
    }
    // The library has done it
    if (True(isDone))
        return lastResult;
    const uint32_t clock = Call(ctx, base, random_seed_make);
    if (int32_t(count) <= 0)
        return clock;
    uint32_t seed = clock;
    for (uint32_t index = 0; int32_t(index) < int32_t(count); ++index)
    {
        // The usual way to go on to the next random number; its highest byte is taken
        const uint32_t scaled = seed * 0x19660D;
        const uint32_t next = scaled + 0x3C6EF35F;
        Store8(index + out, next >> 24);
        seed = next;
    }
    return seed;
})

// Gives the random number by which other consoles know this one. It is made when it is asked for the first time.
//   Out: r3 = the lower half of the number
// (name unconfirmed)
H3_REPLACE_INT(823A1338, console_get_own_number, {
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 16);
    return OwnNumber(ctx, base);
})

namespace
{
    constexpr uint32_t kUsers = 4, kUserBytes = 2512, kAccountBytes = 392;

    // The number of the player who is signed in at a controller, or 0
    uint64_t AccountOf(uint32_t controller)
    {
        return controller < kUsers ? Load64(kOwnUserAccounts + controller * kAccountBytes) : 0;
    }

    // Which controller a user of this console has
    uint32_t ControllerOf(uint32_t user)
    {
        return SignedShort(kUserPlayer + user * kUserBytes);
    }

}

// Sets up the states that a console goes through with a match: alone, in a lobby, starting, playing, leaving, looking for players, and so on. There
// are 18 of them, each with a function table, its number, and what it needs.
//   In:  r6 matchSession: the second session, for the match
//        r7 thirdSession: the third one, for the match that is over or that is being put together
//   Out: r3 = 1
// (name unconfirmed)
H3_REPLACE_INT(823A1BF8, life_cycle_initialize, {
    const uint32_t matchSession = ctx.r6.u32, thirdSession = ctx.r7.u32;
    struct State
    {
        uint32_t place, bits;
        uint64_t firstSet, secondSet;
    };
    // The object of each state {functions, .., +8 its number, +12 the manager of all states, +16 (byte) bits: 2 and 4 it goes on with the match's
    // session, 32 one may leave it, +24 and +32 two sets of bits}. What the other bits and both sets mean isn't known
    static constexpr State kStates[] = {
        {0x82F1AC18, 0x00, 0, 0},  // none
        {0x82F1AC40, 0x01, 0, 0},  // pre-game: in the lobby
        {0x82F1AC78, 0x01, 0, 0},  // start-game
        {0x82F1ACA8, 0x01, 0, 0},  // in-game
        {0x82F1ACE8, 0x01, 0, 0},  // end-game-write-stats
        {0x82F1AD18, 0x00, 0, 0},  // leaving
        {kStateJoining, 0x04, 0, 0},  // joining
        {0x82F1AD80, 0x25, 0x120000000, 0},  // matchmaking-start
        {0x82F1ADC8, 0x25, 0x520000000, 0},  // matchmaking-find-match-client
        {kStateFindMatch, 0x25, 0x520000000, 0},  // matchmaking-find-match
        {kStateFindAndAssemble, 0x2F, 0x520000000, 0x530002640},  // matchmaking-find-and-assemble-match
        {kStateAssembleMatch, 0x2F, 0x520000000, 0x530002640},  // matchmaking-assemble-match
        {0x82F24250, 0x2F, 0, 0x570002640},  // matchmaking-arbitration
        {0x82F24218, 0x2F, 0, 0x570002740},  // matchmaking-select-host
        {0x82F24410, 0x2F, 0, 0x570002740},  // matchmaking-prepare-map
        {0x82F24448, 0x17, 0, 0},  // in-match
        {0x82F24488, 0x17, 0, 0},  // end-match-write-stats
        {0x82F244B8, 0x17, 0, 0x120000000},  // post-match
    };
    // The five files with settings from the internet: how often to try again {.., +1664: 1 only after a failure, 2 also if they aren't there}
    constexpr uint32_t kAgainAt = 1664;
    constexpr uint32_t kPlaylistsFile = 0x8315FC70, kDescriptionsFile = 0x8316584C, kGameSetFile = 0x8316A994;
    // What the manager knows itself {the state now, +4 where the 18 states are, +76 all sessions, .., +96 (byte) another state is wanted, .., +39160
    // (byte) it is known who plays here, +39161 who, 8 bytes, .., +39172 the last news that were told}
    const uint32_t manager = kLifeCycleState;
    SetToZero(kLifeCycleStates, uint32_t(std::size(kStates)) * 4);
    Store32(manager, 0);
    const uint32_t allSessions = Load32(kNetworkSessions), firstSession = Load32(kNetworkObservers);
    Store32(kConnectionWatcher, Load32(kNetworkConnections));
    Store32(manager + 76, allSessions);
    Store32(kPartySession, firstSession);
    Store32(kMatchSessionNext, matchSession);
    Store32(kThirdSession, thirdSession);
    Store8(manager + 96, 0);
    Store8(manager + 39160, 0);
    SetToZero(manager + 39161, 8);
    Store32(manager + 39172, kNone);
    // Fill in each state, and note it in the list under its number
    for (uint32_t number = 0; number < std::size(kStates); ++number)
    {
        const State& state = kStates[number];
        Store32(state.place + 8, number);
        Store32(state.place + 12, manager);
        Store8(state.place + 16, state.bits);
        Store64(state.place + 24, state.firstSet);
        Store64(state.place + 32, state.secondSet);
        Store32(kLifeCycleStates + number * 4, state.place);
    }
    // Two states have a number of their own, which begins with "none"
    Store64(kStates[3].place + 56, ~uint64_t(0));
    Store32(kStates[7].place + 64, kNone);
    Store32(kPlaylistsFile + kAgainAt, 2);
    Store32(kDescriptionsFile + kAgainAt, 2);
    Store32(kGameSetFile + kAgainAt, 2);
    Store32(kRulesFile + kAgainAt, 0);
    Store32(kMapFile + kAgainAt, 0);
    // No connection is measured yet
    Store8(kMeasuringBits, 0);
    Store32(kMeasuringNumber, kNone);
    Store32(kMeasuringNumber + 4, 0);
    Store8(kGatheringIsOn, 1);
    Store8(kAssemblingIsOn, 1);
    Store8(kNearbyMeasuringIsOn, 1);
    Store8(kLifeCycle, 1);
    return 1;
})

// Goes on with sending a report about a match to the server: looks for the server, opens the connection, and then waits for the answer.
//   Out: r3 = 1 while a report is being sent
// (name unconfirmed)
H3_REPLACE_INT(823A7A58, report_upload_update, {
    constexpr uint32_t kPath = 0x82044678, kServerName = 0x8204469C, kStreamState = 0x827A25EC;  // "/upload_server/stats.ashx", "webstats"
    enum Step : uint32_t
    {
        kNothing = 0,
        kSends = 1,
        kSendsAgain = 4
    };
    GuestFrame frame(ctx, base, 32);
    const uint32_t step = Load32(kReportStep);
    if (step == kNothing)
        return 0;
    // In all other steps somebody else has to do something first
    if (step != kSends && step != kSendsAgain)
        return 1;
    if (True(Call(ctx, base, report_upload_is_time_out)))
    {
        Call(ctx, base, report_upload_failed, 0u);
        return 1;
    }
    if (const uint32_t connection = Load32(kReportConnection); connection != kNone)
    {
        // It is being used, so it stays open. Is there an answer?
        const uint32_t state = Load32(kStreamState);
        if (state >= 2 && state <= 4)
            Call(ctx, base, server_connection_mark_used, kServerConnections, connection);
        Call(ctx, base, report_upload_take_answer);
        return 1;
    }
    // There is no connection yet: look for a server that takes statistics. 0: still looking, 1: here is its address and port
    const uint32_t port = frame.Address(0), address = frame.Address(4);
    const uint32_t found =
        Call(ctx, base, server_get_for_job, kServerConnections, Load32(kReportAddress), kReportConnection, address, port, kServerName);
    if (found == 0)
        return 1;
    if (found != 1 || !True(Call(ctx, base, http_stream_open, kReportStream, kReportServer, Load32(address), uint32_t(Load16(port)), kPath, 0u)))
        Call(ctx, base, report_upload_failed, 0u);
    return 1;
})

// Gives this run of the program a name, which is made of the date and the time: weekday, month, day, year, _, hour, minute and second, such
// as "Tue_09112007_120000". When the clock was never set, the name begins with FAK and has random numbers.
//   Out: r3 = a leftover
// (name unconfirmed)
H3_REPLACE_INT(823A8C48, build_date_make_text, {
    constexpr uint32_t kDateLength = 25, kFirstYear = 2006, kYear = 20;  // in the parts of the date: the year since 1900
    constexpr uint32_t kRandomName = 0x820447D0;                         // "FAK_%02d%02d%04d_%02d%02d%02d"
    GuestFrame frame(ctx, base, 208);
    const uint32_t now = frame.Address(80), random = frame.Address(96);
    Call(ctx, base, time_get_seconds, 0u);
    Store64(now, ctx.r3.u64);
    // The date as a text, "Tue Sep 11 12:00:00 2007" and the end of the line, and in parts
    const uint32_t date = Call(ctx, base, game_ctime, now), parts = Call(ctx, base, game_gmtime, now);
    const auto Length = [](uint32_t text) {
        uint32_t length = 0;
        while (Load8(text + length) != 0)
            ++length;
        return length;
    };
    if (date == 0 || Length(date) != kDateLength || int32_t(Load32(parts + kYear) + 1900) < int32_t(kFirstYear))
    {
        // It can't be right
        Call(ctx, base, XNetRandom, random, 28u);
        const auto Random = [&](uint32_t number, uint32_t limit) { return Load32(random + number * 4) % limit; };
        Store32(frame.Address(4), Random(5, 100));  // the ninth argument
        return Call(ctx, base, text_print_limited, kSessionName, 128u, kRandomName, Random(0, 100), Random(1, 100), Random(2, 10000),
            Random(3, 100), Random(4, 100));
    }

    // In the text, the month becomes _01 to _12
    constexpr const char* kMonths[] = { "Jan", "Feb", "Mar", "Apr", "May", "Jun", "Jul", "Aug", "Sep", "Oct", "Nov", "Dec" };
    const uint32_t itsMonth = date + 4;
    for (uint32_t month = 1; month <= 12; ++month)
    {
        const char* name = kMonths[month - 1];
        if (Load8(itsMonth) != uint8_t(name[0]) || Load8(itsMonth + 1) != uint8_t(name[1]) || Load8(itsMonth + 2) != uint8_t(name[2]))
            continue;
        Store8(itsMonth + 2, '0' + month % 10);
        Store8(itsMonth + 1, '0' + month / 10);
        Store8(itsMonth, '_');
        break;
    }

    // Put it together: which letter of the date comes where?
    constexpr uint32_t kLine = 0xFF;  // none: a line
    constexpr uint32_t kLetters[] = { 0, 1, 3, 4, 5, 6, 8, 9, 20, 21, 22, 23, kLine, 11, 12, 14, 15, 17, 18 };
    const uint32_t day0 = Load8(date), day1 = Load8(date + 1), day3 = Load8(date + 3);
    uint32_t to = kSessionName;
    for (const uint32_t letter : kLetters)
        Store8(to++, letter == kLine ? '_' : Load8(date + letter));
    Store8(to, 0);
    // By mistake the game has taken the space behind the weekday instead of its third letter. Now it puts that right
    constexpr const char* kDays[] = { "Sun", "Mon", "Tue", "Wed", "Thu", "Fri", "Sat" };
    if (day3 == ' ')
        for (const char* day : kDays)
            if (day0 == uint8_t(day[0]) && day1 == uint8_t(day[1]))
                Store8(kSessionName + 2, uint8_t(day[2]));
    return parts;
})

// Reads from a message what has changed about a player: they have come, gone, moved to another place, or chosen something else. Tests that all
// numbers are allowed.
//   In:  r3 stream: the message
//        r4 change: gets the change {which place, +4 the player's number (8 bytes), +12 what has happened, +16 the address of the console (6
//          bytes), +24 and +28 which console and controller, +32 and +33 two bits, .., +40 what the others must know, +240 what they have chosen,
//          +312 the other place, +316 the other player's number}
//   Out: r3 = 1 if everything was right
// (name unconfirmed)
H3_REPLACE_INT(823AE408, bitstream_read_player_change, {
    const uint32_t stream = ctx.r3.u32, change = ctx.r4.u32;
    constexpr uint32_t kPlaces = 16, kKinds = 5, kAddressBytes = 6;
    enum Kind : uint32_t
    {
        kSwap = 1,
        kNew = 3,
        kOtherLook = 4
    };  // and 0 leaves, 2 is taken out
    GuestFrame frame(ctx, base, 48);
    const auto Bits = [&](uint32_t count) { return Call(ctx, base, bitstream_read_bits, stream, count); };
    Store32(change, Bits(4));
    Call(ctx, base, bitstream_read_raw, stream, change + 4, 64u);
    Store32(change + 12, Bits(3));
    if (Load32(change) >= kPlaces || Load32(change + 12) >= kKinds)
        return 0;
    bool isRight = true;
    if (Load32(change + 12) == kNew)
    {
        // A new player: who they are, and at which console and controller
        Store8(change + 32, Call(ctx, base, bitstream_read_bool, stream));
        Store8(change + 33, Call(ctx, base, bitstream_read_bool, stream));
        if (Load8(change + 32) == 0)
        {
            Call(ctx, base, bitstream_read_bits_64, stream, kAddressBytes * 8);
            const uint64_t address = ctx.r3.u64;
            for (uint32_t i = 0; i < kAddressBytes; ++i)
                Store8(change + 16 + i, uint32_t(address >> (40 - i * 8)));
            Store32(change + 24, Bits(2));
            Store32(change + 28, Bits(2));
            isRight = Load32(change + 24) < 4 && Load32(change + 28) < 4;
        }
        else
        {
            // This bit says that no console follows
            Store32(change + 16, 0);
            Store16(change + 20, 0);
            Store32(change + 24, kNone);
            Store32(change + 28, kNone);
        }
    }
    // What the others must know about them, and what they have chosen
    if (const uint32_t kind = Load32(change + 12); kind == kNew || kind == kOtherLook)
        isRight = isRight && True(Call(ctx, base, bitstream_read_player_properties, stream, change + 40, 0u))
            && True(Call(ctx, base, bitstream_read_player_choices, stream, change + 240, 0u));
    if (Load32(change + 12) != kSwap)
        return isRight ? 1 : 0;
    // Two players change their places: the other one, who can't be the same
    Store32(change + 312, Bits(4));
    Call(ctx, base, bitstream_read_raw, stream, change + 316, 64u);
    const uint32_t other = Load32(change + 312);
    return isRight && other < kPlaces && other != Load32(change) ? 1 : 0;
})

// Gives the map of the party's session, with all that players have changed in it (a "map variant"), if the leader has chosen one.
//   Out: r3 = the map variant {.., +8 its name, .., 57488 bytes in all}, or 0
// (name unconfirmed)
H3_REPLACE_INT(823B52F8, active_session_get_map_variant, {
    // Parts of a session: the state, which of the shared values are known (bit 0), and the map with 1 in its first byte if there is one
    constexpr uint32_t kState = 424440, kIsKnown = 45176, kHasMap = 45184, kMap = 45192;
    GuestFrame frame(ctx, base, 16);
    const uint32_t sessionAt = frame.Address(0);
    Store32(sessionAt, 0);
    if (!True(Call(ctx, base, active_session_find, sessionAt)))
        return 0;
    const uint32_t session = Load32(sessionAt), state = Load32(session + kState);
    if (state < 4 || state >= 10)
        return 0;
    return (Load32(session + kIsKnown) & 1) != 0 && Load8(session + kHasMap) != 0 ? session + kMap : 0;
})

// Reads from a stored file whose it is, and notes for the list of files that wait to be sent or fetched what is needed: its state, its size, its
// name. It must belong to someone who is signed in on this console.
//   In:  r3 the file
//        r4 entry: gets the facts {its kind, .., +8 its head (264 bytes), +272 .., +276 the state, +280 its number, +288 its size, +292 how much is
//          done}
//        r5 name: gets its name, 17 letters
//        r6 isFoundAt: gets 1 if it belongs to someone here
//   Out: r3 = 1 if the head of the file is of a kind that is known
// (name unconfirmed)
H3_REPLACE_INT(823BC440, transfer_file_read_facts, {
    const uint32_t file = ctx.r3.u32, entry = ctx.r4.u32, name = ctx.r5.u32, isFoundAt = ctx.r6.u32;
    constexpr uint32_t kHeadBytes = 264, kNameBytes = 17, kOnlyName = 4;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 960);
    Store8(isFoundAt, 0);
    // What the function that reads the file gives {its kind, +8 the head, which begins with the owner's number, +272 .., +320 the file's number, +328
    // its size}
    const uint32_t shortName = frame.Address(0), header = frame.Address(32), path = frame.Address(624);
    if (!True(Call(ctx, base, file_read_header, file, header)))
        return 0;
    if (const uint32_t kind = Load32(header); kind != 1 && kind != 2)
        return 0;
    // Which of the users does it belong to?
    uint32_t user = 0;
    while (user < kUsers
        && !(True(Call(ctx, base, local_user_is_online, kConsoleUsers + user * kUserBytes)) && AccountOf(ControllerOf(user)) == Load64(header + 8)))
        ++user;
    if (user == kUsers)
        return 1;
    const uint32_t kind = Load32(header);
    Store8(shortName, 0);
    Store32(entry, kind);
    Call(ctx, base, memory_copy, entry + 8, header + 8, kHeadBytes);
    Store32(entry + 272, Load32(header + 272));
    Store32(entry + 276, kind != 1 ? 5 : 1);
    StoreFloat(entry + 292, Real(kZero));
    Store64(entry + 280, Load64(header + 320));
    Store32(entry + 288, Load32(header + 328));
    // Its name without the folder, cut off at 16 letters
    Call(ctx, base, file_reference_get_path, file, kOnlyName, path);
    Call(ctx, base, csstrncpy, shortName, path, kNameBytes);
    Store8(shortName + kNameBytes - 1, 0);
    Call(ctx, base, csstrncpy, name, shortName, kNameBytes);
    Store8(name + kNameBytes - 1, 0);
    Store8(isFoundAt, 1);
    return 1;
})

// Finds the user of this console who has a player's number.
//   In:  r3 the number, 8 bytes
//   Out: r3 = the user, or -1
// (name unconfirmed)
H3_REPLACE_INT(823BC5C8, user_find_by_player_number, {
    const uint64_t wanted = ctx.r3.u64;
    GuestFrame frame(ctx, base, 64);
    for (uint32_t user = 0; user < kUsers; ++user)
        if (True(Call(ctx, base, local_user_is_online, kConsoleUsers + user * kUserBytes)) && AccountOf(ControllerOf(user)) == wanted)
            return user;
    return kNone;
})

// Tells how many steps the host may still play before it must wait for the slowest of the other consoles.
//   In:  r3 world: what this console knows about the match {.., +72 how many steps are there}
//   Out: r3 = how many; 0 while the connection to another console is too full, which is noted then
// (name unconfirmed)
H3_REPLACE_INT(823BD908, simulation_get_steps_to_play, {
    const uint32_t world = ctx.r3.u32;
    constexpr uint32_t kConnectionBytes = 4328, kIsConnected = 5, kThisKind = 38, kOtherConsoles = 4;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 48);
    const int32_t ahead = int32_t(Load32(world + 72) - Call(ctx, base, simulation_get_steps_behind, world));
    if (ahead <= 0)
        return 0;
    // Look at each view of another console {.., +36 the connections, +40 which one}: is too much still on its way to it?
    const uint32_t viewAt = frame.Address(0), search = frame.Address(8);
    Store32(search, kOtherConsoles);
    Store32(search + 4, 0);
    while (True(Call(ctx, base, masked_entry_next, world, search, viewAt)))
    {
        const uint32_t view = Load32(viewAt), connection = Load32(view + 40);
        if (connection != kNone && !True(Call(ctx, base, connection_is_too_full, Load32(view + 36), 0u, connection, kThisKind)))
            continue;
        // Yes: note there that this part of the game waits for room (one bit for each kind of message)
        if (const uint32_t number = Load32(view + 40); number != kNone)
            if (const uint32_t facts = Load32(view + 36) + number * kConnectionBytes; Load32(facts + 2628) == kIsConnected)
                Store64(facts + 4376, Load64(facts + 4376) | uint64_t(1) << kThisKind);
        return 0;
    }
    return uint32_t(ahead);
})

// Gives a piece of the voice of a player at another console to the console's voice engine.
//   In:  r3 voiceNumber: which of the voices
//        r4 piece: the bytes
//        r5 size: how many; only 10 are allowed
//   Out: r3 = a leftover
// (name unconfirmed)
H3_REPLACE_INT(823C0878, voice_play_piece, {
    const uint32_t voiceNumber = ctx.r3.u32, piece = ctx.r4.u32, size = ctx.r5.u32;
    constexpr uint32_t kVoiceBytes = 36, kPieceBytes = 10, kIsUsed = 8;
    const uint64_t fifth = ctx.r7.u64;
    GuestFrame frame(ctx, base, 16);
    if (Load8(kVoicesAreReady) == 0 || Load32(kVoiceRules) == 0)
        return voiceNumber;
    // The voice must be in use {.., +4 (byte) bits}, and somebody here must want to hear it
    const uint32_t firstVoice = kVoicePlayers - 4, voice = firstVoice + voiceNumber * kVoiceBytes;
    if ((Load8(voice + 4) & kIsUsed) == 0 || size != kPieceBytes)
        return voiceNumber;
    if (Load32(voice) == 0 && Load8(kVoiceOutputs + voiceNumber * 8 + 4) == 0)
        return voiceNumber;
    if (Load8(kVoiceEngineIsReady) == 0)
        return voiceNumber;
    const uint32_t engine = Load32(kVoiceEngine), sizeAt = frame.Address(0);
    Store32(sizeAt, kPieceBytes);
    // The engine knows the voices by a number of 8 bytes that ends in ours. It wants three values; the others are leftovers of the original
    const h3::native::Whole number{uint64_t(int64_t(int32_t(voiceNumber))) | 0xBEEFCAFE00000000ull};
    return CallMethod(ctx, base, engine, 84, number, piece, sizeAt, h3::native::Whole{fifth}, firstVoice, kPieceBytes);
})

// Takes the voice of a player at another console away: it becomes silent, and the console's voice engine forgets it.
//   In:  r3 voiceNumber: which of the voices
//   Out: r3 = 1 if the engine knew it
// (name unconfirmed)
H3_REPLACE_INT(823C2628, voice_remove, {
    const uint32_t voiceNumber = ctx.r3.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 80);
    const double zero = Real(kZero);
    StoreFloat(frame.Address(16), zero);
    StoreFloat(frame.Address(20), zero);
    StoreFloat(frame.Address(24), zero);
    StoreFloat(frame.Address(28), zero);
    StoreFloat(frame.Address(32), zero);
    StoreFloat(frame.Address(36), zero);
    // Silent on all six speakers
    Call(ctx, base, voice_set_speaker_volumes, voiceNumber, frame.Address(16));
    // The engine knows the voices by a number of 8 bytes that ends in ours
    if (Load8(kVoiceEngineIsReady) == 0)
        return 0;
    const uint32_t engine = Load32(kVoiceEngine);
    Store32(frame.Address(0), kNone);
    const uint64_t number = uint64_t(int64_t(int32_t(voiceNumber)));
    const uint64_t voiceId = number | 0xBEEFCAFE00000000ull;
    CallMethod(ctx, base, engine, 68, h3::native::Whole{voiceId}, 0u, 0u, 0u, 2u, frame.Address(0));
    const uint32_t engineNow = Load32(kVoiceEngine);
    const uint32_t error = CallMethod(ctx, base, engineNow, 44, h3::native::Whole{voiceId});
    if (int32_t(error) >= 0)
        return 1;
    return 0;
})

// Looks in a text for the line that begins with a word, and reads the number behind it.
//   In:  r3 reader: the text {where it begins, +4 where to go on, +8 how long it is}
//        r4 the word
//        r5 out: gets the number, 8 bytes
//   Out: r3 = 1 if there is such a line
// (name unconfirmed)
H3_REPLACE_INT(823C3BF0, text_reader_get_long_number, {
    const uint32_t reader = ctx.r3.u32, word = ctx.r4.u32, out = ctx.r5.u32;
    constexpr uint32_t kLineBytes = 1024;
    GuestFrame frame(ctx, base, 2096);
    const uint32_t line = frame.Address(0), wanted = frame.Address(1024);
    Call(ctx, base, csstrncpy, wanted, word, kLineBytes);
    Store8(wanted + kLineBytes - 1, 0);
    Store8(line, 0);
    // Line by line, always the first 1,023 letters
    const auto TakeLine = [&] {
        Call(ctx, base, csstrncpy, line, Load32(reader + 4), kLineBytes);
        Store8(line + kLineBytes - 1, 0);
    };
    const auto IsWanted = [&] { return True(Call(ctx, base, text_reader_line_begins_with, line, wanted)); };
    TakeLine();
    while (!IsWanted() && True(Call(ctx, base, text_reader_next_line, reader)))
        TakeLine();
    if (!IsWanted())
        return 0;
    // Behind the word, but never past the end of the text
    const uint32_t end = Load32(reader) + Load32(reader + 8), begin = Load32(reader + 4);
    const uint32_t number =
        begin + Call(ctx, base, text_get_length_up_to_1024, wanted) > end ? end : begin + Call(ctx, base, text_get_length_up_to_1024, wanted);
    Store32(reader + 4, number);
    Call(ctx, base, game_atoi64, number);  // makes a number of 8 bytes of the text
    Store64(out, ctx.r3.u64);
    Call(ctx, base, text_reader_next_line, reader);
    return 1;
})

// Sends the statistics of all players of a match to the online service: first how the whole match counts, and then a list of numbers for each
// player.
//   In:  r3 sessionNumber: for which session
//        r4 match: the match {the number of its playlist (2 bytes), .., +4 how likely a draw is, +8 and +12 two numbers for the skill ("beta":
//        how much luck decides, "tau": how much skills change), .., +24 (byte) 1 if it belongs to a playlist}
//        r5 players: the 16 players, 288 bytes each {the account, .., +72 the account again, .., +240 the team, .., +276 how much the match
//        counts for this player, +280 the score to compare with the others, +284 (byte) it is there, +285 (byte) it stayed to the end, ..,
//        +287 (byte) it takes part}
//        r6 onlySome: 1 to send only those who stayed to the end
//   Out: r3 = nothing of use
// (name unconfirmed)
H3_REPLACE_INT(823C5600, statistics_write_players, {
    constexpr uint32_t kColumnsWithVersion = 0x82027068, kColumnsOfMatch = 0x82027078, kColumnsOfOwnGame = 0x820270A4;
    constexpr uint32_t kLowestTau = 0x82058630, kHighestTau = 0x82058638, kLowestTauAsFloat = 0x82058640;  // 0.01 and 0.05
    constexpr uint32_t kKindOfMatch = 0x8273A798, kTimeOfSending = 0x830931E4;
    constexpr uint32_t kSessionBytes = 1592, kPlayerBytes = 288, kTableBytes = 392, kColumnBytes = 24;
    constexpr uint32_t kDrawProbability = 4, kBeta = 5, kTau = 6, kScore = 7, kTeam = 8, kWeight = 9, kKind = 58;  // our numbers of columns
    constexpr uint32_t kWhole = 1, kReal = 3;                                                                      // kinds of values
    const uint32_t sessionNumber = ctx.r3.u32, match = ctx.r4.u32, players = ctx.r5.u32, onlySome = ctx.r6.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    const uint32_t home = ctx.r1.u32;  // the caller's part of the stack, where a function can keep its arguments
    GuestFrame frame(ctx, base, 1744);
    Store8(home + 47, onlySome);
    const bool isInPlaylist = Load8(match + 24) != 0;
    // The session must have a number at the online service
    const uint32_t session = sessionNumber != kNone ? Load32(kSystemSessionDoneHandle + sessionNumber * kSessionBytes) : 0;
    if (session == 0 || session == kNone)
        return ctx.r3.u32;
    // The tables of the service are only known for one playlist, or for matches without one
    const uint32_t playlist = Load16(match);
    const bool isKnown = playlist == 0xFFFF ? Load32(kNetworkSavesKindSecond) != kNone
        : Load32(kNetworkSavesKind) != kNone && Load32(kNetworkSavesVersionSecond) != kNone && Load32(kNetworkSavesVersion) != kNone
            && Load16(kNetworkSavesPlaylist) == playlist;
    if (!isKnown)
        return ctx.r3.u32;

    // A table: {which one, +4 how many columns, +8 the columns, 24 bytes each {which one, +8 (byte) the kind of its value, +16 the value}}.
    // Begins a column. Out: where its value goes
    const auto Column = [](uint32_t table, uint32_t i, uint32_t number, uint32_t kind) {
        const uint32_t column = table + 8 + i * kColumnBytes;
        Store32(column, number);
        Store8(column + 8, kind);
        return column + 16;
    };
    // Fills the columns of a table with the numbers of a player, and puts one more behind them: the kind of match
    const auto Fill = [&](uint32_t table, uint32_t which, uint32_t columnCount, uint32_t columns, uint32_t player) {
        Store32(table + 4, columnCount);
        Store32(table, which);
        for (uint32_t i = 0; int32_t(i) < int32_t(Load32(table + 4)); ++i)
            Call(ctx, base, statistics_make_column, Load32(columns + i * 4), match, player, table + 8 + i * kColumnBytes);
        Store64(Column(table, Load32(table + 4), kKind, Load32(kKindOfMatch)), 0);
        Store32(table + 4, Load32(table + 4) + 1);
    };

    // In a playlist the skill of the players counts: a table for the whole match
    const uint32_t matchTable = frame.Address(16), playerTables = frame.Address(416);
    if (isInPlaylist)
    {
        Call(ctx, base, memory_fill, matchTable, 0u, kTableBytes);
        Store32(matchTable, 0);
        Store32(matchTable + 4, 3);
        Store32(Column(matchTable, 0, kDrawProbability, kWhole), Load32(match + 4));
        Store64(Column(matchTable, 1, kBeta, kReal), std::bit_cast<uint64_t>(Real(match + 8)));
        // The last one is kept between two limits
        double tau = Real(match + 12);
        if (!(tau > Real(kLowestTauAsFloat)))
            tau = std::bit_cast<double>(Load64(kLowestTau));
        else if (const double highest = std::bit_cast<double>(Load64(kHighestTau)); !(tau < highest))
            tau = highest;
        Store64(Column(matchTable, 2, kTau, kReal), std::bit_cast<uint64_t>(tau));
        Store32(kTimeOfSending, Now(ctx, base));
        const uint32_t isOnItsWay = Call(ctx, base, stats_write_own, session, 0u, matchTable);
        Store32(kStatisticsWork, True(isOnItsWay) ? 1 : 2);
    }
    // Now each player who is there and isn't a guest: a guest's account has 9 in the lowest of the upper 16 bits, and the number of the guest in
    // two others
    for (uint32_t i = 0; i < 16; ++i)
    {
        const uint32_t player = players + i * kPlayerBytes;
        if (Load8(player + 287) == 0 || Load8(player + 284) == 0)
            continue;
        const uint32_t accountBits = Load16(player + 72);
        if (((accountBits & 0x0F) == 9 && (accountBits & 0xC0) != 0) || (Load8(home + 47) != 0 && Load8(player + 285) == 0))
            continue;
        uint32_t tableCount = 0, tables = 0;
        if (Load8(match + 24) != 0)
        {
            // A table for the skill, and two with all other numbers
            tables = playerTables;
            tableCount = 3;
            Call(ctx, base, memory_fill, tables, 0u, tableCount * kTableBytes);
            Store32(tables, 0);
            Store32(tables + 4, 3);
            Store32(Column(tables, 0, kScore, kWhole), Load32(player + 280));
            Store32(Column(tables, 1, kTeam, kWhole), Load32(player + 240));
            Store32(Column(tables, 2, kWeight, kWhole), Load32(player + 276));
            Fill(tables + kTableBytes, Load32(kNetworkSavesVersionSecond), 4, kColumnsWithVersion, player);
            Fill(tables + 2 * kTableBytes, Load32(kNetworkSavesKind), 11, kColumnsOfMatch, player);
        }
        else
        {
            // A game of their own: one table, which only counts such games
            tables = matchTable;
            tableCount = 1;
            Call(ctx, base, memory_fill, tables, 0u, kTableBytes);
            Fill(tables, Load32(kNetworkSavesKindSecond), 2, kColumnsOfOwnGame, player);
        }
        const uint32_t isOnItsWay = Call(ctx, base, stats_write_for_player, i, session, h3::native::Whole{Load64(player)}, tableCount, tables);
        Store32(kStatisticsWorkPlaces + i * 8, True(isOnItsWay) ? 1 : 2);
    }
    return ctx.r3.u32;
})

// Makes room for the files of each user who is signed in to the online service and hasn't got any yet: whose they are, their name, and a new request
// for the server.
//   Out: r3 = a leftover
// (name unconfirmed)
H3_REPLACE_INT(823C5B30, user_files_note_signed_in, {
    constexpr uint32_t kRequestFunctions = 0x82044674;
    // One entry for each controller {(byte) 1 there is one, +4 the user, +8 the player's number (8 bytes), +16 the name, +48 the state, +520 the
    // request, +2200 its room, .., +2328 and +2332}
    constexpr uint32_t kEntryBytes = 2336, kStateBytes = 472, kRequestBytes = 1680, kRoomBytes = 128;
    GuestFrame frame(ctx, base, 1904);
    for (uint32_t user = 0; user != kNone; user = NextUser(user))
    {
        if (!True(Call(ctx, base, local_user_is_online, kConsoleUsers + user * kUserBytes)))
            continue;
        const uint32_t controller = ControllerOf(user), entry = kNetworkSavesUsers + controller * kEntryBytes;
        // Done already
        if (Load8(entry) != 0)
            continue;
        Store64(entry + 8, AccountOf(controller));
        Store32(entry + 4, user);
        Call(ctx, base, user_get_wide_name, user, entry + 16);
        Call(ctx, base, memory_fill, entry + 48, 0u, kStateBytes);
        // An empty request
        const uint32_t empty = frame.Address(0), request = entry + 520;
        Call(ctx, base, wanted_file_construct, empty, frame.Address(1680), kRoomBytes);
        Store32(empty, kRequestFunctions);
        Call(ctx, base, wanted_file_copy, request, empty);
        Store32(empty, kRequestFunctions);
        Call(ctx, base, wanted_file_end, empty);
        Call(ctx, base, wanted_file_end, request);
        Store32(request + kRequestBytes + kRoomBytes, 0);
        Store32(request + kRequestBytes + kRoomBytes + 4, 1);
        Store8(entry, 1);
    }
    return ctx.r3.u32;
})

// Takes over the news about who is in the session, which the leading console has sent: who has gone, who has come, what has changed about
// consoles and players, and who leads. Then it compares a number made from the whole list. If anything doesn't fit, the list is thrown away, and
// this console is alone in the session.
//   In:  r3 members: the list of the session {the session, +8 its version, +12 the leader, +16 the host, +20 to +29 the places, .., +36 which
//        consoles there are (bits), +40 the consoles (280 bytes each), .., +4524 which players there are (bits), .., +19060 which console is this
//        one, +19064 how many changes, .., +19072 the connection to each console (12 bytes each)}
//        r4 update: the news {.., +8 the new version, +12 the version to which it belongs, .., +20 how many consoles, +22 how many players, +24
//        the consoles (312 bytes each: which one, +4 0 = gone, 1 = there, ..), +5016 the players (320 bytes each, the same), +10136 more
//        changes, +10176 the number made from the whole list}
//   Out: r3 = 1 if it worked
// (name unconfirmed)
H3_REPLACE_INT(823CB3F0, session_members_apply_update, {
    constexpr uint32_t kConsoleBytes = 280, kPlayerBytes = 312, kConsoleNewsBytes = 312, kPlayerNewsBytes = 320, kConnectionBytes = 4328;
    constexpr uint32_t kVersion = 8, kLeader = 12, kHost = 16, kConsoles = 36, kPlayers16 = 4524, kOwnConsole = 19060, kChanges = 19064;
    constexpr uint32_t kGone = 0, kThere = 1, kAddressBytes = 36;
    constexpr uint32_t kConnectionsAreNotTold = 0x82809868;  // a setting of the network
    const uint32_t members = ctx.r3.u32, update = ctx.r4.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 160);
    const uint32_t session = Load32(members), hostAddress = frame.Address(0);
    const auto IsSet = [](uint32_t bits, uint32_t number) {
        return (Load32(bits + uint32_t(int32_t(number) >> 5) * 4) & ShiftBit(number & 31)) != 0;
    };
    const auto HasConsole = [&](uint32_t console) { return console != kNone && IsSet(members + kConsoles, console); };
    const auto Console = [members](uint32_t console) { return members + 40 + console * kConsoleBytes; };
    const auto ConnectionTo = [members](uint32_t console) { return Load32(members + 19072 + console * 12); };
    const auto Connection = [session](uint32_t number) { return Load32(session + 8) + number * kConnectionBytes; };
    const auto NoteChange = [&](uint32_t version) {
        Store32(members + kVersion, version);
        Store32(members + kChanges, Load32(members + kChanges) + 1);
    };
    const auto ConsoleNews = [update](uint32_t i) { return update + 24 + i * kConsoleNewsBytes; };
    const auto PlayerNews = [update](uint32_t i) { return update + 5016 + i * kPlayerNewsBytes; };
    const auto ConsoleNewsCount = [update] { return Short(update + 20); };
    const auto PlayerNewsCount = [update] { return Short(update + 22); };

    // Keep the address of the host, for the case that everything goes wrong
    Store8(hostAddress, 0);
    Call(ctx, base, memory_fill, hostAddress + 1, 0u, kAddressBytes - 1);
    if (const uint32_t host = Load32(members + kHost); host != kNone)
        Call(ctx, base, memory_copy, hostAddress, Console(host), kAddressBytes);

    const auto RemovePlayers = [&] {
        for (uint32_t i = 0; int32_t(i) < PlayerNewsCount(); ++i)
        {
            // Those who are gone, and those whose place somebody else gets (+8)
            const uint32_t news = PlayerNews(i), player = Load32(news);
            if (IsSet(members + kPlayers16, player) && (Load32(news + 4) == kGone || Load8(news + 8) != 0))
                Call(ctx, base, session_clear_player, members, player);
        }
    };
    const auto RemoveConsoles = [&] {
        for (uint32_t i = 0; int32_t(i) < ConsoleNewsCount(); ++i)
        {
            const uint32_t news = ConsoleNews(i), console = Load32(news);
            if (!IsSet(members + kConsoles, console))
                continue;
            // Note how good the connection to it was. (The original goes from its place back to its number)
            if (const uint32_t connection = ConnectionTo(console); Load32(news + 4) == kGone && connection != kNone && Load32(session + 24) == 2)
            {
                const uint32_t connections = Load32(session + 8), number = connection * kConnectionBytes;
                if (Load8(connections + number + 4132) != 0 && Load8(connections + number + 4134) != 0)
                    Call(ctx, base, connection_note_results, connections, uint32_t(int32_t(number) / int32_t(kConnectionBytes)), 0u);
            }
            if (Load32(news + 4) != kGone && Load8(news + 12) == 0)
                continue;
            // With all players on it, up to four
            const uint32_t itsPlayers = Console(Load32(news)) + 260;
            for (uint32_t k = 0; k < 4; ++k)
                if (const uint32_t player = Load32(itsPlayers + k * 4); player != kNone)
                    Call(ctx, base, session_clear_player, members, player);
            Call(ctx, base, session_clear_console, members, Load32(news));
            if (Load32(news) == Load32(members + kOwnConsole))
                Store32(members + kOwnConsole, kNone);
        }
    };
    // Takes one console over that has come (+12), or changed (+80). Out: whether there was a place for it
    const auto TakeConsole = [&](uint32_t news) {
        const uint32_t console = Load32(news);
        if (Load8(news + 12) == 0)
            Store32(Console(console) + 36, Load32(news + 8));
        else if (!True(Call(ctx, base, session_place_add_console, members, console, Load32(news + 8), Load32(news + 72), news + 13,
                     h3::native::Whole{Load64(news + 56)}, h3::native::Whole{Load64(news + 64)}, Load32(news + 76))))
            return false;
        if (Load8(news + 80) == 0)
            return true;
        const uint32_t its = Console(console);
        Call(ctx, base, session_console_apply_change, its + 48, news + 88);
        // Tell the connection to it, too
        if (const uint32_t connection = ConnectionTo(console); connection != kNone)
        {
            if (Load8(kConnectionsAreNotTold) == 0)
            {
                const uint32_t isAwaited = Call(ctx, base, session_console_is_awaited, members, console);
                Store8(Connection(connection) + 2832, isAwaited);
            }
            const uint32_t to = Connection(connection), second = Load32(its + 180);
            Store32(to + 2836, Load32(its + 184));
            Store32(to + 2840, second);
        }
        return true;
    };
    const auto TakePlayer = [&](uint32_t news) {
        const uint32_t player = Load32(news);
        if (Load8(news + 8) != 0)
            Call(ctx, base, session_fill_player_place, members, player, news + 9, SignedShort(news + 18), SignedShort(news + 20),
                Load32(news + 24), uint32_t(Load8(news + 28)));
        if (Load8(news + 29) != 0)
        {
            Call(ctx, base, session_set_player_facts, members, player, Load32(news + 32), Load32(news + 36), news + 40, Load32(news + 312));
            Call(ctx, base, memory_copy, members + 4760 + player * kPlayerBytes, news + 240, 72u);
            NoteChange(Load32(members + kVersion) + 1);
        }
    };

    // News without an old version begin from nothing; otherwise they must belong to the version that is here. First those who are gone
    bool hasFailed = false;
    if (const uint32_t oldVersion = Load32(update + 12); oldVersion == kNone)
    {
        Call(ctx, base, session_members_clear, members);
        Store8(members + 19052, 1);
    }
    else if (oldVersion == Load32(members + kVersion))
    {
        RemovePlayers();
        RemoveConsoles();
    }
    else
        hasFailed = true;
    // How many places there are, and for whom
    if (Load8(update + 10160) != 0)
    {
        const uint32_t sessionNow = Load32(members);
        Store8(members + 29, Load8(update + 10173));
        const uint32_t third = Load8(update + 10172), second = Load32(update + 10168), first = Load32(update + 10164);
        Store8(members + 28, third);
        Store32(members + 24, second);
        Store32(members + 20, first);
        if (sessionNow != 0)
            Call(ctx, base, system_session_set_places, Load32(sessionNow + 426736), Load32(members + 20), second, third,
                uint32_t(Load8(members + 29)));
        NoteChange(Load32(members + kVersion) + 1);
    }
    // Now those who have come, and what has changed
    if (!hasFailed)
    {
        NoteChange(Load32(update + 8));
        for (uint32_t i = 0; int32_t(i) < ConsoleNewsCount() && !hasFailed; ++i)
            if (Load32(ConsoleNews(i) + 4) == kThere)
                hasFailed = !TakeConsole(ConsoleNews(i));
    }
    if (!hasFailed)
    {
        for (uint32_t i = 0; int32_t(i) < PlayerNewsCount(); ++i)
            if (Load32(PlayerNews(i) + 4) == kThere)
                TakePlayer(PlayerNews(i));
        // Who leads the group, and who is the host of the match. Both must be in the list
        if (Load8(update + 10136) != 0)
            Store32(members + 9520, Load32(update + 10140));
        const auto TakeConsoleNumber = [&](uint32_t news, uint32_t to) {
            if (Load8(news) == 0)
                return;
            if (const uint32_t console = Load32(news + 4); IsSet(members + kConsoles, console))
                Store32(to, console);
            else
                hasFailed = true;
        };
        TakeConsoleNumber(update + 10144, members + kLeader);
        TakeConsoleNumber(update + 10152, members + kHost);
    }
    // Which of the consoles is this one? It must be among them, and the host, too
    if (!hasFailed)
    {
        if (Load32(members + kOwnConsole) == kNone)
            for (uint32_t console = 0; console < 16; ++console)
            {
                if (!HasConsole(console) || !True(Call(ctx, base, network_addresses_are_same_console, Console(console), kTransportAddress)))
                    continue;
                Store32(members + kOwnConsole, console);
                break;
            }
        hasFailed = !HasConsole(Load32(members + kOwnConsole));
    }
    if (!hasFailed)
    {
        hasFailed = !HasConsole(Load32(members + kHost));
        Store32(members + kVersion, Load32(update + 8));
    }
    // The number made from the list must be the same as at the leading console
    if (!hasFailed)
        hasFailed = Call(ctx, base, session_membership_hash, kNone, members + kVersion) != Load32(update + 10176);
    if (!hasFailed && session != 0)
    {
        Store8(members + 19054, 1);
        hasFailed = !True(Call(ctx, base, user_storage_flush, members));
    }
    if (!hasFailed)
        return 1;
    // Something was wrong: begin again with a list that has only the old host and this console
    Call(ctx, base, session_members_clear, members);
    Store32(members + kHost, 0);
    const uint32_t now = Now(ctx, base);
    Call(ctx, base, session_place_add_console, members, 0u, 8u, 0u, hostAddress, 0u, 0u, now);
    Store32(members + kOwnConsole, 1);
    const uint32_t nowToo = Now(ctx, base), ownNumber = OwnNumber(ctx, base);
    Call(ctx, base, session_place_add_console, members, 1u, 8u, ownNumber, kTransportAddress, 0u, 0u, nowToo);
    if (session != 0)
        Call(ctx, base, session_become_only_host, session, Load32(session + 20) == 2 ? 1u : 0u);
    return 0;
})
