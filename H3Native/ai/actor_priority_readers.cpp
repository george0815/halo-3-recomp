// How much an actor wants to do something, and what it knows about its target (docs/ROADMAP.md 6.3).
//
// Many functions here belong to one behaviour each. The AI asks every behaviour how much it is wanted now (0 is not
// at all, 3 is a lot), and the one that wants it most wins. While a behaviour runs, its function answers each tick
// whether to go on (-1), to stop (-2), or which other behaviour to change to.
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

PPC_EXTERN_FUNC(sub_82098C90);  // pow
PPC_EXTERN_FUNC(sub_8209C9F8);  // teams_are_enemies: whether two teams are enemies
PPC_EXTERN_FUNC(sub_820AE5E0);  // actor_find_behavior_depth: an actor's behavior level by type
PPC_EXTERN_FUNC(sub_820C82C0);  // actor_slot_iterator_next
PPC_EXTERN_FUNC(sub_8221A048);  // game_difficulty_get_real_value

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
    // What is known about where the enemy went (256 bytes), for something that an actor knows about; or 0
    uint32_t Perception(const PPCContext& ctx, uint32_t reference)
    {
        // +20 is the handle of what the actor itself remembers about it (256 bytes each)
        uint32_t known = Load32(reference + 20);
        return known == kNone ? 0 : Load32(objects::TlsSlot(ctx, 360) + 68) + ((known << 8) & 0x00FFFF00);
    }
    // The actor's target (+1196), as its prop reference, 0 without one.
    uint32_t Target(const PPCContext& ctx, uint32_t actor)
    {
        uint32_t target = Load32(actor + 1196);
        return target == kNone ? 0 : Element(ctx, tls::kPropReferences, target, 60);
    }
    // Held in [0, 1] as the originals do it.
    double Part(double value) { return !(value > 0.0) ? 0.0 : value < 1.0 ? value : 1.0; }
    // The lowest bit of a byte from bit first on, up to bit 3, or NONE.
    uint32_t BitFrom(uint32_t bits, int32_t first)
    {
        // Try one bit after the other
        for (int32_t i = first; i < 4; i++)
            if ((objects::ShiftBit(uint32_t(i)) & bits) != 0)
                return uint32_t(i);
        return kNone;
    }
}

// Tells whether an actor is looking at its target.
//   In:  r3 actor handle
//   Out: r3 = 1 or 0
// (name unconfirmed)
H3_REPLACE_INT(820C1688, actor_attends_target, {
    // +1516 is what kind of thing it looks at: 2 is always right, for 1 it has to be its target
    uint32_t actor = Actor(ctx), kind = Load32(actor + 1516);
    if ((Load32(actor + 1720) & 0x800) == 0 || Short(actor + 1512) < 2)
        return 0;
    return kind == 2 || (kind == 1 && Load32(actor + 1520) == Load32(actor + 1196)) ? 1u : 0u;
})

// Tells whether something an actor knows about has an object at +176 of what is remembered: probably a vehicle.
//   In:  r3 prop reference handle
//   Out: r3 = 1 or 0
// (name unconfirmed)
H3_REPLACE_INT(820C3C40, prop_has_vehicle, {
    // Find the prop reference (60 bytes each), then what the actor remembers about it
    uint32_t record = Perception(ctx, Element(ctx, tls::kPropReferences, ctx.r3.u32, 60));
    return record != 0 && Load32(record + 176) != kNone ? 1u : 0u;
})

// Turns "this part per second" into "this part per tick", so that all ticks of a second together give the same.
//   In:  f1 the part per second, 0 to 1
//   Out: f1 the part per tick
// (name unconfirmed)
H3_REPLACE_FLOAT(820C4370, tick_part_of_second, {
    // Do the maths as the game's normal code does: keep very small numbers instead of making them 0
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame buffer(ctx, base, 16);  // the callee stores in its caller's frame
    // Think of what is left instead of what is taken: after a second, 1 - part is left
    ctx.f1.f64 = Single(1.0 - Part(ctx.f1.f64));
    // A tick leaves that to the power of its length in seconds. (The game's power function takes f1 and f2)
    ctx.f2.f64 = Real(objects::TlsSlot(ctx, tls::kGameTimeGlobals) + 8);
    Call(ctx, base, sub_82098C90, ctx.r3.u32);
    // Turn it back into what is taken
    return float(Single(1.0 - Single(ctx.f1.f64)));
})

// Tells whether something of a certain kind happened to an actor not long ago.
//   In:  r3 actor handle; r4 the kind
//   Out: r3 = 1 or 0
// (name unconfirmed)
H3_REPLACE_INT(820C4968, actor_stimulus_recent, {
    uint32_t actor = Actor(ctx);
    // There are four places, 16 bytes each: the kind, and the tick until which it counts
    for (uint32_t i = 0; i < 4; i++)
        if (Short(actor + i * 16 + 648) == int16_t(uint16_t(ctx.r4.u32))
            && int32_t(Load32(actor + i * 16 + 660)) > int32_t(Load32(objects::TlsSlot(ctx, tls::kGameTimeGlobals) + 12)))
            return 1;
    return 0;
})

// Whether an actor wants to walk in formation: it does if it has joined others who do that.
//   In:  r3 actor
//   Out: r3 = 3 when it has, else 0
// (name from the game's own list of behaviors: "formation")
H3_REPLACE_INT(820C8248, behavior_formation_wants, {
    // Go through the orders that it shares with others: the actor, from the start (-1), and the behavior
    GuestFrame buffer(ctx, base, 32);
    h3::GuestRef<uint32_t>(buffer.Address(0)) = ctx.r3.u32;
    h3::GuestRef<uint16_t>(buffer.Address(4)) = 0xFFFF;
    h3::GuestRef<uint16_t>(buffer.Address(6)) = behaviors::kFormation;
    h3::GuestRef<uint8_t>(buffer.Address(8)) = 0;
    return Call(ctx, base, sub_820C82C0, buffer.Address(0)) != 0 ? 3u : 0u;
})

// Whether an actor is stunned, and can't do anything else.
//   In:  r3 actor {+1316 it is stunned}
//   Out: r3 = 3 or 0
// (name from the game's own list of behaviors: "stunned")
H3_REPLACE_INT(820C84A0, behavior_stunned_wants, { return Load8(Actor(ctx) + 1316) != 0 ? 3u : 0u; })

// Whether an actor runs away because its weapon is too hot to shoot.
//   In:  r3 actor {+2312 flags, 1 = overheated}
//   Out: r3 = 82 (retreat), or NONE
// (name from the game's own list of behaviors: "overheated_weapon_retreat")
H3_REPLACE_INT(820CA598, impulse_overheated_weapon_retreat, { return (Load16(Actor(ctx) + 2312) & 1) != 0 ? behaviors::kRetreat : kNone; })

// Whether an actor wants to put up a turret that it carries: it needs one (+826) and a target, and may (+832).
//   In:  r3 actor
//   Out: r3 = 3 or 0
// (name from the game's own list of behaviors: "deploy_turret")
H3_REPLACE_INT(820CA768, behavior_deploy_turret_wants, {
    uint32_t actor = Actor(ctx);
    return Load8(actor + 826) != 0 && Load8(actor + 832) == 0 && Load32(actor + 1196) != kNone ? 3u : 0u;
})

// Tells whether an actor's target is of kind 1.
//   In:  r3 actor handle
//   Out: r3 = 3 (a high wish for this behaviour), or 0
// (name unconfirmed: what kind 1 is isn't known)
H3_REPLACE_INT(820D14B0, actor_kind_1_target_priority_get, {
    uint32_t target = Target(ctx, Actor(ctx));
    return target != 0 && Load8(target + 2) == 1 ? 3u : 0u;
})

// Gives a number that depends on the difficulty (easy to legendary), such as how much health enemies have.
// The players' allies don't get the enemies' number: they have one of their own, or that of normal difficulty.
//   In:  r3 which number; r4 the team it is for
//   Out: f1 the number
// (name unconfirmed)
H3_REPLACE_FLOAT(820CA4E0, team_difficulty_value_get, {
    constexpr uint32_t kAllyKinds = 0x820359C0;  // which number allies use instead of this one; 0xFFFF for none
    // Only the campaign (1) has a difficulty; everything else counts as normal (1)
    uint32_t globals = objects::TlsSlot(ctx, 128), kind = ctx.r3.u32, mode = Load32(globals + 16);
    uint32_t difficulty = mode == 1 ? uint32_t(Short(globals + 332)) : 1;
    // Not an enemy of the players (team 1)
    if (mode == 1 && (Call(ctx, base, sub_8209C9F8, 1u, ctx.r4.u32) & 0xFF) == 0)
    {
        // A table says which number allies use instead of this one; 0xFFFF means there is none
        uint32_t other = Load16(kAllyKinds + uint32_t(int32_t(int16_t(uint16_t(kind))) * 2));
        if (other == 0xFFFF)
            difficulty = 1;
        else
            kind = other;
    }
    Call(ctx, base, sub_8221A048, kind, difficulty);
    return float(ctx.f1.f64);
})

// Whether an actor goes on with saving itself, or comes out of cover together with the others.
//   In:  r3 actor; r4 the behavior's state {+37 the order to come out was given}
//   Out: r3 = 79 (group_emerge), -2 (go on) or -1 (over)
// (name from the game's own list of behaviors: "self_preservation")
H3_REPLACE_INT(820CABB8, behavior_self_preservation_check, {
    // Nobody to be afraid of, or it has gone berserk (+834): it is over
    uint32_t actor = Actor(ctx), target = Target(ctx, actor);
    if (target == 0 || Load8(actor + 834) != 0)
        return kNone;
    // No such order: go on as long as the target is of kind 1
    if (Load8(ctx.r4.u32 + 37) == 0)
        return Load8(target + 2) == 1 ? uint32_t(-2) : kNone;
    // Is group_emerge, behavior 79, allowed? It needs a real definition with the flags wanted now, and its bit in the set of
    // behaviours that are switched on
    uint32_t definition = Load32(0x8272D70C), wanted = Load32(0x82897E68);  // entry 79
    bool allowed = Load32(definition + 8) != Load32(0x8272DFB4) && (Load32(definition + 4) & wanted) == wanted
        && (Load32(0x8315FBB4 + 8) & 0x8000) != 0;  // which behaviors are switched on: 64 to 95
    return allowed ? uint32_t(behaviors::kGroupEmerge) : kNone;
})

// Whether an actor wants to search for an enemy that it has lost. The enemy mustn't have flag 0x10.
//   In:  r3 actor {+822 it may act freely, +1196 target}
//   Out: r3 = 3 or 0
// (name from the game's own list of behaviors: "search")
H3_REPLACE_INT(820CB4A8, behavior_search_wants, {
    // +822 has to be set for any of this
    uint32_t actor = Actor(ctx), target = Load8(actor + 822) != 0 ? Target(ctx, actor) : 0;
    // How it knows the target (+28): 1 and 2 are that it sees it, 3 and higher that it doesn't any more
    uint32_t record = target != 0 ? Perception(ctx, target) : 0;
    return record != 0 && Byte(target + 28) >= 3 && (Load16(record + 116) & 0x10) == 0 ? 3u : 0u;
})

// Gives flag 0x40 of something an actor sees.
//   In:  r3 the prop reference's data
//   Out: r3 = 1 or 0; 0 when the actor doesn't see it
// (name unconfirmed)
H3_REPLACE_INT(820D2F90, prop_reference_seen_flag_40, {
    // How well it is known (+28): 3 and higher means the actor sees it. 0x40 is bit 6
    uint32_t record = Byte(ctx.r3.u32 + 28) >= 3 ? Perception(ctx, ctx.r3.u32) : 0;
    return record != 0 ? Load16(record + 116) >> 6 & 1u : 0u;
})

// Tells how an actor can move and fight.
//   In:  r3 actor
//   Out: r3 = 1 in a vehicle, 2 armed and with a turret that it puts up, else 0
// (name unconfirmed)
H3_REPLACE_INT(820CB988, actor_mobility_get, {
    uint32_t actor = Actor(ctx);
    // +904 is the vehicle it is in
    if (Load32(actor + 904) != kNone)
        return 1;
    // Not armed
    if (Load8(actor + 826) == 0)
        // Is behaviour 196 anywhere in what it is doing? -1 means no
        return 0;
    return int16_t(uint16_t(Call(ctx, base, sub_820AE5E0, ctx.r3.u32, behaviors::kDeployTurret))) != -1 ? 2u : 0u;
})

// Tells whether something with two flags passes a filter.
//   In:  r3 filter: 0 neither flag, 1 flag 1, 2 flag 8, 3 everything; r4 {+32 the flags}
//   Out: r3 = 1 or 0
// (name unconfirmed)
H3_REPLACE_INT(820CC120, squad_group_matches, {
    // Flag 1 is bit 0 and flag 8 is bit 3; 9 is both
    uint32_t flags = Load32(ctx.r4.u32 + 32);
    switch (int16_t(uint16_t(ctx.r3.u32)))
    {
    case 0: return (flags & 9) == 0 ? 1u : 0u;
    case 1: return flags & 1;
    case 2: return (flags & 8) != 0 ? 1u : 0u;
    case 3: return 1u;
    default: return 0u;
    }
})

// Tells how good a target something is for an actor, compared with the others.
// The target it has now counts for more, and so does one it perceives itself. In a large group the differences
// are made sharper.
//   In:  r3 prop reference handle
//   Out: f1 0 to 1
// (name unconfirmed)
H3_REPLACE_FLOAT(820CC240, prop_reference_weight_get, {
    // Do the maths as the game's normal code does: keep very small numbers instead of making them 0
    ppc::FlushModeOff flushModeOff(ctx);
    // The prop reference, and the actor it belongs to
    uint32_t reference = Element(ctx, tls::kPropReferences, ctx.r3.u32, 60);
    uint32_t actor = Element(ctx, tls::kActors, Load32(reference + 8), 2700);
    // Some things always count fully
    if (Load8(Element(ctx, 144, Load32(reference + 12), 196) + 45) != 0)
        return 1.0f;
    // Its own weight, plus 0.2 for the target it has now, plus a bit when the actor perceives it itself
    double weight = Real(reference + 56), step = Real(0x82022DBC);  // 0.1
    if (Load32(actor + 1196) == ctx.r3.u32)
        weight = Single(weight + Real(0x8203385C));  // 0.2
    if (Load32(reference + 20) != kNone)
        weight = Single(weight + step);
    // How large the group (clump) is, and from when on that matters
    double many = Real(Element(ctx, 160, Load32(actor + 108), 264) + 20), most = Real(0x82022850), factor = 1.0;
    // Raising a number below 1 to a power makes it smaller, and small ones the most: that sharpens the differences
    if (many > most)
    {
        GuestFrame buffer(ctx, base, 32);  // the callee stores in its caller's frame
        ctx.f1.f64 = weight;
        ctx.f2.f64 = Single(Single(many - most) * step + 1.0);
        Call(ctx, base, sub_82098C90, ctx.r3.u32);
        factor = Part(Single(ctx.f1.f64));
    }
    // Keep it between 0 and 1
    return float(Part(Single(factor * weight)));
})

// Tells whether two reference frames (moving things that carry their own ground, like an elephant) are different,
// and at least one has flag 1.
//   In:  r3 and r4 the two, or -1 for the ordinary ground ("ai reference frame")
//   Out: r3 = 1 or 0
// (name unconfirmed)
H3_REPLACE_INT(820CD8D0, zone_pair_differs, {
    int32_t a = int16_t(uint16_t(ctx.r3.u32)), b = int16_t(uint16_t(ctx.r4.u32));
    // -1 is the ordinary ground, which has no record; the others have 8 bytes each
    auto flagged = [&](int32_t zone) {
        return zone != -1 && (Load16(objects::TlsSlot(ctx, 524) + uint32_t(zone * 8) + 4) & 1) != 0;
    };
    return a != b && (flagged(a) || flagged(b)) ? 1u : 0u;
})

// Finds what the search for a way already knows about one piece of ground.
// The search keeps its pieces in a hash table: a piece's number says where to look first, and if something else
// is there, the next place is tried, and so on.
//   In:  r3 the search; r4 the piece {BSP, number}
//   Out: r3 = its place in the search, or 0xFFFF when it hasn't been there
// (name unconfirmed)
H3_REPLACE_STORES(820CE180, path_node_find, {
    // The first place to look: the piece's number times 8, within 8192 places
    uint32_t state = ctx.r3.u32, sector = ctx.r4.u32, place = (sector << 3) & 0x1FF8;
    // The original leaves the piece on the stack; the check compares that
    stores.Store32(ctx.r1.u32 + 28, sector);
    for (uint32_t steps = 0; steps < 8192; steps++, place = (place + 1) & 0x1FFF)
    {
        // An empty place: the piece isn't in the table
        uint32_t node = Load16(state + (place + 73821) * 2);
        if (node == 0xFFFF)
            return node;
        // Is it this one? Each piece of the search has 68 bytes
        uint32_t entry = state + uint32_t(int32_t(int16_t(uint16_t(node))) * 68);
        if (Load16(entry + 188) == sector >> 16 && Load16(entry + 190) == (sector & 0xFFFF))
            return node;
    }
    // The whole table is full and it isn't there: the original would go on forever
    return std::nullopt;
})

// Gives the first controller that belongs to a player.
//   In:  r3 player handle
//   Out: r3 = 0 to 3, or NONE
// (name unconfirmed)
H3_REPLACE_INT(820D5BC8, user_first_controller_get,
    // Each player has a byte with one bit per controller, at +216 of the table that says who plays where
    { return BitFrom(Load8(objects::TlsSlot(ctx, 216) + (ctx.r3.u32 & 0xFFFF) + 216), 0); })

// Gives the next controller that belongs to a player.
//   In:  r3 player handle; r4 the one before, or NONE to begin
//   Out: r3 = 0 to 3, or NONE when there are no more
// (name unconfirmed)
H3_REPLACE_INT(820D5C20, user_next_controller_get, {
    // The same, but starting one past the one before
    return BitFrom(Load8(objects::TlsSlot(ctx, 216) + (ctx.r3.u32 & 0xFFFF) + 216), ctx.r4.u32 == kNone ? 0 : ctx.r4.s32 + 1);
})
