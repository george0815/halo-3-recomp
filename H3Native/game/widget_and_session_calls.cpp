// Widget trees, session questions and small finders
// (docs/ROADMAP.md 6.4; addresses 821F-8254). Plain H3_REPLACE_INT / _FLOAT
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

PPC_EXTERN_FUNC(sub_82080608);
PPC_EXTERN_FUNC(sub_820846A8);
PPC_EXTERN_FUNC(sub_820847D0);
PPC_EXTERN_FUNC(sub_8208A3C0);
PPC_EXTERN_FUNC(sub_8208B7E8);
PPC_EXTERN_FUNC(sub_8208DC48);
PPC_EXTERN_FUNC(sub_8209D1A0);
PPC_EXTERN_FUNC(sub_820AB8A0);
PPC_EXTERN_FUNC(sub_820B7B98);
PPC_EXTERN_FUNC(sub_820DB468);
PPC_EXTERN_FUNC(sub_820DBAD8);
PPC_EXTERN_FUNC(sub_820DCD10);
PPC_EXTERN_FUNC(sub_820F07D0);
PPC_EXTERN_FUNC(sub_82102318);
PPC_EXTERN_FUNC(sub_82103258);
PPC_EXTERN_FUNC(sub_82120B80);
PPC_EXTERN_FUNC(sub_82122200);
PPC_EXTERN_FUNC(sub_82187780);
PPC_EXTERN_FUNC(sub_821F5CA8);
PPC_EXTERN_FUNC(sub_8222D878);
PPC_EXTERN_FUNC(sub_8224DAC0);
PPC_EXTERN_FUNC(sub_8225C1D8);
PPC_EXTERN_FUNC(sub_82290EE0);
PPC_EXTERN_FUNC(sub_82291A38);
PPC_EXTERN_FUNC(sub_822B1EF8);
PPC_EXTERN_FUNC(sub_82361D58);
PPC_EXTERN_FUNC(sub_823B08F8);
PPC_EXTERN_FUNC(sub_823B0980);
PPC_EXTERN_FUNC(sub_823B0B28);
PPC_EXTERN_FUNC(sub_823B5178);
PPC_EXTERN_FUNC(sub_823B5238);
PPC_EXTERN_FUNC(sub_82405210);
PPC_EXTERN_FUNC(sub_8244D4B0);
PPC_EXTERN_FUNC(sub_82482A48);
PPC_EXTERN_FUNC(sub_82484760);
PPC_EXTERN_FUNC(sub_82489840);
PPC_EXTERN_FUNC(sub_82489A40);
PPC_EXTERN_FUNC(sub_8248B298);
PPC_EXTERN_FUNC(sub_8248C258);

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

    // The first of widget and its parents (+16, next +16) of a type (+8), the
    // parents first, or 0.
    uint32_t FindParent(PPCContext& ctx, uint8_t* base, h3::native::GuestFunction resolve, uint32_t widget, uint32_t type)
    {
        for (uint32_t parent = Call(ctx, base, resolve, widget + 16); parent != 0; parent = Call(ctx, base, resolve, parent + 16))
        {
            if (Load32(parent + 8) == type)
                return parent;
        }
        return Load32(widget + 8) == type ? widget : 0;
    }

    // The network session manager {u8 up, .., +88 session}.
    constexpr uint32_t kSessions = 0x82F11308;  // lis -32015 + 4872
}

// session_list_contains(r3 list, r4, r5) -> bool: sub_82405210 finds it,
// inside the lock 50.
H3_REPLACE_INT(82404EB0, session_list_contains, {
    uint32_t list = ctx.r3.u32, key = ctx.r4.u32, other = ctx.r5.u32;
    Call(ctx, base, sub_820846A8, 50u);
    bool found = Load8(list) != 0 && Call(ctx, base, sub_82405210, list, key, other) != kNone;
    Call(ctx, base, sub_820847D0, 50u);
    return found ? 1u : 0u;
})

// session_flag_get() -> flag 1 of the session's (u8 +260) sub_823B5178
// finds; not in a squad, nor in the class 4.
H3_REPLACE_INT(82479EE0, session_flag_get, {
    if (True(Call(ctx, base, sub_823B08F8)) || Call(ctx, base, sub_8208DC48) == 4)
        return 0;
    uint32_t session = Call(ctx, base, sub_823B5178);
    return session != 0 ? Load8(session + 260) & 1 : 0u;
})

// widget_takes_controller(r3 widget, r4 controller) -> bool: either is any
// (255), or it is the widget's.
H3_REPLACE_INT(82489AF0, widget_takes_controller, {
    uint32_t widget = ctx.r3.u32, controller = ctx.r4.u32;
    if (controller == 255 || Call(ctx, base, sub_82489A40, widget, controller) == 255)
        return 1;
    return Call(ctx, base, sub_82489A40, widget) == controller ? 1u : 0u;
})

// widget_find_screen(r3 widget) -> its parent of type 7, itself, or 0.
H3_REPLACE_INT(8248B738, widget_find_screen, {
    return FindParent(ctx, base, sub_82482A48, ctx.r3.u32, 7);
})

// widget_find_list(r3 widget) -> its parent of type 5, itself, or 0.
H3_REPLACE_INT(8248B7A0, widget_find_list, {
    return FindParent(ctx, base, sub_82482A48, ctx.r3.u32, 5);
})

// wide_text_print(r3 text 1024, r4 format, ...) -> r3: by sub_82187780, always
// ended.
H3_REPLACE_INT(82484D20, wide_text_print, {
    uint32_t text = ctx.r3.u32, format = ctx.r4.u32, list = ctx.r1.u32 + 32;
    const uint64_t arguments[] = {ctx.r5.u64, ctx.r6.u64, ctx.r7.u64, ctx.r8.u64, ctx.r9.u64, ctx.r10.u64};
    for (uint32_t i = 0; i < 6; ++i)
        h3::GuestRef<uint64_t>(list + i * 8) = arguments[i];
    GuestFrame frame(ctx, base, 16);
    Call(ctx, base, sub_82187780, text, 1023u, kNone, format, list);
    Store16(text + 2046, 0);
    return text;
})

// widget_set_shown(r3 widget, r4 u8) -> 0: on it (+15) and all below it
// (+28, next +40).
H3_REPLACE_INT(8248C258, widget_set_shown, {
    uint32_t widget = ctx.r3.u32, shown = ctx.r4.u32;
    Store8(widget + 15, shown);
    for (uint32_t child = Call(ctx, base, sub_82482A48, widget + 28); child != 0; child = Call(ctx, base, sub_82482A48, child + 40))
        Call(ctx, base, sub_8248C258, child, shown);
    return 0;
})

// wide_text_has_symbols(r3 text) -> bool: a character of the private area
// 0xE000 to 0xF8FF.
H3_REPLACE_INT(82493258, wide_text_has_symbols, {
    for (uint32_t text = ctx.r3.u32, letter = Load16(text); letter != 0; text += 2, letter = Load16(text))
    {
        if (letter >= 0xE000 && letter <= 0xF8FF)
            return 1;
    }
    return 0;
})

// widget_is_below(r3 widget, r4 other) -> bool: the other is it or one of its
// parents (+16).
H3_REPLACE_INT(8248BE98, widget_is_below, {
    uint32_t widget = ctx.r3.u32, other = ctx.r4.u32;
    if (widget == other)
        return 1;
    for (uint32_t parent = Call(ctx, base, sub_82482A48, widget + 16); parent != 0; parent = Call(ctx, base, sub_82482A48, parent + 16))
    {
        if (parent == other)
            return 1;
    }
    return 0;
})

// network_session_is_host() -> bool: the session is up and its own peer (+44,
// with +40 known) is the host's (+19092).
H3_REPLACE_INT(823A2748, network_session_is_host, {
    if (Load8(kSessions) == 0)
        return 0;
    uint32_t session = Load32(kSessions + 88);
    if (Load32(session + 0x679F8) == 0 || Load32(session + 40) == kNone)
        return 0;
    return Load32(session + 44) == Load32(session + 19092) ? 1u : 0u;
})

// session_player_matches(r3 session, r4 player, r5 {8 byte id}) -> bool: the
// player is in (bits +136), has this id (304 bytes: +144) and 0 after it.
H3_REPLACE_INT(823D5A30, session_player_matches, {
    uint32_t session = ctx.r3.u32, player = ctx.r4.u32, id = ctx.r5.u32;
    uint32_t bit = (player & 0x20) != 0 ? 0u : 1u << (player & 31);
    if ((Load32(session + 136) & bit) == 0)
        return 0;
    uint32_t known = session + player * 304 + 144;
    return Load32(known) == Load32(id) && Load32(known + 4) == Load32(id + 4) && Load8(known + 8) == 0 ? 1u : 0u;
})

// widget_set_enabled(r3 widget, r4 u8) -> 0: on it (+12) and all below it
// but those of type 8.
H3_REPLACE_INT(82489840, widget_set_enabled, {
    uint32_t widget = ctx.r3.u32, enabled = ctx.r4.u32;
    Store8(widget + 12, enabled);
    for (uint32_t child = Call(ctx, base, sub_82482A48, widget + 28); child != 0; child = Call(ctx, base, sub_82482A48, child + 40))
    {
        if (Load32(child + 8) != 8)
            Call(ctx, base, sub_82489840, child, enabled);
    }
    return 0;
})

// widget_is_loaded(r3 widget) -> its flag (u8 +14) and that of all below it.
H3_REPLACE_INT(8248B298, widget_is_loaded, {
    uint32_t widget = ctx.r3.u32, loaded = Load8(widget + 14);
    if (loaded == 0)
        return 0;
    for (uint32_t child = Call(ctx, base, sub_82482A48, widget + 28); child != 0; child = Call(ctx, base, sub_82482A48, child + 40))
        loaded &= Call(ctx, base, sub_8248B298, child) & 0xFF;
    return loaded;
})

// loading_is_recent() -> bool: no more than a limit of seconds since the time
// at 0x82833FE4, if there is one.
H3_REPLACE_INT(82450BC0, loading_is_recent, {
    ppc::FlushModeOff flushModeOff(ctx);
    uint32_t now = Call(ctx, base, sub_82080608), since = Load32(0x82833FE4);  // lis -32125 + 16356
    if (since == kNone)
        return 0;
    double seconds = Single(Single(double(int32_t(now - since))) * Real(0x8203AA78));  // lis -32252 - 21896
    return seconds > Real(0x820242D4) ? 0u : 1u;                                       // lis -32254 + 17108
})

// widget_children_are_loaded(r3 widget) -> bool: widget_is_loaded for all
// right below it but those of type 8.
H3_REPLACE_INT(8248B310, widget_children_are_loaded, {
    uint32_t widget = ctx.r3.u32, loaded = 1;
    for (uint32_t child = Call(ctx, base, sub_82482A48, widget + 28); child != 0; child = Call(ctx, base, sub_82482A48, child + 40))
    {
        if (Load32(child + 8) != 8)
            loaded &= Call(ctx, base, sub_8248B298, child) & 0xFF;
    }
    return loaded;
})

// squad_start_error_get() -> sub_823B0980's, or 7: the squad has as many
// (sub_8208B7E8) as may be in it.
H3_REPLACE_INT(8246B330, squad_start_error_get, {
    uint32_t error = Call(ctx, base, sub_823B0980);
    if (error != 0)
        return error;
    GuestFrame frame(ctx, base, 48);
    uint32_t count = frame.Address(16);
    Store32(count, 0);
    uint32_t limit = Call(ctx, base, sub_823B0B28);
    Store32(frame.Address(12), 0);  // stack arguments
    Store32(frame.Address(4), 0);
    Call(ctx, base, sub_8208B7E8, 0u, 0u, 0u, 0u, 0u, 0u, 0u, count);
    return Load32(count) == limit ? 7u : 0u;
})

// animation_find(r3 out {s16 graph, s16 index}, r4 state, r5, r6, r7 name) ->
// r3: sub_82122200's in its graph (+124), or NONE twice.
H3_REPLACE_INT(8228E7A8, animation_find, {
    uint32_t out = ctx.r3.u32, state = ctx.r4.u32, mode = ctx.r5.u32, weapon = ctx.r6.u32, name = ctx.r7.u32;
    bool graph = Load32(state + 124) != kNone;
    Store16(out, kNone);
    Store16(out + 2, kNone);
    if (!graph)
        return out;
    GuestFrame frame(ctx, base, 80);
    uint32_t found = frame.Address(0);
    Call(ctx, base, sub_820DB468, found, name);
    if (True(Call(ctx, base, sub_82122200, state, found, mode, weapon, name, 0u)))
        Store32(out, Load32(found + 8));
    Call(ctx, base, sub_820DBAD8, found);
    return out;
})

// saving_indicator_is_shown() -> bool: forced (0x83142B34), or less than 500
// ms since the last time (0x828975C4), by the held or the system's clock.
H3_REPLACE_INT(82478FD0, saving_indicator_is_shown, {
    if (Load8(0x83142B34) != 0)  // lis -31980 + 10856 + 204
        return 1;
    uint32_t since = Load32(0x828975C4);  // lis -32119 + 30088 + 60
    uint32_t now = Load8(0x828C447C) != 0 ? Load32(0x828C4480) : Call(ctx, base, sub_82080608);  // lis -32116 + 17532
    return int32_t(now - since) < 500 ? 1u : 0u;
})

// sound_bank_find(r3 path) -> the one of the 8 banks (264 bytes, 0x829DB9C0)
// by its file's name (sub_821F5CA8), or 0.
H3_REPLACE_INT(821F46E8, sound_bank_find, {
    uint32_t path = ctx.r3.u32;
    GuestFrame frame(ctx, base, 272);
    uint32_t name = frame.Address(0);
    Store8(name, 0);
    Call(ctx, base, sub_821F5CA8, path, name);
    for (uint32_t bank = 0x829DB9C0; bank != 0x829DB9C0 + 8 * 264; bank += 264)  // lis -32101 - 5952 + 0x30000 - 12032
    {
        uint32_t i = 0;
        while (Load8(name + i) != 0 && Load8(name + i) == Load8(bank + i))
            ++i;
        if (Load8(name + i) == Load8(bank + i))
            return bank;
    }
    return 0;
})

// structure_iterator_next_near(r3 iterator {item, .., +564 view}) -> r3: the
// next one sub_822B1EF8 takes by its distance (+52, +56).
H3_REPLACE_INT(8222D6C8, structure_iterator_next_near, {
    ppc::FlushModeOff flushModeOff(ctx);
    uint32_t iterator = ctx.r3.u32;
    double scale = Real(0x820242D8);  // lis -32254 + 17112
    uint32_t result = Call(ctx, base, sub_8222D878, iterator);
    while (True(result))
    {
        uint32_t view = Load32(iterator + 564), item = Load32(iterator);
        double radius = Real(view + 76);
        ctx.f2.f64 = Single(std::fma(radius, scale, Real(item + 56)));
        ctx.f1.f64 = Single(Real(item + 52) + radius);
        result = Call(ctx, base, sub_822B1EF8, view + 64, item, 0u, 0u, 0u);
        if (True(result))
            break;
        result = Call(ctx, base, sub_8222D878, iterator);
    }
    return result;
})

// animation_start_by_name(r3 state, r4 .. r9) -> bool: what sub_82102318
// finds, started (sub_82120B80).
H3_REPLACE_INT(8228FF10, animation_start_by_name, {
    const uint32_t a[] = {ctx.r3.u32, ctx.r4.u32, ctx.r5.u32, ctx.r6.u32, ctx.r7.u32, ctx.r8.u32, ctx.r9.u32};
    GuestFrame frame(ctx, base, 128);
    uint32_t request = frame.Address(0);
    Call(ctx, base, sub_820DCD10, request + 16);
    Call(ctx, base, sub_820DCD10, request + 60);
    Store16(request + 104, 0);
    if (!True(Call(ctx, base, sub_82102318, a[0], a[1], a[2], a[3], a[4], a[5], a[6], request)))
        return 0;
    return Call(ctx, base, sub_82120B80, a[0], request);
})

// debug_text_place(r3 {position, forward, up, .., +44 radius}) -> r3:
// its matrix by the local player's (TLS 140: +80), to sub_8244D4B0.
H3_REPLACE_INT(82291AB0, debug_text_place, {
    ppc::FlushModeOff flushModeOff(ctx);
    uint32_t place = ctx.r3.u32;
    GuestFrame frame(ctx, base, 64);
    uint32_t matrix = frame.Address(0);
    Call(ctx, base, sub_820F07D0, matrix, place + 12, place + 24);
    for (uint32_t i = 0; i < 12; i += 4)
        Store32(matrix + 40 + i, Load32(place + i));
    Call(ctx, base, sub_82290EE0, matrix, Load32(objects::TlsSlot(ctx, 140) + 80));
    ctx.f1.f64 = Real(place + 44);
    Call(ctx, base, sub_82291A38);
    ctx.f1.f64 = Single(ctx.f1.f64 * Real(0x8202867C));  // lis -32253 - 31108
    return Call(ctx, base, sub_8244D4B0, 1u, matrix + 40, matrix + 4, matrix + 28);
})

// session_map_get_name(r3, r4 out wide text, r5 size) -> bool: the session's
// (sub_823B5238: +532), by sub_82484760; at most 1024.
H3_REPLACE_INT(824C7440, session_map_get_name, {
    uint32_t out = ctx.r4.u32, size = ctx.r5.u32;
    uint32_t session = Call(ctx, base, sub_823B5238);
    if (session == 0 || Load32(session) == 0 || Load32(session) == 6)
        return 0;
    GuestFrame frame(ctx, base, 2064);
    uint32_t text = frame.Address(0);
    Store16(text, 0);
    if (!True(Call(ctx, base, sub_82484760, Load32(session + 532), 0u, 0u, text)))
        return 0;
    Call(ctx, base, sub_8208A3C0, out, text, size > 1024 ? 1024u : size);
    return 1;
})

// surface_matrix_get(r3, r4, r5, r6 position, r7 forward, r8 out) -> bool:
// what sub_82361D58 finds, by the matrix of these.
H3_REPLACE_INT(8252A068, surface_matrix_get, {
    uint32_t a = ctx.r3.u32, b = ctx.r4.u32, c = ctx.r5.u32, position = ctx.r6.u32, forward = ctx.r7.u32, out = ctx.r8.u32;
    GuestFrame frame(ctx, base, 160);
    uint32_t matrix = frame.Address(0), found = frame.Address(64);
    if (!True(Call(ctx, base, sub_82361D58, a, b, c, 0u, 3u, found)))
        return 0;
    Call(ctx, base, sub_820F07D0, matrix, forward, 0x8203AAE4u);  // lis -32252 - 21816 + 28
    for (uint32_t i = 0; i < 12; i += 4)
        Store32(matrix + 40 + i, Load32(position + i));
    Call(ctx, base, sub_8209D1A0, matrix, found, out);
    return 1;
})

// actor_target_is_gone(r3 actor) -> bool: not while its prop (TLS 92: +2692)
// has no state (TLS 148: u16 +2) and sub_820B7B98 says so.
H3_REPLACE_INT(825484D8, actor_target_is_gone, {
    uint32_t actor = ctx.r3.u32;
    uint32_t prop = Load32(Element(objects::TlsSlot(ctx, 92), actor, 2700) + 2692);
    if (prop == kNone || Load16(Element(objects::TlsSlot(ctx, 148), prop, 392) + 2) != 0)
        return 1;
    return True(Call(ctx, base, sub_820B7B98, actor, prop, 3u)) ? 0u : 1u;
})

// collision_depth_get(r3 query, r4 nearest, r5 farthest, r6 first, r7 second:
// also the position) ->
// f1: sub_8225C1D8's from these starts; nothing found: both 0.
H3_REPLACE_FLOAT(8225C140, collision_depth_get, {
    uint32_t query = ctx.r3.u32, nearest = ctx.r4.u32, farthest = ctx.r5.u32, first = ctx.r6.u32, second = ctx.r7.u32;
    GuestFrame frame(ctx, base, 80);
    uint32_t matrix = frame.Address(0);
    Call(ctx, base, sub_82103258, matrix, 0x8203AAC8u, second);  // lis -32252 - 21816
    StoreFloat(nearest, Real(0x82021694));   // lis -32254 + 9500 - 3720
    StoreFloat(farthest, Real(0x82022024));  // lis -32254 + 9500 - 1272
    Store32(first, 0);
    Store32(second, 0);
    double none = Real(0x8202251C);  // lis -32254 + 9500
    ctx.f1.f64 = none;
    Call(ctx, base, sub_8225C1D8, query, 0u, matrix, nearest, farthest, first, second);
    if (ctx.f1.f64 == none)
    {
        StoreFloat(nearest, none);
        StoreFloat(farthest, none);
    }
    return float(ctx.f1.f64);
})

// script_timer_get(r3 function, r4 thread, r5 first call) -> r3:
// the script function of an index (u16): the real at +4 of the 12 bytes in
// the table of TLS 296.
H3_REPLACE_INT(822C3EA0, script_timer_get, {
    uint32_t definition = Load32(0x8273E758 + uint32_t(int32_t(int16_t(ctx.r3.u16)) * 4));  // lis -32140 - 6312
    uint32_t thread = ctx.r4.u32;
    uint32_t arguments = Call(ctx, base, sub_8224DAC0, thread, uint32_t(Load16(definition + 12)), definition + 14, ctx.r5.u32);
    if (arguments == 0)
        return 0;
    uint32_t value = Load32(Element(objects::TlsSlot(ctx, 296), Load32(arguments), 12) + 4);
    return Call(ctx, base, sub_820AB8A0, thread, value);
})
