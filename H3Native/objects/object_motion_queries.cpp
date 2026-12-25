// Questions about how objects move: whether a unit in a seat may do something else now, how fast something under it moves
// (a lift, for example), and whether a Brute or an Elite is in reach for a blow.
//
// These functions read the definitions ("tags") straight from the game's memory, as the original does. They keep what they
// want to change in "stores", and it is written at the end.
// H3Native/README.md explains how to read these functions; names are guesses.

#ifdef H3_HAVE_TAG_LAYOUTS

#include "guest_call.h"
#include "objects/object_reads.h"
#include "replace.h"

#include <cmath>
#include <cstdint>
#include <optional>

PPC_EXTERN_FUNC(sub_820DBDC8);  // object_animation_has_playback_flag
PPC_EXTERN_FUNC(sub_8210DF38);  // object_group_index_get

namespace
{
    namespace objects = h3::native::objects;
    using h3::native::Run;
    using objects::Single;

    // Object types 0, 1 and 12 are the units. One bit for each type: 1 + 2 + 4096 = 4099
    constexpr uint32_t kUnitTypeMask = 4099;
    constexpr uint32_t kSeatLabels = 0x8273D504;  // names of five ways to hold a weapon

    // Reads a float from the game's memory
    double Real(uint32_t address) { return double(objects::LoadFloat(address)); }

    // The string id at the object's +336 entry +144 (its current animation label, probably).
    uint32_t ObjectLabel(uint32_t data)
    {
        // At +336 it says where in the object the state of its animations is
        return objects::Load32(data + uint32_t(int32_t(objects::LoadS16(data + 336))) + 144);
    }

    // sub_820ED230: units: whether the label is one of kSeatLabels; other objects: whether it's 84.
    bool ObjectLabelIsSeated(const PPCContext& ctx, uint32_t object)
    {
        uint32_t header = objects::ObjectHeader(ctx, object);
        uint32_t label = ObjectLabel(objects::Load32(header + 12));
        // Not a unit: 84 is the only one
        if ((objects::ShiftBit(objects::Load8(header + 3)) & kUnitTypeMask) == 0)
            return label == 84;
        // A unit: is it one of these five?
        for (uint32_t i = 0; i < 5; i++)
            if (objects::Load32(kSeatLabels + i * 4) == label)
                return true;
        return false;
    }

    // Labels 45, 46, 72, 73, 79, 80, 85, 148, 183-185 and 775-783.
    bool LabelBlocks(int32_t label)
    {
        // The high numbers first
        if (label > 85)
        {
            if (label > 185)
                return uint32_t(label - 775) <= 8;
            return label >= 183 || label == 148;
        }
        if (label == 85)
            return true;
        // And the few low ones
        switch (label)
        {
        case 45:
        case 46:
        case 72:
        case 73:
        case 79:
        case 80:
            return true;
        default:
            return false;
        }
    }
}

// Whether somebody who sits in a vehicle can play an animation of sitting now (they aren't just getting in or out).
//   In:  r3 object
//   Out: r3 = 1 or 0
// (name unconfirmed)
H3_REPLACE_INT(8210E458, object_can_use_seat_animation, {
    uint32_t object = ctx.r3.u32;
    uint32_t data = objects::ObjectData(ctx, object);
    // It isn't on another object, or not in a seat
    if (objects::Load32(data + 16) == objects::kNone || objects::Load16(data + 582) == 0xFFFF)
        return 0u;
    bool allowed = !ObjectLabelIsSeated(ctx, object) && !LabelBlocks(int32_t(ObjectLabel(data)));
    if (h3::native::Call(ctx, base, sub_820DBDC8, object, 2) & 0xFF)
        return 0u;
    return allowed ? 1u : 0u;
})

// Turns the two engines of a VTOL (a Hornet) towards the angles where they should be: faster and faster, then slower, so that they
// stop just there.
//   In:  r3 vehicle; r4 the two angles; r5 how fast they turn; r6 where they should be; r7 1 = the ones that are seen, 0 = the
//        ones that count for flying
//   Out: r3 as it came
// (name after what it does; the kind of vehicle is known from vehicle_step, 0x820F1B88, and from its tag)
H3_REPLACE_STORES(823768D8, vtol_turn_engines, {
    constexpr uint32_t kRealMinusOne = 0x82032938;  // -1.0
    constexpr uint32_t kRealTwo = 0x820242D8;  // 2.0
    constexpr uint32_t kRealZero = 0x8202251C;      // 0x820242D8 - 7612
    constexpr uint32_t kRealOne = 0x820221FC;       // 0x820242D8 - 8412
    uint32_t positions = ctx.r4.u32, velocities = ctx.r5.u32, targets = ctx.r6.u32;
    auto overlaps = [](uint32_t a, uint32_t b) { return a + 8 > b && b + 8 > a; };
    // Each axis reads what the one before stored if the arrays overlap.
    if (overlaps(positions, velocities) || overlaps(targets, velocities) || overlaps(targets, positions))
        return std::nullopt;
    if (run == Run::Check && positions >= 0x10000 && velocities >= 0x10000)
    {
        stores.Watch(positions, 8);
        stores.Watch(velocities, 8);
    }
    // How fast can the engines begin to turn? The tag says so, once for the flying and once for the picture
    uint32_t settings = objects::Load32(objects::RawTagAddress(objects::Load32(objects::ObjectData(ctx, ctx.r3.u32))) + 872);
    double acceleration = Real(settings + ((ctx.r7.u32 & 0xFF) ? 104 : 100));
    double negative = -acceleration;
    double zero = Real(kRealZero), one = Real(kRealOne), minusOne = Real(kRealMinusOne), two = Real(kRealTwo);
    uint32_t time = objects::TlsSlot(ctx, 188);
    for (uint32_t i = 0; i < 8; i += 4)
    {
        double velocity = Real(velocities + i);
        // How far is it still?
        double distance = Single(Real(targets + i) - Real(positions + i));
        double toward = velocity > zero ? negative : acceleration;
        double sign = distance > zero ? one : minusOne;
        double seconds = Real(time + 8);
        // From how fast can it still stop in time? The root of 2 * acceleration * distance
        double speed = Single(Single(Single(toward * distance) * two));
        speed = Single(std::sqrt(std::fabs(speed)));
        double change = Single(Single(speed * sign) - velocity);
        double rate = Single(change / seconds);
        // But no faster change than allowed
        double clamped = rate > negative ? rate : negative;
        if (!(clamped < acceleration))
            clamped = acceleration;
        // Change the speed, then the number with it
        double next = Single(seconds * clamped + velocity);
        stores.Store32(velocities + i, objects::SingleBits(next));
        double position = Single(next * Real(time + 8) + Real(positions + i));
        stores.Store32(positions + i, objects::SingleBits(position));
    }
    return ctx.r3.u32;
})

// Gives how fast a point on something moves that carries an object, such as a lift.
//   In:  r3 object; r4 point; r5 where to put the velocity; r6 where to put how fast it turns
//   Out: r3 = 1, or 0 when nothing carries it
// (name unconfirmed)
H3_REPLACE_STORES(8232F228, object_get_early_mover_point_velocity, {
    uint32_t object = ctx.r3.u32, point = ctx.r4.u32, outVelocity = ctx.r5.u32, outAngular = ctx.r6.u32;
    uint32_t data = objects::ObjectData(ctx, object);
    // It isn't on anything
    if (((objects::Load32(data + 172) >> 3) & 1) == 0)
        return 0u;
    uint32_t index = h3::native::Call(ctx, base, sub_8210DF38, object);
    if (index == objects::kNone)
        return 0u;
    // What carries others is moved first in each tick, and there are records for it (304 bytes each)
    uint32_t movers = objects::TlsSlot(ctx, 264);
    uint32_t entry = movers + index * 304;
    uint32_t mover = objects::Load32(movers + (index + 2432) * 4);
    uint32_t tag = objects::RawTagAddress(objects::Load32(objects::ObjectData(ctx, mover)));
    if (((objects::Load16(tag + 2) >> 7) & 1) == 0)
        return 0u;
    // Is all known about it already?
    if (objects::Load8(entry + 265) == 0 || objects::Load8(entry + 266) == 0 || objects::Load8(entry + 264) == 0)
        return 0u;
    if (run == Run::Check)
        for (uint32_t out : { outVelocity, outAngular })
            if (out >= 0x10000)
                stores.Watch(out, 12);
    // How far is the point from its middle?
    double dx = Single(Real(point) - Real(entry + 24));
    double dz = Single(Real(point + 8) - Real(entry + 32));
    double dy = Single(Real(point + 4) - Real(entry + 28));
    // How does it move and turn, less what was there before?
    double vx = Single(Real(entry) - Real(entry + 72));
    double vy = Single(Real(entry + 4) - Real(entry + 76));
    double vz = Single(Real(entry + 8) - Real(entry + 80));
    double wx = Single(Real(entry + 12) - Real(entry + 96));
    double wy = Single(Real(entry + 16) - Real(entry + 100));
    double wz = Single(Real(entry + 20) - Real(entry + 104));
    stores.Store32(outAngular, objects::SingleBits(wx));
    stores.Store32(outAngular + 4, objects::SingleBits(wy));
    stores.Store32(outAngular + 8, objects::SingleBits(wz));
    // Turning moves a point sideways: the cross product of turning and distance. Add that
    double zx = Single(dz * wx), xy = Single(dx * wy), yz = Single(dy * wz);
    double cy = Single(wz * dx - zx);
    double cz = Single(dy * wx - xy);
    double cx = Single(dz * wy - yz);
    stores.Store32(outVelocity + 4, objects::SingleBits(Single(cy + vy)));
    stores.Store32(outVelocity + 8, objects::SingleBits(Single(cz + vz)));
    stores.Store32(outVelocity, objects::SingleBits(Single(cx + vx)));
    return 1u;
})

// Finds the part of an object's physics body that has a certain flag; else the main one.
//   In:  r3 object; r4 where to put which material or part of the model; r5 where to put which piece
//   Out: r3 = 1 or 0
// (name unconfirmed)
H3_REPLACE_STORES(8232FBB8, object_find_havok_component_region, {
    constexpr uint32_t kHavokComponents = 0x828C425C;  // the physics bodies, 144 bytes each
    uint32_t outValue = ctx.r4.u32, outIndex = ctx.r5.u32;
    if (run == Run::Check)
        for (uint32_t out : { outValue, outIndex })
            if (out >= 0x10000)
                stores.Watch(out, 4);
    // Unless one is found
    stores.Store32(outValue, objects::kNone);
    stores.Store32(outIndex, objects::kNone);
    uint32_t data = objects::ObjectData(ctx, ctx.r3.u32);
    uint32_t component = objects::Load32(data + 160);
    uint32_t tag = objects::RawTagAddress(objects::Load32(data));
    if (component == objects::kNone)
        return 0u;
    // From the object to its model, and from there to the model's physics
    uint32_t model = objects::Load32(tag + 64);
    uint32_t element = objects::Load32(objects::Load32(kHavokComponents) + 68) + (component & 0xFFFF) * 144;
    if (model == objects::kNone)
        return 0u;
    uint32_t physics = objects::Load32(objects::RawTagAddress(model) + 60);
    if (physics == objects::kNone)
        return 0u;
    int32_t count = int32_t(objects::Load32(element + 36));
    uint32_t phmo = objects::RawTagAddress(physics);
    // A shape in the physics model: 176 bytes each
    auto region = [&](uint32_t indexes, uint32_t i) {
        int32_t index = objects::LoadS8(indexes + i);
        return objects::Load32(phmo + 92) + uint32_t(index * 176);
    };
    for (int32_t i = 0; i < count; i++)
    {
        uint32_t entry = objects::Load32(element + 32) + uint32_t(i) * 72;
        int32_t indexes = int32_t(objects::Load32(entry + 16));
        for (int32_t k = 0; k < indexes; k++)
        {
            uint32_t found = region(objects::Load32(entry + 12), uint32_t(k));
            // This is one with the flag
            if (objects::Load16(found + 24) & 0x10)
            {
                stores.Store32(outIndex, uint32_t(i));
                stores.Store32(outValue, uint32_t(int32_t(objects::LoadS16(found))));
                return 1u;
            }
        }
    }
    // None: take the main one
    int32_t fallback = objects::LoadS8(element + 12);
    if (fallback < 0 || fallback >= count)
        return 0u;
    // The entry must have something in it
    uint32_t entry = objects::Load32(element + 32) + uint32_t(fallback) * 72;
    if (int32_t(objects::Load32(entry + 16)) <= 0)
        return 0u;
    // Hand out its number, and the first value in it
    stores.Store32(outIndex, uint32_t(fallback));
    stores.Store32(outValue, uint32_t(int32_t(objects::LoadS16(region(objects::Load32(entry + 12), 0)))));
    return 1u;
})

// Tells how a biped can be reached with a blow or a jump: is it straight ahead, and at a good height?
//   In:  r3 from where; r4 in which direction; r5 where the target is; r6 target; r7 where to put how far to move, or
//        0; r8 where to put how far it is, or 0
//   Out: r3 = 0 no, 1 just so, 2 well
// (name unconfirmed)
H3_REPLACE_STORES(8211E268, biped_get_target_zone, {
    uint32_t origin = ctx.r3.u32, facing = ctx.r4.u32, target = ctx.r5.u32, object = ctx.r6.u32;
    uint32_t outOffset = ctx.r7.u32, outDistance = ctx.r8.u32;
    constexpr uint32_t kRealCosine30 = 0x82022160;  // 0.866, the cosine of 30 degrees
    constexpr uint32_t kRealZero = 0x8202251C;  // 0.0
    constexpr uint32_t kRealTwo = 0x820242D8;  // 2.0
    constexpr uint32_t kRealThreeTenths = 0x82022518;  // 0.3
    constexpr uint32_t kRealSixTenths = 0x82022514;  // 0.6
    constexpr uint32_t kRealTenThousandth = 0x8202490C;  // 0.0001
    constexpr uint32_t kRealOne = 0x820221FC;  // 1.0
    constexpr uint32_t kDefaultOffset = 0x8203AA90;  // (0, 0, 0)
    constexpr uint32_t kRealMinusThreeTenths = 0x820009EC;  // -0.3
    constexpr uint32_t kRealMinusSixTenths = 0x82000988;  // -0.6
    constexpr uint32_t kRealNearSquared = 0x820009D8;  // 0.36
    constexpr uint32_t kRealFarSquared = 0x82000980;  // 1.21
    if (object == objects::kNone)
        return 0u;
    uint32_t header = objects::ObjectHeader(ctx, object);
    // Only bipeds
    if ((objects::ShiftBit(objects::Load8(header + 3)) & 1) == 0)
        return 0u;
    uint32_t data = objects::Load32(header + 12);
    if (((objects::Load32(data + 172) >> 7) & 1) == 0)
        return 0u;
    // Only while it walks or stands on the ground
    uint32_t state = objects::Load8(data + 1218);
    if (state != 1 && state != 4)
        return 0u;
    auto overlaps = [](uint32_t a, uint32_t aSize, uint32_t b, uint32_t bSize) { return a + aSize > b && b + bSize > a; };
    // Can't be right: let the original function handle it
    for (uint32_t input : { origin, facing, target })
        if ((outOffset != 0 && overlaps(outOffset, 12, input, 12)) || (outDistance != 0 && overlaps(outDistance, 4, input, 12)))
            return std::nullopt;  // the inputs are read after the first stores
    if (run == Run::Check)
    {
        if (outOffset >= 0x10000)
            stores.Watch(outOffset, 12);
        if (outDistance >= 0x10000)
            stores.Watch(outDistance, 4);
    }
    double zero = Real(kRealZero);
    // Unless something is found
    if (outDistance != 0)
        stores.Store32(outDistance, objects::FloatRegisterBits(objects::Load32(kRealZero)));
    if (outOffset != 0)
        for (uint32_t i = 0; i < 12; i += 4)
            stores.Store32(outOffset + i, objects::Load32(kDefaultOffset + i));
    uint32_t tag = objects::RawTagAddress(objects::Load32(data));
    // How tall is it?
    double reach = ((objects::Load32(tag + 908) >> 1) & 1) ? Single(Real(tag + 920) * Real(kRealTwo)) : Real(tag + 912);
    // sub_820AE678 on a copy of the facing's x, y.
    // The direction as seen from above, 1 long
    double nx = Real(facing), ny = Real(facing + 4);
    double length = Single(std::sqrt(Single(nx * nx + Single(ny * ny))));
    // It looks straight up or down: there is no direction
    if (std::fabs(length) < Real(kRealTenThousandth))
        length = zero;
    else
    {
        double inverse = Single(Real(kRealOne) / length);
        nx = Single(nx * inverse);
        ny = Single(ny * inverse);
    }
    if (!(length > zero))
        return 0u;
    // How far is the target? As seen from above, by Pythagoras
    double dx = Single(Real(target) - Real(origin));
    double dy = Single(Real(target + 4) - Real(origin + 4));
    double dz = Single(Real(target + 8) - Real(origin + 8));
    double distance = Single(std::sqrt(Single(dx * dx + Single(dy * dy))));
    if (outDistance != 0)
        stores.Store32(outDistance, objects::SingleBits(distance));
    // How much of that is straight ahead? It has to be within 30 degrees
    double projection = Single(nx * dx + Single(ny * dy));
    if (!(projection > Single(distance * Real(kRealCosine30))))
        return 0u;
    // What is left: how far is it to the side, and up or down?
    double back = -projection;
    double ox = Single(Real(facing) * back + dx);
    double oy = Single(Real(facing + 4) * back + dy);
    double oz = Single(Real(facing + 8) * back + dz);
    if (outOffset != 0)
    {
        stores.Store32(outOffset, objects::SingleBits(-ox));
        stores.Store32(outOffset + 4, objects::SingleBits(-oy));
        stores.Store32(outOffset + 8, objects::SingleBits(-oz));
    }
    // At what height?
    uint32_t zone = 0;
    if (oz > Real(kRealMinusThreeTenths) && oz < Single(reach + Real(kRealThreeTenths)))
        zone = 2;
    else if (oz > Real(kRealMinusSixTenths) && oz < Single(reach + Real(kRealSixTenths)))
        zone = 1;
    if (zone == 0)
        return 0u;
    // And how far to the side? Up to 0.6 is good, up to 1.1 just so
    double horizontal = Single(oy * oy + Single(ox * ox));
    if (horizontal < Real(kRealNearSquared))
        return zone;
    return horizontal < Real(kRealFarSquared) ? 1u : 0u;
})

#endif
