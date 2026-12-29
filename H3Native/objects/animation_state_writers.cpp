// Finding the right animation for what an object does, and playing overlays: animations that are put on top of others, such
// as leaning into a turn, or wheels that turn.
//
// An animation is looked up with four words (string ids): how it moves ("combat", "crouch"...), the class of its weapon,
// the weapon itself, and the action ("reload"). If there is none for a word, "any" is tried.
//
// The functions they call can only write to a buffer on the stack (a GuestFrame); it is copied from there.
// H3Native/README.md explains how to read these functions; names are guesses.

#include "cseries/ppc_float.h"
#include "game/game_state_layout.h"
#include "objects/call_helpers.h"
#include "replace.h"
#include "types/string_names.h"
#include "types/variables_program.h"
#include "types/variables_sound.h"

#include <cstdint>

namespace names = h3::native::names;  // the game's own names for parts, animations and values

H3_GAME_FUNCTION(820E6368, short_to_real_scaled);
H3_GAME_FUNCTION(820E8710, object_animation_modes_resolve);
H3_GAME_FUNCTION(820E8850, animation_table_find);
H3_GAME_FUNCTION(820E88E0, animation_graph_lookup_8);
H3_GAME_FUNCTION(820E8A20, animation_graph_search_next);
H3_GAME_FUNCTION(820E95C8, animation_overlay_step);
H3_GAME_FUNCTION(820E97A8, animation_overlay_get);
H3_GAME_FUNCTION(820E9830, animation_get_blend_rate_and_weight);
H3_GAME_FUNCTION(822FC408, animation_graph_get_animation);
H3_GAME_FUNCTION(822FC468, animation_graph_find_mode_class);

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

    constexpr uint32_t kAny = names::kAny;
    constexpr uint32_t kRealQuarter = 0x82033BC0;  // 0.25
    constexpr uint32_t kRateRange = 0x8203385C;  // 0.2
    constexpr uint32_t kRateLeast = 0x82022510;  // 0.8
    constexpr uint32_t kFractionSource = 0x8200099C;  // 8192.0
    constexpr uint32_t kThousand = 0x820336F0;  // 1000.0
}

// Lets an overlay go a bit further in the direction where it should be, so that it doesn't jump.
//   In:  r3 overlay {+20 speed, +40 how far}; r4 direction; r6 a flag that is passed on; f1 how much of the way
//   Out: r3 = 1 when it plays, else 0
// (name unconfirmed)
H3_REPLACE_INT(820E95C8, animation_overlay_step, {
    const uint32_t state = ctx.r3.u32, direction = ctx.r4.u32, way = ctx.r6.u32;
    constexpr uint32_t kIsHeld = 0x20;
    GuestFrame frame(ctx, base, 96);
    ppc::FlushModeOff flushModeOff(ctx);
    const double asked = ctx.f1.f64;
    const auto Stop = [&] {
        Store16(state + 40, 0);
        return 0u;
    };
    if (!AnimationIsPlaying(state))
        return Stop();
    // It has to have more than one picture, and a second one to go to
    const uint32_t animation = Call(ctx, base, animation_graph_get_animation, TagData(Load32(state)), Load32(state + 8));
    if (animation == 0 || Load8(animation + 19) == 0 || Load16(state + 34) >= 0x8000)
        return Stop();
    if ((Load8(state + 50) & kIsHeld) != 0)
        return 1;
    // How far to go in this tick: a quarter of the way, if not told otherwise
    const double one = Real(kOne), part = asked > Real(kZero) ? asked < one ? asked : one : Real(kRealQuarter);
    // Where should it be, and how fast should it play?
    const uint32_t graph = TagData(Load32(state)), handle = Load32(state + 8), shareAt = frame.Address(0), speedAt = frame.Address(4),
                   secondAt = frame.Address(8);
    const uint32_t second = Load32(Call(ctx, base, animation_overlay_get, secondAt, state, 0, speedAt));
    Call(ctx, base, animation_get_blend_rate_and_weight, graph, handle, second, direction, way, shareAt, speedAt);
    // Where is it now? Go a part of the way
    Call(ctx, base, short_to_real_scaled, state + 40);
    const double before = ctx.f1.f64, share = Single(Single(Real(shareAt) - before) * part + before);
    // The first call makes the factor from "0 to 1" to "0 to 8192"
    const uint32_t isMade = Load32(kFractionScaleGuard);
    if ((isMade & 1) == 0)
    {
        Store32(kFractionScaleGuard, isMade | 1);
        StoreFloat(kFractionScale, Real(kFractionSource));
    }
    const uint32_t weight = ToWhole(Single(Real(kFractionScale) * share));
    Store64(secondAt, uint64_t(int64_t(int32_t(weight))));  // the original converts it there
    Store16(state + 40, weight);
    Store16(state + 42, 0);
    // The same part of the way for its speed, but it never stands still
    const double speedBefore = Real(state + 20), speed = Single(Single(Real(speedAt) - speedBefore) * part + speedBefore),
                 least = Real(kAlmostNothing);
    StoreFloat(state + 20, speed > least ? speed : least);
    return 1;
})

// Finds an animation by its name, first for exactly these words, then with "any" for more and more of them.
//   In:  r3 where to put the handle; r4 graph; r5 to r7 words, NONE for "any"; r8 name
//   Out: r3 as it came
// (name unconfirmed)
H3_REPLACE_INT(821214B0, animation_search_modes, {
    const uint32_t out = ctx.r3.u32, graph = ctx.r4.u32, mode = ctx.r5.u32, weaponClass = ctx.r6.u32, weapon = ctx.r7.u32, name = ctx.r8.u32;
    GuestFrame frame(ctx, base, 96);
    const auto OrAny = [](uint32_t word) { return word == kNone ? kAny : word; };
    Store32(out, kNone);
    // A cursor for the search: what to look for, and that it is at the beginning
    const uint32_t handle = frame.Address(0), foundWeapon = frame.Address(4), foundClass = frame.Address(8), foundMode = frame.Address(12),
                   cursor = frame.Address(16);
    const uint32_t search[] = {graph, OrAny(mode), OrAny(weaponClass), OrAny(weapon), 0, 0, 0};
    for (uint32_t i = 0; i < 7; ++i)
        Store32(cursor + i * 4, search[i]);
    Store32(foundMode, kNone);
    Store32(foundClass, kNone);
    Store32(foundWeapon, kNone);
    // Try one list after the other, the best one first, until one has the name
    uint32_t list = Call(ctx, base, animation_graph_search_next, cursor, foundMode, foundClass, foundWeapon);
    while (Load16(out + 2) >= 0x8000 && list != 0)
    {
        const uint32_t entry = Call(ctx, base, animation_table_find, list + 16, name, 8);
        Store32(handle, entry != 0 ? Load32(entry + 4) : kNone);
        Store32(out, Load32(handle));
        if (Load16(out + 2) >= 0x8000)
            list = Call(ctx, base, animation_graph_search_next, cursor, foundMode, foundClass, foundWeapon);
    }
    return out;
})

// Finds the animation for what an object does, and tells for which words it was found.
//   In:  r3 object; r4 to r6 words; r7 action; r8 flags: 2 "idle" is good enough, 4 it is enough when there is
//        anything for these words; r9 where to put the words asked for; r10 where to put the words found; on the
//        stack: where to put the handle
//   Out: r3 = 1 or 0
// (name unconfirmed)
H3_REPLACE_INT(820E84A8, object_animation_find, {
    const uint32_t object = ctx.r3.u32, mode = ctx.r4.u32, weaponClass = ctx.r5.u32, weapon = ctx.r6.u32, action = ctx.r7.u32, flags = ctx.r8.u32,
                   words = ctx.r9.u32, found = ctx.r10.u32;
    constexpr uint32_t kIdleIsEnough = 2, kAnythingIsEnough = 4;
    const uint32_t out = Load32(ctx.r1.u32 + 84);  // the ninth argument, which lies on the stack
    GuestFrame frame(ctx, base, 128);
    const uint32_t graph = TagData(Load32(object + 124)), handleAt = frame.Address(16);
    // The object can use other words than those asked for (a weapon can count as another one)
    Call(ctx, base, object_animation_modes_resolve, object, mode, weaponClass, weapon, action, words);
    Copy(found, words, 16);
    // Looks for one action
    const auto Find = [&](uint32_t which) {
        Store32(frame.Address(4), found + 8);  // also an argument on the stack
        const uint32_t handle =
            Call(ctx, base, animation_graph_lookup_8, handleAt, graph, Load32(words), Load32(words + 4), Load32(words + 8), which, found, found + 4);
        Store32(out, Load32(handle));
        return Load16(out + 2) < 0x8000;
    };
    // First the action itself, then "idle"
    if (Find(Load32(words + 12)))
        return 1;
    if ((flags & kIdleIsEnough) != 0 && Find(names::kIdle))
    {
        Store32(found + 12, names::kIdle);
        return 1;
    }
    if ((flags & kAnythingIsEnough) == 0)
        return 0;
    // Neither: is there anything at all for these words? Else put in "any", from the last word to the first
    const auto Has = [&](uint32_t list, uint32_t word) { return list != 0 && Call(ctx, base, animation_table_find, list + 4, word, 52) != 0; };
    const uint32_t firstWord = Load32(words), pairs[][2] = {{firstWord, Load32(words + 4)}, {firstWord, kAny}, {kAny, kAny}};
    for (uint32_t i = 0; i < 3; ++i)
    {
        const uint32_t list = Call(ctx, base, animation_graph_find_mode_class, graph, pairs[i][0], pairs[i][1]);
        const bool isExact = i < 2 && Has(list, Load32(words + 8));
        if (!isExact && !Has(list, kAny))
            continue;
        // Note which words had to be "any"
        if (i == 2)
            Store32(found, kAny);
        if (i >= 1)
            Store32(found + 4, kAny);
        if (!isExact)
            Store32(found + 8, kAny);
        return 1;
    }
    if (action != names::kUserAnimation)
        return 0;
    // Animations of scripts always count as found
    Store32(found, names::kCombat);
    Store32(found + 4, kAny);
    Store32(found + 8, kAny);
    Store32(found + 12, names::kUserAnimation);
    return 1;
})

// Lets a sound that is asked for again and again go on step by step: a different version when it comes often.
//   In:  r3 sound; r4 where to put the step, NONE when the sound has no steps
//   Out: r3 = 1 when the present step is still going on, else 0
// (name unconfirmed)
H3_REPLACE_INT(821A3FD0, tag_sequence_update, {
    const uint32_t sound = ctx.r3.u32, stepOut = ctx.r4.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    constexpr uint32_t kSequenceBytes = 36, kStepBytes = 16;
    // {+0 steps, +4 {.., +2 it can go on, +4 seconds, +8 limit, +12 by how much it goes up}, +12 counters, +16 the counters, +24 the present step,
    // +28 the last call, +32 when the step is over}
    const int32_t which = Byte(TagData(sound) + 16);
    const uint32_t sequence = which == -1 ? 0 : Load32(Load32(kSoundTags) + 164) + uint32_t(which) * kSequenceBytes;
    if (sequence == 0)
    {
        Store32(stepOut, kNone);
        return 0;
    }
    // The present time, in milliseconds. Is the step over?
    const uint32_t now = Load32(Load32(kSoundSystem) + 168);
    if (int32_t(Load32(sequence + 32)) <= int32_t(now))
    {
        Store32(sequence + 32, 0);
        Store32(sequence + 24, kNone);
    }
    // Each step has a counter that goes down with time
    const uint32_t passed = now - Load32(sequence + 28);
    for (uint32_t i = 0; int32_t(i) < int32_t(Load32(sequence + 12)); ++i)
    {
        const uint32_t counter = Load32(sequence + 16) + i * 4;
        const int32_t left = int32_t(Load32(counter) - passed);
        Store32(counter, left < 0 ? 0 : left);
    }
    // And up with each call. When it is over its limit, go on to the next step
    uint32_t step = 0;
    for (; int32_t(step) < int32_t(Load32(sequence)); ++step)
    {
        const uint32_t counter = Load32(sequence + 16) + step * 4, entry = Load32(sequence + 4) + step * kStepBytes,
                       sum = Load32(entry + 12) + Load32(counter);
        Store32(counter, sum);
        if (Short(entry + 2) <= 0 || int32_t(sum) < int32_t(Load32(entry + 8)) || int32_t(step) >= int32_t(Load32(sequence) - 1))
            break;
        Store32(counter, 0);
    }
    // A step can't be followed by a lower one before its time is over
    const int32_t present = int32_t(Load32(sequence + 24));
    Store32(stepOut, step);
    const bool goesOn = int32_t(step) <= present && int32_t(now) < int32_t(Load32(sequence + 32));
    if (int32_t(step) >= present && !goesOn)
    {
        // A new step: until when does it go on?
        Store32(sequence + 24, step);
        const double seconds = Real(Load32(sequence + 4) + step * kStepBytes + 4);
        Store64(ctx.r1.u32 - 32, uint64_t(int64_t(int32_t(now))));  // The original leaves this on the stack too
        Store32(sequence + 32, ToWhole(Single(seconds * Real(kThousand) + ToReal(now))));
    }
    Store32(sequence + 28, now);
    return goesOn;
})

// Plays an animation of moving as fast as the object moves in the direction the animation is made for.
//   In:  r3 animation on top {+20 speed, +40 how far}; r4 direction, 1 long at full speed; r6 a flag that is passed
//        on; f1 how much of the way in one tick
//   Out: r3 = 1 when it plays, else 0
// (name unconfirmed)
H3_REPLACE_INT(820E9398, animation_movement_rate_update, {
    const uint32_t state = ctx.r3.u32, movement = ctx.r4.u32, way = ctx.r6.u32;
    constexpr uint32_t kIsHeld = 0x20;
    GuestFrame frame(ctx, base, 64);
    ppc::FlushModeOff flushModeOff(ctx);
    const double part = ctx.f1.f64, zero = Real(kZero), one = Real(kOne);
    const auto Stop = [&] {
        Store16(state + 40, 0);
        return 0u;
    };
    if (!AnimationIsPlaying(state))
        return Stop();
    const uint32_t animation = Call(ctx, base, animation_graph_get_animation, TagData(Load32(state)), Load32(state + 8));
    if (animation == 0 || Load8(animation + 19) == 0)
        return Stop();
    // How much of the movement goes in the direction that the animation is made for? 0 to 1
    const double x = Real(movement), y = Real(movement + 4), z = Real(movement + 8);
    const double ownX = Real(animation + 116), ownY = Real(animation + 120), ownZ = Real(animation + 124);
    double along = Single(ownX * x + Single(ownY * y + Single(ownZ * z)));
    if (!(along > zero))
        along = zero;
    // (For the upper limit the original adds them up in another order)
    else if (!(Single(x * ownX + Single(ownZ * z + Single(ownY * y))) < one))
        along = one;
    // With a second animation it lies on top: hand over the speed that this gives
    if (Load16(state + 34) < 0x8000)
    {
        // Units in a second = units in a tick, times ticks in a second, times how much of it goes this way
        const uint32_t ticksPerSecond = SignedShort(TlsSlot(ctx, tls::kGameTimeGlobals) + 4), direction = frame.Address(0);
        Store64(direction, uint64_t(int64_t(int32_t(ticksPerSecond))));
        const double speed = Single(Single(ToReal(ticksPerSecond) * Real(animation + 128)) * along);
        StoreFloat(direction, Single(ownX * speed));
        StoreFloat(direction + 4, Single(ownY * speed));
        StoreFloat(direction + 8, Single(ownZ * speed));
        ctx.f1.f64 = part;
        const uint32_t plays = Call(ctx, base, animation_overlay_step, state, direction, 0, way);
        if (!True(plays))
            Store16(state + 40, 0);
        return plays;
    }
    if ((Load8(state + 50) & kIsHeld) != 0)
        return Stop();
    // Else just let it play faster or slower, 0.8 to 1 times its speed; go there a quarter of the way in each tick, if not told otherwise
    const double before = Real(state + 20), least = Real(kAlmostNothing), wanted = Single(along * Real(kRateRange) + Real(kRateLeast));
    const double speed = Single(Single(wanted - before) * (part > zero ? part : Real(kRealQuarter)) + before);
    StoreFloat(state + 20, speed > least ? speed : least);
    return 1;
})
