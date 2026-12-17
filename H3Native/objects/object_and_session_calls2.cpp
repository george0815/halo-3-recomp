// Sessions, animations, particles and paths: callers of a few functions
// (docs/ROADMAP.md 6.4; addresses 8222-8255). Plain H3_REPLACE_INT / _FLOAT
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

PPC_EXTERN_FUNC(sub_820807A0);
PPC_EXTERN_FUNC(sub_820844F0);
PPC_EXTERN_FUNC(sub_82085528);
PPC_EXTERN_FUNC(sub_82088CD0);
PPC_EXTERN_FUNC(sub_8208AF98);
PPC_EXTERN_FUNC(sub_8209B308);
PPC_EXTERN_FUNC(sub_8209CB80);
PPC_EXTERN_FUNC(sub_8209D1A0);
PPC_EXTERN_FUNC(sub_820AB8A0);
PPC_EXTERN_FUNC(sub_820B7EB8);
PPC_EXTERN_FUNC(sub_820B8070);
PPC_EXTERN_FUNC(sub_820B8188);
PPC_EXTERN_FUNC(sub_820D4F60);
PPC_EXTERN_FUNC(sub_820D5040);
PPC_EXTERN_FUNC(sub_820DA2E8);
PPC_EXTERN_FUNC(sub_820DB4C8);
PPC_EXTERN_FUNC(sub_820E2B70);
PPC_EXTERN_FUNC(sub_820F07D0);
PPC_EXTERN_FUNC(sub_82102240);
PPC_EXTERN_FUNC(sub_821105C0);
PPC_EXTERN_FUNC(sub_821215C8);
PPC_EXTERN_FUNC(sub_82167948);
PPC_EXTERN_FUNC(sub_8217C6B0);
PPC_EXTERN_FUNC(sub_8218A520);
PPC_EXTERN_FUNC(sub_8218ECD8);
PPC_EXTERN_FUNC(sub_82191C80);
PPC_EXTERN_FUNC(sub_8222AE28);
PPC_EXTERN_FUNC(sub_82239C80);
PPC_EXTERN_FUNC(sub_8223AFA0);
PPC_EXTERN_FUNC(sub_8224DAC0);
PPC_EXTERN_FUNC(sub_8228E7A8);
PPC_EXTERN_FUNC(sub_8229F7C0);
PPC_EXTERN_FUNC(sub_822FA908);
PPC_EXTERN_FUNC(sub_822FB998);
PPC_EXTERN_FUNC(sub_822FD128);
PPC_EXTERN_FUNC(sub_82355EC8);
PPC_EXTERN_FUNC(sub_8237D8B0);
PPC_EXTERN_FUNC(sub_823B2C80);
PPC_EXTERN_FUNC(sub_823B2D08);
PPC_EXTERN_FUNC(sub_823C0F48);
PPC_EXTERN_FUNC(sub_823C9F90);
PPC_EXTERN_FUNC(sub_823C9FE0);
PPC_EXTERN_FUNC(sub_823D1FB0);
PPC_EXTERN_FUNC(sub_824470D0);
PPC_EXTERN_FUNC(sub_82455920);
PPC_EXTERN_FUNC(sub_824613F0);
PPC_EXTERN_FUNC(sub_82515870);
PPC_EXTERN_FUNC(sub_825182D8);
PPC_EXTERN_FUNC(sub_82556040);
PPC_EXTERN_FUNC(sub_82556108);
PPC_EXTERN_FUNC(sub_8257FBE8);
PPC_EXTERN_FUNC(sub_8258E090);
PPC_EXTERN_FUNC(sub_8258E5C0);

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

    // The established session sub_820844F0 finds, or 0.
    uint32_t FindSession(PPCContext& ctx, uint8_t* base, h3::native::GuestFunction find)
    {
        GuestFrame frame(ctx, base, 16);
        uint32_t found = frame.Address(0);
        Store32(found, 0);
        if (!True(Call(ctx, base, find, found)))
            return 0;
        uint32_t session = Load32(found), state = Load32(session + 0x679F8);
        return state >= 4 && state < 10 ? session : 0;
    }

    void Copy12(uint32_t to, uint32_t from)
    {
        for (uint32_t i = 0; i < 12; i += 4)
            Store32(to + i, Load32(from + i));
    }

    // A script function's evaluated arguments, or 0 while it waits for them.
    uint32_t ScriptArguments(PPCContext& ctx, uint8_t* base, h3::native::GuestFunction evaluate)
    {
        uint32_t definition = Load32(0x8273E758 + uint32_t(int32_t(int16_t(ctx.r3.u16)) * 4));  // lis -32140 - 6312
        uint32_t thread = ctx.r4.u32, first = ctx.r5.u32;
        return Call(ctx, base, evaluate, thread, uint32_t(Load16(definition + 12)), definition + 14, first);
    }

    constexpr uint32_t kIdentity = 0x8203AAC8;  // a matrix, lis -32252 - 21816
}

// script_list_get_greatest(r3 function, r4 thread, r5 first call) -> r3: the script function of a
// list: the greatest s16 +770 of what is in it (sub_820D5040), or 0.
H3_REPLACE_INT(822C7CA0, script_list_get_greatest, {
    uint32_t thread = ctx.r4.u32, arguments = ScriptArguments(ctx, base, sub_8224DAC0);
    if (arguments == 0)
        return 0;
    GuestFrame frame(ctx, base, 112);
    uint32_t iterator = frame.Address(16), greatest = 0;
    Call(ctx, base, sub_820D4F60, Load32(arguments), iterator);
    for (uint32_t item = Call(ctx, base, sub_820D5040, iterator); item != 0; item = Call(ctx, base, sub_820D5040, iterator))
    {
        uint32_t value = Load16(item + 770);
        if (int16_t(value) > int16_t(greatest))
            greatest = value;
    }
    return Call(ctx, base, sub_820AB8A0, thread, greatest << 16);
})

// game_mode_object_notify(r3 ..) -> r3: in the game mode 5 (TLS 128: s8 +20), not at its end
// (sub_820807A0), sub_823D1FB0 for the object of the current one (TLS 384).
H3_REPLACE_INT(823A97C0, game_mode_object_notify, {
    uint32_t event = ctx.r3.u32;
    if (Load8(objects::TlsSlot(ctx, 128) + 20) != 5)
        return event;
    uint32_t result = Call(ctx, base, sub_820807A0);
    if (True(result))
        return result;
    uint32_t current = Call(ctx, base, sub_8229F7C0);
    if (current == kNone)
        return current;
    uint32_t object = Load32(Load32(objects::TlsSlot(ctx, 384) + 68) + ((current << 4) & 0x000FFFF0) + 4);
    return object != kNone ? Call(ctx, base, sub_823D1FB0, object, kNone, event) : object;
})

// network_session_get_film() -> the session's (+31512), once it is known (flag 1 of +31504) and set
// (u8 +31508), or 0.
H3_REPLACE_INT(823B5178, network_session_get_film, {
    uint32_t session = FindSession(ctx, base, sub_820844F0);
    return session != 0 && (Load32(session + 31504) & 1) != 0 && Load8(session + 31508) != 0 ? session + 31512 : 0u;
})

// network_session_get_map_variant() -> the session's (+0x35244), once it is known (flag 1 before it), or 0.
H3_REPLACE_INT(823B5238, network_session_get_map_variant, {
    uint32_t session = FindSession(ctx, base, sub_820844F0);
    return session != 0 && (Load32(session + 20232 + 0x30338) & 1) != 0 ? session + 20232 + 0x3033C : 0u;
})

// network_session_has_waiting_peer(r3 session) -> bool: established, and another peer (280 bytes: +108) is
// not in the state 8.
H3_REPLACE_INT(823CFC80, network_session_has_waiting_peer, {
    uint32_t session = ctx.r3.u32, state = Load32(session + 0x679F8), peers = session + 32;
    if (state < 4 || state >= 10)
        return 0;
    for (uint32_t peer = Call(ctx, base, sub_823C9F90, peers); peer != kNone; peer = Call(ctx, base, sub_823C9FE0, peers, peer))
    {
        if (peer != Load32(peers + 19060) && Load32(peers + peer * 280 + 76) != 8)
            return 1;
    }
    return 0;
})

// projection_get_point(r3 projection {four directions, +96, +104, +108}, r6 out x and y, f1, f2)
// -> r3: the point between them (sub_8218ECD8) on its plane.
H3_REPLACE_INT(8249B610, projection_get_point, {
    ppc::FlushModeOff flushModeOff(ctx);
    uint32_t projection = ctx.r3.u32, out = ctx.r6.u32;
    double f1 = ctx.f1.f64, f2 = ctx.f2.f64;
    GuestFrame frame(ctx, base, 96);
    uint32_t between = frame.Address(0), bottom = frame.Address(16), top = frame.Address(32);
    Call(ctx, base, sub_8218ECD8, projection, projection + 16, 0u, top);
    ctx.f1.f64 = f1;
    Call(ctx, base, sub_8218ECD8, projection + 48, projection + 32, 0u, bottom);
    ctx.f1.f64 = f2;
    Call(ctx, base, sub_8218ECD8, top, bottom, 0u, between);
    uint32_t result = Call(ctx, base, sub_8209B308, between);
    double depth = Single(Real(projection + 96) + Real(between + 8));
    double y = Single(Real(projection + 108) * Real(between + 4)), x = Single(Real(projection + 104) * Real(between));
    StoreFloat(out + 4, Single(y / depth));
    StoreFloat(out, Single(x / depth));
    return result;
})

// actor_path_direction_update(r3 actor) -> r3: where it looks (+2056) at its goal (28 bytes, +1912: the
// one s8 +1899), from its target's head, its own, or +856.
H3_REPLACE_INT(825157B0, actor_path_direction_update, {
    uint32_t actor = Actor(ctx, ctx.r3.u32);
    GuestFrame frame(ctx, base, 48);
    uint32_t from = frame.Address(0);
    uint32_t near = Load8(actor + 825);
    Store32(actor + 1720, Load32(actor + 1720) | 1);
    if (near != 0)
    {
        uint32_t object = Load32(actor + 904);
        Call(ctx, base, sub_820B8070, object != kNone ? object : Load32(actor + 20), from);
    }
    else
        Copy12(from, actor + 856);
    uint32_t goal = actor + 1836 + uint32_t(int32_t(int8_t(Load8(actor + 1899)))) * 28 + 76;
    return Call(ctx, base, sub_820B8188, from, goal, actor + 2056);
})

// animation_choose(r3 out {s16, s16}, r4 state, r5 mode, r6 weapon, r7 name) -> r3: of the
// state's mode and weapon (+136, +140) for NONE and 226; by animation_find,
// or sub_821215C8.
H3_REPLACE_INT(8228E8C0, animation_choose, {
    uint32_t out = ctx.r3.u32, state = ctx.r4.u32, mode = ctx.r5.u32, weapon = ctx.r6.u32, name = ctx.r7.u32;
    Store16(out, kNone);
    Store16(out + 2, kNone);
    if (mode == 226 || mode == kNone)
        mode = Load32(state + 136);
    if (weapon == 226 || weapon == kNone)
        weapon = Load32(state + 140);
    GuestFrame frame(ctx, base, 64);
    uint32_t found = Call(ctx, base, sub_8228E7A8, frame.Address(0), state, mode, weapon, name);
    uint32_t graph = Load16(found), index = Load16(found + 2);
    Store16(out + 2, index);
    Store16(out, graph);
    if (index >= 0x8000)
    {
        found = Call(ctx, base, sub_821215C8, frame.Address(0), state, mode, weapon, name);
        graph = Load16(found);
        index = Load16(found + 2);
        Store16(out, graph);
        Store16(out + 2, index);
    }
    return out;
})

// unit_animation_has_ended(r3 unit, r4) -> bool: its animation is at its end, or sub_8237D8B0 and
// start it again.
H3_REPLACE_INT(8237D7F0, unit_animation_has_ended, {
    ppc::FlushModeOff flushModeOff(ctx);
    uint32_t unit = ctx.r3.u32, next = ctx.r4.u32;
    uint32_t known = Call(ctx, base, sub_82355EC8, unit);
    if (known == 0)
        return 1;
    uint32_t channel = Call(ctx, base, sub_82102240, unit, known);
    double speed = Real(0x8202251C);  // lis -32254 + 11704 - 2204
    if (Load8(channel + 17) != 0 && Load32(channel) != kNone && Load16(channel + 10) < 0x8000)
        speed = Real(channel + 28);
    Call(ctx, base, sub_822FB998, channel);
    if (!(Single(ctx.f1.f64 * speed) > Real(0x82022DB8)))  // lis -32254 + 11704
        return 1;
    Call(ctx, base, sub_822FA908, channel);
    Call(ctx, base, sub_8237D8B0, unit, next);
    return 0;
})

// rasterizer_buffer_fill(r3, r4, r5 {size, ..}) -> bool: in both (sub_8218A520, sub_82455920),
// with the rasterizer up (0x82949AD8, sub_82191C80).
H3_REPLACE_INT(824556F8, rasterizer_buffer_fill, {
    uint32_t buffer = ctx.r3.u32, kind = ctx.r4.u32, source = ctx.r5.u32;
    if (source == 0 || Load32(source) == 0 || Load32(0x82949AD8) == 1)  // lis -32107 - 25908 + 12
        return 0;
    if (!True(Call(ctx, base, sub_82191C80)))
        return 0;
    uint32_t result = Call(ctx, base, sub_8218A520, buffer, kind, source);
    result &= Call(ctx, base, sub_82455920, buffer, kind) & 0xFF;
    GuestFrame frame(ctx, base, 48);
    Store32(frame.Address(0), kNone);
    Call(ctx, base, sub_82167948, 0u, frame.Address(0));
    return result;
})

// decal_delete(r3 decal, r4 u8 all) -> r3: out of its chain (TLS 544, 20 bytes: +4 and
// +8 its neighbours), with all behind it, and deleted.
H3_REPLACE_INT(824613F0, decal_delete, {
    uint32_t handle = ctx.r3.u32, all = ctx.r4.u32;
    if (handle == kNone)
        return handle;
    uint32_t element = TlsElement(ctx, 544, handle, 20);
    uint32_t before = Load32(element + 4);
    if (before != kNone)
        Store32(TlsElement(ctx, 544, before, 20) + 8, Load32(element + 8));
    uint32_t after = Load32(element + 8);
    if (after != kNone)
        Store32(TlsElement(ctx, 544, after, 20) + 4, Load32(element + 4));
    if (True(all))
        Call(ctx, base, sub_824613F0, Load32(element + 8), 1u);
    return Call(ctx, base, sub_82085528, objects::TlsSlot(ctx, 544), handle);
})

// first_person_camera_matrix_update(r3 user) -> r3: the matrix (+9200 of its 9264 bytes in TLS 728) of its
// camera (sub_82088CD0), by that at +4520 when it is on; or none.
H3_REPLACE_INT(82474F30, first_person_camera_matrix_update, {
    uint32_t user = ctx.r3.u32, data = objects::TlsSlot(ctx, 728) + user * 9264, matrix = data + 9200;
    uint32_t camera = Call(ctx, base, sub_82088CD0, user);
    if (camera == 0)
        return Call(ctx, base, sub_8258E090, matrix, kIdentity, 52u);
    uint32_t result = Call(ctx, base, sub_820F07D0, matrix, camera + 40, camera + 52);
    Copy12(matrix + 40, camera);
    if (Load32(data + 4516) != kNone && (Load32(data + 48) & 0x10) != 0)
        result = Call(ctx, base, sub_8209D1A0, matrix, data + 4520, matrix);
    return result;
})

// text_draw_with_fonts(r3, r4, r5, r6 out u8 or 0, r7 language) -> r3: sub_8257FBE8 with the
// fonts (0x83142B38: count, {font, language}) for it.
H3_REPLACE_INT(82487390, text_draw_with_fonts, {
    uint32_t a = ctx.r3.u32, b = ctx.r4.u32, c = ctx.r5.u32, out = ctx.r6.u32, language = ctx.r7.u32;
    constexpr uint32_t kFonts = 0x83142B38;  // lis -31980 + 11064
    GuestFrame frame(ctx, base, 1056);
    uint32_t drawer = frame.Address(0), fonts = frame.Address(16), count = 0;
    Store32(drawer + 12, 0);
    Store32(drawer, 0x820584E8);  // lis -32250 - 31512
    int32_t total = int32_t(Load32(kFonts));
    for (int32_t i = 0; i < total; ++i)
    {
        uint32_t font = kFonts + 4 + uint32_t(i) * 8, known = Load32(font + 4);
        if (known == kNone || known == language)
            Store32(fonts + count++ * 4, Load32(font));
    }
    Store32(drawer + 4, count);
    Store32(drawer + 8, fonts);
    uint32_t result = Call(ctx, base, sub_8257FBE8, drawer, a, b, c);
    if (out != 0)
        Store8(out, (Load32(drawer + 12) >> 1) & 1);
    return result;
})

// effect_start_first_waiting(r3) -> r3: sub_8222AE28 for the first waiting (56 bytes, TLS 172: +3576,
// u8 +4) of the effects (TLS 332).
H3_REPLACE_INT(8222AFB0, effect_start_first_waiting, {
    uint32_t state = objects::TlsSlot(ctx, 172), result = ctx.r3.u32;
    int32_t count = int32_t(Load32(state + 4));
    for (int32_t i = 0; i < count; ++i)
    {
        uint32_t entry = state + 3576 + uint32_t(i) * 56;
        if (Load8(entry + 4) == 0 || Load32(entry) == kNone)
            continue;
        uint32_t effect = TlsElement(ctx, 332, Load32(entry), 1124);
        result = Call(ctx, base, sub_8222AE28, uint32_t(int32_t(int8_t(Load8(effect + 1122)))), uint32_t(Short(effect + 1120)), Load32(effect + 1108),
                      effect + 1068, effect + 1064);
        Store8(entry + 4, 0);
        break;
    }
    return result;
})

// screen_safe_offset_get() -> f1: the screen's share (1 - width / height * a constant, at least 0)
// times the time step (TLS 184).
H3_REPLACE_FLOAT(822401D8, screen_safe_offset_get, {
    ppc::FlushModeOff flushModeOff(ctx);
    uint32_t screen = Call(ctx, base, sub_824470D0);
    double width = 640, height = 480;
    if (Load32(screen + 12) != 0)
    {
        width = int16_t(Load32(0x8273A248));  // lis -32140 - 23992
        height = int16_t(Load32(0x8273A24C));
    }
    double share = Single(-(Single(width / height) * Real(0x82058894) - Real(0x820221FC)));  // lis -32250 - 30572
    double least = Real(0x8202251C);                                                      // lis -32254 + 9500
    if (!(share > least))
        share = least;
    share = Single(share * Real(0x82022DC0));  // lis -32254 + 11712
    return float(Single(share * Real(objects::TlsSlot(ctx, 184))));
})

// animation_state_initialize(r3 state, r4, r5 kind) -> r3: no graph, animation, mode or weapon; for
// the kinds 0 to 2 sub_822FD128 with their table (300 bytes, 0x8279D458).
H3_REPLACE_INT(8228E0E0, animation_state_initialize, {
    uint32_t state = ctx.r3.u32, owner = ctx.r4.u32, kind = ctx.r5.u32;
    Store32(state + 120, owner);
    Call(ctx, base, sub_820DB4C8, state);
    uint32_t result = Call(ctx, base, sub_820DB4C8, state + 52);
    double none = Real(0x8202251C);  // lis -32254 + 9500
    Store32(state + 124, kNone);
    Store16(state + 128, 0);
    Store16(state + 130, 0);
    StoreFloat(state + 104, none);
    Store16(state + 114, 0);
    StoreFloat(state + 108, none);
    for (uint32_t i = 132; i < 164; i += 4)
        Store32(state + i, kNone);
    Store32(state + 116, kind);
    if (kind <= 2)
        result = Call(ctx, base, sub_822FD128, state, state + 176, 0x8279D458u + kind * 300);  // lis -32134 - 11176
    return result;
})

// network_player_profile_update(r3 player) -> r3: sub_823B2D08 with the profile sub_823B2C80 has for its
// controller (2512 bytes, 0x831401E8: s16 +2).
H3_REPLACE_INT(823C1088, network_player_profile_update, {
    uint32_t player = ctx.r3.u32, controller = uint32_t(Short(0x831401EA + player * 2512));  // lis -31980 + 490
    if (controller == kNone)
        return player;
    GuestFrame frame(ctx, base, 320);
    uint32_t id = frame.Address(0), size = frame.Address(4), profile = frame.Address(16);
    Call(ctx, base, sub_8258E5C0, profile, 0u, 200u);
    Call(ctx, base, sub_8258E5C0, frame.Address(216), 0u, 72u);
    Store32(frame.Address(252), kNone);
    Store32(frame.Address(248), kNone);
    Store32(size, 0);
    Store32(id, kNone);
    uint32_t result = Call(ctx, base, sub_823B2C80, controller, id, profile, size);
    if (!True(result))
        return result;
    uint32_t peer = Call(ctx, base, sub_823C0F48, player);
    return Call(ctx, base, sub_823B2D08, controller, player, profile, peer);
})

// network_saves_check_players(r3) -> r3: clears each of the four (2336 bytes, 0x83090D60) whose player
// is out (sub_8208AF98), or is another by now (u64 +8, 0x82F283C8).
H3_REPLACE_INT(823C5A68, network_saves_check_players, {
    uint32_t result = ctx.r3.u32;
    constexpr uint32_t kSaves = 0x83090D60;  // lis -31991 + 3392 + 32
    for (uint32_t save = kSaves; save != kSaves + 4 * 2336; save += 2336)
    {
        if (Load8(save) == 0)
            continue;
        uint32_t player = 0x831401E8 + Load32(save + 4) * 2512;  // lis -31980 + 488
        result = Call(ctx, base, sub_8208AF98, player);
        if (True(result))
        {
            int32_t controller = Short(player + 2);
            uint32_t id[] = {0, 0};
            for (uint32_t i = 0; i < 2 && controller >= 0 && controller < 4; ++i)
                id[i] = Load32(0x82F283C8 + 256 + uint32_t(controller) * 392 + i * 4);  // lis -32013 - 31800
            if (Load32(save + 8) == id[0] && Load32(save + 12) == id[1])
                continue;
        }
        result = Call(ctx, base, sub_8258E5C0, save, 0u, 2336u);
    }
    return result;
})

// frame_time_get_mean() -> f1: the mean of the last 14 frames' times (0x830EA118: +28, the
// next one +24).
H3_REPLACE_FLOAT(82448D70, frame_time_get_mean, {
    ppc::FlushModeOff flushModeOff(ctx);
    constexpr uint32_t kFrames = 0x830EA118;  // lis -31985 - 24296
    int32_t next = int32_t(Load32(kFrames + 24));
    double sum = Real(0x8202251C), count = sum;  // lis -32254 + 11712 - 2212
    for (int32_t i = int16_t((next + 14) % 15); i != next; i = int16_t((i + 14) % 15))
    {
        count = Single(count + Real(0x820221FC));  // the same - 3012
        sum = Single(Single(double(int32_t(Load32(kFrames + 28 + uint32_t(i) * 4)))) + sum);
    }
    if (count > Real(0x82022DC0))
        sum = Single(sum / count);
    return float(sum);
})

// actor_clump_list_objects(r3 object, r4 clump, r5 out 100 of 16 bytes, r6 count s16) -> NONE: its
// tree's (+12, next +8) that sub_82556108 gives more than the clump's +44.
H3_REPLACE_INT(82556040, actor_clump_list_objects, {
    ppc::FlushModeOff flushModeOff(ctx);
    uint32_t object = ctx.r3.u32, clump = ctx.r4.u32, out = ctx.r5.u32, count = ctx.r6.u32;
    uint32_t element = TlsElement(ctx, 160, clump, 264);
    while (object != kNone && Short(count) < 100)
    {
        uint32_t data = Data(ctx, object);
        Call(ctx, base, sub_82556108, object, clump, kNone, out + uint32_t(Short(count)) * 16, 0u);
        if (ctx.f1.f64 > Real(element + 44))
            Store16(count, Load16(count) + 1);
        uint32_t child = Load32(data + 12);
        if (child != kNone)
            Call(ctx, base, sub_82556040, child, clump, out, count);
        object = Load32(data + 8);
    }
    return object;
})

// particle_get_matrix(r3 system, r4 particle, r5 location {.., u16 +2 marker, +12}, r6 out) ->
// r3: its matrix (sub_82239C80), by its marker's; upright with flag 1 (+8).
H3_REPLACE_INT(82239CE8, particle_get_matrix, {
    uint32_t system = ctx.r3.u32, particle = ctx.r4.u32, location = ctx.r5.u32, out = ctx.r6.u32, marker = Load16(location + 2);
    uint32_t result = Call(ctx, base, sub_82239C80, particle, location + 12, out);
    GuestFrame frame(ctx, base, 96);
    uint32_t matrix = frame.Address(0);
    if (marker != 0xFFFF && Load32(system + 48) != kNone)
    {
        Call(ctx, base, sub_8223AFA0, system, marker, matrix);
        result = Call(ctx, base, sub_8209D1A0, matrix, out, out);
    }
    if ((Load16(particle + 8) & 1) != 0)
    {
        Copy12(out + 4, kIdentity + 80);
        Copy12(out + 28, kIdentity + 4);
    }
    return result;
})

// antenna_update(r3 vehicle part, r4 state) -> bool: sub_8217C6B0 moves it, and it still
// turns by more than a limit.
H3_REPLACE_INT(82334470, antenna_update, {
    ppc::FlushModeOff flushModeOff(ctx);
    uint32_t handle = ctx.r3.u32, state = ctx.r4.u32, antenna = TlsElement(ctx, 232, handle, 228);
    uint32_t definition = objects::RawTagAddress(Load32(antenna + 4));
    Call(ctx, base, sub_821105C0, handle, state);
    ctx.f1.f64 = Real(antenna + 188);
    Call(ctx, base, sub_8217C6B0, antenna + 124, antenna + 136, antenna + 164, antenna + 176, 0u, Load32(definition + 108), state);
    double limit = Real(0x8202490C);  // lis -32254 + 18700
    double amount = int16_t(Load32(state)) == 0 ? Real(state + 68) : Real(state + 100);
    if (!(amount > limit))
        return 0;
    double x = Real(state + 104), y = Real(state + 108);
    return Single(x * x + Single(y * y)) > Real(0x82000A6C) ? 1u : 0u;  // lis -32256 + 2668
})

// network_session_get_seeds(r3 out, r4 out) -> bool: both of the session's numbers (+20532, +20536),
// once they are known (flag 1 of +20528).
H3_REPLACE_INT(823B4E98, network_session_get_seeds, {
    uint32_t first = ctx.r3.u32, second = ctx.r4.u32;
    uint32_t session = FindSession(ctx, base, sub_820844F0);
    if (session == 0 || (Load32(session + 20528) & 1) == 0)
        return 0;
    Store32(first, Load32(session + 20532));
    Store32(second, Load32(session + 20536));
    return 1;
})

// biped_slide(r3 object, r4 movement {.., +12 velocity}) -> r3: the biped (flag 16 of
// u16 +1096) moved by it for a tick (TLS 188: +8).
H3_REPLACE_INT(82378A28, biped_slide, {
    ppc::FlushModeOff flushModeOff(ctx);
    uint32_t object = ctx.r3.u32, movement = ctx.r4.u32, data = Data(ctx, object);
    if ((Load16(data + 1096) & 0x10) == 0)
        return object;
    Call(ctx, base, sub_820DA2E8, object);
    double speed = Single(ctx.f1.f64 * Real(objects::RawTagAddress(Load32(data)) + 720));
    GuestFrame frame(ctx, base, 64);
    uint32_t position = frame.Address(0), location = frame.Address(16);
    Call(ctx, base, sub_8209CB80, object, position, location);
    double step = Single(Real(objects::TlsSlot(ctx, 188) + 8) * speed);
    for (uint32_t i = 0; i < 12; i += 4)
        StoreFloat(position + i, Single(Real(movement + 12 + i) * step + Real(position + i)));
    return Call(ctx, base, sub_820E2B70, object, position, location);
})

// network_session_mode_has_map() -> bool: the established session's mode has a map (+20408, u8 +20416);
// also while it is not known.
H3_REPLACE_INT(823B2110, network_session_mode_has_map, {
    uint32_t session = EstablishedSession();
    if (session == 0 || (Load32(session + 20400) & 1) == 0)
        return 1;
    return Load32(session + 20408) != 0 || Load8(session + 20416) != 0 ? 1u : 0u;
})

// actor_path_check_end(r3 actor) -> bool: on a path (u8 +1836, u16 +1828 1) it is at the end (s8
// +1899 of +1898), or sub_82515870 says so; then sub_825182D8.
H3_REPLACE_INT(82515A18, actor_path_check_end, {
    uint32_t handle = ctx.r3.u32, actor = Actor(ctx, handle), result = 0;
    if (Load8(actor + 1836) == 0 || Load16(actor + 1828) != 1)
        return 0;
    if (int8_t(Load8(actor + 1899)) >= int8_t(Load8(actor + 1898)))
        result = 1;
    else
    {
        Call(ctx, base, sub_820B7EB8, handle);
        result = Call(ctx, base, sub_82515870, handle);
    }
    if (True(result))
        Call(ctx, base, sub_825182D8, handle, 1u);
    return result;
})
