// Small parts of games with other people: which teams are ahead, the numbers and emblems of players, the usual value of several measurements,
// who hears whom, the film that is recorded, pieces of messages that come in one by one, and things that all other consoles have to forget.
//
// They call other functions of the game or change its memory, in the same order as the original.
// H3Native/README.md explains how to read these functions; names are guesses.

#include "cseries/whole_numbers.h"
#include "game/game_state_layout.h"
#include "objects/call_helpers.h"
#include "replace.h"
#include "types/menu_names.h"
#include "types/variables_films.h"
#include "types/variables_network.h"

#include <cstdint>

H3_GAME_FUNCTION(82082070, csstrncpy);  // strncpy
H3_GAME_FUNCTION(82084740, data_iterator_next);
H3_GAME_FUNCTION(821AD408, sprintf_path);
H3_GAME_FUNCTION(821BF810, texts_have_name);
H3_GAME_FUNCTION(821BFA40, text_list_read);
H3_GAME_FUNCTION(821CE428, bitstream_initialize);
H3_GAME_FUNCTION(821E1160, film_file_close);
H3_GAME_FUNCTION(821E32F0, sprintf_128);
H3_GAME_FUNCTION(822210E8, bitstream_reset);
H3_GAME_FUNCTION(8227E768, film_file_begin);
H3_GAME_FUNCTION(8229EC68, leaders_compare_teams);
H3_GAME_FUNCTION(823EEC58, message_read_head);
H3_GAME_FUNCTION(824155C8, kept_messages_drop_received);
H3_GAME_FUNCTION(8241BAC8, thing_set_state);
H3_GAME_FUNCTION(8246C9D0, network_session_get_player);
H3_GAME_FUNCTION(8246DB58, lobby_find_player);
H3_GAME_FUNCTION(824797A8, match_statistics_get);
H3_GAME_FUNCTION(8247BAB8, user_find_who_may_keep_films);
H3_GAME_FUNCTION(824CFF88, results_find_player);
H3_GAME_FUNCTION(8257EAD8, heap_get_or_make_room);
H3_GAME_FUNCTION(8258DEF0, memory_move);  // memmove
H3_GAME_FUNCTION(8258E090, memory_copy);  // memcpy
H3_GAME_FUNCTION(825901D0, text_find_last_letter);  // strrchr

namespace
{
    using namespace h3::native::objects::call_helpers;
    using namespace h3::native::vars;
    namespace menu = h3::native::menu;
    namespace objects = h3::native::objects;
    namespace ppc = h3::native::cseries::ppc;
    namespace tls = h3::native::game::tls;
    using h3::native::Call;
    using h3::native::GuestFrame;
    using h3::native::cseries::whole_numbers::Divide;
    using objects::Load16;
    using objects::Load32;
    using objects::Load8;
    using objects::ShiftBit;
    using objects::Single;
    using objects::TlsSlot;

    // The results of a match: 304 bytes for each player, from +1088 on {.., +38 the player's emblem, 8 bytes}
    constexpr uint32_t kResultSize = 304, kResults = 1088, kEmblem = 38;
}

// Works out the usual value of several measurements: puts them in order, leaves out some of the smallest and of the largest, and takes the
// average of the rest. So a single bad measurement doesn't count.
//   In:  r3 count: how many
//        r4 values: the measurements (whole numbers)
//   Out: r3 = their usual value
H3_REPLACE_INT(823DCC78, measurements_get_typical, {
    const uint32_t count = ctx.r3.u32, values = ctx.r4.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 544);
    const uint32_t sorted = frame.Address(16);
    // The settings begin with the part of them that is left out at each end
    Store64(frame.Address(0), uint64_t(int64_t(int32_t(count))));
    const double part = Real(Load32(kNetworkSpeedSettings));
    Store32(frame.Address(0), uint32_t(ppc::Fctiwz(Single(Single(double(int32_t(count))) * part))));
    const uint32_t leftOut = Load32(frame.Address(0));
    uint32_t kept = count;
    if (int32_t(leftOut) > 0)
    {
        // Put each one in its place between those that are there already, the smallest first
        uint32_t i = 0;
        for (; int32_t(i) < int32_t(count); ++i)
        {
            uint32_t place = i;
            for (; place > 0; --place)
            {
                const uint32_t before = Load32(sorted + (place - 1) * 4);
                if (int32_t(before) <= int32_t(Load32(values + i * 4)))
                    break;
                Store32(sorted + place * 4, before);
            }
            Store32(sorted + place * 4, Load32(values + i * 4));
        }
        // Without the first and the last ones
        kept = i - leftOut * 2;
        Call(ctx, base, memory_move, sorted, sorted + leftOut * 4, kept * 4);
    }
    else
        Call(ctx, base, memory_copy, sorted, values, count * 4);

    uint32_t sum = 0;
    for (uint32_t i = 0; int32_t(i) < int32_t(kept); ++i)
        sum += Load32(sorted + i * 4);
    return Divide(sum, kept);
})

// Finds the place of a team among the others.
//   In:  r3 the team
//        r4 list: the list that is made for the scoreboard {.., +64 the teams in their order, .., +122 (2 bytes) how many}
//        r5 order: 0 for the round, 1 for the match, others for the moment
//   Out: r3 = how many teams are ahead, twice; and 1 more if another one has just as many points
// (name unconfirmed)
H3_REPLACE_INT(8229F1F8, leaders_count_teams_ahead, {
    // By which rules teams are compared (bytes, 255 is the end). If the first rule finds no difference, the next one is asked. For the moment
    // there is no rule at all
    constexpr uint32_t kForMoment = 0x82041002, kForRound = 0x82041004, kForMatch = 0x8204100C, kEnd = 255;
    constexpr uint32_t kTeams = 64, kTeamCount = 122;
    constexpr int32_t kMostTeams = 8;
    const uint32_t team = ctx.r3.u32, list = ctx.r4.u32, order = ctx.r5.u32;
    GuestFrame frame(ctx, base, 80);
    const uint32_t rules = order == 0 ? kForRound : order == 1 ? kForMatch : kForMoment;
    uint32_t ahead = 0;
    bool hasEqual = false;
    for (int32_t i = 0; i < std::min(Short(list + kTeamCount), kMostTeams); ++i)
    {
        const uint32_t other = Load32(list + kTeams + uint32_t(i) * 4);
        if (other == team)
            continue;
        int32_t difference = 0;
        for (uint32_t rule = rules; difference == 0 && Load8(rule) != kEnd; ++rule)
            difference = int32_t(Call(ctx, base, leaders_compare_teams, team, other, uint32_t(Load8(rule)), 0u));
        // The list is in order: whoever comes behind this team doesn't matter
        if (difference < 0)
            break;
        if (difference > 0)
            ++ahead;
        else
            hasEqual = true;
    }
    return ahead * 2 + (hasEqual ? 1 : 0);
})

// Finds what is known about a player: in the lobby, else in the results of the last match, else in the running game.
//   In:  r3 player: the player's own number, 8 bytes
//   Out: r3 = the record, or 0
// (name unconfirmed)
H3_REPLACE_INT(824CE890, player_find_record, {
    constexpr uint32_t kIdentity = 8, kRecord = 80;  // in an entry of the table of players
    const uint32_t player = ctx.r3.u32;
    GuestFrame frame(ctx, base, 48);
    if (player == 0)
        return 0;
    // In the lobby
    const uint32_t place = Call(ctx, base, lobby_find_player, player);
    if (place != kNone)
        if (const uint32_t record = Call(ctx, base, network_session_get_player, place); record != 0)
            return record;
    // In the results
    const uint32_t results = Call(ctx, base, match_statistics_get);
    if (results != 0)
    {
        const int32_t index = int16_t(Call(ctx, base, results_find_player, results, player));
        const uint32_t record = results + kResults + uint32_t(index) * kResultSize;
        if (index != -1 && record != 0)
            return record;
    }
    // In the game
    const uint32_t entryAt = frame.Address(0), search = frame.Address(4);
    BeginTableSearch(search, TlsSlot(ctx, tls::kPlayers));
    while (true)
    {
        const uint32_t entry = Call(ctx, base, data_iterator_next, search);
        Store32(entryAt, entry);
        if (entry == 0)
            return 0;
        if (CompareBytes(entry + kIdentity, player, 8) == 0)
            return entry + kRecord;
    }
})

// Gives the emblem that a part of the page with a player's results shows: the player's own, that of the player whom they have killed most
// often, or that of the player by whom they were killed most often.
//   In:  r3 page: the page {.., +6808 the player's own numbers, .., +7080 (byte) they are there, .., +7088 whom the player has killed most
//          often, .., +7096 who has killed the player most often (places in the results, or -1)}
//        r4 part: the part {.., +64 its name, .., +212 bits, 32: it shows an emblem of a player}
//        r5 emblem: gets the emblem, 8 bytes
//   Out: r3 = 1 if there is one
// (name unconfirmed)
H3_REPLACE_INT(824CFDD8, results_page_get_emblem, {
    constexpr uint32_t kOwnNumbers = 6808, kHasOwnNumbers = 7080, kKilledMost = 7088, kKilledByMost = 7096;
    constexpr uint32_t kName = 64, kBits = 212, kShowsEmblem = 1 << 5;
    const uint32_t page = ctx.r3.u32, part = ctx.r4.u32, emblem = ctx.r5.u32;
    GuestFrame frame(ctx, base, 16);
    // Does this part show an emblem at all?
    if ((Load32(part + kBits) & kShowsEmblem) == 0)
        return 0;
    const uint32_t results = Call(ctx, base, match_statistics_get);
    const uint32_t name = Load32(part + kName);
    uint32_t numbers = 0;
    if (name == menu::kKilledEmblem || name == menu::kKilledByEmblem)
    {
        // Another player, from the results of the match
        if (results == 0)
            return 0;
        const uint32_t other = Load32(page + (name == menu::kKilledEmblem ? kKilledMost : kKilledByMost));
        if (other == kNone)
            return 0;
        numbers = results + kResults + other * kResultSize;
    }
    else if (Load8(page + kHasOwnNumbers) != 0)
        numbers = page + kOwnNumbers;
    if (numbers == 0)
        return 0;
    // Copy it, two bytes at a time as the original does
    for (uint32_t i = 0; i < 8; i += 2)
        Store16(emblem + i, Load16(numbers + kEmblem + i));
    return 1;
})

// Reads a text for the screen of a terminal.
//   In:  r3 texts: the list of texts, or -1
//        r4 line: which line, only for text 0
//        r5 text: which text: 0 the messages when the terminal is switched on, up to 11 lines; 1 to 13 the others, which have only line 0
//        r6 to: where the text goes, or 0 to ask only whether it is there
//   Out: r3 = 1 if the text is there
// (name unconfirmed)
H3_REPLACE_INT(82495E50, terminal_text_get_line, {
    constexpr uint32_t kMessageNames = 0x82024744, kTextNames = 0x82024770;  // "error0" to "error10"; "window0" to "window13"
    constexpr int32_t kMessages = 11, kTexts = 14;
    const uint32_t texts = ctx.r3.u32, to = ctx.r6.u32;
    const int32_t line = int16_t(ctx.r4.u32), text = int16_t(ctx.r5.u32);
    GuestFrame frame(ctx, base, 48);
    if (texts == kNone)
        return 0;
    // Every text has a name in the list of texts, and the terminal's numbers lead to it
    uint32_t name = kNone;
    if (text == 0 && line >= 0 && line < kMessages)
        name = Load32(kMessageNames + uint32_t(line) * 4);
    else if (text > 0 && text < kTexts && line == 0)
        name = Load32(kTextNames + uint32_t(text) * 4);
    if (name == kNone || !True(Call(ctx, base, texts_have_name, texts, name)))
        return 0;
    return to == 0 ? 1 : Call(ctx, base, text_list_read, texts, name, to);
})

// Forgets values that are shared with the other consoles, and tells whoever keeps each of them.
//   In:  r3 values: the shared values
//        r4 which: which ones, a bit for each of the 47 (8 bytes)
//   Out: r3 = a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(823F7940, party_note_changed_settings, {
    // Of each value: {its functions, .., +24 what is known about it (16 bytes), +40 its state}
    constexpr uint32_t kValues = 0x62A28, kValueCount = 47, kKnown = 24, kKnownSize = 16, kState = 40, kHasChanged = 56;
    const uint32_t values = ctx.r3.u32;
    const uint64_t which = ctx.r4.u64;
    GuestFrame frame(ctx, base, 64);
    for (uint32_t i = 0; i < kValueCount; ++i)
    {
        // Is this value asked for? Then empty it, and tell the one who keeps it
        if ((which >> i & 1) == 0)
            continue;
        const uint32_t value = Load32(values + kValues + i * 4);
        for (uint32_t k = 0; k < kKnownSize; ++k)
            Store8(value + kKnown + k, 0);
        Store32(value + kState, 0);
        CallMethod(ctx, base, value, kHasChanged);
    }
    return ctx.r3.u32;
})

// A shared thing is gone: notes that one of the other consoles has to hear of it.
//   In:  r3 sender: the shared things for this console: {.., +12 which console, .., +24 the list of things, .., +40 the things, 16 bytes each:
//          {(2 bytes) bits, 1: it was sent, +2 (2 bytes) the state, .., +8 what has changed}, .., +16424 a bit for each thing with news, ..,
//          +16564 how many have changed, +16568 how many went before the console knew them, +16572 how many it has to be told are gone}
//        r4 the thing
//   Out: r3 = the same as r3
// (name unconfirmed)
H3_REPLACE_INT(8241B9C0, thing_sender_tell_deleted, {
    enum States : uint32_t { kUnused, kNew, kOnItsWay, kKnown };
    constexpr uint32_t kHasChanged = 16564, kWentUnknown = 16568, kIsGone = 16572;
    uint32_t sender = ctx.r3.u32;
    const uint32_t thing = ctx.r4.u32, number = thing & 0x3FF;
    GuestFrame frame(ctx, base, 32);
    // In the list, a thing has a bit for each console that must still hear of its end
    const uint32_t mustHear = Load32(sender + 24) + (number + 17) * 4 + 2;
    const uint32_t entry = sender + 40 + number * 16;
    if (Load16(entry + 2) == kNew)
    {
        // It never went to that console: nothing to tell
        if ((Load16(entry) & 1) == 0)
        {
            sender = Call(ctx, base, thing_set_state, sender, thing, kUnused);
            Store32(sender + kWentUnknown, Load32(sender + kWentUnknown) + 1);
            return sender;
        }
        sender = Call(ctx, base, thing_set_state, sender, thing, kKnown);
    }
    const uint32_t console = ShiftBit(Load32(sender + 12));
    Store16(mustHear, Load16(mustHear) | console);
    if (Load16(entry + 2) != kKnown)
        return sender;
    // Its changes don't matter any more, only that it is gone
    const uint32_t news = sender + 16424 + (number >> 6) * 8;
    const uint64_t bit = 1ull << (number & 63);
    if (Load32(entry + 8) != 0)
    {
        Store32(sender + kHasChanged, Load32(sender + kHasChanged) - 1);
        Store64(news, Load64(news) & ~bit);
    }
    Store32(sender + kIsGone, Load32(sender + kIsGone) + 1);
    Store64(news, Load64(news) | bit);
    return sender;
})

// Keeps one piece of a message until all of them have come. Pieces can come in any order, and more than once.
//   In:  r3 messages: what is kept for one connection {.., +8 (byte) the other side has begun the connection, .., +16 the kinds of messages,
//          .., +60 how many pieces it can hold, +64 the newest number, +68 the last one that was taken, .., +80 the end of a ring of places,
//          +84 the first piece, +88 the last one, .., +96 how much memory they need}
//        r4 number: the number of the piece
//        r5 isLast: 1 if its message ends with it
//        r6 bitCount, r7 byteCount: how large it is
//        r8 bits: what it contains
//   Out: r3 = 0 if there is no room for it
// (name unconfirmed)
H3_REPLACE_INT(824163C0, kept_messages_put_piece, {
    constexpr uint32_t kHasBegun = 8, kKinds = 16, kMost = 60, kNewest = 64, kTaken = 68, kRingEnd = 80, kFirst = 84, kLast = 88, kMemory = 96;
    // A piece: {(byte) bits, +1 (byte) how many bytes, +2 (2 bytes) how many bits, +4 the next one, +8 the contents}
    constexpr uint32_t kPieceSize = 40, kNext = 4, kHasCome = 1, kEndsMessage = 2;
    constexpr uint32_t kConnectEstablish = 6, kMostBytes = 0x10000, kReading = 3;
    const uint32_t messages = ctx.r3.u32, number = ctx.r4.u32, bitCount = ctx.r6.u32, byteCount = ctx.r7.u32, bits = ctx.r8.u32;
    const bool isLast = True(ctx.r5.u32);
    GuestFrame frame(ctx, base, 256);

    // The first of all messages, and it is "connect-establish": the other side begins anew, so what has come before is worth nothing
    if (number == 1 && isLast)
    {
        const uint32_t kind = frame.Address(0), size = frame.Address(4), stream = frame.Address(16);
        Call(ctx, base, bitstream_initialize, stream, bits + 4, kMostBytes);
        Call(ctx, base, bitstream_reset, stream, kReading);
        if (True(Call(ctx, base, message_read_head, Load32(messages + kKinds), stream, kind, size)) && Load32(kind) == kConnectEstablish)
        {
            Call(ctx, base, kept_messages_drop_received, messages);
            Store8(messages + kHasBegun, 1);
        }
    }

    // It has come before, and was taken already
    if (int32_t(number) <= int32_t(Load32(messages + kTaken)))
        return 1;

    uint32_t piece = 0;
    if (int32_t(Load32(messages + kNewest)) < int32_t(number))
    {
        // It is newer than all others: make empty places up to its number
        do
        {
            if (int32_t(Load32(messages + kNewest) - Load32(messages + kTaken)) >= int32_t(Load32(messages + kMost)))
                return 0;
            const uint32_t newest = Load32(messages + kNewest);
            if (int32_t(newest + 1) > int32_t(newest))
            {
                Store32(messages + kRingEnd, Load32(messages + kRingEnd) + 1);
                Store32(messages + kNewest, newest + 1);
            }
            piece = Call(ctx, base, heap_get_or_make_room, Load32(kNetworkHeap), kPieceSize);
            if (piece == 0)
                return 0;
            Store32(messages + kMemory, Load32(messages + kMemory) + kPieceSize);
            Store32(piece + kNext, 0);
            if (Load32(messages + kFirst) == 0)
                Store32(messages + kFirst, piece);
            else
                Store32(Load32(messages + kLast) + kNext, piece);
            Store32(messages + kLast, piece);
            Store32(piece, 0);
            Store32(piece + kNext, 0);
        } while (int32_t(Load32(messages + kNewest)) < int32_t(number));
    }
    else
    {
        // Its place is there already: go to it from the first one
        uint32_t at = Load32(messages + kTaken) + 1;
        if (int32_t(number) < int32_t(at))
            return 0;
        piece = Load32(messages + kFirst);
        for (; int32_t(at) <= int32_t(Load32(messages + kNewest)) && at != number; ++at)
            piece = Load32(piece + kNext);
        if (piece == 0)
            return 0;
    }

    if ((Load8(piece) & kHasCome) == 0)
    {
        const uint32_t marks = Load8(piece) | kHasCome;
        Store8(piece, marks);
        Store8(piece, isLast ? marks | kEndsMessage : marks & ~kEndsMessage);
        Store16(piece + 2, bitCount);
        Store8(piece + 1, byteCount);
        Call(ctx, base, memory_copy, piece + 8, bits, byteCount);
    }
    return 1;
})

// Sets which players hear one other player through their headset, and tells the console's part for headsets.
//   In:  r3 is not used
//        r4 listeners: the players who hear the talker, a bit for each
//        r5 talker: the player who talks
//   Out: r3 = a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(824225D8, voice_set_headset_listeners, {
    constexpr uint32_t kHeadsets = kVoiceNotes + 388;  // for each player one bit for every other whom they hear
    constexpr uint32_t kPlayers = kVoices + 180, kPlayerCount = 16, kPlayerSize = 36;
    constexpr uint32_t kUser = 0, kBits = 12, kIsHere = 2, kHearsHim = 8;  // in an entry of a player
    constexpr uint32_t kIsKnown = kVoices + 953;
    constexpr uint32_t kUsers = 4;
    constexpr uint32_t kSetPriority = 80, kIsHeard = 0, kIsNotHeard = kNone;  // a function of the part for headsets, and what it is told
    constexpr uint64_t kPlayerNumbers = 0xBEEFCAFE00000000;  // instead of the players' real numbers it gets these, with their place behind
    const uint32_t listeners = ctx.r4.u32, talker = ctx.r5.u32, talkerBit = ShiftBit(talker);
    GuestFrame frame(ctx, base, 80);

    // Which of the listeners sit at this console?
    uint32_t users = 0;
    for (uint32_t i = 0; i < kPlayerCount; ++i)
    {
        const uint32_t player = kPlayers + i * kPlayerSize, heard = kHeadsets + i * 4;
        const bool isHere = Load8(kIsKnown) != 0 && (Load8(player + kBits) & kIsHere) != 0;
        const uint32_t user = isHere ? Load32(player + kUser) : kNone;
        if ((listeners >> i & 1) == 0)
        {
            Store32(heard, Load32(heard) & ~talkerBit);
            continue;
        }
        Store32(heard, Load32(heard) | talkerBit);
        if (user != kNone)
            users |= ShiftBit(user);
    }

    for (uint32_t user = 0; user < kUsers; ++user)
    {
        if (Load8(kIsKnown) == 0)
            continue;
        const bool hears = (users >> user & 1) != 0;
        const uint32_t whoHears = kPlayers + talker * kPlayerSize + kHearsHim;
        const bool isReady = Load8(kVoiceEngineIsReady) != 0;
        Store32(whoHears, hears ? Load32(whoHears) | 1u << user : Load32(whoHears) & ~(1u << user));
        if (isReady)
            CallMethod(ctx, base, Load32(kVoiceEngine), kSetPriority, h3::native::Whole{kPlayerNumbers | uint64_t(int64_t(int32_t(talker)))}, user,
                hears ? kIsHeard : kIsNotHeard);
    }
    return ctx.r3.u32;
})

// Begins to record a film of the match, if the match wants one: a file of its own, whose name is made of the level's name and the number of
// the match.
//   Out: r3 = 1 if a film is recorded
// (name unconfirmed)
H3_REPLACE_INT(823A03F8, simulation_begin_film, {
    constexpr uint32_t kIsRecording = kSimulation + 16;  // (byte)
    // How the match is set up: {.., +8 its number (8 bytes, only the upper half is used here), .., +36 the path of the level, .., +306 (byte)
    // a film is wanted}
    constexpr uint32_t kOptions = 16, kNumber = 8, kLevel = 36, kWantsFilm = 306;
    constexpr uint32_t kNameFormat = 0x8204421C;  // "%s_%08X"
    constexpr uint32_t kFileFormat = 0x8203CF00, kFolder = 0x8203E674, kKind = 0x8203E688;  // "%s\\%s_%s.temp", "cache1:\\autosave", "asq"
    constexpr uint32_t kFilmNameSize = 64, kLevelNameSize = 8;
    GuestFrame frame(ctx, base, 464);
    const uint32_t options = TlsSlot(ctx, kGame) + kOptions;
    // The one before is still going on
    if (Load8(kIsRecording) != 0)
    {
        Call(ctx, base, film_file_close);
        Store8(kIsRecording, 0);
    }
    if (Load8(options + kWantsFilm) == 0)
        return 0;

    // The name: the first letters of the level's name without its folders, and the number
    const uint32_t levelName = frame.Address(0), fileName = frame.Address(16), name = frame.Address(144);
    Store8(name, 0);
    const uint32_t optionsNow = TlsSlot(ctx, kGame) + kOptions;
    const uint32_t path = optionsNow + kLevel, lastSlash = Call(ctx, base, text_find_last_letter, path, uint32_t('\\'));
    Call(ctx, base, csstrncpy, levelName, lastSlash != 0 ? lastSlash + 1 : path, kLevelNameSize);
    Store8(levelName + kLevelNameSize - 1, 0);
    Call(ctx, base, sprintf_path, name, kNameFormat, levelName, Load32(optionsNow + kNumber));

    uint32_t hasBegun = 0;
    if (Load32(kFilmFile) == kNone)
    {
        Store8(fileName, 0);
        Call(ctx, base, sprintf_128, fileName, kFileFormat, kFolder, kKind, name);
        const uint32_t user = Call(ctx, base, user_find_who_may_keep_films);
        hasBegun = Call(ctx, base, film_file_begin, kFilmFile, fileName, options, user);
        if (True(hasBegun))
        {
            Call(ctx, base, csstrncpy, kFilm, name, kFilmNameSize);
            Store8(kFilm + kFilmNameSize - 1, 0);
        }
        else
            Store8(kFilm, 0);
    }
    Store8(kIsRecording, hasBegun);
    if (True(hasBegun))
        return 1;
    Call(ctx, base, film_file_close);
    return 0;
})
