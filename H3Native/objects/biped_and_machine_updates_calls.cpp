// Four functions that objects need in each tick: a character's turning, what the physics get to know about a character, the update of a
// biped, and the update of a machine such as a door or a lift.
//
// They call other functions of the game or change its memory, in the same order as the original.
// H3Native/README.md explains how to read these functions; names are guesses.

#include "cseries/vectors.h"
#include "game/game_state_layout.h"
#include "objects/call_helpers.h"
#include "replace.h"
#include "types/motor_names.h"
#include "types/variables_levels.h"
#include "types/variables_objects.h"

#include <cmath>
#include <cstdint>

H3_GAME_FUNCTION(82081358, math_sine);  // sin
H3_GAME_FUNCTION(82081428, math_cosine);  // cos
H3_GAME_FUNCTION(8209B278, vector3d_rotate_about_axis);
H3_GAME_FUNCTION(8209B308, vector3d_normalize);
H3_GAME_FUNCTION(8209FCB8, object_get_center_of_mass);
H3_GAME_FUNCTION(8209FF18, object_early_mover_transform_point);
H3_GAME_FUNCTION(820A0D80, objects_find_near);
H3_GAME_FUNCTION(820A8988, object_changed);
H3_GAME_FUNCTION(820C9180, object_get_world_matrix);
H3_GAME_FUNCTION(820D8688, direction_turn_toward);
H3_GAME_FUNCTION(820DA370, vehicle_is_huge_physics_group);
H3_GAME_FUNCTION(820DC770, animation_state_keyframes_enabled);
H3_GAME_FUNCTION(820E0CC8, object_zone_turn_check);
H3_GAME_FUNCTION(820E1CE8, animation_layers_velocity_get);
H3_GAME_FUNCTION(820E2F78, object_set_fixed_in_physics);
H3_GAME_FUNCTION(820E3070, object_family_wake);
H3_GAME_FUNCTION(820E3258, object_place_with_children);
H3_GAME_FUNCTION(820E6100, biped_is_in_motion);
H3_GAME_FUNCTION(820ECEA8, object_stop_bodies);
H3_GAME_FUNCTION(820EEE48, machine_door_update_portals);
H3_GAME_FUNCTION(820EFD18, unit_push_out_of_walls);
H3_GAME_FUNCTION(820F08C0, object_update_phantoms);  // object_marks_update_fade
H3_GAME_FUNCTION(820F4318, object_placement_data_initialize);
H3_GAME_FUNCTION(820F43C8, object_cause_damage);
H3_GAME_FUNCTION(82108530, object_type_call_at_144);
H3_GAME_FUNCTION(8210F7E8, unit_get_damage_owner);
H3_GAME_FUNCTION(821ECF88, matrix3x3_transform_vector_transposed);
H3_GAME_FUNCTION(8225A5E8, object_move_following_bodies);
H3_GAME_FUNCTION(822FA988, animation_channel_set_fraction);
H3_GAME_FUNCTION(822FA9F0, animation_channel_advance_to);
H3_GAME_FUNCTION(82345300, unit_update_eye_offset);  // unit_follow_offset
H3_GAME_FUNCTION(82346E00, unit_drip_on_surroundings);
H3_GAME_FUNCTION(82347760, unit_begin_usual_movement);
H3_GAME_FUNCTION(82348CA0, door_would_open_for);
H3_GAME_FUNCTION(823549A8, unit_begin_plain_task);
H3_GAME_FUNCTION(82358938, device_group_set);
H3_GAME_FUNCTION(82358CF8, object_tree_devices_wake);
H3_GAME_FUNCTION(8258E090, memory_copy);  // memcpy

namespace
{
    using namespace h3::native::objects::call_helpers;
    namespace actions = h3::native::actions;
    using namespace h3::native::vars;
    namespace objects = h3::native::objects;
    namespace tls = h3::native::game::tls;  // the list of each thread: where the parts of the game's state are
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
    // Adds up three products, each step rounded once, in the order in which they are given
    double Sum(double a, double b, double c, double d, double e, double f)
    {
        const double first = Single(a * b), second = Single(c * d + first);
        return Single(e * f + second);
    }

    constexpr uint32_t kTiny = 0x8202490C;  // 0.0001
    constexpr uint32_t kOutOfWork = 4;      // the kind of game in which nothing is damaged: only a film or the menu
    constexpr uint32_t kFrameEvents = 0x820EBB20;  // the function that is called for each event of an animation, such as a footstep

    // Where an object's body in the physics is
    uint32_t PhysicsBody(uint32_t handle)
    {
        constexpr uint32_t kBodySize = 144;
        return Load32(Load32(kPhysicsBodies) + 68) + (handle & 0xFFFF) * kBodySize;
    }
    // The one that an object is attached to, or what that one is attached to, and so on
    uint32_t Outermost(const PPCContext& ctx, uint32_t object)
    {
        uint32_t outermost = kNone;
        for (uint32_t i = object; i != kNone; i = Load32(Data(ctx, i) + 16))
            outermost = i;
        return outermost;
    }
    // Whether an animation plays in this channel
    bool IsPlaying(uint32_t channel) { return Load8(channel + 17) != 0 && Load32(channel) != kNone && Load16(channel + 10) < 0x8000; }
    uint32_t KindOfGame(const PPCContext& ctx) { return Load8(TlsSlot(ctx, kGame) + 20); }
}

// Turns a character who stands to the direction in which it wants to look. When it walks up or down a slope, it turns slower.
//   In:  r3 object; r4 {+0 how much a slope counts, +4 and +8 how fast that changes when it gets more and when it gets less, +12 how far
//        it leans, .., +32 the highest speed, +36 how fast the speed can change, or 0 to turn at once}; r5 the wanted direction; r6 how
//        the ground is tilted; r8 how much the slope counts now, changed; f1 (cosine) how far it may be off when it doesn't move
//   Out: r3 = 1
// (name unconfirmed)
H3_REPLACE_INT(820E0ED0, biped_turn_on_ground, {
    constexpr uint32_t kSlowSquare = 0x82033BC0, kSlowTurning = 0x827C5D0C, kRealMinimum = 0x8203AA78;
    constexpr uint32_t kSlopeScale = 0x82000A0C, kSlopeMost = 0x82026484;  // 3.33 and 1.5
    constexpr uint32_t kMinusHalfTurn = 0x82000C20, kHalfTurn = 0x82024F00, kMinusQuarter = 0x82000A18, kQuarter = 0x82000A90;
    const uint32_t object = ctx.r3.u32, properties = ctx.r4.u32, wanted = ctx.r5.u32, ground = ctx.r6.u32, slopeAt = ctx.r8.u32;
    const double nearEnough = ctx.f1.f64;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 160);
    const uint32_t data = Data(ctx, object), forward = data + 96, up = data + 108, limits = frame.Address(16), target = frame.Address(32);
    const double tiny = Real(kTiny), zero = Real(kZero), one = Real(kOne);
    const auto SquaredLength = [](uint32_t at) {
        const Vector v = ReadVector(at);
        return Sum(v.y, v.y, v.x, v.x, v.z, v.z);
    };

    // It stays as it is when it stands still on flat ground and looks almost there
    const auto Stays = [&] {
        const double slow = Real(kSlowTurning);
        if (!(SquaredLength(data + 120) < Real(kSlowSquare)) || !(SquaredLength(data + 132) < Single(slow * slow)) ||
            !(SquaredLength(ground) < tiny))
            return false;
        return Sum(Real(data + 100), Real(wanted + 4), Real(data + 104), Real(wanted + 8), Real(data + 96), Real(wanted)) > nearEnough;
    };
    if (Stays())
        Copy(target, forward, 12);
    else
    {
        const double lean = Single(Real(properties + 12) * Real(ground + 8));
        Copy(target, wanted, 12);
        if (lean != zero)
        {
            StoreFloat(target + 8, Single(Real(target + 8) + lean));
            Call(ctx, base, vector3d_normalize, target);
            if (ctx.f1.f64 == zero)
                Copy(target, wanted, 12);
        }
    }

    // How steep is it to the side to which it turns?
    const Vector f = ReadVector(forward), u = ReadVector(up), w = ReadVector(wanted);
    const double sideY = Single(u.x * f.z - Single(f.x * u.z)), sideX = Single(u.z * f.y - Single(u.y * f.z)),
                 sideZ = Single(f.x * u.y - Single(u.x * f.y));
    const double toSide = Single(Sum(w.y, sideY, w.z, sideZ, w.x, sideX) * Real(kSlopeScale));
    double steep = Single(toSide * Real(ground) - Real(ground + 4));
    if (steep > Real(kSlopeMost))
        steep = Real(kSlopeMost);
    const double goal = Single(Real(properties) * steep), now = Real(slopeAt);
    // Goes to the new value little by little: the share says between which of the two speeds
    double share = one;
    if (Single(now * goal) > zero)
    {
        const double size = goal < zero ? -goal : goal;
        share = zero;
        if (size > Real(kRealMinimum))
        {
            const double part = Single(now / goal);
            share = Single(one - (part > one ? one : part));
        }
    }
    const uint32_t time = TlsSlot(ctx, kGameTime);
    const double ticks = Single(Single(Single(one - share) * Real(properties + 8) + Single(Real(properties + 4) * share)) *
                                Single(double(Short(time + 4))));
    StoreFloat(slopeAt, ticks > zero ? Single(Single(Single(goal - now) / ticks) + now) : goal);

    // Now turn
    StoreFloat(limits, Real(kMinusHalfTurn));
    StoreFloat(limits + 4, Real(kHalfTurn));
    StoreFloat(limits + 8, Real(kMinusQuarter));
    StoreFloat(limits + 12, Real(kQuarter));
    const double change = Real(properties + 36);
    if (change == zero)
        Copy(forward, target, 12);
    else
    {
        Store32(frame.Address(12), 0);  // the last value goes on the stack
        ctx.f1.f64 = zero;
        ctx.f2.f64 = Real(time + 8);
        ctx.f3.f64 = Real(properties + 32);
        ctx.f4.f64 = change;
        Call(ctx, base, direction_turn_toward, 0u, properties, forward, target, 0u, data + 132, limits);
    }
    // The direction up must stay at a right angle to it
    const Vector newForward = ReadVector(forward), oldUp = ReadVector(up);
    const double along = Sum(newForward.y, oldUp.y, newForward.z, oldUp.z, newForward.x, oldUp.x);
    if (!(std::fabs(along) < tiny))
    {
        WriteVector(up, {Single(oldUp.x - Single(newForward.x * along)), Single(oldUp.y - Single(newForward.y * along)),
                         Single(oldUp.z - Single(newForward.z * along))});
        Call(ctx, base, vector3d_normalize, up);
    }
    return 1;
})

// Fills in the record from which the physics move a character in this tick: what it is, where it wants to go, on what it stands, and how
// fast its animation goes.
//   In:  r3 object; r4 the record; r5 {.., +2 kind}; r6 and r10 passed on; r7 its body in the physics; r8 its animations; f1 to f3 how
//        fast the animation counts, and two more numbers; on the stack: 11 answers (yes or no) and 8 values, most of them addresses of
//        vectors
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(820E1640, character_physics_input_set, {
    constexpr uint32_t kUnknownNumber = 0x82000A1C;  // 4.8
    constexpr uint32_t kAlmostOne = 0x82028BEC;      // 0.99
    constexpr uint32_t kShapeSize = 72;
    // Bits of the record at +12
    enum : uint32_t { kIsSlidingAside = 0x100, kHasLooseShape = 0x200, kIsOnMover = 0x400 };
    // The answers on the stack, with the bits for them. Two more aren't written down
    struct Answer
    {
        uint32_t at, bit;
    };
    constexpr Answer kAnswers[] = {{87, 1}, {119, 2}, {127, 4}, {135, 8}, {143, 16}, {151, 32}, {159, 64}, {167, 128}, {175, 0x800}};
    constexpr uint32_t kSlides = 95, kMaySlide = 103, kIgnoresAnimation = 111;
    // The addresses of vectors on the stack, and where they go in the record
    constexpr uint32_t kVectors[][2] = {{196, 236}, {204, 248}, {212, 260}, {220, 272}, {236, 296}, {228, 284}, {244, 308}};
    const uint32_t stack = ctx.r1.u32, object = ctx.r3.u32, record = ctx.r4.u32, animations = ctx.r8.u32;
    const uint32_t body = PhysicsBody(ctx.r7.u32), sixth = ctx.r6.u32, seventh = ctx.r7.u32, tenth = ctx.r10.u32, kind = Load8(ctx.r5.u32 + 2);
    const double scale = ctx.f1.f64, second = ctx.f2.f64, third = ctx.f3.f64;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 160);
    // What it stands on, if that moves; and the same only when it is carried by it
    const uint32_t data = Data(ctx, object), carries = Load32(data + 172);
    const bool isOnMover = (carries & 6) != 0;
    Store32(record + 20, (carries & 8) != 0 && isOnMover ? Load32(data + 164) : kNone);
    Store32(record + 16, isOnMover ? Load32(data + 164) : kNone);
    StoreFloat(record + 32, scale);
    Store32(record + 8, sixth);
    Store32(record + 24, seventh);
    Store32(record, kind);
    Store32(record + 36, tenth);
    Store32(record + 28, animations);
    uint32_t bits = 0;
    for (const Answer& answer : kAnswers)
        if (Load8(stack + answer.at) != 0)
            bits |= answer.bit;
    const int32_t shape = int8_t(Load8(body + 12));
    if (shape >= 0 && shape < int32_t(Load32(body + 36)) && (Load8(Load32(body + 32) + uint32_t(shape) * kShapeSize + 68) & 2) == 0)
        bits |= kHasLooseShape;
    Store32(record + 12, bits);

    // How fast what it stands on moves
    const uint32_t direction = frame.Address(8), turnAt = frame.Address(0);
    Call(ctx, base, object_get_center_of_mass, object, direction);
    if (True(Call(ctx, base, object_early_mover_transform_point, object, direction, record + 320, frame.Address(24), 1u, 1u)))
        Store32(record + 12, Load32(record + 12) | kIsOnMover);
    else
        Copy(record + 320, kZeroVector, 12);
    StoreFloat(record + 336, third);
    StoreFloat(record + 332, second);
    for (const auto& vector : kVectors)
        Copy(record + vector[1], Load32(stack + vector[0]), 12);
    Store32(record + 360, Load32(stack + 252));
    Copy(record + 340, kZeroVector, 12);
    StoreFloat(record + 352, Real(kUnknownNumber));
    const double zero = Real(kZero);
    StoreFloat(record + 356, zero);
    Store8(record + 4, 0);

    // Does the animation move it, as when it lands or rolls to a side?
    if (!True(Call(ctx, base, animation_state_keyframes_enabled, Load32(record + 28))) || Load8(stack + kIgnoresAnimation) != 0)
        return ctx.r3.u32;
    Call(ctx, base, animation_layers_velocity_get, animations, object, direction, turnAt);
    const double turn = Real(turnAt), speed = Real(record + 32);
    for (uint32_t i = 0; i < 12; i += 4)
        StoreFloat(record + 340 + i, Single(Real(direction + i) * speed));
    if (std::fabs(turn) < Real(kTiny))
        return ctx.r3.u32;
    // It turns the character, too: around the direction up
    const uint32_t facing = record + 260, up = record + 272, wanted = Load32(stack + 228);
    Copy(direction, facing, 12);
    const double angle = Single(Real(TlsSlot(ctx, kGameTime) + 8) * turn);
    ctx.f1.f64 = angle;
    Call(ctx, base, math_cosine);
    const double cosine = Single(ctx.f1.f64);
    ctx.f1.f64 = angle;
    Call(ctx, base, math_sine);
    ctx.f2.f64 = cosine;
    ctx.f1.f64 = Single(ctx.f1.f64);
    Call(ctx, base, vector3d_rotate_about_axis, direction, up);
    Call(ctx, base, vector3d_normalize, direction);

    if (Load8(stack + kMaySlide) != 0 && Load8(stack + kSlides) != 0)
    {
        const Vector w = ReadVector(wanted), old = ReadVector(facing), now = ReadVector(direction), u = ReadVector(up);
        const double before = Sum(old.z, w.z, old.y, w.y, old.x, w.x);
        if (before > Real(kHalf))
        {
            // It almost looks where it wants to: did it turn past that, or away from it?
            const Vector oldCross = {Single(w.y * old.z - Single(w.z * old.y)), Single(old.x * w.z - Single(old.z * w.x)),
                                     Single(old.y * w.x - Single(old.x * w.y))};
            const Vector newCross = {Single(now.z * w.y - Single(now.y * w.z)), Single(now.x * w.z - Single(now.z * w.x)),
                                     Single(now.y * w.x - Single(now.x * w.y))};
            const bool turnsAway =
                before > Real(kAlmostOne) && Sum(now.y, w.y, now.x, w.x, now.z, w.z) < before;
            const double oldSide = Sum(u.y, oldCross.y, u.z, oldCross.z, u.x, oldCross.x);
            const double newSide = Sum(u.y, newCross.y, u.z, newCross.z, newCross.x, u.x);
            if (!(Single(oldSide * newSide) > zero) || turnsAway)
            {
                // On the other side now, or further away: then it looks right there, but without the part that goes up
                const Vector across = {Single(w.z * u.y - Single(w.y * u.z)), Single(u.z * w.x - Single(u.x * w.z)),
                                       Single(u.x * w.y - Single(w.x * u.y))};
                WriteVector(direction, {Single(u.z * across.y - Single(u.y * across.z)), Single(u.x * across.z - Single(u.z * across.x)),
                                        Single(u.y * across.x - Single(u.x * across.y))});
                Call(ctx, base, vector3d_normalize, direction);
                Store32(record + 12, Load32(record + 12) | kIsSlidingAside);
            }
        }
    }
    Copy(facing, direction, 12);
    return ctx.r3.u32;
})

// What a biped does in each tick besides moving: looks at what its player sees, dies in places that kill, stands up straight, bleeds, and
// remembers how its body stood.
//   In:  r3 biped
//   Out: r3 = 1 if something happened, so that it can't rest
// (name unconfirmed)
H3_REPLACE_INT(820E5950, biped_update, {
    constexpr uint32_t kPlayerSize = 880, kActorSize = 2700, kEventCount = 8;
    constexpr uint32_t kForward = 0x8203AACC, kDown = 0x8203AB18, kMinusOne = 0x82032938;
    constexpr uint32_t kRests = 0x200, kIsDead = 4, kMatrixSize = 52;
    constexpr uint32_t kBoardSize = 300, kEntrySizes = 0x8273DDF4;  // see types/mixing_boards.h
    const uint32_t biped = ctx.r3.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 432);
    const uint32_t data = Data(ctx, biped);
    const double zero = Real(kZero);
    bool happened = false;

    // The camera of its player, unless it sits in a huge vehicle
    if (const uint32_t player = Load32(data + 380); player != kNone
        && !True(Call(ctx, base, vehicle_is_huge_physics_group, Outermost(ctx, biped)))) Call(ctx, base, unit_push_out_of_walls, biped,
        TlsElement(ctx, kPlayers, player, kPlayerSize) + 64);
    if (const uint32_t actor = Load32(data + 364); actor != kNone)
        Store8(data + 1715, Load16(TlsElement(ctx, kActors, actor, kActorSize) + 770));

    if (Load32(data + 160) != kNone)
    {
        // (called functions can move the data of an object, so its place is asked for again where the original does)
        if (const uint32_t now = Data(ctx, biped), ticks = Load8(now + 1170); ticks != 0)
        {
            Store8(now + 1170, ticks - 1);
            happened = true;
        }
        // Is it in a place that kills?
        const uint32_t outermost = Outermost(ctx, biped), isSafe = frame.Address(0);
        if ((Load32(Data(ctx, outermost) + 172) & kRests) == 0 && (True(Call(ctx, base, object_zone_turn_check, biped, isSafe))
            || Load8(isSafe) == 0))
        {
            // An actor of the level's script is only marked
            const auto MarkActor = [&] {
                const uint32_t actor = Load32(data + 364);
                if (actor == kNone)
                    return false;
                const uint32_t events = TlsSlot(ctx, tls::kAiGlobals), name = Load32(TlsElement(ctx, kActors, actor, kActorSize) + 20);
                for (uint32_t i = 0; i < kEventCount; ++i)
                {
                    const uint32_t event = events + 1020 + i * 16;
                    if (Load32(event) != name)
                        continue;
                    Store16(event + 8, Load16(event + 8) | 2);
                    Store16(event + 10, 0xFFFF);
                    StoreFloat(event + 12, zero);
                    return true;
                }
                return false;
            };
            if (!MarkActor())
            {
                constexpr uint32_t kIsKilledByPlace = 16;
                Store16(data + 1096, Load16(data + 1096) | kIsKilledByPlace);
                if (KindOfGame(ctx) != kOutOfWork)
                {
                    const uint32_t damage = frame.Address(112), definition = Load32(Load32(Load32(kGameGlobalsTag) + 372) + 104);
                    Store16(damage + 128, 0xFFFF);
                    Call(ctx, base, object_placement_data_initialize, damage, definition);
                    Store8(damage + 136, 4);
                    Store32(damage + 4, Load32(damage + 4) | 4);
                    Call(ctx, base, unit_get_damage_owner, outermost, damage + 8);
                    Call(ctx, base, object_cause_damage, damage, biped, kNone, kNone, kNone, 0u);
                }
            }
        }

        // What does it sit in, or who holds it? Leaves out things that are only part of something else
        constexpr uint32_t kIsHolder = 0x04000000;
        uint32_t holder = Load32(data + 16);
        while (holder != kNone && (Load32(Data(ctx, holder) + 4) & kIsHolder) != 0)
            holder = Load32(Data(ctx, holder) + 16);
        if (holder == kNone)
        {
            constexpr uint32_t kClimbs = 2, kMayTilt = 8, kFlies = 7;
            const auto StandsUpright = [&] {
                if ((Load32(data + 276) & kIsDead) != 0)
                    return true;
                if (Load8(data + 1218) == kClimbs || (Load32(TagData(Load32(data)) + 908) & kMayTilt) != 0)
                    return false;
                const uint32_t now = Data(ctx, biped);
                return Load32(now + uint32_t(Short(now + 358))) != kFlies;
            };
            if (StandsUpright())
            {
                StoreFloat(data + 408, zero);
                Call(ctx, base, vector3d_normalize, data + 400);
                if (ctx.f1.f64 == zero)
                    Copy(data + 400, kForward, 12);
            }
            const Vector push = ReadVector(data + 496);
            if (Sum(push.y, push.y, push.x, push.x, push.z, push.z) < Real(kTiny))
                Copy(data + 496, kZeroVector, 12);
            if (True(Call(ctx, base, biped_is_in_motion, biped)))
            {
                happened = true;
                if ((Load32(data + 172) & kRests) != 0)
                    Call(ctx, base, object_set_fixed_in_physics, biped, 0u);
            }
            // For how many ticks it has done this (up to 127)
            if ((Load32(data + 392) & 2) == 0)
                Store8(data + 1169, 0);
            else if (const int32_t ticks = int8_t(Load8(data + 1169)); ticks < 127)
                Store8(data + 1169, uint32_t(ticks + 1));
        }
        else
        {
            constexpr uint32_t kIsThrown = 6, kVehicle = 1;
            const uint32_t type = Load8(ObjectEntry(ctx, holder) + 3);
            if (Load8(data + 1218) == kIsThrown)
                Call(ctx, base, unit_begin_usual_movement, biped);
            if (type == kVehicle)
            {
                const uint32_t vehicle = Data(ctx, holder);
                Call(ctx, base, unit_drip_on_surroundings, biped, holder);
                if (const uint32_t upsideDown = Load8(vehicle + 1098); KindOfGame(ctx) != kOutOfWork && upsideDown != 0)
                {
                    // The vehicle lies on its back: after some time it falls out. A seat can have a time of its own
                    constexpr uint32_t kSeconds = 0x8205866C, kSeatSize = 228;  // 0.55
                    const double ticksPerSecond = Single(double(Short(TlsSlot(ctx, kGameTime) + 4))), half = Real(kHalf);
                    int32_t most = objects::TruncateToInt32(Single(ticksPerSecond * Real(kSeconds) + half));
                    if (const int32_t seat = Short(data + 582); seat != -1)
                    {
                        const uint32_t seats = Load32(TagData(Load32(Data(ctx, Load32(data + 16)))) + 676);
                        if (const double own = Real(seats + uint32_t(seat) * kSeatSize + 36); own > zero)
                            most = objects::TruncateToInt32(Single(own * ticksPerSecond + half));
                    }
                    if (int32_t(upsideDown) > most)
                        Call(ctx, base, unit_begin_plain_task, biped, actions::kVehicleExitImmediate);
                }
                happened = true;
            }
        }
        Call(ctx, base, unit_update_eye_offset, biped);
    }

    // When it looks around, remembers where down is, seen from its head: the picture of its arms follows that
    const uint32_t animations = data + uint32_t(Short(data + 336)), kind = Load32(animations + 116);
    const uint32_t board = kind <= 2 ? kMixingBoards + kind * kBoardSize : 0;
    const uint32_t look = animations + Load32(board + 44) + (Load32(kEntrySizes + 12) + 44) * 4;
    const uint32_t tilt = data + 1688, tiltDirection = data + 1692;
    if (IsPlaying(look))
    {
        const uint32_t world = frame.Address(272), matrix = frame.Address(32), down = frame.Address(88), sum = frame.Address(8);
        Call(ctx, base, object_get_world_matrix, biped, world);
        Call(ctx, base, memory_copy, matrix, world, kMatrixSize);
        Call(ctx, base, object_type_call_at_144, biped, matrix);
        // Ahead becomes up, and up becomes back
        const double minusOne = Real(kMinusOne);
        const Vector ahead = ReadVector(matrix + 4);
        Copy(matrix + 4, matrix + 28, 12);
        WriteVector(matrix + 28, {Single(ahead.x * minusOne), Single(ahead.y * minusOne), Single(ahead.z * minusOne)});
        Call(ctx, base, matrix3x3_transform_vector_transposed, matrix + 4, kDown, down);
        const Vector a = ReadVector(down), b = ReadVector(tiltDirection);
        WriteVector(sum, {Single(a.x + b.x), Single(b.y + a.y), Single(b.z + a.z)});
        Call(ctx, base, vector3d_normalize, sum);
        if (Real(sum + 8) < zero)
            StoreFloat(sum + 8, zero);
        Call(ctx, base, vector3d_normalize, sum);
        StoreFloat(tilt, ctx.f1.f64);
        Copy(tiltDirection, sum, 12);
    }
    else
    {
        StoreFloat(tilt, zero);
        Copy(tiltDirection, kZeroVector, 12);
    }
    // Where its first bone was in the last three ticks
    const uint32_t bones = data + uint32_t(Short(data + 316)), newest = data + 1528;
    if (bones != 0 && int32_t(uint32_t(Short(data + 314)) / kMatrixSize) > 0)
    {
        for (uint32_t i = 2; i > 0; --i)
            Call(ctx, base, memory_copy, newest + i * kMatrixSize, newest + (i - 1) * kMatrixSize, kMatrixSize);
        Call(ctx, base, memory_copy, newest, bones, kMatrixSize);
    }
    return happened ? 1 : 0;
})

// What a machine (a door, a lift, a gear) does in each tick: its zones of force act, it turns, or it opens for someone and closes again.
//   In:  r3 machine
//   Out: r3 (bool) something happened, so that it can't rest
// (name unconfirmed)
H3_REPLACE_INT(820EC9A0, machine_update, {
    constexpr uint32_t kHasZones = 0x2000, kZonesAlwaysAct = 0x1000;
    constexpr uint32_t kGroupSize = 12;
    // In a machine {+356 .., +360 how much power, .., +368 its group, +372 how far open, 0 to 1, +376 how fast, .., +448 its animation,
    // .., +552 bits, +556 for how many looks it has been open, .., +562 its opening between rooms}
    constexpr uint32_t kPower = 360, kGroup = 368, kPosition = 372, kSpeed = 376, kChannel = 448, kBits = 552, kOpenCount = 556;
    enum : uint32_t { kDoesNotOpen = 1, kStaysOpen = 2, kIsMoving = 64 };
    enum : uint32_t { kDoor = 0, kGear = 2 };  // kinds of machines
    const uint32_t machine = ctx.r3.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 192);
    const uint32_t data = Data(ctx, machine), definition = TagData(Load32(data)), bodyBits = Load32(data + 172);
    const double zero = Real(kZero), one = Real(kOne), tiny = Real(kTiny);
    bool happened = false;

    if ((bodyBits & kHasZones) != 0)
    {
        const double power = Real(data + kPower);
        const uint32_t body = Load32(data + 160);
        const bool alwaysActs = (bodyBits & kZonesAlwaysAct) != 0;
        if ((!(std::fabs(power) < tiny) || alwaysActs) && body != kNone)
        {
            Call(ctx, base, object_update_phantoms, PhysicsBody(body), power > zero || alwaysActs ? 1u : 0u);
            happened = true;
        }
    }
    const uint32_t channel = data + kChannel;
    const bool hasAnimation = Load16(Data(ctx, machine) + 336) != 0xFFFF && IsPlaying(channel);
    const uint32_t animations = hasAnimation ? data + uint32_t(Short(data + 336)) : 0;
    const auto Seek = [&](double position) {
        ctx.f1.f64 = position;
        Call(ctx, base, animation_channel_set_fraction, channel);
    };
    const auto PlayTo = [&](double position) {
        ctx.f1.f64 = position;
        Call(ctx, base, animation_channel_advance_to, channel, 0u, animations, kFrameEvents, machine);
    };
    if (Load16(definition + 400) == kGear)
    {
        // Turns on and on, as fast as its power says
        if (hasAnimation)
            Seek(Real(data + kPosition));
        const double power = Real(data + kPower);
        StoreFloat(data + kSpeed, zero);
        const double perSecond =
            Single(Single(one - power) * Real(definition + 268) + Single(Real(definition + 260) * power));
        if (std::fabs(perSecond) > tiny)
        {
            const double position = Single(Real(TlsSlot(ctx, kGameTime) + 8) * perSecond + Real(data + kPosition));
            StoreFloat(data + kPosition, position);
            if (!(position < one))
            {
                // Once around. The events at the end of the animation belong to it, too
                StoreFloat(data + kPosition, Single(position - one));
                if (hasAnimation)
                {
                    PlayTo(one);
                    Seek(zero);
                }
            }
            Call(ctx, base, object_changed, machine, 0x4000u);
            Call(ctx, base, object_tree_devices_wake, machine);
            if (hasAnimation)
                PlayTo(Real(data + kPosition));
            if (const uint32_t group = Load32(data + kGroup); group != kNone)
                StoreFloat(TlsElement(ctx, tls::kDeviceGroups, group, kGroupSize) + 4, Real(data + kPosition));
            happened = true;
        }
    }

    // A door looks for someone near it in every fourth tick
    const auto IsTurnToLook = [&](uint32_t time) { return ((Load32(time + 12) + machine) & 3) == 0; };
    bool isSomeoneNear = false;
    if ((Load32(data + kBits) & kDoesNotOpen) == 0 && Load16(definition + 400) == kDoor)
    {
        happened = true;
        if (IsTurnToLook(TlsSlot(ctx, kGameTime)) && KindOfGame(ctx) != kOutOfWork)
        {
            constexpr uint32_t kMost = 16, kBipedsAndVehicles = 3;
            const uint32_t found = frame.Address(16);
            double distance = Real(definition + 396);
            if (distance < tiny)
                distance = Real(data + 44);  // how large the door is
            ctx.f1.f64 = distance;
            const uint32_t count = Call(ctx, base, objects_find_near, 1u, kBipedsAndVehicles, data + 28, data + 32, 0u, found, kMost);
            isSomeoneNear = True(Call(ctx, base, door_would_open_for, machine, found, uint32_t(int32_t(int16_t(count)))));
            if (isSomeoneNear)
            {
                if (const uint32_t group = Load32(data + kGroup); group != kNone)
                {
                    ctx.f1.f64 = one;
                    Call(ctx, base, device_group_set, machine, group);
                }
                Store32(data + kOpenCount, uint32_t(-3));
            }
        }
    }
    if (Load16(data + 562) != 0xFFFF)
        Call(ctx, base, machine_door_update_portals, machine);
    if (Load16(definition + 400) == kDoor)
    {
        if (Real(data + kPosition) == one && (Load32(data + kBits) & kStaysOpen) == 0 && KindOfGame(ctx) != kOutOfWork && !isSomeoneNear)
        {
            // It is open and nobody is there: closes after some time
            const uint32_t time = TlsSlot(ctx, kGameTime), count = Load32(data + kOpenCount) + 1;
            Store32(data + kOpenCount, count);
            const uint32_t group = Load32(data + kGroup);
            if (IsTurnToLook(time) && Single(Real(time + 8) * ToReal(count)) > Real(definition + 404) && group != kNone)
            {
                ctx.f1.f64 = zero;
                Call(ctx, base, device_group_set, machine, group);
            }
            happened = true;
        }
        else
            Store32(data + kOpenCount, 0);
    }

    // Does it move, or what it is attached to? Then its body in the physics has to follow
    constexpr uint32_t kHasMoved = 4, kEntryHasMoved = 4;
    const bool hasMoved = (Load32(data + 352) & kHasMoved) != 0;
    if (hasMoved)
    {
        happened = true;
        Call(ctx, base, object_place_with_children, machine);
        Store32(data + 352, Load32(data + 352) & ~kHasMoved);
    }
    bool isMoving = hasMoved;
    for (uint32_t parent = Load32(data + 16); !isMoving && parent != kNone; parent = Load32(Data(ctx, parent) + 16))
        isMoving = (Load8(ObjectEntry(ctx, parent) + 2) & kEntryHasMoved) != 0;
    if (isMoving)
    {
        Call(ctx, base, object_move_following_bodies, machine, 0u);
        Store32(data + kBits, Load32(data + kBits) | kIsMoving);
        Call(ctx, base, object_family_wake, machine);
        return 1;
    }
    Call(ctx, base, object_stop_bodies, machine);
    Store32(data + kBits, Load32(data + kBits) & ~kIsMoving);
    return happened ? 1 : 0;
})
