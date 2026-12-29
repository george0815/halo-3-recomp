// How animations become poses: an animation is unpacked for one moment and mixed into a pose, for those nodes of the skeleton that it
// moves. Also a step of the sound that checks its settings before it plays.
//
// They call other functions of the game or change its memory, in the same order as the original.
// H3Native/README.md explains how to read these functions; names are guesses.

#include "cseries/atomics.h"
#include "game/game_state_layout.h"
#include "objects/call_helpers.h"
#include "replace.h"
#include "types/variables_levels.h"

#include <bit>
#include <algorithm>
#include <algorithm>
#include <bit>
#include <cmath>
#include <cstdint>

PPC_EXTERN_FUNC(__imp__RtlEnterCriticalSection);
PPC_EXTERN_FUNC(__imp__RtlLeaveCriticalSection);
H3_GAME_FUNCTION(820800C8, large_memset);
H3_GAME_FUNCTION(820817B0, memory_copy_fast);
H3_GAME_FUNCTION(820E20F8, animation_movement_open);
H3_GAME_FUNCTION(821099A8, bit_set_highest);
H3_GAME_FUNCTION(8219D0C8, placement_multiply);
H3_GAME_FUNCTION(8219D1F8, orientation_scale_from_node);
H3_GAME_FUNCTION(822FC408, animation_graph_get_animation);
H3_GAME_FUNCTION(82301AE0, animation_unpack);  // animation_codec_get_pose
H3_GAME_FUNCTION(82301B60, pose_mix_animation);
H3_GAME_FUNCTION(82302D50, pose_find_fixed_nodes);
H3_GAME_FUNCTION(82302FC0, bits_set_first);
H3_GAME_FUNCTION(82303030, node_mask_or);
H3_GAME_FUNCTION(823030C0, node_set_shorten);
H3_GAME_FUNCTION(82303160, pose_mix);
H3_GAME_FUNCTION(82303868, pose_replace_bones);
H3_GAME_FUNCTION(82303D80, pose_add);
H3_GAME_FUNCTION(82304440, pose_add_part);
H3_GAME_FUNCTION(82304B60, pose_add_to_fixed);
H3_GAME_FUNCTION(823052D0, pose_copy_to_other_model);
H3_GAME_FUNCTION(823058E0, pose_blend_bones);
H3_GAME_FUNCTION(82306150, pose_add_from_other);
H3_GAME_FUNCTION(82306978, pose_add_part_from_other);
H3_GAME_FUNCTION(82307200, pose_add_bones);
H3_GAME_FUNCTION(8258E090, memory_copy);  // memcpy
H3_GAME_FUNCTION(8259FA48, QueryPerformanceCounter);
PPC_EXTERN_FUNC(sub_826C07E0);

namespace
{
    using namespace h3::native::objects::call_helpers;
    using namespace h3::native::vars;
    namespace objects = h3::native::objects;
    namespace tls = h3::native::game::tls;  // the list of each thread: where the parts of the game's state are
    namespace ppc = h3::native::cseries::ppc;
    using h3::native::Call;
    using h3::native::CallIndirect;
    using h3::native::GuestFrame;
    using objects::Load16;
    using objects::Load32;
    using objects::Load8;
    using objects::Single;
    using objects::TlsSlot;

    // A pose has 32 bytes for each node of a skeleton: its rotation (four numbers), +16 its place, +28 how large it is
    constexpr uint32_t kNodeBytes = 32, kPlaceAt = 16, kSizeAt = 28;
    // Which nodes are meant: 256 bits. An animation has three such sets, one after the other: whose rotation, place and size it moves
    constexpr uint32_t kSetBytes = 32, kSetWords = 8, kPlaces = kSetBytes, kSizes = 2 * kSetBytes, kThreeSets = 3 * kSetBytes;
    bool HasNode(uint32_t set, uint32_t node) { return (Load32(set + (node >> 5) * 4) & (1u << (node & 31))) != 0; }
    void SetNode(uint32_t set, uint32_t node, bool isIn)
    {
        const uint32_t word = set + (node >> 5) * 4, bit = 1u << (node & 31);
        Store32(word, isIn ? Load32(word) | bit : Load32(word) & ~bit);
    }
    // Goes through all nodes of a set, from the lowest number to the highest
    void ForEachNode(uint32_t set, auto what)
    {
        for (uint32_t word = 0; word < kSetWords; ++word)
        {
            for (uint32_t bits = Load32(set + word * 4); bits != 0; bits &= bits - 1)
                what(word * 32 + uint32_t(std::countr_zero(bits)));
        }
    }
    // What the originals leave in r3, which nobody uses: from the last nodes of the last set, how many of them follow each other
    struct Run { uint32_t first, count; };
    Run LastRun(uint32_t set)
    {
        Run run = {0, 0};
        ForEachNode(set, [&](uint32_t node) {
            // Each word is looked at by itself
            const bool goesOn = run.count != 0 && node == run.first + run.count && (node & 31) != 0;
            run = goesOn ? Run{run.first, run.count + 1} : Run{node, 1};
        });
        return run;
    }
    void ClearSets(uint32_t sets)
    {
        for (uint32_t i = 0; i < kThreeSets; i += 4)
            Store32(sets + i, 0);
    }

    // Four numbers at once, as the console's vector unit works with them: numbers that are almost 0 count as 0
    struct Four { float n[4]; };
    float Flushed(float value) { return std::fpclassify(value) == FP_SUBNORMAL ? std::copysign(0.0f, value) : value; }
    // Nodes that nothing has set can have numbers that are none (NaN): then the first of the two that is none is the result, as it is
    float Quiet(float none) { return std::bit_cast<float>(std::bit_cast<uint32_t>(none) | 0x400000u); }
    float OrNone(float a, float b, float result) { return std::isnan(a) ? Quiet(a) : std::isnan(b) ? Quiet(b) : Flushed(result); }
    float Times(float a, float b) { return OrNone(a, b, Flushed(a) * Flushed(b)); }
    float Plus(float a, float b) { return OrNone(a, b, Flushed(a) + Flushed(b)); }
    float Minus(float a, float b) { return OrNone(a, b, Flushed(a) - Flushed(b)); }
    float Number(uint32_t at) { return float(Real(at)); }
    Four LoadFour(uint32_t at) { return {Number(at), Number(at + 4), Number(at + 8), Number(at + 12)}; }
    void StoreFour(uint32_t at, const Four& v)
    {
        for (uint32_t i = 0; i < 4; ++i)
            StoreFloat(at + i * 4, v.n[i]);
    }
    template <typename Rule>
    Four Each(const Four& a, const Four& b, Rule rule)
    {
        return {rule(a.n[0], b.n[0]), rule(a.n[1], b.n[1]), rule(a.n[2], b.n[2]), rule(a.n[3], b.n[3])};
    }
    Four operator*(const Four& a, const Four& b) { return Each(a, b, Times); }
    Four operator+(const Four& a, const Four& b) { return Each(a, b, Plus); }
    Four operator-(const Four& a, const Four& b) { return Each(a, b, Minus); }
    Four operator*(const Four& a, float by) { return a * Four{by, by, by, by}; }
    // The order of the sum matters for the last digit
    float Dot4(const Four& a, const Four& b)
    {
        const float zw = Plus(Times(a.n[2], b.n[2]), Times(a.n[3], b.n[3]));
        return Plus(Times(a.n[0], b.n[0]), Plus(Times(a.n[1], b.n[1]), zw));
    }
    // One rotation after another
    Four Turned(const Four& a, const Four& b)
    {
        const Four &p = a, &q = b, signs = {1, 1, 1, -1};
        Four sum = q * p.n[3];
        sum = Four{p.n[0], p.n[1], p.n[2], p.n[0]} * signs * Four{q.n[3], q.n[3], q.n[3], q.n[0]} + sum;
        sum = Four{p.n[1], p.n[2], p.n[0], p.n[1]} * signs * Four{q.n[2], q.n[0], q.n[1], q.n[1]} + sum;
        return sum - Four{p.n[2], p.n[0], p.n[1], p.n[2]} * Four{q.n[1], q.n[2], q.n[0], q.n[2]};
    }

    // Three ways to add only a part of what an animation does to a node: turn it further, move it on, make it larger or smaller
    void AddPartOfTurn(uint32_t at, uint32_t from, double part)
    {
        const Four turn = LoadFour(from);
        // Between no rotation, with the sign that is nearer, and the whole one
        const Four none = {0.0f, 0.0f, 0.0f, std::copysign(1.0f, turn.n[3])};
        StoreFour(at, Turned(LoadFour(at), (turn - none) * float(part) + none));
    }
    void AddPartOfPlace(uint32_t at, uint32_t from, double part)
    {
        for (uint32_t i = kPlaceAt; i < kSizeAt; i += 4)
            StoreFloat(at + i, std::fma(Real(from + i), part, Real(at + i)));
    }
    void AddPartOfSize(uint32_t at, uint32_t from, double part)
    {
        const double one = Real(kOne), size = Single(std::fma(Single(Real(from + kSizeAt) - one), part, one));
        StoreFloat(at + kSizeAt, size * Real(at + kSizeAt));
    }
}

// Plays the next piece of sound: checks that its settings can be used, takes new wishes for the sound over, and plays it. It can also be
// measured how long that takes.
//   In:  r3 what plays {functions, .., +16 a lock, .., +44 the settings that are used, .., +97 the new ones, 53 bytes each, +150 1 if there
//        are new ones}; r4 the piece or 0; r5 an error or 0
//   Out: r3 = 0, or a number below 0 if the settings can't be used
// (name unconfirmed)
H3_REPLACE_INT(822FA078, sound_piece_play, {
    constexpr uint32_t kWrong = 0x80070057, kSpeed = 48000, kIsMeasured = 0x8319A3F5, kTimes = 0x8319A3F8, kSettingBytes = 53, kPlay = 40;
    const uint32_t player = ctx.r3.u32, piece = ctx.r4.u32, error = ctx.r5.u32, settings = player + 44, lock = player + 16;
    GuestFrame frame(ctx, base, 80);
    const uint32_t before = frame.Address(0), after = frame.Address(8), format = frame.Address(16);
    // The format {0 for plain numbers, +1 how many channels, .., +4 how many numbers for a second, +8 where they are}
    uint32_t result = kWrong;
    if (piece != 0 && error == 0)
    {
        result = Call(ctx, base, sub_826C07E0, piece, format);
        // Only plain numbers, 48,000 for each second, can be played
        if (int32_t(result) >= 0 && (Load8(format) != 0 || Load32(format + 4) != kSpeed))
            result = kWrong;
    }
    // Take over new settings. The lock keeps another thread from changing them meanwhile
    const uint32_t isNew = Load8(player + 150);
    if (isNew != 0)
    {
        Call(ctx, base, __imp__RtlEnterCriticalSection, lock);
        Call(ctx, base, memory_copy, settings, player + 97, kSettingBytes);
        Store8(player + 150, 0);
        Call(ctx, base, __imp__RtlLeaveCriticalSection, lock);
    }
    const auto Play = [&] {
        const uint32_t channels = Load8(format + 1), numbers = Load32(format + 8);
        CallMethod(ctx, base, player, kPlay, numbers, channels, settings, isNew);
    };
    // Usually it is just played. To measure it, the time before and after is taken
    if (Load8(kIsMeasured) == 0)
    {
        Play();
        return result;
    }
    Call(ctx, base, QueryPerformanceCounter, before);
    Play();
    Call(ctx, base, QueryPerformanceCounter, after);
    // {how often, .., +8 how long in all, 64 bits}; other threads add to it too
    const uint64_t time = Load64(after) - Load64(before);
    h3::native::cseries::atomics::Barrier();
    auto* const sum = reinterpret_cast<uint64_t*>(base + kTimes + 8);
    uint64_t old = __atomic_load_n(sum, __ATOMIC_SEQ_CST);
    while (!__atomic_compare_exchange_n(sum, &old, __builtin_bswap64(__builtin_bswap64(old) + time), false, __ATOMIC_SEQ_CST, __ATOMIC_SEQ_CST))
        ;
    h3::native::cseries::atomics::Add(base, kTimes, 1);
    h3::native::cseries::atomics::Barrier();
    return result;
})

// How fast does an animation move the whole body at one moment? Compares where the first node is in two moments, one picture apart.
//   In:  r3 the skeleton's animations; r4 which one; f1 the moment, in pictures of the animation; f2 a factor; r8 where to put the speed
// (name unconfirmed)
H3_REPLACE_INT(822FCC58, animation_get_speed_at, {
    constexpr uint32_t kEarliest = 0x8202AED4, kRate = 0x8202AF7C, kUnmoved = 0x8203AAA8;
    const uint32_t graph = ctx.r3.u32, animation = ctx.r4.u32, speed = ctx.r8.u32;
    const double factor = ctx.f2.f64, least = Real(kEarliest);
    double moment = ctx.f1.f64;
    GuestFrame frame(ctx, base, 176);
    const uint32_t hasSecond = frame.Address(7), before = frame.Address(32), after = frame.Address(64);
    // Not before the first picture
    if (!(moment > least))
        moment = least;
    Copy(before, kUnmoved, kNodeBytes);
    Copy(after, kUnmoved, kNodeBytes);
    const auto GetPose = [&](double when, uint32_t pose) {
        const double at = Single(when * Real(kRate));
        Store8(hasSecond, 0);
        ctx.f1.f64 = at;
        ctx.f2.f64 = Real(kOne);
        ctx.f3.f64 = Real(kZero);
        ctx.f4.f64 = Real(kZero);
        Call(ctx, base, pose_mix_animation, graph, animation, 1u, 0u, 0u, 0u, pose, 1u);
    };
    // The poses of the two moments
    GetPose(Single(moment - least), before);
    GetPose(moment, after);
    // How far the first node has moved in a thirtieth of a second, times 30, is the speed
    const double x = Single(Real(after + 16) - Real(before + 16)), y = Single(Real(after + 20) - Real(before + 20));
    const double z = Single(Real(after + 24) - Real(before + 24)), scale = Single(factor * Real(kRate));
    StoreFloat(speed, x * scale);
    StoreFloat(speed + 4, y * scale);
    StoreFloat(speed + 8, z * scale);
    return ctx.r3.u32;
})

// Unpacks an animation for one moment, by the function for the way in which it is packed.
//   In:  r3 the packed data {which way, ..}; r4 to r8, f1 and f2 as the function wants them; r9 1 to mix two pictures more exactly; r10 one
//        more; on the stack four more
// (name unconfirmed)
H3_REPLACE_INT(82301AE0, animation_unpack, {
    constexpr uint32_t kWays = 0x8279D838, kWayBytes = 52, kPlain = 36, kMixed = 40;
    const uint32_t data = ctx.r3.u32, caller = ctx.r1.u32, isMixed = ctx.r9.u32 & 0xFF, ninth = ctx.r10.u32;
    GuestFrame frame(ctx, base, 32);
    const uint32_t function = Load32(kWays + Load8(data) * kWayBytes + (isMixed != 0 ? kMixed : kPlain));
    if (function == 0)
        return ctx.r3.u32;
    // All arguments after r9 move one place to the front
    Store32(frame.Address(12), Load32(caller + 100));
    Store32(frame.Address(20), Load32(caller + 108));
    Store32(frame.Address(4), Load32(caller + 92));
    return CallIndirect(ctx, base, function, data, ctx.r4.u32, ctx.r5.u32, ctx.r6.u32, ctx.r7.u32, ctx.r8.u32, ninth, Load32(caller + 84));
})

// Mixes an animation into a pose, for one moment. It may lie between two pictures of the animation, and a second moment may be mixed
// in as well.
//   In:  r3 the skeleton's animations; r4 which one, two halves: +0 which list of nodes, +2 the number in it; r5 for how many nodes there
//        is room; f1 the moment; f2 how much of it, 0 to 1; f3 a second moment; f4 how much of that; r8 the nodes that are wanted, or 0 for
//        all; r9 the pose, which is changed; r10 bit 0: also between two pictures; on the stack a byte: is there a second moment
// (name unconfirmed)
H3_REPLACE_INT(82301B60, pose_mix_animation, {
    constexpr uint32_t kPools = 0x827FC500, kPoolBytes = 16320, kSecondPose = 8160, kAlmostOne = 0x82000910;
    enum : uint32_t { kReplaces = 0, kMixes = 1, kAdds = 2, kAddsPart = 3, kIsMoved = 4 };  // how it gets into the pose
    const uint32_t animations = ctx.r3.u32, which = ctx.r4.u32, room = ctx.r5.u32, onlyThese = ctx.r8.u32, pose = ctx.r9.u32;
    const uint32_t bits = ctx.r10.u32, caller = ctx.r1.u32, hasSecond = Load8(caller + 87);
    const double moment = ctx.f1.f64, part = ctx.f2.f64, secondMoment = ctx.f3.f64, secondPart = ctx.f4.f64;
    GuestFrame frame(ctx, base, 928);
    Store32(caller + 68, pose);
    Store32(caller + 28, which);
    Store32(caller + 36, room);
    const double one = Real(kOne), zero = Real(kZero), little = Real(kAlmostNothing);
    if (!(part > little))
        return ctx.r3.u32;
    const uint32_t graph = Load32(Load32(kTagAddresses) + ((animations << 3) & 0x7FFF8) + 4);
    // An animation {.., +15 how many nodes, +16 how many pictures, +18 1 if it is added to a pose instead of replacing it}
    const uint32_t animation = Call(ctx, base, animation_graph_get_animation, graph, which);
    if (graph == 0 || animation == 0)
        return ctx.r3.u32;
    const uint32_t dataAt = frame.Address(56), headAt = frame.Address(60), setBytes = frame.Address(64);
    Store32(dataAt, 0);
    Store32(headAt, 0);
    Store8(setBytes, 0);
    Store8(setBytes + 1, 0);
    if (!True(Call(ctx, base, animation_movement_open, graph, which, dataAt)))
        return ctx.r3.u32;

    // Room for two poses, one such place for each of the two threads that may do this
    const uint32_t pool = kPools + (TlsSlot(ctx, tls::kThreadIndex) == 2 ? kPoolBytes : 0), secondPose = pool + kSecondPose;
    // The packed data, and how long their parts are {a byte, .., +6 of the still part, two bytes, .., +12 of the pictures}
    const uint32_t head = Load32(headAt), data = Load32(dataAt);
    int32_t nodes = int32_t(Load8(animation + 15));
    const uint32_t wanted = frame.Address(80), movedSets = frame.Address(112), usedSets = frame.Address(208);
    ClearSets(movedSets);

    // Animations of another skeleton: a list says which node of theirs is which of this one {.., +16 how many, +20 the list, .., +28 how
    // many bits, +32 which ones are used, .., +40 how much larger, +44 bit 0 for the unpacking}
    const int32_t list = Short(caller + 28), number = Short(caller + 30);
    uint32_t other = 0, otherBit = 0;
    double larger = one;
    for (uint32_t i = 0; i < kSetBytes; i += 4)
        Store32(wanted + i, 0);
    if (number >= 0 && list >= 0 && list < int32_t(Load32(graph + 128)))
    {
        const uint32_t entry = Load32(graph + 132) + uint32_t(list) * 48;
        if (entry != 0)
        {
            otherBit = Load32(entry + 44) & 1;
            larger = Real(entry + 40);
            if (Load32(entry + 16) != 0 && Load32(entry + 28) != 0 && Load32(entry + 32) != 0)
                other = entry;
        }
    }
    if (other == 0)
    {
        nodes = std::min(nodes, int32_t(room));
        if (onlyThese == 0)
            Call(ctx, base, bits_set_first, wanted, uint32_t(nodes));
        else
        {
            Copy(wanted, onlyThese, kSetBytes);
            Call(ctx, base, node_set_shorten, wanted, uint32_t(nodes));
        }
    }
    else
    {
        const uint32_t used = Load32(other + 32), numbers = Load32(other + 20);
        for (uint32_t i = 0; int32_t(i) < nodes; ++i)
        {
            if (!HasNode(used, i))
                continue;
            const int32_t node = Short(numbers + i * 2);
            if (node >= 0 && node < int32_t(room))
                SetNode(wanted, i, onlyThese == 0 || HasNode(onlyThese, uint32_t(node)));
        }
        // No more nodes than up to the last one that is wanted
        const int32_t count = int32_t(Call(ctx, base, bit_set_highest, wanted, 256u)) + 1;
        nodes = std::min(nodes, std::max(count, 0));
        Call(ctx, base, node_set_shorten, wanted, uint32_t(nodes));
    }
    const uint32_t nodeCount = uint32_t(nodes);

    // Which two pictures, and how far between them
    const int32_t last = Short(animation + 16) - 1;
    const auto Picture = [&](int32_t picture) { return uint32_t(std::min(std::max(picture, 0), last)); };
    const auto Whole32 = [](double value) { return int32_t(ToWhole(value)); };
    const auto AsReal = [](uint32_t picture) { return ToReal(picture); };
    const double almostOne = Real(kAlmostOne);
    uint32_t from = Picture(Whole32(moment)), to = from, secondFrom = from, secondTo = from, isBetween = bits & 1;
    double between = zero, secondBetween = zero;
    if (hasSecond == 0)
    {
        if (isBetween != 0)
        {
            if (int32_t(from) == last)
                isBetween = 0;
            else
            {
                const uint32_t next = from + 1;
                to = Picture(int32_t(next));
                between = Single(moment - AsReal(from));
                // As good as exactly at one of them
                if (between < little || between > almostOne)
                {
                    if (!(between < little))
                        from = next;
                    between = zero;
                    isBetween = 0;
                }
            }
        }
    }
    else
    {
        const int32_t picture = Whole32(secondMoment);
        secondFrom = Picture(picture);
        secondTo = Picture(int32_t(uint32_t(picture) + 1));
        secondBetween = Single(secondMoment - AsReal(secondFrom));
        to = Picture(int32_t(from + 1));
        between = Single(moment - AsReal(from));
    }

    const bool isWhole = part > almostOne, isAdded = Load8(animation + 18) == 1;
    uint32_t how = kReplaces;
    if (isAdded)
        how = isWhole ? kAdds : kAddsPart;
    else if (isWhole)
    {
        if (True(Call(ctx, base, pose_find_fixed_nodes, graph, animation, room, pose, movedSets, secondPose)))
            how = kIsMoved;
    }
    else
        how = kMixes;
    // Only an animation that replaces all can go into the pose at once
    const uint32_t goal = how != kReplaces || other != 0 ? pool : pose;
    const uint32_t stillSets = frame.Address(592), pictureSets = frame.Address(400);
    ClearSets(stillSets);
    if (between > zero)
    {
        if (!(between < one))
            between = one;
    }
    else
        between = zero;

    // The three sets of a packed part lie at the end of all packed data, each as long as the nodes need, in steps of 4 bytes
    const uint32_t bytesNow = ((nodeCount + 31) >> 5) * 4, bytesEach = ((uint32_t(Load8(setBytes)) + 31) >> 3) & 0x1FFFFFFC;
    const auto GetSets = [&](uint32_t sets, bool isStill) {
        ClearSets(sets);
        for (uint32_t i = 0; i < 3; ++i)
        {
            uint32_t at = uint32_t(int32_t(Short(head + 6))) + Load32(head + 12) + i * bytesEach;
            if (!isStill)
                at += uint32_t(int32_t(Byte(head)));
            Call(ctx, base, memory_copy, sets + i * kSetBytes, data + at, bytesNow);
            Call(ctx, base, node_set_shorten, sets + i * kSetBytes, nodeCount);
        }
    };
    const auto Unpack = [&](uint32_t packed, uint32_t first, uint32_t second, double weight, uint32_t mixed, uint32_t itsSets, uint32_t outSets,
                            uint32_t out) {
        ctx.f1.f64 = weight;
        ctx.f2.f64 = Single(one - weight);
        Store32(frame.Address(4), itsSets);
        Store32(frame.Address(12), wanted);
        Store32(frame.Address(20), outSets);
        Store32(frame.Address(28), out);
        Call(ctx, base, animation_unpack, packed, nodeCount, first, second, 0u, 0u, mixed, otherBit);
    };
    if (Load8(animation + 18) == 0 && Load16(head + 6) != 0)
    {
        // Nodes that stand still in all pictures
        const uint32_t sets = frame.Address(496);
        GetSets(sets, true);
        Unpack(data, from, to, between, 0, sets, stillSets, goal);
    }
    ClearSets(pictureSets);
    if (Load32(head + 12) != 0)
    {
        const uint32_t pictures = data + uint32_t(int32_t(Short(head + 6))), sets = frame.Address(304);
        GetSets(sets, false);
        Unpack(pictures, from, to, between, isBetween, sets, pictureSets, goal);
        if (hasSecond != 0)
        {
            Unpack(pictures, secondFrom, secondTo, secondBetween, isBetween, sets, pictureSets, secondPose);
            ctx.f1.f64 = secondPart;
            ctx.f2.f64 = Single(one - secondPart);
            Call(ctx, base, pose_mix, nodeCount, other, movedSets, 0u, pictureSets, secondPose, nodeCount, goal);
        }
    }
    // The skeletons aren't equally large: the first node's height is changed for that
    if (how != kIsMoved && ((Load32(stillSets + kPlaces) & 1) != 0 || (Load32(pictureSets + kPlaces) & 1) != 0))
        StoreFloat(goal + 24, larger * Real(goal + 24));
    if (how == kReplaces && other == 0)
        return ctx.r3.u32;

    // Now into the pose
    Call(ctx, base, memory_copy_fast, usedSets, stillSets, kThreeSets);
    for (uint32_t i = 0; i < 3; ++i)
        Call(ctx, base, node_mask_or, usedSets + i * kSetBytes, pictureSets + i * kSetBytes);
    double weight = zero;
    if (part > zero)
        weight = part < one ? part : one;
    ctx.f1.f64 = weight;
    ctx.f2.f64 = Single(one - weight);
    const auto Mix = [&](PPCFunc* function) {
        Call(ctx, base, function, nodeCount, other, movedSets, secondPose, usedSets, pool, Load32(caller + 36), Load32(caller + 68));
    };
    switch (how)
    {
        case kReplaces: Mix(other == 0 ? pose_replace_bones : pose_copy_to_other_model); break;
        case kMixes: Mix(other == 0 ? pose_mix : pose_blend_bones); break;
        case kAdds: Mix(other == 0 ? pose_add : pose_add_from_other); break;
        case kAddsPart: Mix(other == 0 ? pose_add_part : pose_add_part_from_other); break;
        default: Mix(other == 0 ? pose_add_to_fixed : pose_add_bones); break;
    }
    return ctx.r3.u32;
})

// For animations that fix some nodes to a place in the body, such as a hand at a weapon: works out where these are for the nodes in
// between.
//   In:  r3 the skeleton {.., +24 its nodes, 32 bytes each: .., +4 the next one with the same parent, +6 the first one below, +8 the
//        parent}; r4 the animation {.., +92 how many are fixed, +96 the list, 28 bytes each: node, +2 bits, +4 rotation in 8 bytes, +12
//        place, +24 size}; r5 how many nodes; r6 the pose; r7 where to put for which nodes, three sets; r8 where to put a pose for them
//   Out: r3 = 1 if there are any
// (name unconfirmed)
H3_REPLACE_INT(82302D50, pose_find_fixed_nodes, {
    ppc::FlushModeOff flushModeOff(ctx);  // numbers that are almost 0 stay what they are, except where Four says otherwise
    constexpr uint32_t kUnpackFactor = 0x8202A9B0, kUnpackMinus = 0x8202A9C0, kFixedBytes = 28;
    const uint32_t skeleton = ctx.r3.u32, animation = ctx.r4.u32, pose = ctx.r6.u32, sets = ctx.r7.u32, fixedPose = ctx.r8.u32;
    const int32_t count = int32_t(ctx.r5.u32);
    GuestFrame frame(ctx, base, 304);
    const uint32_t place = frame.Address(48), back = frame.Address(80), fixed = frame.Address(16), below = frame.Address(112);
    uint32_t hasAny = 0;
    for (uint32_t i = 0; int32_t(i) < int32_t(Load32(animation + 92)); ++i)
    {
        const uint32_t entry = Load32(animation + 96) + i * kFixedBytes;
        const int32_t node = Short(entry);
        if (node < 0 || node >= count)
            continue;
        const auto Node = [&](int32_t which) { return Load32(skeleton + 24) + uint32_t(which) * 32; };
        const uint32_t self = Node(node);
        // Where is it in the body? All nodes above it, up to the first one
        Copy(place, pose + uint32_t(node) * kNodeBytes, kNodeBytes);
        for (int32_t parent = Short(self + 8); parent != -1; parent = Short(Node(parent) + 8))
            Call(ctx, base, placement_multiply, pose + uint32_t(parent) * kNodeBytes, place, place);
        Call(ctx, base, orientation_scale_from_node, place, back);
        // Four numbers from -1 to 1 in two bytes each. The factors belong to the way in which the console unpacks them, as 3 and a bit
        const uint32_t packed = entry + 4;
        for (uint32_t k = 0; k < 4; ++k)
        {
            const float unpacked = std::bit_cast<float>(std::bit_cast<int32_t>(3.0f) + Short(packed + k * 2));
            StoreFloat(fixed + k * 4, Plus(Times(unpacked, Number(kUnpackFactor + k * 4)), Number(kUnpackMinus + k * 4)));
        }
        Call(ctx, base, memory_copy, fixed + kPlaceAt, packed + 8, 12u);
        StoreFloat(fixed + kSizeAt, Real(packed + 20));
        Call(ctx, base, placement_multiply, back, fixed, below);
        // All nodes directly below it get that
        const uint32_t nodes = Load32(skeleton + 24);
        for (int32_t child = Short(self + 6); child >= 0; child = Short(nodes + uint32_t(child) * 32 + 4))
        {
            if (child >= count)
                continue;
            Copy(fixedPose + uint32_t(child) * kNodeBytes, below, kNodeBytes);
            // Bits: rotation, place, size
            const uint32_t which = Load16(entry + 2);
            for (uint32_t k = 0; k < 3; ++k)
                SetNode(sets + k * kSetBytes, uint32_t(child), ((which >> k) & 1) != 0);
            hasAny = 1;
        }
    }
    return hasAny;
})

// Takes all nodes from a number on out of a set.
//   In:  r3 the set; r4 how many nodes may stay
// (name unconfirmed)
H3_REPLACE_INT(823030C0, node_set_shorten, {
    const uint32_t set = ctx.r3.u32;
    const int32_t count = int32_t(ctx.r4.u32);
    GuestFrame frame(ctx, base, 32);
    if (count == 0)
    {
        for (uint32_t i = 0; i < kSetBytes; i += 4)
            Store32(set + i, 0);
        return ctx.r3.u32;
    }
    const int32_t last = ((count + 31) >> 5) - 1;
    if (last != 7)
        Call(ctx, base, large_memset, set + uint32_t(last + 1) * 4, 0u, uint32_t(7 - last) * 4);
    // How many bits of the last word stay; 32 are all of them
    const uint32_t bits = uint32_t(count - last * 32), word = set + uint32_t(last) * 4;
    Store32(word, Load32(word) & (bits > 31 ? ~0u : (1u << bits) - 1));
    return ctx.r3.u32;
})

// Mixes one pose into another: each node goes a part of the way to where the other pose has it.
//   In:  r7 the nodes, three sets (rotations, places, sizes); r8 the pose to mix in; r10 the pose that is changed; f1 how much, 0 to 1
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(82303160, pose_mix, {
    ppc::FlushModeOff flushModeOff(ctx);  // numbers that are almost 0 stay what they are, except where Four says otherwise
    const uint32_t sets = ctx.r7.u32, from = ctx.r8.u32, pose = ctx.r10.u32;
    const double part = ctx.f1.f64;
    ForEachNode(sets, [&](uint32_t node) {
        const uint32_t at = pose + node * kNodeBytes;
        const Four now = LoadFour(at);
        Four goal = LoadFour(from + node * kNodeBytes);
        // A rotation and its opposite numbers mean the same: take the shorter way
        if (!(Dot4(now, goal) >= 0.0f))
            goal = {-goal.n[0], -goal.n[1], -goal.n[2], -goal.n[3]};
        const Four mixed = (goal - now) * float(part) + now;
        const float scale = 1.0f / std::sqrt(Dot4(mixed, mixed));
        StoreFour(at, Four{scale, scale, scale, scale} * mixed);
    });
    // Everything else on a straight line
    const auto Go = [&](uint32_t at, uint32_t goal) {
        const double now = Real(at);
        StoreFloat(at, std::fma(Single(Real(goal) - now), part, now));
    };
    ForEachNode(sets + kPlaces, [&](uint32_t node) {
        for (uint32_t i = kPlaceAt; i < kSizeAt; i += 4)
            Go(pose + node * kNodeBytes + i, from + node * kNodeBytes + i);
    });
    ForEachNode(sets + kSizes, [&](uint32_t node) { Go(pose + node * kNodeBytes + kSizeAt, from + node * kNodeBytes + kSizeAt); });
    return LastRun(sets + kSizes).count;
})

// Adds one pose to another: turns each node further, moves it on, and makes it larger or smaller.
//   In:  r7 the nodes, three sets (rotations, places, sizes); r8 the pose to add; r10 the pose that is changed
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(82303D80, pose_add, {
    ppc::FlushModeOff flushModeOff(ctx);  // numbers that are almost 0 stay what they are, except where Four says otherwise
    const uint32_t sets = ctx.r7.u32, from = ctx.r8.u32, pose = ctx.r10.u32;
    ForEachNode(sets, [&](uint32_t node) {
        const uint32_t at = pose + node * kNodeBytes;
        // Turns: one after the other
        StoreFour(at, Turned(LoadFour(at), LoadFour(from + node * kNodeBytes)));
    });
    ForEachNode(sets + kPlaces, [&](uint32_t node) {
        // Places: added
        for (uint32_t i = kPlaceAt; i < kSizeAt; i += 4)
        {
            const uint32_t at = pose + node * kNodeBytes + i;
            StoreFloat(at, Real(from + node * kNodeBytes + i) + Real(at));
        }
    });
    ForEachNode(sets + kSizes, [&](uint32_t node) {
        const uint32_t at = pose + node * kNodeBytes + kSizeAt;
        // Sizes: multiplied
        StoreFloat(at, Real(from + node * kNodeBytes + kSizeAt) * Real(at));
    });
    return LastRun(sets + kSizes).count;
})

// Adds a part of one pose to another.
//   In:  r7 the nodes, three sets (rotations, places, sizes); r8 the pose to add; r10 the pose that is changed; f1 how much, 0 to 1
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(82304440, pose_add_part, {
    ppc::FlushModeOff flushModeOff(ctx);  // numbers that are almost 0 stay what they are, except where Four says otherwise
    const uint32_t sets = ctx.r7.u32, from = ctx.r8.u32, pose = ctx.r10.u32;
    const double part = ctx.f1.f64;
    StoreFloat(ctx.r1.u32 + 84, part);  // the original keeps it in the caller's part of the stack
    ForEachNode(sets, [&](uint32_t node) { AddPartOfTurn(pose + node * kNodeBytes, from + node * kNodeBytes, part); });
    ForEachNode(sets + kPlaces, [&](uint32_t node) { AddPartOfPlace(pose + node * kNodeBytes, from + node * kNodeBytes, part); });
    ForEachNode(sets + kSizes, [&](uint32_t node) { AddPartOfSize(pose + node * kNodeBytes, from + node * kNodeBytes, part); });
    return LastRun(sets + kSizes).count;
})

// Puts a pose together from two: where the first one has something for a node, the second is added to it; everywhere else it is only the
// second.
//   In:  r5 the nodes that the first pose has, three sets; r6 the first pose; r7 the nodes of the second, three sets; r8 the second pose;
//        r10 where to put it
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(82304B60, pose_add_to_fixed, {
    ppc::FlushModeOff flushModeOff(ctx);  // numbers that are almost 0 stay what they are, except where Four says otherwise
    const uint32_t firstSets = ctx.r5.u32, first = ctx.r6.u32, sets = ctx.r7.u32, second = ctx.r8.u32, pose = ctx.r10.u32;
    uint32_t result = ctx.r3.u32;  // a leftover in the end
    for (uint32_t i = 0; i < kSetWords; ++i)
        result = Load32(sets + i * 4) != 0 ? 8 : result;
    GuestFrame frame(ctx, base, 160);
    ForEachNode(sets, [&](uint32_t node) {
        const uint32_t at = node * kNodeBytes;
        const Four turn = LoadFour(second + at);
        StoreFour(pose + at, HasNode(firstSets, node) ? Turned(LoadFour(first + at), turn) : turn);
    });
    ForEachNode(sets + kPlaces, [&](uint32_t node) {
        const uint32_t at = node * kNodeBytes + kPlaceAt;
        if (!HasNode(firstSets + kPlaces, node))
        {
            result = Call(ctx, base, memory_copy_fast, pose + at, second + at, 12u);
            return;
        }
        for (uint32_t i = 0; i < 12; i += 4)
            StoreFloat(pose + at + i, Real(second + at + i) + Real(first + at + i));
    });
    ForEachNode(sets + kSizes, [&](uint32_t node) {
        const uint32_t at = node * kNodeBytes + kSizeAt;
        const double size = Real(second + at);
        StoreFloat(pose + at, HasNode(firstSets + kSizes, node) ? Real(first + at) * size : size);
    });
    // The original works on four nodes at a time and then on the rest; it leaves the place of the last four, or the bit of the last node
    if (const Run run = LastRun(sets + kSizes); (run.count & 3) != 0)
        return 1u << ((run.first + run.count - 1) & 31);
    else if (run.count != 0)
        return first + (run.first + run.count) * kNodeBytes + 124;
    return result;
})

// The same as pose_add for animations of another skeleton: a list says which node of theirs is which of this one.
//   In:  r4 the other skeleton {.., +20 the list, two bytes each, -1 for none}; r7 its nodes, three sets (rotations, places, sizes); r8 the
//        pose to add; r10 the pose that is changed
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(82306150, pose_add_from_other, {
    ppc::FlushModeOff flushModeOff(ctx);  // numbers that are almost 0 stay what they are, except where Four says otherwise
    const uint32_t other = ctx.r4.u32, sets = ctx.r7.u32, from = ctx.r8.u32, pose = ctx.r10.u32;
    // Where the node is in this pose, or 0. (For a size without a node here the original would never come to an end, so there is none)
    const auto Here = [&](uint32_t node) {
        const int32_t number = Short(Load32(other + 20) + node * 2);
        return number == -1 ? 0u : pose + uint32_t(number) * kNodeBytes;
    };
    ForEachNode(sets, [&](uint32_t node) {
        if (const uint32_t at = Here(node))
            StoreFour(at, Turned(LoadFour(at), LoadFour(from + node * kNodeBytes)));
    });
    ForEachNode(sets + kPlaces, [&](uint32_t node) {
        if (const uint32_t at = Here(node))
        {
            for (uint32_t i = kPlaceAt; i < kSizeAt; i += 4)
                StoreFloat(at + i, Real(from + node * kNodeBytes + i) + Real(at + i));
        }
    });
    ForEachNode(sets + kSizes, [&](uint32_t node) {
        if (const uint32_t at = Here(node))
            StoreFloat(at + kSizeAt, Real(from + node * kNodeBytes + kSizeAt) * Real(at + kSizeAt));
    });
    return LastRun(sets + kSizes).count != 0 ? 0x8202A900 : 0;
})

// The same as pose_add_part for animations of another skeleton: a list says which node of theirs is which of this one.
//   In:  r4 the other skeleton {.., +20 the list, two bytes each, -1 for none}; r7 its nodes, three sets (rotations, places, sizes); r8 the
//        pose to add; r10 the pose that is changed; f1 how much, 0 to 1
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(82306978, pose_add_part_from_other, {
    ppc::FlushModeOff flushModeOff(ctx);  // numbers that are almost 0 stay what they are, except where Four says otherwise
    const uint32_t other = ctx.r4.u32, sets = ctx.r7.u32, from = ctx.r8.u32, pose = ctx.r10.u32;
    const double part = ctx.f1.f64;
    StoreFloat(ctx.r1.u32 + 84, part);  // the original keeps it in the caller's part of the stack
    // Adds to the node that this skeleton has for one of theirs, if it has one. (For a size without a node here the original would never come
    // to an end, so there is none)
    const auto AddWith = [&](uint32_t set, void (*Add)(uint32_t, uint32_t, double)) {
        ForEachNode(set, [&](uint32_t node) {
            if (const int32_t number = Short(Load32(other + 20) + node * 2); number != -1)
                Add(pose + uint32_t(number) * kNodeBytes, from + node * kNodeBytes, part);
        });
    };
    AddWith(sets, AddPartOfTurn);
    AddWith(sets + kPlaces, AddPartOfPlace);
    AddWith(sets + kSizes, AddPartOfSize);
    return LastRun(sets + kSizes).count != 0 ? 0x8202A900 : 0;
})
