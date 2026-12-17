// Props, squads, beams and saves: longer callers
// (docs/ROADMAP.md 6.4; addresses 8223-8256). Plain H3_REPLACE_INT (replace.h)
// that store directly, in the original's order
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
PPC_EXTERN_FUNC(sub_82080618);
PPC_EXTERN_FUNC(sub_820844F0);
PPC_EXTERN_FUNC(sub_8208DC48);
PPC_EXTERN_FUNC(sub_820980E8);
PPC_EXTERN_FUNC(sub_8209B308);
PPC_EXTERN_FUNC(sub_8209CB80);
PPC_EXTERN_FUNC(sub_8209FBF0);
PPC_EXTERN_FUNC(sub_820A1150);
PPC_EXTERN_FUNC(sub_820A1B48);
PPC_EXTERN_FUNC(sub_820B0178);
PPC_EXTERN_FUNC(sub_820C17E8);
PPC_EXTERN_FUNC(sub_820C51D0);
PPC_EXTERN_FUNC(sub_820E2B70);
PPC_EXTERN_FUNC(sub_820E2C20);
PPC_EXTERN_FUNC(sub_820E84A8);
PPC_EXTERN_FUNC(sub_820ED598);
PPC_EXTERN_FUNC(sub_820EDDC0);
PPC_EXTERN_FUNC(sub_82156D30);
PPC_EXTERN_FUNC(sub_821634D0);
PPC_EXTERN_FUNC(sub_82177870);
PPC_EXTERN_FUNC(sub_821963B0);
PPC_EXTERN_FUNC(sub_82234688);
PPC_EXTERN_FUNC(sub_82260F70);
PPC_EXTERN_FUNC(sub_82261998);
PPC_EXTERN_FUNC(sub_82261D50);
PPC_EXTERN_FUNC(sub_822B7480);
PPC_EXTERN_FUNC(sub_822FBBA0);
PPC_EXTERN_FUNC(sub_822FCBB8);
PPC_EXTERN_FUNC(sub_82300598);
PPC_EXTERN_FUNC(sub_82300688);
PPC_EXTERN_FUNC(sub_82302918);
PPC_EXTERN_FUNC(sub_82302A30);
PPC_EXTERN_FUNC(sub_82350678);
PPC_EXTERN_FUNC(sub_823A2908);
PPC_EXTERN_FUNC(sub_823B08F8);
PPC_EXTERN_FUNC(sub_823B5178);
PPC_EXTERN_FUNC(sub_823C5EF0);
PPC_EXTERN_FUNC(sub_823C6A10);
PPC_EXTERN_FUNC(sub_823CAC90);
PPC_EXTERN_FUNC(sub_823CACE0);
PPC_EXTERN_FUNC(sub_823D1660);
PPC_EXTERN_FUNC(sub_82400DF8);
PPC_EXTERN_FUNC(sub_824039B0);
PPC_EXTERN_FUNC(sub_82403B60);
PPC_EXTERN_FUNC(sub_82404028);
PPC_EXTERN_FUNC(sub_82404160);
PPC_EXTERN_FUNC(sub_824084B8);
PPC_EXTERN_FUNC(sub_8245F090);
PPC_EXTERN_FUNC(sub_82482A48);
PPC_EXTERN_FUNC(sub_8248A608);
PPC_EXTERN_FUNC(sub_8248A820);
PPC_EXTERN_FUNC(sub_8248B298);
PPC_EXTERN_FUNC(sub_8248B310);
PPC_EXTERN_FUNC(sub_825018A0);
PPC_EXTERN_FUNC(sub_825051F0);
PPC_EXTERN_FUNC(sub_8250DF90);
PPC_EXTERN_FUNC(sub_82511550);
PPC_EXTERN_FUNC(sub_82554200);
PPC_EXTERN_FUNC(sub_82557150);
PPC_EXTERN_FUNC(sub_82557338);
PPC_EXTERN_FUNC(sub_8256CFB0);
PPC_EXTERN_FUNC(sub_8257EAD8);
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

    uint32_t TlsElement(const PPCContext& ctx, uint32_t slot, uint32_t handle, uint32_t size)
    {
        return Element(objects::TlsSlot(ctx, slot), handle, size);
    }

    uint32_t Actor(const PPCContext& ctx, uint32_t handle) { return TlsElement(ctx, 92, handle, 2700); }

    void Copy12(uint32_t to, uint32_t from)
    {
        for (uint32_t i = 0; i < 12; i += 4)
            Store32(to + i, Load32(from + i));
    }

    // The network session the manager (0x82F11308) has established, or 0.
    uint32_t EstablishedSession()
    {
        if (Load8(0x82F11308) == 0)  // lis -32015 + 4872
            return 0;
        uint32_t session = Load32(0x82F11308 + 88), state = Load32(session + 0x679F8);
        return state >= 4 && state < 10 ? session : 0;
    }

    // The system's clock, or the held one while its flag is on.
    uint32_t ClockNow(PPCContext& ctx, uint8_t* base, h3::native::GuestFunction clock)
    {
        return Load8(0x828C447C) != 0 ? Load32(0x828C4480) : Call(ctx, base, clock);  // lis -32116 + 17532
    }
}

// actor_clump_update(r3 clump) -> r3: its importance (+52): the greatest of its props' (TLS
// 144: +16, next +28) over 0, or 1; its wait (s16 +56) one less.
H3_REPLACE_INT(825543D8, actor_clump_update, {
    ppc::FlushModeOff flushModeOff(ctx);
    uint32_t handle = ctx.r3.u32, clump = TlsElement(ctx, 160, handle, 264), result = handle;
    double greatest = Real(0x8202251C);  // lis -32254 + 8700 + 800
    bool any = false;
    for (uint32_t prop = Load32(clump + 28); prop != kNone;)
    {
        uint32_t element = TlsElement(ctx, 144, prop, 196), next = Load32(element + 28);
        result = Call(ctx, base, sub_82554200, handle, prop);
        double value = Real(element + 16);
        if (value > greatest)
        {
            greatest = value;
            any = true;
        }
        prop = next;
    }
    StoreFloat(clump + 52, any ? greatest : Real(0x820221FC));
    if (Short(clump + 56) > 0)
        Store16(clump + 56, Load16(clump + 56) - 1);
    return result;
})

// actor_prop_unlink(r3 prop reference {.., +8 actor, +36 next, +40 previous}) -> r3: out of
// its actor's list (+100; TLS 104, 60 bytes), then sub_825018A0.
H3_REPLACE_INT(82557508, actor_prop_unlink, {
    uint32_t prop = ctx.r3.u32, actor = Actor(ctx, Load32(prop + 8)), previous = Load32(prop + 40), handle;
    uint32_t link = previous == kNone ? actor + 100 : TlsElement(ctx, 104, previous, 60) + 36;
    handle = Load32(link);
    Store32(link, Load32(prop + 36));
    uint32_t next = Load32(prop + 36);
    if (next != kNone)
        Store32(TlsElement(ctx, 104, next, 60) + 40, Load32(prop + 40));
    uint32_t result = Call(ctx, base, sub_825018A0, Load32(prop + 8), handle);
    Store32(prop + 8, kNone);
    Store32(prop + 40, kNone);
    Store32(prop + 36, kNone);
    return result;
})

// network_squad_get_start_error() -> why a squad can't start: 18 for one that is not ready (sub_823B08F8),
// 7 for too many players (+4552 over sub_823D1660), or 0.
H3_REPLACE_INT(823B0980, network_squad_get_start_error, {
    uint32_t session = EstablishedSession();
    if (session == 0)
        return 0;
    if (True(Call(ctx, base, sub_823B08F8)))
        return 18;
    int32_t limit = int32_t(Call(ctx, base, sub_823D1660, session));
    return int32_t(Load32(session + 4552)) > limit ? 7u : 0u;
})

// simulation_queue_add_update(r3 queue {.., +5020, +5024 last, +5028 and +5032 counts, +5036 first,
// +5040 last}, r4 update 5288 bytes, r5 {12 bytes}) -> bool: a copy at its end.
H3_REPLACE_INT(823BF3D8, simulation_queue_add_update, {
    uint32_t queue = ctx.r3.u32, update = ctx.r4.u32, metadata = ctx.r5.u32;
    uint32_t entry = Call(ctx, base, sub_8257EAD8, Load32(0x828087A0), 5320u);  // lis -32127 - 30852 + 36
    if (entry == 0)
        return 0;
    uint32_t last = Load32(queue + 5040);
    Store32(last == 0 ? queue + 5036 : last + 5316, entry);
    Store32(entry, 0);
    Copy12(entry + 5292, metadata);
    Store32(entry + 5316, 0);
    uint32_t counts[] = {Load32(queue + 5028), Load32(queue + 5032)};
    Store32(queue + 5040, entry);
    Store32(queue + 5028, counts[0] + 1);
    Store32(queue + 5032, counts[1] + 1);
    Call(ctx, base, sub_8258E090, entry + 4, update, 5288u);
    Store32(queue + 5020, 0);
    Store32(queue + 5024, Load32(update));
    return 1;
})

// online_files_update() -> r3: the downloads' (0x830C8A00, while flag 1 of u8 +8) each step for
// its +44 slots; flag 2 off when it is done (kind 0, or 1 by sub_82404160).
H3_REPLACE_INT(82403448, online_files_update, {
    constexpr uint32_t kFiles = 0x830C8A00;  // lis -31987 - 30208
    if ((Load8(kFiles + 8) & 1) == 0)
        return ctx.r3.u32;
    uint32_t result = Call(ctx, base, sub_82404028, kFiles);
    for (int32_t i = 0; i < int32_t(Load32(kFiles + 44)); ++i)
    {
        Call(ctx, base, sub_82403B60, kFiles, uint32_t(i));
        result = Call(ctx, base, sub_824039B0, kFiles, uint32_t(i));
    }
    if ((Load8(kFiles + 8) & 2) == 0)
        return result;
    uint32_t kind = Load32(kFiles);
    result = kind == 0 ? 1u : kind == 1 ? Call(ctx, base, sub_82404160, kFiles) : 0u;
    if (True(result))
        Store8(kFiles + 8, Load8(kFiles + 8) & ~2u);
    return result;
})

// widget_update_tree(r3 widget, r4) -> r3: all below it but those of type 8, it
// (sub_8248A820); loaded, the types 3, 4 (u8 +304) and 7 (+317) know it.
H3_REPLACE_INT(8248A608, widget_update_tree, {
    uint32_t widget = ctx.r3.u32, time = ctx.r4.u32;
    for (uint32_t child = Call(ctx, base, sub_82482A48, widget + 28); child != 0; child = Call(ctx, base, sub_82482A48, child + 40))
    {
        if (Load32(child + 8) != 8)
            Call(ctx, base, sub_8248A608, child, time);
    }
    Call(ctx, base, sub_8248A820, widget, time);
    uint32_t result = Call(ctx, base, sub_8248B298, widget);
    if (!True(result))
        return result;
    result = Call(ctx, base, sub_8248B310, widget);
    if (!True(result))
        return result;
    uint32_t type = Load32(widget + 8);
    if (type == 3 || type == 4)
        Store8(widget + 304, 1);
    else if (type == 7 && Load8(widget + 316) != 0)
        Store8(widget + 317, 1);
    return result;
})

// object_tree_damage(r3, r4, r5, r6 object, r8, r9, r10, f1 .. f3, a s16, a u8) -> r3:
// sub_82260F70 for each object sub_82261D50 lists with it, and by the last
// argument sub_82261998.
H3_REPLACE_INT(82260E70, object_tree_damage, {
    uint32_t a = ctx.r3.u32, b = ctx.r4.u32, c = ctx.r5.u32, object = ctx.r6.u32, first = ctx.r8.u32, d = ctx.r9.u32, e = ctx.r10.u32;
    const double reals[] = {ctx.f1.f64, ctx.f2.f64, ctx.f3.f64};
    uint32_t kind = Load16(ctx.r1.u32 + 86), collide = Load8(ctx.r1.u32 + 103);  // stack arguments
    GuestFrame frame(ctx, base, 2192);
    uint32_t list = frame.Address(16);
    Store32(list, 0);
    uint32_t result = Call(ctx, base, sub_82261D50, object, list);
    for (int32_t i = 0; i < int32_t(Load32(list)); ++i)
    {
        uint32_t entry = list + 4 + uint32_t(i) * 4;
        Store16(frame.Address(6), kind);  // stack argument
        ctx.f1.f64 = reals[0];
        ctx.f2.f64 = reals[1];
        result = Call(ctx, base, sub_82260F70, a, b, c, Load32(entry), 0u, i == 0 ? first : 0u, d, e);
        if (collide == 0)
            continue;
        Store32(frame.Address(4), e);  // stack argument
        ctx.f1.f64 = reals[0];
        ctx.f2.f64 = reals[2];
        ctx.f3.f64 = reals[1];
        result = Call(ctx, base, sub_82261998, a, c, Load32(entry), 0u, kind, 0u, 0u, result);
    }
    return result;
})

// rasterizer_resolve_texture(r3 {texture}, r4 flags) -> r3: sub_82177870 on it from the device
// (0x828C4694), with more flags for two of the formats.
H3_REPLACE_INT(824505B0, rasterizer_resolve_texture, {
    uint32_t reference = ctx.r3.u32, flags = ctx.r4.u32, texture = Load32(reference);
    GuestFrame frame(ctx, base, 96);
    uint32_t description = frame.Address(32);
    if (texture != 0 && texture != kNone && True(Call(ctx, base, sub_8245F090, texture, 0u, description)))
    {
        uint32_t format = Load32(description);
        if (format == 0x1A20015A || format == 0x2D22AB9F)
            flags |= 0xEC000000;
    }
    texture = Load32(reference);
    Store32(frame.Address(20), 0);  // stack arguments
    Store32(frame.Address(12), 0);
    ctx.f1.f64 = Real(0x820221FC);  // lis -32254 + 8700
    return Call(ctx, base, sub_82177870, Load32(0x828C4694), flags, 0u, texture != kNone ? texture : 0u, 0u, 0u, 0u, 0u);  // lis -32116 + 18068
})

// lobby_is_starting() -> bool: the squad's countdown runs: by its state (248 bytes, kept at
// 0x828976A8: the kinds 4 and 5), or by the session's.
H3_REPLACE_INT(82479DE0, lobby_is_starting, {
    if (!True(Call(ctx, base, sub_823B08F8)))
    {
        uint32_t kind = Call(ctx, base, sub_8208DC48);
        if (kind != 2 && kind != 3)
            return 0;
        uint32_t session = Call(ctx, base, sub_823B5178);
        return session != 0 ? Load8(session + 260) & 1 : 0u;
    }
    constexpr uint32_t kKnown = 0x828976A8;  // lis -32119 + 30376
    GuestFrame frame(ctx, base, 272);
    uint32_t status = frame.Address(0), starting = 0;
    Call(ctx, base, sub_823A2908, status);
    Call(ctx, base, sub_8258E090, kKnown, status, 248u);
    uint32_t kind = Load32(status);
    if (kind == 0)
        starting = Load8(kKnown - 148);
    else if (Load8(status + 77) != 0)
        starting = kind == 4 || (kind == 5 && Load8(status + 76) != 0) ? 1 : 0;
    Store8(kKnown - 148, starting);
    return starting;
})

// actor_check_follow(r3 actor) -> r3: sub_825051F0 while it may (u8 +833, s16 +1178 under 9)
// and its squad's (TLS 132) point has not the flag 4 (56 bytes, TLS 732).
H3_REPLACE_INT(82503700, actor_check_follow, {
    uint32_t handle = ctx.r3.u32, actor = Actor(ctx, handle), squad = Load32(actor + 48), result = handle;
    if (Load8(actor + 833) == 0)
        return result;
    if (squad != kNone)
    {
        uint32_t element = TlsElement(ctx, 132, squad, 176);
        result = Call(ctx, base, sub_820B0178, element);
        if (True(result))
        {
            uint32_t zone = Load32(objects::TlsSlot(ctx, 368) + 68) + Load16(element + 96) * 10;
            int32_t point = int16_t(Load16(zone + 2) + Load16(element + 98));
            if ((Load16(objects::TlsSlot(ctx, 732) + uint32_t(point) * 56 + 10) & 4) != 0)
                return result;
        }
    }
    if (Short(actor + 1178) >= 9)
        return result;
    return Call(ctx, base, sub_825051F0, handle, 0u, 0u);
})

// zone_update_squads(r3 zone, r4, r5 {8 bytes: u8 +6}, r6 bits, r7, r8) -> r3: for its squads
// (TLS 368: s16 +4; TLS 132: next s16 +168) in the bits without an answer.
H3_REPLACE_INT(8250EB78, zone_update_squads, {
    uint32_t zone = ctx.r3.u32, time = ctx.r4.u32, answers = ctx.r5.u32, bits = ctx.r6.u32, a = ctx.r7.u32, b = ctx.r8.u32, result = zone;
    for (uint32_t squad = uint32_t(Short(TlsElement(ctx, 368, zone, 10) + 4)); squad != kNone;)
    {
        uint32_t element = TlsElement(ctx, 132, squad, 176), next = uint32_t(Short(element + 168));
        uint32_t index = uint32_t(Short(element + 98));
        if ((Load32(bits + uint32_t(int32_t(index) >> 5) * 4) & (1u << (index & 31))) != 0 && Load8(answers + index * 8 + 6) == 0)
        {
            Call(ctx, base, sub_82511550, squad, zone, time, 1u);
            result = Call(ctx, base, sub_8250DF90, squad, 1u, answers, a, b);
        }
        squad = next;
    }
    return result;
})

// beam_submit(r3 beam {.., +12, +16 location, +28 radius}) -> r3: in view
// (sub_82156D30), sub_821634D0 with the callback 0x822B7600.
H3_REPLACE_INT(822B7730, beam_submit, {
    uint32_t beam = ctx.r3.u32, location = TlsElement(ctx, 504, Load32(beam + 16), 48);
    ctx.f1.f64 = Real(beam + 28);
    uint32_t result = Call(ctx, base, sub_82156D30, Load32(0x82A18D10) + 160, location + 20);  // lis -32098 + 32416 + 0x30E70
    if (result == 0)
        return result;
    uint32_t system = TlsElement(ctx, 404, Load32(location + 8), 44);
    uint32_t definition = Load32(objects::RawTagAddress(Load32(system + 16)) + 4) + Load32(beam + 12) * 520;
    ctx.f1.f64 = ctx.f2.f64 = Real(0x8202251C);  // lis -32254 + 9500
    return Call(ctx, base, sub_821634D0, location + 20, 0u, 0u, uint32_t(Load8(definition + 58)), 0x822B7600u, beam, kNone);  // lis -32213 + 30208
})

// object_apply_friction(r3 {.., +4 amount}, r4 object, r5 {.., +8 rotation}) -> r3: its velocity
// less along one of its axes, by its definition's (+884: +24, +108).
H3_REPLACE_INT(82378AF8, object_apply_friction, {
    ppc::FlushModeOff flushModeOff(ctx);
    uint32_t input = ctx.r3.u32, object = ctx.r4.u32, rotation = ctx.r5.u32 + 8;
    uint32_t definition = Load32(objects::RawTagAddress(Load32(Data(ctx, object))) + 884);
    double time = Real(definition + 24);
    if (!(std::fabs(time) > Real(0x8203AA78)))  // lis -32252 - 21896
        return input;
    double step = Single(Real(objects::TlsSlot(ctx, 188) + 8) / time), amount = Single(std::fabs(Real(input + 4)) * step);
    double scale = Single(-(amount * Real(definition + 108) - Real(0x820221FC)));  // lis -32254 + 8700
    GuestFrame frame(ctx, base, 48);
    uint32_t velocity = frame.Address(0);
    Call(ctx, base, sub_8209CB80, object, 0u, velocity);
    Call(ctx, base, sub_8209FBF0, rotation, velocity, velocity);
    StoreFloat(velocity, Single(Real(velocity) * scale));
    Call(ctx, base, sub_820ED598, rotation, velocity, velocity);
    return Call(ctx, base, sub_820E2B70, object, 0u, velocity);
})

// simulation_players_are_ready(r3 world {.., +8 kind, +24 state}) -> bool: none of its players
// (sub_820980E8) waits (u8 +124), in the state 4 of a kind that has them.
H3_REPLACE_INT(823BF610, simulation_players_are_ready, {
    uint32_t world = ctx.r3.u32, kind = Load32(world + 8);
    if (kind == 4 || kind == 6 || kind == 8 || Load32(world + 24) != 4 || kind == 1 || kind == 2)
        return 1;
    GuestFrame frame(ctx, base, 32);
    uint32_t found = frame.Address(0), iterator = frame.Address(8);
    Store32(iterator, 20);
    Store32(iterator + 4, 0);
    while (True(Call(ctx, base, sub_820980E8, world, iterator, found)))
    {
        if (Load8(Load32(found) + 124) == 0)
            return 0;
    }
    return 1;
})

// network_saves_retry() -> r3: the four saves (2336 bytes, 0x83090D60: u8, +48 state) in the
// states 1 and 4: waiting for a device (u8 +52), given up, or tried again.
H3_REPLACE_INT(823C6108, network_saves_retry, {
    uint32_t result = ctx.r3.u32;
    for (uint32_t i = 0; i < 4; ++i)
    {
        uint32_t save = 0x83090D60 + i * 2336, waiting = save + 52, state = Load32(save + 48);  // lis -31991 + 3392 + 32
        if (Load8(save) == 0 || (state != 1 && state != 4))
            continue;
        result = Call(ctx, base, sub_824084B8, i);
        bool waits = Load8(waiting) != 0;
        if (result == 1)
        {
            if (!waits)
                Store8(waiting, 1);
            continue;
        }
        if (waits)
            Store8(waiting, 0);
        uint32_t id = Load16(save + 8);
        if ((id & 0xF) == 9 && (id & 0xC0) != 0)
        {
            Store32(save + 48, 3);
            Store32(save + 60, 0);
            result = Call(ctx, base, sub_823C6A10, i);
        }
        else
        {
            Call(ctx, base, sub_823C5EF0, i);
            result = ClockNow(ctx, base, sub_82080608);
            Store32(save + 56, result);
        }
    }
    return result;
})

// scenario_path_get_direction(r3 s16 list, r4 s16 index, r5 out) -> bool: the direction between the
// first two points (+192, +196: 16 bytes) of the scenario's path (204 bytes),
// or of the first one it follows (s16 +146) that has any.
H3_REPLACE_INT(82510E20, scenario_path_get_direction, {
    ppc::FlushModeOff flushModeOff(ctx);
    int32_t list = int16_t(ctx.r3.u16), index = int16_t(ctx.r4.u16);
    uint32_t out = ctx.r5.u32;
    uint32_t paths = 0, path = 0;
    for (;; index = Short(path + 146))
    {
        if (index == -1)
            return 0;
        if (paths == 0)
            paths = Load32(Load32(Load32(0x827CFF08) + 1824) + uint32_t(list * 20) + 12);  // lis -32131 - 248
        path = paths + uint32_t(index * 204);
        if (int32_t(Load32(path + 192)) > 0)
            break;
    }
    uint32_t points = Load32(path + 196);
    GuestFrame frame(ctx, base, 64);
    uint32_t from = frame.Address(0), to = frame.Address(16);
    Call(ctx, base, sub_820C51D0, points, from);
    Call(ctx, base, sub_820C51D0, points + 16, to);
    for (uint32_t i = 0; i < 12; i += 4)
        StoreFloat(out + i, Single(Real(to + i) - Real(from + i)));
    Call(ctx, base, sub_8209B308, out);
    return ctx.f1.f64 > Real(0x8202251C) ? 1u : 0u;  // lis -32254 + 9500
})

// effect_system_set_scales(r3 system, r4 tag, f1, f2, r7 u8 now) -> bool: its two scales (+76, +80)
// with flag 0x800, updated (sub_82234688) when asked or by flag 2 or 32.
H3_REPLACE_INT(8223B560, effect_system_set_scales, {
    uint32_t handle = ctx.r3.u32, tag = ctx.r4.u32, array = objects::TlsSlot(ctx, 136), index = handle & 0xFFFF;
    bool now = True(ctx.r7.u32);
    double scales[] = {ctx.f1.f64, ctx.f2.f64};
    if (handle == kNone || int32_t(index) >= int32_t(Load32(array + 56)))
        return 0;
    uint32_t system = Load32(array + 68) + Load32(array + 36) * index;
    int32_t salt = Short(system);
    if (salt == 0 || salt != int32_t(handle) >> 16 || Load32(system + 8) != tag)
        return 0;
    uint32_t flags = Load32(system + 4) | 0x800;
    Store32(system + 4, flags);
    GuestFrame frame(ctx, base, 48);  // sub_82234688 sends what is on the stack
    if (now || (flags & 0x22) != 0)
        Call(ctx, base, sub_82234688, handle);
    StoreFloat(system + 76, scales[0]);
    StoreFloat(system + 80, scales[1]);
    return 1;
})

// beam_effect_update(r3 effect {.., +20 location, u16 +24 flags}, f1) -> r3: each beam (TLS
// 536, 52 bytes: next +4) at each location (TLS 504: next +4); flag 8.
H3_REPLACE_INT(822B6DC0, beam_effect_update, {
    uint32_t effect = ctx.r3.u32;
    double delta = ctx.f1.f64;
    GuestFrame frame(ctx, base, 144);
    uint32_t state = frame.Address(0);
    StoreFloat(state + 56, Real(0x8202251C));  // lis -32254 + 9500
    Store32(state, 0);
    Store32(state + 4, 0);
    Store32(state + 8, 0);
    Store32(state + 60, 2048);
    Store32(state + 64, Load32(0x828C442C));  // lis -32116 + 17452
    uint32_t result = Call(ctx, base, sub_82300688, state, effect);
    for (uint32_t handle = Load32(effect + 20); handle != kNone;)
    {
        uint32_t location = TlsElement(ctx, 504, handle, 48);
        if (location != Load32(state + 4))
        {
            Store32(state + 4, location);
            result = Call(ctx, base, sub_82300598, state, 0u);
        }
        for (uint32_t beam = Load32(location + 12); beam != kNone;)
        {
            uint32_t element = TlsElement(ctx, 536, beam, 52);
            ctx.f1.f64 = delta;
            result = Call(ctx, base, sub_822B7480, element, 0u, state);
            beam = Load32(element + 4);
        }
        handle = Load32(location + 4);
    }
    Store16(effect + 24, Load16(effect + 24) | 8);
    return result;
})

// animation_channel_sample(r3 channel {graph, .., +8 animation}, r4, r8, r9, r10, f1 .. f3) -> r3:
// sub_82302A30 with its animation, when it has one.
H3_REPLACE_INT(822FB790, animation_channel_sample, {
    uint32_t channel = ctx.r3.u32, owner = ctx.r4.u32, mask = ctx.r8.u32, events = ctx.r9.u32, out = ctx.r10.u32;
    double f1 = ctx.f1.f64, f2 = ctx.f2.f64, f3 = ctx.f3.f64;
    if (Load8(channel + 17) == 0 || Load32(channel) == kNone || Load16(channel + 10) >= 0x8000)
        return channel;
    uint32_t animation = Call(ctx, base, sub_820EDDC0, objects::RawTagAddress(Load32(channel)), Load32(channel + 8));
    if (animation == 0)
        return animation;
    GuestFrame frame(ctx, base, 128);
    uint32_t both = frame.Address(16);
    uint32_t known = Call(ctx, base, sub_822FBBA0, channel, 0u, events);
    if (!True(Call(ctx, base, sub_82302918, known, mask, both)))
        both = 0;
    Store32(frame.Address(4), out);  // stack argument
    ctx.f1.f64 = f1;
    ctx.f2.f64 = f2;
    ctx.f3.f64 = f3;
    return Call(ctx, base, sub_82302A30, Load32(channel), owner, events, 0u, 0u, animation, 0u, both);
})

// contact_batch_fill(r3 batch, r4 index, r5 place, r6 contact) -> r3: its entry (20 bytes,
// +420), and for a new place (52 bytes: +20 count) its clusters.
H3_REPLACE_INT(8233DFF8, contact_batch_fill, {
    uint32_t batch = ctx.r3.u32, index = ctx.r4.u32, place = ctx.r5.u32, contact = ctx.r6.u32, result = batch;
    uint32_t group = batch + place * 52, entry = batch + (index + 21) * 20;
    Store32(entry, Load32(contact + 36));
    Store32(entry + 4, Load32(contact + 40));
    uint32_t z = Load32(contact + 44);
    Store32(entry + 12, place);
    Store32(entry + 8, z);
    StoreFloat(entry + 16, Real(contact + 84));
    if (Load32(group + 20) == 0)
    {
        Store32(group, Load32(contact));
        Copy12(group + 4, contact + 8);
        Store8(group + 16, Load8(contact + 136));
        Copy12(group + 24, contact + 36);
        Store16(group + 36, Load16(contact + 32));
        Store16(group + 38, Load16(contact + 34));
        ctx.f1.f64 = Real(0x82026484);  // lis -32254 + 25732
        result = Call(ctx, base, sub_820A1150, uint32_t(Load16(group + 36)), group + 24, contact + 8, 4u, group + 40, 0u);
        Store32(group + 48, result);
    }
    Store32(group + 20, Load32(group + 20) + 1);
    return result;
})

// vehicle_reset_seats(r3 unit) -> r3: its seats' states (12 bytes, +540), its weapons
// (sub_82350678) and its dialogue's (+624 .. +640) back to none.
H3_REPLACE_INT(8234EA98, vehicle_reset_seats, {
    uint32_t unit = ctx.r3.u32, data = Data(ctx, unit), definition = objects::RawTagAddress(Load32(data));
    for (int32_t i = 0; i < int32_t(Load32(definition + 1104)); ++i)
    {
        uint32_t seat = data + uint32_t(i + 45) * 12;
        Store8(seat, 0);
        Store16(seat + 4, 0);
    }
    for (int32_t i = 0; i < int32_t(Load32(definition + 1092)); ++i)
        Call(ctx, base, sub_82350678, unit, uint32_t(i), 0u);
    data = Data(ctx, unit);
    Store16(data + 628, kNone);
    Store16(data + 630, kNone);
    StoreFloat(data + 632, Real(0x8202251C));  // lis -32254 + 9500
    Store32(data + 624, kNone);
    Store32(data + 636, kNone);
    Store32(data + 640, 0);
    return Call(ctx, base, sub_820E2C20, unit);
})

// unit_get_animation_end(r3 unit, r4, r5, r6 u8 own, r7, r8 out) -> bool: the animation
// sub_820E84A8 chooses for it, its end's matrix by sub_822FCBB8.
H3_REPLACE_INT(82361D58, unit_get_animation_end, {
    uint32_t unit = ctx.r3.u32, name = ctx.r4.u32, a = ctx.r5.u32, b = ctx.r7.u32, out = ctx.r8.u32;
    uint32_t mode = True(ctx.r6.u32) ? 1 : 226;
    GuestFrame frame(ctx, base, 112);
    uint32_t chosen = frame.Address(16);
    Store32(frame.Address(4), chosen);  // stack argument
    uint32_t data = Data(ctx, unit), state = data + uint32_t(Short(data + 336));
    Store16(chosen, kNone);
    Store16(chosen + 2, kNone);
    Call(ctx, base, sub_820E84A8, state, name, mode, 1u, a, b, frame.Address(48), frame.Address(32));
    if (Short(chosen + 2) < 0)
        return 0;
    uint32_t model = Load32(objects::RawTagAddress(Load32(objects::RawTagAddress(Load32(data)) + 64)) + 12);
    ctx.f1.f64 = Real(0x8202251C);  // lis -32254 + 9500
    Call(ctx, base, sub_822FCBB8, Load32(state + 124), Load32(chosen), 0u, model != kNone ? objects::RawTagAddress(model) : 0u, out);
    return 1;
})

// network_session_report_players() -> r3: sub_82400DF8 for each player (312 bytes, +4528) of the session
// that is on another machine, with the game's id (TLS 128: u64 +24).
H3_REPLACE_INT(824024A0, network_session_report_players, {
    GuestFrame frame(ctx, base, 48);
    uint32_t found = frame.Address(0);
    Store32(found, 0);
    uint32_t result = Call(ctx, base, sub_820844F0, found);
    if (!True(result))
        return result;
    uint32_t session = Load32(found), state = Load32(session + 0x679F8);
    if (state < 4 || state >= 10)
        return result;
    uint32_t peers = session + 32, own = Load32(peers + 19060);
    uint32_t id[] = {0, 0};
    if (True(Call(ctx, base, sub_82080618)))
    {
        uint32_t game = objects::TlsSlot(ctx, 128);
        id[0] = Load32(game + 24);
        id[1] = Load32(game + 28);
    }
    Store32(found, id[0]);
    Store32(found + 4, id[1]);
    uint32_t player = Call(ctx, base, sub_823CAC90, peers);
    while (player != kNone)
    {
        uint32_t entry = peers + player * 312 + 4528, peer = Load32(entry + 12), count = Load32(entry + 128);
        if (peer != own && count != 0)
            Call(ctx, base, sub_82400DF8, entry + 96, peers + peer * 280 + 40, entry + 232, found, count);
        player = Call(ctx, base, sub_823CACE0, peers, player);
    }
    return player;
})

// actor_get_velocity(r3 actor, r4 out) -> r3: the velocity of its vehicle (+912, while it
// drives: u8 +901) or unit: sub_820A1B48, or +424 and sub_820C17E8.
H3_REPLACE_INT(8251C5C8, actor_get_velocity, {
    uint32_t out = ctx.r4.u32, actor = Actor(ctx, ctx.r3.u32), object = Load32(actor + 20);
    if (Load8(actor + 901) != 0 && Load32(actor + 912) != kNone)
    {
        object = Load32(actor + 912);
        uint32_t header = Header(ctx, object);
        if (Load8(header + 3) == 1 && (Load32(objects::RawTagAddress(Load32(Load32(header + 12))) + 780) & 8) != 0)
            return Call(ctx, base, sub_820A1B48, object, out, 0u);
    }
    Copy12(out, Data(ctx, object) + 424);
    return Call(ctx, base, sub_820C17E8, object, out, 0u);
})

// actor_clump_add_prop(r3 clump, r4 prop) -> r3: into its list (TLS 144: next +28, TLS 160: +28)
// and known to all of its actors (+32, next +112) by sub_82557150.
H3_REPLACE_INT(82557230, actor_clump_add_prop, {
    ppc::FlushModeOff flushModeOff(ctx);
    uint32_t prop = ctx.r4.u32, clump = TlsElement(ctx, 160, ctx.r3.u32, 264), element = TlsElement(ctx, 144, prop, 196);
    uint32_t result = ctx.r3.u32;
    GuestFrame frame(ctx, base, 64);
    Store32(element + 28, Load32(clump + 28));
    double least = Real(clump + 48);
    Store32(clump + 28, prop);
    double value = Real(element + 12);
    if (least > value)
        StoreFloat(clump + 48, value);
    for (uint32_t actor = Load32(clump + 32); actor != kNone;)
    {
        uint32_t next = Load32(Actor(ctx, actor) + 112);
        uint32_t reference = Call(ctx, base, sub_82557150, prop, actor);
        result = reference;
        if (reference != kNone)
        {
            element = TlsElement(ctx, 144, prop, 196);
            uint32_t added = TlsElement(ctx, 104, reference, 60), head = Load32(element + 32);
            if (head != kNone)
                Store32(TlsElement(ctx, 104, head, 60) + 48, reference);
            Store32(added + 44, head);
            Store32(element + 32, reference);
            Store32(added + 12, prop);
            result = Call(ctx, base, sub_82557338, actor, reference);
        }
        actor = next;
    }
    return result;
})

// actor_move_by_direction(r3 actor, r4, r5, r6) -> r3: sub_8256CFB0 along where it goes: its move's
// (+2068, flag 2 of +1720), its path's (sub_821963B0), or where it looks.
H3_REPLACE_INT(8256D068, actor_move_by_direction, {
    ppc::FlushModeOff flushModeOff(ctx);
    uint32_t handle = ctx.r3.u32, a = ctx.r4.u32, b = ctx.r5.u32, c = ctx.r6.u32, actor = Actor(ctx, handle);
    double none = Real(0x8202251C);  // lis -32254 + 9500
    GuestFrame frame(ctx, base, 80);
    uint32_t direction = frame.Address(0);
    bool known = false;
    if ((Load32(actor + 1720) & 2) != 0)
    {
        StoreFloat(direction + 8, none);
        Store32(direction, Load32(actor + 2068));
        Store32(direction + 4, Load32(actor + 2072));
        Call(ctx, base, sub_8209B308, direction);
        known = ctx.f1.f64 != none;
    }
    else if (Short(actor + 1512) >= 3)
        known = True(Call(ctx, base, sub_821963B0, actor + 1516, handle, 1u, 0u, direction, 0u, 0u));
    if (!known)
        Copy12(direction, actor + 940);
    ctx.f1.f64 = none;
    return Call(ctx, base, sub_8256CFB0, handle, a, 0u, b, direction, c);
})
