// Functions that work something out and write it to where the caller wants it. They come from many places: rendering,
// texts, textures, vectors, sounds.
// H3Native/README.md explains how to read these functions; names are guesses.

#include "cseries/call_frame.h"
#include "cseries/data_array.h"
#include "cseries/ppc_float.h"
#include "cseries/store_overlay.h"
#include "game/game_state_layout.h"
#include "guest_call.h"
#include "objects/object_reads.h"
#include "replace.h"
#include "types/string_names.h"

#include <cmath>
#include <cstdint>
#include <cstring>
#include <optional>

namespace names = h3::native::names;  // the game's own names for parts, animations and values

PPC_EXTERN_FUNC(sub_82081358);  // sin
PPC_EXTERN_FUNC(sub_82081428);  // cos
PPC_EXTERN_FUNC(sub_82086FF0);  // format_get_element_sizes
PPC_EXTERN_FUNC(sub_8208AA70);
PPC_EXTERN_FUNC(sub_8209A080);  // object_get_origin
PPC_EXTERN_FUNC(sub_8209B308);  // vector3d_normalize
PPC_EXTERN_FUNC(sub_820A7970);  // iterator_next_skipping_flag_2: the next player of an iterator
PPC_EXTERN_FUNC(sub_820ADE58);  // matrix4x3_transform_point
PPC_EXTERN_FUNC(sub_820ADF48);  // object_get_aim_target_position
PPC_EXTERN_FUNC(sub_820BB2A8);  // vector3d_angle_between_any: angle between vectors
PPC_EXTERN_FUNC(sub_820C04A8);
PPC_EXTERN_FUNC(sub_820FCF30);  // object_markers_get: an object's markers by name
PPC_EXTERN_FUNC(sub_82153830);  // matrix4x3_from_current_view
PPC_EXTERN_FUNC(sub_82183848);
PPC_EXTERN_FUNC(sub_821AAF98);  // string_length_256: string length
PPC_EXTERN_FUNC(sub_82201440);  // player_get_team_screen
PPC_EXTERN_FUNC(sub_823513E8);
PPC_EXTERN_FUNC(sub_8258F570);  // wcschr: wide string: find a character

namespace
{
    namespace objects = h3::native::objects;
    namespace ppc = h3::native::cseries::ppc;
    namespace tls = h3::native::game::tls;
    using h3::native::Call;
    using h3::native::GuestFrame;
    using h3::native::cseries::PushFrame;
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

    constexpr uint32_t kZero = 0x8202251C;  // 0.0
    constexpr uint32_t kHalf = 0x82022DC0;  // 0.5
    constexpr uint32_t kCamera = 0x828C46DC;  // what is drawn now: the camera (+332 where, +344 forward, +356 up), and for whom

    uint64_t Bits(double value)
    {
        uint64_t bits;
        std::memcpy(&bits, &value, sizeof(bits));
        return bits;
    }

    void CopyVector(StoreOverlay& memory, uint32_t to, uint32_t from)
    {
        for (uint32_t i = 0; i < 12; i += 4)
            memory.Store32(to + i, memory.Load32(from + i));
    }
    // Copies a result from a GuestFrame buffer to where the caller wants it. It is read from the game's memory itself:
    // the overlay would answer with the registers that we have noted as saved at the same addresses
    void CopyOut(StoreOverlay& memory, uint32_t to, uint32_t buffer)
    {
        for (uint32_t i = 0; i < 12; i += 4)
            memory.Store32(to + i, objects::Load32(buffer + i));
    }
}

// Gives two numbers that the renderer keeps packed in one word: how much it can draw with.
//   In:  r3 device {+10920 the word}; r4 set to 0; r5 and r6 where to put the numbers
//   Out: r3 as it came
// (name unconfirmed)
H3_REPLACE_STORES(82192F30, packed_counts_get, {
    StoreOverlay memory(stores);
    uint32_t record = ctx.r3.u32;
    memory.Store32(ctx.r4.u32, 0);
    // >> moves the number down to bit 0, & 0x7F keeps 7 bits
    memory.Store32(ctx.r5.u32, memory.Load32(record + 10920) >> 12 & 0x7F);
    memory.Store32(ctx.r6.u32, memory.Load32(record + 10920) >> 4 & 0x7F);
    return record;
})

// Whether something that blinks can be seen now: in every other step of a clock.
//   In:  nothing
//   Out: r3 = 1 or 0
// (name unconfirmed)
H3_REPLACE_STORES(823A74A0, frame_flash_is_on, {
    StoreOverlay memory(stores);
    constexpr uint32_t kLast = 0x8319A484;  // what it was the last time
    uint32_t on = Load8(0x82809DF0);
    // The original leaves its registers on the stack; so do we
    PushFrame(memory, ctx, 31, 96);
    uint32_t value = Call(ctx, base, sub_8208AA70);
    if (Load32(kLast) != value)
        memory.Store32(kLast, value);
    // Odd steps are "on"
    return (value & 1) != 0 ? on : 0u;
})

// Reads a tag inside a text, such as <color>, up to the '>'.
//   In:  r3 parser {+8 kind}; r4 text (16 bits for each letter); r5, r6 and r8 where to put its length, its kind
//        and 1
//   Out: r3 = 1, or 0 when there is no '>'
// (name unconfirmed)
H3_REPLACE_STORES(82487450, markup_tag_parse, {
    StoreOverlay memory(stores);
    uint32_t parser = ctx.r3.u32, text = ctx.r4.u32, length = ctx.r5.u32, kind = ctx.r6.u32, found = ctx.r8.u32;
    // The original leaves its registers on the stack; so do we
    PushFrame(memory, ctx, 26, 144);
    // 62 is '>'
    uint32_t end = Call(ctx, base, sub_8258F570, text, 62u);
    if (end == 0)
        return 0;
    // >> 1 turns bytes into letters; + 1 for the '>' itself
    memory.Store32(length, uint32_t((int32_t(end - text) >> 1) + 1));
    memory.Store16(kind, memory.Load16(parser + 8));
    memory.Store32(found, 1);
    return 1;
})

// Copies a part of a text.
//   In:  r3 text; r4 from which letter; r5 how many; r6 where to put it (256 bytes)
//   Out: r3 = 1, or 0 when the part isn't inside the text
// (name unconfirmed)
H3_REPLACE_STORES(8208FD80, string_copy_part, {
    StoreOverlay memory(stores);
    uint32_t text = ctx.r3.u32, out = ctx.r6.u32;
    int32_t from = ctx.r4.s32, length = ctx.r5.s32;
    // The original leaves its registers on the stack; so do we
    PushFrame(memory, ctx, 27, 128);
    if (from < 0 || length <= 0 || from + length > int32_t(Call(ctx, base, sub_821AAF98, text)))
        return 0;
    uint32_t size = length + 1 <= 256 ? uint32_t(length + 1) : 256u;
    // After the end of the text only zeros
    bool ended = false;
    for (uint32_t i = 0; i < size; i++)
    {
        uint8_t letter = ended ? uint8_t(0) : memory.Load8(text + uint32_t(from) + i);
        ended = letter == 0;
        memory.Store8(out + i, letter);
    }
    memory.Store8(out + size - 1, 0);
    return 1;
})

// Looks up a compiled shader or texture in a cache.
//   In:  r3 and r4 what to look for; r5 which cache; r6 where to put it; r7 where to put what comes after it
//   Out: r3 = 1 when either was found, else 0
// (name unconfirmed)
H3_REPLACE_STORES(821837B0, texture_cache_find, {
    StoreOverlay memory(stores);
    uint32_t cache = 0x8288E370 + ctx.r5.u32 * 9220, texture = ctx.r6.u32, next = ctx.r7.u32;
    uint32_t first = ctx.r3.u32, second = ctx.r4.u32, which = ctx.r5.u32, result = 0;
    // The original leaves its registers on the stack; so do we
    PushFrame(memory, ctx, 28, 128);
    uint32_t index = Call(ctx, base, sub_82183848, cache, first, second, which);
    memory.Store32(texture, 0);
    memory.Store32(next, kNone);
    // Not in the cache
    if (index == kNone)
        return 0;
    uint32_t entry = cache + index * 32;
    // It is loaded
    if (Load8(entry + 5) != 0)
    {
        memory.Store32(texture, Load32(entry + 8));
        result = 1;
    }
    if (Load32(entry + 16) == kNone)
        return result;
    memory.Store32(next, Load32(entry + 16));
    return 1;
})

// Sets the fog in the shaders back to "none", if it isn't already.
//   In:  nothing
//   Out: r3 as it came
// (name unconfirmed)
H3_REPLACE_STORES(82180618, shader_constants_reset_fog, {
    StoreOverlay memory(stores);
    constexpr uint32_t kKind = 0x82745CB4;  // what was set last; -3 is "no fog"
    constexpr uint32_t kDirty = 0x8319AFD8;  // which bit says "changed", worked out the first time
    uint32_t device = Load32(0x828C4694);  // the graphics chip's data
    // -3 stands for "no fog" in the place that remembers what was set last
    if (device == 0 || Load32(kKind) == uint32_t(-3))
        return ctx.r3.u32;
    // Work out once which bit belongs to these constants
    if ((Load32(kDirty + 16) & 1) == 0)
    {
        memory.Store32(kDirty + 16, Load32(kDirty + 16) | 1);
        Store64(memory, kDirty, 32);
        memory.Store32(kDirty + 8, 0);
    }
    // The four numbers of the constant
    for (uint32_t i = 0; i < 12; i += 4)
        memory.Store32(device + 5664 + i, Load32(kZero));
    memory.Store32(kKind, uint32_t(-3));
    memory.Store32(device + 5676, Load32(0x82032938));  // -1.0
    // Turn on the bit that says "send this constant to the GPU again". It is a set of 64 bits, in two halves
    uint32_t word = device + memory.Load32(kDirty + 8) * 8;
    memory.Store32(word, memory.Load32(word) | memory.Load32(kDirty));
    memory.Store32(word + 4, memory.Load32(word + 4) | memory.Load32(kDirty + 4));
    return ctx.r3.u32;
})

// Turns a vector by a rotation. (A "quaternion" is a rotation in four numbers: x, y, z for the axis, w for how far)
//   In:  r3 rotation; r4 vector; r5 where to put the result
//   Out: r3 as it came
// (name unconfirmed)
H3_REPLACE_STORES(8219D018, quaternion_transform_vector, {
    ppc::FlushModeOff flushModeOff(ctx);
    StoreOverlay memory(stores);
    uint32_t q = ctx.r3.u32, v = ctx.r4.u32, out = ctx.r5.u32;
    // The original leaves a register on the stack
    Store64(memory, ctx.r1.u32 - 8, Bits(ctx.f31.f64));
    double qx = Real(q), qy = Real(q + 4), qz = Real(q + 8), qw = Real(q + 12), two = Real(0x820242D8);
    double vx = Real(v), vy = Real(v + 4), vz = Real(v + 8);
    // How much of the vector runs along the axis? That part stays as it is
    double dot = Single(vz * qz + Single(vx * qx + Single(vy * qy)));
    double keep = Single(Single(qw * qw) * two - Real(0x820221FC)), along = Single(dot * two), turn = Single(qw * two);
    // The cross product is at right angles to both: that is where the rest turns to
    double cx = Single(qy * vz - Single(vy * qz)), cy = Single(vx * qz - Single(qx * vz));
    double cz = Single(qx * vy - Single(vx * qy));
    // Put the three parts together
    memory.StoreFloat(out, float(Single(vx * keep + Single(cx * turn + Single(qx * along)))));
    memory.StoreFloat(out + 4, float(Single(cy * turn + Single(qy * along + Single(vy * keep)))));
    memory.StoreFloat(out + 8, float(Single(cz * turn + Single(qz * along + Single(vz * keep)))));
    return q;
})

// Begins the next step of a task that runs beside the game, unless it has to wait.
//   In:  r3 task {+12 its data}
//   Out: r3 = 1 (wait) or 2 (begun)
// (name unconfirmed)
H3_REPLACE_STORES(823E1B80, async_task_begin_step, {
    StoreOverlay memory(stores);
    uint32_t data = Load32(ctx.r3.u32 + 12);
    // The original leaves its registers on the stack; so do we
    PushFrame(memory, ctx, 32, 96);
    if (Load8(0x8295E608 + 270) != 0)
        return 1;
    uint32_t parent = Load32(data + 80);
    if ((Load32(parent + 20272) & 1) != 0 && Load32(parent + 20280) == 3)
        return 1;
    // Write down the request: step 4, nothing done so far
    memory.Store32(data + 104, 0);
    memory.Store8(data + 96, 1);
    memory.Store32(data + 100, 4);
    for (uint32_t i = 108; i < 124; i += 4)
        memory.Store32(data + i, 0);
    return 2;
})

// Gives where a unit's head is.
//   In:  r3 object; r4 where to put it
//   Out: r3 = 1
// (name unconfirmed)
H3_REPLACE_STORES(820BF368, unit_get_head_position, {
    StoreOverlay memory(stores);
    uint32_t object = ctx.r3.u32, out = ctx.r4.u32;
    // The original leaves its registers on the stack; so do we
    PushFrame(memory, ctx, 30, 224);
    GuestFrame buffer(ctx, base, 144);
    uint32_t marker = buffer.Address(0), point = buffer.Address(96);
    // Try one after the other: the marker "aim", two other places, and at last where the object
    // is
    if ((Call(ctx, base, sub_820FCF30, object, names::kAim, marker, 1u, 0u) & 0xFFFF) != 1)
        if ((Call(ctx, base, sub_820ADF48, object, point) & 0xFF) == 0
            && (Call(ctx, base, sub_820C04A8, object, 1u, point) & 0xFF) == 0)
            Call(ctx, base, sub_8209A080, object, point);
    CopyOut(memory, out, point);
    return 1;
})

// Makes a rectangle larger or smaller.
//   In:  r3 rectangle {top, left, bottom, right}, which is changed; r4 scale {x, y}
//   Out: r3 as it came
// (name unconfirmed)
H3_REPLACE_STORES(8218E800, rectangle2d_scale, {
    ppc::FlushModeOff flushModeOff(ctx);
    StoreOverlay memory(stores);
    uint32_t rectangle = ctx.r3.u32, scale = ctx.r4.u32, slot = ctx.r1.u32 - 8;
    double x = Real(scale), y = Real(scale + 4);
    int32_t values[4];
    // In this order, as the original does; it leaves each result on the stack. Offsets 2 and 6 are x
    for (uint32_t i : {2u, 6u, 0u, 4u})
    {
        int32_t value = objects::TruncateToInt32(Single(double(Short(rectangle + i)) * ((i & 2) != 0 ? x : y)));
        values[i / 2] = value;
        Store64(memory, slot, uint64_t(int64_t(value)));
        slot -= 8;
    }
    for (uint32_t i = 0; i < 4; i++)
        // All four are whole numbers of 16 bits; what is behind the point was cut off
        memory.Store16(rectangle + i * 2, uint16_t(values[i]));
    return rectangle;
})

// Sets the part of the screen that may be drawn to.
//   In:  r3 state {+104 four numbers}; r4 rectangle {top, left, bottom, right}, or 0 for the whole screen
//   Out: r3 as it came
// (name unconfirmed)
H3_REPLACE_STORES(821898A0, scissor_set_rectangle, {
    StoreOverlay memory(stores);
    uint32_t state = ctx.r3.u32, rectangle = ctx.r4.u32;
    if (rectangle == 0)
    {
        for (uint32_t i = 104; i < 120; i += 4)
            memory.Store32(state + i, 0);
        return state;
    }
    int32_t top = Short(rectangle), left = Short(rectangle + 2), bottom = Short(rectangle + 4), right = Short(rectangle + 6);
    // Inside out: leave the old one
    if (right < left || bottom < top)
        return state;
    uint32_t to = state + 104;
    for (int32_t value : {left, right, top, bottom})
    {
        memory.StoreFloat(to, float(value));
        to += 4;
    }
    // The original leaves this on the stack too
    Store64(memory, ctx.r1.u32 - 16, uint64_t(int64_t(bottom)));
    return state;
})

// Makes a list of all players on the same screen or team as another.
//   In:  r3 list {+268 how many, +272 the players, 8 bytes each}; r4 player
//   Out: r3 is what the last function left
// (name unconfirmed)
H3_REPLACE_STORES(82489200, player_list_build_same, {
    StoreOverlay memory(stores);
    uint32_t list = ctx.r3.u32 + 268, key = ctx.r4.u32, more = 0;
    // The original leaves its registers on the stack; so do we
    PushFrame(memory, ctx, 30, 144);
    uint32_t wanted = Call(ctx, base, sub_82201440, key), count = 0;
    GuestFrame buffer(ctx, base, 48);
    // Set up a cursor over all players on the stack
    uint32_t iterator = buffer.Address(16);
    h3::GuestRef<uint32_t>(iterator + 4) = objects::TlsSlot(ctx, 96);
    h3::GuestRef<uint32_t>(iterator + 8) = kNone;
    h3::GuestRef<uint32_t>(iterator + 12) = kNone;
    memory.Store32(list, 0);
    // Go over all players
    while (((more = Call(ctx, base, sub_820A7970, iterator)) & 0xFF) != 0)
    {
        uint32_t player = Load32(iterator + 8);
        // Only those that the caller asked for go into the list, each with a 2 after it
        if (Call(ctx, base, sub_82201440, player) != wanted)
            continue;
        memory.Store32(list + 4 + count * 8, player);
        memory.Store32(list + 8 + count * 8, 2);
        memory.Store32(list, ++count);
    }
    return more;
})

// Lets the volumes of the 54 kinds of sound (music, dialogue, weapons...) fade to where they should be.
//   In:  f1 seconds since the last time
//   Out: r3 = 54, or as it came
// (name unconfirmed)
H3_REPLACE_STORES(82139698, sound_class_gains_update, {
    ppc::FlushModeOff flushModeOff(ctx);
    StoreOverlay memory(stores);
    double seconds = ctx.f1.f64;
    // The original leaves its registers on the stack; so do we
    PushFrame(memory, ctx, 28, 144);
    Store64(memory, ctx.r1.u32 - 56, Bits(ctx.f30.f64));
    Store64(memory, ctx.r1.u32 - 48, Bits(ctx.f31.f64));
    if (!(seconds > Real(kZero)))
        return ctx.r3.u32;
    for (uint32_t i = 0; i < 54 * 68; i += 68)
        for (uint32_t gain = objects::TlsSlot(ctx, 552) + i, end = gain + 20; gain != end; gain += 4)
        {
            // How long until it should be there?
            double left = Real(gain + 40);
            if (left > seconds)
            {
                // Go that part of the way. That makes an even fade
                double part = Single(seconds / left), now = Real(gain + 20);
                memory.StoreFloat(gain + 40, float(Single(left - seconds)));
                memory.StoreFloat(gain + 20, float(Single(Single(Real(gain) - now) * part + now)));
            }
            else
            {
                // It is there
                memory.Store32(gain + 40, Load32(kZero));
                memory.Store32(gain + 20, Load32(gain));
            }
        }
    return 54;
})

// Has an actor raise its weapon, or lower it.
//   In:  r3 actor; r4 1 to raise it; r5 1 to do it even if it may not change now
//   Out: r3 as it came, or 1, or what the last function left
// (name unconfirmed)
H3_REPLACE_STORES(8254F7D0, actor_set_weapon_raised, {
    StoreOverlay memory(stores);
    uint32_t actor = ctx.r3.u32, raised = ctx.r4.u32 & 0xFF;
    bool atOnce = (ctx.r5.u32 & 0xFF) != 0;
    uint32_t data = Load32(objects::TlsSlot(ctx, tls::kActors) + 68) + (actor & 0xFFFF) * 2700;
    // The original leaves its registers on the stack; so do we
    PushFrame(memory, ctx, 30, 112);
    uint32_t unit = memory.Load32(data + 20), result = 1;
    // It is that way already, or can't change, or there is no body
    if (memory.Load8(data + 837) == raised || (!atOnce && memory.Load8(data + 834) != 0) || unit == kNone)
        return actor;
    if (raised != 0)
    {
        uint32_t unitData = Data(ctx, unit);
        // Which of the four weapons is in the hand? (They are at +608, which is 152 words.) Can it be raised?
        int32_t slot = Byte(unitData + 602);
        uint32_t weapon = slot != -1 ? Load32(unitData + uint32_t(slot + 152) * 4) : kNone;
        if (weapon != kNone)
            result = Call(ctx, base, sub_823513E8, weapon, unit);
    }
    if ((result & 0xFF) != 0)
        memory.Store8(data + 837, uint8_t(raised));
    return result;
})

// Copies what is known about the 16 players of a network game from the session to the table that the rest of the game reads.
//   In:  r3 session (312 bytes for each player)
//   Out: r3 as it came
// (name unconfirmed)
H3_REPLACE_STORES(823C2080, network_players_refresh, {
    StoreOverlay memory(stores);
    uint32_t state = ctx.r3.u32;
    for (uint32_t i = 0; i < 16; i++)
    {
        // The players of a network game, 36 bytes each from +192
        uint32_t entry = 0x82809E78 + 196 + i * 36, from = state + 4832 + i * 312;
        uint32_t flags = Load8(entry - 4);
        // Not in use
        if ((flags & 1) == 0)
            continue;
        memory.Store32(entry - 24, Load32(from - 40));
        // Flag 2: a player at this console. Here the second value is known better than in the session
        if ((flags & 2) == 0)
            memory.Store32(entry, Load32(from));
    }
    return state;
})

// Adds a small picture to a list to be drawn (a part of the crosshair, for example).
//   In:  r3 list {+84 how many, +88 four corners each}; r4 which part of the texture {left, right, top, bottom};
//        r5 where on the screen {the same}; f1 how much larger
//   Out: r3 as it came
// (name unconfirmed)
H3_REPLACE_STORES(8218B750, quad_list_add, {
    ppc::FlushModeOff flushModeOff(ctx);
    StoreOverlay memory(stores);
    uint32_t list = ctx.r3.u32, texture = ctx.r4.u32, bounds = ctx.r5.u32, count = Load32(list + 84);
    // The list is full
    if (int32_t(count) >= 96)
        return list;
    double scale = ctx.f1.f64, half = Real(kHalf), texel = Real(0x82000AD8);  // 0.001953125
    float position[2][2];
    float coordinate[2][2];
    for (uint32_t axis = 0; axis < 2; axis++)
    {
        // Make it larger from its middle, so that it stays in place
        double low = Real(bounds + axis * 8), extent = Single(Single(Real(bounds + axis * 8 + 4) - low) * half);
        double center = Single(low + extent), reach = Single(extent * scale);
        position[axis][0] = float(Single(center - reach));
        position[axis][1] = float(Single(center + reach));
        for (uint32_t side = 0; side < 2; side++)
            coordinate[axis][side] = float(Single(Real(texture + axis * 8 + side * 4) * texel));
    }
    memory.Store32(list + 84, count + 1);
    uint32_t vertex = list + 88 + count * 64;
    for (uint32_t i = 0; i < 4; i++, vertex += 16)
    {
        // The four corners go around: left top, right top, right bottom, left bottom
        uint32_t right = i == 1 || i == 2 ? 1 : 0, bottom = i >> 1;
        memory.StoreFloat(vertex, position[0][right]);
        memory.StoreFloat(vertex + 4, position[1][bottom]);
        memory.StoreFloat(vertex + 8, coordinate[0][right]);
        memory.StoreFloat(vertex + 12, coordinate[1][bottom]);
    }
    return list;
})

// Makes a flat shape larger or smaller.
//   In:  r3 corners (20 bytes each, x and y first); r4 how many; r5 scale {x, y}
//   Out: r3 as it came
// (name unconfirmed)
H3_REPLACE_STORES(82190190, vertices_scale, {
    // The original calculates with very small numbers as they are, instead of making them 0
    ppc::FlushModeOff flushModeOff(ctx);
    StoreOverlay memory(stores);
    // Each corner...
    for (int32_t i = 0; i < ctx.r4.s32; i++)
        for (uint32_t axis = 0; axis < 8; axis += 4)
        {
            // ...x times the first scale, and y times the second
            uint32_t value = ctx.r3.u32 + uint32_t(i) * 20 + axis;
            memory.StoreFloat(value, float(Single(Real(value) * Real(ctx.r5.u32 + axis))));
        }
    return ctx.r3.u32;
})

// Sorts a part of a list into two groups: first the entries with a flag, then the others. Each keeps its order.
//   In:  r3 list (16 bits each); r4 first; r5 end; r6 where to put the place at which the second group begins
//   Out: r3 as it came
// (name unconfirmed)
H3_REPLACE_STORES(82180018, draw_list_partition, {
    StoreOverlay memory(stores);
    uint32_t list = ctx.r3.u32, first = ctx.r4.u32 & 0xFFFF, end = ctx.r5.u32 & 0xFFFF, middle = ctx.r6.u32;
    // More than the original has room for: let it handle that
    if (end > first + 1024)
        return std::nullopt;
    // Both groups are gathered on the stack first
    uint32_t front = PushFrame(memory, ctx, 29, 4144) + 16, back = front + 2048, fronts = 0, backs = 0;
    for (uint32_t i = first; i < end; i++)
    {
        uint16_t entry = Load16(list + i * 2);
        if (Load8(0x82865340 + uint32_t(entry) * 164) != 0)
            memory.Store16(front + fronts++ * 2, entry);
        else
            memory.Store16(back + backs++ * 2, entry);
    }
    // Then copied back, one after the other
    for (uint32_t i = 0; i < fronts; i++)
        memory.Store16(list + (first + i) * 2, memory.Load16(front + i * 2));
    uint32_t start = (first + fronts) & 0xFFFF;
    memory.Store16(middle, uint16_t(start));
    for (uint32_t i = 0; i < backs; i++)
        memory.Store16(list + (start + i) * 2, memory.Load16(back + i * 2));
    return list;
})

// Works out how large a texture is in the Xbox 360's memory. The GPU wants sizes that are multiples of certain
// numbers.
//   In:  r3, r4 and r5 addresses of width, height and depth, which are rounded up; r6 bits per pixel; r7 format;
//        r8 kind (0 one line, 1 flat, 2 with depth); r9 1 when it is "tiled" (cut into squares)
//   Out: r3 = its size in bytes
// (name unconfirmed)
H3_REPLACE_STORES(82087708, texture_align_dimensions, {
    StoreOverlay memory(stores);
    uint32_t width = ctx.r3.u32, height = ctx.r4.u32, depth = ctx.r5.u32, bits = ctx.r6.u32, format = ctx.r7.u32;
    uint32_t dimension = ctx.r8.u32, tiled = ctx.r9.u32;
    // The original leaves its registers on the stack; so do we
    PushFrame(memory, ctx, 23, 176);
    GuestFrame buffer(ctx, base, 16);
    Call(ctx, base, sub_82086FF0, format, buffer.Address(4), buffer.Address(0));
    // Some formats store blocks of 4 x 4 pixels
    uint32_t blockWidth = Load32(buffer.Address(4)), blockHeight = Load32(buffer.Address(0)), across = 32;
    // A line that isn't tiled has to be at least 256 bytes long
    if (uint32_t bytes = blockWidth * blockHeight * bits >> 3; tiled == 0 && bytes != 0 && 256 / bytes >= 32)
        across = 256 / bytes;
    // Round up to a multiple. This works for powers of 2, such as 32: add 31, then drop the lower five bits
    auto align = [&](uint32_t address, uint32_t to) {
        uint32_t value = (memory.Load32(address) + to - 1) & ~(to - 1);
        memory.Store32(address, value);
        return value;
    };
    uint32_t w = align(width, blockWidth * across), h = align(height, blockHeight * (dimension != 0 ? 32 : 1));
    uint32_t d = align(depth, dimension == 2 ? 4 : 1), slice = (w * bits >> 3) * h;
    // Every slice begins at a multiple of 4096 bytes; one with depth only as a whole
    return dimension == 2 ? (slice * d + 4095) & ~4095u : ((slice + 4095) & ~4095u) * d;
})

// Gives where a particle or light is drawn: some are fixed to the camera or to the player's gun.
//   In:  r3 light {+20 its system, +132 where}; r4 where to put it; r5 definition {+8 flags}; r6 view {+24}
//   Out: r3 = the address of the position
// (name unconfirmed)
H3_REPLACE_STORES(82180D90, light_get_position, {
    ppc::FlushModeOff flushModeOff(ctx);
    StoreOverlay memory(stores);
    uint32_t light = ctx.r3.u32, out = ctx.r4.u32, definition = ctx.r5.u32, view = ctx.r6.u32, place = light + 132;
    // The original leaves its registers on the stack; so do we
    PushFrame(memory, ctx, 32, 144);
    uint32_t element = Load32(objects::TlsSlot(ctx, 396) + 68) + (Load32(light + 20) & 0xFFFF) * 96;
    // It belongs to the gun in first person: use the view's matrix
    if ((Load32(element + 4) & 1) != 0 && Load16(view + 24) != 0)
    {
        GuestFrame buffer(ctx, base, 80);
        uint32_t matrix = buffer.Address(0), point = buffer.Address(64);
        Call(ctx, base, sub_82153830, matrix);
        Call(ctx, base, sub_820ADE58, matrix, place, point);
        CopyOut(memory, out, point);
        return out;
    }
    // A normal one: it is where it is
    if ((Load16(definition + 8) & 0x80) == 0)
        return place;
    // Flag 0x80: it moves with the camera
    uint32_t camera = Load32(kCamera);
    for (uint32_t i = 0; i < 12; i += 4)
        memory.StoreFloat(out + i, float(Single(Real(place + i) + Real(camera + 4 + i))));
    return out;
})

// Turns a direction toward another one, by a part of the angle between them.
//   In:  r3 direction; r4 the other; r6 where to put the result; f1 the part, 0 to 1
//   Out: r3 = an address on the stack, which nobody uses
// (name unconfirmed)
H3_REPLACE_STORES(8218ECD8, vector3d_turn_part_toward, {
    ppc::FlushModeOff flushModeOff(ctx);
    StoreOverlay memory(stores);
    uint32_t from = ctx.r3.u32, to = ctx.r4.u32, out = ctx.r6.u32, frame = PushFrame(memory, ctx, 29, 144);
    double part = ctx.f1.f64;
    Store64(memory, ctx.r1.u32 - 40, Bits(ctx.f31.f64));
    // The angle between them
    Call(ctx, base, sub_820BB2A8, from, to);
    double angle = Single(ctx.f1.f64 * part);
    double x = Real(from), y = Real(from + 4), z = Real(from + 8), bx = Real(to), by = Real(to + 4), bz = Real(to + 8);
    GuestFrame buffer(ctx, base, 16);
    // The cross product is at right angles to both: turn around that
    uint32_t axis = buffer.Address(0);
    h3::GuestRef<float>(axis) = float(Single(bz * y - Single(by * z)));
    h3::GuestRef<float>(axis + 4) = float(Single(bx * z - Single(x * bz)));
    h3::GuestRef<float>(axis + 8) = float(Single(x * by - Single(bx * y)));
    Call(ctx, base, sub_8209B308, axis);
    ctx.f1.f64 = angle;
    Call(ctx, base, sub_82081428);
    // The cosine and sine of how far to turn
    double cosine = Single(ctx.f1.f64);
    ctx.f1.f64 = angle;
    Call(ctx, base, sub_82081358);
    double sine = Single(ctx.f1.f64), ax = Real(axis), ay = Real(axis + 4), az = Real(axis + 8);
    // Turn it (this is known as Rodrigues' formula)
    double cx = Single(y * az - Single(z * ay)), cy = Single(z * ax - Single(x * az)), cz = Single(x * ay - Single(y * ax));
    double along = Single(y * ay + Single(x * ax + Single(z * az)));
    along = Single(along * Single(Real(0x820221FC) - cosine));
    auto turned = [&](double value, double axisValue, double cross) {
        return float(Single(-(cross * sine - Single(value * cosine + Single(along * axisValue)))));
    };
    memory.StoreFloat(out, turned(x, ax, cx));
    memory.StoreFloat(out + 4, turned(y, ay, cy));
    memory.StoreFloat(out + 8, turned(z, az, cz));
    return frame + 80;
})
