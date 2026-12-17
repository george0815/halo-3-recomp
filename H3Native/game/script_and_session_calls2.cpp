// Script functions, the network session manager, small finds and compares
// (docs/ROADMAP.md 6.4; addresses 821F-8256). Plain H3_REPLACE_INT / _FLOAT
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
PPC_EXTERN_FUNC(sub_82082070);
PPC_EXTERN_FUNC(sub_8208A3C0);
PPC_EXTERN_FUNC(sub_820AB8A0);
PPC_EXTERN_FUNC(sub_821380E0);
PPC_EXTERN_FUNC(sub_82140AA8);
PPC_EXTERN_FUNC(sub_821963B0);
PPC_EXTERN_FUNC(sub_821BFEB8);
PPC_EXTERN_FUNC(sub_821F54C8);
PPC_EXTERN_FUNC(sub_821F5D50);
PPC_EXTERN_FUNC(sub_8221E0F0);
PPC_EXTERN_FUNC(sub_8224DAC0);
PPC_EXTERN_FUNC(sub_82251F00);
PPC_EXTERN_FUNC(sub_8225E680);
PPC_EXTERN_FUNC(sub_822870A0);
PPC_EXTERN_FUNC(sub_8228E8C0);
PPC_EXTERN_FUNC(sub_822BA2C8);
PPC_EXTERN_FUNC(sub_822BA420);
PPC_EXTERN_FUNC(sub_822FC408);
PPC_EXTERN_FUNC(sub_82315408);
PPC_EXTERN_FUNC(sub_82315B70);
PPC_EXTERN_FUNC(sub_82316A00);
PPC_EXTERN_FUNC(sub_82316DC0);
PPC_EXTERN_FUNC(sub_8235B190);
PPC_EXTERN_FUNC(sub_8235B280);
PPC_EXTERN_FUNC(sub_8237E9A8);
PPC_EXTERN_FUNC(sub_823B5238);
PPC_EXTERN_FUNC(sub_8246CBE0);
PPC_EXTERN_FUNC(sub_8246DD68);
PPC_EXTERN_FUNC(sub_82482A48);
PPC_EXTERN_FUNC(sub_824926A8);
PPC_EXTERN_FUNC(sub_82505EB0);
PPC_EXTERN_FUNC(sub_82507CB8);
PPC_EXTERN_FUNC(sub_82507EC0);
PPC_EXTERN_FUNC(sub_8250F640);
PPC_EXTERN_FUNC(sub_82568CC0);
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

    // Evaluates the arguments and returns the value call(arguments) has.
    template <typename Value>
    uint32_t ScriptCall(PPCContext& ctx, uint8_t* base, h3::native::GuestFunction evaluate, h3::native::GuestFunction finish, Value&& call)
    {
        uint32_t thread = ctx.r4.u32, arguments = ScriptArguments(ctx, base, evaluate, ctx.r3.u32, thread, ctx.r5.u32);
        return arguments != 0 ? Call(ctx, base, finish, thread, call(arguments)) : 0u;
    }

    // A script value's first bytes hold a bool or a s16.
    uint32_t ScriptBool(uint32_t value) { return value << 24; }
    uint32_t ScriptShort(uint32_t value) { return value << 16; }

    // The network session manager {u8 up, .., +8 state, .., +88 session}.
    constexpr uint32_t kSessions = 0x82F11308;  // lis -32015 + 4872
}

// script_not(r3 function, r4 thread, r5 first call) -> r3: the script
// function "not".
H3_REPLACE_INT(822BC1C0, script_not, {
    return ScriptCall(ctx, base, sub_8224DAC0, sub_820AB8A0, [&](uint32_t arguments) {
        return ScriptBool(Load8(arguments) == 0 ? 1 : 0);
    });
})

// script_ai_task_count(r3 function, r4 thread, r5 first call) -> r3: the script
// function sub_82507EC0, a s16.
H3_REPLACE_INT(822C67B0, script_ai_task_count, {
    return ScriptCall(ctx, base, sub_8224DAC0, sub_820AB8A0, [&](uint32_t arguments) {
        return ScriptShort(Call(ctx, base, sub_82507EC0, Load32(arguments)));
    });
})

// script_ai_combat_status(r3 function, r4 thread, r5 first call) -> r3: the script
// function sub_82507CB8, a s16.
H3_REPLACE_INT(822C65E0, script_ai_combat_status, {
    return ScriptCall(ctx, base, sub_8224DAC0, sub_820AB8A0, [&](uint32_t arguments) {
        return ScriptShort(Call(ctx, base, sub_82507CB8, Load32(arguments), 0u, 0u, 0u));
    });
})

// script_volume_test_object(r3 function, r4 thread, r5 first call) -> r3: the script
// function sub_822BA2C8 of a volume (u16) and an object, a bool.
H3_REPLACE_INT(822BC908, script_volume_test_object, {
    return ScriptCall(ctx, base, sub_8224DAC0, sub_820AB8A0, [&](uint32_t arguments) {
        return ScriptBool(Call(ctx, base, sub_822BA2C8, uint32_t(Load16(arguments)), Load32(arguments + 4), 0u));
    });
})

// script_vehicle_test_seat(r3 function, r4 thread, r5 first call) -> r3: the script
// function sub_8235B280 of three arguments, a bool.
H3_REPLACE_INT(822C2760, script_vehicle_test_seat, {
    return ScriptCall(ctx, base, sub_8224DAC0, sub_820AB8A0, [&](uint32_t arguments) {
        return ScriptBool(Call(ctx, base, sub_8235B280, Load32(arguments), Load32(arguments + 4), Load32(arguments + 8)));
    });
})

// script_vehicle_test_seat_list(r3 function, r4 thread, r5 first call) -> r3: the script
// function sub_8235B190 of three arguments, a bool.
H3_REPLACE_INT(822C27E0, script_vehicle_test_seat_list, {
    return ScriptCall(ctx, base, sub_8224DAC0, sub_820AB8A0, [&](uint32_t arguments) {
        return ScriptBool(Call(ctx, base, sub_8235B190, Load32(arguments), Load32(arguments + 4), Load32(arguments + 8)));
    });
})

// network_session_get_class() -> +24 of the manager's session while it is
// established, or NONE.
H3_REPLACE_INT(823B3110, network_session_get_class, {
    if (Load8(kSessions) == 0)
        return kNone;
    uint32_t session = Load32(kSessions + 88);
    return Load32(session + 0x679F8) != 0 && SessionIsEstablished(session) ? Load32(session + 24) : kNone;
})

// party_status_get_text_index(r3 party) -> 0, or 29, 28, 18, 7 by its state
// (+20404, with flag 1 of +20400: +4, u8 +12), with flag 1 of +20400.
H3_REPLACE_INT(823D16C8, party_status_get_text_index, {
    uint32_t party = ctx.r3.u32;
    if ((Load32(party + 20232 + 168) & 1) == 0)
        return 0;
    uint32_t state = party + 20232 + 128 + 44;  // its valid flag is the one tested
    switch (Load32(state + 4))
    {
    case 1:
        return 29;
    case 2:
        return 28;
    case 3:
        return 18;
    default:
        return Load8(state + 12) != 0 ? 7u : 0u;
    }
})

// speech_slot_release(r3 {owner}) -> r3: its two slots (12 bytes,
// 0x82897E00); the last one ends what plays (0x828C4949).
H3_REPLACE_INT(8250C960, speech_slot_release, {
    constexpr uint32_t kSlots = 0x82897E00;    // lis -32119 + 32256
    constexpr uint32_t kPlaying = 0x828C4949;  // lis -32116 + 18761
    uint32_t release = ctx.r3.u32, owner = Load32(release);
    bool left = false;
    for (uint32_t slot = kSlots; slot < kSlots + 24; slot += 12)
    {
        if (Load8(slot) != 0 && Load32(slot + 4) == owner)
            Store8(slot, 0);
        left = left || Load8(slot) != 0;
    }
    if (left)
        return release;
    uint32_t playing = Load8(kPlaying);
    Store8(kPlaying + 1, 0);
    return playing != 0 ? Call(ctx, base, sub_8225E680, release) : release;
})

// area_find_value(r3 key) -> its value in the table of TLS 576, or NONE.
H3_REPLACE_INT(82562630, area_find_value, {
    uint32_t table = objects::TlsSlot(ctx, 576), entry = Call(ctx, base, sub_822870A0, table, ctx.r3.u32);
    if (entry == 0)
        return kNone;
    GuestFrame buffer(ctx, base, 32);
    uint32_t value = buffer.Address(0);
    Store32(value, kNone);
    Call(ctx, base, sub_8258E090, value, entry + 12, Load32(table + 40));
    return Load32(value);
})

// lobby_is_active() -> bool: sub_8246CBE0 is 6, or the session manager (up
// with the byte at 0x827FC4F8) is in state 2 or 3.
H3_REPLACE_INT(8246DAD8, lobby_is_active, {
    uint32_t mode = Call(ctx, base, sub_8246CBE0, 0u, 0u);
    uint32_t state = Load8(0x827FC4F8) != 0 && Load8(kSessions) != 0 ? Load32(kSessions + 8) : 0;
    return mode == 6 || state == 3 || state == 2 ? 1u : 0u;
})

// widget_compare_depth(r3, r4 {order, .., +8 depth, +12 layer}) -> 1, 0 or
// -1: the lower depth, then the higher layer, then the lower order last.
H3_REPLACE_INT(824829C0, widget_compare_depth, {
    ppc::FlushModeOff flushModeOff(ctx);
    uint32_t a = ctx.r3.u32, b = ctx.r4.u32;
    double depths[] = {Real(a + 8), Real(b + 8)};
    if (std::fabs(Single(depths[0] - depths[1])) > Real(0x8202490C))  // lis -32254 + 18700
        return depths[0] < depths[1] ? 1u : depths[0] > depths[1] ? kNone : 0u;
    int32_t layers[] = {int32_t(Load32(a + 12)), int32_t(Load32(b + 12))};
    int32_t orders[] = {int32_t(Load32(a)), int32_t(Load32(b))};
    if (layers[0] != layers[1])
        return layers[0] > layers[1] ? 1u : kNone;
    return orders[0] < orders[1] ? 1u : orders[0] > orders[1] ? kNone : 0u;
})

// pair_value_get(r3 .. r7, r8 values, r9 known bits) -> f1: sub_8250F640's
// for the pair (u16 r4, u16 r5: 100 each), kept.
H3_REPLACE_FLOAT(8250F880, pair_value_get, {
    uint32_t pair = ((ctx.r5.u32 & 0xFFFF) * 100 + (ctx.r4.u32 & 0xFFFF)) & 0xFFFF;
    uint32_t value = ctx.r8.u32 + pair * 4, known = ctx.r9.u32 + (pair >> 5) * 4, bit = 1u << (pair & 31);
    if ((Load32(known) & bit) != 0)
        return objects::LoadFloat(value);
    Call(ctx, base, sub_8250F640);
    StoreFloat(value, ctx.f1.f64);
    Store32(known, Load32(known) | bit);
    return float(ctx.f1.f64);
})

// path_smooth_to(r3, r4, r5 u8, r6 from) -> r3: sub_82568CC0 of what
// sub_821963B0 finds, or 0.
H3_REPLACE_INT(82568C40, path_smooth_to, {
    uint32_t path = ctx.r3.u32, to = ctx.r4.u32, exact = ctx.r5.u32, from = ctx.r6.u32;
    GuestFrame buffer(ctx, base, 64);
    uint32_t found = buffer.Address(0);
    if (!True(Call(ctx, base, sub_821963B0, from, path, True(exact) ? 3u : 2u, 0u, found, 0u, 0u)))
        return 0;
    return Call(ctx, base, sub_82568CC0, path, to, exact, found);
})

// object_animation_find_entry(r3 state, r4, r5, r6 names) -> the animation
// of the graph (+124) sub_8228E8C0 chooses, or 0.
H3_REPLACE_INT(8228E838, object_animation_find_entry, {
    uint32_t state = ctx.r3.u32;
    GuestFrame buffer(ctx, base, 32);
    uint32_t id = buffer.Address(0);
    Call(ctx, base, sub_8228E8C0, id, state, ctx.r4.u32, ctx.r5.u32, ctx.r6.u32);
    if (Short(id + 2) < 0)
        return 0;
    return Call(ctx, base, sub_822FC408, objects::RawTagAddress(Load32(state + 124)), Load32(id));
})

// object_wake_physics(r3 object) -> r3: its hierarchy (+160) by
// sub_82251F00; flag 0x80 of +172, no rest (s16 +180).
H3_REPLACE_INT(8231ACF8, object_wake_physics, {
    uint32_t object = ctx.r3.u32, data = Data(ctx, object), hierarchy = Load32(data + 160), result = object;
    if (hierarchy != kNone)
        result = Call(ctx, base, sub_82251F00, Element(Load32(0x828C425C), hierarchy, 144));
    Store32(data + 172, Load32(data + 172) | 0x80);
    Store16(data + 180, 0x8000);
    return result;
})

// unit_can_use_held_weapon(r3 unit) -> bool: it holds one (s8 +602) and
// sub_8237E9A8 allows it.
H3_REPLACE_INT(82396430, unit_can_use_held_weapon, {
    uint32_t unit = ctx.r3.u32, data = Data(ctx, unit);
    int32_t slot = int8_t(Load8(data + 602));
    if (slot == -1 || Load32(data + uint32_t(slot + 152) * 4) == kNone)
        return 0;
    return True(Call(ctx, base, sub_8237E9A8, unit, 1u)) ? 1u : 0u;
})

// resource_chain_find(r3 holder {+4 chain {entries, next}}, r4, r5, r6 key)
// -> the entry's (16 bytes) +4, of this chain or the next, or NONE.
H3_REPLACE_INT(8221CBB8, resource_chain_find, {
    uint32_t chain = Load32(ctx.r3.u32 + 4), a = ctx.r4.u32, b = ctx.r5.u32, c = ctx.r6.u32;
    if (chain == 0)
        return kNone;
    uint32_t entries = Load32(chain), index = Call(ctx, base, sub_82140AA8, entries, a, b, c);
    if (index != kNone && Load32(entries + index * 16 + 4) != kNone)
        return Load32(entries + index * 16 + 4);
    uint32_t next = Load32(chain + 4);
    return next != 0 ? Call(ctx, base, sub_8221E0F0, next, a, b, c) : kNone;
})

// network_session_is_in_squad() -> bool: the manager is up, in the states 7
// to 17.
H3_REPLACE_INT(823B08F8, network_session_is_in_squad, {
    uint32_t state = Load32(kSessions + 8);
    return Load8(kSessions) != 0 && state >= 7 && state <= 17 ? 1u : 0u;
})

// parameters_clear(r3 parameters) -> r3: 16 players' (312 bytes: +332), and
// 16 records (320 bytes, +5056) with no owners (+232, +236).
H3_REPLACE_INT(823D11F0, parameters_clear, {
    uint32_t parameters = ctx.r3.u32;
    for (uint32_t i = 0; i < 16; i++)
    {
        Store32(parameters + 332 + i * 312, 0);
        uint32_t record = parameters + 5056 + i * 320;
        for (uint32_t word = 0; word < 272; word += 4)
            Store32(record + word, word == 232 || word == 236 ? kNone : 0u);
    }
    return parameters;
})

// squad_player_is_at_host(r3 player) -> bool: in the squad's session, on the
// host's (+19060) machine (312 bytes: +4540).
H3_REPLACE_INT(8246C170, squad_player_is_at_host, {
    int32_t player = ctx.r3.s32;
    GuestFrame buffer(ctx, base, 16);
    uint32_t holder = buffer.Address(0);
    Store32(holder, 0);
    if (!True(Call(ctx, base, sub_8246DD68, holder)))
        return 0;
    uint32_t membership = Load32(holder) + 32;
    if ((Load32(membership + uint32_t((player >> 5) + 1131) * 4) >> (player & 31) & 1) == 0)
        return 0;
    return Load32(membership + 19060) == Load32(membership + uint32_t(player) * 312 + 4540) ? 1u : 0u;
})

// widget_find_text_child(r3 widget) -> the first of its children (+16, next
// +16) of type 8 (+8), itself if it is one, or 0.
H3_REPLACE_INT(8248B648, widget_find_text_child, {
    uint32_t widget = ctx.r3.u32;
    for (uint32_t child = Call(ctx, base, sub_82482A48, widget + 16); child != 0; child = Call(ctx, base, sub_82482A48, child + 16))
        if (Load32(child + 8) == 8)
            return child;
    return Load32(widget + 8) == 8 ? widget : 0u;
})

// message_get_text(r3 message, r4 out wide text, r5 size) -> 1: in its
// states (neither 0 nor 6) its text (+272), or empty.
H3_REPLACE_INT(824C72B0, message_get_text, {
    uint32_t out = ctx.r4.u32, size = ctx.r5.u32;
    GuestFrame buffer(ctx, base, 2080);
    uint32_t text = buffer.Address(0);
    Store16(text, 0);
    uint32_t message = Call(ctx, base, sub_823B5238, ctx.r3.u32);
    if (message != 0 && Load32(message) != 0 && Load32(message) != 6)
        Call(ctx, base, sub_821BFEB8, text, message + 272);
    Call(ctx, base, sub_8208A3C0, out, text, size > 1024 ? 1024u : size);
    return 1;
})

// music_stop(r3 name) -> r3: in the sound states 1 and 2, what plays by it
// (0x829DF348), or what waits (0x829DF44C).
H3_REPLACE_INT(821F43D0, music_stop, {
    constexpr uint32_t kMusic = 0x829DC200;  // lis -32098 - 15872
    uint32_t name = ctx.r3.u32, state = Call(ctx, base, sub_82081E90);
    if (state != 2 && state != 1)
        return state;
    if (True(Call(ctx, base, sub_821F5D50, name, kMusic + 12616)))
        return Call(ctx, base, sub_821F54C8);
    if (True(Call(ctx, base, sub_821F5D50, name, kMusic + 12876)))
        Store32(kMusic + 13132, 0);
    return ctx.r3.u32;
})
