// Small questions about animations and objects, players at this console, and sets of bits (docs/ROADMAP.md 6.3).
//
// An "animation graph" is a tag with all the animations of a character or machine. An object plays them through
// "channels": +0 the graph, +8 which animation, +17 whether it is on, +24 where in the animation it is (in
// frames, 30 a second).
//
// Some functions also write what the original leaves on the stack. The game sometimes reads old stack contents by
// mistake, so even that has to be the same. H3Native/README.md explains how to read these functions; names are
// guesses.

#include "cseries/ppc_float.h"
#include "game/game_state_layout.h"
#include "objects/call_helpers.h"
#include "replace.h"
#include "types/simulation_kinds.h"
#include "types/string_names.h"
#include "types/variables_matches.h"
#include "types/variables_objects.h"

#include <cstdint>
#include <initializer_list>
#include <optional>

namespace names = h3::native::names;  // the game's own names for parts, animations and values
namespace simulation = h3::native::simulation;  // how this console works together with others

H3_GAME_FUNCTION(820AFAF0, prop_reference_get_visibility_record);
H3_GAME_FUNCTION(820CA4E0, team_difficulty_value_get);
H3_GAME_FUNCTION(820D93F8, vector3d_normalize_with_fallback);
H3_GAME_FUNCTION(820E20F8, animation_movement_open);
H3_GAME_FUNCTION(820E84A8, object_animation_find);
H3_GAME_FUNCTION(820F82A8, quaternion_from_vectors);
H3_GAME_FUNCTION(820F95E0, game_log10);  // log10: logarithm to base 10
H3_GAME_FUNCTION(820F9790, decibels_clamp);
H3_GAME_FUNCTION(8211F818, pathfinding_link_iterator_next);
H3_GAME_FUNCTION(822626A0, object_havok_component_get_flag_9);
H3_GAME_FUNCTION(8232FF10, fade_value_get);
H3_GAME_FUNCTION(8258E090, memory_copy);
H3_GAME_FUNCTION(821036D0, memory_pool_is_full);

namespace
{
    using namespace h3::native;
    using namespace h3::native::objects::call_helpers;
    using objects::Load16;
    using objects::Load32;
    using objects::Load8;
    using objects::LoadFloat;
    using objects::RawTagAddress;
    using objects::Single;
    using objects::SingleBits;
    using objects::TlsSlot;
    using objects::ShiftBit;
    namespace ppc = cseries::ppc;
    using namespace h3::native::vars;
    namespace tls = h3::native::game::tls;

    constexpr uint32_t kNames = 0x8273D504;  // names of five ways to hold a weapon
    constexpr uint32_t kUnitKinds = 4099;

    // Whether the animation is over and stays at its last picture
    bool Holds(uint32_t state) { return AnimationIsPlaying(state) && (Load16(state + 12) & 1) != 0 && (Load8(state + 50) & 5) == 0; }
    // The outermost object that it is on. No value for NONE, or when they go round in a circle
    std::optional<uint32_t> Root(const PPCContext& ctx, uint32_t object)
    {
        // There is no object: let the original function handle it
        if (object == kNone)
            return std::nullopt;
        for (;;)
        {
            // +16 is the object this one is attached to; NONE at the outermost one
            uint32_t parent = Load32(Data(ctx, object) + 16);
            if (parent == kNone)
                return object;
            object = parent;
        }
    }
    // Whether one of the ten kinds of multiplayer games is going on
    bool EngineRuns(const PPCContext& ctx)
    {
        // The state says which kind of multiplayer game runs (1 to 10). Each kind has an entry in a table
        int32_t state = int32_t(Load32(TlsSlot(ctx, tls::kGameEngineGlobals) + 81228));
        return state >= 1 && state <= 10 && Load32(kGameEngines + uint32_t(state) * 4) != 0;
    }
    // The next player at this console, from a number on
    uint32_t UserFrom(const PPCContext& ctx, int32_t first)
    {
        for (int32_t i = first; i < 4; i++)
            if (Load32(TlsSlot(ctx, tls::kPlayerMappingGlobals) + uint32_t(i + 46) * 4) != kNone)
                return uint32_t(i);
        return kNone;
    }
    // A number with only the lowest `bits` bits on, or all 32 when `bits` is a multiple of 32
    uint32_t LowMask(uint32_t bits) { return (bits & 31) != 0 ? 0xFFFFFFFFu >> (32 - (bits & 31)) : 0xFFFFFFFFu; }
}

// Finds what a state of the motor can do under a certain number: its task.
//   In:  r3 the state {+64 its tasks, +68 how many}; r4 the task's number
//   Out: r3 = the task {+0 number, +4 name, then functions}, or 0: it isn't possible in this state
// (name unconfirmed)
H3_REPLACE_INT(820DC038, motor_state_find_task, {
    const uint32_t state = ctx.r3.u32;
    // Look through the list of addresses until a task has the right number (its first word)
    for (int32_t i = 0; i < Short(state + 68); i++)
        if (uint32_t task = Load32(Load32(state + 64) + uint32_t(i) * 4); Load32(task) == ctx.r4.u32)
            return task;
    return 0;
})

// Tells whether an animation has come to its end and stays on its last picture.
//   In:  r3 animation channel
//   Out: r3 = 1 or 0
// (name unconfirmed)
H3_REPLACE_INT(820DF848, animation_state_holds, { return Holds(ctx.r3.u32) ? 1u : 0u; })

// Tells whether an animation is playing and still moving.
//   In:  r3 animation channel
//   Out: r3 = 1 or 0
// (name unconfirmed)
H3_REPLACE_INT(820DCFC8, animation_state_moves_on, { return AnimationIsPlaying(ctx.r3.u32) && !Holds(ctx.r3.u32) ? 1u : 0u; })

// Tells whether an object's animation is still moving. If there is an animation laid over the main one (+52),
// that one counts.
//   In:  r3 the two channels, 52 bytes each {+128 flag 1: always yes}
//   Out: r3 = 1 or 0
// (name unconfirmed)
H3_REPLACE_INT(820EDF58, animation_layers_move_on, {
    const uint32_t layers = ctx.r3.u32;
    if ((Load16(layers + 128) & 1) != 0)
        return 1;
    // Use the animation on top if there is one, else the main one
    const uint32_t state = AnimationIsPlaying(layers + 52) ? layers + 52 : layers;
    return AnimationIsPlaying(state) && !Holds(state) ? 1u : 0u;
})

// Tells whether a channel has nothing to play, or its flag 4 (+50) asks for a new start.
//   In:  r3 animation channel
//   Out: r3 = 1 or 0
// (name unconfirmed)
H3_REPLACE_INT(8211A238, animation_state_needs_start,
    // Bit 2 (worth 4) of the flags is the one that asks for a new start
    { return AnimationIsPlaying(ctx.r3.u32) ? Load8(ctx.r3.u32 + 50) >> 2 & 1u : 1u; })

// Finds the picture of one animation that belongs with a picture of another, when they have different lengths.
// Halfway through the first gives halfway through the second.
//   In:  r3 the first animation {+16 how many pictures (frames)}; r4 the second; f1 the frame in the first
//   Out: f1 the frame in the second
// (name unconfirmed)
H3_REPLACE_FLOAT(820E01E0, animation_frame_in_other, {
    const uint32_t one = ctx.r3.u32, other = ctx.r4.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    const uint32_t pictures = SignedShort(one + 16), others = SignedShort(other + 16);
    Store64(ctx.r1.u32 - 8, uint64_t(int64_t(int32_t(others))));  // The original leaves these on the stack too
    Store64(ctx.r1.u32 - 16, uint64_t(int64_t(int32_t(others - 1))));
    // Scale the picture by how much longer the second animation is
    const double zero = Real(kZero), last = ToReal(others - 1), place = Single(Single(ToReal(others) / ToReal(pictures)) * ctx.f1.f64);
    // Not before the first picture or after the last one
    const double limited = place > zero ? place : zero;
    return limited < last ? limited : last;
})

// Gives the frame at a certain part of an animation.
//   In:  r3 animation {+16 how many frames}; f1 the part, 0 to 1
//   Out: f1 the frame
// (name unconfirmed)
H3_REPLACE_FLOAT(820EDA90, animation_part_frame, {
    const uint32_t animation = ctx.r3.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    const uint32_t lastPicture = SignedShort(animation + 16) - 1;
    Store64(ctx.r1.u32 - 16, uint64_t(int64_t(int32_t(lastPicture))));  // The original leaves this on the stack too
    // Go the asked part of the way to the last one, and not past either end
    const double zero = Real(kZero), last = ToReal(lastPicture), place = Single(last * ctx.f1.f64), limited = place > zero ? place : zero;
    return limited < last ? limited : last;
})

// Gives how many seconds into its animation a channel is.
//   In:  r3 animation channel
//   Out: f1 the seconds, or 0 when nothing plays
// (name unconfirmed)
H3_REPLACE_FLOAT(82102AC0, animation_state_seconds_get, {
    // Do the maths as the game's normal code does: keep very small numbers instead of making them 0
    ppc::FlushModeOff flushModeOff(ctx);
    // Animations have 30 frames a second, so multiply the frame by 1/30
    return AnimationIsPlaying(ctx.r3.u32) ? float(Single(Real(ctx.r3.u32 + 24) * Real(0x8202AED4))) : 0.0f;  // 1 / 30
})

// Gets ready to read how the animation that plays moves the whole object (its steps forward, for example).
//   In:  r3 animation channel
//   Out: r4 what is needed for reading, 12 bytes; r3 = 1, or 0 when nothing plays
// (name unconfirmed)
H3_REPLACE_INT(820E2080, animation_state_movement_open, {
    const uint32_t state = ctx.r3.u32, out = ctx.r4.u32;
    if (!AnimationIsPlaying(state))
        return 0;
    const uint32_t graph = TagData(Load32(state));
    return graph == 0 ? 0 : Call(ctx, base, animation_movement_open, graph, Load32(state + 8), out);
})

// Tells whether an animation has any movement stored.
//   In:  r3 what animation_state_movement_open gave
//   Out: r3 = 1 or 0
// (name unconfirmed)
H3_REPLACE_INT(820E2220, animation_movement_has_data, {
    const uint32_t accessor = ctx.r3.u32, header = Load32(accessor + 4);
    // Nothing to read, or no frames
    if (Load32(accessor) == 0 || header == 0 || Short(accessor + 10) <= 0)
        return 0;
    // The header has the size of each kind of data. If they are all 0, there is nothing
    const uint32_t bytes = uint32_t(Short(header + 6) + Short(header + 4) + Short(header + 2) + Byte(header + 1) + Byte(header));
    return int32_t(bytes + Load32(header + 12) + Load32(header + 8)) > 0 ? 1u : 0u;
})

// Gives a value that a script has set for one of an object's functions (which drive its lights, for example).
//   In:  r3 object handle; r4 the function's name
//   Out: r5 the value; r3 = 1, or 0 when no script has set one
// (name unconfirmed)
H3_REPLACE_INT(820E4318, object_function_override_get, {
    const uint32_t object = ctx.r3.u32, name = ctx.r4.u32, valueOut = ctx.r5.u32;
    constexpr uint32_t kHasOverrides = 0x800;
    GuestFrame frame(ctx, base, 16);
    // A flag says whether a script has set any, which saves the search
    if ((Load32(Data(ctx, object) + 172) & kHasOverrides) == 0)
        return 0;
    return Call(ctx, base, fade_value_get, object, name, valueOut, frame.Address(0));
})

// Tells whether a search through an object's contacts (places where something touches it) is at one that exists.
//   In:  r3 search {+4 object, +8 which group, +10 which entry of it}
//   Out: r3 = 1 or 0
// (name unconfirmed)
H3_REPLACE_INT(820E7990, object_contact_iterator_is_valid, {
    // The object's Havok part has a number of groups, and each group a number of entries
    const uint32_t iterator = ctx.r3.u32, body = Load32(Data(ctx, Load32(iterator + 4)) + 160);
    const int32_t group = Short(iterator + 8), entry = Short(iterator + 10);
    // An object without physics has none
    if (body == kNone)
        return 0;
    const uint32_t element = Load32(Load32(kPhysicsBodies) + 68) + (body & 0xFFFF) * 144;
    // The group has to exist
    if (group < 0 || group >= int32_t(Load32(element + 36)) || entry < 0)
        return 0;
    // And the entry in it (a group is 72 bytes, with its count at +4)
    return entry < int32_t(Load32(Load32(element + 32) + uint32_t(group) * 72 + 4)) ? 1u : 0u;
})

// Tells whether an object has an animation for a way of being (standing, driving...).
//   In:  r3 object handle; r4 to r6 the names of the mode, the weapon class and the weapon type (string ids)
//   Out: r3 = 1 or 0
// (name unconfirmed)
H3_REPLACE_INT(820E8418, object_has_mode_animation, {
    // An object's animation channel is somewhere in its data; +336 says where
    const uint32_t data = Data(ctx, ctx.r3.u32), animations = data + uint32_t(Short(data + 336));
    GuestFrame buffer(ctx, base, 80);
    const uint32_t handle = buffer.Address(16);
    h3::GuestRef<uint32_t>(handle) = kNone;
    // Arguments that don't fit in registers go on the stack: where to put the answer
    h3::GuestRef<uint32_t>(buffer.Address(4)) = handle;  // the stack argument
    Call(ctx, base, object_animation_find, animations, ctx.r4.u32, ctx.r5.u32, ctx.r6.u32, names::kIdle, 2u, buffer.Address(48),
        buffer.Address(32));
    // A negative index means it wasn't found
    return Short(handle + 2) >= 0 ? 1u : 0u;
})

// Finds an entry by its name in a table that is sorted by name.
//   In:  r3 table {+0 how many, +4 the entries}; r4 the name (string id); r5 how large an entry is
//   Out: r3 = the entry's address, or 0
// (name unconfirmed)
H3_REPLACE_INT(820E8850, animation_table_find, {
    const uint32_t table = ctx.r3.u32, name = ctx.r4.u32, entryBytes = ctx.r5.u32;
    // The table is sorted, so look in the middle and go on with the half that can still have the name
    int32_t first = 0, last = int32_t(Load32(table) - 1);
    while (first <= last)
    {
        const int32_t middle = int32_t(uint32_t(first) + uint32_t(last)) >> 1;
        // Compare the name there with the wanted one
        const uint32_t entry = Load32(table + 4) + uint32_t(middle) * entryBytes;
        const int32_t here = int32_t(Load32(entry));
        if (here == int32_t(name))
            return entry;
        if (here > int32_t(name))
            last = middle - 1;
        else
            first = middle + 1;
    }
    return 0;
})

// Tells whether an object's animations are in one of a few special modes.
//   In:  r3 object handle
//   Out: r3 = 1 or 0
// (name unconfirmed: "boarding" is a guess)
H3_REPLACE_INT(820ED230, object_is_in_boarding_mode, {
    // Which mode the animations are in: a string id, at +144 of the animation channel
    const uint32_t data = Data(ctx, ctx.r3.u32), mode = Load32(data + uint32_t(Short(data + 336)) + 144);
    // Objects that aren't units have only one such mode, 84
    if ((ShiftBit(Load8(ObjectEntry(ctx, ctx.r3.u32) + 3)) & kUnitKinds) == 0)
        return mode == names::kEnter ? 1u : 0u;
    // Units have five, in a list
    for (uint32_t i = 0; i < 5; i++)
        if (Load32(kNames + i * 4) == mode)
            return 1;
    return 0;
})

// Finds the sound that belongs to an animation.
//   In:  r3 animation graph; r4 the animation: which graph it is borrowed from (or -1) and which one it is
//   Out: r3 = the address of its sound reference, or 0
// (name unconfirmed)
H3_REPLACE_INT(820EDDC0, animation_graph_sound_get, {
    const uint32_t graph = ctx.r3.u32, handle = ctx.r4.u32;
    Store32(ctx.r1.u32 + 28, handle);  // The original leaves this on the stack too
    // The lower half says which animation it is, the upper half whose: -1 is this graph itself, else one of those that it has animations from
    const int32_t animation = int16_t(handle), other = int16_t(handle >> 16);
    if (animation < 0)
        return 0;
    uint32_t owner = graph;
    if (other != -1)
    {
        const uint32_t tag = other < int32_t(Load32(graph + 128)) ? Load32(Load32(graph + 132) + uint32_t(other) * 48 + 12) : kNone;
        owner = tag != kNone ? TagData(tag) : 0;
    }
    // An animation (136 bytes) says which sound it has; -1 is none. A sound has 28 bytes, with its reference at +4
    const int32_t sound = Byte(Load32(owner + 84) + uint32_t(animation) * 136 + 12);
    return sound == -1 ? 0 : Load32(owner + 60) + uint32_t(sound) * 28 + 4;
})

// Tells whether one of an object's physics bodies is moved by physics (Havok motion types 6 and 7 aren't).
//   In:  r3 {+32 the bodies, 72 bytes each}; r4 which one
//   Out: r3 = 1 or 0
// (name unconfirmed)
H3_REPLACE_INT(820EFBA8, body_shape_is_dynamic, {
    // Find the body, then the Havok body it belongs to, then its motion type
    const uint32_t kind = Load8(Load32(Load32(ctx.r3.u32 + 32) + ctx.r4.u32 * 72 + 64) + 168);
    return kind != 6 && kind != 7 ? 1u : 0u;
})

// Tells whether an object was placed by a map variant: a map that a player changed in Forge.
//   In:  r3 object handle
//   Out: r3 = 1 or 0; always 0 in other kinds of games
// (name unconfirmed)
H3_REPLACE_INT(820F4228, object_is_map_variant_placed, {
    // The kind of map at +20 of the game globals has to be 4, and the object needs a place in the variant (+208)
    return Load8(TlsSlot(ctx, tls::kGameGlobals) + 20) == simulation::kClient && Load32(Data(ctx, ctx.r3.u32) + 208) != kNone ? 1u : 0u;
})

// Tells whether a multiplayer game (with rules and a score) is running.
//   In:  nothing
//   Out: r3 = 1 or 0
// (name unconfirmed)
H3_REPLACE_INT(820F5268, game_engine_is_running, { return EngineRuns(ctx) ? 1u : 0u; })

// Gives an object's full health. For units it depends on the difficulty the game is played on.
//   In:  r3 object handle; r4 whether to leave the difficulty out
//   Out: f1 the health
// (name unconfirmed)
H3_REPLACE_FLOAT(820F5A58, object_body_vitality_get, {
    ppc::FlushModeOff flushModeOff(ctx);
    const uint32_t data = Data(ctx, ctx.r3.u32);
    // The health from the tag
    const float vitality = LoadFloat(data + 240);
    // Without the difficulty, or not a unit: that is the answer
    if ((ctx.r4.u32 & 0xFF) != 0 || (ShiftBit(uint32_t(Byte(data + 154))) & kUnitKinds) == 0)
        return vitality;
    // Ask how much health this unit's team gets on the current difficulty, and multiply
    Call(ctx, base, team_difficulty_value_get, 1u, Load32(data + 376));
    return float(Single(ctx.f1.f64 * double(vitality)));
})

// Gives 4 times the byte at +424 of an object's tag.
//   In:  r3 object handle, or NONE
//   Out: r3 = the number, 0 for NONE
// (name unconfirmed)
H3_REPLACE_INT(820F6478, object_definition_sample_count, {
    if (ctx.r3.u32 == kNone)
        // << 2 is times 4; & 0xFF keeps one byte
        return 0;
    return (uint32_t(Load8(RawTagAddress(Load32(Data(ctx, ctx.r3.u32))) + 424)) << 2) & 0xFF;
})

// Gives the first player at this console who is in the game.
//   In:  nothing
//   Out: r3 = 0 to 3, or NONE
// (name unconfirmed)
H3_REPLACE_INT(820F68C0, user_first_with_player, { return UserFrom(ctx, 0); })

// Gives the next player at this console who is in the game.
//   In:  r3 the one before, or NONE to begin
//   Out: r3 = 0 to 3, or NONE when there are no more
// (name unconfirmed)
H3_REPLACE_INT(820FC278, user_next_with_player, { return UserFrom(ctx, ctx.r3.u32 == kNone ? 0 : ctx.r3.s32 + 1); })

// Turns a node (a bone, or a part of a machine) so that it faces a direction.
//   In:  r3 node {+12 its rotation, a quaternion}; r4 the direction
//   Out: the node's rotation; r3 is what the last call left
// (name unconfirmed)
H3_REPLACE_INT(820F8248, node_rotation_from_direction, {
    const uint32_t node = ctx.r3.u32, direction = ctx.r4.u32;
    GuestFrame frame(ctx, base, 32);
    constexpr uint32_t kForward = 0x8203AACC;  // (1, 0, 0)
    // Make the direction 1 long. One without a length becomes "forward", (1, 0, 0)
    const uint32_t wanted = frame.Address(0);
    Copy(wanted, direction, 12);
    Call(ctx, base, vector3d_normalize_with_fallback, wanted, kForward);
    // The rotation that turns "forward" into it
    return Call(ctx, base, quaternion_from_vectors, node + 12, kForward, wanted);
})

// Turns a loudness from 0 to 1 into decibels, the unit the sound hardware wants.
//   In:  f1 the loudness
//   Out: r3 = the raw bits of a float from -64 (silence) to 0 (full)
// (name unconfirmed)
H3_REPLACE_INT(820F9528, gain_to_decibels, {
    ppc::FlushModeOff flushModeOff(ctx);
    double gain = ctx.f1.f64, least = Real(0x8203AA58), decibels = least;  // -64.0
    // The logarithm only exists above 0. Exactly 0 is silence
    if (gain > 0.0)
    {
        ctx.f1.f64 = gain < 1.0 ? gain : 1.0;
        Call(ctx, base, game_log10);
        // Decibels are 20 times the logarithm, so half as loud is about 6 lower
        decibels = Single(Single(ctx.f1.f64) * 20.0);
        // Keep it between silence (-64) and full (0)
        decibels = !(decibels > least) ? least : decibels < 0.0 ? decibels : 0.0;
    }
    return Call(ctx, base, decibels_clamp, SingleBits(decibels));
})

// Tells whether the outermost object something is attached to has flag 0x40 in its header.
//   In:  r3 object handle
//   Out: r3 = 1 or 0
// (name unconfirmed)
H3_REPLACE_INT(820FC768, object_root_has_flag_40, {
    std::optional<uint32_t> root = Root(ctx, ctx.r3.u32);
    if (!root)
        // 0x40 is bit 6
        return std::nullopt;
    return Load8(ObjectEntry(ctx, *root) + 2) >> 6 & 1u;
})

// Stores 20 bytes about an object in the list of every cluster (small area of the level) it is in.
//   In:  r3 {+0 the entries per cluster, +4 the entries per object, +8 each cluster's first entry}; r4 object; r5 the
//        object's first entry; r7 the 20 bytes
//   Out: r3 is what the original leaves there
// (name unconfirmed)
H3_REPLACE_INT(820FC958, object_cluster_payload_set, {
    const uint32_t lists = ctx.r3.u32, object = ctx.r4.u32, first = ctx.r5.u32, payload = ctx.r7.u32;
    constexpr uint32_t kPayloadBytes = 20;
    GuestFrame frame(ctx, base, 48);
    const auto Entry = [](uint32_t table, uint32_t handle) { return Load32(table + 68) + Load32(table + 36) * (handle & 0xFFFF); };
    uint32_t left = lists;
    // Go through the clusters that the object is in
    for (uint32_t at = first; at != kNone;)
    {
        const uint32_t place = Entry(Load32(lists + 4), at), cluster = Load32(place + 4), members = Load32(lists);
        Store16(frame.Address(0), cluster);  // the original takes the number apart there
        // Go through everything that is in this cluster, until this object
        uint32_t member = Load32(Load32(lists + 8) + Signed16(cluster) * 4);
        while (member != kNone && Load32(Entry(members, member) + 4) != object)
            member = Load32(Entry(members, member) + 8);
        if (member != kNone)
            left = Call(ctx, base, memory_copy, Entry(members, member) + 12, payload, kPayloadBytes);
        at = Load32(place + 8);
    }
    return left;
})

// Tells whether an object is attached to another one, directly or through others.
//   In:  r3 the other; r4 the object
//   Out: r3 = 1 when it is (or when they are the same), else 0
// (name unconfirmed)
H3_REPLACE_INT(820FD350, object_hangs_on, {
    uint32_t other = ctx.r3.u32, object = ctx.r4.u32;
    while (other != kNone && object != kNone)
    {
        // Found it
        if (object == other)
            return 1;
        // Go on to what this one is attached to
        object = Load32(Data(ctx, object) + 16);
    }
    return 0;
})

// Tells whether more than a certain part of a memory pool is in use.
//   In:  r3 pool, or 0
//   Out: r3 = 1 or 0
// (name unconfirmed)
H3_REPLACE_INT(821036D0, memory_pool_is_full, {
    const uint32_t pool = ctx.r3.u32;
    constexpr uint32_t kScale = 0x82000A28, kMost = 0x8202B1F8;  // 1 / 450, and how much is allowed
    if (pool == 0)
        return 0;
    ppc::FlushModeOff flushModeOff(ctx);
    const uint32_t used = Load32(pool + 0x384D84) + Load32(pool + 0x384D80);
    Store64(ctx.r1.u32 - 16, uint64_t(int64_t(int32_t(used))));  // The original leaves this on the stack too
    return Single(ToReal(used) * Real(kScale)) > Real(kMost);
})

// Gives how much more memory textures may take: 16 MB, or nothing when their pool is full.
//   In:  nothing
//   Out: r3 = the number of bytes
// (name unconfirmed)
H3_REPLACE_INT(821045B0, texture_pool_extra_get, {
    constexpr uint32_t kSixteenMegabytes = 0x01000000;
    GuestFrame frame(ctx, base, 16);
    return True(Call(ctx, base, memory_pool_is_full, Load32(kPhysicsMemory + 0x3AB99C))) ? 0 : kSixteenMegabytes;
})

// Gives a Havok body's property 0x2004 (see havok_body_get_object in cseries/hash_tables.cpp).
//   In:  r3 Havok body {+76 its properties, 16 bytes each, +80 how many}
//   Out: r3 = the value (its low 32 bits), or NONE
// (name unconfirmed)
H3_REPLACE_INT(82104E90, havok_body_get_property_2004, {
    const uint32_t list = ctx.r3.u32;
    // Look for property 0x2004. Each one is 16 bytes: its number, then at +8 a 64-bit value
    for (int32_t i = 0; i < int32_t(Load32(list + 80)); i++)
        if (Load32(Load32(list + 76) + uint32_t(i) * 16) == 0x2004)
            return Load32(Load32(list + 76) + uint32_t(i) * 16 + 12);
    return kNone;
})

// Asks another function (object_havok_component_get_flag_9) about two shapes of the physics, when at least one of them is of type 2.
//   In:  r4 and r5 the shapes {+24 type}; r6 where to put a byte with more about it
//   Out: r3 = 1 when it says yes for either order
// (name unconfirmed: that it is about touching is a guess)
H3_REPLACE_INT(82105678, shapes_touch, {
    const uint32_t one = ctx.r4.u32, other = ctx.r5.u32, out = ctx.r6.u32;
    constexpr uint32_t kWantedType = 2;
    GuestFrame frame(ctx, base, 32);
    if (Load8(other + 24) != kWantedType && Load8(one + 24) != kWantedType)
        return 0;
    return True(Call(ctx, base, object_havok_component_get_flag_9, one, other, out))
        || True(Call(ctx, base, object_havok_component_get_flag_9, other, one, out));
})

// Finds the highest bit that is on in a set.
//   In:  r3 the set; r4 how many bits it has
//   Out: r3 = the bit's number, or NONE when all are off
// (name unconfirmed)
H3_REPLACE_INT(821099A8, bit_set_highest, {
    // How many words of 32 bits that is, rounded up
    const int32_t words = (ctx.r4.s32 + 31) >> 5;
    // The original would read the word before the set. Let it do that itself
    if (words <= 0)
        return std::nullopt;  // the original reads the word before
    // From the last word to the first. Of the last word only the bits that belong to the set count (LowMask)
    for (int32_t i = words - 1; i >= 0; i--)
        if (uint32_t word = Load32(ctx.r3.u32 + uint32_t(i) * 4) & (i == words - 1 ? LowMask(ctx.r4.u32) : kNone))
            // Counting the zeros above the highest bit that is on gives its number
            return uint32_t(i * 32 + 31 - __builtin_clz(word));
    return kNone;
})

// Finds the lowest bit that is on in a set.
//   In:  r3 the set; r4 how many bits it has
//   Out: r3 = the bit's number, or NONE when all are off
// (name unconfirmed)
H3_REPLACE_INT(82119DE8, bit_set_lowest, {
    // How many words of 32 bits that is, rounded up
    const int32_t words = (ctx.r4.s32 + 31) >> 5;
    if (words <= 0)
        return std::nullopt;
    // From the first word to the last. Of the last word only the bits that belong to the set count (LowMask)
    for (int32_t i = 0; i < words; i++)
        if (uint32_t word = Load32(ctx.r3.u32 + uint32_t(i) * 4) & (i == words - 1 ? LowMask(ctx.r4.u32) : kNone))
            // Counting the zeros below the lowest bit that is on gives its number
            return uint32_t(i * 32 + __builtin_ctz(word));
    return kNone;
})

// Finds an object's place in the list of things that move first each tick ("object early movers").
//   In:  r3 object handle; the outermost object it is attached to counts
//   Out: r3 = the place, or NONE
// (name unconfirmed)
H3_REPLACE_INT(8210DF38, object_group_index_get, {
    // Objects that are attached to each other move together, so the outermost one counts
    std::optional<uint32_t> root = Root(ctx, ctx.r3.u32);
    if (!root)
        return std::nullopt;
    const uint32_t data = Data(ctx, *root), groups = TlsSlot(ctx, tls::kEarlyMovers);
    // Two flags; without either of them it isn't in the list
    if ((Load32(data + 172) & 6) == 0)
        return kNone;
    // Look for its number (+164) in the list
    for (int32_t i = 0; i < int32_t(Load32(groups + 9856)); i++)
        if (Load32(groups + 9728 + uint32_t(i) * 4) == Load32(data + 164))
            return uint32_t(i);
    return kNone;
})

// Gives how much memory is left for new objects.
//   In:  nothing
//   Out: r3 = the number of bytes
// (name unconfirmed)
H3_REPLACE_INT(82112C68, object_memory_free_get, {
    // The heap's size, and where in it the first and the last block are
    const uint32_t heap = TlsSlot(ctx, tls::kObjectPool), last = Load32(heap + 56), first = Load32(heap + 48), size = Load32(heap + 40);
    // Nothing in it: all of it is free
    if (last == 0)
        return size;
    // A block starts with its size. From the start of the first to the end of the last is in use
    const uint32_t block = heap + last;
    return size - (Load32(block) - (first != 0 ? heap + first : 0) + block);
})

// Tells whether at least one of five handles in a record isn't NONE.
//   In:  r3 record {+56, +64, +72, +76, +80}
//   Out: r3 = 1 or 0
// (name unconfirmed: "contacts" is a guess)
H3_REPLACE_INT(821154A8, biped_has_contacts, {
    for (uint32_t offset : { 56u, 64u, 72u, 76u, 80u })
        if (Load32(ctx.r3.u32 + offset) != kNone)
            return 1;
    return 0;
})

// Counts the impacts of a body: groups of contacts, each with a sound and dust of its own.
//   In:  r3 the body {.., +16 the list of its impacts}
//   Out: r3 = how many
// (name unconfirmed)
H3_REPLACE_INT(821159A0, body_count_impacts, {
    const uint32_t list = Load32(ctx.r3.u32 + 16);
    if (list == kNone)
        return 0;
    return uint32_t(Short(TlsElement(ctx, tls::kImpactLists, list, 136) + 2));
})

// Gives how far a player pulls the trigger they pull the most.
//   In:  r3 which player at this console
//   Out: f1 0 to 1
// (name unconfirmed)
H3_REPLACE_FLOAT(8211A288, user_trigger_get, {
    ppc::FlushModeOff flushModeOff(ctx);
    // Each player has 108 bytes of what they do with the controller, with the two triggers next to each other
    const uint32_t input = TlsSlot(ctx, tls::kPlayerControlGlobals) + ctx.r3.u32 * 108;
    return Real(input + 1028) > Real(input + 1032) ? LoadFloat(input + 1028) : LoadFloat(input + 1032);
})

// Gives the number at +1002 of a player's input.
//   In:  r3 which player at this console, or NONE
//   Out: r3 = the number, or NONE
// (name unconfirmed: "weapon" is a guess)
H3_REPLACE_INT(8211A2B8, user_input_weapon_get, {
    return ctx.r3.u32 == kNone ? kNone : uint32_t(Load16(TlsSlot(ctx, tls::kPlayerControlGlobals) + ctx.r3.u32 * 108 + 1002));
})

// Gives the number at +2 of what an actor knows about its target.
//   In:  r3 the actor's data {+1196 the target}
//   Out: r3 = the number, or 0 without a target
// (name unconfirmed)
H3_REPLACE_INT(8211BB78, actor_target_memory_get, {
    // sub_820AFAF0 finds what the actor knows about it
    const uint32_t target = Load32(ctx.r3.u32 + 1196), flags = target != kNone ? Call(ctx, base, prop_reference_get_visibility_record, target)
        : 0;
    return flags != 0 ? uint32_t(Load16(flags + 2)) : 0u;
})

// Tells whether an actor was at a firing point not long ago, so that it doesn't keep going back to the same one.
//   In:  r3 actor handle; r4 the point
//   Out: r3 = 1 when it is one of the last four
// (name unconfirmed)
H3_REPLACE_INT(8211D998, actor_recently_used_point, {
    // Actors are 2700 bytes each
    const uint32_t actor = Actor(ctx, ctx.r3.u32), point = ctx.r4.u32;
    // Two special values mean "no point"
    if (point == Load32(0x8272D274) || point == Load32(0x8272D278))
        return 0;
    // The last four points, 6 bytes each
    for (uint32_t i = 0; i < 4; i++)
        if (Load32(actor + 1466 + i * 6) == point)
            return 1;
    return 0;
})

// Finds which entry comes just before a certain one in a series that goes round.
//   In:  r3 what the series belongs to; r4 the entry; r5 passed along
//   Out: r3 = the one before it, or 0xFFFF
// (name unconfirmed: the series is that of sub_8211F818, which seems to go along the edges of a pathfinding area)
H3_REPLACE_INT(8211F788, squad_member_before, {
    uint32_t member = ctx.r4.u32, before = kNone;
    // Set up the cursor on the stack, starting at the entry itself
    GuestFrame buffer(ctx, base, 48);
    const uint32_t iterator = buffer.Address(0);
    h3::GuestRef<uint16_t>(iterator) = 0xFFFF;
    h3::GuestRef<uint16_t>(iterator + 2) = uint16_t(member);
    h3::GuestRef<uint16_t>(iterator + 4) = uint16_t(member);
    h3::GuestRef<uint32_t>(iterator + 8) = ctx.r5.u32;
    h3::GuestRef<uint32_t>(iterator + 12) = kNone;
    h3::GuestRef<uint32_t>(iterator + 20) = ctx.r3.u32;
    h3::GuestRef<uint16_t>(iterator + 24) = 0;
    // The first step gives the entry itself. Then go round until it comes again, and remember the last one before it
    Call(ctx, base, pathfinding_link_iterator_next, iterator);
    while (Call(ctx, base, pathfinding_link_iterator_next, iterator) != 0 && Load16(iterator) != member)
    {
        before = Load16(iterator);
    }
    return before & 0xFFFF;
})
