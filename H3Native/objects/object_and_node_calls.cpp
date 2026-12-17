// Nodes, colors, constants, contacts and actors' states: longer callers
// (docs/ROADMAP.md 6.4; addresses 8220-8256). Plain H3_REPLACE_INT (replace.h)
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

PPC_EXTERN_FUNC(sub_8209A080);
PPC_EXTERN_FUNC(sub_8209B308);
PPC_EXTERN_FUNC(sub_8209C9F8);
PPC_EXTERN_FUNC(sub_8209CE30);
PPC_EXTERN_FUNC(sub_8209F668);
PPC_EXTERN_FUNC(sub_8209F8F0);
PPC_EXTERN_FUNC(sub_8209F9D0);
PPC_EXTERN_FUNC(sub_8209FDE0);
PPC_EXTERN_FUNC(sub_820A0538);
PPC_EXTERN_FUNC(sub_820A1CB8);
PPC_EXTERN_FUNC(sub_820A1D78);
PPC_EXTERN_FUNC(sub_820ADB80);
PPC_EXTERN_FUNC(sub_820B0178);
PPC_EXTERN_FUNC(sub_820B6668);
PPC_EXTERN_FUNC(sub_820C5078);
PPC_EXTERN_FUNC(sub_820C51D0);
PPC_EXTERN_FUNC(sub_820EB010);
PPC_EXTERN_FUNC(sub_820F3050);
PPC_EXTERN_FUNC(sub_821099A8);
PPC_EXTERN_FUNC(sub_82119EA0);
PPC_EXTERN_FUNC(sub_8211A000);
PPC_EXTERN_FUNC(sub_8211A5F8);
PPC_EXTERN_FUNC(sub_82122710);
PPC_EXTERN_FUNC(sub_8214D8E0);
PPC_EXTERN_FUNC(sub_82165998);
PPC_EXTERN_FUNC(sub_82170F30);
PPC_EXTERN_FUNC(sub_82171020);
PPC_EXTERN_FUNC(sub_821711D0);
PPC_EXTERN_FUNC(sub_82233C90);
PPC_EXTERN_FUNC(sub_82235728);
PPC_EXTERN_FUNC(sub_822401D8);
PPC_EXTERN_FUNC(sub_8228E078);
PPC_EXTERN_FUNC(sub_8228E1A8);
PPC_EXTERN_FUNC(sub_8228E838);
PPC_EXTERN_FUNC(sub_8228F050);
PPC_EXTERN_FUNC(sub_82298540);
PPC_EXTERN_FUNC(sub_82298678);
PPC_EXTERN_FUNC(sub_822B42B0);
PPC_EXTERN_FUNC(sub_822B4450);
PPC_EXTERN_FUNC(sub_822FBF28);
PPC_EXTERN_FUNC(sub_822FE450);
PPC_EXTERN_FUNC(sub_8231E108);
PPC_EXTERN_FUNC(sub_8232FBB8);
PPC_EXTERN_FUNC(sub_82334D00);
PPC_EXTERN_FUNC(sub_823496A8);
PPC_EXTERN_FUNC(sub_823497F8);
PPC_EXTERN_FUNC(sub_823CAC90);
PPC_EXTERN_FUNC(sub_823CACE0);
PPC_EXTERN_FUNC(sub_824470D0);
PPC_EXTERN_FUNC(sub_8245D798);
PPC_EXTERN_FUNC(sub_82460F78);
PPC_EXTERN_FUNC(sub_82461CA8);
PPC_EXTERN_FUNC(sub_825006F0);
PPC_EXTERN_FUNC(sub_825025C8);
PPC_EXTERN_FUNC(sub_825109F8);
PPC_EXTERN_FUNC(sub_82559548);
PPC_EXTERN_FUNC(sub_82559620);
PPC_EXTERN_FUNC(sub_82561CD0);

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

    // A shader function's constant: the three words at +offset of the state's
    // values with its register, to sub_8214D8E0.
    uint32_t SendConstant(PPCContext& ctx, uint8_t* base, h3::native::GuestFunction send, uint32_t buffer, uint32_t state, uint32_t offset, uint32_t entry)
    {
        uint32_t values = Load32(state + 4) + offset, index = Load32(entry), count = Load32(entry + 4);
        Store32(buffer + 4, Load32(values + 4));
        Store8(buffer + 6, index);
        Store32(buffer, Load32(values));
        Store32(buffer + 8, Load32(values + 8));
        return Call(ctx, base, send, state, buffer, count);
    }
}

// actor_path_place_initialize(r3 actor, r4 point, r5 out 104 bytes, r6 from or 0) -> bool: a path's
// place at the point (sub_820C5078), and its way from the last (sub_82561CD0).
H3_REPLACE_INT(825621A0, actor_path_place_initialize, {
    uint32_t actor = ctx.r3.u32, handle = ctx.r4.u32, out = ctx.r5.u32, from = ctx.r6.u32;
    uint32_t point = Call(ctx, base, sub_820C5078, handle);
    if (point == 0)
        return 0;
    constexpr uint32_t kOrigin = 0x8203AA90;                               // lis -32252 - 21872
    double furthest = Real(0x82021694), none = Real(0x8202251C);  // lis -32254 + 9500 - 3720
    GuestFrame frame(ctx, base, 48);
    Store32(out + 4, handle);
    Store32(out, point);
    Store16(out + 8, 0);
    StoreFloat(out + 24, furthest);
    Copy12(out + 28, kOrigin);
    StoreFloat(out + 40, furthest);
    StoreFloat(out + 44, furthest);
    Copy12(out + 64, kOrigin);
    StoreFloat(out + 48, none);
    Copy12(out + 52, kOrigin);
    for (uint32_t i = 80; i < 96; i += 4)
        StoreFloat(out + i, none);
    Store8(out + 76, 1);
    for (uint32_t i : {77u, 78u, 79u, 96u, 97u, 98u, 99u, 100u, 101u})
        Store8(out + i, 0);
    Store16(out + 102, 0);
    Call(ctx, base, sub_820C51D0, point, out + 12);
    if (from != 0)
        Call(ctx, base, sub_82561CD0, actor, out, from);
    return 1;
})

// color_interpolate(r3 out color, r4 flags, r5 from, r6 to, f1 share) -> r3: between the two;
// with flag 1 by hue (sub_82298540, sub_82298678), flag 2 the long way.
H3_REPLACE_INT(82298858, color_interpolate, {
    ppc::FlushModeOff flushModeOff(ctx);
    uint32_t out = ctx.r3.u32, flags = ctx.r4.u32, from = ctx.r5.u32, to = ctx.r6.u32;
    double share = ctx.f1.f64, one = Real(0x820221FC), rest = Single(one - share);  // lis -32254 + 11712 - 3012
    if ((flags & 1) == 0)
    {
        for (uint32_t i = 0; i < 12; i += 4)
            StoreFloat(out + i, Single(Real(from + i) * rest + Single(Real(to + i) * share)));
        return out;
    }
    GuestFrame frame(ctx, base, 64);
    uint32_t mixed = frame.Address(0), first = frame.Address(16), second = frame.Address(32);
    Call(ctx, base, sub_82298540, from, first);
    Call(ctx, base, sub_82298540, to, second);
    double a = Real(first), b = Real(second);
    uint32_t far = std::fabs(Single(a - b)) > Real(0x82022DC0) ? 1 : 0;
    if (far != ((flags >> 1) & 1))
    {
        if (a < b)
            a = Single(a + one);
        else
            b = Single(b + one);
    }
    double hue = Single(a * rest + Single(b * share));
    StoreFloat(mixed, hue);
    if (hue > one)
        StoreFloat(mixed, Single(hue - one));
    double y = Single(Real(second + 4) * share), z = Single(Real(second + 8) * share);
    StoreFloat(mixed + 4, Single(Real(first + 4) * rest + y));
    StoreFloat(mixed + 8, Single(Real(first + 8) * rest + z));
    Call(ctx, base, sub_82298678, mixed, out);
    return out;
})

// object_animate_nodes(r3 object, r5 nodes, r6 state, r7 mask or 0, r8 count, r9 out, r10 u8
// blend, f1) -> r3: its animation up to the mask's last node (sub_8228F050),
// what is over it, and the blend (+104) from the last one.
H3_REPLACE_INT(8231E398, object_animate_nodes, {
    uint32_t object = ctx.r3.u32, nodes = ctx.r5.u32, state = ctx.r6.u32, mask = ctx.r7.u32, count = ctx.r8.u32, out = ctx.r9.u32, blend = ctx.r10.u32;
    uint32_t result = object;
    GuestFrame frame(ctx, base, 64);
    if (mask != 0)
    {
        int32_t last = int32_t(result = Call(ctx, base, sub_821099A8, mask, count));
        if (last >= 0 && last + 1 < int32_t(count))
            count = uint32_t(last + 1);
    }
    if (count == 0)
        return result;
    Call(ctx, base, sub_8228F050, state, nodes, state, mask, count, out, 0u, object);
    Call(ctx, base, sub_8231E108, object, nodes, state, mask, count, out);
    result = Call(ctx, base, sub_823496A8, object, mask, count, out);
    if (!True(blend) || Real(state + 108) == Real(0x8202251C) || (Load16(state + 114) & 2) != 0)  // lis -32254 + 9500
        return result;
    uint32_t data = Data(ctx, object);
    return Call(ctx, base, sub_822FBF28, state + 104, uint32_t(int32_t(int16_t(count))), mask, data + uint32_t(Short(data + 308)), out);
})

// object_update_attached_effects(r3 object) -> r3: each effect attached to it (8 bytes at s16 +324, the
// kind 2) moved to where it is now (flag 0x100000, sub_82235728).
H3_REPLACE_INT(8231FA68, object_update_attached_effects, {
    uint32_t object = ctx.r3.u32, data = Data(ctx, object), definition = objects::RawTagAddress(Load32(data)), result = object;
    uint32_t attachments = data + uint32_t(Short(data + 324));
    GuestFrame frame(ctx, base, 144);
    uint32_t location = frame.Address(0), state = frame.Address(16);
    for (int32_t i = 0; i < int32_t(Load32(definition + 188)); ++i)
    {
        uint32_t attachment = attachments + uint32_t(i) * 8, handle = Load32(attachment + 4);
        if (Load8(attachment) != 2 || handle == kNone)
            continue;
        uint32_t array = objects::TlsSlot(ctx, 136), index = handle & 0xFFFF;
        if (int32_t(index) >= int32_t(Load32(array + 56)))
            continue;
        uint32_t system = Load32(array + 68) + Load32(array + 36) * index;
        int32_t salt = Short(system);
        if (salt == 0 || salt != int32_t(handle) >> 16)
            continue;
        Store32(system + 4, Load32(system + 4) | 0x100000);
        uint32_t owner = Load32(system + 48);
        Call(ctx, base, sub_8209A080, owner, location);
        Call(ctx, base, sub_82233C90, location, state);
        result = Call(ctx, base, sub_82235728, handle, owner, Load8(system + 66) != 0 ? 1u : 0u, state, 2u, kNone, 0u);
    }
    return result;
})

// render_objects_add_new(r3 view {.., +10688}) -> r3: what came into the lists of the frame since
// the view's (18 bytes, 0x827E88B8): objects (88 bytes) and antennas.
H3_REPLACE_INT(8244D0B8, render_objects_add_new, {
    constexpr uint32_t kViews = 0x827E88B8, kView = 0x82745D38, kLists = 0x82761558;  // lis -32129 - 30536; lis -32140 + 23864; lis -32138 + 5464
    uint32_t state = Load32(ctx.r3.u32 + 10688), result = ctx.r3.u32;
    int32_t index = int32_t(Load16(kViews + 2 + Load32(kView) * 18)) - 1;
    while (index < int32_t(Load16(kLists + 12294)) - 1)
    {
        ++index;
        result = Call(ctx, base, sub_82165998, state, Load32(kLists + 12296 + uint32_t(index) * 88 + 76));
    }
    uint32_t total = Load16(kLists + 0x1F1D6), first = Load16(kViews + 10 + Load32(kView) * 18);
    for (uint32_t i = first; i < total; ++i)
    {
        uint32_t antenna = Load32(kLists + 0x20000 - 3624 + i * 4);
        if (antenna != kNone)
            result = Call(ctx, base, sub_82334D00, antenna, Load32(Load32(0x82A18D10) + 0x2FC44));  // lis -32098 + 32416 + 0x30E70
    }
    return result;
})

// mesh_part_set_shader(r3 {.., +4 mesh {.., +4 tag, +8 data, +72}, u16 +14 part, u16 +16}, r4 u8
// keep) -> r3: its vertex declaration, shader and constants set.
H3_REPLACE_INT(82469D60, mesh_part_set_shader, {
    uint32_t item = ctx.r3.u32, keep = ctx.r4.u32, mesh = Load32(item + 4);
    uint32_t definition = objects::RawTagAddress(Load32(mesh + 4)), part = Load32(definition + 108) + Load16(item + 14) * 76;
    GuestFrame frame(ctx, base, 16);
    Call(ctx, base, sub_82170F30, Load32(definition + 120), keep);
    uint32_t offset = Load32(Load32(item + 4) + 8), data = 0, variant = 1, index = Load16(item + 16);
    if (offset != kNone && (offset & 0x80000000) == 0)
        data = 0x8283C2DC + (offset & 0x0FFFFFFF);  // lis -32124 - 15664 + 12
    int32_t entry;
    if (Load8(part + 46) == 2)
    {
        entry = Short(data + index * 4 + 4);
        variant = Load16(data + index * 4 + 6);
    }
    else
        entry = Short(data + (index + 1) * 4);
    uint32_t shader = data + uint32_t(entry * 48) + 68;
    if (!True(keep) || Load32(0x8281DC00) != shader || Load32(0x8281DACC) != variant)  // lis -32126 - 9216, - 9524
        Call(ctx, base, sub_82171020, shader, variant);
    uint32_t constants = Load32(Load32(item + 4) + 72), views = Load32(0x828A1ECC);  // lis -32118 + 7884
    return Call(ctx, base, sub_821711D0, views != 0 ? uint32_t(__builtin_ctz(views)) : kNone, constants);
})

// beam_set_constants(r3 {.., +4 beam}, r4 state) -> r3: its functions' constants (the
// definition's +484, +496, +508) to the shader.
H3_REPLACE_INT(82465B08, beam_set_constants, {
    uint32_t state = ctx.r4.u32, beam = TlsElement(ctx, 536, Load32(ctx.r3.u32 + 4), 52);
    uint32_t system = TlsElement(ctx, 404, Load32(TlsElement(ctx, 504, Load32(beam + 16), 48) + 8), 44);
    uint32_t definition = Load32(objects::RawTagAddress(Load32(system + 16)) + 4) + Load32(beam + 12) * 520;
    GuestFrame frame(ctx, base, 48);
    Call(ctx, base, sub_82460F78, state, 3u, Load32(definition + 496), Load32(definition + 500));
    SendConstant(ctx, base, sub_8214D8E0, frame.Address(0), state, 48, definition + 508);
    return SendConstant(ctx, base, sub_8214D8E0, frame.Address(0), state, 60, definition + 484);
})

// particle_emitter_set_constants(r3 {.., +4 emitter}, r4 state) -> r3: the same for a particle emitter's
// (the definition's +584, +596, +608).
H3_REPLACE_INT(82462B20, particle_emitter_set_constants, {
    uint32_t state = ctx.r4.u32, emitter = TlsElement(ctx, 528, Load32(ctx.r3.u32 + 4), 76);
    uint32_t system = TlsElement(ctx, 392, Load32(TlsElement(ctx, 496, Load32(emitter + 20), 96) + 8), 48);
    uint32_t definition = Load32(objects::RawTagAddress(Load32(system + 16)) + 4) + Load32(emitter + 16) * 620;
    GuestFrame frame(ctx, base, 48);
    Call(ctx, base, sub_82460F78, state, 2u, Load32(definition + 596), Load32(definition + 600));
    SendConstant(ctx, base, sub_8214D8E0, frame.Address(0), state, 36, definition + 608);
    return SendConstant(ctx, base, sub_8214D8E0, frame.Address(0), state, 48, definition + 584);
})

// actor_choose_abandon_vehicle(r3 actor, r4 out {.., u8 +12, u8 +13, s16 +16}) -> 66, the action 4 with
// 8 and 112: its vehicle (+904) is damaged (+268) with only friends in it.
H3_REPLACE_INT(8253C640, actor_choose_abandon_vehicle, {
    ppc::FlushModeOff flushModeOff(ctx);
    uint32_t handle = ctx.r3.u32, out = ctx.r4.u32, actor = Actor(ctx, handle);
    GuestFrame frame(ctx, base, 80);
    uint32_t iterator = frame.Address(0);
    Call(ctx, base, sub_820A1CB8, iterator, Load32(actor + 904));
    while (True(Call(ctx, base, sub_820A1D78, iterator)))
    {
        uint32_t rider = Data(ctx, Load32(iterator + 16));
        if (Load32(rider + 380) != kNone && !True(Call(ctx, base, sub_8209C9F8, uint32_t(Short(actor + 32)), Load32(rider + 376))))
            return kNone;
    }
    uint32_t vehicle = Data(ctx, Load32(actor + 904));
    uint32_t style = Call(ctx, base, sub_820B6668, handle, Load32(vehicle));
    if ((Load8(actor + 835) & 1) != 0 || style == 0)
        return kNone;
    double least = Real(style + 172);
    if (!(least > Real(0x8202251C)) || !(Real(vehicle + 268) > least))  // lis -32254 + 9500
        return kNone;
    Store8(out + 12, 4);
    Store8(out + 13, 8);
    Store16(out + 16, 112);
    return 66;
})

// object_collect_contacts(r3 object, r4 index) -> r3: its body's state (304 bytes, TLS 264): its
// three points, and the first 8 contacts (+272, +268 count) of its shape.
H3_REPLACE_INT(8232EE88, object_collect_contacts, {
    uint32_t object = ctx.r3.u32, state = objects::TlsSlot(ctx, 264) + ctx.r4.u32 * 304, handle = Load32(Data(ctx, object) + 160);
    Store32(state + 268, 0);
    if (handle == kNone)
        return object;
    GuestFrame frame(ctx, base, 80);
    uint32_t body = frame.Address(0), shape = frame.Address(4), iterator = frame.Address(16);
    uint32_t physics = Load32(Load32(0x828C425C) + 68) + (handle & 0xFFFF) * 144;  // lis -32116 + 16988
    uint32_t result = Call(ctx, base, sub_8232FBB8, object, shape, body);
    if (!True(result))
        return result;
    uint32_t index = Load32(body);
    Call(ctx, base, sub_8209CE30, physics, index, state);
    Call(ctx, base, sub_820EB010, physics, index, state + 12);
    Call(ctx, base, sub_8209FDE0, physics, index, state + 24);
    Store8(state + 266, 1);
    result = Call(ctx, base, sub_8209F668, iterator, object);
    if (!True(result))
        return result;
    Call(ctx, base, sub_8209F8F0, iterator, Load32(iterator + 4), Load32(iterator + 8), Load32(iterator + 12));
    while (True(result = Call(ctx, base, sub_8209F9D0, iterator)))
    {
        uint32_t contact = Load32(iterator + 20);
        int32_t count = int32_t(Load32(state + 268));
        if ((contact & 0xFF) != Load32(shape) || count >= 8)
            continue;
        Store32(state + 268, uint32_t(count + 1));
        Store32(state + uint32_t(count + 68) * 4, contact);
    }
    return result;
})

// object_tree_get_extents(r3 object, r4 point, r5 direction, r6 out radius, r7 out length, r8 u8
// below, r9 u8 beside) -> r3: both big enough for its sphere (+32 .. +44), and
// those of the ones beside it (+8) and below it (+12).
H3_REPLACE_INT(8245D798, object_tree_get_extents, {
    ppc::FlushModeOff flushModeOff(ctx);
    uint32_t object = ctx.r3.u32, point = ctx.r4.u32, direction = ctx.r5.u32, radius = ctx.r6.u32, length = ctx.r7.u32, below = ctx.r8.u32, beside = ctx.r9.u32;
    uint32_t result = object;
    GuestFrame frame(ctx, base, 80);
    while (object != kNone)
    {
        uint32_t data = Data(ctx, object);
        double dx = Real(direction), dy = Real(direction + 4), dz = Real(direction + 8), known = Real(radius), size = Real(data + 44);
        double z = Single(Real(data + 40) - Real(point + 8)), x = Single(Real(data + 32) - Real(point)), y = Single(Real(data + 36) - Real(point + 4));
        double along = Single(dy * y + Single(dx * x + Single(dz * z)));
        double ax = Single(dx * along), az = Single(dz * along), ay = Single(dy * along);
        double ox = Single(x - ax), oz = Single(z - az), oy = Single(y - ay);
        double far = Single(std::sqrt(Single(ax * ax + Single(az * az + Single(ay * ay)))));
        double wide = Single(std::sqrt(Single(oy * oy + Single(oz * oz + Single(ox * ox)))));
        wide = Single(size + wide);
        if (wide > known)
            StoreFloat(radius, wide);
        far = Single(Real(data + 44) + far);
        if (far > Real(length))
            StoreFloat(length, far);
        result = object;
        if (True(beside))
        {
            result = Load32(data + 8);
            if (result != kNone)
                result = Call(ctx, base, sub_8245D798, result, point, direction, radius, length, below, beside);
        }
        if (!True(below))
            return result;
        result = object = Load32(data + 12);
        beside = 1;
    }
    return result;
})

// unit_find_first_person_animation(r3 unit, r4 name) -> the animation entry of the first person model
// (sub_8211A000: +28) of who rides in it, for its held weapon (486), or 0.
H3_REPLACE_INT(82473780, unit_find_first_person_animation, {
    uint32_t unit = ctx.r3.u32, name = ctx.r4.u32;
    if (unit == kNone)
        return 0;
    uint32_t data = Data(ctx, unit), definition = objects::RawTagAddress(Load32(data)), rider = Load32(data + 364);
    if (rider == kNone)
        return 0;
    uint32_t player = Load32(Data(ctx, rider) + 380);
    if (player == kNone)
        return 0;
    GuestFrame frame(ctx, base, 240);
    uint32_t state = frame.Address(0), model = Call(ctx, base, sub_8211A000, definition, Call(ctx, base, sub_82119EA0, player)), found = 0;
    if (model == 0 || Load32(model + 28) == kNone)
        return 0;
    Call(ctx, base, sub_8228E078, state);
    if (True(Call(ctx, base, sub_8228E1A8, state, Load32(model + 28), kNone, 1u)))
    {
        uint32_t mode = 226;
        rider = Load32(data + 364);
        if (rider != kNone)
        {
            uint32_t held = Data(ctx, rider);
            if (Load8(held + 602) != 255 && Load8(held + 603) != 255)
                mode = 486;
        }
        found = Call(ctx, base, sub_8228E838, state, mode, 226u, name);
    }
    Call(ctx, base, sub_823497F8, state);
    return found;
})

// chud_widget_get_matrix(r3 {.., +12 width, +16 height, +20 position, +32 angles}, r4 out matrix)
// -> r3: turned (sub_8211A5F8), its first two axes as long as its sides.
H3_REPLACE_INT(8249EC38, chud_widget_get_matrix, {
    ppc::FlushModeOff flushModeOff(ctx);
    uint32_t widget = ctx.r3.u32, out = ctx.r4.u32;
    GuestFrame frame(ctx, base, 80);
    uint32_t rotation = frame.Address(0);
    ctx.f3.f64 = Real(widget + 40);
    ctx.f2.f64 = Real(widget + 36);
    ctx.f1.f64 = Real(widget + 32);
    Call(ctx, base, sub_8211A5F8, rotation);
    ppc::FlushModeOff flushModeStaysOff(ctx);  // vector code turns it on
    constexpr uint32_t kIdentity = 0x8203AAC8;  // lis -32252 - 21816
    Copy12(out + 4, kIdentity + 4);
    Copy12(out + 16, kIdentity + 16);
    Copy12(out + 28, kIdentity + 28);
    StoreFloat(out, Real(0x820221FC));  // lis -32254 + 8700
    Copy12(out + 40, widget + 20);
    uint32_t result = 0;
    for (uint32_t side = 0; side < 2; ++side)
    {
        for (uint32_t i = 0; i < 12; i += 4)
            StoreFloat(out + 4 + side * 12 + i, Single(Real(out + 4 + side * 12 + i) * Real(widget + 12 + side * 4)));
    }
    for (uint32_t axis = out + 4; axis != out + 40; axis += 12)
        result = Call(ctx, base, sub_820F3050, rotation, axis, axis);
    return result;
})

// ai_command_update_state(r3 command script) -> r3: its state (u8 +128: 1 done, 3 failed) by its
// time (s16 +140) and kind (+132: 1 its ten slots, 2 its count +126).
H3_REPLACE_INT(82558338, ai_command_update_state, {
    uint32_t handle = ctx.r3.u32, command = TlsElement(ctx, 180, handle, 204);
    GuestFrame frame(ctx, base, 32);
    uint32_t least = frame.Address(0), most = frame.Address(2);
    uint32_t result = Call(ctx, base, sub_82559620, uint32_t(Load16(command + 124)), least, most);
    if (Load8(command + 128) != 0)
        return result;
    int32_t left = int16_t(Load16(command + 140) - 1), wanted = Short(least);
    Store16(command + 140, uint32_t(left));
    uint32_t kind = Load32(command + 132);
    if (left > 0)
    {
        if (kind == 1)
        {
            for (uint32_t i = 0; i < 10; ++i)
            {
                if (Load32(command + i * 12 + 4) != kNone && Load16(command + i * 12 + 8) == 0)
                    return result;
            }
        }
        else if (kind != 2 || Short(command + 126) < wanted)
            return result;
    }
    if (Short(command + 126) < wanted)
    {
        Store8(command + 128, 3);
        return result;
    }
    if (kind == 1 && Short(command + 126) >= Short(most))
        result = Call(ctx, base, sub_82559548, handle, uint32_t(Load16(least)), uint32_t(Load16(most)));
    Store8(command + 128, 1);
    return result;
})

// projectile_adjust_to_water(r3 from, r4 direction or 0, r5 point, f1 distance) -> r3: the point back
// along it, kept near the water's height (sub_82122710); the new direction.
H3_REPLACE_INT(82204F30, projectile_adjust_to_water, {
    ppc::FlushModeOff flushModeOff(ctx);
    uint32_t from = ctx.r3.u32, direction = ctx.r4.u32, point = ctx.r5.u32;
    double back = ppc::Neg(ctx.f1.f64);
    GuestFrame frame(ctx, base, 64);
    uint32_t position = frame.Address(0);
    if (direction != 0)
    {
        for (uint32_t i = 0; i < 12; i += 4)
            StoreFloat(position + i, Single(Real(direction + i) * back + Real(from + i)));
    }
    else
        Copy12(position, point);
    double margin = Real(0x82042914), height = Single(Real(position + 8) - margin);  // lis -32252 + 10516
    StoreFloat(position + 8, height);
    uint32_t result = Call(ctx, base, sub_82122710, position);
    if (ctx.f1.f64 == Real(0x82022024))  // lis -32254 + 9500 - 1272
        return result;
    double surface = Single(ctx.f1.f64 + height), over = Single(surface + margin), under = Single(surface - margin), move = Real(0x8202251C);
    if (height > surface)
        move = Single(over - height);
    else if (height > under)
        move = Single(under - height);
    height = Single(move + height);
    StoreFloat(position + 8, height);
    if (direction == 0)
    {
        Copy12(point, position);
        return result;
    }
    for (uint32_t i = 0; i < 12; i += 4)
        StoreFloat(direction + i, Single(Real(from + i) - Real(position + i)));
    return Call(ctx, base, sub_8209B308, direction);
})

// screen_get_letterbox(r3 out middle, r4 out top, r5 out bottom) -> r3: the screen's rectangles
// {s16 top, left, bottom, right} between its bars (sub_822401D8).
H3_REPLACE_INT(822402A0, screen_get_letterbox, {
    ppc::FlushModeOff flushModeOff(ctx);
    uint32_t middle = ctx.r3.u32, top = ctx.r4.u32, bottom = ctx.r5.u32;
    int32_t width = 640, height = 480;
    GuestFrame frame(ctx, base, 64);
    if (Load32(Call(ctx, base, sub_824470D0) + 12) != 0)
    {
        width = int16_t(Load32(0x8273A248));  // lis -32140 - 23992
        height = int16_t(Load32(0x8273A24C));
    }
    uint32_t result = Call(ctx, base, sub_822401D8);
    double half = Real(0x82022DC0), high = Single(double(height)), bar = Single(high * ctx.f1.f64);  // lis -32254 + 11712
    auto round = [&](double value) { return uint32_t(ppc::Fctiwz(Single(value + half))); };
    uint32_t right = round(Single(double(width))), first = round(bar), second = round(Single(high - bar)), last = round(high);
    const uint32_t edges[][3] = {{middle, first, second}, {top, 0, first}, {bottom, second, last}};
    for (const auto& edge : edges)
    {
        Store16(edge[0], edge[1]);
        Store16(edge[0] + 2, 0);
        Store16(edge[0] + 4, edge[2]);
        Store16(edge[0] + 6, right);
    }
    return result;
})

// particle_emitter_update_profiles(r3 emitter {.., +8 profile, +20 location}) -> r3: sub_82461CA8 with the
// state of its system (TLS 392) and location (TLS 496).
H3_REPLACE_INT(822B5D08, particle_emitter_update_profiles, {
    uint32_t emitter = ctx.r3.u32, location = TlsElement(ctx, 496, Load32(emitter + 20), 96);
    GuestFrame frame(ctx, base, 112);
    uint32_t state = frame.Address(0);
    StoreFloat(state + 76, Real(0x8202251C));  // lis -32254 + 9500
    for (uint32_t i = 0; i < 16; i += 4)
        Store32(state + i, 0);
    Store32(state + 80, 0x8000);
    Store32(state + 84, Load32(0x828C43B4));  // lis -32116 + 17332
    Call(ctx, base, sub_822B4450, state, TlsElement(ctx, 392, Load32(location + 8), 48));
    if (location != Load32(state + 4))
    {
        Store32(state + 4, location);
        Store32(state + 80, Load32(state + 80) & ~0x800u);
        Call(ctx, base, sub_822B42B0, state, 2048u);
    }
    if (emitter != Load32(state + 8))
    {
        Store32(state + 8, emitter);
        Store32(state + 80, Load32(state + 80) & ~0x600u);
        Call(ctx, base, sub_822B42B0, state, 1536u);
    }
    uint32_t profile = Load32(objects::TlsSlot(ctx, 516) + 68) + ((Load32(emitter + 8) << 4) & 0x000FFFF0);
    return Call(ctx, base, sub_82461CA8, profile, state);
})

// network_session_get_leader() -> the player (312 bytes: +4532) of the established session with the id
// its leader's state (+0x65784: +56) names, or NONE.
H3_REPLACE_INT(823B2FC8, network_session_get_leader, {
    uint32_t session = EstablishedSession();
    if (session == 0)
        return kNone;
    uint32_t state = session + 0x65784, peers = session + 32;
    if ((Load32(state + 40) & 1) == 0 || Load8(state + 64) == 0 || Load32(state + 48) != 1)
        return kNone;
    uint32_t player = Call(ctx, base, sub_823CAC90, peers);
    while (player != kNone)
    {
        uint32_t id = peers + player * 312 + 4532;
        if (Load32(id) == Load32(state + 56) && Load32(id + 4) == Load32(state + 60))
            break;
        player = Call(ctx, base, sub_823CACE0, peers, player);
    }
    return player;
})

// actor_update_activity(r3 actor) -> bool (u8 +6): it goes on: awake (sub_820ADB80), in a vehicle
// seat, or not for some ticks (s16 +44) yet; else sub_825006F0.
H3_REPLACE_INT(825035B8, actor_update_activity, {
    ppc::FlushModeOff flushModeOff(ctx);
    uint32_t handle = ctx.r3.u32, actor = Actor(ctx, handle), active = 1;
    GuestFrame frame(ctx, base, 64);
    if (Load8(actor + 7) != 0 && Load32(actor + 24) == kNone)
    {
        Call(ctx, base, sub_825025C8, handle, 0u);
        active = 0;
    }
    else
        Store8(actor + 1830, 0);
    double alert = Real(actor + 104);
    if (alert > Real(0x8202251C))  // lis -32253 - 29716 - 26320
        StoreFloat(actor + 104, Single(alert * Real(0x82028BEC)));
    if (!True(Call(ctx, base, sub_820ADB80, handle)))
    {
        double half = Real(0x82022DC0), rate = Single(double(Short(objects::TlsSlot(ctx, 188) + 4)));
        int32_t ticks = int16_t(Load16(actor + 44) + 1);
        Store16(actor + 44, uint32_t(ticks));
        if (ticks < ppc::Fctiwz(Single(rate * half + half)))
        {
            Store8(actor + 6, active);
            return active;
        }
        uint32_t unit = Load32(actor + 20);
        if (unit == kNone || !True(Call(ctx, base, sub_820A0538, unit, 5u)))
        {
            Call(ctx, base, sub_825006F0, handle, 0u);
            Store8(actor + 6, 0);
            return 0;
        }
    }
    Store16(actor + 44, 0);
    Store8(actor + 6, active);
    return active;
})

// actor_check_wait(r3 actor) -> r3: it no longer waits (u8 +832) once its squad's (TLS 132)
// point has the flag 0x800 (56 bytes, TLS 732), or after s16 +1178 11 tries.
H3_REPLACE_INT(82503918, actor_check_wait, {
    uint32_t handle = ctx.r3.u32, actor = Actor(ctx, handle), squad = Load32(actor + 48), result = handle;
    if (Load8(actor + 832) == 0)
        return result;
    if (squad != kNone)
    {
        uint32_t element = TlsElement(ctx, 132, squad, 176);
        GuestFrame frame(ctx, base, 16);
        result = Call(ctx, base, sub_820B0178, element);
        if (True(result))
        {
            uint32_t list = Load16(element + 96), index = Load16(element + 98);
            uint32_t lists = Load32(Load32(0x827CFF08) + 1824);  // lis -32131 - 248
            uint32_t path = Load32(lists + uint32_t(int16_t(list) * 20) + 12) + uint32_t(int16_t(index) * 204);
            if (Short(actor + 1178) >= 11 && (Load16(path) & 0x10) == 0)
                result = Call(ctx, base, sub_825109F8, list, index, 1u);
            else
            {
                int32_t point = int16_t(Load16(Load32(objects::TlsSlot(ctx, 368) + 68) + list * 10 + 2) + index);
                if ((Load16(objects::TlsSlot(ctx, 732) + uint32_t(point) * 56 + 10) & 0x800) == 0)
                    return result;
            }
        }
    }
    Store8(actor + 832, 0);
    return result;
})

// animation_state_update_layers(r3 state {.., +116 kind, +176}, r4) -> bool: sub_822FE450 for each of its
// channels (92 bytes) with an animation and a layer (u8 +91, s16 +88, +64).
H3_REPLACE_INT(8228F938, animation_state_update_layers, {
    uint32_t state = ctx.r3.u32, time = ctx.r4.u32, kind = Load32(state + 116), any = 0;
    if (kind > 2)
        return 0;
    uint32_t layout = 0x8279D458 + kind * 300;  // lis -32134 - 11176
    int32_t count = int32_t(Load32(layout + 56));
    uint32_t channels = Load32(layout + 52) + state + 176;
    GuestFrame frame(ctx, base, 64);
    for (int32_t i = 0; i < count; ++i)
    {
        uint32_t channel = channels + uint32_t(i) * 92;
        if (Load8(channel + 17) == 0 || Load32(channel) == kNone || Load16(channel + 10) >= 0x8000)
            continue;
        if ((Load8(channel + 91) & 3) == 0 && Short(channel + 88) <= 0 && Load32(channel + 64) == kNone)
            continue;
        any = 1;
        Call(ctx, base, sub_822FE450, channel, time);
    }
    return any;
})
