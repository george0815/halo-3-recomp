// Script functions over object lists, sessions and their peers, widgets,
// exposure, fades (docs/ROADMAP.md 6.4; addresses 821F-825A). Plain
// H3_REPLACE_INT / _FLOAT (replace.h) that store directly, in the original's
// order (missed_stores.h). Names are guesses ("name unconfirmed").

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

PPC_EXTERN_FUNC(sub_820857A8);
PPC_EXTERN_FUNC(sub_82087DD8);
PPC_EXTERN_FUNC(sub_82089550);
PPC_EXTERN_FUNC(sub_8208DC48);
PPC_EXTERN_FUNC(sub_820952D8);
PPC_EXTERN_FUNC(sub_82098C90);
PPC_EXTERN_FUNC(sub_8209D1A0);
PPC_EXTERN_FUNC(sub_820AB8A0);
PPC_EXTERN_FUNC(sub_820DF8C0);
PPC_EXTERN_FUNC(sub_820EDA90);
PPC_EXTERN_FUNC(sub_8210B210);
PPC_EXTERN_FUNC(sub_8210EE80);
PPC_EXTERN_FUNC(sub_82116558);
PPC_EXTERN_FUNC(sub_82120488);
PPC_EXTERN_FUNC(sub_82146870);
PPC_EXTERN_FUNC(sub_8219A540);
PPC_EXTERN_FUNC(sub_821BFA40);
PPC_EXTERN_FUNC(sub_821F5CA8);
PPC_EXTERN_FUNC(sub_8221D6C0);
PPC_EXTERN_FUNC(sub_82237AF0);
PPC_EXTERN_FUNC(sub_8223AFA0);
PPC_EXTERN_FUNC(sub_8224DAC0);
PPC_EXTERN_FUNC(sub_822AC8E0);
PPC_EXTERN_FUNC(sub_822BA710);
PPC_EXTERN_FUNC(sub_822BA858);
PPC_EXTERN_FUNC(sub_822FC408);
PPC_EXTERN_FUNC(sub_823A1600);
PPC_EXTERN_FUNC(sub_823B4E98);
PPC_EXTERN_FUNC(sub_823C9F90);
PPC_EXTERN_FUNC(sub_823C9FE0);
PPC_EXTERN_FUNC(sub_824858D8);
PPC_EXTERN_FUNC(sub_825065E0);
PPC_EXTERN_FUNC(sub_82511AF8);
PPC_EXTERN_FUNC(sub_82511FB0);
PPC_EXTERN_FUNC(sub_8251A9D8);
PPC_EXTERN_FUNC(sub_82559FA0);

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
    uint32_t Header(const PPCContext& ctx, uint32_t object)
    {
        return Load32(objects::TlsSlot(ctx, tls::kObjects) + 68) + ((object << 4) & 0x000FFFF0);
    }
    uint32_t Data(const PPCContext& ctx, uint32_t object) { return Load32(Header(ctx, object) + 12); }


    constexpr uint32_t kZero = 0x8202251C;  // lis -32254 + 9500

    // An element of the data array at Load32(global), `size` bytes each.
    uint32_t Element(uint32_t array, uint32_t handle, uint32_t size)
    {
        return Load32(array + 68) + (handle & 0xFFFF) * size;
    }

    uint32_t TlsElement(const PPCContext& ctx, uint32_t slot, uint32_t handle, uint32_t size)
    {
        return Element(objects::TlsSlot(ctx, slot), handle, size);
    }

    constexpr uint32_t kActorSize = 2700;

    void Store8(uint32_t address, uint32_t value) { h3::GuestRef<uint8_t>(address) = uint8_t(value); }
    void Store16(uint32_t address, uint32_t value) { h3::GuestRef<uint16_t>(address) = uint16_t(value); }
    void Store32(uint32_t address, uint32_t value) { h3::GuestRef<uint32_t>(address) = value; }

    bool True(uint32_t result) { return (result & 0xFF) != 0; }

    constexpr uint32_t kOne = 0x820221FC;  // lis -32254 + 8700

    // A session (+0x679F8) is established or on its way out.
    bool SessionIsEstablished(uint32_t session)
    {
        uint32_t state = Load32(session + 0x679F8);
        return state >= 4 && state < 10;
    }

    // A script function's evaluated arguments, or 0 while it waits for them:
    // its definition (0x8273E758's) has their count (u16 +12) and types (+14).
    uint32_t ScriptArguments(PPCContext& ctx, uint8_t* base, h3::native::GuestFunction evaluate, uint32_t function, uint32_t thread, uint32_t first)
    {
        uint32_t definition = Load32(0x8273E758 + uint32_t(int32_t(int16_t(uint16_t(function))) * 4));  // lis -32140 - 6312
        return Call(ctx, base, evaluate, thread, uint32_t(Load16(definition + 12)), definition + 14, first);
    }

    uint32_t FloatBits(float value)
    {
        uint32_t bits;
        std::memcpy(&bits, &value, sizeof(bits));
        return bits;
    }
}

// transform_matrix_build(r3 transform, r4 parent, r5 out matrix) -> r3: by
// its angles (+80, +84) at its place (+68), in the parent's space.
H3_REPLACE_INT(82239C80, transform_matrix_build, {
    uint32_t transform = ctx.r3.u32, parent = ctx.r4.u32, out = ctx.r5.u32;
    ctx.f1.f64 = Real(transform + 80);
    ctx.f2.f64 = Real(transform + 84);
    ctx.f3.f64 = Real(kZero);
    Call(ctx, base, sub_82116558, out);
    for (uint32_t i = 0; i < 12; i += 4)
        Store32(out + 40 + i, Load32(transform + 68 + i));
    return Call(ctx, base, sub_8209D1A0, parent, out, out);
})

// exposure_scale_get(r3 camera) -> f1: 2 to its +348 less the exposure (TLS
// 224: +12 from the camera's +12 to +16, with +8).
H3_REPLACE_FLOAT(8244CCB8, exposure_scale_get, {
    ppc::FlushModeOff flushModeOff(ctx);
    uint32_t camera = ctx.r3.u32, exposure = objects::TlsSlot(ctx, 224);
    double part = Real(exposure + 12), value = Single(Real(exposure + 16) * part);
    value = Single(Single(Real(kOne) - part) * Real(camera + 12) + value);
    uint64_t two = uint64_t(Load32(0x82001258)) << 32 | Load32(0x8200125C);  // lis -32256 + 4696
    std::memcpy(&ctx.f1.f64, &two, sizeof(two));
    ctx.f2.f64 = Single(Real(camera + 348) - Single(value + Real(exposure + 8)));
    Call(ctx, base, sub_82098C90);
    return float(ctx.f1.f64);
})

// object_is_marked_root(r3 object) -> bool: the top of its parents (+16) is
// one of two objects (0x827374FC, 0x82737500).
H3_REPLACE_INT(82469228, object_is_marked_root, {
    uint32_t object = kNone;
    uint32_t steps = 0;
    for (uint32_t parent = ctx.r3.u32; parent != kNone; parent = Load32(Data(ctx, object) + 16))
    {
        if (++steps > 256)
            return std::nullopt;
        object = parent;
    }
    return object == Load32(0x827374FC) || object == Load32(0x82737500) ? 1u : 0u;  // lis -32141 + 29948
})

// string_id_get_text(r3 string id or NONE, r4 out wide text) -> r3: of the
// user interface's strings (sub_82089550's +28), or empty.
H3_REPLACE_INT(824835A0, string_id_get_text, {
    uint32_t id = ctx.r3.u32, out = ctx.r4.u32;
    Store16(out, 0);
    if (id == kNone)
        return 0;
    uint32_t globals = Call(ctx, base, sub_82089550, id);
    if (globals == 0 || Load32(globals + 28) == kNone)
        return 0;
    return Call(ctx, base, sub_821BFA40, Load32(globals + 28), id, out, 0u);
})

// session_state_flag_get(r3 session) -> u8 +48 in the states (+8) 2, 4, 5, 6
// and 8, else 0.
H3_REPLACE_INT(8239F290, session_state_flag_get, {
    uint32_t state = Load32(ctx.r3.u32 + 8);
    bool known = state == 2 || state == 4 || state == 5 || state == 6 || state == 8;
    return known ? Load8(ctx.r3.u32 + 48) : 0u;
})

// session_is_established_host(r3 owner {+12 session}) -> bool.
H3_REPLACE_INT(823D8C30, session_is_established_host, {
    uint32_t session = Load32(ctx.r3.u32 + 12);
    return SessionIsEstablished(session) && True(Call(ctx, base, sub_823A1600, session)) ? 1u : 0u;
})

// widget_takes_input(r3 widget) -> bool: any of the flags (+104, 64 bits)
// 6, 8, 12, 13, 33 and 35.
H3_REPLACE_INT(82486918, widget_takes_input, {
    return (Load32(ctx.r3.u32 + 108) & 0x3140) != 0 || (Load32(ctx.r3.u32 + 104) & 0xA) != 0 ? 1u : 0u;
})

// string_table_find(r3 key) -> the index among 15 tables (12304 bytes,
// 0x829AE8E4) whose name is the key's, or NONE.
H3_REPLACE_INT(821F56E0, string_table_find, {
    GuestFrame buffer(ctx, base, 304);
    uint32_t name = buffer.Address(0);
    Store8(name, 0);
    Call(ctx, base, sub_821F5CA8, ctx.r3.u32, name);
    for (uint32_t i = 0; i < 15; i++)
        if (Call(ctx, base, sub_8219A540, name, 0x829AE8E4 + i * 12304) == 0)  // lis -32101 - 5952
            return i;
    return kNone;
})

// resource_cache_tick(r3 cache) -> u8: whether sub_820857A8 changed what it
// holds (+208); counts (+196).
H3_REPLACE_INT(8221DD50, resource_cache_tick, {
    uint32_t state = ctx.r3.u32 + 108, held = ctx.r3.u32 + 208;
    GuestFrame buffer(ctx, base, 48);
    uint32_t changed = buffer.Address(0);
    Store8(changed, 0);
    Call(ctx, base, sub_820857A8, state, changed, held);
    if (Load8(state + 92) != 0)
        Store8(state + 92, 0);
    Store32(state + 88, Load32(state + 88) + 1);
    uint32_t result = Load8(changed);
    if (result != 0)
        Call(ctx, base, sub_82087DD8, state, held);
    return result;
})

// effect_marker_get_matrix(r3 effect, r4 marker {u16 +2 node, +12 matrix},
// r5 out) -> the out, with the matrix in the object's (+48) node's space,
// or the marker's own.
H3_REPLACE_INT(822360E0, effect_marker_get_matrix, {
    uint32_t effect = ctx.r3.u32, marker = ctx.r4.u32, out = ctx.r5.u32, node = Load16(marker + 2);
    if (node == 0xFFFF || Load32(effect + 48) == kNone)
        return marker + 12;
    GuestFrame buffer(ctx, base, 80);
    Call(ctx, base, sub_8223AFA0, effect, node, buffer.Address(0));
    Call(ctx, base, sub_8209D1A0, buffer.Address(0), marker + 12, out);
    return out;
})

// session_find_peer_of(r3 membership, r4 machine or NONE) -> the peer with
// it (12 bytes, +19072), or NONE.
H3_REPLACE_INT(823C9C08, session_find_peer_of, {
    uint32_t membership = ctx.r3.u32, machine = ctx.r4.u32;
    if (machine == kNone)
        return kNone;
    uint32_t peer = Call(ctx, base, sub_823C9F90, membership);
    while (peer != kNone && Load32(membership + 19072 + peer * 12) != machine)
        peer = Call(ctx, base, sub_823C9FE0, membership, peer);
    return peer;
})

// session_peers_are_established(r3 membership) -> bool: all (280 bytes: +76)
// in state 8.
H3_REPLACE_INT(823CC8B0, session_peers_are_established, {
    uint32_t membership = ctx.r3.u32;
    for (uint32_t peer = Call(ctx, base, sub_823C9F90, membership); peer != kNone;
         peer = Call(ctx, base, sub_823C9FE0, membership, peer))
        if (Load32(membership + peer * 280 + 76) != 8)
            return 0;
    return 1;
})

// squad_session_is_ready(r3 holder of a session) -> bool.
H3_REPLACE_INT(8246DD68, squad_session_is_ready, {
    uint32_t holder = ctx.r3.u32;
    return True(Call(ctx, base, sub_820952D8, holder)) && SessionIsEstablished(Load32(holder)) ? 1u : 0u;
})

// window_dispose_finished(r3 window) -> r3: of its two screens (+232, +224;
// then +236, +228) those done (u8 +304).
H3_REPLACE_INT(82486030, window_dispose_finished, {
    uint32_t window = ctx.r3.u32, result = window;
    for (uint32_t slot : {232u, 224u, 236u, 228u})
        if (uint32_t screen = Load32(window + slot); screen != 0 && Load8(screen + 304) != 0)
            result = Call(ctx, base, sub_824858D8, window, screen);
    return result;
})

// lobby_countdown_get() -> sub_823B4E98's second number in the game modes
// 0, 2, 3 and 4 (sub_8208DC48), or NONE.
H3_REPLACE_INT(824F2C30, lobby_countdown_get, {
    auto mode = [&] { return Call(ctx, base, sub_8208DC48); };
    if (mode() != 2 && mode() != 3 && mode() != 0 && mode() != 4)
        return kNone;
    GuestFrame buffer(ctx, base, 16);
    Call(ctx, base, sub_823B4E98, buffer.Address(4), buffer.Address(0));
    return True(ctx.r3.u32) ? Load32(buffer.Address(0)) : kNone;
})

// visibility_element_release(r3 state, r4 element) -> r3: its list too, from
// kind 3 (u8 +3).
H3_REPLACE_INT(822AC868, visibility_element_release, {
    uint32_t state = ctx.r3.u32, index = ctx.r4.u32;
    if (Load8(Element(Load32(state), index, 20) + 3) >= 3)
        Call(ctx, base, sub_8221D6C0, Load32(Load32(state + 52)), index);
    return Call(ctx, base, sub_822AC8E0, state, index);
})

// animation_channel_advance_to(r3 channel, r5, r7 the frame's events, f1
// fraction) -> sub_820DF8C0's, at that part of the animation.
H3_REPLACE_INT(822FA9F0, animation_channel_advance_to, {
    uint32_t channel = ctx.r3.u32, events = ctx.r5.u32, data = ctx.r7.u32, animation = 0;
    if (Load16(channel + 10) < 0x8000)
        animation = Call(ctx, base, sub_822FC408, objects::RawTagAddress(Load32(channel)), Load32(channel + 8));
    Call(ctx, base, sub_820EDA90, animation);
    return Call(ctx, base, sub_820DF8C0, channel, ctx.r4.u32, events, 0x820EBB20u, data);  // lis -32241 - 17632
})

// score_entry_compare(r3, r4 entries {u8 valid, +8 score, +16 time}) -> -1
// first before: valid, then the higher score, then the lower time.
H3_REPLACE_INT(82494990, score_entry_compare, {
    uint32_t a = ctx.r3.u32, b = ctx.r4.u32;
    if (Load8(a) == 0)
        return Load8(b) != 0 ? 1u : 0u;
    if (Load8(b) == 0)
        return kNone;
    int32_t scores[] = {int32_t(Load32(a + 8)), int32_t(Load32(b + 8))};
    int32_t times[] = {int32_t(Load32(a + 16)), int32_t(Load32(b + 16))};
    if (scores[0] != scores[1])
        return scores[0] > scores[1] ? kNone : 1u;
    return times[0] < times[1] ? kNone : times[0] > times[1] ? 1u : 0u;
})

// actor_set_conversation_target(r3 actor, r4 target) -> r3: +1456, its count
// (s16 +1460) anew; ends what goes on (+1452).
H3_REPLACE_INT(8255A1B8, actor_set_conversation_target, {
    uint32_t actor = ctx.r3.u32, target = ctx.r4.u32, data = TlsElement(ctx, tls::kActors, actor, kActorSize), result = actor;
    if (Load32(data + 1456) == target)
        return actor;
    if (Load32(data + 1452) != kNone)
        result = Call(ctx, base, sub_82559FA0, actor, target);
    Store32(data + 1456, target);
    Store16(data + 1460, 0);
    return result;
})

// unit_drop_everything(r3 unit) -> NONE: sub_8210B210, and sub_8210EE80 but
// in engine 4 (TLS 128: u8 +20).
H3_REPLACE_INT(8238A458, unit_drop_everything, {
    uint32_t unit = ctx.r3.u32;
    GuestFrame buffer(ctx, base, 32);
    Call(ctx, base, sub_8210B210, unit, 0u, 0u, 0u, 0u, buffer.Address(0));
    if (Load8(objects::TlsSlot(ctx, 128) + 20) != 4)
        Call(ctx, base, sub_8210EE80, unit);
    return kNone;
})

// actor_get_weapon_data(r3 actor, r4 out of 44 bytes) -> bool: of its weapon
// (+1364) and barrel (s16 +1374), zeroed first.
H3_REPLACE_INT(8251A480, actor_get_weapon_data, {
    uint32_t actor = ctx.r3.u32, out = ctx.r4.u32, data = TlsElement(ctx, tls::kActors, actor, kActorSize);
    for (uint32_t i = 0; i < 44; i += 4)
        Store32(out + i, 0);
    uint32_t barrel = Load16(data + 1374);
    return barrel != 0xFFFF ? Call(ctx, base, sub_8251A9D8, actor, Load32(data + 1364), barrel, 0u, out) : 0u;
})

// effect_fade_update(r3 fade, f1 seconds) -> sub_82146870's users: none sets
// the flags 6 (u16 +24), one clears them, more clear flag 1.
H3_REPLACE_INT(822B6D40, effect_fade_update, {
    uint32_t fade = ctx.r3.u32;
    if (ctx.f1.f64 > Real(kZero))
        Call(ctx, base, sub_82237AF0, fade);
    uint32_t users = Call(ctx, base, sub_82146870, Load32(fade + 4), uint32_t(Load8(fade + 8)), uint32_t(Load16(fade + 10)), fade + 28);
    uint32_t flags = Load16(fade + 24);
    Store16(fade + 24, users == 0 ? flags | 6 : users == 1 ? flags & 0xFFF9 : flags & 0xFFFE);
    return users;
})

// script_object_question(r3 function, r4 thread, r5 first call) -> r3: the script
// function: sub_825065E0 of its argument.
H3_REPLACE_INT(822C69D0, script_object_question, {
    uint32_t thread = ctx.r4.u32, arguments = ScriptArguments(ctx, base, sub_8224DAC0, ctx.r3.u32, thread, ctx.r5.u32);
    if (arguments == 0)
        return 0;
    uint32_t value = Call(ctx, base, sub_825065E0, Load32(arguments));
    return Call(ctx, base, sub_820AB8A0, thread, value);
})

// script_objects_distance_to_object(r3 function, r4 thread, r5 first call) -> r3: the script
// function: object_list_distance_to_object.
H3_REPLACE_INT(822BF9D8, script_objects_distance_to_object, {
    uint32_t thread = ctx.r4.u32, arguments = ScriptArguments(ctx, base, sub_8224DAC0, ctx.r3.u32, thread, ctx.r5.u32);
    if (arguments == 0)
        return 0;
    Call(ctx, base, sub_822BA710, Load32(arguments), Load32(arguments + 4));
    return Call(ctx, base, sub_820AB8A0, thread, FloatBits(float(ctx.f1.f64)));
})

// script_ai_strength_count(r3 function, r4 thread, r5 first call) -> r3: the script
// function: sub_82511FB0 of its argument, a s16.
H3_REPLACE_INT(822C6F68, script_ai_strength_count, {
    uint32_t thread = ctx.r4.u32, arguments = ScriptArguments(ctx, base, sub_8224DAC0, ctx.r3.u32, thread, ctx.r5.u32);
    if (arguments == 0)
        return 0;
    uint32_t count = Call(ctx, base, sub_82511FB0, Load32(arguments));
    return Call(ctx, base, sub_820AB8A0, thread, count << 16);
})
