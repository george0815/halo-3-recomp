// Unit, session and widget functions that call others (docs/ROADMAP.md 6.4). Plain
// H3_REPLACE_INT (replace.h) that store directly, in the original's order.
// Names are guesses ("name unconfirmed").

#include "cseries/data_array.h"
#include "cseries/ppc_float.h"
#include "game/game_state_layout.h"
#include "guest_call.h"
#include "objects/object_reads.h"
#include "replace.h"

#include <cmath>
#include <cstdint>
#include <optional>

PPC_EXTERN_FUNC(sub_82080608);
PPC_EXTERN_FUNC(sub_8208B8A0);
PPC_EXTERN_FUNC(sub_8208C7E8);
PPC_EXTERN_FUNC(sub_8208DC48);
PPC_EXTERN_FUNC(sub_820932E8);
PPC_EXTERN_FUNC(sub_820933D8);
PPC_EXTERN_FUNC(sub_82094818);
PPC_EXTERN_FUNC(sub_820B5978);
PPC_EXTERN_FUNC(sub_820EA558);
PPC_EXTERN_FUNC(sub_820EAA18);
PPC_EXTERN_FUNC(sub_820F0D58);
PPC_EXTERN_FUNC(sub_820F0E68);
PPC_EXTERN_FUNC(sub_8210B210);
PPC_EXTERN_FUNC(sub_821302F0);
PPC_EXTERN_FUNC(sub_822345B0);
PPC_EXTERN_FUNC(sub_8232E920);
PPC_EXTERN_FUNC(sub_823559C8);
PPC_EXTERN_FUNC(sub_823A2908);
PPC_EXTERN_FUNC(sub_823B08F8);
PPC_EXTERN_FUNC(sub_823C4A00);
PPC_EXTERN_FUNC(sub_8246CB28);
PPC_EXTERN_FUNC(sub_8246DDD8);
PPC_EXTERN_FUNC(sub_82489840);
PPC_EXTERN_FUNC(sub_8248B098);
PPC_EXTERN_FUNC(sub_8248B648);
PPC_EXTERN_FUNC(sub_8248BFA0);
PPC_EXTERN_FUNC(sub_82495220);
PPC_EXTERN_FUNC(sub_82495440);
PPC_EXTERN_FUNC(sub_82568ED0);
PPC_EXTERN_FUNC(sub_8258E090);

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
    constexpr uint32_t kZero = 0x8202251C;  // lis -32254 + 9500: 0.0
    constexpr uint32_t kOne = 0x820221FC;  // lis -32254 + 8700: 1.0
    double Real(uint32_t address) { return double(objects::LoadFloat(address)); }
    int32_t Short(uint32_t address) { return int16_t(Load16(address)); }
    int32_t Byte(uint32_t address) { return int8_t(Load8(address)); }
    void Store8(uint32_t address, uint32_t value) { h3::GuestRef<uint8_t>(address) = uint8_t(value); }
    void Store16(uint32_t address, uint32_t value) { h3::GuestRef<uint16_t>(address) = uint16_t(value); }
    void Store32(uint32_t address, uint32_t value) { h3::GuestRef<uint32_t>(address) = value; }
    void Store64(uint32_t address, uint64_t value) { h3::GuestRef<uint64_t>(address) = value; }
    void StoreFloat(uint32_t address, double value) { h3::GuestRef<float>(address) = float(value); }
    // An element of a data array of `size` bytes each.
    uint32_t Element(uint32_t array, uint32_t handle, uint32_t size)
    {
        return Load32(array + 68) + (handle & 0xFFFF) * size;
    }
    uint32_t TlsElement(const PPCContext& ctx, uint32_t slot, uint32_t handle, uint32_t size)
    {
        return Element(objects::TlsSlot(ctx, slot), handle, size);
    }
    uint32_t Actor(const PPCContext& ctx, uint32_t actor) { return TlsElement(ctx, tls::kActors, actor, 2700); }
    uint32_t Header(const PPCContext& ctx, uint32_t object)
    {
        return Load32(objects::TlsSlot(ctx, tls::kObjects) + 68) + ((object << 4) & 0x000FFFF0);
    }
    uint32_t Data(const PPCContext& ctx, uint32_t object) { return Load32(Header(ctx, object) + 12); }
}

// widget_set_profile_count(r3 window, r4 value) -> r3: widget 0x10041's value 30
// less ten for each one the profile's u16 (+0x60838: +54) counts, visible with any
// (name unconfirmed).
H3_REPLACE_INT(824F1648, widget_set_profile_count, {
    uint32_t value = ctx.r4.u32, widget = Call(ctx, base, sub_8248BFA0, ctx.r3.u32, 3u, 0x10041u), count = 0;
    if (widget == 0)
        return 0;
    {
        GuestFrame buffer(ctx, base, 48);
        uint32_t session = buffer.Address(0);
        Store32(session, 0);
        if (Call(ctx, base, sub_8246CB28) == 2 && (Call(ctx, base, sub_8246DDD8, session) & 0xFF) != 0)
            if (uint32_t profile = Load32(session) + 20232 + 0x60860; (Load32(profile) & 1) != 0)
                count = Load16(profile + 4 + 10);
    }
    Call(ctx, base, sub_8248B098, widget, 30u, value - count * 10, 1u);
    return Call(ctx, base, sub_82489840, widget, count != 0 ? 1u : 0u);
})

// actor_could_use_seat(r3 actor, r4 vehicle) -> bool: one of its seats
// (sub_8232E920: 12 bytes {unit, u16 seat, definition}) without flag 11 that
// sub_820B5978 allows.
H3_REPLACE_INT(8251B100, actor_could_use_seat, {
    uint32_t actor = ctx.r3.u32, vehicle = ctx.r4.u32, data = Actor(ctx, actor);
    GuestFrame buffer(ctx, base, 832);
    uint32_t counter = buffer.Address(0), seats = buffer.Address(16);
    Store16(counter, 0);
    Call(ctx, base, sub_8232E920, vehicle, seats, counter, 64u, 0u);
    int32_t count = Short(counter);
    for (int32_t i = 0; i < count; i++)
    {
        uint32_t seat = seats + uint32_t(i) * 12;
        if ((Load32(Load32(seat + 8)) >> 11 & 1) == 0
            && (Call(ctx, base, sub_820B5978, actor, Load32(seat), uint32_t(Load16(seat + 4)), Short(data + 32)) & 0xFF) != 0)
            return 1;
    }
    return 0;
})

// biped_update_flying_input(r3 input, r4 biped) -> r3: sub_820F0E68 with its
// definition (+800) and its throttle (+496, +500) times +684 into the
// input's +52, and flag 11 of +392 in u8 +58.
H3_REPLACE_INT(823705B0, biped_update_flying_input, {
    ppc::FlushModeOff flushModeOff(ctx);
    uint32_t input = ctx.r3.u32, biped = ctx.r4.u32, data = Data(ctx, biped);
    double forward = Single(Real(data + 496) * Real(data + 684)), side = Single(Real(data + 500) * Real(data + 684));
    uint32_t definition = Load32(objects::RawTagAddress(Load32(data)) + 800);
    GuestFrame buffer(ctx, base, 96);
    ctx.f1.f64 = forward;
    ctx.f2.f64 = side;
    Call(ctx, base, sub_820F0D58, biped, 0u, definition);
    Store32(buffer.Address(28), input + 52);
    Store32(buffer.Address(44), 0);
    Store32(buffer.Address(36), 0);
    Store8(buffer.Address(23), 0);
    Store32(buffer.Address(4), 0);
    Store8(buffer.Address(15), Load8(input + 12) == 0 ? 1 : 0);
    ctx.f1.f64 = forward;
    ctx.f2.f64 = side;
    uint32_t result = Call(ctx, base, sub_820F0E68, biped, data + 96, data + 108, biped, data, definition, definition + 8, 0u);
    Store8(input + 58, Load32(Data(ctx, biped) + 392) >> 11 & 1);
    return result;
})

// session_get_leader_values(r3 out, r4 out) -> bool: NONE, or the current
// session's +19092 and +48 when it is in one.
H3_REPLACE_INT(823C2400, session_get_leader_values, {
    constexpr uint32_t kState = 0x82809E78;  // lis -32127 - 24968
    uint32_t first = ctx.r3.u32, second = ctx.r4.u32;
    Store32(second, kNone);
    Store32(first, kNone);
    if (Load8(kState + 953) == 0)
        return 0;
    GuestFrame buffer(ctx, base, 16);
    uint32_t out = buffer.Address(0), kind = Load32(kState + 20), found = 0;
    Store32(out, 0);
    if (kind == 1)
        found = Call(ctx, base, sub_8208B8A0, out);
    else if (kind == 2)
        found = Call(ctx, base, sub_82094818, out);
    if ((found & 0xFF) == 0)
        return 0;
    uint32_t session = Load32(out);
    if (Load32(session + 0x679F8) == 0 || Load32(session + 40) == kNone)
        return 0;
    uint32_t value = Load32(session + 48);
    Store32(first, Load32(session + 32 + 19060));
    Store32(second, value);
    return 1;
})

// user_file_request_update(r3 request {state, +4 the transfer, u64 +4456
// user}) -> r3: starts it, and keeps its result (+4464 the time, +4472,
// +4476) once it is done (2).
H3_REPLACE_INT(823D3428, user_file_request_update, {
    uint32_t request = ctx.r3.u32;
    uint64_t user = ppc::Load64(request + 4456);
    if (user == 0 || Load32(request) > 1)
        return request;
    GuestFrame buffer(ctx, base, 320);
    uint32_t spec = buffer.Address(16), data = buffer.Address(4), size = buffer.Address(0);
    Store8(spec, 0);
    Store32(spec + 256, 0);
    Store32(spec + 260, 0);
    Store32(spec + 264, 600);
    Store32(spec + 268, 0);
    Store32(data, 0);
    Store32(size, 0);
    ctx.r4.u64 = user;
    Call(ctx, base, sub_823C4A00, spec);
    Call(ctx, base, sub_820933D8, request + 4, spec);
    uint32_t state = Call(ctx, base, sub_820932E8, request + 4, data, size), result = state;
    if (state == 2 && Load32(data) != 0 && Load32(request) != 2)
    {
        Store32(request + 4472, Load32(data));
        Store32(request + 4476, Load32(size));
        result = Call(ctx, base, sub_82080608);
        Store64(request + 4464, result);
    }
    Store32(request, state);
    return result;
})

// resource_table_find(r4 key) -> the index of its entry (20 bytes from
// 0x827BBF00) in the list or the hash table (s16, next at +14), or NONE.
H3_REPLACE_INT(82454E40, resource_table_find, {
    constexpr uint32_t kTable = 0x827BBAD8;  // lis -32132 - 17704
    uint32_t key = ctx.r4.u32;
    if (Load8(kTable) == 0)
        return kNone;
    if (Load8(0x8293DDF2) != 0)  // lis -32108 - 8720 + 2
    {
        for (uint32_t i = 0; i < 512; i++)
        {
            uint32_t entry = kTable + 1064 + i * 20;
            if (Load32(entry + 8) != 0 && Load32(entry) == key && Load32(entry + 4) == kNone)
                return i;
        }
        return kNone;
    }
    int32_t index = Short(kTable + 40 + (((key >> 16) + key * 59) & 0x1FF) * 2);
    while (index != -1 && Load32(kTable + 1064 + uint32_t(index) * 20) != key)
        index = Short(kTable + 1064 + uint32_t(index) * 20 + 14);
    return uint32_t(index);
})

// lobby_variant_flag() -> bool: u8 +76 of the lobby's variant,
// which is also kept (0x828976A8), or u8 +82 of the hopper's.
H3_REPLACE_INT(82479F48, lobby_variant_flag, {
    GuestFrame buffer(ctx, base, 368);
    if ((Call(ctx, base, sub_823B08F8) & 0xFF) != 0)
    {
        uint32_t variant = buffer.Address(96);
        Call(ctx, base, sub_823A2908, variant);
        Call(ctx, base, sub_8258E090, 0x828976A8u, variant, 248u);  // lis -32119 + 30376
        return Load8(variant + 76);
    }
    if ((Call(ctx, base, sub_8208C7E8) & 0xFF) == 0 || Call(ctx, base, sub_8208DC48) != 1)
        return 0;
    uint32_t hopper = Call(ctx, base, sub_82495440);
    if ((hopper & 0xFFFF) == 0xFFFF || (Call(ctx, base, sub_82495220, hopper, buffer.Address(0)) & 0xFF) == 0)
        return 0;
    return Load8(buffer.Address(82)) != 0 ? 1u : 0u;
})

// widget_get_event_handler(r3 widget, r4 event) -> the handler (+80 .. +96) for
// its kind of event, +84 that of the widget itself or the list in it.
H3_REPLACE_INT(8248C890, widget_get_event_handler, {
    uint32_t widget = ctx.r3.u32, event = ctx.r4.u32 & 127;
    uint64_t bit = event < 64 ? uint64_t(1) << event : 0;
    if ((bit & 0x300C003Full) != 0)
        return Load32(widget + 80);
    if ((bit & 0xF00003FC0ull) != 0)
        return Load32((Load32(widget + 8) != 8 ? Call(ctx, base, sub_8248B648, widget) : widget) + 84);
    if ((bit & 0xCFC0C000ull) != 0)
        return Load32(widget + 88);
    return Load32(widget + ((bit & 0x30000) != 0 ? 92 : 96));
})

// widget_animate_position(r3 widget, r5 adds to it, r6 from {+4, +8, +12
// kind, +16 its curve}, r7 to, r8 curve, f1 time) -> r3: +96, +100 between
// the two.
H3_REPLACE_INT(8248D2E0, widget_animate_position, {
    ppc::FlushModeOff flushModeOff(ctx);
    uint32_t widget = ctx.r3.u32, from = ctx.r6.u32, to = ctx.r7.u32, curve = ctx.r8.u32, result = widget;
    bool adds = (ctx.r5.u32 & 0xFF) != 0;
    if (Load32(from + 12) == 1)
        curve = Load32(from + 16);
    double zero = Real(kZero), part = zero;
    if (Load32(curve + 12) != 0 && int32_t(Load32(curve)) > 0)
    {
        ctx.f2.f64 = Real(kOne);
        Call(ctx, base, sub_820EA558, curve);
        result = Call(ctx, base, sub_820EAA18, curve);
        part = ctx.f1.f64;
    }
    for (uint32_t i = 0; i < 8; i += 4)
    {
        double before = adds ? Real(widget + 96 + i) : zero, start = Real(from + 4 + i);
        double value = Single(Single(Real(to + 4 + i) - start) * part + start);
        StoreFloat(widget + 96 + i, Single(value + before));
    }
    return result;
})

// actor_may_throw_grenade(r3 actor, r4) -> bool: not busy (u8 +896),
// seated state 5, or at alertness under 2, free (sub_823559C8), and
// sub_82568ED0 allows it.
H3_REPLACE_INT(825694C8, actor_may_throw_grenade, {
    uint32_t actor = ctx.r3.u32, argument = ctx.r4.u32, data = Actor(ctx, actor);
    if (Load8(data + 896) != 0)
        return 0;
    uint32_t unit = Load32(data + 20), body = Data(ctx, unit);
    if (Load8(body + 154) == 0 && Load8(body + 1218) == 5)
        return 0;
    int32_t alertness = Short(data + 768);
    if ((alertness >= 4 && (Load32(data + 1720) & 1) != 0) || alertness <= 1)
        return 0;
    if ((Call(ctx, base, sub_823559C8, unit) & 0xFF) != 0)
        return 0;
    return Call(ctx, base, sub_82568ED0, actor, 1u, argument) != 0 ? 1u : 0u;
})

// weapon_trigger_reset(r3 weapon, r4 s16 barrel, r5 clears its flags) -> r3:
// (12 bytes from +540) its state, flags 3 and 4 of u16 +6, and its effect (+8).
H3_REPLACE_INT(8234E2F8, weapon_trigger_reset, {
    uint32_t weapon = ctx.r3.u32, data = Data(ctx, weapon);
    uint32_t trigger = data + 540 + uint32_t(int32_t(int16_t(uint16_t(ctx.r4.u32)))) * 12;
    bool clears = (ctx.r5.u32 & 0xFF) != 0;
    uint32_t tag = objects::RawTagAddress(Load32(data));
    Store16(trigger + 4, 0);
    Store8(trigger, 0);
    if (Load16(tag + 1030) == 7)
        Call(ctx, base, sub_821302F0, weapon, 0u);
    if (clears)
        Store16(trigger + 6, Load16(trigger + 6) & 65511u);
    uint32_t effect = Load32(trigger + 8);
    if (effect == kNone)
        return kNone;
    uint32_t result = Call(ctx, base, sub_822345B0, effect, 1u);
    Store32(trigger + 8, kNone);
    return result;
})

// biped_update_landing(r3 biped) -> 1 to land, 0 to fall on, or NONE: after
// sub_8210B210, by its fall (+1332) and ticks (s8 +13 of its movement).
H3_REPLACE_INT(8238C998, biped_update_landing, {
    ppc::FlushModeOff flushModeOff(ctx);
    uint32_t biped = ctx.r3.u32, data = Data(ctx, biped);
    GuestFrame buffer(ctx, base, 48);
    Call(ctx, base, sub_8210B210, biped, 0u, 0u, 0u, 1u, buffer.Address(0));
    if (Load8(data + 1218) != 1)
        return kNone;
    if (Real(data + 1332) > Real(0x82058C50))  // lis -32250 - 29616
        return 0;
    double ticks = double(Short(objects::TlsSlot(ctx, 188) + 4));
    ticks = Single(ticks * Real(0x82033BC0) + Real(0x82022DC0));  // lis -32253 + 15296, -32254 + 11712
    return Byte(data + uint32_t(Short(data + 358)) + 13) > objects::TruncateToInt32(ticks) ? 1u : kNone;
})
