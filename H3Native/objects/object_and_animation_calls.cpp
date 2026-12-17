// Animations, loading, sessions' reports and effects' places
// (docs/ROADMAP.md 6.4; addresses 8221-8255). Plain H3_REPLACE_INT (replace.h)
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
PPC_EXTERN_FUNC(sub_82084740);
PPC_EXTERN_FUNC(sub_82085528);
PPC_EXTERN_FUNC(sub_8209C9F8);
PPC_EXTERN_FUNC(sub_8209D1A0);
PPC_EXTERN_FUNC(sub_8209F748);
PPC_EXTERN_FUNC(sub_820ADCF0);
PPC_EXTERN_FUNC(sub_820B17B8);
PPC_EXTERN_FUNC(sub_820D1C58);
PPC_EXTERN_FUNC(sub_820D4F60);
PPC_EXTERN_FUNC(sub_820D5040);
PPC_EXTERN_FUNC(sub_820ED738);
PPC_EXTERN_FUNC(sub_821009F0);
PPC_EXTERN_FUNC(sub_82115A00);
PPC_EXTERN_FUNC(sub_82120380);
PPC_EXTERN_FUNC(sub_82120400);
PPC_EXTERN_FUNC(sub_82137AA8);
PPC_EXTERN_FUNC(sub_82137BD8);
PPC_EXTERN_FUNC(sub_821394C0);
PPC_EXTERN_FUNC(sub_821460C0);
PPC_EXTERN_FUNC(sub_82149720);
PPC_EXTERN_FUNC(sub_8214BC18);
PPC_EXTERN_FUNC(sub_8214BCF0);
PPC_EXTERN_FUNC(sub_8215A898);
PPC_EXTERN_FUNC(sub_821820C8);
PPC_EXTERN_FUNC(sub_822360E0);
PPC_EXTERN_FUNC(sub_8223AF38);
PPC_EXTERN_FUNC(sub_8223AFA0);
PPC_EXTERN_FUNC(sub_8223B178);
PPC_EXTERN_FUNC(sub_822861E8);
PPC_EXTERN_FUNC(sub_822862B8);
PPC_EXTERN_FUNC(sub_82286358);
PPC_EXTERN_FUNC(sub_8228E7A8);
PPC_EXTERN_FUNC(sub_822AB988);
PPC_EXTERN_FUNC(sub_822ABF40);
PPC_EXTERN_FUNC(sub_822AD008);
PPC_EXTERN_FUNC(sub_822FBD90);
PPC_EXTERN_FUNC(sub_822FFEC8);
PPC_EXTERN_FUNC(sub_82353DB8);
PPC_EXTERN_FUNC(sub_8235E4A8);
PPC_EXTERN_FUNC(sub_82361F60);
PPC_EXTERN_FUNC(sub_8237E6A8);
PPC_EXTERN_FUNC(sub_823A1600);
PPC_EXTERN_FUNC(sub_823B53B8);
PPC_EXTERN_FUNC(sub_823B5BF0);
PPC_EXTERN_FUNC(sub_8246BD20);
PPC_EXTERN_FUNC(sub_8246C9D0);
PPC_EXTERN_FUNC(sub_82473B48);
PPC_EXTERN_FUNC(sub_8251E6D0);
PPC_EXTERN_FUNC(sub_8251F900);
PPC_EXTERN_FUNC(sub_82557508);
PPC_EXTERN_FUNC(sub_825575D8);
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

    // A unit's animation (s16 +336) of the name 124 for its seat, its graph
    // and index kept at +known of the state: played (sub_82353DB8) from the
    // frame at +time.
    uint32_t PlaySeatAnimation(PPCContext& ctx, uint8_t* base, h3::native::GuestFunction choose, h3::native::GuestFunction start, h3::native::GuestFunction play,
                               uint32_t known, uint32_t time)
    {
        uint32_t state = ctx.r3.u32, unit = ctx.r4.u32, events = ctx.r6.u32, channel = ctx.r7.u32;
        bool find = True(ctx.r8.u32);
        uint32_t data = Data(ctx, unit), animations = data + uint32_t(Short(data + 336));
        uint32_t model = objects::RawTagAddress(Load32(objects::RawTagAddress(Load32(data)) + 64)), nodes = objects::RawTagAddress(Load32(model + 12));
        GuestFrame frame(ctx, base, 64);
        uint32_t result = state;
        if (find)
        {
            result = Call(ctx, base, choose, frame.Address(0), animations, 226u, 226u, 124u);
            Store16(state + known, Load16(result));
            Store16(state + known + 2, Load16(result + 2));
        }
        if (Load16(state + known + 2) >= 0x8000)
            return result;
        result = Call(ctx, base, start, animations, channel, Load32(state + known), 0u);
        if (!True(result))
            return result;
        ctx.f1.f64 = Real(state + time);
        ctx.f2.f64 = Real(0x8202251C);  // lis -32254 + 8700 + 800
        ctx.f3.f64 = Real(0x820221FC);
        return Call(ctx, base, play, unit, nodes, channel, 0u, 0u, 0u, events);
    }
}

// effect_list_sort() -> r3: the list (TLS 316: +4) of all in the array of TLS 260 (180
// bytes), sorted (0x82249090), each with its place (u8 +3).
H3_REPLACE_INT(82248F88, effect_list_sort, {
    GuestFrame frame(ctx, base, 80);
    uint32_t iterator = frame.Address(4);
    Store32(iterator + 8, kNone);
    Store32(iterator + 4, kNone);
    Store32(iterator, objects::TlsSlot(ctx, 260));
    uint32_t sorted = objects::TlsSlot(ctx, 316), list = sorted + 4, count = 0;
    uint32_t result = Call(ctx, base, sub_82084740, iterator);
    while (result != 0)
    {
        Store32(list + count++ * 4, Load32(iterator + 4));
        result = Call(ctx, base, sub_82084740, iterator);
    }
    if (count > 1)
        result = Call(ctx, base, sub_82115A00, list, count, 0x82249090u, 0u);  // lis -32219 - 28528
    for (uint32_t i = 0; i < count; ++i)
        Store8(TlsElement(ctx, 260, Load32(list + i * 4), 180) + 3, i);
    Store32(sorted, count - 1);
    return result;
})

// object_choose_permutations(r3 object, r4 model tag, r5 user, r6 {s16 level}, r8, r9 out count, r10)
// -> bool: its regions' permutations for the level (sub_822FFEC8).
H3_REPLACE_INT(822FFDC0, object_choose_permutations, {
    uint32_t object = ctx.r3.u32, model = ctx.r4.u32, user = ctx.r5.u32, level = ctx.r6.u32, a = ctx.r8.u32, count = ctx.r9.u32, b = ctx.r10.u32;
    uint32_t definition = objects::RawTagAddress(model), known = 0;
    GuestFrame frame(ctx, base, 96);
    uint32_t list = frame.Address(0);
    Call(ctx, base, sub_8209F748, object, count, list, frame.Address(4), 0u);
    if (Short(level) == 0)
        Store32(count, 1);
    uint32_t cache = Call(ctx, base, sub_82149720, object);
    if (cache != kNone)
        known = TlsElement(ctx, 272, cache, 1228) + 1161;
    Call(ctx, base, sub_822FFEC8, model, Load32(count), Load32(list), known, uint32_t(Short(level)), 1u, a, b);
    uint32_t chosen = Load16(level);
    if (user <= 3)
        Store8(Call(ctx, base, sub_8215A898, object), chosen);
    return int32_t(Load32(definition + 104)) > 0 ? 1u : 0u;
})

// unit_holster_weapon(r3 unit, r4 u8 play) -> bool: it puts its weapon away (sub_8237E6A8;
// u8 +606 NONE), unless its character (flag 64) never does.
H3_REPLACE_INT(8237E9A8, unit_holster_weapon, {
    uint32_t unit = ctx.r3.u32, play = ctx.r4.u32, actor = Load32(Data(ctx, unit) + 364);
    if (actor != kNone)
    {
        uint32_t character = Call(ctx, base, sub_820ADCF0, Load32(Actor(ctx, actor) + 92));
        if (character != 0 && (Load32(character) & 0x40) != 0)
            return 0;
    }
    if (!True(Call(ctx, base, sub_8237E6A8, unit, kNone, 1u, 0u, 0u, 1u)))
        return 0;
    Store8(Data(ctx, unit) + 606, kNone);
    if (True(play))
        Call(ctx, base, sub_82361F60, unit, 135u, 0u, 1u);
    return 1;
})

// network_session_report_frame_rate() -> r3: once a second the host tells its session (sub_823B5BF0) how well
// it runs (sub_823B53B8).
H3_REPLACE_INT(823B5630, network_session_report_frame_rate, {
    constexpr uint32_t kLast = 0x8319A488;  // lis -31974 - 23416
    uint32_t last = Load32(kLast), now = ClockNow(ctx, base, sub_82080608);
    if (int32_t(now - last) < 1000)
        return now;
    uint32_t session = EstablishedSession();
    if (session != 0 && True(Call(ctx, base, sub_823A1600, session)))
    {
        GuestFrame frame(ctx, base, 48);
        Store32(frame.Address(0), Call(ctx, base, sub_823B53B8));
        Call(ctx, base, sub_823B5BF0, session + 0x6780C, frame.Address(0));
    }
    now = ClockNow(ctx, base, sub_82080608);
    Store32(kLast, now);
    return now;
})

// actor_clump_delete_prop(r3 clump, r4 prop) -> r3: the prop's references (TLS 104: next +44)
// unlinked and deleted, then it out of the clump's list (+28; TLS 144).
H3_REPLACE_INT(82557400, actor_clump_delete_prop, {
    uint32_t clump = ctx.r3.u32, prop = ctx.r4.u32;
    for (uint32_t handle = Load32(TlsElement(ctx, 144, prop, 196) + 32); handle != kNone;)
    {
        uint32_t reference = TlsElement(ctx, 104, handle, 60), next = Load32(reference + 44);
        Call(ctx, base, sub_82557508, reference);
        Call(ctx, base, sub_825575D8, reference);
        uint32_t state = Load32(reference + 20);
        if (state != kNone)
            Call(ctx, base, sub_82085528, objects::TlsSlot(ctx, 360), state);
        Call(ctx, base, sub_82085528, objects::TlsSlot(ctx, 104), handle);
        handle = next;
    }
    for (uint32_t link = clump + 28; Load32(link) != kNone;)
    {
        uint32_t element = TlsElement(ctx, 144, Load32(link), 196);
        if ((Load32(link) & 0xFFFF) == (prop & 0xFFFF))
        {
            Store32(link, Load32(element + 28));
            break;
        }
        link = element + 28;
    }
    return Call(ctx, base, sub_82085528, objects::TlsSlot(ctx, 144), prop);
})

// heap_allocate(r3 heap {.., +40 size, +48 first, +52 last, u8 +61 fast, u8 +63 guarded},
// r4 size) -> the block: a free one, before the last one, or sub_822862B8's.
H3_REPLACE_INT(82286430, heap_allocate, {
    uint32_t heap = ctx.r3.u32, size = ctx.r4.u32;
    if (Load8(heap + 61) != 0)
    {
        uint32_t block = Call(ctx, base, sub_82286358, heap, size);
        if (block != 0)
            return block;
        uint32_t last = Load32(heap + 52), first = Load32(heap + 48), start = first != 0 ? heap + first : 0u;
        uint32_t end = last != 0 ? heap + last - (Load8(heap + 63) != 0 ? 16 : 0) : Load32(heap + 40) + start;
        if (start + size <= end)
        {
            block = Call(ctx, base, sub_822861E8, heap, start, size, 0u, 0u, last != 0 ? heap + last : 0u, 0u);
            if (block != 0)
                return block;
        }
    }
    return Call(ctx, base, sub_822862B8, heap, size, 0u, 0u);
})

// animation_channel_play(r3 channel, r4 events, r6 frames forward, r7 frames back, r8, r9, r10,
// f1 step, a stack argument) -> r3: sub_822FBD90 either way.
H3_REPLACE_INT(822FDB00, animation_channel_play, {
    ppc::FlushModeOff flushModeOff(ctx);
    uint32_t channel = ctx.r3.u32, events = ctx.r4.u32, forward = ctx.r6.u32, back = ctx.r7.u32, a = ctx.r8.u32, b = ctx.r9.u32, c = ctx.r10.u32;
    uint32_t out = Load32(ctx.r1.u32 + 92);
    double step = ctx.f1.f64, none = Real(0x8202251C);  // lis -32254 + 9500
    if (Load8(channel + 17) == 0 || Load32(channel) == kNone || Load16(channel + 10) >= 0x8000)
        return channel;
    uint32_t frames = forward;
    if (!(step > Real(0x8202490C)))  // the same + 9200
    {
        if (!(step < Real(0x8273A1C4)))  // lis -32140 - 24124
            return channel;
        step = ppc::Neg(step);
        if (!(step > none))
            step = none;
        frames = back;
    }
    GuestFrame frame(ctx, base, 48);
    Store8(frame.Address(23), 0);  // stack arguments
    Store32(frame.Address(4), 0);
    Store32(frame.Address(12), out);
    ctx.f1.f64 = Single(double(int32_t(frames)));
    ctx.f2.f64 = step;
    return Call(ctx, base, sub_822FBD90, channel, Load32(channel + 8), events, events, frames, a, b, c);
})

// unit_seat_animation_play(r3 state {s16 graph, s16 index, .., +12 frame}, r4 unit, r6 events, r7
// channel, r8 u8 on) -> r3: the seat's animation 124 (PlaySeatAnimation).
H3_REPLACE_INT(82373A70, unit_seat_animation_play, {
    return PlaySeatAnimation(ctx, base, sub_8228E7A8, sub_820ED738, sub_82353DB8, 0, 12);
})

// unit_seat_animation_play2(r3 state {.., +24 frame, s16 +28 graph, s16 +30 index}, r4 unit, r6
// events, r7 channel, r8 u8 on) -> r3: the same for the vehicles'.
H3_REPLACE_INT(82372388, unit_seat_animation_play2, {
    return PlaySeatAnimation(ctx, base, sub_8228E7A8, sub_820ED738, sub_82353DB8, 28, 24);
})

// effect_location_get_matrix(r3 system, r4 location {.., u16 +2 marker, +12 matrix}, r5 out, r6 u8
// first person) -> its matrix: by its marker's (in r5), or as it is.
H3_REPLACE_INT(82236150, effect_location_get_matrix, {
    uint32_t system = ctx.r3.u32, location = ctx.r4.u32, out = ctx.r5.u32, marker = Load16(location + 2), object = Load32(system + 48);
    if (marker == 0xFFFF || object == kNone)
        return location + 12;
    GuestFrame frame(ctx, base, 80);
    uint32_t matrix = frame.Address(0);
    if (True(ctx.r6.u32) && (marker & 0x8000) != 0 && Load8(system + 66) != 0)
    {
        uint32_t user = uint32_t(int32_t(int8_t(Load8(system + 67))));
        uint32_t weapon = Call(ctx, base, sub_82473B48, user, object);
        uint32_t nodes = objects::TlsSlot(ctx, 728) + user * 9264 + weapon * 4540 + 1188;
        Call(ctx, base, sub_8258E090, matrix, nodes + (marker & 0x7FFF) * 52, 52u);
    }
    else
        Call(ctx, base, sub_8223AFA0, system, marker, matrix);
    Call(ctx, base, sub_8209D1A0, matrix, location + 12, out);
    return out;
})

// ai_reference_get_object_list(r3 ai reference) -> a new object list (sub_82120380) of its actors' units
// (+20) and their vehicles (+24, TLS 292; with what rides in them), or NONE.
H3_REPLACE_INT(825065E0, ai_reference_get_object_list, {
    uint32_t reference = ctx.r3.u32;
    if (reference == kNone)
        return kNone;
    uint32_t list = Call(ctx, base, sub_82120380);
    if (list == kNone)
        return kNone;
    GuestFrame frame(ctx, base, 96);
    uint32_t iterator = frame.Address(0);
    Call(ctx, base, sub_820D4F60, reference, iterator);
    for (uint32_t actor = Call(ctx, base, sub_820D5040, iterator); actor != 0; actor = Call(ctx, base, sub_820D5040, iterator))
    {
        if (Load32(actor + 20) != kNone)
            Call(ctx, base, sub_82120400, list, Load32(actor + 20));
        if (Load32(actor + 24) == kNone)
            continue;
        for (uint32_t object = Load32(TlsElement(ctx, 292, Load32(actor + 24), 52) + 24); object != kNone;)
        {
            uint32_t data = Data(ctx, object), next = kNone;
            if (Load32(data + 368) == 0)
            {
                uint32_t part = data + uint32_t(Short(data + 374));
                if (part != 0)
                    next = Load32(part + 12);
            }
            Call(ctx, base, sub_82120400, list, object);
            object = next;
        }
    }
    return list;
})

// actor_has_line_of_sight(r3 actor, r4 other, r5 clusters in view or 0, r6, r7, r8 {.., u16 +2}) ->
// bool: the actor (u8 +9, cluster +880) in view has a line to it.
H3_REPLACE_INT(8251BB48, actor_has_line_of_sight, {
    uint32_t handle = ctx.r3.u32, other = ctx.r4.u32, clusters = ctx.r5.u32, from = ctx.r6.u32, a = ctx.r7.u32, b = ctx.r8.u32;
    uint32_t actor = Actor(ctx, handle);
    if (handle == other || Load8(actor + 9) == 0 || Load8(actor + 880) == 255)
        return 0;
    if (clusters != 0)
    {
        uint32_t cluster = Load8(actor + 881), word = clusters + uint32_t(int32_t(int8_t(Load8(actor + 880))) * 8 + int32_t(cluster >> 5)) * 4;
        if ((Load32(word) & (1u << (cluster & 31))) == 0)
            return 0;
    }
    GuestFrame frame(ctx, base, 128);
    uint32_t to = frame.Address(16);
    if (!True(Call(ctx, base, sub_820D1C58, handle, from, to)))
        return 0;
    ctx.f1.f64 = Real(0x820221FC);  // lis -32254 + 8700
    return int16_t(Call(ctx, base, sub_820B17B8, handle, to, from, a, uint32_t(Load16(b + 2)), 0u, 0u)) >= 1 ? 1u : 0u;
})

// user_get_experience(r3 user, r4 out 20 bytes) -> bool: its progress, from its squad player
// (+116, +124, +136 and +148, +248) while its save (2336 bytes) is in.
H3_REPLACE_INT(82211560, user_get_experience, {
    uint32_t user = ctx.r3.u32, out = ctx.r4.u32, player = 0;
    bool known = false;
    if (user != kNone)
    {
        uint32_t index = Call(ctx, base, sub_8246BD20, user);
        player = index != kNone ? Call(ctx, base, sub_8246C9D0, index) : 0u;
        if (player != 0 && Load8(player + 240) != 0)
        {
            uint32_t controller = uint32_t(Short(0x831401EA + user * 2512)), save = 0x83090D60 + controller * 2336;  // lis -31980 + 490; lis -31991 + 3424
            known = controller <= 3 && Load8(save) != 0 && Load32(save + 2328) == 2;
        }
    }
    if (!known)
    {
        Store32(out, 0);
        Store32(out + 4, 0);
        Store32(out + 12, 0);
        Store32(out + 16, 0);
        Store32(out + 8, kNone);
        return 0;
    }
    if (out != 0)
    {
        const uint32_t values[] = {Load32(player + 248), Load32(player + 252), Load32(player + 124), Load32(player + 148) + Load32(player + 136), Load32(player + 116)};
        for (uint32_t i = 0; i < 5; ++i)
            Store32(out + i * 4, values[i]);
    }
    return 1;
})

// unit_get_function_value(r3 unit, r4 function name, r5, r6 out, r7 out u8 on, r8) -> bool: its
// function: 845 (sub_8235E4A8, 0 to 1), or its weapon's (s8 +602, +608).
H3_REPLACE_INT(8235E390, unit_get_function_value, {
    ppc::FlushModeOff flushModeOff(ctx);
    uint32_t unit = ctx.r3.u32, name = ctx.r4.u32, a = ctx.r5.u32, out = ctx.r6.u32, on = ctx.r7.u32, b = ctx.r8.u32;
    double none = Real(0x8202251C);  // lis -32254 + 8700 + 800
    ctx.f1.f64 = none;
    if (name == 845)
    {
        Call(ctx, base, sub_8235E4A8, unit);
        double value = ctx.f1.f64, one = Real(0x820221FC);
        if (!(value > none))
            value = none;
        else if (value >= one)
            value = one;
        StoreFloat(out, value);
        Store8(on, value > none ? 1 : 0);
        return 1;
    }
    uint32_t data = Data(ctx, unit);
    int32_t held = int8_t(Load8(data + 602));
    uint32_t weapon = held != -1 ? Load32(data + uint32_t(held + 152) * 4) : kNone;
    return weapon != kNone ? Call(ctx, base, sub_821009F0, weapon, name, a, out, on, b) : 0u;
})

// unit_is_elite_player(r3 unit) -> bool: a player's, a friend's, with the same model as the
// scenario's second starting profile's (globals 0x827CF604: +360, +128).
H3_REPLACE_INT(82491908, unit_is_elite_player, {
    uint32_t data = Data(ctx, ctx.r3.u32);
    if (Load32(data + 380) != kNone || Load32(data + 364) == kNone || True(Call(ctx, base, sub_8209C9F8, Load32(data + 376), 1u)))
        return 0;
    uint32_t globals = Load32(0x827CF604);  // lis -32131 - 2556
    if (globals == 0 || int32_t(Load32(globals + 356)) <= 1)
        return 0;
    uint32_t unit = Load32(Load32(globals + 360) + 128);
    if (unit == kNone)
        return 0;
    uint32_t theirs = Load32(objects::RawTagAddress(unit) + 64), own = Load32(objects::RawTagAddress(Load32(data)) + 64);
    if (theirs == kNone || own == kNone)
        return 0;
    return Load32(objects::RawTagAddress(own) + 12) == Load32(objects::RawTagAddress(theirs) + 12) ? 1u : 0u;
})

// actor_repeat_line(r3 actor, r4 {.., s16 +36 ticks, u16 +38 line}) -> 1: the line when its
// time is over (sub_8251E6D0), and a new one of some random seconds.
H3_REPLACE_INT(82547EA8, actor_repeat_line, {
    ppc::FlushModeOff flushModeOff(ctx);
    uint32_t state = ctx.r4.u32, line = Load16(state + 38);
    int32_t ticks = Short(state + 36);
    if (line == 0xFFFF || ticks <= 0)
        return 1;
    Store16(state + 36, uint32_t(ticks - 1));
    if (ticks != 1)
        return 1;
    Call(ctx, base, sub_8251E6D0, ctx.r3.u32, line);
    uint32_t seeds = objects::TlsSlot(ctx, 700), seed = Load32(seeds) * 0x19660D + 0x3C6EF35F;
    Store32(seeds, seed);
    double rate = Single(double(Short(objects::TlsSlot(ctx, 188) + 4)));
    double share = Single(double(seed >> 16) * Real(0x82000B34) + Real(0x820221FC));  // lis -32256 + 2868; lis -32254 + 11712 - 3012
    double seconds = Single(share * Real(0x8202A1A4));                              // the same + 29668
    Store16(state + 36, uint32_t(ppc::Fctiwz(Single(seconds * rate + Real(0x82022DC0)))));
    return 1;
})

// particle_message_start_system(r3 message {.., +4 system, +8 tag, u8 +16, s16 +18, +32, +40 values,
// +52, +56 index}) -> r3: the decal or light it starts (0x82745CD0: last).
H3_REPLACE_INT(82237650, particle_message_start_system, {
    uint32_t message = ctx.r3.u32, stage = Load8(message + 16), owner = Load32(message + 4);
    uint32_t definition = Load32(objects::RawTagAddress(Load32(message + 8)) + 48) + stage * 68;
    uint32_t entry = Load32(definition + 36) + Load32(message + 56) * 96;
    if (!True(Call(ctx, base, sub_8223B178, owner)))
        owner = kNone;
    uint32_t started = Call(ctx, base, sub_821460C0, uint32_t(Load8(entry + 10)), Load32(entry + 28), owner, stage, uint32_t(Load16(message + 18)),
                            Load32(message + 8), uint32_t(Load8(entry + 11)));
    Store32(0x82745CD0, started);  // lis -32140 + 23760
    if (started != kNone)
    {
        uint32_t element = TlsElement(ctx, 400, started, 44);
        Store32(element + 12, Load32(message + 56));
        StoreFloat(element + 32, Real(message + 40));
        StoreFloat(element + 36, Real(message + 44));
        Store8(element + 27, Load32(message + 52));
    }
    return started;
})

// contrail_update_profiles(r3 trail {.., +8 profile, +16 location}) -> r3: sub_821820C8 with the
// state of its system (TLS 400) and location (TLS 500).
H3_REPLACE_INT(822B6760, contrail_update_profiles, {
    uint32_t trail = ctx.r3.u32, location = TlsElement(ctx, 500, Load32(trail + 16), 44);
    GuestFrame frame(ctx, base, 80);
    uint32_t state = frame.Address(0);
    StoreFloat(state + 48, Real(0x8202251C));  // lis -32254 + 9500
    Store32(state, 0);
    Store32(state + 4, 0);
    Store32(state + 8, 0);
    Store32(state + 52, 512);
    Store32(state + 56, Load32(0x828C4428));  // lis -32116 + 17448
    Call(ctx, base, sub_8214BC18, state, TlsElement(ctx, 400, Load32(location + 8), 44));
    if (location != Load32(state + 4))
    {
        Store32(state + 4, location);
        Call(ctx, base, sub_8214BCF0, state, 0u);
    }
    if (trail != Load32(state + 8))
    {
        Store32(state + 8, trail);
        Store32(state + 52, Load32(state + 52) & ~0x30u);
        Call(ctx, base, sub_8214BCF0, state, 48u);
    }
    uint32_t profile = Load32(objects::TlsSlot(ctx, 484) + 68) + ((Load32(trail + 8) << 4) & 0x000FFFF0);
    return Call(ctx, base, sub_821820C8, profile, state);
})

// render_nodes_copy(r3, r4 model tag, r5, r6 matrix or 0, r7 count, r8 nodes, r9 map or 0,
// r10 out {r4, r3, r5, 64 matrices}) -> r3: the nodes, by the matrix.
H3_REPLACE_INT(82477868, render_nodes_copy, {
    uint32_t model = ctx.r4.u32, matrix = ctx.r6.u32, count = ctx.r7.u32, nodes = ctx.r8.u32, map = ctx.r9.u32, out = ctx.r10.u32, result = ctx.r3.u32;
    Store32(out + 4, result);
    Store32(out, model);
    Store32(out + 8, ctx.r5.u32);
    out += 12;
    if (map != 0)
    {
        int32_t total = int32_t(Load32(objects::RawTagAddress(model) + 48));
        for (int32_t i = 0; i < total && i < 64; ++i, out += 52)
        {
            uint32_t node = Load32(map + uint32_t(i) * 4);
            if (node == kNone)
                continue;
            result = matrix != 0 ? Call(ctx, base, sub_8209D1A0, matrix, nodes + node * 52, out) : Call(ctx, base, sub_8258E090, out, nodes + node * 52, 52u);
        }
        return result;
    }
    if (count > 64)
        count = 64;
    if (matrix == 0)
        return Call(ctx, base, sub_8258E090, out, nodes, count * 52);
    for (uint32_t i = 0; i < count; ++i)
        result = Call(ctx, base, sub_8209D1A0, matrix, nodes + i * 52, out + i * 52);
    return result;
})

// path_sectors_test(r3 paths {.., +32 sectors, +52 count, +56 {s16 first, s16 count}}, r4
// {s16 index}, r5 out or 0, r6 s16 most, r7 out count) -> u8: any of the
// index's sectors (52 bytes) sub_8251F900 takes.
H3_REPLACE_INT(82520130, path_sectors_test, {
    uint32_t paths = ctx.r3.u32, location = ctx.r4.u32, out = ctx.r5.u32, most = ctx.r6.u32, count = ctx.r7.u32, any = 0;
    int32_t index = Short(location);
    if (index < 0 || index >= int32_t(Load32(paths + 52)))
    {
        if (count != 0)
            Store16(count, 0);
        return 0;
    }
    uint32_t range = Load32(paths + 56) + uint32_t(index) * 4;
    if (Short(range + 2) <= 0)
        return 0;
    for (int32_t i = Short(range); i < Short(range) + Short(range + 2); i = int16_t(i + 1))
    {
        if (out != 0 && Short(count) >= int16_t(most))
            break;
        any |= Call(ctx, base, sub_8251F900, paths, location, Load32(paths + 32) + uint32_t(i) * 52, out, most, count) & 0xFF;
        if (any != 0 && out == 0)
            break;
    }
    return any;
})

// effect_system_get_location(r3 system, r4 out position, r5 out direction, r6 out scale) -> bool: from
// its location (+92, the definition's s8 +72), when it has one.
H3_REPLACE_INT(8223B668, effect_system_get_location, {
    uint32_t position = ctx.r4.u32, direction = ctx.r5.u32, scale = ctx.r6.u32, system = TlsElement(ctx, 136, ctx.r3.u32, 156);
    if (system == 0)
        return 0;
    uint32_t definition = objects::RawTagAddress(Load32(system + 8));
    int32_t index = int8_t(Load8(definition + 72));
    if (index == -1)
        return 0;
    GuestFrame frame(ctx, base, 128);
    uint32_t iterator = frame.Address(0);
    Store32(iterator, Load32(system + uint32_t(index + 23) * 4));
    uint32_t location = Call(ctx, base, sub_8223AF38, system, iterator, 0u);
    if (location == 0)
        return 0;
    uint32_t matrix = Call(ctx, base, sub_822360E0, system, location, frame.Address(16));
    Copy12(position, matrix + 40);
    const uint32_t forward[] = {Load32(matrix + 4), Load32(matrix + 8), Load32(matrix + 12)};
    uint32_t kind = Load8(definition + 73);
    for (uint32_t i = 0; i < 3; ++i)
        Store32(direction + i * 4, forward[i]);
    StoreFloat(scale, kind != 255 ? Real(system + 76) : Real(0x820221FC));  // lis -32254 + 8700
    return 1;
})

// resource_loader_step(r3 files {array, .., +48, +52, +76 current, u8 +84 done, +92 bytes}, r4)
// -> r3: one step for the current one (20 bytes: u8 +3), or the next.
H3_REPLACE_INT(822ABBF8, resource_loader_step, {
    uint32_t loader = ctx.r3.u32, time = ctx.r4.u32, result = loader;
    if (Load8(loader + 84) == 0 && Load32(loader + 76) == kNone)
        result = Call(ctx, base, sub_822ABF40, loader);
    if (Load8(loader + 84) != 0)
        return result;
    GuestFrame frame(ctx, base, 64);
    uint32_t request = frame.Address(0), current = Load32(loader + 76);
    Store32(request + 8, Load32(loader + 48));
    Store32(request, current);
    Store32(request + 12, Load32(loader + 52));
    uint32_t element = Element(Load32(loader), current, 20);
    Store32(request + 4, element);
    uint32_t queue = Load32(loader + 24);
    if (Load8(element + 3) < 2 && int32_t(Load32(queue + 60)) < int32_t(Load32(queue + 32)))
    {
        result = Call(ctx, base, sub_822AB988, loader, current, time);
        if (Load8(element + 3) < 2)
        {
            result = Call(ctx, base, sub_822AD008, request);
            Store32(loader + 92, result + Load32(loader + 92));
        }
    }
    else if (Load8(element + 3) < 3)
        return result;
    return Call(ctx, base, sub_822ABF40, loader);
})
