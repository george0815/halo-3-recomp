// Five functions of different systems: how a flying vehicle is pushed and turned, things that are carried by a lift or a ship, what follows after
// damage, the end of all sounds when a level begins or ends, and what the sound system gets to know about a new sound.
//
// They call other functions of the game or change its memory, in the same order as the original.
// H3Native/README.md explains how to read these functions; names are guesses.

#include "cseries/vectors.h"
#include "game/game_state_layout.h"
#include "objects/call_helpers.h"
#include "replace.h"
#include "types/variables_levels.h"
#include "types/variables_objects.h"
#include "types/variables_sound.h"

#include <cmath>
#include <cstdint>
#include <initializer_list>

H3_GAME_FUNCTION(82080608, system_milliseconds);
H3_GAME_FUNCTION(82081358, math_sine);  // sin
H3_GAME_FUNCTION(82081428, math_cosine);  // cos
H3_GAME_FUNCTION(8209B308, vector3d_normalize);
H3_GAME_FUNCTION(8209BC18, bsp3d_find_leaf);
H3_GAME_FUNCTION(8209C9F8, teams_are_enemies);
H3_GAME_FUNCTION(8209CB80, object_get_velocities);
H3_GAME_FUNCTION(8209D1A0, matrix4x3_multiply);
H3_GAME_FUNCTION(8209F668, object_get_collision_model_info);
H3_GAME_FUNCTION(8209FB10, matrix4x3_inverse_transform_point);
H3_GAME_FUNCTION(820AC748, object_try_and_get_and_verify_type);
H3_GAME_FUNCTION(820AC7C0, datum_try_and_get);
H3_GAME_FUNCTION(820ADE58, matrix4x3_transform_point);
H3_GAME_FUNCTION(820C1638, animation_channel_is_first);
H3_GAME_FUNCTION(820C9180, object_get_world_matrix);
H3_GAME_FUNCTION(820D04C8, data_next_handle);
H3_GAME_FUNCTION(820DA2E8, unit_get_boost);  // weapon_overcharge_part
H3_GAME_FUNCTION(820DB610, matrix3x3_to_quaternion);
H3_GAME_FUNCTION(820ED598, matrix4x3_transform_vector);
H3_GAME_FUNCTION(820F07D0, matrix4x3_from_forward_and_up);
H3_GAME_FUNCTION(820F1138, real_drive_to_target);
H3_GAME_FUNCTION(820F25A0, matrix4x3_inverse);
H3_GAME_FUNCTION(820F26B0, quaternion_get_axis_angle);
H3_GAME_FUNCTION(820F2778, vehicle_apply_forces);
H3_GAME_FUNCTION(820F6048, game_engine_get_state);
H3_GAME_FUNCTION(820F6098, damage_send_to_consoles);
H3_GAME_FUNCTION(820F8500, sound_class_get);
H3_GAME_FUNCTION(820F9188, sound_distances_get);
H3_GAME_FUNCTION(820F9528, gain_to_decibels);
H3_GAME_FUNCTION(820F9A98, sound_tags_playback_reset);
H3_GAME_FUNCTION(82137F40, sound_classes_update);
H3_GAME_FUNCTION(8213B140, sound_stop);
H3_GAME_FUNCTION(8213D580, sound_get_playing_options);
H3_GAME_FUNCTION(8213E350, decoded_sounds_feed_all);
H3_GAME_FUNCTION(821A2A70, voices_stop_or_restart_all);
H3_GAME_FUNCTION(821A2C18, sound_step_if_late);
H3_GAME_FUNCTION(821EC7B0, data_next_index);
H3_GAME_FUNCTION(821F7E70, looping_sounds_delete_all);
H3_GAME_FUNCTION(821F9F28, pending_sounds_release_all);
H3_GAME_FUNCTION(821FAD80, sound_messages_receive);
H3_GAME_FUNCTION(822180E8, points_for_kill);
H3_GAME_FUNCTION(82225F78, player_training_note_damage);
H3_GAME_FUNCTION(8229B7E8, player_death_give_points);
H3_GAME_FUNCTION(822FA1E0, sound_channel_end);
H3_GAME_FUNCTION(82318A80, object_move_and_tell);
H3_GAME_FUNCTION(82325F28, unit_damage_aftermath);
H3_GAME_FUNCTION(82336950, object_break_completely);
H3_GAME_FUNCTION(82339FB0, object_push_by_damage);
H3_GAME_FUNCTION(8233DC00, player_note_special_hit);
H3_GAME_FUNCTION(8234B7D8, weapon_wear_by_hit);
H3_GAME_FUNCTION(82355A60, motor_stop_slots);  // object_stop_functions

namespace
{
    using namespace h3::native::objects::call_helpers;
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
    Vector Scaled(const Vector& a, double by) { return {Single(a.x * by), Single(a.y * by), Single(a.z * by)}; }
    Vector Added(const Vector& a, const Vector& b) { return {Single(a.x + b.x), Single(a.y + b.y), Single(a.z + b.z)}; }
    Vector Without(const Vector& a, const Vector& b) { return {Single(a.x - b.x), Single(a.y - b.y), Single(a.z - b.z)}; }

    constexpr uint32_t kMinusOne = 0x82032938;
    constexpr uint32_t kUnitTypes = 0x1003;  // the kinds of objects that can be controlled, one bit each
    constexpr uint32_t kFilm = 4;            // the kind of game in which nothing new happens, because everything was recorded
    uint32_t KindOfGame(const PPCContext& ctx) { return Load8(TlsSlot(ctx, kGame) + 20); }
}

// Pushes and turns a flying vehicle so that it gets the speed that its driver wants: ahead, to the side and up. When it flies ahead and turns, it
// leans to the side.
//   In:  r3 the wanted speeds {ahead, to the side, up; the third one follows what the driver does}; r4 vehicle; r5 its body {.., +108 how strongly
//        it can be moved now}
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(820F1CC8, vehicle_fly_update, {
    constexpr uint32_t kTenth = 0x82022DBC, kRealMinimum = 0x8203AA78, kTurnScale = 0x82022BBC, kThirdOfTurn = 0x82000E90;
    constexpr uint32_t kLeanAtLeast = 0x8200217C, kLeanSideways = 0x820009E0, kTurnPart = 0x820009E4;  // 0.075, -0.25 and 0.955
    constexpr uint32_t kStopIsKnown = 0x831DB304, kStop = 0x831DB300;  // a number that is worked out only once
    // How the kind of vehicle flies
    constexpr uint32_t kHighestSpeed = 0, kBrakeAhead = 12, kHighestSideways = 16, kBrakeSideways = 28, kUpLimits = 32, kBrakeUp = 44, kTurning = 48,
                       kBraking = 52, kStrength = 56, kSlowTurning = 60, kLeanMost = 64;
    const uint32_t speeds = ctx.r3.u32, vehicle = ctx.r4.u32, body = ctx.r5.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 448);
    const uint32_t time = TlsSlot(ctx, kGameTime), data = Data(ctx, vehicle), definition = TagData(Load32(data)), flight = Load32(definition + 812);
    const double seconds = Real(time + 8), one = Real(kOne), zero = Real(kZero), strength = Real(flight + kStrength);
    // Faster while it boosts
    double boost = one;
    if ((Load16(data + 1096) & 16) != 0)
    {
        Call(ctx, base, unit_get_boost, vehicle);
        boost = Single(ctx.f1.f64 * Single(Real(definition + 720) - one) + one);
    }
    const double highest = Single(Real(flight + kHighestSpeed) * boost);
    const uint32_t angleAt = frame.Address(12), scratch = frame.Address(0), velocityAt = frame.Address(32), aheadAt = data + 400;
    StoreFloat(angleAt, highest);
    Call(ctx, base, object_get_velocities, vehicle, velocityAt, scratch);
    // Up (1) or down (-1), if the driver holds one of the buttons
    if ((Load32(data + 372) & 0x400000) != 0)
        StoreFloat(data + 504, Real(kMinusOne));
    else if ((Load32(data + 392) & 2) != 0)
        StoreFloat(data + 504, one);
    const double rises = Real(data + 504);
    ctx.f1.f64 = Single(Real(flight + kUpLimits + (rises < zero ? 4 : 0)) * rises);
    ctx.f2.f64 = one;
    ctx.f3.f64 = seconds;
    Call(ctx, base, real_drive_to_target, speeds + 8, flight + kUpLimits);

    const double wantedAhead = Single(Real(speeds) * boost), wantedSideways = Real(speeds + 4), wantedUp = Real(speeds + 8), mass = Real(data + 684);
    const double perHighest = Single(one / highest);
    // The nearer to the highest speed, the more it is pushed
    const auto Push = [&](double wanted) {
        const double share = Single(Clamp(wanted, -highest, highest) * perHighest);
        return Single(mass * Single(share * share));
    };
    const double pushAhead = Push(wantedAhead), pushSideways = Push(wantedSideways), pushUp = Push(wantedUp);
    // The direction up, as seen from the vehicle: at a right angle to the direction ahead
    const Vector ahead = ReadVector(aheadAt);
    WriteVector(scratch, {-Single(ahead.x * ahead.z), -Single(ahead.y * ahead.z), Single(-(ahead.z * ahead.z - one))});
    Call(ctx, base, vector3d_normalize, scratch);
    const Vector up = ctx.f1.f64 == zero ? Vector{one, zero, zero} : ReadVector(scratch);
    const Vector side = {Single(ahead.z * up.y - Single(ahead.y * up.z)), Single(ahead.x * up.z - Single(ahead.z * up.x)),
                         Single(ahead.y * up.x - Single(ahead.x * up.y))};
    const Vector velocity = ReadVector(velocityAt);
    const double canMove = Real(body + 108);
    const double nowUp = Sum(velocity.y, up.y, velocity.z, up.z, velocity.x, up.x);
    const double nowAhead = Sum(velocity.z, ahead.z, velocity.y, ahead.y, velocity.x, ahead.x);
    const double nowSideways = Sum(velocity.y, side.y, velocity.z, side.z, velocity.x, side.x);
    const auto Force = [&](double wanted, double now, double push) {
        return Single(Single(Single(Single(wanted - now) * canMove) * push) * strength);
    };
    const double forceUp = Force(wantedUp, nowUp, pushUp), forceAhead = Force(wantedAhead, nowAhead, pushAhead),
                 forceSideways = Force(wantedSideways, nowSideways, pushSideways);
    const auto Part = [&](double upPart, double aheadPart, double sidePart) {
        return Single(sidePart * forceSideways + Single(aheadPart * forceAhead + Single(upPart * forceUp)));
    };
    Vector force = {Part(up.x, ahead.x, side.x), Part(up.y, ahead.y, side.y), Part(up.z, ahead.z, side.z)};

    if ((Load32(kStopIsKnown) & 1) == 0)
    {
        Store32(kStopIsKnown, Load32(kStopIsKnown) | 1);
        StoreFloat(kStop, Single(Single(double(Short(time + 4))) * Real(kTenth)));
    }
    // Brakes in each direction in which the driver doesn't want to go. It never brakes so much that it would go backwards
    const double stop = Real(kStop), braking = Real(flight + kBraking);
    const auto Brake = [&](double now, uint32_t limit, const Vector& direction, bool usesStrength) {
        const double sign = now > zero ? one : Real(kMinusOne), most = Single((now < zero ? -now : now) * stop);
        double by = Real(flight + limit);
        if (by < zero)
            by = -by;
        by = Single(Single(braking * by) * sign);
        if (usesStrength)
            by = Single(by * strength);
        by = Single(canMove * Clamp(-by, -most, most));
        force = Added(Scaled(direction, by), force);
    };
    if (Real(speeds) == zero)
        Brake(nowAhead, kBrakeAhead, ahead, true);
    if (wantedSideways == zero)
        Brake(nowSideways, kBrakeSideways, side, false);
    if (wantedUp == zero)
        Brake(nowUp, kBrakeUp, up, false);

    // By how much does it lean to the side?
    const double leanMost = Real(flight + kLeanMost), turning = Single(Real(flight + kTurning) * Real(kTurnScale)), minimum = Real(kRealMinimum);
    double turnMost = Real(kThirdOfTurn);
    if ((Load32(data + 392) & 0x1000) != 0)
        turnMost = Single(Real(flight + kSlowTurning) * turnMost);
    const double sidewaysMost = Real(flight + kHighestSideways);
    const double shareSideways = sidewaysMost < minimum ? zero : Single(wantedSideways / std::fabs(sidewaysMost));
    const double shareAhead = highest < minimum ? zero : Single(perHighest * wantedAhead);
    const auto Size = [&](double value) { return value < zero ? -value : value; };
    const double difference = Single(Size(shareAhead) - Size(shareSideways)), moreAhead = difference > zero ? difference : zero;
    const double leanAtLeast = Single(leanMost * Real(kLeanAtLeast));
    double lean = Single(Single(shareSideways * leanMost) * Real(kLeanSideways));
    // It flies in another direction than the one in which it looks: leans into the curve
    const double drift = Single(velocity.y * ahead.x - Single(ahead.y * velocity.x));
    const double curve = Single(Single(Single(drift / std::fabs(highest)) * moreAhead) * leanMost);
    if (Size(lean) > leanAtLeast)
    {
        // Leans at least as much as the driver wants
        if (lean < zero ? lean > curve : !(lean > curve))
            lean = curve;
    }
    else if (Size(curve) > Size(lean))
        lean = curve;
    lean = Clamp(lean, -leanMost, leanMost);
    ctx.f1.f64 = lean;
    Call(ctx, base, math_cosine);
    const double cosine = Single(ctx.f1.f64);
    ctx.f1.f64 = lean;
    Call(ctx, base, math_sine);
    const double sine = Single(ctx.f1.f64);
    const Vector look = ReadVector(aheadAt), across = Scaled(Cross(look, up), sine);
    WriteVector(scratch, {Single(cosine * up.x + across.x), Single(cosine * up.y + across.y), Single(cosine * up.z + across.z)});

    // How must it turn to get from how it is now to that? {scale, three directions, place}
    const uint32_t isNow = frame.Address(48), wanted = frame.Address(112), turn = frame.Address(176);
    Call(ctx, base, matrix4x3_from_forward_and_up, isNow, data + 96, data + 108);
    Call(ctx, base, matrix4x3_from_forward_and_up, wanted, aheadAt, scratch);
    Call(ctx, base, matrix4x3_inverse, isNow, isNow);
    Call(ctx, base, matrix4x3_multiply, wanted, isNow, turn);
    Call(ctx, base, matrix3x3_to_quaternion, turn + 4, velocityAt);
    Call(ctx, base, quaternion_get_axis_angle, velocityAt, angleAt, scratch);
    const double speed = Clamp(Single(Single(Real(angleAt) * turnMost) * Real(kTurnPart)), -turnMost, turnMost);
    const Vector spin = Scaled(Without(Scaled(ReadVector(scratch), speed), ReadVector(data + 132)), Single(Real(body + 108) * turning));
    const double massNow = Real(data + 684);
    WriteVector(scratch, Scaled(force, massNow));
    WriteVector(velocityAt, Scaled(spin, massNow));
    ctx.f1.f64 = zero;
    Call(ctx, base, vehicle_apply_forces, vehicle, body, 0u, 0u, scratch, velocityAt, 0u);
    return ctx.r3.u32;
})

// An object that stands on something that moves (a lift, a large ship) is moved along with it.
//   In:  r3 object {+172 bits: 4 = is on something that moves; +164 on what}; r4 and r5 where to put by how much its speed changes afterwards, and
//        the speed that it has itself; r6 1 to work out exactly where it will be, 0 to only look how far the thing has moved
//   Out: r3 (bool) it was moved
// (name unconfirmed)
H3_REPLACE_INT(820F3788, object_move_with_early_mover, {
    constexpr uint32_t kMoverSize = 304, kMostMovers = 9728, kMoverCount = 9856;
    constexpr uint32_t kBodySize = 144;
    const uint32_t object = ctx.r3.u32, changeOut = ctx.r4.u32, speedOut = ctx.r5.u32, isExact = ctx.r6.u32 & 0xFF;
    const uint32_t entry = ObjectEntry(ctx, object), data = Load32(entry + 12);
    if ((Load32(data + 172) & 4) == 0)
        return 0;
    // {.., +36 and +48 where its middle was and will be, +60 to +104 how it moves and turns, in both ticks, .., +212 a matrix that says how it
    // moves in one
    //  tick, +264 and +265 whether that is known, +268 how many solid parts it has, +272 which}
    const uint32_t movers = TlsSlot(ctx, tls::kEarlyMovers), mover = Load32(data + 164);
    const int32_t count = int32_t(Load32(movers + kMoverCount));
    int32_t index = 0;
    while (index < count && Load32(movers + kMostMovers + uint32_t(index) * 4) != mover)
        ++index;
    if (index >= count)
        return 0;
    const uint32_t moves = movers + uint32_t(index) * kMoverSize;
    if (Load8(moves + 264) == 0 || Load8(moves + 265) == 0 || Load32(data + 16) != kNone)
        return 0;
    const uint32_t moverData = Data(ctx, mover), moverBody = Load32(moverData + 160);
    if (moverBody == kNone)
        return 0;
    const uint32_t body = Load32(Load32(kPhysicsBodies) + 68) + (moverBody & 0xFFFF) * kBodySize;
    const int32_t shape = int8_t(Load8(body + 12));
    if (shape < 0 || shape >= int32_t(Load32(body + 36)))
        return 0;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 288);
    const uint32_t matrix = frame.Address(112), place = matrix + 40, step = moves + 212, speed = data + 120, scratch = frame.Address(16);
    const uint32_t definition = TagData(Load32(moverData));
    Call(ctx, base, object_get_world_matrix, object, matrix);

    if (isExact != 0 && (Load16(definition + 2) & 0x80) != 0)
    {
        // How a point of the mover moves: as its middle, and around it
        const auto SpeedAt = [&](const Vector& at, uint32_t middle, uint32_t moving, uint32_t turning) {
            const Vector d = Without(at, ReadVector(moves + middle)), w = ReadVector(moves + turning);
            const Vector around = {Single(w.y * d.z - Single(w.z * d.y)), Single(w.z * d.x - Single(w.x * d.z)),
                                   Single(w.x * d.y - Single(w.y * d.x))};
            return Added(ReadVector(moves + moving), around);
        };
        const uint32_t newMatrix = frame.Address(48), newPlace = newMatrix + 40;
        Call(ctx, base, matrix4x3_multiply, step, matrix, newMatrix);
        // Its own speed, turned as the mover turns
        WriteVector(speed, Without(ReadVector(speed), SpeedAt(ReadVector(place), 36, 60, 84)));
        Call(ctx, base, matrix4x3_transform_vector, step, speed, speed);
        const Vector goal = ReadVector(newPlace);
        WriteVector(changeOut, SpeedAt(goal, 48, 72, 96));

        // Some things could get inside of a solid part of the mover: those are lifted a little when they are outside of a part
        constexpr uint32_t kCanGetInside = 0x20, kLift = 0x8202A104;
        if (Load32(moves + 268) != 0 && (ShiftBit(Load8(ObjectEntry(ctx, object) + 3)) & kCanGetInside) != 0)
        {
            const uint32_t info = scratch, now = Data(ctx, object);
            if (True(Call(ctx, base, object_get_collision_model_info, info, mover)))
            {
                const uint32_t model = Load32(info + 8), bones = Load32(info + 16);
                for (uint32_t i = 0; int32_t(i) < int32_t(Load32(moves + 268)); ++i)
                {
                    // Which part: {region, version, piece, bone}, a byte each
                    const uint32_t part = Load32(moves + 272 + i * 4);
                    const uint32_t region = Load32(model + 36) + (part >> 24) * 16;
                    const uint32_t version = Load32(region + 8) + ((part >> 16) & 0xFF) * 40;
                    const uint32_t piece = Load32(version + 8) + ((part >> 8) & 0xFF) * 100;
                    const uint32_t inBone = Call(ctx, base, matrix4x3_inverse_transform_point, bones + (part & 0xFF) * 52, newPlace,
                        scratch);
                    if (Call(ctx, base, bsp3d_find_leaf, piece + 4, 0u, inBone) != kNone)
                        continue;
                    const double lift = Real(kLift);
                    const Vector direction = ReadVector(now + 360);
                    WriteVector(newPlace, {Single(direction.x * lift + goal.x), Single(direction.y * lift + goal.y),
                                           Single(direction.z * lift + goal.z)});
                    break;
                }
            }
        }
        Call(ctx, base, object_move_and_tell, object, newPlace, newMatrix + 4, newMatrix + 28, 0u, 0u);
        Copy(speedOut, speed, 12);
        return 1;
    }
    // Only by how far the mover has moved it, as a speed
    Call(ctx, base, matrix4x3_transform_point, step, place, scratch);
    const double ticksPerSecond = Single(double(Short(TlsSlot(ctx, kGameTime) + 4)));
    const Vector moved = Scaled(Without(ReadVector(place), ReadVector(scratch)), ticksPerSecond);
    Call(ctx, base, object_move_and_tell, object, scratch, 0u, 0u, 0u, 0u);
    const uint32_t oldSpeed[] = {Load32(speed), Load32(speed + 4), Load32(speed + 8)};
    const double minusOne = Real(kMinusOne);
    WriteVector(speed, Added(ReadVector(speed), moved));
    WriteVector(changeOut, Scaled(moved, minusOne));
    for (uint32_t i = 0; i < 3; ++i)
        Store32(speedOut + i * 4, oldSpeed[i]);
    return 1;
})

// After an object was damaged: remembers how much (its body and its shield glow or flash because of that), and tells everyone who wants to know:
// the AI, the points of the game, the hints for players, and the body itself.
//   In:  r3 object; r4 the damage {+0 what kind (the lowest two bits are something else), +4 bits, +8 its tag, +12 player who did it, +16 unit who
//        did it, +20 team, .., +64 how much for the body, +68 how much for the shield}
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(820F5AF0, object_damage_aftermath, {
    constexpr uint32_t kTiny = 0x8202490C;  // 0.0001
    enum : uint32_t { kKills = 1, kBreaksShield = 2, kStopsActions = 0x200, kIsSilent = 0x800 };  // bits of the damage
    const uint32_t object = ctx.r3.u32, damage = ctx.r4.u32, tag = Load32(damage + 8), definition = TagData(tag), data = Data(ctx, object);
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 144);
    const double one = Real(kOne), zero = Real(kZero);
    const auto AtMostOne = [&](double value) { return value > one ? one : value; };
    // Adds up damage for the pictures: {+0 of late, .., +8 in this tick}
    const auto Remember = [&](double amount, bool isAll, uint32_t at, uint32_t isOldAt) {
        if (isAll && !(amount > one))
            amount = one;
        else if (!(amount > Real(kTiny)))
            return;
        const double ofLate = Real(data + at);
        StoreFloat(data + at + 8, AtMostOne(Single(amount + Real(data + at + 8))));
        StoreFloat(data + at, AtMostOne(Single(ofLate + amount)));
        Store8(data + isOldAt, 0);
    };
    const uint32_t bits = Load32(damage + 4);
    Remember(Real(damage + 64), (bits & kKills) != 0, 260, 281);
    if (KindOfGame(ctx) == kFilm)
    {
        // The values after the eighth go on the stack
        Store8(frame.Address(15), (bits >> 2) & 1);
        Store8(frame.Address(7), (bits >> 8) & 1);
        ctx.f1.f64 = Real(damage + 48);
        Call(ctx, base, object_push_by_damage, object, tag, uint32_t(Short(damage + 60)), damage + 12, 0u, damage + 24, damage + 36,
            (bits >> 7) & 1);
    }

    // Whoever did it
    const uint32_t attacker = Load32(damage + 16);
    if (attacker != kNone)
        if (const uint32_t unit = Call(ctx, base, object_try_and_get_and_verify_type, attacker, kUnitTypes); unit != 0)
        {
            constexpr uint32_t kWeapons = 608;  // the handles of what a unit carries
            if ((Load32(damage + 4) & kKills) != 0)
            {
                const uint32_t now = Data(ctx, attacker);
                if (const int32_t held = int8_t(Load8(now + 602)); held != -1)
                {
                    const uint32_t weapon = Load32(now + kWeapons + uint32_t(held) * 4);
                    if (weapon != kNone && (Load8(damage) & 0xFC) == 100)
                        Call(ctx, base, weapon_wear_by_hit, weapon, object);
                }
            }
            // In the campaign, with a certain skull: whoever hits an enemy with the fist gets the shield back
            const auto ReloadsShield = [&] {
                if (Load32(unit + 380) == kNone)
                    return false;
                const uint32_t game = TlsSlot(ctx, kGame);
                if (((Load32(game + 16) == 1 ? Load32(game + 340) : 0) & 2) == 0)
                    return false;
                const uint32_t kind = Load8(damage) >> 2;
                if (kind != 3 && kind != 25 && kind != 26)
                    return false;
                constexpr uint32_t kPlayersTeam = 1;
                if (Load8(ObjectEntry(ctx, object) + 3) > 1 || Load32(data + 364) == kNone || Load32(data + 376) == kNone)
                    return false;
                return True(Call(ctx, base, teams_are_enemies, Load32(data + 376), kPlayersTeam));
            };
            if (ReloadsShield())
                Store16(unit + 272, 0);
        }

    const double shieldDamage = Real(damage + 68);
    if ((Load32(data + 276) & 0x2000) == 0)
        Remember(shieldDamage, (Load32(damage + 4) & kBreaksShield) != 0, 256, 280);
    const auto TypeBit = [&] { return ShiftBit(uint32_t(int32_t(int8_t(Load8(data + 154))))); };
    if (KindOfGame(ctx) != kFilm && (Load32(damage + 4) & kIsSilent) == 0)
    {
        const double both = Single(Real(damage + 64) + shieldDamage);
        const uint32_t counts = (Load32(definition + 20) >> 18) & 1;
        if ((TypeBit() & kUnitTypes) != 0 && (Load32(damage + 4) & kKills) != 0)
        {
            // Someone was killed
            const auto Team = [&] { return uint32_t(int32_t(int8_t(Load8(damage + 20)))); };
            if (const uint32_t player = Load32(damage + 12); player != kNone)
                Call(ctx, base, player_note_special_hit, object, player, Team(), uint32_t(Load8(damage)), counts);
            if (Load32(TlsSlot(ctx, kGame) + 16) == 1)
            {
                ctx.f1.f64 = both;
                Call(ctx, base, points_for_kill, object, Load32(damage + 12), Load32(damage + 16), Team(), uint32_t(Load8(damage)));
            }
            if (const uint32_t rules = Call(ctx, base, game_engine_get_state); rules != 0 && Load8(rules + 1024) != 0)
            {
                ctx.f1.f64 = both;
                Call(ctx, base, player_death_give_points, rules, object, Load32(damage + 12), Team(), uint32_t(Load8(damage)), 0u, counts);
            }
            if (const uint32_t player = Load32(damage + 12); player != kNone)
                if (Call(ctx, base, datum_try_and_get, TlsSlot(ctx, kPlayers), player) != 0)
                    Call(ctx, base, player_training_note_damage, player, object, uint32_t(Load8(damage)));
        }
    }

    constexpr uint32_t kCreature = 0x800;
    if (const uint32_t type = TypeBit(); (type & kUnitTypes) != 0)
        Call(ctx, base, unit_damage_aftermath, object, damage);
    else if ((type & kCreature) != 0 && (Load32(damage + 4) & kKills) != 0)
    {
        // Stops what it does at the moment
        const uint32_t now = Data(ctx, object), motor = now + uint32_t(Short(now + 354));
        if (motor != 0 && Load32(motor) != kNone && Load32(motor + 8) != kNone && Load8(motor + 26) != 0 &&
            !True(Call(ctx, base, animation_channel_is_first, motor)))
            Call(ctx, base, motor_stop_slots, object, 15u, 0u);
    }
    if ((Load32(damage + 4) & kStopsActions) != 0)
        Call(ctx, base, object_break_completely, object, Load32(damage + 12), Load32(damage + 16), uint32_t(Load8(damage)), 0u);
    if ((TypeBit() & kUnitTypes) != 0 && (Real(damage + 68) > zero || Real(damage + 64) > zero))
        Store32(Data(ctx, object) + 1004, Load32(TlsSlot(ctx, kGameTime) + 12));  // when it was hurt last
    return Call(ctx, base, damage_send_to_consoles, object, damage);
})

// Ends all sounds, when a level begins or ends, or when the game jumps to another time. Some may go on, such as music and the sounds of the menu.
//   In:  r3 bits: 16 some sounds go on; 32 with that, even more of them
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(820F8908, sounds_end_for_level_change, {
    constexpr uint32_t kSoundSize = 192;
    // {.., +40 one after the other, .., +6312 how many, .., +6317 something is left to do}
    constexpr uint32_t kDeviceSize = 32;
    constexpr uint32_t kMusic = 38, kInterface = 32;  // classes of sounds
    const uint32_t flags = ctx.r3.u32;
    const bool someGoOn = (flags & 16) != 0, moreGoOn = (flags & 32) != 0;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 80);
    if (!someGoOn)
    {
        // Everything ends, also what is only paused
        if (Load8(Load32(kSoundSystem) + 155) != 0)
            Call(ctx, base, voices_stop_or_restart_all, 2u, 0u);
    }
    else if (!moreGoOn)
        StoreFloat(Load32(kSoundSystem) + 616, Real(kZero));

    if (Load8(Load32(kSoundSystem) + 152) != 0)
    {
        Call(ctx, base, pending_sounds_release_all);
        uint32_t handle = Call(ctx, base, data_next_handle, Load32(kPlayedSounds), kNone);
        while (handle != kNone)
        {
            const uint32_t sound = Load32(Load32(kPlayedSounds) + 68) + (handle & 0xFFFF) * kSoundSize;
            const auto Ends = [&] {
                if (!someGoOn)
                    return true;
                const int32_t soundClass = int8_t(Load8(TagData(Load32(sound + 12)) + 2));
                if ((Load16(sound + 4) & 0x400) != 0 && moreGoOn)
                    return false;
                if (soundClass == int32_t(kMusic))
                    return !moreGoOn;
                if (soundClass == int32_t(kInterface))
                    return false;
                // Those of four other kinds ask their class
                constexpr uint32_t kCanGoOn = 0x1E;
                if ((ShiftBit(uint32_t(int32_t(int8_t(Load8(sound + 2))))) & kCanGoOn) == 0)
                    return true;
                return Load8(Call(ctx, base, sound_class_get, uint32_t(soundClass)) + 132) != 1;
            };
            if (Ends())
                Call(ctx, base, sound_stop, handle, 10u);
            else
                Store32(sound + 148, kNone);
            const uint32_t sounds = Load32(kPlayedSounds), next = Call(ctx, base, data_next_index, sounds, (handle + 1) & 0xFFFF);
            handle = next == kNone ? kNone : uint32_t(Load16(Load32(sounds + 68) + Load32(sounds + 36) * next)) << 16 | next;
        }
        if (!someGoOn)
        {
            const int32_t devices = int32_t(Load32(kSoundVoices + 6312));
            for (int32_t i = 0; i < devices; ++i)
                Call(ctx, base, sound_channel_end, kSoundVoices + 40 + uint32_t(i) * kDeviceSize);
            // Waits until everything is quiet
            do
            {
                Call(ctx, base, sound_messages_receive);
                Call(ctx, base, sound_classes_update);
                Call(ctx, base, decoded_sounds_feed_all);
            } while (Load8(kSoundVoices + 6317) != 0);
        }
        else
            Call(ctx, base, sound_step_if_late);
    }

    const uint32_t now = Call(ctx, base, system_milliseconds), system = Load32(kSoundSystem);
    // The clock of the sounds begins anew
    Store32(system + 164, now);
    if (!someGoOn)
        Store32(system + 168, 0);
    Store32(system + 640, kNone);
    Store32(system + 648, kNone);
    Call(ctx, base, sound_tags_playback_reset);
    Store32(TlsSlot(ctx, tls::kGameSound) + 52, 0);
    if (!someGoOn)
        Call(ctx, base, looping_sounds_delete_all);
    return ctx.r3.u32;
})

// Fills in what the sound system needs to know to play a sound: how fast its samples go, how loud, from how far it can be heard, and many yes-or-no
// questions.
//   In:  r3 which channel; r4 the sound; r5 how it shall sound; r6 where to put it
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(820F9B38, sound_channel_settings_get, {
    constexpr uint32_t kRates = 0x82039274;     // how many points per second, for each kind: 22050, 44100, 32000
    constexpr uint32_t kChannelSize = 36, kClassSize = 152, kPlayerSize = 80;
    // The answers, at +96 of what comes out
    enum : uint32_t
    {
        kHasEffect = 1, kUsesOcclusion = 2, kIsFixed = 4, kIsLoudest = 8, kIsImportant = 16, kHasDirection = 32, kIs64 = 64, kIsWhole = 128,
        kIs512 = 512, kIs1024 = 1024, kIsInterface = 4096, kIs8192 = 8192,
    };
    const int32_t channelIndex = int16_t(ctx.r3.u32);
    const uint32_t sound = ctx.r4.u32, settings = ctx.r5.u32, out = ctx.r6.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 144);
    const uint32_t globals = Load32(kGameGlobalsTag), tag = Load32(sound + 12), definition = TagData(tag), system = Load32(kSoundSystem);
    const uint32_t channel = Load32(kSoundChannels) + uint32_t(channelIndex) * kChannelSize;
    const int32_t classIndex = int8_t(Load8(definition + 2));
    const uint32_t soundGlobals = int32_t(Load32(globals + 188)) != 0 ? Load32(globals + 192) : 0;
    const uint32_t soundClass = Load32(TagData(Load32(soundGlobals + 12)) + 4) + uint32_t(classIndex) * kClassSize;
    // It has two pairs of loudness, one of them for when the player looks through a scope or the like
    const uint32_t player = system + uint32_t(int32_t(int8_t(Load8(sound + 169)))) * kPlayerSize;
    const uint32_t loudness = soundClass + (Load8(player + 183) != 0 ? 32 : 16);

    const int32_t format = int8_t(Load8(Load32(Load32(kSoundTags) + 4) + uint32_t(Short(definition + 4)) * 3));
    // What belongs to the sound's kind
    Store32(out + 4, Load32(kRates + uint32_t(format) * 4));
    Store16(out + 16, uint32_t(int32_t(int8_t(Load8(definition + 2)))));
    Store16(out + 18, uint32_t(int32_t(int8_t(Load8(sound + 171)))));
    Store16(out + 84, Load16(channel + 14));
    const uint32_t scratch = frame.Address(8);
    const auto Decibels = [&](double gain, uint32_t more) {
        ctx.f1.f64 = gain;
        Store32(scratch, Call(ctx, base, gain_to_decibels));
        return Single(Real(scratch) + Real(more));
    };
    StoreFloat(out + 24, Decibels(Real(kMainVolume), loudness));
    const double one = Real(kOne);
    StoreFloat(out + 20, Decibels(one, loudness + 4));
    // What the one who starts it wants, passed on
    Store32(out + 28, Load32(settings + 8));
    StoreFloat(out + 64, Real(settings + 28));
    Call(ctx, base, sound_distances_get, sound + 24, Load32(sound + 12), out + 68);
    Store32(out + 88, Load32(settings + 4));
    Store32(out + 32, Load32(settings + 12));
    Store32(out + 36, Load32(settings + 16));

    uint32_t answers = Load32(out + 96);
    const auto Answer = [&](uint32_t bit, bool isYes) { answers = isYes ? answers | bit : answers & ~bit; };
    const uint32_t soundBits = Load16(sound + 6), classBits = Load16(soundClass + 10), settingBits = Load32(settings);
    const auto IsOneOf = [](int32_t value, std::initializer_list<int32_t> list) {
        for (const int32_t i : list)
            if (i == value)
                return true;
        return false;
    };
    // (Those with only a number as their name aren't known)
    Answer(kUsesOcclusion, (classBits & 8) != 0);
    Answer(kIsLoudest, (classBits & 2) != 0);
    Answer(kIsImportant, Load8(soundClass + 132) == 1);
    Answer(kIsFixed, (classBits & 2) != 0 || (soundBits & 8) != 0);
    Answer(kIs64, (classBits & 0x200) != 0);
    Answer(kIsWhole, (Load8(sound + 27) & 0xF0) == 0);
    Answer(kIs8192, (classBits & 0x80) != 0 && (classBits & 8) != 0);
    Answer(kIs512, (soundBits & 0x20) != 0);
    Answer(kIs1024, (settingBits & 0x40) != 0);
    Answer(kIsInterface, IsOneOf(int8_t(Load8(definition + 2)), {32, 38, 19, 45, 46, 47, 48}));
    if ((settingBits & 0x10) != 0)
    {
        answers |= kHasDirection;
        Copy(out + 104, settings + 44, 16);
    }
    // Without a number there is no effect such as an echo
    if (Load16(out + 18) != 0xFFFF)
        answers |= kHasEffect;
    Store32(out + 96, answers);

    // Some numbers of a sound depend on others: {0, seconds since it began, loudness, how far away, three more}
    const uint32_t inputs = frame.Address(16);
    const int32_t milliseconds = int32_t(Load32(Load32(kSoundSystem) + 168) - Load32(sound + 148));
    StoreFloat(inputs + 8, Real(sound + 28));
    StoreFloat(inputs + 12, Real(settings + 24));
    StoreFloat(inputs, Real(kZero));
    Copy(inputs + 16, settings + 32, 12);
    StoreFloat(inputs + 4, Single(double(milliseconds / 1000)));
    Call(ctx, base, sound_get_playing_options, tag, Load32(sound + 8), inputs, out + 120);
    Store32(out + 120, Load32(sound + 160));
    // How loud it is: some get quieter with the distance
    const double loud = Real(sound + 28);
    StoreFloat(out + 124, (Load8(sound + 24) & 1) != 0 ? Single(Single(std::sqrt(Single(one - Real(settings + 24)))) * loud) : loud);
    return ctx.r3.u32;
})
