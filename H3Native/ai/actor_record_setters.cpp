// More small actor and command script setters (docs/ROADMAP.md 6.4
// simulation, AI; addresses 824F-8257): script order flags, a chain
// unlink, a prioritized request, firing modes, a prop's last-position
// ring, target releases, decompiled as H3_REPLACE_STORES (replace.h).
// Actors are TLS 92 (2700 bytes), prop references TLS 104 (60 bytes),
// props TLS 144 (196 bytes), command scripts TLS 148 (392 bytes). All but
// 82513080 are frameless leaves; none has float math. Reads that follow a store go
// through a StoreOverlay. Names are guesses ("name unconfirmed").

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
    using h3::native::cseries::StoreOverlay;
    using objects::Load16;
    using objects::Load32;
    using objects::Load8;
    using objects::LoadS16;
    using objects::LoadS8;

    constexpr uint32_t kNone = 0xFFFFFFFF;
    constexpr uint32_t kDataOffset = 68;  // data array: the elements
    constexpr uint32_t kMaximumSteps = 1u << 16;

    // lis -32141 (0x82730000) - 11656 / - 11660 / - 12356: firing position
    // and location index values the AI compares with.
    constexpr uint32_t kSkippedPosition = 0x8272D278;
    constexpr uint32_t kNoPosition = 0x8272D274;
    constexpr uint32_t kNoLocation = 0x8272CFBC;

    uint32_t Element(const PPCContext& ctx, uint32_t slot, uint32_t index, uint32_t bytes)
    {
        return Load32(objects::TlsSlot(ctx, slot) + kDataOffset) + (index & 0xFFFF) * bytes;
    }
    uint32_t Actor(const PPCContext& ctx, uint32_t actor) { return Element(ctx, tls::kActors, actor, 2700); }

    // 82512EE0's stores for a script.
    void ScriptOrderSet(GuestStores& stores, uint32_t script, uint8_t order, uint32_t time)
    {
        stores.Store8(script + 302, order);
        if (order != 0)
        {
            stores.Store16(script + 304, 2);
            stores.Store32(script + 308, time);
            stores.Store8(script + 303, 0);
            stores.Store8(script + 300, 0);
            stores.Store8(script + 301, 0);
        }
        stores.Store8(script + 288, order);
        if (order != 0)
        {
            stores.Store16(script + 292, 2);
            stores.Store32(script + 296, time);
        }
    }
}

// command_script_order_set(r4 script, r5 byte, r6 time) -> 2 (r3 as it
// came for NONE): bytes +302 and +288 = r5; when it isn't 0: u16 +304 and
// +292 = 2, +308 and +296 = the time, bytes +303, +300, +301 = 0 (name
// unconfirmed).
H3_REPLACE_STORES(82512EE0, command_script_order_set, {
    if (ctx.r4.u32 == kNone)
        return ctx.r3.u32;
    ScriptOrderSet(stores, Element(ctx, tls::kCommandScripts, ctx.r4.u32, 392), uint8_t(ctx.r5.u32), ctx.r6.u32);
    return 2;
})

// command_script_order_start(r4 script, r5 byte, r6 time) -> 2 (r3 as it
// came for NONE): command_script_order_set, then with r5 set bytes +300,
// +301 and +303 = 1 and +302 / +288 = 0, else +303 = 0. LR, r31 and the
// 96-byte frame recorded (name unconfirmed).
H3_REPLACE_STORES(82513080, command_script_order_start, {
    uint32_t sp = ctx.r1.u32;
    stores.Store64(sp - 16, ctx.r31.u64);
    stores.Store32(sp - 8, uint32_t(ctx.lr));
    stores.Store32(sp - 96, sp);
    if (ctx.r4.u32 == kNone)
        return ctx.r3.u32;
    uint32_t script = Element(ctx, tls::kCommandScripts, ctx.r4.u32, 392);
    uint8_t order = uint8_t(ctx.r5.u32);
    ScriptOrderSet(stores, script, order, ctx.r6.u32);
    if (order != 0)
    {
        stores.Store8(script + 300, 1);
        stores.Store8(script + 302, 0);
        stores.Store8(script + 288, 0);
        stores.Store8(script + 301, 1);
    }
    stores.Store8(script + 303, order != 0 ? 1 : 0);
    return 2;
})

// vocalization_unlink(r3 owner, r4 handle) -> bool: takes the handle out
// of the chain from owner +2000 (TLS 252, 92 bytes, next +88); the
// owner's u16 +2004 goes down (name unconfirmed).
H3_REPLACE_STORES(82523CE8, vocalization_unlink, {
    uint32_t link = ctx.r3.u32 + 2000;
    for (uint32_t steps = 0; Load32(link) != kNone; steps++)
    {
        if (steps == kMaximumSteps)
            return std::nullopt;
        uint32_t element = Element(ctx, 252, Load32(link), 92);
        if (Load32(link) != ctx.r4.u32)
        {
            link = element + 88;
            continue;
        }
        StoreOverlay memory(stores);
        memory.Store32(link, memory.Load32(element + 88));
        memory.Store16(ctx.r3.u32 + 2004, uint16_t(memory.Load16(ctx.r3.u32 + 2004) - 1));
        return 1;
    }
    return 0;
})

// actor_request_set(r3 actor, r4 u16 kind, r5 byte, r6 priority, r7 bool)
// -> bool: unless s16 +1170 is above the priority: +1170 = it, byte +1165
// = the bool, +1166 = r5, u16 +1168 = the kind, also +1162 with the bool
// set (name unconfirmed).
H3_REPLACE_STORES(8250B430, actor_request_set, {
    uint32_t actor = Actor(ctx, ctx.r3.u32);
    if (int32_t(LoadS16(actor + 1170)) > ctx.r6.s32)
        return 0;
    stores.Store16(actor + 1170, uint16_t(ctx.r6.u32));
    stores.Store8(actor + 1165, uint8_t(ctx.r7.u32));
    stores.Store8(actor + 1166, uint8_t(ctx.r5.u32));
    stores.Store16(actor + 1168, uint16_t(ctx.r4.u32));
    if ((ctx.r7.u32 & 0xFF) != 0)
        stores.Store16(actor + 1162, uint16_t(ctx.r4.u32));
    return 1;
})

// actor_firing_point_set(r3 actor, r4 state) -> r3 as it came: state byte
// +59 -> u16 +1512 = 4, +1516 = 5 and the state's point (+60) at +1520;
// else 2, 2 and byte +1636 = 1 (name unconfirmed).
H3_REPLACE_STORES(82544C30, actor_firing_point_set, {
    StoreOverlay memory(stores);
    uint32_t actor = Actor(ctx, ctx.r3.u32), state = ctx.r4.u32;
    if (memory.Load8(state + 59) == 0)
    {
        memory.Store16(actor + 1512, 2);
        memory.Store32(actor + 1516, 2);
        memory.Store8(actor + 1636, 1);
        return ctx.r3.u32;
    }
    memory.Store16(actor + 1512, 4);
    memory.Store32(actor + 1516, 5);
    for (uint32_t i = 0; i < 12; i += 4)
        memory.Store32(actor + 1520 + i, memory.Load32(state + 60 + i));
    return ctx.r3.u32;
})

// actor_firing_mode_4_reset(r3 actor) -> r3 as it came: u16 +2054 = 0,
// bytes +1636 / +1631 = 1, u16 +1512 = 4, +1516 = 2 (name unconfirmed).
H3_REPLACE_STORES(825403F0, actor_firing_mode_4_reset, {
    uint32_t actor = Actor(ctx, ctx.r3.u32);
    stores.Store16(actor + 2054, 0);
    stores.Store8(actor + 1636, 1);
    stores.Store8(actor + 1631, 1);
    stores.Store16(actor + 1512, 4);
    stores.Store32(actor + 1516, 2);
    return ctx.r3.u32;
})

// actor_byte_1662_set(r3 actor) -> r3 as it came (name unconfirmed).
H3_REPLACE_STORES(8253BCC0, actor_byte_1662_set, {
    stores.Store8(Actor(ctx, ctx.r3.u32) + 1662, 1);
    return ctx.r3.u32;
})

// actor_stamp_time_1440(r3 actor) -> r3 as it came: the game time (name
// unconfirmed).
H3_REPLACE_STORES(82530100, actor_stamp_time_1440, {
    stores.Store32(Actor(ctx, ctx.r3.u32) + 1440, Load32(objects::TlsSlot(ctx, tls::kGameTimeGlobals) + 12));
    return ctx.r3.u32;
})

// prop_location_push(r3 actor) -> 0 without a prop reference (+1196),
// else 1: the prop's location (+80, two u16) unless it is the "none" one
// goes into its ring of five (+58, next s8 +78, count s8 +79 up to 5) and
// +80 / +82 become 0xFFFF (name unconfirmed).
H3_REPLACE_STORES(8253BD58, prop_location_push, {
    uint32_t reference = Load32(Actor(ctx, ctx.r3.u32) + 1196);
    if (reference == kNone)
        return 0;
    uint32_t prop = Element(ctx, tls::kProps, Load32(Element(ctx, tls::kPropReferences, reference, 60) + 12), 196);
    if (Load32(prop + 80) == Load32(kNoLocation))
        return 1;
    StoreOverlay memory(stores);
    uint32_t slot = uint32_t(int32_t(LoadS8(prop + 78)) * 4) + prop + 58;
    memory.Store16(slot, memory.Load16(prop + 80));
    memory.Store16(slot + 2, memory.Load16(prop + 82));
    int32_t next = int8_t(memory.Load8(prop + 78)) + 1, count = int8_t(memory.Load8(prop + 79)) + 1;
    memory.Store16(prop + 80, 0xFFFF);
    memory.Store16(prop + 82, 0xFFFF);
    memory.Store8(prop + 78, uint8_t(next - next / 5 * 5));
    memory.Store8(prop + 79, uint8_t(count > 5 ? 5 : count));
    return 1;
})

// actor_target_flag_3_update(r3 actor) -> -1: u16 +1188 bit 3 cleared
// when the target prop's byte +45 is 0, set when it isn't and the
// target's TLS 360 element has an s16 +118 of 9 or more (name
// unconfirmed).
H3_REPLACE_STORES(82574A00, actor_target_flag_3_update, {
    uint32_t actor = Actor(ctx, ctx.r3.u32);
    uint32_t reference = Element(ctx, tls::kPropReferences, Load32(actor + 1196), 60);
    uint32_t prop = Element(ctx, tls::kProps, Load32(reference + 12), 196);
    if (Load8(prop + 45) == 0)
    {
        stores.Store16(actor + 1188, uint16_t(Load16(actor + 1188) & ~8));
        return kNone;
    }
    uint32_t entry = Load32(reference + 20);
    if (entry == kNone)
        return kNone;
    uint32_t element = Load32(objects::TlsSlot(ctx, 360) + kDataOffset) + ((entry << 8) & 0x00FFFF00);
    if (element != 0 && element + 116 != 0 && LoadS16(element + 118) >= 9)
        stores.Store16(actor + 1188, uint16_t(Load16(actor + 1188) | 8));
    return kNone;
})

// state_position_44_clear(r4 state, r5 bool keep rule) -> r3 as it came:
// +44 = the "no position" value; with the bool set only when u16 +46 has
// bit 15 and +44 isn't the skipped value (name unconfirmed).
H3_REPLACE_STORES(82536B00, state_position_44_clear, {
    uint32_t state = ctx.r4.u32;
    if ((ctx.r5.u32 & 0xFF) != 0 && ((Load16(state + 46) & 0x8000) == 0 || Load32(state + 44) == Load32(kSkippedPosition)))
        return ctx.r3.u32;
    stores.Store32(state + 44, Load32(kNoPosition));
    return ctx.r3.u32;
})

// state_target_release(r4 state, r5 handle) -> r3 as it came: state +52
// == the handle -> NONE; its TLS 180 element's (+36, 204 bytes) +152 the
// same (name unconfirmed).
H3_REPLACE_STORES(8253A378, state_target_release, {
    StoreOverlay memory(stores);
    uint32_t state = ctx.r4.u32, handle = ctx.r5.u32;
    if (memory.Load32(state + 52) == handle)
        memory.Store32(state + 52, kNone);
    uint32_t index = memory.Load32(state + 36);
    if (index == kNone)
        return ctx.r3.u32;
    uint32_t element = Element(ctx, 180, index, 204);
    if (memory.Load32(element + 152) == handle)
        memory.Store32(element + 152, kNone);
    return ctx.r3.u32;
})

// firing_position_callbacks_set() -> r3 as it came: the firing-position
// owners (TLS 576) +44 and +48 = two function pointers (name
// unconfirmed).
H3_REPLACE_STORES(824F7BB8, firing_position_callbacks_set, {
    uint32_t owners = objects::TlsSlot(ctx, tls::kActorFiringPositions);
    stores.Store32(owners + 44, 0x8211C3C0);
    stores.Store32(owners + 48, 0x8211C3D0);
    return ctx.r3.u32;
})
