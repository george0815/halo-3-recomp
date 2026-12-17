// Objects, sounds, scripts and users: more callers
// (docs/ROADMAP.md 6.4; addresses 8208-8213). Plain H3_REPLACE_INT (replace.h)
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

PPC_EXTERN_FUNC(sub_820817B0);
PPC_EXTERN_FUNC(sub_820846A8);
PPC_EXTERN_FUNC(sub_82084740);
PPC_EXTERN_FUNC(sub_820847D0);
PPC_EXTERN_FUNC(sub_82085528);
PPC_EXTERN_FUNC(sub_8208A4C8);
PPC_EXTERN_FUNC(sub_8208A698);
PPC_EXTERN_FUNC(sub_8208A6F0);
PPC_EXTERN_FUNC(sub_8208AD68);
PPC_EXTERN_FUNC(sub_8209FCB8);
PPC_EXTERN_FUNC(sub_8209FDE0);
PPC_EXTERN_FUNC(sub_820AAE70);
PPC_EXTERN_FUNC(sub_820AB6C8);
PPC_EXTERN_FUNC(sub_820ABA10);
PPC_EXTERN_FUNC(sub_820ADE58);
PPC_EXTERN_FUNC(sub_820ADF48);
PPC_EXTERN_FUNC(sub_820B70F0);
PPC_EXTERN_FUNC(sub_820D2AA8);
PPC_EXTERN_FUNC(sub_820D6D80);
PPC_EXTERN_FUNC(sub_820DA3D8);
PPC_EXTERN_FUNC(sub_820DC770);
PPC_EXTERN_FUNC(sub_820DD8D8);
PPC_EXTERN_FUNC(sub_820E3070);
PPC_EXTERN_FUNC(sub_820E8F00);
PPC_EXTERN_FUNC(sub_820ED738);
PPC_EXTERN_FUNC(sub_820EFBE8);
PPC_EXTERN_FUNC(sub_820F25A0);
PPC_EXTERN_FUNC(sub_820F8248);
PPC_EXTERN_FUNC(sub_820F82A8);
PPC_EXTERN_FUNC(sub_820F83A8);
PPC_EXTERN_FUNC(sub_820FAA18);
PPC_EXTERN_FUNC(sub_820FCF30);
PPC_EXTERN_FUNC(sub_820FE1F0);
PPC_EXTERN_FUNC(sub_8211A2E8);
PPC_EXTERN_FUNC(sub_82137AA8);
PPC_EXTERN_FUNC(sub_82139880);
PPC_EXTERN_FUNC(sub_82139A40);
PPC_EXTERN_FUNC(sub_8213D6D0);
PPC_EXTERN_FUNC(sub_8213F958);
PPC_EXTERN_FUNC(sub_821F6C58);
PPC_EXTERN_FUNC(sub_821F7968);
PPC_EXTERN_FUNC(sub_821FC7D0);
PPC_EXTERN_FUNC(sub_821FCA20);
PPC_EXTERN_FUNC(sub_821FCB08);
PPC_EXTERN_FUNC(sub_821FCBD8);
PPC_EXTERN_FUNC(sub_821FCD08);
PPC_EXTERN_FUNC(sub_821FCE88);
PPC_EXTERN_FUNC(sub_8220E4E8);
PPC_EXTERN_FUNC(sub_8225A7D0);
PPC_EXTERN_FUNC(sub_8228E7A8);
PPC_EXTERN_FUNC(sub_822FC408);
PPC_EXTERN_FUNC(sub_82320948);
PPC_EXTERN_FUNC(sub_82353DB8);
PPC_EXTERN_FUNC(sub_8236E968);
PPC_EXTERN_FUNC(sub_82473B48);
PPC_EXTERN_FUNC(sub_8247E968);
PPC_EXTERN_FUNC(sub_82494790);
PPC_EXTERN_FUNC(sub_824A3FC0);
PPC_EXTERN_FUNC(sub_824A5158);
PPC_EXTERN_FUNC(sub_824A52A8);
PPC_EXTERN_FUNC(sub_824FCD58);
PPC_EXTERN_FUNC(sub_825484D8);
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
    void Store64(uint32_t address, uint64_t value) { h3::GuestRef<uint64_t>(address) = value; }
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

    // The havok component (144 bytes) of an object (+160) in 0x828C425C's array.
    uint32_t HavokBody(uint32_t data)
    {
        return Element(Load32(0x828C425C), Load32(data + 160), 144);  // lis -32116 + 16988
    }
}

// unit_control_flags_pack(r3 {flags, ..} in the register's high word) -> r3: the film's bits for a player's control
// flags, each moved to its place.
H3_REPLACE_INT(8209EFA0, unit_control_flags_pack, {
    Store64(ctx.r1.u32 + 16, ctx.r3.u64);
    uint32_t flags = uint32_t(ctx.r3.u64 >> 32), result = ((flags >> 7) & 2) | 1;
    constexpr uint32_t kMoves[][2] = {{6, 4}, {7, 8}, {18, 16}, {9, 32}, {10, 64}, {19, 128}, {20, 256}, {21, 1024}};
    for (const uint32_t* move : kMoves)
    {
        if (((flags >> move[0]) & 1) != 0)
            result |= move[1];
    }
    return result;
})

// actor_choose_firing_point(r3 actor, r4, r5 out {.., +12, +13, +16 and +18 the point held}) -> r3: the firing point sub_820B70F0
// has in its squad's (+2692), or sub_820D2AA8's; none: the held one (+1352) is gone.
H3_REPLACE_INT(820B6570, actor_choose_firing_point, {
    uint32_t handle = ctx.r3.u32, kind = ctx.r4.u32, out = ctx.r5.u32, actor = Actor(ctx, handle);
    Store8(out + 12, 5);
    Store8(out + 13, 9);
    Store16(out + 16, Load16(actor + 1352));
    Store16(out + 18, Load16(actor + 1354));
    uint32_t squad = Load32(actor + 2692), point = 0xFFFE;
    Store8(actor + 1625, 1);
    GuestFrame frame(ctx, base, 80);
    if (squad != kNone && True(Call(ctx, base, sub_825484D8, handle)))
    {
        Call(ctx, base, sub_820B70F0, handle, Load32(actor + 2692), frame.Address(0), out);
        uint32_t found = Load16(frame.Address(0));
        if (found != 2)
            point = found;
    }
    if (point != 0xFFFE)
        return point;
    uint32_t result = Call(ctx, base, sub_820D2AA8, handle, kind, out);
    if (int16_t(result) != -1)
        return result;
    actor = Actor(ctx, handle);
    for (uint32_t i = 1352; i < 1358; i += 2)
        Store16(actor + i, 0xFFFF);
    return result;
})

// animation_begin_interpolation(r3 state {.., +104 start, +108 end, +114 flags}, r5 count, r6 to, r7 from, f1 time) -> bool: the nodes
// (32 bytes) kept, unless one that runs has longer than that left.
H3_REPLACE_INT(82120F60, animation_begin_interpolation, {
    ppc::FlushModeOff flushModeOff(ctx);
    uint32_t state = ctx.r3.u32 + 104, count = ctx.r5.u32, to = ctx.r6.u32, from = ctx.r7.u32;
    const double time = ctx.f1.f64, none = Real(0x8202251C);  // lis -32254 + 9500
    if (int32_t(count) <= 0 || !(time > none))
        return 0;
    double end = Real(state + 4);
    uint32_t flags = Load16(state + 10);
    if (end != none && (flags & 2) == 0)
    {
        double left = (flags & 1) != 0 ? Single(end - Real(state)) : none;
        if (left > time)
            return 0;
    }
    StoreFloat(state, none);
    StoreFloat(state + 4, none);
    Store16(state + 10, 0);
    Call(ctx, base, sub_820817B0, to, from, count << 5);
    ctx.f1.f64 = time;
    Call(ctx, base, sub_8211A2E8, state, 1u);
    return 1;
})

// content_list_find_part(r3 id, r4 part) -> r3: the handle (+396) one past the part (+392, 64 of them) in the content list's
// item (+4) of that id, or none; the list (0x8296E058) is locked.
H3_REPLACE_INT(820845A8, content_list_find_part, {
    constexpr uint32_t kList = 0x8296E058;  // lis -32105 - 8104
    uint32_t id = ctx.r3.u32, part = ctx.r4.u32, result = kNone;
    if (Load8(kList + 1794) == 0 || id == kNone || part == kNone)
        return kNone;
    Call(ctx, base, sub_820846A8, 22u);
    GuestFrame frame(ctx, base, 64);
    uint32_t iterator = frame.Address(4), item;
    Store32(iterator + 8, kNone);
    Store32(iterator + 4, kNone);
    Store32(iterator, Load32(kList));
    while ((item = Call(ctx, base, sub_82084740, iterator)) != 0 && Load32(item + 4) != id)
        ;
    if (item != 0)
    {
        uint32_t i = 0;
        while (i < 64 && Load32(item + 392 + i * 4) != part)
            ++i;
        if (i < 63)
            result = Load32(item + 396 + i * 4);
    }
    Call(ctx, base, sub_820847D0, 22u);
    return result;
})

// object_animation_update(r3 object) -> bool: its animation (s16 +336) stepped with the callback 0x820EBB20, and whether it
// has more than one frame; then sub_820DA3D8 by its flags.
H3_REPLACE_INT(820EC248, object_animation_update, {
    uint32_t object = ctx.r3.u32, data = Data(ctx, object), result = 0, block = Load16(data + 336);
    if (block != 0xFFFF)
    {
        uint32_t state = data + uint32_t(int32_t(int16_t(block)));
        Call(ctx, base, sub_820D6D80, state, 0x820EBB20u, object, 0u, 0u, 0u);  // lis -32241 - 17632
        if (True(Call(ctx, base, sub_820DC770, state)))
        {
            uint32_t animation = 0;
            if (Load16(state + 10) < 0x8000)
                animation = Call(ctx, base, sub_822FC408, Tag(Load32(state)), Load32(state + 8));
            if (Short(animation + 16) > 1)
            {
                Call(ctx, base, sub_820E3070, object);
                result = 1;
            }
        }
    }
    if (((Load32(data + 172) >> 20) & 1) != 0 && ((Load32(data + 4) >> 8) & 1) != 0)
        Call(ctx, base, sub_820DA3D8, object);
    return result;
})

// sound_voice_queue_permutation(r3 s16 voice, r4 sound {.., +8 first}, r5 s16 permutation) -> r3: its next one: the waiting
// (36 bytes: +32, s16 +26) dropped (sub_82137AA8), and this first or next.
H3_REPLACE_INT(8213AE18, sound_voice_queue_permutation, {
    uint32_t sound = ctx.r4.u32, permutation = ctx.r5.u32, data = Load32(Load32(0x827E3640) + 152);  // lis -32130 + 13888
    uint32_t entry = data + (Load32(sound + 8) + uint32_t(int32_t(int16_t(permutation)))) * 20;
    uint32_t voice = Load32(0x827D1F08) + uint32_t(int32_t(int16_t(ctx.r3.u16))) * 36, waiting = Load32(voice + 32);  // lis -32131 + 7944
    if (waiting != 0)
    {
        Call(ctx, base, sub_82137AA8, data + (Load32(waiting + 8) + uint32_t(Short(voice + 26))) * 20);
        Store16(voice + 26, 0xFFFF);
    }
    Call(ctx, base, sub_8213D6D0, 0x829DFD80 + uint32_t(Short(voice + 12)) * 32, entry);  // lis -32098 - 680 + 40
    uint32_t result = Call(ctx, base, sub_820FAA18, kNone, entry, 2u);
    if (Load32(voice + 28) != 0)
    {
        Store32(voice + 32, sound);
        Store16(voice + 26, permutation);
        return result;
    }
    Store32(voice + 28, sound);
    Store16(voice + 24, permutation);
    StoreFloat(voice + 16, Real(0x8202251C));  // lis -32254 + 9500
    return result;
})

// saved_game_write_pending() -> none: sub_8213F958 on the game state's part (0x8274B8A0: +0x2AD00, +624) with a
// message, when it is ready (+0x2ADC9) and one is wanted (0x8274B794).
H3_REPLACE_INT(8213F858, saved_game_write_pending, {
    uint32_t state = Load32(0x8274B8A0), kind = Load32(0x8274B794);  // lis -32139 - 18280 + 8, - 18540
    if (Load8(0x8272F782) == 0 || Load8(state + 0x2ADC9) == 0 || kind == kNone)  // lis -32141 - 2174
        return ctx.r3.u32;
    GuestFrame frame(ctx, base, 16720);
    uint32_t message = frame.Address(16), header = frame.Address(0);
    Store32(message + 4, kind);
    Store32(message + 20, 0);
    Store32(message + 8472, 0);
    Store32(message + 16668, 0);
    Store32(message, 0x82000D30);  // lis -32256 + 3376
    Store32(message + 8, Load32(0x8274B798));
    Store32(message + 12, Load32(0x8274B79C));
    Store8(message + 16, Load8(0x8319A40C));  // lis -31974 - 23540
    Call(ctx, base, sub_8258E5C0, message + 24, 0u, 256u);
    Store32(header + 4, 0);
    Store32(header, state + 624);
    uint32_t result = Call(ctx, base, sub_8213F958, state + 0x2AD00, state + 624 != 0 ? header : 0u, message);
    Store8(0x8319A40C, 0);
    return result;
})

// user_request_start(r3 request {flags, +4, +8, +12 user}, r4 slot) -> r3: started for a signed-in user (0x831401E8:
// 2512 bytes) by its flags 0x40 and 0x20; by 0x80 sub_8247E968.
H3_REPLACE_INT(8208A590, user_request_start, {
    uint32_t request = ctx.r3.u32, slot = ctx.r4.u32, user = 0x831401E8 + Load32(request + 12) * 2512;  // lis -31980 + 488
    if (True(Call(ctx, base, sub_8208A4C8, user)) && !True(Call(ctx, base, sub_8208A698, user)) && (Load32(request) & 0x100) == 0)
    {
        uint32_t flags = Load32(request);
        Store32(request + 4, 0);
        Store32(request + 8, 0);
        if ((flags & 0x40) != 0)
            Call(ctx, base, sub_824A5158, slot, request);
        else
        {
            Call(ctx, base, sub_8208A6F0, request);
            if ((Load32(request) & 0x20) != 0)
                Call(ctx, base, sub_824A52A8, slot, request);
        }
    }
    uint32_t result = Call(ctx, base, sub_8208A4C8, user);
    if ((True(result) || (Load16(user) & 4) != 0) && (Load32(request) & 0x80) != 0)
        return Call(ctx, base, sub_8247E968, request);
    return result;
})

// actor_task_evaluate(r3 actor, r4 clump, r5 out s16, r6) -> r3: its clump's (TLS 148: 392 bytes) tasks (+36: 44 bytes,
// one or three) by the callbacks 0x824FCFB0, when new (u8 +1), and 0x824FD0E8.
H3_REPLACE_INT(820B70F0, actor_task_evaluate, {
    uint32_t actor = ctx.r3.u32, clump = ctx.r4.u32, out = ctx.r5.u32, context = ctx.r6.u32, result = actor;
    uint32_t tasks = TlsElement(ctx, 148, clump, 392) + 36, count = Load32(Actor(ctx, actor) + 24) == kNone ? 3 : 1;
    Store32(0x8289785C, out);  // lis -32119 + 30812
    Store16(out, 2);
    Store32(0x828974CC, context);  // lis -32119 + 29900
    for (uint32_t i = 0; i < count; ++i)
    {
        uint32_t flags = tasks + i * 44 + 1;
        if ((Load8(flags) & 1) != 0)
        {
            Call(ctx, base, sub_824FCD58, actor, 1u << i, 0x824FCFB0u, clump);  // lis -32176 - 12368
            Store8(flags, Load8(flags) & ~1u);
        }
        result = Call(ctx, base, sub_824FCD58, actor, 1u << i, 0x824FD0E8u, clump);  // lis -32176 - 12056
    }
    return result;
})

// object_rotate_nodes_between(r3 object, r4 to, r5 from) -> r3: its nodes' rotations (s16 +312, +308: bytes +310,
// +306) turned by the one between two directions, when they differ.
H3_REPLACE_INT(820E66F8, object_rotate_nodes_between, {
    ppc::FlushModeOff flushModeOff(ctx);
    uint32_t object = ctx.r3.u32, to = ctx.r4.u32, from = ctx.r5.u32, i = 0;
    const double least = Real(0x8202490C);  // lis -32254 + 18700
    while (i < 12 && std::fabs(Single(Real(to + i) - Real(from + i))) < least)
        i += 4;
    if (i == 12)
        return object;
    GuestFrame frame(ctx, base, 48);
    uint32_t rotation = frame.Address(0), data = Data(ctx, object);
    uint32_t result = Call(ctx, base, sub_820F82A8, rotation, from, to);
    uint32_t nodes = data + uint32_t(Short(data + 312));
    if (int32_t(uint32_t(Short(data + 310)) >> 5) > 0)
        result = Call(ctx, base, sub_820FE1F0, rotation, nodes, nodes);
    if (Load16(Data(ctx, object) + 312) == 0xFFFF)
        return result;
    nodes = data + uint32_t(Short(data + 308));
    if (int32_t(uint32_t(Short(data + 306)) >> 5) > 0)
        result = Call(ctx, base, sub_820FE1F0, rotation, nodes, nodes);
    return result;
})

// sound_play_impulse(r3 definition, r4 owner, r5 s16 marker, r6 point, r7 vector) -> r3: an impulse sound played: the one the
// owner has (sub_821FCE88), or a new one (sub_821FCB08).
H3_REPLACE_INT(820FD160, sound_play_impulse, {
    uint32_t sound = ctx.r3.u32, owner = ctx.r4.u32, marker = ctx.r5.u32, point = ctx.r6.u32, vector = ctx.r7.u32;
    GuestFrame frame(ctx, base, 112);
    uint32_t found = frame.Address(0), place = frame.Address(16);
    Store32(found, kNone);
    bool there = True(Call(ctx, base, sub_821FCBD8, sound, owner, found));
    uint32_t player = Load32(found);
    if (there || (player != kNone && Call(ctx, base, sub_82473B48, player, sound) != kNone))
        return Call(ctx, base, sub_821FCE88, player, sound, owner);
    Store8(place + 1, 0);
    Call(ctx, base, sub_821FCA20, owner, sound, marker, point, vector, place);
    uint32_t scale = True(Call(ctx, base, sub_821FC7D0, owner, sound)) ? 0x82035FCC : 0x82035FAC;  // lis -32253 + 24492, + 32
    return Call(ctx, base, sub_821FCB08, sound, owner, 1u, place, scale, 0u, kNone);
})

// object_start_overlay_animation(r3 state {.., +16 real, +20 animation, +22}, r4 object, r5, r6, r7, r8 again) -> r3: its overlay (the
// graph's id 226 by sub_8228E7A8), and sub_82353DB8 when it is in the object's.
H3_REPLACE_INT(820ED628, object_start_overlay_animation, {
    uint32_t state = ctx.r3.u32, object = ctx.r4.u32, nodes = ctx.r6.u32, channel = ctx.r7.u32, data = Data(ctx, object), result = state;
    uint32_t animations = data + uint32_t(Short(data + 336)), model = Tag(Load32(Tag(Load32(data)) + 64));
    uint32_t graph = Tag(Load32(model + 12));
    GuestFrame frame(ctx, base, 64);
    if (True(ctx.r8.u32))
    {
        result = Call(ctx, base, sub_8228E7A8, frame.Address(0), animations, 226u, 226u, 124u);
        Store16(state + 20, Load16(result));
        Store16(state + 22, Load16(result + 2));
    }
    if (Load16(state + 22) >= 0x8000)
        return result;
    result = Call(ctx, base, sub_820ED738, animations, channel, Load32(state + 20), 0u);
    if (!True(result))
        return result;
    ctx.f1.f64 = Real(state + 16);
    ctx.f2.f64 = Real(0x8202251C);  // lis -32254 + 8700 + 800
    ctx.f3.f64 = Real(0x820221FC);
    return Call(ctx, base, sub_82353DB8, object, graph, channel, 0u, 0u, 0u, nodes);
})

// object_get_aim_point(r3 object, r4 out) -> r3: where to aim at it, by its type (s8 +154): a unit's (sub_820ADF48), the
// marker 177's (+96), its body's center or its position (+32).
H3_REPLACE_INT(820B8070, object_get_aim_point, {
    uint32_t object = ctx.r3.u32, out = ctx.r4.u32, data = Data(ctx, object);
    uint32_t type = objects::ShiftBit(uint32_t(int32_t(objects::LoadS8(data + 154))));
    GuestFrame frame(ctx, base, 128);
    if ((type & 0x1003) != 0)
        return Call(ctx, base, sub_820ADF48, object, out);
    if ((type & 0x800) != 0)
    {
        uint32_t result = Call(ctx, base, sub_820FCF30, object, 177u, frame.Address(0), 1u, 0u);
        Copy(out, frame.Address(96), 12);
        return result;
    }
    if (Load32(data + 16) == kNone && Load32(data + 160) != kNone)
        return Call(ctx, base, sub_8209FCB8, object, out);
    Copy(out, data + 32, 12);
    return object;
})

// vertex_shader_set_transform(r3 {position, +12, +24, +36, +52 two stages of 24 bytes}) -> r3: its matrix four times over into the
// device's constants (sub_82139880 on 0x829E1608, sub_82139A40 on 0x827E3770).
H3_REPLACE_INT(82139768, vertex_shader_set_transform, {
    uint32_t source = ctx.r3.u32, result = 0;
    GuestFrame frame(ctx, base, 288);
    uint32_t matrix = frame.Address(16), four = frame.Address(64);
    Copy(matrix, source, 12);
    Copy(matrix + 12, source + 36, 12);
    Copy(matrix + 24, source + 12, 24);
    for (uint32_t i = 0; i < 4; ++i)
        Call(ctx, base, sub_8258E090, four + i * 48, matrix, 48u);
    Store32(frame.Address(0), 15);
    Call(ctx, base, sub_82139880, 0x829E1608u, four, 15u);  // lis -32098 + 5640
    uint32_t stages = Load32(source + 52);
    for (uint32_t i = 0; i < 2; ++i)
        result = Call(ctx, base, sub_82139A40, 0x827E3770u, i, stages + i * 24);  // lis -32130 + 14192
    return result;
})

// hs_thread_return(r3 thread, r4 value) -> r3: a script's finished expression (0x827EA8E0: 24 bytes): its value as its
// caller's type (sub_820ABA10) to where it goes; the frame before (s16 +50).
H3_REPLACE_INT(820AB8A0, hs_thread_return, {
    uint32_t handle = ctx.r3.u32, value = ctx.r4.u32, thread = TlsElement(ctx, 108, handle, 1316);
    uint32_t top = thread + uint32_t(Short(thread + 16)), node = Element(Load32(0x827EA8E0), Load32(top + 36), 24);  // lis -32129 - 22304
    int32_t function = Short(node + 2);
    uint32_t type = 4;
    if ((Load16(node + 6) & 2) == 0)
        type = Load16(Load32(0x8273E758 + uint32_t(function) * 4));  // lis -32140 - 6312
    else if (function != -1)
        type = Load16(Load32(Load32(0x827CFF08) + 1016) + uint32_t(function) * 52 + 34);  // lis -32131 - 248
    uint32_t place = Load32(thread + uint32_t(Short(top + 50)) + 44);
    uint32_t out = Call(ctx, base, sub_820AB6C8, thread, place, type, value), result = out;
    if (out != 0)
    {
        result = Call(ctx, base, sub_820ABA10, handle, type, uint32_t(Load16(node + 4)), value);
        Store32(out, result);
    }
    thread = TlsElement(ctx, 108, handle, 1316);
    Store16(thread + 16, Load16(thread + uint32_t(Short(thread + 16)) + 50));
    return result;
})

// biped_get_airborne_change(r3 unit, r4 out real) -> bool: what its fall time (sub_8236E968) adds in a tick (s16 TLS 188 + 4) between the
// definition's +916 and +912, for one in the air (flag 2 of +908 off).
H3_REPLACE_INT(8210B4E0, biped_get_airborne_change, {
    uint32_t object = ctx.r3.u32, out = ctx.r4.u32, definition = Tag(Load32(Data(ctx, object)));
    uint32_t same = Call(ctx, base, sub_8236E968, object);
    const double time = ctx.f1.f64;
    if ((Load32(definition + 908) & 2) != 0)
        return 0;
    if (!True(Call(ctx, base, sub_820E8F00, same)))
    {
        uint32_t data = Data(ctx, object);
        if (Load8(data + 1218) != 6 || (Load32(data + 1224) & 0x10) == 0)
            return 0;
    }
    ppc::FlushModeOff flushModeOff(ctx);
    if (time == Real(0x8202251C))  // lis -32254 + 9500
        return 0;
    double ticks = double(Short(objects::TlsSlot(ctx, 188) + 4)), range = Single(Real(definition + 912) - Real(definition + 916));
    StoreFloat(out, Single(Single(range * ticks) * time));
    return 1;
})

// user_slot_update_state(r3 slot {user, .., +8 state}) -> r3: its state on (sub_8208AD68, sub_824A3FC0), how many are
// busy (0x828C494C), and the request of 0x827C33F0.
H3_REPLACE_INT(8208AC48, user_slot_update_state, {
    uint32_t slot = ctx.r3.u32, user = 0x831401E8 + Load32(slot) * 2512, before = Load32(slot + 8);  // lis -31980 + 488
    uint32_t next = Call(ctx, base, sub_8208AD68, slot, user, before), result = next, current = Load32(slot + 8);
    if (current != next)
        result = Call(ctx, base, sub_824A3FC0, slot, user, current, next);
    uint32_t now = Load32(slot + 8);
    constexpr uint32_t kBusy = 0x828C494C, kRequest = 0x827C33F0;  // lis -32116 + 18764, lis -32132 + 13296
    if ((before == 0) != (now == 0))
        Store32(kBusy, Load32(kBusy) + (before == 0 ? 1u : kNone));
    if (Load16(kRequest + 6) == 4)
    {
        if (Load32(kRequest + 24) == 0)
            Call(ctx, base, sub_82494790, 0x83143B50u, 0x2008Cu, 0u, 0u, Load32(kRequest + 8), 0u, 1u);  // lis -31980 + 15184
        result = Call(ctx, base, sub_8220E4E8, kRequest);
        Store8(slot + 4, 1);
    }
    if (Load8(slot + 4) != 0 && Load32(slot + 4148) == 2 && Load32(slot + 16) == 2)
    {
        Store32(slot + 4148, 0);
        Store32(slot + 16, 0);
        Store8(slot + 4, 0);
    }
    return result;
})

// constraint_update_points(r3 grab {.., +44 object, +48 other or none, +124, +136, +148 points, +176 s16}, r4, r5 marker, r6 the
// other's) -> r3: its point in both bodies' spaces, or the marker's position.
H3_REPLACE_INT(82115880, constraint_update_points, {
    uint32_t grab = ctx.r3.u32, marker = ctx.r5.u32, other = ctx.r6.u32;
    GuestFrame frame(ctx, base, 176);
    uint32_t matrix = frame.Address(0), inverse = frame.Address(64);
    uint32_t result = Call(ctx, base, sub_820EFBE8, HavokBody(Data(ctx, Load32(grab + 44))), marker, matrix);
    if (Load16(grab + 176) != 0xFFFF)
    {
        Copy(grab + 124, matrix + 40, 12);
        return result;
    }
    Call(ctx, base, sub_820F25A0, matrix, inverse);
    result = Call(ctx, base, sub_820ADE58, inverse, grab + 124, grab + 136);
    uint32_t second = Load32(grab + 48);
    if (second == kNone)
        return result;
    Call(ctx, base, sub_820EFBE8, HavokBody(Data(ctx, second)), other, matrix);
    Call(ctx, base, sub_820F25A0, matrix, inverse);
    return Call(ctx, base, sub_820ADE58, inverse, grab + 124, grab + 148);
})

// object_get_center_of_mass(r3 object, r4 out) -> out: the center of the body (sub_8209FDE0, s8 +12 of its havok component) of the object
// it is on at the end (+16), or that one's position (+32).
H3_REPLACE_INT(8209FCB8, object_get_center_of_mass, {
    uint32_t object = ctx.r3.u32, out = ctx.r4.u32, root = object;
    for (uint32_t next = object; next != kNone; next = Load32(Data(ctx, next) + 16))
        root = next;
    uint32_t data = Data(ctx, root);
    if (Load32(data + 160) != kNone && True(Call(ctx, base, sub_82320948)))
    {
        uint32_t body = HavokBody(data);
        int32_t part = objects::LoadS8(body + 12);
        if (part >= 0 && part < int32_t(Load32(body + 36)))
        {
            Call(ctx, base, sub_8209FDE0, body, uint32_t(part), out);
            return out;
        }
    }
    Copy(out, Data(ctx, root) + 32, 12);
    return out;
})

// sound_cache_entry_lock(r3 id) -> its entry (0x827E364C: 28 bytes), or none: made when there is none (sub_820AAE70) and one more
// held (u8 +2, the count over its two low bits), for the cache that is on (0x827D1F10).
H3_REPLACE_INT(82129F90, sound_cache_entry_lock, {
    uint32_t id = ctx.r3.u32, cache = Load32(0x827D1F10);  // lis -32131 + 7952
    if (Load8(cache + 152) == 0 || Load8(cache + 153) == 0 || Load8(cache + 154) == 0 || id == kNone)
        return kNone;
    uint32_t handle = Call(ctx, base, sub_821F7968, id);
    if (handle == kNone)
        handle = Call(ctx, base, sub_820AAE70, Load32(0x827E364C));  // lis -32130 + 13900
    if (handle == kNone)
        return kNone;
    uint32_t entry = Element(Load32(0x827E364C), handle, 28), state = (Load8(entry + 2) + 4) & 0xFF;
    Store8(entry + 2, state);
    if ((state & 0xFC) != 4)
        return handle;
    uint32_t flags = Load8(cache + 160), time = Call(ctx, base, sub_821F6C58);
    Store32(entry + 4, id);
    Store32(entry + 8, time);
    Store8(entry + 2, (Load8(entry + 2) & ~2u) | ((~flags << 1) & 2));
    Store8(entry + 3, 1);
    for (uint32_t i = 12; i < 28; i += 4)
        Store32(entry + i, 0);
    return handle;
})

// breakable_surfaces_flush() -> r3: the TLS 584 array's: those in an active bsp (s8 +36, 0x828A1ECC) placed (sub_8225A7D0) and
// deleted; with over 96 left the oldest (+4) too.
H3_REPLACE_INT(820D5EF8, breakable_surfaces_flush, {
    GuestFrame frame(ctx, base, 96);
    uint32_t iterator = frame.Address(4), oldest = kNone, item;
    int32_t least = 0x7FFFFFFF;
    Store32(iterator + 8, kNone);
    Store32(iterator + 4, kNone);
    Store32(iterator, objects::TlsSlot(ctx, 584));
    while ((item = Call(ctx, base, sub_82084740, iterator)) != 0)
    {
        uint32_t index = uint32_t(int32_t(objects::LoadS8(item + 36)));
        if ((objects::ShiftBit(index) & Load32(0x828A1ECC)) == 0)  // lis -32118 + 7884
        {
            int32_t time = int32_t(Load32(item + 4));
            if (time < least)
            {
                oldest = Load32(iterator + 4);
                least = time;
            }
            continue;
        }
        uint32_t bsp = Load32(Load32(0x827CFF08) + 24) + index * 108;  // lis -32131 - 248
        uint32_t definition = bsp != 0 && Load32(bsp + 12) != kNone ? Tag(Load32(bsp + 12)) : 0;
        if (int32_t(Load8(item + 37)) < int32_t(Load32(definition + 180)))
            Call(ctx, base, sub_8225A7D0, Load32(item + 32), item + 8);
        Call(ctx, base, sub_82085528, objects::TlsSlot(ctx, 584), Load32(iterator + 4));
    }
    if (oldest == kNone)
        return 0;
    uint32_t array = objects::TlsSlot(ctx, 584);
    if (int32_t(Load32(array + 60)) <= 96)
        return array;
    return Call(ctx, base, sub_82085528, array, oldest);
})

// sound_play_three_at_point(r3 {three sounds}, r4 point, r6 direction, r7 {owner}, r8, f1 scale) -> bool: each played from a step along it
// (sub_820F83A8, or sub_821FCD08 for a player's).
H3_REPLACE_INT(82122958, sound_play_three_at_point, {
    uint32_t sounds = ctx.r3.u32, point = ctx.r4.u32, hidden = ctx.r5.u32, direction = ctx.r6.u32, owner = ctx.r7.u32, player = ctx.r8.u32, played = 0;
    const double scale = ctx.f1.f64, step = Real(0x820334A8);  // lis -32253 + 13480
    GuestFrame frame(ctx, base, 144);
    uint32_t found = frame.Address(0), place = frame.Address(32);
    {
        ppc::FlushModeOff flushModeOff(ctx);
        for (uint32_t i = 0; i < 12; i += 4)
            StoreFloat(place + i, Single(Real(direction + i) * step + Real(point + i)));
    }
    Call(ctx, base, sub_820F8248, place, direction, hidden, 0u);
    Store32(place + 40, Load32(owner));
    Copy(place + 28, 0x8203AA90, 12);  // lis -32253 + 13480 + 30184
    for (uint32_t i = 0; i < 3; ++i)
    {
        uint32_t sound = Load32(sounds + i * 4);
        if (sound == kNone)
            continue;
        Store32(found, kNone);
        bool world = True(Call(ctx, base, sub_821FCBD8, player, sound, found));
        ctx.f1.f64 = scale;
        if (world)
            Call(ctx, base, sub_820F83A8, sound, place);
        else
            Call(ctx, base, sub_821FCD08, Load32(found), player, sound, 0u, place);
        played = 1;
    }
    return played;
})

// object_set_function_slot(r3 object, r4 slot, r5 bits, r6 s16 flags, r7 tag, r8) -> r3: the slot (28 bytes, s16 +354); those that have
// one of the flags (+24) end first (sub_820DD8D8).
H3_REPLACE_INT(820DD7A8, object_set_function_slot, {
    uint32_t object = ctx.r3.u32, index = ctx.r4.u32, bits = ctx.r5.u32, flags = ctx.r6.u32, datum = ctx.r7.u32, value = ctx.r8.u32;
    uint32_t data = Data(ctx, object), slots = data + uint32_t(Short(data + 354)), owner = data + uint32_t(Short(data + 358));
    for (uint32_t i = 0; i < 4; ++i)
    {
        uint32_t slot = slots + i * 28;
        if (Load32(slot) != kNone && Load32(slot + 8) != kNone && Load8(slot + 26) != 0 && (Load16(slot + 24) & flags) != 0)
            Call(ctx, base, sub_820DD8D8, object, slot, (bits & (1u << i)) == 0 ? 1u : 0u);
    }
    uint32_t slot = slots + index * 28, on = Load32(owner);
    Store32(slot, datum);
    Store32(slot + 4, value);
    Store32(slot + 8, on);
    Store8(slot + 26, 1);
    Store16(slot + 24, flags);
    Store8(slot + 12, 0);
    if (datum == kNone || on == kNone)
        Store8(slot + 26, 0);
    return slot;
})
