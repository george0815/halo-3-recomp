// How an object's animation state changes, and how animations are looked up.
//
// An animation "state" says what is playing: which animation, at which frame, how fast. An animation graph is the tag with
// all animations of a model. They are found in it step by step: by mode ("crouch"), by class of weapon ("rifle"), by the
// weapon itself, and at last by what is done ("fire"). For each step a graph can also have an entry "any" (200), that is
// taken when there is none for the wanted one.
// H3Native/README.md explains how to read these functions; names are guesses.

#include "cseries/ppc_float.h"
#include "game/game_state_layout.h"
#include "objects/call_helpers.h"
#include "replace.h"
#include "types/string_names.h"
#include "types/variables_levels.h"
#include "types/variables_program.h"

#include <cstdint>

namespace names = h3::native::names;  // the game's own names for parts, animations and values

H3_GAME_FUNCTION(820DB528, animation_state_initialize);
H3_GAME_FUNCTION(820DBF90, animation_channel_record_update);
H3_GAME_FUNCTION(820DCFC8, animation_state_moves_on);
H3_GAME_FUNCTION(820DD230, animation_state_compare_15);
H3_GAME_FUNCTION(820E8850, animation_table_find);
H3_GAME_FUNCTION(820E8A20, animation_graph_search_next);
H3_GAME_FUNCTION(820F11C8, real_drive_toward_limit);
H3_GAME_FUNCTION(82300598, script_values_refresh);
H3_GAME_FUNCTION(82377030, byte_quads_average);

namespace
{
    using namespace h3::native;
    using namespace h3::native::objects::call_helpers;
    using objects::Load16;
    using objects::Load32;
    using objects::Load8;
    using objects::Single;
    namespace ppc = cseries::ppc;
    using namespace h3::native::vars;

    constexpr uint32_t kRealMinusOne = 0x82032938;  // -1.0
    constexpr uint32_t kScaleInitial = 0x820332B0;  // 256.0
    constexpr uint32_t kRealOver8192 = 0x82000A04;  // 1 / 8192
    constexpr uint32_t kFractionMaximum = 0x82000A40;  // 127.0
}

// Empties an animation state: nothing plays.
//   In:  r3 state
//   Out: r3 as it came
// (name unconfirmed)
H3_REPLACE_INT(820DB4C8, animation_state_record_clear, {
    const uint32_t state = ctx.r3.u32;
    Store8(state + 15, 0xFF);
    Store8(state + 16, 0);
    Store8(state + 17, 1);
    // The original sets the rest itself first, to the same values
    return Call(ctx, base, animation_state_initialize, state);
})

// Lets a number that changes smoothly, such as a weight of a mixing board, begin to go to one of its goals. smooth_number_update moves it.
//   In:  r3 the number; r4 which goal (see mixing_boards.h: 1 nothing, 2 half, 3 all); r5 along which curve, 0 to 6; f1 in how many
//        seconds, 127 at most. If it goes there already, only a shorter time counts
//   Out: r3 as it came
// (name unconfirmed)
H3_REPLACE_INT(820DBED0, smooth_number_set_goal, {
    const uint32_t number = ctx.r3.u32, goal = ctx.r4.u32, curve = ctx.r5.u32;
    constexpr int32_t kLastCurve = 6;
    GuestFrame frame(ctx, base, 32);
    ppc::FlushModeOff flushModeOff(ctx);
    const uint32_t limited = int32_t(curve) <= 0 ? 0 : int32_t(curve) < kLastCurve ? curve : uint32_t(kLastCurve);
    const double zero = Real(kZero), most = Real(kFractionMaximum), seconds = ctx.f1.f64 > zero ? ctx.f1.f64 < most ? ctx.f1.f64 : most : zero;
    // Times 256, so that it fits into a whole number. The first call makes that factor
    const uint32_t isMade = Load32(kTimeScaleGuard);
    if ((isMade & 1) == 0)
    {
        Store32(kTimeScaleGuard, isMade | 1);
        StoreFloat(kTimeScale, Real(kScaleInitial));
    }
    const uint32_t time = ToWhole(Single(Real(kTimeScale) * seconds));
    Store64(frame.Address(8), uint64_t(int64_t(int32_t(time))));  // the original converts it there
    Store16(frame.Address(0), time);
    return Call(ctx, base, animation_channel_record_update, number, goal, limited, frame.Address(0));
})

// Notes in what two animation states differ, one bit for each thing: so that only that is sent over the network.
//   In:  r3 where to put the bits; r4 and r5 the two states
//   Out: r3 as it came
// (name unconfirmed)
H3_REPLACE_INT(820DD0D0, animation_state_compare, {
    const uint32_t out = ctx.r3.u32, one = ctx.r4.u32, other = ctx.r5.u32;
    GuestFrame frame(ctx, base, 32);
    ppc::FlushModeOff flushModeOff(ctx);
    // Which animation, its bits, and how important it is
    Call(ctx, base, animation_state_compare_15, out, one, other);
    // Sets one bit, or clears it
    const auto Note = [&](uint32_t bit, bool differs) { Store32(out, differs ? Load32(out) | bit : Load32(out) & ~bit); };
    Note(32, ((Load32(one + 16) ^ Load32(other + 16)) & 1) != 0);
    // Its speed, and where it is
    const double least = Real(kAlmostNothing);
    const auto Differs = [&](uint32_t at) { return !(ppc::Abs(Single(Real(one + at) - Real(other + at))) < least); };
    Note(64, Differs(20));
    Note(128, Differs(24));
    // The two that are mixed in, and how much of them
    for (uint32_t i = 0; i < 8; i += 4)
    {
        if (Load32(one + 28 + i) != Load32(other + 28 + i))
            Store32(out, Load32(out) | 256);
        if (Real(one + 36 + i) != Real(other + 36 + i))
            Store32(out, Load32(out) | 512);
    }
    return out;
})

// Gives a set of numbers that are kept ready for the screen (the HUD) another source.
//   In:  r3 the numbers {+0 source, +60 which are ready, +64 which are needed}; r4 new source, or 0
//   Out: r3 as it came
// (name unconfirmed)
H3_REPLACE_INT(82300688, hud_cached_values_set_source, {
    const uint32_t numbers = ctx.r3.u32, source = ctx.r4.u32;
    constexpr uint32_t kFromSource = 0x708, kFromSourceOrMore = 0xF8C;
    const uint32_t old = Load32(numbers);
    if (source == old)
        return numbers;
    // What the parts of a source's definition need: 520 bytes for each part, +476 says it in bits
    const auto Needs = [&](uint32_t from) {
        uint32_t needs = 0;
        if (from == 0)
            return needs;
        const uint32_t definition = TagData(Load32(from + 16));
        for (uint32_t i = 0; int32_t(i) < int32_t(Load32(definition)); ++i)
            needs |= Load32(Load32(definition + 4) + i * 520 + 476);
        return needs;
    };
    // What the old one needed isn't needed any more, and what came from it isn't ready
    const uint32_t kept = Load32(numbers + 64) & ~Needs(old), isReady = Load32(numbers + 60) & ~kFromSource;
    Store32(numbers, source);
    Store32(numbers + 64, kept);
    Store32(numbers + 60, isReady);
    Store32(numbers + 64, kept | Needs(source));
    return Call(ctx, base, script_values_refresh, numbers, kFromSourceOrMore);
})

// Gives how strongly a vehicle's engine works, with a certain name: for its sounds and lights.
//   In:  r3 vehicle's state {+12 to +19 eight numbers, 0 to 255, +92}; r5 name (a string id); r6 where to put it
//   Out: r3 = 1, or 0 when it is another name
// (name unconfirmed)
H3_REPLACE_INT(82376F48, function_value_from_byte_quads, {
    const uint32_t state = ctx.r3.u32, name = ctx.r5.u32, out = ctx.r6.u32;
    constexpr uint32_t kLeft = 572, kRight = 573;  // engine_power_left, engine_power_right
    GuestFrame frame(ctx, base, 32);
    ppc::FlushModeOff flushModeOff(ctx);
    if (name == names::kGearPosition)
    {
        StoreFloat(out, Real(state + 92));
        return 1;
    }
    if (name != names::kEnginePower && name != names::kEngineRpm && name != kLeft && name != kRight)
        return 0;
    // The average of the first four bytes, and of the other four
    Call(ctx, base, byte_quads_average, state, frame.Address(0), frame.Address(4));
    const double first = Real(frame.Address(0)), second = Real(frame.Address(4));
    if (name == names::kEnginePower)
        StoreFloat(out, Single(Single(first + second) * Real(kHalf)));
    else if (name == names::kEngineRpm)
        StoreFloat(out, first > second ? first : second);
    else
        StoreFloat(out, name == kLeft ? first : second);
    return 1;
})

// Lets a number go towards a target, with limits for how fast it may speed up and brake.
//   In:  r3 the number; r4 limits {+0 most up, +4 most down, +8 speeding up, +12 braking}; f1 target; f3 seconds
//   Out: r3 = 1 when it is there, else 0
// (name unconfirmed)
H3_REPLACE_INT(820F1138, real_drive_to_target, {
    const uint32_t value = ctx.r3.u32, limits = ctx.r4.u32;
    GuestFrame frame(ctx, base, 16);
    ppc::FlushModeOff flushModeOff(ctx);
    const double target = ctx.f1.f64, before = Real(value);
    const bool isDown = before > target;
    // It is there already
    if (!isDown && !(before < target))
        return 1;
    ctx.f1.f64 = Real(isDown ? kRealMinusOne : kOne);
    ctx.f2.f64 = ctx.f3.f64;  // how much time there is
    Call(ctx, base, real_drive_toward_limit, value, limits);
    // Not there yet?
    const double now = Real(value);
    if (isDown ? now > target : now < target)
        return 0;
    // It is there, or went too far: exactly the target
    StoreFloat(value, target);
    return 1;
})

// Copies what others need to know about an animation state.
//   In:  r3 state; r4 where to put it
//   Out: r3 = 1 when it moves, 0 when it stands still
// (name unconfirmed)
H3_REPLACE_INT(820DCDF0, animation_state_export, {
    const uint32_t state = ctx.r3.u32, out = ctx.r4.u32;
    GuestFrame frame(ctx, base, 32);
    ppc::FlushModeOff flushModeOff(ctx);
    // The graph, the animation's name, which one it is, its bits and how important it is
    Store32(out, Load32(state));
    Store32(out + 4, Load32(state + 4));
    Store32(out + 8, Load32(state + 8));
    Store8(out + 14, Load8(state + 14));
    Store16(out + 12, Load16(state + 12));
    StoreFloat(out + 20, Real(AnimationIsPlaying(state) ? state + 28 : kZero));
    StoreFloat(out + 24, Real(state + 20));
    // Sets one bit, or clears it
    const auto Note = [&](uint32_t bit, bool isOn) { Store32(out + 16, isOn ? Load32(out + 16) | bit : Load32(out + 16) & ~bit); };
    const uint32_t moves = Call(ctx, base, animation_state_moves_on, state);
    constexpr uint32_t kIsHeld = 0x20;
    Note(1, True(moves));
    Note(2, (Load8(state + 50) & kIsHeld) != 0);
    // The two that are mixed in. The first call makes the factor from "0 to 8192" to "0 to 1"
    const uint32_t isMade = Load32(kShortScaleGuard);
    if ((isMade & 1) == 0)
    {
        StoreFloat(kShortScale, Real(kRealOver8192));
        Store32(kShortScaleGuard, isMade | 1);
    }
    const double scale = Real(kShortScale);
    for (uint32_t i = 0; i < 2; ++i)
    {
        Store32(out + 28 + i * 4, Load32(state + 32 + i * 4));
        const uint32_t weight = SignedShort(state + 40 + i * 2);
        Store64(frame.Address(0), uint64_t(int64_t(int32_t(weight))));
        StoreFloat(out + 36 + i * 4, Single(ToReal(weight) * scale));
    }
    return moves;
})

// Goes on to the next entry of an animation graph that fits mode, class of weapon and weapon: first the exact one,
// then those for "any".
//   In:  r3 cursor {+0 graph, +4 mode, +8 class, +12 weapon, +16 state, +20 and +24 where it is}; r4 to r6 where to
//        put what was found on each level
//   Out: r3 = entry, 0 at the end
// (name unconfirmed)
H3_REPLACE_INT(820E8A20, animation_graph_search_next, {
    const uint32_t cursor = ctx.r3.u32, modeOut = ctx.r4.u32, classOut = ctx.r5.u32, weaponOut = ctx.r6.u32;
    GuestFrame frame(ctx, base, 80);
    // Notes the word to look for on a level: the wanted one, or "any". If the wanted one is "any" itself, that was tried already
    const auto Choose = [&](bool isAny, uint32_t wanted, uint32_t wordOut) {
        if (isAny && wanted == names::kAny)
            return false;
        Store32(wordOut, isAny ? names::kAny : wanted);
        return true;
    };
    constexpr uint32_t kModeBytes = 40, kClassBytes = 28, kWeaponBytes = 52;
    uint32_t found = 0;
    // Eight tries. The bits of their number say on which levels "any" is taken: 4 mode, 2 class, 1 weapon. So the exact words come first
    while (found == 0 && Load32(cursor + 16) < 8)
    {
        const uint32_t tried = Load32(cursor + 16);
        if (Load32(cursor + 20) == 0 && Choose((tried & 4) != 0, Load32(cursor + 4), modeOut))
        {
            Store32(cursor + 20, Call(ctx, base, animation_table_find, Load32(cursor) + 92, Load32(modeOut), kModeBytes));
            Store32(cursor + 24, 0);
        }
        const uint32_t mode = Load32(cursor + 20);
        if (mode == 0)
        {
            // Nothing for this mode: go on to "any" for it
            Store32(cursor + 24, 0);
            Store32(cursor + 16, (tried + 4) & ~3u);
            continue;
        }
        if (Load32(cursor + 24) == 0 && Choose((tried & 2) != 0, Load32(cursor + 8), classOut))
            Store32(cursor + 24, Call(ctx, base, animation_table_find, mode + 4, Load32(classOut), kClassBytes));
        const uint32_t weaponClass = Load32(cursor + 24);
        if (weaponClass == 0)
        {
            // The same for the class. If that was "any" already, begin again with the next mode
            const uint32_t next = (tried + 2) & ~1u;
            Store32(cursor + 16, next);
            if ((next & 2) == 0)
                Store32(cursor + 20, 0);
            continue;
        }
        if (Choose((tried & 1) != 0, Load32(cursor + 12), weaponOut))
            found = Call(ctx, base, animation_table_find, weaponClass + 4, Load32(weaponOut), kWeaponBytes);
        // The next time go on with the next try. The levels whose word changes have to be looked up again
        const uint32_t next = tried + 1;
        Store32(cursor + 16, next);
        if ((next & 1) == 0)
            Store32(cursor + 24, 0);
        if ((next & 3) == 0)
            Store32(cursor + 20, 0);
    }
    return found;
})

namespace
{
    // Goes through all entries of an animation graph that could fit, the best one first, until one has an animation. How to look in an entry is up to
    // the caller: it puts what it finds at frame +0. Under which words it was found is at +4, +8 and +12 then
    template <typename Look>
    void SearchGraph(PPCContext& ctx, uint8_t* base, GuestFrame& frame, uint32_t out, const uint32_t (&wanted)[4], Look look)
    {
        const uint32_t handle = frame.Address(0), foundMode = frame.Address(4), foundClass = frame.Address(8), foundWeapon = frame.Address(12),
                       cursor = frame.Address(16);
        Store32(foundMode, kNone);
        Store32(foundClass, kNone);
        Store32(foundWeapon, kNone);
        // What to look for: graph, mode, class of weapon and weapon; and that it is at the beginning
        for (uint32_t i = 0; i < 4; ++i)
            Store32(cursor + i * 4, wanted[i]);
        FillWords(cursor + 16, 0, 3);
        uint32_t entry = Call(ctx, base, animation_graph_search_next, cursor, foundMode, foundClass, foundWeapon);
        while (Load16(out + 2) >= 0x8000 && entry != 0)
        {
            Store32(handle, kNone);
            look(entry, handle);
            Store32(out, Load32(handle));
            if (Load16(out + 2) >= 0x8000)
                entry = Call(ctx, base, animation_graph_search_next, cursor, foundMode, foundClass, foundWeapon);
        }
    }
}

// Finds an animation in a graph by mode, class of weapon, weapon and what is done.
//   In:  r3 where to put it; r4 graph; r5 mode; r6 class; r7 weapon; r8 what is done; r9, r10 and on the stack: where
//        to put under which mode, class and weapon it was found, or 0
//   Out: r3 as it came
// (name unconfirmed)
H3_REPLACE_INT(820E88E0, animation_graph_lookup_8, {
    const uint32_t out = ctx.r3.u32, graph = ctx.r4.u32, mode = ctx.r5.u32, weaponClass = ctx.r6.u32, weapon = ctx.r7.u32, action = ctx.r8.u32,
                   modeOut = ctx.r9.u32, classOut = ctx.r10.u32;
    const uint32_t weaponOut = Load32(ctx.r1.u32 + 84);  // the ninth argument, which lies on the stack
    GuestFrame frame(ctx, base, 112);
    Store32(out, kNone);
    if (weaponClass == kNone)
        return out;
    SearchGraph(ctx, base, frame, out, {graph, mode, weaponClass, weapon}, [&](uint32_t entry, uint32_t handle) {
        if (const uint32_t found = Call(ctx, base, animation_table_find, entry + 4, action, 8); found != 0)
            Store32(handle, Load32(found + 4));
    });
    // Hand out under which words it was found, as far as somebody wants to know
    if (modeOut != 0)
        Store32(modeOut, Load32(frame.Address(4)));
    if (classOut != 0)
        Store32(classOut, Load32(frame.Address(8)));
    if (weaponOut != 0)
        Store32(weaponOut, Load32(frame.Address(12)));
    return out;
})

// Finds an animation for being hurt or dying in a graph: also by from where, and on which part of the body.
//   In:  r3 where to put it; r4 graph; r5 mode; r6 class; r7 weapon; r8 what is done; r9 direction; r10 part of the
//        body; on the stack: where to put under which mode, class and weapon it was found, or 0
//   Out: r3 as it came
// (name unconfirmed)
H3_REPLACE_INT(822FC4C8, animation_graph_find_damage_animation, {
    const uint32_t out = ctx.r3.u32, graph = ctx.r4.u32, mode = ctx.r5.u32, weaponClass = ctx.r6.u32, weapon = ctx.r7.u32, action = ctx.r8.u32,
                   direction = ctx.r9.u32, part = ctx.r10.u32;
    const uint32_t stack = ctx.r1.u32, wordsOut[] = {Load32(stack + 84), Load32(stack + 92), Load32(stack + 100)};  // more arguments
    GuestFrame frame(ctx, base, 112);
    Store32(out, kNone);
    if (weaponClass == kNone)
        return out;
    // In an entry: look for what is done, then for the direction (12 bytes each), then for the part of the body
    SearchGraph(ctx, base, frame, out, {graph, mode, weaponClass, weapon}, [&](uint32_t entry, uint32_t handle) {
        const uint32_t found = Call(ctx, base, animation_table_find, entry + 28, action, 16);
        if (found == 0 || int32_t(direction) < 0 || int32_t(direction) >= int32_t(Load32(found + 4)))
            return;
        const uint32_t parts = Load32(found + 8) + direction * 12;
        if (int32_t(part) >= 0 && int32_t(part) < int32_t(Load32(parts)))
            Store32(handle, Load32(Load32(parts + 4) + part * 4));
    });
    // Hand out under which mode, class and weapon it was found, as far as somebody wants to know
    for (uint32_t i = 0; i < 3; ++i)
        if (wordsOut[i] != 0)
            Store32(wordsOut[i], Load32(frame.Address(4) + i * 4));
    return out;
})
