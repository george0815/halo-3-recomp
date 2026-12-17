// What objects hold, carry and sound like, where users are, copies of small
// records (docs/ROADMAP.md 6.3 readers and 6.4; addresses 820D-8255).
// Decompiled with H3_REPLACE_INT / _FLOAT (replace.h); those with stores as
// H3_REPLACE_STORES. Callees are called (guest_call.h), their outputs in a
// GuestFrame. Names are guesses ("name unconfirmed").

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
#include <cstring>
#include <optional>

PPC_EXTERN_FUNC(sub_8209A2C8);  // a unit's weapon by hand
PPC_EXTERN_FUNC(sub_8209B308);  // vector3d_normalize
PPC_EXTERN_FUNC(sub_820A1CB8);  // a unit's riders: the iterator
PPC_EXTERN_FUNC(sub_820A1D78);  // and its next
PPC_EXTERN_FUNC(sub_820AC230);  // a zone's test of a point
PPC_EXTERN_FUNC(sub_820AC748);  // object_try_and_get
PPC_EXTERN_FUNC(sub_820ADE58);  // matrix4x3_transform_point
PPC_EXTERN_FUNC(sub_820B4630);
PPC_EXTERN_FUNC(sub_820DE6A0);
PPC_EXTERN_FUNC(sub_820E66F8);  // object_velocity_clip
PPC_EXTERN_FUNC(sub_8228EFF0);  // object_has_animation
PPC_EXTERN_FUNC(sub_82350F90);  // vehicle_steered_by_player
PPC_EXTERN_FUNC(sub_823512D0);

namespace
{
    namespace objects = h3::native::objects;
    namespace ppc = h3::native::cseries::ppc;
    namespace tls = h3::native::game::tls;
    using h3::native::Call;
    using h3::native::GuestFrame;
    using h3::native::cseries::PushFrame;
    using h3::native::cseries::StoreOverlay;
    using objects::Load16;
    using objects::Load32;
    using objects::Load8;
    using objects::Single;

    constexpr uint32_t kNone = 0xFFFFFFFF;

    double Real(uint32_t address) { return double(objects::LoadFloat(address)); }
    int32_t Short(uint32_t address) { return int16_t(Load16(address)); }
    int32_t Byte(uint32_t address) { return int8_t(Load8(address)); }
    uint32_t Header(const PPCContext& ctx, uint32_t object)
    {
        return Load32(objects::TlsSlot(ctx, tls::kObjects) + 68) + ((object << 4) & 0x000FFFF0);
    }
    uint32_t Data(const PPCContext& ctx, uint32_t object) { return Load32(Header(ctx, object) + 12); }

    constexpr uint32_t kUnitKinds = 4099;
    constexpr uint32_t kScenario = 0x827CFF08;

    double LoadDouble(uint32_t address)
    {
        uint64_t bits = uint64_t(Load32(address)) << 32 | Load32(address + 4);
        double value;
        std::memcpy(&value, &bits, sizeof(value));
        return value;
    }
}

// node_masks_and(r3 three masks, r4 mask) -> the last one: each of eight
// words &= r4's. LR, r30 / r31 and the 112-byte frame recorded.
H3_REPLACE_STORES(82307AE8, node_masks_and, {
    StoreOverlay memory(stores);
    uint32_t masks = ctx.r3.u32, mask = ctx.r4.u32;
    PushFrame(memory, ctx, 30, 112);
    for (uint32_t i = 0; i < 96; i += 4)
        memory.Store32(masks + i, memory.Load32(masks + i) & memory.Load32(mask + (i & 31)));
    return masks + 64;
})

// zone_contains_object(r3 zone, r4 object) -> bool: its point (+32).
H3_REPLACE_INT(820E0E18, zone_contains_object, {
    uint32_t zone = ctx.r3.u32, object = ctx.r4.u32;
    return object != kNone && (Call(ctx, base, sub_820AC230, zone, Data(ctx, object) + 32) & 0xFF) != 0 ? 1u : 0u;
})

// biped_jump_velocity_apply(r3 biped, r5 what) -> bool: 1, when its state
// (s16 +358) allows it (byte +28): the velocity (+96) clipped along +400.
// LR and the 96-byte frame recorded.
H3_REPLACE_STORES(82382128, biped_jump_velocity_apply, {
    ppc::FlushModeOff flushModeOff(ctx);
    StoreOverlay memory(stores);
    uint32_t biped = ctx.r3.u32, data = Data(ctx, biped);
    bool wanted = ctx.r5.u32 == 1;
    PushFrame(memory, ctx, 32, 96);
    if (!wanted || Load8(data + uint32_t(Short(data + 358)) + 28) == 0)
        return 0;
    GuestFrame buffer(ctx, base, 32);
    uint32_t vector = buffer.Address(0);
    for (uint32_t i = 0; i < 12; i += 4)
        h3::GuestRef<uint32_t>(vector + i) = Load32(data + 400 + i);
    Call(ctx, base, sub_8209B308, vector);
    Call(ctx, base, sub_820E66F8, biped, data + 96, vector);
    for (uint32_t i = 0; i < 12; i += 4)
        memory.Store32(data + 96 + i, Load32(vector + i));
    return 1;
})

// definition_entry_copy(r3 record, r4 index, r5 out 40 bytes) -> bool: of
// its definition's (+268) list (+20, count +16). LR and the 96-byte frame
// recorded.
H3_REPLACE_STORES(824A1420, definition_entry_copy, {
    StoreOverlay memory(stores);
    uint32_t tag = Load32(ctx.r3.u32 + 268), out = ctx.r5.u32;
    int32_t index = ctx.r4.s32;
    PushFrame(memory, ctx, 32, 96);
    uint32_t definition = tag != kNone ? objects::RawTagAddress(tag) : 0;
    if (definition == 0 || index < 0 || index >= int32_t(Load32(definition + 16)))
        return 0;
    for (uint32_t i = 0; i < 40; i += 4)
        memory.Store32(out + i, Load32(Load32(definition + 20) + uint32_t(index) * 40 + i));
    return 1;
})

// particle_emitter_follow(r3 emitter) -> bool: whether its object (+24, for
// byte +2 == 1) is there; then its place (+12): +32 in the node's (s16 +28)
// space. LR and the 96-byte frame recorded.
H3_REPLACE_STORES(8223D658, particle_emitter_follow, {
    ppc::FlushModeOff flushModeOff(ctx);
    StoreOverlay memory(stores);
    uint32_t emitter = ctx.r3.u32, object = Load32(emitter + 24);
    PushFrame(memory, ctx, 32, 96);
    if (Load8(emitter + 2) != 1)
        return 1;
    if (Call(ctx, base, sub_820AC748, object, kNone) == 0)
        return 0;
    uint32_t data = Data(ctx, object), node = data + uint32_t(Short(data + 316) + Short(emitter + 28) * 52);
    GuestFrame buffer(ctx, base, 16);
    Call(ctx, base, sub_820ADE58, node, emitter + 32, buffer.Address(0));
    for (uint32_t i = 0; i < 12; i += 4)
        memory.Store32(emitter + 12 + i, Load32(buffer.Address(i)));
    return 1;
})

// unit_get_weapon_in_use(r3 unit) -> for the gunner (+668) of a unit (+16)
// that one's weapon, else its own current one (byte +602), or NONE.
H3_REPLACE_INT(82347268, unit_get_weapon_in_use, {
    uint32_t unit = ctx.r3.u32, data = Data(ctx, unit), vehicle = Load32(data + 16);
    if (vehicle != kNone)
    {
        uint32_t other = Data(ctx, vehicle);
        if ((objects::ShiftBit(uint32_t(Byte(other + 154))) & kUnitKinds) != 0 && Load32(other + 668) == unit)
            if (uint32_t weapon = Call(ctx, base, sub_8209A2C8, vehicle, 0u); weapon != kNone)
                return weapon;
    }
    int32_t slot = Byte(data + 602);
    return slot == -1 ? kNone : Load32(data + uint32_t(slot + 152) * 4);
})

// weapon_is_unavailable(r3 weapon) -> bool: not while sub_823512D0 says so;
// empty (u16 +570 and +574 0) with a magazine that holds rounds and no
// player at it: no, else yes.
H3_REPLACE_INT(8234ACB0, weapon_is_unavailable, {
    uint32_t weapon = ctx.r3.u32, data = Data(ctx, weapon), definition = objects::RawTagAddress(Load32(data));
    if ((Call(ctx, base, sub_823512D0, weapon) & 0xFF) != 0)
        return 0;
    if (int32_t(Load32(definition + 1092)) <= 0 || Short(Load32(definition + 1096) + 10) <= 0 || Load16(data + 574) != 0
        || Load16(data + 570) != 0)
        return 1;
    return (Call(ctx, base, sub_82350F90, weapon) & 0xFF) != 0 ? 1u : 0u;
})

// actor_can_play_mode(r3 actor, r4 mode) -> bool: its unit has the
// animation; for mode 51 not with flag 4 of sub_820B4630's record.
H3_REPLACE_INT(82517238, actor_can_play_mode, {
    uint32_t actor = ctx.r3.u32, mode = ctx.r4.u32;
    uint32_t unit = Load32(Load32(objects::TlsSlot(ctx, tls::kActors) + 68) + (actor & 0xFFFF) * 2700 + 20);
    if (unit == kNone)
        return 0;
    uint32_t data = Data(ctx, unit);
    uint32_t result = Call(ctx, base, sub_8228EFF0, data + uint32_t(Short(data + 336)), mode, 226u, 226u, 12u, 0u);
    if ((result & 0xFF) == 0 || mode != 51)
        return result;
    uint32_t record = Call(ctx, base, sub_820B4630, actor);
    return record != 0 && (Load32(record) & 4) != 0 ? 0u : result;
})

// looping_sound_find(r3 source) -> its element of 0x827E364C's (28 bytes:
// +4), or NONE, also while sound is off (three bytes of 0x827D1F10).
H3_REPLACE_INT(821F7968, looping_sound_find, {
    uint32_t globals = Load32(0x827D1F10), array = Load32(0x827E364C), handle = kNone;
    if (Load8(globals + 152) == 0 || Load8(globals + 153) == 0 || Load8(globals + 154) == 0 || ctx.r3.u32 == kNone)
        return kNone;
    while ((handle = h3::native::cseries::DataNextHandle(array, handle)) != kNone)
        if (Load32(Load32(array + 68) + (handle & 0xFFFF) * 28 + 4) == ctx.r3.u32)
            break;
    return handle;
})

// object_region_is_destroyed(r3 object, r4 region, r5 permutation) -> the
// bit in u16 +238 of the (20 bytes, +248, count +244: s16 +16, +18) entry
// with them.
H3_REPLACE_INT(8233C698, object_region_is_destroyed, {
    uint32_t object = ctx.r3.u32, region = ctx.r4.u32, permutation = ctx.r5.u32;
    uint32_t damage = Call(ctx, base, sub_820DE6A0, object);
    for (int32_t i = 0; damage != 0 && i < int32_t(Load32(damage + 244)); i++)
    {
        uint32_t entry = Load32(damage + 248) + uint32_t(i) * 20 + 16;
        if (uint32_t(Short(entry + 2)) == permutation && uint32_t(Short(entry)) == region)
            return (Load16(Data(ctx, object) + 238) & objects::ShiftBit(uint32_t(i))) != 0 ? 1u : 0u;
    }
    return 0;
})

// vehicle_is_manned(r3 actor) -> bool: in combat (s16 +770 at least 3), or
// its vehicle (+904) has a player (+380) aboard.
H3_REPLACE_INT(8253DC98, vehicle_is_manned, {
    uint32_t actor = Load32(objects::TlsSlot(ctx, tls::kActors) + 68) + (ctx.r3.u32 & 0xFFFF) * 2700;
    if (Short(actor + 770) >= 3)
        return 1;
    GuestFrame buffer(ctx, base, 48);
    uint32_t iterator = buffer.Address(0);
    Call(ctx, base, sub_820A1CB8, iterator, Load32(actor + 904));
    for (uint32_t steps = 0; (Call(ctx, base, sub_820A1D78, iterator) & 0xFF) != 0; steps++)
    {
        if (steps > 256)
            return std::nullopt;
        if (Load32(Data(ctx, Load32(iterator + 16)) + 380) != kNone)
            return 1;
    }
    return 0;
})

// animation_blend_seconds_get(r3, r4 bools, r5 from, r6 to mode, f1 least)
// -> f1: a short time into modes 32, 33 and 712 unless either bool, none
// among 12 and 21 to 24; at least f1.
H3_REPLACE_FLOAT(82362740, animation_blend_seconds_get, {
    auto between = [](uint32_t mode) { return mode >= 21 && mode <= 24; };
    uint32_t from = ctx.r5.u32, to = ctx.r6.u32, seconds = 0x8202AEE0;  // lis -32253 - 20768
    if ((to == 32 || to == 33 || to == 712) && (ctx.r4.u32 & 0xFF) == 0 && (ctx.r3.u32 & 0xFF) == 0)
        seconds = 0x82058684;  // lis -32250 - 31100
    if ((from == 12 && between(to)) || (between(from) && (between(to) || to == 12)))
        seconds = 0x8202AEE0;
    return Real(seconds) > ctx.f1.f64 ? objects::LoadFloat(seconds) : float(ctx.f1.f64);
})

// cluster_has_weather(r3 {s8 bsp, u8 cluster}) -> bool: flag 1 of the
// definition its (220 bytes) entry s16 +32 names, for a bsp in use.
H3_REPLACE_INT(820FBA48, cluster_has_weather, {
    int32_t bsp = Byte(ctx.r3.u32);
    if (bsp < 0 || bsp > 15 || (Load32(0x828A1ECC) >> bsp & 1) == 0)
        return 0;
    uint32_t structure = objects::RawTagAddress(Load32(Load32(Load32(kScenario) + 24) + uint32_t(bsp) * 108 + 12));
    int32_t index = Short(Load32(structure + 184) + Load8(ctx.r3.u32 + 1) * 220 + 32);
    if (index == -1 || index >= int32_t(Load32(structure + 276)))
        return 0;
    uint32_t tag = Load32(Load32(structure + 280) + uint32_t(index * 116) + 44);
    return tag != kNone ? Load32(objects::RawTagAddress(tag)) & 1 : 0u;
})

// noise_strength_at(r4 point, r5 noise) -> f1: 1.0 up close (5.0, or less
// with byte +37), 0.0 past its range (+24), between by its loudness (s16
// +16) over the distance, in whole steps. The step (sp - 16) recorded.
H3_REPLACE_STORES_FLOAT(82554710, noise_strength_at, {
    ppc::FlushModeOff flushModeOff(ctx);
    uint32_t point = ctx.r4.u32, noise = ctx.r5.u32;
    double near = Real(Load8(noise + 37) != 0 ? 0x82022BBC : 0x82024264);  // lis -32254 + 11196 / + 16996
    double x = Single(Real(noise + 4) - Real(point)), y = Single(Real(noise + 8) - Real(point + 4));
    double z = Single(Real(noise + 12) - Real(point + 8));
    double distance = Single(std::sqrt(Single(y * y + Single(x * x + Single(z * z)))));
    if (distance < near)
        return 1.0f;
    if (!(distance < Real(noise + 24)))
        return 0.0f;
    double strength = double(Short(noise + 16)) * LoadDouble(0x82058738) / distance;  // lis -32250 - 30920
    int32_t steps = int16_t(uint16_t(objects::TruncateToInt32(strength)));
    stores.Store64(ctx.r1.u32 - 16, uint64_t(int64_t(steps)));
    return float(steps > 1 ? 1.0 : double(steps));
})

// sound_channel_find(r3 sound, r4 class, r5 s8 or NONE, r6 s16 track) -> of
// the ring (192 bytes, next +116) from the track's (36 bytes) +148 the
// first of the class (+12) and byte +164, or NONE. r31 (sp - 8) recorded.
H3_REPLACE_STORES(821F8620, sound_channel_find, {
    uint32_t sound = Load32(Load32(0x827E3650) + 68) + (ctx.r3.u32 & 0xFFFF) * 292;
    uint32_t first = Load32(sound + uint32_t(int32_t(int16_t(uint16_t(ctx.r6.u32))) * 36) + 148), channel = first;
    stores.Store64(ctx.r1.u32 - 8, ctx.r31.u64);
    for (uint32_t steps = 0; channel != kNone; steps++)
    {
        uint32_t element = Load32(Load32(0x827D1F0C) + 68) + (channel & 0xFFFF) * 192;
        if (steps > 0x4000)
            return std::nullopt;
        if (Load32(element + 12) == ctx.r4.u32 && (ctx.r5.u32 == kNone || uint32_t(Byte(element + 164)) == ctx.r5.u32))
            return channel;
        channel = Load32(element + 116);
        if (channel == first)
            return kNone;
    }
    return kNone;
})

// any_user_is_within(r3 point, f1 distance) -> bool: the camera (TLS 716,
// 968 bytes each, +272) of a user with a player.
H3_REPLACE_INT(820F67E8, any_user_is_within, {
    ppc::FlushModeOff flushModeOff(ctx);
    uint32_t point = ctx.r3.u32, users = objects::TlsSlot(ctx, 216), cameras = objects::TlsSlot(ctx, 716);
    double most = Single(ctx.f1.f64 * ctx.f1.f64);
    for (uint32_t i = 0; i < 4; i++)
    {
        if (Load32(users + 184 + i * 4) == kNone)
            continue;
        uint32_t camera = cameras + i * 968 + 272;
        double x = Single(Real(camera) - Real(point)), y = Single(Real(camera + 4) - Real(point + 4));
        double z = Single(Real(camera + 8) - Real(point + 8));
        if (Single(y * y + Single(x * x + Single(z * z))) < most)
            return 1;
    }
    return 0;
})
