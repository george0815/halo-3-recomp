// Small questions about animations and objects, players at this console, and sets of bits (docs/ROADMAP.md 6.3).
//
// An "animation graph" is a tag with all the animations of a character or machine. An object plays them through
// "channels": +0 the graph, +8 which animation, +17 whether it is on, +24 where in the animation it is (in
// frames, 30 a second).
//
// Some functions also write what the original leaves on the stack. The game sometimes reads old stack contents by
// mistake, so even that has to be the same. H3Native/README.md explains how to read these functions; names are
// guesses.

#include "cseries/call_frame.h"
#include "cseries/ppc_float.h"
#include "cseries/store_overlay.h"
#include "game/game_state_layout.h"
#include "guest_call.h"
#include "objects/object_reads.h"
#include "replace.h"
#include "types/string_names.h"

#include <cmath>
#include <cstdint>
#include <optional>

namespace names = h3::native::names;  // the game's own names for parts, animations and values

PPC_EXTERN_FUNC(sub_820AFAF0);  // prop_reference_get_visibility_record: a target's flags
PPC_EXTERN_FUNC(sub_820CA4E0);  // team_difficulty_value_get
PPC_EXTERN_FUNC(sub_820D93F8);  // vector3d_normalize_with_fallback
PPC_EXTERN_FUNC(sub_820E20F8);  // animation_movement_open
PPC_EXTERN_FUNC(sub_820E84A8);  // object_animation_find
PPC_EXTERN_FUNC(sub_820F82A8);  // quaternion_from_vectors
PPC_EXTERN_FUNC(sub_820F95E0);  // log10: logarithm to base 10
PPC_EXTERN_FUNC(sub_820F9790);  // decibels_clamp
PPC_EXTERN_FUNC(sub_8211F818);  // pathfinding_link_iterator_next
PPC_EXTERN_FUNC(sub_822626A0);  // object_havok_component_get_flag_9
PPC_EXTERN_FUNC(sub_8232FF10);  // fade_value_get

namespace
{
    namespace objects = h3::native::objects;
    namespace ppc = h3::native::cseries::ppc;
    namespace tls = h3::native::game::tls;
    using h3::native::Call;
    using h3::native::GuestFrame;
    using h3::native::cseries::PushFrame;
    using h3::native::cseries::Store64;
    using h3::native::cseries::StoreOverlay;
    using objects::Load16;
    using objects::Load32;
    using objects::Load8;
    using objects::Single;

    constexpr uint32_t kNone = 0xFFFFFFFF;

    // Reads a float from the game's memory
    double Real(uint32_t address) { return double(objects::LoadFloat(address)); }
    // Reads a 16-bit number that can be below 0
    int32_t Short(uint32_t address) { return int16_t(Load16(address)); }
    // Reads an 8-bit number that can be below 0
    int32_t Byte(uint32_t address) { return int8_t(Load8(address)); }
    // An object's entry in the table of all objects: 16 bytes, with its type at +3 and the address of its data at +12
    uint32_t Header(const PPCContext& ctx, uint32_t object)
    {
        return Load32(objects::TlsSlot(ctx, tls::kObjects) + 68) + ((object << 4) & 0x000FFFF0);
    }
    // An object's data: where it is, how fast it moves, what it belongs to, and so on
    uint32_t Data(const PPCContext& ctx, uint32_t object) { return Load32(Header(ctx, object) + 12); }

    constexpr uint32_t kNames = 0x8273D504;  // names of five ways to hold a weapon
    constexpr uint32_t kUnitKinds = 4099;

    bool Playing(uint32_t state)
    {
        // On (+17), with a real animation graph (+0) and a real animation (+10; the top bit means none)
        return Load8(state + 17) != 0 && Load32(state) != kNone && Load16(state + 10) < 0x8000;
    }
    // Whether the animation is over and stays at its last picture
    bool Holds(uint32_t state) { return Playing(state) && (Load16(state + 12) & 1) != 0 && (Load8(state + 50) & 5) == 0; }
    // The outermost object that it is on. No value for NONE, or when they go round in a circle
    std::optional<uint32_t> Root(const PPCContext& ctx, uint32_t object)
    {
        // There is no object: let the original function handle it
        if (object == kNone)
            return std::nullopt;
        for (uint32_t steps = 0; steps < 256; steps++)
        {
            // +16 is the object this one is attached to; NONE at the outermost one
            uint32_t parent = Load32(Data(ctx, object) + 16);
            if (parent == kNone)
                return object;
            object = parent;
        }
        return std::nullopt;
    }
    // Whether one of the ten kinds of multiplayer games is going on
    bool EngineRuns(const PPCContext& ctx)
    {
        // The state says which kind of multiplayer game runs (1 to 10). Each kind has an entry in a table
        int32_t state = int32_t(Load32(objects::TlsSlot(ctx, 100) + 81228));
        return state >= 1 && state <= 10 && Load32(0x827C5F00 + uint32_t(state) * 4) != 0;
    }
    // The next player at this console, from a number on
    uint32_t UserFrom(const PPCContext& ctx, int32_t first)
    {
        for (int32_t i = first; i < 4; i++)
            if (Load32(objects::TlsSlot(ctx, 216) + uint32_t(i + 46) * 4) != kNone)
                return uint32_t(i);
        return kNone;
    }
    // Whether a store is fuller than allowed
    bool PoolIsFull(uint32_t pool)
    {
        // Two counts together, times a scale, against a limit that is part of the game's data
        int32_t used = int32_t(Load32(pool + 0x384D84) + Load32(pool + 0x384D80));
        return Single(Single(double(used)) * Real(0x82000A28)) > Real(0x8202B1F8);
    }
    // A number with only the lowest `bits` bits on, or all 32 when `bits` is a multiple of 32
    uint32_t LowMask(uint32_t bits) { return (bits & 31) != 0 ? 0xFFFFFFFFu >> (32 - (bits & 31)) : 0xFFFFFFFFu; }
}

// Finds what a state of the motor can do under a certain number: its task.
//   In:  r3 the state {+64 its tasks, +68 how many}; r4 the task's number
//   Out: r3 = the task {+0 number, +4 name, then functions}, or 0: it isn't possible in this state
// (name unconfirmed)
H3_REPLACE_INT(820DC038, motor_state_find_task, {
    uint32_t state = ctx.r3.u32;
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
H3_REPLACE_INT(820DCFC8, animation_state_moves_on, { return Playing(ctx.r3.u32) && !Holds(ctx.r3.u32) ? 1u : 0u; })

// Tells whether an object's animation is still moving. If there is an animation laid over the main one (+52),
// that one counts.
//   In:  r3 the two channels, 52 bytes each {+128 flag 1: always yes}
//   Out: r3 = 1 or 0
// (name unconfirmed)
H3_REPLACE_INT(820EDF58, animation_layers_move_on, {
    uint32_t layers = ctx.r3.u32;
    if ((Load16(layers + 128) & 1) != 0)
        return 1;
    // Use the animation on top if there is one, else the main one
    uint32_t state = Playing(layers + 52) ? layers + 52 : layers;
    return Playing(state) && !Holds(state) ? 1u : 0u;
})

// Tells whether a channel has nothing to play, or its flag 4 (+50) asks for a new start.
//   In:  r3 animation channel
//   Out: r3 = 1 or 0
// (name unconfirmed)
H3_REPLACE_INT(8211A238, animation_state_needs_start,
    // Bit 2 (worth 4) of the flags is the one that asks for a new start
    { return Playing(ctx.r3.u32) ? Load8(ctx.r3.u32 + 50) >> 2 & 1u : 1u; })

// Finds the picture of one animation that belongs with a picture of another, when they have different lengths.
// Halfway through the first gives halfway through the second.
//   In:  r3 the first animation {+16 how many pictures (frames)}; r4 the second; f1 the frame in the first
//   Out: f1 the frame in the second
// (name unconfirmed)
H3_REPLACE_STORES_FLOAT(820E01E0, animation_frame_in_other, {
    // Do the maths as the game's normal code does: keep very small numbers instead of making them 0
    ppc::FlushModeOff flushModeOff(ctx);
    int32_t frames = Short(ctx.r3.u32 + 16), others = Short(ctx.r4.u32 + 16);
    // The original puts the lengths on the stack to turn them into floats; the check compares that
    stores.Store64(ctx.r1.u32 - 8, uint64_t(int64_t(others)));
    stores.Store64(ctx.r1.u32 - 16, uint64_t(int64_t(others) - 1));
    // Scale the frame by how much longer the second animation is
    double value = Single(Single(double(others) / double(frames)) * ctx.f1.f64), last = double(others - 1);
    // Not before the first frame or after the last (which is the length minus 1)
    value = value > 0.0 ? value : 0.0;
    return float(value < last ? value : last);
})

// Gives the frame at a certain part of an animation.
//   In:  r3 animation {+16 how many frames}; f1 the part, 0 to 1
//   Out: f1 the frame
// (name unconfirmed)
H3_REPLACE_STORES_FLOAT(820EDA90, animation_part_frame, {
    // Do the maths as the game's normal code does: keep very small numbers instead of making them 0
    ppc::FlushModeOff flushModeOff(ctx);
    int32_t frames = Short(ctx.r3.u32 + 16);
    // The original puts the length on the stack to turn it into a float; the check compares that
    stores.Store64(ctx.r1.u32 - 16, uint64_t(int64_t(frames) - 1));
    // The last frame is the length minus 1. Go the asked part of the way there, and not past either end
    double last = double(frames - 1), value = Single(last * ctx.f1.f64);
    value = value > 0.0 ? value : 0.0;
    return float(value < last ? value : last);
})

// Gives how many seconds into its animation a channel is.
//   In:  r3 animation channel
//   Out: f1 the seconds, or 0 when nothing plays
// (name unconfirmed)
H3_REPLACE_FLOAT(82102AC0, animation_state_seconds_get, {
    // Do the maths as the game's normal code does: keep very small numbers instead of making them 0
    ppc::FlushModeOff flushModeOff(ctx);
    // Animations have 30 frames a second, so multiply the frame by 1/30
    return Playing(ctx.r3.u32) ? float(Single(Real(ctx.r3.u32 + 24) * Real(0x8202AED4))) : 0.0f;  // 1 / 30
})

// Gets ready to read how the animation that plays moves the whole object (its steps forward, for example).
//   In:  r3 animation channel
//   Out: r4 what is needed for reading, 12 bytes; r3 = 1, or 0 when nothing plays
// (name unconfirmed)
H3_REPLACE_STORES(820E2080, animation_state_movement_open, {
    // Find the animation graph that is playing
    uint32_t state = ctx.r3.u32, out = ctx.r4.u32, graph = Playing(state) ? objects::RawTagAddress(Load32(state)) : 0;
    if (graph == 0)
        return 0;
    // The function that is called writes its answer to memory, so give it a place on the stack and copy it after
    GuestFrame buffer(ctx, base, 16);
    for (uint32_t i = 0; i < 12; i += 4)
        h3::GuestRef<uint32_t>(buffer.Address(i)) = Load32(out + i);
    uint32_t result = Call(ctx, base, sub_820E20F8, graph, Load32(state + 8), buffer.Address(0));
    for (uint32_t i = 0; i < 12; i += 4)
        stores.Store32(out + i, Load32(buffer.Address(i)));
    return result;
})

// Tells whether an animation has any movement stored.
//   In:  r3 what animation_state_movement_open gave
//   Out: r3 = 1 or 0
// (name unconfirmed)
H3_REPLACE_INT(820E2220, animation_movement_has_data, {
    uint32_t accessor = ctx.r3.u32, header = Load32(accessor + 4);
    // Nothing to read, or no frames
    if (Load32(accessor) == 0 || header == 0 || Short(accessor + 10) <= 0)
        return 0;
    // The header has the size of each kind of data. If they are all 0, there is nothing
    uint32_t bytes = uint32_t(Short(header + 6) + Short(header + 4) + Short(header + 2) + Byte(header + 1) + Byte(header));
    return int32_t(bytes + Load32(header + 12) + Load32(header + 8)) > 0 ? 1u : 0u;
})

// Gives a value that a script has set for one of an object's functions (which drive its lights, for example).
//   In:  r3 object handle; r4 the function's name
//   Out: r5 the value; r3 = 1, or 0 when no script has set one
// (name unconfirmed)
H3_REPLACE_STORES(820E4318, object_function_override_get, {
    StoreOverlay memory(stores);
    uint32_t object = ctx.r3.u32, out = ctx.r5.u32;
    // What the original leaves on the stack; the check compares that too
    PushFrame(memory, ctx, 32, 96);
    // A flag says whether a script has set any, which saves the search
    if ((Load32(Data(ctx, object) + 172) & 0x800) == 0)
        return 0;
    // Ask for the value; the answer goes to the stack first and then to the caller
    GuestFrame buffer(ctx, base, 32);
    h3::GuestRef<uint32_t>(buffer.Address(16)) = Load32(out);
    uint32_t result = Call(ctx, base, sub_8232FF10, object, ctx.r4.u32, buffer.Address(16), buffer.Address(0));
    memory.Store32(out, Load32(buffer.Address(16)));
    return result;
})

// Tells whether a cursor over an object's Havok parts is at one that exists.
//   In:  r3 cursor {+4 object, +8 which group, +10 which entry of it}
//   Out: r3 = 1 or 0
// (name unconfirmed)
H3_REPLACE_INT(820E7990, object_frame_event_iterator_is_valid, {
    // The object's Havok part has a number of groups, and each group a number of entries
    uint32_t iterator = ctx.r3.u32, body = Load32(Data(ctx, Load32(iterator + 4)) + 160);
    int32_t group = Short(iterator + 8), entry = Short(iterator + 10);
    // An object without physics has none
    if (body == kNone)
        return 0;
    uint32_t element = Load32(Load32(0x828C425C) + 68) + (body & 0xFFFF) * 144;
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
    uint32_t data = Data(ctx, ctx.r3.u32), animations = data + uint32_t(Short(data + 336));
    GuestFrame buffer(ctx, base, 80);
    uint32_t handle = buffer.Address(16);
    h3::GuestRef<uint32_t>(handle) = kNone;
    // Arguments that don't fit in registers go on the stack: where to put the answer
    h3::GuestRef<uint32_t>(buffer.Address(4)) = handle;  // the stack argument
    Call(ctx, base, sub_820E84A8, animations, ctx.r4.u32, ctx.r5.u32, ctx.r6.u32, names::kIdle, 2u, buffer.Address(48),
        buffer.Address(32));
    // A negative index means it wasn't found
    return Short(handle + 2) >= 0 ? 1u : 0u;
})

// Finds an entry by its name in a table that is sorted by name.
//   In:  r3 table {+0 how many, +4 the entries}; r4 the name (string id); r5 how large an entry is
//   Out: r3 = the entry's address, or 0
// (name unconfirmed)
H3_REPLACE_STORES(820E8850, animation_table_find, {
    uint32_t table = ctx.r3.u32, entries = Load32(table + 4);
    int32_t low = 0, high = int32_t(Load32(table)) - 1, name = ctx.r4.s32;
    // The original saves a register on the stack; the check compares that
    stores.Store64(ctx.r1.u32 - 8, ctx.r31.u64);
    // The table is sorted, so look in the middle and go on with the half that can still have the name
    while (low <= high)
    {
        int32_t middle = (high + low) >> 1;
        bool last = high == low;
        uint32_t entry = entries + uint32_t(middle) * ctx.r5.u32;
        int32_t key = int32_t(Load32(entry));
        // Found it
        if (key == name)
            return entry;
        // Too far: go on in the lower half, or else in the upper one
        if (key > name)
            high = middle - 1;
        else
            low = middle + 1;
        // That was the only one left
        if (last)
            break;
    }
    return 0;
})

// Tells whether an object's animations are in one of a few special modes.
//   In:  r3 object handle
//   Out: r3 = 1 or 0
// (name unconfirmed: "boarding" is a guess)
H3_REPLACE_INT(820ED230, object_is_in_boarding_mode, {
    // Which mode the animations are in: a string id, at +144 of the animation channel
    uint32_t data = Data(ctx, ctx.r3.u32), mode = Load32(data + uint32_t(Short(data + 336)) + 144);
    // Objects that aren't units have only one such mode, 84
    if ((objects::ShiftBit(Load8(Header(ctx, ctx.r3.u32) + 3)) & kUnitKinds) == 0)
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
H3_REPLACE_STORES(820EDDC0, animation_graph_sound_get, {
    uint32_t graph = ctx.r3.u32, handle = ctx.r4.u32;
    // The two halves of the handle
    int32_t inherited = int16_t(uint16_t(handle >> 16)), animation = int16_t(uint16_t(handle));
    // The original leaves the handle on the stack; the check compares that
    stores.Store32(ctx.r1.u32 + 28, handle);
    if (animation < 0)
        return 0;
    // The animation belongs to another graph that this one borrows from: go to that graph's tag
    if (inherited != -1)
    {
        // The original would read from address 0 here. Let it do that itself
        if (inherited >= int32_t(Load32(graph + 128)))
            return std::nullopt;  // the original reads through null
        uint32_t tag = Load32(Load32(graph + 132) + uint32_t(inherited * 48) + 12);
        if (tag == kNone)
            return std::nullopt;
        graph = objects::RawTagAddress(tag);
    }
    // An animation (136 bytes) says which sound it has; -1 is none. A sound is 28 bytes, and its reference is at +4
    int32_t sound = Byte(Load32(graph + 84) + uint32_t(animation) * 136 + 12);
    return sound == -1 ? 0u : Load32(graph + 60) + uint32_t(sound * 28) + 4;
})

// Tells whether one of an object's physics bodies is moved by physics (Havok motion types 6 and 7 aren't).
//   In:  r3 {+32 the bodies, 72 bytes each}; r4 which one
//   Out: r3 = 1 or 0
// (name unconfirmed)
H3_REPLACE_INT(820EFBA8, body_shape_is_dynamic, {
    // Find the body, then the Havok body it belongs to, then its motion type
    uint32_t kind = Load8(Load32(Load32(ctx.r3.u32 + 32) + ctx.r4.u32 * 72 + 64) + 168);
    return kind != 6 && kind != 7 ? 1u : 0u;
})

// Tells whether an object was placed by a map variant: a map that a player changed in Forge.
//   In:  r3 object handle
//   Out: r3 = 1 or 0; always 0 in other kinds of games
// (name unconfirmed)
H3_REPLACE_INT(820F4228, object_is_map_variant_placed, {
    // The kind of map at +20 of the game globals has to be 4, and the object needs a place in the variant (+208)
    return Load8(objects::TlsSlot(ctx, 128) + 20) == 4 && Load32(Data(ctx, ctx.r3.u32) + 208) != kNone ? 1u : 0u;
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
    uint32_t data = Data(ctx, ctx.r3.u32);
    // The health from the tag
    float vitality = objects::LoadFloat(data + 240);
    // Without the difficulty, or not a unit: that is the answer
    if ((ctx.r4.u32 & 0xFF) != 0 || (objects::ShiftBit(uint32_t(Byte(data + 154))) & kUnitKinds) == 0)
        return vitality;
    // Ask how much health this unit's team gets on the current difficulty, and multiply
    Call(ctx, base, sub_820CA4E0, 1u, Load32(data + 376));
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
    return (uint32_t(Load8(objects::RawTagAddress(Load32(Data(ctx, ctx.r3.u32))) + 424)) << 2) & 0xFF;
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
H3_REPLACE_STORES(820F8248, node_rotation_from_direction, {
    ppc::FlushModeOff flushModeOff(ctx);
    StoreOverlay memory(stores);
    constexpr uint32_t kForward = 0x8203AACC;  // (1, 0, 0): forward
    uint32_t out = ctx.r3.u32 + 12, direction = ctx.r4.u32;
    // What the original leaves on the stack; the check compares that too
    PushFrame(memory, ctx, 32, 112);
    GuestFrame buffer(ctx, base, 32);
    // Copy the direction, because its length is going to change
    uint32_t vector = buffer.Address(0), rotation = buffer.Address(16);
    for (uint32_t i = 0; i < 12; i += 4)
        h3::GuestRef<uint32_t>(vector + i) = Load32(direction + i);
    // Make its length 1. A direction without a length becomes "forward", (1, 0, 0)
    Call(ctx, base, sub_820D93F8, vector, kForward);
    // The rotation that turns "forward" into it, then copy that to the node
    uint32_t result = Call(ctx, base, sub_820F82A8, rotation, kForward, vector);
    for (uint32_t i = 0; i < 16; i += 4)
        memory.Store32(out + i, Load32(rotation + i));
    return result == rotation ? out : result;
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
        Call(ctx, base, sub_820F95E0, ctx.r3.u32);
        // Decibels are 20 times the logarithm, so half as loud is about 6 lower
        decibels = Single(Single(ctx.f1.f64) * 20.0);
        // Keep it between silence (-64) and full (0)
        decibels = !(decibels > least) ? least : decibels < 0.0 ? decibels : 0.0;
    }
    return Call(ctx, base, sub_820F9790, objects::SingleBits(decibels));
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
    return Load8(Header(ctx, *root) + 2) >> 6 & 1u;
})

// Stores 20 bytes about an object in the list of every cluster (small area of the level) it is in.
//   In:  r3 {+0 the entries per cluster, +4 the entries per object, +8 each cluster's first entry}; r4 object; r5 the
//        object's first entry; r7 the 20 bytes
//   Out: r3 is what the original leaves there
// (name unconfirmed)
H3_REPLACE_STORES(820FC958, object_cluster_payload_set, {
    StoreOverlay memory(stores);
    uint32_t partition = ctx.r3.u32, object = ctx.r4.u32, payload = ctx.r7.u32, result = partition, steps = 0;
    // What the original leaves on the stack; the check compares that too
    PushFrame(memory, ctx, 28, 128);
    uint32_t clusters = Load32(partition + 4), members = Load32(partition);
    // Go through the clusters the object is in
    for (uint32_t reference = ctx.r5.u32, next; reference != kNone; reference = next)
    {
        uint32_t element = Load32(clusters + 68) + Load32(clusters + 36) * (reference & 0xFFFF), cluster = Load32(element + 4);
        next = Load32(element + 8);
        // The cluster's number is a 16-bit number with a sign, read as two bytes
        uint32_t place = uint32_t(int32_t(int8_t(uint8_t(cluster >> 8))) * 256) + (cluster & 0xFF);
        // Go through everything that is in this cluster, until our object
        for (uint32_t member = Load32(Load32(partition + 8) + place * 4); member != kNone;)
        {
            // A list this long must go around in a circle: let the original function handle it
            if (++steps > 0x4000)
                return std::nullopt;
            uint32_t entry = Load32(members + 68) + (member & 0xFFFF) * Load32(members + 36);
            // Here it is: write the 20 bytes into its entry
            if (Load32(entry + 4) == object)
            {
                for (uint32_t i = 0; i < 20; i += 4)
                    memory.Store32(entry + 12 + i, memory.Load32(payload + i));
                result = entry + 12;
                break;
            }
            member = Load32(entry + 8);
        }
        if (++steps > 0x4000)
            return std::nullopt;
    }
    return result;
})

// Tells whether an object is attached to another one, directly or through others.
//   In:  r3 the other; r4 the object
//   Out: r3 = 1 when it is (or when they are the same), else 0
// (name unconfirmed)
H3_REPLACE_INT(820FD350, object_hangs_on, {
    uint32_t other = ctx.r3.u32, object = ctx.r4.u32;
    for (uint32_t steps = 0; other != kNone && object != kNone; steps++)
    {
        // Found it
        if (object == other)
            return 1;
        // A chain this long must go around in a circle: let the original function handle it
        if (steps > 256)
            return std::nullopt;
        // Go on to what this one is attached to
        object = Load32(Data(ctx, object) + 16);
    }
    return 0;
})

// Tells whether more than a certain part of a memory pool is in use.
//   In:  r3 pool, or 0
//   Out: r3 = 1 or 0
// (name unconfirmed)
H3_REPLACE_STORES(821036D0, memory_pool_is_full, {
    ppc::FlushModeOff flushModeOff(ctx);
    uint32_t pool = ctx.r3.u32;
    if (pool == 0)
        return 0;
    // The original puts the count on the stack to turn it into a float; the check compares that
    stores.Store64(ctx.r1.u32 - 16, uint64_t(int64_t(int32_t(Load32(pool + 0x384D84) + Load32(pool + 0x384D80)))));
    return PoolIsFull(pool) ? 1u : 0u;
})

// Gives how much more memory textures may take: 16 MB, or nothing when their pool is full.
//   In:  nothing
//   Out: r3 = the number of bytes
// (name unconfirmed)
H3_REPLACE_INT(821045B0, texture_pool_extra_get, {
    ppc::FlushModeOff flushModeOff(ctx);
    // 0x01000000 is 16 MB
    uint32_t pool = Load32(0x82A430E0 + 0x3AB99C);
    return pool != 0 && PoolIsFull(pool) ? 0u : 0x01000000u;
})

// Gives a Havok body's property 0x2004 (see havok_body_get_object in cseries/hash_tables.cpp).
//   In:  r3 Havok body {+76 its properties, 16 bytes each, +80 how many}
//   Out: r3 = the value (its low 32 bits), or NONE
// (name unconfirmed)
H3_REPLACE_INT(82104E90, havok_body_get_property_2004, {
    uint32_t list = ctx.r3.u32;
    // Look for property 0x2004. Each one is 16 bytes: its number, then at +8 a 64-bit value
    for (int32_t i = 0; i < int32_t(Load32(list + 80)); i++)
        if (Load32(Load32(list + 76) + uint32_t(i) * 16) == 0x2004)
            return Load32(Load32(list + 76) + uint32_t(i) * 16 + 12);
    return kNone;
})

// Asks sub_822626A0 about two physics shapes, when at least one of them is of type 2.
//   In:  r4 and r5 the shapes {+24 type}
//   Out: r6 a byte with more about it; r3 = 1 when either order gives yes
// (name unconfirmed: that it is about touching is a guess)
H3_REPLACE_STORES(82105678, shapes_touch, {
    StoreOverlay memory(stores);
    uint32_t a = ctx.r4.u32, b = ctx.r5.u32, out = ctx.r6.u32;
    // What the original leaves on the stack; the check compares that too
    PushFrame(memory, ctx, 29, 112);
    // At least one of the two has to be of type 2
    if (Load8(a + 24) != 2 && Load8(b + 24) != 2)
        return 0;
    GuestFrame buffer(ctx, base, 16);
    h3::GuestRef<uint8_t>(buffer.Address(0)) = Load8(out);
    // Ask with the first one first, and if the answer is no, the other way round
    bool touch = (Call(ctx, base, sub_822626A0, a, b, buffer.Address(0)) & 0xFF) != 0
        || (Call(ctx, base, sub_822626A0, b, a, buffer.Address(0)) & 0xFF) != 0;
    memory.Store8(out, Load8(buffer.Address(0)));
    return touch ? 1 : 0;
})

// Finds the highest bit that is on in a set.
//   In:  r3 the set; r4 how many bits it has
//   Out: r3 = the bit's number, or NONE when all are off
// (name unconfirmed)
H3_REPLACE_INT(821099A8, bit_set_highest, {
    // How many words of 32 bits that is, rounded up
    int32_t words = (ctx.r4.s32 + 31) >> 5;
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
    int32_t words = (ctx.r4.s32 + 31) >> 5;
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
    uint32_t data = Data(ctx, *root), groups = objects::TlsSlot(ctx, 264);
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
    uint32_t heap = objects::TlsSlot(ctx, 8), last = Load32(heap + 56), first = Load32(heap + 48), size = Load32(heap + 40);
    // Nothing in it: all of it is free
    if (last == 0)
        return size;
    // A block starts with its size. From the start of the first to the end of the last is in use
    uint32_t block = heap + last;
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

// Gives the number at +2 of the impact array a record belongs to ("impact arrays").
//   In:  r3 record {+16 the array's handle}
//   Out: r3 = the number, or 0 without one
// (name unconfirmed)
H3_REPLACE_INT(821159A0, impact_array_state_get, {
    uint32_t sound = Load32(ctx.r3.u32 + 16);
    if (sound == kNone)
        return 0;
    return uint32_t(Short(Load32(objects::TlsSlot(ctx, 492) + 68) + (sound & 0xFFFF) * 136 + 2));
})

// Gives how far a player pulls the trigger they pull the most.
//   In:  r3 which player at this console
//   Out: f1 0 to 1
// (name unconfirmed)
H3_REPLACE_FLOAT(8211A288, user_trigger_get, {
    // Each player has 108 bytes of what they do with the controller, with the two triggers next to each other
    uint32_t input = objects::TlsSlot(ctx, 120) + ctx.r3.u32 * 108;
    return Real(input + 1028) > Real(input + 1032) ? objects::LoadFloat(input + 1028) : objects::LoadFloat(input + 1032);
})

// Gives the number at +1002 of a player's input.
//   In:  r3 which player at this console, or NONE
//   Out: r3 = the number, or NONE
// (name unconfirmed: "weapon" is a guess)
H3_REPLACE_INT(8211A2B8, user_input_weapon_get, {
    return ctx.r3.u32 == kNone ? kNone : uint32_t(Load16(objects::TlsSlot(ctx, 120) + ctx.r3.u32 * 108 + 1002));
})

// Gives the number at +2 of what an actor knows about its target.
//   In:  r3 the actor's data {+1196 the target}
//   Out: r3 = the number, or 0 without a target
// (name unconfirmed)
H3_REPLACE_INT(8211BB78, actor_target_memory_get, {
    // sub_820AFAF0 finds what the actor knows about it
    uint32_t target = Load32(ctx.r3.u32 + 1196), flags = target != kNone ? Call(ctx, base, sub_820AFAF0, target) : 0;
    return flags != 0 ? uint32_t(Load16(flags + 2)) : 0u;
})

// Tells whether an actor was at a firing point not long ago, so that it doesn't keep going back to the same one.
//   In:  r3 actor handle; r4 the point
//   Out: r3 = 1 when it is one of the last four
// (name unconfirmed)
H3_REPLACE_INT(8211D998, actor_recently_used_point, {
    // Actors are 2700 bytes each
    uint32_t actor = Load32(objects::TlsSlot(ctx, tls::kActors) + 68) + (ctx.r3.u32 & 0xFFFF) * 2700, point = ctx.r4.u32;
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
    uint32_t iterator = buffer.Address(0);
    h3::GuestRef<uint16_t>(iterator) = 0xFFFF;
    h3::GuestRef<uint16_t>(iterator + 2) = uint16_t(member);
    h3::GuestRef<uint16_t>(iterator + 4) = uint16_t(member);
    h3::GuestRef<uint32_t>(iterator + 8) = ctx.r5.u32;
    h3::GuestRef<uint32_t>(iterator + 12) = kNone;
    h3::GuestRef<uint32_t>(iterator + 20) = ctx.r3.u32;
    h3::GuestRef<uint16_t>(iterator + 24) = 0;
    // The first step gives the entry itself. Then go round until it comes again, and remember the last one before it
    Call(ctx, base, sub_8211F818, iterator);
    for (uint32_t steps = 0; Call(ctx, base, sub_8211F818, iterator) != 0 && Load16(iterator) != member; steps++)
    {
        // Too long a way round: let the original function handle it
        if (steps > 0x1000)
            return std::nullopt;
        before = Load16(iterator);
    }
    return before & 0xFFFF;
})
