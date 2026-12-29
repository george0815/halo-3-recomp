// Functions that move an animation on, change a number smoothly, find out what a body touches, and ask which breakable parts of the level
// are still whole.
//
// They call other functions of the game or change its memory, in the same order as the original.
// H3Native/README.md explains how to read these functions; names are guesses.

#include "game/game_state_layout.h"
#include "objects/call_helpers.h"
#include "replace.h"
#include "types/variables_levels.h"
#include "types/variables_objects.h"
#include "types/variables_program.h"
#include "types/string_names.h"

#include <algorithm>
#include <cstdint>

namespace names = h3::native::names;  // the game's own names for parts, animations and values

H3_GAME_FUNCTION(82084740, data_iterator_next);
H3_GAME_FUNCTION(82088C60, tag_resource_data_get);
H3_GAME_FUNCTION(820A0D80, objects_find_near);
H3_GAME_FUNCTION(820A9548, vehicle_get_physics_type);
H3_GAME_FUNCTION(820BAB88, cluster_reference_from_point);  // pvs_set_camera
H3_GAME_FUNCTION(820C7CE0, path_line_record_initialize);
H3_GAME_FUNCTION(820C7D90, actor_path_request_set_actor);
H3_GAME_FUNCTION(820D04C8, data_next_handle);
H3_GAME_FUNCTION(820DF848, animation_state_holds);
H3_GAME_FUNCTION(820E0028, animation_graph_find_animation);
H3_GAME_FUNCTION(820E00E8, animation_blend_get_dominant_id);
H3_GAME_FUNCTION(820E01E0, animation_frame_in_other);
H3_GAME_FUNCTION(820E0278, animation_channel_event_mask_update);
H3_GAME_FUNCTION(820E0520, animation_tell_events_between);
H3_GAME_FUNCTION(820E09E8, animation_frame_part);
H3_GAME_FUNCTION(820E6368, short_to_real_scaled);
H3_GAME_FUNCTION(820E8F68, body_part_set_speed);
H3_GAME_FUNCTION(820EB078, body_part_push);
H3_GAME_FUNCTION(820EDAF8, animation_state_seek);
H3_GAME_FUNCTION(820EF648, shape_get_material);
H3_GAME_FUNCTION(820EF7D8, contact_get_material);
H3_GAME_FUNCTION(820F0868, animation_fixed_to_real);
H3_GAME_FUNCTION(820F0BD0, plane_update_steering);
H3_GAME_FUNCTION(820F0E68, vehicle_steer_towards);
H3_GAME_FUNCTION(82101F40, animation_pick_next_random_for);
H3_GAME_FUNCTION(8210BAA8, character_find_ground);
H3_GAME_FUNCTION(82196B98, avoidance_add_object);
H3_GAME_FUNCTION(821EC7B0, data_next_index);
H3_GAME_FUNCTION(8222B760, breakable_surface_is_whole);
H3_GAME_FUNCTION(8223AEB0, effect_location_next);
H3_GAME_FUNCTION(8223AFA0, effect_get_node_matrix);
H3_GAME_FUNCTION(822DF388, ground_contact_update);
H3_GAME_FUNCTION(823331B0, object_get_box_for_drawing);
H3_GAME_FUNCTION(82344320, object_count_stuck_projectiles);
H3_GAME_FUNCTION(8236F818, tank_update_steering);
H3_GAME_FUNCTION(823705B0, jeep_update_steering);
H3_GAME_FUNCTION(82371320, alien_scout_update_steering);
H3_GAME_FUNCTION(823729E8, alien_fighter_update_steering);
H3_GAME_FUNCTION(823743C0, walker_update_steering);
H3_GAME_FUNCTION(82375980, vtol_get_steering);
H3_GAME_FUNCTION(82377540, chopper_update_steering);
H3_GAME_FUNCTION(8263B5A0, havok_body_is_awake);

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

    // The data of a tag, by its number
    uint32_t TagOf(uint32_t tag) { return Load32(Load32(kTagAddresses) + (tag & 0xFFFF) * 8 + 4); }
}

// Tests the objects that are near an actor's way, one after the other, for whether they are in it.
//   In:  r3 actor, or -1; r4 what it can do about them, one bit each (obstacles in types/way_links.h); r5 which axis is up, and r6 whether it
//        points up or down; r7 the settings of the search; r8 and r9 where to put them, or 0: those that are in the way, and those that it can
//        do something about; r10 where the way begins; f1 how far it goes; on the stack: +84 the goal, +100 the way's direction, +108 the
//        direction in which it looks, or 0, +116 and +124 two objects that don't count, or -1 (it begins at the first)
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(820D0528, actor_test_way_for_objects, {
    constexpr uint32_t kStationary = 1, kTypes = 5323, kMost = 512, kLittleHigher = 0x82022838;  // 0.05
    const uint32_t actor = ctx.r3.u32, abilities = ctx.r4.u32, upAxis = ctx.r5.u32, isPositive = ctx.r6.u32, settings = ctx.r7.u32;
    const uint32_t inTheWay = ctx.r8.u32, usable = ctx.r9.u32, start = ctx.r10.u32, stack = ctx.r1.u32;
    const uint32_t goal = Load32(stack + 84), direction = Load32(stack + 100), facing = Load32(stack + 108);
    const uint32_t from = Load32(stack + 116), last = Load32(stack + 124);
    const double length = ctx.f1.f64;
    GuestFrame frame(ctx, base, 2240);
    const uint32_t area = frame.Address(0), above = frame.Address(8), way = frame.Address(32), nearby = frame.Address(128);

    Call(ctx, base, path_line_record_initialize, way, start, upAxis, abilities, settings, direction, from, last);
    // Whose way is it?
    if (actor != kNone)
        Call(ctx, base, actor_path_request_set_actor, actor, goal, facing, upAxis, isPositive, way);
    // In which room of the level does it begin?
    if (from != kNone)
        Store32(area, Load32(Data(ctx, from) + 28));
    else
    {
        {
            ppc::FlushModeOff flushModeOff(ctx);
            StoreFloat(above, Real(start));
            StoreFloat(above + 4, Real(start + 4));
            StoreFloat(above + 8, Real(start + 8) + Real(kLittleHigher));
        }
        Call(ctx, base, cluster_reference_from_point, area, above);
    }

    // Everything within the length of the way, up to 512 objects
    ctx.f1.f64 = length;
    uint32_t result = Call(ctx, base, objects_find_near, kStationary, kTypes, area, start, 0u, nearby, kMost);
    const int32_t count = int16_t(result);
    for (int32_t i = 0; i < count; ++i)
        result = Call(ctx, base, avoidance_add_object, actor, Load32(nearby + uint32_t(i) * 4), way, upAxis, isPositive, inTheWay, usable);
    return result;
})

// Changes a number smoothly to the one that is wanted, over some time and along one of seven curves.
//   In:  r3 {the number, +2 where it began, +4 how long it takes, +6 how much time is left (2 bytes each), +8 (byte) which curve, +9
//        (byte) which of the wanted numbers, 0 when it is there}
//   Out: r3 = 0
// (name unconfirmed)
H3_REPLACE_INT(820D7278, smooth_number_update, {
    constexpr uint32_t kTimeScaleValue = 0x820332B0, kNumberScaleValue = 0x8200099C, kTwo = 0x820242D8;
    const uint32_t state = ctx.r3.u32, which = Load8(state + 9);
    if (which == 0)
        return 0;
    const int32_t number = Short(state);
    const uint32_t wantedBits = Load16(kBoardGoals + which * 2);
    const int32_t wanted = int16_t(wantedBits);
    if (number == wanted)
    {
        Store16(state + 2, uint32_t(number));
        Store16(state + 4, 0);
        Store16(state + 6, 0);
        Store8(state + 9, 0);
        return 0;
    }
    const auto Arrive = [&](uint32_t begin) {
        Store16(state + 2, begin);
        Store16(state + 4, 0);
        Store16(state + 6, 0);
        Store8(state + 9, which);
        Store16(state, Load16(kBoardGoals + which * 2));
        return 0u;
    };
    if (Load16(state + 4) == 0)
        return Arrive(uint32_t(number));

    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 160);
    const uint32_t wantedAt = frame.Address(0), time = TlsSlot(ctx, kGameTime);
    Store16(wantedAt, wantedBits);
    if ((Load32(kTimeScaleGuard) & 1) == 0)
    {
        StoreFloat(kTimeScale, Real(kTimeScaleValue));
        Store32(kTimeScaleGuard, Load32(kTimeScaleGuard) | 1);
    }
    const double timeScale = Real(kTimeScale);
    // Is this the last step?
    if (Short(state + 6) <= int16_t(ppc::Fctiwz(Single(timeScale * Real(time + 8)))))
        return Arrive(uint32_t(number));

    // How much of the way is done, 0 to 1
    const auto FromFixed = [&](PPCFunc* function, uint32_t at) {
        Call(ctx, base, function, at);
        return ctx.f1.f64;
    };
    const double left = Single(FromFixed(animation_fixed_to_real, state + 6) - Real(time + 8));
    const double begin = FromFixed(short_to_real_scaled, state + 2);
    const double difference = Single(FromFixed(short_to_real_scaled, wantedAt) - begin);
    const double one = Real(kOne), half = Real(kHalf), smallest = Real(kAlmostNothing);
    double part = Single(one - Single(left / FromFixed(animation_fixed_to_real, state + 4)));
    if (!(part > smallest))
        part = smallest;
    else if (part >= one)
        part = one;
    const bool isFirstHalf = part < half;
    // The second half of a curve for both ends: the first half, turned around
    const auto Doubled = [&] { return Single(Single(part - half) * Real(kTwo)); };
    switch (Load8(state + 8))
    {
    case 1:  // fast, then slow
        part = Single(Single(one - part) * part + part);
        break;
    case 2:
        part = Single(Single(Single(one - part) * part) * part + part);
        break;
    case 3:  // slow, then fast
        part = Single(part * part);
        break;
    case 4:
        part = Single(Single(part * part) * part);
        break;
    case 5:  // slow at both ends
        if (isFirstHalf)
        {
            part = Single(part * Real(kTwo));
            part = Single(Single(Single(part * part) * part) * half);
        }
        else
        {
            part = Doubled();
            part = Single(Single(one - part) * part + part);
            part = Single(part * half + half);
        }
        break;
    case 6:
        if (isFirstHalf)
        {
            part = Single(part * Real(kTwo));
            part = Single(Single(part * part) * half);
        }
        else
        {
            part = Doubled();
            part = Single(Single(Single(one - part) * part) * part + part);
            part = Single(part * half + half);
        }
        break;
    default:  // steady
        break;
    }

    const double exact = Single(part * difference + begin);
    if ((Load32(kFractionScaleGuard) & 1) == 0)
    {
        Store32(kFractionScaleGuard, Load32(kFractionScaleGuard) | 1);
        StoreFloat(kFractionScale, Real(kNumberScaleValue));
    }
    // Never past either end
    const int32_t numberNow = Short(state);
    const int32_t from = Short(state + 2);
    const int32_t rounded = int16_t(ppc::Fctiwz(Single(Real(kFractionScale) * exact)));
    const int32_t next = std::clamp(rounded, std::min(from, wanted), std::max(from, wanted));
    Store16(state, uint32_t(next));
    Store16(state + 6, ToWhole(Single(timeScale * left)));
    if (next != numberNow)
        return 0;
    // Too small a step to be seen. Move it by one, so that it comes there at last
    if (next < wanted)
        Store16(state, uint32_t(next + 1));
    else if (next > wanted)
        Store16(state, uint32_t(next - 1));
    else if (const uint32_t whichNow = Load8(state + 9); whichNow != 0)
    {
        // It is there
        Store16(state + 2, uint32_t(next));
        Store16(state + 4, 0);
        Store16(state + 6, 0);
        Store8(state + 9, whichNow);
        Store16(state, Load16(kBoardGoals + whichNow * 2));
    }
    return 0;
})

// Lets a vehicle steer, each kind in its own way.
//   In:  r3 its state {the angle of the wheel, +4 where the sticks are kept, ..}; r4 the vehicle
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(820DC348, vehicle_update_steering, {
    constexpr uint32_t kStick = 496, kForward = 96, kUp = 108;  // in a vehicle's data
    constexpr uint32_t kLargestAngle = 0x82001470, kCurve = 0x8202B128;  // 10 degrees and 1.2
    const uint32_t state = ctx.r3.u32, vehicle = ctx.r4.u32;
    GuestFrame frame(ctx, base, 112);
    const uint32_t kind = Call(ctx, base, vehicle_get_physics_type, vehicle);
    // The arguments that vehicle_steer_towards takes from the stack
    const auto SetStackArguments = [&](uint32_t sticksAt) {
        Store32(frame.Address(44), 0);
        Store32(frame.Address(36), 0);
        Store32(frame.Address(28), sticksAt);
        Store8(frame.Address(23), 0);
        Store8(frame.Address(15), 0);
        Store32(frame.Address(4), 0);
    };
    switch (kind)
    {
    case 0:
        return Call(ctx, base, tank_update_steering, state, vehicle);
    case 1:
        return Call(ctx, base, jeep_update_steering, state, vehicle);
    case 2:
        return Call(ctx, base, plane_update_steering, state, vehicle);
    case 3:
        return Call(ctx, base, alien_scout_update_steering, state, vehicle);
    case 4:
        return Call(ctx, base, alien_fighter_update_steering, state, vehicle);
    case 6:
        return Call(ctx, base, walker_update_steering, state, vehicle);
    case 7:
    {
        // How it turns depends on what is around it
        const uint32_t sticks = frame.Address(56), wheel = frame.Address(48), data = Data(ctx, vehicle), speeds = Load32(TagOf(Load32(data)) + 872);
        Call(ctx, base, vtol_get_steering, vehicle, sticks);
        SetStackArguments(state + 4);
        StoreFloat(wheel, Real(kLargestAngle));
        StoreFloat(wheel + 4, Real(kCurve));
        ctx.f1.f64 = Real(sticks);
        ctx.f2.f64 = Real(sticks + 4);
        const uint32_t result = Call(ctx, base, vehicle_steer_towards, vehicle, data + kForward, data + kUp, 0u, 0u, wheel, speeds, 0u);
        StoreFloat(state, ctx.f1.f64);
        return result;
    }
    case 8:
        return Call(ctx, base, chopper_update_steering, state, vehicle);
    case 9:
    {
        const uint32_t data = Data(ctx, vehicle), wheel = Load32(TagOf(Load32(data)) + 896);
        SetStackArguments(0);
        ctx.f1.f64 = Real(data + kStick);
        ctx.f2.f64 = Real(data + kStick + 4);
        const uint32_t result = Call(ctx, base, vehicle_steer_towards, vehicle, data + kForward, data + kUp, 0u, 0u, wheel, 0u, 0u);
        StoreFloat(state, ctx.f1.f64);
        return result;
    }
    default:
        return kind;  // it doesn't steer
    }
})

// Moves an animation on to a new picture (frame), and collects what happens on the way, such as a foot that touches the ground. At the end
// it stays on the last picture, or goes on from the start or with another version of the animation.
//   In:  r3 state {graph, +4 name, +8 animation, +12 (2 bytes) settings: 2 it repeats, 32 always the same version, .., +20 how strong, +24
//        the picture, +28 what part is over, .., +44 (2 bytes) what happened now, +46, +48, +50 (byte) 2: at the end, 4: it stays there,
//        16: it moved}; f1 the new picture; r5 the object's animations; r6 function to call for each thing that happens, or 0; r7 passed
//        on to it
//   Out: r3 = 1 when it moved, else 0
// (name unconfirmed)
H3_REPLACE_INT(820DF8C0, animation_state_move_to_frame, {
    constexpr uint32_t kFullStrength = 0x8202215C;  // 0.95
    constexpr uint32_t kRepeats = 2, kSameVersion = 32;                   // settings
    constexpr uint32_t kAtEnd = 2, kStays = 4, kTurned = 8, kMoved = 16;  // bits at +50
    constexpr uint32_t kEndReached = 4, kBeginsAgain = 5;                 // what the function is told
    const uint32_t state = ctx.r3.u32, animations = ctx.r5.u32, tell = ctx.r6.u32, tellData = ctx.r7.u32;
    const double target = ctx.f1.f64;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 256);
    const uint32_t settingsAt = frame.Address(0), mainAt = frame.Address(4), dataAt = frame.Address(8), graphAt = frame.Address(16);
    const uint32_t nextAt = frame.Address(24), animationAt = frame.Address(32), told = frame.Address(48);
    const double zero = Real(kZero), one = Real(kOne);
    const uint32_t settings = Load16(state + 12), graph = TagOf(Load32(state));
    Store16(settingsAt, settings);

    // Looks an animation up. Two places on the stack get the graph that it is in, and its data
    const auto Find = [&](uint32_t which, uint32_t at) {
        Store32(at, 0);
        Store32(graphAt, 0);
        Call(ctx, base, animation_graph_find_animation, graph, which, graphAt, at);
        return Load32(at);
    };
    // Of several mixed animations, the one that counts most
    const auto Main = [&] { return Load32(Call(ctx, base, animation_blend_get_dominant_id, mainAt, state)); };
    const auto Repeats = [&] { return (Load16(state + 12) & kRepeats) != 0; };
    const auto Bits = [&](uint32_t remove, uint32_t add) { Store8(state + 50, (Load8(state + 50) & ~remove) | add); };
    const auto PartAt = [&](uint32_t animation, double picture) {
        ctx.f1.f64 = picture;
        Call(ctx, base, animation_frame_part, animation);
        return ctx.f1.f64;
    };
    const auto InMain = [&](uint32_t animation, uint32_t mainData, double picture) {
        ctx.f1.f64 = picture;
        Call(ctx, base, animation_frame_in_other, animation, mainData);
        return ctx.f1.f64;
    };
    // Collects what happens between two pictures
    const auto Collect = [&](uint32_t mainGraph, uint32_t mainData, double from, double to) {
        ctx.f1.f64 = from;
        ctx.f2.f64 = to;
        return Call(ctx, base, animation_tell_events_between, mainGraph, mainData, settingsAt, 0u, 0u, tell, tellData);
    };
    const auto Tell = [&](uint32_t what, double picture) {
        Store32(told + 4, what);
        Store32(told, ToWhole(picture));
        CallIndirect(ctx, base, tell, told, tellData);
    };
    const auto Finish = [&] {
        Call(ctx, base, animation_channel_event_mask_update, state, 1u);
        return uint32_t(Load8(state + 50) >> 4 & 1);
    };

    uint32_t playing = Load32(state + 8);
    uint32_t animation = Find(playing, animationAt);
    const double before = Real(state + 24) < zero ? zero : Real(state + 24), now = target < zero ? zero : target;
    double count = double(Short(animation + 16)), last = Single(count - one);
    // An animation that a player's own movement plays ends one picture earlier while it is mixed with another one
    if (Load32(state + 4) == names::kUserAnimation && True(Call(ctx, base, animation_state_holds, state)) && (settings & kRepeats) != 0
        && Real(state + 20) < Real(kFullStrength))
    {
        count = last;
        last = Single(last - one);
    }
    uint32_t main = Main();
    uint32_t mainData = Find(main, dataAt), mainGraph = Load32(graphAt);
    const double mainBefore = InMain(animation, mainData, before), mainNow = InMain(animation, mainData, now);
    Call(ctx, base, animation_channel_event_mask_update, state, 0u);
    Store16(state + 48, Load16(state + 44) | Load16(state + 48));
    Store16(state + 44, 0);
    Bits(kMoved, 0);

    if (Single(now - before) == zero && (Load8(state + 50) & kTurned) == 0)
    {
        // It doesn't move. Only note if it is at its end
        if (before < last)
            return Finish();
        const double limit = Single(count - Real(kAlmostNothing)), picture = Real(state + 24);
        StoreFloat(state + 24, picture > limit ? limit : picture);
        StoreFloat(state + 28, one);
        Bits(0, kAtEnd);
        if (Repeats())
            Bits(kStays, 0);
        else
            Bits(0, kStays);
        return Finish();
    }
    Bits(kTurned | kAtEnd | kStays, kMoved);
    if (!(before < last))
    {
        StoreFloat(state + 28, one);
        Bits(0, kAtEnd);
        if (Repeats())
            Bits(kStays, 0);
        else
            Bits(0, kStays);
    }

    // The things that happen may already have started another animation. Then this one is over
    const auto IsSame = [&] { return Load32(state + 8) == playing; };
    const auto IsSameWithMain = [&] { return IsSame()
        && Load32(Call(ctx, base, animation_blend_get_dominant_id, graphAt, state)) == main; };
    uint32_t happened = Collect(mainGraph, mainData, mainBefore, mainNow);
    if (!IsSame())
        return Finish();
    Store16(state + 44, Load16(state + 44) | happened);
    StoreFloat(state + 24, now);
    StoreFloat(state + 28, PartAt(animation, now));
    if (now < count)
        return Finish();

    // Past the last picture
    Bits(0, kAtEnd);
    StoreFloat(state + 24, last);
    StoreFloat(state + 28, one);
    happened = Collect(mainGraph, mainData, mainNow, Real(kLargest));
    if (!IsSameWithMain())
        return Finish();
    Store16(state + 44, Load16(state + 44) | happened);
    const bool repeats = Repeats();
    if (!repeats)
    {
        ctx.f1.f64 = last;
        Call(ctx, base, animation_state_seek, state);
        if (tell != 0)
            Tell(kEndReached, last);
        return Finish();
    }
    if (tell != 0)
    {
        Tell(kBeginsAgain, last);
        if (!IsSameWithMain() || Repeats() != repeats)
            return Finish();
    }

    // Begin again: at the picture that it is made for, or with another version
    const double over = Single(now - count);
    double begin = double(Short(animation + 8));
    Store16(state + 48, 0);
    Store16(state + 46, 0);
    if ((Load16(settingsAt) & kSameVersion) == 0 && begin == zero)
    {
        Store32(nextAt, playing);
        const uint32_t next = Load32(Call(ctx, base, animation_pick_next_random_for, nextAt, animations, Load32(state + 8)));
        StoreFloat(state + 24, zero);
        StoreFloat(state + 28, zero);
        Store32(state + 8, next);
        playing = next;
        // The first of the two places keeps what it had, if the animation isn't found
        Call(ctx, base, animation_graph_find_animation, graph, next, graphAt, animationAt);
        animation = Load32(animationAt);
        last = Single(double(Short(animation + 16)) - one);
        main = Load32(Call(ctx, base, animation_blend_get_dominant_id, animationAt, state));
        mainData = Find(main, dataAt);
        mainGraph = Load32(graphAt);
    }
    double picture = Single(begin + over);
    if ((picture > zero ? picture : zero) >= last)
        picture = last;
    else if (!(picture > zero))
        picture = zero;
    StoreFloat(state + 24, picture);
    StoreFloat(state + 28, PartAt(animation, picture));
    happened = Collect(mainGraph, mainData, begin, picture);
    if (IsSameWithMain())
        Store16(state + 44, Load16(state + 44) | happened);
    return Finish();
})

// Lets the physics find out what an object touches, once more. (What it finds is thrown away; the asking itself makes the physics remember
// it.)
//   In:  r3 the object
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(820E3F98, object_refresh_contacts, {
    constexpr uint32_t kIsOn = 0x321CD, kBusy = 548;  // slot: the physics' world {.., (byte) on}; slot: (byte) don't answer
    constexpr uint32_t kHasBody = 1u << 8, kWasAsleep = 1u << 9;      // settings of an object
    constexpr uint32_t kNotOurs = 0x80000000, kRoom = 0x800, kKind = 21;
    const uint32_t object = ctx.r3.u32, world = TlsSlot(ctx, tls::kObjectBroadphase);
    if (Load8(world + kIsOn) == 0)
        return object;
    const uint32_t busyAt = Load32(ctx.r13.u32) + kBusy, settings = Load32(Data(ctx, object) + 4);
    Store8(busyAt, 1);
    if ((settings & kHasBody) == 0 || (settings & kWasAsleep) == 0)
    {
        Store8(busyAt, 0);
        return object;
    }
    GuestFrame frame(ctx, base, 32896);
    // Two lists {address, +4 how many, +8 room, with a bit when that isn't their own memory}, which begin with room on the stack
    const uint32_t ownerAt = frame.Address(0), box = frame.Address(16), bodies = frame.Address(48), others = frame.Address(16448);
    Call(ctx, base, object_get_box_for_drawing, object, box);
    Store32(others + 4, 0);
    Store32(bodies + 4, 0);
    Store32(others, others + 12);
    Store32(ownerAt, world + ((object & 0xFFFF) + 2932) * 28);
    Store32(bodies, bodies + 12);
    Store32(others + 8, kNotOurs | kRoom);
    Store32(bodies + 8, kNotOurs | kRoom);
    uint32_t result = CallMethod(ctx, base, world, 28, ownerAt, box, 1u, others, bodies);
    // A list that became too long has memory of its own now, 8 bytes for each entry
    if (const uint32_t room = Load32(bodies + 8); (room & kNotOurs) == 0)
        result = ReleaseMemory(ctx, base, bodies, room << 3, kKind);
    if (const uint32_t room = Load32(others + 8); (room & kNotOurs) == 0)
        result = ReleaseMemory(ctx, base, others, room << 3, kKind);
    Store8(busyAt, 0);
    return result;
})

// Stops all moving bodies of an object: neither speed nor turning.
//   In:  r3 the object
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(820ECEA8, object_stop_bodies, {
    // A set: {.., +32 the bodies {.., +64 that of the physics {.., +168 (byte) kind}}, +36 how many}
    constexpr uint32_t kSetSize = 144, kBodySize = 72, kMovable = 6;
    const uint32_t object = ctx.r3.u32, handle = Load32(Data(ctx, object) + 160);
    uint32_t result = object;
    if (handle == kNone)
        return result;
    const uint32_t set = Load32(Load32(kPhysicsBodies) + 68) + (handle & 0xFFFF) * kSetSize;
    GuestFrame frame(ctx, base, 48);
    const uint32_t answer = frame.Address(0);
    for (int32_t i = 0; i < int32_t(Load32(set + 36)); ++i)
    {
        const uint32_t body = Load32(set + 32) + uint32_t(i) * kBodySize;
        if (Load8(Load32(body + 64) + 168) != kMovable)
            continue;
        // Is it awake? One that sleeps has no speed anyway
        result = Call(ctx, base, havok_body_is_awake, answer, Load32(body + 64));
        if (Load8(result) == 0)
            continue;
        Call(ctx, base, body_part_set_speed, set, uint32_t(i), kZeroVector);
        result = Call(ctx, base, body_part_push, set, uint32_t(i), kZeroVector);
    }
    return result;
})

// Finds the material that a body touches. A shape of the physics can be made of others, so this looks through all of them.
//   In:  r3 the shape {.., +12 its kind, ..}; r4 its body, or 0; r5 passed on; r6 which part of it; r7 and r8 where two numbers of the
//        material go; r9 where the material goes
//   Out: r3 = 1 when one was found, else 0
// (name unconfirmed)
H3_REPLACE_INT(820EF648, shape_get_material, {
    constexpr uint32_t kGetFirst = 8, kGetNext = 12, kGetPart = 20;  // places in a list of shapes' own functions
    const uint32_t shape = ctx.r3.u32, bodyOf = ctx.r4.u32, where = ctx.r5.u32, part = ctx.r6.u32;
    const uint32_t first = ctx.r7.u32, bouncesTo = ctx.r8.u32, material = ctx.r9.u32, kind = Load32(shape + 12);
    GuestFrame frame(ctx, base, 592);
    switch (kind)
    {
    case 12:
    case 13:  // a moved or turned shape has one other inside
        return Call(ctx, base, shape_get_material, Load32(shape + 24), bodyOf, where, part, first, bouncesTo, material);
    case 27:
    case 28:
        return Call(ctx, base, shape_get_material, Load32(shape + 20), bodyOf, where, part, first, bouncesTo, material);
    case 2:
    case 10:
    case 18:  // a list of shapes: the first one that has a material counts
    {
        const uint32_t list = shape + 16, room = frame.Address(0);
        uint32_t result = 0;
        uint32_t key = CallMethod(ctx, base, list, kGetFirst);
        while (key != kNone && !True(result))
        {
            const uint32_t inside = CallMethod(ctx, base, list, kGetPart, key, room);
            result = Call(ctx, base, shape_get_material, inside, bodyOf, where, key, first, bouncesTo, material);
            key = CallMethod(ctx, base, list, kGetNext, key);
        }
        return result;
    }
    case 25:
        return 0;
    default:
        Call(ctx, base, contact_get_material, shape, bodyOf, where, part, first, bouncesTo, material);
        return 1;
    }
})

// Multiplies two rotations: the result turns by the second one first, then by the first.
//   In:  r3 and r4 the rotations, 9 fractions each; r5 where the result goes, which may be one of them
//   Out: r3 = r5
// (name unconfirmed)
H3_REPLACE_INT(820F2DF0, matrix3x3_multiply, {
    const uint32_t result = ctx.r5.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    // Read both first, because the result may be written over one of them
    double a[9], b[9];
    for (uint32_t i = 0; i < 9; ++i)
    {
        a[i] = Real(ctx.r3.u32 + i * 4);
        b[i] = Real(ctx.r4.u32 + i * 4);
    }
    // The three products of each number are added in the order of the original, because rounding makes a difference
    const auto Sum = [&](uint32_t row, uint32_t column, uint32_t first, uint32_t second, uint32_t third) {
        const auto Product = [&](uint32_t k, double sum) { return Single(a[column + k * 3] * b[row * 3 + k] + sum); };
        const double begin = Single(a[column + first * 3] * b[row * 3 + first]);
        StoreFloat(result + (row * 3 + column) * 4, Product(third, Product(second, begin)));
    };
    Sum(0, 0, 1, 0, 2);
    Sum(0, 1, 0, 1, 2);
    Sum(0, 2, 0, 1, 2);
    Sum(1, 0, 0, 1, 2);
    Sum(1, 1, 1, 2, 0);
    Sum(1, 2, 1, 2, 0);
    Sum(2, 0, 1, 0, 2);
    Sum(2, 1, 1, 2, 0);
    Sum(2, 2, 1, 2, 0);
    return result;
})

// Is any player inside of an effect, as far as it reaches?
//   In:  nothing
//   Out: r3 = 1 or 0
// (name unconfirmed)
H3_REPLACE_INT(820F7AD8, effects_contain_a_player, {
    constexpr uint32_t kEffectSize = 156;  // slot {.., +4 settings (2: it is over), +8 tag, .., +92 its first place}
    constexpr uint32_t kPlaceSize = 64;     // slot {.., +2 (2 bytes) which part of an object, +8 the next, .., +52 where}
    const uint32_t effects = TlsSlot(ctx, tls::kEffects);
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 192);
    const uint32_t walk = frame.Address(20), matrix = frame.Address(32);  // {scale, +4 rotation (9), +40 place}
    uint32_t handle = Call(ctx, base, data_next_handle, effects, kNone);
    while (handle != kNone)
    {
        const uint32_t effect = Load32(effects + 68) + (handle & 0xFFFF) * kEffectSize, definition = TagOf(Load32(effect + 8));
        if ((Load32(effect + 4) & 2) == 0 && Real(definition + 28) != Real(kZero))
        {
            BeginTableSearch(walk, TlsSlot(ctx, kPlayers));
            while (const uint32_t player = Call(ctx, base, data_iterator_next, walk))
            {
                const uint32_t unit = Load32(player + 40);
                if (unit == kNone)
                    continue;
                const uint32_t body = Data(ctx, unit);
                uint32_t next = Load32(effect + 92);
                for (;;)
                {
                    const uint32_t found = Call(ctx, base, effect_location_next, effect, next, 0u);
                    if (found == kNone)
                        break;
                    const uint32_t place = TlsElement(ctx, tls::kEffectLocations, found, kPlaceSize), node = Load16(place + 2);
                    next = Load32(place + 8);
                    double at[3];
                    const auto ReadPlace = [&] {
                        for (uint32_t i = 0; i < 3; ++i)
                            at[i] = Real(place + 52 + i * 4);
                    };
                    ReadPlace();
                    if (node != 0xFFFF)
                    {
                        // The place is on a part of an object: bring it into the world
                        Call(ctx, base, effect_get_node_matrix, effect, node, matrix);
                        ReadPlace();
                        const double scale = Real(matrix), y = Single(at[1] * scale), z = Single(at[2] * scale), x = Single(at[0] * scale);
                        for (uint32_t i = 0; i < 3; ++i)
                        {
                            const uint32_t column = matrix + 4 + i * 4;
                            const double sum = Single(Real(column + 24) * z + Single(Real(column + 12) * y));
                            at[i] = Single(Single(x * Real(column) + sum) + Real(matrix + 40 + i * 4));
                        }
                    }
                    // Both are balls: the effect, and the one that is around the player's body
                    const double reach = Single(Real(body + 44) + Real(definition + 28));
                    const double dy = Single(at[1] - Real(body + 36)), dz = Single(at[2] - Real(body + 40)), dx = Single(at[0] - Real(body + 32));
                    const double distance = Single(dx * dx + Single(dz * dz + Single(dy * dy)));
                    if (!(distance > Single(reach * reach)))
                        return 1;
                }
            }
        }
        const uint32_t index = Call(ctx, base, data_next_index, effects, (handle + 1) & 0xFFFF);
        if (index == kNone)
            break;
        handle = uint32_t(Load16(Load32(effects + 68) + Load32(effects + 36) * index)) << 16 | index;
    }
    return 0;
})

// Counts the projectiles of one kind that stick to somebody. From an object it goes down to what carries it, such as from a weapon to the
// character, but not past a character, and counts all on that one.
//   In:  r3 the object; r4 the kind of projectile; r5 where to put the first one that was found, or 0; r6 where to put the object at the
//          bottom, or 0
//   Out: r3 = how many
// (name unconfirmed)
H3_REPLACE_INT(820FBB18, object_count_stuck_on_carrier, {
    constexpr uint32_t kBiped = 0;  // a type of object
    const uint32_t wanted = ctx.r4.u32, foundAt = ctx.r5.u32, bottomAt = ctx.r6.u32;
    uint32_t object = ctx.r3.u32;
    for (;;)
    {
        // One step down, until nothing carries it or it is a character
        const uint32_t data = Data(ctx, object), carrier = Load32(data + 16);
        if (carrier == kNone || (uint32_t(Byte(data + 154)) & 63) == kBiped)
            break;
        object = carrier;
    }
    GuestFrame frame(ctx, base, 16);
    const uint32_t answer = frame.Address(0);
    Store32(answer, kNone);
    const uint32_t result = Call(ctx, base, object_count_stuck_projectiles, object, wanted, answer);
    if (foundAt != 0)
        Store32(foundAt, Load32(answer));
    if (bottomAt != 0)
        Store32(bottomAt, object);
    return result;
})

// Is a surface of the level still there? A breakable one (such as a pane of glass) may be gone, and one that belongs to another part of
// the level isn't there for this one.
//   In:  r3 which map (BSP); r6 the surface {the upper 3 bits: 1 one of the map itself, 3 one of something placed in it, 13 bits: which
//        part, 16 bits: which surface}
//   Out: r3 = 1 or 0
// (name unconfirmed)
H3_REPLACE_INT(821040B0, structure_surface_is_there, {
    constexpr uint32_t kOfMap = 1, kOfPlaced = 3, kBreakable = 8;
    const uint32_t map = ctx.r3.u32, surface = ctx.r6.u32, kind = surface >> 29, index = surface & 0xFFFF;
    GuestFrame frame(ctx, base, 48);
    // Is a piece of glass broken? A surface: {.., +4 (2 bytes) its part of the map, +6 and +8 (2 bytes) which piece, +10 (byte) settings}
    const auto IsWhole = [&](uint32_t entry, uint32_t placed) {
        return True(Call(ctx, base, breakable_surface_is_whole, map, placed, uint32_t(Short(entry + 8)), uint32_t(Short(entry + 6))));
    };
    const auto MapData = [&] { return TagOf(Load32(Load32(Load32(kScenario) + 24) + map * 108 + 12)); };
    if (kind == kOfPlaced)
    {
        const uint32_t part = surface >> 16 & 0x1FFF;
        const uint32_t placed = Load32(MapData() + 436) + index * 120;
        const uint32_t models = Load32(kStructureTable + 68 + TlsSlot(ctx, tls::kThreadIndex) * 256 + map * 12);
        const uint32_t surfaces = Load32(models + uint32_t(Short(placed + 52)) * 184 + 84), entry = surfaces + part * 12;
        return (Load8(entry + 10) & kBreakable) == 0 || IsWhole(entry, index);
    }
    // Whatever else it is, it can't break
    if (kind != kOfMap)
        return 1;

    const uint32_t data = MapData(), resource = data + 880;
    const uint32_t loaded = Load32(resource + 20) != 0 ? Call(ctx, base, tag_resource_data_get, resource + 12) : Load32(resource + 4);
    const uint32_t entry = Load32(Load32(loaded + 4) + 64) + index * 12;
    if ((Load8(entry + 10) & kBreakable) != 0 && !IsWhole(entry, kNone))
        return 0;
    const int32_t part = Short(entry + 4);
    // It belongs to no part that another map could have, too
    if (part == -1)
        return 1;
    const int32_t shared = Short(Load32(data + 40) + uint32_t(part) * 24 + 20);
    if (shared == -1)
        return 1;
    // Two maps have this surface {map, +1 the other map}. It is there as long as the other one isn't loaded
    const uint32_t sharers = TlsSlot(ctx, tls::kStructureSeams) + uint32_t(shared) * 516 + 1024;
    const uint32_t own = uint32_t(Byte(sharers + 1)) == map ? 1 : 0;
    if (uint32_t(Byte(sharers + own)) != map)
        return 1;
    return Load8(sharers + 1 - own) == 255;
})

// Finds out on what a character stands, by the way in which it moves now, and notes if it has ground under it.
//   In:  r3 its movement {(2 bytes) settings: 2 it stands on something, +2 (byte) way: 1 walking, 3 climbing, 4 and 5 carried, .., +8 its
//        state}; r4 where the answer goes {object, +4 bits: 1 in air, 4 on something that moves, +8, +12}; r5 what is asked {.., +4 object
//        that it stood on, +8 object that it stands on, .., +84 which body of that, .., +108 direction of the ground}
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(8210B880, character_find_support, {
    constexpr uint32_t kNoGround = 0x82033794, kHasGround = 2, kInAir = 1, kOnMover = 4;
    const uint32_t movement = ctx.r3.u32, answer = ctx.r4.u32, asked = ctx.r5.u32, way = Load8(movement + 2);
    GuestFrame frame(ctx, base, 32);
    // The usual answer: in the air
    const uint32_t nothing = Load32(kNoGround);
    Store32(answer + 12, kNone);
    Store32(answer, kNone);
    Store32(answer + 8, nothing);
    Store32(answer + 4, kInAir);

    uint32_t result = movement, support = kNone;
    if (way == 1)
        result = Call(ctx, base, character_find_ground, movement + 8, answer, asked);
    else if (way == 3)
        result = Call(ctx, base, ground_contact_update, movement + 8, answer, asked);
    else if (way == 4 || way == 5)
        Copy(movement + 8, asked + 108, 12);
    if (way == 1 || way == 3)
        support = Load32(answer);
    // Nothing found, or it is carried: what the physics says
    if (support == kNone)
        support = Load32(asked + 8);

    // Does it still stand on the same thing, and on a part of that which moves by itself?
    const auto StandsOnMover = [&] {
        const uint32_t before = Load32(asked + 4);
        if (before == kNone || support != before)
            return false;
        const uint32_t data = Data(ctx, before), handle = Load32(data + 160);
        if (handle == kNone)
            return false;
        // From the object's definition over its model to the model's physics
        const uint32_t physics = TagOf(Load32(TagOf(Load32(TagOf(Load32(data)) + 64)) + 60));
        const uint32_t bodies = Load32(Load32(Load32(kPhysicsBodies) + 68) + (handle & 0xFFFF) * 144 + 128);  // {12 bytes each, +4 how many}
        const int32_t count = bodies != 0 ? int32_t(Load32(bodies + 4)) : 0;
        for (int32_t i = 0; i < count; ++i)
        {
            const uint32_t body = Load32(bodies) + uint32_t(i) * 12;
            if (Load32(body + 4) != Load32(asked + 84))
                continue;
            const uint32_t shape = Load32(physics + 104) + uint32_t(Byte(body)) * 12;
            if ((Load8(Load32(physics + 56) + uint32_t(Short(shape + 8)) * 104) & 1) != 0)
                return true;
        }
        return false;
    };
    if (StandsOnMover())
        Store32(answer + 4, Load32(answer + 4) | kOnMover);

    const uint32_t settings = Load16(movement);
    // Note it for the next step
    Store16(movement, (Load32(answer + 4) & kInAir) != 0 ? settings | kHasGround : settings & ~kHasGround);
    return result;
})
