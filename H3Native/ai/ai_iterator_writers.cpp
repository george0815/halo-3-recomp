// AI iterators and small actor writers (docs/ROADMAP.md 6.4 simulation,
// AI): the squad actor iterator (scenario_queries.cpp's
// ai_handle_get_actor inlines it), a pathfinding link iterator, an actor
// flag writer and a range / facing test, decompiled as H3_REPLACE_STORES
// (replace.h). The game state is read in guest memory the way the
// originals read it (by index, no salt check) and every store is
// recorded; reads that follow a store go through a StoreOverlay. None of
// them calls anything. Names are guesses ("name unconfirmed").

#include "cseries/store_overlay.h"
#include "game/game_state_layout.h"
#include "objects/object_reads.h"
#include "replace.h"

#include <cstdint>
#include <optional>

namespace
{
    namespace objects = h3::native::objects;
    namespace tls = h3::native::game::tls;
    using h3::native::cseries::StoreOverlay;
    using objects::kNone;
    using objects::Load32;
    using objects::Load8;
    using objects::LoadFloat;
    using objects::Single;

    constexpr uint32_t kActorBytes = 2700;
    constexpr uint32_t kActorNextInSquad = 28;  // actor datum
    constexpr uint32_t kActorFilterByte = 9;    // 8211AB80 skips actors with it 0 when asked
    constexpr uint32_t kSquadBytes = 176;
    constexpr uint32_t kSquadFirstActor = 108;
    constexpr uint32_t kAiGlobalsEnabled = 1;    // byte
    constexpr uint32_t kAiGlobalsFirstActor = 20;

    // The squad actor iterator: +0 squad (NONE: every actor), +4 the actor
    // returned (NONE until one is), +8 the next actor, +12 byte filter.
    constexpr uint32_t kIteratorSquad = 0;
    constexpr uint32_t kIteratorActor = 4;
    constexpr uint32_t kIteratorNext = 8;
    constexpr uint32_t kIteratorFilter = 12;

    // Longest actor chain followed; past it the original runs (a stale
    // snapshot can hold a cycle).
    constexpr uint32_t kMaxChain = 4096;
}

// squad_actor_iterator_new(r3 iterator, r4 squad or NONE, r5 byte filter)
// -> r3 as it came: nothing when AI is off (ai globals byte +1 is 0);
// else +0 = squad, +12 = filter, +4 = NONE, +8 = the first actor: the AI
// globals' +20 for NONE, else the squad's +108 (squads TLS 132, 176
// bytes) (name unconfirmed).
H3_REPLACE_STORES(8211AB20, squad_actor_iterator_new, {
    uint32_t iterator = ctx.r3.u32, squad = ctx.r4.u32;
    uint32_t globals = objects::TlsSlot(ctx, tls::kAiGlobals);
    if (Load8(globals + kAiGlobalsEnabled) == 0)
        return ctx.r3.u32;
    // The first actor is read after the other stores (an overlay, in case
    // the iterator aliases it).
    StoreOverlay memory(stores);
    memory.Store32(iterator + kIteratorSquad, squad);
    memory.Store8(iterator + kIteratorFilter, uint8_t(ctx.r5.u32));
    memory.Store32(iterator + kIteratorActor, kNone);
    uint32_t first = squad == kNone
        ? globals + kAiGlobalsFirstActor
        : objects::DataArrayElement(ctx, tls::kSquads, squad, kSquadBytes) + kSquadFirstActor;
    memory.Store32(iterator + kIteratorNext, memory.Load32(first));
    return ctx.r3.u32;
})

// squad_actor_iterator_next(r3 iterator) -> the next actor's element, or
// 0 (AI off, or the end). Follows the actors' +28 next links: +4 = the
// actor, +8 = its next; with the filter byte (+12) set, actors whose
// byte +9 is 0 are passed over (+4 = NONE again) (name unconfirmed).
H3_REPLACE_STORES(8211AB80, squad_actor_iterator_next, {
    uint32_t iterator = ctx.r3.u32;
    if (Load8(objects::TlsSlot(ctx, tls::kAiGlobals) + kAiGlobalsEnabled) == 0)
        return 0u;
    StoreOverlay memory(stores);
    if (memory.Load32(iterator + kIteratorNext) == kNone)
        return 0u;
    uint8_t filter = memory.Load8(iterator + kIteratorFilter);
    for (uint32_t steps = 0;; steps++)
    {
        if (steps > kMaxChain)
            return std::nullopt;
        uint32_t next = memory.Load32(iterator + kIteratorNext);
        memory.Store32(iterator + kIteratorActor, next);
        uint32_t actor = objects::DataArrayElement(ctx, tls::kActors, next, kActorBytes);
        memory.Store32(iterator + kIteratorNext, memory.Load32(actor + kActorNextInSquad));
        if (filter == 0 || memory.Load8(actor + kActorFilterByte) != 0)
            return actor;
        memory.Store32(iterator + kIteratorActor, kNone);
        if (memory.Load32(iterator + kIteratorNext) == kNone)
            return 0u;
    }
})

// actor_set_flags_1720_2616_bits_8_14(r3 actor, r4 u8 set) -> r3 as it
// came: bit 8 (0x100) of +1720 and bit 14 (0x4000) of +2616 set when r4's
// low byte is nonzero, cleared otherwise (`rlwinm 0,24,22` / `0,18,16`)
// (name unconfirmed).
H3_REPLACE_STORES(820BF208, actor_set_flags_1720_2616_bits_8_14, {
    uint32_t actor = objects::DataArrayElement(ctx, tls::kActors, ctx.r3.u32, kActorBytes);
    bool set = (ctx.r4.u32 & 0xFF) != 0;
    uint32_t flags = Load32(actor + 1720);
    stores.Store32(actor + 1720, set ? (flags | 0x100) : (flags & ~0x100u));
    flags = Load32(actor + 2616);
    stores.Store32(actor + 2616, set ? (flags | 0x4000) : (flags & ~0x4000u));
    return ctx.r3.u32;
})

// pathfinding_link_iterator_next(r3 iterator) -> the next link (16-byte
// entries at (iterator +20)'s +16), or 0. The iterator: +0 u16 the link
// returned, +2 u16 the link it started from, +4 u16 the next (0xFFFF at
// the end), +8 word the sector walked, +12 word out vertex, +16 byte out
// "forward", +24 s16 step count (incremented first; above 2000 -> 0). A
// link whose u16 +14 is the sector gives vertex u16 +0, forward 1 and
// next u16 +10; else vertex u16 +2, forward 0, next u16 +8; a next equal
// to +2 ends the walk (0xFFFF) (name unconfirmed: the sector / link
// layout of a pathfinding mesh).
H3_REPLACE_STORES(8211F818, pathfinding_link_iterator_next, {
    uint32_t iterator = ctx.r3.u32;
    StoreOverlay memory(stores);
    uint32_t result = 0;
    int32_t count = int16_t(uint16_t(memory.Load16(iterator + 24) + 1));
    uint16_t next = memory.Load16(iterator + 4);
    memory.Store16(iterator + 24, uint16_t(count));
    if (next != 0xFFFF)
    {
        uint32_t links = memory.Load32(iterator + 20);
        uint32_t sector = memory.Load32(iterator + 8);
        memory.Store16(iterator + 0, next);
        result = memory.Load32(links + 16) + uint32_t(next) * 16;
        bool forward = memory.Load16(result + 14) == sector;
        uint32_t vertex = memory.Load16(result + (forward ? 0 : 2));
        uint32_t following = memory.Load16(result + (forward ? 10 : 8));
        uint32_t start = memory.Load16(iterator + 2);
        memory.Store32(iterator + 12, vertex);
        memory.Store8(iterator + 16, forward ? 1 : 0);
        memory.Store16(iterator + 4, following == start ? uint16_t(0xFFFF) : uint16_t(following));
    }
    if (count > 2000)
        return 0u;
    return result;
})

// ai_point_near_or_facing(r3 point, r4 vector, r5 point, r6 vector, r7
// out distance squared) -> bool: *r7 = |r5 - r3|^2 (fsubs, then fmuls z,
// fmadds x, fmadds y, each rounded to single); true under 0.25
// (0x82033BC0); false at or above 16.0 (0x82022BA0) or NaN; else whether
// r4 . r6 (y, then z, then x) is above the real at 0x82A430D0 (a runtime
// global; NaN false) (name unconfirmed).
H3_REPLACE_STORES(82113D78, ai_point_near_or_facing, {
    constexpr uint32_t kRealNear = 0x82033BC0;    // lis -32253 (0x82030000) + 15296: 0.25
    constexpr uint32_t kRealFar = 0x82022BA0;     // lis -32254 (0x82020000) + 11168: 16.0
    constexpr uint32_t kRealFacing = 0x82A430D0;  // lis -32092 (0x82A40000) + 12496
    uint32_t a = ctx.r3.u32, u = ctx.r4.u32, b = ctx.r5.u32, v = ctx.r6.u32;
    double dx = Single(double(LoadFloat(b)) - double(LoadFloat(a)));
    double dz = Single(double(LoadFloat(b + 8)) - double(LoadFloat(a + 8)));
    double dy = Single(double(LoadFloat(b + 4)) - double(LoadFloat(a + 4)));
    double zz = Single(dz * dz);
    double sum = Single(dx * dx + zz);
    sum = Single(dy * dy + sum);
    stores.Store32(ctx.r7.u32, objects::SingleBits(sum));
    if (sum < double(LoadFloat(kRealNear)))
        return 1u;
    if (!(sum < double(LoadFloat(kRealFar))))
        return 0u;  // bgelr: NaN too
    double dot = Single(double(LoadFloat(u + 4)) * double(LoadFloat(v + 4)));
    dot = Single(double(LoadFloat(u + 8)) * double(LoadFloat(v + 8)) + dot);
    dot = Single(double(LoadFloat(u)) * double(LoadFloat(v)) + dot);
    return dot > double(LoadFloat(kRealFacing)) ? 1u : 0u;  // blelr: NaN false
})

// actor_slot_iterator_next(r3 iterator) -> the next matching 16-byte slot
// or 0. Iterator: +0 actor handle, s16 +4 index (-1 before the first),
// s16 +6 key, byte +8 phase. Phase 0 walks the actor's (TLS 92, 2700
// bytes) four slots at +648, phase 1 the ten at +104 of its +108 record
// (TLS 160, 264 bytes; NONE -> 0). Each step stores index + 1 (0 from
// -1) to +4 (re-read); a slot matches when its s16 +0 isn't -1, its +8
// isn't NONE and its s16 +0 is the key. Phase 0 running out (or entered
// at index 4 or more) -> +4 = -1, +8 = 1 and phase 1 (the listing's
// branch back to the top). Phase 1 at index 10 or more -> 0 (name
// unconfirmed).
H3_REPLACE_STORES(820C82C0, actor_slot_iterator_next, {
    constexpr uint32_t kTlsActorsSlot = 92;
    constexpr uint32_t kTlsRecordsSlot = 160;
    uint32_t iterator = ctx.r3.u32;
    StoreOverlay memory(stores);
    auto index = [&] { return int32_t(int16_t(memory.Load16(iterator + 4))); };
    auto actorData = [&] {
        uint32_t actors = objects::Load32(objects::Load32(ctx.r13.u32) + kTlsActorsSlot);
        return memory.Load32(actors + 68) + (memory.Load32(iterator + 0) & 0xFFFF) * kActorBytes;
    };
    auto start = [&] {
        int32_t i = index();
        memory.Store16(iterator + 4, uint16_t(i == -1 ? 0 : i + 1));
    };
    auto matches = [&](uint32_t slot) {
        int32_t key = int16_t(memory.Load16(slot + 0));
        if (key == -1 || memory.Load32(slot + 8) == kNone)
            return false;
        return key == int32_t(int16_t(memory.Load16(iterator + 6)));
    };
    if (memory.Load8(iterator + 8) == 0)
    {
        if (index() < 4)
        {
            start();
            while (index() < 4)
            {
                int32_t i = index();
                uint32_t slot = actorData() + (uint32_t(i) << 4) + 648;
                if (matches(slot))
                    return slot;
                memory.Store16(iterator + 4, uint16_t(i + 1));
            }
        }
        memory.Store16(iterator + 4, 0xFFFF);
        memory.Store8(iterator + 8, 1);
    }
    if (index() >= 10)
        return 0u;
    uint32_t record = memory.Load32(actorData() + 108);
    if (record == kNone)
        return 0u;
    uint32_t records = objects::Load32(objects::Load32(ctx.r13.u32) + kTlsRecordsSlot);
    uint32_t base = memory.Load32(records + 68) + (record & 0xFFFF) * 264;
    start();
    while (index() < 10)
    {
        int32_t i = index();
        uint32_t slot = base + (uint32_t(i) << 4) + 104;
        if (matches(slot))
            return slot;
        memory.Store16(iterator + 4, uint16_t(i + 1));
    }
    return 0u;
})
