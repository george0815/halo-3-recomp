// Actor behavior state writers (docs/ROADMAP.md 6.4 simulation, next to
// the objects subsystem): small leaf functions of the AI behavior code
// that update an actor's element in the actors data array (TLS 92, 2700
// bytes) or the behavior's state record (r4), decompiled as
// H3_REPLACE_STORES (replace.h). Many are behavior callbacks returning a
// status in r3 (-2 / -1 / 1, or a behavior index such as 96); the others
// return r3 as they got it. The game state is read in guest memory the way
// the originals read it (by index, no salt check) and every store is
// recorded. None of them calls anything. Names are guesses ("name
// unconfirmed").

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
    using h3::native::GuestStores;
    using h3::native::Run;
    using h3::native::cseries::StoreOverlay;
    using objects::kNone;
    using objects::Load16;
    using objects::Load32;
    using objects::Load8;
    using objects::LoadS16;

    constexpr uint32_t kActorBytes = 2700;
    constexpr uint32_t kPropReferenceBytes = 60;  // TLS 104 "prop_ref"
    constexpr uint32_t kTls180Bytes = 204;        // TLS 180 (array not named yet)

    // lis -32141 = 0x82730000: the AI globals the behaviors poke.
    //   - 11432          = 0x8272D358: a table of 12-byte entries, +0 a
    //                      record pointer (82559620 indexes it by s16 r3)
    //   - 11432 + 1008   = 0x8272D748, - 11432 + 1020 = 0x8272D754: pointers
    //                      to structures whose +8 the behaviors set
    //   - 8268           = 0x8272DFB4: the word they set it to
    //   - 11660          = 0x8272D274: 825622D8's fill word
    constexpr uint32_t kBehaviorTable = 0x8272D358;
    constexpr uint32_t kSignalPointer1008 = 0x8272D748;
    constexpr uint32_t kSignalPointer1020 = 0x8272D754;
    constexpr uint32_t kSignalValue = 0x8272DFB4;
    constexpr uint32_t kRecordFill = 0x8272D274;

    // Longest prop reference list followed; past it the original runs (a
    // stale snapshot can hold a cycle).
    constexpr uint32_t kMaxChain = 4096;

    constexpr uint32_t kStatusDone = 0xFFFFFFFF;     // li r3,-1
    constexpr uint32_t kStatusRunning = 0xFFFFFFFE;  // li r3,-2

    uint32_t Actor(const PPCContext& ctx, uint32_t actor) { return objects::DataArrayElement(ctx, tls::kActors, actor, kActorBytes); }

    void Watch(GuestStores& stores, Run run, uint32_t address, uint32_t size)
    {
        if (run == Run::Check && address >= 0x10000)
            stores.Watch(address, size);
    }

    // stw (0x8272DFB4) into +8 of the structure the global at pointer
    // points to (the pointer is loaded first, as the originals do).
    void Signal(GuestStores& stores, Run run, uint32_t pointer)
    {
        uint32_t target = Load32(pointer) + 8;
        uint32_t value = Load32(kSignalValue);
        Watch(stores, run, target, 4);
        stores.Store32(target, value);
    }
}

// actor_behavior_check_field_1204(r3 actor, r4 state) -> -1 when the
// actor's +1204 is NONE; else -2 while the state's s16 +38 is positive;
// else sets the structure at 0x8272D754's +8 to the word 0x8272DFB4 and
// returns 96 (name unconfirmed).
H3_REPLACE_STORES(82532160, actor_behavior_check_field_1204, {
    uint32_t actor = Actor(ctx, ctx.r3.u32);
    if (Load32(actor + 1204) == kNone)
        return kStatusDone;
    if (LoadS16(ctx.r4.u32 + 38) > 0)
        return kStatusRunning;
    Signal(stores, run, kSignalPointer1020);
    return 96;
})

// actor_reset_firing_counters_unless_1828(r3 actor): u16 +1512 = 4 and
// +1516 = 2, unless byte +1836 is set and u16 +1828 is 1 (then nothing).
// r3 is returned as it came (name unconfirmed).
H3_REPLACE_STORES(82532EE0, actor_reset_firing_counters_unless_1828, {
    uint32_t actor = Actor(ctx, ctx.r3.u32);
    if (Load8(actor + 1836) != 0 && Load16(actor + 1828) == 1)
        return ctx.r3.u32;
    stores.Store16(actor + 1512, 4);
    stores.Store32(actor + 1516, 2);
    return ctx.r3.u32;
})

// actor_behavior_signal_flags_53_54(r3, r4 state) -> -2 when neither of
// the state's bytes +53 / +54 is set; else sets the structure at
// 0x8272D748's +8 to the word 0x8272DFB4 and returns -1 (name
// unconfirmed).
H3_REPLACE_STORES(82534778, actor_behavior_signal_flags_53_54, {
    uint32_t state = ctx.r4.u32;
    if (Load8(state + 53) == 0 && Load8(state + 54) == 0)
        return kStatusRunning;
    Signal(stores, run, kSignalPointer1008);
    return kStatusDone;
})

// actor_behavior_take_object_1204(r3 actor, r4 state) -> -2 when the
// actor's +1204 is already set (not NONE); else -1 when the state's +40
// is NONE; else the actor's +1204 = the state's +40 and -2 (name
// unconfirmed).
H3_REPLACE_STORES(8253A9E0, actor_behavior_take_object_1204, {
    uint32_t actor = Actor(ctx, ctx.r3.u32);
    if (Load32(actor + 1204) != kNone)
        return kStatusRunning;
    uint32_t value = Load32(ctx.r4.u32 + 40);
    if (value == kNone)
        return kStatusDone;
    stores.Store32(actor + 1204, value);
    return kStatusRunning;
})

// actor_reset_firing_counters(r3 actor): u16 +1512 = 4, +1516 = 2 (the
// first two stores of actor_reset_firing_state, sub_82530508). r3 as it
// came (name unconfirmed).
H3_REPLACE_STORES(8253B1A0, actor_reset_firing_counters, {
    uint32_t actor = Actor(ctx, ctx.r3.u32);
    stores.Store16(actor + 1512, 4);
    stores.Store32(actor + 1516, 2);
    return ctx.r3.u32;
})

// actor_set_flags_1625_1626_1631(r3 actor): bytes +1625, +1626 and +1631
// = 1. r3 as it came (name unconfirmed).
H3_REPLACE_STORES(82540C98, actor_set_flags_1625_1626_1631, {
    uint32_t actor = Actor(ctx, ctx.r3.u32);
    stores.Store8(actor + 1625, 1);
    stores.Store8(actor + 1626, 1);
    stores.Store8(actor + 1631, 1);
    return ctx.r3.u32;
})

// actor_behavior_countdown_36(r3, r4 state) -> the state's u16 +36 goes
// down by one; -2 while the new value (as s16) is positive, else -1 (name
// unconfirmed).
H3_REPLACE_STORES(82541120, actor_behavior_countdown_36, {
    uint32_t state = ctx.r4.u32;
    int16_t value = int16_t(uint16_t(Load16(state + 36) - 1));
    stores.Store16(state + 36, uint16_t(value));
    return value > 0 ? kStatusRunning : kStatusDone;
})

// actor_behavior_copy_point_940(r3 actor, r4 state) -> 1. The state's u16
// +36 = 0, then its +40..+51 = the actor's +940..+951 (three words, read
// after the first store: through an overlay) (name unconfirmed).
H3_REPLACE_STORES(8252B8A0, actor_behavior_copy_point_940, {
    uint32_t actor = Actor(ctx, ctx.r3.u32);
    uint32_t state = ctx.r4.u32;
    StoreOverlay memory(stores);
    memory.Store16(state + 36, 0);
    for (uint32_t i = 0; i < 12; i += 4)
        memory.Store32(state + 40 + i, memory.Load32(actor + 940 + i));
    return 1;
})

// actor_set_state_1664_6 / _1 / _3(r3 actor): bytes +1664 / +1665 = (6,
// 2), (1, 2) or (3, 2) and +1668 = the actor's +1196 (the third stores
// +1665 first). r3 as it came (names unconfirmed).
H3_REPLACE_STORES(82570930, actor_set_state_1664_6, {
    uint32_t actor = Actor(ctx, ctx.r3.u32);
    uint32_t value = Load32(actor + 1196);
    stores.Store8(actor + 1664, 6);
    stores.Store8(actor + 1665, 2);
    stores.Store32(actor + 1668, value);
    return ctx.r3.u32;
})

H3_REPLACE_STORES(825709D8, actor_set_state_1664_1, {
    uint32_t actor = Actor(ctx, ctx.r3.u32);
    uint32_t value = Load32(actor + 1196);
    stores.Store8(actor + 1664, 1);
    stores.Store8(actor + 1665, 2);
    stores.Store32(actor + 1668, value);
    return ctx.r3.u32;
})

H3_REPLACE_STORES(82570BA8, actor_set_state_1664_3, {
    uint32_t actor = Actor(ctx, ctx.r3.u32);
    uint32_t value = Load32(actor + 1196);
    stores.Store8(actor + 1665, 2);
    stores.Store8(actor + 1664, 3);
    stores.Store32(actor + 1668, value);
    return ctx.r3.u32;
})

// actor_prop_refs_clear_state_3(r3 actor): walks the actor's prop
// references (+100 first, prop_ref TLS 104 60-byte elements linked by
// +36, NONE at the end); each whose byte +6 is 3 gets +6 = 0xFF and +7 =
// 0. r3 as it came (name unconfirmed).
H3_REPLACE_STORES(825637A0, actor_prop_refs_clear_state_3, {
    uint32_t actor = Actor(ctx, ctx.r3.u32);
    // Through an overlay: a cycle would read back a cleared +6.
    StoreOverlay memory(stores);
    uint32_t next = memory.Load32(actor + 100);
    for (uint32_t steps = 0; next != kNone; steps++)
    {
        if (steps > kMaxChain)
            return std::nullopt;
        uint32_t reference = objects::DataArrayElement(ctx, tls::kPropReferences, next, kPropReferenceBytes);
        uint8_t state = memory.Load8(reference + 6);
        next = memory.Load32(reference + 36);
        if (state == 3)
        {
            memory.Store8(reference + 6, 0xFF);
            memory.Store8(reference + 7, 0);
        }
    }
    return ctx.r3.u32;
})

// actor_reset_records_1462(r3 actor): u16 +1462 = 3, then the word at
// +1466 + 6 * i (i = 0..3, unaligned 6-byte records) = the global word
// 0x8272D274 (loaded again for each). r3 as it came (name unconfirmed).
H3_REPLACE_STORES(825622D8, actor_reset_records_1462, {
    uint32_t actor = Actor(ctx, ctx.r3.u32);
    StoreOverlay memory(stores);
    memory.Store16(actor + 1462, 3);
    for (uint32_t i = 0; i < 4; i++)
        memory.Store32(actor + 1466 + 6 * i, memory.Load32(kRecordFill));
    return ctx.r3.u32;
})

// actor_advance_entry_timers(r3, r4 actor, r5 s16 count, r6 records):
// when the actor's byte +2269 is set, every one of count 136-byte entries
// at r6 + 88 whose u16 +14 is nonzero gets 2.5 (0x82022C0C = 0x82020000 +
// 11276) added to its real +0 (fadds). r3 as it came (name unconfirmed).
H3_REPLACE_STORES(8255F160, actor_advance_entry_timers, {
    using objects::Single;
    using objects::SingleBits;
    if (Load8(ctx.r4.u32 + 2269) == 0)
        return ctx.r3.u32;
    int32_t count = int16_t(uint16_t(ctx.r5.u32));
    if (count <= 0)
        return ctx.r3.u32;
    double step = double(objects::LoadFloat(0x82022C0C));
    uint32_t entry = ctx.r6.u32 + 88;
    for (int32_t i = 0; i < count; i++, entry += 136)
    {
        if (Load16(entry + 14) == 0)
            continue;
        double value = Single(double(objects::LoadFloat(entry)) + step);
        stores.Store32(entry, SingleBits(value));
    }
    return ctx.r3.u32;
})

// ai_behavior_table_get_range(r3 s16 index, r4 u16 *low, r5 u16 *high)
// -> 1 when the record the table 0x8272D358 holds for index (12-byte
// entries, +0 the record) has s16 +2 of 1 or 2 and byte +64 set, storing
// its u16 +104 into *low and +106 into *high (either pointer may be 0);
// else 0 (name unconfirmed).
H3_REPLACE_STORES(82559620, ai_behavior_table_get_range, {
    int32_t index = int16_t(uint16_t(ctx.r3.u32));
    uint32_t record = Load32(kBehaviorTable + uint32_t(index) * 12);
    int32_t kind = LoadS16(record + 2);
    if (kind != 2 && kind != 1)
        return 0;
    if (Load8(record + 64) == 0)
        return 0;
    // Through an overlay: +106 is read after *low is stored.
    StoreOverlay memory(stores);
    if (ctx.r4.u32 != 0)
    {
        Watch(stores, run, ctx.r4.u32, 2);
        memory.Store16(ctx.r4.u32, memory.Load16(record + 104));
    }
    if (ctx.r5.u32 != 0)
    {
        Watch(stores, run, ctx.r5.u32, 2);
        memory.Store16(ctx.r5.u32, memory.Load16(record + 106));
    }
    return 1;
})

// actor_behavior_check_tls180_state(r3, r4 state, r5 element of the TLS
// 180 array, 204 bytes) -> 0 when the element's s8 +128 is 2 or 3, or its
// +132 is 1 and the u16 +8 of its 12-byte entry at the state's s16 +42 is
// 2; else 1. Either way the state's u16 +40 = the s8 +128 (sign-extended)
// (name unconfirmed).
H3_REPLACE_STORES(82558478, actor_behavior_check_tls180_state, {
    uint32_t state = ctx.r4.u32;
    uint32_t element = objects::DataArrayElement(ctx, 180, ctx.r5.u32, kTls180Bytes);
    int32_t mode = objects::LoadS8(element + 128);
    uint32_t result = 1;
    if (mode == 3 || mode == 2)
        result = 0;
    else if (Load32(element + 132) == 1)
    {
        int32_t slot = LoadS16(state + 42);
        if (Load16(element + uint32_t(slot) * 12 + 8) == 2)
            result = 0;
    }
    stores.Store16(state + 40, uint16_t(mode));
    return result;
})

// actor_behavior_check_field_2692(r3 actor, r4 state) -> -2 when the
// actor's +2692 isn't NONE; else the state's byte +41 = 1 and -1 (name
// unconfirmed).
H3_REPLACE_STORES(820B6BD0, actor_behavior_check_field_2692, {
    uint32_t actor = Actor(ctx, ctx.r3.u32);
    if (Load32(actor + 2692) != kNone)
        return kStatusRunning;
    stores.Store8(ctx.r4.u32 + 41, 1);
    return kStatusDone;
})

// actor_set_flags_1720_2616(r3 actor, r4 u8 set): bit 2 (0x4) of +1720
// and bit 0 of +2616 set when r4's low byte is nonzero, cleared otherwise.
// r3 as it came (name unconfirmed).
H3_REPLACE_STORES(820BBEE0, actor_set_flags_1720_2616, {
    uint32_t actor = Actor(ctx, ctx.r3.u32);
    bool set = (ctx.r4.u32 & 0xFF) != 0;
    uint32_t flags = Load32(actor + 1720);
    stores.Store32(actor + 1720, set ? (flags | 4) : (flags & ~4u));
    flags = Load32(actor + 2616);
    stores.Store32(actor + 2616, set ? (flags | 1) : (flags & ~1u));
    return ctx.r3.u32;
})

// actor_reset_records_1462_start(r3 actor, r4 record) -> 1:
// actor_reset_records_1462(r3) (825622D8 as its native: frameless; u16
// +1462 = 3, four 6-byte records' words = 0x8272D274), then record byte
// +36 = 0. LR and the 96-byte frame recorded (name unconfirmed).
H3_REPLACE_STORES(820CA7B8, actor_reset_records_1462_start, {
    uint32_t sp = ctx.r1.u32;
    StoreOverlay memory(stores);
    memory.Store32(sp - 8, uint32_t(ctx.lr));
    memory.Store32(sp - 96, sp);
    uint32_t actor = Actor(ctx, ctx.r3.u32);
    memory.Store16(actor + 1462, 3);
    for (uint32_t i = 0; i < 4; i++)
        memory.Store32(actor + 1466 + 6 * i, memory.Load32(kRecordFill));
    memory.Store8(ctx.r4.u32 + 36, 0);
    return 1u;
})
