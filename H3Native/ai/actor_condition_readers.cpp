// Questions the AI asks about an actor, its target and its surroundings (docs/ROADMAP.md 6.3).
//
// Words used here:
//   actor           the mind of a character: what it knows, wants and does (2700 bytes, TLS 92)
//   unit            the body it controls (a kind of object)
//   prop            something actors can know about: a unit, a body, a sound (196 bytes, TLS 144)
//   prop reference  what one actor knows about one prop, for example its target (60 bytes, TLS 104)
//   behaviour       one thing an actor can be doing, such as fighting or taking cover; each has a number
//
// H3Native/README.md explains how to read these functions; names are guesses.

#include "cseries/ppc_float.h"
#include "game/game_state_layout.h"
#include "guest_call.h"
#include "objects/object_reads.h"
#include "replace.h"
#include "types/behavior_names.h"

#include <cmath>
#include <cstdint>
#include <optional>

PPC_EXTERN_FUNC(sub_8209B148);  // acos: arc cosine
PPC_EXTERN_FUNC(sub_8209C9F8);  // teams_are_enemies
PPC_EXTERN_FUNC(sub_820A1CB8);  // vehicle_passenger_iterator_new: a unit's riders: the iterator
PPC_EXTERN_FUNC(sub_820A1D78);  // object_passenger_iterator_next: and its next
PPC_EXTERN_FUNC(sub_820AE5E0);  // actor_find_behavior_depth: an actor's behavior level by type
PPC_EXTERN_FUNC(sub_820B38F0);  // object_get_attachment_pair: a unit's weapon definitions

namespace
{
    namespace behaviors = h3::native::behaviors;  // the numbers of what AI characters do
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
    constexpr uint32_t kUnitKinds = 4099;           // s8 +154: 0, 1, 12
    constexpr uint32_t kBehaviors = 0x8272D358;  // the table of the AI's behaviors, 12 bytes for each: +0 where its description is
    constexpr int32_t kBehaviorCount = 197;

    // Reads a float from the game's memory
    double Real(uint32_t address) { return double(objects::LoadFloat(address)); }
    // Reads a 16-bit number that can be below 0
    int32_t Short(uint32_t address) { return int16_t(Load16(address)); }
    // Reads an 8-bit number that can be below 0
    int32_t Byte(uint32_t address) { return int8_t(Load8(address)); }
    // An element of one of the game's tables: which slot has the table, which element, and how large each one is
    uint32_t Element(const PPCContext& ctx, uint32_t slot, uint32_t index, uint32_t bytes)
    {
        return Load32(objects::TlsSlot(ctx, slot) + 68) + (index & 0xFFFF) * bytes;
    }
    // The data of the actor that r3 names (2700 bytes each)
    uint32_t Actor(const PPCContext& ctx) { return Element(ctx, tls::kActors, ctx.r3.u32, 2700); }
    // An object's entry in the table of all objects: 16 bytes, with its type at +3 and the address of its data at +12
    uint32_t Header(const PPCContext& ctx, uint32_t object)
    {
        return Load32(objects::TlsSlot(ctx, tls::kObjects) + 68) + ((object << 4) & 0x000FFFF0);
    }
    // An object's data: where it is, how fast it moves, what it belongs to, and so on
    uint32_t Data(const PPCContext& ctx, uint32_t object) { return Load32(Header(ctx, object) + 12); }
    // What is known about where the enemy went (256 bytes), for something that an actor knows about; or 0
    uint32_t Perception(const PPCContext& ctx, uint32_t reference)
    {
        // +20 is the handle of what the actor itself remembers about it (256 bytes each)
        uint32_t known = Load32(reference + 20);
        return known == kNone ? 0 : Load32(objects::TlsSlot(ctx, 360) + 68) + ((known << 8) & 0x00FFFF00);
    }
    // The behavior type at a level (0 to 7) of an actor, -1 outside.
    int32_t BehaviorAt(uint32_t actor, int32_t level)
    {
        // The place where each level's behaviour is kept differs: a list from +628 (314 * 2) on says where
        return level >= 0 && level < 8 ? Short(actor + uint32_t(Short(actor + uint32_t(level + 314) * 2)) + 116) : -1;
    }
    // Whether the actor's target (+1196) is of kind 1.
    bool TargetIsKind1(const PPCContext& ctx)
    {
        // A target is a prop reference (60 bytes each); its kind is at +2
        uint32_t target = Load32(Actor(ctx) + 1196);
        return target != kNone && Load8(Element(ctx, tls::kPropReferences, target, 60) + 2) == 1;
    }
    // Held in [-1, 1] as the arc cosine's callers do it.
    double Cosine(double value) { return !(value > -1.0) ? -1.0 : value < 1.0 ? value : 1.0; }
}

// Tells whether the outermost object something is attached to is free of one special state.
//   In:  r3 object handle
//   Out: r3 = 0 for a character in state 1 (+1218) with flag 2 (+1216), and for a crate in state 1 (+442) with
//        flag 0x80 (+364); 1 for everything else
// (name unconfirmed: what the state is isn't known)
H3_REPLACE_INT(820B35E0, object_stands_still_allowed, {
    uint32_t object = ctx.r3.u32, data = 0;
    if (object == kNone)
        return std::nullopt;
    // Go to the outermost object: +16 is what each is attached to
    for (uint32_t steps = 0; object != kNone; object = Load32(data + 16))
    {
        // A chain this long must go around in a circle: let the original function handle it
        if (++steps > 256)
            return std::nullopt;
        data = Data(ctx, object);
    }
    // Its type: 0 is a character, 11 a crate
    int32_t kind = Byte(data + 154);
    if (kind == 0)
        return Load8(data + 1218) != 1 || (Load16(data + 1216) & 2) == 0 ? 1u : 0u;
    return kind != 11 || Load8(data + 442) != 1 || (Load16(data + 364) & 0x80) == 0 ? 1u : 0u;
})

// Whether an actor may go and search for an enemy it has lost.
//   In:  r3 actor
//   Out: r3 = 1 when it is awake, alert enough, didn't start more than 20 seconds ago, and isn't on its retreat
// (name unconfirmed)
H3_REPLACE_INT(820B3780, actor_can_search, {
    // +4 of the game time globals is how many ticks there are in a second
    uint32_t actor = Actor(ctx);
    if (Load8(actor + 9) == 0 || Short(actor + 1178) <= 3
        || Short(actor + 1064) > Short(objects::TlsSlot(ctx, tls::kGameTimeGlobals) + 4) * 20)
        return 0;
    // Is behaviour 82 anywhere in what it is doing? -1 means no
    return int16_t(uint16_t(Call(ctx, base, sub_820AE5E0, ctx.r3.u32, behaviors::kRetreat))) == -1 ? 1u : 0u;
})

// Gives the kind of weapon an actor's unit holds, as a place in a table of 60 names.
//   In:  r3 actor handle
//   Out: r3 = the place; 0 when it isn't in the table or there is no unit
// (name unconfirmed)
H3_REPLACE_INT(820B3838, actor_weapon_class_get, {
    constexpr uint32_t kClasses = 0x820239E0;  // a table with 20 bytes for each entry
    // Without a unit there is no weapon
    uint32_t unit = Load32(Actor(ctx) + 20), found = 0;
    if (unit == kNone)
        return 0;
    // Ask for the names of the weapon it holds; the answer goes to two places on the stack
    GuestFrame buffer(ctx, base, 16);
    if ((Call(ctx, base, sub_820B38F0, unit, buffer.Address(0), buffer.Address(4)) & 0xFF) == 0)
        return 0;
    uint32_t name = Load32(buffer.Address(0));
    // Look for the name. The original goes on to the end of the table, so the last match counts
    for (uint32_t i = 0; i < 60; i++)
        if (Load32(kClasses + i * 20 + 4) == name)
            found = i;
    return found;
})

// Tells how well a place protects from an enemy, from the direction to the cover and the direction to the enemy.
//   In:  r3 and r4 the two directions (length 1); f1 the distance
//   Out: r3 = 0 to 4; the more the directions agree, the higher
// (name unconfirmed: which direction is which isn't certain)
H3_REPLACE_INT(820B3B40, cover_quality_get, {
    // Do the maths as the game's normal code does: keep very small numbers instead of making them 0
    ppc::FlushModeOff flushModeOff(ctx);
    uint32_t a = ctx.r3.u32, b = ctx.r4.u32;
    // The dot product, turned around: 1 when the two are opposite, -1 when they are the same
    double behind = -Single(Real(a) * Real(b) + Single(Real(a + 8) * Real(b + 8) + Single(Real(a + 4) * Real(b + 4))));
    // A large number, for when they aren't opposite at all
    double side = Real(0x82021694);
    if (behind > 0.0)
        // The sine, from the cosine with Pythagoras; times the distance it is how far to the side that is
        side = !(behind < 1.0) ? 0.0 : Single(Single(std::sqrt(Single(-(behind * behind - 1.0)))) * ctx.f1.f64);
    // The limits from the game's data, from the worst to the best
    if (behind > Real(0x82000B7C) || side < 0.5)
        return 0;
    if (behind > Real(0x82000B6C) || side < Real(0x82026484))
        return 1;
    return behind > 0.5 ? 2u : behind > 0.0 ? 3u : 4u;
})

// Tells whether something an actor knows about has an object at +172 of what is remembered about it.
//   In:  r3 prop reference handle
//   Out: r3 = 1 or 0
// (name unconfirmed)
H3_REPLACE_INT(820B47C8, prop_is_attached, {
    // Find the prop reference (60 bytes each), then what the actor remembers about it
    uint32_t record = Perception(ctx, Element(ctx, tls::kPropReferences, ctx.r3.u32, 60));
    return record != 0 && Load32(record + 172) != kNone ? 1u : 0u;
})

// Tells whether an object is a giant (a Scarab, for example), or attached to one.
//   In:  r3 record {+20 the object}
//   Out: r3 = 1 or 0
// (name unconfirmed: object type 12 is "giant" in the unit types)
H3_REPLACE_INT(820B4838, record_object_is_creature, {
    uint32_t object = Load32(ctx.r3.u32 + 20), at = object;
    if (object == kNone)
        return 0;
    // The object itself is of type 12
    if (Load8(Header(ctx, object) + 3) == 12)
        return 1;
    // Go up while the object has the flag that says it is attached to something (+16)
    for (uint32_t steps = 0; (Load32(Data(ctx, at) + 4) & 0x04000000) != 0; steps++)
    {
        at = Load32(Data(ctx, at) + 16);
        if (at == kNone || steps > 256)
            // The original would look up an object that isn't there. Let it do that itself
            return std::nullopt;  // the original looks up the handle NONE
    }
    return at != object && Load8(Header(ctx, at) + 3) == 12 ? 1u : 0u;
})

// Tells whether a wish to look at something should replace what an actor is looking at now.
//   In:  r3 actor handle; r4 what to look at; f1 until when; r6 how important
//   Out: r3 = 1 when it is more important; when equally important, if it is something else and sooner over
// (name unconfirmed)
H3_REPLACE_INT(820B50A0, actor_look_request_wins, {
    uint32_t actor = Actor(ctx);
    // A different importance decides at once
    int32_t wanted = int16_t(uint16_t(ctx.r6.u32)), current = Short(actor + 1220);
    if (current != wanted)
        return current < wanted ? 1u : 0u;
    // Equally important, and it looks there already
    if (Load32(actor + 1228) == ctx.r4.u32)
        return 0;
    // Something else: only if that is over sooner, or if the present one may be replaced (+1227)
    return ctx.f1.f64 < Real(actor + 1280) || Load8(actor + 1227) != 0 ? 1u : 0u;
})

// Tells whether an enemy sits in a vehicle.
//   In:  r3 vehicle handle; r4 the team that asks
//   Out: r3 = 1 or 0; seats with flag 0x800 don't count
// (name unconfirmed)
H3_REPLACE_INT(820B56D0, unit_has_enemy_rider, {
    uint32_t unit = ctx.r3.u32, team = ctx.r4.u32;
    // The cursor over everyone in the vehicle is kept on the stack
    GuestFrame buffer(ctx, base, 80);
    uint32_t iterator = buffer.Address(0);
    Call(ctx, base, sub_820A1CB8, iterator, unit);
    for (uint32_t steps = 0; (Call(ctx, base, sub_820A1D78, iterator) & 0xFF) != 0; steps++)
    {
        // More riders than any vehicle has: let the original function handle it
        if (steps > 256)
            return std::nullopt;
        // Only units controlled by an actor or a player count
        uint32_t rider = Data(ctx, Load32(iterator + 16));
        if (Load32(rider + 364) == kNone && Load32(rider + 380) == kNone)
            continue;
        // And only when their team is an enemy
        if ((Call(ctx, base, sub_8209C9F8, Load32(rider + 376), team) & 0xFF) == 0)
            continue;
        // Look the seat up in the vehicle's tag (228 bytes each)
        uint32_t vehicle = objects::RawTagAddress(Load32(Data(ctx, Load32(iterator + 12))));
        int32_t seat = Short(rider + 582);
        if (seat < 0 || seat >= int32_t(Load32(vehicle + 672)))
            continue;
        // Flag 0x800 takes a seat out of this
        if ((Load32(Load32(vehicle + 676) + uint32_t(Short(iterator + 20) * 228)) & 0x800) == 0)
            return 1;
    }
    return 0;
})

// Finds who sits in a certain seat.
//   In:  r3 vehicle handle; r4 the seat
//   Out: r3 = the unit's handle, or NONE
// (name unconfirmed)
H3_REPLACE_INT(820B5D30, unit_rider_in_seat, {
    // +12 is the first object attached to the vehicle, and +8 of each the next one
    uint32_t rider = Load32(Data(ctx, ctx.r3.u32) + 12);
    int32_t seat = int16_t(uint16_t(ctx.r4.u32));
    for (uint32_t steps = 0; rider != kNone; steps++)
    {
        uint32_t data = Data(ctx, rider);
        // A list this long must go around in a circle: let the original function handle it
        if (steps > 0x1000)
            return std::nullopt;
        // A unit (4099 has the bits of all unit types), and in this seat
        if ((objects::ShiftBit(uint32_t(Byte(data + 154))) & kUnitKinds) != 0 && Short(data + 582) == seat)
            break;
        rider = Load32(data + 8);
    }
    return rider;
})

// Describes an actor as a set of bits, to compare with what a firing point (a place to fight from) asks for.
//   In:  r3 actor handle
//   Out: r3 = the bits: 0 to 9 its combat state, 10 to 19 its stance, 20 to 24 what it isn't, 25 to 29 what it is
// (name unconfirmed)
H3_REPLACE_INT(820B66F8, actor_firing_point_flags_get, {
    // Which of three stances it is in
    uint32_t actor = Actor(ctx), stance = Load8(actor + 900) != 0 ? 2 : Load8(actor + 899) != 0 ? 1 : 0, has = 0;
    // Five questions about the actor, one bit each
    has |= Load8(actor + 831) != 0 ? 1 : 0;
    has |= Load8(actor + 832) != 0 ? 2 : 0;
    has |= Load8(actor + 834) != 0 ? 4 : 0;
    has |= Load8(actor + 833) != 0 ? 8 : 0;
    has |= (Load8(actor + 835) & 1) != 0 ? 16 : 0;
    // The same five answers twice: below as they are not (~ turns every bit around), above as they are
    uint32_t both = (~has & ~0x3E0u) | ((has << 5) & 0x3E0);
    // Put the parts together: the stance and the combat state each become one single bit
    uint32_t upper = ((both << 10) & 0x000FFC00) | 1u << stance;
    return upper << 10 | objects::ShiftBit(uint32_t(Short(actor + 770)));
})

// Gives the definition of one of the behaviours an actor is in.
// An actor's behaviours are nested, up to 8 deep: "fight" may contain "take cover", which contains "go there".
//   In:  r3 the actor's data; r4 how deep (0 to 7)
//   Out: r3 = the definition's address, or 0
// (name unconfirmed)
H3_REPLACE_INT(820B6B68, actor_behavior_definition_at, {
    // Each behaviour has 12 bytes in the table, starting with its definition's address
    int32_t type = BehaviorAt(ctx.r3.u32, int16_t(uint16_t(ctx.r4.u32)));
    return type >= 0 && type < kBehaviorCount ? Load32(kBehaviors + uint32_t(type) * 12) : 0u;
})

// Finds at what depth a behaviour would start: just below the one it belongs under.
//   In:  r3 the actor's data; r4 the depth now; r5 the behaviour
//   Out: r3 = the depth, or -1 when that is too deep
// (name unconfirmed)
H3_REPLACE_INT(820B7250, actor_behavior_level_for, {
    uint32_t actor = ctx.r3.u32;
    // The definition says which behaviour it belongs under (+32), or -1 for any
    int32_t type = int16_t(uint16_t(ctx.r5.u32)), level = int16_t(uint16_t(ctx.r4.u32));
    int32_t parent = Short(Load32(kBehaviors + uint32_t(type * 12)) + 32);
    if (parent != -1)
    {
        // Go up until that one, or the outermost one (4), is found
        while (level >= 0 && BehaviorAt(actor, level) != parent && BehaviorAt(actor, level) != 4)
            level--;
        level = level < 0 ? 0 : level;
    }
    // One deeper than that, if there is room
    return level < 7 ? uint32_t(level + 1) : kNone;
})

// Finds which part of a flat, divided area a point is in. (BSP: binary space partitioning.)
// Each step asks on which side of a line the point is, and that decides which line to ask about next, until there
// is an area instead of a line.
//   In:  r3 the tree {+4 the lines}; r4 the point {x, y}; r5 the first line
//   Out: r3 = the area's number, or NONE for outside
// (name unconfirmed)
H3_REPLACE_INT(820BA938, bsp2d_find_leaf, {
    // Do the maths as the game's normal code does: keep very small numbers instead of making them 0
    ppc::FlushModeOff flushModeOff(ctx);
    uint32_t nodes = Load32(ctx.r3.u32 + 4), point = ctx.r4.u32, node = ctx.r5.u32;
    // Bit 15 marks an area; everything else is a line
    for (uint32_t steps = 0; (node & 0x8000) == 0; steps++)
    {
        // More steps than there can be lines: let the original function handle it
        if (steps > 0x10000)
            return std::nullopt;
        // Each line is 16 bytes: a, b and c, then what comes on either side
        uint32_t at = nodes + ((node << 4) & 0x0007FFF0);
        // a*x + b*y - c is negative on one side of the line and positive on the other
        double side = Single(Single(Real(at + 4) * Real(point + 4) + Single(Real(at) * Real(point))) - Real(at + 8));
        node = uint32_t(Short(at + (side < 0.0 ? 12 : 14)));
    }
    // Take the mark off again
    return node == kNone ? kNone : node & 0x7FFF;
})

// Gives the angle from one 2D direction to another.
//   In:  r3 from; r4 to (both length 1)
//   Out: f1 the angle in radians: positive to the left, negative to the right
// (name unconfirmed)
H3_REPLACE_FLOAT(820BB210, vector2d_angle_between, {
    // Do the maths as the game's normal code does: keep very small numbers instead of making them 0
    ppc::FlushModeOff flushModeOff(ctx);
    uint32_t from = ctx.r3.u32, to = ctx.r4.u32;
    // The dot product is the cosine of the angle. Rounding can push it past 1, so keep it within -1 to 1
    ctx.f1.f64 = Cosine(Single(Real(from) * Real(to) + Single(Real(to + 4) * Real(from + 4))));
    Call(ctx, base, sub_8209B148, from);
    double angle = Single(ctx.f1.f64);
    // The 2D cross product tells which way round it is
    double cross = Single(Real(to + 4) * Real(from) - Single(Real(to) * Real(from + 4)));
    return float(cross < 0.0 ? -angle : angle);
})

// Gives the angle between two vectors of any length.
//   In:  r3 and r4 the vectors
//   Out: f1 the angle in radians, 0 to pi; 0 when one has no length
// (name unconfirmed)
H3_REPLACE_FLOAT(820BB2A8, vector3d_angle_between_any, {
    // Do the maths as the game's normal code does: keep very small numbers instead of making them 0
    ppc::FlushModeOff flushModeOff(ctx);
    uint32_t a = ctx.r3.u32, b = ctx.r4.u32;
    // A vector's length, squared
    auto squared = [](uint32_t v) {
        return Single(Real(v + 8) * Real(v + 8) + Single(Real(v) * Real(v) + Single(Real(v + 4) * Real(v + 4))));
    };
    double lengths = Single(squared(a) * squared(b));
    if (lengths == 0.0)
        return 0.0f;
    // Making both length 1 would take two roots. Instead, 2 * cos^2 - 1 is the cosine of twice the angle, and cos^2
    // can be worked out without a root
    double dot = Single(Real(a + 4) * Real(b + 4) + Single(Real(a) * Real(b) + Single(Real(a + 8) * Real(b + 8))));
    ctx.f1.f64 = Cosine(Single(Single(Single(dot / lengths) * dot) * 2.0 - 1.0));
    Call(ctx, base, sub_8209B148, a);
    // So take half of it. An angle above a quarter turn (dot below 0) comes out as pi minus itself
    double angle = Single(Single(ctx.f1.f64) * 0.5);
    return float(dot < 0.0 ? Single(Real(0x8274B814) - angle) : angle);  // half a turn, pi
})

// Tells whether an actor is free to go somewhere else.
//   In:  r3 actor handle
//   Out: r3 = 1 when it was told to (+1560, or +1662), or when nothing holds it and it isn't in heavy combat
// (name unconfirmed)
H3_REPLACE_INT(820BF180, actor_may_leave_cover, {
    uint32_t actor = Actor(ctx);
    if (Load8(actor + 1560) != 0)
        return 1;
    // Three reasons to stay
    if (Load8(actor + 829) != 0 || Load8(actor + 1636) != 0 || Load8(actor + 1663) != 0)
        // Combat states go up with the danger; 6 and higher is heavy combat
        return 0;
    return Load8(actor + 1662) != 0 || Short(actor + 770) < 6 ? 1u : 0u;
})

// Gives what an actor knows about something: its own memory of it, or else the shared facts.
//   In:  r3 prop reference handle
//   Out: r3 = the address of the state
// (name unconfirmed)
H3_REPLACE_INT(820BF508, prop_reference_get_state, {
    // Its own memory when there is one, or else the state that all actors share (the "prop")
    uint32_t reference = Element(ctx, tls::kPropReferences, ctx.r3.u32, 60), record = Perception(ctx, reference);
    return record != 0 ? record + 4 : Element(ctx, 144, Load32(reference + 12), 196) + 84;
})

// Gives the name of the animation that plays on top of a unit's main one, such as a blow with its weapon ("melee"). By that the AI
// sees that somebody is about to strike.
//   In:  r3 unit
//   Out: r3 = the name (its number in the game's list of names), or NONE
// (name unconfirmed)
H3_REPLACE_INT(820BF570, unit_get_overlay_animation_name, {
    constexpr uint32_t kBoards = 0x8279D458;  // the three mixing boards, 300 bytes each; see types/mixing_boards.h
    // +336 says where in the object's data its animation state is, and +116 of that which of the three mixing boards it has
    uint32_t data = Data(ctx, ctx.r3.u32), state = data + uint32_t(Short(data + 336)), kind = Load32(state + 116);
    // Another kind would make the original read from address 0. Let it do that itself
    if (kind > 2)
        return std::nullopt;  // the original reads through null
    // Each kind keeps it somewhere else; a table says where
    uint32_t overlay = state + Load32(kBoards + kind * 300 + 28);
    return Load8(overlay + 193) != 0 && Load32(overlay + 176) != kNone && Load16(overlay + 186) < 0x8000 ? Load32(overlay + 180)
                                                                                                       : kNone;
})

// Whether an actor goes on with the fight: as long as its target is of kind 1. Otherwise it chooses something else.
//   In:  r3 actor
//   Out: r3 = -2 (go on) or -1 (over: another behavior is chosen)
// (name from the game's own list of behaviors: "combat")
H3_REPLACE_INT(820BF608, behavior_combat_check, { return TargetIsKind1(ctx) ? uint32_t(-2) : kNone; })

// The same as behavior_combat_check, used by another behaviour.
// (name from the game's own list of behaviors: "engage")
H3_REPLACE_INT(820BF770, behavior_engage_check, { return TargetIsKind1(ctx) ? uint32_t(-2) : kNone; })

// Tells whether an actor's command script (orders from the level's designers) is in a certain state.
//   In:  r3 actor handle; r5 address of the state wanted, or 0 for state 0
//   Out: r3 = 3 (a high wish for this behaviour), or 0
// (name from the game's own list of behaviors: "obey")
H3_REPLACE_INT(820BF678, behavior_obey_wants, {
    // +2692 is the actor's command script; NONE means it has none
    uint32_t script = Load32(Actor(ctx) + 2692);
    if (script == kNone)
        return 0;
    int32_t wanted = ctx.r5.u32 != 0 ? Short(ctx.r5.u32) : 0;
    return Short(Element(ctx, 148, script, 392) + 2) == wanted ? 3u : 0u;
})

// Whether an actor wants to get into the vehicle that it has chosen.
//   In:  r3 actor {+904 the vehicle it sits in, +1360 the one it wants, +1364 and +1374 the seat, +1376 how far it is with that,
//        +2054 how often it failed to get somewhere}
//   Out: r3 = 3 or 0
// (name from the game's own list of behaviors: "enter_vehicle")
H3_REPLACE_INT(820BF6F0, behavior_enter_vehicle_wants, {
    uint32_t actor = Actor(ctx);
    // Everything has to be right at once
    bool wants = Load16(actor + 1376) == 3 && Load32(actor + 2688) == kNone && Load32(actor + 1364) != kNone
        && Load32(actor + 1360) != kNone && Load16(actor + 1374) != 0xFFFF && Load32(actor + 904) == kNone
        && Load16(actor + 2054) == 0;
    return wants ? 3u : 0u;
})

// Whether an actor goes on standing guard. Not if it went to a place for that, and no way there was found.
//   In:  r3 actor; r4 the behavior's state {+38 it was sent to a place}
//   Out: r3 = -2 (go on) or -1 (over: another behavior is chosen)
// (name from the game's own list of behaviors: "guard")
H3_REPLACE_INT(820BF960, behavior_guard_check, {
    // State 2 of the way: it didn't work
    return Load8(ctx.r4.u32 + 38) != 0 && Load16(Actor(ctx) + 1828) == 2 ? kNone : uint32_t(-2);
})
