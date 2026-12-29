// Playing animations: starting anew, going to a certain picture, how fast one moves a character, and turning the upper body
// to where the unit aims.
//
// An animation has 30 pictures a second. While one plays, its state (52 bytes) says which animation it is, how fast it goes
// (+20), at which picture it is (+24), and what part of it is over (+28). "Overlays" are animations that are added on top: up to two at a time.
//
// H3Native/README.md explains how to read these functions; names are guesses.

#include "cseries/ppc_float.h"
#include "cseries/whole_numbers.h"
#include "game/game_state_layout.h"
#include "objects/call_helpers.h"
#include "replace.h"
#include "types/variables_program.h"

#include <cstdint>
#include <initializer_list>

H3_GAME_FUNCTION(820E0028, animation_graph_find_animation);
H3_GAME_FUNCTION(820E0278, animation_channel_event_mask_update);
H3_GAME_FUNCTION(820E09E8, animation_frame_part);
H3_GAME_FUNCTION(820E1DA0, animation_state_offset_get);
H3_GAME_FUNCTION(820E20F8, animation_movement_open);
H3_GAME_FUNCTION(820E2180, animation_channel_frame_cursor_new);
H3_GAME_FUNCTION(820E6368, short_to_real_scaled);
H3_GAME_FUNCTION(820E84A8, object_animation_find);
H3_GAME_FUNCTION(820E97A8, animation_overlay_get);
H3_GAME_FUNCTION(822FAB28, animation_state_offsets_get);
H3_GAME_FUNCTION(822FC408, animation_graph_get_animation);

namespace
{
    using namespace h3::native;
    using namespace h3::native::objects::call_helpers;
    using namespace h3::native::cseries::whole_numbers;
    using objects::Load16;
    using objects::Load32;
    using objects::Load8;
    using objects::Single;
    using objects::TlsSlot;
    using objects::ShiftBit;
    namespace ppc = cseries::ppc;
    using namespace h3::native::vars;
    namespace tls = h3::native::game::tls;

    constexpr uint32_t kTurn = 0x820249C8;  // 2 pi, a full turn
    constexpr uint32_t kFrameRate = 0x8202AF7C;  // 30.0
    constexpr uint32_t kNearMoving = 0x8279D44C;  // how near is "there", while it moves
    constexpr uint32_t kNearResting = 0x8279D450;  // how near is "there", at rest
    constexpr uint32_t kKindNames = 0x82744620;  // names of the kinds, 8 bytes for each
    constexpr uint32_t kNumbers = 0x8000;  // numbers of animations are smaller than this; everything else means "none"

    // Sets an angle at which a character aims, between its limits: the target, and the present value when that is near enough.
    //   limits: where the least and the most are; target, value: where the two go
    void SetAimAngle(uint32_t limits, uint32_t target, uint32_t value, double wanted)
    {
        const double low = Real(limits), high = Real(limits + 4), turn = Real(kTurn), small = Real(kAlmostNothing);
        double angle = wanted > low ? wanted : low;
        if (!(angle < high))
            angle = high;
        // It can turn all the way round: then the angle is simply taken
        if (ppc::Abs(Single(Single(high - low) - turn)) < small)
        {
            StoreFloat(target, angle);
            StoreFloat(value, angle);
            return;
        }
        // Else: is it a shorter way to the same angle, one turn less or more, if it can turn that far? (The original compares the square of that
        // distance with the plain distance to the first one)
        const double now = Real(value);
        double apart = ppc::Abs(Single(now - angle));
        for (double other : {Single(wanted - turn), Single(wanted + turn)})
        {
            const double distance = Single(now - other), square = Single(distance * distance);
            if (other < low || other > high || !(square < apart))
                continue;
            angle = other;
            apart = square;
        }
        // Near enough? Then it is there. While it turns, "near" is another distance than at rest
        const bool isResting = ppc::Abs(Single(Real(target) - now)) < small;
        StoreFloat(target, angle);
        if (apart < Real(isResting ? kNearResting : kNearMoving))
            StoreFloat(value, angle);
    }

    // The animation of a state {+0 graph, +8 which one}. Without one it is 0, and the original goes on all the same
    uint32_t AnimationOf(PPCContext& ctx, uint8_t* base, uint32_t state)
    {
        if (Load16(state + 10) >= kNumbers)
            return 0;
        return Call(ctx, base, animation_graph_get_animation, TagData(Load32(state)), Load32(state + 8));
    }
}

// Resets an animation's state: nothing plays.
//   In:  r3 state {+0 graph, +8 animation, +12 flags, +20 how fast it plays, +24 which picture, +28 which part of it is over, +32 two
//          animations on top and +40 how much each weighs, +46 to +50 what happens in it}
//   Out: r3 as it came
// (name unconfirmed)
H3_REPLACE_INT(820DB528, animation_state_initialize, {
    const uint32_t state = ctx.r3.u32;
    Store32(state, kNone);
    Store32(state + 4, kNone);
    Store16(state + 8, 0xFFFF);
    Store16(state + 10, 0xFFFF);
    Store16(state + 12, 0);
    Store8(state + 14, 0);
    // At normal speed, at the beginning
    Store32(state + 20, Load32(kOne));
    Store32(state + 24, Load32(kZero));
    Store32(state + 28, Load32(kZero));
    // No animations on top of others, and nothing happens
    Store32(state + 32, kNone);
    Store32(state + 36, kNone);
    for (uint32_t offset = 40; offset < 50; offset += 2)
        Store16(state + offset, 0);
    Store8(state + 50, 0);
    return state;
})

// Sets to which side the upper body should turn.
//   In:  r3 aim {+20 the present angle, +28 the target, +36 the least and the most}; f1 angle
//   Out: r3 as it came
// (name unconfirmed)
H3_REPLACE_INT(820DBB78, aim_yaw_set, {
    ppc::FlushModeOff flushModeOff(ctx);
    const uint32_t aim = ctx.r3.u32;
    SetAimAngle(aim + 36, aim + 28, aim + 20, ctx.f1.f64);
    return aim;
})

// Sets how far up or down the upper body should turn.
//   In:  r3 aim {+24 the present angle, +32 the target, +44 the least and the most}; f1 angle
//   Out: r3 as it came
// (name unconfirmed)
H3_REPLACE_INT(820DBCA0, aim_pitch_set, {
    ppc::FlushModeOff flushModeOff(ctx);
    const uint32_t aim = ctx.r3.u32;
    SetAimAngle(aim + 44, aim + 32, aim + 24, ctx.f1.f64);
    return aim;
})

// Gives which animation an animation on top is, and how much it weighs.
//   In:  r3 where to put the animation; r4 state {+32 the animations on top, +40 how much each weighs, 16 bits}; r5 which animation on top; r6
//          where to put the weight, or 0
//   Out: r3 as it came
// (name unconfirmed)
H3_REPLACE_INT(820E97A8, animation_overlay_get, {
    ppc::FlushModeOff flushModeOff(ctx);
    const uint32_t out = ctx.r3.u32, state = ctx.r4.u32, number = ctx.r5.u32, weightAt = ctx.r6.u32;
    GuestFrame frame(ctx, base, 48);
    const uint32_t onTop = state + 32 + number * 4;
    if (weightAt != 0)
    {
        // The weight is kept as a whole number of 16 bits. Without an animation it is 0
        double weight = Real(kZero);
        if (Load16(onTop + 2) < kNumbers)
        {
            Call(ctx, base, short_to_real_scaled, state + 40 + number * 2);
            weight = ctx.f1.f64;
        }
        StoreFloat(weightAt, weight);
    }
    // The animation: graph and number, 16 bits each
    Store16(out, Load16(onTop));
    Store16(out + 2, Load16(onTop + 2));
    return out;
})

// Sets how fast an animation plays, probably (state + 20). The number is kept between 0 and the last picture of the animation.
//   In:  r3 state; f1 the number
//   Out: r3 is a leftover
// (name unconfirmed)
H3_REPLACE_INT(822FCDC0, animation_state_set_frame, {
    ppc::FlushModeOff flushModeOff(ctx);
    const uint32_t state = ctx.r3.u32;
    const double wanted = ctx.f1.f64, zero = Real(kZero);
    const uint32_t home = ctx.r1.u32 + 28;
    GuestFrame frame(ctx, base, 32);
    StoreFloat(home, wanted);
    const uint32_t animation = AnimationOf(ctx, base, state), last = SignedShort(animation + 16) - 1;
    // Both limits go over the stack: not before the first picture and not after the last one
    const uint32_t least = frame.Address(0), most = frame.Address(8);
    StoreFloat(least, zero);
    Store64(most, uint64_t(int64_t(int32_t(last))));
    StoreFloat(most, Single(double(int32_t(last))));
    const double value = Real(wanted > zero ? home : least);
    StoreFloat(state + 20, value < Real(most) ? value : Real(most));
    return ctx.r3.u32;
})

// Gives how fast an animation moves a character just now: ahead, to the side, up, and how fast it turns.
//   In:  r3 state {+20 how fast it plays, +24 which picture}; r4 where to put the speed; r5 where to put the turning
//   Out: r3 is a leftover
// (name unconfirmed)
H3_REPLACE_INT(822FAF30, animation_state_velocity_get, {
    ppc::FlushModeOff flushModeOff(ctx);
    const uint32_t state = ctx.r3.u32, speedAt = ctx.r4.u32, turningAt = ctx.r5.u32;
    GuestFrame frame(ctx, base, 64);
    // Nothing plays: it stands
    Store32(turningAt, Load32(kZero));
    Copy(speedAt, kZeroVector, 12);
    if (!AnimationIsPlaying(state))
        return ctx.r3.u32;
    // How far it moves and turns from this picture to the next
    const uint32_t turning = frame.Address(0), movement = frame.Address(8), picture = ToWhole(Real(state + 24));
    Store32(turning, picture);
    // From "in one picture" to "in one second": 30 pictures, and as fast as it plays
    const double rate = Single(Real(state + 20) * Real(kFrameRate));
    Call(ctx, base, animation_state_offset_get, state, picture, movement, turning);
    for (uint32_t i = 0; i < 12; i += 4)
        StoreFloat(speedAt + i, Single(Real(movement + i) * rate));
    StoreFloat(turningAt, Single(Real(turning) * rate));
    return ctx.r3.u32;
})

// Gives around which point an animation turns a character, and how fast that point moves.
//   In:  r3 state {+24 which picture}; r4 where to put the point; r5 where to put the speed
//   Out: r3 = 1 or 0
// (name unconfirmed)
H3_REPLACE_INT(822FAA68, animation_state_pivot_get, {
    ppc::FlushModeOff flushModeOff(ctx);
    const uint32_t state = ctx.r3.u32, pointAt = ctx.r4.u32, speedAt = ctx.r5.u32;
    GuestFrame frame(ctx, base, 48);
    // Without an animation there is no such point
    if (!AnimationIsPlaying(state))
        return 0;
    const uint32_t movement = frame.Address(0);
    ctx.f1.f64 = Real(state + 24);
    if ((Call(ctx, base, animation_state_offsets_get, state, pointAt, pointAt, movement) & 0xFF) == 0)
        return 0;
    // From "in one picture" to "in one second"
    for (uint32_t i = 0; i < 12; i += 4)
        StoreFloat(speedAt + i, Single(Real(movement + i) * Real(kFrameRate)));
    return 1;
})

// Finds an object's animation by its name, for how it stands or sits now.
//   In:  r3 where to put it {graph, number}; r4 object's animations {+132 how it stands or sits}; r5 weapon's class; r6 weapon; r7 name
//   Out: r3 as it came
// (name unconfirmed)
H3_REPLACE_INT(821215C8, object_animation_find_current, {
    const uint32_t out = ctx.r3.u32, animations = ctx.r4.u32, weaponClass = ctx.r5.u32, weapon = ctx.r6.u32, name = ctx.r7.u32;
    GuestFrame frame(ctx, base, 96);
    Store16(out, 0xFFFF);
    Store16(out + 2, 0xFFFF);
    // Room for the answer, and for the words for which it is found (nobody needs those here). The ninth value goes over the stack
    const uint32_t found = frame.Address(16), foundWeapon = frame.Address(32), foundClass = frame.Address(48);
    Store32(frame.Address(4), found);
    Store32(found, kNone);
    if ((Call(ctx, base, object_animation_find, animations, Load32(animations + 132), weaponClass, weapon, name, 0, foundClass, foundWeapon) & 0xFF)
        != 0)
        Store32(out, Load32(found));
    return out;
})

// Finds an object's animation for one of four kinds of thing it can do.
//   In:  r3 where to put it {graph, number}; r4 object's animations; r5 to r7 how it stands or sits, weapon's class, weapon; r8 kind; r9 where
//          to put the animation's name
//   Out: r3 as it came
// (name unconfirmed)
H3_REPLACE_INT(821205D0, object_animation_find_kind, {
    const uint32_t out = ctx.r3.u32, animations = ctx.r4.u32, mode = ctx.r5.u32, weaponClass = ctx.r6.u32, weapon = ctx.r7.u32, kind = ctx.r8.u32,
                   nameAt = ctx.r9.u32;
    constexpr uint32_t kKinds = 4;
    GuestFrame frame(ctx, base, 96);
    // Until one is found, the answer is "none"
    Store16(out, 0xFFFF);
    Store16(out + 2, 0xFFFF);
    // What is it called? {kind, name}
    uint32_t name = kNone;
    for (uint32_t i = 0; i < kKinds; i++)
        if (Load32(kKindNames + i * 8) == kind)
        {
            name = Load32(kKindNames + i * 8 + 4);
            break;
        }
    Store32(nameAt, kNone);
    if (name == kNone)
        return out;
    // The ninth value, where to put the answer, goes over the stack. Only when there is one the caller gets the name, too
    const uint32_t foundWeapon = frame.Address(16), foundClass = frame.Address(32);
    Store32(frame.Address(4), out);
    if ((Call(ctx, base, object_animation_find, animations, mode, weaponClass, weapon, name, 0, foundClass, foundWeapon) & 0xFF) != 0)
    {
        Store32(nameAt, name);
        return out;
    }
    Store16(out, 0xFFFF);
    Store16(out + 2, 0xFFFF);
    return out;
})

// Adds 256 samples of sound to a channel: that is how sounds are mixed.
//   In:  r3 mixer {+28 its channels {how many, where}}; r4 channel; r5 samples
//   Out: r3 as it came
// (name unconfirmed)
H3_REPLACE_INT(822F8AE8, sample_block_add, {
    ppc::FlushModeOff flushModeOff(ctx);
    const uint32_t mixer = ctx.r3.u32, channel = ctx.r4.u32, samples = ctx.r5.u32;
    constexpr uint32_t kSamples = 256, kSampleBytes = 4;
    Store64(ctx.r1.u32 + 32, ctx.r5.u64);
    // No channels, or not this one: there is nothing to add to
    const uint32_t channels = Load32(mixer + 28);
    if (channels == 0 || channel >= Load32(channels))
        return mixer;
    const uint32_t mixed = Load32(channels + 4) + channel * kSamples * kSampleBytes;
    for (uint32_t i = 0; i < kSamples; i++)
    {
        // When both aren't numbers (NaN), it depends on the order which one comes out. So keep the original's: one of eight is the other way round
        const double sample = Real(samples + i * kSampleBytes), sum = Real(mixed + i * kSampleBytes);
        StoreFloat(mixed + i * kSampleBytes, Single((i & 7) == 3 ? sum + sample : sample + sum));
    }
    return mixer;
})

// Brings some inputs of an effect up to date (see effects/effect_state_writers.cpp for how that works).
//   In:  r3 inputs {+0 and +8 the sources, +20 to +52 the inputs, +60 which are up to date, +64 which are needed}; r4 which ones, one bit each
//   Out: r3 as it came
// (name unconfirmed)
H3_REPLACE_INT(82300598, script_values_refresh, {
    ppc::FlushModeOff flushModeOff(ctx);
    const uint32_t inputs = ctx.r3.u32, wanted = ctx.r4.u32;
    constexpr uint32_t kOfSecond = 0x60, kOfFirst = 0x708, kPartOfSecond = 4;  // which source they come from
    const uint32_t ready = Load32(inputs + 60), needed = Load32(inputs + 64) & ~ready & wanted, scratch = ctx.r1.u32 - 16;
    const auto CopyReal = [&](uint32_t to, uint32_t from) { StoreFloat(inputs + to, Real(from)); };
    // Only what is asked for and isn't ready yet. These three come from the second source, just as they are
    if ((needed & kOfSecond) != 0)
    {
        const uint32_t source = Load32(inputs + 8);
        CopyReal(32, source + 44);
        CopyReal(36, source + 48);
        CopyReal(40, source + 28);
    }
    // These come from the first source; one of them is a whole number, and goes over the stack
    if ((needed & kOfFirst) != 0)
    {
        const uint32_t source = Load32(inputs);
        CopyReal(24, source + 28);
        Store64(scratch, uint64_t(int64_t(int32_t(Load32(source + 40)))));
        StoreFloat(inputs + 44, Single(double(int32_t(Load32(source + 40)))));
        CopyReal(48, source + 32);
        CopyReal(52, source + 36);
    }
    // Note which ones are ready now
    Store32(inputs + 60, ready | needed);
    if ((needed & kPartOfSecond) != 0)
    {
        // The part of the present second that is over: ticks since it began, times the length of a tick
        const uint32_t clock = TlsSlot(ctx, tls::kGameTimeGlobals), ticks = Remainder(Load32(clock + 12), SignedShort(clock + 4));
        Store64(scratch, uint64_t(int64_t(int32_t(ticks))));
        StoreFloat(inputs + 20, Single(Single(double(int32_t(ticks))) * Real(clock + 8)));
    }
    return inputs;
})

// Gives what part of an animation is over at a certain picture.
//   In:  r3 animation {+16 how many pictures}; f1 picture
//   Out: f1 = 0 to 1
// (name unconfirmed)
H3_REPLACE_FLOAT(820E09E8, animation_frame_part, {
    ppc::FlushModeOff flushModeOff(ctx);
    const uint32_t animation = ctx.r3.u32;
    const double zero = Real(kZero), one = Real(kOne);
    // The pictures count from 0, so the last is one less than how many there are. That number goes over the stack
    const uint32_t last = SignedShort(animation + 16) - 1;
    Store64(ctx.r1.u32 - 16, uint64_t(int64_t(int32_t(last))));
    // Only one picture: it is over already
    if (!(Single(double(int32_t(last))) > zero))
        return one;
    const double part = Single(ctx.f1.f64 / Single(double(int32_t(last))));
    return !(part > zero) ? zero : part < one ? part : one;
})

// Goes to a certain picture of an animation, and notes what happens there.
//   In:  r3 state {+12 flags: 2 it begins again, +24 picture, +28 which part of it is over, +50 flags}; f1 picture
//   Out: r3 is a leftover
// (name unconfirmed)
H3_REPLACE_INT(820EDAF8, animation_state_seek, {
    ppc::FlushModeOff flushModeOff(ctx);
    const uint32_t state = ctx.r3.u32;
    constexpr uint32_t kBeginsAgain = 2, kAtEnd = 2, kIsOver = 4, kWasSet = 8 | 16;
    const double wanted = ctx.f1.f64, zero = Real(kZero);
    GuestFrame frame(ctx, base, 32);
    const uint32_t animation = AnimationOf(ctx, base, state), last = SignedShort(animation + 16) - 1;
    Store64(frame.Address(0), uint64_t(int64_t(int32_t(last))));
    // Not before the first and not after the last picture
    const double most = Single(double(int32_t(last))), notBefore = wanted > zero ? wanted : zero, picture = notBefore < most ? notBefore : most;
    StoreFloat(state + 24, picture);
    ctx.f1.f64 = picture;
    Call(ctx, base, animation_frame_part, animation);
    StoreFloat(state + 28, ctx.f1.f64);
    // Which of its moments are over, and which are still to come?
    Call(ctx, base, animation_channel_event_mask_update, state, 0);
    Call(ctx, base, animation_channel_event_mask_update, state, 1);
    uint32_t flags = Load8(state + 50);
    if (!(most > Real(state + 24)))
    {
        // At the end
        Store32(state + 28, Load32(kOne));
        flags = (Load16(state + 12) & kBeginsAgain) != 0 ? (flags | kAtEnd) & ~kIsOver : flags | kAtEnd | kIsOver;
    }
    Store8(state + 50, flags | kWasSet);
    return ctx.r3.u32;
})

// Prepares reading how an animation moves a character.
//   In:  r3 graph; r4 animation {graph, number}; r5 where to put what is needed for reading (12 bytes)
//   Out: r3 = 1, or 0 when it doesn't move the character
// (name unconfirmed)
H3_REPLACE_INT(820E20F8, animation_movement_open, {
    const uint32_t graph = ctx.r3.u32, animation = ctx.r4.u32, out = ctx.r5.u32;
    Store32(ctx.r1.u32 + 28, animation);
    GuestFrame frame(ctx, base, 32);
    if ((animation & 0xFFFF) >= kNumbers)
        return 0;
    // Where is the animation, and what describes it?
    const uint32_t dataAt = frame.Address(0), entryAt = frame.Address(4);
    Store32(dataAt, 0);
    Store32(entryAt, 0);
    Call(ctx, base, animation_graph_find_animation, graph, animation, dataAt, entryAt);
    // Without its data there is nothing to read
    if (Load32(dataAt) == 0 || Load32(entryAt) == 0)
        return 0;
    return Call(ctx, base, animation_channel_frame_cursor_new, Load32(dataAt), Load32(entryAt), out);
})

// Prepares reading how an animation on top of another moves a character.
//   In:  r3 state; r4 which one of those on top; r5 where to put what is needed for reading (12 bytes)
//   Out: r3 = 1, or 0 when it doesn't move the character
// (name unconfirmed)
H3_REPLACE_INT(820FE170, animation_overlay_movement_open, {
    const uint32_t state = ctx.r3.u32, number = ctx.r4.u32, out = ctx.r5.u32;
    GuestFrame frame(ctx, base, 48);
    // Which animation is it? Its weight isn't used here
    const uint32_t animation = frame.Address(0), weight = frame.Address(4);
    Call(ctx, base, animation_overlay_get, animation, state, number, weight);
    const uint32_t graph = TagData(Load32(state));
    if (Load16(animation + 2) >= kNumbers || graph == 0)
        return 0;
    return Call(ctx, base, animation_movement_open, graph, Load32(animation), out);
})
