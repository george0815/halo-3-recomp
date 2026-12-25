// Questions about an object: whose model does it use, does it belong to the physics, can it be damaged, does it move
// others, how much time is left.
//
// Some of these functions read the definitions (“tags”) from the copy that this project has unpacked into C++ structures.
// When our copy can't answer, they let the original function handle it.
// H3Native/README.md explains how to read these functions; names are guesses.

#ifdef H3_HAVE_TAG_LAYOUTS

#include "guest_call.h"
#include "objects/object_reads.h"
#include "replace.h"
#include "tags/tag_cache.h"
#include "types/string_names.h"

#include <cmath>
#include <cstdint>

namespace names = h3::native::names;  // the game's own names for parts, animations and values

namespace
{
    namespace host = h3::native::tags::host;
    namespace objects = h3::native::objects;
    constexpr uint32_t kObjectGroup = 0x6F626A65;  // 'obje'
    constexpr uint32_t kNone = objects::kNone;

    // Object data fields the originals read.
    constexpr uint32_t kObjectFlags = 4;          // u32: bit 0 tested below (meaning unknown)
    constexpr uint32_t kObjectParent = 16;        // object datum
    constexpr uint32_t kObjectType = 154;         // s8
    constexpr uint32_t kObjectPhysicsFlags = 172; // u32: bits 4, 7, 20 tested below
    constexpr uint32_t kTlsEarlyMovers = 264;     // "object early movers" globals
    constexpr uint32_t kEarlyMoverObjects = 9728; // u32[...] object datums
    constexpr uint32_t kEarlyMoverCount = 9856;   // s32

    // Object definition Flags (obje +2; Assembly's names).
    constexpr uint16_t kExtensionOfParent = 1u << 4;
    constexpr uint16_t kEarlyMoverLocalizedPhysics = 1u << 7;

    // The obje part of the definition in this slot (any object group), or nullptr.
    const host::object_struct_definition* ObjectPart(uint32_t definition)
    {
        return h3::native::tags::TagPartBySlot<host::object_struct_definition>(definition & 0xFFFF, kObjectGroup);
    }

    // Longer parent chains than this are a loop (the original would spin).
    constexpr int kMaxParents = 256;
}

// Gives how strongly an explosion pushes an object. For something attached to another object, that one's value
// counts.
//   In:  r3 object
//   Out: f1
// (name unconfirmed)
H3_REPLACE_FLOAT(82339F48, object_get_acceleration_scale, {
    uint32_t object = ctx.r3.u32;
    for (int depth = 0; depth < kMaxParents; depth++)
    {
        uint32_t data = objects::ObjectData(ctx, object);
        const host::object_struct_definition* part = ObjectPart(objects::Load32(data));
        if (!part)
            return std::nullopt;
        uint32_t flags = objects::Load32(data + kObjectPhysicsFlags);
        // This one has a body of its own in the physics
        if (flags & ((1u << 7) | (1u << 4)))
            return part->acceleration_scale;
        object = objects::Load32(data + kObjectParent);
        // It is attached to nothing
        if (object == kNone)
            return part->acceleration_scale;
    }
    return std::nullopt;
})

// Gives the state in which the motor of a unit usually is: the one that it goes back to when something special is over.
//   In:  r3 unit
//   Out: r3 = its number: 10 for a vehicle, 0 (on the ground) for a biped, 4 for one that flies, 15 (giant) for the rest
// (name unconfirmed)
H3_REPLACE_INT(8236D598, motor_get_usual_state, {
    uint32_t data = objects::ObjectData(ctx, ctx.r3.u32);
    uint32_t type = uint32_t(int32_t(objects::LoadS8(data + kObjectType)));
    if (type == 1)
        return 10u;
    if (type > 1)
        return 15u;
    const host::biped_tag* biped = h3::native::tags::TagBySlotOf<host::biped_tag>(objects::Load32(data) & 0xFFFF);
    if (!biped)
        return std::nullopt;
    // Flag 16 of the definition is "flies": moving it down by 2 makes 4 of it
    return (biped->biped.physics.flags >> 2) & 4;  // Flying (bit 4) moved to bit 2
})

// Gives whose model to use for an object: its own, or that of what it is attached to.
//   In:  r3 object
//   Out: r3 = object
// (name unconfirmed)
H3_REPLACE_INT(8234BA40, object_get_model_source, {
    uint32_t object = ctx.r3.u32;
    uint32_t header = objects::ObjectHeader(ctx, object);
    uint32_t data = objects::Load32(header + objects::kObjectHeaderData);
    // It is hidden: a weapon that is put away, for example
    bool useParent = (objects::Load8(header + 2) & 0x10) != 0 || (objects::Load32(data + kObjectFlags) & 1) != 0;
    if (!useParent)
    {
        const host::object_struct_definition* part = ObjectPart(objects::Load32(data));
        if (!part)
            return std::nullopt;
        if (part->model.datum != kNone)
            return object;
    }
    uint32_t parent = objects::Load32(data + kObjectParent);
    // Attached to nothing: itself
    return parent == kNone ? object : parent;
})

// Whether an object moves others that stand on it, and so has to move first in each tick.
//   In:  r3 object, or NONE; r4 1 when it also has to have its own physics world
//   Out: r3 = 1 or 0
// (name unconfirmed)
H3_REPLACE_INT(8232F3C0, object_is_early_mover, {
    uint32_t object = ctx.r3.u32;
    if (object == kNone)
        return 0u;
    uint32_t movers = objects::TlsSlot(ctx, kTlsEarlyMovers);
    int32_t count = int32_t(objects::Load32(movers + kEarlyMoverCount));
    bool found = false;
    // Look for it in the list
    for (int32_t i = 0; i < count && !found; i++)
        found = objects::Load32(movers + kEarlyMoverObjects + uint32_t(i) * 4) == object;
    if (!found)
        return 0u;
    // The caller can ask for more: whether its definition also says that it has its own small physics
    // world
    if ((ctx.r4.u32 & 0xFF) == 0)
        return 1u;
    const host::object_struct_definition* part = ObjectPart(objects::ObjectDefinition(ctx, object));
    if (!part)
        return std::nullopt;
    return (part->flags & kEarlyMoverLocalizedPhysics) ? 1u : 0u;
})

// Gives to what an object really belongs: parts that only extend another object count as that one, and a weapon
// belongs to who carries it.
//   In:  r3 object
//   Out: r3 = object
// (name unconfirmed)
H3_REPLACE_INT(8231ADE0, object_get_extension_owner, {
    uint32_t object = ctx.r3.u32;
    for (int depth = 0; depth < kMaxParents; depth++)
    {
        uint32_t data = objects::ObjectData(ctx, object);
        uint32_t parent = objects::Load32(data + kObjectParent);
        if (parent != kNone)
        {
            const host::object_struct_definition* part = ObjectPart(objects::Load32(data));
            if (!part)
                return std::nullopt;
            // It is only a part: go on with what it is attached to
            if (part->flags & kExtensionOfParent)
            {
                object = parent;
                continue;
            }
        }
        if ((objects::Load32(data + kObjectFlags) & 1) == 0)
            return object;
        uint32_t typeBit = objects::ShiftBit(uint32_t(int32_t(objects::LoadS8(data + kObjectType))));
        // Not a weapon or equipment (types 2 and 3)
        if ((typeBit & 0xC) == 0)  // weapon, equipment
            return object;
        // Nobody carries it
        if (objects::Load8(data + 353) != 1)
            return object;
        return objects::Load32(data + 364);
    }
    return std::nullopt;
})

// Whether objects of a kind take part in the physics at all (and so can be pushed by a gravity lift, for example).
//   In:  r3 object, or NONE to ask only about the definition; r4 definition
//   Out: r3 = 1 or 0
// (name unconfirmed)
H3_REPLACE_INT(82112470, object_is_affected_by_phantom_volumes, {
    uint32_t object = ctx.r3.u32;
    uint32_t slot = ctx.r4.u32 & 0xFFFF;
    const host::object_struct_definition* part = ObjectPart(slot);
    if (!part)
        return std::nullopt;
    uint32_t typeBit = objects::ShiftBit(uint32_t(int32_t(part->runtime_object_type)));
    // Scenery can say "not physical"; then the single object can differ
    if (typeBit & (1u << 6))  // scenery
    {
        const host::scenery_tag* scenery = h3::native::tags::TagBySlotOf<host::scenery_tag>(slot);
        if (!scenery)
            return std::nullopt;
        if ((scenery->scenery.flags & 1) == 0 || object == kNone)  // Not Physical
            return 1u;
        return (objects::Load32(objects::ObjectData(ctx, object) + kObjectPhysicsFlags) >> 20) & 1;
    }
    // All other types that always do
    if (typeBit & 0x1CDF)
        return 1u;
    // A projectile says it itself
    if (typeBit & (1u << 5))  // projectile
    {
        const host::projectile_tag* projectile = h3::native::tags::TagBySlotOf<host::projectile_tag>(slot);
        if (!projectile)
            return std::nullopt;
        return (projectile->projectile.flags >> 10) & 1;
    }
    return 0u;
})

// Whether objects of a kind can be damaged.
//   In:  r3 type of object; r4 definition
//   Out: r3 = 1 or 0
// (name unconfirmed)
H3_REPLACE_INT(82332308, object_definition_can_be_damaged, {
    uint32_t typeBit = objects::ShiftBit(ctx.r3.u32);
    // Most types always can
    if (typeBit & 0x1D9F)
        return 1u;
    // Of the rest only scenery, and only when its model says something about damage
    if ((typeBit & (1u << 6)) == 0)
        return 0u;
    uint32_t definition = ctx.r4.u32;
    if (objects::RawTagAddress(definition) == 0)
        return 0u;
    const host::object_struct_definition* part = ObjectPart(definition);
    if (!part)
        return std::nullopt;
    // From the definition to its model; it may have none
    uint32_t model = part->model.datum;
    if (model == kNone)
        return 0u;
    const host::model_tag* tag = h3::native::tags::TagBySlotOf<host::model_tag>(model & 0xFFFF);
    if (!tag)
        return std::nullopt;
    return tag->model.new_damage_info.storedCount > 0 ? 1u : 0u;
})

// Gives how a shield lights up when it is hit, if an object has something of its own for that.
//   In:  r3 definition; r4 1 for one's own view
//   Out: r3 = address of the tag, or 0
// (name unconfirmed)
H3_REPLACE_INT(82468F70, object_definition_get_shield_impact_override, {
    const host::object_struct_definition* part = ObjectPart(ctx.r3.u32);
    if (!part)
        return std::nullopt;
    // What the object looks like is in its model; without one there is nothing special
    uint32_t model = part->model.datum;
    if (model == kNone)
        return 0u;
    const host::model_tag* tag = h3::native::tags::TagBySlotOf<host::model_tag>(model & 0xFFFF);
    if (!tag)
        return std::nullopt;
    // There are two: one for one's own view, and one for all others
    uint32_t parameters = (ctx.r4.u32 & 0xFF) ? tag->model._1st_person_shield_impact_parameter_override.datum
                                              : tag->model.shield_impact_parameter_override.datum;
    if (parameters == kNone)
        return 0u;
    // Where that definition is in the game's memory
    return objects::RawTagAddress(parameters);
})

// Whether a biped has been in the air long enough that it counts as falling.
//   In:  r3 biped {+1216 flags, +1218 state (1 is in the air), +358 where its record is}
//   Out: r3 = 1 or 0
// (name unconfirmed)
H3_REPLACE_INT(82385420, object_hold_timer_elapsed, {
    constexpr uint32_t kRealTime = 0x82035D3C;  // 0.18
    constexpr uint32_t kRealHalf = 0x82022DC0;  // 0.5
    constexpr uint32_t kRealZero = 0x8202251C;  // 0.0
    constexpr uint32_t kTlsGameTimeGlobals = 188;
    uint32_t object = objects::ObjectData(ctx, ctx.r3.u32);
    uint32_t definition = objects::RawTagAddress(objects::Load32(object));
    uint32_t state = object + uint32_t(int32_t(objects::LoadS16(object + 358)));
    // The usual time; the definition can have a factor for it
    double time = objects::LoadFloat(kRealTime);
    double scale = objects::LoadFloat(definition + 1028);
    if (scale > double(objects::LoadFloat(kRealZero)))
        time = double(float(scale * time));
    // Two flags of the object can say no
    if ((objects::Load32(object + kObjectPhysicsFlags) >> 9) & 1)
        return 0u;
    if ((objects::Load16(object + 1216) & 2) == 0)
        return 0u;
    // How many ticks are in a second?
    int32_t ticks = objects::LoadS16(objects::TlsSlot(ctx, kTlsGameTimeGlobals) + 4);
    double ticksReal = double(float(double(int64_t(ticks))));
    // Seconds times ticks per second, plus a half to round to the nearest
    int32_t needed = objects::TruncateToInt32(double(float(ticksReal * time + double(objects::LoadFloat(kRealHalf)))));
    if (objects::LoadS8(state + 29) < needed)
        return 0u;
    return objects::Load8(object + 1218) == 1 ? 1u : 0u;
})

// Gives how much of its time a piece of equipment still has (a bubble shield, for example).
//   In:  r3 object {+376 when it was used, or NONE}
//   Out: f1 = 1 at the start, 0 when it is over
// (name unconfirmed)
H3_REPLACE_FLOAT(820EBA28, object_get_timer_fraction_remaining, {
    constexpr uint32_t kRealZero = 0x8202251C;  // 0.0
    constexpr uint32_t kRealHalf = 0x82022DC0;  // 0.5
    constexpr uint32_t kRealOne = 0x820221FC;  // 1.0
    constexpr uint32_t kRealMinimum = 0x8203AA78;  // 0.001
    constexpr uint32_t kTlsGameTimeGlobals = 188;
    uint32_t object = objects::ObjectData(ctx, ctx.r3.u32);
    uint32_t start = objects::Load32(object + 376);
    uint32_t definition = objects::RawTagAddress(objects::Load32(object));
    double zero = objects::LoadFloat(kRealZero);
    if (start == kNone)
        return float(zero);
    double duration = objects::LoadFloat(definition + 428);
    // It has no limit
    if (!(duration > double(objects::LoadFloat(kRealMinimum))))  // "Not a number" (NaN) has to go the same way here as on the console
        return float(zero);
    uint32_t time = objects::TlsSlot(ctx, kTlsGameTimeGlobals);
    double ticksPerSecond = double(float(double(int64_t(objects::LoadS16(time + 4)))));
    // Seconds times ticks per second, plus a half to round to the nearest; at least 1
    int32_t ticks = objects::TruncateToInt32(double(float(ticksPerSecond * duration + double(objects::LoadFloat(kRealHalf)))));
    if (ticks < 1)
        ticks = 1;
    // This divides whole numbers, so the answer is only ever 1 or 0, as in the original
    int32_t elapsed = int32_t(objects::Load32(time + 12) - start) / ticks;
    double one = objects::LoadFloat(kRealOne);
    double fraction = double(float(one - double(float(double(int64_t(elapsed))))));
    // Between 0 and 1? "Not a number" (NaN) counts as no
    if (fraction > zero && !(fraction < one))
        return float(one);
    if (!(fraction > zero))
        return float(zero);
    return float(fraction);
})

// Whether an object's costly update is due in this tick. The farther away it is, and the more there are, the rarer
// it gets.
//   In:  r3 {+1368 how many there are}; r4 object; r7 and r8 spread the turns; f1 how far away; f2 how important
//   Out: r3 = 1 or 0
// (name unconfirmed)
H3_REPLACE_INT(821BA530, object_update_due, {
    constexpr uint32_t kLimits = 0x82039798;  // three limits in a row
    constexpr uint32_t kScales = 0x820397BC;  // factors, one for each kind
    constexpr uint32_t kNearRates = 0x820397B0;  // how fast, when near
    constexpr uint32_t kFarRates = 0x820397A4;  // how fast, when far away
    constexpr uint32_t kRealMinimum = 0x8203AA78;  // 0.001
    constexpr uint32_t kRealZero = 0x8202251C;  // 0.0
    constexpr uint32_t kRealOne = 0x820221FC;  // 1.0
    constexpr uint32_t kRealHalf = 0x82022DC0;  // 0.5
    constexpr uint32_t kTlsGameTimeGlobals = 188;
    auto real = [](uint32_t address) { return double(objects::LoadFloat(address)); };
    auto single = [](double value) { return double(float(value)); };
    uint32_t owner = ctx.r3.u32;
    uint32_t objectIndex = ctx.r4.u32;
    uint32_t multiplier = ctx.r7.u32;
    int32_t divisor = int32_t(ctx.r8.u32);
    double distance = ctx.f1.f64, value = ctx.f2.f64;
    uint32_t object = objects::ObjectData(ctx, objectIndex);
    // There are three kinds with their own numbers
    uint32_t kind = objects::Load8(objects::RawTagAddress(objects::Load32(object)) + 26);
    uint32_t index = kind == 0 ? 0 : kind >= 2 ? 2 : 1;
    // Too far away: never
    if (!(distance < real(kLimits + index * 4)))  // "Not a number" (NaN) has to go the same way here as on the console
        return 0u;
    int32_t count = int32_t(objects::Load32(owner + 1368));
    if (count <= 0)
        return 0u;
    double zero = real(kRealZero), one = real(kRealOne);
    // How important, from 0 to 1
    double t = single(value / real(kScales + index * 4));
    if (t > zero)
    {
        if (t >= one)
            t = one;
    }
    else
        t = zero;
    uint32_t time = objects::TlsSlot(ctx, kTlsGameTimeGlobals);
    double rest = single(one - t);
    // All of them share the turns there are in a second
    double share = single(one / single(double(int64_t(count))));
    // Between two rates, by how important it is; then by the length of a tick
    double near = single(real(kNearRates + index * 4) * share);
    double far = single(real(kFarRates + index * 4) * share);
    double rate = single(near * t);
    rate = single(far * rest + rate);
    rate = single(rate * real(time + 8));
    if (!(rate > real(kRealMinimum)))  // "Not a number" (NaN) has to go the same way here as on the console
        return 0u;
    // Every how many ticks?
    double period = single(one / rate);
    double divisorReal = single(double(int64_t(divisor)));
    period = single(period / divisorReal);
    double step = single(period / divisorReal);
    double half = real(kRealHalf);
    // Rounded to whole ticks, and at least one
    int32_t ticks = objects::TruncateToInt32(single(period + half));
    int32_t every = objects::TruncateToInt32(single(step + half));
    if (every <= 1)
        every = 1;
    if (ticks == 0)
        return 1u;
    // Each object has its turn at another tick: its number is added to the time
    int32_t total = int32_t(uint32_t(every) * multiplier + objects::Load32(time + 12) + objectIndex);
    int32_t quotient = (total == INT32_MIN && ticks == -1) ? 0 : total / ticks;
    return int32_t(uint32_t(total) - uint32_t(quotient) * uint32_t(ticks)) == 0 ? 1u : 0u;
})

// Whether there is room in the physics for one more object of a kind.
//   In:  r3 definition
//   Out: r3 = 1 or 0
// (name unconfirmed)
H3_REPLACE_INT(821BBFC8, object_definition_can_create_havok_component, {
    constexpr uint32_t kHavokComponents = 0x828C425C;  // the physics bodies, 144 bytes each
    // It doesn't need any
    if ((h3::native::Call(ctx, base, sub_82112470, kNone, ctx.r3.u32) & 0xFF) == 0)
        return 1u;
    uint32_t array = objects::Load32(kHavokComponents);
    // Are fewer in use than there can be?
    return int32_t(objects::Load32(array + 60)) < int32_t(objects::Load32(array + 32)) ? 1u : 0u;
})

PPC_EXTERN_FUNC(sub_820DE6A0);  // object_get_damage_info

// Whether damage has broken a certain joint of an object (a door's hinge, for example).
//   In:  r3 object; r4 kind of joint; r5 which one
//   Out: r3 = 1 or 0
// (name unconfirmed)
H3_REPLACE_INT(8233C5D0, object_damage_constraint_is_set, {
    constexpr uint32_t kConstraintBytes = 20;
    uint32_t object = ctx.r3.u32;
    int32_t type = int32_t(ctx.r4.u32);
    int32_t index = int32_t(ctx.r5.u32);
    // What is known about this object's damage
    uint32_t info = h3::native::Call(ctx, base, sub_820DE6A0, object);
    if (info == 0)
        return 0u;
    // Go over its list (20 bytes each)
    int32_t count = int32_t(objects::Load32(info + 244));
    uint32_t constraints = objects::Load32(info + 248);
    for (int32_t i = 0; i < count; i++)
    {
        uint32_t constraint = constraints + uint32_t(i) * kConstraintBytes;
        // Look for the joint among those that can break
        if (objects::LoadS16(constraint + 18) != index || objects::LoadS16(constraint + 16) != type)
            continue;
        // The object has a bit for each
        uint32_t mask = objects::Load16(objects::ObjectData(ctx, object) + 236);
        return (mask & objects::ShiftBit(uint32_t(i))) != 0 ? 1u : 0u;
    }
    return 0u;
})

PPC_EXTERN_FUNC(sub_8209A3C8);  // unit_is_seen_in_third_person: (r3 object, r4 out) -> s32
PPC_EXTERN_FUNC(sub_820807A0);  // game_is_playback: game globals check
PPC_EXTERN_FUNC(sub_822824A0);  // projectile_owner_is_player: (r3 object) -> bool, through its +380

// Whether a unit can use its flashlight or the like now: not with some weapons, not in some seats, not when dead.
//   In:  r3 unit, or NONE
//   Out: r3 = 1 or 0
// (name unconfirmed)
H3_REPLACE_INT(822941D0, unit_weapon_feature_available, {
    uint32_t object = ctx.r3.u32;
    if (object == kNone)
        return 0u;
    uint32_t header = objects::ObjectHeader(ctx, object);
    // 4099 is the bits of all unit types
    if ((objects::ShiftBit(objects::Load8(header + 3)) & 4099) == 0)
        return 0u;
    uint32_t data = objects::Load32(header + objects::kObjectHeaderData);
    int32_t slot = objects::LoadS8(data + 602);
    // +608 is where the four weapons are, that is 152 words
    uint32_t weapon = slot == -1 ? kNone : objects::Load32(data + uint32_t(slot + 152) * 4);
    if (weapon != kNone)
    {
        uint32_t definition = objects::RawTagAddress(objects::ObjectDefinition(ctx, weapon));
        // A turret that was torn off
        if ((objects::Load32(definition + 428) >> 13) & 1)
            return 0u;
    }
    {
        h3::native::GuestFrame frame(ctx, base, 16);
        if (h3::native::Call(ctx, base, sub_8209A3C8, object, frame.Address(0)) == 1)
            return 0u;
    }
    // Dead
    if ((objects::Load32(data + 276) >> 2) & 1)
        return 0u;
    if ((h3::native::Call(ctx, base, sub_820807A0) & 0xFF) == 0)
        return 1u;
    // In a saved film only players
    return h3::native::Call(ctx, base, sub_822824A0, object);
})

// Gathers what is needed to test whether something hits an object.
//   In:  r3 where to put it {object, model, collision model, which version of each part, bones}; r4 object
//   Out: r3 = 1, or 0 when it can't be hit
// (name unconfirmed)
H3_REPLACE_STORES(8209F668, object_get_collision_model_info, {
    uint32_t out = ctx.r3.u32, object = ctx.r4.u32;
    uint32_t data = objects::ObjectData(ctx, object);
    uint32_t definition = objects::RawTagAddress(objects::Load32(data));
    uint32_t modelDatum = objects::Load32(definition + 64);
    if (modelDatum == kNone)
        return 0u;
    uint32_t model = objects::RawTagAddress(modelDatum);
    uint32_t collisionDatum = objects::Load32(model + 28);
    // Its model has none for collisions
    if (collisionDatum == kNone)
        return 0u;
    uint32_t collision = objects::RawTagAddress(collisionDatum);
    // 10 bytes for each part of the model; the last 16 can be sets of bits for its bones
    int32_t offset = objects::LoadS16(data + 318);
    if (((objects::Load32(data + 4) >> 11) & 1) != 0)
        offset -= 16;
    if (run == h3::native::Run::Check)
        stores.Watch(out, 20);
    // Hand out what the caller needs to go on: the definitions, the object, and where its lists are
    stores.Store32(out + 8, collision);
    stores.Store32(out + 0, object);
    stores.Store32(out + 4, model);
    stores.Store32(out + 16, data + uint32_t(int32_t(objects::LoadS16(data + 316))));
    stores.Store32(out + 12, data + uint32_t(int32_t(objects::LoadS16(data + 320))) + uint32_t(offset / 10) * 8);
    return 1u;
})

// Sets up a cursor over a list in a definition.
//   In:  r3 owner {+20 the definition}; r4 passed on; r5 the cursor
//   Out: r3 = the cursor
// (name unconfirmed)
H3_REPLACE_STORES(820B09F8, tag_block_iterator_new, {
    constexpr uint32_t kIteratorVtable = 0x820022F4;  // the class of a C++ object: a list of its functions
    uint32_t iterator = ctx.r5.u32;
    if (iterator == 0)
        return 0u;
    uint32_t tag = objects::RawTagAddress(objects::Load32(ctx.r3.u32 + 20));
    if (run == h3::native::Run::Check)
        stores.Watch(iterator, 24);
    // Begin at the front of the list
    stores.Store32(iterator + 16, tag);
    stores.Store32(iterator + 20, ctx.r4.u32);
    stores.Store32(iterator + 8, 0);
    stores.Store32(iterator + 12, 0);
    stores.Store16(iterator + 6, 1);
    // A C++ object begins with the address of its table of functions
    stores.Store32(iterator + 0, kIteratorVtable);
    return iterator;
})

// Gives a biped's number with a certain name. Such numbers drive lights, sounds and so on.
//   In:  r3 biped; r4 name (a string id); r6 where to put it (0 to 1); r7 where to put whether it is more than 0
//   Out: r3 = 1, or 0 when there is no such number
// (named after its place in the game's table of what objects consist of; see types/object_parts.md)
H3_REPLACE_STORES(820EA3A0, biped_get_function_value, {
    constexpr uint32_t kRealTenth = 0x82022DBC;  // 0.1
    constexpr uint32_t kRealZero = 0x8202251C;  // 0.0
    constexpr uint32_t kRealOne = 0x820221FC;  // 1.0
    uint32_t data = objects::ObjectData(ctx, ctx.r3.u32);
    uint32_t definition = objects::RawTagAddress(objects::Load32(data));
    int32_t name = int32_t(ctx.r4.u32);
    uint32_t outValue = ctx.r6.u32, outPositive = ctx.r7.u32;
    double zero = double(objects::LoadFloat(kRealZero)), one = double(objects::LoadFloat(kRealOne));
    double value = zero;
    // How fast it moves, compared with a speed in its definition. By Pythagoras
    if (name == names::kFlyingSpeed)
    {
        double scale = double(objects::LoadFloat(definition + 1056));
        if (!(scale > zero))
            return 0u;
        // By Pythagoras: squares, sum, root. Then divided by the speed from the definition
        double y = double(objects::LoadFloat(data + 124));
        double x = double(objects::LoadFloat(data + 120));
        double z = double(objects::LoadFloat(data + 128));
        double yy = double(float(y * y));
        double sum = double(float(x * x + yy));
        sum = double(float(z * z + sum));
        value = double(float(double(float(std::sqrt(sum))) / scale));
    }
    // A count of ten
    else if (name == names::kCombatStatus)
        value = double(float(double(float(double(objects::LoadS8(data + 1715)))) * double(objects::LoadFloat(kRealTenth))));
    // Whether something is on; only bipeds (type 0)
    else if (name == names::kStunned)
    {
        if (objects::Load8(data + 154) != 0 || objects::Load8(data + 1170) == 0)
            return 0u;
        value = one;
    }
    // Whether it is in state 2
    else if (name == names::kFlight)
    {
        if (objects::Load8(data + 1218) == 2)
            value = one;
    }
    else
        return 0u;
    // Between 0 and 1
    double clamped = !(value > zero) ? zero : !(value < one) ? one : value;
    if (run == h3::native::Run::Check)
    {
        if (outValue >= 0x10000)
            stores.Watch(outValue, 4);
        if (outPositive >= 0x10000)
            stores.Watch(outPositive, 1);
    }
    // Give back the number, and whether it was over 0
    stores.StoreFloat(outValue, float(clamped));
    stores.Store8(outPositive, value > zero ? 1 : 0);
    return 1u;
})

// Sets up a cursor over everybody in a vehicle: begins at the vehicle to which all parts belong.
//   In:  r3 cursor (see object_passenger_iterator_next); r4 object, for example a turret
//   Out: r3 as it came
// (name unconfirmed)
H3_REPLACE_STORES(820A1CB8, vehicle_passenger_iterator_new, {
    uint32_t out = ctx.r3.u32, object = ctx.r4.u32;
    uint32_t data = objects::ObjectData(ctx, object);
    for (int i = 0;; i++)
    {
        if (i > 4096)
            return std::nullopt;  // a parent loop: the original never returns
        uint32_t parent = objects::Load32(data + 16);
        // Attached to nothing, or not as a part of a vehicle
        if (parent == kNone || ((objects::Load32(data + 4) >> 26) & 1) == 0)
            break;
        if ((objects::Load32(objects::RawTagAddress(objects::Load32(data)) + 248) >> 19) & 1)
            break;
        uint32_t type = uint32_t(int32_t(objects::LoadS8(objects::ObjectData(ctx, parent) + kObjectType)));
        // 4099 is the bits of all unit types
        if ((objects::ShiftBit(type) & 4099) == 0)
            break;
        object = parent;
        data = objects::ObjectData(ctx, object);
    }
    if (run == h3::native::Run::Check && out >= 0x10000)
        stores.Watch(out, 12);
    // The outermost unit, twice, and the first object that hangs on it
    stores.Store32(out + 0, object);
    stores.Store32(out + 4, object);
    stores.Store32(out + 8, objects::Load32(data + 12));
    return out;
})

#endif
