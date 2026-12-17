// Network session questions, choices and properties
// (docs/ROADMAP.md 6.4; addresses 8222-8257). Plain H3_REPLACE_INT / _FLOAT
// (replace.h) that store directly, in the original's order
// (missed_stores.h). Names are guesses ("name unconfirmed").
#include "cseries/ppc_float.h"
#include "game/game_state_layout.h"
#include "guest_call.h"
#include "objects/object_reads.h"
#include "replace.h"

#include <cmath>
#include <cstdint>
#include <cstdlib>
#include <cstring>
#include <optional>

PPC_EXTERN_FUNC(sub_82082070);
PPC_EXTERN_FUNC(sub_82085528);
PPC_EXTERN_FUNC(sub_8208B8A0);
PPC_EXTERN_FUNC(sub_8208C7E8);
PPC_EXTERN_FUNC(sub_82094818);
PPC_EXTERN_FUNC(sub_820AE5E0);
PPC_EXTERN_FUNC(sub_820CB690);
PPC_EXTERN_FUNC(sub_820CB910);
PPC_EXTERN_FUNC(sub_820CB988);
PPC_EXTERN_FUNC(sub_820CBA08);
PPC_EXTERN_FUNC(sub_820DCD10);
PPC_EXTERN_FUNC(sub_820EA4F8);
PPC_EXTERN_FUNC(sub_82102240);
PPC_EXTERN_FUNC(sub_821040B0);
PPC_EXTERN_FUNC(sub_821058A0);
PPC_EXTERN_FUNC(sub_82146870);
PPC_EXTERN_FUNC(sub_821A35D0);
PPC_EXTERN_FUNC(sub_821A8248);
PPC_EXTERN_FUNC(sub_822372A0);
PPC_EXTERN_FUNC(sub_822388A0);
PPC_EXTERN_FUNC(sub_822B2578);
PPC_EXTERN_FUNC(sub_822FBD90);
PPC_EXTERN_FUNC(sub_8232E920);
PPC_EXTERN_FUNC(sub_82347328);
PPC_EXTERN_FUNC(sub_823559C8);
PPC_EXTERN_FUNC(sub_82357E48);
PPC_EXTERN_FUNC(sub_82357FC0);
PPC_EXTERN_FUNC(sub_823B2060);
PPC_EXTERN_FUNC(sub_823B3110);
PPC_EXTERN_FUNC(sub_823C2C00);
PPC_EXTERN_FUNC(sub_823CAC90);
PPC_EXTERN_FUNC(sub_823CACE0);
PPC_EXTERN_FUNC(sub_82448D70);
PPC_EXTERN_FUNC(sub_8245F090);
PPC_EXTERN_FUNC(sub_82463A38);
PPC_EXTERN_FUNC(sub_82464A28);
PPC_EXTERN_FUNC(sub_82484B50);
PPC_EXTERN_FUNC(sub_82489948);
PPC_EXTERN_FUNC(sub_8250B490);
PPC_EXTERN_FUNC(sub_8251A178);
PPC_EXTERN_FUNC(sub_8251A4F8);
PPC_EXTERN_FUNC(sub_8251AEF8);
PPC_EXTERN_FUNC(sub_8258F280);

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

    double Real(uint32_t address) { return double(objects::LoadFloat(address)); }
    int32_t Short(uint32_t address) { return int16_t(Load16(address)); }
    uint32_t Header(const PPCContext& ctx, uint32_t object)
    {
        return Load32(objects::TlsSlot(ctx, tls::kObjects) + 68) + ((object << 4) & 0x000FFFF0);
    }
    uint32_t Data(const PPCContext& ctx, uint32_t object) { return Load32(Header(ctx, object) + 12); }


    // An element of the data array at Load32(global), `size` bytes each.
    uint32_t Element(uint32_t array, uint32_t handle, uint32_t size)
    {
        return Load32(array + 68) + (handle & 0xFFFF) * size;
    }

    void Store8(uint32_t address, uint32_t value) { h3::GuestRef<uint8_t>(address) = uint8_t(value); }
    void Store16(uint32_t address, uint32_t value) { h3::GuestRef<uint16_t>(address) = uint16_t(value); }
    void Store32(uint32_t address, uint32_t value) { h3::GuestRef<uint32_t>(address) = value; }
    void StoreFloat(uint32_t address, double value) { h3::GuestRef<float>(address) = float(value); }

    bool True(uint32_t result) { return (result & 0xFF) != 0; }

    uint32_t TlsElement(const PPCContext& ctx, uint32_t slot, uint32_t handle, uint32_t size)
    {
        return Element(objects::TlsSlot(ctx, slot), handle, size);
    }

    uint32_t Actor(const PPCContext& ctx, uint32_t handle) { return TlsElement(ctx, 92, handle, 2700); }

    // The network session the manager (0x82F11308) has established, or 0.
    uint32_t EstablishedSession()
    {
        if (Load8(0x82F11308) == 0)  // lis -32015 + 4872
            return 0;
        uint32_t session = Load32(0x82F11308 + 88), state = Load32(session + 0x679F8);
        return state >= 4 && state < 10 ? session : 0;
    }

    // Takes an element (12 bytes: +4 and +8 its neighbours) of the array in
    // the TLS slot out, with all behind it.
    uint32_t DeleteFrom(PPCContext& ctx, uint8_t* base, uint32_t slot, h3::native::GuestFunction self, h3::native::GuestFunction release)
    {
        uint32_t handle = ctx.r3.u32;
        if (handle == kNone)
            return handle;
        uint32_t element = TlsElement(ctx, slot, handle, 12);
        uint32_t before = Load32(element + 4);
        if (before != kNone)
            Store32(TlsElement(ctx, slot, before, 12) + 8, Load32(element + 8));
        uint32_t after = Load32(element + 8);
        if (after != kNone)
            Store32(TlsElement(ctx, slot, after, 12) + 4, Load32(element + 4));
        Call(ctx, base, self, Load32(element + 8), 1u);
        return Call(ctx, base, release, objects::TlsSlot(ctx, slot), handle);
    }

    // A particle property {u8 +0, +1 inputs, +2 kind, +3 other input, +4
    // function, +24 constant, +28 flags} with the inputs (from `skip`) on.
    double EvaluateProperty(PPCContext& ctx, uint8_t* base, h3::native::GuestFunction evaluate, uint32_t skip)
    {
        uint32_t property = ctx.r3.u32, inputs = ctx.r4.u32 + skip * 4;
        if ((Load8(property + 28) & 0x20) != 0)
            return Real(property + 24);
        ctx.f2.f64 = Real(inputs + Load8(property + 1) * 4);
        ctx.f1.f64 = Real(inputs + Load8(property) * 4);
        Call(ctx, base, evaluate, property + 4);
        double value = ctx.f1.f64;
        uint32_t kind = Load8(property + 2), other = inputs + Load8(property + 3) * 4;
        if (kind == 1)
            return Single(Real(other) + value);
        return kind == 2 ? Single(Real(other) * value) : value;
    }
}

// biped_fall_time_update(r3 object) -> 1: for a biped sub_82347328 and one
// more tick (s8 +682) until the limit of seconds.
H3_REPLACE_INT(82378C68, biped_timer_update, {
    ppc::FlushModeOff flushModeOff(ctx);
    uint32_t object = ctx.r3.u32, header = Header(ctx, object), data = Load32(header + 12);
    if (Load8(header + 3) != 0)
        return 1;
    double ticks = Single(double(int8_t(Load8(data + 682))));
    if (Single(Real(objects::TlsSlot(ctx, 188) + 8) * ticks) < Real(0x8203385C))  // lis -32253 + 14428
    {
        Call(ctx, base, sub_82347328, object, 1u);
        Store8(data + 682, Load8(data + 682) + 1);
    }
    return 1;
})

// actor_grenade_choice_update(r3 actor) -> r3: what sub_820CBA08 chooses for
// its target (+48): s16 +1448 = 1 or 2.
H3_REPLACE_INT(82505078, actor_choice_update, {
    uint32_t handle = ctx.r3.u32, actor = Actor(ctx, handle), target = Load32(actor + 48);
    Store16(actor + 1448, 0);
    Store8(actor + 1446, 0);
    if (target == kNone)
        return handle;
    uint32_t a = Call(ctx, base, sub_820CB910, handle), b = Call(ctx, base, sub_820CB988, handle), c = Call(ctx, base, sub_820CB690, handle);
    GuestFrame frame(ctx, base, 80);
    uint32_t choice = frame.Address(0);
    uint32_t result = Call(ctx, base, sub_820CBA08, choice, uint32_t(int32_t(int16_t(target))), c, b, 1u, a);
    if (Load16(choice) == 2)
        Store16(actor + 1448, Load8(choice + 20) != 0 ? 2 : 1);
    return result;
})

// collision_test_start(r3 .. r7, f1, r9 result) -> bool: sub_822B2578 found
// anything (its three lists: +0, +2052, +4104).
H3_REPLACE_INT(822B24C8, collision_tree_test, {
    uint32_t out = ctx.r9.u32;
    GuestFrame frame(ctx, base, 592);
    uint32_t query = frame.Address(0);
    StoreFloat(query + 20, ctx.f1.f64);
    Store16(query + 8, ctx.r5.u32);
    Store32(query + 12, ctx.r6.u32);
    Store32(query + 16, ctx.r7.u32);
    Store32(query + 24, out);
    Store32(out + 6156, 0);
    Store32(out, 0);
    Store32(query, ctx.r4.u32);
    Store32(query + 4, ctx.r3.u32);
    Store32(out + 2052, 0);
    Store32(out + 4104, 0);
    Store32(query + 28, 0);
    Call(ctx, base, sub_822B2578, query, 0u);
    return int32_t(Load32(out)) > 0 || int32_t(Load32(out + 2052)) > 0 || int32_t(Load32(out + 4104)) > 0 ? 1u : 0u;
})

// unit_stimulus_reset(r3 unit) -> bool: in the states 32, 33 and 712, its
// part (s16 +358) and +1684.
H3_REPLACE_INT(82382198, unit_aiming_reset, {
    uint32_t unit = ctx.r3.u32, state = Load32(Call(ctx, base, sub_82102240, unit) + 4);
    if (state != 32 && state != 33 && state != 712)
        return 0;
    uint32_t data = Data(ctx, unit), part = data + uint32_t(Short(data + 358));
    Store16(part + 32, kNone);
    Store8(part + 34, 0);
    Store8(part + 35, 0);
    StoreFloat(data + 1684, Real(0x8202251C));  // lis -32254 + 9500
    return 1;
})

// network_session_get_privacy() -> +31456 of the established session, while
// it is known (flag 1 of +31452), or 0.
H3_REPLACE_INT(823B1E60, network_session_get_map_status, {
    uint32_t session = EstablishedSession();
    return session != 0 && (Load32(session + 31452) & 1) != 0 ? Load32(session + 31456) : 0u;
})

// network_session_get_mode() -> +20404 of the established session, while it
// is known (flag 1 of +20400), or 0.
H3_REPLACE_INT(823B2060, network_session_get_mode, {
    uint32_t session = EstablishedSession();
    return session != 0 && (Load32(session + 20400) & 1) != 0 ? Load32(session + 20404) : 0u;
})

// logic_peer_is_known(r3 peer) -> bool: sub_823C2C00 takes it with one of the
// 16 used and ready (flags 1, 2; 36 bytes, 0x82809F38).
H3_REPLACE_INT(823C0E60, network_peer_is_usable, {
    uint32_t peer = ctx.r3.u32;
    constexpr uint32_t kPeers = 0x82809E78;  // lis -32127 - 24968
    bool up = Load8(kPeers + 953) != 0;
    for (uint32_t i = 0; i < 16; ++i)
    {
        if (up && (Load8(kPeers + 192 + i * 36) & 3) == 3 && True(Call(ctx, base, sub_823C2C00, i, peer)))
            return 1;
    }
    return 0;
})

// widget_get_controller(r3 widget {.., u64 +72 bits}) -> the one of the four
// it is for (sub_82489948), 255 for all, or NONE.
H3_REPLACE_INT(82489A40, widget_get_controller, {
    uint32_t widget = ctx.r3.u32;
    int count = __builtin_popcount(Load32(widget + 76) & 0xF);
    if (count == 1)
        return Call(ctx, base, sub_82489948, widget);
    return count == 4 ? 255u : kNone;
})

// object_count_variables(r3 object, r4 kind) -> s16: its parts (sub_8232E920,
// 12 bytes {object, s16, definition}) without the flag 0x800, with one.
H3_REPLACE_INT(8251B4B8, object_count_variables, {
    uint32_t object = ctx.r3.u32, kind = ctx.r4.u32;
    GuestFrame frame(ctx, base, 832);
    uint32_t count = frame.Address(0), parts = frame.Address(16);
    Store16(count, 0);
    Call(ctx, base, sub_8232E920, object, parts, count, 64u, 0u);
    int32_t total = Short(count), found = 0;
    for (int32_t i = 0; i < total; ++i)
    {
        uint32_t part = parts + uint32_t(i) * 12;
        if ((Load32(Load32(part + 8)) & 0x800) != 0)
            continue;
        if (Call(ctx, base, sub_8251AEF8, Load32(part), uint32_t(Short(part + 4)), kind) != kNone)
            ++found;
    }
    return uint32_t(found);
})

// animation_events_update(r3 channel {.., u16 +12 flags, +20 speed}, ..) ->
// r3: sub_822FBD90; whole frames at other speeds than the tick rate's.
H3_REPLACE_INT(822FB608, animation_frames_update, {
    ppc::FlushModeOff flushModeOff(ctx);
    uint32_t channel = ctx.r3.u32, flags = Load16(channel + 12), events = Load32(ctx.r1.u32 + 92);  // stack argument
    uint32_t whole = (flags >> 6) & 1;
    double speed = Real(channel + 20);
    if ((flags & 1) != 0 && speed != Real(0x8202251C))  // lis -32254 + 9500
    {
        double rate = Single(double(Short(objects::TlsSlot(ctx, 188) + 4)));
        double off = Single(-std::fma(speed, Real(0x8202AF7C), -rate));  // lis -32253 - 20612
        if (!(std::fabs(off) < Real(0x8202490C)))                        // the same - 26224
            whole = 1;
    }
    const uint32_t a[] = {ctx.r4.u32, ctx.r5.u32, ctx.r6.u32, ctx.r8.u32, ctx.r9.u32, ctx.r10.u32};
    GuestFrame frame(ctx, base, 64);
    Store8(frame.Address(23), whole);  // stack arguments
    Store32(frame.Address(4), 0);
    Store32(frame.Address(12), events);
    return Call(ctx, base, sub_822FBD90, channel, a[0], a[1], a[2], 0u, a[3], a[4], a[5]);
})

// connection_quality_get() -> 1 to 3 by the frames in a second (28, 24), or 0
// for -1.
H3_REPLACE_INT(823B53B8, frame_rate_quality_get, {
    ppc::FlushModeOff flushModeOff(ctx);
    Call(ctx, base, sub_82448D70);
    double time = ctx.f1.f64, rate = Real(0x8202251C);  // lis -32254 + 9500
    if (time > Real(0x820334A8))                        // lis -32253 + 13480
    {
        int32_t frames = int32_t(Call(ctx, base, sub_821A8248));
        rate = Single(Single(double(frames)) / time);
    }
    int32_t whole = ppc::Fctiwz(rate);
    if (whole >= 28)
        return 1;
    if (whole >= 24)
        return 2;
    return whole == -1 ? 0u : 3u;
})

// session_list_find(r3 list, r4 name, r5 {20 byte id} or 0) -> the last of its
// 128 (180 bytes: +12 = 1 in use, +44 name, +124 id) with them, or NONE.
H3_REPLACE_INT(82405210, session_list_find, {
    uint32_t list = ctx.r3.u32, text = ctx.r4.u32, id = ctx.r5.u32, found = kNone;
    GuestFrame frame(ctx, base, 128);
    uint32_t name = frame.Address(0);
    Call(ctx, base, sub_82082070, name, text, 80u);
    Store8(name + 79, 0);
    for (uint32_t i = 0; i < 128; ++i)
    {
        uint32_t entry = list + 44 + i * 180;
        if (Load32(entry - 32) != 1 || Call(ctx, base, sub_8258F280, name, entry, 80u) != 0)
            continue;
        bool same = true;
        for (uint32_t j = 0; id != 0 && same && j < 20; j += 4)
            same = Load32(entry + 80 + j) == Load32(id + j);
        if (same)
            found = i;
    }
    return found;
})

// widget_color_apply(r3 widget, r4, r5 u8 focused) -> r3: times the color
// (sub_82484B50) of its type 0 or 1.
H3_REPLACE_INT(824842C0, widget_color_apply, {
    ppc::FlushModeOff flushModeOff(ctx);
    uint32_t widget = ctx.r3.u32, theme = ctx.r4.u32, focused = True(ctx.r5.u32) ? 1 : 0;
    if (widget == 0 || Load32(widget + 8) > 1)
        return widget;
    GuestFrame frame(ctx, base, 32);
    uint32_t color = Call(ctx, base, sub_82484B50, focused + Load32(widget + 8) * 2, theme, frame.Address(0));
    for (uint32_t i = 0; i < 16; i += 4)
        StoreFloat(widget + 112 + i, Single(Real(widget + 112 + i) * Real(color + i)));
    return color;
})

// light_update_visibility(r3 light, f1 delta) -> r3: advanced, its amount
// (+32, sub_82146870) and flags (u16 +28: 2 nothing to see, 1).
H3_REPLACE_INT(822B4A98, effect_scale_update, {
    ppc::FlushModeOff flushModeOff(ctx);
    uint32_t effect = ctx.r3.u32;
    double none = Real(0x8202251C);  // lis -32254 + 9500
    if (ctx.f1.f64 > none)
        Call(ctx, base, sub_822372A0, effect);
    uint32_t result = Call(ctx, base, sub_82146870, Load32(effect + 4), uint32_t(Load8(effect + 8)), uint32_t(Load16(effect + 10)), effect + 32);
    uint32_t flags = Load16(effect + 28);
    if (result == 0 || (result == 1 && Real(effect + 32) == none))
        flags |= 2;
    else
        flags &= result == 1 ? ~2u : ~3u;
    Store16(effect + 28, flags);
    return result;
})

// unit_dialogue_stop(r3 unit, r4, r5 u8 always) -> r3: the sound (+644) of the
// line (+648), but for the current one (+636) and 113, 585 to 587.
H3_REPLACE_INT(823508A0, unit_sound_stop, {
    uint32_t data = Data(ctx, ctx.r3.u32), sound = Load32(data + 644);
    if (sound == kNone)
        return sound;
    if (!True(ctx.r5.u32))
    {
        uint32_t line = Load32(data + 648);
        if (line == Load32(data + 636) || (line >= 585 && line <= 587) || line == 113)
            return sound;
    }
    uint32_t result = Call(ctx, base, sub_821A35D0, sound);
    Store32(data + 644, kNone);
    Store32(data + 648, kNone);
    return result;
})

// unit_start_animation(r3 unit, r4 .. r7, r9, r10, f1, a u8) -> r3: what
// sub_82357E48 finds, by sub_82357FC0, or 0.
H3_REPLACE_INT(82355E10, unit_start_animation, {
    const uint32_t a[] = {ctx.r3.u32, ctx.r4.u32, ctx.r5.u32, ctx.r6.u32, ctx.r7.u32, ctx.r9.u32, ctx.r10.u32};
    uint32_t mode = Load8(ctx.r1.u32 + 87);  // stack argument
    double blend = ctx.f1.f64;
    GuestFrame frame(ctx, base, 208);
    uint32_t request = frame.Address(16);
    Call(ctx, base, sub_820DCD10, request + 16);
    Call(ctx, base, sub_820DCD10, request + 60);
    Store16(request + 104, 0);
    Store8(frame.Address(7), mode);  // stack arguments
    Store32(frame.Address(12), request);
    ctx.f1.f64 = blend;
    if (!True(Call(ctx, base, sub_82357E48, a[0], a[1], a[2], a[3], a[4], 0u, a[5], a[6])))
        return 0;
    return Call(ctx, base, sub_82357FC0, a[0], request, mode);
})

// network_peer_get_session_id() -> that (+32) of the session of the kind 1 or
// 2 (+20), up and with its own peer known (+40), or 0.
H3_REPLACE_INT(823C24E0, network_peer_get_session_id, {
    constexpr uint32_t kPeers = 0x82809E78;  // lis -32127 - 24968
    if (Load8(kPeers + 953) == 0)
        return 0;
    uint32_t kind = Load32(kPeers + 20), result = 0;
    GuestFrame frame(ctx, base, 16);
    uint32_t found = frame.Address(0);
    Store32(found, 0);
    if (kind == 1)
        result = Call(ctx, base, sub_8208B8A0, found);
    else if (kind == 2)
        result = Call(ctx, base, sub_82094818, found);
    if (!True(result))
        return 0;
    uint32_t session = Load32(found);
    return Load32(session + 0x679F8) != 0 && Load32(session + 40) != kNone ? session + 32 : 0u;
})

// session_find_player(r3 session, r4 {8 byte id}) -> the player (312 bytes:
// +4532) with it, or NONE.
H3_REPLACE_INT(823CA610, session_find_player, {
    uint32_t session = ctx.r3.u32, id = ctx.r4.u32, owner = Load32(session);
    if ((owner != 0 && Load32(owner + 0x679F8) == 0) || Load32(session + 8) == kNone)
        return kNone;
    uint32_t player = Call(ctx, base, sub_823CAC90, session);
    while (player != kNone)
    {
        uint32_t known = session + player * 312 + 4532;
        if (Load32(known) == Load32(id) && Load32(known + 4) == Load32(id + 4))
            break;
        player = Call(ctx, base, sub_823CACE0, session, player);
    }
    return player;
})

// texture_get_size(r3 {texture}, r5 out width, r6 out height) -> bool: by
// sub_8245F090 (+24, +28), or 0 and 0.
H3_REPLACE_INT(8245F0F0, texture_get_size, {
    uint32_t outs[] = {ctx.r5.u32, ctx.r6.u32}, texture = Load32(ctx.r3.u32);
    Store32(outs[0], 0);
    Store32(outs[1], 0);
    if (texture == 0 || texture == kNone)
        return 0;
    GuestFrame frame(ctx, base, 64);
    uint32_t description = frame.Address(0);
    if (!True(Call(ctx, base, sub_8245F090, texture, 0u, description)))
        return 0;
    uint32_t width = Load32(description + 24), height = Load32(description + 28);
    Store32(outs[0], width);
    Store32(outs[1], height);
    return 1;
})

// rasterizer_chain_delete(r3 decal) -> r3: of the array in TLS 564.
H3_REPLACE_INT(82463A38, rasterizer_chain_delete, {
    return DeleteFrom(ctx, base, 564, sub_82463A38, sub_82085528);
})

// rasterizer_chain_delete2(r3) -> r3: of the array in TLS 568.
H3_REPLACE_INT(82464A28, rasterizer_chain_delete2, {
    return DeleteFrom(ctx, base, 568, sub_82464A28, sub_82085528);
})

// actor_stimulus_react_unless_busy(r3 actor) -> 3 or 0: actor_stimulus_react
// (0x82573028), but not with the firing position 27 (sub_820AE5E0).
H3_REPLACE_INT(82573A60, actor_stimulus_react_unless_busy, {
    uint32_t handle = ctx.r3.u32, actor = Actor(ctx, handle), kind = uint32_t(Short(actor + 1168));
    if (kind == kNone || True(Call(ctx, base, sub_823559C8, Load32(actor + 20))))
        return 0;
    if (int16_t(Call(ctx, base, sub_820AE5E0, handle, 27u)) != -1)
        return 0;
    if (kind < 2)
        return Load8(actor + 60) != 0 ? 3u : 0u;
    if (kind == 2)
        Call(ctx, base, sub_8250B490, handle, 2u, uint32_t(Load8(actor + 1166)), 1u);
    return 0;
})

// effect_property_evaluate(r3 property, r4 state {.., +16 inputs}) -> f1.
H3_REPLACE_FLOAT(822B6018, effect_property_evaluate, {
    ppc::FlushModeOff flushModeOff(ctx);
    return float(EvaluateProperty(ctx, base, sub_820EA4F8, 4));
})

// beam_property_evaluate(r3 property, r4 state {.., +12 inputs}) -> f1.
H3_REPLACE_FLOAT(822B7830, beam_property_evaluate, {
    ppc::FlushModeOff flushModeOff(ctx);
    return float(EvaluateProperty(ctx, base, sub_820EA4F8, 3));
})

// film_status_get() -> 0 to 2, +20404 of the session of the class 2; 3 for
// one of the class 1 at 0; or 4.
H3_REPLACE_INT(824795F8, session_kind_get, {
    if (!True(Call(ctx, base, sub_8208C7E8)))
        return 4;
    uint32_t kind = Call(ctx, base, sub_823B3110), mode = Call(ctx, base, sub_823B2060);
    if (kind == 2)
        return mode <= 2 ? mode : 4u;
    return kind == 1 && mode == 0 ? 3u : 4u;
})

// actor_vehicle_weapon_choose(r3 actor) -> r3: the one of its vehicle's
// (+1360) parts sub_8251A4F8 chooses, to sub_8251A178; or NONE.
H3_REPLACE_INT(8251A2D0, actor_vehicle_part_choose, {
    uint32_t handle = ctx.r3.u32, actor = Actor(ctx, handle);
    GuestFrame frame(ctx, base, 864);
    uint32_t count = frame.Address(0), choice = frame.Address(16), parts = frame.Address(64);
    uint32_t vehicle = Load32(actor + 1360);
    Store16(count, 0);
    Call(ctx, base, sub_8232E920, vehicle, parts, count, 64u, 0u);
    uint32_t result = Call(ctx, base, sub_8251A4F8, handle, Load32(actor + 1360), parts, uint32_t(Load16(count)), choice);
    if (True(result))
    {
        ctx.f1.f64 = Real(choice + 36);
        Call(ctx, base, sub_8251A178, handle, Load32(choice), uint32_t(Load16(choice + 4)), 0u, 0u);
    }
    else if (Load16(actor + 1374) != 0xFFFF)
    {
        ctx.f1.f64 = Real(0x8202251C);  // lis -32254 + 9500
        Call(ctx, base, sub_8251A178, handle, kNone, kNone, 0u, 0u);
    }
    return result;
})

// effect_parts_mark(r3 effect) -> r3: flag 1 (u8 +2) on each of its parts
// (TLS 136: +72; TLS 200, 20 bytes: next +8), with sub_822388A0.
H3_REPLACE_INT(82238A60, effect_parts_mark, {
    uint32_t handle = ctx.r3.u32, array = objects::TlsSlot(ctx, 136), effect = 0, index = handle & 0xFFFF, result = handle;
    if (handle != kNone && int32_t(index) < int32_t(Load32(array + 56)))
    {
        uint32_t element = Load32(array + 68) + Load32(array + 36) * index;
        int32_t salt = Short(element);
        if (salt != 0 && salt == int32_t(handle) >> 16)
            effect = element;
    }
    GuestFrame frame(ctx, base, 48);  // sub_822388A0 sends what is on the stack
    for (uint32_t part = Load32(effect + 72); part != kNone;)
    {
        uint32_t element = TlsElement(ctx, 200, part, 20);
        Store8(element + 2, Load8(element + 2) | 1);
        result = Call(ctx, base, sub_822388A0, handle, part);
        part = Load32(element + 8);
    }
    return result;
})

// rumble_start(r3 source, r4 index, r5 out) -> r3: for the kind 2 (u8 +57)
// whether sub_821040B0 has it; filled in by sub_821058A0.
H3_REPLACE_INT(8225F738, surface_query_start, {
    uint32_t source = ctx.r3.u32, index = ctx.r4.u32, out = ctx.r5.u32, known = 1;
    if (Load8(source + 57) == 2 && index < 8192)
    {
        uint32_t key = (index << 16) | 0x60000000 | uint32_t(Short(source + 58));
        known = Call(ctx, base, sub_821040B0, uint32_t(int32_t(int8_t(Load8(source + 56)))), kNone, 0u, key);
    }
    if (out == 0)
        return 0;
    GuestFrame frame(ctx, base, 64);
    Store32(frame.Address(4), index);  // stack arguments
    Store32(frame.Address(20), 0);
    Store32(frame.Address(12), 0);
    ctx.f1.f64 = Real(source + 60);
    ctx.f2.f64 = Real(0x8202251C);  // lis -32254 + 9500
    return Call(ctx, base, sub_821058A0, out, kNone, uint32_t(int32_t(int8_t(Load8(source + 56)))), Load32(source + 52), 0u, 0u, True(known) ? 0u : 1u, Load32(source + 48));
})
