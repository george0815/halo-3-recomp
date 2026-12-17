// Effect, cache, unit and simulation functions that call others (docs/ROADMAP.md 6.4). Plain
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

PPC_EXTERN_FUNC(sub_820807A0);
PPC_EXTERN_FUNC(sub_820980E8);
PPC_EXTERN_FUNC(sub_8209D1A0);
PPC_EXTERN_FUNC(sub_820A24C8);
PPC_EXTERN_FUNC(sub_820A25C0);
PPC_EXTERN_FUNC(sub_820A8988);
PPC_EXTERN_FUNC(sub_820AB8A0);
PPC_EXTERN_FUNC(sub_820AE098);
PPC_EXTERN_FUNC(sub_820D84B0);
PPC_EXTERN_FUNC(sub_820EFCB8);
PPC_EXTERN_FUNC(sub_82101498);
PPC_EXTERN_FUNC(sub_8210FB00);
PPC_EXTERN_FUNC(sub_8210FC30);
PPC_EXTERN_FUNC(sub_821105C0);
PPC_EXTERN_FUNC(sub_821414E0);
PPC_EXTERN_FUNC(sub_8215BEB0);
PPC_EXTERN_FUNC(sub_82168258);
PPC_EXTERN_FUNC(sub_8216D438);
PPC_EXTERN_FUNC(sub_8223AEB0);
PPC_EXTERN_FUNC(sub_8223AFA0);
PPC_EXTERN_FUNC(sub_8224DAC0);
PPC_EXTERN_FUNC(sub_82286E08);
PPC_EXTERN_FUNC(sub_822B0C68);
PPC_EXTERN_FUNC(sub_822B4450);
PPC_EXTERN_FUNC(sub_822B5090);
PPC_EXTERN_FUNC(sub_82334ED0);
PPC_EXTERN_FUNC(sub_823B3608);
PPC_EXTERN_FUNC(sub_823D7E70);
PPC_EXTERN_FUNC(sub_8246B330);
PPC_EXTERN_FUNC(sub_8246D040);
PPC_EXTERN_FUNC(sub_8246DC18);
PPC_EXTERN_FUNC(sub_8246DD68);
PPC_EXTERN_FUNC(sub_8249BA60);
PPC_EXTERN_FUNC(sub_8249C6E8);
PPC_EXTERN_FUNC(sub_8249CC80);
PPC_EXTERN_FUNC(sub_8249CEC8);
PPC_EXTERN_FUNC(sub_8249E000);
PPC_EXTERN_FUNC(sub_8249ED78);
PPC_EXTERN_FUNC(sub_82577AA8);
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
    void CopyVector(uint32_t to, uint32_t from)
    {
        for (uint32_t i = 0; i < 12; i += 4)
            Store32(to + i, Load32(from + i));
    }
    void CopyWords(uint32_t to, uint32_t from, uint32_t count)
    {
        for (uint32_t i = 0; i < count * 4; i += 4)
            Store32(to + i, Load32(from + i));
    }
    // An element of a data array of `size` bytes each.
    uint32_t Element(uint32_t array, uint32_t handle, uint32_t size)
    {
        return Load32(array + 68) + (handle & 0xFFFF) * size;
    }
    uint32_t TlsElement(const PPCContext& ctx, uint32_t slot, uint32_t handle, uint32_t size)
    {
        return Element(objects::TlsSlot(ctx, slot), handle, size);
    }
    uint32_t Header(const PPCContext& ctx, uint32_t object)
    {
        return Load32(objects::TlsSlot(ctx, tls::kObjects) + 68) + ((object << 4) & 0x000FFFF0);
    }
    uint32_t Data(const PPCContext& ctx, uint32_t object) { return Load32(Header(ctx, object) + 12); }
}

// unit_mark_parent_weapon_slot(r3 unit) -> r3: in a game of kind 5 (s8 +20 of TLS 128), the
// button of its seat among the vehicle's weapons (sub_82101498) for the parent (+364).
H3_REPLACE_INT(823AA930, unit_mark_parent_weapon_slot, {
    uint32_t unit = ctx.r3.u32;
    if (Load8(objects::TlsSlot(ctx, 128) + 20) != 5)
        return unit;
    if (uint32_t playing = Call(ctx, base, sub_820807A0); (playing & 0xFF) != 0)
        return playing;
    uint32_t data = Data(ctx, unit), parent = Load8(data + 353) != 0 ? Load32(data + 364) : kNone;
    uint32_t slot = Call(ctx, base, sub_82101498, unit);
    return parent == kNone || slot > 3 ? slot : Call(ctx, base, sub_820A8988, parent, 1u << (slot + 22));
})

// simulation_send_player_actions(r3 simulation {+8 kind}, r4 players' bits, r5 actions of 116 bytes, r6)
// -> r3: to each player's view (sub_820A24C8), or all in one message (kind 4).
H3_REPLACE_INT(823BCF48, simulation_send_player_actions, {
    uint32_t simulation = ctx.r3.u32, players = ctx.r4.u32, actions = ctx.r5.u32, time = ctx.r6.u32, result = simulation;
    uint32_t kind = Load32(simulation + 8);
    if (kind != 2 && kind - 4 > 2)
    {
        for (uint32_t i = 0; i < 4; i++)
            if ((players >> i & 1) != 0 && (result = Call(ctx, base, sub_820A24C8, simulation, simulation + 13, i)) != 0)
                result = Call(ctx, base, sub_820A25C0, result, actions + i * 116, time);
        return result;
    }
    if (kind != 4)
        return simulation;
    GuestFrame buffer(ctx, base, 80);
    uint32_t view = buffer.Address(0), iterator = buffer.Address(8);
    Store32(view, 0);
    Store32(iterator + 4, 0);
    Store32(iterator, 10);
    Call(ctx, base, sub_820980E8, simulation, iterator, view);
    return Call(ctx, base, sub_823D7E70, Load32(view), players, actions, time);
})

// gui_model_render_node(r3, r4 model {+4 its header, +16 the animation}) -> r3: sets its material
// up for its first node (+20, +24) and draws it, unless hidden (flag 1 of u8 +5).
H3_REPLACE_INT(8249DD28, gui_model_render_node, {
    uint32_t owner = ctx.r3.u32, model = ctx.r4.u32, animation = Load32(model + 16), first = Load32(animation + 24);
    if (Load32(animation + 20) == 0 || first == 0 || (Load8(Load32(model + 4) + 5) & 1) != 0)
        return owner;
    GuestFrame buffer(ctx, base, 6576 - 80);
    uint32_t matrix = buffer.Address(0), material = buffer.Address(64), spec = buffer.Address(224);
    Store32(spec + 44, kNone);
    uint32_t result = Call(ctx, base, sub_8249CC80, model, material);
    if ((result & 0xFF) == 0)
        return result;
    Call(ctx, base, sub_8249BA60, owner, model, uint32_t(Load16(first)), matrix);
    result = Call(ctx, base, sub_8249E000, model, spec, material);
    if ((result & 0xFF) == 0)
        return result;
    Call(ctx, base, sub_8249C6E8, model, matrix, spec, material);
    result = Call(ctx, base, sub_8249CEC8, material, 0u);
    return (result & 0xFF) == 0 ? result : Call(ctx, base, sub_8249ED78, spec, matrix, 0u, 0u);
})

// roster_add_local_users(r3 list {+280 entries of 360 bytes, +6040 how many, up to 16}) -> r3: an
// entry of kind 3 for each signed in controller (2512 bytes at 0x831401E8).
H3_REPLACE_INT(824EA2F0, roster_add_local_users, {
    uint32_t list = ctx.r3.u32, result = Call(ctx, base, sub_8246DC18);
    if ((result & 0xFF) == 0 || (result = Call(ctx, base, sub_8246B330)) != 0)
        return result;
    for (uint32_t i = 0; i < 4; i++)
    {
        uint32_t user = 0x831401E8 + i * 2512;  // lis -31980 + 488
        if ((Load16(user) & 1) == 0)
            continue;
        result = Call(ctx, base, sub_8246D040, Short(user + 2));
        uint32_t count = Load32(list + 6040);
        if ((result & 0xFF) == 0 || int32_t(count) >= 16)
            continue;
        uint32_t entry = list + 280 + count * 360;
        result = Call(ctx, base, sub_8258E5C0, entry, 0u, 360u);
        Store32(entry, 3);
        Store32(entry + 4, kNone);
        Store32(entry + 300, 0);
        Store32(entry + 304, 0);
        Store32(entry + 332, i);
        Store32(entry + 336, 0);
        Store32(entry + 340, 0);
        Store32(entry + 348, 0);
        Store32(list + 6040, Load32(list + 6040) + 1);
    }
    return result;
})

// cache_block_request(r3 cache, r4 block or NONE, r5) -> r3: sub_821414E0 for one that is to
// be loaded (s16 +6: 1, 2, 3, or 0 with flag 8 of u8 +2) while there is
// room (+60 under +32).
H3_REPLACE_INT(822AB988, cache_block_request, {
    uint32_t cache = ctx.r3.u32, block = ctx.r4.u32, argument = ctx.r5.u32;
    if (block == kNone)
        return cache;
    uint32_t element = Element(Load32(cache), block, 20);
    int32_t state = Short(element + 6);
    if (state < 0 || state > 3 || (state == 0 && (Load8(element + 2) & 8) == 0))
        return cache;
    uint32_t requests = Load32(cache + 24);
    if (int32_t(Load32(requests + 60)) >= int32_t(Load32(requests + 32)))
        return cache;
    GuestFrame buffer(ctx, base, 16);
    Store32(buffer.Address(4), cache);
    Store32(buffer.Address(0), 0x82000914);  // lis -32256 + 2324: its functions
    return Call(ctx, base, sub_821414E0, cache, block, buffer.Address(0), argument);
})

// simulation_update_player_weapon(r3 s16 kind, r4 player, r5) -> r3: the weapon (+1280) of the unit that
// holds what sub_8224DAC0 finds, to sub_820AB8A0, or 0.
H3_REPLACE_INT(822C7418, simulation_update_player_weapon, {
    uint32_t player = ctx.r4.u32, argument = ctx.r5.u32;
    uint32_t kind = Load32(0x8273E758 + uint32_t(int32_t(int16_t(uint16_t(ctx.r3.u32)))) * 4);  // lis -32140 - 6312
    uint32_t found = Call(ctx, base, sub_8224DAC0, player, uint32_t(Load16(kind + 12)), kind + 14, argument);
    if (found == 0)
        return 0;
    uint32_t object = Load32(found), value = 0;
    if (object != kNone)
        if (uint32_t data = Data(ctx, object); Load16(data + 582) != 0xFFFF && Load32(data + 16) != kNone)
        {
            uint32_t holder = Data(ctx, Call(ctx, base, sub_820AE098, Load32(data + 16)));
            if (Load8(holder + 154) % 64 == 1 && Load32(holder + 1280) != kNone)
                value = (Load32(holder + 1280) & 0xFFFF) | 0x20000000;
        }
    return Call(ctx, base, sub_820AB8A0, player, value);
})

// animation_channel_blend_orientations(r3 channel {f32 +4 its ticks}, r4 s16 count, r5 nodes' bits or 0, r6
// from, r7 to) -> r3: the to's orientations (32 bytes) blended from the
// other's by its weight, unless that is 1.0.
H3_REPLACE_INT(822FBF28, animation_channel_blend_orientations, {
    ppc::FlushModeOff flushModeOff(ctx);
    uint32_t channel = ctx.r3.u32, bits = ctx.r5.u32, from = ctx.r6.u32, to = ctx.r7.u32;
    int32_t count = ctx.r4.s32;
    if (Real(channel + 4) == Real(kZero))
        return channel;
    uint32_t result = Call(ctx, base, sub_8210FB00, channel);
    double weight = ctx.f1.f64;
    if (std::fabs(Single(weight - Real(kOne))) < Real(kOne + 10000))
        return result;
    for (int32_t i = 0; i < count; i = int16_t(i + 1))
    {
        if (bits != 0 && (Load32(bits + uint32_t(i >> 5) * 4) >> (i & 31) & 1) == 0)
            continue;
        uint32_t target = to + uint32_t(i) * 32;
        ctx.f1.f64 = weight;
        result = Call(ctx, base, sub_8210FC30, from + uint32_t(i) * 32, target, bits, target);
    }
    return result;
})

// object_set_point(r3 object, r4 index, r5 point) -> bool: one of its (s16 +330 bytes at
// +332) points, in both halves, and tells it (sub_8215BEB0).
H3_REPLACE_INT(8231C6F8, object_set_point, {
    uint32_t object = ctx.r3.u32, point = ctx.r5.u32, data = Data(ctx, object);
    int32_t index = ctx.r4.s32, count = int32_t(uint32_t(Short(data + 330)) / 12) / 2;
    if (index < 0 || index >= count)
        return 0;
    uint32_t points = data + uint32_t(Short(data + 332));
    CopyVector(points + uint32_t(index) * 12, point);
    CopyVector(points + uint32_t(count + index) * 12, point);
    Call(ctx, base, sub_8215BEB0, object, 1u);
    return 1;
})

// effect_get_location_matrix(r3 effect, r4 buffer) -> the matrix of the first of its locations (+92,
// TLS 236: 64 bytes) there is, with its node's in the buffer, or 0.
H3_REPLACE_INT(82235F80, effect_get_location_matrix, {
    uint32_t effect = ctx.r3.u32, out = ctx.r4.u32, location = kNone;
    int32_t count = int32_t(Load32(objects::RawTagAddress(Load32(effect + 8)) + 32));
    for (int32_t i = 0; i < count && location == kNone; i++)
        location = Load32(effect + 92 + uint32_t(i) * 4);
    if (location == kNone || (location = Call(ctx, base, sub_8223AEB0, effect, location, 0u)) == kNone)
        return 0;
    uint32_t element = TlsElement(ctx, 236, location, 64);
    if (element == 0)
        return 0;
    uint32_t node = Load16(element + 2);
    if (node == 0xFFFF || Load32(effect + 48) == kNone)
        return element + 12;
    GuestFrame buffer(ctx, base, 96);
    Call(ctx, base, sub_8223AFA0, effect, node, buffer.Address(0));
    Call(ctx, base, sub_8209D1A0, buffer.Address(0), element + 12, out);
    return out;
})

// cluster_instances_add(r3 clusters {bits per bsp, s16 the first instance of each from +512},
// r4 instances {count, +8 of 44 bytes: s8 bsp, u8 cluster}, r5 .. r8) ->
// r3: sub_822B0C68 of the ones that are the first of their clusters.
H3_REPLACE_INT(822B0EB0, cluster_instances_add, {
    uint32_t clusters = ctx.r3.u32, instances = ctx.r4.u32, a = ctx.r5.u32, b = ctx.r6.u32, c = ctx.r7.u32, d = ctx.r8.u32;
    uint32_t result = clusters;
    int32_t count = int32_t(Load32(instances));
    for (int32_t i = 0; i < count; i++)
    {
        uint32_t entry = instances + 8 + uint32_t(i) * 44, cluster = Load8(entry + 1);
        int32_t bsp = Byte(entry), first = -1;
        if ((Load32(clusters + (uint32_t(bsp) * 8 + (cluster >> 5)) * 4) >> (cluster & 31) & 1) != 0)
            first = Short(clusters + (uint32_t(bsp + 1) * 256 + cluster) * 2);
        if (i != first)
            continue;
        result = Call(ctx, base, sub_822B0C68, clusters, instances, a, b, c, d, uint32_t(i), uint32_t(Load16(entry)));
        if ((result & 0xFF) == 0)
            break;
    }
    return result;
})

// particle_system_update_emitters(r3 system {+24 the first, u16 +28 flags}, r5 all anew, f1 seconds) ->
// r3: sub_822B5090 of its emitters (TLS 496, 96 bytes, +4 the next).
H3_REPLACE_INT(822B4B50, particle_system_update_emitters, {
    uint32_t system = ctx.r3.u32, steps = 0;
    bool anew = (ctx.r5.u32 & 0xFF) != 0;
    double seconds = ctx.f1.f64;
    GuestFrame buffer(ctx, base, 160);
    uint32_t state = buffer.Address(0);
    StoreFloat(state + 76, Real(kZero));
    for (uint32_t i = 0; i < 16; i += 4)
        Store32(state + i, 0);
    Store32(state + 80, 0x8000);
    Store32(state + 84, Load32(0x828C43B4));  // lis -32116 + 17332
    uint32_t result = Call(ctx, base, sub_822B4450, state, system);
    for (uint32_t handle = Load32(system + 24); handle != kNone && ++steps < 0x10000;)
    {
        uint32_t emitter = TlsElement(ctx, 496, handle, 96);
        ctx.f1.f64 = seconds;
        result = Call(ctx, base, sub_822B5090, emitter, system, anew || (Load16(system + 28) >> 1 & 1) != 0 ? 1u : 0u, state);
        handle = Load32(emitter + 4);
    }
    Store16(system + 28, Load16(system + 28) | 4u);
    return result;
})

// decal_bind_tint_shader(r3 decorator (TLS 380)) -> r3: shader 55, with its colour (+2368, when
// u8 +2364) as pixel constant 1 of the device (0x828C4694).
H3_REPLACE_INT(8236BD10, decal_bind_tint_shader, {
    uint32_t handle = ctx.r3.u32, result = Call(ctx, base, sub_8216D438, 55u, 0u, 0u, 0u);
    Call(ctx, base, sub_82168258, 0u);
    uint32_t element = TlsElement(ctx, 380, handle, 2380), device = Load32(0x828C4694);  // lis -32116 + 18068
    bool tinted = Load8(element + 2364) != 0;
    for (uint32_t i = 0; i < 12; i += 4)
        StoreFloat(device + 5584 + i, Real(tinted ? element + 2368 + i : kZero));
    StoreFloat(device + 5596, Real(kOne));
    Store64(device, ppc::Load64(device) | 64);
    return result;
})

// session_find_local_player(r3 controller) -> the index of the session's player (312 bytes, +28) of
// the local machine's (+260 of its 280 bytes) with that controller, or NONE.
H3_REPLACE_INT(8246BD20, session_find_local_player, {
    uint32_t controller = ctx.r3.u32;
    GuestFrame buffer(ctx, base, 96);
    uint32_t session = buffer.Address(32);
    Store32(session, 0);
    if ((Call(ctx, base, sub_8246DD68, session) & 0xFF) == 0)
        return kNone;
    Store32(buffer.Address(12), buffer.Address(44));
    Store32(buffer.Address(4), buffer.Address(48));
    Store32(buffer.Address(20), buffer.Address(40));
    if ((Call(ctx, base, sub_823B3608, Load32(session), 0u, session, 0u, 0u, buffer.Address(56), buffer.Address(52), buffer.Address(36))
            & 0xFF) == 0)
        return kNone;
    uint32_t machine = Load32(buffer.Address(36)) + Load32(session) * 280, players = Load32(buffer.Address(40));
    for (uint32_t i = 0; i < 4; i++)
    {
        uint32_t player = Load32(machine + 260 + i * 4);
        if (player != kNone && Load32(players + player * 312 + 28) == controller)
            return player;
    }
    return kNone;
})

// cache_block_release(r3 cache, r4 block) -> r3: its flags 8 and 1 (u8 +2, with
// sub_82286E08) and its state (u8 +3), with its bits in the lists of those
// in use (+28 from 3, +36 from 4).
H3_REPLACE_INT(822AC8E0, cache_block_release, {
    uint32_t cache = ctx.r3.u32, block = ctx.r4.u32, index = block & 0xFFFF, result = cache;
    uint32_t element = Element(Load32(cache), block, 20);
    if ((Load8(element + 2) & 8) != 0)
        Store8(element + 2, Load8(element + 2) & 247u);
    if ((Load8(element + 2) & 1) != 0)
    {
        result = Call(ctx, base, sub_82286E08, Load32(cache + 12), block, 0u);
        Store8(element + 2, Load8(element + 2) & 254u);
    }
    element = Element(Load32(cache), block, 20);
    uint32_t state = Load8(element + 3);
    Store8(element + 3, 0);
    for (uint32_t least : {4u, 3u})
        if (state >= least)
        {
            uint32_t word = Load32(cache + (least == 4 ? 36 : 28)) + (index >> 5) * 4;
            Store32(word, Load32(word) & ~(1u << (index & 31)));
        }
    return result;
})

// unit_drop_unheld_weapons(r3 unit) -> r3: outside of game kind 4 (u8 +20 of TLS 128), drops
// (sub_820D84B0) the weapons it neither holds nor is to (s8 +602, +603,
// +606, +607) that sub_820EFCB8 wants so.
H3_REPLACE_INT(8232E350, unit_drop_unheld_weapons, {
    uint32_t unit = ctx.r3.u32, result = unit;
    if (Load8(objects::TlsSlot(ctx, 128) + 20) == 4)
        return unit;
    uint32_t data = Data(ctx, unit);
    for (int32_t slot = 0; slot < 4; slot++)
    {
        result = Load32(data + 608 + uint32_t(slot) * 4);
        if (result == kNone || Byte(data + 602) == -1 || Byte(data + 602) == slot || Byte(data + 603) == slot
            || Byte(data + 606) == slot || Byte(data + 607) == slot)
            continue;
        result = Call(ctx, base, sub_820EFCB8, result);
        if ((result & 0xFF) != 0)
            result = Call(ctx, base, sub_820D84B0, unit, uint32_t(slot), 0u, 0u);
    }
    return result;
})

// collision_shape_update_bounds(r3 light (TLS 232, 228 bytes)) -> r3: its direction and distance (+36,
// +48) as they are (+20, +32) without any volume (sub_821105C0), or what
// sub_82577AA8 makes of the points sub_82334ED0 finds.
H3_REPLACE_INT(82334800, collision_shape_update_bounds, {
    uint32_t handle = ctx.r3.u32, element = TlsElement(ctx, 232, handle, 228);
    GuestFrame buffer(ctx, base, 160);
    uint32_t points = buffer.Address(0), result = Call(ctx, base, sub_821105C0, handle, points);
    if ((Load32(points) & 0xFFFF) == 0)
    {
        StoreFloat(element + 48, Real(element + 32));
        CopyWords(element + 36, element + 20, 2);
        return result;
    }
    result = Call(ctx, base, sub_82334ED0, handle, points, 8u);
    if ((result & 0xFF) != 0)
        return Call(ctx, base, sub_82577AA8, points, 8u, element + 36, element + 48);
    StoreFloat(element + 48, Real(kZero));
    CopyVector(element + 36, 0x8203AA90);  // lis -32252 - 21872
    return result;
})
