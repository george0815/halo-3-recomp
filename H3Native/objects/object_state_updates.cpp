// More small functions from many places: animations and where units aim, what actors decide, memory, lists, areas from which
// sounds are heard, the end of a campaign level, shaking the camera, random directions.
//
// They call other functions of the game or change its memory, in the same order as the original.
// H3Native/README.md explains how to read these functions; names are guesses.

#include "cseries/data_array.h"
#include "cseries/ppc_float.h"
#include "game/game_state_layout.h"
#include "guest_call.h"
#include "objects/object_reads.h"
#include "replace.h"
#include "types/motor_names.h"
#include "types/simulation_kinds.h"
#include "types/variables_levels.h"
#include "types/variables_objects.h"
#include "types/variables_program.h"
#include "types/variables_sound.h"

#include <cmath>
#include <cstdint>
#include <cstdlib>
#include <cstring>
#include <optional>

namespace motor_states = h3::native::motor_states;
namespace simulation = h3::native::simulation;  // how this console works together with others

H3_GAME_FUNCTION(82081358, math_sine);  // sin
H3_GAME_FUNCTION(82081428, math_cosine);  // cos
H3_GAME_FUNCTION(82081FF0, csstrstr);
H3_GAME_FUNCTION(82085528, datum_delete);
H3_GAME_FUNCTION(82098818, game_has_several_coop_players);
H3_GAME_FUNCTION(8209B278, vector3d_rotate_about_axis);
H3_GAME_FUNCTION(8209B308, vector3d_normalize);
H3_GAME_FUNCTION(820A8988, object_changed);
H3_GAME_FUNCTION(820ADD38, object_look_state_get);
H3_GAME_FUNCTION(820B6668, actor_get_vehicle_properties);
H3_GAME_FUNCTION(820C1A90, vector3d_to_angles);
H3_GAME_FUNCTION(820D9470, unit_choose_next_weapon);
H3_GAME_FUNCTION(820DB528, animation_state_initialize);
H3_GAME_FUNCTION(820DBB78, aim_yaw_set);
H3_GAME_FUNCTION(820DBCA0, aim_pitch_set);
H3_GAME_FUNCTION(820E20F8, animation_movement_open);
H3_GAME_FUNCTION(820E2220, animation_movement_has_data);
H3_GAME_FUNCTION(820E6368, short_to_real_scaled);
H3_GAME_FUNCTION(820ED108, linked_flag_set);
H3_GAME_FUNCTION(820ED968, animation_channel_set_animation);
H3_GAME_FUNCTION(820EDA90, animation_part_frame);
H3_GAME_FUNCTION(820EDAF8, animation_state_seek);
H3_GAME_FUNCTION(820EDC40, animation_blend_clamp_weights);
H3_GAME_FUNCTION(820EDD58, animation_channel_get_blend_screen);
H3_GAME_FUNCTION(820FE1F0, quaternion_multiply);
H3_GAME_FUNCTION(8210FCB0, quaternion_interpolate);
H3_GAME_FUNCTION(821194D8, game_over_latch_set);
H3_GAME_FUNCTION(8211E1F8, actor_look_point_get);
H3_GAME_FUNCTION(821274C8, packed_entry_byte);
H3_GAME_FUNCTION(8212C528, matrix4x3_from_axis_angle);
H3_GAME_FUNCTION(821677A0, bitmap_get_image_texture);
H3_GAME_FUNCTION(8219D0C8, placement_multiply);
H3_GAME_FUNCTION(821DEE60, players_scan_flags);
H3_GAME_FUNCTION(821FB1F0, sound_gain_set);
H3_GAME_FUNCTION(82200CF8, bits_clear_first);
H3_GAME_FUNCTION(82234E78, random_real_in_range);
H3_GAME_FUNCTION(82234FB0, random_unit_vector);
H3_GAME_FUNCTION(822861E8, offset_list_insert);
H3_GAME_FUNCTION(82286430, heap_block_allocate);
H3_GAME_FUNCTION(822A5F40, bitmap_get_sequence_bitmap_index);
H3_GAME_FUNCTION(822A6000, bitmap_get_sequence_image);
H3_GAME_FUNCTION(822FC408, animation_graph_get_animation);
H3_GAME_FUNCTION(822FD070, animation_node_mask_or_planes);
H3_GAME_FUNCTION(8232A6B0, unit_action_counter_advance);
H3_GAME_FUNCTION(82360C08, giant_get_buckle_animation);
H3_GAME_FUNCTION(82461308, contrail_gpu_row_new_if_room);
H3_GAME_FUNCTION(824FF018, ai_bring_forward_to_unit);
H3_GAME_FUNCTION(82504C30, actor_set_flag_2616_bit_11);
H3_GAME_FUNCTION(8250B430, actor_request_morph);  // actor_request_set
H3_GAME_FUNCTION(8250B6E8, actor_may_change_form);
H3_GAME_FUNCTION(82518ED8, character_get_morph_properties);
H3_GAME_FUNCTION(82562330, actor_recent_value_add);
H3_GAME_FUNCTION(82234F10, effect_random_range);
H3_GAME_FUNCTION(822FA988, animation_channel_set_fraction);

namespace
{
    using namespace h3::native::vars;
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

    constexpr uint32_t kZero = 0x8202251C;  // 0.0

    // An element of the data array at Load32(global), `size` bytes each.
    uint32_t Element(uint32_t array, uint32_t handle, uint32_t size)
    {
        return Load32(array + 68) + (handle & 0xFFFF) * size;
    }

    // An element of one of the game's tables: which slot has the table, which element, and how large each one is
    uint32_t TlsElement(const PPCContext& ctx, uint32_t slot, uint32_t handle, uint32_t size)
    {
        return Element(objects::TlsSlot(ctx, slot), handle, size);
    }

    constexpr uint32_t kActorSize = 2700;
    constexpr uint32_t kOne = 0x820221FC;  // 1.0

    uint32_t ArrayElement(uint32_t array, uint32_t handle)
    {
        return Element(array, handle, Load32(array + 36));
    }

    // The squared distance of two points, summed the original's way.
    double DistanceSquared(uint32_t a, uint32_t b)
    {
        // By Pythagoras: the sum of the three squares. Without the root it is as good for comparing
        double x = Single(Real(a) - Real(b)), y = Single(Real(a + 4) - Real(b + 4)), z = Single(Real(a + 8) - Real(b + 8));
        return Single(y * y + Single(x * x + Single(z * z)));
    }

    constexpr uint32_t kPropSize = 196, kPropRefSize = 60;
    constexpr uint32_t kTransitionBase = 0x8273DDF4;  // how big an entry of each kind on a mixing board is

    void Store8(uint32_t address, uint32_t value) { h3::GuestRef<uint8_t>(address) = uint8_t(value); }
    void Store16(uint32_t address, uint32_t value) { h3::GuestRef<uint16_t>(address) = uint16_t(value); }
    void Store32(uint32_t address, uint32_t value) { h3::GuestRef<uint32_t>(address) = value; }
    void StoreFloat(uint32_t address, double value) { h3::GuestRef<float>(address) = float(value); }
    void CopyVector(uint32_t to, uint32_t from)
    {
        for (uint32_t i = 0; i < 12; i += 4)
            Store32(to + i, Load32(from + i));
    }

    // The state of an object's animations. The object says at +336 how far into its data that is
    uint32_t AnimationState(uint32_t data) { return data + uint32_t(Short(data + 336)); }

    // Whether a channel plays an animation
    bool ChannelIsValid(uint32_t channel)
    {
        return Load8(channel + 17) != 0 && Load32(channel) != kNone && Load16(channel + 10) < 0x8000;
    }

    // The game's random numbers: the next seed, and 0.0 to 1.0 of it.
    uint32_t NextSeed(uint32_t seed) { return seed * 0x19660D + 0x3C6EF35F; }
    constexpr uint32_t kUnitPerHalfword = 0x82000B34;  // 1 / 65535
}

// The usual animation of a vehicle is over: it may be replaced by another one now.
//   In:  r3 object
//   Out: r3 = 0
// (the game's own name for it, except for the last word; see types/motor_names.h)
H3_REPLACE_INT(8238ED38, motor_task_vehicle_default_ended, {
    Call(ctx, base, linked_flag_set, AnimationState(Data(ctx, ctx.r3.u32)), 1u);
    return 0;
})

// Moves an animation to a certain part of its length: 0.5 is the middle.
//   In:  r3 channel; f1 how far, 0 to 1
//   Out: r3 is what sub_820EDAF8<animation_state_seek> left
// (name unconfirmed)
H3_REPLACE_INT(822FA988, animation_channel_set_fraction, {
    uint32_t channel = ctx.r3.u32, animation = 0;
    // It plays one
    if (Load16(channel + 10) < 0x8000)
        animation = Call(ctx, base, animation_graph_get_animation, objects::RawTagAddress(Load32(channel)), Load32(channel + 8));
    // Which frame is that? It takes f1 and leaves the answer there
    Call(ctx, base, animation_part_frame, animation);
    return Call(ctx, base, animation_state_seek, channel);
})

// Whether an actor that got stuck somewhere goes on with getting out of there. When it is over, its body stops moving.
//   In:  r3 actor; r4 the behavior's state {+46 it is over}
//   Out: r3 = -2 (go on) or -1 (over: another behavior is chosen)
// (name from the game's own list of behaviors: "cure_isolation")
H3_REPLACE_INT(825473C8, behavior_cure_isolation_check, {
    if (Load8(ctx.r4.u32 + 46) == 0)
        return uint32_t(-2);
    ctx.f1.f64 = ctx.f2.f64 = Real(kZero);
    Call(ctx, base, ai_bring_forward_to_unit, Load32(TlsElement(ctx, tls::kActors, ctx.r3.u32, kActorSize) + 20), 0u);
    return kNone;
})

// During a long jump, the whole body is turned: turns the first bone by that (+72 of the motor's part), and so all others.
//   In:  r3 biped; r4 which bones, one bit each, or 0 for all; r5 how many; r6 the bones (32 bytes each, the turning first)
//   Out: r3 is what the last function left, or the biped
// (name unconfirmed)
H3_REPLACE_INT(8238E860, motor_leap_move_bones, {
    uint32_t biped = ctx.r3.u32, which = ctx.r4.u32, bones = ctx.r6.u32, data = Data(ctx, biped);
    // It has no body in the physics, or isn't in the air, or the first bone isn't wanted
    if (Load32(data + 160) == kNone || Load8(data + 1218) != 1 || ctx.r5.s32 <= 0 || (which != 0 && (Load32(which) & 1) == 0))
        return biped;
    return Call(ctx, base, placement_multiply, data + uint32_t(Short(data + 358)) + 72, bones, bones);
})

// Has a flood creature change back into its usual form, once the fight is over.
//   In:  r3 actor {+1162 its usual form, +1168 the one that it wants now, +1178 how it fights}
//   Out: r3 = -1
// (name from the game's own list of behaviors: "pureform_default_impulse")
H3_REPLACE_INT(8250C3B0, impulse_pureform_default, {
    uint32_t actor = ctx.r3.u32, data = TlsElement(ctx, tls::kActors, actor, kActorSize);
    // It isn't in a fight, isn't changing already, and doesn't want that form yet
    if (Short(data + 1178) <= 3 && Load8(data + 1164) == 0 && Short(data + 1168) != Short(data + 1162))
        Call(ctx, base, actor_request_morph, actor, Short(data + 1162), 0u, 0u, 1u);
    return kNone;
})

// Sets how loud all classes of sounds are whose names contain a certain text ("music", say). Scripts use it.
//   In:  r3 text; r4 and r6 passed on; f1 seconds in which to get there
//   Out: r3 is what the last function left, or the text
// (name unconfirmed)
H3_REPLACE_INT(821FB270, sound_classes_set_gain, {
    uint32_t wanted = ctx.r3.u32, value = ctx.r4.u32, which = ctx.r6.u32, result = wanted;
    double seconds = ctx.f1.f64;
    for (uint32_t i = 0; i < 54; i++)
    {
        // The classes' names; some are empty
        uint32_t name = result = Load32(0x82745F58 + i * 4);
        if (Load8(name) == 0 || (result = Call(ctx, base, csstrstr, name, wanted)) == 0)
            continue;
        // The function before may have changed f1
        ctx.f1.f64 = seconds;
        result = Call(ctx, base, sound_gain_set, i, value, 0u, which);
    }
    return result;
})

// Gives a random number between two others, for effects. Each of the two can be made larger or smaller by the
// effect's own values.
//   In:  r3 and r4 passed on (which random numbers); r5 effect {+76, +80 its values}; r8 and r9 which numbers these
//        change, one bit each; r10 which bit is this one's; f1 the least; f2 the most
//   Out: f1
// (name unconfirmed)
H3_REPLACE_FLOAT(82234F10, effect_random_range, {
    ppc::FlushModeOff flushModeOff(ctx);
    uint32_t effect = ctx.r5.u32, a = ctx.r8.u32, b = ctx.r9.u32;
    int32_t which = int16_t(uint16_t(ctx.r10.u32));
    // Multiplies a number with the effect's values if its bit is set
    auto scaled = [&](double value, int32_t bit) {
        uint32_t mask = objects::ShiftBit(uint32_t(int32_t(int16_t(uint16_t(bit)))));
        if ((a & mask) != 0)
            value = Single(Real(effect + 76) * value);
        return (b & mask) != 0 ? Single(Real(effect + 80) * value) : value;
    };
    // Work with "from" and "how much more"
    double least = ctx.f1.f64, extent = scaled(Single(ctx.f2.f64 - least), which + 1);
    least = scaled(least, which);
    // A random number from 0 to "how much more", and add "from"
    ctx.f1.f64 = Real(kZero);
    ctx.f2.f64 = extent;
    Call(ctx, base, random_real_in_range);
    return float(Single(ctx.f1.f64 + least));
})

// Looks for a hole between two pieces of memory in a heap that is large enough, and takes it.
//   In:  r3 heap {+52 the first piece, +63 guarded}; r4 size
//   Out: r3 = the piece, or 0 when no hole is large enough
// (name unconfirmed)
H3_REPLACE_INT(82286358, heap_allocate_after_gap, {
    // A guarded heap keeps 16 bytes free around each piece, to notice when somebody writes too far
    uint32_t heap = ctx.r3.u32, size = ctx.r4.u32, next = Load32(heap + 52), guard = Load8(heap + 63) != 0 ? 16 : 0;
    uint32_t steps = 0;
    for (uint32_t block = next != 0 ? heap + next : 0; block != 0; block = next != 0 ? heap + next : 0)
    {
        // Too many: the list must be going round in a circle
        if (++steps > 0x10000)
            return std::nullopt;
        next = Load32(block + 8);
        // Where this piece ends, the hole begins
        uint32_t end = Load32(block) + block - guard;  // where the free space starts
        // Does it fit in before the next one?
        if (next != 0 && end + size <= heap + next - guard)
            return Call(ctx, base, offset_list_insert, heap, end, size, 0u, 0u, heap + next, block);  // r8, r9: the blocks around the gap
    }
    return 0;
})

// Throws away the lists of objects that no script uses any more.
//   In:  nothing
//   Out: r3 = NONE
// (name unconfirmed)
H3_REPLACE_INT(820D5218, object_lists_collect_garbage, {
    uint32_t lists = objects::TlsSlot(ctx, tls::kObjectLists), entries = objects::TlsSlot(ctx, tls::kObjectListEntries), list = kNone;
    // Go through all lists
    while ((list = h3::native::cseries::DataNextHandle(lists, list)) != kNone)
    {
        uint32_t element = Element(lists, list, 12);
        // Somebody still holds it
        if (Load16(element + 4) != 0)
            continue;
        for (uint32_t entry = Load32(element + 8); entry != kNone;)
        {
            // Delete its entries. Get the next one first: afterwards it can't be asked any more
            uint32_t next = Load32(ArrayElement(entries, entry) + 8);
            Call(ctx, base, datum_delete, entries, entry);
            entry = next;
        }
        // Then the list itself
        Call(ctx, base, datum_delete, lists, list);
    }
    return kNone;
})

// Marks which bones a face moves.
//   In:  r3 the face (an entry of the mixing board); r4 where to put them, one bit each
//   Out: r3 is what the last function left, or the face
// (name unconfirmed)
H3_REPLACE_INT(822FE450, animation_channel_mark_bones, {
    uint32_t channel = ctx.r3.u32, out = ctx.r4.u32;
    if (!ChannelIsValid(channel))
        return channel;
    // Flag 8: only the mouth moves, not the whole face. There is another animation for that
    uint32_t animation = Load32(channel + ((Load8(channel + 91) & 8) != 0 ? 24 : 20));
    if ((animation & 0x8000) != 0)
        return channel;
    uint32_t graph = objects::RawTagAddress(Load32(channel)), result = 0;
    if (graph == 0)
        return 0;
    GuestFrame buffer(ctx, base, 16);
    // A small record on the stack for the animation's data
    uint32_t reference = buffer.Address(0);
    Store32(reference, 0);
    Store32(reference + 4, 0);
    Store16(reference + 8, 0);
    result = Call(ctx, base, animation_movement_open, graph, animation, reference);
    if ((result & 0xFF) != 0)
        result = Call(ctx, base, animation_movement_has_data, reference);
    return (result & 0xFF) != 0 ? Call(ctx, base, animation_node_mask_or_planes, reference, out) : result;
})

// Finds the creature of a swarm that is nearest to a point, and gives where it looks.
//   In:  r3 swarm {+4 actor, +24 the first creature}; r4 point; r5 where to put it
//   Out: r3 = 1, or 0 when the swarm is empty
// (name unconfirmed)
H3_REPLACE_INT(82526D28, swarm_get_nearest_creature_facing, {
    ppc::FlushModeOff flushModeOff(ctx);
    uint32_t swarm = TlsElement(ctx, tls::kSwarms, ctx.r3.u32, 52), point = ctx.r4.u32, out = ctx.r5.u32, nearest = kNone;
    // A very large number, so that the first one is nearer
    double least = Real(0x82021694);
    uint32_t steps = 0;
    for (uint32_t creature = Load32(swarm + 24), next = kNone; creature != kNone; creature = next)
    {
        if (++steps > 4096)
            return std::nullopt;
        uint32_t data = Data(ctx, creature), state = Load32(data + 368) == 0 ? data + uint32_t(Short(data + 374)) : 0;
        // Each creature knows the next one of its swarm
        next = state != 0 ? Load32(state + 12) : kNone;
        // Nearer than all before
        if (double distance = DistanceSquared(point, state + 20); distance < least)
        {
            least = distance;
            nearest = creature;
        }
    }
    if (nearest == kNone)
        return 0;
    Call(ctx, base, object_look_state_get, Load32(swarm + 4), nearest, out);
    return 1;
})

// Gives a picture out of a bitmap, if it is in memory. Pictures can be single, or belong to a sequence (an
// animation).
//   In:  r3 bitmap; r4 which sequence; r5 which picture; r6 where to put its texture
//   Out: r3 = the picture's address, or 0
// (name unconfirmed)
H3_REPLACE_INT(824E6F98, bitmap_element_load, {
    uint32_t tag = ctx.r3.u32, out = ctx.r6.u32, bitmap = tag != kNone ? objects::RawTagAddress(tag) : 0;
    int32_t sequence = ctx.r4.s32, index = ctx.r5.s32;
    if (bitmap == 0 || index < 0)
        return 0;
    GuestFrame buffer(ctx, base, 32);
    // Asks for the texture. It may still be on the disc
    auto loaded = [&](uint32_t image) { return (Call(ctx, base, bitmap_get_image_texture, tag, image, out, buffer.Address(0),
        0u) & 0xFF) != 0; };
    // It has sequences: count within the wanted one
    if (int32_t sequences = int32_t(Load32(bitmap + 84)); sequences > 0)
    {
        if (sequence < 0 || sequence >= sequences
            || index >= int32_t(Load32(Load32(bitmap + 88) + uint32_t(sequence) * 64 + 52)))
            return 0;
        sequence = int16_t(sequence);
        index = int16_t(index);
        return loaded(Call(ctx, base, bitmap_get_sequence_bitmap_index, tag, sequence, index))
            ? Call(ctx, base, bitmap_get_sequence_image, tag, sequence, index) : 0u;
    }
    // It has none: take the picture itself (48 bytes for each)
    if (index >= int32_t(Load32(bitmap + 96)) || !loaded(uint32_t(index)))
        return 0;
    return Load32(bitmap + 100) + uint32_t(index) * 48;
})

// Turns one of a giant's bones while its knees give way, so that it doesn't jump at once from one direction to the other.
//   In:  r3 giant; r4 which bones, one bit each, or 0 for all; r5 how many; r6 the bones (32 bytes each)
//   Out: r3 is what giant_get_buckle_animation<giant_get_buckle_animation> left, or the giant
// (named after its place in the game's table of what objects consist of; see types/object_parts.md)
H3_REPLACE_INT(8235FCB0, giant_move_bones, {
    uint32_t biped = ctx.r3.u32, bits = ctx.r4.u32, matrices = ctx.r6.u32, data = Data(ctx, biped);
    int32_t count = ctx.r5.s32;
    // Not while it plays an animation that was asked for, and only if it is wanted
    if (Load32(data + uint32_t(Short(data + 358))) == motor_states::kCustomAnimation || (Load32(data + 13756) >> 1 & 1) == 0)
        return biped;
    uint32_t state = AnimationState(data), wanted = Call(ctx, base, giant_get_buckle_animation, biped);
    int32_t node = int32_t(Load32(data + 13804));
    // Only while that animation plays
    if (Load32(state + 144) != wanted || node < 0 || node >= count)
        return wanted;
    // Does the bone take part? >> 5 picks the word (32 bits in each), & 31 the bit
    if (bits != 0 && (Load32(bits + uint32_t(node >> 5) * 4) >> (node & 31) & 1) == 0)
        return wanted;
    uint32_t mode = Load32(state + 116);
    // Can't be right: let the original function handle it
    if (mode > 2)
        return std::nullopt;
    // The weight "buckle" (6) of its mixing board: how far the knees have given way
    uint32_t offset = Load32(kMixingBoards + mode * 300 + 20) + Load32(kTransitionBase) * 6;
    GuestFrame buffer(ctx, base, 64);
    uint32_t weight = buffer.Address(0), turn = buffer.Address(16), matrix = matrices + uint32_t(node) * 32;
    // Weights are kept in 16 bits. Make a real number of it (in f1): how far between "not turned" and the full turn
    Store16(weight, Load16(state + offset + 176));
    Call(ctx, base, short_to_real_scaled, weight);
    Call(ctx, base, quaternion_interpolate, 0x8203AAA8u, data + 13740, 0u, turn);  // 24 bytes: a turn and a place that change nothing
    // Turn the bone by that
    return Call(ctx, base, quaternion_multiply, matrix, turn, matrix);
})

// Has a flood creature that sneaks change its form when it is under heavy fire: into one that hits (1) when the enemy is near,
// and into one that shoots (0) when it is far away.
//   In:  r3 actor {+100 the first thing it knows, +1012 how much it is under fire}
//   Out: r3 = -1
// (name from the game's own list of behaviors: "stealth_damage_morph")
H3_REPLACE_INT(82572058, impulse_stealth_damage_morph, {
    uint32_t actor = ctx.r3.u32, data = TlsElement(ctx, tls::kActors, actor, kActorSize);
    uint32_t style = Call(ctx, base, character_get_morph_properties, Load32(data + 92));
    // Is it under enough fire?
    if (style == 0 || !(Real(data + 1012) > Real(style + 180)))
        return kNone;
    uint32_t steps = 0;
    for (uint32_t handle = Load32(data + 100); handle != kNone;)
    {
        // Too many: the list must be going round in a circle
        if (++steps > 4096)
            return std::nullopt;
        uint32_t reference = TlsElement(ctx, tls::kPropReferences, handle, kPropRefSize);
        handle = Load32(reference + 36);
        // Only an enemy (kind 3) that can see it
        if (Load8(reference + 6) != 3 || Load8(TlsElement(ctx, tls::kProps, Load32(reference + 12), kPropSize) + 45) == 0)
            continue;
        // Nearer than its character says?
        uint32_t near = Real(reference + 52) > Real(style + 176) ? 0 : 1;
        // May it take that form?
        if ((Call(ctx, base, actor_may_change_form, actor, 0u, near) & 0xFF) != 0)
            Call(ctx, base, actor_request_morph, actor, near, 1u, 0u, 0u);
        break;
    }
    return kNone;
})

// Moves something that hangs on a character (its "pendulum") on by one tick: it swings to where it was worked out before.
//   In:  r3 biped {+1688 whether it swings, +1692 the direction}
//   Out: r3 is what the last function left, or the biped
// (name unconfirmed)
H3_REPLACE_INT(820E6260, biped_update_pendulum, {
    uint32_t unit = ctx.r3.u32, data = Data(ctx, unit), state = AnimationState(data), mode = Load32(state + 116);
    // Can't be right: let the original function handle it
    if (mode > 2)
        return std::nullopt;
    // The entry "pendulum" (4) of the aims on its mixing board
    uint32_t channel = state + Load32(kMixingBoards + mode * 300 + 44) + (Load32(kTransitionBase + 12) + 44) * 4;
    if (!ChannelIsValid(channel))
        return unit;
    GuestFrame buffer(ctx, base, 16);
    uint32_t angles = buffer.Address(0);
    // It hangs straight down...
    Store32(angles, Load32(0x8203AA90));  // (0, 0, 0)
    Store32(angles + 4, Load32(0x8203AA94));
    // ... or it swings: the direction as two angles, to the side and up
    if (Real(data + 1688) > Real(kZero))
        Call(ctx, base, vector3d_to_angles, angles, data + 1692);
    ctx.f1.f64 = Real(angles);
    uint32_t result = Call(ctx, base, aim_yaw_set, channel);
    ctx.f1.f64 = Real(angles + 4);
    return Call(ctx, base, aim_pitch_set, result);
})

// Works out from which areas of the level (clusters) sounds can be heard at all: everywhere, as soon as anybody
// listens.
// Also marks the areas in which the listeners are.
//   In:  nothing
//   Out: r3 is what the last function left
// (name unconfirmed)
H3_REPLACE_INT(82200358, clusters_set_audible, {
    constexpr uint32_t kAll = 0x829E6C60, kHeard = 0x829E4C28;
    uint32_t inUse = Load32(kActiveParts), scenario = Load32(kScenario), bsp = 0;
    if (inUse == 0)
        return std::nullopt;
    // The first BSP that is loaded
    while ((inUse >> bsp & 1) == 0)
        bsp++;
    uint32_t structure = objects::RawTagAddress(Load32(Load32(scenario + 24) + bsp * 108 + 12));
    // Begin with none
    uint32_t result = Call(ctx, base, bits_clear_first, kAll, Load32(structure + 180)), zones = Load32(kZoneSet);
    Store32(kHeard, 0);
    for (uint32_t user = 0; user < 4; user++)
    {
        uint32_t location = Load32(kSoundSystem) + 176 + user * 80;
        // Nobody listens here, or they are outside of the level
        if (Load8(location + 6) == 0 || Load8(location) == 255)
            continue;
        // All areas. >> 5 picks the word (32 bits in each), & 31 the bit
        for (int32_t i = 0; i < int32_t(Load32(structure + 180)); i++)
            Store32(kAll + uint32_t(i >> 5) * 4, Load32(kAll + uint32_t(i >> 5) * 4) | 1u << (i & 31));
        result = Call(ctx, base, packed_entry_byte, scenario, zones, int32_t(int8_t(Load8(location))), uint32_t(Load8(location + 1)));
        // And their own area
        if (result != kNone)
            Store32(kHeard + uint32_t(int32_t(result) >> 5) * 4,
                Load32(kHeard + uint32_t(int32_t(result) >> 5) * 4) | 1u << (result & 31));
    }
    return result;
})

// Checks whether the players of a campaign level are dead, and starts again when it is time.
//   In:  nothing
//   Out: r3 is what the last function left, or as it came
// (name unconfirmed)
H3_REPLACE_INT(821B99D8, campaign_players_update, {
    // Only in the campaign, and not on a console that only shows what the host decides
    uint32_t game = objects::TlsSlot(ctx, tls::kGameGlobals), result = ctx.r3.u32;
    if (Load32(game + 16) != 1 || Load8(game + 20) == simulation::kClient)
        return result;
    // "All start again when one dies": the Iron skull does that when several play
    auto together = [&] { return Load32(game + 16) == 1 && (Load32(game + 340) & 1) != 0; };
    {
        GuestFrame buffer(ctx, base, 16);
        // Is anybody dead? Is everybody? The two answers change places, so that "first" is the one that counts
        uint32_t first = buffer.Address(0), second = buffer.Address(1);
        if ((Call(ctx, base, game_has_several_coop_players) & 0xFF) != 0 && together())
            Call(ctx, base, players_scan_flags, first, second);
        else
            Call(ctx, base, players_scan_flags, second, first);
        result = Call(ctx, base, game_over_latch_set, uint32_t(Load8(first)));
    }
    // The level isn't over
    if (Load8(game + 63521) == 0)
        return result;
    // Wait for a moment, tick by tick
    if (int32_t left = int32_t(Load32(game + 63524)); left > 0)
        Store32(game + 63524, uint32_t(left - 1));
    if (Load32(game + 63524) != 0)
        return result;
    result = Call(ctx, base, game_has_several_coop_players);
    // One player with the Iron skull has to begin the whole level again; otherwise from the last checkpoint
    if ((result & 0xFF) == 0 && together())
    {
        Store8(kMainRequests + 71, 1);
        Store8(kMainRequests + 72, 0);
    }
    else
        Store8(kMainRequests + 73, 1);
    return result;
})

// Shakes the camera: turns and moves it a little in random directions.
//   In:  r5 the camera's matrix; f1 how far to move; f2 how far to turn
//   Out: r3 is what the last function left, or as it came
// (name unconfirmed)
H3_REPLACE_INT(8223EB20, camera_shake_apply, {
    ppc::FlushModeOff flushModeOff(ctx);
    uint32_t frame = ctx.r5.u32, result = ctx.r3.u32;
    double distance = ctx.f1.f64, angle = ctx.f2.f64, zero = Real(kZero);
    // Nothing shakes any more
    if (!(Real(objects::TlsSlot(ctx, tls::kPlayerEffects) + 48) > zero))
        return result;
    // A random one from a table of 1026 directions. This doesn't use the game's own random numbers: what a camera
    // does must not change the game
    auto direction = [] {
        uint32_t seed = NextSeed(Load32(kSeedForEffects));
        Store32(kSeedForEffects, seed);
        return 0x820361A8 + uint32_t(int32_t(int16_t(uint16_t((seed >> 16) * 1026 >> 16))) * 12);
    };
    if (angle != zero)
    {
        ctx.f1.f64 = angle;
        // Sine and cosine of the angle
        Call(ctx, base, math_sine);
        double sine = Single(ctx.f1.f64);
        ctx.f1.f64 = angle;
        Call(ctx, base, math_cosine);
        ctx.f2.f64 = Single(ctx.f1.f64);
        ctx.f1.f64 = sine;
        GuestFrame buffer(ctx, base, 16);
        uint32_t axis = buffer.Address(0);
        CopyVector(axis, direction());
        // A matrix that turns around that direction
        result = Call(ctx, base, matrix4x3_from_axis_angle, frame, axis);
    }
    // And the place, at the end of the matrix
    if (distance != zero)
        for (uint32_t i = 0, from = direction(); i < 12; i += 4)
            StoreFloat(frame + 40 + i, Single(Real(from + i) * distance));
    return result;
})

// Gives a piece of an effect (a spark, a splinter) a random direction and speed. The directions are within a cone.
//   In:  r3 passed on; r4 whether to use the game's own random numbers; r5 effect; r6 the cone's direction; r7 where
//        to put the direction; r8 where to put the speed; f1 and f2 least and most speed; f3 how wide the cone is;
//        two more arguments on the stack: which numbers the effect's own values change
//   Out: r3 is what the last function left
// (name unconfirmed)
H3_REPLACE_INT(82235058, effect_random_velocity, {
    ppc::FlushModeOff flushModeOff(ctx);
    uint32_t global = ctx.r4.u32, effect = ctx.r5.u32, from = ctx.r6.u32, out = ctx.r7.u32, velocity = ctx.r8.u32;
    // The last two arguments are on the caller's stack
    uint32_t a = Load32(ctx.r1.u32 + 92), b = Load32(ctx.r1.u32 + 100);
    double cone = ctx.f3.f64;
    uint32_t result = Call(ctx, base, effect_random_range, ctx.r3.u32, global, effect, from, out, a, b, 0u);
    double speed = ctx.f1.f64;
    // Bit 2 stands for the cone (0 and 1 for the speeds)
    if ((a & 4) != 0)
        cone = Single(Real(effect + 76) * cone);
    if ((b & 4) != 0)
        cone = Single(Real(effect + 80) * cone);
    // The effect's own random numbers, or the game's: those have to be the same on all consoles
    uint32_t seed = effect + 132;
    if ((global & 0xFF) != 0 && (Load32(objects::RawTagAddress(Load32(effect + 8))) >> 9 & 1) != 0)
        seed = objects::TlsSlot(ctx, tls::kRandomState);
    Store32(seed, NextSeed(Load32(seed)));
    CopyVector(out, from);
    // A random part of the cone's angle. The upper 16 bits make a number from 0 to 1
    double angle = Single(Single(double(Load32(seed) >> 16) * Real(kUnitPerHalfword)) * cone);
    if (angle != Real(kZero))
    {
        GuestFrame buffer(ctx, base, 16);
        // Turn the direction by it, around a random axis
        uint32_t axis = buffer.Address(0);
        Call(ctx, base, random_unit_vector, result, global, effect, axis);
        ctx.f1.f64 = angle;
        // Sine and cosine of the angle
        Call(ctx, base, math_cosine);
        double cosine = Single(ctx.f1.f64);
        ctx.f1.f64 = angle;
        Call(ctx, base, math_sine);
        ctx.f1.f64 = Single(ctx.f1.f64);
        ctx.f2.f64 = cosine;
        // Turn the direction by it
        result = Call(ctx, base, vector3d_rotate_about_axis, out, axis);
    }
    // With the speed, that is how it flies
    for (uint32_t i = 0; i < 12; i += 4)
        StoreFloat(velocity + i, Single(Real(out + i) * speed));
    return result;
})

// Takes a piece of memory from a heap.
//   In:  r3 heap {+44 how much is free, +63 guarded}; r4 a mark that tells whose it is; r5 size
//   Out: r3 = where its data begins, counted from the heap's start, or 0 when there is no room
// (name unconfirmed)
H3_REPLACE_INT(82285DD0, heap_allocate, {
    // Each piece has 16 bytes in front for the heap itself, and 16 behind when it is guarded
    uint32_t heap = ctx.r3.u32, tag = ctx.r4.u32, size = ctx.r5.u32 + (Load8(heap + 63) != 0 ? 32 : 16);
    // Always whole 16 bytes: adding 15 and taking the last 4 bits away rounds up
    uint32_t block = Call(ctx, base, heap_block_allocate, heap, (size + 15) & ~15u);
    if (block == 0)
        return 0;
    Store32(block + 4, tag);
    Store32(heap + 44, Load32(heap + 44) - Load32(block));
    return block + 16 - heap;
})

// Asks for a lasting vibration, glow or the like, and gives the request a number of its own. 16 of them share an
// entry.
//   In:  r3 request {+8 entry or NONE, +12 how often, +14 flags}; r4 class; r5 {+12 and +16 how strong}
//   Out: r3 = the number, or NONE when there is no room
// (name unconfirmed; we don't know yet what TLS 544's entries are for)
H3_REPLACE_INT(82461578, light_request_intensity, {
    ppc::FlushModeOff flushModeOff(ctx);
    uint32_t request = ctx.r3.u32, kind = ctx.r4.u32, fade = ctx.r5.u32, handle = Load32(request + 8);
    uint32_t element = handle != kNone ? TlsElement(ctx, tls::kContrailGpuRows, handle, 20) : 0;
    if ((Load16(request + 14) & 1) == 0)  // else as it is, even without an element
    {
        // It has no entry, or that one is full: get a new one
        if (element == 0 || Load8(element + 14) >= 16)
        {
            handle = Call(ctx, base, contrail_gpu_row_new_if_room, kind, handle);
            if (handle == kNone)
                return kNone;
            Store32(request + 8, handle);
            element = TlsElement(ctx, tls::kContrailGpuRows, handle, 20);
        }
        Store8(element + 14, Load8(element + 14) + 1u);
        Store16(request + 12, Load16(request + 12) + 1u);
    }
    // Keep the strongest
    double wanted = Single(Single(Real(kOne) - Real(fade + 12)) * Real(fade + 16));
    if (!(Real(element + 16) > wanted))
        StoreFloat(element + 16, wanted);
    // The entry's number times 16, plus which of its 16
    return Load16(element + 12) * 16u + Load8(element + 14) - 1;
})

// Prepares an animation that shows aiming: it has a pose for each direction, and the frames in between are mixed.
//   In:  r3 channel; r4 what to play {+16 and +20 angles, +24 whether to use them}
//   Out: r3 = 1 when it plays, else 0
// (name unconfirmed)
H3_REPLACE_INT(82121910, aim_channel_open, {
    ppc::FlushModeOff flushModeOff(ctx);
    uint32_t channel = ctx.r3.u32, spec = ctx.r4.u32;
    // Empty it
    for (uint32_t i : {0u, 4u, 8u})
        Store32(channel + i, kNone);
    Store16(channel + 12, 0);
    Store8(channel + 14, 0);
    for (uint32_t i = 20; i < 52; i += 4)
        StoreFloat(channel + i, Real(kZero));
    if ((Call(ctx, base, animation_channel_set_animation, channel, spec) & 0xFF) != 0)
    {
        if (uint32_t frames = Call(ctx, base, animation_channel_get_blend_screen, channel); frames != 0)
        {
            // How far can it aim? The number of frames times the angle between two of them
            auto extent = [&](uint32_t count, uint32_t step) { return Single(double(Short(frames + count)) * Real(frames + step)); };
            // To the right, to the left, down, up
            StoreFloat(channel + 36, -extent(8, 0));
            StoreFloat(channel + 40, extent(10, 4));
            StoreFloat(channel + 44, -extent(20, 12));
            StoreFloat(channel + 48, extent(22, 16));
        }
        // Begin with these angles, but no further than it can
        if (Load8(spec + 24) != 0)
            for (uint32_t axis = 0; axis < 8; axis += 4)
            {
                double value = Real(spec + 16 + axis), low = Real(channel + 36 + axis * 2), high = Real(channel + 40 + axis * 2);
                value = value > low ? value : low;
                value = value < high ? value : high;
                StoreFloat(channel + 20 + axis, value);
                StoreFloat(channel + 28 + axis, value);
            }
    }
    return ChannelIsValid(channel) ? 1u : 0u;
})

// Starts an animation.
//   In:  r3 channel; r4 what to play {+16 flags, +20 where to begin (0 to 1), +24 speed, +28 to +34 frames, +36 and
//        +40 seconds of mixing}
//   Out: r3 = 1 when it plays, else 0
// (name unconfirmed)
H3_REPLACE_INT(820ED798, animation_channel_start_playing, {
    ppc::FlushModeOff flushModeOff(ctx);
    uint32_t channel = ctx.r3.u32, spec = ctx.r4.u32;
    // Remember where the old one was
    double frame = Real(channel + 24);
    Call(ctx, base, animation_state_initialize, channel);
    if ((Call(ctx, base, animation_channel_set_animation) & 0xFF) != 0)
    {
        StoreFloat(channel + 20, Real(spec + 24));
        ctx.f1.f64 = Real(spec + 20);
        Call(ctx, base, animation_channel_set_fraction, channel);
        // The new one would begin almost there: go on exactly there, so that nothing jumps
        if (std::fabs(Single(Real(channel + 24) - frame)) < Real(0x8202490C))  // 0.0001
        {
            ctx.f1.f64 = frame;
            Call(ctx, base, animation_state_seek, channel);
        }
        // Mixing at the start and at the end
        for (uint32_t i = 0; i < 2; i++)
        {
            Store16(channel + 32 + i * 4, Load16(spec + 28 + i * 4));
            Store16(channel + 34 + i * 4, Load16(spec + 30 + i * 4));
            uint32_t ticks = 0;
            if (Load16(channel + 34 + i * 4) < 0x8000)
            {
                // The first time only: read how many ticks a second has. The original keeps it in a variable of its
                // own
                if ((Load32(kFractionScaleGuard) & 1) == 0)
                {
                    Store32(kFractionScaleGuard, Load32(kFractionScaleGuard) | 1);
                    Store32(kFractionScale, Load32(0x8200099C));  // 8192.0
                }
                // Seconds times ticks per second
                ticks = uint32_t(objects::TruncateToInt32(Single(Real(kFractionScale) * Real(spec + 36 + i * 4))));
            }
            Store16(channel + 40 + i * 2, ticks);
        }
        Call(ctx, base, animation_blend_clamp_weights, channel);
        // Which way it plays, and whether it starts over at the end
        uint32_t flags = Load8(channel + 50) | 0x18, wanted = Load32(spec + 16);
        if ((Load16(channel + 12) & 1) != 0)
            flags = (flags & ~1u) | (wanted & 1);
        Store8(channel + 50, (flags & ~0x20u) | ((wanted & 2) != 0 ? 0x20 : 0));
    }
    return ChannelIsValid(channel) ? 1u : 0u;
})

// Has an actor in a vehicle go back to its place after an attack, and shoot if a target is well ahead.
//   In:  r3 actor {+904 vehicle}; r4 {+36 whether it keeps going}
//   Out: r3 is what the last function left, or an address on the original's stack
// (name from the game's own list of behaviors: "vehicle_fight")
H3_REPLACE_INT(825407D0, behavior_vehicle_fight_act, {
    ppc::FlushModeOff flushModeOff(ctx);
    uint32_t frame = ctx.r1.u32 - 176;  // the original's
    uint32_t actor = ctx.r3.u32, data = TlsElement(ctx, tls::kActors, actor, kActorSize);
    bool going = Load8(ctx.r4.u32 + 36) != 0;
    // Vehicles that can't charge (flag 8 isn't set) look for another place next time
    uint32_t style = Call(ctx, base, actor_get_vehicle_properties, actor, Load32(Data(ctx, Load32(data + 904)))), result = style;
    if (style == 0 || (Load32(style + 32) & 8) == 0)
    {
        Store16(data + 1726, Load16(data + 1726) | 4u);
        if (Load16(data + 1828) == 2)
            result = Call(ctx, base, actor_recent_value_add, actor, Load32(data + 1488), 0u);
    }
    // It wants to look at something: kind 4, reason 2
    if (!going)
    {
        Store16(data + 1512, 4);
        Store32(data + 1516, 2);
    }
    Store8(data + 1636, going ? 0 : 1);
    // Does this level allow it, and has the actor a path of kind 1?
    if ((Load32(0x8315FBC0) >> 12 & 1) == 0 || Load8(data + 1836) == 0 || Load16(data + 1828) != 1)
        return result;
    GuestFrame buffer(ctx, base, 32);
    // Where is the target, seen from the actor?
    uint32_t direction = buffer.Address(0), target = buffer.Address(16);
    Call(ctx, base, actor_look_point_get, actor, target);
    for (uint32_t i = 0; i < 12; i += 4)
        StoreFloat(direction + i, Single(Real(target + i) - Real(data + 856 + i)));
    Call(ctx, base, vector3d_normalize, direction);
    // The original leaves this address in r3, and somebody may read it
    result = frame + 80;  // the vector's address in the original's frame
    // f1 is how far away it is. Too near for that
    if (!(ctx.f1.f64 > Single(Real(style + 40) * Real(0x820242D8))))
        return result;
    // How much do the two directions agree? 1 is exactly ahead, 0 to the side
    double ahead = Single(Real(data + 948) * Real(direction + 8) + Single(Real(data + 944) * Real(direction + 4)));
    ahead = Single(Real(data + 940) * Real(direction) + ahead);
    return ahead > Real(0x8202215C) ? Call(ctx, base, actor_set_flag_2616_bit_11, actor, 1u) : result;  // 0.95
})

// An object is about to be deleted. A unit forgets it, wherever it remembers it.
//   In:  r3 unit; r4 object
//   Out: r3 is what the last function left
// (named after its place in the game's table of what objects consist of; see types/object_parts.md)
H3_REPLACE_INT(82110D00, unit_forget_object, {
    uint32_t unit = ctx.r3.u32, object = ctx.r4.u32, data = Data(ctx, unit), result = unit;
    // Puts NONE in a place if the object is there
    auto forget = [&](uint32_t address) {
        if (Load32(address) != object)
            return false;
        Store32(address, kNone);
        return true;
    };
    bool inHand = false;
    // Its driver and gunner, or the vehicle it belongs to
    forget(data + 664);
    forget(data + 668);
    // Its four weapons: also take it out of the hands
    for (uint32_t slot = 0; slot < 4; slot++)
    {
        if (Load32(data + 608 + slot * 4) != object)
            continue;
        if (Load8(data + 602) == slot)
        {
            inHand = true;
            Store8(data + 602, 255);
        }
        if (Load8(data + 603) == slot)
            Store8(data + 603, 255);
        Store32(Data(ctx, unit) + 608 + slot * 4, kNone);
        // Tell the other consoles
        Call(ctx, base, object_changed, unit, 1u << (slot + 22) | 1u << (slot + 18));
        result = Call(ctx, base, unit_action_counter_advance, unit);
    }
    // Its hand is empty now: choose another weapon
    if (inHand && Load8(data + 602) == 255)
    {
        result = Call(ctx, base, unit_choose_next_weapon, unit, kNone, kNone, 0u);
        Store8(data + 606, result);
    }
    if (forget(data + 640))
        Store32(data + 644, kNone);
    if (forget(data + 800))
        Store16(data + 796, 0xFFFF);
    // What it is doing with its arms: throwing, boarding...
    uint32_t now = Data(ctx, unit);
    if (uint32_t state = now + uint32_t(Short(now + 1022)); int8_t(Load8(state + 14)) > 0)
    {
        forget(state + 36);
        if (Load32(state + 40) == 3)
            forget(state + 48);
    }
    // And what its body does
    now = Data(ctx, unit);
    uint32_t state = now + uint32_t(Short(now + 362));
    if (forget(state + 12))
        Store32(state + 16, kNone);
    forget(state + 24);
    return result;
})
