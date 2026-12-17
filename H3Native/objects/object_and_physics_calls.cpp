// Physics pairs, beams, saves, sessions and units: longer callers
// (docs/ROADMAP.md 6.4; addresses 8221-8256). Plain H3_REPLACE_INT (replace.h)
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
PPC_EXTERN_FUNC(sub_820807A0);
PPC_EXTERN_FUNC(sub_82084740);
PPC_EXTERN_FUNC(sub_82087C20);
PPC_EXTERN_FUNC(sub_8208A3C0);
PPC_EXTERN_FUNC(sub_820C1638);
PPC_EXTERN_FUNC(sub_820D76B8);
PPC_EXTERN_FUNC(sub_8211C330);
PPC_EXTERN_FUNC(sub_82131C80);
PPC_EXTERN_FUNC(sub_82164458);
PPC_EXTERN_FUNC(sub_82189498);
PPC_EXTERN_FUNC(sub_82189960);
PPC_EXTERN_FUNC(sub_82189A10);
PPC_EXTERN_FUNC(sub_8218EA38);
PPC_EXTERN_FUNC(sub_821E1160);
PPC_EXTERN_FUNC(sub_8221F888);
PPC_EXTERN_FUNC(sub_8221F9C0);
PPC_EXTERN_FUNC(sub_82244198);
PPC_EXTERN_FUNC(sub_8224A688);
PPC_EXTERN_FUNC(sub_82258890);
PPC_EXTERN_FUNC(sub_82258DE0);
PPC_EXTERN_FUNC(sub_8225A160);
PPC_EXTERN_FUNC(sub_822870A0);
PPC_EXTERN_FUNC(sub_82287140);
PPC_EXTERN_FUNC(sub_822AE1F8);
PPC_EXTERN_FUNC(sub_822AE338);
PPC_EXTERN_FUNC(sub_822AE850);
PPC_EXTERN_FUNC(sub_822B7730);
PPC_EXTERN_FUNC(sub_82300598);
PPC_EXTERN_FUNC(sub_82300688);
PPC_EXTERN_FUNC(sub_82318A80);
PPC_EXTERN_FUNC(sub_8231C9E8);
PPC_EXTERN_FUNC(sub_82335A70);
PPC_EXTERN_FUNC(sub_823559C8);
PPC_EXTERN_FUNC(sub_8238B4E8);
PPC_EXTERN_FUNC(sub_8238B5D8);
PPC_EXTERN_FUNC(sub_8239D880);
PPC_EXTERN_FUNC(sub_8239F290);
PPC_EXTERN_FUNC(sub_823A0350);
PPC_EXTERN_FUNC(sub_823A1600);
PPC_EXTERN_FUNC(sub_823A1660);
PPC_EXTERN_FUNC(sub_823AA2C0);
PPC_EXTERN_FUNC(sub_823AF0D0);
PPC_EXTERN_FUNC(sub_823C6020);
PPC_EXTERN_FUNC(sub_823C6108);
PPC_EXTERN_FUNC(sub_823C6AA8);
PPC_EXTERN_FUNC(sub_823C6FF8);
PPC_EXTERN_FUNC(sub_823C9F90);
PPC_EXTERN_FUNC(sub_823C9FE0);
PPC_EXTERN_FUNC(sub_823D16C8);
PPC_EXTERN_FUNC(sub_823D1EC8);
PPC_EXTERN_FUNC(sub_823D9E28);
PPC_EXTERN_FUNC(sub_824084B8);
PPC_EXTERN_FUNC(sub_82409838);
PPC_EXTERN_FUNC(sub_82455A58);
PPC_EXTERN_FUNC(sub_82464F60);
PPC_EXTERN_FUNC(sub_8246CB28);
PPC_EXTERN_FUNC(sub_8246DDD8);
PPC_EXTERN_FUNC(sub_824932C8);
PPC_EXTERN_FUNC(sub_825545D8);
PPC_EXTERN_FUNC(sub_825547E0);
PPC_EXTERN_FUNC(sub_82554A20);
PPC_EXTERN_FUNC(sub_8255C048);
PPC_EXTERN_FUNC(sub_8258E090);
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


    // The system's clock, or the held one while its flag is on.
    uint32_t ClockNow(PPCContext& ctx, uint8_t* base, h3::native::GuestFunction clock)
    {
        return Load8(0x828C447C) != 0 ? Load32(0x828C4480) : Call(ctx, base, clock);  // lis -32116 + 17532
    }

    // The other end of a constraint handle: its salt and index mixed, with the
    // top bit (a physics pair array's: two ends in one element).
    uint32_t PairEnd(uint32_t handle)
    {
        return 0x80000000u | ((~(handle >> 16) & 0x7FFF) << 16) | ((handle >> 1) & 0x7FFF);
    }
}

// actor_choose_evade(r3 actor, r4 out {.., u8 +12, u8 +13, s16 +16}) -> 66, the action 4 with
// 8 and 113, for a near target (TLS 104: +52) ahead of it, or NONE.
H3_REPLACE_INT(8253CA48, actor_choose_evade, {
    ppc::FlushModeOff flushModeOff(ctx);
    uint32_t out = ctx.r4.u32, actor = Actor(ctx, ctx.r3.u32), target = Load32(actor + 1196);
    if (target == kNone || True(Call(ctx, base, sub_823559C8, Load32(actor + 20))))
        return kNone;
    uint32_t reference = TlsElement(ctx, 104, target, 60), handle = Load32(reference + 20);
    if (handle == kNone)
        return kNone;
    uint32_t state = TlsElement(ctx, 360, handle, 256), known = state + 116;
    if (state == 0 || known == 0)
        return kNone;
    if (!(Real(reference + 52) < Real(0x82032900)) || Short(known + 2) < 10)  // lis -32253 + 10496
        return kNone;
    double dot = Single(Real(known + 44) * Real(actor + 944));
    dot = Single(Real(known + 48) * Real(actor + 948) + dot);
    dot = Single(Real(actor + 940) * Real(known + 40) + dot);
    if (!(dot < Real(0x8273A1C0)))  // lis -32140 - 24128
        return kNone;
    Store8(out + 12, 4);
    Store8(out + 13, 8);
    Store16(out + 16, 113);
    return 66;
})

// physics_pair_release(r3 pairs {.., +8 array, +52 bits, +76, +80, u8 +93}, r4 handle, r5 {{..,
// +16, +20 bits}}) -> r3: off both its bits, and out of both lists.
H3_REPLACE_INT(822AE850, physics_pair_release, {
    uint32_t pairs = ctx.r3.u32, handle = ctx.r4.u32, owners = ctx.r5.u32, index = handle & 0xFFFF;
    GuestFrame frame(ctx, base, 64);
    uint32_t end = frame.Address(0), elements = Load32(Load32(pairs + 8) + 68);
    Store32(end + 12, pairs + 80);
    Store32(end, handle);
    Store8(end + 9, Load8(pairs + 93));
    Store32(end + 20, Load32(pairs + 76));
    Store32(end + 16, elements + index * 8);
    Store8(end + 8, handle >> 31);
    Store32(end + 4, PairEnd(handle));
    uint32_t bit = 1u << (index & 31);
    if (True(Call(ctx, base, sub_82087C20, end)))
    {
        uint32_t word = Load32(pairs + 52) + (index >> 5) * 4;
        Store32(word, Load32(word) & ~bit);
    }
    uint32_t owner = Load32(owners), used = Load32(owner + 20) + (index >> 5) * 4;
    Store32(used, Load32(used) & ~bit);
    uint32_t entry = Load32(owner + 16) + index * 8;
    Store32(entry, kNone);
    Store32(entry + 4, kNone);
    Call(ctx, base, sub_822AE1F8, pairs, handle);
    return Call(ctx, base, sub_822AE338, pairs, handle);
})

// object_get_change_colors(r3 object or NONE, r5 {four s8 colors}, r6 out four colors) -> r3: by
// sub_82131C80, the first two the game's (sub_8239D880) for an object.
H3_REPLACE_INT(8239D920, object_get_change_colors, {
    uint32_t object = ctx.r3.u32, choices = ctx.r5.u32, out = ctx.r6.u32, color = 0;
    GuestFrame frame(ctx, base, 32);
    for (uint32_t i = 0; i < 4; ++i)
    {
        color = Call(ctx, base, sub_82131C80, frame.Address(0), uint32_t(int32_t(int8_t(Load8(choices + i)))));
        Copy12(out + i * 12, color);
    }
    for (uint32_t i = 0; i < 2 && object != kNone; ++i)
    {
        color = Call(ctx, base, sub_8239D880, frame.Address(0), object);
        Copy12(out + i * 12, color);
    }
    return color;
})

// unit_stimulus_is_active(r3 unit, r4 stimulus {+0, +4 kind, +8, .., u8 +26 on}, r5 index, r6 u8
// dual, r7 u8 weapon) -> bool: it holds the unit, by the flags of its kind (84 of 8
// bytes, 0x8273CD88: 8 at all, 16 not for two) and its weapon's.
H3_REPLACE_INT(823557A8, unit_stimulus_is_active, {
    uint32_t unit = ctx.r3.u32, stimulus = ctx.r4.u32, index = ctx.r5.u32;
    bool dual = True(ctx.r6.u32), weapon = True(ctx.r7.u32);
    if (Load32(stimulus) == kNone || Load32(stimulus + 8) == kNone || Load8(stimulus + 26) == 0 || True(Call(ctx, base, sub_820C1638, stimulus)))
        return 0;
    uint32_t kind = Load32(stimulus + 4);
    if (kind >= 84)
        return 1;
    uint32_t flags = Load16(0x8273CD88 + kind * 8 + 6);  // lis -32140 - 12920
    if ((flags & 8) == 0 || ((flags & 0x10) != 0 && dual))
        return 0;
    if (!weapon || !dual)
        return 1;
    return (Load16(Call(ctx, base, sub_820D76B8, unit, index) + 48) & 0x10) != 0 ? 0u : 1u;
})

// ragdoll_check_rest(r3 ragdoll) -> r3: sub_82335A70 for its unit (TLS 512, 6288 bytes:
// +6280): dead for some seconds, or all its parts (196 bytes) at rest.
H3_REPLACE_INT(8236C5E0, ragdoll_check_rest, {
    ppc::FlushModeOff flushModeOff(ctx);
    uint32_t handle = ctx.r3.u32, ragdoll = TlsElement(ctx, 512, handle, 6288), unit = Load32(ragdoll + 6280);
    bool rest = false;
    if (unit != kNone)
    {
        uint32_t header = Header(ctx, unit), data = Load32(header + 12), time = objects::TlsSlot(ctx, 188);
        if (Load8(header + 3) == 0 && (Load32(data + 276) & 4) != 0)
        {
            double ticks = Single(double(int32_t(Load32(time + 12) - Load32(data + 168))));
            rest = Single(ticks * Real(time + 8)) > Real(0x82022850);  // lis -32254 + 10320
        }
    }
    if (!rest)
    {
        rest = true;
        for (uint32_t i = 0; i < Load8(ragdoll + 3) && rest; ++i)
            rest = (Load8(ragdoll + 4 + i * 196) & 4) != 0;
    }
    return rest ? Call(ctx, base, sub_82335A70, unit, handle, 1u) : handle;
})

// network_get_online_state(r3 out or 0, r4 out or 0) -> the network's state: 0 offline, 1, or the
// session's (+0x60838: +44 .. +52), 2 for the 5 of another host's.
H3_REPLACE_INT(8246CBE0, network_get_online_state, {
    uint32_t first = ctx.r3.u32, second = ctx.r4.u32, state = 0, value = 0, kind = 0;
    GuestFrame frame(ctx, base, 32);
    uint32_t found = frame.Address(0);
    uint32_t mode = Call(ctx, base, sub_8246CB28);
    Store32(found, 0);
    if (mode != 0 && True(Call(ctx, base, sub_8246DDD8, found)))
    {
        uint32_t session = Load32(found), known = session + 20232 + 0x60838;
        if (mode != 2)
            state = 1;
        else if ((Load32(known + 40) & 1) != 0)
        {
            state = Load32(known + 44);
            value = Load32(known + 48);
            kind = Load16(known + 52);
            if (state == 5 && (Load32(session + 40) == kNone || Load32(session + 44) != Load32(session + 19092)))
                state = 2;
        }
    }
    if (first != 0)
        Store32(first, value);
    if (second != 0)
        Store32(second, kind);
    return state;
})

// controller_can_join(r3 controller) -> bool: it may join: a lobby without a mode, room for it
// (0x82809CCC players at most), and not signed in (0x82F28478, 392 bytes).
H3_REPLACE_INT(8246D040, controller_can_join, {
    uint32_t controller = ctx.r3.u32, joined = 0;
    GuestFrame frame(ctx, base, 16);
    uint32_t found = frame.Address(0);
    if (True(Call(ctx, base, sub_8246DDD8, found, 1u)) && Call(ctx, base, sub_823D16C8, Load32(found)) != 0)
        return 0;
    int32_t most = int32_t(Load32(0x82809CCC));  // lis -32127 - 30808 + 5412
    for (uint32_t i = 0; i < 4; ++i)
    {
        if (Load8(0x827D1DB2 + i) != 0 && uint32_t(Short(0x831401EA + i * 2512)) == controller)  // lis -32131 + 7602; lis -31980 + 490
            break;
        if (int32_t(++joined) > most)
            return 0;
    }
    if (controller == kNone)
        return 1;
    return Load32(0x82F28478 + controller * 392) != 1 ? 1u : 0u;  // lis -32013 - 31800 + 176
})

// actor_take_style(r3 actor, r4 style) -> r3: from its style (+1488) to this one in the
// table of TLS 576; who had it goes back to the default (0x8272D274).
H3_REPLACE_INT(82562508, actor_take_style, {
    uint32_t handle = ctx.r3.u32, style = ctx.r4.u32, actor = Actor(ctx, handle), result = handle;
    constexpr uint32_t kDefault = 0x8272D274;  // lis -32141 - 11660
    GuestFrame frame(ctx, base, 80);
    uint32_t holder = frame.Address(0), own = frame.Address(16);
    Store32(own, handle);
    if (Load32(actor + 1488) != Load32(kDefault))
        result = Call(ctx, base, sub_82287140, objects::TlsSlot(ctx, 576), Load32(actor + 1488));
    if (style != Load32(kDefault))
    {
        uint32_t table = objects::TlsSlot(ctx, 576);
        Store32(holder, kNone);
        uint32_t entry = Call(ctx, base, sub_822870A0, table, style);
        if (entry != 0)
            Call(ctx, base, sub_8258E090, holder, entry + 12, Load32(table + 40));
        if (entry != 0 && Load32(holder) != kNone)
        {
            Store32(Actor(ctx, Load32(holder)) + 1488, Load32(kDefault));
            table = objects::TlsSlot(ctx, 576);
            result = Call(ctx, base, sub_822870A0, table, style);
            if (result != 0)
                result = Call(ctx, base, sub_8258E090, result + 12, own, Load32(table + 40));
        }
        else
            result = Call(ctx, base, sub_8211C330, objects::TlsSlot(ctx, 576), style, own);
    }
    Store32(actor + 1488, style);
    Store8(actor + 1508, 0);
    return result;
})

// collision_parts_update(r3 {.., +4 flags, +8 object, s8 +12, s8 +13, +32 parts (72 bytes), +36
// count}, r4) -> r3: its part with the lowest node; both updates.
H3_REPLACE_INT(82257BD0, collision_parts_update, {
    uint32_t query = ctx.r3.u32, model = ctx.r4.u32;
    int32_t count = int32_t(Load32(query + 36)), lowest = INT32_MAX;
    Store8(query + 12, kNone);
    Store8(query + 13, kNone);
    for (int32_t i = 0; i < int32_t(Load32(query + 36)); ++i)
    {
        uint32_t part = Load32(query + 32) + uint32_t(i) * 72 + 12;
        if (int32_t(Load32(part + 4)) <= 0)
            continue;
        int32_t region = int8_t(Load8(Load32(part)));
        int32_t node = Short(Load32(Load32(model + 72) + 92) + uint32_t(region * 176));
        if (node != -1 && node >= lowest)
            continue;
        Store8(query + 12, uint32_t(i));
        Store8(query + 13, uint32_t(node));
        if (node == -1)
            break;
        lowest = node;
    }
    uint32_t flags = Load32(query + 4);
    Store32(query + 4, count == 1 && Load8(query + 13) == 255 ? flags | 0x40 : flags & ~0x40u);
    GuestFrame frame(ctx, base, 288);
    uint32_t state = frame.Address(0);
    Call(ctx, base, sub_8225A160, state, Load32(query + 8));
    Call(ctx, base, sub_82258890, query, model, state);
    return Call(ctx, base, sub_82258DE0, query, model, state);
})

// beam_update_profiles(r3 beam {.., +8 profile, +16 location}) -> r3: sub_82464F60 with the
// state of its system (TLS 404) and location (TLS 504).
H3_REPLACE_INT(822B7608, beam_update_profiles, {
    uint32_t beam = ctx.r3.u32, location = TlsElement(ctx, 504, Load32(beam + 16), 48);
    GuestFrame frame(ctx, base, 96);
    uint32_t state = frame.Address(0);
    StoreFloat(state + 56, Real(0x8202251C));  // lis -32254 + 9500
    Store32(state, 0);
    Store32(state + 4, 0);
    Store32(state + 8, 0);
    Store32(state + 60, 2048);
    Store32(state + 64, Load32(0x828C442C));  // lis -32116 + 17452
    Call(ctx, base, sub_82300688, state, TlsElement(ctx, 404, Load32(location + 8), 44));
    if (location != Load32(state + 4))
    {
        Store32(state + 4, location);
        Call(ctx, base, sub_82300598, state, 0u);
    }
    if (beam != Load32(state + 8))
    {
        Store32(state + 8, beam);
        Store32(state + 60, Load32(state + 60) & ~0x60u);
        Call(ctx, base, sub_82300598, state, 96u);
    }
    uint32_t profile = Load32(objects::TlsSlot(ctx, 488) + 68) + ((Load32(beam + 8) << 4) & 0x000FFFF0);
    return Call(ctx, base, sub_82464F60, profile, state);
})

// short_text_widget_update(r3 widget {.., +92 text, +188 its new text 48}, r4) -> r3: the new text
// taken over, expanded (sub_824932C8, flag 16), if sub_82189A10 allows it.
H3_REPLACE_INT(8248DBF0, short_text_widget_update, {
    uint32_t widget = ctx.r3.u32, owner = ctx.r4.u32, next = widget + 188;
    if (Load16(next) == 0)
        return widget;
    GuestFrame frame(ctx, base, 400);
    uint32_t lock = frame.Address(0), text = frame.Address(16), parser = frame.Address(112);
    uint32_t result = Call(ctx, base, sub_8208A3C0, text, next, 48u);
    if ((Load32(widget + 4) & 0x10) != 0)
    {
        result = Call(ctx, base, sub_824932C8, owner, text);
        if (!True(result))
            return result;
    }
    result = Call(ctx, base, sub_8258F5B0, widget + 92, text, 48u);
    if (result == 0)
        return result;
    Call(ctx, base, sub_82189498, parser);
    Store32(parser, 0x8204AE58);  // lis -32251 - 20904
    Call(ctx, base, sub_82189960, lock);
    if (True(Call(ctx, base, sub_82189A10, parser, lock, text, Load32(widget + 12))))
        Call(ctx, base, sub_82244198, widget + 92, text);
    Store32(lock, 0x820010B0);  // lis -32256 + 4272
    return Call(ctx, base, sub_8218EA38, lock + 4);
})

// beam_effect_submit(r3 beams {.., +20 locations, u8 +26 view, s8 +27 users}, r4 user, r5
// pass) -> r3: beam_submit for those (TLS 536) the user sees this way.
H3_REPLACE_INT(822B6EC8, beam_effect_submit, {
    uint32_t effect = ctx.r3.u32, user = ctx.r4.u32, view = Load8(effect + 26), result = effect;
    uint32_t mask = (user & 0x20) != 0 ? 0u : 1u << (user & 31);
    bool own = (uint32_t(int32_t(int8_t(Load8(effect + 27)))) & mask) != 0;
    if ((view == 1 && !own) || (view == 2 && own) || ctx.r5.u32 != 1)
        return result;
    uint32_t kind = own && view != 0 ? 1 : 0;
    for (uint32_t handle = Load32(effect + 20); handle != kNone;)
    {
        uint32_t location = TlsElement(ctx, 504, handle, 48);
        if ((Load32(location + 16) & 1) == kind)
        {
            for (uint32_t beam = Load32(location + 12); beam != kNone;)
            {
                uint32_t element = TlsElement(ctx, 536, beam, 52);
                result = Call(ctx, base, sub_822B7730, element);
                beam = Load32(element + 4);
            }
        }
        handle = Load32(location + 4);
    }
    return result;
})

// game_mode_objects_attach(r3 ..) -> r3: in the game mode 5, what sub_823AA2C0 finds (four at
// most): each into a new element (TLS 384), known to the simulation.
H3_REPLACE_INT(823AA190, game_mode_objects_attach, {
    uint32_t source = ctx.r3.u32;
    if (Load8(objects::TlsSlot(ctx, 128) + 20) != 5)
        return source;
    GuestFrame frame(ctx, base, 128);
    uint32_t count = frame.Address(0), found = frame.Address(16), ids = frame.Address(32);
    Store32(count, 0);
    uint32_t result = Call(ctx, base, sub_823AA2C0, source, kNone, 4u, count, ids, found);
    for (int32_t i = 0; i < int32_t(Load32(count)); ++i)
    {
        uint32_t object = Load32(found + uint32_t(i) * 4), handle = Call(ctx, base, sub_823AF0D0);
        Call(ctx, base, sub_8231C9E8, object, handle);
        Store32(Load32(objects::TlsSlot(ctx, 384) + 68) + ((handle << 4) & 0x000FFFF0) + 8, object);
        result = Call(ctx, base, sub_820807A0);
        if (True(result))
            continue;
        result = Call(ctx, base, sub_823D1EC8, Load32(ids + uint32_t(i) * 4), object, handle);
        if (result != kNone)
            result = Call(ctx, base, sub_82409838, Load32(Load32(0x82808574) + 4) + 4248, result);  // lis -32127 - 31392 + 20
    }
    return result;
})

// physics_body_release_pairs(r3 bodies {.., +108 pairs, +116 array, +208, +288 list, +292}, r4 index)
// -> r3: both ends of each of its pairs released (physics_pair_release).
H3_REPLACE_INT(8221D818, physics_body_release_pairs, {
    uint32_t bodies = ctx.r3.u32, body = (ctx.r4.u32 & 0xFFFF) * 8, result = bodies;
    uint32_t count = Load16(Load32(Load32(bodies + 292) + 68) + body + 4);
    for (uint32_t i = 0; i < count; ++i)
    {
        uint32_t first = Load16(Load32(Load32(bodies + 292) + 68) + body + 2);
        uint32_t handle = Load32(Load32(bodies + 288) + (first + i) * 4);
        uint32_t end = PairEnd(handle), other = 0x80000000u | ((~(end >> 16) & 0x7FFF) << 16) | ((end << 1) & 0x1FFFE);
        uint32_t array = Load32(bodies + 116), index = other & 0xFFFF;
        if ((handle & 0x80000000) == 0 && other != kNone && int32_t(index) < int32_t(Load32(array + 56)))
        {
            int32_t salt = Short(Load32(array + 68) + Load32(array + 36) * index);
            if (salt != 0 && salt == int32_t(other) >> 16)
                Call(ctx, base, sub_822AE850, bodies + 108, other, bodies + 208);
        }
        result = Call(ctx, base, sub_822AE850, bodies + 108, handle, bodies + 208);
    }
    return result;
})

// game_check_end() -> r3: the game ends (sub_821E1160, sub_823A0350 with 7) once the
// simulation is done (sub_8239F290), or the session says so (+0x628B8).
H3_REPLACE_INT(823A0550, game_check_end, {
    uint32_t world = Load32(0x82808574);  // lis -32127 - 31392 + 20
    uint32_t result = Call(ctx, base, sub_8239F290, world);
    bool end = false;
    if (True(result))
    {
        uint32_t kind = Load32(world + 8);
        end = kind != 4 && kind != 6 && kind != 8;
    }
    uint32_t session = Load8(0x82F11308) != 0 ? Load32(0x82F11308 + 88) : 0u;  // lis -32015 + 4872
    if (session != 0 && Load32(session + 0x679F8) != 0)
    {
        uint32_t known = session + 20232 + 0x62890;
        if ((Load32(known + 40) & 1) != 0 && Load8(known + 44) != 0)
            end = true;
    }
    if (!end)
        return result;
    Call(ctx, base, sub_821E1160);
    return Call(ctx, base, sub_823A0350, 7u);
})

// network_saves_update() -> r3: the saves' states (+48): 0 and an old 6 become 1; 2 and 5 ask
// for their device (sub_824084B8): read again, or given up.
H3_REPLACE_INT(823C6208, network_saves_update, {
    constexpr uint32_t kSaves = 0x83090D60, kLimits = 0x828087A8;  // lis -31991 + 3424; lis -32127 - 30808
    Call(ctx, base, sub_823C6020);
    for (uint32_t i = 0; i < 4; ++i)
    {
        uint32_t save = kSaves + i * 2336, state = Load32(save + 48);
        if (Load8(save) == 0 || (state != 0 && state != 6))
            continue;
        if (state == 6)
        {
            int32_t limit = int32_t(int32_t(Load32(save + 60)) > int32_t(Load32(kLimits + 884)) ? Load32(kLimits + 892) : Load32(kLimits + 888));
            uint32_t since = Load32(save + 56);
            if (int32_t(ClockNow(ctx, base, sub_82080608) - since) <= limit)
                continue;
        }
        Store32(save + 48, 1);
    }
    uint32_t result = Call(ctx, base, sub_823C6108);
    for (uint32_t i = 0; i < 4; ++i)
    {
        uint32_t save = kSaves + i * 2336, state = Load32(save + 48);
        if (Load8(save) == 0 || (state != 2 && state != 5))
            continue;
        result = Call(ctx, base, sub_824084B8, i);
        if (result == 2)
            result = Call(ctx, base, sub_823C6AA8, i);
        else if (result != 1)
            result = Call(ctx, base, sub_823C6FF8, i);
    }
    return result;
})

// actor_clumps_update() -> r3: while the ai is on (TLS 112: u8 +1), each active clump (TLS 160:
// u8 +36): its time (+40) and end by its actors (+32), then all of them.
H3_REPLACE_INT(825544A8, actor_clumps_update, {
    uint32_t globals = objects::TlsSlot(ctx, 112);
    GuestFrame frame(ctx, base, 64);
    uint32_t iterator = frame.Address(4);
    if (Load8(globals + 1) != 0)
    {
        Store32(iterator + 8, kNone);
        Store32(iterator + 4, kNone);
        Store32(iterator, objects::TlsSlot(ctx, 160));
    }
    while (Load8(globals + 1) != 0)
    {
        uint32_t found = Call(ctx, base, sub_82084740, iterator);
        if (found == 0)
            break;
        uint32_t handle = Load32(iterator + 4);
        if (Load8(found + 36) == 0)
            continue;
        uint32_t clump = TlsElement(ctx, 160, handle, 264);
        if (Load8(clump + 36) != 0)
        {
            bool active = false;
            for (uint32_t actor = Load32(clump + 32); actor != kNone && !active;)
            {
                uint32_t element = Actor(ctx, actor);
                active = Load8(element + 9) != 0;
                actor = Load32(element + 112);
            }
            uint32_t now = Load32(objects::TlsSlot(ctx, 188) + 12);
            if (!active)
                Store8(clump + 36, 0);
            Store32(clump + 40, active ? now : now - 1);
        }
        Call(ctx, base, sub_825545D8, handle);
    }
    Call(ctx, base, sub_825547E0);
    return Call(ctx, base, sub_82554A20);
})

// swarm_update_next(r3 swarm) -> r3: of its objects (TLS 308, 76 bytes: +8; next +4) the one
// that waited longest (s16 +20 of its part) goes to sub_8255C048.
H3_REPLACE_INT(8255C398, swarm_update_next, {
    uint32_t swarm = ctx.r3.u32, longest = kNone;
    int32_t most = 0;
    auto part = [&](uint32_t object) -> uint32_t {
        uint32_t data = Data(ctx, object);
        return Load32(data + 368) == 1 ? data + uint32_t(Short(data + 374)) : 0u;
    };
    for (uint32_t object = Load32(TlsElement(ctx, 308, swarm, 76) + 8); object != kNone;)
    {
        uint32_t state = part(object), next = kNone;
        if (state != 0)
        {
            next = Load32(state + 4);
            int32_t waited = int16_t(Load16(state + 20) + 1);
            Store16(state + 20, uint32_t(waited));
            if (waited > most)
            {
                most = waited;
                longest = object;
            }
        }
        object = next;
    }
    if (longest == kNone)
        return swarm;
    Store16(part(longest) + 20, 0);
    return Call(ctx, base, sub_8255C048, swarm, longest);
})

// shader_visit_object(r3 visitor, r4 object) -> r3: the object's model with each region's
// permutation (s16 +318, +320), and with its variant (s8 +186).
H3_REPLACE_INT(8221FB88, shader_visit_object, {
    uint32_t visitor = ctx.r3.u32, object = ctx.r4.u32, result = visitor;
    if (object == kNone)
        return result;
    uint32_t data = Data(ctx, object), definition = Load32(data);
    if (definition == kNone)
        return result;
    int32_t size = Short(data + 318);
    uint32_t regions = data + uint32_t(Short(data + 320));
    if ((Load32(data + 4) & 0x800) != 0)
        size -= 16;
    int32_t count = size / 10;
    uint32_t chosen = regions + uint32_t(count) * 8;
    for (int32_t i = 0; i < count; ++i)
        Call(ctx, base, sub_8221F888, visitor, definition, uint32_t(i), uint32_t(int32_t(int8_t(Load8(chosen + uint32_t(i))))));
    GuestFrame frame(ctx, base, 80);
    result = Call(ctx, base, sub_82164458, object, frame.Address(0));
    if (!True(result))
        return result;
    uint32_t colors = Load32(frame.Address(0));
    if (Load32(colors) == 0 && Load32(colors + 4) == 0)
        return result;
    return Call(ctx, base, sub_8221F9C0, visitor, definition, uint32_t(int32_t(int8_t(Load8(data + 186)))));
})

// network_session_open_channels(r3 session) -> r3: opens the channel (4328 bytes: +2728 not 1) of each
// peer (12 bytes, +19104; 280 bytes, +108) it should talk to.
H3_REPLACE_INT(82425F90, network_session_open_channels, {
    uint32_t session = ctx.r3.u32, peers = session + 32;
    if (Load32(session + 0x679F8) == 0)
        return session;
    auto talks = [&](uint32_t peer) {
        if (True(Call(ctx, base, sub_823A1600, session)))
            return true;
        if (True(Call(ctx, base, sub_823A1660, session)) || Load32(session + 40) == kNone)
            return false;
        if (!True(Call(ctx, base, sub_8224A688, session)) && Load32(session + 0x679F8) != 2)
            return true;
        return Load32(session + peer * 280 + 108) == 8;
    };
    uint32_t peer = Call(ctx, base, sub_823C9F90, peers);
    while (peer != kNone)
    {
        uint32_t channel = Load32(session + (peer + 1592) * 12);
        if (channel != kNone && talks(peer) && Load32(Load32(session + 8) + channel * 4328 + 2728) != 1)
            Call(ctx, base, sub_823D9E28, Load32(session + 8), Load32(session + 16), channel);
        peer = Call(ctx, base, sub_823C9FE0, peers, peer);
    }
    return peer;
})

// rasterizer_buffer_flush(r3 buffer {.., +24 passes, +280 .. +288, +2084 count}, r4) -> bool: what
// it holds drawn (sub_82455A58) once, twice or five times, then empty.
H3_REPLACE_INT(82455920, rasterizer_buffer_flush, {
    uint32_t buffer = ctx.r3.u32, kind = ctx.r4.u32, result = 1;
    if (int32_t(Load32(buffer + 2084)) > 0)
    {
        double none = Real(0x8202251C), one = Real(0x820221FC), other = Real(0x82032938);  // lis -32254 + 9500, - 800; lis -32253 + 10552
        uint32_t passes = Load32(buffer + 24);
        GuestFrame frame(ctx, base, 112);
        uint32_t scale = frame.Address(0), offsets = frame.Address(16);
        if (passes == 2)
        {
            const double values[] = {one, one, other, one, other, other, one, other};
            for (uint32_t i = 0; i < 8; ++i)
                StoreFloat(offsets + i * 4, values[i]);
            for (uint32_t i = 0; i < 4 && result != 0; ++i)
                result &= Call(ctx, base, sub_82455A58, buffer, kind, Load32(buffer + 288), offsets + i * 8) & 0xFF;
            result &= 1;
        }
        else if (passes == 1)
        {
            StoreFloat(scale, one);
            StoreFloat(scale + 4, one);
            result = Call(ctx, base, sub_82455A58, buffer, kind, Load32(buffer + 288), scale) & 1;
        }
        if (result != 0)
        {
            StoreFloat(scale, none);
            StoreFloat(scale + 4, none);
            result &= Call(ctx, base, sub_82455A58, buffer, kind, Load32(buffer + 284), scale) & 0xFF;
        }
    }
    Store32(buffer + 284, 0);
    Store32(buffer + 288, 0);
    Store32(buffer + 2084, 0);
    Store32(buffer + 280, kNone);
    return result;
})
