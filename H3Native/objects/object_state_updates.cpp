// Functions whose callees store to the game's state: aiming and turning
// channels, stances, heaps, object lists, random velocities (docs/ROADMAP.md 6.4; addresses 8209-8257). Plain H3_REPLACE_INT /
// _FLOAT (replace.h) that store directly, in the original's order: the
// replay compares every byte (missed_stores.h). Once a body has stored it
// mustn't fall back. Names are guesses ("name unconfirmed").

#include "cseries/data_array.h"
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

PPC_EXTERN_FUNC(sub_82081358);
PPC_EXTERN_FUNC(sub_82081428);
PPC_EXTERN_FUNC(sub_82081FF0);
PPC_EXTERN_FUNC(sub_82085528);
PPC_EXTERN_FUNC(sub_82098818);
PPC_EXTERN_FUNC(sub_8209B278);
PPC_EXTERN_FUNC(sub_8209B308);
PPC_EXTERN_FUNC(sub_820A8988);
PPC_EXTERN_FUNC(sub_820ADD38);
PPC_EXTERN_FUNC(sub_820B6668);
PPC_EXTERN_FUNC(sub_820C1A90);
PPC_EXTERN_FUNC(sub_820D9470);
PPC_EXTERN_FUNC(sub_820DB528);
PPC_EXTERN_FUNC(sub_820DBB78);
PPC_EXTERN_FUNC(sub_820DBCA0);
PPC_EXTERN_FUNC(sub_820E20F8);
PPC_EXTERN_FUNC(sub_820E2220);
PPC_EXTERN_FUNC(sub_820E6368);
PPC_EXTERN_FUNC(sub_820ED108);
PPC_EXTERN_FUNC(sub_820ED968);
PPC_EXTERN_FUNC(sub_820EDA90);
PPC_EXTERN_FUNC(sub_820EDAF8);
PPC_EXTERN_FUNC(sub_820EDC40);
PPC_EXTERN_FUNC(sub_820EDD58);
PPC_EXTERN_FUNC(sub_820FE1F0);
PPC_EXTERN_FUNC(sub_8210FCB0);
PPC_EXTERN_FUNC(sub_821194D8);
PPC_EXTERN_FUNC(sub_8211E1F8);
PPC_EXTERN_FUNC(sub_821274C8);
PPC_EXTERN_FUNC(sub_8212C528);
PPC_EXTERN_FUNC(sub_821677A0);
PPC_EXTERN_FUNC(sub_8219D0C8);
PPC_EXTERN_FUNC(sub_821DEE60);
PPC_EXTERN_FUNC(sub_821FB1F0);
PPC_EXTERN_FUNC(sub_82200CF8);
PPC_EXTERN_FUNC(sub_82234E78);
PPC_EXTERN_FUNC(sub_82234FB0);
PPC_EXTERN_FUNC(sub_822861E8);
PPC_EXTERN_FUNC(sub_82286430);
PPC_EXTERN_FUNC(sub_822A5F40);
PPC_EXTERN_FUNC(sub_822A6000);
PPC_EXTERN_FUNC(sub_822FC408);
PPC_EXTERN_FUNC(sub_822FD070);
PPC_EXTERN_FUNC(sub_8232A6B0);
PPC_EXTERN_FUNC(sub_82360C08);
PPC_EXTERN_FUNC(sub_82461308);
PPC_EXTERN_FUNC(sub_824FF018);
PPC_EXTERN_FUNC(sub_82504C30);
PPC_EXTERN_FUNC(sub_8250B430);
PPC_EXTERN_FUNC(sub_8250B6E8);
PPC_EXTERN_FUNC(sub_82518ED8);
PPC_EXTERN_FUNC(sub_82562330);
PPC_EXTERN_FUNC(sub_82234F10);
PPC_EXTERN_FUNC(sub_822FA988);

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


    constexpr uint32_t kZero = 0x8202251C;  // lis -32254 + 9500

    // An element of the data array at Load32(global), `size` bytes each.
    uint32_t Element(uint32_t array, uint32_t handle, uint32_t size)
    {
        return Load32(array + 68) + (handle & 0xFFFF) * size;
    }

    uint32_t TlsElement(const PPCContext& ctx, uint32_t slot, uint32_t handle, uint32_t size)
    {
        return Element(objects::TlsSlot(ctx, slot), handle, size);
    }

    constexpr uint32_t kActorSize = 2700;
    constexpr uint32_t kOne = 0x820221FC;       // lis -32254 + 8700

    uint32_t ArrayElement(uint32_t array, uint32_t handle)
    {
        return Element(array, handle, Load32(array + 36));
    }

    // The squared distance of two points, summed the original's way.
    double DistanceSquared(uint32_t a, uint32_t b)
    {
        double x = Single(Real(a) - Real(b)), y = Single(Real(a + 4) - Real(b + 4)), z = Single(Real(a + 8) - Real(b + 8));
        return Single(y * y + Single(x * x + Single(z * z)));
    }

    constexpr uint32_t kScenario = 0x827CFF08;
    constexpr uint32_t kProps = 144, kPropSize = 196, kPropRefs = 104, kPropRefSize = 60;
    constexpr uint32_t kTransitionOffsets = 0x8279D458;  // lis -32134 - 11176: 300 bytes per mode
    constexpr uint32_t kTransitionBase = 0x8273DDF4;     // lis -32140 - 8716
    constexpr uint32_t kBspsInUse = 0x828A1ECC;

    void Store8(uint32_t address, uint32_t value) { h3::GuestRef<uint8_t>(address) = uint8_t(value); }
    void Store16(uint32_t address, uint32_t value) { h3::GuestRef<uint16_t>(address) = uint16_t(value); }
    void Store32(uint32_t address, uint32_t value) { h3::GuestRef<uint32_t>(address) = value; }
    void StoreFloat(uint32_t address, double value) { h3::GuestRef<float>(address) = float(value); }
    void CopyVector(uint32_t to, uint32_t from)
    {
        for (uint32_t i = 0; i < 12; i += 4)
            Store32(to + i, Load32(from + i));
    }

    // An object's animation state (s16 +336).
    uint32_t AnimationState(uint32_t data) { return data + uint32_t(Short(data + 336)); }

    // An animation channel that plays: {tag, .., s16 +10 index, .., u8 +17}.
    bool ChannelIsValid(uint32_t channel)
    {
        return Load8(channel + 17) != 0 && Load32(channel) != kNone && Load16(channel + 10) < 0x8000;
    }

    // The game's random numbers: the next seed, and 0.0 to 1.0 of it.
    uint32_t NextSeed(uint32_t seed) { return seed * 0x19660D + 0x3C6EF35F; }
    constexpr uint32_t kUnitPerHalfword = 0x82000B34;  // lis -32256 + 2868
}

// object_animation_set_flag(r3 object) -> 0: sub_820ED108 of its animation
// state, on.
H3_REPLACE_INT(8238ED38, object_animation_set_flag, {
    Call(ctx, base, sub_820ED108, AnimationState(Data(ctx, ctx.r3.u32)), 1u);
    return 0;
})

// animation_channel_set_fraction(r3 channel, f1 fraction) -> r3: its frame,
// that part of its animation's length.
H3_REPLACE_INT(822FA988, animation_channel_set_fraction, {
    uint32_t channel = ctx.r3.u32, animation = 0;
    if (Load16(channel + 10) < 0x8000)
        animation = Call(ctx, base, sub_822FC408, objects::RawTagAddress(Load32(channel)), Load32(channel + 8));
    Call(ctx, base, sub_820EDA90, animation);
    return Call(ctx, base, sub_820EDAF8, channel);
})

// actor_stop_aiming(r3 actor, r4 behavior data {u8 +46}) -> -1, or -2
// without anything to do.
H3_REPLACE_INT(825473C8, actor_stop_aiming, {
    if (Load8(ctx.r4.u32 + 46) == 0)
        return uint32_t(-2);
    ctx.f1.f64 = ctx.f2.f64 = Real(kZero);
    Call(ctx, base, sub_824FF018, Load32(TlsElement(ctx, tls::kActors, ctx.r3.u32, kActorSize) + 20), 0u);
    return kNone;
})

// biped_apply_ground_velocity(r3 biped, r4 flags or 0, r5 count, r6
// vector) -> r3: for one with a hierarchy (+160) in state 1 (u8 +1218),
// into its movement's (s16 +358) +72.
H3_REPLACE_INT(8238E860, biped_apply_ground_velocity, {
    uint32_t biped = ctx.r3.u32, flags = ctx.r4.u32, vector = ctx.r6.u32, data = Data(ctx, biped);
    if (Load32(data + 160) == kNone || Load8(data + 1218) != 1 || ctx.r5.s32 <= 0 || (flags != 0 && (Load32(flags) & 1) == 0))
        return biped;
    return Call(ctx, base, sub_8219D0C8, data + uint32_t(Short(data + 358)) + 72, vector, vector);
})

// actor_return_to_stance(r3 actor) -> -1: its wanted stance (s16 +1162)
// when it isn't the one it has (+1168), up to alertness 3 (+1178).
H3_REPLACE_INT(8250C3B0, actor_return_to_stance, {
    uint32_t actor = ctx.r3.u32, data = TlsElement(ctx, tls::kActors, actor, kActorSize);
    if (Short(data + 1178) <= 3 && Load8(data + 1164) == 0 && Short(data + 1168) != Short(data + 1162))
        Call(ctx, base, sub_8250B430, actor, Short(data + 1162), 0u, 0u, 1u);
    return kNone;
})

// sound_classes_set_gain(r3 name, r4, r6, f1) -> r3: sub_821FB1F0 for each
// of the 54 sound classes whose name has it.
H3_REPLACE_INT(821FB270, sound_classes_set_gain, {
    uint32_t wanted = ctx.r3.u32, value = ctx.r4.u32, which = ctx.r6.u32, result = wanted;
    double seconds = ctx.f1.f64;
    for (uint32_t i = 0; i < 54; i++)
    {
        uint32_t name = result = Load32(0x82745F58 + i * 4);  // lis -32140 + 24408
        if (Load8(name) == 0 || (result = Call(ctx, base, sub_82081FF0, name, wanted)) == 0)
            continue;
        ctx.f1.f64 = seconds;
        result = Call(ctx, base, sub_821FB1F0, i, value, 0u, which);
    }
    return result;
})

// effect_random_range(r3, r4 seed, r5 effect, r8, r9 scaled by +76, +80, r10
// s16 which, f1, f2 bounds) -> f1: between them, each scaled.
H3_REPLACE_FLOAT(82234F10, effect_random_range, {
    ppc::FlushModeOff flushModeOff(ctx);
    uint32_t effect = ctx.r5.u32, a = ctx.r8.u32, b = ctx.r9.u32;
    int32_t which = int16_t(uint16_t(ctx.r10.u32));
    auto scaled = [&](double value, int32_t bit) {
        uint32_t mask = objects::ShiftBit(uint32_t(int32_t(int16_t(uint16_t(bit)))));
        if ((a & mask) != 0)
            value = Single(Real(effect + 76) * value);
        return (b & mask) != 0 ? Single(Real(effect + 80) * value) : value;
    };
    double least = ctx.f1.f64, extent = scaled(Single(ctx.f2.f64 - least), which + 1);
    least = scaled(least, which);
    ctx.f1.f64 = Real(kZero);
    ctx.f2.f64 = extent;
    Call(ctx, base, sub_82234E78);
    return float(Single(ctx.f1.f64 + least));
})

// heap_allocate_after_gap(r3 heap, r4 size) -> a block put in the first gap
// between two (+52 the first, +8 the next, as offsets; +0 a block's size)
// that holds it, at the first one's end, or 0.
H3_REPLACE_INT(82286358, heap_allocate_after_gap, {
    uint32_t heap = ctx.r3.u32, size = ctx.r4.u32, next = Load32(heap + 52), guard = Load8(heap + 63) != 0 ? 16 : 0;
    uint32_t steps = 0;
    for (uint32_t block = next != 0 ? heap + next : 0; block != 0; block = next != 0 ? heap + next : 0)
    {
        if (++steps > 0x10000)
            return std::nullopt;
        next = Load32(block + 8);
        uint32_t end = Load32(block) + block - guard;  // where the free space starts
        if (next != 0 && end + size <= heap + next - guard)
            return Call(ctx, base, sub_822861E8, heap, end, size, 0u, 0u, heap + next, block);  // r8, r9: the blocks around the gap
    }
    return 0;
})

// object_lists_collect_garbage() -> NONE: object lists (TLS 460) nobody
// holds (u16 +4) and their entries (TLS 620: next +8).
H3_REPLACE_INT(820D5218, object_lists_collect_garbage, {
    uint32_t lists = objects::TlsSlot(ctx, 460), entries = objects::TlsSlot(ctx, 620), list = kNone;
    while ((list = h3::native::cseries::DataNextHandle(lists, list)) != kNone)
    {
        uint32_t element = Element(lists, list, 12);
        if (Load16(element + 4) != 0)
            continue;
        for (uint32_t entry = Load32(element + 8); entry != kNone;)
        {
            uint32_t next = Load32(ArrayElement(entries, entry) + 8);
            Call(ctx, base, sub_82085528, entries, entry);
            entry = next;
        }
        Call(ctx, base, sub_82085528, lists, list);
    }
    return kNone;
})

// animation_channel_mark_events(r3 channel, r4 out) -> r3: sub_822FD070 of
// its animation's (+20, +24 with flag 8 of u8 +91) events.
H3_REPLACE_INT(822FE450, animation_channel_mark_events, {
    uint32_t channel = ctx.r3.u32, out = ctx.r4.u32;
    if (!ChannelIsValid(channel))
        return channel;
    uint32_t animation = Load32(channel + ((Load8(channel + 91) & 8) != 0 ? 24 : 20));
    if ((animation & 0x8000) != 0)
        return channel;
    uint32_t graph = objects::RawTagAddress(Load32(channel)), result = 0;
    if (graph == 0)
        return 0;
    GuestFrame buffer(ctx, base, 16);
    uint32_t reference = buffer.Address(0);
    Store32(reference, 0);
    Store32(reference + 4, 0);
    Store16(reference + 8, 0);
    result = Call(ctx, base, sub_820E20F8, graph, animation, reference);
    if ((result & 0xFF) != 0)
        result = Call(ctx, base, sub_820E2220, reference);
    return (result & 0xFF) != 0 ? Call(ctx, base, sub_822FD070, reference, out) : result;
})

// swarm_damage_nearest(r3 swarm (TLS 292, 52 bytes), r4 point, r5 damage)
// -> whether it has any: sub_820ADD38 of its creature (+24, next in s16 +374's +12) nearest
// the point.
H3_REPLACE_INT(82526D28, swarm_damage_nearest, {
    ppc::FlushModeOff flushModeOff(ctx);
    uint32_t swarm = TlsElement(ctx, 292, ctx.r3.u32, 52), point = ctx.r4.u32, damage = ctx.r5.u32, nearest = kNone;
    double least = Real(0x82021694);  // lis -32254 + 5780
    uint32_t steps = 0;
    for (uint32_t creature = Load32(swarm + 24), next = kNone; creature != kNone; creature = next)
    {
        if (++steps > 4096)
            return std::nullopt;
        uint32_t data = Data(ctx, creature), state = Load32(data + 368) == 0 ? data + uint32_t(Short(data + 374)) : 0;
        next = state != 0 ? Load32(state + 12) : kNone;
        if (double distance = DistanceSquared(point, state + 20); distance < least)
        {
            least = distance;
            nearest = creature;
        }
    }
    if (nearest == kNone)
        return 0;
    Call(ctx, base, sub_820ADD38, Load32(swarm + 4), nearest, damage);
    return 1;
})

// bitmap_element_load(r3 bitmap tag, r4 sequence, r5 index, r6 out) -> the
// sprite or bitmap (48 bytes, +100) when sub_821677A0 has its texture, or 0.
H3_REPLACE_INT(824E6F98, bitmap_element_load, {
    uint32_t tag = ctx.r3.u32, out = ctx.r6.u32, bitmap = tag != kNone ? objects::RawTagAddress(tag) : 0;
    int32_t sequence = ctx.r4.s32, index = ctx.r5.s32;
    if (bitmap == 0 || index < 0)
        return 0;
    GuestFrame buffer(ctx, base, 32);
    auto loaded = [&](uint32_t image) { return (Call(ctx, base, sub_821677A0, tag, image, out, buffer.Address(0), 0u) & 0xFF) != 0; };
    if (int32_t sequences = int32_t(Load32(bitmap + 84)); sequences > 0)
    {
        if (sequence < 0 || sequence >= sequences
            || index >= int32_t(Load32(Load32(bitmap + 88) + uint32_t(sequence) * 64 + 52)))
            return 0;
        sequence = int16_t(sequence);
        index = int16_t(index);
        return loaded(Call(ctx, base, sub_822A5F40, tag, sequence, index)) ? Call(ctx, base, sub_822A6000, tag, sequence, index) : 0u;
    }
    if (index >= int32_t(Load32(bitmap + 96)) || !loaded(uint32_t(index)))
        return 0;
    return Load32(bitmap + 100) + uint32_t(index) * 48;
})

// biped_turn_node_matrix(r3 biped, r4 nodes' bits or 0, r5 count, r6
// matrices of 32 bytes) -> r3: the node (+13804) its animation turns by the
// angle of the state's transition, unless climbing (11).
H3_REPLACE_INT(8235FCB0, biped_turn_node_matrix, {
    uint32_t biped = ctx.r3.u32, bits = ctx.r4.u32, matrices = ctx.r6.u32, data = Data(ctx, biped);
    int32_t count = ctx.r5.s32;
    if (Load32(data + uint32_t(Short(data + 358))) == 11 || (Load32(data + 13756) >> 1 & 1) == 0)
        return biped;
    uint32_t state = AnimationState(data), wanted = Call(ctx, base, sub_82360C08, biped);
    int32_t node = int32_t(Load32(data + 13804));
    if (Load32(state + 144) != wanted || node < 0 || node >= count)
        return wanted;
    if (bits != 0 && (Load32(bits + uint32_t(node >> 5) * 4) >> (node & 31) & 1) == 0)
        return wanted;
    uint32_t mode = Load32(state + 116);
    if (mode > 2)
        return std::nullopt;
    uint32_t offset = Load32(kTransitionOffsets + mode * 300 + 20) + Load32(kTransitionBase) * 6;
    GuestFrame buffer(ctx, base, 64);
    uint32_t angle = buffer.Address(0), turn = buffer.Address(16), matrix = matrices + uint32_t(node) * 32;
    Store16(angle, Load16(state + offset + 176));
    Call(ctx, base, sub_820E6368, angle);
    Call(ctx, base, sub_8210FCB0, 0x8203AAA8u, data + 13740, 0u, turn);  // lis -32252 - 21848
    return Call(ctx, base, sub_820FE1F0, matrix, turn, matrix);
})

// actor_crouch_for_target(r3 actor) -> -1: past its style's suppression
// (+1012 over sub_82518ED8's +180), into the stance for the first target of
// kind 3 it sees (u8 +45 of the prop), by its distance (+176).
H3_REPLACE_INT(82572058, actor_crouch_for_target, {
    uint32_t actor = ctx.r3.u32, data = TlsElement(ctx, tls::kActors, actor, kActorSize);
    uint32_t style = Call(ctx, base, sub_82518ED8, Load32(data + 92));
    if (style == 0 || !(Real(data + 1012) > Real(style + 180)))
        return kNone;
    uint32_t steps = 0;
    for (uint32_t handle = Load32(data + 100); handle != kNone;)
    {
        if (++steps > 4096)
            return std::nullopt;
        uint32_t reference = TlsElement(ctx, kPropRefs, handle, kPropRefSize);
        handle = Load32(reference + 36);
        if (Load8(reference + 6) != 3 || Load8(TlsElement(ctx, kProps, Load32(reference + 12), kPropSize) + 45) == 0)
            continue;
        uint32_t near = Real(reference + 52) > Real(style + 176) ? 0 : 1;
        if ((Call(ctx, base, sub_8250B6E8, actor, 0u, near) & 0xFF) != 0)
            Call(ctx, base, sub_8250B430, actor, near, 1u, 0u, 0u);
        break;
    }
    return kNone;
})

// unit_aim_animation_update(r3 unit) -> r3: the yaw and pitch (toward +1692
// when +1688 is over 0.0) into its state's aiming channel.
H3_REPLACE_INT(820E6260, unit_aim_animation_update, {
    uint32_t unit = ctx.r3.u32, data = Data(ctx, unit), state = AnimationState(data), mode = Load32(state + 116);
    if (mode > 2)
        return std::nullopt;
    uint32_t channel = state + Load32(kTransitionOffsets + mode * 300 + 44) + (Load32(kTransitionBase + 12) + 44) * 4;
    if (!ChannelIsValid(channel))
        return unit;
    GuestFrame buffer(ctx, base, 16);
    uint32_t angles = buffer.Address(0);
    Store32(angles, Load32(0x8203AA90));  // lis -32252 - 21872
    Store32(angles + 4, Load32(0x8203AA94));
    if (Real(data + 1688) > Real(kZero))
        Call(ctx, base, sub_820C1A90, angles, data + 1692);
    ctx.f1.f64 = Real(angles);
    uint32_t result = Call(ctx, base, sub_820DBB78, channel);
    ctx.f1.f64 = Real(angles + 4);
    return Call(ctx, base, sub_820DBCA0, result);
})

// clusters_set_audible() -> r3: the clusters of the first bsp in use
// (0x829E6C60 all, 0x829E4C28 none), all again for each user with a
// location (80 bytes, 0x827D1F10: +176), with that cluster's bit.
H3_REPLACE_INT(82200358, clusters_set_audible, {
    constexpr uint32_t kAll = 0x829E6C60, kHeard = 0x829E4C28;  // lis -32098 + 27744, + 19496
    uint32_t inUse = Load32(kBspsInUse), scenario = Load32(kScenario), bsp = 0;
    if (inUse == 0)
        return std::nullopt;
    while ((inUse >> bsp & 1) == 0)
        bsp++;
    uint32_t structure = objects::RawTagAddress(Load32(Load32(scenario + 24) + bsp * 108 + 12));
    uint32_t result = Call(ctx, base, sub_82200CF8, kAll, Load32(structure + 180)), zones = Load32(0x8274B79C);
    Store32(kHeard, 0);
    for (uint32_t user = 0; user < 4; user++)
    {
        uint32_t location = Load32(0x827D1F10) + 176 + user * 80;
        if (Load8(location + 6) == 0 || Load8(location) == 255)
            continue;
        for (int32_t i = 0; i < int32_t(Load32(structure + 180)); i++)
            Store32(kAll + uint32_t(i >> 5) * 4, Load32(kAll + uint32_t(i >> 5) * 4) | 1u << (i & 31));
        result = Call(ctx, base, sub_821274C8, scenario, zones, int32_t(int8_t(Load8(location))), uint32_t(Load8(location + 1)));
        if (result != kNone)
            Store32(kHeard + uint32_t(int32_t(result) >> 5) * 4,
                Load32(kHeard + uint32_t(int32_t(result) >> 5) * 4) | 1u << (result & 31));
    }
    return result;
})

// campaign_players_update() -> r3: who is alive (sub_821DEE60) into
// sub_821194D8, and the countdown (+63524 of TLS 128, with u8 +63521) that
// then ends the level (0x82948F78).
H3_REPLACE_INT(821B99D8, campaign_players_update, {
    constexpr uint32_t kRequests = 0x82948F78;  // lis -32107 - 28808
    uint32_t game = objects::TlsSlot(ctx, 128), result = ctx.r3.u32;
    if (Load32(game + 16) != 1 || Load8(game + 20) == 4)
        return result;
    auto together = [&] { return Load32(game + 16) == 1 && (Load32(game + 340) & 1) != 0; };
    {
        GuestFrame buffer(ctx, base, 16);
        uint32_t first = buffer.Address(0), second = buffer.Address(1);
        if ((Call(ctx, base, sub_82098818) & 0xFF) != 0 && together())
            Call(ctx, base, sub_821DEE60, first, second);
        else
            Call(ctx, base, sub_821DEE60, second, first);
        result = Call(ctx, base, sub_821194D8, uint32_t(Load8(first)));
    }
    if (Load8(game + 63521) == 0)
        return result;
    if (int32_t left = int32_t(Load32(game + 63524)); left > 0)
        Store32(game + 63524, uint32_t(left - 1));
    if (Load32(game + 63524) != 0)
        return result;
    result = Call(ctx, base, sub_82098818);
    if ((result & 0xFF) == 0 && together())
    {
        Store8(kRequests + 71, 1);
        Store8(kRequests + 72, 0);
    }
    else
        Store8(kRequests + 73, 1);
    return result;
})

// camera_shake_apply(r5 view frame, f1 distance, f2 angle) -> r3: turned
// about and moved (+40) along random directions (0x820361A8), while there
// is time (TLS 204: +48).
H3_REPLACE_INT(8223EB20, camera_shake_apply, {
    ppc::FlushModeOff flushModeOff(ctx);
    constexpr uint32_t kSeed = 0x827E3648;  // lis -32130 + 13896
    uint32_t frame = ctx.r5.u32, result = ctx.r3.u32;
    double distance = ctx.f1.f64, angle = ctx.f2.f64, zero = Real(kZero);
    if (!(Real(objects::TlsSlot(ctx, 204) + 48) > zero))
        return result;
    auto direction = [] {
        uint32_t seed = NextSeed(Load32(kSeed));
        Store32(kSeed, seed);
        return 0x820361A8 + uint32_t(int32_t(int16_t(uint16_t((seed >> 16) * 1026 >> 16))) * 12);
    };
    if (angle != zero)
    {
        ctx.f1.f64 = angle;
        Call(ctx, base, sub_82081358);
        double sine = Single(ctx.f1.f64);
        ctx.f1.f64 = angle;
        Call(ctx, base, sub_82081428);
        ctx.f2.f64 = Single(ctx.f1.f64);
        ctx.f1.f64 = sine;
        GuestFrame buffer(ctx, base, 16);
        uint32_t axis = buffer.Address(0);
        CopyVector(axis, direction());
        result = Call(ctx, base, sub_8212C528, frame, axis);
    }
    if (distance != zero)
        for (uint32_t i = 0, from = direction(); i < 12; i += 4)
            StoreFloat(frame + 40 + i, Single(Real(from + i) * distance));
    return result;
})

// effect_random_velocity(r3, r4 which seed, r5 effect, r6 direction, r7 out
// direction, r8 out velocity, f1, f2 speed, f3 cone; sp +92, +100 what is
// scaled) -> r3: the direction turned by a random angle of the cone about a
// random axis, times a random speed.
H3_REPLACE_INT(82235058, effect_random_velocity, {
    ppc::FlushModeOff flushModeOff(ctx);
    uint32_t global = ctx.r4.u32, effect = ctx.r5.u32, from = ctx.r6.u32, out = ctx.r7.u32, velocity = ctx.r8.u32;
    uint32_t a = Load32(ctx.r1.u32 + 92), b = Load32(ctx.r1.u32 + 100);
    double cone = ctx.f3.f64;
    uint32_t result = Call(ctx, base, sub_82234F10, ctx.r3.u32, global, effect, from, out, a, b, 0u);
    double speed = ctx.f1.f64;
    if ((a & 4) != 0)
        cone = Single(Real(effect + 76) * cone);
    if ((b & 4) != 0)
        cone = Single(Real(effect + 80) * cone);
    uint32_t seed = effect + 132;
    if ((global & 0xFF) != 0 && (Load32(objects::RawTagAddress(Load32(effect + 8))) >> 9 & 1) != 0)
        seed = objects::TlsSlot(ctx, 700);
    Store32(seed, NextSeed(Load32(seed)));
    CopyVector(out, from);
    double angle = Single(Single(double(Load32(seed) >> 16) * Real(kUnitPerHalfword)) * cone);
    if (angle != Real(kZero))
    {
        GuestFrame buffer(ctx, base, 16);
        uint32_t axis = buffer.Address(0);
        Call(ctx, base, sub_82234FB0, result, global, effect, axis);
        ctx.f1.f64 = angle;
        Call(ctx, base, sub_82081428);
        double cosine = Single(ctx.f1.f64);
        ctx.f1.f64 = angle;
        Call(ctx, base, sub_82081358);
        ctx.f1.f64 = Single(ctx.f1.f64);
        ctx.f2.f64 = cosine;
        result = Call(ctx, base, sub_8209B278, out, axis);
    }
    for (uint32_t i = 0; i < 12; i += 4)
        StoreFloat(velocity + i, Single(Real(out + i) * speed));
    return result;
})

// heap_allocate(r3 heap, r4 tag, r5 size) -> the offset of the block's data,
// or 0: its size with the header (16 bytes, 32 guarded: u8 +63) to 16.
H3_REPLACE_INT(82285DD0, heap_allocate, {
    uint32_t heap = ctx.r3.u32, tag = ctx.r4.u32, size = ctx.r5.u32 + (Load8(heap + 63) != 0 ? 32 : 16);
    uint32_t block = Call(ctx, base, sub_82286430, heap, (size + 15) & ~15u, 0u, 0u);
    if (block == 0)
        return 0;
    Store32(block + 4, tag);
    Store32(heap + 44, Load32(heap + 44) - Load32(block));
    return block + 16 - heap;
})

// light_request_intensity(r3 request {+8 element or NONE, u16 +12 uses, u16
// +14 flags}, r4 class, r5 fade {+12, +16}) -> the element's (TLS 544, 20
// bytes) serial and use as one number, or NONE: a new one after 16 uses,
// its +16 at least the fade's.
H3_REPLACE_INT(82461578, light_request_intensity, {
    ppc::FlushModeOff flushModeOff(ctx);
    uint32_t request = ctx.r3.u32, kind = ctx.r4.u32, fade = ctx.r5.u32, handle = Load32(request + 8);
    uint32_t element = handle != kNone ? TlsElement(ctx, 544, handle, 20) : 0;
    if ((Load16(request + 14) & 1) == 0)  // else as it is, even without an element
    {
        if (element == 0 || Load8(element + 14) >= 16)
        {
            handle = Call(ctx, base, sub_82461308, kind, handle, fade);
            if (handle == kNone)
                return kNone;
            Store32(request + 8, handle);
            element = TlsElement(ctx, 544, handle, 20);
        }
        Store8(element + 14, Load8(element + 14) + 1u);
        Store16(request + 12, Load16(request + 12) + 1u);
    }
    double wanted = Single(Single(Real(kOne) - Real(fade + 12)) * Real(fade + 16));
    if (!(Real(element + 16) > wanted))
        StoreFloat(element + 16, wanted);
    return Load16(element + 12) * 16u + Load8(element + 14) - 1;
})

// aim_channel_open(r3 channel, r4 spec) -> bool: cleared, opened by
// sub_820ED968, its limits (+36 .. +48) from sub_820EDD58's frames, and with
// the spec's u8 +24 its angles (+16, +20) within them.
H3_REPLACE_INT(82121910, aim_channel_open, {
    ppc::FlushModeOff flushModeOff(ctx);
    uint32_t channel = ctx.r3.u32, spec = ctx.r4.u32;
    for (uint32_t i : {0u, 4u, 8u})
        Store32(channel + i, kNone);
    Store16(channel + 12, 0);
    Store8(channel + 14, 0);
    for (uint32_t i = 20; i < 52; i += 4)
        StoreFloat(channel + i, Real(kZero));
    if ((Call(ctx, base, sub_820ED968, channel, spec) & 0xFF) != 0)
    {
        if (uint32_t frames = Call(ctx, base, sub_820EDD58, channel); frames != 0)
        {
            auto extent = [&](uint32_t count, uint32_t step) { return Single(double(Short(frames + count)) * Real(frames + step)); };
            StoreFloat(channel + 36, -extent(8, 0));
            StoreFloat(channel + 40, extent(10, 4));
            StoreFloat(channel + 44, -extent(20, 12));
            StoreFloat(channel + 48, extent(22, 16));
        }
        if (Load8(spec + 24) != 0)
            for (uint32_t axis = 0; axis < 8; axis += 4)
            {
                double value = Real(spec + 16 + axis), low = Real(channel + 36 + axis * 2), high = Real(channel + 40 + axis * 2);
                value = value > low ? value : low;
                value = value < high ? value : high;
                StoreFloat(channel + 20 + axis, value);
                StoreFloat(channel + 28 + axis, value);
            }
    }
    return ChannelIsValid(channel) ? 1u : 0u;
})

// animation_channel_start(r3 channel, r4 spec) -> bool: opened by
// sub_820ED968 at the spec's fraction (+20) and rate (+24), its blend
// ticks (s16 +40, +42) and flags (u8 +50).
H3_REPLACE_INT(820ED798, animation_channel_start_playing, {
    ppc::FlushModeOff flushModeOff(ctx);
    constexpr uint32_t kTicks = 0x827C8894, kTicksSet = 0x827C8898;  // lis -32131 - 30572: a function static
    uint32_t channel = ctx.r3.u32, spec = ctx.r4.u32;
    double frame = Real(channel + 24);
    Call(ctx, base, sub_820DB528, channel, spec);
    if ((Call(ctx, base, sub_820ED968) & 0xFF) != 0)
    {
        StoreFloat(channel + 20, Real(spec + 24));
        ctx.f1.f64 = Real(spec + 20);
        Call(ctx, base, sub_822FA988, channel);
        if (std::fabs(Single(Real(channel + 24) - frame)) < Real(0x8202490C))  // lis -32254 + 18700
        {
            ctx.f1.f64 = frame;
            Call(ctx, base, sub_820EDAF8, channel);
        }
        for (uint32_t i = 0; i < 2; i++)
        {
            Store16(channel + 32 + i * 4, Load16(spec + 28 + i * 4));
            Store16(channel + 34 + i * 4, Load16(spec + 30 + i * 4));
            uint32_t ticks = 0;
            if (Load16(channel + 34 + i * 4) < 0x8000)
            {
                if ((Load32(kTicksSet) & 1) == 0)
                {
                    Store32(kTicksSet, Load32(kTicksSet) | 1);
                    Store32(kTicks, Load32(0x8200099C));  // lis -32256 + 2460
                }
                ticks = uint32_t(objects::TruncateToInt32(Single(Real(kTicks) * Real(spec + 36 + i * 4))));
            }
            Store16(channel + 40 + i * 2, ticks);
        }
        Call(ctx, base, sub_820EDC40, channel);
        uint32_t flags = Load8(channel + 50) | 0x18, wanted = Load32(spec + 16);
        if ((Load16(channel + 12) & 1) != 0)
            flags = (flags & ~1u) | (wanted & 1);
        Store8(channel + 50, (flags & ~0x20u) | ((wanted & 2) != 0 ? 0x20 : 0));
    }
    return ChannelIsValid(channel) ? 1u : 0u;
})

// actor_vehicle_turn_back(r3 actor, r4 {u8 +36 keeps going}) -> r3: marks
// (flag 4 of u16 +1726) vehicles that can't charge (flag 8 of their style's
// +32), sets its reason (4, 2), and fires at a target well ahead.
H3_REPLACE_INT(825407D0, actor_vehicle_turn_back, {
    ppc::FlushModeOff flushModeOff(ctx);
    uint32_t frame = ctx.r1.u32 - 176;  // the original's
    uint32_t actor = ctx.r3.u32, data = TlsElement(ctx, tls::kActors, actor, kActorSize);
    bool going = Load8(ctx.r4.u32 + 36) != 0;
    uint32_t style = Call(ctx, base, sub_820B6668, actor, Load32(Data(ctx, Load32(data + 904)))), result = style;
    if (style == 0 || (Load32(style + 32) & 8) == 0)
    {
        Store16(data + 1726, Load16(data + 1726) | 4u);
        if (Load16(data + 1828) == 2)
            result = Call(ctx, base, sub_82562330, actor, Load32(data + 1488), 0u);
    }
    if (!going)
    {
        Store16(data + 1512, 4);
        Store32(data + 1516, 2);
    }
    Store8(data + 1636, going ? 0 : 1);
    if ((Load32(0x8315FBC0) >> 12 & 1) == 0 || Load8(data + 1836) == 0 || Load16(data + 1828) != 1)  // lis -31978 - 1088
        return result;
    GuestFrame buffer(ctx, base, 32);
    uint32_t direction = buffer.Address(0), target = buffer.Address(16);
    Call(ctx, base, sub_8211E1F8, actor, target);
    for (uint32_t i = 0; i < 12; i += 4)
        StoreFloat(direction + i, Single(Real(target + i) - Real(data + 856 + i)));
    Call(ctx, base, sub_8209B308, direction);
    result = frame + 80;  // the vector's address in the original's frame
    if (!(ctx.f1.f64 > Single(Real(style + 40) * Real(0x820242D8))))
        return result;
    double ahead = Single(Real(data + 948) * Real(direction + 8) + Single(Real(data + 944) * Real(direction + 4)));
    ahead = Single(Real(data + 940) * Real(direction) + ahead);
    return ahead > Real(0x8202215C) ? Call(ctx, base, sub_82504C30, actor, 1u) : result;  // lis -32254 + 8540
})

// unit_forget_object(r3 unit, r4 object) -> r3: out of its hands (s8 +602,
// +603), weapons (+608), +664, +668, +640, +800 and its states (s16 +1022,
// +362); then the next weapon (u8 +606).
H3_REPLACE_INT(82110D00, unit_forget_object, {
    uint32_t unit = ctx.r3.u32, object = ctx.r4.u32, data = Data(ctx, unit), result = unit;
    auto forget = [&](uint32_t address) {
        if (Load32(address) != object)
            return false;
        Store32(address, kNone);
        return true;
    };
    bool inHand = false;
    forget(data + 664);
    forget(data + 668);
    for (uint32_t slot = 0; slot < 4; slot++)
    {
        if (Load32(data + 608 + slot * 4) != object)
            continue;
        if (Load8(data + 602) == slot)
        {
            inHand = true;
            Store8(data + 602, 255);
        }
        if (Load8(data + 603) == slot)
            Store8(data + 603, 255);
        Store32(data + 608 + slot * 4, kNone);
        Call(ctx, base, sub_820A8988, unit, 1u << (slot + 22) | 1u << (slot + 18));
        result = Call(ctx, base, sub_8232A6B0, unit);
    }
    if (inHand && Load8(data + 602) == 255)
    {
        result = Call(ctx, base, sub_820D9470, unit, kNone, kNone, 0u);
        Store8(data + 606, result);
    }
    if (forget(data + 640))
        Store32(data + 644, kNone);
    if (forget(data + 800))
        Store16(data + 796, 0xFFFF);
    if (uint32_t state = data + uint32_t(Short(data + 1022)); int8_t(Load8(state + 14)) > 0)
    {
        forget(state + 36);
        if (Load32(state + 40) == 3)
            forget(state + 48);
    }
    uint32_t state = data + uint32_t(Short(data + 362));
    if (forget(state + 12))
        Store32(state + 16, kNone);
    forget(state + 24);
    return result;
})
