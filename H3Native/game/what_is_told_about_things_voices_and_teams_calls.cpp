// How the changes of units, vehicles, weapons, machines and the map are packed for the other consoles, who hears whose voice, and how
// the players that were found are put into teams.
//
// They call other functions of the game or change its memory, in the same order as the original.
// H3Native/README.md explains how to read these functions; names are guesses.

#include "cseries/random_seeds.h"
#include "cseries/whole_numbers.h"
#include "game/change_writer.h"
#include "game/game_state_layout.h"
#include "objects/call_helpers.h"
#include "replace.h"
#include "types/motor_names.h"
#include "types/variables_levels.h"
#include "types/variables_menus.h"
#include "types/variables_network.h"
#include "types/variables_players.h"
#include "types/string_names.h"

#include <bit>
#include <cmath>
#include <cstdint>
#include <optional>

namespace names = h3::native::names;  // the game's own names for parts, animations and values

H3_GAME_FUNCTION(82080608, system_milliseconds);
H3_GAME_FUNCTION(820817B0, memory_copy_fast);
H3_GAME_FUNCTION(82087AF0, tag_get);
H3_GAME_FUNCTION(82089438, latched_value_get_byte);
H3_GAME_FUNCTION(820A2B80, real_quantize);
H3_GAME_FUNCTION(820A2DC0, bitstream_write_finish);
H3_GAME_FUNCTION(820DD5B0, motor_action_may_begin);
H3_GAME_FUNCTION(820E2F78, object_set_fixed_in_physics);
H3_GAME_FUNCTION(820EDFF8, object_submit_action);
H3_GAME_FUNCTION(820F6D30, effect_new_data_initialize);
H3_GAME_FUNCTION(820F6DD8, effect_make);  // effect_create_at_object_helper
H3_GAME_FUNCTION(820FBB18, object_count_stuck_on_carrier);
H3_GAME_FUNCTION(82198250, array_construct);
H3_GAME_FUNCTION(822085C8, engine_round_counts);
H3_GAME_FUNCTION(822208B0, bits_write_axes);
H3_GAME_FUNCTION(822210E8, bitstream_reset);
H3_GAME_FUNCTION(82221228, bitstream_write_memory);
H3_GAME_FUNCTION(82221398, bitstream_write_bool);
H3_GAME_FUNCTION(82221480, bitstream_write_bits);
H3_GAME_FUNCTION(82221768, bitstream_read_bits);
H3_GAME_FUNCTION(8226D7E8, forge_is_running);
H3_GAME_FUNCTION(8228FF10, animation_start_by_name);
H3_GAME_FUNCTION(822AFB18, vector3d_pack_19_bits);
H3_GAME_FUNCTION(82329390, unit_get_ways_to_take_weapon);
H3_GAME_FUNCTION(82329A20, weapon_choice_get_answer);
H3_GAME_FUNCTION(823549A8, unit_begin_plain_task);
H3_GAME_FUNCTION(823588C0, device_set_power);
H3_GAME_FUNCTION(82358938, device_group_set);
H3_GAME_FUNCTION(82358AE8, device_set_position_immediate);
H3_GAME_FUNCTION(82358CF8, object_tree_devices_wake);
H3_GAME_FUNCTION(82361E60, object_has_animation_or_for_fighting);
H3_GAME_FUNCTION(823A0E60, address_from_secure_address);
H3_GAME_FUNCTION(823A0FD8, network_addresses_are_same_console);
H3_GAME_FUNCTION(823A1338, console_get_own_number);
H3_GAME_FUNCTION(823A1600, session_is_host);
H3_GAME_FUNCTION(823A1660, session_is_leaving);
H3_GAME_FUNCTION(823ADBD8, bitstream_write_point);
H3_GAME_FUNCTION(823ADDB0, bitstream_read_point);
H3_GAME_FUNCTION(823AF138, simulation_entity_get_object);
H3_GAME_FUNCTION(823BFE40, simulation_queue_make_room);
H3_GAME_FUNCTION(823C0018, simulation_queue_add);
H3_GAME_FUNCTION(823C02F0, voice_player_speaks);
H3_GAME_FUNCTION(823C0A58, voice_get_reachable_consoles);
H3_GAME_FUNCTION(823C9730, session_members_clear);
H3_GAME_FUNCTION(823C9928, session_add_console);
H3_GAME_FUNCTION(823C9C08, session_find_peer_of);
H3_GAME_FUNCTION(823C9C78, session_find_console_by_address);
H3_GAME_FUNCTION(823C9EC8, session_address_is_host);
H3_GAME_FUNCTION(823C9F90, bit_vector16_first_set);
H3_GAME_FUNCTION(823C9FE0, bit_vector16_next_set);
H3_GAME_FUNCTION(823CA598, session_console_is_awaited);
H3_GAME_FUNCTION(823CC438, session_row_add);
H3_GAME_FUNCTION(823CE808, session_close);
H3_GAME_FUNCTION(823D0AF0, session_send_join_abort);
H3_GAME_FUNCTION(823D1748, session_test_player_request);
H3_GAME_FUNCTION(823D9518, connections_find_by_channel);
H3_GAME_FUNCTION(823D9568, connection_send);
H3_GAME_FUNCTION(823D9E28, connection_answer);
H3_GAME_FUNCTION(823D9EA0, connection_get_or_open);
H3_GAME_FUNCTION(823DCB18, network_get_players_for_speed);
H3_GAME_FUNCTION(823DD2B0, playlist_get_team_difference);
H3_GAME_FUNCTION(823DD3A8, playlist_get_team_count);
H3_GAME_FUNCTION(823DD3F8, playlist_get_team_size);
H3_GAME_FUNCTION(823EE730, message_types_add_current);
H3_GAME_FUNCTION(823EE8A8, view_add_message);
H3_GAME_FUNCTION(823FE040, system_session_get_flags);
H3_GAME_FUNCTION(823FE230, system_session_get_description);
H3_GAME_FUNCTION(823FE418, system_session_get_id);
H3_GAME_FUNCTION(82404538, web_request_add_download);
H3_GAME_FUNCTION(8240B3A8, shared_object_begin_making);
H3_GAME_FUNCTION(8240B530, shared_object_make_from_state);
H3_GAME_FUNCTION(8240BFF0, shared_object_apply_state);
H3_GAME_FUNCTION(8240CB38, shared_object_write_changes);
H3_GAME_FUNCTION(8240EB58, tag_write_to_message);
H3_GAME_FUNCTION(8241B070, thing_sender_note_change);
H3_GAME_FUNCTION(8241EAE0, voice_has_pieces_for_console);
H3_GAME_FUNCTION(8241F430, voice_choose_consoles);
H3_GAME_FUNCTION(82420DB8, voice_play_notice_sound);
H3_GAME_FUNCTION(82420E78, player_play_sound);
H3_GAME_FUNCTION(824229B0, network_player_is_alive_or_just_died);
H3_GAME_FUNCTION(82422A88, network_player_is_playing);
H3_GAME_FUNCTION(824241A0, session_set_state);
H3_GAME_FUNCTION(82424200, session_begin_joining);
H3_GAME_FUNCTION(82426D40, session_machine_is_in_match);
H3_GAME_FUNCTION(82434118, item_shared_write_changes_with_limit);
H3_GAME_FUNCTION(8243CE98, gathering_get_reason);
H3_GAME_FUNCTION(824409A0, team_add_player);
H3_GAME_FUNCTION(82440A48, team_clear);
H3_GAME_FUNCTION(82440AF0, team_add_party);
H3_GAME_FUNCTION(82440DD8, teams_get_largest_size_difference);
H3_GAME_FUNCTION(82440E60, teams_fill);
H3_GAME_FUNCTION(82441A88, teams_can_be_filled);
H3_GAME_FUNCTION(82441C00, teams_make);
H3_GAME_FUNCTION(82446E00, console_knows_shared_thing);
H3_GAME_FUNCTION(82446E88, change_writer_begin);
H3_GAME_FUNCTION(8247F500, menus_listen_to_user);
H3_GAME_FUNCTION(8257B878, playlist_get_skill_distance);
H3_GAME_FUNCTION(8258E090, memory_copy);
H3_GAME_FUNCTION(8258E5C0, memory_fill);  // memset

namespace
{
    using namespace h3::native::objects::call_helpers;
    namespace actions = h3::native::actions;
    using namespace h3::native::cseries::whole_numbers;
    using namespace h3::native::vars;
    namespace objects = h3::native::objects;
    namespace tls = h3::native::game::tls;  // the list of each thread: where the parts of the game's state are
    namespace ppc = h3::native::cseries::ppc;
    using namespace h3::native::cseries::random_seeds;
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
    constexpr uint32_t kLowestSkill = 0x82025B54;
    constexpr uint32_t kHighestSkill = 0x82025B58;
    constexpr uint32_t kNobody1 = 0x82029720;
    constexpr uint32_t kNobody2 = 0x82029724;
    constexpr uint32_t kNobody3 = 0x82029728;
    constexpr uint32_t kVoicesForSlow = 0x82809E80;  // to how many consoles a slow connection can send voices ..
    constexpr uint32_t kVoicesForFast = 0x82809E84;  // .. and a fast one
    constexpr uint32_t kConsolesWithVoice = 0x82809E98;
    constexpr uint32_t kTalkButtons = 0x829E764A;

    // The square of the length of (x, y, z), added up in the order of the original: z, then y, then x
    double SquaredLength(double x, double y, double z)
    {
        return Single(x * x + Single(y * y + Single(z * z)));
    }

    // The time now in milliseconds. While the game plays a film or a test, the time can be fixed
    uint32_t Now(PPCContext& ctx, uint8_t* base)
    {
        return Load8(kClockIsHeld) != 0 ? Load32(kHeldTime) : Call(ctx, base, system_milliseconds);
    }

    // One of the players of the match, or 0 if nobody has this number. The list: {.., +36 how many bytes each has, .., +56 how many places,
    // .., +68 where the first one is}. The first word of a player is 0 if the place is free
    uint32_t PlayerEntry(PPCContext& ctx, uint32_t player)
    {
        const uint32_t players = TlsSlot(ctx, kPlayers);
        if (player == kNone || int32_t(player) < 0 || int32_t(player) >= int32_t(Load32(players + 56)))
            return 0;
        const uint32_t entry = Load32(players + 36) * player + Load32(players + 68);
        return Load16(entry) != 0 ? entry : 0;
    }

    // The number of a player with the "version" of their place in front of it
    uint32_t PlayerHandle(uint32_t entry, uint32_t player)
    {
        return uint32_t(Load16(entry)) << 16 | player;
    }

    // ---- The search for a match. A "gathering" is a group of players that might play together: {.., +4 how many, +8 who is there (one bit for
    // each of 16), +12 for each: {their console, their party}, .., +140 the skill of all, +144 the highest, +148 the lowest one, +152 and +156 two
    // other numbers, .., +200 for each: {their skill, two other numbers, +12 the skill that counts}, .., +460 how many parties, .., +472 the
    // parties, 32 bytes for each: {how many players, .., +8 the skill of all, +12 the highest, +16 the lowest one, +20 and +24 the two numbers}}

    bool IsInGathering(uint32_t gathering, uint32_t player)
    {
        return (ShiftBit(player) & Load32(gathering + 8)) != 0;
    }

    // How many levels others may be away from a skill: the playlist says so if skill counts in it (kinds 1 and 3)
    uint32_t LevelsAround(uint32_t skill)
    {
        const uint32_t playlist = Load32(kOnlineSettings);
        if (playlist == 0)
            return 0;
        const uint32_t kind = Load32(playlist + 60);
        if (kind != 1 && kind != 3)
            return 50;
        return Load8(playlist + 428 + (int32_t(skill - 1) < 0 ? 0 : skill - 1));
    }

    // ---- Streams of bits: numbers are written with just as many bits as they need

    // Begins to write a stream (160 bytes: {begin, +4 end, +8 size, .., +20 whether it is broken, +24 how many bits are written, .., +40 how
    // many bits still wait, ..}) into the memory from `begin` to `end`
    void OpenStream(PPCContext& ctx, uint8_t* base, uint32_t stream, uint32_t begin, uint32_t end, uint32_t size)
    {
        Store32(stream, begin);
        Store32(stream + 12, 1);
        Store32(stream + 4, end);
        Store32(stream + 8, size);
        Call(ctx, base, bitstream_reset, stream, 0u);
        const uint32_t beginNow = Load32(stream);
        Store32(stream + 12, 1);
        Store32(stream + 16, 1);
        Store8(stream + 20, 0);
        for (uint32_t at = 24; at <= 40; at += 4)
            Store32(stream + at, 0);
        Store32(stream + 44, beginNow);
        Store32(stream + 48, 0);
        Store32(stream + 52, 0);
        Store32(stream + 152, 0);
        Store32(stream + 156, 0);
    }

    // Did more go into the stream than it has room for?
    bool HasFailed(uint32_t stream)
    {
        return Load8(stream + 20) != 0 || int32_t(Load32(stream + 24)) > int32_t(Load32(stream + 8) << 3);
    }

    // How many bytes the stream has now
    uint32_t BytesUsed(uint32_t stream)
    {
        return uint32_t(int32_t(Load32(stream + 40) + Load32(stream + 24) + 7) / 8);
    }

    void Write(PPCContext& ctx, uint8_t* base, uint32_t stream, uint32_t value, uint32_t bits)
    {
        Call(ctx, base, bitstream_write_bits, stream, value, bits);
    }

    void WriteYesNo(PPCContext& ctx, uint8_t* base, uint32_t stream, uint32_t value)
    {
        Call(ctx, base, bitstream_write_bool, stream, value);
    }

    // A number of an object or of something like it: the version of its place in 16 bits, and the place in 11
    void WriteHandle(PPCContext& ctx, uint8_t* base, uint32_t stream, uint32_t handle)
    {
        Write(ctx, base, stream, handle >> 16, 16);
        Write(ctx, base, stream, handle & 0xFFFF, 11);
    }

    // The number of a shared thing, that all consoles know: its place in 10 bits, and the version of the place in 4
    void WriteThing(PPCContext& ctx, uint8_t* base, uint32_t stream, uint32_t thing)
    {
        Write(ctx, base, stream, thing & 0x3FF, 10);
        Write(ctx, base, stream, thing >> 28, 4);
    }

    // Something that can also be -1: one bit says whether it is there, and `write` writes it. (The original also reads the value twice)
    template <class Read, class WriteValue>
    void WriteOrNone(PPCContext& ctx, uint8_t* base, uint32_t stream, const Read& read, const WriteValue& write)
    {
        WriteYesNo(ctx, base, stream, read() != kNone ? 1 : 0);
        const uint32_t value = read();
        if (value != kNone)
            write(value);
    }

    // A number with a point, between `lowest` and `highest`: this range is cut into equal steps, as many as the bits can count
    void WriteFraction(PPCContext& ctx, uint8_t* base, uint32_t stream, double value, double lowest, double highest, uint32_t bits,
        uint32_t areEndsExact)
    {
        ctx.f1.f64 = value;
        ctx.f2.f64 = lowest;
        ctx.f3.f64 = highest;
        const uint32_t step = Call(ctx, base, real_quantize, stream, 0u, 0u, bits, areEndsExact, 0u);
        Write(ctx, base, stream, step, bits);
        Store32(stream + 48, Load32(stream + 48) + bits);
    }

    // A text, letter by letter, up to and with the zero at its end. The stream also counts (+48) how many bits texts may take: all of their
    // letters, or a single one for an empty text
    template <uint32_t kBytesOfLetter>
    void WriteText(PPCContext& ctx, uint8_t* base, uint32_t stream, uint32_t text, uint32_t most)
    {
        const auto Letter = [&](uint32_t index) { return kBytesOfLetter == 1 ? uint32_t(Load8(text + index)) : uint32_t(Load16(text + index * 2)); };
        Store32(stream + 48, (Letter(0) != 0 ? most : 1) * kBytesOfLetter * 8 + Load32(stream + 48));
        for (uint32_t index = 0; index < most; ++index)
        {
            const uint32_t letter = Letter(index);
            Write(ctx, base, stream, letter, kBytesOfLetter * 8);
            if (letter == 0)
                break;
        }
    }

    // Copies a few words of 32 bits
    void CopyWords(uint32_t to, uint32_t from, uint32_t count)
    {
        for (uint32_t at = 0; at < count * 4; at += 4)
            Store32(to + at, Load32(from + at));
    }

    // Begins anew with the requests to the host: another attempt (+426712), nothing sent and nobody named so far
    void ForgetRequests(uint32_t session)
    {
        Store32(session + 426712, Load32(session + 426712) + 1);
        Store32(session + 20224, 0);
        Store32(session + 20228, 0);
        Store32(session + 426716, kNone);
        Store32(session + 426720, kNone);
    }

    // Puts a note about a shared thing into the row that goes to all consoles: its kind, its number, and, if wanted, a yes or no.
    // `memory` is a part of the stack: +0 the place in the row, +16 a stream, +176 the 512 bytes that it writes to
    uint32_t TellAboutThing(PPCContext& ctx, uint8_t* base, uint32_t memory, uint32_t kindOfNote, uint32_t sharedThing,
        std::optional<uint32_t> yesNo)
    {
        const uint32_t entryAt = memory, stream = memory + 16, bytes = memory + 176;
        OpenStream(ctx, base, stream, bytes, bytes + 512, 512);
        const uint32_t thing = Load32(sharedThing + 12);
        Write(ctx, base, stream, Load32(sharedThing + 4), 5);
        WriteHandle(ctx, base, stream, thing);
        if (yesNo)
            WriteYesNo(ctx, base, stream, *yesNo);
        Call(ctx, base, bitstream_write_finish, stream);
        if (HasFailed(stream))
            return stream;
        // Get a place in the row, copy the bytes there, and let it go
        Store32(entryAt, 0);
        const uint32_t byteCount = BytesUsed(stream), simulation = Load32(kSimulationWorld);
        const uint32_t room = Call(ctx, base, simulation_queue_make_room, simulation, kindOfNote, byteCount, entryAt);
        const uint32_t entry = Load32(entryAt);
        if (entry == 0)
            return room;
        Call(ctx, base, memory_copy, Load32(entry + 12), bytes, byteCount);
        Call(ctx, base, simulation_queue_add, simulation, entry);
        return simulation;
    }

    // A shared thing keeps its place when another console becomes the host, but its "version" goes up by one (it has 4 bits, so after 15
    // comes 0). So everybody can see that an old number is out of date
    uint32_t NextVersion(uint32_t thing) { return ((thing >> 28) + 1) << 28 | (thing & 0x3FF); }

    // Gives the shared thing whose number stands at an address its next version, if there is one
    void RenewThing(uint32_t at)
    {
        if (const uint32_t thing = Load32(at); thing != kNone)
            Store32(at, NextVersion(thing));
    }
}

// Packs what has changed on a shared thing for another console, if there is room for it.
//   In:  r3 sender: {.., +24 the list of all shared things, .., +44 the things that wait, ..}
//        r4 waitingPlace: which of the things that wait
//        r5 room: only handed on
//        r6 stream: the packet, written bit by bit
//        r7 bitsKeptFree: how many bits others still need
//   Out: r3 = 1 if it had room, else the stream stands where it was
H3_REPLACE_INT(8241AEB0, thing_sender_write_change, {
    const uint32_t bitsKeptFree = ctx.r7.u32, stream = ctx.r6.u32, room = ctx.r5.u32, waitingPlace = ctx.r4.u32, sender = ctx.r3.u32;
    GuestFrame frame(ctx, base, 112);
    const uint32_t changesWrittenAt = frame.Address(16);
    // What waits: 16 bytes each: {the thing, +4 which parts of it have changed}
    const uint32_t waiting = sender + 44 + waitingPlace * 16;
    Store32(changesWrittenAt, 0);
    const uint32_t thing = Load32(waiting);
    // Put a mark into the stream, so that it can go back to here
    Call(ctx, base, message_types_add_current, stream);
    Write(ctx, base, stream, 3, 3);
    WriteThing(ctx, base, stream, thing);
    // How it is written depends on the kind of the thing. (40 bytes for each thing: {.., +20 its kind, .., +48 size of its state, +52 the state})
    Store32(frame.Address(4), bitsKeptFree);
    Store8(frame.Address(15), 1);
    const uint32_t things = Load32(Load32(sender + 24)), kindList = Load32(things + 12), entry = things + (thing & 0x3FF) * 40;
    const uint32_t kind = Load32(kindList + (Load32(entry + 20) + 1) * 4), changesWanted = Load32(waiting + 4);
    Store32(changesWrittenAt, 0);
    const uint32_t isWritten = CallMethod(ctx, base, kind, 60, 0u, changesWanted, changesWrittenAt,
        Load32(entry + 48), Load32(entry + 52), room, stream);
    const uint32_t changesWritten = Load32(changesWrittenAt);
    const uint32_t marks = Load32(stream + 52) - 1;
    const uint32_t bitsLeft = (Load32(stream + 8) << 3) - Load32(stream + 40) - Load32(stream + 24);
    Store32(stream + 52, marks);
    if (True(isWritten) && changesWritten != 0 && int32_t(bitsLeft) >= int32_t(bitsKeptFree))
    {
        // Note what the other console was told
        Call(ctx, base, thing_sender_note_change, sender, thing, changesWritten);
        return 1;
    }
    // It didn't fit: back to the mark (24 bytes of the stream were kept there)
    Call(ctx, base, memory_copy_fast, stream + 24, stream + 56 + marks * 24, 24u);
    return 0;
})

// Packs an event for the row of all consoles: its kind, the things it is about, and what it says.
//   In:  r3 memory: 1024 bytes
//        r5 byteCount: goes here
//        r6 kindOfEvent
//        r7 thingCount
//        r8 things
//        r9 contents
//        r10 contentSize
//   Out: r3 = 1 if it had room
H3_REPLACE_INT(8241CA80, event_pack, {
    const uint32_t contentSize = ctx.r10.u32, contents = ctx.r9.u32, things = ctx.r8.u32, thingCount = ctx.r7.u32, kindOfEvent = ctx.r6.u32,
        byteCountAt = ctx.r5.u32, memory = ctx.r3.u32;
    GuestFrame frame(ctx, base, 240);
    const uint32_t stream = frame.Address(0);
    OpenStream(ctx, base, stream, memory, memory + 1024, 1024);
    // What kind of event it is, and the things that it is about
    Write(ctx, base, stream, kindOfEvent, 6);
    Write(ctx, base, stream, thingCount, 2);
    for (uint32_t index = 0; int32_t(index) < int32_t(thingCount); ++index)
    {
        const uint32_t thing = Load32(things + index * 4);
        WriteYesNo(ctx, base, stream, thing != kNone ? 1 : 0);
        if (thing != kNone)
            WriteHandle(ctx, base, stream, thing);
    }
    // What it says: each kind writes this in its own way
    const uint32_t kind = Load32(Load32(kSimulationTypes) + (kindOfEvent + 34) * 4);
    CallMethod(ctx, base, kind, 40, contentSize, contents, stream, 0u);
    Call(ctx, base, bitstream_write_finish, stream);
    Store32(byteCountAt, BytesUsed(stream));
    return HasFailed(stream) ? 0 : 1;
})

// Puts into the row of all consoles that a shared thing goes away.
//   In:  r3 sharedThing: +4 the kind, +12 the number
//        r4 isAlsoGoneHere
// (name unconfirmed)
H3_REPLACE_INT(8241D198, simulation_queue_add_thing_end, {
    const uint32_t isAlsoGoneHere = ctx.r4.u32, sharedThing = ctx.r3.u32;
    GuestFrame frame(ctx, base, 736);
    return TellAboutThing(ctx, base, frame.Address(0), 4, sharedThing, isAlsoGoneHere);
})

// Puts into the row of all consoles that a shared thing belongs to another console from now on.
//   In:  r3 sharedThing: +4 the kind, +12 the number
// (name unconfirmed)
H3_REPLACE_INT(8241D428, simulation_queue_add_thing_taken_over, {
    const uint32_t sharedThing = ctx.r3.u32;
    GuestFrame frame(ctx, base, 736);
    return TellAboutThing(ctx, base, frame.Address(0), 5, sharedThing, std::nullopt);
})

// Packs a new shared thing for the row of all consoles: its kind, its number, and all that is known about it.
//   In:  r3 memory: 1024 bytes, where it is written
//        r5 thing: its number
//        r6 entry: {.., +4 its kind, +8 and +12 what never changes about it (size, address), +16 and +20 its state (size, address)}
//        r7 changes: one bit for each part of the state that is written
//        r8 byteCountAt: how many bytes it has goes here
//   Out: r3 = 1 if it had room
H3_REPLACE_INT(8241D760, thing_pack_new, {
    const uint32_t byteCountAt = ctx.r8.u32, changes = ctx.r7.u32, entry = ctx.r6.u32, thing = ctx.r5.u32, memory = ctx.r3.u32;
    GuestFrame frame(ctx, base, 256);
    const uint32_t stream = frame.Address(32);
    OpenStream(ctx, base, stream, memory, memory + 1024, 1024);
    // Which one it is, and which parts of its state follow
    const uint32_t kindNumber = Load32(entry + 4), kind = Load32(Load32(kSimulationTypes) + (kindNumber + 1) * 4);
    Write(ctx, base, stream, kindNumber, 5);
    WriteHandle(ctx, base, stream, thing);
    Write(ctx, base, stream, changes, 32);
    // What never changes about it; its kind writes this and the state in its own way
    CallMethod(ctx, base, kind, 52, Load32(entry + 8), Load32(entry + 12), 0u, stream, 0u);
    if (changes != 0)
    {
        const uint32_t changesWrittenAt = frame.Address(16);
        Store32(changesWrittenAt, 0);
        Store8(frame.Address(15), 0);
        Store32(frame.Address(4), 0);
        CallMethod(ctx, base, kind, 60, 1u, changes, changesWrittenAt, Load32(entry + 16), Load32(entry + 20), 0u, stream);
    }
    Call(ctx, base, bitstream_write_finish, stream);
    Store32(byteCountAt, BytesUsed(stream));
    return HasFailed(stream) ? 0 : 1;
})

// Packs a change of a shared thing (a player's body, a vehicle, the points ..) once, so that it can be sent to several consoles.
//   In:  r3 1,024 bytes to pack it into
//        r5 the thing in the list of shared things: {.., +4 its kind, .., +16 the size of its state, +20 its state}
//        r6 its handle
//        r7 which parts of its state have changed, one bit for each
//        r8 where to put how many bytes it has become
//   Out: r3 = 1 if there was room for it
H3_REPLACE_INT(8241DAF0, thing_pack_change, {
    constexpr uint32_t kRoom = 1024, kPackChange = 60;
    const uint32_t memory = ctx.r3.u32, entry = ctx.r5.u32, thing = ctx.r6.u32, changes = ctx.r7.u32, byteCount = ctx.r8.u32;
    GuestFrame frame(ctx, base, 256);
    const uint32_t stream = frame.Address(32), nothing = frame.Address(16);
    OpenStream(ctx, base, stream, memory, memory + kRoom, kRoom);
    // What it is: its kind, the two halves of its handle, and what has changed
    Write(ctx, base, stream, Load32(entry + 4), 5);
    Write(ctx, base, stream, thing >> 16, 16);
    Write(ctx, base, stream, thing & 0xFFFF, 11);
    Write(ctx, base, stream, changes, 32);
    // Each kind packs its changes in its own way. The last two arguments lie on the stack
    Store8(frame.Address(15), 0);
    Store32(frame.Address(4), 0);
    Store32(nothing, 0);
    const uint32_t kind = Load32(Load32(kSimulationTypes) + (Load32(entry + 4) + 1) * 4);
    CallMethod(ctx, base, kind, kPackChange, 0u, changes, nothing, Load32(entry + 16), Load32(entry + 20), 0u, stream);
    Call(ctx, base, bitstream_write_finish, stream);
    Store32(byteCount, BytesUsed(stream));
    return HasFailed(stream) ? 0 : 1;
})

// Puts the pieces of a player's voice into a packet, as many as fit, and notes that the console has them now. Pieces that nobody waits for
// any more are thrown away.
//   In:  r3 the pieces: {(byte) in use, +4 how many, +8 (2 bytes) which consoles wait for some, one bit for each, +12 the player, +16 the
//          pieces, 18 bytes each: {for which consoles, +2 for which ones it has to be passed on, +4 (byte) what kind, +6 which consoles
//          still wait for it, +8 ten bytes of sound}, .., +304 for each console: {how many pieces wait for it, +4 how many bytes}}
//        r4 where to put the player and how many pieces, one byte each
//        r5 where to put the pieces
//        r6 how many bytes there is room for
//        r7 the console
//        r8 1 if that console passes the pieces on to the others: then they say to whom (1 byte)
//   Out: r3 = how many bytes were written, with those of r4, or -1 if the console waits for nothing
// (name unconfirmed)
H3_REPLACE_INT(8241E628, voice_pieces_write_player, {
    constexpr uint32_t kPieces = 16, kPieceSize = 18, kSoundSize = 10, kWaiting = 304, kConsoles = 16;
    const uint32_t pieces = ctx.r3.u32, head = ctx.r4.u32, memory = ctx.r5.u32, room = ctx.r6.u32, console = ctx.r7.u32;
    const bool isPassedOn = True(ctx.r8.u32);
    if (Load8(pieces) == 0)
        return 0;
    const uint32_t itsBit = ShiftBit(console);
    if ((Load16(pieces + 8) & itsBit) == 0 || console >= kConsoles)
        return kNone;
    const auto Count = [&] { return int32_t(Load32(pieces + 4)); };
    const auto Piece = [&](int32_t i) { return pieces + kPieces + uint32_t(i) * kPieceSize; };

    // Write one piece after the other. Which ones are still needed after that? One bit for each
    const uint32_t size = (isPassedOn ? 3 : 1) + kSoundSize;
    uint32_t to = memory, left = room - 2, written = 0;
    uint32_t needed = uint16_t(ShiftBit(uint32_t(Count())) - 1);
    for (int32_t i = 0; i < Count(); ++i)
    {
        const uint32_t piece = Piece(i);
        // It has this one already
        if ((Load16(piece + 6) & itsBit) == 0)
            continue;
        if (int32_t(left) < int32_t(size))
            break;
        Store8(to++, Load8(piece + 4));
        if (isPassedOn)
        {
            const uint32_t others = Load16(piece + 2);
            Store16(to, others != 0 ? others : itsBit);
            to += 2;
        }
        CopyBytes(to, piece + 8, kSoundSize);
        to += kSoundSize;
        // Now it doesn't wait for this one any more
        Store16(piece + 6, Load16(piece + 6) & ~itsBit);
        const uint32_t waiting = pieces + kWaiting + console * 8;
        Store32(waiting + 4, Load32(waiting + 4) - kSoundSize);
        Store32(waiting, Load32(waiting) - 1);
        if (Load16(piece + 6) == 0)
            needed &= ~ShiftBit(uint32_t(i));
        left -= size;
        ++written;
    }
    Store8(head + 1, written);
    Store8(head, Load32(pieces + 12));

    // Throw away what nobody needs: the others move together
    if (needed != ShiftBit(uint32_t(Count())) - 1)
    {
        int32_t kept = 0;
        for (int32_t i = 0; i < Count(); ++i)
        {
            if ((needed & ShiftBit(uint32_t(i))) == 0)
                continue;
            if (i != kept)
                CopyBytes(Piece(kept), Piece(i), kPieceSize);
            ++kept;
        }
        Store32(pieces + 4, uint32_t(kept));
    }
    // Which consoles still wait for something?
    Store16(pieces + 8, 0);
    for (int32_t i = 0; i < Count(); ++i)
        Store16(pieces + 8, Load16(Piece(i) + 6) | Load16(pieces + 8));
    return to - memory + 2;
})

// Tells how many bytes all voices need that wait for a console.
//   In:  r4 console
// (name unconfirmed)
H3_REPLACE_INT(8241EBE8, voice_get_size_for_console, {
    const uint32_t console = ctx.r4.u32;
    GuestFrame frame(ctx, base, 32);
    if (Load8(kVoicePacketsAreReady) == 0 || !True(Call(ctx, base, voice_has_pieces_for_console, kVoicePacketsAreReady, console)))
        return 0;
    const uint32_t passingConsole = Load8(kVoicesAreReady) != 0 ? Load32(kVoices) : 0;
    // 2 bytes for the head, and then for each player who has said something: 2 bytes for the player, what was recorded, and for each piece its
    // length. The console that passes voices on also gets 2 bytes for each piece that say who shall hear it
    uint32_t bytes = 2;
    for (uint32_t player = 0; player < 16; ++player)
    {
        // {1 if used, .., +8 which consoles still need something (one bit each), .., +304 for each console how many pieces and how many bytes}
        const uint32_t voice = kVoicePackets + player * 432;
        if (Load8(voice) == 0 || (uint32_t(Load16(voice + 8)) & ShiftBit(console)) == 0)
            continue;
        const uint32_t waiting = voice + 304 + console * 8, forEachPiece = console == passingConsole ? 3 : 1;
        bytes = forEachPiece * Load32(waiting) + Load32(waiting + 4) + 2 + bytes;
    }
    return bytes;
})

// Decides to which consoles this one sends a voice itself, and for which ones another console must pass it on.
//   In:  r3 first: only given back
//        r4 consolesWanted: one bit for each
//        r5 split: +0 who gets it from here, +2 for whom it is passed on
// (name unconfirmed)
H3_REPLACE_INT(8241F158, voice_split_consoles, {
    const uint32_t split = ctx.r5.u32, consolesWanted = ctx.r4.u32, first = ctx.r3.u32;
    const uint32_t home = ctx.r1.u32;  // the caller's part of the stack, where a function can keep its arguments
    GuestFrame frame(ctx, base, 80);
    const uint32_t areReady = Load8(kVoiceRouterIsReady);
    Store16(split + 2, 0);
    Store16(split, 0);
    if (areReady == 0 || consolesWanted == 0)
        return first;
    const bool isSoundReady = Load8(kVoicesAreReady) != 0;
    const auto IfReady = [&](uint32_t place) { return isSoundReady ? Load32(place) : 0; };

    // To how many consoles may it send? That depends on how fast the connection is: 1 and 2 are slow, 3 and 4 fast
    const uint32_t speed = IfReady(kVoiceRules);
    uint32_t mostConsoles = 0;
    switch (speed)
    {
    case 3:
    case 4:
        mostConsoles = Load32(kVoicesForFast);
        break;
    case 1:
    case 2:
        mostConsoles = Load32(kVoicesForSlow);
        break;
    }
    const uint32_t mostConsolesAt = frame.Address(4), sentAt = frame.Address(2), isPassedOnAt = frame.Address(0);
    Store32(mostConsolesAt, mostConsoles);
    if (int32_t(mostConsoles) <= 0)
        return first;

    // Is there another console that passes voices on, and does it take part itself?
    const uint32_t passingConsole = IfReady(kVoices), passingBit = ShiftBit(passingConsole), withVoice = IfReady(kConsolesWithVoice);
    const bool hasPassing = isSoundReady && passingConsole != kNone && Load32(kVoiceOwnConsole) != passingConsole && (passingBit & withVoice) != 0;
    const uint32_t kindOfConnection = IfReady(kVoiceConnectionKind);
    Store16(sentAt, 0);
    Store8(isPassedOnAt, 0);
    bool isAllPassedOn = false;
    if (hasPassing && (kindOfConnection == 1 || kindOfConnection == 2))
    {
        // A bad connection: everything goes to that console only
        Store8(isPassedOnAt, 1);
        Store32(mostConsolesAt, 1);
        isAllPassedOn = true;
    }
    else if (!hasPassing && kindOfConnection == 2)
        Store32(mostConsolesAt, 1);

    uint32_t last = passingBit & withVoice, wanted = consolesWanted, notReached = 0;
    if (!isAllPassedOn)
    {
        const uint32_t wantedAt = home + 28;
        Store32(wantedAt, withVoice & consolesWanted);
        // Those that this console can't send to itself
        notReached = (consolesWanted & ~withVoice) & 0xFFFF;
        if (notReached != 0)
            Store8(isPassedOnAt, 1);
        // Takes consoles out of the wanted ones as long as it may send to more
        const auto Choose = [&](uint32_t from) {
            Call(ctx, base, voice_choose_consoles, wantedAt, from, sentAt, mostConsolesAt, hasPassing ? 1u : 0u, passingConsole,
                isPassedOnAt);
            last = wantedAt;
        };
        // First those with a good connection, then all others. The last free one is kept for the console that passes voices on
        if (IfReady(kVoiceSessionKind) == 2)
            Choose(Call(ctx, base, voice_get_reachable_consoles));
        if (Load32(mostConsolesAt) != 1 || !hasPassing || Load8(isPassedOnAt) == 0)
            Choose(kNone);
        wanted = Load32(wantedAt);
    }

    // Who gets it from here, and for whom the other console passes it on
    const uint32_t sent = Load16(sentAt);
    if (hasPassing && (Load8(isPassedOnAt) != 0 || (passingBit & wanted) != 0))
    {
        Store16(split, sent | passingBit);
        Store16(split + 2, notReached | (Load8(isPassedOnAt) != 0 ? wanted : passingBit));
        return last;
    }
    Store16(split, sent);
    Store16(split + 2, hasPassing ? notReached : 0);
    return last;
})

// Looks whether a user holds the button for talking, and to whom they speak: their team, or all nearby.
//   In:  r4 player
//        r5 user
// (name unconfirmed)
H3_REPLACE_INT(82421000, voice_update_talk_button, {
    constexpr uint32_t k500 = 0x82033574, k1000 = 0x820336F0;
    // How long somebody must be dead before they may speak, how long one may speak at most, and how long the channel stays open after they let
    // go of the button (all in seconds)
    constexpr uint32_t kDeadSeconds = 0x827BB404;
    constexpr uint32_t kVoiceBits = 0x82809F3E;
    // 4 bytes for each player: when they were last heard speaking, the sound that runs for them, since when they are dead, and when they were told
    // that they may not speak
    const uint32_t user = ctx.r5.u32, player = ctx.r4.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 176);
    // Their buttons (60 bytes for each user: how long each one is held), or those that a film or a test puts in their place
    uint32_t input = 0;
    if (Load8(kInputIsThere + Signed16(user)) != 0)
        input = Load8(kInputIsReplaced) != 0 ? kInputReplacement : Signed16(user) * 60 + kInputButtons;
    const uint32_t userOffset = user << 8;
    const uint32_t doMenusListen = Call(ctx, base, menus_listen_to_user, kMenus, user);
    if (input == 0)
        return doMenusListen;

    // Which button it is, as they have chosen: 12 bytes for each button in their layout
    const uint32_t layout = userOffset + kButtons, talkButton = Load8(kTalkButtons + userOffset);
    uint32_t hasFixedTime = Load8(kClockIsHeld);
    Store8(layout + talkButton * 12 + 8, 26);
    const uint32_t talkButtonNow = Load8(kTalkButtons + userOffset);

    // The time in milliseconds; whether it is fixed is only looked up again after the clock was read
    uint32_t fixedTime = Load32(kHeldTime);
    const auto Clock = [&] {
        if (hasFixedTime != 0)
            return fixedTime;
        const uint32_t milliseconds = Call(ctx, base, system_milliseconds);
        hasFixedTime = Load8(kClockIsHeld);
        fixedTime = Load32(kHeldTime);
        return milliseconds;
    };
    const auto IsShorter = [&](uint32_t milliseconds, uint32_t secondsAt) {
        return ToReal(milliseconds) < Single(Real(secondsAt) * Real(k1000));
    };
    const uint32_t now = Clock(), offset = player * 4;
    const uint32_t speaksSince = Load32(kVoiceTalkTimes + offset);
    const auto IsHeld = [&](uint32_t button) { return Load8(input + button) != 0; };
    const bool isEitherShoulder = IsHeld(8) || IsHeld(9), isDown = IsHeld(7) || isEitherShoulder;

    // Are they dead in a round that counts?
    uint32_t last = Call(ctx, base, network_player_is_playing, player);
    bool isDead = false;
    if (True(last))
    {
        last = Call(ctx, base, engine_round_counts);
        if (True(last))
        {
            last = Call(ctx, base, network_player_is_alive_or_just_died, player);
            isDead = !True(last);
        }
    }
    // Another button (6) counts as well, except while a map is changed in the forge
    bool mayBeOther = true;
    if (Load32(TlsSlot(ctx, kGame) + 16) == 2)
    {
        last = Call(ctx, base, forge_is_running);
        mayBeOther = !True(last);
    }
    const bool isPressed = isDown || (mayBeOther && IsHeld(6));

    // Note since when they are dead
    if (isDead)
    {
        if (Load32(kVoiceDeathTimes + offset) == 0)
            Store32(kVoiceDeathTimes + offset, now);
    }
    else
        Store32(kVoiceDeathTimes + offset, 0);
    // They may speak if they are alive, or dead for long enough
    const uint32_t deadSince = Load32(kVoiceDeathTimes + offset);
    bool maySpeak = true;
    if (deadSince != 0)
    {
        last = Clock();
        maySpeak = !IsShorter(last - deadSince, kDeadSeconds);
    }
    // .. and if the bit 8 of their voice isn't set
    if (Load8(kVoicesAreReady) != 0 && (uint32_t(Load8(kVoicePlayers + player * 36)) & 1) != 0
        && (uint32_t(Load16(kVoiceBits + player * 36)) & 8) != 0)
        maySpeak = false;

    // Ends the sound that runs for them while they speak (28 bytes for each: {.., +4 bits: 2 end it, ..})
    const auto EndSound = [&] {
        const uint32_t sound = Load32(kVoiceStopTimes + offset);
        if (sound == kNone)
            return;
        const uint32_t entry = TlsElement(ctx, tls::kLoopingSounds, sound, 28);
        Store16(entry + 4, uint32_t(Load16(entry + 4)) | 2);
        Store32(kVoiceStopTimes + offset, kNone);
    };

    if (speaksSince != 0)
    {
        // They speak. For too long, or they may not any more?
        const uint32_t since = Load32(kVoiceTalkTimes + offset);
        last = Clock();
        const bool isTooLong = !IsShorter(last - since, kTalkLongestSeconds);
        bool isOver = false;
        if (isTooLong || !maySpeak)
        {
            // After too long a time they must first let go of the button
            Store32(kVoiceHeardTimes + offset, 0);
            if (!maySpeak || !isPressed)
                Store32(kVoiceTalkTimes + offset, 0);
            isOver = true;
        }
        else if (isPressed)
            Store32(kVoiceHeardTimes + offset, now);
        // They have let go of the button, but still say something
        else if (const uint32_t isHeard = Call(ctx, base, voice_player_speaks, player); True(isHeard))
        {
            Store32(kVoiceHeardTimes + offset, now);
            last = isHeard;
        }
        // Nothing is heard any more: a little later it is over
        else
        {
            const uint32_t lastHeard = Load32(kVoiceHeardTimes + offset);
            last = Now(ctx, base);
            if (!IsShorter(last - lastHeard, kTalkOpenSeconds))
            {
                Store32(kVoiceTalkTimes + offset, 0);
                Store32(kVoiceHeardTimes + offset, 0);
                isOver = true;
            }
        }
        if (isOver)
            EndSound();
        return last;
    }

    // They don't speak. While a menu takes their buttons, they can't begin
    if (True(doMenusListen))
        return last;
    bool hasBegun = false;
    if (talkButton == 2)
    {
        // For the dead only the shoulder buttons count
        hasBegun = isEitherShoulder || (!isDead && isPressed);
    }
    else
    {
        last = Call(ctx, base, latched_value_get_byte, layout + talkButtonNow * 12);
        hasBegun = uint8_t(last) != 0;
    }
    if (!hasBegun)
        return last;

    if (maySpeak)
    {
        Store32(kVoiceTalkTimes + offset, now);
        Store32(kVoiceHeardTimes + offset, now);
        EndSound();
        // In the forge a sound tells that the channel is open
        const auto Game = [&] { return TlsSlot(ctx, kGame); };
        const bool isInMatch = Game() != 0 && Load8(Game() + 63520) != 0 && Load8(Game()) == 0 && Load8(Game() + 1) != 0;
        uint32_t sound = kNone;
        if (isInMatch && Load32(Game() + 16) == 2)
        {
            const uint32_t settings = Load32(TagData(Load32(Load32(kGameGlobalsTag) + 416)) + 16);
            const uint32_t soundTag = int32_t(Load32(settings + 124)) > 0 ? Load32(Load32(settings + 128) + 12) : kNone;
            if (soundTag != kNone)
                sound = Call(ctx, base, player_play_sound, player, soundTag, 1u);
        }
        Store32(kVoiceStopTimes + offset, sound);
        return sound;
    }
    // They may not: a short sound tells them so, but not again within half a second
    const uint32_t refusedAt = Load32(kVoiceRefusals + offset);
    if (refusedAt == 0)
    {
        const uint32_t sound = Call(ctx, base, voice_play_notice_sound, kVoiceNotes, player, 1u);
        Store32(kVoiceRefusals + offset, now);
        return sound;
    }
    last = Clock();
    if (!(ToReal(last - refusedAt) < Real(k500)))
        Store32(kVoiceRefusals + offset, 0);
    return last;
})

// Gives the lowest and the highest skill that others may have to come together with a group.
//   In:  r3 group: {.., +144 the highest, +148 the lowest skill in it, ..}
//        r4 levels: how many levels others may be away from it
//        r5 lowestAt: the lowest skill goes here
//        r6 highestAt: the highest one goes here
//   Out: r3 = a leftover
// (name unconfirmed)
H3_REPLACE_INT(824230E8, skill_range_get_with_room, {
    const uint32_t highestAt = ctx.r6.u32, lowestAt = ctx.r5.u32, levels = ctx.r4.u32, group = ctx.r3.u32;
    GuestFrame frame(ctx, base, 48);
    // From 1 to 50
    const auto Allowed = [](uint32_t skill) {
        return int32_t(skill) <= 1 ? Load32(kLowestSkill) : int32_t(skill) < 50 ? skill : Load32(kHighestSkill);
    };
    // How far others may be from the group at all: the playlist's file has a number of levels for each skill. Below the best
    // one, and above the weakest one, there may be no more levels than that
    const uint32_t bestOfGroup = Load32(group + 144);
    const uint32_t lowestLimit = Allowed(bestOfGroup - Call(ctx, base, playlist_get_skill_distance, bestOfGroup));
    const uint32_t weakestOfGroup = Load32(group + 148), room = Call(ctx, base, playlist_get_skill_distance, weakestOfGroup);
    const uint32_t highestLimit = Allowed(room + weakestOfGroup);
    const auto InLimits = [&](uint32_t skill) {
        const uint32_t notTooLow = int32_t(skill) <= int32_t(lowestLimit) ? lowestLimit : skill;
        return int32_t(notTooLow) >= int32_t(highestLimit) ? highestLimit : notTooLow;
    };
    // So many levels above the best one, and so many below the weakest one, but inside of these limits
    Store32(highestAt, InLimits(bestOfGroup + levels));
    Store32(lowestAt, InLimits(Load32(group + 148) - levels));
    return room;
})

// Does it make sense what a group looks for? The kind must be 0 to 3. Kind 1 asks for skills, from 1 to 50.
//   In:  r3 wish: {kind, +4 the lowest skill, +8 the highest one}
//   Out: r3 = 1 if so
H3_REPLACE_INT(82423B00, search_kind_is_valid, {
    constexpr int32_t kKinds = 4, kWithSkill = 1, kHighestLevel = 50;
    const uint32_t wish = ctx.r3.u32;
    const int32_t kind = int32_t(Load32(wish)), lowest = int32_t(Load32(wish + 4)), highest = int32_t(Load32(wish + 8));
    if (kind != kWithSkill)
        return kind >= 0 && kind < kKinds ? 1 : 0;
    // Both must be levels that exist, and the lowest one can't be above the highest one
    const auto IsLevel = [](int32_t skill) { return skill >= 1 && skill <= kHighestLevel; };
    return IsLevel(lowest) && IsLevel(highest) && lowest <= highest ? 1 : 0;
})

// Begins to join the session of another console: makes the list of the members with that one and this one, and asks.
//   In:  r3 session
//        r4 connection
//        r5 hostAddress: 36 bytes
//        r6 hostSystemAddress: 20 bytes
//        r7 isWithoutGroup
//        r9 groupFacts: 2168 bytes
H3_REPLACE_INT(82424200, session_begin_joining, {
    const uint32_t groupFacts = ctx.r9.u32, isWithoutGroup = ctx.r7.u32, hostSystemAddress = ctx.r6.u32, hostAddress = ctx.r5.u32,
        connection = ctx.r4.u32, session = ctx.r3.u32;
    const uint64_t nonce = ctx.r8.u64;
    GuestFrame frame(ctx, base, 2336);
    // What must be known while it joins: {the connection, +4 the host's address, +40 its system address, +60 whether it comes without its group,
    // +64 the number of this attempt, +72 who is in the group, +2240 since when, ..}
    const uint32_t joining = frame.Address(0);
    Call(ctx, base, memory_fill, joining, 0u, 2264u);
    Store32(joining, connection);
    Call(ctx, base, memory_copy, joining + 4, hostAddress, 36u);
    CopyWords(joining + 40, hostSystemAddress, 5);
    Store32(joining + 2240, Now(ctx, base));
    Store8(joining + 60, isWithoutGroup);
    Store64(joining + 64, nonce);
    Store32(joining + 2244, kNone);
    Store32(joining + 2248, 0);
    Call(ctx, base, memory_copy, joining + 72, groupFacts, 2168u);
    ForgetRequests(session);
    // The host is this console itself: that can't be. Give the connection free (one bit for each session that uses it), and close the session
    if (True(Call(ctx, base, network_addresses_are_same_console, hostAddress, kTransportAddress)))
    {
        if (connection != kNone)
        {
            const uint32_t connectionData = Load32(session + 8) + connection * 4328;
            Store8(connectionData + 2737, uint32_t(Load8(connectionData + 2737)) & ~ShiftBit(Load32(session + 16)));
        }
        Store32(session + 426740, 1);
        return Call(ctx, base, session_close, session);
    }
    // So far only two members are known: the host has the place 0, this console the place 1
    const uint32_t members = session + 32;
    Call(ctx, base, session_members_clear, members);
    Call(ctx, base, session_add_console, members, 0u, 8u, 0u, hostAddress, 0u, 0u);
    Store32(session + 48, 0);
    const uint32_t stateOfOwn = Call(ctx, base, console_get_own_number);
    Call(ctx, base, session_add_console, members, 1u, 8u, stateOfOwn, kTransportAddress, 0u, 0u);
    Store32(session + 19092, 1);
    Store32(session + 40, kNone);
    // From now on it is joining (state 2)
    return Call(ctx, base, session_set_state, session, 2u, 2264u, joining);
})

// Gives up joining a session: forgets the members, and tells the host that this console doesn't come after all ("join-abort").
//   In:  r3 session
H3_REPLACE_INT(824243E0, session_begin_to_give_up_joining, {
    constexpr uint32_t kStateData = 0x67A00;  // where a session keeps what belongs to its present state (2264 bytes)
    const uint32_t session = ctx.r3.u32, stateData = session + kStateData;
    GuestFrame frame(ctx, base, 144);
    // What must be known while it leaves: {the host's address, +36 its system address, +56 this console's address, +96 the number of the
    // attempt with which it had joined, +104 which state it was in, +108 since when, ..}
    const uint32_t leaving = frame.Address(0);
    for (uint32_t at = 0; at < 120; at += 8)
        Store64(leaving + at, 0);
    Call(ctx, base, memory_copy, leaving, stateData + 4, 36u);
    CopyWords(leaving + 36, stateData + 40, 5);
    Call(ctx, base, memory_copy, leaving + 56, kTransportAddress, 36u);
    Store64(leaving + 96, Load64(stateData + (Load8(session + 424508) != 0 ? 64 : 72)));
    const uint32_t hasFixedTime = Load8(kClockIsHeld);
    Store32(leaving + 104, Load32(session + 426688));
    Store32(leaving + 108, hasFixedTime != 0 ? Load32(kHeldTime) : Call(ctx, base, system_milliseconds));
    ForgetRequests(session);
    // Nobody is known any more. From now on it is leaving (state 3)
    Call(ctx, base, session_members_clear, session + 32);
    Call(ctx, base, memory_fill, stateData, 0u, 2264u);
    Call(ctx, base, memory_copy, stateData, leaving, 120u);
    Store32(session + 424440, 3);
    return Call(ctx, base, session_send_join_abort, session);
})

// Waits until the console's own session is ready, and then begins to join the one of the host.
//   In:  r3 session
H3_REPLACE_INT(82425060, session_update_creating, {
    const uint32_t session = ctx.r3.u32;
    GuestFrame frame(ctx, base, 144);
    // Something went wrong
    const auto Close = [&] { return Call(ctx, base, session_close, session); };
    // How far is the session that the console's system makes? 1: it works on it, 2: it is ready, 4: it has failed
    const uint32_t flagsAt = frame.Address(0), systemSession = Load32(session + 426736);
    Call(ctx, base, system_session_get_flags, flagsAt, systemSession);
    const uint32_t flags = Load16(flagsAt);
    if ((flags & 4) != 0)
        return Close();
    if ((flags & 2) == 0)
        return (flags & 1) == 0 ? Close() : flagsAt;
    // It is ready: get the address of the host, open a connection to it, and begin to join
    const uint32_t systemAddress = frame.Address(16), description = frame.Address(48), hostAddress = frame.Address(56);
    if (!True(Call(ctx, base, system_session_get_description, systemSession, 0u, description, 0u))
        || !True(Call(ctx, base, address_from_secure_address, description, hostAddress, 1001u, systemAddress)))
        return Close();
    const uint32_t connection = Call(ctx, base, connection_get_or_open, Load32(session + 8), Load32(session + 16), hostAddress);
    if (connection == kNone)
        return Close();
    return Call(ctx, base, session_begin_joining, session, connection, hostAddress, systemAddress, uint32_t(Load8(session + 424452)),
        h3::native::Whole{Load64(session + 424456)}, session + 0x67A10);
})

// Chooses the console that is the best host for a session: whether all can reach it, and how many consoles and players its connection can take.
//   In:  r3 quality: the answer goes here, 4 bytes (see the end)
//        r4 session: {.., +48 the host now, .., +64 how many consoles, +68 which ones (one bit for each), ..}
//        r5 purpose: 0, 1 or 2: which qualities count how much
//        r6 isForMatch: only consoles that are ready for a match, and the host only changes if it is worth while
//        r7 isWithoutHost: the host now isn't one of those that must be reached
//        r9 consoleCount: or -1 for all
//        r10 consolesLeftOut: one bit for each that can't be the host
//        on the stack: (84) consolesUnreached: one bit for each that the host now can't reach any more
// (name unconfirmed)
H3_REPLACE_INT(824260C8, session_choose_quality, {
    // How much each good quality of a host counts: 52 bytes for each purpose. The numbers are chosen so that the points of each quality have
    // bits of their own in the sum: the more important one always wins, and the points can be taken out of the sum again
    constexpr uint32_t kWeightsSize = 52;
    constexpr uint32_t kReached = 0, kIsHost = 4, kConsolesPossible = 8, kPlayersPossible = 12, kConsolesPossibleInAll = 16, kDelay = 20,
        kIsInMatch = 24, kKindOfNetwork = 28, kIsMarked = 32, kNetworkType = 36, kSecondRating = 40, kFirstRating = 44, kShareOfSpeed = 48;
    // Points for the delay (in steps of 50) and for the type of network
    // By how much another host must be better, for the purpose 1 and for all others
    constexpr uint32_t kSpeedForConsoles = 0x8280897C;                     // 16 numbers: which speed is needed for 1 to 16 consoles
    constexpr uint32_t kSpeedForEach = 0x828097C0;
    const uint32_t consolesUnreached = Load32(ctx.r1.u32 + 84);
    const uint32_t consolesLeftOut = ctx.r10.u32, countGiven = ctx.r9.u32, isWithoutHost = ctx.r7.u32, isForMatch = ctx.r6.u32,
        purpose = ctx.r5.u32, session = ctx.r4.u32, quality = ctx.r3.u32;
    GuestFrame frame(ctx, base, 464);
    const uint32_t members = session + 32;
    const auto Host = [&] { return Load32(session + 48); };
    const auto Console = [&](uint32_t number) { return members + number * 280; };

    // Which consoles must be reached (one bit for each), and how many are they?
    uint32_t wanted = Load32(session + 68), consoleCount = countGiven != kNone ? countGiven : Load32(session + 64);
    Store32(quality, 0);
    if (True(isWithoutHost) && (ShiftBit(Host()) & wanted) != 0)
    {
        wanted = wanted & ~ShiftBit(Host());
        consoleCount = consoleCount - 1;
    }

    // What is found out about each of the 16 consoles
    const uint32_t areCandidates = frame.Address(48), firstRatings = frame.Address(80), secondRatings = frame.Address(64);  // one byte each
    const uint32_t reachedCounts = frame.Address(96);                                                                       // one byte each
    const uint32_t worths = frame.Address(112), firstValues = frame.Address(176), secondValues = frame.Address(240);        // 4 bytes each
    for (uint32_t at = 48; at < 304; at += 4)
        Store32(frame.Address(at), 0);

    // Which ones can be the host at all?
    const uint32_t restPercent = Load32(kQualityRestPercent);
    for (uint32_t number = Call(ctx, base, bit_vector16_first_set, members); number != kNone; number = Call(ctx, base,
        bit_vector16_next_set, members, number))
    {
        if ((ShiftBit(number) & consolesLeftOut) != 0)
            continue;
        // Its connection stands (7), or it needs none
        const uint32_t connection = Load32(members + 19072 + number * 12), console = Console(number);
        if (connection != kNone && Load32(Load32(session + 8) + connection * 4328 + 2728) != 7)
            continue;
        const uint32_t state = Load32(console + 76);
        if (state != 8 && state != 1)
            continue;
        if (True(isForMatch) && Load8(console + 228) == 0 && number != Host())
            continue;
        // What its players say, all together (up to 4). 8: not as the host in any case; for the purpose 1 also not with 4, 32 and 64
        uint32_t flags = 0;
        for (uint32_t at = 300; at < 316; at += 4)
        {
            const uint32_t player = Load32(console + at);
            if (player != kNone)
                flags = Load32(members + player * 312 + 4660) | flags;
        }
        if ((flags & 8) != 0 || (purpose == 1 && (flags & (4 | 32 | 64)) != 0))
            continue;
        // Two numbers from 0 (good) to 100 (bad)
        const uint32_t firstAt = firstValues + number * 4, secondAt = secondValues + number * 4;
        const uint32_t second = Load32(console + 240);
        Store32(firstAt, Load32(console + 236));
        Store32(secondAt, second);
        if (True(Call(ctx, base, session_console_is_awaited, members, number)) || (flags & 64) != 0)
        {
            Store32(firstAt, 100);
            Store32(secondAt, 100);
        }
        else if ((flags & 16) != 0)
        {
            // Only a part of what is missing to 100 stays
            const uint32_t worse = 100 - (100 - second) * restPercent / 100;
            Store32(secondAt, worse > 100 ? 100 : worse);
        }
        Store8(areCandidates + number, 1);
    }

    // Rate both numbers from 7 (the best) down to 1, or 0. Those that are nearly as good as the best one get the same: all within one step
    // from it. Then the best one of the rest begins the next step
    const auto Rate = [&](uint32_t values, uint32_t ratings, uint32_t step) {
        const auto Value = [&](uint32_t number) { return Load32(values + number * 4); };
        const auto LowestFrom = [&](uint32_t least) {
            uint32_t lowest = 100;
            for (uint32_t number = 0; number < 16; ++number)
            {
                if (Load8(areCandidates + number) != 0 && Value(number) >= least && Value(number) < lowest)
                    lowest = Value(number);
            }
            return lowest;
        };
        uint32_t begin = LowestFrom(0);
        for (uint32_t points = 7; points > 0 && begin != 100; --points)
        {
            const uint32_t end = int32_t(begin + step) >= 99 ? 99 : begin + step;
            for (uint32_t number = 0; number < 16; ++number)
            {
                if (Load8(areCandidates + number) != 0 && Value(number) >= begin && Value(number) < end)
                    Store8(ratings + number, points);
            }
            begin = LowestFrom(begin > end ? begin : end);
        }
    };
    const uint32_t secondStep = Load32(kQualityStepSecond), firstStep = Load32(kQualityStepFirst);
    Rate(firstValues, firstRatings, firstStep);
    Rate(secondValues, secondRatings, secondStep);

    // Then one after the other: how good would it be as the host?
    const uint32_t weights = kQualityWeights + purpose * kWeightsSize;
    const auto AtLeast1 = [](uint32_t number) { return int32_t(number) <= 1 ? 1 : number; };
    const auto Smaller = [](uint32_t one, uint32_t other) { return int32_t(one) >= int32_t(other) ? other : one; };
    uint32_t bestWorth = 0, best = kNone, secondWorth = 0, secondBest = kNone, equalCount = 0, reachAll = 0;
    bool isAllGood = true;
    for (uint32_t number = 0; number < 16; ++number)
    {
        if (Load8(areCandidates + number) == 0)
            continue;
        const uint32_t console = Console(number), host = Host();
        // Which of the wanted consoles it has reached
        uint32_t reached = uint32_t(Load16(console + 248)) & wanted;
        if (host == number)
            reached = reached & ~consolesUnreached;
        const uint32_t sentTo = Load16(console + 250), delay = Load32(console + 256);
        // For how many consoles is its connection fast enough? In a network at home speed doesn't matter
        const uint32_t speed = Load32(session + 24) != 2 ? 0xA00000 : Load32(console + 224);
        uint32_t possible = 16;
        while (possible > 0 && int32_t(speed) < int32_t(Load32(kSpeedForConsoles + (possible - 1) * 4)))
            --possible;
        possible = AtLeast1(possible);
        // And for how many players?
        const uint32_t playersPossible = AtLeast1(Call(ctx, base, network_get_players_for_speed, speed));
        uint32_t worth = number == host ? Load32(weights + kIsHost) : 0;
        const uint32_t reachedCount = std::popcount(reached);
        Store8(reachedCounts + number, reachedCount);
        if (reached == wanted)
            reachAll = ShiftBit(number) | reachAll;
        worth += Load32(weights + kReached) * (reachedCount == 0 ? 0 : reachedCount - 1);
        worth += Load32(weights + kConsolesPossible) * (AtLeast1(Smaller(possible, consoleCount)) - 1);
        worth += Load32(weights + kPlayersPossible) * (playersPossible - 1);
        worth += Load32(weights + kConsolesPossibleInAll) * (possible - 1);
        worth += Load32(weights + kShareOfSpeed) * (AtLeast1(Smaller(Divide(speed, Load32(kSpeedForEach)), consoleCount)) - 1);
        const uint32_t delayStep = uint32_t(int32_t(delay + 49) / 50);
        worth += Load32(weights + kDelay) * Load8(kQualityDelayPoints + (delayStep >= 19 ? 19 : delayStep));
        if (True(Call(ctx, base, session_machine_is_in_match, session, number)))
            worth += Load32(weights + kIsInMatch);
        if (Load32(console + 232) == 1)
            worth += Load32(weights + kKindOfNetwork);
        if (Load8(console + 216) != 0)
            worth += Load32(weights + kIsMarked);
        const uint32_t typePoints = Load8(kQualityNetworkPoints + Load32(console + 296));
        worth += Load32(weights + kNetworkType) * (typePoints == 0 ? 0 : typePoints - 1);
        worth += Load32(weights + kSecondRating) * Load8(secondRatings + number);
        worth += Load32(weights + kFirstRating) * Load8(firstRatings + number);
        Store32(worths + number * 4, worth);
        if ((sentTo & wanted) != wanted || speed == 0)
            isAllGood = false;
        // The best one so far, one that is just as good, or the second best one. (There the original notes the worth of the best one instead of its
        // own, so that a third one can't come between them any more)
        if (worth > bestWorth)
        {
            bestWorth = worth;
            best = number;
            equalCount = 1;
        }
        else if (worth == bestWorth)
        {
            secondWorth = bestWorth;
            secondBest = number;
            ++equalCount;
        }
        else if (worth > secondWorth)
        {
            secondWorth = bestWorth;
            secondBest = number;
        }
    }

    // Several that are the best: for the purpose 1 it is one of them by chance, else the first one
    uint32_t chosen = kNone, substitute = kNone;
    if (bestWorth != 0)
    {
        chosen = best;
        if (purpose == 1)
        {
            Store32(NetworkRandomSeed(), Load32(NetworkRandomSeed()) * 0x19660D + 0x3C6EF35F);
            int32_t steps = int32_t(Signed16((Signed16(equalCount) * uint32_t(Load16(NetworkRandomSeed()))) >> 16));
            for (; steps > 0; --steps)
            {
                do
                    ++chosen;
                while (Load32(worths + chosen * 4) != bestWorth);
            }
        }
        substitute = chosen == secondBest ? best : secondBest;
    }

    // Is it worth while to leave the host that there is now? Compare only some of the points. (A quality with 4 bits has the bits
    // weight * 15 in the sum, one with 3 bits weight * 7)
    const uint32_t host = Host();
    if (chosen != host && chosen != kNone)
    {
        const auto Points = [&](uint32_t number, uint32_t bits) { return Load32(worths + number * 4) & bits; };
        if (True(isForMatch) && purpose != 0)
        {
            const uint32_t consolesWeight = Load32(weights + kConsolesPossible), ratingWeight = Load32(weights + kSecondRating);
            const int32_t leastConsoles = int32_t(Load32(purpose == 1 ? kQualityLeastConsoles : kQualityLeastConsolesOther));
            const int32_t leastRating = int32_t(Load32(purpose == 1 ? kQualityLeastRating : kQualityLeastRatingOther));
            const auto Gain = [&](uint32_t weight, uint32_t most) {
                return int32_t(Points(chosen, weight * most) / weight - Points(host, weight * most) / weight);
            };
            const int32_t moreConsoles = Gain(consolesWeight, 15), betterRating = Gain(ratingWeight, 7);
            if ((moreConsoles == 0 && betterRating == 0) || moreConsoles < leastConsoles || betterRating < leastRating)
                chosen = host;
        }
        else if (True(isForMatch) || consolesUnreached != 0)
        {
            const uint32_t bits = True(isForMatch) ? Load32(kQualityWeights + kFirstRating) * 7 : Load32(kQualityWeights + kReached) * 15;
            if (Points(chosen, bits) <= Points(host, bits))
                chosen = host;
        }
    }
    const bool reachesAll = chosen != kNone && consoleCount == Load8(reachedCounts + chosen);

    // The answer in 32 bits: the best one (5 bits), the next one after it (5 bits), whether all have reached all, whether the best one reaches
    // all, 4 bits that stay 0, and who reaches all (16 bits)
    Store32(quality, chosen << 27 | (substitute & 31) << 22 | (isAllGood ? 1u << 21 : 0) | (reachesAll ? 1u << 20 : 0) | (Load32(quality) & 0xFFFFF));
    Store16(quality + 2, reachAll);
    return quality;
})

// Gives the things that a part of the changed map is about new numbers, when another console becomes the host.
//   In:  r4 entry
// (name unconfirmed)
H3_REPLACE_INT(8242D740, forge_map_shared_change_things, {
    const uint32_t entry = ctx.r4.u32, state = Load32(entry + 36);
    // Eight places, 88 bytes for each, with two things each (+72 and +80)
    for (uint32_t place = state; place != state + 8 * 88; place += 88)
    {
        for (const uint32_t thingAt : { place + 72, place + 80 })
        {
            // The number of a thing has its version (0 to 15) in the upper 4 bits: with the next one nobody takes it for the old thing
            const uint32_t thing = Load32(thingAt);
            if (thing != kNone)
                Store32(thingAt, ((thing >> 28) + 1) % 16 << 28 | (thing & 0x3FF));
        }
    }
    return ctx.r3.u32;
})

// Packs what has changed on eight places of the changed map (forge): where each one is, its settings, and which object is there.
//   In:  r5 changesWanted: one bit for each part that shall be told
//        r6 changesWrittenAt: the parts that were written are added here, one bit for each
//        r8 state: 88 bytes for each place
//        r9 console: the one that is told, or 0
//        r10 stream: the packet, written bit by bit
//        on the stack: (84) how many bits others still need, (95) whether it goes over the network
//   Out: r3 = 1 if it worked
// (name unconfirmed)
H3_REPLACE_INT(8242DA98, forge_map_shared_write_changes, {
    // The names that the game itself has for the parts
    constexpr uint32_t k0_0001 = 0x8202490C, k60 = 0x82035AD0, kTextObjectDefinitionIndex = 0x82044814,
        kTextMapVariantObjectPositionExists = 0x820485D8, kTextMapVariantObjectPropertiesExist = 0x82048614,
        kTextMapVariantObjectIndicesExist = 0x82048638, kTextMapVariantObjectBudgetExists = 0x8204865C;
    const uint32_t bitsKeptFree = Load32(ctx.r1.u32 + 84);
    const uint32_t stream = ctx.r10.u32, console = ctx.r9.u32, state = ctx.r8.u32, changesWrittenAt = ctx.r6.u32, changesWanted = ctx.r5.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    const uint32_t home = ctx.r1.u32;  // the caller's part of the stack, where a function can keep its arguments
    GuestFrame frame(ctx, base, 208);
    // Four parts for each of the eight places. Each one begins with a bit that says whether it follows
    // {.., +20 the parts that were written, +24 those that must be told later, .., +36 the present part}
    const uint32_t changes = frame.Address(0);
    Store32(changes, 0);
    if (!True(Call(ctx, base, change_writer_begin, changes, stream, bitsKeptFree, 0u, 32u, changesWanted)))
        return 0;
    const bool isNetwork = Load8(home + 95) != 0;
    const double sixty = Real(k60), zero = Real(kZero);
    const auto Begin = [&](uint32_t part, uint32_t name) { return True(Call(ctx, base, change_writer_begin_value, changes, part, name)); };
    const auto End = [&] { Call(ctx, base, change_writer_end_value, changes); };
    const auto Number = [&](uint32_t value, uint32_t bits) { Write(ctx, base, stream, value, bits); };
    const auto Length = [&](uint32_t at) { WriteFraction(ctx, base, stream, Real(at), zero, sixty, 16, 0); };
    const auto IsKnown = [&](uint32_t thing) { return True(Call(ctx, base, console_knows_shared_thing, Load32(console), thing)); };
    const auto TellLater = [&] { Store32(changes + 24, ShiftBit(Load32(changes + 36)) | Load32(changes + 24)); };

    for (uint32_t number = 0; number < 8; ++number)
    {
        const uint32_t place = state + number * 88, thingAt = place + 72, secondAt = place + 80;
        // Over the network a place is only told when the other console knows the thing that is there
        const auto CanTell = [&] {
            return !isNetwork || Load32(thingAt) == kNone || console == 0 || IsKnown(Load32(thingAt));
        };
        // Where it is, and which way it looks: two directions, if both have a length
        if (Begin(number * 4, kTextMapVariantObjectPositionExists))
        {
            if (CanTell())
            {
                Call(ctx, base, bitstream_write_point, stream, place + 32, 16u, 0u, 0u);
                const uint32_t forward = place + 44, up = place + 56;
                const double shortest = Real(k0_0001);
                const bool hasDirections = !(SquaredLength(Real(forward + 4), Real(forward), Real(forward + 8)) < shortest)
                    && !(SquaredLength(Real(up + 8), Real(up), Real(up + 4)) < shortest);
                WriteYesNo(ctx, base, stream, hasDirections ? 1 : 0);
                if (hasDirections)
                    Call(ctx, base, bits_write_axes, stream, 0u, forward, up);
            }
            else
            {
                TellLater();
            }
        }
        End();
        // The settings, and the shape and size of its field, such as a hill
        if (Begin(number * 4 + 2, kTextMapVariantObjectPropertiesExist))
        {
            if (CanTell())
            {
                Number(Load16(place), 16);
                Number(Load8(place + 2), 8);
                Number(Load8(place + 5), 8);
                Number(Load8(place + 4), 8);
                Number(Signed8(Load8(place + 7)), 8);
                Number(Load8(place + 3), 8);
                Number(SignedShort(place + 68), 16);
                // 1: a ball (its radius), 2: a cylinder (radius, top, bottom), 3: a box (width, length, top, bottom)
                const uint32_t shape = Signed8(Load8(place + 7));
                if (shape >= 1 && shape <= 3)
                    Length(place + 8);
                if (shape == 3)
                    Length(place + 12);
                if (shape == 2 || shape == 3)
                {
                    Length(place + 16);
                    Length(place + 20);
                }
            }
            else
            {
                TellLater();
            }
        }
        End();
        // The two things that belong to the place
        if (Begin(number * 4 + 1, kTextMapVariantObjectIndicesExist))
        {
            if (isNetwork)
            {
                const uint32_t thing = Load32(thingAt), second = Load32(secondAt);
                bool areKnown = thing == kNone;
                if (thing != kNone && console != 0)
                    areKnown = IsKnown(thing);
                if (areKnown && second != kNone)
                    areKnown = IsKnown(second);
                if (areKnown)
                {
                    const auto Thing = [&](uint32_t value) { WriteThing(ctx, base, stream, value); };
                    WriteOrNone(ctx, base, stream, [&] { return thing; }, Thing);
                    WriteOrNone(ctx, base, stream, [&] { return second; }, Thing);
                    Number(SignedShort(place + 68), 16);
                }
                else
                {
                    TellLater();
                }
            }
            else
            {
                // Not for the network: the numbers of the objects themselves
                const auto Object = [&](uint32_t value) { WriteHandle(ctx, base, stream, value); };
                WriteOrNone(ctx, base, stream, [&] { return Load32(thingAt + 4); }, Object);
                WriteOrNone(ctx, base, stream, [&] { return Load32(secondAt + 4); }, Object);
                Number(SignedShort(place + 68), 16);
            }
        }
        End();
        // What kind of thing it is, and three numbers that say how many of it there may be
        if (Begin(number * 4 + 3, kTextMapVariantObjectBudgetExists))
        {
            if (CanTell())
            {
                Call(ctx, base, tag_write_to_message, kTextObjectDefinitionIndex, stream, Load32(place + 24));
                Number(Load8(place + 28), 8);
                Number(Load8(place + 29), 8);
                Number(Load8(place + 30), 8);
            }
            else
            {
                TellLater();
            }
        }
        End();
    }
    Store32(changesWrittenAt, Load32(changes + 20) | Load32(changesWrittenAt));
    return 1;
})

// Another console becomes the host, so all shared things get new numbers. This corrects the numbers that stand in the state of a unit.
//   In:  r4 entry: the unit's entry in the list of shared things: {.., +36 its state, ..}
//   Out: r3 = a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(8242FE78, unit_shared_change_things, {
    constexpr uint32_t kCarrier = 104, kVehicle = 172;  // in the state
    const uint32_t state = Load32(ctx.r4.u32 + 36);
    // What carries it, and the vehicle that it was in last
    RenewThing(state + kCarrier);
    RenewThing(state + kVehicle);
    return ctx.r3.u32;
})

// Packs what has changed on a character: who controls it, its vehicle, where it aims, its weapons, its grenades and its equipment.
//   In:  r3 functions
//        r4 isNew
//        r5 changesWanted: one bit for each part that shall be told
//        r6 changesWrittenAt: the parts that were written are added here, one bit for each
//        r7 stateSize
//        r8 state
//        r9 console: the one that is told, or 0
//        r10 stream: the packet, written bit by bit
//        on the stack: (84) how many bits others still need, (95) whether it goes over the network
//   Out: r3 = 1 if it worked
// (name unconfirmed)
H3_REPLACE_INT(82430040, unit_shared_write_changes, {
    // The names that the game itself has for the parts of a character's state
    constexpr uint32_t kTextControlExists = 0x820473B4, kTextParentVehicleExists = 0x82048800, kTextDesiredAimingVectorExists = 0x82048818,
        kTextDesiredWeaponSetExists = 0x82048838, kTextWeaponTypeExists = 0x82048854, kTextWeaponDefinitionIndex = 0x82048868,
        kTextWeaponStateExists = 0x82048880, kTextGrenadeCountsExists = 0x82048894, kTextActiveCamoExists = 0x820488AC,
        kTextEquipmentExists = 0x820488C0, kTextEquipmentDefinitionIndex = 0x820488D4, kTextHudInfoExists = 0x820488F0,
        kTextMapEditorFlagsExist = 0x82048900, kTextControlContextExists = 0x82048918;
    const uint32_t bitsKeptFree = Load32(ctx.r1.u32 + 84);
    const uint32_t stream = ctx.r10.u32, console = ctx.r9.u32, state = ctx.r8.u32, stateSize = ctx.r7.u32, changesWrittenAt = ctx.r6.u32,
        changesWanted = ctx.r5.u32, isNew = ctx.r4.u32, functions = ctx.r3.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    const uint32_t home = ctx.r1.u32;  // the caller's part of the stack, where a function can keep its arguments
    GuestFrame frame(ctx, base, 160);

    // The parts 0 to 13: what all objects have. (18 bits more are kept free, for the parts that follow)
    const uint32_t isNetwork = Load8(home + 95);
    const uint32_t stateSizeUsed = CallMethod(ctx, base, functions, 144, isNew, changesWanted, changesWrittenAt,
        stateSize, state, console, stream);
    Store8(frame.Address(7), isNetwork);  // the last argument goes along on the stack
    if (!True(Call(ctx, base, shared_object_write_changes, isNew, changesWanted & 0x3FFF, changesWrittenAt, console, state, stream,
        bitsKeptFree + 18, stateSizeUsed))) return 0;

    // The parts 14 to 31. Each one begins with a bit that says whether it follows; it is left out if nothing has changed or no room is left.
    // {.., +20 the parts that were written, +24 those that must be told later, .., +36 the present part}
    const uint32_t changes = frame.Address(16);
    Store32(changes, 0);
    if (!True(Call(ctx, base, change_writer_begin, changes, stream, bitsKeptFree, 14u, 18u, changesWanted & 0xFFFFC000)))
        return 0;
    const auto Begin = [&](uint32_t part, uint32_t name) { return True(Call(ctx, base, change_writer_begin_value, changes, part, name)); };
    const auto End = [&] { Call(ctx, base, change_writer_end_value, changes); };
    const auto Number = [&](uint32_t value, uint32_t bits) { Write(ctx, base, stream, value, bits); };
    const auto YesNo = [&](uint32_t offset) { WriteYesNo(ctx, base, stream, Load8(state + offset)); };
    const auto Fraction = [&](uint32_t offset, uint32_t bits) {
        WriteFraction(ctx, base, stream, Real(state + offset), Real(kZero), Real(kOne), bits, 1);
    };
    const auto NumberOrNone = [&](uint32_t offset, uint32_t bits) {
        WriteOrNone(ctx, base, stream, [&] { return SignedShort(state + offset); }, [&](uint32_t value) { Number(value, bits); });
    };
    // Which weapons it holds: a counter that goes up with each change, and the places of the two weapons, or -1
    const auto WeaponSet = [&] {
        Number(SignedShort(state + 192) + 1, 5);
        Number(Signed8(Load8(state + 194)) + 1, 3);
        Number(Signed8(Load8(state + 195)) + 1, 3);
    };

    // Who controls it
    if (Begin(14, kTextControlExists))
    {
        NumberOrNone(160, 4);  // the player
        NumberOrNone(162, 4);  // their controller
        NumberOrNone(164, 9);  // or the character of the game that thinks for it
        NumberOrNone(166, 5);  // its squad
        NumberOrNone(168, 5);  // its team
    }
    End();
    // Its vehicle, and which seat (+176) it has
    if (Begin(15, kTextParentVehicleExists))
    {
        if (isNetwork != 0)
        {
            // If the other console doesn't know the vehicle yet, it is told later
            const uint32_t vehicle = Load32(state + 172);
            uint32_t canTell = 1;
            if (vehicle != kNone && console != 0)
                canTell = Call(ctx, base, console_knows_shared_thing, Load32(console), vehicle);
            if (True(canTell))
            {
                WriteYesNo(ctx, base, stream, vehicle != kNone ? 1 : 0);
                const uint32_t vehicleNow = Load32(state + 172);
                if (vehicleNow != kNone)
                {
                    WriteThing(ctx, base, stream, vehicleNow);
                    Number(SignedShort(state + 176), 6);
                }
            }
            else
            {
                Store32(changes + 24, ShiftBit(Load32(changes + 36)) | Load32(changes + 24));
            }
        }
        else
        {
            // Not for the network: the number of the object itself
            WriteOrNone(ctx, base, stream, [&] { return Load32(state + 280); }, [&](uint32_t vehicle) {
                Number(vehicle, 32);
                Number(SignedShort(state + 176), 6);
            });
        }
    }
    End();
    // Where it aims
    if (Begin(16, kTextDesiredAimingVectorExists))
        Number(Call(ctx, base, vector3d_pack_19_bits, state + 180), 19);
    End();
    if (Begin(17, kTextDesiredWeaponSetExists))
        WeaponSet();
    End();
    // Its four weapons, 16 bytes for each: {the kind, +4 its place in the backpack .., +6, +8, +10 its ammunition, +12 how hot it is}
    for (uint32_t number = 0; number < 4; ++number)
    {
        const uint32_t offset = 196 + number * 16;
        if (Begin(18 + number, kTextWeaponTypeExists))
        {
            Call(ctx, base, tag_write_to_message, kTextWeaponDefinitionIndex, stream, Load32(state + offset));
            Number(SignedShort(state + offset + 4) + 1, 4);
            Number(SignedShort(state + offset + 6), 12);
            WeaponSet();
        }
        End();
        if (Begin(22 + number, kTextWeaponStateExists))
        {
            Number(SignedShort(state + offset + 8), 8);
            Number(SignedShort(state + offset + 10), 11);
            Fraction(offset + 12, 7);
        }
        End();
    }
    // How many grenades of each of the four kinds it has
    if (Begin(26, kTextGrenadeCountsExists))
        Call(ctx, base, bitstream_write_memory, stream, state + 260, 32u);
    End();
    // Whether it is hard to see, and how much
    if (Begin(27, kTextActiveCamoExists))
    {
        YesNo(264);
        Fraction(268, 6);
        Fraction(272, 6);
        Fraction(276, 6);
    }
    End();
    if (Begin(28, kTextEquipmentExists))
        Call(ctx, base, tag_write_to_message, kTextEquipmentDefinitionIndex, stream, Load32(state + 284));
    End();
    if (Begin(29, kTextHudInfoExists))
    {
        YesNo(293);
        YesNo(294);
    }
    End();
    if (Begin(30, kTextMapEditorFlagsExist))
        Number(Signed8(Load8(state + 292)), 8);
    End();
    if (Begin(31, kTextControlContextExists))
        Number(Load8(state + 295), 4);
    End();
    Store32(changesWrittenAt, Load32(changes + 20) | Load32(changesWrittenAt));
    return 1;
})

// Does what the host says about an item: where it is, whether it lies still, and who has made it.
//   In:  r3 functions
//        r4 object
//        r5 changes: one bit for each part
//        r7 state
H3_REPLACE_INT(82433DF8, item_shared_apply_state, {
    const uint32_t state = ctx.r7.u32, changes = ctx.r5.u32, object = ctx.r4.u32, functions = ctx.r3.u32;
    GuestFrame frame(ctx, base, 64);
    uint32_t last = functions;
    // The parts 0 to 13: what all objects have
    if ((changes & 0x3FFF) != 0)
        last = Call(ctx, base, shared_object_apply_state, functions, object, changes & 0x3FFF, state);
    // 14: whether it lies still
    if ((changes & 0x4000) != 0)
        last = Call(ctx, base, object_set_fixed_in_physics, object, uint32_t(Load8(state + 160)));
    // The others are only for equipment, such as a shield that can be put down
    if ((ShiftBit(uint32_t(Load8(ObjectEntry(ctx, object) + 3))) & 8) == 0)
        return last;
    const uint32_t data = Data(ctx, object);
    // 15: it was put down and begins to work, which is an animation
    if ((changes & 0x8000) != 0 && Load8(state + 161) != 0 && Load16(data + 336) != 0xFFFF)
    {
        constexpr uint32_t kUsualBlend = 29;
        last = Call(ctx, base, animation_start_by_name, SignedShort(data + 336) + data, names::kCurrent, names::kCurrent, names::kCurrent,
            names::kDeploy, names::kOccupied, kUsualBlend);
    }
    // 16: note the time from which on it works
    if ((changes & 0x10000) != 0 && Load8(state + 162) != 0)
        Store32(data + 376, Load32(TlsSlot(ctx, kGameTime) + 12));
    // 17: who has put it down: {the player, +4 their body, +8 their team (one byte)}, for the damage that it does
    if ((changes & 0x20000) == 0)
        return last;
    const uint32_t player = SignedShort(state + 164), entry = PlayerEntry(ctx, player);
    Store32(data + 384, entry != 0 ? PlayerHandle(entry, player) : Load32(kNobody1));
    Store32(data + 388, entry != 0 ? Load32(entry + 40) : Load32(kNobody2));
    Store32(data + 392, entry != 0 ? Load32(entry + 312) << 24 : Load32(kNobody3));
    return last;
})

// Packs what has changed on an item.
//   In:  r3 functions
//        r4 isNew
//        r5 changesWanted: one bit for each part
//        r6 changesWritten: one bit for each part
//        r8 state
//        r9 console
//        r10 writer
H3_REPLACE_INT(824340D0, item_shared_write_changes, {
    const uint32_t stackArgument84 = Load32(ctx.r1.u32 + 84);
    const uint32_t functions = ctx.r3.u32, isNew = ctx.r4.u32, changesWanted = ctx.r5.u32, changesWritten = ctx.r6.u32, state = ctx.r8.u32;
    const uint32_t console = ctx.r9.u32, writer = ctx.r10.u32;
    const uint32_t home = ctx.r1.u32;  // the caller's part of the stack, where a function can keep its arguments
    GuestFrame frame(ctx, base, 16);
    // The same with its limit
    Store8(frame.Address(7), Load8(home + 95));
    return Call(ctx, base, item_shared_write_changes_with_limit, functions, isNew, changesWanted, changesWritten, console, state, writer,
        stackArgument84);
})

// Packs what has changed on an item: whether it lies still, whether equipment was put down or used, and who has made it.
//   In:  r3 functions
//        r4 isNew
//        r5 changesWanted: one bit for each part
//        r6 changesWritten: one bit for each part
//        r7 console
//        r8 state
//        r9 writer
//        r10 bitsAllowed
//   Out: r3 = 1 if it worked
H3_REPLACE_INT(82434118, item_shared_write_changes_with_limit, {
    constexpr uint32_t kTextAtRestExists = 0x82048F04, kTextEquipmentDeployedExists = 0x82048F14,
        kTextEquipmentActivatedExists = 0x82048F30, kTextEquipmentCreatorExists = 0x82048F4C;
    const uint32_t functions = ctx.r3.u32, isNew = ctx.r4.u32, changesWanted = ctx.r5.u32, changesWritten = ctx.r6.u32, console = ctx.r7.u32;
    const uint32_t state = ctx.r8.u32, writer = ctx.r9.u32, bitsAllowed = ctx.r10.u32;
    const uint32_t home = ctx.r1.u32;  // the caller's part of the stack, where a function can keep its arguments
    GuestFrame frame(ctx, base, 160);
    const uint32_t isExact = Load8(home + 87);
    const uint32_t isPlaceExact = CallMethod(ctx, base, functions, 144);
    Store8(frame.Address(7), isExact);
    const uint32_t isObjectWritten = Call(ctx, base, shared_object_write_changes, isNew, changesWanted & 0x3FFF, changesWritten, console,
        state, writer, bitsAllowed + 4, isPlaceExact);
    // What all objects have is written: now its own parts
    if (!True(isObjectWritten))
        return 0;
    Store32(frame.Address(16), 0);
    const uint32_t isBegun = Call(ctx, base, change_writer_begin, frame.Address(16), writer, bitsAllowed, 14u, 4u,
        changesWanted & 0x3C000);
    if (!True(isBegun))
        return 0;
    // Does it lie still?
    WriteValue(ctx, base, frame.Address(16), 14u, kTextAtRestExists, [&] {
        Call(ctx, base, bitstream_write_bool, writer, uint32_t(Load8(state + 160)));
    });
    // Was it put down?
    WriteValue(ctx, base, frame.Address(16), 15u, kTextEquipmentDeployedExists, [&] {
        Call(ctx, base, bitstream_write_bool, writer, uint32_t(Load8(state + 161)));
    });
    // Was it used?
    WriteValue(ctx, base, frame.Address(16), 16u, kTextEquipmentActivatedExists, [&] {
        Call(ctx, base, bitstream_write_bool, writer, uint32_t(Load8(state + 162)));
    });
    // Who has made it?
    WriteValue(ctx, base, frame.Address(16), 17u, kTextEquipmentCreatorExists, [&] {
        Call(ctx, base, bitstream_write_bits, writer, SignedShort(state + 164) + 1, 5u);
    });
    Store32(changesWritten, Load32(changesWritten) | Load32(frame.Address(36)));
    return 1;
})

// Packs what has changed on an object without a kind of its own: the places of its loose parts, 8 at most.
//   In:  r3 functions
//        r4 isNew
//        r5 changesWanted: one bit for each part
//        r6 changesWritten: one bit for each part
//        r7 stateSize
//        r8 state
//        r9 console
//        r10 writer
//   Out: r3 = 1 if it worked
H3_REPLACE_INT(82434BE0, generic_shared_write_changes, {
    constexpr uint32_t kTextRigidBodyTransformsExists = 0x82049028;
    const uint32_t stackArgument84 = Load32(ctx.r1.u32 + 84);
    const uint32_t functions = ctx.r3.u32, isNew = ctx.r4.u32, changesWanted = ctx.r5.u32, changesWritten = ctx.r6.u32, stateSize = ctx.r7.u32;
    const uint32_t state = ctx.r8.u32, console = ctx.r9.u32, writer = ctx.r10.u32;
    const uint32_t home = ctx.r1.u32;  // the caller's part of the stack, where a function can keep its arguments
    GuestFrame frame(ctx, base, 160);
    const uint32_t isExact = Load8(home + 95);
    const uint32_t isPlaceExact = CallMethod(ctx, base, functions, 144, isNew, changesWanted, changesWritten,
        stateSize, state, console, writer);
    Store8(frame.Address(7), isExact);
    const uint32_t bitsAllowed = stackArgument84;
    const uint32_t isObjectWritten = Call(ctx, base, shared_object_write_changes, isNew, changesWanted & 0x3FFF, changesWritten, console,
        state, writer, bitsAllowed + 1, isPlaceExact);
    // What all objects have is written
    if (!True(isObjectWritten))
        return 0;
    Store32(frame.Address(16), 0);
    const uint32_t isBegun = Call(ctx, base, change_writer_begin, frame.Address(16), writer, bitsAllowed, 14u, 1u,
        changesWanted & 0x4000);
    if (!True(isBegun))
        return 0;
    WriteValue(ctx, base, frame.Address(16), 14u, kTextRigidBodyTransformsExists, [&] {
        // Write it into the message, each number with as many bits as it needs
        Call(ctx, base, bitstream_write_bits, writer, Load32(state + 160), 8u);
        // One loose part after the other: which way it looks, and where it is
        for (uint32_t partNumber = 0; partNumber < 8; ++partNumber)
        {
            const uint32_t partAt = state + 168 + partNumber * 52;
            if ((ShiftBit(partNumber) & Load32(state + 160)) != 0)
            {
                Call(ctx, base, bits_write_axes, writer, 0u, partAt, partAt + 24);
                Call(ctx, base, bitstream_write_point, writer, partAt + 36, 16u, 0u, 0u);
            }
        }
    });
    Store32(changesWritten, Load32(frame.Address(36)) | Load32(changesWritten));
    return 1;
})

// Packs what has changed on a vehicle: whether it fires on its own, where it aims, and how long it is still paralysed.
//   In:  r3 functions
//        r4 isNew
//        r5 changesWanted: one bit for each part
//        r6 changesWritten: one bit for each part
//        r8 state
//        r9 console
//        r10 writer
//   Out: r3 = 1 if it worked
H3_REPLACE_INT(82435810, vehicle_shared_write_changes, {
    constexpr uint32_t kTextAutoTriggerExists = 0x820491BC, kTextAutoAimingExists = 0x820491D0, kTextEmpTimerExists = 0x820491E4;
    const uint32_t stackArgument84 = Load32(ctx.r1.u32 + 84);
    const uint32_t functions = ctx.r3.u32, isNew = ctx.r4.u32, changesWanted = ctx.r5.u32, changesWritten = ctx.r6.u32, state = ctx.r8.u32;
    const uint32_t console = ctx.r9.u32, writer = ctx.r10.u32;
    const uint32_t home = ctx.r1.u32;  // the caller's part of the stack, where a function can keep its arguments
    GuestFrame frame(ctx, base, 160);
    const uint32_t isExact = Load8(home + 95);
    const uint32_t isPlaceExact = CallMethod(ctx, base, functions, 144);
    Store8(frame.Address(7), isExact);
    const uint32_t bitsAllowed = stackArgument84;
    const uint32_t isObjectWritten = Call(ctx, base, shared_object_write_changes, isNew, changesWanted & 0x3FFF, changesWritten, console,
        state, writer, bitsAllowed + 3, isPlaceExact);
    // What all objects have is written
    if (!True(isObjectWritten))
        return 0;
    Store32(frame.Address(16), 0);
    const uint32_t isBegun = Call(ctx, base, change_writer_begin, frame.Address(16), writer, bitsAllowed, 14u, 3u,
        changesWanted & 0x1C000);
    if (!True(isBegun))
        return 0;
    // Does it fire on its own?
    WriteValue(ctx, base, frame.Address(16), 14u, kTextAutoTriggerExists, [&] {
        // Write it into the message, each number with as many bits as it needs
        Call(ctx, base, bitstream_write_bool, writer, uint32_t(Load8(state + 160)));
        Call(ctx, base, bitstream_write_bool, writer, uint32_t(Load8(state + 161)));
        Call(ctx, base, bitstream_write_bool, writer, uint32_t(Load8(state + 162)));
    });
    // Where it aims
    WriteValue(ctx, base, frame.Address(16), 15u, kTextAutoAimingExists, [&] {
        const uint32_t packedDirection = Call(ctx, base, vector3d_pack_19_bits, state + 164);
        Call(ctx, base, bitstream_write_bits, writer, packedDirection, 19u);
    });
    // Paralysed until when?
    WriteValue(ctx, base, frame.Address(16), 16u, kTextEmpTimerExists, [&] {
        Call(ctx, base, bitstream_write_bits, writer, Load32(state + 176), 8u);
    });
    Store32(changesWritten, Load32(frame.Address(36)) | Load32(changesWritten));
    return 1;
})

// Makes a projectile that the host has told about, with the player who has fired it and the one it follows.
//   In:  r3 functions
//        r5 description
//        r6 stateSize
//        r8 state
//   Out: r3 = the object, or -1
// (name unconfirmed)
H3_REPLACE_INT(82435F00, projectile_shared_make_object, {
    const uint32_t state = ctx.r8.u32, stateSize = ctx.r6.u32, description = ctx.r5.u32, functions = ctx.r3.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 464);
    const uint32_t newObject = frame.Address(16);  // what the game needs to know to make an object
    Store16(newObject + 340, 0);
    Store8(newObject + 347, 0);
    // Is its kind loaded?
    const uint32_t tag = Load32(description + 8);
    if (tag == kNone || Call(ctx, base, tag_get, 0x70726F6Au /* "proj" */, tag) == 0)
        return kNone;
    Call(ctx, base, shared_object_begin_making, description, state, stateSize, newObject);
    // Who has fired it: {.., +92 the player, +96 their body, +100 their team, +104 the same three once more for the damage, the team as one byte}
    const uint32_t player = Load32(description + 16), entry = PlayerEntry(ctx, player);
    if (entry != 0)
    {
        const uint32_t handle = PlayerHandle(entry, player), body = Load32(entry + 40), team = Load32(entry + 312);
        Store32(newObject + 92, handle);
        Store32(newObject + 96, body);
        Store32(newObject + 100, team);
        Store32(newObject + 104, handle);
        Store32(newObject + 108, body);
        Store32(newObject + 112, team << 24);
    }
    const uint32_t object = Call(ctx, base, shared_object_make_from_state, functions, description, state, 0u, newObject);
    if (object == kNone)
        return kNone;
    // Two bits of its flags: 256 is set if the description says so (+29), 2 is taken away unless it says so (+28)
    if (Load8(description + 29) != 0)
        Store32(Data(ctx, object) + 352, Load32(Data(ctx, object) + 352) | 256);
    // What it flies after: {the object, +4 a part of it}. (The original leaves the last two bytes open)
    if (Load32(description + 20) != kNone && Load32(description + 32) != kNone)
    {
        const uint32_t target = frame.Address(0);
        Store32(target, Load32(description + 32));
        Store16(target + 4, Load32(description + 24));
        Store64(Data(ctx, object) + 380, Load64(target));
    }
    if (Load8(description + 28) == 0)
        Store32(Data(ctx, object) + 352, Load32(Data(ctx, object) + 352) & ~2u);
    return object;
})

// The same for a projectile, when another console becomes the host: corrects the numbers of the things that it knows.
//   In:  r4 entry: its entry in the list of shared things: {.., +28 what it was made with, .., +36 its state, ..}
//   Out: r3 = a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(82436588, projectile_shared_change_things, {
    constexpr uint32_t kCarrier = 104, kTarget = 20;
    const uint32_t entry = ctx.r4.u32, state = Load32(entry + 36), description = Load32(entry + 28);
    // What it sticks to, and whom it follows
    RenewThing(state + kCarrier);
    RenewThing(description + kTarget);
    return ctx.r3.u32;
})

// Packs what has changed on a projectile: whether it lies still.
//   In:  r3 functions
//        r4 isNew
//        r5 changesWanted: one bit for each part
//        r6 changesWritten: one bit for each part
//        r8 state
//        r9 console
//        r10 writer
//   Out: r3 = 1 if it worked
H3_REPLACE_INT(82436650, projectile_shared_write_changes, {
    constexpr uint32_t kTextAtRestExists = 0x82048F04;
    const uint32_t stackArgument84 = Load32(ctx.r1.u32 + 84);
    const uint32_t functions = ctx.r3.u32, isNew = ctx.r4.u32, changesWanted = ctx.r5.u32, changesWritten = ctx.r6.u32, state = ctx.r8.u32;
    const uint32_t console = ctx.r9.u32, writer = ctx.r10.u32;
    const uint32_t home = ctx.r1.u32;  // the caller's part of the stack, where a function can keep its arguments
    GuestFrame frame(ctx, base, 160);
    const uint32_t isExact = Load8(home + 95);
    const uint32_t isPlaceExact = CallMethod(ctx, base, functions, 144);
    Store8(frame.Address(7), isExact);
    const uint32_t bitsAllowed = stackArgument84;
    const uint32_t isObjectWritten = Call(ctx, base, shared_object_write_changes, isNew, changesWanted & 0x3FFF, changesWritten, console,
        state, writer, bitsAllowed + 1, isPlaceExact);
    // What all objects have is written
    if (!True(isObjectWritten))
        return 0;
    Store32(frame.Address(16), 0);
    const uint32_t isBegun = Call(ctx, base, change_writer_begin, frame.Address(16), writer, bitsAllowed, 14u, 1u,
        changesWanted & 0x4000);
    if (!True(isBegun))
        return 0;
    // Does it lie still?
    WriteValue(ctx, base, frame.Address(16), 14u, kTextAtRestExists, [&] {
        // Write it into the message, each number with as many bits as it needs
        Call(ctx, base, bitstream_write_bool, writer, uint32_t(Load8(state + 160)));
    });
    Store32(changesWritten, Load32(frame.Address(36)) | Load32(changesWritten));
    return 1;
})

// Another console says that enough needles stick in somebody for a big explosion. If this is so here too, they all blow up at once.
//   In:  r5 things: {who has the needles in them, as a shared thing}
//        r7 request: {which kind of projectile, a tag}
//   Out: r3 = always 1: there is nothing to try again
H3_REPLACE_INT(82437900, supercombine_request_apply, {
    constexpr uint32_t kProjectileKind = 0x70726F6A;                                       // "proj"
    constexpr uint32_t kFlags = 248, kBlowsUpTogether = 1 << 3, kHowManyNeeded = 290;      // in its tag
    constexpr uint32_t kState = 352, kMustBlowUp = 1 << 16, kWithOthers = 1 << 17, kHowItEnds = 356;  // in its data
    const uint32_t things = ctx.r5.u32, request = ctx.r7.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 48);
    // Is this thing here, too?
    const uint32_t thing = Load32(things), object = thing != kNone ? Call(ctx, base, simulation_entity_get_object, thing) : kNone;
    if (object == kNone)
        return 1;
    // Is it a kind of projectile that can do that?
    const uint32_t needleTag = Load32(request);
    if (needleTag == kNone || Call(ctx, base, tag_get, kProjectileKind, needleTag) == 0)
        return 1;
    const uint32_t definition = TagData(needleTag);
    if ((Load32(definition + kFlags) & kBlowsUpTogether) == 0)
        return 1;
    // How many of them stick there?
    const uint32_t firstAt = frame.Address(0);
    Store32(firstAt, kNone);
    const uint32_t howMany = Call(ctx, base, object_count_stuck_on_carrier, object, needleTag, firstAt, 0u);
    const uint32_t needle = Load32(firstAt);
    if (int32_t(howMany) <= 0 || needle == kNone)
        return 1;
    // Not quite as many as the tag asks for are enough, because the consoles never see exactly the same.
    // (The original converts both numbers on its stack)
    const uint32_t needed = SignedShort(definition + kHowManyNeeded);
    Store64(frame.Address(0), uint64_t(int64_t(int32_t(howMany))));
    Store64(frame.Address(8), uint64_t(int64_t(int32_t(needed))));
    if (!(Single(ToReal(howMany) / ToReal(needed)) > Real(kNeedlesPart)))
        return 1;
    // One of them blows up, and with it the others
    const uint32_t data = Data(ctx, needle);
    Store32(data + kState, Load32(data + kState) | kMustBlowUp | kWithOthers);
    if (Byte(data + kHowItEnds) < 1)
        Store8(data + kHowItEnds, 1);
    return 1;
})

// Packs what has changed on a weapon: what it is in the match, and how much it is loaded.
//   In:  r3 functions
//        r4 isNew
//        r5 changesWanted: one bit for each part
//        r6 changesWritten: one bit for each part
//        r8 state
//        r9 console
//        r10 writer
//   Out: r3 = 1 if it worked
H3_REPLACE_INT(82438360, weapon_shared_write_changes, {
    constexpr uint32_t kTextMultiplayerStateExists = 0x82049628, kTextMultiplayerWeaponIdentifierExists = 0x82049644,
        kTextWeaponAmmoExists = 0x8204966C;
    const uint32_t stackArgument84 = Load32(ctx.r1.u32 + 84);
    const uint32_t functions = ctx.r3.u32, isNew = ctx.r4.u32, changesWanted = ctx.r5.u32, changesWritten = ctx.r6.u32, state = ctx.r8.u32;
    const uint32_t console = ctx.r9.u32, writer = ctx.r10.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    const uint32_t home = ctx.r1.u32;  // the caller's part of the stack, where a function can keep its arguments
    GuestFrame frame(ctx, base, 128);
    Store8(frame.Address(7), Load8(home + 95));
    const uint32_t bitsAllowed = stackArgument84;
    const uint32_t isItemWritten = Call(ctx, base, item_shared_write_changes_with_limit, functions, isNew, changesWanted & 0x3FFFF,
        changesWritten, console, state, writer, bitsAllowed + 3);
    // What all items have is written
    if (!True(isItemWritten))
        return 0;
    Store32(frame.Address(16), 0);
    const uint32_t isBegun = Call(ctx, base, change_writer_begin, frame.Address(16), writer, bitsAllowed, 18u, 3u,
        changesWanted & 0x1C0000);
    if (!True(isBegun))
        return 0;
    // What it is in the match, such as a flag that was dropped
    WriteValue(ctx, base, frame.Address(16), 18u, kTextMultiplayerStateExists, [&] {
        // Write it into the message, each number with as many bits as it needs
        Call(ctx, base, bitstream_write_bits, writer, uint32_t(Load8(state + 168)), 4u);
    });
    // Which flag or ball it is
    WriteValue(ctx, base, frame.Address(16), 19u, kTextMultiplayerWeaponIdentifierExists, [&] {
        Call(ctx, base, bitstream_write_bits, writer, SignedShort(state + 172) + 1, 5u);
    });
    // How many shots it has, and its charge
    WriteValue(ctx, base, frame.Address(16), 20u, kTextWeaponAmmoExists, [&] {
        Call(ctx, base, bitstream_write_bits, writer, SignedShort(state + 174), 8u);
        Call(ctx, base, bitstream_write_bits, writer, SignedShort(state + 176), 11u);
        ctx.f1.f64 = Real(state + 180);
        ctx.f2.f64 = Real(kZero);
        ctx.f3.f64 = Real(kOne);
        const uint32_t packedCharge = Call(ctx, base, real_quantize, writer, 0u, 0u, 7u, 1u, 1u);
        Call(ctx, base, bitstream_write_bits, writer, packedCharge, 7u);
        Store32(writer + 48, Load32(writer + 48) + 7);
    });
    Store32(changesWritten, Load32(frame.Address(36)) | Load32(changesWritten));
    return 1;
})

// Does what another console asks for: a character takes up a weapon, if that is possible here too.
//   In:  r5 things: {the character, the weapon}, both as shared things
//        r7 request: {+0 for each hand and for the back the place of its weapon (4 bytes): they must be the same here, +4 how it takes the
//                    weapon (5 to 7: with the left hand)}
//   Out: r3 = 1 if it takes the weapon, 0 if it can't
H3_REPLACE_INT(82439D38, weapon_pickup_apply, {
    constexpr uint32_t kCharacters = 0x1003, kWeapon = 1 << 2;                 // types of objects, one bit each
    constexpr uint32_t kFlags = 276, kIsDead = 1 << 2, kParent = 16, kPlace = 32;  // of an object
    constexpr uint32_t kHands = 602, kNumbers = 600, kWeapons = 608;           // of a unit: which weapon each hand has, and its weapons
    constexpr uint32_t kOwner = 356, kHowKept = 353;                           // of a weapon
    constexpr uint32_t kWeaponBits = 428, kMustStayInHand = 1 << 3, kIsTurret = 1 << 13;  // of a weapon's tag. Bit 3: a ball or a flag
    constexpr uint32_t kStance = 1020, kAnimation = 1024, kNoWeapon = 255;
    constexpr uint32_t kReachSquared = 0x8202A1A4;                             // 4: two units, squared
    const uint32_t things = ctx.r5.u32, request = ctx.r7.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 192);
    const uint32_t kindAt = frame.Address(0), waysAt = frame.Address(4), action = frame.Address(16);
    // Both must be here
    const auto Find = [&](uint32_t thing) { return thing != kNone ? Call(ctx, base, simulation_entity_get_object, thing) : kNone; };
    const uint32_t character = Find(Load32(things)), weapon = Find(Load32(things + 4));
    const auto IsOneOf = [&](uint32_t object, uint32_t types) { return (ShiftBit(Load8(ObjectEntry(ctx, object) + 3)) & types) != 0; };
    if (character == kNone || weapon == kNone || !IsOneOf(character, kCharacters) || !IsOneOf(weapon, kWeapon))
        return 0;
    // The character lives, and nobody has the weapon
    const uint32_t weaponData = Data(ctx, weapon), data = Data(ctx, character), definition = TagData(Load32(weaponData));
    if ((Load32(data + kFlags) & kIsDead) != 0 || Load32(weaponData + kOwner) == character || Load8(weaponData + kHowKept) != 0)
        return 0;
    // Does the character hold the same weapons as over there?
    if (CompareBytes(data + kNumbers, request, 4) != 0)
        return 0;
    const uint32_t how = Load32(request + 4), hand = how >= 5 && how <= 7 ? 1 : 0, otherHand = 1 - hand;
    const auto BitsOf = [&](uint32_t which) { return Load32(TagData(Load32(Data(ctx, which))) + kWeaponBits); };
    // A ball or a flag can't go on its back: it falls down
    if (const int32_t place = Byte(data + kHands + hand); place != -1)
        if (const uint32_t held = Load32(data + kWeapons + uint32_t(place) * 4); held != kNone && (BitsOf(held) & kMustStayInHand) != 0)
            Call(ctx, base, unit_begin_plain_task, character, actions::kPrimaryWeaponDrop + hand);
    // May it take the weapon in this way, and isn't it busy with something else?
    if (!True(Call(ctx, base, unit_get_ways_to_take_weapon, character, weapon, how, waysAt)))
        return 0;
    if (!True(Call(ctx, base, weapon_choice_get_answer, character, waysAt, how, kindAt)))
        return 0;
    if (!True(Call(ctx, base, motor_action_may_begin, character, actions::kWeaponPickup, Load16(kindAt))))
        return 0;
    // Is there an animation for it? With something heavy on foot, the one for fighting will do too
    const bool isHeavy = (BitsOf(weapon) & (kMustStayInHand | kIsTurret)) != 0;
    const uint32_t fightingToo = isHeavy && Load32(data + kParent) == kNone ? 1u : 0u;
    const uint32_t stance = Load8(request + 2 + otherHand) != kNoWeapon ? names::kDual : Load32(definition + kStance);
    if (!True(Call(ctx, base, object_has_animation_or_for_fighting, character, names::kCurrent, stance, Load32(definition + kAnimation),
                  fightingToo)))
        return 0;
    // Is the weapon near enough?
    const auto Away = [&](uint32_t axis) { return Single(Real(weaponData + kPlace + axis) - Real(data + kPlace + axis)); };
    const double x = Away(0), y = Away(4), z = Away(8);
    if (!(Single(y * y + Single(x * x + Single(z * z))) < Real(kReachSquared)))
        return 0;
    // Take it: {the action, +4 the weapon, +8 how, ..}
    SetToZero(action, 52);
    Store32(action, actions::kWeaponPickup);
    Store32(action + 4, weapon);
    Store32(action + 8, how);
    return True(Call(ctx, base, object_submit_action, character, action)) ? 1 : 0;
})

// Unpacks an effect of a weapon: its kind and the place.
//   In:  r5 effect: goes here, 16 bytes
//        r6 reader
//   Out: r3 = 1 if it is good
H3_REPLACE_INT(8243A168, weapon_effect_read, {
    const uint32_t effect = ctx.r5.u32, reader = ctx.r6.u32;
    GuestFrame frame(ctx, base, 32);
    // Read it from the message, each number with as many bits as it was written with
    const uint32_t kind = Call(ctx, base, bitstream_read_bits, reader, 1u);
    Store32(effect, kind);
    Call(ctx, base, bitstream_read_point, reader, effect + 4, 12u, 0u);
    return Load32(effect) < 2 ? 1 : 0;
})

// Shows an effect of a weapon that another console has told about, such as the flash of a beam sword that hits another one.
//   In:  r5 things: whose weapon it is
//        r7 effect: {which one of two, +4 the place}
// (name unconfirmed)
H3_REPLACE_INT(8243A1D8, weapon_effect_apply, {
    // Directions in the game's memory, and the names of the marks
    constexpr uint32_t k0 = 0x82000AA8, kMinus1 = 0x82032938, kUpwards = 0x8203AAE4, kDownwards = 0x8203AB18;
    const uint32_t effect = ctx.r7.u32, things = ctx.r5.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 288);
    // Whose weapon is it? Only for one kind of characters
    const uint32_t character = Load32(things), object = character != kNone ? Call(ctx, base, simulation_entity_get_object, character)
        : kNone;
    if (object == kNone || Load16(TagData(Load32(Data(ctx, object))) + 1028) != 1)
        return 0;
    // Which effect: two of them stand in the game's settings
    const uint32_t kindOfEffect = Load32(effect), settings = Load32(Load32(TagData(Load32(Load32(kGameGlobalsTag) + 416)) + 16) + 280);
    if (kindOfEffect > 1)
        return 0;
    const uint32_t effectTag = Load32(settings + (kindOfEffect == 0 ? 400 : 448));
    if (effectTag == kNone)
        return 0;

    // The effect needs marks that say where its parts are and where they look. 28 bytes for each: {the place, +12 the direction, +24 the name}.
    // All of them are at the place that the other console has told
    const uint32_t marks = frame.Address(0), newEffect = frame.Address(144);
    const uint32_t names[] = { names::kForward, names::kGravity, names::kUp, names::kBackward, names::kRoot };
    for (uint32_t number = 0; number < 5; ++number)
    {
        const uint32_t mark = marks + number * 28;
        CopyWords(mark, effect + 4, 3);
        if (names[number] != names::kBackward)
            CopyWords(mark + 12, names[number] == names::kGravity ? kDownwards : kUpwards, 3);
        Store32(mark + 24, names[number]);
    }
    const uint32_t backward = marks + 3 * 28 + 12;
    StoreFloat(backward, Real(k0));
    StoreFloat(backward + 4, Real(k0));
    StoreFloat(backward + 8, Real(kMinus1));
    // Begin it: {which facts are given, +4 the effect, .., +24 ?, .., +40 the marks, +44 how many, .., +108 ?}
    Store32(newEffect, 0);
    Call(ctx, base, effect_new_data_initialize, newEffect);
    Store32(newEffect + 4, effectTag);
    Store32(newEffect + 108, 0);
    Store8(newEffect + 24, 0);
    Store32(newEffect + 44, 5);
    Store32(newEffect + 40, marks);
    Store32(newEffect, 4);
    Call(ctx, base, effect_make, newEffect);
    return 0;
})

// Puts a machine of the level, such as a door or a lift, where the host says, and gives it as much power as there. Numbers that aren't
// from 0 to 1 are left out.
//   In:  r3 device: the machine
//        r4 isAtOnce: 1 if all four numbers count, and the machine jumps there. Else each number has a question of its own:
//        r5 mustSetPosition, f1 position: where the machine is
//        r7 mustSetGoal, f2 goal: where it goes. This belongs to a group, so other machines may go with it
//        r9 mustSetPower, f3 power: how much power it has
//        on the stack mustSetPowerGoal (byte), f4 powerGoal: how much it will get
//   Out: r3 = a leftover, which nobody uses
H3_REPLACE_INT(8243AAE8, device_apply_positions, {
    constexpr uint32_t kPowerGroup = 356, kPower = 360, kPowerSpeed = 364, kGoalGroup = 368, kPosition = 372, kSpeed = 376, kGroupSize = 12;
    const double powerGoal = ctx.f4.f64;
    const double power = ctx.f3.f64;
    const double goal = ctx.f2.f64;
    const double position = ctx.f1.f64;
    const uint32_t device = ctx.r3.u32, isAtOnce = ctx.r4.u32, mustSetPosition = ctx.r5.u32, mustSetGoal = ctx.r7.u32, mustSetPower = ctx.r9.u32;
    const uint32_t mustSetPowerGoal = Load8(ctx.r1.u32 + 87);
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 96);
    const uint32_t data = Data(ctx, device);
    const double one = Real(kOne), zero = Real(kZero);
    // Does this number count, and is it a possible one?
    const auto MustSet = [&](uint32_t question, double number) { return (True(isAtOnce) || True(question)) && !(number < zero) && !(number > one); };
    // A number of the machine itself. The machine stands still then, and the group that belongs to the number learns of it
    const auto SetNow = [&](uint32_t numberAt, uint32_t speedAt, uint32_t groupAt, double number) {
        StoreFloat(data + numberAt, number);
        StoreFloat(data + speedAt, zero);
        Call(ctx, base, object_tree_devices_wake, device);
        if (const uint32_t group = Load32(data + groupAt); group != kNone)
            StoreFloat(TlsElement(ctx, tls::kDeviceGroups, group, kGroupSize) + 4, number);
    };
    // The number of a group: all machines that belong to it go there. `jump` puts this one there at once
    const auto SetGoal = [&](uint32_t groupAt, double number, auto&& jump) {
        const uint32_t group = Load32(data + groupAt);
        if (group == kNone)
            return;
        ctx.f1.f64 = number;
        Call(ctx, base, device_group_set, device, group);
        if (!True(isAtOnce))
            return;
        ctx.f1.f64 = number;
        jump();
    };
    // First the position, then the power
    if (MustSet(mustSetPosition, position))
        SetNow(kPosition, kSpeed, kGoalGroup, position);
    if (MustSet(mustSetGoal, goal))
        SetGoal(kGoalGroup, goal, [&] { Call(ctx, base, device_set_position_immediate, device); });
    if (MustSet(mustSetPower, power))
        SetNow(kPower, kPowerSpeed, kPowerGroup, power);
    if (MustSet(mustSetPowerGoal, powerGoal))
        SetGoal(kPowerGroup, powerGoal, [&] { Call(ctx, base, device_set_power, device); });
    return ctx.r3.u32;
})

// The same for all other objects, when another console becomes the host: corrects the number of what carries the object.
//   In:  r4 entry: its entry in the list of shared things: {.., +36 its state, ..}
//   Out: r3 = a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(8243ADD8, shared_object_change_things, {
    constexpr uint32_t kCarrier = 104;  // in the state
    RenewThing(Load32(ctx.r4.u32 + 36) + kCarrier);
    return ctx.r3.u32;
})

// Packs what has changed on a machine of the level: where it is, its power, and both of its group.
//   In:  r3 functions
//        r4 isNew
//        r5 changesWanted: one bit for each part
//        r6 changesWritten: one bit for each part
//        r8 state
//        r9 console
//        r10 writer
//   Out: r3 = 1 if it worked
H3_REPLACE_INT(8243AEA0, device_shared_write_changes, {
    constexpr uint32_t kTextPositionExists = 0x8204719C, kTextPositionGroupPositionExists = 0x820499A8, kTextPowerExists = 0x820499C8,
        kTextPowerGroupPowerExists = 0x820499D8;
    constexpr uint32_t kIsPlaceExact = 144;  // which function of the list
    constexpr uint32_t kObjectValues = 14, kOwnValues = 4;
    const uint32_t functions = ctx.r3.u32, isNew = ctx.r4.u32, changesWanted = ctx.r5.u32, changesWritten = ctx.r6.u32, state = ctx.r8.u32,
                   console = ctx.r9.u32, stream = ctx.r10.u32;
    const uint32_t home = ctx.r1.u32, bitsAllowed = Load32(home + 84);  // home: the caller's part of the stack
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 160);
    const uint32_t isExact = Load8(home + 95);
    const uint32_t isPlaceExact = CallMethod(ctx, base, functions, kIsPlaceExact);
    Store8(frame.Address(7), isExact);
    // First what all objects have
    if (!True(Call(ctx, base, shared_object_write_changes, isNew, changesWanted & 0x3FFF, changesWritten, console, state, stream,
            bitsAllowed + kOwnValues, isPlaceExact)))
        return 0;
    const uint32_t writer = frame.Address(16);  // {.., +20 what was written, one bit for each value}
    Store32(writer, 0);
    if (!True(Call(ctx, base, change_writer_begin, writer, stream, bitsAllowed, kObjectValues, kOwnValues, changesWanted & 0x3C000)))
        return 0;
    // Then its own four values, each a number from 0 to 1 that is packed into 14 bits
    const auto WriteOne = [&](uint32_t number, uint32_t name, uint32_t from) {
        WriteValue(ctx, base, writer, number, name, [&] {
            WriteFraction(ctx, base, stream, Real(from), Real(kZero), Real(kOne), 14, 0);
        });
    };
    // How far the device is on its way, and its group (devices of a group move together); then the same for how much power it has
    WriteOne(14, kTextPositionExists, state + 160);
    WriteOne(15, kTextPositionGroupPositionExists, state + 164);
    WriteOne(16, kTextPowerExists, state + 168);
    WriteOne(17, kTextPowerGroupPowerExists, state + 172);
    Store32(changesWritten, Load32(writer + 20) | Load32(changesWritten));
    return 1;
})

// Splits the players that were found into the parties in which they have come, and tests whether each party is as big as it must be.
//   In:  r3 members
//        r4 playlist: {.., +116 the fewest, +120 the most players of a party, ..}
//        r5 gathering: see above
//   Out: r3 = 18 if all is well, or 9
H3_REPLACE_INT(8243D108, gathering_split_parties, {
    const uint32_t gathering = ctx.r5.u32, playlist = ctx.r4.u32, members = ctx.r3.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 192);
    // The number (8 bytes) of each party that is known so far
    const uint32_t numbers = frame.Address(0);
    for (uint32_t party = 0; party < 16; ++party)
        Store64(numbers + party * 8, 0);
    const auto PartyCount = [&] { return Load32(gathering + 460); };
    // In a network at home all are one party
    const auto IsAtHome = [&] { return Load32(Load32(members) + 20) == 1; };
    if (IsAtHome())
        Store32(gathering + 460, 1);
    for (uint32_t player = 0; player < 16; ++player)
    {
        if (!IsInGathering(gathering, player))
            continue;
        const uint32_t entry = gathering + 12 + player * 8, partyAt = entry + 4;
        const uint32_t consoleAt = members + 4540 + player * 312, console = members + Load32(consoleAt) * 280;
        Store32(partyAt, kNone);
        Store32(entry, Load32(consoleAt));
        if (IsAtHome())
        {
            Store32(partyAt, 0);
        }
        else
        {
            // The console tells the number of its party. Is it known already?
            for (uint32_t party = 0; int32_t(party) < int32_t(PartyCount()); ++party)
            {
                if (Load64(console + 280) != Load64(numbers + party * 8))
                    continue;
                Store32(partyAt, party);
                break;
            }
            // If not, it is a new one
            if (Load32(partyAt) == kNone)
            {
                Store32(partyAt, PartyCount());
                Store64(numbers + PartyCount() * 8, Load64(console + 280));
                Store32(gathering + 460, PartyCount() + 1);
            }
        }
        const uint32_t sizeAt = gathering + 472 + Load32(partyAt) * 32;
        Store32(sizeAt, Load32(sizeAt) + 1);
    }
    // Is any party too small or too big for the playlist?
    for (uint32_t party = 0; int32_t(party) < int32_t(PartyCount()); ++party)
    {
        const int32_t size = int32_t(Load32(gathering + 472 + party * 32));
        if (size < int32_t(Load32(playlist + 116)) || size > int32_t(Load32(playlist + 120)))
            return 9;
    }
    return 18;
})

// Finds the best and the worst skill in each of the parties that were found, and tests whether they fit together.
//   In:  r3 members
//        r5 gathering: see above
//   Out: r3 = 18 if all is well, or 17
// (name unconfirmed)
H3_REPLACE_INT(8243D4E0, gathering_compare_skills, {
    constexpr uint32_t kLowestSkillHere = 0x820258AC, kHighestSkillHere = 0x820258B0;
    const uint32_t gathering = ctx.r5.u32, members = ctx.r3.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 80);
    const auto PartyCount = [&] { return Load32(gathering + 460); };
    const auto PartyOf = [&](uint32_t player) { return Load32(gathering + 16 + player * 8); };
    const auto Party = [&](uint32_t number) { return gathering + 472 + number * 32; };
    const auto Skill = [&](uint32_t player) { return gathering + 200 + player * 16; };
    const auto Larger = [](uint32_t one, uint32_t other) { return int32_t(one) <= int32_t(other) ? other : one; };
    const auto Smaller = [](uint32_t one, uint32_t other) { return int32_t(one) <= int32_t(other) ? one : other; };

    // Note the skill of each player and the two other numbers, and find the highest skill of all and of each party (at least 1)
    for (uint32_t player = 0; player < 16; ++player)
    {
        if (!IsInGathering(gathering, player))
            continue;
        const uint32_t from = members + player * 312, skill = Load32(from + 4820), highestOfParty = Party(PartyOf(player)) + 12;
        Store32(Skill(player), skill);
        Store32(Skill(player) + 4, Load32(from + 4808));
        StoreFloat(Skill(player) + 8, Real(from + 4736));
        Store32(gathering + 144, Larger(Larger(Load32(gathering + 144), skill), 1));
        Store32(highestOfParty, Larger(Larger(Load32(highestOfParty), skill), 1));
    }

    // Nobody counts as much worse than the best one of their party: so nobody gets easy games by bringing a beginner along. After this find the
    // lowest skill of each party and of all
    Store32(gathering + 148, 50);
    for (uint32_t number = 0; int32_t(number) < int32_t(PartyCount()); ++number)
    {
        const uint32_t party = Party(number), highest = Load32(party + 12), least = highest - LevelsAround(highest);
        const uint32_t leastNow = int32_t(least) <= 1 ? Load32(kLowestSkillHere) : int32_t(least) >= 50 ? Load32(kHighestSkillHere) : least;
        Store32(party + 16, 50);
        for (uint32_t player = 0; player < 16; ++player)
        {
            if (!IsInGathering(gathering, player) || PartyOf(player) != number)
                continue;
            const uint32_t skill = Larger(Load32(Skill(player)), leastNow);
            Store32(Skill(player) + 12, skill);
            Store32(gathering + 148, Smaller(Load32(gathering + 148), skill));
            Store32(party + 16, Smaller(Load32(party + 16), skill));
        }
    }

    // The average of all three numbers, over everybody and over each party: first add them up ..
    const auto Add = [&](uint32_t at, uint32_t number) { Store32(at, Load32(at) + number); };
    for (uint32_t player = 0; player < 16; ++player)
    {
        if (!IsInGathering(gathering, player))
            continue;
        const uint32_t from = Skill(player), party = Party(PartyOf(player));
        Add(gathering + 156, Load32(from + 4));
        StoreFloat(gathering + 152, Single(Real(from + 8) + Real(gathering + 152)));
        Add(gathering + 140, Load32(from + 12));
        Add(party + 24, Load32(from + 4));
        StoreFloat(party + 20, Single(Real(party + 20) + Real(from + 8)));
        Add(party + 8, Load32(from + 12));
    }
    // .. then divide them by how many there are
    const auto DivideBy = [&](uint32_t at, uint32_t count) { Store32(at, Divide(Load32(at), count)); };
    const auto DivideFractionBy = [&](uint32_t at, uint32_t count) { StoreFloat(at, Single(Real(at) / ToReal(count))); };
    const uint32_t playerCount = Load32(gathering + 4);
    DivideBy(gathering + 156, playerCount);
    DivideBy(gathering + 140, playerCount);
    DivideFractionBy(gathering + 152, playerCount);
    for (uint32_t number = 0; int32_t(number) < int32_t(PartyCount()); ++number)
    {
        const uint32_t party = Party(number), count = Load32(party);
        DivideBy(party + 8, count);
        DivideBy(party + 24, count);
        DivideFractionBy(party + 20, count);
    }

    // Does everybody fit to the best one and to the worst one? 17 if not
    const auto Allowed = [](uint32_t skill) { return int32_t(skill) <= 1 ? 1 : int32_t(skill) >= 50 ? 50 : int32_t(skill); };
    const uint32_t highest = Load32(gathering + 144), lowest = Load32(gathering + 148);
    const bool isTooLow = int32_t(lowest) < Allowed(highest - LevelsAround(highest));
    const bool isTooHigh = int32_t(highest) > Allowed(lowest + LevelsAround(lowest));
    return isTooLow || isTooHigh ? 17 : 18;
})

// Tries whether the parties that were found can be put into teams, and which parties may still come.
//   In:  r4 playlist: {.., +60 the kind, .., +116 the smallest and +120 the largest party, .., +576 how many teams, +580 how many players if there
//           are no teams, +584 how many in a team, +588 how different the teams may be, +592 from which size on a party is big, +596 how
//           different big ones may be, ..}
//        r5 gathering: see above; +456 how different the teams would be, +464 how many big parties, +468 how different they are
//   Out: r3 = 18 if it is good so far, 11 to 15 why not
// (name unconfirmed)
H3_REPLACE_INT(8243E648, gathering_choose_teams, {
    const uint32_t gathering = ctx.r5.u32, playlist = ctx.r4.u32;
    GuestFrame frame(ctx, base, 320);
    // What the playlist wants. Its kinds: 0 and 1 everybody alone, 2 and 3 teams; in 1 and 3 the skill counts
    const auto Kind = [&] { return Load32(playlist + 60); };
    const auto TeamCount = [&] { return Kind() > 3 ? 0 : Load32(playlist + (Kind() < 2 ? 580 : 576)); };
    const auto LargestParty = [&] { return Load32(playlist + 120); };
    // How different the sizes of the teams may be
    const auto MostDifference = [&] {
        const uint32_t kind = Kind();
        return kind == 2 ? (Load8(playlist + 588) != 0 ? 15 : 0) : kind == 3 ? Load32(playlist + 588) : 0;
    };
    const auto PartyCount = [&] { return Load32(gathering + 460); };
    const auto BigParties = [&] { return Load32(gathering + 464); };
    constexpr uint32_t kIsGood = 18;
    uint32_t answer = kIsGood;
    // Whether other big parties must be found first
    bool needsBigParties = false;

    // In matches where skill counts, big parties (from a certain size on) only play against other big ones
    if (Kind() == 3 && Load32(playlist + 592) != 16)
    {
        // How many are there, and how different are their sizes?
        uint32_t smallest = 16, biggest = 0;
        for (uint32_t party = 0; int32_t(party) < int32_t(PartyCount()); ++party)
        {
            const uint32_t sizeAt = gathering + 472 + party * 32, bigSize = Call(ctx, base, gathering_get_reason, playlist);
            const uint32_t size = Load32(sizeAt);
            if (int32_t(size) < int32_t(bigSize))
                continue;
            Store32(gathering + 464, BigParties() + 1);
            if (int32_t(biggest) <= int32_t(size))
                biggest = size;
            if (int32_t(smallest) > int32_t(size))
                smallest = size;
        }
        Store32(gathering + 468, biggest - smallest);
        const auto DifferenceOfBig = [&] { return Kind() == 3 ? Load32(playlist + 596) : 0; };
        if (int32_t(BigParties()) > 0 && int32_t(BigParties()) < int32_t(TeamCount()))
        {
            // Not one for each team so far: which sizes may the others have? Not too different from those that are there. One bit for each size
            const uint32_t difference = DifferenceOfBig();
            if (Kind() == 3 && Load8(playlist + 600) != 0 && (uint32_t(Load8(gathering + 192)) & 2) != 0)
                Store8(gathering + 192, uint32_t(Load8(gathering + 192)) | 4);
            for (uint32_t size = Kind() == 3 ? Load32(playlist + 592) : 16; int32_t(size) <= int32_t(LargestParty()); ++size)
            {
                if (int32_t(biggest - size) <= int32_t(difference) && int32_t(size - smallest) <= int32_t(difference))
                    Store32(gathering + 160, ShiftBit(size - 1) | Load32(gathering + 160));
            }
            Store32(gathering + 164, Load32(gathering + 160));
            needsBigParties = true;
        }
        // 13: small ones are among them, 15: more big ones than teams, 14: their sizes are too different
        if (needsBigParties && PartyCount() != BigParties())
            answer = 13;
        else if (int32_t(BigParties()) > int32_t(TeamCount()))
            answer = 15;
        else if (int32_t(Load32(gathering + 468)) > int32_t(DifferenceOfBig()))
            answer = 14;
    }

    // A list of all players: {their party, +4 their console, +8 1 (nobody counts more than another)}
    const uint32_t players = frame.Address(32);
    Call(ctx, base, memory_fill, players, 0u, 192u);
    uint32_t entry = players;
    for (uint32_t player = 0; player < 16; ++player)
    {
        if (!IsInGathering(gathering, player))
            continue;
        const uint32_t from = gathering + 12 + player * 8;
        Store32(entry, Load32(from + 4));
        Store32(entry + 4, Load32(from));
        Store32(entry + 8, 1);
        entry = entry + 12;
    }
    // Try to make the teams. Four arguments go along on the stack: how many players, the list, where the difference of the sizes goes, and
    // where the teams go (not wanted here). 11: it doesn't work
    const uint32_t differenceAt = gathering + 456;
    if (Kind() == 2 || Kind() == 3)
    {
        Store32(frame.Address(4), Load32(gathering + 4));
        Store32(frame.Address(12), players);
        Store32(frame.Address(20), differenceAt);
        Store32(frame.Address(28), 0);
        const uint32_t mayLeaveFree = Kind() == 3 ? 1 : 0;
        if (!True(Call(ctx, base, teams_make, TeamCount(), 0u, Load32(playlist + 584), MostDifference(), mayLeaveFree, 0u, 0u, 0u)))
            return 11;
    }
    else
    {
        Store32(differenceAt, 0);
    }
    if (answer != kIsGood || needsBigParties)
        return answer;

    // How many players can still come? 12: not enough to make the teams equal
    const uint32_t difference = Load32(differenceAt), allowed = MostDifference();
    const uint32_t missing = int32_t(difference) <= int32_t(allowed) ? 0 : difference - allowed;
    uint32_t places = 0;
    if (Kind() <= 3)
    {
        places = Kind() < 2 ? Load32(playlist + 580) : Load32(playlist + 584) * Load32(playlist + 576);
        if (int32_t(places) >= 16)
            places = 16;
    }
    const uint32_t freePlaces = places - Load32(gathering + 4);
    if (int32_t(missing) > int32_t(freePlaces))
        return 12;

    // How big may the next party be? One bit for each size (+164)
    const auto Allow = [&](uint32_t size) { Store32(gathering + 164, ShiftBit(size - 1) | Load32(gathering + 164)); };
    if (Kind() == 3)
    {
        // Only small ones, if big ones play among themselves; and only sizes with which the teams can still be made
        const uint32_t bigSize = Load32(playlist + 592), largest = bigSize != 16 ? bigSize - 1 : LargestParty();
        for (uint32_t size = Load32(playlist + 116); int32_t(size) <= int32_t(largest); ++size)
        {
            if (int32_t(size) > int32_t(freePlaces))
                continue;
            const uint32_t playerCount = Load32(gathering + 4);
            const uint32_t mostDifference = Call(ctx, base, playlist_get_team_difference, playlist);
            const uint32_t playersInTeam = Call(ctx, base, playlist_get_team_size, playlist),
                teamCount = Call(ctx, base, playlist_get_team_count, playlist);
            if (True(Call(ctx, base, teams_can_be_filled, size, teamCount, playersInTeam, mostDifference, playerCount, players)))
                Allow(size);
        }
    }
    else if (Kind() == 1)
    {
        // Everybody plays alone, and skill counts: only single players
        if (int32_t(freePlaces) > 0)
            Store32(gathering + 164, 1);
    }
    else
    {
        // Any size for which there is room
        Store32(gathering + 164, ShiftBit(freePlaces) - 1);
    }
    return answer;
})

// Tells whether groups and some single players can be put into teams, with not too many free places.
//   In:  r3 singleCount
//        r4 teamCount
//        r5 teamSize
//        r6 mostFreePlaces
//        r7 groupedCount
//        r8 groupedPlayers: 12 bytes for each: {the number of their group, ..}
//   Out: r3 = 1 if so
// (name unconfirmed)
H3_REPLACE_INT(82441A88, teams_can_be_filled, {
    const uint32_t groupedPlayers = ctx.r8.u32, groupedCount = ctx.r7.u32, mostFreePlaces = ctx.r6.u32, teamSize = ctx.r5.u32,
        teamCount = ctx.r4.u32, singleCount = ctx.r3.u32;
    GuestFrame frame(ctx, base, 320);
    // A list of all players: {the group, +4 0, +8 the skill}. Here all of them get the same skill
    const uint32_t differenceAt = frame.Address(32), players = frame.Address(48), playerCount = singleCount + groupedCount;
    Store32(differenceAt, kNone);
    Call(ctx, base, memory_fill, players, 0u, 192u);
    // Those who belong to a group, and what number is free behind their groups
    uint32_t freeGroup = 0;
    for (uint32_t index = 0; int32_t(index) < int32_t(groupedCount); ++index)
    {
        const uint32_t group = Load32(groupedPlayers + index * 12);
        if (int32_t(freeGroup) <= int32_t(group + 1))
            freeGroup = group + 1;
        Store32(players + index * 12, group);
    }
    // The single ones. (All of them get the same new group)
    for (uint32_t index = groupedCount; int32_t(index) < int32_t(playerCount); ++index)
        Store32(players + index * 12, freeGroup);
    for (uint32_t index = 0; int32_t(index) < int32_t(playerCount); ++index)
    {
        Store32(players + index * 12 + 4, 0);
        Store32(players + index * 12 + 8, 1);
    }
    // Try to make teams of them. Four arguments go along on the stack: how many players, the list, where the difference between the largest and
    // the smallest team goes, and where the teams go (not wanted here)
    Store32(frame.Address(4), playerCount);
    Store32(frame.Address(28), 0);
    Store32(frame.Address(12), players);
    Store32(frame.Address(20), differenceAt);
    if (!True(Call(ctx, base, teams_make, teamCount, 0u, teamSize, mostFreePlaces, 1u, 0u, 0u, 0u)))
        return 0;
    // The difference may only be as large as the places that stay free anyway, and a few more
    const uint32_t freePlaces = teamCount * teamSize - playerCount, tooMany = Load32(differenceAt) - freePlaces;
    return int32_t(int32_t(tooMany) <= 0 ? 0 : tooMany) > int32_t(mostFreePlaces) ? 0 : 1;
})

// Puts groups of players into teams: each group stays together, and the teams get as equal as possible.
//   In:  r3 teamCount
//        r4 fewestInTeam
//        r5 teamSize
//        r6 maxDifference
//        r7 keepsGroups: (bool) players who came together stay together
//        r8 isShuffled: (bool) by chance
//        r9 mustBeEven: (bool) all teams need the same number of players
//        r10 bySkill: (bool) look at how good the players are
//        on the stack: (84) how many players, (92) the players, 12 bytes for each: {their group, .., their skill}, (100) the difference between the
//        largest and the smallest team goes here, (108) which team each player is in goes here, 4 bytes for each; both can be 0
//   Out: r3 = 1 if it worked
H3_REPLACE_INT(82441C00, teams_make, {
    constexpr uint32_t kPartyEntryClear = 0x82440990, kGroupSize = 204, kTeamSize = 3472;
    const uint32_t home = ctx.r1.u32;
    const uint32_t playerCount = Load32(home + 84), players = Load32(home + 92), differenceAt = Load32(home + 100), teamsAt = Load32(home + 108);
    const uint32_t bySkill = ctx.r10.u32, mustBeEven = ctx.r9.u32, isShuffled = ctx.r8.u32, keepsGroups = ctx.r7.u32,
        maxDifference = ctx.r6.u32, teamSize = ctx.r5.u32, fewestInTeam = ctx.r4.u32, teamCount = ctx.r3.u32;
    GuestFrame frame(ctx, base, 62432);
    // 16 groups: {the number, +4 how many players, +8 their skill together, +12 the players}. At first they are empty
    const uint32_t groups = frame.Address(32);
    for (uint32_t number = 0; number < 16; ++number)
    {
        const uint32_t group = groups + number * kGroupSize;
        Call(ctx, base, array_construct, group + 12, 12u, 16u, kPartyEntryClear);
        Store32(group + 4, 0);
        Store32(group + 8, 0);
        Store32(group, kNone);
    }
    // All groups that must be put into teams, in the same form as a team; and the answer: {whether it is possible, +4 how many teams, +8 the teams}
    const uint32_t allGroups = frame.Address(3296), answer = frame.Address(6768), teams = answer + 8;
    Call(ctx, base, team_clear, allGroups);
    for (uint32_t number = 0; number < 16; ++number)
        Call(ctx, base, team_clear, teams + number * kTeamSize);
    Store32(answer + 4, 0);
    Store8(answer, 0);
    // Each player goes into their group: {?, +4 their skill, +8 which player}
    for (uint32_t player = 0; int32_t(player) < int32_t(playerCount); ++player)
    {
        const uint32_t from = players + player * 12, entry = frame.Address(16);
        Store32(entry + 8, player);
        Store32(entry + 4, Load32(from + 8));
        Store32(entry, Load32(from + 4));
        Call(ctx, base, team_add_player, groups + Load32(from) * kGroupSize, entry);
    }
    for (uint32_t number = 0; number < 16; ++number)
    {
        const uint32_t group = groups + number * kGroupSize;
        if (int32_t(Load32(group + 4)) > 0)
        {
            Store32(group, number);
            Call(ctx, base, team_add_party, allGroups, group);
        }
    }
    // The search itself. (The last two arguments go along on the stack)
    Store8(frame.Address(15), bySkill);
    Store8(frame.Address(7), mustBeEven);
    if (!True(Call(ctx, base, teams_fill, answer, allGroups, teamCount, fewestInTeam, teamSize, maxDifference, keepsGroups, isShuffled)))
        return 0;
    // Tell which team each player is in: {.., +3272 how many players, .., +3288 the players, 12 bytes for each}
    if (teamsAt != 0)
    {
        const uint32_t teamsMade = Load32(answer + 4);
        for (uint32_t number = 0; int32_t(number) < int32_t(teamsMade); ++number)
        {
            const uint32_t team = teams + number * kTeamSize, count = Load32(team + 3272);
            for (uint32_t index = 0; int32_t(index) < int32_t(count); ++index)
                Store32(teamsAt + Load32(team + 3288 + index * 12) * 4, number);
        }
    }
    if (differenceAt != 0)
        Store32(differenceAt, Call(ctx, base, teams_get_largest_size_difference, answer + 4));
    return 1;
})

// A console that the host has already let in connects to this one: accepts it, or tells it why not.
//   In:  r3 session
//        r4 address
//        r5 message: +16 the number of the attempt
H3_REPLACE_INT(82442760, session_message_peer_connect, {
    const uint32_t message = ctx.r5.u32, address = ctx.r4.u32, session = ctx.r3.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 64);
    const uint32_t members = session + 32;
    const uint32_t console = Call(ctx, base, session_find_console_by_address, members, address);
    // Tells it why it can't come: {the number of the session (8 bytes), the reason}
    const auto Refuse = [&](uint32_t reason) {
        constexpr uint32_t kConnectRefuse = 11;
        const uint32_t answer = frame.Address(0), systemSession = Load32(session + 426736);
        Store32(answer, 0);
        Store32(answer + 4, 0);
        Store32(answer + 8, 0);
        Call(ctx, base, system_session_get_id, systemSession, answer);
        const uint32_t messages = Load32(session + 4);
        Store32(answer + 8, reason);
        return Call(ctx, base, view_add_message, messages, address, kConnectRefuse, 12u, answer);
    };
    const uint32_t isHost = Call(ctx, base, session_is_host, session);
    if (!True(isHost))
        return Refuse(4);
    // It is this console itself
    if (console == Load32(session + 19092))
        return Refuse(11);
    // The host hasn't told anything about it
    if (console == kNone)
        return Refuse(17);
    // It is awaited (state 2) with this very attempt: from now on it is connected (4). Tell it so
    const uint32_t consoleData = members + console * 280, connectionAt = members + 19072 + console * 12;
    if (Load64(consoleData + 288) != Load64(message + 16) || Load32(consoleData + 76) != 2 || Load32(connectionAt) == kNone)
        return isHost;
    Store32(consoleData + 76, 4);
    Store32(session + 40, Load32(session + 40) + 1);
    Store32(session + 19096, Load32(session + 19096) + 1);
    return Call(ctx, base, connection_answer, Load32(session + 8), 0u, Load32(connectionAt));
})

// Two consoles find out how far their clocks are apart. A member of a session asks the host; the host sends the message back, and then the
// member knows it. This handles both, the question and the answer.
//   In:  r3 the session
//        r4 address: who has sent the message
//        r5 message: {the session, +8 when it was asked, +12 when the answer came back, +16 when the question came to the host, +20 when
//                    the host has answered, +24 0 the question, 1 the answer}
//   Out: r3 = 1 if the message was right
H3_REPLACE_INT(82442888, session_message_time_synchronize, {
    constexpr uint32_t kState = 424440, kJoins = 2, kFirstOpen = 4, kLastOpen = 9;                   // of the session
    constexpr uint32_t kOwnConsole = 19092, kLastNews = 426716, kKnowsClock = 426724, kClockDifference = 426728;
    constexpr uint32_t kAskedAt = 8, kCameBackAt = 12, kReachedHostAt = 16, kAnsweredAt = 20, kIsAnswer = 24;  // of the message
    constexpr uint32_t kMessageKind = 25, kMessageSize = 28;
    const uint32_t session = ctx.r3.u32, address = ctx.r4.u32, message = ctx.r5.u32;
    GuestFrame frame(ctx, base, 80);
    const uint32_t state = Load32(session + kState), members = session + 32;
    if ((state < kFirstOpen || state > kLastOpen) && state != kJoins)
        return 0;
    if (True(Call(ctx, base, session_is_host, session)))
    {
        // The host: is it a question of another member?
        const uint32_t console = Call(ctx, base, session_find_console_by_address, members, address);
        if (console == kNone || console == Load32(session + kOwnConsole) || Load32(message + kIsAnswer) != 0)
            return 0;
        if (True(Call(ctx, base, session_is_leaving, session)))
            return 0;
        // Send it back. The time of the answer is put in when the packet is written
        const uint32_t answer = frame.Address(0);
        Copy(answer, message, kMessageSize);
        Store32(answer + kIsAnswer, 1);
        Call(ctx, base, view_add_message, Load32(session + 4), address, kMessageKind, kMessageSize, answer);
        return 1;
    }
    // The answer must come from the host
    if (!True(Call(ctx, base, session_address_is_host, members, address)) || Load32(message + kIsAnswer) != 1)
        return 0;
    // Both ways, there and back, show the difference of the clocks, once with the time on the way added and once with it taken away.
    // So the time on the way is no longer in the middle of the two
    const uint32_t wayThere = Load32(message + kReachedHostAt) - Load32(message + kAskedAt);
    const uint32_t wayBack = Load32(message + kAnsweredAt) - Load32(message + kCameBackAt);
    Store8(session + kKnowsClock, 1);
    Store32(session + kClockDifference, uint32_t(int32_t(wayThere + wayBack) / 2));
    Store32(session + kLastNews, Now(ctx, base));
    return 1;
})

// Another console asks the host whether one of its players may join. Puts the player into the row of those who wait, or answers why not.
//   In:  r3 the session
//        r4 channel: the connection on which the message came
//        r5 message: {the session, +8 the controller, +12 the player (8 bytes), +20 the number of the user at that console, +24 that of
//                    the controller, +32 how they look, .., +105 (byte) somebody has invited them, .., +112 (byte) they may see what other
//                    players have made, .., +232 their settings for voices}
//   Out: r3 = 1 if the message was right, also if the answer is no
H3_REPLACE_INT(824440D0, session_message_player_add, {
    constexpr uint32_t kState = 424440, kFirstOpen = 4, kLastOpen = 9, kOwnConsole = 19092, kSystemSession = 426736;  // of the session
    constexpr uint32_t kConnections = 19104, kConnectionSize = 12;                                    // for each console of the session
    constexpr uint32_t kRefusal = 31, kRefusalSize = 24;                                              // the message that says no
    const uint32_t session = ctx.r3.u32, channel = ctx.r4.u32, message = ctx.r5.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 96);
    // Only the host of an open session can say so
    const uint32_t state = Load32(session + kState), members = session + 32;
    if (state < kFirstOpen || state > kLastOpen || !True(Call(ctx, base, session_is_host, session)))
        return 0;
    // Does the message come from another console of the session?
    const uint32_t connection = Call(ctx, base, connections_find_by_channel, Load32(session + 8), Load32(session + 16), channel);
    const uint32_t console = Call(ctx, base, session_find_peer_of, members, connection);
    if (console == kNone || console == Load32(session + kOwnConsole))
        return 0;
    // This byte on the stack is an argument: a player who comes later counts as a guest
    Store8(frame.Address(7), 1);
    const uint32_t player = message + 12;
    const uint32_t reason = Call(ctx, base, session_test_player_request, session, player, console, Load32(message + 8), 0u, Load8(message + 105),
        Load8(message + 112));
    if (reason == 0)
    {
        // They may
        Call(ctx, base, session_row_add, members, player, console, Load32(message + 8), Load32(message + 20), Load32(message + 24), message + 32,
            Load32(message + 232));
        return 1;
    }
    // They may not. The answer: {the session, +8 the player, +16 the controller, +20 the reason}
    const uint32_t answer = frame.Address(16);
    SetToZero(answer, kRefusalSize);
    Call(ctx, base, system_session_get_id, Load32(session + kSystemSession), answer);
    Store64(answer + 8, Load64(player));
    Store32(answer + 16, Load32(message + 8));
    Store32(answer + 20, reason);
    if (const uint32_t way = Load32(session + kConnections + console * kConnectionSize); way != kNone)
        Call(ctx, base, connection_send, Load32(session + 8), Load32(session + 16), way, 0u, kRefusal, kRefusalSize, answer);
    return 1;
})

// Packs which film the group watches, for the other consoles.
//   In:  r3 stream: where it is written, bit by bit
//        r4 the film: {how far it is chosen, +4 the campaign, or -1, +8 the level, +12 a number up to 3, +16 the path of its file
//                 (letters of 8 bits), +272 its name (letters of 16 bits), +528 whose film it is, or -1, +532 how long it is}
//   Out: r3 = the stream
// (name unconfirmed)
H3_REPLACE_INT(824446E0, session_value_film_write, {
    const uint32_t film = ctx.r4.u32, stream = ctx.r3.u32;
    GuestFrame frame(ctx, base, 32);
    // Each number with as many bits as it needs
    Write(ctx, base, stream, Load32(film), 4);
    Write(ctx, base, stream, Load32(film + 4), 32);
    Write(ctx, base, stream, Load32(film + 8), 32);
    Write(ctx, base, stream, Load32(film + 12), 2);
    WriteText<1>(ctx, base, stream, film + 16, 256);
    WriteText<2>(ctx, base, stream, film + 272, 128);
    // -1 (nobody's) becomes 0
    Write(ctx, base, stream, Load32(film + 528) + 1, 3);
    Write(ctx, base, stream, Load32(film + 532), 32);
    return stream;
})

// Begins a request to the server, if it hasn't begun yet.
//   In:  r3 request
//        r4 systemSession
//        r6 kindOfRequest
//   Out: r3 = 1 if it is under way
// (name unconfirmed)
H3_REPLACE_INT(824461B0, web_request_begin, {
    const uint32_t request = ctx.r3.u32, systemSession = ctx.r4.u32, kindOfRequest = ctx.r6.u32;
    const uint64_t playerId = ctx.r5.u64;
    GuestFrame frame(ctx, base, 32);
    if (Load16(request + 10) != 0)
        return 0;
    const uint32_t state = Load16(request + 8);
    Store32(request + 16, systemSession);
    Store64(request + 24, playerId);
    Store16(request + 6, kindOfRequest);
    const uint32_t mustWait = state == 0 || (uint32_t(Load16(request + 4)) & 2) == 0 ? 0u : 1u;
    // Is it time for it?
    if (True(mustWait) && (uint32_t(Load16(request + 4)) & 8) == 0)
        return 1;
    // On the list of what is read from the server
    const uint32_t download = Call(ctx, base, web_request_add_download, request, Load32(request + 36), Load32(request + 40));
    Store32(request + 32, download);
    if (download == kNone)
        return 0;
    const uint32_t stateNow = Load16(request + 8);
    Store16(request + 10, 1);
    if (stateNow != 4)
        Store16(request + 4, uint32_t(Load16(request + 4)) & 0xFFFD);
    return 1;
})
