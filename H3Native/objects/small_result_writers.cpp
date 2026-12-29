// Functions that work something out and write it to where the caller wants it. They come from many places: rendering,
// texts, textures, vectors, sounds.
// H3Native/README.md explains how to read these functions; names are guesses.

#include "cseries/ppc_float.h"
#include "cseries/vectors.h"
#include "game/game_state_layout.h"
#include "objects/call_helpers.h"
#include "replace.h"
#include "types/string_names.h"
#include "types/variables_drawing.h"
#include "types/variables_levels.h"
#include "types/variables_network.h"

#include <cstdint>
#include <initializer_list>

namespace names = h3::native::names;  // the game's own names for parts, animations and values

H3_GAME_FUNCTION(82081358, math_sine);  // sin
H3_GAME_FUNCTION(82081428, math_cosine);  // cos
H3_GAME_FUNCTION(82082070, csstrncpy);
H3_GAME_FUNCTION(82086FF0, format_get_element_sizes);
H3_GAME_FUNCTION(8208AA70, network_get_cable_state);
H3_GAME_FUNCTION(8209A080, object_get_origin);
H3_GAME_FUNCTION(8209B308, vector3d_normalize);
H3_GAME_FUNCTION(820A7970, players_iterator_next_active);
H3_GAME_FUNCTION(820ADE58, matrix4x3_transform_point);
H3_GAME_FUNCTION(820ADF48, object_get_aim_target_position);
H3_GAME_FUNCTION(820BB2A8, vector3d_angle_between_any);
H3_GAME_FUNCTION(820C04A8, unit_get_muzzle);
H3_GAME_FUNCTION(820FCF30, object_markers_get);
H3_GAME_FUNCTION(82153830, matrix4x3_from_current_view);
H3_GAME_FUNCTION(82183848, three_number_table_find);
H3_GAME_FUNCTION(821AAF98, string_length_256);
H3_GAME_FUNCTION(821FB078, sound_class_scale_update);
H3_GAME_FUNCTION(82201440, player_get_team_screen);
H3_GAME_FUNCTION(823513E8, weapon_can_be_stowed);
H3_GAME_FUNCTION(8258F570, game_wcschr);  // wcschr

namespace
{
    using namespace h3::native;
    using namespace h3::native::objects::call_helpers;
    using objects::Load16;
    using objects::Load32;
    using objects::Load8;
    using objects::Single;
    using objects::TlsSlot;
    using objects::TruncateToInt32;
    namespace ppc = cseries::ppc;
    using namespace h3::native::cseries::vectors;
    using namespace h3::native::vars;
    namespace tls = h3::native::game::tls;

    constexpr uint32_t kRealTwo = 0x820242D8;  // 2.0
}

// Gives two numbers that the renderer keeps packed in one word: how much it can draw with.
//   In:  r3 device {+10920 the word}; r4 set to 0; r5 and r6 where to put the numbers
//   Out: r3 as it came
// (name unconfirmed)
H3_REPLACE_INT(82192F30, packed_counts_get, {
    const uint32_t record = ctx.r3.u32;
    Store32(ctx.r4.u32, 0);
    // >> moves the number down to bit 0, & 0x7F keeps 7 bits
    Store32(ctx.r5.u32, Load32(record + 10920) >> 12 & 0x7F);
    Store32(ctx.r6.u32, Load32(record + 10920) >> 4 & 0x7F);
    return record;
})

// Tells whether the network can be used now: it was started, and the cable is in.
//   In:  nothing
//   Out: r3 = 1 or 0
// (name unconfirmed)
H3_REPLACE_INT(823A74A0, network_cable_is_in, {
    constexpr uint32_t kLast = 0x8319A484, kIsConnected = 1;  // the state of the cable the last time
    GuestFrame frame(ctx, base, 16);
    const uint32_t canBeUsed = Load8(kNetworkCanBeUsed), cable = Call(ctx, base, network_get_cable_state);
    // Remember the state, for those who want to know whether it changes
    if (Load32(kLast) != cable)
        Store32(kLast, cable);
    return (cable & kIsConnected) != 0 ? canBeUsed : 0;
})

// Reads a tag inside a text, such as <color>, up to the '>'.
//   In:  r3 parser {+8 kind}; r4 text (16 bits for each letter); r5, r6 and r8 where to put its length, its kind and 1
//   Out: r3 = 1, or 0 when the '>' is missing
// (name unconfirmed)
H3_REPLACE_INT(82487450, markup_tag_parse, {
    const uint32_t parser = ctx.r3.u32, text = ctx.r4.u32, lengthAt = ctx.r5.u32, kindAt = ctx.r6.u32, foundAt = ctx.r8.u32;
    GuestFrame frame(ctx, base, 64);
    const uint32_t end = Call(ctx, base, game_wcschr, text, uint32_t('>'));
    if (end == 0)
        return 0;
    // Two bytes for each letter; + 1 for the '>' itself
    Store32(lengthAt, uint32_t(int32_t(end - text) >> 1) + 1);
    Store16(kindAt, Load16(parser + 8));
    Store32(foundAt, 1);
    return 1;
})

// Copies a part of a text.
//   In:  r3 text; r4 from which letter; r5 how many; r6 where to put it (256 bytes)
//   Out: r3 = 1, or 0 when the text has no such part
// (name unconfirmed)
H3_REPLACE_INT(8208FD80, string_copy_part, {
    const uint32_t text = ctx.r3.u32, from = ctx.r4.u32, howMany = ctx.r5.u32, out = ctx.r6.u32;
    constexpr uint32_t kRoom = 256;
    GuestFrame frame(ctx, base, 48);
    if (int32_t(from) < 0 || int32_t(howMany) <= 0 || int32_t(from + howMany) > int32_t(Call(ctx, base, string_length_256, text)))
        return 0;
    // One more for the 0 at the end
    const uint32_t bytes = int32_t(howMany + 1) <= int32_t(kRoom) ? howMany + 1 : kRoom;
    Call(ctx, base, csstrncpy, out, text + from, bytes);
    Store8(out + bytes - 1, 0);
    return 1;
})

// Looks up a compiled shader or texture in a cache.
//   In:  r3 and r4 what to look for; r5 which cache; r6 where to put it; r7 where to put what comes after it
//   Out: r3 = 1 when there is something in the cache, else 0
// (name unconfirmed)
H3_REPLACE_INT(821837B0, texture_cache_find, {
    const uint32_t first = ctx.r3.u32, second = ctx.r4.u32, which = ctx.r5.u32, foundAt = ctx.r6.u32, nextAt = ctx.r7.u32;
    constexpr uint32_t kCaches = 0x8288E370;
    GuestFrame frame(ctx, base, 48);
    const uint32_t cache = kCaches + which * 9220, number = Call(ctx, base, three_number_table_find, cache, first, second, which);
    Store32(foundAt, 0);
    Store32(nextAt, kNone);
    if (number == kNone)
        return 0;
    // Each entry has 32 bytes {+5 it is loaded, +8 what was looked for, +16 the next}
    const uint32_t entry = cache + number * 32, isLoaded = Load8(entry + 5);
    if (isLoaded != 0)
        Store32(foundAt, Load32(entry + 8));
    // Another one that is still to be loaded counts as well
    const uint32_t next = Load32(entry + 16);
    if (next == kNone)
        return isLoaded != 0 ? 1 : 0;
    Store32(nextAt, next);
    return 1;
})

// Sets the fog in the shaders back to "none", if it isn't already.
//   In:  nothing
//   Out: r3 as it came
// (name unconfirmed)
H3_REPLACE_INT(82180618, shader_constants_reset_fog, {
    constexpr uint32_t kDirty = 0x8319AFD8;  // which bit says "changed", worked out the first time
    const uint32_t device = Load32(kGraphicsDevice);  // the graphics chip's data
    // -3 stands for "no fog" in the place that remembers what was set last
    if (device == 0 || Load32(kAirNow) == uint32_t(-3))
        return ctx.r3.u32;
    // Work out once which bit belongs to these constants
    if ((Load32(kDirty + 16) & 1) == 0)
    {
        Store32(kDirty + 16, Load32(kDirty + 16) | 1);
        Store64(kDirty, 32);
        Store32(kDirty + 8, 0);
    }
    // The four numbers of the constant
    for (uint32_t i = 0; i < 12; i += 4)
        Store32(device + 5664 + i, Load32(kZero));
    Store32(kAirNow, uint32_t(-3));
    Store32(device + 5676, Load32(0x82032938));  // -1.0
    // Turn on the bit that says "send this constant to the GPU again". It is a set of 64 bits, in two halves
    const uint32_t word = device + Load32(kDirty + 8) * 8;
    Store32(word, Load32(word) | Load32(kDirty));
    Store32(word + 4, Load32(word + 4) | Load32(kDirty + 4));
    return ctx.r3.u32;
})

// Turns a vector by a rotation. (A "quaternion" is a rotation in four numbers: x, y, z for the axis, w for how far)
//   In:  r3 rotation; r4 vector; r5 where to put it
//   Out: r3 as it came
// (name unconfirmed)
H3_REPLACE_INT(8219D018, quaternion_transform_vector, {
    ppc::FlushModeOff flushModeOff(ctx);
    const uint32_t rotation = ctx.r3.u32, vectorAt = ctx.r4.u32, out = ctx.r5.u32;
    const Vector axis = ReadVector(rotation), from = ReadVector(vectorAt), cross = Cross(axis, from);
    const double w = Real(rotation + 12), two = Real(kRealTwo);
    // How much of the vector runs along the axis? That part stays as it is
    const double dot = Single(from.z * axis.z + Single(from.x * axis.x + Single(from.y * axis.y)));
    const double keep = Single(Single(w * w) * two - Real(kOne)), along = Single(dot * two), turn = Single(w * two);
    // The cross product is at right angles to both: that is where the rest turns to. Put the three parts together
    StoreFloat(out, Single(from.x * keep + Single(cross.x * turn + Single(axis.x * along))));
    StoreFloat(out + 4, Single(cross.y * turn + Single(axis.y * along + Single(from.y * keep))));
    StoreFloat(out + 8, Single(cross.z * turn + Single(axis.z * along + Single(from.z * keep))));
    return rotation;
})

// Begins the next step of a task that runs beside the game, unless it has to wait.
//   In:  r3 task {+12 its data: +80 to what it belongs, +96 to +123 what it has to do}
//   Out: r3 = 2 when it begins, 1 when it has to wait
// (name unconfirmed)
H3_REPLACE_INT(823E1B80, async_task_begin_step, {
    const uint32_t task = ctx.r3.u32;
    constexpr uint32_t kBegins = 2, kWaits = 1, kStep = 4;
    GuestFrame frame(ctx, base, 16);
    // Two reasons to wait: a flag of the level that is being loaded, or one of its owner's together with the owner's state 3
    const uint32_t data = Load32(task + 12);
    if (Load8(kLevelStage + 270) != 0)
        return kWaits;
    const uint32_t owner = Load32(data + 80);
    if ((Load32(owner + 20272) & 1) != 0 && Load32(owner + 20280) == 3)
        return kWaits;
    // Write down what it has to do: step 4, with no arguments (the original would copy them now, as many as +104 says)
    Store32(data + 104, 0);
    Store8(data + 96, 1);
    Store32(data + 100, kStep);
    FillWords(data + 108, 0, 4);
    return kBegins;
})

// Gives where a unit's head is.
//   In:  r3 object; r4 where to put it
//   Out: r3 = 1
// (name unconfirmed)
H3_REPLACE_INT(820BF368, unit_get_head_position, {
    const uint32_t object = ctx.r3.u32, out = ctx.r4.u32;
    GuestFrame frame(ctx, base, 144);
    const uint32_t marker = frame.Address(0);
    if (Signed16(Call(ctx, base, object_markers_get, object, names::kAim, marker, 1, 0)) == 1)
    {
        // Its model has a marker for this: the place is at the end of its matrix
        Copy(out, marker + 96, 12);
        return 1;
    }
    // Otherwise try two other places, and at last where the object is
    if (!True(Call(ctx, base, object_get_aim_target_position, object, out)) && !True(Call(ctx, base, unit_get_muzzle, object, 1, out)))
        Call(ctx, base, object_get_origin, object, out);
    return 1;
})

// Makes a rectangle larger or smaller.
//   In:  r3 rectangle {top, left, bottom, right}, which is changed; r4 scale {x, y}
//   Out: r3 as it came
// (name unconfirmed)
H3_REPLACE_INT(8218E800, rectangle2d_scale, {
    ppc::FlushModeOff flushModeOff(ctx);
    uint32_t rectangle = ctx.r3.u32, scale = ctx.r4.u32, slot = ctx.r1.u32 - 8;
    const double x = Real(scale), y = Real(scale + 4);
    int32_t values[4];
    // In this order, as the original does; it leaves each result on the stack. Offsets 2 and 6 are x
    for (uint32_t i : {2u, 6u, 0u, 4u})
    {
        const int32_t value = TruncateToInt32(Single(double(Short(rectangle + i)) * ((i & 2) != 0 ? x : y)));
        values[i / 2] = value;
        Store64(slot, uint64_t(int64_t(value)));
        slot -= 8;
    }
    for (uint32_t i = 0; i < 4; i++)
        // All four are whole numbers of 16 bits; what is behind the point was cut off
        Store16(rectangle + i * 2, uint16_t(values[i]));
    return rectangle;
})

// Sets the part of the screen that may be drawn to.
//   In:  r3 state {+104 four numbers}; r4 rectangle {top, left, bottom, right}, or 0 for the whole screen
//   Out: r3 as it came
// (name unconfirmed)
H3_REPLACE_INT(821898A0, scissor_set_rectangle, {
    ppc::FlushModeOff flushModeOff(ctx);
    const uint32_t state = ctx.r3.u32, rectangle = ctx.r4.u32;
    if (rectangle == 0)
    {
        for (uint32_t i = 104; i < 120; i += 4)
            Store32(state + i, 0);
        return state;
    }
    const int32_t top = Short(rectangle), left = Short(rectangle + 2), bottom = Short(rectangle + 4), right = Short(rectangle + 6);
    // Inside out: leave the old one
    if (right < left || bottom < top)
        return state;
    uint32_t to = state + 104;
    for (int32_t value : {left, right, top, bottom})
    {
        StoreFloat(to, float(value));
        to += 4;
    }
    // The original leaves this on the stack too
    Store64(ctx.r1.u32 - 16, uint64_t(int64_t(bottom)));
    return state;
})

// Makes a list of all players on the same screen or team as another.
//   In:  r3 list {+268 how many, +272 the players, 8 bytes each}; r4 player
//   Out: r3 is a leftover
// (name unconfirmed)
H3_REPLACE_INT(82489200, player_list_build_same, {
    const uint32_t record = ctx.r3.u32, playerId = ctx.r4.u32;
    constexpr uint32_t kKind = 2;
    GuestFrame frame(ctx, base, 64);
    const uint32_t list = record + 268, wanted = Call(ctx, base, player_get_team_screen, playerId);
    Store32(list, 0);
    // What is written into the list for each: the player, and a 2
    const uint32_t item = frame.Address(0), cursor = frame.Address(0) + 16;
    Store32(item, kNone);
    Store32(item + 4, kKind);
    // Go over all players in the game
    BeginTableSearch(cursor + 4, TlsSlot(ctx, tls::kPlayers));
    while (True(Call(ctx, base, players_iterator_next_active, cursor)))
    {
        const uint32_t player = Load32(cursor + 8);
        if (Call(ctx, base, player_get_team_screen, player) != wanted)
            continue;
        const uint32_t count = Load32(list);
        Store32(item, player);
        Store32(list, count + 1);
        Copy(list + 4 + count * 8, item, 8);
    }
    return ctx.r3.u32;
})

// Lets the volumes of the 54 kinds of sound (music, dialogue, weapons...) fade to where they should be.
//   In:  f1 seconds since the last time
//   Out: r3 is a leftover
// (name unconfirmed)
H3_REPLACE_INT(82139698, sound_class_gains_update, {
    ppc::FlushModeOff flushModeOff(ctx);
    constexpr uint32_t kKinds = 54;
    const double seconds = ctx.f1.f64, zero = Real(kZero);
    GuestFrame frame(ctx, base, 64);
    if (!(seconds > zero))
        return ctx.r3.u32;
    for (uint32_t kind = 0; kind < kKinds; kind++)
    {
        // While a video plays, most kinds have to be quieter, and silent when all sound is off: that changes where this one should be
        const uint32_t kindAt = TlsSlot(ctx, tls::kSoundClasses) + kind * 68;
        Call(ctx, base, sound_class_scale_update, kind);
        // Each has five volumes: +0 where they should be, +20 where they are, +40 how long until then
        for (uint32_t i = 0; i < 20; i += 4)
        {
            const uint32_t wantedAt = kindAt + i, nowAt = wantedAt + 20, leftAt = wantedAt + 40;
            const double left = Real(leftAt);
            if (left > seconds)
            {
                // Go that part of the way. That makes an even fade
                const double part = Single(seconds / left);
                StoreFloat(leftAt, Single(left - seconds));
                Store32(frame.Address(0), Load32(nowAt));
                Store32(frame.Address(4), Load32(wantedAt));
                const double now = Real(frame.Address(0));
                StoreFloat(nowAt, Single(Single(Real(frame.Address(4)) - now) * part + now));
            }
            else
            {
                // It is there
                StoreFloat(leftAt, zero);
                Store32(nowAt, Load32(wantedAt));
            }
        }
    }
    return kKinds;
})

// Has an actor raise its weapon, or lower it.
//   In:  r3 actor {+20 unit, +834 1 when it may not change now, +837 whether it is raised}; r4 1 to raise it; r5 1 to do it even if it may not
//          change now
//   Out: r3 is a leftover
// (name unconfirmed)
H3_REPLACE_INT(8254F7D0, actor_set_weapon_raised, {
    const uint32_t actorId = ctx.r3.u32, raises = ctx.r4.u32, atOnce = ctx.r5.u32;
    GuestFrame frame(ctx, base, 32);
    const uint32_t actor = Actor(ctx, actorId), unit = Load32(actor + 20);
    // It is that way already, or may not change, or there is no body
    if (Load8(actor + 837) == (raises & 0xFF) || !True(atOnce) && Load8(actor + 834) != 0 || unit == kNone)
        return ctx.r3.u32;
    uint32_t result = 1;
    if (True(raises))
    {
        // Which weapon is in its right hand, and can that be raised?
        const uint32_t data = Data(ctx, unit), slot = Signed8(Load8(data + 602)), weapon = slot != kNone ? Load32(data + 608 + slot * 4) : kNone;
        if (weapon != kNone)
            result = Call(ctx, base, weapon_can_be_stowed, weapon, unit);
    }
    if (True(result))
        Store8(actor + 837, raises);
    return result;
})

// Copies what is known about the 16 players of a network game from the session to the table that the rest of the game reads.
//   In:  r3 session (312 bytes for each player)
//   Out: r3 as it came
// (name unconfirmed)
H3_REPLACE_INT(823C2080, network_players_refresh, {
    const uint32_t state = ctx.r3.u32;
    for (uint32_t i = 0; i < 16; i++)
    {
        // The players of a network game, 36 bytes each from +192
        const uint32_t entry = kVoices + 196 + i * 36, from = state + 4832 + i * 312;
        const uint32_t flags = Load8(entry - 4);
        // Not in use
        if ((flags & 1) == 0)
            continue;
        Store32(entry - 24, Load32(from - 40));
        // Flag 2: a player at this console. Here the second value is known better than in the session
        if ((flags & 2) == 0)
            Store32(entry, Load32(from));
    }
    return state;
})

// Adds a small picture to a list to be drawn (a part of the crosshair, for example).
//   In:  r3 list {+84 how many, +88 four corners each}; r4 which part of the texture {left, right, top, bottom};
//        r5 where on the screen {the same}; f1 how much larger
//   Out: r3 as it came
// (name unconfirmed)
H3_REPLACE_INT(8218B750, quad_list_add, {
    ppc::FlushModeOff flushModeOff(ctx);
    const uint32_t list = ctx.r3.u32, texture = ctx.r4.u32, bounds = ctx.r5.u32, count = Load32(list + 84);
    // The list is full
    if (int32_t(count) >= 96)
        return list;
    const double scale = ctx.f1.f64, half = Real(kHalf), texel = Real(0x82000AD8);  // 0.001953125
    float position[2][2];
    float coordinate[2][2];
    for (uint32_t axis = 0; axis < 2; axis++)
    {
        // Make it larger from its middle, so that it stays in place
        const double low = Real(bounds + axis * 8), extent = Single(Single(Real(bounds + axis * 8 + 4) - low) * half);
        const double center = Single(low + extent), reach = Single(extent * scale);
        position[axis][0] = float(Single(center - reach));
        position[axis][1] = float(Single(center + reach));
        for (uint32_t side = 0; side < 2; side++)
            coordinate[axis][side] = float(Single(Real(texture + axis * 8 + side * 4) * texel));
    }
    Store32(list + 84, count + 1);
    uint32_t vertex = list + 88 + count * 64;
    for (uint32_t i = 0; i < 4; i++, vertex += 16)
    {
        // The four corners go around: left top, right top, right bottom, left bottom
        const uint32_t right = i == 1 || i == 2 ? 1 : 0, bottom = i >> 1;
        StoreFloat(vertex, position[0][right]);
        StoreFloat(vertex + 4, position[1][bottom]);
        StoreFloat(vertex + 8, coordinate[0][right]);
        StoreFloat(vertex + 12, coordinate[1][bottom]);
    }
    return list;
})

// Makes a flat shape larger or smaller.
//   In:  r3 corners (20 bytes each, x and y first); r4 how many; r5 scale {x, y}
//   Out: r3 as it came
// (name unconfirmed)
H3_REPLACE_INT(82190190, vertices_scale, {
    ppc::FlushModeOff flushModeOff(ctx);
    const uint32_t corners = ctx.r3.u32, count = ctx.r4.u32, scale = ctx.r5.u32;
    // Each corner, from the last to the first, as in the original
    for (uint32_t i = count; int32_t(i) > 0; i--)
    {
        const uint32_t corner = corners + (i - 1) * 20;
        StoreFloat(corner, Single(Real(corner) * Real(scale)));
        StoreFloat(corner + 4, Single(Real(corner + 4) * Real(scale + 4)));
    }
    return corners;
})

// Sorts a part of a list into two groups: first the entries with a flag, then the others. Each keeps its order.
//   In:  r3 list (16 bits each); r4 first; r5 end; r6 where to put the place where the second group begins
//   Out: r3 as it came
// (name unconfirmed)
H3_REPLACE_INT(82180018, draw_list_partition, {
    const uint32_t list = ctx.r3.u32, firstOf = ctx.r4.u32, endOf = ctx.r5.u32, middleAt = ctx.r6.u32;
    constexpr uint32_t kMost = 1024;  // so many have room in each group; the original doesn't check it either
    GuestFrame frame(ctx, base, 4064);
    const uint32_t first = firstOf & 0xFFFF, end = endOf & 0xFFFF;
    // Both groups are gathered on the stack first
    const uint32_t front = frame.Address(0) - 64, back = front + kMost * 2;
    uint32_t inFront = 0, inBack = 0;
    for (uint32_t i = first; i < end; i++)
    {
        const uint32_t entry = Load16(list + i * 2);
        if (Load8(kTransparentThings + entry * 164) != 0)
            Store16(front + inFront++ * 2, entry);
        else
            Store16(back + inBack++ * 2, entry);
    }
    // Then copied back, one after the other
    for (uint32_t i = 0; i < inFront; i++)
        Store16(list + (first + i) * 2, Load16(front + i * 2));
    const uint32_t middle = (first + inFront) & 0xFFFF;
    Store16(middleAt, middle);
    for (uint32_t i = 0; i < inBack; i++)
        Store16(list + (middle + i) * 2, Load16(back + i * 2));
    return list;
})

// Works out how large a texture is in the Xbox 360's memory. The GPU wants sizes that are multiples of certain numbers.
//   In:  r3, r4 and r5 addresses of width, height and depth, which are changed; r6 bits per pixel; r7 format; r8 kind: 0 a line, 1 flat, 2
//          with depth; r9 1 when it is tiled (the GPU's own order of pixels)
//   Out: r3 = its bytes
// (name unconfirmed)
H3_REPLACE_INT(82087708, texture_align_dimensions, {
    const uint32_t widthAt = ctx.r3.u32, heightAt = ctx.r4.u32, depthAt = ctx.r5.u32, bitsPerPixel = ctx.r6.u32, format = ctx.r7.u32,
                   kind = ctx.r8.u32, isTiled = ctx.r9.u32;
    constexpr uint32_t kLine = 0, kWithDepth = 2, kPage = 4096;
    GuestFrame frame(ctx, base, 96);
    // Some formats store blocks of 4 x 4 pixels
    const uint32_t blockWidthAt = frame.Address(4), blockHeightAt = frame.Address(0);
    Call(ctx, base, format_get_element_sizes, format, blockWidthAt, blockHeightAt);
    const uint32_t blockWidth = Load32(blockWidthAt), blockHeight = Load32(blockHeightAt), blockBytes = blockWidth * blockHeight * bitsPerPixel >> 3;
    // A line that isn't tiled has to be at least 256 bytes long
    const uint32_t blocksAcross = isTiled == 0 && blockBytes != 0 && 256 / blockBytes >= 32 ? 256 / blockBytes : 32;
    // Round up to a multiple. This works for powers of 2, such as 32: add 31, then drop the lower five bits
    const auto RoundUp = [](uint32_t at, uint32_t to) { Store32(at, (Load32(at) + to - 1) & ~(to - 1)); };
    RoundUp(widthAt, blockWidth * blocksAcross);
    RoundUp(heightAt, blockHeight * (kind != kLine ? 32 : 1));
    RoundUp(depthAt, kind == kWithDepth ? 4 : 1);
    const uint32_t depth = Load32(depthAt), slice = (Load32(widthAt) * bitsPerPixel >> 3) * Load32(heightAt);
    // Every slice begins at a multiple of 4096 bytes; one with depth only as a whole
    if (kind == kWithDepth)
        return (slice * depth + kPage - 1) & ~(kPage - 1);
    return ((slice + kPage - 1) & ~(kPage - 1)) * depth;
})

// Gives where a particle or light is drawn: some are fixed to the camera or to the player's gun.
//   In:  r3 light {+20 its system, +132 where}; r4 where to put it; r5 definition {+8 flags: 0x80 moves with the camera}; r6 view {+24 whether
//          it is in first person}
//   Out: r3 = where the place is: r4, or that in the light itself
// (name unconfirmed)
H3_REPLACE_INT(82180D90, light_get_position, {
    ppc::FlushModeOff flushModeOff(ctx);
    const uint32_t light = ctx.r3.u32, out = ctx.r4.u32, definition = ctx.r5.u32, view = ctx.r6.u32;
    constexpr uint32_t kBelongsToGun = 1, kMovesWithCamera = 0x80;
    GuestFrame frame(ctx, base, 64);
    const uint32_t place = light + 132, system = TlsElement(ctx, tls::kParticleLocations, Load32(light + 20), 96);
    if ((Load32(system + 4) & kBelongsToGun) != 0 && Load16(view + 24) != 0)
    {
        // It belongs to the gun in first person: use the view's matrix
        const uint32_t matrix = frame.Address(0);
        Copy(out, place, 12);
        Call(ctx, base, matrix4x3_from_current_view, matrix);
        Call(ctx, base, matrix4x3_transform_point, matrix, out, out);
        return out;
    }
    // A normal one: it is where it is
    if ((Load16(definition + 8) & kMovesWithCamera) == 0)
        return place;
    const uint32_t camera = Load32(kViewNow);
    Copy(out, place, 12);
    for (uint32_t i = 0; i < 12; i += 4)
        StoreFloat(out + i, Single(Real(out + i) + Real(camera + 4 + i)));
    return out;
})

// Turns a direction toward another one, by a part of the angle between them.
//   In:  r3 direction; r4 the other; r6 where to put the result; f1 the part, 0 to 1
//   Out: r3 is a leftover
// (name unconfirmed)
H3_REPLACE_INT(8218ECD8, vector3d_turn_part_toward, {
    ppc::FlushModeOff flushModeOff(ctx);
    const uint32_t direction = ctx.r3.u32, other = ctx.r4.u32, out = ctx.r6.u32;
    const double part = ctx.f1.f64;
    GuestFrame frame(ctx, base, 64);
    Call(ctx, base, vector3d_angle_between_any, direction, other);
    const double angle = Single(ctx.f1.f64 * part);
    // The cross product is at right angles to both: turn around that
    const uint32_t axisAt = frame.Address(0);
    const Vector around = Cross(ReadVector(direction), ReadVector(other));
    Copy(out, direction, 12);
    WriteVector(axisAt, around);
    Call(ctx, base, vector3d_normalize, axisAt);
    // The cosine and sine of how far to turn
    ctx.f1.f64 = angle;
    Call(ctx, base, math_cosine);
    const double cosine = Single(ctx.f1.f64);
    ctx.f1.f64 = angle;
    Call(ctx, base, math_sine);
    const double sine = Single(ctx.f1.f64);
    // Turn it (this is known as Rodrigues' formula): the part along the axis stays, the rest goes around it
    const Vector from = ReadVector(out), axis = ReadVector(axisAt), cross = Cross(from, axis);
    const double dot = Single(from.y * axis.y + Single(from.x * axis.x + Single(from.z * axis.z)));
    const double along = Single(dot * Single(Real(kOne) - cosine));
    const auto Turned = [&](double number, double axisNumber, double crossNumber) {
        return Single(ppc::Fnmsub(crossNumber, sine, Single(number * cosine + Single(along * axisNumber))));
    };
    WriteVector(out, {Turned(from.x, axis.x, cross.x), Turned(from.y, axis.y, cross.y), Turned(from.z, axis.z, cross.z)});
    return ctx.r3.u32;
})
