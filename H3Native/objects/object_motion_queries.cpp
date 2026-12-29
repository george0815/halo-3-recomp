// Questions about how objects move: whether a unit in a seat may do something else now, how fast something under it moves
// (a lift, for example), and whether a Brute or an Elite is in reach for a blow.
// H3Native/README.md explains how to read these functions; names are guesses.

#ifdef H3_HAVE_TAG_LAYOUTS

#include "cseries/ppc_float.h"
#include "cseries/vectors.h"
#include "game/game_state_layout.h"
#include "objects/call_helpers.h"
#include "replace.h"
#include "types/variables_objects.h"

#include <cmath>
#include <cstdint>
#include <initializer_list>

H3_GAME_FUNCTION(820AE678, vector2d_normalize);
H3_GAME_FUNCTION(820DBDC8, object_animation_has_playback_flag);
H3_GAME_FUNCTION(820ED230, object_is_in_boarding_mode);
H3_GAME_FUNCTION(8210DF38, object_group_index_get);

namespace
{
    using namespace h3::native;
    using namespace h3::native::objects::call_helpers;
    using objects::Load16;
    using objects::Load32;
    using objects::Load8;
    using objects::LoadS8;
    using objects::ShiftBit;
    using objects::Single;
    using objects::TlsSlot;
    using cseries::vectors::Cross;
    using cseries::vectors::Vector;
    using cseries::vectors::WriteVector;
    namespace ppc = cseries::ppc;
    using namespace h3::native::vars;
    namespace tls = h3::native::game::tls;  // the list of each thread: where the parts of the game's state are

    constexpr uint32_t kTwo = 0x820242D8, kMinusOne = 0x82032938;
    constexpr uint32_t kCosine30 = 0x82022160;  // 0.866, the cosine of 30 degrees
    constexpr uint32_t kThreeTenths = 0x82022518, kSixTenths = 0x82022514, kMinusThreeTenths = 0x820009EC, kMinusSixTenths = 0x82000988;
    constexpr uint32_t kGoodAsideSquared = 0x820009D8, kMostAsideSquared = 0x82000980;  // 0.36 = 0.6 * 0.6 and 1.21 = 1.1 * 1.1

    // Whether somebody is busy with an animation in which they can't do anything else. The numbers are string ids of the game
    bool IsBusy(uint32_t animation)
    {
        if (animation > 85)
            return animation == 148 || (animation >= 183 && animation <= 185) || (animation >= 775 && animation <= 783);
        for (const uint32_t busy : {45u, 46u, 72u, 73u, 79u, 80u, 85u})
            if (animation == busy)
                return true;
        return false;
    }
}

// Whether somebody who sits in a vehicle can play an animation of sitting now (they aren't just getting in or out).
//   In:  r3 object {+16 what it is on, +336 where in the object the state of its animations is, +582 in which seat}
//   Out: r3 = 1 or 0
// (name unconfirmed)
H3_REPLACE_INT(8210E458, object_can_use_seat_animation, {
    const uint32_t object = ctx.r3.u32;
    const uint32_t data = Data(ctx, object);
    // It isn't on another object, or not in a seat
    if (Load32(data + 16) == kNone || Load16(data + 582) == 0xFFFF)
        return 0u;
    GuestFrame frame(ctx, base, 16);
    // What is it playing now {+144, a string id}?
    const bool isFree = !True(Call(ctx, base, object_is_in_boarding_mode, object)) && !IsBusy(Load32(data + SignedShort(data + 336) + 144));
    if (True(Call(ctx, base, object_animation_has_playback_flag, object, 2)))
        return 0u;
    return isFree ? 1u : 0u;
})

// Turns the two engines of a VTOL (a Hornet) towards the angles where they should be: faster and faster, then slower, so that they
// stop just there.
//   In:  r3 vehicle; r4 the two angles; r5 how fast they turn; r6 where they should be; r7 1 = the ones that are seen, 0 = the ones that count
//          for flying
//   Out: r3 as it came
// (name after what it does; the kind of vehicle is known from vehicle_step, 0x820F1B88, and from its tag)
H3_REPLACE_INT(823768D8, vtol_turn_engines, {
    const uint32_t vehicle = ctx.r3.u32, angles = ctx.r4.u32, speeds = ctx.r5.u32, goals = ctx.r6.u32, isSeen = ctx.r7.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    // How much faster may the engines turn after a second? The definition says so, once for the flying and once for the picture
    const uint32_t settings = Load32(TagData(Load32(Data(ctx, vehicle))) + 872);
    const double most = Real(settings + (True(isSeen) ? 104 : 100)), zero = Real(kZero);
    for (const uint32_t engine : {0u, 4u})
    {
        const double speed = Real(speeds + engine), way = Single(Real(goals + engine) - Real(angles + engine));
        // From how fast can it still stop in time? The root of 2 * acceleration * way
        const double braking = Single(Single(speed > zero ? -most : most) * way);
        const double fastest = Single(std::sqrt(ppc::Abs(Single(braking * Real(kTwo)))));
        // Go for that speed, in the direction of the goal, but no faster change than allowed
        const double wanted = Single(fastest * Real(way > zero ? kOne : kMinusOne));
        const double seconds = Real(TlsSlot(ctx, tls::kGameTimeGlobals) + 8);
        const double change = Single(Single(wanted - speed) / seconds), atLeast = change > -most ? change : -most;
        const double newSpeed = Single(seconds * (atLeast < most ? atLeast : most) + speed);
        // Change the speed, then the angle with it
        StoreFloat(speeds + engine, newSpeed);
        StoreFloat(angles + engine, Single(newSpeed * seconds + Real(angles + engine)));
    }
    return vehicle;
})

// Gives how fast a point on something moves that carries an object, such as a lift.
//   In:  r3 object; r4 point; r5 where to put the velocity; r6 where to put how fast it turns
//   Out: r3 = 1, or 0 when nothing carries it
// (name unconfirmed)
H3_REPLACE_INT(8232F228, object_get_early_mover_point_velocity, {
    const uint32_t object = ctx.r3.u32, point = ctx.r4.u32, velocityOut = ctx.r5.u32, turningOut = ctx.r6.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 48);
    constexpr uint32_t kIsCarried = 8;  // a flag of the object {+172}
    if ((Load32(Data(ctx, object) + 172) & kIsCarried) == 0)
        return 0u;
    const uint32_t carrier = Call(ctx, base, object_group_index_get, object);
    if (carrier == kNone)
        return 0u;
    // What carries others is moved before all else in each tick. There are 32 records for that (304 bytes each), and behind them a list
    // that says which object each one belongs to
    constexpr uint32_t kRecords = 32, kRecordBytes = 304;
    const uint32_t movers = TlsSlot(ctx, tls::kEarlyMovers), record = movers + carrier * kRecordBytes;
    const uint32_t definition = TagData(Load32(Data(ctx, Load32(movers + kRecords * kRecordBytes + carrier * 4))));
    // Its definition must allow it (flag 128: probably "early mover, localized physics" in the game's editor)
    if ((Load16(definition + 2) & 0x80) == 0)
        return 0u;
    // Is all known about it already?
    if (Load8(record + 265) == 0 || Load8(record + 266) == 0 || Load8(record + 264) == 0)
        return 0u;
    // How does it move and turn? Take away the part that isn't its own {+72 and +96}
    const auto Difference = [](uint32_t a, uint32_t b) {
        return Vector{Single(Real(a) - Real(b)), Single(Real(a + 4) - Real(b + 4)), Single(Real(a + 8) - Real(b + 8))};
    };
    const Vector arm = Difference(point, record + 24);
    const Vector velocity = Difference(record, record + 72), turning = Difference(record + 12, record + 96);
    WriteVector(frame.Address(0), turning);
    Copy(turningOut, frame.Address(0), 12);
    // Turning moves a point sideways, the more the farther it is from the middle {+24}: the cross product of both. Add that
    const Vector sideways = Cross(turning, arm);
    WriteVector(velocityOut, {Single(sideways.x + velocity.x), Single(sideways.y + velocity.y), Single(sideways.z + velocity.z)});
    return 1u;
})

// Finds the body of an object's physics that others are carried by, for a lift for example; else its main one.
//   In:  r3 object {+160 its physics}; r4 where to put the bone on which that body hangs; r5 where to put which piece of the physics it is in
//          (both NONE when there is none)
//   Out: r3 = 1 or 0
// (name unconfirmed)
H3_REPLACE_INT(8232FBB8, object_find_havok_component_region, {
    const uint32_t object = ctx.r3.u32, boneOut = ctx.r4.u32, pieceOut = ctx.r5.u32;
    Store32(boneOut, kNone);
    Store32(pieceOut, kNone);
    // From the object to its model, and from there to the model's physics
    const uint32_t data = Data(ctx, object), physics = Load32(data + 160), model = Load32(TagData(Load32(data)) + 64);
    if (physics == kNone || model == kNone)
        return 0u;
    const uint32_t physicsTag = Load32(TagData(model) + 60);
    if (physicsTag == kNone)
        return 0u;
    // {+12 the main piece, +32 the pieces, +36 how many}. A piece has 72 bytes {+12 the numbers of its bodies, one byte each, +16 how many}
    const uint32_t state = Element(Load32(kPhysicsBodies), physics, 144), definition = TagData(physicsTag);
    const int32_t count = int32_t(Load32(state + 36));
    const auto Piece = [&](int32_t i) { return Load32(state + 32) + uint32_t(i) * 72; };
    // A body in the definition has 176 bytes {+0 its bone, +24 flags}
    const auto Body = [&](uint32_t piece, uint32_t i) { return Load32(definition + 92) + Signed8(Load8(Load32(piece + 12) + i)) * 176; };

    // Is there one that is made for it? (probably "best early mover body" in the game's editor)
    constexpr uint32_t kCarriesOthers = 16;
    for (int32_t i = 0; i < count; i++)
    {
        const uint32_t piece = Piece(i);
        for (uint32_t k = 0; int32_t(k) < int32_t(Load32(piece + 16)); k++)
        {
            if ((Load16(Body(piece, k) + 24) & kCarriesOthers) == 0)
                continue;
            Store32(pieceOut, i);
            Store32(boneOut, SignedShort(Body(piece, k)));
            return 1u;
        }
    }
    // No: take the first body of the main piece
    const int32_t main = int32_t(Signed8(Load8(state + 12)));
    if (main < 0 || main >= count || int32_t(Load32(Piece(main) + 16)) <= 0)
        return 0u;
    Store32(pieceOut, main);
    Store32(boneOut, SignedShort(Body(Piece(main), 0)));
    return 1u;
})

// Tells how a biped can be reached with a blow or a jump: is it straight ahead, and at a good height?
//   In:  r3 from where; r4 in which direction; r5 where the target is; r6 the target {+172 flags, +1218 how it moves}; r7 where to put how far
//          the target is beside the line that goes straight ahead (from the target to the line), or 0; r8 where to put how far away it is, or 0
//   Out: r3 = 0 no, 1 just so, 2 well
// (name unconfirmed)
H3_REPLACE_INT(8211E268, biped_get_target_zone, {
    const uint32_t origin = ctx.r3.u32, facing = ctx.r4.u32, target = ctx.r5.u32, object = ctx.r6.u32, besideOut = ctx.r7.u32,
                   distanceOut = ctx.r8.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 96);
    constexpr uint32_t kIsBiped = 1, kIsAlive = 0x80;
    if (object == kNone || (ShiftBit(Load8(ObjectEntry(ctx, object) + 3)) & kIsBiped) == 0)
        return 0u;
    // Only while it walks or stands on the ground (1 and 4)
    const uint32_t data = Data(ctx, object), movement = Load8(data + 1218);
    if ((Load32(data + 172) & kIsAlive) == 0 || (movement != 1 && movement != 4))
        return 0u;
    const double zero = Real(kZero);
    if (distanceOut != 0)
        StoreFloat(distanceOut, zero);
    if (besideOut != 0)
        Copy(besideOut, kZeroVector, 12);
    // How tall is it? If it moves like a ball {+908, flag 2}, twice its radius
    const uint32_t definition = TagData(Load32(data));
    const double height = (Load32(definition + 908) & 2) != 0 ? Single(Real(definition + 920) * Real(kTwo)) : Real(definition + 912);
    // The direction as seen from above, made 1 long. Straight up or down there is none
    Store64(frame.Address(0), Load64(facing));
    Call(ctx, base, vector2d_normalize, frame.Address(0));
    if (!(ctx.f1.f64 > zero))
        return 0u;
    // How far is the target? As seen from above, by Pythagoras
    const Vector way = {
        Single(Real(target) - Real(origin)), Single(Real(target + 4) - Real(origin + 4)), Single(Real(target + 8) - Real(origin + 8))};
    const double distance = Single(std::sqrt(Single(way.x * way.x + Single(way.y * way.y))));
    if (distanceOut != 0)
        StoreFloat(distanceOut, distance);
    // How much of that is straight ahead? It has to be within 30 degrees to both sides
    const double ahead = Single(Real(frame.Address(0)) * way.x + Single(Real(frame.Address(4)) * way.y));
    if (!(ahead > Single(distance * Real(kCosine30))))
        return 0u;
    // What is left when we go that far: how far is it to the side, and up or down?
    const Vector rest = {Single(Real(facing) * -ahead + way.x), Single(Real(facing + 4) * -ahead + way.y), Single(Real(facing + 8) * -ahead + way.z)};
    if (besideOut != 0)
        WriteVector(besideOut, {-rest.x, -rest.y, -rest.z});
    // At what height? The target may be a bit under the line, and above it as much as it is tall and a bit more: 0.3 is good, 0.6 just so
    uint32_t answer = 0;
    if (rest.z > Real(kMinusThreeTenths) && rest.z < Single(height + Real(kThreeTenths)))
        answer = 2;
    else if (rest.z > Real(kMinusSixTenths) && rest.z < Single(height + Real(kSixTenths)))
        answer = 1;
    if (answer == 0)
        return 0u;
    // And how far to the side? Up to 0.6 is good, up to 1.1 just so. The game compares the squares: that saves the root
    const double aside = Single(rest.y * rest.y + Single(rest.x * rest.x));
    if (aside < Real(kGoodAsideSquared))
        return answer;
    return aside < Real(kMostAsideSquared) ? 1u : 0u;
})

#endif
