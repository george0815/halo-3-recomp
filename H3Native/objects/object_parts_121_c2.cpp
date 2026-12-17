// Props, physics, sounds and the simulation: more callers
// (docs/ROADMAP.md 6.4; addresses 8208-821E). Plain H3_REPLACE_INT (replace.h)
// that store directly, in the original's order
// (missed_stores.h). Names are guesses ("name unconfirmed").
#include "cseries/ppc_float.h"
#include "game/game_state_layout.h"
#include "guest_call.h"
#include "objects/object_reads.h"
#include "replace.h"

#include <cmath>
#include <cstdint>
#include <cstring>
#include <optional>

PPC_EXTERN_FUNC(sub_82080608);
PPC_EXTERN_FUNC(sub_82080618);
PPC_EXTERN_FUNC(sub_8208DBD0);
PPC_EXTERN_FUNC(sub_8208DFF0);
PPC_EXTERN_FUNC(sub_8208E108);
PPC_EXTERN_FUNC(sub_8209FDE0);
PPC_EXTERN_FUNC(sub_820A08C0);
PPC_EXTERN_FUNC(sub_820A1AD0);
PPC_EXTERN_FUNC(sub_820A8988);
PPC_EXTERN_FUNC(sub_820A9548);
PPC_EXTERN_FUNC(sub_820D04C8);
PPC_EXTERN_FUNC(sub_820E2C20);
PPC_EXTERN_FUNC(sub_820E68E8);
PPC_EXTERN_FUNC(sub_820F1820);
PPC_EXTERN_FUNC(sub_820F4290);
PPC_EXTERN_FUNC(sub_820FAA18);
PPC_EXTERN_FUNC(sub_820FAB50);
PPC_EXTERN_FUNC(sub_821066C8);
PPC_EXTERN_FUNC(sub_821067C0);
PPC_EXTERN_FUNC(sub_82116BF8);
PPC_EXTERN_FUNC(sub_82120F60);
PPC_EXTERN_FUNC(sub_82126A50);
PPC_EXTERN_FUNC(sub_82147618);
PPC_EXTERN_FUNC(sub_8214C5C8);
PPC_EXTERN_FUNC(sub_82195710);
PPC_EXTERN_FUNC(sub_8219D018);
PPC_EXTERN_FUNC(sub_8219F3B0);
PPC_EXTERN_FUNC(sub_8219F408);
PPC_EXTERN_FUNC(sub_821B9F00);
PPC_EXTERN_FUNC(sub_821EC7B0);
PPC_EXTERN_FUNC(sub_82235F80);
PPC_EXTERN_FUNC(sub_82278020);
PPC_EXTERN_FUNC(sub_8236AC90);
PPC_EXTERN_FUNC(sub_8236B100);
PPC_EXTERN_FUNC(sub_8236B208);
PPC_EXTERN_FUNC(sub_8236C5E0);
PPC_EXTERN_FUNC(sub_8236CB40);
PPC_EXTERN_FUNC(sub_823BDA30);
PPC_EXTERN_FUNC(sub_823BDE18);
PPC_EXTERN_FUNC(sub_823BDF98);
PPC_EXTERN_FUNC(sub_82418210);
PPC_EXTERN_FUNC(sub_82445480);
PPC_EXTERN_FUNC(sub_82450BC0);
PPC_EXTERN_FUNC(sub_82515638);
PPC_EXTERN_FUNC(sub_825157B0);
PPC_EXTERN_FUNC(sub_825182D8);
PPC_EXTERN_FUNC(sub_8251B4B8);
PPC_EXTERN_FUNC(sub_8251B568);
PPC_EXTERN_FUNC(sub_82557400);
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

    // A definition of the tag `datum`, at its instance's +4.
    uint32_t Tag(uint32_t datum) { return Load32(objects::RawTagAddress(datum) + 4); }

    void Copy(uint32_t to, uint32_t from, uint32_t bytes)
    {
        for (uint32_t i = 0; i < bytes; i += 4)
            Store32(to + i, Load32(from + i));
    }

    // The handle of the array's next used element after `handle`, or none.
    uint32_t NextHandle(PPCContext& ctx, uint8_t* base, uint32_t array, uint32_t handle)
    {
        uint32_t index = Call(ctx, base, sub_821EC7B0, array, (handle + 1) & 0xFFFF);
        return index == kNone ? kNone : uint32_t(Load16(Load32(array + 68) + Load32(array + 36) * index)) << 16 | index;
    }
}

// actor_clump_drop_dead_props(r3 clump) -> r3: sub_82557400 for those of its props (+28, TLS 144: next +28) whose
// object (+8) is gone.
H3_REPLACE_INT(820AC670, actor_clump_drop_dead_props, {
    uint32_t handle = ctx.r3.u32, clump = TlsElement(ctx, 160, handle, 264), result = handle;
    for (uint32_t prop = Load32(clump + 28); prop != kNone;)
    {
        uint32_t element = TlsElement(ctx, 144, prop, 196), object = Load32(element + 8), next = Load32(element + 28);
        uint32_t all = objects::TlsSlot(ctx, tls::kObjects);
        bool there = false;
        if (object != kNone && int32_t(object & 0xFFFF) < int32_t(Load32(all + 56)))
        {
            uint32_t header = Load32(all + 68) + Load32(all + 36) * (object & 0xFFFF);
            int32_t salt = Short(header);
            there = salt != 0 && salt == int32_t(object) >> 16 && objects::ShiftBit(Load8(header + 3)) != 0 && Load32(header + 12) != 0;
        }
        if (!there)
            result = Call(ctx, base, sub_82557400, handle, prop);
        prop = next;
    }
    return result;
})

// object_update_node_functions(r3 object) -> bool: sub_82120F60 on its nodes' blocks (s16 +336, +308, +312: bytes
// +310), for a definition with +64; then awake.
H3_REPLACE_INT(82120E88, object_update_node_functions, {
    uint32_t object = ctx.r3.u32, data = Data(ctx, object);
    if (Load16(data + 312) == 0xFFFF || Load32(Tag(Load32(data)) + 64) == kNone)
        return 0;
    uint32_t bits = uint32_t(Short(data + 310)) >> 5;
    if (!True(Call(ctx, base, sub_82120F60, data + uint32_t(Short(data + 336)), ctx.r4.u32, bits, data + uint32_t(Short(data + 308)),
            data + uint32_t(Short(data + 312)))))
        return 0;
    Call(ctx, base, sub_820E2C20, object);
    return 1;
})

// simulation_is_active() -> bool: the simulation (0x82808560: u8, +2, +3 stopped, +20 world) runs with
// its world in the state 4.
H3_REPLACE_INT(82098308, simulation_is_active, {
    constexpr uint32_t kSimulation = 0x82808560;  // lis -32127 - 31392
    if (Load8(kSimulation) == 0 || !True(Call(ctx, base, sub_82080618)) || Load32(objects::TlsSlot(ctx, 128) + 4) == 0)
        return 0;
    if (Load8(kSimulation + 3) != 0 || Load8(kSimulation + 2) != 0)
        return 0;
    uint32_t world = Load32(kSimulation + 20);
    return Load32(world + 8) != 0 && Load32(world + 24) == 4 ? 1u : 0u;
})

// file_transfers_update() -> r3: sub_82418210 for each of the sessions' uploads (sub_82126A50), from the one
// whose turn it is (+8 of what 0x828C444C points to).
H3_REPLACE_INT(82126978, file_transfers_update, {
    GuestFrame frame(ctx, base, 176);
    uint32_t list = frame.Address(0), result = 0;
    Store32(list, 0);
    Call(ctx, base, sub_8258E5C0, list + 4, 0u, 124u);
    int32_t count = 0;
    while ((result = Call(ctx, base, sub_82126A50, result)) != 0)
    {
        Store32(list + uint32_t(count) * 4, result);
        ++count;
    }
    if (count == 0)
        return result;
    uint32_t turn = Load32(0x828C444C) + 8;  // lis -32116 + 17484
    int32_t first = int32_t(Load32(turn)) % count, i = first;
    bool passed = false;
    do
    {
        result = Call(ctx, base, sub_82418210, Load32(list + uint32_t(i) * 4));
        if (True(result) && i == first)
            passed = true;
        i = (i + 1) % count;
    } while (i != first);
    if (passed)
        Store32(turn, Load32(turn) + 1);
    return result;
})

// render_thread_copy_states() -> r3: the 14 states at 0x828C297C written to the device's (TLS 152 + 0x2C174;
// u8 +1: changed) while asked (u8 0x828A1F75).
H3_REPLACE_INT(821E74F0, render_thread_copy_states, {
    constexpr uint32_t kAsked = 0x828A1F75;  // lis -32118 + 8053
    uint32_t result = ctx.r3.u32;
    if (Load8(kAsked) == 0)
        return result;
    GuestFrame frame(ctx, base, 80);
    uint32_t lock = frame.Address(0);
    for (uint32_t i = 0; i < 14; ++i)
    {
        uint32_t value = Load32(0x828C297C + i * 4);  // lis -32116 + 10620
        if (Load32(0x82949AF0) != 0 && objects::TlsSlot(ctx, 116) == 3)  // lis -32107 - 25872
            continue;
        Call(ctx, base, sub_8219F3B0, lock);
        uint32_t states = objects::TlsSlot(ctx, 152), state = states + 0x2C174 + i * 4;
        Store8(states + 1, Load32(state) != value ? 1 : 0);
        Store32(state, value);
        result = Call(ctx, base, sub_8219F408, lock);
    }
    Store8(kAsked, 0);
    return result;
})

// scenario_point_get_cluster(r3 point, r4 out s16 or 0, r5 out or 0) -> bool: sub_821B9F00's structure at it: the
// cluster (+60), and its sky's or background's tag (the scenario's bsp +28: +44, +56).
H3_REPLACE_INT(820ADFB8, scenario_point_get_cluster, {
    uint32_t point = ctx.r3.u32, cluster = ctx.r4.u32, out = ctx.r5.u32;
    GuestFrame frame(ctx, base, 96);
    uint32_t found = frame.Address(0);
    ctx.f1.f64 = Real(0x8202251C);  // lis -32254 + 9500
    Store16(found + 60, 0xFFFF);
    uint32_t result = Call(ctx, base, sub_821B9F00, 1u, point, out, found);
    if (cluster != 0)
        Store16(cluster, Load16(found + 60));
    if (!True(result) || out == 0)
        return result;
    uint32_t bsp = Load32(Load32(0x827CFF08) + 24) + Load32(found + 52) * 108, datum = Load32(bsp + 28);  // lis -32131 - 248
    uint32_t definition = datum != kNone ? Tag(datum) : 0;
    int32_t index = Short(Load32(definition + 56) + Load32(found + 56) * 44);
    Store32(out, Load32(Load32(definition + 44) + uint32_t(index) * 4));
    return result;
})

// actor_decide_wait_in_vehicle(r3 actor) -> r3: 121 when its vehicle (+1360) has as many as it takes (sub_8251B4B8 by s16 +32,
// sub_8251B568), else its flag 2 (+1372) and none.
H3_REPLACE_INT(820D1CD8, actor_decide_wait_in_vehicle, {
    uint32_t actor = Actor(ctx, ctx.r3.u32);
    if (Load8(actor + 834) != 0)
        return kNone;
    uint32_t vehicle = Load32(actor + 1360);
    if (vehicle == kNone)
        return kNone;
    if ((objects::ShiftBit(Call(ctx, base, sub_820A9548, vehicle)) & 148) != 0)
        return kNone;
    if (!True(Call(ctx, base, sub_820A1AD0, vehicle)))
        return kNone;
    uint32_t inside = Call(ctx, base, sub_8251B4B8, Load32(actor + 1360), uint32_t(Short(actor + 32)), 0u);
    uint32_t least = Call(ctx, base, sub_8251B568, Load32(actor + 1360));
    if (int16_t(inside) >= int16_t(least))
        return 121;
    Store16(actor + 1372, Load16(actor + 1372) | 2);
    return kNone;
})

// ragdolls_update(f1 seconds) -> none: each of the TLS 512 array's (6288 bytes) clocks (+6284) on,
// and at the limit sub_8236CB40 and sub_8236C5E0.
H3_REPLACE_INT(82126EA0, ragdolls_update, {
    const double seconds = ctx.f1.f64, limit = Real(0x8202AED4), none = Real(0x8202251C);  // lis -32253 - 20780, lis -32254 + 9500
    uint32_t handle = Call(ctx, base, sub_820D04C8, objects::TlsSlot(ctx, 512), kNone);
    while (handle != kNone)
    {
        uint32_t clock = TlsElement(ctx, 512, handle, 6288) + 6284;
        double time;
        {
            ppc::FlushModeOff flushModeOff(ctx);
            time = Single(Real(clock) + seconds);
            StoreFloat(clock, time);
        }
        if (!(time < limit))
        {
            ctx.f1.f64 = time;
            Call(ctx, base, sub_8236CB40, handle);
            StoreFloat(clock, none);
            Call(ctx, base, sub_8236C5E0, handle);
        }
        handle = NextHandle(ctx, base, objects::TlsSlot(ctx, 512), handle);
    }
    return kNone;
})

// rumble_update_enabled(r3 {.., +4 on, +8 wanted}) -> r3: on when wanted, with the five switches
// right; then sub_8208E108.
H3_REPLACE_INT(8208DF10, rumble_update_enabled, {
    uint32_t state = ctx.r3.u32;
    Call(ctx, base, sub_8208DFF0, state);
    uint32_t on = Load32(state + 8);
    if (Load8(0x8272C4E1) == 0)  // lis -32141 - 15135
        on = 0;
    if (Load8(0x829E7981) != 0 && Load8(0x829E7980) != 0)  // lis -32098 + 31104
        on = 0;
    if (Load32(0x827C1AC0) != kNone)  // lis -32132 - 1924 + 8772
        on = 0;
    if (True(Call(ctx, base, sub_82450BC0)))
        on = 0;
    if (Call(ctx, base, sub_8208DBD0, 0x83142940u, 4u, 0x100B6u) != 0)  // lis -31980 + 10560
        on = 0;
    Store32(state + 4, on);
    return Call(ctx, base, sub_8208E108, state);
})

// effect_location_get_cluster(r3 out s16, r4 effect location {handle, +14 s16, +24 point, +67 s8 marker}) -> out: the
// cluster it is in, by the handle's kind, through sub_820F4290.
H3_REPLACE_INT(82106F78, effect_location_get_cluster, {
    uint32_t out = ctx.r3.u32, location = ctx.r4.u32, handle = Load32(location);
    Store16(out, Load16(location + 14));
    GuestFrame frame(ctx, base, 32);
    uint32_t kind = handle >> 29, marker = uint32_t(int32_t(objects::LoadS8(location + 67)));
    if (handle != kNone && kind == 1)
    {
        uint32_t entry = (objects::TlsSlot(ctx, 116) * 64 + marker) * 4;
        Call(ctx, base, sub_821067C0, frame.Address(0), marker, Load32(0x827CF608 + entry), location + 24, handle & 0xFFFF, kNone);  // lis -32131 - 2552
        Store16(out, Load16(frame.Address(0)));
    }
    else if (handle != kNone && kind == 3)
        Store16(out, Load16(Call(ctx, base, sub_821066C8, frame.Address(2), marker, location + 24, (handle >> 16) & 0x1FFF, handle & 0xFFFF)));
    Store16(out, Load16(Call(ctx, base, sub_820F4290, frame.Address(2), uint32_t(Load16(out)), location + 24)));
    return out;
})

// color_function_evaluate(r3 {count, .., +12 data}, r5 out 3 reals, f1) -> r3: the color sub_82116BF8 has
// for it, each part over 255; without one the constant (0x8203AC94).
H3_REPLACE_INT(82116B10, color_function_evaluate, {
    uint32_t function = ctx.r3.u32, out = ctx.r5.u32;
    if (Load32(function + 12) == 0 || int32_t(Load32(function)) <= 0)
    {
        Copy(out, 0x8203AC94, 12);  // lis -32252 - 28012 + 6652 + 4
        return function;
    }
    uint32_t color = Call(ctx, base, sub_82116BF8, function, ctx.r4.u32, out);
    ppc::FlushModeOff flushModeOff(ctx);
    const double scale = Real(0x82039294);  // lis -32252 - 28012
    StoreFloat(out, Single(double((color >> 16) & 0xFF) * scale));
    StoreFloat(out + 4, Single(double((color >> 8) & 0xFF) * scale));
    StoreFloat(out + 8, Single(double(color & 0xFF) * scale));
    return color;
})

// player_set_pending_input(r3 player, r4 input {.., +20 and +24 used up, +28 u8, +32, +36, +44 amount}) -> r3: its
// (TLS 96: +764 on, +768, +776) request, for one sub_820A08C0 finds.
H3_REPLACE_INT(821E0650, player_set_pending_input, {
    uint32_t player = ctx.r3.u32, input = ctx.r4.u32, element = TlsElement(ctx, 96, player, 880);
    GuestFrame frame(ctx, base, 32);
    uint32_t found = frame.Address(0);
    Store32(found, kNone);
    uint32_t result = Call(ctx, base, sub_820A08C0, player, found, 0u);
    if (!True(result) || Load32(found) == kNone || !(Real(input + 44) > Real(0x82022DBC)))  // lis -32254 + 11708
    {
        Store8(element + 764, 0);
        return result;
    }
    if (Load8(input + 28) != 0)
        Copy(element + 776, input + 32, 8);
    Store32(element + 768, Load32(input + 20));
    uint32_t second = Load32(input + 24);
    Store8(element + 764, 1);
    Store32(element + 772, second);
    Store32(input + 20, 0);
    Store32(input + 24, 0);
    return result;
})

// actor_path_next_step(r3 actor) -> bool: its path (+1836, s16 +1828 of 1) on to the next of its steps
// (s8 +1899 of +1898), or at the last ended (sub_825182D8, or s16 +1828 of 4).
H3_REPLACE_INT(820B7DD0, actor_path_next_step, {
    uint32_t handle = ctx.r3.u32, actor = Actor(ctx, handle);
    if (Load8(actor + 1836) == 0 || Load16(actor + 1828) != 1)
        return 0;
    Call(ctx, base, sub_82515638, handle, uint32_t(int32_t(objects::LoadS8(actor + 1899))));
    int32_t step = objects::LoadS8(actor + 1899);
    if (step < objects::LoadS8(actor + 1898) - 1)
    {
        Store8(actor + 1899, uint32_t(step) + 1);
        Call(ctx, base, sub_825157B0, handle);
        return 1;
    }
    if (Load8(actor + 1837) != 0)
        Call(ctx, base, sub_825182D8, handle, 1u);
    else
    {
        Store16(actor + 1828, 4);
        Store32(actor + 1720, Load32(actor + 1720) & ~1u);
    }
    return 0;
})

// biped_reset_aiming(r3 biped) -> bool: sub_820E68E8's direction (+424) in all its aims (+400, +412, +448,
// +460), with its flag 1 (+1096).
H3_REPLACE_INT(820E6800, biped_reset_aiming, {
    uint32_t object = ctx.r3.u32, data = Data(ctx, object);
    if (!True(Call(ctx, base, sub_820E68E8, object, data + 424)))
        return 0;
    for (uint32_t to : {400u, 412u, 448u, 460u})
        Copy(data + to, data + 424, 12);
    Call(ctx, base, sub_820A8988, object, 0x10000u);
    Store16(data + 1096, Load16(data + 1096) | 1);
    return 1;
})

// vehicle_effects_update(f1 seconds) -> none: sub_8236AC90, sub_8236B208 and sub_8236B100 for each of the TLS
// 380 array's, by the seconds but no more than a tick's (TLS 188 + 8).
H3_REPLACE_INT(82126DB8, vehicle_effects_update, {
    const double seconds = ctx.f1.f64, least = Real(0x8202490C), tick = Real(objects::TlsSlot(ctx, 188) + 8);  // lis -32254 + 18700
    double time = seconds > least ? seconds : least;
    if (!(time < tick))
        time = tick;
    uint32_t handle = Call(ctx, base, sub_820D04C8, objects::TlsSlot(ctx, 380), kNone);
    while (handle != kNone)
    {
        ctx.f1.f64 = time;
        Call(ctx, base, sub_8236AC90, handle);
        ctx.f1.f64 = time;
        Call(ctx, base, sub_8236B208, handle);
        ctx.f1.f64 = time;
        Call(ctx, base, sub_8236B100, handle);
        handle = NextHandle(ctx, base, objects::TlsSlot(ctx, 380), handle);
    }
    return kNone;
})

// online_cache_expire_entries() -> r3: sub_82445480 when asked (+8), and the entries (5120 bytes: u8, +4 time)
// older than ten seconds cleared.
H3_REPLACE_INT(82090738, online_cache_expire_entries, {
    constexpr uint32_t kCache = 0x830BC338;  // lis -31988 - 15560
    uint32_t result = ctx.r3.u32;
    if (Load8(kCache + 50872) == 0)
        return result;
    if ((Load8(kCache + 8) & 0x20) == 0)
        result = Call(ctx, base, sub_82445480, kCache + 8);
    for (int32_t i = 0; i < int32_t(Load32(kCache + 50876)); ++i)
    {
        uint32_t entry = Load32(kCache + 50880) + uint32_t(i) * 5120;
        if (Load8(entry) == 0)
            continue;
        uint32_t time = Load32(entry + 4);
        result = Load8(0x828C447C) != 0 ? Load32(0x828C4480) : Call(ctx, base, sub_82080608);  // lis -32116 + 17532
        if (int32_t(result - time) > 10000)
        {
            result = Call(ctx, base, sub_8258E5C0, entry, 0u, 5120u);
            Store8(kCache + 50873, 1);
        }
    }
    return result;
})

// cached_tag_resource_request(r3 request {.., +4 flags, +12 tag, +164 s8, +165 s8, +166 s16}, r4 out u8 or 0) -> bool: sub_820FAA18
// on its sound (through the tables of 0x827E3640), and sub_820FAB50 by the answer.
H3_REPLACE_INT(820FA928, cached_tag_resource_request, {
    uint32_t request = ctx.r3.u32, out = ctx.r4.u32, tables = Load32(0x827E3640), datum = Load32(request + 12);  // lis -32130 + 13888
    uint32_t a = uint32_t(int32_t(objects::LoadS8(request + 164))), b = uint32_t(int32_t(objects::LoadS8(request + 165)));
    uint32_t c = uint32_t(Short(request + 166)), first = Load32(tables + 64), second = Load32(tables + 76), third = Load32(tables + 152);
    uint32_t index = uint32_t(Short(Tag(datum) + 6)) + a;
    index = uint32_t(int32_t(Load32(first + index * 12 + 8) << 12) >> 12) + b;
    index = Load32(second + index * 16 + 8) + c;
    uint32_t state = Call(ctx, base, sub_820FAA18, datum, third + index * 20, 1u);
    if ((state & 3) != 0)
        Call(ctx, base, sub_820FAB50, request);
    if (out != 0)
        Store8(out, (state >> 3) & 1);
    return (state >> 1) & 1;
})

// orientation_scale_from_node(r3 node {rotation 16, +16 position, +28 scale}, r4 out) -> r3: the transform back: the
// rotation sub_8219D018 makes, all by one half and the scale.
H3_REPLACE_INT(8219D1F8, orientation_scale_from_node, {
    uint32_t node = ctx.r3.u32, out = ctx.r4.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    const double half = Real(0x82032938);  // lis -32253 + 10552
    Copy(out, node, 16);
    StoreFloat(out + 12, Single(Real(out + 12) * half));
    uint32_t result = Call(ctx, base, sub_8219D018, out, node + 16, out + 16);
    double scale = Real(node + 28), inverse = Real(0x820221FC);  // lis -32254 + 8700
    if (scale == Real(0x8202251C))  // lis -32254 + 9500
        inverse = Real(0x82000994);  // lis -32256 + 2452
    else if (scale != inverse)
        inverse = Single(inverse / scale);
    for (uint32_t i = 16; i < 28; i += 4)
        StoreFloat(out + i, Single(Real(out + i) * inverse));
    StoreFloat(out + 28, inverse);
    for (uint32_t i = 16; i < 28; i += 4)
        StoreFloat(out + i, Single(Real(out + i) * half));
    return result;
})

// teams_are_allied(r3 team, r4 team) -> bool: they are allies by the game's kind (TLS 128 + 16): sub_82278020,
// the campaign's bits (TLS 276 + 324), or the same.
H3_REPLACE_INT(8209CA90, teams_are_allied, {
    uint32_t a = ctx.r3.u32, b = ctx.r4.u32, kind = Load32(objects::TlsSlot(ctx, 128) + 16);
    if (kind == 2)
        return True(Call(ctx, base, sub_82278020, a, b)) ? 0u : 1u;
    if (a == kNone || b == kNone)
        return 0;
    if (kind != 1)
        return a == b ? 1u : 0u;
    if (a > 15 || b > 15)
        return 0;
    uint32_t bit = a * 16 + b;
    return (Load32(objects::TlsSlot(ctx, 276) + ((bit >> 5) + 81) * 4) & (1u << (bit & 31))) != 0 ? 1u : 0u;
})

// physics_part_get_point_velocity(r3 {.., +32 parts 72 bytes}, r4 part, r5 out, r6 point) -> r3: the part's velocity there:
// +40 with its rotation's (+52) about its center (sub_8209FDE0); for the kind 7 a constant.
H3_REPLACE_INT(82113E10, physics_part_get_point_velocity, {
    uint32_t physics = ctx.r3.u32, index = ctx.r4.u32, out = ctx.r5.u32, point = ctx.r6.u32;
    if (Load8(Load32(Load32(physics + 32) + index * 72 + 64) + 168) == 7)
    {
        Copy(out, 0x8203AA90, 12);  // lis -32252 - 21872
        return physics;
    }
    uint32_t part = Load32(physics + 32) + index * 72;
    GuestFrame frame(ctx, base, 48);
    uint32_t center = frame.Address(0), result = Call(ctx, base, sub_8209FDE0, physics, index, center);
    ppc::FlushModeOff flushModeOff(ctx);
    double x = Single(Real(point) - Real(center)), y = Single(Real(point + 4) - Real(center + 4)), z = Single(Real(point + 8) - Real(center + 8));
    double i = Real(part + 52), j = Real(part + 56), k = Real(part + 60);
    double c = Single(i * y - Single(j * x)), a = Single(j * z - Single(k * y)), b = Single(k * x - Single(i * z));
    StoreFloat(out + 8, c);
    StoreFloat(out, a);
    StoreFloat(out + 4, b);
    StoreFloat(out, Single(Real(part + 40) + a));
    StoreFloat(out + 4, Single(Real(part + 44) + b));
    StoreFloat(out + 8, Single(Real(part + 48) + c));
    return result;
})

// havok_group_all_ready(r3 {.., +76 list, +80 count}) -> bool: sub_820F1820 for the object of each one's
// property 0x2001 (+76 of 16 bytes, +80 count; 0x828C425C's: 144 bytes, +8).
H3_REPLACE_INT(821BCF20, havok_group_all_ready, {
    uint32_t group = ctx.r3.u32, list = Load32(group + 76);
    int32_t count = int32_t(Load32(group + 80));
    if (count <= 0)
        return 0;
    uint32_t components = Load32(0x828C425C);  // lis -32116 + 16988
    for (int32_t i = 0; i < count; ++i)
    {
        uint32_t body = Load32(list + uint32_t(i) * 4), properties = Load32(body + 76), component = 0, object = 0;
        for (int32_t j = 0; j < int32_t(Load32(body + 80)); ++j)
        {
            if (Load32(properties + uint32_t(j) * 16) == 0x2001)
            {
                component = Load32(properties + uint32_t(j) * 16 + 12);
                break;
            }
        }
        if (component != 0 && component != kNone)
            object = Load32(Element(components, component, 144) + 8);
        if (!True(Call(ctx, base, sub_820F1820, object)))
            return 0;
    }
    return 1;
})

// simulation_apply_before_game(r3 update {tick, .., +8 bits, +16, +1872 bits, +1940}, r4) -> r3: the world's
// (0x82808560 + 20) players and actors take theirs by its kind (+8); its next tick (+40).
H3_REPLACE_INT(82098160, simulation_apply_before_game, {
    uint32_t update = ctx.r3.u32, metadata = ctx.r4.u32, global = 0x82808574;  // lis -32127 - 31392 + 20
    uint32_t world = Load32(global), kind = Load32(world + 8);
    if (kind != 4 && kind != 6 && kind != 8)
    {
        uint32_t first = world;
        if (kind == 3 || kind == 5)
        {
            Call(ctx, base, sub_823BDA30, world, update, metadata);
            world = Load32(global);
        }
        kind = Load32(first + 8);
        if (kind == 7 || kind == 8)
        {
            Call(ctx, base, sub_823BDE18, first, Load32(update + 8), update + 16);
            Call(ctx, base, sub_823BDF98, first, Load32(update + 1872), update + 1940);
            world = Load32(global);
        }
    }
    Store32(world + 40, Load32(update) + 1);
    return world;
})

// decal_test_overlap(r3 {.., +4 tag, +8 part, +40 point}, r4 TLS 136 element) -> 1 within its definition's +12 of the
// point, 2 within +8, 0 for neither or another's.
H3_REPLACE_INT(820F75E8, decal_test_overlap, {
    uint32_t query = ctx.r3.u32, element = TlsElement(ctx, 136, ctx.r4.u32, 156), datum = Load32(query + 4);
    if (datum != Load32(element + 8) || Load32(element + 48) != Load32(query + 8))
        return 0;
    uint32_t definition = Tag(datum);
    GuestFrame frame(ctx, base, 80);
    uint32_t place = Call(ctx, base, sub_82235F80, element, frame.Address(0));
    if (place == 0)
        return 0;
    ppc::FlushModeOff flushModeOff(ctx);
    uint32_t point = Load32(query + 40);
    double near = Real(definition + 12), far = Real(definition + 8);
    double x = Single(Real(point) - Real(place + 40)), y = Single(Real(point + 4) - Real(place + 44)), z = Single(Real(point + 8) - Real(place + 48));
    double distance = Single(y * y + Single(x * x + Single(z * z)));
    if (distance < Single(near * near))
        return 1;
    return distance < Single(far * far) ? 2u : 0u;
})

// d3d_device_reset_window(r3 device, r4 0 to write the reset) -> r3: the tiling's commands (+12700, +12704), the
// scissor (+10436, +10440) again, and all its registers to be set (+0 .. +39).
H3_REPLACE_INT(82195618, d3d_device_reset_window, {
    uint32_t device = ctx.r3.u32;
    if (ctx.r4.u32 == 0)
    {
        uint32_t cursor = Load32(device + 48);
        if (cursor > Load32(device + 56))
            cursor = Call(ctx, base, sub_82147618, device);
        const uint32_t commands[] = {0xC0006000, Load32(device + 12700), 0xC0006200, kNone, 0xC0006100, 0, 0xC0006300, 0};
        for (uint32_t i = 0; i < 8; ++i)
            Store32(cursor + 4 + i * 4, i == 5 ? Load32(device + 12704) : commands[i]);
        Store32(device + 48, cursor + 32);
    }
    uint32_t end = Load32(device + 10440), start = Load32(device + 10436);
    auto low = [](uint32_t value) { return uint32_t(int32_t(value << 17) >> 17); };
    auto high = [](uint32_t value) { return uint32_t(int32_t(value << 1) >> 17); };
    Call(ctx, base, sub_8214C5C8, device, low(start), high(start), low(end), high(end));
    uint32_t result = Call(ctx, base, sub_82195710, device, (Load32(device + 10916) >> 12) & 3);
    for (uint32_t i = 0; i < 40; i += 4)
        Store32(device + i, kNone);
    return result;
})
