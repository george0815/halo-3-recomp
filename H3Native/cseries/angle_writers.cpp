// Angles and directions, and a few functions for sounds.
//
// A direction or a rotation can be written down in several ways: as a matrix (where do forward, left and up point?), as
// three angles, as an axis with one angle, or as a quaternion (four numbers). These functions go from one to another.
//
// These versions keep what they want to change in "stores", and it is written at the end. The functions they call can only
// write to a buffer on the stack (a GuestFrame); it is copied from there.
// H3Native/README.md explains how to read these functions; names are guesses.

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

PPC_EXTERN_FUNC(sub_82144000);  // asin: arcsine
PPC_EXTERN_FUNC(sub_82081428);  // cosine (hooked: hooks/player_effects.cpp)
PPC_EXTERN_FUNC(sub_82081228);  // atan2
PPC_EXTERN_FUNC(sub_82081358);  // sine (hooked: hooks/object_lighting_log.cpp)
PPC_EXTERN_FUNC(sub_8209B278);  // vector3d_rotate_about_axis
PPC_EXTERN_FUNC(sub_8209B308);  // vector3d_normalize
PPC_EXTERN_FUNC(sub_8213AAB8);  // sound_get_playing_tag: the playing permutation's value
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
    constexpr uint32_t kRealZero = 0x8202251C;  // 0.0
    constexpr uint32_t kRealOne = 0x820221FC;  // 1.0
    constexpr uint32_t kRealMax = 0x82021694;  // the largest number there is
    constexpr uint32_t kRealTwo = 0x820242D8;  // 2.0
    constexpr uint32_t kLeastSine = 0x82032938;  // -1.0
    constexpr uint32_t kLeastCosine = 0x82001F70;  // 0.6023999
    constexpr uint32_t kHalfTurn = 0x8274B814;  // half a turn, pi
    constexpr uint32_t kFullTurn = 0x8274B810;  // a full turn, 2 pi
    constexpr uint32_t kSoundPlayback = 0x827E3640;  // the file with what is known about all sounds; +4 which way its numbers are stored
    constexpr uint32_t kSoundArray = 0x827E3650;  // the sounds that play, 292 bytes each
    constexpr uint32_t kDirections = 0x820361A8;  // 1026 directions, evenly spread, of 12 bytes each
    constexpr uint32_t kRandomScale = 0x82000B34;  // 1 / 65535
    constexpr uint32_t kGlobalsPointer = 0x827CF604;  // the game's globals: values that count for the whole game

    void SaveFloat(StoreOverlay& memory, uint32_t address, const PPCRegister& f) { Store64(memory, address, f.u64); }

    // Whether all variants of this sound may be used: a flag of the sound's class
    bool ClassWithoutBits(const StoreOverlay& memory, uint32_t source)
    {
        // The global definitions name the file with the classes of sounds (152 bytes for each)
        uint32_t globals = memory.Load32(kGlobalsPointer);
        uint32_t list = memory.Load32(globals + 188) != 0 ? memory.Load32(globals + 192) : 0;
        uint32_t classes = objects::RawTagAddress(memory.Load32(list + 12));
        uint32_t entry = memory.Load32(classes + 4) + uint32_t(int32_t(int8_t(memory.Load8(source + 2))) * 152);
        return ((memory.Load16(entry + 10) >> 5) & 1) != 0;
    }

    // Gets the bits that say which variants of a sound may play. The original calls a function for this, which
    // leaves some registers on the stack; so do we. No value: let the original function handle it
    std::optional<uint32_t> PermutationBitsStore(StoreOverlay& memory, const PPCContext& ctx, uint32_t sp, uint32_t lr, uint32_t source,
        uint32_t range, uint32_t bits)
    {
        memory.Store32(sp - 8, lr);
        // What the original function leaves on the stack
        memory.Store32(sp - 96, sp);
        if (ClassWithoutBits(memory, source))
            return source;
        // How many versions does the sound have? With one there is nothing to choose
        uint32_t packed = memory.Load32(range + 8);
        uint32_t count = memory.Load8(kSoundPlayback + 4) != 0 ? packed >> 26 : (packed >> 20) & 0x3F;
        if (count <= 1)
            return source;
        // The bits are written in the other order of bytes. One byte for 8 versions; >> 3 divides by 8
        memory.Store32(sp + 36, __builtin_bswap32(bits));
        uint32_t to = memory.Load32(memory.Load32(kSoundPlayback) + 112) + (memory.Load16(range + 6) >> 3);
        if (!cseries::Memcpy(memory, sp - 96, to, sp + 36, (count + 7) >> 3))
            return std::nullopt;
        return to;
    }
}

// Gives the three angles of a rotation: to the left or right (yaw), up or down (pitch), and tilted (roll).
//   In:  r3 matrix; r4 where to put the three angles
//   Out: r3 as it came
// (name unconfirmed)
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
    // What the original function leaves on the stack
    SaveFloat(memory, ctx.r1.u32 - 40, ctx.f31);
    PushFrame(memory, ctx, 29, 128);
    // How far does forward point up? That is the sine of the pitch. Rounding could have made it a bit more than 1
    double sine = real(matrix + 28), least = real(kLeastSine), one = real(kRealOne);
    sine = sine > least ? (sine < one ? sine : one) : least;
    double pitch = -call(sub_82144000, sine, 0.0);
    memory.Store32(out + 4, SingleBits(pitch));
    double cosine = call(sub_82081428, pitch, 0.0), yaw, limit;
    uint64_t bits = uint64_t(objects::Load32(kLeastCosine)) << 32 | objects::Load32(kLeastCosine + 4);
    std::memcpy(&limit, &bits, sizeof(limit));
    // The other two from how forward, left and up lie. atan2 gives an angle from the two sides of a triangle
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
        // Straight up or down, yaw and roll are the same thing; so take all as yaw
        double x = real(matrix + 20), y = real(matrix + 8);
        memory.Store32(out + 8, SingleBits(real(kRealZero)));
        yaw = call(sub_82081228, y, x);
    }
    if (std::isnan(pitch) || std::isnan(cosine) || std::isnan(yaw))
        return std::nullopt;
    memory.Store32(out + 0, SingleBits(yaw));
    return matrix;
})

// Gives around which axis a quaternion turns, and how far.
//   In:  r3 quaternion {x, y, z, w}; r4 where to put the angle; r5 where to put the axis
//   Out: r3 = where the axis was put
// (name unconfirmed)
H3_REPLACE_STORES(820F26B0, quaternion_get_axis_angle, {
    if (ppc::FlushModeOn())
        return std::nullopt;
    StoreOverlay memory(stores);
    auto real = [&](uint32_t address) { return double(memory.LoadFloat(address)); };
    uint32_t from = ctx.r3.u32, outAngle = ctx.r4.u32, axis = ctx.r5.u32;
    // What the original function leaves on the stack
    SaveFloat(memory, ctx.r1.u32 - 32, ctx.f31);
    PushFrame(memory, ctx, 30, 112);
    // The axis is in x, y and z; make it 1 long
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
    // A quaternion has the sine and cosine of half the angle in it
    ctx.f2.f64 = w;
    Call(ctx, base, sub_82081228);
    double angle = Single(Single(ctx.f1.f64) * real(kRealTwo));
    if (std::isnan(angle))
        return std::nullopt;
    memory.Store32(outAngle, SingleBits(angle));
    // More than half a turn: the other way round is shorter
    if (angle > real(kHalfTurn))
    {
        for (uint32_t i = 0; i < 12; i += 4)
            memory.Store32(axis + i, SingleBits(-real(axis + i)));
        memory.Store32(outAngle, SingleBits(Single(real(kFullTurn) - angle)));
    }
    return axis;
})

// Fills in a cone, such as that of a spotlight: inside the inner angle all light, up to the outer one less and
// less.
//   In:  r3 cone; r4 matrix: where it is and where it points; r7 a flag; f1 inner and f2 outer angle
//   Out: r3 as it came
// (name unconfirmed)
H3_REPLACE_STORES(8222DFF0, cone_initialize, {
    if (ppc::FlushModeOn())
        return std::nullopt;
    StoreOverlay memory(stores);
    uint32_t cone = ctx.r3.u32, sp = ctx.r1.u32;
    bool flag = (ctx.r7.u32 & 0xFF) != 0;
    // What the original function leaves on the stack
    SaveFloat(memory, sp - 40, ctx.f30);
    SaveFloat(memory, sp - 32, ctx.f31);
    uint32_t frame = PushFrame(memory, ctx, 30, 128);
    if (!cseries::Memcpy(memory, frame, ctx.r3.u64, ctx.r4.u32, 52))
        return std::nullopt;
    // Comparing cosines is quicker than comparing angles, so keep them, too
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
    // Kind 1: a cone
    uint32_t flags = (memory.Load32(cone + 68) & ~3u) | 1;
    memory.Store32(cone + 68, flags);
    flags = flag ? flags | 8 : flags & ~8u;
    memory.Store32(cone + 68, flags);
    memory.Store32(cone + 68, flags | 16);
    return cone;
})

// Notes which versions of a sound were played already, so that they all come once before any is repeated.
//   In:  r3 sound; r4 pitch range (12 bytes); r5 bits: one for each version
//   Out: r3 is what the original leaves there
// (name unconfirmed)
H3_REPLACE_STORES(820FA6F0, sound_permutation_bits_store, {
    StoreOverlay memory(stores);
    return PermutationBitsStore(memory, ctx, ctx.r1.u32, uint32_t(ctx.lr), ctx.r3.u32, ctx.r4.u32, ctx.r5.u32);
})

// Notes that a version of a sound was played.
//   In:  r3 sound's definition; r4 flags; r5 the sound that plays; r6 which part of it; r7 pitch range; r8 version;
//        r9 bits:
//        one for each version already played
//   Out: r3 is what the original leaves there
// (name unconfirmed)
H3_REPLACE_STORES(821F9618, sound_permutation_played, {
    StoreOverlay memory(stores);
    uint32_t frame = PushFrame(memory, ctx, 29, 112), source = ctx.r3.u32, bits = ctx.r9.u32;
    // A looping sound notes it for itself
    if ((memory.Load32(ctx.r4.u32) & 0x30) != 0 && memory.Load32(ctx.r5.u32 + 96) != kNone)
    {
        memory.Store32(ctx.r5.u32 + ctx.r6.u32 * 36 + 152, bits);
        return source;
    }
    // Others note it for all sounds of the same kind
    int32_t index = int16_t(memory.Load16(source + 6)) + int16_t(uint16_t(ctx.r7.u32));
    uint32_t range = memory.Load32(memory.Load32(kSoundPlayback) + 64) + uint32_t(index * 12);
    if (!PermutationBitsStore(memory, ctx, frame, 0x821F96AC, source, range, bits))
        return std::nullopt;
    // And which one was the last
    if (!ClassWithoutBits(memory, source))
        memory.Store8(range + 4, uint8_t(ctx.r8.u32));
    return range;
})

// Marks those sounds of a kind that are farther away from everybody than a distance.
//   In:  r3 first sound; r4 definition; f1 distance
//   Out: r3 = NONE
// (name unconfirmed)
H3_REPLACE_STORES(82129770, sounds_mark_out_of_reach, {
    if (ppc::FlushModeOn())
        return std::nullopt;
    StoreOverlay memory(stores);
    uint32_t sp = ctx.r1.u32, handle = ctx.r3.u32, value = ctx.r4.u32;
    double limit = ctx.f1.f64;
    // What the original function leaves on the stack
    SaveFloat(memory, sp - 72, ctx.f29);
    SaveFloat(memory, sp - 64, ctx.f30);
    SaveFloat(memory, sp - 56, ctx.f31);
    uint32_t frame = PushFrame(memory, ctx, 27, 160);
    // Go along the chain of sounds, from one to the next
    for (uint32_t steps = 0; handle != kNone; steps++)
    {
        if (steps == 0x10000)
            return std::nullopt;
        uint32_t array = memory.Load32(kSoundArray), sound = memory.Load32(array + 68) + (handle & 0xFFFF) * 292;
        // Is this sound of the kind we look for?
        if (Call(ctx, base, sub_8213AAB8, handle) == value)
        {
            GuestFrame buffer(ctx, base, 16);
            h3::GuestRef<uint32_t>(buffer.Address(0)) = memory.Load32(frame + 80);
            ctx.f1.f64 = double(memory.LoadFloat(kRealZero));
            ctx.f2.f64 = double(memory.LoadFloat(kRealMax));
            ctx.r6.u64 = buffer.Address(0);
            // How far away is the nearest one who listens?
            Call(ctx, base, sub_820F8C88, sound + 16);
            uint32_t distance = objects::Load32(buffer.Address(0));
            memory.Store32(frame + 80, distance);
            // Too far: mark it
            if (!(double(memory.LoadFloat(frame + 80)) < limit))
                memory.Store8(sound + 92, uint8_t(memory.Load8(sound + 92) | 16));
        }
        Store64(memory, frame - 8, array);
        handle = cseries::DataNextHandle(array, handle);
    }
    return kNone;
})

// Turns a direction to a random side by a random angle: shots or splinters don't all go the same way.
//   In:  r3 the number from which the next random one is made; r7 direction; r10 where to put the new one; f1 least
//        and f2 greatest angle
//   Out: r3 = where it was put
// (name unconfirmed)
H3_REPLACE_STORES(821F6CA8, direction_randomize, {
    if (ppc::FlushModeOn())
        return std::nullopt;
    StoreOverlay memory(stores);
    auto real = [&](uint32_t address) { return double(memory.LoadFloat(address)); };
    uint32_t seedAddress = ctx.r3.u32, direction = ctx.r7.u32, out = ctx.r10.u32, sp = ctx.r1.u32;
    double least = ctx.f1.f64, greatest = ctx.f2.f64;
    // What the original function leaves on the stack
    SaveFloat(memory, sp - 64, ctx.f30);
    SaveFloat(memory, sp - 56, ctx.f31);
    uint32_t frame = PushFrame(memory, ctx, 27, 176);
    for (uint32_t i = 0; i < 12; i += 4)
        memory.Store32(out + i, memory.Load32(direction + i));
    // The game's random step. The upper half is the number, 0 to 65535. Times 1026 and divided by 65536: one of 1026
    // directions that are in a table
    uint32_t seed = memory.Load32(seedAddress) * 0x0019660Du + 0x3C6EF35Fu;
    memory.Store32(seedAddress, seed);
    double d[3] = { real(direction + 0), real(direction + 4), real(direction + 8) }, t[3];
    int32_t index = int16_t(uint16_t(((seed >> 16) * 1026) >> 16));
    for (uint32_t i = 0; i < 3; i++)
    {
        memory.Store32(frame + 80 + i * 4, memory.Load32(kDirections + uint32_t(index * 12) + i * 4));
        t[i] = real(frame + 80 + i * 4);
    }
    // The cross product gives the axis: at right angles to both
    const double axis[3] = { Single(d[1] * t[2] - Single(d[2] * t[1])), Single(d[2] * t[0] - Single(d[0] * t[2])),
        Single(d[0] * t[1] - Single(d[1] * t[0])) };
    GuestFrame buffer(ctx, base, 32);
    for (uint32_t i = 0; i < 3; i++)
    {
        if (std::isnan(axis[i]))
            return std::nullopt;
        h3::GuestRef<uint32_t>(buffer.Address(i * 4)) = SingleBits(axis[i]);
    }
    // Make it 1 long; its length says how far the two directions are apart
    Call(ctx, base, sub_8209B308, buffer.Address(0));
    double length = ctx.f1.f64;
    for (uint32_t i = 0; i < 12; i += 4)
        memory.Store32(frame + 96 + i, objects::Load32(buffer.Address(i)));
    // Both directions were the same: leave it
    if (!(length > real(kRealZero)))
        return out;
    // A second random number, 0 to 1, says how far to turn
    seed = seed * 0x0019660Du + 0x3C6EF35Fu;
    memory.Store32(seedAddress, seed);
    Store64(memory, frame + 80, seed >> 16);
    double part = Single(Single(double(seed >> 16)) * real(kRandomScale));
    double angle = Single(part * Single(greatest - least) + least);
    if (std::isnan(angle))
        return std::nullopt;
    ctx.f1.f64 = angle;
    // Cosine and sine of the angle
    Call(ctx, base, sub_82081428);
    double cosine = Single(ctx.f1.f64);
    ctx.f1.f64 = angle;
    Call(ctx, base, sub_82081358);
    ctx.f1.f64 = Single(ctx.f1.f64);
    ctx.f2.f64 = cosine;
    // The function that turns it works in a buffer of our own; copy the vector in, and the result out again
    for (uint32_t i = 0; i < 12; i += 4)
        h3::GuestRef<uint32_t>(buffer.Address(16 + i)) = memory.Load32(out + i);
    Call(ctx, base, sub_8209B278, buffer.Address(16), buffer.Address(0));
    for (uint32_t i = 0; i < 12; i += 4)
        memory.Store32(out + i, objects::Load32(buffer.Address(16 + i)));
    return out;
})
