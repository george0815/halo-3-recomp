// Per-tick simulation writers (docs/ROADMAP.md 6.4 simulation; addresses
// 820A-8229): the controllers' activity flag, a color kept in range, a listener's sound gains, an AI impulse check, a
// sound's playing state and a player's control record, decompiled as
// H3_REPLACE_STORES (replace.h). The callees that are called
// (guest_call.h) store nothing but their own stack in their whole call
// tree; memcpy is cseries/guest_memcpy.h. Frames are recorded
// (cseries/call_frame.h). Float natives decline when the host is in flush
// mode and on NaN inputs. Reads that follow a store go through a
// StoreOverlay. Names are guesses ("name unconfirmed").

#include "cseries/call_frame.h"
#include "cseries/data_array.h"
#include "cseries/guest_memcpy.h"
#include "cseries/ppc_float.h"
#include "cseries/store_overlay.h"
#include "game/game_state_layout.h"
#include "guest_call.h"
#include "objects/object_reads.h"
#include "replace.h"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <optional>

PPC_EXTERN_FUNC(sub_82129E48);  // the gain for a controller and point
PPC_EXTERN_FUNC(sub_820FC278);  // the next controller in use
PPC_EXTERN_FUNC(sub_820AF9F0);
PPC_EXTERN_FUNC(sub_820C8F30);
PPC_EXTERN_FUNC(sub_820F8B88);  // sound_get_maximum_distance
PPC_EXTERN_FUNC(sub_820F8C08);  // sound_get_dont_play_distance
PPC_EXTERN_FUNC(sub_820F8C88);  // sound_find_nearest_listener

namespace
{
    namespace objects = h3::native::objects;
    namespace cseries = h3::native::cseries;
    namespace ppc = h3::native::cseries::ppc;
    namespace tls = h3::native::game::tls;
    using h3::native::Call;
    using cseries::PushFrame;
    using cseries::StoreOverlay;
    using objects::Single;
    using objects::SingleBits;

    constexpr uint32_t kNone = 0xFFFFFFFF;
    constexpr uint32_t kDataOffset = 68;  // data array: the elements

    constexpr uint32_t kInputGlobals = 0x828087A8;  // lis -32127 (0x82810000) - 30808
    constexpr uint32_t kIdleGlobals = 0x82809E78;   // - 24968
    constexpr uint32_t kSoundArray = 0x827E3650;    // lis -32130 (0x827E0000) + 13904
    constexpr uint32_t kCountedArray = 0x827E364C;  // + 13900
    // lis -32254 (0x82020000) + 9500: 0.0; - 800 1.0, - 12 0.8, + 820 10.0.
    // lis -32256 (0x82000000) + 2796.
    constexpr uint32_t kRealZero = 0x8202251C;
    constexpr uint32_t kRealOne = 0x820221FC;
    constexpr uint32_t kRealFourFifths = 0x82022510;
    constexpr uint32_t kRealTen = 0x82022850;
    constexpr uint32_t kLeastChannel = 0x82000AEC;
    // lis -32141 (0x82730000) - 11432 + 984 (an AI behavior record) / -
    // 8268; lis -32119 (0x82890000) + 32360; lis -31978 (0x83160000) - 1100.
    constexpr uint32_t kBehaviorRecord = 0x8272D730;
    constexpr uint32_t kNoBehavior = 0x8272DFB4;
    constexpr uint32_t kBehaviorMask = 0x82897E68;
    constexpr uint32_t kBehaviorFlags = 0x8315FBB4;

    uint32_t ObjectData(const StoreOverlay& memory, const PPCContext& ctx, uint32_t object)
    {
        return memory.Load32(memory.Load32(objects::TlsSlot(ctx, tls::kObjects) + kDataOffset) + ((object << 4) & 0x000FFFF0) + 12);
    }
}

// players_activity_flag_update(r3 32 records (4328 bytes)) -> r3 as it
// came: the flag 0x82809E7C (only while byte +953 is set) = whether a
// record in use (word +2728, byte +4132) has bytes +4134 and +4135, or,
// while the input globals' byte +4860 is set, +4134 and +4244 (name
// unconfirmed).
H3_REPLACE_STORES(82126758, players_activity_flag_update, {
    bool first = false, second = false;
    for (uint32_t i = 0; i < 32; i++)
    {
        uint32_t record = ctx.r3.u32 + i * 4328;
        if (objects::Load32(record + 2728) == 0 || objects::Load8(record + 4132) == 0 || objects::Load8(record + 4134) == 0)
            continue;
        first |= objects::Load8(record + 4135) != 0;
        second |= objects::Load8(record + 4244) != 0;
    }
    if (objects::Load8(kIdleGlobals + 953) != 0)
        stores.Store32(kIdleGlobals + 4, first || (second && objects::Load8(kInputGlobals + 4860) != 0) ? 1 : 0);
    return ctx.r3.u32;
})

// color_argb_set_clamped(r3 record, r4 argb, r5 bool as is) -> r3: +28 =
// the color; unless r5, a color whose channels are all above [0x82000AEC]
// is scaled so the smallest becomes that; then every channel is kept in
// [0, 1]. Worked on at -16 (name unconfirmed).
H3_REPLACE_STORES(822902F8, color_argb_set_clamped, {
    if (ppc::FlushModeOn())
        return std::nullopt;
    StoreOverlay memory(stores);
    uint32_t local = ctx.r1.u32 - 16, to = ctx.r3.u32 + 28;
    auto real = [&](uint32_t address) { return double(memory.LoadFloat(address)); };
    for (uint32_t i = 0; i < 16; i += 4)
        memory.Store32(local + i, memory.Load32(ctx.r4.u32 + i));
    double channels[4];
    for (uint32_t i = 0; i < 4; i++)
        if (std::isnan(channels[i] = real(local + i * 4)))
            return std::nullopt;
    double least = real(kLeastChannel), zero = real(kRealZero), one = real(kRealOne);
    if (channels[1] > least && channels[2] > least && channels[3] > least && (ctx.r5.u32 & 0xFF) == 0)
    {
        double smallest = std::min({ channels[1], channels[2], channels[3] });
        double scale = Single(least / (smallest < one ? smallest : one));
        for (uint32_t i = 1; i < 4; i++)
        {
            channels[i] = Single(scale * channels[i]);
            memory.Store32(local + i * 4, SingleBits(channels[i]));
        }
    }
    bool inside = std::all_of(std::begin(channels), std::end(channels), [&](double v) { return v >= zero && v <= one; });
    for (uint32_t i = 0; i < 4 && !inside; i++)
        if (!(channels[i] > zero) || channels[i] >= one)
            memory.Store32(local + i * 4, SingleBits(channels[i] > zero ? one : zero));
    for (uint32_t i = 0; i < 16; i += 4)
        memory.Store32(to + i, memory.Load32(local + i));
    return ctx.r3.u32;
})

// sound_listener_gains_set(r3 state, r4 source, r5 byte on) -> r3 as it
// came, or NONE after the controllers: a state with a sound (+4) whose
// byte +2 bit 1 differs: for a source of kind 1 (byte +3 high half) each
// controller in use (TLS 216 +184) gets its real +12 + 4 x i =
// sub_82129E48(i, source +12); else the four are 0. Then the bit = r5's
// bit 0 (name unconfirmed).
H3_REPLACE_STORES(82129D58, sound_listener_gains_set, {
    StoreOverlay memory(stores);
    uint32_t state = ctx.r3.u32, source = ctx.r4.u32, on = ctx.r5.u32 & 0xFF, result = state;
    PushFrame(memory, ctx, 28, 128);
    if (memory.Load32(state + 4) == kNone || ((memory.Load8(state + 2) >> 1) & 1u) == on)
        return state;
    if ((memory.Load8(source + 3) & 0xF0) != 16)
        for (uint32_t i = 12; i < 28; i += 4)
            memory.Store32(state + i, 0);
    else
    {
        uint32_t mapping = objects::TlsSlot(ctx, tls::kPlayerMappingGlobals) + 184, controller = 0;
        while (controller < 4 && memory.Load32(mapping + controller * 4) == kNone)
            controller++;
        for (uint32_t steps = 0; controller < 4; steps++)
        {
            if (steps == 4)
                return std::nullopt;
            Call(ctx, base, sub_82129E48, controller, source + 12);
            memory.Store32(state + 12 + controller * 4, SingleBits(ctx.f1.f64));
            controller = Call(ctx, base, sub_820FC278, controller);
            result = controller;
        }
    }
    memory.Store8(state + 2, uint8_t((memory.Load8(state + 2) & ~2) | ((on << 1) & 2)));
    return result;
})

// actor_prop_engage_impulse_check(r3 actor, r4 out) -> 82 or NONE: the
// actor's prop reference (+1196) has a TLS 360 element whose reals +180 /
// +184 are at least 0.8 and the engage property +8 (sub_820C8F30, above
// 0.0), behavior record 984 allows it (its +8 set, +4 & the mask, bit 18
// of 0x8315FBBC), and the prop has no +68 or is nearer than 10.0: out +40 =
// the reference, u16 +44 = 36, byte +36 = 1 (name unconfirmed).
H3_REPLACE_STORES(820C9010, actor_prop_engage_impulse_check, {
    StoreOverlay memory(stores);
    auto real = [&](uint32_t address) { return double(memory.LoadFloat(address)); };
    uint32_t index = ctx.r3.u32, out = ctx.r4.u32;
    PushFrame(memory, ctx, 26, 144);
    uint32_t actor = memory.Load32(objects::TlsSlot(ctx, tls::kActors) + kDataOffset) + (index & 0xFFFF) * 2700;
    uint32_t handle = memory.Load32(actor + 1196);
    if (handle == kNone)
        return kNone;
    uint32_t reference = memory.Load32(objects::TlsSlot(ctx, tls::kPropReferences) + kDataOffset) + (handle & 0xFFFF) * 60;
    uint32_t target = Call(ctx, base, sub_820AF9F0, reference), entry = memory.Load32(reference + 20);
    if (entry == kNone)
        return kNone;
    uint32_t element = memory.Load32(objects::TlsSlot(ctx, 360) + kDataOffset) + ((entry << 8) & 0x00FFFF00);
    if (element == 0 || element + 116 == 0)
        return kNone;
    uint32_t properties = Call(ctx, base, sub_820C8F30, index);
    if (properties == 0)
        return kNone;
    double least = real(properties + 8);
    if (!(least > real(kRealZero)) || real(element + 184) < least || real(element + 180) < real(kRealFourFifths))
        return kNone;
    uint32_t record = memory.Load32(kBehaviorRecord), mask = memory.Load32(kBehaviorMask);
    if (memory.Load32(record + 8) == memory.Load32(kNoBehavior) || (memory.Load32(record + 4) & mask) != mask ||
        ((memory.Load32(kBehaviorFlags + 8) >> 18) & 1) == 0)
        return kNone;
    if (memory.Load32(target + 68) != kNone && !(real(reference + 52) < real(kRealTen)))
        return kNone;
    memory.Store32(out + 40, handle);
    memory.Store16(out + 44, 36);
    memory.Store8(out + 36, 1);
    return 82;
})

// sound_playing_source_get(r3 sound, r4 tag, r6 out (76 bytes)) -> bool:
// a live sound (0x827E3650, 292 bytes) that isn't held: byte +92 bit 4 is
// cleared instead (-> 0); its counted element (+96) with byte +3 bit 1 but
// not bit 0 -> 0; no listener within its own (+80, with bit 3 of u16 +16)
// or the tag's greatest distance -> 0. Out = the source at +16, its byte
// +3 high half cleared when the sound's +8 is its +4 | 0x6000 (name
// unconfirmed).
H3_REPLACE_STORES(821F8E30, sound_playing_source_get, {
    if (ppc::FlushModeOn())
        return std::nullopt;
    StoreOverlay memory(stores);
    uint32_t tag = ctx.r4.u32, out = ctx.r6.u32, frame = PushFrame(memory, ctx, 28, 128);
    uint64_t outRegister = ctx.r6.u64;
    uint32_t sound = cseries::DatumTryAndGet(memory.Load32(kSoundArray), ctx.r3.u32);
    if (sound == 0)
        return 0;
    uint8_t held = memory.Load8(sound + 92);
    if ((held & 0x10) != 0)
    {
        memory.Store8(sound + 92, held & 0xEF);
        return 0;
    }
    uint32_t counted = memory.Load32(sound + 96);
    if (counted != kNone)
    {
        uint8_t flags = memory.Load8(memory.Load32(memory.Load32(kCountedArray) + kDataOffset) + (counted & 0xFFFF) * 28 + 3);
        if ((flags & 3) == 2)
            return 0;
    }
    uint32_t source = sound + 16;
    double greatest;
    if (((memory.Load16(source) >> 3) & 1) != 0)
        greatest = double(memory.LoadFloat(source + 64));
    else
    {
        Call(ctx, base, sub_820F8B88, tag);
        greatest = ctx.f1.f64;
    }
    Call(ctx, base, sub_820F8C08, tag);
    ctx.f2.f64 = greatest;
    ctx.r6.u64 = 0;
    if (Call(ctx, base, sub_820F8C88, source) == kNone)
        return 0;
    if ((out & 3) != 0 || !cseries::Memcpy(memory, frame, outRegister, source, 76))
        return std::nullopt;
    if (memory.Load32(sound + 8) == (memory.Load32(sound + 4) | 0x6000))
        memory.Store32(out, memory.Load32(out) & 0xFFFFFF0F);  // byte +3 &= 0x0F
    return 1;
})

// player_control_record_push(r3 player, r4 control (116 bytes)) -> the
// record's +164, or r3 as it came without a record (TLS 216 +116, TLS 212,
// 532 bytes): +280 = the last control (+164), +164 = the new one. A free
// unit (u16 +582 NONE) asked for another s8 +56 than its +606 -> byte
// +479 up, +478 = two seconds of ticks. A new action (u16 +64 /
// +68) restarts u16 +396.. +408; kinds 1, 3, 4, 5 and 8 count flag 0x8 of
// u16 +52 in +404, kind 1 flag 0x80 in +406 (name unconfirmed).
H3_REPLACE_STORES(820A8508, player_control_record_push, {
    StoreOverlay memory(stores);
    uint32_t control = ctx.r4.u32, player = ctx.r3.u32 & 0xFFFF, frame = PushFrame(memory, ctx, 27, 128);
    uint32_t index = memory.Load32(objects::TlsSlot(ctx, tls::kPlayerMappingGlobals) + (player + 29) * 4);
    if (index == kNone)
        return ctx.r3.u32;
    uint32_t record = objects::TlsSlot(ctx, 212) + index * 532;
    if (!cseries::Memcpy(memory, frame, uint64_t(record) + 280, record + 164, 116) ||
        !cseries::Memcpy(memory, frame, uint64_t(record) + 164, control, 116))
        return std::nullopt;
    uint32_t unit = memory.Load32(memory.Load32(objects::TlsSlot(ctx, tls::kPlayers) + kDataOffset) + player * 880 + 40);
    if (unit != kNone)
    {
        uint32_t data = ObjectData(memory, ctx, unit);
        int8_t wanted = int8_t(memory.Load8(control + 56));
        if (memory.Load16(data + 582) == 0xFFFF && wanted != -1 && wanted != int8_t(memory.Load8(data + 606)))
        {
            memory.Store8(record + 479, uint8_t(memory.Load8(record + 479) + 1));
            memory.Store8(record + 478, uint8_t(memory.Load16(objects::TlsSlot(ctx, tls::kGameTimeGlobals) + 4) * 2));
        }
    }
    uint16_t kind = memory.Load16(control + 64);
    if (kind != memory.Load16(record + 396) || memory.Load32(control + 68) != memory.Load32(record + 400))
    {
        memory.Store16(record + 396, kind);
        memory.Store32(record + 400, memory.Load32(control + 68));
        memory.Store16(record + 404, 0);
        memory.Store16(record + 406, 0);
        memory.Store16(record + 408, memory.Load8(control + 66));
    }
    kind = memory.Load16(record + 396);
    uint16_t flags = memory.Load16(control + 52);
    if ((kind == 1 || kind == 3 || kind == 4 || kind == 5 || kind == 8) && (flags & 8) != 0)
        memory.Store16(record + 404, uint16_t(memory.Load16(record + 404) + 1));
    if (kind == 1 && (flags & 0x80) != 0)
        memory.Store16(record + 406, uint16_t(memory.Load16(record + 406) + 1));
    return record + 164;
})
