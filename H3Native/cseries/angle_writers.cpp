// Angles and sound curve writers (docs/ROADMAP.md 6.4 simulation;
// addresses 820F-822E): a matrix's angles, an axis and angle from a
// quaternion, a cone's angles and cosines, a sound's permutation bits and
// a sweep that marks sounds out of reach, decompiled as H3_REPLACE_STORES
// (replace.h). The math callees (arcsine 82144000, sub_82081428, atan2
// 82081228) and the sound queries store only to their stack or an output
// given in a GuestFrame; they are called (guest_call.h). Frames are
// recorded (cseries/call_frame.h), the saved float registers too. Float
// natives decline when the host is in flush mode and on NaN results.
// Reads that follow a store go through a StoreOverlay. Names are guesses
// ("name unconfirmed").

#include "cseries/call_frame.h"
#include "cseries/data_array.h"
#include "cseries/guest_memcpy.h"
#include "cseries/ppc_float.h"
#include "cseries/store_overlay.h"
#include "guest_call.h"
#include "objects/object_reads.h"
#include "replace.h"

#include <cmath>
#include <cstdint>
#include <cstring>
#include <optional>

PPC_EXTERN_FUNC(sub_82144000);  // arcsine
PPC_EXTERN_FUNC(sub_82081428);  // cosine (hooked: hooks/player_effects.cpp)
PPC_EXTERN_FUNC(sub_82081228);  // atan2
PPC_EXTERN_FUNC(sub_82081358);  // sine (hooked: hooks/object_lighting_log.cpp)
PPC_EXTERN_FUNC(sub_8209B278);  // vector3d_rotate_about_axis
PPC_EXTERN_FUNC(sub_8209B308);  // vector3d_normalize
PPC_EXTERN_FUNC(sub_8213AAB8);  // the playing permutation's value
PPC_EXTERN_FUNC(sub_820F8C88);  // sound_find_nearest_listener

namespace
{
    namespace objects = h3::native::objects;
    namespace cseries = h3::native::cseries;
    namespace ppc = h3::native::cseries::ppc;
    using h3::native::Call;
    using h3::native::GuestFrame;
    using cseries::PushFrame;
    using cseries::Store64;
    using cseries::StoreOverlay;
    using objects::Single;
    using objects::SingleBits;

    constexpr uint32_t kNone = 0xFFFFFFFF;
    // lis -32254 (0x82020000) + 9500: 0.0, - 800 1.0, - 3720 the largest
    // real; + 17112 2.0. lis -32253 + 10552; lis -32256 + 8048 (a double);
    // lis -32139 (0x82750000) - 18412 / - 18416.
    constexpr uint32_t kRealZero = 0x8202251C;
    constexpr uint32_t kRealOne = 0x820221FC;
    constexpr uint32_t kRealMax = 0x82021694;
    constexpr uint32_t kRealTwo = 0x820242D8;
    constexpr uint32_t kLeastSine = 0x82032938;
    constexpr uint32_t kLeastCosine = 0x82001F70;
    constexpr uint32_t kHalfTurn = 0x8274B814;
    constexpr uint32_t kFullTurn = 0x8274B810;
    // lis -32130 (0x827E0000) + 13888 (+4 a byte) / + 13904; lis -32131
    // (0x827D0000) - 2556: the globals tag.
    constexpr uint32_t kSoundPlayback = 0x827E3640;
    constexpr uint32_t kSoundArray = 0x827E3650;
    // lis -32253 (0x82030000) + 25000: 1026 directions; lis -32256 + 2868: 1
    // / 65535.
    constexpr uint32_t kDirections = 0x820361A8;
    constexpr uint32_t kRandomScale = 0x82000B34;
    constexpr uint32_t kGlobalsPointer = 0x827CF604;

    void SaveFloat(StoreOverlay& memory, uint32_t address, const PPCRegister& f) { Store64(memory, address, f.u64); }

    // The sound source's (s8 +2) class has no permutation bits: u16 +10 bit
    // 5 of its 152-byte entry in the sound classes the globals name.
    bool ClassWithoutBits(const StoreOverlay& memory, uint32_t source)
    {
        uint32_t globals = memory.Load32(kGlobalsPointer);
        uint32_t list = memory.Load32(globals + 188) != 0 ? memory.Load32(globals + 192) : 0;
        uint32_t classes = objects::RawTagAddress(memory.Load32(list + 12));
        uint32_t entry = memory.Load32(classes + 4) + uint32_t(int32_t(int8_t(memory.Load8(source + 2))) * 152);
        return ((memory.Load16(entry + 10) >> 5) & 1) != 0;
    }

    // 820FA6F0 called with the stack pointer sp: LR, a 96-byte frame, the
    // swapped bits at sp + 36. nullopt: decline.
    std::optional<uint32_t> PermutationBitsStore(StoreOverlay& memory, const PPCContext& ctx, uint32_t sp, uint32_t lr, uint32_t source,
        uint32_t range, uint32_t bits)
    {
        memory.Store32(sp - 8, lr);
        memory.Store32(sp - 96, sp);
        if (ClassWithoutBits(memory, source))
            return source;
        uint32_t packed = memory.Load32(range + 8);
        uint32_t count = memory.Load8(kSoundPlayback + 4) != 0 ? packed >> 26 : (packed >> 20) & 0x3F;
        if (count <= 1)
            return source;
        memory.Store32(sp + 36, __builtin_bswap32(bits));
        uint32_t to = memory.Load32(memory.Load32(kSoundPlayback) + 112) + (memory.Load16(range + 6) >> 3);
        if (!cseries::Memcpy(memory, sp - 96, to, sp + 36, (count + 7) >> 3))
            return std::nullopt;
        return to;
    }
}

// matrix_get_angles(r3 matrix, r4 out {yaw, pitch, roll}) -> r3 as it
// came: pitch = -arcsine(+28, kept within [-1, 1]); with its cosine above
// [0x82001F70] roll = atan2(-(+32), +36), yaw = atan2(-(+16), +4), each
// over the cosine; else roll 0.0, yaw = atan2(+8, +20). Saves r29-r31 and
// f31, a 128-byte frame (name unconfirmed).
H3_REPLACE_STORES(821ECAC8, matrix_get_angles, {
    if (ppc::FlushModeOn())
        return std::nullopt;
    StoreOverlay memory(stores);
    auto real = [&](uint32_t address) { return double(memory.LoadFloat(address)); };
    auto call = [&](PPCFunc& function, double a, double b) {
        ctx.f1.f64 = a;
        ctx.f2.f64 = b;
        Call(ctx, base, function);
        return Single(ctx.f1.f64);
    };
    uint32_t matrix = ctx.r3.u32, out = ctx.r4.u32;
    SaveFloat(memory, ctx.r1.u32 - 40, ctx.f31);
    PushFrame(memory, ctx, 29, 128);
    double sine = real(matrix + 28), least = real(kLeastSine), one = real(kRealOne);
    sine = sine > least ? (sine < one ? sine : one) : least;
    double pitch = -call(sub_82144000, sine, 0.0);
    memory.Store32(out + 4, SingleBits(pitch));
    double cosine = call(sub_82081428, pitch, 0.0), yaw, limit;
    uint64_t bits = uint64_t(objects::Load32(kLeastCosine)) << 32 | objects::Load32(kLeastCosine + 4);
    std::memcpy(&limit, &bits, sizeof(limit));
    if (cosine > limit)
    {
        double scale = Single(one / cosine);
        double roll = call(sub_82081228, -Single(real(matrix + 32) * scale), Single(real(matrix + 36) * scale));
        double y = -Single(real(matrix + 16) * scale), x = Single(real(matrix + 4) * scale);
        if (std::isnan(roll))
            return std::nullopt;
        memory.Store32(out + 8, SingleBits(roll));
        yaw = call(sub_82081228, y, x);
    }
    else
    {
        double x = real(matrix + 20), y = real(matrix + 8);
        memory.Store32(out + 8, SingleBits(real(kRealZero)));
        yaw = call(sub_82081228, y, x);
    }
    if (std::isnan(pitch) || std::isnan(cosine) || std::isnan(yaw))
        return std::nullopt;
    memory.Store32(out + 0, SingleBits(yaw));
    return matrix;
})

// quaternion_get_axis_angle(r3 quaternion, r4 out angle, r5 out axis) ->
// axis: the axis normalized, the angle 2 x atan2(its length, +12); past
// half a turn the other way round. Saves r30 / r31 and f31, a 112-byte
// frame (name unconfirmed).
H3_REPLACE_STORES(820F26B0, quaternion_get_axis_angle, {
    if (ppc::FlushModeOn())
        return std::nullopt;
    StoreOverlay memory(stores);
    auto real = [&](uint32_t address) { return double(memory.LoadFloat(address)); };
    uint32_t from = ctx.r3.u32, outAngle = ctx.r4.u32, axis = ctx.r5.u32;
    SaveFloat(memory, ctx.r1.u32 - 32, ctx.f31);
    PushFrame(memory, ctx, 30, 112);
    for (uint32_t i = 0; i < 12; i += 4)
        memory.Store32(axis + i, memory.Load32(from + i));
    double w = real(from + 12);
    {
        GuestFrame buffer(ctx, base, 16);
        for (uint32_t i = 0; i < 12; i += 4)
            h3::GuestRef<uint32_t>(buffer.Address(i)) = memory.Load32(axis + i);
        Call(ctx, base, sub_8209B308, buffer.Address(0));
        for (uint32_t i = 0; i < 12; i += 4)
            memory.Store32(axis + i, objects::Load32(buffer.Address(i)));
    }
    ctx.f2.f64 = w;
    Call(ctx, base, sub_82081228);
    double angle = Single(Single(ctx.f1.f64) * real(kRealTwo));
    if (std::isnan(angle))
        return std::nullopt;
    memory.Store32(outAngle, SingleBits(angle));
    if (angle > real(kHalfTurn))
    {
        for (uint32_t i = 0; i < 12; i += 4)
            memory.Store32(axis + i, SingleBits(-real(axis + i)));
        memory.Store32(outAngle, SingleBits(Single(real(kFullTurn) - angle)));
    }
    return axis;
})

// cone_initialize(r3 cone, r4 matrix (52 bytes), f1 inner, f2 outer, r7
// bool) -> cone: the matrix copied; +52 / +60 = the angles, +56 / +64 =
// their cosines; +68 bits 0-1 = 1, bit 3 = the bool, bit 4 set. Saves r30
// / r31, f30 / f31, a 128-byte frame (name unconfirmed).
H3_REPLACE_STORES(8222DFF0, cone_initialize, {
    if (ppc::FlushModeOn())
        return std::nullopt;
    StoreOverlay memory(stores);
    uint32_t cone = ctx.r3.u32, sp = ctx.r1.u32;
    bool flag = (ctx.r7.u32 & 0xFF) != 0;
    SaveFloat(memory, sp - 40, ctx.f30);
    SaveFloat(memory, sp - 32, ctx.f31);
    uint32_t frame = PushFrame(memory, ctx, 30, 128);
    if (!cseries::Memcpy(memory, frame, ctx.r3.u64, ctx.r4.u32, 52))
        return std::nullopt;
    const double angles[2] = { ctx.f1.f64, ctx.f2.f64 };
    for (uint32_t i = 0; i < 2; i++)
    {
        memory.Store32(cone + 52 + i * 8, SingleBits(angles[i]));
        ctx.f1.f64 = angles[i];
        Call(ctx, base, sub_82081428);
        if (std::isnan(ctx.f1.f64))
            return std::nullopt;
        memory.Store32(cone + 56 + i * 8, SingleBits(ctx.f1.f64));
    }
    uint32_t flags = (memory.Load32(cone + 68) & ~3u) | 1;
    memory.Store32(cone + 68, flags);
    flags = flag ? flags | 8 : flags & ~8u;
    memory.Store32(cone + 68, flags);
    memory.Store32(cone + 68, flags | 16);
    return cone;
})

// sound_permutation_bits_store(r3 source, r4 pitch range (12 bytes), r5
// bits) -> the destination, or the source when there is nothing to keep (a
// class without them, at most one permutation): the bits, byte swapped,
// into the playback globals' +112 table at u16 +6 bits (name unconfirmed).
H3_REPLACE_STORES(820FA6F0, sound_permutation_bits_store, {
    StoreOverlay memory(stores);
    return PermutationBitsStore(memory, ctx, ctx.r1.u32, uint32_t(ctx.lr), ctx.r3.u32, ctx.r4.u32, ctx.r5.u32);
})

// sound_permutation_played(r3 source, r4 flags, r5 sound, r6 channel, r7
// s16 range, r8 byte permutation, r9 bits) -> the pitch range, or r3 as it
// came: a sound with a counted element (+96) and flag 0x10 or 0x20 keeps
// the bits in its channel (+152, 36 bytes); else they go to the table and
// the range's byte +4 = the permutation. Saves r29-r31, a 112-byte frame
// (name unconfirmed).
H3_REPLACE_STORES(821F9618, sound_permutation_played, {
    StoreOverlay memory(stores);
    uint32_t frame = PushFrame(memory, ctx, 29, 112), source = ctx.r3.u32, bits = ctx.r9.u32;
    if ((memory.Load32(ctx.r4.u32) & 0x30) != 0 && memory.Load32(ctx.r5.u32 + 96) != kNone)
    {
        memory.Store32(ctx.r5.u32 + ctx.r6.u32 * 36 + 152, bits);
        return source;
    }
    int32_t index = int16_t(memory.Load16(source + 6)) + int16_t(uint16_t(ctx.r7.u32));
    uint32_t range = memory.Load32(memory.Load32(kSoundPlayback) + 64) + uint32_t(index * 12);
    if (!PermutationBitsStore(memory, ctx, frame, 0x821F96AC, source, range, bits))
        return std::nullopt;
    if (!ClassWithoutBits(memory, source))
        memory.Store8(range + 4, uint8_t(ctx.r8.u32));
    return range;
})

// sounds_mark_out_of_reach(r3 first sound, r4 permutation value, f1
// distance) -> NONE: from that sound on, each (0x827E3650, 292 bytes)
// playing the value (sub_8213AAB8) whose nearest listener isn't nearer
// than the distance gets byte +92 bit 4. Saves r27-r31, f29-f31, a 160-byte
// frame (name unconfirmed).
H3_REPLACE_STORES(82129770, sounds_mark_out_of_reach, {
    if (ppc::FlushModeOn())
        return std::nullopt;
    StoreOverlay memory(stores);
    uint32_t sp = ctx.r1.u32, handle = ctx.r3.u32, value = ctx.r4.u32;
    double limit = ctx.f1.f64;
    SaveFloat(memory, sp - 72, ctx.f29);
    SaveFloat(memory, sp - 64, ctx.f30);
    SaveFloat(memory, sp - 56, ctx.f31);
    uint32_t frame = PushFrame(memory, ctx, 27, 160);
    for (uint32_t steps = 0; handle != kNone; steps++)
    {
        if (steps == 0x10000)
            return std::nullopt;
        uint32_t array = memory.Load32(kSoundArray), sound = memory.Load32(array + 68) + (handle & 0xFFFF) * 292;
        if (Call(ctx, base, sub_8213AAB8, handle) == value)
        {
            GuestFrame buffer(ctx, base, 16);
            h3::GuestRef<uint32_t>(buffer.Address(0)) = memory.Load32(frame + 80);
            ctx.f1.f64 = double(memory.LoadFloat(kRealZero));
            ctx.f2.f64 = double(memory.LoadFloat(kRealMax));
            ctx.r6.u64 = buffer.Address(0);
            Call(ctx, base, sub_820F8C88, sound + 16);
            uint32_t distance = objects::Load32(buffer.Address(0));
            memory.Store32(frame + 80, distance);
            if (!(double(memory.LoadFloat(frame + 80)) < limit))
                memory.Store8(sound + 92, uint8_t(memory.Load8(sound + 92) | 16));
        }
        Store64(memory, frame - 8, array);
        handle = cseries::DataNextHandle(array, handle);
    }
    return kNone;
})

// direction_randomize(r3 seed, r7 direction, r10 out, f1 least, f2
// greatest angle) -> out: the direction turned by a random angle about the
// cross product with one of 1026 table directions (unturned when that is
// zero). Saves r27-r31, f30 / f31, a 176-byte frame (name unconfirmed).
H3_REPLACE_STORES(821F6CA8, direction_randomize, {
    if (ppc::FlushModeOn())
        return std::nullopt;
    StoreOverlay memory(stores);
    auto real = [&](uint32_t address) { return double(memory.LoadFloat(address)); };
    uint32_t seedAddress = ctx.r3.u32, direction = ctx.r7.u32, out = ctx.r10.u32, sp = ctx.r1.u32;
    double least = ctx.f1.f64, greatest = ctx.f2.f64;
    SaveFloat(memory, sp - 64, ctx.f30);
    SaveFloat(memory, sp - 56, ctx.f31);
    uint32_t frame = PushFrame(memory, ctx, 27, 176);
    for (uint32_t i = 0; i < 12; i += 4)
        memory.Store32(out + i, memory.Load32(direction + i));
    uint32_t seed = memory.Load32(seedAddress) * 0x0019660Du + 0x3C6EF35Fu;
    memory.Store32(seedAddress, seed);
    double d[3] = { real(direction + 0), real(direction + 4), real(direction + 8) }, t[3];
    int32_t index = int16_t(uint16_t(((seed >> 16) * 1026) >> 16));
    for (uint32_t i = 0; i < 3; i++)
    {
        memory.Store32(frame + 80 + i * 4, memory.Load32(kDirections + uint32_t(index * 12) + i * 4));
        t[i] = real(frame + 80 + i * 4);
    }
    const double axis[3] = { Single(d[1] * t[2] - Single(d[2] * t[1])), Single(d[2] * t[0] - Single(d[0] * t[2])),
        Single(d[0] * t[1] - Single(d[1] * t[0])) };
    GuestFrame buffer(ctx, base, 32);
    for (uint32_t i = 0; i < 3; i++)
    {
        if (std::isnan(axis[i]))
            return std::nullopt;
        h3::GuestRef<uint32_t>(buffer.Address(i * 4)) = SingleBits(axis[i]);
    }
    Call(ctx, base, sub_8209B308, buffer.Address(0));
    double length = ctx.f1.f64;
    for (uint32_t i = 0; i < 12; i += 4)
        memory.Store32(frame + 96 + i, objects::Load32(buffer.Address(i)));
    if (!(length > real(kRealZero)))
        return out;
    seed = seed * 0x0019660Du + 0x3C6EF35Fu;
    memory.Store32(seedAddress, seed);
    Store64(memory, frame + 80, seed >> 16);
    double part = Single(Single(double(seed >> 16)) * real(kRandomScale));
    double angle = Single(part * Single(greatest - least) + least);
    if (std::isnan(angle))
        return std::nullopt;
    ctx.f1.f64 = angle;
    Call(ctx, base, sub_82081428);
    double cosine = Single(ctx.f1.f64);
    ctx.f1.f64 = angle;
    Call(ctx, base, sub_82081358);
    ctx.f1.f64 = Single(ctx.f1.f64);
    ctx.f2.f64 = cosine;
    for (uint32_t i = 0; i < 12; i += 4)
        h3::GuestRef<uint32_t>(buffer.Address(16 + i)) = memory.Load32(out + i);
    Call(ctx, base, sub_8209B278, buffer.Address(16), buffer.Address(0));
    for (uint32_t i = 0; i < 12; i += 4)
        memory.Store32(out + i, objects::Load32(buffer.Address(16 + i)));
    return out;
})
