// Going through squads and their actors, and changing single settings of an actor.
//
// A squad is a group of actors that the level's builder made (176 bytes each); an actor has 2700 bytes. Squads that belong
// together form a list: +168 is the next one. A squad's actors do as well: the first one is at the squad's +108, the next
// one at the actor's +28. A "cell" (10 bytes) here is one of the parts of a level's fight, called objective.
//
// These versions keep what they want to change in "stores", and it is written at the end.
// H3Native/README.md explains how to read these functions; names are guesses.

#include "cseries/store_overlay.h"
#include "game/game_state_layout.h"
#include "guest_call.h"
#include "objects/object_reads.h"
#include "replace.h"
#include "types/motor_names.h"

#include <cstdint>
#include <optional>

PPC_EXTERN_FUNC(sub_820AE510);  // actor_get_current_weapon
PPC_EXTERN_FUNC(sub_820C0430);  // character_get_weapon_properties

namespace
{
    namespace objects = h3::native::objects;
    namespace tls = h3::native::game::tls;
    using h3::native::GuestStores;
    using h3::native::Run;
    using h3::native::cseries::StoreOverlay;
    using objects::kNone;
    using objects::Load16;
    using objects::Load32;
    using objects::Load8;
    using objects::LoadS16;

    constexpr uint32_t kActorBytes = 2700;
    constexpr uint32_t kActorUnit = 20;       // object datum
    constexpr uint32_t kActorCharacter = 92;  // 'char' datum
    constexpr uint32_t kSquadBytes = 176;
    constexpr uint32_t kSquadNext = 168;      // u16, 0xFFFF at the end

    // A longer list can't be right (it may go round in a circle): then the original function handles it
    constexpr uint32_t kMaxChain = 4096;

    // The lower half of a handle is the number
    uint32_t Actor(const PPCContext& ctx, uint32_t actor) { return objects::DataArrayElement(ctx, tls::kActors, actor, kActorBytes); }
    // The lower half of a handle is the number
    uint32_t Squad(const PPCContext& ctx, uint32_t squad) { return objects::DataArrayElement(ctx, tls::kSquads, squad, kSquadBytes); }

    void Watch(GuestStores& stores, Run run, uint32_t address, uint32_t size)
    {
        if (run == Run::Check && address >= 0x10000)
            stores.Watch(address, size);
    }

    // The character's weapon properties for the actor's weapon (sub_820AE510 then sub_820C0430 with the actor's +92
    // character and the weapon object's definition, as the originals call them): NONE when the actor has no weapon
    // (the originals' r3 then), else the properties' guest address or 0.
    uint32_t ActorWeaponProperties(PPCContext& ctx, uint8_t* base, uint32_t actorIndex)
    {
        // What does it hold?
        uint32_t weapon = h3::native::Call(ctx, base, sub_820AE510, actorIndex);
        if (weapon == kNone)
            return kNone;
        uint32_t actor = Actor(ctx, actorIndex);
        // A character's definition says for each weapon how it uses it
        uint32_t definition = Load32(objects::ObjectData(ctx, weapon));
        return h3::native::Call(ctx, base, sub_820C0430, Load32(actor + kActorCharacter), definition);
    }
}

// Goes on to the next squad that has one of several tasks.
//   In:  r3 cursor {+0 this one, +2 next one, +4 task, +6 a flag, +8 more tasks, one bit each}
//   Out: r3 = address of the squad, or 0 at the end
// (name unconfirmed)
H3_REPLACE_STORES(820AA268, squad_iterator_next, {
    uint32_t iterator = ctx.r3.u32;
    uint32_t next = Load16(iterator + 2);
    Watch(stores, run, iterator, 4);
    // The overlay lets us read back what we have just stored
    StoreOverlay memory(stores);
    // Unless one is found
    memory.Store16(iterator, 0xFFFF);
    if (next == 0xFFFF)
        return 0;
    int32_t wanted = LoadS16(iterator + 4);
    bool always98 = Load8(iterator + 6) != 0;
    for (uint32_t steps = 0;; steps++)
    {
        if (steps > kMaxChain)
            return std::nullopt;
        uint32_t squad = Squad(ctx, next);
        // Which task does it have? A squad that is about to change has two
        int32_t value = LoadS16(squad + 98);
        if (!always98 && Load8(squad + 170) != 0)
            value = LoadS16(squad + 102);
        // Is it the one wanted, or one of the others? ">> 5" picks the word (32 bits in each), & 31 the bit
        bool match = value == wanted;
        if (!match && value != -1)
        {
            uint32_t word = memory.Load32(iterator + uint32_t(((value >> 5) + 2) * 4));
            match = (word & (1u << (uint32_t(value) & 31))) != 0;
        }
        // On to the next one
        uint32_t following = Load16(squad + kSquadNext);
        // This one fits: remember it and the one after it
        if (match)
        {
            memory.Store16(iterator, uint16_t(next));
            memory.Store16(iterator + 2, uint16_t(following));
            return squad;
        }
        memory.Store16(iterator + 2, uint16_t(following));
        next = following;
        if (next == 0xFFFF)
            return 0;
    }
})

namespace
{
    // On to the next squad with a certain value. (The code of squad_iterator_next_with_value.) No value for a
    // list that is too long
    std::optional<uint32_t> SquadIteratorNextWithValue(StoreOverlay& memory, const PPCContext& ctx, uint32_t iterator)
    {
        uint32_t next = memory.Load32(iterator + 12);
        // Unless one is found
        memory.Store32(iterator + 8, kNone);
        if (next == kNone)
            return 0u;
        int32_t wanted = int16_t(memory.Load16(iterator + 18));
        for (uint32_t steps = 0;; steps++)
        {
            if (steps > kMaxChain)
                return std::nullopt;
            // The original notes each one it looks at
            uint32_t squad = Squad(ctx, next);
            memory.Store32(iterator + 8, next);
            uint32_t following = uint32_t(int32_t(int16_t(memory.Load16(squad + kSquadNext))));
            memory.Store32(iterator + 12, following);
            // Does it have this task?
            if (int16_t(memory.Load16(squad + 98)) == wanted)
                return squad;
            memory.Store32(iterator + 8, kNone);
            next = following;
            if (next == kNone)
                return 0u;
        }
    }
}

// Goes on to the next squad that has a task.
//   In:  r3 cursor {+8 this one, +12 next one, +18 task}
//   Out: r3 = address of the squad, or 0 at the end
// (name unconfirmed)
H3_REPLACE_STORES(82512088, squad_iterator_next_with_value, {
    StoreOverlay memory(stores);
    Watch(stores, run, ctx.r3.u32 + 8, 8);
    return SquadIteratorNextWithValue(memory, ctx, ctx.r3.u32);
})

// Takes a squad out of a list.
//   In:  r3 where the first one's number is; r4 squad
//   Out: r3 = 1, or 0 when it isn't in it
// (name unconfirmed)
H3_REPLACE_STORES(82510F20, squad_list_remove, {
    uint32_t link = ctx.r3.u32;
    int32_t wanted = int16_t(uint16_t(ctx.r4.u32));
    for (uint32_t steps = 0;; steps++)
    {
        if (steps > kMaxChain)
            return std::nullopt;
        // "link" is where the number of the next one stands
        uint32_t index = Load16(link);
        if (index == 0xFFFF)
            return 0;
        uint32_t squad = Squad(ctx, index);
        // Found: let the one before point to the next
        if (int32_t(int16_t(index)) == wanted)
        {
            Watch(stores, run, link, 2);
            stores.Store16(link, Load16(squad + kSquadNext));
            return 1;
        }
        link = squad + kSquadNext;
    }
})

// Notes that an actor crouches or stands still when it fires, if its kind does that with this weapon.
//   In:  r3 actor {+1628}
//   Out: r3 is what the original leaves there
// (name unconfirmed)
H3_REPLACE_STORES(820BF9A8, actor_update_steady_fire_flag, {
    uint32_t actorIndex = ctx.r3.u32;
    // How this kind of character uses the weapon that it holds
    uint32_t properties = ActorWeaponProperties(ctx, base, actorIndex);
    // It holds none, or there is nothing about it
    if (properties == kNone || properties == 0)
        return properties;
    // Flag 2: it does
    if (Load32(properties) & 2)
        stores.Store8(Actor(ctx, actorIndex) + 1628, 1);
    return properties;
})

// Lets an actor aim at its target and shoot as it likes.
//   In:  r3 actor
//   Out: r3 is what the original leaves there
// (name from the game's own list of behaviors: "vehicle_charge")
H3_REPLACE_STORES(82530508, behavior_vehicle_charge_act, {
    uint32_t actorIndex = ctx.r3.u32;
    uint32_t actor = Actor(ctx, actorIndex);
    // Where it aims (kind 4 with a 2: at its target), and that it may shoot
    stores.Store16(actor + 1512, 4);
    stores.Store32(actor + 1516, 2);
    stores.Store8(actor + 1567, 1);
    stores.Store8(actor + 1636, 1);
    // Some characters don't shoot in short bursts with this weapon
    uint32_t properties = ActorWeaponProperties(ctx, base, actorIndex);
    if (properties == kNone || properties == 0)
        return properties;
    // (bit 0 of the weapon's properties turns that off)
    stores.Store8(actor + 1636, uint8_t(~Load32(properties) & 1));
    return properties;
})

// Keeps a flood creature that sneaks from jumping aside while it stands still, and lets it wait a bit longer.
//   In:  r3 actor {+2054 the counter}
//   Out: r3 = NONE
// (name from the game's own list of behaviors: "stealth_active_camo_control")
H3_REPLACE_STORES(82571FC0, impulse_stealth_active_camo_control, {
    constexpr uint32_t kEvasionImpulse = 0x8272D6A0;  // where the description of evasion_impulse is (entry 70 of the table)
    constexpr uint32_t kNoBehavior = 0x8272DFB4;  // "no behavior"
    uint32_t actor = Actor(ctx, ctx.r3.u32);
    uint32_t unit = objects::ObjectData(ctx, Load32(actor + kActorUnit));
    // Is it on the ground, and not on a wall? Then the evasion impulse is off for now
    if (Load32(unit + uint32_t(int32_t(LoadS16(unit + 358)))) == h3::native::motor_states::kGround)
    {
        uint32_t target = Load32(kEvasionImpulse) + 8;
        Watch(stores, run, target, 4);
        stores.Store32(target, Load32(kNoBehavior));
    }
    int32_t timer = LoadS16(actor + 2054);
    // From 1 to 9 go to 11 to 19
    if (timer > 0 && timer < 10)
        stores.Store16(actor + 2054, uint16_t(timer + 10));
    return kNone;
})

// Sets or clears a flag of an actor. It can't be set for one who drives certain vehicles.
//   In:  r3 actor {+2616 flags}; r4 1 set, 0 clear
//   Out: r3 as it came
// (name unconfirmed)
H3_REPLACE_STORES(82504C30, actor_set_flag_2616_bit_11, {
    uint32_t actor = Actor(ctx, ctx.r3.u32);
    bool set = (ctx.r4.u32 & 0xFF) != 0;
    if (set && Load8(actor + 825) == 0)
    {
        // Is it in a vehicle that forbids it?
        uint32_t object = Load32(actor + 904);
        if (object != kNone && Load8(objects::ObjectData(ctx, object) + 1099) != 0)
            return ctx.r3.u32;
    }
    uint32_t flags = Load32(actor + 2616);
    stores.Store32(actor + 2616, set ? (flags | 0x800) : (flags & ~0x800u));
    return ctx.r3.u32;
})

namespace
{
    constexpr uint32_t kSquadCells = 368;      // TLS 368: a data array of 10-byte elements (s16 +4: a squad list)
    constexpr uint32_t kSquadFirstActor = 108; // squad: the first actor (NONE: none)
    constexpr uint32_t kActorNextInSquad = 28; // actor: the next actor in the squad
}

// Begins to go through all actors that work on one task of an AI objective (or on a part of that task).
//   In:  r3 objective; r4 task; r5 cursor {+0 this one, +4 next one, +8 squad, +12 next squad, +16 and +18 what is
//        wanted,
//        +20 at the end}
//   Out: r3 is what the original leaves there
// (name unconfirmed)
H3_REPLACE_STORES(820AA188, ai_task_actor_iterator_new, {
    uint32_t iterator = ctx.r5.u32, sp = ctx.r1.u32;
    StoreOverlay memory(stores);
    // What the original function leaves on the stack
    memory.Store32(sp - 8, uint32_t(ctx.lr));
    memory.Store32(sp - 24, uint32_t(ctx.r30.u64 >> 32));
    memory.Store32(sp - 20, ctx.r30.u32);
    memory.Store32(sp - 16, uint32_t(ctx.r31.u64 >> 32));
    memory.Store32(sp - 12, ctx.r31.u32);
    memory.Store32(sp - 112, sp);
    memory.Store8(iterator + 20, 0);
    uint32_t tls = memory.Load32(ctx.r13.u32);
    // The AI is off: nothing to go through
    if (memory.Load8(memory.Load32(tls + tls::kAiGlobals) + 1) == 0)
    {
        memory.Store8(iterator + 20, 1);
        return ctx.r3.u32;
    }
    memory.Store16(iterator + 16, uint16_t(ctx.r3.u32));
    memory.Store16(iterator + 18, uint16_t(ctx.r4.u32));
    memory.Store32(iterator + 0, kNone);
    memory.Store32(iterator + 8, kNone);
    // The objective knows its first squad
    uint32_t cell = memory.Load32(memory.Load32(tls + kSquadCells) + 68) + (ctx.r3.u32 & 0xFFFF) * 10;
    memory.Store32(iterator + 12, uint32_t(int32_t(int16_t(memory.Load16(cell + 4)))));
    std::optional<uint32_t> squad = SquadIteratorNextWithValue(memory, ctx, iterator);
    if (!squad)
        return std::nullopt;
    if (*squad == 0)
    {
        memory.Store8(iterator + 20, 1);
        return 0u;
    }
    // And the squad its first actor
    memory.Store32(iterator + 4, memory.Load32(Squad(ctx, memory.Load32(iterator + 8)) + kSquadFirstActor));
    return *squad;
})

// Goes on to the next actor.
//   In:  r3 cursor from ai_task_actor_iterator_new
//   Out: r3 = address of the actor, or 0 at the end
// (name unconfirmed)
H3_REPLACE_STORES(820AA338, ai_task_actor_iterator_next, {
    uint32_t iterator = ctx.r3.u32, sp = ctx.r1.u32;
    StoreOverlay memory(stores);
    // What the original function leaves on the stack
    memory.Store32(sp - 8, uint32_t(ctx.lr));
    memory.Store32(sp - 96, sp);
    // At the end
    if (memory.Load8(iterator + 20) != 0)
    {
        memory.Store32(iterator + 0, kNone);
        return 0u;
    }
    for (uint32_t steps = 0;; steps++)
    {
        if (steps > kMaxChain)
            return std::nullopt;
        uint32_t actorIndex = memory.Load32(iterator + 4);
        // The next one of this squad
        if (actorIndex != kNone)
        {
            memory.Store32(iterator + 0, actorIndex);
            uint32_t actor = Actor(ctx, actorIndex);
            memory.Store32(iterator + 4, memory.Load32(actor + kActorNextInSquad));
            if (actor != 0)
                return actor;
            continue;
        }
        // No more actors in it: on to the next squad
        std::optional<uint32_t> squad = SquadIteratorNextWithValue(memory, ctx, iterator);
        if (!squad)
            return std::nullopt;
        if (*squad == 0)
        {
            memory.Store8(iterator + 20, 1);
            memory.Store32(iterator + 0, kNone);
            return 0u;
        }
        memory.Store32(iterator + 4, memory.Load32(Squad(ctx, memory.Load32(iterator + 8)) + kSquadFirstActor));
    }
})
