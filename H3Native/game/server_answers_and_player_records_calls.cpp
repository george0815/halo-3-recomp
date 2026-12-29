// Functions for microphones, for reading the text files that the server sends, for requests to the server, and for packing the look and
// the ranks of players into messages.
//
// They call other functions of the game or change its memory, in the same order as the original.
// H3Native/README.md explains how to read these functions; names are guesses.

#include "objects/call_helpers.h"
#include "replace.h"
#include "types/variables_network.h"
#include "types/variables_sound.h"

#include <algorithm>
#include <bit>
#include <cmath>
#include <cstdint>

H3_GAME_FUNCTION(82080618, game_in_progress);
H3_GAME_FUNCTION(820807A0, game_is_playback);
H3_GAME_FUNCTION(82082070, csstrncpy);
H3_GAME_FUNCTION(820846A8, lock_take);
H3_GAME_FUNCTION(820847D0, lock_release);
H3_GAME_FUNCTION(8208A238, network_player_is_talking);
H3_GAME_FUNCTION(8208A410, ustrlen);
H3_GAME_FUNCTION(82095DB8, time_get_seconds);
H3_GAME_FUNCTION(82098258, simulation_is_not_in_step);
H3_GAME_FUNCTION(8213EC40, voice_begin);
H3_GAME_FUNCTION(821AAF98, string_length_256);
H3_GAME_FUNCTION(821AB440, utf8_string_to_wide);
H3_GAME_FUNCTION(821AE0C8, file_set_position);
H3_GAME_FUNCTION(821AE220, file_read_bytes);
H3_GAME_FUNCTION(821AE380, file_get_size_by_name);
H3_GAME_FUNCTION(821CE428, bitstream_initialize);
H3_GAME_FUNCTION(82211440, text_get_length_up_to_1024);
H3_GAME_FUNCTION(82220330, bits_write_name);
H3_GAME_FUNCTION(82220A50, bits_read_name);
H3_GAME_FUNCTION(822210E8, bitstream_reset);
H3_GAME_FUNCTION(82221228, bitstream_write_memory);
H3_GAME_FUNCTION(822212E0, bitstream_read_raw);
H3_GAME_FUNCTION(82221398, bitstream_write_bool);
H3_GAME_FUNCTION(82221480, bitstream_write_bits);
H3_GAME_FUNCTION(82221648, bitstream_read_bool);
H3_GAME_FUNCTION(82221768, bitstream_read_bits);
H3_GAME_FUNCTION(82288518, sound_make_mix_voice);
H3_GAME_FUNCTION(823C0968, network_player_flag_1);
H3_GAME_FUNCTION(823C09B8, network_player_flag_2);
H3_GAME_FUNCTION(823C2C00, voice_players_may_speak);
H3_GAME_FUNCTION(823C2F70, voice_get_playlist_rules);
H3_GAME_FUNCTION(823C3820, text_reader_next_line);
H3_GAME_FUNCTION(823C3FF0, text_cut_spaces_at_end);
H3_GAME_FUNCTION(823C4068, text_reader_line_begins_with);
H3_GAME_FUNCTION(823C4130, network_address_initialize);
H3_GAME_FUNCTION(823C4898, text_print_1536);
H3_GAME_FUNCTION(823C4900, text_get_length_up_to_1536);
H3_GAME_FUNCTION(823C4B20, statistics_rank_players);
H3_GAME_FUNCTION(823C5360, statistics_make_report_head);
H3_GAME_FUNCTION(823C54E8, statistics_describe_player);
H3_GAME_FUNCTION(823C5600, statistics_write_players);
H3_GAME_FUNCTION(823C7DB0, broadcast_reply_read);
H3_GAME_FUNCTION(823C83C0, bitstream_write_player_rank);
H3_GAME_FUNCTION(823C8438, bitstream_read_player_rank);
H3_GAME_FUNCTION(823C84D8, bitstream_write_playlist_record);
H3_GAME_FUNCTION(823C8568, bitstream_read_playlist_record);
H3_GAME_FUNCTION(823C9170, bitstream_write_player_look);
H3_GAME_FUNCTION(823C9288, bitstream_read_player_look);
H3_GAME_FUNCTION(824052C0, web_cache_stop_entry);
H3_GAME_FUNCTION(8241DFA0, microphone_is_used);
H3_GAME_FUNCTION(8241E480, voice_piece_add);
H3_GAME_FUNCTION(8241F0F0, voice_get_consoles_for_players);
H3_GAME_FUNCTION(8241FFC0, voice_is_recent);
H3_GAME_FUNCTION(82422EA0, search_answer_is_valid);
H3_GAME_FUNCTION(8258E090, memory_copy);
H3_GAME_FUNCTION(8258E5C0, memory_fill);  // memset
H3_GAME_FUNCTION(82591BA8, game_atoi);
H3_GAME_FUNCTION(82591EE0, game_strtoul);
H3_GAME_FUNCTION(826C0108, sound_voice_enable_effect);
H3_GAME_FUNCTION(826C01C0, sound_voice_submit_packet);
H3_GAME_FUNCTION(826C06D8, XAudioCreateSourceVoice);

namespace
{
    using namespace h3::native::objects::call_helpers;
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
    using objects::Single;
    using objects::TlsSlot;

    // Places in the game's memory
    constexpr uint32_t kSettingTables = 0x82026BC8;  // the lists that translate the settings for the network
    constexpr uint32_t kEndSlotText = 0x82045088;  // the text "EndSlot"
    constexpr uint32_t kGetRequestText = 0x82045198;  // the format of a request that fetches something
    constexpr uint32_t kPostFunctions = 0x820451C8;  // the functions of a request that sends something
    constexpr uint32_t kWebCacheNumbers = 0x827B0EDC;  // the number of each entry
    constexpr uint32_t kVoiceGroup = 0x8280A22C;  // the group of sound to which all voices belong
    constexpr uint32_t kVoiceEffectSettings = 0x8280A232;  // in the memory for voices: the settings of the effect for all voices (name unconfirmed)

    // The head of the report about a match, 40 bytes: which playlist; settings of the playlist; whether it is one at all, is ranked, and has
    // teams; how many teams or players took part; how long the match was
    constexpr uint32_t kPlaylist = 0, kSetting = 4, kSetting2 = 8, kSetting3 = 12, kSetting4 = 16, kSetting5 = 20, kIsInPlaylist = 24, kIsRanked = 25;
    constexpr uint32_t kHasTeams = 26, kTeamCount = 28, kPlayerCount = 32, kLength = 36;

    // Looks for the next line that begins with a name, and moves the reader {the text, +4 the place now, +8 the size} there. The frame keeps
    // copies of the present line and, behind it, of the name, at most 1023 letters each.
    bool FindLine(PPCContext& ctx, uint8_t* base, const GuestFrame& frame, uint32_t reader, uint32_t name)
    {
        constexpr uint32_t kLetters = 1024;
        const uint32_t line = frame.Address(0), wanted = frame.Address(kLetters);
        const auto TakeLine = [&]
        {
            Call(ctx, base, csstrncpy, line, Load32(reader + 4), kLetters);
            Store8(line + kLetters - 1, 0);
        };
        const auto HasName = [&] { return True(Call(ctx, base, text_reader_line_begins_with, line, wanted)); };
        Call(ctx, base, csstrncpy, wanted, name, kLetters);
        Store8(wanted + kLetters - 1, 0);
        Store8(line, 0);
        TakeLine();
        // Go from line to line until one begins with the name
        while (!HasName() && True(Call(ctx, base, text_reader_next_line, reader)))
            TakeLine();
        return HasName();
    }

    // The same, but the reader stands behind the name then
    bool FindBehindName(PPCContext& ctx, uint8_t* base, const GuestFrame& frame, uint32_t reader, uint32_t name)
    {
        if (!FindLine(ctx, base, frame, reader, name))
            return false;
        // Never go past the end of the text, even if the line is cut off
        const uint32_t end = Load32(reader) + Load32(reader + 8), lineAt = Load32(reader + 4);
        const auto BehindName = [&] { return lineAt + Call(ctx, base, text_get_length_up_to_1024, frame.Address(1024)); };
        Store32(reader + 4, BehindName() > end ? end : BehindName());
        return true;
    }

    // Copies the rest of the line, at most 1023 letters and without the spaces at its end, and moves the reader to the next line
    void TakeRestOfLine(PPCContext& ctx, uint8_t* base, uint32_t reader, uint32_t text)
    {
        const uint32_t rest = Load32(reader + 4);
        Store8(text, 0);
        Call(ctx, base, text_reader_next_line, reader);
        const uint32_t size = std::min(Load32(reader + 4) - rest + 1, 1024u);
        Call(ctx, base, csstrncpy, text, rest, size);
        Store8(text + size - 1, 0);
        Call(ctx, base, text_cut_spaces_at_end, text);
    }
}

// Says whether a player at this console speaks now, and may be heard by another player.
//   In:  r3 controller: the controller of the player who speaks
//        r4 listener: the other player
//   Out: r3 = 1 or 0
H3_REPLACE_INT(823C0DF8, controller_may_speak_to_player, {
    const uint32_t controller = ctx.r3.u32, listener = ctx.r4.u32;
    GuestFrame frame(ctx, base, 32);
    const uint32_t isTalking = Call(ctx, base, network_player_is_talking, controller);
    if (True(isTalking))
    {
        // 20 bytes for each of the four controllers: which player speaks there
        const uint32_t player = Load32(kVoiceUserPlayers + controller * 20);
        if (player != kNone)
            return Call(ctx, base, voice_players_may_speak, player, listener);
    }
    return 0;
})

// Gives who may speak with whom before a match that the server has put together, as its playlist says.
//   Out: r3 = 0 nobody, 3 all, 4 only friends
// (name unconfirmed)
H3_REPLACE_INT(823C19B8, voice_get_rules_from_playlist, {
    GuestFrame frame(ctx, base, 32);
    const uint32_t isFound = Call(ctx, base, voice_get_playlist_rules, frame.Address(0));
    if (True(isFound))
    {
        const uint32_t kind = Load32(frame.Address(0));
        if (kind <= 3)
        {
            // +13 is a mark of the playlist itself: with it, only friends
            if (kind == 0)
                return ((uint32_t(Load8(frame.Address(13))) != 0 ? 1u : 0u)) + 3;
            if (kind == 1)
                return 3;
            if (kind == 2)
                return 4;
        }
    }
    return 0;
})

// Gives who may speak with whom in a match that the server has put together, as its playlist says.
//   Out: r3 = 0 nobody, 1 as the rules of the game say, 2 only those who are on each other's list
// (name unconfirmed)
H3_REPLACE_INT(823C1A80, voice_get_team_rules_from_playlist, {
    GuestFrame frame(ctx, base, 32);
    const uint32_t isFound = Call(ctx, base, voice_get_playlist_rules, frame.Address(0));
    if (True(isFound))
    {
        // +0 is the choice before a match, +4 in it, +8 after it
        const uint32_t kind = Load32(frame.Address(4));
        if (kind <= 3)
        {
            if (kind == 0 || kind == 1)
                return 1;
            if (kind == 2)
                return 2;
        }
    }
    return 0;
})

// Lets the console take up what is said at a controller.
//   In:  r3 the controller
//        r4 isLeftOut: 1 to do nothing
//   Out: r3 = 1 if it went well
// (name unconfirmed)
H3_REPLACE_INT(823C2598, microphone_begin, {
    const uint32_t controller = ctx.r3.u32, isLeftOut = ctx.r4.u32;
    GuestFrame frame(ctx, base, 32);
    // Without the part for voices there is nothing that could listen
    if (True(isLeftOut))
        return 1;
    if (Load8(kVoiceEngineIsReady) == 0)
        return 0;
    const uint32_t engine = Load32(kVoiceEngine);
    // Place 8 in the engine's functions: take up what is said here. Numbers below 0 are errors
    const uint32_t code = CallMethod(ctx, base, engine, 32, controller);
    if (int32_t(code) >= 0)
        return 1;
    return 0;
})

// Puts pieces of a voice (10 bytes each) into the queue that is sent to the other consoles. In a match a player is only heard as the
// rules say.
//   In:  r3 controller: the controller of the player who speaks
//        r4 the pieces
//        r6 count: how many
//   Out: r3 = a leftover
H3_REPLACE_INT(823C28B0, microphone_send_pieces, {
    constexpr uint32_t kControllerBytes = 20, kPieceBytes = 10, kQueueBytes = 432;
    const uint32_t controller = ctx.r3.u32, pieces = ctx.r4.u32, count = ctx.r6.u32, offset = controller * kControllerBytes;
    GuestFrame frame(ctx, base, 64);

    // Can this controller speak at all? It needs a player that hasn't been made silent
    if (Load8(kVoicesAreReady) == 0 || (Load8(kVoiceUsers + offset) & 1) == 0)
        return ctx.r3.u32;
    const uint32_t player = Load32(kVoiceUserPlayers + offset);
    if (player == kNone || True(Call(ctx, base, network_player_flag_1, player)) || True(Call(ctx, base, network_player_flag_2, player)))
        return ctx.r3.u32;

    // Who listens? First a bit for each player, then from them a bit for each console
    const uint32_t listeners = Call(ctx, base, microphone_is_used, kMicrophonesAreReady, player);
    if (listeners == 0)
        return ctx.r3.u32;
    const uint32_t isMarkedAt = frame.Address(0), consolesAt = frame.Address(4);
    Store16(consolesAt, 0);
    Store16(consolesAt + 2, 0);
    Store8(isMarkedAt, 0);
    Call(ctx, base, voice_get_consoles_for_players, kVoiceRouterIsReady, listeners, consolesAt);
    if (Load16(consolesAt) == 0)
        return ctx.r3.u32;

    // The pieces carry a mark if this player may be heard now
    const auto MayBeHeard = [&]() {
        if (True(Call(ctx, base, simulation_is_not_in_step)))
            return true;  // no match is running
        if (!True(Call(ctx, base, game_in_progress)))
            return false;
        if (True(Call(ctx, base, game_is_playback)))
            return true;  // a film is played
        const uint32_t mode = Load32(TlsSlot(ctx, kGame) + 16);
        if (mode != 2)
            return mode == 1;  // always in the campaign
        // In a match: who has spoken just now, or has a bit of its own
        const bool isRecent = True(Call(ctx, base, voice_is_recent, kVoiceNotes, player));
        return isRecent || (Load8(kVoiceNotes) != 0 && (ShiftBit(player) & Load32(kVoiceTalkers)) != 0);
    };
    if (MayBeHeard())
        Store8(isMarkedAt, 1);

    // Into the queue of this player, one after the other
    for (int32_t i = 0; i < int32_t(count); ++i)
        if (Load8(kVoicePacketsAreReady) != 0)
            Call(ctx, base, voice_piece_add, kVoicePackets + player * kQueueBytes, 0u, pieces + uint32_t(i) * kPieceBytes, kPieceBytes,
                consolesAt, isMarkedAt);
    return ctx.r3.u32;
})

// Makes one source in the sound engine for each of the 16 voices, and one group to which they all send.
//   Out: r3 = what the called function leaves
H3_REPLACE_INT(823C2A98, voice_sources_begin, {
    constexpr uint32_t kVoices = 16, kOutputSize = 8, kEffectBytes = 84;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 400);
    // One source for each voice: {the source, +4 (byte) is it in use}
    for (uint32_t voice = 0; voice < kVoices; ++voice)
    {
        const uint32_t source = Call(ctx, base, sound_make_mix_voice, kSoundEffectSteps, voice), output = kVoiceOutputs + voice * kOutputSize;
        Store32(output, source);
        Call(ctx, base, sound_voice_enable_effect, source, 0u, 0u);
        Store8(output + 4, 0);
    }
    // Which channel goes where: one entry {(byte) from the channel, +1 (byte) to the channel, +4 how loud}, and its list {(byte) how many, +4 the
    // entries}
    const uint32_t channel = frame.Address(0), channels = frame.Address(16), outputs = frame.Address(224), outputList = frame.Address(8);
    Store8(channel, 0);
    Store8(channel + 1, 0);
    StoreFloat(channel + 4, Real(kZero));
    Store8(channels, 1);
    Store32(channels + 4, channel);
    // To whom the group sends: the 16 sources {the source, +4 its channels}
    for (uint32_t voice = 0; voice < kVoices; ++voice)
    {
        Store32(outputs + voice * 8, Load32(kVoiceOutputs + voice * kOutputSize));
        Store32(outputs + voice * 8 + 4, channels);
    }
    Store8(outputList, kVoices);
    Store32(outputList + 4, outputs);
    // The settings of the group, and the group itself
    const uint32_t settings = frame.Address(32);
    SetToZero(settings, 92);
    Store8(settings, 2);
    Store8(settings + 4, 1);
    Store32(settings + 8, 1);
    Store8(settings + 57, kVoices);
    Store8(settings + 58, 1);
    Store8(settings + 59, 1);
    Store32(settings + 68, 0);
    Store32(settings + 72, outputList);
    Call(ctx, base, XAudioCreateSourceVoice, settings, kVoiceGroup);
    // It gets a piece of sound that is repeated without end {the sound, +4 .., +8 how often: -1, ..}
    const uint32_t piece = frame.Address(128);
    Call(ctx, base, memory_fill, piece + 4, 0u, kEffectBytes);
    const uint32_t group = Load32(kVoiceGroup);
    Store32(piece, kVoiceEffectSettings);
    Store32(piece + 4, 1);
    Store32(piece + 8, kNone);
    Store32(piece + 12, 0);
    Store32(piece + 16, 1);
    Store32(piece + 84, 0);
    Call(ctx, base, voice_begin, group, 0u);
    return Call(ctx, base, sound_voice_submit_packet, Load32(kVoiceGroup), piece, 0u);
})

// Stops the request of a search for games, and forgets its answer.
//   In:  r3 search: the state of the search: +1648 the number of the request
//   Out: r3 = what the called function leaves
H3_REPLACE_INT(823C3690, search_request_cancel, {
    const uint32_t search = ctx.r3.u32;
    GuestFrame frame(ctx, base, 32);
    constexpr uint32_t kLockOfNetwork = 50, kEntries = 128, kEntryBytes = 180;
    const uint32_t number = Load32(search + 1648);
    // From here on, no other thread may change it
    Call(ctx, base, lock_take, kLockOfNetwork);
    if (Load8(kWebCache) != 0)
        for (uint32_t i = 0; i < kEntries; ++i)
            if (Load32(kWebCacheNumbers + i * kEntryBytes) == number)
            {
                // This entry belongs to the request: the server's answer isn't wanted any more
                Call(ctx, base, web_cache_stop_entry, kWebCache, i);
                break;
            }
    const uint32_t last = Call(ctx, base, lock_release, kLockOfNetwork);
    Store32(search + 1648, kNone);
    Store32(search + 1640, 0);
    return last;
})

// Goes to the beginning of the next line in a text.
//   In:  r3 reader: +0 the text, +4 the place now, +8 the size
//   Out: r3 = 1 if a line has ended
H3_REPLACE_INT(823C3820, text_reader_next_line, {
    const uint32_t reader = ctx.r3.u32;
    // First go to the end of this line (13 or 10), then over all line ends that follow
    bool hasEnded = false;
    while (Load32(reader + 4) < Load32(reader) + Load32(reader + 8))
    {
        const uint32_t letter = Load8(Load32(reader + 4));
        const bool isEnd = letter == '\r' || letter == '\n';
        // The end was seen already: the first other letter is where the next line begins
        if (hasEnded && !isEnd)
            return 1;
        hasEnded = isEnd;
        Store32(reader + 4, Load32(reader + 4) + 1);
    }
    return hasEnded ? 1 : 0;
})

// Goes to the end of the current part of the list of shared files, which is the line "EndSlot".
//   In:  r3 reader: +0 the text, +4 the place now, +8 the size
//   Out: r3 = 1 if it was found
H3_REPLACE_INT(823C38B8, text_reader_skip_slot, {
    const uint32_t reader = ctx.r3.u32;
    GuestFrame frame(ctx, base, 2080);
    if (!FindLine(ctx, base, frame, reader, kEndSlotText))
        return 0;
    // The next part begins with the line after it
    Call(ctx, base, text_reader_next_line, reader);
    return 1;
})

// Looks for a line that begins with a name, and gives the number behind the name.
//   In:  r3 reader: +0 the text, +4 the place now, +8 the size
//        r4 the name
//        r5 number: gets the number
//   Out: r3 = 1 if it was found
H3_REPLACE_INT(823C39A8, text_reader_get_number, {
    const uint32_t reader = ctx.r3.u32, name = ctx.r4.u32, number = ctx.r5.u32;
    GuestFrame frame(ctx, base, 2096);
    if (!FindBehindName(ctx, base, frame, reader, name))
        return 0;
    Store32(number, Call(ctx, base, game_atoi, Load32(reader + 4)));
    // The next search begins with the line after it
    Call(ctx, base, text_reader_next_line, reader);
    return 1;
})

// Looks for a line that begins with a name, and gives the number without sign behind the name.
//   In:  r3 reader: +0 the text, +4 the place now, +8 the size
//        r4 the name
//        r5 number: gets the number
//   Out: r3 = 1 if it was found
H3_REPLACE_INT(823C3AC8, text_reader_get_unsigned_number, {
    const uint32_t reader = ctx.r3.u32, name = ctx.r4.u32, number = ctx.r5.u32;
    GuestFrame frame(ctx, base, 2096);
    if (!FindBehindName(ctx, base, frame, reader, name))
        return 0;
    // In the usual way of writing, to the base of 10
    Store32(number, Call(ctx, base, game_strtoul, Load32(reader + 4), 0u, 10u));
    // The next search begins with the line after it
    Call(ctx, base, text_reader_next_line, reader);
    return 1;
})

// Looks for a line that begins with a name, and gives the text behind the name with two bytes for each letter.
//   In:  r3 reader: +0 the text, +4 the place now, +8 the size
//        r4 the name
//        r5 result: gets the text
//        r6 size: for how many letters there is room
//   Out: r3 = 1 if it was found
H3_REPLACE_INT(823C3D10, text_reader_get_wide_text, {
    const uint32_t reader = ctx.r3.u32, name = ctx.r4.u32, result = ctx.r5.u32, size = ctx.r6.u32;
    GuestFrame frame(ctx, base, 3136);
    if (!FindBehindName(ctx, base, frame, reader, name))
        return 0;
    const uint32_t text = frame.Address(2048);
    TakeRestOfLine(ctx, base, reader, text);
    // As letters of 16 bits
    Call(ctx, base, utf8_string_to_wide, text, result, size);
    return 1;
})

// Looks for a line that begins with a name, and gives the text behind the name.
//   In:  r3 reader: +0 the text, +4 the place now, +8 the size
//        r4 the name
//        r5 result: gets the text
//        r6 size: for how many letters there is room
//   Out: r3 = 1 if it was found
H3_REPLACE_INT(823C3E78, text_reader_get_text, {
    const uint32_t reader = ctx.r3.u32, name = ctx.r4.u32, result = ctx.r5.u32, size = ctx.r6.u32;
    GuestFrame frame(ctx, base, 3136);
    if (!FindBehindName(ctx, base, frame, reader, name))
        return 0;
    // The text goes to the end of the line
    const uint32_t text = frame.Address(2048);
    TakeRestOfLine(ctx, base, reader, text);
    // Never more than there is room for, and always with an end
    const uint32_t resultSize = std::min(size, 1024u);
    Call(ctx, base, csstrncpy, result, text, resultSize);
    Store8(result + resultSize - 1, 0);
    return 1;
})

// Takes the spaces, tabs and line ends away at the end of a text.
//   In:  r3 the text
//   Out: r3 = the new length
H3_REPLACE_INT(823C3FF0, text_cut_spaces_at_end, {
    const uint32_t text = ctx.r3.u32;
    GuestFrame frame(ctx, base, 16);
    const uint32_t lengthUpTo1024 = Call(ctx, base, text_get_length_up_to_1024, text);
    // Texts that have no end within 1024 letters stay as they are
    if (int32_t(lengthUpTo1024) >= 1024)
        return lengthUpTo1024;
    uint32_t length = lengthUpTo1024;
    do
    {
        const uint32_t beforeText = text - 1;
        // 32 is a space, 9 a tab, 13 and 10 end a line
        const uint32_t letter = Load8(beforeText + length);
        if (Signed8(letter) != 32 && Signed8(letter) != 9 && Signed8(letter) != 13 && Signed8(letter) != 10)
            return length;
        Store8(beforeText + length, 0);
        length = length - 1;
    } while (int32_t(length) < 1024);
    return length;
})

// Says whether a text begins with another one.
//   In:  r3 the text
//        r4 start: the wanted beginning
//   Out: r3 = 1 or 0
H3_REPLACE_INT(823C4068, text_reader_line_begins_with, {
    constexpr uint32_t kMostLetters = 1024;
    const uint32_t text = ctx.r3.u32, start = ctx.r4.u32;
    for (uint32_t i = 0; i < kMostLetters; ++i)
    {
        // At the end of the wanted beginning all was the same
        const uint32_t letter = Load8(start + i);
        if (letter == 0)
            break;
        if (Load8(text + i) != letter)
            return 0;
    }
    return 1;
})

// Sets a request to its beginning again.
//   In:  r3 stream: the request
//   Out: r3 = 1
H3_REPLACE_INT(823C4118, http_stream_go_to_start, {
    const uint32_t stream = ctx.r3.u32;
    Store32(stream + 2824, 0);
    return 1;
})

// Lets a request send a whole file.
//   In:  r3 stream: the request
//        r4 the file
//   Out: r3 = 1 if the size of the file could be read
H3_REPLACE_INT(823C41A0, http_stream_set_file, {
    const uint32_t stream = ctx.r3.u32, file = ctx.r4.u32;
    GuestFrame frame(ctx, base, 16);
    Store32(stream + 300, file);
    // 2: what is sent comes from a file
    Store32(stream, 2);
    const uint32_t isKnown = Call(ctx, base, file_get_size_by_name, file, stream + 304);
    if (True(isKnown))
        return 1;
    return 0;
})

// Sets up a request that sends something to the server.
//   In:  r3 stream: the request
H3_REPLACE_INT(823C41F8, http_post_stream_construct, {
    const uint32_t stream = ctx.r3.u32;
    GuestFrame frame(ctx, base, 32);
    // Empty texts: where it goes to (+4), the whole head of the request (+260), more lines for it (+1800)
    Store8(stream + 4, 0);
    Store8(stream + 260, 0);
    Store32(stream + 1796, 0);
    Store8(stream + 1800, 0);
    Store32(stream + 2824, 0);
    // From here on it is a request that sends something. The rest is about what it sends, beginning with +2828
    Store32(stream, kPostFunctions);
    Call(ctx, base, network_address_initialize, stream + 2828);
    Store8(stream + 3140, 0);
    Store8(stream + 3396, 0);
    Store32(stream + 3524, 0);
    Store32(stream + 3528, 0);
    Store32(stream + 3532, 0);
    return stream;
})

// Gives the next bytes of a request that sends something: first the head, then the text before the file, then the file itself (from
// memory or from the disk), then the text after it.
//   In:  r3 stream: the request: +2824 how far it is
//        r4 bytes: gets the bytes
//        r5 size: for how many there is room
//        r6 countAt: gets how many were given
//   Out: r3 = 1 if it went well
H3_REPLACE_INT(823C4338, http_post_stream_read, {
    // Of the request: how far it is; where the file is {in memory, or on the disk}, the part of it that is sent; the sizes of the texts
    constexpr uint32_t kDone = 2824, kFileKind = 2828, kFileMemory = 3124, kFile = 3128, kFileEnd = 3132, kFileBegin = 3136;
    constexpr uint32_t kHeadSize = 3524, kTextBeforeSize = 3528, kTextAfterSize = 3532, kInMemory = 1;
    constexpr uint32_t kHead = 260, kTextBefore = 3140, kTextAfter = 3396;
    const uint32_t stream = ctx.r3.u32, bytes = ctx.r4.u32, size = ctx.r5.u32, countAt = ctx.r6.u32;
    const auto Function = [&](uint32_t which) { return Load32(Load32(stream) + which * 4); };  // {begin, is it ready?, .., .., at its end?}
    GuestFrame frame(ctx, base, 80);
    if (!True(CallIndirect(ctx, base, Function(1), stream, bytes, size, countAt)))
        return 0;
    if (Load32(stream + kDone) == 0)
        CallIndirect(ctx, base, Function(0), stream);

    // Gives the next bytes of the file, from the memory or from the disk
    const auto ReadFile = [&](uint32_t to, uint32_t done, uint32_t count) {
        const uint32_t from = Load32(stream + kFileBegin) + done;
        if (Load32(stream + kFileKind) == kInMemory)
        {
            Call(ctx, base, memory_copy, to, Load32(stream + kFileMemory) + from, count);
            return true;
        }
        const uint32_t file = Load32(stream + kFile);
        return True(Call(ctx, base, file_set_position, file, from, 0u)) && True(Call(ctx, base, file_read_bytes, file, count, 0u, to));
    };
    uint32_t given = 0, isGood = 1;
    while (!True(CallIndirect(ctx, base, Function(4), stream)) && int32_t(size - given) > 0)
    {
        // In which of the four parts is it, and how far?
        const uint32_t to = bytes + given, room = size - given;
        const auto Least = [&](uint32_t left) { return int32_t(room) <= int32_t(left) ? room : left; };
        const uint32_t headSize = Load32(stream + kHeadSize), textSize = Load32(stream + kTextBeforeSize);
        const uint32_t fileSize = Load32(stream + kFileEnd) - Load32(stream + kFileBegin), lastSize = Load32(stream + kTextAfterSize);
        uint32_t done = Load32(stream + kDone), count = 0;
        const auto CopyText = [&](uint32_t text, uint32_t textsSize) {
            count = Least(textsSize - done);
            Call(ctx, base, memory_copy, to, stream + text + done, count);
        };
        // (done is made smaller by each part that lies behind)
        if (int32_t(done) < int32_t(headSize))
            CopyText(kHead, headSize);
        else if (done -= headSize; int32_t(done) < int32_t(textSize))
            CopyText(kTextBefore, textSize);
        else if (done -= textSize; int32_t(done) < int32_t(fileSize))
        {
            count = Least(fileSize - done);
            if (!ReadFile(to, done, count))
                isGood = 0;
        }
        else if (done -= fileSize; int32_t(done) < int32_t(lastSize))
            CopyText(kTextAfter, lastSize);
        else
        {
            isGood = 0;  // there is nothing more, although it isn't at its end
            break;
        }
        Store32(stream + kDone, Load32(stream + kDone) + count);
        given += count;
    }
    Store32(countAt, given);
    return isGood;
})

// Gives the size of a request that sends something: the head, the text before, the file and the text after it.
//   In:  r3 stream: the request
//   Out: r3 = how many bytes
H3_REPLACE_INT(823C4590, http_post_stream_get_size, {
    const uint32_t stream = ctx.r3.u32;
    return Load32(stream + 3532) - Load32(stream + 3136) + Load32(stream + 3528) + Load32(stream + 3524) + Load32(stream + 3132);
})

// Says whether all bytes of a request that sends something were given.
//   In:  r3 stream: the request
//   Out: r3 = 1 or 0
H3_REPLACE_INT(823C45B8, http_post_stream_is_at_end, {
    const uint32_t stream = ctx.r3.u32;
    return ((Load32(stream + 3532) - Load32(stream + 3136) + Load32(stream + 3528) + Load32(stream + 3524)
        + Load32(stream + 3132) - Load32(stream + 2824)) == 0 ? 1u : 0u);
})

// Sets a request that sends something to its beginning again, also in its file.
//   In:  r3 stream: the request
//   Out: r3 = 1 if it went well
H3_REPLACE_INT(823C45F0, http_post_stream_go_to_start, {
    const uint32_t stream = ctx.r3.u32;
    GuestFrame frame(ctx, base, 32);
    uint32_t isGood = 1;
    // 2: it comes from a file. +3128 is the file, +3136 where in it the part begins
    if (Load32(stream + 2828) == 2)
    {
        const uint32_t wasSet = Call(ctx, base, file_set_position, Load32(stream + 3128), Load32(stream + 3136), 1u);
        if (!True(wasSet))
            isGood = 0;
    }
    Store32(stream + 2824, 0);
    return isGood;
})

// Says whether a request that sends something has an address and something to send.
//   In:  r3 stream: the request
//   Out: r3 = 1 or 0
H3_REPLACE_INT(823C4660, http_post_stream_is_ready, {
    const uint32_t stream = ctx.r3.u32;
    GuestFrame frame(ctx, base, 16);
    const uint32_t kind = Load32(stream + 2828);
    const uint32_t hasSource = kind == 2 || kind == 1 ? 1u : 0u;
    const uint32_t length = Call(ctx, base, string_length_256, stream + 4);
    return ((length != 0 ? 1u : 0u) & hasSource) & 1;
})

// Writes the head of a request that fetches something.
//   In:  r3 stream: the request
//   Out: r3 = how long the head is
H3_REPLACE_INT(823C46C0, http_get_stream_make_head, {
    const uint32_t stream = ctx.r3.u32;
    GuestFrame frame(ctx, base, 32);
    const uint32_t head = stream + 260;
    Call(ctx, base, text_print_1536, head, kGetRequestText, stream + 4, stream + 1800);
    const uint32_t length = Call(ctx, base, text_get_length_up_to_1536, head);
    Store32(stream + 1796, length);
    return length;
})

// Gives the size of a request that fetches something.
//   In:  r3 stream: the request
//   Out: r3 = how many bytes
H3_REPLACE_INT(823C4840, http_get_stream_get_size, {
    const uint32_t stream = ctx.r3.u32;
    return Load32(stream + 1796);
})

// Says whether all bytes of a request that fetches something were given.
//   In:  r3 stream: the request
//   Out: r3 = 1 or 0
H3_REPLACE_INT(823C4848, http_get_stream_is_at_end, {
    const uint32_t stream = ctx.r3.u32;
    return ((Load32(stream + 1796) - Load32(stream + 2824)) == 0 ? 1u : 0u);
})

// Says whether a request that fetches something has an address.
//   In:  r3 stream: the request
//   Out: r3 = 1 or 0
H3_REPLACE_INT(823C4860, http_get_stream_is_ready, {
    const uint32_t stream = ctx.r3.u32;
    GuestFrame frame(ctx, base, 16);
    const uint32_t length = Call(ctx, base, string_length_256, stream + 4);
    return (length != 0 ? 1u : 0u);
})

// Counts the letters of a text, at most 1536.
//   In:  r3 the text
//   Out: r3 = how many
H3_REPLACE_INT(823C4900, text_get_length_up_to_1536, {
    const uint32_t text = ctx.r3.u32;
    constexpr uint32_t kMost = 1536;
    uint32_t length = 0;
    while (length < kMost && Load8(text + length) != 0)
        ++length;
    return length;
})

// Finds for the report to the server how many players were beaten by each player: from the places of the teams, or of the players.
//   In:  r3 results: the results of the match
//        r4 the report: +26 whether there are teams, +28 how many teams, +32 how many players
//        r5 beaten: gets the number for each of the 16 players
//   Out: r3 = a leftover
// (name unconfirmed)
H3_REPLACE_INT(823C4B20, statistics_rank_players, {
    // In the results: 16 players {+0 did they take part?, .., +248 their team, .., +288 their place}, and 16 teams {did it take part?, its place, ..}
    constexpr uint32_t kResultPlayers = 1072, kPlayerBytes = 304, kResultTeams = 5936, kTeamBytes = 4, kCount = 16;
    const uint32_t results = ctx.r3.u32, report = ctx.r4.u32, beaten = ctx.r5.u32;
    GuestFrame frame(ctx, base, 48);
    Call(ctx, base, memory_fill, beaten, kNone, kCount * 4);
    const bool hasTeams = Load8(report + kHasTeams) != 0;
    const int32_t taking = int32_t(Load32(report + (hasTeams ? kTeamCount : kPlayerCount)));
    // From the first place to the last. Several can have the same place; they all have beaten those that come after them
    uint32_t left = uint32_t(taking) - 1;
    for (int32_t place = 0; place < taking; ++place)
    {
        uint32_t here = 0;
        for (uint32_t i = 0; i < kCount; ++i)
        {
            const uint32_t entry = results + (hasTeams ? kResultTeams + i * kTeamBytes : kResultPlayers + i * kPlayerBytes);
            if (Load8(entry) == 0 || int8_t(Load8(entry + (hasTeams ? 1 : 288))) != place)
                continue;
            ++here;
            if (!hasTeams)
                Store32(beaten + i * 4, left);
            else
                for (uint32_t j = 0; j < kCount; ++j)  // everybody in the team
                    if (const uint32_t player = results + kResultPlayers + j * kPlayerBytes; Load8(player) != 0 && Load32(player + 248) == i)
                        Store32(beaten + j * 4, left);
        }
        left -= here;
    }
    return ctx.r3.u32;
})

// After a match: makes the report with the results of all players, and hands it on to be sent to the server.
//   In:  r3 the request
//        r4 results: the results of the match
//   Out: r3 = what the called function leaves
H3_REPLACE_INT(823C4C78, statistics_send_results, {
    const uint32_t request = ctx.r3.u32, results = ctx.r4.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 4784);
    constexpr uint32_t kMostPlayers = 16, kResultSize = 304, kReportSize = 288;
    const uint32_t head = frame.Address(0), beaten = frame.Address(48), reports = frame.Address(112);
    // Begin with an empty report for each player ..
    for (uint32_t player = 0; player < kMostPlayers; ++player)
    {
        const uint32_t report = reports + player * kReportSize;
        Call(ctx, base, memory_fill, report + 8, 0u, 200u);
        Call(ctx, base, memory_fill, report + 208, 0u, 72u);
        Store32(report + 244, kNone);
        Store32(report + 240, kNone);
    }
    // .. and then (as in the original) set all of them to 0 once more
    FillWords(head, 0, 10);
    Call(ctx, base, memory_fill, reports, 0u, kMostPlayers * kReportSize);

    // The head: what is the same for all. Then how many others each player has beaten
    Call(ctx, base, statistics_make_report_head, results, head);
    Call(ctx, base, statistics_rank_players, results, head, beaten);
    // One part for each player who was there
    for (uint32_t player = 0; player < kMostPlayers; ++player)
        if (Load8(results + 1072 + player * kResultSize) != 0)
            Call(ctx, base, statistics_describe_player, player, head, results, Load32(beaten + player * 4), reports + player * kReportSize);
    return Call(ctx, base, statistics_write_players, request, head, reports, 1u);
})

// At the start of a match: makes a report with all players, as if nobody had finished, and hands it on to be sent to the server.
//   In:  r3 the request
//        r4 playlist: the number of the playlist
//        r6 hasTeams: 1 if there are teams
//   Out: r3 = what the called function leaves
// (name unconfirmed)
H3_REPLACE_INT(823C4D80, statistics_send_start, {
    constexpr uint32_t kCount = 16, kMemberBytes = 296, kPlayerBytes = 288;
    const uint32_t request = ctx.r3.u32, playlist = ctx.r4.u32, isRanked = ctx.r5.u32, hasTeams = ctx.r6.u32, setting = ctx.r7.u32;
    const uint32_t setting5 = ctx.r10.u32, length = Load32(ctx.r1.u32 + 84), members = Load32(ctx.r1.u32 + 92);
    const double setting2 = ctx.f1.f64, setting3 = ctx.f2.f64;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 4768);
    const uint32_t report = frame.Address(0), players = frame.Address(48);
    // Empty the memory for the players. The game does that twice
    for (uint32_t player = players; player != players + kCount * kPlayerBytes; player += kPlayerBytes)
    {
        // Begin with everything 0
        Call(ctx, base, memory_fill, player + 8, 0u, 200u);
        Call(ctx, base, memory_fill, player + 208, 0u, 72u);
    }
    Call(ctx, base, memory_fill, players, 0u, kCount * kPlayerBytes);

    // The head: what is known when the match begins
    for (uint32_t i = 0; i < 40; i += 4)
        Store32(report + i, 0);
    Store16(report + kPlaylist, playlist);
    Store32(report + kSetting, setting);
    StoreFloat(report + kSetting2, setting2);
    StoreFloat(report + kSetting3, setting3);
    Store32(report + kSetting5, setting5);
    Store8(report + kIsInPlaylist, 1);
    Store8(report + kIsRanked, isRanked);
    Store8(report + kHasTeams, hasTeams);
    Store32(report + kLength, length);

    // The players {+0 their number, +8 what the others know about them, .., +280 to +287 how they ended}
    for (uint32_t i = 0; i < kCount; ++i)
    {
        const uint32_t member = members + i * kMemberBytes, player = players + i * kPlayerBytes;
        if (Load8(member) == 0)
            continue;
        Call(ctx, base, memory_fill, player, 0u, kPlayerBytes);
        Store64(player, Load64(member + 88));
        Store8(player + 287, 1);
        Call(ctx, base, memory_copy, player + 8, member + 24, 272u);
        Store32(player + 280, 0);
        Store8(player + 284, 1);
        Store8(player + 285, 0);
        Store8(player + 286, 0);
    }
    return Call(ctx, base, statistics_write_players, request, report, players, 0u);
})

// Gives the state of all requests for statistics together.
//   In:  nothing
//   Out: r3 = 0 nothing was asked, 1 one still runs, 2 all have ended (whether they could be sent or not)
// (name unconfirmed)
H3_REPLACE_INT(823C4F00, statistics_get_state, {
    enum State : uint32_t { kNothing = 0, kRuns = 1, kHasFailed = 2 };
    constexpr uint32_t kRequests = 17, kRequestSize = 8;
    // The first one only counts while it runs (its end isn't told)
    uint32_t state = Load32(kStatisticsWork) == kRuns ? kRuns : kNothing;
    for (uint32_t i = 1; i < kRequests; ++i)
    {
        const uint32_t itsState = Load32(kStatisticsWork + i * kRequestSize);
        if (itsState == kRuns)
            state = kRuns;
        else if (itsState == kHasFailed && state == kNothing)
            state = kHasFailed;
    }
    return state;
})

// Makes the head of the report about a match: the playlist, how it is ranked, and how many players or teams there are.
//   In:  r3 results: the results of the match
//        r4 report: gets the head (40 bytes)
// (name unconfirmed)
H3_REPLACE_INT(823C5360, statistics_make_report_head, {
    const uint32_t results = ctx.r3.u32, report = ctx.r4.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    // Begin with everything 0, 40 bytes
    for (uint32_t i = 0; i < 40; i += 4)
        Store32(report + i, 0);
    const uint32_t playlist = Load16(results + 4), hasTeams = Load8(results + 96);
    const bool isInPlaylist = playlist != 0xFFFF;
    Store16(report + kPlaylist, playlist);
    Store32(report + kLength, Load32(results + 1056));
    Store8(report + kHasTeams, hasTeams);
    Store8(report + kIsInPlaylist, isInPlaylist ? 1 : 0);
    // How many took part: teams, or players
    const auto CountUsed = [&](uint32_t first, uint32_t size, uint32_t countAt) {
        for (uint32_t i = 0; i < 16; ++i)
            if (Load8(first + i * size) != 0)
                Store32(countAt, Load32(countAt) + 1);
    };
    if (hasTeams != 0)
        CountUsed(results + 5936, 4, report + kTeamCount);
    else
        CountUsed(results + 1072, 304, report + kPlayerCount);
    if (!isInPlaylist)
        return ctx.r3.u32;
    // What the five settings mean isn't known. They are only sent along
    const uint32_t isRanked = Load8(results + 70), setting = Load32(results + 76), setting4 = Load32(results + 88), setting5 = Load32(results + 92);
    const double setting2 = Real(results + 80), setting3 = Real(results + 84);
    StoreFloat(report + kSetting2, setting2);
    StoreFloat(report + kSetting3, setting3);
    Store8(report + kIsRanked, isRanked);
    Store32(report + kSetting, setting);
    Store32(report + kSetting4, setting4);
    Store32(report + kSetting5, setting5);
    return ctx.r3.u32;
})

// Translates choices of the game into the numbers that the network service of the console wants, with a table for each kind of choice.
//   In:  r3 result: gets the kind, the count and the numbers
//        r4 kind: the kind of choice
//        r5 count: how many choices
//        r6 numbers: the game's own numbers for them
//   Out: r3 = a leftover
// (name unconfirmed)
H3_REPLACE_INT(823C5E48, network_settings_translate, {
    constexpr uint32_t kTableCount = 98, kTableSize = 12;  // a table {for which kind, +4 its pairs, +8 how many}
    constexpr uint32_t kPairSize = 8;                      // a pair {the game's number, the service's number}
    const uint32_t result = ctx.r3.u32, kind = ctx.r4.u32, count = ctx.r5.u32, numbers = ctx.r6.u32;
    Store32(result, kind);
    Store32(result + 4, count);
    for (uint32_t i = 0; int32_t(i) < int32_t(count); ++i)
    {
        // Look through all tables for this kind. If a number is in several, the last one counts
        uint32_t translated = kNone;
        for (uint32_t table = kSettingTables; table < kSettingTables + kTableCount * kTableSize; table += kTableSize)
        {
            if (Load32(table) != kind)
                continue;
            const uint32_t pairs = Load32(table + 4);
            const int32_t pairCount = int32_t(Load32(table + 8));
            for (int32_t p = 0; p < pairCount; ++p)
                if (const uint32_t pair = pairs + uint32_t(p) * kPairSize; Load32(pair) == Load32(numbers + i * 4))
                {
                    translated = Load32(pair + 4);
                    break;
                }
        }
        Store32(result + 8 + i * 4, translated);
    }
    return int32_t(count) > 0 ? 0 : result;
})

// Collects the ranks and results of a user of this console for the other consoles. All numbers are kept within what fits into a message.
//   In:  r3 user: which user
//        r4 record: gets the facts (88 bytes)
//   Out: r3 = a leftover
// (name unconfirmed)
H3_REPLACE_INT(823C6600, user_record_make, {
    // What the server has told about each user: a list of numbers {+0 is it known?, .., +16 the number}, and behind the list
    // {+2264 is 1 if there is a level that the user has at least, +2268 that level}
    constexpr uint32_t kUserNumbers = 0x83090DA0, kUserBytes = 2336, kNumberBytes = 24, kHasLeastLevel = 2264, kLeastLevel = 2268;
    constexpr uint32_t kUsualMean = 0x820242D4;  // 3
    constexpr uint32_t kRecordBytes = 88, kPlaylistPart = 60, kPlaylistPartBytes = 28;
    constexpr int32_t kMost = 131071, kHighestLevel = 50;  // the largest numbers that fit into a message
    const uint32_t record = ctx.r4.u32, numbers = kUserNumbers + ctx.r3.u32 * kUserBytes;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 48);
    const auto IsKnown = [&](uint32_t which) { return Load8(numbers + which * kNumberBytes) != 0; };
    const auto NumberAt = [&](uint32_t which) { return numbers + which * kNumberBytes + 16; };
    const auto Limited = [&](uint32_t which, int32_t least, int32_t most) {
        return uint32_t(std::clamp(int32_t(Load32(NumberAt(which))), least, most));
    };
    Call(ctx, base, memory_fill, record, 0u, kRecordBytes);

    // How good the user is in the playlist that is played: the first six numbers
    if (Load16(kNetworkSavesPlaylist) != 0xFFFF && Load32(kNetworkSavesPlaylist + 4) != kNone && Load32(kNetworkSavesPlaylist + 8) != kNone)
    {
        Store16(record + 62, Load16(kNetworkSavesPlaylist));
        // The skill as a bell curve: its middle, and how wide it is. The server sends them with 8 bytes
        StoreFloat(record + 64, IsKnown(0) ? Single(ppc::LoadDouble(NumberAt(0))) : Real(kUsualMean));
        StoreFloat(record + 68, IsKnown(1) ? Single(ppc::LoadDouble(NumberAt(1))) : Real(kOne));
        Store32(record + 72, Limited(2, 1, kHighestLevel));
        Store32(record + 76, Limited(3, 0, kMost));
        Store32(record + 80, Limited(4, 0, kMost));
        Store32(record + 84, Limited(5, 0, kMost));
        Store8(record + kPlaylistPart, 1);  // this part is there
    }
    else
    {
        for (uint32_t i = 0; i < kPlaylistPartBytes; i += 4)
            Store32(record + kPlaylistPart + i, 0);
    }

    // What the user has reached in all games together. Only the second number may be below 0
    Store32(record + 4, Limited(6, 0, kMost));
    Store32(record + 8, Limited(7, -kMost, kMost));
    uint32_t level = Limited(8, 1, kHighestLevel);
    if (Load32(numbers + kHasLeastLevel) == 1)
        level = uint32_t(std::max(int32_t(level), int32_t(Load32(numbers + kLeastLevel))));
    Store32(record + 12, level);
    for (uint32_t i = 0; i < 6; ++i)
        Store32(record + 20 + i * 4, Limited(9 + i, 0, kMost));

    // Two times: from the server, or else now
    Store32(record + 52, IsKnown(15) ? Load32(NumberAt(15)) : Call(ctx, base, time_get_seconds, 0u));
    Store32(record + 56, IsKnown(16) ? Load32(NumberAt(16)) : Call(ctx, base, time_get_seconds, 0u));
    Store32(record + 44, Limited(17, 0, kMost));
    Store32(record + 48, Limited(18, 0, kMost));

    // Both parts are filled in
    Store8(record, 1);
    Store8(record + 16, 1);
    return ctx.r3.u32;
})

// Gives the number of the column in which a kind of result is kept on the server.
//   In:  r3 the kind, from 2
//   Out: r3 = the number of the column
// (name unconfirmed)
H3_REPLACE_INT(823C6F10, statistics_get_column, {
    // For the kinds 2 to 17. The first ones have their columns one after the other
    constexpr uint32_t kFirstKind = 2, kAllOthers = 25;
    constexpr uint8_t kColumns[] = {10, 11, 12, 13, 14, 15, 16, 17, 18, 19, 20, 21, 22, 26, 27, 24};
    const uint32_t which = ctx.r3.u32 - kFirstKind;
    return which < std::size(kColumns) ? uint32_t(kColumns[which]) : kAllOthers;
})

// Tests whether all numbers in the description of a finished match are allowed ones, after it came from the server.
//   In:  r3 the description
//   Out: r3 = 1 or 0
// (name unconfirmed)
H3_REPLACE_INT(823C71B0, match_description_is_valid, {
    constexpr uint32_t kIsPlayed = 1, kIsSearched = 2;  // what the description is for
    const uint32_t description = ctx.r3.u32;
    GuestFrame frame(ctx, base, 16);
    const auto IsWithin = [&](uint32_t at, int32_t least, int32_t most) {
        const int32_t value = int32_t(Load32(description + at));
        return value >= least && value <= most;
    };
    const auto IsShortWithin = [&](uint32_t at, int32_t least, int32_t most) {
        const int32_t value = int32_t(SignedShort(description + at));
        return value >= least && value <= most;
    };

    // The head: kinds, and two numbers that may be left open
    if (description == 0 || !IsShortWithin(2, 0, 1) || !IsWithin(4, 0, 5) || !IsWithin(8, -1, 65534))
        return 0;
    // The original looks at the first number (+8) again, not at the second
    if (Load32(description + 12) != kNone && !IsWithin(8, 0, 65534))
        return 0;

    const uint32_t use = Load32(description + 16);
    if (use == kIsSearched)
        return True(Call(ctx, base, search_answer_is_valid, description + 4848));
    if (use != kIsPlayed)
        return 0;

    // The rules of the match
    if (!IsWithin(24, 0, 2) || !IsWithin(28, 0, 2) || !IsWithin(32, 0, 3) || !IsShortWithin(100, 0, 17))
        return 0;
    for (uint32_t at = 162; at <= 168; at += 2)  // four numbers of players
        if (!IsShortWithin(at, 0, 16))
            return 0;
    if (!IsShortWithin(174, 0, 3))
        return 0;
    // The map and the players
    if (!IsWithin(4800, 0, 2) || int32_t(Load32(description + 4804)) < 0 || !IsShortWithin(316, 0, 16))
        return 0;
    return (Load32(description + 4808) & 0xFFFFFF00) == 0 && IsWithin(236, -1, 3);
})

// Reads the description of a finished match that came from the server.
//   In:  r3 size: how many bytes
//        r4 data: the bytes
//        r5 description: gets the description
//   Out: r3 = 1 if all was right
H3_REPLACE_INT(823C82D0, match_description_unpack, {
    const uint32_t size = ctx.r3.u32, data = ctx.r4.u32, description = ctx.r5.u32;
    constexpr uint32_t kForReading = 3;
    if (int32_t(size) <= 0 || data == 0)
        return 0;
    GuestFrame frame(ctx, base, 176);
    const uint32_t stream = frame.Address(0);  // {.., +8 how many bytes there are, .., +20 (byte) a mistake was found, +24 how many bits were read}
    Call(ctx, base, bitstream_initialize, stream, data, size);
    Call(ctx, base, bitstream_reset, stream, kForReading);
    // If more was read than there is, then the last numbers aren't real ones
    const bool wasRead = True(Call(ctx, base, broadcast_reply_read, stream, description));
    const bool isInside = int32_t(Load32(stream + 24)) <= int32_t(Load32(stream + 8) * 8);
    return wasRead && isInside && Load8(stream + 20) == 0 ? 1 : 0;
})

// Writes the experience of a player into a message.
//   In:  r3 stream: the message
//        r4 rank: +0 (byte) whether it is known, +4 the experience ("exp-base"), +8 what was taken away or added ("exp-penalty"),
//        +12 the highest skill, 0 to 50
//        r5 isShort: 1 to write only the skill
// (name unconfirmed)
H3_REPLACE_INT(823C83C0, bitstream_write_player_rank, {
    const uint32_t stream = ctx.r3.u32, rank = ctx.r4.u32, isShort = ctx.r5.u32;
    GuestFrame frame(ctx, base, 32);
    // Write it into the message, each number with as many bits as it needs
    Call(ctx, base, bitstream_write_bool, stream, uint32_t(Load8(rank)));
    if (Load8(rank) == 0)
        return stream;
    // The experience can be up to 131071; the change can be below 0, so it has one bit more
    if (isShort == 0)
    {
        Call(ctx, base, bitstream_write_bits, stream, Load32(rank + 4), 17u);
        Call(ctx, base, bitstream_write_bits, stream, Load32(rank + 8) & 0x3FFFF, 18u);
    }
    Call(ctx, base, bitstream_write_bits, stream, Load32(rank + 12), 6u);
    return stream;
})

// Reads the experience of a player from a message.
//   In:  r3 stream: the message
//        r4 rank: gets +0 (byte) whether it is known, +4 the experience ("exp-base"), +8 what was taken away or added ("exp-penalty"),
//        +12 the highest skill, 0 to 50
//        r5 isShort: 1 if there is only the skill
//   Out: r3 = 1
// (name unconfirmed)
H3_REPLACE_INT(823C8438, bitstream_read_player_rank, {
    const uint32_t stream = ctx.r3.u32, rank = ctx.r4.u32, isShort = ctx.r5.u32;
    GuestFrame frame(ctx, base, 32);
    // Read it from the message, each number with as many bits as it was written with
    const uint32_t isKnown = Call(ctx, base, bitstream_read_bool, stream);
    Store8(rank, isKnown);
    if (!True(isKnown))
        return 1;
    if (isShort == 0)
    {
        const uint32_t experience = Call(ctx, base, bitstream_read_bits, stream, 17u);
        Store32(rank + 4, experience);
        const uint32_t change = Call(ctx, base, bitstream_read_bits, stream, 18u);
        // The highest one of the 18 bits says that the number is below 0: fill up the bits above it
        const uint32_t signedChange = (change & 0x20000) != 0 ? change | 0xFFFC0000 : change;
        Store32(rank + 8, signedChange);
    }
    const uint32_t highestSkill = Call(ctx, base, bitstream_read_bits, stream, 6u);
    Store32(rank + 12, highestSkill);
    return 1;
})

// Writes the results of a player in the current playlist into a message.
//   In:  r3 stream: the message
//        r4 record: {(byte) whether it is known, +2 the playlist, +4 "mu", the skill as the service sees it, +8 "sigma", how unsure that is, +12
//        the skill that is shown, 0 to 50, +16 how many games were played, +20 completed, +24 won}
H3_REPLACE_INT(823C84D8, bitstream_write_playlist_record, {
    const uint32_t stream = ctx.r3.u32, record = ctx.r4.u32;
    GuestFrame frame(ctx, base, 16);
    // Write it into the message, each number with as many bits as it needs
    Call(ctx, base, bitstream_write_bool, stream, uint32_t(Load8(record)));
    if (Load8(record) == 0)
        return stream;
    Call(ctx, base, bitstream_write_bits, stream, uint32_t(Load16(record + 2)), 16u);
    Call(ctx, base, bitstream_write_bits, stream, Load32(record + 4), 32u);
    Call(ctx, base, bitstream_write_bits, stream, Load32(record + 8), 32u);
    // 6 bits for the skill, which goes up to 50, and 17 for each count
    Call(ctx, base, bitstream_write_bits, stream, Load32(record + 12), 6u);
    Call(ctx, base, bitstream_write_bits, stream, Load32(record + 16), 17u);
    Call(ctx, base, bitstream_write_bits, stream, Load32(record + 20), 17u);
    Call(ctx, base, bitstream_write_bits, stream, Load32(record + 24), 17u);
    return stream;
})

// Reads the results of a player in the current playlist from a message.
//   In:  r3 stream: the message
//        r4 record: gets {(byte) whether it is known, +2 the playlist, +4 "mu", the skill as the service sees it, +8 "sigma", how unsure that is, +12
//        the skill that is shown, 0 to 50, +16 how many games were played, +20 completed, +24 won}
//   Out: r3 = 1
H3_REPLACE_INT(823C8568, bitstream_read_playlist_record, {
    const uint32_t stream = ctx.r3.u32, record = ctx.r4.u32;
    GuestFrame frame(ctx, base, 32);
    // Read it from the message, each number with as many bits as it was written with
    const uint32_t isKnown = Call(ctx, base, bitstream_read_bool, stream);
    Store8(record, isKnown);
    if (!True(isKnown))
        return 1;
    // Read it from the message, each number with as many bits as it was written with
    const uint32_t playlist = Call(ctx, base, bitstream_read_bits, stream, 16u);
    Store16(record + 2, playlist);
    const uint32_t mu = Call(ctx, base, bitstream_read_bits, stream, 32u);
    Store32(record + 4, mu);
    const uint32_t sigma = Call(ctx, base, bitstream_read_bits, stream, 32u);
    Store32(record + 8, sigma);
    // 6 bits for the skill, which goes up to 50, and 17 for each count
    const uint32_t skill = Call(ctx, base, bitstream_read_bits, stream, 6u);
    Store32(record + 12, skill);
    const uint32_t gamesPlayed = Call(ctx, base, bitstream_read_bits, stream, 17u);
    Store32(record + 16, gamesPlayed);
    const uint32_t gamesCompleted = Call(ctx, base, bitstream_read_bits, stream, 17u);
    Store32(record + 20, gamesCompleted);
    const uint32_t gamesWon = Call(ctx, base, bitstream_read_bits, stream, 17u);
    Store32(record + 24, gamesWon);
    return 1;
})

// Writes what the others must know about a player into a message: the name, the look, the settings, and the ranks.
//   In:  r3 stream: the message
//        r4 player: the facts about the player
//        r5 isShort: 1 to write only what is needed for a report
H3_REPLACE_INT(823C8638, bitstream_write_player_properties, {
    const uint32_t stream = ctx.r3.u32, player = ctx.r4.u32, isShort = ctx.r5.u32;
    GuestFrame frame(ctx, base, 32);
    if (isShort == 0)
        // The name, the look and the number of the player
        Call(ctx, base, bits_write_name, stream, 0u, player, 16u);
    Call(ctx, base, bitstream_write_player_look, stream, player + 32, isShort);
    Call(ctx, base, bitstream_write_memory, stream, player + 64, 64u);
    // Single switches
    Call(ctx, base, bitstream_write_bool, stream, uint32_t(Load8(player + 72)));
    Call(ctx, base, bitstream_write_bool, stream, uint32_t(Load8(player + 73)));
    Call(ctx, base, bitstream_write_bool, stream, uint32_t(Load8(player + 74)));
    Call(ctx, base, bitstream_write_bool, stream, ((Signed8(Load8(player + 75)) + 1) != 0 ? 1u : 0u));
    const uint32_t team = Load8(player + 75);
    if (Signed8(team) != kNone)
        // The voice
        Call(ctx, base, bitstream_write_bits, stream, Signed8(team), 5u);
    if (isShort == 0)
    {
        // What only the long form has
        Call(ctx, base, bitstream_write_bool, stream, uint32_t(Load8(player + 76)));
        Call(ctx, base, bitstream_write_bool, stream, uint32_t(Load8(player + 77)));
        Call(ctx, base, bitstream_write_bits, stream, uint32_t(Load8(player + 78)), 8u);
        Call(ctx, base, bitstream_write_bool, stream, uint32_t(Load8(player + 79)));
        Call(ctx, base, bitstream_write_bool, stream, uint32_t(Load8(player + 80)));
        Call(ctx, base, bitstream_write_bool, stream, uint32_t(Load8(player + 81)));
        const uint32_t isPositive = int8_t(uint32_t(Load8(player + 82))) <= 0 ? 0u : 1u;
        Call(ctx, base, bitstream_write_bool, stream, isPositive);
        Call(ctx, base, bitstream_write_bits, stream, Load32(player + 84), 32u);
        Call(ctx, base, bitstream_write_bits, stream, Load32(player + 96), 1u);
        Call(ctx, base, bitstream_write_bits, stream, Load32(player + 100), 10u);
        Call(ctx, base, bitstream_write_bits, stream, Load32(player + 88), 7u);
        Call(ctx, base, bitstream_write_bits, stream, Load32(player + 92), 3u);
        Call(ctx, base, bitstream_write_bits, stream, Load32(player + 104) + 1, 7u);
        Call(ctx, base, bitstream_write_bool, stream, uint32_t(Load8(player + 108)));
    }
    // The rank
    Call(ctx, base, bitstream_write_bits, stream, Signed8(Load8(player + 83)), 4u);
    // The ranks
    Call(ctx, base, bitstream_write_player_rank, stream, player + 112, isShort);
    if (isShort != 0)
        return stream;
    Call(ctx, base, bitstream_write_bool, stream, uint32_t(Load8(player + 128)));
    if (Load8(player + 128) != 0)
    {
        // The numbers of points
        Call(ctx, base, bitstream_write_bits, stream, Load32(player + 136), 17u);
        Call(ctx, base, bitstream_write_bits, stream, Load32(player + 148), 17u);
        Call(ctx, base, bitstream_write_bits, stream, Load32(player + 156), 17u);
        Call(ctx, base, bitstream_write_bits, stream, Load32(player + 140), 17u);
        Call(ctx, base, bitstream_write_bits, stream, Load32(player + 152), 17u);
        Call(ctx, base, bitstream_write_bits, stream, Load32(player + 160), 17u);
        Call(ctx, base, bitstream_write_bits, stream, Load32(player + 132), 17u);
        Call(ctx, base, bitstream_write_bits, stream, Load32(player + 144), 17u);
        Call(ctx, base, bitstream_write_bits, stream, Load32(player + 164), 32u);
        Call(ctx, base, bitstream_write_bits, stream, Load32(player + 168), 32u);
    }
    Call(ctx, base, bitstream_write_playlist_record, stream, player + 172);
    return stream;
})

// Reads what a console must know about a player from a message: the name, the look, the settings, and the ranks.
//   In:  r3 stream: the message
//        r4 player: gets the facts about the player
//        r5 isShort: 1 if there is only what is needed for a report
//   Out: r3 = 1 if all was right
H3_REPLACE_INT(823C8850, bitstream_read_player_properties, {
    constexpr uint32_t kMostLetters = 16;
    const uint32_t stream = ctx.r3.u32, player = ctx.r4.u32, isShort = ctx.r5.u32;
    GuestFrame frame(ctx, base, 64);
    const auto ReadFlag = [&]() { return Call(ctx, base, bitstream_read_bool, stream); };
    const auto ReadBits = [&](uint32_t count) { return Call(ctx, base, bitstream_read_bits, stream, count); };
    const auto IsWithin = [](int32_t value, int32_t least, int32_t most) { return value >= least && value <= most; };

    // The name, the look, and the address of the console
    if (isShort == 0)
        Call(ctx, base, bits_read_name, stream, 0u, player, kMostLetters);
    const bool isLookGood = True(Call(ctx, base, bitstream_read_player_look, stream, player + 32, isShort));
    Call(ctx, base, bitstream_read_raw, stream, player + 64, 64u);

    // Settings of the player. Numbers that aren't sent are -1
    Store8(player + 72, ReadFlag());
    Store8(player + 73, ReadFlag());
    Store8(player + 74, ReadFlag());
    Store8(player + 75, True(ReadFlag()) ? ReadBits(5) : kNone);
    if (isShort == 0)
    {
        Store8(player + 76, ReadFlag());
        Store8(player + 77, ReadFlag());
        Store8(player + 78, ReadBits(8));
        Store8(player + 79, ReadFlag());
        Store8(player + 80, ReadFlag());
        Store8(player + 81, ReadFlag());
        Store8(player + 82, True(ReadFlag()));
        Store32(player + 84, ReadBits(32));
        Store32(player + 96, ReadBits(1));
        Store32(player + 100, ReadBits(10));
        Store32(player + 88, ReadBits(7));
        Store32(player + 92, ReadBits(3));
        Store32(player + 104, ReadBits(7) - 1);  // sent one higher, because it may be -1
        Store8(player + 108, ReadFlag());
    }
    Store8(player + 83, ReadBits(4));

    // The ranks, and what the player has reached so far
    const bool isRankGood = True(Call(ctx, base, bitstream_read_player_rank, stream, player + 112, isShort));
    if (isShort == 0)
    {
        const uint32_t hasNumbers = ReadFlag();
        Store8(player + 128, hasNumbers);
        if (True(hasNumbers))
        {
            // The order in the message isn't the one in memory
            for (const uint32_t at : {136u, 148u, 156u, 140u, 152u, 160u, 132u, 144u})
                Store32(player + at, ReadBits(17));
            Store32(player + 164, ReadBits(32));
            Store32(player + 168, ReadBits(32));
        }
    }

    // Is everything right? A console that sends nonsense must not get further. Whoever reads on after a fault reads nonsense, too, so the
    // record of the playlist is only read if the ranks were right
    if (!isRankGood || (isShort == 0 && !True(Call(ctx, base, bitstream_read_playlist_record, stream, player + 172))))
        return 0;
    if (Call(ctx, base, ustrlen, player) >= kMostLetters || !isLookGood)
        return 0;
    if (!IsWithin(int8_t(Load8(player + 75)), -1, 15) || !IsWithin(int8_t(Load8(player + 83)), 0, 8))
        return 0;
    if (isShort == 0 && !IsWithin(int32_t(Load32(player + 104)), -1, 100))
        return 0;
    return Load8(player + 112) == 0 || IsWithin(int32_t(Load32(player + 124)), 1, 50);  // the level, if there is a rank
})

// Writes what is shown about a player in the lobby into a message: the name, the team, the experience and the rank.
//   In:  r3 stream: the message
//        r4 player: {the name, .., +32 the team, +36 the wanted team, +40 (byte) is the experience known, +44 how much, +48 the rank, +52 the grade
//        in it, +56 (byte) is the skill known, +60, +64 and +68 its numbers}
//        r5 isShort: 1 to write only what is needed for a report
// (name unconfirmed)
H3_REPLACE_INT(823C8C80, bitstream_write_player_choices, {
    const uint32_t stream = ctx.r3.u32, player = ctx.r4.u32, isShort = ctx.r5.u32;
    GuestFrame frame(ctx, base, 32);
    Call(ctx, base, bits_write_name, stream, 0u, player, 16u);
    // Write it into the message, each number with as many bits as it needs
    Call(ctx, base, bitstream_write_bool, stream, (Load32(player + 32) != kNone ? 1u : 0u));
    // kNone has a bit of its own, which was written just now
    const uint32_t team = Load32(player + 32);
    if (team != kNone)
        Call(ctx, base, bitstream_write_bits, stream, team, 5u);
    if (isShort == 0)
    {
        Call(ctx, base, bitstream_write_bool, stream, (Load32(player + 36) != kNone ? 1u : 0u));
        const uint32_t wantedTeam = Load32(player + 36);
        if (wantedTeam != kNone)
            Call(ctx, base, bitstream_write_bits, stream, wantedTeam, 5u);
    }
    // There are 14 ranks with four grades each
    Call(ctx, base, bitstream_write_bool, stream, uint32_t(Load8(player + 40)));
    if (Load8(player + 40) != 0)
    {
        Call(ctx, base, bitstream_write_bits, stream, Load32(player + 44) & 0x3FFFF, 18u);
        Call(ctx, base, bitstream_write_bits, stream, Load32(player + 48), 4u);
        Call(ctx, base, bitstream_write_bits, stream, Load32(player + 52), 2u);
    }
    // What the three numbers for the skill mean isn't known exactly
    Call(ctx, base, bitstream_write_bool, stream, uint32_t(Load8(player + 56)));
    if (Load8(player + 56) == 0)
        return stream;
    Call(ctx, base, bitstream_write_bits, stream, Load32(player + 64), 6u);
    if (isShort != 0)
        return stream;
    Call(ctx, base, bitstream_write_bits, stream, Load32(player + 60), 6u);
    Call(ctx, base, bitstream_write_bits, stream, Load32(player + 68), 7u);
    return stream;
})
