// Four functions about how bodies move: choosing the animation for an action, how a body leans over the foot on which it stands, on what
// ground a character stands, and what its hands do with the weapon.
//
// They call other functions of the game or change its memory, in the same order as the original.
// H3Native/README.md explains how to read these functions; names are guesses.

#include "cseries/vectors.h"
#include "objects/call_helpers.h"
#include "replace.h"
#include "types/variables_objects.h"
#include "types/string_names.h"

#include <cmath>
#include <cstdint>

namespace names = h3::native::names;  // the game's own names for parts, animations and values

H3_GAME_FUNCTION(8209FB10, matrix4x3_inverse_transform_point);
H3_GAME_FUNCTION(820C9180, object_get_world_matrix);
H3_GAME_FUNCTION(820D7278, smooth_number_update);  // mixing_board_weight_update
H3_GAME_FUNCTION(820D93F8, vector3d_normalize_with_fallback);
H3_GAME_FUNCTION(820DBDC8, object_animation_has_playback_flag);
H3_GAME_FUNCTION(820DBED0, smooth_number_set_goal);
H3_GAME_FUNCTION(820DC770, animation_state_keyframes_enabled);
H3_GAME_FUNCTION(820DC7D8, record44_initialize);
H3_GAME_FUNCTION(820DCD80, animation_state_pair_export);
H3_GAME_FUNCTION(820DD038, animation_state_compare_16);
H3_GAME_FUNCTION(820DF668, physics_any_body_is_active);
H3_GAME_FUNCTION(820E1CE8, animation_layers_velocity_get);
H3_GAME_FUNCTION(820E7880, object_contact_iterator_next);
H3_GAME_FUNCTION(820E7990, object_contact_iterator_is_valid);
H3_GAME_FUNCTION(820E84A8, object_animation_find);
H3_GAME_FUNCTION(820E8F00, unit_state_ask_at_28);
H3_GAME_FUNCTION(820E97A8, animation_overlay_get);
H3_GAME_FUNCTION(820E9830, animation_get_blend_rate_and_weight);
H3_GAME_FUNCTION(820FCF30, object_markers_get);
H3_GAME_FUNCTION(821022B8, animation_get_dominant_animation);
H3_GAME_FUNCTION(82102A20, animation_record_pick_next_all);
H3_GAME_FUNCTION(8210A968, animation_state_has_resource_data);
H3_GAME_FUNCTION(8210A9F8, animation_graph_animation_has_resource_data);
H3_GAME_FUNCTION(8210C1D0, collision_result_get_surface_normal);
H3_GAME_FUNCTION(8210C518, character_find_what_holds_it);
H3_GAME_FUNCTION(8210D6E0, decal_set_surface);
H3_GAME_FUNCTION(8210E458, object_can_use_seat_animation);
H3_GAME_FUNCTION(8210E5F0, unit_animation_leads_body);
H3_GAME_FUNCTION(821205D0, object_animation_find_kind);
H3_GAME_FUNCTION(821206A0, animation_choose_transition);
H3_GAME_FUNCTION(822B1998, record_reset_with_default);
H3_GAME_FUNCTION(822FB110, animation_get_rest);
H3_GAME_FUNCTION(822FC408, animation_graph_get_animation);
H3_GAME_FUNCTION(823481D0, unit_play_effects_5);
H3_GAME_FUNCTION(823482C0, unit_play_effects_6);
H3_GAME_FUNCTION(8258E090, memory_copy);  // memcpy

namespace
{
    using namespace h3::native::objects::call_helpers;
    using namespace h3::native::vars;
    namespace objects = h3::native::objects;
    namespace ppc = h3::native::cseries::ppc;
    using h3::native::Call;
    using h3::native::GuestFrame;
    using objects::Load16;
    using objects::Load32;
    using objects::Load8;
    using objects::ShiftBit;
    using objects::Single;
    using objects::TlsSlot;

    using namespace h3::native::cseries::vectors;
    double Clamp(double value, double low, double high)
    {
        const double atLeast = value > low ? value : low;
        return atLeast < high ? atLeast : high;
    }
    // Adds up three products, each step rounded once, in the order in which they are given
    double Sum(double a, double b, double c, double d, double e, double f)
    {
        const double first = Single(a * b), second = Single(c * d + first);
        return Single(e * f + second);
    }

    constexpr uint32_t kMinusOne = 0x82032938, kUp = 0x8203AAE4;
    constexpr uint32_t kChangeTime = 0x8202AEE0;  // 0.27 seconds
    // Whether an animation plays in this channel
    bool IsPlaying(uint32_t channel) { return Load8(channel + 17) != 0 && Load32(channel) != kNone && Load16(channel + 10) < 0x8000; }
}

// Chooses the animations for something that a body shall do: the main one, a second one that is mixed with it, and one that leads from
// what it does now to the new one.
//   In:  r3 the animations of the body {what plays now, .., +124 the tag with all of them, .., +132 to +144 what it does now}; r4 to r6
//        how it stands, what kind of weapon it holds, and which; r7 the action; r8 bits: 4 it doesn't matter if there is none, 16 begin
//        again when it is the same, 32 and 64 begin in the middle, 256 no second one, 512 no way to there; r9 bits for the new animation;
//        r10 where the answer goes: the four words, +16 the animation that leads there, +60 the new one (44 bytes each), +104 bits, +108
//        seconds of change
//   Out: r3 (bool) there is one
// (name unconfirmed)
H3_REPLACE_INT(82102318, animation_choose_for_action, {
    constexpr uint32_t kMoving = 0x82744640, kMovingCount = 28;      // actions that move a body
    constexpr uint32_t kDetours = 0x82744620, kDetourCount = 4;      // {action, the action that is looked up instead}
    constexpr uint32_t kAnyWord = 200, kDefaultAction = 12, kTransition = 21;
    enum : uint32_t { kMayFail = 4, kBeginsAgain = 16, kKeepsPlace = 32, kEndsWithIt = 64, kNoSecond = 256, kNoTransition = 512 };
    const uint32_t body = ctx.r3.u32, action = ctx.r4.u32, weaponClass = ctx.r5.u32, weapon = ctx.r6.u32, name = ctx.r7.u32, bits = ctx.r8.u32,
                   newBits = ctx.r9.u32 & 0xFFFF, out = ctx.r10.u32, leads = out + 16, plays = out + 60;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 208);
    // An animation is written as two halves: {which tag of a list, which animation}. A negative second half: none
    const uint32_t handle = frame.Address(16), secondName = frame.Address(20), found = frame.Address(24), scratch = frame.Address(28),
                   words = frame.Address(48), foundWords = frame.Address(64);
    const auto IsAnimation = [](uint32_t at) { return Short(at + 2) >= 0; };
    const double zero = Real(kZero);
    Store32(scratch, 0);
    Store32(out, 1);
    Store32(out + 4, kAnyWord);
    Store32(out + 8, kAnyWord);
    Store32(out + 12, kDefaultAction);
    Call(ctx, base, record44_initialize, leads);
    Call(ctx, base, record44_initialize, plays);
    Store16(out + 104, bits);
    Store32(handle, kNone);
    Store32(plays, Load32(body + 124));
    Store32(leads, Load32(body + 124));
    StoreFloat(out + 108, Real(kChangeTime));
    Store32(frame.Address(4), handle);  // the last value goes on the stack
    if (!True(Call(ctx, base, object_animation_find, body, action, weaponClass, weapon, name, bits, words, foundWords)))
        return 0;
    Copy(out, words, 16);

    // Does it do that already?
    const uint32_t difference = frame.Address(20);
    Call(ctx, base, animation_state_compare_16, difference, body + 132, words);
    const uint32_t foundAction = Load32(foundWords + 12);
    if ((Load32(difference) & 15) == 0 && IsPlaying(body) && Load32(body + 4) == foundAction && (bits & kBeginsAgain) == 0)
    {
        Call(ctx, base, animation_state_pair_export, body, out);
        const uint32_t main = Call(ctx, base, animation_get_dominant_animation, body);
        if (main != 0 && Load16(main + 8) == 0 && (Load16(body + 12) & 32) == 0)
            Call(ctx, base, animation_record_pick_next_all, body, plays);
        return 1;
    }
    if (!IsAnimation(handle))
        return (bits & kMayFail) != 0 ? 1 : 0;
    const uint32_t animation = Load32(handle);
    // The new animation, and where it begins: at its start, at the same picture as the old one, or with the rest of it
    Store32(out + 64, foundAction);
    Store32(plays, Load32(body + 124));
    Store32(out + 68, animation);
    Store8(out + 74, 1);
    Store16(out + 72, newBits);
    if (IsPlaying(body))
    {
        if ((bits & kEndsWithIt) == 0)
        {
            if ((bits & kKeepsPlace) != 0)
                StoreFloat(out + 80, Real(body + 28));
        }
        else
        {
            Call(ctx, base, animation_get_rest, body);
            StoreFloat(out + 80, ctx.f1.f64);
        }
    }
    // Bit 2: it moves the body. Some actions always do that
    if ((newBits & 2) == 0)
    {
        for (uint32_t i = 0; i < kMovingCount; ++i)
        {
            if (Load32(kMoving + i * 4) == Load32(out + 64))
            {
                Store16(out + 72, Load16(out + 72) | 2);
                break;
            }
        }
    }

    // A second one, slower or faster, that is mixed with it
    const uint32_t foundThing = Load32(words + 12), foundStance = Load32(words);
    const auto Graph = [&](uint32_t tag) { return TagData(tag); };
    Store32(secondName, kNone);
    if ((bits & kNoSecond) == 0)
    {
        const uint32_t other =
            Load32(Call(ctx, base, object_animation_find_kind, frame.Address(32), body, foundStance, Load32(words + 4), Load32(words + 8),
                foundThing, secondName));
        Store32(handle, other);
        if (IsAnimation(handle))
        {
            const uint32_t weight = handle;
            StoreFloat(weight, zero);
            Store32(out + 88, other);
            Call(ctx, base, animation_overlay_get, found, body, 0u, weight);
            if (IsAnimation(found))
                StoreFloat(out + 96, Real(weight));
            else if (True(Call(ctx, base, animation_graph_animation_has_resource_data, Graph(Load32(body + 124)), animation)) &&
                     True(Call(ctx, base, animation_graph_animation_has_resource_data, Graph(Load32(body + 124)), other)))
            {
                // How much of each fits to how fast it moves now
                const uint32_t speed = words, rate = handle;
                Call(ctx, base, animation_layers_velocity_get, body, kNone, speed, scratch);
                Call(ctx, base, animation_get_blend_rate_and_weight, Graph(Load32(body + 124)), animation, other, speed, 0u, found, rate);
                StoreFloat(out + 84, Real(rate));
                StoreFloat(out + 96, Real(found));
            }
        }
    }

    // And one that leads from the old one to the new one
    const auto FindTransition = [&] {
        const uint32_t frames = handle;
        Store32(frames, 0);
        const auto Find = [&](uint32_t answer, uint32_t from, uint32_t thing, uint32_t framesAt) {
            Store32(found, Load32(Call(ctx, base, animation_choose_transition, answer, body, Load32(body + 132), from, foundStance, thing,
                framesAt)));
            return IsAnimation(found);
        };
        if (!Find(frame.Address(36), Load32(body + 144), foundThing, frames))
            return;
        constexpr uint32_t kPriority = 4;
        Store32(out + 24, Load32(found));
        Store32(out + 20, foundThing);
        Store32(leads, Load32(body + 124));
        Store8(out + 30, kPriority);
        Store16(out + 28, kTransition);
        double weight;
        const uint32_t otherFrames = secondName;
        if (Load16(out + 90) < 0x8000 && Load32(secondName) != kNone)
        {
            if (!Find(scratch, Load32(body + 144), Load32(secondName), otherFrames) || Load32(otherFrames) != Load32(frames))
                return;
            weight = Real(out + 96);
        }
        else
        {
            // The old one can be a mixture, too
            const uint32_t weightAt = secondName;
            StoreFloat(weightAt, zero);
            Call(ctx, base, animation_overlay_get, found, body, 0u, weightAt);
            if (!IsAnimation(found))
                return;
            uint32_t i = 0;
            while (i < kDetourCount && Load32(kDetours + i * 8) != Load32(body + 144))
                ++i;
            if (i == kDetourCount || Load32(kDetours + i * 8 + 4) == kNone)
                return;
            if (!Find(frame.Address(40), Load32(kDetours + i * 8 + 4), foundThing, scratch) || Load32(scratch) != Load32(frames))
                return;
            weight = Real(weightAt);
        }
        StoreFloat(out + 52, weight);
        Store32(out + 44, Load32(found));
    };
    if ((bits & kNoTransition) == 0 && IsPlaying(body))
        FindTransition();

    // If the data of the old animation is there, but not yet that of the new one, it has to wait
    if (Load16(out + 26) < 0x8000 && Load16(out + 70) < 0x8000 && Load16(body + 10) < 0x8000 &&
        Call(ctx, base, animation_graph_get_animation, Graph(Load32(body)), Load32(body + 8)) != 0 &&
        True(Call(ctx, base, animation_graph_animation_has_resource_data, Graph(Load32(body + 124)), Load32(body + 8))) &&
        Call(ctx, base, animation_graph_get_animation, Graph(Load32(body + 124)), Load32(out + 68)) != 0 &&
        !True(Call(ctx, base, animation_graph_animation_has_resource_data, Graph(Load32(body + 124)), Load32(out + 68))))
        Store32(out + 32, Load32(out + 32) | 2);
    Call(ctx, base, animation_record_pick_next_all, body, plays);
    Call(ctx, base, animation_record_pick_next_all, body, leads);
    return 1;
})

// Works out how far a biped's body shall lean over the foot on which it stands, so that its feet don't slide: looks which foot is on the
// ground, and where that one is compared to the middle of the body.
//   In:  r3 biped
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(8210A580, biped_update_foot_lean, {
    constexpr uint32_t kQuarter = 0x82033BC0, kTen = 0x82022850, kTiny = 0x8202490C;
    constexpr uint32_t kIsKnown = 64, kMarkerPlace = 96;
    // In a biped, and in its definition
    constexpr uint32_t kBits = 1096, kFootWeight = 1372, kLean = 1380;
    constexpr uint32_t kLeastWeight = 1228, kFootHeight = 1232, kStepLength = 1236, kLeanSpeed = 1244;
    const uint32_t biped = ctx.r3.u32, data = Data(ctx, biped), definition = TagData(Load32(data));
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 496);
    const double one = Real(kOne), zero = Real(kZero);
    Store16(data + kBits, Load16(data + kBits) & ~kIsKnown);

    const auto Work = [&] {
        // Only for one who walks on its own feet
        if (Load32(data + 16) != kNone || Load8(data + 1218) != 1 || True(Call(ctx, base, unit_state_ask_at_28, biped)) ||
            (Load32(definition + 908) & 8) != 0)
            return;
        const uint32_t left = frame.Address(176), right = frame.Address(288), matrix = frame.Address(112), atBody = frame.Address(48),
                       leftPlace = frame.Address(32), rightPlace = frame.Address(16), foot = frame.Address(0);
        if (int16_t(Call(ctx, base, object_markers_get, biped, names::kLeftFoot, left, 1u, 0u)) == 0 ||
            int16_t(Call(ctx, base, object_markers_get, biped, names::kRightFoot, right, 1u, 0u)) == 0)
            return;
        Call(ctx, base, object_get_world_matrix, biped, matrix);
        const uint32_t now = Data(ctx, biped), bones = now + uint32_t(Short(now + 316));
        const double height = Single(Real(bones + 48) - Real(matrix + 48));  // of its hips
        if (!(height > Real(kTiny)))
            return;
        // Where are the feet, seen from under the hips?
        Call(ctx, base, memory_copy, atBody, matrix, 52u);
        StoreFloat(atBody + 40, Real(bones + 40));
        StoreFloat(atBody + 44, Real(bones + 44));
        Call(ctx, base, matrix4x3_inverse_transform_point, atBody, left + kMarkerPlace, leftPlace);
        Call(ctx, base, matrix4x3_inverse_transform_point, atBody, right + kMarkerPlace, rightPlace);
        // The lower one carries the body. When both are about as low, it is the one that is less far ahead or behind
        const double rightHeight = Real(rightPlace + 8), leftHeight = Real(leftPlace + 8);
        const double higher = Single(rightHeight - leftHeight), nearlySame = Real(definition + kFootHeight);
        bool isRight = true;
        if (higher > nearlySame)
            isRight = false;
        else if (higher > -nearlySame && std::fabs(Real(leftPlace)) < std::fabs(Real(rightPlace)))
            isRight = false;
        Copy(foot, isRight ? rightPlace : leftPlace, 12);

        // It counts less, the farther away from the body it is, and the higher it is
        const double step = Single(Single(Real(definition + kStepLength) * height) * Real(kHalf)), ahead = Real(foot), minusOne = Real(kMinusOne);
        double share = Single(ahead / step);
        if (share > minusOne)
        {
            if (!(Single(ahead * Single(one / step)) < one))
                share = one;
        }
        else
            share = minusOne;
        const double nearness = Single(-(Single(share * share) * share - one));
        const double lowness = Single(one - Clamp(Single((isRight ? rightHeight : leftHeight) * Real(kTen)), zero, one));
        const double weight = Clamp(Single(Single(lowness * lowness) * nearness), Real(kQuarter), one);
        if (Load32(data + 380) == kNone)
            StoreFloat(data + kFootWeight,
                       Clamp(Single(Single(one - Real(definition + kLeastWeight)) * Single(one - weight) + weight), zero, one));
        else
            StoreFloat(data + kFootWeight, one);

        // Follows the foot little by little
        Call(ctx, base, matrix4x3_inverse_transform_point, matrix, (isRight ? right : left) + kMarkerPlace, foot);
        const double speed = Real(definition + kLeanSpeed), oldX = Real(data + kLean), oldY = Real(data + kLean + 4);
        StoreFloat(data + kLean, Single(Single(Real(foot) - oldX) * speed + oldX));
        StoreFloat(data + kLean + 4, Single(Single(Real(foot + 4) - oldY) * speed + oldY));
        StoreFloat(data + kLean + 8, zero);
        Store16(data + kBits, Load16(data + kBits) | kIsKnown);
    };
    Work();
    if ((Load16(data + kBits) & kIsKnown) == 0)
    {
        StoreFloat(data + kFootWeight, one);
        StoreFloat(data + kFootWeight + 4, zero);
        Copy(data + kLean, kZeroVector, 12);
    }
    return ctx.r3.u32;
})

// Finds out on what a character stands: looks at everything that its body touches and chooses the best ground.
//   In:  r3 what is known about the ground, changed {speed, .., +98 and +99 bits, .., +112 ..}; r4 where the answer goes {object, +4 bits:
//        1 it is in the air, 2 it is on ground, +8 which contact, +12 ..}; r5 what is asked {address of limits, +4 object it stands on, +8
//        .., +20 bits, .., +36, +48 directions, +60 speed, .., +88 its body in the physics, .., +100 a yes or no}
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(8210BAA8, character_find_ground, {
    constexpr uint32_t kBodySize = 144, kShapeSize = 72, kContactSize = 68, kNoContact = 0x82033794;
    constexpr uint32_t kLowest = 0x82022024, kTiny = 0x8202490C, kSlowest = 0x82000984, kSameDirection = 0x820328F4;
    enum : uint32_t { kIsInAir = 1, kIsOnGround = 2 };  // in the answer
    const uint32_t ground = ctx.r3.u32, answer = ctx.r4.u32, question = ctx.r5.u32, bits = Load32(question + 20);
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 336);
    const auto Body = [&](uint32_t handle) { return Load32(Load32(kPhysicsBodies) + 68) + (handle & 0xFFFF) * kBodySize; };
    const uint32_t body = Body(Load32(question + 88));
    const auto Contact = [&](uint32_t of, uint32_t at) {
        return Load32(Load32(of + 32) + uint32_t(Short(at)) * kShapeSize) + uint32_t(Short(at + 2)) * kContactSize;
    };
    const auto SetAnswer = [&](uint32_t bit) { Store32(answer + 4, Load32(answer + 4) | bit); };
    const double zero = Real(kZero), half = Real(kHalf);
    const bool isBusy = (bits & 0x1C) != 0 || ((bits & 1) != 0 && (bits & 2) == 0);  // jumps, flies, or something else moves it
    const Vector speed = ReadVector(ground);
    const uint32_t moves = Single(std::sqrt(Sum(speed.y, speed.y, speed.x, speed.x, speed.z, speed.z))) != zero ? 1 : 0;
    Store32(answer + 4, Load32(answer + 4) & ~kIsInAir);
    bool touchesSpecial = false;

    if (!isBusy)
    {
        const uint32_t down = Load32(body + 32) + 40;
        const bool climbs = (bits & 0x20) != 0, climbsNow = climbs && ((bits & 0x40) == 0 || (bits & 2) != 0), ignoresSteep = (bits & 0x100) != 0;
        const uint32_t bestAt = frame.Address(4), otherAt = frame.Address(8), cursor = frame.Address(16), normalAt = frame.Address(32),
                       hitNormalAt = frame.Address(48);
        uint32_t best = Load32(kNoContact);
        bool bestIsWalkable = false, bestIsObject = false;
        double highest = Real(kLowest), bestDown = highest, mostAhead = highest, deepest = Real(kLargest);
        const double tiny = Real(kTiny);
        Store32(otherAt, best);
        Store32(bestAt, best);
        Call(ctx, base, record_reset_with_default, ground, 0u);
        const auto IsContact = [&] { return True(Call(ctx, base, object_contact_iterator_is_valid, cursor)); };
        Store16(cursor + 8, 0);
        Store8(cursor, 0);
        Store32(cursor + 4, Load32(body + 8));
        Store16(cursor + 10, 0xFFFF);
        for (Call(ctx, base, object_contact_iterator_next, cursor); IsContact(); Call(ctx, base, object_contact_iterator_next, cursor))
        {
            const uint32_t contact = Contact(Body(Load32(Data(ctx, Load32(cursor + 4)) + 160)), cursor + 8);
            const uint32_t kind = Load8(contact + 64);
            const bool isSteep = (kind & 4) != 0 && !ignoresSteep, isObject = Load32(contact + 20) != kNone;
            const double depth = Real(contact + 48);
            Copy(normalAt, contact + 36, 12);
            Call(ctx, base, collision_result_get_surface_normal, contact, hitNormalAt);
            const Vector n = ReadVector(normalAt), hit = ReadVector(hitNormalAt), d = ReadVector(down), look = ReadVector(question + 36),
                         walk = ReadVector(question + 48);
            const double downX = Single(d.x * n.x), downY = Single(d.y * n.y);
            const double under = -Single(Single(d.z * n.z + downX) + downY);
            const double along = Sum(look.y, n.y, look.x, n.x, look.z, n.z);
            const double into = -Single(Sum(walk.y, n.y, walk.x, n.x, walk.z, n.z) * Real(question + 60));
            // Can it climb there?
            const bool mayClimb = isSteep || (climbsNow && Load8(question + 100) != 0);
            const bool isWalkable = mayClimb && (climbsNow || !(into < Real(kSlowest)));
            const uint32_t which = Load32(cursor + 8);
            if (along > mostAhead)
            {
                Store32(otherAt, which);
                mostAhead = along;
            }
            // Leaves out edges, and what is above it
            if (!(Sum(hit.y, n.y, hit.z, n.z, hit.x, n.x) > Real(kSameDirection)))
                continue;
            if (Load32(contact + 16) == kNone && !(under > zero))
                continue;
            const auto IsBetter = [&] {
                if (bestIsObject && !isObject)
                    return true;
                if (isWalkable)
                {
                    if (!climbs && Single(downX + downY) > half)
                        return false;
                    return !bestIsWalkable || under > bestDown;
                }
                if (bestIsWalkable)
                    return false;
                // The highest one, and among those of the same height the deepest one. On flat ground, only the depth counts
                if (n.z < Real(Load32(question) + 96))
                {
                    if (!(along < Single(highest + tiny)))
                        return true;
                    if (!(along > Single(highest - tiny)))
                        return false;
                }
                return depth < deepest;
            };
            const bool isBetter = IsBetter();
            touchesSpecial = touchesSpecial || (kind & 2) != 0;
            if (!isBetter)
                continue;
            best = which;
            bestIsWalkable = isWalkable;
            // What a better contact has to beat from now on
            if (!(highest > along))
                highest = along;
            bestDown = under;
            bestIsObject = isObject;
            deepest = depth;
        }
        Store32(bestAt, best);
        const bool hasBest = Short(bestAt) != -1;
        if (hasBest && bestIsWalkable)
        {
            Copy(normalAt, Contact(body, bestAt) + 36, 12);
            Call(ctx, base, vector3d_normalize_with_fallback, normalAt, kUp);
            Call(ctx, base, decal_set_surface, ground, Load32(question + 88), bestAt, normalAt);
            SetAnswer(kIsOnGround);
        }
        // (Into 12 comes the contact that holds it, but only its direction is used)
        else if (True(Call(ctx, base, character_find_what_holds_it, ground, question, moves, down, hitNormalAt, frame.Address(12),
            ground + 112, answer + 12)))
        {
            Call(ctx, base, decal_set_surface, ground, Load32(question + 88), otherAt, hitNormalAt);
            if (hasBest)
            {
                SetAnswer(kIsOnGround);
                if (!bestIsWalkable)
                    Store32(answer + 8, best);
            }
        }
        else
            SetAnswer(kIsInAir);
    }
    else
    {
        const bool isInAir = (bits & 0x18) != 0;
        if ((bits & 2) != 0 || isInAir)
            Call(ctx, base, record_reset_with_default, ground, 0u);
        if (isInAir)
            SetAnswer(kIsInAir);
    }

    // A body that rests isn't in the air, whatever was found
    if (!True(Call(ctx, base, physics_any_body_is_active, body)))
        Store32(answer + 4, Load32(answer + 4) & ~kIsInAir);
    // It was attached to an object: is it still?
    const uint32_t object = Load32(question + 4);
    if (object != kNone && Load32(question + 8) == kNone)
    {
        // It has no speed of its own on it
        Copy(ground, kZeroVector, 12);
        if ((Load32(answer + 4) & kIsInAir) == 0 && Load16(answer + 8) != 0xFFFF && Load32(Contact(body, answer + 8) + 20) == object)
        {
            Store32(answer, object);
            Copy(ground, kZeroVector, 12);
            Store8(ground + 98, 0);
        }
    }
    if (touchesSpecial)
        Store32(answer + 8, Load32(kNoContact));
    Store8(ground + 99, Load8(ground + 99) & ~2u);
    return ctx.r3.u32;
})

// Sets for this tick how much the hands of a unit hold on to its weapon and to its vehicle, and whether its weapon swings; and plays the
// sounds that belong to its animations.
//   In:  r3 unit; r4 and r5 passed on to the sounds
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(8210DFF8, unit_update_grip, {
    constexpr uint32_t kBoardSize = 300, kEntrySizes = 0x8273DDF4;             // see types/mixing_boards.h
    constexpr uint32_t kFirstWeight = 20, kFirstOverlay = 28, kFirstAim = 44;  // in a mixing board
    constexpr uint32_t kWeaponIk = 5, kModeIk = 6, kPendulumOn = 7;            // weights
    constexpr uint32_t kShortTime = 0x8203AA44, kHandTime = 0x82058684, kSwingsAtLeast = 0x820265BC;
    constexpr uint32_t kToNothing = 1, kToAll = 3;  // where a weight goes to
    const uint32_t unit = ctx.r3.u32, a = ctx.r4.u32, b = ctx.r5.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 160);
    const uint32_t data = Data(ctx, unit), animations = data + uint32_t(Short(data + 336)), triggers = data + uint32_t(Short(data + 1018));
    if (!True(Call(ctx, base, animation_state_keyframes_enabled, animations)))
        return ctx.r3.u32;
    const bool holdsVehicle = True(Call(ctx, base, object_can_use_seat_animation, unit));
    bool holdsWeapon = True(Call(ctx, base, unit_animation_leads_body, unit));
    const bool letsGoSlowly = !True(Call(ctx, base, object_animation_has_playback_flag, unit, 0u));
    if (const uint32_t now = Data(ctx, unit); Load8(now + 602) != 255 && Load8(now + 603) != 255)
        holdsWeapon = false;  // one in each hand

    // Entries on the mixing board of its animations
    const auto Entry = [&](uint32_t first, uint32_t kind, uint32_t number) {
        const uint32_t which = Load32(animations + 116), board = which <= 2 ? kMixingBoards + which * kBoardSize : 0;
        return animations + 176 + Load32(board + first) + number * Load32(kEntrySizes + kind * 4);
    };
    const auto GoTo = [&](uint32_t weight, uint32_t goal, uint32_t priority, double seconds) {
        ctx.f1.f64 = seconds;
        return Call(ctx, base, smooth_number_set_goal, weight, goal, priority);
    };
    const auto LetGoAtOnce = [&](uint32_t weight) {
        Store16(weight + 2, Load16(weight));
        Store16(weight + 4, 0);
        Store16(weight + 6, 0);
        Store8(weight + 9, kToNothing);
        Store16(weight, Load16(kBoardGoals + 2));
    };
    const uint32_t vehicleWeight = Entry(kFirstWeight, 0, kModeIk);
    if (holdsVehicle)
        Call(ctx, base, smooth_number_update, GoTo(vehicleWeight, kToAll, 5, Real(kChangeTime)));
    else if (letsGoSlowly)
        Call(ctx, base, smooth_number_update, GoTo(vehicleWeight, kToNothing, 5, Real(kShortTime)));
    else
        LetGoAtOnce(vehicleWeight);
    const uint32_t weaponWeight = Entry(kFirstWeight, 0, kWeaponIk);
    if (holdsWeapon)
        Call(ctx, base, smooth_number_update, GoTo(weaponWeight, kToAll, 2, Real(kHandTime)));
    else if (letsGoSlowly)
        Call(ctx, base, smooth_number_update, GoTo(weaponWeight, kToNothing, 3, Real(kShortTime)));
    else
        LetGoAtOnce(weaponWeight);

    // Sounds of the animations: those of its vehicle, and those of its weapon
    Call(ctx, base, unit_play_effects_6, unit, Load32(data + 16), a, b);
    if (Load8(data + 602) != 255 && Load32(animations + 136) != kNone && Load32(animations + 140) != kNone)
    {
        constexpr uint32_t kWeapons = 608;
        const uint32_t now = Data(ctx, unit);
        const int32_t held = int8_t(Load8(now + 602));
        Call(ctx, base, unit_play_effects_5, unit, held == -1 ? kNone : Load32(now + kWeapons + uint32_t(held) * 4), a, b);
        Store16(triggers, Load16(triggers) & ~1u);
    }

    // The weapon swings on its back or belt only when nothing else moves the body
    constexpr uint32_t kAllowedAction = 491;
    bool swings = IsPlaying(Entry(kFirstAim, 3, 4));
    if (const uint32_t overlay = Entry(kFirstOverlay, 1, 2); IsPlaying(overlay) && Load32(overlay + 4) != kAllowedAction)
        swings = false;
    if (True(Call(ctx, base, animation_state_has_resource_data, animations)) || Real(data + 1688) < Real(kSwingsAtLeast))
        swings = false;
    GoTo(Entry(kFirstWeight, 0, kPendulumOn), swings ? kToAll : kToNothing, 5, Real(swings ? kChangeTime : kShortTime));
    return ctx.r3.u32;
})
