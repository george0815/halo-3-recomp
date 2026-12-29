// More small functions from many places: connections, sounds, command scripts, texts, packed map variants, and objects in
// the physics.
//
// They call other functions of the game or change its memory, in the same order as the original.
// H3Native/README.md explains how to read these functions; names are guesses.

#include "cseries/ppc_float.h"
#include "game/game_state_layout.h"
#include "guest_call.h"
#include "objects/object_reads.h"
#include "replace.h"
#include "types/character_names.h"
#include "types/simulation_kinds.h"
#include "types/variables_levels.h"
#include "types/variables_matches.h"
#include "types/variables_menus.h"
#include "types/variables_network.h"
#include "types/variables_objects.h"
#include "types/variables_program.h"
#include "types/variables_sound.h"

#include <cmath>
#include <cstdint>
#include <cstring>
#include <optional>

namespace simulation = h3::native::simulation;  // how this console works together with others

H3_GAME_FUNCTION(820807A0, game_is_playback);
H3_GAME_FUNCTION(82082070, csstrncpy);
H3_GAME_FUNCTION(82085528, datum_delete);
H3_GAME_FUNCTION(8208A4C8, user_is_signed_in);
H3_GAME_FUNCTION(820932E8, wanted_file_get_state);
H3_GAME_FUNCTION(8209B148, game_acos);  // acos
H3_GAME_FUNCTION(820A8988, object_changed);
H3_GAME_FUNCTION(820C2288, actor_test_danger);
H3_GAME_FUNCTION(820E2C20, object_wake);
H3_GAME_FUNCTION(820E2EC0, bodies_refresh_filter);
H3_GAME_FUNCTION(820FA378, sound_packed_value_get);
H3_GAME_FUNCTION(820FA480, sound_get_nondeterministic_value);
H3_GAME_FUNCTION(820FA4F8, sound_permutation_pick_random);
H3_GAME_FUNCTION(820FA6F0, sound_permutation_bits_store);
H3_GAME_FUNCTION(820FAA18, sound_data_request);
H3_GAME_FUNCTION(82103460, resources_make_room);
H3_GAME_FUNCTION(82106F78, effect_location_get_cluster);
H3_GAME_FUNCTION(82112470, object_is_affected_by_phantom_volumes);
H3_GAME_FUNCTION(82123978, connections_adjust_speeds);
H3_GAME_FUNCTION(82126758, players_activity_flag_update);
H3_GAME_FUNCTION(82129A18, sound_is_xma);
H3_GAME_FUNCTION(82129AA8, sound_set_class_byte);
H3_GAME_FUNCTION(82137990, decoded_sound_drop_first_recording);
H3_GAME_FUNCTION(82137AA8, recording_use_ended);
H3_GAME_FUNCTION(82137B38, decoded_sound_feed);
H3_GAME_FUNCTION(82147618, device_begin_command_part);
H3_GAME_FUNCTION(821963B0, actor_get_direction_to_goal);
H3_GAME_FUNCTION(821AB440, utf8_string_to_wide);
H3_GAME_FUNCTION(821BBB58, object_rebuild_physics);
H3_GAME_FUNCTION(821BBC80, objects_delete_physics_bodies);
H3_GAME_FUNCTION(821BFDB0, string_table_find);
H3_GAME_FUNCTION(821BFE40, wide_string_copy_256);
H3_GAME_FUNCTION(821F6820, kind_set_number_if_allowed);
H3_GAME_FUNCTION(821F6888, sound_pitch_range_get_permutation_byte);
H3_GAME_FUNCTION(822114B0, statistics_get_step);
H3_GAME_FUNCTION(82211560, user_get_experience);
H3_GAME_FUNCTION(8231CAC0, object_parts_end_drawing);
H3_GAME_FUNCTION(82335928, object_attachment_add);
H3_GAME_FUNCTION(823A1600, session_is_host);
H3_GAME_FUNCTION(823A2EC8, session_setting_set);
H3_GAME_FUNCTION(823ADA60, network_message_unpack);
H3_GAME_FUNCTION(823D20F0, shared_object_release);
H3_GAME_FUNCTION(823DA2E8, connection_close);
H3_GAME_FUNCTION(823DA388, connection_update_address);
H3_GAME_FUNCTION(823DA470, connection_update_channel);
H3_GAME_FUNCTION(823DA928, connection_check_quality);
H3_GAME_FUNCTION(823DAAB0, connection_update_measuring);
H3_GAME_FUNCTION(823DADA0, connection_should_end);
H3_GAME_FUNCTION(823DAF28, connection_update_beginning);
H3_GAME_FUNCTION(823ED6C8, session_parameter_set_number);
H3_GAME_FUNCTION(82411610, countdown_note);
H3_GAME_FUNCTION(824FBC70, actor_put_command_script_first);  // cs_stack_command_script
H3_GAME_FUNCTION(824FCD58, command_script_ask_orders);
H3_GAME_FUNCTION(82562330, actor_recent_value_add);
H3_GAME_FUNCTION(8258F280, game_strncmp);  // strncmp

namespace
{
    using namespace h3::native::vars;
    namespace characters = h3::native::characters;  // the kinds of characters
    namespace objects = h3::native::objects;
    namespace ppc = h3::native::cseries::ppc;
    namespace tls = h3::native::game::tls;
    using h3::native::Call;
    using h3::native::GuestFrame;
    using objects::Load16;
    using objects::Load32;
    using objects::Load8;
    using objects::Single;

    constexpr uint32_t kNone = 0xFFFFFFFF;

    // Reads a float from the game's memory
    double Real(uint32_t address) { return double(objects::LoadFloat(address)); }
    // Reads a 16-bit number that can be below 0
    int32_t Short(uint32_t address) { return int16_t(Load16(address)); }
    // An object's entry in the table of all objects: 16 bytes, with its type at +3 and the address of its data at +12
    uint32_t Header(const PPCContext& ctx, uint32_t object)
    {
        return Load32(objects::TlsSlot(ctx, tls::kObjects) + 68) + ((object << 4) & 0x000FFFF0);
    }
    // An object's data: where it is, how fast it moves, what it belongs to, and so on
    uint32_t Data(const PPCContext& ctx, uint32_t object) { return Load32(Header(ctx, object) + 12); }

    // An element of the data array at `array`, `size` bytes each.
    uint32_t Element(uint32_t array, uint32_t handle, uint32_t size)
    {
        return Load32(array + 68) + (handle & 0xFFFF) * size;
    }

    void Store8(uint32_t address, uint32_t value) { h3::GuestRef<uint8_t>(address) = uint8_t(value); }
    void Store16(uint32_t address, uint32_t value) { h3::GuestRef<uint16_t>(address) = uint16_t(value); }
    void Store32(uint32_t address, uint32_t value) { h3::GuestRef<uint32_t>(address) = value; }

    bool True(uint32_t result) { return (result & 0xFF) != 0; }

    // An element of one of the game's tables: which slot has the table, which element, and how large each one is
    uint32_t TlsElement(const PPCContext& ctx, uint32_t slot, uint32_t handle, uint32_t size)
    {
        return Element(objects::TlsSlot(ctx, slot), handle, size);
    }

    uint32_t Actor(const PPCContext& ctx, uint32_t handle) { return TlsElement(ctx, tls::kActors, handle, 2700); }

    void Copy12(uint32_t to, uint32_t from)
    {
        for (uint32_t i = 0; i < 12; i += 4)
            Store32(to + i, Load32(from + i));
    }

    // The entry of a sound that plays, in the file with what is known about all sounds: its definition says where its
    // own begin, and the sound says which of them
    uint32_t SoundEntry(uint32_t sound)
    {
        uint32_t tables = Load32(kSoundTags);  // the file with what is known about all sounds; +4 which way its numbers are stored
        uint32_t definition = objects::RawTagAddress(Load32(sound + 12));
        // From table to table: definition -> pitch range (12 bytes) -> permutation (16 bytes) -> piece (20 bytes)
        uint32_t range = uint32_t(Short(definition + 6) + int8_t(Load8(sound + 164)));
        // The lower 20 bits with their sign: shifting up and down by 12 drops the others
        int32_t first = int32_t(Load32(Load32(tables + 64) + range * 12 + 8) << 12) >> 12;
        uint32_t permutation = uint32_t(first + int8_t(Load8(sound + 165)));
        uint32_t entry = Load32(Load32(tables + 76) + permutation * 16 + 8) + uint32_t(Short(sound + 166));
        return Load32(tables + 152) + entry * 20;
    }
}

// Goes on with the 32 network connections: sends, looks what has arrived, and drops those that are lost.
//   In:  nothing
//   Out: r3 is what the last function left
// (name unconfirmed)
H3_REPLACE_INT(821238A8, network_connections_update, {
    uint32_t world = Load32(kNetworkConnections);
    // The original leaves its argument on the stack
    Store32(ctx.r1.u32 + 20, ctx.r3.u32);  // its argument's place on the stack
    GuestFrame frame(ctx, base, 32);
    for (uint32_t i = 0; i < 32; ++i)
    {
        uint32_t state = world + 2728 + i * 4328;
        // Not in use
        if (Load32(state) == 0)
            continue;
        // Has it been silent for too long (reason 14)?
        if (Load8(state + 9) == 0 && True(Call(ctx, base, connection_should_end, world, i, 14u)))
            Call(ctx, base, connection_close, world, i);
        if (Load32(state) == 0)
            continue;
        // One step after the other
        Call(ctx, base, connection_update_address, world, i);
        Call(ctx, base, connection_update_channel, world, i);
        Call(ctx, base, connection_update_beginning, world, i);
        Call(ctx, base, connection_check_quality, world, i);
        Call(ctx, base, connection_update_measuring, world, i);
    }
    Call(ctx, base, connections_adjust_speeds, world);
    return Call(ctx, base, players_activity_flag_update, world);
})

// Makes what is attached to a new object by its definition: lights, sounds, smoke.
//   In:  r3 object
//   Out: r3 is what the last function left, or the object
// (name unconfirmed)
H3_REPLACE_INT(820FC488, object_new_attachments, {
    uint32_t object = ctx.r3.u32, data = Data(ctx, object), definition = objects::RawTagAddress(Load32(data)), result = object;
    Store32(data + 232, kNone);
    for (int32_t i = 0; i < int32_t(Load32(definition + 200)); i = int16_t(i + 1))
    {
        // Which of four kinds is it? (64 bytes for each in the table)
        uint32_t attachment = Load32(definition + 204) + uint32_t(i) * 16, kind = 0;
        while (kind < 4 && Load32(kAttachmentKinds + kind * 64) != Load32(attachment))
            ++kind;
        result = Call(ctx, base, object_attachment_add, object, kind < 4 ? kind : kNone, Load32(attachment + 12));
    }
    return result;
})

// Lets go of a sound that was in use.
//   In:  r4 reference {+0 slot, +4 sound}, or 0
//   Out: r3 as it came, or what the last function left
// (name unconfirmed)
H3_REPLACE_INT(821378B8, looping_sound_release, {
    uint32_t reference = ctx.r4.u32;
    if (reference == 0)
        return ctx.r3.u32;
    int32_t index = int32_t(Load32(reference));
    // There is no such slot
    if (index < 0 || index >= int32_t(Load32(kSoundVoices + 6312)))
        return ctx.r3.u32;
    uint32_t sound = Load32(reference + 4), slot = kSoundVoices + 40 + uint32_t(index) * 32;
    uint32_t result = Call(ctx, base, decoded_sound_drop_first_recording, slot, sound);
    // One user less
    uint32_t users = Element(Load32(kSoundPieces), Load32(sound + 8), 40) + 3;  // an array of things that are linked, 40 bytes each
    if (Load8(users) != 0)
        Store8(users, Load8(users) - 1);
    // Flags 4 and 8: it is still needed for something else
    if ((Load16(slot + 2) & 0xC) != 0)
        return result;
    return Call(ctx, base, decoded_sound_feed, slot);
})

// Finds an actor's record for a script that commands it, or makes one.
//   In:  r3 actor {+2688 the first record}; r4 script; r5 1 to make one if there is none
//   Out: r3 = the record, or NONE
// (name unconfirmed)
H3_REPLACE_INT(820D5140, actor_find_command_script, {
    uint32_t actor = ctx.r3.u32, script = ctx.r4.u32, create = ctx.r5.u32;
    // Its records hang on one another: +12 which script, +16 the next one
    for (uint32_t handle = Load32(Actor(ctx, actor) + 2688); handle != kNone;)
    {
        uint32_t element = TlsElement(ctx, tls::kCommandScripts, handle, 392);
        if (Load32(element + 12) == script)
            return handle;
        handle = Load32(element + 16);
    }
    // There is none
    if (!True(create))
        return kNone;
    // Make one, and mark it as not begun
    uint32_t handle = Call(ctx, base, actor_put_command_script_first, actor, kNone, script);
    if (handle != kNone)
        Store8(TlsElement(ctx, tls::kCommandScripts, handle, 392) + 20, 0);
    return handle;
})

// Gives a text of the game in the player's language.
//   In:  r3 list of texts, or NONE; r4 which text (a string id); r5 language; r6 where to put it (16 bits for each
//        letter)
//   Out: r3 = 1, or 0 when there is no such text
// (name unconfirmed)
H3_REPLACE_INT(821BF968, string_list_get_text, {
    uint32_t list = ctx.r3.u32, id = ctx.r4.u32, language = ctx.r5.u32, out = ctx.r6.u32;
    // Only the language that is loaded
    if (list == kNone || language != Load32(kLoadedLanguage))
        return 0;
    uint32_t table = Load32(kGameGlobalsTag) + language * 68 + 444, definition = objects::RawTagAddress(list);
    if (Load32(table + 64) == 0)
        return 0;
    // The list says for each language which entries are its own
    uint32_t range = definition + 32 + language * 4;
    uint32_t text = Call(ctx, base, string_table_find, table, id, uint32_t(Short(range)), uint32_t(Short(range + 2)));
    if (text == 0)
        return 0;
    // The texts are stored as UTF-8 (one to three bytes for each letter)
    GuestFrame frame(ctx, base, 544);
    Call(ctx, base, utf8_string_to_wide, text, frame.Address(0), 256u);
    Call(ctx, base, wide_string_copy_256, out, frame.Address(0));
    return 1;
})

// Keeps what is shown about the players at this console (their rank) up to date when one signs in or out.
//   In:  nothing
//   Out: r3 is what the last function left
// (name unconfirmed)
H3_REPLACE_INT(8208EA58, local_user_profiles_update, {
    uint32_t result = ctx.r3.u32;
    GuestFrame frame(ctx, base, 96);
    uint32_t profile = frame.Address(0);
    for (uint32_t i = 0; i < 4; ++i)
    {
        uint32_t user = kConsoleUsers + i * 2512, entry = kUserRanks + i * 16;  // the players at this console, 2512 bytes each
        result = Call(ctx, base, user_is_signed_in, user);
        // Signed in, and with a controller?
        uint32_t there = True(result) && Load16(user + 2) != 0xFFFF ? 1 : 0;
        // Nothing has changed
        if (there == Load8(entry + 12))
            continue;
        if (there == 0)
        {
            Store8(entry + 12, 0);
            continue;
        }
        // Get their experience, and from that the rank
        result = Call(ctx, base, user_get_experience, i, profile);
        if (!True(result))
            continue;
        result = Call(ctx, base, statistics_get_step, profile);
        uint32_t value = Load32(profile);
        // Write it into the player's line, and that it is known now
        Store32(entry, result);
        Store8(entry + 12, 1);
        Store32(entry + 4, value);
    }
    return result;
})

// Whether an actor wants to avoid an enemy or a danger, because of which it can't stay where it is.
//   In:  r3 actor {+1488 the place it shoots from}; r4 passed on
//   Out: r3 = 3 (yes) or 0
// (name from the game's own list of behaviors: "avoid")
H3_REPLACE_INT(820C3578, behavior_avoid_wants, {
    uint32_t actor = ctx.r3.u32;
    GuestFrame frame(ctx, base, 48);
    // Three answers, one byte each
    uint32_t answers = frame.Address(0);
    ctx.f1.f64 = Real(0x8202251C);  // 0.0
    if (!True(Call(ctx, base, actor_test_danger, actor, 0u, answers, answers + 1, answers + 2, 0u, 0u)))
        return 0;
    bool first = Load8(answers) != 0, second = Load8(answers + 1) != 0, third = Load8(answers + 2) != 0;
    // Remember that the place was no good, so that it isn't chosen again at once
    if (first || (third && !second))
    {
        uint32_t place = Load32(Actor(ctx, actor) + 1488);
        if (place != Load32(0x8272D274))  // "none", as a place to shoot from
            Call(ctx, base, actor_recent_value_add, actor, place, 1u);
    }
    return second || third ? 3u : 0u;
})

// Lets the memory of a sound go, if it is held.
//   In:  r3 sound {+4 flags}
//   Out: r3 is what the last function left, or the sound
// (name unconfirmed)
H3_REPLACE_INT(820FA848, sound_release_permutation, {
    uint32_t sound = ctx.r3.u32;
    if ((Load16(sound + 4) & 2) == 0)
        return sound;
    uint32_t result = Call(ctx, base, recording_use_ended, SoundEntry(sound));
    // 0xFFFD turns flag 2 off
    Store16(sound + 4, Load16(sound + 4) & 0xFFFD);
    return result;
})

// Writes a mark into the GPU's commands, so that the CPU can see how far the GPU has come.
//   In:  r3 device; r4 which of the marker's two words
//   Out: r3 is what the last function left, or the device
// (name unconfirmed)
H3_REPLACE_INT(82192B70, device_submit_frame_marker, {
    uint32_t device = ctx.r3.u32, result = device;
    // Only in mode 2
    if (Load32(device + 21632) != 2)
        return result;
    // There are three (after number 3 comes 0). If the next one is still in use, leave it
    uint32_t next = Load32(device + 21640) == 3 ? 0 : Load32(device + 21640) + 1;
    if (next == Load32(device + 21636))
        return result;
    uint32_t marker = next * 2 + (ctx.r4.u32 == 0 ? 1 : 0), position = Load32(device + 48);
    // The buffer for commands is full: send it off and take a new one
    if (position > Load32(device + 56))
        position = result = Call(ctx, base, device_begin_command_part, device);
    // A command for the GPU: when you get here, write 0xDEADBEEF to this address
    Store32(position + 4, 0xC0025800);
    Store32(position + 8, 0x80000003);
    uint32_t address = Load32(device + 21628) + marker * 4;
    Store32(position + 12, ((((address >> 20) + 512) & 0x1000) + (address & 0x1FFFFFFF)) | 2);  // its physical address
    Store32(position + 16, 0xDEADBEEF);
    Store32(device + 48, position + 16);
    return result;
})

// Holds on to the memory of a sound, so that it isn't thrown out.
//   In:  r3 sound {+4 flags}
//   Out: r3 is what the last function left, or the sound
// (name unconfirmed)
H3_REPLACE_INT(820FAB50, sound_hold_permutation, {
    uint32_t sound = ctx.r3.u32;
    // Held already
    if ((Load16(sound + 4) & 2) != 0)
        return sound;
    Store16(sound + 4, Load16(sound + 4) | 2);
    return Call(ctx, base, sound_data_request, kNone, SoundEntry(sound), 2u);
})

// Notes on what surface something is that touches the ground: which cluster, and where.
//   In:  r3 record {+96 cluster, +99 flags, +100 position}; r4 body; r5 {which shape, which contact}; r6 position
//   Out: r3 is what the last function left, or the record
// (name unconfirmed)
H3_REPLACE_INT(8210D6E0, decal_set_surface, {
    uint32_t decal = ctx.r3.u32, bsp = ctx.r4.u32, location = ctx.r5.u32, result = decal;
    int32_t group = Short(location);
    uint32_t structures = Load32(kPhysicsBodies);  // the physics bodies, 144 bytes each
    Copy12(decal + 100, ctx.r6.u32);
    bool flag = false;
    // It touches nothing: use the standard one
    if (group == -1)
        Store16(decal + 96, Load16(kUsualMaterial));  // what is taken when nobody says
    else
    {
        GuestFrame frame(ctx, base, 32);
        // The body's shapes have 72 bytes each, their contacts 68
        uint32_t groups = Load32(Element(structures, bsp, 144) + 32);
        uint32_t surface = Load32(groups + uint32_t(group) * 72) + uint32_t(Short(location + 2)) * 68;
        result = Call(ctx, base, effect_location_get_cluster, frame.Address(0), surface);
        Store16(decal + 96, Load16(result));
        // Does it touch an object?
        flag = Load32(surface + 8) != kNone;
    }
    Store8(decal + 99, flag ? Load8(decal + 99) | 1 : Load8(decal + 99) & ~1u);
    return result;
})

// Works out how much is heard of a noise that covers a range of tones. An ear hears three ranges.
//   In:  r3 kind of ear; r4 {+0 from, +4 to, +8 scale, +12 offset}
//   Out: f1 = the result
// (name unconfirmed: the meaning is a guess)
H3_REPLACE_FLOAT(82139D38, sound_function_evaluate, {
    ppc::FlushModeOff flushModeOff(ctx);
    uint32_t input = ctx.r4.u32, ranges = Load32(0x82033370 + ctx.r3.u32 * 4);
    double from = Real(input), to = Real(input + 4), zero = Real(0x8202251C);  // 0.0
    double parts[3];
    for (uint32_t i = 0; i < 3; ++i)
    {
        // How much of the range do the two have in common?
        double low = Real(ranges + i * 8), high = Real(ranges + i * 8 + 4);
        if (!(to > high))
            high = to;
        if (from > low)
            low = from;
        double part = Single(high - low);
        parts[i] = part > zero ? part : zero;
    }
    double offset = Real(input + 12), sum = Single(Single(parts[2] + parts[1]) + parts[0]);
    double value = Single(sum * Real(0x820008D4) - offset);  // 0.3183099
    return float(value * Real(input + 8) + offset);
})

// Gives the map variant (a map changed in Forge) in packed form, to send it to the other consoles.
//   In:  r3 session; r4 where to put the address, or 0; r5 where to put the size, or 0
//   Out: r3 = what kind of data there is (2: a variant)
// (name unconfirmed)
H3_REPLACE_INT(82093568, map_variant_get_packed, {
    uint32_t session = ctx.r3.u32, out = ctx.r4.u32, outSize = ctx.r5.u32;
    uint32_t packed = session + 0xEFC4, packedSize = session + 0xEFC8;
    GuestFrame frame(ctx, base, 80);
    uint32_t data = frame.Address(0), size = frame.Address(4);
    Store32(size, 0);
    Store32(data, 0);
    uint32_t kind = Call(ctx, base, wanted_file_get_state, session, data, size);
    // There is none
    if (kind != 2 || Load32(data) == 0)
    {
        Store32(packed, 0);
        Store32(packedSize, 0);
    }
    // Only pack it when it has changed. 0x6D766172 is the text 'mvar'
    else if (Load32(session + 0xEFC0) != Load32(session + 1676))
        Store32(packed, Call(ctx, base, network_message_unpack, Load32(data), Load32(size), 0x6D766172u, 12u, 0u, packedSize));
    if (out != 0)
        Store32(out, Load32(packed));
    if (outSize != 0)
        Store32(outSize, Load32(packed) != 0 ? Load32(packedSize) : 0u);
    return kind;
})

// Keeps the direction in which an actor looks while it walks: if nothing else is wanted, along its path.
//   In:  r3 actor {+1512 how much it matters, +1516 at what it looks}
//   Out: r3 is what the last function left, or the address of +1516
// (name unconfirmed)
H3_REPLACE_INT(820B8918, actor_update_path_destination, {
    uint32_t handle = ctx.r3.u32, actor = Actor(ctx, handle), destination = actor + 1516, result = destination;
    bool found = false;
    // Nothing is wanted: look in the direction at +940
    if (Load32(destination) == 0 && Load8(actor + 1836) == 0)
    {
        Store16(actor + 1512, 3);
        Store32(destination, 5);
        Copy12(destination + 4, actor + 940);
    }
    // Something that matters (4 and up): work out where that is
    else if (Short(actor + 1512) >= 4 && Load16(actor + 4) != characters::kPureFormStealth)
    {
        result = Call(ctx, base, actor_get_direction_to_goal, destination, handle, 3u, 0u, actor + 2068, 0u, 0u);
        found = True(result);
    }
    // Flag 2 says whether +2068 has the direction
    uint32_t flags = Load32(actor + 1720);
    Store32(actor + 1720, found ? flags | 2 : flags & ~2u);
    return result;
})

// Tells the network that an object is gone.
//   In:  r3 object {+208 its entry in the network}
//   Out: r3 is what the last function left, or the object
// (name unconfirmed)
H3_REPLACE_INT(820FCC10, object_delete_simulation_entity, {
    uint32_t object = ctx.r3.u32;
    // Only the host of a network game does that
    if (Load8(objects::TlsSlot(ctx, tls::kGameGlobals) + 20) != simulation::kHost)
        return object;
    uint32_t data = Data(ctx, object), entity = Load32(data + 208);
    if (entity == kNone)
        return object;
    // Not while a film plays
    if (!True(Call(ctx, base, game_is_playback)))
    {
        uint32_t known = Load32(Load32(objects::TlsSlot(ctx, tls::kNetworkEntities) + 68) + ((entity << 4) & 0x000FFFF0) + 4);
        if (known != kNone)
            Call(ctx, base, shared_object_release, known);
    }
    // Delete the entry
    Call(ctx, base, datum_delete, objects::TlsSlot(ctx, tls::kNetworkEntities), Load32(data + 208));
    return Call(ctx, base, object_parts_end_drawing, object, Load32(data + 208));
})

// Takes an object out of the physics simulation, with all its bodies if wanted.
//   In:  r3 object; r4 1 for all of it
//   Out: r3 is what the last function left
// (name unconfirmed)
H3_REPLACE_INT(821BBDA0, object_remove_physics, {
    uint32_t object = ctx.r3.u32, whole = ctx.r4.u32, data = Data(ctx, object);
    // Only for objects that some areas act on
    uint32_t isAffectedByPhantomVolumes = Call(ctx, base, object_is_affected_by_phantom_volumes, kNone, Load32(data));
    if (!True(isAffectedByPhantomVolumes))
        return isAffectedByPhantomVolumes;
    if (!True(whole))
        return Call(ctx, base, object_rebuild_physics, object);
    // Flag 0x80 says that it takes part: open the simulation for a change, and close it afterwards
    bool connected = (Load32(data + 172) & 0x80) != 0;
    if (connected)
        Call(ctx, base, resources_make_room);
    isAffectedByPhantomVolumes = Call(ctx, base, objects_delete_physics_bodies, object, object);
    if (!connected)
        return isAffectedByPhantomVolumes;
    // An update that waits can be dropped now
    if (Load8(kPhysicsMustWait) != 0 && Load8(kPhysicsIsBusy) == 0)
    {
        Store8(kPhysicsIsBusy, 0);
        Store8(kPhysicsMustWait, 0);
    }
    return Call(ctx, base, resources_make_room);
})

// Whether a script that commands an actor is still doing something with some part of its body.
//   In:  r3 actor; r4 the script's record; r5 which parts (three bits: moving, looking...)
//   Out: r3 = 1 or 0
// (name unconfirmed)
H3_REPLACE_INT(820B7B98, actor_command_script_is_busy, {
    uint32_t actor = ctx.r3.u32, script = ctx.r4.u32, bits = ctx.r5.u32;
    // 2 is "still at it"
    if (int16_t(Call(ctx, base, command_script_ask_orders, actor, bits, 0x824FD378u, script)) == 2)
        return 1;
    // A record of 44 bytes for each part; an actor with +7 on has only one
    uint32_t element = TlsElement(ctx, tls::kCommandScripts, script, 392), count = Load8(Actor(ctx, actor) + 7) != 0 ? 1 : 3;
    for (uint32_t i = 0; i < count; ++i)
    {
        if ((bits & (1u << i)) != 0 && (Load8(element + i * 44 + 37) & 1) != 0)
            return 1;
    }
    return 0;
})

// Gives the angle between two flat vectors, which don't have to be one long.
//   In:  r3 and r4 the vectors
//   Out: f1 = the angle in radians, 0 when one has no length
// (name unconfirmed)
H3_REPLACE_FLOAT(8219C938, vector2d_angle_between_doubled, {
    ppc::FlushModeOff flushModeOff(ctx);
    constexpr uint32_t kConstants = 0x82022DC0;  // 0.5
    uint32_t a = ctx.r3.u32, b = ctx.r4.u32;
    double ax = Real(a), ay = Real(a + 4), bx = Real(b), by = Real(b + 4), zero = Real(kConstants - 2212);
    // The squares of the two lengths
    double lengthB = Single(bx * bx + Single(by * by)), lengthA = Single(ax * ax + Single(ay * ay)), lengths = Single(lengthA * lengthB);
    if (lengths == zero)
        return float(zero);
    double dot = Single(ax * bx + Single(ay * by)), one = Real(kConstants - 3012), least = Real(0x82032938);  // -1.0
    // cos(2a) = 2 cos(a)^2 - 1: working with twice the angle saves a square root. Rounding can take it past 1: limit
    // it
    double cosine = Single(Single(Single(dot / lengths) * dot) * Real(kConstants + 5400) - one);
    if (cosine > least)
    {
        if (!(cosine < one))
            cosine = one;
    }
    else
        cosine = least;
    GuestFrame frame(ctx, base, 32);
    ctx.f1.f64 = cosine;
    Call(ctx, base, game_acos);
    // Half of that; when the two point away from each other it is pi less that
    double angle = Single(Single(ctx.f1.f64) * Real(kConstants));
    return float(dot < zero ? Single(Real(0x8274B814) - angle) : angle);  // half a turn, pi
})

// Stops the countdown before a game in the lobby.
//   In:  r3 {+0 state, +80 session}
//   Out: r3 is what the last function left, or as it came
// (name unconfirmed)
H3_REPLACE_INT(82093E28, life_cycle_end_countdown, {
    uint32_t state = Load32(ctx.r3.u32);
    // Only in a lobby
    if (state < 7 || state > 11)
        return ctx.r3.u32;
    uint32_t session = Load32(ctx.r3.u32 + 80), result = Call(ctx, base, session_is_host, session);
    // Only the leader can
    if (!True(result))
        return result;
    uint32_t parameters = session + 20232, countdown = parameters + 0x61D44;
    // No countdown is running
    if ((Load32(countdown + 40) & 1) == 0 || Load8(countdown + 44) == 0)
        return result;
    GuestFrame frame(ctx, base, 32);
    Store8(frame.Address(0), 0);
    Call(ctx, base, session_setting_set, countdown, frame.Address(0));
    Call(ctx, base, countdown_note, parameters + 0x6087C, 0u, 0u, 0u, 0u);
    return Call(ctx, base, session_parameter_set_number, parameters, 1u);
})

// Gives the sound that a looping sound plays now, if it is of a kind that can be streamed.
//   In:  r3 looping sound (292 bytes) {+4 definition, +148 its tracks, 36 bytes each}
//   Out: r3 = the sound's definition, or NONE
// (name unconfirmed)
H3_REPLACE_INT(8213AAB8, sound_get_playing_tag, {
    constexpr uint32_t kOffsets = 0x8203616C;  // where in its part each kind of sound is, in bytes
    uint32_t sound = Element(Load32(kLoopingSoundTable), ctx.r3.u32, 292), definition = objects::RawTagAddress(Load32(sound + 4));
    int32_t count = int32_t(Load32(definition + 40));
    for (int32_t i = 0; i < count; ++i)
    {
        uint32_t part = sound + 148 + uint32_t(i) * 36;
        // This track doesn't play
        if (Load32(part) == kNone)
            continue;
        uint32_t track = Load32(definition + 44) + uint32_t(i) * 144;
        // A track has several sounds (start, loop, end...); a table says where each is in the definition
        auto tag = [&](uint32_t kind) { return Load32(track + Load32(kOffsets + uint32_t(int32_t(int8_t(Load8(kind)))) * 4) + 12); };
        return True(Call(ctx, base, sound_is_xma, tag(part + 13))) ? tag(part + 12) : kNone;
    }
    return kNone;
})

// Gives how things stand with a downloaded file.
//   In:  r3 content {+4 the known files (100 bytes each), +17228 32 that are being worked on (108 bytes each)}; r4
//        name
//   Out: r3 = 1 (it is there), the state of the work, 4 (nothing is known yet) or 0
// (name unconfirmed)
H3_REPLACE_INT(82090140, content_find_state, {
    uint32_t content = ctx.r3.u32, text = ctx.r4.u32;
    GuestFrame frame(ctx, base, 128);
    uint32_t name = frame.Address(0);
    Call(ctx, base, csstrncpy, name, text, 80u);
    // The copy can be cut off, so put a 0 at its end
    Store8(name + 79, 0);
    if (Load32(content + 4) == 0)
        return 4;
    for (int32_t i = 0; i < int32_t(Load32(Load32(content + 4))); ++i)
    {
        // 0 means that the two are equal
        if (Call(ctx, base, game_strncmp, name, Load32(content + 4) + uint32_t(i) * 100 + 4, 80u) == 0)
            return 1;
    }
    for (uint32_t i = 0; i < 32; ++i)
    {
        uint32_t entry = content + 17228 + i * 108;
        if (Load32(entry) != 0 && Load32(entry) != 1 && Call(ctx, base, game_strncmp, name, entry + 4, 80u) == 0)
            return Load32(entry);
    }
    return 0;
})

// Fixes an object in place in the physics, or frees it again.
//   In:  r3 object; r4 1 to fix it
//   Out: r3 is what the last function left, or the object
// (name unconfirmed)
H3_REPLACE_INT(820E2F78, object_set_fixed_in_physics, {
    uint32_t object = ctx.r3.u32, header = Header(ctx, object), data = Load32(header + 12), result = object;
    // 0x1CDF has one bit for each type that can have a body
    uint32_t type = objects::ShiftBit(Load8(header + 3)), light = Load32(data + 160);
    bool on = True(ctx.r4.u32), lit = (type & 0x1CDF) != 0 && (Load32(data + 172) & 0x80) != 0 && light != kNone;
    // Free it: tell its body, turn flag 0x200 off, and wake it
    if (on)
    {
        if (!lit)
            Store32(data + 172, Load32(data + 172) | 0x200);
    }
    else
    {
        if (lit)
            Call(ctx, base, bodies_refresh_filter, Element(Load32(kPhysicsBodies), light, 144), 0u);  // the physics bodies, 144 bytes each
        Store32(data + 172, Load32(data + 172) & ~0x200u);
        result = Call(ctx, base, object_wake, object);
    }
    // For weapons, projectiles and equipment (bits 2, 3 and 5) the network has to know
    if ((type & 0x2C) != 0)
        result = Call(ctx, base, object_changed, object, 16384u);
    return result;
})

// Chooses one of the recordings of a sound (so that ten shots don't sound all the same).
//   In:  r3 sound {+6 its first pitch range}; r4 which pitch range
//   Out: r3 = which recording
// (name unconfirmed)
H3_REPLACE_INT(820FA280, sound_choose_permutation, {
    uint32_t sound = ctx.r3.u32, index = ctx.r4.u32;
    uint32_t range = Load32(Load32(kSoundTags) + 64) + uint32_t(Short(sound + 6) + int16_t(index)) * 12;
    // One was chosen before: use that, and forget the choice
    if (int16_t(Call(ctx, base, sound_pitch_range_get_permutation_byte, range, sound)) != -1)
    {
        uint32_t held = Call(ctx, base, sound_pitch_range_get_permutation_byte, range, sound);
        Call(ctx, base, kind_set_number_if_allowed, range, sound, kNone);
        Call(ctx, base, sound_set_class_byte, range, sound, held);
        return held;
    }
    GuestFrame frame(ctx, base, 48);
    // Otherwise choose at random, but not one that was played not long ago
    uint32_t played = frame.Address(0);
    Store32(played, Call(ctx, base, sound_packed_value_get, sound, range));
    uint32_t last = Call(ctx, base, sound_get_nondeterministic_value, range, sound);
    uint32_t chosen = Call(ctx, base, sound_permutation_pick_random, sound, index, last, played, kSeedForEffects, 0u, 0u);
    Call(ctx, base, sound_permutation_bits_store, sound, range, Load32(played));
    Call(ctx, base, sound_set_class_byte, range, sound, chosen);
    return chosen;
})
