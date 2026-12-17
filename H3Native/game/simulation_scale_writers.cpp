// Scales, ranges and schedules (docs/ROADMAP.md 6.4 simulation; addresses
// 820F-8237): periodic work spread over 30 ticks, a light's level of
// detail, a point inside a cylinder, a sound's pitch on its speaker and an
// object's exported function values, decompiled as H3_REPLACE_STORES
// (replace.h). The callees store only to their stack or an output given in
// a GuestFrame; they are called (guest_call.h). Frames are recorded
// (cseries/call_frame.h), the saved float registers too. Float natives
// decline when the host is in flush mode and on NaN inputs. Reads that
// follow a store go through a StoreOverlay. Names are guesses ("name
// unconfirmed").

#include "cseries/call_frame.h"
#include "cseries/ppc_float.h"
#include "cseries/store_overlay.h"
#include "game/game_state_layout.h"
#include "guest_call.h"
#include "objects/object_reads.h"
#include "replace.h"

#include <bit>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <optional>

PPC_EXTERN_FUNC(sub_82119DE8);  // the first set bit of a mask
PPC_EXTERN_FUNC(sub_82330758);  // the least loaded phase for a period
PPC_EXTERN_FUNC(sub_82098C90);  // pow
PPC_EXTERN_FUNC(sub_820ADE58);  // matrix4x3_transform_point
PPC_EXTERN_FUNC(sub_820D1230);  // squared distance from a point to a segment
PPC_EXTERN_FUNC(sub_820F8500);  // sound_class_get
PPC_EXTERN_FUNC(sub_820AC748);  // object_try_and_get_and_verify_type
PPC_EXTERN_FUNC(sub_821F66E0);
PPC_EXTERN_FUNC(sub_8223DFF8);  // a sound's length
PPC_EXTERN_FUNC(sub_820DA2E8);
PPC_EXTERN_FUNC(sub_82143A28);  // fmod
PPC_EXTERN_FUNC(sub_82372970);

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
    using objects::Single;
    using objects::SingleBits;

    constexpr uint32_t kNone = 0xFFFFFFFF;
    // lis -32254 (0x82020000) + 9488: from it - 788 1.0, + 12 0.0, + 2220
    // 0.1, + 8, + 7508 5.0, three tables by s8 index + 31444 / + 31492 / +
    // 31540; + 9496 + 2216 0.5.
    constexpr uint32_t kLodBase = 0x82022510;
    constexpr uint32_t kRealOne = 0x820221FC;
    constexpr uint32_t kRealZero = 0x8202251C;
    constexpr uint32_t kRealTenth = 0x82022DBC;
    constexpr uint32_t kRealHalf = 0x82022DC0;
    constexpr uint32_t kRealFive = 0x82024264;
    constexpr uint32_t kRealTen = 0x82022850;
    constexpr uint32_t kLightFrame = 0x827FC35C;  // lis -32128 (0x82800000) - 15528 + 4
    // lis -32254 + 21732, - 3032 from it 0.0001; lis -32256 + 3296 and +
    // 3208 (doubles), + 2540; lis -32253 - 20612; lis -32252 - 21896 0.001.
    constexpr uint32_t kCylinderHeight = 0x820254E4;
    constexpr uint32_t kLeastSize = 0x8202490C;
    constexpr uint32_t kCylinderSlack = 0x82000CE0;
    constexpr uint32_t kDoubleOne = 0x82000C88;
    constexpr uint32_t kMostPitchDrop = 0x820009EC;
    constexpr uint32_t kMostPitchRise = 0x82022518;
    constexpr uint32_t kPitchScale = 0x8202AF7C;
    constexpr uint32_t kRealThousandth = 0x8203AA78;
    constexpr uint32_t kSoundPlayback = 0x827E3640;  // lis -32130 (0x827E0000) + 13888
    constexpr uint32_t kRecords300 = 0x8279D458;     // lis -32134 (0x827A0000) - 11176

    uint32_t ObjectData(const StoreOverlay& memory, const PPCContext& ctx, uint32_t object)
    {
        return memory.Load32(memory.Load32(objects::TlsSlot(ctx, tls::kObjects) + 68) + ((object << 4) & 0x000FFFF0) + 12);
    }
    double LoadDouble(const StoreOverlay& memory, uint32_t address)
    {
        uint64_t bits = uint64_t(memory.Load32(address)) << 32 | memory.Load32(address + 4);
        double value;
        std::memcpy(&value, &bits, sizeof(value));
        return value;
    }

    // 820D5E80 over a one-word iterator {words done, bits}: the next set
    // bit, taken out; -1 at the end.
    int32_t NextBit(StoreOverlay& memory, uint32_t iterator)
    {
        if (int32_t(memory.Load32(iterator)) >= 1)
            return -1;
        uint32_t bits = memory.Load32(iterator + 4);
        if (bits == 0)
        {
            memory.Store32(iterator, 1);
            return -1;
        }
        memory.Store32(iterator + 4, bits & (bits - 1));
        return std::countr_zero(bits);
    }
}

// schedule_work_set(r3 key, r4 period in ticks, f1 cost) -> the phase or
// NONE: of TLS 432's 32 entries (16 bytes: cost, key, time, s16 phase, s16
// period; bits in use at +632) the key's, or a free one: its cost leaves
// the 30 ticks' loads (+512) at the old phase and joins at the new one
// (sub_82330758). Periods above 30 count as 30, below 2 nothing. Saves
// r26-r31, a 144-byte frame (name unconfirmed).
H3_REPLACE_STORES(820F1968, schedule_work_set, {
    if (ppc::FlushModeOn() || std::isnan(ctx.f1.f64))
        return std::nullopt;
    StoreOverlay memory(stores);
    uint32_t key = ctx.r3.u32, iterator = PushFrame(memory, ctx, 26, 144) + 80;
    int32_t period = ctx.r4.s32 < 30 ? ctx.r4.s32 : 30, slot;
    double cost = ctx.f1.f64;
    if (period <= 1)
        return kNone;
    uint32_t table = objects::TlsSlot(ctx, 432), used = memory.Load32(table + 632);
    memory.Store32(iterator, 0);
    memory.Store32(iterator + 4, used);
    do
        slot = NextBit(memory, iterator);
    while (slot != -1 && memory.Load32(table + uint32_t(slot) * 16 + 4) != key);
    if (slot == -1)
    {
        memory.Store32(iterator, ~used);
        {
            GuestFrame buffer(ctx, base, 16);
            h3::GuestRef<uint32_t>(buffer.Address(0)) = ~used;
            slot = int32_t(Call(ctx, base, sub_82119DE8, buffer.Address(0), 32u));
        }
        if (slot == -1)
            return kNone;
        memory.Store32(table + 632 + uint32_t(slot >> 5) * 4, used | (1u << (slot & 31)));
        memory.Store32(table + uint32_t(slot) * 16 + 4, key);
        memory.Store16(table + uint32_t(slot) * 16 + 12, 0xFFFF);
    }
    uint32_t entry = table + uint32_t(slot) * 16;
    int32_t before = int16_t(memory.Load16(entry + 12));
    uint32_t phase = Call(ctx, base, sub_82330758, uint32_t(before), uint32_t(period));
    auto add = [&](int32_t from, bool remove) {
        for (int32_t i = from; i < 30; i += period)
        {
            uint32_t load = table + uint32_t(i + 128) * 4;
            double value = double(memory.LoadFloat(load));
            memory.Store32(load, SingleBits(Single(remove ? value - cost : value + cost)));
        }
    };
    if (before != -1)
        add(before, true);
    add(int32_t(phase), false);
    memory.Store16(entry + 12, uint16_t(phase));
    memory.Store32(entry, SingleBits(cost));
    memory.Store16(entry + 14, uint16_t(period));
    memory.Store32(entry + 8, memory.Load32(objects::TlsSlot(ctx, tls::kGameTimeGlobals) + 12));
    return phase;
})

// light_detail_update(r3 light, r4 view, r5 camera, f1 scale) -> r3 as it
// came: the light's TLS 736 entry (24 bytes; started over for a new
// handle): +8 = a blend of its definition's two levels by its size on
// screen to a power, +12 how far that is above [0x82022518], x 5.0, in [0,
// 1]; a view that has it off (byte +17 + 2 x view) gets +8 x [0x82022510].
// Saves r28-r31, f30 / f31, a 144-byte frame (name unconfirmed).
H3_REPLACE_STORES(82334280, light_detail_update, {
    if (ppc::FlushModeOn())
        return std::nullopt;
    StoreOverlay memory(stores);
    auto real = [&](uint32_t address) { return double(memory.LoadFloat(address)); };
    auto byIndex = [&](uint32_t table, uint32_t index) {
        return real(kLodBase + table + uint32_t(int32_t(int8_t(memory.Load8(index))) * 4));
    };
    uint32_t handle = ctx.r3.u32, view = ctx.r4.u32, camera = ctx.r5.u32, sp = ctx.r1.u32;
    double scale = ctx.f1.f64, zero = real(kRealZero), one = real(kRealOne);
    Store64(memory, sp - 56, ctx.f30.u64);
    Store64(memory, sp - 48, ctx.f31.u64);
    PushFrame(memory, ctx, 28, 144);
    uint32_t light = memory.Load32(objects::TlsSlot(ctx, tls::kLights) + 68) + (handle & 0xFFFF) * 228;
    uint32_t entry = objects::TlsSlot(ctx, tls::kLightData) + (handle & 0xFFFF) * 24;
    uint32_t definition = objects::RawTagAddress(memory.Load32(light + 4));
    if (memory.Load32(entry + 4) != handle)
    {
        memory.Store32(entry + 8, SingleBits(one));
        memory.Store32(entry, memory.Load32(kLightFrame) - 1);
        for (uint32_t i = 0; i < 4; i++)
        {
            memory.Store8(entry + 16 + i * 2, 255);
            memory.Store8(entry + 17 + i * 2, 0);
        }
        memory.Store32(entry + 4, handle);
    }
    double dy = Single(real(light + 40) - real(camera + 44)), dz = Single(real(light + 44) - real(camera + 48));
    double dx = Single(real(light + 36) - real(camera + 40));
    double squared = Single(dy * dy);
    squared = Single(dz * dz + squared);
    squared = Single(dx * dx + squared);
    double distance = Single(std::sqrt(squared)), least = real(kRealTenth);
    double size = Single(real(light + 48) / Single((distance > least ? distance : least) * scale));
    if (std::isnan(distance) || std::isnan(size))
        return std::nullopt;
    size = size > zero ? (size < one ? size : one) : zero;
    ctx.f1.f64 = size;
    ctx.f2.f64 = byIndex(31540, definition + 130);
    uint32_t result = Call(ctx, base, sub_82098C90);
    double part = Single(ctx.f1.f64), rest = Single(one - part);
    double level = Single(byIndex(31444, definition + 128) * part);
    level = Single(byIndex(31492, definition + 129) * rest + level);
    if (std::isnan(level))
        return std::nullopt;
    memory.Store32(entry + 8, SingleBits(level));
    double above = Single(Single(level - real(kLodBase + 8)) * real(kRealFive));
    above = above > zero ? (above < one ? above : one) : zero;
    memory.Store32(entry + 12, SingleBits(above));
    if (memory.Load8(entry + (view + 8) * 2 + 1) != 0)
        memory.Store32(entry + 8, SingleBits(Single(real(entry + 8) * real(kLodBase))));
    return result;
})

// cylinder_test_point(r3 point, r4 matrix {.., +28 up, +40 position}, r7
// optional out distance, f1 radius, f2 height) -> bool: the point is within
// the height (x [0x82000CE0]) of the matrix's position along its up, and
// within the radius of the cylinder's axis. Saves r27-r31, f30 / f31, a
// 176-byte frame (name unconfirmed).
H3_REPLACE_STORES(822B1EF8, cylinder_test_point, {
    if (ppc::FlushModeOn())
        return std::nullopt;
    StoreOverlay memory(stores);
    auto real = [&](uint32_t address) { return double(memory.LoadFloat(address)); };
    uint32_t point = ctx.r3.u32, matrix = ctx.r4.u32, out = ctx.r7.u32, sp = ctx.r1.u32;
    double radius = ctx.f1.f64, height = ctx.f2.f64, least = real(kLeastSize);
    Store64(memory, sp - 64, ctx.f30.u64);
    Store64(memory, sp - 56, ctx.f31.u64);
    uint32_t frame = PushFrame(memory, ctx, 27, 176), axis = frame + 80, center = frame + 96;
    if (!(radius > least) || !(height > least))
        return 0;
    // 8219E8C8: the up vector normalized (left alone when it is zero).
    double up[3] = { real(matrix + 28), real(matrix + 32), real(matrix + 36) };
    double squared = Single(up[1] * up[1]);
    squared = Single(up[0] * up[0] + squared);
    squared = Single(up[2] * up[2] + squared);
    if (std::isnan(squared))
        return std::nullopt;
    if (squared != real(kRealZero))
    {
        double scale = Single(real(kRealOne) / Single(std::sqrt(squared)));
        for (double& v : up)
            v = Single(v * scale);
    }
    for (uint32_t i = 0; i < 3; i++)
    {
        memory.Store32(center + i * 4, SingleBits(up[i]));
        memory.Store32(axis + i * 4, SingleBits(up[i]));
    }
    auto along = [&](uint32_t p) {
        double sum = Single(real(p + 8) * up[2]);
        sum = Single(real(p + 4) * up[1] + sum);
        return Single(real(p + 0) * up[0] + sum);
    };
    double apart = ppc::Abs(Single(along(point) - along(matrix + 40)));
    if (std::isnan(apart))
        return std::nullopt;
    if (apart > height * LoadDouble(memory, kCylinderSlack))
        return 0;
    for (uint32_t i = 0; i < 3; i++)
        memory.Store32(axis + i * 4, SingleBits(Single(up[i] * height)));
    memory.Store32(center, SingleBits(real(kRealZero)));
    memory.Store32(center + 4, SingleBits(real(kRealZero)));
    memory.Store32(center + 8, SingleBits(Single(height * real(kCylinderHeight))));
    GuestFrame buffer(ctx, base, 32);
    for (uint32_t i = 0; i < 12; i += 4)
    {
        h3::GuestRef<uint32_t>(buffer.Address(i)) = memory.Load32(axis + i);
        h3::GuestRef<uint32_t>(buffer.Address(16 + i)) = memory.Load32(center + i);
    }
    Call(ctx, base, sub_820ADE58, matrix, buffer.Address(16), buffer.Address(16));
    for (uint32_t i = 0; i < 12; i += 4)
        memory.Store32(center + i, objects::Load32(buffer.Address(16 + i)));
    Call(ctx, base, sub_820D1230, point, buffer.Address(16), buffer.Address(0));
    double distance = ctx.f1.f64;
    if (std::isnan(distance))
        return std::nullopt;
    if (distance > Single(radius * radius))
        return 0;
    if (out != 0)
        memory.Store32(out, SingleBits(Single(std::sqrt(distance))));
    return 1;
})

namespace
{
    // 821FFD40 called with the stack pointer sp, return address lr and the
    // caller's r25 .. r31; rangeRegister is r5 (kept in r31).
    std::optional<uint32_t> SpeakerAnimate(StoreOverlay& memory, PPCContext& ctx, uint8_t* base, uint32_t sp, uint32_t lr,
        const uint64_t saved[7], uint32_t object, uint32_t sound, uint64_t rangeRegister, uint32_t permutation, double seconds)
    {
        auto real = [&](uint32_t address) { return double(memory.LoadFloat(address)); };
        uint32_t frame = sp - 160, range = uint32_t(rangeRegister), definition = objects::RawTagAddress(sound);
        uint64_t r31 = rangeRegister;
        for (uint32_t i = 0; i < 7; i++)
            Store64(memory, sp - 64 + i * 8, saved[i]);
        memory.Store32(sp - 8, lr);
        memory.Store32(frame, sp);
        if ((memory.Load16(definition) & 0x100) != 0)
            return object;
        uint32_t result = Call(ctx, base, sub_820F8500, uint32_t(int32_t(int8_t(memory.Load8(definition + 2)))));
        int32_t mouth = int16_t(memory.Load16(definition + 18));
        if (((memory.Load16(result + 8) >> 1) & 1) == 0 || mouth == -1)
            return result;
        uint32_t playback = memory.Load32(kSoundPlayback), data = memory.Load32(playback + 176) + uint32_t(mouth * 12);
        if (data == 0 || int32_t(memory.Load32(data)) <= 0)
            return result;
        uint32_t pitch = memory.Load32(playback + 64) + (uint32_t(int32_t(int16_t(memory.Load16(definition + 6)))) + range) * 12;
        bool ready = memory.Load8(objects::TlsSlot(ctx, 4) + 41) != 0;
        if (ready && Call(ctx, base, sub_820AC748, object, 4099u) != 0)
        {
            uint32_t unit = ObjectData(memory, ctx, object);
            r31 = 0xFFFFFFFF82022518ull;  // lis -32254 + 9496, kept for the limits
            int32_t time = objects::TruncateToInt32(Single(seconds * real(kPitchScale) + real(kRealHalf)));
            memory.Store32(frame + 80, uint32_t(time));
            double before = real(unit + 592);
            auto extend = [](uint32_t value) { return uint32_t(int32_t(int16_t(uint16_t(value)))); };
            Call(ctx, base, sub_821F66E0, sound, extend(range), extend(permutation), extend(uint32_t(time)));
            double change = Single(ctx.f1.f64 - before), drop = real(kMostPitchDrop), rise = real(kMostPitchRise);
            if (std::isnan(change))
                return std::nullopt;
            change = change > drop ? (change < rise ? change : rise) : drop;
            memory.Store32(unit + 592, SingleBits(Single(before + change)));
        }
        uint32_t entry = memory.Load32(playback + 76) +
            ((uint32_t(int32_t(memory.Load32(pitch + 8) << 12) >> 12) + permutation) << 4);
        memory.Store32(frame - 8, 0x821FFEE0);
        Store64(memory, frame - 16, r31);
        memory.Store32(frame - 96, frame);
        uint32_t speaker = Call(ctx, base, sub_820AC748, object, kNone);
        if (!ready || speaker == 0 || memory.Load16(ObjectData(memory, ctx, object) + 336) == 0xFFFF)
            return speaker;
        uint32_t block = speaker + uint32_t(int32_t(int16_t(memory.Load16(speaker + 336))));
        uint32_t kind = block != 0 ? memory.Load32(block + 116) : 3;
        if (kind > 2 || int32_t(memory.Load32(kRecords300 + kind * 300 + 56)) <= 0)
            return speaker;
        uint32_t record = memory.Load32(kRecords300 + kind * 300 + 52) + block + 176;
        if (record == 0)
            return speaker;
        uint32_t value = uint32_t(int32_t(int8_t(memory.Load8(entry + 15))));
        memory.Store32(record + 72, SingleBits(seconds));
        memory.Store32(record + 64, sound);
        memory.Store32(record + 68, value);
        memory.Store8(record + 91, uint8_t(memory.Load8(record + 91) | 4));
        return speaker;
    }
}

// sound_speaker_animate(r3 object, r4 sound tag, r5 s16 range, r6 s16
// permutation, f1 seconds) -> the r3 the last call leaves: for a sound
// with mouth data whose class has bit 1 of u16 +8: the speaking unit's
// +592 moves toward the sound's pitch at that time (sub_821F66E0) by at
// most [0x820009EC] down, [0x82022518] up; then (822001F8, inlined) its
// animation block's record: +72 = the time, +64 = the tag, +68 the
// permutation's s8 +15, byte +91 bit 2. Saves r25-r31, a 160-byte frame
// (name unconfirmed).
H3_REPLACE_STORES(821FFD40, sound_speaker_animate, {
    if (ppc::FlushModeOn())
        return std::nullopt;
    StoreOverlay memory(stores);
    const uint64_t saved[7] = { ctx.r25.u64, ctx.r26.u64, ctx.r27.u64, ctx.r28.u64, ctx.r29.u64, ctx.r30.u64, ctx.r31.u64 };
    return SpeakerAnimate(memory, ctx, base, ctx.r1.u32, uint32_t(ctx.lr), saved, ctx.r3.u32, ctx.r4.u32, ctx.r5.u64, ctx.r6.u32,
        ctx.f1.f64);
})

// object_get_function_value(r3 state, r4 object, r5 function name, r6 out)
// -> bool known: the exported values of six string ids: 571, 556 and 1187
// the state's +4, +16 and +20; 554 sub_820DA2E8 x +8; 764 data +1108 (with
// a model); 765 a wheel's turn from the time and +0. Saves r29-r31 and
// f31, a 144-byte frame (name unconfirmed).
H3_REPLACE_STORES(823727B8, object_get_function_value, {
    if (ppc::FlushModeOn())
        return std::nullopt;
    StoreOverlay memory(stores);
    auto real = [&](uint32_t address) { return double(memory.LoadFloat(address)); };
    uint32_t state = ctx.r3.u32, object = ctx.r4.u32, out = ctx.r6.u32;
    Store64(memory, ctx.r1.u32 - 40, ctx.f31.u64);
    uint32_t frame = PushFrame(memory, ctx, 29, 144), data = ObjectData(memory, ctx, object);
    uint32_t definition = objects::RawTagAddress(memory.Load32(data));
    auto copy = [&](uint32_t from) {
        memory.Store32(out, FloatRegisterBits(memory.Load32(from)));
        return 1u;
    };
    switch (ctx.r5.s32)
    {
    case 571:
        return copy(state + 4);
    case 556:
        return copy(state + 16);
    case 1187:
        return copy(state + 20);
    case 764:
        return memory.Load32(definition + 64) != kNone ? copy(data + 1108) : 1u;
    case 554:
    {
        Call(ctx, base, sub_820DA2E8, object);
        double value = Single(ctx.f1.f64 * real(state + 8));
        if (std::isnan(value))
            return std::nullopt;
        memory.Store32(out, SingleBits(value));
        return 1;
    }
    case 765:
        break;
    default:
        return 0;
    }
    uint32_t wheel = memory.Load32(definition + 824);
    double speed = real(wheel + 60);
    if (!(Single(real(wheel + 64) - speed) > real(kRealThousandth)))
        return 1;
    {
        GuestFrame buffer(ctx, base, 32);
        Call(ctx, base, sub_82372970, object, buffer.Address(0));
        memory.Store32(frame + 88, objects::Load32(buffer.Address(8)));
    }
    uint32_t time = objects::TlsSlot(ctx, tls::kGameTimeGlobals);
    int32_t ticks = int32_t(memory.Load32(time + 12));
    Store64(memory, frame + 80, uint64_t(int64_t(ticks)));
    double one = LoadDouble(memory, kDoubleOne), turn = Single(Single(double(ticks)) * real(time + 8));
    turn = Single(turn * speed + real(state));
    for (uint32_t i = 0; i < 2; i++)
    {
        ctx.f1.f64 = turn;
        ctx.f2.f64 = one;
        Call(ctx, base, sub_82143A28);
        turn = Single(ctx.f1.f64);
    }
    if (std::isnan(turn))
        return std::nullopt;
    memory.Store32(out, SingleBits(turn));
    return 1;
})

// sound_speakers_update(): each of TLS 448's 32 entries (16 bytes: sound,
// start time, object, s8 range / permutation, byte +14 in use): its object
// speaks (sound_speaker_animate) until the sound's length (sub_8223DFF8)
// plus 10 ticks; then, or without its object, the entry is free. Saves
// r25-r31, f30 / f31, a 176-byte frame. Result: the r3 the last call
// leaves (name unconfirmed).
H3_REPLACE_STORES(821FF568, sound_speakers_update, {
    if (ppc::FlushModeOn())
        return std::nullopt;
    StoreOverlay memory(stores);
    uint32_t result = ctx.r3.u32, sp = ctx.r1.u32, entries = objects::TlsSlot(ctx, 448);
    uint32_t time = objects::TlsSlot(ctx, tls::kGameTimeGlobals);
    Store64(memory, sp - 80, ctx.f30.u64);
    Store64(memory, sp - 72, ctx.f31.u64);
    uint32_t frame = PushFrame(memory, ctx, 25, 176);
    for (uint32_t i = 0; i < 32; i++)
    {
        uint32_t entry = entries + i * 16, object = memory.Load32(entry + 8);
        if (memory.Load8(entry + 14) == 0)
            continue;
        bool over = true;
        result = Call(ctx, base, sub_820AC748, object, 4099u);
        if (result != 0)
        {
            double tick = double(memory.LoadFloat(time + 8));
            int32_t ticks = int32_t(memory.Load32(time + 12) - memory.Load32(entry + 4));
            Store64(memory, frame + 80, uint64_t(int64_t(ticks)));
            double seconds = Single(Single(double(ticks)) * tick);
            Call(ctx, base, sub_8223DFF8, memory.Load32(entry), entry + 12);
            double length = ctx.f1.f64;
            const uint64_t saved[7] = { ~0ull, 0, 448, i * 16, objects::Load32(ctx.r13.u32), 188, entry };
            std::optional<uint32_t> left = SpeakerAnimate(memory, ctx, base, frame, 0x821FF624, saved, object, memory.Load32(entry),
                uint64_t(int64_t(int8_t(memory.Load8(entry + 12)))), uint32_t(int32_t(int8_t(memory.Load8(entry + 13)))), seconds);
            if (!left || std::isnan(length))
                return std::nullopt;
            result = *left;
            over = seconds > Single(tick * double(memory.LoadFloat(kRealTen)) + length);
        }
        if (!over)
            continue;
        memory.Store8(entry + 14, 0);
        memory.Store32(entry + 8, kNone);
    }
    return result;
})
