// Object trees, emitters, menu list items and their callers
// (docs/ROADMAP.md 6.4; addresses 821F-8257). Plain H3_REPLACE_INT / _FLOAT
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

PPC_EXTERN_FUNC(sub_82081E90);
PPC_EXTERN_FUNC(sub_82085528);
PPC_EXTERN_FUNC(sub_8208B7E8);
PPC_EXTERN_FUNC(sub_820995C8);
PPC_EXTERN_FUNC(sub_8209AED0);
PPC_EXTERN_FUNC(sub_8209B308);
PPC_EXTERN_FUNC(sub_8209CA90);
PPC_EXTERN_FUNC(sub_8209D1A0);
PPC_EXTERN_FUNC(sub_820AB8A0);
PPC_EXTERN_FUNC(sub_820AC7C0);
PPC_EXTERN_FUNC(sub_820C9B58);
PPC_EXTERN_FUNC(sub_820DCD10);
PPC_EXTERN_FUNC(sub_820F07D0);
PPC_EXTERN_FUNC(sub_820F4228);
PPC_EXTERN_FUNC(sub_82102A20);
PPC_EXTERN_FUNC(sub_82107DD8);
PPC_EXTERN_FUNC(sub_8210B210);
PPC_EXTERN_FUNC(sub_8219F058);
PPC_EXTERN_FUNC(sub_821BFEB8);
PPC_EXTERN_FUNC(sub_821F5280);
PPC_EXTERN_FUNC(sub_821F5D50);
PPC_EXTERN_FUNC(sub_822303D0);
PPC_EXTERN_FUNC(sub_8224DAC0);
PPC_EXTERN_FUNC(sub_82261998);
PPC_EXTERN_FUNC(sub_82261D50);
PPC_EXTERN_FUNC(sub_8228E698);
PPC_EXTERN_FUNC(sub_8228E980);
PPC_EXTERN_FUNC(sub_822AE1F8);
PPC_EXTERN_FUNC(sub_822AE338);
PPC_EXTERN_FUNC(sub_822B42B0);
PPC_EXTERN_FUNC(sub_822B5B08);
PPC_EXTERN_FUNC(sub_822FB350);
PPC_EXTERN_FUNC(sub_822FB4B0);
PPC_EXTERN_FUNC(sub_822FC408);
PPC_EXTERN_FUNC(sub_82314990);
PPC_EXTERN_FUNC(sub_8231A698);
PPC_EXTERN_FUNC(sub_82329148);
PPC_EXTERN_FUNC(sub_8233DEA8);
PPC_EXTERN_FUNC(sub_8233DFF8);
PPC_EXTERN_FUNC(sub_8233E100);
PPC_EXTERN_FUNC(sub_8233E1A0);
PPC_EXTERN_FUNC(sub_823556B0);
PPC_EXTERN_FUNC(sub_823557A8);
PPC_EXTERN_FUNC(sub_823559C8);
PPC_EXTERN_FUNC(sub_8236D598);
PPC_EXTERN_FUNC(sub_823A1600);
PPC_EXTERN_FUNC(sub_823D2188);
PPC_EXTERN_FUNC(sub_823F7AE0);
PPC_EXTERN_FUNC(sub_823F7DF0);
PPC_EXTERN_FUNC(sub_8248B648);
PPC_EXTERN_FUNC(sub_8248B7A0);
PPC_EXTERN_FUNC(sub_8248BE98);
PPC_EXTERN_FUNC(sub_8250B490);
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

    // A script function's evaluated arguments, or 0 while it waits for them.
    uint32_t ScriptArguments(PPCContext& ctx, uint8_t* base, h3::native::GuestFunction evaluate)
    {
        uint32_t definition = Load32(0x8273E758 + uint32_t(int32_t(int16_t(ctx.r3.u16)) * 4));  // lis -32140 - 6312
        uint32_t thread = ctx.r4.u32, first = ctx.r5.u32;
        return Call(ctx, base, evaluate, thread, uint32_t(Load16(definition + 12)), definition + 14, first);
    }

    // A menu list's item (+272, 8 bytes {handle, type}, count +268) has an
    // element: it is of type 2.
    bool ListHasElement(uint32_t list, uint32_t index)
    {
        return int32_t(index) >= 0 && int32_t(index) < int32_t(Load32(list + 268)) && Load32(list + index * 8 + 276) == 2;
    }
}

// byte_reader_next_long(r3 reader {.., +6148 next, +6152 left}) -> the next
// little-endian u32; by sub_82314990's bytes over the end of its buffer.
H3_REPLACE_INT(82314A50, byte_reader_next_long, {
    uint32_t reader = ctx.r3.u32;
    int32_t left = int32_t(Load32(reader + 6152)) - 4;
    Store32(reader + 6152, uint32_t(left));
    if (left >= 0)
    {
        uint32_t next = Load32(reader + 6148);
        uint32_t value = __builtin_bswap32(Load32(next));
        Store32(reader + 6148, next + 4);
        return value;
    }
    Store32(reader + 6152, uint32_t(left + 4));
    uint32_t value = Call(ctx, base, sub_82314990, reader);
    for (uint32_t shift = 8; shift < 32; shift += 8)
        value |= Call(ctx, base, sub_82314990, reader) << shift;
    return value;
})

// object_find_in_tree(r3 object) -> it or the first below it (+12, next +8)
// that sub_820F4228 takes, or NONE.
H3_REPLACE_INT(8231A698, object_find_in_tree, {
    uint32_t object = ctx.r3.u32;
    if (True(Call(ctx, base, sub_820F4228, object)))
        return object;
    for (uint32_t child = Load32(Data(ctx, object) + 12); child != kNone; child = Load32(Data(ctx, child) + 8))
    {
        uint32_t found = Call(ctx, base, sub_8231A698, child);
        if (found != kNone)
            return found;
    }
    return kNone;
})

// animation_advance(r3, r4, r5 channel {graph, .., +8 animation}, r9 events,
// f1 .. f3) -> r3: sub_822FB350 for one with a movement (u8 +12 not 255),
// or sub_822FB4B0.
H3_REPLACE_INT(82353DB8, animation_advance, {
    uint32_t owner = ctx.r3.u32, list = ctx.r4.u32, channel = ctx.r5.u32, events = ctx.r9.u32;
    double f1 = ctx.f1.f64, f2 = ctx.f2.f64, f3 = ctx.f3.f64;
    uint32_t animation = 0;
    if (Load16(channel + 10) < 0x8000)
        animation = Call(ctx, base, sub_822FC408, objects::RawTagAddress(Load32(channel)), Load32(channel + 8));
    uint32_t kind = Load8(animation + 12);
    const uint32_t callbacks[] = {Load32(events + 8), Load32(events), Load32(events + 4)};
    GuestFrame frame(ctx, base, 32);
    Store32(frame.Address(4), owner);  // stack argument
    ctx.f1.f64 = f1;
    ctx.f3.f64 = f3;
    if (kind != 255)
    {
        ctx.f2.f64 = f2;
        return Call(ctx, base, sub_822FB350, channel, 0u, 0u, 0u, callbacks[0], callbacks[1], callbacks[2], 0u);
    }
    ctx.f2.f64 = f3;
    return Call(ctx, base, sub_822FB4B0, channel, list, 0u, 0u, callbacks[0], callbacks[1], callbacks[2], 0u);
})

// unit_has_active_stimulus(r3 unit) -> bool: one of its four (28 bytes, at s16
// +354) by sub_823557A8, with what sub_823556B0 says of it.
H3_REPLACE_INT(823559C8, unit_has_active_stimulus, {
    uint32_t unit = ctx.r3.u32;
    GuestFrame frame(ctx, base, 16);
    uint32_t flags = frame.Address(0), result = 0;
    Store8(flags, 0);
    Store8(flags + 1, 0);
    uint32_t data = Data(ctx, unit), entries = data + uint32_t(int32_t(int16_t(Load16(data + 354))));
    Call(ctx, base, sub_823556B0, unit, flags + 1, flags);
    uint32_t first = Load8(flags + 1), second = Load8(flags);
    for (uint32_t i = 0; i < 4; ++i)
    {
        result = Call(ctx, base, sub_823557A8, unit, entries + i * 28, i, first, second);
        if (True(result))
            break;
    }
    return result;
})

// tag_is_unavailable(r3 reference) -> bool: in the game mode 4 (TLS 128: u8
// +20) sub_823D2188 has nothing for it; elsewhere always.
H3_REPLACE_INT(823A9430, tag_is_unavailable, {
    uint32_t tag = Load32(ctx.r3.u32);
    if (tag == kNone)
        return 0;
    if (Load8(objects::TlsSlot(ctx, 128) + 20) != 4)
        return 1;
    return Call(ctx, base, sub_823D2188, tag, kNone, 0u) == kNone ? 1u : 0u;
})

// point_can_see_point(r3 from, r4, r5 to, r6, r7) -> r3: sub_820C9B58 along
// the direction, or 0 for the same point.
H3_REPLACE_INT(8251B5C0, point_can_see_point, {
    ppc::FlushModeOff flushModeOff(ctx);
    uint32_t from = ctx.r3.u32, location = ctx.r4.u32, to = ctx.r5.u32, target = ctx.r6.u32, ignored = ctx.r7.u32;
    GuestFrame frame(ctx, base, 96);
    uint32_t direction = frame.Address(0);
    for (uint32_t i = 0; i < 12; i += 4)
        StoreFloat(direction + i, Single(Real(to + i) - Real(from + i)));
    Call(ctx, base, sub_8209B308, direction);
    if (!(ctx.f1.f64 > Real(0x8202251C)))  // lis -32254 + 9500
        return 0;
    return Call(ctx, base, sub_820C9B58, from, location, target, direction, ignored, ignored, frame.Address(16));
})

// actor_alert_level_get(r3 actor) -> 2 in the state 5 (+1672), or while its
// unit (+20) has an active stimulus, or 0.
H3_REPLACE_INT(82566CF0, actor_alert_level_get, {
    uint32_t actor = TlsElement(ctx, 92, ctx.r3.u32, 2700);
    if (Load32(actor + 1672) == 5)
        return 2;
    uint32_t unit = Load32(actor + 20);
    return unit != kNone && True(Call(ctx, base, sub_823559C8, unit)) ? 2u : 0u;
})

// sound_file_progress_get(r3 name) -> f1: 1 when it is in (state 3), what
// sub_821F5280 says while it is the one loading, or 0.
H3_REPLACE_FLOAT(821F5390, sound_file_progress_get, {
    uint32_t name = ctx.r3.u32;
    GuestFrame frame(ctx, base, 16);
    uint32_t progress = frame.Address(0);
    StoreFloat(progress, Real(0x8202251C));  // lis -32254 + 8700 + 800
    uint32_t state = Call(ctx, base, sub_82081E90, name);
    if (state == 3)
        return objects::LoadFloat(0x820221FC);
    if (state != 2 || !True(Call(ctx, base, sub_821F5D50, 0x829DF245u, name)))  // lis -32098 - 15872 + 12357
        return objects::LoadFloat(0x8202251C);
    Call(ctx, base, sub_821F5280, progress);
    return objects::LoadFloat(progress);
})

// script_object_is_with(r3 function, r4 thread, r5 first call) -> r3: the
// script function sub_82329148 of two objects, a bool.
H3_REPLACE_INT(822C30D8, script_object_is_with, {
    uint32_t thread = ctx.r4.u32, arguments = ScriptArguments(ctx, base, sub_8224DAC0);
    if (arguments == 0)
        return 0;
    uint32_t a = Load32(arguments), b = Load32(arguments + 4), result = 0;
    if (a != kNone && b != kNone)
        result = Call(ctx, base, sub_82329148, a, b);
    return Call(ctx, base, sub_820AB8A0, thread, result << 24);
})

// session_player_is_on_peer(r3 session, r4 {8 byte id} or 0, r5 peer, r6
// slot) -> bool: the peer is in (bits +36), its slot (70 of 4 bytes, +300)
// has a player, of this id (312 bytes, +4532).
H3_REPLACE_INT(823CABF8, session_player_is_on_peer, {
    uint32_t session = ctx.r3.u32, id = ctx.r4.u32, peer = ctx.r5.u32, slot = ctx.r6.u32;
    if ((Load32(session + (uint32_t(int32_t(peer) >> 5) + 9) * 4) & (1u << (peer & 31))) == 0)
        return 0;
    uint32_t player = Load32(session + (peer * 70 + slot + 75) * 4);
    if (player == kNone)
        return 0;
    if (id == 0)
        return 1;
    uint32_t known = session + player * 312 + 4532;
    return Load32(known) == Load32(id) && Load32(known + 4) == Load32(id + 4) ? 1u : 0u;
})

// sleep_group_remove(r3 groups, r4 group) -> r3: out of both lists; a group
// of the kind 4 (8 bytes: s8 +3) is off its bits too.
H3_REPLACE_INT(822AE5B0, sleep_group_remove, {
    uint32_t groups = ctx.r3.u32, group = ctx.r4.u32, index = group & 0xFFFF;
    Call(ctx, base, sub_822AE1F8, groups, group);
    uint32_t result = Call(ctx, base, sub_822AE338, groups, group);
    uint32_t entry = Load32(Load32(groups + 8) + 68) + index * 8, kind = Load8(entry + 3);
    Store8(entry + 3, 0);
    if (kind == 4)
    {
        uint32_t word = Load32(Load32(groups + 80) + 20) + (index >> 5) * 4;
        Store32(word, Load32(word) & ~(1u << (index & 31)));
    }
    return result;
})

// particle_emitters_update(r3 system, r5, r6 state, f1) -> r3: sub_822B5B08
// for each of its emitters (TLS 528, 76 bytes: next +4).
H3_REPLACE_INT(822B5090, particle_emitters_update, {
    uint32_t system = ctx.r3.u32, view = ctx.r5.u32, state = ctx.r6.u32, result = system;
    double delta = ctx.f1.f64;
    if (system != Load32(state + 4))
    {
        uint32_t known = Load32(state + 80);
        Store32(state + 4, system);
        Store32(state + 80, known & ~0x800u);
        result = Call(ctx, base, sub_822B42B0, state, 2048u);
    }
    for (uint32_t handle = Load32(system + 12); handle != kNone;)
    {
        uint32_t emitter = TlsElement(ctx, 528, handle, 76);
        ctx.f1.f64 = delta;
        result = Call(ctx, base, sub_822B5B08, emitter, 0u, view, state);
        handle = Load32(emitter + 4);
    }
    return result;
})

// script_unit_get_shield(r3 function, r4 thread, r5 first call) -> r3: the
// script function of an object: its real at +372, or 0.
H3_REPLACE_INT(822C3D90, script_unit_get_shield, {
    uint32_t thread = ctx.r4.u32, arguments = ScriptArguments(ctx, base, sub_8224DAC0);
    if (arguments == 0)
        return 0;
    uint32_t object = Load32(arguments);
    uint32_t value = object != kNone ? Load32(Data(ctx, object) + 372) : Load32(0x8202251C);  // lis -32254 + 9500
    return Call(ctx, base, sub_820AB8A0, thread, value);
})

// contact_batch_add(r3 batch {.., +2980 count}, r4 contact) -> bool: in one of
// the 128 with a free place (sub_8233DEA8); a full batch goes out
// (sub_8233E1A0) first.
H3_REPLACE_INT(8233E100, contact_batch_add, {
    uint32_t batch = ctx.r3.u32, contact = ctx.r4.u32;
    int32_t count = int32_t(Load32(batch + 2980));
    if (count < 128)
    {
        Store32(batch + 2980, uint32_t(count + 1));
        if (count != -1)
        {
            uint32_t place = Call(ctx, base, sub_8233DEA8, batch, contact);
            if (place != kNone)
            {
                Call(ctx, base, sub_8233DFF8, batch, uint32_t(count), place, contact);
                return 1;
            }
            Store32(batch + 2980, Load32(batch + 2980) - 1);
        }
    }
    Call(ctx, base, sub_8233E1A0, batch);
    return Call(ctx, base, sub_8233E100, batch, contact);
})

// session_membership_send(r3) -> r3: for its session (+0x62A20) when it is
// established: as its host sub_823F7AE0, or sub_823F7DF0.
H3_REPLACE_INT(823F79C8, session_membership_send, {
    uint32_t owner = ctx.r3.u32, session = Load32(owner + 0x62A20), state = Load32(session + 0x679F8);
    if (state < 4 || state >= 9)
        return session;
    if (True(Call(ctx, base, sub_823A1600, session)))
        return Call(ctx, base, sub_823F7AE0, owner);
    return Call(ctx, base, sub_823F7DF0, owner);
})

// list_item_get_label(r3 list, r4 index, r5 out) -> bool: 30 bytes of its
// element (TLS 96: +112).
H3_REPLACE_INT(824894C8, list_item_get_label, {
    uint32_t list = ctx.r3.u32, index = ctx.r4.u32, out = ctx.r5.u32;
    if (!ListHasElement(list, index))
        return 0;
    uint32_t element = Call(ctx, base, sub_820AC7C0, objects::TlsSlot(ctx, 96), Load32(list + (index + 34) * 8));
    if (element == 0)
        return 0;
    Call(ctx, base, sub_8258E090, out, element + 112, 30u);
    return 1;
})

// widget_has_focus(r3 widget) -> bool: its screen (type 8) has a focused one
// (+216, unless u8 +220) that its list, or itself, has above it or is.
H3_REPLACE_INT(8248BDF8, widget_has_focus, {
    uint32_t widget = ctx.r3.u32;
    uint32_t screen = Load32(widget + 8) == 8 ? widget : Call(ctx, base, sub_8248B648, widget);
    if (screen == 0 || Load8(screen + 220) != 0)
        return 0;
    uint32_t focused = Load32(screen + 216);
    if (focused == 0)
        return 0;
    uint32_t list = Load32(widget + 8) == 5 ? 0u : Call(ctx, base, sub_8248B7A0, widget);
    return Call(ctx, base, sub_8248BE98, focused, list != 0 ? list : widget);
})

// actor_stimulus_react(r3 actor) -> 3 or 0: the stimulus (s16 +1168) 0 or 1
// when it may (u8 +60); 2 goes to sub_8250B490. Not while its unit has one.
H3_REPLACE_INT(82573028, actor_stimulus_react, {
    uint32_t handle = ctx.r3.u32, actor = TlsElement(ctx, 92, handle, 2700);
    uint32_t kind = uint32_t(Short(actor + 1168));
    if (kind == kNone || True(Call(ctx, base, sub_823559C8, Load32(actor + 20))))
        return 0;
    if (kind < 2)
        return Load8(actor + 60) != 0 ? 3u : 0u;
    if (kind == 2)
        Call(ctx, base, sub_8250B490, handle, 2u, uint32_t(Load8(actor + 1166)), 1u);
    return 0;
})

// player_shake_apply(r3 matrix, r4 player) -> r3: the player's (28 bytes, at
// +1076 of 0x827CFF08's) rotation and offset before it.
H3_REPLACE_INT(82290EE0, player_shake_apply, {
    uint32_t matrix = ctx.r3.u32, player = ctx.r4.u32;
    if (player == kNone)
        return matrix;
    uint32_t shake = Load32(Load32(0x827CFF08) + 1076) + player * 28;  // lis -32131 - 248
    GuestFrame frame(ctx, base, 112);
    uint32_t forward = frame.Address(0), up = frame.Address(16), rotation = frame.Address(32);
    Call(ctx, base, sub_820995C8, forward, shake + 20);
    Call(ctx, base, sub_8209AED0, forward, up);
    Call(ctx, base, sub_820F07D0, rotation, forward, up);
    for (uint32_t i = 0; i < 12; i += 4)
        Store32(rotation + 40 + i, Load32(shake + 8 + i));
    return Call(ctx, base, sub_8209D1A0, rotation, matrix, matrix);
})

// file_signature_make(r3 data, r4 size, r6 out {id, .., +24, +44}) -> bool:
// the hashes (sub_8219F058) of its first and last 1024 bytes.
H3_REPLACE_INT(822FFB18, file_signature_make, {
    uint32_t data = ctx.r3.u32, size = ctx.r4.u32, out = ctx.r6.u32;
    Store32(out, kNone);
    Call(ctx, base, sub_8258E5C0, out + 4, 0u, 20u);
    uint32_t part = size > 1024 ? 1024u : size;
    bool first = True(Call(ctx, base, sub_8219F058, data, part, 1u, out + 24));
    bool last = True(Call(ctx, base, sub_8219F058, data - part + size, part, 1u, out + 44));
    return first && last ? 1u : 0u;
})

// unit_flinch_next(r3 unit) -> sub_8236D598's, from the second time on while
// it is on (at s16 +358: u8 +8, s16 +10 times), or NONE.
H3_REPLACE_INT(82391EE0, unit_flinch_next, {
    uint32_t unit = ctx.r3.u32, data = Data(ctx, unit);
    uint32_t state = data + uint32_t(Short(data + 358));
    if (Load8(data + 154) == 0)
    {
        GuestFrame frame(ctx, base, 64);
        Call(ctx, base, sub_8210B210, unit, 0u, 0u, 0u, 0u, frame.Address(0));
    }
    if (Load8(state + 8) == 0)
        return kNone;
    int32_t times = int16_t(Load16(state + 10) + 1);
    Store16(state + 10, uint32_t(times));
    return times > 1 ? Call(ctx, base, sub_8236D598, unit) : kNone;
})

// object_variable_get(r3 object, r4 index 0..63, r5 kind) -> the u32 at +1304
// of its data, from the second 64 on for a kind neither 1 nor sub_8209CA90's.
H3_REPLACE_INT(8251AEF8, object_variable_get, {
    uint32_t object = ctx.r3.u32, index = ctx.r4.u32, kind = ctx.r5.u32;
    if (index > 63)
        return kNone;
    bool first = kind == 1 || True(Call(ctx, base, sub_8209CA90, kind, 1u));
    return Load32(Data(ctx, object) + (index + (first ? 0 : 64) + 326) * 4);
})

// effect_location_delete(r3 system) -> r3: its volumes (+8, TLS 588: next
// +12) by sub_822303D0, one less of its kind (TLS 424), and itself (TLS 436).
H3_REPLACE_INT(8222F760, effect_location_delete, {
    uint32_t handle = ctx.r3.u32;
    if (handle == kNone)
        return handle;
    uint32_t element = TlsElement(ctx, 436, handle, 80);
    for (uint32_t child = Load32(element + 8); child != kNone;)
    {
        uint32_t next = Load32(TlsElement(ctx, 588, child, 196) + 12);
        Call(ctx, base, sub_822303D0, child);
        child = next;
    }
    uint32_t count = objects::TlsSlot(ctx, 424) + ((Load32(element + 12) << 4) & 0x10);
    Store32(count, Load32(count) - 1);
    return Call(ctx, base, sub_82085528, objects::TlsSlot(ctx, 436), handle);
})

// animation_get_marker(r3 state, r4 out, r5 mode, r6 name) -> r3: what
// sub_8228E980 chooses (mode 226: its own, +132), started on a copy, gives
// to sub_8228E698; or 0.
H3_REPLACE_INT(8228EB20, animation_get_marker, {
    uint32_t state = ctx.r3.u32, out = ctx.r4.u32, mode = ctx.r5.u32, name = ctx.r6.u32;
    const uint32_t rest[] = {ctx.r7.u32, ctx.r8.u32, ctx.r9.u32, ctx.r10.u32};
    if (mode == 226)
        mode = Load32(state + 132);
    GuestFrame frame(ctx, base, 96);
    uint32_t chosen = frame.Address(0), channel = frame.Address(16);
    Call(ctx, base, sub_8228E980, chosen, state, mode, name, rest[0], rest[1], rest[2], rest[3]);
    if (Short(chosen + 2) < 0)
        return 0;
    Call(ctx, base, sub_820DCD10, channel);
    Store32(channel + 4, name);
    Store32(channel, Load32(state + 124));
    Store32(channel + 8, Load32(chosen));
    Store8(channel + 14, 3);
    Store16(channel + 12, 29);
    Call(ctx, base, sub_82102A20, state, channel);
    return Call(ctx, base, sub_8228E698, state, out, channel);
})

// nodes_compose(r3 nodes {.., +24 of 32 bytes: s16 +8 parent}, r4 first, r5
// count, r6 out matrices, r7 in, r8 root) -> r3: each by its parent's.
H3_REPLACE_INT(822FC828, nodes_compose, {
    uint32_t nodes = ctx.r3.u32, first = ctx.r4.u32, out = ctx.r6.u32, in = ctx.r7.u32, root = ctx.r8.u32, result = nodes;
    int32_t count = int32_t(ctx.r5.u32);
    if (count <= 0)
        return result;
    if (first == 0)
    {
        result = Call(ctx, base, sub_82107DD8, root, in, out);
        first = 1;
        --count;
    }
    if (count <= 0)
        return result;
    uint32_t node = Load32(nodes + 24) + first * 32;
    for (uint32_t i = first; count > 0; ++i, --count, node += 32)
        result = Call(ctx, base, sub_82107DD8, out + uint32_t(Short(node + 8)) * 52, in + i * 32, out + i * 52);
    return result;
})

// sound_listener_reset(r3 listener 592 bytes) -> r3: no source, its 504
// bytes of 0x82744270, its volumes.
H3_REPLACE_INT(8244A218, sound_listener_reset, {
    uint32_t listener = ctx.r3.u32;
    Call(ctx, base, sub_8258E5C0, listener, 0u, 592u);
    Store32(listener, kNone);
    Store32(listener + 8, kNone);
    uint32_t result = Call(ctx, base, sub_8258E090, listener + 28, 0x82744270u, 504u);  // lis -32140 + 17008
    double level = Real(0x82000AA8);                                                  // lis -32256 + 2728
    StoreFloat(listener + 16, level);
    StoreFloat(listener + 20, level);
    StoreFloat(listener + 24, Real(0x82032938));  // lis -32253 + 10552
    Store32(listener + 548, kNone);
    StoreFloat(listener + 544, Real(0x820221FC));  // lis -32254 + 8700
    for (uint32_t i = 532; i < 544; i += 2)
        Store16(listener + i, kNone);
    return result;
})

// squad_player_get(r3 player) -> its part (312 bytes: +32) of the squad's
// players (sub_8208B7E8) while its bit is in, or 0.
H3_REPLACE_INT(8246C928, squad_player_get, {
    uint32_t player = ctx.r3.u32;
    GuestFrame frame(ctx, base, 48);
    uint32_t known = frame.Address(16), players = frame.Address(20);
    Store32(frame.Address(4), known);  // stack arguments
    Store32(frame.Address(12), players);
    if (!True(Call(ctx, base, sub_8208B7E8, 0u, 0u, 0u, 0u, 0u, 0u, 0u, 0u)))
        return 0;
    uint32_t bit = (player & 0x20) != 0 ? 0u : 1u << (player & 31);
    return (Load32(known) & bit) != 0 ? Load32(players) + player * 312 + 32 : 0u;
})

// list_item_get_text(r3 list, r4 index, r6 out wide text) -> bool: its
// element's (TLS 96, 880 bytes: +280).
H3_REPLACE_INT(82489420, list_item_get_text, {
    uint32_t list = ctx.r3.u32, index = ctx.r4.u32, out = ctx.r6.u32;
    if (!ListHasElement(list, index))
        return 0;
    uint32_t handle = Load32(list + (index + 34) * 8), array = objects::TlsSlot(ctx, 96);
    if (Call(ctx, base, sub_820AC7C0, array, handle) == 0)
        return 0;
    Call(ctx, base, sub_821BFEB8, out, Element(array, handle, 880) + 280);
    return 1;
})

// object_tree_collide(r3, r4, r5 object, r7, r10, f1 .. f3) -> r3: sub_82261998
// for each object sub_82261D50 lists with it.
H3_REPLACE_INT(822618F0, object_tree_collide, {
    uint32_t a = ctx.r3.u32, b = ctx.r4.u32, object = ctx.r5.u32, c = ctx.r7.u32, d = ctx.r10.u32;
    const double reals[] = {ctx.f1.f64, ctx.f2.f64, ctx.f3.f64};
    GuestFrame frame(ctx, base, 2096);
    uint32_t list = frame.Address(16);
    Store32(list, 0);
    uint32_t result = Call(ctx, base, sub_82261D50, object, list);
    for (int32_t i = 0; i < int32_t(Load32(list)); ++i)
    {
        Store32(frame.Address(4), d);  // stack argument
        ctx.f1.f64 = reals[0];
        ctx.f2.f64 = reals[1];
        ctx.f3.f64 = reals[2];
        result = Call(ctx, base, sub_82261998, a, b, Load32(list + 4 + uint32_t(i) * 4), 0u, c, 0u, 0u, 0u);
    }
    return result;
})
