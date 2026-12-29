// Values of objects that change bit by bit, and a flag of two animations.
//
// H3Native/README.md explains how to read these functions; names are guesses.

#include "cseries/ppc_float.h"
#include "game/game_state_layout.h"
#include "objects/call_helpers.h"
#include "replace.h"
#include "types/variables_objects.h"

#include <cstdint>
#include <initializer_list>

namespace
{
    using namespace h3::native;
    using namespace h3::native::objects::call_helpers;
    using objects::Load16;
    using objects::Load32;
    using objects::Load8;
    using objects::Single;
    using objects::TlsSlot;
    namespace ppc = cseries::ppc;
    using namespace h3::native::vars;
    namespace tls = h3::native::game::tls;  // the list of each thread: where the parts of the game's state are

    constexpr uint32_t kTenth = 0x82022DBC;  // 0.1
    constexpr uint32_t kLeastUpright = 0x82022DB8;  // 0.4
    constexpr uint32_t kMinusTenth = 0x8273A1C0;  // -0.1
    constexpr uint32_t kFourFifths = 0x82022510;  // 0.8
}

// Tells an animation to come to its end, or not to. There can be two, one that comes and one that fades out.
//   In:  r3 channel {+0 this animation, +52 the other}; r4 1 to its end, 0 not
//   Out: r3 as it came
// (name unconfirmed)
H3_REPLACE_INT(820ED108, linked_flag_set, {
    const uint32_t channel = ctx.r3.u32, isOn = ctx.r4.u32;
    // An animation {+0 its definition, +10 where in the list of them it is, +12 what is special about it, +17 (byte) in use, +50 flags}
    const auto IsPlaying = [](uint32_t animation) {
        return Load8(animation + 17) != 0 && Load32(animation) != kNone && Load16(animation + 10) < 32768;
    };
    // Only some animations have this flag
    const auto SetFlag = [&](uint32_t animation) {
        if (IsPlaying(animation) && (Load16(animation + 12) & 1) != 0)
            Store8(animation + 50, True(isOn) ? Load8(animation + 50) | 1 : Load8(animation + 50) & 0xFE);
    };
    const uint32_t other = channel + 52;
    SetFlag(other);
    // "Not to" is only said to the first one if there is no second
    if (True(isOn) || !IsPlaying(other))
        SetFlag(channel);
    return channel;
})

// Lets a number go to a goal bit by bit, by at most 0.1 in each tick: how strongly something hovers, by how many of its engines touch the
// ground.
//   In:  r3 record {+0 object, +4 definition, +276 a byte for each engine: something is under it}; r4 where the number is, is changed
//   Out: r3 as it came
// (name unconfirmed)
H3_REPLACE_INT(82366C70, fade_toward_occupancy, {
    const uint32_t record = ctx.r3.u32, number = ctx.r4.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    constexpr uint32_t kEngineBytes = 172;
    const uint32_t object = Data(ctx, Load32(record));
    const double zero = Real(kZero);
    // Which part of the engines has something under it?
    const int32_t engines = int32_t(Load32(Load32(record + 4) + 60));
    double part = zero;
    if (engines > 0)
    {
        int32_t used = 0;
        for (int32_t i = 0; i < engines; i++)
            used += Load8(record + 276 + uint32_t(i) * kEngineBytes) != 0 ? 1 : 0;
        // The original leaves both numbers below its part of the stack; so do we
        Store64(ctx.r1.u32 - 16, uint64_t(int64_t(used)));
        Store64(ctx.r1.u32 - 8, uint64_t(int64_t(engines)));
        part = Single(Single(double(used)) / Single(double(engines)));
    }
    // Times how upright it is (at least 0.4); and not more than the object's own limit {+684}
    const double upright = Real(object + 116) < Real(kLeastUpright) ? Real(kLeastUpright) : Real(object + 116);
    const double product = Single(part * upright), wanted = product > zero ? product : zero;
    const double goal = wanted < Real(object + 684) ? wanted : Real(object + 684);
    // Go nearer to it. If it is too far to do it at once, only by 0.1 up or down
    const double now = Real(number), way = Single(goal - now), step = Real(kTenth);
    if (way > step)
        StoreFloat(number, Single(now + step));
    else
        StoreFloat(number, way < Real(kMinusTenth) ? Single(now - step) : goal);
    return record;
})

// Lets the joints of somebody who has just died get stiff bit by bit (or loose), so that they fall softly.
//   In:  r3 biped {+160 physics body, +1218 how it moves, +1268 since which tick, or NONE}
//   Out: r3 as it came
// (name after what it does)
H3_REPLACE_INT(82387330, ragdoll_update_joints, {
    const uint32_t biped = ctx.r3.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    const uint32_t object = Data(ctx, biped), body = Load32(object + 160);
    // Only when the physics engine moves it (3)
    if (Load8(object + 1218) != 3 || body == kNone)
        return biped;
    // {+4 flags: 256 it has joints, +116 those, 12 bytes each, +120 how many}
    const uint32_t physics = Element(Load32(kPhysicsBodies), body, 144);
    if ((Load32(physics + 4) & 0x100) == 0)
        return biped;
    // How long ago was it? 0.8 for each second, but not more than 1
    double strength = Real(kOne);
    if (const uint32_t since = Load32(object + 1268); since != kNone)
    {
        const uint32_t time = TlsSlot(ctx, tls::kGameTimeGlobals);
        const int32_t ticks = int32_t(Load32(time + 12) - since);
        // The original leaves this number below its part of the stack; so do we
        Store64(ctx.r1.u32 - 16, uint64_t(int64_t(ticks)));
        strength = ClampToUnit(Single(Single(Single(double(ticks)) * Real(time + 8)) * Real(kFourFifths)));
    }
    // The same for all its joints {+1 (byte) kind, +8 where to find the joint, with its data at +12}
    for (uint32_t i = 0; int32_t(i) < int32_t(Load32(physics + 120)); i++)
    {
        const uint32_t entry = Load32(physics + 116) + i * 12, kind = Load8(entry + 1);
        if (kind != 1 && kind != 2)
            continue;
        // A hinge has one number for this. The other kind has three, one for each direction
        const uint32_t joint = Load32(Load32(entry + 8) + 12);
        if (kind == 1)
            StoreFloat(joint + 204, strength);
        else
            for (const uint32_t direction : {268u, 288u, 308u})
                StoreFloat(joint + direction, strength);
    }
    return biped;
})
