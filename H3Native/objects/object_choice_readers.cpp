// Questions and choices from many places: fades, sets of bits, what actors know, caches, the physics, a little maths.
// Nothing in the game changes here.
// H3Native/README.md explains how to read these functions; names are guesses.

#include "cseries/ppc_float.h"
#include "game/game_state_layout.h"
#include "guest_call.h"
#include "objects/object_reads.h"
#include "replace.h"
#include "types/string_names.h"

#include <cmath>
#include <cstdint>
#include <cstdlib>
#include <cstring>
#include <optional>

namespace names = h3::native::names;  // the game's own names for parts, animations and values

PPC_EXTERN_FUNC(sub_82087C20);  // record_flags_predicate
PPC_EXTERN_FUNC(sub_8209F748);  // object_get_node_counts: an object's permutation list
PPC_EXTERN_FUNC(sub_820A0538);  // unit_state_animation_is
PPC_EXTERN_FUNC(sub_820AE678);  // vector2d_normalize
PPC_EXTERN_FUNC(sub_820DF848);  // animation_state_holds
PPC_EXTERN_FUNC(sub_820FE330);  // havok_body_get_object
PPC_EXTERN_FUNC(sub_82104E40);  // havok_body_get_index
PPC_EXTERN_FUNC(sub_82198EF8);
PPC_EXTERN_FUNC(sub_8221D5E0);  // any_element_in_bit_sets
PPC_EXTERN_FUNC(sub_82240B88);  // cinematic_object_find
PPC_EXTERN_FUNC(sub_822AD068);  // channel_is_playing_kind
PPC_EXTERN_FUNC(sub_82553738);  // object_get_actor

namespace
{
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
    // Reads an 8-bit number that can be below 0
    int32_t Byte(uint32_t address) { return int8_t(Load8(address)); }
    // An object's entry in the table of all objects: 16 bytes, with its type at +3 and the address of its data at +12
    uint32_t Header(const PPCContext& ctx, uint32_t object)
    {
        return Load32(objects::TlsSlot(ctx, tls::kObjects) + 68) + ((object << 4) & 0x000FFFF0);
    }
    // An object's data: where it is, how fast it moves, what it belongs to, and so on
    uint32_t Data(const PPCContext& ctx, uint32_t object) { return Load32(Header(ctx, object) + 12); }

    constexpr uint32_t kScenario = 0x827CFF08;  // the level's definition (the "scenario")

    double LoadDouble(uint32_t address)
    {
        uint64_t bits = uint64_t(Load32(address)) << 32 | Load32(address + 4);
        double value;
        std::memcpy(&value, &bits, sizeof(value));
        return value;
    }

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

    constexpr uint32_t kProps = 144;
    constexpr uint32_t kPropSize = 196;
    constexpr uint32_t kHierarchies = 0x828C425C;  // the physics bodies, 144 bytes each
}

// How strong a decal still is at its distance: it fades out far from the camera.
//   In:  r3 decal {+4 its definition, +64 where it is}
//   Out: f1 = 1 up to the near distance, 0 from the far one, and between them in between
// (name unconfirmed)
H3_REPLACE_FLOAT(82230060, distance_fade_get, {
    ppc::FlushModeOff flushModeOff(ctx);
    uint32_t record = ctx.r3.u32, camera = Load32(0x828C46DC), definition = objects::RawTagAddress(Load32(record + 4));
    // How far is it from the camera? By Pythagoras
    double x = Single(Real(camera + 4) - Real(record + 64)), y = Single(Real(camera + 8) - Real(record + 68));
    double z = Single(Real(camera + 12) - Real(record + 72));
    // Zoomed in, things count as nearer
    double distance = Single(std::sqrt(Single(y * y + Single(z * z + Single(x * x)))));
    distance = Single(distance * Real(0x82745CD8));
    double far = Real(definition + 16), near = Real(definition + 12);
    // A straight line from 0 (far) to 1 (near)
    double fade = Single(Single(far - distance) / Single(far - near));
    if (!(fade > 0.0))
        return 0.0f;
    return fade < 1.0 ? float(fade) : 1.0f;
})

// Whether an object is one of those that were placed in Forge, while Forge is played. Those aren't taken away as garbage.
//   In:  r3 object
//   Out: r3 = 1 or 0
// (name unconfirmed)
H3_REPLACE_INT(8226D710, object_is_placed_in_forge, {
    uint32_t session = objects::TlsSlot(ctx, 100), game = objects::TlsSlot(ctx, 128) + 16;
    int32_t state = int32_t(Load32(session + 81228));
    // Is there a multiplayer engine running?
    if (state < 1 || state > 10 || Load32(0x827C5F00 + uint32_t(state) * 4) == 0)
        return 0;
    // Multiplayer (2), and the kind of game is 5: Forge
    if (Load32(game) != 2 || int16_t(uint16_t(Load32(game + 552))) != 5)
        return 0;
    for (int32_t i = 0; i < int32_t(Load32(session + 59560)); i++)
        if (Load32(session + 58536 + uint32_t(i) * 4) == ctx.r3.u32)
            return 1;
    return 0;
})

// Gives what should be done with an effect next: 0 nothing, 1 wait, 2 go on or 3 start.
//   In:  r3 {+8 held back, +16 the effect's entry, with flags at +2}
//   Out: r3 = 0 to 3
// (name unconfirmed)
H3_REPLACE_INT(822AECB8, effect_get_next_step, {
    uint32_t pass = ctx.r3.u32, flags = Load8(Load32(pass + 16) + 2);
    // It isn't in use
    if ((flags & 0x20) == 0)
        return 0;
    if (Load8(pass + 8) == 0 && (flags & 2) == 0 && (flags & 8) != 0)
        return 2;
    if ((Call(ctx, base, sub_82087C20, pass) & 0xFF) != 0)
        return 1;
    return (flags & 6) != 0 ? 3u : 0u;
})

// Whether one of two memory pools still has a free piece larger than 8192 bytes.
//   In:  nothing
//   Out: r3 = 1 or 0
// (name unconfirmed)
H3_REPLACE_INT(821035F0, pools_have_large_block, {
    for (uint32_t global : {0x82DEEA84u, 0x82DEEA80u})
    {
        uint32_t pool = Load32(global);
        if (pool == 0)
            continue;
        // The free pieces are in a list at the pool's end, which grows downwards (8 bytes each)
        uint32_t entry = Load32(pool + 2612) + Load32(pool + 2608) - 4;
        for (int32_t i = 0; i < int32_t(Load32(pool + 2616)); i++)
            if (Load32(entry - uint32_t(i) * 8) > 8192)
                return 1;
    }
    return 0;
})

// Whether one of a list's things is in use anywhere. Each user has a set with one bit for every thing.
//   In:  r3 tables {+260 how many sets, +264 sets (32 bytes each), +288 things, +292 lists}; r4 which list
//   Out: r3 = 1 or 0
// (name unconfirmed)
H3_REPLACE_INT(8221D5E0, any_element_in_bit_sets, {
    uint32_t tables = ctx.r3.u32, list = Element(Load32(tables + 292), ctx.r4.u32, 8);
    for (uint32_t i = 0; i < Load16(list + 4); i++)
    {
        uint32_t element = Load32(Load32(tables + 288) + (Load16(list + 2) + i) * 4) & 0xFFFF;
        for (int32_t set = 0; set < int32_t(Load32(tables + 260)); set++)
        {
            uint32_t record = Load32(tables + 264) + uint32_t(set) * 32;
            // The set has to be in use. >> 5 picks the word (32 bits in each), & 31 the bit
            if (Load8(record + 28) != 0 && (Load32(Load32(record + 4) + (element >> 5) * 4) >> (element & 31) & 1) != 0)
                return 1;
        }
    }
    return 0;
})

// Whether a line on a flat picture touches the square of 1 x 1 around its middle.
//   In:  r3 and r4 the line's two ends {x, y}
//   Out: r3 = 1 or 0
// (name unconfirmed)
H3_REPLACE_INT(82230A88, segment_is_near_center, {
    ppc::FlushModeOff flushModeOff(ctx);
    constexpr uint32_t kCenter = 0x82022DC0;  // 0.5
    double center = Real(kCenter);
    // Count from the middle (0.5, 0.5)
    double ax = Single(Real(ctx.r3.u32) - center), ay = Single(Real(ctx.r3.u32 + 4) - center);
    double bx = Single(Real(ctx.r4.u32) - center), by = Single(Real(ctx.r4.u32 + 4) - center);
    double dx = Single(bx - ax), dy = Single(by - ay), t = 0.0;
    // Has the line any length?
    if (Single(dy * dy + Single(dx * dx)) > 0.0)
    {
        // Where does it cross the square's diagonal? Which of the two diagonals depends on how the line runs
        bool opposed = Single(dy * dx) < 0.0;
        t = opposed ? Single(Single(ay - ax) / Single(dy - dx)) : Single(Single(ay + ax) / Single(dy + dx));
        t = -t;
        // Only between its two ends (0 and 1)
        if (t > 0.0 && !(t < 1.0))
            t = 1.0;
        if (!(t > 0.0))
            t = 0.0;
    }
    // The point there; the larger of |x| and |y| says whether it is in the square
    double rest = Single(1.0 - t);
    double x = std::fabs(Single(rest * ax + Single(t * bx))), y = std::fabs(Single(rest * ay + Single(t * by)));
    return (x > y ? x : y) < center ? 1u : 0u;
})

// Whether an entry of a cache is still needed.
//   In:  r3 cache; r4 which entry (20 bytes each)
//   Out: r3 = 1 or 0
// (name unconfirmed)
H3_REPLACE_INT(822ACAB0, visibility_element_passes, {
    uint32_t state = ctx.r3.u32, index = ctx.r4.u32, tables = Load32(state + 52);
    uint32_t element = Element(Load32(state), index, 20);
    // Somebody uses it
    if (Short(element + 4) > 0 && (Call(ctx, base, sub_8221D5E0, Load32(tables), index) & 0xFF) != 0)
        return 1;
    GuestFrame buffer(ctx, base, 48);
    // It is being loaded. (The question is asked with a record on the stack)
    uint32_t query = buffer.Address(0);
    h3::GuestRef<uint32_t>(query) = index;
    h3::GuestRef<uint32_t>(query + 4) = element;
    h3::GuestRef<uint32_t>(query + 8) = Load32(state + 48);
    h3::GuestRef<uint32_t>(query + 12) = tables;
    if ((Call(ctx, base, sub_822AD068, query) & 0xFF) != 0)
        return 1;
    // Or it is in state 2
    return Load8(element + 3) == 2 ? 1u : 0u;
})

// Whether an AI character is jumping aside now: its body plays one of the four animations for evading (left, right, front, back).
//   In:  r3 actor
//   Out: r3 = 1 or 0
// (name unconfirmed)
H3_REPLACE_INT(8254F958, actor_is_evading, {
    uint32_t unit = Load32(TlsElement(ctx, tls::kActors, ctx.r3.u32, 2700) + 20);
    // It needs a body that is in mode 42
    if (unit == kNone || (Call(ctx, base, sub_820A0538, unit, 42u) & 0xFF) == 0)
        return 0;
    uint32_t data = Data(ctx, unit), state = data + uint32_t(Short(data + 336));
    uint32_t action = Load32(state + 144);
    return (Load16(state + 128) & 0x40) != 0 && action >= names::kEvadeLeft && action <= names::kEvadeBack ? 1u : 0u;
})

// The arc tangent: from the slope of a line to its angle. This is the C library's way to work it out.
//   In:  f1 the slope
//   Out: f1 = the angle in radians
// (name unconfirmed)
H3_REPLACE_STORES_DOUBLE(8211A510, atan_double, {
    constexpr uint32_t kTable = 0x82720998;
    // The constants are in the game's data
    auto constant = [](uint32_t offset) { return LoadDouble(kTable + offset); };
    double value = ctx.f1.f64, x = std::fabs(value), result;
    if (std::isnan(value))
        return std::nullopt;
    uint64_t bits;
    std::memcpy(&bits, &x, sizeof(bits));
    // The original leaves this on the stack too
    stores.Store64(ctx.r1.u32 - 16, bits);
    double one = Real(kTable + 176);
    // Very steep: the angle is a quarter turn
    if (x > one && x > constant(48))
        result = constant(8);
    else
    {
        uint32_t part = 0;
        // Above 1: work it out for 1 / x and take that away from a quarter turn later
        if (x > one)
        {
            part = 2;
            x = one / x;
        }
        // Still large: use a formula that makes it smaller, and add a fixed angle later
        if (x > constant(24))
        {
            part++;
            double root = constant(40);
            x = (root * x - one) / (root + x);
        }
        // For small numbers one polynomial divided by another is almost exactly right
        double square = x * x;
        double below = constant(112) + square, above = constant(80) * square + constant(72);
        below = below * square + constant(104);
        above = above * square + constant(64);
        below = below * square + constant(96);
        above = above * square + constant(56);
        below = below * square + constant(88);
        result = above * square * x / below + x;
        // Put the angle together again from its parts
        if (part > 1)
            result = -result;
        result = constant(128 + part * 8) + result;
    }
    if (bits == 0)
        return value;
    // The sign of the slope is the sign of the angle
    return value >= 0.0 ? result : -result;
})

// Whether a state allows one of two things, for a team.
//   In:  r3 state {+20 five teams (84 bytes each), +1056 mask}; r4 and r5 the things {+8 whether there is one, +12
//        its record}; r6 team, or NONE
//   Out: r3 = 1 or 0
// (name unconfirmed)
H3_REPLACE_INT(82135F00, team_allows_either, {
    uint32_t state = ctx.r3.u32, team = ctx.r6.u32;
    uint32_t first = Load32(ctx.r4.u32 + 8) != 0 ? Load32(ctx.r4.u32 + 12) : 0;
    uint32_t second = Load32(ctx.r5.u32 + 8) != 0 ? Load32(ctx.r5.u32 + 12) : 0;
    // There is neither
    if (first == 0 && second == 0)
        return 0;
    // Is it one of the five teams?
    if (team != kNone)
    {
        uint32_t i = 0;
        while (i < 5 && Load32(state + 20 + i * 84) != team)
            i++;
        if (i == 5)
            return 0;
    }
    // What is allowed: one bit for each kind
    uint32_t mask = (first != 0 ? Load16(first + 36) : 0u) | (second != 0 ? Load16(second + 36) : 0u);
    return (Load16(state + 1056) & mask) != 0 ? 1u : 0u;
})

// Whether two directions differ by less than some angle.
//   In:  r4 and r5 the directions; r6 1 to compare all of them, 0 to leave out how far up or down they point; f1 the
//        cosine of the angle
//   Out: r3 = 1 or 0
// (name unconfirmed)
H3_REPLACE_INT(82568568, directions_are_within, {
    ppc::FlushModeOff flushModeOff(ctx);
    uint32_t a = ctx.r4.u32, b = ctx.r5.u32;
    double cosine = ctx.f1.f64;
    // The dot product of two directions is the cosine of the angle between them. A smaller angle has a larger cosine
    if ((ctx.r6.u32 & 0xFF) != 0)
        return Single(Real(a) * Real(b) + Single(Real(a + 8) * Real(b + 8) + Single(Real(a + 4) * Real(b + 4)))) > cosine
            ? 1u : 0u;
    GuestFrame buffer(ctx, base, 32);
    // Without up and down: copy x and y, and make them one long
    uint32_t flatB = buffer.Address(0), flatA = buffer.Address(8);
    for (uint32_t i = 0; i < 8; i += 4)
    {
        h3::GuestRef<uint32_t>(flatB + i) = Load32(b + i);
        h3::GuestRef<uint32_t>(flatA + i) = Load32(a + i);
    }
    for (uint32_t flat : {flatB, flatA})
    {
        Call(ctx, base, sub_820AE678, flat);
        // It points straight up or down, so nothing is left
        if (!(ctx.f1.f64 > Real(kZero)))
            return 0;
    }
    return Single(Real(flatA) * Real(flatB) + Single(Real(flatB + 4) * Real(flatA + 4))) > cosine ? 1u : 0u;
})

// Whether an object still has enough of two of its parts for something. (Parts can be shot off.)
//   In:  r3 tables; r4 object; r6 group (68 bytes each); r7 entry in it (136 bytes each)
//   Out: r3 = 1 or 0
// (name unconfirmed)
H3_REPLACE_INT(8233A760, variant_allows_object, {
    uint32_t entry = Load32(Load32(ctx.r3.u32 + 200) + ctx.r6.u32 * 68 + 16) + ctx.r7.u32 * 136;
    GuestFrame buffer(ctx, base, 32);
    uint32_t list = buffer.Address(0), count = buffer.Address(4);
    Call(ctx, base, sub_8209F748, ctx.r4.u32, count, buffer.Address(12), buffer.Address(8), list);
    // A limit has a number and says which part it is about (8 bytes for each part)
    auto reached = [&](uint32_t limit) {
        int32_t index = Short(limit + 2);
        return index >= 0 && index < int32_t(Load32(count))
            && Byte(Load32(list) + uint32_t(index) * 8 + 1) >= Short(limit);
    };
    return reached(entry + 68) || reached(entry + 76) ? 0u : 1u;
})

// Finds what an actor knows of an object.
//   In:  r3 actor {+100 the first prop reference}; r4 object
//   Out: r3 = the prop reference, or NONE
// (name unconfirmed)
H3_REPLACE_INT(825537B8, actor_find_prop_of, {
    uint32_t actor = ctx.r3.u32, object = ctx.r4.u32;
    // For swarms: which actor does the object belong to?
    uint32_t target = Call(ctx, base, sub_82553738, object);
    uint32_t handle = Load32(TlsElement(ctx, tls::kActors, actor, 2700) + 100);
    for (uint32_t steps = 0; handle != kNone; steps++)
    {
        // Too long: the list must be going round in a circle. Let the original function handle it
        if (steps > 0x4000)
            return std::nullopt;
        uint32_t reference = TlsElement(ctx, 104, handle, 60);
        if (Byte(reference + 28) >= 1)
        {
            // It is about this object...
            if (Load32(reference + 16) == object)
                return handle;
            // ... or about the same actor's swarm
            uint32_t prop = TlsElement(ctx, kProps, Load32(reference + 12), kPropSize);
            if (Load8(prop + 42) != 0 && Load32(prop + 36) != kNone && Load32(prop + 36) == target)
                return handle;
        }
        handle = Load32(reference + 36);
    }
    return kNone;
})

// Finds what a clump (a group of actors near each other) knows of an object.
//   In:  r3 clump {+28 the first prop}; r4 object
//   Out: r3 = the prop, or NONE
// (name unconfirmed)
H3_REPLACE_INT(820FB958, clump_find_prop_of, {
    uint32_t object = ctx.r4.u32, header = Header(ctx, object), swarm = kNone;
    uint32_t handle = Load32(TlsElement(ctx, 160, ctx.r3.u32, 264) + 28);
    // Type 11 can belong to a swarm (many small creatures with one actor)
    bool swarming = (objects::ShiftBit(Load8(header + 3)) & 0x800) != 0;
    if (swarming)
    {
        uint32_t data = Load32(header + 12);
        if (Load32(data + 368) == 0)
            swarm = Load32(data + uint32_t(Short(data + 374)) + 4);
    }
    for (uint32_t steps = 0; handle != kNone; steps++)
    {
        // Too long: the list must be going round in a circle. Let the original function handle it
        if (steps > 0x4000)
            return std::nullopt;
        uint32_t prop = TlsElement(ctx, kProps, handle, kPropSize);
        if ((Load8(prop + 42) != 0 && swarming && Load32(prop + 36) == swarm) || Load32(prop + 8) == object)
            return handle;
        handle = Load32(prop + 28);
    }
    return kNone;
})

// Gives the object for one of the present cutscene's entries.
//   In:  r3 which entry
//   Out: r3 = the object, or NONE
// (name unconfirmed)
H3_REPLACE_INT(82240C08, cinematic_object_get, {
    uint32_t tag = Load32(objects::TlsSlot(ctx, 156) + 4);
    int32_t index = ctx.r3.s32;
    // No cutscene is playing
    if (tag == kNone)
        return kNone;
    uint32_t scene = objects::RawTagAddress(tag);
    if (index < 0 || index >= int32_t(Load32(scene + 60)))
        return kNone;
    uint32_t entry = Load32(scene + 64) + uint32_t(index) * 116;
    // Without flag 1 the cutscene has made the object itself
    if ((Load32(entry + 72) & 1) == 0)
        return Call(ctx, base, sub_82240B88, entry);
    // With it the object is one of the level's, found by its name
    int32_t name = int16_t(uint16_t(Call(ctx, base, sub_82198EF8, Load32(kScenario), entry)));
    return name >= 0 && name < 2048 ? Load32(objects::TlsSlot(ctx, 560) + uint32_t(name) * 4) : kNone;
})

// Whether a biped has just flinched with a part of its body, and that animation has come to its end. Then the one that always
// plays there ("constant_overlay") can begin again.
//   In:  r3 biped
//   Out: r3 = 1 or 0
// (name unconfirmed)
H3_REPLACE_INT(82361B98, biped_flinch_overlay_is_over, {
    uint32_t data = Data(ctx, ctx.r3.u32), state = data + uint32_t(Short(data + 336)), mode = Load32(state + 116);
    if (mode > 2)
        return std::nullopt;  // the original reads address 28 then
    // The place "overlay" (entry 2) of its mixing board
    uint32_t offset = Load32(0x8279D458 + mode * 300 + 28) + (Load32(0x8273DDF8) + 88) * 2;
    uint32_t channel = state + offset;
    // Nothing plays there
    if (Load8(channel + 17) == 0 || Load32(channel) == kNone || Load16(channel + 10) >= 0x8000)
        return 0;
    if ((Call(ctx, base, sub_820DF848, channel) & 0xFF) == 0)
        return 0;
    // Flag 0x200: what plays there is because of a hit (see unit_start_ping_animation)
    return Load16(data + uint32_t(Short(data + 1018))) >> 9 & 1;
})

// Whether a contact between two bodies has to be treated in a special way.
//   In:  r3 and r4 the shapes that touch
//   Out: r3 = 1 or 0
// (name unconfirmed)
H3_REPLACE_INT(82262790, contact_bodies_are_special, {
    // A shape of kind 1 belongs to a body, and says how far before it in memory that is
    auto body = [](uint32_t collidable) {
        return Load8(collidable + 24) == 1 ? collidable + uint32_t(Byte(collidable + 16)) : 0u;
    };
    uint32_t first = body(ctx.r3.u32), second = body(ctx.r4.u32);
    // The second one's kind of motion has to be 6 or 7 (moved by the game, not by the physics)
    if (first == 0 || second == 0 || (Load8(second + 168) != 7 && Load8(second + 168) != 6))
        return 0;
    // Every body knows its physics part by property 2001, and its number in it by property 2002
    uint32_t hierarchy = Call(ctx, base, sub_820FE330, first);
    if (hierarchy == kNone)
        return 0;
    uint32_t index = Call(ctx, base, sub_82104E40, first);
    uint32_t element = Element(Load32(kHierarchies), hierarchy, 144);
    return Load8(Load32(element + 32) + index * 72 + 68) >> 2 & 1;
})

// Whether one entry of a cache should be dropped before another. There are three ways to decide.
//   In:  r3 cache {+52 which way, +68 the time now}; r5 and r6 the entries {+4 last use, +12 size}
//   Out: r3 = 1 or 0
// (name unconfirmed)
H3_REPLACE_INT(82286888, cache_entry_is_before, {
    uint32_t cache = ctx.r3.u32, a = ctx.r5.u32, b = ctx.r6.u32, way = Load32(cache + 52);
    bool smaller = int32_t(Load32(a + 12)) < int32_t(Load32(b + 12));
    // Way 0: the older one; of the same age the smaller one
    if (way == 0)
    {
        uint32_t timeA = Load32(a + 4), timeB = Load32(b + 4);
        return timeA < timeB || (timeA == timeB && smaller) ? 1u : 0u;
    }
    uint32_t now = Load32(cache + 68), ageA = now - Load32(a + 4), ageB = now - Load32(b + 4);
    // Other ways: the one with more age for its size. (The two divisions are done as multiplications)
    if (way != 1)
        return int32_t(Load32(b + 12) * ageA) > int32_t(Load32(a + 12) * ageB) ? 1u : 0u;
    // Way 1: the older one if the difference is large, otherwise the smaller one
    ageA = ageA < 300 ? ageA : 300;
    ageB = ageB < 300 ? ageB : 300;
    if (ageA + 150 < ageB)
        return 0;
    return ageA > ageB + 150 || smaller ? 1u : 0u;
})

// Finds which of an object's four extra animations uses a certain channel.
//   In:  r3 object; r4 the channel's number
//   Out: r3 = the last one that does (28 bytes each), or 0
// (name unconfirmed)
H3_REPLACE_INT(823558D0, vehicle_find_engaged_slot, {
    uint32_t data = Data(ctx, ctx.r3.u32), slots = data + uint32_t(Short(data + 354)), result = 0;
    uint32_t bit = objects::ShiftBit(ctx.r4.u32);
    for (uint32_t i = 0; i < 4; i++)
    {
        uint32_t slot = slots + i * 28;
        // It doesn't use this channel
        if ((Load16(slot + 24) & bit) == 0)
            continue;
        // Does it really play something?
        uint32_t kind = Load32(slot);
        bool used = kind != kNone && Load32(slot + 8) != kNone && Load8(slot + 26) != 0;
        if (used && kind != 0)
            result = slot;
    }
    return result;
})

// Whether a machine of the level (a door or lift) has parts that the game moves.
//   In:  r3 object
//   Out: r3 = 1 or 0
// (name unconfirmed)
H3_REPLACE_INT(820DF6E0, device_has_moving_body, {
    uint32_t data = Data(ctx, ctx.r3.u32), hierarchy = Load32(data + 160);
    // Only for type 10 with physics
    if (Load32(data + 208) == kNone || hierarchy == kNone || Load8(data + 154) != 10)
        return 0;
    uint32_t element = Element(Load32(kHierarchies), hierarchy, 144);
    if ((Load32(element + 4) & 0x80) != 0)
        return 1;
    for (int32_t i = 0; i < int32_t(Load32(element + 36)); i++)
    {
        // Look at each body (72 bytes each): motion 6 and 7 are moved by the game
        uint32_t motion = Load8(Load32(Load32(element + 32) + uint32_t(i) * 72 + 64) + 168);
        if (motion == 6 || motion == 7)
            return 1;
    }
    return 0;
})

// Whether the measures of a letter in a font are all in the range that is allowed. If not, the file is broken.
//   In:  r3 the letter: six numbers, 16 bits each {how far to go on, how many bytes, width, height, where it begins: x, y}
//   Out: r3 = 1 or 0
// (name unconfirmed)
H3_REPLACE_INT(821F2C60, font_letter_is_valid, {
    uint32_t values = ctx.r3.u32, second = Load16(values + 2);
    int32_t first = Short(values), third = Short(values + 4), fourth = Short(values + 6);
    int32_t fifth = Short(values + 8), sixth = Short(values + 10);
    return std::abs(first) <= 256 && second >= 1 && second <= 8192 && third >= 1 && third <= 256 && fourth >= 1
            && fourth <= 64 && std::abs(fifth) < 256 && std::abs(sixth) < 64
        ? 1u : 0u;
})
