// Object motion and sound state writers over read-only callees (docs/
// ROADMAP.md 6.4 simulation; addresses 821F-8252): a projectile's spin, a
// weapon slot's heat and blur, a pending impulse record, a random velocity
// in a cone, a sound class's scale and a controller for a player,
// decompiled as H3_REPLACE_STORES (replace.h). The callees store only to
// their stack or an output given in a GuestFrame; they are called
// (guest_call.h). record_48_initialize (820D3650) is inlined. Frames are
// recorded (cseries/call_frame.h). Float natives decline when the host is
// in flush mode and on NaN inputs. Reads that follow a store go through a
// StoreOverlay. Names are guesses ("name unconfirmed").

#include "cseries/call_frame.h"
#include "cseries/guest_memcpy.h"
#include "cseries/ppc_float.h"
#include "cseries/store_overlay.h"
#include "game/game_state_layout.h"
#include "guest_call.h"
#include "objects/object_reads.h"
#include "hooks/random_seed.h"
#include "replace.h"

#include <cmath>
#include <cstdint>
#include <cstring>
#include <optional>

PPC_EXTERN_FUNC(sub_8209B308);  // vector3d_normalize
PPC_EXTERN_FUNC(sub_82081358);  // sin (hooked)
PPC_EXTERN_FUNC(sub_82081428);  // cos (hooked)
PPC_EXTERN_FUNC(sub_820995C8);  // a unit vector from two angles
PPC_EXTERN_FUNC(sub_82100748);
PPC_EXTERN_FUNC(sub_820D83C0);
PPC_EXTERN_FUNC(sub_821FAE50);
PPC_EXTERN_FUNC(sub_820F8500);  // sound_class_get
PPC_EXTERN_FUNC(sub_820F9528);
PPC_EXTERN_FUNC(sub_8208DBD0);
PPC_EXTERN_FUNC(sub_820FD350);
PPC_EXTERN_FUNC(sub_820BB2A8);  // the angle between two unit vectors
PPC_EXTERN_FUNC(sub_8209B278);  // vector3d_rotate_about_axis
PPC_EXTERN_FUNC(sub_82112C68);
PPC_EXTERN_FUNC(sub_82320050);  // an object by its placement
PPC_EXTERN_FUNC(sub_8209A080);  // object_get_origin
PPC_EXTERN_FUNC(sub_820ADE58);  // matrix4x3_transform_point
PPC_EXTERN_FUNC(sub_820C1A90);  // two angles from a vector
PPC_EXTERN_FUNC(sub_820D1468);  // arc cosine of a value held in [-1, 1]
PPC_EXTERN_FUNC(sub_820FE330);  // a physics body's object
PPC_EXTERN_FUNC(sub_820F07D0);  // matrix4x3_from_forward_and_up
PPC_EXTERN_FUNC(sub_820F9610);  // logarithm
PPC_EXTERN_FUNC(sub_820B5108);  // exp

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
    // lis -32254 (0x82020000) + 9500 0.0, + 8700 1.0, + 8296 more 5.0, +
    // 10000 more 0.0001; lis -32253 (0x82030000) - 20212, + 14428 0.2; lis
    // -32256 + 2868 1 / 65535, + 3208 a double; lis -32252 - 21872 the zero
    // vector.
    constexpr uint32_t kRealZero = 0x8202251C;
    constexpr uint32_t kRealOne = 0x820221FC;
    constexpr uint32_t kRealFive = 0x82024264;
    constexpr uint32_t kMinusOne = 0x82032938;
    constexpr uint32_t kLeastSpin = 0x8202490C;
    constexpr uint32_t kMutedGain = 0x8202B10C;
    constexpr uint32_t kQuietGain = 0x8203385C;
    constexpr uint32_t kRandomScale = 0x82000B34;
    constexpr uint32_t kHeatWrap = 0x82000C88;
    constexpr uint32_t kZeroVector = 0x8203AA90;
    constexpr uint32_t kMovieState = 0x83142940;    // lis -31980 (0x83140000) + 10560
    constexpr uint32_t kSoundMuted = 0x83142B34;    // + 10856 + 204

    // lis -32140 (0x82740000) + 17008: default light values; lis -31974
    // (0x831A0000) - 20452 / - 20456 / - 20460: an "initialized" word and
    // two values made once from the doubles at lis -32250 - 30728 and lis
    // -32256 + 4696.
    constexpr uint32_t kDefaultLight = 0x82744270;
    constexpr uint32_t kLightReady = 0x8319B01C;
    constexpr uint32_t kLightScale = 0x8319B018;
    constexpr uint32_t kLightLogScale = 0x8319B014;
    constexpr uint32_t kLightScaleSource = 0x820587F8;
    constexpr uint32_t kLightLogSource = 0x82001258;

    double LoadDouble(const StoreOverlay& memory, uint32_t address)
    {
        uint64_t bits = uint64_t(memory.Load32(address)) << 32 | memory.Load32(address + 4);
        double value;
        std::memcpy(&value, &bits, sizeof(value));
        return value;
    }

    uint32_t ObjectData(const StoreOverlay& memory, const PPCContext& ctx, uint32_t object)
    {
        return memory.Load32(memory.Load32(objects::TlsSlot(ctx, tls::kObjects) + 68) + ((object << 4) & 0x000FFFF0) + 12);
    }
    void CopyWords(StoreOverlay& memory, uint32_t to, uint32_t from)
    {
        for (uint32_t i = 0; i < 12; i += 4)
            memory.Store32(to + i, memory.Load32(from + i));
    }
    // An output in a GuestFrame, read from memory itself: the frame's
    // addresses can overlap the recorded stack stores the overlay shows.
    void CopyOut(StoreOverlay& memory, uint32_t to, uint32_t buffer)
    {
        for (uint32_t i = 0; i < 12; i += 4)
            memory.Store32(to + i, objects::Load32(buffer + i));
    }
}

// projectile_set_spin(r3 projectile) -> the frame's axis (frame +80): from
// the angular velocity (+132): above [0x8202490C] +352 bit 0 set, +452 the
// axis, +464 / +468 = the sine and cosine of its angle per tick; else the
// bit cleared, 0.0 and 1.0. Saves r30 / r31 and f31, a 128-byte frame (name
// unconfirmed).
H3_REPLACE_STORES(82342640, projectile_set_spin, {
    if (ppc::FlushModeOn())
        return std::nullopt;
    StoreOverlay memory(stores);
    auto real = [&](uint32_t address) { return double(memory.LoadFloat(address)); };
    uint32_t data = ObjectData(memory, ctx, ctx.r3.u32);
    Store64(memory, ctx.r1.u32 - 32, ctx.f31.u64);
    uint32_t axis = PushFrame(memory, ctx, 30, 128) + 80;
    double speed;
    {
        GuestFrame buffer(ctx, base, 16);
        for (uint32_t i = 0; i < 12; i += 4)
            h3::GuestRef<uint32_t>(buffer.Address(i)) = memory.Load32(data + 132 + i);
        Call(ctx, base, sub_8209B308, buffer.Address(0));
        speed = ctx.f1.f64;
        CopyOut(memory, axis, buffer.Address(0));
    }
    if (std::isnan(speed))
        return std::nullopt;
    uint32_t flags = memory.Load32(data + 352);
    if (!(speed > real(kLeastSpin)))
    {
        memory.Store32(data + 352, flags & ~1u);
        memory.Store32(data + 464, SingleBits(real(kRealZero)));
        memory.Store32(data + 468, SingleBits(real(kRealOne)));
        return axis;
    }
    double angle = Single(real(objects::TlsSlot(ctx, tls::kGameTimeGlobals) + 8) * speed);
    memory.Store32(data + 352, flags | 1);
    CopyWords(memory, data + 452, axis);
    ctx.f1.f64 = angle;
    Call(ctx, base, sub_82081358);
    memory.Store32(data + 464, SingleBits(ctx.f1.f64));
    ctx.f1.f64 = angle;
    Call(ctx, base, sub_82081428);
    memory.Store32(data + 468, SingleBits(ctx.f1.f64));
    return axis;
})

// weapon_slot_heat_update(r3 weapon, r4 slot) -> r3 as the last callee
// leaves it: for a slot the definition has (+1116): +468 (of the 52-byte
// slot) grows by the entry's (308 bytes) +264 per second, wrapping past
// 1.0 to [0x82000C88]; +464 by a blend of its +288 and +92 (by
// sub_820D83C0 for the holder, or all or nothing with definition bit 27 of
// +428), up to 1.0. Saves r27-r31, a 128-byte frame (name unconfirmed).
H3_REPLACE_STORES(8234A1D8, weapon_slot_heat_update, {
    if (ppc::FlushModeOn())
        return std::nullopt;
    StoreOverlay memory(stores);
    auto real = [&](uint32_t address) { return double(memory.LoadFloat(address)); };
    uint32_t weapon = ctx.r3.u32, slot = ctx.r4.u32;
    PushFrame(memory, ctx, 27, 128);
    uint32_t data = ObjectData(memory, ctx, weapon), definition = objects::RawTagAddress(memory.Load32(data));
    if (int32_t(memory.Load32(definition + 1116)) <= int32_t(slot))
        return weapon;
    uint32_t state = data + slot * 52 + 436, entry = memory.Load32(definition + 1120) + slot * 308;
    uint32_t firing = Call(ctx, base, sub_82100748, weapon, slot) & 0xFF;
    uint32_t holder = memory.Load8(data + 353) != 0 ? memory.Load32(data + 364) : kNone;
    uint32_t result = Call(ctx, base, sub_820D83C0, holder, weapon);
    double one = real(kRealOne), part = ctx.f1.f64, tick = real(objects::TlsSlot(ctx, tls::kGameTimeGlobals) + 8);
    if (((memory.Load32(definition + 428) >> 27) & 1) != 0)
        part = firing != 0 ? one : real(kRealZero);
    double turn = Single(real(entry + 264) * tick + real(state + 32));
    if (std::isnan(turn) || std::isnan(part))
        return std::nullopt;
    memory.Store32(state + 32, SingleBits(turn));
    if (turn > one)
    {
        double wrap;
        uint64_t bits = uint64_t(memory.Load32(kHeatWrap)) << 32 | memory.Load32(kHeatWrap + 4);
        std::memcpy(&wrap, &bits, sizeof(wrap));
        memory.Store32(state + 32, SingleBits(wrap));
    }
    double rate = Single(real(entry + 92) * part);
    rate = Single(Single(one - part) * real(entry + 288) + rate);
    double heat = Single(rate * tick + real(state + 28));
    if (std::isnan(heat))
        return std::nullopt;
    memory.Store32(state + 28, SingleBits(heat));
    memory.Store32(state + 28, SingleBits(heat > one ? one : heat));
    return result;
})

// creature_impulse_record_set(r3 object) -> data +376, or r3 as it came:
// an object with a kind 0 block (+368, s16 +374) gets its 48-byte impulse
// record: the block's vectors +152, +128, +140, flag 0x10 for byte +87,
// and with byte +164 (then cleared) its +172 / +168 and flag 0x1. Saves
// r28-r31, a 176-byte frame with the record (name unconfirmed).
H3_REPLACE_STORES(825267D8, creature_impulse_record_set, {
    StoreOverlay memory(stores);
    uint32_t frame = PushFrame(memory, ctx, 28, 176), record = frame + 80, data = ObjectData(memory, ctx, ctx.r3.u32);
    if (memory.Load32(data + 368) != 0)
        return ctx.r3.u32;
    uint32_t block = data + uint32_t(int32_t(int16_t(memory.Load16(data + 374))));
    if (block == 0)
        return ctx.r3.u32;
    // record_48_initialize's frame; the fields it sets that stay: +0, +4.
    memory.Store32(frame - 8, 0x82526828);
    Store64(memory, frame - 16, block);
    memory.Store32(frame - 96, frame);
    bool timed = memory.Load8(block + 164) != 0;
    memory.Store32(record + 0, timed ? memory.Load32(block + 172) : 138);
    memory.Store32(record + 4, timed ? memory.Load32(block + 168) : 12);
    memory.Store32(record + 8, (memory.Load8(block + 87) != 0 ? 0x100000u : 0) | (timed ? 0x10000u : 0));
    CopyWords(memory, record + 12, block + 152);
    CopyWords(memory, record + 24, block + 128);
    CopyWords(memory, record + 36, block + 140);
    if (timed)
        memory.Store8(block + 164, 0);
    if (!cseries::Memcpy(memory, frame, uint64_t(data) + 376, record, 48))
        return std::nullopt;
    return data + 376;
})

// cone_random_velocity(r3 ranges, r4 out) -> out, or r3 as it came for no
// speed (the zero vector): a speed in [+52, +56] along angles in [+36,
// +40] and [+44, +48], by the local random seed (0x827E3648). LR, r31, f31
// and the 128-byte frame recorded (name unconfirmed).
H3_REPLACE_STORES(821F9AA0, cone_random_velocity, {
    if (ppc::FlushModeOn())
        return std::nullopt;
    StoreOverlay memory(stores);
    auto real = [&](uint32_t address) { return double(memory.LoadFloat(address)); };
    uint32_t ranges = ctx.r3.u32, out = ctx.r4.u32;
    Store64(memory, ctx.r1.u32 - 24, ctx.f31.u64);
    uint32_t frame = PushFrame(memory, ctx, 31, 128);
    auto roll = [&](uint32_t range, uint32_t spill) {
        uint32_t seed = memory.Load32(h3::hooks::LocalRandomSeedAddress()) * 0x0019660Du + 0x3C6EF35Fu;
        memory.Store32(h3::hooks::LocalRandomSeedAddress(), seed);
        Store64(memory, spill, seed >> 16);
        double part = Single(Single(double(seed >> 16)) * real(kRandomScale)), low = real(range);
        return Single(part * Single(real(range + 4) - low) + low);
    };
    double speed = roll(ranges + 52, frame + 80);
    if (std::isnan(speed))
        return std::nullopt;
    if (speed == real(kRealZero))
    {
        CopyWords(memory, out, kZeroVector);
        return ranges;
    }
    double second = roll(ranges + 44, frame + 80), first = roll(ranges + 36, frame + 88);
    memory.Store32(frame + 84, SingleBits(second));
    memory.Store32(frame + 80, SingleBits(first));
    GuestFrame buffer(ctx, base, 32);
    h3::GuestRef<uint32_t>(buffer.Address(0)) = SingleBits(first);
    h3::GuestRef<uint32_t>(buffer.Address(4)) = SingleBits(second);
    Call(ctx, base, sub_820995C8, buffer.Address(16), buffer.Address(0));
    for (uint32_t i = 0; i < 12; i += 4)
    {
        double value = Single(double(objects::LoadFloat(buffer.Address(16 + i))) * speed);
        if (std::isnan(value))
            return std::nullopt;
        memory.Store32(out + i, SingleBits(value));
    }
    return out;
})

// sound_class_scale_update(s16 r3 class) -> r3 as the last callee leaves
// it: for a class in use (sub_821FAE50) without flag 0x1 (u16 +10): its
// TLS 552 state (68 bytes) goes to 1 (everything muted), 2 (a video plays,
// not in the main menu) or 0, once: +48 = 1.0 or 5.0 seconds, +8 the gain
// (sub_820F9528 of [0x8202B10C], 0.2 or 1.0). LR, r31 and the 96-byte
// frame recorded (name unconfirmed).
H3_REPLACE_STORES(821FB078, sound_class_scale_update, {
    if (ppc::FlushModeOn())
        return std::nullopt;
    StoreOverlay memory(stores);
    PushFrame(memory, ctx, 31, 96);
    uint32_t soundClass = ctx.r3.u32, index = uint32_t(int32_t(int16_t(uint16_t(soundClass))));
    uint32_t result = Call(ctx, base, sub_821FAE50, index);
    if ((result & 0xFF) == 0)
        return result;
    result = Call(ctx, base, sub_820F8500, soundClass);
    if ((memory.Load16(result + 10) & 1) != 0)
        return result;
    uint32_t state = objects::TlsSlot(ctx, 552) + index * 68;
    result = Call(ctx, base, sub_8208DBD0, kMovieState, 4u, 0x10081u);
    bool menu = memory.Load32(objects::TlsSlot(ctx, tls::kGameGlobals) + 16) == 3;
    uint32_t wanted = memory.Load8(kSoundMuted) != 0 ? 1 : result != 0 && !menu ? 2 : 0;
    if (memory.Load32(state + 64) == wanted)
        return result;
    memory.Store32(state + 64, wanted);
    memory.Store32(state + 48, FloatRegisterBits(memory.Load32(wanted != 2 && menu ? kRealFive : kRealOne)));
    ctx.f1.f64 = double(memory.LoadFloat(wanted == 1 ? kMutedGain : wanted == 2 ? kQuietGain : kRealOne));
    result = Call(ctx, base, sub_820F9528);
    memory.Store32(state + 8, result);
    return result;
})

// player_controller_claim(r3 handle, r4 flag byte, r5 optional out
// controller) -> r3 as the last callee leaves it: with the flag 1, the
// first controller in use (TLS 216 +184, TLS 268 state 0 or 1) whose
// player (+200) matches the handle (sub_820FD350 either way round): out =
// it (else NONE) and the flag = 0. Saves r26-r31, a 144-byte frame (name
// unconfirmed).
H3_REPLACE_STORES(822008F0, player_controller_claim, {
    StoreOverlay memory(stores);
    uint32_t handle = ctx.r3.u32, flag = ctx.r4.u32, out = ctx.r5.u32, result = handle;
    PushFrame(memory, ctx, 26, 144);
    if (out != 0)
        memory.Store32(out, kNone);
    if (memory.Load8(flag) != 1)
        return result;
    uint32_t mapping = objects::TlsSlot(ctx, tls::kPlayerMappingGlobals), states = objects::TlsSlot(ctx, 268);
    for (uint32_t i = 0; i < 4; i++)
    {
        uint32_t player = memory.Load32(mapping + 200 + i * 4);
        if (memory.Load32(mapping + 184 + i * 4) == kNone ||
            (objects::ShiftBit(memory.Load32(states + i * 12 + 1412)) & 3) == 0 || player == kNone)
            continue;
        result = Call(ctx, base, sub_820FD350, player, handle);
        if ((result & 0xFF) == 0)
            result = Call(ctx, base, sub_820FD350, handle, player);
        if ((result & 0xFF) == 0)
            continue;
        if (out != 0)
            memory.Store32(out, i);
        memory.Store8(flag, 0);
        break;
    }
    return result;
})

// particle_sprite_randomize(r3 particle {+4 part, +8 TLS 436 element}) ->
// r3: for a part (116 bytes) with flag bit 2 and a bitmap (its material's
// s16 +118 entry): a random sequence (64 bytes) and sprite (32 bytes) of
// the bitmap, or of its second list; +52 / +56 = the sprite's corner, +60
// / +64 its size. Steps the local random seed (name unconfirmed).
H3_REPLACE_STORES(822308C8, particle_sprite_randomize, {
    if (ppc::FlushModeOn())
        return std::nullopt;
    StoreOverlay memory(stores);
    auto real = [&](uint32_t address) { return double(memory.LoadFloat(address)); };
    uint32_t particle = ctx.r3.u32;
    uint32_t element = memory.Load32(objects::TlsSlot(ctx, 436) + 68) + (memory.Load32(particle + 8) & 0xFFFF) * 80;
    uint32_t definition = objects::RawTagAddress(memory.Load32(element + 4));
    uint32_t part = memory.Load32(definition + 24) + memory.Load32(particle + 4) * 116;
    if (((memory.Load32(part + 4) >> 2) & 1) == 0)
        return particle;
    uint32_t material = memory.Load32(part + 52);
    int32_t slot = int16_t(memory.Load16(material + 118));
    if (slot == -1)
        return particle;
    uint32_t index = memory.Load32(memory.Load32(material + 20) + uint32_t(slot * 24) + 12);
    if (index == kNone)
        return particle;
    uint32_t bitmap = objects::RawTagAddress(index), list = int32_t(memory.Load32(bitmap + 32)) > 0 ? 32 : 84;
    uint32_t count = memory.Load32(bitmap + list);
    if (int32_t(count) <= 0)
        return particle;
    auto pick = [&](uint32_t of) {
        uint32_t seed = memory.Load32(h3::hooks::LocalRandomSeedAddress()) * 0x0019660Du + 0x3C6EF35Fu;
        memory.Store32(h3::hooks::LocalRandomSeedAddress(), seed);
        return uint32_t(int32_t(int16_t(uint16_t(((seed >> 16) * uint32_t(int32_t(int16_t(uint16_t(of))))) >> 16))));
    };
    uint32_t sequence = pick(count) * 64 + memory.Load32(bitmap + list + 4);
    if (sequence == 0)
        return particle;
    uint32_t sprite = pick(memory.Load32(sequence + 52)) * 32 + memory.Load32(sequence + 56);
    memory.Store32(particle + 52, FloatRegisterBits(memory.Load32(sprite + 8)));
    memory.Store32(particle + 56, FloatRegisterBits(memory.Load32(sprite + 16)));
    double width = Single(real(sprite + 12) - real(sprite + 8)), height = Single(real(sprite + 20) - real(sprite + 16));
    if (std::isnan(width) || std::isnan(height))
        return std::nullopt;
    memory.Store32(particle + 60, SingleBits(width));
    memory.Store32(particle + 64, SingleBits(height));
    return particle;
})

// creature_surface_matrix_align(r3 object, r4 matrix (52 bytes)) -> the
// matrix, or r3 as it came: a creature with a body (+160) on a surface
// (byte +1218 == 1): the matrix turned so that its up is the surface normal
// (+1324), its forward kept as near as can be (the velocity's, +96, when
// they are parallel), and moved up by the definition's +920 less as much
// along the normal. Saves r29-r31, f29-f31, a 160-byte frame (name
// unconfirmed).
H3_REPLACE_STORES(8236F448, creature_surface_matrix_align, {
    if (ppc::FlushModeOn())
        return std::nullopt;
    StoreOverlay memory(stores);
    auto real = [&](uint32_t address) { return double(memory.LoadFloat(address)); };
    uint32_t matrix = ctx.r4.u32, sp = ctx.r1.u32, data = ObjectData(memory, ctx, ctx.r3.u32), normal = data + 1324;
    Store64(memory, sp - 56, ctx.f29.u64);
    Store64(memory, sp - 48, ctx.f30.u64);
    Store64(memory, sp - 40, ctx.f31.u64);
    uint32_t vector = PushFrame(memory, ctx, 29, 160) + 80;
    if (memory.Load32(data + 160) == kNone || memory.Load8(data + 1218) != 1)
        return ctx.r3.u32;
    struct Vector
    {
        double x, y, z;
    };
    auto load = [&](uint32_t from) { return Vector{ real(from), real(from + 4), real(from + 8) }; };
    auto cross = [](const Vector& a, const Vector& b) {
        return Vector{ Single(a.y * b.z - Single(a.z * b.y)), Single(a.z * b.x - Single(a.x * b.z)),
            Single(a.x * b.y - Single(a.y * b.x)) };
    };
    GuestFrame buffer(ctx, base, 80);
    uint32_t work = buffer.Address(0), copy = buffer.Address(16);
    auto normalize = [&](const Vector& v) {
        h3::GuestRef<uint32_t>(work) = SingleBits(v.x);
        h3::GuestRef<uint32_t>(work + 4) = SingleBits(v.y);
        h3::GuestRef<uint32_t>(work + 8) = SingleBits(v.z);
        Call(ctx, base, sub_8209B308, work);
        return Vector{ double(objects::LoadFloat(work)), double(objects::LoadFloat(work + 4)), double(objects::LoadFloat(work + 8)) };
    };
    double height = real(objects::RawTagAddress(memory.Load32(data)) + 920), zero = real(kRealZero);
    Vector up = load(normal), forward = load(matrix + 4);
    Vector side = normalize(cross(up, forward));
    if (std::isnan(ctx.f1.f64) || std::isnan(height))
        return std::nullopt;
    if (ctx.f1.f64 == zero)
    {
        Vector along = load(data + 96);
        side = { Single(forward.z * along.y - Single(forward.y * along.z)), Single(forward.x * along.z - Single(along.x * forward.z)),
            Single(along.x * forward.y - Single(forward.x * along.y)) };
    }
    Vector turned{ Single(up.z * side.y - Single(up.y * side.z)), Single(up.x * side.z - Single(up.z * side.x)),
        Single(up.y * side.x - Single(up.x * side.y)) };
    normalize(turned);
    CopyOut(memory, vector, work);
    for (uint32_t i = 0; i < 52; i += 4)
        h3::GuestRef<uint32_t>(copy + i) = memory.Load32(matrix + i);
    uint32_t result = Call(ctx, base, sub_820F07D0, copy, work, normal);
    double position[3] = { real(matrix + 40), real(matrix + 44), real(matrix + 48) };
    for (uint32_t i = 0; i < 40; i += 4)
        memory.Store32(matrix + i, objects::Load32(copy + i));
    double level = Single(height * zero), lift[3] = { level, level, height }, axis[3] = { up.x, up.y, up.z };
    for (uint32_t i = 0; i < 3; i++)
    {
        double value = Single(axis[i] * -height + Single(lift[i] + position[i]));
        if (std::isnan(value))
            return std::nullopt;
        memory.Store32(matrix + 40 + i * 4, SingleBits(value));
    }
    return result == copy ? matrix : result;
})

// light_color_split(r3 out {exposure, r, g, b}, r4 handle) -> out: the
// color (+12, +156, +300 of a TLS 592 record in use (508 bytes), or the
// default) x a constant, and how many stops its brightest channel is above
// 1 as a part of the most, in [0, 1], taken out of the channels. The two
// constants are made on the first call. Saves r29-r31, f29-f31, a 144-byte
// frame (name unconfirmed).
H3_REPLACE_STORES(8223BD20, light_color_split, {
    if (ppc::FlushModeOn())
        return std::nullopt;
    StoreOverlay memory(stores);
    auto real = [&](uint32_t address) { return double(memory.LoadFloat(address)); };
    auto call = [&](PPCFunc& function, double value) {
        ctx.f1.f64 = value;
        Call(ctx, base, function);
        return Single(ctx.f1.f64);
    };
    uint32_t out = ctx.r3.u32, handle = ctx.r4.u32, sp = ctx.r1.u32, source = kDefaultLight;
    Store64(memory, sp - 56, ctx.f29.u64);
    Store64(memory, sp - 48, ctx.f30.u64);
    Store64(memory, sp - 40, ctx.f31.u64);
    PushFrame(memory, ctx, 29, 144);
    if (handle != kNone)
    {
        uint32_t record = objects::TlsSlot(ctx, 592) + (handle & 0xFFFF) * 508;
        if ((memory.Load8(record) & 1) != 0)
            source = record + 4;
    }
    double zero = real(kRealZero), one = real(kRealOne);
    uint32_t ready = memory.Load32(kLightReady);
    if ((ready & 1) == 0)
    {
        ready |= 1;
        memory.Store32(kLightReady, ready);
        memory.Store32(kLightScale, SingleBits(Single(one / Single(std::sqrt(LoadDouble(memory, kLightScaleSource))))));
    }
    double scale = real(kLightScale);
    memory.Store32(out, SingleBits(zero));
    for (uint32_t i = 0; i < 3; i++)
        memory.Store32(out + 4 + i * 4, SingleBits(Single(real(source + 12 + i * 144) * scale)));
    if ((ready & 2) == 0)
    {
        memory.Store32(kLightReady, ready | 2);
        memory.Store32(kLightLogScale, SingleBits(call(sub_820F9610, LoadDouble(memory, kLightLogSource))));
    }
    double r = real(out + 4), g = real(out + 8), b = real(out + 12), brightest = r > g ? r : g;
    if (std::isnan(r) || std::isnan(g) || std::isnan(b))
        return std::nullopt;
    brightest = brightest > b ? brightest : b;
    if (!(brightest > real(kLeastSpin)))
        brightest = real(kLeastSpin);
    double logarithm = call(sub_820F9610, brightest), most = real(kLightLogScale), part = Single(logarithm / most);
    if (std::isnan(part))
        return std::nullopt;
    if (!(part > zero))
        part = zero;
    else if (!(Single(logarithm * Single(one / most)) < one))
        part = one;
    memory.Store32(out, SingleBits(part));
    double exposure = call(sub_820B5108, -Single(part * most));
    for (uint32_t i = 4; i < 16; i += 4)
        memory.Store32(out + i, SingleBits(Single(real(out + i) * exposure)));
    return out;
})

// vector_turn_away(r3 from, r5 vector, f1 least angle) -> bool turned: a
// vector nearer to the direction than the angle is turned away from it, in
// their plane, to that angle; its length stays. Saves r30 / r31, f29-f31, a
// 160-byte frame (name unconfirmed).
H3_REPLACE_STORES(823697D8, vector_turn_away, {
    if (ppc::FlushModeOn())
        return std::nullopt;
    StoreOverlay memory(stores);
    uint32_t sp = ctx.r1.u32, from = ctx.r3.u32, vector = ctx.r5.u32;
    double least = ppc::Abs(ctx.f1.f64);
    Store64(memory, sp - 48, ctx.f29.u64);
    Store64(memory, sp - 40, ctx.f30.u64);
    Store64(memory, sp - 32, ctx.f31.u64);
    uint32_t frame = PushFrame(memory, ctx, 30, 160);
    GuestFrame buffer(ctx, base, 32);
    uint32_t direction = buffer.Address(0), axis = buffer.Address(16);
    for (uint32_t i = 0; i < 12; i += 4)
    {
        h3::GuestRef<uint32_t>(axis + i) = memory.Load32(from + i);
        h3::GuestRef<uint32_t>(direction + i) = memory.Load32(vector + i);
    }
    auto at = [](uint32_t address) { return double(objects::LoadFloat(address)); };
    Call(ctx, base, sub_8209B308, axis);
    Call(ctx, base, sub_8209B308, direction);
    double length = ctx.f1.f64;
    Call(ctx, base, sub_820BB2A8, axis, direction);
    double angle = ctx.f1.f64;
    if (std::isnan(length) || std::isnan(angle) || std::isnan(least))
        return std::nullopt;
    bool turn = angle < least;
    if (turn)
    {
        const double a[3] = { at(axis), at(axis + 4), at(axis + 8) }, b[3] = { at(direction), at(direction + 4), at(direction + 8) };
        for (uint32_t i = 0; i < 3; i++)
        {
            uint32_t j = (i + 1) % 3, k = (i + 2) % 3;
            h3::GuestRef<uint32_t>(axis + i * 4) = SingleBits(Single(a[j] * b[k] - Single(a[k] * b[j])));
        }
        Call(ctx, base, sub_8209B308, axis);
        double rest = Single(least - angle);
        ctx.f1.f64 = rest;
        Call(ctx, base, sub_82081428);
        double cosine = Single(ctx.f1.f64);
        ctx.f1.f64 = rest;
        Call(ctx, base, sub_82081358);
        ctx.f1.f64 = Single(ctx.f1.f64);
        ctx.f2.f64 = cosine;
        Call(ctx, base, sub_8209B278, direction, axis);
        Call(ctx, base, sub_8209B308, direction);
    }
    CopyOut(memory, frame + 80, direction);
    CopyOut(memory, frame + 96, axis);
    if (!turn)
        return 0;
    for (uint32_t i = 0; i < 12; i += 4)
    {
        double value = Single(at(direction + i) * length);
        if (std::isnan(value))
            return std::nullopt;
        memory.Store32(vector + i, SingleBits(value));
    }
    return 1;
})

// object_budget_flags_get(r3 out, r4 limits wanted) -> out: bit 0 the count
// of sub_82112C68 below [0x8279DC30], bit 1 fewer than 204 object slots
// left, bit 2 object globals +4 above 115 (each when asked for), bit 3 the
// count below [0x8279DC28] or fewer than 51 slots. LR and the 96-byte frame
// recorded (name unconfirmed).
H3_REPLACE_STORES(82363B90, object_budget_flags_get, {
    StoreOverlay memory(stores);
    uint32_t out = ctx.r3.u32, wanted = ctx.r4.u32, array = objects::TlsSlot(ctx, tls::kObjects);
    PushFrame(memory, ctx, 32, 96);
    int32_t count = int32_t(Call(ctx, base, sub_82112C68, out));
    int32_t free = int32_t(memory.Load32(array + 32) - memory.Load32(array + 56));
    int32_t active = int32_t(memory.Load32(objects::TlsSlot(ctx, tls::kObjectGlobals) + 4));
    uint32_t flags = 0;
    flags |= (wanted & 1) != 0 && count < int32_t(memory.Load32(0x8279DC30)) ? 1 : 0;
    flags |= (wanted & 2) != 0 && free < 204 ? 2 : 0;
    flags |= (wanted & 4) != 0 && active > 115 ? 4 : 0;
    flags |= count < int32_t(memory.Load32(0x8279DC28)) || free < 51 ? 8 : 0;
    memory.Store32(out, flags);
    return out;
})

// camera_point_get(r3 scenario cameras, r4 index, r5 / r6 / r7 optional out
// position, forward, up) -> the r3 the last call leaves: the 84-byte entry
// (+304, count s16 +252); with flag bit 0 and an object placement (+52, not
// 0xFF at +58) that exists, the position relative to the object's first
// node, taken from its origin. Saves r19-r31, a 288-byte frame (name
// unconfirmed).
H3_REPLACE_STORES(821D1F20, camera_point_get, {
    if (ppc::FlushModeOn())
        return std::nullopt;
    StoreOverlay memory(stores);
    uint32_t result = ctx.r3.u32, index = ctx.r4.u32, frame = PushFrame(memory, ctx, 19, 288);
    const uint32_t outs[3] = { ctx.r5.u32, ctx.r6.u32, ctx.r7.u32 };
    if (ctx.r4.s32 < 0 || ctx.r4.s32 >= int16_t(memory.Load16(result + 252)))
        return result;
    uint32_t entry = result + index * 84 + 304, words[3][3];
    for (uint32_t v = 0; v < 3; v++)
        for (uint32_t i = 0; i < 3; i++)
            words[v][i] = memory.Load32(entry + 16 + v * 12 + i * 4);
    if ((memory.Load8(entry) & 1) != 0 && memory.Load8(entry + 58) != 255)
    {
        result = Call(ctx, base, sub_82320050, entry + 52);
        if (result != kNone)
        {
            uint32_t object = result, data = ObjectData(memory, ctx, object);
            uint32_t node = data + uint32_t(int32_t(int16_t(memory.Load16(data + 316))));
            GuestFrame buffer(ctx, base, 96);
            uint32_t origin = buffer.Address(0), moved = buffer.Address(16), matrix = buffer.Address(32);
            Call(ctx, base, sub_8209A080, object, origin);
            CopyOut(memory, frame + 96, origin);
            if (!cseries::Memcpy(memory, frame, uint64_t(ctx.r1.u64 & 0xFFFFFFFF00000000ull) | (frame + 112), node, 52))
                return std::nullopt;
            CopyWords(memory, frame + 152, kZeroVector);
            for (uint32_t i = 0; i < 52; i += 4)
                h3::GuestRef<uint32_t>(matrix + i) = memory.Load32(frame + 112 + i);
            Call(ctx, base, sub_820ADE58, matrix, entry + 16, moved);
            for (uint32_t i = 0; i < 3; i++)
            {
                double value =
                    Single(double(objects::LoadFloat(origin + i * 4)) + -double(objects::LoadFloat(moved + i * 4)));
                if (std::isnan(value))
                    return std::nullopt;
                words[0][i] = SingleBits(value);
                memory.Store32(frame + 80 + i * 4, words[0][i]);
            }
            result = frame + 112;
        }
    }
    for (uint32_t v = 0; v < 3; v++)
        for (uint32_t i = 0; i < 3 && outs[v] != 0; i++)
            memory.Store32(outs[v] + i * 4, words[v][i]);
    return result;
})

// direction_limit_turn(r3 wanted, r4 from, r5 optional angles, r7 out, r8
// optional side, f1 most) -> the r3 the last call leaves: out = the wanted
// direction, or, when it is more than the angle away from the other one (in
// yaw / pitch), as far toward it as that. Close to the pole of "angles"
// (cos 1.5495) those are taken for the second direction's. The side (1.0 /
// -1.0) keeps a turn of nearly half a circle going the same way. Saves
// r28-r31, f30 / f31, a 176-byte frame (name unconfirmed).
H3_REPLACE_STORES(82136F08, direction_limit_turn, {
    ppc::FlushModeOff flushModeOff(ctx);
    constexpr uint32_t kNearPole = 0x82000D70, kHalfCircle = 0x827614E0, kCircle = 0x827614DC;
    constexpr uint32_t kSideHalfCircle = 0x827C1BF0, kSideCircle = 0x827C1BEC, kSideMargin = 0x82000974;
    StoreOverlay memory(stores);
    auto real = [&](uint32_t address) { return double(memory.LoadFloat(address)); };
    auto at = [](uint32_t address) { return double(objects::LoadFloat(address)); };
    uint32_t sp = ctx.r1.u32, wanted = ctx.r3.u32, from = ctx.r4.u32, pole = ctx.r5.u32, out = ctx.r7.u32, sideAt = ctx.r8.u32;
    double most = ctx.f1.f64;
    Store64(memory, sp - 56, ctx.f30.u64);
    Store64(memory, sp - 48, ctx.f31.u64);
    uint32_t frame = PushFrame(memory, ctx, 28, 176), words[3];
    for (uint32_t i = 0; i < 3; i++)
        words[i] = memory.Load32(wanted + i * 4);
    GuestFrame buffer(ctx, base, 48);
    Call(ctx, base, sub_820C1A90, buffer.Address(8), wanted);
    Call(ctx, base, sub_820C1A90, buffer.Address(0), from);
    uint32_t result = frame + 80;
    double start[2] = { at(buffer.Address(0)), at(buffer.Address(4)) }, end[2] = { at(buffer.Address(8)), at(buffer.Address(12)) };
    if (pole != 0)
    {
        uint32_t vector = buffer.Address(16);
        Call(ctx, base, sub_820995C8, vector, pole);
        result = frame + 96;
        double dot = Single(real(from + 4) * at(vector + 4));
        dot = Single(real(from + 8) * at(vector + 8) + dot);
        dot = Single(real(from) * at(vector) + dot);
        ctx.f1.f64 = LoadDouble(memory, kNearPole);
        Call(ctx, base, sub_82081428, result);
        if (std::isnan(dot))
            return std::nullopt;
        if (dot > Single(ctx.f1.f64))
        {
            start[0] = real(pole);
            start[1] = real(pole + 4);
        }
    }
    double yaw = Single(end[0] - start[0]), pitch = Single(end[1] - start[1]), half = real(kHalfCircle), circle = real(kCircle);
    if (std::isnan(yaw) || std::isnan(pitch) || std::isnan(most))
        return std::nullopt;
    if (!(yaw < half))
        yaw = Single(yaw - circle);
    if (!(yaw > -half))
        yaw = Single(yaw + circle);
    double turn = yaw;
    if (sideAt != 0)
    {
        double side = real(sideAt), zero = real(kRealZero);
        if (std::isnan(side))
            return std::nullopt;
        if (ppc::Abs(yaw) > Single(real(kSideHalfCircle) - real(kSideMargin)))
        {
            if (side > zero && yaw < zero)
                turn = Single(yaw + real(kSideCircle));
            else if (side < zero && yaw > zero)
                turn = Single(yaw - real(kSideCircle));
        }
        memory.Store32(sideAt, memory.Load32(turn > zero ? kRealOne : kMinusOne));
    }
    for (uint32_t i = 0; i < 3; i++)
        memory.Store32(out + i * 4, words[i]);
    double length = Single(std::sqrt(Single(pitch * pitch + Single(turn * turn))));
    if (!(length > most))
        return result;
    double part = Single(most / length);
    h3::GuestRef<uint32_t>(buffer.Address(8)) = SingleBits(Single(part * turn + start[0]));
    h3::GuestRef<uint32_t>(buffer.Address(12)) = SingleBits(Single(part * pitch + start[1]));
    Call(ctx, base, sub_820995C8, buffer.Address(32), buffer.Address(8));
    CopyOut(memory, out, buffer.Address(32));
    return out;
})

// contact_axes_get(r3 sizes, r4 out forward, r5 out up, r6 contact): the
// contact's forward (+260) and up (+272); without flag 0x200 (+12) and byte
// +193, and with both sizes (bytes +12 / +13) above 2, turned by the angle
// from its other axis (+180) to its up, and nothing when they are parallel.
// Saves r28-r31, f30 / f31, a 160-byte frame. Result: the r3 the last call
// leaves (name unconfirmed).
H3_REPLACE_STORES(822DF170, contact_axes_get, {
    ppc::FlushModeOff flushModeOff(ctx);
    StoreOverlay memory(stores);
    auto real = [&](uint32_t address) { return double(memory.LoadFloat(address)); };
    uint32_t sp = ctx.r1.u32, sizes = ctx.r3.u32, forward = ctx.r4.u32, up = ctx.r5.u32, contact = ctx.r6.u32;
    Store64(memory, sp - 56, ctx.f30.u64);
    Store64(memory, sp - 48, ctx.f31.u64);
    uint32_t frame = PushFrame(memory, ctx, 28, 160);
    if ((memory.Load32(contact + 12) & 0x200) != 0 || memory.Load8(contact + 193) != 0 || memory.Load8(sizes + 13) <= 2
        || memory.Load8(sizes + 12) <= 2)
    {
        CopyWords(memory, forward, contact + 260);
        CopyWords(memory, up, contact + 272);
        return sizes;
    }
    const double a[3] = { real(contact + 180), real(contact + 184), real(contact + 188) };
    const double b[3] = { real(contact + 272), real(contact + 276), real(contact + 280) };
    double zero = real(kRealZero), one = real(kRealOne), least = real(kMinusOne);
    double dot = Single(b[0] * a[0] + Single(b[2] * a[2] + Single(b[1] * a[1])));
    if (std::isnan(dot))
        return std::nullopt;
    dot = !(dot > least) ? least : dot < one ? dot : one;
    if (ppc::Abs(Single(dot - one)) < real(kLeastSpin))
        return sizes;
    ctx.f1.f64 = dot;
    uint32_t result = Call(ctx, base, sub_820D1468, sizes);
    double angle = ctx.f1.f64;
    if (std::isnan(angle))
        return std::nullopt;
    if (angle == zero)
        return result;
    GuestFrame buffer(ctx, base, 48);
    uint32_t axis = buffer.Address(0);
    h3::GuestRef<uint32_t>(axis) = SingleBits(Single(a[2] * b[1] - Single(a[1] * b[2])));
    h3::GuestRef<uint32_t>(axis + 4) = SingleBits(Single(a[0] * b[2] - Single(b[0] * a[2])));
    h3::GuestRef<uint32_t>(axis + 8) = SingleBits(Single(b[0] * a[1] - Single(a[0] * b[1])));
    Call(ctx, base, sub_8209B308, axis);
    double length = ctx.f1.f64;
    CopyOut(memory, frame + 80, axis);
    if (std::isnan(length))
        return std::nullopt;
    if (length == zero)
        return frame + 80;
    const uint32_t outs[2] = { up, forward }, sources[2] = { contact + 272, contact + 260 };
    for (uint32_t v = 0; v < 2; v++)
    {
        uint32_t vector = buffer.Address(16 + v * 16);
        for (uint32_t i = 0; i < 12; i += 4)
            h3::GuestRef<uint32_t>(vector + i) = memory.Load32(sources[v] + i);
        ctx.f1.f64 = angle;
        Call(ctx, base, sub_82081428);
        double cosine = Single(ctx.f1.f64);
        ctx.f1.f64 = angle;
        Call(ctx, base, sub_82081358);
        ctx.f1.f64 = Single(ctx.f1.f64);
        ctx.f2.f64 = cosine;
        Call(ctx, base, sub_8209B278, vector, axis);
        Call(ctx, base, sub_8209B308, vector);
        if (std::isnan(ctx.f1.f64))
            return std::nullopt;
    }
    for (uint32_t v = 0; v < 2; v++)
        CopyOut(memory, outs[v], buffer.Address(16 + v * 16));
    return forward;
})

// physics_cast_hit_add(r3 collector, r4 shape, r5 {normal, fraction +16})
// -> the r3 the last call leaves: a nearer hit (below 1.0 and the result's
// (+8) own +24) on a body (the topmost shape's (+12) kind 1, at s8 +16)
// whose object is not one of the two left out (+12 / +16), from the front
// (normal against +12): byte +20 = 1, the fraction (also +4), the normal
// (+28), the part (+40: byte +30 of a shape of kind 30, else 0) and the
// object's +8 (+44, NONE without). Saves r27-r31, a 144-byte frame (name
// unconfirmed).
H3_REPLACE_STORES(8225BBD0, physics_cast_hit_add, {
    ppc::FlushModeOff flushModeOff(ctx);
    constexpr uint32_t kBodyObjects = 0x828C425C;
    StoreOverlay memory(stores);
    auto real = [&](uint32_t address) { return double(memory.LoadFloat(address)); };
    uint32_t collector = ctx.r3.u32, shape = ctx.r4.u32, hit = ctx.r5.u32, result = collector;
    uint32_t frame = PushFrame(memory, ctx, 27, 144);
    double fraction = real(hit + 16);
    if (std::isnan(fraction))
        return std::nullopt;
    if (!(fraction < real(kRealOne)))
        return result;
    uint32_t record = memory.Load32(collector + 8), top = shape, steps = 0;
    if (!(fraction < real(record + 24)))
        return result;
    for (uint32_t next; (next = memory.Load32(top + 12)) != 0; top = next)
        if (++steps > 0x1000)
            return std::nullopt;
    if (memory.Load8(top + 24) != 1)
        return result;
    uint32_t body = top + uint32_t(int32_t(int8_t(memory.Load8(top + 16)))), without = memory.Load32(collector + 12);
    if (body == 0)
        return result;
    if (without != kNone)
    {
        result = Call(ctx, base, sub_820FE330, body);
        if (result != kNone && (result == without || result == memory.Load32(collector + 16)))
            return result;
    }
    uint32_t normal[3];
    for (uint32_t i = 0; i < 3; i++)
    {
        normal[i] = memory.Load32(hit + i * 4);
        memory.Store32(frame + 80 + i * 4, SingleBits(real(hit + i * 4)));
    }
    double dot = Single(real(record + 16) * real(hit + 4));
    dot = Single(real(record + 20) * real(hit + 8) + dot);
    dot = Single(real(hit) * real(record + 12) + dot);
    if (std::isnan(dot))
        return std::nullopt;
    if (!(dot < real(kRealZero)))
        return result;
    result = Call(ctx, base, sub_820FE330, body);
    memory.Store8(collector + 20, 1);
    memory.Store32(record + 24, SingleBits(fraction));
    for (uint32_t i = 0; i < 3; i++)
        memory.Store32(record + 28 + i * 4, normal[i]);
    memory.Store32(record + 40, 0);
    memory.Store32(record + 44, kNone);
    memory.Store32(collector + 4, SingleBits(fraction));
    if (result != kNone)
        memory.Store32(record + 44,
            memory.Load32(memory.Load32(memory.Load32(kBodyObjects) + 68) + (result & 0xFFFF) * 144 + 8));
    uint32_t kind = memory.Load32(shape);
    if (memory.Load32(kind + 12) == 30)
        memory.Store32(record + 40, memory.Load8(kind + 30));
    return result;
})
