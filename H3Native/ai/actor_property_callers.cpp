// Decisions of actors (the AI's soldiers) that depend on their character: when to run away, when to look for cover, when to
// charge, and what to shoot at.
//
// What a character is like is written in its definition ("character properties"): a list with one entry for each style of
// fighting. A character that has no such list uses that of its parent.
//
// The "..._impulse_check" functions are asked again and again: does anything make the actor do something else now? They
// give the number of a behavior (82 run away, 66 take cover), or NONE.
// H3Native/README.md explains how to read these functions; names are guesses.

#include "cseries/data_array.h"
#include "cseries/ppc_float.h"
#include "cseries/store_overlay.h"
#include "objects/object_reads.h"
#include "replace.h"
#include "types/behavior_names.h"

#include <cmath>
#include <cstdint>
#include <initializer_list>
#include <optional>

namespace
{
    namespace behaviors = h3::native::behaviors;  // the numbers of what AI characters do
    namespace objects = h3::native::objects;
    namespace cseries = h3::native::cseries;
    namespace ppc = h3::native::cseries::ppc;
    using h3::native::cseries::StoreOverlay;
    using objects::Single;

    constexpr uint32_t kElements = 68;         // data array: the elements
    constexpr uint32_t kTlsActors = 92;        // 2700-byte actors
    constexpr uint32_t kTlsPropRefs = 104;     // 60-byte prop references
    constexpr uint32_t kTlsSquads = 132;       // 176-byte squads
    constexpr uint32_t kTlsProps = 144;        // 196-byte props
    constexpr uint32_t kTlsScripts = 148;      // 392-byte command scripts
    constexpr uint32_t kTlsObjects = 168;      // 16-byte object headers (+3 type, +12 data)
    constexpr uint32_t kTlsGameTime = 188;     // +12 the game tick

    constexpr uint32_t kTagTable = 0x827CFF0C;  // the tag table: 8 bytes for each definition, +4 where it is
    constexpr uint32_t kGlobals = 0x8272D358;  // the table of the AI's behaviors, 12 bytes for each: +0 where its description is
    constexpr uint32_t kKey = 0x8272DFB4;  // "no behavior"
    constexpr uint32_t kMask = 0x82897E68;  // which behaviors are allowed: a bit for each
    constexpr uint32_t kFlags = 0x8315FBB4;  // which behaviors are switched on: 32 in each word
    constexpr uint32_t kRealHalf = 0x82022DC0;  // 0.5

    // A longer list can't be right (it may go round in a circle)
    constexpr uint32_t kMaxChain = 0x10000;

    uint32_t TlsArray(const PPCContext& ctx, uint32_t slot) { return objects::TlsSlot(ctx, slot); }

    uint32_t Element(const StoreOverlay& memory, uint32_t array, uint32_t handle, uint32_t size)
    {
        return memory.Load32(array + kElements) + (handle & 0xFFFF) * size;
    }

    uint32_t Tag(const StoreOverlay& memory, uint32_t datum)
    {
        return memory.Load32(memory.Load32(kTagTable) + ((datum << 3) & 0x7FFF8) + 4);
    }

    // What the original function leaves on the stack: its registers from "first" on, and the return address
    void SaveGprLr(StoreOverlay& memory, const PPCContext& ctx, int first)
    {
        const PPCRegister* registers[] = { &ctx.r14, &ctx.r15, &ctx.r16, &ctx.r17, &ctx.r18, &ctx.r19, &ctx.r20, &ctx.r21,
            &ctx.r22, &ctx.r23, &ctx.r24, &ctx.r25, &ctx.r26, &ctx.r27, &ctx.r28, &ctx.r29, &ctx.r30, &ctx.r31 };
        for (int n = first; n <= 31; n++)
            cseries::StoreRegister(memory, ctx.r1.u32 - 8 * uint32_t(33 - n), registers[n - 14]->u64);
        memory.Store32(ctx.r1.u32 - 8, uint32_t(ctx.lr));
    }

    // How the actor fights: what its script says, or else what its squad says. (The code of actor_get_style)
    uint32_t ActorStyle(const StoreOverlay& memory, const PPCContext& ctx, uint32_t actor)
    {
        // A command script can set a style
        uint32_t script = memory.Load32(actor + 2688);
        if (script != 0xFFFFFFFF)
        {
            uint32_t element = Element(memory, TlsArray(ctx, kTlsScripts), script, 392);
            if (memory.Load8(element + 337) != 0)
            {
                uint32_t style = Tag(memory, memory.Load32(element + 340));
                if (style != 0)
                    return style;
            }
        }
        // Else that of its squad
        uint32_t squad = memory.Load32(actor + 48);
        if (squad == 0xFFFFFFFF)
            return 0;
        uint32_t style = memory.Load32(Element(memory, TlsArray(ctx, kTlsSquads), squad, 176) + 164);
        if (style == 0xFFFFFFFF)
            return 0;
        return Tag(memory, style);
    }

    // Finds one kind of settings in an actor's character, or in the character that this one is based on. The
    // original calls a function for this, which leaves some registers on the stack; so do we. No value when the
    // list of characters doesn't end
    std::optional<uint32_t> PropertiesCall(StoreOverlay& memory, const PPCContext& ctx, uint32_t sp, uint32_t lr, uint64_t r31,
        uint32_t actorHandle, uint32_t countOffset, uint32_t size)
    {
        // What the original function leaves on the stack
        memory.Store32(sp - 8, lr);
        cseries::StoreRegister(memory, sp - 16, r31);
        memory.Store32(sp - 96, sp);
        uint32_t actor = Element(memory, TlsArray(ctx, kTlsActors), actorHandle, 2700);
        uint32_t character = memory.Load32(actor + 92);
        uint32_t style = ActorStyle(memory, ctx, actor);
        // The style says which entry
        uint32_t attitude = style != 0 ? memory.Load16(style + 34) : 0;
        for (uint32_t steps = 0; character != 0xFFFFFFFF; steps++)
        {
            if (steps > kMaxChain)
                return std::nullopt;
            // Go from the character to its parents until one has a list
            uint32_t definition = Tag(memory, character);
            if (int32_t(memory.Load32(definition + countOffset)) > 0)
            {
                // If the list is too short, take its first entry
                int32_t index = int16_t(attitude);
                if (index < int32_t(memory.Load32(definition + countOffset)))
                    return uint32_t(index) * size + memory.Load32(definition + countOffset + 4);
                return memory.Load32(definition + countOffset + 4);
            }
            character = memory.Load32(definition + 16);
        }
        return 0u;
    }

    constexpr uint32_t kRetreatCount = 264;
    constexpr uint32_t kRetreatBytes = 88;
    constexpr uint32_t kCoverCount = 252;
    constexpr uint32_t kCoverBytes = 84;

    float Real(const StoreOverlay& memory, uint32_t address) { return memory.LoadFloat(address); }

    // Notes a sudden decision: about whom, which kind, and that there is one
    void StoreImpulse(StoreOverlay& memory, uint32_t out, uint32_t reference, uint16_t kind)
    {
        memory.Store32(out + 40, reference);
        memory.Store16(out + 44, kind);
        memory.Store8(out + 36, 1);
    }

    // An object's data, if the object still exists and is of one of the types in "mask"; or else 0. (The code of
    // object_try_and_get_and_verify_type)
    uint32_t ObjectTry(const StoreOverlay& memory, const PPCContext& ctx, uint32_t handle, uint32_t mask)
    {
        uint32_t array = TlsArray(ctx, kTlsObjects);
        if (handle == 0xFFFFFFFF)
            return 0;
        int32_t index = int32_t(handle & 0xFFFF);
        if (index >= int32_t(memory.Load32(array + 56)))
            return 0;
        uint32_t header = memory.Load32(array + 36) * uint32_t(index) + memory.Load32(array + kElements);
        // The upper half of a handle has to be the element's salt, or it is an old handle
        int32_t salt = int16_t(memory.Load16(header));
        if (salt == 0 || salt != (int32_t(handle) >> 16))
            return 0;
        // Is it one of the types that are wanted?
        if ((objects::ShiftBit(memory.Load8(header + 3)) & mask) == 0)
            return 0;
        return memory.Load32(header + 12);
    }

    // The object's data by handle (16-byte headers, +12).
    uint32_t ObjectData(const StoreOverlay& memory, uint32_t objectsData, uint32_t handle)
    {
        return memory.Load32(objectsData + ((handle << 4) & 0xFFFF0) + 12);
    }

    // The top of handle's parent chain (+16 links); NONE stays NONE.
    std::optional<uint32_t> RootObject(const StoreOverlay& memory, uint32_t objectsData, uint32_t handle)
    {
        uint32_t root = 0xFFFFFFFF;
        // Go up from what it is attached to, to what that is attached to...
        for (uint32_t steps = 0; handle != 0xFFFFFFFF; steps++)
        {
            if (steps > kMaxChain)
                return std::nullopt;
            root = handle;
            handle = memory.Load32(ObjectData(memory, objectsData, handle) + 16);
        }
        return root;
    }

    // The object that an actor knows about. If it is a rider who can't be hit alone in that seat, then the
    // vehicle: the outermost object. (The code of prop_get_object)
    std::optional<uint32_t> PropGetObject(const StoreOverlay& memory, const PPCContext& ctx, uint32_t prop)
    {
        uint32_t handle = memory.Load32(Element(memory, TlsArray(ctx, kTlsProps), prop, 196) + 8);
        uint32_t objectsData = memory.Load32(TlsArray(ctx, kTlsObjects) + kElements);
        uint32_t header = objectsData + ((handle << 4) & 0xFFFF0);
        uint32_t object = memory.Load32(header + 12);
        // A biped (0x1003 is the bits of all unit types) that has jumped on a vehicle (boarding) counts by itself...
        if (memory.Load8(object + 154) == 0 && (objects::ShiftBit(memory.Load8(header + 3)) & 0x1003) != 0)
        {
            uint32_t parent = memory.Load32(object + 16);
            int32_t seat = int16_t(memory.Load16(object + 582));
            if (parent != 0xFFFFFFFF && seat != -1)
            {
                uint32_t parentObject = ObjectData(memory, objectsData, parent);
                uint32_t definition = Tag(memory, memory.Load32(parentObject));
                uint32_t word = memory.Load32(memory.Load32(definition + 676) + uint32_t(seat) * 228);
                if (((word >> 11) & 1) != 0)
                    return handle;
            }
        }
        // ... all others count as the vehicle they sit in
        return RootObject(memory, objectsData, handle);
    }
}

// Whether an actor runs away because it is in too much danger.
//   In:  r3 actor; r4 the state of the retreat behavior {+36 begun by an impulse, +40 from whom, +44 the reason}
//   Out: r3 = 82 (retreat), or NONE
// (name from the game's own list of behaviors: "danger_retreat")
H3_REPLACE_STORES(820CA5D0, impulse_danger_retreat, {
    if (ppc::FlushModeOn())
        return std::nullopt;
    StoreOverlay memory(stores);
    uint32_t sp = ctx.r1.u32, frame = sp - 112, out = ctx.r4.u32;
    SaveGprLr(memory, ctx, 29);
    memory.Store32(frame, sp);
    // Find the actor, and the part of its character that is about retreating
    uint64_t actorRegister = uint64_t(memory.Load32(TlsArray(ctx, kTlsActors) + kElements)) + uint64_t(ctx.r3.u32 & 0xFFFF) * 2700;
    uint32_t actor = uint32_t(actorRegister);
    std::optional<uint32_t> properties =
        PropertiesCall(memory, ctx, frame, 0x820CA604, actorRegister, ctx.r3.u32, kRetreatCount, kRetreatBytes);
    if (!properties)
        return std::nullopt;
    // It has nobody to run from, or its character never runs
    uint32_t reference = memory.Load32(actor + 1196);
    if (reference == 0xFFFFFFFF || *properties == 0)
        return 0xFFFFFFFFu;
    // It isn't in enough danger
    if (Real(memory, actor + 1432) < Real(memory, *properties + 12))
        return 0xFFFFFFFFu;
    // Is the retreat, behavior 82, allowed and switched on?
    uint32_t record = memory.Load32(kGlobals + 984);
    if (memory.Load32(record + 8) == memory.Load32(kKey))
        return 0xFFFFFFFFu;
    uint32_t mask = memory.Load32(kMask);
    if ((memory.Load32(record + 4) & mask) != mask)
        return 0xFFFFFFFFu;
    if (((memory.Load32(kFlags + 8) >> 18) & 1) == 0)
        return 0xFFFFFFFFu;
    // 35 is the reason
    StoreImpulse(memory, out, reference, 35);
    return behaviors::kRetreat;
})

// Whether an actor runs away because its target has come too near.
//   In:  r3 actor; r4 the state of the retreat behavior {+36 begun by an impulse, +40 from whom, +44 the reason}
//   Out: r3 = 82 (retreat), or NONE
// (name from the game's own list of behaviors: "proximity_retreat")
H3_REPLACE_STORES(820CA6A8, impulse_proximity_retreat, {
    if (ppc::FlushModeOn())
        return std::nullopt;
    StoreOverlay memory(stores);
    uint32_t sp = ctx.r1.u32, frame = sp - 128, out = ctx.r4.u32;
    SaveGprLr(memory, ctx, 28);
    memory.Store32(frame, sp);
    // Find the actor, and the part of its character that is about retreating
    uint32_t tls = objects::Load32(ctx.r13.u32);
    uint32_t actor = Element(memory, TlsArray(ctx, kTlsActors), ctx.r3.u32, 2700);
    std::optional<uint32_t> properties = PropertiesCall(memory, ctx, frame, 0x820CA6DC, tls, ctx.r3.u32, kRetreatCount, kRetreatBytes);
    if (!properties)
        return std::nullopt;
    if (*properties == 0)
        return 0xFFFFFFFFu;
    // It has no target, or stays where its task wants it
    uint32_t reference = memory.Load32(actor + 1196);
    if (reference == 0xFFFFFFFF || memory.Load8(actor + 832) != 0)
        return 0xFFFFFFFFu;
    uint32_t element = Element(memory, TlsArray(ctx, kTlsPropRefs), reference, 60);
    // Is its target somebody whom it sees?
    int32_t kind = int8_t(memory.Load8(element + 28));
    if (kind < 1 || kind > 2)
        return 0xFFFFFFFFu;
    // Not near enough
    if (!(Real(memory, element + 52) < Real(memory, *properties + 16)))
        return 0xFFFFFFFFu;
    // 38 is the reason
    StoreImpulse(memory, out, reference, 38);
    return behaviors::kRetreat;
})

// Whether an actor runs away because its shield is almost gone.
//   In:  r3 actor; r4 the state of the retreat behavior {+36 begun by an impulse, +40 from whom, +44 the reason}
//   Out: r3 = 82 (retreat), or NONE
// (name from the game's own list of behaviors: "low_shield_retreat")
H3_REPLACE_STORES(820C8EB0, impulse_low_shield_retreat, {
    if (ppc::FlushModeOn())
        return std::nullopt;
    StoreOverlay memory(stores);
    uint32_t sp = ctx.r1.u32, frame = sp - 112, out = ctx.r4.u32;
    SaveGprLr(memory, ctx, 29);
    memory.Store32(frame, sp);
    // Find the actor, and the part of its character that is about retreating
    uint32_t actor = Element(memory, TlsArray(ctx, kTlsActors), ctx.r3.u32, 2700);
    std::optional<uint32_t> properties =
        PropertiesCall(memory, ctx, frame, 0x820C8EE4, ctx.r4.u64, ctx.r3.u32, kRetreatCount, kRetreatBytes);
    if (!properties)
        return std::nullopt;
    if (*properties == 0)
        return 0xFFFFFFFFu;
    // It still has enough health
    if (Real(memory, actor + 1008) > Real(memory, *properties + 4))
        return 0xFFFFFFFFu;
    // 39 is the reason
    StoreImpulse(memory, out, memory.Load32(actor + 1196), 39);
    return behaviors::kRetreat;
})

// Whether an actor takes cover because its target is too near.
//   In:  r3 actor; r4 the state of the cover behavior {+12 and +13 how, +16 which impulse it comes from}
//   Out: r3 = 66 (self_preservation, which leads to cover), or NONE
// (name from the game's own list of behaviors: "proximity_self_preservation")
H3_REPLACE_STORES(8253C568, impulse_proximity_self_preservation, {
    if (ppc::FlushModeOn())
        return std::nullopt;
    StoreOverlay memory(stores);
    uint32_t sp = ctx.r1.u32, frame = sp - 128, out = ctx.r4.u32;
    SaveGprLr(memory, ctx, 28);
    memory.Store32(frame, sp);
    uint32_t tls = objects::Load32(ctx.r13.u32);
    uint32_t actor = Element(memory, TlsArray(ctx, kTlsActors), ctx.r3.u32, 2700);
    // It has gone berserk (+834), or may not
    if (memory.Load8(actor + 834) != 0 || memory.Load8(actor + 832) != 0 || (memory.Load8(actor + 835) & 1) != 0)
        return 0xFFFFFFFFu;
    // It needs a target
    uint32_t reference = memory.Load32(actor + 1196);
    if (reference == 0xFFFFFFFF)
        return 0xFFFFFFFFu;
    // What does its character say about taking cover?
    std::optional<uint32_t> properties = PropertiesCall(memory, ctx, frame, 0x8253C5D0, tls, ctx.r3.u32, kCoverCount, kCoverBytes);
    if (!properties)
        return std::nullopt;
    if (*properties == 0)
        return 0xFFFFFFFFu;
    // What does it know about the target?
    uint32_t element = Element(memory, TlsArray(ctx, kTlsPropRefs), reference, 60);
    // Is its target somebody whom it sees?
    int32_t kind = int8_t(memory.Load8(element + 28));
    if (kind < 1 || kind > 2)
        return 0xFFFFFFFFu;
    // Not near enough
    if (!(Real(memory, element + 52) < Real(memory, *properties + 56)))
        return 0xFFFFFFFFu;
    memory.Store8(out + 12, 4);
    memory.Store8(out + 13, 8);
    // Note why: because of this impulse, number 75
    memory.Store16(out + 16, behaviors::kProximitySelfPreservation);
    return behaviors::kSelfPreservation;
})

// Counts for an actor how many of its shots have hit what they were meant for. So it notices when something is in the
// way.
//   In:  r3 projectile {+372 who fired it}; r4 what it hit
//   Out: r3 is what the original leaves there
// (name unconfirmed)
H3_REPLACE_STORES(8251DF08, actor_prop_target_counter_update, {
    if (ppc::FlushModeOn())
        return std::nullopt;
    StoreOverlay memory(stores);
    uint32_t sp = ctx.r1.u32, frame = sp - 128;
    SaveGprLr(memory, ctx, 28);
    memory.Store32(frame, sp);
    uint32_t objectsData = memory.Load32(TlsArray(ctx, kTlsObjects) + kElements);
    uint32_t object = ObjectData(memory, objectsData, ctx.r3.u32);
    // Was it a biped with an actor?
    uint32_t result = ObjectTry(memory, ctx, memory.Load32(object + 372), 0xFFFFFFFF);
    if (result == 0 || memory.Load8(result + 154) != 0)
        return result;
    uint32_t actorHandle = memory.Load32(result + 364);
    if (actorHandle == 0xFFFFFFFF)
        return result;
    uint32_t actor = Element(memory, TlsArray(ctx, kTlsActors), actorHandle, 2700);
    if ((memory.Load32(actor + 1720) & 0x8000) != 0)
        return result;
    // Is it counting now, and was the projectile fired after that began?
    int32_t since = int32_t(memory.Load32(actor + 2336));
    if (since <= 0 || memory.Load16(actor + 2342) != 1)
        return result;
    uint32_t reference = memory.Load32(actor + 2344);
    if (reference == 0xFFFFFFFF)
        return result;
    // A projectile that was fired before the actor began to count doesn't matter
    int32_t delay = int16_t(memory.Load16(object + 502));
    int32_t elapsed = int32_t(memory.Load32(TlsArray(ctx, kTlsGameTime) + 12) - uint32_t(since));
    if (elapsed < delay)
        return result;
    // It flew far enough: that counts as a hit
    double reach = Single(double(Real(memory, object + 436)) + double(objects::LoadFloat(kRealHalf)));
    bool match = true;
    if (!(reach > double(Real(memory, actor + 2332))))
    {
        result = ObjectTry(memory, ctx, ctx.r4.u32, 0xFFFFFFFF);
        if (result == 0)
            match = false;
        else
        {
            // Did it hit the target, or the vehicle the target sits in?
            std::optional<uint32_t> root = RootObject(memory, objectsData, ctx.r4.u32);
            if (!root)
                return std::nullopt;
            uint32_t propReference = Element(memory, TlsArray(ctx, kTlsPropRefs), reference, 60);
            // The object of the target
            std::optional<uint32_t> propObject = PropGetObject(memory, ctx, memory.Load32(propReference + 12));
            if (!propObject)
                return std::nullopt;
            result = *propObject;
            match = *root == *propObject;
        }
    }
    uint16_t counter = memory.Load16(actor + 2340);
    // A miss counts 1. A hit takes away 2, down to 0
    if (!match)
    {
        memory.Store16(actor + 2340, uint16_t(counter + 1));
        return result;
    }
    int32_t value = int16_t(uint16_t(counter - 2));
    memory.Store16(actor + 2340, uint16_t(value));
    if (value < 0)
        memory.Store16(actor + 2340, 0);
    return result;
})

namespace
{
    // The weapon that an actor uses: that of its vehicle, or else the one in its hands; or NONE. (The code of
    // actor_get_weapon)
    uint32_t ActorWeapon(const StoreOverlay& memory, uint32_t objectsData, uint32_t actor)
    {
        // Which weapon is in the right hand? +608 is where the four weapons are, that is 152 words
        auto weaponOf = [&](uint32_t object) -> uint32_t {
            uint32_t data = ObjectData(memory, objectsData, object);
            int32_t index = int8_t(memory.Load8(data + 602));
            if (index == -1)
                return 0xFFFFFFFF;
            return memory.Load32(data + uint32_t(index + 152) * 4);
        };
        // It sits at a gun: take that of the vehicle
        if (memory.Load8(actor + 901) != 0 && memory.Load32(actor + 912) != 0xFFFFFFFF)
        {
            uint32_t weapon = weaponOf(memory.Load32(actor + 912));
            if (weapon != 0xFFFFFFFF)
                return weapon;
        }
        uint32_t unit = memory.Load32(actor + 20);
        if (unit == 0xFFFFFFFF)
            return 0xFFFFFFFF;
        return weaponOf(unit);
    }

    // Whether an actor has a weapon that isn't of a certain kind (a flag in the weapon's definition), and may use it.
    // The original calls a function for this, which leaves some registers on the stack; so do we
    uint32_t WeaponLacksFlag24Call(StoreOverlay& memory, const PPCContext& ctx, uint32_t sp, uint32_t lr, uint32_t actorHandle)
    {
        // What the original function leaves on the stack
        memory.Store32(sp - 8, lr);
        memory.Store32(sp - 96, sp);
        uint32_t objectsData = memory.Load32(TlsArray(ctx, kTlsObjects) + kElements);
        uint32_t actor = Element(memory, TlsArray(ctx, kTlsActors), actorHandle, 2700);
        uint32_t weapon = ActorWeapon(memory, objectsData, actor);
        uint32_t result = 0;
        if (weapon != 0xFFFFFFFF)
        {
            // Can the weapon be used by the AI like any other?
            uint32_t definition = Tag(memory, memory.Load32(ObjectData(memory, objectsData, weapon) + 0));
            result = ~uint32_t(memory.Load8(definition + 428)) & 1;
        }
        if (result != 0)
        {
            // And is the unit able to shoot?
            uint32_t unit = memory.Load32(actor + 20);
            if (unit != 0xFFFFFFFF && (memory.Load8(ObjectData(memory, objectsData, unit) + 21) & 2) != 0)
                result = 0;
        }
        return result;
    }
}

// Where an actor looks that goes around its enemy, and whether it shoots, by how well it sees that one.
//   In:  r3 actor; r4 the behavior's state {+36 for how many ticks still}
//   Out: r3 is what the original leaves there
// (name from the game's own list of behaviors: "perimeter")
H3_REPLACE_STORES(82549990, behavior_perimeter_act, {
    uint32_t handle = ctx.r3.u32, record = ctx.r4.u32, sp = ctx.r1.u32, frame = sp - 128;
    StoreOverlay memory(stores);
    SaveGprLr(memory, ctx, 27);
    memory.Store32(frame, sp);
    auto actorAt = [&] { return Element(memory, TlsArray(ctx, kTlsActors), handle, 2700); };
    // Is it where it wants to be?
    auto pinned = [&](uint32_t actor) { return memory.Load8(actor + 1836) != 0 && memory.Load16(actor + 1828) == 1; };
    uint32_t result = handle;
    uint32_t actor = actorAt();
    uint32_t reference = memory.Load32(actor + 1196);
    if (reference != 0xFFFFFFFF)
    {
        uint32_t element = Element(memory, TlsArray(ctx, kTlsPropRefs), reference, 60);
        // The upper four bits say how well it sees the target
        int32_t nibble = int32_t((uint32_t(memory.Load8(element + 30)) << 24) & 0xF0000000u);
        uint16_t state;
        if (nibble < 0x10000000)
        {
            // Hardly: only look where it was
            state = 3;
            memory.Store32(actor + 1516, 2);
        }
        else
        {
            // It sees the target. Can it shoot?
            result = WeaponLacksFlag24Call(memory, ctx, frame, 0x825499F8, handle);
            if ((result & 0xFF) != 0)
            {
                memory.Store8(actor + 1663, 1);
                memory.Store8(actor + 1636, 1);
                state = 4;
                memory.Store32(actor + 1516, 2);
            }
            else
            {
                // It can use its weapon: 3 when it has to stay where it is, else 4
                bool held = pinned(actor);
                memory.Store32(actor + 1516, 2);
                state = held ? 3 : 4;
            }
        }
        memory.Store16(actor + 1512, state);
    }
    // Count down, but not while it stands in its place
    int32_t count = int16_t(memory.Load16(record + 36));
    if (count > 0 && !pinned(actorAt()))
        memory.Store16(record + 36, uint16_t(count - 1));
    return result;
})

// Has an actor aim while it leaps at its enemy, and tells it to throw a grenade when that is wanted.
//   In:  r3 actor; r4 the behavior's state {+46, +47 throw one, +48 and +50 counts, +52 to +64 how}
//   Out: r3 as it came
// (name from the game's own list of behaviors: "melee_leaping_charge")
H3_REPLACE_STORES(8252E118, behavior_melee_leaping_charge_act, {
    uint32_t handle = ctx.r3.u32, record = ctx.r4.u32, sp = ctx.r1.u32;
    StoreOverlay memory(stores);
    memory.Store32(sp - 8, uint32_t(ctx.lr));
    cseries::StoreRegister(memory, sp - 16, ctx.r31.u64);
    memory.Store32(sp - 96, sp);
    auto actorAt = [&] { return Element(memory, TlsArray(ctx, kTlsActors), handle, 2700); };
    uint32_t actor = actorAt();
    // Count for how long, with the target in view or without
    if (memory.Load8(record + 46) != 0 && memory.Load8(record + 42) == 0)
    {
        uint32_t counter = memory.Load8(actor + 896) != 0 ? record + 50 : record + 48;
        memory.Store16(counter, uint16_t(memory.Load16(counter) + 1));
    }
    // 8252CDD8 (its actor reread after the first two stores).
    // The usual state: aim, look and shoot at the target
    uint32_t reset = actorAt();
    memory.Store16(reset + 1512, 4);
    memory.Store32(reset + 1516, 2);
    // It has a way to go: then it may also look along it
    uint32_t again = actorAt();
    if (memory.Load8(again + 1836) != 0 && memory.Load16(again + 1828) == 1)
        memory.Store8(reset + 1567, 1);
    memory.Store8(reset + 1627, 1);
    memory.Store8(reset + 1636, 1);
    memory.Store8(reset + 1630, 1);
    memory.Store16(reset + 1406, 0);
    memory.Store8(actor + 1567, 1);
    // No grenade
    if (memory.Load8(record + 47) == 0)
        return handle;
    // Throw one: how, and at whom
    memory.Store8(actor + 1592, 1);
    memory.Store8(actor + 1593, 1);
    memory.Store8(actor + 1595, 1);
    // The target, and the throw as it was worked out before: which way, and how fast
    uint32_t reference = memory.Load32(actor + 1196);
    memory.Store32(actor + 1596, memory.Load32(record + 52));
    memory.Store32(actor + 1600, memory.Load32(record + 56));
    memory.Store32(actor + 1604, objects::FloatRegisterBits(memory.Load32(record + 60)));
    uint32_t second = objects::FloatRegisterBits(memory.Load32(record + 64));
    memory.Store32(actor + 1612, reference);
    memory.Store32(actor + 1608, second);
    // It is done
    memory.Store8(record + 46, 1);
    memory.Store8(record + 47, 0);
    memory.Store16(record + 48, 0);
    memory.Store16(record + 50, 0);
    return handle;
})

// Lets an actor look straight ahead while a certain movement plays, and crouch if that movement wants it.
//   In:  r3 actor; r4 order {+12 kind, +16 which movement}
//   Out: r3 as it came
// (name from the game's own list of behaviors: "activity_default")
H3_REPLACE_STORES(825483F8, behavior_activity_default_act, {
    constexpr uint32_t kOrderRows = 0x820237B4;  // 35 lines of 16 bytes, one for each order
    uint32_t handle = ctx.r3.u32, order = ctx.r4.u32, sp = ctx.r1.u32;
    StoreOverlay memory(stores);
    memory.Store32(sp - 8, uint32_t(ctx.lr));
    memory.Store32(sp - 96, sp);
    uint32_t actor = Element(memory, TlsArray(ctx, kTlsActors), handle, 2700);
    // It is another kind of order
    if (memory.Load8(order + 12) != 5)
        return handle;
    int32_t index = int16_t(memory.Load16(order + 16));
    if (index < 0 || index >= 35)
        return handle;
    // A table says it for each of the 35 movements
    if (memory.Load32(kOrderRows + (uint32_t(index) << 4)) == 1)
    {
        memory.Store8(actor + 1628, 1);
        uint32_t flagged = Element(memory, TlsArray(ctx, kTlsActors), handle, 2700);
        memory.Store32(flagged + 1720, memory.Load32(flagged + 1720) | 0x100);
        memory.Store32(flagged + 2616, memory.Load32(flagged + 2616) | 0x4000);
    }
    // Look where the body looks. Without a body there is no direction
    uint32_t unit = memory.Load32(actor + 20);
    if (unit == 0xFFFFFFFF)
        return handle;
    uint32_t objectsData = memory.Load32(TlsArray(ctx, kTlsObjects) + kElements);
    uint32_t data = ObjectData(memory, objectsData, unit);
    // What to look at: a direction (3), and for which reason (5)
    memory.Store16(actor + 1512, 3);
    memory.Store32(actor + 1516, 5);
    // The direction in which its body looks
    for (uint32_t o = 0; o < 12; o += 4)
        memory.Store32(actor + 1520 + o, memory.Load32(data + 96 + o));
    return handle;
})

namespace
{
    // How long an actor waits before it fights: a random time. The original calls a function for this
    // (actor_engage_delay_roll), which leaves some registers on the stack; so do we. No value: let the original
    // function handle it
    std::optional<uint32_t> EngageDelayRoll(StoreOverlay& memory, const PPCContext& ctx, uint32_t sp, uint32_t lr, uint64_t r31,
        uint32_t actorHandle, uint64_t recordRegister)
    {
        constexpr uint32_t kRealSix = 0x820397E4;  // 6.0
        constexpr uint32_t kRealSeven = 0x820397E8;  // 7.0
        constexpr uint32_t kRealZero = 0x8202251C;  // 0.0
        constexpr uint32_t kRealInverse65535 = 0x82000B34;  // 1 / 65535
        constexpr uint32_t kTlsSeed = 700;
        constexpr uint32_t kEngageCount = 216;
        constexpr uint32_t kEngageBytes = 40;
        uint32_t record = uint32_t(recordRegister), frame = sp - 112;
        // What the original function leaves on the stack
        memory.Store32(sp - 8, lr);
        cseries::StoreRegister(memory, sp - 16, r31);
        memory.Store32(frame, sp);
        std::optional<uint32_t> properties =
            PropertiesCall(memory, ctx, frame, 0x82533740, recordRegister, actorHandle, kEngageCount, kEngageBytes);
        if (!properties)
            return std::nullopt;
        // 6 to 7 seconds, unless the character says something else
        double low = double(objects::LoadFloat(kRealSix)), high = double(objects::LoadFloat(kRealSeven));
        if (*properties != 0)
        {
            double zero = double(objects::LoadFloat(kRealZero));
            // Both numbers have to be above 0, else they aren't used
            double second = double(Real(memory, *properties + 8));
            if (second > zero)
            {
                double first = double(Real(memory, *properties + 4));
                if (first > zero)
                {
                    low = second;
                    high = first;
                }
            }
        }
        double range = Single(high - low);
        // The game's random step. The upper half is the number, 0 to 65535
        uint32_t seedAt = TlsArray(ctx, kTlsSeed);
        uint32_t time = TlsArray(ctx, kTlsGameTime);
        uint32_t seed = memory.Load32(seedAt) * 0x19660D + 0x3C6EF35F;
        memory.Store32(seedAt, seed);
        uint32_t random = seed >> 16;
        int64_t ticks = int16_t(memory.Load16(time + 4));
        cseries::StoreRegister(memory, frame + 80, uint64_t(random));
        cseries::StoreRegister(memory, frame + 88, uint64_t(ticks));
        // A random number from 0 to 1, then between the two times
        double r = Single(Single(double(random)) * double(objects::LoadFloat(kRealInverse65535)));
        double value = Single(r * range + low);
        // Seconds times ticks per second, plus a half to round to the nearest
        double scaled = Single(value * Single(double(ticks)) + double(objects::LoadFloat(kRealHalf)));
        if (std::isnan(scaled))
            return std::nullopt;
        int32_t delay = ppc::Fctiwz(scaled);
        memory.Store32(frame + 80, uint32_t(delay));
        memory.Store16(record + 36, uint16_t(memory.Load32(frame + 80)));
        return *properties;
    }
}

// Decides how long an actor waits until it changes its place in a fight: a random time, by its character.
//   In:  r3 actor; r4 state {+36 the time, in ticks}
//   Out: r3 = its character's properties for that, or 0
// (name unconfirmed)
H3_REPLACE_STORES(82533728, actor_engage_delay_roll, {
    if (ppc::FlushModeOn())
        return std::nullopt;
    StoreOverlay memory(stores);
    return EngageDelayRoll(memory, ctx, ctx.r1.u32, uint32_t(ctx.lr), ctx.r31.u64, ctx.r3.u32, ctx.r4.u64);
})

// Begins the fighting of an actor.
//   In:  r3 actor; r4 state (36 to 43)
//   Out: r3 = 1
// (name from the game's own list of behaviors: "fight")
H3_REPLACE_STORES(82533350, behavior_fight_begin, {
    constexpr uint32_t kRealFifth = 0x8203385C;  // 0.2
    if (ppc::FlushModeOn())
        return std::nullopt;
    uint32_t handle = ctx.r3.u32, record = ctx.r4.u32, sp = ctx.r1.u32, frame = sp - 96;
    StoreOverlay memory(stores);
    memory.Store32(sp - 8, uint32_t(ctx.lr));
    memory.Store32(frame, sp);
    // A fifth of a second in ticks, plus a half to round to the nearest
    uint32_t time = TlsArray(ctx, kTlsGameTime);
    uint32_t actor = memory.Load32(TlsArray(ctx, kTlsActors) + 68) + (handle & 0xFFFF) * 2700;
    memory.Store8(record + 40, 0);
    memory.Store8(record + 42, 1);
    int64_t ticks = int16_t(memory.Load16(time + 4));
    cseries::StoreRegister(memory, frame + 80, uint64_t(ticks));
    // (The original goes through the stack to turn numbers into others; so do we)
    double scaled = Single(Single(double(ticks)) * double(objects::LoadFloat(kRealFifth)) + double(objects::LoadFloat(kRealHalf)));
    if (std::isnan(scaled))
        return std::nullopt;
    memory.Store32(frame + 80, uint32_t(ppc::Fctiwz(scaled)));
    memory.Store16(record + 38, uint16_t(memory.Load32(frame + 80)));
    // Remember how it is now: does it crouch, and does it see its target?
    memory.Store8(record + 41, uint8_t(((~memory.Load32(actor + 1720)) >> 2) & 1));
    memory.Store8(record + 43, uint8_t(((~memory.Load32(actor + 816)) >> 14) & 1));
    if (!EngageDelayRoll(memory, ctx, frame, 0x825333F4, ctx.r31.u64, handle, ctx.r4.u64))
        return std::nullopt;
    return 1u;
})

namespace
{
    constexpr uint32_t kTlsPropTargets = 360;  // 256-byte prop target records (+116 the reference's state)
    constexpr uint32_t kEngageCount = 216;     // actor_get_engage_properties 820BF098: +216 / +220, 40 bytes
    constexpr uint32_t kEngageBytes = 40;
    constexpr uint32_t kRealZero = 0x8202251C;  // 0.0
    constexpr uint32_t kRealPointEight = 0x82022510;  // 0.8
    constexpr uint32_t kRealTen = 0x82022850;  // 10.0

    // What is known about the enemy: the actor's own memory of it, or else what all actors know. (The code of
    // prop_reference_get_target_record)
    uint32_t TargetRecord(const StoreOverlay& memory, const PPCContext& ctx, uint32_t reference)
    {
        // Does the actor follow the target closely ("tracking")? Then there is a record about it
        uint32_t target = memory.Load32(reference + 20);
        if (target != 0xFFFFFFFF)
            return memory.Load32(TlsArray(ctx, kTlsPropTargets) + kElements) + ((target << 8) & 0x00FFFF00) + 4;
        // Else what its whole group knows
        return Element(memory, TlsArray(ctx, kTlsProps), memory.Load32(reference + 12), 196) + 84;
    }

    // The part of that memory that says what the enemy is doing, or 0
    uint64_t TargetState(const StoreOverlay& memory, const PPCContext& ctx, uint32_t reference)
    {
        // Only if the actor follows the target closely ("tracking"); 256 bytes for each
        uint32_t target = memory.Load32(reference + 20);
        if (target == 0xFFFFFFFF)
            return 0;
        uint64_t record = uint64_t(memory.Load32(TlsArray(ctx, kTlsPropTargets) + kElements)) + ((target << 8) & 0x00FFFF00);
        if (uint32_t(record) == 0)
            return 0;
        return record + 116;
    }
}

// Whether an actor takes cover because its enemy is frightening.
//   In:  r3 actor; r4 the state of the cover behavior {+12 and +13 how, +16 which impulse it comes from}
//   Out: r3 = 66 (self_preservation, which leads to cover), or NONE
// (name from the game's own list of behaviors: "scary_target_cover")
H3_REPLACE_STORES(820C3950, impulse_scary_target_cover, {
    if (ppc::FlushModeOn())
        return std::nullopt;
    StoreOverlay memory(stores);
    uint32_t sp = ctx.r1.u32, frame = sp - 128, out = ctx.r4.u32;
    SaveGprLr(memory, ctx, 28);
    memory.Store32(frame, sp);
    uint32_t actor = Element(memory, TlsArray(ctx, kTlsActors), ctx.r3.u32, 2700);
    // It has gone berserk (+834)
    if (memory.Load8(actor + 834) != 0)
        return 0xFFFFFFFFu;
    uint32_t handle = memory.Load32(actor + 1196);
    if (handle == 0xFFFFFFFF)
        return 0xFFFFFFFFu;
    uint32_t reference = Element(memory, TlsArray(ctx, kTlsPropRefs), handle, 60);
    // It has to follow its target closely, and to be rather sure
    uint32_t record = TargetRecord(memory, ctx, reference);
    uint32_t state = uint32_t(TargetState(memory, ctx, reference));
    if (state == 0)
        return 0xFFFFFFFFu;
    if (Real(memory, state + 64) < Real(memory, kRealPointEight))
        return 0xFFFFFFFFu;
    // A target in a vehicle has to be near
    if (memory.Load32(record + 68) != 0xFFFFFFFF && !(Real(memory, reference + 52) < Real(memory, kRealTen)))
        return 0xFFFFFFFFu;
    std::optional<uint32_t> properties =
        PropertiesCall(memory, ctx, frame, 0x820C3A2C, 0xFFFFFFFF8202251Cull, ctx.r3.u32, kCoverCount, kCoverBytes);
    if (!properties)
        return std::nullopt;
    if (*properties == 0)
        return 0xFFFFFFFFu;
    // Is the enemy as frightening as the character says?
    float threshold = Real(memory, *properties + 68);
    if (!(threshold > Real(memory, kRealZero)))
        return 0xFFFFFFFFu;
    if (Real(memory, state + 68) < threshold)
        return 0xFFFFFFFFu;
    memory.Store8(out + 12, 4);
    memory.Store8(out + 13, 8);
    // Note why: because of this impulse, number 78
    memory.Store16(out + 16, behaviors::kScaryTargetCover);
    return behaviors::kSelfPreservation;
})

// Decides whether an actor crouches in a fight, by how much danger there is.
//   In:  r3 actor
//   Out: r3 = NONE
// (name from the game's own list of behaviors: "danger crouch impulse")
H3_REPLACE_STORES(820C4DA0, impulse_danger_crouch, {
    if (ppc::FlushModeOn())
        return std::nullopt;
    StoreOverlay memory(stores);
    // What the original leaves on the stack
    uint32_t sp = ctx.r1.u32, frame = sp - 96;
    memory.Store32(sp - 8, uint32_t(ctx.lr));
    cseries::StoreRegister(memory, sp - 16, ctx.r31.u64);
    memory.Store32(frame, sp);
    // The actor's data, kept as a whole 64-bit register, because the next function leaves that on the stack
    uint64_t actorRegister = uint64_t(memory.Load32(TlsArray(ctx, kTlsActors) + kElements)) + uint64_t(ctx.r3.u32 & 0xFFFF) * 2700;
    uint32_t actor = uint32_t(actorRegister);
    // Look in its character's definition for how it fights. Without that there is nothing to decide
    std::optional<uint32_t> properties =
        PropertiesCall(memory, ctx, frame, 0x820C4DD0, actorRegister, ctx.r3.u32, kEngageCount, kEngageBytes);
    if (!properties)
        return std::nullopt;
    if (*properties == 0)
        return 0xFFFFFFFFu;
    // The flags as they are now, and how much danger there is
    uint32_t flags = memory.Load32(actor + 1720);
    float value = Real(memory, actor + 1432);
    uint8_t set;
    // It begins at one number and stops at a lower one: so it doesn't change all the time
    if ((flags & 4) == 0)
        set = value > Real(memory, *properties + 12) ? 1 : 0;
    else
        set = value < Real(memory, *properties + 16) ? 0 : 1;
    memory.Store8(actor + 1628, set);
    memory.Store8(actor + 1629, set);
    if (set == 0)
        return 0xFFFFFFFFu;
    // Its character says whether it can also walk like that
    uint32_t character = memory.Load32(actor + 92);
    uint32_t movement = 0;
    for (uint32_t steps = 0; character != 0xFFFFFFFF; steps++)
    {
        if (steps > kMaxChain)
            return std::nullopt;
        uint32_t definition = Tag(memory, character);
        if (int32_t(memory.Load32(definition + 168)) > 0)
        {
            movement = memory.Load32(definition + 172);
            break;
        }
        character = memory.Load32(definition + 16);
    }
    // Can't be right: let the original function handle it
    if (movement == 0)
        return std::nullopt;  // the original reads its word at address 0
    if ((memory.Load32(movement) & 1) == 0)
        memory.Store8(actor + 1621, 1);
    return 0xFFFFFFFFu;
})

// Lets an actor leave its cover after a while when its target isn't seen any more.
//   In:  r3 actor {+835 flags: 1 is in cover, 2 the time runs, +842 how much is left, in ticks}
//   Out: r3 is what the original leaves there
// (name unconfirmed)
H3_REPLACE_STORES(82503A60, actor_cover_timer_update, {
    if (ppc::FlushModeOn())
        return std::nullopt;
    constexpr uint32_t kRealTwo = 0x820242D8;  // 2.0
    StoreOverlay memory(stores);
    uint32_t sp = ctx.r1.u32, frame = sp - 128, handle = ctx.r3.u32;
    SaveGprLr(memory, ctx, 29);
    memory.Store32(frame, sp);
    uint64_t actorRegister = uint64_t(memory.Load32(TlsArray(ctx, kTlsActors) + kElements)) + uint64_t(handle & 0xFFFF) * 2700;
    uint32_t actor = uint32_t(actorRegister);
    uint32_t flags = uint32_t(int32_t(int8_t(memory.Load8(actor + 835))));
    // It isn't in cover
    if ((flags & 1) == 0)
        return handle;
    // The time runs already: count down, and at the end clear both flags
    if ((flags & 2) != 0)
    {
        // One tick less
        int16_t left = int16_t(memory.Load16(actor + 842) - 1);
        memory.Store16(actor + 842, uint16_t(left));
        // There is some time left
        if (left > 0)
            return handle;
        // It is over: no time any more, and both flags off (the lowest two bits)
        memory.Store16(actor + 842, 0xFFFF);
        uint32_t byte = uint32_t(int32_t(int8_t(memory.Load8(actor + 835)))) & 0xFFFFFFFE;
        memory.Store8(actor + 835, uint8_t(byte));
        byte = uint32_t(int32_t(int8_t(uint8_t(byte)))) & 0xFFFFFFFD;
        memory.Store8(actor + 835, uint8_t(byte));
        return handle;
    }
    uint32_t result = handle;
    // Does it still know well enough where its target is? Then the time doesn't begin
    if (memory.Load32(actor + 1196) != 0xFFFFFFFF)
    {
        memory.Store32(frame - 8, 0x82503AE8);
        memory.Store32(frame - 96, frame);
        // How well does it know? Without knowing anything: 0
        uint32_t level = 0;
        uint32_t reference = Element(memory, TlsArray(ctx, kTlsPropRefs), memory.Load32(actor + 1196), 60);
        uint32_t state = uint32_t(TargetState(memory, ctx, reference));
        if (state != 0)
            level = memory.Load16(state + 2);
        result = level;
        // Below 7 it isn't sure enough
        if (int16_t(level) < 7)
            return result;
    }
    // Nor while it stands in its place
    if (memory.Load8(actor + 1836) != 0 && memory.Load16(actor + 1828) == 1)
        return result;
    std::optional<uint32_t> properties =
        PropertiesCall(memory, ctx, frame, 0x82503B28, actorRegister, handle, kCoverCount, kCoverBytes);
    if (!properties)
        return std::nullopt;
    // 2 seconds, unless the character says something else
    uint32_t delayAt = kRealTwo;
    if (*properties != 0 && Real(memory, *properties + 48) > Real(memory, kRealZero))
        delayAt = *properties + 48;
    double delay = double(Real(memory, delayAt));
    // Seconds times ticks per second, plus a half to round to the nearest
    int64_t ticks = int16_t(memory.Load16(TlsArray(ctx, kTlsGameTime) + 4));
    memory.Store8(actor + 835, uint8_t(flags | 2));
    memory.Store32(frame + 80, uint32_t(uint64_t(ticks) >> 32));
    memory.Store32(frame + 84, uint32_t(uint64_t(ticks)));
    // The half is added because the next step cuts off what is behind the point
    double scaled = Single(Single(double(ticks)) * delay + double(Real(memory, kRealHalf)));
    int32_t value = ppc::Fctiwz(scaled);
    memory.Store32(frame + 80, uint32_t(value));
    memory.Store16(actor + 842, uint16_t(uint32_t(value)));
    return *properties;
})
