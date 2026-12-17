// Sounds, command scripts, saved variants and attachments: callers
// (docs/ROADMAP.md 6.4; addresses 8208-821B). Plain H3_REPLACE_INT (replace.h)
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

PPC_EXTERN_FUNC(sub_820807A0);
PPC_EXTERN_FUNC(sub_82082070);
PPC_EXTERN_FUNC(sub_82085528);
PPC_EXTERN_FUNC(sub_8208A4C8);
PPC_EXTERN_FUNC(sub_820932E8);
PPC_EXTERN_FUNC(sub_8209B148);
PPC_EXTERN_FUNC(sub_820A8988);
PPC_EXTERN_FUNC(sub_820C2288);
PPC_EXTERN_FUNC(sub_820E2C20);
PPC_EXTERN_FUNC(sub_820E2EC0);
PPC_EXTERN_FUNC(sub_820FA378);
PPC_EXTERN_FUNC(sub_820FA480);
PPC_EXTERN_FUNC(sub_820FA4F8);
PPC_EXTERN_FUNC(sub_820FA6F0);
PPC_EXTERN_FUNC(sub_820FAA18);
PPC_EXTERN_FUNC(sub_82103460);
PPC_EXTERN_FUNC(sub_82106F78);
PPC_EXTERN_FUNC(sub_82112470);
PPC_EXTERN_FUNC(sub_82123978);
PPC_EXTERN_FUNC(sub_82126758);
PPC_EXTERN_FUNC(sub_82129A18);
PPC_EXTERN_FUNC(sub_82129AA8);
PPC_EXTERN_FUNC(sub_82137990);
PPC_EXTERN_FUNC(sub_82137AA8);
PPC_EXTERN_FUNC(sub_82137B38);
PPC_EXTERN_FUNC(sub_82147618);
PPC_EXTERN_FUNC(sub_821963B0);
PPC_EXTERN_FUNC(sub_821AB440);
PPC_EXTERN_FUNC(sub_821BBB58);
PPC_EXTERN_FUNC(sub_821BBC80);
PPC_EXTERN_FUNC(sub_821BFDB0);
PPC_EXTERN_FUNC(sub_821BFE40);
PPC_EXTERN_FUNC(sub_821F6820);
PPC_EXTERN_FUNC(sub_821F6888);
PPC_EXTERN_FUNC(sub_822114B0);
PPC_EXTERN_FUNC(sub_82211560);
PPC_EXTERN_FUNC(sub_8231CAC0);
PPC_EXTERN_FUNC(sub_82335928);
PPC_EXTERN_FUNC(sub_823A1600);
PPC_EXTERN_FUNC(sub_823A2EC8);
PPC_EXTERN_FUNC(sub_823ADA60);
PPC_EXTERN_FUNC(sub_823D20F0);
PPC_EXTERN_FUNC(sub_823DA2E8);
PPC_EXTERN_FUNC(sub_823DA388);
PPC_EXTERN_FUNC(sub_823DA470);
PPC_EXTERN_FUNC(sub_823DA928);
PPC_EXTERN_FUNC(sub_823DAAB0);
PPC_EXTERN_FUNC(sub_823DADA0);
PPC_EXTERN_FUNC(sub_823DAF28);
PPC_EXTERN_FUNC(sub_823ED6C8);
PPC_EXTERN_FUNC(sub_82411610);
PPC_EXTERN_FUNC(sub_824FBC70);
PPC_EXTERN_FUNC(sub_824FCD58);
PPC_EXTERN_FUNC(sub_82562330);
PPC_EXTERN_FUNC(sub_8258F280);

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

    // An element of the data array at `array`, `size` bytes each.
    uint32_t Element(uint32_t array, uint32_t handle, uint32_t size)
    {
        return Load32(array + 68) + (handle & 0xFFFF) * size;
    }

    void Store8(uint32_t address, uint32_t value) { h3::GuestRef<uint8_t>(address) = uint8_t(value); }
    void Store16(uint32_t address, uint32_t value) { h3::GuestRef<uint16_t>(address) = uint16_t(value); }
    void Store32(uint32_t address, uint32_t value) { h3::GuestRef<uint32_t>(address) = value; }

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

    // A sound's entry (20 bytes) in the sound tag's tables (0x827E3640: +64, +76, +152): its definition's
    // first (+6) and its own s8 +164, s8 +165, s16 +166.
    uint32_t SoundEntry(uint32_t sound)
    {
        uint32_t tables = Load32(0x827E3640);  // lis -32130 + 13888
        uint32_t definition = objects::RawTagAddress(Load32(sound + 12));
        uint32_t range = uint32_t(Short(definition + 6) + int8_t(Load8(sound + 164)));
        int32_t first = int32_t(Load32(Load32(tables + 64) + range * 12 + 8) << 12) >> 12;
        uint32_t permutation = uint32_t(first + int8_t(Load8(sound + 165)));
        uint32_t entry = Load32(Load32(tables + 76) + permutation * 16 + 8) + uint32_t(Short(sound + 166));
        return Load32(tables + 152) + entry * 20;
    }
}

// network_connections_update(r3) -> r3: the 32 connections (4328 bytes, +2728 state) of the simulation world
// (0x828C445C): what is lost dropped (sub_823DA2E8 with sub_823DADA0), the others' steps.
H3_REPLACE_INT(821238A8, network_connections_update, {
    uint32_t world = Load32(0x828C445C);  // lis -32116 + 17500
    Store32(ctx.r1.u32 + 20, ctx.r3.u32);  // its argument's place on the stack
    GuestFrame frame(ctx, base, 32);
    for (uint32_t i = 0; i < 32; ++i)
    {
        uint32_t state = world + 2728 + i * 4328;
        if (Load32(state) == 0)
            continue;
        if (Load8(state + 9) == 0 && True(Call(ctx, base, sub_823DADA0, world, i, 14u)))
            Call(ctx, base, sub_823DA2E8, world, i);
        if (Load32(state) == 0)
            continue;
        Call(ctx, base, sub_823DA388, world, i);
        Call(ctx, base, sub_823DA470, world, i);
        Call(ctx, base, sub_823DAF28, world, i);
        Call(ctx, base, sub_823DA928, world, i);
        Call(ctx, base, sub_823DAAB0, world, i);
    }
    Call(ctx, base, sub_82123978, world);
    return Call(ctx, base, sub_82126758, world);
})

// object_new_attachments(r3 object) -> r3: sub_82335928 for each of its definition's (+200: 16 bytes), with the one
// of the four kinds at 0x8273E318 it is (64 bytes each), or -1.
H3_REPLACE_INT(820FC488, object_new_attachments, {
    uint32_t object = ctx.r3.u32, data = Data(ctx, object), definition = objects::RawTagAddress(Load32(data)), result = object;
    Store32(data + 232, kNone);
    for (int32_t i = 0; i < int32_t(Load32(definition + 200)); i = int16_t(i + 1))
    {
        uint32_t attachment = Load32(definition + 204) + uint32_t(i) * 16, kind = 0;
        while (kind < 4 && Load32(0x8273E318 + kind * 64) != Load32(attachment))  // lis -32140 - 7400
            ++kind;
        result = Call(ctx, base, sub_82335928, object, kind < 4 ? kind : kNone, Load32(attachment + 12));
    }
    return result;
})

// looping_sound_release(r3, r4 reference {index, sound}) -> r3: sub_82137990 on its slot (0x829DFD80, 32 bytes), one
// user less (40 bytes, u8 +3); without the flags 4 and 8, sub_82137B38.
H3_REPLACE_INT(821378B8, looping_sound_release, {
    constexpr uint32_t kSlots = 0x829DFD58;  // lis -32098 - 680
    uint32_t reference = ctx.r4.u32;
    if (reference == 0)
        return ctx.r3.u32;
    int32_t index = int32_t(Load32(reference));
    if (index < 0 || index >= int32_t(Load32(kSlots + 6312)))
        return ctx.r3.u32;
    uint32_t sound = Load32(reference + 4), slot = kSlots + 40 + uint32_t(index) * 32;
    uint32_t result = Call(ctx, base, sub_82137990, slot, sound);
    uint32_t users = Element(Load32(0x827E3634), Load32(sound + 8), 40) + 3;  // lis -32130 + 13876
    if (Load8(users) != 0)
        Store8(users, Load8(users) - 1);
    if ((Load16(slot + 2) & 0xC) != 0)
        return result;
    return Call(ctx, base, sub_82137B38, slot);
})

// actor_find_command_script(r3 actor, r4 script, r5 create) -> handle: the one of its list (+2688; TLS 148: +12
// script, +16 next) with the script; else, asked to, a new one (sub_824FBC70), or -1.
H3_REPLACE_INT(820D5140, actor_find_command_script, {
    uint32_t actor = ctx.r3.u32, script = ctx.r4.u32, create = ctx.r5.u32;
    for (uint32_t handle = Load32(Actor(ctx, actor) + 2688); handle != kNone;)
    {
        uint32_t element = TlsElement(ctx, tls::kCommandScripts, handle, 392);
        if (Load32(element + 12) == script)
            return handle;
        handle = Load32(element + 16);
    }
    if (!True(create))
        return kNone;
    uint32_t handle = Call(ctx, base, sub_824FBC70, actor, kNone, script);
    if (handle != kNone)
        Store8(TlsElement(ctx, tls::kCommandScripts, handle, 392) + 20, 0);
    return handle;
})

// string_list_get_text(r3 string list tag, r4 string id, r5 language, r6 out, wide) -> bool: found in the language's
// table (68 bytes at +444, 0x8274B7A0 the one loaded).
H3_REPLACE_INT(821BF968, string_list_get_text, {
    uint32_t list = ctx.r3.u32, id = ctx.r4.u32, language = ctx.r5.u32, out = ctx.r6.u32;
    if (list == kNone || language != Load32(0x8274B7A0))  // lis -32139 - 18528
        return 0;
    uint32_t table = Load32(0x827CF604) + language * 68 + 444, definition = objects::RawTagAddress(list);  // lis -32131 - 2556
    if (Load32(table + 64) == 0)
        return 0;
    uint32_t range = definition + 32 + language * 4;
    uint32_t text = Call(ctx, base, sub_821BFDB0, table, id, uint32_t(Short(range)), uint32_t(Short(range + 2)));
    if (text == 0)
        return 0;
    GuestFrame frame(ctx, base, 544);
    Call(ctx, base, sub_821AB440, text, frame.Address(0), 256u, 0u);
    Call(ctx, base, sub_821BFE40, out, frame.Address(0));
    return 1;
})

// local_user_profiles_update() -> r3: for each local user signed in or gone since (0x829E7E60: 16 bytes, u8 +12 known)
// the profile's values (sub_82211560, sub_822114B0), or none.
H3_REPLACE_INT(8208EA58, local_user_profiles_update, {
    uint32_t result = ctx.r3.u32;
    GuestFrame frame(ctx, base, 96);
    uint32_t profile = frame.Address(0);
    for (uint32_t i = 0; i < 4; ++i)
    {
        uint32_t user = 0x831401E8 + i * 2512, entry = 0x829E7E60 + i * 16;  // lis -31980 + 488, lis -32098 + 32352
        result = Call(ctx, base, sub_8208A4C8, user);
        uint32_t there = True(result) && Load16(user + 2) != 0xFFFF ? 1 : 0;
        if (there == Load8(entry + 12))
            continue;
        if (there == 0)
        {
            Store8(entry + 12, 0);
            continue;
        }
        result = Call(ctx, base, sub_82211560, i, profile);
        if (!True(result))
            continue;
        result = Call(ctx, base, sub_822114B0, profile);
        uint32_t value = Load32(profile);
        Store32(entry, result);
        Store8(entry + 12, 1);
        Store32(entry + 4, value);
    }
    return result;
})

// actor_decide_weapon_mode(r3 actor, r4) -> 3 or 0: 3 when sub_820C2288 finds the second or third of its answers; its
// mode (+1488) becomes 0x8272D274's for the first, or the third alone.
H3_REPLACE_INT(820C3578, actor_decide_weapon_mode, {
    uint32_t actor = ctx.r3.u32, argument = ctx.r4.u32;
    GuestFrame frame(ctx, base, 48);
    uint32_t answers = frame.Address(0);
    ctx.f1.f64 = Real(0x8202251C);  // lis -32254 + 9500
    if (!True(Call(ctx, base, sub_820C2288, actor, argument, answers, answers + 1, answers + 2, 0u, 0u)))
        return 0;
    bool first = Load8(answers) != 0, second = Load8(answers + 1) != 0, third = Load8(answers + 2) != 0;
    if (first || (third && !second))
    {
        uint32_t mode = Load32(Actor(ctx, actor) + 1488);
        if (mode != Load32(0x8272D274))  // lis -32141 - 11660
            Call(ctx, base, sub_82562330, actor, mode, 1u);
    }
    return second || third ? 3u : 0u;
})

// sound_release_permutation(r3 sound) -> r3: held (u16 +4 flag 2), sub_82137AA8 on its entry; the flag off.
H3_REPLACE_INT(820FA848, sound_release_permutation, {
    uint32_t sound = ctx.r3.u32;
    if ((Load16(sound + 4) & 2) == 0)
        return sound;
    uint32_t result = Call(ctx, base, sub_82137AA8, SoundEntry(sound));
    Store16(sound + 4, Load16(sound + 4) & 0xFFFD);
    return result;
})

// device_submit_frame_marker(r3 device {.., +48 position, +56 limit, +21628 markers, +21632 mode, +21636, +21640
// counters}, r4) -> r3: in the mode 2 the next of three markers' address (two words each: by r4 the first or second)
// in the command buffer.
H3_REPLACE_INT(82192B70, device_submit_frame_marker, {
    uint32_t device = ctx.r3.u32, result = device;
    if (Load32(device + 21632) != 2)
        return result;
    uint32_t next = Load32(device + 21640) == 3 ? 0 : Load32(device + 21640) + 1;
    if (next == Load32(device + 21636))
        return result;
    uint32_t marker = next * 2 + (ctx.r4.u32 == 0 ? 1 : 0), position = Load32(device + 48);
    if (position > Load32(device + 56))
        position = result = Call(ctx, base, sub_82147618, device);
    Store32(position + 4, 0xC0025800);
    Store32(position + 8, 0x80000003);
    uint32_t address = Load32(device + 21628) + marker * 4;
    Store32(position + 12, ((((address >> 20) + 512) & 0x1000) + (address & 0x1FFFFFFF)) | 2);  // its physical address
    Store32(position + 16, 0xDEADBEEF);
    Store32(device + 48, position + 16);
    return result;
})

// sound_hold_permutation(r3 sound) -> r3: not held (u16 +4 flag 2), the flag on and sub_820FAA18 on its entry.
H3_REPLACE_INT(820FAB50, sound_hold_permutation, {
    uint32_t sound = ctx.r3.u32;
    if ((Load16(sound + 4) & 2) != 0)
        return sound;
    Store16(sound + 4, Load16(sound + 4) | 2);
    return Call(ctx, base, sub_820FAA18, kNone, SoundEntry(sound), 2u);
})

// decal_set_surface(r3 decal {.., s16 +96 material, u8 +99 flags, +100 position}, r4 bsp {144 bytes}, r5 {s16 group, s16
// surface}, r6 position) -> r3: the surface's material (sub_82106F78), the flag 1 for one with +8.
H3_REPLACE_INT(8210D6E0, decal_set_surface, {
    uint32_t decal = ctx.r3.u32, bsp = ctx.r4.u32, location = ctx.r5.u32, result = decal;
    int32_t group = Short(location);
    uint32_t structures = Load32(0x828C425C);  // lis -32116 + 16988
    Copy12(decal + 100, ctx.r6.u32);
    bool flag = false;
    if (group == -1)
        Store16(decal + 96, Load16(0x82A430D4));  // lis -32092 + 12500
    else
    {
        GuestFrame frame(ctx, base, 32);
        uint32_t groups = Load32(Element(structures, bsp, 144) + 32);
        uint32_t surface = Load32(groups + uint32_t(group) * 72) + uint32_t(Short(location + 2)) * 68;
        result = Call(ctx, base, sub_82106F78, frame.Address(0), surface);
        Store16(decal + 96, Load16(result));
        flag = Load32(surface + 8) != kNone;
    }
    Store8(decal + 99, flag ? Load8(decal + 99) | 1 : Load8(decal + 99) & ~1u);
    return result;
})

// sound_function_evaluate(r3 kind, r4 {from, to, scale, offset}) -> real: how much of from .. to lies in the kind's three
// ranges (0x82033370: 6 reals), times the scale, less the offset.
H3_REPLACE_FLOAT(82139D38, sound_function_evaluate, {
    ppc::FlushModeOff flushModeOff(ctx);
    uint32_t input = ctx.r4.u32, ranges = Load32(0x82033370 + ctx.r3.u32 * 4);  // lis -32253 + 13168
    double from = Real(input), to = Real(input + 4), zero = Real(0x8202251C);   // lis -32254 + 9500
    double parts[3];
    for (uint32_t i = 0; i < 3; ++i)
    {
        double low = Real(ranges + i * 8), high = Real(ranges + i * 8 + 4);
        if (!(to > high))
            high = to;
        if (from > low)
            low = from;
        double part = Single(high - low);
        parts[i] = part > zero ? part : zero;
    }
    double offset = Real(input + 12), sum = Single(Single(parts[2] + parts[1]) + parts[0]);
    double value = Single(sum * Real(0x820008D4) - offset);  // lis -32256 + 2260
    return float(value * Real(input + 8) + offset);
})

// map_variant_get_packed(r3 session, r4 out or 0, r5 out size or 0) -> r3: sub_820932E8's kind; of the kind 2 the variant is
// packed ('mvar', sub_823ADA60) into +0xEFC4 (size +0xEFC8) when it is a new one (+0xEFC0).
H3_REPLACE_INT(82093568, map_variant_get_packed, {
    uint32_t session = ctx.r3.u32, out = ctx.r4.u32, outSize = ctx.r5.u32;
    uint32_t packed = session + 0xEFC4, packedSize = session + 0xEFC8;
    GuestFrame frame(ctx, base, 80);
    uint32_t data = frame.Address(0), size = frame.Address(4);
    Store32(size, 0);
    Store32(data, 0);
    uint32_t kind = Call(ctx, base, sub_820932E8, session, data, size);
    if (kind != 2 || Load32(data) == 0)
    {
        Store32(packed, 0);
        Store32(packedSize, 0);
    }
    else if (Load32(session + 0xEFC0) != Load32(session + 1676))
        Store32(packed, Call(ctx, base, sub_823ADA60, Load32(data), Load32(size), 0x6D766172u, 12u, 0u, packedSize));
    if (out != 0)
        Store32(out, Load32(packed));
    if (outSize != 0)
        Store32(outSize, Load32(packed) != 0 ? Load32(packedSize) : 0u);
    return kind;
})

// actor_update_path_destination(r3 actor) -> r3: without one (+1516) or a vehicle's (u8 +1836): the place it stands (+940) as the
// kind 5, s16 +1512 3; else, from 4 on, the flag 2 of +1720 by sub_821963B0.
H3_REPLACE_INT(820B8918, actor_update_path_destination, {
    uint32_t handle = ctx.r3.u32, actor = Actor(ctx, handle), destination = actor + 1516, result = destination;
    bool found = false;
    if (Load32(destination) == 0 && Load8(actor + 1836) == 0)
    {
        Store16(actor + 1512, 3);
        Store32(destination, 5);
        Copy12(destination + 4, actor + 940);
    }
    else if (Short(actor + 1512) >= 4 && Load16(actor + 4) != 20)
    {
        result = Call(ctx, base, sub_821963B0, destination, handle, 3u, 0u, actor + 2068, 0u, 0u);
        found = True(result);
    }
    uint32_t flags = Load32(actor + 1720);
    Store32(actor + 1720, found ? flags | 2 : flags & ~2u);
    return result;
})

// object_delete_simulation_entity(r3 object) -> r3: in the simulation mode 5 (TLS 128: s8 +20) its entity (+208; TLS 384, 16 bytes):
// sub_823D20F0, taken out (sub_82085528), then sub_8231CAC0.
H3_REPLACE_INT(820FCC10, object_delete_simulation_entity, {
    uint32_t object = ctx.r3.u32;
    if (Load8(objects::TlsSlot(ctx, tls::kGameGlobals) + 20) != 5)
        return object;
    uint32_t data = Data(ctx, object), entity = Load32(data + 208);
    if (entity == kNone)
        return object;
    if (!True(Call(ctx, base, sub_820807A0)))
    {
        uint32_t known = Load32(Load32(objects::TlsSlot(ctx, 384) + 68) + ((entity << 4) & 0x000FFFF0) + 4);
        if (known != kNone)
            Call(ctx, base, sub_823D20F0, known, object);
    }
    Call(ctx, base, sub_82085528, objects::TlsSlot(ctx, 384), Load32(data + 208));
    return Call(ctx, base, sub_8231CAC0, object, Load32(data + 208));
})

// object_attachment_release(r3 object, r4 whole) -> r3: if sub_82112470 takes its definition: sub_821BBB58, or for the whole
// sub_821BBC80, and for one connected to the map (+172 flag 0x80) sub_82103460 about it.
H3_REPLACE_INT(821BBDA0, object_attachment_release, {
    uint32_t object = ctx.r3.u32, whole = ctx.r4.u32, data = Data(ctx, object);
    uint32_t result = Call(ctx, base, sub_82112470, kNone, Load32(data));
    if (!True(result))
        return result;
    if (!True(whole))
        return Call(ctx, base, sub_821BBB58, object);
    bool connected = (Load32(data + 172) & 0x80) != 0;
    if (connected)
        Call(ctx, base, sub_82103460);
    result = Call(ctx, base, sub_821BBC80, object, object);
    if (!connected)
        return result;
    constexpr uint32_t kPending = 0x82F02CF0, kBusy = 0x8274B963;  // lis -32016 + 11504, lis -32139 - 18160 + 83
    if (Load8(kPending) != 0 && Load8(kBusy) == 0)
    {
        Store8(kBusy, 0);
        Store8(kPending, 0);
    }
    return Call(ctx, base, sub_82103460);
})

// actor_command_script_is_busy(r3 actor, r4 command script, r5 s16 bits) -> bool: sub_824FCD58 (with 0x824FD378) finds 2, or one of
// its 3 parts (1 with the actor's u8 +7) in the bits has the flag 1 (44 bytes each, u8 +37).
H3_REPLACE_INT(820B7B98, actor_command_script_is_busy, {
    uint32_t actor = ctx.r3.u32, script = ctx.r4.u32, bits = ctx.r5.u32;
    if (int16_t(Call(ctx, base, sub_824FCD58, actor, bits, 0x824FD378u, script)) == 2)  // lis -32176 - 11400
        return 1;
    uint32_t element = TlsElement(ctx, tls::kCommandScripts, script, 392), count = Load8(Actor(ctx, actor) + 7) != 0 ? 1 : 3;
    for (uint32_t i = 0; i < count; ++i)
    {
        if ((bits & (1u << i)) != 0 && (Load8(element + i * 44 + 37) & 1) != 0)
            return 1;
    }
    return 0;
})

// vector2d_angle_between_doubled(r3 a, r4 b) -> real: from the cosine of twice the angle between them (2 dot^2 / lengths - 1, sub_8209B148),
// halved, and 0x8274B814 less it when they point apart; 0 for a zero vector.
H3_REPLACE_FLOAT(8219C938, vector2d_angle_between_doubled, {
    ppc::FlushModeOff flushModeOff(ctx);
    constexpr uint32_t kConstants = 0x82022DC0;  // lis -32254 + 11712
    uint32_t a = ctx.r3.u32, b = ctx.r4.u32;
    double ax = Real(a), ay = Real(a + 4), bx = Real(b), by = Real(b + 4), zero = Real(kConstants - 2212);
    double lengthB = Single(bx * bx + Single(by * by)), lengthA = Single(ax * ax + Single(ay * ay)), lengths = Single(lengthA * lengthB);
    if (lengths == zero)
        return float(zero);
    double dot = Single(ax * bx + Single(ay * by)), one = Real(kConstants - 3012), least = Real(0x82032938);  // lis -32253 + 10552
    double cosine = Single(Single(Single(dot / lengths) * dot) * Real(kConstants + 5400) - one);
    if (!(cosine > least))
        cosine = least;
    else if (!(cosine < one))
        cosine = one;
    GuestFrame frame(ctx, base, 32);
    ctx.f1.f64 = cosine;
    Call(ctx, base, sub_8209B148, a, b);
    double angle = Single(Single(ctx.f1.f64) * Real(kConstants));
    return float(dot < zero ? Single(Real(0x8274B814) - angle) : angle);  // lis -32139 - 18412
})

// life_cycle_end_countdown(r3 {state, .., +80 session}) -> r3: in the states 7 to 11, as the host (sub_823A1600) of a session whose
// countdown has one (u8 +0x61D70): none, then sub_82411610 and sub_823ED6C8.
H3_REPLACE_INT(82093E28, life_cycle_end_countdown, {
    uint32_t state = Load32(ctx.r3.u32);
    if (state < 7 || state > 11)
        return ctx.r3.u32;
    uint32_t session = Load32(ctx.r3.u32 + 80), result = Call(ctx, base, sub_823A1600, session);
    if (!True(result))
        return result;
    uint32_t parameters = session + 20232, countdown = parameters + 0x61D44;
    if ((Load32(countdown + 40) & 1) == 0 || Load8(countdown + 44) == 0)
        return result;
    GuestFrame frame(ctx, base, 32);
    Store8(frame.Address(0), 0);
    Call(ctx, base, sub_823A2EC8, countdown, frame.Address(0));
    Call(ctx, base, sub_82411610, parameters + 0x6087C, 0u, 0u, 0u, 0u);
    return Call(ctx, base, sub_823ED6C8, parameters, 1u);
})

// sound_get_playing_tag(r3 sound; 0x827E3650, 292 bytes) -> tag: of its first playing part (+148: 36 bytes; the definition's 144 at
// +44) the sound by s8 +12, if sub_82129A18 takes the one by s8 +13 (offsets at 0x8203616C); or -1.
H3_REPLACE_INT(8213AAB8, sound_get_playing_tag, {
    constexpr uint32_t kOffsets = 0x8203616C;  // lis -32253 + 24940
    uint32_t sound = Element(Load32(0x827E3650), ctx.r3.u32, 292), definition = objects::RawTagAddress(Load32(sound + 4));  // lis -32130 + 13904
    int32_t count = int32_t(Load32(definition + 40));
    for (int32_t i = 0; i < count; ++i)
    {
        uint32_t part = sound + 148 + uint32_t(i) * 36;
        if (Load32(part) == kNone)
            continue;
        uint32_t track = Load32(definition + 44) + uint32_t(i) * 144;
        auto tag = [&](uint32_t kind) { return Load32(track + Load32(kOffsets + uint32_t(int32_t(int8_t(Load8(kind)))) * 4) + 12); };
        return True(Call(ctx, base, sub_82129A18, tag(part + 13))) ? tag(part + 12) : kNone;
    }
    return kNone;
})

// content_find_state(r3 content {.., +4 items (100 bytes), +17228 32 entries of 108 bytes: state, name}, r4 name) -> state: 1 for an
// item, an entry's own (not 0 or 1), 4 without items, or 0.
H3_REPLACE_INT(82090140, content_find_state, {
    uint32_t content = ctx.r3.u32, text = ctx.r4.u32;
    GuestFrame frame(ctx, base, 128);
    uint32_t name = frame.Address(0);
    Call(ctx, base, sub_82082070, name, text, 80u);
    Store8(name + 79, 0);
    if (Load32(content + 4) == 0)
        return 4;
    for (int32_t i = 0; i < int32_t(Load32(Load32(content + 4))); ++i)
    {
        if (Call(ctx, base, sub_8258F280, name, Load32(content + 4) + uint32_t(i) * 100 + 4, 80u) == 0)
            return 1;
    }
    for (uint32_t i = 0; i < 32; ++i)
    {
        uint32_t entry = content + 17228 + i * 108;
        if (Load32(entry) != 0 && Load32(entry) != 1 && Call(ctx, base, sub_8258F280, name, entry + 4, 80u) == 0)
            return Load32(entry);
    }
    return 0;
})

// object_set_hidden_lighting(r3 object, r4 on) -> r3: the flag 0x200 of +172: off, sub_820E2EC0 on the light of one connected to the map
// and sub_820E2C20; then for weapons, equipment and projectiles sub_820A8988 with 0x4000.
H3_REPLACE_INT(820E2F78, object_set_hidden_lighting, {
    uint32_t object = ctx.r3.u32, header = Header(ctx, object), data = Load32(header + 12), result = object;
    uint32_t type = objects::ShiftBit(Load8(header + 3)), light = Load32(data + 160);
    bool on = True(ctx.r4.u32), lit = (type & 0x1CDF) != 0 && (Load32(data + 172) & 0x80) != 0 && light != kNone;
    if (!on)
    {
        if (lit)
            Call(ctx, base, sub_820E2EC0, Element(Load32(0x828C425C), light, 144), 0u);  // lis -32116 + 16988
        Store32(data + 172, Load32(data + 172) & ~0x200u);
        result = Call(ctx, base, sub_820E2C20, object);
    }
    else if (!lit)
        Store32(data + 172, Load32(data + 172) | 0x200);
    if ((type & 0x2C) != 0)
        result = Call(ctx, base, sub_820A8988, object, 16384u);
    return result;
})

// sound_choose_permutation(r3 sound {.., s16 +6 first range}, r4 range) -> permutation: the range's (12 bytes; 0x827E3640: +64) held one
// (sub_821F6888), then none; else a new one (sub_820FA4F8 with the last, sub_820FA480).
H3_REPLACE_INT(820FA280, sound_choose_permutation, {
    uint32_t sound = ctx.r3.u32, index = ctx.r4.u32;
    uint32_t range = Load32(Load32(0x827E3640) + 64) + uint32_t(Short(sound + 6) + int16_t(index)) * 12;  // lis -32130 + 13888
    if (int16_t(Call(ctx, base, sub_821F6888, range, sound)) != -1)
    {
        uint32_t held = Call(ctx, base, sub_821F6888, range, sound);
        Call(ctx, base, sub_821F6820, range, sound, kNone);
        Call(ctx, base, sub_82129AA8, range, sound, held);
        return held;
    }
    GuestFrame frame(ctx, base, 48);
    uint32_t played = frame.Address(0);
    Store32(played, Call(ctx, base, sub_820FA378, sound, range));
    uint32_t last = Call(ctx, base, sub_820FA480, range, sound);
    uint32_t chosen = Call(ctx, base, sub_820FA4F8, sound, index, last, played, 0x827E3648u, 0u, 0u);  // lis -32130 + 13896
    Call(ctx, base, sub_820FA6F0, sound, range, Load32(played));
    Call(ctx, base, sub_82129AA8, range, sound, chosen);
    return chosen;
})
