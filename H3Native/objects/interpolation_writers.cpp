// Values that move toward their targets (docs/ROADMAP.md 6.4 simulation;
// addresses 820D-820E, 821A, 8225): a random shake offset, the two slots of
// a controller's fading values, the lights of an object's markers, a
// model's regions by node, decompiled as H3_REPLACE_STORES (replace.h).
// The callees store only to their stack or an output given in a
// GuestFrame; they are called (guest_call.h). Frames are recorded
// (cseries/call_frame.h). Float natives turn flush mode off and decline on
// NaN inputs. Reads that follow a store go through a StoreOverlay. Names
// are guesses ("name unconfirmed").

#include "cseries/call_frame.h"
#include "cseries/data_array.h"
#include "cseries/ppc_float.h"
#include "cseries/store_overlay.h"
#include "game/game_state_layout.h"
#include "guest_call.h"
#include "objects/object_reads.h"
#include "replace.h"

#include <cmath>
#include <cstdint>
#include <optional>

PPC_EXTERN_FUNC(sub_82081428);  // cosine (hooked)
PPC_EXTERN_FUNC(sub_820A2B80);  // a real quantized to bits
PPC_EXTERN_FUNC(sub_822002E8);  // a marker light's index
PPC_EXTERN_FUNC(sub_8225A2C8);  // a region's node and marker

namespace
{
    namespace objects = h3::native::objects;
    namespace cseries = h3::native::cseries;
    namespace ppc = h3::native::cseries::ppc;
    namespace tls = h3::native::game::tls;
    using h3::native::Call;
    using h3::native::GuestFrame;
    using cseries::PushFrame;
    using cseries::Store64;
    using cseries::StoreOverlay;
    using objects::FloatRegisterBits;
    using objects::RawTagAddress;
    using objects::Single;
    using objects::SingleBits;

    constexpr uint32_t kNone = 0xFFFFFFFF;
    // lis -32254 (0x82020000) + 9500 0.0, + 8700 1.0, + 11712 0.5, + 20224;
    // lis -32256 + 2868 1 / 65535; lis -32252 - 21896 0.001; lis -32131
    // (0x827D0000) + 7952 the time globals, - 248 the scenario; lis -32139
    // - 18532 the current bsp.
    constexpr uint32_t kRealZero = 0x8202251C;
    constexpr uint32_t kRealOne = 0x820221FC;
    constexpr uint32_t kRealHalf = 0x82022DC0;
    constexpr uint32_t kTurnScale = 0x82024F00;
    constexpr uint32_t kRandomScale = 0x82000B34;
    constexpr uint32_t kRealThousandth = 0x8203AA78;
    constexpr uint32_t kTime = 0x827D1F10;
    constexpr uint32_t kScenario = 0x827CFF08;
    constexpr uint32_t kCurrentBsp = 0x8274B79C;

    // value held in [-most, most], as the originals' branches do it.
    double Limit(double value, double most) { return !(value > -most) ? -most : value < most ? value : most; }
}

// shake_offset_update(r3 shake, r7 bool flat, r8 out vector, f1 size, f2 /
// f3 least / most seconds) -> r3 as it came: past its ticks (u16 +2 of u16
// +0) it starts from its target (+4 to +16) toward a new random one (z 0.0
// when flat) for a random time; out = on the way there, eased by a cosine.
// Saves r28-r31, f30 / f31, a 160-byte frame (name unconfirmed).
H3_REPLACE_STORES(820D36E0, shake_offset_update, {
    ppc::FlushModeOff flushModeOff(ctx);
    StoreOverlay memory(stores);
    auto real = [&](uint32_t address) { return double(memory.LoadFloat(address)); };
    uint32_t sp = ctx.r1.u32, shake = ctx.r3.u32, out = ctx.r8.u32;
    bool flat = (ctx.r7.u32 & 0xFF) != 0;
    double size = ctx.f1.f64, least = ctx.f2.f64, most = ctx.f3.f64, zero = real(kRealZero), half = real(kRealHalf);
    Store64(memory, sp - 56, ctx.f30.u64);
    Store64(memory, sp - 48, ctx.f31.u64);
    PushFrame(memory, ctx, 28, 160);
    int32_t ticks = int16_t(uint16_t(memory.Load16(shake + 2) + 1)), length = int16_t(memory.Load16(shake));
    memory.Store16(shake + 2, uint16_t(ticks));
    if (std::isnan(size) || std::isnan(least) || std::isnan(most))
        return std::nullopt;
    if (ticks > length)
    {
        uint32_t seedAt = objects::TlsSlot(ctx, 700), seed = memory.Load32(seedAt);
        auto random = [&](double from, double range) {
            seed = seed * 0x19660D + 0x3C6EF35F;
            return Single(Single(Single(double(seed >> 16)) * real(kRandomScale)) * range + from);
        };
        for (uint32_t i = 0; i < 12; i += 4)
            memory.Store32(shake + 16 + i, memory.Load32(shake + 4 + i));
        double range = Single(size - -size);
        memory.Store32(shake + 4, SingleBits(random(-size, range)));
        memory.Store32(shake + 8, SingleBits(random(-size, range)));
        memory.Store32(shake + 12, SingleBits(flat ? zero : random(-size, range)));
        double seconds = random(least, Single(most - least));
        memory.Store32(seedAt, seed);
        double rate = Single(double(int16_t(memory.Load16(objects::TlsSlot(ctx, tls::kGameTimeGlobals) + 4))));
        length = objects::TruncateToInt32(Single(seconds * rate + half));
        length = length < 1 ? 1 : length;
        ticks = 0;
        memory.Store16(shake + 2, 0);
        memory.Store16(shake, uint16_t(length));
        length = int16_t(uint16_t(length));
    }
    double left = zero;
    if (length > 0)
    {
        ctx.f1.f64 = Single(Single(Single(double(ticks)) / Single(double(length))) * real(kTurnScale));
        Call(ctx, base, sub_82081428, shake);
        left = Single(Single(ctx.f1.f64) * half + half);
    }
    double part = Single(real(kRealOne) - left);
    for (uint32_t i = 0; i < 12; i += 4)
    {
        double from = real(shake + 16 + i), value = Single(Single(real(shake + 4 + i) - from) * part + from);
        if (i == 8 && flat)
            value = zero;
        if (std::isnan(value))
            return std::nullopt;
        memory.Store32(out + i, SingleBits(value));
    }
    return shake;
})

// fading_values_update() -> 1: the time globals' wanted entries (28 bytes
// at +492, count +548: {rate, -, id, x, y, a, b}) move the two 28-byte
// slots (+552: {rate, amount, id, x, y, a, b}) with the same id, or a faded
// one, toward them by the rate x seconds (+608), x and y faster; slots no
// one wants fade out. r29-r31 and the slots used (sp - 48) recorded, no
// frame (name unconfirmed).
H3_REPLACE_STORES(821A36B8, fading_values_update, {
    ppc::FlushModeOff flushModeOff(ctx);
    StoreOverlay memory(stores);
    auto real = [&](uint32_t address) { return double(memory.LoadFloat(address)); };
    uint32_t sp = ctx.r1.u32, globals = memory.Load32(kTime), slots = globals + 552, used = 0;
    double seconds = real(globals + 608), faded = real(kRealThousandth), one = real(kRealOne);
    cseries::SaveRegisters(memory, ctx, 29);
    bool nan = false;
    auto approach = [&](uint32_t at, double target, double most) {
        double value = real(at);
        value = Single(value + Limit(Single(target - value), most));
        nan |= std::isnan(value);
        memory.Store32(at, SingleBits(value));
    };
    if (int32_t(memory.Load32(globals + 548)) > 64 || std::isnan(seconds))
        return std::nullopt;
    for (int32_t i = 0; i < int32_t(memory.Load32(globals + 548)); i++)
    {
        uint32_t entry = globals + 492 + uint32_t(i) * 28, id = memory.Load32(entry + 8), pick = kNone;
        if (id == kNone)
            continue;
        for (uint32_t s = 0; s < 2; s++)
        {
            if ((used >> s & 1) != 0)
                continue;
            if (memory.Load32(slots + s * 28 + 8) == id)
            {
                pick = s;
                break;
            }
            if (!(real(slots + s * 28 + 4) > faded))
                pick = s;
        }
        if (pick == kNone)
            continue;
        uint32_t slot = slots + pick * 28;
        double step = Single(seconds * real(entry)), fast = Single(step * real(kTurnScale));
        if (std::isnan(step))
            return std::nullopt;
        for (uint32_t axis = 12; axis < 20; axis += 4)
            if (real(slot + 4) > faded)
                approach(slot + axis, real(entry + axis), fast);
            else
                memory.Store32(slot + axis, FloatRegisterBits(memory.Load32(entry + axis)));
        approach(slot + 24, real(entry + 24), step);
        approach(slot + 20, real(entry + 20), step);
        approach(slot + 4, one, step);
        memory.Store32(slot, FloatRegisterBits(memory.Load32(entry)));
        memory.Store32(slot + 8, id);
        used |= 1u << pick;
    }
    for (uint32_t s = 0; s < 2; s++)
        if ((used >> s & 1) == 0)
        {
            uint32_t amountAt = slots + s * 28 + 4;
            double amount = real(amountAt), value = Single(amount + Limit(-amount, Single(real(slots + s * 28) * seconds)));
            nan |= std::isnan(value);
            memory.Store32(amountAt, SingleBits(value));
        }
    if (nan)
        return std::nullopt;
    memory.Store32(sp - 48, used);
    return 1;
})

// object_marker_lights_update(r3 object): the bsp lights of its markers
// (s16 +562 first, +564 count, cluster s16 +566): on (a bit in TLS 696)
// with the light function's value (TLS 296, 12 bytes, with flag 0x100) or
// its own (+372) not 0.0, and as bright (TLS 256, u16) as that of the way
// between the definition's +412 and +408. Saves r24-r31, a 160-byte frame.
// Result: the r3 the last call leaves (name unconfirmed).
H3_REPLACE_STORES(820EEE48, object_marker_lights_update, {
    ppc::FlushModeOff flushModeOff(ctx);
    StoreOverlay memory(stores);
    auto real = [&](uint32_t address) { return double(memory.LoadFloat(address)); };
    auto half = [&](uint32_t address) { return int32_t(int16_t(memory.Load16(address))); };
    uint32_t result = ctx.r3.u32, headers = memory.Load32(objects::TlsSlot(ctx, tls::kObjects) + 68);
    uint32_t data = memory.Load32(headers + ((result << 4) & 0x000FFFF0) + 12), definition = RawTagAddress(memory.Load32(data));
    PushFrame(memory, ctx, 24, 160);
    double zero = real(kRealZero), one = real(kRealOne), level = real(data + 372), dark = real(definition + 412);
    uint32_t function = memory.Load32(data + 368);
    bool on = false;
    if (function != kNone)
    {
        if ((memory.Load32(data + 352) & 0x100) != 0)
            on = real(memory.Load32(objects::TlsSlot(ctx, 296) + 68) + (function & 0xFFFF) * 12 + 4) != zero;
        on = on || level != zero;
    }
    double brightness = Single(Single(real(definition + 408) - dark) * level + dark);
    if (std::isnan(brightness))
        return std::nullopt;
    brightness = !(brightness > zero) ? zero : brightness < one ? brightness : one;
    int32_t first = half(data + 562), count = half(data + 564), cluster = half(data + 566);
    for (int32_t i = first; i < first + count; i++)
    {
        uint32_t scenario = memory.Load32(kScenario);
        uint32_t bsp = memory.Load32(memory.Load32(scenario + 88) + memory.Load32(kCurrentBsp) * 36 + 4) * 44;
        uint32_t lists = memory.Load32(memory.Load32(scenario + 64) + bsp + 36) + uint32_t(cluster * 24);
        uint32_t light = memory.Load16(memory.Load32(lists + 16) + uint32_t(i) * 2);
        int32_t packed = int16_t(uint16_t(uint32_t(cluster) << 10 | (light & 0x3FF)));
        int32_t bit = int32_t(uint32_t(packed) << 22) >> 22, group = packed >> 10;
        uint32_t word = objects::TlsSlot(ctx, 696) + uint32_t(group * 64) + uint32_t((bit >> 5) * 4), mask = 1u << (bit & 31);
        memory.Store32(word, on ? memory.Load32(word) | mask : memory.Load32(word) & ~mask);
        if (cluster == -1)
            continue;
        ctx.f1.f64 = brightness;
        ctx.f2.f64 = zero;
        ctx.f3.f64 = one;
        uint32_t value = Call(ctx, base, sub_820A2B80, result, uint32_t(i), data, 16u, 0u, 0u);
        result = Call(ctx, base, sub_822002E8, uint32_t(cluster), uint32_t(i));
        memory.Store16(objects::TlsSlot(ctx, 256) + (result + 28) * 2, uint16_t(value));
    }
    return result;
})

// object_regions_by_node(r3 out, r4 object, r5 bool all) -> out: for each
// of its model's nodes ({bytes, count +64}, 68 bytes at +4, how many at +0;
// those without at +17412) the collision model's (176 bytes) regions there,
// all or only those the object has (sub_8225A2C8). Saves r23-r31, a
// 176-byte frame (name unconfirmed).
H3_REPLACE_STORES(82259FD0, object_regions_by_node, {
    StoreOverlay memory(stores);
    uint32_t out = ctx.r3.u32, object = ctx.r4.u32;
    bool all = (ctx.r5.u32 & 0xFF) != 0;
    PushFrame(memory, ctx, 23, 176);
    uint32_t headers = memory.Load32(objects::TlsSlot(ctx, tls::kObjects) + 68);
    uint32_t data = memory.Load32(headers + ((object << 4) & 0x000FFFF0) + 12);
    uint32_t model = memory.Load32(RawTagAddress(memory.Load32(data)) + 64), shapes = kNone;
    memory.Store32(out, 0);
    if (model != kNone)
        shapes = memory.Load32(RawTagAddress(model) + 60);
    if (shapes == kNone)
        return out;
    shapes = RawTagAddress(shapes);
    int32_t nodes = int32_t(memory.Load32(shapes + 312)), regions = int32_t(memory.Load32(shapes + 88));
    if (nodes > 256 || regions > 0x4000)
        return std::nullopt;
    memory.Store32(out, uint32_t(nodes));
    for (int32_t i = 0; i < nodes; i++)
        memory.Store32(out + 68 + uint32_t(i) * 68, 0);
    memory.Store32(out + 17476, 0);
    for (int32_t i = 0; i < regions; i++)
    {
        uint32_t region = memory.Load32(shapes + 92) + uint32_t(i) * 176;
        int32_t node = int16_t(memory.Load16(region));
        uint32_t list = node == -1 ? out + 17412 : out + 4 + uint32_t(node * 68);
        if (!all)
        {
            GuestFrame buffer(ctx, base, 16);
            Call(ctx, base, sub_8225A2C8, object, model, uint32_t(int32_t(int16_t(memory.Load16(region + 2)))),
                uint32_t(int32_t(int16_t(memory.Load16(region + 4)))), buffer.Address(0), buffer.Address(4));
            if (objects::Load32(buffer.Address(0)) == kNone || objects::Load32(buffer.Address(4)) == kNone)
                continue;
        }
        uint32_t count = memory.Load32(list + 64);
        memory.Store8(list + count, uint8_t(i));
        memory.Store32(list + 64, count + 1);
    }
    return out;
})
