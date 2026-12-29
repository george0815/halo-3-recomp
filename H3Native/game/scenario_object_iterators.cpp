// Going through all joints of a physics model, and a few other small functions: two large buffers, the end of
// a game, and notes about effects.
//
// A physics model says of which solid parts an object is made, and which joints hold them together. It has a list for each kind of joint.
//
// H3Native/README.md explains how to read these functions; names are guesses.

#include "cseries/data_array.h"
#include "cseries/ppc_float.h"
#include "game/game_state_layout.h"
#include "objects/call_helpers.h"
#include "replace.h"
#include "types/variables_drawing.h"
#include "types/variables_levels.h"
#include "types/variables_objects.h"
#include "types/variables_program.h"

#include <cstdint>

H3_GAME_FUNCTION(820CC4B8, physics_work_memory_release);
H3_GAME_FUNCTION(8219B440, game_save_try_next_place);
H3_GAME_FUNCTION(821C0CC8, physics_model_joint_list_get);
H3_GAME_FUNCTION(821C0D78, physics_model_joint_get);
H3_GAME_FUNCTION(8221E910, pair_list_add);
H3_GAME_FUNCTION(8258E090, memory_copy);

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
    namespace tls = h3::native::game::tls;

    constexpr uint32_t kDefaultsReady = 0x8319AFEC;  // whether the usual joint is made
    constexpr uint32_t kDefaultJoint = 0x827C5F90;  // the usual joint, which stands for a chain: not moved, not turned
    constexpr uint32_t kIdentityMatrix = 0x8203AAC8;  // a matrix that changes nothing: size 1, not turned, not moved
    constexpr uint32_t kBuffers = 0x82897E00;  // buffers, 12 bytes each; the first byte says whether it is free
    constexpr uint32_t kBufferBytes = 0x64000;
    constexpr uint32_t kRealSix = 0x820397E4;  // 6.0

    constexpr uint32_t kLocationUpdateCount = 0x828C4034;  // how many places of effects have changed

    // The model has a list for each kind of joint: where it is in the model's data, and how large an entry is. The kinds are
    // hinges, limited hinges, shoulders, springs, balls, slides, and chains (they join more than two parts)
    struct JointList
    {
        uint32_t offset, bytes;
    };
    constexpr uint32_t kChain = 6;  // the last kind
    constexpr JointList kJointLists[7] = { { 276, 120 }, { 348, 132 }, { 288, 148 }, { 372, 124 }, { 360, 120 }, { 384, 132 },
        { 64, 24 } };
}

// Gives a joint of a physics model.
//   In:  r3 the physics model; r4 {kind: 0 hinge, 1 limited hinge, 2 shoulder, 3 spring, 4 ball, 5 slide, 6 chain; +2 number}
//   Out: r3 = address, or 0 when there is none
// (name unconfirmed)
H3_REPLACE_INT(821C0D78, physics_model_joint_get, {
    const uint32_t model = ctx.r3.u32, which = ctx.r4.u32;
    GuestFrame frame(ctx, base, 48);
    // The first call makes the joint that stands for all chains: it moves nothing, and joins no parts
    const uint32_t isReady = Load32(kDefaultsReady);
    if ((isReady & 1) == 0)
    {
        Store32(kDefaultsReady, isReady | 1);
        Call(ctx, base, memory_copy, kDefaultJoint + 8, kIdentityMatrix, 52);
        Call(ctx, base, memory_copy, kDefaultJoint + 60, kIdentityMatrix, 52);
        Store16(kDefaultJoint + 112, 0xFFFF);
        Store16(kDefaultJoint + 114, 0);
    }
    // Which list, and is there one with this number in it?
    const uint32_t elementBytes = frame.Address(0), list = Call(ctx, base, physics_model_joint_list_get, model, which, elementBytes);
    const int32_t index = Short(which + 2);
    if (index >= int32_t(Load32(list)))
        return 0;
    return Load16(which) == kChain ? kDefaultJoint : uint32_t(index) * Load32(elementBytes) + Load32(list + 4);
})

// Gives the list for a kind of joint in a physics model.
//   In:  r3 the physics model; r4 where the kind is; r5 where to put how large each element is
//   Out: r3 = address of the list
// (name unconfirmed)
H3_REPLACE_INT(821C0CC8, physics_model_joint_list_get, {
    const uint32_t model = ctx.r3.u32, which = ctx.r4.u32, elementBytesOut = ctx.r5.u32;
    // (There are no other kinds; the original would jump to a random place)
    const JointList& list = kJointLists[Load16(which) <= kChain ? Load16(which) : kChain];
    Store32(elementBytesOut, list.bytes);
    return model + list.offset;
})

// Begins to go through all joints of a physics model.
//   In:  r3 cursor {+0 the physics model, +4 kind, +6 number}
//   Out: r3 = address of the first one, or 0 when there is none
// (name unconfirmed)
H3_REPLACE_INT(821C0BE8, physics_model_joint_iterator_first, {
    const uint32_t cursor = ctx.r3.u32;
    GuestFrame frame(ctx, base, 32);
    // The first of the first kind
    const uint32_t which = cursor + 4;
    Store16(which, 0);
    Store16(which + 2, 0);
    uint32_t joint = Call(ctx, base, physics_model_joint_get, Load32(cursor), which);
    // None of this kind: go on to the next kind
    while (joint == 0 && Short(which) < int32_t(kChain))
    {
        Store16(which + 2, 0);
        Store16(which, Load16(which) + 1);
        joint = Call(ctx, base, physics_model_joint_get, Load32(cursor), which);
    }
    return joint;
})

// Goes on to the next joint of a physics model.
//   In:  r3 cursor {+0 the physics model, +4 kind, +6 number}
//   Out: r3 = address, or 0 at the end
// (name unconfirmed)
H3_REPLACE_INT(821C0C58, physics_model_joint_iterator_next, {
    const uint32_t cursor = ctx.r3.u32;
    GuestFrame frame(ctx, base, 32);
    // The next number
    const uint32_t which = cursor + 4;
    Store16(which + 2, Load16(which + 2) + 1);
    uint32_t joint = Call(ctx, base, physics_model_joint_get, Load32(cursor), which);
    // None: go on to the next kind. The original stops one kind earlier than above, so chains only come up when it begins with them
    while (joint == 0 && Short(which) < int32_t(kChain) - 1)
    {
        Store16(which + 2, 0);
        Store16(which, Load16(which) + 1);
        joint = Call(ctx, base, physics_model_joint_get, Load32(cursor), which);
    }
    return joint;
})

// Gives one of two large buffers (400 KB) to somebody who needs a lot of memory for a short time.
//   Out: r3 = address, or 0 when both are in use
// (name unconfirmed)
H3_REPLACE_INT(820CC3B8, shared_buffer_take, {
    GuestFrame frame(ctx, base, 48);
    constexpr uint32_t kBufferCount = 2, kBufferSize = 12;  // {+0 in use, +4 address, +8 bytes}
    // The first call sets them up
    if (Load8(kSharedBuffersAreReady + 1) == 0)
    {
        // They lie in the memory that the physics works with: somebody has it, so take it back
        const uint32_t isTaken = Load32(kPhysicsMemory + 0x3AB9A0) != 0;
        Store8(kSharedBuffersAreReady, isTaken);
        if (isTaken != 0)
            Call(ctx, base, physics_work_memory_release);
        // One behind the other, and both are free
        for (uint32_t i = 0; i < kBufferCount; ++i)
        {
            const uint32_t buffer = kBuffers + i * kBufferSize;
            Store8(buffer, 0);
            Store32(buffer + 8, kBufferBytes);
            Store32(buffer + 4, kPhysicsMemory + 0x3B0000 - 18000 + i * kBufferBytes);
        }
        Store8(kSharedBuffersAreReady + 1, 1);
    }
    // Take the first one that is free
    for (uint32_t i = 0; i < kBufferCount; ++i)
    {
        const uint32_t buffer = kBuffers + i * kBufferSize;
        if (Load8(buffer) != 0)
            continue;
        Store8(buffer, 1);
        return Load32(buffer + 4);
    }
    return 0;
})

// Notes that a game is won or over (or not any more). Six seconds later it ends.
//   In:  r3 1 over, 0 not
//   Out: r3 as it came, or what the last call leaves there
// (name unconfirmed)
H3_REPLACE_INT(821194D8, game_over_latch_set, {
    const uint32_t isOver = ctx.r3.u32;
    GuestFrame frame(ctx, base, 16);
    ppc::FlushModeOff flushModeOff(ctx);
    const uint32_t game = TlsSlot(ctx, tls::kGameGlobals), isNoted = game + 63521;
    if (!True(isOver))
    {
        // Not any more
        if (Load8(isNoted) != 0)
            Store8(isNoted, 0);
        return isOver;
    }
    if (Load8(isNoted) != 0)
        return isOver;
    // In how many ticks it ends: six seconds times the ticks in a second, plus a half to round to the nearest
    const uint32_t ticksPerSecond = Load16(TlsSlot(ctx, tls::kGameTimeGlobals) + 4);
    Store8(isNoted, 1);
    Store64(frame.Address(0), uint64_t(int64_t(int16_t(ticksPerSecond))));
    Store32(game + 65536 - 2012, uint32_t(ppc::Fctiwz(Single(ToReal(Signed16(ticksPerSecond)) * Real(kRealSix) + Real(kHalf)))));
    // If games end quickly one after the other, something is wrong with the map: then this goes on to the next one
    return Call(ctx, base, game_save_try_next_place);
})

// Notes that something is used, so that it is loaded in time later. Each one is only noted once.
//   In:  r3 notes; r4 number, or NONE; r5 1 or 0: which of two kinds
//   Out: r3 is what the original leaves there
// (name unconfirmed)
H3_REPLACE_INT(8221CE40, used_code_add, {
    const uint32_t uses = ctx.r3.u32, number = ctx.r4.u32, kind = ctx.r5.u32;
    if (number == kNone)
        return uses;
    // How often, all in all?
    Store32(uses + 8, Load32(uses + 8) + 1);
    const uint32_t group = Load32(uses + 24592);
    if (group != kNone)
    {
        // Into the list of the group. The lists of all groups lie one after the other
        const uint32_t lists = Load32(Load32(uses + 4) + 4);
        if (lists == 0)
            return 0;
        // {+4 how many, +6 the first one}. The first entry of this group: its list begins here
        const uint32_t place = lists + 0xB0000 - 8132 + group * 8;
        if (Load16(place + 6) == 0xFFFF)
            Store16(place + 6, Load32(lists + 0x40000 + 8240));
        return Call(ctx, base, pair_list_add, lists, Signed16(Load16(place + 6)), place + 4, number, kind);
    }
    // No group is being noted: one bit for each number of each kind. ">> 5" finds the word (32 bits in each), "& 31" the bit
    const uint32_t which = (number * 2 + (kind == 1 ? 0 : 1)) & 0xFFFF, word = uses + 16 + (which >> 5) * 4, bit = 1u << (which & 31);
    if ((Load32(word) & bit) == 0)
        Store32(uses + 12, Load32(uses + 12) + 1);
    Store32(word, Load32(word) | bit);
    return uses;
})

// Notes that a place where an effect plays has moved. It is put right later, all in one go; 128 at most.
//   In:  r3 message {+20 flags, +24 place, +28 matrix}
//   Out: r3 = where the copy is, or as it came when it isn't noted
// (name unconfirmed)
H3_REPLACE_INT(822382E8, effect_location_update_queue, {
    const uint32_t message = ctx.r3.u32;
    constexpr uint32_t kMostSteps = 128, kStepBytes = 56;  // {+0 the next one of the same place, +2 a flag, +4 matrix}
    GuestFrame frame(ctx, base, 32);
    // Does the place still exist, and is there room?
    const uint32_t place = cseries::DatumTryAndGet(TlsSlot(ctx, tls::kEffectLocations), Load32(message + 24)), count = Load32(kLocationUpdateCount);
    if (place == 0 || count >= kMostSteps)
        return message;
    const bool flag = (Load32(message + 20) & 16) != 0;
    const uint32_t first = Load32(place + 4), step = kEffectSteps + count * kStepBytes;
    Store32(kLocationUpdateCount, count + 1);
    // All changes of the same place form a list. This is the first one, or it goes behind the last
    if (first == kNone)
        Store32(place + 4, count);
    else
    {
        uint32_t last = first;
        while (Load16(kEffectSteps + last * kStepBytes) != 0xFFFF)
            last = SignedShort(kEffectSteps + last * kStepBytes);
        Store16(kEffectSteps + last * kStepBytes, count);
    }
    // A matrix has 13 numbers with 4 bytes each
    const uint32_t copy = Call(ctx, base, memory_copy, step + 4, message + 28, 52);
    Store16(step, 0xFFFF);
    Store16(step + 2, flag ? Load16(step + 2) | 1 : Load16(step + 2) & ~1u);
    return copy;
})
