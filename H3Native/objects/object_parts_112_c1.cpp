// Physics, sound channels, lights and sessions: callers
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

PPC_EXTERN_FUNC(sub_82080668);
PPC_EXTERN_FUNC(sub_82080800);
PPC_EXTERN_FUNC(sub_82082070);
PPC_EXTERN_FUNC(sub_8209E5D0);
PPC_EXTERN_FUNC(sub_8209EFA0);
PPC_EXTERN_FUNC(sub_8209F098);
PPC_EXTERN_FUNC(sub_8209F170);
PPC_EXTERN_FUNC(sub_8209F8F0);
PPC_EXTERN_FUNC(sub_8209F9D0);
PPC_EXTERN_FUNC(sub_8209FB10);
PPC_EXTERN_FUNC(sub_8209FBF0);
PPC_EXTERN_FUNC(sub_820AC748);
PPC_EXTERN_FUNC(sub_820C8AD8);
PPC_EXTERN_FUNC(sub_820CB690);
PPC_EXTERN_FUNC(sub_820CB910);
PPC_EXTERN_FUNC(sub_820CB988);
PPC_EXTERN_FUNC(sub_820CBA08);
PPC_EXTERN_FUNC(sub_820CBDB0);
PPC_EXTERN_FUNC(sub_820D5E80);
PPC_EXTERN_FUNC(sub_820DCD10);
PPC_EXTERN_FUNC(sub_820E61D0);
PPC_EXTERN_FUNC(sub_82102A20);
PPC_EXTERN_FUNC(sub_82103460);
PPC_EXTERN_FUNC(sub_82106280);
PPC_EXTERN_FUNC(sub_821067C0);
PPC_EXTERN_FUNC(sub_82112470);
PPC_EXTERN_FUNC(sub_8211BF10);
PPC_EXTERN_FUNC(sub_821205D0);
PPC_EXTERN_FUNC(sub_821214B0);
PPC_EXTERN_FUNC(sub_82137AA8);
PPC_EXTERN_FUNC(sub_82137BD8);
PPC_EXTERN_FUNC(sub_821394C0);
PPC_EXTERN_FUNC(sub_8213D038);
PPC_EXTERN_FUNC(sub_821BB850);
PPC_EXTERN_FUNC(sub_821BBFC8);
PPC_EXTERN_FUNC(sub_821BE128);
PPC_EXTERN_FUNC(sub_821F39B8);
PPC_EXTERN_FUNC(sub_821F4460);
PPC_EXTERN_FUNC(sub_821F44C8);
PPC_EXTERN_FUNC(sub_821F46E8);
PPC_EXTERN_FUNC(sub_821F56E0);
PPC_EXTERN_FUNC(sub_821F5CA8);
PPC_EXTERN_FUNC(sub_82250618);
PPC_EXTERN_FUNC(sub_82250708);
PPC_EXTERN_FUNC(sub_82251F00);
PPC_EXTERN_FUNC(sub_8228E698);
PPC_EXTERN_FUNC(sub_822A6A28);
PPC_EXTERN_FUNC(sub_822E0678);
PPC_EXTERN_FUNC(sub_8233E620);
PPC_EXTERN_FUNC(sub_823B3190);
PPC_EXTERN_FUNC(sub_823B38D8);
PPC_EXTERN_FUNC(sub_823B5630);
PPC_EXTERN_FUNC(sub_824F86A8);
PPC_EXTERN_FUNC(sub_82503138);
PPC_EXTERN_FUNC(sub_8251A030);
PPC_EXTERN_FUNC(sub_8254E638);
PPC_EXTERN_FUNC(sub_8255A1B8);
PPC_EXTERN_FUNC(sub_8258DEF0);
PPC_EXTERN_FUNC(sub_8258E5C0);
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
    void StoreFloat(uint32_t address, double value) { h3::GuestRef<float>(address) = float(value); }

    bool True(uint32_t result) { return (result & 0xFF) != 0; }

    uint32_t TlsElement(const PPCContext& ctx, uint32_t slot, uint32_t handle, uint32_t size)
    {
        return Element(objects::TlsSlot(ctx, slot), handle, size);
    }

    uint32_t Actor(const PPCContext& ctx, uint32_t handle) { return TlsElement(ctx, 92, handle, 2700); }

    // The network session the manager (0x82F11308) has, in any state but 0, or 0.
    uint32_t LiveSession()
    {
        if (Load8(0x82F11308) == 0)  // lis -32015 + 4872
            return 0;
        uint32_t session = Load32(0x82F11308 + 88);
        return Load32(session + 0x679F8) != 0 ? session : 0;
    }

    // A signed 3-bit count in a halfword's bits (from `shift` up), and the halfword with it one less.
    int32_t Count3(uint32_t value, uint32_t shift) { return int32_t(value << (29 - shift)) >> 29; }
    uint32_t OneLess3(uint32_t value, uint32_t shift)
    {
        uint32_t mask = 7u << shift;
        return (value & ~mask) | ((value - (1u << shift)) & mask);
    }

    // A network session in the states 4 to 9 with its parameter (+20272 flag 1).
    bool SessionHasParameter(uint32_t session)
    {
        uint32_t state = Load32(session + 0x679F8);
        return state >= 4 && state < 10 && (Load32(session + 20272) & 1) != 0;
    }

    // The object a physics body stands for: of the outermost (+12) of kind 1 (u8 +24) what its s8 +16 leads to.
    uint32_t BodyOwner(uint32_t body)
    {
        while (Load32(body + 12) != 0)
            body = Load32(body + 12);
        return Load8(body + 24) == 1 ? body + uint32_t(int32_t(int8_t(Load8(body + 16)))) : 0;
    }
}

// map_get_load_state(r3 name) -> 0 to 4: 3 one of the cache's own (sub_821F56E0), 4 one copied far enough
// (sub_821F46E8: +260 from 3), 2 the one being loaded, 1 the one waiting.
H3_REPLACE_INT(82081E90, map_get_load_state, {
    uint32_t name = ctx.r3.u32;
    GuestFrame frame(ctx, base, 272);
    uint32_t path = frame.Address(0);
    Store8(path, 0);
    Call(ctx, base, sub_821F5CA8, name, path);
    if (Call(ctx, base, sub_821F56E0, path) != kNone)
        return 3;
    uint32_t copy = Call(ctx, base, sub_821F46E8, name);
    if (copy != 0 && int32_t(Load32(copy + 260)) >= 3)
        return 4;
    if (Call(ctx, base, sub_821F4460, name) != kNone)
        return 2;
    if (True(Call(ctx, base, sub_821F39B8)))
        return 0;
    return Call(ctx, base, sub_821F44C8, name) != kNone ? 1u : 0u;
})

// collision_model_test_vector(r3 instance {.., +4 model, +8, +12, +16 nodes: 52 bytes}, r4 flags, r5 point, r6 vector, r7 result
// {surface, s16 node, s16 region, fraction}) -> bool: the nearest hit of its bsps, each in its node's space.
H3_REPLACE_INT(8209F7F8, collision_model_test_vector, {
    uint32_t instance = ctx.r3.u32, flags = ctx.r4.u32, point = ctx.r5.u32, vector = ctx.r6.u32, hit = ctx.r7.u32, found = 0;
    GuestFrame frame(ctx, base, 160);
    uint32_t iterator = frame.Address(48), localPoint = frame.Address(32), localVector = frame.Address(16);
    StoreFloat(hit + 8, Real(0x82021694));  // lis -32254 + 5780
    Call(ctx, base, sub_8209F8F0, iterator, Load32(instance + 4), Load32(instance + 8), Load32(instance + 12));
    while (True(Call(ctx, base, sub_8209F9D0, iterator)))
    {
        uint32_t place = Load32(iterator + 20), node = place & 0xFF;
        Call(ctx, base, sub_8209FB10, Load32(instance + 16) + node * 52, point, localPoint);
        Call(ctx, base, sub_8209FBF0, Load32(instance + 16) + node * 52, vector, localVector);
        ctx.f1.f64 = Real(hit + 8);
        Store32(frame.Address(4), hit + 8);  // stack argument
        if (!True(Call(ctx, base, sub_8209E5D0, flags, Load32(iterator + 24), 0u, 0u, 0u, localPoint, localVector)))
            continue;
        Store32(hit, place);
        found = 1;
        Store16(hit + 4, node);
        Store16(hit + 6, place >> 24);
    }
    return found;
})

// lightmap_sample_for_surface(r3 out, r4 structure, r5, r6, r7 instance or -1) -> out: sub_821067C0 on this thread's collision bsp
// (0x827CF608: 256 bytes per thread), or the instance's (120 bytes: s16 +52) of 184 bytes.
H3_REPLACE_INT(821066C8, lightmap_sample_for_surface, {
    constexpr uint32_t kThreads = 0x827CF608;  // lis -32131 - 2552
    uint32_t out = ctx.r3.u32, structure = ctx.r4.u32, a = ctx.r5.u32, b = ctx.r6.u32, instance = ctx.r7.u32, bsp;
    uint32_t thread = kThreads + objects::TlsSlot(ctx, tls::kThreadIndex) * 256;
    if (instance == kNone)
        bsp = Load32(thread + structure * 4);
    else
    {
        uint32_t tag = Load32(Load32(Load32(0x827CFF08) + 24) + structure * 108 + 12);  // lis -32131 - 248
        uint32_t entry = Load32(objects::RawTagAddress(tag) + 436) + instance * 120;
        bsp = Load32(thread + structure * 12 + 68) + uint32_t(Short(entry + 52)) * 184 + 20;
    }
    Call(ctx, base, sub_821067C0, out, structure, bsp, a, b, instance);
    return out;
})

// sound_channel_try_release(r3 channel {u16 state, u16 flags, .., +12 voice}, r4 now) -> bool: stopped (sub_82137BD8), or asked to:
// sub_821394C0, its queued entries released (the count in the bits 6 to 8), the flags 1, 4 and 0x40 off.
H3_REPLACE_INT(82137FE8, sound_channel_try_release, {
    uint32_t channel = ctx.r3.u32, now = ctx.r4.u32;
    GuestFrame frame(ctx, base, 48);
    Call(ctx, base, sub_82137BD8, Load32(channel + 12), frame.Address(0));
    if ((Load8(frame.Address(0)) & 7) != 0 && !True(now))
        return 0;
    Call(ctx, base, sub_821394C0, channel);
    Store16(channel, Load16(channel) & 0xFFF);
    while (Count3(Load16(channel), 6) > 0)
    {
        Call(ctx, base, sub_82137AA8, Load32(channel + uint32_t(Count3(Load16(channel), 6)) * 4));
        Store16(channel, OneLess3(Load16(channel), 6));
    }
    Store16(channel + 2, Load16(channel + 2) & ~0x45u);
    return 1;
})

// actor_path_is_clear(r3 actor, r4 ignored object, r5 point, r6 vector, r7 out obstacle or 0) -> bool: none of the up to 32 obstacles
// near it (sub_824F86A8: 40 bytes, a sphere or a pill) is in the way; else the obstacle's +28.
H3_REPLACE_INT(820C8960, actor_path_is_clear, {
    uint32_t actor = ctx.r3.u32, ignored = ctx.r4.u32, point = ctx.r5.u32, vector = ctx.r6.u32, out = ctx.r7.u32;
    uint32_t clear = 1, obstacle = kNone;
    GuestFrame frame(ctx, base, 1360);
    uint32_t obstacles = frame.Address(0);
    int32_t count = int16_t(Call(ctx, base, sub_824F86A8, actor, 32u, obstacles));
    for (int32_t i = 0; i < count; ++i)
    {
        uint32_t entry = obstacles + uint32_t(i) * 40, hit;
        if (Load32(entry + 32) == ignored)
            continue;
        ctx.f1.f64 = Real(entry + 36);
        if (Load8(entry) != 0)
            hit = Call(ctx, base, sub_8209F098, point, vector, entry + 4);
        else
            hit = Call(ctx, base, sub_820C8AD8, point, vector, entry + 4, entry + 16);
        if (True(hit))
        {
            clear = 0;
            obstacle = Load32(entry + 28);
            break;
        }
    }
    if (out != 0)
        Store32(out, obstacle);
    return clear;
})

// lightmap_pools_get_pressure() -> 0 to 3: the most of three: 3 while one of two pools (0x82DDEA80, 0x82DDEA84) has some
// (+2616), and how full the third (0x82DDEA7C, sub_822E0678) is by the three limits at 0x8202B1FC.
H3_REPLACE_INT(821034F0, lightmap_pools_get_pressure, {
    constexpr uint32_t kPools = 0x82DDEA7C;  // lis -32092 + 12512 + 0x3AB99C
    auto waiting = [](uint32_t pool) { return pool != 0 && int32_t(Load32(pool + 2616)) > 0 ? 3u : 0u; };
    uint32_t first = waiting(Load32(kPools + 8)), second = waiting(Load32(kPools + 4)), pool = Load32(kPools), level = 0;
    if (pool != 0)
    {
        constexpr uint32_t kLimits = 0x8202B1FC;  // lis -32253 - 19964 - 8
        Call(ctx, base, sub_822E0678, pool);
        double used = ctx.f1.f64;
        level = !(used < Real(kLimits)) ? 3 : !(used < Real(kLimits + 4)) ? 2 : !(used < Real(kLimits + 8)) ? 1 : 0;
    }
    uint32_t most = level > first ? level : first;
    return second > most ? second : most;
})

// object_update_light_state(r3 object, r4 refresh) -> r3: its light's (+160; 0x828C425C, 144 bytes) flags 0x200 or 0x4000 give
// its own 0x2000 (+172); a biped gets the action 5 (sub_8233E620).
H3_REPLACE_INT(821BB850, object_update_light_state, {
    uint32_t object = ctx.r3.u32, data = Data(ctx, object), result = object;
    uint32_t light = Element(Load32(0x828C425C), Load32(data + 160), 144);  // lis -32116 + 16988
    if (True(ctx.r4.u32))
        result = Call(ctx, base, sub_82251F00, light);
    bool on = (Load32(light + 4) & 0x4200) != 0;
    Store32(data + 172, on ? Load32(data + 172) | 0x2000 : Load32(data + 172) & ~0x2000u);
    if ((objects::ShiftBit(Load8(Header(ctx, object) + 3)) & 1) == 0)
        return result;
    GuestFrame frame(ctx, base, 128);
    uint32_t action = frame.Address(0);
    Store8(action, 1);
    Store8(action + 1, 0);
    Store32(action + 8, kNone);
    Store32(action + 4, 5);
    return Call(ctx, base, sub_8233E620, object, action);
})

// input_update_rumble() -> r3: the four controllers' motors (0x827D1DA0 +340: two u16 each), still when input is off (u8 +1, +2), no
// game runs or it is paused (sub_82080668).
H3_REPLACE_INT(821A1F78, input_update_rumble, {
    constexpr uint32_t kInput = 0x827D1DA0;  // lis -32131 + 7584
    bool still = Load8(kInput + 2) != 0 || Load8(kInput + 1) != 0;
    uint32_t game = objects::TlsSlot(ctx, tls::kGameGlobals), result = 0;
    bool running = game != 0 && Load8(game + 63520) != 0 && Load8(game) == 0 && Load8(game + 1) != 0;
    if (!running || True(Call(ctx, base, sub_82080668)))
        still = true;
    GuestFrame frame(ctx, base, 48);
    uint32_t motors = frame.Address(0);
    for (uint32_t i = 0; i < 4; ++i)
    {
        Store16(motors, still ? 0u : uint32_t(Load16(kInput + 340 + i * 4)));
        Store16(motors + 2, still ? 0u : uint32_t(Load16(kInput + 342 + i * 4)));
        result = Call(ctx, base, sub_82080800, i, motors);
    }
    return result;
})

// life_cycle_sessions_are_ready(r3 {state, +4 the states' handlers, +80 and +88 sessions}) -> bool: those of the two sessions the state
// needs (u8 +16: the flags 1 and 2) are established and have their parameter.
H3_REPLACE_INT(82093F18, life_cycle_sessions_are_ready, {
    uint32_t cycle = ctx.r3.u32, needs = Load8(Load32(cycle + (Load32(cycle) + 1) * 4) + 16);
    bool ready = (needs & 1) == 0 || SessionHasParameter(Load32(cycle + 80));
    if ((needs & 2) != 0)
        ready = ready && SessionHasParameter(Load32(cycle + 88));
    return ready ? 1u : 0u;
})

// biped_get_leap_fade(r3 object) -> real: in the mode 1 (sub_820E61D0) and state 3 (u8 +1218) how much is left of the time
// since +1268 (0x82058718 per second), times 0x82033840; else 0.
H3_REPLACE_FLOAT(821098A0, biped_get_leap_fade, {
    ppc::FlushModeOff flushModeOff(ctx);
    uint32_t object = ctx.r3.u32, data = Data(ctx, object);
    double zero = Real(0x8202251C);  // lis -32254 + 8700 + 800
    if (int16_t(Call(ctx, base, sub_820E61D0, object)) != 1 || Load8(data + 1218) != 3)
        return float(zero);
    double left = zero;
    uint32_t start = Load32(data + 1268);
    if (start != kNone)
    {
        uint32_t time = objects::TlsSlot(ctx, tls::kGameTimeGlobals);
        double seconds = Single(Single(double(int32_t(Load32(time + 12) - start))) * Real(time + 8)), one = Real(0x820221FC);
        left = Single(one - Single(seconds * Real(0x82058718)));  // lis -32250 - 30952
        if (!(left > zero))
            left = zero;
        else if (!(left < one))
            left = one;
    }
    return float(left * Real(0x82033840));  // lis -32253 + 14400
})

// sound_instances_crossfade(r3 curve, r6 out going or -1, r7 coming in or -1, f1 seconds) -> r3: of each (0x827D1F0C, 192 bytes) the volume
// now (+180, sub_8213D038), the curve (+178), the milliseconds (+188 out, +184 in) and the flag 0x80.
H3_REPLACE_INT(82129B10, sound_instances_crossfade, {
    ppc::FlushModeOff flushModeOff(ctx);
    uint32_t curve = ctx.r3.u32, going = ctx.r6.u32, coming = ctx.r7.u32, result = curve;
    uint32_t time = uint32_t(objects::TruncateToInt32(Single(ctx.f1.f64 * Real(0x820336F0))));  // lis -32253 + 14064
    if (going != kNone)
    {
        uint32_t sound = Element(Load32(0x827D1F0C), going, 192), volume = 0xC2800000;  // lis -32131 + 7948; -64 dB
        if ((Load16(sound + 4) & 0x80) != 0)
            volume = result = Call(ctx, base, sub_8213D038, going);
        Store32(sound + 180, volume);
        Store8(sound + 178, curve);
        Store32(sound + 184, kNone);
        Store32(sound + 188, time);
        Store16(sound + 4, Load16(sound + 4) | 0x80);
    }
    if (coming != kNone)
    {
        uint32_t sound = Element(Load32(0x827D1F0C), coming, 192);
        result = Call(ctx, base, sub_8213D038, coming);
        Store32(sound + 180, result);
        Store8(sound + 178, curve);
        Store32(sound + 188, kNone);
        Store32(sound + 184, time);
        Store16(sound + 4, Load16(sound + 4) | 0x80);
    }
    return result;
})

// collision_test_object_reference(r3 test {.., u8 +4 hit, +8 flags (8 bytes), +16, +20 point, +24 vector, .., +40 result, +44, +48, +52 fraction}, r4
// {.., +4 type, u16 +6 flags, +8 sphere, +24 object}) -> real +52: one of the right type near the line is tested (sub_8209F170).
H3_REPLACE_FLOAT(8209EE90, collision_test_object_reference, {
    ppc::FlushModeOff flushModeOff(ctx);
    uint32_t test = ctx.r3.u32, reference = ctx.r4.u32;
    uint64_t flags = ppc::Load64(test + 8);
    if ((objects::ShiftBit(uint32_t(int32_t(int8_t(Load8(reference + 4))))) & ((Load32(test + 12) >> 1) & 0x3FFF)) == 0)
        return objects::LoadFloat(test + 52);
    GuestFrame frame(ctx, base, 48);
    ctx.r3.u64 = flags;
    sub_8209EFA0(ctx, base);
    if ((ctx.r3.u32 & Load16(reference + 6)) != 0)
        return objects::LoadFloat(test + 52);
    ctx.f1.f64 = Real(reference + 20);
    if (!True(Call(ctx, base, sub_8209F098, Load32(test + 20), Load32(test + 24), reference + 8)))
        return objects::LoadFloat(test + 52);
    Store32(frame.Address(12), Load32(test + 40));  // stack arguments
    Store32(frame.Address(4), Load32(test + 36));
    ctx.r3.u64 = Load32(reference + 24);
    ctx.r4.u64 = 0;
    ctx.r5.u64 = ppc::Load64(test + 8);
    ctx.r6.u64 = Load32(test + 16);
    ctx.r7.u64 = Load32(test + 20);
    ctx.r8.u64 = Load32(test + 24);
    ctx.r9.u64 = Load32(test + 28);
    ctx.r10.u64 = Load32(test + 32);
    sub_8209F170(ctx, base);
    if (!True(ctx.r3.u32))
        return objects::LoadFloat(test + 52);
    double fraction;
    if ((Load16(test + 8) & 1) != 0)
        fraction = Real(0x8202251C);  // lis -32254 + 9500
    else
        fraction = Single(Single(Real(Load32(test + 40) + 4) - Real(test + 44)) * Real(test + 48));
    Store8(test + 4, 1);
    StoreFloat(test + 52, fraction);
    return objects::LoadFloat(test + 52);
})

// actor_update_squad_zone_choice(r3 actor) -> r3: asked to (u8 +34), and its wait (s16 +40) over: the zone sub_8254E638 finds, or after 3
// tries the one it had (+36), becomes its own (sub_82503138, sub_8251A030, sub_8255A1B8); else it waits again.
H3_REPLACE_INT(820B4980, actor_update_squad_zone_choice, {
    uint32_t handle = ctx.r3.u32, actor = Actor(ctx, handle);
    if (Load8(actor + 34) == 0)
        return handle;
    if (Short(actor + 40) > 0)
        Store16(actor + 40, Load16(actor + 40) - 1);
    if (Load16(actor + 40) != 0)
        return handle;
    uint32_t zone = Call(ctx, base, sub_8254E638, handle, Call(ctx, base, sub_820CB988, handle));
    if (zone == kNone)
    {
        zone = Load32(actor + 36);
        if (zone == kNone || Short(actor + 42) < 3)
        {
            uint32_t ticks = Load16(objects::TlsSlot(ctx, tls::kGameTimeGlobals) + 4);
            Store16(actor + 42, Load16(actor + 42) + 1);
            Store16(actor + 40, ticks * 3);
            return zone;
        }
    }
    uint32_t result = zone;
    if (zone != Load32(actor + 48))
    {
        Call(ctx, base, sub_82503138, handle, uint32_t(int32_t(int16_t(zone))));
        result = Call(ctx, base, sub_8251A030, handle, kNone, 0u);
        if (Load32(actor + 1456) != kNone)
            result = Call(ctx, base, sub_8255A1B8, handle, kNone);
    }
    Store8(actor + 34, 0);
    return result;
})

// sound_channel_pop_entry(r3 channel {u16 state, u16 flags, +4 three entries}, r4 entry) -> r3: one entry less (the counts in the bits 3 to 5
// and 6 to 8): it released, the others moved up; the state (bits 12 to 15) 4 with one left, without 3, or 1 with the flag 8.
H3_REPLACE_INT(82137990, sound_channel_pop_entry, {
    uint32_t channel = ctx.r3.u32, entry = ctx.r4.u32;
    Store16(channel, OneLess3(OneLess3(Load16(channel), 3), 6));
    Call(ctx, base, sub_82137AA8, entry);
    Call(ctx, base, sub_8258DEF0, channel + 4, channel + 8, uint32_t(Count3(Load16(channel), 6)) * 4);
    int32_t count = Count3(Load16(channel), 6);
    uint32_t result = Call(ctx, base, sub_8258E5C0, channel + uint32_t(count + 1) * 4, 0u, uint32_t(2 - count) * 4);
    count = Count3(Load16(channel), 6);
    if (count == 1)
        Store16(channel, (Load16(channel) & 0xFFF) | 0x4000);
    else if (count == 0)
        Store16(channel, (Load16(channel) & 0xFFF) | ((Load16(channel + 2) & 8) != 0 ? 0x1000 : 0x3000));
    return result;
})

// animation_function_evaluate(r3 {count, pieces: u8 kind, +4 end, ..}, f1 x) -> real: of the first piece x isn't past: a line (kind 4, 16
// bytes), a cubic (7, 24 bytes) or sub_822A6A28's (10, 36 bytes); or 0.
H3_REPLACE_FLOAT(820EA900, animation_function_evaluate, {
    ppc::FlushModeOff flushModeOff(ctx);
    uint32_t function = ctx.r3.u32, piece = function + 4;
    double x = ctx.f1.f64;
    for (int32_t i = 0; i < int32_t(Load32(function)); ++i)
    {
        uint32_t kind = Load8(piece);
        if ((kind == 4 || kind == 7 || kind == 10) && !(x > Real(piece + 4)))
        {
            if (kind == 4)
                return float(Real(piece + 8) * x + Real(piece + 12));
            if (kind == 7)
            {
                double square = Single(x * x), cube = Single(square * x);
                double sum = Single(Real(piece + 12) * square + Single(Real(piece + 16) * x));
                return float(Single(cube * Real(piece + 8) + sum) + Real(piece + 20));
            }
            ctx.f1.f64 = x;
            Call(ctx, base, sub_822A6A28, piece + 8);
            return float(ctx.f1.f64);
        }
        piece += kind == 4 ? 16 : kind == 7 ? 24 : 36;
    }
    return objects::LoadFloat(0x8202251C);  // lis -32254 + 9500
})

// hull_edge_is_usable(r3 {.., +8 edges, +68 vertices}, r4 edge) -> bool: without the flag 0x20 always; else its vertex (20 bytes) has 3 or
// more (u8 +3), and for a whole edge (the high bit) the other end's too.
H3_REPLACE_INT(82085EB8, hull_edge_is_usable, {
    uint32_t hull = ctx.r3.u32, edge = ctx.r4.u32, edges = Load32(Load32(hull + 8) + 68);
    uint32_t entry = edges + (edge & 0xFFFF) * 8;
    if ((Load8(entry + 2) & 0x20) == 0)
        return 1;
    uint32_t vertices = Load32(Load32(Load32(Load32(hull + 68))) + 68);
    auto usable = [&](uint32_t end) { return Load8(vertices + (Load32(end + 4) & 0xFFFF) * 20 + 3) >= 3; };
    if ((edge & 0x80000000) != 0 && !usable(edges + ((edge | 1) & 0xFFFF) * 8))
        return 0;
    return usable(entry) ? 1u : 0u;
})

// screen_flashes_update() -> r3: the timed values of TLS 432 (16 bytes: real, +8 start, s16 +12 first, s16 +14 step; the bits +632): the ones
// over are taken out, the others summed up in the 30 reals at +512.
H3_REPLACE_INT(820D5D60, screen_flashes_update, {
    ppc::FlushModeOff flushModeOff(ctx);
    uint32_t values = objects::TlsSlot(ctx, 432), used = values + 632;
    GuestFrame frame(ctx, base, 48);
    uint32_t iterator = frame.Address(0);
    Store32(iterator, 0);
    Store32(iterator + 4, Load32(used));
    for (uint32_t i = Call(ctx, base, sub_820D5E80, iterator); i != kNone; i = Call(ctx, base, sub_820D5E80, iterator))
    {
        uint32_t value = values + i * 16, now = Load32(objects::TlsSlot(ctx, tls::kGameTimeGlobals) + 12);
        uint32_t word = used + uint32_t(int32_t(i) >> 5) * 4;
        if (int32_t(now - Load32(value + 8)) > Short(value + 14))
            Store32(word, Load32(word) & ~(1u << (i & 31)));
    }
    Call(ctx, base, sub_8258E5C0, values + 512, 0u, 120u);
    Store32(iterator, 0);
    Store32(iterator + 4, Load32(used));
    for (uint32_t i = Call(ctx, base, sub_820D5E80, iterator); i != kNone; i = Call(ctx, base, sub_820D5E80, iterator))
    {
        uint32_t value = values + i * 16;
        for (int32_t tick = Short(value + 12); tick < 30; tick += Short(value + 14))
        {
            uint32_t sum = values + 512 + uint32_t(tick) * 4;
            StoreFloat(sum, Single(Real(sum) + Real(value)));
        }
    }
    return kNone;
})

// object_attachment_create(r3 object) -> r3: without a light (+160), if sub_82112470 takes its definition: room made from its outermost parent on
// (sub_821BE128) unless there is some (sub_821BBFC8), a new one (sub_82250618, sub_82250708), its state (sub_821BB850).
H3_REPLACE_INT(821BB730, object_attachment_create, {
    uint32_t object = ctx.r3.u32, data = Data(ctx, object);
    uint32_t result = Call(ctx, base, sub_82103460);
    if (Load32(data + 160) != kNone)
        return result;
    result = Call(ctx, base, sub_82112470, object, Load32(data));
    if (!True(result))
        return result;
    Store32(data + 172, Load32(data + 172) & ~0x2000u);
    constexpr uint32_t kLights = 0x8274B910, kPending = 0x82F02CF0;  // lis -32139 - 18160, lis -32016 + 11504
    if (Load8(kLights + 80) != 0)
    {
        if (!True(Call(ctx, base, sub_821BBFC8, Load32(data))))
        {
            uint32_t root = kNone;
            for (uint32_t parent = object; parent != kNone; parent = Load32(Data(ctx, parent) + 16))
                root = parent;
            Call(ctx, base, sub_821BE128, root);
        }
        uint32_t light = Call(ctx, base, sub_82250618, object);
        Store32(data + 160, light);
        Call(ctx, base, sub_82250708, light);
        Call(ctx, base, sub_821BB850, object, (Load32(data + 172) >> 7) & 1);
    }
    if (Load8(kPending) != 0 && Load8(kLights + 83) == 0)
    {
        Store8(kLights + 83, 0);
        Store8(kPending, 0);
    }
    return Call(ctx, base, sub_82103460);
})

// actor_collect_firing_points(r3 actor, r4 s16 kind, r5, r6, r8 options or 0) -> r3: sub_8211BF10 for every point sub_820CBA08 and
// sub_820CBDB0 go over; of the kind 2 with the point's own two halfwords (10 bytes).
H3_REPLACE_INT(8211BDE8, actor_collect_firing_points, {
    uint32_t actor = ctx.r3.u32, kind = ctx.r4.u32, a = ctx.r5.u32, b = ctx.r6.u32, options = ctx.r8.u32;
    uint32_t zones = Call(ctx, base, sub_820CB690, actor), all = options != 0 ? Load8(options + 2008) : 0;
    uint32_t vehicle = Call(ctx, base, sub_820CB910, actor), place = Call(ctx, base, sub_820CB988, actor);
    GuestFrame frame(ctx, base, 112);
    uint32_t iterator = frame.Address(16);
    uint32_t result = Call(ctx, base, sub_820CBA08, iterator, uint32_t(int32_t(int16_t(kind))), zones, place, all, vehicle);
    if (Load16(iterator) == 2 && options != 0)
        Store16(options + 2010, Load16(iterator + 12));
    while (int16_t(Call(ctx, base, sub_820CBDB0, iterator)) != -1)
    {
        uint32_t first = 0, second = 0;
        if (Load16(iterator) == 2)
        {
            uint32_t point = Load32(Load32(iterator + 24) + 4) + uint32_t(Short(iterator + 8)) * 10;
            first = Load16(point);
            second = Load16(point + 2);
        }
        Store16(frame.Address(6), second);  // stack argument
        Call(ctx, base, sub_8211BF10, actor, uint32_t(Short(iterator + 10)), uint32_t(Short(iterator + 4)), a, b, 512u, options, first);
    }
    return result;
})

// physics_contact_point_callback(r3 listener, r4 event {two bodies, +8, +12 owner, +32, +36, u16 +48}) -> r3: sub_82106280 on the two objects, the
// event's own first (argument 2: the two turned around).
H3_REPLACE_INT(82106158, physics_contact_point_callback, {
    uint32_t listener = ctx.r3.u32, event = ctx.r4.u32;
    if (Load32(event + 32) == 1)
        return listener;
    uint32_t bodies[] = {Load32(event), Load32(event + 4)};
    uint32_t owners[] = {BodyOwner(bodies[0]), BodyOwner(bodies[1])};
    if (owners[0] == 0 || owners[1] == 0 || Load32(event + 8) != 1)
        return listener;
    uint32_t own = Load32(event + 12) == owners[0] ? 0 : 1, other = 1 - own;
    GuestFrame frame(ctx, base, 16);
    Store32(frame.Address(4), bodies[other]);  // stack argument
    return Call(ctx, base, sub_82106280, listener - 4, own, Load32(event + 36), uint32_t(Load16(event + 48)), bodies[own], bodies[other], owners[own],
        owners[other]);
})

// network_sessions_update() -> r3: sub_823B3190, sub_823B38D8 for each of the three sessions in use (0x82F28D80), sub_823B5630; then a new
// map name of the session's (64 bytes) is kept (0x8280A278) and counted (0x8273A8FC).
H3_REPLACE_INT(82090828, network_sessions_update, {
    Call(ctx, base, sub_823B3190);
    for (uint32_t i = 0; i < 3; ++i)
    {
        uint32_t session = Load32(Load32(0x82F28D80) + i * 4);  // lis -32013 - 31800 + 2488
        if (Load32(session + 0x679F8) != 0)
            Call(ctx, base, sub_823B38D8, session);
    }
    uint32_t result = Call(ctx, base, sub_823B5630), session = LiveSession();
    if (session == 0)
        return result;
    uint32_t parameter = session + 20232 + 0x62974;
    if ((Load32(parameter + 40) & 1) == 0)
        return result;
    constexpr uint32_t kKnown = 0x8280A278, kChanges = 0x8273A8FC;  // lis -32127 - 24008 + 64, lis -32140 - 22276
    GuestFrame frame(ctx, base, 96);
    uint32_t name = frame.Address(0);
    Call(ctx, base, sub_82082070, name, parameter + 44, 64u);
    Store8(name + 63, 0);
    result = Call(ctx, base, sub_8258F280, name, kKnown, 64u);
    if (result == 0)
        return result;
    result = Call(ctx, base, sub_82082070, kKnown, name, 64u);
    Store8(kKnown + 63, 0);
    Store32(kChanges, Load32(kChanges) + 1);
    return result;
})

// animation_manager_start_named(r3 manager {.., +124 graph, +132, +136 and +140 classes}, r4 target, r5 class, r6 type (226 or -1: its own), r7
// name, r8 s16 flags) -> r3: the animation sub_821214B0 finds, started with sub_8228E698; or 0.
H3_REPLACE_INT(82122200, animation_manager_start_named, {
    uint32_t manager = ctx.r3.u32, target = ctx.r4.u32, weaponClass = ctx.r5.u32, weaponType = ctx.r6.u32, name = ctx.r7.u32, flags = ctx.r8.u32;
    if (weaponClass == 226 || weaponClass == kNone)
        weaponClass = Load32(manager + 136);
    if (weaponType == 226 || weaponType == kNone)
        weaponType = Load32(manager + 140);
    if (Load32(manager + 124) == kNone)
        return 0;
    GuestFrame frame(ctx, base, 144);
    uint32_t found = frame.Address(16), any = frame.Address(20), weight = frame.Address(24), request = frame.Address(32);
    Store32(frame.Address(4), 0);  // stack argument
    uint32_t graph = objects::RawTagAddress(Load32(manager + 124));
    Call(ctx, base, sub_821214B0, found, graph, Load32(manager + 132), weaponClass, weaponType, name, 0u, 0u);
    Store32(any, kNone);
    Call(ctx, base, sub_821205D0, weight, manager, Load32(manager + 132), weaponClass, weaponType, name, any);
    if (Short(found + 2) < 0)
        return 0;
    Call(ctx, base, sub_820DCD10, request);
    Store32(request + 4, name);
    Store16(request + 12, flags);
    Store32(request, Load32(manager + 124));
    Store32(request + 8, Load32(found));
    Store8(request + 14, 2);
    Store32(request + 28, Load32(weight));
    Call(ctx, base, sub_82102A20, manager, request);
    return Call(ctx, base, sub_8228E698, manager, target, request);
})

// unit_get_aiming_object(r3 unit) -> object: in a vehicle's seat with the flag 1 or 8 (228 bytes) the vehicle; before it, one of the vehicle's
// children (units: types 0, 1 and 12) whose definition has the flag 0x8000000 (+248) and itself 0x4000000 (+4).
H3_REPLACE_INT(82099D70, unit_get_aiming_object, {
    uint32_t unit = ctx.r3.u32;
    if (unit == kNone)
        return unit;
    uint32_t data = Data(ctx, unit), vehicle = Load32(data + 16);
    int32_t seat = Short(data + 582);
    if (vehicle == kNone || seat == -1)
        return unit;
    uint32_t vehicleData = Data(ctx, vehicle), seats = Load32(objects::RawTagAddress(Load32(vehicleData)) + 676);
    uint32_t result = (Load32(seats + uint32_t(seat) * 228) & 9) != 0 ? vehicle : unit;
    for (uint32_t child = Load32(vehicleData + 12); child != kNone; child = Load32(Data(ctx, child) + 8))
    {
        uint32_t childData = Call(ctx, base, sub_820AC748, child, 4099u);
        if (childData != 0 && (Load32(objects::RawTagAddress(Load32(childData)) + 248) & 0x08000000) != 0 &&
            (Load32(childData + 4) & 0x04000000) != 0)
            return child;
    }
    return result;
})
