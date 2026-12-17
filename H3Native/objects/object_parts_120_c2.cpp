// Objects, seats, maps and sessions: more callers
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

PPC_EXTERN_FUNC(sub_82081C70);
PPC_EXTERN_FUNC(sub_82081E90);
PPC_EXTERN_FUNC(sub_82082070);
PPC_EXTERN_FUNC(sub_820845A8);
PPC_EXTERN_FUNC(sub_82084740);
PPC_EXTERN_FUNC(sub_82089828);
PPC_EXTERN_FUNC(sub_8208A410);
PPC_EXTERN_FUNC(sub_820B5A38);
PPC_EXTERN_FUNC(sub_820C9180);
PPC_EXTERN_FUNC(sub_820D9308);
PPC_EXTERN_FUNC(sub_820E2C20);
PPC_EXTERN_FUNC(sub_820E2C88);
PPC_EXTERN_FUNC(sub_820E2F78);
PPC_EXTERN_FUNC(sub_820E3070);
PPC_EXTERN_FUNC(sub_820E61D0);
PPC_EXTERN_FUNC(sub_820E8F00);
PPC_EXTERN_FUNC(sub_820EFBE8);
PPC_EXTERN_FUNC(sub_82103460);
PPC_EXTERN_FUNC(sub_82108328);
PPC_EXTERN_FUNC(sub_82112470);
PPC_EXTERN_FUNC(sub_821981E8);
PPC_EXTERN_FUNC(sub_821B9F00);
PPC_EXTERN_FUNC(sub_821BBC08);
PPC_EXTERN_FUNC(sub_821BBE88);
PPC_EXTERN_FUNC(sub_821E53F0);
PPC_EXTERN_FUNC(sub_821E7238);
PPC_EXTERN_FUNC(sub_821EFE08);
PPC_EXTERN_FUNC(sub_821F43D0);
PPC_EXTERN_FUNC(sub_821F5CA8);
PPC_EXTERN_FUNC(sub_82221228);
PPC_EXTERN_FUNC(sub_82221480);
PPC_EXTERN_FUNC(sub_82278020);
PPC_EXTERN_FUNC(sub_82318C60);
PPC_EXTERN_FUNC(sub_82334BE8);
PPC_EXTERN_FUNC(sub_823556B0);
PPC_EXTERN_FUNC(sub_823557A8);
PPC_EXTERN_FUNC(sub_823C3100);
PPC_EXTERN_FUNC(sub_823FE230);
PPC_EXTERN_FUNC(sub_82562330);
PPC_EXTERN_FUNC(sub_82562410);
PPC_EXTERN_FUNC(sub_82562508);
PPC_EXTERN_FUNC(sub_8258F280);
PPC_EXTERN_FUNC(sub_8258F5B0);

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
    uint64_t Load64(uint32_t address) { return h3::GuestRef<uint64_t>(address); }
    void Store64(uint32_t address, uint64_t value) { h3::GuestRef<uint64_t>(address) = value; }
    void StoreFloat(uint32_t address, double value) { h3::GuestRef<float>(address) = float(value); }
    bool True(uint32_t result) { return (result & 0xFF) != 0; }

    uint32_t TlsElement(const PPCContext& ctx, uint32_t slot, uint32_t handle, uint32_t size)
    {
        return Element(objects::TlsSlot(ctx, slot), handle, size);
    }
    uint32_t Actor(const PPCContext& ctx, uint32_t handle) { return TlsElement(ctx, 92, handle, 2700); }

    void Copy(uint32_t to, uint32_t from, uint32_t bytes)
    {
        for (uint32_t i = 0; i < bytes; i += 4)
            Store32(to + i, Load32(from + i));
    }

    // x * x + y * y + z * z as the original rounds it (y first).
    double LengthSquared(uint32_t vector)
    {
        double x = Real(vector), y = Real(vector + 4), z = Real(vector + 8);
        return Single(z * z + Single(x * x + Single(y * y)));
    }

    // The network session the manager (0x82F11308) has at `offset`, in a state but 0, or 0.
    uint32_t Session(uint32_t offset)
    {
        if (Load8(0x82F11308) == 0)  // lis -32015 + 4872
            return 0;
        uint32_t session = Load32(0x82F11308 + offset);
        return Load32(session + 0x679F8) != 0 ? session : 0;
    }
}

// game_table_find_entry(r3, r4, r5, r6 out) -> bool: sub_82089828 on the
// table at 0x83142A68 finds one, while the game (TLS 128) plays with its flag (+63520).
H3_REPLACE_INT(82089778, game_table_find_entry, {
    uint32_t a = ctx.r3.u32, b = ctx.r5.u32, out = ctx.r6.u32, game = objects::TlsSlot(ctx, 128);
    if (game == 0 || Load8(game + 63520) == 0 || Load8(game) != 0 || Load8(game + 1) == 0)
        return 0;
    Call(ctx, base, sub_82089828, 0x83142A68u, a, 255u, b, out);  // lis -31980 + 10856
    return Load32(out) != 0 ? 1u : 0u;
})

// effect_location_get_matrix(r3 light {.., +8 object, +12 s8 marker, +32 and +36 markers}, r4 out) -> r3:
// its marker's matrix or the object's, through sub_82108328.
H3_REPLACE_INT(82108278, effect_location_get_matrix, {
    uint32_t location = ctx.r3.u32, out = ctx.r4.u32;
    int32_t marker = objects::LoadS8(location + 12);
    GuestFrame frame(ctx, base, 80);
    uint32_t matrix = frame.Address(0);
    if (marker >= 0 && marker < int32_t(Load32(location + 36)))
        Call(ctx, base, sub_820EFBE8, location, uint32_t(marker), matrix);
    else
        Call(ctx, base, sub_820C9180, Load32(location + 8), matrix);
    return Call(ctx, base, sub_82108328, location, out, matrix);
})

// string_begins_with(r3 string, r4 prefix of at most 256) -> bool.
H3_REPLACE_INT(8208FCD0, string_begins_with, {
    uint32_t string = ctx.r3.u32, prefix = ctx.r4.u32, length = 0;
    while (length < 256 && Load8(prefix + length) != 0)
        ++length;
    for (uint32_t i = 0; i < length; ++i)
    {
        if (Load8(string + i) != Load8(prefix + i))
            return 0;
    }
    return 1;
})

// network_session_get_id(r4 out 8 bytes) -> bool: the third session's (+96) id by
// sub_823FE230, when it has one (+24).
H3_REPLACE_INT(82094768, network_session_get_id, {
    uint32_t out = ctx.r4.u32, session = Session(96);
    if (session == 0 || Load32(session + 24) == 0)
        return 0;
    GuestFrame frame(ctx, base, 80);
    uint32_t result = Call(ctx, base, sub_823FE230, Load32(session + 0x682F0), 1u, frame.Address(0), 0u);
    if (True(result))
        Store64(out, Load64(frame.Address(0)));
    return result;
})

// object_set_velocities(r3 object, r4 linear, r5 angular, either 0) -> r3: the object's, and
// awake (sub_820E2F78, sub_820E2C20, sub_820E3070) when one is over the least.
H3_REPLACE_INT(820E2B70, object_set_velocities, {
    uint32_t object = ctx.r3.u32, linear = ctx.r4.u32, angular = ctx.r5.u32;
    GuestFrame frame(ctx, base, 32);
    Call(ctx, base, sub_82318C60, object, linear, angular, 0u);
    uint32_t result = Call(ctx, base, sub_820E2C88, object, linear, angular, 1u);
    ppc::FlushModeOff flushModeOff(ctx);
    const double least = Real(0x82000A6C);  // lis -32256 + 2668
    bool moves = linear != 0 && LengthSquared(linear) > least;
    if (!moves && !(angular != 0 && LengthSquared(angular) > least))
        return result;
    Call(ctx, base, sub_820E2F78, object, 0u);
    Call(ctx, base, sub_820E2C20, object);
    return Call(ctx, base, sub_820E3070, object);
})

// camera_point_collide(r3 point, r4 out 12 bytes) -> bool: sub_821B9F00's plane below it: the
// point goes up by the distance, the normal in out.
H3_REPLACE_INT(821153F8, camera_point_collide, {
    uint32_t point = ctx.r3.u32, out = ctx.r4.u32, hidden = ctx.r5.u32;
    GuestFrame frame(ctx, base, 96);
    uint32_t found = frame.Address(0);
    const double none = Real(0x8202251C);  // lis -32254 + 9500
    ctx.f1.f64 = none;
    Store16(frame.Address(60), 0xFFFF);
    uint32_t result = Call(ctx, base, sub_821B9F00, 1u, point, hidden, found);
    if (!True(result))
        return result;
    ppc::FlushModeOff flushModeOff(ctx);
    double distance = Real(found), side = Single(distance * none), x = Real(point), y = Real(point + 4);
    StoreFloat(point + 8, Single(distance + Real(point + 8)));
    Copy(out, found + 4, 12);
    StoreFloat(point, Single(x + side));
    StoreFloat(point + 4, Single(y + side));
    return result;
})

// object_disconnect_lights(r3 object) -> r3: sub_821BBC08 between two sub_82103460 when its flag
// 0x80 (+172) is on, with the pending update (u8 0x82F02CF0) put off.
H3_REPLACE_INT(821BBB58, object_disconnect_lights, {
    uint32_t object = ctx.r3.u32;
    bool lit = (Load32(Data(ctx, object) + 172) & 0x80) != 0;
    if (lit)
        Call(ctx, base, sub_82103460, object);
    uint32_t result = Call(ctx, base, sub_821BBC08, object);
    if (!lit)
        return result;
    constexpr uint32_t kPending = 0x82F02CF0, kBusy = 0x8274B910 + 83;  // lis -32016 + 11504, lis -32139 - 18160
    if (Load8(kPending) != 0 && Load8(kBusy) == 0)
    {
        Store8(kBusy, 0);
        Store8(kPending, 0);
    }
    return Call(ctx, base, sub_82103460, result);
})

// game_get_content_name(r3 out 256 chars) -> out: the played content's name (the game's options,
// TLS 128 + 16: +28 id, +32, +36 key), empty without one.
H3_REPLACE_INT(821EFD58, game_get_content_name, {
    uint32_t out = ctx.r3.u32, options = objects::TlsSlot(ctx, 128) + 16;
    GuestFrame frame(ctx, base, 896);
    Store8(out, 0);
    if (options == 0 || Load32(options) != 1)
        return out;
    uint32_t id = Load32(options + 28), part = Load32(options + 32);
    if (id == kNone)
        id = Call(ctx, base, sub_821E53F0, options + 36);
    if (id == kNone)
        return out;
    uint32_t item = Call(ctx, base, sub_820845A8, id, part);
    if (item == kNone)
        return out;
    if (!True(Call(ctx, base, sub_821E7238, Load32(0x8296E05C), item, frame.Address(0))))  // lis -32105 - 8104 + 4
        return out;
    Call(ctx, base, sub_82082070, out, frame.Address(328), 256u);
    Store8(out + 255, 0);
    return out;
})

// simulation_event_list_encode(r3 {u8 any, +12, +16, +20 first {type, next, size, data}}, r4 stream)
// -> r3: its counts, and each event with its bytes.
H3_REPLACE_INT(820A5810, simulation_event_list_encode, {
    uint32_t list = ctx.r3.u32, stream = ctx.r4.u32, event = 0;
    stream = Call(ctx, base, sub_82221480, stream, Load32(list + 12), 12u);
    stream = Call(ctx, base, sub_82221480, stream, Load32(list + 16), 17u);
    if (Load8(list) != 0 && int32_t(Load32(list + 12)) > 0)
        event = Load32(list + 20);
    while (event != 0)
    {
        stream = Call(ctx, base, sub_82221480, stream, Load32(event), 4u);
        stream = Call(ctx, base, sub_82221480, stream, Load32(event + 8), 10u);
        stream = Call(ctx, base, sub_82221228, stream, Load32(event + 12), Load32(event + 8) << 3);
        event = Load8(list) != 0 ? Load32(event + 4) : 0;
    }
    return stream;
})

// object_any_slot_allows(r3 unit, r4 bit) -> bool: sub_823557A8 for one of its four slots (28 bytes,
// s16 +354) with the bit in its flags (+24).
H3_REPLACE_INT(820D8188, object_any_slot_allows, {
    uint32_t object = ctx.r3.u32, bit = ctx.r4.u32, data = Data(ctx, object), slots = data + uint32_t(Short(data + 354));
    GuestFrame frame(ctx, base, 64);
    Store8(frame.Address(0), 0);
    Store8(frame.Address(1), 0);
    Call(ctx, base, sub_823556B0, object, frame.Address(0), frame.Address(1));
    uint32_t first = Load8(frame.Address(0)), second = Load8(frame.Address(1)), result = 0;
    for (uint32_t i = 0; i < 4 && !True(result); ++i)
    {
        uint32_t slot = slots + i * 28;
        if ((Load16(slot + 24) & objects::ShiftBit(bit)) != 0)
            result = Call(ctx, base, sub_823557A8, object, slot, i, first, second);
    }
    return result;
})

// actor_can_use_seat(r3 actor, r4 vehicle, r5 s16 seat) -> bool: no one else is to (sub_820B5A38), and
// its unit sits there or can (sub_820D9308).
H3_REPLACE_INT(820B5978, actor_can_use_seat, {
    uint32_t actor = ctx.r3.u32, vehicle = ctx.r4.u32, seat = ctx.r5.u32;
    if (True(Call(ctx, base, sub_820B5A38, actor, vehicle, seat, ctx.r6.u32)))
        return 0;
    uint32_t unit = Load32(Actor(ctx, actor) + 20);
    if (unit == kNone)
        return 0;
    uint32_t data = Data(ctx, unit);
    if (int16_t(seat) == Short(data + 582) && vehicle == Load32(data + 16))
        return 1;
    return True(Call(ctx, base, sub_820D9308, unit, vehicle, seat)) ? 1u : 0u;
})

// object_delete_attached(r3 object) -> r3: sub_82334BE8 for those (TLS 232) on it (+80); its
// flag 0x40 (+4) off.
H3_REPLACE_INT(82110F70, object_delete_attached, {
    uint32_t object = ctx.r3.u32, data = Data(ctx, object), result = object;
    if ((Load32(data + 4) & 0x40) != 0)
    {
        GuestFrame frame(ctx, base, 48);
        uint32_t iterator = frame.Address(4);
        Store32(iterator + 8, kNone);
        Store32(iterator + 4, kNone);
        Store32(iterator, objects::TlsSlot(ctx, 232));
        while ((result = Call(ctx, base, sub_82084740, iterator)) != 0)
        {
            if (Load32(result + 80) == object)
                Call(ctx, base, sub_82334BE8, Load32(iterator + 4), 0u);
        }
    }
    Store32(data + 4, Load32(data + 4) & ~0x40u);
    return result;
})

// content_item_matches(r3 item {u8, +4 kind, +28 user, +544 name}, r4 user or 255, r5 kind, r6 wide name) -> bool.
H3_REPLACE_INT(82095EA0, content_item_matches, {
    uint32_t item = ctx.r3.u32, user = ctx.r4.u32, kind = ctx.r5.u32, name = ctx.r6.u32;
    if (Load8(item) == 0 || Load32(item + 4) != kind || (user != 255 && Load32(item + 28) != user))
        return 0;
    if (int32_t(Call(ctx, base, sub_821981E8, item + 544)) <= 0 && (name == 0 || Call(ctx, base, sub_8208A410, name) == 0))
        return 1;
    return name != 0 && Call(ctx, base, sub_8258F5B0, item + 544, name, 256u) == 0 ? 1u : 0u;
})

// team_get_allegiance_kind(r3 s16 team, r4 {.., +6 s16}) -> the s16, or 2 for a team that is an enemy (by the
// game's kind, TLS 128 + 16: the campaign's bits are at TLS 276 + 356), else 1.
H3_REPLACE_INT(820A9D08, team_get_allegiance_kind, {
    int32_t known = Short(ctx.r4.u32 + 6), team = int16_t(ctx.r3.u16);
    if (known != 0)
        return uint32_t(known);
    uint32_t kind = Load32(objects::TlsSlot(ctx, 128) + 16), enemy = 1;
    if (kind == 2)
        enemy = Call(ctx, base, sub_82278020, 1u, uint32_t(team));
    else if (team == 1)
        enemy = 0;
    else if (kind == 1 && team >= 0 && team <= 15)
    {
        uint32_t bit = uint32_t(team) + 16;
        enemy = (Load32(objects::TlsSlot(ctx, 276) + ((bit >> 5) + 89) * 4) & (1u << (bit & 31))) == 0 ? 1 : 0;
    }
    return True(enemy) ? 2u : 1u;
})

// map_cache_files_update() -> r3: by what sub_821EFE08 says of the map (262: both, 261: if
// missing), sub_82081C70 on it or sub_821F43D0 on the two default maps.
H3_REPLACE_INT(82081DC8, map_cache_files_update, {
    GuestFrame frame(ctx, base, 800);
    uint32_t map = frame.Address(0);
    uint32_t result = Call(ctx, base, sub_821EFE08, map);
    if (!True(result))
        return result;
    if (Load8(map + 261) == 0)
    {
        uint32_t kind = Load32(map + 256);
        if (Load8(map + 260) != 0)
        {
            result = Call(ctx, base, sub_82081E90, map);
            if (result != 0)
                return result;
        }
        return Call(ctx, base, sub_82081C70, map, kind);
    }
    uint32_t first = frame.Address(528), second = frame.Address(272);
    Store8(first, 0);
    Call(ctx, base, sub_821F5CA8, 0x82001304u, first);  // lis -32256 + 4868
    Call(ctx, base, sub_821F43D0, first);
    Store8(second, 0);
    Call(ctx, base, sub_821F5CA8, 0x8203AF28u, second);  // lis -32252 - 20696
    return Call(ctx, base, sub_821F43D0, second);
})

// network_map_set(r3 {.., +4 map 272 bytes}, r4 map {name 256, +256, +260, +264, +268}) -> r3: a new one, and
// sub_823C3100 for it.
H3_REPLACE_INT(820933D8, network_map_set, {
    uint32_t owner = ctx.r3.u32, map = ctx.r4.u32, held = owner + 4;
    if (Load32(map + 256) == Load32(held + 256) && Load32(map + 260) == Load32(held + 260) && Load32(map + 264) == Load32(held + 264)
        && Call(ctx, base, sub_8258F280, map, held, 256u) == 0 && Load32(map + 268) == Load32(held + 268))
        return 0;
    Store32(held + 260, Load32(map + 260));
    Call(ctx, base, sub_82082070, held, map, 256u);
    Store8(held + 255, 0);
    Store32(held + 264, Load32(map + 264));
    Store32(held + 256, Load32(map + 256));
    Store32(held + 268, Load32(map + 268));
    return Call(ctx, base, sub_823C3100, owner);
})

// actor_release_point(r3 actor) -> r3: its point (+1488) given up for none (0x8272D274), unless
// sub_82562410 or its task (+1724 kind 3, +1728) keeps it.
H3_REPLACE_INT(820B8238, actor_release_point, {
    constexpr uint32_t kNoPoint = 0x8272D274;  // lis -32141 - 11660
    uint32_t handle = ctx.r3.u32, actor = Actor(ctx, handle);
    if (Load32(actor + 1488) == Load32(kNoPoint))
        return handle;
    uint32_t result = Call(ctx, base, sub_82562410, handle);
    if (True(result))
        return result;
    if (Load8(actor + 1836) != 0 && Load16(actor + 1828) == 1 && Load16(actor + 1724) == 3
        && Load32(actor + 1728) == Load32(actor + 1488))
        return result;
    Call(ctx, base, sub_82562330, handle, Load32(actor + 1488), 0u);
    return Call(ctx, base, sub_82562508, handle, Load32(kNoPoint));
})

// object_set_active(r3 object) -> r3: its header's flag 1 on; its light's (sub_821BBE88), and
// counted once (u8 +282 flags 2 and 4; TLS 176 + 4).
H3_REPLACE_INT(820E3EC8, object_set_active, {
    uint32_t object = ctx.r3.u32, header = Header(ctx, object), flags = Load8(header + 2);
    if ((flags & 0x81) != 0)
        return object;
    uint32_t data = Load32(header + 12);
    Store8(header + 2, flags | 1);
    uint32_t result = Call(ctx, base, sub_82112470, object, Load32(data));
    if (True(result))
        result = Call(ctx, base, sub_821BBE88, object);
    if ((Load8(data + 282) & 6) != 2)
        return result;
    uint32_t counts = objects::TlsSlot(ctx, 176);
    Store32(counts + 4, Load32(counts + 4) + 1);
    Store8(data + 282, Load8(data + 282) | 4);
    return result;
})

// biped_is_in_motion(r3 biped) -> bool: in the state 6 (u8 +1218), or but for 3 in 4 or 5, at a
// velocity (+496) over the least, or by sub_820E8F00; not with sub_820E61D0.
H3_REPLACE_INT(820E6100, biped_is_in_motion, {
    uint32_t object = ctx.r3.u32, data = Data(ctx, object);
    if (int16_t(Call(ctx, base, sub_820E61D0, object)) != 0)
        return 0;
    uint32_t state = Load8(data + 1218);
    if (state == 6)
        return 1;
    if (state == 3)
        return 0;
    ppc::FlushModeOff flushModeOff(ctx);
    if (!(std::fabs(LengthSquared(data + 496)) < Real(0x8202490C)) || state == 4 || state == 5)  // lis -32254 + 18700
        return 1;
    return True(Call(ctx, base, sub_820E8F00, object)) ? 1u : 0u;
})
