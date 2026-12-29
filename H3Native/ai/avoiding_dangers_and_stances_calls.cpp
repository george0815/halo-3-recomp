// How creatures get out of the way: of other vehicles, of grenades and falling things; whom they look at just to look at somebody; with which
// movements they stand and walk; and if two things that move along lines come near each other.
//
// They call other functions of the game or change its memory, in the same order as the original.
// H3Native/README.md explains how to read these functions; names are guesses.

#include "cseries/vectors.h"
#include "game/game_state_layout.h"
#include "objects/call_helpers.h"
#include "replace.h"
#include "types/string_names.h"
#include "types/variables_objects.h"

#include <cmath>
#include <cstdint>

H3_GAME_FUNCTION(82098C90, game_pow);  // pow
H3_GAME_FUNCTION(8209B308, vector3d_normalize);
H3_GAME_FUNCTION(8209C9F8, teams_are_enemies);
H3_GAME_FUNCTION(8209CB80, object_get_velocities);
H3_GAME_FUNCTION(8209F098, ray_intersects_sphere);
H3_GAME_FUNCTION(820AE678, vector2d_normalize);
H3_GAME_FUNCTION(820C1570, actor_unit_is_busy);
H3_GAME_FUNCTION(820C51D0, ai_point_get_world_position);
H3_GAME_FUNCTION(820CB8A8, actor_get_general_properties_word_6);
H3_GAME_FUNCTION(820D1230, point_segment_distance_squared);
H3_GAME_FUNCTION(8219D4E0, segments_distance_squared);
H3_GAME_FUNCTION(82517238, actor_can_play_mode);
H3_GAME_FUNCTION(825189B8, segment_closest_approach);
H3_GAME_FUNCTION(82568CC0, actor_can_turn_to_direction);

namespace
{
    using namespace h3::native::objects::call_helpers;
    namespace tls = h3::native::game::tls;  // the list of each thread: where the parts of the game's state are
    using namespace h3::native::vars;
    namespace names = h3::native::names;    // the game's own names for parts, animations and values
    namespace ppc = h3::native::cseries::ppc;
    using h3::native::Call;
    using h3::native::GuestFrame;
    using h3::native::objects::Load16;
    using h3::native::objects::Load32;
    using h3::native::objects::Load8;
    using h3::native::objects::ShiftBit;
    using h3::native::objects::Single;
    using h3::native::objects::TlsSlot;

    using namespace h3::native::cseries::vectors;

    enum : uint32_t { kCampaign = 1, kMultiplayer = 2 };

    // Keeps a value between two others. What is no number becomes the smaller one
    double Clamp(double value, double least, double most)
    {
        if (value > least)
            return value < most ? value : most;
        return least;
    }

    constexpr uint32_t kTenth = 0x82022DBC, kTwo = 0x820242D8, kThree = 0x820242D4;
}

// Works out how fast a creature may drive behind or next to another vehicle that is in its way, so that they don't run into each other. When both
// wait for each other, one of them goes first.
//   In:  r3 creature; r4 its vehicle; r9 in which direction it goes; r10 isn't used; f1 the gap that it keeps; f2 from which distance on it is
//        careful; f3 a speed: this much faster than the other one is slowed down fully; f4 from which distance on it always is
//   Out: f1 = its speed, 1 is the usual one
// (name unconfirmed)
H3_REPLACE_FLOAT(820BB720, vehicle_get_speed_behind_others, {
    constexpr uint32_t kInWay = 2128, kDirection = 2056, kLittle = 0x8202B10C;
    constexpr uint32_t kWalks = 0, kDrives = 1;  // how something moves
    const uint32_t handle = ctx.r3.u32, vehicle = ctx.r4.u32, goes = ctx.r9.u32;
    const double gap = ctx.f1.f64, careful = ctx.f2.f64, faster = ctx.f3.f64, near = ctx.f4.f64;
    GuestFrame frame(ctx, base, 272);
    ppc::FlushModeOff flushModeOff(ctx);
    const double one = Real(kOne), zero = Real(kZero);
    const uint32_t other = Load32(Actor(ctx, handle) + kInWay);
    // Nobody is in its way
    if (other == kNone)
        return one;

    // Where both are, and who moves the other one
    const uint32_t data = Data(ctx, vehicle), otherData = Data(ctx, other), place = frame.Address(56), otherPlace = frame.Address(40);
    const auto Moves = [](uint32_t which) { return int32_t(int8_t(Load8(which + 154))); };
    double size = Real(otherData + 44);
    uint32_t driver = kNone;
    Copy(place, data + 32, 12);
    Copy(otherPlace, otherData + 32, 12);
    if (Moves(data) == kWalks && Moves(otherData) == kWalks)
    {
        // For those on foot the middle of their body is meant
        const auto TakeBodyPlace = [&](uint32_t object, uint32_t to) {
            const uint32_t body = Load32(object + 160);
            if (body == kNone)
                return;
            const uint32_t entry = Element(Load32(kPhysicsBodies), body, 144);
            if (int32_t(Load32(entry + 36)) > 0)
                for (uint32_t axis = 0; axis < 12; axis += 4)
                    StoreFloat(to + axis, Real(Load32(Load32(entry + 32) + 64) + 224 + axis));
        };
        driver = Load32(otherData + 364);
        size = Real(TagData(Load32(otherData)) + 920);
        TakeBodyPlace(data, place);
        TakeBodyPlace(otherData, otherPlace);
    }
    // Two vehicles: their middle counts, and who drives the other one
    else
    {
        if (Moves(data) != kDrives || Moves(otherData) != kDrives)
            return one;
        if (const uint32_t rider = Load32(otherData + 664); rider != kNone)
            driver = Load32(Data(ctx, rider) + 364);
    }

    // How much room is between them? If there is enough it needn't be slower
    const double both = Single(size + gap);
    const double x = Single(Real(place) - Real(otherPlace)), y = Single(Real(place + 4) - Real(otherPlace + 4));
    double between = Single(Single(std::sqrt(Single(y * y + Single(x * x)))) - both);
    if (!(between > zero))
        between = zero;
    if (!(between < careful))
        return one;

    const uint32_t areParallel = frame.Address(0), when = frame.Address(8), otherWhen = frame.Address(4);
    const uint32_t otherWay = frame.Address(16), way = frame.Address(24);
    bool isInWay = true, comesLater = false, comesEarlier = false;
    Store8(areParallel, 1);
    Call(ctx, base, object_get_velocities, vehicle, way, 0u);
    Call(ctx, base, object_get_velocities, other, way, 0u);
    if (driver != kNone)
    {
        // Who comes first to the place where both ways cross?
        Store64(way, Load64(goes));
        Store64(otherWay, Load64(Actor(ctx, driver) + kDirection));
        const auto Normalize = [&](uint32_t direction) {
            Call(ctx, base, vector2d_normalize, direction);
            return ctx.f1.f64 > zero;
        };
        if (Normalize(way) && Normalize(otherWay))
        {
            Call(ctx, base, segment_closest_approach, place, way, otherPlace, otherWay, areParallel, when, otherWhen);
            isInWay = Load8(areParallel) != 0;
            if (isInWay && ctx.f1.f64 > Single(both * Real(kHalf)))
                isInWay = false;
            else if (isInWay)
            {
                comesLater = Single(Real(otherWhen) - Real(when)) > Real(kLittle);
                comesEarlier = Single(Real(when) - Real(otherWhen)) > Real(kLittle);
            }
        }
    }
    if (isInWay && driver != kNone && Load32(Actor(ctx, driver) + kInWay) == vehicle)
    {
        // Each one is in the way of the other: only one of them waits. If nothing else decides it, their rank or their number does
        if (comesLater)
            isInWay = false;
        else if (!comesEarlier)
        {
            const int32_t otherRank = int16_t(Call(ctx, base, actor_get_general_properties_word_6, driver)),
                rank = int16_t(Call(ctx, base, actor_get_general_properties_word_6, handle));
            if (rank > otherRank || (handle & 0xFFFF) < (driver & 0xFFFF))
                isInWay = false;
        }
    }
    double speed = one;
    if (!isInWay)
        return speed;
    // How fast does it come nearer? Both speeds along the way that it goes
    const double goesX = Real(goes), goesY = Real(goes + 4);
    const double own = Single(Real(data + 124) * goesY + Single(goesX * Real(data + 120)));
    const double closing = Single(own - Single(Real(otherData + 124) * goesY + Single(goesX * Real(otherData + 120))));
    // The nearer and the faster, the more it slows down
    if (closing > zero && careful > zero && faster > zero)
    {
        const double part = Clamp(Single(Single(careful - between) / careful), zero, one);
        ctx.f1.f64 = Single(one - part);
        ctx.f2.f64 = Single(closing / faster);
        Call(ctx, base, game_pow);
        speed = Single(ctx.f1.f64);
    }
    // Very near it is slow in any case
    if (!(between < near))
        return speed;
    const double slow = Single(one - Single(Single(near - between) / near));
    if (speed > slow)
        return slow;
    return speed;
})

// How much does a creature that has nothing to do want to look at something? At those that are near, that move, and that belong to it more; at
// players most, and most of all at the one that it follows.
//   In:  r3 creature; r4 passed on; r5 the object
//   Out: f1 = 0 (not at all) to 1
// (name unconfirmed)
H3_REPLACE_FLOAT(820BCBD8, actor_get_interest_in_object, {
    constexpr uint32_t kVehicle = 0x0002, kProjectile = 0x0020, kScenery = 0x0400, kCreatures = 0x1003;  // kinds, one bit each
    constexpr uint32_t kViewSize = 44, kViewCount = 4;
    constexpr uint32_t kDriven = 0x82022DB8, kCreature = 0x82022514, kThing = 0x82022518;  // 0.4, 0.6 and 0.3
    constexpr uint32_t kFour = 0x8202A1A4, kThird = 0x820008D8, kNineTenths = 0x820265BC, kByDistance = 0x820008DC, kMost = 0x827C5490;
    const uint32_t handle = ctx.r3.u32, look = ctx.r4.u32, object = ctx.r5.u32, actor = Actor(ctx, handle);
    GuestFrame frame(ctx, base, 144);
    ppc::FlushModeOff flushModeOff(ctx);
    const double zero = Real(kZero), one = Real(kOne), two = Real(kTwo), three = Real(kThree);
    const uint32_t entry = ObjectEntry(ctx, object), data = Load32(entry + 12), type = Load8(entry + 3), kind = ShiftBit(type);
    // Not at the vehicle in which it sits itself, and not at every projectile
    if (const uint32_t vehicle = Load32(actor + 904); vehicle != kNone && vehicle == object)
        return zero;
    if ((kind & kProjectile) != 0 && (Load8(data + 187) & 2) == 0)
        return zero;
    const uint32_t way = frame.Address(0);
    for (uint32_t axis = 0; axis < 12; axis += 4)
        StoreFloat(way + axis, Single(Real(data + 84 + axis) - Real(actor + 856 + axis)));
    // Give the direction a length of 1
    Call(ctx, base, vector3d_normalize, way);
    const double distance = ctx.f1.f64;
    // Could it turn its head there?
    if (type != 0 && !True(Call(ctx, base, actor_can_turn_to_direction, handle, look, 0u, way)))
        return zero;

    double byKind = zero, followed = zero, friendly = zero;
    if ((kind & kCreatures) == 0)
    {
        if ((kind & (kProjectile | kScenery)) != 0)
            byKind = Real(kThing);
    }
    else
    {
        if (Real(data + 248) == zero && Real(data + 252) == zero)
            return zero;  // it is dead
        // In a vehicle the driver counts
        uint32_t who = data;
        if ((kind & kVehicle) != 0)
        {
            const uint32_t driver = Load32(data + 664);
            if (driver == kNone)
                return zero;
            who = Data(ctx, driver);
        }
        int32_t view = -1;
        // A creature of the AI, or a player? And is it the player whom it follows now?
        if (Load32(who + 364) == kNone)
        {
            if (const uint32_t player = Load32(who + 380); player != kNone)
            {
                byKind = one;
                for (uint32_t i = 0; i < kViewCount && view == -1; ++i)
                {
                    if (Load32(TlsSlot(ctx, tls::kAiPlayerStates) + i * kViewSize) == player)
                        view = int32_t(i);
                }
            }
        }
        else
            byKind = (kind & kVehicle) != 0 ? Real(kDriven) : Real(kCreature);
        if (view != -1 && Load8(actor + 1410) != 0 && Short(actor + 1414) == view)
            followed = one;
        if (!True(Call(ctx, base, teams_are_enemies, uint32_t(Short(actor + 32)), Load32(data + 376))))
            friendly = one;
    }

    // Four things together: how near it is, how fast, whose side it is on, and what it is
    const Vector moves = ReadVector(data + 120);
    double speed = Single(std::sqrt(Single(moves.z * moves.z + Single(moves.x * moves.x + Single(moves.y * moves.y)))));
    if (speed > three)
        speed = three;
    const double tenth = Real(kTenth);
    const double byMoving = Single(Single(Single(speed * Real(kThird)) * Real(kNineTenths) + tenth) * three);
    double near = Single(Real(kFour) - distance);
    if (!(near > zero))
        near = zero;
    const double byDistance = Single(near * Real(kByDistance) + tenth);
    const double sum = Single(Single(Single(byDistance * two + Single(followed * two)) + friendly) + byMoving);
    return Single(Single(sum + Single(byKind * three)) / Real(kMost));
})

// Does a creature have to get out of the way of a danger that it has noticed (a grenade, a thing that falls, a fast vehicle)?
//   In:  r3 creature; r5 to r8 where to put four answers, one byte each, or 0: r5 its goal is in danger, r6 it is in danger itself, r7 its way is,
//        r8 it has to hurry; r9 where to put in how many seconds the danger comes, or 0; r4 isn't used; f1 how much farther it stays away
//   Out: r3 (bool) there is a danger at all
// (name unconfirmed)
H3_REPLACE_INT(820C2288, actor_test_danger, {
    // About the danger {+1220 kind, +1222 .., +1227 (bool) over, +1236 prop, +1240 how far it reaches, +1244 place, +1256 how it moves, +1268 where
    // it will be, .., +1284 distance, squared, +1288 how far it was noticed, .., +1304 ticks that it has existed}
    enum : int32_t { kThrown = 1, kFalls = 2, kExplodes = 3, kDrives = 4 };  // kinds; names unconfirmed
    constexpr uint32_t kPropSize = 60, kThreeQuarters = 0x82022B14, kOneAndHalf = 0x82026484, kReactsAfter = 0x82000960;
    const uint32_t handle = ctx.r3.u32, goalOut = ctx.r5.u32, selfOut = ctx.r6.u32, wayOut = ctx.r7.u32, hurryOut = ctx.r8.u32, timeOut = ctx.r9.u32;
    const double farther = ctx.f1.f64;
    const uint32_t actor = Actor(ctx, handle);
    GuestFrame frame(ctx, base, 192);
    ppc::FlushModeOff flushModeOff(ctx);
    const double zero = Real(kZero), one = Real(kOne);
    const int32_t kind = Short(actor + 1220);
    // Writes the four answers for whoever wants them
    const auto Answer = [&](bool isThere, bool goal, bool self, bool way, bool hurry) {
        const auto Put = [](uint32_t out, bool value) {
            if (out != 0)
                Store8(out, value ? 1 : 0);
        };
        Put(goalOut, goal);
        Put(selfOut, self);
        Put(wayOut, way);
        Put(hurryOut, hurry);
        return isThere ? 1u : 0u;
    };
    // Is the danger still there, has the creature noticed it, and can it do something?
    const auto IsThere = [&] {
        if (kind == 0)
            return false;
        const uint32_t prop = Load32(actor + 1236);
        if (prop != kNone && int8_t(Load8(TlsElement(ctx, kProps, prop, kPropSize) + 28)) < 1)
            return false;
        const double noticed = Single(Real(actor + 1288) + Real(kThree));
        if (Load8(actor + 1227) != 0 || Real(actor + 1284) > Single(noticed * noticed))
            return false;
        if (Load32(actor + 904) == kNone && True(Call(ctx, base, actor_unit_is_busy, handle)))
            return false;
        return Load32(actor + 20) != kNone && Load8(actor + 834) == 0;
    };
    if (!IsThere())
        return Answer(false, false, false, false, false);

    // It is no danger when it moves away
    const uint32_t place = actor + 1244, body = actor + 856, way = frame.Address(0);
    const Vector moves = ReadVector(actor + 1256);
    const auto MovesAway = [&] {
        const uint32_t prop = Load32(actor + 1236);
        const double speed = Single(std::sqrt(Single(moves.z * moves.z + Single(moves.x * moves.x + Single(moves.y * moves.y)))));
        if (prop != kNone && kind == kExplodes && (Load8(TlsElement(ctx, kProps, prop, kPropSize) + 31) & 4) != 0)
            return true;
        if (!(speed > Real(kTenth)))
            return false;
        for (uint32_t axis = 0; axis < 12; axis += 4)
            StoreFloat(way + axis, Single(Real(place + axis) - Real(body + axis)));
        // Give the direction a length of 1
        Call(ctx, base, vector3d_normalize, way);
        const Vector to = ReadVector(way);
        return Single(moves.x * to.x + Single(moves.z * to.z + Single(moves.y * to.y))) > Real(kTenth);
    };
    if (MovesAway())
        return Answer(true, false, false, false, false);

    // Is the creature, its goal, or its way too near to where it moves in the next one and a half seconds?
    const double reach = Real(actor + 1240), later = Real(kOneAndHalf);
    double needed = Single(reach + farther);
    if (Load16(actor + 1222) == 1 && kind == kDrives)
        needed = Single(needed * Real(kThreeQuarters));
    const double neededSquared = Single(needed * needed);
    for (uint32_t axis = 0; axis < 12; axis += 4)
        StoreFloat(way + axis, Single(Single(Real(actor + 1256 + axis) * later + Real(place + axis)) - Real(place + axis)));
    const auto IsTooNear = [&](uint32_t point) {
        Call(ctx, base, point_segment_distance_squared, point, place, way);
        return ctx.f1.f64 < neededSquared;
    };
    const bool self = IsTooNear(body);
    bool goal = self, onWay = false;
    if (Load8(actor + 1836) != 0 && (goalOut != 0 || wayOut != 0))
    {
        const uint32_t point = frame.Address(16);
        Call(ctx, base, ai_point_get_world_position, actor + 1856, point);
        goal = IsTooNear(point);
        if (wayOut != 0 && (Load32(actor + 1720) & 1) != 0 && !self && !goal)
        {
            // The next three units of its way
            for (uint32_t axis = 0; axis < 12; axis += 4)
                StoreFloat(point + axis, Single(Real(actor + 2056 + axis) * Real(kThree)));
            Call(ctx, base, segments_distance_squared, body, point, place, way);
            onWay = ctx.f1.f64 < neededSquared;
        }
    }
    if (!self || (hurryOut == 0 && timeOut == 0))
        return Answer(true, goal, self, onWay, false);

    // When does it come so near that it reaches the creature? (Where a ball meets a point that moves.)
    const Vector at = ReadVector(place), from = ReadVector(body), then = ReadVector(actor + 1268);
    const Vector to = {Single(at.x - from.x), Single(at.y - from.y), Single(at.z - from.z)};
    const Vector goes = {Single(then.x - at.x), Single(then.y - at.y), Single(then.z - at.z)};
    const double most = Real(kLargest);
    const double outside = Single(-(reach * reach - Single(to.x * to.x + Single(to.z * to.z + Single(to.y * to.y)))));
    const auto TimeUntilThere = [&] {
        if (outside < zero)
            return Single(zero * later);
        const double nearer = Single(to.x * goes.x + Single(goes.z * to.z + Single(goes.y * to.y)));
        if (!(nearer < zero))
            return most;
        const double speed = Single(goes.x * goes.x + Single(goes.z * goes.z + Single(goes.y * goes.y)));
        const double root = Single(nearer * nearer - Single(speed * outside));
        if (!(root > zero))
            return most;
        const double time = Single(Single(-nearer - Single(std::sqrt(root))) / speed);
        return time < most ? Single(time * later) : time;
    };
    const double time = TimeUntilThere();
    if (timeOut != 0)
        StoreFloat(timeOut, time);

    // It has to hurry when it is there, or nearly; but it takes some time until it does so
    const auto ExistsShorterThan = [&](double seconds) {
        const int32_t ticks = Short(actor + 1304);
        return ticks != -1 && Single(Real(TlsSlot(ctx, kGameTime) + 8) * Single(double(ticks))) < seconds;
    };
    bool hurry = false;
    switch (Short(actor + 1220))
    {
    case kThrown:
        hurry = !(time > zero) && ExistsShorterThan(one);
        break;
    case kFalls:
        hurry = !(time > one);
        break;
    case kExplodes:
        hurry = !(time > zero) && ExistsShorterThan(Real(kReactsAfter));
        break;
    case kDrives:
        hurry = time < one && Load16(actor + 1222) == 0;
        break;
    default:
        break;
    }
    return Answer(true, goal, self, onWay, hurry);
})

// Chooses in which mode an actor's body moves: each mode is a set of movements in the body's animations (asleep, patrol, combat, berserk, ..).
//   In:  r3 actor
//   Out: r3 = the mode, one of the names in types/string_names.h
// (name unconfirmed)
H3_REPLACE_INT(820C78E0, actor_get_stance, {
    constexpr uint32_t kProtected = 140;  // the game's own name for it
    const uint32_t handle = ctx.r3.u32, actor = Actor(ctx, handle);
    GuestFrame frame(ctx, base, 48);
    // Running away. In the campaign only the friends of the players have movements for it, and those that are marked
    const auto WhenFleeing = [&]() -> uint32_t {
        if ((Load32(actor + 1720) & 1) != 0)
            return names::kFlee;
        if (Load32(TlsSlot(ctx, kGame) + 16) != kCampaign)
            return names::kCombat;
        const int32_t side = Short(actor + 32);
        if (side == 1 || !True(Call(ctx, base, teams_are_enemies, uint32_t(side), 1u)))
            return names::kFlee;
        return names::kCombat;
    };
    if (const uint32_t wanted = Load32(actor + 1572); wanted != kNone)  // a script has chosen one
    {
        if (wanted == names::kAsleep)
            Store8(actor + 838, 0);
        return wanted == names::kFlee ? WhenFleeing() : wanted;
    }
    // Two marks: it burns, or it runs away
    if (Load8(actor + 1566) != 0)
        return names::kFlaming;
    if (Load8(actor + 1565) != 0)
        return WhenFleeing();
    // It has gone berserk, if there are movements for that
    if (Load8(actor + 834) != 0
        && (Load32(actor + 2596) == names::kBerserk || True(Call(ctx, base, actor_can_play_mode, handle, uint32_t(names::kBerserk)))))
        return names::kBerserk;
    // Else it depends on how much it knows of its enemies: from "nothing" to "in a fight"
    const int32_t mood = Short(actor + 768);
    if (mood == 5)
        return WhenFleeing();
    if (mood != 1 && mood != 3 && mood != 4)
        return names::kCombat;
    if (mood != 4 && Load8(actor + 828) != 0)
        return names::kPatrol;
    if (Short(actor + 1150) > 0)
        return kProtected;
    return Load8(actor + 1148) != 0 ? names::kArmored : names::kCombat;
})

// Do two straight ways come nearer to each other than a distance?
//   In:  r3 where the first one begins; r4 the way to its end; r5 and r6 the same of the second one; f1 the distance
//   Out: r3 (bool)
// (name unconfirmed)
H3_REPLACE_INT(820C8AD8, segments_come_near, {
    const uint32_t firstStart = ctx.r3.u32, firstWay = ctx.r4.u32, secondStart = ctx.r5.u32, secondWay = ctx.r6.u32;
    const double distance = ctx.f1.f64;
    GuestFrame frame(ctx, base, 144);
    ppc::FlushModeOff flushModeOff(ctx);
    const double zero = Real(kZero), one = Real(kOne), tiny = Real(kAlmostNothing), half = Real(kHalf);
    const Vector a = ReadVector(firstWay), b = ReadVector(secondWay), startA = ReadVector(firstStart), startB = ReadVector(secondStart);
    const Vector d = {Single(startB.x - startA.x), Single(startB.y - startA.y), Single(startB.z - startA.z)};

    // The direction that is upright on both
    double cy = Single(b.x * a.z - Single(a.x * b.z)), cx = Single(b.z * a.y - Single(b.y * a.z)), cz = Single(a.x * b.y - Single(b.x * a.y));
    const double square = Single(cx * cx + Single(cz * cz + Single(cy * cy)));
    double partA, partB;  // where on each way they are nearest, 0 to 1
    if (std::fabs(square) < tiny)
    {
        // Both go in the same direction. The middle of the part where they are next to each other counts
        const double squareA = Single(a.x * a.x + Single(a.y * a.y + Single(a.z * a.z)));
        const double together = Single(a.x * b.x + Single(a.z * b.z + Single(a.y * b.y)));
        const double squareB = Single(b.z * b.z + Single(b.x * b.x + Single(b.y * b.y)));
        const auto MiddleOf = [&](double from, double to) { return Single(Single(Clamp(to, zero, one) + Clamp(from, zero, one)) * half); };
        partA = zero;
        partB = zero;
        if (squareA > tiny)
        {
            const double scale = Single(one / squareA);
            const double from = Single(Single(a.x * d.x + Single(a.z * d.z + Single(a.y * d.y))) * scale);
            partA = MiddleOf(from, Single(scale * together + from));
        }
        if (squareB > tiny)
        {
            const double scale = Single(one / squareB);
            const double from = -Single(Single(b.x * d.x + Single(b.z * d.z + Single(b.y * d.y))) * scale);
            partB = MiddleOf(from, Single(scale * together + from));
        }
    }
    else
    {
        const double scale = Single(one / square);
        cy = Single(cy * scale);
        cz = Single(cz * scale);
        cx = Single(cx * scale);
        const Vector withB = {Single(b.z * d.y - Single(b.y * d.z)), Single(b.x * d.z - Single(b.z * d.x)), Single(b.y * d.x - Single(b.x * d.y))};
        const Vector withA = {Single(a.z * d.y - Single(a.y * d.z)), Single(a.x * d.z - Single(a.z * d.x)), Single(a.y * d.x - Single(a.x * d.y))};
        partA = Single(withB.x * cx + Single(withB.z * cz + Single(withB.y * cy)));
        partB = Single(withA.x * cx + Single(withA.z * cz + Single(withA.y * cy)));
        // Are these places on the ways at all, or before the begin or behind the end?
        const bool isOutsideA = partA < zero || partA > one, isOutsideB = partB < zero || partB > one;
        if (isOutsideA || isOutsideB)
        {
            // Outside of one way its nearer end counts: how near is that to the other way?
            const uint32_t endA = frame.Address(0), endB = frame.Address(16);
            if (isOutsideA)
            {
                const double end = partA < zero ? zero : one;
                WriteVector(endA, {Single(a.x * end + startA.x), Single(a.y * end + startA.y), Single(a.z * end + startA.z)});
            }
            if (isOutsideB)
            {
                const double end = partB < zero ? zero : one;
                WriteVector(endB, {Single(b.x * end + startB.x), Single(b.y * end + startB.y), Single(end * b.z + startB.z)});
            }
            const auto IsNear = [&](uint32_t start, uint32_t way, uint32_t point) {
                ctx.f1.f64 = distance;
                return True(Call(ctx, base, ray_intersects_sphere, start, way, point));
            };
            if (isOutsideA && IsNear(secondStart, secondWay, endA))
                return 1;
            return isOutsideB && IsNear(firstStart, firstWay, endB) ? 1 : 0;
        }
    }
    // Now compare the distance between the two nearest places (squared, so that no root is needed)
    const double x = Single(Single(b.x * partB + startB.x) - Single(a.x * partA + startA.x));
    const double y = Single(Single(b.y * partB + startB.y) - Single(a.y * partA + startA.y));
    const double z = Single(Single(partB * b.z + startB.z) - Single(a.z * partA + startA.z));
    return Single(x * x + Single(z * z + Single(y * y))) > Single(distance * distance) ? 0 : 1;
})
