// AI state writers and squad iterators (docs/ROADMAP.md 6.4 simulation,
// next to the objects subsystem): small functions that update an actor's
// element in the actors data array (TLS 92, 2700 bytes) and iterators
// over the squads data array (TLS 132, 176 bytes: +98 / +102 s16 values
// the iterators filter on, +168 u16 next squad in a list, +170 byte),
// decompiled as H3_REPLACE_STORES (replace.h). The game state is read in
// guest memory the way the originals read it (by index, no salt check)
// and every store is recorded. 82512088 is also a function
// (SquadIteratorNextWithValue) for the squad-cell actor iterators
// (820AA188 / 820AA338), which call it. The only recompiled callees,
// actor_get_weapon (sub_820AE510) and character_get_weapon_properties
// (sub_820C0430, native), are pure. Names are guesses ("name
// unconfirmed").

#include "cseries/store_overlay.h"
#include "game/game_state_layout.h"
#include "guest_call.h"
#include "objects/object_reads.h"
#include "replace.h"

#include <cstdint>
#include <optional>

PPC_EXTERN_FUNC(sub_820AE510);  // actor_get_weapon (recompiled, pure)
PPC_EXTERN_FUNC(sub_820C0430);  // character_get_weapon_properties (native, pure)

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

    // Longest squad list followed; past it the original runs (a stale
    // snapshot can hold a cycle).
    constexpr uint32_t kMaxChain = 4096;

    uint32_t Actor(const PPCContext& ctx, uint32_t actor) { return objects::DataArrayElement(ctx, tls::kActors, actor, kActorBytes); }
    uint32_t Squad(const PPCContext& ctx, uint32_t squad) { return objects::DataArrayElement(ctx, tls::kSquads, squad, kSquadBytes); }

    void Watch(GuestStores& stores, Run run, uint32_t address, uint32_t size)
    {
        if (run == Run::Check && address >= 0x10000)
            stores.Watch(address, size);
    }

    // The character's weapon properties for the actor's weapon (sub_820AE510
    // then sub_820C0430 with the actor's +92 character and the weapon
    // object's definition, as the originals call them): NONE when the
    // actor has no weapon (the originals' r3 then), else the properties'
    // guest address or 0.
    uint32_t ActorWeaponProperties(PPCContext& ctx, uint8_t* base, uint32_t actorIndex)
    {
        uint32_t weapon = h3::native::Call(ctx, base, sub_820AE510, actorIndex);
        if (weapon == kNone)
            return kNone;
        uint32_t actor = Actor(ctx, actorIndex);
        uint32_t definition = Load32(objects::ObjectData(ctx, weapon));
        return h3::native::Call(ctx, base, sub_820C0430, Load32(actor + kActorCharacter), definition);
    }
}

// squad_iterator_next(r3 iterator) -> the next squad's element, or 0 at
// the end. The iterator: +0 (u16) the squad found (0xFFFF until one is),
// +2 (u16) the next squad of the list, +4 s16 value, +6 byte, +8 a bit
// set. A squad matches when its value (s16 +98; s16 +102 instead when
// iterator +6 is 0 and the squad's byte +170 isn't) is the iterator's +4
// value, or isn't NONE and has its bit set in the bit set (word (value >>
// 5) + 2 of the iterator). +2 follows the squads' u16 +168 (name
// unconfirmed).
H3_REPLACE_STORES(820AA268, squad_iterator_next, {
    uint32_t iterator = ctx.r3.u32;
    uint32_t next = Load16(iterator + 2);
    Watch(stores, run, iterator, 4);
    // Through an overlay: a value of -64..-33 reads its bit word at +0.
    StoreOverlay memory(stores);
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
        int32_t value = LoadS16(squad + 98);
        if (!always98 && Load8(squad + 170) != 0)
            value = LoadS16(squad + 102);
        bool match = value == wanted;
        if (!match && value != -1)
        {
            uint32_t word = memory.Load32(iterator + uint32_t(((value >> 5) + 2) * 4));
            match = (word & (1u << (uint32_t(value) & 31))) != 0;
        }
        uint32_t following = Load16(squad + kSquadNext);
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
    // 82512088 squad_iterator_next_with_value(iterator) through memory
    // (callers store into the iterator first). Frameless; nullopt for a
    // chain past kMaxChain.
    std::optional<uint32_t> SquadIteratorNextWithValue(StoreOverlay& memory, const PPCContext& ctx, uint32_t iterator)
    {
        uint32_t next = memory.Load32(iterator + 12);
        memory.Store32(iterator + 8, kNone);
        if (next == kNone)
            return 0u;
        int32_t wanted = int16_t(memory.Load16(iterator + 18));
        for (uint32_t steps = 0;; steps++)
        {
            if (steps > kMaxChain)
                return std::nullopt;
            uint32_t squad = Squad(ctx, next);
            memory.Store32(iterator + 8, next);
            uint32_t following = uint32_t(int32_t(int16_t(memory.Load16(squad + kSquadNext))));
            memory.Store32(iterator + 12, following);
            if (int16_t(memory.Load16(squad + 98)) == wanted)
                return squad;
            memory.Store32(iterator + 8, kNone);
            next = following;
            if (next == kNone)
                return 0u;
        }
    }
}

// squad_iterator_next_with_value(r3 iterator) -> the next squad whose s16
// +98 is the iterator's s16 +18, or 0 at the end. The iterator: +8 the
// squad found (NONE until one is; stored as each squad is looked at), +12
// the next squad (the squads' s16 +168, sign-extended) (name unconfirmed).
H3_REPLACE_STORES(82512088, squad_iterator_next_with_value, {
    StoreOverlay memory(stores);
    Watch(stores, run, ctx.r3.u32 + 8, 8);
    return SquadIteratorNextWithValue(memory, ctx, ctx.r3.u32);
})

// squad_list_remove(r3 u16 *link, r4 s16 squad) -> 1 when the squad was
// in the list starting at *link (linked by the squads' u16 +168) and was
// unlinked (the link that pointed at it = its +168), else 0 (name
// unconfirmed).
H3_REPLACE_STORES(82510F20, squad_list_remove, {
    uint32_t link = ctx.r3.u32;
    int32_t wanted = int16_t(uint16_t(ctx.r4.u32));
    for (uint32_t steps = 0;; steps++)
    {
        if (steps > kMaxChain)
            return std::nullopt;
        uint32_t index = Load16(link);
        if (index == 0xFFFF)
            return 0;
        uint32_t squad = Squad(ctx, index);
        if (int32_t(int16_t(index)) == wanted)
        {
            Watch(stores, run, link, 2);
            stores.Store16(link, Load16(squad + kSquadNext));
            return 1;
        }
        link = squad + kSquadNext;
    }
})

// actor_update_weapon_flag_1628(r3 actor): byte +1628 = 1 when the
// character's properties for the actor's weapon have bit 1 set (left as
// it is otherwise). r3: NONE without a weapon, else the properties (name
// unconfirmed).
H3_REPLACE_STORES(820BF9A8, actor_update_weapon_flag_1628, {
    uint32_t actorIndex = ctx.r3.u32;
    uint32_t properties = ActorWeaponProperties(ctx, base, actorIndex);
    if (properties == kNone || properties == 0)
        return properties;
    if (Load32(properties) & 2)
        stores.Store8(Actor(ctx, actorIndex) + 1628, 1);
    return properties;
})

// actor_reset_firing_state(r3 actor): u16 +1512 = 4, +1516 = 2, bytes
// +1567 = 1 and +1636 = 1; then +1636 = 0 when the character's
// properties for the actor's weapon have bit 0 set. r3 as
// actor_update_weapon_flag_1628's (name unconfirmed).
H3_REPLACE_STORES(82530508, actor_reset_firing_state, {
    uint32_t actorIndex = ctx.r3.u32;
    uint32_t actor = Actor(ctx, actorIndex);
    stores.Store16(actor + 1512, 4);
    stores.Store32(actor + 1516, 2);
    stores.Store8(actor + 1567, 1);
    stores.Store8(actor + 1636, 1);
    uint32_t properties = ActorWeaponProperties(ctx, base, actorIndex);
    if (properties == kNone || properties == 0)
        return properties;
    stores.Store8(actor + 1636, uint8_t(~Load32(properties) & 1));
    return properties;
})

// actor_bump_timer_2054(r3 actor) -> NONE. When the word at the actor's
// unit's data + s16 +358 is 0, copies the global word 0x8272DFB4 into +8
// of the structure the global 0x8272D6A0 points at; then a s16 +2054 in
// 1..9 goes up by 10 (name unconfirmed).
H3_REPLACE_STORES(82571FC0, actor_bump_timer_2054, {
    // lis -32141 = 0x82730000: - 11432 + 840 = 0x8272D6A0, - 8268 = 0x8272DFB4.
    constexpr uint32_t kGlobalPointer = 0x8272D6A0;
    constexpr uint32_t kGlobalValue = 0x8272DFB4;
    uint32_t actor = Actor(ctx, ctx.r3.u32);
    uint32_t unit = objects::ObjectData(ctx, Load32(actor + kActorUnit));
    if (Load32(unit + uint32_t(int32_t(LoadS16(unit + 358)))) == 0)
    {
        uint32_t target = Load32(kGlobalPointer) + 8;
        Watch(stores, run, target, 4);
        stores.Store32(target, Load32(kGlobalValue));
    }
    int32_t timer = LoadS16(actor + 2054);
    if (timer > 0 && timer < 10)
        stores.Store16(actor + 2054, uint16_t(timer + 10));
    return kNone;
})

// actor_set_flag_2616_bit_11(r3 actor, r4 u8 set): sets bit 11 of +2616
// when set (only when the actor's byte +825 is set, its +904 object is
// NONE, or that object's byte +1099 is 0), clears it when not (name
// unconfirmed).
H3_REPLACE_STORES(82504C30, actor_set_flag_2616_bit_11, {
    uint32_t actor = Actor(ctx, ctx.r3.u32);
    bool set = (ctx.r4.u32 & 0xFF) != 0;
    if (set && Load8(actor + 825) == 0)
    {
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

// squad_cell_actor_iterator_new(r3 cell, r4 value, r5 iterator) -> the first
// squad, 0 when none, or r3 as it came with AI off: LR, r30 / r31 at -24
// / -16 and the 112-byte frame recorded. Byte +20 = 0; AI on (TLS 112
// byte +1): u16 +16 / +18 = r3 / r4, +0 / +8 = NONE, +12 = the cell's
// (TLS 368, low half of r3) s16 +4, then 82512088 (frameless): a squad ->
// +4 = its first actor (+108); else byte +20 = 1 (name unconfirmed).
H3_REPLACE_STORES(820AA188, squad_cell_actor_iterator_new, {
    uint32_t iterator = ctx.r5.u32, sp = ctx.r1.u32;
    StoreOverlay memory(stores);
    memory.Store32(sp - 8, uint32_t(ctx.lr));
    memory.Store32(sp - 24, uint32_t(ctx.r30.u64 >> 32));
    memory.Store32(sp - 20, ctx.r30.u32);
    memory.Store32(sp - 16, uint32_t(ctx.r31.u64 >> 32));
    memory.Store32(sp - 12, ctx.r31.u32);
    memory.Store32(sp - 112, sp);
    memory.Store8(iterator + 20, 0);
    uint32_t tls = memory.Load32(ctx.r13.u32);
    if (memory.Load8(memory.Load32(tls + tls::kAiGlobals) + 1) == 0)
    {
        memory.Store8(iterator + 20, 1);
        return ctx.r3.u32;
    }
    memory.Store16(iterator + 16, uint16_t(ctx.r3.u32));
    memory.Store16(iterator + 18, uint16_t(ctx.r4.u32));
    memory.Store32(iterator + 0, kNone);
    memory.Store32(iterator + 8, kNone);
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
    memory.Store32(iterator + 4, memory.Load32(Squad(ctx, memory.Load32(iterator + 8)) + kSquadFirstActor));
    return *squad;
})

// squad_cell_actor_iterator_next(r3 iterator) -> the next actor, 0 at the end:
// LR and the 96-byte frame recorded. Byte +20 set -> +0 = NONE, 0. Else
// while +4 is NONE: 82512088 (frameless) for the next squad; none -> byte
// +20 = 1, +0 = NONE, 0; else +4 = its first actor (+108). Then +0 = +4,
// +4 = the actor's (TLS 92) +28, r3 = the actor (name unconfirmed).
H3_REPLACE_STORES(820AA338, squad_cell_actor_iterator_next, {
    uint32_t iterator = ctx.r3.u32, sp = ctx.r1.u32;
    StoreOverlay memory(stores);
    memory.Store32(sp - 8, uint32_t(ctx.lr));
    memory.Store32(sp - 96, sp);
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
        if (actorIndex != kNone)
        {
            memory.Store32(iterator + 0, actorIndex);
            uint32_t actor = Actor(ctx, actorIndex);
            memory.Store32(iterator + 4, memory.Load32(actor + kActorNextInSquad));
            if (actor != 0)
                return actor;
            continue;
        }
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
