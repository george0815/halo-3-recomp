// How things move and turn: spinning projectiles, turning barrels, shells flying out of a weapon, limits for turning. And a
// few other small things: how loud a kind of sound is, sprites, and colours of light.
//
// These versions keep what they want to change in "stores", and it is written at the end. The functions they call can
// only write to a buffer on the stack (a GuestFrame); it is copied from there.
// H3Native/README.md explains how to read these functions; names are guesses.

#include "cseries/call_frame.h"
#include "cseries/guest_memcpy.h"
#include "cseries/ppc_float.h"
#include "cseries/store_overlay.h"
#include "game/game_state_layout.h"
#include "guest_call.h"
#include "objects/object_reads.h"
#include "hooks/random_seed.h"
#include "replace.h"
#include "types/string_names.h"

#include <cmath>
#include <cstdint>
#include <cstring>
#include <optional>

namespace names = h3::native::names;  // the game's own names for parts, animations and values

PPC_EXTERN_FUNC(sub_8209B308);  // vector3d_normalize
PPC_EXTERN_FUNC(sub_82081358);  // sin (hooked)
PPC_EXTERN_FUNC(sub_82081428);  // cos (hooked)
PPC_EXTERN_FUNC(sub_820995C8);  // vector3d_from_angles: a unit vector from two angles
PPC_EXTERN_FUNC(sub_82100748);  // weapon_is_dual_wielded
PPC_EXTERN_FUNC(sub_820D83C0);  // unit_weapon_ready_part
PPC_EXTERN_FUNC(sub_821FAE50);  // sound_class_is_valid
PPC_EXTERN_FUNC(sub_820F8500);  // sound_class_get
PPC_EXTERN_FUNC(sub_820F9528);  // gain_to_decibels
PPC_EXTERN_FUNC(sub_8208DBD0);  // slot_list_find_last
PPC_EXTERN_FUNC(sub_820FD350);  // object_hangs_on
PPC_EXTERN_FUNC(sub_820BB2A8);  // vector3d_angle_between_any: the angle between two unit vectors
PPC_EXTERN_FUNC(sub_8209B278);  // vector3d_rotate_about_axis
PPC_EXTERN_FUNC(sub_82112C68);  // object_memory_free_get
PPC_EXTERN_FUNC(sub_82320050);  // an object by its placement
PPC_EXTERN_FUNC(sub_8209A080);  // object_get_origin
PPC_EXTERN_FUNC(sub_820ADE58);  // matrix4x3_transform_point
PPC_EXTERN_FUNC(sub_820C1A90);  // vector3d_to_angles: two angles from a vector
PPC_EXTERN_FUNC(sub_820D1468);  // arc_cosine_clamped: arc cosine of a value held in [-1, 1]
PPC_EXTERN_FUNC(sub_820FE330);  // havok_body_get_object: a physics body's object
PPC_EXTERN_FUNC(sub_820F07D0);  // matrix4x3_from_forward_and_up
PPC_EXTERN_FUNC(sub_820F9610);  // log: logarithm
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
    constexpr uint32_t kRealZero = 0x8202251C;  // 0.0
    constexpr uint32_t kRealOne = 0x820221FC;  // 1.0
    constexpr uint32_t kRealFive = 0x82024264;  // 5.0
    constexpr uint32_t kMinusOne = 0x82032938;  // -1.0
    constexpr uint32_t kLeastSpin = 0x8202490C;  // 0.0001
    constexpr uint32_t kMutedGain = 0x8202B10C;  // 0.15
    constexpr uint32_t kQuietGain = 0x8203385C;  // 0.2
    constexpr uint32_t kRandomScale = 0x82000B34;  // 1 / 65535
    constexpr uint32_t kHeatWrap = 0x82000C88;  // 1.875
    constexpr uint32_t kZeroVector = 0x8203AA90;  // (0, 0, 0)
    constexpr uint32_t kMovieState = 0x83142940;  // lists of what the menu shows
    constexpr uint32_t kSoundMuted = 0x83142B34;  // whether the copy can be used

    constexpr uint32_t kDefaultLight = 0x82744270;  // how bright usually
    constexpr uint32_t kLightReady = 0x8319B01C;  // whether these two are worked out
    constexpr uint32_t kLightScale = 0x8319B018;  // a factor, worked out the first time
    constexpr uint32_t kLightLogScale = 0x8319B014;  // a factor, worked out the first time
    constexpr uint32_t kLightScaleSource = 0x820587F8;  // 2.642699
    constexpr uint32_t kLightLogSource = 0x82001258;  // 2.0

    double LoadDouble(const StoreOverlay& memory, uint32_t address)
    {
        // 8 bytes, the highest one first
        uint64_t bits = uint64_t(memory.Load32(address)) << 32 | memory.Load32(address + 4);
        double value;
        std::memcpy(&value, &bits, sizeof(value));
        return value;
    }

    uint32_t ObjectData(const StoreOverlay& memory, const PPCContext& ctx, uint32_t object)
    {
        // The object's header has 16 bytes, and at +12 the address of its data
        return memory.Load32(memory.Load32(objects::TlsSlot(ctx, tls::kObjects) + 68) + ((object << 4) & 0x000FFFF0) + 12);
    }
    // Copies a vector: x, y and z
    void CopyWords(StoreOverlay& memory, uint32_t to, uint32_t from)
    {
        for (uint32_t i = 0; i < 12; i += 4)
            memory.Store32(to + i, memory.Load32(from + i));
    }
    // Copies a result from the buffer to where the caller wants it. It has to be read from the game's memory
    // itself, not through the overlay
    void CopyOut(StoreOverlay& memory, uint32_t to, uint32_t buffer)
    {
        for (uint32_t i = 0; i < 12; i += 4)
            memory.Store32(to + i, objects::Load32(buffer + i));
    }
}

// Prepares how a projectile turns around itself: the axis, and sine and cosine of the angle for each tick, so that
// they needn't be worked out each time.
//   In:  r3 projectile {+132 how it turns, +352 bit 0: it does, +452 axis, +464 sine, +468 cosine}
//   Out: r3 is what the original leaves there
// (name unconfirmed)
H3_REPLACE_STORES(82342640, projectile_set_spin, {
    if (ppc::FlushModeOn())
        return std::nullopt;
    StoreOverlay memory(stores);
    auto real = [&](uint32_t address) { return double(memory.LoadFloat(address)); };
    uint32_t data = ObjectData(memory, ctx, ctx.r3.u32);
    Store64(memory, ctx.r1.u32 - 32, ctx.f31.u64);
    uint32_t axis = PushFrame(memory, ctx, 30, 128) + 80;
    // Its direction is the axis, its length how fast it turns
    double speed;
    {
        GuestFrame buffer(ctx, base, 16);
        // The function below makes the vector 1 long and tells how long it was
        for (uint32_t i = 0; i < 12; i += 4)
            h3::GuestRef<uint32_t>(buffer.Address(i)) = memory.Load32(data + 132 + i);
        Call(ctx, base, sub_8209B308, buffer.Address(0));
        speed = ctx.f1.f64;
        CopyOut(memory, axis, buffer.Address(0));
    }
    if (std::isnan(speed))
        return std::nullopt;
    uint32_t flags = memory.Load32(data + 352);
    // It doesn't turn: sine 0, cosine 1
    if (!(speed > real(kLeastSpin)))
    {
        memory.Store32(data + 352, flags & ~1u);
        memory.Store32(data + 464, SingleBits(real(kRealZero)));
        memory.Store32(data + 468, SingleBits(real(kRealOne)));
        return axis;
    }
    // Seconds per tick times how fast
    double angle = Single(real(objects::TlsSlot(ctx, tls::kGameTimeGlobals) + 8) * speed);
    // Note that this is worked out now
    memory.Store32(data + 352, flags | 1);
    CopyWords(memory, data + 452, axis);
    // The sine and the cosine of the angle: they are needed for turning
    ctx.f1.f64 = angle;
    Call(ctx, base, sub_82081358);
    memory.Store32(data + 464, SingleBits(ctx.f1.f64));
    ctx.f1.f64 = angle;
    Call(ctx, base, sub_82081428);
    memory.Store32(data + 468, SingleBits(ctx.f1.f64));
    return axis;
})

// Lets the barrels of a weapon (of a turret, for example) turn, and speeds them up while it fires.
//   In:  r3 weapon; r4 which barrel; 52 bytes each from +436 {+28 how fast, +32 how far around, 0 to 1}
//   Out: r3 is what the last function left
// (name unconfirmed)
H3_REPLACE_STORES(8234A1D8, weapon_barrel_spin_update, {
    if (ppc::FlushModeOn())
        return std::nullopt;
    StoreOverlay memory(stores);
    auto real = [&](uint32_t address) { return double(memory.LoadFloat(address)); };
    uint32_t weapon = ctx.r3.u32, slot = ctx.r4.u32;
    PushFrame(memory, ctx, 27, 128);
    uint32_t data = ObjectData(memory, ctx, weapon), definition = objects::RawTagAddress(memory.Load32(data));
    // It hasn't got that many
    if (int32_t(memory.Load32(definition + 1116)) <= int32_t(slot))
        return weapon;
    uint32_t state = data + slot * 52 + 436, entry = memory.Load32(definition + 1120) + slot * 308;
    // Is it in use, and how far is it ready?
    uint32_t firing = Call(ctx, base, sub_82100748, weapon, slot) & 0xFF;
    uint32_t holder = memory.Load8(data + 353) != 0 ? memory.Load32(data + 364) : kNone;
    uint32_t result = Call(ctx, base, sub_820D83C0, holder, weapon);
    double one = real(kRealOne), part = ctx.f1.f64, tick = real(objects::TlsSlot(ctx, tls::kGameTimeGlobals) + 8);
    // This kind knows only "yes" and "no"
    if (((memory.Load32(definition + 428) >> 27) & 1) != 0)
        part = firing != 0 ? one : real(kRealZero);
    // A part of a turn for each second; after a whole one it begins again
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
    // Speeding up when it is ready, slowing down when not: a mix of both
    double rate = Single(real(entry + 92) * part);
    rate = Single(Single(one - part) * real(entry + 288) + rate);
    double heat = Single(rate * tick + real(state + 28));
    if (std::isnan(heat))
        return std::nullopt;
    memory.Store32(state + 28, SingleBits(heat));
    memory.Store32(state + 28, SingleBits(heat > one ? one : heat));
    return result;
})

// Tells a small creature's body how it wants to move: copies what the AI has decided.
//   In:  r3 creature {+368 kind, +374 where the AI's record is, +376 where to put it}
//   Out: r3 is what the original leaves there
// (name unconfirmed)
H3_REPLACE_STORES(825267D8, creature_impulse_record_set, {
    StoreOverlay memory(stores);
    uint32_t frame = PushFrame(memory, ctx, 28, 176), record = frame + 80, data = ObjectData(memory, ctx, ctx.r3.u32);
    if (memory.Load32(data + 368) != 0)
        return ctx.r3.u32;
    // Where its AI record is
    uint32_t block = data + uint32_t(int32_t(int16_t(memory.Load16(data + 374))));
    if (block == 0)
        return ctx.r3.u32;
    // movement_order_initialize's frame; the fields it sets that stay: +0, +4.
    // What a function that is called here leaves on the stack
    memory.Store32(frame - 8, 0x82526828);
    Store64(memory, frame - 16, block);
    memory.Store32(frame - 96, frame);
    // With a new animation? The usual one is standing ("idle") in the way for fights ("combat")
    bool timed = memory.Load8(block + 164) != 0;
    memory.Store32(record + 0, timed ? memory.Load32(block + 172) : names::kCombat);
    memory.Store32(record + 4, timed ? memory.Load32(block + 168) : names::kIdle);
    memory.Store32(record + 8, (memory.Load8(block + 87) != 0 ? 0x100000u : 0) | (timed ? 0x10000u : 0));
    // Where it wants to go and to look
    CopyWords(memory, record + 12, block + 152);
    CopyWords(memory, record + 24, block + 128);
    CopyWords(memory, record + 36, block + 140);
    if (timed)
        memory.Store8(block + 164, 0);
    if (!cseries::Memcpy(memory, frame, uint64_t(data) + 376, record, 48))
        return std::nullopt;
    return data + 376;
})

// Gives a random speed and direction within limits: for an empty shell that flies out of a weapon, for example.
//   In:  r3 limits {+36 and +44 angles from-to, +52 speed from-to}; r4 where to put it
//   Out: r3 is what the original leaves there
// (name unconfirmed)
H3_REPLACE_STORES(821F9AA0, cone_random_velocity, {
    if (ppc::FlushModeOn())
        return std::nullopt;
    StoreOverlay memory(stores);
    auto real = [&](uint32_t address) { return double(memory.LoadFloat(address)); };
    uint32_t ranges = ctx.r3.u32, out = ctx.r4.u32;
    Store64(memory, ctx.r1.u32 - 24, ctx.f31.u64);
    uint32_t frame = PushFrame(memory, ctx, 31, 128);
    // The game's random step. The upper half is the number, 0 to 65535; make it 0 to 1, then between the limits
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
    // It doesn't fly: nothing to work out
    if (speed == real(kRealZero))
    {
        CopyWords(memory, out, kZeroVector);
        return ranges;
    }
    // Two angles by chance: how far to the side and how far up. The original draws them in this order
    double second = roll(ranges + 44, frame + 80), first = roll(ranges + 36, frame + 88);
    memory.Store32(frame + 84, SingleBits(second));
    memory.Store32(frame + 80, SingleBits(first));
    GuestFrame buffer(ctx, base, 32);
    h3::GuestRef<uint32_t>(buffer.Address(0)) = SingleBits(first);
    h3::GuestRef<uint32_t>(buffer.Address(4)) = SingleBits(second);
    // From two angles to a direction; times the speed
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

// Makes a kind of sound quieter while a video plays, or silent when all sound is off, and back again after it.
//   In:  r3 kind of sound
//   Out: r3 is what the last function left
// (name unconfirmed)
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
    // This kind stays as it is
    if ((memory.Load16(result + 10) & 1) != 0)
        return result;
    uint32_t state = objects::TlsSlot(ctx, 552) + index * 68;
    result = Call(ctx, base, sub_8208DBD0, kMovieState, 4u, 0x10081u);
    // Not in the main menu: there videos play in the background
    bool menu = memory.Load32(objects::TlsSlot(ctx, tls::kGameGlobals) + 16) == 3;
    // 1 silent, 2 quiet, 0 as usual
    uint32_t wanted = memory.Load8(kSoundMuted) != 0 ? 1 : result != 0 && !menu ? 2 : 0;
    // It is like that already
    if (memory.Load32(state + 64) == wanted)
        return result;
    memory.Store32(state + 64, wanted);
    // Not at once: over one second, or five
    memory.Store32(state + 48, FloatRegisterBits(memory.Load32(wanted != 2 && menu ? kRealFive : kRealOne)));
    // In decibels, as sound is measured
    ctx.f1.f64 = double(memory.LoadFloat(wanted == 1 ? kMutedGain : wanted == 2 ? kQuietGain : kRealOne));
    result = Call(ctx, base, sub_820F9528);
    memory.Store32(state + 8, result);
    return result;
})

// Finds the controller of the player who looks through something (or holds it), once.
//   In:  r3 object; r4 1 when it isn't found yet; r5 where to put which controller, or 0
//   Out: r3 is what the last function left
// (name unconfirmed)
H3_REPLACE_STORES(822008F0, player_controller_claim, {
    StoreOverlay memory(stores);
    uint32_t handle = ctx.r3.u32, flag = ctx.r4.u32, out = ctx.r5.u32, result = handle;
    PushFrame(memory, ctx, 26, 144);
    if (out != 0)
        memory.Store32(out, kNone);
    if (memory.Load8(flag) != 1)
        return result;
    uint32_t mapping = objects::TlsSlot(ctx, tls::kPlayerMappingGlobals), states = objects::TlsSlot(ctx, 268);
    // Four can play on one console. This one has to be in use and to see through its own eyes
    for (uint32_t i = 0; i < 4; i++)
    {
        uint32_t player = memory.Load32(mapping + 200 + i * 4);
        if (memory.Load32(mapping + 184 + i * 4) == kNone ||
            (objects::ShiftBit(memory.Load32(states + i * 12 + 1412)) & 3) == 0 || player == kNone)
            continue;
        // Does one hang on the other, whichever way round?
        result = Call(ctx, base, sub_820FD350, player, handle);
        if ((result & 0xFF) == 0)
            result = Call(ctx, base, sub_820FD350, handle, player);
        if ((result & 0xFF) == 0)
            continue;
        if (out != 0)
            memory.Store32(out, i);
        // Found: don't search again
        memory.Store8(flag, 0);
        break;
    }
    return result;
})

// Picks a random picture for a decal out of those its bitmap has.
//   In:  r3 {+4 which part of the definition, +8 decal system, +52 to +64 where to put place and size of the
//        picture}
//   Out: r3 as it came
// (name unconfirmed)
H3_REPLACE_STORES(822308C8, decal_sprite_randomize, {
    if (ppc::FlushModeOn())
        return std::nullopt;
    StoreOverlay memory(stores);
    auto real = [&](uint32_t address) { return double(memory.LoadFloat(address)); };
    uint32_t particle = ctx.r3.u32;
    uint32_t element = memory.Load32(objects::TlsSlot(ctx, 436) + 68) + (memory.Load32(particle + 8) & 0xFFFF) * 80;
    uint32_t definition = objects::RawTagAddress(memory.Load32(element + 4));
    uint32_t part = memory.Load32(definition + 24) + memory.Load32(particle + 4) * 116;
    // This one always uses the whole bitmap
    if (((memory.Load32(part + 4) >> 2) & 1) == 0)
        return particle;
    uint32_t material = memory.Load32(part + 52);
    int32_t slot = int16_t(memory.Load16(material + 118));
    if (slot == -1)
        return particle;
    uint32_t index = memory.Load32(memory.Load32(material + 20) + uint32_t(slot * 24) + 12);
    if (index == kNone)
        return particle;
    // A bitmap can hold several sequences of small pictures
    uint32_t bitmap = objects::RawTagAddress(index), list = int32_t(memory.Load32(bitmap + 32)) > 0 ? 32 : 84;
    uint32_t count = memory.Load32(bitmap + list);
    if (int32_t(count) <= 0)
        return particle;
    // The game's random step. The upper half is the number, 0 to 65535: times how many there are, divided by 65536
    auto pick = [&](uint32_t of) {
        uint32_t seed = memory.Load32(h3::hooks::LocalRandomSeedAddress()) * 0x0019660Du + 0x3C6EF35Fu;
        memory.Store32(h3::hooks::LocalRandomSeedAddress(), seed);
        return uint32_t(int32_t(int16_t(uint16_t(((seed >> 16) * uint32_t(int32_t(int16_t(uint16_t(of))))) >> 16))));
    };
    uint32_t sequence = pick(count) * 64 + memory.Load32(bitmap + list + 4);
    if (sequence == 0)
        return particle;
    uint32_t sprite = pick(memory.Load32(sequence + 52)) * 32 + memory.Load32(sequence + 56);
    // Its corner; then its size: right less left, bottom less top
    memory.Store32(particle + 52, FloatRegisterBits(memory.Load32(sprite + 8)));
    memory.Store32(particle + 56, FloatRegisterBits(memory.Load32(sprite + 16)));
    double width = Single(real(sprite + 12) - real(sprite + 8)), height = Single(real(sprite + 20) - real(sprite + 16));
    if (std::isnan(width) || std::isnan(height))
        return std::nullopt;
    memory.Store32(particle + 60, SingleBits(width));
    memory.Store32(particle + 64, SingleBits(height));
    return particle;
})

// Turns the matrix of a character that climbs on a wall or a ceiling (a flood form), so that "up" is away from the surface.
//   In:  r3 biped {+1218 what it stands on, +1324 the direction away from the surface}; r4 matrix (13 numbers)
//   Out: r3 is what the original leaves there
// (name unconfirmed)
H3_REPLACE_STORES(8236F448, motor_climb_turn_matrix_back, {
    if (ppc::FlushModeOn())
        return std::nullopt;
    StoreOverlay memory(stores);
    auto real = [&](uint32_t address) { return double(memory.LoadFloat(address)); };
    uint32_t matrix = ctx.r4.u32, sp = ctx.r1.u32, data = ObjectData(memory, ctx, ctx.r3.u32), normal = data + 1324;
    // The original leaves its registers on the stack; so do we
    Store64(memory, sp - 56, ctx.f29.u64);
    Store64(memory, sp - 48, ctx.f30.u64);
    Store64(memory, sp - 40, ctx.f31.u64);
    uint32_t vector = PushFrame(memory, ctx, 29, 160) + 80;
    // It has no body, or isn't on a surface
    if (memory.Load32(data + 160) == kNone || memory.Load8(data + 1218) != 1)
        return ctx.r3.u32;
    struct Vector
    {
        double x, y, z;
    };
    auto load = [&](uint32_t from) { return Vector{ real(from), real(from + 4), real(from + 8) }; };
    // The cross product gives a direction that is at right angles to two others
    auto cross = [](const Vector& a, const Vector& b) {
        return Vector{ Single(a.y * b.z - Single(a.z * b.y)), Single(a.z * b.x - Single(a.x * b.z)),
            Single(a.x * b.y - Single(a.y * b.x)) };
    };
    GuestFrame buffer(ctx, base, 80);
    uint32_t work = buffer.Address(0), copy = buffer.Address(16);
    // Make a direction 1 long. The function that does it works on a buffer of ours
    auto normalize = [&](const Vector& v) {
        h3::GuestRef<uint32_t>(work) = SingleBits(v.x);
        h3::GuestRef<uint32_t>(work + 4) = SingleBits(v.y);
        h3::GuestRef<uint32_t>(work + 8) = SingleBits(v.z);
        Call(ctx, base, sub_8209B308, work);
        return Vector{ double(objects::LoadFloat(work)), double(objects::LoadFloat(work + 4)), double(objects::LoadFloat(work + 8)) };
    };
    double height = real(objects::RawTagAddress(memory.Load32(data)) + 920), zero = real(kRealZero);
    // The new "up", and the old "forward"
    Vector up = load(normal), forward = load(matrix + 4);
    // At right angles to both: to the side
    Vector side = normalize(cross(up, forward));
    if (std::isnan(ctx.f1.f64) || std::isnan(height))
        return std::nullopt;
    // Both point the same way: use where the body looks instead
    if (ctx.f1.f64 == zero)
    {
        Vector along = load(data + 96);
        side = { Single(forward.z * along.y - Single(forward.y * along.z)), Single(forward.x * along.z - Single(along.x * forward.z)),
            Single(along.x * forward.y - Single(forward.x * along.y)) };
    }
    // From "side" and "up" to a new "forward" that lies on the surface
    Vector turned{ Single(up.z * side.y - Single(up.y * side.z)), Single(up.x * side.z - Single(up.z * side.x)),
        Single(up.y * side.x - Single(up.x * side.y)) };
    normalize(turned);
    CopyOut(memory, vector, work);
    // Work on a copy of the matrix
    for (uint32_t i = 0; i < 52; i += 4)
        h3::GuestRef<uint32_t>(copy + i) = memory.Load32(matrix + i);
    uint32_t result = Call(ctx, base, sub_820F07D0, copy, work, normal);
    // It should turn, but stay where it is
    double position[3] = { real(matrix + 40), real(matrix + 44), real(matrix + 48) };
    for (uint32_t i = 0; i < 40; i += 4)
        memory.Store32(matrix + i, objects::Load32(copy + i));
    // Its middle is one radius above the surface: move it from "above" to "away from the surface"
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

// Takes a light's colour apart into how bright it is (on a scale like the eye's) and what remains, so that both fit
// into small numbers.
//   In:  r3 where to put it {how bright, red, green, blue}; r4 which light, or NONE
//   Out: r3 as it came
// (name unconfirmed)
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
    // Until we know better, the color comes from the usual light
    uint32_t out = ctx.r3.u32, handle = ctx.r4.u32, sp = ctx.r1.u32, source = kDefaultLight;
    Store64(memory, sp - 56, ctx.f29.u64);
    Store64(memory, sp - 48, ctx.f30.u64);
    Store64(memory, sp - 40, ctx.f31.u64);
    PushFrame(memory, ctx, 29, 144);
    // Is that one in use? 508 bytes each
    if (handle != kNone)
    {
        uint32_t record = objects::TlsSlot(ctx, 592) + (handle & 0xFFFF) * 508;
        if ((memory.Load8(record) & 1) != 0)
            source = record + 4;
    }
    double zero = real(kRealZero), one = real(kRealOne);
    // Two numbers are only worked out the first time
    uint32_t ready = memory.Load32(kLightReady);
    if ((ready & 1) == 0)
    {
        ready |= 1;
        memory.Store32(kLightReady, ready);
        memory.Store32(kLightScale, SingleBits(Single(one / Single(std::sqrt(LoadDouble(memory, kLightScaleSource))))));
    }
    double scale = real(kLightScale);
    memory.Store32(out, SingleBits(zero));
    // The three colors, each times the scale
    for (uint32_t i = 0; i < 3; i++)
        memory.Store32(out + 4 + i * 4, SingleBits(Single(real(source + 12 + i * 144) * scale)));
    // The second number: it is made the first time, too
    if ((ready & 2) == 0)
    {
        memory.Store32(kLightReady, ready | 2);
        memory.Store32(kLightLogScale, SingleBits(call(sub_820F9610, LoadDouble(memory, kLightLogSource))));
    }
    // The strongest of the three counts, but never 0
    double r = real(out + 4), g = real(out + 8), b = real(out + 12), brightest = r > g ? r : g;
    if (std::isnan(r) || std::isnan(g) || std::isnan(b))
        return std::nullopt;
    brightest = brightest > b ? brightest : b;
    if (!(brightest > real(kLeastSpin)))
        brightest = real(kLeastSpin);
    // How many times brighter, on a scale where each step is a multiplication; as a part of the most, 0 to 1
    double logarithm = call(sub_820F9610, brightest), most = real(kLightLogScale), part = Single(logarithm / most);
    if (std::isnan(part))
        return std::nullopt;
    if (!(part > zero))
        part = zero;
    else if (!(Single(logarithm * Single(one / most)) < one))
        part = one;
    memory.Store32(out, SingleBits(part));
    // Take that out of the colours
    double exposure = call(sub_820B5108, -Single(part * most));
    for (uint32_t i = 4; i < 16; i += 4)
        memory.Store32(out + i, SingleBits(Single(real(out + i) * exposure)));
    return out;
})

// Turns a direction away from another one until there is a certain angle between them.
//   In:  r3 the one to keep away from; r5 the one that is turned; f1 angle
//   Out: r3 = 1, or 0 when it is far enough away already
// (name unconfirmed)
H3_REPLACE_STORES(823697D8, vector_turn_away, {
    if (ppc::FlushModeOn())
        return std::nullopt;
    StoreOverlay memory(stores);
    uint32_t sp = ctx.r1.u32, from = ctx.r3.u32, vector = ctx.r5.u32;
    double least = ppc::Abs(ctx.f1.f64);
    // The original leaves its registers on the stack; so do we
    Store64(memory, sp - 48, ctx.f29.u64);
    Store64(memory, sp - 40, ctx.f30.u64);
    Store64(memory, sp - 32, ctx.f31.u64);
    uint32_t frame = PushFrame(memory, ctx, 30, 160);
    GuestFrame buffer(ctx, base, 32);
    uint32_t direction = buffer.Address(0), axis = buffer.Address(16);
    // Copies on the stack, for the functions that are called
    for (uint32_t i = 0; i < 12; i += 4)
    {
        h3::GuestRef<uint32_t>(axis + i) = memory.Load32(from + i);
        h3::GuestRef<uint32_t>(direction + i) = memory.Load32(vector + i);
    }
    auto at = [](uint32_t address) { return double(objects::LoadFloat(address)); };
    // Make both one long, and remember how long the second one was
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
        // The cross product gives the axis: at right angles to both
        const double a[3] = { at(axis), at(axis + 4), at(axis + 8) }, b[3] = { at(direction), at(direction + 4), at(direction + 8) };
        for (uint32_t i = 0; i < 3; i++)
        {
            uint32_t j = (i + 1) % 3, k = (i + 2) % 3;
            h3::GuestRef<uint32_t>(axis + i * 4) = SingleBits(Single(a[j] * b[k] - Single(a[k] * b[j])));
        }
        Call(ctx, base, sub_8209B308, axis);
        // Turn it by what is missing
        double rest = Single(least - angle);
        // The cosine and the sine of the angle that is missing
        ctx.f1.f64 = rest;
        Call(ctx, base, sub_82081428);
        double cosine = Single(ctx.f1.f64);
        ctx.f1.f64 = rest;
        Call(ctx, base, sub_82081358);
        ctx.f1.f64 = Single(ctx.f1.f64);
        ctx.f2.f64 = cosine;
        // Turn the direction around the axis, and make it 1 long again
        Call(ctx, base, sub_8209B278, direction, axis);
        Call(ctx, base, sub_8209B308, direction);
    }
    // Hand both over to the stack, where the original leaves them
    CopyOut(memory, frame + 80, direction);
    CopyOut(memory, frame + 96, axis);
    if (!turn)
        return 0;
    for (uint32_t i = 0; i < 12; i += 4)
    {
        // As long as it was before
        double value = Single(at(direction + i) * length);
        if (std::isnan(value))
            return std::nullopt;
        memory.Store32(vector + i, SingleBits(value));
    }
    return 1;
})

// Notes what the game is short of, so that it can throw away old objects.
//   In:  r3 where to put it: 1 memory for objects, 2 places in the list, 4 too many weapons lie around, 8 it is
//        urgent; r4 which of the first three to look at
//   Out: r3 as it came
// (name unconfirmed)
H3_REPLACE_STORES(82363B90, object_budget_flags_get, {
    StoreOverlay memory(stores);
    uint32_t out = ctx.r3.u32, wanted = ctx.r4.u32, array = objects::TlsSlot(ctx, tls::kObjects);
    PushFrame(memory, ctx, 32, 96);
    int32_t count = int32_t(Call(ctx, base, sub_82112C68, out));
    // There are places for 2048 objects
    int32_t free = int32_t(memory.Load32(array + 32) - memory.Load32(array + 56));
    int32_t active = int32_t(memory.Load32(objects::TlsSlot(ctx, tls::kObjectGlobals) + 4));
    // One bit for each reason to clean up. The first three only count when the caller asks for them, the last always
    uint32_t flags = 0;
    flags |= (wanted & 1) != 0 && count < int32_t(memory.Load32(0x8279DC30)) ? 1 : 0;
    flags |= (wanted & 2) != 0 && free < 204 ? 2 : 0;
    flags |= (wanted & 4) != 0 && active > 115 ? 4 : 0;
    flags |= count < int32_t(memory.Load32(0x8279DC28)) || free < 51 ? 8 : 0;
    memory.Store32(out, flags);
    return out;
})

// Gives a point of a flight of the camera, as the level's builder has made it.
//   In:  r3 the level's camera points; r4 which one; r5 position, r6 forward, r7 up: where to put them, or 0
//   Out: r3 is what the last function left
// (name unconfirmed)
H3_REPLACE_STORES(821D1F20, camera_point_get, {
    if (ppc::FlushModeOn())
        return std::nullopt;
    StoreOverlay memory(stores);
    uint32_t result = ctx.r3.u32, index = ctx.r4.u32, frame = PushFrame(memory, ctx, 19, 288);
    const uint32_t outs[3] = { ctx.r5.u32, ctx.r6.u32, ctx.r7.u32 };
    if (ctx.r4.s32 < 0 || ctx.r4.s32 >= int16_t(memory.Load16(result + 252)))
        return result;
    // 84 bytes each: position, forward and up
    uint32_t entry = result + index * 84 + 304, words[3][3];
    for (uint32_t v = 0; v < 3; v++)
        for (uint32_t i = 0; i < 3; i++)
            words[v][i] = memory.Load32(entry + 16 + v * 12 + i * 4);
    // This one is meant as seen from an object: does that exist?
    if ((memory.Load8(entry) & 1) != 0 && memory.Load8(entry + 58) != 255)
    {
        result = Call(ctx, base, sub_82320050, entry + 52);
        if (result != kNone)
        {
            uint32_t object = result, data = ObjectData(memory, ctx, object);
            // Its first bone says where it is
            uint32_t node = data + uint32_t(int32_t(int16_t(memory.Load16(data + 316))));
            GuestFrame buffer(ctx, base, 96);
            uint32_t origin = buffer.Address(0), moved = buffer.Address(16), matrix = buffer.Address(32);
            Call(ctx, base, sub_8209A080, object, origin);
            CopyOut(memory, frame + 96, origin);
            if (!cseries::Memcpy(memory, frame, uint64_t(ctx.r1.u64 & 0xFFFFFFFF00000000ull) | (frame + 112), node, 52))
                return std::nullopt;
            // Where the point is, as the bone sees it; turn that into the world
            CopyWords(memory, frame + 152, kZeroVector);
            for (uint32_t i = 0; i < 52; i += 4)
                h3::GuestRef<uint32_t>(matrix + i) = memory.Load32(frame + 112 + i);
            Call(ctx, base, sub_820ADE58, matrix, entry + 16, moved);
            for (uint32_t i = 0; i < 3; i++)
            {
                // The object's position less the point, turned with the object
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
    // Hand out those that the caller wants
    for (uint32_t v = 0; v < 3; v++)
        for (uint32_t i = 0; i < 3 && outs[v] != 0; i++)
            memory.Store32(outs[v] + i * 4, words[v][i]);
    return result;
})

// Lets a direction turn towards another one, but only by so much. For cameras.
//   In:  r3 where it should look; r4 where it looks; r5 two angles, or 0; r7 where to put the result; r8 which way
//        round it turns (1 or -1), or 0; f1 the most it may turn
//   Out: r3 is what the original leaves there
// (name unconfirmed)
H3_REPLACE_STORES(82136F08, direction_limit_turn, {
    ppc::FlushModeOff flushModeOff(ctx);
    constexpr uint32_t kNearPole = 0x82000D70, kHalfCircle = 0x827614E0, kCircle = 0x827614DC;
    constexpr uint32_t kSideHalfCircle = 0x827C1BF0, kSideCircle = 0x827C1BEC, kSideMargin = 0x82000974;
    StoreOverlay memory(stores);
    auto real = [&](uint32_t address) { return double(memory.LoadFloat(address)); };
    auto at = [](uint32_t address) { return double(objects::LoadFloat(address)); };
    uint32_t sp = ctx.r1.u32, wanted = ctx.r3.u32, from = ctx.r4.u32, pole = ctx.r5.u32, out = ctx.r7.u32, sideAt = ctx.r8.u32;
    double most = ctx.f1.f64;
    // The original leaves its registers on the stack; so do we
    Store64(memory, sp - 56, ctx.f30.u64);
    Store64(memory, sp - 48, ctx.f31.u64);
    uint32_t frame = PushFrame(memory, ctx, 28, 176), words[3];
    for (uint32_t i = 0; i < 3; i++)
        words[i] = memory.Load32(wanted + i * 4);
    GuestFrame buffer(ctx, base, 48);
    // Turn both into two angles: around, and up or down
    Call(ctx, base, sub_820C1A90, buffer.Address(8), wanted);
    Call(ctx, base, sub_820C1A90, buffer.Address(0), from);
    uint32_t result = frame + 80;
    double start[2] = { at(buffer.Address(0)), at(buffer.Address(4)) }, end[2] = { at(buffer.Address(8)), at(buffer.Address(12)) };
    // Nearly straight up "around" says nothing any more: then take these angles
    if (pole != 0)
    {
        uint32_t vector = buffer.Address(16);
        Call(ctx, base, sub_820995C8, vector, pole);
        result = frame + 96;
        // How much do they point the same way? That is the dot product
        double dot = Single(real(from + 4) * at(vector + 4));
        dot = Single(real(from + 8) * at(vector + 8) + dot);
        dot = Single(real(from) * at(vector) + dot);
        ctx.f1.f64 = LoadDouble(memory, kNearPole);
        Call(ctx, base, sub_82081428, result);
        if (std::isnan(dot))
            return std::nullopt;
        // So near that the angle can't be trusted
        if (dot > Single(ctx.f1.f64))
        {
            start[0] = real(pole);
            start[1] = real(pole + 4);
        }
    }
    // How far to turn. More than half a circle: the other way round is shorter
    double yaw = Single(end[0] - start[0]), pitch = Single(end[1] - start[1]), half = real(kHalfCircle), circle = real(kCircle);
    if (std::isnan(yaw) || std::isnan(pitch) || std::isnan(most))
        return std::nullopt;
    if (!(yaw < half))
        yaw = Single(yaw - circle);
    if (!(yaw > -half))
        yaw = Single(yaw + circle);
    double turn = yaw;
    // At almost exactly half a circle it could change its mind each time: keep on the same way
    if (sideAt != 0)
    {
        double side = real(sideAt), zero = real(kRealZero);
        if (std::isnan(side))
            return std::nullopt;
        if (ppc::Abs(yaw) > Single(real(kSideHalfCircle) - real(kSideMargin)))
        {
            // It went the one way before: go that way again, also if it is a bit longer
            if (side > zero && yaw < zero)
                turn = Single(yaw + real(kSideCircle));
            else if (side < zero && yaw > zero)
                turn = Single(yaw - real(kSideCircle));
        }
        // Remember which way it is now
        memory.Store32(sideAt, memory.Load32(turn > zero ? kRealOne : kMinusOne));
    }
    for (uint32_t i = 0; i < 3; i++)
        memory.Store32(out + i * 4, words[i]);
    // By Pythagoras
    double length = Single(std::sqrt(Single(pitch * pitch + Single(turn * turn))));
    // It is near enough: go there at once
    if (!(length > most))
        return result;
    // Only a part of the way
    double part = Single(most / length);
    h3::GuestRef<uint32_t>(buffer.Address(8)) = SingleBits(Single(part * turn + start[0]));
    h3::GuestRef<uint32_t>(buffer.Address(12)) = SingleBits(Single(part * pitch + start[1]));
    Call(ctx, base, sub_820995C8, buffer.Address(32), buffer.Address(8));
    CopyOut(memory, out, buffer.Address(32));
    return out;
})

// Works out how a flying character is turned that lies against a surface: its up goes to the direction of that surface.
//   In:  r3 what it remembers {.., +12 and +13 for how many ticks it has touched something}; r4 where to put forward; r5 where
//        to put up; r6 the character's movement in this tick {.., +180 the direction of the surface, .., +260 its forward now,
//        +272 its up now}
//   Out: r3 is what the original leaves there
// (name unconfirmed)
H3_REPLACE_STORES(822DF170, flying_character_get_axes_on_surface, {
    ppc::FlushModeOff flushModeOff(ctx);
    StoreOverlay memory(stores);
    auto real = [&](uint32_t address) { return double(memory.LoadFloat(address)); };
    uint32_t sp = ctx.r1.u32, sizes = ctx.r3.u32, forward = ctx.r4.u32, up = ctx.r5.u32, contact = ctx.r6.u32;
    Store64(memory, sp - 56, ctx.f30.u64);
    Store64(memory, sp - 48, ctx.f31.u64);
    uint32_t frame = PushFrame(memory, ctx, 28, 160);
    // Nothing to correct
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
    // The cosine of the angle between the two axes, kept between -1 and 1
    double dot = Single(b[0] * a[0] + Single(b[2] * a[2] + Single(b[1] * a[1])));
    if (std::isnan(dot))
        return std::nullopt;
    dot = !(dot > least) ? least : dot < one ? dot : one;
    // They point the same way
    if (ppc::Abs(Single(dot - one)) < real(kLeastSpin))
        return sizes;
    // The arc cosine: from the dot product to the angle
    ctx.f1.f64 = dot;
    uint32_t result = Call(ctx, base, sub_820D1468, sizes);
    double angle = ctx.f1.f64;
    if (std::isnan(angle))
        return std::nullopt;
    if (angle == zero)
        return result;
    GuestFrame buffer(ctx, base, 48);
    // The cross product gives the axis around which to turn: at right angles to both
    uint32_t axis = buffer.Address(0);
    h3::GuestRef<uint32_t>(axis) = SingleBits(Single(a[2] * b[1] - Single(a[1] * b[2])));
    h3::GuestRef<uint32_t>(axis + 4) = SingleBits(Single(a[0] * b[2] - Single(b[0] * a[2])));
    h3::GuestRef<uint32_t>(axis + 8) = SingleBits(Single(b[0] * a[1] - Single(a[0] * b[1])));
    Call(ctx, base, sub_8209B308, axis);
    // Make the axis 1 long
    double length = ctx.f1.f64;
    CopyOut(memory, frame + 80, axis);
    if (std::isnan(length))
        return std::nullopt;
    // They point exactly the opposite way: there is no axis
    if (length == zero)
        return frame + 80;
    // Turn both by that angle
    const uint32_t outs[2] = { up, forward }, sources[2] = { contact + 272, contact + 260 };
    for (uint32_t v = 0; v < 2; v++)
    {
        uint32_t vector = buffer.Address(16 + v * 16);
        // Copy the direction to the stack, and turn it there
        for (uint32_t i = 0; i < 12; i += 4)
            h3::GuestRef<uint32_t>(vector + i) = memory.Load32(sources[v] + i);
        // The turning needs the cosine and the sine of the angle
        ctx.f1.f64 = angle;
        Call(ctx, base, sub_82081428);
        double cosine = Single(ctx.f1.f64);
        ctx.f1.f64 = angle;
        Call(ctx, base, sub_82081358);
        ctx.f1.f64 = Single(ctx.f1.f64);
        ctx.f2.f64 = cosine;
        Call(ctx, base, sub_8209B278, vector, axis);
        // Make it one long again: turning loses a little
        Call(ctx, base, sub_8209B308, vector);
        if (std::isnan(ctx.f1.f64))
            return std::nullopt;
    }
    // Now give both results
    for (uint32_t v = 0; v < 2; v++)
        CopyOut(memory, outs[v], buffer.Address(16 + v * 16));
    return forward;
})

// Notes a hit while the physics library looks for what a line meets: only the nearest one counts.
//   In:  r3 collector {+4 how far, +8 result, +12 and +16 objects to leave out, +20 found}; r4 shape that was hit; r5
//        hit {+0 direction away from the surface, +16 how far along the line, 0 to 1}
//   Out: r3 is what the last function left
// (name unconfirmed)
H3_REPLACE_STORES(8225BBD0, physics_cast_hit_add, {
    ppc::FlushModeOff flushModeOff(ctx);
    constexpr uint32_t kBodyObjects = 0x828C425C;  // the physics bodies, 144 bytes each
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
    // There is a nearer one
    if (!(fraction < real(record + 24)))
        return result;
    // A shape can be part of another: go up to the outermost
    for (uint32_t next; (next = memory.Load32(top + 12)) != 0; top = next)
        if (++steps > 0x1000)
            return std::nullopt;
    if (memory.Load8(top + 24) != 1)
        return result;
    // From the shape to its body
    uint32_t body = top + uint32_t(int32_t(int8_t(memory.Load8(top + 16)))), without = memory.Load32(collector + 12);
    if (body == 0)
        return result;
    // Is it one of the objects to leave out?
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
    // Against the line's direction: only the front of a surface counts
    double dot = Single(real(record + 16) * real(hit + 4));
    dot = Single(real(record + 20) * real(hit + 8) + dot);
    dot = Single(real(hit) * real(record + 12) + dot);
    if (std::isnan(dot))
        return std::nullopt;
    if (!(dot < real(kRealZero)))
        return result;
    result = Call(ctx, base, sub_820FE330, body);
    // Note it. There was a hit: at which part of the way, and which way the surface looks
    memory.Store8(collector + 20, 1);
    memory.Store32(record + 24, SingleBits(fraction));
    for (uint32_t i = 0; i < 3; i++)
        memory.Store32(record + 28 + i * 4, normal[i]);
    memory.Store32(record + 40, 0);
    memory.Store32(record + 44, kNone);
    memory.Store32(collector + 4, SingleBits(fraction));
    // Which object does the physics body belong to?
    if (result != kNone)
        memory.Store32(record + 44,
            memory.Load32(memory.Load32(memory.Load32(kBodyObjects) + 68) + (result & 0xFFFF) * 144 + 8));
    // Which part of the shape, for the one kind that has parts
    uint32_t kind = memory.Load32(shape);
    if (memory.Load32(kind + 12) == 30)
        memory.Store32(record + 40, memory.Load8(kind + 30));
    return result;
})
