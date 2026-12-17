// Effects, particles, units' states and profiles: longer callers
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

PPC_EXTERN_FUNC(sub_82080618);
PPC_EXTERN_FUNC(sub_820807A0);
PPC_EXTERN_FUNC(sub_82081358);
PPC_EXTERN_FUNC(sub_82081428);
PPC_EXTERN_FUNC(sub_82082070);
PPC_EXTERN_FUNC(sub_820846A8);
PPC_EXTERN_FUNC(sub_82084740);
PPC_EXTERN_FUNC(sub_820847D0);
PPC_EXTERN_FUNC(sub_8208A3C0);
PPC_EXTERN_FUNC(sub_8209B278);
PPC_EXTERN_FUNC(sub_820AB8A0);
PPC_EXTERN_FUNC(sub_820AC230);
PPC_EXTERN_FUNC(sub_820C0CC8);
PPC_EXTERN_FUNC(sub_820C2288);
PPC_EXTERN_FUNC(sub_820C8898);
PPC_EXTERN_FUNC(sub_820DC770);
PPC_EXTERN_FUNC(sub_820E2B70);
PPC_EXTERN_FUNC(sub_820E6368);
PPC_EXTERN_FUNC(sub_820F6988);
PPC_EXTERN_FUNC(sub_8210B210);
PPC_EXTERN_FUNC(sub_8210EBD8);
PPC_EXTERN_FUNC(sub_8210EE80);
PPC_EXTERN_FUNC(sub_821634D0);
PPC_EXTERN_FUNC(sub_82189498);
PPC_EXTERN_FUNC(sub_82189960);
PPC_EXTERN_FUNC(sub_82189A10);
PPC_EXTERN_FUNC(sub_8218EA38);
PPC_EXTERN_FUNC(sub_821981E8);
PPC_EXTERN_FUNC(sub_821B7030);
PPC_EXTERN_FUNC(sub_821BFE40);
PPC_EXTERN_FUNC(sub_821F0188);
PPC_EXTERN_FUNC(sub_8221F888);
PPC_EXTERN_FUNC(sub_8221F9C0);
PPC_EXTERN_FUNC(sub_8221FDB0);
PPC_EXTERN_FUNC(sub_8224DAC0);
PPC_EXTERN_FUNC(sub_822FBBA0);
PPC_EXTERN_FUNC(sub_82301B60);
PPC_EXTERN_FUNC(sub_82302918);
PPC_EXTERN_FUNC(sub_82327BB0);
PPC_EXTERN_FUNC(sub_8232DAE0);
PPC_EXTERN_FUNC(sub_8232DB50);
PPC_EXTERN_FUNC(sub_82347FC8);
PPC_EXTERN_FUNC(sub_823559C8);
PPC_EXTERN_FUNC(sub_8235CC78);
PPC_EXTERN_FUNC(sub_823846F8);
PPC_EXTERN_FUNC(sub_8238A860);
PPC_EXTERN_FUNC(sub_824202B0);
PPC_EXTERN_FUNC(sub_82420500);
PPC_EXTERN_FUNC(sub_82420658);
PPC_EXTERN_FUNC(sub_82420988);
PPC_EXTERN_FUNC(sub_82420B88);
PPC_EXTERN_FUNC(sub_824216B8);
PPC_EXTERN_FUNC(sub_82421840);
PPC_EXTERN_FUNC(sub_824219D8);
PPC_EXTERN_FUNC(sub_82474178);
PPC_EXTERN_FUNC(sub_82476988);
PPC_EXTERN_FUNC(sub_824932C8);
PPC_EXTERN_FUNC(sub_8250B490);
PPC_EXTERN_FUNC(sub_82518ED8);
PPC_EXTERN_FUNC(sub_82562330);
PPC_EXTERN_FUNC(sub_82564A18);
PPC_EXTERN_FUNC(sub_82564E60);
PPC_EXTERN_FUNC(sub_8258E5C0);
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

    // A script function's evaluated arguments, or 0 while it waits for them.
    uint32_t ScriptArguments(PPCContext& ctx, uint8_t* base, h3::native::GuestFunction evaluate)
    {
        uint32_t definition = Load32(0x8273E758 + uint32_t(int32_t(int16_t(ctx.r3.u16)) * 4));  // lis -32140 - 6312
        uint32_t thread = ctx.r4.u32, first = ctx.r5.u32;
        return Call(ctx, base, evaluate, thread, uint32_t(Load16(definition + 12)), definition + 14, first);
    }

    // A unit's sub_82347FC8 (melee and the like): of the kind the state its
    // animation (s16 +336) is in says, with what sub_820C0CC8 has for it.
    uint32_t PlayEffects(PPCContext& ctx, uint8_t* base, h3::native::GuestFunction isOn, h3::native::GuestFunction get, h3::native::GuestFunction choose,
                         h3::native::GuestFunction play, uint32_t kind, uint32_t mode)
    {
        uint32_t object = ctx.r3.u32, effects = ctx.r4.u32, place = ctx.r5.u32, scale = ctx.r6.u32;
        uint32_t data = Data(ctx, object), state = data + uint32_t(Short(data + 336));
        uint32_t result = Call(ctx, base, isOn, state);
        if (!True(result) || effects == kNone)
            return result;
        GuestFrame frame(ctx, base, 112);
        uint32_t events = frame.Address(16), location = frame.Address(32);
        Call(ctx, base, get, events, state, kind, 1u);
        bool any = Short(events) > 0;
        result = Call(ctx, base, choose, events);
        if (!any)
            return result;
        Store32(frame.Address(4), scale);  // stack argument
        Store32(location, kNone);
        Store32(location + 4, kNone);
        Store16(location + 8, kNone);
        Store16(location + 10, 0);
        Store32(location + 12, kNone);
        Store32(location + 16, kNone);
        return Call(ctx, base, play, object, effects, kNone, mode, 0u, state, location, place);
    }

    constexpr uint32_t kPeers = 0x82809E78;     // lis -32127 - 24968
    constexpr uint32_t kProfiles = 0x831401E8;  // four of 2512 bytes, lis -31980 + 488
}

// sound_bank_update_for_map() -> r3: in a game of the kind 2 (TLS 128: +16) with sound (+0xF828),
// sub_821F0188 for the file's name at 0x8296E1B0, read inside the lock 22.
H3_REPLACE_INT(823DE7C0, sound_bank_update_for_map, {
    uint32_t result = ctx.r3.u32, game = objects::TlsSlot(ctx, 128);
    if (game == 0 || Load8(game + 0xF820) == 0 || Load8(game) != 0 || Load8(game + 1) == 0)
        return result;
    if (Load32(game + 16) != 2 || Load8(game + 0xF828) == 0)
        return result;
    GuestFrame frame(ctx, base, 144);
    uint32_t name = frame.Address(0);
    Call(ctx, base, sub_820846A8, 22u);
    Store8(name, 0);
    Call(ctx, base, sub_82082070, name, 0x8296E1B0u, 128u);  // lis -32105 - 8104 + 344
    Store8(name + 127, 0);
    Call(ctx, base, sub_820847D0, 22u);
    return Call(ctx, base, sub_821F0188, kNone, name, 1u);
})

// animation_frames_play(r3 channel {tag, .., u16 +12 flags}, r4, r6, r8, r9 events, r10, f1, f2,
// a u8 whole) -> r3: sub_82301B60 between these frames.
H3_REPLACE_INT(822FBD90, animation_frames_play, {
    uint32_t channel = ctx.r3.u32, owner = ctx.r4.u32, from = ctx.r6.u32, to = ctx.r8.u32, events = ctx.r9.u32, out = ctx.r10.u32;
    bool whole = Load8(ctx.r1.u32 + 103) != 0 || (Load16(channel + 12) & 0x40) != 0;  // stack argument
    double f1 = ctx.f1.f64, f2 = ctx.f2.f64;
    GuestFrame frame(ctx, base, 128);
    uint32_t mask = frame.Address(32);
    uint32_t known = Call(ctx, base, sub_822FBBA0, channel, from, events);
    uint32_t result = Call(ctx, base, sub_82302918, known, to, mask);
    if (events == 0)
        return result;
    double none = Real(0x8202251C);  // lis -32254 + 9500
    if (!True(result))
        mask = 0;
    Store8(frame.Address(7), 0);  // stack argument
    ctx.f1.f64 = f1;
    ctx.f2.f64 = f2;
    ctx.f3.f64 = none;
    ctx.f4.f64 = none;
    return Call(ctx, base, sub_82301B60, Load32(channel), owner, events, 0u, 0u, mask, out, whole ? 1u : 0u);
})

// unit_play_effects_5(r3 unit, r4 effects, r5, r6) -> r3: those of its animation's kind 5.
H3_REPLACE_INT(823481D0, unit_play_effects_5, {
    return PlayEffects(ctx, base, sub_820DC770, sub_820C0CC8, sub_820E6368, sub_82347FC8, 5, 1);
})

// unit_play_effects_6(r3 unit, r4 effects, r5, r6) -> r3: those of its animation's kind 6.
H3_REPLACE_INT(823482C0, unit_play_effects_6, {
    return PlayEffects(ctx, base, sub_820DC770, sub_820C0CC8, sub_820E6368, sub_82347FC8, 6, 0);
})

// network_statistics_update() -> r3: the network's statistics (0x830909F0, while they are on): by the
// state of the peers (+16), 1 and 2, or 3 and 4.
H3_REPLACE_INT(8241FA38, network_statistics_update, {
    constexpr uint32_t kStatistics = 0x830909F0;  // lis -31991 + 2544
    if (Load8(kStatistics) == 0)
        return ctx.r3.u32;
    uint32_t result = Call(ctx, base, sub_82420500, kStatistics);
    bool up = Load8(kPeers + 953) != 0;
    int32_t state = int32_t(Load32(kPeers + 16));
    if (up && state > 0 && state <= 2)
    {
        Call(ctx, base, sub_824202B0, kStatistics);
        Call(ctx, base, sub_82420658, kStatistics);
        Call(ctx, base, sub_824219D8, kStatistics);
        Call(ctx, base, sub_82420988, kStatistics);
        Call(ctx, base, sub_82420B88, kStatistics);
        Call(ctx, base, sub_824216B8, kStatistics);
        result = Call(ctx, base, sub_820807A0);
        return True(result) ? Call(ctx, base, sub_82421840, kStatistics) : result;
    }
    return up && state >= 3 && state <= 4 ? Call(ctx, base, sub_82421840, kStatistics) : result;
})

// actor_set_active_camouflage(r3 actor, r4 u8 on) -> bool: its unit's active camouflage (flag 8 of
// +372) on, with the line 98, or off.
H3_REPLACE_INT(82502F20, actor_set_active_camouflage, {
    uint32_t handle = ctx.r3.u32, on = ctx.r4.u32, actor = Actor(ctx, handle), unit = Load32(actor + 20);
    if (unit == kNone)
        return 0;
    if (!True(on))
    {
        ctx.f1.f64 = Real(0x8202A1A4);  // lis -32253 - 24156
        Call(ctx, base, sub_8232DB50, unit);
        return 1;
    }
    if ((Load32(Data(ctx, unit) + 372) & 8) == 0)
        Call(ctx, base, sub_82564E60, handle, 98u, kNone, 0u);
    ctx.f1.f64 = Real(0x8202A1A4);
    Call(ctx, base, sub_8232DAE0, Load32(actor + 20), 0u, 0u);
    return 1;
})

// actor_combat_check_target(r3 actor, r4) -> 0, 1 or 3: what sub_820C2288 says of its target; its
// style (+1488) is the default one's (0x8272D274) while it can't see it.
H3_REPLACE_INT(8252BB08, actor_combat_check_target, {
    uint32_t handle = ctx.r3.u32, target = ctx.r4.u32, actor = Actor(ctx, handle);
    GuestFrame frame(ctx, base, 64);
    uint32_t flags = frame.Address(0);
    ctx.f1.f64 = Real(0x82022DC0);  // lis -32254 + 11712
    if (!True(Call(ctx, base, sub_820C2288, handle, target, flags, flags + 1, flags + 2, 0u, 0u)))
        return 0;
    bool a = Load8(flags) != 0, b = Load8(flags + 1) != 0, c = Load8(flags + 2) != 0;
    uint32_t style = Load32(actor + 1488);
    if ((a || (c && !b)) && style != Load32(0x8272D274))  // lis -32141 - 11660
        Call(ctx, base, sub_82562330, handle, style, 1u);
    return b || c ? 3u : 1u;
})

// shader_visit(r3 visitor, r4 shader tag) -> r3: each stage (20 bytes, +160) and entry of
// its template (+64), the 100's, and the end.
H3_REPLACE_INT(8221FCC0, shader_visit, {
    uint32_t visitor = ctx.r3.u32, shader = ctx.r4.u32;
    if (shader == kNone)
        return visitor;
    uint32_t handle = Load32(objects::RawTagAddress(shader) + 64);
    if (handle != kNone)
    {
        uint32_t definition = objects::RawTagAddress(handle);
        for (int32_t stage = 0; stage < int32_t(Load32(definition + 160)); ++stage)
        {
            uint32_t entry = Load32(definition + 164) + uint32_t(stage) * 20;
            for (int32_t i = 0; i < int32_t(Load32(entry + 8)); ++i)
                Call(ctx, base, sub_8221F888, visitor, shader, uint32_t(stage), uint32_t(i));
        }
        for (int32_t i = 0; i < int32_t(Load32(definition + 100)); ++i)
            Call(ctx, base, sub_8221F9C0, visitor, shader, uint32_t(i));
    }
    return Call(ctx, base, sub_8221FDB0, visitor, shader);
})

// particle_emitters_submit(r3 system) -> r3: sub_821634D0 for each of its emitters (TLS 528, 76
// bytes: next +4) with the callback 0x822B5D00.
H3_REPLACE_INT(822B5200, particle_emitters_submit, {
    uint32_t result = ctx.r3.u32;
    for (uint32_t handle = Load32(result + 12); handle != kNone;)
    {
        uint32_t emitter = TlsElement(ctx, 528, handle, 76);
        uint32_t location = TlsElement(ctx, 496, Load32(emitter + 20), 96), system = TlsElement(ctx, 392, Load32(location + 8), 48);
        uint32_t definition = Load32(objects::RawTagAddress(Load32(system + 16)) + 4) + Load32(emitter + 16) * 620;
        ctx.f1.f64 = ctx.f2.f64 = Real(0x8202251C);  // lis -32254 + 9500
        result = Call(ctx, base, sub_821634D0, location + 60, 0u, 0u, uint32_t(Load8(definition + 358)), 0x822B5D00u, emitter, kNone);  // lis -32213 + 23808
        handle = Load32(emitter + 4);
    }
    return result;
})

// script_volume_test_players(r3 function, r4 thread, r5 first call) -> r3: the script function of a
// volume (s16): a player (TLS 96: +40) is in it (sub_820AC230), a bool.
H3_REPLACE_INT(822BCA08, script_volume_test_players, {
    uint32_t thread = ctx.r4.u32, arguments = ScriptArguments(ctx, base, sub_8224DAC0);
    if (arguments == 0)
        return 0;
    uint32_t volume = uint32_t(Short(arguments)), found = 0;
    GuestFrame frame(ctx, base, 80);
    uint32_t iterator = frame.Address(20);
    Store32(iterator + 8, kNone);
    Store32(iterator + 4, kNone);
    Store32(iterator, objects::TlsSlot(ctx, 96));
    for (uint32_t player = Call(ctx, base, sub_82084740, iterator); player != 0; player = Call(ctx, base, sub_82084740, iterator))
    {
        uint32_t object = Load32(player + 40);
        if (object != kNone && True(Call(ctx, base, sub_820AC230, volume, Data(ctx, object) + 32)))
        {
            found = 1;
            break;
        }
    }
    return Call(ctx, base, sub_820AB8A0, thread, found << 24);
})

// object_apply_pending_position(r3 object) -> bool: to where it waits to be (at s16 +374: u8 +87, +88),
// not held by another (+368).
H3_REPLACE_INT(82392C60, object_apply_pending_position, {
    uint32_t object = ctx.r3.u32, data = Data(ctx, object);
    if ((Load16(data + 384) & 0x10) == 0 || (Load16(data + 364) & 0x20) != 0 || Load32(data + 368) != 0)
        return 0;
    uint32_t part = data + uint32_t(Short(data + 374));
    if (part == 0 || Load8(part + 87) == 0)
        return 0;
    GuestFrame frame(ctx, base, 32);
    uint32_t position = frame.Address(0);
    Store8(part + 87, 0);
    Copy12(position, part + 88);
    Call(ctx, base, sub_820E2B70, object, position, 0u);
    return 1;
})

// network_player_is_flagged(r3 player) -> bool: in the game's players (160 bytes, +148 NONE when out)
// with the flag (u8 +181).
H3_REPLACE_INT(823C0BD8, network_player_is_flagged, {
    uint32_t player = ctx.r3.u32 & 0xFFFF;
    if (Load8(kPeers + 953) == 0 || !True(Call(ctx, base, sub_82080618)))
        return 0;
    uint32_t game = Load32(0x82808574);  // lis -32127 - 31392 + 20
    if (game == 0 || player >= 16 || Load32(game + player * 160 + 148) == kNone)
        return 0;
    return Load8(game + player * 160 + 181) != 0 ? 1u : 0u;
})

// actor_prop_raise_awareness(r3 actor, r4 prop, r5 level, r6 s16 kind, f1 seconds) -> r3: the prop's
// (TLS 104, 60 bytes) u8 +3 level, +4 kind and +5 ticks, when it is higher.
H3_REPLACE_INT(82564B68, actor_prop_raise_awareness, {
    ppc::FlushModeOff flushModeOff(ctx);
    uint32_t level = ctx.r5.u32, kind = ctx.r6.u32, actor = Actor(ctx, ctx.r3.u32), prop = TlsElement(ctx, 104, ctx.r4.u32, 60);
    double seconds = ctx.f1.f64;
    GuestFrame frame(ctx, base, 64);
    uint32_t found = frame.Address(0);
    uint32_t result = Call(ctx, base, sub_82564A18, Load32(actor + 108), Load32(prop + 12), 1u, level, found, 0u);
    if (!True(result) || int32_t(level) <= int8_t(Load8(prop + 3)))
        return result;
    double rate = Single(double(Short(objects::TlsSlot(ctx, 188) + 4)));
    int32_t ticks = ppc::Fctiwz(Single(rate * seconds + Real(0x82022DC0)));  // lis -32254 + 11712
    if (int16_t(kind) == -1)
        kind = Load16(found);
    Store8(prop + 3, level);
    Store8(prop + 4, kind);
    Store8(prop + 5, uint32_t(ticks));
    return result;
})

// unit_update_held_flags(r3 object, r4 u8) -> r3: flags 1 and 2 of +372: it holds something (+364,
// +368, +380) or r4 says so, without flag 4 of +276; for its four (+608) too.
H3_REPLACE_INT(823272C8, unit_update_held_flags, {
    uint32_t object = ctx.r3.u32, data = Data(ctx, object);
    bool on = True(ctx.r4.u32);
    if (Load32(data + 364) != kNone || Load32(data + 368) != kNone || Load32(data + 380) != kNone)
        on = true;
    if ((Load32(data + 276) & 4) != 0)
        on = false;
    uint32_t flags = Load32(data + 372);
    Store32(data + 372, on ? flags | 3 : flags & ~3u);
    for (uint32_t i = 0; i < 4; ++i)
    {
        uint32_t held = Load32(data + 608 + i * 4);
        if (held != kNone)
            Call(ctx, base, sub_8235CC78, held);
    }
    return Call(ctx, base, sub_82327BB0, object);
})

// unit_choose_next_state(r3 unit, r4 {.., +4 state, +8}, r6 {.., +4, u8 +8}) -> r3: sub_8238A860's
// next state; for 12 the one (+144) it had, for some seconds (u8 +12 ticks).
H3_REPLACE_INT(8238A968, unit_choose_next_state, {
    ppc::FlushModeOff flushModeOff(ctx);
    uint32_t unit = ctx.r3.u32, out = ctx.r4.u32, input = ctx.r6.u32;
    uint32_t data = Data(ctx, unit), part = data + uint32_t(Short(data + 358)), animation = data + uint32_t(Short(data + 336));
    uint32_t result = Call(ctx, base, sub_8238A860, unit, Load32(input + 4), uint32_t(Load8(input + 8)), out, out + 4, out + 8);
    if (Load32(data + 380) == kNone)
        return result;
    uint32_t state = Load32(out + 4);
    if (state == 12 && Load8(part + 10) == 1)
    {
        uint32_t ticks = 0;
        if (Load8(part + 11) == 0)
        {
            ticks = (Load8(part + 12) + 1) & 0xFF;
            Store8(part + 12, ticks);
        }
        if (Single(Real(objects::TlsSlot(ctx, 188) + 8) * Single(double(ticks))) < Real(0x82022DBC))  // lis -32254 + 11708
            Store32(out + 4, Load32(animation + 144));
    }
    result = Call(ctx, base, sub_823846F8, animation, state);
    Store8(part + 11, result);
    return result;
})

// chud_draw_state_initialize(r3 out 152 bytes, r4 index) -> r3: cleared, with the two (+12, +28) of the
// element (32 bytes, [0x828C48DC]: +12 count, +16) or NONE, and its scales.
H3_REPLACE_INT(8249F1B8, chud_draw_state_initialize, {
    uint32_t out = ctx.r3.u32, index = ctx.r4.u32;
    uint32_t result = Call(ctx, base, sub_8258E5C0, out, 0u, 152u);
    uint32_t list = Load32(0x828C48DC), element = 0;  // lis -32116 + 18652
    if (int32_t(index) >= 0 && int32_t(index) < int32_t(Load32(list + 12)))
        element = Load32(list + 16) + index * 32;
    Store32(out, element != 0 ? Load32(element + 12) : kNone);
    Store32(out + 4, element != 0 ? Load32(element + 28) : kNone);
    double one = Real(0x820221FC), none = Real(0x8202251C);  // lis -32254 + 9500 - 800
    StoreFloat(out + 132, Real(0x82897840));                // lis -32119 + 30624 + 160
    StoreFloat(out + 136, one);
    StoreFloat(out + 140, one);
    StoreFloat(out + 144, none);
    StoreFloat(out + 148, none);
    return result;
})

// actor_stimulus_set_active(r3 actor) -> NONE: the stimulus (s16 +1168) of the kind 1 (+1170) goes to
// sub_8250B490, unless it has it or its weapon's (16 bytes: +12) is its own.
H3_REPLACE_INT(8250C2B8, actor_stimulus_set_active, {
    uint32_t handle = ctx.r3.u32, actor = Actor(ctx, handle), kind = uint32_t(Short(actor + 1168)), unit = Load32(actor + 20);
    if (kind == kNone || Load16(actor + 1170) != 1 || True(Call(ctx, base, sub_823559C8, unit)) || Load8(actor + 822) == 0)
        return kNone;
    if (Call(ctx, base, sub_820C8898, handle, kind) == kind)
        return kNone;
    uint32_t data = Data(ctx, unit);
    if (Load32(data + uint32_t(Short(data + 358))) == 7)
    {
        if (kind == 1)
            return kNone;
        uint32_t character = Load32(actor + 92), definition = Call(ctx, base, sub_82518ED8, character);
        if (definition == 0 || Load32(definition + kind * 16 + 12) == character)
            return kNone;
    }
    Call(ctx, base, sub_8250B490, handle, kind, 0u, 1u);
    return kNone;
})

// physics_shape_make(r3 memory or 0, r4 index, r5 shapes, r6 {.., +60 count}) -> the shape
// (+80) made in it of the index'th's (64 bytes), after its list, or 0.
H3_REPLACE_INT(82262D90, physics_shape_make, {
    uint32_t memory = ctx.r3.u32, index = ctx.r4.u32, shapes = ctx.r5.u32, model = ctx.r6.u32;
    if (int32_t(Load32(model + 60)) <= 0)
        return 0;
    uint32_t source = Load32(Call(ctx, base, sub_820F6988, shapes) + 4) + index * 64;
    if (memory == 0)
        return 0;
    Store32(memory, 0x820405E4);       // lis -32252 + 1508
    Store32(memory + 16, 0x82040604);  // lis -32252 + 1540
    Store32(memory + 12, 2);
    Store32(memory + 68, model);
    Store16(memory + 6, 128);
    Store32(memory + 8, 0);
    Store16(memory + 4, 0);
    Store8(memory + 20, 0);
    uint32_t shape = memory + 80;
    if (shape == 0)
        return 0;
    Store32(shape + 16, 0x820150F8);  // lis -32255 + 20728
    Store32(shape, 0x8200139C);       // lis -32256 + 5020
    Store32(shape + 12, 27);
    Store32(shape + 24, source);
    Store32(shape + 20, memory);
    Store16(shape + 6, 128);
    Store32(shape + 8, 0);
    Store16(shape + 4, 0);
    return shape;
})

// projectile_spread_rotate(r3 direction, r4 axis, r5 s16 count, r7 s16 index, r8 odd, f1 angle) ->
// r3: turned (sub_8209B278) to its place in a fan, when it has one.
H3_REPLACE_INT(82350250, projectile_spread_rotate, {
    ppc::FlushModeOff flushModeOff(ctx);
    uint32_t direction = ctx.r3.u32, axis = ctx.r4.u32;
    int32_t count = int16_t(ctx.r5.u16), index = int16_t(ctx.r7.u16);
    double angle = ctx.f1.f64, steps;
    if ((ctx.r8.u32 & 1) != 0)
    {
        if (index == 0)
            steps = Real(0x8202251C);  // lis -32254 + 11712 - 2212
        else
        {
            int32_t rest = int16_t(index - 1), half = rest >> 1;
            steps = Single(double((rest & 1) != 0 ? half : int16_t(-half)));
        }
    }
    else
    {
        steps = Single(Single(double(index >> 1)) - Real(0x82022DC0));  // lis -32254 + 11712
        if ((index & 1) != 0)
            steps = ppc::Neg(steps);
    }
    angle = Single(steps * angle);
    ctx.f1.f64 = angle;
    Call(ctx, base, sub_82081428);
    double sine = Single(ctx.f1.f64);
    ctx.f1.f64 = angle;
    Call(ctx, base, sub_82081358);
    if (count != 1)
        return direction;
    ctx.f1.f64 = Single(ctx.f1.f64);
    ctx.f2.f64 = sine;
    return Call(ctx, base, sub_8209B278, direction, axis);
})

// biped_start_ledge_movement(r3 biped, r4 out) -> 0: the movement 14 off its ledge (flag 2 of what
// sub_8210B210 finds, u8 +1218 1), or NONE.
H3_REPLACE_INT(823864B8, biped_start_ledge_movement, {
    uint32_t biped = ctx.r3.u32, out = ctx.r4.u32, data = Data(ctx, biped);
    GuestFrame frame(ctx, base, 96);
    uint32_t direction = frame.Address(0), ground = frame.Address(16);
    if (True(Call(ctx, base, sub_8210B210, biped, 1u, 0u, 0u, 0u, ground)) && Load8(data + 1218) == 1 && (Load32(ground + 4) & 2) != 0)
    {
        double speed = Real(data + 1336);
        Call(ctx, base, sub_8210EBD8, biped, ground, direction);
        StoreFloat(out + 40, speed);
        Store32(out + 8, kNone);
        Store8(out + 12, 0);
        Store32(out + 4, 14);
        Store8(out, 1);
        return 0;
    }
    if (Load8(objects::TlsSlot(ctx, 128) + 20) != 4)
        Call(ctx, base, sub_8210EE80, biped);
    return kNone;
})

// first_person_weapons_set_hidden(r3 unit, r4 u8 hidden) -> r3: flag 4 of the first person weapons (9264
// bytes, TLS 728) on it; shown again, what waits (+4580, two) starts.
H3_REPLACE_INT(824738C0, first_person_weapons_set_hidden, {
    uint32_t unit = ctx.r3.u32, hidden = ctx.r4.u32 & 0xFF, result = unit;
    for (uint32_t user = 0; user < 4; ++user)
    {
        uint32_t weapons = objects::TlsSlot(ctx, 728) + user * 9264, flags = Load32(weapons);
        if (Load32(weapons + 4) != unit || hidden == ((flags >> 2) & 1))
            continue;
        flags = hidden != 0 ? flags | 4 : flags & ~4u;
        Store32(weapons, flags);
        if (hidden != 0)
            continue;
        if ((flags & 8) != 0)
        {
            result = Call(ctx, base, sub_82476988, user, unit, 0u);
            Store32(weapons, Load32(weapons) & ~8u);
        }
        for (uint32_t i = 0; i < 2; ++i)
        {
            uint32_t waiting = weapons + 4580 + i * 4540, animation = Load32(waiting);
            if (animation == kNone)
                continue;
            result = Call(ctx, base, sub_82474178, user, i, animation, uint32_t(Load8(waiting + 4)));
            Store32(waiting, kNone);
            Store8(waiting + 4, 0);
        }
    }
    return result;
})

// widget_get_first_controller(r3 widget {.., u64 +72 bits}) -> the first of its controllers that is in
// (sub_821B7030 of the profiles), or the first, or 0.
H3_REPLACE_INT(82489948, widget_get_first_controller, {
    uint32_t bits = Load32(ctx.r3.u32 + 76) & 0xF;
    for (uint32_t i = 0; i < 4; ++i)
    {
        if ((bits & (1u << i)) != 0 && True(Call(ctx, base, sub_821B7030, kProfiles + i * 2512)))
            return i;
    }
    return bits != 0 ? uint32_t(__builtin_ctz(bits)) : 0u;
})

// text_widget_update(r3 widget {.., +92 text, +604 its new text}, r4) -> r3: the new text
// taken over, expanded (sub_824932C8, flag 16), if sub_82189A10 allows it.
H3_REPLACE_INT(8248D940, text_widget_update, {
    uint32_t widget = ctx.r3.u32, owner = ctx.r4.u32, next = widget + 604;
    uint32_t result = Call(ctx, base, sub_821981E8, next);
    if (int32_t(result) <= 0)
        return result;
    GuestFrame frame(ctx, base, 816);
    uint32_t lock = frame.Address(0), parser = frame.Address(16), text = frame.Address(272);
    result = Call(ctx, base, sub_8208A3C0, text, next, 256u);
    if ((Load32(widget + 4) & 0x10) != 0)
    {
        result = Call(ctx, base, sub_824932C8, owner, text);
        if (!True(result))
            return result;
    }
    result = Call(ctx, base, sub_8258F5B0, widget + 92, text, 256u);
    if (result == 0)
        return result;
    Call(ctx, base, sub_82189498, parser);
    Store32(parser, 0x8204AE58);  // lis -32251 - 20904
    Call(ctx, base, sub_82189960, lock);
    if (True(Call(ctx, base, sub_82189A10, parser, lock, text, Load32(widget + 12))))
        Call(ctx, base, sub_821BFE40, widget + 92, text);
    Store32(lock, 0x820010B0);  // lis -32256 + 4272
    return Call(ctx, base, sub_8218EA38, lock + 4);
})
