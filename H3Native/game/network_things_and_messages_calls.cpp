// Functions for games over the network: reading the answers of web servers and of the statistics service, and the things that all
// consoles share (places, speeds, health and other values of objects are sent around and taken over).
//
// They call other functions of the game or change its memory, in the same order as the original.
// H3Native/README.md explains how to read these functions; names are guesses.

#include "game/game_state_layout.h"
#include "objects/call_helpers.h"
#include "replace.h"
#include "types/motor_names.h"
#include "types/shared_things_names.h"
#include "types/simulation_kinds.h"
#include "types/variables_levels.h"
#include "types/variables_network.h"
#include "types/variables_objects.h"

#include <bit>
#include <cmath>
#include <cstdint>

namespace simulation = h3::native::simulation;  // how this console works together with others

// The bits of a fraction as a whole number, as it lies in memory
static uint32_t RealAsWord(double number) { return std::bit_cast<uint32_t>(float(number)); }

H3_GAME_FUNCTION(820807A0, game_is_playback);
H3_GAME_FUNCTION(82081FF0, csstrstr);
H3_GAME_FUNCTION(82082070, csstrncpy);
H3_GAME_FUNCTION(82087AF0, tag_get);
H3_GAME_FUNCTION(8209A080, object_get_origin);
H3_GAME_FUNCTION(8209CB80, object_get_velocities);
H3_GAME_FUNCTION(8209D1A0, matrix4x3_multiply);
H3_GAME_FUNCTION(820A15C0, multiplayer_object_get_owner_player);
H3_GAME_FUNCTION(820A1B48, object_get_orientation);
H3_GAME_FUNCTION(820A1CB8, vehicle_passenger_iterator_new);
H3_GAME_FUNCTION(820A1D78, object_passenger_iterator_next);
H3_GAME_FUNCTION(820A2B80, real_quantize);
H3_GAME_FUNCTION(820A31C8, real_dequantize);
H3_GAME_FUNCTION(820AC748, object_try_and_get_and_verify_type);
H3_GAME_FUNCTION(820AC7C0, datum_try_and_get);
H3_GAME_FUNCTION(820ADE58, matrix4x3_transform_point);
H3_GAME_FUNCTION(820C9180, object_get_world_matrix);
H3_GAME_FUNCTION(820DB610, matrix3x3_to_quaternion);
H3_GAME_FUNCTION(820E2B70, object_set_velocities_and_wake);
H3_GAME_FUNCTION(820E2F78, object_set_fixed_in_physics);
H3_GAME_FUNCTION(820E83C0, vector3d_clamp_length);
H3_GAME_FUNCTION(820E8F00, unit_state_ask_at_28);
H3_GAME_FUNCTION(820F07D0, matrix4x3_from_forward_and_up);
H3_GAME_FUNCTION(820F25A0, matrix4x3_inverse);
H3_GAME_FUNCTION(820F26B0, quaternion_get_axis_angle);
H3_GAME_FUNCTION(820F58A8, sorted_list_find);
H3_GAME_FUNCTION(820FC560, object_delete);
H3_GAME_FUNCTION(82110A98, objects_detach);
H3_GAME_FUNCTION(82112918, objects_collect_garbage_now);
H3_GAME_FUNCTION(8212B7D0, vectors_are_perpendicular_units);
H3_GAME_FUNCTION(821858B8, text_print_limited);
H3_GAME_FUNCTION(8219D2E8, angles_to_forward_and_up);
H3_GAME_FUNCTION(821CE398, map_placement_construct);
H3_GAME_FUNCTION(821CE478, multiplayer_object_note_in_map);
H3_GAME_FUNCTION(821D1AB0, map_variant_remove_object);
H3_GAME_FUNCTION(821D20B8, map_variant_get_object);
H3_GAME_FUNCTION(821D2758, map_variant_set_entry);
H3_GAME_FUNCTION(821D44E0, object_set_multiplayer_settings);
H3_GAME_FUNCTION(821E0818, player_belongs_to_this_console);
H3_GAME_FUNCTION(82205AF8, vector3d_is_finite);
H3_GAME_FUNCTION(82220790, bitstream_write_vector);
H3_GAME_FUNCTION(82220B48, bits_read_speed);
H3_GAME_FUNCTION(82220C70, bits_read_axes);
H3_GAME_FUNCTION(82220D10, fractions_are_same_when_packed);
H3_GAME_FUNCTION(82220E68, velocities_are_same_when_packed);
H3_GAME_FUNCTION(82221030, axes_are_same_when_packed);
H3_GAME_FUNCTION(82221398, bitstream_write_bool);
H3_GAME_FUNCTION(82221480, bitstream_write_bits);
H3_GAME_FUNCTION(82221648, bitstream_read_bool);
H3_GAME_FUNCTION(82221768, bitstream_read_bits);
H3_GAME_FUNCTION(8226D358, forge_set_movable);
H3_GAME_FUNCTION(82318A80, object_move_and_tell);
H3_GAME_FUNCTION(82318B88, object_set_scale);
H3_GAME_FUNCTION(82318F30, object_description_begin);
H3_GAME_FUNCTION(823195B0, object_new);
H3_GAME_FUNCTION(8231AE90, object_attach_to_marker);
H3_GAME_FUNCTION(8231B370, object_attach_to_bone);
H3_GAME_FUNCTION(8231C1B0, object_change_regions);
H3_GAME_FUNCTION(8231C9E8, object_set_208_and_tell);
H3_GAME_FUNCTION(8231CAC0, object_parts_end_drawing);
H3_GAME_FUNCTION(8231FDA0, placed_object_make);
H3_GAME_FUNCTION(82327838, unit_plays_animation_79_or_80);
H3_GAME_FUNCTION(82327BB0, unit_find_driver_and_gunner);
H3_GAME_FUNCTION(82336708, object_set_shield_broken);
H3_GAME_FUNCTION(8233CE18, object_break_off_parts);
H3_GAME_FUNCTION(8233D2A8, object_kill_at_once);
H3_GAME_FUNCTION(8233E620, motor_submit_task);
H3_GAME_FUNCTION(8239F260, simulation_kind_has_things);
H3_GAME_FUNCTION(823A94C8, object_player_is_here_on_client);
H3_GAME_FUNCTION(823ACC08, object_correction_forget_position);
H3_GAME_FUNCTION(823ACCA8, object_correction_begin);
H3_GAME_FUNCTION(823ACD80, object_correction_get);
H3_GAME_FUNCTION(823ACFF8, object_correction_set);
H3_GAME_FUNCTION(823ADDB0, bitstream_read_point);
H3_GAME_FUNCTION(823ADE48, place_is_same_when_packed);
H3_GAME_FUNCTION(823ADFF0, bitstream_read_point_in_fixed_box);
H3_GAME_FUNCTION(823AEE70, level_get_box);
H3_GAME_FUNCTION(823AF138, simulation_entity_get_object);
H3_GAME_FUNCTION(823B6E28, network_memory_free);
H3_GAME_FUNCTION(823C0018, simulation_queue_add);
H3_GAME_FUNCTION(823D2050, shared_thing_tell_change);
H3_GAME_FUNCTION(823D5920, match_watcher_find_console);
H3_GAME_FUNCTION(82409410, text_begins_with);
H3_GAME_FUNCTION(824094C0, text_get_short_length);
H3_GAME_FUNCTION(8240A448, shared_thing_free);
H3_GAME_FUNCTION(8240A970, objects_get_shared_things);
H3_GAME_FUNCTION(8240AAC0, object_get_own_shared_thing);
H3_GAME_FUNCTION(8240ABB8, object_get_foreign_shared_thing);
H3_GAME_FUNCTION(8240DB30, shared_object_place_by_map);
H3_GAME_FUNCTION(8240DC30, shared_object_fix_to_vehicle);
H3_GAME_FUNCTION(8240DE30, object_get_correction);
H3_GAME_FUNCTION(8240E340, object_apply_motion);
H3_GAME_FUNCTION(8240E770, shared_thing_get_worth_near_players);
H3_GAME_FUNCTION(8240EB58, tag_write_to_message);
H3_GAME_FUNCTION(8240EBD8, tag_read_from_message);
H3_GAME_FUNCTION(8240EC70, unit_ignores_motion_from_others);
H3_GAME_FUNCTION(8240ED08, object_apply_motion_at_once);
H3_GAME_FUNCTION(8240F0E0, object_get_correcting_speeds);
H3_GAME_FUNCTION(8240F690, player_input_is_valid);
H3_GAME_FUNCTION(8240F9A8, player_target_write);
H3_GAME_FUNCTION(8240FB00, player_target_read);
H3_GAME_FUNCTION(824165D8, thing_list_make);
H3_GAME_FUNCTION(8241C560, event_make);
H3_GAME_FUNCTION(8241C970, event_happened);
H3_GAME_FUNCTION(8241CDD8, thing_block_make_new);
H3_GAME_FUNCTION(8241D080, thing_block_make_change);
H3_GAME_FUNCTION(8241D198, simulation_queue_add_thing_end);
H3_GAME_FUNCTION(82446698, shared_thing_get_making_worth);
H3_GAME_FUNCTION(8257EAD8, heap_get_or_make_room);
H3_GAME_FUNCTION(8258E090, memory_copy);
H3_GAME_FUNCTION(8258E518, memory_copy_words);
H3_GAME_FUNCTION(8258E5C0, memory_fill);  // memset
H3_GAME_FUNCTION(82591BA8, game_atoi);

namespace
{
    using namespace h3::native::objects::call_helpers;
    namespace motor_tasks = h3::native::motor_tasks;
    using namespace h3::native::vars;
    namespace objects = h3::native::objects;
    namespace tls = h3::native::game::tls;  // the list of each thread: where the parts of the game's state are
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

    // Where the addresses of some of the game's tables are in the thread's list

    namespace shared_events = h3::native::shared_events;

    // Places in the game's memory
    // for each of the 99 tables, how many columns it has (-8 its number, -4 the columns)
    constexpr uint32_t kStatsColumnCounts = 0x82025FE0;
    constexpr uint32_t kForwardX = 0x8203AACC;  // the direction forward, 1, 0, 0
    constexpr uint32_t kUpX = 0x8203AAE4;  // the direction up, 0, 0, 1
    constexpr uint32_t kLineEnd = 0x8203B544;  // the two letters at the end of a line
    constexpr uint32_t kHttpAnswer = 0x82047148;
    constexpr uint32_t kContentLength = 0x82047160;
    constexpr uint32_t kStatsTables = 0x8273A308;  // the service's number for each of our 99 tables of statistics
}

// Turns the answer of the statistics service into our own form: our numbers for the tables and the columns.
//   In:  r3 user: which of the four questions
//        r4 answerTables: 51,240 bytes, filled in here: +0 how many tables, then 12,808 bytes for each of up to four
//   Out: r3 = 1 if the answer was good
// (name unconfirmed)
H3_REPLACE_INT(82408530, stats_query_take_answer, {
    constexpr uint32_t kMostTables = 4, kMostRows = 16, kMostColumns = 32, kKnownTables = 99;
    constexpr uint32_t kTableBytes = 12808, kRowBytes = 800, kColumnBytes = 24;                   // in our form
    constexpr uint32_t kServiceTableBytes = 16, kServiceRowBytes = 48, kServiceColumnBytes = 24;  // in that of the service
    const uint32_t user = ctx.r3.u32, answer = ctx.r4.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 144);

    // Our number for a table of the service, or kNone
    const auto FindTable = [](uint32_t serviceNumber) {
        for (uint32_t i = 0; i < kKnownTables; ++i)
            if (Load32(kStatsTables + i * 4) == serviceNumber)
                return i;
        return kNone;
    };
    // Our number for a column, or kNone. For each table we know {its number, +4 its columns {number (2 bytes), .., +4 ours}, +8 how many}.
    // If a table stands there several times, the last one counts
    const auto FindColumn = [](uint32_t serviceTable, uint32_t serviceColumn) {
        uint32_t found = kNone;
        for (uint32_t i = 0; i < kKnownTables; ++i)
        {
            const uint32_t known = kStatsColumnCounts - 8 + i * 12, columns = Load32(known + 4), count = Load32(known + 8);
            if (Load32(known) != serviceTable)
                continue;
            for (uint32_t k = 0; int32_t(k) < int32_t(count); ++k)
                if (Load16(columns + k * 8) == serviceColumn)
                {
                    found = Load32(columns + k * 8 + 4);
                    break;
                }
        }
        return found;
    };

    Call(ctx, base, memory_fill, answer, 0u, 0xC828u);
    const uint32_t query = Load32(kStatisticsQueries + user * 4), tableCount = Load32(query + 8);
    if (tableCount > kMostTables)
        return 0;
    Store32(answer, tableCount);
    for (uint32_t t = 0; t < tableCount; ++t)
    {
        // Each table: {our number, +4 how many rows, +8 the rows, one for each player}
        const uint32_t from = Load32(query + 12) + t * kServiceTableBytes, to = answer + 8 + t * kTableBytes;
        const uint32_t serviceNumber = Load32(from), rowCount = Load32(from + 8);
        if (rowCount > kMostRows)
            return 0;
        Store32(to, FindTable(serviceNumber));
        Store32(to + 4, rowCount);
        for (uint32_t r = 0; r < rowCount; ++r)
        {
            // Each row: {the account, +8 the player's name (16 letters), +24 how many columns, +32 the columns}
            const uint32_t rowFrom = Load32(from + 12) + r * kServiceRowBytes, rowTo = to + 8 + r * kRowBytes;
            const uint32_t columnCount = Load32(rowFrom + 40);
            if (columnCount > kMostColumns)
                return 0;
            Store64(rowTo, Load64(rowFrom));
            Call(ctx, base, csstrncpy, rowTo + 8, rowFrom + 24, 16u);
            Store8(rowTo + 23, 0);
            Store32(rowTo + 24, columnCount);
            for (uint32_t c = 0; c < columnCount; ++c)
            {
                // Each column: {our number, +8 the value, 16 bytes}
                const uint32_t columnFrom = Load32(rowFrom + 44) + c * kServiceColumnBytes, columnTo = rowTo + 32 + c * kColumnBytes;
                Store32(columnTo, FindColumn(serviceNumber, Load16(columnFrom)));
                Store64(columnTo + 8, Load64(columnFrom + 8));
                Store64(columnTo + 16, Load64(columnFrom + 16));
            }
        }
    }
    return 1;
})

// Reads the head of a web server's answer: the status, and how long the head and the rest are.
//   In:  r4 bytes: the bytes that came in
//        r5 count: how many
//        r6 isGoodAt: (byte) gets 1 if the whole head is there
//        r7 headSizeAt: gets the length of the head, or kNone
//        r8 statusAt: gets the server's status, such as 200 or 404
//        r9 bodySizeAt: gets the length of the rest, as the server says it, or kNone
//   Out: r3 = 1 or 0: 0 if the head has no length or the text is no answer at all
// (name unconfirmed)
H3_REPLACE_INT(824091A8, http_head_read, {
    constexpr uint32_t kTextHTTP11 = 0x82047154;
    constexpr uint32_t kMostBytes = 4096;
    constexpr int32_t kVersionLetters = 9;  // "HTTP/1.0 " or "HTTP/1.1 "; the status stands behind them
    const uint32_t bytes = ctx.r4.u32, count = ctx.r5.u32, isGoodAt = ctx.r6.u32, headSizeAt = ctx.r7.u32;
    const uint32_t statusAt = ctx.r8.u32, bodySizeAt = ctx.r9.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 8304);
    const uint32_t text = frame.Address(0), line = frame.Address(4096);
    // As a text, up to 4096 letters
    Store8(text, 0);
    const uint32_t room = count + 1 >= kMostBytes ? kMostBytes : count + 1;
    Call(ctx, base, csstrncpy, text, bytes, room);
    Store8(isGoodAt, 0);
    Store32(headSizeAt, kNone);
    Store8(text + room - 1, 0);
    Store32(bodySizeAt, kNone);

    const auto Length = [&] { return int32_t(Call(ctx, base, text_get_short_length, text)); };
    const auto BeginsWith = [&](uint32_t what, uint32_t words) { return True(Call(ctx, base, text_begins_with, what, words)); };
    // Where the line that begins at `from` ends, or kNone
    const auto FindLineEnd = [&](uint32_t from, int32_t length) {
        const uint32_t end = int32_t(from) < length ? Call(ctx, base, csstrstr, text + from, kLineEnd) : 0;
        return end != 0 ? end - text : kNone;
    };
    if (Length() <= kVersionLetters)
        return 1;
    if (!BeginsWith(text, kHttpAnswer) && !BeginsWith(text, kTextHTTP11))
        return 0;
    Store32(statusAt, Call(ctx, base, game_atoi, text + uint32_t(kVersionLetters)));

    // One line of the head after the other, from the second one on. Each ends with two letters (new line)
    uint32_t start = FindLineEnd(0, Length()) + 2;
    for (int32_t length = Length(); int32_t(start) < length; length = Length())
    {
        // An empty line: the head ends here
        const uint32_t end = FindLineEnd(start, length), lineLength = end - start;
        if (lineLength == 0)
        {
            Store32(headSizeAt, end + 2);
            break;
        }
        // Take out this line, up to 4096 letters. The only one that matters is the one with the length: "Content-Length: "
        Store8(line, 0);
        if (int32_t(start) >= 0 && int32_t(lineLength) > 0 && int32_t(lineLength + start) <= Length())
        {
            const uint32_t lineRoom = int32_t(lineLength + 1) > int32_t(kMostBytes) ? kMostBytes : lineLength + 1;
            Call(ctx, base, csstrncpy, line, text + start, lineRoom);
            Store8(line + lineRoom - 1, 0);
            if (BeginsWith(line, kContentLength))
            {
                uint32_t wordLetters = 0;
                while (Load8(kContentLength + wordLetters) != 0)
                    ++wordLetters;
                Store32(bodySizeAt, Call(ctx, base, game_atoi, line + wordLetters));
            }
        }
        start = end + 2;
    }
    // The head isn't complete yet
    if (int32_t(Load32(headSizeAt)) <= 0)
        return 1;
    // Without a length the answer can't be used
    if (int32_t(Load32(bodySizeAt)) < 0)
        return 0;
    Store8(isGoodAt, 1);
    return 1;
})

// Frees everything that is known about shared things. All 1024 entries are empty then.
//   In:  r3 things: the shared things; +0 they were used before, +16 entries of 40 bytes
// (name unconfirmed)
H3_REPLACE_INT(82409530, shared_things_reset, {
    const uint32_t things = ctx.r3.u32;
    GuestFrame frame(ctx, base, 48);
    const uint32_t entries = things + 16;
    Store8(things + 1, 1);
    // For the first time: all bytes to 0
    if (Load8(things) == 0)
        Call(ctx, base, memory_fill, entries, 0u, 0xA000u);
    // Then one entry after the other, 40 bytes each {what is shared, or none, +4 ..}
    for (uint32_t i = 0; i < 1024; ++i)
    {
        const uint32_t entry = entries + i * 40;
        if (Load8(things) == 0)
        {
            Store32(entry, kNone);
            Store32(entry + 4, kNone);
        }
        else if (Load32(entry) != kNone)
            Call(ctx, base, shared_thing_free, things, Load32(entry));
    }
    Store8(things + 1, 0);
    return ctx.r3.u32;
})

// Makes a new shared thing of a certain kind, with memory for what never changes about it (its description) and what changes (its
// state).
//   In:  r3 things: the shared things
//        r4 kind: which kind
//   Out: r3 = the number of the thing, or -1 without memory
// (name unconfirmed)
H3_REPLACE_INT(824096B8, shared_thing_make, {
    const uint32_t things = ctx.r3.u32, kind = ctx.r4.u32;
    GuestFrame frame(ctx, base, 96);
    // Memory of the network that is empty at first, or 0
    const auto GetMemory = [&](uint32_t bytes) {
        const uint32_t memory = Call(ctx, base, heap_get_or_make_room, Load32(kNetworkHeap), bytes);
        if (memory != 0)
            Call(ctx, base, memory_fill, memory, 0u, bytes);
        return memory;
    };
    // The functions of this kind: the one at +12 tells how large a description is, that at +8 the same for a state
    const auto Functions = [&] { return Load32(Load32(things + 12) + kind * 4 + 4); };
    const uint32_t descriptionSize = CallMethod(ctx, base, Functions(), 12);
    // Not every kind has a description
    const bool hasDescription = int32_t(descriptionSize) > 0;
    const uint32_t description = hasDescription ? GetMemory(descriptionSize) : 0;
    uint32_t state = 0, thing = kNone;
    if (!hasDescription || description != 0)
    {
        const uint32_t stateSize = CallMethod(ctx, base, Functions(), 8);
        state = GetMemory(stateSize);
        // A free number
        if (state != 0)
            thing = Call(ctx, base, thing_list_make, Load32(things + 8));
        if (thing != kNone)
        {
            // 40 bytes for each thing {its number, +4 its kind, +8 (byte) somebody was told about it, +9 (byte), +12, +16, +20 (nobody has got it
            // yet), +24 the description: its size and where, +32 the state: its size and where}
            const uint32_t entry = things + 16 + (thing & 0x3FF) * 40;
            Store32(entry, thing);
            Store32(entry + 4, kind);
            Store8(entry + 8, 0);
            Store32(entry + 12, kNone);
            Store32(entry + 16, 0);
            Store32(entry + 20, 0);
            Store8(entry + 9, 0);
            Store32(entry + 24, descriptionSize);
            Store32(entry + 28, description);
            Store32(entry + 32, stateSize);
            Store32(entry + 36, state);
            return thing;
        }
    }
    // It didn't work: give the memory back
    if (description != 0)
        Call(ctx, base, network_memory_free, description);
    if (state != 0)
        Call(ctx, base, network_memory_free, state);
    return thing;
})

// Notes that something about a shared thing has changed, so that the other consoles are told about it.
//   In:  r3 things: the shared things {.., +12 the kinds with their functions, from +16 on 40 bytes for each thing: +0 its handle, +4 its kind,
//        +8 (byte) ready, +12 what stands for it in the game, +16 what has changed (one bit for each value), +20 what must be told at once}
//        r4 thing: its handle
//        r5 changes: what has changed, one bit for each value
//        r6 isUrgent: 1 if the others must be told at once
// (name unconfirmed)
H3_REPLACE_INT(824098F0, shared_thing_note_change, {
    const uint32_t things = ctx.r3.u32, thing = ctx.r4.u32, changes = ctx.r5.u32, isUrgent = ctx.r6.u32;
    GuestFrame frame(ctx, base, 32);
    // The lower 10 bits of a handle are the place in the list
    const uint32_t offset = (thing & 0x3FF) * 40;
    const uint32_t row = offset + things;
    const uint32_t functions = Load32(((Load32(row + 20) + 1) << 2) + Load32(things + 12));
    // The functions of its kind may add something
    const uint32_t leftover = CallMethod(ctx, base, functions, 32, Load32(row + 28));
    // Until it is sent, the changes are collected
    Store32(row + 32, Load32(row + 32) | changes);
    if (!True(isUrgent))
        return leftover;
    Store32(row + 36, Load32(row + 36) | changes);
    return leftover;
})

// Tells how important it is to send the news about a thing to a certain console, and how many bits it takes.
//   In:  r3 things: the shared things (see shared_thing_note_change)
//        r4 thing: its handle
//        r5 changes: what has changed, one bit for each value
//        r6 view: what is known about the other console {.., +4 (byte) 1 if the thing must still be made there}
//        r7 priorityAt: gets the importance, 0 to 65536
//   Out: r3 = how many bits, or -1 if it isn't sent at all
// (name unconfirmed)
H3_REPLACE_INT(82409970, shared_thing_get_priority, {
    constexpr uint32_t kMostImportant = 0x82058620;  // 65536.0
    const uint32_t things = ctx.r3.u32, thing = ctx.r4.u32, changes = ctx.r5.u32, view = ctx.r6.u32, priorityAt = ctx.r7.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 80);
    // The lower 10 bits of a handle are the place in the list
    const uint32_t offset = (thing & 0x3FF) * 40;
    const uint32_t row = offset + things;
    const uint32_t functions = Load32(((Load32(row + 20) + 1) << 2) + Load32(things + 12));
    // It isn't there yet: may it be made?
    if (Load8(view + 4) != 0)
    {
        const uint32_t entry = row + 16;
        const uint32_t mayBeMade = CallMethod(ctx, base, functions, 24, entry);
        if (!True(mayBeMade))
        {
            Store32(priorityAt, 0);
            return kNone;
        }
    }
    const uint32_t sameEntry = row + 16;
    // Is there anything about it that this console needs?
    const uint32_t isWanted = CallMethod(ctx, base, functions, 36, sameEntry, view);
    if (!True(isWanted))
    {
        Store32(priorityAt, 0);
        return kNone;
    }
    // How near it is and so on
    Call(ctx, base, shared_thing_get_making_worth, sameEntry, view, 0u);
    const double importance = ctx.f1.f64;
    Store32(priorityAt, ToWhole(Single(importance * Real(kMostImportant))));
    // How many bits the description takes, if it must be made there
    const uint32_t makeBits = CallMethod(ctx, base, functions, 40, sameEntry, view);
    const uint32_t stateBits = CallMethod(ctx, base, functions, 20);
    // The bits for the values themselves
    if (stateBits == 0)
        return makeBits;
    const uint32_t functionList = Load32(functions);
    Store32(frame.Address(8), view);
    Store32(frame.Address(4), 0);
    const uint32_t getBits = Load32(functionList + 48);
    Store32(frame.Address(0), stateBits & changes);
    const uint32_t changeBits = CallIndirect(ctx, base, getBits, functions, sameEntry, frame.Address(0));
    return changeBits + makeBits + 1;
})

// Reads a new shared thing from a message: its kind, its description, and maybe its first values.
//   In:  r3 things: the shared things
//        r4 thing: its number
//        r5 kindAt: where the kind goes
//        r6 changesAt: where goes which values were in the message
//        r8 pieceCountAt: how many pieces of memory there are; the new ones are added
//        r9 pieces: the list of the pieces of memory, 8 bytes each: size, kind, address
//        r10 stream: the message
//   Out: r3 = 0 if it worked, 2 without memory, 3 if the message is bad
// (name unconfirmed)
H3_REPLACE_INT(82409C08, shared_thing_read_new, {
    const uint32_t things = ctx.r3.u32, thing = ctx.r4.u32, kindAt = ctx.r5.u32, changesAt = ctx.r6.u32, pieceCountAt = ctx.r8.u32,
                   pieces = ctx.r9.u32, stream = ctx.r10.u32;
    GuestFrame frame(ctx, base, 176);
    // The kind. The list of the kinds has one more word in front
    const uint32_t kind = Call(ctx, base, bitstream_read_bits, stream, 5u), functions = Load32(((kind + 1) << 2) + Load32(things + 12)),
                   changes = frame.Address(0);
    if (functions == 0)
        return 3;
    // How much memory does the kind need? Then get it, and four bytes for each of two checksums
    const uint32_t descriptionSize = CallMethod(ctx, base, functions, 12, 5u), stateSize = CallMethod(ctx, base, functions, 8);
    const auto Take = [&](uint32_t bytes) { return Call(ctx, base, heap_get_or_make_room, Load32(kNetworkHeap), bytes); };
    const uint32_t description = int32_t(descriptionSize) > 0 ? Take(descriptionSize) : 0, state = Take(stateSize);
    const uint32_t checksum = Take(4), otherChecksum = Take(4);
    const bool hasNoMemory = (int32_t(descriptionSize) > 0 && description == 0) || state == 0 || checksum == 0 || otherChecksum == 0;
    // Reads the thing, and tells whether it is good
    const auto Read = [&] {
        // The description, and with it the state at the beginning
        if (int32_t(descriptionSize) > 0)
            Call(ctx, base, memory_fill, description, 0u, descriptionSize);
        if (!True(CallMethod(ctx, base, functions, 56, descriptionSize, description, stream, 1u))
            || !True(CallMethod(ctx, base, functions, 80, descriptionSize, description, stateSize, state)))
            return false;
        // The first values
        const uint32_t possibleChanges = CallMethod(ctx, base, functions, 20);
        Store32(changes, 0);
        if (possibleChanges != 0 && True(Call(ctx, base, bitstream_read_bool, stream))
            && (!True(CallMethod(ctx, base, functions, 64, 1u, changes, stateSize, state, stream, 1u)) || (Load32(changes) & ~possibleChanges) != 0))
            return false;
        // Compare it with what this console knows
        const uint32_t streamState = Load32(stream + 16);
        Store32(frame.Address(16), thing);
        Store32(frame.Address(20), kind);
        Store32(frame.Address(24), descriptionSize);
        Store32(frame.Address(28), description);
        Store32(frame.Address(32), stateSize);
        Store32(frame.Address(36), state);
        return streamState == 4 || True(Call(ctx, base, thing_block_make_new, frame.Address(16), Load32(changes), otherChecksum, checksum));
    };
    if (!hasNoMemory && int32_t(descriptionSize) >= 0 && Read())
    {
        // All is well: hand over the four pieces of memory, 8 bytes each {how long it is, +2 what it is, +4 where}
        const uint32_t changed = Load32(changes), pieceCount = Load32(pieceCountAt);
        const auto SetPiece = [&](uint32_t which, uint32_t size, uint32_t what, uint32_t memory) {
            const uint32_t piece = pieces + (pieceCount + which) * 8;
            Store16(piece, size);
            Store16(piece + 2, what);
            Store32(piece + 4, memory);
        };
        Store32(kindAt, kind);
        Store32(changesAt, changed);
        // 14 the description, 15 the state, 12 and 11 the two checksums
        SetPiece(0, descriptionSize, 14, description);
        SetPiece(1, stateSize, 15, state);
        SetPiece(2, 4, 12, checksum);
        SetPiece(3, 4, 11, otherChecksum);
        Store32(pieceCountAt, pieceCount + 4);
        return 0;
    }
    // Something was bad: give the memory back
    for (const uint32_t memory : {description, state, checksum, otherChecksum})
        if (memory != 0)
            Call(ctx, base, network_memory_free, memory);
    return hasNoMemory ? 2 : 3;
})

// Enters a thing that another console has made: this console takes over the memory with its description and state, and lets the game make what
// belongs to it.
//   In:  r3 things: the shared things (see shared_thing_note_change)
//        r4 thing: its handle
//        r5 kind: its kind
//        r7 pieceCount: how many pieces of memory
//        r8 pieces: the list of the pieces, 8 bytes each {size, kind, +4 the address}: the description, the state, and two with 4 bytes: what
//        stands for the thing, and what the queue gets
// (name unconfirmed)
H3_REPLACE_INT(82409F80, shared_thing_take_new, {
    const uint32_t things = ctx.r3.u32, thing = ctx.r4.u32, kind = ctx.r5.u32, pieceCount = ctx.r7.u32, pieces = ctx.r8.u32;
    GuestFrame frame(ctx, base, 96);
    // The last two pieces only bring a number each: read them, and give their memory back at once
    const uint32_t partPiece = Load32(pieces + 20);
    const uint32_t blockPiece = Load32(pieces + 28);
    const uint32_t descriptionSize = SignedShort(pieces);
    const uint32_t stateSize = SignedShort(pieces + 8);
    const uint32_t description = Load32(pieces + 4);
    const uint32_t state = Load32(pieces + 12);
    const uint32_t block = Load32(blockPiece);
    const uint32_t part = Load32(partPiece);
    Call(ctx, base, network_memory_free, partPiece);
    Call(ctx, base, network_memory_free, Load32(pieces + 28));
    // The pieces belong to the thing now
    Call(ctx, base, memory_fill, pieces, 0u, pieceCount << 3);
    const uint32_t offset = (thing & 0x3FF) * 40;
    const uint32_t row = offset + things;
    Store8(row + 24, 0);
    Store32(row + 32, 0);
    Store32(row + 36, 0);
    Store8(row + 25, 0);
    // The entry
    Store32(row + 16, thing);
    Store32(row + 20, kind);
    Store32(row + 28, kNone);
    Store32(row + 40, descriptionSize);
    Store32(row + 44, description);
    Store32(row + 48, stateSize);
    Store32(row + 52, state);
    Store32(row + 28, part);
    // What stands for it in the game knows its handle, too
    Store32(TlsElement(ctx, tls::kNetworkEntities, part, 16) + 4, Load32(row + 16));
    const uint32_t world = Load32(kSimulationWorld);
    // In the queue it waits for the next step of the game, which makes the object
    Call(ctx, base, simulation_queue_add, world, block);
    Store8(row + 24, 1);
    return world;
})

// Reads new values of a shared thing from a message, into a copy of its state.
//   In:  r3 things: the shared things (see shared_thing_note_change)
//        r4 thing: its handle
//        r5 changesAt: gets which values were in the message
//        r7 pieceCountAt: how many pieces of memory there are; the new ones are added
//        r8 pieces: the list of the pieces of memory, 8 bytes each {size, kind, +4 the address}
//        r9 stream: the message {.., +16 its kind}
//   Out: r3 = 0 if it worked, 2 without memory, 3 if there is no such thing or the message is bad
// (name unconfirmed)
H3_REPLACE_INT(8240A078, shared_thing_read_change, {
    const uint32_t things = ctx.r3.u32, thing = ctx.r4.u32, changesAt = ctx.r5.u32, pieceCountAt = ctx.r7.u32, pieces = ctx.r8.u32,
                   stream = ctx.r9.u32;
    constexpr uint32_t kAllValues = 4;  // a kind of message
    GuestFrame frame(ctx, base, 144);
    // 40 bytes for each shared thing, from +16 on {its number, +4 its kind, .., +12 what stands for it in the game, .., +24 how large the description
    // is, +28 the description, +32 how large the state is, +36 the state}
    const uint32_t entry = things + 16 + (thing & 0x3FF) * 40;
    if (thing == kNone || Load32(entry) != thing || entry == 0)
        return 3;
    // The list of the kinds has one more word in front
    const uint32_t functions = Load32(((Load32(entry + 4) + 1) << 2) + Load32(things + 12)), changes = frame.Address(0);
    const auto Take = [&](uint32_t bytes) { return Call(ctx, base, heap_get_or_make_room, Load32(kNetworkHeap), bytes); };
    const uint32_t state = Take(Load32(entry + 32));
    bool isGood = state != 0;
    if (isGood)
    {
        // If all values come, the copy begins as a new state, otherwise as what is known now
        if (Load32(stream + 16) == kAllValues)
        {
            Call(ctx, base, memory_fill, state, 0u, Load32(entry + 32));
            isGood = True(CallMethod(ctx, base, functions, 80, Load32(entry + 24), Load32(entry + 28), Load32(entry + 32), state));
        }
        else
            Call(ctx, base, memory_copy, state, Load32(entry + 36), Load32(entry + 32));
    }
    // Four bytes in which the block for the queue is noted. (The original goes on without them, too)
    const uint32_t blockAt = Take(4);
    const bool hasNoMemory = state == 0 || blockAt == 0;
    bool isRead = true;
    if (isGood)
    {
        // Let the kind read what has changed
        Store32(changes, 0);
        isRead = True(CallMethod(ctx, base, functions, 64, 0u, changes, Load32(entry + 32), state, stream, 1u, 0u));
    }
    if (isGood && isRead)
    {
        // Put together all that is known about the thing after the change
        const uint32_t messageKind = Load32(stream + 16);
        Store32(frame.Address(16), thing);
        Store32(frame.Address(20), Load32(entry + 4));
        Store32(frame.Address(24), Load32(entry + 24));
        Store32(frame.Address(28), Load32(entry + 28));
        Store32(frame.Address(32), Load32(entry + 32));
        Store32(frame.Address(36), state);
        // Make the block with which the change comes into the stream of the match
        if (messageKind == kAllValues
            || True(Call(ctx, base, thing_block_make_change, frame.Address(16), Load32(entry + 12), Load32(changes), blockAt)))
        {
            // All is well: hand over two pieces of memory, 8 bytes each {how long it is, +2 what it is: 15 the state, 11 the block's place, +4 where}
            const uint32_t pieceCount = Load32(pieceCountAt), piece = pieces + pieceCount * 8;
            Store32(changesAt, Load32(changes));
            Store32(pieceCountAt, pieceCount + 2);
            Store16(piece, Load32(entry + 32));
            Store16(piece + 2, 15);
            Store32(piece + 4, state);
            Store16(piece + 8, 4);
            Store16(piece + 10, 11);
            Store32(piece + 12, blockAt);
            return 0;
        }
    }
    // Something was bad: give the memory back
    if (state != 0)
        Call(ctx, base, network_memory_free, state);
    if (blockAt != 0)
        Call(ctx, base, network_memory_free, blockAt);
    return isRead && hasNoMemory ? 2 : 3;
})

// Ends the link between a shared thing and what it stands for in the game.
//   In:  r3 things: the shared things (see shared_thing_note_change)
//        r4 thing: its handle
//        r5 reason: why, only handed on
// (name unconfirmed)
H3_REPLACE_INT(8240A2C8, shared_thing_end, {
    const uint32_t things = ctx.r3.u32, thing = ctx.r4.u32, reason = ctx.r5.u32;
    GuestFrame frame(ctx, base, 32);
    const uint32_t offset = (thing & 0x3FF) * 40;
    const uint32_t row = offset + things;
    const uint32_t part = Load32(row + 28);
    uint32_t answer = things;
    // Something in the game belongs to it
    if (part != kNone)
    {
        Store32(TlsElement(ctx, tls::kNetworkEntities, part, 16) + 4, kNone);
        answer = Call(ctx, base, simulation_queue_add_thing_end, row + 16, reason);
    }
    // The entry itself stays until all consoles know that it is gone (see shared_thing_free)
    Store32(row + 28, kNone);
    Store8(row + 24, 0);
    Store32(row + 32, 0);
    Store32(row + 36, 0);
    return answer;
})

// Tells which values of a shared thing are not as they were in the beginning.
//   In:  r3 things: the shared things
//        r4 thing: its number
//   Out: r3 = one bit for each value
// (name unconfirmed)
H3_REPLACE_INT(8240A358, shared_thing_get_all_changes, {
    const uint32_t things = ctx.r3.u32, thing = ctx.r4.u32;
    GuestFrame frame(ctx, base, 1072);
    // 40 bytes for each shared thing, from +16 on {its number, +4 its kind, .., +24 how large the description is, +28 the description, +32 how large
    // the state is, +36 the state}. The list of the kinds has one more word in front
    const uint32_t entry = things + 16 + (thing & 0x3FF) * 40, functions = Load32(((Load32(entry + 4) + 1) << 2) + Load32(things + 12));
    const uint32_t changes = frame.Address(0), state = frame.Address(16), stateSize = CallMethod(ctx, base, functions, 8);
    // The state as it is in the beginning
    Call(ctx, base, memory_fill, state, 0u, stateSize);
    CallMethod(ctx, base, functions, 80, Load32(entry + 24), Load32(entry + 28), stateSize, state);
    // All values are asked for
    Store32(changes, ShiftBit(CallMethod(ctx, base, functions, 16)) - 1);
    return True(CallMethod(ctx, base, functions, 84, entry, changes, stateSize, state)) ? Load32(changes) : 0;
})

// Frees the entry of a shared thing and its memory.
//   In:  r3 things: the shared things
//        r4 thing: its number
// (name unconfirmed)
H3_REPLACE_INT(8240A448, shared_thing_free, {
    const uint32_t things = ctx.r3.u32, thing = ctx.r4.u32;
    GuestFrame frame(ctx, base, 32);
    // 40 bytes for each shared thing, from +16 on {its number, +4 its kind, .., +24 how large the description is, +28 the description, +32 how large
    // the state is, +36 the state}
    const uint32_t entry = things + 16 + (thing & 0x3FF) * 40, description = Load32(entry + 28), state = Load32(entry + 36);
    uint32_t result = state;
    if (description != 0)
    {
        Call(ctx, base, network_memory_free, description);
        Store32(entry + 28, 0);
        Store32(entry + 24, 0);
    }
    if (state != 0)
    {
        result = Call(ctx, base, network_memory_free, state);
        Store32(entry + 36, 0);
        Store32(entry + 32, 0);
    }
    // Now the place is empty
    Store32(entry, kNone);
    Store32(entry + 4, kNone);
    return result;
})

// Tells all consoles that something has happened in the game, if there are several.
//   In:  r3 event: which kind of event (types/shared_things_names.h)
//        r4 objectCount: how many objects have to do with it, 2 at most
//        r5 objects: their handles
//        r6 size: how many bytes the event has
//        r7 bytes: the bytes of the event
// (name unconfirmed)
H3_REPLACE_INT(8240A638, network_event_send_to_all, {
    const uint32_t event = ctx.r3.u32, objectCount = ctx.r4.u32, objects = ctx.r5.u32, size = ctx.r6.u32, bytes = ctx.r7.u32;
    GuestFrame frame(ctx, base, 48);
    const uint32_t gameKind = Load32(Load32(kSimulationWorld) + 8);
    // Only in the kind of network game in which each console calculates by itself: 7 the host, 8 the others
    if (!h3::native::simulation_world::IsDistributed(gameKind))
        return event;
    // The other consoles know the objects by their numbers as shared things
    const uint32_t sharedNumbers = Call(ctx, base, objects_get_shared_things, objectCount, objects, frame.Address(0));
    // The first object isn't shared, so nobody else knows it
    if (Load32(frame.Address(0)) == kNone)
        return sharedNumbers;
    return Call(ctx, base, event_happened, event, objectCount, frame.Address(0), size, bytes);
})

// Tells the console of a player what the player has picked up (the event unit_pickup).
//   In:  r3 first: only given back if there is no network game
//        r5 objects: where the handle of the object is
//        r6 the player
//        r8 size: how many bytes the event has
//        r9 bytes: the bytes of the event
// (name unconfirmed)
H3_REPLACE_INT(8240A6C8, network_event_send_to_player, {
    const uint32_t first = ctx.r3.u32, objects = ctx.r5.u32, player = ctx.r6.u32, size = ctx.r8.u32, bytes = ctx.r9.u32;
    GuestFrame frame(ctx, base, 64);
    const uint32_t game = Load32(kSimulationWorld);
    const uint32_t gameKind = Load32(game + 8);
    // Only in the kind of network game in which each console calculates by itself: 7 the host, 8 the others
    if (!(gameKind == 7 || gameKind == 8))
        return first;
    const uint32_t sender = Load32(game + 4);
    const uint32_t sharedNumbers = Call(ctx, base, objects_get_shared_things, 1u, objects, frame.Address(0));
    if (Load32(frame.Address(0)) == kNone)
        return sharedNumbers;
    // Only the leading console may do it
    if (gameKind == 4 || gameKind == 6 || gameKind == 8)
        return sharedNumbers;
    // On which console is the player?
    if (player == kNone)
        return sharedNumbers;
    const uint32_t machine = SignedShort(TlsElement(ctx, kPlayers, player, 880) + 26);
    if (machine == kNone)
        return sharedNumbers;
    const uint32_t console = Call(ctx, base, match_watcher_find_console, Load32(game), (machine + 2) * 6 + TlsSlot(ctx, tls::kPlayersGlobals));
    if (console == kNone)
        return console;
    // +0xB0A8 of what sends is the list of events. One bit says which console gets it
    return Call(ctx, base, event_make, sender + 0xB0A8, uint32_t(shared_events::kUnitPickup), 1u, frame.Address(0), ShiftBit(console), 12u,
        size, bytes);
})

// Tells the consoles of several players what has happened under the rules of the game, such as a kill or a point (the event game_engine).
//   In:  r3 first: only given back if there is no network game
//        r6 players: the list of their handles
//        r7 playerCount: how many, 1 to 16
//        r9 size: how many bytes the event has
//        r10 bytes: the bytes of the event
// (name unconfirmed)
H3_REPLACE_INT(8240A800, network_event_send_to_players, {
    const uint32_t first = ctx.r3.u32, players = ctx.r6.u32, playerCount = ctx.r7.u32, size = ctx.r9.u32, bytes = ctx.r10.u32;
    // in the state of the players: the numbers of all network cards, 6 bytes each
    constexpr uint32_t kMostPlayers = 16, kPriority = 40, kConsoleNumbers = 12;
    GuestFrame frame(ctx, base, 80);
    // Only in a match in which each console calculates by itself, and there only the host may do it
    const uint32_t world = Load32(kSimulationWorld), kind = Load32(world + 8);
    if (kind != h3::native::simulation_world::kDistributedHost && kind != h3::native::simulation_world::kDistributedClient)
        return first;
    const uint32_t sender = Load32(world + 4);
    uint32_t answer = Call(ctx, base, objects_get_shared_things, 0u, 0u, frame.Address(0));
    if (kind != h3::native::simulation_world::kDistributedHost || players == 0 || playerCount - 1 >= kMostPlayers)
        return answer;
    // Collect the consoles of the players, one bit for each. (+26 of a player is the place of the console in the list of all consoles)
    uint32_t consoles = 0;
    for (uint32_t i = 0; i < playerCount; ++i)
    {
        const uint32_t player = Load32(players + i * 4);
        if (player == kNone)
            continue;
        const uint32_t place = SignedShort(TlsElement(ctx, kPlayers, player, 880) + 26);
        if (place == kNone)
            continue;
        answer = Call(ctx, base, match_watcher_find_console, Load32(world), TlsSlot(ctx, tls::kPlayersGlobals) + kConsoleNumbers + place * 6);
        if (answer != kNone)
            consoles |= ShiftBit(answer);
    }
    if (consoles == 0)
        return answer;
    return Call(ctx, base, event_make, sender + 0xB0A8, uint32_t(shared_events::kGameEngine), 0u, 0u, consoles, kPriority, size, bytes);
})

// Finds the numbers by which the other consoles know some objects.
//   In:  r3 objectCount: how many
//        r4 objects: the list of their handles
//        r5 things: gets their handles as shared things, or kNone
// (name unconfirmed)
H3_REPLACE_INT(8240A970, objects_get_shared_things, {
    const uint32_t objectCount = ctx.r3.u32, objects = ctx.r4.u32, things = ctx.r5.u32;
    GuestFrame frame(ctx, base, 48);
    uint32_t answer = 0;
    if (int32_t(objectCount) <= 0)
        return objectCount;
    const uint32_t game = Load32(kSimulationWorld);
    // The leading console has made them itself, the others only know them
    for (uint32_t i = 0; i < objectCount; ++i)
    {
        const uint32_t to = things + i * 4;
        const uint32_t isLeading = Call(ctx, base, simulation_kind_has_things, game);
        // (Both lists are gone through with one pointer: the distance between them stays the same)
        const uint32_t object = Load32(objects - things + to);
        answer = 0;
        if (True(isLeading))
            answer = Call(ctx, base, object_get_own_shared_thing, object, 0u);
        else
            answer = Call(ctx, base, object_get_foreign_shared_thing, object, 0u);
        // kNone if the others don't know it
        Store32(to, answer);
    }
    return answer;
})

// Gives the name of this kind of event: a value of an object is sent once more.
//   Out: r3 = the address of the text
H3_REPLACE_INT(8240A9E0, object_refresh_get_name, {
    constexpr uint32_t kTextObjectRefresh = 0x82047180;
    return kTextObjectRefresh;
})

// Finds the object in this console that stands for a shared thing, and makes it anew if its kind says so.
//   In:  r3 thing: the handle of the shared thing
//   Out: r3 = the handle of the object, or kNone
// (name unconfirmed)
H3_REPLACE_INT(8240A9F0, shared_thing_find_object, {
    const uint32_t thing = ctx.r3.u32;
    GuestFrame frame(ctx, base, 32);
    if (thing == kNone)
        return kNone;
    const uint32_t sender = Load32(Load32(kSimulationWorld) + 4);
    const uint32_t offset = (thing & 0x3FF) * 40;
    const uint32_t things = sender + 4248;
    const uint32_t row = offset + things;
    // Is there such a thing, and is it known what stands for it?
    if (Load32(row + 16) != thing)
        return kNone;
    const uint32_t entry = row + 16;
    if (entry == 0)
        return kNone;
    const uint32_t functions = Load32(((Load32(row + 20) + 1) << 2) + Load32(kSimulationTypes));
    if (Load8(row + 24) == 0 || Load32(row + 28) == kNone)
        return kNone;
    // Not every kind stands for an object: the rules and the points don't
    const uint32_t isThere = CallMethod(ctx, base, functions, 28);
    if (True(isThere))
        return Call(ctx, base, simulation_entity_get_object, Load32(row + 28));
    return kNone;
})

namespace
{
    // Looks up the number under which the other consoles know an object
    //   mustBeReady: 1 if its entry must be filled in already; isOwn: whether this console has made it for all, or another one
    //   Gives back the number, or none
    uint32_t FindSharedThing(PPCContext& ctx, uint8_t* base, uint32_t object, uint32_t mustBeReady, bool isOwn)
    {
        // Not in a film
        if (True(Call(ctx, base, game_is_playback)) || object == kNone)
            return kNone;
        const uint32_t sender = Load32(Load32(kSimulationWorld) + 4), part = Load32(Data(ctx, object) + 208);
        if (part == kNone)
            return kNone;
        const uint32_t thing = Load32(TlsElement(ctx, tls::kNetworkEntities, part, 16) + 4);
        if (thing == kNone)
            return kNone;
        // Is the entry there? 40 bytes for each, the first word is its number
        const uint32_t entry = sender + 4248 + 16 + (thing & 0x3FF) * 40;
        if (True(mustBeReady) && (Load32(entry) != thing || entry == 0))
            return kNone;
        // Bit 4 says that it was made here
        const bool isMadeHere = (Load8((((thing & 0x3FF) + 17) << 2) + Load32(sender + 4256)) & 4) != 0;
        return isMadeHere == isOwn ? thing : kNone;
    }

}

// Gives the number under which the other consoles know an object, if this console has made it for all.
//   In:  r3 the object
//        r4 mustBeReady: 1 if its entry must be filled in already
//   Out: r3 = the number, or -1
// (name unconfirmed)
H3_REPLACE_INT(8240AAC0, object_get_own_shared_thing, {
    const uint32_t object = ctx.r3.u32, mustBeReady = ctx.r4.u32;
    GuestFrame frame(ctx, base, 16);
    // Only things that were made here
    return FindSharedThing(ctx, base, object, mustBeReady, true);
})

// Gives the number under which the other consoles know an object, if another console has made it.
//   In:  r3 the object
//        r4 mustBeReady: 1 if its entry must be filled in already
//   Out: r3 = the number, or -1
// (name unconfirmed)
H3_REPLACE_INT(8240ABB8, object_get_foreign_shared_thing, {
    const uint32_t object = ctx.r3.u32, mustBeReady = ctx.r4.u32;
    GuestFrame frame(ctx, base, 16);
    // Only things that another console has made
    return FindSharedThing(ctx, base, object, mustBeReady, false);
})

// Fills in the description of a shared thing from the object that it stands for.
//   In:  r3 kind: the functions of its kind
//        r4 entry: the entry of the thing, +12 what stands for it
H3_REPLACE_INT(8240ACB0, shared_object_describe, {
    const uint32_t kind = ctx.r3.u32, entry = ctx.r4.u32;
    GuestFrame frame(ctx, base, 16);
    const uint32_t object = Call(ctx, base, simulation_entity_get_object, Load32(entry + 12));
    if (object != kNone)
        return CallMethod(ctx, base, kind, 124, object, 0u);
    return 0;
})

// Fills in the values of a shared thing from the object that it stands for.
//   In:  r3 kind: the functions of its kind
//        r4 part: what stands for the thing
//   Out: r3 = which values have changed
H3_REPLACE_INT(8240AD10, shared_object_collect_changes, {
    const uint32_t kind = ctx.r3.u32, part = ctx.r4.u32;
    GuestFrame frame(ctx, base, 16);
    const uint32_t object = Call(ctx, base, simulation_entity_get_object, part);
    if (object == kNone)
        return object;
    return CallMethod(ctx, base, kind, 116, object);
})

// Before the news about an object are sent: takes those out that aren't needed, and says whether there is an object at all.
//   In:  r3 kind: the functions of its kind
//        r4 entry: the entry of the thing {.., +12 what stands for it}
//        r5 changesAt: which values are to be sent; the ones that are not needed are taken out
//        r6 fourth: this and the next are only handed on
//        r7 fifth
//   Out: r3 = 1 if the object is there
H3_REPLACE_INT(8240AD60, shared_object_is_wanted, {
    const uint32_t kind = ctx.r3.u32, entry = ctx.r4.u32, changesAt = ctx.r5.u32, fourth = ctx.r6.u32, fifth = ctx.r7.u32;
    GuestFrame frame(ctx, base, 32);
    const uint32_t objectThere = Call(ctx, base, simulation_entity_get_object, Load32(entry + 12));
    if (objectThere == kNone)
        return 0;
    const uint32_t changes = Load32(changesAt);
    // A character only has the first 17 values
    const uint32_t changesOfKind = Load8(Data(ctx, objectThere) + 154) == 1 ? changes & 0x1FFFF : changes;
    // And the kind itself (its function at +120) may leave out some more
    const uint32_t changesNow = CallMethod(ctx, base, kind, 120, objectThere, changesOfKind, fourth, fifth);
    Store32(changesAt, changesNow);
    return 1;
})

// Makes the object for a thing that another console has made, and joins both.
//   In:  r3 kind: the functions of its kind
//        r4 part: what stands for the thing
//        r5 description: what never changes about it
//        r6 only handed on
//        r7 changes: which values are there
//        r8 size: how many bytes the state has
//        r9 state: the values
//   Out: r3 = 1 if it worked
// (name unconfirmed)
H3_REPLACE_INT(8240ADF8, shared_object_make, {
    const uint32_t kind = ctx.r3.u32, part = ctx.r4.u32, description = ctx.r5.u32, fourth = ctx.r6.u32, changes = ctx.r7.u32, size = ctx.r8.u32;
    const uint32_t state = ctx.r9.u32;
    GuestFrame frame(ctx, base, 80);
    Store32(frame.Address(0), changes);
    const uint32_t object = CallMethod(ctx, base, kind, 128, description, fourth, frame.Address(0), size, state);
    // The object is there. Not one that is only made for the picture
    if (object == kNone)
        return 0;
    const uint32_t data = Data(ctx, object);
    if ((uint32_t(Load8(ObjectEntry(ctx, object) + 2)) & 0x10) != 0)
        return 0;
    Store32(TlsElement(ctx, tls::kNetworkEntities, part, 16) + 8, object);
    Call(ctx, base, object_set_208_and_tell, object, part);
    const uint32_t changesLeft = Load32(frame.Address(0));
    // The values that were not used for making it
    if (changesLeft != 0)
        CallMethod(ctx, base, kind, 136, object, changesLeft, size, state);
    // On a console that only follows: note where it was, for smooth moving
    if (Load8(TlsSlot(ctx, kGame) + 20) == simulation::kClient)
    {
        Store32(data + 216, Load32(TlsSlot(ctx, kGameTime) + 12));
        Call(ctx, base, object_get_origin, object, data + 220);
    }
    return 1;
})

// Takes over new values for an object from another console.
//   In:  r3 kind: the functions of its kind
//        r4 part: what stands for the thing
//        r5 changes: which values are new
//        r6 size: how many bytes the state has
//        r7 state: the values
//   Out: r3 = 1 if the object is there
// (name unconfirmed)
H3_REPLACE_INT(8240AF28, shared_object_take_changes, {
    const uint32_t kind = ctx.r3.u32, part = ctx.r4.u32, changes = ctx.r5.u32, size = ctx.r6.u32, state = ctx.r7.u32;
    GuestFrame frame(ctx, base, 64);
    const uint32_t object = Call(ctx, base, simulation_entity_get_object, part);
    if (object == kNone)
        return 0;
    // Are all parts there that this kind needs?
    const uint32_t mayBeDone = CallMethod(ctx, base, kind, 32, part, changes, size);
    // The functions of its kind write the values into the object
    if (True(mayBeDone))
    {
        CallMethod(ctx, base, kind, 136, object, changes, size, state);
        return 1;
    }
    return 0;
})

// Another console has deleted a thing: deletes its object here too.
//   In:  r3 kind: the functions of its kind
//        r4 part: what stands for the thing
//   Out: r3 = 1 if it is gone
// (name unconfirmed)
H3_REPLACE_INT(8240AFB8, shared_object_delete, {
    const uint32_t kind = ctx.r3.u32, part = ctx.r4.u32;
    GuestFrame frame(ctx, base, 48);
    const uint32_t object = Call(ctx, base, simulation_entity_get_object, part);
    if (object == kNone)
        return 0;
    const uint32_t mayBeDone = CallMethod(ctx, base, kind, 32, part);
    if (!True(mayBeDone))
        return 0;
    const uint32_t isDone = CallMethod(ctx, base, kind, 132, object);
    // The kind has no way of its own for it
    if (!True(isDone))
    {
        // Then in the usual way
        Call(ctx, base, object_parts_end_drawing, object, part);
        Call(ctx, base, object_delete, object);
    }
    return 1;
})

// Another console becomes responsible for a thing: lets the functions of its kind do what is needed.
//   In:  r3 kind: the functions of its kind
//        r4 part: what stands for the thing
// (name unconfirmed)
H3_REPLACE_INT(8240B058, shared_object_change_owner, {
    const uint32_t kind = ctx.r3.u32, part = ctx.r4.u32;
    GuestFrame frame(ctx, base, 32);
    const uint32_t object = Call(ctx, base, simulation_entity_get_object, part);
    if (object == kNone)
        return 0;
    // Only if the kind allows it
    const uint32_t mayBeDone = CallMethod(ctx, base, kind, 32, part);
    if (True(mayBeDone))
        return CallMethod(ctx, base, kind, 140, object);
    return 0;
})

// Tells whether the object of a shared thing is still there, and still belongs to it.
//   In:  r4 part: what stands for the thing
//   Out: r3 = 1 if it is
H3_REPLACE_INT(8240B0D0, shared_object_exists, {
    const uint32_t part = ctx.r4.u32;
    GuestFrame frame(ctx, base, 16);
    const uint32_t object = Call(ctx, base, simulation_entity_get_object, part);
    if (object == kNone)
        return 0;
    // Does the object say the same?
    const uint32_t objectData = Call(ctx, base, object_try_and_get_and_verify_type, object, kNone);
    if (objectData != 0 && Load32(objectData + 208) == part)
        return 1;
    return 0;
})

// Fills in the values that an object has when it is new. For one that the map places, they come from the map's file.
//   In:  r3 description: what never changes about it {its number in the map, +4 in the map variant, .., +8 its definition}
//        r4 state: gets the values, 160 bytes (see object_state in this file)
//   Out: r3 = 1 if there is such a definition
// (name unconfirmed)
H3_REPLACE_INT(8240B128, shared_object_begin_state, {
    const uint32_t description = ctx.r3.u32, state = ctx.r4.u32;
    constexpr uint32_t kObjectTag = 0x6F626A65;  // "obje": the tag must be of a kind that objects have
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 80);
    const uint32_t tag = Load32(description + 8);
    if (Call(ctx, base, tag_get, kObjectTag, tag) == 0)
        return 0;
    const uint32_t definition = TagData(tag), placedNumber = Load32(description);
    const double one = Real(kOne), zero = Real(kZero);
    // Place 0, looking forward, size 1
    Copy(state, kZeroVector, 12);
    Copy(state + 12, kForwardX, 12);
    Copy(state + 24, kUpX, 12);
    StoreFloat(state + 36, one);
    // Is it placed by the map? Each type of object {.., +10 where its list is in the scenario, +12 where the list of definitions, +14 how large
    // an entry is}
    const uint32_t type = Load32(kObjectTypes + (SignedShort(definition) << 2));
    if (placedNumber != kNone && Load16(type + 10) != 0xFFFF && Load16(type + 12) != 0xFFFF)
    {
        const uint32_t list = Load32(kScenario) + SignedShort(type + 10);
        if (int32_t(placedNumber) >= 0 && int32_t(placedNumber) < int32_t(Load32(list)))
        {
            const uint32_t placed = Load32(list + 4) + placedNumber * SignedShort(type + 14);
            Copy(state, placed + 8, 12);
            // Its angles become directions
            Call(ctx, base, angles_to_forward_and_up, state + 12, state + 24, placed + 20);
            // 0 means the usual size
            const double scale = Real(placed + 32);
            StoreFloat(state + 36, scale > zero ? scale : one);
        }
    }
    // No joints, no shield that charges or is broken, one region, and healing can begin at once
    Store8(state + 99, 0);
    Store8(state + 77, 0);
    Store8(state + 78, 0);
    Store8(state + 82, 1);
    Store8(state + 68, 1);
    Store8(state + 76, 1);
    // Health and shield are full, if its model has any
    const uint32_t modelTag = Load32(definition + 64);
    if (modelTag != kNone)
    {
        const uint32_t model = TagData(modelTag), regionCount = Load32(model + 160);
        // +140 is the damage information of the model: +40 the most health, +124 the most shield, +244 how many joints can break
        if (int32_t(Load32(model + 136)) > 0)
        {
            const uint32_t damageInfo = Load32(model + 140);
            if (Real(damageInfo + 40) > zero)
                StoreFloat(state + 64, one);
            if (Real(damageInfo + 124) > zero)
                StoreFloat(state + 72, one);
            Store8(state + 99, Load32(damageInfo + 244));
        }
        if (int32_t(regionCount) > 0)
            Store8(state + 82, regionCount);
    }
    // No team, nothing that it is fixed to
    Store8(state + 116, 0);
    Store16(state + 80, kNone);
    Store32(state + 104, kNone);
    Store32(state + 108, kNone);
    Store32(state + 112, kNone);
    Copy(state + 132, kUpX, 12);
    Copy(state + 144, kForwardX, 12);
    Store16(state + 158, Load16(description + 4));
    return 1;
})

// Prepares the making of an object from the values that came over the network, and takes the ones that are used for it off the list.
//   In:  r3 description: what never changes about it; objects that the map places are made in another way
//        r4 state: the values
//        r5 changesAt: which values are there; the used ones are taken away
//        r6 making: how the object is to be made
//   Out: r3 = 1 if it is made in this way
// (name unconfirmed)
H3_REPLACE_INT(8240B3A8, shared_object_begin_making, {
    const uint32_t description = ctx.r3.u32, state = ctx.r4.u32, changesAt = ctx.r5.u32, making = ctx.r6.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 32);
    if (Load32(description) != kNone)
        return 0;
    Call(ctx, base, object_description_begin, making, Load32(description + 8), kNone, 0u);
    Store32(making + 24, Load32(making + 24) | 18);
    // The place
    if ((Load32(changesAt) & 2) != 0)
    {
        Store32(making + 28, Load32(state));
        Store32(making + 32, Load32(state + 4));
        Store32(making + 36, Load32(state + 8));
        Store32(changesAt, Load32(changesAt) & 0xFFFFFFFD);
    }
    // The directions forward and up
    if ((Load32(changesAt) & 4) != 0)
    {
        Store32(making + 40, Load32(state + 12));
        Store32(making + 44, Load32(state + 16));
        Store32(making + 48, Load32(state + 20));
        Store32(making + 52, Load32(state + 24));
        Store32(making + 56, Load32(state + 28));
        Store32(making + 60, Load32(state + 32));
        Store32(changesAt, Load32(changesAt) & 0xFFFFFFFB);
    }
    // The size
    if ((Load32(changesAt) & 8) != 0)
    {
        StoreFloat(making + 88, Real(state + 36));
        Store32(changesAt, Load32(changesAt) & 0xFFFFFFF7);
    }
    // The speed
    if ((Load32(changesAt) & 0x10) != 0)
    {
        Store32(making + 64, Load32(state + 40));
        Store32(making + 68, Load32(state + 44));
        Store32(making + 72, Load32(state + 48));
        Store32(changesAt, Load32(changesAt) & 0xFFFFFFEF);
    }
    // How it spins
    if ((Load32(changesAt) & 0x20) == 0)
        return 1;
    Store32(making + 76, Load32(state + 52));
    Store32(making + 80, Load32(state + 56));
    Store32(making + 84, Load32(state + 60));
    Store32(changesAt, Load32(changesAt) & 0xFFFFFFDF);
    return 1;
})

// Makes an object that another console has made, from its description and its values.
//   In:  r3 kind: the functions of its kind, only handed on
//        r4 description: what never changes about it {its number in the map, +4 in the map variant, +6 (byte) a yes or no, +8 its definition, +12
//        its seat}
//        r5 state: the values
//        r7 making: how it is to be made (from shared_object_begin_making)
//   Out: r3 = the new object, or -1
// (name unconfirmed)
H3_REPLACE_INT(8240B530, shared_object_make_from_state, {
    const uint32_t kind = ctx.r3.u32, description = ctx.r4.u32, state = ctx.r5.u32, making = ctx.r7.u32;
    GuestFrame frame(ctx, base, 144);
    Call(ctx, base, objects_collect_garbage_now);
    const uint32_t tag = Load32(description + 8);
    if (tag == kNone)
        return kNone;
    // 0x6F626A65 is "obje": the tag must be of a kind that objects have
    const uint32_t isThere = Call(ctx, base, tag_get, 0x6F626A65u, tag);
    if (isThere == 0)
        return kNone;
    uint32_t answer = 0;
    // One that the map places, or a new one
    if (Load32(description) == kNone)
        answer = Call(ctx, base, object_new, making);
    else
        answer = Call(ctx, base, shared_object_place_by_map, description);
    if (answer == kNone)
        return answer;
    // It is a part of a vehicle, such as its gun
    if (Load32(state + 108) != kNone && Load8(state + 116) != 0 && Load32(description + 12) != kNone)
        Call(ctx, base, shared_object_fix_to_vehicle, kind, answer, description, state);
    // It belongs to the map variant (made in Forge)
    if (Load16(description + 4) == 0xFFFF)
        return answer;
    if (Load8(description + 6) != 0)
    {
        Call(ctx, base, map_placement_construct, frame.Address(0));
        const uint32_t variantNumber = SignedShort(description + 4);
        const uint32_t variant = TlsSlot(ctx, tls::kGameEngineGlobals) + 120;
        Call(ctx, base, map_variant_get_object, variant, variantNumber, frame.Address(0));
        // Bit 128 of an entry of the map variant. (What it means isn't known)
        Store16(frame.Address(0), uint32_t(Load16(frame.Address(0))) | 128);
        Call(ctx, base, map_variant_set_entry, variant, variantNumber, frame.Address(0), 0u);
    }
    Call(ctx, base, map_placement_construct, frame.Address(0));
    Call(ctx, base, map_variant_get_object, TlsSlot(ctx, kGame) + 1184, SignedShort(description + 4), frame.Address(0));
    // Bit 2: the entry has settings of its own (team, area, how soon it comes back)
    if (((uint32_t(Load16(frame.Address(0))) >> 1) & 1) != 0)
        Call(ctx, base, object_set_multiplayer_settings, TlsSlot(ctx, tls::kGameEngineGlobals) + 120, frame.Address(60), answer);
    Call(ctx, base, multiplayer_object_note_in_map, answer, SignedShort(description + 4), 1u);
    return answer;
})

namespace
{
    // What the consoles tell each other about an object lies in a record of 160 bytes, its state. Where each value lies in it:
    namespace object_state
    {
        constexpr uint32_t kPlace = 0, kForward = 12, kUp = 24, kScale = 36;  // place and directions are three fractions each
        constexpr uint32_t kSpeed = 40, kSpin = 52;                          // three fractions each
        constexpr uint32_t kHealth = 64, kMayHeal = 68;                      // -1 to 1; 1 if it doesn't have to wait before it heals
        constexpr uint32_t kShield = 72, kMayCharge = 76;                    // 0 to 4; the same for the shield
        constexpr uint32_t kIsCharging = 77, kIsShieldBroken = 78, kIsDead = 79;
        constexpr uint32_t kTeam = 80;                                       // 16 bits, or none
        constexpr uint32_t kRegionCount = 82, kRegions = 83;                 // one byte for each of up to 16 regions: how damaged it is
        constexpr uint32_t kJointCount = 99, kLooseJoints = 100, kBrokenJoints = 102;  // one bit for each of up to 16 joints
        constexpr uint32_t kSentParent = 104, kParent = 108;  // what it is fixed to: as this console sends it, and as it arrived
        constexpr uint32_t kParentBone = 112, kParentSwitch = 116;           // at which bone of it; bit 26 of the object's flags
        constexpr uint32_t kPlaceAtBone = 120, kUpAtBone = 132, kForwardAtBone = 144;  // where it is, seen from the bone
        constexpr uint32_t kMarks = 156;                                     // 12 bits: the marks of the map editor (Forge)
        constexpr uint32_t kMapNumber = 158;                                 // its number in the map variant, or none
    }

    // Which of these values are meant: one bit for each
    enum ObjectChange : uint32_t
    {
        kDeadBit = 1, kPlaceBit = 2, kDirectionsBit = 4, kScaleBit = 8, kSpeedBit = 16, kSpinBit = 32, kHealthBit = 64, kShieldBit = 128,
        kRegionsBit = 256, kJointsBit = 512, kTeamBit = 1024, kParentBit = 2048, kMarksBit = 4096, kMapNumberBit = 8192
    };

    // Three numbers one behind the other, such as a place
    void CopyThree(uint32_t from, uint32_t to)
    {
        const uint32_t first = Load32(from), second = Load32(from + 4), third = Load32(from + 8);
        Store32(to, first);
        Store32(to + 4, second);
        Store32(to + 8, third);
    }

    // Keeps a number between two limits
    double KeepWithin(double number, double lowest, double highest)
    {
        const double notTooLow = number > lowest ? number : lowest;
        return notTooLow < highest ? notTooLow : highest;
    }

    // Turns a direction by a matrix (52 bytes: +4, +16 and +28 are its three directions). Each new number is the sum of all three old
    // ones, each times one number of the matrix
    void TurnDirection(uint32_t matrix, uint32_t direction, uint32_t result)
    {
        const double x = Real(direction), y = Real(direction + 4), z = Real(direction + 8);
        double turned[3];
        for (uint32_t i = 0; i < 3; i++)
        {
            const uint32_t column = matrix + 4 + i * 4;
            turned[i] = Single(Real(column) * x + Single(Real(column + 24) * z + Single(Real(column + 12) * y)));
        }
        for (uint32_t i = 0; i < 3; i++)
            StoreFloat(result + i * 4, turned[i]);
    }

    // How many regions an object has: the list of them has 10 bytes for each, and 16 more if bit 11 of the object is set
    uint32_t CountRegions(uint32_t data)
    {
        const uint32_t size = SignedShort(data + 318);
        const uint32_t listSize = ((Load32(data + 4) >> 11) & 1) != 0 ? size - 16 : size;
        return uint32_t(int32_t(listSize) / 10);
    }

    // How many joints that can break the body of an object has, by the data of its kind
    uint32_t CountJoints(uint32_t data)
    {
        const uint32_t body = Load32(TagData(Load32(data)) + 64);
        if (body == kNone)
            return 0;
        const uint32_t definition = TagData(body);
        return int32_t(Load32(definition + 136)) > 0 ? Load32(Load32(definition + 140) + 244) : 0;
    }
}

// Compares the values of an object with the ones that were sent last, and writes the new ones down.
//   In:  r3 the object
//        r4 wanted: which values are to be compared, one bit for each
//        r5 state: the values that were sent last
//   Out: r3 = which ones have changed
// (name unconfirmed)
H3_REPLACE_INT(8240B6C0, shared_object_compare_state, {
    using namespace object_state;
    constexpr uint32_t k10 = 0x82022850, k0_0001 = 0x8202490C, k350 = 0x820265E8, k4 = 0x8202A1A4, k30 = 0x8202AF7C,
        kMinus1 = 0x82032938;
    const uint32_t object = ctx.r3.u32, wanted = ctx.r4.u32, state = ctx.r5.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 224);
    const uint32_t data = Data(ctx, object);
    uint32_t changes = 0;

    // Smaller differences than this one don't count. Compares some fractions of the state with those at another place
    const double smallest = Real(k0_0001);
    const auto areNear = [&](uint32_t inState, uint32_t now, uint32_t count)
    {
        for (uint32_t i = 0; i < count; i++)
        {
            if (!(std::fabs(Single(Real(state + inState + i * 4) - Real(now + i * 4))) < smallest))
                return false;
        }
        return true;
    };

    if ((wanted & kDeadBit) != 0)
    {
        const uint32_t isDead = (Load32(data + 276) >> 2) & 1;
        if (Load8(state + kIsDead) != isDead)
        {
            Store8(state + kIsDead, isDead);
            changes |= kDeadBit;
        }
    }

    // An object that is fixed to another one has no place and no directions of its own
    if (Load32(data + 16) == kNone)
    {
        if ((wanted & kPlaceBit) != 0)
        {
            // The place, not outside of the map: its box has the lowest and the highest number for each of the three directions
            const uint32_t place = frame.Address(0), box = frame.Address(16);
            Call(ctx, base, level_get_box, box);
            for (uint32_t i = 0; i < 3; i++)
                StoreFloat(place + i * 4, KeepWithin(Real(data + 84 + i * 4), Real(box + i * 8), Real(box + i * 8 + 4)));
            if (!areNear(kPlace, place, 3))
            {
                CopyThree(place, state + kPlace);
                changes |= kPlaceBit;
            }
        }
        // The two directions lie one behind the other, here and there
        if ((wanted & kDirectionsBit) != 0 && !areNear(kForward, data + 96, 6))
        {
            CopyThree(data + 96, state + kForward);
            CopyThree(data + 108, state + kUp);
            changes |= kDirectionsBit;
        }
    }

    const double zero = Real(kZero);
    if ((wanted & kScaleBit) != 0)
    {
        const double scale = KeepWithin(Real(data + 144), zero, Real(k10));
        if (Real(state + kScale) != scale)
        {
            StoreFloat(state + kScale, scale);
            changes |= kScaleBit;
        }
    }

    // The speed and the spin can only be sent up to a limit
    const auto compareSpeed = [&](uint32_t now, uint32_t inState, uint32_t limit, uint32_t bit)
    {
        const double highest = Real(limit);
        const uint32_t speed = frame.Address(0);
        CopyThree(now, speed);
        ctx.f1.f64 = highest;
        Call(ctx, base, vector3d_clamp_length, speed);
        if (!areNear(inState, speed, 3))
        {
            CopyThree(speed, state + inState);
            changes |= bit;
        }
    };
    if ((wanted & kSpeedBit) != 0)
        compareSpeed(data + 120, kSpeed, k350, kSpeedBit);
    if ((wanted & kSpinBit) != 0)
        compareSpeed(data + 132, kSpin, k30, kSpinBit);

    if ((wanted & kHealthBit) != 0)
    {
        const double health = KeepWithin(Real(data + 248), Real(kMinus1), Real(kOne));
        const uint32_t mayHeal = Load16(data + 274) == 0 ? 1 : 0;
        if (Real(state + kHealth) != health || Load8(state + kMayHeal) != mayHeal)
        {
            StoreFloat(state + kHealth, health);
            Store8(state + kMayHeal, mayHeal);
            changes |= kHealthBit;
        }
    }

    if ((wanted & kShieldBit) != 0)
    {
        const double shield = KeepWithin(Real(data + 252), zero, Real(k4));
        const uint32_t mayCharge = Load16(data + 272) == 0 ? 1 : 0;
        const uint32_t switches = Load32(data + 276);
        const uint32_t isCharging = (switches >> 10) & 1;
        const uint32_t isBroken = (switches >> 3) & 1;
        if (Real(state + kShield) != shield || Load8(state + kMayCharge) != mayCharge || Load8(state + kIsCharging) != isCharging
            || Load8(state + kIsShieldBroken) != isBroken)
        {
            StoreFloat(state + kShield, shield);
            Store8(state + kMayCharge, mayCharge);
            Store8(state + kIsCharging, isCharging);
            Store8(state + kIsShieldBroken, isBroken);
            changes |= kShieldBit;
        }
    }

    if ((wanted & kRegionsBit) != 0)
    {
        // How damaged each region is: only if there are as many as last time
        const uint32_t dataNow = Data(ctx, object);
        const uint32_t regionCount = CountRegions(dataNow);
        if (Load8(state + kRegionCount) == regionCount && int32_t(regionCount) > 0)
        {
            const uint32_t regions = SignedShort(dataNow + 320) + dataNow;
            for (uint32_t i = 0; i < regionCount; i++)
            {
                const uint32_t damage = Load8(regions + i * 8 + 1);
                if (Load8(state + kRegions + i) != Signed8(damage))
                {
                    Store8(state + kRegions + i, damage);
                    changes |= kRegionsBit;
                }
            }
        }
    }

    // Joints that are loose or broken stay so: new ones are only added
    if ((wanted & kJointsBit) != 0 && Load8(state + kJointCount) == CountJoints(data))
    {
        const uint32_t loose = Load16(data + 236), broken = Load16(data + 238);
        const uint32_t looseLast = Load16(state + kLooseJoints), brokenLast = Load16(state + kBrokenJoints);
        if (looseLast != loose || brokenLast != broken)
        {
            Store16(state + kLooseJoints, looseLast | loose);
            Store16(state + kBrokenJoints, brokenLast | broken);
            changes |= kJointsBit;
        }
    }

    if ((wanted & kTeamBit) != 0 && Load16(state + kTeam) != Load16(data + 212))
    {
        Store16(state + kTeam, Load16(data + 212));
        changes |= kTeamBit;
    }

    if ((wanted & kParentBit) != 0)
    {
        // What is it fixed to, and at which bone?
        uint32_t parent = Load32(data + 16);
        const uint32_t parentSwitch = (Load32(data + 4) >> 26) & 1;
        uint32_t parentThing = kNone;
        uint32_t bone = kNone;
        if (parent != kNone)
        {
            // The other object must be one that all consoles know (+208). If it isn't, but is fixed to a character itself, that one is taken
            const uint32_t parentData = Data(ctx, parent);
            uint32_t boneNumber = Load8(data + 20);
            if (Load32(parentData + 208) == kNone)
            {
                const uint32_t parentsParent = Load32(parentData + 16);
                if (parentsParent != kNone && Load8(ObjectEntry(ctx, parentsParent) + 3) == 0)
                {
                    parent = parentsParent;
                    boneNumber = Load8(parentData + 20);
                }
            }
            // The number that all consoles have for it
            parentThing = Call(ctx, base, object_get_own_shared_thing, parent, 0u);
            bone = Signed8(boneNumber);
        }
        if (Load32(state + kSentParent) != parentThing || Load32(state + kParentBone) != bone || Load8(state + kParentSwitch) != parentSwitch)
        {
            Store32(state + kSentParent, parentThing);
            Store32(state + kParentBone, bone);
            Store8(state + kParentSwitch, parentSwitch);
            // Where it is in the world ..
            const uint32_t place = state + kPlaceAtBone, forward = state + kForwardAtBone, up = state + kUpAtBone;
            Call(ctx, base, object_get_origin, object, place);
            Call(ctx, base, object_get_orientation, object, forward, up);
            if (parentThing != kNone && bone != kNone)
            {
                // .. and seen from the bone: the matrix of the bone, turned around, brings the place and the directions there
                const uint32_t parentData = Data(ctx, parent);
                const uint32_t fromWorld = frame.Address(48);
                Call(ctx, base, matrix4x3_inverse, SignedShort(parentData + 316) + bone * 52 + parentData, fromWorld);
                Call(ctx, base, matrix4x3_transform_point, fromWorld, place, place);
                TurnDirection(fromWorld, up, up);
                TurnDirection(fromWorld, forward, forward);
            }
            changes |= kParentBit;
        }
    }

    if ((wanted & kMarksBit) != 0)
    {
        // Only some kinds of objects have settings for games with several players; the marks are their first word
        const uint32_t known = Call(ctx, base, object_try_and_get_and_verify_type, object, kNone);
        const uint32_t settingsOffset = known != 0 ? SignedShort(known + 340) : kNone;
        const uint32_t settings = settingsOffset + known;
        if (settingsOffset != kNone && settings != 0 && Load16(state + kMarks) != SignedShort(settings))
        {
            Store16(state + kMarks, Load16(settings));
            changes |= kMarksBit;
        }
    }

    if ((wanted & kMapNumberBit) != 0 && Load16(data + 24) != Load16(state + kMapNumber))
    {
        Store16(state + kMapNumber, Load16(data + 24));
        changes |= kMapNumberBit;
    }
    return changes;
})

// Gives an object the values that came from another console.
//   In:  r3 kind: the functions of its kind, not used
//        r4 the object
//        r5 changes: which values are new, one bit for each
//        r6 state: the values
// (name unconfirmed)
H3_REPLACE_INT(8240BFF0, shared_object_apply_state, {
    using namespace object_state;
    const uint32_t object = ctx.r4.u32, changes = ctx.r5.u32, state = ctx.r6.u32;
    uint32_t answer = ctx.r3.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 144);

    if ((changes & kDeadBit) != 0 && Load8(state + kIsDead) != 0)
        answer = Call(ctx, base, object_kill_at_once, object);

    // Place, directions, speed and spin; not if it is fixed to another one
    if ((changes & (kPlaceBit | kDirectionsBit | kSpeedBit | kSpinBit)) != 0 && Load32(Data(ctx, object) + 16) == kNone)
    {
        // 0 for everything that didn't come along
        const uint32_t place = (changes & kPlaceBit) != 0 ? state + kPlace : 0;
        const uint32_t forward = (changes & kDirectionsBit) != 0 ? state + kForward : 0;
        const uint32_t up = (changes & kDirectionsBit) != 0 ? state + kUp : 0;
        const uint32_t speed = (changes & kSpeedBit) != 0 ? state + kSpeed : 0;
        const uint32_t spin = (changes & kSpinBit) != 0 ? state + kSpin : 0;
        // How far is it from where it should be? Then it is moved at once or little by little
        const uint32_t isLeading = True(Call(ctx, base, object_player_is_here_on_client, object, 0u)) ? 1 : 0;
        const uint32_t correction = Call(ctx, base, object_get_correction, object, isLeading, place);
        answer = Call(ctx, base, object_apply_motion, object, isLeading, correction, place, forward, up, speed, spin);
    }

    if ((changes & kScaleBit) != 0)
    {
        ctx.f1.f64 = Real(state + kScale);
        ctx.f2.f64 = Real(kZero);
        answer = Call(ctx, base, object_set_scale, object, 0u, 0u, 1u);
    }

    if ((changes & kHealthBit) != 0)
    {
        const uint32_t mustWait = Load8(state + kMayHeal) == 0 ? 1 : 0;
        const uint32_t data = Data(ctx, object);
        StoreFloat(data + 248, Real(state + kHealth));
        Store16(data + 274, mustWait);
    }

    if ((changes & kShieldBit) != 0)
    {
        const uint32_t data = Data(ctx, object);
        const double shieldThere = Real(state + kShield), shieldHere = Real(data + 252);
        const uint32_t mustWait = Load8(state + kMayCharge) == 0 ? 1 : 0;
        const uint32_t isCharging = Load8(state + kIsCharging);
        const uint32_t isBroken = Load8(state + kIsShieldBroken);
        // If it fills up on both consoles, the higher of the two values stays
        const bool isHereBetter = shieldThere < shieldHere && isCharging != 0 && ((Load32(data + 276) >> 10) & 1) != 0;
        StoreFloat(data + 252, isHereBetter ? shieldHere : shieldThere);
        Store16(data + 272, mustWait);
        // Bit 11: it fills up over there
        const uint32_t switches = Load32(data + 276);
        Store32(data + 276, isCharging != 0 ? switches | 0x800 : switches & ~0x800u);
        // Something happens only if it breaks now, or is whole again
        answer = Call(ctx, base, object_set_shield_broken, object, isBroken);
    }

    if ((changes & kRegionsBit) != 0)
    {
        // As many regions as on the other console? Give each its damage
        const uint32_t regionCount = CountRegions(Data(ctx, object));
        if (regionCount == Load8(state + kRegionCount))
        {
            for (uint32_t i = 0; int32_t(i) < int32_t(regionCount); i++)
                answer = Call(ctx, base, object_change_regions, object, i, uint32_t(Load8(state + kRegions + i)), 0u);
        }
    }

    if ((changes & kJointsBit) != 0 && Load8(state + kJointCount) == CountJoints(Data(ctx, object)))
    {
        const uint32_t loose = Load16(state + kLooseJoints), broken = Load16(state + kBrokenJoints);
        if (loose != 0 || broken != 0)
        {
            // Break off the parts that are off there, and let the body move again
            Call(ctx, base, object_break_off_parts, object, loose, broken);
            answer = Call(ctx, base, object_set_fixed_in_physics, object, 0u);
        }
    }

    if ((changes & kTeamBit) != 0)
    {
        // No team, or one of the eight
        const uint32_t team = SignedShort(state + kTeam);
        if (team == kNone || team < 8)
            Store16(Data(ctx, object) + 212, team);
    }

    if ((changes & kParentBit) != 0)
    {
        const uint32_t data = Data(ctx, object);
        const uint32_t parentThing = Load32(state + kParent);
        uint32_t parent = kNone;
        bool isGood = true;
        answer = parentThing;
        if (parentThing != kNone)
        {
            // The other object may not have arrived on this console yet
            parent = Call(ctx, base, simulation_entity_get_object, parentThing);
            answer = parent;
            isGood = parent != kNone;
        }
        if (isGood && parent != kNone)
        {
            // A bone that this kind of object doesn't have is not accepted. Each has a matrix of 52 bytes
            const uint32_t bone = Load32(state + kParentBone);
            const uint32_t boneCount = SignedShort(Data(ctx, parent) + 314) / 52;
            isGood = int32_t(bone) >= 0 && int32_t(bone) < int32_t(boneCount);
        }
        if (isGood)
        {
            // Is it another object than now, or the same one but another bone?
            const uint32_t oldParent = Load32(data + 16);
            bool mustDetach = oldParent != kNone;
            bool mustAttach = parent != kNone;
            if (oldParent == parent)
            {
                mustDetach = mustDetach && Signed8(Load8(data + 20)) != Load32(state + kParentBone);
                mustAttach = mustDetach;
            }
            if (mustDetach)
                answer = Call(ctx, base, objects_detach, object);
            if (mustAttach)
            {
                const uint32_t parentData = Data(ctx, parent);
                const uint32_t bones = SignedShort(parentData + 316) + parentData;
                // Would the object hang on itself in the end? Go up from the new one and look
                bool isAboveItself = false;
                for (uint32_t above = parent; above != kNone && !isAboveItself; above = Load32(Data(ctx, above) + 16))
                    isAboveItself = above == object;

                // Where it is in the world: the matrix of the bone turns the place and the two directions that came along
                const uint32_t place = frame.Address(32), up = frame.Address(0), forward = frame.Address(16);
                Call(ctx, base, matrix4x3_transform_point, Load32(state + kParentBone) * 52 + bones, state + kPlaceAtBone, place);
                const uint32_t bone = Load32(state + kParentBone) * 52 + bones;
                TurnDirection(bone, state + kUpAtBone, up);
                TurnDirection(bone, state + kForwardAtBone, forward);
                answer = Call(ctx, base, object_move_and_tell, object, place, forward, up, 0u, 0u);
                if (!isAboveItself)
                {
                    // Hold it at the bone
                    answer = Call(ctx, base, object_attach_to_bone, parent, object, Signed16(Load32(state + kParentBone)));
                    const uint32_t flags = Load32(data + 4);
                    Store32(data + 4, Load8(state + kParentSwitch) != 0 ? flags | 0x4000000 : flags & ~0x4000000u);
                }
            }
        }
    }

    if ((changes & kMarksBit) != 0)
    {
        // Only some kinds of objects have settings for games with several players; the marks are their first word
        const uint32_t known = Call(ctx, base, object_try_and_get_and_verify_type, object, kNone);
        answer = known;
        const uint32_t settingsOffset = known != 0 ? SignedShort(known + 340) : kNone;
        const uint32_t settings = settingsOffset + known;
        const uint32_t marks = Load16(state + kMarks);
        // There are only 12 of them
        if (settingsOffset != kNone && settings != 0 && (marks & 0xF000) == 0)
        {
            // Bit 11: somebody holds it in the map editor. It must not be shown so any more when that player has let go of it
            if ((marks & 0x800) == 0 && (Load16(settings) & 0x800) != 0)
                answer = Call(ctx, base, forge_set_movable, object, 0u);
            Store16(settings, marks);
        }
    }

    const uint32_t data = (changes & kMapNumberBit) != 0 ? Data(ctx, object) : 0;
    if (data != 0)
    {
        const uint32_t number = SignedShort(state + kMapNumber);
        const uint32_t mapVariant = TlsSlot(ctx, tls::kGameEngineGlobals) + 120;
        answer = mapVariant;
        if (number == kNone)
        {
            // No number any more: take it out of the list
            const uint32_t oldNumber = SignedShort(data + 24);
            if (oldNumber != kNone)
                answer = Call(ctx, base, map_variant_remove_object, mapVariant, oldNumber, 0u);
        }
        else if (int32_t(number) < Short(mapVariant + 250) && Load16(data + 22) == 0xFFFF)
        {
            // A number that the map variant has already, for an object that has none at +22: not taken
            Store16(data + 24, kNone);
            return answer;
        }
        Store16(data + 24, number);
    }
    return answer;
})

// Writes into a message what never changes about an object.
//   In:  r3 description: +0 its number in the map, +4 in the map variant, +6 a yes or no, +8 its definition, +12 its seat
//        r4 stream: the message
// (name unconfirmed)
H3_REPLACE_INT(8240C818, shared_object_write_description, {
    constexpr uint32_t kTextObjectDefinitionIndex = 0x82044814;
    const uint32_t description = ctx.r3.u32, stream = ctx.r4.u32;
    GuestFrame frame(ctx, base, 32);
    Call(ctx, base, tag_write_to_message, kTextObjectDefinitionIndex, stream, Load32(description + 8));
    // Write it into the message, each number with as many bits as it needs
    Call(ctx, base, bitstream_write_bool, stream, (Load32(description) != kNone ? 1u : 0u));
    const uint32_t placedNumber = Load32(description);
    // Both numbers only if there are any
    if (placedNumber != kNone)
        Call(ctx, base, bitstream_write_bits, stream, placedNumber, 13u);
    Call(ctx, base, bitstream_write_bool, stream, (SignedShort(description + 4) != kNone ? 1u : 0u));
    const uint32_t variantNumber = SignedShort(description + 4);
    if (variantNumber != kNone)
        Call(ctx, base, bitstream_write_bits, stream, variantNumber, 10u);
    Call(ctx, base, bitstream_write_bool, stream, uint32_t(Load8(description + 6)));
    Call(ctx, base, bitstream_write_bits, stream, Load32(description + 12) + 1, 5u);
    return stream;
})

// Reads from a message what never changes about an object.
//   In:  r3 description: gets {its number in the map, +4 in the map variant, +6 (byte) a yes or no, +8 its definition, +12 its seat}
//        r4 stream: the message
//   Out: r3 = 1 if it is good
// (name unconfirmed)
H3_REPLACE_INT(8240C8E0, shared_object_read_description, {
    constexpr uint32_t kTextObjectDefinitionIndex = 0x82044814;
    const uint32_t description = ctx.r3.u32, stream = ctx.r4.u32;
    GuestFrame frame(ctx, base, 32);
    const uint32_t definition = Call(ctx, base, tag_read_from_message, kTextObjectDefinitionIndex, stream);
    Store32(description + 8, definition);
    // Read it from the message, each number with as many bits as it was written with
    const uint32_t isPlaced = Call(ctx, base, bitstream_read_bool, stream);
    // Both numbers only if there are any
    if (True(isPlaced))
    {
        const uint32_t placedNumber = Call(ctx, base, bitstream_read_bits, stream, 13u);
        Store32(description, placedNumber);
    }
    else
    {
        Store32(description, kNone);
    }
    const uint32_t isInVariant = Call(ctx, base, bitstream_read_bool, stream);
    if (True(isInVariant))
    {
        const uint32_t variantNumber = Call(ctx, base, bitstream_read_bits, stream, 10u);
        Store16(description + 4, variantNumber);
    }
    else
    {
        Store16(description + 4, kNone);
    }
    const uint32_t flag = Call(ctx, base, bitstream_read_bool, stream);
    Store8(description + 6, flag);
    // 0 stands for none, so all others are one higher
    const uint32_t seatAndOne = Call(ctx, base, bitstream_read_bits, stream, 5u);
    Store32(description + 12, seatAndOne - 1);
    // Bad, if more bits were read than the message has, or if there is no such definition
    const uint32_t isInside = int32_t(Load32(stream + 24)) <= int32_t(Load32(stream + 8) << 3) ? 0u : 1u;
    return True(isInside) || Load32(description + 8) == kNone ? 0 : 1;
})

// Tells how many bits the smallest of the changed values of an object takes in a message. (If not even that one fits, nothing needs to be tried.)
//   In:  r4 changesAt: which values are new, one bit for each (ObjectChange in this file)
//        r5 bitsAt: gets the number of bits
// (name unconfirmed)
H3_REPLACE_INT(8240C9D0, shared_object_get_fewest_bits, {
    const uint32_t changesAt = ctx.r4.u32, bitsAt = ctx.r5.u32;
    // The bits of each kind of value in the changes, and how many bits it takes in a message
    struct Size
    {
        uint32_t changes, bits;
    };
    constexpr Size kSizes[] = {{2, 62}, {4, 41}, {8, 22},  // the place, the directions, the size
        {0x10 | 0x20, 43},  // the speed and the spin
        {0x40, 23}, {0x80, 24}, {1, 15},  // health, shield, whether it is dead
        {0x100, 66}, {0x200, 51}, {0x400, 19},  // the regions, the joints, the team
        {0x800, 112}, {0x1000, 26},  // what it is fixed to, marks
        {0x2000, 30}};  // its number in the map variant
    constexpr uint32_t kNothing = 0x7FFFFFFF;
    const uint32_t changes = Load32(changesAt);
    uint32_t fewest = kNothing;
    for (const Size& size : kSizes)
        if ((changes & size.changes) != 0 && size.bits < fewest)
            fewest = size.bits;
    Store32(bitsAt, fewest != kNothing ? fewest : 0);
    return ctx.r3.u32;
})

// Reads the new values of an object from a message. Each has a bit in front of it that says whether it is there.
//   In:  r4 changesAt: the bits of the values that were there are added here
//        r5 state: where the values go
//        r6 stream: the message
//        r7 isShort: 1 if another object is named by its short number
//   Out: r3 = 1 if all are good
// (name unconfirmed)
H3_REPLACE_INT(8240D178, shared_object_read_state, {
    using namespace object_state;
    constexpr uint32_t k10 = 0x82022850, k350 = 0x820265E8, k4 = 0x8202A1A4, k30 = 0x8202AF7C, kMinus1 = 0x82032938,
        k0_03 = 0x82042914;
    const uint32_t changesAt = ctx.r4.u32, state = ctx.r5.u32, stream = ctx.r6.u32, isShort = ctx.r7.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 96);

    const auto readBool = [&]() { return Call(ctx, base, bitstream_read_bool, stream); };
    const auto readBits = [&](uint32_t count) { return Call(ctx, base, bitstream_read_bits, stream, count); };
    // Reads a fraction between two limits that was packed into a few bits
    const auto readFraction = [&](uint32_t bits, uint32_t lowest, uint32_t highest, uint32_t hasExactEnds)
    {
        const uint32_t packed = readBits(bits);
        ctx.f1.f64 = Real(lowest);
        ctx.f2.f64 = Real(highest);
        Call(ctx, base, real_dequantize, packed, 0u, 0u, bits, hasExactEnds);
        return ctx.f1.f64;
    };
    // Reads a speed: a direction, and with some bits how fast
    const auto readSpeed = [&](uint32_t to, uint32_t bits, uint32_t highest)
    {
        ctx.f1.f64 = Real(k0_03);
        ctx.f2.f64 = Real(highest);
        Call(ctx, base, bits_read_speed, stream, 0u, to, 0u, 0u, bits);
    };
    const auto noteChange = [&](uint32_t bit) { Store32(changesAt, Load32(changesAt) | bit); };
    // A fraction with all bits of the exponent set is infinite, or no number at all
    const auto isNumber = [&](uint32_t address) { return (Load32(address) & 0x7F800000) != 0x7F800000; };

    // Anything that can't be right makes all of it bad, but the rest is read all the same
    bool isGood = true;
    if (True(readBool()))
    {
        Store8(state + kIsDead, readBool());
        noteChange(kDeadBit);
    }
    if (True(readBool()))
    {
        // The place within the box of the map, 16 bits for each number
        Call(ctx, base, bitstream_read_point, stream, state + kPlace, 16u, 0u);
        noteChange(kPlaceBit);
        isGood = True(Call(ctx, base, vector3d_is_finite, state + kPlace));
    }
    if (True(readBool()))
    {
        Call(ctx, base, bits_read_axes, stream, 0u, state + kForward, state + kUp);
        noteChange(kDirectionsBit);
        isGood = isGood && True(Call(ctx, base, vectors_are_perpendicular_units, state + kForward, state + kUp));
    }
    if (True(readBool()))
    {
        // One bit for the usual size 1; otherwise 7 bits for 0 to 10
        const bool isUsualSize = True(readBool());
        StoreFloat(state + kScale, isUsualSize ? Real(kOne) : readFraction(7, kZero, k10, 0));
        noteChange(kScaleBit);
        isGood = isGood && isNumber(state + kScale);
    }
    if (True(readBool()))
    {
        // 0.03 to 350, in 10 bits
        readSpeed(state + kSpeed, 10, k350);
        noteChange(kSpeedBit);
        isGood = isGood && True(Call(ctx, base, vector3d_is_finite, state + kSpeed));
    }
    if (True(readBool()))
    {
        // 0.03 to 30, in 8 bits
        readSpeed(state + kSpin, 8, k30);
        noteChange(kSpinBit);
        isGood = isGood && True(Call(ctx, base, vector3d_is_finite, state + kSpin));
    }
    if (True(readBool()))
    {
        // -1 to 1, in 8 bits
        StoreFloat(state + kHealth, readFraction(8, kMinus1, kOne, 1));
        Store8(state + kMayHeal, readBool());
        noteChange(kHealthBit);
        isGood = isGood && isNumber(state + kHealth);
    }
    if (True(readBool()))
    {
        // 0 to 4, in 8 bits
        StoreFloat(state + kShield, readFraction(8, kZero, k4, 1));
        Store8(state + kMayCharge, readBool());
        Store8(state + kIsCharging, readBool());
        Store8(state + kIsShieldBroken, readBool());
        noteChange(kShieldBit);
        isGood = isGood && isNumber(state + kShield);
    }
    if (True(readBool()))
    {
        // There is always room for 16 regions in the message; a region has less than 12 steps of damage
        const uint32_t regionCount = uint8_t(readBits(4));
        Store8(state + kRegionCount, regionCount);
        isGood = isGood && regionCount <= 16;
        for (uint32_t i = 0; i < 16; i++)
        {
            const uint32_t damage = uint8_t(readBits(3));
            Store8(state + kRegions + i, damage);
            isGood = isGood && damage < 12;
        }
        noteChange(kRegionsBit);
    }
    if (True(readBool()))
    {
        // One bit for each joint: first which ones are loose, then which ones are broken
        const uint32_t jointCount = uint8_t(readBits(5));
        Store8(state + kJointCount, jointCount);
        isGood = isGood && jointCount <= 16;
        if (jointCount != 0)
        {
            const uint32_t loose = readBits(jointCount);
            const uint32_t countAgain = Load8(state + kJointCount);
            Store16(state + kLooseJoints, loose);
            Store16(state + kBrokenJoints, readBits(countAgain));
        }
        noteChange(kJointsBit);
    }
    if (True(readBool()))
    {
        // One more than the team, so that 0 means none
        Store16(state + kTeam, readBits(5) - 1);
        noteChange(kTeamBit);
    }
    if (True(readBool()))
    {
        const bool isFixed = True(readBool());
        if (isFixed)
        {
            // The number of the other object: its place in the list, and above it a few bits that change when the place is used again
            if (True(isShort))
            {
                const uint32_t place = readBits(10);
                Store32(state + kSentParent, readBits(4) << 28 | place);
            }
            else
            {
                const uint32_t upper = readBits(16);
                Store32(state + kParent, readBits(11) | upper << 16);
            }
            // The bone, and where the object is, seen from there
            Store32(state + kParentBone, readBits(8));
            Store8(state + kParentSwitch, readBool());
            Call(ctx, base, bitstream_read_point_in_fixed_box, stream, state + kPlaceAtBone, 0u, 16u);
            Call(ctx, base, bits_read_axes, stream, 0u, state + kForwardAtBone, state + kUpAtBone);
        }
        else
        {
            Store32(state + kParent, kNone);
            Store32(state + kSentParent, kNone);
            Store32(state + kParentBone, kNone);
            Store8(state + kParentSwitch, 0);
        }
        noteChange(kParentBit);
    }
    if (True(readBool()))
    {
        Store16(state + kMarks, readBits(12));
        noteChange(kMarksBit);
    }
    if (True(readBool()))
    {
        Store16(state + kMapNumber, readBits(16));
        noteChange(kMapNumberBit);
    }
    // Nothing may have been read behind the end of the message (+24 the bits that were read, +8 its size in bytes)
    return isGood && int32_t(Load32(stream + 24)) <= int32_t(Load32(stream + 8) << 3) ? 1 : 0;
})

// Tells whether two states of an object are near enough to each other. The fractions are set to 0 in both afterwards, so that the rest
// can be compared byte by byte.
//   In:  r3 state: the first one
//        r4 other: the second one
//   Out: r3 = 1 if they are
// (name unconfirmed)
H3_REPLACE_INT(8240D840, shared_object_compare_states, {
    const uint32_t state = ctx.r3.u32, other = ctx.r4.u32;
    constexpr uint32_t k10 = 0x82022850, k350 = 0x820265E8, k4 = 0x8202A1A4, k30 = 0x8202AF7C, kMinus1 = 0x82032938, k0_03 = 0x82042914;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 64);
    // Each part is only compared if all parts before it were the same, but it is set to 0 in both states in any case
    const auto ClearVector = [&](uint32_t at) {
        Copy(other + at, kZeroVector, 12);
        Copy(state + at, other + at, 12);
    };
    const auto ClearNumber = [&](uint32_t at) {
        StoreFloat(other + at, Real(kZero));
        StoreFloat(state + at, Real(kZero));
    };
    const auto IsSameNumber = [&](uint32_t at, uint32_t least, uint32_t most, uint32_t bits, uint32_t hasMiddle) {
        ctx.f1.f64 = Real(state + at);
        ctx.f2.f64 = Real(other + at);
        ctx.f3.f64 = Real(least);
        ctx.f4.f64 = Real(most);
        return True(Call(ctx, base, fractions_are_same_when_packed, 0u, 0u, 0u, 0u, bits, hasMiddle, 0u));
    };
    const auto IsSameSpeed = [&](uint32_t at, uint32_t most, uint32_t bits) {
        ctx.f1.f64 = Real(k0_03);
        ctx.f2.f64 = Real(most);
        return True(Call(ctx, base, velocities_are_same_when_packed, state + at, other + at, 0u, 0u, bits));
    };
    // The place
    bool isSame = True(Call(ctx, base, place_is_same_when_packed, state, other, 0u, 0u));
    ClearVector(0);
    // The two directions
    isSame = isSame && True(Call(ctx, base, axes_are_same_when_packed, state + 12, state + 24, other + 12, other + 24));
    ClearVector(12);
    ClearVector(24);
    // The size, from 0 to 10
    isSame = isSame && IsSameNumber(36, kZero, k10, 7, 0);
    ClearNumber(36);
    // The speed, up to 350, and how it spins, up to 30
    isSame = isSame && IsSameSpeed(40, k350, 10);
    ClearVector(40);
    isSame = isSame && IsSameSpeed(52, k30, 8);
    ClearVector(52);
    // The health and the shield
    isSame = isSame && IsSameNumber(64, kMinus1, kOne, 8, 1);
    ClearNumber(64);
    isSame = isSame && IsSameNumber(72, kZero, k4, 8, 1);
    ClearNumber(72);
    return isSame ? 1 : 0;
})

// Makes an object that the map places, as the map's file says.
//   In:  r3 description: what never changes about it {its number in the map, .., +8 its definition}
//   Out: r3 = the new object, or kNone
// (name unconfirmed)
H3_REPLACE_INT(8240DB30, shared_object_place_by_map, {
    const uint32_t description = ctx.r3.u32;
    GuestFrame frame(ctx, base, 16);
    const uint32_t tag = Load32(description + 8);
    const uint32_t objectKind = SignedShort(TagData(tag));
    const uint32_t kindInfo = Load32(kObjectTypes + (objectKind << 2));
    // The map's file has no list for this kind
    if (Load16(kindInfo + 10) == 0xFFFF)
        return kNone;
    if (Load16(kindInfo + 12) == 0xFFFF)
        return kNone;
    const uint32_t placedNumber = Load32(description);
    const uint32_t listAt = SignedShort(kindInfo + 10);
    const uint32_t scenario = Load32(kScenario);
    if (int32_t(placedNumber) < 0)
        return kNone;
    const uint32_t list = listAt + scenario;
    // Is the number good?
    if (int32_t(placedNumber) >= int32_t(Load32(list)))
        return kNone;
    const uint32_t sizeOfOne = SignedShort(kindInfo + 14);
    const uint32_t paletteAt = SignedShort(kindInfo + 12);
    const uint32_t placedList = Load32(list + 4);
    const uint32_t offset = sizeOfOne * placedNumber;
    const uint32_t placedObject = offset + placedList;
    const uint32_t paletteNumber = SignedShort(placedObject);
    // And its definition in the list of what the map uses?
    if (paletteNumber == kNone)
        return kNone;
    if (int32_t(paletteNumber) < 0)
        return kNone;
    const uint32_t palette = paletteAt + scenario;
    if (int32_t(paletteNumber) >= int32_t(Load32(palette)))
        return kNone;
    return Call(ctx, base, placed_object_make, objectKind, Signed16(placedNumber), placedObject, palette, tag, 0u, 0u, 0u);
})

// Fixes a new object, such as a gun, to its vehicle.
//   In:  r4 object: the new object
//        r5 description: {.., +8 its definition, +12 its place in the list of the vehicle's parts}
//        r6 state: the values {.., +108 the vehicle}
// (name unconfirmed)
H3_REPLACE_INT(8240DC30, shared_object_fix_to_vehicle, {
    const uint32_t object = ctx.r4.u32, description = ctx.r5.u32, state = ctx.r6.u32;
    GuestFrame frame(ctx, base, 48);
    const uint32_t vehicle = Call(ctx, base, simulation_entity_get_object, Load32(state + 108));
    const uint32_t objectData = Data(ctx, object);
    if (vehicle == kNone)
        return vehicle;
    const uint32_t partNumber = Load32(description + 12);
    const uint32_t vehicleData = Data(ctx, vehicle);
    // The model of the vehicle has a list of variants, 56 bytes each {.., +32 how many parts, +36 the parts}, 28 bytes for each
    // part {marker of the vehicle, +4 marker of the part, .., +24 its definition}
    const uint32_t variant = Load8(vehicleData + 186);
    const uint32_t variants = Load32(TagData(Load32(TagData(Load32(vehicleData)) + 64)) + 104);
    if (int32_t(partNumber) < 0)
        return vehicle;
    const uint32_t variantOffset = Signed8(variant) * 56;
    const uint32_t variantInfo = variants + variantOffset;
    // Is it a part of this variant of the vehicle?
    if (int32_t(partNumber) >= int32_t(Load32(variantInfo + 32)))
        return vehicle;
    const uint32_t parts = Load32(variantInfo + 36);
    const uint32_t partOffset = partNumber * 28;
    const uint32_t part = partOffset + parts;
    const uint32_t partTag = Load32(part + 24);
    // And is it still the same definition?
    if (partTag == kNone)
        return vehicle;
    if (partTag != Load32(description + 8))
        return vehicle;
    // Both have markers where they are joined
    const uint32_t attached = Call(ctx, base, object_attach_to_marker, vehicle, Load32(part), object, Load32(part + 4));
    Store32(objectData + 4, Load32(objectData + 4) | 0x4000000);
    Store8(objectData + 215, Load32(description + 12));
    // If both are units, look anew who drives and who shoots
    if ((ShiftBit(Signed8(Load8(vehicleData + 154))) & 0x1003) == 0)
        return attached;
    if ((ShiftBit(Signed8(Load8(objectData + 154))) & 0x1003) == 0)
        return attached;
    return Call(ctx, base, unit_find_driver_and_gunner, vehicle);
})

// Tells how important this event is: as much as possible.
H3_REPLACE_DOUBLE(8240DD60, object_refresh_get_priority, {
    ppc::FlushModeOff flushModeOff(ctx);
    return Real(kOne);
})

// Writes the name of this event as a text.
//   In:  r7 size: how much room there is
//        r8 text: where it goes
H3_REPLACE_INT(8240DD70, object_refresh_print, {
    constexpr uint32_t kTextObjectRefresh = 0x8204731C;
    const uint32_t size = ctx.r7.u32, text = ctx.r8.u32;
    GuestFrame frame(ctx, base, 64);
    return Call(ctx, base, text_print_limited, text, size, kTextObjectRefresh);
})

// Another console wants the place, directions, speed and spin of an object once more: notes them as changed.
//   In:  r5 parts: what stands for the object
//   Out: r3 = 1 if there is such a thing
// (name unconfirmed)
H3_REPLACE_INT(8240DDA0, object_refresh_apply, {
    const uint32_t parts = ctx.r5.u32;
    GuestFrame frame(ctx, base, 16);
    const uint32_t part = Load32(parts);
    if (part == kNone)
        return 0;
    const uint32_t isThere = Call(ctx, base, datum_try_and_get, TlsSlot(ctx, tls::kNetworkEntities), part);
    if (isThere == 0)
        return 0;
    const uint32_t thing = Load32(TlsElement(ctx, tls::kNetworkEntities, part, 16) + 4);
    // 54 stands for 2, 4, 16 and 32
    if (thing != kNone)
        Call(ctx, base, shared_thing_tell_change, thing, 0u, 54u);
    return 1;
})

// Gives an object a new place, directions and speeds that came from another console: at once, or a little in each step, so that it isn't
// seen to jump.
//   In:  r3 the object
//        r4 owner: who moves it, 2 if this console's own reckoning counts for small differences
//        r5 way: 0 not at all, 1 at once, 2 at once but without the directions, otherwise smoothly
//        r6 position: the new place, or 0
//        r7 forward: the new direction forward, or 0
//        r8 up: the new direction up, or 0
//        r9 velocity: the new speed, or 0
//        r10 spin: the new spin, or 0
// (name unconfirmed)
H3_REPLACE_INT(8240E340, object_apply_motion, {
    constexpr uint32_t kSmallestSpeed = 0x820265D0, kSmallestSpin = 0x820334A8;  // squares: 0.06 and 0.01
    const uint32_t object = ctx.r3.u32, owner = ctx.r4.u32, way = ctx.r5.u32, position = ctx.r6.u32, forward = ctx.r7.u32, up = ctx.r8.u32;
    const uint32_t velocity = ctx.r9.u32, spin = ctx.r10.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 288);
    uint32_t answer = object;
    const uint32_t matrix = frame.Address(80);

    if (way == 1)
        Call(ctx, base, object_apply_motion_at_once, object, position, forward, up, velocity, spin);
    else if (way == 2)
        Call(ctx, base, object_apply_motion_at_once, object, position, 0u, 0u, velocity, spin);
    else if (way != 0
        && !True(Call(ctx, base, unit_ignores_motion_from_others, object))
        && (velocity != 0 || spin != 0))
    {
        // Smoothly. What isn't given stays as it is: the matrix has the directions at +4 and +28, and the place at +40
        Call(ctx, base, object_get_world_matrix, object, matrix);
        const uint32_t newPosition = frame.Address(48), newForward = frame.Address(32), newUp = frame.Address(64);
        CopyThree(position != 0 ? position : matrix + 40, newPosition);
        CopyThree(forward != 0 ? forward : matrix + 4, newForward);
        CopyThree(up != 0 ? up : matrix + 28, newUp);
        const uint32_t newVelocity = frame.Address(16), newSpin = frame.Address(0);
        Call(ctx, base, object_get_velocities, object, newVelocity, newSpin);

        // Takes a given speed instead of the present one. If this console's own reckoning counts, a small difference is left alone, unless
        // the object belongs to a player
        const auto take = [&](uint32_t given, uint32_t present, uint32_t smallest)
        {
            if (given == 0)
                return false;
            const double x = Single(Real(given) - Real(present));
            const double y = Single(Real(given + 4) - Real(present + 4));
            const double z = Single(Real(given + 8) - Real(present + 8));
            const bool isBig = Single(x * x + Single(z * z + Single(y * y))) > Real(smallest);
            if (owner == 2 && !isBig && !True(Call(ctx, base, multiplayer_object_get_owner_player, object, 0u)))
                return false;
            CopyThree(given, present);
            return true;
        };
        const bool hasVelocity = take(velocity, newVelocity, kSmallestSpeed);
        const bool hasSpin = take(spin, newSpin, kSmallestSpin);

        // Speeds that also lead to the new place and the new directions
        const uint32_t leadingVelocity = frame.Address(184), leadingSpin = frame.Address(168);
        Call(ctx, base, object_get_correcting_speeds, object, newPosition, newForward, newUp, newVelocity, newSpin, leadingVelocity,
            leadingSpin);
        if (hasVelocity || hasSpin)
            Call(ctx, base, object_set_velocities_and_wake, object, hasVelocity ? leadingVelocity : 0, hasSpin ? leadingSpin : 0);
    }

    if (way != 0)
    {
        // What a player owns is moved in the map variant, too
        answer = Call(ctx, base, multiplayer_object_get_owner_player, object, 0u);
        const uint32_t data = True(answer) ? Data(ctx, object) : 0;
        if (True(answer) && Load16(data + 24) != 0xFFFF)
        {
            // Its entry there: +16 the place, +28 the direction forward, +40 the direction up
            const uint32_t entry = frame.Address(80);
            Call(ctx, base, map_placement_construct, entry);
            const uint32_t mapNumber = SignedShort(data + 24);
            const uint32_t mapVariant = TlsSlot(ctx, tls::kGameEngineGlobals) + 120;
            Call(ctx, base, map_variant_get_object, mapVariant, mapNumber, entry);
            if (position != 0)
                CopyThree(position, entry + 16);
            if (forward != 0 || up != 0)
            {
                CopyThree(forward, entry + 28);
                CopyThree(up, entry + 40);
            }
            answer = Call(ctx, base, map_variant_set_entry, mapVariant, mapNumber, entry, 0u);
        }
    }

    // On a console that only follows: note where it was, and when
    if (Load8(TlsSlot(ctx, kGame) + 20) != simulation::kClient || position == 0)
        return answer;
    const uint32_t data = Data(ctx, object);
    Store32(data + 216, Load32(TlsSlot(ctx, kGameTime) + 12));
    CopyThree(position, data + 220);
    return answer;
})

// Sends an event about some objects to the others, after collecting their numbers.
//   In:  r3 kind: the functions of its kind
//        r4 the event, +16 the numbers
//        r6 bytes: what belongs to it
// (name unconfirmed)
H3_REPLACE_INT(8240E9A0, shared_object_send_event, {
    const double fraction = ctx.f1.f64;
    const uint32_t kind = ctx.r3.u32, event = ctx.r4.u32, bytes = ctx.r6.u32;
    GuestFrame frame(ctx, base, 48);
    const uint32_t count = CallMethod(ctx, base, kind, 12);
    // Copy the numbers of the things
    if (int32_t(count) > 0)
        Call(ctx, base, memory_copy_words, frame.Address(0), event + 16, count << 2);
    ctx.f1.f64 = fraction;
    return Call(ctx, base, shared_thing_get_worth_near_players, count, frame.Address(0), 0u, bytes, 0u);
})

// Writes a definition into a message, as its place in the map's sorted list of definitions.
//   In:  r4 stream: the message
//        r5 tag: the definition, or -1
// (name unconfirmed)
H3_REPLACE_INT(8240EB58, tag_write_to_message, {
    constexpr uint32_t kEntryWordsCompare = 0x82337698;
    const uint32_t stream = ctx.r4.u32, tag = ctx.r5.u32;
    GuestFrame frame(ctx, base, 32);
    uint32_t position = kNone;
    if (tag != kNone)
    {
        Store32(frame.Address(0), tag);
        const uint32_t scenario = Load32(kScenario);
        // Look it up in the list
        if (scenario != 0)
        {
            const uint32_t count = Load32(scenario + 1700);
            if (int32_t(count) > 0)
            {
                position = Call(ctx, base, sorted_list_find, frame.Address(0), Load32(scenario + 1704), count, 4u,
                    kEntryWordsCompare);
            }
        }
    }
    // Write it into the message, each number with as many bits as it needs
    Call(ctx, base, bitstream_write_bits, stream, position + 1, 12u);
    return stream;
})

// Reads a definition from a message, as its place in the map's sorted list of definitions.
//   In:  r4 stream: the message
//   Out: r3 = the definition, or -1
// (name unconfirmed)
H3_REPLACE_INT(8240EBD8, tag_read_from_message, {
    const uint32_t stream = ctx.r4.u32;
    GuestFrame frame(ctx, base, 16);
    // Read it from the message, each number with as many bits as it was written with
    const uint32_t placeAndOne = Call(ctx, base, bitstream_read_bits, stream, 12u);
    const uint32_t position = placeAndOne - 1;
    if (position == kNone)
        return kNone;
    const uint32_t scenario = Load32(kScenario);
    if (scenario == 0)
        return kNone;
    const uint32_t count = Load32(scenario + 1700);
    // Is there such a place in the list?
    if (int32_t(count) <= 0)
        return kNone;
    if (int32_t(position) < 0)
        return kNone;
    if (int32_t(position) >= int32_t(count))
        return kNone;
    return Load32(Load32(scenario + 1704) + (position << 2));
})

// Tells whether the place and speed that another console sends for a character must not be used now, because an animation moves it.
//   In:  r3 the object
//   Out: r3 = 1 if they must not be used
// (name unconfirmed)
H3_REPLACE_INT(8240EC70, unit_ignores_motion_from_others, {
    const uint32_t object = ctx.r3.u32;
    GuestFrame frame(ctx, base, 32);
    const uint32_t objectKind = Load8(ObjectEntry(ctx, object) + 3);
    // Only characters
    if (objectKind != 0)
        return 0;
    const uint32_t data = Data(ctx, object);
    // A dead one: does its state still allow that others move it?
    if (((Load32(data + 276) >> 2) & 1) != 0)
    {
        const uint32_t isMoved = Call(ctx, base, unit_state_ask_at_28, object);
        if (!True(isMoved))
            return 1;
    }
    // Or it is falling dead or landing dead. (What +522 means isn't known)
    const uint32_t isPlaying = Call(ctx, base, unit_plays_animation_79_or_80, object);
    if (True(isPlaying) || Load8(data + 522) != 0)
        return 1;
    return 0;
})

// Puts an object at a new place at once. If it is far away from the old one it jumps, otherwise only its picture moves over smoothly.
//   In:  r3 the object
//        r4 position: the new place, or 0
//        r5 forward: the new direction forward, or 0
//        r6 up: the new direction up, or 0
//        r7 velocity: the new speed, or 0
//        r8 spin: the new spin, or 0
// (name unconfirmed)
H3_REPLACE_INT(8240ED08, object_apply_motion_at_once, {
    const uint32_t object = ctx.r3.u32, position = ctx.r4.u32, forward = ctx.r5.u32, up = ctx.r6.u32, velocity = ctx.r7.u32, spin = ctx.r8.u32;
    constexpr uint32_t kWithWill = 0x1003;  // kinds of objects that move by themselves: characters, vehicles and giants
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 224);
    const uint32_t data = Data(ctx, object);
    bool isSmooth = true;
    if (position != 0)
    {
        // Is it farther than 1 from the old place, or fixed to another object?
        const uint32_t type = Load8(ObjectEntry(ctx, object) + 3), parent = Load32(data + 16);
        const double wayX = Single(Real(position) - Real(data + 84)), wayY = Single(Real(position + 4) - Real(data + 88));
        const double wayZ = Single(Real(position + 8) - Real(data + 92));
        const bool isFar = Single(wayX * wayX + Single(wayZ * wayZ + Single(wayY * wayY))) > Real(kOne);
        // Does a player of this console move it, or the vehicle in which it sits?
        bool isOwn = false;
        const bool isDistributed = Signed8(Load8(TlsSlot(ctx, kGame) + 20)) - simulation::kClient <= 1;
        if (isDistributed && (ShiftBit(Signed8(Load8(data + 154))) & kWithWill) != 0)
        {
            const uint32_t ownPlayer = Load32(data + 380), vehicle = Load32(data + 664);
            const uint32_t player = ownPlayer == kNone && vehicle != kNone ? Load32(Data(ctx, vehicle) + 380) : ownPlayer;
            isOwn = player != kNone && True(Call(ctx, base, player_belongs_to_this_console, player));
        }
        // Only a character that is near, fixed to nothing and not moved here glides there
        isSmooth = !isFar && parent == kNone && !isOwn && type == 0;
    }
    // Smoothly: remember where its picture is now
    if (isSmooth)
    {
        if (position != 0)
        {
            // {bits: 1 the place counts, +4 the old place, ..}
            const uint32_t correction = frame.Address(0);
            SetToZero(correction, 40);
            if (True(Call(ctx, base, object_correction_get, object, correction)))
            {
                Store32(correction, Load32(correction) | 1);
                Store8(data + 214, Load8(data + 214) | 1);
                Copy(correction + 4, data + 84, 12);
                Call(ctx, base, object_correction_set, object, correction);
            }
        }
        if (forward != 0 && up != 0)
            Call(ctx, base, object_correction_begin, object, Data(ctx, object) + 96, Data(ctx, object) + 108);
    }
    else
        Call(ctx, base, object_correction_forget_position, object);
    // Then move it
    Call(ctx, base, object_move_and_tell, object, position, forward, up, 0u, 0u);
    uint32_t leftover = Call(ctx, base, object_set_velocities_and_wake, object, velocity, spin);
    // Characters, vehicles, giants and creatures have to know that it wasn't a movement of their own
    if ((ShiftBit(Load8(ObjectEntry(ctx, object) + 3)) & 0x1803) != 0)
    {
        const uint32_t task = frame.Address(48);
        Store8(task + 1, 0);
        Store8(task, 1);
        Store32(task + 8, kNone);
        Store32(task + 4, motor_tasks::kBipedHandleSimulationWarp);
        leftover = Call(ctx, base, motor_submit_task, object, task);
    }
    // A vehicle: everybody in it has moved too
    if (Load8(ObjectEntry(ctx, object) + 3) != 1)
        return leftover;
    const uint32_t now = Load32(TlsSlot(ctx, kGameTime) + 12);
    // No motion of their own any more (0, 0, 0), from this tick on
    const auto Stop = [&](uint32_t riderData) {
        Store32(riderData + 372, Load32(riderData + 372) | 0x4000000);
        Copy(riderData + 704, kZeroVector, 12);
        Store32(riderData + 792, now);
    };
    // Those that are fixed to it ..
    for (uint32_t child = Load32(data + 12); child != kNone; child = Load32(Data(ctx, child) + 8))
        if ((ShiftBit(Signed8(Load8(Data(ctx, child) + 154))) & kWithWill) != 0)
            Stop(Data(ctx, child));
    // .. and those that sit in it
    const uint32_t riders = frame.Address(0);
    Call(ctx, base, vehicle_passenger_iterator_new, riders, object);
    uint32_t isAnother = Call(ctx, base, object_passenger_iterator_next, riders);
    while (True(isAnother))
    {
        Stop(Data(ctx, Load32(riders + 16)));
        isAnother = Call(ctx, base, object_passenger_iterator_next, riders);
    }
    return isAnother;
})

// Works out speeds that move an object to a new place in a few steps, in addition to its own.
//   In:  r3 the object
//        r4 position: the new place
//        r5 forward: the new direction forward
//        r6 up: the new direction up
//        r7 velocity: its new speed
//        r8 spin: its new spin
//        r9 velocityAt: the speed to use goes here
//        r10 spinAt: the spin to use goes here
// (name unconfirmed)
H3_REPLACE_INT(8240F0E0, object_get_correcting_speeds, {
    const uint32_t object = ctx.r3.u32, position = ctx.r4.u32, forward = ctx.r5.u32, up = ctx.r6.u32, velocity = ctx.r7.u32, spin = ctx.r8.u32,
                   velocityAt = ctx.r9.u32, spinAt = ctx.r10.u32;
    constexpr uint32_t kMostSpeedSquare = 0x82000CF8, kMostSpeed = 0x82022838, kFive = 0x82024264, kShare = 0x820265BC;  // 0.0025, 0.05, 5, 0.9
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 304);
    // From the old place to the new one, as a turn around an axis. A matrix is a scale, three directions and a place (+40)
    const uint32_t way = frame.Address(32), target = frame.Address(112), back = frame.Address(176), angleAt = frame.Address(0),
                   axis = frame.Address(8), turning = frame.Address(96);
    Call(ctx, base, object_get_world_matrix, object, way);
    Call(ctx, base, matrix4x3_from_forward_and_up, target, forward, up);
    Copy(target + 40, position, 12);
    Call(ctx, base, matrix4x3_inverse, way, back);
    Call(ctx, base, matrix4x3_multiply, target, back, way);
    Call(ctx, base, matrix3x3_to_quaternion, way + 4, turning);
    const uint32_t leftover = Call(ctx, base, quaternion_get_axis_angle, turning, angleAt, axis);
    // Makes a speed that is too high smaller in all three directions
    const auto Limit = [](double& first, double& second, double& third, double mostSquare, double most) {
        const double square = Single(first * first + Single(second * second + Single(third * third)));
        if (!(square > mostSquare))
            return;
        const double part = Single(most / Single(std::sqrt(square)));
        first = Single(part * first);
        second = Single(part * second);
        third = Single(part * third);
    };
    // Five times the angle in a second, so that it is done in a few steps, but not more than 1
    const double one = Real(kOne), turn = Single(Real(angleAt) * Real(kFive));
    double spinX = Single(Real(axis) * turn), spinY = Single(Real(axis + 4) * turn), spinZ = Single(Real(axis + 8) * turn);
    Limit(spinY, spinZ, spinX, one, one);
    // 0.9 of the way, but not more than 0.05
    const double share = Real(kShare);
    double x = Single(Real(way + 40) * share), y = Single(Real(way + 44) * share), z = Single(Real(way + 48) * share);
    Limit(x, z, y, Real(kMostSpeedSquare), Real(kMostSpeed));
    // Add its own speeds
    StoreFloat(velocityAt, Single(Real(velocity) + x));
    StoreFloat(velocityAt + 4, Single(Real(velocity + 4) + y));
    StoreFloat(velocityAt + 8, Single(Real(velocity + 8) + z));
    StoreFloat(spinAt, Single(Real(spin) + spinX));
    StoreFloat(spinAt + 4, Single(Real(spin + 4) + spinY));
    StoreFloat(spinAt + 8, Single(Real(spin + 8) + spinZ));
    return leftover;
})

// Writes into a message what a player does: where the player looks and walks, the buttons and weapons.
//   In:  r3 stream: the message
//        r4 input: what the player does, 76 bytes {0 a character without a player or 1 a player, +4 (byte) which player, +8 and +12 the angles of
//        the look, +16 forward, +20 to the side, +24 buttons, +26 the last change of weapons, +28 and +29 the two weapons, +30 kind of grenade,
//        +32 to +35 four switches, +36 aims at something, +40 at what, +72 one more switch}
// (name unconfirmed)
H3_REPLACE_INT(8240F268, player_input_write, {
    constexpr uint32_t kMinusPi = 0x82000C20, kTwoPi = 0x820249C8, kPi = 0x82024F00, kMinus1 = 0x82032938;
    const uint32_t stream = ctx.r3.u32, input = ctx.r4.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 32);
    Call(ctx, base, bitstream_write_bits, stream, Load32(input), 1u);
    // Which player or character
    if (Load32(input) == 1)
        Call(ctx, base, bitstream_write_bits, stream, uint32_t(Load8(input + 4)), 4u);
    // The two angles of the look, 13 and 12 bits
    ctx.f1.f64 = Real(input + 8);
    ctx.f2.f64 = Real(kZero);
    ctx.f3.f64 = Real(kTwoPi);
    const uint32_t yawStep = Call(ctx, base, real_quantize, stream, 0u, 0u, 13u, 0u, 0u);
    Call(ctx, base, bitstream_write_bits, stream, yawStep, 13u);
    const double halfCircle = Real(kPi);
    Store32(stream + 48, Load32(stream + 48) + 13);
    ctx.f1.f64 = Real(input + 12);
    ctx.f2.f64 = Real(kMinusPi);
    ctx.f3.f64 = halfCircle;
    const uint32_t pitchStep = Call(ctx, base, real_quantize, stream, 0u, 0u, 12u, 0u, 0u);
    Call(ctx, base, bitstream_write_bits, stream, pitchStep, 12u);
    const double one = Real(kOne);
    Store32(stream + 48, Load32(stream + 48) + 12);
    const double minusOne = Real(kMinus1);
    // How the player walks, forward and to the side, 5 bits each
    ctx.f1.f64 = Real(input + 16);
    ctx.f2.f64 = minusOne;
    ctx.f3.f64 = one;
    const uint32_t forwardStep = Call(ctx, base, real_quantize, stream, 0u, 0u, 5u, 1u, 0u);
    Call(ctx, base, bitstream_write_bits, stream, forwardStep, 5u);
    Store32(stream + 48, Load32(stream + 48) + 5);
    ctx.f1.f64 = Real(input + 20);
    ctx.f2.f64 = minusOne;
    ctx.f3.f64 = one;
    const uint32_t sideStep = Call(ctx, base, real_quantize, stream, 0u, 0u, 5u, 1u, 0u);
    Call(ctx, base, bitstream_write_bits, stream, sideStep, 5u);
    Store32(stream + 48, Load32(stream + 48) + 5);
    Call(ctx, base, bitstream_write_bool, stream, (uint32_t(Load16(input + 24)) != 0 ? 1u : 0u));
    const uint32_t buttons = Load16(input + 24);
    // The buttons
    if (buttons != 0)
        Call(ctx, base, bitstream_write_bits, stream, buttons, 6u);
    // Weapons and grenades, with 0 for none
    Call(ctx, base, bitstream_write_bits, stream, SignedShort(input + 26) + 1, 5u);
    Call(ctx, base, bitstream_write_bits, stream, Signed8(Load8(input + 28)) + 1, 3u);
    Call(ctx, base, bitstream_write_bits, stream, Signed8(Load8(input + 29)) + 1, 3u);
    Call(ctx, base, bitstream_write_bits, stream, SignedShort(input + 30) + 1, 2u);
    Call(ctx, base, bitstream_write_bool, stream, uint32_t(Load8(input + 32)));
    Call(ctx, base, bitstream_write_bool, stream, uint32_t(Load8(input + 33)));
    Call(ctx, base, bitstream_write_bool, stream, uint32_t(Load8(input + 34)));
    Call(ctx, base, bitstream_write_bool, stream, uint32_t(Load8(input + 35)));
    Call(ctx, base, bitstream_write_bool, stream, uint32_t(Load8(input + 36)));
    // What the player aims at
    if (Load8(input + 36) != 0)
        Call(ctx, base, player_target_write, stream, input + 40);
    Call(ctx, base, bitstream_write_bool, stream, uint32_t(Load8(input + 72)));
    return stream;
})

// Reads from a message what a player does: where the player looks and walks, the buttons and weapons.
//   In:  r3 stream: the message
//        r4 input: gets what the player does, 76 bytes (see player_input_write)
//   Out: r3 = 1 if it is good
// (name unconfirmed)
H3_REPLACE_INT(8240F458, player_input_read, {
    const uint32_t stream = ctx.r3.u32, input = ctx.r4.u32;
    constexpr uint32_t kMinusPi = 0x82000C20, kTwoPi = 0x820249C8, kPi = 0x82024F00, kMinusOneValue = 0x82032938;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 48);
    const auto ReadBits = [&](uint32_t bits) { return Call(ctx, base, bitstream_read_bits, stream, bits); };
    const auto ReadBool = [&] { return Call(ctx, base, bitstream_read_bool, stream); };
    // A fraction was sent as a whole number with some bits
    const auto ReadFraction = [&](uint32_t bits, double lowest, double highest, uint32_t hasExactMiddle) {
        const uint32_t number = ReadBits(bits);
        ctx.f1.f64 = lowest;
        ctx.f2.f64 = highest;
        Call(ctx, base, real_dequantize, number, 0u, 0u, bits, hasExactMiddle);
        return double(ctx.f1.f64);
    };
    // Empty first: nobody, no weapons
    const double zero = Real(kZero), one = Real(kOne), minusOne = Real(kMinusOneValue);
    Call(ctx, base, memory_fill, input, 0u, 76u);
    Store32(input + 48, kNone);
    Store32(input + 52, kNone);
    StoreFloat(input + 40, zero);
    StoreFloat(input + 44, zero);
    Store8(input + 4, 255);
    const uint32_t kind = ReadBits(1);
    Store32(input, kind);
    if (kind == 1)
        Store8(input + 4, ReadBits(4));
    // The two angles of the look, 13 and 12 bits
    StoreFloat(input + 8, ReadFraction(13, zero, Real(kTwoPi), 0));
    StoreFloat(input + 12, ReadFraction(12, Real(kMinusPi), Real(kPi), 0));
    // How the player walks, forward and to the side, 5 bits each. The middle must be exact: standing still
    StoreFloat(input + 16, ReadFraction(5, minusOne, one, 1));
    StoreFloat(input + 20, ReadFraction(5, minusOne, one, 1));
    if (True(ReadBool()))
        Store16(input + 24, ReadBits(6));
    // Weapons and grenades, with 0 for none: a number that tells of a change, the two weapons in the hands, the kind of grenade
    Store16(input + 26, ReadBits(5) - 1);
    Store8(input + 28, ReadBits(3) - 1);
    Store8(input + 29, ReadBits(3) - 1);
    Store16(input + 30, ReadBits(2) - 1);
    // Four buttons
    for (uint32_t i = 0; i < 4; ++i)
        Store8(input + 32 + i, ReadBool());
    // Does the player aim at something, and at what?
    const uint32_t isAiming = ReadBool();
    Store8(input + 36, isAiming);
    const bool isGood = !True(isAiming) || True(Call(ctx, base, player_target_read, stream, input + 40));
    Store8(input + 72, ReadBool());
    // Is all of it possible?
    return isGood && True(Call(ctx, base, player_input_is_valid, input)) ? 1 : 0;
})

// Tells whether what a player does, as it came from another console, is possible at all.
//   In:  r3 input: what the player does, 76 bytes (see player_input_write)
//   Out: r3 = 1 if it is
// (name unconfirmed)
H3_REPLACE_INT(8240F690, player_input_is_valid, {
    const uint32_t input = ctx.r3.u32;
    constexpr uint32_t kMinusHalfPi = 0x82000A18, kHalfPi = 0x82000A90, kTwoPi = 0x820249C8;
    constexpr uint32_t kPlayers = 16, kButtons = 0x3F, kWeapons = 4, kGrenades = 4;
    enum Kind : uint32_t { kForUnit = 0, kForPlayer = 1 };
    ppc::FlushModeOff flushModeOff(ctx);
    // {for whom, +4 (byte) which player, +8 two angles, +16 how they walk (two numbers), +24 (2 bytes) buttons, .., +28 (2 bytes) the weapons in both
    // hands, +30 (2 bytes) the grenade}. For a character without a player the number must be 255
    if (input == 0 || Load32(input) > kForPlayer)
        return 0;
    if (Load32(input) == kForPlayer ? Load8(input + 4) >= kPlayers : Load8(input + 4) != 255)
        return 0;
    // A number can also be "endless" or "not a number": then all bits of its exponent are set
    const auto IsFinite = [&](uint32_t at) { return (Load32(input + at) & 0x7F800000) != 0x7F800000; };
    const auto IsBetween = [&](uint32_t at, double least, double most) { return !(Real(input + at) < least) && !(Real(input + at) > most); };
    if (!IsFinite(8) || !IsFinite(12) || !IsBetween(8, Real(kZero), Real(kTwoPi)) || !IsBetween(12, Real(kMinusHalfPi), Real(kHalfPi)))
        return 0;
    // They walk with a speed of -1 to 1 in both directions
    const double one = Real(kOne);
    if (!IsFinite(16) || !IsFinite(20) || std::fabs(Real(input + 16)) > one || std::fabs(Real(input + 20)) > one)
        return 0;
    if ((Load16(input + 24) & ~kButtons) != 0)
        return 0;
    // The two weapons: -1 for none, or 0 to 3, and not the same one twice
    const int32_t first = Byte(input + 28), second = Byte(input + 29);
    const auto IsPlace = [](int32_t place, uint32_t count) { return place >= -1 && place < int32_t(count); };
    if (!IsPlace(first, kWeapons) || !IsPlace(second, kWeapons) || (first != -1 && first == second))
        return 0;
    return IsPlace(Short(input + 30), kGrenades) ? 1 : 0;
})

// Writes into a message what a player aims at.
//   In:  r3 stream: the message
//        r4 the target: +0 and +4 how much the aiming helps, +8 the object, +12 a part of it, +20 a direction
// (name unconfirmed)
H3_REPLACE_INT(8240F9A8, player_target_write, {
    const uint32_t stream = ctx.r3.u32, target = ctx.r4.u32;
    constexpr uint32_t kSmallAngle = 0x820334A8, kLargest = 0x82022BBC;             // 0.01, 15
    constexpr uint32_t kObject = 8, kPart = 12, kHasDirection = 16, kMark = 17, kDirection = 20;  // in the target
    constexpr uint32_t kShareBits = 4, kShortened = 48;  // the last one: in the stream, counts the bits of numbers that were made shorter
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 48);
    if (Load32(target + kObject) == kNone)
    {
        Call(ctx, base, bitstream_write_bool, stream, 0u);
        return stream;
    }
    Call(ctx, base, bitstream_write_bool, stream, 1u);
    // How much the aiming helps: two fractions from 0 to 1
    const double zero = Real(kZero), one = Real(kOne), first = Real(target), second = Real(target + 4);
    const auto WriteShare = [&](double share) {
        ctx.f1.f64 = share > zero ? share : zero;
        ctx.f2.f64 = zero;
        ctx.f3.f64 = one;
        Call(ctx, base, bitstream_write_bits, stream, Call(ctx, base, real_quantize, stream, 0u, 0u, kShareBits, 0u, 0u), kShareBits);
        Store32(stream + kShortened, Load32(stream + kShortened) + kShareBits);
    };
    WriteShare(first);
    WriteShare(second);
    // The object by its short number: 10 and 4 bits
    const uint32_t thing = Load32(target + kObject);
    Call(ctx, base, bitstream_write_bits, stream, thing & 0x3FF, 10u);
    Call(ctx, base, bitstream_write_bits, stream, thing >> 28, 4u);
    // Which part of it, if one is known
    Call(ctx, base, bitstream_write_bool, stream, Load32(target + kPart) != kNone ? 1u : 0u);
    if (const uint32_t part = Load32(target + kPart); part != kNone)
        Call(ctx, base, bitstream_write_bits, stream, part, 5u);
    Call(ctx, base, bitstream_write_bool, stream, uint32_t(Load8(target + kMark)));
    // And the direction
    Call(ctx, base, bitstream_write_bool, stream, uint32_t(Load8(target + kHasDirection)));
    if (Load8(target + kHasDirection) == 0)
        return stream;
    ctx.f1.f64 = Real(kSmallAngle);
    ctx.f2.f64 = Real(kLargest);
    return Call(ctx, base, bitstream_write_vector, stream, 0u, target + kDirection, 0u, 0u, 8u);
})

// Reads from a message what a player aims at.
//   In:  r3 stream: the message
//        r4 target: filled in here: +0 and +4 how much the aiming helps, +8 the object, +12 a part of it, +20 a direction
//   Out: r3 = 1 if it is good
// (name unconfirmed)
H3_REPLACE_INT(8240FB00, player_target_read, {
    constexpr uint32_t k15 = 0x82022BBC, k0_01 = 0x820334A8;
    const uint32_t stream = ctx.r3.u32, target = ctx.r4.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 48);
    // Empty 32 bytes
    SetToZero(target, 32);
    Store32(target + 8, kNone);
    Store32(target + 12, kNone);
    const uint32_t hasTarget = Call(ctx, base, bitstream_read_bool, stream);
    // There is one
    if (True(hasTarget))
    {
        const double zero = Real(kZero);
        const double one = Real(kOne);
        const uint32_t firstBits = Call(ctx, base, bitstream_read_bits, stream, 4u);
        ctx.f1.f64 = zero;
        ctx.f2.f64 = one;
        Call(ctx, base, real_dequantize, firstBits, 0u, 0u, 4u, 0u);
        const double first = ctx.f1.f64;
        StoreFloat(target, first);
        const uint32_t secondBits = Call(ctx, base, bitstream_read_bits, stream, 4u);
        ctx.f1.f64 = zero;
        ctx.f2.f64 = one;
        Call(ctx, base, real_dequantize, secondBits, 0u, 0u, 4u, 0u);
        const double second = ctx.f1.f64;
        StoreFloat(target + 4, second);
        // The object by its short number: 10 and 4 bits
        const uint32_t lowBits = Call(ctx, base, bitstream_read_bits, stream, 10u);
        const uint32_t highBits = Call(ctx, base, bitstream_read_bits, stream, 4u);
        const uint32_t high = highBits << 28;
        Store32(target + 8, high | lowBits);
        // Which part of it, if that is known
        const uint32_t hasPart = Call(ctx, base, bitstream_read_bool, stream);
        if (True(hasPart))
        {
            const uint32_t part = Call(ctx, base, bitstream_read_bits, stream, 5u);
            Store32(target + 12, part);
        }
        // A switch, and the direction from which it is seen
        const uint32_t flag1 = Call(ctx, base, bitstream_read_bool, stream);
        Store8(target + 17, flag1);
        const uint32_t hasDirection = Call(ctx, base, bitstream_read_bool, stream);
        Store8(target + 16, hasDirection);
        if (True(hasDirection))
        {
            ctx.f1.f64 = Real(k0_01);
            ctx.f2.f64 = Real(k15);
            Call(ctx, base, bits_read_speed, stream, 0u, target + 20, 0u, 0u, 8u);
        }
        return (((high | lowBits) + 1) != 0 ? 1u : 0u);
    }
    return 1;
})
