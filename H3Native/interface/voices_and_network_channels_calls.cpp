// Talking over the network: which of the 16 players can hear which others, by distance, by team and by who is alive; and the channels that
// messages to other consoles go through.
//
// They call other functions of the game or change its memory, in the same order as the original.
// H3Native/README.md explains how to read these functions; names are guesses.

#include "objects/call_helpers.h"
#include "replace.h"
#include "types/variables_levels.h"
#include "types/variables_network.h"

#include <cmath>
#include <cstdint>

H3_GAME_FUNCTION(82080608, system_milliseconds);
H3_GAME_FUNCTION(820807A0, game_is_playback);
H3_GAME_FUNCTION(820957F0, game_or_lobby_has_teams);
H3_GAME_FUNCTION(820980E8, masked_entry_next);
H3_GAME_FUNCTION(82098258, simulation_is_not_in_step);
H3_GAME_FUNCTION(821310E0, network_players_are_known);
H3_GAME_FUNCTION(821CE428, bitstream_initialize);
H3_GAME_FUNCTION(822210E8, bitstream_reset);
H3_GAME_FUNCTION(823C04B0, network_user_has_mark);
H3_GAME_FUNCTION(823C0648, network_players_same_team);
H3_GAME_FUNCTION(823C0748, voice_players_can_hear);
H3_GAME_FUNCTION(823C0B90, network_player_get_controller);
H3_GAME_FUNCTION(823C0BD8, network_player_is_flagged);
H3_GAME_FUNCTION(823C0D58, network_player_get_data);
H3_GAME_FUNCTION(823C0F10, network_users_state_is_3_or_4);
H3_GAME_FUNCTION(823C0FB0, voice_set_speaker_volumes);
H3_GAME_FUNCTION(823D3EF8, player_state_unpack_control);
H3_GAME_FUNCTION(823D8C30, session_is_established_host);
H3_GAME_FUNCTION(823D8CA0, setting_may_be_asked_for);
H3_GAME_FUNCTION(823D9688, connection_choose_packet);
H3_GAME_FUNCTION(82411610, countdown_note);
H3_GAME_FUNCTION(82418588, channel_close);
H3_GAME_FUNCTION(824189C8, channel_send_packet);
H3_GAME_FUNCTION(82418E00, channel_note_time);
H3_GAME_FUNCTION(82418E60, channel_handle_packet_results);
H3_GAME_FUNCTION(82419068, channel_ask_again);
H3_GAME_FUNCTION(824191C8, channel_next_part);
H3_GAME_FUNCTION(8241FFC0, voice_is_recent);
H3_GAME_FUNCTION(82420868, voice_dead_can_hear);
H3_GAME_FUNCTION(82420E78, player_play_sound);
H3_GAME_FUNCTION(824225D8, voice_set_headset_listeners);
H3_GAME_FUNCTION(82422770, voice_get_speaker_shares);
H3_GAME_FUNCTION(824229B0, network_player_is_alive_or_just_died);
H3_GAME_FUNCTION(82422AF8, voice_get_heard_by_lobby_player);
H3_GAME_FUNCTION(82422D00, player_get_place_for_voice);
H3_GAME_FUNCTION(8258E090, memory_copy);  // memcpy
H3_GAME_FUNCTION(826C0108, sound_voice_enable_effect);

namespace
{
    using namespace h3::native;
    using namespace h3::native::objects::call_helpers;
    using namespace h3::native::vars;
    using objects::Load16;
    using objects::Load32;
    using objects::Load8;
    using objects::ShiftBit;
    using objects::Single;
    using objects::TlsSlot;
    namespace ppc = cseries::ppc;

    using objects::LoadFloat;
    constexpr uint32_t kPlayers16 = 16;

    // What this console knows about the players of the network game {.., +16 which kind, +192 the players, 36 bytes each {+0 bits,
    // +4 (2 bytes) whom they don't want to hear, one bit for each player}, +744 four users here, 20 bytes each, +820 .., +953 all
    // this is known}
    constexpr uint32_t kKind = kVoices + 16, kPlayerBits = kVoices + 192, kPlayerSize = 36;
    constexpr uint32_t kUserIsAlone = kVoices + 744, kUserIsQuiet = kVoices + 752, kUserSize = 20, kSounds = kVoices + 820;
    constexpr uint32_t kIsKnown = kVoices + 953;
    enum : uint32_t { kIsThere = 1, kIsHere = 2, kHasHeadset = 8 };  // bits of a player; "here": at this console

    // Who hears whom {+0 all this is used, then lists: for each player one bit for every other, .., +840 who is dead}
    constexpr uint32_t kDead = kVoiceNotes + 840;
    enum : uint32_t { kNear = 4, kAlive = 68, kDeadToo = 132, kInLobby = 196, kAllowed = 260, kTalksTo = 324 };

    bool Is(uint32_t player, uint32_t bit) { return Load8(kIsKnown) != 0 && (Load8(kPlayerBits + player * kPlayerSize) & bit) != 0; }
    uint32_t Entry(uint32_t list, uint32_t player) { return kVoiceNotes + list + player * 4; }
    uint32_t Heard(uint32_t list, uint32_t player) { return Load8(kVoiceNotes) != 0 ? Load32(Entry(list, player)) : 0; }
    bool IsDead(uint32_t player) { return Load8(kVoiceNotes) != 0 && (Load32(kDead) & 1u << player) != 0; }
    void Empty(uint32_t list)
    {
        for (uint32_t player = 0; player < kPlayers16; ++player)
            Store32(Entry(list, player), 0);
    }
    void Add(uint32_t list, uint32_t player, uint32_t other)
    {
        Store32(Entry(list, player), Load32(Entry(list, player)) | 1u << other);
    }

    // Has the player joined, so that they can talk?
    bool HasJoined(PPCContext& ctx, uint8_t* base, uint32_t player) { return True(Call(ctx, base, network_player_is_flagged, player)); }
    // Is a game of this kind running (1: only the menus, 2: a match)?
    bool Runs(PPCContext& ctx, uint32_t kind)
    {
        const uint32_t game = TlsSlot(ctx, kGame);
        return game != 0 && Load8(game + 0xF820) != 0 && Load8(game) == 0 && Load8(game + 1) != 0 && Load32(game + 16) == kind;
    }
    // Another player, at another console
    bool IsRemote(PPCContext& ctx, uint8_t* base, uint32_t player)
    {
        return Is(player, kIsThere) && !Is(player, kIsHere) && HasJoined(ctx, base, player);
    }

    // Tells the sounds of a user whether to change their voice as over a radio, and how
    uint32_t SetRadio(PPCContext& ctx, uint8_t* base, uint32_t user, uint32_t isOn)
    {
        if (Load8(kIsKnown) == 0)
            return ctx.r3.u32;
        Store8(kSounds + 4 + user * 8, isOn);
        return Call(ctx, base, sound_voice_enable_effect, Load32(kSounds + user * 8), 0u, isOn);
    }
}

// Changes something in a session: at once if this console leads it, or by asking the one that does.
//   In:  r3 the session {+0 its functions, .., +40 bits, +68 the request}, r4 (byte), r5 and r6 what, r7 8 more bytes, or 0
//   Out: r3 = 1 if it was done or asked for
// (name unconfirmed)
H3_REPLACE_INT(824116C0, countdown_set_or_ask, {
    constexpr uint32_t kRequestSize = 24, kHasRequest = 2;
    const uint32_t session = ctx.r3.u32, kind = ctx.r4.u32, first = ctx.r5.u32, stopReason = ctx.r6.u32, more = ctx.r7.u32;
    GuestFrame frame(ctx, base, 80);
    // This console leads the session: change it here
    if (True(Call(ctx, base, session_is_established_host, session)))
        return Call(ctx, base, countdown_note, session, kind, first, stopReason, more);
    if (!True(Call(ctx, base, setting_may_be_asked_for, session)))
        return 0;
    // Ask: {+0 and +4 what, +8 nothing, +12 the 8 more bytes, +20 (byte) which kind of change}
    const uint32_t request = frame.Address(0);
    for (uint32_t i = 0; i < kRequestSize; i += 4)
        Store32(request + i, 0);
    Store8(request + 20, kind);
    Store32(request, first);
    Store32(request + 4, stopReason);
    Store32(request + 8, kNone);
    if (more != 0)
        Copy(request + 12, more, 8);
    Copy(session + 68, request, kRequestSize);
    // It is sent when the session's part of the channel has its turn. Tell the session that it has changed
    Store32(session + 40, Load32(session + 40) | kHasRequest);
    CallMethod(ctx, base, session, 4);
    return 1;
})

// Looks after a channel to another console: closes it if nothing was heard for too long, and sends what its parts want to send.
//   In:  r3 the channel {+4 what sends, .., +16 settings, .., +2556 .., +2572 its state, +2620, +2636 when something was heard, +2668}
//   Out: r3 = 1 if something was sent
// (name unconfirmed)
H3_REPLACE_INT(82418210, network_channel_update, {
    enum : uint32_t { kOpens = 3, kIsOpen = 4 };                    // states
    enum : uint32_t { kWasSilent = 7, kWasAskedToClose = 9 };       // why it is closed
    constexpr uint32_t kMostBytes = 1536, kMostExtra = 512, kEveryPart = 16;
    const uint32_t channel = ctx.r3.u32, state = channel + 2572;
    GuestFrame frame(ctx, base, 2352);
    const uint32_t hasMessageAt = frame.Address(32), hasSecondAt = frame.Address(33), sizeAt = frame.Address(36), next = frame.Address(48);
    const uint32_t extraSizeAt = frame.Address(68), numberAt = frame.Address(72), stream = frame.Address(80), extra = frame.Address(240);
    const uint32_t bytes = frame.Address(752);
    const auto IsOpen = [&] { return int32_t(Load32(state)) >= int32_t(kIsOpen); };
    // To go through the parts of a channel: {+0 which, +4, +8, +12 which kind this one is, +16 the part}
    const auto Begin = [&](uint32_t which) {
        Store32(next, which);
        Store32(next + 4, kNone);
        Store32(next + 8, kNone);
        Store32(next + 12, 0);
        Store32(next + 16, 0);
    };
    const auto GoOn = [&] { return True(Call(ctx, base, channel_next_part, channel, next)); };

    // It isn't open yet: ask the other console again
    if (Load32(state) == kOpens && Load8(channel + 2620) != 0)
        Call(ctx, base, channel_ask_again, channel);
    if (Load32(state) == kIsOpen)
    {
        // Nothing was heard for longer than the settings allow
        const uint32_t heard = Load32(channel + 2636);
        const uint32_t now = Load8(kClockIsHeld) != 0 ? Load32(kHeldTime) : Call(ctx, base, system_milliseconds);
        if (int32_t(now - heard) > int32_t(Load32(Load32(channel + 16) + 12)))
            Call(ctx, base, channel_close, channel, kWasSilent);
    }

    // One of its parts may want to close it
    if (IsOpen())
    {
        const uint32_t reasonAt = sizeAt;
        Begin(kEveryPart);
        while (GoOn())
        {
            const uint32_t part = Load32(next + 16);
            Store32(reasonAt, 0);
            if (True(CallMethod(ctx, base, part, 4, reasonAt)))
            {
                Call(ctx, base, channel_close, channel, Load32(reasonAt));
                break;
            }
        }
    }

    bool wasSent = false;
    if (IsOpen())
    {
        // Has any part something to send, and can it wait?
        const uint32_t remote = Load32(channel + 2556);
        bool hasUsual = false, hasOther = false, isUrgent = false;
        Begin(remote == 0 || Load8(remote + 49) == 0 ? 1 : 0);
        while (GoOn())
        {
            const uint32_t part = Load32(next + 16);
            Store8(hasMessageAt, 0);
            if (!True(CallMethod(ctx, base, part, 8, hasMessageAt)))
                continue;
            ((Load32(next + 12) & 32) != 0 ? hasOther : hasUsual) = true;
            if (Load8(hasMessageAt) != 0)
                isUrgent = true;
        }
        Store32(frame.Address(12), kMostExtra);
        Store32(frame.Address(4), extraSizeAt);
        Store32(frame.Address(20), extra);
        if (True(Call(ctx, base, connection_choose_packet, Load32(channel + 4), channel, hasUsual ? 1u : 0u, hasOther ? 1u : 0u,
            isUrgent ? 1u : 0u, hasSecondAt, hasMessageAt, sizeAt)))
        {
            // Yes: write it down, and send it
            Call(ctx, base, bitstream_initialize, stream, bytes, kMostBytes);
            wasSent = true;
            const uint32_t size = Load32(sizeAt);
            Store32(stream, bytes);
            Store32(stream + 8, size);
            Store32(stream + 4, bytes + size);
            Call(ctx, base, bitstream_reset, stream, 0u);
            const uint32_t extraSize = Load32(extraSizeAt), hasSecond = Load8(hasSecondAt), hasExtra = int32_t(extraSize) > 0 ? 1 : 0;
            Store32(frame.Address(4), extraSizeAt);
            Call(ctx, base, channel_send_packet, channel, stream, hasSecond, Load8(hasMessageAt), extraSize, hasExtra != 0 ? extra : 0,
                numberAt, sizeAt);
            Call(ctx, base, channel_note_time, channel, 0u);
            if (hasSecond != 0)
                Call(ctx, base, channel_note_time, channel, 1u);
            if (hasExtra != 0)
                Call(ctx, base, channel_note_time, channel, 2u);
        }
    }
    if (IsOpen())
        // What has arrived, and what was lost
        Call(ctx, base, channel_handle_packet_results, channel);
    // Somebody asked to close it
    if (Load8(channel + 2668) != 0)
    {
        if (int32_t(Load32(state)) > 2)
            Call(ctx, base, channel_close, channel, kWasAskedToClose);
        Store8(channel + 2668, 0);
    }
    return wasSent ? 1 : 0;
})

// What a player at another console does now: takes the newest message about it, if there is one, and uses it for as long as it isn't
// too old.
//   In:  r3 {+0 which player, +4 .., +8 the messages, +16 when the last one came, +20 the last one, 124 bytes}, r4 where to put +4, r5
//        where to put what it does
//   Out: r3 = 1 if it is known
// (name unconfirmed)
H3_REPLACE_INT(8241C810, remote_player_get_action, {
    ppc::FlushModeOff flushModeOff(ctx);
    constexpr uint32_t kMessageKind = 10, kPlayerParts = 16664, kPackedSize = 76, kActionSize = 124;
    const uint32_t player = ctx.r3.u32, to = ctx.r4.u32, actionTo = ctx.r5.u32;
    GuestFrame frame(ctx, base, 288);
    const uint32_t foundAt = frame.Address(0), next = frame.Address(8), packed = frame.Address(16), action = frame.Address(96);
    // Find the newest message with what all players do
    Store32(foundAt, 0);
    Store32(next, kMessageKind);
    Store32(next + 4, 0);
    Call(ctx, base, masked_entry_next, Load32(player + 8), next, foundAt);
    if (const uint32_t found = Load32(foundAt); found != 0)
        if (const uint32_t parts = Load32(found + 12) + kPlayerParts; parts != 0)
        {
            // Each player's part has a bit that says that it is new
            const uint32_t which = Load32(player) + 16, isNew = Load32(parts + 20), bit = ShiftBit(which);
            if ((isNew & bit) != 0)
            {
                Call(ctx, base, memory_copy, packed, parts + which * kPackedSize + 24, kPackedSize);
                Store32(parts + 20, isNew & ~bit);
                Call(ctx, base, player_state_unpack_control, packed, action);
                Call(ctx, base, memory_copy, player + 20, action, kActionSize);
                Store32(player + 16, Load32(TlsSlot(ctx, kGameTime) + 12));
            }
        }
    const uint32_t when = Load32(player + 16);
    // Nothing was ever heard about it
    if (when == kNone)
        return 0;
    const uint32_t time = TlsSlot(ctx, kGameTime);
    const double age = Single(ToReal(Load32(time + 12) - when) * LoadFloat(time + 8));
    if (!(age < LoadFloat(kActionLongestAge)))
        return 0;
    // Give what is known
    Store32(to, Load32(player + 4));
    Call(ctx, base, memory_copy, actionTo, player + 20, kActionSize);
    return 1;
})

// Whom a player at this console hears now.
//   In:  r4 the player
//   Out: r3 = one bit for each other player
// (name unconfirmed)
H3_REPLACE_INT(8241FB28, voice_get_heard, {
    enum : uint32_t { kInMenus = 1, kInMatch = 2 };
    const uint32_t player = ctx.r4.u32;
    GuestFrame frame(ctx, base, 64);
    // Nobody is heard without voices, and in a film
    if (Load8(kVoiceNotes) == 0 || Load8(kIsKnown) == 0 || int32_t(Load32(kKind)) <= 0 || int32_t(Load32(kKind)) > 2)
        return 0;
    if (True(Call(ctx, base, game_is_playback)))
    {
        // For testing: everybody hears everybody
        uint32_t all = 0;
        for (uint32_t other = 0; other < kPlayers16; ++other)
            if (Is(other, kIsThere))
                all |= 1u << other;
        return all;
    }
    if (!HasJoined(ctx, base, player))
        return 0;
    const uint32_t data = Call(ctx, base, network_player_get_data, player);
    if (data == 0)
        return 0;
    // Not in the game yet, or in the menus: as in the lobby. In a match: as somebody alive or dead, and who is nearby
    uint32_t heard = 0;
    if (True(Call(ctx, base, simulation_is_not_in_step)))
        heard = Call(ctx, base, voice_get_heard_by_lobby_player, kVoiceNotes, player);
    else if (const uint32_t state = Load32(TlsSlot(ctx, kGame) + 16); state == kInMenus)
        heard = Heard(kInLobby, player);
    else if (state == kInMatch)
    {
        const uint32_t hearsNear = Call(ctx, base, voice_is_recent, kVoiceNotes, player);
        const bool isDead = IsDead(player);
        heard = Heard(isDead ? kDeadToo : kAlive, player);
        if (True(Call(ctx, base, network_player_is_alive_or_just_died, player)) && (isDead || True(hearsNear)))
            heard |= Heard(kNear, player);
    }
    // In one kind of network game, not everybody may talk to everybody
    if (Load8(kIsKnown) != 0 && Load32(kKind) == 2)
        heard &= Heard(kAllowed, player);
    return heard;
})

// Works out who may talk to whom, by what the players have set and by their teams.
//   In:  nothing
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(82420500, voice_find_allowed, {
    GuestFrame frame(ctx, base, 80);
    Empty(kAllowed);
    for (uint32_t player = 0; player < kPlayers16; ++player)
    {
        if (!Is(player, kIsThere))
            continue;
        // Each one with all others
        for (uint32_t other = 0; other < kPlayers16; ++other)
        {
            if (other == player || !Is(other, kIsThere))
                continue;
            uint32_t mayTalk;
            // Are the players of a match known? Then their settings count, else only the teams
            if (True(Call(ctx, base, network_players_are_known)))
            {
                if (!HasJoined(ctx, base, player) || !HasJoined(ctx, base, other))
                    continue;
                mayTalk = Call(ctx, base, voice_players_can_hear, player, other);
            }
            else
            {
                if (!True(Call(ctx, base, network_users_state_is_3_or_4)))
                    continue;
                mayTalk = Call(ctx, base, network_players_same_team, player, other);
            }
            if (True(mayTalk))
                Add(kAllowed, player, other);
        }
    }
    return ctx.r3.u32;  // whatever the last function left
})

// Works out who is so near to a player at this console that they are heard without a radio.
//   In:  nothing
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(82420658, voice_find_near, {
    ppc::FlushModeOff flushModeOff(ctx);
    constexpr uint32_t kFarthest = 0x8205861C;  // 9.5
    GuestFrame frame(ctx, base, 144);
    const uint32_t place = frame.Address(0), otherPlace = frame.Address(16);
    Empty(kNear);
    if (!Runs(ctx, 2))
        return ctx.r3.u32;
    for (uint32_t player = 0; player < kPlayers16; ++player)
    {
        if (!Is(player, kIsHere) || !HasJoined(ctx, base, player) || !True(Call(ctx, base, player_get_place_for_voice, player, place, 1u)))
            continue;
        const double x = LoadFloat(place), y = LoadFloat(place + 4), z = LoadFloat(place + 8);
        for (uint32_t other = 0; other < kPlayers16; ++other)
        {
            if (!IsRemote(ctx, base, other) || !True(Call(ctx, base, player_get_place_for_voice, other, otherPlace, 1u)))
                continue;
            const double dx = Single(LoadFloat(otherPlace) - x), dy = Single(LoadFloat(otherPlace + 4) - y);
            const double dz = Single(LoadFloat(otherPlace + 8) - z);
            const double distance = Single(std::sqrt(Single(dy * dy + Single(dz * dz + Single(dx * dx)))));
            if (!(distance > LoadFloat(kFarthest)))
                Add(kNear, player, other);
        }
    }
    return ctx.r3.u32;  // whatever the last function left
})

// Can a dead player at this console hear another one? In some games everybody can, in others only their own team.
//   In:  r4 the player here, r5 the other
//   Out: r3 = 1 or 0
// (name unconfirmed)
H3_REPLACE_INT(82420868, voice_dead_can_hear, {
    const uint32_t player = ctx.r4.u32, other = ctx.r5.u32;
    if (!Is(player, kIsThere) || !Is(other, kIsThere) || !Is(player, kIsHere) || Is(other, kIsHere))
        return 0;
    GuestFrame frame(ctx, base, 16);
    return True(Call(ctx, base, game_or_lobby_has_teams)) ? Call(ctx, base, voice_players_can_hear, player, other) : 1;
})

// Works out whom the dead players at this console hear.
//   In:  nothing
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(82420988, voice_find_heard_by_dead, {
    GuestFrame frame(ctx, base, 80);
    Empty(kDeadToo);
    // Only in a match
    if (!Runs(ctx, 2))
        return ctx.r3.u32;
    for (uint32_t player = 0; player < kPlayers16; ++player)
    {
        // Players at this console who are dead and have a headset
        if (!Is(player, kIsHere) || !HasJoined(ctx, base, player) || !Is(player, kHasHeadset) || !IsDead(player))
            continue;
        for (uint32_t other = 0; other < kPlayers16; ++other)
        {
            if (!IsRemote(ctx, base, other))
                continue;
            // Each player at another console: heard or not
            const uint32_t hears = Call(ctx, base, voice_dead_can_hear, kVoiceNotes, player, other), bit = 1u << other;
            const uint32_t entry = Entry(kDeadToo, player), before = Load32(entry);
            Store32(entry, True(hears) ? before | bit : before & ~bit);
        }
    }
    return ctx.r3.u32;  // whatever the last function left
})

// Plays one of the short sounds that belong to talking in a match: 0 a dead player is no longer heard, 1 this player may not talk now.
//   In:  r4 for which player, r5 which sound
//   Out: r3 = the sound, or NONE
// (name unconfirmed)
H3_REPLACE_INT(82420DB8, voice_play_notice_sound, {
    const uint32_t player = ctx.r4.u32, which = ctx.r5.u32;
    // Only in a match
    if (!Runs(ctx, 2))
        return kNone;
    // The sounds are in the tag for matches: {.., +112 how many, +116 the sounds, 16 bytes each}
    const uint32_t messages = Load32(TagData(Load32(Load32(kGameGlobalsTag) + 416)) + 16);
    if (int32_t(which) >= int32_t(Load32(messages + 112)))
        return kNone;
    const uint32_t sound = Load32(Load32(messages + 116) + which * 16 + 12);
    return sound != kNone ? Call(ctx, base, player_play_sound, player, sound, 0u) : kNone;
})

// Works out who hears whom while no match runs: everybody at other consoles.
//   In:  nothing
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(824216B8, voice_find_heard_in_lobby, {
    GuestFrame frame(ctx, base, 48);
    Empty(kInLobby);
    if (!Runs(ctx, 1))
        return ctx.r3.u32;
    for (uint32_t player = 0; player < kPlayers16; ++player)
    {
        if (!Is(player, kIsHere) || !HasJoined(ctx, base, player))
            continue;
        for (uint32_t other = 0; other < kPlayers16; ++other)
            if (IsRemote(ctx, base, other))
                Add(kInLobby, player, other);
    }
    return ctx.r3.u32;  // whatever the last function left
})

// How a player at this console hears another one.
//   In:  r4 the player, r5 the other, r6 how they could: 0 not at all, 1 usual, 2 over the radio, 3 from nearby
//   Out: r3 = 0 not at all, 1 usual, 2 over the radio, 3 from nearby
// (name unconfirmed)
H3_REPLACE_INT(82421E88, voice_get_way, {
    enum : uint32_t { kNotAtAll = 0, kUsual = 1, kRadio = 2, kNearby = 3 };
    const uint32_t player = ctx.r4.u32, other = ctx.r5.u32, wanted = ctx.r6.u32;
    GuestFrame frame(ctx, base, 32);
    // One of the two doesn't want to hear the other
    if (True(Call(ctx, base, network_user_has_mark, player, other)) || True(Call(ctx, base, network_user_has_mark, other, player)))
        return kNotAtAll;
    uint32_t way = kNotAtAll;
    // Without a headset even the usual way goes over the loudspeakers
    switch (wanted)
    {
    case kUsual: way = Is(player, kHasHeadset) ? kUsual : kRadio; break;
    case kRadio: way = kRadio; break;
    case kNearby: way = kNearby; break;
    default: return kNotAtAll;
    }
    // What has the user chosen: hear nobody, or hear all with the headset?
    const uint32_t user = Call(ctx, base, network_player_get_controller, player);
    if (user == kNone)
        return kNotAtAll;
    if (Load8(kIsKnown) != 0)
    {
        if (Load32(kUserIsQuiet + user * kUserSize) == 1)
            return kNotAtAll;
        if (Load32(kUserIsAlone + user * kUserSize) == 1)
            return kUsual;
    }
    if (way != kRadio && way != kNearby)
        return way;
    // It would come out of the loudspeakers for all players at this console: none of them may object
    for (uint32_t here = 0; here < kPlayers16; ++here)
        if (Is(here, kIsHere) && Is(here, kIsThere) && (Load16(kPlayerBits + here * kPlayerSize + 4) & ShiftBit(other)) != 0)
            return kNotAtAll;
    return way;
})

// Notes how the players at this console hear one other player, and changes the sound of that voice to fit: over the radio, or from
// where the other one is.
//   In:  r4 who talks, r5 the ones who hear them {+0 the player, +4 how: 1 usual, 2 over the radio, 3 from nearby, +8 how far}, r6 how many
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(82422070, voice_set_way_of_talker, {
    ppc::FlushModeOff flushModeOff(ctx);
    enum : uint32_t { kUsual = 1, kRadio = 2, kNearby = 3 };
    constexpr uint32_t kListenerSize = 12, kRadioLoudness = 0x820271B8;  // 0.45
    const uint32_t talker = ctx.r4.u32, listeners = ctx.r5.u32, bit = ShiftBit(talker);
    const int32_t count = int32_t(ctx.r6.u32);
    GuestFrame frame(ctx, base, 160);
    uint32_t usual = 0, nearest = kNone;
    bool hasRadio = false;
    // Go through all who hear them
    for (int32_t i = 0; i < count; ++i)
    {
        const uint32_t listener = listeners + uint32_t(i) * kListenerSize, player = Load32(listener), way = Load32(listener + 4);
        usual = way == kUsual ? usual | ShiftBit(player) : usual & ~ShiftBit(player);
        const uint32_t entry = Entry(kTalksTo, player);
        // Not over the loudspeakers
        if (way != kRadio && way != kNearby)
        {
            Store32(entry, Load32(entry) & ~bit);
            continue;
        }
        Store32(entry, Load32(entry) | bit);
        if (way == kRadio)
            hasRadio = true;
        else if (!hasRadio && (nearest == kNone || LoadFloat(listener + 8) < LoadFloat(listeners + nearest * kListenerSize + 8)))
            nearest = uint32_t(i);
    }
    // Those with a headset
    Call(ctx, base, voice_set_headset_listeners, kVoiceNotes, usual, talker);

    // How loud each of the six loudspeakers is; the fourth is the one for low sounds
    const uint32_t loudness = frame.Address(16), place = frame.Address(0);
    const auto SetAll = [&](uint32_t value) {
        for (uint32_t speaker = 0; speaker < 6; ++speaker)
            StoreFloat(loudness + speaker * 4, LoadFloat(speaker == 3 ? uint32_t(kZero) : value));
    };
    // Over the radio: the same from everywhere, and not loud
    if (hasRadio)
        SetAll(kRadioLoudness);
    // From nearby: from the direction where the voice comes from, for the listener who is the nearest
    else
    {
        if (nearest == kNone)
            return SetRadio(ctx, base, talker, 0);
        for (uint32_t i = 0; i < 12; i += 4)
            Store32(place + i, 0);
        const uint32_t listener = Load32(listeners + nearest * kListenerSize);
        if (True(Call(ctx, base, player_get_place_for_voice, talker, place, 0u)))
            Call(ctx, base, voice_get_speaker_shares, kVoiceNotes, listener, place, loudness);
        else
            SetAll(kOne);
    }
    Call(ctx, base, voice_set_speaker_volumes, talker, loudness);
    return SetRadio(ctx, base, talker, 1);
})
