// Flocks of small animals (birds, fish and the like) that belong to a level, and what makes a place to stand dangerous for an AI character.
//
// They call other functions of the game or change its memory, in the same order as the original.
// H3Native/README.md explains how to read these functions; names are guesses.

#include "game/game_state_layout.h"
#include "objects/call_helpers.h"
#include "replace.h"
#include "types/variables_levels.h"
#include "types/variables_objects.h"

#include <cmath>
#include <cstdint>

H3_GAME_FUNCTION(82081358, math_sine);  // sin
H3_GAME_FUNCTION(82081428, math_cosine);  // cosine
H3_GAME_FUNCTION(8209A080, object_get_origin);
H3_GAME_FUNCTION(8209AED0, vector3d_up_perpendicular);
H3_GAME_FUNCTION(8209B278, vector3d_rotate_about_axis);
H3_GAME_FUNCTION(8209B308, vector3d_normalize);
H3_GAME_FUNCTION(8209CB80, object_get_velocities);
H3_GAME_FUNCTION(8209D600, collision_test_vector);
H3_GAME_FUNCTION(820A1B48, object_get_orientation);
H3_GAME_FUNCTION(820C4370, tick_part_of_second);
H3_GAME_FUNCTION(820D1230, point_segment_distance_squared);
H3_GAME_FUNCTION(820D35E0, swarm_creature_iterator_next);
H3_GAME_FUNCTION(820D3650, movement_order_initialize);
H3_GAME_FUNCTION(820D36E0, shake_offset_update);
H3_GAME_FUNCTION(820D3998, box_push_away);
H3_GAME_FUNCTION(820D3CE0, object_set_flag_364);
H3_GAME_FUNCTION(820E2C20, object_wake);
H3_GAME_FUNCTION(820FC560, object_delete);
H3_GAME_FUNCTION(8211D998, actor_recently_used_point);
H3_GAME_FUNCTION(8219D4E0, segments_distance_squared);
H3_GAME_FUNCTION(82318A80, object_move_and_tell);
H3_GAME_FUNCTION(82318B88, object_set_scale);
H3_GAME_FUNCTION(82318F30, object_description_begin);
H3_GAME_FUNCTION(823195B0, object_new);
H3_GAME_FUNCTION(8255AFE8, behavior_order_state_initialize);
H3_GAME_FUNCTION(8255B280, choice_pick_by_chance);
H3_GAME_FUNCTION(8255CA40, flock_member_avoid_others);
H3_GAME_FUNCTION(8258E090, memory_copy);  // memcpy

namespace
{
    using namespace h3::native;
    namespace tls = h3::native::game::tls;  // the list of each thread: where the parts of the game's state are
    using namespace h3::native::objects::call_helpers;
    using namespace h3::native::vars;
    using objects::Load16;
    using objects::Load32;
    using objects::Load8;
    using objects::ShiftBit;
    using objects::Single;
    using objects::TlsSlot;
    namespace ppc = cseries::ppc;

    constexpr uint32_t kFlockSize = 76, kFlockDefinitionSize = 72, kSourceSize = 36;
    constexpr uint32_t kTwo = 0x820242D8, kThree = 0x820242D4, kFour = 0x8202A1A4, kFive = 0x82024264, kTen = 0x82022850;
    constexpr uint32_t kMinusOne = 0x82032938, kQuarter = 0x82033BC0;

    // The part of an object that makes it a member of a flock, or 0. The game doesn't check whether +374, where the part begins, is 0
    uint32_t MemberPart(uint32_t objectData)
    {
        return Load32(objectData + 368) == 1 ? objectData + uint32_t(Short(objectData + 374)) : 0;
    }
    // Do members of this kind move up and down too?
    bool MovesFreely(uint32_t tag) { return (Load32(TagData(tag) + 272) >> 4 & 1) != 0; }

    // The square of a vector's length. The game adds the parts in this order
    double SquareSum(double x, double y, double z) { return Single(x * x + Single(z * z + Single(y * y))); }
    double Length(double x, double y, double z) { return Single(std::sqrt(SquareSum(x, y, z))); }
    double DistanceTo(uint32_t from, uint32_t to)
    {
        const double x = Single(Real(from) - Real(to)), y = Single(Real(from + 4) - Real(to + 4));
        return Length(x, y, Single(Real(from + 8) - Real(to + 8)));
    }
    // How much of one vector goes along another
    double Along(uint32_t vector, uint32_t direction)
    {
        const double y = Single(Real(vector + 4) * Real(direction + 4));
        const double z = Single(Real(vector + 8) * Real(direction + 8) + y);
        return Single(Real(vector) * Real(direction) + z);
    }
    void AddScaled(uint32_t to, uint32_t vector, double scale)
    {
        for (uint32_t i = 0; i < 12; i += 4)
            StoreFloat(to + i, Single(Real(vector + i) * scale + Real(to + i)));
    }
    void SetDifference(uint32_t to, uint32_t a, uint32_t b)
    {
        for (uint32_t i = 0; i < 12; i += 4)
            StoreFloat(to + i, Single(Real(a + i) - Real(b + i)));
    }
    // Makes a vector one long, and returns how long it was
    double Normalize(PPCContext& ctx, uint8_t* base, uint32_t vector)
    {
        Call(ctx, base, vector3d_normalize, vector);
        return ctx.f1.f64;
    }
    int32_t TicksOf(const PPCContext& ctx, double seconds)
    {
        const double perSecond = Single(double(Short(TlsSlot(ctx, kGameTime) + 4)));
        return int32_t(ppc::Fctiwz(Single(perSecond * seconds + Real(kHalf))));
    }
}

// Lets a new member of a flock appear at one of the places from which it comes.
//   In:  r3 flock {+2 which definition, +4 properties, +8 first member, +12 how many, +26 places that were used, one bit each}; r4 which
//        place, or -1 to choose one by chance
//   Out: r3 = the new object, or -1
// (name unconfirmed)
H3_REPLACE_INT(8255B5E0, flock_new_member, {
    constexpr uint32_t kIsOnGround = 1 << 0;    // of a place {+4 where, +16 where it looks, +24 how far around that}
    constexpr uint32_t kFullCircle = 0x820249C8, kForward = 0x8203AACC, kUp = 0x8203AAE4;
    const uint32_t id = ctx.r3.u32, flock = TlsElement(ctx, tls::kFlocks, id, kFlockSize), seed = TlsSlot(ctx, kRandomSeed);
    uint32_t which = ctx.r4.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 672);
    const uint32_t scenario = Load32(kScenario);
    // What the level says about this flock, and which animal that is
    const int32_t kind = Short(flock + 2);
    if (kind < 0 || kind >= int32_t(Load32(scenario + 1548)))
        return kNone;
    const uint32_t definition = Load32(scenario + 1552) + uint32_t(kind) * kFlockDefinitionSize;
    Store16(frame.Address(372), 0);
    Store8(frame.Address(379), 0);
    const int32_t animal = Short(definition + 64);
    if (animal < 0 || animal >= int32_t(Load32(scenario + 1588)))
        return kNone;
    // Which place?
    if (int16_t(which) == -1)
        which = Call(ctx, base, choice_pick_by_chance, flock, definition);
    const int32_t source = int16_t(which);
    if (source < 0 || source >= int32_t(Load32(definition + 16)))
        return kNone;
    const uint32_t tag = Load32(Load32(scenario + 1592) + uint32_t(animal) * 48 + 12);
    if (tag == kNone)
        return kNone;
    const uint32_t place = Load32(definition + 20) + uint32_t(source) * kSourceSize;
    const bool isOnGround = MovesFreely(tag) || (Load32(place) & kIsOnGround) != 0;

    // Describe the new object
    const uint32_t description = frame.Address(32), size = description + 88, position = description + 28, forward = description + 40;
    Call(ctx, base, object_description_begin, description, tag, kNone, 0u);
    Store16(description + 308, 1);
    Store16(description + 310, 68);
    Store16(description + 312, 2);
    // How big, by chance between two sizes
    const double least = Real(definition + 48), most = Real(definition + 52);
    if (least > Real(kZero) && most > Real(kZero))
        StoreFloat(size, Single(NextRandomUnit(seed) * Single(most - least) + least));
    // Somewhere around the place
    const auto Near = [&](uint32_t axis) {
        const double radius = Real(place + 24), range = Single(radius - -radius);
        return Single(Single(NextRandomUnit(seed) * range + -radius) + Real(place + 4 + axis));
    };
    StoreFloat(position, Near(0));
    StoreFloat(position + 4, Near(4));
    if (isOnGround)
    {
        // Look down for the ground
        const uint32_t way = frame.Address(8), hit = frame.Address(432);
        Store16(hit + 32, 0xFFFF);
        StoreFloat(position + 8, Single(Real(place + 24) + Real(place + 12)));
        const double height = Single(Real(place + 24) * Real(kTwo));
        StoreFloat(way, Single(height * Real(kZero)));
        StoreFloat(way + 4, Single(height * Real(kZero)));
        StoreFloat(way + 8, Single(height * Real(kMinusOne)));
        if (True(Call(ctx, base, collision_test_vector, Whole{ Load64(kLineTestFlight) }, 0u, position, way, kNone, kNone, kNone, hit)))
            Copy(position, hit + 8, 12);
        else
            StoreFloat(position + 8, Real(place + 12));
    }
    else
        StoreFloat(position + 8, Near(8));
    // It looks where the place says, or anywhere
    double angle = Real(place + 16);
    if (angle == Real(kZero))
        angle = Single(NextRandomUnit(seed) * Real(kFullCircle));
    Copy(forward, kForward, 12);
    ctx.f1.f64 = angle;
    Call(ctx, base, math_cosine);
    const double cosine = Single(ctx.f1.f64);
    ctx.f1.f64 = angle;
    Call(ctx, base, math_sine);
    ctx.f1.f64 = Single(ctx.f1.f64);
    ctx.f2.f64 = cosine;
    Call(ctx, base, vector3d_rotate_about_axis, forward, kUp);

    const uint32_t object = Call(ctx, base, object_new, description);
    if (object == kNone)
        return kNone;
    const uint32_t member = MemberPart(Data(ctx, object));
    // It isn't something that can belong to a flock
    if (member == 0)
    {
        Call(ctx, base, object_delete, object);
        return kNone;
    }
    ctx.f1.f64 = Real(size);
    Call(ctx, base, behavior_order_state_initialize, id, member, which);
    // Put it at the beginning of the list
    const uint32_t flockNow = TlsElement(ctx, tls::kFlocks, id, kFlockSize);
    if (const uint32_t part = MemberPart(Data(ctx, object)); part != 0)
    {
        const uint32_t first = Load32(flockNow + 8);
        Store32(part, id);
        Store32(part + 4, first);
        Store32(flockNow + 8, object);
        Store16(flockNow + 12, Load16(flockNow + 12) + 1);
    }
    Store16(flock + 26, ShiftBit(uint32_t(source)) | Load16(flock + 26));
    return object;
})

// Decides where a member of a flock moves next: with the others, not too near to them, away from walls and what it fears, to its prey, and
// to the place where the flock disappears. Each of these pulls until the pulls are three together.
//   In:  r3 flock; r4 the member's object
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(8255CD08, flock_member_choose_way, {
    // A member {+8 has arrived, +9 moves, +11 rests, +14 from where it came, +16 where it goes, +18 ticks to rest, +24 size, +32 prey,
    // +38 ticks near that, +40 how it sways, +44 and +56 where it swayed}
    // The properties {+0 keeps its direction, +4 .. down, +8 pull of the end, +12 and +16 slow and fast, +20 pull that it needs to move,
    // +32 pull of the prey, +36 how near, +40 for how long, +44 how likely it hits, +48 .. sways, +60 how far it sees others, +64 at which
    // angle, +68 and +72 keeps away, +76 goes where they go, +80 stays with them, +84 and +88 from which distances on}
    constexpr uint32_t kOrderSize = 48, kNearPrey = 1 << 5, kIsHit = 1 << 6, kResting = 478;
    constexpr uint32_t kHundredth = 0x820334A8, kAlmostOne = 0x82000910, kLeastSize = 0x820226B4, kThousandth = 0x8203AA78;
    constexpr uint32_t kFifth = 0x8203385C, kStraightAhead = 0x82000904, kSeventyPercent = 0x820226CC;  // 0.2, 0.96, 0.7
    constexpr uint32_t kPartOfDistance = 0x8273C0B0;
    const uint32_t id = ctx.r3.u32, object = ctx.r4.u32, flock = TlsElement(ctx, tls::kFlocks, id, kFlockSize), self = Data(ctx, object);
    const uint32_t definition = Load32(Load32(kScenario) + 1552) + uint32_t(Short(flock + 2)) * kFlockDefinitionSize;
    const uint32_t properties = TagData(Load32(flock + 4)), member = MemberPart(self);
    if (member == 0 || Load32(self + 16) != kNone)
        return id;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 560);
    const uint32_t way = frame.Address(16), vector = frame.Address(32), mustStop = frame.Address(44), wallPull = frame.Address(48);
    const uint32_t middle = frame.Address(56), other = frame.Address(72), origin = frame.Address(96), alike = frame.Address(112);
    const uint32_t apart = frame.Address(128), speeds = frame.Address(144), fearPull = frame.Address(156), leastSpeed = frame.Address(164);
    const uint32_t toOther = frame.Address(168), nearestAt = frame.Address(184), order = frame.Address(208);
    const double zero = Real(kZero), one = Real(kOne), three = Real(kThree);
    const auto Property = [&](uint32_t offset) { return Real(properties + offset); };
    const auto IsResting = [&] { return Load8(member + 11) != 0; };
    double nearest = Real(kLargest), pull = zero;
    StoreFloat(wallPull, zero);
    StoreFloat(fearPull, zero);
    Call(ctx, base, movement_order_initialize, order);
    Call(ctx, base, object_get_origin, object, origin);
    const uint32_t isFlat = MovesFreely(Load32(self)) ? 0 : 1;
    Copy(speeds, kZeroVector, 12);

    // It grows where it appears, and shrinks where it disappears
    double size = one;
    const auto Shrink = [&](double range, uint32_t whichAt, uint32_t list, uint32_t entrySize, uint32_t offset) {
        const int32_t which = Short(whichAt);
        if (!(range > Real(kHundredth)) || which < 0 || which >= int32_t(Load32(list)))
            return;
        const double distance = DistanceTo(origin, Load32(list + 4) + uint32_t(which) * entrySize + offset);
        if (distance < range && Single(distance / range) < size)
            size = Single(distance / range);
    };
    Shrink(Real(definition + 56), member + 14, definition + 16, kSourceSize, 4);
    Shrink(Real(definition + 60), member + 16, definition + 28, 16, 0);
    if (size < Real(kAlmostOne))
    {
        if (!(size > Real(kLeastSize)))
            size = Real(kLeastSize);
        ctx.f1.f64 = Single(Real(member + 24) * size);
        ctx.f2.f64 = zero;
        Call(ctx, base, object_set_scale, object, ctx.r4.u32, ctx.r5.u32, 0u);
    }

    const double slow = Property(12), sight = Property(60), halfSight = Single(sight * Real(kHalf));
    for (uint32_t i = 0; i < 12; i += 4)
        StoreFloat(way + i, Single(Real(self + 96 + i) * Property(0)));
    for (const uint32_t sum : { middle, alike, apart })
        Copy(sum, kZeroVector, 12);
    StoreFloat(leastSpeed, zero);
    StoreFloat(speeds + 4, zero);
    StoreFloat(speeds + 8, zero);

    // The others that it sees
    double alikePull = zero, apartPull = zero;
    int32_t others = 0;
    const auto NoteOther = [&](uint32_t data) {
        Call(ctx, base, object_get_origin, Load32(vector + 4), other);
        SetDifference(toOther, other, origin);
        const double distance = Normalize(ctx, base, toOther);
        if (!IsResting())
        {
            const double ahead = Along(toOther, self + 96);
            ctx.f1.f64 = Property(64);
            Call(ctx, base, math_cosine);
            if (!(ahead > Single(ctx.f1.f64)))
                return;
        }
        if (distance < sight && distance > zero)
        {
            const double square = Single(distance * distance), weight = Single(Property(76) / square);
            const double tooNear = Single(Property(72) * Property(72));
            alikePull = Single(weight + alikePull);
            AddScaled(alike, data + 96, weight);
            if (square < tooNear)
            {
                const double strength = Single(Property(68) * ClampToUnit(Single(one - Single(square / tooNear))));
                apartPull = Single(strength + apartPull);
                AddScaled(apart, toOther, -strength);
            }
            ++others;
            for (uint32_t i = 0; i < 12; i += 4)
                StoreFloat(middle + i, Single(Real(middle + i) + Real(other + i)));
        }
        if (distance < nearest)
        {
            nearest = distance;
            Copy(nearestAt, other, 12);
        }
    };
    if (sight > zero)
    {
        Store32(vector, Load32(TlsElement(ctx, tls::kFlocks, id, kFlockSize) + 8));
        Store32(vector + 4, kNone);
        while (const uint32_t data = Call(ctx, base, swarm_creature_iterator_next, vector))
            if (data != self && Load8((Load32(data + 368) == 1 ? data + uint32_t(Short(data + 374)) : 0) + 11) == 0)
                NoteOther(data);
    }

    // It sways a little
    if (!IsResting())
    {
        ctx.f1.f64 = Property(48);
        ctx.f2.f64 = Property(52);
        ctx.f3.f64 = Property(56);
        Call(ctx, base, shake_offset_update, member + 40, ctx.r4.u32, ctx.r5.u32, ctx.r6.u32, isFlat, vector);
        if (isFlat == 0)
            AddScaled(way, vector, 1.0);
        else if (double strength = Normalize(ctx, base, vector); strength > zero)
        {
            if (strength > three)
                strength = three;
            Normalize(ctx, base, vector);
            AddScaled(way, vector, strength);
            pull = strength;
        }
    }

    // Something pushes it into the direction that is in "other"
    const auto Push = [&](double strength) {
        AddScaled(way, other, strength);
        pull = Single(strength + pull);
    };
    // It doesn't sway against that
    const auto StopSwaying = [&] {
        for (const uint32_t sway : { member + 44, member + 56 })
            if (Along(sway, other) < zero)
                Copy(sway, kZeroVector, 12);
    };
    if (!IsResting())
    {
        // The borders of the area that belongs to the flock
        Store8(mustStop, 0);
        Call(ctx, base, box_push_away, definition, origin, wallPull, other, isFlat, mustStop);
        const double strength = Real(wallPull);
        Push(strength);
        if (Load8(mustStop) != 0)
            Call(ctx, base, object_move_and_tell, object, origin, 0u, 0u, 0u, 0u);
        if (strength > zero)
            StopSwaying();
        else if (isFlat == 0)
            StoreFloat(way + 8, Single(ppc::Fnmsub(Real(self + 104), Property(4), Real(way + 8))));
    }
    // What it fears
    Store32(frame.Address(4), leastSpeed);
    Call(ctx, base, flock_member_avoid_others, flock, definition, properties, member, origin, fearPull, other);
    if (Real(fearPull) > zero)
    {
        Push(Real(fearPull));
        StopSwaying();
    }

    // Lets something pull, but all together not more than three
    const auto Pull = [&](uint32_t direction, double strength) {
        if (Single(strength + pull) > three)
            strength = Single(three - pull);
        Normalize(ctx, base, direction);
        AddScaled(way, direction, strength);
        pull = Single(strength + pull);
    };
    if (others > 0 && !IsResting() && pull < three)
        Pull(apart, apartPull);

    // Its prey
    bool isNearPrey = false;
    if (Load32(member + 32) != kNone && !IsResting())
    {
        Call(ctx, base, object_get_origin, Load32(member + 32), other);
        SetDifference(vector, other, origin);
        const double distance = Normalize(ctx, base, vector), ahead = Along(vector, self + 96);
        if (ahead < zero || distance < Real(kFive))
            for (uint32_t i = 0; i < 12; i += 4)
                StoreFloat(vector + i, Single(Real(vector + i) * Real(kMinusOne)));
        const double range = Property(36), nearRange = Single(range * Real(kPartOfDistance));
        double part = one;
        if (distance > nearRange)
            part = ClampToUnit(Single(Single(range - distance) / Single(range - nearRange)));
        const double strength = Single(Single(Property(32) - Real(kFifth)) * part + Real(kFifth));
        if (pull < three)
            Pull(vector, strength);
        if (ahead > Real(kStraightAhead))
        {
            // It attacks if it is behind it for long enough
            Store16(order + 8, Load16(order + 8) | kNearPrey);
            const double chance = Property(44) > zero ? Property(44) : Real(kQuarter);
            const double seconds = Property(40) > zero ? Property(40) : Real(kHalf);
            isNearPrey = true;
            Store16(member + 38, Load16(member + 38) + 1);
            if (Short(member + 38) > TicksOf(ctx, seconds))
            {
                ctx.f1.f64 = chance;
                Call(ctx, base, tick_part_of_second);
                const double chanceNow = ctx.f1.f64;
                if (NextRandomUnit(TlsSlot(ctx, kRandomSeed)) < chanceNow && Load32(member + 32) != kNone)
                {
                    const uint32_t prey = Load32(member + 32), data = Data(ctx, prey);
                    Store32(data + 276, Load32(data + 276) | kIsHit);
                    Call(ctx, base, object_wake, prey);
                }
            }
        }
    }
    if (!isNearPrey)
        Store16(member + 38, 0);

    // It goes where the others go, and to the middle of them. The farther away that is, the faster it moves
    const bool isResting = IsResting();
    const auto FollowOthers = [&] {
        if (isResting)
            return slow;
        if (others <= 0)
        {
            if (!(nearest < Real(kLargest)))
                return Property(12);
            SetDifference(other, nearestAt, origin);
            Normalize(ctx, base, other);
            AddScaled(way, other, Property(80));
            return Property(16);
        }
        if (!(pull < three))
            return slow;
        Pull(alike, alikePull);
        if (!(pull < three))
            return slow;
        const double part = Single(one / Single(double(others)));
        for (uint32_t i = 0; i < 12; i += 4)
            StoreFloat(middle + i, Single(Single(part * Real(middle + i)) - Real(origin + i)));
        const double distance = Normalize(ctx, base, middle), from = Property(84), to = Property(88);
        if (distance > from)
        {
            double strength = Property(80);
            if (distance < to)
                strength = Single(Single(Single(distance - from) / Single(to - from)) * strength);
            Pull(middle, strength);
        }
        if (distance > Property(60))
            return Property(16);
        if (!(distance > halfSight))
            return slow;
        const double more = Single(Single(Property(16) - slow) * Single(distance - halfSight));
        return Single(Single(more / Single(Property(60) - halfSight)) + slow);
    };
    double speed = FollowOthers();

    // The place where it disappears
    if (const int32_t end = Short(member + 16); end >= 0 && end < int32_t(Load32(definition + 28)) && !isResting)
    {
        const uint32_t place = Load32(definition + 32) + uint32_t(end) * 16;
        SetDifference(middle, place, origin);
        if (const double distance = Normalize(ctx, base, middle); distance > zero)
        {
            if (distance < (Real(place + 12) > zero ? Real(place + 12) : one))
                Store8(member + 8, 1);
            else if (pull < three)
                Pull(middle, Property(8));
        }
    }

    if (!(speed > Real(leastSpeed)))
        speed = Real(leastSpeed);
    StoreFloat(speeds, !(speed > Real(kMinusOne)) ? Real(kMinusOne) : speed < one ? speed : one);
    if (isFlat != 0)
    {
        StoreFloat(speeds + 8, zero);
        StoreFloat(way + 8, zero);
    }
    // Does it move at all?
    const double needed = Property(20);
    const bool moves = Load8(member + 9) != 0 ? !(pull < Single(needed * Real(kSeventyPercent))) : pull > needed;
    if (moves)
    {
        if (Normalize(ctx, base, way) == zero)
            Call(ctx, base, object_get_orientation, object, way, 0u);
        Store8(member + 9, 1);
        Store8(member + 11, 0);
    }
    else
    {
        Copy(speeds, kZeroVector, 12);
        Call(ctx, base, object_get_orientation, object, way, 0u);
        const int32_t rest = Short(member + 18);
        Store8(member + 9, 0);
        if (rest > 0)
        {
            Store16(member + 18, uint32_t(rest - 1));
            if (rest == 1)
                Store8(member + 11, 0);
        }
        else if (IsResting() && nearest < Real(kLargest))
        {
            // The nearer the others are, the sooner it gets up
            const double range = Property(60) < Real(kThousandth) ? Real(kTen) : Property(60);
            const double seconds = Single(nearest / range);
            Store16(member + 18, uint32_t(TicksOf(ctx, seconds > zero ? seconds : zero)));
        }
    }

    // Give the order
    Copy(order + 12, speeds, 12);
    Copy(order + 24, way, 12);
    if (IsResting())
        Store32(order + 4, kResting);
    Call(ctx, base, vector3d_up_perpendicular, way, order + 36);
    Call(ctx, base, object_set_flag_364, object, 1u);
    return Call(ctx, base, memory_copy, Data(ctx, object) + 376, order, kOrderSize);
})

// Rates places to stand by how dangerous they are: near something that will explode, in the way of a vehicle, where it was before, or
// near what the level's makers want it to avoid.
//   In:  r3 actor {+1240 how wide the danger is, +1244 where, +1268 .., +1280 and +1284 .. how far away it is, +1288 how far around, +1292
//        its middle}; r4 the search for a place; r5 how many places; r6 these, 136 bytes each {+0 definition, +4 which, +12 where, +28 away
//        from the cover, +76 is possible, +77 is bad, +88 what is good about it, +92 what is bad, +98 is a must}
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(8255E3B8, places_rate_danger, {
    constexpr uint32_t kPlaceSize = 136;
    constexpr uint32_t kTenth = 0x82022DBC, kTwoAndHalf = 0x82022C0C, kTwoFifths = 0x82022DB8, kMinus20 = 0x820225CC;
    constexpr uint32_t kMinus10 = 0x820225D0, kMinus5 = 0x820009A0, kSmall = 0x8202490C;  // 0.0001
    constexpr uint32_t kFastSquare = 0x820588BC, k45Degrees = 0x8202974C, k8Square = 0x82058810, k30Square = 0x82058978;
    constexpr uint32_t k30Degrees = 0x82022160, kTo2 = 0x8205897C, kHundred = 0x82022BA4;  // cosine; makes the rest up to 1 to 0..1
    const uint32_t handle = ctx.r3.u32, search = ctx.r4.u32, places = ctx.r6.u32, actor = Actor(ctx, handle);
    const int32_t count = int16_t(ctx.r5.u32);
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 304);
    const uint32_t danger = actor + 1244, own = actor + 856, wayOfDanger = frame.Address(8), toDanger = frame.Address(24);
    const uint32_t vector = frame.Address(40);
    const double zero = Real(kZero), one = Real(kOne);
    const bool hasDanger = Load8(search + 81) != 0, keepsBad = Load8(search + 20) != 0;
    // Doesn't allow a place, or only notes that it is bad. Is it out?
    const auto Reject = [&](uint32_t place) {
        Store8(place + 77, 1);
        if (!keepsBad)
            Store8(place + 76, 0);
        return !keepsBad;
    };
    const auto Add = [](uint32_t at, double more) { StoreFloat(at, Single(Real(at) + more)); };
    // The sum of three products. The game adds the parts in this order
    const auto Dot = [](double x, double y, double z, double toX, double toY, double toZ) {
        return Single(y * toY + Single(x * toX + Single(z * toZ)));
    };

    // Does the danger move away from where the actor is?
    double wayX = 0, wayY = 0, wayZ = 0;
    bool movesAway = false;
    if (hasDanger)
    {
        SetDifference(wayOfDanger, actor + 1268, danger);
        wayX = Real(wayOfDanger);
        wayY = Real(wayOfDanger + 4);
        wayZ = Real(wayOfDanger + 8);
    }
    const auto IsBehind = [&](uint32_t position) {
        SetDifference(toDanger, danger, position);
        Normalize(ctx, base, toDanger);
        return Dot(Real(toDanger), Real(toDanger + 4), Real(toDanger + 8), wayX, wayY, wayZ) > Real(kTenth);
    };
    if (hasDanger && Dot(wayX, wayY, wayZ, wayX, wayY, wayZ) > Real(kTenth))
        movesAway = IsBehind(own);

    // How near is the place to the danger, and does the way there lead through it? Is it out?
    const auto RateDanger = [&](uint32_t place) {
        const uint32_t position = place + 12;
        // A danger that moves away doesn't matter for places behind it
        if (movesAway && IsBehind(position))
            return false;
        ctx.r3.u64 = position;
        const double wide = Real(actor + 1240), wideSquare = Single(wide * wide);
        const auto SquareTo = [&](uint32_t a, uint32_t b) {
            const double x = Single(Real(a) - Real(b)), y = Single(Real(a + 4) - Real(b + 4)), z = Single(Real(a + 8) - Real(b + 8));
            return Dot(x, y, z, x, y, z);
        };
        double worse = zero;
        const double around = Single(Real(actor + 1288) + Real(kTwoAndHalf));
        // Near the line along which the danger moves? Inside of it is bad, just beside it a bit
        if (SquareTo(position, actor + 1292) < Single(around * around))
        {
            double square = 0;
            if (Single(std::sqrt(Dot(wayX, wayY, wayZ, wayX, wayY, wayZ))) > zero)
            {
                Call(ctx, base, point_segment_distance_squared, position, danger, wayOfDanger);
                square = ctx.f1.f64;
            }
            else
                square = SquareTo(danger, position);
            const double wider = Single(wide + Real(kTwoAndHalf));
            if (square < wideSquare)
            {
                if (Reject(place))
                    return true;
                worse = Real(kMinus20);
            }
            else if (square < Single(wider * wider))
            {
                const double beside = Single(Single(std::sqrt(square)) - wide);
                worse = Single(Single(ppc::Fnmsub(beside, Real(kTwoFifths), one)) * Real(kMinus20));
            }
        }
        Add(place + 92, worse);
        const double near = Single(Real(actor + 1288) + Real(kThree));
        if (!(Real(actor + 1284) < Single(near * near)) || !(Real(actor + 1280) > wide))
            return false;
        Call(ctx, base, point_segment_distance_squared, own, danger, wayOfDanger);
        if (!(ctx.f1.f64 > wideSquare))
            return false;
        // It isn't in the danger now. Would it cross it at the beginning?
        for (uint32_t i = 0; i < 12; i += 4)
            StoreFloat(vector + i, Single(Real(place + 28 + i) * Real(kThree)));
        if (!(SquareSum(Real(vector), Real(vector + 4), Real(vector + 8)) > Real(kSmall)))
            return false;
        Call(ctx, base, segments_distance_squared, own, vector, danger, wayOfDanger);
        return ctx.f1.f64 < wideSquare && Reject(place);
    };
    // Areas that are wanted or not {+0 mustn't go there, +1 is wanted, +4 how wide, +8 where}
    const auto RateAreas = [&](uint32_t place) {
        const int32_t areas = int32_t(Load32(search + 112));
        if (areas <= 0)
            return;
        double wanted = one, unwanted = one;
        bool isForbidden = false;
        for (int32_t i = 0; i < areas; ++i)
        {
            const uint32_t area = search + 116 + uint32_t(i) * 20;
            const double radius = Real(area + 4);
            if (!(radius > zero))
                continue;
            const auto Far = [&](uint32_t axis) { return Single(Real(area + 8 + axis) - Real(place + 12 + axis)); };
            const double part = Single(SquareSum(Far(0), Far(4), Far(8)) / Single(radius * radius));
            // 0 in the middle of the area, 1 at its border
            if (part < one && Load8(area) != 0)
            {
                isForbidden = true;
                continue;
            }
            double& least = Load8(area + 1) != 0 ? wanted : unwanted;
            if (part < least)
                least = part;
        }
        double worse = zero, better = zero;
        // Inside of a forbidden one: 10 points less. Else 5 to 10 less in an unwanted one, up to 10 more in a wanted one
        if (isForbidden)
        {
            if (Reject(place))
                return;
            worse = Real(kMinus10);
        }
        else
        {
            if (unwanted < one)
                worse = Single(ppc::Fnmsub(Single(std::sqrt(Single(one - unwanted))), Real(kFive), Real(kMinus5)));
            if (wanted < one)
                better = Single(Single(std::sqrt(Single(one - wanted))) * Real(kTen));
        }
        Add(place + 92, worse);
        Add(place + 88, better);
    };
    const auto ForPlaces = [&](const auto& what) {
        for (int32_t i = 0; i < count; ++i)
            if (const uint32_t place = places + uint32_t(i) * kPlaceSize; Load8(place + 76) != 0)
                what(place);
    };
    ForPlaces([&](uint32_t place) {
        // Not where it has just been
        if (True(Call(ctx, base, actor_recently_used_point, handle, Load32(place + 4))) && Reject(place))
            return;
        // While it fights from close by, only places that it must take
        if (Load8(place + 98) == 0 && Load16(actor + 1448) == 3 && Short(actor + 1178) <= 3 && Reject(place))
            return;
        if (hasDanger && RateDanger(place))
            return;
        RateAreas(place);
    });

    // What the level's makers have said about the places
    ForPlaces([&](uint32_t place) {
        const uint32_t good = place + 88;
        const int32_t bits = Short(Load32(place) + 16);
        if (Load8(search + 1980) != 0 && (Short(search + 1982) & bits) == bits)
            Add(good, Real(kFour));
        if (Load8(place + 100) != 0 && (Load16(search + 2012) == 3 || Load16(search + 2012) == 2))
            Add(good, Real(kFour));
        if (Load8(place + 96) != 0 && Load8(search + 93) != 0)
            Add(good, Real(kFour));
        if (Load16(actor + 1448) != 3 && Load8(place + 98) != 0 && Load32(actor + 904) == kNone)
            Add(good, Real(kFour));
        if (Load8(actor + 1445) != 0 && Load8(place + 99) == 0 && Load8(actor + 831) == 0)
            Add(good, Real(kFour));
    });

    // Places in front of it are better than those behind it. If it moves fast it can't turn back
    if (Load8(search + 96) != 0)
    {
        const uint32_t unit = Load32(actor + 904) != kNone ? Load32(actor + 904) : Load32(actor + 20), data = Data(ctx, unit);
        ctx.r3.u64 = unit;
        bool isFast = Load8(search + 97) != 0;
        if (!isFast)
        {
            Call(ctx, base, object_get_velocities, unit, vector, 0u);
            const double y = Single(Real(vector + 4) * Real(vector + 4) + Single(Real(vector + 8) * Real(vector + 8)));
            isFast = Single(Real(vector) * Real(vector) + y) > Real(kFastSquare);
        }
        Call(ctx, base, object_get_origin, Load32(actor + 20), vector);
        ForPlaces([&](uint32_t place) {
            const double x = Single(Real(place + 12) - Real(vector)), y = Single(Real(place + 16) - Real(vector + 4));
            const double z = Single(Real(place + 20) - Real(vector + 8)), square = SquareSum(x, y, z);
            if (std::fabs(square) < Real(kSmall) || !(square < Real(k30Square)))
                return;
            const double part = Single(Real(data + 104) * z + Single(Real(data + 100) * y));
            const double ahead = Single(Single(Real(data + 96) * x + part) / Single(std::sqrt(square)));
            if (isFast && square < Real(k8Square) && ahead < Real(k45Degrees) && Reject(place))
                return;
            double better = Real(search + 100) > zero ? Single(Real(search + 100) * Real(kHalf)) : Real(kFive);
            if (ahead < zero)
                better = Single(ppc::Fnmsub(Single(better * ahead), Real(kMinusOne), better));
            else if (ahead > Real(k30Degrees))
                better = Single(Single(Single(ahead - Real(k30Degrees)) * Real(kTo2) + one) * better);
            Add(place + 88, better);
        });
    }
    // One place can be wanted more than all others
    if (Load8(search + 1932) != 0)
        ForPlaces([&](uint32_t place) {
            if (Load32(search + 1934) == Load32(place + 4))
                Add(place + 88, Real(Load8(search + 1933) != 0 ? kHundred : kTen));
        });
    return ctx.r3.u32;
})
